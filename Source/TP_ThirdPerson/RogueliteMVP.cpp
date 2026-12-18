#include "RogueliteMVP.h"
#include "RogueliteSpringArm.h"
#include "RogueliteFinale.h"
#include "RogueliteJourney.h"
#include "RogueliteJourneyVerification.h"
#if !UE_BUILD_SHIPPING
#include "RoguelitePressureVerification.h"
#endif
#include "RogueliteBalanceV8.h"
#include "RogueliteDashMovement.h"
#include "RogueliteExpedition.h"
#include "RogueliteDungeon.h"
#include "RogueliteVerification.h"
#include "RoguelitePlaythrough.h"
#include "RogueliteCombatVerification.h"
#include "RogueliteExperienceVerification.h"
#include "RogueliteFeelVerification.h"
#include "RogueliteManualVerification.h"
#include "RogueliteSwordDashVerification.h"
#include "RogueliteWeaponVerification.h"
#include "RogueliteRouteVerification.h"
#include "RogueliteFoeVerification.h"
#include "RogueliteDungeonVerification.h"
#include "RogueliteCampaignVerification.h"
#include "RoguelitePresentation.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InputComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/SceneComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "AIController.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/EngineTypes.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerStart.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputCoreTypes.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "InputModifiers.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DateTime.h"
#include "Misc/Parse.h"
#include "Math/RotationMatrix.h"
#include "TimerManager.h"

namespace Roguelite
{
	static UStaticMesh* LoadEngineMesh(const TCHAR* Path)
	{
		return LoadObject<UStaticMesh>(nullptr, Path);
	}

	static UMaterialInterface* LoadTintMaterial()
	{
		static TWeakObjectPtr<UMaterialInterface> Cached;
		if (!Cached.IsValid())
		{
			Cached = LoadObject<UMaterialInterface>(nullptr,
				TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint"));
		}
		return Cached.Get();
	}

	static void ApplyTint(UPrimitiveComponent* Component, const FLinearColor& Color)
	{
		if (!Component)
		{
			return;
		}
		if (UMaterialInterface* Material = LoadTintMaterial())
		{
			if (UMaterialInstanceDynamic* Dynamic = Component->CreateDynamicMaterialInstance(0, Material))
			{
				Dynamic->SetVectorParameterValue(TEXT("Tint"), Color);
			}
		}
	}

	static FLinearColor RoleColor(ERogueliteRole Role)
	{
		return Role == ERogueliteRole::Swordfighter
			? FLinearColor(0.055f, 0.34f, 0.92f, 1.0f)
			: FLinearColor(0.02f, 0.80f, 0.87f, 1.0f);
	}
}

ARoguelitePlayerCharacter::ARoguelitePlayerCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<URogueliteDashMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	bUseControllerRotationYaw = false;
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.0f, 620.0f, 0.0f);
	GetCharacterMovement()->MaxWalkSpeed = 650.0f;
	GetCharacterMovement()->JumpZVelocity = 650.0f;
	GetCharacterMovement()->AirControl = 0.45f;
	GetCharacterMovement()->MaxAcceleration = 2300.0f;
	GetCharacterMovement()->BrakingDecelerationWalking = 1800.0f;

	CameraBoom = CreateDefaultSubobject<URogueliteSpringArm>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 650.0f;
	CameraBoom->TargetOffset = FVector(0.0f, 0.0f, 65.0f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 14.0f;
	CameraBoom->CameraLagMaxDistance = 42.f;
	CameraBoom->ProbeSize = 18.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;

	BodyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("BlockBody"));
	BodyMesh->SetupAttachment(RootComponent);
	BodyMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	BodyMesh->SetRelativeScale3D(FVector(0.75f, 0.55f, 0.88f));
	if (UStaticMesh* Cube = Roguelite::LoadEngineMesh(TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		BodyMesh->SetStaticMesh(Cube);
	}
	GetMesh()->SetVisibility(false);
	SwordPivot = CreateDefaultSubobject<USceneComponent>(TEXT("SwordGripPivot"));
	SwordPivot->SetupAttachment(RootComponent);
	SwordPivot->SetRelativeLocation(FVector(20.0f, 28.0f, 0.0f));

	WeaponMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("WeaponMesh"));
	WeaponMesh->SetupAttachment(BodyMesh);
	WeaponMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	WeaponMesh->SetCastShadow(true);
	WeaponMesh->SetRelativeLocation(FVector(15.0f, 42.0f, 2.0f));
	WeaponMesh->SetRelativeRotation(FRotator(0.0f, 90.0f, 0.0f));
	WeaponMesh->SetRelativeScale3D(FVector(0.55f));

	Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(WeaponMesh);
	Muzzle->SetRelativeLocation(FVector(85.0f, 0.0f, 0.0f));
	CreateFighterVisuals();

	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
}

void ARoguelitePlayerCharacter::BeginPlay()
{
	Super::BeginPlay();
	RouteTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
	ensureMsgf(RouteTable, TEXT("DT_RouteRewards missing"));
	DeactivateHandle = FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this, &ARoguelitePlayerCharacter::ResetCombatInput);
	BackgroundHandle = FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this, &ARoguelitePlayerCharacter::ResetCombatInput);
	const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!Mode || (!Mode->IsRunStarted() && !Mode->IsInCamp())) SetRole(ERogueliteRole::Swordfighter);
}

void ARoguelitePlayerCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bDead && GetActorLocation().Z < -800.0f)
	{
		ApplyIncomingDamage(Shield + MaxHealth, GetWorld()->GetTimeSeconds(), false);
	}
	if (!bRunActive || bDead || bUpgradePending)
	{
		UpdateFighterVisuals(DeltaSeconds);
		return;
	}
	TrackNearbyChest();
	TickResources(DeltaSeconds);
	SearchAndAttack(DeltaSeconds);
	UpdateFighterVisuals(DeltaSeconds);
}

void ARoguelitePlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	UEnhancedInputComponent* Input = CastChecked<UEnhancedInputComponent>(PlayerInputComponent);
	MovementMappings = NewObject<UInputMappingContext>(this);
	UInputAction* Yaw = NewObject<UInputAction>(MovementMappings);
	Yaw->ValueType = EInputActionValueType::Axis1D;
	MovementMappings->MapKey(Yaw, EKeys::MouseX);
	Input->BindAction(Yaw, ETriggerEvent::Triggered, this, &ARoguelitePlayerCharacter::InputYaw);
	UInputAction* Pitch = NewObject<UInputAction>(MovementMappings);
	Pitch->ValueType = EInputActionValueType::Axis1D;
	MovementMappings->MapKey(Pitch, EKeys::MouseY);
	Input->BindAction(Pitch, ETriggerEvent::Triggered, this, &ARoguelitePlayerCharacter::InputPitch);
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			Subsystem->AddMappingContext(MovementMappings, 0);
		}
	}
}

void ARoguelitePlayerCharacter::InputForward(const FInputActionValue& Value) { MoveForward(Value.Get<float>()); }
void ARoguelitePlayerCharacter::InputRight(const FInputActionValue& Value) { MoveRight(Value.Get<float>()); }
void ARoguelitePlayerCharacter::InputYaw(const FInputActionValue& Value) { Turn(Value.Get<float>()); }
void ARoguelitePlayerCharacter::InputPitch(const FInputActionValue& Value) { LookDown(Value.Get<float>()); }

void ARoguelitePlayerCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	LandingTime = GetWorld()->GetTimeSeconds();
}

FRotator ARoguelitePlayerCharacter::ViewRotationTo(FVector Point) const
{
	// The shoulder is offset in camera space. Solve for yaw first, then the
	// remaining horizontal distance. Only used to pose scripted cameras.
	const FVector Delta = Point - GetActorLocation() - CameraBoom->TargetOffset;
	const double Range = FMath::Max(1., Delta.Size2D());
	const double Side = FMath::Clamp(CameraBoom->SocketOffset.Y / Range, -.96, .96);
	const double Yaw = FMath::Atan2(Delta.Y, Delta.X) - FMath::Asin(Side);
	const double Pitch = FMath::Atan2(Delta.Z, Range * FMath::Sqrt(1. - Side*Side));
	return FRotator(FMath::RadiansToDegrees(Pitch), FMath::RadiansToDegrees(Yaw), 0);
}

void ARoguelitePlayerCharacter::SetRole(ERogueliteRole NewRole)
{
	CancelDash(true);
	ResetCombatInput();
	ResetSwordPose();
	Role = NewRole;
	const bool bShoulder = Role == ERogueliteRole::Gunner;
	CameraBoom->TargetOffset = FVector(0, 0, bShoulder ? 98 : 65);
	CameraBoom->SocketOffset = FVector(0, bShoulder ? 61 : 0, 0);
	Combat = FRogueCombatState();
	TrialBackup.Reset();
	RewardRevision = 0;
	Route = ERogueRoute::None;
	Advance = RouteTriggers = RouteUses = ReloadCount = GoldCollected = GoldSpent = 0;
	bPartialRouteUses = false;
	StaminaSpent = 0;
	ResetFloorRewards();
	MaxHealth = Health = RogueV8::UseReferenceStats() ? 6.f : 10.f;
	MaxShield = Shield = RogueV8::UseReferenceStats() ? 5.f : 10.f;
	MaxStamina = Stamina = 100;
	ShieldRegenElapsed = 0;
	NextShieldPointAt = HitProtectionUntil = -1;
	PassiveShieldRestored = RouteShieldRestored = LevelShieldRestored = 0;
	GuardedHitCount = 0;
	ShieldPerSecond = 1;
	StaminaPerSecond = 20;
	HeadshotCount = DeflectedCount = 0;
	PracticePistolHeads = 0;
	bPracticePistolEcho = false;
	LastHitDamage = 0;
	UnlockedWeapons = 0;
	for (int32& Stored : StoredMagazines) Stored = 0;
	AttackRateMultiplier = 1.0f;
	AttackRangeMultiplier = 1.0f;
	Gold = 0;
	Experience = 0;
	Level = 1;
	NextLevelExperience = RogueV8::UseReferenceStats() ? 12 : 8;
	bUpgradePending = false;
	bDead = false;
	bChestTechnique = bChestMastery = false;
	AttackSequence = 0;
	WideBladeSwings = 0;
	CompletedSwordCycles = 0;
	LocomotionPhase = 0;
	RecentDamageTime = ShieldBreakTime = LandingTime = DashStartTime = -100;
	InteractionBlend = InteractionBearing = 0.f;
	DeathVisualElapsed = 0;
	TargetSearchTimer = 0;
	LockedTarget = AutoTarget = nullptr;
	const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	UpgradeRandom.Initialize((Mode ? Mode->GetRunSeed() : 0) ^ (NewRole == ERogueliteRole::Gunner ? 937 : 431));
	GetCharacterMovement()->MaxWalkSpeed = Role == ERogueliteRole::Swordfighter ? 650.0f : 620.0f;
	EquipWeapon(Role == ERogueliteRole::Swordfighter ? 0 : 3);
}

