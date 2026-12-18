#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteFrontEnd.h"
#include "RogueliteRegionPlans.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

bool ARogueliteCampaignVerification::Selectable(int32 Index) const
{
    return PC->Page && PC->Page->bChoice && PC->Page->Items.IsValidIndex(Index) && PC->Page->Items[Index].bEnabled;
}

bool ARogueliteCampaignVerification::Pick(int32 Index)
{
    if (!Selectable(Index))
    {
        Check(false,FString::Printf(TEXT("missing menu choice index=%d title=%s"),Index,
            PC->Page ? *PC->Page->Title : TEXT("none")));
        return false;
    }
    PC->AcceptPage(Index);
    return true;
}

void ARogueliteCampaignVerification::ObserveService()
{
    const auto& Room = Dungeon->GetRooms()[RoomId];
    if (Dungeon->GetCurrentRoomId() != RoomId || Room.State != ERogueliteRoomState::Cleared || StepAge < .13f) return;
    Check(Room.bDiscovered && !Room.RewardCount && Dungeon->IsSafeToSave(),TEXT("non-combat room is safe and grants no automatic chest"));
    if (Room.Type == ERogueliteRoomType::Passage) { Next(EStep::Room); return; }
    const bool Market = Room.Type == ERogueliteRoomType::Shop;
    if ((Market || Room.EventId == 7) && Player->GetHealth() == Player->GetMaxHealth()) Player->LoseEventHealth(1.f);
    BalanceAtService = Player->GetGold();
    const float Health = Player->GetHealth();
    const bool Ready = !Dungeon->GetInteractionHint().IsEmpty() && Dungeon->TryInteract(Player);
    Check(Ready && PC->IsPaused() && PC->Page && PC->Page->bChoice, TEXT("in-range interaction opens a paused choice"));
    if (!Ready || !PC->Page) { Finish(); return; }
    PC->BackPage();
    Check(PC->IsGameplayInputAllowed() && Player->GetGold() == BalanceAtService && Player->GetHealth() == Health &&
        Room.EventState == ERogueEventState::Available, TEXT("back cancels without cost, health or event changes"));
    if (!Dungeon->TryInteract(Player)) { Finish(); return; }
    if (Market)
    {
        if (!Pick(0)) { Finish(); return; }
        const float Healed = Player->GetHealth();
        Check(Healed > Health && !Selectable(0) && Dungeon->Station.bFreeHeal && Player->GetGold() == BalanceAtService,
            TEXT("station grants one free heal then disables the used option"));
        PC->AcceptPage(0);
        if (Selectable(2))
        {
            const int32 OldSkill = Player->GetSkillIndex();
            Pick(2);
            Check(OldSkill != Player->GetSkillIndex(), TEXT("eligible station skill changes the equipped action"));
        }
        if (!Pick(1)) { Finish(); return; }
        const auto Old = Dungeon->Station;
        if (!Pick(3)) { Finish(); return; }
        Check(Dungeon->Station.bRefreshed && Dungeon->Station.Circuit != Old.Circuit && Dungeon->Station.Weapon != Old.Weapon &&
            !Selectable(3) && BalanceAtService-Player->GetGold()==30, TEXT("merchant refresh changes both unsold offers once for 30"));
        PC->AcceptPage(3);
        const int32 Expected = Dungeon->Station.Weapon;
        if (Selectable(2))
        {
            Pick(2);
            PC->AcceptPage(2);
            Check(Dungeon->Station.bWeaponSold && !Selectable(2) && Player->GetWeaponVariant(Expected/3)==Expected%3 &&
                BalanceAtService-Player->GetGold()==120, TEXT("weapon purchased exactly once even with repeated confirmation"));
        }
        else Check(Player->GetGold()<90 && BalanceAtService-Player->GetGold()==30, TEXT("insufficient funds leave the shelf unchanged"));
        PC->BackPage();
        Check(Dungeon->TryInteract(Player) && !Selectable(0) && Player->GetHealth()==Healed,
            TEXT("returning to station does not restock free healing"));
        if (Floor >= 2 && Pick(4))
        {
            Check(PC->Page && PC->Page->Items.Num()==4,TEXT("combination station shows three recipes and a return action"));
        }
        PC->BackPage();
        ++Stations;
        Next(EStep::Room);
        return;
    }

    switch (Room.EventId)
    {
    case 0:
    {
        const int32 Weapon = Room.Choices[0];
        const int32 OldForm = Player->GetWeaponVariant(Weapon/3);
        Pick(0);
        Check(Dungeon->TrialRoom == RoomId && !Dungeon->IsSafeToSave() && Dungeon->CanPlayerAttack(),
            TEXT("temporary weapon trial supports practice and cannot leak into a checkpoint"));
        Dungeon->TryInteract(Player);
        Check(Dungeon->TrialRoom == INDEX_NONE && Player->GetWeaponVariant(Weapon/3)==OldForm,
            TEXT("returning a loan restores previous equipment"));
        Pick(1);
        Check(Player->GetWeaponVariant(Weapon/3)==Weapon%3,TEXT("take option keeps the selected form"));
        break;
    }
    case 1:
        if (!Pick(0)) { Finish(); return; }
        Check(Dungeon->IsEventRunning() && !Dungeon->IsSafeToSave(),TEXT("bridge challenge requires three landings and a final interaction"));
        BridgeStep = 0;
        bBridgeJump = bBridgeBrake = bBridgeAir = false;
        Delay = .09f;
        Next(EStep::Bridge);
        return;
    case 2:
        Pick(1);
        Check(Player->GetGold()-BalanceAtService==20,TEXT("exit directions pay the advertised 20 coins"));
        break;
    case 3:
        Pick(1);
        if (PC->Page) Pick(0);
        Check(Player->GetCircuitRank(Room.Choices[0])>=1,TEXT("right sluice equips a circuit after any replacement choice"));
        break;
    case 4:
    case 6:
    {
        const int32 Option = Room.EventId == 4 ? 0 : 1;
        const int32 Price = Option ? 100 : 40;
        if (!Selectable(Option) && Room.EventId == 6)
        {
            Pick(2);
            Check(Room.EventState==ERogueEventState::Available && PC->Page && PC->Page->Focus==0,
                TEXT("decline initially retains the forge for a later visit"));
            Pick(1);
            Check(Room.EventState == ERogueEventState::Abandoned && BalanceAtService==Player->GetGold(),
                TEXT("forging can be declined without payment if no eligible upgrade remains"));
            break;
        }
        if (!Pick(Option)) { Finish(); return; }
        Check(Room.EventState == ERogueEventState::Prize && BalanceAtService-Player->GetGold()==Price,
            TEXT("paid repair persists a pending prize"));
        PC->BackPage();
        Dungeon->TryInteract(Player);
        Pick(0);
        Check(BalanceAtService-Player->GetGold()==Price,TEXT("reopening a paid prize does not charge twice"));
        break;
    }
    case 5:
        Pick(0);
        Check(Dungeon->GetRooms()[6].bCharted,TEXT("old shipping chart marks the elite site"));
        PC->BackPage();
        break;
    case 7:
        Pick(0);
        Check(Player->GetHealth()>Health,TEXT("venting the valve restores missing health"));
        break;
    case 8:
        Pick(1);
        Check(Player->GetGold()-BalanceAtService==30,TEXT("craft worker contract pays exactly 30"));
        break;
    default: Check(false,TEXT("event identity belongs to the three regions")); break;
    }
    CompleteService();
}

