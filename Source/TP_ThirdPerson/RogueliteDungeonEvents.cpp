#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RogueliteRegionPlans.h"
#include "RoguelitePresentation.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

namespace RogueRegion
{
    const TCHAR* EventName(int32 EventId)
    {
        static const TCHAR* Names[] = {
            TEXT("失落武器架"),TEXT("断桥机关"),TEXT("迷途记录员"),
            TEXT("闸门分流"),TEXT("沉箱打捞"),TEXT("旧船航图"),
            TEXT("过载锻台"),TEXT("冷却阀"),TEXT("最后一班工匠")
        };
        return EventId >= 0 && EventId < 9 ? Names[EventId] : TEXT("未知事件");
    }

    const TCHAR* EventBrief(int32 EventId)
    {
        static const TCHAR* Hints[] = {
            TEXT("试用两件，免费带走一件"),TEXT("30 秒过桥，失败扣 1 生命"),
            TEXT("护送换回路，标路得 20 金"),TEXT("左闸补 2 生命，右闸给回路"),
            TEXT("花 40 金修复或守点打捞"),TEXT("标记精英或追踪货船"),
            TEXT("花 100 金或迎战护卫升阶"),TEXT("补 3 生命或挑战高压"),
            TEXT("换遗物或领 30 金")
        };
        return EventId >= 0 && EventId < 9 ? Hints[EventId] : TEXT("");
    }

    FVector BridgePoint(const FRogueliteRoom& Room, int32 Step)
    {
        return Room.Center + FVector((Step-2)*538,420+(Step%2)*130,132+(Step%2)*25);
    }

    FVector ServicePoint(const FRogueliteRoom& Room)
    {
        if (Room.Type == ERogueliteRoomType::Boss) return Room.Center+FVector(Room.Id == 0 ? -1480 : 1370,0,0);
        if (Room.Type == ERogueliteRoomType::Shop) return Room.Center+FVector(295,0,0);
        if (Room.EventId == 1) return BridgePoint(Room,0);
        if (Room.EventId == 2)
        {
            // A pending escort prize and its receipt stay at the exit flags.
            // Derive this from the persisted result so older saves agree too.
            const bool Arrived = Room.EventState == ERogueEventState::Prize ||
                (Room.EventState == ERogueEventState::Complete && (Room.ResultIndex == 1 || Room.ResultIndex == 3));
            return Room.Center+FVector(Arrived ? 850 : -850,0,0);
        }
        if (Room.EventId == 4) return Room.Center;
        return Room.Center+FVector(240,0,0);
    }

    static bool AtWinch(const FRogueliteRoom& Room, const ARoguelitePlayerCharacter& Hero, int32 Step)
    {
        return Step == 3 && Hero.GetCharacterMovement()->IsMovingOnGround() &&
            FVector::Dist2D(Hero.GetActorLocation(),BridgePoint(Room,4)) <= 201 &&
            Hero.GetActorLocation().Z > Room.Center.Z+180;
    }
}

bool ARogueliteDungeon::IsNearService(const FRogueliteRoom& Room, const FVector& Position) const
{
    const FVector Local = Position-RogueRegion::ServicePoint(Room);
    const bool StationRoom = Room.Type == ERogueliteRoomType::Shop;
    if (Local.SizeSquared2D() <= FMath::Square(StationRoom ? 510. : 345.)) return true;
    // The approach to each visible device counts too. Keep the neutral
    // comparison page, even when the first contact is with the right wheel.
    if (Room.EventId == 3)
        return FMath::Square(Local.X-150.) + FMath::Square(FMath::Abs(Local.Y)-431.) <= FMath::Square(268.);
    if (StationRoom && FloorNumber >= 2)
        return FMath::Square(Local.X)+FMath::Square(Local.Y+415.) <= FMath::Square(234.);
    return false;
}

