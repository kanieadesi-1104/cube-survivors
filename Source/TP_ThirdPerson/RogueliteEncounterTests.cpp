#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "RoguelitePresentation.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RogueliteEnemySignals.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"
#include "TimerManager.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEnemySignalTest, "Roguelite.Encounters.SignalReadability",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEnemySignalTest::RunTest(const FString&)
{
	using namespace RogueEnemySignals;
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) { Fixture.ForwardErrorMessages(this); return false; }
	UWorld* World = Fixture.GetTestWorld();
	auto* PC = World->SpawnActor<ARoguelitePlayerController>();
	if (!PC) return false;
	if (World->GetFirstPlayerController() != PC) World->AddController(PC);
	if (World->GetFirstPlayerController() != PC) { AddError(TEXT("No local accessibility settings")); return false; }
	auto Layer = [](const AActor* Effect, int32 Priority) -> UInstancedStaticMeshComponent*
	{
		if (!Effect) return nullptr;
		TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Effect);
		for (auto* Group : Groups)
			if (Group->TranslucencySortPriority == Priority) return Group;
		return nullptr;
	};
	auto Matches = [](const UStaticMeshComponent* Mesh, FLinearColor Color)
	{
		auto* Material = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
		return Material && Material->K2_GetVectorParameterValue(TEXT("Tint")).Equals(Color,.002f);
	};
	auto Alpha = [](const UStaticMeshComponent* Mesh)
	{
		auto* Material = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
		return Material ? Material->K2_GetScalarParameterValue(TEXT("Opacity")) : -1.f;
	};
	const FVector Forward = FVector::ForwardVector;
	FLinearColor Prior = FLinearColor::Black;
	float PriorWidth = 0.f;
	for (int32 Index=0; Index<3; ++Index)
	{
		PC->Controls.Palette = Index;
		PC->Controls.bLowFlash = true;
		const FStyle Style = RogueEnemySignals::Read(World);
		TestTrue(TEXT("Select a distinct danger and counter pair"),
			Style.bLowFlash && Style.Palette == Index && Style.Threat() != Prior &&
			Style.Counter() != Style.Threat() && Style.Bolt() != Style.Border());
		Prior = Style.Threat();
		auto* Lane = ARoguelitePresentation::ChargeLane(World,FVector::ZeroVector,Forward,455.f,99.f,490.f,1.f);
		if (!Lane) return false;
		auto* Fill = Layer(Lane,12);
		auto* Outline = Layer(Lane,13);
		auto* Edge = Layer(Lane,14);
		auto* Arrows = Layer(Lane,15);
		if (!Fill || !Outline || !Edge || !Arrows) { AddError(TEXT("Missing charge layers")); return false; }
		TestTrue(TEXT("Two forked arrows and the bright rail sit above the dark rim and soft fill"),
			Matches(Outline,Style.Border()) && Matches(Edge,Style.Threat()) && Matches(Arrows,Style.Direction()) &&
			Arrows->GetInstanceCount()==4 && Alpha(Fill)>.05f && Alpha(Fill)<.25f && Alpha(Outline)>.99f &&
			!Lane->GetActorEnableCollision() && !Outline->CanEverAffectNavigation());
		FTransform Rail;
		if (!Outline->GetInstanceTransform(0,Rail)) return false;
		const float Width = Rail.GetScale3D().Y;
		if (Style.HighContrast()) TestTrue(TEXT("High contrast widens the dark rail"),Width > PriorWidth);
		PriorWidth = Width;
		const float StartAlpha = Alpha(Fill);
		Lane->Tick(.86f);
		TestTrue(TEXT("Low flash preserves stable contrast through the warning"),
			Matches(Edge,Style.Threat()) && Matches(Outline,Style.Border()) && Alpha(Fill)==StartAlpha &&
			Alpha(Outline)>.99f && FMath::IsNearlyEqual(Lane->GetProgress(),.86f));
		PC->Controls.Palette = (Index+1)%3;
		PC->Controls.bLowFlash = false;
		Lane->Tick(.08f);
		const FStyle Next = RogueEnemySignals::Read(World);
		TestTrue(TEXT("Style change during a warning preserves the physical lane and dark border"),
			Matches(Outline,Next.Border()) && Alpha(Outline)>.99f && !Matches(Edge,Style.Threat()) &&
			Arrows->GetInstanceCount()==4 && FMath::IsNearlyEqual(Lane->GetProgress(),.94f));
		Lane->Tick(.08f);
		TestTrue(TEXT("Accessibility options do not delay release"), !IsValid(Lane) || Lane->IsActorBeingDestroyed());
		PC->Controls.Palette = Index;
		auto* Bolt = World->SpawnActor<ARogueliteHostileProjectile>();
		if (!Bolt) return false;
		Bolt->Launch(nullptr,Forward,700.f,4.f);
		TestTrue(TEXT("The swept projectile head uses the active danger palette"),
			Matches(Cast<UStaticMeshComponent>(Bolt->GetRootComponent()),Style.Bolt()));
		Bolt->Destroy();
	}
	auto* Ray = ARoguelitePresentation::ChargeLane(World,FVector::ZeroVector,Forward,970,11,970,1.f,true);
	TestTrue(TEXT("Thin volley paths leave spaces between rays and still give the travel direction"),
		Layer(Ray,13) && Layer(Ray,14) && Layer(Ray,15) && Layer(Ray,15)->GetInstanceCount()==4 &&
		!Layer(Ray,12) && Ray->GetVisiblePieceCount()==10);
	auto* Strike = ARoguelitePresentation::Telegraph(World,FVector::ZeroVector,Forward,140,180,1.f);
	auto* Repair = ARoguelitePresentation::Telegraph(World,FVector::ZeroVector,Forward,72,180,1.f,EMarker::Repair);
	auto* Ward = ARoguelitePresentation::Telegraph(World,FVector::ZeroVector,Forward,72,180,1.f,EMarker::Ward);
	auto* Move = ARoguelitePresentation::Telegraph(World,FVector::ZeroVector,Forward,74,180,1.f,EMarker::Advance);
#if !UE_BUILD_SHIPPING
	TArray<FVector> EdgeSamples;
	if (!Ward || !Repair || !Strike || !Ray || !Move) return false;
	Ward->AppendDangerEdgeSamples(EdgeSamples);
	Repair->AppendDangerEdgeSamples(EdgeSamples);
	Move->AppendDangerEdgeSamples(EdgeSamples);
	TestTrue(TEXT("Pressure diagnostics omit harmless broken rings"),EdgeSamples.IsEmpty());
	Strike->AppendDangerEdgeSamples(EdgeSamples);
	TestTrue(TEXT("Pressure diagnostics read the physical circle edge"),
		EdgeSamples.Num()>=8 && FMath::Abs(EdgeSamples[0].Size2D()-140)<1.);
	EdgeSamples.Reset();
	Ray->SetActorRotation(FRotator(0,90,0));
	Ray->AppendDangerEdgeSamples(EdgeSamples);
	TestTrue(TEXT("The measured rail follows the committed actor yaw"),
		EdgeSamples.Num()>=3 && FMath::Abs(EdgeSamples[0].X)<1. && EdgeSamples[0].Y>400.);
