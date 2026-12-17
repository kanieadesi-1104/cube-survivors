#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteFrontEnd.h"
#include "RogueliteRegionPlans.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

// -campaignverify -eventaudit is a separate process. Its test credits, forced
// guard deaths and simulated event time never form part of a campaign result.
void ARogueliteCampaignVerification::AuditEvent(FRogueliteRoom& Room)
{
    using S = ERogueEventState;
    using R = ERogueliteRoomState;
    const int32 Kind = Room.EventId;
    if (Kind<0 || SurveyedEvents.Contains(Kind)) return;
    RoomId = Room.Id;
    SurveyedEvents.Add(Kind);
    TArray<uint8> HeroStart;
    {
        FMemoryWriter Save(HeroStart,true);
        Player->SerializeExpedition(Save);
        if (Save.IsError()) { Check(false,TEXT("event fixture backup")); return; }
    }
    const FRogueliteRoom Initial = Room;
    const FVector Site = RogueRegion::ServicePoint(Room);
    auto Reset = [&]()
    {
        if (PC->Page) PC->BackPage();
        Dungeon->ReturnTrialWeapon(*Player);
        if (Dungeon->IsEventRunning()) Dungeon->StopEvent(Room);
        FMemoryReader Load(HeroStart,true);
        Player->SerializeExpedition(Load);
        if (Load.IsError()) Check(false,TEXT("event fixture restore"));
        Room = Initial;
        Dungeon->SetEventMarker(Room);
        Dungeon->bStarted = false;
        Dungeon->CurrentRoomId = 0;
        Dungeon->UpdateDoors();
    };
    auto Begin = [&]()
    {
        Reset();
        Place(Site);
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if (Kind==6) Player->GrantCircuit(0);
        if (Kind==8) Player->GrantRelic(1);
        if (Kind==3 || Kind==7) Player->LoseEventHealth(2.f);
        Player->AddGold(220);
        Dungeon->bStarted = true;
        Dungeon->CurrentRoomId = RoomId;
        Room.bDiscovered = true;
        Dungeon->ActivateRoom(RoomId,Player);
        const bool Opened = Dungeon->TryInteract(Player) && PC->Page && PC->Page->bChoice && PC->IsPaused();
        if (!Opened) Check(false,FString::Printf(TEXT("event=%d missing available choice"),Kind));
        return Opened;
    };
    auto Ended = [&](S Result)
    {
        bool Open = Room.EventState==Result && !Dungeon->IsEventRunning() && Room.State==R::Cleared &&
            Room.PendingEnemies==0 && !Room.bRewardGranted && Room.Enemies.IsEmpty() && Dungeon->IsSafeToSave();
        for (int32 Gate : Room.DoorIds) Open &= !Dungeon->GetDoors()[Gate]->WantsSealed();
        if (PC->Page) PC->BackPage();
        Place(Site);
        const int32 Wallet = Player->GetGold();
        Open &= Dungeon->TryInteract(Player) && PC->Page && PC->Page->Items.Num()==1 && Pick(0) &&
            Wallet==Player->GetGold() && Room.EventState==Result;
        Check(Open,FString::Printf(TEXT("event=%d result=%d no retry, duplicate payment, chest or locked exit"),Kind,int32(Result)));
    };

    if (!Begin()) { Reset(); return; }
    const int32 Balance = Player->GetGold();
    const float Health = Player->GetHealth();
    PC->BackPage();
    Check(PC->IsGameplayInputAllowed() && Room.EventState==S::Available && Player->GetGold()==Balance &&
        Player->GetHealth()==Health,FString::Printf(TEXT("event=%d preview cancelled freely"),Kind));
    if (!Dungeon->TryInteract(Player) || !PC->Page) { Check(false,TEXT("event retry after preview")); Reset(); return; }
    Pick(PC->Page->Items.Num()-1);
    Ended(Kind==0 ? S::Complete : S::Abandoned);

    if (!Begin()) { Reset(); return; }
    if (Kind==0)
    {
        for (int32 I : {0,1})
        {
            const int32 Id = Room.Choices[I];
            const int32 Old = Player->GetWeaponVariant(Id/3);
            Pick(2*I);
            const bool Loan = Dungeon->TrialRoom==Room.Id && Player->GetWeaponVariant(Id/3)==Id%3 && !Dungeon->IsSafeToSave();
            Dungeon->TryInteract(Player);
            Check(Loan && Dungeon->TrialRoom==INDEX_NONE && Player->GetWeaponVariant(Id/3)==Old,
                FString::Printf(TEXT("weapon loan %d returns without losing the previous form"),I));
        }
        Pick(3);
        Ended(S::Complete);
    }
    else if (Kind==3 || Kind==5 || Kind==8)
    {
        for (int32 Option : {0,1})
        {
            if (Option && !Begin()) break;
            Pick(Option);
            if (Kind==3) Check(Option ? Player->GetCircuitRank(Room.Choices[0])==1 : Player->GetHealth()==Health+2,
                TEXT("sluice gives selected healing or circuit"));
            if (Kind==5) Check(Option ? Dungeon->bChartNextStation : Dungeon->Rooms[6].bCharted,
                TEXT("shipping chart marks the selected route"));
            if (Kind==8) Check(Option ? Player->GetGold()==Balance+30 : Player->GetRelicId()==Room.Choices[0],
                TEXT("craft worker honors the relic exchange or cash option"));
            Ended(S::Complete);
        }
    }
    else
    {
        const int32 Start = Kind==4 || Kind==7 ? 1 : 0;
        if (Kind!=1)
        {
            Pick(1-Start);
            if (Kind==4 || Kind==6)
            {
                const int32 Fee = Kind==4 ? 40 : 100;
                PC->BackPage();
                Check(Room.EventState==S::Prize && Player->GetGold()==Balance-Fee && Dungeon->IsSafeToSave(),
                    TEXT("repair paid, prize safely pending after closing selection"));
                Dungeon->TryInteract(Player);
                Pick(0);
                Check(Player->GetGold()==Balance-Fee && (Kind!=6 || Player->GetCircuitRank(0)==2),
                    TEXT("reopening a repair commits the chosen item exactly once"));
            }
            if (Kind==2) Check(Player->GetGold()==Balance+20,TEXT("record keeper pays for directions"));
            if (Kind==7) Check(Player->GetHealth()>Health,TEXT("venting heals instead of starting jets"));
            Ended(S::Complete);
            if (!Begin()) { Reset(); return; }
        }
        Pick(Start);
        bool Sealed = Dungeon->IsEventRunning() && !Dungeon->IsSafeToSave();
        for (int32 Gate : Room.DoorIds) Sealed &= Dungeon->GetDoors()[Gate]->WantsSealed();
        Check(Sealed,TEXT("challenge seals both sides and suppresses unsafe saves"));
        Dungeon->TryInteract(Player);
        Pick(1);
        Ended(S::Abandoned);

        if (Kind==1 && Begin())
        {
            Pick(0);
            Place(Room.Center);
            Dungeon->TickEvent(Room,*Player,.02f);
            Check(Player->GetHealth()==Health-1 && Room.EventState==S::Available && !Dungeon->IsEventRunning(),
                TEXT("bridge fall returns to start for exactly one health"));
            Dungeon->TryInteract(Player);
            Pick(0);
            for (int32 Landing=1; Landing<=4; ++Landing)
            {
                Place(RogueRegion::BridgePoint(Room,Landing));
                Dungeon->TickEvent(Room,*Player,.5f);
            }
            Dungeon->TryInteract(Player);
            Check(Player->GetGold()==Balance+50 && Dungeon->EventStep==3,TEXT("bridge retry records all landings and pays the winch"));
            Ended(S::Complete);
        }
        if (Kind==7 && Begin())
        {
            Pick(Start);
            Place(Room.Center+FVector(1100,0,0));
            Dungeon->TickEvent(Room,*Player,.01f);
            Ended(S::Failed);
            if (Begin())
            {
                Pick(Start);
                int32 Pulses = 0;
                for (int32 I=0; I<80 && Dungeon->IsEventRunning(); ++I)
                {
                    if (Dungeon->bHazardArmed)
                    {
                        const FVector Axis = Dungeon->HazardAxis;
                        Place(Room.Center+FVector(-Axis.Y,Axis.X,0)*610.);
                        ++Pulses;
                    }
                    Dungeon->TickEvent(Room,*Player,.25f);
                }
                Check(Pulses>=4 && Player->GetHealth()==Health && Player->GetGold()==Balance+80 &&
                    Room.EventState==S::Prize,TEXT("20 simulated seconds of jets leave a reachable safe side and grant 80"));
                Pick(0);
                Ended(S::Complete);
            }
        }
        if (Kind==4 && Begin())
        {
            Pick(Start);
            Dungeon->TickEvent(Room,*Player,12.f);
            Place(Room.Center+FVector(400,0,0));
            Dungeon->TickEvent(Room,*Player,9.f);
            Check(Dungeon->HoldTime==12.f,TEXT("salvage stops accumulating outside three metres"));
            Dungeon->TickEvent(Room,*Player,24.f);
            Ended(S::Failed);
        }
        if (Kind==2 || Kind==4 || Kind==6)
        {
            for (int32 Attempt=Kind==2 ? 0 : 1; Attempt<2; ++Attempt)
            {
                if (!Begin() || !Pick(Start)) break;
                for (int32 Gate : Room.DoorIds) Dungeon->GetDoors()[Gate]->SetSealed(true,true);
                Dungeon->DeployRoom(Room);
                const int32 Expected = Kind==2 ? 4 : Kind==4 ? 5 : 3;
                Check(Room.AnnouncedSpawns.Num()==Expected && Room.Enemies.IsEmpty() &&
                    Room.SpawnAt-GetWorld()->GetTimeSeconds()>=.8f,TEXT("event ambush announces its entire fixed group first"));
                Room.SpawnAt = 0; // Skip only the measured warning interval.
                Dungeon->DeployRoom(Room);
                if (Room.Enemies.Num()!=Expected || !Room.Enemies[0].IsValid())
                {
                    Check(false,TEXT("event guard deployment"));
                    break;
                }
                if (Kind==2 && !Attempt)
                {
                    for (int32 Hit=0; Hit<3; ++Hit)
                    {
                        Dungeon->EscortDamagedAt = -1;
                        Dungeon->DamageEscort(Room.Enemies[0].Get());
                        Dungeon->DamageEscort(Room.Enemies[0].Get());
                        Check(Dungeon->EscortHealth==2-Hit,TEXT("one guard impact counts once during the escort grace interval"));
                    }
                    FVector Target;
                    Check(!Dungeon->GetEscortLocation(Target) && Dungeon->IsEventRunning(),TEXT("retreat still requires clearing surviving guards"));
                }
                else if (Kind==2)
                {
                    for (int32 N=0; N<5; ++N)
                    {
                        FVector Target;
                        if (!Dungeon->GetEscortLocation(Target)) break;
                        Place(Target-FVector(0,0,80));
                        Dungeon->TickEvent(Room,*Player,3.25f);
                    }
                    Check(Dungeon->HoldTime==16.f,TEXT("record keeper reaches the end only when accompanied"));
                }
                else if (Kind==4) Dungeon->TickEvent(Room,*Player,25.f);
                for (const auto& Handle : Room.Enemies)
                {
                    if (auto* Enemy = Handle.Get())
                    {
                        Enemy->ArmSpawnProtection(0);
                        Enemy->ReceiveDamage(50000.f,Player);
                    }
                }
                Dungeon->Tick(.48f);
                if (!Attempt) Ended(S::Failed);
                else
                {
                    Check(Room.EventState==S::Prize,TEXT("challenge completion offers the pending prize"));
                    Pick(0);
                    Ended(S::Complete);
                }
            }
        }
    }
    Reset();
    UE_LOG(LogTemp,Display,TEXT("EVENT_VERIFY id=%d floor=%d room=%d seed=%d"),Kind,Floor,RoomId,Dungeon->RunSeed);
}

