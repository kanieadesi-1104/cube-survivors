#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/CoreDelegates.h"
#include "Misc/Parse.h"
#include "Widgets/SWidget.h"

namespace RogueMenus
{
    TOptional<ERogueliteRole> PendingRestartRole;
    bool IsLegacyVerification()
    {
#if !UE_BUILD_SHIPPING
        if (FParse::Param(FCommandLine::Get(),TEXT("pressureaudit"))) return true;
        for (const TCHAR* Flag : { TEXT("mvpverify"), TEXT("navverify"), TEXT("combatverify"), TEXT("fullverify"),
            TEXT("routeverify"), TEXT("loadverify"), TEXT("feelverify") })
            if (FParse::Param(FCommandLine::Get(),Flag)) return true;
#endif
        return false;
    }
}

void ARoguelitePlayerController::InitializeMenuFlow()
{
    LoadControlSettings();
    UnfocusHandle=FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this,&ARoguelitePlayerController::LoseFocus);
    auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (auto* J=RogueJourney::Get(this))
    {
        SelectedMenuRole=J->CampRole;
        if (J->Arrival==ERogueArrival::Camp)
        {
            J->Arrival=ERogueArrival::Title;
            BeginAdventure();
            if (J->PendingPreview>=0 && GM)
            {
                GM->StartTraining(ERogueliteEnemyType(J->PendingPreview));
                J->PendingPreview=-1;
            }
            return;
        }
        if (GM && J->Arrival==ERogueArrival::Retry)
        {
            GM->BeginRecordedRun(SelectedMenuRole,J->PendingSeed);
            ResumeGame();
            return;
        }
        if (GM && J->Arrival==ERogueArrival::Restore)
        {
            GM->RestoreAdventure();
            return;
        }
    }
    if (RogueMenus::PendingRestartRole.IsSet())
    {
        const auto RestartRole=RogueMenus::PendingRestartRole.GetValue();
        RogueMenus::PendingRestartRole.Reset();
        StartGame(RestartRole);
    }
    else if (RogueMenus::IsLegacyVerification() || (GM && GM->IsCombatTrial())) StartGame(ERogueliteRole::Swordfighter);
    else ShowMainMenu();
}

void ARoguelitePlayerController::EndPlay(const EEndPlayReason::Type Reason)
{
    FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(UnfocusHandle);
    ResetActions();
    RemoveMenuWidget();
    Page.Reset();
    Super::EndPlay(Reason);
}

bool ARoguelitePlayerController::IsGameplayInputAllowed() const
{
    const auto* GM=GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
    return MenuScreen==ERogueliteMenuScreen::None && !bRoomMapVisible && GM && (GM->IsRunStarted() || GM->IsInCamp()) &&
        !GM->IsRunOver() && !IsPaused();
}

void ARoguelitePlayerController::SetMenuScreen(ERogueliteMenuScreen Screen)
{
    using E=ERogueliteMenuScreen;
    if (Screen!=E::Choice) RestoreGameView();
    if (Screen==E::None) Page.Reset();
    else if (Screen==E::RegionComplete) Page=RogueUI::Region(*this);
    else if (Screen==E::Result) Page=RogueUI::Result(*this);
    ResetActions();
    bRoomMapVisible=false;
    MenuScreen=Screen;
    if (PlayerInput) PlayerInput->FlushPressedKeys();
    bShowMouseCursor=Screen!=E::None;
    if (Screen==E::None)
    {
        RemoveMenuWidget();
        FInputModeGameOnly InputMode;
        InputMode.SetConsumeCaptureMouseDown(false);
        SetInputMode(InputMode);
        if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
    }
    else
    {
        SetPause(true);
        RefreshMenuWidget();
    }
    UE_LOG(LogTemp,Display,TEXT("MVP_MENU screen=%d paused=%d title=%s"),int32(Screen),IsPaused(),Page ? *Page->Title : TEXT(""));
}

