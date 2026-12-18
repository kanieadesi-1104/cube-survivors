#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace RogueDanger
{
	constexpr float RootRadius = 69.f;
	static bool InRoot(const FVector& Position, const FVector& Mark)
	{
		return FMath::Abs(Position.Z-Mark.Z)<=127.f && FVector::DistSquared2D(Position,Mark)<=FMath::Square(RootRadius);
	}

	static bool InStrip(const FVector& P, const FVector& A, const FVector& B, float Radius)
	{
		const FVector Foot(P.X,P.Y,A.Z);
		return FMath::PointDistToSegmentSquared(Foot, A, B) <= FMath::Square(Radius);
	}
}

bool ARogueliteEnemy::BeginPattern(EPattern NewPattern, float Warning, const FVector& Point, float ActiveTime)
{
	if (IsTelegraphing() || bDead || IsStaggered() || Pattern != EPattern::None) return false;
	const float Duration = WarningTime(Warning);
	FVector Ground = GetActorLocation() - FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	FindGround(GetActorLocation(), Ground);
	FVector Goal = Point;
	if (NewPattern == EPattern::Seed || NewPattern == EPattern::Spikes || NewPattern == EPattern::Emerge || NewPattern == EPattern::Step)
	{
		if (!FindGround(Point, Goal)) Goal = FVector(Point.X, Point.Y, Ground.Z);
	}
	if (!ReserveAttack(Duration, ActiveTime)) return false;
	if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->bOrientRotationToMovement = false;
	ClearTelegraph();
	AttackStarted = GetWorld()->GetTimeSeconds();
	SlamOrigin = GetActorLocation();
	AttackDirection = (Point - SlamOrigin).GetSafeNormal2D();
	if (AttackDirection.IsNearlyZero()) AttackDirection = GetActorForwardVector();
	SetActorRotation(AttackDirection.Rotation());
	Pattern = NewPattern;
	PatternStart = Ground;
	PatternEnd = Goal;
	PatternDuration = ActiveTime;
	PatternUntil = AttackStarted + Duration;
	WindupDuration = Duration;
	GroundTelegraphLocation = Goal;
	bAttackHitPlayer = bEscortHit = bRingVolley = bGuardCleave = false;
	WindupRadius = WindupAngle = CommittedChargeTravel = 0.f;
	bMeleeTelegraph = true;
	bSubmerged = false;
	NextAttackTime = AttackStarted + RogueEnemyV8::Attack(EnemyType).StartPeriod;
	BuildPatternWarning();
	if (Pattern == EPattern::None) return false;
	RecordOffensiveWarning();
	GetWorldTimerManager().SetTimer(PatternTimer, this, &ARogueliteEnemy::ReleasePattern, Duration, false);
	return true;
}

bool ARogueliteEnemy::HasActiveHazard() const
{
	if (bDead || bTrainingDummy || !bAttackReserved || !bReleaseRecorded || !GetWorld()) return false;
	// A step and a repair also occupy attack slots but cannot inflict damage.
	if (bRunnerLunging && Pattern == EPattern::None) return true;
	return GetWorld()->GetTimeSeconds() < PatternUntil &&
		(Pattern == EPattern::Roll || Pattern == EPattern::Leg || Pattern == EPattern::Arc || Pattern == EPattern::Vent);
}

FVector ARogueliteEnemy::GetWarningLocation() const
{
	if (HasVisibleWarning() || HasActiveHazard())
	{
		switch (Pattern)
		{
		case EPattern::Arc: case EPattern::Vent:
			if (const auto* Hero = UGameplayStatics::GetPlayerCharacter(this, 0))
				return FMath::ClosestPointOnSegment(Hero->GetActorLocation(), PatternStart, PatternEnd) + FVector(0,0,65);
			return (PatternStart + PatternEnd) * .5;
		case EPattern::Roll: case EPattern::Leg:
			if (!IsTelegraphing() && ActionVisual && ActionVisual->IsVisible()) return ActionVisual->GetComponentLocation();
			return PatternStart + FVector(0,0,82);
		case EPattern::Seed: case EPattern::Emerge: case EPattern::Spikes: case EPattern::Step:
			return PatternEnd + FVector(0,0,60);
		default: break;
		}
	}
	return GetActorLocation();
}

