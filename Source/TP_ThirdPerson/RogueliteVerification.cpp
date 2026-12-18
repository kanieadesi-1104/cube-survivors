#include "RogueliteVerification.h"
#include "RogueliteMVP.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"

ARogueliteVerification::ARogueliteVerification()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ARogueliteVerification::Check(bool Result, const FString& Label)
{
	if (!Result) ++Failures;
	UE_LOG(LogTemp, Display, TEXT("MVP_VERIFY %s %s"), Result ? TEXT("PASS") : TEXT("FAIL"), *Label);
}

void ARogueliteVerification::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Now = FPlatformTime::Seconds();
	int32 CurrentAlive = 0;
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) if (It->IsAlive()) ++CurrentAlive;
	PeakAlive = FMath::Max(PeakAlive, CurrentAlive);
	if (Now < Deadline) return;
	ARoguelitePlayerController* PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	ARoguelitePlayerCharacter* PawnCharacter = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
	ARogueliteGameMode* GM = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!PC || !PawnCharacter || !PC->PlayerInput || !GM) return;
	if (FParse::Param(FCommandLine::Get(), TEXT("loadverify")))
	{
		if (Stage == 100) return;
		GetWorldTimerManager().ClearAllTimersForObject(GM);
		PawnCharacter->SetRunActive(false);
		PawnCharacter->RestoreHealth(PawnCharacter->GetMaxHealth());
		if (LoadStarted == 0)
		{
			LoadStarted = Now;
			for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
			for (int32 Index = 0; Index < 50; ++Index)
			{
				const float Angle = 2 * PI * (Index % 25) / 25;
				const float Radius = Index < 25 ? 420.0f : 650.0f;
				FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				ARogueliteEnemy* Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 100), FRotator::ZeroRotator, Params);
				// Low damage isolates load measurement from defeat; AI/pathing/attack ticks stay active.
				Enemy->Configure(ERogueliteEnemyType::Grunt, 0.02f);
				Enemy->GetCharacterMovement()->MaxWalkSpeed = 360;
			}
		}
		if (Now - LoadStarted > 5) LoadFrameTimes.Add(DeltaSeconds);
		if (Now - LoadStarted > 35)
		{
			float Total = 0; for (float Frame : LoadFrameTimes) Total += Frame;
			LoadFrameTimes.Sort([](float A, float B) { return A > B; });
			const int32 Count = FMath::Max(1, LoadFrameTimes.Num() / 100);
			float SlowTotal = 0; for (int32 Index = 0; Index < Count; ++Index) SlowTotal += LoadFrameTimes[Index];
			Check(CurrentAlive == 50 && !PawnCharacter->IsDead(), TEXT("isolated load fixture keeps 50 active AI enemies"));
			UE_LOG(LogTemp, Display, TEXT("MVP_LOAD enemies=%d frames=%d mean_fps=%.2f one_percent_low=%.2f"), CurrentAlive, LoadFrameTimes.Num(), LoadFrameTimes.Num() / Total, Count / SlowTotal);
			UE_LOG(LogTemp, Display, TEXT("MVP_VERIFY COMPLETE failures=%d seed=%d"), Failures, GM->GetRunSeed());
			Stage = 100; FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
		}
		return;
	}
	auto Key = [PC](FKey Code, bool Down)
	{
		PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code,
			Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
	};
	switch (Stage++)
	{
	case 0:
		if (GM->GetRunSeed() % 2 == 0) GM->StartRun(ERogueliteRole::Gunner);
		UE_LOG(LogTemp, Display, TEXT("MVP_VERIFY role=%s"), *PawnCharacter->GetRoleLabel());
		// Measure input in free space; pursuing pawns must not physically pin this probe.
		PawnCharacter->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		PawnCharacter->SetRunActive(false);
		Deadline = Now + (FParse::Param(FCommandLine::Get(), TEXT("navverify")) ? 3.0 : 4.0);
		break;
	case 1:
		Check(GM->ValidateNavigation(), TEXT("all room centers connected by complete navigation paths"));
		if (FParse::Param(FCommandLine::Get(), TEXT("navverify")))
		{
			UE_LOG(LogTemp, Display, TEXT("MVP_VERIFY COMPLETE failures=%d seed=%d"), Failures, GM->GetRunSeed());
			FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
			Stage = 100;
			return;
		}
		Check(PawnCharacter->GetHealth() < PawnCharacter->GetMaxHealth(), TEXT("enemy pursuit reaches melee range and deals real HP damage"));
		Before = PawnCharacter->GetActorLocation();
		Key(EKeys::W, true);
		Deadline = Now + 0.4;
		break;
	case 2:
		Key(EKeys::W, false);
		Check(PawnCharacter->GetActorLocation().X > Before.X + 60.0f, FString::Printf(TEXT("W movement delta=%s"), *(PawnCharacter->GetActorLocation() - Before).ToString()));
		Before = PawnCharacter->GetActorLocation();
		Key(EKeys::A, true);
		Deadline = Now + 0.4;
		break;
	case 3:
		Key(EKeys::A, false);
		Check(PawnCharacter->GetActorLocation().Y < Before.Y - 60.0f, TEXT("A moves left"));
		Before = PawnCharacter->GetActorLocation();
		Key(EKeys::SpaceBar, true);
		Deadline = Now + 0.25;
		break;
	case 4:
		Key(EKeys::SpaceBar, false);
		Check(PawnCharacter->GetActorLocation().Z > Before.Z + 50.0f, TEXT("Space jumps"));
		Before = PawnCharacter->GetActorLocation();
		Key(EKeys::LeftShift, true);
		Deadline = Now + 0.2;
		break;
	case 5:
		Key(EKeys::LeftShift, false);
		Check(PawnCharacter->GetDashCooldownRemaining() > 1.0f && FVector::Dist2D(Before, PawnCharacter->GetActorLocation()) > 100.0f, TEXT("Shift air dash moves and starts cooldown"));
		PawnCharacter->SetActorLocation(FVector(0.0f, 0.0f, 200.0f));
		PawnCharacter->GetCharacterMovement()->StopMovementImmediately();
		PawnCharacter->GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		PawnCharacter->SetRunActive(true);
		PawnCharacter->AddExperience(8);
		Check(PC->IsPaused() && PawnCharacter->HasPendingUpgrade(), TEXT("XP opens paused upgrade choice"));
		Key(EKeys::Three, true);
		Deadline = Now + 0.2;
		break;
	case 6:
		Key(EKeys::Three, false);
		Check(!PC->IsPaused() && PawnCharacter->GetLevel() == 2 && !PawnCharacter->HasPendingUpgrade(), TEXT("3 selects upgrade while paused and resumes"));
		Key(EKeys::Escape, true);
		Deadline = Now + 0.2;
		break;
	case 7:
		Key(EKeys::Escape, false);
		Check(PC->IsPaused(), TEXT("Esc pauses"));
		ClockBefore = GM->GetRunTime();
		Deadline = Now + 0.3;
		break;
	case 8:
		Check(FMath::IsNearlyEqual(ClockBefore, GM->GetRunTime()), TEXT("paused run clock is frozen"));
		Key(EKeys::Escape, true);
		Deadline = Now + 0.2;
		break;
	case 9:
		Key(EKeys::Escape, false);
		Check(!PC->IsPaused(), TEXT("Esc resumes from pause"));
		Deadline = Now + 4.0;
		break;
	case 10:
	{
		int32 Alive = 0;
		for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) if (It->IsAlive()) ++Alive;
		Check(PeakAlive <= 2 && GM->GetKillCount() > 0, TEXT("AI reaches player, automatic attacks kill, wave cap <=2 throughout probe"));
		UE_LOG(LogTemp, Display, TEXT("MVP_VERIFY COMPLETE failures=%d seed=%d"), Failures, GM->GetRunSeed());
		FPlatformMisc::RequestExitWithStatus(false, Failures == 0 ? 0 : 1);
		break;
	}
	default: break;
	}
}