void ARoguelitePlayerCharacter::SetRunActive(bool bActive)
{
	bRunActive = bActive;
	if (!bActive) { PendingChest.Reset(); ClearRouteActions(); ReloadRemaining = 0; CancelDash(); ResetCombatInput(); ResetSwordPose(); }
}

void ARoguelitePlayerCharacter::SetLockedTarget(ARogueliteEnemy* NewTarget)
{
	LockedTarget = NewTarget;
	if (NewTarget)
	{
		SetStatusMessage(FString::Printf(TEXT("锁定目标：%s"), *NewTarget->GetEnemyLabel()));
	}
	else
	{
		SetStatusMessage(TEXT("已解除锁定"));
	}
}

void ARoguelitePlayerCharacter::ReceiveEnemyHit(float Damage, AActor* Source, bool bParryable, bool bRay)
{
	if (bDead || Damage <= 0 || !GetWorld() || GetWorld()->IsPaused()) return;
	if (bParryable && IsValid(Source) && Parry(Source->GetActorLocation(), !Source->IsA<ARogueliteEnemy>())) return;
	if (IsInDashProtection()) RecordDodge(Source, bRay);
	ApplyIncomingDamage(Damage, GetWorld()->GetTimeSeconds(), true);
}

void ARoguelitePlayerCharacter::ApplyIncomingDamage(float Damage, double GameSeconds, bool bEnemyAttack)
{
	if (bDead || Damage <= 0 || GetWorld()->IsPaused()) return;
	if (GameSeconds < InvulnerableUntil)
	{
		UE_LOG(LogTemp, Log, TEXT("V8_HIT_BLOCK reason=dash time=%.3f"), GameSeconds);
		return;
	}
	if (bEnemyAttack) Damage *= RogueExpedition::DamageScale(this);
	if (Damage <= 0) return;
	if (bEnemyAttack && RogueV8::UseReferenceStats())
	{
		if (GameSeconds < HitProtectionUntil)
		{
			++GuardedHitCount;
			UE_LOG(LogTemp, Log, TEXT("V8_HIT_BLOCK reason=hit_protection time=%.3f"), GameSeconds);
			return;
		}
		HitProtectionUntil = GameSeconds + .50;
		NextShieldPointAt = GameSeconds + ShieldDelay();
		Combat.bPendingFirstShield = true;
	}
	const float Absorbed = FMath::Min(Shield, Damage);
	const float PreviousHealth = Health;
	if (Combat.bRoomActive && bEnemyAttack && IsReloading())
		++Combat.Weapons[WeaponIndex].ExposedHits;
	Shield -= Absorbed;
	Health = FMath::Max(0.0f, Health - (Damage - Absorbed));
	Combat.TidalCheckAt = -1;
	if (Absorbed > 0 && Shield <= 0)
	{
		ShieldBreakTime = static_cast<float>(GameSeconds);
		RogueExpedition::Sound(this, TEXT("GuardBreak"), GetActorLocation());
	}
	RogueExpedition::Hit(this, Absorbed, PreviousHealth - Health);
	OnDamageReceived.Broadcast(Absorbed, PreviousHealth - Health);
	RecentDamageTime = static_cast<float>(GameSeconds);
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Hurt"), GetActorLocation(), .7f);
	const float HealthLost = PreviousHealth - Health;
	if (Absorbed>0 && HealthLost>0)
		SetStatusMessage(FString::Printf(TEXT("破盾   −%.1f     生命   −%.1f"), Absorbed, HealthLost));
	else if (Absorbed>0)
		SetStatusMessage(FString::Printf(TEXT("%s   −%.1f"), Shield>0 ? TEXT("护盾") : TEXT("护盾破裂"), Absorbed));
	else
		SetStatusMessage(FString::Printf(TEXT("生命   −%.1f"), HealthLost));
	bDamageNotice = true;
	if (Health <= 0.0f)
	{
		bDead = true;
		bRunActive = false;
		bUpgradePending = false;
		CancelDash();
		ResetCombatInput();
		ResetSwordPose();
		UpdateFighterVisuals(0);
		if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
		{
			GameMode->EndRun(false);
		}
	}
}

void ARoguelitePlayerCharacter::AddExperience(int32 Amount)
{
	if (!bRunActive || Amount <= 0 || bDead || (RogueV8::UseReferenceStats() && Level >= 10))
	{
		return;
	}
	Experience = int32(FMath::Min<int64>(int64(Experience) + Amount, 100000));
	SetStatusMessage(FString::Printf(TEXT("经验 +%d"), Amount));
	RefreshLevelUp();
}

void ARoguelitePlayerCharacter::AddGold(int32 Amount)
{
	if (Amount <= 0)
	{
		return;
	}
	Gold += Amount;
	GoldCollected += Amount;
	SetStatusMessage(FString::Printf(TEXT("金币 +%d"), Amount));
}

bool ARoguelitePlayerCharacter::SpendGold(int32 Amount)
{
	if (Amount <= 0 || Gold < Amount)
	{
		return false;
	}
	Gold -= Amount;
	GoldSpent += Amount;
	return true;
}

void ARoguelitePlayerCharacter::RestoreHealth(float Amount)
{
	if (Amount > 0.0f && !bDead && Health < MaxHealth)
	{
		Health = FMath::Min(MaxHealth, Health + Amount);
		RogueExpedition::Sound(this, TEXT("Heal"), GetActorLocation());
	}
}

// Legacy replay actors still call these compatibility entry points.
void ARoguelitePlayerCharacter::GrantChestReward(int32, int32 Tier) { ApplyChestReward(Tier); }
void ARoguelitePlayerCharacter::ChooseUpgrade(int32) {}
int32 ARoguelitePlayerCharacter::GetUpgradeKind(int32) const { return INDEX_NONE; }
FString ARoguelitePlayerCharacter::GetUpgradeLabel(int32) const { return FString(); }

void ARoguelitePlayerCharacter::TryInteract()
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (Mode && Mode->IsRunOver()) return;
	if (Mode && IsValid(Mode->GetBoss()) && Mode->GetBoss()->IsWithinWedge()) return;
	if (ARogueliteInteractable* Target = FindNearbyInteractable())
	{
		if (Target->CanInteract())
		{
			if (auto* Chest = Cast<ARogueliteChest>(Target))
			{
				Chest->OpenChoices(this);
				return;
			}
			Target->Interact(this);
			return;
		}
	}
	if (Mode && Mode->IsRunStarted() && Mode->GetDungeon()) Mode->GetDungeon()->TryInteract(this);
}

void ARoguelitePlayerCharacter::SetStatusMessage(const FString& Message)
{
	StatusMessage = Message;
	bDamageNotice = false;
	MessageUntil = GetWorld() ? GetWorld()->GetTimeSeconds() + 2.5f : 0.0f;
}

FString ARoguelitePlayerCharacter::GetRoleLabel() const
{
	return Role == ERogueliteRole::Swordfighter ? TEXT("剑士") : TEXT("枪手");
}

FString ARoguelitePlayerCharacter::GetStatusMessage() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < MessageUntil ? StatusMessage : FString();
}

FString ARoguelitePlayerCharacter::GetNearbyPrompt() const
{
	const auto* PC = Cast<ARoguelitePlayerController>(Controller);
	const FString Key = PC ? PC->Binding(ESurveyAction::Interact) : FString(TEXT("E"));
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (Mode && IsValid(Mode->GetBoss()) && Mode->GetBoss()->IsWithinWedge())
		return (PC && PC->Controls.bToggleInteract ? TEXT("按 ") : TEXT("按住 ")) + Key + TEXT("  锁定定界楔");
	if (ARogueliteInteractable* Target = FindNearbyInteractable())
	{
		if (const auto* Chest = Cast<ARogueliteChest>(Target))
			return Key + TEXT("   ") + Chest->Describe(this);
		if (Target->ShouldShowPrompt())
		{
			FString Prompt = Target->GetPrompt();
			Prompt.RemoveFromStart(TEXT("E  "));
			return Key + TEXT("   ") + Prompt;
		}
	}
	if (Mode && Mode->IsRunStarted() && Mode->GetDungeon())
	{
		const FString Hint = Mode->GetDungeon()->GetInteractionHint();
		if (!Hint.IsEmpty()) return Key + TEXT("   ") + Hint;
	}
	return FString();
}

FString ARoguelitePlayerCharacter::GetLockedTargetLabel() const
{
	return IsValid(LockedTarget) && LockedTarget->IsAlive() ? LockedTarget->GetEnemyLabel() : FString();
}

float ARoguelitePlayerCharacter::GetDashCooldownRemaining() const
{
	return 0;
}

bool ARoguelitePlayerCharacter::CanAcceptGameplayInput() const
{
	const ARoguelitePlayerController* PC = Cast<ARoguelitePlayerController>(Controller);
	return !bDead && PC && PC->IsGameplayInputAllowed();
}