void ARogueliteEnemy::BuildPatternWarning()
{
	PatternRadius = 0;
	const bool bCore = EnemyType == ERogueliteEnemyType::ZeroCore;
	switch (Pattern)
	{
	case EPattern::Roots:
	{
		RootMarks.Reset();
		const float Distance = FMath::Clamp(float(FVector::Dist2D(PatternStart, PatternEnd)), 80.f, 925.f);
		// Align a spike to the original target but leave full traversable gaps on each side.
		for (float D = Distance; D > 60.f; D -= 228.f)
		{
			const FVector Probe = SlamOrigin + AttackDirection * D;
			FVector Mark;
			if (!FindGround(Probe, Mark)) Mark = FVector(Probe.X, Probe.Y, PatternStart.Z);
			RootMarks.Add(Mark);
			AddWarning(ARoguelitePresentation::Telegraph(GetWorld(), Mark, AttackDirection, RogueDanger::RootRadius, 180, WindupDuration));
		}
		RogueExpedition::Sound(this, TEXT("Hammer"), SlamOrigin);
		return;
	}
	case EPattern::Seed: PatternRadius = 151.f; break;
	case EPattern::Spikes:
		PatternRadius = 176.f;
		if (!PlaceDevice(EDevice::Spikes, PatternEnd)) { CancelCommittedAttack(); return; }
		break;
	case EPattern::Emerge:
		PatternRadius = 152.f;
		NextPulse = AttackStarted + .19f;
		break;
	case EPattern::Ward: case EPattern::Repair:
		PatternRadius = 72.f;
		if (AllyTarget.IsValid()) FindGround(AllyTarget->GetActorLocation(), PatternEnd);
		break;
	case EPattern::Fog: case EPattern::Banner: PatternRadius = 88.f; break;
	case EPattern::Step: PatternRadius = bCore ? 255.f : 74.f; break;
	case EPattern::Arc:
	{
		if (bPreviewSpecies)
		{
			PatternStart += FVector(-AttackDirection.Y,AttackDirection.X,0) * (SideSign * 182.f);
			PatternEnd = PatternStart + AttackDirection * 720.f;
			PatternRadius = 93.f;
			break;
		}
		const auto* Dungeon = GetCombatDungeon();
		const FVector2D Extent = Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())
			? Dungeon->GetRooms()[Dungeon->GetActiveRoomId()].HalfExtent : FVector2D(2080,2080);
		// Match the dry pavers and stop short of the end passages.
		const double Reach = Extent.X * .72;
		PatternStart = PatternEnd + FVector(-Reach, Extent.Y * .789 * SideSign, 5);
		PatternEnd = PatternStart + FVector(2 * Reach,0,0);
		PatternRadius = 182.f;
		break;
	}
	case EPattern::Vent:
		if (bPreviewSpecies)
		{
			const FVector Across = FVector(-AttackDirection.Y,AttackDirection.X,0) * SideSign;
			PatternStart += AttackDirection * 285.f + Across * 330.f;
			PatternEnd = PatternStart - Across * 390.f;
			PatternRadius = 109.f;
			break;
		}
		// The source is one furnace mouth. The jet extends just past the
		// centre line so the far passage remains open throughout the attack.
		PatternStart = PatternEnd + FVector(0, 613 * SideSign, 5);
		PatternEnd = PatternStart - FVector(0, 718 * SideSign, 0);
		PatternRadius = 195.f;
		break;
	case EPattern::Beam: case EPattern::Leg:
		PatternRadius = Pattern == EPattern::Leg ? 158.f : 82.f;
		PatternEnd = PatternStart + AttackDirection * (bPreviewSpecies ? 520.f : 2750.f);
		break;
	case EPattern::Roll:
		if (bPreviewSpecies)
		{
			PatternStart += FVector(-AttackDirection.Y,AttackDirection.X,0) * (SideSign * 150.f);
			PatternEnd = PatternStart + AttackDirection * 510.f;
		}
		else
		{
			const auto* Dungeon = GetCombatDungeon();
			const FVector2D Extent = Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())
				? Dungeon->GetRooms()[Dungeon->GetActiveRoomId()].HalfExtent : FVector2D(1960,1830);
			// Keep the axle clear of the quay lip. The strip covers one
			// marked dry bank, leaving the opposite route and bridge open.
			const double Reach = Extent.X * .76;
			PatternStart = RoomGround() + FVector(-Reach * SideSign, Extent.Y * .836 * SideSign, 5);
			PatternEnd = PatternStart + FVector(2 * Reach * SideSign,0,0);
		}
		PatternRadius = 158.f;
		break;
	default: return;
	}
	const FName Cue = Pattern == EPattern::Vent ? TEXT("Vent") :
		Pattern == EPattern::Leg || Pattern == EPattern::Roll ? TEXT("Charge") :
		Pattern == EPattern::Seed || Pattern == EPattern::Beam ? TEXT("Bow") :
		Pattern == EPattern::Emerge ? TEXT("Ripple") : Pattern == EPattern::Ward ? TEXT("Bell") :
		Pattern == EPattern::Spikes ? TEXT("Hammer") : TEXT("Pulse");
	RogueExpedition::Sound(this, Cue, Pattern == EPattern::Arc || Pattern == EPattern::Vent || Pattern == EPattern::Roll ?
		PatternStart : SlamOrigin);
	GroundTelegraphLocation = PatternEnd;
	if (Pattern == EPattern::Beam || Pattern == EPattern::Leg || Pattern == EPattern::Arc || Pattern == EPattern::Vent || Pattern == EPattern::Roll)
	{
		AttackDirection = (PatternEnd - PatternStart).GetSafeNormal2D();
		PatternTravel = FVector::Dist2D(PatternStart, PatternEnd);
		SetPrimaryWarning(ARoguelitePresentation::ChargeLane(GetWorld(), PatternStart, AttackDirection,
			PatternTravel, PatternRadius, PatternTravel + PatternRadius, WindupDuration));
		if (Pattern == EPattern::Roll || Pattern == EPattern::Leg)
			AddWarning(ARoguelitePresentation::AirStrikeMark(GetWorld(), PatternStart + AttackDirection * 285,
				AttackDirection, 65.f, WindupDuration, false));
	}
	else
	{
		using EMarker = RogueEnemySignals::EMarker;
		const EMarker Marker = Pattern == EPattern::Repair ? EMarker::Repair :
			(Pattern == EPattern::Ward || Pattern == EPattern::Banner || Pattern == EPattern::Fog) ? EMarker::Ward :
			(Pattern == EPattern::Step && !bCore) ? EMarker::Advance : EMarker::Strike;
		SetPrimaryWarning(ARoguelitePresentation::Telegraph(GetWorld(), PatternEnd, AttackDirection,
			PatternRadius, 180, WindupDuration, Marker));
		if (Pattern == EPattern::Spikes)
			for (int32 I = 0; I < 6; ++I)
			{
				const FVector Dir = FRotator(0, I*60, 0).Vector();
				AddWarning(ARoguelitePresentation::ChargeLane(GetWorld(), PatternEnd + Dir*66, Dir, 85, 9, 95, WindupDuration));
			}
	}
}

