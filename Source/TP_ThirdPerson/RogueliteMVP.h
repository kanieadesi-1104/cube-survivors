#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RogueliteRoute.h"
#include "RogueliteMVP.generated.h"

class UCameraComponent;
class UMaterialInterface;
class USceneComponent;
class USphereComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UStaticMesh;
class AStaticMeshActor;
class ARogueliteEnemy;
class ARogueliteDungeon;
class ARogueliteChest;
class ARogueliteInteractable;
class ARoguelitePlayerCharacter;
struct FInputActionValue;
class UInputMappingContext;
class SWidget;
class ARogueliteCamp;

UENUM(BlueprintType)
enum class ERogueliteRole : uint8
{
	Swordfighter,
	Gunner
};

UENUM()
enum class ERogueliteMenuScreen : uint8
{
	None,
	Main,
	Pause,
	Settings,
	RegionComplete,
	Result
};

UENUM(BlueprintType)
enum class ERogueliteEnemyType : uint8
{
	Grunt,
	Runner,
	Guard,
	Shooter,
	Bulwark,
	Stormcaller,
	IronRam,
	RuinsMite,
	TideCaster,
	ForgeCharger,
	WindDiver,
	HoverArcher
};

UCLASS()
class TP_THIRDPERSON_API ARoguelitePlayerCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	ARoguelitePlayerCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void Landed(const FHitResult& Hit) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void RequestManualAttack(bool bHeldRepeat = false);
	void BeginTrigger();
	void EndTrigger() { bTriggerHeld = false; }
	void ReloadWeapon(bool bManual = true);
	void PreviewChest();
	void ResetFloorRewards();
	FString GetRouteReadout() const;
	FString GetRouteFeedback() const;
	ERogueRoute GetRoute() const { return Route; }
	int32 GetAdvance() const { return Advance; }
	int32 GetRouteTriggers() const { return RouteTriggers; }
	int32 GetPaidPurchases() const { return PaidPurchases; }
	int32 GetReloadCount() const { return ReloadCount; }
	float GetStaminaSpent() const { return StaminaSpent; }
	int32 GetGoldCollected() const { return GoldCollected; }
	int32 GetGoldSpent() const { return GoldSpent; }
	float GetGroundSpeedBonus() const;
	FRogueliteOffer QuoteChest(int32 Tier, int32 Seed, int32 Floor, int32 Room, bool bBoss) const;
	void ApplyChestReward(int32 Tier);
	void EquipWeapon(int32 NewIndex);
	void CycleWeapon();
	bool IsWeaponUnlocked(int32 Index) const { return Index >= 0 && Index < 6 && (UnlockedWeapons & (1 << Index)) != 0; }
	bool TryDeflectProjectile(const FVector& Start, const FVector& End, float Radius);
	float GetShield() const { return Shield; }
	float GetPassiveShieldRestored() const { return PassiveShieldRestored; }
	float GetRouteShieldRestored() const { return RouteShieldRestored; }
	float GetLevelShieldRestored() const { return LevelShieldRestored; }
	int32 GetGuardedHitCount() const { return GuardedHitCount; }
	float GetMaxShield() const { return MaxShield; }
	float GetStamina() const { return Stamina; }
	float GetMaxStamina() const { return MaxStamina; }
	int32 GetWeaponIndex() const { return WeaponIndex; }
	const TCHAR* GetWeaponName() const;
	FString GetWeaponReadout() const;
	float GetWeaponDamage() const;
	float GetAttackIntervalSeconds() const;
	int32 GetMagazineAmmo() const { return MagazineAmmo; }
	int32 GetMagazineCapacity() const { return MagazineCapacity; }
	bool IsReloading() const { return ReloadRemaining > 0; }
	int32 GetHeadshotCount() const { return HeadshotCount; }
	int32 GetDeflectedCount() const { return DeflectedCount; }
	float GetLastHitDamage() const { return LastHitDamage; }
	void BeginManualAim();
	void EndManualAim();
	void ResetCombatInput();
	bool IsManualAiming() const { return bManualAiming; }
	int32 GetAcceptedAttackCount() const { return AttackSequence; }
	float GetAttackCooldownRemaining() const { return FMath::Max(0.0f, GetAttackIntervalSeconds() - AttackTimer); }
	int32 GetKnifeChainHits() const { return KnifeChainHits; }
	FVector GetManualAimPoint() const;
	FVector GetCurrentAimDirection() const;
	bool IsValidCombatEnemy(const ARogueliteEnemy* Enemy) const;

	void SetRole(ERogueliteRole NewRole);
	void SetRunActive(bool bActive);
	void SetLockedTarget(ARogueliteEnemy* NewTarget);
	void ReceiveEnemyHit(float Damage);
	DECLARE_MULTICAST_DELEGATE_TwoParams(FOnDamageReceived, float, float);
	FOnDamageReceived OnDamageReceived;
	void AddExperience(int32 Amount);
	void AddGold(int32 Amount);
	bool SpendGold(int32 Amount);
	void RestoreHealth(float Amount);
	void GrantChestReward(int32 Reward, int32 Tier);
	void ChooseUpgrade(int32 Choice);
	void TryInteract();
	void SetStatusMessage(const FString& Message);

	ERogueliteRole GetRole() const { return Role; }
	FString GetRoleLabel() const;
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	int32 GetGold() const { return Gold; }
	int32 GetExperience() const { return Experience; }
	int32 GetNextLevelExperience() const { return NextLevelExperience; }
	int32 GetLevel() const { return Level; }
	bool HasPendingUpgrade() const { return bUpgradePending; }
	bool IsDead() const { return bDead; }
	FString GetStatusMessage() const;
	FString GetNearbyPrompt() const;
	FString GetLockedTargetLabel() const;
	float GetDashCooldownRemaining() const;
	FString GetUpgradeLabel(int32 Choice) const;
	int32 GetUpgradeKind(int32 Choice) const;
	bool IsSwordSwinging() const { return bSwordSwinging; }
	float GetSwordCyclePhase() const { return bSwordSwinging ? SwordCycleElapsed / SwordCycleDuration : 0.0f; }
	FTransform GetSwordRelativeTransform() const;
	FTransform GetSwordRestTransform() const { return SwordRestTransform; }
	FVector GetSwordAttackDirection() const { return SwordAttackDirection; }
	int32 GetCompletedSwordCycles() const { return CompletedSwordCycles; }
	ARogueliteEnemy* GetCombatTarget() const;
	ARogueliteEnemy* GetLockedTarget() const { return LockedTarget; }
	float GetDashCooldownDuration() const { return DashCooldownSeconds; }
	float GetRecentDamageTime() const { return RecentDamageTime; }
	float GetSwordRange() const { return WeaponRange * AttackRangeMultiplier; }
	bool IsDashing() const;
	float GetDashDistance() const { return DashDistanceCm; }
	float GetDashDuration() const { return DashDurationSeconds; }
	float GetDashElapsed() const { return DashElapsed; }
	FVector GetDashStartLocation() const { return DashStartLocation; }
	FVector GetLastDashEndLocation() const { return LastDashEndLocation; }
	int32 GetCompletedDashCount() const { return CompletedDashCount; }

