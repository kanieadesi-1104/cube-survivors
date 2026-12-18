#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteFrontEnd.h"
#include "RogueliteRegionPlans.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace
{
    bool KeeperAtExit(const FRogueliteRoom& Room)
    {
        const FVector End = Room.Center+FVector(850,0,0);
        return Room.EventState == ERogueEventState::Prize &&
            FVector::Dist2D(RogueRegion::ServicePoint(Room),End)<1. &&
            Room.EventActor.IsValid() && !Room.EventActor->IsHidden() &&
            FVector::Dist2D(Room.EventActor->GetActorLocation(),End)<1. &&
            Room.EventMarker.IsValid() && !Room.EventMarker->IsHidden() &&
            FVector::Dist2D(Room.EventMarker->GetActorLocation(),End)<1.;
    }

    bool GuideShowsHealth(const FRogueliteRoom& Room,int32 Health)
    {
        if (!Room.EventActor.IsValid() || Room.EventActor->IsHidden()!=(Health==0)) return false;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Room.EventActor.Get());
        int32 Signals=0;
        for (const auto* Group : Groups)
            for (int32 K=1; K<=3; ++K)
                if (Group->ComponentHasTag(FName(*FString::Printf(TEXT("EscortShield%d"),K))))
                {
                    if (Group->IsVisible()!=(K<=Health) || Group->GetInstanceCount()<2 ||
                        Group->GetCollisionEnabled()!=ECollisionEnabled::NoCollision || Group->CanEverAffectNavigation()) return false;
                    ++Signals;
                }
        return Signals==3;
    }

    // A restored shop and a revisited trial rack each own exactly one practice
    // target. A target in a different room must never attract the player's aim.
    bool CheckPracticeTarget(ARoguelitePlayerCharacter& Hero,const FRogueliteRoom& Room)
    {
        ARogueliteEnemy* Target = nullptr;
        for (TActorIterator<ARogueliteEnemy> It(Hero.GetWorld()); It; ++It)
        {
            if (!It->IsTrainingDummy()) continue;
            const FVector Local = It->GetActorLocation()-Room.Center;
            const bool Here = FMath::Abs(Local.X)<Room.HalfExtent.X && FMath::Abs(Local.Y)<Room.HalfExtent.Y;
            if (Here!=Hero.IsValidCombatEnemy(*It)) return false;
            if (!Here) continue;
            if (Target) return false;
            Target = *It;
        }
        if (!Target || !Target->CanTakeCombatHit()) return false;
        const int32 Balance = Hero.GetGold(), XP = Hero.GetExperience(), Level = Hero.GetLevel();
        Target->ReceiveDamage(Hero.GetWeaponDamage(),&Hero);
        return Target->IsAlive() && Target->GetHealth()==Target->GetMaxHealth() &&
            Hero.GetStatusMessage().Contains(TEXT("练习命中")) && Hero.GetGold()==Balance &&
            Hero.GetExperience()==XP && Hero.GetLevel()==Level;
    }
}

