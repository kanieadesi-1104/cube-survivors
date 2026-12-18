#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"

#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

// The camp owns a single reusable practice target. Rehearsals use normal
// warning geometry and character poses, but never start combat timers,
// consume a room reservation or touch the run's encounter state.
void ARogueliteEnemy::PreviewSpecies(ERogueliteEnemyType Type)
{
	if (Type >= ERogueliteEnemyType::Device || bDead || IsDevice()) return;
	Configure(Type);
	bTrainingDummy = bPreviewSpecies = true;
	if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	Practice.Home = GetActorLocation();
	Practice.Facing = GetActorRotation();
	Practice.Point = Practice.Home - FVector(0,0,60);
	FindGround(Practice.Home, Practice.Point);
	// A rehearsed lunge must not push a learner into a station or a wall.
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn,ECR_Overlap);
	if (IsAirborneFoe())
	{
		AirPhase = EAirPhase::Cruise;
		SetActorLocation(FVector(Practice.Home.X,Practice.Home.Y,FlightFloor+263.f),true);
	}
	else SetActorLocation(Practice.Point+FVector(0,0,60),false);
	bSubmerged = Type == ERogueliteEnemyType::WaterAmbusher;
	NextPreview = GetWorld()->GetTimeSeconds() + (bSubmerged ? 1.18f : .55f);
	SetActorTickEnabled(true);
}