void ARoguelitePlayerCharacter::InputJump()
{
	if (CanAcceptGameplayInput()) Jump();
}

void ARoguelitePlayerCharacter::MoveForward(float Value)
{
	if (!CanAcceptGameplayInput() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::X), Value);
}

void ARoguelitePlayerCharacter::MoveBackward(float Value)
{
	MoveForward(-Value);
}

void ARoguelitePlayerCharacter::MoveRight(float Value)
{
	if (!CanAcceptGameplayInput() || FMath::IsNearlyZero(Value))
	{
		return;
	}
	const FRotator YawRotation(0.0f, Controller->GetControlRotation().Yaw, 0.0f);
	AddMovementInput(FRotationMatrix(YawRotation).GetUnitAxis(EAxis::Y), Value);
}

void ARoguelitePlayerCharacter::MoveLeft(float Value)
{
	MoveRight(-Value);
}

void ARoguelitePlayerCharacter::Turn(float Value)
{
	if (CanAcceptGameplayInput())
	{
		AddControllerYawInput(Value * Cast<ARoguelitePlayerController>(Controller)->GetMouseSensitivity());
	}
}

void ARoguelitePlayerCharacter::LookUp(float Value)
{
	if (CanAcceptGameplayInput())
	{
		const ARoguelitePlayerController* PC = Cast<ARoguelitePlayerController>(Controller);
		AddControllerPitchInput(Value * PC->GetMouseSensitivity() * (PC->IsInvertLookY() ? -1.0f : 1.0f));
	}
}

void ARoguelitePlayerCharacter::LookDown(float Value)
{
	LookUp(-Value);
}

bool ARoguelitePlayerCharacter::HasLineOfSightTo(const AActor* Other) const
{
	if (!Other || !GetWorld())
	{
		return false;
	}
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RogueliteLineOfSight), false, this);
	// Both halves of a returning cut use its original cover and hit area,
	// even if the player has moved around a corner during the interval.
	const FVector Base = bSwordSwinging && IsForm(0, 1) ? Combat.Strike.Origin : GetActorLocation();
	const FVector Start = Base + FVector(0.0f, 0.0f, 55.0f);
	const FVector End = Other->GetActorLocation() + FVector(0.0f, 0.0f, 35.0f);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params))
	{
		return true;
	}
	return Hit.GetActor() == Other;
}

FTransform ARoguelitePlayerCharacter::GetSwordRelativeTransform() const
{
	return WeaponMesh->GetRelativeTransform();
}

void ARoguelitePlayerCharacter::ResetSwordPose()
{
	bSwordSwinging = false;
	SwordCycleElapsed = 0;
	SwordHitTargets.Reset();
	if (Role == ERogueliteRole::Swordfighter && WeaponMesh && SwordPivot)
	{
		WeaponMesh->SetRelativeTransform(SwordRestTransform);
		SwordPivot->SetRelativeRotation(FRotator::ZeroRotator);
		SwordPivot->SetRelativeLocation(GetBladeGripRest());
		BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
	}
}

void ARoguelitePlayerCharacter::BeginSwordSwing(const FVector& Direction)
{
	BeginWeaponStrike(GetActorLocation());
	if (IsForm(0, 1)) { ActiveStart = .14f; ActiveEnd = .36f; }
	if (WeaponIndex == 2) SwingHalfAngle = IsForm(2, 2) && Combat.KatanaHits % 3 == 2 ? 70.f : 55.f;
	DirectBladeTargets.Reset();
	CurrentThrustBonus = 0;
	if (WeaponIndex == 1 && FollowUntil > GetWorld()->GetTimeSeconds())
	{
		if (const auto* Row = ActiveRoute()) CurrentThrustBonus = Row->Reach;
		FollowUntil = -1;
	}
	if (IsForm(1, 1) && Combat.ShadowUntil > CombatTime())
	{
		Combat.Strike.bShadow = true;
		CurrentThrustBonus += 25.f;
		Combat.ShadowUntil = -1;
	}
	bSwordSwinging = true;
	SwordCycleElapsed = 0;
	SwordCycleDuration = FMath::Clamp(GetAttackIntervalSeconds() * .92f, WeaponIndex == 1 ? .06f : .12f, .8f);
	SwordAttackDirection = Direction.GetSafeNormal2D();
	if (SwordAttackDirection.IsNearlyZero()) SwordAttackDirection = GetActorForwardVector();
	SwordAimOffset = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, SwordAttackDirection.Rotation().Yaw);
	SwordHitTargets.Reset();
	bSwingSoundPlayed = false;
}

void ARoguelitePlayerCharacter::UpdateSwordAnimation(float DeltaSeconds)
{
	const float PreviousPhase = SwordCycleElapsed / SwordCycleDuration;
	SwordCycleElapsed = FMath::Min(SwordCycleDuration, SwordCycleElapsed + DeltaSeconds);
	const float Phase = SwordCycleElapsed / SwordCycleDuration;
	const float SweepProgress = FMath::Clamp((Phase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
	const float Angle = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, Combat.Strike.bReturn ? 1.f - SweepProgress : SweepProgress);
	const float Blend = IsForm(0, 1) && ((Combat.Strike.bReturn && Phase < ActiveStart) || (!Combat.Strike.bReturn && Phase > ActiveEnd)) ? 1.f :
		Phase < ActiveStart ? FMath::SmoothStep(0.f, ActiveStart, Phase)
		: 1.f - FMath::SmoothStep(ActiveEnd, 1.f, Phase);
	const float Elevation = WeaponIndex == 2 ? FMath::Lerp(28.f, -20.f, SweepProgress) : WeaponIndex == 1 ? 6.f : 0.f;
	// Local +Z runs along the blade; its thin +Y axis stays normal to the cut.
	const bool bKnife = WeaponIndex == 1;
	const FVector BladeDirection = FRotator(Elevation, bKnife ? 0.f : Angle, 0).Vector();
	const FQuat SweepRotation(FRotationMatrix::MakeFromZY(BladeDirection, FVector::UpVector));
	FTransform Pose = SwordRestTransform;
	Pose.SetRotation(FQuat::Slerp(SwordRestTransform.GetRotation(), SweepRotation, Blend));
	WeaponMesh->SetRelativeTransform(Pose);
	const float AimOffset = FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw, SwordAttackDirection.Rotation().Yaw);
	SwordAimOffset += FMath::FindDeltaAngleDegrees(SwordAimOffset, AimOffset);
	const FRotator GripRotation(0, SwordAimOffset * Blend, 0);
	SwordPivot->SetRelativeRotation(GripRotation);
	FVector Grip = GetBladeGripRest();
	if (bKnife) Grip += FVector((78.f + CurrentThrustBonus) * FMath::Sin(PI * Phase), -15, 5) * Blend;
	if (WeaponIndex == 2) Grip += FVector(27, 38 * SweepProgress, 20 - 18 * SweepProgress) * Blend;
	SwordPivot->SetRelativeLocation(GripRotation.RotateVector(Grip));
	BodyMesh->SetRelativeRotation(FRotator(-4.0f * Blend, 0, bKnife ? 0.f : FMath::Lerp(-7.0f, 7.0f, SweepProgress) * Blend));
	if (Phase >= ActiveStart && PreviousPhase < ActiveEnd)
	{
		const float Prior = FMath::Clamp((PreviousPhase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
		const float PreviousAngle = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, Combat.Strike.bReturn ? 1.f - Prior : Prior);
		if (!bSwingSoundPlayed)
		{
			RogueExpedition::Sound(this, FName(*FString::Printf(TEXT("Weapon%d"), WeaponIndex)), SwordPivot->GetComponentLocation());
			if (bKnife) ARoguelitePresentation::ThrustTrail(GetWorld(), GetActorLocation(), SwordAttackDirection, GetSwordRange() + CurrentThrustBonus);
			if (IsForm(0, 1) && !Combat.Strike.bReturn) Combat.Strike.Origin = GetActorLocation();
			bSwingSoundPlayed = true;
		}
		if (!bKnife) ARoguelitePresentation::SweepTrail(GetWorld(), IsForm(0, 1) ? Combat.Strike.Origin : GetActorLocation(), SwordAttackDirection,
			GetSwordRange(), FMath::Min(PreviousAngle, Angle), FMath::Max(PreviousAngle, Angle), bChestTechnique || Combat.Strike.bReturn);
		if (bKnife) StrikeKnifeTarget();
		else SwordSweep(FMath::Min(PreviousAngle, Angle), FMath::Max(PreviousAngle, Angle));
	}
	if (IsForm(0, 1) && !Combat.Strike.bReturn && Phase >= ActiveEnd)
	{
		// Do not discard a frame spanning both windows. Only the per-pass
		// contact set is reset. The strike still owns its infusion and refund.
		const float Spill = SwordCycleElapsed - ActiveEnd * SwordCycleDuration;
		SwordCycleElapsed -= Spill;
		ActiveStart = ActiveEnd + .25f / SwordCycleDuration;
		ActiveEnd = ActiveStart + .18f;
		Combat.Strike.bReturn = true;
		bSwingSoundPlayed = false;
		SwordHitTargets.Reset();
		UpdateSwordAnimation(Spill);
		return;
	}
	if (Phase >= 1.0f) FinishSwing();
}

void ARoguelitePlayerCharacter::FinishSwing()
{
	if (!bSwordSwinging) return;
	OnSwingFinished();
	++CompletedSwordCycles;
	ResetSwordPose();
	const int32 Slot = Combat.QueuedSlot;
	Combat.QueuedSlot = -1;
	if (Slot >= 0) SelectWeaponSlot(Slot);
}

void ARoguelitePlayerCharacter::StrikeKnifeTarget()
{
	if (!SwordHitTargets.IsEmpty()) return;
	ARogueliteEnemy* Best = nullptr;
	double Nearest = TNumericLimits<double>::Max();
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
	{
		ARogueliteEnemy* Enemy = *It;
		if (!IsValidCombatEnemy(Enemy) || !Enemy->CanTakeCombatHit()) continue;
		const FVector Offset = Enemy->GetActorLocation() - GetActorLocation();
		const double Distance = Offset.SizeSquared2D();
		if (Distance >= Nearest && Enemy != AutoTarget) continue;
		const float Bearing = FMath::FindDeltaAngleDegrees(SwordAttackDirection.Rotation().Yaw, Offset.Rotation().Yaw);
		const FVector Ray = SwordAttackDirection.RotateAngleAxis(FMath::Clamp(Bearing, -SwingHalfAngle, SwingHalfAngle), FVector::UpVector);
		const FVector Closest = Ray * FMath::Clamp(FVector::DotProduct(Offset, Ray), 0.0, double(GetSwordRange() + CurrentThrustBonus));
		const auto* Capsule = Enemy->GetCapsuleComponent();
		const float Radius = Capsule->GetScaledCapsuleRadius();
		const float Height = FMath::Abs(SwordPivot->GetComponentLocation().Z - Enemy->GetActorLocation().Z);
		const float CapOffset = FMath::Max(0.f, Height - (Capsule->GetScaledCapsuleHalfHeight() - Radius));
		if (FVector::DistSquared2D(Offset, Closest) + FMath::Square(CapOffset) > FMath::Square(Radius) || !HasLineOfSightTo(Enemy)) continue;
		Best = Enemy;
		Nearest = Distance;
		if (Best == AutoTarget) break;
	}
	if (!Best) return;
	SwordHitTargets.Add(Best);
	DirectHit(Best, Combat.Strike.bShadow ? 1.3f : 1.f);
	if (Best->IsDevice() || Best->IsTrainingDummy()) return;
	OnKnifeContact(Best);
	const float Now = GetWorld()->GetTimeSeconds();
	if (KnifeChainTarget.Get() != Best || Now - LastKnifeContact > 1.2f) KnifeChainHits = 0;
	KnifeChainTarget = Best;
	LastKnifeContact = Now;
	if (++KnifeChainHits == 6)
	{
		KnifeChainHits = 0;
		TriggerRotor();
		if (bChestMastery)
		{
			const float Before = Stamina;
			Stamina = FMath::Min(MaxStamina, Stamina + 6.f);
			if (Stamina > Before)
			{
				RogueExpedition::Sound(this, TEXT("Stamina"), GetActorLocation());
				ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation(), 46, FLinearColor(.22f,.95f,.72f));
				SetCombatFeedback(FString::Printf(TEXT("六连刺 · 体力 +%.1f"), Stamina - Before), .6f);
			}
		}
	}
	if (IsBurstActive() && ++Combat.BurstStabs % 6 == 0 && Now >= Combat.BurstWaveAt)
	{
		Combat.BurstWaveAt = Now + .8f;
		BladeWave(12.f);
	}
}

