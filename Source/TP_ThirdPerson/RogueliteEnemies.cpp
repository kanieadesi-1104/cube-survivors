#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteDungeon.h"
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

	const FChargeMove* ChargeMove(ERogueliteEnemyType Type)
	{
		switch (Type)
		{
		case ERogueliteEnemyType::ForgeCharger: return &ForgeCharge;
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
		const TCHAR* CommandLine = FCommandLine::Get();
		return FParse::Param(CommandLine, TEXT("combatverify"))
			|| FParse::Param(CommandLine, TEXT("swordverify"))
			|| FParse::Param(CommandLine, TEXT("experienceverify"))
			|| FParse::Param(CommandLine, TEXT("fullverify"));
	}

	UMaterialInterface* EnemyTintMaterial()
	{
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
		Part->SetStaticMesh(Cube);
		Part->SetRelativeLocation(Location);
		Part->SetRelativeScale3D(Scale);
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetCanEverAffectNavigation(false);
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
	FlightMarker->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder")));
	FlightMarker->SetRelativeScale3D(FVector(.64, .64, .012));
	FlightMarker->SetVisibility(false);
	FlightMarker->SetCanEverAffectNavigation(false);
	FlightMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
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
	Super::EndPlay(EndPlayReason);
}

void ARogueliteEnemy::ApplyRouteSlow(float Fraction, float Duration)
{
	if (bDead || IsGuard() || Fraction <= 0 || Duration <= 0) return;
	const float Now = GetWorld()->GetTimeSeconds();
	SlowFraction = FMath::Max(Now < SlowUntil ? SlowFraction : 0.f, Fraction);
	SlowUntil = Now + Duration;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed * (1.f - SlowFraction);
}

void ARogueliteEnemy::Tick(float DeltaSeconds)
{
	if (SlowFraction > 0 && GetWorld()->GetTimeSeconds() >= SlowUntil)
	{
		SlowFraction = 0;
		GetCharacterMovement()->MaxWalkSpeed = MoveSpeed;
	}
	Super::Tick(DeltaSeconds);
	if (!GetWorld()) return;
	UpdateVisuals(DeltaSeconds);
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
		return;
	}
	if (GameMode->IsDungeonMode() && !GameMode->IsEnemyActiveForPlayer(this))
	{
		RecordGate(TEXT("Inactive"), DeltaSeconds);
		if (AlertUntil >= 0 || bAttackReserved)
		{
			CancelCommittedAttack();
			AlertUntil = -1;
		}
		if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
		GetCharacterMovement()->StopMovementImmediately();
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	if (AlertUntil < 0)
	{
		AlertUntil = Now + (RogueV8::UseBehavior() && GameMode->IsDungeonMode() ? .20f : 0.f);
		ProgressLocation = GetActorLocation();
		RecordGate(TEXT("Activated"), DeltaSeconds);
	}
	if (Now < FMath::Max(AlertUntil, SpawnProtectionUntil))
	{
		RecordGate(TEXT("Alert"), DeltaSeconds);
		return;
	}
	if (IsAirborneFoe())
	{
		TickFlight(DeltaSeconds, *Player);
		return;
	}
	if (bRunnerLunging)
	{
		// CharacterMovement sweeps against walls; an additional floor probe prevents a dash over a ledge.
		if (!HasLungeFloor(60.0f)) FinishRunnerLunge();
		else if (EnemyType != ERogueliteEnemyType::Grunt) PerformMeleeAttack();
		return;
	}
	if (IsTelegraphing())
	{
		if (RogueV8::UseBehavior()) TrackWarning(*Player, DeltaSeconds);
		return;
	}
	if (GetRecoveryRemaining() > 0.0f) { RecordGate(TEXT("Recovery"), DeltaSeconds); return; }
	GetCharacterMovement()->bOrientRotationToMovement = true;
	if (RogueV8::UseBehavior()) { TickGroundCombat(DeltaSeconds, *Player); return; }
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
	return GetRecoveryRemaining() > 0.0f ? 1.0f : 0.0f;
}

float ARogueliteEnemy::GetRecoveryRemaining() const
{
	return !bDead && GetWorld() ? FMath::Max(0.0f, RecoveryUntil - GetWorld()->GetTimeSeconds()) : 0.0f;
}

bool ARogueliteEnemy::IsRecovering() const
{
	const float ActiveDuration = IsGuard() ? 0.16f : (EnemyType == ERogueliteEnemyType::Runner ? RunnerLungeDuration : 0.14f);
	return GetRecoveryRemaining() > 0.0f && !IsTelegraphing() && !bRunnerLunging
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
	OutWindup = Row.Windup;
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

void ARogueliteEnemy::ClearTelegraph()
{
	if (ActiveTelegraph.IsValid()) ActiveTelegraph->Destroy();
	ActiveTelegraph.Reset();
}

void ARogueliteEnemy::StartAttackPresentation(float Duration, float Radius, float HalfAngle)
{
	if (AAIController* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	SlamOrigin = GetActorLocation();
	AttackDirection = GetActorForwardVector().GetSafeNormal2D();
	if (const ACharacter* Target = UGameplayStatics::GetPlayerCharacter(this, 0))
	{
		const FVector ToTarget = (Target->GetActorLocation() - SlamOrigin).GetSafeNormal2D();
		if (!ToTarget.IsNearlyZero()) AttackDirection = ToTarget;
	}
	SetActorRotation(AttackDirection.Rotation());
	InitialWarningYaw = AttackDirection.Rotation().Yaw;
	AttackStarted = GetWorld()->GetTimeSeconds();
	WindupDuration = Duration;
	bAttackHitPlayer = false;
	ClearTelegraph();
	GroundTelegraphLocation = SlamOrigin - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const FChargeMove* Move = bMeleeTelegraph ? ChargeMove(EnemyType) : nullptr;
	float Limit = 0;
	if (Move) CommittedChargeTravel = ClearChargeDistance(this, AttackDirection, Move->Speed * Move->Duration, Move->ContactRadius, Limit);
	if (FindGround(SlamOrigin, GroundTelegraphLocation))
	{
		ActiveTelegraph = Move ? ARoguelitePresentation::ChargeLane(GetWorld(), GroundTelegraphLocation, AttackDirection, CommittedChargeTravel, Move->ContactRadius, Limit, Duration)
			: ARoguelitePresentation::Telegraph(GetWorld(), GroundTelegraphLocation, AttackDirection, Radius, HalfAngle, Duration);
	}
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Telegraph"), GetActorLocation(), IsGuard() ? 0.75f : 0.45f);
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

void ARogueliteEnemy::BeginVolley()
{
	const ACharacter* Player = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (!Player) return;
	const bool bFan = EnemyType == ERogueliteEnemyType::TideCaster;
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	const float Windup = RogueV8::UseBehavior() ? Row.Windup : IsGuard() ? .95f : bFan ? .86f : .62f;
	if (!ReserveAttack(Windup, 0.f)) return;
	bMeleeTelegraph = true;
	++GuardAttackSequence;
	const bool bRing = IsGuard() && GuardAttackSequence % 2 == 0;
	StartAttackPresentation(Windup, bRing ? 470.f : RogueV8::UseBehavior() && !IsGuard() ? Row.Range : 650.f, bRing ? 180.0f : IsGuard() ? 30.0f : bFan ? 18.f : 4.0f);
	const FVector Muzzle = GetActorLocation() + AttackDirection * 75.0f + FVector(0, 0, 8);
	ShotDirection = (Player->GetActorLocation() - Muzzle).GetSafeNormal();
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : IsGuard() ? 2.2f : bFan ? 2.8f : 1.95f);
	GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::ReleaseVolley, WindupDuration, false);
}

void ARogueliteEnemy::ReleaseVolley()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	bMeleeTelegraph = false;
	ClearTelegraph();
	StrikeStarted = GetWorld()->GetTimeSeconds();
	RecoveryUntil = StrikeStarted + (RogueV8::UseBehavior() ? RogueEnemyV8::Attack(EnemyType).HitRecovery : .48f);
	const bool bRing = IsGuard() && GuardAttackSequence % 2 == 0;
	const int32 Count = bRing ? 12 : IsGuard() ? 5 : EnemyType == ERogueliteEnemyType::TideCaster ? 3 : 1;
	const FVector Muzzle = GetActorLocation() + AttackDirection * 75.0f + FVector(0, 0, 8);
	// The muzzle can project beyond a nearby wall. Never start a projectile on the far side.
	if (RogueV8::UseBehavior())
	{
		FHitResult Cover;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyMuzzle), false, this);
		Query.AddIgnoredActor(UGameplayStatics::GetPlayerCharacter(this, 0));
		if (GetWorld()->SweepSingleByChannel(Cover, GetActorLocation(), Muzzle, FQuat::Identity,
			ECC_Visibility, FCollisionShape::MakeSphere(ARogueliteHostileProjectile::Radius), Query))
		{
			CancelCommittedAttack();
			return;
		}
	}
	RecordRelease();
	TSharedPtr<bool> GroupContact;
	if (Count > 1 && RogueV8::UseBehavior()) GroupContact = MakeShared<bool>(false);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Angle = bRing ? Index * 30.0f : (Index - (Count - 1) * .5f) * 13.0f;
		const FVector Direction = ShotDirection.RotateAngleAxis(Angle, FVector::UpVector);
		if (auto* Bolt = GetWorld()->SpawnActor<ARogueliteHostileProjectile>(Muzzle, Direction.Rotation()))
			Bolt->Launch(this, Direction, bRing ? 575.0f : 685.0f, TouchDamage, GroupContact);
	}
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Hit"), Muzzle, .45f);
}

