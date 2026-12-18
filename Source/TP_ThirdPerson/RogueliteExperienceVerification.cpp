#include "RogueliteExperienceVerification.h"
#include "RogueliteMVP.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace
{
	int32 ExperienceFailures = 0;
	int32 ReloadPhase = 0;
	float SavedSensitivity = 1;
	bool SavedInvert = false;
	bool SavedSettings = false;
	int32 CaptureFrame = 0;
	double NextCapture = 0;
	FString CaptureDirectory;
	const FKey MovementKeys[] = { EKeys::W, EKeys::D, EKeys::S, EKeys::A };
	const FVector MovementDirections[] = { FVector(1, 0, 0), FVector(0, 1, 0), FVector(-1, 0, 0), FVector(0, -1, 0) };
}

ARogueliteExperienceVerification::ARogueliteExperienceVerification()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ARogueliteExperienceVerification::Check(bool Condition, const TCHAR* Label)
{
	if (!Condition) ++ExperienceFailures;
	UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE %s %s"), Condition ? TEXT("PASS") : TEXT("FAIL"), Label);
}

void ARogueliteExperienceVerification::Finish()
{
	for (FKey Code : MovementKeys) Key(Code, false);
	Key(EKeys::Escape, false);
	if (SavedSettings) { PC->SetMouseSensitivity(SavedSensitivity); PC->SetInvertLookY(SavedInvert); }
	UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE COMPLETE failures=%d"), ExperienceFailures);
	if (CaptureFrame) UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE_CAPTURE frames=%d directory=%s"), CaptureFrame, *CaptureDirectory);
	Stage = 999;
	FPlatformMisc::RequestExitWithStatus(false, ExperienceFailures ? 1 : 0);
}

void ARogueliteExperienceVerification::Key(FKey Code, bool Down)
{
	PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code,
		Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
}

void ARogueliteExperienceVerification::Mouse(FKey Axis, float Amount, float DeltaSeconds)
{
	PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Axis,
		Amount, FMath::Max(DeltaSeconds, 0.001f), 1, FPlatformTime::Cycles64()));
}

void ARogueliteExperienceVerification::Advance(int32 Next, float Delay)
{
	Stage = Next;
	Deadline = FPlatformTime::Seconds() + Delay;
}

void ARogueliteExperienceVerification::StartCameraProbe(int32 Next)
{
	PC->PlayerInput->FlushPressedKeys();
	CameraSamples = CameraDrainFrames = 0;
	Advance(Next);
}

void ARogueliteExperienceVerification::ResetCombat(const FVector& EnemyLocation)
{
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Destroy();
	if (Wall.IsValid()) Wall->Destroy();
	Player->SetRole(ERogueliteRole::Swordfighter);
	Player->SetRunActive(true);
	Player->SetActorLocation(FVector(0, 0, 90.15f));
	Player->GetCharacterMovement()->StopMovementImmediately();
	Player->SetActorRotation(FRotator::ZeroRotator);
	PC->SetControlRotation(FRotator(-25, 35, 0));
	FActorSpawnParameters Parameters;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARogueliteEnemy* Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(EnemyLocation, FRotator::ZeroRotator, Parameters);
	Enemy->Configure(ERogueliteEnemyType::Guard);
	Enemy->SetActorTickEnabled(false);
	Enemy->GetCharacterMovement()->DisableMovement();
	Target = Enemy;
	PreviousHP = Enemy->GetHealth();
	LastCycles = Player->GetCompletedSwordCycles();
	ClosedCycles = DamageEvents = 0;
	bSwingMoved = bEarlyDamage = bOutsideSweepDamage = bDoubleHit = bPoseDrift = false;
	LastHitCycle = INDEX_NONE;
}

