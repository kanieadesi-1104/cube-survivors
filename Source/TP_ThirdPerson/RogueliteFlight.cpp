#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "RoguelitePresentation.h"
#include "RogueliteExpedition.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"

namespace
{
	constexpr float CruiseHeight = 263.f;
	constexpr float RestHeight = 82.f;
	constexpr float ImpactRadius = 104.f;
	// Trace against the physical surface so the warning and wings follow the same ramp or terrace.
	FVector SurfaceBelow(const ARogueliteEnemy& Foe, FVector Point, double ReferenceZ)
	{
		FHitResult Floor;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(FlightFloor), false, &Foe);
		const FVector Start(Point.X, Point.Y, ReferenceZ + 118.);
		if (Foe.GetWorld()->LineTraceSingleByObjectType(Floor, Start, Start - FVector(0,0,310),
			FCollisionObjectQueryParams(ECC_WorldStatic), Query) && Floor.ImpactNormal.Z >= .65)
			return Floor.ImpactPoint;
		return FVector(Point.X, Point.Y, ReferenceZ);
	}

	bool ClearLine(const ARogueliteEnemy& Foe, const ARoguelitePlayerCharacter& Player)
	{
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(FlightSight), false, &Foe);
		return !Foe.GetWorld()->LineTraceSingleByChannel(Hit,Foe.GetActorLocation(),Player.GetActorLocation(),ECC_Visibility,Query)
			|| Hit.GetActor() == &Player;
	}
}

void ARogueliteEnemy::SetFlightModel(bool bFlying)
{
	FlightMarker->SetVisibility(bFlying);
	if (!bFlying) return;
	const bool bArcher = EnemyType == ERogueliteEnemyType::HoverArcher;
	GetCapsuleComponent()->SetCapsuleSize(36,44);
	// Pawns can pass beneath the flier and through its low recovery position. World geometry still blocks.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
	GetCharacterMovement()->bOrientRotationToMovement = false;
	BodyMesh->SetRelativeScale3D(bArcher ? FVector(.53,.58,.43) : FVector(.87,.45,.39));
	HeadMesh->SetRelativeLocation(FVector(28,0,15));
	HeadMesh->SetRelativeScale3D(FVector(.38,.36,.35));
	VisualParts[6]->SetRelativeLocation(FVector(48,0,18));
	LeftFistMesh->SetRelativeScale3D(bArcher ? FVector(.65,.66,.11) : FVector(.43,.85,.105));
	RightFistMesh->SetRelativeScale3D(LeftFistMesh->GetRelativeScale3D());
	LeftLegMesh->SetRelativeScale3D(bArcher ? FVector(.21,.48,.15) : FVector(.255,.66,.085));
	RightLegMesh->SetRelativeScale3D(LeftLegMesh->GetRelativeScale3D());
	LauncherMesh->SetRelativeLocation(FVector(21,0,-21));
	LeftHornMesh->SetVisibility(bArcher);
	RightHornMesh->SetVisibility(bArcher);
	LeftHornMesh->SetRelativeLocation(FVector(-18,-18,16));
	RightHornMesh->SetRelativeLocation(FVector(-18,18,16));
	if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint")))
		if (auto* Shadow = FlightMarker->CreateDynamicMaterialInstance(0, Material))
			Shadow->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.065f,.105f,.12f));
	const FString Base = bArcher ? TEXT("SM_Archer") : TEXT("SM_Diver");
	auto FindPart = [&](const TCHAR* Suffix)
	{
		const FString Name = Base + Suffix;
		const FString Path = TEXT("/Game/Roguelite/V7/") + Name + TEXT(".") + Name;
		return Cast<UStaticMesh>(StaticLoadObject(UStaticMesh::StaticClass(), nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet));
	};
	UStaticMesh* Hull = FindPart(TEXT("Body"));
	UStaticMesh* Head = FindPart(TEXT("Head"));
	UStaticMesh* Wing = FindPart(TEXT("Wing"));
	bFlightMesh = Hull && Head && Wing;
	if (bFlightMesh)
	{
		for (UStaticMeshComponent* Part : { BodyMesh.Get(), HeadMesh.Get(), LeftFistMesh.Get(), RightFistMesh.Get() })
			Part->EmptyOverrideMaterials();
		BodyMesh->SetStaticMesh(Hull); BodyMesh->SetRelativeScale3D(FVector::OneVector);
		BodyMesh->SetRelativeLocation(FVector::ZeroVector);
		HeadMesh->SetStaticMesh(Head); HeadMesh->SetRelativeScale3D(FVector::OneVector);
		RightFistMesh->SetStaticMesh(Wing); RightFistMesh->SetRelativeScale3D(FVector::OneVector);
		LeftFistMesh->SetStaticMesh(Wing); LeftFistMesh->SetRelativeScale3D(FVector(1,-1,1));
		LeftLegMesh->SetVisibility(false); RightLegMesh->SetVisibility(false);
		LeftHornMesh->SetVisibility(false); RightHornMesh->SetVisibility(false);
		VisualParts[6]->SetVisibility(false);
		LauncherMesh->SetVisibility(false); // The authored archer has its emitter integrated in the head.
	}
	ResetFlightAtFloor(SurfaceBelow(*this,GetActorLocation(),GetActorLocation().Z - 60));
	UpdateFlightPose(GetWorld()->GetTimeSeconds());
}

