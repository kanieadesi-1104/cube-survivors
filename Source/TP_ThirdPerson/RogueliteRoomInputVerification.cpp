#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "UnrealClient.h"
#include "Framework/Application/SlateApplication.h"

void ARogueliteDungeonVerification::CaptureBuildFrame(const FString& Name)
{
    FString Directory;
    if (!FParse::Param(FCommandLine::Get(), TEXT("v6capture")) || !FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), Directory) || FScreenshotRequest::IsScreenshotRequested()) return;
    IFileManager::Get().MakeDirectory(*Directory, true);
    FScreenshotRequest::RequestScreenshot(Directory / (Name + TEXT(".png")), false, false);
    UE_LOG(LogTemp, Display, TEXT("BUILD_FRAME file=%s game=%.4f"), *Name, GetWorld()->GetTimeSeconds());
}
void ARogueliteDungeonVerification::ObserveBuildWave()
{
    const int32 Wave = Dungeon->GetWaveNumber();
    const int32 Alive = Dungeon->GetAliveEnemyCount(Destination);
    const float Time = GetWorld()->GetTimeSeconds();
    if (!Alive && LastWaveEmpty < 0) LastWaveEmpty = Time;
    if (Alive && (Wave != SeenWave || !WaveSize))
    {
        if (WaveSize) UE_LOG(LogTemp, Display, TEXT("BUILD_WAVE floor=%d room=%d wave=%d spawned=%d peak_engaged=%d gap=%.2f"), InputFloor, Destination, SeenWave, Mode->GetKillCount() - RecordedWaveKills, PeakEngaged, LastWaveEmpty < 0 ? 0 : Time-LastWaveEmpty);
        const auto& Room = Dungeon->GetRooms()[Destination];
        FString Types;
        for (uint8 Type : Room.EnemyTypes) Types += FString::Printf(TEXT("%d."), Type);
        UE_LOG(LogTemp, Display, TEXT("BUILD_PLAN floor=%d room=%d grid=%d,%d template=%d wave=%d types=%s"), InputFloor, Destination, Room.Grid.X, Room.Grid.Y, Room.TemplateIndex, Wave, *Types);
        SeenWave = Wave; WaveSize = Alive; RecordedWaveKills = Mode->GetKillCount(); PeakEngaged = 0; LastWaveEmpty = -1;
    }
    int32 Within = 0;
    for (const auto& Foe : Dungeon->GetRooms()[Destination].Enemies)
        if (Foe.IsValid() && Foe->IsAlive() && FVector::Dist2D(Player->GetActorLocation(), Foe->GetActorLocation()) <= 1000 && PC->LineOfSightTo(Foe.Get())) ++Within;
    PeakEngaged = FMath::Max(PeakEngaged, Within);
}

void ARogueliteDungeonVerification::RecordInputDamage(float Absorbed, float HealthLost)
{
    InputShieldLost += Absorbed;
    InputHealthLost += HealthLost;
}

