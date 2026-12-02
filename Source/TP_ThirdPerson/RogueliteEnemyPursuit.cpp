#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"

#include "AIController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Crc.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"

ARogueliteDungeon* ARogueliteEnemy::GetCombatDungeon() const
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	return Mode && Mode->IsDungeonMode() ? Mode->GetDungeon() : nullptr;
}

bool ARogueliteEnemy::CombatTargetActive() const
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	return !bDead && Mode && !Mode->IsRunOver() && Player && !Player->IsDead()
		&& (!Mode->IsDungeonMode() || Mode->IsEnemyActiveForPlayer(this));
}

bool ARogueliteEnemy::ReserveAttack(float ReleaseDelay, float ActiveDuration)
{
	if (auto* Dungeon = GetCombatDungeon())
		if (!Dungeon->TryStartEnemyAttack(this, ReleaseDelay, ActiveDuration)) return false;
	bAttackReserved = true;
	bReleaseRecorded = false;
	return true;
}

void ARogueliteEnemy::RecordRelease()
{
	if (bReleaseRecorded || !bAttackReserved) return;
	bReleaseRecorded = true;
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->RecordEnemyRelease(this);
}

void ARogueliteEnemy::RecordGate(FName Gate, float DeltaSeconds)
{
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->RecordEnemyGate(this, Gate, DeltaSeconds);
}

void ARogueliteEnemy::CancelCommittedAttack()
{
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->CancelEnemyAttack(this);
	bAttackReserved = bReleaseRecorded = false;
	bMeleeTelegraph = bGuardSlamTelegraph = false;
	GetWorldTimerManager().ClearTimer(MeleeTimer);
	GetWorldTimerManager().ClearTimer(GuardSlamTimer);
	if (bRunnerLunging)
	{
		bRunnerLunging = false;
		GetCharacterMovement()->RemoveRootMotionSource(TEXT("EnemyLunge"));
		GetWorldTimerManager().ClearTimer(RunnerLungeTimer);
	}
	ClearTelegraph();
}

void ARogueliteEnemy::ArmSpawnProtection(float Duration)
{
	if (RogueV8::UseBehavior()) SpawnProtectionUntil = GetWorld()->GetTimeSeconds() + Duration;
}

void ARogueliteEnemy::UpdatePursuit(ARoguelitePlayerCharacter& Player, bool bFlank, float DeltaSeconds, bool bWaitingForBudget)
{
	auto* AI = Cast<AAIController>(GetController());
	if (!AI) { if (!bWaitingForBudget) RecordGate(TEXT("Path"), DeltaSeconds); return; }
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Here = GetActorLocation();
	if (FVector::DistSquared2D(Here, ProgressLocation) > FMath::Square(28.f))
	{
		ProgressLocation = Here;
		UnmovedSeconds = 0;
	}
	else UnmovedSeconds += DeltaSeconds;
	if (!bWaitingForBudget && (UnmovedSeconds >= 2.f || bPathFailed)) RecordGate(TEXT("Path"), DeltaSeconds);
	const FVector Hero = Player.GetActorLocation();
	if (Now < NextPathTime) return;
	const bool bMoved = FVector::DistSquared2D(Hero, LastPathTarget) > FMath::Square(150.f);
	const bool bNeedsFlank = bFlank || UnmovedSeconds >= 1.f;
	if (!bNeedsFlank && !bPathFailed && !bMoved && AI->GetMoveStatus() == EPathFollowingStatus::Moving) return;
	NextPathTime = Now + .20f;
	LastPathTarget = Hero;
	FVector Goal = Hero;
	if (bNeedsFlank)
	{
		const FVector Toward = (Hero - Here).GetSafeNormal2D();
		const float Side = ((FCrc::StrCrc32(*GetName()) + FMath::FloorToInt(UnmovedSeconds)) & 1) ? 1.f : -1.f;
		const float Distance = FVector::Dist2D(Hero, Here);
		const float Stride = IsRanged() ? 240.f : 95.f;
		Goal = Here + Toward * FMath::Clamp(Distance - (IsRanged() ? 420.f : 125.f), -Stride, Stride);
		Goal += FVector(-Toward.Y, Toward.X, 0) * (Side * Stride);
	}
	else if (!IsRanged() && FVector::DistSquared2D(Hero, Here) > FMath::Square(290.f))
	{
		// Intercept lateral movement without steering a committed swing.
		Goal += Player.GetVelocity().GetClampedToMaxSize2D(600.f) * .26f;
	}
	auto Result = AI->MoveToLocation(Goal, 18.f, false, true, true, true, nullptr, false);
	if (Result == EPathFollowingRequestResult::Failed && !Goal.Equals(Hero, 18.f))
		Result = AI->MoveToActor(&Player, 18.f, false, true, true, nullptr, false);
	bPathFailed = Result == EPathFollowingRequestResult::Failed;
}

