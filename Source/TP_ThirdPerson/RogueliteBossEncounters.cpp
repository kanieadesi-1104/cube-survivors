#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RogueliteHostileProjectile.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace RogueAxis
{
	constexpr float HoldSeconds = 1.f;
	constexpr float Reach = 220.f;
	constexpr int32 PiecesPerWedge = 12;
	const FVector Offsets[] = { FVector(0, -1020, 0), FVector(0, 1020, 0), FVector(1020, 0, 0) };
	const FLinearColor Colors[] = { FLinearColor(1.65f,.88f,.14f), FLinearColor(.16f,1.18f,1.8f), FLinearColor(1.9f,.28f,.08f) };
}

int32 ARogueliteEnemy::EncounterDepth() const
{
	// The floor has a fixed challenge level, including after a checkpoint load.
	const auto* Dungeon = GetCombatDungeon();
	return Dungeon ? Dungeon->GetDepth() : RogueExpedition::Depth(this);
}

FVector ARogueliteEnemy::RoomGround() const
{
	if (const auto* Dungeon = GetCombatDungeon())
	{
		const auto& Rooms = Dungeon->GetRooms();
		const int32 Id = Dungeon->GetActiveRoomId();
		if (Rooms.IsValidIndex(Id)) return Rooms[Id].Center;
	}
	FVector Ground;
	if (FindGround(GetActorLocation(), Ground)) return Ground - FVector(0, 0, 2.5);
	return GetActorLocation() - FVector(0, 0, GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
}

void ARogueliteEnemy::CancelBossHazards()
{
	CancelCommittedAttack();
	if (!GetWorld() || GetWorld()->bIsTearingDown) return;
	if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	GetCharacterMovement()->ClearAccumulatedForces();
	for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
		if (It->GetOwner() == this) It->Destroy();
}

void ARogueliteEnemy::RegisterEscortWarning(ARoguelitePresentation* Warning)
{
	if (!IsValid(Warning) || !Warning->IsTelegraph() || Warning->GetOwner() ||
		Warning->GetWorld()!=GetWorld() || !CanSummonEscorts()) return;
	// The regular cast may finish while a pair is still arriving. Keep
	// these marks independent from its transient attack telegraphs.
	Warning->SetOwner(this);
	EscortWarnings.RemoveAll([](const auto& Mark){ return !Mark.IsValid(); });
	EscortWarnings.Add(Warning);
}

void ARogueliteEnemy::WithdrawEscorts()
{
	if (!GetWorld() || GetWorld()->bIsTearingDown || bTrainingDummy) return;
	for (auto& Weak : EscortWarnings)
		if (auto* Mark = Weak.Get(); Mark && Mark->GetOwner()==this && Mark->IsTelegraph()) Mark->Destroy();
	EscortWarnings.Reset();
	// Only a pending request owned by this actor can be withdrawn. The
	// completed part of a split deployment remains in the fight.
	if (auto* Dungeon = GetCombatDungeon(); IsValid(Dungeon) && Dungeon->EscortCaller.Get()==this &&
		Dungeon->Rooms.IsValidIndex(Dungeon->ActiveRoomId))
		Dungeon->CancelInvalidEscorts(Dungeon->Rooms[Dungeon->ActiveRoomId]);
}

void ARogueliteEnemy::RemoveEncounterEffects()
{
	if (IsGuard() && !bTrainingDummy && GetWorld() && !GetWorld()->bIsTearingDown) CancelBossHazards();
	if (WedgePlayer.IsValid()) WedgePlayer->OnDamageReceived.RemoveAll(this);
	WedgePlayer.Reset();
	ClearDevice();
	if (EnemyType==ERogueliteEnemyType::Stormcaller || EnemyType==ERogueliteEnemyType::DeepLantern)
		WithdrawEscorts();
	StopSupport();
	for (auto& Part : WedgeParts) if (IsValid(Part)) Part->DestroyComponent();
	WedgeParts.Reset();
}

bool ARogueliteEnemy::IsDamageLocked() const
{
	return EnemyType == ERogueliteEnemyType::ZeroCore && bWedgeLit && (bPreviewSpecies || LockedWedges < 2 || Health <= 1.f);
}

float ARogueliteEnemy::GetWedgeSafetyRemaining() const
{
	if (bDead || bTrainingDummy || !GetWorld() || EnemyType != ERogueliteEnemyType::ZeroCore ||
		(!bWedgeLit && LockedWedges != 3)) return 0.f;
	return FMath::Max(0.f, WedgeRestUntil - GetWorld()->GetTimeSeconds());
}

bool ARogueliteEnemy::IsArmorExposed() const
{
	if (bDead || (bTrainingDummy && !bPreviewSpecies) || !GetWorld()) return false;
	if (EnemyType == ERogueliteEnemyType::ZeroCore) return LockedWedges == 3;
	return EnemyType == ERogueliteEnemyType::MoltenRam && !bRunnerLunging && GetWorld()->GetTimeSeconds() < ArmorOpenUntil;
}

bool ARogueliteEnemy::GetWedgeTarget(FVector& OutLocation) const
{
	if (bDead || bTrainingDummy || EnemyType != ERogueliteEnemyType::ZeroCore || !bWedgeLit || LockedWedges >= 3)
		return false;
	OutLocation = WedgeCenter + RogueAxis::Offsets[LockedWedges];
	return true;
}

bool ARogueliteEnemy::IsWithinWedge() const
{
	FVector Goal;
	const auto* Hero = WedgePlayer.Get();
	return Hero && !Hero->IsDead() && GetWedgeTarget(Goal) &&
		FVector::DistSquared2D(Goal, Hero->GetActorLocation()) <= FMath::Square(RogueAxis::Reach) &&
		FMath::Abs(Hero->GetActorLocation().Z - Goal.Z) < 190.f;
}

void ARogueliteEnemy::UpdateBossHealth(float PreviousHealth)
{
	if (EnemyType == ERogueliteEnemyType::ZeroCore)
	{
		if (LockedWedges >= 3) return;
		const float Floor = LockedWedges == 2 ? 1.f : MaxHealth * (LockedWedges == 0 ? .70f : .35f);
		if (Health > Floor) return;
		Health = Floor;
		if (!bWedgeLit && PreviousHealth > Floor) OpenWedge();
		return;
	}
	if (Health <= 0.f) return;
	const bool bStone = EnemyType == ERogueliteEnemyType::Guard;
	const int32 Phase = Health <= MaxHealth * (bStone ? .35f : .30f) ? 3
		: Health <= MaxHealth * (bStone ? .70f : .65f) ? 2 : 1;
	if (Phase > BossPhase) EnterBossPhase(Phase);
}

void ARogueliteEnemy::EnterBossPhase(int32 Phase)
{
	if (Phase <= BossPhase || Phase > 3 || !IsGuard() || bDead) return;
	CancelBossHazards();
	BossPhase = Phase;
	if (EnemyType==ERogueliteEnemyType::Stormcaller) WithdrawEscorts();
	GuardAttackSequence = CombatCycle = 0;
	bEscortsCalled = false;
	bNextStep = EnemyType == ERogueliteEnemyType::Guard;
	bGuardCleave = bRingVolley = false;
	bAttackHitPlayer = bHitWall = bEscortHit = false;
	CommittedChargeTravel = 0.f;
	PatternDuration = 0.f;
	NextPulse = NextStep = LastLinkAt = 0.f;
	SideSign = Phase == 2 ? 1 : -1;
	const float Now = GetWorld()->GetTimeSeconds();
	RecoveryUntil = NextAttackTime = Now + .45f;
	StrikeStarted = -100.f;
	NextAmbient = Now + (EnemyType == ERogueliteEnemyType::Stormcaller ? .45f : 1.1f);
	NextDevice = Now + 2.45f;
	if (auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
		Hero->NotifyBossPhase(this, Phase);
	RogueExpedition::Sound(this, TEXT("BossPhase"), GetActorLocation());
	const auto Style = RogueEnemySignals::Read(GetWorld());
	ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() - FVector(0, 0, 45), 245.f, Style.Flash(Style.Ward()));
	UE_LOG(LogTemp, Display, TEXT("ENCOUNTER_PHASE type=%s phase=%d hp=%.2f"), *GetEnemyLabel(), BossPhase, Health);
}

void ARogueliteEnemy::OpenWedge()
{
	if (LockedWedges >= 3 || bDead) return;
	CancelBossHazards();
	bWedgeLit = true;
	WedgeHold = 0;
	bRequireRelease = false;
	const float Now = GetWorld()->GetTimeSeconds();
	// A running start plus a complete one-second hold fits every main-route intermission.
	WedgeRestUntil = Now + (EncounterDepth() >= 5 ? 2.35f : 4.6f);
	RecoveryUntil = NextAttackTime = WedgeRestUntil;
	const FVector Location = WedgeCenter + RogueAxis::Offsets[LockedWedges];
	RogueExpedition::Sound(this, TEXT("Wedge"), Location);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	ARoguelitePresentation::Pulse(GetWorld(), Location + FVector(0,0,8), RogueAxis::Reach,
		Style.Flash(Style.Palette == 0 ? RogueAxis::Colors[LockedWedges] : Style.Ward()), .68f);
	UE_LOG(LogTemp, Display, TEXT("ENCOUNTER_WEDGE event=lit index=%d hp=%.2f safe=%.2f"), LockedWedges + 1, Health, WedgeRestUntil - Now);
}

void ARogueliteEnemy::InterruptWedge(float Absorbed, float Lost)
{
	if ((Absorbed > 0.f || Lost > 0.f) && bWedgeLit && WedgeHold > 0.f)
	{
		WedgeHold = 0.f;
		bRequireRelease = true;
		UE_LOG(LogTemp, Display, TEXT("ENCOUNTER_WEDGE event=interrupted index=%d"), LockedWedges + 1);
	}
}

void ARogueliteEnemy::TickWedge(float Dt, bool bHeld)
{
	if (!bWedgeLit || LockedWedges >= 3 || bDead) return;
	if (!bHeld) bRequireRelease = false;
	if (!bHeld || bRequireRelease || !IsWithinWedge()) { WedgeHold = 0.f; return; }
	WedgeHold = FMath::Min(1.f, WedgeHold + Dt / RogueAxis::HoldSeconds);
	if (WedgeHold < 1.f - KINDA_SMALL_NUMBER) return;
	const FVector Point = WedgeCenter + RogueAxis::Offsets[LockedWedges];
	RogueExpedition::Sound(this, TEXT("Wedge"), Point);
	const auto Style = RogueEnemySignals::Read(GetWorld());
	ARoguelitePresentation::Pulse(GetWorld(), Point + FVector(0, 0, 10), 310.f, Style.Flash(Style.Counter()));
	++LockedWedges;
	bWedgeLit = false;
	WedgeHold = 0.f;
	UE_LOG(LogTemp, Display, TEXT("ENCOUNTER_WEDGE event=locked count=%d hp=%.2f"), LockedWedges, Health);
	if (LockedWedges < 3)
	{
		EnterBossPhase(LockedWedges + 1);
		WedgeRestUntil = GetWorld()->GetTimeSeconds() + .94f;
		NextAttackTime = RecoveryUntil = WedgeRestUntil;
		if (LockedWedges == 2) OpenWedge();
	}
	else
	{
		CancelBossHazards();
		WedgeRestUntil = GetWorld()->GetTimeSeconds() + 4.f;
		NextAttackTime = RecoveryUntil = WedgeRestUntil;
		ARoguelitePresentation::Pulse(GetWorld(), RoomGround() + FVector(0,0,14), 580.f, Style.Flash(Style.Counter()), .75f);
	}
}

void ARogueliteEnemy::BuildWedges()
{
	if (!WedgeParts.IsEmpty() || bTrainingDummy) return;
	WedgeCenter = RoomGround();
	if (GetCombatDungeon())
	{
		GetCharacterMovement()->StopMovementImmediately();
		GetCharacterMovement()->DisableMovement();
		SetActorLocation(WedgeCenter + FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2), false);
	}
	for (int32 I=0; I<3; ++I)
	{
		const FVector Base = WedgeCenter + RogueAxis::Offsets[I];
		auto Block = [&](FVector Offset, FVector Size, FLinearColor Tint, FRotator Rotation = FRotator::ZeroRotator, bool bGlow = false)
		{
			// Absolute transforms keep the devices fixed while the central weapon turns.
			auto* Part = AddModelBlock(RootComponent, FVector::ZeroVector, Size, Tint, FRotator::ZeroRotator, bGlow);
			Part->SetAbsolute(true, true, true);
			Part->SetWorldLocationAndRotation(Base + Offset, Rotation);
			WedgeParts.Add(Part);
		};
		Block({0,0,8}, {145,145,15}, {.075f,.105f,.145f}, FRotator(0,45,0));
		Block({0,0,16}, {111,111,11}, {.38f,.39f,.37f}, FRotator(0,45,0));
		Block({0,0,38}, {52,52,43}, {.12f,.19f,.26f});
		Block({0,0,81}, {40,40,41}, RogueAxis::Colors[I], FRotator(0,45,45), true);
		for (int32 N=0; N<8; ++N)
		{
			const FRotator Angle(0,N*45,0);
			Block(Angle.Vector() * (RogueAxis::Reach - 9) + FVector(0,0,5), {12,142,4}, RogueAxis::Colors[I], Angle, true);
		}
	}
}