FString ARogueliteDungeon::GetInteractionHint() const
{
    const auto* Player = HeroInRoom(CurrentRoomId);
    if (!Player || bAwaitingRegionChoice) return {};
    const auto& Room = Rooms[CurrentRoomId];
    if (IsEventRunning())
    {
        if (Room.EventId == 1 && RogueRegion::AtWinch(Room,*Player,EventStep)) return TEXT("拉下绞盘");
        if (Room.EventId == 2 && EscortHealth <= 0) return {};
        return TEXT("查看挑战或放弃");
    }
    if (TrialRoom != INDEX_NONE) return TEXT("归还试用武器");
    if (ActiveRoomId != INDEX_NONE || !IsNearService(Room,Player->GetActorLocation())) return {};
    if (IsFinalArena()) return bFinalConfirmed ? FString() : FString(TEXT("启动归零机枢"));
    if (Room.Type == ERogueliteRoomType::Shop)
        return Room.bCharted && !Station.bWeaponSold ? TEXT("货船到港 · 试用与补给") : TEXT("补给、整备与存档");
    if (Room.Type == ERogueliteRoomType::Event)
    {
        if (Room.EventState == ERogueEventState::Prize) return TEXT("领取事件奖励");
        return Room.EventState == ERogueEventState::Available ? FString(RogueRegion::EventName(Room.EventId)) : FString(TEXT("查看事件结果"));
    }
    if (Room.Type == ERogueliteRoomType::Boss && bRegionExitReady)
        return FloorNumber == 3 ? TEXT("嵌入三楔，进入中庭") : TEXT("进入下一区域");
    return {};
}

FString ARogueliteDungeon::GetObjectiveText() const
{
    if (!Rooms.IsValidIndex(CurrentRoomId)) return {};
    const FRogueliteRoom& Room = Rooms[CurrentRoomId];
    if (!bStarted && Room.Type!=ERogueliteRoomType::Event && Room.Type!=ERogueliteRoomType::Shop) return {};
    const auto* Player = HeroInRoom(CurrentRoomId);
    if (TrialRoom != INDEX_NONE) return TEXT("试用中，交互或离开归还");
    if (IsEventRunning())
    {
        switch (Room.EventId)
        {
        case 1: return FString::Printf(TEXT("短台 %d/3  剩 %.1f 秒 · 到对岸拉绞盘"),EventStep,FMath::Max(0.f,30-EventTime));
        case 2: return EscortHealth <= 0 ? FString(TEXT("记录员已撤离 · 清除伏击")) :
            FString::Printf(TEXT("耐久 %d/3  护送 %d%% · 跟紧记录员，清除伏击"),EscortHealth,FMath::RoundToInt(HoldTime*100/16));
        case 4: return FString::Printf(TEXT("圈内 %.1f/25 秒 · 剩 %.1f 秒，清除护卫"),HoldTime,FMath::Max(0.f,45-EventTime));
        case 6: return TEXT("击败锻台护卫，升阶一片回路");
        case 7: return FString::Printf(TEXT("留在环内躲喷气 · 剩 %.1f 秒"),FMath::Max(0.f,20-EventTime));
        default: return {};
        }
    }
    if (ActiveRoomId != INDEX_NONE) return {};
    if (!Player && bStarted)
    {
        // The map keeps the departure room until the capsule clears the
        // opposite threshold. Do not keep advertising its shop or event.
        const auto* Pawn=UGameplayStatics::GetPlayerCharacter(this,0);
        if (!Pawn) return {};
        const int32 To=FindApproach(Room,Pawn->GetActorLocation());
        if (!Rooms.IsValidIndex(To)) return {};
        const auto& Destination=Rooms[To];
        if (Destination.Type==ERogueliteRoomType::Boss && !IsBossUnlocked())
            return FString::Printf(TEXT("守卫门还需清理 %d 间主房"),3-GetClearedMainRooms());
        if (Destination.bRewardGranted && !IsRewardClaimed(To)) return TEXT("前方有未领宝箱 · 可折返");
        if (Destination.EventState==ERogueEventState::Prize) return TEXT("前方有未领事件奖励");
        if (Destination.bElite && !Destination.bDiscovered) return TEXT("锯齿门通往精英支房");
        if (Destination.bDiscovered || Destination.bCharted)
            return FString::Printf(TEXT("%s通往%s"),Room.bMainRoute && Destination.bMainRoute ? TEXT("金纹") : TEXT("双纹"),
                GetPlaceName(Destination));
        return Room.bMainRoute && Destination.bMainRoute ? TEXT("金纹主路 · 可双向通行") : TEXT("双纹支线 · 可随时折返");
    }
    if (Room.Type == ERogueliteRoomType::Event)
    {
        if (Room.EventState == ERogueEventState::Complete) return TEXT("事件完成，沿双纹回主路");
        if (Room.EventState == ERogueEventState::Abandoned) return TEXT("已放弃 · 通路开放");
        if (Room.EventState == ERogueEventState::Failed) return TEXT("挑战失败 · 通路开放");
        if (Room.EventState == ERogueEventState::Prize) return TEXT("奖励待领取 · 靠近标记选择");
        return RogueRegion::EventBrief(Room.EventId);
    }
    if (Room.Type == ERogueliteRoomType::Shop)
        return Station.bFreeHeal ? TEXT("金环内练习，沿金纹出发") : TEXT("中央补给台可免费治疗");
    if (Room.Type == ERogueliteRoomType::Passage) return TEXT("金纹驿道 · 可双向通行");
    if (IsFinalArena()) return TEXT("观察楔台后回起点开战");
    if (Room.Type == ERogueliteRoomType::Boss && bRegionExitReady)
        return FloorNumber == 3 ? TEXT("前往三色楔座，开启界轴中庭") : TEXT("前往金纹出口，继续勘探");
    if (Room.bRewardGranted && !IsRewardClaimed(CurrentRoomId))
        return FloorNumber==2 && Room.Type==ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex==7 ?
            TEXT("前往高堤领取宝箱") : TEXT("前往中央领取宝箱");
    if (Player && (Room.Id == 1 || Room.Id == 2))
        return Room.Id == 1 ? TEXT("金纹走主路，双纹探支线") : TEXT("金纹到驿站，锯齿门有精英");
    return {};
}