bool ARogueliteCampaignVerification::JumpBridge(FRogueliteRoom& Room, int32 Landing, bool bMiss)
{
    // Pick the launch speed, then let the actual possessed capsule jump and
    // fall. Do not reposition the character between takeoff and touchdown.
    constexpr float Dt = 1.f/60.f;
    auto* Movement = Player->GetCharacterMovement();
    Movement->StopMovementImmediately();
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
    if (!Movement->CurrentFloor.IsWalkableFloor()) return false;
    Movement->AdjustFloorHeight();
    const FVector Goal = RogueRegion::BridgePoint(Room,Landing);
    const FVector Start = Player->GetActorLocation();
    const double Gravity = -Movement->GetGravityZ();
    const double Launch = Movement->JumpZVelocity;
    const double Delta = Goal.Z-RogueRegion::BridgePoint(Room,Landing-1).Z;
    if (Gravity<=0 || Launch*Launch<=2*Gravity*Delta) return false;
    const double T = (Launch+FMath::Sqrt(Launch*Launch-2*Gravity*Delta))/Gravity;
    const FVector Horizontal = (Goal-Start).GetSafeNormal2D() * (FVector::Dist2D(Goal,Start)/T);
    if (Horizontal.Size2D() > Movement->GetMaxSpeed()) return false;
    Movement->Velocity = Horizontal * (bMiss ? .5 : 1.);
    if (!Movement->DoJump(false,Dt)) return false;
    float Flight = 0;
    while (Movement->IsFalling() && Dungeon->IsEventRunning() && Flight < 3)
    {
        Movement->StartNewPhysics(Dt,0);
        Dungeon->TickEvent(Room,*Player,Dt);
        Flight += Dt;
    }
    Movement->StopMovementImmediately();
    const double Miss = FVector::Dist2D(Player->GetActorLocation(),Goal);
    UE_LOG(LogTemp, Display, TEXT("EVENT_VERIFY jump=%d short=%d flight=%.2f speed=%.1f miss=%.1f"),
        Landing,bMiss,Flight,Horizontal.Size2D()*(bMiss ? .5 : 1.),Miss);
    const int32 Next=bMiss ? 0 : FMath::Min(4,Landing+1);
    if (!Room.EventMarker.IsValid() || Room.EventMarker->IsHidden() ||
        FVector::Dist2D(Room.EventMarker->GetActorLocation(),RogueRegion::BridgePoint(Room,Next))>1.) return false;
    if (bMiss) return !Dungeon->IsEventRunning() && Room.EventState==ERogueEventState::Available && Flight>1.f;
    return Flight>1.f && Movement->IsMovingOnGround() && Miss<100 &&
        Dungeon->IsEventRunning() && Dungeon->EventStep==FMath::Min(3,Landing);
}