void ARogueliteEnemy::AnimateWedges(float Now)
{
	if (WedgeParts.Num() != 3 * RogueAxis::PiecesPerWedge) return;
	const auto Style = RogueEnemySignals::Read(GetWorld());
	for (int32 I=0; I<3; ++I)
	{
		const bool bLit = bWedgeLit && LockedWedges == I;
		const bool bSet = LockedWedges > I;
		const int32 Start = I * RogueAxis::PiecesPerWedge;
		auto* Crystal = WedgeParts[Start + 3].Get();
		const FLinearColor Color = Style.Palette == 0 ? RogueAxis::Colors[I] : Style.Ward();
		if (auto* Mat = Cast<UMaterialInstanceDynamic>(Crystal->GetMaterial(0)))
		{
			Mat->SetVectorParameterValue(TEXT("Tint"),bSet ? Style.Counter() : Color);
			Mat->SetScalarParameterValue(TEXT("Opacity"),bLit ? .92f : bSet ? .45f : .22f);
		}
		Crystal->SetWorldLocationAndRotation(WedgeCenter + RogueAxis::Offsets[I] + FVector(0, 0,
			bLit ? 143 + 11 * FMath::Sin(Now*4) - 66*WedgeHold : bSet ? 65 : 88),
			FRotator(0, bLit ? Now*94 : 45, 45));
		Crystal->SetWorldScale3D(FVector(bLit ? .64f : bSet ? .36f : .19f));
		for (int32 N=0; N<8; ++N)
		{
			auto* Mark = WedgeParts[Start+4+N].Get();
			Mark->SetVisibility(bLit || bSet);
			if (bLit || bSet)
			{
				const bool bDone = bSet || N < WedgeHold*8;
				if (auto* Mat = Cast<UMaterialInstanceDynamic>(Mark->GetMaterial(0)))
				{
					Mat->SetVectorParameterValue(TEXT("Tint"),bDone ? Style.Counter() : Color);
					Mat->SetScalarParameterValue(TEXT("Opacity"),bSet ? .41f : .89f);
				}
				Mark->SetWorldScale3D(FVector(bSet ? .055f : bDone ? .36f : .13f,
					bSet ? .65f : 1.42f, bSet ? .035f : .05f));
			}
		}
	}
}

