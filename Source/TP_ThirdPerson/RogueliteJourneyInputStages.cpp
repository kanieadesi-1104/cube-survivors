#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteJourney.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"

void ARogueliteDungeonVerification::JourneyStage(double Now)
{
    using E = FRogueJourneyInput::EStep;
    using M = ERogueliteMenuScreen;
    auto& Probe = JourneyInput;
    auto* Session = RogueJourney::Get(this);
    const auto Page = PC->Page;
    const auto Screen = PC->GetMenuScreen();
    const auto ChosenRole = Probe.bGunner ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter;
    const auto Speed = [&]() { return Probe.bPad ? PC->Controls.LookSpeed : PC->Controls.Sensitivity; };
    const auto Focus = [&](int32 Index)
    {
        if (!Page || !Page->Items.IsValidIndex(Index)) { JourneyFail(TEXT("missing-menu-item")); return false; }
        if (Page->Focus == Index) return true;
        JourneyTap(EKeys::Down);
        Probe.ReadyAt = Now + .13;
        return false;
    };
    const auto Tap = [&](FKey KeyCode, E Next, double Delay = .15)
    {
        JourneyTap(KeyCode);
        JourneyAdvance(Next, Delay);
    };
    const auto Press = [&](FKey KeyCode, E Next, double Delay = .15)
    {
        Pulse(KeyCode);
        JourneyAdvance(Next, Delay);
    };
    switch (Probe.Step)
    {
    case E::FirstRun:
        if (!Page || Screen != M::Main || Page->bTitle || !PC->IsPaused() || Page->Focus != 0)
        { JourneyFail(TEXT("missing-first-run")); return; }
        Probe.bWasSubtitled = PC->Controls.bSubtitles;
        Tap(EKeys::Down, E::Caption);
        return;
    case E::Caption:
        if (!Page || Page->Focus != 1) { JourneyFail(TEXT("caption-focus")); return; }
        Tap(EKeys::Right, E::RestoreCaption);
        return;
    case E::RestoreCaption:
        if (!Page || Page->Focus != 1 || PC->Controls.bSubtitles == Probe.bWasSubtitled)
        { JourneyFail(TEXT("caption-toggle")); return; }
        JourneyTap(EKeys::Left);
        if (PC->Controls.bSubtitles != Probe.bWasSubtitled) { JourneyFail(TEXT("caption-restore")); return; }
        Tap(EKeys::Up, E::Title);
        return;
    case E::Title:
        if (!Page || Page->Focus != 0 || PC->UsingPad() != Probe.bPad) { JourneyFail(TEXT("first-run-input")); return; }
        Tap(EKeys::Enter, E::Options);
        return;
    case E::Options:
        if (!Page || !Page->bTitle || !Session->Profile.bIntroduced) { JourneyFail(TEXT("title")); return; }
        Probe.bSetup = true;
        if (Focus(2)) Tap(EKeys::Enter, E::Settings);
        return;
    case E::Settings:
        if (!Page || Screen != M::Settings || Page->Title != TEXT("设置")) { JourneyFail(TEXT("settings-root")); return; }
        if (Focus(2)) Tap(EKeys::Enter, E::CameraSettings);
        return;
    case E::CameraSettings:
        if (!Page || Screen != M::Settings || Page->Title != TEXT("操作与镜头")) { JourneyFail(TEXT("camera-page")); return; }
        if (!Focus(Probe.bPad ? 1 : 0)) return;
        Probe.LookSpeed = Speed();
        JourneyTap(EKeys::Right);
        if (Speed() <= Probe.LookSpeed) { JourneyFail(TEXT("camera-adjust")); return; }
        JourneyTap(EKeys::Left);
        if (!FMath::IsNearlyEqual(Speed(), Probe.LookSpeed)) { JourneyFail(TEXT("camera-restore")); return; }
        Tap(EKeys::Escape, E::CloseSettings);
        return;
    case E::CloseSettings:
        if (!Page || Page->Title != TEXT("设置") || Screen != M::Settings) { JourneyFail(TEXT("settings-return")); return; }
        Probe.bSettings = true;
        Tap(EKeys::Escape, E::SelectRole);
        return;
    case E::SelectRole:
    {
        if (!Page || !Page->bTitle || !FMath::IsNearlyEqual(Speed(), Probe.LookSpeed)) { JourneyFail(TEXT("settings-persistence")); return; }
        if (!Focus(0)) return;
        const auto PreviousRole = PC->GetSelectedMenuRole();
        JourneyTap(EKeys::Right);
        if (PreviousRole == PC->GetSelectedMenuRole()) { JourneyFail(TEXT("role-navigation")); return; }
        if (PC->GetSelectedMenuRole() != ChosenRole) JourneyTap(EKeys::Left);
        JourneyAdvance(E::StartCamp);
        return;
    }
    case E::StartCamp:
        if (!Page || !Page->bTitle || Page->Focus != 0 || PC->GetSelectedMenuRole() != ChosenRole)
        { JourneyFail(TEXT("role-selection")); return; }
        Tap(EKeys::Enter, E::CampReady, .3);
        return;
    case E::CampReady:
        if (!Mode->IsInCamp() || Mode->IsRunStarted() || !PC->IsGameplayInputAllowed() ||
            !Mode->UsesJourneyFlow() || Player->GetRole() != ChosenRole) { JourneyFail(TEXT("title-to-camp")); return; }
        Probe.Start = Player->GetActorLocation();
        Probe.StartView = PC->GetControlRotation();
        Probe.bCamp = true;
        JourneyAdvance(E::ApproachRange, 0.);
        return;
    case E::ApproachRange:
    {
        const FVector Delta = Player->GetActorLocation() - ARogueliteCamp::Origin();
        if (Delta.X < (Probe.bGunner ? -165. : -38.)) { Move(-Delta); return; }
        JourneyAdvance(E::Aim, .29);
        return;
    }
    case E::Aim:
    {
        if (Player->GetVelocity().Size2D() > 30.) return;
        ARogueliteEnemy* Target = nullptr;
        for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
            if (It->IsTrainingDummy() && It->GetActorLocation().Y < ARogueliteCamp::Origin().Y &&
                Mode->IsEnemyActiveForPlayer(*It)) { Target = *It; break; }
        if (!Target) { JourneyFail(TEXT("camp-range")); return; }
        if (Probe.bGunner) Key(EKeys::RightMouseButton, true);
        const auto Point = Target->GetHeadAimPoint();
        const auto LookAt = Player->ViewRotationTo(Point);
        AimView(LookAt);
        const auto Error = (LookAt - PC->GetControlRotation()).GetNormalized();
        if (FMath::Abs(Error.Yaw) > 2. || FMath::Abs(Error.Pitch) > 2.) return;
        if (Probe.bGunner && (!Player->IsManualAiming() || FVector::Dist(Player->GetManualAimPoint(), Point) > 115.)) return;
        if (!Probe.bGunner && !IsValid(Player->AutoTarget.Get())) return;
        Probe.AttackCount = Player->GetAcceptedAttackCount();
        Press(EKeys::LeftMouseButton, E::Practice, .48);
        return;
    }
    case E::Practice:
        if (Player->GetAcceptedAttackCount() <= Probe.AttackCount || Player->GetTrainingReadout().IsEmpty() ||
            Player->GetLastHitDamage() <= 0 || !Session->HasLesson(ChosenRole, ERogueLesson::Hit) ||
            !Session->HasLesson(ChosenRole, ERogueLesson::Move)) { JourneyFail(TEXT("camp-weapon-hit")); return; }
        Probe.bPractice = true;
        UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT PRACTICE device=%s gunner=%d damage=%.2f aimed=%d ammo=%d readout=%s"),
            Probe.Device(), Probe.bGunner, Player->GetLastHitDamage(), Player->IsManualAiming(),
            Player->GetMagazineAmmo(), *Player->GetTrainingReadout());
        if (Probe.bGunner)
        {
            if (!Session->HasLesson(ChosenRole,ERogueLesson::Aim) || Player->GetMagazineAmmo() >= Player->GetMagazineCapacity())
            { JourneyFail(TEXT("camp-manual-aim")); return; }
            Key(EKeys::RightMouseButton, false);
            Press(EKeys::R, E::PracticeReload);
        }
        else JourneyAdvance(E::Departure, .25);
        return;
    case E::PracticeReload:
        if (Player->IsReloading()) { Probe.bSawReload = true; return; }
        if (!Probe.bSawReload || Player->GetMagazineAmmo() != Player->GetMagazineCapacity() ||
            !Session->HasLesson(ChosenRole,ERogueLesson::Reload)) { JourneyFail(TEXT("camp-reload")); return; }
        JourneyAdvance(E::Departure);
        return;
    case E::Departure:
    {
        // Walk around the two targets. This area has no dungeon navmesh.
        const FVector Waypoints[] = {FVector(-50,340,0), FVector(465,340,0), FVector(990,0,0)};
        const FVector Local = Player->GetActorLocation() - ARogueliteCamp::Origin();
        if (Probe.Waypoint < 2 && FVector::Dist2D(Waypoints[Probe.Waypoint], Local) < 78.) ++Probe.Waypoint;
        const auto* Station = Cast<ARogueliteCampStation>(Player->FindNearbyInteractable());
        if (!Station || Station->GetKind() != 2 || Player->GetNearbyPrompt().IsEmpty())
        {
            Move(Waypoints[Probe.Waypoint] - Local);
            return;
        }
        if (Probe.Walked < 1100 || Probe.MaxYaw < 5 || Probe.MaxPitch < 2 || PC->UsingPad() != Probe.bPad)
        { JourneyFail(TEXT("camp-motion-or-camera")); return; }
        UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT GATE device=%s walked=%.1f yaw=%.2f pitch=%.2f prompt=%s"),
            Probe.Device(), Probe.Walked, Probe.MaxYaw, Probe.MaxPitch, *Station->GetPrompt());
        Press(EKeys::E, E::Checkpoint, .6);
        return;
    }
    case E::Checkpoint:
        if (!Mode->IsRunStarted() || Mode->IsInCamp() || Player->GetRole() != ChosenRole || !Session->IsRecording() ||
            !Session->Profile.Saved.Exists() || Session->Profile.Saved.Record.Room != 0 ||
            Session->Profile.Saved.Record.Id != Session->Active.Id || Dungeon->GetFloorNumber() != 1)
        { JourneyFail(TEXT("departure-checkpoint")); return; }
        Probe.Record = Session->Active.Id;
        Probe.bDeparted = true;
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_CLOCK defensive=1 dilation=%.2f"), UGameplayStatics::GetGlobalTimeDilation(GetWorld()));
        Press(EKeys::Tab, E::OpenMap);
        return;
    case E::OpenMap:
        if (!PC->IsPaused() || !PC->IsRoomMapVisible() || PC->MapSelection != Dungeon->GetCurrentRoomId())
        { JourneyFail(TEXT("open-map")); return; }
        Press(EKeys::Right, E::SelectRoom);
        return;
    case E::SelectRoom:
        if (!PC->IsRoomMapVisible() || PC->MapSelection == Dungeon->GetCurrentRoomId() ||
            !Dungeon->GetRooms().IsValidIndex(PC->MapSelection)) { JourneyFail(TEXT("map-navigation")); return; }
        Press(EKeys::Enter, E::PinRoom);
        return;
    case E::PinRoom:
        if (!PC->IsRoomMapVisible() || PC->PinnedRoom != PC->MapSelection) { JourneyFail(TEXT("map-pin")); return; }
        Press(EKeys::Tab, E::CloseMap);
        return;
    case E::CloseMap:
        if (PC->IsRoomMapVisible() || !PC->IsGameplayInputAllowed() || PC->PinnedRoom < 0)
        { JourneyFail(TEXT("map-close")); return; }
        Probe.bMap = true;
        Press(EKeys::Escape, E::Pause);
        return;
    case E::Pause:
        if (!Page || Screen != M::Pause || !PC->IsPaused()) { JourneyFail(TEXT("pause")); return; }
        Tap(EKeys::Escape, E::Resume);
        return;
    case E::Resume:
        if (!PC->IsGameplayInputAllowed() || PC->IsPaused()) { JourneyFail(TEXT("resume")); return; }
        Probe.bPause = true;
        JourneyAdvance(E::Run, 0.);
        return;
    case E::Run:
        if (Bought == 1 && !Probe.bBuild && !Page && PC->IsGameplayInputAllowed())
        {
            if (!Probe.bCompared || Player->GetRoute() != (Probe.bGunner ? ERogueRoute::Precision : ERogueRoute::Sweep))
            { JourneyFail(TEXT("selected-route-not-equipped")); return; }
            Press(EKeys::B, E::OpenBuild);
            return;
        }
        RoomInputTick(Now);
        return;
    case E::OpenBuild:
        if (!PC->IsPaused() || !Page || Page->Title != TEXT("本局构筑")) { JourneyFail(TEXT("build-open")); return; }
        if (Focus(1)) Tap(EKeys::Enter, E::InspectWeapon);
        return;
    case E::InspectWeapon:
        if (!Page || Page->Title != TEXT("武器家族") || Page->Items.Num() < 3) { JourneyFail(TEXT("weapon-page")); return; }
        Tap(EKeys::Escape, E::CloseWeapon);
        return;
    case E::CloseWeapon:
        if (!Page || Page->Title != TEXT("本局构筑")) { JourneyFail(TEXT("weapon-page-return")); return; }
        Tap(EKeys::Escape, E::CloseBuild);
        return;
    case E::CloseBuild:
        if (!PC->IsGameplayInputAllowed() || PC->IsPaused()) { JourneyFail(TEXT("build-close")); return; }
        Probe.bBuild = true;
        Probe.FirstWeapon = Player->GetWeaponIndex();
        Press(EKeys::Q, E::CycleAway, .38);
        return;
    case E::CycleAway:
        if (Probe.FirstWeapon == Player->GetWeaponIndex()) { JourneyFail(TEXT("weapon-swap")); return; }
        Press(EKeys::Q, E::CycleBack, .38);
        return;
    case E::CycleBack:
        if (Probe.FirstWeapon != Player->GetWeaponIndex()) { JourneyFail(TEXT("restore-weapon")); return; }
        Probe.bSwap = true;
        JourneyAdvance(E::Run, 0.);
        return;
    case E::Finale:
        if (!PC->IsPaused() || FMath::Abs(GetWorld()->GetTimeSeconds() - Probe.FrozenAt) > .02)
        { JourneyFail(TEXT("ending-combat-unpaused")); return; }
        if (Page && Screen == M::Cinematic)
        {
            Probe.SceneProgress = FMath::Max(Probe.SceneProgress, Page->SceneProgress);
            Probe.bSawSubtitle |= !Page->Subtitle.IsEmpty();
            return;
        }
        if (!Page || Screen != M::Result || PC->GetViewTarget() != Player || Probe.SceneProgress < .95f ||
            (Probe.bWasSubtitled && !Probe.bSawSubtitle) || Session->Profile.History.Num() != 1)
        { JourneyFail(TEXT("missing-finale-or-result")); return; }
        Probe.bEnding = true;
        Tap(EKeys::Enter, E::Credits, 1.);
        return;
    case E::Credits:
        if (!Page || Screen != M::Credits) { JourneyFail(TEXT("missing-credits")); return; }
        Probe.bCredits = true;
        Tap(EKeys::Escape, E::Results, .35);
        return;
    case E::Results:
        if (!Page || Screen != M::Result || Session->Profile.History.Num() != 1 ||
            Session->Profile.History[0].Id != Probe.Record) { JourneyFail(TEXT("result-return")); return; }
        // Travel comes exclusively from the result page's ordinary Back input.
        JourneyTap(EKeys::Escape);
        if (Session->Arrival != ERogueArrival::Camp) { JourneyFail(TEXT("return-rejected")); return; }
        JourneyAdvance(E::ReturnToCamp);
        return;
    case E::ReturnToCamp:
        return;
    }
}
