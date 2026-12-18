#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"

#include "AIController.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "TimerManager.h"

ARogueliteDungeon* ARogueliteEnemy::GetCombatDungeon() const
{
	const auto* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	return Mode && Mode->IsDungeonMode() ? Mode->GetDungeon() : nullptr;
}

int32 ARogueliteEnemy::EncounterSeed() const
{
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const auto* Dungeon = GetCombatDungeon();
	uint32 Seed = (Mode ? uint32(Mode->GetRunSeed()) : 0u) ^ (uint32(EnemyType) * 0x9E3779B9u);
	if (Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId()))
	{
		const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
		// Dead entries stay in the array until the end of the wave. Neither ordering
		// nor this identity depends on actor allocation, player inventory or kill order.
		const int32 Index = Room.Enemies.IndexOfByPredicate([this](const auto& Other) { return Other.Get() == this; });
		Seed ^= uint32(Dungeon->GetFloorNumber()) * 0x85EBCA6Bu ^ uint32(Room.Id) * 0xC2B2AE35u;
		Seed ^= uint32(Room.WaveNumber) * 0x165667B1u ^ uint32(Index + 1) * 0xD3A2646Du;
	}
	else
	{
		Seed ^= uint32(FMath::RoundToInt(GetActorLocation().X)) * 41u ^ uint32(FMath::RoundToInt(GetActorLocation().Y)) * 71u;
	}
	return int32(Seed);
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
	if (auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
		Player->NotifyThreatReleased(this, IsRay());
	bReleaseRecorded = true;
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->RecordEnemyRelease(this);
}

bool ARogueliteEnemy::ReadyForRelease() const
{
	const auto* Dungeon = GetCombatDungeon();
	return !Dungeon || !RogueV8::UseBehavior() || GetWorld()->GetTimeSeconds() - Dungeon->LastAttackRelease >= .18;
}

bool ARogueliteEnemy::DelayRelease(void (ARogueliteEnemy::*Callback)())
{
	if (ReadyForRelease()) return false;
	// Predicted spacing cannot cover a long frame. Keep the reservation alive and
	// recheck it when the timer actually fires, including against other delayed releases.
	const auto* Dungeon = GetCombatDungeon();
	const float Delay = FMath::Max(.001f, float(Dungeon->LastAttackRelease + .181 - GetWorld()->GetTimeSeconds()));
	GetWorldTimerManager().SetTimer(DeferredReleaseTimer, this, Callback, Delay, false);
	return true;
}

void ARogueliteEnemy::RecordGate(FName Gate, float DeltaSeconds)
{
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->RecordEnemyGate(this, Gate, DeltaSeconds);
}