FVector ARoguelitePlayerCharacter::MeleeBearing(const ARogueliteEnemy& Enemy, const FVector& Offset, const FVector& Facing)
{
	// Fliers can overlap a pawn while low. Once the origin is inside the
	// capsule footprint, every forward ray starts in contact. Test the
	// centre of the swing instead of converting zero XY to world yaw zero.
	const float Radius = Enemy.GetCapsuleComponent()->GetScaledCapsuleRadius();
	return Offset.SizeSquared2D() <= FMath::Square(Radius) ? Facing : Offset.GetSafeNormal2D();
}

void ARoguelitePlayerCharacter::SwordSweep(float PreviousAngle, float CurrentAngle)
{
	int32 HitCount = SwordHitTargets.Num();
	const FVector Forward = SwordAttackDirection;
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It && HitCount < 5; ++It)
	{
		ARogueliteEnemy* Enemy = *It;
		if (!IsValidCombatEnemy(Enemy) || !Enemy->CanTakeCombatHit() || SwordHitTargets.Contains(Enemy))
		{
			continue;
		}
		const FVector ToEnemy = Enemy->GetActorLocation() - (IsForm(0, 1) ? Combat.Strike.Origin : GetActorLocation());
		const FVector Bearing = MeleeBearing(*Enemy, ToEnemy, Forward);
		const float TargetAngle = FMath::FindDeltaAngleDegrees(Forward.Rotation().Yaw, Bearing.Rotation().Yaw);
		if (TargetAngle < PreviousAngle - 12.0f || TargetAngle > CurrentAngle + 12.0f
			|| ToEnemy.Size2D() > GetSwordRange() || FMath::Abs(ToEnemy.Z) > 140.0f)
		{
			continue;
		}
		if (!HasLineOfSightTo(Enemy))
		{
			continue;
		}
		if (!Enemy->IsTrainingDummy() && !Enemy->IsDevice())
		{
			// Credit the second distinct contact immediately. The room can
			// finish before the blade returns to rest after a killing sweep.
			const int32 PriorTargets = DirectBladeTargets.Num();
			DirectBladeTargets.Add(Enemy);
			if (PriorTargets == 1 && DirectBladeTargets.Num() == 2) CreditCombatTrial(0);
		}
		SwordHitTargets.Add(Enemy);
		DirectHit(Enemy, IsForm(0, 1) ? (Combat.Strike.bReturn ? .35f : .8f) : 1.f);
		if (Enemy->IsAlive() && !Enemy->IsHeavy() && !Enemy->IsTrainingDummy() && !Enemy->IsDevice() && (!IsForm(0, 1) || Combat.Strike.bReturn))
			Enemy->PushBy(Bearing * (WeaponIndex == 0 ? 34.f : 18.f) * (Combat.Relic == 1 ? 1.25f : 1.f));
		++HitCount;
	}
}

bool ARoguelitePlayerCharacter::IsMuzzleBlocked() const
{
	if (Role != ERogueliteRole::Gunner || !Muzzle || !GetWorld()) return false;
	if (CombatTime() - Combat.LastBlocked < .28f) return true;
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RogueMuzzle), true, this);
	const FVector Start = Muzzle->GetComponentLocation();
	if (GetWorld()->LineTraceSingleByChannel(Hit, GetActorLocation() + FVector(0, 0, 25), Start, ECC_Visibility, Params))
		return !Cast<ARogueliteEnemy>(Hit.GetActor());
	if (!bManualAiming) return false;
	const FVector Aim = GetManualAimPoint();
	return GetWorld()->LineTraceSingleByChannel(Hit, Start, Aim, ECC_Visibility, Params) &&
		!Cast<ARogueliteEnemy>(Hit.GetActor()) && FVector::DistSquared(Hit.ImpactPoint, Aim) > 400.;
}