bool ARogueliteDungeon::TryInteract(ARoguelitePlayerCharacter* Player)
{
    using Icon = ESurveyEmblem;
    if (!Player || Player != HeroInRoom(CurrentRoomId) || bAwaitingRegionChoice) return false;
    FRogueliteRoom& Room = Rooms[CurrentRoomId];
    const TWeakObjectPtr<ARogueliteDungeon> Weak(this);
    if (IsEventRunning())
    {
        if (Room.EventId == 2 && EscortHealth <= 0) return false;
        if (Room.EventId == 1 && RogueRegion::AtWinch(Room,*Player,EventStep))
        {
            Player->AddGold(50);
            ResolveEvent(Room,ERogueEventState::Complete,TEXT("断桥复位 · 获得 50 金与桥梁档案"));
        }
        else
        {
            const int32 Id = Room.Id;
            RogueExpedition::Choose(this,GetPlaceName(Room),GetObjectiveText(),
                {{TEXT("继续挑战"),TEXT("恢复计时与战斗。"),TEXT("继续"),true,Icon::Keep},
                 {TEXT("放弃这次事件"),TEXT("立即开启出口，本局不再获得这次事件的奖励。"),TEXT("放弃")}},
                [Weak,Id](int32 I)
                {
                    if (Weak.IsValid() && I==1 && Weak->ActiveRoomId == Id && Weak->IsEventRunning())
                        Weak->ResolveEvent(Weak->Rooms[Id],ERogueEventState::Abandoned,TEXT("已放弃挑战，出口开放"));
                });
        }
        return true;
    }
    if (TrialRoom != INDEX_NONE)
    {
        ReturnTrialWeapon(*Player);
        if (IsNearService(Room,Player->GetActorLocation()))
        {
            if (Room.Type == ERogueliteRoomType::Shop) OpenStation(1);
            else OpenEvent(Room);
        }
        return true;
    }
    if (ActiveRoomId != INDEX_NONE || !IsNearService(Room,Player->GetActorLocation())) return false;
    if (IsFinalArena())
    {
        if (!IsBossUnlocked() || bFinalConfirmed) return false;
        RogueExpedition::Choose(this,TEXT("界轴中庭"),TEXT("机枢装甲会在 70% 和 35% 锁定。跟随指引，长按交互 1 秒固定三座楔台。"),
            {{TEXT("启动机枢"),TEXT("战斗中退出将从准备区重新开始。"),TEXT("开战")},
             {TEXT("继续观察"),TEXT("可以先查看构筑，熟悉三座楔台的位置。"),TEXT("返回"),true,Icon::Keep}},
            [Weak](int32 I)
            {
                if (I || !Weak.IsValid() || !Weak->IsFinalArena() || Weak->bFinalConfirmed) return;
                if (auto* Hero = Weak->HeroInRoom(0))
                {
                    RogueExpedition::Checkpoint(Weak.Get());
                    Weak->bFinalConfirmed = true;
                    Weak->SetEventMarker(Weak->Rooms[0]);
                    Weak->ActivateRoom(0,Hero);
                }
            });
        return true;
    }
    if (Room.Type == ERogueliteRoomType::Shop) { OpenStation(); return true; }
    if (Room.Type == ERogueliteRoomType::Event) { OpenEvent(Room); return true; }
    if (Room.Type != ERogueliteRoomType::Boss || !bRegionExitReady) return false;
    // Revisit the first chapter after declining to leave, or after restoring
    // its checkpoint. Reopening the page must not replay the chest grant.
    if (FloorNumber == 1 && Mode && Mode->UsesJourneyFlow())
    {
        auto* PC = Cast<ARoguelitePlayerController>(Player->GetController());
        if (!PC) return false;
        bAwaitingRegionChoice = true;
        PC->ShowRegionComplete();
        return true;
    }
    const int32 Floor = FloorNumber;
    int32 Unclaimed = 0, Prizes = 0;
    for (const auto& Other : Rooms)
    {
        Unclaimed += Other.bRewardGranted && !IsRewardClaimed(Other.Id);
        Prizes += Other.EventState==ERogueEventState::Prize;
    }
    RogueExpedition::Choose(this,Floor==3 ? TEXT("定界楔座") : TEXT("区域出口"),
        FString::Printf(TEXT("尚有 %d 个宝箱和 %d 份事件奖励未领取。离开后无法返回本区。"),Unclaimed,Prizes),
        {{Floor == 3 ? TEXT("嵌入三枚定界楔") : TEXT("前往下一地区"),
            Floor == 3 ? TEXT("抵达中庭后可先检查构筑，确认后才开战。") : TEXT("携带本局钱包与装备通过出口。"),TEXT("继续"),true,Icon::Travel},
         {TEXT("留在本区"),TEXT("可以继续探索支线与领取宝箱。"),TEXT("返回"),true,Icon::Keep}},
        [Weak,Floor](int32 I)
        {
            if (I || !Weak.IsValid() || Weak->FloorNumber != Floor) return;
            if (auto* Hero = Weak->HeroInRoom(4)) Weak->AdvanceFloor(Hero);
        });
    return true;
}