void ARogueliteEnemy::CancelCommittedAttack()
{
	if (bAttackReserved && !bReleaseRecorded && !GetWorld()->bIsTearingDown)
		if (auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
			Hero->CancelThreat(this);
	if (auto* Dungeon = GetCombatDungeon()) Dungeon->CancelEnemyAttack(this);
	bAttackReserved = bReleaseRecorded = false;
	bCommittedBlow = bMeleeTelegraph = bGuardSlamTelegraph = false;
	GetWorldTimerManager().ClearTimer(MeleeTimer);
	GetWorldTimerManager().ClearTimer(GuardSlamTimer);
	GetWorldTimerManager().ClearTimer(DeferredReleaseTimer);
	GetWorldTimerManager().ClearTimer(PatternTimer);
	if (bRunnerLunging)
	{
		bRunnerLunging = false;
		GetCharacterMovement()->RemoveRootMotionSource(TEXT("EnemyLunge"));
		GetWorldTimerManager().ClearTimer(RunnerLungeTimer);
	}
	ClearTelegraph();
	ClearPattern();
	StopSupport();
	bFollowThrough = bExtraStrike = false;
}

void ARogueliteEnemy::ArmSpawnProtection(float Duration)
{
	// The world clock is double precision. Casting the current instant into
	// a float on explicit disarm can round up, leaving a phantom protected tick.
	SpawnProtectionUntil = RogueV8::UseBehavior() && Duration > 0.f && FMath::IsFinite(Duration)
		? float(GetWorld()->GetTimeSeconds() + Duration) : 0.f;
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
	const FVector Hero = TargetPosition(Player);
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
		const float Side = ((EncounterSeed() ^ FMath::FloorToInt(UnmovedSeconds)) & 1) ? 1.f : -1.f;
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
	const bool bFist = EnemyType == ERogueliteEnemyType::Grunt || IsShieldBearer();
	const bool bShot = IsRanged() && !bGuardSlamTelegraph && !IsVolleyRing();
	if ((!bFist && !bShot) || GetAttackProgress() >= .5f) return;
	const FVector Aim = TargetPosition(Player);
	const FVector Offset = Aim - SlamOrigin;
	const float Yaw = FMath::FixedTurn(AttackDirection.Rotation().Yaw, Offset.Rotation().Yaw, 90.f * Dt);
	AttackDirection = FRotator(0, Yaw, 0).Vector();
	SetActorRotation(AttackDirection.Rotation());
	if (bShot)
	{
		const int32 Count = ProjectileCount();
		const FVector Muzzle = SlamOrigin + AttackDirection * (Count > 1 ? 0.f : 75.f) + FVector(0, 0, 8);
		ShotDirection = FRotator((Aim - Muzzle).Rotation().Pitch, Yaw, 0).Vector();
		const float Spacing = Count == 3 ? 20.f : 15.f;
		if (ActiveTelegraph.IsValid()) ActiveTelegraph->SetActorRotation(FRotator(0, Yaw - (Count - 1) * .5f * Spacing, 0));
		for (int32 I = 0; I < AdditionalWarnings.Num(); ++I)
			if (AdditionalWarnings[I].IsValid())
				AdditionalWarnings[I]->SetActorRotation(FRotator(0, Yaw + (I + 1 - (Count - 1) * .5f) * Spacing, 0));
	}
	else if (ActiveTelegraph.IsValid())
		ActiveTelegraph->SetActorRotation(FRotator(0, FMath::FindDeltaAngleDegrees(InitialWarningYaw, Yaw), 0));
}

bool ARogueliteEnemy::NextCharge() const
{
	using E = ERogueliteEnemyType;
	return EnemyType == E::ForgeCharger || EnemyType == E::GateRoller || EnemyType == E::MoltenRam ||
		(EnemyType == E::IronRam && (GuardAttackSequence == 0 || bFollowThrough));
}

bool ARogueliteEnemy::GuideRoller(float Dt, ARoguelitePlayerCharacter& Player)
{
	const auto* Dungeon = GetCombatDungeon();
	if (!Dungeon || Dungeon->GetFloorNumber() != 2 || !Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())) return false;
	const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
	const FVector Target = TargetPosition(Player);
	const FVector Here = GetActorLocation();
	const FVector Offset = Target - Here;
	const double Bank = Room.HalfExtent.Y * .789;
	const double PlayerY = Target.Y - Room.Center.Y;
	const bool bOnBank = FMath::Abs(FMath::Abs(PlayerY) - Bank) < Room.HalfExtent.Y * .105;
	const float Now = GetWorld()->GetTimeSeconds();
	const auto Range = RogueEnemyV8::Attack(EnemyType).Range;
	// Take a run-up along the bank when possible. Leaving it must remain
	// possible if the last target crosses a bridge or takes cover.
	if (Offset.SizeSquared2D() > FMath::Square(Range + (bWithinStartRange ? 20.f : 0.f)) || Now < NextAttackTime)
	{
		TurnReadyAt = -1.f;
		BankDirection = FVector::ZeroVector;
		if (bOnBank && FMath::Abs(Offset.X) > Range && !bPathFailed)
		{
			if (auto* AI = Cast<AAIController>(GetController()))
			{
				if (Now >= NextPathTime)
				{
					const double X = Target.X - FMath::Sign(Offset.X) * Range * .74;
					const FVector Lane(X, Room.Center.Y + FMath::Sign(PlayerY) * Bank, Room.Center.Z);
					NextPathTime = Now + .3f;
					bPathFailed = AI->MoveToLocation(Lane, 22.f, false, true, true, true, nullptr, false)
						== EPathFollowingRequestResult::Failed;
				}
				if (!bPathFailed) { RecordGate(TEXT("Range"), Dt); return true; }
			}
		}
		return false;
	}
	if (Now < NextSightRetry || !HasLine(Here, Target, &Player)) { TurnReadyAt = -1.f; return false; }
	const FVector Desired = bOnBank && FMath::Abs(Offset.Y) < 104. && FMath::Abs(Offset.X) > 94.
		? FVector(FMath::Sign(Offset.X),0,0) : Offset.GetSafeNormal2D();
	if (TurnReadyAt < 0.f)
	{
		BankDirection = Desired;
		TurnReadyAt = Now + (FVector::DotProduct(GetActorForwardVector(), Desired) < .84 ? .36f : 0.f);
	}
	if (Now < TurnReadyAt)
	{
		if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->bOrientRotationToMovement = false;
		RecordGate(TEXT("Turn"), Dt);
		return true;
	}
	BankDirection = Desired;
	return false;
}

