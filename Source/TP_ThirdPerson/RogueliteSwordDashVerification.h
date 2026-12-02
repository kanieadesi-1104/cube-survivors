#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteSwordDashVerification.generated.h"

class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteGameMode;
class AStaticMeshActor;
class UStaticMeshComponent;

/** Opt-in -manualmotionverify fixture. Inputs enter through the real PlayerInput bindings. */
UCLASS()
class TP_THIRDPERSON_API ARogueliteSwordDashVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteSwordDashVerification();
    virtual void Tick(float DeltaSeconds) override;

private:
    void Check(bool bResult, const FString& Label);
    void Key(FKey Code, bool bDown);
    void ReleaseKeys();
    void ResetPlayer();
    AStaticMeshActor* Box(const FVector& Location, const FVector& Scale);
    void PrepareCase();
    void StartDash();
    void FinishDash(float DeltaSeconds);
    void SampleSword(float DeltaSeconds);
    void Capture(double RealNow);
    void Finish();

    ARoguelitePlayerController* PC = nullptr;
    ARoguelitePlayerCharacter* Player = nullptr;
    ARogueliteGameMode* Mode = nullptr;
    UStaticMeshComponent* SwordMesh = nullptr;
    TWeakObjectPtr<AStaticMeshActor> Floor, Wall;
    TSet<FKey> Held;
    TArray<float> UnobstructedDistances;
    int32 Stage = 0, CaseIndex = 0, Failures = 0, RequestedFPS = 0;
    int32 CountBefore = 0, DashFrames = 0, IdleFrames = 0;
    double Started = 0, StageStarted = 0, DashRequested = 0, PauseStarted = 0;
    double NextCapture = 0;
    float CaseWorldStarted = 0, DashWorldStarted = 0, DeltaSum = 0;
    float BeforeVertical = 0, InitialDashVertical = 0, MaxTailSpeed = 0;
    float StaminaBefore = 0, SpentBefore = 0, StaminaAfterInput = 0;
    FVector BeforeDash = FVector::ZeroVector, DashStart = FVector::ZeroVector;
    FVector PausedLocation = FVector::ZeroVector, FinalLocation = FVector::ZeroVector;
    bool bObservedDash = false, bPausedOnce = false, bRepeatedShift = false;
    bool bAxisFailure = false, bPoseJump = false, bSweepReversed = false;
    int32 SwordCycle = 0, SwordCountBefore = 0, ActiveSamples = 0, ReturnSamples = 0;
    float MinSweepAngle = 180, MaxSweepAngle = -180, PreviousSweepAngle = -180, LargestPoseStep = 0;
    FQuat PreviousSwordRotation = FQuat::Identity;
    bool bHaveSwordSample = false;
    FString CaptureDirectory;
    int32 CaptureFrame = 0;
};