void ARogueliteEnemy::BeginRamCharge()
{
	const auto& Row = RogueEnemyV8::Attack(EnemyType, true);
	const float Windup = RogueV8::UseBehavior() ? Row.Windup : EnemyType == ERogueliteEnemyType::ForgeCharger ? .68f : .85f;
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
	RecordRelease();
	ClearTelegraph();
	bMeleeTelegraph = false;
	StrikeStarted = GetWorld()->GetTimeSeconds();
	RecoveryUntil = StrikeStarted + 1.30f;
	const FChargeMove& Move = *ChargeMove(EnemyType);
	float WallLimit;
	const float Travel = ClearChargeDistance(this, AttackDirection, CommittedChargeTravel, Move.ContactRadius, WallLimit);
	if (RogueV8::UseBehavior()) RecoveryUntil = StrikeStarted + Travel / Move.Speed + RogueEnemyV8::Attack(EnemyType, true).MissRecovery;
	if (Travel > 1) StartLunge(Move.Speed, Travel / Move.Speed);
	PerformMeleeAttack();
}

void ARogueliteEnemy::BeginMeleeAttack()
{
	if (bDead || IsTelegraphing()) return;
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	const bool bBulwark = EnemyType == ERogueliteEnemyType::Bulwark;
	const bool Mite = EnemyType == ERogueliteEnemyType::RuinsMite;
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	const float Windup = RogueV8::UseBehavior() ? Row.Windup : Mite ? .26f : bBulwark ? .82f : bRunner ? .38f : .50f;
	const float Active = Mite ? MiteBite.Duration : bRunner ? RunnerLungeDuration : 0.f;
	if (!ReserveAttack(Windup + (Active > 0.f ? 0.f : .07f), Active)) return;
	bMeleeTelegraph = true;
	const float Radius = bBulwark ? 215.f : bRunner ? 280.f : RogueV8::UseBehavior() && !Mite ? 195.f : 145.f;
	StartAttackPresentation(Windup, Radius, bBulwark ? 105.0f : bRunner ? 25.0f : 70.0f);
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : bRunner ? 1.05f : 1.25f);
	GetWorldTimerManager().SetTimer(MeleeTimer, this, &ARogueliteEnemy::BeginMeleeStrike, WindupDuration, false);
}

