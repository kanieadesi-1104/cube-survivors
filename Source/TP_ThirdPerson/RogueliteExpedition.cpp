#include "RogueliteExpedition.h"
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Serialization/MemoryWriter.h"

namespace RogueSession
{
    ARoguelitePlayerController* Controller(const UObject* C)
    {
        return C && C->GetWorld() ? Cast<ARoguelitePlayerController>(C->GetWorld()->GetFirstPlayerController()) : nullptr;
    }
    ARoguelitePlayerCharacter* Player(const UObject* C)
    {
        const auto* PC = Controller(C);
        return PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    }
    const FExpeditionSetup* Setup(const UObject* C)
    {
        const auto* J = RogueJourney::Get(C);
        if (!J) return nullptr;
        if (J->IsRecording()) return &J->Active.Setup;
        if (J->Arrival == ERogueArrival::Restore) return &J->Profile.Saved.Record.Setup;
        const auto* Mode = C->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        return J->Arrival == ERogueArrival::Retry || (Mode && Mode->UsesJourneyFlow()) ? &J->Profile.Setup : nullptr;
    }
    void Remember(URogueliteJourney& J, FString Info)
    {
        J.Discovery = MoveTemp(Info);
        J.DiscoveryUntil = J.GetWorld()->GetTimeSeconds() + 4.f;
        J.bDirty = true;
    }
    void AddHistory(FExpeditionProfile& P, const FExpeditionRecord& Active)
    {
        if (!Active.Id.IsValid() || P.History.ContainsByPredicate([&](const auto& R){ return R.Id==Active.Id; })) return;
        P.History.Insert(Active,0);
        if (P.History.Num() > RogueProfile::HistoryLimit) P.History.Pop();
    }
}

void URogueliteJourney::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    int32 Index = 0;
    if (GConfig) GConfig->GetInt(TEXT("Roguelite.Survey"),TEXT("ActiveSlot"),Index,GGameUserSettingsIni);
    SelectSlot(FMath::Clamp(Index,0,RogueProfile::Slots-1));
}

void URogueliteJourney::Deinitialize()
{
    if (bDirty && !bReadOnly) Save();
    Super::Deinitialize();
}

void URogueliteJourney::SelectSlot(int32 Index)
{
    if (Index < 0 || Index >= RogueProfile::Slots || IsRecording()) return;
    if (bDirty && !bReadOnly && !Save()) return;
    Active = {};
    Arrival = ERogueArrival::Title;
    Slot = Index;
    Notice.Reset();
    bSaveFailed = bDirty = bReadOnly = false;
    StoryPending = LatestUnlock = INDEX_NONE;
    ThisVisit.Empty();
    CurrentLesson = -1;
    ResetRoom();
    using ELoad = FRogueProfileStore::ELoad;
    const ELoad Status = Store.Read(Slot,Profile);
    switch (Status)
    {
    case ELoad::Incompatible: Notice = TEXT("此档来自更新版本，已保护原件。请选择其他档位。"); bReadOnly = true; break;
    case ELoad::Damaged: Notice = TEXT("此档和备份均无法读取，已保留原件。请换用其他档位。"); bReadOnly = true; break;
    case ELoad::Recovered: Notice = TEXT("最新记录未通过校验，已恢复可读备份。"); break;
    case ELoad::LostRun: Notice = TEXT("旧版地图不能恢复。勘测点、图鉴、蓝图与历史成绩均已保留。"); break;
    case ELoad::Empty:
        if (!Index && GConfig)
            for (int32 Role=0; Role<2; ++Role)
            {
                int32 Bits = 0;
                if (GConfig->GetInt(TEXT("Roguelite.OnboardingV1"),*FString::Printf(TEXT("Lessons%d"),Role),Bits,GGameUserSettingsIni))
                    Profile.Lessons[Role] = uint32(Bits) & 0x3fffu;
            }
        break;
    default: break;
    }
    CampRole = ERogueliteRole(Profile.Setup.Role);
    if (GConfig && !bReadOnly && Status != ELoad::Empty)
        GConfig->SetInt(TEXT("Roguelite.Survey"),TEXT("ActiveSlot"),Slot,GGameUserSettingsIni);
    UE_LOG(LogTemp,Display,TEXT("SURVEY_LOAD slot=%d status=%d points=%d resume=%d"),Slot,int32(Status),Profile.Points,Profile.Saved.Exists());
}