bool ARogueliteEnemy::PatternContains(const FVector& Position) const
{
	switch (Pattern)
	{
	case EPattern::Roots:
		for (const FVector& Mark : RootMarks)
			if (RogueDanger::InRoot(Position,Mark)) return true;
		return false;
	case EPattern::Step:
		if (EnemyType != ERogueliteEnemyType::ZeroCore) return false;
		[[fallthrough]];
	case EPattern::Seed: case EPattern::Spikes: case EPattern::Emerge:
		return FMath::Abs(Position.Z - PatternEnd.Z) < (Pattern == EPattern::Emerge ? 157.f : 132.f) &&
			FVector::DistSquared2D(Position, PatternEnd) <= FMath::Square(PatternRadius);
	case EPattern::Arc: case EPattern::Vent: case EPattern::Beam:
		return FMath::Abs(Position.Z - PatternStart.Z) < (Pattern == EPattern::Beam ? 210.f : 145.f) &&
			RogueDanger::InStrip(Position, PatternStart, PatternEnd, PatternRadius);
	case EPattern::Leg: case EPattern::Roll:
		return FMath::Abs(Position.Z - PatternStart.Z) < (Pattern == EPattern::Roll ? 140.f : 166.f) &&
			RogueDanger::InStrip(Position, PatternStart, PatternEnd, PatternRadius);
	default: return false;
	}
}

bool ARogueliteEnemy::IsPlayerThreatened(const FVector& Position) const
{
	if (!bAttackReserved || bReleaseRecorded || !IsOffensiveAction()) return false;
	return InWarningArea(Position);
}

bool ARogueliteEnemy::IsVisibleHazardAt(const FVector& Position) const
{
	if (HasVisibleWarning()) return IsPlayerThreatened(Position);
	if (!HasActiveHazard() || !InWarningArea(Position)) return false;
	// A moving hazard has a safe wake. The full lane still describes its
	// windup, but crossing the part behind the head is safe after release.
	if ((Pattern == EPattern::Roll || Pattern == EPattern::Leg) && ActionVisual)
	{
		const FVector Front = ActionVisual->GetComponentLocation();
		return RogueDanger::InStrip(Position, FVector(Front.X,Front.Y,PatternStart.Z), PatternEnd, PatternRadius);
	}
	if (bRunnerLunging && CommittedChargeTravel > 0.f)
		return RogueDanger::InStrip(Position, GetActorLocation(), SlamOrigin+AttackDirection*CommittedChargeTravel,
			EnemyType == ERogueliteEnemyType::Runner ? LightContactRadius : WindupRadius);
	return true;
}

