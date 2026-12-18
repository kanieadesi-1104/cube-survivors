#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteExpedition.h"
#include "RogueliteHostileProjectile.h"
#include "RoguelitePresentation.h"

#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

void ARogueliteEnemy::ShowPracticeStop()
{
	// A striped board ends the forecast just as a wall does in combat.
	// The board, like all pieces in this file, never blocks a player or a trace.
	if (!Practice.Stop.IsValid())
	{
		auto* Panel = AddModelBlock(RootComponent,FVector::ZeroVector,{20,185,54},FLinearColor(.10f,.19f,.22f));
		Panel->SetAbsolute(true,true,true);
		for (int32 I=-1; I<=1; ++I)
			AddModelBlock(Panel,{-54,I*30.,0},{8,10,75},RogueEnemySignals::Read(GetWorld()).Direction(),FRotator(0,0,22),true);
		Practice.Stop = Panel;
	}
	const float Reach = CommittedChargeTravel + GetCapsuleComponent()->GetScaledCapsuleRadius() + 10.f;
	Practice.Stop->SetWorldLocationAndRotation(GroundTelegraphLocation + AttackDirection*Reach + FVector(0,0,28),AttackDirection.Rotation());
	Practice.Stop->SetVisibility(true,true);
}

void ARogueliteEnemy::UpdatePracticeSupport(float Now)
{
	using E = ERogueliteEnemyType;
	const bool bBell = EnemyType == E::BellKeeper;
	const bool bBanner = EnemyType == E::BannerBulwark;
	const bool bDeep = EnemyType == E::DeepLantern;
	const bool bRepair = EnemyType == E::CoreMender || EnemyType == E::MasterMender;
	const bool bMist = EnemyType == E::MistMage;
	if (!bBell && !bBanner && !bDeep && !bRepair && !bMist) return;
	// Dim a remote silhouette only. Never darken the other practice target,
	// facilities, or danger markings when someone tries the lantern lesson.
	const bool bWitness = bMist && (Mechanism.IsValid() || Now < Practice.LinkUntil);
	const auto* Hero = bWitness ? UGameplayStatics::GetPlayerCharacter(this,0) : nullptr;
	const bool bDim = Hero && Mechanism.IsValid() &&
		FVector::DistSquared2D(Hero->GetActorLocation(),Mechanism->GetActorLocation()) <= FMath::Square(180.f);
	const bool bChanged = Practice.bDimmed != bDim;
	Practice.bDimmed = bDim;
	const bool bPair = (bBanner || bDeep) && Mechanism.IsValid() && Practice.NextPair >= 0.f && Now >= Practice.NextPair;
	if (bPair && !bEscortsCalled)
	{
		bEscortsCalled = true;
		RogueExpedition::Sound(this,TEXT("Pulse"),Mechanism->GetActorLocation());
	}
	if (bPair && bBanner && Now >= Practice.LinkUntil)
	{
		Practice.LinkIndex ^= 1;
		Practice.LinkUntil = Now + 2.65f;
	}
	const bool bSupport = Pattern == EPattern::Repair || Pattern == EPattern::Ward;
	const bool bChannel = (bSupport || (bBanner && bPair)) && !IsStaggered();
	const bool bWard = bBell && Now < Practice.LinkUntil;
	const bool bBoth = bPair || EnemyType == E::MasterMender;
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const FLinearColor Glow = bRepair ? Style.Repair() : Style.Ward();
	const FVector Forward = Practice.SupportAxis;
	const FVector Side(-Forward.Y,Forward.X,0);
	const FVector Base = Practice.Point + Forward*(bWitness ? -390.f : bPair ? 368.f : 254.f);
	// The two escorts stand closer to the camera than the lamp or banner.
	// Split them farther apart so neither hides the breakable silhouette.
	const float Separation = bPair ? 246.f : 146.f;
	for (int32 I=0; I<2; ++I)
	{
		auto& Weak = Practice.Allies[I];
		const bool bVisible = (bPair || bSupport || bWard || bWitness) && (bBoth || I==0);
		if (!bVisible)
		{
			if (Weak.IsValid() && Weak->IsVisible()) Weak->SetVisibility(false,true);
			continue;
		}
		if (!Weak.IsValid())
		{
			auto* Projection = AddModelBlock(RootComponent,FVector::ZeroVector,{53,63,71},FLinearColor(.15f,.23f,.29f));
			Projection->SetAbsolute(true,true,true);
			AddModelBlock(Projection,{0,0,78},{62,78,51},FLinearColor(.31f,.39f,.44f));
			AddModelBlock(Projection,{35,0,80},{11,59,13},Glow,FRotator::ZeroRotator,true);
			for (float Sign : {-1.f,1.f})
			{
				AddModelBlock(Projection,{0,Sign*65,0},{50,26,79},FLinearColor(.22f,.26f,.27f));
				AddModelBlock(Projection,{0,Sign*27,-68},{69,31,40},FLinearColor(.085f,.105f,.13f));
			}
			Weak = Projection;
		}
		const FVector Location = Base + Side*(I ? -Separation : Separation) + FVector(0,0,64);
		Weak->SetWorldLocationAndRotation(Location,Forward.Rotation());
		if (!Weak->IsVisible()) Weak->SetVisibility(true,true);
		const bool bLit = (bChannel && I==Practice.LinkIndex) || bWard;
		const FLinearColor Body = bLit ? Glow*.62f : FLinearColor(.15f,.23f,.29f);
		if (auto* Mat = Cast<UMaterialInstanceDynamic>(Weak->GetMaterial(0)))
			Mat->SetVectorParameterValue(TEXT("Tint"),bDim ? Body*.18f : Body);
		if (bWitness && bChanged)
		{
			for (int32 Part=0; Part<Weak->GetNumChildrenComponents(); ++Part)
			{
				auto* Shape = Cast<UStaticMeshComponent>(Weak->GetChildComponent(Part));
				if (!Shape) continue;
				const FLinearColor Normal = Part == 0 ? FLinearColor(.31f,.39f,.44f) : Part == 1 ? Glow :
					Part%2 == 0 ? FLinearColor(.22f,.26f,.27f) : FLinearColor(.085f,.105f,.13f);
				if (auto* Mat = Cast<UMaterialInstanceDynamic>(Shape->GetMaterial(0)))
					Mat->SetVectorParameterValue(TEXT("Tint"),bDim ? Normal*.18f : Normal);
			}
		}
	}
	if (!bChannel || !Practice.Allies[Practice.LinkIndex].IsValid())
	{
		if (LinkVisual && LinkVisual->IsVisible()) LinkVisual->SetVisibility(false);
		return;
	}
	const FVector Start = bBanner ? Mechanism->GetActorLocation()+FVector(0,0,81) : GetActorLocation()+FVector(0,0,29);
	const FVector End = Practice.Allies[Practice.LinkIndex]->GetComponentLocation()+FVector(0,0,20);
	if (!LinkVisual)
	{
		LinkVisual = AddModelBlock(RootComponent,FVector::ZeroVector,FVector(1),Glow,FRotator::ZeroRotator,true);
		LinkVisual->SetAbsolute(true,true,true);
	}
	if (auto* Mat = Cast<UMaterialInstanceDynamic>(LinkVisual->GetMaterial(0)))
		Mat->SetVectorParameterValue(TEXT("Tint"),Glow);
	LinkVisual->SetWorldLocationAndRotation((Start+End)*.5,(End-Start).Rotation());
	const float Width = (bBanner || IsTelegraphing() ? .033f : .074f) * (Style.HighContrast() ? 1.35f : 1.f);
	LinkVisual->SetWorldScale3D(FVector(FVector::Distance(Start,End)*.01,Width,Width));
	LinkVisual->SetVisibility(true);
}

