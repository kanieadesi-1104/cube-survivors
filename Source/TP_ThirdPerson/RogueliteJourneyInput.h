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

    // Optional second loop. Keep observations separate from the existing
    // detour through the first branch and all ordinary campaign counters.
    struct FBranch
    {
        enum class EStage : uint8
        {
            Before, Elite, Mark, VerifyMark, Station, VerifyHeal, Shop, Receipt,
            ReturnToEvent, ReturnToStation, VerifyStock, Leave, Complete
        };
        EStage Stage = EStage::Before;
        bool bEnabled = false, bFought = false, bHeal = false;
        int32 InitialChests = 0, Relic = INDEX_NONE, Circuit = INDEX_NONE, Rank = 0;
        int32 BeforeEvent = 0, Spent = 0, Price = 0;
        float Health = 0;
        double Since = 0;
    } Branch;

    struct FWeapons
    {
        bool bEnabled = false, bRestoring = false, bComplete = false;
        int32 Primary = INDEX_NONE, Desired = INDEX_NONE, Mask = 0;
        int32 CycleStart = 0, LastCycle = 0, LastPress = 0;
        double NextCycle = 0.;
        bool Required() const { return bEnabled && !bComplete; }
    } Weapons;

    // One optional, observed sequence in a live room. Every retry captures
    // fresh input and route counters so an unrelated reload cannot pass.
    struct FPrecision
    {
        enum class EStage : uint8 { Seek, Aim, Shot, Window, ReloadKey, Reloading, Complete };
        EStage Stage = EStage::Seek;
        bool bEnabled = false;
        int32 Attempts = 0, Interrupts = 0, Floor = 0, Room = INDEX_NONE;
        int32 AimKeys = 0, AttackKeys = 0, ReloadKeys = 0, Headshots = 0, Attacks = 0;
        int32 Opportunities = 0, Uses = 0, Reloads = 0, Ammo = 0, Shots = 0;
        FName Target;
        double Started = 0., Fired = 0., ReloadAt = 0., RetryAt = 0.;
        float Expected = 0.f;
        bool InProgress() const { return bEnabled && Stage != EStage::Seek && Stage != EStage::Complete; }
        bool Required() const { return bEnabled && Stage != EStage::Complete; }
    } Precision;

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
    FString RouteUsage;
    int32 Opportunities = 0, Uses = 0;

    // Requests are accumulated until the end of this tick. The input system
    // sums analog events within a frame, so each axis must be emitted once.
    FVector Motion = FVector::ZeroVector;
    TOptional<FRotator> View;
    FVector2D LastStick = FVector2D::ZeroVector;
    FVector2D LastLook = FVector2D::ZeroVector;
    float Delta = 1.f / 60.f;

    const TCHAR* Device() const { return bPad ? TEXT("pad") : TEXT("keyboard"); }
};