bool URogueliteJourney::Save()
{
    if (bReadOnly) return false;
    // Progress outside the combat snapshot can be recorded between safe rooms.
    // Pair any credited currency with the same ledger in the resumable generation.
    if (IsRecording() && Profile.Saved.Record.Id == Active.Id)
    {
        Profile.Saved.Record.Ledger = Active.Ledger;
        Profile.Saved.Record.Earned = Active.Earned;
        Profile.Saved.Record.Flags |= Active.Flags;
    }
    const bool bSaved = Store.Write(Slot,Profile);
    bDirty = bSaveFailed = !bSaved;
    if (!bSaved)
    {
        Notice = TEXT("写入失败。请检查可用空间和存档权限，再次保存后再退出。");
        UE_LOG(LogTemp,Warning,TEXT("SURVEY_WRITE_FAILED slot=%d valid=%d"),Slot,Profile.IsValid());
        if (auto* Hero = RogueSession::Player(this)) Hero->SetStatusMessage(Notice);
        return false;
    }
    Profile.Modified = FDateTime::UtcNow().GetTicks();
    if (GConfig)
    {
        int32 Previous = -1;
        GConfig->GetInt(TEXT("Roguelite.Survey"),TEXT("ActiveSlot"),Previous,GGameUserSettingsIni);
        if (Previous != Slot)
        {
            GConfig->SetInt(TEXT("Roguelite.Survey"),TEXT("ActiveSlot"),Slot,GGameUserSettingsIni);
            GConfig->Flush(false,GGameUserSettingsIni);
        }
    }
    if (Notice.StartsWith(TEXT("写入失败"))) Notice.Reset();
    return true;
}

void URogueliteJourney::ResetRoom()
{
    TrialFloor = TrialRoom = -1;
    for (int32& Value : TrialProgress) Value = 0;
    ThreatTime = ImpactTime = DiscoveryUntil = -100;
    LastDamage.Reset();
    LastAttack.Reset();
    ThreatLabel.Reset();
    Discovery.Reset();
}

void URogueliteJourney::BeginTrials(int32 Floor,int32 Room)
{
    TrialFloor=Floor;
    TrialRoom=Room;
    for (auto& Value:TrialProgress) Value=0;
}

