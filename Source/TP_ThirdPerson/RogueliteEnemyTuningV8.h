#pragma once

#include "CoreMinimal.h"
#include "RogueliteMVP.h"
#include "RogueliteEnemyTuningV8.generated.h"

USTRUCT()
struct FRogueEnemyAttackRowV8
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, meta=(Units="cm")) float Range = 175.f;
    UPROPERTY(EditAnywhere, meta=(Units="s")) float Windup = .42f;
    UPROPERTY(EditAnywhere, meta=(Units="s")) float StartPeriod = 1.15f;
    UPROPERTY(EditAnywhere, meta=(Units="s")) float HitRecovery = .28f;
    UPROPERTY(EditAnywhere, meta=(Units="s")) float MissRecovery = .22f;
};

USTRUCT()
struct FRogueEnemyFloorVitals
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) int32 Floor = 1;
    UPROPERTY(EditAnywhere) float Health = 37.f;
    UPROPERTY(EditAnywhere) float Damage = 2.f;
};

USTRUCT()
struct FRogueEnemySpecV8
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) ERogueliteEnemyType Type = ERogueliteEnemyType::Grunt;
    UPROPERTY(EditAnywhere) float BaseHealth = 35.f;
    UPROPERTY(EditAnywhere) float BaseDamage = 2.f;
    UPROPERTY(EditAnywhere, meta=(Units="cm/s")) float MoveSpeed = 360.f;
    UPROPERTY(EditAnywhere) int32 AttackPoints = 1;
    UPROPERTY(EditAnywhere) FRogueEnemyAttackRowV8 NormalAttack;
    // The iron ram charges then sweeps. The gate guardian alternates slam and sweep.
    UPROPERTY(EditAnywhere) FRogueEnemyAttackRowV8 RamCharge;
    UPROPERTY(EditAnywhere) FRogueEnemyAttackRowV8 GuardCleave;
    UPROPERTY(EditAnywhere) TArray<FRogueEnemyFloorVitals> ReferenceFloors;
};

UCLASS(Config=Game, DefaultConfig)
class TP_THIRDPERSON_API URogueEnemyTuningSettings : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config, EditAnywhere, Category="Enemy Balance") TArray<FRogueEnemySpecV8> Enemies;
};

namespace RogueEnemyV8
{
    const FRogueEnemySpecV8& Spec(ERogueliteEnemyType Type);
    const FRogueEnemyAttackRowV8& Attack(ERogueliteEnemyType Type, bool bRamCharge = false, bool bCleave = false);
    int32 AttackCost(ERogueliteEnemyType Type);
    bool ReferenceVitals(ERogueliteEnemyType Type, int32 Floor, float& Health, float& Damage);
}
