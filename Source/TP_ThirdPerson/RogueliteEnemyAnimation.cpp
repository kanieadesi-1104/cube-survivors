#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

bool ARogueliteEnemy::HasCounterOpening() const
{
	if (bDead || bSubmerged || (bTrainingDummy && !bPreviewSpecies) || IsDamageLocked() ||
		HasVisibleWarning() || bRunnerLunging || IsCommittedHeavy() || HasActiveHazard()) return false;
	if (IsAirborneFoe())
	{
		// A staggered flier enters Rest before actually reaching sword height.
		if (!IsInAirRecovery() || GetRecoveryRemaining() <= 0.f ||
			GetActorLocation().Z > FlightMarker->GetComponentLocation().Z + 116.f) return false;
	}
	else if (!IsRecovering() && !IsStaggered() &&
		!(EnemyType == ERogueliteEnemyType::MoltenRam && IsArmorExposed())) return false;
	return CanTakeCombatHit();
}

void ARogueliteEnemy::AnimateSpecies(float Now, float DeltaSeconds, float Windup, float Strike, float Hit, bool bCounter)
{
	const auto Style = RogueEnemySignals::Read(GetWorld());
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
			Material->SetVectorParameterValue(TEXT("Tint"), bGuarded ? Style.Ward() : bStun ? Style.Counter() : Style.Threat());
	}
	else if (StatusVisual && StatusVisual->IsVisible()) StatusVisual->SetVisibility(false);

	// A split pair of cool fins opens above the shoulders only after release.
	// Orient them towards the camera; leave the actual weapon and facing alone.
	if (bCounter)
	{
		if (CounterFins.IsEmpty())
			for (int32 I=0; I<2; ++I)
				CounterFins.Add(AddModelBlock(EnemyVisualRoot,FVector::ZeroVector,{10,32,8},Style.Counter(),FRotator::ZeroRotator,true));
		const auto* PC = GetWorld()->GetFirstPlayerController();
		const float Yaw = PC && PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraRotation().Yaw - GetActorRotation().Yaw : 0.f;
		const FRotator Facing(0,Yaw,0);
		// The health bar starts just above the real head. Place the sign below
		// that line and outside the silhouette, including on the low perch.
		const float Lift = IsGuard() ? 79.f : IsAirborneFoe() ? 22.f : 40.f;
		const float Reach = IsGuard() ? 79.f : IsAirborneFoe() || IsElite() ? 57.f : 47.f;
		const float Fold = 1.f - FMath::SmoothStep(0.f,.19f,GetRecoveryRemaining());
		for (int32 I=0; I<2; ++I)
		{
			const float S = I ? 1.f : -1.f;
			auto* Fin = CounterFins[I].Get();
			Fin->SetVisibility(true);
			Fin->SetRelativeLocationAndRotation(Facing.RotateVector({-18.f,S*(Reach-8.f*Fold),Lift-9.f*Fold}),
				FRotator(0,Yaw,-S*(34.f+25.f*Fold)));
			if (auto* Material = Cast<UMaterialInstanceDynamic>(Fin->GetMaterial(0)))
			{
				Material->SetVectorParameterValue(TEXT("Tint"),Style.Counter());
				Material->SetScalarParameterValue(TEXT("Opacity"),Style.bLowFlash ? .65f : .91f);
			}
		}
	}
	else for (auto& Fin : CounterFins) if (Fin->IsVisible()) Fin->SetVisibility(false);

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
		const float TimeLeft = ArmorOpenUntil-Now;
		const float Gap = IsArmorExposed() ? FMath::SmoothStep(0.f,.13f,FMath::Min(TimeLeft,1.8f-TimeLeft)) : 0.f;
		for (int32 N=0; N<2; ++N)
		{
			const float Side = N ? 1.f : -1.f;
			Place(2+N, {7,Side*(38.f+Gap*23.f),10+Gap*14.f}, FRotator(0,Side*(Gap*24.f-T*8.f),Side*Gap*36.f));
		}
		if (bRunnerLunging) EnemyVisualRoot->SetRelativeRotation(FRotator(-14,0,Breath*4));
		const bool bSweep = EnemyType==E::IronRam && bGuardCleave;
		const float Turn = bSweep ? 43.f*T-56.f*Strike : 0.f;
		const float Pitch = bSweep ? 13.f - 15.f*T : 12.f - 18.f*T;
		for (int32 N=0; N<2; ++N)
		{
			const float S = N ? 1.f : -1.f;
			const FRotator Yaw(0,Turn,0);
			const FVector Base = Yaw.RotateVector({41+12*T,S*28.,21-(bSweep ? 0.f : 18.f*T)});
			Place(4+N*3,Base,FRotator(Pitch,Turn+S*8.f,0));
		}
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
		const float ContactAge = HasVisibleWarning() && !IsTelegraphing() ? FMath::Min(Age,.07f) : Age;
		const float Reach = FMath::SmoothStep(0.f,.07f,ContactAge);
		const float Pull = FMath::SmoothStep(.18f,1.5f,ContactAge);
		const float Length = IsTelegraphing() ? 38+T*62 : FMath::Lerp(FMath::Lerp(100.f,202.f,Reach),38.f,Pull);
		const float Sweep = IsTelegraphing() ? -T*105.f : -105.f + 105.f*Reach +
			103.f*FMath::SmoothStep(.07f,.20f,ContactAge) - 76.f*FMath::SmoothStep(.20f,.65f,ContactAge);
		const FVector Ball = Right + FRotator(0,Sweep,0).Vector() * Length - FVector(0,0,18-Breath*5);
		for (int32 I=0; I<6; ++I)
			Link(2+I,FMath::Lerp(Right,Ball,I/6.f),FMath::Lerp(Right,Ball,(I+1)/6.f),I%2 ? 7.f : 9.f);
		Place(8,Ball,FRotator(Now*93,Sweep,45));
		Place(9,Ball,FRotator(Now*93,Sweep,45));
		break;
	}
	case E::Guard:
	{
		// The shaft's local +Z goes forward at negative pitch. Keep the
		// raised hammer on the outside of a sweep and above a ground slam.
		if (bGuardCleave)
		{
			Right += FVector(18.f*Strike,24.f*T-65.f*Strike,-42.f*T+29.f*Strike);
			Left += FVector(-14.f*T,-11.f*Strike,-52.f*T);
		}
		else if (Pattern!=EPattern::Step)
			Right += FVector(21.f*Strike,0,18.f*T-19.f*Strike);
		const float Tilt = bGuardCleave ? -57.f*T-82.f*Strike : 24.f*T-104.f*Strike;
		const FRotator Turn(Tilt,bGuardCleave ? T*58.f-Strike*54.f : 0.f,0);
		const FVector Hammer = Right + Turn.RotateVector(FVector(0,0,38));
		Place(2,Right,Turn);
		Place(3,Hammer,Turn);
		Place(4,Hammer,Turn);
		break;
	}
	case E::Stormcaller:
		if (Pattern == EPattern::Arc)
		{
			const float Raise = IsTelegraphing() ? T : 1.f-FMath::SmoothStep(0.f,.47f,Age);
			Left = {16,-41-Raise*21,Raise*88-7};
			Right = {16,41+Raise*21,Raise*88-7};
		}
		else if (bRingVolley)
		{
			Left = {20,-41+T*28-Strike*34,-7+T*54+Strike*21};
			Right = {20,41-T*28+Strike*34,-7+T*54+Strike*21};
		}
		else
		{
			Left.Y -= T*29;
			Right.Y += T*29;
		}
		break;
	case E::ZeroCore:
	{
		const bool bLocked = IsDamageLocked();
		const bool bExposed = IsArmorExposed();
		const float Gap = bLocked ? 0.f : bExposed ? 1.f : .34f + LockedWedges*.13f;
		CoreOpening = FMath::FInterpConstantTo(CoreOpening,Gap,DeltaSeconds,bLocked ? 4.8f : 3.8f);
		CoreSeals = FMath::FInterpConstantTo(CoreSeals,float(LockedWedges),DeltaSeconds,4.2f);
		CoreSpin = FMath::Fmod(CoreSpin + DeltaSeconds*(bLocked ? 0.f : bExposed ? 114.f : 31.f),360.f);
		const float Open = FMath::SmoothStep(0.f,1.f,CoreOpening);
		const FLinearColor Lamp = bLocked ? Style.Ward() : bExposed ? Style.Counter() : FLinearColor(1.9f,.64f,.08f);
		auto Tint = [&](int32 Index, const FLinearColor& Color)
		{
			if (auto* Material = Cast<UMaterialInstanceDynamic>(Decorations[Index]->GetMaterial(0)))
				Material->SetVectorParameterValue(TEXT("Tint"),Color);
		};
		for (int32 I=0; I<2; ++I)
		{
			const float S = I ? 1.f : -1.f;
			const int32 At = 2 + I*5;
			const FRotator Swing(0,S*Open*26,S*Open*12);
			const FVector Plate(4,S*(15.5f+Open*47.f),37+Breath*2+Open*4);
			Place(At,Plate,Swing);
			Place(At+1,Plate+Swing.RotateVector({24,S*7.f,0}),Swing);
			Place(17+I,Plate+Swing.RotateVector({28,-S*9.f,0}),Swing);
			Tint(17+I,Lamp);
			const FVector Joint(1, S*32, 3);
			FVector End(16+Strike*82, S*(123-T*39), T*86+Breath*8-Strike*21);
			FRotator Fist(-T*34+Strike*39,0,0);
			if (Pattern == EPattern::Beam)
			{
				// Two parallel emitters close around the aimed beam.
				End = {16+T*85,S*(123-T*95),T*19+Breath*5};
				Fist = FRotator(0,-S*T*12,0);
			}
			else if (Pattern == EPattern::Leg)
			{
				// Lift the arms clear of the separately animated piston.
				const float Lift = IsTelegraphing() ? T : 1.f-FMath::SmoothStep(.26f,.84f,Age);
				End = {16-Lift*28,S*(123+Lift*18),Lift*76+Breath*5};
				Fist = FRotator(Lift*51,S*Lift*24,0);
			}
			else if (bGuardCleave)
			{
				// One arm swings across the fan. The other stays raised.
				if (I)
				{
					End = {16+Strike*120,123+T*27-Strike*201,27*T+8*Strike+Breath*6};
					Fist = FRotator(0,45*T-46*Strike,0);
				}
				else
				{
					End = {16-39*T,-123-16*Strike,63*T+49*Strike+Breath*6};
					Fist = FRotator(29*T,-27*T,0);
				}
			}
			else if (bMeleeTelegraph && Pattern == EPattern::None)
			{
				End = {16+T*41,S*(123+T*24),17*T+Breath*7};
				Fist = FRotator(0,S*28*T,0);
			}
			Link(At+2, Joint, End, 26.f);
			Place(At+3,End,Fist);
			Place(At+4,End+Fist.RotateVector({30,0,0}),Fist);
			Tint(At+4,HasVisibleWarning() || HasActiveHazard() ? Style.Threat() : Lamp);
			if (I) Right = End; else Left = End;
		}
		for (int32 N=0; N<3; ++N)
		{
			const float Sealed = FMath::SmoothStep(0.f,1.f,CoreSeals-N);
			Decorations[12+N]->SetVisibility(Sealed < 1.f);
			Place(12+N,{11,(N-1)*19.,88.f-27.f*Sealed},FRotator(0,45+Sealed*90,0));
			Decorations[12+N]->SetRelativeScale3D(FVector(.17,.13,.29)*(1.f-.92f*Sealed));
		}
		// Darkness follows the actual HP lock, including the final one-HP stop.
		// Physical shutters may still be travelling when the light changes.
		Decorations[19]->SetVisibility(!bLocked);
		Tint(19,Lamp);
		Place(19,{0,0,37},FRotator(0,CoreSpin,45));
		Decorations[19]->SetRelativeScale3D(FVector(bExposed ? .54f : .43f));
		for (int32 N=0; N<4; ++N)
		{
			const FRotator Rotation(0,0,N*90.f-CoreSpin*.5f);
			Place(20+N,FVector(0,0,37)+Rotation.RotateVector({0,0,29.f+7.f*Open}),Rotation);
		}
		HeadMesh->SetRelativeRotation(FRotator(Hit*12,CoreSpin,45));
		break;
	}
	default: break;
	}
	LeftFistMesh->SetRelativeLocation(Left);
	RightFistMesh->SetRelativeLocation(Right);
	Link(0, {0,-29,11},Left,15.f);
	Link(1, {0,29,11},Right,15.f);
}