void ARogueliteEnemy::TickGroundCombat(float Dt, ARoguelitePlayerCharacter& Player)
{
	using E = ERogueliteEnemyType;
	const float Now = GetWorld()->GetTimeSeconds();
	if (IsGuard() && ChooseBossAction(Player, Dt)) return;
	if (EnemyType == E::GateRoller && GuideRoller(Dt, Player)) return;
	const bool bRam = NextCharge();
	const bool bCleave = IsGuard() && !bRam && (EnemyType == E::IronRam || GuardAttackSequence % 2 == 1);
	const auto& Row = RogueEnemyV8::Attack(EnemyType, bRam, bCleave);
	const FVector Target = TargetPosition(Player);
	const float Dist = FVector::Dist2D(GetActorLocation(), Target);
	const bool bMender = EnemyType == E::CoreMender || EnemyType == E::MasterMender;
	const bool bSupport = bMender || EnemyType == E::BellKeeper;
	const bool bLamp = EnemyType == E::MistMage || EnemyType == E::DeepLantern;
	if (Now >= NextAttackTime && Now >= NextSupport && bSupport && ChooseSupportTarget())
	{
		if (!BeginPattern(bMender ? EPattern::Repair : EPattern::Ward, Row.Windup, AllyTarget->GetActorLocation(), bMender ? 1.65f : .1f))
			RecordGate(TEXT("Budget"), Dt);
		return;
	}
	if (Now >= NextAttackTime && !bDevicePlaced && (bLamp || EnemyType == E::BannerBulwark))
	{
		const FVector Toward = (Target - GetActorLocation()).GetSafeNormal2D();
		FVector Floor;
		if (FindGround(GetActorLocation() + Toward * (bLamp ? FMath::Min(490.f, Dist * .6f) : -145.f), Floor)
			&& HasLine(GetActorLocation(), Floor + FVector(0, 0, 42), &Player))
		{
			if (!BeginPattern(bLamp ? EPattern::Fog : EPattern::Banner, Row.Windup, Floor))
				RecordGate(TEXT("Budget"), Dt);
			return;
		}
	}
	if (bMender && !AllyTarget.IsValid() && Now < NextSupport) StopSupport();
	bWithinStartRange = Dist <= Row.Range + (bWithinStartRange ? 20.f : 0.f);
	if (!bWithinStartRange)
	{
		RecordGate(TEXT("Range"), Dt);
		UpdatePursuit(Player, false, Dt);
		return;
	}
	const bool bPlayer = Target.Equals(Player.GetActorLocation(), .1f);
	const bool bSight = bPlayer ? CanHitPlayer(Row.Range + 20.f) : HasLine(GetActorLocation(), Target);
	if (Now < NextSightRetry || !bSight)
	{
		if (Now >= NextSightRetry) NextSightRetry = Now + (IsRanged() ? .28f : .10f);
		TurnReadyAt = -1.f;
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
	switch (EnemyType)
	{
	case E::RootWhip: BeginPattern(EPattern::Roots, Row.Windup, Target); break;
	case E::SeedLobber: BeginPattern(EPattern::Seed, Row.Windup, Target); break;
	case E::WaterAmbusher: BeginPattern(EPattern::Emerge, Row.Windup, Target); break;
	case E::Riveter: BeginPattern(EPattern::Spikes, Row.Windup, Target); break;
	case E::TwinRoller:
		if (CombatCycle % 2 == 0) BeginPattern(EPattern::Roll, Row.Windup, Target, 1.4f);
		else BeginVolley();
		break;
	default:
		if (IsRanged()) BeginVolley();
		else if (bRam) BeginRamCharge();
		else if (IsGuard()) BeginGuardSlam();
		else BeginMeleeAttack();
		break;
	}
	if (!IsTelegraphing())
	{
		RecordGate(TEXT("Budget"), Dt);
		UpdatePursuit(Player, true, Dt, true);
	}
	else
	{
		TurnReadyAt = -1.f;
		UnmovedSeconds = 0.f;
		NextPathTime = 0.f;
	}
}
