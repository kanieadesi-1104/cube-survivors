#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Components/InputComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/CoreDelegates.h"

void ARoguelitePlayerController::ReloadBindings()
{
    if (!InputComponent) return;
    InputComponent->KeyBindings.Reset();
    TSet<FKey> Keys={EKeys::Up,EKeys::Left,EKeys::Down,EKeys::Right,EKeys::Enter,EKeys::Escape,
        EKeys::Gamepad_DPad_Left,EKeys::Gamepad_DPad_Right,EKeys::Gamepad_DPad_Up,EKeys::Gamepad_DPad_Down,
        EKeys::Gamepad_FaceButton_Bottom,EKeys::Gamepad_FaceButton_Right,EKeys::Gamepad_Special_Right};
    for (int32 I=0;I<FSurveyControls::Count;++I)
    {
        Keys.Add(Controls.Keyboard[I]);
        Keys.Add(Controls.Pad[I]);
    }
    for (FKey K:Keys)
    {
        if (!K.IsValid()) continue;
        InputComponent->BindKey(K,IE_Pressed,this,&ARoguelitePlayerController::OnKeyAction).bExecuteWhenPaused=true;
        InputComponent->BindKey(K,IE_Released,this,&ARoguelitePlayerController::OnReleaseAction).bExecuteWhenPaused=true;
    }
}

float ARoguelitePlayerController::GetMouseSensitivity() const
{
    const auto* Hero=GetRoguelitePawn();
    return Controls.Sensitivity * (Hero && Hero->IsManualAiming() ? Controls.AimSensitivity : 1.f);
}

void ARoguelitePlayerController::ResetActions()
{
    bHoldInteract=bPadReloadPending=bFireLatched=bAimLatched=false;
    if (auto* Hero=GetRoguelitePawn())
    {
        Hero->ResetCombatInput();
        Hero->StopJumping();
    }
}

void ARoguelitePlayerController::LoseFocus()
{
    ResetActions();
    if (IsGameplayInputAllowed()) ShowPauseMenu();
}

void ARoguelitePlayerController::PlayRumble(float Amount)
{
    if (bUsingPad && Controls.bVibration && Amount>0)
        PlayDynamicForceFeedback(FMath::Min(Amount,1.f),.11f,true,true,true,true);
}

void ARoguelitePlayerController::FlagInputDevice(bool bPad)
{
    bUsingPad=bPad;
}

void ARoguelitePlayerController::OnKeyAction(FKey Key)
{
    using A=ESurveyAction;
    const bool bPad=Key.IsGamepadKey();
    FlagInputDevice(bPad);
    auto Is=[&](A Act){return Controls.Key(Act,bPad)==Key;};
    const bool Pause=Is(A::Pause) || Key==EKeys::Escape || Key==EKeys::Gamepad_Special_Right;
    if (MenuScreen!=ERogueliteMenuScreen::None)
    {
        if (Pause) BackPage();
        return;
    }
    if (bRoomMapVisible)
    {
        if (Is(A::Map) || Pause || Key==EKeys::Gamepad_FaceButton_Right) ToggleRoomMap();
        else if (Key==EKeys::Up || Key==EKeys::Left || Key==EKeys::Gamepad_DPad_Left || Key==EKeys::Gamepad_DPad_Up ||
            Is(A::Left) || Is(A::Forward)) UpdateMapSelection(-1);
        else if (Key==EKeys::Down || Key==EKeys::Right || Key==EKeys::Gamepad_DPad_Right || Key==EKeys::Gamepad_DPad_Down ||
            Is(A::Right) || Is(A::Back)) UpdateMapSelection(1);
        else if (Key==EKeys::Enter || Key==EKeys::Gamepad_FaceButton_Bottom || Is(A::Interact))
        {
            auto* MapMode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
            const auto* Layout=MapMode ? MapMode->GetDungeon() : nullptr;
            if (!Layout || !Layout->GetRooms().IsValidIndex(MapSelection)) return;
            PinnedRoom=PinnedRoom==MapSelection || MapSelection==Layout->GetCurrentRoomId() ? INDEX_NONE : MapSelection;
            RogueExpedition::Sound(this,TEXT("MapPin"));
        }
        return;
    }
    if (Pause) { OnPause(); return; }
    if (Is(A::Map)) { OnRoomMap(); return; }
    auto* Hero=GetRoguelitePawn();
    auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Hero || !Mode) return;
    if (Mode->IsRunOver()) { if (Is(A::Reload)) OnRestart(); return; }
    if (!IsGameplayInputAllowed()) return;
    if (Is(A::Attack))
    {
        const int32 Family=Hero->GetWeaponIndex();
        if (Controls.bToggleFire && (Family==1 || Family==4 || Family==5))
        {
            bFireLatched=!bFireLatched;
            if (!bFireLatched) { OnEndAttack(); return; }
        }
        OnManualAttack();
        return;
    }
    if (Is(A::Aim))
    {
        if (Controls.bToggleAim)
        {
            bAimLatched=!bAimLatched;
            if (!bAimLatched) { OnEndAim(); return; }
        }
        OnBeginAim();
        return;
    }
    if (Is(A::Interact))
    {
        const bool bWedge=IsValid(Mode->GetBoss()) && Mode->GetBoss()->IsWithinWedge();
        if (bWedge)
        {
            PadPressedAt=GetWorld()->GetTimeSeconds();
            bPadReloadPending=Is(A::Reload) && !Controls.bToggleInteract;
            bHoldInteract=Controls.bToggleInteract ? !bHoldInteract : true;
        }
        else if (Is(A::Reload) && Hero->GetNearbyPrompt().IsEmpty()) Hero->ReloadWeapon();
        else OnInteract();
        return;
    }
    if (Is(A::Reload)) { Hero->ReloadWeapon(); return; }
    if (Is(A::Compare)) { OnPreviewChest(); return; }
    if (Is(A::Build)) { ShowBuild(); return; }
    if (Is(A::Jump)) { Hero->InputJump(); return; }
    if (Is(A::Dash)) { Hero->Dash(); return; }
    if (Is(A::Skill)) { Hero->UseSkill(); return; }
    if (Is(A::Burst)) { Hero->UseBurst(); return; }
    if (Is(A::Cycle) || Is(A::One) || Is(A::Two) || Is(A::Three))
    {
        OnEndAttack();
        bFireLatched=false;
        if (Is(A::Cycle)) Hero->CycleWeapon();
        else Hero->SelectWeaponSlot(Is(A::One) ? 0 : (Is(A::Two) ? 1 : 2));
    }
}

