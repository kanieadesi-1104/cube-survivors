#include "RogueliteSwordDashVerification.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "UnrealClient.h"

namespace
{
    constexpr float GroundZ = 1950.0f;
    struct FMotionCase
    {
        const TCHAR* Name;
        FKey Move;
        int32 JumpPhase; // 0 ground, 1 ascending, 2 descending, 3 descending idle, 4 landing during dash.
        FVector Direction;
        bool Pause = false;
        bool Obstacle = false;
    };
    const TArray<FMotionCase>& Cases()
    {
        static const TArray<FMotionCase> Values = {
            {TEXT("ground_idle"), FKey(), 0, FVector(1, 0, 0)},
            {TEXT("ground_forward"), EKeys::W, 0, FVector(1, 0, 0)},
            {TEXT("ground_left"), EKeys::A, 0, FVector(0, -1, 0)},
            {TEXT("air_ascending_right"), EKeys::D, 1, FVector(0, 1, 0)},
            {TEXT("air_descending_back"), EKeys::S, 2, FVector(-1, 0, 0)},
            {TEXT("air_descending_idle"), FKey(), 3, FVector(1, 0, 0)},
            {TEXT("air_to_ground"), EKeys::W, 4, FVector(1, 0, 0)},
            {TEXT("ground_pause"), EKeys::W, 0, FVector(1, 0, 0), true},
            {TEXT("ground_wall"), EKeys::W, 0, FVector(1, 0, 0), false, true}
        };
        return Values;
    }
}

ARogueliteSwordDashVerification::ARogueliteSwordDashVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARogueliteSwordDashVerification::Check(bool bResult, const FString& Label)
{
    if (!bResult) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("MOTION_V3 %s %s"), bResult ? TEXT("PASS") : TEXT("FAIL"), *Label);
}

void ARogueliteSwordDashVerification::Key(FKey Code, bool bDown)
{
    if (!Code.IsValid() || Held.Contains(Code) == bDown) return;
    PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code,
        bDown ? IE_Pressed : IE_Released, bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    if (bDown) Held.Add(Code); else Held.Remove(Code);
}

void ARogueliteSwordDashVerification::ReleaseKeys()
{
    const TArray<FKey> Keys = Held.Array();
    for (const FKey Code : Keys) Key(Code, false);
    PC->PlayerInput->FlushPressedKeys();
    Held.Reset();
}

AStaticMeshActor* ARogueliteSwordDashVerification::Box(const FVector& Location, const FVector& Scale)
{
    auto* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
    if (Actor)
    {
        auto* Mesh = Actor->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Actor->SetActorScale3D(Scale);
        Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Mesh->SetCollisionObjectType(ECC_WorldStatic);
        Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    }
    return Actor;
}

void ARogueliteSwordDashVerification::ResetPlayer()
{
    ReleaseKeys();
    if (Wall.IsValid()) Wall->Destroy();
    Wall.Reset();
    Player->SetActorRotation(FRotator::ZeroRotator);
    Player->SetActorLocation(FVector(0, 0, GroundZ + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15f), false, nullptr, ETeleportType::TeleportPhysics);
    auto* Movement = Player->GetCharacterMovement();
    // Enter the floor through native landing so the next isolated case has a
    // fresh air dash, just as normal gameplay does. Directly forcing Walking
    // skips ACharacter::Landed and would carry the previous case's air-use flag.
    Movement->SetMovementMode(MOVE_Falling);
    Movement->StopMovementImmediately();
    PC->SetControlRotation(FRotator(-12, 0, 0));
}

void ARogueliteSwordDashVerification::PrepareCase()
{
    ResetPlayer();
    Stage = 1;
    StageStarted = FPlatformTime::Seconds();
    bObservedDash = bPausedOnce = bRepeatedShift = false;
    DashFrames = IdleFrames = 0;
    DeltaSum = MaxTailSpeed = 0;
    UE_LOG(LogTemp, Display, TEXT("MOTION_V3 CASE name=%s requested_fps=%d"), Cases()[CaseIndex].Name, RequestedFPS);
}

void ARogueliteSwordDashVerification::StartDash()
{
    const auto& Test = Cases()[CaseIndex];
    BeforeDash = Player->GetActorLocation();
    BeforeVertical = Player->GetVelocity().Z;
    CountBefore = Player->GetCompletedDashCount();
    StaminaBefore = Player->GetStamina();
    SpentBefore = Player->GetStaminaSpent();
    if (Test.Obstacle)
    {
        Wall = Box(BeforeDash + FVector(150, 0, 0), FVector(.3f, 12, 12));
        Check(Wall.IsValid(), TEXT("wall fixture has blocking collision"));
    }
    Key(EKeys::LeftShift, true);
    DashRequested = FPlatformTime::Seconds();
    Stage = 3;
}