void ARogueliteEnemy::ClearPracticeVolley()
{
	for (const auto& Bolt : Practice.Bolts)
		if (Bolt.IsValid()) Bolt->SetVisibility(false,true);
	Practice.Directions.Reset();
	Practice.LastTravel = 0.f;
}

void ARogueliteEnemy::StartPracticeVolley(float Now)
{
	ClearPracticeVolley();
	if (!HasMuzzleClearance(UGameplayStatics::GetPlayerCharacter(this,0))) return;
	const int32 Count = ProjectileCount();
	Practice.Muzzle = ProjectileMuzzle();
	Practice.BoltStart = Now;
	Practice.BoltSpeed = ProjectileSpeed();
	Practice.BoltReach = ProjectileTravel();
	Practice.Bolts.SetNum(FMath::Max(Count,Practice.Bolts.Num()));
	const auto Style = RogueEnemySignals::Read(GetWorld());
	Practice.BoltPigment = Style.Palette + (Style.bLowFlash ? 4 : 0);
	for (int32 I=0; I<Count; ++I)
	{
		const FVector Direction = ShotDirection.RotateAngleAxis(ProjectileAngle(I),FVector::UpVector);
		Practice.Directions.Add(Direction);
		auto& Weak = Practice.Bolts[I];
		if (!Weak.IsValid())
		{
			auto* Head = NewObject<UInstancedStaticMeshComponent>(this,NAME_None,RF_Transient);
			Head->SetupAttachment(RootComponent);
			Head->SetAbsolute(true,true,true);
			RogueBoltShape::Prepare(*Head);
			Head->RegisterComponent();
			Decorations.Add(Head);
			Weak = Head;
		}
		RogueBoltShape::Paint(*CastChecked<UInstancedStaticMeshComponent>(Weak.Get()),Style);
		Weak->SetWorldLocationAndRotation(Practice.Muzzle,Direction.Rotation());
		Weak->SetVisibility(true,true);
	}
	ARoguelitePresentation::Sound(GetWorld(),TEXT("Hit"),Practice.Muzzle,.45f);
}