bool ARogueliteEnemy::GetThreatIndicator(const FVector& Position, FVector& OutPoint, bool& bAtFeet) const
{
	OutPoint = FVector::ZeroVector;
	bAtFeet = false;
	// A released lane can still be visible after its single contact. Do not
	// direct the player away from an already spent hit or the wake of a sweep.
	if ((bReleaseRecorded && bAttackHitPlayer) || !IsVisibleHazardAt(Position)) return false;
	switch (Pattern)
	{
	case EPattern::Roots: case EPattern::Seed: case EPattern::Spikes:
	case EPattern::Emerge: case EPattern::Step: case EPattern::Arc: case EPattern::Vent:
		OutPoint = PatternImpactOrigin(Position) + FVector(0,0,42);
		break;
	case EPattern::Beam: OutPoint = PatternStart + FVector(0,0,70); break;
	case EPattern::Roll: case EPattern::Leg:
		OutPoint = GetWarningLocation();
		break;
	default:
		OutPoint = IsAirborneFoe() && EnemyType != ERogueliteEnemyType::HoverArcher ? AirEndpoint : GetActorLocation();
		break;
	}
	// A tiny offset below a player standing on a mark has no useful compass
	// bearing. Keep this indication stable even when crossing its centre.
	bAtFeet = FVector::DistSquared2D(Position,OutPoint) <= FMath::Square(64.f);
	return true;
}

FVector ARogueliteEnemy::PatternImpactOrigin(const FVector& Position) const
{
	switch (Pattern)
	{
	case EPattern::Roots:
		// The original aim point can be at chest height and over a gap.
		// Only a real ground spike at the player's elevation is a source.
		for (const FVector& Mark : RootMarks)
			if (RogueDanger::InRoot(Position,Mark)) return Mark;
		break;
	case EPattern::Arc: case EPattern::Vent: case EPattern::Roll: case EPattern::Leg:
		return FMath::ClosestPointOnSegment(Position,PatternStart,PatternEnd);
	case EPattern::Beam: return PatternStart;
	default: break;
	}
	return PatternEnd;
}

bool ARogueliteEnemy::InProjectilePath(const FVector& Position, const ACharacter& Hero) const
{
	// Project the actual capsule, including its rounded ends, onto each
	// bolt's finite path. Fan gaps and steep shots must survive this test.
	const auto* Body = Hero.GetCapsuleComponent();
	if (!Body) return false;
	constexpr float Radius = ARogueliteHostileProjectile::Radius;
	const double ReachSquared = FMath::Square(double(Body->GetScaledCapsuleRadius())+Radius);
	const FVector Spine(0,0,Body->GetScaledCapsuleHalfHeight()-Body->GetScaledCapsuleRadius());
	const FVector Muzzle = ProjectileMuzzle();
	const float Travel = ProjectileTravel();
	const int32 Count = ProjectileCount();
	bool bCheckedMuzzle = false;
	for (int32 I=0; I<Count; ++I)
	{
		const FVector End = Muzzle + ShotDirection.RotateAngleAxis(ProjectileAngle(I),FVector::UpVector)*Travel;
		FVector BoltPoint, BodyPoint;
		FMath::SegmentDistToSegmentSafe(Muzzle,End,Position-Spine,Position+Spine,BoltPoint,BodyPoint);
		if (FVector::DistSquared(BoltPoint,BodyPoint)>ReachSquared) continue;
		if (!bCheckedMuzzle && !HasMuzzleClearance(&Hero)) return false;
		bCheckedMuzzle = true;
		// Only trace a spoke if it could touch the capsule. Its centre ray
		// can miss a ledge that blocks the swept head. Conversely a wall
		// just beyond the player's near shoulder does not protect that side.
		FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyBoltForecast),false,this);
		Query.AddIgnoredActor(&Hero);
		FHitResult Cover;
		if (Muzzle.Equals(BoltPoint,.01) || !GetWorld()->SweepSingleByChannel(Cover,Muzzle,BoltPoint,
			FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(Radius),Query)) return true;
		FMath::SegmentDistToSegmentSafe(Muzzle,Cover.Location,Position-Spine,Position+Spine,BoltPoint,BodyPoint);
		if (FVector::DistSquared(BoltPoint,BodyPoint)<=ReachSquared) return true;
	}
	return false;
}