void ARogueliteSwordDashVerification::FinishDash(float DeltaSeconds)
{
    const auto& Test = Cases()[CaseIndex];
    FinalLocation = Player->GetLastDashEndLocation();
    const FVector Displacement = FinalLocation - DashStart;
    const float Distance = Displacement.Size2D();
    const float Expected = Player->GetDashDistance();
    const float OrdinaryFrameDistance = Player->GetCharacterMovement()->MaxWalkSpeed * DeltaSeconds + 3.0f;
    Check(FVector::Dist2D(FinalLocation, Player->GetActorLocation()) <= OrdinaryFrameDistance,
        FString::Printf(TEXT("%s reported end agrees with independently observed actor position"), Test.Name));
    Check(Player->GetCompletedDashCount() == CountBefore + 1,
        FString::Printf(TEXT("%s one physical Shift press/repress sequence completes exactly one dash"), Test.Name));
    if (Test.Obstacle)
    {
        const float Clearance = 150 - 15 - Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
        Check(Distance <= Clearance + 2 && Distance > 10,
            FString::Printf(TEXT("%s collision stops capsule before wall (%.3f cm)"), Test.Name, Distance));
    }
    else
    {
        UnobstructedDistances.Add(Distance);
        Check(FMath::Abs(Distance - Expected) <= 3.0f,
            FString::Printf(TEXT("%s horizontal distance %.3f cm equals configured %.3f cm"), Test.Name, Distance, Expected));
        Check(FVector::DotProduct(Displacement.GetSafeNormal2D(), Test.Direction) > .99f,
            FString::Printf(TEXT("%s follows actual WASD/facing direction"), Test.Name));
    }
    if (Test.JumpPhase)
    {
        Check(FMath::Abs(InitialDashVertical) > 50 && InitialDashVertical < BeforeVertical + 30,
            FString::Printf(TEXT("%s preserves airborne vertical velocity and gravity (before %.3f / first %.3f)"), Test.Name, BeforeVertical, InitialDashVertical));
        Check(Test.JumpPhase == 1 ? Displacement.Z > 20 : Displacement.Z < -20,
            FString::Printf(TEXT("%s continues the jump arc during dash (dz %.3f)"), Test.Name, Displacement.Z));
        if (Test.JumpPhase == 4) Check(Player->GetCharacterMovement()->IsMovingOnGround(),
            TEXT("air-to-ground dash crosses a real landing without changing horizontal distance"));
    }
    UE_LOG(LogTemp, Display, TEXT("MOTION_V3 DISTANCE name=%s requested_fps=%d measured_fps=%.3f horizontal_cm=%.3f expected_cm=%.3f vertical_cm=%.3f frames=%d"),
        Test.Name, RequestedFPS, DashFrames / FMath::Max(DeltaSum, .0001f), Distance, Expected, Displacement.Z, DashFrames);
    ReleaseKeys();
    MaxTailSpeed = Player->GetVelocity().Size2D();
    Stage = 5;
    StageStarted = FPlatformTime::Seconds();
    CaseWorldStarted = GetWorld()->GetTimeSeconds();
}

void ARogueliteSwordDashVerification::SampleSword(float DeltaSeconds)
{
    if (!SwordMesh || !Player->IsSwordSwinging()) return;
    const float Phase = Player->GetSwordCyclePhase();
    const FQuat Pose = Player->GetSwordRelativeTransform().GetRotation();
    if (bHaveSwordSample)
    {
        const float Step = FMath::RadiansToDegrees(PreviousSwordRotation.AngularDistance(Pose));
        LargestPoseStep = FMath::Max(LargestPoseStep, Step);
        bPoseJump |= Step > FMath::Max(45.0f, 1800.0f * DeltaSeconds);
    }
    PreviousSwordRotation = Pose;
    bHaveSwordSample = true;
    // The equipped greatsword's active interval is 24–63% of this attack.
    // Windup and recovery deliberately rotate the edge into and out of that plane.
    constexpr float GreatswordActiveStart = .24f;
    constexpr float GreatswordActiveEnd = .63f;
    if (Phase >= GreatswordActiveStart && Phase <= GreatswordActiveEnd)
    {
        // Greatsword geometry: local Z is length, local X is blade width/edge,
        // local Y is the thin dimension (normal of its broad face). Test the rendered mesh's WORLD basis.
        const FTransform Transform = SwordMesh->GetComponentTransform();
        const FVector Length = Transform.GetUnitAxis(EAxis::Z);
        const FVector FaceNormal = Transform.GetUnitAxis(EAxis::Y);
        const FVector Edge = Transform.GetUnitAxis(EAxis::X);
        bAxisFailure |= FaceNormal.Z < .995f || FMath::Abs(Length.Z) > .01f
            || FVector::DotProduct(Edge, FVector::CrossProduct(FVector::UpVector, Length)) < .995f;
        const FVector Attack = Player->GetSwordAttackDirection().GetSafeNormal2D();
        const float Angle = FMath::RadiansToDegrees(FMath::Atan2(FVector::CrossProduct(Attack, Length).Z, FVector::DotProduct(Attack, Length)));
        if (ActiveSamples) bSweepReversed |= Angle < PreviousSweepAngle - .2f;
        PreviousSweepAngle = Angle;
        MinSweepAngle = FMath::Min(MinSweepAngle, Angle);
        MaxSweepAngle = FMath::Max(MaxSweepAngle, Angle);
        ++ActiveSamples;
    }
    if (Phase > GreatswordActiveEnd && Phase < .99f) ++ReturnSamples;
}