void ARogueliteEnemy::TickPracticeVolley(float Now)
{
	if (Practice.Directions.IsEmpty()) return;
	const float Travel = FMath::Clamp((Now-Practice.BoltStart)*Practice.BoltSpeed,0.f,Practice.BoltReach);
	if (Travel <= Practice.LastTravel) return;
	auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PracticeBolt),false,this);
	constexpr float Radius = ARogueliteHostileProjectile::Radius;
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const int32 Pigment = Style.Palette + (Style.bLowFlash ? 4 : 0);
	const bool bRepaint = Practice.BoltPigment != Pigment;
	Practice.BoltPigment = Pigment;
	bool bMoving = false;
	for (int32 I=0; I<Practice.Directions.Num(); ++I)
	{
		auto* Bolt = Practice.Bolts[I].Get();
		if (!Bolt || !Bolt->IsVisible()) continue;
		if (bRepaint) RogueBoltShape::Paint(*CastChecked<UInstancedStaticMeshComponent>(Bolt),Style);
		const FVector Dir = Practice.Directions[I];
		const FVector From = Practice.Muzzle + Dir*Practice.LastTravel;
		const FVector To = Practice.Muzzle + Dir*Travel;
		FHitResult Impact;
		const bool bContact = GetWorld()->SweepSingleByChannel(Impact,From,To,FQuat::Identity,
			ECC_Visibility,FCollisionShape::MakeSphere(Radius),Query);
		const FVector Stop = bContact ? Impact.Location : To;
		// The defensive query reuses the weapon sweep without granting a
		// parry reward, progress, or a counterattack to take out of camp.
		const bool bCut = Hero && Hero->TryDeflectProjectile(From,Stop,Radius,true);
		if (bCut || bContact)
		{
			Bolt->SetVisibility(false,true);
			if (bCut) PracticeCounter(TEXT("已挡下飞弹，抓住射手收招反击"));
			else if (Hero && Impact.GetActor() == Hero)
			{
				Practice.bInPath = true;
				Practice.bTouched |= !Hero->IsInDashProtection();
			}
			ARoguelitePresentation::Impact(GetWorld(),Stop,-Dir);
			continue;
		}
		Bolt->SetWorldLocation(Stop);
		bMoving = true;
	}
	Practice.LastTravel = Travel;
	if (!bMoving || Travel >= Practice.BoltReach)
	{
		ClearPracticeVolley();
		ResolvePracticeContact();
	}
}