void ARogueliteEnemy::BeginPreview(float Now)
{
	using E = ERogueliteEnemyType;
	const int32 I = CombatCycle++;
	SideSign = I%2 ? -1 : 1;
	Pattern = EPattern::None;
	Practice.bInPath = Practice.bTouched = bSubmerged = false;
	Practice.ReturnAt = Practice.SuccessUntil = -1.f;
	Practice.TravelSpeed = 0.f;
	bGuardCleave = bRingVolley = bGuardSlamTelegraph = false;
	bFollowThrough = EnemyType == E::IronRam && I%5 == 3;
	float CustomWindup = 0.f;
	switch (EnemyType)
	{
	case E::Riveter: Pattern = EPattern::Spikes; break;
	case E::SeedLobber: Pattern = EPattern::Seed; break;
	case E::WaterAmbusher: Pattern = EPattern::Emerge; break;
	case E::RootWhip: Pattern = EPattern::Roots; break;
	case E::BellKeeper:
		if (I%2 == 0) Pattern = EPattern::Ward;
		break;
	case E::CoreMender: case E::MasterMender:
		Pattern = EPattern::Repair;
		Practice.LinkIndex = EnemyType == E::MasterMender ? I%2 : 0;
		break;
	case E::MistMage: case E::DeepLantern:
		if (!Mechanism.IsValid() && I%3 == 0) Pattern = EPattern::Fog;
		break;
	case E::BannerBulwark:
		if (!Mechanism.IsValid() && I%3 == 0) Pattern = EPattern::Banner;
		break;
	case E::TwinRoller:
		if (I%2 == 0)
		{
			Pattern = EPattern::Roll;
			SideSign = I%4 ? -1 : 1;
		}
		break;
	case E::Guard:
		BossPhase = 1 + (I%6)/2;
		if (I%6 == 2) { Pattern = EPattern::Step; CustomWindup = .47f; }
		else
		{
			bGuardSlamTelegraph = true;
			bGuardCleave = I%6 == 1 || I%6 == 5;
		}
		break;
	case E::Stormcaller:
		BossPhase = I%5 < 2 ? 1 : I%5 == 2 ? 2 : 3;
		if (I%5 == 2) { Pattern = EPattern::Arc; CustomWindup = 1.2f; }
		else bRingVolley = I%5 == 1 || I%5 == 4;
		break;
	case E::IronRam:
		BossPhase = I%5 < 2 ? 1 : I%5 == 2 ? 2 : 3;
		if (I%5 == 2) { Pattern = EPattern::Vent; CustomWindup = 1.1f; }
		else bGuardSlamTelegraph = bGuardCleave = I%5 == 1;
		break;
	case E::ZeroCore:
		if (BossPhase == 1) { bGuardSlamTelegraph = true; bGuardCleave = I%2 == 1; }
		else if (BossPhase == 2 && I%2) { Pattern = EPattern::Beam; CustomWindup = 1.05f; }
		else if (BossPhase == 3) { Pattern = EPattern::Leg; CustomWindup = 1.15f; }
		break;
	default: break;
	}
	bMeleeTelegraph = !bGuardSlamTelegraph;
	const bool bRam = EnemyType == E::IronRam && Pattern == EPattern::None && !bGuardSlamTelegraph;
	const auto& Card = RogueEnemyV8::Attack(EnemyType, bRam, bGuardCleave || bRingVolley);
	const float Duration = WarningTime(CustomWindup > 0.f ? CustomWindup : Card.Windup);
	const bool bShot = IsRanged() && !bGuardSlamTelegraph && !IsAirborneFoe() && Pattern == EPattern::None;
	const float Radius = bGuardSlamTelegraph ? (bGuardCleave ? 600.f : 320.f) :
		EnemyType == E::ChainWarden ? 310.f : IsShieldBearer() ? Card.Range + 15.f :
		EnemyType == E::Runner ? 280.f : 195.f;
	const float HalfAngle = bGuardSlamTelegraph ? (bGuardCleave ? (EnemyType == E::ZeroCore ? 67.f : 50.f) : 180.f) :
		EnemyType == E::ChainWarden ? 114.f : IsShieldBearer() ? 105.f : EnemyType == E::Runner ? 25.f : 70.f;
	StartAttackPresentation(Duration,(bShot || IsAirborneFoe() || Pattern != EPattern::None) ? 0.f : Radius,HalfAngle);
	AttackStarted = Now;
	NextPreview = Now + Duration;
	const auto* Hero = UGameplayStatics::GetPlayerCharacter(this,0);
	const FVector Target = Hero ? Hero->GetActorLocation() : SlamOrigin + AttackDirection * 286.f;
	const float Distance = FVector::Dist2D(Target,SlamOrigin);
	const float Ahead = FMath::Clamp(Distance,110.f,610.f);
	const FVector Side(-AttackDirection.Y,AttackDirection.X,0);
	if (IsAirborneFoe())
	{
		++DiveNumber;
		AirPhase = EAirPhase::Warning;
		StartFlightWarning(SlamOrigin + (Target-SlamOrigin).GetClampedToMaxSize2D(Card.Range));
	}
	else if (Pattern != EPattern::None)
	{
		PatternStart = GroundTelegraphLocation;
		if (Pattern == EPattern::Repair || Pattern == EPattern::Ward || Pattern == EPattern::Banner || Pattern == EPattern::Fog)
			Practice.SupportAxis = AttackDirection;
		PatternEnd = PatternStart + AttackDirection * Ahead;
		if (Pattern == EPattern::Repair || Pattern == EPattern::Ward)
			PatternEnd = PatternStart + AttackDirection*254.f + Side * (Practice.LinkIndex ? -146.f : 146.f);
		else if (Pattern == EPattern::Banner || Pattern == EPattern::Fog)
			PatternEnd = PatternStart + AttackDirection*243.f + Side*121.f;
		else if (Pattern == EPattern::Spikes)
		{
			// Offset the single real target beside the learner's silhouette.
			// Both the ring and the disarmable hub use this same locked point.
			// At camp arrival the player is still inside the 176 cm radius.
			const float Reach = FMath::Clamp(Distance-94.f,95.f,556.f);
			PatternEnd = PatternStart + AttackDirection*Reach + Side*122.f;
		}
		else if (Pattern == EPattern::Step) PatternEnd = PatternStart + AttackDirection*162.f;
		else if (Pattern == EPattern::Emerge) PatternEnd = PatternStart + AttackDirection*FMath::Min(Ahead,260.f);
		FindGround(PatternEnd+FVector(0,0,69),PatternEnd);
		BuildPatternWarning();
		if (Pattern == EPattern::Repair || Pattern == EPattern::Ward) UpdatePracticeSupport(Now);
	}
	else if (bShot)
	{
		MakeVolleyWarning();
		const FVector Start = ProjectileMuzzle();
		ShotDirection = FRotator((Target-Start).Rotation().Pitch,AttackDirection.Rotation().Yaw,0).Vector();
	}
	else if (Practice.TravelSpeed > 0.f && bHitWall && IsHeavy()) ShowPracticeStop();
	if (Hero) Practice.bInPath = InWarningArea(Target);
}