void ARogueliteEnemy::TrackWarning(const ARoguelitePlayerCharacter& Player, float Dt)
{
	const bool bFist = EnemyType == ERogueliteEnemyType::Grunt || EnemyType == ERogueliteEnemyType::Bulwark;
	if ((!bFist && !IsRanged()) || IsGuard() || GetAttackProgress() >= .5f) return;
	const FVector Offset = Player.GetActorLocation() - GetActorLocation();
	const float Yaw = FMath::FixedTurn(AttackDirection.Rotation().Yaw, Offset.Rotation().Yaw, 90.f * Dt);
	AttackDirection = FRotator(0, Yaw, 0).Vector();
	SetActorRotation(AttackDirection.Rotation());
	if (ActiveTelegraph.IsValid())
		ActiveTelegraph->SetActorRotation(FRotator(0, FMath::FindDeltaAngleDegrees(InitialWarningYaw, Yaw), 0));
	if (IsRanged())
	{
		const FVector Muzzle = GetActorLocation() + AttackDirection * 75.f + FVector(0, 0, 8);
		const float Pitch = (Player.GetActorLocation() - Muzzle).Rotation().Pitch;
		ShotDirection = FRotator(Pitch, Yaw, 0).Vector();
	}
}

void ARogueliteEnemy::TickGroundCombat(float Dt, ARoguelitePlayerCharacter& Player)
{
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bRam = EnemyType == ERogueliteEnemyType::ForgeCharger
		|| (EnemyType == ERogueliteEnemyType::IronRam && GuardAttackSequence % 2 == 0);
	const bool bCleave = IsGuard() && !bRam && (GuardAttackSequence + 1) % 2 == 0;
	const auto& Row = RogueEnemyV8::Attack(EnemyType, bRam, bCleave);
	const float Dist = FVector::Dist2D(GetActorLocation(), Player.GetActorLocation());
	bWithinStartRange = Dist <= Row.Range + (bWithinStartRange ? 20.f : 0.f);
	if (!bWithinStartRange)
	{
		RecordGate(TEXT("Range"), Dt);
		UpdatePursuit(Player, false, Dt);
		return;
	}
	if (Now < NextSightRetry || !CanHitPlayer(Row.Range + 20.f))
	{
		if (Now >= NextSightRetry) NextSightRetry = Now + (IsRanged() ? .40f : .10f);
		RecordGate(TEXT("LOS"), Dt);
		UpdatePursuit(Player, true, Dt);
		return;
	}
	if (Now < NextAttackTime)
	{
		RecordGate(TEXT("Cooldown"), Dt);
		if (!IsRanged() && Dist > 100.f) UpdatePursuit(Player, false, Dt);
		return;
	}
	if (IsRanged()) BeginVolley();
	else if (bRam) BeginRamCharge();
	else if (IsGuard()) BeginGuardSlam();
	else BeginMeleeAttack();
	if (!IsTelegraphing())
	{
		RecordGate(TEXT("Budget"), Dt);
		UpdatePursuit(Player, true, Dt, true);
	}
	else
	{
		UnmovedSeconds = 0.f;
		NextPathTime = 0.f;
	}
}