void ARogueliteCampaignVerification::AuditTrading()
{
    if (Stations>=Floor) return;
    RoomId = 7;
    TArray<uint8> Before;
    {
        FMemoryWriter Backup(Before,true);
        Player->SerializeExpedition(Backup);
        if (Backup.IsError()) { Check(false,TEXT("station player backup")); return; }
    }
    Player->GrantCircuit(0,2);
    Player->GrantCircuit(4,2);
    Place(RogueRegion::ServicePoint(Dungeon->Rooms[RoomId]));
    Dungeon->bStarted = true;
    Dungeon->CurrentRoomId = RoomId;
    Dungeon->Rooms[RoomId].bDiscovered = true;
    Dungeon->ActivateRoom(RoomId,Player);
    Player->BuyHealing(10.f);
    Player->LoseEventHealth(4);
    const int32 Wallet = Player->GetGold();
    const float Wounded = Player->GetHealth();
    if (Wallet==0)
    {
        Dungeon->TryInteract(Player);
        Pick(1);
        Check(!Selectable(0) && !Selectable(1) && !Selectable(2) && !Selectable(3),TEXT("shop disables every unaffordable purchase"));
        PC->BackPage();
    }
    Player->AddGold(600);
    Dungeon->TryInteract(Player);
    Pick(0);
    Check(!Selectable(0) && Player->GetHealth()==Wounded+2,TEXT("free medicine restores two once"));
    Pick(1);
    Pick(0);
    Check(!Selectable(0) && Player->GetHealth()==Player->GetMaxHealth() && Player->GetGold()==Wallet+540,
        TEXT("paid treatment costs exactly 60 and caps healing"));
    const int32 Circuit = Dungeon->Station.Circuit, Original = Dungeon->Station.Weapon;
    Pick(1);
    Check(Player->GetGold()==Wallet+480 && !Selectable(1) && Player->GetCircuitRank(Circuit)==1,
        TEXT("merchant equips the displayed rank I circuit for 60"));
    Pick(3);
    const int32 NextWeapon = Dungeon->Station.Weapon;
    Check(Player->GetGold()==Wallet+450 && !Selectable(1) && !Selectable(3) && NextWeapon!=Original &&
        Dungeon->Station.Circuit==Circuit,TEXT("refresh replaces only the unsold entry"));
    Pick(2);
    Check(!Selectable(2) && Player->GetWeaponVariant(NextWeapon/3)==NextWeapon%3 &&
        Player->GetGold()==Wallet+360,TEXT("purchased refreshed variant for 90"));
    Pick(4);
    Pick(3);
    const int32 First = Player->GetCircuitId(0), Second = Player->GetCircuitId(1);
    Pick(0);
    Check(Player->GetCircuitId(1)==First && Player->GetCircuitId(0)==Second,TEXT("station swaps two equipped circuits"));
    Pick(3);
    if (Floor>=2)
    {
        Pick(4);
        Pick(0);
        Check(!Selectable(0) && Player->GetCombinationId()==0 && Player->GetGold()==Wallet+180,
            TEXT("two grade II circuits form one steam circuit at the second and third stations"));
    }
    PC->BackPage();
    const int32 Left = Player->GetGold();
    TArray<uint8> Snapshot;
    {
        FMemoryWriter Save(Snapshot,true);
        Player->SerializeExpedition(Save);
        Dungeon->SerializeExpedition(Save);
        if (Save.IsError()) Check(false,TEXT("station checkpoint"));
    }
    Dungeon->Station = {};
    Player->SpendGold(Left);
    {
        FMemoryReader Load(Snapshot,true);
        Player->SerializeExpedition(Load);
        Dungeon->SerializeExpedition(Load);
        const bool Restored = Load.AtEnd() && !Load.IsError() && Dungeon->IsSafeToSave() &&
            Player->GetGold()==Left && Player->GetCircuitRank(Circuit)==1 && Player->GetWeaponVariant(NextWeapon/3)==NextWeapon%3;
        Check(Restored,TEXT("station round-trip restores wallet, circuit, weapon, used stock and region"));
        if (Restored)
        {
            Player->LoseEventHealth(1);
            Dungeon->TryInteract(Player);
            const bool FreeGone = !Selectable(0);
            Pick(1);
            for (int32 I=0; I<4; ++I) PC->AcceptPage(I);
            Check(FreeGone && !Selectable(0) && !Selectable(1) && !Selectable(2) && !Selectable(3) &&
                Player->GetGold()==Left && Player->GetHealth()<Player->GetMaxHealth(),
                TEXT("restored station prevents duplicate healing, refresh, weapon and circuit purchases"));
            PC->BackPage();
        }
    }
    Dungeon->bStarted=false;
    FMemoryReader Restore(Before,true);
    Player->SerializeExpedition(Restore);
    Check(Restore.AtEnd() && !Restore.IsError(),TEXT("station fixture restored the player"));
    ++Stations;
}