#endif
	auto* Dive = ARoguelitePresentation::AirStrikeMark(World,FVector::ZeroVector,Forward,140,1.f,false);
	auto* Shot = ARoguelitePresentation::AirStrikeMark(World,FVector::ZeroVector,Forward,140,1.f,true);
	const FStyle Style = RogueEnemySignals::Read(World);
	TestTrue(TEXT("Only damage zones are filled; repair, ward and movement have separate signs"),
		Layer(Strike,12) && !Layer(Repair,12) && !Layer(Ward,12) && !Layer(Move,12) &&
		Matches(Layer(Repair,15),Style.Repair()) && Matches(Layer(Ward,15),Style.Ward()) &&
		Matches(Layer(Move,15),Style.Direction()));
	TestTrue(TEXT("Aerial shot adds two crossbars to the outlined incoming dive arrows"),
		Layer(Dive,15) && Layer(Shot,15) && Layer(Strike,15) &&
		Layer(Dive,15)->GetInstanceCount()==Layer(Strike,15)->GetInstanceCount()+4 &&
		Layer(Shot,15)->GetInstanceCount()==Layer(Dive,15)->GetInstanceCount()+2);
	auto Sparks = [&](bool bLow)
	{
		PC->Controls.bLowFlash = bLow;
		const FVector At(570,113,bLow ? 340 : 160);
		ARoguelitePresentation::Impact(World,At,Forward,false);
		for (TActorIterator<ARoguelitePresentation> It(World); It; ++It)
			if (It->GetActorLocation().Equals(At,.01f)) return It->GetVisiblePieceCount();
		return 0;
	};
	const int32 Full = Sparks(false);
	const int32 Reduced = Sparks(true);
	TestTrue(TEXT("Reduced flashing keeps physical sparks but reduces count and hit brightness"),
		Reduced > 0 && Reduced < Full && RogueEnemySignals::Read(World).HitStrength(1.f) < Style.HitStrength(1.f));
	return true;
}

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
		Dungeon->CancelInvalidEscorts(Room);
		Room.PendingEnemies = Room.EnemyCount = Room.NextSpawnIndex = 0;
		Room.EnemyTypes.Reset();
		Room.bElite = false;
		Room.TemplateIndex = 0;
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It) It->Destroy();
		Dungeon->AttackQueue.Reset();
		Dungeon->AttackReservations.Reset();
		Dungeon->LastAttackRelease = -100.;
		Advance(.25f);
	};
	auto ShowsCounter = [](ARogueliteEnemy* Actor)
	{
		Actor->UpdateVisuals(1.f/60.f);
		return Actor->CounterFins.Num()==2 && Actor->CounterFins[0]->IsVisible() && Actor->CounterFins[1]->IsVisible() &&
			!Actor->CounterFins[0]->CanEverAffectNavigation() &&
			Actor->CounterFins[1]->GetCollisionEnabled()==ECollisionEnabled::NoCollision;
	};
	auto* Dummy = Spawn(E::Grunt,{-520,0,64});
	if (!Dummy) { AddError(TEXT("Could not spawn practice fixture")); return false; }
	const FVector DummyHome = Dummy->GetActorLocation();
	TSet<FString> Names;
	int32 Common=0, Elites=0, Bosses=0;
	for (int32 I=0; I<int32(E::Device); ++I)
	{
		const E Type = E(I);
		Dummy->PreviewSpecies(Type);
		const FString Name = ARogueliteEnemy::SpeciesName(Type);
		Names.Add(Name);
		TestFalse(Name + TEXT(" model registration must not introduce navigation geometry"),
			Dummy->VisualParts.ContainsByPredicate([](const auto& Part) { return Part && Part->CanEverAffectNavigation(); }) ||
			Dummy->Decorations.ContainsByPredicate([](const auto& Part) { return Part && (Part->CanEverAffectNavigation() ||
				Part->GetCollisionEnabled()!=ECollisionEnabled::NoCollision); }));
		Dummy->TickPreview(Dummy->NextPreview);
		TestTrue(Name + TEXT(" has a no-damage readable rehearsal"), Dummy->IsTrainingDummy() && Dummy->IsTelegraphing()
			&& !Dummy->bAttackReserved && !Dummy->GetAttackWarning().IsEmpty() && !ARogueliteEnemy::SpeciesCounter(Type).IsEmpty());
		TestTrue(Name + TEXT(" does not spawn real devices or consume attack points"), !Dummy->Mechanism.IsValid() && Dungeon->AttackReservations.IsEmpty());
		Dummy->UpdateVisuals(.02f);
		const FVector Hover = Dummy->GetActorLocation();
		if (Dummy->IsAirborneFoe())
		{
			TestTrue(Name + TEXT(" starts the rehearsal high above a distinct ground target"),
				Hover.Z > 230 && Dummy->GroundTelegraphLocation.Z < 12 &&
				FVector::DistSquared2D(Hover,Dummy->GroundTelegraphLocation) > FMath::Square(180.f));
			Dummy->TickPreview(Dummy->AttackStarted + .5f * Dummy->WindupDuration);
			TestTrue(Name + TEXT(" holds the high pose through the target lock"),
				Dummy->IsTelegraphing() && Dummy->GetActorLocation().Equals(Hover,.1));
		}
		Dummy->TickPreview(Dummy->NextPreview);
		TestFalse(Name + TEXT(" rehearsal exits windup"), Dummy->IsTelegraphing());
		if (Dummy->IsAirborneFoe())
		{
			// Archers fold and lose 73 cm before firing. Divers stay high until release.
			const FVector Release = Hover - FVector(0,0,Type == E::HoverArcher ? 73 : 0);
			TestTrue(Name + TEXT(" releases at the same height as its combat action"),
				Dummy->GetActorLocation().Equals(Release,.1) && Dummy->GroundTelegraphLocation.Z < 12);
			Dummy->TickPreview(Dummy->StrikeStarted+.48f);
			TestTrue(Name + TEXT(" descends into a reachable, harmless counter window"),
				Dummy->IsInAirRecovery() && Dummy->GetActorLocation().Z<105 && Dummy->CanTakeCombatHit() &&
				Dummy->GetActorLocation().Equals(Dummy->AirEndpoint,.5) && !Dummy->bAttackReserved);
			Dummy->TickPreview(Dummy->RecoveryUntil+.70f);
			TestTrue(Name + TEXT(" returns to the original hover position"),
				!Dummy->IsInAirRecovery() && Dummy->GetActorLocation().Z>230 &&
				FVector::DistSquared2D(Dummy->GetActorLocation(), DummyHome)<1.);
		}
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
		Dummy->IsTrainingDummy() && Dummy->CanTakeCombatHit() && !Dummy->IsTelegraphing() &&
		Dummy->GetActorLocation().Equals(DummyHome,.5));
	Reset();

	auto* Grunt = Spawn(E::Grunt,{-120,0,63});
	auto* Shield = Spawn(E::Bulwark,{210,0,63});
	auto* Elite = Spawn(E::MoltenRam,{560,0,63});
	if (!Grunt || !Shield || !Elite) { AddError(TEXT("Missing poise fixtures")); return false; }
	Grunt->ArmSpawnProtection(.25f);
	if (RogueV8::UseBehavior()) TestFalse(TEXT("Spawn protection rejects early direct hits"),Grunt->CanTakeCombatHit());
	Grunt->ArmSpawnProtection(0.f);
	TestTrue(TEXT("Explicit protection removal is effective on the same tick"),
		Grunt->CanTakeCombatHit() && Grunt->SpawnProtectionUntil==0.f);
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
	Grunt->ApplyRouteSlow(.14f,2.f);
	Grunt->ApplyRouteSlow(.32f,.5f);
	Grunt->ApplyRouteSlow(.12f,.8f);
	TestTrue(TEXT("A strong short route does not inherit a longer deadline"),
		FMath::IsNearlyEqual(Grunt->GetSlowFraction(),.32f) && Grunt->SlowSources.Num()==2);
	Advance(.52f);
	Grunt->TickDebuffs(World->GetTimeSeconds(),.52f);
	TestTrue(TEXT("A weaker overlapping route survives the strong one"),
		FMath::IsNearlyEqual(Grunt->GetSlowFraction(),.14f));
	Advance(1.52f);
	Grunt->TickDebuffs(World->GetTimeSeconds(),1.52f);
	TestTrue(TEXT("All suppression deadlines expire independently"), !Grunt->GetSlowFraction() && Grunt->SlowSources.IsEmpty());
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
	TestFalse(TEXT("A queued stagger cannot show the recovery sign"),ShowsCounter(Elite));
	Elite->bRunnerLunging = false;
	Elite->TickDebuffs(World->GetTimeSeconds(),.02f);
	TestTrue(TEXT("Deferred break fires on recovery"), Elite->IsStaggered() && !Elite->bStaggerQueued);
	TestTrue(TEXT("Visible stagger and counter signs start together"),ShowsCounter(Elite));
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
	auto* Ram = Spawn(E::MoltenRam,{-600,0,63});
	auto* Furnace = Box({-270,0,188},{48,140,188});
	if (!Ram || !Furnace) return false;
	Ram->BeginRamCharge();
	TestTrue(TEXT("A solid furnace clips the committed lane"), Ram->IsTelegraphing() && Ram->bHitWall &&
		Ram->CommittedChargeTravel > 155 && Ram->CommittedChargeTravel < 300);
	Advance(Ram->WindupDuration + .03f);
	TestTrue(TEXT("A clipped forecast alone cannot expose a charging ram"), Ram->bRunnerLunging && Ram->HasActiveHazard() && !Ram->IsArmorExposed());
	TestFalse(TEXT("The charge remains dangerous until wall contact"),ShowsCounter(Ram));
	// The fixture advances timers without running CharacterMovement. Supply the
	// end of the capsule sweep and let the actual wall probe resolve contact.
	const FVector ImpactPoint = Ram->SlamOrigin + Ram->AttackDirection * Ram->CommittedChargeTravel;
	Ram->SetActorLocation(ImpactPoint - Ram->AttackDirection * 12);
	Ram->AlertUntil = World->GetTimeSeconds()-.1f;
	Ram->Tick(.008f);
	TestTrue(TEXT("A floor probe twelve centimetres before the wall preserves the final motion"),
		Ram->bRunnerLunging && !Ram->IsArmorExposed());
	Ram->SetActorLocation(ImpactPoint);
	Ram->FinishRunnerLunge();
	TestTrue(TEXT("Contact starts the full 1.8 second armor window"),
		Ram->IsArmorExposed() && FMath::IsNearlyEqual(Ram->GetRecoveryRemaining(),1.8f,.01f));
	const double ClosedWidth = FMath::Abs(Ram->Decorations[2]->GetRelativeLocation().Y);
	Advance(.16f);
	TestTrue(TEXT("After the real wall hit both the side plate and counter sign open"),
		ShowsCounter(Ram) && FMath::Abs(Ram->Decorations[2]->GetRelativeLocation().Y)>ClosedWidth+18.);
	Ram->AddStagger(33.f);
	TestTrue(TEXT("The exposed ram receives double poise damage"),FMath::IsNearlyEqual(Ram->StaggerPoints,66.f));
	Advance(1.66f);
	TestFalse(TEXT("Armor recloses after the advertised stagger opportunity"),Ram->IsArmorExposed());
	TestTrue(TEXT("Plate returns to its previous position and cue vanishes after recovery"),
		!ShowsCounter(Ram) && FMath::Abs(FMath::Abs(Ram->Decorations[2]->GetRelativeLocation().Y)-ClosedWidth)<.01);
	Ram->SetActorLocation({-600,0,63});
	Ram->BeginRamCharge();
	Advance(Ram->WindupDuration + .03f);
	Ram->FinishRunnerLunge();
	TestFalse(TEXT("Stopping short at a ledge gives no false impact"),Ram->IsArmorExposed() || Ram->bHitWall);
	Advance(1.2f);
	// Stand less than the one-centimetre skin off the wall. The body cannot
	// travel but the rear semicircle at its feet still participates in dodges.
	Ram->SetActorLocation(ImpactPoint + Ram->AttackDirection * .8);
	Ram->BeginRamCharge();
	const FVector Back = -Ram->AttackDirection;
	TestTrue(TEXT("A pinned ram warns inside the rear contact arc with no through-wall threat"),
		Ram->IsTelegraphing() && Ram->bHitWall && Ram->CommittedChargeTravel <= 0.f &&
		Ram->IsPlayerThreatened(Ram->SlamOrigin + Back * 150.) &&
		!Ram->IsPlayerThreatened(Ram->SlamOrigin + Back * 152.) &&
		!Ram->IsPlayerThreatened(Ram->SlamOrigin - Back * 145.));
	Ram->CancelCommittedAttack();
	Furnace->Destroy();
	Reset();

	Dungeon->FloorNumber = 2;
	Room.TemplateIndex = 3;
	auto* Ambusher = Spawn(E::WaterAmbusher,{-760,644,63});
	if (!Ambusher) return false;
	Ambusher->AlertUntil = World->GetTimeSeconds();
	Ambusher->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("Shallow water conceals the ambusher"),Ambusher->bSubmerged && !Ambusher->CanTakeCombatHit());
	Ambusher->SetActorLocation({-760,966,73});
	Ambusher->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("The side bridge exposes it even at low elevation"),
		!Ambusher->bSubmerged && Ambusher->CanTakeCombatHit() && Ambusher->GetRecoveryRemaining() >= 1.f);
	Ambusher->SetActorLocation({-760,644,63});
	Ambusher->TickSpecials(*Hero,.02f);
	TestFalse(TEXT("The bank window survives an immediate return to water"),Ambusher->bSubmerged);
	Room.bElite = true;
	Room.TemplateIndex = 0;
	Ambusher->SetActorLocation({1075,1230,65});
	TestFalse(TEXT("Low quay ramps never grant concealment"),Ambusher->IsInTideWater());
	Ambusher->SetActorLocation({0,1660,63});
	TestFalse(TEXT("Dry outer bank is never a swimming zone"),Ambusher->IsInTideWater());
	Reset();

	auto* Wheel = Spawn(E::GateRoller,{-460,1650,63});
	if (!Wheel) return false;
	Hero->SetActorLocation({0,1670,96});
	Wheel->NextAttackTime = 0;
	Wheel->SetActorRotation(FRotator(0,180,0));
	Wheel->TickGroundCombat(.02f,*Hero);
	TestTrue(TEXT("A reversing gate wheel pauses before turning"),!Wheel->IsTelegraphing() &&
		Wheel->TurnReadyAt - World->GetTimeSeconds() > .3f && Wheel->GetActorForwardVector().X < -.98);
	Advance(.4f);
	Wheel->TickGroundCombat(.02f,*Hero);
	TestTrue(TEXT("The advertised rolling line follows the marked bank"),Wheel->IsTelegraphing() &&
		Wheel->AttackDirection.Equals(FVector::ForwardVector,.01) && Wheel->IsPlayerThreatened(Hero->GetActorLocation()));
	TestFalse(TEXT("Even the low side platform clears a bank wheel"),
		Wheel->IsPlayerThreatened(Hero->GetActorLocation()+FVector(0,0,66)));
	Hero->SetActorLocation({0,1330,96});
	Wheel->TrackWarning(*Hero,.1f);
	TestTrue(TEXT("Stepping off the bank cannot redirect a committed roll"),
		Wheel->AttackDirection.Equals(FVector::ForwardVector,.01) && !Wheel->IsPlayerThreatened(Hero->GetActorLocation()));
	Reset();
	Room.bElite = true;
	Hero->SetActorLocation({0,0,96});
	auto* Twin = Spawn(E::TwinRoller,{-650,0,63});
	if (!Twin || !Twin->BeginPattern(P::Roll,.95f,Hero->GetActorLocation(),1.4f)) return false;
	const FVector FirstBank = (Twin->PatternStart + Twin->PatternEnd) * .5 + FVector(0,0,91);
	const FVector OtherBank(FirstBank.X, -FirstBank.Y, FirstBank.Z);
	TestTrue(TEXT("One dry bank is marked, leaving the bridge and opposite bank free"),
		FMath::Abs(FirstBank.Y) > Room.HalfExtent.Y * .7 && Twin->IsPlayerThreatened(FirstBank) &&
		!Twin->IsPlayerThreatened(OtherBank) && !Twin->IsPlayerThreatened(Hero->GetActorLocation()) &&
		Twin->GetWarningLocation().Equals(Twin->PatternStart+FVector(0,0,82),.1));
	Advance(2.41f);
	Twin->TickSpecials(*Hero,.02f);
	if (!Twin->BeginPattern(P::Roll,.95f,Hero->GetActorLocation(),1.4f)) return false;
	TestTrue(TEXT("The next channel reverses the safe route"),
		Twin->IsPlayerThreatened(OtherBank) && !Twin->IsPlayerThreatened(FirstBank));
	Reset();
	Dungeon->FloorNumber = 3;

	auto* Mechanic = Spawn(E::CoreMender,{-580,-410,63});
	auto* Machine = Spawn(E::ForgeCharger,{-210,-410,63});
	if (!Mechanic || !Machine) return false;
	Machine->ReceiveDamage(25.f, Hero);
	Mechanic->NextAttackTime = 0.f;
	Mechanic->TickGroundCombat(.02f,*Hero);
	TestTrue(TEXT("The mechanic prioritizes a damaged machine over shooting the hero"),
		Mechanic->Pattern==P::Repair && Mechanic->AllyTarget.Get()==Machine && Mechanic->IsTelegraphing());
	const float Damaged = Machine->GetHealth();
	Advance(.9f);
	Mechanic->TickSpecials(*Hero,.9f);
	const float PartialRepair = Machine->GetHealth();
	TestTrue(TEXT("The mechanical link restores health during its visible active phase"),
		PartialRepair>Damaged && PartialRepair<Damaged+4.f && Mechanic->LinkVisual && Mechanic->LinkVisual->IsVisible() &&
		!Mechanic->HasActiveHazard());
	Mechanic->AddStagger(60);
	Advance(.4f);
	Mechanic->TickSpecials(*Hero,.4f);
	TestTrue(TEXT("A poise break severs a live repair before the next heal"),
		Mechanic->IsStaggered() && Mechanic->Pattern==P::None && !Mechanic->AllyTarget.IsValid() &&
		Mechanic->LinkVisual && !Mechanic->LinkVisual->IsVisible() && Machine->GetHealth()==PartialRepair);
	Reset();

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

	auto* Mist = Spawn(E::MistMage,{-520,0,63});
	auto* Remote = Spawn(E::ChainWarden,{-750,320,63});
	auto* Near = Spawn(E::Runner,{0,355,63});
	if (!Mist || !Remote || !Near) return false;
	Mist->NextAttackTime = 0.f;
	Mist->TickGroundCombat(.02f,*Hero);
	TestTrue(TEXT("A mist keeper marks a destructible light before concealing anything"),
		Mist->Pattern==P::Fog && Mist->IsTelegraphing() && !Mist->Mechanism.IsValid());
	Advance(.88f);
	if (!Mist->Mechanism.IsValid()) { AddError(TEXT("Missing deployed mist lamp")); return false; }
	Mist->Mechanism->UpdateDevice(World->GetTimeSeconds());
	TestTrue(TEXT("Mist affects the distant attacker only and never hides the lamp"),
		Remote->FoggedUntil > World->GetTimeSeconds() && Near->FoggedUntil < World->GetTimeSeconds() &&
		Mist->Mechanism->ActionVisual && Mist->Mechanism->ActionVisual->IsVisible() && !Mist->CanSummonEscorts());
	Remote->BeginMeleeAttack();
	Remote->UpdateVisuals(.02f);
	TestTrue(TEXT("A new warning restores the distant silhouette immediately"),
		Remote->IsTelegraphing() && Remote->LastPaint>=2.f);
	Mist->Mechanism->ReceiveDamage(60.f,Hero);
	Advance(.14f);
	TestTrue(TEXT("Destroying the lamp clears its aura without disabling the caster"),
		!Mist->Mechanism.IsValid() && Remote->FoggedUntil<World->GetTimeSeconds() && Mist->CanTakeCombatHit());
	Reset();

	auto* Chain = Spawn(E::ChainWarden,{-210,0,63});
	if (!Chain) return false;
	Chain->BeginMeleeAttack();
	TestTrue(TEXT("The widened front sight follows the committed facing and is not a counter"),
		!ShowsCounter(Chain) && Chain->VisualParts[6]->GetRelativeLocation().X>20 &&
		FVector::DotProduct(Chain->GetActorForwardVector(),Chain->GetAttackDirection())>.99);
	TestTrue(TEXT("The chain covers both flanks but has a safe rear"),
		FMath::IsNearlyEqual(Chain->WindupDuration,.95f,.005f) && Chain->IsPlayerThreatened({-260,175,96}) &&
		Chain->IsPlayerThreatened({-260,-175,96}) && !Chain->IsPlayerThreatened({-385,0,96}));
	const float BeforeEvade = Hero->GetHealth()+Hero->GetShield();
	Hero->SetActorLocation({-385,0,96});
	Advance(1.18f);
	TestTrue(TEXT("A rear sidestep avoids the wide strike and leaves a long recovery"),
		Chain->bReleaseRecorded && Chain->IsRecovering() && Chain->GetRecoveryRemaining()>1.35f &&
		Hero->GetHealth()+Hero->GetShield()==BeforeEvade);
	TestTrue(TEXT("Chain recoil gives a clear response without extending the timer"),ShowsCounter(Chain));
	Hero->SetActorLocation({0,0,96});
	Reset();

	auto* Tide = Spawn(E::TideCaster,{-710,0,63});
	if (!Tide) return false;
	Tide->BeginVolley();
	TestTrue(TEXT("The tide fork commits three distinct rays before release"),
		Tide->IsRay() && Tide->AdditionalWarnings.Num()==2 && Tide->ActiveTelegraph.IsValid());
	Advance(.44f);
	const FVector Locked = Tide->ShotDirection;
	Hero->SetActorLocation({0,390,96});
	Tide->TrackWarning(*Hero,.25f);
	Advance(.4f);
	int32 ForkCount = 0;
	bool bLeft = false, bRight = false;
	for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It)
		if (It->GetOwner() == Tide)
		{
			++ForkCount;
			const float Y = It->GetFlightVelocity().GetSafeNormal().Y;
			bLeft |= Y < -.30f;
			bRight |= Y > .30f;
		}
	TestTrue(TEXT("A late lateral dodge cannot bend the three launched tide bolts"),
		Tide->ShotDirection.Equals(Locked,.01) && ForkCount==3 && bLeft && bRight);
	Hero->SetActorLocation({0,0,96});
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
	TestTrue(TEXT("A low diving leader displays the counter sign"),ShowsCounter(Diver));
	Advance(1.7f);
	for (int32 I=0; I<48 && Diver->DiveNumber==1; ++I)
	{
		Advance(.02f);
		Diver->TickFlight(.02f,*Hero);
	}
	TestTrue(TEXT("A second independently targeted dive follows the full counter window"),
		Diver->DiveNumber==2 && Diver->IsTelegraphing() && FVector::Dist2D(Landing,Diver->AirEndpoint)>230.);
	TestFalse(TEXT("The low-flight sign vanishes before a new dive"),ShowsCounter(Diver));
	Hero->SetActorLocation({-40,420,96});
	Advance(.78f);
	Diver->TickFlight(.02f,*Hero);
	Advance(.48f);
	Diver->TickFlight(.02f,*Hero);
	TestTrue(TEXT("The second dive also returns to a vulnerable low perch"),
		Diver->IsInAirRecovery() && Diver->GetRecoveryRemaining()>=1.6f && Diver->CanTakeCombatHit());
	Shooter->ReceiveDamage(1000,Hero);
	TestEqual(TEXT("The last low-altitude flier keeps the room sealed"), Dungeon->GetAliveEnemyCount(0), 1);
	Diver->ReceiveDamage(1000,Hero);
	TestEqual(TEXT("Defeating the final flier permits clearance"), Dungeon->GetAliveEnemyCount(0), 0);
	Reset();

	Hero->SetActorLocation({0,0,96});
	auto* Archer = Spawn(E::HoverArcher,{-500,0,263});
	if (!Archer) return false;
	Archer->AirPhaseEnd = 0.f;
	Archer->NextAttackTime = Archer->FlightFloor = 0.f;
	Archer->TickFlight(.02f,*Hero);
	TestTrue(TEXT("Archer displays both a shot and a low perch"),Archer->IsTelegraphing() && Archer->AdditionalWarnings.Num()==1);
	Advance(.45f);
	Archer->TickFlight(.02f,*Hero);
	const FVector AimLock = Archer->SlamOrigin;
	Hero->SetActorLocation({0,-340,96});
	Advance(.29f);
	Archer->TickFlight(.02f,*Hero);
	TestTrue(TEXT("Late archer descent changes pitch but preserves the locked target"),
		Archer->GetActorLocation().Z < 235.f && Archer->SlamOrigin.Equals(AimLock,.01) && Archer->IsTelegraphing());
	Advance(.09f);
	Archer->TickFlight(.02f,*Hero);
	Advance(.48f);
	Archer->TickFlight(.02f,*Hero);
	TestTrue(TEXT("The flying shooter lands for a full melee punish"),
		Archer->bReleaseRecorded && Archer->IsInAirRecovery() && Archer->GetRecoveryRemaining()>=1.79f &&
		Archer->GetActorLocation().Z<105.f && Archer->CanTakeCombatHit() && Archer->AdditionalWarnings.IsEmpty());
	Reset();

	auto* Stone = Spawn(E::Guard,{-350,-340,63});
	if (!Stone) return false;
	Stone->BeginGuardSlam();
	auto* Tell = Cast<ARoguelitePresentation>(Stone->ActiveTelegraph.Get());
	if (!Tell) { AddError(TEXT("Missing visible guardian windup")); return false; }
	Tell->Tick(Stone->WindupDuration * .96f);
	Stone->RetainWarning();
	Advance(Stone->WindupDuration+.02f);
	TestTrue(TEXT("The guardian retains the mark through the final committed fist motion"),
		Stone->bCommittedBlow && Stone->ActiveTelegraph.IsValid() && !Tell->IsActorTickEnabled());
	Stone->AddStagger(240.f);
	Stone->TickDebuffs(World->GetTimeSeconds(),.01f);
	TestTrue(TEXT("A committed heavy defers its stagger threshold"),Stone->bStaggerQueued && !Stone->IsStaggered());
	Dungeon->LastAttackRelease = World->GetTimeSeconds();
	Advance(.11f);
	if (RogueV8::UseBehavior())
		TestTrue(TEXT("Release spacing cannot leave a live but invisible slam"),
			Stone->bStaggerQueued && Stone->ActiveTelegraph.IsValid() && !Stone->bReleaseRecorded);
	Advance(.11f);
	TestTrue(TEXT("Only the actual impact retires the heavy warning"),Stone->bReleaseRecorded && !Stone->ActiveTelegraph.IsValid());
	Stone->TickDebuffs(World->GetTimeSeconds(),.01f);
	TestTrue(TEXT("The first recovery frame applies deferred guardian stagger"),Stone->IsStaggered() && !Stone->bStaggerQueued);
	Reset();

	Hero->SetActorLocation({0,0,96});
	auto* Storm = Spawn(E::Stormcaller,{-710,0,72});
	if (!Storm) return false;
	for (int32 Expected : {5,12})
	{
		Storm->BeginVolley();
		TestTrue(FString::Printf(TEXT("Every one of %d tide bolts has its own line"), Expected),
			Storm->IsTelegraphing() && Storm->ActiveTelegraph.IsValid() && Storm->AdditionalWarnings.Num()==Expected-1);
		Advance(Storm->WindupDuration + .025f);
		int32 Count = 0;
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It)
			if (It->GetOwner() == Storm) { ++Count; It->Destroy(); }
		TestEqual(TEXT("The fan and ring launch the advertised number of live bolts"),Count,Expected);
		TestTrue(TEXT("The tide keeper recovers between the two patterns"),Storm->bNextStep &&
			Storm->GetRecoveryRemaining() >= (Expected==5 ? 1.14f : 1.44f));
		Advance(1.65f);
	}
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
		const auto* Tail = Bolt->FindComponentByClass<UInstancedStaticMeshComponent>();
		FTransform FirstFin;
		TestTrue(TEXT("The bolt tail uses a cooked instance-capable material and trails the swept head"),
			Tail && Tail->GetMaterial(0) && Tail->GetMaterial(0)->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes) &&
			Tail->GetInstanceCount() == 3 && Tail->PerInstanceSMCustomData.Num() == 18 &&
			!Tail->CanEverAffectNavigation() && Tail->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			Tail->GetInstanceTransform(0, FirstFin, true) &&
			FVector::DotProduct(FirstFin.GetLocation() - Bolt->GetActorLocation(), Bolt->GetFlightVelocity()) < 0);
		Guardian->BeginGuardSlam();
		const float First = Type==E::Guard ? .7f : .65f;
		const float Second = Type==E::Guard ? .35f : .3f;
		Guardian->ReceiveDamage(Guardian->MaxHealth * (1.f-First) + .01f,Hero);
		TestTrue(Guardian->GetEnemyLabel()+TEXT(" phase two clears its old release timer and live bolts"),
			Guardian->GetBossPhase()==2 && !Guardian->IsTelegraphing() && !Guardian->ActiveTelegraph.IsValid() &&
			!World->GetTimerManager().IsTimerActive(Guardian->GuardSlamTimer) && (!IsValid(Bolt) || Bolt->IsActorBeingDestroyed()));
		const bool bStorm = Type == E::Stormcaller;
		if (Type != E::Guard)
		{
			Advance(1.2f);
			Guardian->ChooseBossAction(*Hero,.02f);
			const FVector Danger = bStorm ? FVector(0,Room.HalfExtent.Y*.789,96) : FVector(0,480,96);
			const FVector Safe(Danger.X,-Danger.Y,Danger.Z);
			TestTrue(Guardian->GetEnemyLabel()+TEXT(" marks one route only with its own warning"),
				Guardian->Pattern==(bStorm ? P::Arc : P::Vent) && Guardian->IsTelegraphing() &&
				Guardian->IsPlayerThreatened(Danger) && !Guardian->IsPlayerThreatened(Safe) &&
				(!bStorm || (!Guardian->IsPlayerThreatened(Hero->GetActorLocation()) &&
				!Guardian->IsPlayerThreatened(FVector(0,1100,96)))));
			Advance(Guardian->WindupDuration + .25f);
			Guardian->TickSpecials(*Hero,.02f);
			TestTrue(Guardian->GetEnemyLabel()+TEXT(" sustains the visible hazard throughout its active interval"),
				Guardian->bReleaseRecorded && Guardian->HasActiveHazard() && Guardian->ActionVisual && Guardian->ActionVisual->IsVisible() &&
				Guardian->ActionVisual->GetNumChildrenComponents()==14 && Guardian->PatternContains(Danger) &&
				!Guardian->PatternContains(Safe) && !Guardian->IsRecovering());
			{
				TGuardValue<double> Telemetry(Dungeon->Pressure.Start,double(World->GetTimeSeconds()));
				Dungeon->Pressure.Gap = 2.98;
				Dungeon->TickPressureSample(Room,Hero,.04f);
				TestTrue(TEXT("A released area hazard prevents a false three-second idle gap"),
					Dungeon->Pressure.Gap==0. && Dungeon->Pressure.LongGapSeconds==0.);
			}
			if (bStorm)
			{
				TestTrue(TEXT("Phase two commits exactly two tide escorts"), Guardian->bEscortsCalled &&
					Room.PendingEnemies==2 && Room.EnemyTypes.Num()==2);
				Guardian->TickDeviceOwner(World->GetTimeSeconds()+1.f);
				TestTrue(TEXT("No repeated call within the same phase"),Room.PendingEnemies==2 && Room.EnemyTypes.Num()==2);
			}
		}
		else
		{
			Guardian->SetActorLocation({-490,0,63});
			Advance(.52f);
			Guardian->ChooseBossAction(*Hero,.02f);
			TestTrue(TEXT("The second stone phase previews its step before moving"),
				Guardian->IsTelegraphing() && Guardian->Pattern==P::Step && !Guardian->IsPlayerThreatened(Hero->GetActorLocation()));
		}
		Guardian->ReceiveDamage(Guardian->MaxHealth * (First-Second) + .01f,Hero);
		TestEqual(Guardian->GetEnemyLabel()+TEXT(" enters phase three"), Guardian->GetBossPhase(),3);
		Dungeon->CancelInvalidEscorts(Room);
		TestTrue(Guardian->GetEnemyLabel()+TEXT(" withdraws every old hazard, reservation and queued escort"),
			Guardian->Pattern==P::None && !Guardian->HasActiveHazard() && !Guardian->bAttackReserved && !Guardian->ActiveTelegraph.IsValid() &&
			(!Guardian->ActionVisual || (!Guardian->ActionVisual->IsVisible() &&
			!Guardian->ActionVisual->GetChildComponent(0)->IsVisible())) && Room.PendingEnemies==0);
		if (bStorm)
		{
			Advance(2.55f);
			Guardian->TickDeviceOwner(World->GetTimeSeconds());
			TestTrue(TEXT("A new tide phase grants a single new pair"),Guardian->bEscortsCalled && Room.PendingEnemies==2);
			// Complete their normal deployment queue, then simulate both guards falling.
			Room.NextSpawnIndex = Room.EnemyTypes.Num();
			Room.PendingEnemies = 0;
			Dungeon->CancelInvalidEscorts(Room);
			Guardian->TickDeviceOwner(World->GetTimeSeconds()+6.f);
			TestTrue(TEXT("A depleted escort pair stays depleted for this phase"),Room.PendingEnemies==0 && Room.EnemyTypes.Num()==2);
		}
		else if (Type==E::IronRam)
		{
			Guardian->SetActorLocation({-490,-495,63});
			Guardian->BeginRamCharge();
			Advance(Guardian->WindupDuration+.03f);
			TestTrue(TEXT("The first iron charge reserves only its own motion"),
				Guardian->bRunnerLunging && Guardian->bFollowThrough && !Guardian->IsTelegraphing());
			Advance(1.22f);
			Guardian->TickGroundCombat(.02f,*Hero);
			TestTrue(TEXT("The second iron charge requires an independent warning and budget"),
				Guardian->IsTelegraphing() && !Guardian->bReleaseRecorded && Guardian->ActiveTelegraph.IsValid() &&
				Guardian->GuardAttackSequence==2 && Guardian->WindupDuration>=.8f);
		}
		else
		{
			Guardian->BeginGuardSlam();
			Advance(Guardian->WindupDuration+.13f);
			TestTrue(TEXT("Final stone sequence opens with a short-recovery slam"),
				!Guardian->bGuardCleave && Guardian->GetRecoveryRemaining()<.45f && !Guardian->bNextStep);
			Advance(.46f);
			Guardian->BeginGuardSlam();
			TestTrue(TEXT("The follow-up sweep has its own distinct warning"),
				Guardian->IsTelegraphing() && Guardian->bGuardCleave && Guardian->WindupAngle<=60.f);
		}
		Reset();
	}

	Dungeon->FloorNumber = 4;
	Dungeon->bFinalConfirmed = true;
	Room.Type = ERogueliteRoomType::Boss;
	auto* Core = Spawn(E::ZeroCore,{0,0,95});
	if (!Core) return false;
	Core->Tick(.016f);
	TestTrue(TEXT("The final enemy builds three real stations"),Core->WedgeParts.Num()==36);
	if (!Core->Decorations.IsValidIndex(23)) { AddError(TEXT("Incomplete core shutter model")); return false; }
	const double InitialPlateY = Core->Decorations[7]->GetRelativeLocation().Y;
	FVector GoalA = FVector::ZeroVector, GoalB = FVector::ZeroVector, GoalC = FVector::ZeroVector;
	TestFalse(TEXT("No station is available before armor cracks"),Core->GetWedgeTarget(GoalA));
	Core->ReceiveDamage(100000,Hero);
	TestTrue(TEXT("A lethal hit stops at 70 percent and lights the first station"),
		FMath::IsNearlyEqual(Core->Health,1680.f) && Core->IsDamageLocked() && Core->GetWedgeTarget(GoalA) &&
		Core->GetWedgeSafetyRemaining() >= 2.f && !Core->IsArmorExposed() && !Dungeon->NotifyEnemyDefeated(Core));
	Core->UpdateVisuals(.24f);
	const double ShutY = Core->Decorations[7]->GetRelativeLocation().Y;
	TestTrue(TEXT("Health lock darkens the spindle, closes both plates and suppresses counter signs"),
		ShutY < InitialPlateY && !Core->Decorations[19]->IsVisible() && !ShowsCounter(Core));
	Advance(.55f);
	TestTrue(TEXT("Safety countdown follows world time"),Core->GetWedgeSafetyRemaining()>3.95f &&
		Core->GetWedgeSafetyRemaining()<4.1f && !Core->RequiresWedgeRelease());
	Core->TickWedge(1.2f,true);
	TestEqual(TEXT("Remote holds are rejected"),Core->GetLockedWedges(),0);
	Hero->SetActorLocation(GoalA+FVector(0,0,96));
	Core->TickWedge(.61f,true);
	Hero->SetActorLocation(GoalA + FVector(232,0,96));
	Core->TickWedge(.45f,true);
	TestTrue(TEXT("Moving out of the ring cancels the hold with no partial credit"),
		!Core->IsWithinWedge() && Core->GetWedgeProgress()==0.f && Core->GetLockedWedges()==0);
	Hero->SetActorLocation(GoalA + FVector(0,0,208));
	Core->TickWedge(1.2f,true);
	TestFalse(TEXT("Passing overhead is not a valid wedge interaction"), Core->IsWithinWedge());
	Hero->SetActorLocation(GoalA + FVector(0,0,96));
	Core->TickWedge(.72f,true);
	Core->TickWedge(.01f,false);
	TestEqual(TEXT("Early release resets this attempt"),Core->GetWedgeProgress(),0.f);
	Core->TickWedge(.48f,true);
	Hero->OnDamageReceived.Broadcast(0.f,0.f);
	TestTrue(TEXT("A fully avoided hit preserves progress"),Core->GetWedgeProgress()>.47f);
	const float HeroVitals = Hero->GetShield() + Hero->GetHealth();
	Hero->ReceiveEnemyHit(1.f, Core);
	Core->TickWedge(1.f,true);
	TestTrue(TEXT("Real incoming damage interrupts and requires a fresh hold"),
		Hero->GetShield()+Hero->GetHealth()<HeroVitals && Core->RequiresWedgeRelease() &&
		Core->GetWedgeProgress()==0 && Core->GetLockedWedges()==0);
	Core->TickWedge(.01f,false);
	TestFalse(TEXT("Releasing the button rearms only the current wedge"),Core->RequiresWedgeRelease());
	for (int32 I=0; I<60; ++I) Core->TickWedge(1.f/60.f,true);
	TestTrue(TEXT("One second unlocks the second phase"),Core->GetBossPhase()==2 &&
		Core->GetLockedWedges()==1 && !Core->GetWedgeTarget(GoalB) && !Core->IsDamageLocked() &&
		Core->GetWedgeSafetyRemaining()==0.f && !Core->IsArmorExposed());
	Core->UpdateVisuals(.28f);
	TestTrue(TEXT("One seal retracts only the first lamp and the core powers up again"),
		!Core->Decorations[12]->IsVisible() && Core->Decorations[13]->IsVisible() &&
		Core->Decorations[14]->IsVisible() && Core->Decorations[19]->IsVisible());
	Advance(1.f);
	Core->CombatCycle = 3;
	Core->ChooseBossAction(*Hero,.02f);
	TestTrue(TEXT("Second phase beam covers the actual wedge approach"),
		Core->Pattern==P::Beam && Core->IsRay() && Core->IsPlayerThreatened(Hero->GetActorLocation()));
	Core->ReceiveDamage(100000,Hero);
	TestTrue(TEXT("A second lethal hit stops at 35 percent on the opposite side"),
		FMath::IsNearlyEqual(Core->Health,840.f) && Core->GetWedgeTarget(GoalB) && FVector::Dist2D(GoalA,GoalB)>1800 &&
		Core->Pattern==P::None && !Core->ActiveTelegraph.IsValid() && !Core->bAttackReserved &&
		Core->GetWedgeSafetyRemaining()>=2.f);
	Hero->SetActorLocation(GoalB+FVector(0,0,96));
	Core->TickWedge(1.f,true);
	TestTrue(TEXT("Third phase immediately opens a distinct final objective"),
		Core->GetBossPhase()==3 && Core->GetLockedWedges()==2 && Core->GetWedgeTarget(GoalC) &&
		FVector::Dist2D(GoalC, GoalB)>1100 && FVector::Dist2D(GoalC,GoalA)>1100);
	Core->UpdateVisuals(.28f);
	TestTrue(TEXT("The third intermission still shows a live core above one HP"),
		Core->Decorations[19]->IsVisible() && !Core->Decorations[13]->IsVisible() && Core->Decorations[14]->IsVisible());
	Core->ReceiveDamage(100000,Hero);
	Core->ReceiveDamage(100000,Hero);
	Core->UpdateVisuals(.23f);
	TestTrue(TEXT("The one-HP lock shuts and darkens the spindle again"),
		FMath::Abs(Core->Decorations[7]->GetRelativeLocation().Y-ShutY)<.01 &&
		!Core->Decorations[19]->IsVisible() && !ShowsCounter(Core));
	TestTrue(TEXT("An unsealed third wedge leaves exactly one HP"),Core->Health==1 && Core->IsAlive() && Core->IsDamageLocked());
	Hero->SetActorLocation(GoalC+FVector(0,0,96));
	TestTrue(TEXT("An incomplete third lock cannot signal victory"),
		!Dungeon->NotifyEnemyDefeated(Core) && !Dungeon->bFinalDefeated && !Core->IsArmorExposed());
	Advance(Core->GetWedgeSafetyRemaining()+.08f);
	Core->CombatCycle = 4;
	Core->ChooseBossAction(*Hero,.02f);
	TestTrue(TEXT("Final leg shows its path before moving"), Core->Pattern==P::Leg &&
		Core->IsTelegraphing() && Core->IsPlayerThreatened(Hero->GetActorLocation()) && Core->WindupDuration>=1.f);
	Advance(Core->WindupDuration+.12f);
	Core->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("The moving leg has an active collision interval and articulated model"),
		Core->bReleaseRecorded && Core->HasActiveHazard() && Core->ActionVisual && Core->ActionVisual->IsVisible() &&
		Core->ActionVisual->GetNumChildrenComponents()>=8 && Core->IsStaggerProtected());
	Core->TickWedge(.84f,true);
	Hero->OnDamageReceived.Broadcast(0.f,1.f);
	Core->TickWedge(.2f,false);
	TestEqual(TEXT("A cancelled final attempt never removes previous wedges"),Core->GetLockedWedges(),2);
	for (int32 I=0; I<30; ++I) Core->TickWedge(1.f/30.f,true);
	TestTrue(TEXT("Third lock grants at least four seconds of exposure"),Core->GetLockedWedges()==3 &&
		!Core->IsDamageLocked() && Core->IsArmorExposed() && Core->GetRecoveryRemaining()>=3.999f &&
		Core->GetWedgeSafetyRemaining()>=3.999f && Core->Pattern==P::None && !Core->bAttackReserved &&
		Core->ActionVisual && !Core->ActionVisual->IsVisible() && !Dungeon->bFinalDefeated);
	Core->UpdateVisuals(.07f);
	const double MovingY = Core->Decorations[7]->GetRelativeLocation().Y;
	Core->UpdateVisuals(.28f);
	const double OpenY = Core->Decorations[7]->GetRelativeLocation().Y;
	TestTrue(TEXT("The last seal animates both shutters apart and exposes the real head"),
		MovingY>ShutY && OpenY>MovingY && OpenY>InitialPlateY+20. &&
		FMath::Abs(Core->Decorations[2]->GetRelativeLocation().Y+OpenY)<.01 &&
		!Core->Decorations[14]->IsVisible() && Core->Decorations[19]->IsVisible() &&
		Core->HeadMesh->GetCollisionEnabled()==ECollisionEnabled::QueryOnly);
	Advance(4.1f);
	TestTrue(TEXT("After the free opening armor stays down until lethal damage"),
		Core->GetWedgeSafetyRemaining()==0.f && Core->IsArmorExposed() && !Core->IsDamageLocked());
	const int32 BeforeDeath = Mode->GetKillCount();
	Core->ReceiveDamage(10,Hero);
	Core->ReceiveDamage(10,Hero);
	TestTrue(TEXT("Exactly one core defeat is accepted and removes all hazard actors"),
		!Core->IsAlive() && Core->WedgeParts.IsEmpty() && !Core->GetWedgeTarget(GoalC) &&
		Dungeon->bFinalDefeated && Mode->GetKillCount()==BeforeDeath+1 && !Dungeon->NotifyEnemyDefeated(Core));
	Core->AnimateCoreShutdown(.62f);
	TestTrue(TEXT("The mechanical collapse extinguishes the core and both arms without another victory"),
		!Core->GetActorEnableCollision() && !Core->Decorations[6]->IsVisible() && !Core->Decorations[11]->IsVisible() &&
		!Core->Decorations[19]->IsVisible() && Core->HeadMesh->GetRelativeLocation().Z<22 &&
		Mode->GetKillCount()==BeforeDeath+1 && !Dungeon->NotifyEnemyDefeated(Core));
	return true;
}

#endif