void ARogueliteEnemy::ReleasePreview(float Now)
{
	using E = ERogueliteEnemyType;
	const bool bShot = IsRay() && Pattern == EPattern::None;
	const bool bGuard = bGuardSlamTelegraph;
	const bool bRam = EnemyType == E::IronRam && Pattern == EPattern::None && !bGuard;
	const auto& Card = RogueEnemyV8::Attack(EnemyType,bRam,bGuardCleave || bRingVolley);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	StrikeStarted = Now;
	if (IsAirborneFoe())
	{
		AirPhase = EAirPhase::Descent;
		Practice.ReturnFrom = GetActorLocation();
		if (EnemyType == E::HoverArcher)
		{
			if (ActiveTelegraph.IsValid()) ActiveTelegraph->Destroy();
			ActiveTelegraph.Reset();
			StartPracticeVolley(Now);
		}
		bMeleeTelegraph = false;
		NextPreview = Now + .46f;
		return;
	}
	if (Pattern == EPattern::Arc || Pattern == EPattern::Vent)
	{
		if (auto* Bounds = Cast<ARoguelitePresentation>(ActiveTelegraph.Get()))
		{
			Bounds->ActivateAreaBoundary();
			AreaBoundary = Bounds;
			ActiveTelegraph.Reset();
		}
	}
	if (bShot || Pattern != EPattern::None || Practice.TravelSpeed > 0.f) ClearTelegraph();
	bMeleeTelegraph = bGuardSlamTelegraph = false;
	PatternDuration = 0.f;
	RecoveryUntil = Now + Card.MissRecovery;
	if (Practice.TravelSpeed > 0.f)
	{
		bRunnerLunging = true;
		RecoveryUntil += CommittedChargeTravel / Practice.TravelSpeed;
		NextPreview = RecoveryUntil + .72f;
		return;
	}
	auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
	if (bShot)
	{
		StartPracticeVolley(Now);
		RecoveryUntil = Now + Card.HitRecovery;
	}
	else if (Pattern == EPattern::None)
	{
		// Ordinary fists and guard slams hit at full extension. Preserve
		// the ground mark until that moment just as in the live timer path.
		Practice.ContactAt = Now + (bGuard ? .10f : .07f);
		bCommittedBlow = bGuard;
		if (!bGuard) RecoveryUntil += .07f;
		if (EnemyType == E::Guard && BossPhase == 3 && !bGuardCleave) RecoveryUntil = Now + .46f;
	}
	else
	{
		switch (Pattern)
		{
		case EPattern::Ward:
			Practice.LinkUntil = Now + 1.7f;
			ARoguelitePresentation::Pulse(GetWorld(),PatternEnd+FVector(0,0,60),86.f,Style.Flash(Style.Ward()));
			break;
		case EPattern::Repair: PatternDuration = 1.65f; break;
		case EPattern::Fog: case EPattern::Banner:
			if (PlaceDevice(Pattern == EPattern::Fog ? EDevice::Lamp : EDevice::Flag,PatternEnd))
			{
				Practice.NextPair = Now + (Pattern == EPattern::Fog ? 3.25f : 0.f);
				Practice.LinkIndex = 0;
				Practice.LinkUntil = Now + 2.65f;
				UpdatePracticeSupport(Now);
			}
			break;
		case EPattern::Roll: PatternDuration = 1.4f; break;
		case EPattern::Leg: PatternDuration = .84f; break;
		case EPattern::Arc: PatternDuration = 3.f; break;
		case EPattern::Vent: PatternDuration = 2.4f; break;
		case EPattern::Step: PatternDuration = .22f; break;
		default:
			if (Hero) TriggerPattern(*Hero);
			ResolvePracticeContact();
			break;
		}
		PatternUntil = Now + PatternDuration;
		if (PatternDuration > 0.f)
		{
			LastLinkAt = Now;
			const float Rest = Pattern == EPattern::Roll ? .7f : Pattern == EPattern::Leg ? 1.15f :
				Pattern == EPattern::Step ? .04f : 0.f;
			RecoveryUntil = PatternUntil + Rest;
			UpdatePatternVisuals(Now);
		}
		else ClearPattern();
	}
	if (EnemyType == E::ZeroCore && (BossPhase == 3 || CombatCycle % 2 == 0)) Practice.bAwaitWedge = true;
	Practice.ReturnFrom = GetActorLocation();
	Practice.ReturnAt = RecoveryUntil;
	NextPreview = FMath::Max(RecoveryUntil + .72f,AttackStarted + Card.StartPeriod);
	if (EnemyType == E::Guard && (Pattern == EPattern::Step || (BossPhase == 3 && !bGuardCleave)))
		NextPreview = RecoveryUntil;
	if (EnemyType == E::Stormcaller && BossPhase == 3) NextPreview = RecoveryUntil;
}