void ARogueliteCampaignVerification::ObserveBridge()
{
    const auto& Room = Dungeon->GetRooms()[RoomId];
    if (!Dungeon->IsEventRunning())
    {
        Key(EKeys::W,false);
        Key(EKeys::S,false);
        Check(false,TEXT("bridge stopped before the winch was reached"));
        Finish();
        return;
    }
    auto* Movement = Player->GetCharacterMovement();
    if (StepAge < Delay) return;
    if (BridgeStep < 4)
    {
        const FVector Target = RogueRegion::BridgePoint(Room,BridgeStep+1);
        const FVector Travel = Target-Player->GetActorLocation();
        if (!bBridgeJump)
        {
            if (!Movement->IsMovingOnGround() || Dungeon->EventStep != BridgeStep) return;
            EntryHeading = Travel.GetSafeNormal2D();
            PC->SetControlRotation(FRotator(-25,EntryHeading.Rotation().Yaw,0));
            Key(EKeys::W,true);
            ReleaseNextFrame(EKeys::SpaceBar);
            bBridgeJump = true;
            return;
        }
        if (Movement->IsFalling())
        {
            bBridgeAir = true;
            const double Speed = FVector::DotProduct(Movement->Velocity,EntryHeading);
            const double AirBrake = FMath::Max(1.,double(Movement->MaxAcceleration * Movement->AirControl));
            if (!bBridgeBrake && FVector::DotProduct(Travel,EntryHeading) <= Speed*Speed/(2*AirBrake)+25.)
            {
                Key(EKeys::W,false);
                Key(EKeys::S,true);
                bBridgeBrake = true;
            }
            if (bBridgeBrake && Speed <= 22 && PC->IsInputKeyDown(EKeys::S)) Key(EKeys::S,false);
            return;
        }
        if (!bBridgeAir || !Movement->IsMovingOnGround()) return;
        Key(EKeys::W,false);
        Key(EKeys::S,false);
        const bool Landed = Travel.Size2D() < 165;
        Check(Landed,FString::Printf(TEXT("bridge input W+Space landing=%d miss_cm=%.1f"),BridgeStep+1,Travel.Size2D()));
        if (!Landed) { Finish(); return; }
        ++BridgeStep;
        bBridgeJump = bBridgeBrake = bBridgeAir = false;
        Delay = StepAge + .20f;
        return;
    }
    if (!Movement->IsMovingOnGround()) return;
    Dungeon->TryInteract(Player);
    Check(Player->GetGold()-BalanceAtService == 50 && Room.EventState == ERogueEventState::Complete,
        TEXT("ordered bridge landings and winch interaction grant 50 once"));
    Place(RogueRegion::ServicePoint(Room));
    CompleteService();
}