void ARogueliteDungeonVerification::ObserveAbilityInput()
{
    using EPress = FRogueAbilityInputProbe::EPress;
    auto& Probe = AbilityInput;
    const auto& State = Player->Combat;
    const float Time = Player->CombatTime();
    const float Cooldown = Player->GetSkillCooldownRemaining();
    const bool bNewCast = State.SkillStarted > Probe.PriorSkill;
    if (Probe.Pending == EPress::Skill && bNewCast)
    {
        const float Applied = State.SkillReadyAt - State.SkillStarted;
        const bool bValid = Cooldown > 0 && FMath::IsNearlyEqual(Applied, Probe.ExpectedCooldown, .01f);
        Probe.bInvalid |= !bValid;
        ++Probe.SkillCasts;
        Probe.bWatchingSkill = true;
        Probe.Pending = EPress::None;
        UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT cast=skill role=%d floor=%d room=%d slot=%d key=%s cooldown=%.2f expected=%.2f valid=%d"),
            int32(Player->GetRole()), InputFloor, Destination, Player->GetSkillIndex(), JourneyInput.bPad ? TEXT("RB") : TEXT("C"), Applied, Probe.ExpectedCooldown, bValid);
    }
    else if (Probe.Pending == EPress::Cooldown && Time - Probe.PressAt >= .09f)
    {
        const bool bBlocked = !bNewCast && State.SkillReadyAt == Probe.PriorReady && Cooldown > 0;
        Probe.bInvalid |= !bBlocked;
        Probe.CooldownChecks += int32(bBlocked);
        Probe.Pending = EPress::None;
        UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT cooldown_probe key=%s remaining=%.2f blocked=%d"), JourneyInput.bPad ? TEXT("RB") : TEXT("C"), Cooldown, bBlocked);
    }
    else if (Probe.Pending == EPress::Burst && Player->GetBurstRemaining() > 0)
    {
        const int32 Spent = Probe.BeforeCharge - Player->GetBurstCharge();
        const bool bValid = Spent == Probe.Cost && Player->GetBurstCharge() == 0 &&
            FMath::IsNearlyEqual(State.BurstEnd - State.BurstStart, 4.f, .01f);
        Probe.bInvalid |= !bValid;
        ++Probe.BurstCasts;
        Probe.ChargeSpent += Spent;
        Probe.bWaitingForBurst = true;
        Probe.Pending = EPress::None;
        UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT cast=burst role=%d floor=%d room=%d key=%s before=%d after=%d cost=%d duration=%.2f valid=%d"),
            int32(Player->GetRole()), InputFloor, Destination, JourneyInput.bPad ? TEXT("LB") : TEXT("V"), Probe.BeforeCharge, Player->GetBurstCharge(),
            Probe.Cost, State.BurstEnd - State.BurstStart, bValid);
    }
    // A key sent just as a movement/attack lock begins is not evidence.
    // Let normal combat proceed, then retry with a fresh physical press.
    if (Probe.Pending != EPress::None && Time - Probe.PressAt > .4f)
    {
        UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT unaccepted=%d floor=%d room=%d"), int32(Probe.Pending), InputFloor, Destination);
        Probe.Pending = EPress::None;
        Probe.TryAfter = Time + .4f;
    }
    if (Probe.bWatchingSkill && State.SkillDamage > Probe.SkillBaseline)
    {
        Probe.bWatchingSkill = false;
        ++Probe.SkillHits;
        if (Probe.SkillHits == 1)
            UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT first_skill_hit=%.2f"), State.SkillDamage - Probe.SkillBaseline);
    }
    if (Probe.bWaitingForBurst && Player->IsBurstActive())
    {
        Probe.bWaitingForBurst = false;
        Probe.bInBurst = true;
        ++Probe.ActiveWindows;
        Probe.LastDamage = State.WeaponDamage;
        Probe.LastAttack = Player->GetAcceptedAttackCount();
    }
    if (Probe.bInBurst)
    {
        if (!Player->IsBurstActive()) { Probe.bInBurst = false; return; }
        Probe.ActiveAttacks += FMath::Max(0, Player->GetAcceptedAttackCount() - Probe.LastAttack);
        Probe.ActiveDamage += FMath::Max(0.f, State.WeaponDamage - Probe.LastDamage);
        Probe.LastDamage = State.WeaponDamage;
        Probe.LastAttack = Player->GetAcceptedAttackCount();
    }
}

bool ARogueliteDungeonVerification::ReportAbilityInput() const
{
    const auto& Probe = AbilityInput;
    const bool bPass = !Probe.bInvalid && Probe.SkillKeys >= Probe.SkillCasts + 1 &&
        Probe.SkillCasts > 0 && Probe.CooldownChecks > 0 && Probe.SkillHits > 0 &&
        Probe.BurstKeys >= Probe.BurstCasts && Probe.BurstCasts > 0 && Probe.ChargeSpent > 0 &&
        Probe.ActiveWindows > 0 && Probe.ActiveAttacks > 0 && Probe.ActiveDamage > 0;
    UE_LOG(LogTemp, Display, TEXT("ABILITY_INPUT TOTAL role=%d skill_keys=%d skill_casts=%d cooldown_checks=%d skill_hits=%d skill_damage=%.2f burst_keys=%d burst_casts=%d spent=%d active_windows=%d active_attacks=%d active_damage=%.2f valid=%d"),
        int32(Player->GetRole()), Probe.SkillKeys, Probe.SkillCasts, Probe.CooldownChecks, Probe.SkillHits,
        Player->Combat.SkillDamage, Probe.BurstKeys, Probe.BurstCasts, Probe.ChargeSpent,
        Probe.ActiveWindows, Probe.ActiveAttacks, Probe.ActiveDamage, bPass);
    return bPass;
}

void ARogueliteDungeonVerification::FinishRoomInput(bool Passed, const TCHAR* Reason)
{
#if !UE_BUILD_SHIPPING
    if (Player && Mode && Mode->IsRunOver()) Player->LogCombatTotals(true);
#endif
    if (JourneyInput.bEnabled)
    {
        if (Passed) JourneyEndCombat();
        else JourneyFail(Reason);
        return;
    }
    if (AbilityInput.bEnabled && !ReportAbilityInput() && Passed)
    {
        Passed = false;
        Reason = TEXT("missing-ability-input-evidence");
    }
    PC->PlayerInput->FlushPressedKeys();
    Phase = 999;
    UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V3 COMPLETE failures=%d reason=%s chests=%d kills=%d normal_attacks=%d floors_finished=%d"), Passed ? 0 : 1, Reason, Bought, Mode->GetKillCount(), Player->GetAcceptedAttackCount(), InputBosses);
    FPlatformMisc::RequestExitWithStatus(false, Passed ? 0 : 1);
}