private:
	friend class URogueliteDashMovement;
	friend class ARogueliteFoeVerification;
	friend class ARogueliteChest;
	friend class ARogueliteRouteVerification;
	friend class ARogueliteDungeonVerification;
	friend class FRogueV8SurvivalTest;
#if !UE_BUILD_SHIPPING
	bool bDisableRouteForComparison = false;
#endif
	void ClearRouteActions();
	bool CommitOffer(const FRogueliteOffer& Offer, int32 Slot, int32 Tier);
	const FRogueliteRouteRow* FindRouteRow(ERogueRoute ID, int32 Rank) const;
	const FRogueliteRouteRow* ActiveRoute() const;
	void UnlockOffhand(int32 Index);
	FString SupplyLabel(int32 Id, int32 Tier) const;
	void ApplySupply(int32 Id, int32 Tier);
	void OnKnifeContact(ARogueliteEnemy* Enemy);
	void OnSwingFinished();
	void OnDirectShot(ARogueliteEnemy* Enemy, bool bHeadshot, float Distance);
	void TrackNearbyChest();
	void RecordRouteTrigger();
	float GetRouteDashCost() const;
	UPROPERTY() TObjectPtr<UDataTable> RouteTable;
	ERogueRoute Route = ERogueRoute::None;
	int32 Advance = 0, RouteTriggers = 0, PaidPurchases = 0, RewardRevision = 0;
	int32 ReloadCount = 0, GoldCollected = 0, GoldSpent = 0;
	float StaminaSpent = 0, ReadyUntil = -1, SpeedUntil = -1, RouteCooldownUntil = -1;
	float FollowUntil = -1, CurrentThrustBonus = 0, ContactTime = -1, RefundFlashUntil = -1, LastRefund = 0;
	bool bDiscountDash = false, bEnhancedReload = false;
	int32 StabContacts = 0;
	TWeakObjectPtr<ARogueliteEnemy> StabTarget;
	TSet<TWeakObjectPtr<ARogueliteEnemy>> DirectBladeTargets;
	TArray<float> NearShotTimes;
	TWeakObjectPtr<ARogueliteChest> NearbyChest, PendingChest;
	void PrepareDashMovement(float DeltaSeconds);
	void FinishDashMovement(float DeltaSeconds);
	void CancelDash(bool bResetCooldown = false);
	void InputForward(const FInputActionValue& Value);
	void InputRight(const FInputActionValue& Value);
	void InputYaw(const FInputActionValue& Value);
	void InputPitch(const FInputActionValue& Value);
	UPROPERTY()
	TObjectPtr<UInputMappingContext> MovementMappings;
	void MoveForward(float Value);
	void MoveBackward(float Value);
	void MoveRight(float Value);
	void MoveLeft(float Value);
	void Turn(float Value);
	void LookUp(float Value);
	void LookDown(float Value);
	void Dash();
	void InputJump();
	bool CanAcceptGameplayInput() const;
	void SearchAndAttack(float DeltaSeconds);
	ARogueliteEnemy* FindNearestVisibleEnemy(float MaxRange) const;
	bool HasLineOfSightTo(const AActor* Other) const;
	void BeginSwordSwing(const FVector& Direction);
	void UpdateSwordAnimation(float DeltaSeconds);
	void ResetSwordPose();
	void SwordSweep(float PreviousAngle, float CurrentAngle);
	void StrikeKnifeTarget();
	void RifleShot(const FVector& AimPoint);
	float GunDamageAtDistance(float Distance) const;
	void UpdateRoleVisuals();
	void CreateFighterVisuals();
	void UpdateFighterVisuals(float DeltaSeconds);
	void TintFighterVisuals();
	void RefreshLevelUp();
	void TickResources(float DeltaSeconds);
	void TickShield(float DeltaSeconds, double GameSeconds);
	void ApplyIncomingDamage(float Damage, double GameSeconds, bool bEnemyAttack);
	FVector GetBladeGripRest() const;
	void GetAimRay(FVector& Origin, FVector& Direction) const;
	ARogueliteInteractable* FindNearbyInteractable() const;

	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USpringArmComponent> CameraBoom;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UCameraComponent> FollowCamera;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> BodyMesh;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> WeaponMesh;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USceneComponent> SwordPivot;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USceneComponent> Muzzle;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> FighterParts;
	UPROPERTY()
	TObjectPtr<ARogueliteEnemy> LockedTarget;
	UPROPERTY()
	TObjectPtr<ARogueliteEnemy> AutoTarget;

	ERogueliteRole Role = ERogueliteRole::Swordfighter;
	float Health = 10;
	float MaxHealth = 10;
	float Shield = 10;
	float MaxShield = 10;
	float ShieldRegenElapsed = 0;
	double NextShieldPointAt = -1;
	double HitProtectionUntil = -1;
	float PassiveShieldRestored = 0;
	float RouteShieldRestored = 0;
	float LevelShieldRestored = 0;
	int32 GuardedHitCount = 0;
	float ShieldPerSecond = 1;
	float Stamina = 100;
	float MaxStamina = 100;
	static constexpr float DashCost = 50;
	float StaminaPerSecond = 20;
	int32 WeaponIndex = 0;
	TWeakObjectPtr<ARogueliteEnemy> KnifeChainTarget;
	int32 KnifeChainHits = 0;
	float LastKnifeContact = -1.f;
	bool bCycleAfterThrust = false;
	int32 WideBladeSwings = 0;
	uint8 UnlockedWeapons = 0;
	int32 StoredMagazines[6] = {};
	float WeaponRange = 210;
	float SwingHalfAngle = 65;
	float ActiveStart = .22f;
	float ActiveEnd = .62f;
	float MagazineReloadTime = 0;
	float ReloadRemaining = 0;
	float LastFireTime = -100;
	float LastHitDamage = 0;
	int32 MagazineAmmo = 0;
	int32 MagazineCapacity = 0;
	int32 HeadshotCount = 0;
	int32 DeflectedCount = 0;
	bool bTriggerHeld = false;
	float BaseDamage = 20.0f;
	float DamageBonus = 0.0f;
	float AttackInterval = 0.9f;
	float AttackRateMultiplier = 1.0f;
	float AttackRangeMultiplier = 1.0f;
	float AttackTimer = 0.0f;
	float TargetSearchTimer = 0.0f;
	static constexpr float DashCooldownSeconds = 0;
	static constexpr float DashDistanceCm = 300.0f;
	static constexpr float DashDurationSeconds = 0.20f;
	uint16 DashRootMotionId = 0;
	float DashElapsed = 0.0f;
	FVector DashDirection = FVector::ForwardVector;
	FVector DashStartLocation = FVector::ZeroVector;
	FVector LastDashEndLocation = FVector::ZeroVector;
	int32 CompletedDashCount = 0;
	float InvulnerableUntil = 0.0f;
	float MessageUntil = 0.0f;
	int32 Gold = 0;
	int32 Experience = 0;
	int32 Level = 1;
	int32 NextLevelExperience = 8;
	bool bRunActive = false;
	bool bUpgradePending = false;
	bool bDead = false;
	FString StatusMessage;
	FRandomStream UpgradeRandom;
	bool bChestTechnique = false;
	bool bChestMastery = false;
	int32 AttackSequence = 0;
	bool bSwordSwinging = false;
	float SwordCycleElapsed = 0.0f;
	float SwordCycleDuration = 0.72f;
	float SwordAimOffset = 0.0f;
	FVector SwordAttackDirection = FVector::ForwardVector;
	FTransform SwordRestTransform;
	TSet<TWeakObjectPtr<ARogueliteEnemy>> SwordHitTargets;
	int32 CompletedSwordCycles = 0;
	float LocomotionPhase = 0;
	float RecentDamageTime = -100.0f;
	float LandingTime = -100.0f;
	float DashStartTime = -100.0f;
	float DeathVisualElapsed = 0;
	bool bSwingSoundPlayed = false;
	bool bBladeWaveShown = false;
	bool bManualAiming = false;
	FDelegateHandle DeactivateHandle;
	FDelegateHandle BackgroundHandle;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteEnemy : public ACharacter
{
	GENERATED_BODY()

public:
	ARogueliteEnemy();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	void Configure(ERogueliteEnemyType NewType, float WorldPressure = 1.0f, int32 FloorNumber = INDEX_NONE);
	void ArmSpawnProtection(float Duration);
	void ConfigureTrainingDummy();
	bool IsTrainingDummy() const { return bTrainingDummy; }
	void ReceiveDamage(float Damage, AActor* DamageCauser);
	void ApplyRouteSlow(float Fraction, float Duration);
	float GetSlowFraction() const { return SlowFraction; }
	bool IsAlive() const { return !bDead; }
	bool IsGuard() const { return EnemyType == ERogueliteEnemyType::Guard || EnemyType == ERogueliteEnemyType::Stormcaller || EnemyType == ERogueliteEnemyType::IronRam; }
	bool IsAirborneFoe() const { return EnemyType == ERogueliteEnemyType::WindDiver || EnemyType == ERogueliteEnemyType::HoverArcher; }
	bool IsInAirRecovery() const { return IsAirborneFoe() && AirPhase == EAirPhase::Rest; }
	void ResetFlightAtFloor(const FVector& Floor);
	bool IsRanged() const { return EnemyType == ERogueliteEnemyType::HoverArcher || EnemyType == ERogueliteEnemyType::Shooter || EnemyType == ERogueliteEnemyType::TideCaster || EnemyType == ERogueliteEnemyType::Stormcaller; }
	FVector GetHeadAimPoint() const;
	float GetHeadHitRadius() const;
	bool TraceHeadZone(const FVector& Start, const FVector& End, FVector& HitPoint) const;
	float GetHealth() const { return Health; }
	float GetMaxHealth() const { return MaxHealth; }
	FString GetEnemyLabel() const;
	FString GetAttackWarning() const;
	bool IsTelegraphing() const { return bGuardSlamTelegraph || bMeleeTelegraph; }
	bool IsCleaveTelegraph() const { return bGuardCleave; }
	FVector GetAttackDirection() const { return AttackDirection; }
	ERogueliteEnemyType GetEnemyType() const { return EnemyType; }
	float GetAttackProgress() const;
	float GetRecoveryRemaining() const;
	bool IsRecovering() const;
	bool GetNextShortShot(double& OutReadyAt, float& OutWindup) const;
	FVector GetTelegraphLocation() const { return GroundTelegraphLocation; }

private:
	friend class ARogueliteRouteVerification;
	enum class EAirPhase : uint8 { Cruise, Warning, Descent, Rest };
	friend class FRogueV8RangedHandoffTest;
	friend class ARogueliteFoeVerification;
	EAirPhase AirPhase = EAirPhase::Cruise;
	bool bFlightMesh = false;
	float FlightFloor = 0, AirPhaseEnd = 0, AirNextTurn = 0;
	FVector AirEndpoint = FVector::ZeroVector, AirWaypoint = FVector::ZeroVector, AirOrigin = FVector::ZeroVector;
	TArray<FVector, TInlineAllocator<2>> AirBypass;
	float NextAirBypassPlan = 0;
	void PlanFlightBypass(const FHitResult& Wall, const ARoguelitePlayerCharacter& Player);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FlightMarker;
	void TickFlight(float DeltaSeconds, ARoguelitePlayerCharacter& Player);
	void UpdateFlightPose(float Now);
	FVector GetFlightLootOrigin() const;
	void SetFlightModel(bool bFlying);
	void BeginVolley();
	void ReleaseVolley();
	void BeginRamCharge();
	void ReleaseRamCharge();
	void BeginMeleeAttack();
	void BeginMeleeStrike();
	void StartLunge(float Speed, float Duration);
	void FinishRunnerLunge();
	void BeginGuardSlam();
	void BeginGuardStrike();
	void PerformGuardSlam();
	void PerformMeleeAttack();
	bool CanHitPlayer(float Range) const;
	bool IsPlayerInAttackArc(float HalfAngle) const;
	bool FindGround(const FVector& Position, FVector& OutGround) const;
	bool HasLungeFloor(float Distance) const;
	ARogueliteDungeon* GetCombatDungeon() const;
	bool ReserveAttack(float ReleaseDelay, float ActiveDuration);
	void RecordRelease();
	void RecordGate(FName Gate, float DeltaSeconds);
	void CancelCommittedAttack();
	void TickGroundCombat(float DeltaSeconds, ARoguelitePlayerCharacter& Player);
	void UpdatePursuit(ARoguelitePlayerCharacter& Player, bool bFlank, float DeltaSeconds, bool bWaitingForBudget = false);
	void TrackWarning(const ARoguelitePlayerCharacter& Player, float DeltaSeconds);
	bool CombatTargetActive() const;
	void StartAttackPresentation(float Duration, float Radius, float HalfAngle);
	void ClearTelegraph();
	void UpdateVisuals(float DeltaSeconds);
	void Die();

	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USceneComponent> EnemyVisualRoot;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> BodyMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> HeadMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LauncherMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ShieldMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftHornMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RightHornMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftFistMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RightFistMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LeftLegMesh;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> RightLegMesh;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> VisualParts;
	TArray<FLinearColor> PartTints;
	TWeakObjectPtr<AActor> ActiveTelegraph;
	ERogueliteEnemyType EnemyType = ERogueliteEnemyType::Grunt;
	bool bTrainingDummy = false;
	float Health = 35.0f;
	float MaxHealth = 35.0f;
	float TouchDamage = 8.0f;
	float MoveSpeed = 360.0f;
	float SlowFraction = 0, SlowUntil = -1;
	float NextAttackTime = 0.0f;
	bool bDead = false;
	bool bGuardSlamTelegraph = false;
	bool bMeleeTelegraph = false;
	bool bGuardCleave = false;
	bool bRunnerLunging = false;
	bool bAttackHitPlayer = false;
	int32 GuardAttackSequence = 0;
	FVector AttackDirection = FVector::ForwardVector;
	FVector ShotDirection = FVector::ForwardVector;
	float NextPathTime = 0.0f;
	float NextSightRetry = 0.f, SpawnProtectionUntil = 0.f, AlertUntil = -1.f;
	float UnmovedSeconds = 0.f, InitialWarningYaw = 0.f;
	FVector ProgressLocation = FVector::ZeroVector, LastPathTarget = FVector::ZeroVector;
	bool bWithinStartRange = false, bAttackReserved = false, bReleaseRecorded = false, bPathFailed = false;
	FVector SlamOrigin = FVector::ZeroVector;
	FVector GroundTelegraphLocation = FVector::ZeroVector;
	FVector VisualBaseScale = FVector::OneVector;
	FVector VisualBaseLocation = FVector::ZeroVector;
	FVector HitReactionDirection = FVector::BackwardVector;
	float AttackStarted = 0.0f;
	float WindupDuration = 0.5f;
	float CommittedChargeTravel = 0;
	float StrikeStarted = -100.0f;
	float RecoveryUntil = 0.0f;
	float HitReactionUntil = 0.0f;
	float DeathAge = 0.0f;
	double DeathRealTime = 0.0;
	FTimerHandle MeleeTimer;
	FTimerHandle GuardSlamTimer;
	FTimerHandle RunnerLungeTimer;
};