void ARoguelitePlayerController::OnReleaseAction(FKey Key)
{
    using A=ESurveyAction;
    auto Is=[&](A Act){return Controls.Key(Act,Key.IsGamepadKey())==Key;};
    if (Is(A::Attack) && !bFireLatched) OnEndAttack();
    if (Is(A::Aim) && !bAimLatched) OnEndAim();
    if (Is(A::Jump)) if (auto* Hero=GetRoguelitePawn()) Hero->StopJumping();
    if (Is(A::Interact))
    {
        if (!Controls.bToggleInteract) bHoldInteract=false;
        if (bPadReloadPending && IsGameplayInputAllowed() && GetWorld()->GetTimeSeconds()-PadPressedAt<.36)
            if (auto* Hero=GetRoguelitePawn()) Hero->ReloadWeapon();
        bPadReloadPending=false;
    }
}

namespace
{
    float ReadStick(const ARoguelitePlayerController& PC,FKey Key)
    {
        const float Value=PC.GetInputAnalogKeyState(Key);
        return FMath::Sign(Value)*FMath::Clamp((FMath::Abs(Value)-.17f)/.83f,0.f,1.f);
    }
}

void ARoguelitePlayerController::UpdateRotation(float DeltaSeconds)
{
    // PlayerTick consumes look deltas in this call. TickActor discards any
    // rotation input submitted afterwards, even when the stick stays held.
    if (IsLocalController() && IsGameplayInputAllowed())
    {
        const float RX=ReadStick(*this,EKeys::Gamepad_RightX);
        const float RY=ReadStick(*this,EKeys::Gamepad_RightY);
        if (RX || RY)
        {
            FlagInputDevice(true);
            const auto* Hero=GetRoguelitePawn();
            const float Speed=Controls.LookSpeed * (Hero && Hero->IsManualAiming()?Controls.AimSensitivity:1.f) * DeltaSeconds;
            AddYawInput(RX*FMath::Abs(RX)*185*Speed);
            // SceneViewport reverses RightY before dispatch to PlayerInput.
            AddPitchInput(RY*FMath::Abs(RY)*124*Speed*(Controls.bInvertY ? -1.f:1.f));
        }
    }
    Super::UpdateRotation(DeltaSeconds);
}

void ARoguelitePlayerController::PlayerTick(float DeltaSeconds)
{
    Super::PlayerTick(DeltaSeconds);
    if (!IsLocalController()) return;
    auto* Hero=GetRoguelitePawn();
    if (!Hero || !IsGameplayInputAllowed()) return;
    using A=ESurveyAction;
    const auto Pressed=[&](A Action){ return IsInputKeyDown(Controls.Keyboard[int32(Action)])?1.f:0.f; };
    const float Up=ReadStick(*this,EKeys::Gamepad_LeftY), Side=ReadStick(*this,EKeys::Gamepad_LeftX);
    if (Up || Side) FlagInputDevice(true);
    float DX=0,DY=0;
    GetInputMouseDelta(DX,DY);
    if (FMath::Abs(DX)+FMath::Abs(DY)>.1f) FlagInputDevice(false);
    Hero->MoveForward(FMath::Clamp(Pressed(A::Forward)-Pressed(A::Back)+Up,-1.f,1.f));
    Hero->MoveRight(FMath::Clamp(Pressed(A::Right)-Pressed(A::Left)+Side,-1.f,1.f));
    UpdateExpedition(DeltaSeconds);
}

