#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "RogueliteRoute.h"
#include "RogueliteCombatState.h"
#include "RogueliteFrontEnd.h"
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
	Result,
	Page,
	Choice,
	Credits,
	Cinematic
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
	HoverArcher,
	RootWhip,
	BellKeeper,
	SeedLobber,
	GateRoller,
	MistMage,
	WaterAmbusher,
	Riveter,
	CoreMender,
	ChainWarden,
	BannerBulwark,
	WindAlpha,
	TwinRoller,
	DeepLantern,
	MoltenRam,
	MasterMender,
	ZeroCore,
	Device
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
	void EndTrigger() { bTriggerHeld = false; Combat.FiringSince = -1; }
	void ConfigureStartingLoadout(int32 Family, int32 Variant, int32 Skill, bool bUnlockedBurst, int32 Outfit = 0);
	void SelectWeaponSlot(int32 Slot);
	void UseSkill();
	void UseBurst();
	void NotifyBossPhase(ARogueliteEnemy* Enemy, int32 Phase);
	void NotifyThreatReleased(ARogueliteEnemy* Enemy, bool bRay);
	void CancelThreat(ARogueliteEnemy* Enemy);
	void BeginCombatRoom(bool bNormalRoom = true);
	void CollectRoomRewards(bool bBoss);
	void CollectRoomLoot();
	void CollectDroppedGold(int32 Amount);
	void LoseEventHealth(float Amount);
	void LoseEventHealth(float Amount, const FString& Cause);
	void SerializeExpedition(FArchive& Ar);
	void BeginVariantTrial(int32 Family, int32 Variant);
	void EndVariantTrial();
	bool IsTryingWeapon() const { return !TrialBackup.IsEmpty(); }
	bool CanOfferVariant(int32 Family, int32 Variant) const;
	bool CanOfferCircuit(int32 Id) const;
	bool GrantVariant(int32 Family, int32 Variant, int32 Price = 0);
	bool GrantCircuit(int32 Id, int32 Rank = 1, int32 ReplaceSlot = -1, int32 Price = 0);
	bool GrantRelic(int32 Id);
	bool CanCombineCircuits(int32 Recipe, int32 Floor) const;
	bool CombineCircuits(int32 Recipe, int32 Floor);
	bool SwapCircuitSlots(int32 A, int32 B);
	bool BuyHealing(float Amount, int32 Price = 0);
	bool CanEquipSkill(int32 Id) const;
	bool EquipSkill(int32 Id);
	int32 GetSkillIndex() const { return Combat.Skill; }
	int32 GetBurstCharge() const { return Combat.Burst; }
	int32 GetBurstCost() const { return FRogueEquipment{Combat.Board, Combat.Relic}.BurstCost(); }
	int32 GetWeaponVariant(int32 Family) const { return IsWeaponUnlocked(Family) ? Combat.Variants[Family] : -1; }
	int32 GetCircuitId(int32 Slot) const { return Slot >= 0 && Slot < 3 ? Combat.Board.Slots[Slot] : -1; }
	int32 GetCircuitRank(int32 Id) const { return Combat.Board.Rank(Id); }
	int32 GetRelicId() const { return Combat.Relic; }
	int32 GetCombinationId() const { return Combat.Board.Combination(); }
	bool IsBurstUnlocked() const { return Combat.bBurstUnlocked; }
	void UnlockBurst() { Combat.bBurstUnlocked = true; }
	bool IsMuzzleBlocked() const;
	float GetSkillCooldownRemaining() const;
	float GetSkillCooldownDuration() const;
	float GetBurstRemaining() const;
	float GetPickupRange() const;
	FString GetBuildReadout() const;
	FString GetRouteRules() const;
	FString GetInfusionOrder() const;
	FString GetExperienceReadout() const;
	FString GetVitalReadout() const;
	FString GetCombatLedger() const;
	FString GetDamageBreakdown() const;
	FString GetWeaponPerformance() const;
	FString GetRelicComparison(int32 Id) const;
	FString GetCircuitComparison(int32 Id, int32 Rank, int32 ReplaceSlot = -1) const;
	FString GetWeaponComparison(int32 Family, int32 Variant) const;
	bool HasCombinedCircuits() const { return Combat.Board.bCombined; }
	FString GetCombatFeedback() const;
	FString GetTrainingReadout() const;
	static FString WeaponLabel(int32 Family, int32 Variant);
	static FString WeaponDescription(int32 Family, int32 Variant);
	static FString CircuitLabel(int32 Id, int32 Rank = 1);
	static FString CircuitDescription(int32 Id, int32 Rank = 1);
	static FString RelicLabel(int32 Id);
	static FString RelicDescription(int32 Id);
	static FString SkillLabel(ERogueliteRole InRole, int32 Id);
	static FString SkillDescription(ERogueliteRole InRole, int32 Id);
	void ReloadWeapon(bool bManual = true);
	void PreviewChest();
	void ResetFloorRewards();
	FString GetRouteReadout() const;
	FString GetRouteFeedback() const;
	ERogueRoute GetRoute() const { return Route; }
	int32 GetAdvance() const { return Advance; }
	int32 GetRouteTriggers() const { return RouteTriggers; }
	// Old snapshots know their opportunities but not their uses. Never
	// reinterpret an unknown prior total as zero actual uses.
	int32 GetRouteUses() const { return bPartialRouteUses && RouteUses == 0 ? INDEX_NONE : RouteUses; }
	FString GetRouteUsageReadout() const;
	int32 GetPaidPurchases() const { return PaidPurchases; }
	int32 GetReloadCount() const { return ReloadCount; }
	float GetStaminaSpent() const { return StaminaSpent; }
	int32 GetGoldCollected() const { return GoldCollected; }
	int32 GetGoldSpent() const { return GoldSpent; }
	float GetGroundSpeedBonus() const;
	FRogueliteOffer QuoteChest(int32 Tier, int32 Seed, int32 Floor, int32 Room, bool bBoss, bool bElite = false) const;
	void ApplyChestReward(int32 Tier);
	void EquipWeapon(int32 NewIndex);
	void CycleWeapon();
	bool IsWeaponUnlocked(int32 Index) const { return Index >= 0 && Index < 6 && (UnlockedWeapons & (1 << Index)) != 0; }
	bool TryDeflectProjectile(const FVector& Start, const FVector& End, float Radius, bool bPractice = false);
	float GetShield() const { return Shield; }
	float GetPassiveShieldRestored() const { return PassiveShieldRestored; }
	float GetRouteShieldRestored() const { return RouteShieldRestored; }
	float GetLevelShieldRestored() const { return LevelShieldRestored; }
	int32 GetGuardedHitCount() const { return GuardedHitCount; }
	float GetMaxShield() const { return MaxShield; }
	float GetStamina() const { return Stamina; }
	float GetMaxStamina() const { return MaxStamina; }
	int32 GetWeaponIndex() const { return WeaponIndex; }
	FRotator ViewRotationTo(FVector Point) const;
	const TCHAR* GetWeaponName() const;
	FString GetWeaponReadout() const;
	float GetWeaponDamage() const;
	float GetWeaponStagger() const;
	float GetAttackIntervalSeconds() const;
	int32 GetMagazineAmmo() const { return MagazineAmmo; }
	int32 GetMagazineCapacity() const { return MagazineCapacity; }
	bool IsReloading() const { return ReloadRemaining > 0; }
	float GetPrecisionReadySeconds() const;
	bool IsEnhancedReload() const { return IsReloading() && Combat.bManualReload && bEnhancedReload; }
	int32 GetHeadshotCount() const { return HeadshotCount; }
	int32 GetDeflectedCount() const { return DeflectedCount; }
	float GetLastHitDamage() const { return LastHitDamage; }
	void BeginManualAim();
	void EndManualAim();
	void ResetCombatInput();
	bool IsManualAiming() const { return bManualAiming; }
	int32 GetAcceptedAttackCount() const { return AttackSequence; }
	float GetAttackCooldownRemaining() const;
	int32 GetKnifeChainHits() const { return KnifeChainHits; }
	FVector GetManualAimPoint() const;
	FVector GetCurrentAimDirection() const;
	bool IsValidCombatEnemy(const ARogueliteEnemy* Enemy) const;

	void SetRole(ERogueliteRole NewRole);
	void SetRunActive(bool bActive);
	void SetLockedTarget(ARogueliteEnemy* NewTarget);
	void ReceiveEnemyHit(float Damage, AActor* Source = nullptr, bool bParryable = false, bool bRay = false);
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
	bool IsDamageNotice() const { return bDamageNotice; }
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
	float GetShieldBreakTime() const { return ShieldBreakTime; }
	double GetHitProtectionUntil() const { return HitProtectionUntil; }
	bool IsInDashProtection() const { return CombatTime() < InvulnerableUntil && CombatTime() < DashStartTime + .18f; }
	float GetRouteStaminaCue() const;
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
	friend class ARoguelitePlayerController;
	friend class ARoguelitePressureVerification;
	friend class FRogueArmoryTest;
	friend class FRogueMeleeMotionTest;
	friend class FRogueFighterPerformanceTest;
	friend class ARogueliteWeaponVerification;
	friend class FRogueRouteUsageTest;
	friend class FRogueInfusionTest;
	friend class FRogueAdventureRewardsTest;
	friend class FRogueActiveAbilityTest;
	friend class ARogueliteFoeVerification;
	friend class ARogueliteChest;
	friend class ARogueliteRouteVerification;
	friend class ARogueliteDungeonVerification;
	friend class FRogueV8SurvivalTest;
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
	friend class FRogueTrialContactTest;
	TFunction<void(int32)> OnTrialContactForTest;