void ARogueliteCampaignVerification::AuditPrizeReloads()
{
    if (PrizeChecks.IsEmpty()) return;
    TArray<uint8> Original;
    {
        FMemoryWriter Save(Original,true);
        Player->SerializeExpedition(Save);
        if (Save.IsError()) { Check(false,TEXT("prize verification player backup")); return; }
    }
    for (auto& Pending : PrizeChecks)
    {
        RoomId = Pending.Room;
        // Replacing a map invalidates every FRogueliteRoom reference. Only
        // restore here, outside AuditEvent's room enumeration.
        auto Reload = [&](TArray<uint8>& Bytes)
        {
            if (PC->Page) PC->BackPage();
            FMemoryReader Load(Bytes,true);
            Player->SerializeExpedition(Load);
            if (!Load.IsError()) Dungeon->SerializeExpedition(Load);
            if (!Load.AtEnd() || Load.IsError() || !Dungeon->Rooms.IsValidIndex(RoomId)) return false;
            Player->SetActorLocation(Pending.Position,false,nullptr,ETeleportType::TeleportPhysics);
            if (!Dungeon->IsSafeToSave()) return false;
            if (Pending.Event==2 && Dungeon->Rooms[RoomId].EventState==ERogueEventState::Prize)
            {
                // Reload precisely where we finished walking, before any
                // verification helper has a chance to move us to the marker.
                if (!KeeperAtExit(Dungeon->Rooms[RoomId]) || Dungeon->GetInteractionHint().IsEmpty()) return false;
            }
            // The valve can finish across the arena, away from the service marker.
            Place(RogueRegion::ServicePoint(Dungeon->Rooms[RoomId]));
            return Dungeon->IsSafeToSave() && Dungeon->Rooms[RoomId].EventId==Pending.Event &&
                Player->GetGold()==Pending.Gold;
        };
        const bool Restored = Reload(Pending.Bytes) &&
            Dungeon->Rooms[RoomId].EventState==ERogueEventState::Prize &&
            (Pending.Event==6 || Dungeon->Rooms[RoomId].Choices[0]==Pending.Item);
        Check(Restored,FString::Printf(TEXT("event=%d pending prize and payment restored"),Pending.Event));
        if (!Restored || !Dungeon->TryInteract(Player)) continue;
        const auto ExpectedIcon = Pending.Event==4 ? ESurveyEmblem::Weapon :
            Pending.Event==7 ? ESurveyEmblem::Relic : ESurveyEmblem::Circuit;
        const int32 ExpectedMotif = Pending.Event==4 ? Pending.Item/3 : Pending.Item;
        const int32 ExpectedRank = Pending.Event==4 ? Pending.Item%3 : Pending.Event==2 ? 1 : Pending.Event==6 ? 2 : 0;
        Check(Selectable(0) && PC->Page->Items[0].Emblem==ExpectedIcon &&
            PC->Page->Items[0].Motif==ExpectedMotif && PC->Page->Items[0].Rank==ExpectedRank,
            FString::Printf(TEXT("event=%d restored card depicts the pending item and rank"),Pending.Event));
        if (!Pick(0)) continue;
        auto HasItem = [&]()
        {
            if (Pending.Event==2) return Player->GetCircuitRank(Pending.Item)==1;
            return Pending.Event==4 ? Player->GetWeaponVariant(Pending.Item/3)==Pending.Item%3 :
                Pending.Event==6 ? Player->GetCircuitRank(Pending.Item)==2 : Player->GetRelicId()==Pending.Item;
        };
        if (!HasItem() || Dungeon->Rooms[RoomId].EventState!=ERogueEventState::Complete) continue;
        TArray<uint8> Claimed;
        {
            FMemoryWriter Save(Claimed,true);
            Player->SerializeExpedition(Save);
            Dungeon->SerializeExpedition(Save);
            if (Save.IsError()) { Check(false,TEXT("completed event serialization")); continue; }
        }
        const bool Once = Reload(Claimed) && Dungeon->Rooms[RoomId].EventState==ERogueEventState::Complete &&
            Dungeon->TryInteract(Player) && PC->Page && PC->Page->Items.Num()==1 && Pick(0) &&
            Player->GetGold()==Pending.Gold && HasItem();
        Check(Once,FString::Printf(TEXT("event=%d reloaded receipt keeps one item and one charge"),Pending.Event));
        VerifiedPrizes += Once;
    }
    if (PC->Page) PC->BackPage();
    Dungeon->bStarted=false;
    FMemoryReader Restore(Original,true);
    Player->SerializeExpedition(Restore);
    Check(!Restore.IsError() && Restore.AtEnd(),TEXT("prize verification restored original loadout"));
    PrizeChecks.Reset();
}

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
    auto SnapshotPrize = [&]()
    {
        if (Room.EventState!=S::Prize || !Dungeon->IsSafeToSave()) return;
        auto& Entry = PrizeChecks.AddDefaulted_GetRef();
        Entry.Room = Room.Id;
        Entry.Event = Kind;
        Entry.Gold = Player->GetGold();
        Entry.Position = Player->GetActorLocation();
        Entry.Item = Kind==6 ? 0 : Room.Choices[0];
        FMemoryWriter Save(Entry.Bytes,true);
        Player->SerializeExpedition(Save);
        Dungeon->SerializeExpedition(Save);
        Check(!Save.IsError(),TEXT("prize checkpoint serialized before selection"));
    };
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
    auto Begin = [&](bool bPrepared=true)
    {
        Reset();
        Place(Site);
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if (Kind==6 && bPrepared) Player->GrantCircuit(0);
        if (Kind==8 && bPrepared) Player->GrantRelic(1);
        if (Kind==3 || Kind==7) Player->LoseEventHealth(2.f);
        if (bPrepared) Player->AddGold(220);
        else if (Player->GetGold()>0) Player->SpendGold(Player->GetGold());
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
        Place(RogueRegion::ServicePoint(Room));
        const int32 Wallet = Player->GetGold();
        const bool Chart=Kind==5 && Result==S::Complete && Room.ResultIndex==1;
        Open &= Dungeon->TryInteract(Player) && PC->Page && PC->Page->Items.Num()==(Chart ? 5 : 1);
        if (Chart && Open)
        {
            const int32 Held=Player->GetRelicId();
            for (int32 I=1; I<5 && Open; ++I)
            {
                const auto& Preview=PC->Page->Items[I];
                Open &= !Preview.bEnabled && Preview.Motif==3+I && Preview.Emblem==ESurveyEmblem::Relic &&
                    Preview.Title==Player->RelicLabel(3+I) && Preview.Detail==Player->RelicDescription(3+I);
                PC->AcceptPage(I);
                Open &= PC->Page.IsValid() && Player->GetRelicId()==Held;
            }
            Check(Open,TEXT("shipping chart lists all four real tidal relic effects without granting an item"));
        }
        Open &= PC->Page && Pick(0) && Wallet==Player->GetGold() && Room.EventState==Result;
        Check(Open,FString::Printf(TEXT("event=%d result=%d no retry, duplicate payment, chest or locked exit"),Kind,int32(Result)));
    };

    if ((Kind==4 || Kind==6 || Kind==8) && Begin(false))
    {
        const int32 Disabled = Kind==6 ? 1 : 0;
        const bool Ineligible = !Selectable(Disabled);
        PC->AcceptPage(Disabled);
        Check(Ineligible && PC->Page && Room.EventState==S::Available && Player->GetGold()==0 &&
            (Kind==6 ? !Selectable(0) : Selectable(1)),
            FString::Printf(TEXT("event=%d missing money, material or relic refuses the exchange without closing the menu"),Kind));
        PC->BackPage();
        if (Kind==6)
        {
            Player->AddGold(100);
            Check(Dungeon->TryInteract(Player) && PC->Page && !Selectable(0) && !Selectable(1),
                TEXT("a funded forge without grade I circuits refuses both routes"));
            PC->AcceptPage(1);
            Check(Player->GetGold()==100 && Room.EventState==S::Available && PC->Page,
                TEXT("the unavailable forge never takes the 100 gold"));
            PC->BackPage();
        }
    }
    if (!Begin()) { Reset(); return; }
    const int32 Balance = Player->GetGold();
    const float Health = Player->GetHealth();
    PC->BackPage();
    Check(PC->IsGameplayInputAllowed() && Room.EventState==S::Available && Player->GetGold()==Balance &&
        Player->GetHealth()==Health,FString::Printf(TEXT("event=%d preview cancelled freely"),Kind));
    if (Kind==3)
    {
        for (int32 Side : {-1,1})
        {
            Place(Site+FVector(16,Side*431,10));
            const bool ByWheel = !Dungeon->GetInteractionHint().IsEmpty() &&
                Dungeon->TryInteract(Player) && PC->Page && Selectable(0) && Selectable(1);
            if (PC->Page) PC->BackPage();
            Check(ByWheel && Player->GetHealth()==Health && Player->GetGold()==Balance &&
                Room.EventState==S::Available,TEXT("both sluice wheels allow a free comparison from the bank"));
        }
        Place(Site);
    }
    if (!Dungeon->TryInteract(Player) || !PC->Page) { Check(false,TEXT("event retry after preview")); Reset(); return; }
    Pick(PC->Page->Items.Num()-1);
    const bool Retained=PC->Page && PC->Page->Items.Num()==2 && PC->Page->Focus==0 && Pick(0) &&
        !PC->Page && Room.EventState==S::Available && Player->GetGold()==Balance && Player->GetHealth()==Health;
    Check(Retained,FString::Printf(TEXT("event=%d decline confirmation defaults to an unspent return visit"),Kind));
    if (!Retained || !Dungeon->TryInteract(Player) || !PC->Page) { Reset(); return; }
    Pick(PC->Page->Items.Num()-1);
    Pick(1);
    Ended(Kind==0 ? S::Complete : S::Abandoned);

    if (!Begin()) { Reset(); return; }
    if (Kind==0)
    {
        int32 Racks=0, VisibleRacks=0, Matching=0;
        if (Room.EventActor.IsValid())
        {
            TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Room.EventActor.Get());
            for (const auto* Group : Groups)
            {
                const bool Rifle=Group->ComponentHasTag(TEXT("TrialRifles"));
                if (!Rifle && !Group->ComponentHasTag(TEXT("TrialBlades"))) continue;
                ++Racks;
                if (!Group->IsVisible()) continue;
                ++VisibleRacks;
                Matching+=Rifle==(Player->GetRole()==ERogueliteRole::Gunner) &&
                    Rifle==(Room.Choices[0]>=9) && Rifle==(Room.Choices[1]>=9);
            }
        }
        Check(Racks==2 && VisibleRacks==1 && Matching==1,TEXT("rack displays the two offers for the chosen profession"));
        for (int32 I : {0,1})
        {
            const int32 Id = Room.Choices[I];
            const int32 Old = Player->GetWeaponVariant(Id/3);
            Pick(2*I);
            const bool Loan = Dungeon->TrialRoom==Room.Id && Player->GetWeaponVariant(Id/3)==Id%3 && !Dungeon->IsSafeToSave();
            Check(Dungeon->CanPlayerAttack() && CheckPracticeTarget(*Player,Room),
                TEXT("each loan exposes one local practice target, hit feedback and no rewards"));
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
                SnapshotPrize();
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
        if (PC->Page && GetWorld()->IsPaused())
        {
            // Drive the same paused tick as the menu. A large supplied delta
            // must never advance a challenge or the hazard's impact phase.
            const float Elapsed=Dungeon->EventTime, Held=Dungeon->HoldTime, WarningAge=Dungeon->HazardClock;
            const float PropTime=Dungeon->SceneryClock, DetailTime=Dungeon->RegionAmbientClock;
            const FVector At=Player->GetActorLocation();
            const int32 Pending=Room.PendingEnemies;
            const TGuardValue<float> EnableMotion(PC->Controls.Shake,1.f);
            const TGuardValue<bool> NormalFlash(PC->Controls.bLowFlash,false);
            Dungeon->Tick(3.f);
            const float Animated=Dungeon->RegionAmbientClock;
            PC->Controls.bLowFlash=true;
            Dungeon->Tick(4.f);
            Check(Dungeon->IsEventRunning() && Elapsed==Dungeon->EventTime && Held==Dungeon->HoldTime &&
                WarningAge==Dungeon->HazardClock && PropTime==Dungeon->SceneryClock &&
                At.Equals(Player->GetActorLocation()) && Room.PendingEnemies==Pending &&
                (Dungeon->bSceneryDetailed ? Animated>DetailTime : Animated==DetailTime) &&
                Animated==Dungeon->RegionAmbientClock,
                FString::Printf(TEXT("event=%d pause freezes challenge and devices, reduced motion freezes scenery"),Kind));
        }
        else Check(false,TEXT("challenge exit confirmation must pause the game world"));
        Pick(1);
        Ended(S::Abandoned);

        if (Kind==1 && Begin())
        {
            Pick(0);
            Dungeon->TickEvent(Room,*Player,30.01f);
            Dungeon->Tick(.1f);
            Check(Player->GetHealth()==Health-1 && Room.EventState==S::Available && !Dungeon->IsEventRunning() &&
                Dungeon->IsNearService(Room,Player->GetActorLocation()) && Dungeon->IsSafeToSave() &&
                Player->GetGold()==Balance,TEXT("bridge timeout removes one heart and returns to the safe retry point"));
        }
        if (Kind==1 && Begin())
        {
            Pick(0);
            Check(JumpBridge(Room,1,true) && Player->GetHealth()==Health-1 &&
                Room.EventState==S::Available && !Dungeon->IsEventRunning(),
                TEXT("bridge fall returns to start for exactly one health"));
            Dungeon->TryInteract(Player);
            Pick(0);
            for (int32 Landing=1; Landing<=4; ++Landing)
            {
                const bool DidLand = JumpBridge(Room,Landing,false);
                Check(DidLand,FString::Printf(TEXT("bridge physics flight landing %d"),Landing));
                if (!DidLand) break;
            }
            Dungeon->TryInteract(Player);
            Check(Player->GetGold()==Balance+50 && Dungeon->EventStep==3,TEXT("bridge retry records all landings and pays the winch"));
            const FVector BridgeEnd = RogueRegion::BridgePoint(Room,4)+FVector(0,65,0);
            const FVector BridgeStart = RogueRegion::BridgePoint(Room,0)+FVector(0,65,0);
            Check(SweepLane(BridgeEnd,BridgeStart,0),TEXT("repaired bridge supports an uninterrupted walk back without jumping"));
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
                auto* Movement = Player->GetCharacterMovement();
                Movement->SetMovementMode(MOVE_Walking);
                Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
                Movement->AdjustFloorHeight();
                constexpr float Dt = 1.f/60.f;
                for (int32 I=0; I<1202 && Dungeon->IsEventRunning(); ++I)
                {
                    FVector SafeSide = Room.Center;
                    if (Dungeon->bHazardArmed)
                    {
                        const FVector Axis = Dungeon->HazardAxis;
                        SafeSide += FVector(-Axis.Y,Axis.X,0)*320.;
                        if (Dungeon->HazardClock<=Dt) ++Pulses;
                    }
                    // Traverse the warning lane on foot at the current profession's
                    // legal speed. Recentring between warnings needs no future knowledge.
                    const FVector Delta = SafeSide-Player->GetActorLocation();
                    Movement->Velocity = Delta.GetSafeNormal2D() * FMath::Min(double(Movement->GetMaxSpeed()),Delta.Size2D()/Dt);
                    Movement->StartNewPhysics(Dt,0);
                    Dungeon->TickEvent(Room,*Player,Dt);
                }
                Movement->StopMovementImmediately();
                Check(Pulses>=4 && Player->GetHealth()==Health && Player->GetGold()==Balance+80 &&
                    Room.EventState==S::Prize,TEXT("20 simulated seconds of jets allow walking between safe sides and grant 80"));
                SnapshotPrize();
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
                    Check(GuideShowsHealth(Room,3),TEXT("three live diamonds follow the record keeper"));
                    for (int32 Hit=0; Hit<3; ++Hit)
                    {
                        Dungeon->EscortDamagedAt = -1;
                        Dungeon->DamageEscort(Room.Enemies[0].Get());
                        Dungeon->DamageEscort(Room.Enemies[0].Get());
                        Check(Dungeon->EscortHealth==2-Hit && GuideShowsHealth(Room,2-Hit),
                            TEXT("one guard impact counts once during the escort grace interval"));
                    }
                    FVector Target;
                    Check(!Dungeon->GetEscortLocation(Target) && Dungeon->IsEventRunning() &&
                        Dungeon->GetInteractionHint().IsEmpty() && !Dungeon->TryInteract(Player) && !PC->Page,
                        TEXT("retreat still requires clearing surviving guards"));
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
                    Check(Dungeon->HoldTime==16.f && Room.EventActor.IsValid() &&
                        FVector::Dist2D(Room.EventActor->GetActorLocation(),Room.Center+FVector(850,0,0))<1.,
                        TEXT("record keeper reaches the end only when accompanied"));
                }
                else if (Kind==4) Dungeon->TickEvent(Room,*Player,25.f);
                int32 Vulnerable = 0;
                for (const auto& Handle : Room.Enemies)
                {
                    if (auto* Enemy = Handle.Get())
                    {
                        Enemy->ArmSpawnProtection(0);
                        Vulnerable += Enemy->CanTakeCombatHit();
                        Enemy->ReceiveDamage(50000.f,Player);
                    }
                }
                Check(Vulnerable==Expected && Dungeon->GetAliveEnemyCount(Room.Id)==0 && Room.PendingEnemies==0 &&
                    Room.bDeploymentComplete,FString::Printf(TEXT("event=%d guards vulnerable=%d/%d survivors=%d pending=%d"),
                        Kind,Vulnerable,Expected,Dungeon->GetAliveEnemyCount(Room.Id),Room.PendingEnemies));
                Dungeon->Tick(.48f);
                if (!Attempt) Ended(S::Failed);
                else
                {
                    Check(Room.EventState==S::Prize && PC->Page && Selectable(0),
                        TEXT("challenge completion offers the pending prize"));
                    if (Kind==2)
                    {
                        PC->BackPage();
                        Dungeon->Tick(.05f);
                        Check(KeeperAtExit(Room) && !Dungeon->GetInteractionHint().IsEmpty() &&
                            Dungeon->TryInteract(Player) && PC->Page && Selectable(0),
                            TEXT("escort prize, guide and marker remain at the flags after cancellation"));
                        SnapshotPrize();
                    }
                    Pick(0);
                    Check(Kind==2 ? Player->GetCircuitRank(Room.Choices[0])==1 :
                        Kind==4 ? Player->GetWeaponVariant(Room.Choices[0]/3)==Room.Choices[0]%3 :
                        Player->GetCircuitRank(0)==2,TEXT("successful defense grants the selected item or upgrade"));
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
    Player->GrantCircuit(9,2);
    Place(RogueRegion::ServicePoint(Dungeon->Rooms[RoomId]));
    Dungeon->bStarted = true;
    Dungeon->CurrentRoomId = RoomId;
    Dungeon->Rooms[RoomId].bDiscovered = true;
    Dungeon->ActivateRoom(RoomId,Player);
    if (Floor>=2)
    {
        const FVector Site = RogueRegion::ServicePoint(Dungeon->Rooms[RoomId]);
        Place(Site-FVector(0,582,0));
        Check(Dungeon->TryInteract(Player) && PC->Page && Selectable(4),
            TEXT("combination bench opens from its outer aisle"));
        if (PC->Page) PC->BackPage();
        Place(Site);
    }
    // The last chart transaction in the tidal survey followed the ship.
    // Exercise the resulting marker after the district has actually changed.
    const bool bShipment = Floor == 3;
    Check(Dungeon->Rooms[RoomId].bCharted == bShipment &&
        Dungeon->GetInteractionHint().Contains(TEXT("货船到港")) == bShipment,
        TEXT("shipping chart unlocks the merchant trial only at the marked furnace station"));
    Check(Dungeon->CanPlayerAttack() && CheckPracticeTarget(*Player,Dungeon->Rooms[RoomId]),
        TEXT("station practice is reachable and cannot award gold or experience"));
    Player->BuyHealing(10.f);
    Player->LoseEventHealth(4);
    const int32 Wallet = Player->GetGold();
    const float Wounded = Player->GetHealth();
    if (Wallet==0)
    {
        Dungeon->TryInteract(Player);
        Pick(1);
        Check(!Selectable(0) && !Selectable(1) && !Selectable(2) && !Selectable(3),TEXT("shop disables every unaffordable purchase"));
        if (bShipment)
        {
            const int32 Loan = Dungeon->Station.Weapon;
            const int32 Old = Player->GetWeaponVariant(Loan/3);
            const auto& Here = Dungeon->Rooms[RoomId];
            Check(Loan >= 0 && Pick(4) && !PC->Page && Dungeon->TrialRoom == RoomId && !Dungeon->IsSafeToSave() &&
                Player->GetWeaponVariant(Loan/3)==Loan%3 && CheckPracticeTarget(*Player,Here) && Player->GetGold()==Wallet,
                TEXT("a charted merchant lends the unsold weapon for practice with an empty wallet"));
            const FVector Direction = (Dungeon->Rooms[Here.Neighbors[0]].Center-Here.Center).GetSafeNormal2D();
            Place(Here.Center+Direction*(FMath::Max(Here.HalfExtent.X,Here.HalfExtent.Y)+180));
            Dungeon->Tick(.016f);
            Check(Dungeon->TrialRoom==INDEX_NONE && Player->GetWeaponVariant(Loan/3)==Old &&
                !Dungeon->Station.bWeaponSold && Player->GetGold()==Wallet,
                TEXT("leaving the station automatically returns the trial without a sale"));
            Place(RogueRegion::ServicePoint(Here));
        }
        else Check(PC->Page && PC->Page->Items.Num()==5,TEXT("unmarked shops have no shipment to borrow"));
        if (PC->Page) PC->BackPage();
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
    Check(Player->CanOfferCircuit(Circuit) && PC->Page && PC->Page->Items.IsValidIndex(1) &&
        PC->Page->Items[1].Motif==Circuit && PC->Page->Items[1].Rank==1 && PC->Page->Items[1].Tag.Contains(TEXT("60")),
        TEXT("the station quote matches the eligible circuit, grade and replacement price"));
    Pick(1);
    Check(PC->Page && PC->Page->Items.Num()==3 && Player->GetGold()==Wallet+540 &&
        !Dungeon->Station.bCircuitSold,TEXT("full circuit board shows three comparisons before any charge"));
    bool CorrectSlots = PC->Page && PC->Page->Items.Num()==3;
    for (int32 I=0;I<3 && CorrectSlots;++I)
    {
        const auto& Item=PC->Page->Items[I];
        CorrectSlots=Item.Emblem==ESurveyEmblem::Circuit && Item.Motif==Player->GetCircuitId(I) &&
            Item.Rank==Player->GetCircuitRank(Item.Motif);
    }
    Check(CorrectSlots,TEXT("each replacement card shows the actual circuit and rank that would be removed"));
    PC->BackPage();
    Check(!PC->Page && Player->GetGold()==Wallet+540 && Player->GetCircuitId(2)==9 &&
        !Dungeon->Station.bCircuitSold,TEXT("cancelled slot replacement preserves wallet and stock"));
    Dungeon->TryInteract(Player);
    Pick(1);
    Pick(1);
    Pick(2);
    auto ConfirmAgain=[&](int32 Row)
    {
        const int32 Gold=Player->GetGold();
        const float HP=Player->GetHealth();
        const bool Selected=PC->Page && PC->Page->Focus==Row && !Selectable(Row);
        if (PC->Page) PC->AcceptPage(PC->Page->Focus);
        Check(Selected && PC->Page && PC->Page->Focus==Row && Gold==Player->GetGold() && HP==Player->GetHealth(),
            FString::Printf(TEXT("station row=%d repeat confirm stays on depleted offer"),Row));
    };
    ConfirmAgain(1);
    Check(Player->GetGold()==Wallet+480 && !Selectable(1) && Player->GetCircuitRank(Circuit)==1,
        TEXT("merchant equips the displayed rank I circuit for 60"));
    Pick(3);
    const int32 NextWeapon = Dungeon->Station.Weapon;
    ConfirmAgain(3);
    Check(Player->GetGold()==Wallet+450 && !Selectable(1) && !Selectable(3) && NextWeapon!=Original &&
        Dungeon->Station.Circuit==Circuit,TEXT("refresh replaces only the unsold entry"));
    if (bShipment)
    {
        const int32 Prior = Player->GetWeaponVariant(NextWeapon/3);
        Check(Pick(4) && Dungeon->TrialRoom == RoomId && Player->GetWeaponVariant(NextWeapon/3)==NextWeapon%3,
            TEXT("the charted trial follows the refreshed weapon stock"));
        Check(Dungeon->TryInteract(Player) && Dungeon->IsSafeToSave() && Selectable(2) && Selectable(4) &&
            Player->GetWeaponVariant(NextWeapon/3)==Prior && Player->GetGold()==Wallet+450,
            TEXT("handing back the new loan reopens the same merchant with no charge"));
    }
    Pick(2);
    ConfirmAgain(2);
    Check(!Selectable(2) && Player->GetWeaponVariant(NextWeapon/3)==NextWeapon%3 &&
        Player->GetGold()==Wallet+360,TEXT("purchased refreshed variant for 90"));
    if (bShipment) Check(!Selectable(4) && Selectable(5),TEXT("selling the weapon also closes its trial"));
    Pick(bShipment ? 5 : 4);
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
            Check(Dungeon->CanPlayerAttack() && CheckPracticeTarget(*Player,Dungeon->Rooms[RoomId]),
                TEXT("the restored station retains one target and excludes other rooms"));
            Player->LoseEventHealth(1);
            Dungeon->TryInteract(Player);
            const bool FreeGone = !Selectable(0);
            Pick(1);
            for (int32 I=0; I<4; ++I) PC->AcceptPage(I);
            Check(FreeGone && !Selectable(0) && !Selectable(1) && !Selectable(2) && !Selectable(3) &&
                Player->GetGold()==Left && Player->GetHealth()<Player->GetMaxHealth(),
                TEXT("restored station prevents duplicate healing, refresh, weapon and circuit purchases"));
            if (bShipment)
            {
                Check(Dungeon->Rooms[RoomId].bCharted && !Selectable(4) && Selectable(5) &&
                    PC->Page->Items[4].Tag.Contains(TEXT("售罄")),
                    TEXT("restoring the charted station preserves its sold shipment"));
                Pick(5);
                // Fill the free slot, then deliberately replace the fused
                // circuit. The station must explain the spent opportunity.
                for (int32 Id = 1; Id < 18 && Player->GetCombinationId() >= 0; ++Id)
                {
                    if (Player->GetCircuitRank(Id)>0) continue;
                    for (int32 Slot=0; Slot<3; ++Slot)
                        if (Player->GetCircuitId(Slot)>=18) { Player->GrantCircuit(Id,1,Slot); break; }
                }
                Check(Pick(4) && Player->GetCombinationId()<0 && Player->HasCombinedCircuits() &&
                    !Selectable(0) && PC->Page && PC->Page->Items.IsValidIndex(0) &&
                    PC->Page->Items[0].Tag.Contains(TEXT("本局已组合")),
                    TEXT("discarding a fusion never restores a second combination opportunity"));
            }
            PC->BackPage();
        }
    }
    Dungeon->bStarted=false;
    FMemoryReader Restore(Before,true);
    Player->SerializeExpedition(Restore);
    Check(Restore.AtEnd() && !Restore.IsError(),TEXT("station fixture restored the player"));
    ++Stations;
}