void ARogueliteSwordDashVerification::Capture(double RealNow)
{
    if (!FParse::Param(FCommandLine::Get(), TEXT("capture")) || RealNow < NextCapture || FScreenshotRequest::IsScreenshotRequested()) return;
    // Sparse diagnostic stills avoid GPU readback stalling the very animation
    // being measured. Continuous capture remains available for separate recordings.
    if (FParse::Param(FCommandLine::Get(), TEXT("motionstills")))
    {
        if (Stage != 21) return;
        const float Phase = Player->GetSwordCyclePhase();
        const int32 Key = SwordCycle * 3 + (Phase < .22f ? 0 : Phase < .62f ? 1 : 2);
        static int32 LastStillKey = INDEX_NONE;
        if (Key == LastStillKey) return;
        LastStillKey = Key;
    }
    if (CaptureDirectory.IsEmpty())
    {
        if (!FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory)) CaptureDirectory = FPaths::ProjectSavedDir() / TEXT("SwordDashFrames");
        IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
        FFileHelper::SaveStringToFile(TEXT("frame,seconds,stage,case,sword_phase\n"), *(CaptureDirectory / TEXT("Frames.csv")));
    }
    const FString File = FString::Printf(TEXT("frame-%06d.png"), CaptureFrame);
    FFileHelper::SaveStringToFile(FString::Printf(TEXT("%d,%.6f,%d,%d,%.6f\n"), CaptureFrame, RealNow - Started, Stage, CaseIndex, Player->GetSwordCyclePhase()),
        *(CaptureDirectory / TEXT("Frames.csv")), FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
    FScreenshotRequest::RequestScreenshot(CaptureDirectory / File, false, false);
    ++CaptureFrame;
    NextCapture = RealNow + (Stage >= 20 ? 1.0 / 30.0 : 1.0 / 15.0);
}