#endif
	void CreditCombatTrial(int32 Id);
	bool CanStartReload() const;
	float PrecisionWindowSeconds() const;
	void BeginReload(bool bManual);
#if !UE_BUILD_SHIPPING
	void LogCombatTotals(bool bFinal) const;
	bool bDisableRouteForComparison = false;
#endif
	void ClearRouteActions();
	bool CommitOffer(const FRogueliteOffer& Offer, int32 Slot, int32 Tier, int32 Replacement = -1);
	const FRogueliteRouteRow* FindRouteRow(ERogueRoute ID, int32 Rank) const;
	const FRogueliteRouteRow* ActiveRoute() const;
	void UnlockOffhand(int32 Index);
	FRogueCombatState Combat;
	TArray<uint8> TrialBackup;
	void SerializeCombat(FArchive& Ar);
	bool IsForm(int32 Family, int32 Variant) const { return WeaponIndex == Family && Combat.Variants[Family] == Variant; }
	bool IsBurstActive() const;
	float CombatTime() const;
	float CircuitValue(int32 Id, float First, float Second) const;
	float DirectDamage(ARogueliteEnemy* Target) const;
	FString EquipmentChanges(const FRogueEquipment& Next) const;
	float ShieldDelay() const;
	void UpdateShieldDelay(float PreviousDelay);
	void CancelReload();
	void FinishSwing();
	void SetCombatFeedback(const FString& Text, float Duration = 1.2f);
	void RefreshEquipment();
	void ResetCircuitEffects(int32 Removed);
	void ApplyLoadoutParameters();
	void TickAbilities(float DeltaSeconds);
	void TickControlRound(float DeltaSeconds);
	void ActivateSkill();
	void ActivateBurst();
	void TickElements();
	void ChargeBurst(int32 Amount, bool bWeapon = false);
	void RecordDodge(AActor* Source, bool bRay);
	void RecordDeflection(const FVector& At, bool bProjectile = true);
	bool Parry(const FVector& From, bool bProjectile = true, bool bPractice = false);
	void TriggerClasp();
	void TriggerRotor();
	static FVector MeleeBearing(const ARogueliteEnemy& Enemy, const FVector& Offset, const FVector& Facing);
	void SkillStrike(const FVector& Center, bool bMelee);
	void BladeWave(float Damage, ERogueSecondary Source = ERogueSecondary::Burst);
	void BeginWeaponStrike(const FVector& Origin);
	void DirectHit(ARogueliteEnemy* Enemy, float Scale = 1, bool bHeadshot = false);
	void SecondaryHit(ARogueliteEnemy* Enemy, float Damage, int32 Element = -1, float Stagger = 0, ERogueSecondary Source = ERogueSecondary::Other);
	void AfterDirectHit(ARogueliteEnemy* Enemy, bool bWeapon);
	void ResolveElements(ARogueliteEnemy* Enemy);
	TArray<ARogueliteEnemy*> NearbyTargets(const FVector& From, const ARogueliteEnemy* Ignore, float Range) const;
	int32 MissingWeapon(int32 Preferred) const;
	float RecordTraining(ARogueliteEnemy* Enemy, float Damage, float Stagger, bool bDirect = true);
	// A practice magazine may demonstrate Echo, but its hits cannot prime a real shot.
	int32 PracticePistolHeads = 0;
	bool bPracticePistolEcho = false;
	void OnKnifeContact(ARogueliteEnemy* Enemy);
	void OnSwingFinished();
	void OnDirectShot(ARogueliteEnemy* Enemy, bool bHeadshot, float Distance);
	void TrackNearbyChest();
	void RecordRouteTrigger();
	void RecordRouteUse();
	float GetRouteDashCost() const;
	UPROPERTY() TObjectPtr<UDataTable> RouteTable;
	ERogueRoute Route = ERogueRoute::None;
	int32 Advance = 0, RouteTriggers = 0, PaidPurchases = 0, RewardRevision = 0;
	int32 RouteUses = 0;
	bool bSpeedCounted = false, bPartialRouteUses = false;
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
	void UpdateFighterVisuals(float DeltaSeconds, float PreviewSeconds = -1.f);
	friend class ARogueliteOutpost;
	void FootContact(bool bRight, bool bLanding, float Speed, AActor* FloorActor);
	friend class ARogueliteFinale;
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
	float AttackInterval = 0.9f;
	float AttackRateMultiplier = 1.0f;
	float AttackRangeMultiplier = 1.0f;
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
	int32 NextLevelExperience = 12;
	bool bRunActive = false;
	bool bUpgradePending = false;
	bool bDead = false;
	FString StatusMessage;
	bool bDamageNotice = false;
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
	float ShieldBreakTime = -100.0f;
	float InteractionBlend = 0.f;
	float InteractionBearing = 0.f;
	float LandingTime = -100.0f;
	float DashStartTime = -100.0f;
	float DeathVisualElapsed = 0;
	bool bSwingSoundPlayed = false;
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
	void PreviewSpecies(ERogueliteEnemyType Type);
	static FString SpeciesName(ERogueliteEnemyType Type);
	static FString SpeciesCounter(ERogueliteEnemyType Type);
	bool IsTrainingDummy() const { return bTrainingDummy; }
	bool IsSpeciesPreview() const { return bPreviewSpecies; }
	FString GetPracticePrompt() const;
	bool HasPracticeSuccess() const;
	void AdjustPracticeHit(const AActor* Source, float& Damage, float& Stagger) const;
	void ReceiveDamage(float Damage, AActor* DamageCauser);
	void ApplyRouteSlow(float Fraction, float Duration);
	void SetDrenched(float Fraction, float Duration);
	float ElementScale(int32 Element) const;
	void AddStagger(float Amount);
	void PushBy(const FVector& Delta);
	bool IsStaggered() const;
	bool IsStaggerProtected() const;
	float GetStaggerRatio() const;
	float GetBarrier() const;
	bool CanTakeCombatHit() const;
	bool IsPlayerThreatened(const FVector& Position) const;
	bool IsVisibleHazardAt(const FVector& Position) const;
	bool GetThreatIndicator(const FVector& Position, FVector& OutPoint, bool& bAtFeet) const;
	bool IsElite() const { return EnemyType >= ERogueliteEnemyType::BannerBulwark && EnemyType <= ERogueliteEnemyType::MasterMender; }
	bool IsHeavy() const;
	bool IsDevice() const { return EnemyType == ERogueliteEnemyType::Device; }
	bool CanSummonEscorts() const;
	void RegisterEscortWarning(class ARoguelitePresentation* Warning);
	int32 GetBossPhase() const { return BossPhase; }
	int32 GetLockedWedges() const { return LockedWedges; }
	float GetWedgeProgress() const { return WedgeHold; }
	float GetWedgeSafetyRemaining() const;
	bool RequiresWedgeRelease() const { return bWedgeLit && bRequireRelease && !bDead; }
	bool IsArmorExposed() const;
	bool HasActiveHazard() const;
	bool IsOffensiveAction() const;
	bool HasVisibleWarning() const
	{
		return IsTelegraphing() || (bPreviewSpecies && Practice.ContactAt >= 0.f) ||
			(bAttackReserved && !bReleaseRecorded && ActiveTelegraph.IsValid());
	}
	FVector GetWarningLocation() const;
	bool IsWithinWedge() const;
	bool GetWedgeTarget(FVector& OutLocation) const;
	bool IsDamageLocked() const;
	FString GetDamageLabel() const;
	float GetSlowFraction() const { return SlowFraction; }
	bool IsAlive() const { return !bDead; }
	bool IsGuard() const { return EnemyType == ERogueliteEnemyType::Guard || EnemyType == ERogueliteEnemyType::Stormcaller || EnemyType == ERogueliteEnemyType::IronRam || EnemyType == ERogueliteEnemyType::ZeroCore; }
	bool IsAirborneFoe() const { return EnemyType == ERogueliteEnemyType::WindDiver || EnemyType == ERogueliteEnemyType::HoverArcher || EnemyType == ERogueliteEnemyType::WindAlpha; }
	bool IsInAirRecovery() const { return IsAirborneFoe() && AirPhase == EAirPhase::Rest; }
	void ResetFlightAtFloor(const FVector& Floor);
	bool IsRanged() const;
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
	friend class FRogueEncounterTest;
	friend class FRoguePracticeTest;
	friend class ARogueliteJourneyVerification;
	friend class ARoguelitePressureVerification;
	enum class EPattern : uint8 { None, Roots, Seed, Spikes, Emerge, Ward, Repair, Fog, Banner, Arc, Vent, Beam, Leg, Step, Roll };
	enum class EDevice : uint8 { None, Spikes, Lamp, Flag, PracticeWedge };
	enum class ECoreMove : uint8 { Slam, Sweep, Fan, Beam, Leg };
	ECoreMove NextCoreMove() const;
	void RecordProjectileLaunch() const;
	void RecordOffensiveWarning() const;
	bool InWarningArea(const FVector& Position) const;
	static constexpr float LightContactRadius = 145.f;
	static constexpr float RunnerContactDelay = .05f;
	bool IsFrontalShieldHit(const AActor* Source) const;
	float StaggerLimit() const;
	void Stagger();
	void TickDebuffs(float Now, float DeltaSeconds);
	void RefreshSlow(float Now);
	bool IsCommittedHeavy() const;
	void HitHero(ARoguelitePlayerCharacter& Hero, float Amount, const FVector& Origin, bool bParryable = false,
		bool bRay = false, const FString& Name = FString());
	bool HasLine(const FVector& Start, const FVector& End, const AActor* Target = nullptr) const;
	bool GetEscortTarget(FVector& OutTarget) const;
	FVector TargetPosition(const ARoguelitePlayerCharacter& Player) const;
	void TryHitEscort(const FVector& Origin, float Radius, float HalfAngle);
	bool ReadyForRelease() const;
	bool DelayRelease(void (ARogueliteEnemy::*Callback)());
	// Rehearsals use the same windups, forms and contact shapes. Only the
	// projection and its owner can react to a simulated hit in the camp.
	struct FPracticeState
	{
		FVector Home = FVector::ZeroVector, Point = FVector::ZeroVector, ReturnFrom = FVector::ZeroVector;
		FRotator Facing = FRotator::ZeroRotator;
		float ReturnAt = -1.f, TravelSpeed = 0, SuccessUntil = -1.f;
		float BoltStart = 0, BoltSpeed = 0, BoltReach = 0, LastTravel = 0;
		int32 BoltPigment = INDEX_NONE;
		FVector Muzzle = FVector::ZeroVector, SupportAxis = FVector::ForwardVector;
		TArray<TWeakObjectPtr<UStaticMeshComponent>> Bolts;
		TArray<FVector> Directions;
		TWeakObjectPtr<UStaticMeshComponent> Stop, Allies[2];
		float LinkUntil = -1.f, NextPair = -1.f, ContactAt = -1.f;
		int32 LinkIndex = 0;
		FString Result;
		bool bInPath = false, bTouched = false, bAwaitWedge = false, bDimmed = false;
	};
	FPracticeState Practice;
	void TickPreview(float Now);
	void BeginPreview(float Now);
	void ReleasePreview(float Now);
	void TickPracticeFlight(float Now);
	void FinishPracticeCharge(float Now);
	void FinishPracticeStrike(float Now);
	void StartPracticeVolley(float Now);
	void TickPracticeVolley(float Now);
	void ClearPracticeVolley();
	void PracticeCounter(const TCHAR* Message);
	void PracticeHit(const AActor* Source);
	void PracticeInterrupted();
	void PracticeDeviceHit(ARogueliteEnemy& Device);
	void ShowPracticeWedge();
	void UpdatePracticeSupport(float Now);
	void ShowPracticeStop();
	void UpdatePracticeContact(const FVector& From, const FVector& To, float Radius);
	void ResolvePracticeContact();
	void MakeSpeciesModel();
	bool HasCounterOpening() const;
	void AnimateSpecies(float Now, float DeltaSeconds, float Windup, float Strike, float Hit, bool bCounter);
	void AnimateCoreShutdown(float Fraction);
	UStaticMeshComponent* AddModelBlock(USceneComponent* Parent, const FVector& Offset, const FVector& Dimensions,
		const FLinearColor& Color, FRotator Angles = FRotator::ZeroRotator, bool bGlow = false);
	void ResetModel();
	void UpdateBarriers();
	bool ChooseSupportTarget();
	bool IsValidSupport(const ARogueliteEnemy* Ally) const;
	void StopSupport();
	void TickSpecials(ARoguelitePlayerCharacter& Hero, float Dt);
	bool BeginPattern(EPattern NewPattern, float WarningTime, const FVector& Point, float ActiveTime = 0.f);
	void ReleasePattern();
	void BuildPatternWarning();
	void ClearPattern();
	bool PatternContains(const FVector& Position) const;
	FVector PatternImpactOrigin(const FVector& Position) const;
	void TriggerPattern(ARoguelitePlayerCharacter& Hero);
	void UpdatePatternVisuals(float Now);
	bool IsInTideWater() const;
	bool GuideRoller(float DeltaSeconds, ARoguelitePlayerCharacter& Player);
	void ResolveChargeImpact();
	void SetPrimaryWarning(AActor* Effect);
	void ConfigureDevice(ARogueliteEnemy& Source, EDevice Kind);
	bool PlaceDevice(EDevice Kind, const FVector& Floor);
	void ClearDevice();
	void UpdateDevice(float Now);
	void TickDeviceOwner(float Now);
	void RemoveEncounterEffects();
	void WithdrawEscorts();
	void CancelBossHazards();
	void UpdateBossHealth(float PreviousHealth);
	void EnterBossPhase(int32 Phase);
	void OpenWedge();
	void TickWedge(float Dt, bool bHeld);
	void InterruptWedge(float Absorbed, float Lost);
	void BuildWedges();
	void AnimateWedges(float Now);
	bool ChooseBossAction(ARoguelitePlayerCharacter& Hero, float Dt);
	bool NextCharge() const;
	bool IsShieldBearer() const;
	float WarningTime(float Duration) const;
	void MakeVolleyWarning();
	bool IsVolleyRing() const;
	int32 ProjectileCount() const;
	float ProjectileAngle(int32 Index) const;
	float ProjectileSpeed() const;
	float ProjectileTravel() const;
	FVector ProjectileMuzzle() const;
	bool HasMuzzleClearance(const AActor* Hero) const;
	bool InProjectilePath(const FVector& Position, const ACharacter& Hero) const;
	bool IsRay() const;
	void AddWarning(AActor* Effect);
	FVector RoomGround() const;
	int32 EncounterSeed() const;
	float StaggerPoints = 0, LastStaggerHit = -100.f, StunUntil = -1.f, PoiseUntil = -1.f;
	float DrenchStrength = 0, DrenchedUntil = -1.f, RouteStrength = 0, ArmorOpenUntil = -1.f;
	TArray<FVector2f, TInlineAllocator<3>> SlowSources;
	float TurnReadyAt = -1.f;
	FVector BankDirection = FVector::ZeroVector;
	float Barrier = 0, BarrierUntil = -1.f, LastPaint = -1.f, NextAuraTick = 0, FoggedUntil = -1.f;
	FLinearColor LastSignalTint = FLinearColor::Black;
	float CoreOpening = .34f, CoreSeals = 0.f, CoreSpin = 0.f;
	FVector WheelPrevious = FVector::ZeroVector;
	float WheelDegrees = 0.f;
	bool bWheelTracking = false;
	float PatternUntil = 0, PatternRadius = 0, PatternTravel = 0, PatternDuration = 0, NextSupport = 0;
	float NextDevice = 0, NextAmbient = 0, NextPulse = 0, WedgeHold = 0, WedgeRestUntil = -1.f;
	float NextStep = 0, NextPreview = 0, WindupRadius = 0, WindupAngle = 0, LastLinkAt = 0;
	int32 BossPhase = 1, LockedWedges = 0, SideSign = 1, DiveNumber = 0, SupportIndex = 0, CombatCycle = 0;
	bool bStaggerQueued = false, bHitWall = false, bWedgeLit = false, bRequireRelease = false;
	bool bCommittedBlow = false;
	bool bEscortsCalled = false, bPreviewSpecies = false, bDevicePlaced = false, bSubmerged = false;
	bool bFollowThrough = false, bNextStep = false, bExtraStrike = false, bRingVolley = false, bEscortHit = false;
	EPattern Pattern = EPattern::None;
	EDevice DeviceKind = EDevice::None;
	FVector PatternStart = FVector::ZeroVector, PatternEnd = FVector::ZeroVector, WedgeCenter = FVector::ZeroVector;
	TArray<FVector, TInlineAllocator<10>> RootMarks;
	TWeakObjectPtr<ARogueliteEnemy> Mechanism, AllyTarget, LastAlly;
	TWeakObjectPtr<ARoguelitePlayerCharacter> WedgePlayer;
	TArray<TWeakObjectPtr<AActor>> AdditionalWarnings;
	TArray<TWeakObjectPtr<ARoguelitePresentation>> EscortWarnings;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Decorations;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WedgeParts;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> LinkVisual;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> ActionVisual;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> StatusVisual;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> CounterFins;
	FTimerHandle PatternTimer, DeferredReleaseTimer;
	EAirPhase AirPhase = EAirPhase::Cruise;
	bool bFlightMesh = false;
	float FlightFloor = 0, AirPhaseEnd = 0, AirNextTurn = 0;
	FVector AirEndpoint = FVector::ZeroVector, AirWaypoint = FVector::ZeroVector, AirOrigin = FVector::ZeroVector;
	TArray<FVector, TInlineAllocator<2>> AirBypass;
	float NextAirBypassPlan = 0;
	void PlanFlightBypass(const FHitResult& Wall, const ARoguelitePlayerCharacter& Player);
	UPROPERTY() TObjectPtr<UStaticMeshComponent> FlightMarker;
	void TickFlight(float DeltaSeconds, ARoguelitePlayerCharacter& Player);
	void StartFlightWarning(const FVector& Target);
	void TrackAirShot(const FVector& Target, float Now, float DeltaSeconds);
	static bool InDiveFootprint(const FVector& Center, const FVector& Position);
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
	int32 EncounterDepth() const;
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
	TWeakObjectPtr<AActor> AreaBoundary;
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
	FVector PreviousContact = FVector::ZeroVector;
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
	void Collect(ARoguelitePlayerCharacter* Player);

