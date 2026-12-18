#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "RogueliteRegionPlans.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Navigation/PathFollowingComponent.h"

namespace RogueSupport
{
	constexpr float MistRadius = 442.f;
	bool Mechanical(ERogueliteEnemyType Type)
	{
		using E = ERogueliteEnemyType;
		switch (Type)
		{
		case E::GateRoller: case E::TwinRoller: case E::ForgeCharger: case E::MoltenRam:
		case E::Riveter: case E::ChainWarden: case E::Bulwark: case E::HoverArcher:
			return true;
		default: return false;
		}
	}
	bool Eligible(const ARogueliteEnemy* Source, const ARogueliteEnemy* Ally)
	{
		if (!IsValid(Ally) || Ally == Source || !Source->IsAlive() || Source->IsStaggered() || !Ally->CanTakeCombatHit() ||
			Ally->IsTrainingDummy() || Ally->IsDevice() || Ally->IsGuard()) return false;
		using E = ERogueliteEnemyType;
		if (Source->GetEnemyType() == E::BannerBulwark) return !Ally->IsElite() && Ally->GetEnemyType() != E::Bulwark;
		if (Source->GetEnemyType() == E::BellKeeper) return Ally->GetBarrier() <= 0.f;
		return Mechanical(Ally->GetEnemyType()) && Ally->GetHealth() < Ally->GetMaxHealth();
	}
}

bool ARogueliteEnemy::IsValidSupport(const ARogueliteEnemy* Ally) const
{
	if (!RogueSupport::Eligible(this, Ally)) return false;
	const bool bBanner = EnemyType == ERogueliteEnemyType::BannerBulwark;
	const float Range = bBanner ? 1150.f : RogueEnemyV8::Attack(EnemyType).Range;
	const FVector From = GetActorLocation() + FVector(0, 0, 29);
	const FVector To = Ally->GetActorLocation() + FVector(0, 0, 24);
	return FVector::DistSquared(From, To) <= FMath::Square(Range) && HasLine(From, To, Ally);
}

bool ARogueliteEnemy::ChooseSupportTarget()
{
	const bool bRotate = EnemyType == ERogueliteEnemyType::BannerBulwark || EnemyType == ERogueliteEnemyType::MasterMender;
	ARogueliteEnemy* Chosen = nullptr;
	ARogueliteEnemy* Approach = nullptr;
	double Nearest = TNumericLimits<double>::Max();
	double Best = -1e12;
	auto Consider = [&](ARogueliteEnemy* Candidate)
	{
		if (!IsValidSupport(Candidate))
		{
			if (EnemyType != ERogueliteEnemyType::BannerBulwark && RogueSupport::Eligible(this, Candidate))
			{
				const double Distance = FVector::DistSquared2D(GetActorLocation(), Candidate->GetActorLocation());
				if (Distance < Nearest) { Nearest = Distance; Approach = Candidate; }
			}
			return;
		}
		const double RotationCost = bRotate && LastAlly.Get() == Candidate ? 10000. : 0.;
		const double Lost = Candidate->MaxHealth - Candidate->Health;
		const double Score = Lost * 20. - FVector::Dist(GetActorLocation(),Candidate->GetActorLocation()) - RotationCost;
		if (Score > Best) { Best = Score; Chosen = Candidate; }
	};
	const auto* Dungeon = GetCombatDungeon();
	if (Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId()))
	{
		const FRogueliteRoom& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
		for (const auto& Other : Room.Enemies) Consider(Other.Get());
	}
	else
		for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) Consider(*It);
	AllyTarget = Chosen;
	if (Chosen) { SupportIndex = 0; return true; }
	const float Now = GetWorld()->GetTimeSeconds();
	NextSupport = Now + .23f;
	// Supports spawned across a lane can move into sight of a wounded ally.
	// Reevaluate every 230 ms. Abandon an unreachable partner after 2.8 s
	// so that support does not hold the encounter open indefinitely.
	auto* AI = Cast<AAIController>(GetController());
	if (Approach && AI && SupportIndex < 12)
	{
		const FVector At = Approach->GetActorLocation();
		const bool bFollowing = AI->GetMoveStatus() == EPathFollowingStatus::Moving &&
			FVector::DistSquared2D(LastPathTarget, At) < FMath::Square(125.f);
		if (bFollowing || AI->MoveToActor(Approach, 105.f, false, true, true, nullptr, false) == EPathFollowingRequestResult::RequestSuccessful)
		{
			++SupportIndex;
			LastPathTarget = At;
			NextPathTime = NextAttackTime = NextSupport;
			return false;
		}
	}
	if (Approach) NextSupport = Now + 1.15f;
	SupportIndex = 0;
	return false;
}

