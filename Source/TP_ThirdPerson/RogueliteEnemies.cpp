#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteJourney.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "RogueliteHostileProjectile.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

namespace
{
	constexpr float EnemyDeathDuration = 0.32f;
	constexpr float RunnerLungeDuration = 0.18f;
	constexpr float RunnerLungeSpeed = 750.0f;

	struct FChargeMove { float Speed, Duration, ContactRadius; };
	constexpr FChargeMove ForgeCharge{840, .55f, 145}, BossCharge{1050, .64f, 145}, MiteBite{360, .14f, 100};
	constexpr FChargeMove GateRoll{910, .77f, 128}, MoltenCharge{1000, .72f, 151};

	const FChargeMove* ChargeMove(ERogueliteEnemyType Type)
	{
		switch (Type)
		{
		case ERogueliteEnemyType::ForgeCharger: return &ForgeCharge;
		case ERogueliteEnemyType::GateRoller: return &GateRoll;
		case ERogueliteEnemyType::MoltenRam: return &MoltenCharge;
		case ERogueliteEnemyType::IronRam: return &BossCharge;
		case ERogueliteEnemyType::RuinsMite: return &MiteBite;
		default: return nullptr;
		}
	}

	float ClearChargeDistance(const ACharacter* Enemy, const FVector& Forward, float Travel, float Radius, float& ForwardLimit)
	{
		const auto* Body = Enemy->GetCapsuleComponent();
		const FVector Start = Enemy->GetActorLocation();
		const float BodyRadius = Body->GetScaledCapsuleRadius();
		const auto Shape = FCollisionShape::MakeCapsule(BodyRadius, Body->GetScaledCapsuleHalfHeight() - 3);
		FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
		Terrain.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(ChargeWall), false, Enemy);
		FHitResult Wall;
		ForwardLimit = Travel + Radius;
		if (!Enemy->GetWorld()->SweepSingleByObjectType(Wall, Start, Start + Forward * (Travel + Radius),
			FQuat::Identity, Terrain, Shape, Query)) return Travel;
		ForwardLimit = FMath::Clamp(float(FVector::DotProduct(Wall.ImpactPoint - Start, Forward)), 0.f, ForwardLimit);
		return FMath::Clamp(Wall.Distance - 1.f, 0.f, Travel);
	}

	bool VerifyEnemyCombat()
	{
#if !UE_BUILD_SHIPPING
		const TCHAR* CommandLine = FCommandLine::Get();
		return FParse::Param(CommandLine, TEXT("combatverify"))
			|| FParse::Param(CommandLine, TEXT("swordverify"))
			|| FParse::Param(CommandLine, TEXT("experienceverify"))
			|| FParse::Param(CommandLine, TEXT("fullverify"));
#else
		return false;
#endif
	}

	UMaterialInterface* EnemyTintMaterial(bool bVisor)
	{
		// The face strip must still read when the enemy is backlit, on low
		// shadow settings or in a dark corner. Armor keeps its scene lighting.
		if (bVisor)
		{
			static TWeakObjectPtr<UMaterialInterface> Sight;
			if (!Sight.IsValid()) Sight = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Roguelite/Materials/M_CombatEffect.M_CombatEffect"));
			return Sight.Get();
		}
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint"));
		}
		return Cached.Get();
	}
}

ARogueliteEnemy::ARogueliteEnemy()
{
	PrimaryActorTick.bCanEverTick = true;
	AIControllerClass = AAIController::StaticClass();
	AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
	bUseControllerRotationYaw = false;
	GetCapsuleComponent()->InitCapsuleSize(42.0f, 60.0f);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->MaxWalkSpeed = 360.0f;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 650.0f, 0.0f);
	GetMesh()->SetVisibility(false);

	EnemyVisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("EnemyVisualRoot"));
	EnemyVisualRoot->SetupAttachment(RootComponent);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	auto MakePart = [this, Cube](const TCHAR* Name, const FVector& Location, const FVector& Scale)
	{
		UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Part->SetupAttachment(EnemyVisualRoot);
		Part->SetCanEverAffectNavigation(false);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetStaticMesh(Cube);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(Scale);
		VisualParts.Add(Part);
		return Part;
	};
	BodyMesh = MakePart(TEXT("EnemyBlockBody"), FVector(0, 0, -9), FVector(0.70f, 0.54f, 0.55f));
	HeadMesh = MakePart(TEXT("EnemyHead"), FVector(0, 0, 37), FVector(0.40f, 0.40f, 0.32f));
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	HeadMesh->SetCollisionResponseToAllChannels(ECR_Ignore);
	HeadMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	LeftFistMesh = MakePart(TEXT("EnemyLeftFist"), FVector(8, -39, -6), FVector(0.24f, 0.25f, 0.27f));
	RightFistMesh = MakePart(TEXT("EnemyRightFist"), FVector(8, 39, -6), FVector(0.24f, 0.25f, 0.27f));
	LeftLegMesh = MakePart(TEXT("EnemyLeftLeg"), FVector(0, -17, -45), FVector(0.24f, 0.24f, 0.30f));
	RightLegMesh = MakePart(TEXT("EnemyRightLeg"), FVector(0, 17, -45), FVector(0.24f, 0.24f, 0.30f));
	MakePart(TEXT("EnemyEyeVisor"), FVector(20.5f, 0, 40), FVector(0.035f, 0.31f, 0.065f));
	LauncherMesh = MakePart(TEXT("BoltCaster"), FVector(25, 34, 5), FVector(.80f, .17f, .20f));
	ShieldMesh = MakePart(TEXT("PlatedShield"), FVector(13, -42, 10), FVector(.22f, .48f, .85f));
	LeftHornMesh = MakePart(TEXT("LeftCrest"), FVector(6, -18, 58), FVector(.12f, .12f, .38f));
	RightHornMesh = MakePart(TEXT("RightCrest"), FVector(6, 18, 58), FVector(.12f, .12f, .38f));
	LeftHornMesh->SetRelativeRotation(FRotator(-22, 0, 23));
	RightHornMesh->SetRelativeRotation(FRotator(-22, 0, -23));
	FlightMarker = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("FlightGroundMarker"));
	FlightMarker->SetupAttachment(RootComponent);
	FlightMarker->SetCanEverAffectNavigation(false);
	FlightMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	FlightMarker->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	FlightMarker->SetRelativeScale3D(FVector(.64, .64, .012));
	FlightMarker->SetVisibility(false);
	FlightMarker->SetCastShadow(false);
}

void ARogueliteEnemy::BeginPlay()
{
	Super::BeginPlay();
	if (bTrainingDummy) ConfigureTrainingDummy(); else Configure(EnemyType);
}

void ARogueliteEnemy::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	CancelCommittedAttack();
	RemoveEncounterEffects();
	Super::EndPlay(EndPlayReason);
}

void ARogueliteEnemy::ApplyRouteSlow(float Fraction, float Duration)
{
	if (bDead || IsDevice() || Fraction <= 0 || Duration <= 0 || !FMath::IsFinite(Fraction) || !FMath::IsFinite(Duration)) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const float Strength = FMath::Min(Fraction, .35f);
	const float Until = Now + Duration;
	// Keep only non-dominated (strength, expiry) pairs. A short strong hit
	// cannot shorten a weaker debuff or inherit its longer lifetime.
	if (SlowSources.ContainsByPredicate([&](const FVector2f& S){ return S.X >= Strength && S.Y >= Until; })) return;
	SlowSources.RemoveAllSwap([&](const FVector2f& S){ return S.Y <= Now || (S.X <= Strength && S.Y <= Until); }, EAllowShrinking::No);
	SlowSources.Emplace(Strength, Until);
	RefreshSlow(Now);
}

