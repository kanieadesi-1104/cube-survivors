#include "RogueliteMVP.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

void ARogueliteEnemy::AnimateSpecies(float Now, float Windup, float Strike, float Hit)
{
	using E = ERogueliteEnemyType;
	const float T = Windup * Windup;
	const float Age = Now - StrikeStarted;
	const float Breath = FMath::Sin(Now*3.4f + GetUniqueID()*.11f);
	const bool bStun = IsStaggered();
	auto Place = [&](int32 Index, FVector Point, FRotator Rotation = FRotator::ZeroRotator)
	{
		if (Decorations.IsValidIndex(Index) && Decorations[Index])
			Decorations[Index]->SetRelativeLocationAndRotation(Point, Rotation);
	};
	auto Link = [&](int32 Index, FVector A, FVector B, float Width)
	{
		if (!Decorations.IsValidIndex(Index)) return;
		Place(Index,(A+B)*.5,(B-A).Rotation());
		Decorations[Index]->SetRelativeScale3D(FVector(FVector::Distance(A,B)*.01,Width*.01f,Width*.01f));
	};
	FVector Left = LeftFistMesh->GetRelativeLocation();
	FVector Right = RightFistMesh->GetRelativeLocation();
	if (bStun)
	{
		EnemyVisualRoot->AddLocalOffset(FVector(0,0,-11));
		EnemyVisualRoot->SetRelativeRotation(FRotator(-18.f,2*FMath::Sin(Now*23.f),-9.f));
	}
	else if (!IsAirborneFoe() && !IsTelegraphing() && !bRunnerLunging && !IsRecovering())
		EnemyVisualRoot->AddLocalOffset(FVector(0,0,Breath*1.6));
	const bool bGuarded = GetBarrier() > 0.f;
	const bool bFirm = IsCommittedHeavy() || bStaggerQueued;
	if (bGuarded || bStun || bFirm)
	{
		if (!StatusVisual)
			StatusVisual = AddModelBlock(EnemyVisualRoot, {0,0,78}, {14,14,14}, FLinearColor::White, FRotator::ZeroRotator, true);
		StatusVisual->SetVisibility(true);
		StatusVisual->SetRelativeLocationAndRotation(FVector(0,0,(IsElite() || IsGuard() ? 118 : 82) + Breath*3),
			FRotator(0,Now*(bStun ? 250.f : 60.f), bGuarded ? 45 : 0));
		StatusVisual->SetRelativeScale3D(bStun ? FVector(.36,.09,.07) : bGuarded ? FVector(.23,.18,.23) : FVector(.39,.19,.12));
		if (auto* Material = Cast<UMaterialInstanceDynamic>(StatusVisual->GetMaterial(0)))
			Material->SetVectorParameterValue(TEXT("Tint"), bGuarded ? FLinearColor(2.2f,1.47f,.21f) :
				bStun ? FLinearColor(.27f,1.93f,1.84f) : FLinearColor(2.3f,.53f,.18f));
	}
	else if (StatusVisual && StatusVisual->IsVisible()) StatusVisual->SetVisibility(false);

	if (IsAirborneFoe()) return;
	switch (EnemyType)
	{
	case E::Runner:
		Place(2,{-39,0,21+Breath*3},FRotator(-10+Breath*7,-T*17,0));
		break;
	case E::Grunt:
		BodyMesh->SetRelativeRotation(FRotator(0,-12*T+Strike*21,0));
		break;
	case E::Bulwark: case E::BannerBulwark:
	{
		const float Yaw = 31*T - Strike*58;
		const FRotator Turn(0,Yaw,0);
		ShieldMesh->SetRelativeLocationAndRotation(Turn.RotateVector({38,-28,0}),Turn);
		for (int32 N=0; N<2; ++N) Place(2+N,Turn.RotateVector({50,-28,N ? 41. : -41.}),Turn);
		Place(4,Turn.RotateVector({52,-28,0}),FRotator(0,Yaw,45));
		Place(5,Turn.RotateVector({56,-28,0}),FRotator(0,Yaw,45));
		Left = Turn.RotateVector({23,-32,0});
		break;
	}
	case E::ForgeCharger: case E::MoltenRam: case E::IronRam:
	{
		const float Gap = Now < ArmorOpenUntil && !bRunnerLunging ? 1.f : 0.f;
		for (int32 N=0; N<2; ++N)
		{
			const float Side = N ? 1.f : -1.f;
			Place(2+N, {7,Side*(38.f+Gap*23.f),10+Gap*14.f}, FRotator(0,Side*(Gap*24.f-T*8.f),Side*Gap*36.f));
		}
		if (bRunnerLunging) EnemyVisualRoot->SetRelativeRotation(FRotator(-14,0,Breath*4));
		break;
	}
	case E::Shooter: case E::TideCaster:
	{
		const float Recoil = Strike*18;
		const float Lift = 9*T;
		LauncherMesh->SetRelativeLocation(FVector(25-Recoil,34,5+Lift));
		if (EnemyType == E::Shooter)
		{
			Place(2, {62-Recoil,34,5+Lift});
			Place(3, {71-Recoil,34,5+Lift});
			Place(4, {13-Recoil,34,17+Lift});
		}
		else
		{
			for (int32 I=0; I<2; ++I)
			{
				const float S = I==0 ? -1.f : 1.f;
				Place(2+I,{40-Recoil,34+S*30,5+Lift},FRotator(0,S*(34.f+T*12),0));
			}
			for (int32 I=-1; I<=1; ++I)
				Place(5+I,{50-Recoil-9*T,34+I*12.,5+Lift},FRotator(0,I*8.f,0));
		}
		Right = {19-Recoil,34,3+Lift};
		break;
	}
	case E::RootWhip:
		for (int32 I=0; I<5; ++I)
			Place(2+I,{-20,(I-2)*15.,36+6.*(I%2)+Breath*3},FRotator(-28-T*22+Strike*47,I*11.f,(I-2)*12.f));
		break;
	case E::BellKeeper:
		Place(2,Right+FVector(0,0,4),FRotator(T*26+Strike*32,0,0));
		Place(3,Right+FVector(0,0,-14),FRotator(T*26+Strike*32,0,0));
		Place(4,Right+FVector(10*FMath::Sin(Now*19),0,-24));
		break;
	case E::SeedLobber:
		Place(2,Right+FVector(9,0,21),FRotator(45,Now*66,45));
		Decorations[2]->SetVisibility(Pattern != EPattern::Seed);
		break;
	case E::GateRoller: case E::TwinRoller:
	{
		const float Spin = bRunnerLunging ? Now*980.f : GetVelocity().SizeSquared2D() > 30 ? Now*260.f : T*42.f;
		for (int32 S=0; S<2; ++S)
			for (int32 N=0; N<8; ++N)
			{
				const FRotator Rotation(N*45.f-Spin,0,0);
				Place(2+S*8+N, FVector(0,S ? 32 : -32,-6) + Rotation.Vector()*46, Rotation);
			}
		break;
	}
	case E::MistMage: case E::DeepLantern:
	{
		const float Lift = T*27 - Strike*19;
		Place(2,{16,43,6+Lift});
		Place(3,{16,43,62+Lift},FRotator(0,45+Now*37,0));
		Place(4,{16,43,81+Lift});
		Right = {15,43,Lift};
		break;
	}
	case E::WaterAmbusher:
	{
		const float Rise = bSubmerged ? 1.f : Pattern == EPattern::Emerge && IsTelegraphing() ?
			(1.f - Windup) * (IsInTideWater() || bPreviewSpecies ? 1.f : .22f) : 0.f;
		EnemyVisualRoot->AddLocalOffset(FVector(0,0,-105.f*Rise));
		const auto Response = bSubmerged ? ECR_Ignore : ECR_Block;
		if (GetCapsuleComponent()->GetCollisionResponseToChannel(ECC_Visibility) != Response)
		{
			GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility,Response);
			HeadMesh->SetCollisionResponseToChannel(ECC_Visibility,Response);
			GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn,bSubmerged ? ECR_Overlap : ECR_Block);
		}
		break;
	}
	case E::Riveter:
		Place(2,Right + FVector(0,0,22*T));
		Place(3,Right + FVector(0,0,22*T-22));
		break;
	case E::CoreMender: case E::MasterMender:
		if (Pattern == EPattern::Repair)
		{
			Right = {45,22,18+Breath*4};
			Left = {45,-22,18-Breath*4};
		}
		break;
	case E::ChainWarden:
	{
		const float Length = IsTelegraphing() ? 38+T*62 : Age < 1.5f ? FMath::Lerp(170.f,38.f,Age/1.5f) : 38.f;
		const float Sweep = IsTelegraphing() ? -T*105.f : Age < .38f ? FMath::Lerp(-105.f,103.f,FMath::Clamp(Age/.31f,0.f,1.f)) : 27.f;
		const FVector Ball = Right + FRotator(0,Sweep,0).Vector() * Length - FVector(0,0,18-Breath*5);
		for (int32 I=0; I<6; ++I)
			Link(2+I,FMath::Lerp(Right,Ball,I/6.f),FMath::Lerp(Right,Ball,(I+1)/6.f),I%2 ? 7.f : 9.f);
		Place(8,Ball,FRotator(Now*93,Sweep,45));
		Place(9,Ball,FRotator(Now*93,Sweep,45));
		break;
	}
	case E::Guard:
	{
		const float Tilt = -T*24+Strike*82;
		const FRotator Turn(Tilt, bGuardCleave ? T*40-Strike*73 : 0, 0);
		const FVector Hammer = Right + Turn.RotateVector(FVector(0,0,38));
		Place(2,Right,Turn);
		Place(3,Hammer,Turn);
		Place(4,Hammer,Turn);
		break;
	}
	case E::Stormcaller:
		if (bRingVolley)
		{
			Left = {20,-41+T*28,-7+T*54};
			Right = {20,41-T*28,-7+T*54};
		}
		else
		{
			Left.Y -= T*29;
			Right.Y += T*29;
		}
		break;
	case E::ZeroCore:
	{
		const float Open = LockedWedges == 3 ? 1.f : bWedgeLit && LockedWedges < 2 ? 0.f : .33f + LockedWedges*.13f;
		for (int32 I=0; I<2; ++I)
		{
			const float S = I ? 1.f : -1.f;
			const int32 At = 2 + I*5;
			Place(At, {4,S*(23+Open*39),35+Breath*3},FRotator(0,S*Open*26,S*Open*12));
			Place(At+1, {28,S*(21+Open*39),37+Breath*3},FRotator(0,S*Open*26,S*Open*12));
			const FVector Joint(1, S*32, 3);
			const FVector End(16+Strike*82, S*(123-T*39), T*86+Breath*8);
			Link(At+2, Joint, End, 26.f);
			Place(At+3, End, FRotator(-T*34+Strike*39,0,0));
			Place(At+4, End+FVector(30,0,0));
			if (I) Right = End; else Left = End;
		}
		for (int32 N=0; N<3; ++N) Decorations[12+N]->SetVisibility(N >= LockedWedges);
		HeadMesh->SetRelativeRotation(FRotator(Hit*12,Now*(12.f+Open*28),45));
		break;
	}
	default: break;
	}
	LeftFistMesh->SetRelativeLocation(Left);
	RightFistMesh->SetRelativeLocation(Right);
	Link(0, {0,-29,11},Left,15.f);
	Link(1, {0,29,11},Right,15.f);
}