void ARogueliteDungeon::ReturnTrialWeapon(ARoguelitePlayerCharacter& Player)
{
    if (TrialRoom == INDEX_NONE) return;
    Player.EndVariantTrial();
    TrialRoom = INDEX_NONE;
}

void ARogueliteDungeon::StartEvent(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player)
{
    using E = ERogueliteEnemyType;
    if (Room.EventState != ERogueEventState::Available || ActiveRoomId != INDEX_NONE) return;
    const int32 Id = Room.EventId;
    if (Id != 1 && Id != 2 && Id != 4 && Id != 6 && Id != 7) return;
    if (Id==6)
    {
        bool Eligible=false;
        for (int32 I=0; I<18; ++I) Eligible |= Player.GetCircuitRank(I)==1;
        if (!Eligible) return;
    }
    RogueExpedition::Checkpoint(this);
    ResetHazards();
    Room.EventState = ERogueEventState::Running;
    Room.State = ERogueliteRoomState::Combat;
    ActiveRoomId = Room.Id;
    EventTime = HoldTime = StateElapsed = RecoveryTimer = 0;
    bEventWon = false;
    EventStep = 0;
    HazardClock = .65f;
    Room.EnemyTypes.Reset();
    if (Id == 1)
    {
        Player.GetCharacterMovement()->StopMovementImmediately();
        Player.SetActorLocation(RogueRegion::BridgePoint(Room,0)+FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3),
            false,nullptr,ETeleportType::TeleportPhysics);
        if (auto* PC = Player.GetController()) PC->SetControlRotation(FRotator(-24,0,0));
    }
    if (Id == 2)
    {
        EscortHealth = 3;
        EscortDamagedAt = -1;
        Room.EnemyTypes = {uint8(E::Grunt),uint8(E::Runner),uint8(E::Shooter),uint8(E::Grunt)};
    }
    if (Id == 4)
        Room.EnemyTypes = {uint8(E::Grunt),uint8(E::Runner),uint8(E::TideCaster),uint8(E::GateRoller),uint8(E::Grunt)};
    if (Id == 6)
        Room.EnemyTypes = {uint8(E::MoltenRam),uint8(E::Riveter),uint8(E::Grunt)};
    if (!Room.EnemyTypes.IsEmpty())
    {
        Player.BeginCombatRoom(false);
        Room.State = ERogueliteRoomState::Sealing;
        Room.NextSpawnIndex = 0;
        Room.ReinforcementBlockedSince = -1;
        Room.AnnouncedSpawns.Reset();
        Room.EnemyCount = Room.PendingEnemies = Room.EnemyTypes.Num();
        Room.WaveNumber = Room.WaveCount = 1;
        Room.FirstPocket = int32(uint32(RunSeed)%4);
        Room.bDeploymentComplete = false;
    }
    UpdateDoors();
    SetEventMarker(Room);
    Player.SetStatusMessage(GetObjectiveText());
}