void ARogueliteEnemy::AnimateCoreShutdown(float Fraction)
{
	if (!Decorations.IsValidIndex(23)) return;
	// Keep the mechanical collapse inside the existing death presentation.
	// No additional attack, actor, timer or victory callback is scheduled.
	LeftFistMesh->SetVisibility(false);
	RightFistMesh->SetVisibility(false);
	const float Power = 1.f-FMath::SmoothStep(0.f,.36f,Fraction);
	const float Slump = FMath::SmoothStep(0.f,.68f,Fraction);
	const float Sink = FMath::SmoothStep(.43f,1.f,Fraction);
	EnemyVisualRoot->SetRelativeLocation(VisualBaseLocation-FVector(0,0,28.f*Slump+118.f*Sink));
	EnemyVisualRoot->SetRelativeRotation(FRotator(-5.f*Slump,0,0));
	EnemyVisualRoot->SetRelativeScale3D(VisualBaseScale*FVector(1-.24f*Sink,1-.24f*Sink,1-.85f*Sink));
	for (int32 I : {6,11,16,17,18,19})
	{
		auto* Lamp = Decorations[I].Get();
		Lamp->SetVisibility(Power>.005f);
		if (auto* Mat = Cast<UMaterialInstanceDynamic>(Lamp->GetMaterial(0)))
			Mat->SetScalarParameterValue(TEXT("Opacity"),.88f*Power);
	}
	for (int32 I=12; I<=14; ++I) Decorations[I]->SetVisibility(false);
	if (auto* Material = Cast<UMaterialInstanceDynamic>(HeadMesh->GetMaterial(0)))
		Material->SetVectorParameterValue(TEXT("Tint"),FMath::Lerp(FLinearColor(.024f,.031f,.037f),LastSignalTint,Power));
	HeadMesh->SetRelativeRotation(FRotator(-35.f*Slump,CoreSpin,45));
	HeadMesh->SetRelativeLocation(FVector(0,0,37-24*Slump));
	Decorations[19]->SetRelativeLocation(HeadMesh->GetRelativeLocation());
	for (int32 I=0; I<2; ++I)
	{
		const float S = I ? 1.f : -1.f;
		const int32 At = 2+I*5;
		const float Spread = FMath::SmoothStep(0.f,1.f,CoreOpening);
		const FVector Plate(4,S*(15.5f+Spread*47.f+Slump*16.f),37+Spread*4-42*Slump);
		const FRotator Swing(-Slump*30,S*Spread*26,S*(Spread*12+Slump*47));
		Decorations[At]->SetRelativeLocationAndRotation(Plate,Swing);
		Decorations[At+1]->SetRelativeLocationAndRotation(Plate+Swing.RotateVector({24,S*7.f,0}),Swing);
		Decorations[17+I]->SetRelativeLocationAndRotation(Plate+Swing.RotateVector({28,-S*9.f,0}),Swing);
		const FVector Joint(1,S*32,3);
		const FVector Rest(31,S*110,-38);
		const FVector Fist = FMath::Lerp((I ? RightFistMesh : LeftFistMesh)->GetRelativeLocation(),Rest,Slump);
		const FRotator Fall(-Slump*41,0,S*Slump*17);
		Decorations[At+3]->SetRelativeLocationAndRotation(Fist,Fall);
		Decorations[At+4]->SetRelativeLocationAndRotation(Fist+Fall.RotateVector({30,0,0}),Fall);
		for (int32 K : {I,At+2})
		{
			const float Width = K==I ? .15f : .26f;
			Decorations[K]->SetRelativeLocationAndRotation((Joint+Fist)*.5,(Fist-Joint).Rotation());
			Decorations[K]->SetRelativeScale3D({FVector::Dist(Joint,Fist)*.01,Width,Width});
		}
	}
	for (int32 N=0; N<4; ++N)
	{
		const FRotator Rotation(0,0,N*90.f-CoreSpin*.5f-14.f*Slump);
		const FVector At = HeadMesh->GetRelativeLocation()+Rotation.RotateVector({0,0,36.f-9.f*Slump});
		Decorations[20+N]->SetRelativeLocationAndRotation(At,Rotation);
	}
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
	const auto Style = RogueEnemySignals::Read(GetWorld());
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
			ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation()-FVector(0,0,65), 75, Style.Flash(Style.Counter()));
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
					GroundTelegraphLocation + FVector(0,0,55), Style.Flash(Style.Threat()), .27f);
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
					PatternEnd + FVector(0,0,70), Style.Flash(Style.Threat()), .22f);
			if (Pattern == EPattern::Roots)
				for (const FVector& At : RootMarks)
					ARoguelitePresentation::Tracer(GetWorld(), At, At+FVector(0,0,110), Style.Flash(Style.Threat()), .25f);
			ARoguelitePresentation::Pulse(GetWorld(), GroundTelegraphLocation + FVector(0,0,6), 88, Style.Flash(Style.Counter()));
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
		SetPrimaryWarning(ARoguelitePresentation::AirStrikeMark(GetWorld(), Ahead, AttackDirection, bShooter ? 54.f : 104.f,
			Duration + (bShooter ? 0.f : .46f), bShooter));
		if (bShooter) AddWarning(ARoguelitePresentation::Telegraph(GetWorld(), Land, AttackDirection,43.f,180,
			Duration+.46f,RogueEnemySignals::EMarker::Perch));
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
			const FLinearColor Color = Preview == EPattern::Repair ? Style.Repair() : Style.Ward();
			const FVector Top = PatternEnd + FVector(0,0,108);
			ARoguelitePresentation::Tracer(GetWorld(), PatternEnd, Top, Color, Duration);
			ARoguelitePresentation::Tracer(GetWorld(), Top, Top + Side * 62.f, Color, Duration);
			ARoguelitePresentation::Tracer(GetWorld(), SlamOrigin + FVector(0,0,34), Top, Color, Duration);
			ARoguelitePresentation::Pulse(GetWorld(), PatternEnd + FVector(0,0,15), 87, Style.Flash(Color), Duration);
		}
		BuildPatternWarning();
	}
	else if (bStraight) MakeVolleyWarning(ProjectileCount(), bRingVolley);
	NextPreview = Now + Duration;
}