UCLASS()
class TP_THIRDPERSON_API ARoguelitePickup : public AActor
{
	GENERATED_BODY()

public:
	ARoguelitePickup();
	virtual void Tick(float DeltaSeconds) override;
	void Initialize(bool bGoldPickup, int32 NewValue);

private:
	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> Visual;
	bool bGoldPickup = false;
	int32 Value = 1;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteInteractable : public AActor
{
	GENERATED_BODY()

public:
	ARogueliteInteractable();
	virtual bool CanInteract() const { return true; }
	virtual bool ShouldShowPrompt() const { return CanInteract(); }
	virtual FString GetPrompt() const { return TEXT("E  Interact"); }
	virtual void Interact(ARoguelitePlayerCharacter* Player);
	void SetTint(const FLinearColor& Color);

protected:
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> Visual;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteChest : public ARogueliteInteractable
{
	GENERATED_BODY()

public:
	ARogueliteChest();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual bool CanInteract() const override { return !bOpened; }
	virtual FString GetPrompt() const override;
	virtual void Interact(ARoguelitePlayerCharacter* Player) override;
	void Configure(int32 NewTier, int32 Seed = 0, int32 Floor = 1, int32 Room = 0, bool bBossRoom = false);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void Preview(ARoguelitePlayerCharacter* Player);
	void ResetPreview() { if (!bOpened) Selected = 0; }
	FString Describe(const ARoguelitePlayerCharacter* Player) const;
	int32 GetPrice() const { return Selected < Quote.Count ? Quote.Prices[Selected] : 0; }
	int32 GetTier() const { return Tier; }
	bool IsRewardGranted() const { return bRewardGranted; }
	FSimpleMulticastDelegate OnLootCollected;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lid;
	TWeakObjectPtr<ARoguelitePlayerCharacter> Opener;
	void RefreshQuote(const ARoguelitePlayerCharacter* Player) const;
	void AbortOpening();
	mutable FRogueliteOffer Quote;
	mutable int32 Selected = 0;
	int32 LootSeed = 0, Floor = 1, Room = 0;
	bool bBoss = false;
	float Elapsed = 0.0f;
	int32 Tier = 0;
	bool bOpened = false;
	bool bRewardGranted = false;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteAltar : public ARogueliteInteractable
{
	GENERATED_BODY()

public:
	ARogueliteAltar();
	virtual bool CanInteract() const override;
	virtual bool ShouldShowPrompt() const override { return !bActivated; }
	virtual FString GetPrompt() const override;
	virtual void Interact(ARoguelitePlayerCharacter* Player) override;

private:
	bool bActivated = false;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ARogueliteGameMode();
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	void StartRun(ERogueliteRole ChosenRole);
	void EnterCamp(ERogueliteRole Role);
	void LeaveCamp();
	bool IsInCamp() const { return bInCamp; }
	bool UsesJourneyFlow() const { return bJourneyFlow; }
	void NotifyEnemyDefeated(ARogueliteEnemy* Enemy);
	void EndRun(bool bVictory);
	bool SpawnBossAt(const FVector& Location);
	int32 GetKillCount() const { return KillCount; }
	int32 GetGoldDropped() const { return GoldDropped; }
	void RecordGoldDrop(int32 Coins) { GoldDropped += Coins; }
	int32 GetRunSeed() const { return RunSeed; }
	float GetRunTime() const;
	float GetSurgeTime() const { return SurgeTime; }
	bool IsRunStarted() const { return bRunStarted; }
	bool IsRunOver() const { return bRunOver; }
	bool DidWin() const { return bVictory; }
	bool IsBossActive() const { return bBossActive; }
	ARogueliteEnemy* GetBoss() const { return Boss; }
	int32 GetKillGoal() const { return KillGoal; }
	FString GetRunClock() const;
	bool ValidateNavigation() const;
	bool IsCombatTrial() const { return bCombatTrial; }
	bool IsDungeonMode() const { return bDungeonMode; }
	ARogueliteDungeon* GetDungeon() const { return Dungeon; }
	bool IsEnemyActiveForPlayer(const ARogueliteEnemy* Enemy) const;
	bool CanPlayerAttack() const;

private:
	friend class FRogueV8RangedHandoffTest;
	void BuildArena();
	void BuildCombatTrialArena();
	void BuildRoom(const FVector& Center, int32 RoomIndex, FRandomStream& Stream, bool bBossRoom, float Width);
	AStaticMeshActor* SpawnBox(const FVector& Location, const FVector& Scale, const FRotator& Rotation,
		const FLinearColor& Tint, bool bUseTint = true);
	void SpawnEnemyWave();
	ARogueliteEnemy* SpawnEnemy(ERogueliteEnemyType Type, const FVector& Location, float Pressure);
	void CountAliveEnemies(int32& OutAlive) const;
	bool PickSpawnLocation(FVector& Location);

	UPROPERTY()
	TObjectPtr<UStaticMesh> CubeMesh;
	UPROPERTY()
	TObjectPtr<ARogueliteEnemy> Boss;
	UPROPERTY()
	TObjectPtr<ARogueliteDungeon> Dungeon;
	TArray<FVector> RoomCenters;
	TArray<TObjectPtr<AActor>> GeneratedActors;
	FTimerHandle WaveTimer;
	FRandomStream RandomStream;
	int32 RunSeed = 0;
	int32 KillCount = 0;
	int32 GoldDropped = 0;
	int32 KillGoal = 25;
	float RunStartTime = 0.0f;
	float SurgeTime = 600.0f;
	bool bRunStarted = false;
	bool bRunOver = false;
	bool bVictory = false;
	bool bBossActive = false;
	bool bCombatTrial = false;
	bool bDungeonMode = true;
	bool bInCamp = false;
	bool bJourneyFlow = false;
	UPROPERTY() TObjectPtr<ARogueliteCamp> Camp;
};

UCLASS()
class TP_THIRDPERSON_API ARoguelitePlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupInputComponent() override;
	bool IsGameplayInputAllowed() const;
	bool IsRoomMapVisible() const { return bRoomMapVisible && MenuScreen == ERogueliteMenuScreen::None; }
	float GetMouseSensitivity() const { return MouseSensitivity; }
	bool IsInvertLookY() const { return bInvertLookY; }
	ERogueliteMenuScreen GetMenuScreen() const { return MenuScreen; }
	ERogueliteRole GetSelectedMenuRole() const { return SelectedMenuRole; }
	void SelectMenuRole(ERogueliteRole NewRole);
	void StartGame(ERogueliteRole ChosenRole);
	void StartCombatTrial();
	void BeginAdventure();
	void DepartCamp();
	void ReturnToCamp();
	void ShowRegionComplete();
	void ContinueAdventure();
	void ShowRunResult();
	void ShowMainMenu();
	void ShowPauseMenu();
	void ShowSettings();
	void BackFromSettings();
	void ResumeGame();
	void RestartGame();
	void QuitGame();
	void SetMouseSensitivity(float Value);
	void SetInvertLookY(bool Value);
	void SetFullscreen(bool Value);
	bool IsFullscreen() const;

private:
	void InitializeMenuFlow();
	void SetMenuScreen(ERogueliteMenuScreen Screen);
	void RefreshMenuWidget();
	void RemoveMenuWidget();
	void LoadControlSettings();
	void SaveControlSettings();
	TSharedPtr<SWidget> MenuWidget;
	ERogueliteMenuScreen MenuScreen = ERogueliteMenuScreen::None;
	ERogueliteMenuScreen SettingsReturnMenu = ERogueliteMenuScreen::Main;
	ERogueliteRole SelectedMenuRole = ERogueliteRole::Swordfighter;
	float MouseSensitivity = 1.0f;
	bool bInvertLookY = false;
	void OnChooseSword();
	void OnChooseGun();
	void OnUpgradeOne();
	void OnUpgradeTwo();
	void OnUpgradeThree();
	void OnInteract();
	void OnPreviewChest();
	void OnToggleLock();
	void OnManualAttack();
	void OnEndAttack();
	void OnBeginAim();
	void OnEndAim();
	void OnRoomMap();
	bool bRoomMapVisible = false;
	void OnPause();
	void OnRestart();
	void ChooseUpgrade(int32 Choice);
	ARoguelitePlayerCharacter* GetRoguelitePawn() const;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	void TextHUD(const FString& Text, FVector2D Position, float Size, const FLinearColor& Color, bool Center = false, bool Bold = false) const;
	void RectHUD(FVector2D Position, FVector2D Size, const FLinearColor& Color) const;
	void StrokeHUD(FVector2D Start, FVector2D End, const FLinearColor& Color, float Thickness = 1.0f) const;
	void PanelHUD(FVector2D Position, FVector2D Size, const FLinearColor& Accent) const;
	void BarHUD(FVector2D Position, FVector2D Size, float Fraction, const FLinearColor& Color) const;
	void RingHUD(FVector2D Center, float Radius, float Fraction, const FLinearColor& Color, float Thickness) const;
	void DiamondHUD(FVector2D Center, float Radius, const FLinearColor& Color, float Thickness) const;
	bool ProjectHUD(const FVector& WorldPosition, FVector2D& ScreenPosition) const;
	void DrawEnemyIndicators(const ARoguelitePlayerCharacter* PawnCharacter) const;
	void DrawObjectiveGuidance(const ARoguelitePlayerCharacter* PawnCharacter, const ARogueliteGameMode* Mode);
	void DrawRoomProgress(const ARogueliteGameMode* Mode);
	void DrawRoomMap(const ARogueliteGameMode* Mode) const;
	void DrawResultPanel(const ARoguelitePlayerCharacter* PawnCharacter, const ARogueliteGameMode* Mode) const;
	float UIScale = 1.0f;
	FVector2D LayoutSize = FVector2D(1280, 720);
	TWeakObjectPtr<ARogueliteAltar> ObjectiveAltar;
	TSet<int32> AnnouncedClearedRooms;
	float RoomClearMessageUntil = -1.0f;
};

