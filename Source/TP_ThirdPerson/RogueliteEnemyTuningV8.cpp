#include "RogueliteEnemyTuningV8.h"

const FRogueEnemySpecV8& RogueEnemyV8::Spec(ERogueliteEnemyType Type)
{
    const auto& Enemies = GetDefault<URogueEnemyTuningSettings>()->Enemies;
    const auto* Found = Enemies.FindByPredicate([Type](const FRogueEnemySpecV8& Row) { return Row.Type == Type; });
    if (ensureMsgf(Found, TEXT("Missing enemy type %d in DefaultGame.ini"), int32(Type))) return *Found;
    static const FRogueEnemySpecV8 Fallback;
    return Fallback;
}

const FRogueEnemyAttackRowV8& RogueEnemyV8::Attack(ERogueliteEnemyType Type, bool bRamCharge, bool bCleave)
{
    const auto& Row = Spec(Type);
    if (bRamCharge && (Type == ERogueliteEnemyType::IronRam || Type == ERogueliteEnemyType::ZeroCore)) return Row.RamCharge;
    if (bCleave && (Type == ERogueliteEnemyType::IronRam || Type == ERogueliteEnemyType::Guard
        || Type == ERogueliteEnemyType::Stormcaller || Type == ERogueliteEnemyType::ZeroCore)) return Row.GuardCleave;
    return Row.NormalAttack;
}

int32 RogueEnemyV8::AttackCost(ERogueliteEnemyType Type)
{
    return Spec(Type).AttackPoints;
}

bool RogueEnemyV8::ReferenceVitals(ERogueliteEnemyType Type, int32 Floor, float& Health, float& Damage)
{
    const auto& Overrides = Spec(Type).ReferenceFloors;
    const auto* Found = Overrides.FindByPredicate([Floor](const FRogueEnemyFloorVitals& Entry) { return Entry.Floor == Floor; });
    if (!Found) return false;
    Health = Found->Health;
    Damage = Found->Damage;
    return true;
}