void ARoguelitePlayerController::ShowPage(TSharedPtr<FExpeditionPage> NewPage, ERogueliteMenuScreen Screen)
{
    if (!NewPage) return;
    NewPage->Focus=FMath::Clamp(NewPage->Focus,0,FMath::Max(0,NewPage->Items.Num()-1));
    // A preference change replaces the widget. Keep its navigation timing
    // across that replacement so holding a stick cannot scroll once per frame.
    if (Page)
    {
        NewPage->StickRepeatAt=Page->StickRepeatAt;
        if (NewPage->Title==Page->Title && NewPage->Kicker==Page->Kicker && NewPage->Items.Num()==Page->Items.Num())
            NewPage->FirstVisible=Page->FirstVisible;
    }
    Page=MoveTemp(NewPage);
    SetMenuScreen(Screen);
}

void ARoguelitePlayerController::FocusPage(int32 Index)
{
    // Callbacks may restore a focus or move the route cursor. Guard entry
    // into callbacks (accept/back/adjust), not the non-dispatching focus write.
    if (!Page || Page->Items.IsEmpty()) return;
    const int32 Next=(Index+Page->Items.Num())%Page->Items.Num();
    if (Next==Page->Focus) return;
    Page->Focus=Next;
    RogueExpedition::Sound(this,TEXT("Select"));
}

void ARoguelitePlayerController::AcceptPage(int32 Index)
{
    const auto Model=Page;
    if (!Model || bSelecting || !Model->Accept || !Model->Items.IsValidIndex(Index)) return;
    if (!Model->Items[Index].bEnabled) { RogueExpedition::Sound(this,TEXT("Locked")); return; }
    TGuardValue<bool> Guard(bSelecting,true);
    Model->Focus=Index;
    RogueExpedition::Sound(this,TEXT("Confirm"));
    Model->Accept(Index);
}
void ARoguelitePlayerController::BackPage()
{
    const auto Model=Page;
    if (!Model || !Model->Cancel || bSelecting) return;
    TGuardValue<bool> Guard(bSelecting,true);
    RogueExpedition::Sound(this,TEXT("Back"));
    Model->Cancel();
}

void ARoguelitePlayerController::AdjustPage(int32 Delta)
{
    const auto Model=Page;
    if (!Model || bSelecting || Model->Items.IsEmpty()) return;
    if (!Model->Adjust) { FocusPage(Model->Focus+Delta); return; }
    if (!Model->Items.IsValidIndex(Model->Focus) || !Model->Items[Model->Focus].bEnabled)
    {
        RogueExpedition::Sound(this,TEXT("Locked"));
        return;
    }
    TGuardValue<bool> Guard(bSelecting,true);
    RogueExpedition::Sound(this,TEXT("Select"));
    Model->Adjust(Model->Focus,Delta);
}

void ARoguelitePlayerController::RefreshMenuWidget()
{
    RemoveMenuWidget();
    if (!Page || !IsLocalController() || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized()) return;
    MenuWidget=RogueUI::CreateWidget(*this);
    GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(),100);
    FInputModeUIOnly InputMode;
    InputMode.SetWidgetToFocus(MenuWidget);
    InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
    SetInputMode(InputMode);
    FSlateApplication::Get().SetKeyboardFocus(MenuWidget,EFocusCause::SetDirectly);
}

void ARoguelitePlayerController::RemoveMenuWidget()
{
    if (MenuWidget.IsValid() && GEngine && GEngine->GameViewport)
        GEngine->GameViewport->RemoveViewportWidgetContent(MenuWidget.ToSharedRef());
    MenuWidget.Reset();
}

void ARoguelitePlayerController::SelectMenuRole(ERogueliteRole NewRole)
{
    SelectedMenuRole=NewRole;
    if (auto* J=RogueJourney::Get(this))
    {
        J->CampRole=NewRole;
        if (!J->IsRecording() && !J->Profile.Saved.Exists())
        {
            J->Profile.Setup.Role=int32(NewRole);
            if (!J->Profile.Setup.CanTrack(J->Profile.Setup.Goal)) J->Profile.Setup.Goal=0;
        }
    }
}