FString URogueliteJourney::TrackedGoal(const ARoguelitePlayerCharacter& Hero) const
{
    if (!IsRecording()) return {};
    const int32 Id=Active.Setup.Goal;
    if (Id<=0) return {};
    if (Id>=RogueProfile::FirstTideGoal)
    {
        const auto* Game=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* D=Game?Game->GetDungeon():nullptr;
        const auto Selected=Hero.GetRoute();
        const TCHAR* State=Active.bGoalMet ? TEXT("达成") :
            D && D->GetFloorNumber()>2 ? TEXT("已错过") :
            Selected!=ERogueRoute::None && RogueProfile::TideGoal(Selected)!=Id ? TEXT("路线不符") :
            Selected==ERogueRoute::None ? TEXT("首箱选路线") : TEXT("潮汐回廊");
        return FString::Printf(TEXT("%s   ·   %s   %d/%d"),State,*RogueProfile::TideAction(Id),
            Active.TideProgress,RogueProfile::TideTarget);
    }
    if (Id>6)
    {
        const FString Prefix=Active.bGoalMet?TEXT("达成   "):TEXT("目标   ");
        return Prefix+RogueUI::Goal(Id);
    }
    const int32 Trial=Id-1;
    const FString Name=RogueProfile::TrialText(Trial).Left(2);
    if (Active.bGoalMet) return Name+TEXT("   ·   本次考验已达成");
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const auto* Map=Mode?Mode->GetDungeon():nullptr;
    const bool Here=Map && TrialRoom==Map->GetCurrentRoomId() && TrialFloor==Map->GetFloorNumber();
    const int32 Weapon=Hero.GetWeaponIndex();
    const auto Route=Hero.GetRoute();
    const TCHAR* Tip=TEXT("同房累计");
    if (Trial==0) Tip=Weapon==1?TEXT("换用长刃"):TEXT("横扫多敌");
    if (Trial==1) Tip=Weapon==1?TEXT("同敌三连刺"):TEXT("换用短刃");
    if (Trial==2) Tip=TEXT("挥刀消弹");
    if (Trial==3) Tip=Route!=ERogueRoute::Precision?TEXT("需精准路线"):Weapon==4?TEXT("换手枪或步枪"):TEXT("爆头后换弹");
    if (Trial==4) Tip=Route!=ERogueRoute::Skirmish?TEXT("需游击路线"):Weapon!=4?TEXT("换冲锋枪"):TEXT("移动近射");
    if (Trial==5) Tip=TEXT("直击三敌");
    return FString::Printf(TEXT("%s   ·   %s     %d / %d"),*Name,Tip,Here?TrialProgress[Trial]:0,RogueProfile::TrialTargets[Trial]);
}

void URogueliteJourney::StartRecord(int32 Seed, ERogueliteRole ChosenRole, int32 Retries)
{
    ResetRoom();
    Active = {};
    Profile.Setup.Role = int32(ChosenRole);
    if (!Profile.Setup.CanTrack(Profile.Setup.Goal)) Profile.Setup.Goal=0;
    Active.Id = FGuid::NewGuid();
    Active.Time = FDateTime::UtcNow().GetTicks();
    Active.Setup = Profile.Setup;
    Active.Retries = Retries;
    Active.Seed = Seed;
    Active.Floor = RogueExpedition::StartRegion(this);
    StoryPending = LatestUnlock = INDEX_NONE;
    if (const auto* PC = RogueSession::Controller(this)) Active.Flags = PC->Controls.AssistFlags();
    bDirty = true;
    UE_LOG(LogTemp,Display,TEXT("SURVEY_BEGIN id=%s seed=%d role=%d mode=%d depth=%d retry=%d"),
        *Active.Id.ToString(),Seed,int32(ChosenRole),int32(Active.Setup.Challenge),Active.Setup.Depth,Retries);
}