void ARoguelitePlayerCharacter::RifleShot(const FVector& AimPoint)
{
	FVector Start = Muzzle ? Muzzle->GetComponentLocation() : GetActorLocation() + FVector(0, 0, 55);
	BeginWeaponStrike(Start);
	// Mastery follows fired rounds (including misses), never practice shots
	// or shots made before the guardian awarded it.
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const bool bCountRound = bChestMastery && (Combat.bRoomActive || !Mode || !Mode->IsDungeonMode());
	const bool bRicochet = bCountRound && ++Combat.MasteryShots % 5 == 0;
	Combat.Strike.bEcho = IsForm(3, 1) && Combat.bPistolEcho;
	Combat.Strike.bRepel = IsForm(3, 2) && Combat.bPistolRepel;
	const bool bPracticeEcho = IsForm(3, 1) && bPracticePistolEcho;
	if (WeaponIndex == 3) Combat.bPistolEcho = Combat.bPistolRepel = bPracticePistolEcho = false;
	Combat.Strike.bCalibrated = IsForm(5, 2) && Combat.bCalibratedShot && GetVelocity().SizeSquared2D() < 25;
	if (Combat.Strike.bCalibrated) { Combat.bCalibratedShot = false; Combat.CalibrationAt = -2; }
	RogueExpedition::Sound(this, FName(*FString::Printf(TEXT("Weapon%d"), WeaponIndex)), Start);
	ARoguelitePresentation::Pulse(GetWorld(), Start, 8, FLinearColor(1,.56f,.12f), .09f);

	const FVector Chest = GetActorLocation() + FVector(0, 0, 25);
	FHitResult MuzzleBlock;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(RogueliteRifleShot), true, this);
	if (GetWorld()->LineTraceSingleByChannel(MuzzleBlock, Chest, Start, ECC_Visibility, Params))
	{
		if (!Cast<ARogueliteEnemy>(MuzzleBlock.GetActor()))
		{
			ARoguelitePresentation::Tracer(GetWorld(), Chest, MuzzleBlock.ImpactPoint, FLinearColor::Yellow);
			Combat.LastBlocked = CombatTime();
			return;
		}
		// Point-blank shots still intersect an enemy standing inside the muzzle.
		Start = Chest;
	}
	FVector Direction = (AimPoint - Start).GetSafeNormal();
	if (WeaponIndex == 4)
	{
		const bool bMoving = GetVelocity().SizeSquared2D() >= 25.;
		const float Spread = (bMoving ? 1.7f : .75f) * (bManualAiming ? .55f : 1.f) * (bMoving && IsForm(4, 1) ? .8f : 1.f);
		FRandomStream Scatter(HashCombineFast(GetTypeHash(UpgradeRandom.GetInitialSeed()), GetTypeHash(AttackSequence)));
		Direction = Scatter.VRandCone(Direction, FMath::DegreesToRadians(Spread));
	}
	const FVector End = Start + Direction * (WeaponRange * AttackRangeMultiplier);
	FVector LastImpact = Start;
	const FLinearColor TracerTint = WeaponIndex == 4 ? FLinearColor(1,.63f,.15f) : WeaponIndex == 5 ? FLinearColor(.38f,.94f,1) : FLinearColor(1,.86f,.54f);
	for (int32 Index = 0; Index < (IsForm(5, 1) ? 2 : 1); ++Index)
	{
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Params);
		ARoguelitePresentation::Tracer(GetWorld(), LastImpact, bHit ? Hit.ImpactPoint : End, TracerTint);
		if (!bHit) break;
		ARogueliteEnemy* HitEnemy = Cast<ARogueliteEnemy>(Hit.GetActor());
		if (!IsValidCombatEnemy(HitEnemy) || !HitEnemy->CanTakeCombatHit())
		{
			if (!HitEnemy && Hit.Distance < 120 && FVector::DistSquared(Hit.ImpactPoint, AimPoint) > 400.) Combat.LastBlocked = CombatTime();
			break;
		}
		LastImpact = Hit.ImpactPoint;
		const FVector Impact = HitEnemy->GetActorLocation();
		FVector Head;
		const bool bHeadshot = !HitEnemy->IsDevice() && HitEnemy->TraceHeadZone(Start, End, Head);
		const bool bTarget = !HitEnemy->IsDevice() && !HitEnemy->IsTrainingDummy();
		const bool bEcho = bTarget ? Combat.Strike.bEcho : HitEnemy->IsTrainingDummy() && !HitEnemy->IsDevice() && bPracticeEcho;
		const float Falloff = GunDamageAtDistance(Hit.Distance) / FMath::Max(.01f, GetWeaponDamage());
		const float Scale = Falloff * (Index == 0 ? 1.f : .65f) * (Combat.Strike.bCalibrated ? 1.35f : 1.f)
			* (bHeadshot ? 2.f : bEcho ? 1.4f : 1.f);
		DirectHit(HitEnemy, Scale, bHeadshot);
		if (bHeadshot && LastHitDamage > 0)
		{
			if (bTarget) ++HeadshotCount;
			if (IsForm(3, 1))
			{
				int32& Hits = bTarget ? Combat.PistolHeads : PracticePistolHeads;
				if (++Hits == 3)
				{
					if (bTarget) Combat.bPistolEcho = true;
					else bPracticePistolEcho = true;
				}
			}
			RogueExpedition::Sound(this, TEXT("Headshot"), Impact);
			SetCombatFeedback(FString::Printf(TEXT("爆头 · %.1f"), LastHitDamage));
		}
		if (bTarget && Index == 0) OnDirectShot(HitEnemy, bHeadshot, Hit.Distance);
		if (Combat.Strike.bRepel && bTarget && HitEnemy->IsAlive() && !HitEnemy->IsHeavy())
			HitEnemy->PushBy(Direction.GetSafeNormal2D() * (Combat.Relic == 1 ? 75.f : 60.f));
		Params.AddIgnoredActor(HitEnemy);
		if (Index == 0 && bTarget && bRicochet)
		{
			const auto Others = NearbyTargets(Impact, HitEnemy, 450.f);
			if (!Others.IsEmpty())
			{
				ARoguelitePresentation::Tracer(GetWorld(), Impact, Others[0]->GetActorLocation(), FLinearColor(.4f,.96f,1.f), .16f);
				SecondaryHit(Others[0], LastHitDamage * .5f, -1, 0, ERogueSecondary::Ricochet);
			}
		}
	}
}
void ARoguelitePlayerCharacter::RefreshLevelUp()
{
	static constexpr int32 Costs[] = {0, 12, 22, 34, 46, 60, 76, 94, 114, 136, 0};
	while (NextLevelExperience > 0 && Experience >= NextLevelExperience)
	{
		Experience -= NextLevelExperience;
		++Level;
		NextLevelExperience = RogueV8::UseReferenceStats() ? Costs[FMath::Min(Level, 10)] : 7 + Level * 4;
		if (NextLevelExperience == 0) Experience = 0;
		const bool bHealthLevel = (Level % 2 == 0);
		const float ShieldBeforeUpgrade = Shield;
		if (!RogueV8::UseReferenceStats())
		{
			if (bHealthLevel) { MaxHealth += 2; Health += 2; }
			else { MaxShield += 2; Shield += 2; }
			SetStatusMessage(bHealthLevel ? TEXT("升级 · 生命上限与当前生命 +2") : TEXT("升级 · 护盾上限与当前护盾 +2"));
		}
		else if (Level == 4)
		{
			MaxHealth += 4;
			Health += 4;
			SetStatusMessage(TEXT("升级 · 生命上限与当前生命 +4"));
		}
		else if (Level == 7)
		{
			MaxShield += 1;
			Shield += 1;
			SetStatusMessage(TEXT("升级 · 护盾上限与当前护盾 +1"));
		}
		else if (bHealthLevel)
		{
			Health = FMath::Min(MaxHealth, Health + 1);
			SetStatusMessage(TEXT("升级 · 回复 1 点生命"));
		}
		else
		{
			Shield = FMath::Min(MaxShield, Shield + 1);
			SetStatusMessage(TEXT("升级 · 回复 1 点护盾"));
		}
		LevelShieldRestored += Shield - ShieldBeforeUpgrade;
		ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() - FVector(0, 0, 76), 62, FLinearColor(.47f, 1.f, .65f), .24f);
		ARoguelitePresentation::Sound(GetWorld(), TEXT("Upgrade"), GetActorLocation(), .65f);
	}
}

ARogueliteInteractable* ARoguelitePlayerCharacter::FindNearbyInteractable() const
{
	ARogueliteInteractable* Best = nullptr;
	float BestDistance = 275.0f;
	for (TActorIterator<ARogueliteInteractable> It(GetWorld()); It; ++It)
	{
		ARogueliteInteractable* Candidate = *It;
		if (!IsValid(Candidate) || !Candidate->ShouldShowPrompt())
		{
			continue;
		}
		const float Distance = FVector::Dist2D(GetActorLocation(), Candidate->GetActorLocation());
		if (Distance < BestDistance && FMath::Abs(GetActorLocation().Z - Candidate->GetActorLocation().Z) < 300.0f)
		{
			Best = Candidate;
			BestDistance = Distance;
		}
	}
	return Best;
}

ARoguelitePickup::ARoguelitePickup()
{
	PrimaryActorTick.bCanEverTick = true;
	Sphere = CreateDefaultSubobject<USphereComponent>(TEXT("PickupSphere"));
	Sphere->InitSphereRadius(34.0f);
	Sphere->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Sphere->SetCollisionObjectType(ECC_WorldDynamic);
	Sphere->SetCollisionResponseToAllChannels(ECR_Overlap);
	Sphere->OnComponentBeginOverlap.AddDynamic(this, &ARoguelitePickup::OnPickupOverlap);
	SetRootComponent(Sphere);

	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("PickupVisual"));
	Visual->SetupAttachment(Sphere);
	Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (UStaticMesh* Mesh = Roguelite::LoadEngineMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		Visual->SetStaticMesh(Mesh);
	}
	Visual->SetRelativeScale3D(FVector(0.22f));
}

void ARoguelitePickup::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player || Player->IsDead())
	{
		return;
	}
	const FVector ToPlayer = Player->GetActorLocation() + FVector(0.0f, 0.0f, 30.0f) - GetActorLocation();
	const float Distance = ToPlayer.Size();
	const float Radius = Player->GetPickupRange();
	if (Distance < Radius)
	{
		const float Speed = FMath::GetMappedRangeValueClamped(FVector2D(Radius, 50.0f), FVector2D(500.0f, 1500.0f), Distance);
		SetActorLocation(GetActorLocation() + ToPlayer.GetSafeNormal() * Speed * DeltaSeconds, true);
	}
}

void ARoguelitePickup::Initialize(bool bIsGoldPickup, int32 NewValue)
{
	bGoldPickup = bIsGoldPickup;
	Value = FMath::Max(1, NewValue);
	Roguelite::ApplyTint(Visual, bGoldPickup ? FLinearColor(1.0f, 0.69f, 0.05f, 1.0f) : FLinearColor(0.05f, 0.94f, 0.26f, 1.0f));
	// SpawnActor may register an overlap before the drop value has been assigned.
	auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (Hero && Sphere->IsOverlappingActor(Hero)) Collect(Hero);
}

void ARoguelitePickup::OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
	UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult)
{
	Collect(Cast<ARoguelitePlayerCharacter>(OtherActor));
}

void ARoguelitePickup::Collect(ARoguelitePlayerCharacter* Player)
{
	if (!IsValid(Player) || Player->IsDead() || Value <= 0 || IsActorBeingDestroyed()) return;
	const int32 Amount = Value;
	Value = 0;
	if (bGoldPickup) Player->CollectDroppedGold(Amount);
	else Player->AddExperience(Amount);
	Destroy();
}

ARogueliteInteractable::ARogueliteInteractable()
{
	PrimaryActorTick.bCanEverTick = false;
	Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("InteractableVisual"));
	SetRootComponent(Visual);
	Visual->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Visual->SetCollisionObjectType(ECC_WorldStatic);
	if (UStaticMesh* Cube = Roguelite::LoadEngineMesh(TEXT("/Engine/BasicShapes/Cube.Cube")))
	{
		Visual->SetStaticMesh(Cube);
	}
}

void ARogueliteInteractable::Interact(ARoguelitePlayerCharacter* Player)
{
}

void ARogueliteInteractable::SetTint(const FLinearColor& Color)
{
	Roguelite::ApplyTint(Visual, Color);
}

ARogueliteAltar::ARogueliteAltar()
{
	SetActorScale3D(FVector(1.0f, 1.0f, 1.5f));
	SetTint(FLinearColor(0.42f, 0.05f, 0.75f, 1.0f));
}

bool ARogueliteAltar::CanInteract() const
{
	if (bActivated)
	{
		return false;
	}
	const ARogueliteGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	return GameMode && GameMode->GetKillCount() >= GameMode->GetKillGoal();
}