void ARoguelitePlayerController::StartGame(ERogueliteRole ChosenRole)
{
    if (auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
    {
        if (GM->IsRunStarted()) return;
        SelectedMenuRole=ChosenRole;
        SetPause(false);
        SetMenuScreen(ERogueliteMenuScreen::None);
        GM->StartRun(ChosenRole);
    }
}

void ARoguelitePlayerController::ShowMainMenu()
{
    ResetActions();
    RogueMenus::PendingRestartRole.Reset();
    auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    auto* J=RogueJourney::Get(this);
    if (GM && (GM->IsRunStarted() || GM->IsInCamp()))
    {
        if (J && GM->UsesJourneyFlow())
        {
            if (J->bDirty && !J->Save()) return;
            J->Active={};
            J->Arrival=ERogueArrival::Title;
        }
        if (auto* Hero=GetRoguelitePawn()) Hero->SetRunActive(false);
        MenuScreen=ERogueliteMenuScreen::Main;
        RemoveMenuWidget();
        SetPause(false);
        UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")),true,TEXT("trial=0"));
        return;
    }
    if (GM) GM->StageCamp();
    if (J && !J->bReadOnly && !J->Profile.bIntroduced && !J->Profile.Saved.Exists()) RogueUI::FirstRun(*this);
    else ShowPage(RogueUI::Home(*this),ERogueliteMenuScreen::Main);
}

void ARoguelitePlayerController::ShowPauseMenu()
{
    const auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (GM && !GM->IsRunOver() && (GM->IsRunStarted() || GM->IsInCamp()))
        ShowPage(RogueUI::Pause(*this),ERogueliteMenuScreen::Pause);
}

void ARoguelitePlayerController::ShowSettings()
{
    if (MenuScreen!=ERogueliteMenuScreen::Main && MenuScreen!=ERogueliteMenuScreen::Pause) return;
    SettingsReturnMenu=MenuScreen;
    ShowPage(RogueUI::Settings(*this),ERogueliteMenuScreen::Settings);
}
void ARoguelitePlayerController::BackFromSettings()
{
    SaveControlSettings();
    if (SettingsReturnMenu==ERogueliteMenuScreen::Pause) ShowPauseMenu();
    else ShowMainMenu();
    if (Page)
    {
        const int32 I=Page->Items.IndexOfByPredicate([](const FExpeditionOption& Item){return Item.Title==TEXT("设置");});
        if (I!=INDEX_NONE) FocusPage(I);
    }
}
void ARoguelitePlayerController::ShowBuild() { RogueUI::Build(*this,false); }

void ARoguelitePlayerController::ResumeGame()
{
    const auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!GM || (!GM->IsRunStarted() && !GM->IsInCamp()) || GM->IsRunOver()) return;
    SetMenuScreen(ERogueliteMenuScreen::None);
    const auto* Hero=GetRoguelitePawn();
    SetPause(Hero && Hero->HasPendingUpgrade());
}

void ARoguelitePlayerController::RestartGame()
{
    ResetActions();
    RogueMenus::PendingRestartRole=GetRoguelitePawn()?GetRoguelitePawn()->GetRole():ERogueliteRole::Swordfighter;
    const auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const FString Options=GM && GM->IsCombatTrial()?TEXT("trial=1"):TEXT("trial=0");
    RemoveMenuWidget();
    SetPause(false);
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")),true,Options);
}

void ARoguelitePlayerController::RequestQuitToTitle()
{
    auto* J=RogueJourney::Get(this);
    auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!GM || !J || !J->IsRecording()) { ShowMainMenu(); return; }
    if (GM->GetDungeon() && GM->GetDungeon()->IsSafeToSave())
    {
        if (RogueExpedition::Checkpoint(this)) ShowMainMenu();
        else
        {
            J->Notice=TEXT("暂时无法写入安全存档。请检查磁盘空间后重试。");
            ShowPauseMenu();
        }
        return;
    }
    const auto& S=J->Profile.Saved;
    if (!S.Exists()) { J->Notice=TEXT("还没有安全记录。请先到达安全节点。"); ShowPauseMenu(); return; }
    RogueUI::Confirm(*this,TEXT("回到上个安全节点？"),
        FString::Printf(TEXT("上一次记录\n%s\n%s   ·   房间 %02d\n\n本房战斗、拾取与尚未完成的事件将重新进行。已经入账的勘测点和发现记录会保留。"),
        *S.Record.Summary(),*RogueProfile::DisplayTime(S.Record.Time),S.Record.Room),TEXT("返回标题，保留断点"),
        [this](){ ShowMainMenu(); },[this](){ ShowPauseMenu(); });
}