void ARogueliteEnemy::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!GetWorld()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (!bDead) TickDebuffs(Now, DeltaSeconds);
	if (IsDevice() && !bDead) { UpdateDevice(Now); return; }
	UpdateVisuals(DeltaSeconds);
	if (bPreviewSpecies && !bDead) TickPreview(Now);
	if (bDead || bTrainingDummy) return;
	if (GetActorLocation().Z < -800.0f)
	{
		const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
		// The dungeon owns abnormal displacement recovery. Falling is not a credited kill.
		if (!Mode || !Mode->IsDungeonMode()) Die();
		return;
	}
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!Player || Player->IsDead() || !GameMode || GameMode->IsRunOver())
	{
		if (bAttackReserved || IsTelegraphing()) CancelCommittedAttack();
		if (Mechanism.IsValid() || !WedgeParts.IsEmpty()) RemoveEncounterEffects();
		return;
	}
	if (GameMode->IsDungeonMode() && !GameMode->IsEnemyActiveForPlayer(this))
	{
		RecordGate(TEXT("Inactive"), DeltaSeconds);
		if (AlertUntil >= 0 || bAttackReserved)
		{
			CancelCommittedAttack();
			RemoveEncounterEffects();
			AlertUntil = -1;
		}
		if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	if (AlertUntil < 0)
	{
		AlertUntil = Now + (RogueV8::UseBehavior() && GameMode->IsDungeonMode() ? .20f : 0.f);
		if (IsGuard())
		{
			NextAttackTime = FMath::Max(NextAttackTime, Now + 1.f);
			NextDevice = Now + 5.8f;
			if (EnemyType == ERogueliteEnemyType::ZeroCore)
			{
				BuildWedges();
				WedgePlayer = Player;
				Player->OnDamageReceived.RemoveAll(this);
				Player->OnDamageReceived.AddUObject(this, &ARogueliteEnemy::InterruptWedge);
			}
		}
		ProgressLocation = GetActorLocation();
		RecordGate(TEXT("Activated"), DeltaSeconds);
	}
	if (Now < FMath::Max(AlertUntil, SpawnProtectionUntil))
	{
		RecordGate(TEXT("Alert"), DeltaSeconds);
		return;
	}
	TickSpecials(*Player, DeltaSeconds);
	if (IsStaggered() || bDead) { RecordGate(TEXT("Stagger"), DeltaSeconds); return; }
	if (Now < WedgeRestUntil) { RecordGate(TEXT("Armor"), DeltaSeconds); return; }
	if (IsAirborneFoe())
	{
		TickFlight(DeltaSeconds, *Player);
		return;
	}
	if (bRunnerLunging)
	{
		// Check for a ledge only along the remaining motion. Looking beyond a
		// clipped endpoint can start the vertical probe inside the very wall
		// that should open the armor, stopping one frame short on fast machines.
		const float Advanced = float(FVector::DotProduct(GetActorLocation()-SlamOrigin, AttackDirection));
		const float Probe = ChargeMove(EnemyType) ? FMath::Clamp(CommittedChargeTravel-Advanced,0.f,60.f) : 60.f;
		if (Probe > 0.f && !HasLungeFloor(Probe)) FinishRunnerLunge();
		else if (EnemyType != ERogueliteEnemyType::Grunt && (!IsGuard() || EnemyType == ERogueliteEnemyType::IronRam))
			PerformMeleeAttack();
		return;
	}
	if (IsTelegraphing())
	{
		if (Pattern == EPattern::None && RogueV8::UseBehavior()) TrackWarning(*Player, DeltaSeconds);
		return;
	}
	if (bAttackReserved && !bReleaseRecorded) return;
	if (GetRecoveryRemaining() > 0.0f) { RecordGate(TEXT("Recovery"), DeltaSeconds); return; }
	GetCharacterMovement()->bOrientRotationToMovement = true;
	if (RogueV8::UseBehavior() || IsGuard() || EnemyType >= ERogueliteEnemyType::RootWhip)
	{
		TickGroundCombat(DeltaSeconds, *Player);
		return;
	}
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	const bool bNextRamCharge = (EnemyType == ERogueliteEnemyType::IronRam && GuardAttackSequence % 2 == 0) || EnemyType == ERogueliteEnemyType::ForgeCharger;
	const float ApproachRange = IsRanged() ? (IsGuard() ? 1300.0f : 950.0f) : EnemyType == ERogueliteEnemyType::ForgeCharger ? 535.0f : bNextRamCharge ? 780.0f : IsGuard() ? 270.0f : bRunner ? 220.0f : EnemyType == ERogueliteEnemyType::RuinsMite ? 142.f : 125.0f;
	const float AttackRange = IsRanged() || bNextRamCharge ? ApproachRange : IsGuard() ? 320.0f : bRunner ? 280.0f : 145.0f;
	if (FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > ApproachRange || !CanHitPlayer(AttackRange))
	{
		RecordGate(FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > ApproachRange ? TEXT("Range") : TEXT("LOS"), DeltaSeconds);
		if (AAIController* AI = Cast<AAIController>(GetController()); AI && Now >= NextPathTime)
		{
			// StopOnOverlap adds both capsule radii; 25 keeps the final separation inside melee range.
			AI->MoveToActor(Player, 25.0f, true, true, true, nullptr, false);
			NextPathTime = Now + 0.35f;
		}
	}
	else if (Now >= NextAttackTime)
	{
		if (IsRanged()) BeginVolley();
		else if (bNextRamCharge) BeginRamCharge();
		else if (IsGuard()) BeginGuardSlam();
		else BeginMeleeAttack();
	}
	else RecordGate(TEXT("Cooldown"), DeltaSeconds);
}

float ARogueliteEnemy::GetAttackProgress() const
{
	if (!GetWorld() || bDead) return 0.0f;
	if (IsTelegraphing()) return FMath::Clamp((GetWorld()->GetTimeSeconds() - AttackStarted) / WindupDuration, 0.0f, 1.0f);
	return HasVisibleWarning() || GetRecoveryRemaining() > 0.0f ? 1.0f : 0.0f;
}

float ARogueliteEnemy::GetRecoveryRemaining() const
{
	return !bDead && GetWorld() ? FMath::Max(0.0f, RecoveryUntil - GetWorld()->GetTimeSeconds()) : 0.0f;
}

bool ARogueliteEnemy::IsRecovering() const
{
	if (IsDamageLocked() || (IsAirborneFoe() && !IsInAirRecovery())) return false;
	const float ActiveDuration = IsGuard() ? 0.16f : (EnemyType == ERogueliteEnemyType::Runner ? RunnerLungeDuration : 0.14f);
	return GetRecoveryRemaining() > 0.0f && !IsTelegraphing() && !bRunnerLunging
		&& Pattern == EPattern::None && (!bAttackReserved || bReleaseRecorded)
		&& GetWorld()->GetTimeSeconds() - StrikeStarted >= ActiveDuration;
}

bool ARogueliteEnemy::CanHitPlayer(float Range) const
{
	if (const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); !Mode || Mode->IsRunOver() || (Mode->IsDungeonMode() && !Mode->IsEnemyActiveForPlayer(this))) return false;
	const ARoguelitePlayerCharacter* Target = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Target || Target->IsDead() || FVector::Dist2D(GetActorLocation(), Target->GetActorLocation()) > Range
		|| (!IsRanged() && FMath::Abs(GetActorLocation().Z - Target->GetActorLocation().Z) > 140.0f)) return false;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyAttackVisibility), false, this);
	return !GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Params)
		|| Hit.GetActor() == Target;
}

bool ARogueliteEnemy::GetNextShortShot(double& OutReadyAt, float& OutWindup) const
{
	// Only a previous real release establishes a repeat-shot cycle. A newly
	// spawned shooter or an interrupted windup offers no reliable ready time.
	if (EnemyType != ERogueliteEnemyType::Shooter || bDead || !bReleaseRecorded || IsTelegraphing()) return false;
	const double Now = GetWorld()->GetTimeSeconds();
	if (AlertUntil < 0 || Now < FMath::Max(AlertUntil, SpawnProtectionUntil)
		|| Now < RecoveryUntil || Now < NextSightRetry) return false;
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	if (!CanHitPlayer(Row.Range + (bWithinStartRange ? 20.f : 0.f))) return false;
	OutReadyAt = NextAttackTime;
	OutWindup = WarningTime(Row.Windup);
	return true;
}

bool ARogueliteEnemy::IsPlayerInAttackArc(float HalfAngle) const
{
	const ACharacter* Target = UGameplayStatics::GetPlayerCharacter(this, 0);
	return Target && FVector::DotProduct(AttackDirection, (Target->GetActorLocation() - SlamOrigin).GetSafeNormal2D())
		>= FMath::Cos(FMath::DegreesToRadians(HalfAngle));
}

bool ARogueliteEnemy::FindGround(const FVector& Position, FVector& OutGround) const
{
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(EnemyTelegraphGround), false, this);
	Params.AddIgnoredActor(UGameplayStatics::GetPlayerCharacter(this, 0));
	const FVector Start = Position + FVector(0, 0, 50);
	const FVector End = Position - FVector(0, 0, 180);
	// Floor geometry is WorldStatic; pawn capsules and drops must never become the warning plane.
	const FCollisionObjectQueryParams FloorObjects(ECC_WorldStatic);
	if (GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FloorObjects, Params)
		&& Hit.ImpactNormal.Z >= 0.6f)
	{
		OutGround = Hit.ImpactPoint + FVector(0, 0, 2.5f);
		return true;
	}
	return false;
}

bool ARogueliteEnemy::HasLungeFloor(float Distance) const
{
	FVector HereGround, AheadGround, MidGround;
	return FindGround(GetActorLocation(), HereGround)
		&& FindGround(GetActorLocation() + AttackDirection * Distance, AheadGround)
		&& FindGround(GetActorLocation() + AttackDirection * (Distance * 0.5f), MidGround)
		&& FMath::Abs(AheadGround.Z - HereGround.Z) <= 50.0f
		&& FMath::Abs(MidGround.Z - HereGround.Z) <= 50.0f;
}

void ARogueliteEnemy::SetPrimaryWarning(AActor* Effect)
{
	if (ActiveTelegraph.IsValid() && ActiveTelegraph.Get() != Effect) ActiveTelegraph->Destroy();
	ActiveTelegraph = Effect;
	if (auto* Warning = Cast<ARoguelitePresentation>(Effect)) Warning->HoldWarning(this);
}

void ARogueliteEnemy::ClearTelegraph()
{
	if (ActiveTelegraph.IsValid()) ActiveTelegraph->Destroy();
	ActiveTelegraph.Reset();
	for (auto& Warning : AdditionalWarnings) if (Warning.IsValid()) Warning->Destroy();
	AdditionalWarnings.Reset();
}