FVector ARogueliteEnemy::GetFlightLootOrigin() const
{
	FVector Ground = SurfaceBelow(*this,GetActorLocation(),FlightFloor);
	if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
	{
		FNavLocation Walkable;
		if (Nav->ProjectPointToNavigation(Ground,Walkable,FVector(250,250,170)))
			Ground = Walkable.Location;
	}
	return Ground + FVector(0,0,45);
}

void ARogueliteEnemy::ResetFlightAtFloor(const FVector& Floor)
{
	if (bAttackReserved || IsTelegraphing()) CancelCommittedAttack();
	ClearTelegraph();
	bMeleeTelegraph = false;
	RecoveryUntil = 0;
	FlightFloor = Floor.Z;
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	AirPhase = EAirPhase::Cruise;
	AirPhaseEnd = GetWorld()->GetTimeSeconds() + .70f;
	AirNextTurn = 0;
	AirWaypoint = Floor;
	AirBypass.Reset();
	NextAirBypassPlan = 0;
}

void ARogueliteEnemy::PlanFlightBypass(const FHitResult& Wall, const ARoguelitePlayerCharacter& Player)
{
	const auto* Blocker = Wall.GetComponent();
	if (!Blocker || GetWorld()->GetTimeSeconds() < NextAirBypassPlan) return;
	NextAirBypassPlan = GetWorld()->GetTimeSeconds() + .4f;
	const auto* Body = GetCapsuleComponent();
	const FVector Here = GetActorLocation();
	FVector Goal = Player.GetActorLocation();
	Goal.Z = Here.Z;
	// Ground nav paths do not account for a capsule grazing furnace sides at cruise altitude.
	// Select the shortest clear pair of adjacent corners around the component we actually hit.
	const FBox Box = Blocker->Bounds.GetBox().ExpandBy(Body->GetScaledCapsuleRadius() + 22.f);
	const FVector Corners[] = {{Box.Min.X,Box.Min.Y,Here.Z}, {Box.Max.X,Box.Min.Y,Here.Z},
		{Box.Max.X,Box.Max.Y,Here.Z}, {Box.Min.X,Box.Max.Y,Here.Z}};
	FCollisionQueryParams Query(SCENE_QUERY_STAT(FlightBypass), false, this);
	Query.AddIgnoredActor(&Player);
	const FCollisionResponseParams Responses(Body->GetCollisionResponseToChannels());
	auto Free = [&](const FVector& A, const FVector& B)
	{
		return !GetWorld()->SweepTestByChannel(A,B,FQuat::Identity,Body->GetCollisionObjectType(),
			Body->GetCollisionShape(),Query,Responses);
	};
	double Best = TNumericLimits<double>::Max();
	for (int32 I=0; I<4; ++I)
	{
		if (!Free(Here,Corners[I])) continue;
		for (int32 Step : {1,3})
		{
			const FVector& Exit = Corners[(I+Step)%4];
			if (!Free(Corners[I],Exit)) continue;
			// Prefer a clear exit towards the hero. Another obstacle can be routed when reached.
			const double Score = FVector::Dist(Here,Corners[I]) + FVector::Dist(Corners[I],Exit)
				+ FVector::Dist(Exit,Goal) + (Free(Exit,Goal) ? 0. : 5000.);
			if (Score >= Best) continue;
			Best = Score;
			AirBypass.Reset();
			AirBypass.Add(Corners[I]);
			AirBypass.Add(Exit);
		}
	}
}