void ARogueliteExperienceVerification::ObserveSwing()
{
	if (!Target.IsValid()) return;
	const int32 Cycles = Player->GetCompletedSwordCycles();
	const float Phase = Player->GetSwordCyclePhase();
	const FTransform Pose = Player->GetSwordRelativeTransform();
	if (Player->IsSwordSwinging() && Phase > 0.05f && Phase < 0.9f && !Pose.Equals(Player->GetSwordRestTransform(), 0.01f)) bSwingMoved = true;
	if (Target->GetHealth() < PreviousHP)
	{
		++DamageEvents;
		bEarlyDamage |= Phase < 0.20f;
		bOutsideSweepDamage |= !Player->IsSwordSwinging() || Phase > 0.70f;
		bDoubleHit |= LastHitCycle == Cycles;
		LastHitCycle = Cycles;
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE HIT cycle=%d phase=%.3f hp=%.1f direction=%s"), Cycles, Phase, Target->GetHealth(), *Player->GetSwordAttackDirection().ToString());
	}
	PreviousHP = Target->GetHealth();
	if (Cycles > LastCycles)
	{
		ClosedCycles += Cycles - LastCycles;
		bPoseDrift |= !Pose.Equals(Player->GetSwordRestTransform(), 0.001f);
		LastCycles = Cycles;
	}
}

void ARogueliteExperienceVerification::CheckSwing(const TCHAR* Label)
{
	Check(DamageEvents >= 3 && Target.IsValid() && Target->GetHealth() < 520, Label);
	Check(bSwingMoved && ClosedCycles >= 3 && !bPoseDrift, TEXT("visible swing changes pose and three complete cycles return exactly to rest"));
	Check(!bEarlyDamage && !bOutsideSweepDamage && !bDoubleHit, TEXT("damage occurs once per target per active sweep, never on windup or recovery"));
	Check(FMath::Abs(FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, 0)) < 1.0f && FMath::Abs(FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw, 35)) < 1.0f,
		TEXT("automatic sword aiming changes neither actor movement facing nor camera yaw"));
}

void ARogueliteExperienceVerification::BeginWrapFixture()
{
	const float Angle = FMath::DegreesToRadians(179.0f);
	ResetCombat(FVector(FMath::Cos(Angle) * 200, FMath::Sin(Angle) * 200, 90.15f));
	PC->SetControlRotation(FRotator(-25, -10, 0));
	TArray<USceneComponent*> Components;
	Player->GetComponents(Components);
	for (USceneComponent* Component : Components)
	{
		if (Component->GetFName() == TEXT("WeaponMesh")) ObservedWeapon = Component;
		if (Component->GetFName() == TEXT("SwordGripPivot")) ObservedGrip = Component;
	}
	Check(ObservedWeapon.IsValid() && ObservedGrip.IsValid(), TEXT("world animation observability includes weapon and grip pivot"));
	if (ObservedGrip.IsValid()) GripRest = ObservedGrip->GetRelativeTransform();
	WorldSamples = 0; LargestRotationStep = 0; bCrossedYawSeam = bWorldSnap = false;
	Advance(36);
}

void ARogueliteExperienceVerification::ObserveWorldContinuity(float DeltaSeconds)
{
	if (!ObservedWeapon.IsValid() || !ObservedGrip.IsValid()) return;
	const FQuat Rotation = ObservedWeapon->GetComponentQuat();
	const float Degrees = FMath::RadiansToDegrees(PreviousWorldRotation.AngularDistance(Rotation));
	LargestRotationStep = FMath::Max(LargestRotationStep, Degrees);
	if (Degrees > 60.0f)
	{
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE WORLD_STEP degrees=%.3f dt=%.5f phase=%.3f actor_yaw=%.3f pivot_yaw=%.3f variant=%d"),
			Degrees, DeltaSeconds, Player->GetSwordCyclePhase(), Player->GetActorRotation().Yaw, ObservedGrip->GetRelativeRotation().Yaw, WrapVariant);
	}
	// At the requested 60 Hz a legitimate sweep stays well below 60 degrees/frame.
	// Tolerate low-render-rate samples while retaining the abrupt seam-jump check.
	bWorldSnap |= Degrees > FMath::Max(60.0f, DeltaSeconds * 3600.0f);
	const FVector RootDelta = Player->GetActorLocation() - PreviousRootLocation;
	const float GripStep = (ObservedGrip->GetComponentLocation() - PreviousGripLocation - RootDelta).Size();
	bWorldSnap |= GripStep > FMath::Max(35.0f, DeltaSeconds * 2100.0f);
	const float Offset = FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, Player->GetSwordAttackDirection().Rotation().Yaw);
	bCrossedYawSeam |= PreviousWrappedOffset > 170 && Offset < -160;
	PreviousWorldRotation = Rotation; PreviousGripLocation = ObservedGrip->GetComponentLocation();
	PreviousRootLocation = Player->GetActorLocation(); PreviousWrappedOffset = Offset; ++WorldSamples;
}