void ARogueliteEnemy::StartAttackPresentation(float Duration, float Radius, float HalfAngle)
{
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SlamOrigin = GetActorLocation();
	AttackDirection = GetActorForwardVector().GetSafeNormal2D();
	if (const auto* Target = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		const FVector ToTarget = (TargetPosition(*Target) - SlamOrigin).GetSafeNormal2D();
		if (!ToTarget.IsNearlyZero()) AttackDirection = ToTarget;
	}
	if (EnemyType == ERogueliteEnemyType::GateRoller && !BankDirection.IsNearlyZero()) AttackDirection = BankDirection;
	SetActorRotation(AttackDirection.Rotation());
	InitialWarningYaw = AttackDirection.Rotation().Yaw;
	AttackStarted = GetWorld()->GetTimeSeconds();
	WindupDuration = Duration;
	CommittedChargeTravel = 0.f;
	PreviousContact = SlamOrigin;
	WindupRadius = Radius;
	WindupAngle = HalfAngle;
	bAttackHitPlayer = bEscortHit = bHitWall = false;
	ClearTelegraph();
	GroundTelegraphLocation = SlamOrigin - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FChargeMove* Move = bMeleeTelegraph && Pattern == EPattern::None ? ChargeMove(EnemyType) : nullptr;
	float Limit = 0;
	if (Move)
	{
		// Even a wall-flush charge has a contact circle. Use this same radius
		// for the warning, a dodge at the launch point and the actual hit.
		WindupRadius = Move->ContactRadius;
		WindupAngle = 180.f;
		CommittedChargeTravel = ClearChargeDistance(this, AttackDirection, Move->Speed * Move->Duration, Move->ContactRadius, Limit);
		bHitWall = CommittedChargeTravel + 2.f < Move->Speed * Move->Duration;
	}
	else if (EnemyType == ERogueliteEnemyType::Runner)
		CommittedChargeTravel = RunnerLungeDuration * RunnerLungeSpeed;
	if (bPreviewSpecies)
	{
		// Keep a camp charge inside the practice apron. The striped stop is
		// a projection with no collision and the lane ends at its near face.
		Practice.TravelSpeed = Move ? Move->Speed : EnemyType == ERogueliteEnemyType::Runner ? RunnerLungeSpeed : 0.f;
		if (Move && !bFollowThrough && EnemyType != ERogueliteEnemyType::RuinsMite)
		{
			CommittedChargeTravel = FMath::Min(CommittedChargeTravel, 422.f);
			Limit = CommittedChargeTravel + GetCapsuleComponent()->GetScaledCapsuleRadius();
			bHitWall = true;
		}
	}
	if (FindGround(SlamOrigin, GroundTelegraphLocation) && (Move || Radius > 0.f))
	{
		const float ThroughImpact = Duration + (bGuardSlamTelegraph ? .10f : EnemyType == ERogueliteEnemyType::Runner ? 0.f : .07f);
		SetPrimaryWarning(Move ? ARoguelitePresentation::ChargeLane(GetWorld(), GroundTelegraphLocation, AttackDirection, CommittedChargeTravel, Move->ContactRadius, Limit, Duration)
			: ARoguelitePresentation::Telegraph(GetWorld(), GroundTelegraphLocation, AttackDirection, Radius, HalfAngle, ThroughImpact));
	}
	RecordOffensiveWarning();
	if (Pattern == EPattern::None)
		RogueExpedition::Sound(this, Move ? TEXT("Charge") : IsRay() ? TEXT("Bow") :
			IsAirborneFoe() ? TEXT("Dive") : TEXT("Hammer"), GetActorLocation());
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] WINDUP type=%s duration=%.2f radius=%.0f angle=%.0f"), *GetEnemyLabel(), Duration, Radius, HalfAngle);
}

FVector ARogueliteEnemy::GetHeadAimPoint() const
{
	return HeadMesh->GetComponentLocation();
}

float ARogueliteEnemy::GetHeadHitRadius() const
{
	const FVector Size = HeadMesh->GetComponentTransform().GetScale3D().GetAbs() * HeadMesh->GetStaticMesh()->GetBoundingBox().GetExtent();
	return float(FMath::Min3(Size.X, Size.Y, Size.Z));
}

bool ARogueliteEnemy::TraceHeadZone(const FVector& Start, const FVector& End, FVector& HitPoint) const
{
	if (IsDevice() || bSubmerged) return false;
	// Local-space boxes follow the same scaled, animated cuboids the player sees.
	auto IntersectPart = [&](const UStaticMeshComponent* Part, float& Time)
	{
		if (!Part || !Part->GetStaticMesh()) return false;
		const FTransform& Pose = Part->GetComponentTransform();
		FVector LocalHit, Normal;
		return FMath::LineExtentBoxIntersection(Part->GetStaticMesh()->GetBoundingBox(),
			Pose.InverseTransformPosition(Start), Pose.InverseTransformPosition(End),
			FVector::ZeroVector, LocalHit, Normal, Time);
	};
	float HeadTime = 1.f, BodyTime = 1.f;
	if (!IntersectPart(HeadMesh, HeadTime)) return false;
	if (IntersectPart(BodyMesh, BodyTime) && BodyTime < HeadTime) return false;
	HitPoint = FMath::Lerp(Start, End, HeadTime);
	return true;
}

bool ARogueliteEnemy::IsVolleyRing() const
{
	return EnemyType == ERogueliteEnemyType::Stormcaller && bRingVolley;
}

int32 ARogueliteEnemy::ProjectileCount() const
{
	return IsVolleyRing() ? 12 : IsGuard() ? 5 :
		(EnemyType == ERogueliteEnemyType::TideCaster || EnemyType == ERogueliteEnemyType::DeepLantern ? 3 : 1);
}

bool ARogueliteEnemy::IsRay() const
{
	if (Pattern != EPattern::None) return Pattern == EPattern::Beam;
	// The core changes pose 100 ms before impact. Keep the melee
	// classification through that last interval for the precise dodge check.
	if (EnemyType == ERogueliteEnemyType::ZeroCore && WindupRadius > 0.f) return false;
	return IsRanged() && !bGuardSlamTelegraph && !bRunnerLunging;
}

void ARogueliteEnemy::AddWarning(AActor* Effect)
{
	if (!Effect) return;
	if (auto* Warning = Cast<ARoguelitePresentation>(Effect)) Warning->HoldWarning(this);
	AdditionalWarnings.Add(Effect);
}

float ARogueliteEnemy::ProjectileAngle(int32 Index) const
{
	if (IsVolleyRing()) return 30.f * Index;
	const int32 Count = ProjectileCount();
	return (Index-(Count-1)*.5f) * (Count==3 ? 20.f : 15.f);
}

float ARogueliteEnemy::ProjectileSpeed() const
{
	return EnemyType == ERogueliteEnemyType::HoverArcher ? 630.f : IsVolleyRing() ? 575.f : 685.f;
}

float ARogueliteEnemy::ProjectileTravel() const
{
	if (!bPreviewSpecies) return ProjectileSpeed()*ARogueliteHostileProjectile::TravelSeconds;
	return 790.f - float(FVector::Dist2D(GetActorLocation(),ProjectileMuzzle()));
}

FVector ARogueliteEnemy::ProjectileMuzzle() const
{
	if (EnemyType == ERogueliteEnemyType::HoverArcher) return GetActorLocation();
	return GetActorLocation()+AttackDirection*(ProjectileCount()>1 ? 0.f : 75.f)+FVector(0,0,8);
}

bool ARogueliteEnemy::HasMuzzleClearance(const AActor* Hero) const
{
	if (EnemyType == ERogueliteEnemyType::HoverArcher) return true;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyMuzzle),false,this);
	if (Hero) Query.AddIgnoredActor(Hero);
	return !GetWorld()->SweepTestByChannel(GetActorLocation(),ProjectileMuzzle(),FQuat::Identity,
		ECC_Visibility,FCollisionShape::MakeSphere(ARogueliteHostileProjectile::Radius),Query);
}

void ARogueliteEnemy::MakeVolleyWarning()
{
	const int32 Count = ProjectileCount();
	const float Length = bPreviewSpecies ? 790.f : IsGuard() ? 1375.f : RogueEnemyV8::Attack(EnemyType).Range;
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector Direction = AttackDirection.RotateAngleAxis(ProjectileAngle(I), FVector::UpVector);
		auto* Warning = ARoguelitePresentation::ChargeLane(GetWorld(), GroundTelegraphLocation,
			Direction, Length, Count == 1 ? 18.f : 11.f, Length, WindupDuration, true);
		if (!I) SetPrimaryWarning(Warning);
		else AddWarning(Warning);
	}
}

void ARogueliteEnemy::BeginVolley()
{
	const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player) return;
	const bool bRing = EnemyType == ERogueliteEnemyType::Stormcaller && GuardAttackSequence % 2 == 1;
	const auto& Row = RogueEnemyV8::Attack(EnemyType, false, bRing);
	const float Windup = WarningTime(Row.Windup);
	if (!ReserveAttack(Windup, 0.f)) return;
	bRingVolley = bRing;
	bGuardCleave = false;
	bMeleeTelegraph = true;
	++GuardAttackSequence;
	StartAttackPresentation(Windup, 0.f, 0.f);
	MakeVolleyWarning();
	const FVector Muzzle = ProjectileMuzzle();
	ShotDirection = FRotator((TargetPosition(*Player) - Muzzle).Rotation().Pitch, AttackDirection.Rotation().Yaw, 0).Vector();
	NextAttackTime = AttackStarted + Row.StartPeriod;
	if (EnemyType == ERogueliteEnemyType::Stormcaller && BossPhase >= 3)
		NextAttackTime = AttackStarted + Windup + Row.HitRecovery;
	GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::ReleaseVolley, WindupDuration, false);
}