void URogueliteJourney::UpdateRecord(const ARogueliteGameMode& Mode, const ARoguelitePlayerCharacter& Hero)
{
    if (!IsRecording()) return;
    if (const auto* Map = Mode.GetDungeon())
    {
        Active.Floor = Map->GetFloorNumber();
        Active.Room = Map->GetCurrentRoomId();
    }
    Active.Level = Hero.GetLevel();
    Active.Kills = Mode.GetKillCount();
    Active.Seconds = Mode.GetRunTime();
    if (const auto* Map=Mode.GetDungeon(); Map && Map->GetRooms().IsValidIndex(Active.Room))
    {
        const auto& Site=Map->GetRooms()[Active.Room];
        FSurveyStop Point;
        Point.Floor=Active.Floor;
        Point.Room=Active.Room;
        Point.Grid=Site.Grid;
        Point.Name=Map->GetPlaceName(Site);
        Point.Seconds=Active.Seconds;
        Point.Health=Hero.GetHealth();
        Point.Shield=Hero.GetShield();
        Point.Kills=Active.Kills;
        Point.Gold=Hero.GetGold();
        if (Site.bRewardGranted) Point.Marks|=FSurveyStop::Clear;
        if (Map->IsRewardClaimed(Site.Id)) Point.Marks|=FSurveyStop::Collected;
        if (Site.bElite) Point.Marks|=FSurveyStop::Elite;
        if (Site.Type==ERogueliteRoomType::Boss) Point.Marks|=FSurveyStop::Guardian;
        if (Site.Type==ERogueliteRoomType::Event) Point.Marks|=FSurveyStop::Event;
        if (Site.Type==ERogueliteRoomType::Shop) Point.Marks|=FSurveyStop::Shop;
        if (Map->IsFinalArena()) Point.Marks|=FSurveyStop::Axis;
        if (!Site.bMainRoute && !Map->IsFinalArena() && Site.Id!=0 && Site.Id!=4) Point.Marks|=FSurveyStop::Branch;
        Active.Visit(MoveTemp(Point));
    }
    Active.Time = FDateTime::UtcNow().GetTicks();
    Active.GoldIn = Hero.GetGoldCollected();
    Active.GoldOut = Hero.GetGoldSpent();
    Active.Triggers = Hero.GetRouteTriggers();
    Active.Equipment = Hero.WeaponLabel(Hero.GetWeaponIndex(), Hero.GetWeaponVariant(Hero.GetWeaponIndex())) +
        TEXT("  ·  ") + Hero.SkillLabel(Hero.GetRole(),Hero.GetSkillIndex()) + TEXT("  ·  ") + Hero.GetRouteReadout();
    Active.Build = Hero.GetBuildReadout();
    if (const auto* PC = RogueSession::Controller(this)) Active.Flags |= PC->Controls.AssistFlags();
}

void URogueliteJourney::Finish(ARogueliteGameMode& Mode, bool bVictory, bool bWithdrew)
{
    auto* Hero = RogueSession::Player(this);
    if (!IsRecording() || !Hero) return;
    Observe(Mode);
    UpdateRecord(Mode,*Hero);
    const bool bMain = Active.Setup.Challenge == EExpeditionChallenge::Campaign;
    const bool bCore = Active.Floor == 4 && (bMain || Active.Setup.Challenge == EExpeditionChallenge::FixedBuild);
    if (bVictory && bCore)
    {
        if (Active.Credit(499,30)) Profile.Points += 30;
        if (Active.Setup.Goal==11) Active.bGoalMet=true;
        Active.Reason = TEXT("三楔已锁定。归零协议停止，三座桥重新连通。");
        if (bMain)
        {
            ++Profile.Wins;
            Profile.CompletedDepth = FMath::Max(Profile.CompletedDepth,Active.Setup.Depth);
            Profile.MaxDepth = FMath::Max(Profile.MaxDepth,FMath::Min(Active.Setup.Depth+1,5));
            if (!(Profile.Stories & 8u)) StoryPending = 4;
            Profile.Stories |= 8u;
        }
    }
    else if (bWithdrew) Active.Reason = TEXT("队伍主动撤回。已完成的勘测和已解锁的图鉴都留在营地。");
    else if (!bVictory) Active.Reason = LastDamage.IsEmpty() ? TEXT("生命耗尽。可在营地练习闪避和攻击时机。") : LastDamage;
    else Active.Reason = Active.Setup.Challenge == EExpeditionChallenge::Timed ? TEXT("三间主战斗房已清空。") : TEXT("地区连战完成，定界楔已回收。");
    Active.Outcome = bVictory ? (bCore ? TEXT("重连成功") : TEXT("挑战达成")) : bWithdrew ? TEXT("主动撤回") : TEXT("救援撤回");
    RogueSession::AddHistory(Profile,Active);
    if (Profile.Saved.Record.Id == Active.Id) Profile.Saved = {};
    const bool bSaved = Save();
    UE_LOG(LogTemp,Display,TEXT("SURVEY_FINISH id=%s victory=%d withdrew=%d time=%.2f points=%d total=%d saved=%d"),
        *Active.Id.ToString(),bVictory,bWithdrew,Active.Seconds,Active.Earned,Profile.Points,bSaved);
}

