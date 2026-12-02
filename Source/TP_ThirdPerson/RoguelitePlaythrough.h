#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RoguelitePlaythrough.generated.h"

class ARoguelitePlayerCharacter;
class ARoguelitePlayerController;
class ARogueliteGameMode;
class ARogueliteChest;
class ARogueliteAltar;

// Opt-in end-to-end player: input and navigation steering, no combat stat grants.
UCLASS()
class ARoguelitePlaythrough : public AActor
{
	GENERATED_BODY()
public:
	ARoguelitePlaythrough();
	virtual void Tick(float DeltaSeconds) override;
private:
	void Key(FKey Code, bool Down);
	void Pulse(FKey Code);
	void Move(const FVector& Direction);
	void WalkTo(const FVector& Destination, float StopDistance = 70.0f);
	void Check(bool Result, const FString& Label);
	void Finish();
	ARoguelitePlayerController* PC = nullptr;
	ARoguelitePlayerCharacter* PawnCharacter = nullptr;
	ARogueliteGameMode* Mode = nullptr;
	TWeakObjectPtr<ARogueliteChest> Chest;
	TWeakObjectPtr<ARogueliteAltar> Altar;
	TSet<FKey> Held;
	TArray<FKey> Pulses;
	TArray<FVector> PathPoints;
	TArray<FVector> RouteTargets;
	int32 RouteIndex = 0;
	int32 PathIndex = 1;
	FVector LastDestination = FVector::ZeroVector;
	float NextPathTime = 0;
	double NextLog = 0;
	double UpgradeSince = 0;
	double EndScreenSince = 0;
	float ResultClock = 0;
	int32 Phase = 0;
	int32 GoldBefore = 0;
	bool SawSlam = false;
	bool SawCleave = false;
};
