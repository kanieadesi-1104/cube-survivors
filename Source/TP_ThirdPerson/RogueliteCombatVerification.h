#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteCombatVerification.generated.h"
class ARoguelitePlayerCharacter;
class ARogueliteEnemy;
class AStaticMeshActor;

UCLASS()
class ARogueliteCombatVerification : public AActor
{
	GENERATED_BODY()
public:
	ARogueliteCombatVerification();
	virtual void Tick(float DeltaSeconds) override;
private:
	void Check(bool Value, const TCHAR* Label);
	void ResetFixture(bool Gun);
	ARogueliteEnemy* Enemy(const FVector& Location, bool Durable = true);
	void Wall(const FVector& Location, const FVector& Scale);
	TWeakObjectPtr<ARogueliteEnemy> Front;
	TWeakObjectPtr<ARogueliteEnemy> Back;
	TWeakObjectPtr<AStaticMeshActor> Obstacle;
	ARoguelitePlayerCharacter* PawnCharacter = nullptr;
	int32 Stage = 0;
	int32 Failures = 0;
	double Deadline = 0;
	float PreviousHealth = 0;
};

