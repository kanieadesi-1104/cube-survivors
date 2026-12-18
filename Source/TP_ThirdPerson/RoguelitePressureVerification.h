#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RoguelitePressureVerification.generated.h"

class ARogueliteDungeon;
class ARogueliteEnemy;
class ARogueliteHostileProjectile;
class ARoguelitePlayerCharacter;
struct FRogueliteRoom;

// One isolated rendered sample per launch. Only spawned by -pressureaudit in development builds.
UCLASS()
class TP_THIRDPERSON_API ARoguelitePressureVerification : public AActor
{
    GENERATED_BODY()
public:
    ARoguelitePressureVerification();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
#if !UE_BUILD_SHIPPING
    struct FSample
    {
        double Seconds = 0, Wall = 0, Game = 0, Render = 0, GPU = 0, RHI = 0;
        double Local = -1, Budget = -1, Textures = -1, Demoted = -1;
        int32 Alive = 0, Flying = 0, Elite = 0, BossPhase = 0;
        int32 EnemyRounds = 0, PlayerRounds = 0, Reactions = 0, Telegraphs = 0, Points = 0;
        int32 DrawCalls = 0, Primitives = 0;
        int32 MovingSteps = 0, ImpactSteps = 0;
        double TravelCm = 0;
        int32 Actors = 0, Starts = 0, Releases = 0;
        int32 LiveActors = -1, StaleSlots = -1, Effects = -1, Bolts = -1, IdleEffects = -1;
        double WorkingSet = -1, Simulation = 0;
    };
    struct FControlRound
    {
        FVector Position = FVector::ZeroVector, Direction = FVector::ForwardVector;
        float Travel = -1.f;
    };
    FString Scene, Output;
    TArray<FSample> Samples;
    TArray<TWeakObjectPtr<ARogueliteHostileProjectile>> Hostile;
    TArray<FControlRound> Friendly;
    FRandomStream Pattern{4117};
    FVector Center = FVector::ZeroVector;
    double BeganAt = 0, ReadyAt = 0, MeasureAt = 0, LastFrame = 0;
    float Duration = 15.f, Warmup = 4.f, NextShot = 0, LastPulseAt = -1;
    int32 RoomId = INDEX_NONE, ReactSequence = 0, EnemySpawned = 0, PlayerSpawned = 0;
    int32 FirstShotCount = 0, FirstReactions = 0, PulseCount = 0;
    int32 Captures = 0, FirstWave = INDEX_NONE;
    bool bLow = false;
    double LastMemoryAt = -1, WorkingSet = -1;
    double LastCapture = 0;
    bool bCapture = false, bCrossfire = false, bSustainRoster = false;
    TArray<TWeakObjectPtr<ARogueliteEnemy>> OriginalRoster;
    int32 RosterFrames = 0;
    bool bEntered = false, bConfigured = false, bMeasuring = false, bDone = false;
    void SetUpFloor(ARogueliteDungeon& Dungeon, ARoguelitePlayerCharacter& Player);
    void Enter(ARogueliteDungeon& Dungeon, ARoguelitePlayerCharacter& Player);
    void Pilot(ARoguelitePlayerCharacter& Player, const FRogueliteRoom& Room);
    void Sustain(ARoguelitePlayerCharacter& Player, const FRogueliteRoom& Room, FSample& Frame, float Dt);
    void Sample(FSample& Frame, double Now);
    void Finish(const FString& Failure = {});
#endif
};
