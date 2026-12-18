#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteJourneyVerification.generated.h"

// Explicit -p1verify integration fixture. Combat clearing is injected; camp input is real.
UCLASS()
class ARogueliteJourneyVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteJourneyVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool bPassed, const TCHAR* Message);
    void Next(int32 Step, double Delay = .2);
    void Shot(const TCHAR* Name);
    int32 Phase = 0, RoomId = 1, Locks = 0;
    double ReadyAt = 0, Started = 0;
    FVector Before;
    double FrozenTime = 0;
};
