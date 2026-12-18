#include "RoguelitePlaythrough.h"
#include "RogueliteMVP.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "TimerManager.h"

namespace
{
	int32 RestartAudit = 0; int32 PlayFailures = 0; double SessionStarted = 0;
	int32 CaptureFrame = 0; double NextCapture = 0; FString CaptureDirectory;
	TArray<float> FrameTimes;
}

ARoguelitePlaythrough::ARoguelitePlaythrough()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ARoguelitePlaythrough::Check(bool Result, const FString& Label)
{
	if (!Result) ++PlayFailures;
	UE_LOG(LogTemp, Display, TEXT("MVP_FULL %s %s"), Result ? TEXT("PASS") : TEXT("FAIL"), *Label);
}

void ARoguelitePlaythrough::Finish()
{
	Move(FVector::ZeroVector);
	UE_LOG(LogTemp, Display, TEXT("MVP_FULL COMPLETE failures=%d seed=%d"), PlayFailures, Mode->GetRunSeed());
	if (CaptureFrame) UE_LOG(LogTemp, Display, TEXT("MVP_CAPTURE frames=%d directory=%s"), CaptureFrame, *CaptureDirectory);
	if (FrameTimes.Num())
	{
		float Total = 0; for (float Frame : FrameTimes) Total += Frame;
		FrameTimes.Sort([](float A, float B) { return A > B; });
		const int32 SlowCount = FMath::Max(1, FrameTimes.Num() / 100);
		float SlowTotal = 0; for (int32 Index = 0; Index < SlowCount; ++Index) SlowTotal += FrameTimes[Index];
		UE_LOG(LogTemp, Display, TEXT("MVP_PERF frames=%d mean_fps=%.2f one_percent_low=%.2f"), FrameTimes.Num(), FrameTimes.Num() / Total, SlowCount / SlowTotal);
	}
	FPlatformMisc::RequestExitWithStatus(false, PlayFailures ? 1 : 0);
	Phase = 99;
}

void ARoguelitePlaythrough::Key(FKey Code, bool Down)
{
	if (Down == Held.Contains(Code)) return;
	PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code,
		Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
	if (Down) Held.Add(Code); else Held.Remove(Code);
}

void ARoguelitePlaythrough::Pulse(FKey Code) { Key(Code, true); Pulses.AddUnique(Code); }

void ARoguelitePlaythrough::Move(const FVector& Direction)
{
	if (Direction.IsNearlyZero()) { Key(EKeys::W, false); return; }
	PC->SetControlRotation(FRotator(-28.0f, Direction.Rotation().Yaw, 0));
	Key(EKeys::W, true);
}

void ARoguelitePlaythrough::WalkTo(const FVector& Destination, float StopDistance)
{
	const FVector Here = PawnCharacter->GetActorLocation();
	if (FVector::Dist2D(Here, Destination) <= StopDistance) { Move(FVector::ZeroVector); return; }
	const float Time = GetWorld()->GetTimeSeconds();
	if (Time >= NextPathTime || FVector::DistSquared(Destination, LastDestination) > 10000.0f)
	{
		NextPathTime = Time + 0.35f;
		LastDestination = Destination;
		UNavigationPath* Path = UNavigationSystemV1::FindPathToLocationSynchronously(this, Here, Destination);
		PathPoints = Path && Path->IsValid() && !Path->IsPartial() ? Path->PathPoints : TArray<FVector>();
		PathIndex = 1;
	}
	while (PathPoints.IsValidIndex(PathIndex) && FVector::Dist2D(Here, PathPoints[PathIndex]) < 65.0f) ++PathIndex;
	if (PathPoints.IsValidIndex(PathIndex)) { Move((PathPoints[PathIndex] - Here).GetSafeNormal2D()); return; }
	Move(FVector::ZeroVector);
}

