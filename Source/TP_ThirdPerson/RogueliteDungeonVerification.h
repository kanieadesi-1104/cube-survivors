#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteJourneyInput.h"
#include "RogueliteJourneyInputTactics.h"
#include "RogueliteDungeonVerification.generated.h"
class ARogueliteDungeon;
class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteGameMode;
class ARogueliteEnemy;
class ARogueliteChest;
class ARogueliteRoomDoor;

// This observer only presses controls and reads live player state. Its
// lifetime is the input verifier's, so a restart cannot inherit any proof.
struct FRogueAbilityInputProbe
{
    enum class EPress : uint8 { None, Skill, Cooldown, Burst };
    EPress Pending = EPress::None;
    bool bEnabled = false, bInvalid = false, bWatchingSkill = false;
    bool bWaitingForBurst = false, bInBurst = false;
    int32 SkillKeys = 0, SkillCasts = 0, SkillHits = 0, CooldownChecks = 0;
    int32 BurstKeys = 0, BurstCasts = 0, ChargeSpent = 0, ActiveWindows = 0, ActiveAttacks = 0;
    int32 BeforeCharge = 0, Cost = 0, LastAttack = 0;
    float PressAt = -1, TryAfter = -1, AimingSince = -1;
    float PriorSkill = -1, PriorReady = -1, ExpectedCooldown = 0;
    float SkillBaseline = 0, LastDamage = 0, ActiveDamage = 0;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteDungeonVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteDungeonVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool Result, const FString& Label);
    void Finish();
    void Key(FKey Code, bool Down);
    void Pulse(FKey Code);
    void Move(const FVector& Direction);
    void AimView(const FRotator& Target);
    FKey JourneyKey(FKey Logical, bool bMenu) const;
    void JourneyTap(FKey Code);
    void JourneyTick(double Now, float DeltaSeconds);
    void JourneyStage(double Now);
    void JourneyAxis(FKey Axis, float Value);
    void JourneyDrive();
    void JourneyFail(const TCHAR* Reason);
    void JourneyFinish(const TCHAR* Reason);
    void JourneyEndCombat();
    void JourneyAdvance(FRogueJourneyInput::EStep Next, double Delay = .12);
    bool JourneyChoice(double Now);
    bool JourneyBranch(double Now);
    bool TryWeaponInput();
    FRogueWeaponComparison Weapons;
    void BeginWeaponRoom();
    void ObserveWeaponRoom();
    void ObserveWeaponContacts(int32 Slot, double Now);
    void FinishWeaponRoom();
    bool ReportWeaponComparison() const;
    void LogWeaponFailure(const TCHAR* Reason) const;
    bool DriveWeaponTactics(ARogueliteEnemy& Target, float Distance);
    bool DriveRifleSight(ARogueliteEnemy& Target, float Distance);
    void ReleaseWeaponSight();
    int32 SelectTacticalFamily(const ARogueliteEnemy& Target, float Distance) const;
    bool CycleTacticalWeapon(double Now, int32 Desired, float Distance);
    void ObservePrecisionInput();
    bool TryPrecisionInput(ARogueliteEnemy& Target, float Distance, bool bAvoiding);
    void RetryPrecisionInput(const TCHAR* Reason);
    FRogueJourneyInput JourneyInput;
    bool WalkTo(const FVector& Destination, float Radius = 70, float CornerRadius = 65);
    void Combat();
    bool DriveDefense(ARogueliteEnemy& Target, float Distance, bool bClosingOnShooter);
    bool FindWalkableApproach(const ARogueliteEnemy& Target, FVector& OutPoint) const;
    void LogUnreachedEnemies() const;
    bool bRecoveringShield = false;
    FVector EvasionDirection = FVector::ZeroVector;
    double EvadeThrough = -1, NextGuardLog = -1;
    FVector MeleeApproach = FVector::ZeroVector;
    TWeakObjectPtr<ARogueliteEnemy> MeleeApproachTarget;
    double NextMeleeApproach = -1;
    int32 LastInputKillCount = -1, LastInputPhase = INDEX_NONE;
    TWeakObjectPtr<ARogueliteEnemy> InputTrackedBoss;
    int32 LastInputBossPhase = 1, LastInputLockedWedges = 0;
    double LastInputAdvanceAt = 0;
    void RoomInputTick(double Now);
    void FinishRoomInput(bool Passed, const TCHAR* Reason);
    bool TryAbilityInput(ARogueliteEnemy& Target, float Distance);
    void ObserveAbilityInput();
    bool ReportAbilityInput() const;
    FRogueAbilityInputProbe AbilityInput;
    int32 AttackKeys = 0, DashKeys = 0;
    float NextContactLog = 0;
    void CaptureBuildFrame(const FString& Name);
    void ObserveBuildWave();
    enum class EDetour : uint8 { Before, ToBattle, ToPassage, ToMain, Finished };
    EDetour DetourStep = EDetour::Before;
    int32 DetourStart = INDEX_NONE, DetourBattle = INDEX_NONE, DetourPassage = INDEX_NONE, DetourMain = INDEX_NONE;
    bool PlanInputDetour(int32 SourceRoom);
    int32 WantedRoute = 0, StartTriggers = 0, StartReloads = 0, StartCoins = 0, StartSpend = 0, StartDrops = 0;
    int32 SeenWave = 0, PeakEngaged = 0, RecordedWaveKills = 0, WaveSize = 0, MovieFrame = 0;
    float StartStaminaSpent = 0, LastWaveEmpty = -1, NextMovie = 0;
    bool bPreviewChosen = false, bRecordingRoute = false, bPreviewCaptured = false;
    float StopRecordingAt = -1;
    double EndMediaAt = 0;
    void RecordInputDamage(float Absorbed, float HealthLost);
    bool VerifyGraph();
    void PlayTick(double Now);
    void FaultTick(double Now);
    void ObserveRooms();
    int32 NextRoomToward(int32 Start, int32 Goal) const;
    int32 ChooseDestination() const;
    ARogueliteDungeon* Dungeon = nullptr;
    ARoguelitePlayerController* PC = nullptr;
    ARoguelitePlayerCharacter* Player = nullptr;
    ARogueliteGameMode* Mode = nullptr;
    TWeakObjectPtr<ARogueliteChest> Chest;
    TWeakObjectPtr<ARogueliteRoomDoor> ObservedDoor;
    TWeakObjectPtr<ARogueliteEnemy> Corpse;
    TSet<FKey> Held;
    TArray<FKey> Pulses;
    TArray<FVector> Path;
    TSet<int32> Cleared, Entered;
    TMap<int32, int32> RoomRewards;
    FVector LastDestination = FVector::ZeroVector;
    FVector FaultOutside = FVector::ZeroVector, FaultInside = FVector::ZeroVector;
    int32 InputFloor = 0, InputBosses = 0, InputAttacksBefore = 0;
    int32 InputObservedKills = 0;
    float InputFightStart = 0, InputLastKillAt = 0, InputShieldLost = 0, InputHealthLost = 0;
    float InputShieldAtLastKill = 0, InputHealthAtLastKill = 0;
    bool bInputBossChest = false;
    int32 Phase = 0, Destination = INDEX_NONE, PathIndex = 1, FaultRoom = INDEX_NONE;
    int32 Bought = 0, Branches = 0, UpgradeCount = 0, GoldBefore = 0, KillsBefore = 0;
    int32 Frame = 0, FaultDoorIndex = 0, FaultEntry = 0;
    float NextPathAt = 0, NextAttackAt = 0, DoorClosure = 0;
    float FaultPlayerHealth = 0, FaultEnemyHealth = 0;
    double Started = 0, Deadline = 0, NextLog = 0, StuckSince = 0;
    FVector LastProgress = FVector::ZeroVector;
    FVector GunnerPosition = FVector::ZeroVector;
    float NextGunnerPlan = 0;
    double NextGunnerLog = 0;
    bool bGraphChecked = false, bPlay = false, bFaults = false, bSawBoss = false;
};
