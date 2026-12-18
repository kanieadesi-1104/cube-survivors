#include "RogueliteDungeonVerification.h"
#include "RogueliteMVP.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"

namespace RogueJourneyDevice
{
    // Controller input has an axis dead zone in DefaultInput.ini, then an
    // additional stick dead zone in PlayerTick. Limit radial travel as well.
    FVector2D Stick(FVector2D Requested)
    {
        constexpr double Dead = .25 + .75 * .17;
        const double Major = FMath::Max(FMath::Abs(Requested.X), FMath::Abs(Requested.Y));
        if (Major < .001) return FVector2D::ZeroVector;
        if (FMath::Abs(Requested.X) < Major * .015) Requested.X = 0;
        if (FMath::Abs(Requested.Y) < Major * .015) Requested.Y = 0;
        const FVector2D Bias(FMath::Sign(Requested.X) * Dead, FMath::Sign(Requested.Y) * Dead);
        const FVector2D Span = Requested * (1. - Dead);
        const double A = Span.SizeSquared();
        const double B = FVector2D::DotProduct(Bias, Span);
        const double C = Bias.SizeSquared() - 1.;
        const double Scale = FMath::Min(1., (FMath::Sqrt(B*B - A*C) - B) / A);
        return Bias + Span * Scale;
    }

    double Turn(double Error, double Response, double DegreesPerFrame)
    {
        if (FMath::Abs(Error) < .25) return 0.;
        return FMath::Sign(Error) * FMath::Sqrt(FMath::Clamp(Response * FMath::Abs(Error) /
            FMath::Max(.001, DegreesPerFrame), 0., 1.));
    }
}

FKey ARogueliteDungeonVerification::JourneyKey(FKey Logical, bool bMenu) const
{
    const bool Pad = JourneyInput.bPad;
    if (Logical == EKeys::Up) return Pad ? EKeys::Gamepad_DPad_Up : EKeys::Up;
    if (Logical == EKeys::Down) return Pad ? EKeys::Gamepad_DPad_Down : EKeys::Down;
    if (Logical == EKeys::Right) return Pad ? EKeys::Gamepad_DPad_Right : EKeys::Right;
    if (Logical == EKeys::Left) return Pad ? EKeys::Gamepad_DPad_Left : EKeys::Left;
    if (Logical == EKeys::Enter) return Pad ? EKeys::Gamepad_FaceButton_Bottom : EKeys::Enter;
    if (bMenu && Logical == EKeys::Escape) return Pad ? EKeys::Gamepad_FaceButton_Right : EKeys::Escape;
    // The shared combat planner describes actions with the default keyboard
    // bindings. Resolve these to the configured device before dispatch.
    static const FSurveyControls DefaultBindings;
    for (int32 I = 0; I < FSurveyControls::Count; ++I)
        if (DefaultBindings.Keyboard[I] == Logical) return PC->Controls.Key(ESurveyAction(I), Pad);
    return EKeys::Invalid;
}

void ARogueliteDungeonVerification::JourneyTap(FKey Code)
{
    const FKey Physical = JourneyKey(Code, true);
    if (!Physical.IsValid() || Physical.IsGamepadKey() != JourneyInput.bPad ||
        !FSlateApplication::IsInitialized() || !PC->Page)
    {
        JourneyInput.bInvalid = true;
        return;
    }
    auto& App = FSlateApplication::Get();
    const FKeyEvent Event(Physical, FModifierKeysState(), 0, false, 0, 0);
    ++JourneyInput.MenuKeys;
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT MENU device=%s page=%s focus=%d key=%s"),
        JourneyInput.Device(), *PC->Page->Title, PC->Page->Focus, *Physical.ToString());
    if (!App.ProcessKeyDownEvent(Event)) JourneyInput.bInvalid = true;
    App.ProcessKeyUpEvent(Event);
}

void ARogueliteDungeonVerification::JourneyAxis(FKey Axis, float Value)
{
    const bool Pad = Axis.IsGamepadKey();
    if (Pad != JourneyInput.bPad || !FMath::IsFinite(Value) || (Pad && FMath::Abs(Value) > 1.001f))
    {
        JourneyInput.bInvalid = true;
        return;
    }
    if (FMath::Abs(Value) > .001f)
    {
        if (Pad) ++JourneyInput.PadAxes;
        else ++JourneyInput.MouseAxes;
    }
    PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0),
        Axis, Value, JourneyInput.Delta, 1, FPlatformTime::Cycles64()));
}