void ARoguelitePlayerController::RequestRetreat()
{
    auto* J=RogueJourney::Get(this);
    if (!J || !J->IsRecording()) return;
    auto* GM=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (GM && GetRoguelitePawn()) J->UpdateRecord(*GM,*GetRoguelitePawn());
    const bool bRegion=MenuScreen==ERogueliteMenuScreen::RegionComplete;
    RogueUI::Confirm(*this,TEXT("结束这次冒险？"),
        J->Active.Summary()+FString::Printf(TEXT("\n勘测 +%d    ·    击败 %d\n\n保留图鉴、勘测点与蓝图。本局装备、金币和地图会清空，不能再从断点继续。"),J->Active.Earned,J->Active.Kills),
        TEXT("结束冒险，回营地"),[this](){ ReturnToCamp(); },[this,bRegion](){ if (bRegion) ShowRegionComplete(); else ShowPauseMenu(); });
}

void ARoguelitePlayerController::QuitGame()
{
    if (auto* J=RogueJourney::Get(this); J && J->bDirty && !J->bReadOnly && !J->Save())
    {
        RogueUI::Confirm(*this,TEXT("这次修改还没有保存"),J->Notice,TEXT("放弃未保存的修改并退出"),
            [this](){ UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false); },[this](){ ShowMainMenu(); });
        return;
    }
    UKismetSystemLibrary::QuitGame(this,this,EQuitPreference::Quit,false);
}

void ARoguelitePlayerController::LoadControlSettings() { Controls.Load(); }
void ARoguelitePlayerController::SaveControlSettings() { Controls.Save(); }
void ARoguelitePlayerController::SetMouseSensitivity(float Value) { Controls.Sensitivity=FMath::Clamp(Value,.25f,2.5f); SaveControlSettings(); }
void ARoguelitePlayerController::SetInvertLookY(bool Value) { Controls.bInvertY=Value; SaveControlSettings(); }
bool ARoguelitePlayerController::IsFullscreen() const
{
    const auto* Settings=GEngine ? GEngine->GetGameUserSettings() : nullptr;
    return Settings && Settings->GetFullscreenMode()!=EWindowMode::Windowed;
}

