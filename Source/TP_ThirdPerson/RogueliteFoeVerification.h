#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteFoeVerification.generated.h"

class ARogueliteEnemy;
class ARoguelitePlayerCharacter;
class ARogueliteHostileProjectile;
enum class ERogueliteEnemyType : uint8;

UCLASS()
class TP_THIRDPERSON_API ARogueliteFoeVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteFoeVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    enum class EStep : uint8 { Start, CommitShot, Intercept, OpenShot, Guard, Storm, Ram, ForgeFlank, ForgeWall, ForgeOutside, Bite, AirDodge, AirImpact, AirOverflight, AirCover, AirBolt, AirParry, AirHead, AirFurnace, Cadence, ContactSamples, Approach, LowKnife, Standing, Done };
    void StartFurnaceCheck();
    void RunFurnaceCheck(float Age, float DeltaSeconds);
    FVector PreviousFlightPosition = FVector::ZeroVector;
    float MaxSideTravel = 0;
    float PeakFlightStep = 0;
    void Next(EStep NewStep);
    void Check(bool bSuccess, const TCHAR* What);
    void Finish();
    void NewFoe(ERogueliteEnemyType Type, float Distance, int32 Floor = 1);
    void StartContactSample();
    void StartKnifeSample();
    void RunBalanceCheck(float Age);
    void RunCadenceCheck(float Age, float DeltaSeconds);
    float LastStart = -1.f, MaxCadenceError = 0.f, LongestFrame = 0.f;
    bool bWarningLastFrame = false;
    void ObserveStormShots();
    void RunFlightCheck(float Age);
    void FaceFoeFrom(float Distance);
    UFUNCTION() void ObserveImpact(AActor* Projectile);
    UPROPERTY() TObjectPtr<ARoguelitePlayerCharacter> Player;
    UPROPERTY() TObjectPtr<ARogueliteEnemy> Enemy;
    UPROPERTY() TObjectPtr<AActor> Cover;
    TSet<TWeakObjectPtr<ARogueliteHostileProjectile>> ObservedBolts;
    EStep Step = EStep::Start;
    int32 Failures = 0, Cases = 0, FanShots = 0, RingShots = 0;
    float StageStart = 0, StartShield = 0, BeforeSecond = 0;
    int32 Sample = 0, Windows = 0, KnifeWins = 0, Hits = 0;
    float LastPool = 0;
    bool bPreviouslyLow = false;
    double Started = 0;
    bool bSawImpact = false, bSawFirst = false, bSawSecond = false, bHitFirst = false;
    bool bFanLeft = false, bFanRight = false, bRingBehind = false;
    FVector Impact = FVector::ZeroVector, InitialPosition = FVector::ZeroVector;
};
