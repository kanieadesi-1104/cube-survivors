#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RogueliteDashMovement.generated.h"

/** Runs the dash through normal CharacterMovement collision and gravity. */
UCLASS()
class TP_THIRDPERSON_API URogueliteDashMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual float GetMaxSpeed() const override;
	virtual void PerformMovement(float DeltaSeconds) override;
};