bool ARogueliteDungeonVerification::PlanInputDetour(int32 SourceRoom)
{
    const auto& Rooms = Dungeon->GetRooms();
    for (int32 Candidate : Rooms[SourceRoom].Neighbors)
    {
        if (Rooms[Candidate].bMainRoute || Rooms[Candidate].Type != ERogueliteRoomType::Combat) continue;
        for (int32 Passage : Rooms[Candidate].Neighbors)
        {
            if (Rooms[Passage].Type != ERogueliteRoomType::Event && Rooms[Passage].Type != ERogueliteRoomType::Passage) continue;
            for (int32 Main : Rooms[Passage].Neighbors)
            {
                if (Main == SourceRoom || !Rooms[Main].bMainRoute || Rooms[Main].Type != ERogueliteRoomType::Combat ||
                    Rooms[Main].State != ERogueliteRoomState::Unvisited || !Rooms[Main].Neighbors.Contains(SourceRoom)) continue;
                DetourStart = SourceRoom; DetourBattle = Candidate; DetourPassage = Passage; DetourMain = Main;
                DetourStep = EDetour::ToBattle;
                UE_LOG(LogTemp, Display, TEXT("V7_DETOUR start=%d branch=%d passage=%d return_main=%d main_clears=%d"),
                    SourceRoom,Candidate,Passage,Main,Dungeon->GetClearedMainRooms());
                return true;
            }
        }
    }
    return false;
}