bool ARogueliteEnemy::InWarningArea(const FVector& Position) const
{
	const auto* Hero = UGameplayStatics::GetPlayerCharacter(this, 0);
	if (Pattern != EPattern::None)
	{
		if (!PatternContains(Position)) return false;
		return HasLine(PatternImpactOrigin(Position) + FVector(0,0,42), Position, Hero) &&
			(Pattern != EPattern::Roots || HasLine(SlamOrigin,Position,Hero));
	}
	if (IsAirborneFoe() && EnemyType != ERogueliteEnemyType::HoverArcher)
		return InDiveFootprint(AirEndpoint,Position) && HasLine(AirEndpoint, Position, Hero);
	if (IsRay()) return Hero && InProjectilePath(Position,*Hero);
	if (!HasLine(GetActorLocation(), Position, Hero)) return false;
	// CanHitPlayer also exempts the core's area shock from the vertical
	// reach limit on ordinary fists. A jump alone does not clear its circle.
	if (!IsRanged() && FMath::Abs(Position.Z - SlamOrigin.Z) > 140.f) return false;
	if (EnemyType == ERogueliteEnemyType::GateRoller && Hero &&
		Position.Z - Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() >
		SlamOrigin.Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 47.f) return false;
	if (bPreviewSpecies && Practice.Stop.IsValid() && Practice.Stop->IsVisible() &&
		FVector::DotProduct(Position-SlamOrigin,AttackDirection)>CommittedChargeTravel+GetCapsuleComponent()->GetScaledCapsuleRadius()) return false;
	if (CommittedChargeTravel > 0.f && !bGuardCleave)
	{
		const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
		const bool bInReach = RogueDanger::InStrip(Position,SlamOrigin,SlamOrigin+AttackDirection*CommittedChargeTravel,
			bRunner ? LightContactRadius : WindupRadius);
		// The scout's short dash is bounded by both the body sweep and
		// the narrow sector. Its 280 cm reach is not a 280 cm half-width.
		if (!bRunner || !bInReach) return bInReach;
	}
	if (EnemyType == ERogueliteEnemyType::Grunt)
	{
		const FVector Fist = SlamOrigin+AttackDirection*FMath::Max(0.f,WindupRadius-LightContactRadius);
		if (FVector::DistSquared2D(Position,Fist)>FMath::Square(LightContactRadius)) return false;
	}
	return FVector::DistSquared2D(Position, SlamOrigin) <= FMath::Square(WindupRadius) &&
		(WindupAngle >= 179.f || FVector::DotProduct((Position - SlamOrigin).GetSafeNormal2D(), AttackDirection) >=
			FMath::Cos(FMath::DegreesToRadians(WindupAngle)));
}

void ARogueliteEnemy::ClearPattern()
{
	if (AreaBoundary.IsValid()) AreaBoundary->Destroy();
	AreaBoundary.Reset();
	if (ActionVisual) ActionVisual->SetVisibility(false, true);
	if (Pattern == EPattern::Spikes) ClearDevice();
	RootMarks.Reset();
	Pattern = EPattern::None;
	PatternUntil = 0.f;
}

void ARogueliteEnemy::ReleasePattern()
{
	if (!CombatTargetActive() || Pattern == EPattern::None) { CancelCommittedAttack(); return; }
	if ((Pattern == EPattern::Ward || Pattern == EPattern::Repair) && !IsValidSupport(AllyTarget.Get()))
	{ CancelCommittedAttack(); return; }
	if (DelayRelease(&ARogueliteEnemy::ReleasePattern)) return;
	if (Pattern == EPattern::Seed)
	{
		// Validate the remaining arc even if the timer fires between two movement ticks.
		UpdatePatternVisuals(GetWorld()->GetTimeSeconds());
		if (Pattern == EPattern::None) return;
	}
	auto* Hero = CastChecked<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	RecordRelease();
	if (Pattern == EPattern::Arc || Pattern == EPattern::Vent)
	{
		if (auto* Bounds = Cast<ARoguelitePresentation>(ActiveTelegraph.Get()))
		{
			Bounds->ActivateAreaBoundary();
			AreaBoundary = Bounds;
			ActiveTelegraph.Reset();
		}
	}
	ClearTelegraph();
	bMeleeTelegraph = false;
	StrikeStarted = GetWorld()->GetTimeSeconds();
	RecoveryUntil = StrikeStarted + Row.HitRecovery;
	PatternUntil = StrikeStarted + PatternDuration;
	switch (Pattern)
	{
	case EPattern::Ward:
		AllyTarget->Barrier = FMath::Max(AllyTarget->GetBarrier(), 17.f);
		AllyTarget->BarrierUntil = StrikeStarted + 4.f;
		{
			const auto Style = RogueEnemySignals::Read(GetWorld());
			ARoguelitePresentation::Pulse(GetWorld(), AllyTarget->GetActorLocation(), 90.f, Style.Flash(Style.Ward()));
		}
		NextSupport = StrikeStarted + 4.25f;
		LastAlly = AllyTarget;
		StopSupport();
		PatternDuration = 0.f;
		break;
	case EPattern::Repair:
		RecoveryUntil = PatternUntil;
		NextSupport = PatternUntil + (EnemyType == ERogueliteEnemyType::MasterMender ? .35f : 1.08f);
		LastAlly = AllyTarget;
		break;
	case EPattern::Fog: case EPattern::Banner:
		bDevicePlaced = PlaceDevice(Pattern == EPattern::Fog ? EDevice::Lamp : EDevice::Flag, PatternEnd);
		NextDevice = StrikeStarted + (Pattern == EPattern::Fog ? 3.25f : 0.f);
		break;
	case EPattern::Step:
		if (EnemyType == ERogueliteEnemyType::ZeroCore) TriggerPattern(*Hero);
		else
		{
			const float Travel = FVector::Dist2D(SlamOrigin, PatternEnd);
			if (Travel > 2.f && HasLungeFloor(Travel)) StartLunge(Travel / .22f, .22f);
			NextAttackTime = RecoveryUntil = StrikeStarted + .26f;
		}
		break;
	case EPattern::Arc: case EPattern::Vent:
		RecoveryUntil = NextAttackTime = PatternUntil;
		NextPulse = 0.f;
		UpdatePatternVisuals(StrikeStarted);
		TriggerPattern(*Hero);
		SideSign *= -1;
		break;
	case EPattern::Roll: case EPattern::Leg:
		LastLinkAt = StrikeStarted;
		UpdatePatternVisuals(StrikeStarted);
		if (Pattern == EPattern::Roll)
		{
			++CombatCycle;
			SideSign *= -1;
		}
		RecoveryUntil = PatternUntil + (Pattern == EPattern::Roll ? .7f : 1.15f);
		TriggerPattern(*Hero);
		break;
	default:
		if (Pattern == EPattern::Spikes) ClearDevice();
		TriggerPattern(*Hero);
		break;
	}
	if (PatternDuration <= 0.f) ClearPattern();
}