void ARogueliteEnemy::StopSupport()
{
	AllyTarget.Reset();
	if (LinkVisual) LinkVisual->SetVisibility(false);
}

void ARogueliteEnemy::UpdateBarriers()
{
	if (!IsValidSupport(AllyTarget.Get())) { StopSupport(); return; }
	const bool bBanner = EnemyType == ERogueliteEnemyType::BannerBulwark;
	const FVector Start = bBanner && Mechanism.IsValid() ? Mechanism->GetActorLocation() + FVector(0,0,81)
		: GetActorLocation() + FVector(0,0,29);
	const FVector End = AllyTarget->GetActorLocation() + FVector(0,0,24);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const FLinearColor Color = bBanner || Pattern == EPattern::Ward ? Style.Ward() : Style.Repair();
	if (!LinkVisual)
	{
		LinkVisual = AddModelBlock(RootComponent, FVector::ZeroVector, FVector(1), Color, FRotator::ZeroRotator, true);
		LinkVisual->SetAbsolute(true, true, true);
	}
	if (auto* Material = Cast<UMaterialInstanceDynamic>(LinkVisual->GetMaterial(0)))
		Material->SetVectorParameterValue(TEXT("Tint"),Color);
	LinkVisual->SetVisibility(true);
	LinkVisual->SetWorldLocationAndRotation((Start + End) * .5, (End - Start).Rotation());
	const float Width = (bBanner ? .033f : IsTelegraphing() ? .029f : .074f) * (Style.HighContrast() ? 1.35f : 1.f);
	LinkVisual->SetWorldScale3D(FVector(FVector::Dist(Start,End)*.01, Width, Width));
}

bool ARogueliteEnemy::PlaceDevice(EDevice Kind, const FVector& Floor)
{
	if ((bTrainingDummy && !bPreviewSpecies) || bDead || Kind == EDevice::None ||
		(Kind == EDevice::PracticeWedge && !bPreviewSpecies)) return false;
	ClearDevice();
	FActorSpawnParameters Params;
	Params.Owner = this;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Devices share the enemy hit interface, but never need an AI controller.
	// Opt out before PostInitializeComponents can auto-possess the new pawn.
	Params.bDeferConstruction = true;
	const FVector Spawn = Floor + FVector(0,0,61);
	auto* Device = GetWorld()->SpawnActor<ARogueliteEnemy>(Spawn,GetActorRotation(),Params);
	if (!Device) return false;
	Device->AutoPossessAI = EAutoPossessAI::Disabled;
	Device->FinishSpawning(FTransform(GetActorRotation(),Spawn));
	if (!IsValid(Device) || Device->IsActorBeingDestroyed()) return false;
	Mechanism = Device;
	Device->ConfigureDevice(*this,Kind);
	return true;
}

