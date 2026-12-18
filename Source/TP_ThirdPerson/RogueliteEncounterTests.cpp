#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteHostileProjectile.h"
#include "AIController.h"
#include "RoguelitePresentation.h"
#include "RogueliteEffectPool.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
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
		const FVector FlightPath = FRotator(-24,36,0).Vector();
		Bolt->Launch(nullptr,FlightPath,700.f,4.f);
		const auto* Shape = Cast<UInstancedStaticMeshComponent>(Bolt->GetRootComponent());
		if (!Shape || Shape->PerInstanceSMCustomData.Num()!=6*RogueBoltShape::PartCount)
		{
			AddError(TEXT("Missing projectile instance pigments"));
			return false;
		}
		auto Dye = [Shape](int32 Part)
		{
			const auto& Data = Shape->PerInstanceSMCustomData;
			return FLinearColor(Data[Part*6],Data[Part*6+1],Data[Part*6+2]);
		};
		FTransform Core, Tip, Shaft, Left, Right, WorldTip, WorldShaft;
		TestTrue(TEXT("One legible swept head, dark rim and forward tip use the active palette"),
			Dye(0).Equals(Style.Bolt()) && Dye(1).Equals(Style.Border()) && Dye(2).Equals(Style.Direction()) &&
			Shape->GetInstanceTransform(0,Core) && Core.GetLocation().IsNearlyZero() &&
			Shape->GetInstanceTransform(2,Tip) && Tip.GetLocation().X>0 &&
			Shape->GetInstanceTransform(3,Shaft) && Shaft.GetLocation().X<0 &&
			Shape->GetInstanceTransform(4,Left) && Shape->GetInstanceTransform(5,Right) &&
			Left.GetLocation().Y<0 && Right.GetLocation().Y>0);
		TestTrue(TEXT("A descending shot keeps its front and tail on the physical trajectory"),
			Shape->GetInstanceTransform(2,WorldTip,true) && Shape->GetInstanceTransform(3,WorldShaft,true) &&
			FVector::DotProduct((WorldTip.GetLocation()-Bolt->GetActorLocation()).GetSafeNormal(),FlightPath)>.999 &&
			FVector::DotProduct((WorldShaft.GetLocation()-Bolt->GetActorLocation()).GetSafeNormal(),FlightPath)<-.999);
		const float Glow = Shape->PerInstanceSMCustomData[3];
		TGuardValue<bool> BoltFlash(PC->Controls.bLowFlash,true);
		RogueBoltShape::Paint(*CastChecked<UInstancedStaticMeshComponent>(Bolt->GetRootComponent()),RogueEnemySignals::Read(World));
		TestTrue(TEXT("Low flash attenuates emission without shrinking or recoloring the swept head"),
			Shape->PerInstanceSMCustomData[3]<Glow && Dye(0).Equals(Style.Bolt()) &&
			Shape->GetInstanceCount()==RogueBoltShape::PartCount);
		Bolt->Destroy();
	}
	auto* Ray = ARoguelitePresentation::ChargeLane(World,FVector::ZeroVector,Forward,970,11,970,1.f,true);
	TestTrue(TEXT("Thin volley paths leave spaces between rays and still give the travel direction"),
		Layer(Ray,13) && Layer(Ray,14) && Layer(Ray,15) && Layer(Ray,15)->GetInstanceCount()==4 &&
		!Layer(Ray,12) && Ray->GetVisiblePieceCount()==10);
	FTransform BorderLine, CenterLine, Guide;
	TestTrue(TEXT("Distant volley rail clears floor inlays and stays narrower than the swept diameter"),
		Layer(Ray,13) && Layer(Ray,14) && Layer(Ray,15) &&
		Layer(Ray,13)->GetInstanceTransform(0,BorderLine,true) &&
		Layer(Ray,14)->GetInstanceTransform(0,CenterLine,true) &&
		Layer(Ray,15)->GetInstanceTransform(0,Guide,true) &&
		CenterLine.GetScale3D().Y>=.099 && CenterLine.GetScale3D().Y<BorderLine.GetScale3D().Y &&
		BorderLine.GetScale3D().Y*100<ARogueliteHostileProjectile::Radius*2 &&
		BorderLine.GetLocation().Z>=5 && CenterLine.GetLocation().Z>BorderLine.GetLocation().Z &&
		Guide.GetLocation().Z>CenterLine.GetLocation().Z);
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
	struct FSparkSample
	{
		int32 Count = 0, Lit = 0;
		float Hit = 0.f, MinAlpha = 1.f, MaxAlpha = 0.f;
	};
	auto Sparks = [&](bool bLow, float Height)
	{
		// Snapshot each style under test. A preceding palette or projectile
		// check must not supply either side of the brightness comparison.
		TGuardValue<bool> SparkFlash(PC->Controls.bLowFlash,bLow);
		FSparkSample Sample;
		Sample.Hit = RogueEnemySignals::Read(World).HitStrength(1.f);
		const FVector At(570,113,Height);
		ARoguelitePresentation::Impact(World,At,Forward,false);
		for (TActorIterator<ARoguelitePresentation> It(World); It; ++It)
		{
			if (!It->GetActorLocation().Equals(At,.01f) || It->IsHidden()) continue;
			Sample.Count += It->GetVisiblePieceCount();
			TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(*It);
			for (auto* Group : Groups)
			{
				if (!Group->IsVisible() || Group->GetInstanceCount()==0) continue;
				const float Opacity = Alpha(Group);
				Sample.MinAlpha = FMath::Min(Sample.MinAlpha,Opacity);
				Sample.MaxAlpha = FMath::Max(Sample.MaxAlpha,Opacity);
				if (Opacity>0.f) Sample.Lit += Group->GetInstanceCount();
			}
		}
		return Sample;
	};
	const FSparkSample Full = Sparks(false,160.f);
	const FSparkSample Reduced = Sparks(true,340.f);
	const FSparkSample Restored = Sparks(false,520.f);
	TestEqual(TEXT("Standard impact emits seven visible sparks"),Full.Count,7);
	TestEqual(TEXT("Low flash still emits three visible sparks"),Reduced.Count,3);
	TestTrue(TEXT("Every spark group uses the selected material opacity"),
		Full.Lit==Full.Count && Reduced.Lit==Reduced.Count &&
		FMath::IsNearlyEqual(Full.MinAlpha,.9f,.002f) && FMath::IsNearlyEqual(Full.MaxAlpha,.9f,.002f) &&
		FMath::IsNearlyEqual(Reduced.MinAlpha,.32f,.002f) && FMath::IsNearlyEqual(Reduced.MaxAlpha,.32f,.002f));
	TestTrue(TEXT("Reduced flashing keeps physical sparks but reduces count and hit brightness"),
		Reduced.Count>0 && Reduced.Count<Full.Count && Reduced.MaxAlpha<Full.MinAlpha && Reduced.Hit<Full.Hit &&
		FMath::IsNearlyEqual(Full.Hit,.8f,.002f) && FMath::IsNearlyEqual(Reduced.Hit,.14f,.002f));
	TestTrue(TEXT("Switching back restores the full flash and all seven visible sparks"),
		Restored.Count==Full.Count && Restored.Lit==Full.Count && Restored.Hit==Full.Hit &&
		Restored.MinAlpha==Full.MinAlpha && Restored.MaxAlpha==Full.MaxAlpha);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEnemyEffectTest, "Roguelite.Encounters.EffectReuse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEnemyEffectTest::RunTest(const FString&)
{
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game)) { Fixture.ForwardErrorMessages(this); return false; }
	UWorld* World = Fixture.GetTestWorld();
	TGuardValue<uint64> RestoreFrame(GFrameCounter, GFrameCounter);
	auto Advance = [&](float Dt)
	{
		++GFrameCounter;
		World->TimeSeconds += Dt;
		World->DeltaTimeSeconds = Dt;
		World->GetTimerManager().Tick(Dt);
	};
	auto Find = [&](FVector At, int32 Count) -> ARoguelitePresentation*
	{
		for (TActorIterator<ARoguelitePresentation> It(World); It; ++It)
			if (It->GetActorLocation().Equals(At,.01) && It->GetVisiblePieceCount()==Count) return *It;
		return nullptr;
	};
	const FVector A(-115,14,128), B(425,14,128), C(425,-206,128);
	const FLinearColor Tint(.15f,.75f,.92f,.8f);
	ARoguelitePresentation::Tracer(World,A,B,FLinearColor::Red,.10f);
	auto* Line = Find(A,2);
	if (!Line) { AddError(TEXT("Missing tracer")); return false; }
	Line->Tick(.06f);
	Line->Tick(.06f);
	TestTrue(TEXT("Spent tracer is invisible and inert"),
		IsValid(Line) && Line->IsHidden() && !Line->IsActorTickEnabled() &&
		!Line->GetActorEnableCollision() && !Line->GetVisiblePieceCount());
	ARoguelitePresentation::Tracer(World,B,C,Tint,.5f);
	if (!TestTrue(TEXT("A tracer returns at a different origin"),Find(B,2)==Line)) return false;
	TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Line);
	bool bNewGeometry = false;
	for (auto* Group : Groups)
	{
		TestTrue(TEXT("Reused meshes stay outside gameplay collision and navigation"),
			!Group->CanEverAffectNavigation() && !Group->GetGenerateOverlapEvents() &&
			Group->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
		FTransform Pose;
		if (!Group->GetInstanceTransform(0,Pose,true) || !Pose.GetLocation().Equals((B+C)*.5,.05)) continue;
		auto* Material = Cast<UMaterialInstanceDynamic>(Group->GetMaterial(0));
		bNewGeometry = Material && Material->K2_GetVectorParameterValue(TEXT("Tint")).Equals(Tint,.002f) &&
			FMath::IsNearlyEqual(Material->K2_GetScalarParameterValue(TEXT("Opacity")),Tint.A,.002f) &&
			Pose.GetUnitAxis(EAxis::X).Equals((C-B).GetSafeNormal(),.001);
	}
	TestTrue(TEXT("Direction, midpoint, tint and alpha are all rewritten"),bNewGeometry && Line->GetProgress()==0.f);
	Advance(.01f);
	Advance(.31f);
	if (!TestTrue(TEXT("The previous timeout cannot kill a live tracer"),Find(B,2)==Line)) return false;
	Line->Tick(.51f);
	if (Groups.IsEmpty()) return false;
	Groups[0]->DestroyComponent();
	ARoguelitePresentation::Tracer(World,A,C,Tint,.1f);
	auto* Replacement = Find(A,2);
	if (!TestTrue(TEXT("A damaged cache entry is discarded"),
		Replacement && Replacement!=Line && (!IsValid(Line) || Line->IsActorBeingDestroyed()))) return false;
	Replacement->Tick(.12f);
	Advance(.01f);
	Advance(.31f);
	TestTrue(TEXT("Quiet time releases retained visuals"),
		!IsValid(Replacement) || Replacement->IsActorBeingDestroyed());

	ARoguelitePresentation::Impact(World,B,C-B);
	auto* Sparks = Find(B,7);
	if (!Sparks) { AddError(TEXT("Missing ordinary impact")); return false; }
	Sparks->Tick(.15f);
	Sparks->Tick(.04f);
	ARoguelitePresentation::Impact(World,C,A-C);
	if (!TestTrue(TEXT("Sparks can be reused independently of tracers"),Find(C,7)==Sparks)) return false;
	TInlineComponentArray<UInstancedStaticMeshComponent*> SparkMeshes(Sparks);
	for (const auto* Mesh : SparkMeshes)
		for (int32 I=0; I<Mesh->GetInstanceCount(); ++I)
		{
			FTransform Piece;
			TestTrue(TEXT("No fragment retains the old displacement"),
				Mesh->GetInstanceTransform(I,Piece,true) && FMath::IsNearlyEqual(FVector::Dist(Piece.GetLocation(),C),5.,.02));
		}
	Sparks->Tick(.19f);

	// Expanding rings are deliberately independent of gameplay warnings.
	const FVector Lift(0,0,2);
	constexpr int32 Segments = RogueEffects::RingSegments;
	ARoguelitePresentation::Pulse(World,A,70,FLinearColor::Red,.15f);
	auto* Ring = Find(A+Lift,Segments);
	if (!Ring) { AddError(TEXT("Missing expanding ring")); return false; }
	Ring->Tick(.14f);
	Ring->Tick(.03f);
	TestTrue(TEXT("A spent ring is invisible and inert"),
		IsValid(Ring) && Ring->IsHidden() && !Ring->IsActorTickEnabled() &&
		!Ring->GetActorEnableCollision() && !Ring->GetVisiblePieceCount());
	ARoguelitePresentation::Pulse(World,B,70,Tint,.4f);
	if (!TestTrue(TEXT("Same radius reuses the complete arc"),Find(B+Lift,Segments)==Ring)) return false;
	TInlineComponentArray<UInstancedStaticMeshComponent*> RingMeshes(Ring);
	if (!TestTrue(TEXT("Ring has a single mesh group"),RingMeshes.Num()==1)) return false;
	auto* Paint = Cast<UMaterialInstanceDynamic>(RingMeshes[0]->GetMaterial(0));
	TestTrue(TEXT("Same radius restarts expansion, location and opacity"),
		Paint && Paint->K2_GetVectorParameterValue(TEXT("Tint")).Equals(Tint,.002f) &&
		FMath::IsNearlyEqual(Paint->K2_GetScalarParameterValue(TEXT("Opacity")),Tint.A,.002f) &&
		Ring->GetProgress()==0.f && Ring->GetActorScale3D().Equals(FVector(.5,.5,1),.001));
	Ring->Tick(.41f);
	ARoguelitePresentation::Pulse(World,C,250,FLinearColor::Green,.4f);
	if (!TestTrue(TEXT("Changing radius reuses the component"),Find(C+Lift,Segments)==Ring)) return false;
	for (int32 I=0; I<Segments; ++I)
	{
		FTransform Segment;
		TestTrue(TEXT("Each new chord retains its original line width"),
			RingMeshes[0]->GetInstanceTransform(I,Segment,false) &&
			FMath::IsNearlyEqual(Segment.GetLocation().Size2D(),250.*FMath::Cos(UE_DOUBLE_PI/Segments),.02) &&
			FMath::IsNearlyEqual(Segment.GetScale3D().Y,.03,.0001));
	}
	ARoguelitePresentation::Pulse(World,A,140,Tint,.12f);
	auto* IdleRing = Find(A+Lift,Segments);
	if (!IdleRing || IdleRing==Ring) return false;
	IdleRing->Tick(.13f);
	auto* Warning = ARoguelitePresentation::Telegraph(World,A,FVector::ForwardVector,190,60,.6f);
	ARoguelitePresentation::Tracer(World,A,B,Tint,.5f);
	auto* Active = Find(A,2);
	if (!Active || !Warning) return false;
	ARoguelitePresentation::ResetTransientEffects(World);
	TestTrue(TEXT("Floor change releases idle and live effects without stealing an enemy warning"),
		(!IsValid(Active) || Active->IsActorBeingDestroyed()) && (!IsValid(Sparks) || Sparks->IsActorBeingDestroyed()) &&
		(!IsValid(Ring) || Ring->IsActorBeingDestroyed()) && (!IsValid(IdleRing) || IdleRing->IsActorBeingDestroyed()) &&
		IsValid(Warning) && Warning->IsTelegraph() && Warning->GetVisiblePieceCount()>0);
	ARoguelitePresentation::Tracer(World,C,A,Tint,.2f);
	auto* NextFloor = Find(C,2);
	if (!TestTrue(TEXT("Another floor can start with a fresh actor"),NextFloor && NextFloor!=Active)) return false;
	NextFloor->Tick(.24f);
	auto* MainPool = World->GetSubsystem<URogueliteEffectPool>();
	if (!MainPool) return false;
	TWeakObjectPtr<URogueliteEffectPool> OtherPool;
	{
		FTestWorldWrapper Separate;
		if (!Separate.CreateTestWorld(EWorldType::Game)) { Separate.ForwardErrorMessages(this); return false; }
		UWorld* Other = Separate.GetTestWorld();
		OtherPool = Other->GetSubsystem<URogueliteEffectPool>();
		if (!OtherPool.IsValid()) return false;
		ARoguelitePresentation::Tracer(Other,A,B,Tint,.15f);
		for (TActorIterator<ARoguelitePresentation> It(Other); It; ++It) It->Tick(.2f);
		TestTrue(TEXT("Concurrent game worlds own separate pools"),
			OtherPool.Get()!=MainPool && OtherPool->Idle[2].Num()==1 && MainPool->Idle[2].Num()==1 &&
			MainPool->Idle[2][0].Get()==NextFloor && OtherPool->Idle[2][0].Get()!=NextFloor);
	}
	TestTrue(TEXT("World teardown clears that world's cache without affecting the live floor"),
		(!OtherPool.IsValid() || (OtherPool->bClosing && OtherPool->Idle[2].IsEmpty())) &&
		MainPool->Idle[2].Num()==1 && !MainPool->bClosing);
	ARoguelitePresentation::ResetTransientEffects(World);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEncounterTest, "Roguelite.Encounters.BattleRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEncounterTest::RunTest(const FString&)
{
	using E = ERogueliteEnemyType;
	using P = ARogueliteEnemy::EPattern;
	using D = ARogueliteEnemy::EDevice;
	using FWaveSample = ARogueliteDungeon::FPressureSample;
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
		const auto* Projection = Dummy->Mechanism.Get();
		TestTrue(Name + TEXT(" rehearsal offers a short action prompt without consuming attack points"),
			Dummy->IsSpeciesPreview() && !Dummy->HasPracticeSuccess() && !Dummy->GetPracticePrompt().IsEmpty() &&
			Dummy->GetPracticePrompt().Len()<=22 && !Dummy->IsVisibleHazardAt(Hero->GetActorLocation()) &&
			(!Projection || (Type==E::Riveter && Projection->IsTrainingDummy() && Projection->IsDevice() &&
				!Projection->IsSpeciesPreview())) && Dungeon->AttackReservations.IsEmpty());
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
		if (Type == E::TwinRoller)
		{
			TestTrue(Name + TEXT(" shows a complete moving mechanism"),
				Dummy->ActionVisual && Dummy->ActionVisual->IsVisible() && Dummy->ActionVisual->GetNumChildrenComponents() >= 8);
			Dummy->TickPreview(Dummy->StrikeStarted + Dummy->PatternDuration*.5f);
			TestTrue(Name + TEXT(" traverses the lane without creating a real threat"),
				Dummy->ActionVisual && FVector::Dist2D(Dummy->PatternStart,Dummy->ActionVisual->GetComponentLocation()) > 180.f &&
				!Dummy->IsPlayerThreatened(Hero->GetActorLocation()));
			Dummy->TickPreview(Dummy->PatternUntil + .04f);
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
		!Dummy->IsSpeciesPreview() && Dummy->GetPracticePrompt().IsEmpty() && !Dummy->HasPracticeSuccess() &&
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
	FVector Indicator;
	bool bAtFeet = false;
	TestTrue(TEXT("The offscreen rolling cue starts at the entry to the marked bank, away from the summoner"),
		Twin->GetThreatIndicator(FirstBank,Indicator,bAtFeet) && !bAtFeet &&
		Indicator.Equals(Twin->PatternStart+FVector(0,0,82),.1) &&
		FVector::Dist2D(Indicator,Twin->GetActorLocation())>500.);
	TestTrue(TEXT("One dry bank is marked, leaving the bridge and opposite bank free"),
		FMath::Abs(FirstBank.Y) > Room.HalfExtent.Y * .7 && Twin->IsPlayerThreatened(FirstBank) &&
		!Twin->IsPlayerThreatened(OtherBank) && !Twin->IsPlayerThreatened(Hero->GetActorLocation()) &&
		Twin->GetWarningLocation().Equals(Twin->PatternStart+FVector(0,0,82),.1));
	Advance(1.72f);
	Twin->TickSpecials(*Hero,.02f);
	TestTrue(TEXT("The rolling drum leaves a safe crossing behind its head"),
		Twin->HasActiveHazard() && !Twin->IsVisibleHazardAt(Twin->PatternStart+FVector(0,0,91)) &&
		Twin->IsVisibleHazardAt(Twin->PatternEnd+FVector(0,0,91)) && !Twin->IsVisibleHazardAt(OtherBank));
	TestTrue(TEXT("After release the cue follows the rolling head and disappears in its wake"),
		Twin->ActionVisual && Twin->GetThreatIndicator(Twin->PatternEnd+FVector(0,0,91),Indicator,bAtFeet) &&
		!bAtFeet && Indicator.Equals(Twin->ActionVisual->GetComponentLocation(),.01) &&
		!Twin->GetThreatIndicator(Twin->PatternStart+FVector(0,0,91),Indicator,bAtFeet));
	{
		TGuardValue<bool> Contact(Twin->bAttackHitPlayer,true);
		TestTrue(TEXT("The visible but spent drum no longer asks for a second dodge"),
			Twin->HasActiveHazard() && !Twin->GetThreatIndicator(Twin->PatternEnd+FVector(0,0,91),Indicator,bAtFeet));
	}
	Advance(.69f);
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
	auto* Flag = Captain->Mechanism.Get();
	if (!TestTrue(TEXT("Spawning a flag suppresses AI possession before play starts"),
		Flag && !Flag->GetController() && Flag->AutoPossessAI==EAutoPossessAI::Disabled &&
		Flag->GetOwner()==Captain && Flag->CanTakeCombatHit() && !Flag->IsTrainingDummy())) return false;
	// FTestWorldWrapper may not auto-possess a spawned pawn. Reproduce the
	// owner replacement which occurs in an initialized map explicitly.
	auto* Controller = World->SpawnActor<AAIController>();
	if (!TestNotNull(TEXT("A controller is available for the device handoff"),Controller)) return false;
	Controller->Possess(Flag);
	if (!TestTrue(TEXT("AI possession has replaced the flag's former owner"),
		Flag->GetOwner()==Controller && Flag->GetController()==Controller)) return false;
	Flag->ConfigureDevice(*Captain,D::Flag);
	Flag->UpdateDevice(World->GetTimeSeconds());
	if (!TestTrue(TEXT("After unpossession the live flag survives a tick and is owned by the bearer"),
		Captain->Mechanism.Get()==Flag && !Flag->GetController() && Flag->GetOwner()==Captain &&
		Flag->CanTakeCombatHit() && !Flag->IsActorBeingDestroyed())) return false;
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
	TestTrue(TEXT("Each root warns directly below the local contact, never from the caster or the original aim"),
		Roots->RootMarks.Num()>=3 && Roots->GetThreatIndicator(Roots->RootMarks[1]+FVector(0,0,94),Indicator,bAtFeet) &&
		bAtFeet && Indicator.Equals(Roots->RootMarks[1]+FVector(0,0,42),.01) &&
		!Roots->GetThreatIndicator({-114,0,96},Indicator,bAtFeet));
	Roots->AddStagger(60.f);
	TestTrue(TEXT("Interrupting the root caster removes every detached warning"),
		Roots->AdditionalWarnings.IsEmpty() && Roots->RootMarks.IsEmpty() && Dungeon->AttackReservations.IsEmpty());
	Reset();

	auto* Lobber = Spawn(E::SeedLobber,{-760,0,63});
	if (!Lobber || !Lobber->BeginPattern(P::Seed,1.2f,Hero->GetActorLocation())) return false;
	const FVector FixedLanding = Lobber->PatternEnd;
	TestTrue(TEXT("A stone points to its locked impact centre, then switches to the unambiguous underfoot cue"),
		Lobber->GetThreatIndicator(FixedLanding+FVector(118,0,96),Indicator,bAtFeet) && !bAtFeet &&
		FVector::Dist2D(Indicator,FixedLanding)<.1 && Lobber->GetThreatIndicator(Hero->GetActorLocation(),Indicator,bAtFeet) && bAtFeet);
	auto* StoneCover = Box(FixedLanding+FVector(59,0,75),{9,81,75});
	TestFalse(TEXT("Cover between the blast and the player also shields the offscreen warning"),
		Lobber->GetThreatIndicator(FixedLanding+FVector(118,0,96),Indicator,bAtFeet));
	StoneCover->Destroy();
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

	auto MarkEscort = [&](ARogueliteEnemy* Caller, const FVector& Point)
	{
		auto* Mark = ARoguelitePresentation::SpawnWarning(World,Point-FVector(0,0,66),.85f);
		Caller->RegisterEscortWarning(Mark);
		return TWeakObjectPtr<ARoguelitePresentation>(Mark);
	};
	auto* Lamp = Spawn(E::DeepLantern,{-560,0,63});
	auto* OtherBeacon = Spawn(E::DeepLantern,{560,0,63});
	if (!Lamp || !Lamp->PlaceDevice(D::Lamp,{-280,0,4}) ||
		!OtherBeacon || !OtherBeacon->PlaceDevice(D::Lamp,{280,0,4})) return false;
	TestTrue(TEXT("Living lamp can announce one pair"),Lamp->CanSummonEscorts() && Dungeon->SpawnEscortPair(Lamp));
	TestTrue(TEXT("Second simultaneous call refused"),Room.PendingEnemies==2 && !Dungeon->SpawnEscortPair(Lamp));
	// One arrived, one remains announced. An unrelated beacon can lose
	// its own independent signal without withdrawing this pending call.
	auto* Arrived = Spawn(E::Grunt,{740,360,63});
	if (!Arrived) return false;
	Room.NextSpawnIndex = 1;
	Room.PendingEnemies = 1;
	Room.AnnouncedSpawns.Add(FVector(-905,600,70));
	const auto PendingMark = MarkEscort(Lamp,Room.AnnouncedSpawns[0]);
	const auto ForeignMark = MarkEscort(OtherBeacon,FVector(905,600,70));
	OtherBeacon->RegisterEscortWarning(PendingMark.Get());
	if (!TestTrue(TEXT("Each beacon exclusively owns its own marked site"),
		PendingMark.IsValid() && ForeignMark.IsValid() && Lamp->EscortWarnings.Num()==1 &&
		OtherBeacon->EscortWarnings.Num()==1 && PendingMark->GetOwner()==Lamp &&
		ForeignMark->GetOwner()==OtherBeacon)) return false;
	Lamp->CancelCommittedAttack();
	OtherBeacon->Mechanism->ReceiveDamage(100,Hero);
	TestTrue(TEXT("Cancelling a cast or an unrelated beacon preserves the active reinforcement"),
		!ForeignMark.IsValid() && PendingMark.IsValid() && Dungeon->EscortCaller.Get()==Lamp &&
		Room.PendingEnemies==1 && Room.AnnouncedSpawns.Num()==1);

	// Ordinary tracers may be returned and reacquired during the same
	// warning. An enemy must never take ownership of their pooled actors.
	const FVector TracerA(1111,71,121), TracerB(1111,460,121);
	ARoguelitePresentation::Tracer(World,TracerA,TracerB,FLinearColor::Green,.08f);
	ARoguelitePresentation* ReusedLine = nullptr;
	for (TActorIterator<ARoguelitePresentation> It(World); It; ++It)
		if (It->GetActorLocation().Equals(TracerA,.01) && It->GetVisiblePieceCount()==2) ReusedLine = *It;
	if (!ReusedLine) { AddError(TEXT("Missing independent tracer")); return false; }
	Lamp->RegisterEscortWarning(ReusedLine);
	ReusedLine->Tick(.10f);
	if (!TestTrue(TEXT("Tracer recycles outside the pending warning set"),
		IsValid(ReusedLine) && ReusedLine->IsHidden() && Lamp->EscortWarnings.Num()==1)) return false;
	ARoguelitePresentation::Tracer(World,TracerB,TracerA,FLinearColor::Yellow,.4f);
	Lamp->Mechanism->ReceiveDamage(100,Hero);
	TestTrue(TEXT("Breaking the beacon immediately erases only the undeployed reserve and its mark"),
		!Lamp->CanSummonEscorts() && Room.PendingEnemies==0 && Room.AnnouncedSpawns.IsEmpty() &&
		Room.bDeploymentComplete && !PendingMark.IsValid() && Lamp->EscortWarnings.IsEmpty() &&
		!Dungeon->EscortCaller.IsValid() && Dungeon->EscortFirstIndex==INDEX_NONE &&
		Room.EnemyCount==1 && Room.NextSpawnIndex==1 && Room.EnemyTypes.Num()==1 &&
		Room.EnemyTypes[0]==uint8(E::Grunt) && Arrived->IsAlive() &&
		Room.Enemies.ContainsByPredicate([Arrived](const auto& Member){ return Member.Get()==Arrived; }));
	TestTrue(TEXT("The recycled tracer survives an unrelated reinforcement cancellation"),
		IsValid(ReusedLine) && !ReusedLine->IsHidden() && !ReusedLine->GetOwner() &&
		ReusedLine->GetActorLocation().Equals(TracerB,.01) && ReusedLine->GetVisiblePieceCount()==2);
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
	const float ContactRadius = Hero->GetCapsuleComponent()->GetScaledCapsuleRadius() + ARogueliteHostileProjectile::Radius;
	TestTrue(TEXT("The offscreen warning ends at the actual capsule plus swept bolt radius"),
		Shooter->GetThreatIndicator(Hero->GetActorLocation()+FVector(0,ContactRadius-1,0),Indicator,bAtFeet) &&
		!bAtFeet && Indicator.Equals(Shooter->GetActorLocation(),.01) &&
		!Shooter->IsPlayerThreatened(Hero->GetActorLocation()+FVector(0,ContactRadius+1,0)));
	auto* Lip = Box(Shooter->ProjectileMuzzle()+Shooter->ShotDirection*255.+FVector(0,17,0),{11,10,39});
	TestTrue(TEXT("A narrow ledge missing the sight line still catches the swept bolt and cancels the danger cue"),
		Shooter->CanHitPlayer(1050.f) && !Shooter->GetThreatIndicator(Hero->GetActorLocation(),Indicator,bAtFeet));
	Lip->Destroy();
	auto* BarrelCover = Box(Shooter->GetActorLocation()+FVector(34,17,0),{9,10,44});
	TestTrue(TEXT("A blocked muzzle cannot claim a threat from beyond cover"),
		!Shooter->HasMuzzleClearance(Hero) && !Shooter->IsPlayerThreatened(Hero->GetActorLocation()));
	BarrelCover->Destroy();
	TestTrue(TEXT("Removing the obstructions restores the same shot"),Shooter->IsPlayerThreatened(Hero->GetActorLocation()));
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
	TestTrue(TEXT("The dive cue matches the fixed touchdown circle including vertical clearance"),
		Diver->GetThreatIndicator(Hero->GetActorLocation(),Indicator,bAtFeet) && bAtFeet &&
		Indicator.Equals(Landing,.01) && Diver->IsPlayerThreatened(Landing+FVector(0,0,114)) &&
		!Diver->IsPlayerThreatened(Landing+FVector(0,0,115)) && !Diver->IsPlayerThreatened(Landing+FVector(105,0,0)));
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

	// Keep movement and timer order explicit. The test world does not run
	// CharacterMovement, so provide the endpoint of a single swept update.
	Hero->SetActorLocation({0,0,96});
	auto* FastRam = Spawn(E::ForgeCharger,{-235,0,63});
	if (!FastRam) return false;
	FastRam->BeginRamCharge();
	TestTrue(TEXT("A point in the middle of the lane is threatened before launch"),
		FastRam->IsPlayerThreatened(Hero->GetActorLocation()));
	Hero->SetActorLocation({0,138,96});
	Advance(FastRam->WindupDuration+.03f);
	const float StartVitals = Hero->GetHealth()+Hero->GetShield();
	FastRam->SetActorLocation(FastRam->SlamOrigin+FastRam->AttackDirection*FastRam->CommittedChargeTravel);
	Advance(.57f);
	TestTrue(TEXT("The last charge sample covers a skipped segment before the recovery starts"),
		FastRam->bAttackHitPlayer && !FastRam->bRunnerLunging && Hero->GetHealth()+Hero->GetShield()<StartVitals &&
		FastRam->IsRecovering() && FastRam->GetRecoveryRemaining()>.72f);
	Reset();

	Hero->SetActorLocation({0,0,96});
	auto* NearMiss = Spawn(E::ForgeCharger,{-235,0,63});
	if (!NearMiss) return false;
	NearMiss->BeginRamCharge();
	Hero->SetActorLocation({0,148,96});
	Advance(NearMiss->WindupDuration+.03f);
	NearMiss->SetActorLocation(NearMiss->SlamOrigin+NearMiss->AttackDirection*NearMiss->CommittedChargeTravel);
	Advance(.57f);
	TestTrue(TEXT("The same skipped segment does not widen the 145 cm lane"),
		!NearMiss->bAttackHitPlayer && NearMiss->IsRecovering());
	Reset();

	Hero->SetActorLocation({0,0,96});
	auto* Dash = Spawn(E::Runner,{-230,0,63});
	if (!Dash) return false;
	Dash->BeginMeleeAttack();
	TestTrue(TEXT("The live scout forecasts only reachable points within the initial sector"),
		Dash->IsPlayerThreatened(Hero->GetActorLocation()) &&
		!Dash->IsPlayerThreatened(Dash->SlamOrigin+FVector(135,100,34)) &&
		!Dash->IsPlayerThreatened(Dash->SlamOrigin+FVector(-90,0,34)) &&
		!Dash->IsPlayerThreatened(Dash->SlamOrigin+FRotator(0,23,0).Vector()*278.));
	Advance(Dash->WindupDuration+.03f);
	TestTrue(TEXT("A runner cannot hit at the very start of the dash"),Dash->bRunnerLunging && !Dash->bAttackHitPlayer);
	Dash->SetActorLocation({-95,0,63});
	Advance(.2f);
	TestTrue(TEXT("The runner samples the end of a short dash even if no movement tick ran"),
		Dash->bAttackHitPlayer && !Dash->bRunnerLunging && Dash->IsRecovering());
	Reset();

	Hero->SetActorLocation({0,-340,96});
	auto* Punch = Spawn(E::Grunt,{-135,-340,63});
	if (!Punch) return false;
	Punch->BeginMeleeAttack();
	Hero->SetActorLocation({0,-545,96});
	Advance(Punch->WindupDuration+.02f);
	Dungeon->LastAttackRelease = World->GetTimeSeconds();
	Advance(.09f);
	if (RogueV8::UseBehavior())
	{
		TestTrue(TEXT("A deferred punch keeps its tell and cannot signal a counter"),
			!Punch->bReleaseRecorded && Punch->HasVisibleWarning() && !ShowsCounter(Punch));
		Advance(.11f);
		TestTrue(TEXT("Waiting for the release budget preserves full punch recovery"),
			Punch->bReleaseRecorded && !Punch->HasVisibleWarning() && !Punch->bAttackHitPlayer &&
			Punch->GetRecoveryRemaining()>=RogueEnemyV8::Attack(E::Grunt).MissRecovery-.045f);
		Advance(.10f);
		TestTrue(TEXT("The extended fist folds before the punish cue"),ShowsCounter(Punch));
	}
	Reset();

	Hero->SetActorLocation({0,-340,96});
	auto* Stone = Spawn(E::Guard,{-350,-340,63});
	if (!Stone) return false;
	Stone->BeginGuardSlam();
	auto* Tell = Cast<ARoguelitePresentation>(Stone->ActiveTelegraph.Get());
	if (!Tell) { AddError(TEXT("Missing visible guardian windup")); return false; }
	// Cross the complete interval in one long frame. The marker may tick
	// before the enemy and before the delayed release has a chance to run.
	Tell->Tick(Stone->WindupDuration * .71f);
	Tell->Tick(Stone->WindupDuration * .56f);
	TestTrue(TEXT("A single long render frame cannot erase a reserved warning"),
		Stone->HasVisibleWarning() && IsValid(Tell) && Tell->GetVisiblePieceCount()>0 && Tell->GetProgress()==1.f);
	Advance(Stone->WindupDuration+.02f);
	TestTrue(TEXT("The guardian retains the mark through the final committed fist motion"),
		Stone->bCommittedBlow && Stone->HasVisibleWarning() && Stone->ActiveTelegraph.IsValid() && Tell->GetVisiblePieceCount()>0);
	Stone->AddStagger(240.f);
	Stone->TickDebuffs(World->GetTimeSeconds(),.01f);
	TestTrue(TEXT("A committed heavy defers its stagger threshold"),Stone->bStaggerQueued && !Stone->IsStaggered());
	Dungeon->LastAttackRelease = World->GetTimeSeconds();
	Advance(.11f);
	if (RogueV8::UseBehavior())
	{
		Stone->UpdateVisuals(.11f);
		TestTrue(TEXT("Release spacing holds the hammer ahead of the hand until contact"),
			Stone->bStaggerQueued && Stone->ActiveTelegraph.IsValid() && !Stone->bReleaseRecorded &&
			Stone->Decorations[3]->GetRelativeLocation().X>Stone->RightFistMesh->GetRelativeLocation().X+27.);
	}
	Advance(.11f);
	TestTrue(TEXT("Only the actual impact retires the heavy warning"),Stone->bReleaseRecorded && !Stone->ActiveTelegraph.IsValid());
	if (RogueV8::UseBehavior())
		TestTrue(TEXT("A delayed hammer does not spend its recovery while waiting for the attack budget"),
			Stone->GetRecoveryRemaining() >= RogueEnemyV8::Attack(E::Guard).MissRecovery-.15f);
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
		TInlineComponentArray<UPrimitiveComponent*> BoltComponents(Bolt);
		FTransform FirstFin;
		TestTrue(TEXT("The bolt tail uses a cooked instance-capable material and trails the swept head"),
			Tail && Tail->GetMaterial(0) && Tail->GetMaterial(0)->GetUsageByFlag(MATUSAGE_InstancedStaticMeshes) &&
			BoltComponents.Num()==1 && Tail->GetInstanceCount()==RogueBoltShape::PartCount &&
			Tail->PerInstanceSMCustomData.Num()==6*RogueBoltShape::PartCount &&
			!Tail->CanEverAffectNavigation() && Tail->GetCollisionEnabled() == ECollisionEnabled::NoCollision &&
			Tail->GetInstanceTransform(4, FirstFin, true) &&
			FVector::DotProduct(FirstFin.GetLocation() - Bolt->GetActorLocation(), Bolt->GetFlightVelocity()) < 0);
		Guardian->BeginGuardSlam();
		const float First = Type==E::Guard ? .7f : .65f;
		const float Second = Type==E::Guard ? .35f : .3f;
		Guardian->ReceiveDamage(Guardian->MaxHealth * (1.f-First) + .01f,Hero);
		TestTrue(Guardian->GetEnemyLabel()+TEXT(" phase two clears its old release timer and live bolts"),
			Guardian->GetBossPhase()==2 && !Guardian->IsTelegraphing() && !Guardian->ActiveTelegraph.IsValid() &&
			!World->GetTimerManager().IsTimerActive(Guardian->GuardSlamTimer) && (!IsValid(Bolt) || Bolt->IsActorBeingDestroyed()));
		const bool bStorm = Type == E::Stormcaller;
		TWeakObjectPtr<ARoguelitePresentation> LeftReserve, RightReserve;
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
				!Guardian->PatternContains(Safe) && !Guardian->IsRecovering() &&
				Guardian->IsVisibleHazardAt(Danger) && !Guardian->IsVisibleHazardAt(Safe));
			{
				// The active area stamps FirstThreat as well as closing the gap.
				// Scope the whole sample so later waves cannot inherit either.
				TGuardValue<FWaveSample> Telemetry(Dungeon->Pressure,FWaveSample{});
				Dungeon->Pressure.Start = World->GetTimeSeconds();
				Dungeon->Pressure.Gap = 2.98;
				Dungeon->TickPressureSample(Room,Hero,.04f);
				TestTrue(TEXT("A released area hazard prevents a false three-second idle gap"),
					Dungeon->Pressure.Gap==0. && Dungeon->Pressure.LongGapSeconds==0. &&
					Dungeon->Pressure.FirstThreat==0. && Dungeon->Pressure.FirstShot<0);
			}
			if (bStorm)
			{
				TestTrue(TEXT("Phase two commits exactly two tide escorts"), Guardian->bEscortsCalled &&
					Room.PendingEnemies==2 && Room.EnemyTypes.Num()==2);
				Guardian->TickDeviceOwner(World->GetTimeSeconds()+1.f);
				TestTrue(TEXT("No repeated call within the same phase"),Room.PendingEnemies==2 && Room.EnemyTypes.Num()==2);
				Room.AnnouncedSpawns = {FVector(-800,480,70),FVector(800,-480,70)};
				LeftReserve = MarkEscort(Guardian,Room.AnnouncedSpawns[0]);
				RightReserve = MarkEscort(Guardian,Room.AnnouncedSpawns[1]);
				TestTrue(TEXT("Phase two shows two independent active reinforcement marks"),
					LeftReserve.IsValid() && RightReserve.IsValid() && Guardian->EscortWarnings.Num()==2);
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
		TestTrue(Guardian->GetEnemyLabel()+TEXT(" withdraws every old hazard, reservation and queued escort"),
			Guardian->Pattern==P::None && !Guardian->HasActiveHazard() && !Guardian->bAttackReserved && !Guardian->ActiveTelegraph.IsValid() &&
			!Guardian->AreaBoundary.IsValid() && !LeftReserve.IsValid() && !RightReserve.IsValid() &&
			Guardian->EscortWarnings.IsEmpty() && Room.AnnouncedSpawns.IsEmpty() && !Dungeon->EscortCaller.IsValid() &&
			Dungeon->EscortFirstIndex==INDEX_NONE && Dungeon->EscortPhase==INDEX_NONE &&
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

	for (const bool bArc : {true,false})
	{
		Hero->SetActorLocation({920,0,96});
		auto* Castor = Spawn(bArc ? E::Stormcaller : E::IronRam,{-735,0,87});
		const float Duration = bArc ? 3.f : 2.4f;
		if (!Castor || !Castor->BeginPattern(bArc ? P::Arc : P::Vent,bArc ? 1.2f : 1.1f,Room.Center,Duration)) return false;
		auto* Edge = Cast<ARoguelitePresentation>(Castor->ActiveTelegraph.Get());
		if (!Edge) return false;
		const FVector LastCap = Castor->PatternEnd+Castor->AttackDirection*(Castor->PatternRadius-5.f)+FVector(0,0,90);
		const FVector Out = LastCap+Castor->AttackDirection*10.f;
		TestTrue(TEXT("The round end of a lane agrees with its damage boundary"),
			Castor->IsPlayerThreatened(LastCap) && !Castor->IsPlayerThreatened(Out));
		Advance(Castor->WindupDuration+.04f);
		if (!TestTrue(TEXT("Release lights the jets and preserves the rounded edges on the release frame"),
			Castor->AreaBoundary.Get()==Edge && !Edge->IsTelegraph() && Castor->ActionVisual &&
			Castor->ActionVisual->IsVisible() && !Castor->bAttackHitPlayer && !Castor->HasVisibleWarning())) return false;
		Edge->Tick(Duration*.75f);
		TestTrue(TEXT("A standing hazard remains outlined"),Edge->GetVisiblePieceCount()>20);
		Advance(Duration+.13f);
		Hero->SetActorLocation(LastCap);
		Castor->TickSpecials(*Hero,.32f);
		TestTrue(TEXT("Entering on the first frame after the jets expire causes no late damage"),
			!Castor->bAttackHitPlayer && !Castor->AreaBoundary.IsValid() && !Castor->ActionVisual->IsVisible() &&
			(!IsValid(Edge) || Edge->IsActorBeingDestroyed()) && Castor->Pattern==P::None);
		Reset();
	}

	// Simulate only the floor's immutable depth. Profile and unlock data
	// are deliberately absent in this isolated combat fixture.
	{
		TGuardValue<int32> Depth(Dungeon->Depth,4);
		Hero->SetActorLocation({0,0,96});
		auto* Echo = Spawn(E::Guard,{-235,0,63});
		if (!Echo) return false;
		Echo->BeginGuardSlam();
		Hero->SetActorLocation({0,510,96});
		Advance(Echo->WindupDuration+.14f);
		TestTrue(TEXT("Depth four queues a second slam without concurrent damage"),
			Echo->bExtraStrike && Echo->bReleaseRecorded && !Echo->HasVisibleWarning() && !Echo->bNextStep);
		Advance(.45f);
		Hero->SetActorLocation({0,0,96});
		Echo->TickGroundCombat(.02f,*Hero);
		TestTrue(TEXT("The second slam gets a complete new warning and reservation"),
			Echo->HasVisibleWarning() && !Echo->bReleaseRecorded && Echo->ActiveTelegraph.IsValid() &&
			!Echo->bGuardCleave && Echo->WindupDuration>.8f && Echo->IsPlayerThreatened(Hero->GetActorLocation()));
		Hero->SetActorLocation({0,510,96});
		Advance(Echo->WindupDuration+.14f);
		TestTrue(TEXT("Only one echo is added per slam"),!Echo->bExtraStrike && Echo->GuardAttackSequence==1);
		Reset();

		Hero->SetActorLocation({0,0,96});
		auto* DeepTide = Spawn(E::Stormcaller,{-700,0,72});
		if (!DeepTide) return false;
		DeepTide->GuardAttackSequence = 1;
		DeepTide->BeginVolley();
		Advance(DeepTide->WindupDuration+.035f);
		TestTrue(TEXT("A deep ring still leaves the original recovery window"),
			DeepTide->bExtraStrike && DeepTide->bRingVolley && DeepTide->GetRecoveryRemaining()>1.4f);
		Advance(1.6f);
		DeepTide->TickGroundCombat(.02f,*Hero);
		TestTrue(TEXT("The deep tide follow-up is a new five-line fan"),
			DeepTide->HasVisibleWarning() && !DeepTide->bReleaseRecorded && !DeepTide->bRingVolley &&
			DeepTide->AdditionalWarnings.Num()==4 && !DeepTide->bExtraStrike && DeepTide->GuardAttackSequence==2);
		DeepTide->EnterBossPhase(2);
		Advance(1.5f);
		bool bOldShot = false;
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It)
			if (It->GetOwner()==DeepTide) bOldShot = true;
		TestTrue(TEXT("A phase change removes the previous ring, pending fan and all its timers"),
			!bOldShot && !DeepTide->HasVisibleWarning() && DeepTide->AdditionalWarnings.IsEmpty() && !DeepTide->bAttackReserved &&
			!World->GetTimerManager().IsTimerActive(DeepTide->MeleeTimer));
		Reset();

		auto* Iron = Spawn(E::IronRam,{-570,0,84});
		if (!Iron) return false;
		Iron->BeginRamCharge();
		Advance(Iron->WindupDuration+1.25f);
		Iron->TickGroundCombat(.02f,*Hero);
		TestTrue(TEXT("The deep iron charge receives another full lane before its final phase"),
			Iron->GetBossPhase()==1 && Iron->GuardAttackSequence==2 && Iron->bFollowThrough &&
			Iron->HasVisibleWarning() && Iron->WindupDuration>.80f && !Iron->bReleaseRecorded);
		Iron->EnterBossPhase(2);
		TestTrue(TEXT("A phase transition cannot carry a queued charge over"),
			!Iron->bFollowThrough && !Iron->HasVisibleWarning() && !Iron->bAttackReserved && !Iron->CommittedChargeTravel);
		Reset();
	}

	Dungeon->FloorNumber = 4;
	Dungeon->bFinalConfirmed = true;
	Room.Type = ERogueliteRoomType::Boss;
	{
		// Distinguish a harmless support animation, a contact attack and an
		// actual projectile launch, even though all casters are ranged.
		TestTrue(TEXT("An isolated area sample cannot prefill a later wave's first-threat clock"),
			Dungeon->Pressure.Start<0 && Dungeon->Pressure.FirstThreat<0 && Dungeon->Pressure.Frames==0);
		TGuardValue<FWaveSample> Telemetry(Dungeon->Pressure,FWaveSample{});
		auto* Lantern = Spawn(E::MistMage,{0,0,63});
		if (!Lantern) return false;
		Hero->SetActorLocation({735,0,96});
		Dungeon->Pressure.Start = World->GetTimeSeconds();
		if (!Lantern->BeginPattern(P::Fog,.8f,{270,0,3})) return false;
		Dungeon->TickPressureSample(Room,Hero,.12f);
		TestTrue(TEXT("The lamp warning consumes its full attack budget"),
			Lantern->HasVisibleWarning() && !Lantern->IsOffensiveAction() && Dungeon->Pressure.Starts==1 &&
			Dungeon->AttackReservations.Num()==1 && Dungeon->Pressure.PeakBudget==RogueEnemyV8::AttackCost(E::MistMage));
		TestTrue(TEXT("The complete lamp-only interval counts towards the idle gap"),
			FMath::IsNearlyEqual(Dungeon->Pressure.Gap,.12,1.e-6));
		TestTrue(TEXT("Support alone cannot set the first threat, contact or shot"),
			Dungeon->Pressure.FirstThreat<0 && Dungeon->Pressure.FirstMelee<0 && Dungeon->Pressure.FirstShot<0);
		TestFalse(TEXT("A harmless support cast never triggers a directional danger cue"),
			Lantern->GetThreatIndicator(Lantern->PatternEnd+FVector(0,0,96),Indicator,bAtFeet));
		Reset();
		auto* Mixed = Spawn(E::ZeroCore,{0,0,95});
		if (!Mixed) return false;
		const double SlamStart = World->GetTimeSeconds()-Dungeon->Pressure.Start;
		Mixed->BeginGuardSlam();
		TestTrue(TEXT("Jumping in place does not hide a core shockwave that will still connect"),
			Mixed->GetThreatIndicator({260,0,286},Indicator,bAtFeet) && !bAtFeet &&
			Indicator.Equals(Mixed->GetActorLocation(),.01));
		Dungeon->TickPressureSample(Room,Hero,.02f);
		TestTrue(TEXT("The core slam breaks the lamp-only gap on its actual warning frame"),
			SlamStart>0 && Dungeon->Pressure.FirstThreat==SlamStart && Dungeon->Pressure.Gap==0.);
		Advance(Mixed->WindupDuration+.35f);
		TestTrue(TEXT("The core slam counts as first contact, never as a shot"),
			Mixed->bReleaseRecorded && Dungeon->Pressure.FirstMelee>=0 &&
			Dungeon->Pressure.FirstThreat==Dungeon->Pressure.FirstMelee && Dungeon->Pressure.FirstShot<0);
		Mixed->CancelCommittedAttack();
		Advance(.25f);
		Mixed->BossPhase = 2;
		if (!Mixed->BeginPattern(P::Beam,1.05f,Hero->GetActorLocation())) return false;
		Hero->SetActorLocation({735,570,96});
		Advance(Mixed->WindupDuration+.3f);
		TestTrue(TEXT("A ray release is independent of projectile-launch latency"),
			Mixed->bReleaseRecorded && Dungeon->Pressure.FirstShot<0);
		Mixed->CancelCommittedAttack();
		Advance(.25f);
		Mixed->BeginVolley();
		TestTrue(TEXT("Planning a five-bolt fan does not imply any projectile has spawned"),
			Mixed->HasVisibleWarning() && Dungeon->Pressure.FirstShot<0);
		const double Earliest = World->GetTimeSeconds()+Mixed->WindupDuration-Dungeon->Pressure.Start;
		Advance(Mixed->WindupDuration+.06f);
		int32 LiveBolts = 0;
		for (TActorIterator<ARogueliteHostileProjectile> It(World); It; ++It)
			if (It->GetOwner()==Mixed) ++LiveBolts;
		TestTrue(TEXT("The first actual volley timestamps the first live bolt"),
			LiveBolts==5 && Dungeon->Pressure.FirstShot>=Earliest-.02 && Dungeon->Pressure.FirstShot<Earliest+.06);
		Reset();
	}
	{
		using M = ARogueliteEnemy::ECoreMove;
		TGuardValue<int32> Depth(Dungeon->Depth,4);
		const int32 BeamAt[] = {3,2,3};
		const int32 LegAt[] = {4,4,3};
		for (int32 Layout=0; Layout<3; ++Layout)
		{
			Room.TemplateIndex = Layout;
			auto* Axis = Spawn(E::ZeroCore,{0,0,95});
			if (!Axis) return false;
			Hero->SetActorLocation({365,0,96});
			for (int32 Phase=1; Phase<=3; ++Phase)
			{
				Axis->BossPhase = Phase;
				const int32 Count = Phase==1 ? 2 : Phase==2 ? 4 : 5;
				TSet<uint8> Moves;
				for (int32 I=0; I<Count; ++I)
				{
					Axis->CombatCycle = I;
					Moves.Add(uint8(Axis->NextCoreMove()));
				}
				Axis->CombatCycle = Count;
				TestTrue(TEXT("Each template uses every unlocked action once, then opens with the slam again"),
					Moves.Num()==Count && Axis->NextCoreMove()==M::Slam);
			}
			Axis->CombatCycle = LegAt[Layout];
			Axis->ChooseBossAction(*Hero,.02f);
			TestTrue(TEXT("The final template keeps an independently telegraphed piston"),
				Axis->Pattern==P::Leg && !Axis->bExtraStrike && Axis->WindupDuration>=1.14f);
			Axis->CancelCommittedAttack();
			Advance(.25f);
			Axis->BossPhase = 2;
			Axis->NextAttackTime = 0.f;
			Axis->CombatCycle = BeamAt[Layout];
			Axis->ChooseBossAction(*Hero,.02f);
			TestTrue(TEXT("Deep follow-up tracks the actual beam even when the fan swaps slots"),
				Axis->Pattern==P::Beam && Axis->bExtraStrike && Axis->WindupDuration>=1.f &&
				Axis->IsVisibleHazardAt(Hero->GetActorLocation()));
			Axis->ReceiveDamage(100000,Hero);
			TestTrue(TEXT("Every template cancels queued beams for the first protected wedge"),
				!Axis->bExtraStrike && Axis->IsDamageLocked() && Axis->GetWedgeSafetyRemaining()>=4.5f &&
				!Axis->HasVisibleWarning() && !Axis->HasActiveHazard());
			Reset();
		}
	}
	{
		TGuardValue<int32> Depth(Dungeon->Depth,4);
		auto* Lens = Spawn(E::ZeroCore,{0,0,95});
		if (!Lens) return false;
		Hero->SetActorLocation({365,0,96});
		Lens->Tick(.016f);
		Lens->BeginGuardSlam();
		Advance(Lens->WindupDuration*.9f);
		Lens->UpdateVisuals(.02f);
		TestTrue(TEXT("Both mechanical arms lift for the circular slam"),
			Lens->HasVisibleWarning() && !Lens->bGuardCleave &&
			Lens->LeftFistMesh->GetRelativeLocation().Z>55. && Lens->RightFistMesh->GetRelativeLocation().Z>55.);
		Lens->CancelCommittedAttack();
		Advance(.24f);
		Lens->CombatCycle = 1;
		Lens->BeginGuardSlam();
		Advance(Lens->WindupDuration*.9f);
		Lens->UpdateVisuals(.02f);
		TestTrue(TEXT("The fan winds one arm outside the body at a different height"),
			Lens->HasVisibleWarning() && Lens->bGuardCleave && Lens->RightFistMesh->GetRelativeLocation().Y>135. &&
			Lens->RightFistMesh->GetRelativeLocation().Z+14.<Lens->LeftFistMesh->GetRelativeLocation().Z);
		Lens->ReceiveDamage(100000,Hero);
		FVector First;
		if (!Lens->GetWedgeTarget(First)) return false;
		TestTrue(TEXT("Depth four retains the ordinary safe window"),Lens->GetWedgeSafetyRemaining()>4.5f);
		Hero->SetActorLocation(First+FVector(0,0,96));
		Lens->TickWedge(1.f,true);
		Advance(1.1f);
		Lens->CombatCycle = 3;
		Lens->ChooseBossAction(*Hero,.02f);
		const FVector FirstRay = Lens->AttackDirection;
		TestTrue(TEXT("An initial cross-room beam queues one additional warning"),
			Lens->Pattern==P::Beam && Lens->bExtraStrike && Lens->IsPlayerThreatened(Hero->GetActorLocation()));
		Advance(Lens->WindupDuration*.9f);
		Lens->UpdateVisuals(.02f);
		TestTrue(TEXT("The beam draws both emitters to the axis of the marked lane"),
			Lens->RightFistMesh->GetRelativeLocation().X>77. && Lens->RightFistMesh->GetRelativeLocation().Y<55. &&
			Lens->LeftFistMesh->GetRelativeLocation().Y>-55.);
		Hero->SetActorLocation({925,0,96});
		Advance(3.f);
		Lens->ChooseBossAction(*Hero,.02f);
		TestTrue(TEXT("The additional beam re-aims with an independent warning and preserves the attack sequence"),
			Lens->Pattern==P::Beam && Lens->HasVisibleWarning() && !Lens->bReleaseRecorded &&
			!Lens->bExtraStrike && Lens->CombatCycle==4 && Lens->WindupDuration>=1.f &&
			FMath::Abs(FVector::DotProduct(FirstRay,Lens->AttackDirection))<.05 &&
			Lens->IsPlayerThreatened(Hero->GetActorLocation()));
		Lens->ReceiveDamage(100000,Hero);
		Advance(1.3f);
		TestTrue(TEXT("Cracking armor suppresses the pending second beam"),
			!Lens->HasVisibleWarning() && !Lens->bAttackReserved && !Lens->bAttackHitPlayer && Lens->IsDamageLocked());
		Reset();
		Dungeon->Depth = 5;
		auto* Short = Spawn(E::ZeroCore,{0,0,95});
		if (!Short) return false;
		Short->Tick(.016f);
		Short->ReceiveDamage(100000,Hero);
		TestTrue(TEXT("Only depth five shortens first-use protection"),Short->GetWedgeTarget(First) &&
			FMath::IsNearlyEqual(Short->GetWedgeSafetyRemaining(),2.35f,.01f));
		Hero->SetActorLocation(First+FVector(0,0,96));
		for (int32 I=0; I<5; ++I) Short->TickWedge(.2f,true);
		TestTrue(TEXT("Low frame rates still allow the full one-second seal"),
			Short->GetLockedWedges()==1 && Short->GetBossPhase()==2);
		Reset();
	}
	Hero->SetActorLocation({0,0,96});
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