void ARogueliteEnemy::BeginMeleeStrike()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	bMeleeTelegraph = false;
	ClearTelegraph();
	StrikeStarted = GetWorld()->GetTimeSeconds();
	const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
	RecoveryUntil = StrikeStarted + (bRunner ? RunnerLungeDuration + 0.28f : 0.44f);
	if (EnemyType == ERogueliteEnemyType::RuinsMite)
	{
		RecordRelease();
		float WallLimit;
		const float Travel = ClearChargeDistance(this, AttackDirection, CommittedChargeTravel, MiteBite.ContactRadius, WallLimit);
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
	if (bDead || !CombatTargetActive()) return;
	RecordRelease();
	if (RogueV8::UseBehavior() && !IsGuard() && EnemyType != ERogueliteEnemyType::ForgeCharger)
	{
		const auto& Row = RogueEnemyV8::Attack(EnemyType);
		const float Active = EnemyType == ERogueliteEnemyType::RuinsMite ? MiteBite.Duration
			: EnemyType == ERogueliteEnemyType::Runner ? RunnerLungeDuration : .07f;
		RecoveryUntil = StrikeStarted + Active + (bAttackHitPlayer ? Row.HitRecovery : Row.MissRecovery);
	}
	const bool bBroadStrike = EnemyType == ERogueliteEnemyType::Bulwark;
	const FChargeMove* Move = ChargeMove(EnemyType);
	if (bDead || bAttackHitPlayer || !CanHitPlayer(Move ? Move->ContactRadius : bBroadStrike ? 215.f : 145.f)) return;
	if (Move)
	{
		const ACharacter* Target = UGameplayStatics::GetPlayerCharacter(this, 0);
		const FVector Offset = Target->GetActorLocation() - SlamOrigin;
		const FVector Closest = AttackDirection * FMath::Clamp(FVector::DotProduct(Offset, AttackDirection), 0.0, double(CommittedChargeTravel));
		if (FVector::DistSquared2D(Offset, Closest) > FMath::Square(Move->ContactRadius)) return;
	}
	else if (!IsPlayerInAttackArc(bBroadStrike ? 105.f : EnemyType == ERogueliteEnemyType::Grunt ? 70.f : 25.f)) return;
	if (EnemyType == ERogueliteEnemyType::Runner && GetWorld()->GetTimeSeconds() - StrikeStarted < 0.05f) return;
	bAttackHitPlayer = true;
	if (ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Player->ReceiveEnemyHit(TouchDamage);
		if (RogueV8::UseBehavior())
		{
			const auto& Row = RogueEnemyV8::Attack(EnemyType, EnemyType == ERogueliteEnemyType::IronRam);
			RecoveryUntil += Row.HitRecovery - Row.MissRecovery;
		}
		if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] DAMAGE type=%s amount=%.1f"), *GetEnemyLabel(), TouchDamage);
	}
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
	if (ChargeMove(EnemyType)) PerformMeleeAttack();
	bRunnerLunging = false;
	GetCharacterMovement()->RemoveRootMotionSource(TEXT("EnemyLunge"));
	GetWorldTimerManager().ClearTimer(RunnerLungeTimer);
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->ClearAccumulatedForces();
}

