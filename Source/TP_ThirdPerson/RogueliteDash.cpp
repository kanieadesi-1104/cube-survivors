#include "RogueliteDashMovement.h"
#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RoguelitePresentation.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/RootMotionSource.h"

float URogueliteDashMovement::GetMaxSpeed() const
{
	const auto* Player = Cast<ARoguelitePlayerCharacter>(CharacterOwner);
	const float Base = Super::GetMaxSpeed();
	return Player && IsMovingOnGround() ? Base * (1.f + Player->GetGroundSpeedBonus()) : Base;
}

void URogueliteDashMovement::PerformMovement(float DeltaSeconds)
{
	ARoguelitePlayerCharacter* Player = Cast<ARoguelitePlayerCharacter>(CharacterOwner);
	if (Player && DeltaSeconds > UE_SMALL_NUMBER)
	{
		if (Player->Combat.bSkillMoving)
		{
			// The swept skill offset owns XY for its 0.2 s window. Keep
			// gravity, floor checks and the next frame of held input intact.
			Velocity.X = Velocity.Y = 0;
			Acceleration.X = Acceleration.Y = 0;
		}
		Player->PrepareDashMovement(DeltaSeconds);
	}
	// A speed opportunity can open at rest. Credit the first actual
	// ground step under acceleration, excluding wall pushes, jumps,
	// in-place aiming, knockback, dashes and skill displacement.
	const bool bSpeedStep = Player && Player->Route == ERogueRoute::Skirmish && !Player->bSpeedCounted &&
		Player->CombatTime() < Player->SpeedUntil && IsMovingOnGround() && !Player->IsDashing() &&
		!Player->Combat.bSkillMoving && Acceleration.SizeSquared2D() > UE_KINDA_SMALL_NUMBER && Player->ActiveRoute();
	const FVector Before = bSpeedStep ? Player->GetActorLocation() : FVector::ZeroVector;
	Super::PerformMovement(DeltaSeconds);
	if (IsValid(Player) && DeltaSeconds > UE_SMALL_NUMBER)
	{
		if (bSpeedStep && IsMovingOnGround() && Player->SpeedUntil > Player->CombatTime() &&
			FVector::DotProduct(Acceleration.GetSafeNormal2D(), Player->GetActorLocation() - Before) > .01)
		{
			Player->bSpeedCounted = true;
			Player->RecordRouteUse();
		}
		Player->FinishDashMovement(DeltaSeconds);
	}
}

bool ARoguelitePlayerCharacter::IsDashing() const
{
	return DashRootMotionId != static_cast<uint16>(ERootMotionSourceID::Invalid);
}

void ARoguelitePlayerCharacter::Dash()
{
	if (!CanAcceptGameplayInput() || !GetWorld() || IsDashing() || Combat.bBurstPrimed || Combat.SkillLockUntil > CombatTime()) return;
	if (bSwordSwinging && (GetSwordCyclePhase() < ActiveEnd || (IsForm(0, 1) && !Combat.Strike.bReturn))) return;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bOnGround = Movement->IsMovingOnGround();
	const float Cost = GetRouteDashCost();
	if (!bRunActive || Stamina + KINDA_SMALL_NUMBER < Cost ||
		(!bOnGround && !Movement->IsFalling())) return;

	DashDirection = GetLastMovementInputVector().GetSafeNormal2D();
	if (DashDirection.IsNearlyZero()) DashDirection = GetActorForwardVector().GetSafeNormal2D();

	TSharedPtr<FRootMotionSource_ConstantForce> Source = MakeShared<FRootMotionSource_ConstantForce>();
	Source->InstanceName = TEXT("RogueliteFixedDistanceDash");
	Source->Priority = 500;
	Source->AccumulateMode = ERootMotionAccumulateMode::Override;
	Source->Force = DashDirection * (DashDistanceCm / DashDurationSeconds);
	// Our movement hooks end this source after exactly the dash's simulation budget.
	// Native falling uses midpoint integration, so its first and last frame velocities
	// must also be initialized in PrepareDashMovement, not just the root motion force.
	Source->Duration = -1.0f;
	Source->Settings.SetFlag(ERootMotionSourceSettingsFlags::IgnoreZAccumulate);
	Source->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity;
	DashRootMotionId = Movement->ApplyRootMotionSource(Source);
	if (!IsDashing()) return;

	CancelReload();
	// Consume only a discount that was already included in the price.
	// Recovery can complete a sweep and prepare a new one for the next dash.
	Combat.bClaspReady = false;
	if (bSwordSwinging) FinishSwing();
	// One attack can outlive a dash. Its warning is retired on release
	// or cancellation and another dash must not earn a second dodge.
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
		if (It->IsAlive() && It->IsPlayerThreatened(GetActorLocation())) Combat.Threats.Add(*It);
	DashElapsed = 0.0f;
	DashStartLocation = GetActorLocation();
	DashStartTime = Now;
	bDiscountDash = Route == ERogueRoute::Stab && ReadyUntil > Now && ActiveRoute() && Cost < DashCost;
	if (bDiscountDash) ReadyUntil = -1;
	StaminaSpent += Cost;
	const float BeforeSpend = Stamina;
	Stamina = FMath::Max(0.0f, Stamina - Cost);
	if (bDiscountDash)
	{
		SetCombatFeedback(FString::Printf(TEXT("连刺闪避 · 消耗 %.0f 体力"), Cost), .65f);
		RecordRouteUse();
	}
	UE_LOG(LogTemp, Display, TEXT("ROUTE_DASH cost=%.0f air=%d before=%.1f after=%.1f family=%d"),
		Cost, !bOnGround, BeforeSpend, Stamina, WeaponIndex);
	InvulnerableUntil = Now + 0.18f;
	ARoguelitePresentation::Sound(GetWorld(), TEXT("Dash"), GetActorLocation(), .45f);
	ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() - FVector(0, 0, 85), 65, FLinearColor(.2f, .8f, 1));
}

