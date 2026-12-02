#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteRouteVerification.generated.h"

class ARoguelitePlayerCharacter;
class ARoguelitePlayerController;
class ARogueliteChest;
class ARogueliteEnemy;
enum class ERogueRoute : uint8;
enum class ERogueliteEnemyType : uint8;

UCLASS()
class TP_THIRDPERSON_API ARogueliteRouteVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteRouteVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool Good, const TCHAR* Label);
    ARogueliteChest* Chest(int32 Tier, int32 Room = 7, int32 Floor = 1, bool Boss = false);
    void Open(ARogueliteChest* Box, int32 Slot);
    void Build(ERogueRoute Route, int32 Advance);
    ARogueliteEnemy* Foe(ERogueliteEnemyType Type, FVector Offset);
    void ClearFoes();
    void Swing();
    void TestEconomy();
    void TestBlades();
    void TestGuns();
#if WITH_EDITOR
    void TickKnifeViews();
    int32 KnifeCase = 0;
    float BeforeKnifeHit = 0;
    FString KnifeCaptureDirectory;
#endif
    ARoguelitePlayerCharacter* Hero = nullptr;
    ARoguelitePlayerController* PC = nullptr;
    TWeakObjectPtr<ARogueliteChest> Waiting;
    TArray<TWeakObjectPtr<ARogueliteEnemy>> Foes;
    FVector Origin = FVector(0, 0, 3900);
    int32 Stage = 0;
    double Wake = 0;
};