void ARogueliteExperienceVerification::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Stage == 999 || Stage == 998) return;
	PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
	Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!PC || !Player || !Mode || !PC->PlayerInput) return;
	const double Now = FPlatformTime::Seconds();
	if (FParse::Param(FCommandLine::Get(), TEXT("captureframes")) && Now >= NextCapture && !FScreenshotRequest::IsScreenshotRequested())
	{
		if (CaptureDirectory.IsEmpty())
		{
			if (!FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory)) CaptureDirectory = FPaths::ProjectSavedDir() / TEXT("ExperienceFrames");
			IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
		}
		FScreenshotRequest::RequestScreenshot(CaptureDirectory / FString::Printf(TEXT("frame-%05d.png"), CaptureFrame++), true, false);
		NextCapture = Now + 0.1;
	}
	if (Started == 0)
	{
		// Sample the player's completed state for this frame. Without these prerequisites,
		// an alternating screenshot stall can pair last frame's pose with this frame's dt.
		AddTickPrerequisiteActor(Player);
		AddTickPrerequisiteComponent(Player->GetCharacterMovement());
		Started = Now; Deadline = Now + 0.25;
	}
	if (Now - Started > 100) { Check(false, TEXT("experience regression timed out")); Finish(); return; }
	// Normal waves are suppressed only in this fixture; selected stationary enemies use production damage.
	if (Mode->IsRunStarted()) GetWorldTimerManager().ClearAllTimersForObject(Mode);
	if (Stage >= 6 && Stage <= 9)
	{
		// Fixed input distance, independent of screenshot overhead / rendered frame rate.
		// Drain pending axis input before resetting control rotation or changing inversion.
		if (CameraSamples < 20)
		{
			Mouse(Stage <= 7 ? EKeys::MouseX : EKeys::MouseY, 10, DeltaSeconds);
			++CameraSamples;
			return;
		}
		if (++CameraDrainFrames < 3) return;
	}
	if (Stage == 21 || Stage == 25) ObserveSwing();
	if (Stage == 37 || Stage == 38) ObserveWorldContinuity(DeltaSeconds);
	if (Now < Deadline) return;
	switch (Stage)
	{
	case 0:
	{
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Main && PC->IsPaused() && !Mode->IsRunStarted() && !PC->IsGameplayInputAllowed(), TEXT("boot opens main menu with no active run and gameplay input disabled"));
		int32 Alive = 0; for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) if (It->IsAlive()) ++Alive;
		Check(Alive == 0 && Mode->GetKillCount() == 0 && Player->GetGold() == 0, TEXT("main menu has no waves or inherited progress"));
		if (!SavedSettings) { SavedSensitivity = PC->GetMouseSensitivity(); SavedInvert = PC->IsInvertLookY(); SavedSettings = true; }
		if (ReloadPhase)
		{
			Check(FMath::IsNearlyEqual(PC->GetMouseSensitivity(), 1.65f) && PC->IsInvertLookY(), TEXT("settings persist across return-to-main level reload"));
			Check(Player->GetLevel() == 1 && !Player->IsDead() && !Player->IsSwordSwinging(), TEXT("returned main menu owns fresh alive pawn without stale attack"));
			if (ReloadPhase == 2) { Finish(); return; }
			PC->StartGame(ERogueliteRole::Gunner); Advance(91, 0.25f); return;
		}
		PositionBefore = Player->GetActorLocation(); ClockBefore = Mode->GetRunTime();
		Key(EKeys::W, true); Key(EKeys::SpaceBar, true); Key(EKeys::LeftShift, true);
		Advance(1, 0.35f); break;
	}
	case 1:
		Key(EKeys::W, false); Key(EKeys::SpaceBar, false); Key(EKeys::LeftShift, false);
		Check(Player->GetActorLocation().Equals(PositionBefore, 0.01f) && FMath::IsNearlyEqual(ClockBefore, Mode->GetRunTime()), TEXT("main menu blocks movement, jump, dash and run clock"));
		PC->ShowSettings(); Advance(2, 0.15f); break;
	case 2:
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Settings && PC->IsPaused(), TEXT("main menu opens settings without starting game"));
		PC->SetMouseSensitivity(1.65f); PC->SetInvertLookY(true); PC->BackFromSettings(); Advance(3, 0.15f); break;
	case 3:
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Main && !Mode->IsRunStarted(), TEXT("settings Back returns to main menu"));
		PC->StartGame(ERogueliteRole::Swordfighter); Advance(4, 0.5f); break;
	case 4:
		Check(Mode->IsRunStarted() && Player->GetRole() == ERogueliteRole::Swordfighter && !PC->IsPaused() && PC->GetMenuScreen() == ERogueliteMenuScreen::None && PC->IsGameplayInputAllowed(), TEXT("Start selects swordfighter and enters active gameplay"));
		Player->GetCharacterMovement()->StopMovementImmediately(); Player->SetActorRotation(FRotator::ZeroRotator); PC->SetControlRotation(FRotator(-25, 0, 0));
		PC->SetMouseSensitivity(0.5f); StartCameraProbe(6); break;
	case 6:
		LowSensitivityYaw = PC->GetControlRotation().Yaw;
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE CAMERA low_sensitivity_yaw=%.3f actor_yaw=%.3f samples=%d"), LowSensitivityYaw, Player->GetActorRotation().Yaw, CameraSamples);
		Check(FMath::Abs(LowSensitivityYaw) > 5 && FMath::Abs(Player->GetActorRotation().Yaw) < 0.1f, TEXT("actual MouseX input turns camera while idle character keeps its facing"));
		PC->SetMouseSensitivity(1.5f); PC->SetControlRotation(FRotator(-25, 0, 0)); StartCameraProbe(7); break;
	case 7:
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE CAMERA high_sensitivity_yaw=%.3f samples=%d"), PC->GetControlRotation().Yaw, CameraSamples);
		Check(FMath::Abs(PC->GetControlRotation().Yaw) > FMath::Abs(LowSensitivityYaw) * 1.7f, TEXT("mouse sensitivity setting changes actual camera input response"));
		PC->SetInvertLookY(false); PC->SetControlRotation(FRotator::ZeroRotator); StartCameraProbe(8); break;
	case 8:
		PitchNormal = PC->GetControlRotation().Pitch;
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE CAMERA normal_pitch=%.3f samples=%d"), PitchNormal, CameraSamples);
		PC->SetInvertLookY(true); PC->SetControlRotation(FRotator::ZeroRotator); StartCameraProbe(9); break;
	case 9:
		UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE CAMERA inverted_pitch=%.3f samples=%d"), PC->GetControlRotation().Pitch, CameraSamples);
		Check(FMath::UnwindDegrees(PitchNormal) * FMath::UnwindDegrees(PC->GetControlRotation().Pitch) < -1, TEXT("invert-Y setting reverses actual MouseY input"));
		PC->SetMouseSensitivity(1.65f); PC->SetControlRotation(FRotator(-25, 0, 0));
		Advance(10); break;
	case 10:
		Player->SetActorLocation(FVector(0, 0, 90.15f)); Player->GetCharacterMovement()->StopMovementImmediately();
		PositionBefore = Player->GetActorLocation(); Key(MovementKeys[MoveIndex], true); Advance(11, 0.45f); break;
	case 11:
	{
		Key(MovementKeys[MoveIndex], false);
		const FVector Moved = Player->GetActorLocation() - PositionBefore;
		const bool Correct = FVector::DotProduct(Moved, MovementDirections[MoveIndex]) > 100 && FVector::DotProduct(Player->GetActorForwardVector(), MovementDirections[MoveIndex]) > 0.9f;
		Check(Correct, *FString::Printf(TEXT("%s moves and turns character toward travel direction"), *MovementKeys[MoveIndex].ToString()));
		Check(FMath::Abs(PC->GetControlRotation().Yaw) < 0.1f, TEXT("movement-facing rotation does not rotate camera"));
		Player->GetCharacterMovement()->StopMovementImmediately();
		if (++MoveIndex < 4) Advance(10, 0.05f); else Advance(20, 0.1f);
		break;
	}
	case 20:
		ResetCombat(FVector(-220, 0, 90.15f)); Advance(21); break;
	case 21:
		if (!bPausedCycle && Player->IsSwordSwinging() && Player->GetSwordCyclePhase() > 0.08f && Player->GetSwordCyclePhase() < 0.20f)
		{
			Key(EKeys::Escape, true); Advance(22, 0.08f); break;
		}
		if (ClosedCycles >= 3) { CheckSwing(TEXT("rear enemy takes repeated automatic sword hits without player turning")); ResetCombat(FVector(0, 220, 90.15f)); Advance(25); }
		break;
	case 22:
		Key(EKeys::Escape, false);
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Pause && PC->IsPaused(), TEXT("Esc opens actual pause menu during sword windup"));
		PoseBefore = Player->GetSwordRelativeTransform(); PhaseBefore = Player->GetSwordCyclePhase(); ClockBefore = Mode->GetRunTime(); PreviousHP = Target->GetHealth();
		Advance(23, 0.4f); break;
	case 23:
		Check(PoseBefore.Equals(Player->GetSwordRelativeTransform(), 0.0001f) && FMath::IsNearlyEqual(PhaseBefore, Player->GetSwordCyclePhase()) && FMath::IsNearlyEqual(ClockBefore, Mode->GetRunTime()) && Target->GetHealth() == PreviousHP,
			TEXT("pause freezes swing pose, animation phase, damage and game clock"));
		PC->ShowSettings(); Advance(24, 0.25f); break;
	case 24:
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Settings && PC->IsPaused(), TEXT("pause settings preserve the paused run"));
		PC->BackFromSettings(); Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Pause, TEXT("settings Back returns to pause menu"));
		Key(EKeys::Escape, true); bPausedCycle = true; Advance(26, 0.1f); break;
	case 26:
		Key(EKeys::Escape, false); Check(!PC->IsPaused() && PC->GetMenuScreen() == ERogueliteMenuScreen::None, TEXT("Esc resumes paused gameplay"));
		Advance(21); break;
	case 25:
		if (ClosedCycles >= 3)
		{
			CheckSwing(TEXT("side enemy takes repeated automatic sword hits without camera aiming"));
			ResetCombat(FVector(0, 220, 90.15f)); PC->SetControlRotation(FRotator(-25, 0, 0)); Advance(30);
		}
		break;
	case 30:
		if (Player->IsSwordSwinging() && Player->GetSwordCyclePhase() < 0.1f)
		{ PositionBefore = Player->GetActorLocation(); Key(EKeys::W, true); Advance(31, 0.22f); }
		break;
	case 31:
		Key(EKeys::W, false);
		Check(Player->GetActorLocation().X > PositionBefore.X + 25 && Player->GetActorForwardVector().X > 0.9f && FMath::Abs(PC->GetControlRotation().Yaw) < 0.1f, TEXT("moving during sword attack follows WASD without attack dragging movement or camera"));
		Player->GetCharacterMovement()->StopMovementImmediately(); Advance(32, 0.6f); break;
	case 32:
		Check(Target.IsValid() && Target->GetHealth() < 520, TEXT("automatic side strike still lands while player moves forward"));
		BeginWrapFixture(); break;
	case 36:
		if (Player->IsSwordSwinging() && Player->GetSwordCyclePhase() >= (WrapVariant == 0 ? 0.09f : 0.73f))
		{
			if (!ObservedWeapon.IsValid() || !ObservedGrip.IsValid()) { Advance(40); break; }
			PreviousWorldRotation = ObservedWeapon->GetComponentQuat(); PreviousGripLocation = ObservedGrip->GetComponentLocation();
			PreviousRootLocation = PositionBefore = Player->GetActorLocation();
			PreviousWrappedOffset = FMath::FindDeltaAngleDegrees(Player->GetActorRotation().Yaw, Player->GetSwordAttackDirection().Rotation().Yaw);
			Key(EKeys::W, true); Advance(37, 0.15f);
		}
		break;
	case 37:
		Key(EKeys::W, false); Player->GetCharacterMovement()->StopMovementImmediately(); Advance(38); break;
	case 38:
		if (Player->GetCompletedSwordCycles() > 0)
		{
			Check(bCrossedYawSeam && WorldSamples >= 5 && Player->GetActorLocation().X > PositionBefore.X + 10,
				WrapVariant == 0 ? TEXT("real W movement crosses the actor-target 180-degree boundary during windup") : TEXT("real W movement crosses the actor-target 180-degree boundary during recovery"));
			Check(!bWorldSnap, TEXT("weapon world rotation and grip position remain continuous across the yaw boundary"));
			Check(Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), 0.001f) && ObservedGrip->GetRelativeTransform().Equals(GripRest, 0.001f), TEXT("completed seam-crossing cycle closes both weapon and grip exactly"));
			UE_LOG(LogTemp, Display, TEXT("MVP_EXPERIENCE WORLD_CONTINUITY variant=%d samples=%d max_rotation_step=%.2f crossed_seam=%d moved_x=%.3f"),
				WrapVariant, WorldSamples, LargestRotationStep, bCrossedYawSeam, Player->GetActorLocation().X - PositionBefore.X);
			if (++WrapVariant < 2) BeginWrapFixture(); else Advance(40);
		}
		break;
	case 40:
		ResetCombat(FVector(-220, 0, 90.15f));
		{
			AStaticMeshActor* Box = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-110, 0, 200), FRotator::ZeroRotator);
			Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
			Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
			Box->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			Box->SetActorScale3D(FVector(0.15f, 4, 4)); Wall = Box;
		}
		Advance(33, 2.5f); break;
	case 33:
		Check(Target.IsValid() && Target->GetHealth() == 520, TEXT("rear acquisition never damages through wall"));
		Wall->Destroy(); Advance(34); break;
	case 34:
		if (Player->IsSwordSwinging() && Player->GetSwordCyclePhase() > 0.08f)
		{ Player->ReceiveEnemyHit(10000); Advance(35, 0.2f); }
		break;
	case 35:
		Check(Player->IsDead() && !Player->IsSwordSwinging() && Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), 0.001f), TEXT("death cancels swing and restores exact rest pose"));
		ReloadPhase = 1; Stage = 998; PC->ShowMainMenu(); break;
	case 91:
		Check(Mode->IsRunStarted() && !Mode->IsRunOver() && Player->GetRole() == ERogueliteRole::Gunner && Player->GetLevel() == 1 && Player->GetGold() == 0 && Mode->GetKillCount() == 0,
			TEXT("new run after returning main starts chosen role with clean progress"));
		Player->AddGold(17); PC->ShowPauseMenu(); Advance(92, 0.1f); break;
	case 92:
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Pause && Player->GetGold() == 17, TEXT("pause menu preserves existing progress"));
		ReloadPhase = 2; Stage = 998; PC->ShowMainMenu(); break;
	default: Check(false, TEXT("unknown experience verifier stage")); Finish(); break;
	}
}