bool ARogueliteDungeon::GetEscortLocation(FVector& OutLocation) const
{
    if (!IsEventRunning() || EscortHealth <= 0 || Rooms[ActiveRoomId].EventId != 2) return false;
    const auto& Room = Rooms[ActiveRoomId];
    OutLocation = Room.Center+FVector(-850+1700*HoldTime/16.,0,80);
    return true;
}

void ARogueliteDungeon::DamageEscort(ARogueliteEnemy* Source)
{
    FVector Target;
    if (!GetEscortLocation(Target) || !IsEnemyActiveForPlayer(Source)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now - EscortDamagedAt < .5) return;
    EscortDamagedAt = Now;
    --EscortHealth;
    ARoguelitePresentation::Pulse(GetWorld(),Target,123,FLinearColor(1,.12f,.03f));
    if (auto* Player = HeroInRoom(ActiveRoomId))
        Player->SetStatusMessage(EscortHealth>0 ? FString::Printf(TEXT("记录员受击 · 耐久 %d / 3"),EscortHealth) :
            FString(TEXT("记录员已撤离 · 清理余敌")));
    SetEventMarker(Rooms[ActiveRoomId]);
}

void ARogueliteDungeon::TickEvent(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player, float DeltaSeconds)
{
    const FVector Pos = Player.GetActorLocation();
    EventTime += DeltaSeconds;
    switch (Room.EventId)
    {
    case 1:
    {
        const bool bGrounded = Player.GetCharacterMovement()->IsMovingOnGround();
        const double Feet = Pos.Z - Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        if (EventTime >= 30 || Feet < 58)
        {
            // Transition before damage. A single fall cannot be processed again on the next tick.
            StopEvent(Room);
            Room.EventState = ERogueEventState::Available;
            Player.GetCharacterMovement()->StopMovementImmediately();
            Player.SetActorLocation(RogueRegion::BridgePoint(Room,0)+FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3),
                false,nullptr,ETeleportType::TeleportPhysics);
            Player.LoseEventHealth(1,EventTime>=30 ? TEXT("过桥超时") : TEXT("跌落"));
            Player.SetStatusMessage(TEXT("未能过桥 · 失去 1 生命，可重试或放弃"));
            SetEventMarker(Room);
            if (!Player.IsDead()) RogueExpedition::Checkpoint(this);
            return;
        }
        if (bGrounded && EventStep < 3 && FVector::Dist2D(Pos,RogueRegion::BridgePoint(Room,EventStep+1)) < 207)
        {
            ++EventStep;
            SetEventMarker(Room);
            RogueExpedition::Sound(this,TEXT("Upgrade"),Pos);
            ARoguelitePresentation::Pulse(GetWorld(),RogueRegion::BridgePoint(Room,EventStep),172,FLinearColor(.2f,.96f,.53f));
        }
        break;
    }
    case 2:
    {
        FVector Target;
        if (GetEscortLocation(Target) && Room.State == ERogueliteRoomState::Combat &&
            FVector::Dist2D(Pos,Target) < 650)
        {
            HoldTime = FMath::Min(16.f,HoldTime+DeltaSeconds);
            bEventWon = HoldTime >= 16;
            if (Room.EventActor.IsValid() && GetEscortLocation(Target))
                Room.EventActor->SetActorLocation(Target+FVector(0,0,3*FMath::Sin(HoldTime*11)));
        }
        break;
    }
    case 4:
        if (FVector::DistSquared2D(Pos,Room.Center) <= 300.*300.)
            HoldTime = FMath::Min(25.f,HoldTime+DeltaSeconds);
        bEventWon = HoldTime >= 25;
        if (EventTime >= 45 && (!bEventWon || GetAliveEnemyCount(Room.Id)>0 || Room.PendingEnemies>0))
            ResolveEvent(Room,ERogueEventState::Failed,TEXT("打捞超时 · 绞盘损坏，出口开放"));
        break;
    case 7:
        if (FVector::DistSquared2D(Pos,Room.Center) > 980.*980.)
        {
            ResolveEvent(Room,ERogueEventState::Failed,TEXT("离开黄铜环 · 压力已泄尽"));
            return;
        }
        TickHazards(Room,Player,DeltaSeconds);
        if (EventTime >= 20 && !Player.IsDead()) EventPrize(Room,Player);
        break;
    default: break;
    }
}

