#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteMVP.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "AIController.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoguePracticeTest, "Roguelite.Encounters.PracticeCounters",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRoguePracticeTest::RunTest(const FString&)
{
	using E = ERogueliteEnemyType;
	using P = ARogueliteEnemy::EPattern;
	using D = ARogueliteEnemy::EDevice;
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) { Fixture.ForwardErrorMessages(this); return false; }
	auto* World = Fixture.GetTestWorld();
	World->GetWorldSettings()->DefaultGameMode = ARogueliteGameMode::StaticClass();
	World->SetGameMode(FURL());
	auto* Mode = World->GetAuthGameMode<ARogueliteGameMode>();
	auto* Floor = World->SpawnActor<AActor>();
	auto* Hero = World->SpawnActor<ARoguelitePlayerCharacter>(FVector(0,0,96),FRotator::ZeroRotator);
	auto* PC = World->SpawnActor<APlayerController>();
	const FVector Home(-520,0,95);
	auto* Dummy = World->SpawnActor<ARogueliteEnemy>(Home,FRotator::ZeroRotator);
	if (!Floor || !Mode || !Hero || !PC || !Dummy) { AddError(TEXT("Missing practice fixture")); return false; }
	World->AddController(PC);
	PC->Possess(Hero);
	auto* Surface = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Surface);
	Floor->AddInstanceComponent(Surface);
	Surface->InitBoxExtent({2200,2200,50});
	Surface->SetCollisionProfileName(TEXT("BlockAll"));
	Surface->SetCollisionObjectType(ECC_WorldStatic);
	Surface->RegisterComponent();
	Floor->SetActorLocation({0,0,-50});
	const float Health = Hero->GetHealth(), Shield = Hero->GetShield();
	const int32 Gold = Hero->GetGold(), XP = Hero->GetExperience(), Kills = Mode->GetKillCount();
	const int32 Burst = Hero->GetBurstCharge(), Parry = Hero->GetDeflectedCount();
	// Advance the real world clock before querying hit, poise, marker or pose
	// state. In particular, do not rely on a timer firing at a rounded instant.
	auto To = [&](float Time)
	{
		const double Before = World->GetTimeSeconds();
		World->TimeSeconds = FMath::Max(Before+.001,double(Time)+.001);
		const float Now = World->GetTimeSeconds();
		World->DeltaTimeSeconds = FMath::Min(.12f,float(Now-Before));
		Dummy->TickDebuffs(Now,World->DeltaTimeSeconds);
		Dummy->TickPreview(Now);
		Dummy->UpdateVisuals(World->DeltaTimeSeconds);
	};
	auto Start = [&](E Type)
	{
		Hero->SetActorLocation({0,0,96});
		Dummy->PreviewSpecies(Type);
		To(Dummy->NextPreview);
		TestTrue(Dummy->GetEnemyLabel()+TEXT(" has a live, harmless instruction"),
			Dummy->IsTelegraphing() && !Dummy->bAttackReserved && !Dummy->GetPracticePrompt().IsEmpty() &&
			Dummy->GetPracticePrompt().Len()<=22);
	};
	auto Release = [&]()
	{
		To(Dummy->NextPreview);
		TestFalse(Dummy->GetEnemyLabel()+TEXT(" reached its advertised release"),Dummy->IsTelegraphing());
		if (Dummy->Practice.ContactAt >= 0.f)
		{
			TestTrue(TEXT("The practice mark remains through the extension"),Dummy->HasVisibleWarning() && !Dummy->IsRecovering());
			To(Dummy->Practice.ContactAt);
			TestFalse(TEXT("The ground mark clears on practice impact"),Dummy->HasVisibleWarning());
		}
	};
	auto Safe = [&]()
	{
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It)
			if (!It->IsActorBeingDestroyed()) return false;
		return Dummy->IsAlive() && Dummy->IsTrainingDummy() && !Dummy->bAttackReserved &&
			!Dummy->CanSummonEscorts() && !Dummy->IsVisibleHazardAt(Hero->GetActorLocation()) &&
			Hero->GetHealth()==Health && Hero->GetShield()==Shield && Hero->GetGold()==Gold &&
			Hero->GetExperience()==XP && Mode->GetKillCount()==Kills && Hero->GetBurstCharge()==Burst &&
			Hero->GetDeflectedCount()==Parry;
	};
	auto Dismantle = [&](D Kind)
	{
		auto* Device = Dummy->Mechanism.Get();
		if (!TestTrue(TEXT("Only the player can strike the temporary, non-rewarding mechanism"),
			Device && Device->IsTrainingDummy() && Device->IsDevice() && !Device->IsSpeciesPreview() &&
			Device->CanTakeCombatHit() && Device->DeviceKind==Kind && !Device->CanSummonEscorts() &&
			Device->GetOwner()==Dummy && !Device->GetController() && Device->AutoPossessAI==EAutoPossessAI::Disabled)) return false;
		if (Kind==D::PracticeWedge && Dummy->GetLockedWedges()==0)
		{
			auto* AI = World->SpawnActor<AAIController>();
			if (!TestNotNull(TEXT("An initialized practice wedge can be handed back by an AI"),AI)) return false;
			AI->Possess(Device);
			if (!TestTrue(TEXT("The AI has taken ownership of the rehearsal pawn"),
				Device->GetController()==AI && Device->GetOwner()==AI)) return false;
			Device->ConfigureDevice(*Dummy,Kind);
		}
		Device->UpdateDevice(World->GetTimeSeconds());
		if (!TestTrue(TEXT("The device survives its first update with its original owner and hit eligibility"),
			Dummy->Mechanism.Get()==Device && !Device->GetController() && Device->GetOwner()==Dummy &&
			!Device->IsActorBeingDestroyed() && Device->IsTrainingDummy() && Device->CanTakeCombatHit())) return false;
		Device->ReceiveDamage(0.f,Hero);
		Device->ReceiveDamage(100.f,Dummy);
		if (!TestTrue(TEXT("Invalid hits do not remove the device"),Dummy->Mechanism.Get()==Device)) return false;
		Device->ReceiveDamage(1.f,Hero);
		return TestTrue(TEXT("One positive weapon hit clears only the projection"),
			!Dummy->Mechanism.IsValid() && (!IsValid(Device) || Device->IsActorBeingDestroyed()) &&
			Dummy->HasPracticeSuccess() && Safe());
	};

	Start(E::Grunt);
	Release();
	TestFalse(TEXT("Standing at a distance is not a successful dodge"),Dummy->HasPracticeSuccess());
	To(Dummy->StrikeStarted+.21f);
	Dummy->ReceiveDamage(1000,Hero);
	TestTrue(TEXT("An actual counterstrike lands during the real grunt recovery"),
		Dummy->HasPracticeSuccess() && Dummy->GetHealth()==Dummy->GetMaxHealth() &&
		FMath::IsNearlyEqual(Dummy->RecoveryUntil-Dummy->StrikeStarted,.07f+RogueEnemyV8::Attack(E::Grunt).MissRecovery,.01f) && Safe());
	Start(E::Runner);
	const FVector DashFrom = Dummy->SlamOrigin;
	Hero->SetActorLocation(DashFrom+FVector(105,0,34));
	To(Dummy->AttackStarted+.2f);
	TestTrue(TEXT("A rehearsal scout threatens the displayed cone, not a broad strip behind and around its shoulders"),
		Dummy->Practice.bInPath && Dummy->InWarningArea(Hero->GetActorLocation()) &&
		!Dummy->InWarningArea(DashFrom+FVector(135,100,34)) && !Dummy->InWarningArea(DashFrom+FVector(-90,0,34)));
	Release();
	To(Dummy->StrikeStarted+.018f);
	TestTrue(TEXT("The first 50 ms of a practice lunge are also harmless"),Dummy->bRunnerLunging && !Dummy->Practice.bTouched);
	To(Dummy->StrikeStarted+.082f);
	TestTrue(TEXT("The next sweep reaches the player at the rehearsed timing"),Dummy->Practice.bTouched && Safe());
	To(Dummy->StrikeStarted+.21f);
	TestTrue(TEXT("Remaining in the sector never awards a successful dodge"),
		!Dummy->bRunnerLunging && !Dummy->HasPracticeSuccess() && Safe());
	const auto Part = [&](int32 Index)
	{
		return Dummy->Decorations.IsValidIndex(Index) && IsValid(Dummy->Decorations[Index])
			? Dummy->Decorations[Index]->GetRelativeLocation() : FVector::ZeroVector;
	};
	Start(E::RuinsMite);
	To(Dummy->AttackStarted+.85f*Dummy->WindupDuration);
	TestTrue(TEXT("Two mandibles open before the bite"),Part(2).Y< -30 && Part(4).Y>30);
	Release();
	To(Dummy->StrikeStarted+.065f);
	TestTrue(TEXT("The jaws snap shut during the real forward sweep"),
		Dummy->bRunnerLunging && Part(2).X>45 && Part(4).X>45 && Part(4).Y-Part(2).Y<20 && Safe());
	Start(E::GateRoller);
	const FVector Axle = Dummy->GetActorLocation();
	const FVector Tread = Part(2);
	To(Dummy->AttackStarted+.75f*Dummy->WindupDuration);
	TestTrue(TEXT("Both wheels stay still during a stationary forecast"),
		Tread.X>45 && Part(2).Equals(Tread,.01) && FMath::IsNearlyZero(Dummy->WheelDegrees));
	Release();
	To(Dummy->StrikeStarted+.105f);
	const double Rolled = FVector::Dist2D(Axle,Dummy->GetActorLocation());
	TestTrue(TEXT("The track turns by signed distance over wheel radius"),
		Rolled>75. && Part(2).Z<Tread.Z-20. && Part(10).Z< -26. &&
		FMath::Abs(Dummy->WheelDegrees-FMath::RadiansToDegrees(Rolled/(46.*Dummy->VisualBaseScale.X)))<.1 && Safe());
	Start(E::TwinRoller);
	TestTrue(TEXT("The guide on the committed bank rises first"),
		Dummy->Pattern==P::Roll && Part(23).Z>Part(22).Z+15);
	Release();
	To(Dummy->StrikeStarted+.37f);
	TestTrue(TEXT("The bank guide stays committed while the remote drum moves"),
		Dummy->ActionVisual && Dummy->ActionVisual->IsVisible() && Part(23).Z>Part(22).Z+15 && Safe());
	Start(E::Bulwark);
	float Damage = 100, Stagger = 16;
	Dummy->AdjustPracticeHit(Hero,Damage,Stagger);
	TestTrue(TEXT("Shielded front shows the true twenty percent mitigation"),FMath::IsNearlyEqual(Damage,80.f) && Stagger==16);
	Hero->SetActorLocation({-670,0,96});
	Damage = 100;
	Dummy->AdjustPracticeHit(Hero,Damage,Stagger);
	Dummy->ReceiveDamage(100.f,Hero);
	TestTrue(TEXT("A flank deals full damage and earns only local feedback"),Damage==100 && Dummy->HasPracticeSuccess() && Safe());
	const auto ClearDeviceView = [&]()
	{
		const auto* Device = Dummy->Mechanism.Get();
		if (!Device) return false;
		const FVector Axis = Dummy->Practice.SupportAxis;
		const FVector Side(-Axis.Y,Axis.X,0);
		for (const auto& Ally : Dummy->Practice.Allies)
		{
			if (!Ally.IsValid() || !Ally->IsVisible()) return false;
			const FVector Offset = Ally->GetComponentLocation()-Device->GetActorLocation();
			if (FMath::Abs(FVector::DotProduct(Offset,Side))<115.) return false;
		}
		return true;
	};
	Start(E::BannerBulwark);
	Release();
	Damage = 100;
	Dummy->AdjustPracticeHit(Hero,Damage,Stagger);
	TestTrue(TEXT("The rehearsal guard visibly shares frontal damage"),
		ClearDeviceView() &&
		Dummy->Decorations.IsValidIndex(7) && Dummy->Decorations[7]->GetRelativeScale3D().X>.44 &&
		FMath::IsNearlyEqual(Damage,44.f,.01f) && Dummy->LinkVisual && Dummy->LinkVisual->IsVisible() &&
		Dummy->Practice.Allies[0].IsValid() && Dummy->Practice.Allies[1].IsValid());
	if (!Dismantle(D::Flag)) return false;
	Dummy->UpdateVisuals(.01f);
	TestTrue(TEXT("A shattered field flag folds the matching pennant"),
		Dummy->Decorations.IsValidIndex(7) && Dummy->Decorations[7]->GetRelativeScale3D().X<.13);
	Damage = 100;
	Dummy->AdjustPracticeHit(Hero,Damage,Stagger);
	TestTrue(TEXT("The shield stays in effect when sharing ends"),FMath::IsNearlyEqual(Damage,80.f) &&
		Dummy->LinkVisual && !Dummy->LinkVisual->IsVisible() && Dummy->Practice.Allies[0].IsValid() &&
		Dummy->Practice.Allies[1].IsValid() && !Dummy->Practice.Allies[0]->IsVisible() && !Dummy->Practice.Allies[1]->IsVisible());
	Start(E::Riveter);
	TestTrue(TEXT("The visible hub and its warning share one off-centre position that still threatens the learner"),
		Dummy->Mechanism.IsValid() && Dummy->Mechanism->CanTakeCombatHit() &&
		FVector::Dist2D(Dummy->PatternEnd,Dummy->Mechanism->GetActorLocation())<.1 &&
		FMath::Abs(Dummy->PatternEnd.Y-Hero->GetActorLocation().Y)>110. &&
		Dummy->PatternContains(Hero->GetActorLocation()) && Dummy->InWarningArea(Hero->GetActorLocation()));
	if (!Dismantle(D::Spikes)) return false;
	TestTrue(TEXT("Breaking the rivet cancels the unresolved warning and all teeth"),!Dummy->IsTelegraphing() &&
		Dummy->Pattern==P::None && !Dummy->ActiveTelegraph.IsValid() && Dummy->AdditionalWarnings.IsEmpty());
	Start(E::MistMage);
	Release();
	if (!TestTrue(TEXT("Fog has its own distant silhouette"),Dummy->Mechanism.IsValid() &&
		Dummy->Practice.Allies[0].IsValid() && !Dummy->Practice.bDimmed)) return false;
	const FVector LampPoint = Dummy->Mechanism->GetActorLocation();
	Hero->SetActorLocation({LampPoint.X,LampPoint.Y,96});
	To(Dummy->StrikeStarted+.19f);
	TestTrue(TEXT("Entering the lamp circle dims the silhouette, never the player or the caster"),
		Dummy->Practice.bDimmed && Dummy->FoggedUntil<0 && Safe());
	if (!Dismantle(D::Lamp)) return false;
	TestTrue(TEXT("Extinguishing a practice lamp immediately restores its witness"),
		!Dummy->Practice.bDimmed && Dummy->Practice.Allies[0].IsValid() && Dummy->Practice.Allies[0]->IsVisible());
	Start(E::DeepLantern);
	Release();
	TestTrue(TEXT("The two raised lamps announce the pending escort pair"), Part(9).Z>75 && Part(10).Z>75);
	if (!Dismantle(D::Lamp)) return false;
	Dummy->UpdateVisuals(.01f);
	TestTrue(TEXT("Both guide lamps retract when the call is prevented"), Part(9).Z<65 && Part(10).Z<65);
	To(Dummy->StrikeStarted + 3.4f);
	TestTrue(TEXT("A broken practice lamp cannot call even projected allies"),!Dummy->bEscortsCalled && Safe());
	Start(E::DeepLantern);
	Release();
	To(Dummy->Practice.NextPair);
	TestTrue(TEXT("An intact lamp projects two unarmed escorts without enrolling real actors"),
		ClearDeviceView() &&
		Part(9).Z<65 && Part(10).Z<65 &&
		Dummy->bEscortsCalled && Dummy->Practice.Allies[0].IsValid() && Dummy->Practice.Allies[1].IsValid() &&
		Dummy->Practice.Allies[0]->GetCollisionEnabled()==ECollisionEnabled::NoCollision && Safe());
	if (!Dismantle(D::Lamp)) return false;
	Start(E::MasterMender);
	Release();
	if (!TestTrue(TEXT("Two repair recipients are projected during the channel"),Dummy->Practice.LinkIndex==0 &&
		Part(5).Z>Part(3).Z+10 && Part(10).Z>Part(9).Z+10 &&
		Dummy->Pattern==P::Repair && Dummy->LinkVisual && Dummy->LinkVisual->IsVisible() &&
		Dummy->Practice.Allies[1].IsValid())) return false;
	const FVector FirstLine = Dummy->LinkVisual->GetComponentLocation();
	To(Dummy->PatternUntil);
	To(Dummy->NextPreview);
	TestTrue(TEXT("The next repair line changes sides"),Dummy->Practice.LinkIndex==1 &&
		Part(3).Z>Part(5).Z+10 && Part(9).Z>Part(10).Z+10 &&
		FVector::Dist2D(FirstLine,Dummy->LinkVisual->GetComponentLocation())>100);
	Release();
	Dummy->AddStagger(150);
	TestTrue(TEXT("An actual poise break instantly severs the rehearsal channel"),Dummy->Pattern==P::None &&
		Dummy->IsStaggered() && Dummy->HasPracticeSuccess() && !Dummy->LinkVisual->IsVisible() && Safe());

	Dummy->PreviewSpecies(E::WaterAmbusher);
	TestFalse(TEXT("A submerged projection cannot be scored"),Dummy->CanTakeCombatHit());
	To(Dummy->NextPreview);
	Release();
	To(Dummy->StrikeStarted+.22f);
	TestTrue(TEXT("The ambusher surfaces, moves and opens a reachable counter"),
		Dummy->CanTakeCombatHit() && Dummy->IsRecovering() && FVector::Dist2D(Home,Dummy->GetActorLocation())>100 && Safe());

	Hero->SetActorLocation({-170,0,96});
	Dummy->PreviewSpecies(E::MoltenRam);
	To(Dummy->NextPreview);
	if (!TestTrue(TEXT("The practice furnace has a visible non-blocking backstop"),
		Dummy->Practice.Stop.IsValid() && Dummy->Practice.Stop->GetCollisionEnabled()==ECollisionEnabled::NoCollision &&
		Dummy->Practice.bInPath && !Dummy->InWarningArea({0,0,96}) && !Dummy->IsArmorExposed())) return false;
	Hero->SetActorLocation({0,360,96});
	Release();
	To(Dummy->StrikeStarted+.21f);
	TestTrue(TEXT("The physical ram travels the advertised line before opening"),Dummy->bRunnerLunging &&
		FVector::Dist2D(Dummy->GetActorLocation(),Home)>180 && !Dummy->IsArmorExposed());
	To(Dummy->StrikeStarted+.7f);
	Stagger = 75;
	Dummy->AdjustPracticeHit(Hero,Damage,Stagger);
	TestTrue(TEXT("A dodge followed by board impact opens a complete 1.8 second weak point"),
		Dummy->HasPracticeSuccess() && Dummy->IsArmorExposed() && Stagger==150 &&
		FMath::IsNearlyEqual(Dummy->GetRecoveryRemaining(),1.8f,.01f));
	Dummy->AddStagger(75);
	TestTrue(TEXT("The displayed doubled stagger also applies to the actual training target"),Dummy->IsStaggered() && Safe());

	Start(E::HoverArcher);
	const FVector Perch = Dummy->AirEndpoint, OriginalAim = Dummy->GroundTelegraphLocation;
	const FVector PerchedAbove = Dummy->GetActorLocation();
	Hero->SetActorLocation({0,235,96});
	To(Dummy->AttackStarted+.22f);
	const FVector Locked = Dummy->SlamOrigin, Mark = Dummy->GroundTelegraphLocation;
	TestTrue(TEXT("An early sidestep moves the live rehearsal aim at the capped turn rate, without dragging the perch"),
		Mark.Y>75. && Mark.Y<130. && FVector::Dist2D(OriginalAim,Mark)>70. &&
		FVector::Dist2D(Mark,Locked)<.1 && Dummy->AttackDirection.Rotation().Yaw<=10.81 &&
		Dummy->AirEndpoint.Equals(Perch,.01) && Dummy->GetActorLocation().Equals(PerchedAbove,.01));
	Hero->SetActorLocation({0,-350,96});
	To(Dummy->AttackStarted+.775f*Dummy->WindupDuration);
	TestTrue(TEXT("After half windup only the firing height changes"),
		Dummy->SlamOrigin.Equals(Locked,.01) && Dummy->GroundTelegraphLocation.Equals(Mark,.01) &&
		Dummy->AirEndpoint.Equals(Perch,.01) && Dummy->GetActorLocation().Z<PerchedAbove.Z-12.);
	Release();
	TestTrue(TEXT("The harmless projectile actually leaves the folded pose through the locked target"),
		Dummy->Practice.Directions.Num()==1 &&
		Dummy->Practice.Directions[0].Equals((Locked-Dummy->Practice.Muzzle).GetSafeNormal(),.001) &&
		FMath::IsNearlyEqual(PerchedAbove.Z-Dummy->Practice.Muzzle.Z,73.,.1) && Safe());
	To(Dummy->StrikeStarted+.49f);
	TestTrue(TEXT("The archer lands at its original short ring and leaves the full low opening"),
		Dummy->IsInAirRecovery() && Dummy->GetActorLocation().Equals(Perch,.1) &&
		FMath::IsNearlyEqual(Dummy->GetRecoveryRemaining(),1.8f,.01f) && Safe());

	Start(E::WindAlpha);
	const FVector LockedDive = Dummy->AirEndpoint;
	To(Dummy->AttackStarted+.84f*Dummy->WindupDuration);
	TestTrue(TEXT("The first gold vane tracks the first committed dive"),Part(0).Z>Part(1).Z+8);
	TestTrue(TEXT("Only the real dive height is vulnerable at the marked point"),
		Dummy->Practice.bInPath && Dummy->InWarningArea(LockedDive+FVector(0,0,114)) &&
		!Dummy->InWarningArea(LockedDive+FVector(0,0,115)));
	Hero->SetActorLocation(LockedDive+FVector(0,0,116));
	Release();
	To(Dummy->StrikeStarted+.49f);
	TestTrue(TEXT("Vertical clearance earns the same safe response as moving outside the circle"),
		Dummy->IsInAirRecovery() && Dummy->HasPracticeSuccess() && !Dummy->Practice.bTouched && Safe());
	TestTrue(TEXT("The raised opposite vane warns of the short follow-up"),Part(1).Z>Part(0).Z+10);
	To(Dummy->NextPreview);
	To(Dummy->AttackStarted+.84f*Dummy->WindupDuration);
	TestTrue(TEXT("The second dive comes with its own warning and vane"),
		Dummy->DiveNumber==2 && Dummy->IsTelegraphing() && Part(1).Z>Part(0).Z+8 && Safe());
	Hero->SetActorLocation({Home.X,Home.Y,96});
	Dummy->PreviewSpecies(E::WindDiver);
	To(Dummy->NextPreview);
	TestTrue(TEXT("A player directly under a flier gets the real warning below them without an invented forward offset"),
		Dummy->Practice.bInPath && FVector::Dist2D(Dummy->AirEndpoint,Hero->GetActorLocation())<.1 &&
		!Dummy->AttackDirection.IsNearlyZero());
	Release();
	To(Dummy->StrikeStarted+.49f);
	TestTrue(TEXT("Remaining under the dive registers the contact without damage or dodge credit"),
		Dummy->Practice.bTouched && !Dummy->HasPracticeSuccess() && Safe());

	Start(E::Stormcaller);
	Release();
	if (!TestTrue(TEXT("Five safe moving projections replace damaging fan actors"),
		Dummy->Practice.Directions.Num()==5 && Dummy->Practice.Bolts[2].IsValid() && Safe())) return false;
	To(Dummy->StrikeStarted+.27f);
	const auto* PracticeBolt = Cast<UInstancedStaticMeshComponent>(Dummy->Practice.Bolts[2].Get());
	TestTrue(TEXT("The middle bolt flies at combat speed and cannot participate in collision"),
		PracticeBolt && PracticeBolt->GetInstanceCount()==RogueBoltShape::PartCount &&
		PracticeBolt->PerInstanceSMCustomData.Num()==RogueBoltShape::PartCount*6 &&
		Dummy->Practice.Bolts[2]->IsVisible() && Dummy->Practice.Bolts[2]->GetCollisionEnabled()==ECollisionEnabled::NoCollision &&
		FMath::IsNearlyEqual(float(FVector::Dist(Dummy->Practice.Muzzle,Dummy->Practice.Bolts[2]->GetComponentLocation())),185.f,3.f));
	To(Dummy->NextPreview);
	TestTrue(TEXT("Ring warning follows the fan and uses twelve spokes"),Dummy->bRingVolley && Dummy->AdditionalWarnings.Num()==11);
	Release();
	TestTrue(TEXT("The live ring rehearsal also has twelve harmless moving heads"),
		Dummy->Practice.Directions.Num()==12 && Dummy->Practice.Bolts.Num()==12 && Safe());
	To(Dummy->NextPreview);
	TestTrue(TEXT("Phase two rehearses the bank warning after both volleys"),Dummy->Pattern==P::Arc &&
		Dummy->BossPhase==2 && Dummy->WindupDuration>=1.19f && Dummy->Practice.Directions.IsEmpty());
	Release();
	To(Dummy->StrikeStarted+2.75f);
	TestTrue(TEXT("The safe practice arc persists through the advertised interval"),
		Dummy->Pattern==P::Arc && Dummy->AreaBoundary.IsValid() && Dummy->ActionVisual &&
		Dummy->ActionVisual->IsVisible() && !Dummy->HasActiveHazard() && Safe());
	To(Dummy->PatternUntil);
	TestTrue(TEXT("The practice arc fully retracts"),!Dummy->AreaBoundary.IsValid() && Dummy->Pattern==P::None &&
		Dummy->ActionVisual && !Dummy->ActionVisual->IsVisible());

	Start(E::IronRam);
	Release();
	To(Dummy->StrikeStarted+.68f);
	To(Dummy->NextPreview);
	TestTrue(TEXT("The training ram follows the first charge with its own sweep"),Dummy->bGuardCleave && Dummy->IsTelegraphing());
	Release();
	To(Dummy->NextPreview);
	TestTrue(TEXT("The forge lesson forecasts one furnace jet"),Dummy->Pattern==P::Vent && Dummy->WindupDuration>=1.09f);
	Release();
	To(Dummy->StrikeStarted+.31f);
	TestTrue(TEXT("Both pressure valves open while the forge jet is active"),
		Dummy->AreaBoundary.IsValid() && Part(12).Z>75 && Part(13).Z>75 && Safe());
	To(Dummy->PatternUntil);
	TestTrue(TEXT("Both valves retract with the jet"),!Dummy->AreaBoundary.IsValid() && Part(12).Z<64 && Part(13).Z<64);
	To(Dummy->NextPreview);
	TestTrue(TEXT("The double charge starts with a new full warning"),Dummy->bFollowThrough &&
		Dummy->IsTelegraphing() && Dummy->WindupDuration>=.94f);
	Release();
	To(Dummy->StrikeStarted+.71f);
	TestTrue(TEXT("The intermediate recovery precedes a separately aimed second lane"),
		FMath::IsNearlyEqual(Dummy->GetRecoveryRemaining(),.48f,.01f));
	To(Dummy->NextPreview);
	TestTrue(TEXT("The second charge does not move until its own warning finishes"),
		!Dummy->bFollowThrough && Dummy->BossPhase==3 && Dummy->HasVisibleWarning() &&
		!Dummy->bRunnerLunging && Dummy->WindupDuration>=.94f && Safe());

	Start(E::ZeroCore);
	TestTrue(TEXT("Core opens with a circle, not a late-phase piston"),Dummy->BossPhase==1 &&
		Dummy->bGuardSlamTelegraph && !Dummy->bGuardCleave && Dummy->Pattern==P::None);
	Release();
	To(Dummy->NextPreview);
	TestTrue(TEXT("The smaller practice sweep keeps the complete live core arc"),
		Dummy->bGuardCleave && Dummy->bGuardSlamTelegraph && Dummy->WindupAngle==67.f &&
		Dummy->InWarningArea(Dummy->SlamOrigin+FRotator(0,60,0).Vector()*245.) &&
		!Dummy->InWarningArea(Dummy->SlamOrigin+FRotator(0,71,0).Vector()*245.));
	Release();
	for (int32 Wedge=0; Wedge<3; ++Wedge)
	{
		To(Dummy->RecoveryUntil+.03f);
		FVector RealTarget;
		float ScoredDamage = 30.f, ScoredStagger = 15.f;
		Dummy->AdjustPracticeHit(Hero,ScoredDamage,ScoredStagger);
		if (!TestTrue(TEXT("The projected plate locks its body and explicitly distinguishes camp and run controls"),
			Dummy->IsDamageLocked() && !Dummy->CanTakeCombatHit() && !Dummy->GetWedgeTarget(RealTarget) &&
			Dummy->GetPracticePrompt()==TEXT("演练击中楔标，实战长按锁楔") && ScoredDamage==0 && ScoredStagger==0 &&
			Dummy->WedgeParts.IsEmpty() && Dummy->GetWedgeProgress()==0)) return false;
		Dummy->ReceiveDamage(100000,Hero);
		TestTrue(TEXT("A direct body attack cannot bypass the projected plate"),Dummy->GetLockedWedges()==Wedge && Safe());
		if (!Dismantle(D::PracticeWedge)) return false;
		TestTrue(TEXT("One strike on the marked wedge advances the demonstration only"),
			Dummy->GetLockedWedges()==Wedge+1 && Dummy->CanTakeCombatHit() && !Dummy->IsDamageLocked() && Safe());
		if (Wedge == 0)
		{
			To(Dummy->NextPreview);
			Release();
			TestTrue(TEXT("Second phase opens with the fan"),Dummy->BossPhase==2 && Dummy->Practice.Directions.Num()==5);
			To(Dummy->NextPreview);
			TestTrue(TEXT("A distinct cross-sector beam follows the fan"),Dummy->Pattern==P::Beam && Dummy->IsTelegraphing());
			Release();
		}
		else if (Wedge == 1)
		{
			To(Dummy->NextPreview);
			TestTrue(TEXT("The projected third phase marks a complete piston lane"),Dummy->BossPhase==3 && Dummy->Pattern==P::Leg);
			Release();
			To(Dummy->StrikeStarted+.42f);
			TestTrue(TEXT("The claw actually moves without becoming a combat threat"),Dummy->ActionVisual &&
				Dummy->ActionVisual->IsVisible() && Dummy->ActionVisual->GetNumChildrenComponents()>=8 &&
				FVector::Dist2D(Dummy->PatternStart,Dummy->ActionVisual->GetComponentLocation())>180 && Safe());
			To(Dummy->PatternUntil);
			TestTrue(TEXT("The entire claw retracts before the third practice lock"),
				Dummy->Pattern==P::None && Dummy->ActionVisual && !Dummy->ActionVisual->IsVisible());
		}
	}
	TestTrue(TEXT("Practice exposure lasts four seconds with no real victory event"),
		Dummy->IsArmorExposed() && Dummy->GetRecoveryRemaining()>=3.99f && !Mode->IsRunOver() && Safe());
	To(Dummy->RecoveryUntil+.03f);
	TestTrue(TEXT("The next demonstration starts from intact phase one"),
		!Dummy->IsArmorExposed() && Dummy->GetLockedWedges()==0 && Dummy->BossPhase==1 && Dummy->IsTelegraphing());

	Start(E::MistMage);
	Release();
	TWeakObjectPtr<ARogueliteEnemy> OldLamp = Dummy->Mechanism;
	if (!TestTrue(TEXT("There is a live practice lamp to clean up"),OldLamp.IsValid())) return false;
	Start(E::ForgeCharger);
	Release();
	To(Dummy->StrikeStarted+.2f);
	Dummy->ConfigureTrainingDummy();
	TestTrue(TEXT("Rapid lesson changes remove devices, stops, lanes, timers and the charge displacement"),
		!OldLamp.IsValid() && Dummy->GetActorLocation().Equals(Home,.01) && !Dummy->IsSpeciesPreview() &&
		!Dummy->IsTelegraphing() && Dummy->Practice.Directions.IsEmpty() && !Dummy->Practice.Stop.IsValid() &&
		!Dummy->bRunnerLunging && Dummy->GetRecoveryRemaining()==0 && !Dummy->IsStaggerProtected() &&
		!Dummy->HasPracticeSuccess() && !Dummy->ActiveTelegraph.IsValid() && Dummy->AdditionalWarnings.IsEmpty() &&
		!Dummy->Mechanism.IsValid() && Safe());
	return !HasAnyErrors();
}

#endif