void ARoguelitePlaythrough::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	PawnCharacter = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
	Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!PC || !PawnCharacter || !Mode || !PC->PlayerInput || Phase == 99) return;
	for (FKey Code : Pulses) Key(Code, false);
	Pulses.Reset();
	if (Phase == 98) return;
	const double Now = FPlatformTime::Seconds();
	if (SessionStarted == 0) SessionStarted = Now;
	if (FParse::Param(FCommandLine::Get(), TEXT("captureframes")) && Now >= NextCapture && !FScreenshotRequest::IsScreenshotRequested())
	{
		if (CaptureDirectory.IsEmpty())
		{
			if (!FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory)) CaptureDirectory = FPaths::ProjectSavedDir() / TEXT("DemoFrames");
			IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
		}
		FScreenshotRequest::RequestScreenshot(CaptureDirectory / FString::Printf(TEXT("frame-%05d.png"), CaptureFrame++), false, false);
		NextCapture = Now + 0.1;
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("perfverify")) && !PC->IsPaused() && DeltaSeconds > 0 && Now - SessionStarted > 5) FrameTimes.Add(DeltaSeconds);
	if (Now - SessionStarted > 360.0) { Check(false, TEXT("complete playthrough timed out")); Finish(); return; }
	if (Now > NextLog)
	{
		NextLog = Now + 10;
		UE_LOG(LogTemp, Display, TEXT("MVP_FULL progress phase=%d role=%s kills=%d hp=%.0f gold=%d time=%.1f position=%s"),
			Phase, *PawnCharacter->GetRoleLabel(), Mode->GetKillCount(), PawnCharacter->GetHealth(), PawnCharacter->GetGold(), Mode->GetRunTime(), *PawnCharacter->GetActorLocation().ToString());
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("routeverify")))
	{
		// A movement-only fixture. Never teleport the pawn or bypass CharacterMovement.
		GetWorldTimerManager().ClearAllTimersForObject(Mode);
		PawnCharacter->SetRunActive(false);
		for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
		if (Phase == 0)
		{
			for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It) RouteTargets.Add(It->GetActorLocation());
			for (TActorIterator<ARogueliteAltar> It(GetWorld()); It; ++It) RouteTargets.Add(It->GetActorLocation());
			Check(RouteTargets.Num() == 4, TEXT("route contains all three chest tiers and altar"));
			Phase = 10;
		}
		if (Now - SessionStarted < 3.0) return;
		if (PawnCharacter->IsDead()) { Check(false, TEXT("route pawn fell")); Finish(); return; }
		if (RouteIndex >= RouteTargets.Num()) { Check(true, TEXT("physically walked from spawn to all chests and altar")); Finish(); return; }
		const FVector Target = RouteTargets[RouteIndex];
		if (FVector::Dist2D(PawnCharacter->GetActorLocation(), Target) < 255 && FMath::Abs(PawnCharacter->GetActorLocation().Z - Target.Z) < 150)
		{
			UE_LOG(LogTemp, Display, TEXT("MVP_ROUTE reached=%d seed=%d"), RouteIndex, Mode->GetRunSeed());
			++RouteIndex;
		}
		else WalkTo(Target - Target.GetSafeNormal2D() * 180);
		return;
	}
	if (Phase == 0)
	{
		Pulse(Mode->GetRunSeed() % 2 == 0 ? EKeys::Two : EKeys::One);
		if (RestartAudit)
		{
			Check(!Mode->IsRunOver() && Mode->GetKillCount() == 0 && PawnCharacter->GetLevel() == 1 && PawnCharacter->GetGold() == 0 && !PawnCharacter->IsDead(),
				RestartAudit == 1 ? TEXT("R restarts after victory with clean state") : TEXT("R restarts after death with clean state"));
			if (RestartAudit == 2) { Finish(); return; }
			Phase = 5;
			return;
		}
		for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It) if (It->GetTier() == 0) Chest = *It;
		for (TActorIterator<ARogueliteAltar> It(GetWorld()); It; ++It) Altar = *It;
		Check(Chest.IsValid() && Altar.IsValid(), TEXT("chest and altar exist"));
		Phase = 1;
		return;
	}
	if (PawnCharacter->HasPendingUpgrade())
	{
		Move(FVector::ZeroVector);
		if (UpgradeSince == 0) UpgradeSince = Now;
		if (Now - UpgradeSince < 0.6) return;
		int32 Choice = 0;
		int32 BestScore = -1;
		TSet<int32> Kinds;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const int32 Kind = PawnCharacter->GetUpgradeKind(Index);
			Kinds.Add(Kind);
			const int32 Score = Kind == 2 ? 6 : Kind == 5 ? 5 : Kind == 0 ? 4 : Kind == 1 ? 3 : 1;
			if (Score > BestScore) { Choice = Index; BestScore = Score; }
		}
		Check(Kinds.Num() == 3 && !Kinds.Contains(INDEX_NONE), TEXT("level-up has three distinct valid choices"));
		Pulse(Choice == 0 ? EKeys::One : Choice == 1 ? EKeys::Two : EKeys::Three);
		return;
	}
	UpgradeSince = 0;
	if (Mode->IsRunOver())
	{
		Move(FVector::ZeroVector);
		if (EndScreenSince == 0) { EndScreenSince = Now; ResultClock = Mode->GetRunTime(); }
		if (Now - EndScreenSince < 1.5) return;
		Check(FMath::IsNearlyEqual(ResultClock, Mode->GetRunTime()), TEXT("result screen freezes run clock"));
		if (RestartAudit == 0)
		{
			Check(Mode->DidWin() && !PawnCharacter->IsDead(), TEXT("kill objective, altar and boss produce victory"));
			Check(PawnCharacter->GetLevel() >= 3, TEXT("collected combat rewards produce multiple level-ups before victory"));
			Check(SawSlam && SawCleave, TEXT("both boss telegraphs observed in live combat"));
			if (!Mode->DidWin()) { Finish(); return; }
			RestartAudit = 1;
		}
		else
		{
			Check(!Mode->DidWin() && PawnCharacter->IsDead(), TEXT("falling out produces defeat, never victory"));
			RestartAudit = 2;
		}
		Pulse(EKeys::R);
		Phase = 98;
		return;
	}
	if (Phase == 1)
	{
		if (Mode->GetKillCount() < Mode->GetKillGoal())
		{
			ARogueliteEnemy* Nearest = nullptr;
			float Distance = TNumericLimits<float>::Max();
			for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
			{
				const float Candidate = FVector::Dist2D(PawnCharacter->GetActorLocation(), It->GetActorLocation());
				if (It->IsAlive() && Candidate < Distance) { Distance = Candidate; Nearest = *It; }
			}
			Move(FVector::ZeroVector);
			if (Nearest && Nearest->IsTelegraphing() && Distance < 220)
			{
				UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
				float Closest = TNumericLimits<float>::Max();
				FVector Escape = PawnCharacter->GetActorLocation();
				for (int32 Index = 0; Index < 16; ++Index)
				{
					const float Angle = Index * 2 * PI / 16;
					FNavLocation Safe;
					const FVector Candidate = Nearest->GetActorLocation() + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * 340;
					if (!Nav || !Nav->ProjectPointToNavigation(Candidate, Safe, FVector(30, 30, 160))) continue;
					const float Travel = FVector::Dist2D(PawnCharacter->GetActorLocation(), Safe.Location);
					if (Travel < Closest) { Escape = Safe.Location; Closest = Travel; }
				}
				WalkTo(Escape, 40);
			}
			return;
		}
		Check(Mode->GetKillCount() == Mode->GetKillGoal(), TEXT("automatic combat reaches the exact arena objective"));
		Phase = 2;
	}
	if (Phase == 2 && Chest.IsValid())
	{
		if (FVector::Dist2D(PawnCharacter->GetActorLocation(), Chest->GetActorLocation()) < 255 && FMath::Abs(PawnCharacter->GetActorLocation().Z - Chest->GetActorLocation().Z) < 150)
		{
			Move(FVector::ZeroVector);
			GoldBefore = PawnCharacter->GetGold();
			Pulse(EKeys::E);
			Phase = 3;
		}
		else WalkTo(Chest->GetActorLocation() - Chest->GetActorLocation().GetSafeNormal2D() * 180.0f);
		return;
	}
	if (Phase == 3)
	{
		Check(Chest.IsValid() && !Chest->CanInteract() && PawnCharacter->GetGold() == GoldBefore - Chest->GetPrice(), TEXT("walk to chest and E purchase charges exact price"));
		Phase = 4;
	}
	if (Phase == 4 && Altar.IsValid() && !Mode->IsBossActive())
	{
		if (FVector::Dist2D(PawnCharacter->GetActorLocation(), Altar->GetActorLocation()) < 255 && FMath::Abs(PawnCharacter->GetActorLocation().Z - Altar->GetActorLocation().Z) < 150)
		{
			Move(FVector::ZeroVector);
			Pulse(EKeys::E);
		}
		else WalkTo(Altar->GetActorLocation() - Altar->GetActorLocation().GetSafeNormal2D() * 180.0f);
		return;
	}
	if (Phase == 4 && Mode->GetBoss())
	{
		ARogueliteEnemy* Boss = Mode->GetBoss();
		const FVector BossLocation = Boss->GetActorLocation();
		const FVector Away = (PawnCharacter->GetActorLocation() - BossLocation).GetSafeNormal2D();
		if (Boss->IsTelegraphing())
		{
			SawCleave |= Boss->IsCleaveTelegraph(); SawSlam |= !Boss->IsCleaveTelegraph();
			UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
			float BestDistance = TNumericLimits<float>::Max();
			FVector Best = PawnCharacter->GetActorLocation();
			for (int32 Index = 0; Index < 16; ++Index)
			{
				const float Angle = Index * 2 * PI / 16;
				const FVector Direction(FMath::Cos(Angle), FMath::Sin(Angle), 0);
				if (Boss->IsCleaveTelegraph() && FVector::DotProduct(Direction, Boss->GetAttackDirection()) > 0.2f) continue;
				FNavLocation Projected;
				if (!Nav || !Nav->ProjectPointToNavigation(BossLocation + Direction * 440, Projected, FVector(30, 30, 180))) continue;
				const float Distance = FVector::Dist2D(PawnCharacter->GetActorLocation(), Projected.Location);
				if (Distance < BestDistance) { BestDistance = Distance; Best = Projected.Location; }
			}
			WalkTo(Best, 45);
		}
		else WalkTo(BossLocation + Away * 200.0f, 55);
		return;
	}
	if (Phase == 5)
	{
		Move(FVector(1, 1, 0).GetSafeNormal()); // Real movement over the edge, no forced damage.
		if (Mode->IsCombatTrial() && !PawnCharacter->GetCharacterMovement()->IsFalling()) Pulse(EKeys::SpaceBar); // Jump the trial's low perimeter wall.
	}
}
