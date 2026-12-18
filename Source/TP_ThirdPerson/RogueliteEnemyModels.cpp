#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

RogueEnemySignals::FStyle RogueEnemySignals::Read(const UWorld* World)
{
    const auto* PC = World ? Cast<ARoguelitePlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!PC) return {};
    return { FMath::Clamp(PC->Controls.Palette,0,2), PC->Controls.bLowFlash };
}

namespace RogueArmor
{
	const FLinearColor Alloy(.128f,.165f,.195f), Black(.04f,.056f,.077f), Gold(.98f,.53f,.10f);
	const FLinearColor Bone(.86f,.75f,.56f), Rust(.61f,.16f,.066f), Jade(.06f,.75f,.58f);
	const FLinearColor Amber(1.9f,.64f,.08f), Water(.14f,1.32f,1.92f), Pearl(1.05f,1.03f,.88f);
	const FLinearColor Mint(.18f,1.75f,.74f), Leaf(.35f,.66f,.105f), Wood(.28f,.13f,.045f);
}

UStaticMeshComponent* ARogueliteEnemy::AddModelBlock(USceneComponent* Parent, const FVector& Offset,
	const FVector& Dimensions, const FLinearColor& Color, FRotator Angles, bool bGlow)
{
	static TWeakObjectPtr<UStaticMesh> Cube;
	static TWeakObjectPtr<UMaterialInterface> Tint, Light;
	if (!Cube.IsValid()) Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!Tint.IsValid()) Tint = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint"));
	if (!Light.IsValid()) Light = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_CombatEffect.M_CombatEffect"));
	auto* Part = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
	Part->SetupAttachment(Parent);
	Part->SetCanEverAffectNavigation(false);
	Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Part->SetStaticMesh(Cube.Get());
	Part->SetMobility(EComponentMobility::Movable);
	Part->SetGenerateOverlapEvents(false);
	Part->SetCastShadow(!bGlow && Dimensions.GetMin() > 12 && Dimensions.GetMax() >= 50);
	Part->SetReceivesDecals(false);
	Part->SetRelativeTransform(FTransform(Angles, Offset, Dimensions * .01));
	if (auto* Mat = Part->CreateDynamicMaterialInstance(0, bGlow ? Light.Get() : Tint.Get()))
	{
		Mat->SetVectorParameterValue(TEXT("Tint"), Color);
		if (bGlow) Mat->SetScalarParameterValue(TEXT("Opacity"), .88f);
	}
	Part->RegisterComponent();
	Decorations.Add(Part);
	return Part;
}

void ARogueliteEnemy::ResetModel()
{
	// Switching species can interrupt a dive, charge, volley or device
	// lesson. Put the physical target back before restoring the base mesh.
	if (bPreviewSpecies)
	{
		ClearTelegraph();
		ClearPracticeVolley();
		SetActorLocationAndRotation(Practice.Home, Practice.Facing, false, nullptr, ETeleportType::TeleportPhysics);
		Practice = FPracticeState{};
	}
	if (!Decorations.IsEmpty() || bFlightMesh)
	{
		for (auto& Part : Decorations) if (IsValid(Part)) Part->DestroyComponent();
		Decorations.Reset();
		CounterFins.Reset();
		StatusVisual = nullptr;
		ActionVisual = nullptr;
		LinkVisual = nullptr;
		const auto* Base = GetDefault<ARogueliteEnemy>();
		for (int32 I=0; I<VisualParts.Num(); ++I)
		{
			auto* Part = VisualParts[I].Get();
			const auto* Original = Base->VisualParts[I].Get();
			Part->SetStaticMesh(Original->GetStaticMesh());
			Part->SetRelativeTransform(Original->GetRelativeTransform());
			Part->SetVisibility(true);
		}
		bFlightMesh = false;
		GetCapsuleComponent()->SetCapsuleSize(42.f,60.f);
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		GetCapsuleComponent()->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		HeadMesh->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		HeadMesh->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		FlightMarker->SetVisibility(false);
	}
	EnemyVisualRoot->SetRelativeRotation(FRotator::ZeroRotator);
	LastPaint = -1.f;
	CoreOpening = .34f;
	CoreSeals = CoreSpin = 0.f;
	WheelDegrees = 0.f;
	bWheelTracking = false;
}