void ARoguelitePlayerController::ToggleRoomMap()
{
    if (bRoomMapVisible)
    {
        bRoomMapVisible=false;
        ResetActions();
        if (PlayerInput) PlayerInput->FlushPressedKeys();
        SetPause(false);
        RogueExpedition::Sound(this,TEXT("Back"));
        return;
    }
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const auto* D=Mode ? Mode->GetDungeon() : nullptr;
    if (!D || !IsGameplayInputAllowed()) return;
    if (Mode->IsInCamp()) { RogueUI::Camp(*this); return; }
    if (MapFloor!=D->GetFloorNumber()) PinnedRoom=INDEX_NONE;
    MapFloor=D->GetFloorNumber();
    MapSelection=PinnedRoom!=INDEX_NONE ? PinnedRoom : D->GetCurrentRoomId();
    ResetActions();
    bRoomMapVisible=true;
    if (PlayerInput) PlayerInput->FlushPressedKeys();
    SetPause(true);
    RogueExpedition::Sound(this,TEXT("Map"));
    RogueJourney::Complete(GetRoguelitePawn(),ERogueLesson::Map);
}

void ARoguelitePlayerController::UpdateMapSelection(int32 Delta)
{
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Mode || !Mode->GetDungeon()) return;
    const auto& Rooms=Mode->GetDungeon()->GetRooms();
    for (int32 I=0;I<Rooms.Num();++I)
    {
        MapSelection=(MapSelection+Rooms.Num()+Delta)%Rooms.Num();
        const auto& R=Rooms[MapSelection];
        if (R.bDiscovered || R.bCharted || R.Neighbors.ContainsByPredicate([&](int32 N)
            { return Rooms.IsValidIndex(N) && Rooms[N].bDiscovered; })) break;
    }
    RogueExpedition::Sound(this,TEXT("Select"));
}

void ARoguelitePlayerController::UpdateExpedition(float Dt)
{
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    auto* J=RogueJourney::Get(this);
    auto* Hero=GetRoguelitePawn();
    if (!Mode || !Hero || !J) return;
    if (bHoldInteract && (!IsValid(Mode->GetBoss()) || !Mode->GetBoss()->IsWithinWedge())) bHoldInteract=false;
    if (!Mode->UsesJourneyFlow()) return;
    const auto* D=Mode->GetDungeon();
    const float Now=GetWorld()->GetTimeSeconds();
    if (D && Mode->IsRunStarted())
    {
        if (D->GetFloorNumber()!=LastFloor)
        {
            PinnedRoom=MapSelection=INDEX_NONE;
            LastFloor=D->GetFloorNumber();
            LastRoom=INDEX_NONE;
        }
        if (D->GetCurrentRoomId()!=LastRoom)
        {
            LastRoom=D->GetCurrentRoomId();
            if (PinnedRoom==LastRoom) PinnedRoom=INDEX_NONE;
            if (D->GetRooms().IsValidIndex(LastRoom))
            {
                const auto& R=D->GetRooms()[LastRoom];
                if (J->IsRecording()) J->UpdateRecord(*Mode,*Hero);
                if (R.bDiscovered) Hero->SetStatusMessage(D->GetFloorName()+TEXT("    ·    ")+D->GetPlaceName(R));
            }
        }
        // Loot commits when the lid reaches the top. Let it finish closing and
        // checkpoint the exit before pausing the world for a new chapter.
        if (D->IsRegionExitReady() && D->GetFloorNumber()>1 && D->GetFloorNumber()==J->StoryPending &&
            D->GetActiveRoomId()==INDEX_NONE && IsGameplayInputAllowed() && !Mode->IsRunOver())
        {
            const int32 Chapter=J->StoryPending;
            J->StoryPending=INDEX_NONE;
            RogueUI::ShowStory(*this,Chapter,[this](){ ResumeGame(); });
            return;
        }
        if (J->IsRecording()) J->Active.Flags |= Controls.AssistFlags();
    }
    if (Now>=NextDiscovery)
    {
        J->Observe(*Mode);
        if (D && J->IsRecording() && !Mode->IsInCamp() && !Mode->IsRunOver() && IsGameplayInputAllowed())
            J->ObserveFieldNote(*D,*Hero);
        J->UpdateHint(*Hero,*Mode);
        NextDiscovery=Now+.15f;
    }
    if (Now>=NextSave && J->bDirty && !J->bReadOnly)
    {
        if (Mode->IsInCamp() || !D || !D->IsSafeToSave()) J->Save();
        else RogueExpedition::Checkpoint(this);
        NextSave=Now+6;
    }
}