FString ARogueliteAltar::GetPrompt() const
{
	const ARogueliteGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	if (!GameMode)
	{
		return TEXT("守卫祭坛");
	}
	return GameMode->GetKillCount() >= GameMode->GetKillGoal()
		? TEXT("E  挑战守卫")
		: FString::Printf(TEXT("守卫祭坛  已击败 %d / %d"), GameMode->GetKillCount(), GameMode->GetKillGoal());
}

void ARogueliteAltar::Interact(ARoguelitePlayerCharacter* Player)
{
	if (bActivated || !CanInteract())
	{
		return;
	}
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
	{
		bActivated = GameMode->SpawnBossAt(GetActorLocation() + FVector(350.0f, 0.0f, 0.0f));
	}
	if (bActivated) SetTint(FLinearColor(0.75f, 0.05f, 0.92f, 1.0f));
	if (Player && bActivated)
	{
		Player->SetStatusMessage(TEXT("守卫已苏醒：观察预警，准备闪避！"));
	}
}

ARogueliteGameMode::ARogueliteGameMode()
{
	DefaultPawnClass = ARoguelitePlayerCharacter::StaticClass();
	PlayerControllerClass = ARoguelitePlayerController::StaticClass();
	HUDClass = ARogueliteHUD::StaticClass();
	PrimaryActorTick.bCanEverTick = false;
	CubeMesh = Roguelite::LoadEngineMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
}

void ARogueliteGameMode::BeginPlay()
{
	Super::BeginPlay();
	int32 ParsedSeed = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("seed="), ParsedSeed))
	{
		RunSeed = ParsedSeed;
	}
	else
	{
		RunSeed = static_cast<int32>(FDateTime::UtcNow().GetTicks() & 0x7fffffff);
	}
#if !UE_BUILD_SHIPPING
	int32 ParsedSurge = 0;
	if (FParse::Value(FCommandLine::Get(), TEXT("swarm="), ParsedSurge) && ParsedSurge > 0)
	{
		SurgeTime = static_cast<float>(ParsedSurge);
	}
#endif
	if (auto* Journey = RogueJourney::Get(this))
	{
		if (Journey->Arrival == ERogueArrival::Retry) RunSeed = Journey->PendingSeed;
		if (Journey->Arrival == ERogueArrival::Restore) RunSeed = Journey->Profile.Saved.Record.Seed;
	}
	RandomStream.Initialize(RunSeed);
	BuildArena();
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("p1verify"))) GetWorld()->SpawnActor<ARogueliteJourneyVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("pressureaudit"))) GetWorld()->SpawnActor<ARoguelitePressureVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("campaignverify"))) GetWorld()->SpawnActor<ARogueliteCampaignVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("roominputverify")) || FParse::Param(FCommandLine::Get(), TEXT("fullinput"))) GetWorld()->SpawnActor<ARogueliteDungeonVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("manualverify"))) GetWorld()->SpawnActor<ARogueliteManualVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("buildrewardverify"))) GetWorld()->SpawnActor<ARogueliteRouteVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("weaponverify"))) GetWorld()->SpawnActor<ARogueliteWeaponVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("foeverify"))) GetWorld()->SpawnActor<ARogueliteFoeVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("manualmotionverify"))) GetWorld()->SpawnActor<ARogueliteSwordDashVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("dungeonverify")) || FParse::Param(FCommandLine::Get(), TEXT("dungeonplayverify")) || FParse::Param(FCommandLine::Get(), TEXT("dungeonfaults"))) GetWorld()->SpawnActor<ARogueliteDungeonVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("experienceverify"))) GetWorld()->SpawnActor<ARogueliteExperienceVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("feelverify"))) GetWorld()->SpawnActor<ARogueliteFeelVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("combatverify"))) GetWorld()->SpawnActor<ARogueliteCombatVerification>();
	if (FParse::Param(FCommandLine::Get(), TEXT("fullverify")) || FParse::Param(FCommandLine::Get(), TEXT("routeverify"))) GetWorld()->SpawnActor<ARoguelitePlaythrough>();
	if (FParse::Param(FCommandLine::Get(), TEXT("mvpverify")) || FParse::Param(FCommandLine::Get(), TEXT("navverify")) || FParse::Param(FCommandLine::Get(), TEXT("loadverify")))
	{
		GetWorld()->SpawnActor<ARogueliteVerification>();
	}
#endif
}

bool ARogueliteGameMode::ValidateNavigation() const
{
	if (bDungeonMode) return Dungeon && Dungeon->ValidateNavigation();
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Nav || RoomCenters.Num() < (bCombatTrial ? 4 : 6)) return false;
	FNavLocation Start;
	if (!Nav->ProjectPointToNavigation(FVector(0, -200, 60), Start, FVector(80, 80, 200))) return false;
	bool bAllValid = true;
	for (const FVector& Center : RoomCenters)
	{
		// Chest/altar centers are solid objects. Validate the walkable interaction approach.
		const FVector Approach = Center - Center.GetSafeNormal2D() * 200.0f + FVector(0, 0, 60);
		FNavLocation End;
		const bool bProjected = Nav->ProjectPointToNavigation(Approach, End, FVector(80, 80, 200));
		UNavigationPath* Path = bProjected ? Nav->FindPathToLocationSynchronously(GetWorld(), Start.Location, End.Location) : nullptr;
		const bool bValid = Path && Path->IsValid() && !Path->IsPartial();
		UE_LOG(LogTemp, Display, TEXT("MVP_NAV seed=%d center=%s valid=%d"), RunSeed, *Center.ToString(), bValid);
		bAllValid &= bValid;
	}
	return bAllValid;
}

void ARogueliteGameMode::StartRun(ERogueliteRole ChosenRole)
{
	if (bCombatTrial && !FParse::Param(FCommandLine::Get(), TEXT("manualverify")) && !FParse::Param(FCommandLine::Get(), TEXT("manualmotionverify"))) ChosenRole = ERogueliteRole::Swordfighter;
	if (bRunOver)
	{
		return;
	}
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Player)
	{
		return;
	}
	if (bRunStarted)
	{
		return;
	}
	if (IsValid(Camp)) { Camp->Destroy(); Camp=nullptr; }
	if (auto* PC=Cast<APlayerController>(Player->GetController())) PC->SetViewTarget(Player);
	Player->SetRole(ChosenRole);
	if (bJourneyFlow)
	{
		if (auto* Journey = RogueJourney::Get(this))
		{
			const auto& Setup = Journey->Active.Setup;
			const int32 ClassIndex = int32(ChosenRole);
			const bool bTrial = Setup.Challenge == EExpeditionChallenge::FixedBuild;
			Player->ConfigureStartingLoadout(bTrial ? ClassIndex*3 : Setup.Weapon[ClassIndex],bTrial ? 0 : Setup.Form[ClassIndex],
				bTrial ? 0 : Setup.Skill[ClassIndex],RogueExpedition::HasBurst(this,ClassIndex),Setup.Outfit[ClassIndex]);
			if (bTrial)
			{
				Player->GrantCircuit(ClassIndex ? 4 : 0,2);
				Player->GrantCircuit(ClassIndex ? 8 : 4,2);
				Player->GrantCircuit(ClassIndex ? 9 : 14);
				Player->GrantRelic(ClassIndex ? 6 : 0);
			}
		}
	}
	Player->SetRunActive(true);
	bRunStarted = true;
	RunStartTime = GetWorld()->GetTimeSeconds();
	GetWorldTimerManager().ClearTimer(WaveTimer);
	if (bDungeonMode && Dungeon)
	{
		Dungeon->StartRun();
		Player->SetStatusMessage(Dungeon->GetFloorName() + TEXT("    ·    沿金色路标前进"));
	}
	else if (!FParse::Param(FCommandLine::Get(), TEXT("manualverify")) && !FParse::Param(FCommandLine::Get(), TEXT("manualmotionverify")))
	{
		GetWorldTimerManager().SetTimer(WaveTimer, this, &ARogueliteGameMode::SpawnEnemyWave, 0.8f, false);
		Player->SetStatusMessage(bCombatTrial ? TEXT("历史试炼 · 击败 12 名敌人，然后挑战守卫") : TEXT("历史遗迹 · 击败敌人，收集经验与金币"));
	}
}

void ARogueliteGameMode::NotifyEnemyDefeated(ARogueliteEnemy* Enemy)
{
	if (!Enemy || bRunOver)
	{
		return;
	}
	if (bDungeonMode)
	{
		if (Dungeon && Dungeon->NotifyEnemyDefeated(Enemy))
		{
			++KillCount;
			if (Enemy->IsGuard()) { Boss = nullptr; bBossActive = false; }
		}
		return;
	}
	if (Enemy->IsGuard())
	{
		Boss = nullptr;
		EndRun(true);
		return;
	}
	++KillCount;
	int32 Alive = 0;
	CountAliveEnemies(Alive);
	if (Alive == 0)
	{
		GetWorldTimerManager().SetTimer(WaveTimer, this, &ARogueliteGameMode::SpawnEnemyWave, 3.0f, false);
	}
}

void ARogueliteGameMode::EndRun(bool bInVictory)
{
	if (bRunOver)
	{
		return;
	}
	bRunOver = true;
	ARoguelitePresentation::ResetTransientEffects(GetWorld());
	const ARoguelitePlayerCharacter* CurrentPlayer = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	bVictory = bInVictory && CurrentPlayer && !CurrentPlayer->IsDead();
	if (bJourneyFlow)
		if (auto* Journey = RogueJourney::Get(this)) Journey->Finish(*this,bVictory);
	GetWorldTimerManager().ClearTimer(WaveTimer);
	if (ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
	{
		Player->SetRunActive(false);
		Player->SetStatusMessage(bVictory ? TEXT("挑战成功") : TEXT("挑战失败"));
	}
	if (APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0))
	{
		PC->SetPause(true);
		if (bJourneyFlow)
			if (auto* Controller = Cast<ARoguelitePlayerController>(PC))
				if (!ARogueliteFinale::Present(*Controller,bVictory)) Controller->ShowRunResult();
	}
}

