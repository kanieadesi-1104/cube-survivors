#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteDungeon.generated.h"

class ARogueliteEnemy;
class ARogueliteChest;
enum class ERogueliteEnemyType : uint8;
class ARogueliteGameMode;
class ARoguelitePlayerCharacter;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

enum class ERogueliteRoomType : uint8 { Start, Combat, Reward, Shop, Boss, Passage, Event };
enum class ERogueliteRoomState : uint8 { Unvisited, Sealing, Combat, Opening, Cleared };
enum class ERogueEventState : uint8 { Available, Running, Prize, Complete, Failed, Abandoned };

// Stable item identities survive cancellation, travel within the region and reloading.
struct FRogueStation
{
    int32 Circuit = INDEX_NONE;
    int32 Weapon = INDEX_NONE;
    bool bFreeHeal = false;
    bool bPaidHeal = false;
    bool bCircuitSold = false;
    bool bWeaponSold = false;
    bool bRefreshed = false;
    void Serialize(FArchive& Ar);
};

struct FRogueliteRoom
{
    int32 Id = INDEX_NONE;
    FIntPoint Grid = FIntPoint::ZeroValue;
    FVector Center = FVector::ZeroVector;
    FVector2D HalfExtent = FVector2D(1900, 1900);
    ERogueliteRoomType Type = ERogueliteRoomType::Combat;
    ERogueliteRoomState State = ERogueliteRoomState::Unvisited;
    TArray<int32> Neighbors;
    TArray<int32> DoorIds;
    TArray<FVector> SpawnPoints;
    TArray<FVector> AnnouncedSpawns;
    // Stable index in EnemyTypes. Completed batches remain in Enemies until the wave ends.
    int32 NextSpawnIndex = 0;
    double ReinforcementBlockedSince = -1;
    float SpawnAt = 0;
    int32 FirstPocket = 0;
    TArray<TWeakObjectPtr<ARogueliteEnemy>> Enemies;
    int32 StagedFrom = INDEX_NONE; // Unvisited rooms can be approached from either side.
    TWeakObjectPtr<ARogueliteChest> RewardChest;
    TArray<uint8> EnemyTypes;
    int32 WaveNumber = 0;
    int32 WaveCount = 0;
    int32 EnemyCount = 0;
    int32 ThreatBudget = 0;
    int32 PendingEnemies = 0;
    int32 RewardCount = 0;
    int32 TemplateIndex = 0;
    int32 EventId = INDEX_NONE;
    ERogueEventState EventState = ERogueEventState::Available;
    int32 Choices[2] = {INDEX_NONE, INDEX_NONE};
    uint8 ResultIndex = 0;
    bool bElite = false;
    bool bCharted = false;
    bool bRewardClaimed = false;
    TWeakObjectPtr<AActor> EventMarker;
    TWeakObjectPtr<AActor> EventActor;
    bool bMainRoute = false;
    bool bDiscovered = false; // Entered, not merely adjacent. HUD may show neighbors as unknown.
    bool bRewardGranted = false;
    bool bDeploymentComplete = false;
    bool bRetryNeedsExit = false;
    FString FailureReason;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteRoomDoor : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteRoomDoor();
    virtual void Tick(float DeltaSeconds) override;
    void Initialize(int32 NewId, int32 A, int32 B, const FVector& Ground, float Yaw, float Height, const FLinearColor& Color);
    void SetSealed(bool bSealed, bool bInstant = false);
    bool IsSealed() const { return Alpha >= .999f; }
    bool IsOpen() const { return Alpha <= .001f; }
    bool IsMoving() const { return !FMath::IsNearlyEqual(Alpha, TargetAlpha, .001f); }
    bool WantsSealed() const { return TargetAlpha > .5f; }
    float GetClosure() const { return Alpha; }
    int32 Id = INDEX_NONE;
    int32 RoomA = INDEX_NONE;
    int32 RoomB = INDEX_NONE;
    FVector Ground = FVector::ZeroVector;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Mesh;
    float Alpha = 0;
    float TargetAlpha = 0;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteDungeon : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteDungeon();
    virtual void Tick(float DeltaSeconds) override;
    void Generate(ARogueliteGameMode* OwnerMode, int32 Seed);
    void StartRun();
    bool IsAwaitingRegionChoice() const { return bAwaitingRegionChoice; }
    bool IsRegionExitReady() const { return bRegionExitReady; }
    int32 GetDepth() const { return Depth; }
    void ContinueAfterRegion();
    void StayInRegion();
    bool IsCheckpointLocation(const FVector& Position) const;
    bool IsSafeToSave() const;
    void SerializeExpedition(FArchive& Ar);
    bool TryInteract(ARoguelitePlayerCharacter* Player);
    FString GetInteractionHint() const;
    FString GetObjectiveText() const;
    bool IsRewardClaimed(int32 RoomId) const;
    bool IsFinalArena() const { return FloorNumber == GetTotalFloors() + 1; }
    bool IsEventRunning() const { return Rooms.IsValidIndex(ActiveRoomId) && Rooms[ActiveRoomId].EventState == ERogueEventState::Running; }
    int32 GetWedgeCount() const;
    bool SpawnEscortPair(ARogueliteEnemy* Caller);
    bool GetEscortLocation(FVector& OutLocation) const;
    void DamageEscort(ARogueliteEnemy* Source);
    bool NotifyEnemyDefeated(ARogueliteEnemy* Enemy);
    bool IsEnemyActiveForPlayer(const ARogueliteEnemy* Enemy) const;
    bool TryStartEnemyAttack(ARogueliteEnemy* Enemy, float WindupSeconds, float ActiveSeconds);
    void CancelEnemyAttack(ARogueliteEnemy* Enemy);
    void RecordEnemyRelease(ARogueliteEnemy* Enemy);
    void RecordEnemyGate(ARogueliteEnemy* Enemy, FName Reason, float DeltaSeconds);
    int32 LivingEnemyLimit(const FRogueliteRoom& Room) const;
    bool CanPlayerAttack() const;
    int32 GetFloorNumber() const { return FloorNumber; }
    static constexpr int32 GetTotalFloors() { return 3; }
    int32 GetWaveNumber() const;
    int32 GetWaveCount() const;
    ERogueliteEnemyType GetBossTypeForFloor() const;
    FString GetFloorName() const;
    const TCHAR* GetPlaceName(const FRogueliteRoom& Room) const;
    int32 GetActiveRoomId() const { return ActiveRoomId; }
    int32 GetCurrentRoomId() const { return CurrentRoomId; }
    FVector GetRouteWaypoint(int32 ToRoom,const FVector& From) const;
    // Centre of the sealed letter in world space. Discovery also checks
    // distance, current room and encounter state in the journey subsystem.
    bool GetStoryAnchor(int32 RoomId,FVector& OutLocation) const;
    const TArray<FRogueliteRoom>& GetRooms() const { return Rooms; }
    const TArray<TObjectPtr<ARogueliteRoomDoor>>& GetDoors() const { return Doors; }
    int32 GetAliveEnemyCount(int32 RoomId) const;
    int32 GetEnemyRoomId(const ARogueliteEnemy* Enemy) const;
    int32 GetClearedMainRooms() const;
    bool IsBossUnlocked() const { return IsFinalArena() ? GetWedgeCount() == 3 : GetClearedMainRooms() >= 3; }
    bool HasUsedFallback() const { return bUsedFallback; }
    const FString& GetLastFailure() const { return LastFailure; }
    FString GetGenerationSignature() const;
    bool ValidateLayout() const;
    bool ValidateNavigation() const;
    static bool PreviewLayout(int32 Seed, TArray<FRogueliteRoom>& OutRooms, bool& bFallback,
        bool bForceFallback = false, int32 Floor = 1, bool bCanForge = true, int32 Depth = 0);
    static void PreviewWave(FRogueliteRoom& Room, int32 Seed, int32 Floor, int32 Wave, int32 Depth = 0);
    bool DebugFailNextDeployment(); // Only -dungeonverify/-dungeonfaults.
private:
    friend class ARogueliteEnemy;
    friend class ARogueliteCampaignVerification;
    friend class ARoguelitePressureVerification;
    friend class FRogueEncounterTest;
    friend class FRogueDungeonExpeditionTest;
    friend class FRogueV8RoomPressureTest;
    friend class FRogueV8RangedHandoffTest;
    struct FAttackReservation
    {
        TWeakObjectPtr<ARogueliteEnemy> Enemy;
        double ReleaseAt = 0;
        double ExpiresAt = 0;
        int32 Cost = 1;
        bool bRanged = false;
        bool bExclusive = false;
        bool bReleased = false;
    };
    struct FAttackRequest
    {
        TWeakObjectPtr<ARogueliteEnemy> Enemy;
        double Since = 0;
        uint64 Frame = 0;
        float Windup = 0;
        bool bBudgetBlocked = false;
        bool bTriedHandoff = false;
        bool bAwaitingShortShot = false;
        TWeakObjectPtr<ARogueliteEnemy> ShortShot;
        double ShotReadyAt = -1, ShotDeadline = -1, ShotGrantedAt = -1;
    };
    void LogHandoff(const FAttackRequest& Dive, const TCHAR* Event, const TCHAR* Reason) const;
    void CancelHandoff(FAttackRequest& Dive, const TCHAR* Reason);
    void ConsiderShortShot(FAttackRequest& Dive, double Now, double Frame);
    TArray<FAttackReservation> AttackReservations;
    TArray<FAttackRequest> AttackQueue;
    double LastAttackRelease = -100;
    bool bDiveTutorialShown = false;
    struct FPressureSample
    {
        double Start = -1, CombatSeconds = 0, Gap = 0, LongGapSeconds = 0;
        double FirstThreat = -1, FirstPursuit = -1, FirstMelee = -1, FirstShot = -1, FirstBoltReach = -1, FirstHit = -1;
        int32 Starts = 0, Releases = 0, Hits = 0, PeakBudget = 0, PeakAlive = 0, KillsAtStart = 0, EnterLevel = 0;
        int32 Frames = 0, GuardedAtStart = 0;
        double PassiveAtStart = 0, RouteAtStart = 0, LevelAtStart = 0, FrameWallSeconds = 0;
        double ShieldLost = 0, HealthLost = 0, PeakHalfSecondDamage = 0;
        TArray<TPair<double, float>> RecentDamage;
        TArray<float> WaitTimes;
        TArray<float> UnblockedWaits;
        TMap<FName, double> EligibleSeconds;
        TMap<FName, double> ObservedSeconds;
        TMap<FName, FVector> SpawnPositions;
        TMap<FName, TMap<FName, double>> EnemyGates;
    } Pressure;
    void BeginPressureSample(const FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player);
    void TickPressureSample(const FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player, float Dt);
    void FinishPressureSample(const FRogueliteRoom& Room, const TCHAR* Reason);
    void RecordPressureDamage(float Absorbed, float Lost);
    void BuildGeometry();
    void BuildRegion(const FRogueliteRoom& Room);
    void BuildServiceProps(FRogueliteRoom& Room);
    void BuildConnector(const FRogueliteRoom& A, const FRogueliteRoom& B, const FVector& Mid, float Length);
    void DestroyFloor();
    void GenerateFloor(bool bForceFallback);
    bool SpawnReward(FRogueliteRoom& Room);
    void MarkLootClaimed(int32 RoomId);
    void ResetHazards();
    void TickHazards(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player, float DeltaSeconds);
    void TickScenery(float DeltaSeconds);
    void ApplySceneryDetail(bool bEnabled);
    void CancelInvalidEscorts(FRogueliteRoom& Room);
    void Restock(ARoguelitePlayerCharacter& Player);
    void OpenStation(int32 Page = 0, FString Message = {}, int32 InitialIndex = 0);
    void OpenEvent(FRogueliteRoom& Room);
    void StartEvent(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player);
    void EventPrize(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player);
    void ResolveEvent(FRogueliteRoom& Room, ERogueEventState Result, const FString& Outcome, uint8 Choice = 0);
    void StopEvent(FRogueliteRoom& Room);
    void TickEvent(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player, float DeltaSeconds);
    void ChooseCircuit(int32 Id, int32 Rank, int32 Cost, TFunction<void(bool)> Callback);
    void SetEventMarker(FRogueliteRoom& Room);
    void PrepareEventChoices(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player);
    ARoguelitePlayerCharacter* HeroInRoom(int32 RoomId) const;
    bool IsNearService(const FRogueliteRoom& Room, const FVector& Position) const;
    void ReturnTrialWeapon(ARoguelitePlayerCharacter& Player);
    void PrepareWave(FRogueliteRoom& Room, int32 Wave);
    void OnBossLootCollected();
    void AdvanceFloor(ARoguelitePlayerCharacter* Player);
    void ActivateRoom(int32 RoomId, ARoguelitePlayerCharacter* Player);
    void DeployRoom(FRogueliteRoom& Room);
    void StageFirstWave(FRogueliteRoom& Room);
    void AbortDeployment(FRogueliteRoom& Room, const FString& Reason);
    void ClearRoom(FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player);
    void UpdateDoors();
    void RecoverEnemies(FRogueliteRoom& Room);
    bool FindSpawnPoint(const FRogueliteRoom& Room, int32 Index, FVector& OutLocation, TConstArrayView<FVector> Reserved = {}, bool bStaging = false) const;
    bool FindFormationPoint(const FRogueliteRoom& Room, int32 Index, FVector& OutLocation, TConstArrayView<FVector> Reserved, bool bStaging) const;
    bool FindPressurePoint(const FRogueliteRoom& Room, int32 Index, FVector& InOutLocation, TConstArrayView<FVector> Reserved, bool bStaging, bool bVanguard) const;
    int32 FindRoom(const FVector& Position, float Margin = 0) const;
    int32 FindApproach(const FRogueliteRoom& Room,const FVector& Position,double NeighborInset=65.) const;
    AActor* MakeBox(const FVector& Location, const FVector& Size, float Yaw, const FLinearColor& Color);
    AActor* MakeBox(const FVector& Location, const FVector& Size, FRotator Rotation, const FLinearColor& Color);
    UPROPERTY() TObjectPtr<ARogueliteGameMode> Mode;
    UPROPERTY() TArray<TObjectPtr<ARogueliteRoomDoor>> Doors;
    UPROPERTY() TArray<TObjectPtr<AActor>> Geometry;
    TArray<FRogueliteRoom> Rooms;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> DefeatedEnemies;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, FVector> LastEnemyPositions;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, float> EnemyStuckTime;
    TWeakObjectPtr<ARogueliteEnemy> EscortCaller;
    int32 EscortPhase = INDEX_NONE;
    int32 EscortFirstIndex = INDEX_NONE;
    struct FMotionProp
    {
        TWeakObjectPtr<AActor> Actor;
        FVector Home;
        int32 RoomId;
        float Speed;
        float Bob;
        float Spin;
    };
    TArray<FMotionProp> MovingProps;
    TArray<TWeakObjectPtr<AActor>> Warnings;
    FRogueStation Station;
    int32 TrialRoom = INDEX_NONE;
    float EventTime = 0;
    float HoldTime = 0;
    int32 EventStep = 0;
    int32 EscortHealth = 0;
    double EscortDamagedAt = -1;
    float HazardClock = 0;
    FVector HazardPoint = FVector::ZeroVector;
    FVector HazardAxis = FVector::ForwardVector;
    float HazardRadius = 0;
    float HazardSpan = 0;
    int32 HazardIndex = 0;
    float SceneryClock = 0;
    float RegionAmbientClock = 0;
    TWeakObjectPtr<UInstancedStaticMeshComponent> ExitRecord;
    TWeakObjectPtr<UInstancedStaticMeshComponent> HarborSignal;
    float SignalTime = 0;
    int32 SignalLevel = INDEX_NONE;
    bool bSceneryDetailed = true;
    bool bHazardArmed = false;
    bool bForgeEligible = false;
    bool bChartNextStation = false;
    bool bRegionExitReady = false;
    bool bFinalConfirmed = false;
    bool bFinalDefeated = false;
    bool bStationReminder = false;
    bool bEventWon = false;
    bool bNeedsCheckpoint = false;
    int32 WedgeCount = 0;
    int32 Depth = 0;
    int32 RunSeed = 0;
    int32 FloorNumber = 1;
    bool bBossLootCollected = false;
    bool bAwaitingRegionChoice = false;
    int32 ActiveRoomId = INDEX_NONE;
    int32 CurrentRoomId = 0;
    struct FRouteGuide
    {
        int32 Room = INDEX_NONE;
        int32 To = INDEX_NONE;
        FVector From = FVector::ZeroVector;
        FVector Waypoint = FVector::ZeroVector;
    };
    mutable FRouteGuide RouteGuide;
    float StateElapsed = 0;
    float RecoveryTimer = 0;
    bool bStarted = false;
    bool bUsedFallback = false;
    bool bFailNextDeployment = false;
    FString LastFailure;
};