void ARogueliteEnemy::UpdateFlightPose(float Now)
{
	const bool bArcher = EnemyType == ERogueliteEnemyType::HoverArcher;
	const float Beat = FMath::Sin(Now * (IsInAirRecovery() ? 5.f : bArcher ? 10.f : 14.f));
	const float Fold = AirPhase == EAirPhase::Descent ? 1.f : bArcher && AirPhase == EAirPhase::Warning ?
		FMath::Clamp((GetAttackProgress()-.5f)*1.6f, 0.f, .8f) : 0.f;
	for (int32 Side : {-1, 1})
	{
		auto* Wing = Side < 0 ? LeftFistMesh.Get() : RightFistMesh.Get();
		auto* Tip = Side < 0 ? LeftLegMesh.Get() : RightLegMesh.Get();
		const float Reach = (bArcher ? 48.f : 57.f) - Fold * 17.f;
		Wing->SetRelativeLocation(FVector(-7, Side * Reach, 4 + Beat * 9));
		Wing->SetRelativeRotation(FRotator(0, Side * (bArcher ? -22.f : 20.f), -Side * (Beat * 22.f + Fold * 24.f)));
		Tip->SetRelativeLocation(FVector(bArcher ? 8.f : -28.f, Side * (Reach + 39.f), 4 + Beat * 26 + Fold * 16));
		Tip->SetRelativeRotation(FRotator(0, Side * (bArcher ? -32.f : 32.f), -Side * (Beat * 32.f + Fold * 28.f)));
		if (bFlightMesh)
		{
			Wing->SetRelativeLocation(FVector(-6,Side*20,5));
			Wing->SetRelativeRotation(FRotator(0,Side * Fold * 32.f,-Side * (Beat * 24.f + Fold * 22.f)));
		}
	}
	EnemyVisualRoot->SetRelativeRotation(FRotator(AirPhase == EAirPhase::Descent ? -23.f : Beat * 3.f,0,0));
	const FVector Ground = SurfaceBelow(*this,GetActorLocation(),FlightFloor);
	FlightMarker->SetWorldLocation(Ground + FVector(0,0,2.3));
}

bool ARogueliteEnemy::InDiveFootprint(const FVector& Center, const FVector& Position)
{
	return FVector::DistSquared2D(Center,Position) <= FMath::Square(ImpactRadius) &&
		FMath::Abs(Center.Z-Position.Z) < 115.;
}

