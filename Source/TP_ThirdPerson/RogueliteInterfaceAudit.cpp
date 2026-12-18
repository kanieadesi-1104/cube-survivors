#include "RogueliteInterfaceAudit.h"

#if !UE_BUILD_SHIPPING
#include "RogueliteJourney.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#include "Widgets/SWidget.h"

namespace InterfaceAudit
{
    using Action=ESurveyAction;

    struct FRun
    {
        int32 Process=0,Stage=0,Cases=0,Failures=0;
        double Start=0.,Ready=0.,HoldUntil=0.;
        float Frozen=0;
        bool bFinished=false;
        FString Folder;
        FIntPoint OriginalSize=FIntPoint::ZeroValue;
        FRotator StartView;
        FVector StartPlace;
        EWindowMode::Type OriginalMode=EWindowMode::Windowed;

        void End()
        {
            if (bFinished) return;
            bFinished=true;
            UE_LOG(LogTemp,Display,TEXT("INTERFACE COMPLETE process=%d cases=%d failures=%d"),Process,Cases,Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0);
        }

        bool Check(bool Ok,const TCHAR* What)
        {
            ++Cases;
            if (!Ok) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("INTERFACE %s process=%d stage=%d %s"),Ok?TEXT("PASS"):TEXT("FAIL"),Process,Stage,What);
            if (!Ok) End();
            return Ok;
        }

        void Next(int32 To,double Delay=.25)
        {
            Stage=To;
            Ready=FPlatformTime::Seconds()+Delay;
        }

        static void Tap(FKey Key,int32 Count=1)
        {
            const FKeyEvent Event(Key,FModifierKeysState(),0,false,0,0);
            auto& App=FSlateApplication::Get();
            for (int32 I=0;I<Count;++I)
            {
                App.ProcessKeyDownEvent(Event);
                App.ProcessKeyUpEvent(Event);
            }
        }

        static bool Click(float X,float Y)
        {
            // Exercise hit testing on the rendered widget without moving
            // the system cursor, including letterbox offsets and UI scale.
            const auto Widget=FSlateApplication::Get().GetKeyboardFocusedWidget();
            if (!Widget) return false;
            const auto Geometry=Widget->GetCachedGeometry();
            const FVector2f Size(Geometry.GetLocalSize());
            const float Scale=FMath::Min(Size.X/1280.f,Size.Y/720.f);
            const FVector2f At(Geometry.LocalToAbsolute(Size*.5f+FVector2f(X-640.f,Y-360.f)*Scale));
            const TSet<FKey> Held={EKeys::LeftMouseButton};
            const FPointerEvent Mouse(0,At,At,Held,EKeys::LeftMouseButton,0.f,FModifierKeysState());
            return Scale>0 && Widget->OnMouseButtonDown(Geometry,Mouse).IsEventHandled();
        }