bool ARogueliteGameMode::SpawnBossAt(const FVector& Location)
{
	if (bDungeonMode && (!IsValid(Boss) || !Boss->IsAlive())) { Boss = nullptr; bBossActive = false; }
	if (bBossActive || bRunOver)
	{
		return false;
	}
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	FNavLocation Projected;
	if (!Nav || !Nav->ProjectPointToNavigation(Location, Projected, FVector(160, 160, 250))) return false;
	const ERogueliteEnemyType Type = bDungeonMode && Dungeon ? Dungeon->GetBossTypeForFloor() : ERogueliteEnemyType::Guard;
	Boss = SpawnEnemy(Type, Projected.Location + FVector(0, 0, 100), 1.0f);
	bBossActive = Boss != nullptr;
	return bBossActive;
}

float ARogueliteGameMode::GetRunTime() const
{
	return bRunStarted && GetWorld() ? float(FMath::Max(0.0,GetWorld()->GetTimeSeconds() - RunStartTime)) : 0.0f;
}

FString ARogueliteGameMode::GetRunClock() const
{
	const int32 TotalSeconds = FMath::FloorToInt(GetRunTime());
	return FString::Printf(TEXT("%02d:%02d"), TotalSeconds / 60, TotalSeconds % 60);
}

void ARogueliteGameMode::BuildArena()
{
	if (bDungeonMode)
	{
		Dungeon = GetWorld()->SpawnActor<ARogueliteDungeon>();
		if (Dungeon) { Dungeon->Generate(this, RunSeed); for (const auto& Room : Dungeon->GetRooms()) RoomCenters.Add(Room.Center); }
		return;
	}
	if (bCombatTrial) { BuildCombatTrialArena(); return; }
	if (!GetWorld() || !CubeMesh)
	{
		return;
	}

	if (ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0.0f, 0.0f, 700.0f), FRotator(-45.0f, -30.0f, 0.0f)))
	{
		Sun->GetLightComponent()->SetIntensity(10000.0f);
		Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	}
	if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>(FVector(0.0f, 0.0f, 500.0f), FRotator::ZeroRotator))
	{
		Sky->GetLightComponent()->SetIntensity(1.15f);
		Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable);
		Sky->GetLightComponent()->RecaptureSky();
	}

	RoomCenters.Reset();
	const int32 RingRooms = RandomStream.RandRange(5, 7);
	TArray<FVector> PlannedCenters;
	TArray<float> PlannedWidths;
	bool bLayoutValid = false;
	for (int32 Attempt = 0; Attempt < 16 && !bLayoutValid; ++Attempt)
	{
		PlannedCenters.Reset(); PlannedWidths.Reset(); bLayoutValid = true;
		for (int32 Index = 0; Index < RingRooms; ++Index)
		{
			const float Angle = 2.0f * PI * Index / RingRooms + RandomStream.FRandRange(-0.04f, 0.04f);
			const float Radius = RandomStream.FRandRange(2200.0f, 2400.0f);
			const FVector Center(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, RandomStream.FRandRange(-100.0f, 360.0f));
			const float Width = Index == RingRooms - 1 ? 12.0f : RandomStream.FRandRange(11.0f, 12.0f);
			for (int32 Previous = 0; Previous < PlannedCenters.Num(); ++Previous)
			{
				const FVector Delta = Center - PlannedCenters[Previous];
				const float Clearance = (Width + PlannedWidths[Previous]) * 50.0f + 30.0f;
				if (FMath::Abs(Delta.X) < Clearance && FMath::Abs(Delta.Y) < Clearance) bLayoutValid = false;
			}
			PlannedCenters.Add(Center); PlannedWidths.Add(Width);
		}
	}
	const bool bFallback = !bLayoutValid || FParse::Param(FCommandLine::Get(), TEXT("fallbackmap"));
	if (bFallback)
	{
		PlannedCenters.Reset(); PlannedWidths.Reset();
		for (int32 Index = 0; Index < RingRooms; ++Index)
		{
			const float Angle = 2.0f * PI * Index / RingRooms;
			PlannedCenters.Add(FVector(FMath::Cos(Angle) * 2400, FMath::Sin(Angle) * 2400, Index % 2 ? 100 : 0));
			PlannedWidths.Add(11.0f);
		}
	}
	UE_LOG(LogTemp, Display, TEXT("MVP_LAYOUT seed=%d rooms=%d nonoverlap=1 fallback=%d"), RunSeed, RingRooms + 1, bFallback);
	const FVector StartCenter(0.0f, 0.0f, 0.0f);
	RoomCenters.Add(StartCenter);
	SpawnBox(StartCenter + FVector(0.0f, 0.0f, -20.0f), FVector(15.0f, 15.0f, 0.4f), FRotator::ZeroRotator,
		FLinearColor(0.12f, 0.16f, 0.22f, 1.0f));

	for (int32 Index = 0; Index < RingRooms; ++Index)
	{
		const FVector Center = PlannedCenters[Index];
		const float Height = Center.Z;
		RoomCenters.Add(Center);
		const bool bBossRoom = Index == RingRooms - 1;
		const float RoomWidth = PlannedWidths[Index];

		FVector Direction(Center.X, Center.Y, 0.0f);
		Direction.Normalize();
		// Meet the platforms near their edges. A center-to-center slope runs under
		// the raised room floor and leaves an unwalkable vertical lip at its edge.
		const float EdgeFactor = FMath::Max(FMath::Abs(Direction.X), FMath::Abs(Direction.Y));
		const FVector BridgeStart = Direction * (750.0f / EdgeFactor - 80.0f);
		const FVector BridgeEnd = Center - Direction * (RoomWidth * 50.0f / EdgeFactor - 20.0f);
		const FVector BridgeDelta = BridgeEnd - BridgeStart;
		const FVector BridgeCenter = (BridgeStart + BridgeEnd) * 0.5f + FVector(0.0f, 0.0f, -17.5f);
		FRotator BridgeRotation = Direction.Rotation();
		BridgeRotation.Pitch = FMath::RadiansToDegrees(FMath::Atan2(Height, BridgeDelta.Size2D()));
		SpawnBox(BridgeCenter, FVector((BridgeDelta.Size() + 20.0f) / 100.0f, 4.0f, 0.35f), BridgeRotation,
			FLinearColor(0.25f, 0.29f, 0.34f, 1.0f));
		BuildRoom(Center, Index + 1, RandomStream, bBossRoom, RoomWidth);

		if (bBossRoom)
		{
			if (ARogueliteAltar* Altar = GetWorld()->SpawnActor<ARogueliteAltar>(Center + FVector(0.0f, 0.0f, 95.0f), FRotator::ZeroRotator))
			{
				GeneratedActors.Add(Altar);
			}
		}
		else if (Index == 0 || Index == 2 || Index == 3)
		{
			if (ARogueliteChest* Chest = GetWorld()->SpawnActor<ARogueliteChest>(Center + FVector(0.0f, 0.0f, 70.0f), FRotator::ZeroRotator))
			{
				Chest->Configure(Index == 0 ? 0 : (Index == 2 ? 1 : 2));
				GeneratedActors.Add(Chest);
			}
		}
	}
	// Runtime-generated floors need dynamic navigation covering the whole arena.
	if (ANavMeshBoundsVolume* Bounds = GetWorld()->SpawnActor<ANavMeshBoundsVolume>())
	{
		UBoxComponent* Box = NewObject<UBoxComponent>(Bounds);
		Bounds->AddInstanceComponent(Box);
		Box->SetupAttachment(Bounds->GetRootComponent());
		Box->SetBoxExtent(FVector(4000.0f, 4000.0f, 1000.0f));
		Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetCanEverAffectNavigation(false);
		Box->RegisterComponent();
		if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
		{
			Nav->OnNavigationBoundsUpdated(Bounds);
		}
	}
}

void ARogueliteGameMode::BuildRoom(const FVector& Center, int32 RoomIndex, FRandomStream& Stream, bool bBossRoom, float Width)
{
	const FLinearColor FloorTint = bBossRoom ? FLinearColor(0.19f, 0.11f, 0.27f, 1.0f)
		: FLinearColor(0.17f + 0.015f * (RoomIndex % 3), 0.20f, 0.24f, 1.0f);
	SpawnBox(Center + FVector(0.0f, 0.0f, -20.0f), FVector(Width, Width, 0.4f), FRotator::ZeroRotator, FloorTint);

	const int32 Pillars = bBossRoom ? 5 : Stream.RandRange(3, 6);
	for (int32 Index = 0; Index < Pillars; ++Index)
	{
		const float X = Stream.FRandRange(-Width * 45.0f, Width * 45.0f);
		const float Y = Stream.FRandRange(-Width * 45.0f, Width * 45.0f);
		const FVector Approach = Center.GetSafeNormal2D();
		if (FVector2D(X, Y).Size() < 300.0f || FMath::Abs(-Approach.Y * X + Approach.X * Y) < 250.0f)
		{
			continue;
		}
		const float Height = Stream.FRandRange(0.8f, 2.5f);
		SpawnBox(Center + FVector(X, Y, Height * 50.0f), FVector(Stream.FRandRange(0.6f, 1.2f), 1.0f, Height),
			FRotator::ZeroRotator, FLinearColor(0.27f, 0.32f, 0.38f, 1.0f));
	}
}

AStaticMeshActor* ARogueliteGameMode::SpawnBox(const FVector& Location, const FVector& Scale, const FRotator& Rotation,
	const FLinearColor& Tint, bool bUseTint)
{
	if (!GetWorld() || !CubeMesh)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AStaticMeshActor* Box = GetWorld()->SpawnActor<AStaticMeshActor>(Location, Rotation, Params);
	if (!Box)
	{
		return nullptr;
	}
	Box->GetStaticMeshComponent()->SetStaticMesh(CubeMesh);
	Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Static);
	Box->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	Box->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
	Box->SetActorScale3D(Scale);
	if (bUseTint)
	{
		Roguelite::ApplyTint(Box->GetStaticMeshComponent(), Tint);
	}
	GeneratedActors.Add(Box);
	return Box;
}