void ARoguelitePlayerController::FrameTreasure(const ARogueliteChest& Chest)
{
    const auto* Hero=GetRoguelitePawn();
    if (!Hero || !PlayerCameraManager || !GetViewTarget() || InspectCamera.IsValid()) return;
    const FVector Body=Hero->GetActorLocation(), Loot=Chest.GetActorLocation()+FVector(0,0,41);
    const FVector Focus=FMath::Lerp(Body,Loot,.48f);
    // Cards occupy the rightmost 900 of the 1280 design units. Fit the
    // projected pair into the remaining space, allowing for perspective
    // (the nearer object appears much wider at the edge of the frame).
    FVector Axis=(Loot-Body).GetSafeNormal2D();
    if (Axis.IsNearlyZero()) Axis=Hero->GetActorForwardVector();
    const float Reach=FMath::Clamp(500.f+float(FVector::Dist2D(Body,Loot))*1.63f,620.f,890.f);
    int32 PX=0,PY=0;
    GetViewportSize(PX,PY);
    const double Extra=FMath::Max(1.,double(PX)*9./(16.*FMath::Max(1,PY)));
    const double Side=FVector::CrossProduct(Axis,Hero->GetActorForwardVector()).Z<0?-1.:1.;
    FCollisionQueryParams Trace(SCENE_QUERY_STAT(TreasureCamera),false,Hero);
    Trace.AddIgnoredActor(&Chest);
    for (float Angle:{119.f, -119.f, 68.f, -68.f, 50.f, -50.f})
    {
        const FVector Eye=Focus+Axis.RotateAngleAxis(Side*Angle,FVector::UpVector)*Reach+FVector(0,0,162);
        FHitResult Hit;
        if (GetWorld()->SweepSingleByChannel(Hit,Body,Eye,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(15.f),Trace) ||
            GetWorld()->LineTraceTestByChannel(Loot,Eye,ECC_Camera,Trace)) continue;
        const FRotator Center=(Focus-Eye).Rotation();
        FRotator Facing=Center;
        double Focal=1070;
        // Match both projected bounds, keeping the card edge clear even at
        // the far end of the interaction radius or in a narrow window.
        for (int32 Pass=0; Pass<5; ++Pass)
        {
            Facing.Yaw=Center.Yaw+FMath::RadiansToDegrees(FMath::Atan(450./Focal));
            const auto Screen=[&](FVector Point)
            {
                const FVector V=Facing.UnrotateVector(Point-Eye);
                return V.Y*Focal/FMath::Max(1.,V.X);
            };
            const double H=Screen(Body),C=Screen(Loot);
            const double Width=FMath::Abs(H-C)+Focal*136./Reach;
            if (Width>327. && Pass<4) { Focal=FMath::Max(600.,Focal*322./Width); continue; }
            Facing.Yaw+=FMath::RadiansToDegrees(FMath::Atan((H+C)*.5/Focal)+FMath::Atan(450./Focal));
            break;
        }
        auto* Lens=GetWorld()->SpawnActor<ACameraActor>(Eye,Facing);
        if (!Lens) return;
        Lens->GetCameraComponent()->bConstrainAspectRatio=false;
        Lens->GetCameraComponent()->bOverrideAspectRatioAxisConstraint=true;
        Lens->GetCameraComponent()->SetAspectRatioAxisConstraint(AspectRatio_MaintainXFOV);
        Lens->GetCameraComponent()->FieldOfView=2*FMath::RadiansToDegrees(FMath::Atan(640.*Extra/Focal));
        BeforeInspect=GetViewTarget();
        InspectCamera=Lens;
        SetViewTarget(Lens);
        PlayerCameraManager->SetGameCameraCutThisFrame();
        PlayerCameraManager->UpdateCamera(0);
        return;
    }
}

void ARoguelitePlayerController::RestoreGameView()
{
    if (!InspectCamera.IsValid()) return;
    if (GetViewTarget()==InspectCamera.Get())
    {
        SetViewTarget(BeforeInspect.IsValid()?BeforeInspect.Get():GetPawn());
        if (PlayerCameraManager)
        {
            PlayerCameraManager->SetGameCameraCutThisFrame();
            PlayerCameraManager->UpdateCamera(0);
        }
    }
    InspectCamera->Destroy();
    InspectCamera.Reset();
    BeforeInspect.Reset();
}

void RogueExpedition::Choose(const UObject* C,FString Title,FString Subtitle,TArray<FExpeditionOption> Options,
    TFunction<void(int32)> OnConfirm,TFunction<void()> OnCancel,int32 InitialIndex)
{
    auto* PC=C && C->GetWorld()?Cast<ARoguelitePlayerController>(C->GetWorld()->GetFirstPlayerController()):nullptr;
    if (!PC || !PC->IsGameplayInputAllowed() || Options.IsEmpty()) return;
    auto Model=MakeShared<FExpeditionPage>();
    Model->Kicker=TEXT("冒险中    /    时间暂停");
    Model->Title=MoveTemp(Title);
    Model->Subtitle=MoveTemp(Subtitle);
    Model->Items=MoveTemp(Options);
    Model->Focus=InitialIndex;
    Model->bChoice=true;
    Model->Accept=[PC,Confirm=MoveTemp(OnConfirm)](int32 Index)
    {
        PC->ResumeGame();
        if (PC->IsGameplayInputAllowed() && Confirm) Confirm(Index);
    };
    Model->Cancel=[PC,Cancel=MoveTemp(OnCancel)]()
    {
        PC->ResumeGame();
        if (PC->IsGameplayInputAllowed() && Cancel) Cancel();
    };
    PC->ShowPage(Model,ERogueliteMenuScreen::Choice);
    if (Model->Items.Num()==2)
        if (const auto* Box=Cast<ARogueliteChest>(C)) PC->FrameTreasure(*Box);
}
