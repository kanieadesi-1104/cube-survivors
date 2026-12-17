#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteEnemyTuningV8.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEnemyConfigurationTest, "Roguelite.V8.EnemyConfiguration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEnemyConfigurationTest::RunTest(const FString& Parameters)
{
    using EFoe = ERogueliteEnemyType;
    const UEnum* Types = StaticEnum<EFoe>();
    const auto& Rows = GetDefault<URogueEnemyTuningSettings>()->Enemies;
    const int32 Expected = Types->NumEnums() - 1; // UHT supplies a trailing MAX entry.
    TestEqual(TEXT("Game configuration has one row for every enemy type"), Rows.Num(), Expected);
    TSet<EFoe> SeenTypes;
    for (const auto& Row : Rows)
    {
        const FString Name = Types->GetNameStringByValue(int64(Row.Type));
        TestTrue(Name + TEXT(" is unique"), !SeenTypes.Contains(Row.Type));
        SeenTypes.Add(Row.Type);
        TestTrue(Name + TEXT(" has positive base stats"), Row.BaseHealth > 0 && Row.BaseDamage > 0 && Row.MoveSpeed > 0);
        TestTrue(Name + TEXT(" attack fits a standard room budget"), Row.AttackPoints >= 1 && Row.AttackPoints <= 2);
        auto CheckMove = [&](const FRogueEnemyAttackRowV8& Move)
        {
            TestTrue(Name + TEXT(" has a readable timing window"), Move.Range > 0 && Move.Windup > 0 &&
                Move.HitRecovery > 0 && Move.MissRecovery > 0 && Move.StartPeriod >= Move.Windup + FMath::Max(Move.HitRecovery, Move.MissRecovery));
        };
        CheckMove(Row.NormalAttack);
        if (Row.Type == EFoe::IronRam) CheckMove(Row.RamCharge);
        if (Row.Type == EFoe::Guard || Row.Type == EFoe::IronRam) CheckMove(Row.GuardCleave);
        TSet<int32> Floors;
        for (const auto& Floor : Row.ReferenceFloors)
        {
            TestTrue(Name + TEXT(" has a unique supported floor"), Floor.Floor >= 1 && Floor.Floor <= 3 && !Floors.Contains(Floor.Floor));
            TestTrue(Name + TEXT(" has positive floor vitals"), Floor.Health > 0 && Floor.Damage > 0);
            Floors.Add(Floor.Floor);
        }
    }
    for (int32 Index = 0; Index < Expected; ++Index)
        TestTrue(TEXT("Reflected type has a configured row"), SeenTypes.Contains(EFoe(Types->GetValueByIndex(Index))));

    struct FCase { EFoe Type; int32 Floor; float Health; float Damage; };
    const FCase Cases[] = { {EFoe::Grunt,1,40,2}, {EFoe::Grunt,2,48,2}, {EFoe::Grunt,3,56,3},
        {EFoe::Shooter,1,40,2}, {EFoe::Shooter,2,48,2}, {EFoe::Shooter,3,56,3},
        {EFoe::HoverArcher,2,65,3}, {EFoe::HoverArcher,3,75,3} };
    for (const auto& C : Cases)
    {
        float Health = 0.f, Damage = 0.f;
        TestTrue(TEXT("Reference vitals exist"), RogueEnemyV8::ReferenceVitals(C.Type, C.Floor, Health, Damage));
        TestEqual(TEXT("Reference HP"), Health, C.Health);
        TestEqual(TEXT("Reference damage"), Damage, C.Damage);
    }
    float Health = 14.f, Damage = 1.f;
    TestFalse(TEXT("Local species inherit pressure scaling"), RogueEnemyV8::ReferenceVitals(EFoe::RuinsMite, 2, Health, Damage));
    TestEqual(TEXT("Shooter starts every 1.65 s"), RogueEnemyV8::Attack(EFoe::Shooter).StartPeriod, 1.65f);
    TestEqual(TEXT("Diver commits for .75 s"), RogueEnemyV8::Attack(EFoe::WindDiver).Windup, .75f);
    TestEqual(TEXT("Forge charge warns for .90 s"), RogueEnemyV8::Attack(EFoe::ForgeCharger, true).Windup, .90f);
    TestEqual(TEXT("Iron ram uses its distinct charge"), RogueEnemyV8::Attack(EFoe::IronRam, true).Range, 780.f);
    TestEqual(TEXT("Iron ram preserves the sweep"), RogueEnemyV8::Attack(EFoe::IronRam, false, true).Windup, 1.f);
    TestEqual(TEXT("Third-floor boss has 1500 HP"), RogueEnemyV8::Spec(EFoe::IronRam).BaseHealth, 1500.f);
    TestEqual(TEXT("The core has distinct armor gates"), RogueEnemyV8::Spec(EFoe::ZeroCore).BaseHealth, 2400.f);
    TestEqual(TEXT("Patrol moves at 360 cm/s"), RogueEnemyV8::Spec(EFoe::Grunt).MoveSpeed, 360.f);
    TestEqual(TEXT("Fan volley takes two slots"), RogueEnemyV8::AttackCost(EFoe::TideCaster), 2);
    TestEqual(TEXT("Single shot takes one slot"), RogueEnemyV8::AttackCost(EFoe::Shooter), 1);
    return true;
}

#endif