void ARogueliteEnemy::ConfigureDevice(ARogueliteEnemy& Source, EDevice Kind)
{
	Configure(ERogueliteEnemyType::Device);
	DeviceKind = Kind;
	bTrainingDummy = Source.IsSpeciesPreview();
	GetCharacterMovement()->DisableMovement();
	if (auto* AI = Cast<AAIController>(GetController())) { AI->UnPossess(); AI->Destroy(); }
	// APawn::UnPossessed clears Owner. Bind the source last for both live
	// and camp devices, including an already possessed pawn being converted.
	SetOwner(&Source);
	GetCapsuleComponent()->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	GetCapsuleComponent()->SetCollisionResponseToAllChannels(ECR_Ignore);
	GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	GetCapsuleComponent()->SetGenerateOverlapEvents(false);
	GetCapsuleComponent()->SetCanEverAffectNavigation(false);
	HeadMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	for (auto& Part : VisualParts) Part->SetVisibility(false);
	Health = MaxHealth = bTrainingDummy ? 1.f : Kind == EDevice::Spikes ? 10.f : Kind == EDevice::Lamp ? 25.f : 36.f;
	const FLinearColor Metal(.12f,.16f,.19f), Brass(.73f,.43f,.12f);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const FLinearColor Glow = Kind == EDevice::Spikes ? Style.Threat() :
		Kind == EDevice::Lamp && Style.Palette == 0 ? FLinearColor(.12f,1.85f,2.1f) : Style.Ward();
	auto Part = [&](FVector At, FVector Size, FLinearColor Color, FRotator Rotation = FRotator::ZeroRotator, bool bGlow = false)
	{
		auto* Model = AddModelBlock(EnemyVisualRoot, At, Size, Color, Rotation, bGlow);
		if (bGlow) Model->ComponentTags.Add(TEXT("DeviceLight"));
		return Model;
	};
	Part({0,0,-51},{83,83,17},Metal,FRotator(0,45,0));
	Part({0,0,-41},{63,63,7},Brass);
	if (Kind == EDevice::PracticeWedge)
	{
		// A small, pointed copy of the lit platform. One to three brass
		// teeth identify it without relying on hue or sound.
		ActionVisual = Part({0,0,29},{37,37,77},Glow,FRotator(0,45,0),true);
		Part({0,0,84},{35,35,35},Glow,FRotator(45,0,45),true);
		for (int32 I=0; I<=Source.GetLockedWedges(); ++I)
			Part({0,0,-28+I*14.},{59,59,7},Brass,FRotator(0,45,0));
		for (int32 I=0; I<12; ++I)
		{
			const FRotator Angle(0,I*30.f,0);
			Part(Angle.Vector()*88 + FVector(0,0,-53),{8,40,5},Glow,Angle,true);
		}
	}
	else if (Kind == EDevice::Flag)
	{
		Part({0,0,39},{11,11,159},Brass);
		Part({0,0,121},{20,20,20},Glow,FRotator(0,45,45),true);
		Part({0,42,97},{11,92,8},Metal);
		ActionVisual = Part({0,42,57},{6,72,73},FLinearColor(.8f,.14f,.07f));
		for (int32 Sign : {-1,1})
			Part({0,43 + Sign*13.,64},{9,12,36},Glow,FRotator(0,0,Sign*29.f),true);
		HeadMesh->SetRelativeLocation({0,37,69});
		HeadMesh->SetRelativeScale3D({.23f,.82f,.78f});
		HeadMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	}
	else if (Kind == EDevice::Lamp)
	{
		Part({0,0,-10},{14,14,63},Metal);
		Part({0,0,17},{59,59,11},Brass);
		ActionVisual = Part({0,0,47},{37,37,43},Glow,FRotator(0,45,0),true);
		for (int32 X : {-1,1}) for (int32 Y : {-1,1})
			Part({X*23.,Y*23.,49},{5,5,61},Metal);
		Part({0,0,81},{61,61,8},Brass);
		Part({0,0,92},{27,27,16},Metal);
		for (int32 I=0; I<16; ++I)
		{
			const FRotator Angle(0,I*22.5f,0);
			const float Radius = bTrainingDummy ? 180.f : RogueSupport::MistRadius;
			Part(Angle.Vector()*Radius + FVector(0,0,-54), {8,bTrainingDummy ? 61. : 109.,4}, Glow, Angle, true);
		}
	}
	else
	{
		ActionVisual = Part({0,0,-5},{34,34,65},Glow,FRotator(0,45,0),true);
		for (int32 I=0; I<8; ++I)
		{
			const FRotator Angle(0,I*45.f,0);
			Part(Angle.Vector()*57 + FVector(0,0,-31),{29,12,32},Brass,FRotator(34,Angle.Yaw,0));
		}
	}
	RogueExpedition::Sound(this, TEXT("Pulse"), GetActorLocation());
}

void ARogueliteEnemy::ClearDevice()
{
	auto* Device = Mechanism.Get();
	Mechanism.Reset();
	if (IsValid(Device) && !Device->IsActorBeingDestroyed() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		Device->SetActorEnableCollision(false);
		Device->Destroy();
	}
}