// The rehearsal and the live attack share the aim point, footprint, muzzle
// height and perch. Only a live room projects the perch to its navigation mesh.
void ARogueliteEnemy::StartFlightWarning(const FVector& Target)
{
	const bool bArcher = EnemyType == ERogueliteEnemyType::HoverArcher;
	AirOrigin = GetActorLocation();
	const float Distance = FVector::Dist2D(AirOrigin,Target);
	SlamOrigin = Target - FVector(0,0,24);
	ShotDirection = (SlamOrigin-AirOrigin).GetSafeNormal();
	GroundTelegraphLocation = SurfaceBelow(*this,Target,FlightFloor) + FVector(0,0,3.2);
	AirEndpoint = GroundTelegraphLocation + FVector(0,0,RestHeight-3.2);
	if (bArcher)
	{
		const FVector Ahead = AirOrigin + AttackDirection * FMath::Min(Distance,175.f);
		FVector Perch = SurfaceBelow(*this,Ahead,FlightFloor);
		if (!bPreviewSpecies)
		{
			if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
			{
				FNavLocation Walkable;
				if (Nav->ProjectPointToNavigation(Perch,Walkable,FVector(160,160,135))) Perch = Walkable.Location;
			}
		}
		AirEndpoint = Perch + FVector(0,0,RestHeight);
	}
	ClearTelegraph();
	SetPrimaryWarning(ARoguelitePresentation::AirStrikeMark(GetWorld(),GroundTelegraphLocation,AttackDirection,
		bArcher ? 54.f : ImpactRadius, WindupDuration + (bArcher ? 0.f : .46f), bArcher));
	if (bArcher) AddWarning(ARoguelitePresentation::Telegraph(GetWorld(),AirEndpoint-FVector(0,0,RestHeight-3),
		AttackDirection,43.f,180,WindupDuration+.46f,RogueEnemySignals::EMarker::Perch));
}

void ARogueliteEnemy::TrackAirShot(const FVector& Target, float Now, float Dt)
{
	const float Progress = FMath::Clamp((Now-AttackStarted)/FMath::Max(.01f,WindupDuration),0.f,1.f);
	const FVector Here = GetActorLocation();
	if (Progress < .5f)
	{
		if (!bPreviewSpecies && !RogueV8::UseBehavior()) return;
		const FVector Aim = Target - FVector(0,0,24) - Here;
		const float PreviousYaw = AttackDirection.Rotation().Yaw;
		const float Yaw = Aim.SizeSquared2D()<1. ? PreviousYaw :
			FMath::FixedTurn(PreviousYaw,float(Aim.Rotation().Yaw),90.f * Dt);
		AttackDirection = FRotator(0,Yaw,0).Vector();
		ShotDirection = FRotator(Aim.Rotation().Pitch,Yaw,0).Vector();
		SetActorRotation(AttackDirection.Rotation());
		SlamOrigin = Here + ShotDirection * Aim.Size();
		GroundTelegraphLocation = SurfaceBelow(*this,SlamOrigin,FlightFloor) + FVector(0,0,3.2);
		if (ActiveTelegraph.IsValid())
			ActiveTelegraph->SetActorLocationAndRotation(GroundTelegraphLocation+FVector(0,0,3),
				FRotator(0,FMath::FindDeltaAngleDegrees(InitialWarningYaw,Yaw),0));
		return;
	}
	// After the lock only the muzzle height changes. Compensate pitch so
	// the projectile still passes through the exact advertised point.
	const float Drop = 73.f * FMath::Square((Progress-.5f)*2.f);
	SetActorLocation(FVector(Here.X,Here.Y,AirOrigin.Z-Drop),true);
	ShotDirection = (SlamOrigin-GetActorLocation()).GetSafeNormal();
}