void ARogueliteEnemy::ReleaseVolley()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::ReleaseVolley)) return;
	const bool bRing = IsVolleyRing();
	const int32 Count = ProjectileCount();
	const FVector Muzzle = ProjectileMuzzle();
	if (!HasMuzzleClearance(UGameplayStatics::GetPlayerCharacter(this,0)))
	{
		CancelCommittedAttack();
		return;
	}
	RecordRelease();
	bMeleeTelegraph = false;
	ClearTelegraph();
	StrikeStarted = GetWorld()->GetTimeSeconds();
	RecoveryUntil = StrikeStarted + RogueEnemyV8::Attack(EnemyType, false, bRing).HitRecovery;
	if (EnemyType == ERogueliteEnemyType::TwinRoller) ++CombatCycle;
	if (EnemyType == ERogueliteEnemyType::Stormcaller)
	{
		bNextStep = BossPhase < 3 || bRing;
		if (EncounterDepth() >= 4 && bRing) bExtraStrike = true;
	}
	TSharedPtr<bool> GroupContact;
	bool bLaunched = false;
	if (Count > 1 && RogueV8::UseBehavior()) GroupContact = MakeShared<bool>(false);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const FVector Direction = ShotDirection.RotateAngleAxis(ProjectileAngle(Index), FVector::UpVector);
		// A ring radiates from the body. No projectile can start behind a nearby wall.
		if (auto* Bolt = GetWorld()->SpawnActor<ARogueliteHostileProjectile>(Muzzle, Direction.Rotation()))
		{
			Bolt->Launch(this, Direction, ProjectileSpeed(), TouchDamage, GroupContact);
			bLaunched = true;
		}
	}
	if (bLaunched) RecordProjectileLaunch();
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Hit"), Muzzle, .45f);
}

void ARogueliteEnemy::BeginRamCharge()
{
	const auto& Row = RogueEnemyV8::Attack(EnemyType, true);
	const float Windup = WarningTime(RogueV8::UseBehavior() ? Row.Windup : EnemyType == ERogueliteEnemyType::ForgeCharger ? .68f : .85f);
	if (!ReserveAttack(Windup, ChargeMove(EnemyType)->Duration)) return;
	bMeleeTelegraph = true;
	bGuardCleave = false;
	++GuardAttackSequence;
	StartAttackPresentation(Windup, 0.f, 0.f);
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : 2.7f);
	GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::ReleaseRamCharge, WindupDuration, false);
}

void ARogueliteEnemy::ReleaseRamCharge()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::ReleaseRamCharge)) return;
	RecordRelease();
	ClearTelegraph();
	bMeleeTelegraph = false;
	StrikeStarted = GetWorld()->GetTimeSeconds();
	RecoveryUntil = StrikeStarted + 1.30f;
	const FChargeMove& Move = *ChargeMove(EnemyType);
	float WallLimit;
	const float Travel = ClearChargeDistance(this, AttackDirection, CommittedChargeTravel, Move.ContactRadius, WallLimit);
	if (RogueV8::UseBehavior()) RecoveryUntil = StrikeStarted + Travel / Move.Speed + RogueEnemyV8::Attack(EnemyType, true).MissRecovery;
	bHitWall |= Travel + 2.f < CommittedChargeTravel;
	CommittedChargeTravel = Travel;
	if (EnemyType == ERogueliteEnemyType::IronRam && (BossPhase >= 3 || EncounterDepth() >= 4))
	{
		bFollowThrough = !bFollowThrough;
		if (bFollowThrough)
		{
			RecoveryUntil = StrikeStarted + Travel / Move.Speed + .48f;
			NextAttackTime = RecoveryUntil;
		}
	}
	if (Travel > 1) StartLunge(Move.Speed, Travel / Move.Speed);
	else ResolveChargeImpact();
	PerformMeleeAttack();
}

void ARogueliteEnemy::BeginMeleeAttack()
{
	if (bDead || IsTelegraphing()) return;
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	const bool bBulwark = IsShieldBearer();
	const bool bChain = EnemyType == ERogueliteEnemyType::ChainWarden;
	const bool Mite = EnemyType == ERogueliteEnemyType::RuinsMite;
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	const float Windup = WarningTime(RogueV8::UseBehavior() ? Row.Windup : Mite ? .26f : bBulwark ? .82f : bRunner ? .38f : .50f);
	const float Active = Mite ? MiteBite.Duration : bRunner ? RunnerLungeDuration : 0.f;
	if (!ReserveAttack(Windup + (Active > 0.f ? 0.f : .07f), Active)) return;
	bMeleeTelegraph = true;
	const float Radius = bChain ? 310.f : bBulwark ? Row.Range + 15.f : bRunner ? 280.f : RogueV8::UseBehavior() && !Mite ? 195.f : 145.f;
	StartAttackPresentation(Windup, Radius, bChain ? 114.f : bBulwark ? 105.0f : bRunner ? 25.0f : 70.0f);
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : bRunner ? 1.05f : 1.25f);
	GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::BeginMeleeStrike, WindupDuration, false);
}

void ARogueliteEnemy::BeginMeleeStrike()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::BeginMeleeStrike)) return;
	bMeleeTelegraph = false;
	StrikeStarted = GetWorld()->GetTimeSeconds();
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	RecoveryUntil = StrikeStarted + (bRunner ? RunnerLungeDuration + 0.28f : 0.44f);
	if (EnemyType == ERogueliteEnemyType::RuinsMite)
	{
		RecordRelease();
		float WallLimit;
		const float Travel = ClearChargeDistance(this, AttackDirection, CommittedChargeTravel, MiteBite.ContactRadius, WallLimit);
		CommittedChargeTravel = Travel;
		if (Travel > 1 && HasLungeFloor(Travel)) StartLunge(MiteBite.Speed, Travel / MiteBite.Speed);
		PerformMeleeAttack();
	}
	else if (bRunner)
	{
		RecordRelease();
		if (HasLungeFloor(RunnerLungeSpeed * RunnerLungeDuration)) StartLunge(RunnerLungeSpeed, RunnerLungeDuration);
		PerformMeleeAttack();
	}
	else
	{
		if (RogueV8::UseBehavior() && EnemyType == ERogueliteEnemyType::Grunt)
		{
			float WallLimit;
			const float Step = ClearChargeDistance(this, AttackDirection, 50.f, 0.f, WallLimit);
			if (Step > 1 && HasLungeFloor(Step)) StartLunge(Step / .07f, .07f);
		}
		// Damage occurs when the fist reaches full extension, after the visible windup has finished.
		GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::PerformMeleeAttack, 0.07f, false);
	}
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] STRIKE type=%s recovery=%.2f"), *GetEnemyLabel(), GetRecoveryRemaining());
}

void ARogueliteEnemy::PerformMeleeAttack()
{
	if (bDead || !CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (!bReleaseRecorded)
	{
		if (DelayRelease(&ARogueliteEnemy::PerformMeleeAttack)) return;
		// The fist should be extended on contact. Timer quantization and
		// release spacing cannot consume part of the counterattack window.
		StrikeStarted = GetWorld()->GetTimeSeconds() - .07;
		RecordRelease();
	}
	if (ActiveTelegraph.IsValid()) ClearTelegraph();
	if (RogueV8::UseBehavior() && !IsGuard() && !NextCharge())
	{
		const auto& Row = RogueEnemyV8::Attack(EnemyType);
		const float Active = EnemyType == ERogueliteEnemyType::RuinsMite ? MiteBite.Duration
			: EnemyType == ERogueliteEnemyType::Runner ? RunnerLungeDuration : .07f;
		RecoveryUntil = StrikeStarted + Active + (bAttackHitPlayer ? Row.HitRecovery : Row.MissRecovery);
	}
	const bool bBroadStrike = IsShieldBearer() || EnemyType == ERogueliteEnemyType::ChainWarden;
	const FChargeMove* Move = ChargeMove(EnemyType);
	const float Range = Move ? Move->ContactRadius : bBroadStrike ? WindupRadius : LightContactRadius;
	if (bBroadStrike)
		ARoguelitePresentation::SweepTrail(GetWorld(), GroundTelegraphLocation + FVector(0,0,35), AttackDirection, Range, -WindupAngle, WindupAngle, true, true);
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	const bool bMoving = Move || bRunner;
	const FVector Current = GetActorLocation();
	const FVector Prior = bMoving ? PreviousContact : Current;
	PreviousContact = Current;
	// A slow frame can carry a charging body right past a target. Only
	// sweep the distance actually travelled since the previous sample,
	// never the entire forecast path or the far side of a wall.
	auto ContactAt = [&](const FVector& Position)
	{
		const FVector Delta = Current-Prior;
		const double LengthSq = Delta.SizeSquared2D();
		const double T = LengthSq > UE_KINDA_SMALL_NUMBER ?
			FMath::Clamp(((Position.X-Prior.X)*Delta.X+(Position.Y-Prior.Y)*Delta.Y)/LengthSq,0.,1.) : 1.;
		return Prior + Delta*T;
	};
	if (bMoving && !bEscortHit)
	{
		FVector Escort;
		if (GetEscortTarget(Escort)) TryHitEscort(ContactAt(Escort),Range,Move ? 180.f : WindupAngle);
	}
	else if (!bMoving) TryHitEscort(Current, Range, WindupAngle);
	if (bDead || bAttackHitPlayer || (bRunner && GetWorld()->GetTimeSeconds()-StrikeStarted < RunnerContactDelay)) return;
	auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
	if (!Player || Player->IsDead()) return;
	const FVector Position = Player->GetActorLocation();
	const FVector Contact = ContactAt(Position);
	if (FVector::DistSquared2D(Position,Contact) > FMath::Square(Range) ||
		FMath::Abs(Position.Z-Contact.Z)>140.f || !HasLine(Contact,Position,Player)) return;
	if (Move)
	{
		// Compare soles, not capsule centres. The low tide-side decks are
		// already high enough to let a bank wheel pass underneath the player.
		if (EnemyType == ERogueliteEnemyType::GateRoller &&
			Position.Z - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() >
			SlamOrigin.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 47.f) return;
		const FVector Offset = Position - SlamOrigin;
		const FVector Closest = AttackDirection * FMath::Clamp(FVector::DotProduct(Offset, AttackDirection), 0.0, double(CommittedChargeTravel));
		if (FVector::DistSquared2D(Offset, Closest) > FMath::Square(Move->ContactRadius)) return;
	}
	else if (!IsPlayerInAttackArc(WindupAngle) || FVector::DistSquared2D(Position,SlamOrigin)>FMath::Square(WindupRadius)) return;
	bAttackHitPlayer = true;
	HitHero(*Player, IsGuard() && BossPhase >= 2 ? 5.f : TouchDamage, Contact, !IsHeavy());
	if (RogueV8::UseBehavior() && !bHitWall && !bFollowThrough)
	{
		const auto& Row = RogueEnemyV8::Attack(EnemyType, EnemyType == ERogueliteEnemyType::IronRam);
		RecoveryUntil += Row.HitRecovery - Row.MissRecovery;
	}
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] DAMAGE type=%s amount=%.1f"), *GetEnemyLabel(), TouchDamage);
}