void ARogueliteEnemy::UpdateDevice(float Now)
{
	auto* Source = Cast<ARogueliteEnemy>(GetOwner());
	if (!IsValid(Source) || !Source->IsAlive() || Source->Mechanism.Get() != this)
	{
		Destroy();
		return;
	}
	if (!ActionVisual) return;
	const auto Style = RogueEnemySignals::Read(GetWorld());
	const float Pulse = Style.bLowFlash ? .55f : .5f + .5f * FMath::Sin(Now * 8.f);
	const FLinearColor Glow = DeviceKind == EDevice::Spikes ? Style.Threat() :
		DeviceKind == EDevice::Lamp && Style.Palette == 0 ? FLinearColor(.12f,1.85f,2.1f) : Style.Ward();
	if (Glow != LastSignalTint)
	{
		for (const auto& Part : Decorations)
			if (Part && Part->ComponentHasTag(TEXT("DeviceLight")))
				if (auto* Material = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0)))
					Material->SetVectorParameterValue(TEXT("Tint"),Glow);
		LastSignalTint = Glow;
	}
	if (DeviceKind == EDevice::Flag)
		ActionVisual->SetRelativeRotation(FRotator(0, 6.f * FMath::Sin(Now*4.f), 0));
	else if (DeviceKind == EDevice::Spikes)
		ActionVisual->SetRelativeScale3D(FVector(.34f, .34f, .48f + .39f * Pulse));
	else
	{
		ActionVisual->SetRelativeRotation(FRotator(0, Now*63.f, 0));
		if (bTrainingDummy || Now < NextAuraTick) return;
		NextAuraTick = Now + .09f;
		const auto* Hero = UGameplayStatics::GetPlayerCharacter(this,0);
		if (!Hero || FVector::DistSquared2D(Hero->GetActorLocation(),GetActorLocation()) > FMath::Square(RogueSupport::MistRadius)) return;
		const auto* Dungeon = GetCombatDungeon();
		if (!Dungeon || !Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())) return;
		for (const auto& Other : Dungeon->GetRooms()[Dungeon->GetActiveRoomId()].Enemies)
		{
			if (!Other.IsValid() || Other.Get() == Source || Other->IsGuard() || Other->IsElite() || Other->IsTelegraphing()) continue;
			if (FVector::DistSquared2D(Other->GetActorLocation(),Hero->GetActorLocation()) > FMath::Square(590.f))
				Other->FoggedUntil = Now + .12f;
		}
	}
}

void ARogueliteEnemy::TickDeviceOwner(float Now)
{
	using E = ERogueliteEnemyType;
	if (EnemyType == E::BannerBulwark && Mechanism.IsValid())
	{
		if (IsStaggered()) { StopSupport(); return; }
		if (Now >= NextDevice)
		{
			LastAlly = AllyTarget;
			ChooseSupportTarget();
			NextDevice = Now + (AllyTarget.IsValid() ? 2.65f : .32f);
		}
		UpdateBarriers();
	}
	if (CanSummonEscorts() && !bEscortsCalled && !IsStaggered() && Now >= NextDevice)
	{
		if (auto* Dungeon = GetCombatDungeon())
		{
			bEscortsCalled = Dungeon->SpawnEscortPair(this);
			if (bEscortsCalled) RogueExpedition::Sound(this, TEXT("Pulse"), GetActorLocation());
		}
		NextDevice = Now + .42f;
	}
}

bool ARogueliteEnemy::IsInTideWater() const
{
	const auto* Dungeon = GetCombatDungeon();
	if (!Dungeon || Dungeon->GetFloorNumber() != 2 || !Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())) return false;
	const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
	const FVector Here = GetActorLocation() - Room.Center;
	const double X = FMath::Abs(Here.X), Y = FMath::Abs(Here.Y);
	const double W = Room.HalfExtent.X, H = Room.HalfExtent.Y;
	if (Here.Z >= 108. || X > W * .815 || Y < H * .149 || Y > H * .699) return false;
	if (X <= W * .8 && (Y <= 250. || (Room.Type == ERogueliteRoomType::Combat && !Room.bElite &&
		Room.TemplateIndex == 3 && FMath::Abs(Y - H * .46) <= 173.))) return false;
	// Even the low toes of a ramp are dry. Height alone cannot distinguish
	// these from the adjacent shallows.
	for (const auto& Deck : RogueRegion::Features(2, Room))
	{
		if (Deck.Type != RogueRegion::EFeature::Quay && Deck.Type != RogueRegion::EFeature::Dam) continue;
		const FVector Offset = Here - Deck.Base;
		if (FMath::Abs(Offset.X) <= Deck.Size.X * .5 + Deck.Ramp && FMath::Abs(Offset.Y) <= Deck.Size.Y * .5) return false;
	}
	return true;
}