void ARogueliteCampaignVerification::CompleteService()
{
    const auto& Room = Dungeon->GetRooms()[RoomId];
    const int32 Wallet = Player->GetGold();
    const auto State = Room.EventState;
    Check((State == ERogueEventState::Complete || State == ERogueEventState::Abandoned) &&
        Dungeon->GetActiveRoomId() == INDEX_NONE && Dungeon->IsSafeToSave(),
        FString::Printf(TEXT("event=%d returns to a safe room"), Room.EventId));
    if (PC->Page) PC->BackPage();
    const bool Chart=Room.EventId==5 && State==ERogueEventState::Complete && Room.ResultIndex==1;
    bool Summary = Dungeon->TryInteract(Player) && PC->Page && PC->Page->Items.Num()==(Chart ? 5 : 1) && Selectable(0);
    for (int32 I=1; Summary && I<PC->Page->Items.Num(); ++I) Summary=!Selectable(I);
    Check(Summary && Pick(0) && !PC->Page && Player->GetGold()==Wallet && Room.EventState==State,
        TEXT("completed event only displays its receipt on a second interaction"));
    if (!Summary) { Finish(); return; }
    ++Events;
    Next(EStep::Room);
}

void ARogueliteCampaignVerification::ObserveExit()
{
    if (StepAge < .10f || Dungeon->GetInteractionHint().IsEmpty()) return;
    Check(Dungeon->GetWedgeCount() == Floor && !Mode->IsRunOver() && Dungeon->IsSafeToSave(),
        TEXT("guardian chest supplied exactly one wedge and a safe departure"));
    const int32 Balance = Player->GetGold();
    if (!Dungeon->TryInteract(Player) || !Pick(1)) { Finish(); return; }
    Check(Dungeon->GetFloorNumber()==Floor && Dungeon->IsRewardClaimed(4) && Dungeon->GetWedgeCount()==Floor,
        TEXT("declining travel keeps the current map and collected wedge"));
    if (!Dungeon->TryInteract(Player) || !Pick(0)) { Finish(); return; }
    Check(Dungeon->GetFloorNumber()==Floor+1 && Player->GetGold()==Balance && !Mode->IsRunOver(),
        TEXT("confirmed departure preserves wallet and advances one region"));
    Next(EStep::Floor);
}

