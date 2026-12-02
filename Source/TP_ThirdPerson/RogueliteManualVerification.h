#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteManualVerification.generated.h"
class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteGameMode;
class ARogueliteEnemy;
class AStaticMeshActor;
UCLASS()
class TP_THIRDPERSON_API ARogueliteManualVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteManualVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool Result, const FString& Label);
    void Next(int32 NewStage, float Delay);
    void Key(FKey Code, bool Down);
    void Click();
    void ClearEnemies();
    void ResetPlayer(bool Gunner);
    ARogueliteEnemy* Enemy(const FVector& Offset);
    AStaticMeshActor* Box(const FVector& Location, const FVector& Scale);
    void Finish();
    ARoguelitePlayerController* PC = nullptr;
    ARoguelitePlayerCharacter* Player = nullptr;
    ARogueliteGameMode* Mode = nullptr;
    TWeakObjectPtr<ARogueliteEnemy> NearEnemy, FarEnemy;
    TWeakObjectPtr<AStaticMeshActor> Floor, Wall;
    TSet<FKey> Held;
    int32 Stage = 0, CountBefore = 0, Changes = 0;
    double Started = 0, Deadline = 0;
    float HPBefore = 0, LastHP = 0;
    FVector CommittedDirection = FVector::ZeroVector;
    bool bDirectionDrift = false, bEarlyHit = false;
};
