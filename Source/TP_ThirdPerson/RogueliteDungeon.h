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

enum class ERogueliteRoomType : uint8 { Start, Combat, Reward, Shop, Boss, Passage };
enum class ERogueliteRoomState : uint8 { Unvisited, Sealing, Combat, Opening, Cleared };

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
    TWeakObjectPtr<ARogueliteChest> RewardChest;
    TArray<uint8> EnemyTypes;
    int32 WaveNumber = 0;
    int32 WaveCount = 0;
    int32 EnemyCount = 0;
    int32 ThreatBudget = 0;
    int32 PendingEnemies = 0;
    int32 RewardCount = 0;
    int32 TemplateIndex = 0;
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
    void ContinueAfterRegion();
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
    const TArray<FRogueliteRoom>& GetRooms() const { return Rooms; }
    const TArray<TObjectPtr<ARogueliteRoomDoor>>& GetDoors() const { return Doors; }
    int32 GetAliveEnemyCount(int32 RoomId) const;
    int32 GetEnemyRoomId(const ARogueliteEnemy* Enemy) const;
    int32 GetClearedMainRooms() const;
    bool IsBossUnlocked() const { return GetClearedMainRooms() >= 3; }
    bool HasUsedFallback() const { return bUsedFallback; }
    const FString& GetLastFailure() const { return LastFailure; }
    FString GetGenerationSignature() const;
    bool ValidateLayout() const;
    bool ValidateNavigation() const;
    static bool PreviewLayout(int32 Seed, TArray<FRogueliteRoom>& OutRooms, bool& bFallback, bool bForceFallback = false);
    bool DebugFailNextDeployment(); // Only -dungeonverify/-dungeonfaults.
private:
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
    AActor* MakeBox(const FVector& Location, const FVector& Size, float Yaw, const FLinearColor& Color);
    AActor* MakeBox(const FVector& Location, const FVector& Size, FRotator Rotation, const FLinearColor& Color);
    UPROPERTY() TObjectPtr<ARogueliteGameMode> Mode;
    UPROPERTY() TArray<TObjectPtr<ARogueliteRoomDoor>> Doors;
    UPROPERTY() TArray<TObjectPtr<AActor>> Geometry;
    TArray<FRogueliteRoom> Rooms;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> DefeatedEnemies;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, FVector> LastEnemyPositions;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, float> EnemyStuckTime;
    int32 RunSeed = 0;
    int32 FloorNumber = 1;
    bool bBossLootCollected = false;
    bool bAwaitingRegionChoice = false;
    int32 ActiveRoomId = INDEX_NONE;
    int32 CurrentRoomId = 0;
    float StateElapsed = 0;
    float RecoveryTimer = 0;
    bool bStarted = false;
    bool bUsedFallback = false;
    bool bFailNextDeployment = false;
    FString LastFailure;
};