void ARogueliteEnemy::TickSpecials(ARoguelitePlayerCharacter& Hero, float Dt)
{
	using E = ERogueliteEnemyType;
	const float Now = GetWorld()->GetTimeSeconds();
	if (EnemyType == E::ZeroCore)
	{
		TickWedge(Dt, RogueExpedition::IsHoldingInteract(this));
		AnimateWedges(Now);
	}
	if (EnemyType == E::WaterAmbusher)
	{
		const bool bInWater = IsInTideWater();
		if (bSubmerged && !bInWater)
		{
			// Breaking the waterline leaves a guaranteed counterattack window,
			// including when the target immediately steps back into the shallows.
			RecoveryUntil = FMath::Max(RecoveryUntil, Now + 1.05f);
			NextAttackTime = FMath::Max(NextAttackTime, RecoveryUntil);
			RogueExpedition::Sound(this,TEXT("Ripple"), GetActorLocation());
		}
		const bool bCanHide = !IsStaggered() && !IsTelegraphing() && Now >= RecoveryUntil && bInWater;
		bSubmerged = bCanHide && FMath::Fmod(Now - AlertUntil, 3.15f) < 1.92f;
		if (bSubmerged && Now >= NextPulse)
		{
			const auto Style = RogueEnemySignals::Read(GetWorld());
			NextPulse = Now + (Style.bLowFlash ? .46f : .24f);
			ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() - FVector(0,0,49), 78,
				Style.bLowFlash ? FLinearColor(.19f,1.24f,1.86f,.57f) : FLinearColor(.19f,1.24f,1.86f), .38f);
		}
		if (Pattern == EPattern::Emerge && Now >= NextPulse)
		{
			NextPulse = Now + .19f;
			RogueExpedition::Sound(this,TEXT("Ripple"), GetActorLocation());
		}
	}
	if (EnemyType == E::BannerBulwark || EnemyType == E::DeepLantern || EnemyType == E::Stormcaller)
		TickDeviceOwner(Now);
	if (Pattern == EPattern::None) return;
	if (Pattern == EPattern::Ward || Pattern == EPattern::Repair)
	{
		if (!IsValidSupport(AllyTarget.Get()))
		{
			CancelCommittedAttack();
			NextSupport = Now + .28f;
			return;
		}
		UpdateBarriers();
		if (!IsTelegraphing() && Pattern == EPattern::Repair)
		{
			// Clip the final tick to the end of the channel, including during a slow frame.
			const float HealingTime = FMath::Clamp(FMath::Min(Now, PatternUntil) - FMath::Max(Now-Dt, StrikeStarted), 0.f, Dt);
			AllyTarget->Health = FMath::Min(AllyTarget->MaxHealth, AllyTarget->Health + HealingTime * (IsElite() ? 13.f : 9.f));
			if (Now >= PatternUntil || AllyTarget->Health >= AllyTarget->MaxHealth)
			{
				StopSupport();
				ClearPattern();
			}
		}
		return;
	}
	// Stationary jets have no final sweep. An expired lane must not
	// damage someone who entered during the first frame after cooldown.
	if (!IsTelegraphing() && Now >= PatternUntil && (Pattern == EPattern::Arc || Pattern == EPattern::Vent))
	{
		ClearPattern();
		return;
	}
	UpdatePatternVisuals(Now);
	if (IsTelegraphing() || Pattern == EPattern::None) return;
	if (Pattern == EPattern::Leg || Pattern == EPattern::Roll || Pattern == EPattern::Arc || Pattern == EPattern::Vent)
		TriggerPattern(Hero);
	if (Now >= PatternUntil) ClearPattern();
}
