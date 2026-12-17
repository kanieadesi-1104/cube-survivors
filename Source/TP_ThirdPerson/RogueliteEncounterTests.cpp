#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEncounterTest, "Roguelite.Encounters.BattleRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEncounterTest::RunTest(const FString&)
{
	using E = ERogueliteEnemyType;
	using P = ARogueliteEnemy::EPattern;
	using D = ARogueliteEnemy::EDevice;
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) { Fixture.ForwardErrorMessages(this); return false; }
	UWorld* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = ARogueliteGameMode::StaticClass();
	World->SetGameMode(FURL());
	auto* Mode = World->GetAuthGameMode<ARogueliteGameMode>();
	auto* Dungeon = World->SpawnActor<ARogueliteDungeon>();
	auto* Hero = World->SpawnActor<ARoguelitePlayerCharacter>(FVector(0,0,96), FRotator::ZeroRotator);
	auto* PC = World->SpawnActor<APlayerController>();
	if (!Mode || !Dungeon || !Hero || !PC) { AddError(TEXT("Missing encounter fixture actor")); return false; }
	World->AddController(PC);
	PC->Possess(Hero);
	Mode->bDungeonMode = true;
	Mode->Dungeon = Dungeon;
	Dungeon->Mode = Mode;
	Dungeon->Rooms.SetNum(1);
	Dungeon->ActiveRoomId = 0;
	Dungeon->FloorNumber = 3;
	auto& Room = Dungeon->Rooms[0];
	Room.Id = 0;
	Room.State = ERogueliteRoomState::Combat;
	Room.WaveNumber = 3;
	Room.WaveCount = 3;
	Room.Center = FVector::ZeroVector;
	Room.HalfExtent = FVector2D(2100,2100);
	TGuardValue<uint64> RestoreFrame(GFrameCounter, GFrameCounter);
	auto Advance = [&](float Duration)
	{
		while (Duration > KINDA_SMALL_NUMBER)
		{
			const float Delta = FMath::Min(Duration,1.f/60.f);
			++GFrameCounter;
			World->TimeSeconds += Delta;
			World->DeltaTimeSeconds = Delta;
			World->GetTimerManager().Tick(Delta);
			Duration -= Delta;
		}
	};
	auto Box = [&](FVector Center, FVector Extent)
	{
		auto* Geometry = World->SpawnActor<AActor>();
		auto* Shape = NewObject<UBoxComponent>(Geometry);
		Geometry->SetRootComponent(Shape);
		Geometry->AddInstanceComponent(Shape);
		Shape->InitBoxExtent(Extent);
		Shape->SetCollisionProfileName(TEXT("BlockAll"));
		Shape->SetCollisionObjectType(ECC_WorldStatic);
		Shape->RegisterComponent();
		Geometry->SetActorLocation(Center);
		return Geometry;
	};
	Box({0,0,-50},{2400,2400,50});
	auto Spawn = [&](E Type, FVector At)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		auto* Enemy = World->SpawnActor<ARogueliteEnemy>(At,FRotator::ZeroRotator,Params);
		if (!Enemy) return static_cast<ARogueliteEnemy*>(nullptr);
		Enemy->Configure(Type);
		Room.Enemies.Add(Enemy);
		return Enemy;
	};
	auto Reset = [&]()
	{
		for (const auto& Weak : Room.Enemies)
			if (auto* Foe = Weak.Get())
			{
				Foe->CancelCommittedAttack();
				Foe->RemoveEncounterEffects();
				Foe->Destroy();
			}
		Room.Enemies.Reset();
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It) It->Destroy();
		Dungeon->AttackQueue.Reset();
		Dungeon->AttackReservations.Reset();
		Dungeon->LastAttackRelease = -100.;
		Advance(.25f);
	};
	auto* Dummy = Spawn(E::Grunt,{-520,0,64});
	if (!Dummy) { AddError(TEXT("Could not spawn practice fixture")); return false; }
	TSet<FString> Names;
	int32 Common=0, Elites=0, Bosses=0;
	for (int32 I=0; I<int32(E::Device); ++I)
	{
		const E Type = E(I);
		Dummy->PreviewSpecies(Type);
		const FString Name = ARogueliteEnemy::SpeciesName(Type);
		Names.Add(Name);
		Dummy->TickPreview(Dummy->NextPreview);
		TestTrue(Name + TEXT(" has a no-damage readable rehearsal"), Dummy->IsTrainingDummy() && Dummy->IsTelegraphing()
			&& !Dummy->bAttackReserved && !Dummy->GetAttackWarning().IsEmpty() && !ARogueliteEnemy::SpeciesCounter(Type).IsEmpty());
		TestTrue(Name + TEXT(" does not spawn real devices or consume attack points"), !Dummy->Mechanism.IsValid() && Dungeon->AttackReservations.IsEmpty());
		Dummy->UpdateVisuals(.02f);
		Dummy->TickPreview(Dummy->NextPreview);
		TestFalse(Name + TEXT(" rehearsal exits windup"), Dummy->IsTelegraphing());
		if (Type == E::TwinRoller || Type == E::ZeroCore)
		{
			TestTrue(Name + TEXT(" shows a complete moving mechanism"),
				Dummy->ActionVisual && Dummy->ActionVisual->IsVisible() && Dummy->ActionVisual->GetNumChildrenComponents() >= 8);
			Dummy->TickPreview(Dummy->StrikeStarted + .4f);
			TestTrue(Name + TEXT(" traverses the lane without creating a real threat"),
				Dummy->ActionVisual && FVector::Dist2D(Dummy->PatternStart,Dummy->ActionVisual->GetComponentLocation()) > 180.f &&
				!Dummy->IsPlayerThreatened(Hero->GetActorLocation()));
			Dummy->TickPreview(Dummy->StrikeStarted + .8f);
			TestTrue(Name + TEXT(" retracts every moving piece after the rehearsal"),
				Dummy->Pattern == P::None && Dummy->ActionVisual && !Dummy->ActionVisual->IsVisible() &&
				Dummy->ActionVisual->GetNumChildrenComponents() && !Dummy->ActionVisual->GetChildComponent(0)->IsVisible());
		}
		if (Dummy->IsGuard()) ++Bosses;
		else if (Dummy->IsElite()) ++Elites;
		else ++Common;
	}
	TestTrue(TEXT("Exactly 18 common, six elite and four bosses have distinct names"),
		Common==18 && Elites==6 && Bosses==4 && Names.Num()==28);
	Dummy->ConfigureTrainingDummy();
	TestTrue(TEXT("A practice target can be returned to its passive state"),
		Dummy->IsTrainingDummy() && Dummy->CanTakeCombatHit() && !Dummy->IsTelegraphing());
	Reset();

	auto* Grunt = Spawn(E::Grunt,{-120,0,63});
	auto* Shield = Spawn(E::Bulwark,{210,0,63});
	auto* Elite = Spawn(E::MoltenRam,{560,0,63});
	if (!Grunt || !Shield || !Elite) { AddError(TEXT("Missing poise fixtures")); return false; }
	const int32 Reproducible = Grunt->EncounterSeed();
	Grunt->BeginMeleeAttack();
	TestTrue(TEXT("A frontal punch reserves its warning"), Grunt->IsTelegraphing() && Grunt->IsPlayerThreatened(Hero->GetActorLocation()));
	Grunt->AddStagger(59);
	TestFalse(TEXT("One point below the threshold cannot interrupt the fist"), Grunt->IsStaggered());
	Grunt->AddStagger(1);
	TestTrue(TEXT("At 60 the warning, timer and reservation are all cancelled"), Grunt->IsStaggered() &&
		!Grunt->IsTelegraphing() && !World->GetTimerManager().IsTimerActive(Grunt->MeleeTimer) &&
		Dungeon->AttackReservations.IsEmpty() && !Grunt->ActiveTelegraph.IsValid());
	Advance(.85f);
	Grunt->AddStagger(80);
	TestTrue(TEXT("Stun ends before the four-second protection does"),
		!Grunt->IsStaggered() && Grunt->IsStaggerProtected() && Grunt->GetStaggerRatio()==0);
	Advance(3.2f);
	Grunt->AddStagger(50);
	Advance(3.5f);
	Grunt->TickDebuffs(World->GetTimeSeconds(),3.5f);
	TestTrue(TEXT("Grace period contributes no decay, remaining half-second removes 10"),
		FMath::IsNearlyEqual(Grunt->StaggerPoints,40.f,.03f));
	Grunt->ApplyRouteSlow(.75f,2.f);
	Grunt->SetDrenched(.2f,3.f);
	TestTrue(TEXT("Slows take the maximum capped at 35 percent"), FMath::IsNearlyEqual(Grunt->GetSlowFraction(),.35f));
	Advance(2.1f);
	Grunt->TickDebuffs(World->GetTimeSeconds(),2.1f);
	TestTrue(TEXT("The independent water timer outlives route suppression"), FMath::IsNearlyEqual(Grunt->GetSlowFraction(),.2f));
	Grunt->SetDrenched(0,0);
	TestEqual(TEXT("Consuming water restores movement"),Grunt->GetSlowFraction(),0.f);
	Shield->SetActorRotation(FRotator(0,180,0));
	const float Before = Shield->GetHealth();
	Shield->ReceiveDamage(10, Hero);
	TestTrue(TEXT("Shield front reduces the hit by twenty percent"), FMath::IsNearlyEqual(Shield->Health,Before-8));
	Shield->SetActorRotation(FRotator::ZeroRotator);
	Shield->ReceiveDamage(10, Hero);
	TestTrue(TEXT("Rear attacks bypass directional armor"), FMath::IsNearlyEqual(Shield->Health,Before-18));
	Elite->ApplyRouteSlow(.25f,2);
	TestTrue(TEXT("Elite control scales to sixty percent"),FMath::IsNearlyEqual(Elite->GetSlowFraction(),.15f));
	Elite->bRunnerLunging = true;
	Elite->AddStagger(150);
	TestTrue(TEXT("An active charge defers poise break"), Elite->bStaggerQueued && Elite->IsStaggerProtected() && !Elite->IsStaggered());
	Elite->bRunnerLunging = false;
	Elite->TickDebuffs(World->GetTimeSeconds(),.02f);
	TestTrue(TEXT("Deferred break fires on recovery"), Elite->IsStaggered() && !Elite->bStaggerQueued);
	Advance(6.01f);
	Elite->ArmorOpenUntil = World->GetTimeSeconds()+1.f;
	Elite->AddStagger(75);
	TestTrue(TEXT("Open molten plates double poise impact"),Elite->IsStaggered());
	Reset();

	auto* Replay = Spawn(E::Grunt,{-820,10,63});
	if (!Replay) return false;
	TestEqual(TEXT("Stable encounter identity survives object replacement and relocation"), Replay->EncounterSeed(), Reproducible);
	Replay->Destroy();
	Room.Enemies.Reset();
	auto* Mender = Spawn(E::MasterMender,{-600,-400,63});
	auto* Target = Spawn(E::ForgeCharger,{-100,-400,63});
	auto* Alternate = Spawn(E::Riveter,{-560,-780,63});
	if (!Mender || !Target || !Alternate) return false;
	Target->ReceiveDamage(55,Hero);
	Alternate->ReceiveDamage(18,Hero);
	TestTrue(TEXT("A mechanical ally is selected by missing HP and sight"),Mender->ChooseSupportTarget() && Mender->AllyTarget.Get()==Target);
	TestTrue(TEXT("Repair commits a visible action"), Mender->BeginPattern(P::Repair,.5f,Target->GetActorLocation(),1.6f));
	Advance(.54f);
	const float BeforeRepair = Target->Health;
	Advance(.2f);
	Mender->TickSpecials(*Hero,.2f);
	TestTrue(TEXT("A live repair channel heals exactly its visible target"),Target->Health>BeforeRepair &&
		Mender->LinkVisual && Mender->LinkVisual->IsVisible() && Alternate->Health==Alternate->MaxHealth-18);
	auto* Wall = Box({-350,-400,98},{36,110,98});
	const float Interrupted = Target->Health;
	Mender->TickSpecials(*Hero,.25f);
	TestTrue(TEXT("New solid cover severs the link without one extra heal tick"),
		Target->Health==Interrupted && !Mender->AllyTarget.IsValid() && Mender->LinkVisual && !Mender->LinkVisual->IsVisible());
	Wall->Destroy();
	TestTrue(TEXT("Master mender rotates its next link"),Mender->ChooseSupportTarget() && Mender->AllyTarget.Get()==Alternate);
	Mender->BeginPattern(P::Repair,.5f,Alternate->GetActorLocation(),1.6f);
	Advance(.55f);
	Mender->TickSpecials(*Hero,.05f);
	Mender->AddStagger(150);
	TestTrue(TEXT("Actual stagger severs a second active channel"),Mender->IsStaggered() && !Mender->AllyTarget.IsValid() &&
		Mender->LinkVisual && !Mender->LinkVisual->IsVisible() && Dungeon->AttackReservations.IsEmpty());
	Advance(6.2f);
	if (!Mender->ChooseSupportTarget()) return false;
	auto* Victim = Mender->AllyTarget.Get();
	Mender->BeginPattern(P::Repair,.5f,Victim->GetActorLocation(),1.6f);
	Advance(.55f);
	Mender->TickSpecials(*Hero,.1f);
	Victim->ReceiveDamage(9999,Hero);
	TestTrue(TEXT("A defeated beneficiary is detached before the next actor tick"),
		!Mender->AllyTarget.IsValid() && !Mender->LinkVisual->IsVisible() && Mender->Pattern==P::None);
	Reset();

	auto* Bell = Spawn(E::BellKeeper,{-600,400,63});
	auto* Ally = Spawn(E::Grunt,{-250,400,63});
	if (!Bell || !Ally || !Bell->ChooseSupportTarget()) return false;
	Bell->BeginPattern(P::Ward,.55f,Ally->GetActorLocation(),.1f);
	Advance(.61f);
	const float ShieldedHealth = Ally->Health;
	TestTrue(TEXT("Bell keeper grants a finite timed shield to exactly one ally"),
		Ally->GetBarrier()==17 && Bell->GetBarrier()==0 && !Bell->AllyTarget.IsValid());
	Ally->ReceiveDamage(6.f,Hero);
	TestTrue(TEXT("Support shield absorbs a hit before health"),Ally->GetBarrier()==11.f && Ally->Health==ShieldedHealth);
	Ally->ReceiveDamage(18.f,Hero);
	TestTrue(TEXT("Only residual damage penetrates the ward"),Ally->GetBarrier()==0.f && Ally->Health==ShieldedHealth-7.f);
	Ally->ReceiveDamage(1000.f,Hero);
	Advance(4.5f);
	Bell->TickGroundCombat(.02f,*Hero);
	TestTrue(TEXT("A lone support can finish a room with its own shot"),
		Bell->IsTelegraphing() && !Bell->AllyTarget.IsValid() && Bell->Pattern==P::None);
	Reset();

	auto* Captain = Spawn(E::BannerBulwark,{-360,0,63});
	auto* GuardA = Spawn(E::Grunt,{-440,270,63});
	auto* GuardB = Spawn(E::Runner,{-460,-330,63});
	if (!Captain || !GuardA || !GuardB || !Captain->PlaceDevice(D::Flag,{-495,0,6})) return false;
	Captain->TickDeviceOwner(World->GetTimeSeconds());
	TestTrue(TEXT("Banner bearer binds one nearby escort first"), Captain->AllyTarget.Get()==GuardA);
	const float InitialA = GuardA->Health;
	Captain->ReceiveDamage(10.f,Hero);
	TestTrue(TEXT("Frontal banner guard diverts part of the reduced hit"),
		FMath::IsNearlyEqual(InitialA-GuardA->Health,3.6f,.01f) && FMath::IsNearlyEqual(Captain->MaxHealth-Captain->Health,4.4f,.01f));
	Advance(2.7f);
	Captain->TickDeviceOwner(World->GetTimeSeconds());
	TestTrue(TEXT("The next escort takes its turn"),Captain->AllyTarget.Get()==GuardB);
	Captain->Mechanism->ReceiveDamage(80.f,Hero);
	const float AfterFlag = Captain->Health;
	Captain->ReceiveDamage(10.f,Hero);
	TestTrue(TEXT("Breaking the flag ends diversion without removing frontal armor"),
		!Captain->AllyTarget.IsValid() && FMath::IsNearlyEqual(AfterFlag-Captain->Health,8.f,.02f) && GuardB->Health==GuardB->MaxHealth);
	Reset();

	auto* Roots = Spawn(E::RootWhip,{-810,0,63});
	if (!Roots || !Roots->BeginPattern(P::Roots,.85f,Hero->GetActorLocation())) return false;
	TestTrue(TEXT("The last root is locked to initial aim and a full passable gap remains"),
		Roots->RootMarks.Num()>=3 && Roots->IsPlayerThreatened(Hero->GetActorLocation()) &&
		!Roots->IsPlayerThreatened(FVector(-114,0,96)) && !Roots->IsPlayerThreatened(FVector(0,102,96)));
	Roots->AddStagger(60.f);
	TestTrue(TEXT("Interrupting the root caster removes every detached warning"),
		Roots->AdditionalWarnings.IsEmpty() && Roots->RootMarks.IsEmpty() && Dungeon->AttackReservations.IsEmpty());
	Reset();

	auto* Lobber = Spawn(E::SeedLobber,{-760,0,63});
	if (!Lobber || !Lobber->BeginPattern(P::Seed,1.2f,Hero->GetActorLocation())) return false;
	const FVector FixedLanding = Lobber->PatternEnd;
	Hero->SetActorLocation(FVector(230,0,96));
	Advance(.32f);
	Lobber->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("The visible projectile rises on its arc without retargeting"),
		Lobber->ActionVisual && Lobber->ActionVisual->GetComponentLocation().Z>220 &&
		Lobber->PatternEnd.Equals(FixedLanding,.1f) && !Lobber->IsPlayerThreatened(Hero->GetActorLocation()));
	auto* HighWall = Box({-380,0,240},{33,130,240});
	Advance(.41f);
	Lobber->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("An intervening high wall catches a stone between two distant samples"),
		!Lobber->IsTelegraphing() && Lobber->Pattern==P::None && !Lobber->bReleaseRecorded);
	HighWall->Destroy();
	Hero->SetActorLocation(FVector(0,0,96));
	Reset();

	auto* Riveter = Spawn(E::Riveter,{-420,0,63});
	if (!Riveter || !Riveter->BeginPattern(P::Spikes,1.5f,Hero->GetActorLocation()) || !Riveter->Mechanism.IsValid())
	{ AddError(TEXT("Could not deploy live spike fixture")); return false; }
	auto* Device = Riveter->Mechanism.Get();
	const int32 KillsBefore = Mode->GetKillCount();
	TestTrue(TEXT("Armed spikes are targetable but excluded from remaining enemy count"),
		Device->IsDevice() && Device->CanTakeCombatHit() && Dungeon->GetAliveEnemyCount(0)==1);
	Device->ReceiveDamage(100,Hero);
	Advance(1.8f);
	TestTrue(TEXT("Breaking a spike mechanism disarms its actual timer and pays no kill"),
		Mode->GetKillCount()==KillsBefore && !Riveter->IsTelegraphing() && !Riveter->Mechanism.IsValid() && !Riveter->bReleaseRecorded);
	Reset();

	auto* Lamp = Spawn(E::DeepLantern,{-560,0,63});
	if (!Lamp || !Lamp->PlaceDevice(D::Lamp,{-280,0,4})) return false;
	TestTrue(TEXT("Living lamp can announce one pair"),Lamp->CanSummonEscorts() && Dungeon->SpawnEscortPair(Lamp));
	TestTrue(TEXT("Second simultaneous call refused"),Room.PendingEnemies==2 && !Dungeon->SpawnEscortPair(Lamp));
	Lamp->Mechanism->ReceiveDamage(100,Hero);
	Dungeon->CancelInvalidEscorts(Room);
	TestTrue(TEXT("Breaking the beacon cancels all unspawned reserves"),!Lamp->CanSummonEscorts() && Room.PendingEnemies==0);
	Reset();

	auto* Shooter = Spawn(E::Shooter,{-750,0,63});
	auto* Diver = Spawn(E::WindAlpha,{0,-350,263});
	if (!Shooter || !Diver) return false;
	auto* Cover = Box({-310,0,125},{35,122,125});
	TestFalse(TEXT("Solid cover invalidates an eligible shot"),Shooter->CanHitPlayer(1050.f));
	Cover->Destroy();
	Advance(.02f);
	Shooter->BeginVolley();
	TestTrue(TEXT("Clear target lies on predicted ray"),Shooter->IsPlayerThreatened(Hero->GetActorLocation()));
	Dungeon->LastAttackRelease = World->GetTimeSeconds();
	if (RogueV8::UseBehavior())
	{
		Shooter->ReleaseVolley();
		TestTrue(TEXT("A long frame cannot collapse actual release spacing"),
			!Shooter->bReleaseRecorded && World->GetTimerManager().IsTimerActive(Shooter->DeferredReleaseTimer));
	}
	Shooter->CancelCommittedAttack();
	Dungeon->LastAttackRelease = -100;
	Diver->AirPhaseEnd = 0.f;
	Diver->FlightFloor = 0;
	Diver->TickFlight(.02f,*Hero);
	TestTrue(TEXT("Leader locks a distinct dive point"),Diver->IsTelegraphing() && Diver->DiveNumber==1);
	const FVector Landing = Diver->AirEndpoint;
	Hero->SetActorLocation({350,150,96});
	Advance(.78f);
	Diver->TickFlight(.02f,*Hero);
	Advance(.48f);
	Diver->TickFlight(.02f,*Hero);
	TestTrue(TEXT("The dive cannot chase the player after its warning"),
		FVector::Dist2D(Diver->GetActorLocation(),Landing) < 1.f && Diver->IsInAirRecovery() && Diver->GetRecoveryRemaining() >= 1.6f);
	Shooter->ReceiveDamage(1000,Hero);
	TestEqual(TEXT("The last low-altitude flier keeps the room sealed"), Dungeon->GetAliveEnemyCount(0), 1);
	Diver->ReceiveDamage(1000,Hero);
	TestEqual(TEXT("Defeating the final flier permits clearance"), Dungeon->GetAliveEnemyCount(0), 0);
	Reset();

	for (E Type : {E::Guard, E::Stormcaller, E::IronRam})
	{
		auto* Guardian = Spawn(Type,{-130,0,63});
		if (!Guardian) return false;
		Guardian->ApplyRouteSlow(.25f,1);
		TestTrue(TEXT("Guardian control scales to forty percent"),FMath::IsNearlyEqual(Guardian->GetSlowFraction(),.1f));
		auto* Bolt = World->SpawnActor<ARogueliteHostileProjectile>();
		if (!Bolt) return false;
		Bolt->Launch(Guardian, FVector::ForwardVector, 700, 3);
		Guardian->BeginGuardSlam();
		const float First = Type==E::Guard ? .7f : .65f;
		const float Second = Type==E::Guard ? .35f : .3f;
		Guardian->ReceiveDamage(Guardian->MaxHealth * (1.f-First) + .01f,Hero);
		TestTrue(Guardian->GetEnemyLabel()+TEXT(" phase two clears its old release timer and live bolts"),
			Guardian->GetBossPhase()==2 && !Guardian->IsTelegraphing() && !Guardian->ActiveTelegraph.IsValid() &&
			!World->GetTimerManager().IsTimerActive(Guardian->GuardSlamTimer) && (!IsValid(Bolt) || Bolt->IsActorBeingDestroyed()));
		Guardian->ReceiveDamage(Guardian->MaxHealth * (First-Second) + .01f,Hero);
		TestEqual(Guardian->GetEnemyLabel()+TEXT(" enters phase three"), Guardian->GetBossPhase(),3);
		Reset();
	}

	Dungeon->FloorNumber = 4;
	Dungeon->bFinalConfirmed = true;
	Room.Type = ERogueliteRoomType::Boss;
	auto* Core = Spawn(E::ZeroCore,{0,0,95});
	if (!Core) return false;
	Core->Tick(.016f);
	TestTrue(TEXT("The final enemy builds three real stations"),Core->WedgeParts.Num()==36);
	FVector GoalA = FVector::ZeroVector, GoalB = FVector::ZeroVector, GoalC = FVector::ZeroVector;
	TestFalse(TEXT("No station is available before armor cracks"),Core->GetWedgeTarget(GoalA));
	Core->ReceiveDamage(100000,Hero);
	TestTrue(TEXT("A lethal hit stops at 70 percent and lights the first station"),
		FMath::IsNearlyEqual(Core->Health,1680.f) && Core->IsDamageLocked() && Core->GetWedgeTarget(GoalA) &&
		Core->WedgeRestUntil-World->GetTimeSeconds() >= 2.);
	Core->TickWedge(1.2f,true);
	TestEqual(TEXT("Remote holds are rejected"),Core->GetLockedWedges(),0);
	Hero->SetActorLocation(GoalA+FVector(0,0,96));
	Core->TickWedge(.72f,true);
	Core->TickWedge(.01f,false);
	TestEqual(TEXT("Early release resets this attempt"),Core->GetWedgeProgress(),0.f);
	Core->TickWedge(.48f,true);
	Hero->OnDamageReceived.Broadcast(0.f,0.f);
	TestTrue(TEXT("A fully avoided hit preserves progress"),Core->GetWedgeProgress()>.47f);
	Hero->OnDamageReceived.Broadcast(1.f,0.f);
	Core->TickWedge(1.f,true);
	TestTrue(TEXT("Shield damage interrupts and requires a fresh hold"),Core->GetWedgeProgress()==0 && Core->GetLockedWedges()==0);
	Core->TickWedge(.01f,false);
	for (int32 I=0; I<60; ++I) Core->TickWedge(1.f/60.f,true);
	TestTrue(TEXT("One second unlocks the second phase"),Core->GetBossPhase()==2 &&
		Core->GetLockedWedges()==1 && !Core->GetWedgeTarget(GoalB) && !Core->IsDamageLocked());
	Core->ReceiveDamage(100000,Hero);
	TestTrue(TEXT("A second lethal hit stops at 35 percent on the opposite side"),
		FMath::IsNearlyEqual(Core->Health,840.f) && Core->GetWedgeTarget(GoalB) && FVector::Dist2D(GoalA,GoalB)>1800);
	Hero->SetActorLocation(GoalB+FVector(0,0,96));
	Core->TickWedge(1.f,true);
	TestTrue(TEXT("Third phase immediately opens a distinct final objective"),
		Core->GetBossPhase()==3 && Core->GetLockedWedges()==2 && Core->GetWedgeTarget(GoalC) &&
		FVector::Dist2D(GoalC, GoalB)>1100 && FVector::Dist2D(GoalC,GoalA)>1100);
	Core->ReceiveDamage(100000,Hero);
	Core->ReceiveDamage(100000,Hero);
	TestTrue(TEXT("An unsealed third wedge leaves exactly one HP"),Core->Health==1 && Core->IsAlive() && Core->IsDamageLocked());
	Hero->SetActorLocation(GoalC+FVector(0,0,96));
	Core->TickWedge(.84f,true);
	Hero->OnDamageReceived.Broadcast(0.f,1.f);
	Core->TickWedge(.2f,false);
	TestEqual(TEXT("A cancelled final attempt never removes previous wedges"),Core->GetLockedWedges(),2);
	for (int32 I=0; I<30; ++I) Core->TickWedge(1.f/30.f,true);
	TestTrue(TEXT("Third lock grants at least four seconds of exposure"),Core->GetLockedWedges()==3 &&
		!Core->IsDamageLocked() && Core->GetRecoveryRemaining()>=3.999f);
	const int32 BeforeDeath = Mode->GetKillCount();
	Core->ReceiveDamage(10,Hero);
	Core->ReceiveDamage(10,Hero);
	TestTrue(TEXT("Exactly one core defeat is accepted and removes all hazard actors"),
		!Core->IsAlive() && Core->WedgeParts.IsEmpty() && !Core->GetWedgeTarget(GoalC) &&
		Dungeon->bFinalDefeated && Mode->GetKillCount()==BeforeDeath+1 && !Dungeon->NotifyEnemyDefeated(Core));
	return true;
}

#endif