void ARogueliteEnemy::FinishPracticeStrike(float Now)
{
	const float Late = FMath::Max(0.f,Now-Practice.ContactAt);
	const bool bGuard = IsGuard();
	Practice.ContactAt = -1.f;
	bCommittedBlow = false;
	ClearTelegraph();
	// Slow frames must not consume the vulnerable interval.
	StrikeStarted += Late;
	NextPreview += Late;
	RecoveryUntil += Late;
	Practice.ReturnAt += Late;
	Practice.ReturnFrom = GetActorLocation();
	if (bGuard && !bGuardCleave)
	{
		const auto Style = RogueEnemySignals::Read(GetWorld());
		ARoguelitePresentation::Pulse(GetWorld(),GroundTelegraphLocation,WindupRadius,Style.Flash(Style.Threat()));
	}
	else if (bGuardCleave || IsShieldBearer() || EnemyType == ERogueliteEnemyType::ChainWarden)
		ARoguelitePresentation::SweepTrail(GetWorld(),GroundTelegraphLocation+FVector(0,0,32),AttackDirection,
			WindupRadius,-WindupAngle,WindupAngle,true,true);
	if (const auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0)))
	{
		const FVector Here = Hero->GetActorLocation();
		if (InWarningArea(Here) && (EnemyType != ERogueliteEnemyType::Grunt || FVector::Dist2D(Here,GetActorLocation())<=LightContactRadius))
		{
			Practice.bInPath = true;
			Practice.bTouched = !Hero->IsInDashProtection();
			if (Practice.bTouched && !bGuard)
			{
				const auto& Card = RogueEnemyV8::Attack(EnemyType);
				RecoveryUntil += Card.HitRecovery - Card.MissRecovery;
				Practice.ReturnAt = RecoveryUntil;
			}
		}
	}
	ResolvePracticeContact();
}

void ARogueliteEnemy::FinishPracticeCharge(float Now)
{
	bRunnerLunging = false;
	const auto& Card = RogueEnemyV8::Attack(EnemyType,EnemyType == ERogueliteEnemyType::IronRam);
	RecoveryUntil = Now + (bFollowThrough ? .48f : Practice.bTouched ? Card.HitRecovery : Card.MissRecovery);
	if (bHitWall && IsHeavy())
	{
		RecoveryUntil = Now + 1.8f;
		if (EnemyType == ERogueliteEnemyType::MoltenRam) ArmorOpenUntil = RecoveryUntil;
		const auto Style = RogueEnemySignals::Read(GetWorld());
		ARoguelitePresentation::Pulse(GetWorld(),GetActorLocation()-FVector(0,0,45),165.f,Style.Flash(Style.Counter()));
		RogueExpedition::Sound(this,TEXT("Hammer"),GetActorLocation());
	}
	ResolvePracticeContact();
	Practice.ReturnFrom = GetActorLocation();
	Practice.ReturnAt = RecoveryUntil;
	NextPreview = bFollowThrough ? RecoveryUntil : FMath::Max(RecoveryUntil + .72f,AttackStarted + Card.StartPeriod);
}