void ARogueliteEnemy::StartLunge(float Speed, float Duration)
{
	// Native root motion sweeps against walls and retains its travel distance across frame rates.
	auto Motion = MakeShared<FRootMotionSource_ConstantForce>();
	Motion->InstanceName = TEXT("EnemyLunge");
	Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
	Motion->Priority = 100;
	Motion->Force = AttackDirection * Speed;
	Motion->Duration = Duration;
	Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::SetVelocity;
	Motion->FinishVelocityParams.SetVelocity = FVector::ZeroVector;
	GetCharacterMovement()->ApplyRootMotionSource(Motion);
	bRunnerLunging = true;
	GetWorldTimerManager().SetTimer(RunnerLungeTimer, this, &ARogueliteEnemy::FinishRunnerLunge, Duration, false);
}

void ARogueliteEnemy::FinishRunnerLunge()
{
	if (!bRunnerLunging) return;
	const auto* Move = ChargeMove(EnemyType);
	if (Move || EnemyType == ERogueliteEnemyType::Runner)
	{
		PerformMeleeAttack();
		if (!bRunnerLunging) return;
		if (RogueV8::UseBehavior())
		{
			const auto& Row = RogueEnemyV8::Attack(EnemyType, EnemyType == ERogueliteEnemyType::IronRam);
			const float Rest = bFollowThrough ? .48f : bAttackHitPlayer ? Row.HitRecovery : Row.MissRecovery;
			RecoveryUntil = GetWorld()->GetTimeSeconds() + Rest;
			if (bFollowThrough) NextAttackTime = RecoveryUntil;
		}
	}
	bRunnerLunging = false;
	GetCharacterMovement()->RemoveRootMotionSource(TEXT("EnemyLunge"));
	GetWorldTimerManager().ClearTimer(RunnerLungeTimer);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->ClearAccumulatedForces();
	if (ChargeMove(EnemyType) && EnemyType != ERogueliteEnemyType::RuinsMite) ResolveChargeImpact();
}

void ARogueliteEnemy::ResolveChargeImpact()
{
	// A forecast wall can be removed, or the attacker can stop short at a
	// ledge. Check the final swept capsule before granting a punish window.
	const float Reach = FMath::Clamp(ChargeMove(EnemyType)->Speed * GetWorld()->GetDeltaSeconds() + 4.f, 8.f, 45.f);
	float Limit;
	bHitWall = ClearChargeDistance(this, AttackDirection, Reach, 0.f, Limit) < Reach;
	if (!bHitWall) return;
	RecoveryUntil = GetWorld()->GetTimeSeconds() + 1.8f;
	if (EnemyType == ERogueliteEnemyType::MoltenRam) ArmorOpenUntil = RecoveryUntil;
	if (bFollowThrough) NextAttackTime = RecoveryUntil;
	RogueExpedition::Sound(this, TEXT("Hammer"), GetActorLocation());
	const auto Style = RogueEnemySignals::Read(GetWorld());
	ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() - FVector(0, 0, 45), 165.f, Style.Flash(Style.Counter()));
}