void ARogueliteEnemy::PreviewSpecies(ERogueliteEnemyType Type)
{
	if (Type >= ERogueliteEnemyType::Device || bDead) return;
	Configure(Type);
	bTrainingDummy = bPreviewSpecies = true;
	if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->DisableMovement();
	if (IsAirborneFoe())
	{
		AirOrigin = GetActorLocation();
		AirPhase = EAirPhase::Cruise;
		SetActorLocation(FVector(AirOrigin.X, AirOrigin.Y, FlightFloor+263.f), true);
	}
	NextPreview = GetWorld()->GetTimeSeconds() + .35f;
	SetActorTickEnabled(true);
}

void ARogueliteEnemy::TickPreview(float Now)
{
	if (IsStaggered()) return;
	if (IsAirborneFoe())
	{
		// Use the real capsule so a grounded melee attack reaches only the
		// low window. The practice actor never enters the live hit code.
		const FVector High(AirOrigin.X, AirOrigin.Y, FlightFloor+263.f);
		const bool bShooter = EnemyType == ERogueliteEnemyType::HoverArcher;
		if (AirPhase == EAirPhase::Warning && bShooter)
		{
			const float Drop = FMath::Clamp(2.f*(Now-AttackStarted)/WindupDuration - 1.f,0.f,1.f);
			SetActorLocation(High - FVector(0,0,73.f*Drop*Drop),true);
		}
		if (AirPhase == EAirPhase::Descent)
		{
			const float T = FMath::Clamp((Now-StrikeStarted)/.46f,0.f,1.f);
			SetActorLocation(FMath::Lerp(High - FVector(0,0,bShooter ? 73 : 0), AirEndpoint, T),true);
			if (T < 1.f) return;
			ClearTelegraph();
			AirPhase = EAirPhase::Rest;
			ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation()-FVector(0,0,65), 75, FLinearColor(.21f,1.48f,1.95f));
		}
		if (AirPhase == EAirPhase::Rest && Now >= RecoveryUntil)
		{
			const float T = FMath::Clamp((Now-RecoveryUntil)/.69f,0.f,1.f);
			SetActorLocation(FMath::Lerp(AirEndpoint,High,FMath::SmoothStep(0.f,1.f,T)),true);
			if (T >= 1.f) AirPhase = EAirPhase::Cruise;
		}
	}
	if (!IsTelegraphing() && (Pattern == EPattern::Roll || Pattern == EPattern::Leg))
	{
		if (Now < PatternUntil) UpdatePatternVisuals(Now);
		else ClearPattern();
	}
	if (IsTelegraphing() && Pattern == EPattern::Seed) UpdatePatternVisuals(Now);
	if (Now < NextPreview) return;
	using E = ERogueliteEnemyType;
	if (IsTelegraphing())
	{
		StrikeStarted = Now;
		if (IsAirborneFoe())
		{
			AirPhase = EAirPhase::Descent;
			if (EnemyType == E::HoverArcher)
			{
				if (ActiveTelegraph.IsValid()) ActiveTelegraph->Destroy();
				ActiveTelegraph.Reset();
				ARoguelitePresentation::Tracer(GetWorld(), GetActorLocation(),
					GroundTelegraphLocation + FVector(0,0,55), FLinearColor(1.95f,.56f,.1f), .27f);
			}
			bMeleeTelegraph = bGuardSlamTelegraph = false;
			RecoveryUntil = Now + .46f + RogueEnemyV8::Attack(EnemyType).MissRecovery;
			NextPreview = RecoveryUntil + .75f;
			return;
		}
		ClearTelegraph();
		RecoveryUntil = Now + 1.15f;
		NextPreview = RecoveryUntil + .75f;
		bMeleeTelegraph = bGuardSlamTelegraph = false;
		if (Pattern == EPattern::Roll || Pattern == EPattern::Leg)
		{
			PatternDuration = .76f;
			PatternUntil = Now + PatternDuration;
			UpdatePatternVisuals(Now);
		}
		else
		{
			if (Pattern == EPattern::Beam)
				ARoguelitePresentation::Tracer(GetWorld(), PatternStart + FVector(0,0,70),
					PatternEnd + FVector(0,0,70), FLinearColor(2.1f,.51f,.15f), .22f);
			if (Pattern == EPattern::Roots)
				for (const FVector& At : RootMarks)
					ARoguelitePresentation::Tracer(GetWorld(), At, At+FVector(0,0,110), FLinearColor(2.1f,.75f,.12f), .25f);
			ARoguelitePresentation::Pulse(GetWorld(), GroundTelegraphLocation + FVector(0,0,6), 88, FLinearColor(.18f,1.3f,1.8f));
			ClearPattern();
		}
		return;
	}
	// Run the real warning geometry and the same pose clock. Never reserve a combat
	// slot, start a hit timer, spawn a damaging device or award combat progress.
	const bool bGuard = !IsRanged() && IsGuard() && (EnemyType != E::IronRam || CombatCycle % 2);
	bGuardSlamTelegraph = bGuard;
	bMeleeTelegraph = !bGuard;
	bRingVolley = EnemyType == E::Stormcaller && CombatCycle % 2;
	bGuardCleave = bGuard && CombatCycle % 2;
	const auto& Card = RogueEnemyV8::Attack(EnemyType, !bGuard && NextCharge(), bGuardCleave || bRingVolley);
	const float Duration = WarningTime(Card.Windup);
	SideSign = CombatCycle % 2 == 0 ? 1 : -1;
	++CombatCycle;
	++DiveNumber;
	EPattern Preview = EPattern::None;
	switch (EnemyType)
	{
	case E::Riveter: Preview = EPattern::Spikes; break;
	case E::SeedLobber: Preview = EPattern::Seed; break;
	case E::WaterAmbusher: Preview = EPattern::Emerge; break;
	case E::RootWhip: Preview = EPattern::Roots; break;
	case E::BellKeeper: Preview = EPattern::Ward; break;
	case E::CoreMender: case E::MasterMender: Preview = EPattern::Repair; break;
	case E::MistMage: case E::DeepLantern: Preview = EPattern::Fog; break;
	case E::BannerBulwark: if (SideSign > 0) Preview = EPattern::Banner; break;
	case E::TwinRoller: Preview = EPattern::Roll; break;
	case E::ZeroCore: Preview = SideSign > 0 ? EPattern::Leg : EPattern::Beam; break;
	default: break;
	}
	const bool bStraight = IsRanged() && !IsAirborneFoe() && Preview == EPattern::None;
	const float Radius = bGuard ? (bGuardCleave ? 600.f : 320.f) : EnemyType == E::ChainWarden ? 310.f :
		IsShieldBearer() ? Card.Range + 15.f : EnemyType == E::Runner ? 280.f : 195.f;
	const float HalfAngle = bGuard ? (bGuardCleave ? 50.f : 180.f) : EnemyType == E::ChainWarden ? 114.f :
		IsShieldBearer() ? 105.f : EnemyType == E::Runner ? 25.f : 70.f;
	Pattern = Preview;
	StartAttackPresentation(Duration, (bStraight || IsAirborneFoe() || Preview != EPattern::None) ? 0.f : Radius, HalfAngle);
	FVector Ahead = GroundTelegraphLocation + AttackDirection * 286;
	if (IsAirborneFoe())
	{
		AirPhase = EAirPhase::Warning;
		Ahead.Z = FlightFloor + 2.5f;
		FindGround(Ahead + FVector(0,0,68), Ahead);
		GroundTelegraphLocation = Ahead;
		const bool bShooter = EnemyType == E::HoverArcher;
		FVector Land = bShooter ? Ahead - AttackDirection*111 : Ahead;
		if (bShooter) FindGround(Land + FVector(0,0,68), Land);
		AirEndpoint = Land + FVector(0,0,79.5f);
		ActiveTelegraph = ARoguelitePresentation::AirStrikeMark(GetWorld(), Ahead, AttackDirection, bShooter ? 54.f : 104.f,
			Duration + (bShooter ? 0.f : .46f), bShooter);
		if (bShooter) AddWarning(ARoguelitePresentation::AirStrikeMark(GetWorld(), Land, AttackDirection,43.f,Duration+.46f,true));
	}
	else if (Preview != EPattern::None)
	{
		PatternStart = GroundTelegraphLocation;
		PatternEnd = Preview == EPattern::Roots ? PatternStart + AttackDirection * 540 : Ahead;
		if (Preview == EPattern::Ward || Preview == EPattern::Repair || Preview == EPattern::Banner || Preview == EPattern::Fog)
		{
			// The camp has a second wooden dummy but no combat allies. Show a
			// short-lived projection so preview can never heal or obscure the camp.
			const FVector Side(-AttackDirection.Y,AttackDirection.X,0);
			PatternEnd += Side * (EnemyType == E::MasterMender ? 145.f * SideSign : 100.f);
			const FLinearColor Color = Preview == EPattern::Repair ? FLinearColor(.15f,2.f,1.3f) :
				Preview == EPattern::Fog ? FLinearColor(.25f,.65f,2.f) : FLinearColor(2.f,1.3f,.16f);
			const FVector Top = PatternEnd + FVector(0,0,108);
			ARoguelitePresentation::Tracer(GetWorld(), PatternEnd, Top, Color, Duration);
			ARoguelitePresentation::Tracer(GetWorld(), Top, Top + Side * 62.f, Color, Duration);
			ARoguelitePresentation::Tracer(GetWorld(), SlamOrigin + FVector(0,0,34), Top, Color, Duration);
			ARoguelitePresentation::Pulse(GetWorld(), PatternEnd + FVector(0,0,15), 87, Color, Duration);
		}
		BuildPatternWarning();
	}
	else if (bStraight) MakeVolleyWarning(ProjectileCount(), bRingVolley);
	NextPreview = Now + Duration;
}