void ARogueliteEnemy::TickPracticeFlight(float Now)
{
	const FVector High(Practice.Home.X,Practice.Home.Y,FlightFloor+263.f);
	const bool bShooter = EnemyType == ERogueliteEnemyType::HoverArcher;
	if (AirPhase == EAirPhase::Warning && bShooter)
	{
		const auto* Hero = UGameplayStatics::GetPlayerCharacter(this,0);
		const FVector Target = Hero ? Hero->GetActorLocation() : SlamOrigin + FVector(0,0,24);
		const float Range = RogueEnemyV8::Attack(EnemyType).Range;
		TrackAirShot(AirOrigin + (Target-AirOrigin).GetClampedToMaxSize2D(Range),Now,GetWorld()->GetDeltaSeconds());
	}
	if (AirPhase == EAirPhase::Descent)
	{
		const float T = FMath::Clamp((Now-StrikeStarted)/.46f,0.f,1.f);
		FHitResult Block;
		SetActorLocation(FMath::Lerp(Practice.ReturnFrom,AirEndpoint,T),true,&Block);
		if (!Block.bBlockingHit && T < 1.f) return;
		ClearTelegraph();
		AirPhase = EAirPhase::Rest;
		StrikeStarted = Now;
		if (Block.bBlockingHit)
		{
			// A new obstacle also interrupts a live dive. Never evaluate
			// contact, or award a dodge, on the far side of the obstruction.
			FVector Landing;
			if (FindGround(GetActorLocation(),Landing)) SetActorLocation(Landing+FVector(0,0,79.5),true);
			AirEndpoint = GetActorLocation();
		}
		else if (!bShooter)
		{
			const auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
			if (Hero && InWarningArea(Hero->GetActorLocation()))
			{
				Practice.bInPath = true;
				Practice.bTouched = !Hero->IsInDashProtection();
			}
			ResolvePracticeContact();
		}
		// Start the complete low window at actual touchdown, even on a slow frame.
		const auto& Card = RogueEnemyV8::Attack(EnemyType);
		RecoveryUntil = Now + (bShooter || Practice.bTouched ? Card.HitRecovery : Card.MissRecovery);
		NextPreview = RecoveryUntil + (EnemyType == ERogueliteEnemyType::WindAlpha && DiveNumber%2 ? .53f : .75f);
		const auto Style = RogueEnemySignals::Read(GetWorld());
		ARoguelitePresentation::Pulse(GetWorld(),GetActorLocation()-FVector(0,0,65),75,Style.Flash(Style.Counter()));
	}
	if (AirPhase == EAirPhase::Rest && Now >= RecoveryUntil)
	{
		const float T = FMath::Clamp((Now-RecoveryUntil)/FMath::Clamp(NextPreview-RecoveryUntil,.1f,.69f),0.f,1.f);
		SetActorLocation(FMath::Lerp(AirEndpoint,High,FMath::SmoothStep(0.f,1.f,T)),true);
		if (T >= 1.f) AirPhase = EAirPhase::Cruise;
	}
}