void ARogueliteGameMode::SpawnEnemyWave()
{
	if (bDungeonMode || FParse::Param(FCommandLine::Get(), TEXT("manualverify")) || FParse::Param(FCommandLine::Get(), TEXT("manualmotionverify"))) return;
	if (!bRunStarted || bRunOver || bBossActive || KillCount >= KillGoal || !GetWorld())
	{
		return;
	}
	constexpr int32 MaxConcurrentEnemies = 2;
	int32 Alive = 0;
	CountAliveEnemies(Alive);
	if (Alive > 0)
	{
		return;
	}
	const float Elapsed = GetRunTime();
	const float Pressure = Elapsed >= SurgeTime ? 1.5f : 1.0f;
	const int32 Amount = FMath::Min(KillGoal - KillCount, RandomStream.RandRange(1, MaxConcurrentEnemies));
	for (int32 Index = 0; Index < Amount && Alive < MaxConcurrentEnemies; ++Index)
	{
		const bool Runner = bCombatTrial ? (KillCount + Index) % 3 == 2 : RandomStream.FRand() < 0.24f;
		const ERogueliteEnemyType Type = Runner ? ERogueliteEnemyType::Runner : ERogueliteEnemyType::Grunt;
		FVector SpawnLocation;
		if (PickSpawnLocation(SpawnLocation) && SpawnEnemy(Type, SpawnLocation, Pressure))
		{
			++Alive;
		}
	}
	UE_LOG(LogTemp, Display, TEXT("MVP_WAVE seed=%d alive=%d kills=%d pressure=%.1f time=%.1f"), RunSeed, Alive, KillCount, Pressure, Elapsed);
	if (Alive == 0)
	{
		// Navigation can still be rebuilding immediately after map creation.
		GetWorldTimerManager().SetTimer(WaveTimer, this, &ARogueliteGameMode::SpawnEnemyWave, 1.0f, false);
	}
}

ARogueliteEnemy* ARogueliteGameMode::SpawnEnemy(ERogueliteEnemyType Type, const FVector& Location, float Pressure)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
	ARogueliteEnemy* Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(Location, FRotator::ZeroRotator, Params);
	if (Enemy)
	{
		Enemy->Configure(Type, Pressure, Dungeon ? Dungeon->GetFloorNumber() : INDEX_NONE);
	}
	return Enemy;
}

void ARogueliteGameMode::CountAliveEnemies(int32& OutAlive) const
{
	OutAlive = 0;
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && (*It)->IsAlive())
		{
			++OutAlive;
		}
	}
}

bool ARogueliteGameMode::PickSpawnLocation(FVector& Location)
{
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	if (!Player || !Nav) return false;
	const FVector Origin = Player->GetActorLocation();
	for (int32 Attempt = 0; Attempt < 32; ++Attempt)
	{
		const float Angle = RandomStream.FRandRange(0.0f, 2.0f * PI);
		const float Radius = RandomStream.FRandRange(430.0f, 700.0f);
		FNavLocation Projected;
		const FVector Candidate = Origin + FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f);
		if (!Nav->ProjectPointToNavigation(Candidate, Projected, FVector(110.0f, 110.0f, 500.0f))) continue;
		if (FVector::Dist2D(Origin, Projected.Location) < 350.0f) continue;
		UNavigationPath* Path = Nav->FindPathToLocationSynchronously(this, Projected.Location, Origin);
		if (!Path || !Path->IsValid() || Path->IsPartial()) continue;
		Location = Projected.Location + FVector(0.0f, 0.0f, 100.0f);
		return true;
	}
	return false;
}

bool ARogueliteGameMode::IsEnemyActiveForPlayer(const ARogueliteEnemy* Enemy) const
{
	if (bInCamp) return IsValid(Enemy) && Enemy->IsTrainingDummy() && Enemy->IsAlive();
	return bDungeonMode ? Dungeon && Dungeon->IsEnemyActiveForPlayer(Enemy) : Enemy && Enemy->IsAlive();
}

bool ARogueliteGameMode::CanPlayerAttack() const
{
	return bInCamp || (bRunStarted && !bRunOver && (!bDungeonMode || (Dungeon && Dungeon->CanPlayerAttack())));
}

void ARoguelitePlayerController::BeginPlay()
{
	Super::BeginPlay();
	SetControlRotation(FRotator(-28.0f, 0.0f, 0.0f));
	InitializeMenuFlow();
}

void ARoguelitePlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	Controls.Load();
	ReloadBindings();
}

void ARoguelitePlayerController::OnChooseSword()
{
	if (MenuScreen != ERogueliteMenuScreen::None) { if (MenuScreen == ERogueliteMenuScreen::Main) SelectMenuRole(ERogueliteRole::Swordfighter); return; }
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn(); PawnCharacter && PawnCharacter->HasPendingUpgrade())
	{
		ChooseUpgrade(0);
		return;
	}
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
	{
		if (GameMode->IsInCamp()) return;
		GameMode->StartRun(ERogueliteRole::Swordfighter);
	}
}

void ARoguelitePlayerController::OnChooseGun()
{
	if (MenuScreen != ERogueliteMenuScreen::None) { if (MenuScreen == ERogueliteMenuScreen::Main) SelectMenuRole(ERogueliteRole::Gunner); return; }
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn(); PawnCharacter && PawnCharacter->HasPendingUpgrade())
	{
		ChooseUpgrade(1);
		return;
	}
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
	{
		if (GameMode->IsInCamp()) return;
		GameMode->StartRun(ERogueliteRole::Gunner);
	}
}

void ARoguelitePlayerController::OnUpgradeOne() { ChooseUpgrade(0); }
void ARoguelitePlayerController::OnUpgradeTwo() { ChooseUpgrade(1); }
void ARoguelitePlayerController::OnUpgradeThree() { ChooseUpgrade(2); }

void ARoguelitePlayerController::OnPreviewChest()
{
	if (MenuScreen == ERogueliteMenuScreen::None)
		if (auto* PawnCharacter = GetRoguelitePawn()) PawnCharacter->PreviewChest();
}

void ARoguelitePlayerController::OnInteract()
{
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn(); PawnCharacter && IsGameplayInputAllowed())
	{
		PawnCharacter->TryInteract();
	}
}

void ARoguelitePlayerController::OnToggleLock()
{
	ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn();
	ARogueliteGameMode* GameMode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	if (!PawnCharacter || !GameMode || !GameMode->IsRunStarted() || IsPaused())
	{
		return;
	}
	if (PawnCharacter->GetLockedTargetLabel().Len() > 0)
	{
		PawnCharacter->SetLockedTarget(nullptr);
		return;
	}

	FHitResult Hit;
	ARogueliteEnemy* Target = nullptr;
	if (GetHitResultUnderCursorByChannel(UEngineTypes::ConvertToTraceType(ECC_Pawn), false, Hit))
	{
		Target = Cast<ARogueliteEnemy>(Hit.GetActor());
	}
	if (!Target)
	{
		FVector2D ScreenCenter(0.0f, 0.0f);
		int32 ViewX = 0;
		int32 ViewY = 0;
		GetViewportSize(ViewX, ViewY);
		ScreenCenter = FVector2D(ViewX * 0.5f, ViewY * 0.5f);
		float BestScreenDistance = 150.0f;
		for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
		{
			ARogueliteEnemy* Candidate = *It;
			FVector2D ScreenPosition;
			if (Candidate && Candidate->IsAlive() && ProjectWorldLocationToScreen(Candidate->GetActorLocation(), ScreenPosition))
			{
				const float ScreenDistance = FVector2D::Distance(ScreenPosition, ScreenCenter);
				if (ScreenDistance < BestScreenDistance)
				{
					BestScreenDistance = ScreenDistance;
					Target = Candidate;
				}
			}
		}
	}
	if (Target)
	{
		PawnCharacter->SetLockedTarget(Target);
	}
 	else
	{
		// Also support captured mouse/gamepad views without a cursor hit.
		float BestDot = 0.65f;
		for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
		{
			const FVector Delta = It->GetActorLocation() - PawnCharacter->GetActorLocation();
			const float Dot = FVector::DotProduct(GetControlRotation().Vector(), Delta.GetSafeNormal());
			if (It->IsAlive() && Delta.Size() < 2400 && Dot > BestDot && LineOfSightTo(*It)) { Target = *It; BestDot = Dot; }
		}
		if (Target) PawnCharacter->SetLockedTarget(Target);
	}
}

void ARoguelitePlayerController::OnPause()
{
	if (MenuScreen == ERogueliteMenuScreen::Settings) BackFromSettings();
	else if (MenuScreen == ERogueliteMenuScreen::Pause) ResumeGame();
	else if (MenuScreen == ERogueliteMenuScreen::None) ShowPauseMenu();
}

void ARoguelitePlayerController::OnRestart()
{
	if (ARogueliteGameMode* GameMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); GameMode && GameMode->IsRunOver())
	{
		if (GameMode->UsesJourneyFlow()) ReturnToCamp(); else RestartGame();
	}
	else if (IsGameplayInputAllowed())
	{
		if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->ReloadWeapon();
	}
}

void ARoguelitePlayerController::ChooseUpgrade(int32 Choice)
{
	if (MenuScreen != ERogueliteMenuScreen::None) return;
	if (MenuScreen != ERogueliteMenuScreen::None) return;
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn(); PawnCharacter && PawnCharacter->HasPendingUpgrade())
	{
		PawnCharacter->ChooseUpgrade(Choice);
	}
}

ARoguelitePlayerCharacter* ARoguelitePlayerController::GetRoguelitePawn() const
{
	return Cast<ARoguelitePlayerCharacter>(GetPawn());
}