void ARogueliteCampaignVerification::ObserveCore(ARogueliteEnemy* Core)
{
    const int32 Locked = Core->GetLockedWedges();
    if (Locked > HeldWedges)
    {
        Key(EKeys::E,false);
        bHolding = false;
        Check(Locked==HeldWedges+1 && Core->GetBossPhase()==FMath::Min(3,Locked+1) && !Mode->IsRunOver(),
            FString::Printf(TEXT("one full E hold locked wedge %d, previous progress intact"),Locked));
        HeldWedges = Locked;
        Delay = StepAge+.47f;
        return;
    }
    if (Locked>0 && Delay>0)
    {
        int32 Sectors=0, Docked=0;
        bool Accurate=true;
        for (const auto& Part : Dungeon->MovingProps)
        {
            auto* Actor=Part.Actor.Get();
            if (!Actor || !Actor->ActorHasTag(TEXT("AtriumFragment"))) continue;
            ++Sectors;
            const bool Joined=Actor->ActorHasTag(TEXT("AtriumDocked"));
            const double Angle=(Part.Home-Dungeon->Rooms[0].Center).Rotation().Yaw;
            const int32 Required=FMath::Abs(Angle)<60 ? 3 : Angle<0 ? 1 : 2;
            Accurate &= (Required<=Locked)==Joined && Actor->GetActorLocation().Equals(Part.Home,.1)==Joined;
            Docked+=Joined;
        }
        Check(Accurate && Sectors==12 && Docked==Locked*4,
            FString::Printf(TEXT("atrium ring locks=%d joined=%d/%d"),Locked,Docked,Sectors));
        Delay=0;
    }
    if (Locked == 3)
    {
        Check(!Core->IsDamageLocked() && Core->GetHealth()==1.f,TEXT("only the third wedge removes final protection at one HP"));
        Core->ReceiveDamage(Core->GetMaxHealth()+100,Player);
        return;
    }
    if (!Core->IsDamageLocked())
    {
        Core->ReceiveDamage(Core->GetMaxHealth()+100,Player);
        if (!Core->IsDamageLocked()) return;
        const float Expected = Locked==0 ? .70f*Core->GetMaxHealth() : Locked==1 ? .35f*Core->GetMaxHealth() : 1.f;
        Check(Core->IsAlive() && !Mode->IsRunOver() && FMath::IsNearlyEqual(Core->GetHealth(),Expected,.1f),
            FString::Printf(TEXT("lethal damage stopped at armor threshold %d"),Locked+1));
    }
    FVector Goal;
    if (!Core->GetWedgeTarget(Goal)) { Check(false,TEXT("missing lit wedge target")); Finish(); return; }
    if (!bHolding)
    {
        if (bCancelled && !bCheckedReset)
        {
            Check(Core->GetWedgeProgress()==0 && Locked==0 && Core->IsDamageLocked(),TEXT("releasing E early resets hold without unlocking armor"));
            bCheckedReset = true;
        }
        Place(Goal);
        PC->SetControlRotation(FRotator(-15,(Core->GetActorLocation()-Goal).Rotation().Yaw,0));
        Key(EKeys::E,true);
        bHolding = true;
        return;
    }
    if (!bCancelled && Core->GetWedgeProgress()>.24f)
    {
        Key(EKeys::E,false);
        bHolding = false;
        bCancelled = true;
        Delay = StepAge + .15f;
    }
}

void ARogueliteCampaignVerification::CheckVictory()
{
    using E = ERogueliteEnemyType;
    TActorIterator<ARogueliteChest> Chest(GetWorld());
    Check(Mode->DidWin() && Dungeon->IsFinalArena() && HeldWedges==3 && bCheckedReset && !Chest &&
        Dungeon->GetRooms()[0].State==ERogueliteRoomState::Cleared && Dungeon->GetRooms()[0].RewardCount==0,
        TEXT("core death after all locks ends the expedition without a fourth guardian chest"));
    Check(Bosses.Num()==4 && Collected==18 && EnemyKinds.Num()>=12 &&
        EnemyKinds.Contains(int32(E::WindDiver)) && EnemyKinds.Contains(int32(E::HoverArcher)) &&
        Events==6 && Stations==3, TEXT("four bosses, 18 chests, both fliers, six events and three stations"));
    Check(Layouts.Num()==4,TEXT("each region and atrium has a distinct layout or encounter signature"));
    if (bRegionAudit)
    {
        Check(SoleAirClears.Num()>0,TEXT("held final flying foe through room seal then verified one chest"));
        if (bRendered) Check(CapturedFloors.Num()==3 && CapturedFliers.Contains(int32(E::WindDiver)) &&
            CapturedFliers.Contains(int32(E::HoverArcher)),TEXT("three regional scenes and both airborne silhouettes captured in running game"));
    }
    Finish();
}