void ARogueliteEnemy::Configure(ERogueliteEnemyType NewType, float WorldPressure, int32 FloorNumber)
{
	if (bAttackReserved || IsTelegraphing() || Pattern != EPattern::None || bRunnerLunging) CancelCommittedAttack();
	if (Mechanism.IsValid() || !WedgeParts.IsEmpty()) RemoveEncounterEffects();
	ResetModel();
	EnemyType = NewType;
	bPreviewSpecies = false;
	bTrainingDummy = false;
	DeviceKind = EDevice::None;
	bGuardCleave = bRingVolley = bHitWall = bAttackHitPlayer = false;
	PatternDuration = PatternUntil = LastLinkAt = NextPulse = CommittedChargeTravel = 0.f;
	RecoveryUntil = HitReactionUntil = 0.f;
	StrikeStarted = -100.f;
	SideSign = 1;
	BossPhase = 1;
	LockedWedges = GuardAttackSequence = CombatCycle = DiveNumber = SupportIndex = 0;
	AllyTarget.Reset();
	LastAlly.Reset();
	NextSupport = NextPreview = 0.f;
	bNextStep = bExtraStrike = bFollowThrough = bDevicePlaced = bEscortsCalled = false;
	StaggerPoints = Barrier = SlowFraction = WedgeHold = RouteStrength = DrenchStrength = 0.f;
	SlowSources.Reset();
	ArmorOpenUntil = TurnReadyAt = -1.f;
	BankDirection = FVector::ZeroVector;
	bCommittedBlow = false;
	StunUntil = PoiseUntil = WedgeRestUntil = SlowUntil = DrenchedUntil = -1.f;
	AlertUntil = -1.f;
	bSubmerged = bStaggerQueued = bWedgeLit = bRequireRelease = false;
	const auto& Spec = RogueEnemyV8::Spec(EnemyType);
	MaxHealth = Health = Spec.BaseHealth;
	TouchDamage = Spec.BaseDamage;
	MoveSpeed = Spec.MoveSpeed;
	FLinearColor Tint(0.85f, 0.075f, 0.06f, 1.0f);
	VisualBaseScale = FVector::OneVector;
	switch (EnemyType)
	{
	case ERogueliteEnemyType::WindDiver:
		Tint = FLinearColor(.075f,.62f,.55f); break;
	case ERogueliteEnemyType::HoverArcher:
		Tint = FLinearColor(.57f,.15f,.80f); break;
	case ERogueliteEnemyType::RuinsMite:
		VisualBaseScale = FVector(.86f,1.0f,.63f); Tint = FLinearColor(.18f,.55f,.16f); break;
	case ERogueliteEnemyType::TideCaster:
		VisualBaseScale = FVector(.85f,1.05f,1.3f); Tint = FLinearColor(.28f,.21f,.85f); break;
	case ERogueliteEnemyType::ForgeCharger:
		VisualBaseScale = FVector(1.3f,1.16f,.91f); Tint = FLinearColor(.80f,.14f,.035f); break;
	case ERogueliteEnemyType::Runner:
		VisualBaseScale = FVector(0.78f, 0.78f, 1.05f);
		Tint = FLinearColor(1.0f, 0.38f, 0.035f, 1.0f);
		break;
	case ERogueliteEnemyType::Guard:
		VisualBaseScale = FVector(1.55f);
		Tint = FLinearColor(0.45f, 0.08f, 0.78f, 1.0f);
		break;
	case ERogueliteEnemyType::Shooter:
		VisualBaseScale = FVector(.82f, .82f, 1.18f); Tint = FLinearColor(.04f, .72f, .85f); break;
	case ERogueliteEnemyType::Bulwark:
		VisualBaseScale = FVector(1.28f, 1.33f, 1.15f); Tint = FLinearColor(.48f, .62f, .09f); break;
	case ERogueliteEnemyType::Stormcaller:
		VisualBaseScale = FVector(1.24f, 1.32f, 1.72f); Tint = FLinearColor(.10f, .57f, 1.0f); break;
	case ERogueliteEnemyType::IronRam:
		VisualBaseScale = FVector(1.82f, 1.60f, 1.45f); Tint = FLinearColor(.95f, .22f, .035f); break;
	case ERogueliteEnemyType::RootWhip:
		VisualBaseScale = FVector(1.04, 1.15, .96); Tint = FLinearColor(.17f,.43f,.125f); break;
	case ERogueliteEnemyType::BellKeeper:
		VisualBaseScale = FVector(.82, .85, 1.22); Tint = FLinearColor(.87f,.33f,.037f); break;
	case ERogueliteEnemyType::SeedLobber:
		VisualBaseScale = FVector(1.04, 1.08, .84); Tint = FLinearColor(.45f,.28f,.12f); break;
	case ERogueliteEnemyType::GateRoller: case ERogueliteEnemyType::TwinRoller:
		VisualBaseScale = FVector(1.15, 1.06, 1.02) * (IsElite() ? 1.27f : 1.f);
		Tint = FLinearColor(.095f,.39f,.485f); break;
	case ERogueliteEnemyType::MistMage: case ERogueliteEnemyType::DeepLantern:
		VisualBaseScale = FVector(.91, .96, 1.31) * (IsElite() ? 1.22f : 1.f);
		Tint = FLinearColor(.13f,.19f,.57f); break;
	case ERogueliteEnemyType::WaterAmbusher:
		VisualBaseScale = FVector(.94, .79, .83); Tint = FLinearColor(.03f,.55f,.56f); break;
	case ERogueliteEnemyType::Riveter:
		VisualBaseScale = FVector(1.11,1.04,.95); Tint = FLinearColor(.74f,.29f,.055f); break;
	case ERogueliteEnemyType::CoreMender: case ERogueliteEnemyType::MasterMender:
		VisualBaseScale = FVector(.87,1.01,1.11) * (IsElite() ? 1.29f : 1.f);
		Tint = FLinearColor(.055f,.48f,.35f); break;
	case ERogueliteEnemyType::ChainWarden:
		VisualBaseScale = FVector(1.23, 1.31, 1.35); Tint = FLinearColor(.38f,.095f,.048f); break;
	case ERogueliteEnemyType::BannerBulwark:
		VisualBaseScale = FVector(1.43,1.45,1.36); Tint = FLinearColor(.53f,.12f,.06f); break;
	case ERogueliteEnemyType::WindAlpha:
		VisualBaseScale = FVector(1.2); Tint = FLinearColor(.06f,.51f,.48f); break;
	case ERogueliteEnemyType::MoltenRam:
		VisualBaseScale = FVector(1.51,1.35,1.21); Tint = FLinearColor(.53f,.075f,.032f); break;
	case ERogueliteEnemyType::ZeroCore:
		VisualBaseScale = FVector(1.84); Tint = FLinearColor(.08f,.19f,.28f); break;
	default:
		break;
	}
	if (!IsGuard() && !IsDevice())
	{
		// Floor-less combat fixtures intentionally request very durable or fragile targets.
		Health *= FloorNumber > 0 ? FMath::Clamp(WorldPressure, .1f, 1.35f) : FMath::Max(.01f, WorldPressure);
		MaxHealth = Health;
		if (!RogueV8::UseReferenceStats()) TouchDamage *= WorldPressure;
		if (FloorNumber > 0 && RogueV8::UseReferenceStats() && RogueEnemyV8::ReferenceVitals(EnemyType, FloorNumber, Health, TouchDamage))
			MaxHealth = Health;
		MoveSpeed *= FMath::Min(1.55f, 1.0f + (WorldPressure - 1.0f) * 0.2f);
	}
	ShieldMesh->SetVisibility(IsShieldBearer() || EnemyType == ERogueliteEnemyType::Guard);
	LauncherMesh->SetVisibility(IsRanged());
	LeftHornMesh->SetVisibility(EnemyType == ERogueliteEnemyType::Stormcaller || EnemyType == ERogueliteEnemyType::IronRam || EnemyType == ERogueliteEnemyType::ForgeCharger || EnemyType == ERogueliteEnemyType::TideCaster);
	RightHornMesh->SetVisibility(LeftHornMesh->IsVisible());
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	VisualBaseLocation = FVector(0, 0, (VisualBaseScale.Z - 1.0f) * 60.0f);
	EnemyVisualRoot->SetRelativeLocation(VisualBaseLocation);
	EnemyVisualRoot->SetRelativeScale3D(VisualBaseScale);
	SetFlightModel(IsAirborneFoe());
	PartTints.Reset();
	for (int32 Index = 0; Index < VisualParts.Num(); ++Index)
	{
		const FLinearColor Color = Index == 6 ? FLinearColor(1.0f, 0.88f, 0.35f)
			: Tint * ((Index == 2 || Index == 3) ? 0.72f : ((Index == 4 || Index == 5) ? 0.44f : 1.0f));
		PartTints.Add(Color);
		if (bFlightMesh && Index < 4) continue;
		if (UMaterialInterface* Material = EnemyTintMaterial(Index==6))
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(VisualParts[Index]->GetMaterial(0));
			if (!MID) MID = VisualParts[Index]->CreateDynamicMaterialInstance(0, Material);
			if (MID)
			{
				MID->SetVectorParameterValue(TEXT("Tint"), Color);
				if (Index == 6)
				{
					VisualParts[Index]->SetCastShadow(false);
					MID->SetScalarParameterValue(TEXT("Opacity"),.91f);
				}
			}
		}
	}
	MakeSpeciesModel();
}

void ARogueliteEnemy::ReceiveDamage(float Damage, AActor* DamageCauser)
{
	if (!CanTakeCombatHit() || Damage <= 0.f || !FMath::IsFinite(Damage)) return;
	if (bTrainingDummy && IsDevice())
	{
		if (auto* Source = Cast<ARogueliteEnemy>(GetOwner()))
			if (DamageCauser && DamageCauser->IsA<ARoguelitePlayerCharacter>()) Source->PracticeDeviceHit(*this);
		return;
	}
	if (bPreviewSpecies)
	{
		float IgnoredStagger = 0.f;
		AdjustPracticeHit(DamageCauser,Damage,IgnoredStagger);
		PracticeHit(DamageCauser);
	}
	else if (!bTrainingDummy && IsFrontalShieldHit(DamageCauser))
	{
		Damage *= .8f;
		if (EnemyType == ERogueliteEnemyType::BannerBulwark && Mechanism.IsValid() && AllyTarget.IsValid() &&
			IsValidSupport(AllyTarget.Get()) && !AllyTarget->IsShieldBearer())
		{
			const float Diverted = Damage * .45f;
			Damage -= Diverted;
			AllyTarget->ReceiveDamage(Diverted, DamageCauser);
		}
	}
	if (GetBarrier() > 0.f)
	{
		const float Absorbed = FMath::Min(Damage, Barrier);
		Barrier -= Absorbed;
		Damage -= Absorbed;
		if (Barrier <= 0.f)
		{
			const auto Style = RogueEnemySignals::Read(GetWorld());
			ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation(), 80, Style.Flash(Style.Ward()));
		}
	}
	if (auto* Hero = Cast<ARoguelitePlayerCharacter>(DamageCauser))
	{
		RogueJourney::Complete(Hero, ERogueLesson::Hit);
		if (Hero->IsManualAiming()) RogueJourney::Complete(Hero, ERogueLesson::Aim);
		if (IsInAirRecovery()) RogueJourney::Complete(Hero, ERogueLesson::AirCounter);
		if (bTrainingDummy) Hero->SetStatusMessage(FString::Printf(TEXT("练习命中 %.1f · 不产生经验或金币"), Damage));
	}
	const float PreviousHealth = Health;
	Health = bTrainingDummy ? MaxHealth : FMath::Max(0.0f, Health - Damage);
	if (IsGuard() && !bTrainingDummy) UpdateBossHealth(PreviousHealth);
	if (DamageCauser)
	{
		HitReactionDirection = GetActorTransform().InverseTransformVectorNoScale(
			(GetActorLocation() - DamageCauser->GetActorLocation()).GetSafeNormal2D());
	}
	// Presentation recoils without cancelling an attack, moving the collider, or extending the cooldown.
	// Repeated hits therefore cannot permanently stun an enemy or postpone its committed strike.
	HitReactionUntil = GetWorld()->GetTimeSeconds() + 0.16f;
	if (Health <= 0.0f) Die();
	else
	{
		ARoguelitePresentation::Impact(GetWorld(), GetActorLocation(), -GetActorTransform().TransformVectorNoScale(HitReactionDirection));
		ARoguelitePresentation::Sound(GetWorld(), TEXT("Hit"), GetActorLocation(), 0.45f);
	}
}

FString ARogueliteEnemy::GetEnemyLabel() const
{
	if (DeviceKind == EDevice::PracticeWedge) return TEXT("演练楔标");
	if (IsDevice()) return DeviceKind == EDevice::Spikes ? TEXT("延时钉阵") : DeviceKind == EDevice::Flag ? TEXT("护卫旗帜") : TEXT("雾灯");
	if (bTrainingDummy && !bPreviewSpecies) return TEXT("练习靶");
	return SpeciesName(EnemyType);
}