void ARogueliteEnemy::Configure(ERogueliteEnemyType NewType, float WorldPressure, int32 FloorNumber)
{
	EnemyType = NewType;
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
	default:
		break;
	}
	if (!IsGuard())
	{
		Health *= WorldPressure;
		MaxHealth = Health;
		TouchDamage *= WorldPressure;
		if (FloorNumber > 0 && RogueV8::UseReferenceStats() && RogueEnemyV8::ReferenceVitals(EnemyType, FloorNumber, Health, TouchDamage))
			MaxHealth = Health;
		MoveSpeed *= FMath::Min(1.55f, 1.0f + (WorldPressure - 1.0f) * 0.2f);
	}
	ShieldMesh->SetVisibility(EnemyType == ERogueliteEnemyType::Bulwark || EnemyType == ERogueliteEnemyType::Guard);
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
		if (UMaterialInterface* Material = EnemyTintMaterial())
		{
			UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(VisualParts[Index]->GetMaterial(0));
			if (!MID) MID = VisualParts[Index]->CreateDynamicMaterialInstance(0, Material);
			if (MID) MID->SetVectorParameterValue(TEXT("Tint"), Color);
		}
	}
}

void ARogueliteEnemy::ReceiveDamage(float Damage, AActor* DamageCauser)
{
	if (bDead || Damage <= 0.0f || GetWorld()->GetTimeSeconds() < SpawnProtectionUntil) return;
	if (const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); Mode && Mode->IsDungeonMode() && !Mode->IsEnemyActiveForPlayer(this)) return;
	if (auto* Hero = Cast<ARoguelitePlayerCharacter>(DamageCauser))
	{
		RogueJourney::Complete(Hero, ERogueLesson::Hit);
		if (Hero->IsManualAiming()) RogueJourney::Complete(Hero, ERogueLesson::Aim);
		if (IsInAirRecovery()) RogueJourney::Complete(Hero, ERogueLesson::AirCounter);
		if (bTrainingDummy) Hero->SetStatusMessage(FString::Printf(TEXT("练习命中 %.1f · 不产生经验或金币"), Damage));
	}
	Health = bTrainingDummy ? MaxHealth : FMath::Max(0.0f, Health - Damage);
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
	if (bTrainingDummy) return TEXT("练习靶");
	switch (EnemyType)
	{
	case ERogueliteEnemyType::WindDiver: return TEXT("风剪翼兽");
	case ERogueliteEnemyType::HoverArcher: return TEXT("悬翼射手");
	case ERogueliteEnemyType::Runner: return TEXT("疾行斥候");
	case ERogueliteEnemyType::Guard: return TEXT("铸门守卫");
	case ERogueliteEnemyType::Shooter: return TEXT("余烬射手");
	case ERogueliteEnemyType::RuinsMite: return TEXT("石隙爬虫");
	case ERogueliteEnemyType::TideCaster: return TEXT("潮汐弩手");
	case ERogueliteEnemyType::ForgeCharger: return TEXT("炉甲冲角");
	case ERogueliteEnemyType::Bulwark: return TEXT("重盾卫士");
	case ERogueliteEnemyType::Stormcaller: return TEXT("风暴唤师");
	case ERogueliteEnemyType::IronRam: return TEXT("熔炉铁角");
	default: return TEXT("巡逻兵");
	}
}