private:
	UFUNCTION()
	void OnPickupOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor,
		UPrimitiveComponent* OtherComp, int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);

	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<USphereComponent> Sphere;
	UPROPERTY(VisibleAnywhere, Category="Roguelite")
	TObjectPtr<UStaticMeshComponent> Visual;
	bool bGoldPickup = false;
	int32 Value = 0;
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
	void Configure(int32 NewTier, int32 Seed = 0, int32 Floor = 1, int32 Room = 0, bool bBossRoom = false, bool bEliteRoom = false);
	void OpenChoices(ARoguelitePlayerCharacter* Player);
	bool Confirm(ARoguelitePlayerCharacter* Player);
	int32 GetSelected() const { return Selected; }
	int32 GetChoiceCount(const ARoguelitePlayerCharacter* Player) const;
	bool NeedsReplacement(const ARoguelitePlayerCharacter* Player) const;
	void SelectReplacement(int32 Slot) { if (!bOpened) Replacement = Slot; }
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	void Preview(ARoguelitePlayerCharacter* Player);
	void ResetPreview() { if (!bOpened) { Selected = 0; Replacement = -1; } }
	FString Describe(const ARoguelitePlayerCharacter* Player) const;
	int32 GetPrice() const { return Selected < Quote.Count ? Quote.Prices[Selected] : 0; }
	int32 GetTier() const { return Tier; }
	bool IsRewardGranted() const { return bRewardGranted; }
	FSimpleMulticastDelegate OnLootCollected;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Lid;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPointLightComponent> RewardLight;
	UPROPERTY() TObjectPtr<UStaticMeshComponent> Lining;
	UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Sparks;
	TWeakObjectPtr<ARoguelitePlayerCharacter> Opener;
	void RefreshQuote(const ARoguelitePlayerCharacter* Player) const;
	void UpdateRewardLight(float Angle);
	void AbortOpening();
	mutable FRogueliteOffer Quote;
	mutable int32 Selected = 0;
	mutable int32 Replacement = -1;
	int32 LootSeed = 0, Floor = 1, Room = 0;
	bool bBoss = false;
	bool bElite = false;
	float RiseElapsed = 0.f;
	double LastRiseTime = 0.;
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
	void StageCamp();
	void RestoreAdventure();
	void ReplayAdventure(bool bSameSeed);
	void BeginRecordedRun(ERogueliteRole ChosenRole, int32 Seed);
	void StartTraining(ERogueliteEnemyType Type);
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
	friend class FRogueEncounterTest;
	void BuildArena();
	friend class ARoguelitePressureVerification;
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
	double RunStartTime = 0.0;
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
	virtual void PlayerTick(float DeltaSeconds) override;
	virtual void UpdateRotation(float DeltaSeconds) override;
	void ShowPage(TSharedPtr<FExpeditionPage> NewPage, ERogueliteMenuScreen Screen = ERogueliteMenuScreen::Page);
	void ReloadBindings();
	void AcceptPage(int32 Index);
	void BackPage();
	void AdjustPage(int32 Delta);
	void FocusPage(int32 Index);
	void FlagInputDevice(bool bPad);
	void ShowBuild();
	void RequestQuitToTitle();
	void RequestRetreat();
	void PlayRumble(float Amount);
	void FrameTreasure(const ARogueliteChest& Chest);
	FString Binding(ESurveyAction Action) const { return Controls.Label(Action,bUsingPad); }
	bool UsingPad() const { return bUsingPad; }
	bool HoldingInteract() const { return bHoldInteract && IsGameplayInputAllowed(); }
	TSharedPtr<FExpeditionPage> Page;
	FSurveyControls Controls;
	int32 PinnedRoom = INDEX_NONE;
	int32 MapSelection = INDEX_NONE;
	int32 MapFloor = 0;
	bool IsGameplayInputAllowed() const;
	bool IsRoomMapVisible() const { return bRoomMapVisible && MenuScreen == ERogueliteMenuScreen::None; }
	float GetMouseSensitivity() const;
	bool IsInvertLookY() const { return Controls.bInvertY; }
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
	bool IsFullscreen() const;