void ARogueliteSwordDashVerification::Finish()
{
    if (PC) { ReleaseKeys(); PC->SetPause(false); }
    if (Wall.IsValid()) Wall->Destroy();
    if (Floor.IsValid()) Floor->Destroy();
    UE_LOG(LogTemp, Display, TEXT("MOTION_V3 COMPLETE failures=%d requested_fps=%d cases=%d sword_cycles=%d"), Failures, RequestedFPS, CaseIndex, SwordCycle);
    Stage = 999;
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

void ARogueliteSwordDashVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Stage == 999) return;
    const double Now = FPlatformTime::Seconds();
    if (!Started) { Started = Now; StageStarted = Now; FParse::Value(FCommandLine::Get(), TEXT("motionfps="), RequestedFPS); }
    PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!PC || !Player || !Mode || !PC->PlayerInput)
    {
        if (Now - Started > 20) { Check(false, TEXT("player/controller fixture initialization timeout")); Finish(); }
        return;
    }
    if (Now - Started > 65) { Check(false, TEXT("suite timeout")); Finish(); return; }
    GetWorldTimerManager().ClearAllTimersForObject(Mode);
    Capture(Now);
    auto* Movement = Player->GetCharacterMovement();
    const float WorldNow = GetWorld()->GetTimeSeconds();
    if (Stage == 0)
    {
        if (Now - Started < .5) return;
        AddTickPrerequisiteActor(Player);
        AddTickPrerequisiteComponent(Movement);
        for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
        for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Destroy();
        Floor = Box(FVector(0, 0, GroundZ - 50), FVector(100, 100, 1));
        Check(Floor.IsValid() && Floor->GetStaticMeshComponent()->GetStaticMesh(), TEXT("isolated fixture has real collision floor"));
        PC->StartGame(ERogueliteRole::Swordfighter);
        // Fixture controls camera rotation directly; hardware mouse motion must
        // not turn the fixed directional cases while the user works elsewhere.
        PC->SetIgnoreLookInput(true);
        Player->SetRunActive(true);
        TArray<UStaticMeshComponent*> Components;
        Player->GetComponents(Components);
        for (auto* Component : Components) if (Component->GetFName() == TEXT("WeaponMesh")) SwordMesh = Component;
        Check(SwordMesh && SwordMesh->GetStaticMesh(), TEXT("real equipped sword mesh is present"));
        PrepareCase();
        return;
    }
    if (Stage == 1)
    {
        if (Now - StageStarted < .2 || Player->GetStamina() < 50.f || !Movement->IsMovingOnGround()) return;
        const auto& Test = Cases()[CaseIndex];
        Key(Test.Move, true);
        if (Test.JumpPhase) Key(EKeys::SpaceBar, true);
        CaseWorldStarted = WorldNow;
        Stage = 2;
        return;
    }
    if (Stage == 2)
    {
        const auto& Test = Cases()[CaseIndex];
        const float Elapsed = WorldNow - CaseWorldStarted;
        if (Elapsed >= .08f) Key(EKeys::SpaceBar, false);
        const bool bReady = Test.JumpPhase == 0 ? Elapsed >= .2f
            : Test.JumpPhase == 1 ? (Movement->IsFalling() && Elapsed >= .08f && Player->GetVelocity().Z > 250)
            : (Movement->IsFalling() && Player->GetVelocity().Z < (Test.JumpPhase == 4 ? -520 : -100));
        if (bReady) StartDash();
        else if (Elapsed > 2) { Check(false, FString::Printf(TEXT("%s real Space/WASD failed to reach precondition"), Test.Name)); Finish(); }
        return;
    }
    if (Stage == 3)
    {
        const auto& Test = Cases()[CaseIndex];
        Key(EKeys::LeftShift, false);
        if (Player->IsDashing())
        {
            if (!bObservedDash)
            {
                bObservedDash = true;
                StaminaAfterInput = Player->GetStamina();
                const float ExpectedAfterCost = StaminaBefore - 50.f;
                Check(FMath::IsNearlyEqual(Player->GetStaminaSpent() - SpentBefore, 50.f) &&
                      StaminaAfterInput + .01f >= ExpectedAfterCost &&
                      StaminaAfterInput <= ExpectedAfterCost + DeltaSeconds * 20.f + .05f,
                      FString::Printf(TEXT("%s physical Shift deducts 50 stamina, before %.2f after %.2f"), Test.Name, StaminaBefore, StaminaAfterInput));
                DashStart = Player->GetDashStartLocation();
                InitialDashVertical = Player->GetVelocity().Z;
                DashWorldStarted = WorldNow - DeltaSeconds;
                Check(FVector::Dist2D(DashStart, BeforeDash) <= Movement->MaxWalkSpeed * DeltaSeconds + 3,
                    FString::Printf(TEXT("%s dash starts at observed input position"), Test.Name));
            }
            ++DashFrames;
            DeltaSum += DeltaSeconds;
            if (!bRepeatedShift && WorldNow - DashWorldStarted >= .055f)
            {
                Key(EKeys::LeftShift, true);
                bRepeatedShift = true;
            }
            if (Test.Pause && !bPausedOnce && WorldNow - DashWorldStarted >= .08f)
            {
                ReleaseKeys();
                PC->ShowPauseMenu();
                PausedLocation = Player->GetActorLocation();
                PauseStarted = Now;
                bPausedOnce = true;
                Stage = 4;
            }
        }
        else if (bObservedDash) FinishDash(DeltaSeconds);
        else if (Now - DashRequested > .6) { Check(false, FString::Printf(TEXT("%s real Shift did not start dash"), Test.Name)); Finish(); }
        return;
    }
    if (Stage == 4)
    {
        if (Now - PauseStarted < .3) return;
        Check(UGameplayStatics::IsGamePaused(this) && Player->GetActorLocation().Equals(PausedLocation, .01f) && Player->IsDashing(),
            TEXT("pause freezes in-progress dash position and state"));
        PC->ResumeGame();
        Stage = 3;
        return;
    }
    if (Stage == 5)
    {
        MaxTailSpeed = FMath::Max(MaxTailSpeed, Player->GetVelocity().Size2D());
        if (WorldNow - CaseWorldStarted < .14f) return;
        const auto& Test = Cases()[CaseIndex];
        const bool bNoInput = !Test.Move.IsValid() || Test.Pause;
        Check(MaxTailSpeed <= Movement->MaxWalkSpeed + 3,
            FString::Printf(TEXT("%s no residual dash-speed tail (max %.3f cm/s)"), Test.Name, MaxTailSpeed));
        if (bNoInput)
        {
            Check(Player->GetVelocity().Size2D() < 2,
                FString::Printf(TEXT("%s no-input horizontal velocity returns to zero"), Test.Name));
            if (Test.JumpPhase) Check(Movement->IsFalling() && Player->GetVelocity().Z < -100,
                TEXT("air idle dash ends with horizontal stop while gravity continues"));
        }
        Check(Player->GetCompletedDashCount() == CountBefore + 1 && Player->GetDashCooldownRemaining() == 0.f &&
              FMath::IsNearlyEqual(Player->GetStaminaSpent() - SpentBefore, 50.f) && Player->GetStamina() > StaminaAfterInput,
            FString::Printf(TEXT("%s re-press during movement consumes no extra stamina, recovery resumes with zero cooldown"), Test.Name));
        ++CaseIndex;
        if (CaseIndex < Cases().Num()) PrepareCase();
        else
        {
            float MinDistance = TNumericLimits<float>::Max(), MaxDistance = 0;
            for (float Distance : UnobstructedDistances) { MinDistance = FMath::Min(MinDistance, Distance); MaxDistance = FMath::Max(MaxDistance, Distance); }
            Check(MaxDistance - MinDistance <= 3,
                FString::Printf(TEXT("all unblocked ground/air/direction/pause distances agree (min %.3f max %.3f cm)"), MinDistance, MaxDistance));
            ResetPlayer(); Stage = 20; StageStarted = Now;
        }
        return;
    }
    if (Stage == 20)
    {
        if (Now - StageStarted < .2 || Player->GetAttackCooldownRemaining() > 0) return;
        Player->SetActorRotation(FRotator(0, SwordCycle * 90.0f, 0));
        PC->SetControlRotation(FRotator(-12, SwordCycle * 90.0f, 0));
        SwordCountBefore = Player->GetCompletedSwordCycles();
        ActiveSamples = ReturnSamples = 0;
        bAxisFailure = bPoseJump = bSweepReversed = bHaveSwordSample = false;
        MinSweepAngle = 180; MaxSweepAngle = PreviousSweepAngle = -180; LargestPoseStep = 0;
        Key(EKeys::LeftMouseButton, true);
        StageStarted = Now; Stage = 21;
        return;
    }
    if (Stage == 21)
    {
        Key(EKeys::LeftMouseButton, false);
        SampleSword(DeltaSeconds);
        if (Player->GetCompletedSwordCycles() > SwordCountBefore)
        {
            const float FinalPoseStep = FMath::RadiansToDegrees(PreviousSwordRotation.AngularDistance(Player->GetSwordRelativeTransform().GetRotation()));
            LargestPoseStep = FMath::Max(LargestPoseStep, FinalPoseStep);
            bPoseJump |= FinalPoseStep > FMath::Max(45.0f, 1800.0f * DeltaSeconds);
            Check(Player->GetCompletedSwordCycles() == SwordCountBefore + 1 && ActiveSamples >= 3 && ReturnSamples >= 3,
                FString::Printf(TEXT("sword yaw=%d real LMB traverses active sweep and gradual return (active %d return %d)"), SwordCycle * 90, ActiveSamples, ReturnSamples));
            Check(!bAxisFailure, FString::Printf(TEXT("sword yaw=%d active world-space blade face normal is up and sharp edge follows sweep tangent"), SwordCycle * 90));
            Check(!bSweepReversed && MaxSweepAngle - MinSweepAngle > 70,
                FString::Printf(TEXT("sword yaw=%d active blade sweeps continuously across target (%.2f to %.2f deg)"), SwordCycle * 90, MinSweepAngle, MaxSweepAngle));
            Check(!bPoseJump && Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), .001f),
                FString::Printf(TEXT("sword yaw=%d closes exactly without a one-frame return jump (max step %.2f deg)"), SwordCycle * 90, LargestPoseStep));
            ++SwordCycle;
            if (SwordCycle >= 3) Finish();
            else { Stage = 20; StageStarted = Now; }
        }
        else if (Now - StageStarted > 2) { Check(false, TEXT("real LMB sword cycle timeout")); Finish(); }
    }
}