bool ARogueliteEnemy::CanSummonEscorts() const
{
	return !bDead && !bTrainingDummy && !IsActorBeingDestroyed() && (EnemyType == ERogueliteEnemyType::Stormcaller ||
		(EnemyType == ERogueliteEnemyType::DeepLantern && Mechanism.IsValid() && Mechanism->IsAlive()));
}

ARogueliteEnemy::ECoreMove ARogueliteEnemy::NextCoreMove() const
{
	// Every floor template teaches slam and sweep before introducing either
	// ranged attack. A repeated beam never advances this five-move cycle.
	using M = ECoreMove;
	if (BossPhase <= 1) return CombatCycle % 2 ? M::Sweep : M::Slam;
	int32 Layout = 0;
	if (const auto* Dungeon = GetCombatDungeon())
	{
		const auto& Rooms = Dungeon->GetRooms();
		const int32 Id = Dungeon->GetActiveRoomId();
		if (Rooms.IsValidIndex(Id)) Layout = FMath::Clamp(int32(Rooms[Id].TemplateIndex), 0, 2);
	}
	static constexpr M Second[][4] = {
		{M::Slam, M::Sweep, M::Fan, M::Beam},
		{M::Slam, M::Sweep, M::Beam, M::Fan},
		{M::Slam, M::Fan, M::Sweep, M::Beam}
	};
	static constexpr M Last[][5] = {
		{M::Slam, M::Sweep, M::Fan, M::Beam, M::Leg},
		{M::Slam, M::Sweep, M::Beam, M::Fan, M::Leg},
		{M::Slam, M::Fan, M::Sweep, M::Leg, M::Beam}
	};
	return BossPhase == 2 ? Second[Layout][CombatCycle % 4] : Last[Layout][CombatCycle % 5];
}