        static void Press(ARoguelitePlayerController& PC,FKey Key,bool Held)
        {
            PC.PlayerInput->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,Key,Held?IE_Pressed:IE_Released,
                Held?1.f:0.f,false,FPlatformTime::Cycles64()));
        }

        static void Axis(ARoguelitePlayerController& PC,FKey Key,float Value,float Dt)
        {
            PC.PlayerInput->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),Key,Value,Dt,1,FPlatformTime::Cycles64()));
        }

        void Shot(const TCHAR* Id)
        {
            if (!Folder.IsEmpty()) FScreenshotRequest::RequestScreenshot(Folder/(FString(Id)+TEXT(".png")),true,false);
        }

        void Update(UWorld* World,int Step);
    };

    void FRun::Update(UWorld* World,int Step)
    {
        if (!World || bFinished) return;
        const double Now=FPlatformTime::Seconds();
        if (!Start)
        {
            Process=Step;
            Start=Now;
            FParse::Value(FCommandLine::Get(),TEXT("capturefolder="),Folder);
            Next(0,1.7);
        }
        if (Now-Start>80) { Check(false,TEXT("interface process timed out"));return; }
        if (Now<Ready) return;
        auto* PC=Cast<ARoguelitePlayerController>(World->GetFirstPlayerController());
        auto* H=PC?Cast<ARoguelitePlayerCharacter>(PC->GetPawn()):nullptr;
        auto* J=RogueJourney::Get(World);
        auto* Video=GEngine?GEngine->GetGameUserSettings():nullptr;
        if (!PC || !PC->PlayerInput || !H || !J || !Video || !FSlateApplication::IsInitialized()) return;
        const auto& C=PC->Controls;
        const auto Top=[&](const TCHAR* Name,int32 Index)
        {
            return PC->Page && PC->Page->Title==Name && PC->Page->Focus==Index && PC->IsPaused();
        };
        const auto SameSize=[&](){return Video->GetFullscreenMode()==OriginalMode && Video->GetScreenResolution()==OriginalSize;};
        const auto Keys=[&](bool Swapped)
        {
            return C.Key(Action::Skill,false)==(Swapped?EKeys::V:EKeys::C) && C.Key(Action::Burst,false)==(Swapped?EKeys::C:EKeys::V);
        };
        const FKey Up=EKeys::Up,Down=EKeys::Down,Left=EKeys::Left,Right=EKeys::Right,Ok=EKeys::Enter,Back=EKeys::Escape;
        const FKey PadA=EKeys::Gamepad_FaceButton_Bottom,PadB=EKeys::Gamepad_FaceButton_Right;
        switch (Stage)
        {
        case 0:
            if (!Check(PC->Page && PC->IsPaused() && !PC->IsGameplayInputAllowed(),TEXT("startup has a focused modal screen"))) return;
            if (Process==1)
            {
                if (!Check(PC->Page->bTitle && J->Profile.bIntroduced && J->Profile.History.IsEmpty(),TEXT("second process skips first setup without a run"))) return;
                if (!Check(Keys(true) && C.Key(Action::Skill,true)==EKeys::Gamepad_LeftThumbstick &&
                    FMath::IsNearlyEqual(C.HUDScale,1.35f,UE_KINDA_SMALL_NUMBER) && FMath::IsNearlyEqual(C.Crosshair,1.5f,UE_KINDA_SMALL_NUMBER) &&
                    FMath::IsNearlyEqual(C.CaptionScale,1.5f,UE_KINDA_SMALL_NUMBER) && FMath::IsNearlyEqual(C.Music,.6f,UE_KINDA_SMALL_NUMBER) &&
                    C.Palette==2 && C.bLowFlash && C.bToggleAim && C.bToggleInteract && C.bToggleFire &&
                    C.bReduceDamage && C.bLongWarnings,TEXT("both input layouts, sizes, mix, toggles and accessibility survive restart"))) return;
                Tap(Ok);Next(20,.4);break;
            }
            if (!Check(!PC->Page->bTitle && !J->Profile.bIntroduced && Keys(false),TEXT("new profile starts with defaults"))) return;
            Tap(Ok);Tap(Down,2);Tap(Ok);
            if (!Check(Top(TEXT("设置"),0),TEXT("enter settings via Slate"))) return;
            Frozen=World->GetTimeSeconds();
            Tap(Down,4);Tap(Ok);Tap(Down,10);
            if (!Check(Top(TEXT("键盘和鼠标"),10),TEXT("cross keyboard list boundary"))) return;
            Next(1);break;
        case 1:
            if (!Folder.IsEmpty() && !Check(PC->Page && PC->Page->FirstVisible>=4 && PC->Page->FirstVisible<=10,TEXT("focused row visible after layout"))) return;
            Shot(TEXT("keyboard-list")); Next(2);break;
        case 2:
            Tap(Ok);
            if (!Check(PC->Page && !!PC->Page->Capture,TEXT("keyboard capture starts"))) return;
            Tap(EKeys::Gamepad_FaceButton_Top);
            if (!Check(PC->Page && !!PC->Page->Capture && Keys(false),TEXT("different device cannot rebind key"))) return;
            Tap(EKeys::V);
            if (!Check(Top(TEXT("交换两个按键？"),0) && Keys(false),TEXT("swap preview leaves both keys intact"))) return;
            Tap(Back);
            if (!Check(Top(TEXT("键盘和鼠标"),10) && Keys(false),TEXT("cancel returns to original action"))) return;
            Tap(Ok);Tap(EKeys::V);Tap(Down);Tap(Ok);
            if (!Check(Keys(true) && Top(TEXT("键盘和鼠标"),10),TEXT("swap commits once and restores focus"))) return;
            Tap(Down,5);Tap(Ok);Tap(EKeys::P);
            if (!Check(Top(TEXT("键盘和鼠标"),15) && C.Key(Action::Pause,false)==EKeys::P,
                TEXT("a spare keyboard pause shortcut can be assigned"))) return;
            {
                auto Draft=C;
                if (!Check(!Draft.Remap(Action::Forward,EKeys::MouseScrollDown,false,true) &&
                    !Draft.Remap(Action::Interact,EKeys::MouseScrollUp,false,true) &&
                    Draft.Remap(Action::Cycle,EKeys::MouseScrollUp,false,true) &&
                    !Draft.Remap(Action::Dash,EKeys::Escape,false,true) &&
                    !Draft.Remap(Action::Pause,EKeys::Gamepad_RightShoulder,true,true),
                    TEXT("held actions and both emergency pause keys remain usable after swaps"))) return;
            }
            Tap(Back);Tap(Down);Tap(Ok);
            if (!Check(Top(TEXT("手柄"),0),TEXT("pad list ignores analog movement actions"))) return;
            Tap(EKeys::Gamepad_DPad_Down,6);Tap(PadA);Tap(EKeys::Gamepad_Special_Right);
            if (!Check(Top(TEXT("手柄"),6) && C.Key(Action::Skill,true)==EKeys::Gamepad_RightShoulder,TEXT("pad capture cancels with Menu"))) return;
            Tap(PadA);Tap(EKeys::Gamepad_LeftThumbstick);
            if (!Check(PC->UsingPad() && C.Key(Action::Skill,true)==EKeys::Gamepad_LeftThumbstick && Keys(true),TEXT("pad can change without disturbing keyboard"))) return;
            if (!Check(C.Key(Action::Reload,true)==C.Key(Action::Interact,true),TEXT("contextual X still shared"))) return;
            Shot(TEXT("pad-remap"));Next(3);break;
        case 3:
            Tap(PadB);Tap(Up,2);Tap(Ok);Tap(Down);Tap(Right,6);
            if (!Check(Top(TEXT("字幕与辅助"),1) && FMath::IsNearlyEqual(C.CaptionScale,1.5f,UE_KINDA_SMALL_NUMBER),TEXT("caption size clamps to 150 percent"))) return;
            Shot(TEXT("caption-large"));Next(4);break;
        case 4:
            Tap(Down,2);Tap(Right,2);
            if (!Check(C.Palette==2,TEXT("contrast preview follows current palette"))) return;
            Shot(TEXT("palette"));Next(5);break;
        case 5:
            Tap(Down);Tap(Right);Tap(Down,2);Tap(Right);Tap(Down);Tap(Right);
            if (!Check(C.bLowFlash && C.AssistFlags()==3,TEXT("low flash, warning time and incoming damage are independent"))) return;
            Tap(Back);Tap(Up);Tap(Ok);Tap(Down,6);Tap(Right);Tap(Down);Tap(Right);Tap(Down);Tap(Right);
            if (!Check(C.bToggleFire && C.bToggleAim && C.bToggleInteract,TEXT("three hold alternatives enabled"))) return;
            Tap(Back);Tap(Up);Tap(Ok);Tap(Down);
            if (!Check(Top(TEXT("音量"),1),TEXT("music gain row"))) return;
            for (int32 I=0;I<8;++I)
                FSlateApplication::Get().ProcessAnalogInputEvent(FAnalogInputEvent(EKeys::Gamepad_LeftX,FModifierKeysState(),0,false,0,0,-1.f));
            if (!Check(FMath::IsNearlyEqual(C.Music,.65f,UE_KINDA_SMALL_NUMBER),TEXT("stick repeat delay survives widget recreation"))) return;
            Next(6,.32);break;
        case 6:
            FSlateApplication::Get().ProcessAnalogInputEvent(FAnalogInputEvent(EKeys::Gamepad_LeftX,FModifierKeysState(),0,false,0,0,-1.f));
            if (!Check(FMath::IsNearlyEqual(C.Music,.6f,UE_KINDA_SMALL_NUMBER),TEXT("stick repeats only after delay"))) return;
            Shot(TEXT("volume"));Next(Folder.IsEmpty()?7:12);break;
        case 12:
            if (!Check(Click(422,305) && Top(TEXT("音量"),1) && FMath::IsNearlyEqual(C.Music,.55f,UE_KINDA_SMALL_NUMBER),
                TEXT("pointer lowers a focused gain by five percent"))) return;
            Next(13);break;
        case 13:
            if (!Check(Click(534,305) && Top(TEXT("音量"),1) && FMath::IsNearlyEqual(C.Music,.60f,UE_KINDA_SMALL_NUMBER),
                TEXT("pointer restores the same gain without moving focus"))) return;
            Next(7);break;
        case 7:
            Tap(Back);Tap(Up);Tap(Ok);Tap(Down,5);Tap(Right,8);
            if (!Check(Top(TEXT("画面与显示"),5) && FMath::IsNearlyEqual(C.HUDScale,1.35f,UE_KINDA_SMALL_NUMBER),TEXT("HUD preview clamps at 135 percent"))) return;
            Shot(TEXT("hud-large"));Next(8);break;
        case 8:
            Tap(Down);Tap(Right,5);
            if (!Check(FMath::IsNearlyEqual(C.Crosshair,1.5f,UE_KINDA_SMALL_NUMBER),TEXT("reticle size changes independently"))) return;
            Shot(TEXT("reticle"));Next(9);break;
        case 9:
            OriginalSize=Video->GetScreenResolution();
            OriginalMode=Video->GetFullscreenMode();
            if (!Check(OriginalMode==EWindowMode::Windowed,TEXT("isolated game starts in windowed mode"))) return;
            Tap(Up,5);Tap(Right);
            if (!Check(PC->Page && PC->Page->RevertAt>Now && !SameSize(),TEXT("first resolution stays provisional"))) return;
            Tap(Back);
            if (!Check(Top(TEXT("画面与显示"),1) && SameSize(),TEXT("explicit rollback restores previous mode and size"))) return;
            Tap(Right);
            if (!Check(PC->Page && PC->Page->RevertAt>Now && !SameSize(),TEXT("second preview offers countdown"))) return;
            HoldUntil=PC->Page->RevertAt;
            Next(10,.55);break;
        case 10:
            if (!Check(PC->Page && PC->Page->RevertAt==HoldUntil && !SameSize(),TEXT("mode remains provisional while awaiting input"))) return;
            Shot(TEXT("display-preview"));Next(11,15.3);break;
        case 11:
            if (!Check(Top(TEXT("画面与显示"),1) && SameSize() && Now>=HoldUntil,TEXT("idle timeout restores exact previous mode and size"))) return;
            Tap(Right);Tap(Ok);
            if (!Check(Top(TEXT("画面与显示"),1) && !SameSize() && Video->GetLastConfirmedScreenResolution()==Video->GetScreenResolution(),
                TEXT("only explicit confirmation updates last known good size"))) return;
            Tap(Back);Tap(Down,6);Tap(Ok);
            if (!Check(Top(TEXT("恢复默认偏好？"),0),TEXT("destructive reset defaults to cancel"))) return;
            Tap(Back);
            if (!Check(Keys(true) && C.AssistFlags()==3 && FMath::IsNearlyEqual(C.Music,.6f,UE_KINDA_SMALL_NUMBER),TEXT("cancel preserves all custom preferences"))) return;
            Tap(Back);
            if (!Check(PC->Page && PC->Page->bTitle && PC->Page->Focus==2 && PC->IsPaused() &&
                FMath::IsNearlyEqual(Frozen,World->GetTimeSeconds(),.001f),TEXT("settings return to title row with game clock frozen"))) return;
            if (!Check(J->Profile.History.IsEmpty() && !J->Profile.Saved.Exists() && !J->Profile.Points,TEXT("no setup creates loot or progression"))) return;
            if (!Folder.IsEmpty()) Next(14); else End();
            break;
        case 14:
            if (!Check(Click(324,614) && Click(324,614) && PC->GetSelectedMenuRole()==ERogueliteRole::Gunner &&
                Click(136,614) && PC->GetSelectedMenuRole()==ERogueliteRole::Swordfighter && Top(TEXT("方块幸存者"),2),
                TEXT("title role clicks select directly and are idempotent"))) return;
            End();break;
        case 20:
            if (!Check(PC->IsGameplayInputAllowed() && !J->IsRecording(),TEXT("relaunch can enter playable camp"))) return;
            StartView=PC->GetControlRotation();
            StartPlace=H->GetActorLocation();
            Shot(TEXT("camp-large")); Next(21);break;
        case 21:
            HoldUntil=Now+.5;
            Next(22,0.);break;
        case 22:
        {
            const bool Held=Now<HoldUntil;
            Axis(*PC,EKeys::Gamepad_RightX,Held?.72f:0.f,World->GetDeltaSeconds());
            Axis(*PC,EKeys::Gamepad_RightY,Held?-.59f:0.f,World->GetDeltaSeconds());
            if (!Held) Next(23,.18);
            break;
        }
        case 23:
        {
            const FRotator Delta=(PC->GetControlRotation()-StartView).GetNormalized();
            UE_LOG(LogTemp,Display,TEXT("INTERFACE LOOK yaw=%.3f pitch=%.3f moved=%.3f"),
                Delta.Yaw,Delta.Pitch,FVector::Dist2D(StartPlace,H->GetActorLocation()));
            if (!Check(Delta.Yaw>4 && Delta.Pitch>1 && FVector::Dist2D(StartPlace,H->GetActorLocation())<1 &&
                PC->UsingPad(),TEXT("right stick moves both axes and leaves the character in place"))) return;
            Press(*PC,EKeys::V,true);Next(24,.1);break;
        }
        case 24:
            Press(*PC,EKeys::V,false);
            if (!Check(H->GetSkillCooldownRemaining()>0 && !PC->UsingPad(),TEXT("key swapped in previous process casts the intended skill"))) return;
            Press(*PC,Back,true); Next(25,.15);break;
        case 25:
            Press(*PC,Back,false);
            if (!Check(C.Key(Action::Pause,false)==EKeys::P && PC->GetMenuScreen()==ERogueliteMenuScreen::Pause &&
                !PC->IsGameplayInputAllowed(),TEXT("Escape still pauses with a custom shortcut after axis input"))) return;
            Frozen=H->GetSkillCooldownRemaining();
            StartView=PC->GetControlRotation();
            Tap(Down,3);Tap(Ok);Tap(Down,6);Tap(Ok);Tap(Down);Tap(Ok);
            if (!Check(Keys(false) && C.Key(Action::Skill,true)==EKeys::Gamepad_RightShoulder &&
                C.AssistFlags()==0 && C.Palette==0 && !C.bToggleAim && !C.bToggleFire && !C.bToggleInteract &&
                FMath::IsNearlyEqual(C.Crosshair,1.f,UE_KINDA_SMALL_NUMBER) && FMath::IsNearlyEqual(C.HUDScale,1.f,UE_KINDA_SMALL_NUMBER),TEXT("confirmed reset restores both devices and accessibility"))) return;
            Tap(Back);
            if (!Check(PC->Page && PC->Page->Focus==3 && PC->GetMenuScreen()==ERogueliteMenuScreen::Pause,TEXT("settings return to original pause row"))) return;
            Next(26,.5);break;
        case 26:
            if (!Check(FMath::IsNearlyEqual(Frozen,H->GetSkillCooldownRemaining(),.03f) &&
                PC->GetControlRotation().Equals(StartView,.01),TEXT("cooldown and camera stay paused during preferences"))) return;
            Tap(PadB);Next(27,.22);break;
        case 27:
            if (!Check(PC->IsGameplayInputAllowed() && H->GetSkillCooldownRemaining()<Frozen,TEXT("pad resumes and returns control"))) return;
            End();break;
        default:Check(false,TEXT("unexpected stage"));break;
        }
    }

    void Tick(UWorld* World,int Process)
    {
        static FRun Run;
        Run.Update(World,Process);
    }
}
#endif