void ARogueliteEnemy::MakeSpeciesModel()
{
	if (IsDevice()) return;
	using E = ERogueliteEnemyType;
	using namespace RogueArmor;
	auto Block = [&](FVector At, FVector Size, FLinearColor Color, FRotator Rot = FRotator::ZeroRotator, bool bGlow = false)
	{
		return AddModelBlock(EnemyVisualRoot,At,Size,Color,Rot,bGlow);
	};
	// The first two blocks of a grounded model are shoulder-to-wrist links.
	if (!IsAirborneFoe())
	{
		for (int32 S : {-1,1}) Block({0,32.*S,3},{28,15,15},Alloy);
		PartTints[1] = FMath::Lerp(PartTints[0], Black, .44f);
		PartTints[2] = PartTints[3] = Alloy;
		PartTints[4] = PartTints[5] = Black;
		PartTints[7] = Alloy;
		PartTints[8] = Black;
		PartTints[9] = PartTints[10] = Bone;
		LauncherMesh->SetVisibility(EnemyType == E::Shooter || EnemyType == E::TideCaster);
	}
	switch (EnemyType)
	{
	case E::Grunt:
		Block({-4,0,53},{46,48,7},Alloy);
		for (int32 S : {-1,1}) Block({6,33.*S,10},{35,22,15},Bone,FRotator(0,0,-S*13.f));
		Block({36,0,-6},{4,26,6},Gold);
		break;
	case E::Runner:
		Block({-39,0,20},{65,13,9},Gold,FRotator(-12,0,0));
		for (int32 S : {-1,1}) Block({-19,18.*S,49},{37,6,16},Bone,FRotator(-26,0,0));
		Block({8,0,15},{46,49,8},Rust);
		break;
	case E::RuinsMite:
		for (int32 S : {-1,1})
		{
			Block({25,23.*S,14},{56,11,16},Bone,FRotator(10,-S*18.f,0));
			Block({-16,0,22},{64,53,14},Leaf,FRotator(25,0,S*15.f));
		}
		Block({-34,0,4},{34,54,41},Wood);
		break;
	case E::Bulwark: case E::BannerBulwark:
		ShieldMesh->SetRelativeLocation({38,-28,0});
		ShieldMesh->SetRelativeScale3D({.21,.68,.97});
		for (int32 S : {-1,1}) Block({50,-28,S*41.},{6,70,10},Gold);
		Block({52,-28,0},{7,31,31},Bone,FRotator(0,0,45));
		Block({56,-28,0},{5,17,17},Rust,FRotator(0,0,45));
		if (IsElite())
		{
			Block({-28,35,31},{6,6,119},Gold);
			Block({-51,35,71},{45,6,29},Rust);
		}
		break;
	case E::ForgeCharger: case E::MoltenRam: case E::IronRam:
		for (int32 S : {-1,1}) Block({7,S*38.,10},{66,22,44},Alloy);
		for (int32 S : {-1,1})
		{
			Block({41,S*28.,21},{61,13,14},Bone,FRotator(12,S*8.f,0));
			Block({-20,S*25.,31},{22,16,41},Black,FRotator(-18,0,0));
			Block({-24,S*25.,53},{21,16,7},Amber,FRotator(-18,0,0),true);
		}
		Block({36,0,-7},EnemyType==E::IronRam ? FVector(10,53,23) : FVector(7,36,11),Amber,FRotator::ZeroRotator,true);
		Block({14,0,53},EnemyType==E::IronRam ? FVector(57,68,16) : FVector(42,52,12),Rust);
		if (EnemyType==E::IronRam)
			for (int32 S : {-1,1}) Block({-24,S*25.,62},{37,28,10},Gold,FRotator(-18,0,0));
		break;
	case E::Shooter:
		Block({62,34,5},{16,23,26},Black);
		Block({71,34,5},{3,10,12},Amber,FRotator::ZeroRotator,true);
		Block({13,34,17},{23,9,9},Gold);
		Block({-31,0,6},{22,39,51},Alloy);
		break;
	case E::TideCaster:
		for (int32 S : {-1,1}) Block({40,34 + S*30.,5},{13,62,9},Bone,FRotator(0,S*34.f,0));
		for (int32 I=-1; I<=1; ++I) Block({50,34 + 12.*I,5},{46,5,5},Water,FRotator(0,I*8.f,0),true);
		Block({-2,0,54},{40,58,5},Gold);
		break;
	case E::RootWhip:
		for (int32 I=0; I<5; ++I)
		{
			const double Y = (I-2)*15.;
			Block({-20,Y,36 + 6.*(I%2)},{17,13,73},I%2 ? Leaf : Wood,FRotator(-28,I*11.f,(I-2)*12.f));
		}
		for (int32 S : {-1,1}) Block({-11,S*33.,-23},{30,15,68},Wood,FRotator(0,0,S*17.f));
		Block({33,0,-5},{7,27,22},Mint,FRotator(0,0,45),true);
		break;
	case E::BellKeeper:
		Block({8,43,0},{31,33,34},Gold);
		Block({8,43,-18},{42,42,8},Bone);
		Block({8,43,-27},{10,11,13},Amber,FRotator::ZeroRotator,true);
		Block({0,0,55},{58,59,9},Gold);
		Block({0,0,64},{31,34,12},Rust);
		Block({-26,0,-18},{25,61,58},Wood);
		break;
	case E::SeedLobber:
		Block({5,39,22},{22,22,22},Bone,FRotator(45,0,45));
		Block({-28,0,18},{32,63,53},Wood,FRotator(-23,0,0));
		for (int32 S : {-1,1}) Block({-33,S*13.,44},{25,23,23},Bone,FRotator(25,S*30.f,11));
		Block({3,0,51},{39,52,12},Leaf);
		break;
	case E::GateRoller: case E::TwinRoller:
		LeftLegMesh->SetVisibility(false);
		RightLegMesh->SetVisibility(false);
		for (int32 S : {-1,1})
		{
			for (int32 N=0; N<8; ++N)
			{
				const float Pitch = N * 45.f;
				const FVector Radial = FRotator(Pitch,0,0).Vector();
				Block(FVector(0,32.*S,-6) + Radial * 46, {14,22,39}, N%2 ? Alloy : Gold, FRotator(Pitch,0,0));
			}
		}
		for (int32 S : {-1,1})
		{
			Block({0,S*43.,-6},{35,14,35},Black,FRotator(45,0,0));
			Block({0,S*51.,-6},{19,6,19},Water,FRotator(45,0,0),true);
		}
		if (EnemyType==E::TwinRoller)
			for (int32 S : {-1,1}) Block({1,S*47.,40},{14,12,41},Water,FRotator(0,0,-S*26.f),true);
		break;
	case E::MistMage: case E::DeepLantern:
		Block({16,43,6},{11,11,114},Gold);
		Block({16,43,62},{26,26,31},Water,FRotator(0,45,0),true);
		Block({16,43,81},{37,37,8},Black);
		Block({0,0,55},{71,72,10},Alloy);
		Block({-6,0,64},{35,41,12},Gold);
		for (int32 S : {-1,1}) Block({-20,23.*S,-12},{31,24,79},PartTints[0],FRotator(12,0,S*9.f));
		if (EnemyType==E::DeepLantern)
			for (int32 S : {-1,1}) Block({-8,S*38.,63},{19,19,29},Jade,FRotator(0,45,0),true);
		break;
	case E::WaterAmbusher:
		for (int32 S : {-1,1})
		{
			Block({-11,23.*S,44},{43,8,31},Jade,FRotator(-19,0,S*21.f));
			Block({25,29.*S,26},{36,8,8},Bone,FRotator(11,-S*24.f,0));
		}
		Block({-33,0,32},{24,9,74},Water,FRotator(-36,0,0),true);
		break;
	case E::Riveter:
		Block({10,36,-11},{39,38,43},Alloy);
		Block({10,36,-32},{23,24,38},Gold);
		Block({0,0,55},{53,58,10},Rust);
		for (int32 S : {-1,1}) Block({-31,18.*S,12},{21,21,61},Black,FRotator(-7,0,0));
		Block({-38,0,39},{14,58,9},Amber,FRotator::ZeroRotator,true);
		break;
	case E::CoreMender: case E::MasterMender:
		for (int32 S : {-1,1})
		{
			Block({-22,S*31.,27},{22,22,64},Alloy,FRotator(0,0,S*12.f));
			Block({-21,S*38.,59},{15,15,18},Mint,FRotator::ZeroRotator,true);
		}
		Block({36,0,-3},{4,38,10},Pearl);
		Block({36,0,-3},{5,10,38},Pearl);
		Block({1,0,51},{37,56,8},Gold);
		if (EnemyType==E::MasterMender)
			for (int32 S : {-1,1}) Block({-4,S*42.,67},{44,10,9},Gold,FRotator(24,0,0));
		break;
	case E::ChainWarden:
		for (int32 I=0; I<6; ++I) Block({11.*I,44,0},{20,7,8},I%2 ? Bone : Alloy);
		Block({81,44,0},{37,39,39},Black,FRotator(0,35,45));
		Block({84,44,0},{49,14,14},Amber,FRotator::ZeroRotator,true);
		Block({0,0,54},{47,58,10},Gold);
		for (int32 S : {-1,1}) Block({-1,35.*S,11},{43,27,22},Alloy,FRotator(0,0,-S*12.f));
		break;
	case E::Guard:
		Block({0,43,0},{16,15,89},Gold);
		Block({0,43,38},{73,38,34},Alloy);
		Block({0,43,37},{81,13,23},Amber,FRotator::ZeroRotator,true);
		for (int32 S : {-1,1})
		{
			Block({0,S*32.,16},{50,32,25},Bone,FRotator(0,0,-S*9.f));
			Block({-18,S*22.,58},{12,17,48},Gold,FRotator(-28,0,0));
		}
		Block({-3,0,54},{43,64,9},Alloy);
		Block({33,0,-4},{8,27,27},Gold,FRotator(0,0,45));
		break;
	case E::Stormcaller:
		for (int32 S : {-1,1})
		{
			Block({-13,S*51.,31},{21,15,91},Alloy,FRotator(0,0,-S*24.f));
			Block({-10,S*68.,78},{13,10,49},Water,FRotator(0,0,-S*24.f),true);
			Block({0,S*29.,27},{37,42,11},Gold,FRotator(0,0,S*14.f));
		}
		Block({-11,0,61},{18,18,53},Water,FRotator(0,45,0),true);
		Block({32,0,-7},{10,31,29},Bone,FRotator(0,0,45));
		break;
	case E::ZeroCore:
		LeftLegMesh->SetVisibility(false);
		RightLegMesh->SetVisibility(false);
		ShieldMesh->SetVisibility(false);
		for (int32 S : {-1,1})
		{
			Block({4,S*42.,35},{55,31,79},Alloy);
			Block({28,S*40.,37},{21,10,63},Gold);
			Block({1,S*77.,2},{37,106,26},Alloy);
			Block({16,S*123.,0},{62,37,51},Black);
			Block({46,S*125.,0},{15,42,28},Amber,FRotator::ZeroRotator,true);
		}
		for (int32 I=0; I<3; ++I)
		{
			const FLinearColor Color = I==0 ? Gold : I==1 ? Water : Amber;
			Block({11,(I-1)*19.,88},{17,13,29},Color,FRotator(0,45,0),true);
		}
		Block({0,0,-40},{92,93,16},Alloy,FRotator(0,45,0));
		Block({0,0,-54},{57,57,9},Water,FRotator(0,45,0),true);
		// The two locking strips slide with their plates. The luminous
		// spindle and its four toothed claws sit around the real head hitbox.
		for (int32 S : {-1,1})
			Block({33,S*19.,36},{6,7,54},Water,FRotator::ZeroRotator,true);
		Block({0,0,37},{48,48,48},Amber,FRotator(0,0,45),true);
		for (int32 N=0; N<4; ++N)
		{
			const FRotator Angle(0,0,N*90.f);
			Block(FVector(0,0,37)+Angle.RotateVector({0,0,32}),{54,24,8},Gold,Angle);
		}
		VisualParts[6]->SetVisibility(false);
		PartTints[1] = Amber;
		GetCapsuleComponent()->SetCapsuleSize(73,93);
		break;
	case E::WindAlpha:
		for (int32 S : {-1,1})
			Block({-10,S*31.,16},{44,11,14},Gold,FRotator(-26,S*34.f,0));
		break;
	case E::WindDiver: case E::HoverArcher:
		// Use the authored V7 mesh pieces and articulated wings.
		break;
	default: break;
	}
	if (!IsAirborneFoe() && EnemyType != E::ZeroCore)
	{
		// A dark socket behind the wide sight line reads from above as well
		// as head-on. Keep it outside the species-specific animation indices.
		Block({21,0,40},{6,42,16},Black);
		VisualParts[6]->SetRelativeLocation({25,0,40});
		VisualParts[6]->SetRelativeScale3D({.038,.355,.092});
	}
	if (IsElite())
	{
		for (int32 S : {-1,1})
			Block({0,S*12.,80},{9,11,29},Gold,FRotator(0,0,S*27.f),true);
		Block({0,0,91},{10,10,17},Amber,FRotator(0,45,0),true);
	}
}
