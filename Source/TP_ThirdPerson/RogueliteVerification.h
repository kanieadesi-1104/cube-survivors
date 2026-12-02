#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteVerification.generated.h"

// Opt-in integration probe. Only created with -mvpverify; never changes a normal run.
UCLASS()
class ARogueliteVerification : public AActor
{
	GENERATED_BODY()
public:
	ARogueliteVerification();
	virtual void Tick(float DeltaSeconds) override;
private:
	void Check(bool Result, const FString& Label);
	int32 Stage = 0;
	int32 Failures = 0;
	int32 PeakAlive = 0;
	double Deadline = 0.0;
	FVector Before = FVector::ZeroVector;
	float ClockBefore = 0.0f;
	double LoadStarted = 0;
	TArray<float> LoadFrameTimes;
};
