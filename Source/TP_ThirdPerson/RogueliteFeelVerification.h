#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteFeelVerification.generated.h"

class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteGameMode;
class ARogueliteEnemy;
class ARoguelitePresentation;
class AStaticMeshActor;
class UAudioComponent;
class USceneComponent;

// Opt-in real-world presentation regression, enabled only by -feelverify.
UCLASS()
class TP_THIRDPERSON_API ARogueliteFeelVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteFeelVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool Condition, const FString& Label);
    void Next(int32 NewStage, float RealDelay = 0);
    void Finish();
    void ClearFixture();
    void PlacePlayer(bool Active);
    void BeginSwordProbe(bool Upgraded);
    void ObserveSword();
    void EndSwordProbe();
    void BeginEnemyProbe(int32 Variant);
    void ObserveEnemy();
    ARogueliteEnemy* SpawnEnemy(bool Runner, const FVector& Offset, bool Live, float Pressure = 1);
    bool EffectIsSafe(ARoguelitePresentation* Effect) const;
    ARoguelitePlayerController* PC = nullptr;
    ARoguelitePlayerCharacter* Player = nullptr;
    ARogueliteGameMode* Mode = nullptr;
    TWeakObjectPtr<AStaticMeshActor> Floor;
    TWeakObjectPtr<ARogueliteEnemy> Target;
    TWeakObjectPtr<ARoguelitePresentation> Warning;
    TWeakObjectPtr<USceneComponent> Body;
    TWeakObjectPtr<USceneComponent> Grip;
    TWeakObjectPtr<USceneComponent> Hand;
    TWeakObjectPtr<USceneComponent> EnemyRoot;
    TArray<TWeakObjectPtr<UAudioComponent>> AudioComponents;
    FTransform SavedPlayerTransform, BodyRest, WarningPose, RecoilRest;
    FRotator SavedControlRotation;
    FVector StartPosition = FVector::ZeroVector;
    FVector WarningDirection = FVector::ZeroVector;
    FLinearColor TintBefore = FLinearColor::Black;
    int32 Stage = 0, Failures = 0, AudioIndex = 0, EnemyVariant = 0;
    int32 LastCycle = 0, ClosedCycles = 0, HealthDrops = 0, KillBefore = 0;
    double Started = 0, Deadline = 0, StageBegan = 0;
    float PreviousHP = 0, PreviousCompletionTime = 0, CompletionSpacing = 0;
    float BaselineSpacing = 0, WarningProgress = 0, WarningStarted = 0, HitAt = 0;
    float GruntDelay = 0, RunnerDelay = 0, MaxHandError = 0;
    bool bUpgraded = false, bBodyMoves = false, bPoseDrift = false, bHandDrift = false;
    bool bSeenTrail = false, bSeenMovingAttack = false;
    bool bSeenWarning = false, bWarningFixed = true, bEarlyDamage = false;
    bool bSeenReaction = false, bSeenFlash = false;
};