void ARogueliteDungeonVerification::RoomInputTick(double Now)
{
    if (Now - Started < .8) return;
    if (Weapons.bAdaptive && (!JourneyInput.Weapons.bEnabled || !JourneyInput.bEnabled))
    {
        FinishRoomInput(false, TEXT("weapontactics requires weaponinput and journeyinput or padinput"));
        return;
    }
    if (Weapons.Room.Id != INDEX_NONE) ObserveWeaponRoom();
    if (JourneyInput.Weapons.bEnabled && !JourneyInput.bEnabled)
    {
        FinishRoomInput(false, TEXT("weaponinput requires journeyinput or padinput"));
        return;
    }
    if (JourneyInput.Precision.bEnabled && (!JourneyInput.bEnabled || !JourneyInput.bGunner))
    {
        FinishRoomInput(false, TEXT("precisioninput requires a gunner journeyinput or padinput"));
        return;
    }
    if (JourneyInput.Branch.bEnabled && !JourneyInput.bEnabled)
    {
        FinishRoomInput(false, TEXT("branchinput requires journeyinput or padinput"));
        return;
    }
    AbilityInput.bEnabled = JourneyInput.bEnabled || FParse::Param(FCommandLine::Get(), TEXT("abilityinput"));
    if (AbilityInput.bEnabled)
    {
        if (!FParse::Param(FCommandLine::Get(), TEXT("fullinput")) || FParse::Param(FCommandLine::Get(), TEXT("v8firstfloor"))
            || FParse::Param(FCommandLine::Get(), TEXT("v8restart")))
        {
            FinishRoomInput(false, TEXT("abilityinput-requires-fullinput"));
            return;
        }
        if (Mode->IsRunStarted()) ObserveAbilityInput();
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("v8restart")))
    {
        // OpenLevel replaces this verifier. Only a weak reference crosses world travel.
        static bool bTravelRequested = false;
        static TWeakObjectPtr<UWorld> PriorWorld;
        if (!bTravelRequested)
        {
            PC->StartGame(ERogueliteRole::Swordfighter);
            Player->ReceiveEnemyHit(40.f);
            if (!Player->IsDead() || !Mode->IsRunOver() || Mode->DidWin())
            {
                FinishRoomInput(false, TEXT("lethal damage did not produce defeat"));
                return;
            }
            UE_LOG(LogTemp, Display, TEXT("V8_RESTART defeated on floor=%d"), Dungeon->GetFloorNumber());
            PriorWorld = GetWorld();
            bTravelRequested = true;
            PC->RestartGame();
            return;
        }
        if (PriorWorld.Get() == GetWorld()) return;
        const bool bFreshRun = Mode->IsRunStarted() && Player->GetRole() == ERogueliteRole::Swordfighter &&
            !Mode->IsRunOver() && Mode->GetKillCount() == 0 &&
            Player->GetLevel() == 1 && Player->GetHealth() == 6.f && Player->GetShield() == 5.f &&
            Player->GetGuardedHitCount() == 0 && Dungeon->GetFloorNumber() == 1;
        Player->ReceiveEnemyHit(2.f);
        FinishRoomInput(bFreshRun && Player->GetShield() == 3.f, TEXT("defeat-travel-fresh-same-role-run"));
        return;
    }
    FParse::Value(FCommandLine::Get(), TEXT("v6route="), WantedRoute);
    const bool Detour = FParse::Param(FCommandLine::Get(), TEXT("v7detour"));
    const bool BossOnly = FParse::Param(FCommandLine::Get(), TEXT("v6bosses"));
    const bool RankB = FParse::Param(FCommandLine::Get(), TEXT("v6rankb"));
    const bool Paid = FParse::Param(FCommandLine::Get(), TEXT("v6paid"));
    const bool FirstFloor = FParse::Param(FCommandLine::Get(), TEXT("v8firstfloor"));
    const bool FullRun = FirstFloor || FParse::Param(FCommandLine::Get(), TEXT("fullinput"));
    const bool DefensiveInput = JourneyInput.bEnabled || FParse::Param(FCommandLine::Get(), TEXT("v8defense"));
    if (DefensiveInput && Mode->IsRunStarted() && !Mode->IsRunOver())
    {
        // Crossing a phase threshold or locking a wedge is objective progress.
        // Damage, repeated input and partial or interrupted holds never reset the watch.
        bool bBossAdvanced = false;
        auto* Boss = Mode->GetBoss();
        if (IsValid(Boss))
        {
            if (InputTrackedBoss.Get() != Boss)
            {
                InputTrackedBoss = Boss;
                LastInputBossPhase = 1;
                LastInputLockedWedges = 0;
            }
            if (Boss->GetBossPhase() > LastInputBossPhase || Boss->GetLockedWedges() > LastInputLockedWedges)
            {
                LastInputBossPhase = FMath::Max(LastInputBossPhase, Boss->GetBossPhase());
                LastInputLockedWedges = FMath::Max(LastInputLockedWedges, Boss->GetLockedWedges());
                bBossAdvanced = true;
                UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_OBJECTIVE floor=%d boss_phase=%d locked_wedges=%d"),
                    Dungeon->GetFloorNumber(), LastInputBossPhase, LastInputLockedWedges);
            }
        }
        if (LastInputKillCount != Mode->GetKillCount() || LastInputPhase != Phase || bBossAdvanced)
        {
            LastInputKillCount = Mode->GetKillCount();
            LastInputPhase = Phase;
            LastInputAdvanceAt = Now;
        }
        if (Now - LastInputAdvanceAt > 120)
        {
            LogUnreachedEnemies();
            FinishRoomInput(false, TEXT("no kill or room objective progress in 120 seconds"));
            return;
        }
    }
    if (Now - Started > (JourneyInput.bEnabled ? 2100 : DefensiveInput && FullRun ? 1500 : 800) || Player->IsDead())
    {
        FinishRoomInput(false, Player->IsDead() ? TEXT("defeat") : TEXT("deadline")); return;
    }
    if (JourneyInput.Precision.Required() && Mode->IsRunStarted()) ObservePrecisionInput();
    if (JourneyInput.Branch.bEnabled && JourneyBranch(Now)) return;
    if (JourneyInput.Weapons.Required() && Dungeon->GetActiveRoomId()==INDEX_NONE && TryWeaponInput()) return;
    auto SlateKey=[this](FKey Code)
    {
        if (JourneyInput.bEnabled) { JourneyTap(Code); return; }
        auto& App=FSlateApplication::Get();
        const FKeyEvent Event(Code,FModifierKeysState(),0,false,0,0);
        App.ProcessKeyDownEvent(Event); App.ProcessKeyUpEvent(Event);
    };
    if (Mode->IsRunStarted() && !Mode->IsRunOver() && PC->Page)
    {
        if (Now<Deadline) return;
        if (JourneyInput.bEnabled && JourneyChoice(Now)) return;
        const auto Model=PC->Page;
        if (Model->Items.IsValidIndex(Model->Focus) && !Model->Items[Model->Focus].bEnabled)
        {
            SlateKey(EKeys::Down);
            return;
        }
        UE_LOG(LogTemp,Display,TEXT("ROOMINPUT_MENU screen=%d title=%s choice=%d"),int32(PC->GetMenuScreen()),*Model->Title,Model->Focus);
        SlateKey(EKeys::Enter);
        Deadline=Now+.18;
        return;
    }
    if (!Mode->IsRunStarted())
    {
        if (JourneyInput.bEnabled) { JourneyFail(TEXT("lost-active-expedition")); return; }
        if (FirstFloor && (BossOnly || Detour))
        { FinishRoomInput(false, TEXT("firstfloor requires the three main-room chests")); return; }
        const bool Gun = FParse::Param(FCommandLine::Get(), TEXT("gunner"));
        if (FParse::Param(FCommandLine::Get(),TEXT("v6menukeys")))
        {
            if (!FSlateApplication::IsInitialized()) { FinishRoomInput(false,TEXT("missing menu Slate application")); return; }
            auto& App=FSlateApplication::Get();
            auto Tap=[&App](FKey Code)
            {
                const FKeyEvent Event(Code,FModifierKeysState(),0,false,0,0);
                App.ProcessKeyDownEvent(Event); App.ProcessKeyUpEvent(Event);
            };
            if (PC->Page && !PC->Page->bTitle) Tap(EKeys::Enter);
            Tap(Gun ? EKeys::Two : EKeys::One); Tap(EKeys::Enter);
            if (Mode->IsInCamp()) PC->DepartCamp();
            if (!Mode->IsRunStarted() || (Player->GetRole()==ERogueliteRole::Gunner) != Gun)
            { FinishRoomInput(false,TEXT("menu keyboard selection or start failed")); return; }
            UE_LOG(LogTemp,Display,TEXT("BUILD_MENU real_slate_keys=%s,Enter"),Gun?TEXT("2"):TEXT("1"));
        }
        else PC->StartGame(Gun ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
#if !UE_BUILD_SHIPPING
        Player->bDisableRouteForComparison = WantedRoute && FParse::Param(FCommandLine::Get(), TEXT("v6baseline"));
#endif
        if (!FullRun && !Gun && FParse::Param(FCommandLine::Get(), TEXT("startingknife"))) Player->EquipWeapon(1);
        if (!DefensiveInput && !FirstFloor && (FullRun || WantedRoute)) UGameplayStatics::SetGlobalTimeDilation(GetWorld(), 2.f);
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_CLOCK defensive=%d dilation=%.2f"), DefensiveInput,
            UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
        return;
    }
    if (Now >= NextLog)
    {
        NextLog = Now + 5;
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V3 PROGRESS floor=%d phase=%d room=%d active=%d wave=%d kills=%d attacks=%d health=%.1f shield=%.1f loc=%s"),
            Dungeon->GetFloorNumber(), Phase, Dungeon->GetCurrentRoomId(), Dungeon->GetActiveRoomId(), Dungeon->GetWaveNumber(), Mode->GetKillCount(), Player->GetAcceptedAttackCount(), Player->GetHealth(), Player->GetShield(), *Player->GetActorLocation().ToString());
    }
    if (Phase == 5)
    {
        if (Now >= EndMediaAt) FinishRoomInput(true, TEXT("walk-fight-loot"));
        return;
    }
    const float MediaTime = GetWorld()->GetTimeSeconds();
    if (bRecordingRoute)
    {
        if (Player->GetRouteTriggers() && StopRecordingAt < 0) StopRecordingAt = MediaTime + 2.f;
        if (StopRecordingAt >= 0 && MediaTime >= StopRecordingAt) bRecordingRoute = false;
        else if (MediaTime >= NextMovie && !FScreenshotRequest::IsScreenshotRequested()
            && !(Phase==3 && bPreviewChosen && !bPreviewCaptured && Now>=Deadline))
        {
            CaptureBuildFrame(FString::Printf(TEXT("room2-%04d"),MovieFrame++));
            NextMovie = MediaTime + .12f;
        }
    }
    // The boss chest broadcasts on completion and the director can replace the room array
    // before this post-physics observer runs. Check the transition before touching old room IDs.
    const int32 Floor = Dungeon->GetFloorNumber();
    const int32 ExtraChests = int32(Detour) + int32(JourneyInput.Branch.bEnabled);
    if (FullRun && Floor==4 && InputFloor==4 && Mode->IsRunOver())
    {
        const bool Won=Mode->DidWin() && !Player->IsDead() && InputBosses==3 && Bought==(BossOnly?1:4)*3+ExtraChests &&
            (!JourneyInput.Branch.bEnabled || JourneyInput.Branch.Stage==FRogueJourneyInput::FBranch::EStage::Complete) &&
            (!Detour || DetourStep==EDetour::Finished) &&
            (!WantedRoute || (int32(Player->GetRoute())==WantedRoute && Player->GetAdvance()==(RankB?2:1))) && (!BossOnly || !Player->GetGoldSpent());
        FinishRoomInput(Won,Won?TEXT("three-regions-three-wedges-core-victory"):TEXT("incomplete core victory"));
        return;
    }
    if (FullRun && InputFloor != 0 && (Floor != InputFloor || Mode->IsRunOver()))
    {
        if (!bInputBossChest || Phase != 4 || Bought != (BossOnly ? InputFloor - 1 : (InputFloor - 1) * 4 + 3 + ExtraChests))
        {
            FinishRoomInput(false, TEXT("unexpected floor transition")); return;
        }
        ++Bought;
        ++InputBosses;
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V3 PASS cleared floor=%d chests=%d kills=%d"), InputFloor, Bought, Mode->GetKillCount());
        if (Mode->IsRunOver()) { FinishRoomInput(false,TEXT("run ended before the final arena"));return; }
        if (Floor != InputFloor + 1) { FinishRoomInput(false, TEXT("skipped floor")); return; }
        Chest.Reset(); Path.Reset(); Destination = INDEX_NONE; InputFloor = 0;
        bInputBossChest = false; Phase = 0; NextPathAt = NextGunnerPlan = 0;
        Move(FVector::ZeroVector);
    }
    if (Detour && Floor == 1 && DetourStep != EDetour::Before && DetourStep != EDetour::Finished)
    {
        const int32 Here = Dungeon->GetCurrentRoomId();
        const bool Allowed = DetourStep == EDetour::ToBattle ? (Here == DetourStart || Here == DetourBattle) :
            DetourStep == EDetour::ToPassage ? (Here == DetourBattle || Here == DetourPassage) :
            (Here == DetourPassage || Here == DetourMain);
        if (!Allowed) { FinishRoomInput(false,TEXT("detour crossed an unintended room")); return; }
        if (DetourStep == EDetour::ToPassage)
        {
            const auto& Passage = Dungeon->GetRooms()[DetourPassage];
            if (!WalkTo(Passage.Center,155)) return;
            if (Here != DetourPassage || (Passage.Type!=ERogueliteRoomType::Event && Passage.Type!=ERogueliteRoomType::Passage) || Passage.WaveCount ||
                Dungeon->GetAliveEnemyCount(DetourPassage) || Passage.RewardCount || Dungeon->GetActiveRoomId() != INDEX_NONE)
            { FinishRoomInput(false,TEXT("passage was not a quiet walkable crossing")); return; }
            DetourStep = EDetour::ToMain;
            UE_LOG(LogTemp,Display,TEXT("V7_DETOUR traversed quiet_room=%d waves=0 rewards=0 at=%s"),Here,*Player->GetActorLocation().ToString());
        }
    }
    if (Phase == 0)
    {
        if (!InputFloor && !Dungeon->ValidateNavigation()) return;
        InputFloor = Floor;
        Destination = INDEX_NONE;
        for (const auto& Room : Dungeon->GetRooms())
            if (Room.bMainRoute && Room.Type == ERogueliteRoomType::Combat && Room.State == ERogueliteRoomState::Unvisited) { Destination = Room.Id; break; }
        if (Detour && DetourStep == EDetour::ToBattle) Destination = DetourBattle;
        if (Detour && DetourStep == EDetour::ToMain) Destination = DetourMain;
        if (JourneyInput.Branch.Stage == FRogueJourneyInput::FBranch::EStage::Elite) Destination = 6;
        if (FullRun && Destination == INDEX_NONE && Dungeon->IsBossUnlocked())
            for (const auto& Room : Dungeon->GetRooms())
                if (Room.Type == ERogueliteRoomType::Boss && !Room.bRewardGranted) { Destination = Room.Id; break; }
        if (!Dungeon->GetRooms().IsValidIndex(Destination)) { FinishRoomInput(false, TEXT("missing route")); return; }
        KillsBefore = Mode->GetKillCount();
        InputAttacksBefore = Player->GetAcceptedAttackCount();
        bPreviewChosen = bPreviewCaptured = false;
        SeenWave = WaveSize = PeakEngaged = 0; LastWaveEmpty = -1;
        Phase = 1;
    }
    const auto& Room = Dungeon->GetRooms()[Destination];
    if (Phase==4 && bInputBossChest && Dungeon->IsRewardClaimed(Destination))
    {
        if (WalkTo(RogueRegion::ServicePoint(Room),225) && Now>=Deadline && !Dungeon->GetInteractionHint().IsEmpty())
        { Pulse(EKeys::E); Deadline=Now+.24; }
        return;
    }
    if (Phase == 1)
    {
        if (Dungeon->IsFinalArena() && Dungeon->GetActiveRoomId()==INDEX_NONE)
        {
            if (WalkTo(RogueRegion::ServicePoint(Room),225) && Now>=Deadline && !Dungeon->GetInteractionHint().IsEmpty())
            { Pulse(EKeys::E); Deadline=Now+.24; }
            return;
        }
        if (Room.State == ERogueliteRoomState::Unvisited)
        {
            WalkTo(Room.Center, 100); return;
        }
        Move(FVector::ZeroVector);
        if (Room.State != ERogueliteRoomState::Combat) return;
        Phase = 2;
        if (JourneyInput.Weapons.bEnabled) BeginWeaponRoom();
        if (Detour && Floor == 1 && (DetourStep == EDetour::ToBattle || DetourStep == EDetour::ToMain))
        {
            if (Dungeon->GetCurrentRoomId()!=Destination || Dungeon->GetActiveRoomId()!=Destination || Dungeon->GetClearedMainRooms()!=1)
            { FinishRoomInput(false,TEXT("detour arrived without matching battle or bypassed the main route")); return; }
            if (DetourStep == EDetour::ToMain)
            {
                DetourStep=EDetour::Finished;
                UE_LOG(LogTemp,Display,TEXT("V7_DETOUR rejoined main_room=%d via_passage=%d actual_chests=%d at=%s"),
                    Destination,DetourPassage,Bought,*Player->GetActorLocation().ToString());
            }
            else UE_LOG(LogTemp,Display,TEXT("V7_DETOUR entered branch=%d via_main=%d at=%s"),
                Destination,DetourStart,*Player->GetActorLocation().ToString());
        }
        if (!FullRun || FirstFloor || WantedRoute)
        {
            StartTriggers = Player->GetRouteTriggers(); StartReloads = Player->GetReloadCount();
            StartStaminaSpent = Player->GetStaminaSpent(); StartCoins = Player->GetGoldCollected();
            StartSpend = Player->GetGoldSpent(); StartDrops = Mode->GetGoldDropped();
            InputShieldLost = InputHealthLost = InputShieldAtLastKill = InputHealthAtLastKill = 0;
            InputFightStart = GetWorld()->GetTimeSeconds();
            InputObservedKills = Mode->GetKillCount();
            Player->OnDamageReceived.AddUObject(this, &ARogueliteDungeonVerification::RecordInputDamage);
        }
    }
    if (Phase == 2)
    {
        if ((!FullRun || FirstFloor || WantedRoute) && Mode->GetKillCount() > InputObservedKills)
        {
            InputLastKillAt = GetWorld()->GetTimeSeconds();
            InputObservedKills = Mode->GetKillCount();
            InputShieldAtLastKill = InputShieldLost;
            InputHealthAtLastKill = InputHealthLost;
        }
        if (Room.State == ERogueliteRoomState::Combat)
        {
            if (Dungeon->IsFinalArena() && IsValid(Mode->GetBoss()))
            {
                FVector Wedge;
                if (Mode->GetBoss()->GetWedgeTarget(Wedge))
                {
                    if (Weapons.Active()) ReleaseWeaponSight();
                    Key(EKeys::RightMouseButton,false);Key(EKeys::LeftMouseButton,false);
                    if (Mode->GetBoss()->IsWithinWedge())
                    {
                        Move(FVector::ZeroVector);
                        const bool bRelease = Mode->GetBoss()->RequiresWedgeRelease();
                        if (bRelease && Held.Contains(EKeys::E))
                            UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_WEDGE release_after_hit index=%d"),
                                Mode->GetBoss()->GetLockedWedges() + 1);
                        Key(EKeys::E, !bRelease);
                    }
                    else { Key(EKeys::E,false);WalkTo(Wedge,75); }
                    return;
                }
                Key(EKeys::E,false);
            }
            if (!AbilityInput.bEnabled && Player->IsBurstUnlocked() && Player->GetBurstCharge()>=Player->GetBurstCost() && Player->GetBurstRemaining()<=0) Pulse(EKeys::V);
            if (Player->GetRole() == ERogueliteRole::Gunner && Player->GetMagazineAmmo() == 0 && !Player->IsReloading()) Pulse(EKeys::R);
            if (WantedRoute)
            {
                ObserveBuildWave();

            }
            Combat(); return;
        }
        if (!Room.bRewardGranted) { Move(FVector::ZeroVector); return; }
        const bool Boss = Room.Type == ERogueliteRoomType::Boss;
        if (Mode->GetKillCount() - KillsBefore < (Boss ? 1 : 3) || Room.RewardCount != 1 || Player->GetAcceptedAttackCount() <= InputAttacksBefore)
        {
            FinishRoomInput(false, TEXT("missing combat or reward")); return;
        }
        bInputBossChest = Boss;
        Key(EKeys::RightMouseButton, false); Key(EKeys::LeftMouseButton, false);
        if (!FullRun || FirstFloor || WantedRoute)
        {
            Player->OnDamageReceived.RemoveAll(this);
            UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V4 METRICS weapon=%d game_seconds=%.3f shield_damage=%.2f health_damage=%.2f attacks=%d kills=%d"),
                Player->GetWeaponIndex(), InputLastKillAt - InputFightStart, InputShieldAtLastKill, InputHealthAtLastKill,
                Player->GetAcceptedAttackCount() - InputAttacksBefore, Mode->GetKillCount() - KillsBefore);
        }
        if (WantedRoute)
        {
            UE_LOG(LogTemp, Display, TEXT("BUILD_WAVE floor=%d room=%d wave=%d spawned=%d peak_engaged=%d gap=0 final=1"), Floor, Destination, SeenWave, Mode->GetKillCount()-RecordedWaveKills, PeakEngaged);
            UE_LOG(LogTemp, Display, TEXT("BUILD_ROOM floor=%d room=%d route=%d rank=%d seconds=%.3f shield=%.2f hp=%.2f stamina=%.1f reloads=%d triggers=%d dropped=%d collected=%d spent=%d kills=%d"),
                Floor, Destination, int32(Player->GetRoute()), Player->GetAdvance(), InputLastKillAt-InputFightStart, InputShieldAtLastKill, InputHealthAtLastKill,
                Player->GetStaminaSpent()-StartStaminaSpent, Player->GetReloadCount()-StartReloads, Player->GetRouteTriggers()-StartTriggers, Mode->GetGoldDropped()-StartDrops,
                Player->GetGoldCollected()-StartCoins, Player->GetGoldSpent()-StartSpend, Mode->GetKillCount()-KillsBefore);
        }
        if (BossOnly && !Boss) { Phase = 0; Destination = INDEX_NONE; return; }
        Phase = 3;
    }
    if (Phase == 3)
    {
        if (!Chest.IsValid())
        {
            for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It)
                if (It->CanInteract() && FVector::Dist2D(It->GetActorLocation(), Room.Center) < Room.HalfExtent.X) { Chest = *It; break; }
        }
        if (!Chest.IsValid()) return;
        if (!Chest->CanInteract()) { Move(FVector::ZeroVector); Phase = 4; return; }
        if (WalkTo(Chest->GetActorLocation(), 185) && Now >= Deadline)
        {
            if (WantedRoute && !bPreviewChosen)
            {
                const auto Kind = Player->QuoteChest(Chest->GetTier(), Mode->GetRunSeed(), Floor, Destination, bInputBossChest).Kind;
                const bool Alternate = Kind == ERogueOfferKind::Route ? (WantedRoute == 2 || WantedRoute == 4) :
                    Kind == ERogueOfferKind::Advance ? RankB : Kind == ERogueOfferKind::Supply && Paid && !bInputBossChest && Player->GetGold() >= 40*(1+FMath::Min(2,Player->GetPaidPurchases()));
                if (Alternate) Pulse(EKeys::F);
                bPreviewChosen = true;
                if (Floor == 1 && Destination == 1 && FParse::Param(FCommandLine::Get(), TEXT("v6capture")))
                    bRecordingRoute = true;
                Deadline = Now + .35; return;
            }
            if (FParse::Param(FCommandLine::Get(), TEXT("v6capture")) && Floor == 1 && !bPreviewCaptured && (Destination == 1 || Destination == 3))
            {
                if (FScreenshotRequest::IsScreenshotRequested()) return;
                CaptureBuildFrame(Destination == 1 ? TEXT("free-route") : TEXT("paid-before"));
                bPreviewCaptured = true;
                Deadline = Now + .2; return;
            }
            Pulse(EKeys::E); Deadline = Now + .3;
        }
        return;
    }
    if (Phase == 4 && !Chest.IsValid() && !bInputBossChest)
    {
        ++Bought;
        const bool ClearedRoom = Room.State == ERogueliteRoomState::Cleared && Room.RewardCount == 1 && Player->GetHealth() > 0;
        if (WantedRoute)
        {
            UE_LOG(LogTemp, Display, TEXT("BUILD_OPEN floor=%d room=%d route=%d rank=%d weapon=%d spent=%d wallet=%d"), Floor, Destination, int32(Player->GetRoute()), Player->GetAdvance(), Player->GetWeaponIndex(), Player->GetGoldSpent()-StartSpend, Player->GetGold());
            if (Floor == 1 && Destination == 3 && Paid) CaptureBuildFrame(TEXT("paid-after"));
        }
        if (!ClearedRoom || (!FullRun && (!WantedRoute || Destination == 3)))
        {
            const bool Correct = !WantedRoute || (int32(Player->GetRoute()) == WantedRoute && Player->GetAdvance() == (RankB ? 2 : 1));
            if (ClearedRoom && Correct && FParse::Param(FCommandLine::Get(), TEXT("v6capture")))
            { EndMediaAt = Now + .6; Phase = 5; return; }
            FinishRoomInput(ClearedRoom && Correct, TEXT("walk-fight-loot")); return;
        }
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V3 PASS opened floor=%d room=%d waves=%d chests=%d"), Floor, Destination, Room.WaveCount, Bought);
        if (FirstFloor && Bought == 3)
        {
            const bool bCorrectRoute = !WantedRoute || (int32(Player->GetRoute()) == WantedRoute && Player->GetAdvance() == (RankB ? 2 : 1));
            const bool bPassed = Floor == 1 && Dungeon->GetClearedMainRooms() == 3 && Dungeon->IsBossUnlocked() && bCorrectRoute;
            FinishRoomInput(bPassed, TEXT("first-floor-three-main-chests"));
            return;
        }
        if (Detour && Floor==1 && DetourStep==EDetour::Before && Bought==1)
        {
            if (!Room.bMainRoute || !PlanInputDetour(Destination))
            { FinishRoomInput(false,TEXT("first room has no optional battle and passage back to main route")); return; }
        }
        else if (Detour && DetourStep==EDetour::ToBattle)
        {
            if (Destination!=DetourBattle || Room.bMainRoute || Bought!=2 || Dungeon->GetClearedMainRooms()!=1 || !ClearedRoom)
            { FinishRoomInput(false,TEXT("detour failed to award exactly one extra branch chest")); return; }
            DetourStep=EDetour::ToPassage;
            UE_LOG(LogTemp,Display,TEXT("V7_DETOUR branch_looted room=%d kills=%d waves=%d chests=%d main_clears=1"),
                Destination,Mode->GetKillCount()-KillsBefore,Room.WaveCount,Bought);
        }
        Chest.Reset(); Destination = INDEX_NONE; Phase = 0; NextPathAt = NextGunnerPlan = 0;
    }
}
