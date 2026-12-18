#pragma once

#include "CoreMinimal.h"

// The full journey uses the ordinary combat planner. Everything else here is
// observer state. In particular, none of these values are written to a save.
struct FRogueJourneyInput
{
    enum class EStep : uint8
    {
        FirstRun, Caption, RestoreCaption, Title, Options, Settings, CameraSettings, CloseSettings,
        SelectRole, StartCamp, CampReady, ApproachRange, Aim, Practice, PracticeReload,
        Departure, Checkpoint, OpenMap, SelectRoom, PinRoom, CloseMap, Pause, Resume,
        Run, OpenBuild, InspectWeapon, CloseWeapon, CloseBuild, CycleAway, CycleBack,
        Finale, Credits, Results, ReturnToCamp
    };

    EStep Step = EStep::FirstRun;
    bool bEnabled = false, bPad = false, bGunner = false, bInvalid = false;
    bool bSetup = false, bSettings = false, bCamp = false, bPractice = false, bDeparted = false;
    bool bMap = false, bPause = false, bBuild = false, bSwap = false, bCompared = false;
    bool bEnding = false, bCredits = false, bWatchesVictory = false, bReturning = false;
    bool bSawSubtitle = false, bWasSubtitled = false, bSawReload = false;
    float LookSpeed = 0;
    int32 Keys = 0, MenuKeys = 0, MoveFrames = 0, LookFrames = 0, PadAxes = 0, MouseAxes = 0;
    int32 MenuChoices = 0, AimKeys = 0, ReloadKeys = 0, Cycles = 0, FirstWeapon = INDEX_NONE;
    int32 Waypoint = 0, Comparison = 0, AttackCount = 0;
    int32 Chests = 0, Kills = 0, Attacks = 0, Bosses = 0;
    FVector Start = FVector::ZeroVector;
    FRotator StartView = FRotator::ZeroRotator;
    float MaxYaw = 0, MaxPitch = 0, Walked = 0, SceneProgress = 0;
    double StepSince = 0, ReadyAt = 0, FrozenAt = 0;
    FGuid Record;

    // Requests are accumulated until the end of this tick. The input system
    // sums analog events within a frame, so each axis must be emitted once.
    FVector Motion = FVector::ZeroVector;
    TOptional<FRotator> View;
    FVector2D LastStick = FVector2D::ZeroVector;
    FVector2D LastLook = FVector2D::ZeroVector;
    float Delta = 1.f / 60.f;

    const TCHAR* Device() const { return bPad ? TEXT("pad") : TEXT("keyboard"); }
};