void ARogueliteEnemy::TriggerPattern(ARoguelitePlayerCharacter& Hero)
{
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const FLinearColor ImpactColor = Style.Flash(Style.Threat());
	const FVector Here = Hero.GetActorLocation();
	const bool bRolling = Pattern == EPattern::Roll || Pattern == EPattern::Leg;
	const bool bStrip = Pattern == EPattern::Beam || Pattern == EPattern::Arc || Pattern == EPattern::Vent;
	FVector ImpactOrigin = PatternImpactOrigin(Here);
	if (Pattern == EPattern::Roots)
	{
		for (const auto& Mark : RootMarks)
		{
			ARoguelitePresentation::Pulse(GetWorld(), Mark, RogueDanger::RootRadius, ImpactColor, .2f);
			ARoguelitePresentation::Tracer(GetWorld(), Mark, Mark + FVector(0,0,114), ImpactColor, .21f);
		}
	}
	else if (Pattern == EPattern::Beam)
	{
		for (int32 I = -1; I <= 1; ++I)
			ARoguelitePresentation::Tracer(GetWorld(), PatternStart + FVector(0,0,70 + I*22),
				PatternEnd + FVector(0,0,70 + I*22), ImpactColor, .27f);
	}
	else if (bRolling)
	{
		const float D = FMath::Clamp((GetWorld()->GetTimeSeconds()-StrikeStarted) / PatternDuration, 0.f, 1.f);
		const float Prior = FMath::Clamp((LastLinkAt-StrikeStarted) / PatternDuration, 0.f, D);
		ImpactOrigin = FMath::Lerp(PatternStart, PatternEnd, D);
		LastLinkAt = GetWorld()->GetTimeSeconds();
		if (!RogueDanger::InStrip(Here, FMath::Lerp(PatternStart, PatternEnd, Prior), ImpactOrigin, PatternRadius)) return;
	}
	else if (!bStrip)
	{
		ARoguelitePresentation::Pulse(GetWorld(), PatternEnd + FVector(0,0,8), PatternRadius, ImpactColor, .29f);
		if (Pattern == EPattern::Spikes)
			for (int32 I=0; I<8; ++I)
			{
				const FVector Base = PatternEnd + FRotator(0,I*45,0).Vector()*108.f;
				ARoguelitePresentation::Tracer(GetWorld(), Base, Base + FVector(0,0,134), ImpactColor, .23f);
			}
		if (!bPreviewSpecies && Pattern == EPattern::Seed) TryHitEscort(ImpactOrigin + FVector(0,0,35), PatternRadius, 180.f);
	}
	if (bAttackHitPlayer || !PatternContains(Here) || !HasLine(ImpactOrigin + FVector(0,0,42), Here, &Hero)) return;
	if (Pattern == EPattern::Roots && !HasLine(SlamOrigin, Here, &Hero)) return;
	if (bPreviewSpecies)
	{
		// Camp projections share the sweep and cover tests, but can only
		// change the lesson prompt. No progress or damage callbacks run.
		Practice.bInPath = true;
		Practice.bTouched |= !Hero.IsInDashProtection();
		return;
	}
	bAttackHitPlayer = true;
	HitHero(Hero, Pattern == EPattern::Leg || Pattern == EPattern::Step ? 5.f : TouchDamage,
		ImpactOrigin, false, Pattern == EPattern::Beam);
}