FString ARogueliteEnemy::GetAttackWarning() const
{
	switch (Pattern)
	{
	case EPattern::Roots: return TEXT("分段根刺");
	case EPattern::Seed: return TEXT("石籽爆裂");
	case EPattern::Spikes: return TEXT("延时钉阵");
	case EPattern::Emerge: return TEXT("破水扑袭");
	case EPattern::Ward: return TEXT("响铃护盾");
	case EPattern::Repair: return TEXT("炉芯修补");
	case EPattern::Fog: return TEXT("召唤雾灯");
	case EPattern::Banner: return TEXT("立旗召卫");
	case EPattern::Arc: return PatternStart.Y > RoomGround().Y ? TEXT("东岸电弧") : TEXT("西岸电弧");
	case EPattern::Vent: return PatternStart.Y > RoomGround().Y ? TEXT("东炉喷气") : TEXT("西炉喷气");
	case EPattern::Beam: return TEXT("跨区射线");
	case EPattern::Leg: return TEXT("机臂冲锋");
	case EPattern::Step: return EnemyType == ERogueliteEnemyType::Stormcaller ? TEXT("跨岸移位") :
		EnemyType == ERogueliteEnemyType::ZeroCore ? TEXT("远端圆震") : TEXT("踏步逼近");
	case EPattern::Roll: return PatternStart.Y > RoomGround().Y ? TEXT("东闸滚轮") : TEXT("西闸滚轮");
	default: break;
	}
	using E = ERogueliteEnemyType;
	switch (EnemyType)
	{
	case E::WindDiver: return TEXT("锁点俯冲");
	case E::WindAlpha: return DiveNumber % 2 == 0 ? TEXT("领翼追击") : TEXT("领翼俯冲");
	case E::HoverArcher: return TEXT("悬翼点射");
	case E::Shooter: return TEXT("瞄准射击");
	case E::RuinsMite: return TEXT("近身撕咬");
	case E::TideCaster: case E::DeepLantern: return TEXT("三岔潮矢");
	case E::MistMage: return TEXT("雾灯飞矢");
	case E::ForgeCharger: case E::MoltenRam: return TEXT("直线突进");
	case E::GateRoller: return TEXT("沿岸滚行");
	case E::Stormcaller: return bRingVolley ? TEXT("环形弹幕") : TEXT("扇形弹幕");
	case E::IronRam: return bGuardCleave ? TEXT("重角横扫") : TEXT("直线冲锋");
	case E::ZeroCore:
		if (bMeleeTelegraph || (BossPhase >= 2 && !bGuardSlamTelegraph && WindupRadius <= 0.f)) return TEXT("扇形潮矢");
		return bGuardCleave ? TEXT("机臂横扫") : TEXT("核心圆震");
	case E::Guard: return bGuardCleave ? TEXT("扇形劈砍") : bExtraStrike ? TEXT("回响震击") : TEXT("范围震击");
	case E::Bulwark: case E::BannerBulwark: return TEXT("重盾横扫");
	case E::Runner: return TEXT("向前突袭");
	case E::ChainWarden: return TEXT("链锤横扫");
	case E::BellKeeper: case E::CoreMender: case E::MasterMender: return TEXT("应急飞弹");
	case E::RootWhip: return TEXT("分段根刺");
	case E::SeedLobber: return TEXT("石籽爆裂");
	case E::WaterAmbusher: return TEXT("破水扑袭");
	case E::Riveter: return TEXT("延时钉阵");
	case E::TwinRoller: return TEXT("闸口单发");
	default: return TEXT("近身打击");
	}
}

void ARogueliteEnemy::BeginGuardSlam()
{
	if (bDead || IsTelegraphing()) return;
	const bool bCore = EnemyType == ERogueliteEnemyType::ZeroCore;
	const bool bNextCleave = EnemyType == ERogueliteEnemyType::IronRam ||
		(bCore ? NextCoreMove() == ECoreMove::Sweep : (GuardAttackSequence + 1) % 2 == 0);
	const auto& Row = RogueEnemyV8::Attack(EnemyType, false, bNextCleave);
	const float Windup = WarningTime(RogueV8::UseBehavior() ? Row.Windup : bNextCleave ? 1.f : .9f);
	if (!ReserveAttack(Windup + .10f, 0.f)) return;
	bGuardSlamTelegraph = true;
	++GuardAttackSequence;
	bGuardCleave = bNextCleave;
	const float Radius = bCore ? (bGuardCleave ? 810.f : 500.f) : bGuardCleave ? 600.f : 320.f;
	StartAttackPresentation(Windup, Radius, bGuardCleave ? (bCore ? 67.f : 50.f) : 180.f);
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : 2.8f);
	GetWorldTimerManager().SetTimer(GuardSlamTimer, this, &ARogueliteEnemy::BeginGuardStrike, WindupDuration, false);
}

void ARogueliteEnemy::BeginGuardStrike()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::BeginGuardStrike)) return;
	bGuardSlamTelegraph = false;
	bCommittedBlow = true;
	StrikeStarted = GetWorld()->GetTimeSeconds();
	const auto& Row = RogueEnemyV8::Attack(EnemyType, false, bGuardCleave);
	RecoveryUntil = StrikeStarted + (RogueV8::UseBehavior() ? Row.MissRecovery : bGuardCleave ? .60f : .55f);
	GetWorldTimerManager().SetTimer(GuardSlamTimer, this, &ARogueliteEnemy::PerformGuardSlam, 0.10f, false);
}

void ARogueliteEnemy::PerformGuardSlam()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::PerformGuardSlam)) return;
	const auto& Card = RogueEnemyV8::Attack(EnemyType, false, bGuardCleave);
	StrikeStarted = GetWorld()->GetTimeSeconds() - .10;
	RecoveryUntil = StrikeStarted + (RogueV8::UseBehavior() ? Card.MissRecovery : bGuardCleave ? .60f : .55f);
	RecordRelease();
	bCommittedBlow = false;
	ClearTelegraph();
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const float Range = WindupRadius;
	if (Player && (!bGuardCleave || IsPlayerInAttackArc(WindupAngle)) && CanHitPlayer(Range)
		&& FVector::Dist2D(SlamOrigin, Player->GetActorLocation()) <= Range)
	{
		bAttackHitPlayer = true;
		HitHero(*Player, !bGuardCleave && (BossPhase >= 2 || EnemyType == ERogueliteEnemyType::ZeroCore) ? 5.f : TouchDamage, SlamOrigin);
		if (RogueV8::UseBehavior()) RecoveryUntil = StrikeStarted + Card.HitRecovery;
	}
	if (EnemyType == ERogueliteEnemyType::Guard)
	{
		bNextStep = BossPhase >= 2 && (BossPhase != 3 || bGuardCleave);
		if (!bGuardCleave && EncounterDepth() >= 4 && !bExtraStrike)
		{
			// The deep rule inserts a separately reserved second slam before the sweep.
			bExtraStrike = true;
			--GuardAttackSequence;
			bNextStep = false;
			NextAttackTime = RecoveryUntil = StrikeStarted + .46f;
		}
		else
		{
			bExtraStrike = false;
			if (!bGuardCleave && BossPhase >= 3)
			{
				bNextStep = false;
				RecoveryUntil = StrikeStarted + .46f;
				NextAttackTime = RecoveryUntil;
			}
		}
	}
	if (EnemyType == ERogueliteEnemyType::IronRam)
	{
		GuardAttackSequence = 0;
		bFollowThrough = false;
	}
	FVector Ground;
	if (FindGround(SlamOrigin, Ground))
	{
		if (bGuardCleave) ARoguelitePresentation::SweepTrail(GetWorld(), Ground + FVector(0, 0, 8), AttackDirection, Range, -WindupAngle, WindupAngle, true, true);
		else
		{
			const auto Style = RogueEnemySignals::Read(GetWorld());
			ARoguelitePresentation::Pulse(GetWorld(), Ground, Range, Style.Flash(Style.Threat()));
		}
	}
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Hit"), GetActorLocation(), 0.8f);
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] GUARD_STRIKE cleave=%d hit=%d"), bGuardCleave, bAttackHitPlayer);
}