void ARogueliteEnemy::TickPreview(float Now)
{
	if (!bPreviewSpecies || bDead) return;
	TickPracticeVolley(Now);
	UpdatePracticeSupport(Now);
	if (IsStaggered()) return;
	if (Practice.ContactAt >= 0.f)
	{
		if (EnemyType == ERogueliteEnemyType::Grunt)
		{
			const float T = FMath::Clamp((Now-StrikeStarted)/.07f,0.f,1.f);
			SetActorLocation(SlamOrigin + AttackDirection*(T*50.f),true);
		}
		if (Now < Practice.ContactAt) return;
		FinishPracticeStrike(Now);
	}
	if (bWedgeLit || (Practice.bAwaitWedge && Pattern == EPattern::None && Now >= RecoveryUntil))
	{
		if (!Mechanism.IsValid()) ShowPracticeWedge();
		return;
	}
	if (LockedWedges == 3)
	{
		if (Now < RecoveryUntil) return;
		LockedWedges = CombatCycle = 0;
		BossPhase = 1;
		Health = MaxHealth;
	}
	if (IsAirborneFoe()) TickPracticeFlight(Now);
	auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
	if (IsTelegraphing())
	{
		if (Pattern == EPattern::Seed || Pattern == EPattern::Emerge)
		{
			UpdatePatternVisuals(Now);
			if (Pattern == EPattern::Emerge && Now >= NextPulse)
			{
				RogueExpedition::Sound(this,TEXT("Ripple"),GetActorLocation());
				NextPulse = Now + .19f;
			}
		}
		else if (Hero && Pattern == EPattern::None && !IsAirborneFoe() && Now < AttackStarted+.5f*WindupDuration)
			TrackWarning(*Hero,GetWorld()->GetDeltaSeconds());
		if (Hero && !Practice.bInPath) Practice.bInPath = InWarningArea(Hero->GetActorLocation());
		if (Now >= NextPreview && IsTelegraphing()) ReleasePreview(Now);
		return;
	}
	if (bRunnerLunging)
	{
		const float Travel = FMath::Min(CommittedChargeTravel,Practice.TravelSpeed*(Now-StrikeStarted));
		const FVector Previous = GetActorLocation();
		FHitResult Stop;
		SetActorLocation(SlamOrigin + AttackDirection*Travel,true,&Stop);
		const bool bRunner = EnemyType == ERogueliteEnemyType::Runner;
		if (!bRunner || Now-StrikeStarted>=RunnerContactDelay)
			UpdatePracticeContact(Previous,GetActorLocation(),bRunner ? LightContactRadius : WindupRadius);
		if (Stop.bBlockingHit || Travel >= CommittedChargeTravel) FinishPracticeCharge(Now);
		return;
	}
	if (Pattern != EPattern::None)
	{
		const bool bChannel = Pattern == EPattern::Repair || Pattern == EPattern::Step;
		if (Pattern == EPattern::Step)
		{
			const float T = FMath::Clamp((Now-StrikeStarted)/PatternDuration,0.f,1.f);
			SetActorLocation(FMath::Lerp(SlamOrigin,PatternEnd+FVector(0,0,60),T),true);
			Practice.ReturnFrom = GetActorLocation();
		}
		else if (!bChannel)
		{
			UpdatePatternVisuals(Now);
			if (Hero) TriggerPattern(*Hero);
		}
		if (Now < PatternUntil) return;
		if (!bChannel) ResolvePracticeContact();
		if (Pattern == EPattern::Leg || Pattern == EPattern::Roll)
		{
			RecoveryUntil = Now + (Pattern == EPattern::Leg ? 1.15f : .7f);
			NextPreview = FMath::Max(NextPreview,RecoveryUntil+.72f);
		}
		ClearPattern();
	}
	if (EnemyType == ERogueliteEnemyType::WaterAmbusher && Now >= RecoveryUntil && Now < NextPreview)
	{
		bSubmerged = true;
		if (Now >= NextPulse)
		{
			const auto Style = RogueEnemySignals::Read(GetWorld());
			NextPulse = Now + (Style.bLowFlash ? .46f : .24f);
			ARoguelitePresentation::Pulse(GetWorld(),GetActorLocation()-FVector(0,0,49),78,
				Style.Flash(FLinearColor(.19f,1.24f,1.86f)),.38f);
		}
	}
	if (!IsAirborneFoe() && Practice.ReturnAt >= 0.f && Now >= Practice.ReturnAt)
	{
		if (Practice.Stop.IsValid()) Practice.Stop->SetVisibility(false,true);
		const float T = FMath::Clamp((Now-Practice.ReturnAt)/.68f,0.f,1.f);
		if (NextPreview > Practice.ReturnAt)
			SetActorLocation(FMath::Lerp(Practice.ReturnFrom,Practice.Point+FVector(0,0,60),
				FMath::SmoothStep(0.f,1.f,T)),false);
		if (T >= 1.f) Practice.ReturnAt = -1.f;
	}
	if (Now >= NextPreview && Practice.Directions.IsEmpty()) BeginPreview(Now);
}