void ARogueliteEnemy::UpdatePatternVisuals(float Now)
{
	if (Pattern == EPattern::Emerge && IsTelegraphing())
	{
		const float TravelPhase = FMath::Clamp((GetAttackProgress() - .54f) / .46f, 0.f, 1.f);
		if (TravelPhase > 0.f)
		{
			const float Reach = FMath::Max(0.f, float(FVector::Dist2D(SlamOrigin, PatternEnd)) - 72.f);
			const FVector Next = SlamOrigin + AttackDirection * (Reach * TravelPhase);
			FHitResult Stop;
			SetActorLocation(Next, true, &Stop);
			if (Stop.bBlockingHit && Stop.GetActor() != UGameplayStatics::GetPlayerCharacter(this,0) &&
				!HasLine(GetActorLocation(), PatternEnd + FVector(0,0,48), UGameplayStatics::GetPlayerCharacter(this,0)))
				CancelCommittedAttack();
		}
		return;
	}
	const bool bSeed = Pattern == EPattern::Seed;
	const bool bRolling = Pattern == EPattern::Leg || Pattern == EPattern::Roll;
	const bool bArea = Pattern == EPattern::Arc || Pattern == EPattern::Vent;
	if (!bSeed && !bRolling && !bArea) return;
	if (bSeed != IsTelegraphing()) return;
	const auto Style = RogueEnemySignals::Read(GetWorld());
	if (!ActionVisual)
	{
		ActionVisual = AddModelBlock(RootComponent, FVector::ZeroVector, FVector(25), Style.Threat(), FRotator::ZeroRotator, true);
		ActionVisual->SetAbsolute(true,true,true);
	}
	if (!ActionVisual->IsVisible()) ActionVisual->SetVisibility(true, true);
	auto* Mat = Cast<UMaterialInstanceDynamic>(ActionVisual->GetMaterial(0));
	if (Mat && (bSeed || bRolling)) Mat->SetVectorParameterValue(TEXT("Tint"),Style.Threat());
	if (bSeed)
	{
		const float T = GetAttackProgress();
		const FVector Start = SlamOrigin + FVector(0,0,36);
		const FVector Next = FMath::Lerp(Start, PatternEnd + FVector(0,0,16), T) + FVector(0, 0, 4 * 285 * T * (1-T));
		const FVector Previous = LastLinkAt <= AttackStarted ? Start : ActionVisual->GetComponentLocation();
		FCollisionObjectQueryParams Terrain(ECC_WorldStatic);
		Terrain.AddObjectTypesToQuery(ECC_WorldDynamic);
		FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueLob), false, this);
		FHitResult Hit;
		if (!bPreviewSpecies && GetWorld()->SweepSingleByObjectType(Hit, Previous, Next, FQuat::Identity, Terrain, FCollisionShape::MakeSphere(11), Query))
		{
			ARoguelitePresentation::Impact(GetWorld(), Hit.ImpactPoint, Hit.ImpactNormal);
			CancelCommittedAttack();
			return;
		}
		LastLinkAt = Now;
		ActionVisual->SetWorldLocationAndRotation(Next, FRotator(T*530,T*290,0));
		ActionVisual->SetWorldScale3D(FVector(.29f));
	}
	else if (bRolling)
	{
		const float T = FMath::Clamp((Now-StrikeStarted)/PatternDuration, 0.f, 1.f);
		const bool bWheel = Pattern == EPattern::Roll;
		const FVector At = FMath::Lerp(PatternStart, PatternEnd, T) + FVector(0,0,85);
		const float Pitch = bWheel ? -FMath::RadiansToDegrees(PatternTravel * T / 85.f) : 0.f;
		ActionVisual->SetWorldLocationAndRotation(At, FRotator(Pitch, AttackDirection.Rotation().Yaw, 0));
		ActionVisual->SetWorldScale3D(FVector(1.31f, PatternRadius * .017f, 1.31f));
		if (ActionVisual->GetNumChildrenComponents() == 0)
		{
			// The luminous core sits inside a toothed drum or a piston claw. Bind
			// these parts once, then propagate the actual swept pose from its hub.
			const FLinearColor Steel(.13f,.18f,.22f), Brass(.81f,.48f,.13f), Edge(.9f,.88f,.74f);
			if (bWheel)
			{
				for (float Side : {-1.f,1.f})
				{
					AddModelBlock(ActionVisual, {0,Side*48,0}, {106,9,106}, Steel);
					AddModelBlock(ActionVisual, {0,Side*48,0}, {106,10,106}, Steel, FRotator(45,0,0));
					AddModelBlock(ActionVisual, {0,Side*55,0}, {48,10,48}, Brass, FRotator(45,0,0));
				}
				for (int32 I=0; I<8; ++I)
				{
					const FRotator Around(I*45,0,0);
					AddModelBlock(ActionVisual, Around.Vector()*56, {16,82,24}, I%2 ? Steel : Brass, Around);
				}
			}
			else
			{
				AddModelBlock(ActionVisual, {-33,0,0}, {52,106,112}, Steel);
				for (float Side : {-1.f,1.f})
				{
					AddModelBlock(ActionVisual, {1,Side*41,0}, {117,26,122}, Brass);
					AddModelBlock(ActionVisual, {50,Side*36,0}, {44,17,104}, Edge, FRotator(0,-Side*29,0));
				}
				for (int32 I=0; I<3; ++I)
				{
					auto* Rod = AddModelBlock(ActionVisual, FVector::ZeroVector, FVector(30), I == 1 ? Edge : Steel);
					Rod->SetAbsolute(true,true,true);
				}
			}
		}
		if (!bWheel)
		{
			const FVector Base = PatternStart + FVector(0,0,155);
			const FVector Neck = At - AttackDirection * 48.f;
			for (int32 I=0; I<3; ++I)
			{
				const FVector A = FMath::Lerp(Base,Neck,I/3.);
				const FVector B = FMath::Lerp(Base,Neck,(I+1)/3.);
				auto* Rod = ActionVisual->GetChildComponent(5+I);
				Rod->SetWorldLocationAndRotation((A+B)*.5,(B-A).Rotation());
				Rod->SetWorldScale3D(FVector((FVector::Distance(A,B)+12.)*.01, .52-.09*I, .52-.09*I));
			}
		}
	}
	else
	{
		ActionVisual->SetWorldLocationAndRotation((PatternStart + PatternEnd) * .5 + FVector(0,0,8), AttackDirection.Rotation());
		ActionVisual->SetWorldScale3D(FVector(PatternTravel * .01f, PatternRadius * .02f, .08f));
		const bool bArc = Pattern == EPattern::Arc;
		const FLinearColor Color = bArc && Style.Palette == 0 ? FLinearColor(.35f,1.5f,2.7f) : Style.Threat();
		if (Mat)
		{
			Mat->SetVectorParameterValue(TEXT("Tint"), Color);
			Mat->SetScalarParameterValue(TEXT("Opacity"), Style.HighContrast() ? .29f : .21f);
		}
		if (ActionVisual->GetNumChildrenComponents() == 0)
		{
			for (int32 I=0; I<14; ++I)
			{
				auto* Jet = AddModelBlock(ActionVisual, FVector::ZeroVector, FVector(1), Color, FRotator::ZeroRotator, true);
				Jet->SetAbsolute(true,true,true);
			}
		}
		if (Now >= NextPulse)
		{
			NextPulse = Now + .058f;
			for (int32 I=0; I<7; ++I)
			{
				const FVector Base = FMath::Lerp(PatternStart, PatternEnd, (I+.5f)/7.f);
				const FVector Side = FVector(-AttackDirection.Y,AttackDirection.X,0) * (PatternRadius*.85f);
				const float Flicker = Style.bLowFlash ? .18f * FMath::Sin((Now - StrikeStarted)*6.f + I*1.7f)
					: FMath::Sin((Now - StrikeStarted)*22.f + I*1.7f);
				const float Height = Pattern == EPattern::Arc ? 55.f + 26.f*Flicker : 137.f + 33.f*Flicker;
				const FVector Top = Base + FVector(0,0,Height) + Side * (.19f*Flicker);
				for (int32 N=0; N<2; ++N)
				{
					const FVector Edge = N ? Base + Side : Base - Side;
					auto* Jet = Cast<UStaticMeshComponent>(ActionVisual->GetChildComponent(2*I+N));
					if (!Jet) continue;
					if (auto* Material = Cast<UMaterialInstanceDynamic>(Jet->GetMaterial(0)))
					{
						Material->SetVectorParameterValue(TEXT("Tint"), Color);
						Material->SetScalarParameterValue(TEXT("Opacity"), Style.bLowFlash ? .62f : .88f);
					}
					const float Width = (bArc ? .062f : .16f) * (Style.HighContrast() ? 1.32f : 1.f);
					Jet->SetWorldLocationAndRotation((Top+Edge)*.5,(Top-Edge).Rotation());
					Jet->SetWorldScale3D(FVector(FVector::Dist(Top,Edge)*.01, Width, Width));
				}
			}
		}
	}
}