void ARogueliteEnemy::TickFlight(float Dt, ARoguelitePlayerCharacter& Player)
{
	// Native character collision remains authoritative after an external impulse.
	if (!GetCharacterMovement()->IsFlying()) GetCharacterMovement()->SetMovementMode(MOVE_Flying);
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bArcher = EnemyType == ERogueliteEnemyType::HoverArcher;
	const FVector Here = GetActorLocation(), Hero = Player.GetActorLocation();
	const bool bLeader = EnemyType == ERogueliteEnemyType::WindAlpha;
	const bool bV8 = RogueV8::UseBehavior();
	const auto& Row = RogueEnemyV8::Attack(EnemyType);
	FVector Forward = (Hero - Here).GetSafeNormal2D();
	if (Forward.IsNearlyZero()) Forward = GetActorForwardVector().GetSafeNormal2D();
	const FVector Surface = SurfaceBelow(*this,Here,FlightFloor);
	// Fixed launch datum prevents climbing an obstacle one cover top at a time.
	const double CruiseZ = FlightFloor + CruiseHeight + 12.f * FMath::Sin(Now * 3.f);
	auto MoveTowards = [&](FVector To, float Speed)
	{
		const FVector Step = (To - GetActorLocation()).GetClampedToMaxSize(Speed * Dt);
		FHitResult Wall;
		AddActorWorldOffset(Step,true,&Wall);
		return Wall;
	};
	if (AirPhase == EAirPhase::Rest)
	{
		if (Now < AirPhaseEnd) { RecordGate(TEXT("Recovery"), Dt); return; }
		AirPhase = EAirPhase::Cruise;
		AirPhaseEnd = Now + (bLeader && DiveNumber % 2 == 1 ? .53f : bV8 ? (bArcher ? .70f : .65f) : 1.f);
		AirNextTurn = 0;
	}
	if (AirPhase == EAirPhase::Descent)
	{
		const float T = FMath::Clamp(1.f - (AirPhaseEnd - Now) / .46f,0.f,1.f);
		FHitResult Hit;
		SetActorLocation(FMath::Lerp(AirOrigin,AirEndpoint,T),true,&Hit);
		if (!Hit.bBlockingHit && T < 1.f) return;
		if (!bArcher && !Hit.bBlockingHit && !ReadyForRelease()) return;
		// A wall which appeared after the warning can interrupt the dive before its impact.
		if (!bArcher)
		{
			if (Hit.bBlockingHit) CancelCommittedAttack();
			else RecordRelease();
		}
		const bool bDiveContact = !bArcher && !Hit.bBlockingHit && InDiveFootprint(GetActorLocation(),Hero) && ClearLine(*this,Player);
		if (bDiveContact) HitHero(Player, TouchDamage, AirOrigin);
		bMeleeTelegraph = false;
		ClearTelegraph();
		if (Hit.bBlockingHit)
		{
			const FVector Landing = SurfaceBelow(*this,GetActorLocation(),FlightFloor) + FVector(0,0,RestHeight);
			SetActorLocation(Landing,true);
		}
		AirPhase = EAirPhase::Rest;
		StrikeStarted = Now;
		const float LowWindow = bArcher || bDiveContact ? Row.HitRecovery : Row.MissRecovery;
		RecoveryUntil = AirPhaseEnd = Now + (bV8 ? LowWindow : bArcher ? 2.15f : 1.60f);
		if (bLeader) NextAttackTime = RecoveryUntil + (DiveNumber % 2 ? .52f : 1.65f);
		const auto Style = RogueEnemySignals::Read(GetWorld());
		ARoguelitePresentation::Pulse(GetWorld(),GetActorLocation(),42,Style.Flash(Style.Counter()));
		return;
	}
	if (AirPhase == EAirPhase::Warning)
	{
		if (bArcher) TrackAirShot(Hero,Now,Dt);
		if (Now < AirPhaseEnd || (bArcher && !ReadyForRelease())) return;
		if (bArcher)
		{
			RecordRelease();
			if (ActiveTelegraph.IsValid()) ActiveTelegraph->Destroy();
			ActiveTelegraph.Reset();
			bMeleeTelegraph = false;
			// Spawn at the body so the projectile sweep also tests nearby cover.
			if (auto* Bolt = GetWorld()->SpawnActor<ARogueliteHostileProjectile>(ProjectileMuzzle(),ShotDirection.Rotation()))
			{
				Bolt->Launch(this,ShotDirection,ProjectileSpeed(),TouchDamage);
				RecordProjectileLaunch();
			}
		}
		AirPhase = EAirPhase::Descent;
		AirOrigin = GetActorLocation(); AirPhaseEnd = Now + .46f;
		return;
	}
	const float Range = bV8 ? Row.Range : bArcher ? 645.f : 495.f;
	const float Distance = FVector::Dist2D(Here,Hero);
	const bool bSight = (!bV8 || Now >= NextSightRetry) && ClearLine(*this,Player);
	if (bV8 && !bSight && Now >= NextSightRetry) NextSightRetry = Now + .40f;
	SetActorRotation(Forward.Rotation());
	const float Windup = WarningTime(bV8 ? Row.Windup : bArcher ? .9f : .78f);
	bWithinStartRange = Distance <= Range + (bV8 && bWithinStartRange ? 20.f : 0.f);
	const bool bReady = bWithinStartRange && bSight && Now >= FMath::Max(AirPhaseEnd, NextAttackTime) && Here.Z >= CruiseZ - 28;
	if (bReady && ReserveAttack(Windup + (bArcher ? 0.f : .46f), 0.f))
	{
		AirBypass.Reset();
		AirPhase = EAirPhase::Warning;
		++DiveNumber;
		bMeleeTelegraph = true;
		AttackStarted = Now; WindupDuration = Windup;
		if (bV8) NextAttackTime = Now + Row.StartPeriod;
		AirPhaseEnd = Now + WindupDuration;
		AttackDirection = Forward;
		InitialWarningYaw = Forward.Rotation().Yaw;
		StartFlightWarning(Hero);
		RecordOffensiveWarning();
		RogueExpedition::Sound(this, bArcher ? TEXT("Bow") : TEXT("Dive"), Here);
		return;
	}
	RecordGate(!bWithinStartRange ? TEXT("Range") : !bSight ? TEXT("LOS") : bReady ? TEXT("Budget") : TEXT("Cooldown"), Dt);
	FVector Dest = Hero;
	if (bSight && Distance < Range * .95f)
	{
		const FVector Side(-Forward.Y,Forward.X,0);
		Dest = Here + Side * (FMath::Sin((Now - AirPhaseEnd)*2) >= 0 ? 115 : -115);
	}
	else if (!bSight)
	{
		// A ground route supplies horizontal waypoints around tall walls; low cover may be flown over directly.
		if (Now >= AirNextTurn)
		{
			AirNextTurn = Now + .4f;
			AirWaypoint = Hero;
			if (auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
			{
				FNavLocation From, To;
				if (Nav->ProjectPointToNavigation(Surface,From,FVector(145,145,160)) &&
					Nav->ProjectPointToNavigation(Hero,To,FVector(100,100,180)))
				{
					auto* Path = Nav->FindPathToLocationSynchronously(GetWorld(),From.Location,To.Location);
					if (Path && Path->IsValid())
						for (const FVector& Pt : Path->PathPoints)
							if (FVector::Dist2D(Here,Pt) > 65) { AirWaypoint = Pt; break; }
				}
			}
		}
		Dest = AirWaypoint;
	}
	while (!AirBypass.IsEmpty() && FVector::DistSquared2D(Here, AirBypass[0]) < FMath::Square(12.f))
		AirBypass.RemoveAt(0);
	if (!AirBypass.IsEmpty()) Dest = AirBypass[0];
	Dest.Z = Here.Z;
	// Lift independently of horizontal travel; a distant target must not suppress take-off.
	MoveTowards(FVector(Here.X, Here.Y, CruiseZ), 335);
	Dest.Z = GetActorLocation().Z;
	const FHitResult Contact = MoveTowards(Dest, MoveSpeed * (1.f - SlowFraction));
	if (bV8 && Contact.bBlockingHit) PlanFlightBypass(Contact, Player);
}