FString ARogueliteEnemy::GetAttackWarning() const
{
	switch (EnemyType)
	{
	case ERogueliteEnemyType::WindDiver: return TEXT("锁点俯冲");
	case ERogueliteEnemyType::HoverArcher: return TEXT("悬翼点射");
	case ERogueliteEnemyType::Shooter: return TEXT("瞄准射击");
	case ERogueliteEnemyType::RuinsMite: return TEXT("近身撕咬");
	case ERogueliteEnemyType::TideCaster: return TEXT("三岔潮矢");
	case ERogueliteEnemyType::ForgeCharger: return TEXT("直线突进");
	case ERogueliteEnemyType::Stormcaller: return GuardAttackSequence % 2 ? TEXT("扇形弹幕") : TEXT("环形弹幕");
	case ERogueliteEnemyType::IronRam: return bMeleeTelegraph ? TEXT("直线冲锋") : TEXT("重角横扫");
	case ERogueliteEnemyType::Guard: return bGuardCleave ? TEXT("扇形劈砍") : TEXT("范围震击");
	case ERogueliteEnemyType::Bulwark: return TEXT("重盾横扫");
	case ERogueliteEnemyType::Runner: return TEXT("向前突袭");
	default: return TEXT("近身打击");
	}
}

void ARogueliteEnemy::BeginGuardSlam()
{
	if (bDead || IsTelegraphing()) return;
	const bool bNextCleave = (GuardAttackSequence + 1) % 2 == 0;
	const auto& Row = RogueEnemyV8::Attack(EnemyType, false, bNextCleave);
	const float Windup = RogueV8::UseBehavior() ? Row.Windup : bNextCleave ? 1.f : .9f;
	if (!ReserveAttack(Windup + .10f, 0.f)) return;
	bGuardSlamTelegraph = true;
	bGuardCleave = (++GuardAttackSequence % 2 == 0);
	StartAttackPresentation(Windup, bGuardCleave ? 600.0f : 320.0f, bGuardCleave ? 50.0f : 180.0f);
	NextAttackTime = AttackStarted + (RogueV8::UseBehavior() ? Row.StartPeriod : 2.8f);
	GetWorldTimerManager().SetTimer(GuardSlamTimer, this, &ARogueliteEnemy::BeginGuardStrike, WindupDuration, false);
}

void ARogueliteEnemy::BeginGuardStrike()
{
	if (bDead) return;
	bGuardSlamTelegraph = false;
	ClearTelegraph();
	StrikeStarted = GetWorld()->GetTimeSeconds();
	const auto& Row = RogueEnemyV8::Attack(EnemyType, false, bGuardCleave);
	RecoveryUntil = StrikeStarted + (RogueV8::UseBehavior() ? Row.MissRecovery : bGuardCleave ? .60f : .55f);
	GetWorldTimerManager().SetTimer(GuardSlamTimer, this, &ARogueliteEnemy::PerformGuardSlam, 0.10f, false);
}