bool URogueliteJourney::DiscardSnapshot()
{
    if (!Profile.Saved.Exists()) return true;
    if (IsRecording() || bReadOnly) return false;
    const FExpeditionProfile Previous = Profile;
    auto Row = Profile.Saved.Record;
    Row.Outcome = TEXT("主动撤回");
    Row.Reason = TEXT("已结束暂存的冒险。");
    RogueSession::AddHistory(Profile,Row);
    Profile.Saved = {};
    if (Save()) return true;
    Profile = Previous;
    return false;
}

void URogueliteJourney::Observe(const ARogueliteGameMode& Mode)
{
    if (!Mode.UsesJourneyFlow() || !IsRecording() || !Mode.GetDungeon()) return;
    for (TActorIterator<ARogueliteEnemy> It(Mode.GetWorld()); It; ++It)
    {
        if (It->IsTrainingDummy() || It->IsDevice() || !Mode.IsEnemyActiveForPlayer(*It)) continue;
        const int32 Type = int32(It->GetEnemyType());
        if (Type >= 0 && Type < 28 && !(Profile.Enemies & (1u << Type)))
        {
            Profile.Enemies |= 1u << Type;
            bDirty = true;
        }
    }
}

namespace RogueExpedition
{
    int32 Depth(const UObject* C) { const auto* S = RogueSession::Setup(C); return S ? S->Depth : 0; }
    EExpeditionChallenge Challenge(const UObject* C)
    {
        const auto* S = RogueSession::Setup(C);
        return S ? S->Challenge : EExpeditionChallenge::Campaign;
    }
    int32 StartRegion(const UObject* C)
    {
        const auto* S = RogueSession::Setup(C);
        return S && S->Challenge==EExpeditionChallenge::Region ? S->Region : 1;
    }
    bool HasVariant(const UObject* C, int32 Weapon, int32 Variant)
    {
        const auto* J = RogueJourney::Get(C);
        return J ? J->Profile.Owns(Weapon,Variant) : Variant==0;
    }
    bool HasSecondSkill(const UObject* C, int32 Role)
    {
        const auto* J = RogueJourney::Get(C);
        return J && Role >= 0 && Role <= 1 && (J->Profile.Graduates & (1u << Role));
    }
    bool HasBurst(const UObject* C, int32 Role)
    {
        const auto* J = RogueJourney::Get(C);
        return J && Role>=0 && Role<=1 && (J->Profile.Stories & 1u);
    }
    int32 Outfit(const UObject* C, int32 Role)
    {
        const auto* S = RogueSession::Setup(C);
        return S && Role>=0 && Role<=1 ? S->Outfit[Role] : 0;
    }
    bool IsHoldingInteract(const UObject* C)
    {
        const auto* PC = RogueSession::Controller(C);
        return PC && PC->HoldingInteract();
    }
    float DamageScale(const UObject* C)
    {
        const auto* PC = RogueSession::Controller(C);
        return PC && PC->Controls.bReduceDamage ? .7f : 1.f;
    }
    float WarningScale(const UObject* C)
    {
        const auto* PC = RogueSession::Controller(C);
        return PC && PC->Controls.bLongWarnings ? 1.35f : 1.f;
    }
    float AimAssist(const UObject* C)
    {
        const auto* PC = RogueSession::Controller(C);
        return PC ? PC->Controls.Assist : 1.f;
    }
    bool Checkpoint(const UObject* C)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording()) return false;
        auto* Mode = C->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        auto* Hero = RogueSession::Player(C);
        auto* Map = Mode ? Mode->GetDungeon() : nullptr;
        if (!Mode || !Mode->IsRunStarted() || !Hero || !Map || !Map->IsSafeToSave()) return false;
        FExpeditionSnapshot Next;
        J->UpdateRecord(*Mode,*Hero);
        Next.Record = J->Active;
        Next.Location = Hero->GetActorLocation();
        Next.Facing = Hero->GetActorRotation();
        Next.Camera = Hero->GetControlRotation();
        Next.Dropped = Mode->GetGoldDropped();
        FMemoryWriter PawnData(Next.Player,true), MapData(Next.Dungeon,true);
        Hero->SerializeExpedition(PawnData);
        Map->SerializeExpedition(MapData);
        if (PawnData.IsError() || MapData.IsError() || !Next.IsValid())
        {
            UE_LOG(LogTemp,Warning,TEXT("SURVEY_SNAPSHOT_REJECTED floor=%d room=%d pawn=%d map=%d"),Next.Record.Floor,Next.Record.Room,PawnData.IsError(),MapData.IsError());
            return false;
        }
        FExpeditionSnapshot Previous = MoveTemp(J->Profile.Saved);
        J->Profile.Saved = MoveTemp(Next);
        if (!J->Save()) { J->Profile.Saved = MoveTemp(Previous); return false; }
        UE_LOG(LogTemp,Display,TEXT("SURVEY_CHECKPOINT slot=%d floor=%d room=%d kills=%d hp=%.2f shield=%.2f gold=%d earned=%d points=%d"),
            J->Slot,J->Active.Floor,J->Active.Room,J->Active.Kills,Hero->GetHealth(),Hero->GetShield(),Hero->GetGold(),J->Active.Earned,J->Profile.Points);
        return true;
    }

    void SaveAndExit(const UObject* C)
    {
        if (auto* PC = RogueSession::Controller(C))
        {
            if (Checkpoint(C)) PC->ShowMainMenu();
            else if (auto* Hero = RogueSession::Player(C)) Hero->SetStatusMessage(TEXT("未能保存。请在安全区域重试，当前冒险仍在继续。"));
        }
    }

    void RoomCleared(const UObject* C, int32 Floor, int32 Room, bool bElite, bool bBoss)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording() || Floor>3 || Floor<1 || Room<0 || Room>=32) return;
        const int32 Gain = bBoss ? 20 : (bElite ? 8 : 3);
        if (!J->Active.Credit(Floor*100+Room,Gain)) return;
        auto& Profile = J->Profile;
        Profile.Points += Gain;
        ++Profile.Rooms;
        FString Notice = FString::Printf(TEXT("勘测 +%d    ·    营地共 %d 点"),Gain,Profile.Points);
        if (bBoss)
        {
            const int32 Role = J->Active.Setup.Role;
            const bool bFirst = !(Profile.Stories & (1u<<(Floor-1)));
            const int32 Gift = Profile.UnlockRegion(Floor,Role);
            if (bFirst) J->StoryPending = Floor;
            if (Gift>=0)
            {
                J->LatestUnlock = Gift;
                Notice += TEXT("    ·    新蓝图  ") + ARoguelitePlayerCharacter::WeaponLabel(Gift/3,Gift%3);
            }
            if (Floor==1 && J->Active.Setup.Goal==10) J->Active.bGoalMet=true;
            if (Floor == 1) if (auto* Hero = RogueSession::Player(C)) Hero->UnlockBurst();
        }
        RogueSession::Remember(*J,MoveTemp(Notice));
        UE_LOG(LogTemp,Display,TEXT("SURVEY_CREDIT floor=%d room=%d gain=%d points=%d"),Floor,Room,Gain,Profile.Points);
    }

    void EventResolved(const UObject* C, int32 Id, const FString& Outcome)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording() || Id<0 || Id>=9) return;
        const bool bSuccess = !Outcome.StartsWith(TEXT("已放弃")) && !Outcome.StartsWith(TEXT("挑战失败"));
        if (bSuccess || J->Profile.Events[Id].IsEmpty()) J->Profile.Events[Id] = Outcome.Left(100);
        if (bSuccess && (Id==3 || Id==4)) J->Profile.bRepaired = true;
        Loot(C,RogueProfile::PointName(Id)+TEXT(" · ")+Outcome);
        J->bDirty = true;
    }

    void Loot(const UObject* C, const FString& Label)
    {
        auto* J = RogueJourney::Get(C);
        if (J && J->IsRecording() && J->Active.Acquired.Num()<96 && !Label.IsEmpty())
            J->Active.Acquired.Add(Label.Left(128));
    }
    void DiscoverCircuit(const UObject* C, int32 Id)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording() || Id<0 || Id>=21) return;
        if (Id>=18 && J->Active.Setup.Goal==Id-11) J->Active.bGoalMet=true;
        J->Profile.Circuits |= 1u << Id;
        J->bDirty = true;
    }
    void DiscoverRelic(const UObject* C, int32 Id)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording() || Id<0 || Id>=12) return;
        if (J->Active.Setup.Goal==12 && !(J->Profile.Relics&(1u<<Id))) J->Active.bGoalMet=true;
        J->Profile.Relics |= 1u << Id;
        J->bDirty = true;
    }

    void RouteUsed(ARoguelitePlayerCharacter* Hero)
    {
        auto* J=RogueJourney::Get(Hero);
        if (!J || !J->IsRecording() || J->Active.Setup.Goal<RogueProfile::FirstTideGoal) return;
        const auto* Mode=Hero->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* D=Mode?Mode->GetDungeon():nullptr;
        if (!D || Mode->IsRunOver() || !J->Active.CountTideUse(D->GetFloorNumber(),Hero->GetRoute())) return;
        J->bDirty=true;
        if (J->Active.bGoalMet)
        {
            RogueSession::Remember(*J,TEXT("潮汐目标达成    ")+RogueProfile::TideAction(J->Active.Setup.Goal));
            Sound(Hero,TEXT("Upgrade"));
        }
    }

    void Trial(const UObject* C, int32 Id, int32 Count)
    {
        auto* J = RogueJourney::Get(C);
        if (!J || !J->IsRecording() || Id<0 || Id>=6 || Id/3!=J->Active.Setup.Role || Count<=0) return;
        const auto* Mode = C->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* D = Mode ? Mode->GetDungeon() : nullptr;
        if (!D || D->GetActiveRoomId()==INDEX_NONE || Mode->IsRunOver()) return;
        if (J->TrialRoom!=D->GetActiveRoomId() || J->TrialFloor!=D->GetFloorNumber())
            J->BeginTrials(D->GetFloorNumber(),D->GetActiveRoomId());
        const int32 Target = RogueProfile::TrialTargets[Id];
        J->TrialProgress[Id] = FMath::Min(Target,J->TrialProgress[Id]+Count);
        const bool bDone = J->TrialProgress[Id]>=Target;
        if (bDone && J->Active.Setup.Goal==Id+1) J->Active.bGoalMet=true;
        if (J->Profile.Trials & (1u<<Id)) return;
        const FString Name = RogueProfile::TrialText(Id).Left(2);
        if (bDone)
        {
            J->Profile.Trials |= 1u<<Id;
            RogueSession::Remember(*J,TEXT("职业考验  ·  ")+Name+TEXT("    观景台已解锁新外观"));
            Sound(C,TEXT("Upgrade"));
        }
        else if (J->Active.Setup.Goal == Id+1)
            RogueSession::Remember(*J,FString::Printf(TEXT("考验  ·  %s    本房 %d / %d"),*Name,J->TrialProgress[Id],Target));
    }

    void Threat(const UObject* C, const FVector& Origin, const FString& Source, const FString& Attack)
    {
        if (auto* J = RogueJourney::Get(C))
        {
            J->ThreatOrigin = Origin;
            J->ThreatLabel = Source;
            J->LastAttack = Attack;
            J->ThreatTime = C->GetWorld()->GetTimeSeconds();
        }
    }

    void Hit(const UObject* C, float Absorbed, float Lost)
    {
        auto* J = RogueJourney::Get(C);
        auto* Hero = RogueSession::Player(C);
        if (!J || !Hero || (Absorbed<=0 && Lost<=0)) return;
        J->ImpactTime = C->GetWorld()->GetTimeSeconds();
        const bool Sourced=J->ImpactTime-J->ThreatTime<=.06f && !J->ThreatLabel.IsEmpty();
#if !UE_BUILD_SHIPPING
        UE_LOG(LogTemp,Display,TEXT("SURVEY_HIT time=%.3f source=\"%s\" attack=\"%s\" hp=%.2f->%.2f shield=%.2f->%.2f stamina=%.2f protected_until=%.3f hero=%s origin=%s"),
            J->ImpactTime,Sourced?*J->ThreatLabel:TEXT("环境"),Sourced?*J->LastAttack:TEXT(""),
            Hero->GetHealth()+Lost,Hero->GetHealth(),Hero->GetShield()+Absorbed,Hero->GetShield(),Hero->GetStamina(),
            Hero->GetHitProtectionUntil(),*Hero->GetActorLocation().ToCompactString(),
            Sourced?*J->ThreatOrigin.ToCompactString():TEXT("unknown"));
#endif
        if (!Sourced)
        {
            J->LastDamage = TEXT("受到环境伤害。留意地面预警，及时离开危险区。");
            J->LastImpact = Hero->GetActorLocation();
        }
        else
        {
            J->LastImpact = J->ThreatOrigin;
            const float Bearing = FRotator::NormalizeAxis((J->LastImpact-Hero->GetActorLocation()).Rotation().Yaw-Hero->GetControlRotation().Yaw);
            const TCHAR* Side = FMath::Abs(Bearing)<48 ? TEXT("正面") : FMath::Abs(Bearing)>132 ? TEXT("身后") : Bearing>0 ? TEXT("右侧") : TEXT("左侧");
            const bool bShot = J->LastAttack.Contains(TEXT("射")) || J->LastAttack.Contains(TEXT("箭")) || J->LastAttack.Contains(TEXT("弹"));
            const TCHAR* Advice=bShot ? TEXT("下次先借柱子挡住射线，再从侧面接近。") :
                TEXT("等预警锁定再向侧面闪避，利用收招空隙还击。");
            if (J->LastAttack.Contains(TEXT("圆震")))
                Advice=TEXT("脚下圆环锁定后，沿最近的边缘冲出去。护盾破裂时先留一次闪避。");
            else if (J->LastAttack.Contains(TEXT("支腿")))
                Advice=TEXT("机臂落下前，横穿条形预警的短边。留意下一次脚下圆震。");
            else if (J->LastAttack.Contains(TEXT("横扫")))
                Advice=TEXT("看到扇面先退到外沿，来不及撤离时迎着攻击闪避。");
            J->LastDamage = FString::Printf(TEXT("%s的%s从%s命中。%s，损失 %s 生命。\n%s"),
                *J->ThreatLabel,J->LastAttack.IsEmpty() ? TEXT("攻击") : *J->LastAttack,Side,
                Absorbed>0 ? (Hero->GetShield()<=0 ? TEXT("护盾被击穿") : TEXT("护盾吸收伤害")) : TEXT("护盾尚未恢复"),
                *RogueJourney::ResourceText(Lost),Advice);
        }
        J->LastImpactDirection = (J->LastImpact-Hero->GetActorLocation()).GetSafeNormal2D();
        J->ThreatTime = -100;
        if (auto* PC = RogueSession::Controller(C)) PC->PlayRumble(Lost>0 ? .42f : .19f);
    }
}