void ARogueliteEnemy::UpdateVisuals(float DeltaSeconds)
{
	if (bDead)
	{
		const double RealNow = FPlatformTime::Seconds();
		const bool bPaused = UGameplayStatics::IsGamePaused(this);
		const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
		const bool bVictoryDeath = IsGuard() && Mode && Mode->IsRunOver();
		// Ordinary corpses freeze in the pause menu. A defeated guard can finish under the victory overlay.
		if (!bPaused || bVictoryDeath) DeathAge += bPaused ? float(RealNow - DeathRealTime) : DeltaSeconds;
		DeathRealTime = RealNow;
		const float T = FMath::Clamp(DeathAge / EnemyDeathDuration, 0.0f, 1.0f);
		if (EnemyType == ERogueliteEnemyType::ZeroCore) AnimateCoreShutdown(T);
		else
		{
			EnemyVisualRoot->SetRelativeLocation(VisualBaseLocation + FVector(0, 0, -48.0f * T));
			EnemyVisualRoot->SetRelativeRotation(FRotator(0, 0, 65.0f * T));
			EnemyVisualRoot->SetRelativeScale3D(VisualBaseScale * FMath::Lerp(1.0f, 0.06f, T * T));
		}
		if (T >= 1.0f) Destroy();
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float Windup = IsTelegraphing() ? GetAttackProgress() : 0.0f;
	const float ContactTime = IsGuard() ? 0.10f : 0.07f;
	const bool bPendingContact = !IsTelegraphing() && bAttackReserved && !bReleaseRecorded;
	const float StrikeAge = bPendingContact ? FMath::Min(Now - StrikeStarted,ContactTime) : Now - StrikeStarted;
	const bool bRecovering = (bPendingContact || GetRecoveryRemaining() > 0.f) && !IsTelegraphing();
	const float Extension = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(StrikeAge / ContactTime, 0.0f, 1.0f), 2.0f);
	const float Return = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp((StrikeAge - ContactTime) / 0.30f, 0.0f, 1.0f), 2.0f);
	const float Strike = bRecovering ? Extension * (1.0f - Return) : 0.0f;
	const float Recover = bRecovering ? FMath::Clamp(GetRecoveryRemaining() / (IsGuard() ? 0.60f : 0.44f), 0.0f, 1.0f) : 0.0f;
	const float Walk = !IsTelegraphing() && !bRecovering ? FMath::Min(GetVelocity().Size2D() / FMath::Max(1.f, MoveSpeed), 1.0f) : 0.0f;
	const float Step = FMath::Sin(Now * (EnemyType == ERogueliteEnemyType::Runner ? 18.0f : 12.0f)) * Walk;
	const float Hit = FMath::Clamp((HitReactionUntil - Now) / 0.16f, 0.0f, 1.0f);
	const float Pullback = IsTelegraphing() ? FMath::InterpEaseInOut(0.0f, 1.0f, Windup, 2.0f)
		: (bRecovering ? 1.0f - Extension : 0.0f);
	FVector RootLocation = VisualBaseLocation + FVector(0, 0, FMath::Abs(Step) * 2.5f - Pullback * 3.0f);
	RootLocation += HitReactionDirection * (Hit * 9.0f);
	EnemyVisualRoot->SetRelativeLocation(RootLocation);
	EnemyVisualRoot->SetRelativeRotation(FRotator(-Pullback * 9.0f + Strike * 15.0f - Hit * 8.0f, 0, HitReactionDirection.Y * Hit * 10.0f));
	EnemyVisualRoot->SetRelativeScale3D(VisualBaseScale);
	BodyMesh->SetRelativeRotation(FRotator(0, IsGuard() && bGuardCleave ? -Pullback * 32.0f + Strike * 38.0f : 0, 0));
	HeadMesh->SetRelativeRotation(FRotator(Pullback * 8.0f - Strike * 10.0f, 0, 0));
	LeftLegMesh->SetRelativeLocation(FVector(Step * 9.0f, -17, -45 + FMath::Max(0.0f, Step) * 5.0f));
	RightLegMesh->SetRelativeLocation(FVector(-Step * 9.0f, 17, -45 + FMath::Max(0.0f, -Step) * 5.0f));
	if (IsGuard())
	{
		const float Raise = Pullback * 67.0f + Recover * 5.0f;
		LeftFistMesh->SetRelativeLocation(FVector(8 - Pullback * 10 + Strike * 35, -39, -6 + Raise - Strike * 10));
		RightFistMesh->SetRelativeLocation(FVector(8 - Pullback * 10 + Strike * 35, 39, -6 + Raise - Strike * 10));
	}
	else
	{
		const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
		LeftFistMesh->SetRelativeLocation(FVector(8 - Pullback * 22 + Strike * (bRunner ? 44 : 18), -39 + Strike * 13, -6 + Pullback * 18 + Strike * 10));
		RightFistMesh->SetRelativeLocation(FVector(8 - Pullback * 30 + Strike * 58, 39 - Strike * 18, -6 + Pullback * 23 + Strike * 13));
	}
	if (IsAirborneFoe()) UpdateFlightPose(Now);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const float Visibility = Now < FoggedUntil && !HasVisibleWarning() && !HasActiveHazard() && !IsElite() && !IsGuard() ? .18f : 1.f;
	const bool bCounter = Visibility >= 1.f && HasCounterOpening();
	// Continue from the last pose during the committed 70/100 ms swing.
	const float PoseWindup = bPendingContact ? FMath::Sqrt(1.f-Extension) : Windup;
	AnimateSpecies(Now, DeltaSeconds, PoseWindup, Strike, Hit, bCounter);
	// Signal changes are independent of recoil. Keep the physical hit pose
	// intact when reduced flashing suppresses the white material response.
	const bool bCore = EnemyType == ERogueliteEnemyType::ZeroCore;
	const int32 SignalPart = bCore ? 1 : 6;
	if (!PartTints.IsValidIndex(SignalPart)) return;
	FLinearColor Signal = PartTints[SignalPart];
	if (bCore)
	{
		if (IsDamageLocked()) Signal = FLinearColor(.055f,.079f,.095f);
		else if (IsArmorExposed()) Signal = Style.Counter();
	}
	else if (bCounter) Signal = Style.Counter();
	else if (HasVisibleWarning() || HasActiveHazard())
	{
		if (Pattern == EPattern::Repair) Signal = Style.Repair();
		else if (Pattern == EPattern::Ward || Pattern == EPattern::Banner || Pattern == EPattern::Fog) Signal = Style.Ward();
		else if (Pattern != EPattern::Step) Signal = Style.Threat();
	}
	const float Brightness = Style.HitStrength(Hit);
	if (FMath::IsNearlyEqual(LastPaint, Brightness + Visibility * 2.f) && Signal == LastSignalTint) return;
	LastPaint = Brightness + Visibility * 2.f;
	LastSignalTint = Signal;
	for (int32 Index = 0; Index < VisualParts.Num() && Index < PartTints.Num(); ++Index)
	{
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(VisualParts[Index]->GetMaterial(0)))
		{
			const auto& Pigment = Index == SignalPart ? Signal : PartTints[Index];
			const float Flash = Index == SignalPart && (IsDamageLocked() || bCounter) ? 0.f : Brightness;
			MID->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(Pigment * Visibility, FLinearColor::White, Flash));
			if (Index == 6) MID->SetScalarParameterValue(TEXT("Opacity"),Visibility*.91f);
		}
	}
}

void ARogueliteEnemy::Die()
{
	if (bDead) return;
	bDead = true;
	CancelCommittedAttack();
	RemoveEncounterEffects();
	FlightMarker->SetVisibility(false);
	bMeleeTelegraph = bGuardSlamTelegraph = bRunnerLunging = false;
	GetWorldTimerManager().ClearTimer(GuardSlamTimer);
	GetWorldTimerManager().ClearTimer(MeleeTimer);
	GetWorldTimerManager().ClearTimer(RunnerLungeTimer);
	ClearTelegraph();
	SetActorEnableCollision(false);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	GetCharacterMovement()->ClearAccumulatedForces();
	DeathAge = 0.0f;
	DeathRealTime = FPlatformTime::Seconds();
	if (StatusVisual) StatusVisual->SetVisibility(false);
	for (auto& Fin : CounterFins) Fin->SetVisibility(false);
	if (EnemyType == ERogueliteEnemyType::ZeroCore) AnimateCoreShutdown(0.f);
	// Test fixtures disable live AI ticks. Re-enable presentation; lifespan also guarantees ordinary cleanup.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetActorTickEnabled(true);
	SetLifeSpan(EnemyDeathDuration);
	ARoguelitePresentation::Impact(GetWorld(), GetActorLocation(), GetActorForwardVector(), true);
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Kill"), GetActorLocation(), 0.65f);
	if (const auto* Dungeon = GetCombatDungeon(); Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId()))
	{
		for (const auto& Other : Dungeon->GetRooms()[Dungeon->GetActiveRoomId()].Enemies)
		{
			if (!Other.IsValid() || Other->AllyTarget.Get() != this) continue;
			if (Other->Pattern == EPattern::Repair || Other->Pattern == EPattern::Ward) Other->CancelCommittedAttack();
			else Other->StopSupport();
		}
	}
	if (IsDevice())
	{
		if (auto* Source = Cast<ARogueliteEnemy>(GetOwner()); IsValid(Source) && Source->Mechanism.Get() == this)
		{
			Source->Mechanism.Reset();
			if (DeviceKind == EDevice::Spikes) Source->CancelCommittedAttack();
			if (DeviceKind == EDevice::Flag) Source->StopSupport();
			if (DeviceKind == EDevice::Lamp && Source->EnemyType == ERogueliteEnemyType::DeepLantern)
				Source->WithdrawEscorts();
		}
		return;
	}
	if (IsGuard() && EnemyType != ERogueliteEnemyType::ZeroCore)
		if (auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0))) Hero->AddExperience(10);
	if (!IsGuard())
	{
		ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
		FRandomStream LootRandom(EncounterSeed() ^ 0x4c6f6f74);
		FVector DropOrigin = GetActorLocation();
		if (IsAirborneFoe()) DropOrigin = GetFlightLootOrigin();
		for (int32 Index = 0; Index < 2; ++Index)
		{
			const FVector Offset(LootRandom.FRandRange(-45.0f, 45.0f), LootRandom.FRandRange(-45.0f, 45.0f), 20.0f);
			if (ARoguelitePickup* XP = GetWorld()->SpawnActor<ARoguelitePickup>(DropOrigin + Offset, FRotator::ZeroRotator)) XP->Initialize(false, 1);
		}
		if (ARoguelitePickup* Gold = GetWorld()->SpawnActor<ARoguelitePickup>(DropOrigin + FVector(0, 30, 35), FRotator::ZeroRotator)) {
			const int32 Coins = LootRandom.RandRange(3, 5);
			Gold->Initialize(true, Coins);
			if (Mode) Mode->RecordGoldDrop(Coins);
		}
	}
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) GameMode->NotifyEnemyDefeated(this);
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] DEATH type=%s duration=%.2f collision=%d"), *GetEnemyLabel(), EnemyDeathDuration, GetActorEnableCollision());
}
