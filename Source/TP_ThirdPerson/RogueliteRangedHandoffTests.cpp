#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Components/BoxComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueV8RangedHandoffTest, "Roguelite.V8.RangedHandoff",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueV8RangedHandoffTest::RunTest(const FString& Parameters)
{
    if (!RogueV8::UseBehavior()) { AddInfo(TEXT("Ranged handoff applies to profiles A and B")); return true; }
    FTestWorldWrapper Fixture;
    if (!Fixture.CreateTestWorld(EWorldType::Game)) { Fixture.ForwardErrorMessages(this); return false; }
    UWorld* World = Fixture.GetTestWorld();
    World->GetWorldSettings()->DefaultGameMode = ARogueliteGameMode::StaticClass();
    World->SetGameMode(FURL());
    auto* Mode = World->GetAuthGameMode<ARogueliteGameMode>();
    auto* Dungeon = World->SpawnActor<ARogueliteDungeon>();
    auto* Player = World->SpawnActor<ARoguelitePlayerCharacter>(FVector(0,0,90), FRotator::ZeroRotator);
    auto* Controller = World->SpawnActor<APlayerController>();
    if (!Mode || !Dungeon || !Player || !Controller) { AddError(TEXT("Missing handoff fixture actors")); return false; }
    World->AddController(Controller);
    Controller->Possess(Player);
    if (!TestTrue(TEXT("Actors see the same target as normal AI"), UGameplayStatics::GetPlayerCharacter(World,0) == Player)) return false;
    Mode->bDungeonMode = true;
    Mode->Dungeon = Dungeon;
    Dungeon->Mode = Mode;
    Dungeon->Rooms.SetNum(2);
    Dungeon->ActiveRoomId = 1;
    auto& Room = Dungeon->Rooms[1];
    Room.Id = 1;
    Room.State = ERogueliteRoomState::Combat;
    constexpr float Dt = 1.f / 60.f;
    TGuardValue<uint64> RestoreFrame(GFrameCounter, GFrameCounter);
    auto AdvanceFrame = [&]()
    {
        ++GFrameCounter;
        World->TimeSeconds += Dt;
        World->DeltaTimeSeconds = Dt;
        World->GetTimerManager().Tick(Dt);
    };
    enum class ECase { Normal, NoRequest, Death, Wall, Teaching };
    for (auto Scenario : {ECase::Normal, ECase::NoRequest, ECase::Death, ECase::Wall, ECase::Teaching})
    {
        Room.Enemies.Reset();
        Room.WaveNumber = Scenario == ECase::Teaching ? 2 : 3;
        Dungeon->bDiveTutorialShown = false;
        Dungeon->BeginPressureSample(Room, Player);
        Dungeon->Pressure.Start = World->TimeSeconds;
        auto* Shooter = World->SpawnActor<ARogueliteEnemy>(FVector(-650,0,70), FRotator::ZeroRotator);
        auto* Diver = World->SpawnActor<ARogueliteEnemy>(FVector(0,-300,263), FRotator::ZeroRotator);
        if (!Shooter || !Diver) { AddError(TEXT("Could not spawn the contested pair")); return false; }
        Shooter->Configure(ERogueliteEnemyType::Shooter,1.f,1);
        Diver->Configure(ERogueliteEnemyType::WindDiver,1.f,1);
        Room.Enemies.Add(Shooter);
        Room.Enemies.Add(Diver);
        // Fire a real earlier shot, just as the 701 survivor had done before the diver arrived.
        Shooter->Tick(Dt);
        for (int32 N=0; N<13; ++N) AdvanceFrame();
        Shooter->Tick(Dt);
        for (int32 N = 0; N < 89; ++N) AdvanceFrame();
        const double T0 = World->TimeSeconds;
        const double ReadyAt = Shooter->NextAttackTime;
        double NextShot=0;
        float ShotWarning=0;
        if (!TestTrue(TEXT("First real volley released"), Shooter->bReleaseRecorded)
            || !TestTrue(TEXT("Active shooter has true line of sight and a forecastable repeat shot"),
                Shooter->GetNextShortShot(NextShot, ShotWarning))
            || !TestTrue(TEXT("Second volley ready exactly ten simulation frames later"), FMath::Abs(ReadyAt-T0-10*Dt)<.001))
            return false;
        Diver->AirPhaseEnd = float(T0);
        Diver->FlightFloor = 0;
        AActor* Occluder = nullptr;
        double ShotStart=-1, DiveStart=-1, ShotRelease=-1, DiveRelease=-1;
        bool bLegallyAllocated=true, bTaught=false;
        for (int32 Frame=0; Frame<150; ++Frame)
        {
            const double Now=World->TimeSeconds;
            if (Frame==3 && Scenario==ECase::Death) Shooter->ReceiveDamage(1000.f, Player);
            if (Frame==3 && Scenario==ECase::Wall)
            {
                Occluder=World->SpawnActor<AActor>();
                auto* Box=NewObject<UBoxComponent>(Occluder);
                Occluder->SetRootComponent(Box);
                Occluder->AddInstanceComponent(Box);
                Box->InitBoxExtent(FVector(35,100,150));
                Box->SetCollisionProfileName(TEXT("BlockAll"));
                Box->RegisterComponent();
                Occluder->SetActorLocation(FVector(-325,0,90));
            }
            // Exercise both normal combat entry points and the true timer/impact release callbacks.
            // Stop requesting a second attack once this actor has received its first contested grant.
            if (DiveRelease<0) Diver->TickFlight(Dt,*Player);
            if (Scenario!=ECase::NoRequest && Shooter->IsAlive() && ShotStart<0)
                Shooter->TickGroundCombat(Dt,*Player);
            int32 Spent=0, Ranged=0;
            for (const auto& Slot : Dungeon->AttackReservations)
            {
                if (Slot.Enemy==Shooter && Shooter->AttackStarted>=T0 && ShotStart<0) ShotStart=Shooter->AttackStarted;
                if (Slot.Enemy==Diver && DiveStart<0) DiveStart=Diver->AttackStarted;
                if (Slot.Enemy==Diver && Slot.bExclusive) bTaught=true;
                if (Slot.bReleased)
                {
                    if (Slot.Enemy==Shooter && Slot.ReleaseAt>T0) ShotRelease=Slot.ReleaseAt;
                    if (Slot.Enemy==Diver) DiveRelease=Slot.ReleaseAt;
                    if (Now>=Slot.ExpiresAt) continue;
                }
                Spent+=Slot.Cost;
                Ranged+=Slot.bRanged;
            }
            bLegallyAllocated &= Spent<=3 && Ranged<=1;
            if (DiveRelease>=0 && (Scenario!=ECase::Normal || ShotRelease>=0)) break;
            AdvanceFrame();
        }
        const FString Label=FString::Printf(TEXT("scenario %d"),int32(Scenario));
        TestTrue(Label+TEXT(" keeps budget 3 and one ranged/air reservation"),bLegallyAllocated);
        TestTrue(Label+TEXT(" dive uses full warning and descent"), DiveStart>=T0-.001 && DiveRelease-DiveStart>=1.21-.001);
        if (Scenario==ECase::Normal)
        {
            TestTrue(TEXT("Both actual grants wait at most one second"),ShotStart>=ReadyAt-.001 && ShotStart-ReadyAt<=1 && DiveStart-T0<=1);
            TestTrue(TEXT("Real shot precedes the competing dive; releases separated by at least .18s"),
                ShotRelease>=ShotStart+.55-.001 && DiveStart>=ShotRelease && DiveRelease-ShotRelease>=.18);
        }
        else if (Scenario==ECase::Teaching)
            TestTrue(TEXT("Teaching dive starts immediately and is exclusive"), bTaught && DiveStart-T0<Dt);
        else
            TestTrue(Label+TEXT(" failed handoff relinquishes opportunity within .25s"),
                DiveStart-T0>=2*Dt-.001 && DiveStart-T0<=.25 && ShotStart<0);
        AddInfo(FString::Printf(TEXT("handoff case=%d shot_wait=%.3f dive_wait=%.3f shot_release=%.3f dive_release=%.3f"),
            int32(Scenario),ShotStart<0?-1.:ShotStart-ReadyAt,DiveStart-T0,ShotRelease<0?-1.:ShotRelease-T0,DiveRelease-T0));
        Dungeon->CancelEnemyAttack(Shooter);
        Dungeon->CancelEnemyAttack(Diver);
        if (Occluder) Occluder->Destroy();
        Shooter->Destroy();
        Diver->Destroy();
        AdvanceFrame();
    }
    return true;
}
#endif