void ARogueliteDungeon::StopEvent(FRogueliteRoom& Room)
{
    if (Pressure.Start >= 0) FinishPressureSample(Room,TEXT("Event"));
    if (!Room.EnemyTypes.IsEmpty())
        if (auto* Hero = HeroInRoom(Room.Id)) Hero->CollectRoomLoot();
    for (auto& Enemy : Room.Enemies)
    {
        LastEnemyPositions.Remove(Enemy);
        EnemyStuckTime.Remove(Enemy);
        if (Enemy.IsValid()) Enemy->Destroy();
    }
    Room.Enemies.Reset();
    Room.EnemyTypes.Reset();
    Room.AnnouncedSpawns.Reset();
    Room.WaveCount = Room.WaveNumber = Room.EnemyCount = Room.NextSpawnIndex = Room.PendingEnemies = 0;
    Room.State = ERogueliteRoomState::Cleared;
    ActiveRoomId = INDEX_NONE;
    EscortHealth = 0;
    ResetHazards();
    UpdateDoors();
}

void ARogueliteDungeon::EventPrize(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player)
{
    if (Room.EventState != ERogueEventState::Running && Room.EventState != ERogueEventState::Available) return;
    if (Room.EventState == ERogueEventState::Running) StopEvent(Room);
    Room.EventState = ERogueEventState::Prize;
    if (Room.EventId == 7) Player.AddGold(80);
    SetEventMarker(Room);
    RogueExpedition::Checkpoint(this);
    OpenEvent(Room);
}

void ARogueliteDungeon::ResolveEvent(FRogueliteRoom& Room, ERogueEventState Result, const FString& Outcome, uint8 Choice)
{
    if (Room.EventState >= ERogueEventState::Complete || Result < ERogueEventState::Complete) return;
    if (Room.EventState == ERogueEventState::Running) StopEvent(Room);
    Room.EventState = Result;
    Room.ResultIndex = Choice;
    SetEventMarker(Room);
    if (auto* Player = HeroInRoom(Room.Id)) Player->SetStatusMessage(Outcome);
    const FString Prefix = Result == ERogueEventState::Abandoned ? TEXT("已放弃 · ") :
        Result == ERogueEventState::Failed ? TEXT("挑战失败 · ") : TEXT("");
    RogueExpedition::EventResolved(this,Room.EventId,Prefix+Outcome);
    RogueExpedition::Sound(this,Result == ERogueEventState::Complete ? TEXT("Upgrade") : TEXT("Trade"),Room.Center);
    RogueExpedition::Checkpoint(this);
    UE_LOG(LogTemp,Display,TEXT("DUNGEON_EVENT floor=%d room=%d event=%d state=%d choice=%d outcome=%s"),
        FloorNumber,Room.Id,Room.EventId,int32(Result),int32(Choice),*Outcome);
}