void ARogueliteDungeonVerification::JourneyDrive()
{
    auto& Probe = JourneyInput;
    const bool Active = PC->IsGameplayInputAllowed();
    const FRotator Camera = PC->GetControlRotation();
    const FVector Motion = Active ? Probe.Motion : FVector::ZeroVector;
    const FVector Local = FRotator(0, Camera.Yaw, 0).UnrotateVector(Motion);
    const bool Moving = !Motion.IsNearlyZero();
    if (Moving) ++Probe.MoveFrames;
    if (Active && Probe.bCamp && Mode->IsInCamp() && !Probe.bReturning)
    {
        Probe.MaxYaw = FMath::Max(Probe.MaxYaw, float(FMath::Abs(FMath::FindDeltaAngleDegrees(Probe.StartView.Yaw, Camera.Yaw))));
        Probe.MaxPitch = FMath::Max(Probe.MaxPitch, float(FMath::Abs(FMath::FindDeltaAngleDegrees(Probe.StartView.Pitch, Camera.Pitch))));
        Probe.Walked = FMath::Max(Probe.Walked, float(FVector::Dist2D(Player->GetActorLocation(), Probe.Start)));
    }

    // Camera commands are errors against the live frame. Feed real mouse
    // deltas / right-stick axes and allow the camera to settle before aiming.
    FRotator Goal = Camera;
    if (Active && Probe.View.IsSet()) Goal = Probe.View.GetValue();
    else if (Moving) Goal = FRotator(-25., Motion.Rotation().Yaw, 0.);
    const double Yaw = FMath::FindDeltaAngleDegrees(Camera.Yaw, Goal.Yaw);
    const double Pitch = FMath::FindDeltaAngleDegrees(Camera.Pitch, Goal.Pitch);
    const double Invert = PC->Controls.bInvertY ? -1. : 1.;
    // Same settling time across 30/60/120 Hz and uncapped headless runs.
    // Right-stick input is an angular rate. Mouse input is already a delta.
    const double Response = 1. - FMath::Exp(-22. * Probe.Delta);
    FVector2D Look;
    if (Probe.bPad)
    {
        const FVector2D Stick = RogueJourneyDevice::Stick({Local.Y, Local.X});
        if (Moving || !Probe.LastStick.IsNearlyZero())
        {
            JourneyAxis(EKeys::Gamepad_LeftX, float(Stick.X));
            JourneyAxis(EKeys::Gamepad_LeftY, float(Stick.Y));
        }
        Probe.LastStick = Stick;
        const double Speed = PC->Controls.LookSpeed * (Player->IsManualAiming() ? PC->Controls.AimSensitivity : 1.) * Probe.Delta;
        Look = RogueJourneyDevice::Stick({RogueJourneyDevice::Turn(Yaw, Response, 185. * 2.5 * Speed),
            -Invert * RogueJourneyDevice::Turn(Pitch, Response, 124. * 2.5 * Speed)});
        if (!Look.IsNearlyZero() || !Probe.LastLook.IsNearlyZero())
        {
            JourneyAxis(EKeys::Gamepad_RightX, float(Look.X));
            JourneyAxis(EKeys::Gamepad_RightY, float(Look.Y));
        }
    }
    else
    {
        constexpr double Sector = .382683432365;
        Key(EKeys::W, Local.X > Sector);
        Key(EKeys::S, Local.X < -Sector);
        Key(EKeys::D, Local.Y > Sector);
        Key(EKeys::A, Local.Y < -Sector);
        // MouseX/Y use the project's .07 axis scale and legacy 2.5 control
        // scale. Bound the turn to 360 degrees/second even at high FPS.
        const double DegreesPerCount = .07 * 2.5 * FMath::Max(.1, double(PC->GetMouseSensitivity()));
        const double Scale = Response / DegreesPerCount;
        const double Limit = 360. * Probe.Delta / DegreesPerCount;
        Look.X = FMath::Abs(Yaw) > .2 ? FMath::Clamp(Yaw * Scale, -Limit, Limit) : 0.;
        Look.Y = FMath::Abs(Pitch) > .2 ? Invert * FMath::Clamp(Pitch * Scale, -Limit, Limit) : 0.;
        if (!Look.IsNearlyZero() || !Probe.LastLook.IsNearlyZero())
        {
            JourneyAxis(EKeys::MouseX, float(Look.X));
            JourneyAxis(EKeys::MouseY, float(Look.Y));
        }
        Probe.LastStick = {Local.Y, Local.X};
    }
    if (!Look.IsNearlyZero()) ++Probe.LookFrames;
    Probe.LastLook = Look;
}