void ARoguelitePlayerCharacter::PrepareDashMovement(float DeltaSeconds)
{
	if (!IsDashing()) return;
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	if (bDead || !bRunActive || Movement->MovementMode == MOVE_None)
	{
		CancelDash();
		return;
	}
	const TSharedPtr<FRootMotionSource> Source = Movement->GetRootMotionSourceByID(DashRootMotionId);
	if (!Source.IsValid() || Source->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval))
	{
		CancelDash();
		return;
	}
	const float StepTime = FMath::Min(DeltaSeconds, FMath::Max(0.0f, DashDurationSeconds - DashElapsed));
	const FVector StepVelocity = DashDirection * (DashDistanceCm / DashDurationSeconds) * (StepTime / DeltaSeconds);
	StaticCastSharedPtr<FRootMotionSource_ConstantForce>(Source)->Force = StepVelocity;
	// Prime both endpoints of PhysFalling's midpoint integration. Z stays entirely
	// under CharacterMovement's gravity, jump and landing rules.
	Movement->Velocity.X = StepVelocity.X;
	Movement->Velocity.Y = StepVelocity.Y;
}

void ARoguelitePlayerCharacter::FinishDashMovement(float DeltaSeconds)
{
	if (!IsDashing()) return;
	DashElapsed = FMath::Min(DashDurationSeconds, DashElapsed + DeltaSeconds);
	if (DashElapsed + UE_SMALL_NUMBER < DashDurationSeconds) return;

	LastDashEndLocation = GetActorLocation();
	++CompletedDashCount;
	Combat.ShadowUntil = CombatTime() + 1.5f;
	if (GetCircuitRank(5) && CombatTime() >= Combat.TidalAt && Combat.TidalCheckAt < 0) Combat.TidalCheckAt = CombatTime() + 1.f;
	RogueJourney::Complete(this, ERogueLesson::Dash);
	if (bDiscountDash)
		if (const auto* Row = ActiveRoute(); Row && Row->Reach > 0) FollowUntil = GetWorld()->GetTimeSeconds() + Row->FollowTime;
	CancelDash();

	// Do not leave the high dash velocity coasting through the rest of a jump.
	// Held movement returns to normal walking speed; releasing movement stops XY.
	UCharacterMovementComponent* Movement = GetCharacterMovement();
	const FVector Input = GetLastMovementInputVector().GetClampedToMaxSize2D(1.0f);
	const FVector ResumeVelocity = Input * Movement->GetMaxSpeed();
	Movement->Velocity.X = ResumeVelocity.X;
	Movement->Velocity.Y = ResumeVelocity.Y;
	Movement->UpdateComponentVelocity();
}

void ARoguelitePlayerCharacter::CancelDash(bool bResetCooldown)
{
	bDiscountDash = false;
	if (IsDashing())
	{
		UCharacterMovementComponent* Movement = GetCharacterMovement();
		Movement->RemoveRootMotionSourceByID(DashRootMotionId);
		Movement->Velocity.X = 0.0f;
		Movement->Velocity.Y = 0.0f;
		Movement->UpdateComponentVelocity();
		DashRootMotionId = static_cast<uint16>(ERootMotionSourceID::Invalid);
	}
	if (bResetCooldown)
	{
		DashElapsed = 0.0f;
		InvulnerableUntil = 0.0f;
		DashStartTime = -100.0f;
		CompletedDashCount = 0;
		DashStartLocation = LastDashEndLocation = GetActorLocation();
	}
}
