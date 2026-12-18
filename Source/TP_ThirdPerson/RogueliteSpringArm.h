#pragma once

#include "CoreMinimal.h"
#include "GameFramework/SpringArmComponent.h"
#include "RogueliteSpringArm.generated.h"

// Trace strictly from the current pivot on every frame. Only the available
// distance is filtered, so orbiting never drags the lens through a corner.
UCLASS()
class URogueliteSpringArm : public USpringArmComponent
{
    GENERATED_BODY()
protected:
    virtual FVector BlendLocations(const FVector& Desired, const FVector& Hit, bool bBlocked, float Dt) override;
private:
    float Extension = 1;
    FVector PreviousPivot = FVector::ZeroVector;
};
