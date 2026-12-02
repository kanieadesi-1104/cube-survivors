#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteDungeon.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteMVP.h"
#include "Engine/World.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueV8RoomPressureTest, "Roguelite.V8.RoomPressure",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueV8RoomPressureTest::RunTest(const FString& Parameters)
{
    FTestWorldWrapper Fixture;
    if (!Fixture.CreateTestWorld(EWorldType::Game))
    {
        Fixture.ForwardErrorMessages(this);
        return false;
    }
    UWorld* World = Fixture.GetTestWorld();
    auto* Dungeon = World->SpawnActor<ARogueliteDungeon>();
    if (!TestNotNull(TEXT("Room scheduler"), Dungeon)) return false;
    Dungeon->Rooms.SetNum(2);
    Dungeon->ActiveRoomId = 1;
    FRogueliteRoom& Room = Dungeon->Rooms[1];
    Room.Id = 1;
    Room.WaveNumber = 1;
    Room.EnemyCount = 14;
    Room.State = ERogueliteRoomState::Combat;
    auto Spawn = [&](ERogueliteEnemyType Type) -> ARogueliteEnemy*
    {
        const FVector At(300 * Room.Enemies.Num(), 0, 120);
        auto* Foe = World->SpawnActor<ARogueliteEnemy>(At, FRotator::ZeroRotator);
        if (!Foe) return nullptr;
        Foe->Configure(Type, 1);
        Room.Enemies.Add(Foe);
        return Foe;
    };
    auto* First = Spawn(ERogueliteEnemyType::Grunt);
    auto* Second = Spawn(ERogueliteEnemyType::Grunt);
    auto* Heavy = Spawn(ERogueliteEnemyType::Bulwark);
    auto* Shooter = Spawn(ERogueliteEnemyType::Shooter);
    auto* Diver = Spawn(ERogueliteEnemyType::WindDiver);
    if (!First || !Second || !Heavy || !Shooter || !Diver) { AddError(TEXT("Missing fixture enemy")); return false; }
    auto Request = [&](ARogueliteEnemy* Foe, float Delay) { return Dungeon->TryStartEnemyAttack(Foe, Delay, .15f); };
    if (!RogueV8::UseBehavior())
    {
        TestEqual(TEXT("Legacy fields the entire formation"), Dungeon->LivingEnemyLimit(Room), 14);
        TestTrue(TEXT("Legacy retains simultaneous starts"), Request(First, .4f) && Request(Second, .4f));
        return true;
    }
    TestEqual(TEXT("Opening living cap"), Dungeon->LivingEnemyLimit(Room), 6);
    TestTrue(TEXT("First melee starts"), Request(First, .4f));
    TestFalse(TEXT("Same predicted release is refused"), Request(Second, .4f));
    TestTrue(TEXT("Second melee can reserve a staggered release"), Request(Second, .9f));
    TestFalse(TEXT("Heavy cannot exceed opening budget"), Request(Heavy, .65f));
    Dungeon->CancelEnemyAttack(First);
    Dungeon->CancelEnemyAttack(Second);
    TestFalse(TEXT("Earlier legal waiter has priority"), Request(First, .4f));
    TestTrue(TEXT("Waiting heavy receives released capacity"), Request(Heavy, .65f));
    Dungeon->CancelEnemyAttack(Heavy);
    Dungeon->CancelEnemyAttack(First);
    Room.WaveNumber = 2;
    TestEqual(TEXT("First-floor mixed cap"), Dungeon->LivingEnemyLimit(Room), 9);
    TestTrue(TEXT("First teaching dive receives exclusive reservation"), Request(Diver, 1.21f));
    TestFalse(TEXT("Teaching dive blocks another warning"), Request(First, .3f));
    Dungeon->CancelEnemyAttack(Diver);
    TestTrue(TEXT("Canceling the teaching dive unblocks the next attacker"), Request(First, .3f));
    Dungeon->CancelEnemyAttack(First);
    TestTrue(TEXT("Later single shot receives a normal slot"), Request(Shooter, .5f));
    TestFalse(TEXT("First floor only permits one ranged or flying reservation"), Request(Diver, 1.21f));
    Dungeon->FloorNumber = 2;
    TestEqual(TEXT("Second-floor living cap"), Dungeon->LivingEnemyLimit(Room), 10);
    TestTrue(TEXT("Second floor permits two ranged or flying reservations"), Request(Diver, 1.21f));
    World->TimeSeconds += .50;
    Dungeon->RecordEnemyRelease(Shooter);
    Dungeon->CancelEnemyAttack(Diver);
    TestFalse(TEXT("Actual release spacing survives other cancellations"), Request(Heavy, .1f));
    World->TimeSeconds += .4;
    TestTrue(TEXT("Released attack is reclaimed after active segment"), Request(Heavy, .4f));
    Dungeon->FloorNumber = 3;
    TestEqual(TEXT("Third-floor living cap"), Dungeon->LivingEnemyLimit(Room), 11);
    Room.State = ERogueliteRoomState::Opening;
    TestFalse(TEXT("Closed encounter never admits a fresh attack"), Request(Second, .9f));
    return true;
}
#endif