void ARogueliteEnemy::PerformGuardSlam()
{
	if (!CombatTargetActive()) { CancelCommittedAttack(); return; }
	RecordRelease();
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const float Range = bGuardCleave ? 600.0f : 320.0f;
	if (Player && (!bGuardCleave || IsPlayerInAttackArc(50.0f)) && CanHitPlayer(Range)
		&& FVector::Dist2D(SlamOrigin, Player->GetActorLocation()) <= Range)
	{
		bAttackHitPlayer = true;
		Player->ReceiveEnemyHit(TouchDamage);
		if (RogueV8::UseBehavior()) RecoveryUntil = StrikeStarted + RogueEnemyV8::Attack(EnemyType, false, bGuardCleave).HitRecovery;
	}
	FVector Ground;
	if (FindGround(SlamOrigin, Ground))
	{
		if (bGuardCleave) ARoguelitePresentation::SweepTrail(GetWorld(), Ground + FVector(0, 0, 8), AttackDirection, Range, -50, 50, true);
		else ARoguelitePresentation::Pulse(GetWorld(), Ground, Range, FLinearColor(1.0f, 0.32f, 0.06f));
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
		EnemyVisualRoot->SetRelativeLocation(VisualBaseLocation + FVector(0, 0, -48.0f * T));
		EnemyVisualRoot->SetRelativeRotation(FRotator(0, 0, 65.0f * T));
		EnemyVisualRoot->SetRelativeScale3D(VisualBaseScale * FMath::Lerp(1.0f, 0.06f, T * T));
		if (T >= 1.0f) Destroy();
		return;
	}
	const float Now = GetWorld()->GetTimeSeconds();
	const float Windup = IsTelegraphing() ? GetAttackProgress() : 0.0f;
	const float StrikeAge = Now - StrikeStarted;
	const bool bRecovering = GetRecoveryRemaining() > 0.0f && !IsTelegraphing();
	const float ContactTime = IsGuard() ? 0.10f : 0.07f;
	const float Extension = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp(StrikeAge / ContactTime, 0.0f, 1.0f), 2.0f);
	const float Return = FMath::InterpEaseInOut(0.0f, 1.0f, FMath::Clamp((StrikeAge - ContactTime) / 0.30f, 0.0f, 1.0f), 2.0f);
	const float Strike = bRecovering ? Extension * (1.0f - Return) : 0.0f;
	const float Recover = bRecovering ? FMath::Clamp(GetRecoveryRemaining() / (IsGuard() ? 0.60f : 0.44f), 0.0f, 1.0f) : 0.0f;
	const float Walk = !IsTelegraphing() && !bRecovering ? FMath::Min(GetVelocity().Size2D() / MoveSpeed, 1.0f) : 0.0f;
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
	for (int32 Index = 0; Index < VisualParts.Num() && Index < PartTints.Num(); ++Index)
	{
		if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(VisualParts[Index]->GetMaterial(0)))
		{
			MID->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(PartTints[Index], FLinearColor::White, Hit));
		}
	}
}

void ARogueliteEnemy::Die()
{
	if (bDead) return;
	bDead = true;
	CancelCommittedAttack();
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
	// Test fixtures disable live AI ticks. Re-enable presentation; lifespan also guarantees ordinary cleanup.
	PrimaryActorTick.bTickEvenWhenPaused = true;
	SetActorTickEnabled(true);
	SetLifeSpan(EnemyDeathDuration);
	ARoguelitePresentation::Impact(GetWorld(), GetActorLocation(), GetActorForwardVector(), true);
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Kill"), GetActorLocation(), 0.65f);
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) GameMode->NotifyEnemyDefeated(this);
	if (!IsGuard())
	{
		ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
		FRandomStream LootRandom((Mode ? Mode->GetRunSeed() : 0) ^ int32(FCrc::StrCrc32(*GetName())) ^ 0x4c6f6f74);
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
	if (VerifyEnemyCombat()) UE_LOG(LogTemp, Display, TEXT("[EnemyCombat] DEATH type=%s duration=%.2f collision=%d"), *GetEnemyLabel(), EnemyDeathDuration, GetActorEnableCollision());
}