bool ARogueliteEnemy::ChooseBossAction(ARoguelitePlayerCharacter& Hero, float Dt)
{
	using E = ERogueliteEnemyType;
	const float Now = GetWorld()->GetTimeSeconds();
	const FVector Target = Hero.GetActorLocation();
	const FVector Here = GetActorLocation();
	const FVector Toward = (Target - Here).GetSafeNormal2D();
	const float Dist = FVector::Dist2D(Here, Target);
	if (EnemyType == E::ZeroCore)
	{
		if (Now < NextAttackTime) { RecordGate(TEXT("Cooldown"), Dt); return true; }
		const ECoreMove Move = NextCoreMove();
		if (bExtraStrike)
		{
			if (BeginPattern(EPattern::Beam, 1.03f, Target)) bExtraStrike = false;
		}
		else
		{
			if (Move == ECoreMove::Leg) BeginPattern(EPattern::Leg, 1.15f, Target, .84f);
			else if (Move == ECoreMove::Beam) BeginPattern(EPattern::Beam, 1.05f, Target);
			else if (Move == ECoreMove::Fan) BeginVolley();
			else if (Dist > (Move == ECoreMove::Sweep ? 810.f : 500.f)) BeginPattern(EPattern::Step, .98f, Target);
			else BeginGuardSlam();
			if (IsTelegraphing())
			{
				++CombatCycle;
				if (Move == ECoreMove::Beam && EncounterDepth() >= 4) bExtraStrike = true;
			}
		}
		if (!IsTelegraphing()) RecordGate(TEXT("Budget"), Dt);
		return true;
	}
	const bool bStorm = EnemyType == E::Stormcaller;
	if ((bStorm || EnemyType == E::IronRam) && BossPhase >= 2 && Now >= NextAmbient && !bFollowThrough && !bExtraStrike)
	{
		const FVector Center = RoomGround();
		if (BeginPattern(bStorm ? EPattern::Arc : EPattern::Vent, bStorm ? 1.2f : 1.1f, Center, bStorm ? 3.f : 2.4f))
			NextAmbient = Now + (bStorm ? 10.5f : 9.5f);
		else RecordGate(TEXT("Budget"), Dt);
		return true;
	}
	if (bStorm && bExtraStrike)
	{
		if (!CanHitPlayer(RogueEnemyV8::Attack(EnemyType).Range + 20.f))
		{
			RecordGate(TEXT("LOS"),Dt);
			UpdatePursuit(Hero,true,Dt);
			return true;
		}
		BeginVolley();
		if (IsTelegraphing())
		{
			// Keep the next normal fan in the original alternation.
			--GuardAttackSequence;
			bExtraStrike = false;
		}
		else RecordGate(TEXT("Budget"), Dt);
		return true;
	}
	if (bNextStep && Now >= NextStep)
	{
		const FVector Direction = bStorm ? FVector(-Toward.Y, Toward.X, 0) * (GuardAttackSequence % 2 ? 1 : -1) : Toward;
		const float Travel = bStorm ? 245.f : FMath::Clamp(Dist - 110.f, 0.f, 176.f);
		if (Travel > 45.f && HasLine(Here, Here + Direction * Travel, &Hero))
		{
			if (BeginPattern(EPattern::Step, .47f, Here + Direction * Travel, .22f))
			{
				bNextStep = false;
				NextStep = Now + .9f;
			}
			else RecordGate(TEXT("Budget"), Dt);
			return true;
		}
		bNextStep = false;
	}
	return false;
}