private:
	void InitializeMenuFlow();
	void SetMenuScreen(ERogueliteMenuScreen Screen);
	void RefreshMenuWidget();
	void RemoveMenuWidget();
	void LoadControlSettings();
	void SaveControlSettings();
	TSharedPtr<SWidget> MenuWidget;
	TWeakObjectPtr<AActor> InspectCamera, BeforeInspect;
	void RestoreGameView();
	ERogueliteMenuScreen MenuScreen = ERogueliteMenuScreen::None;
	ERogueliteMenuScreen SettingsReturnMenu = ERogueliteMenuScreen::Main;
	ERogueliteRole SelectedMenuRole = ERogueliteRole::Swordfighter;
	bool bUsingPad = false, bHoldInteract = false, bPadReloadPending = false;
	bool bFireLatched = false, bAimLatched = false;
	bool bSelecting = false;
	double PadPressedAt = 0;
	int32 LastRoom = INDEX_NONE, LastFloor = 0;
	float NextDiscovery = 0;
	float NextSave = 0;
	FDelegateHandle UnfocusHandle;
	void LoseFocus();
	void OnKeyAction(FKey Key);
	void OnReleaseAction(FKey Key);
	void ResetActions();
	void UpdateMapSelection(int32 Delta);
	void ToggleRoomMap();
	void UpdateExpedition(float Dt);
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
	void DrawRoomMap(const ARogueliteGameMode* Mode, bool bExpanded) const;
	void DrawCamp(const ARoguelitePlayerCharacter* Hero) const;
	void DrawVitals(const ARoguelitePlayerCharacter* Hero, bool bCamp) const;
	void DrawAwareness(const ARoguelitePlayerCharacter* Hero, const ARogueliteGameMode* Mode) const;
	void DrawBoss(const ARogueliteEnemy& Boss) const;
	void DrawMessages(const ARoguelitePlayerCharacter* Hero, const ARogueliteGameMode* Mode) const;
	float TextSpan(const FString& Text, float Size, bool bBold = false) const;
	void FitText(const FString& Text, FVector2D Pos, float Width, float Size, const FLinearColor& Color, bool Center = false, bool bBold = false) const;
	void Caption(const FString& Text, float Y, float Width, float Size, const FLinearColor& Color) const;
	void ChevronHUD(FVector2D At, FVector2D Direction, float Size, FLinearColor Color, float Thickness = 2.f) const;
	FLinearColor ShieldColor, HealthColor, WarningColor, RewardColor;
	bool bReduceFlash = false;
	void DrawResultPanel(const ARoguelitePlayerCharacter* PawnCharacter, const ARogueliteGameMode* Mode) const;
	float UIScale = 1.0f;
	FVector2D LayoutSize = FVector2D(1280, 720);
	TWeakObjectPtr<ARogueliteAltar> ObjectiveAltar;
};

