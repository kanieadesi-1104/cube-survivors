#include "RogueliteOutpost.h"
#include "RogueliteOutpostArt.h"
#include "RogueliteJourney.h"
#include "RogueliteRegionSky.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

FVector ARogueliteOutpost::Station(int32 Id)
{
    static const FVector Points[]={{-150,-480,50},{-150,480,50},{1040,0,90},
        {476,-672,59},{476,672,59},{-825,-648,59},{-825,648,59}};
    return Points[FMath::Clamp(Id,0,6)];
}

ARogueliteOutpost::ARogueliteOutpost()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Anchor")));
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bTickEvenWhenPaused=true;
}

void ARogueliteOutpost::BeginPlay()
{
    Super::BeginPlay();
    UStaticMesh* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel"));
    if (!Cube || !Material)
    {
        UE_LOG(LogTemp,Error,TEXT("OUTPOST missing instancing material or cube"));
        return;
    }
    for (int32 I=0;I<Outpost::Count;++I)
    {
        auto* Group=NewObject<UInstancedStaticMeshComponent>(this);
        AddInstanceComponent(Group);
        Group->SetupAttachment(GetRootComponent());
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetCanEverAffectNavigation(false);
        Group->SetGenerateOverlapEvents(false);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCastShadow(I==Outpost::Village);
        Group->SetVisibleInRayTracing(false);
        Group->SetReceivesDecals(false);
        Group->SetStaticMesh(Cube);
        Group->SetMaterial(0,Material);
        Group->SetNumCustomDataFloats(6);
        Group->RegisterComponent();
        BlockGroups.Add(Group);
    }
    if (const auto* J=RogueJourney::Get(this)) Paint(J->Profile);
    // The first area is ready before leaving camp. Isolate daylight until
    // departure without unloading the level or rebuilding its navigation.
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("SurveyDaylight"))) continue;
        if (auto* Day=It->GetRootComponent(); Day && Day->IsVisible())
        {
            Day->SetVisibility(false,true);
            Daylights.Add(Day);
        }
    }
    if (auto* Sky=SpawnRogueliteRegionSky(*GetWorld(),bHomecoming?5:0))
    {
        Sky->SetActorLocation(GetActorLocation());
        Sky->SetActorScale3D(FVector(358));
        Atmosphere.Add(Sky);
    }
    // A paused menu must never inherit a black frame's adaptation history.
    // The camp uses the same moonlight exposure for its two cameras.
    if (auto* Volume=GetWorld()->SpawnActor<APostProcessVolume>())
    {
        Volume->bUnbound=true;
        Volume->Priority=25;
        auto& Post=Volume->Settings;
        Post.bOverride_AutoExposureMethod=true;
        Post.AutoExposureMethod=AEM_Manual;
        Post.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
        Post.AutoExposureApplyPhysicalCameraExposure=false;
        Post.bOverride_AutoExposureBias=true;
        Post.AutoExposureBias=.42f;
        Post.bOverride_BloomIntensity=true;
        Post.BloomIntensity=.22f;
        Post.bOverride_VignetteIntensity=true;
        Post.VignetteIntensity=.25f;
        Post.bOverride_LensFlareIntensity=true;
        Post.LensFlareIntensity=0;
        Atmosphere.Add(Volume);
    }
    if (auto* Moon=GetWorld()->SpawnActor<ADirectionalLight>(GetActorLocation()+FVector(0,0,1600),FRotator(-41,-35,0)))
    {
        auto* Light=Moon->GetLightComponent();
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetLightColor(FLinearColor(bHomecoming?FColor(255,207,154):FColor(165,197,255)));
        Light->SetIntensity(3.35f);
        Atmosphere.Add(Moon);
    }
    // Cool, shadowless sky bounce keeps the eaves and the heroes readable
    // when the selected preset doesn't provide indirect illumination.
    if (auto* Bounce=GetWorld()->SpawnActor<ADirectionalLight>(GetActorLocation()+FVector(0,0,1510),FRotator(-27,145,0)))
    {
        auto* Source=Bounce->GetLightComponent();
        Source->SetMobility(EComponentMobility::Movable);
        Source->SetCastShadows(false);
        Source->SetLightColor(FLinearColor(FColor(149,194,247)));
        Source->SetIntensity(1.58f);
        Atmosphere.Add(Bounce);
    }
    if (auto* Sky=GetWorld()->SpawnActor<ASkyLight>(GetActorLocation()+FVector(0,0,400),FRotator::ZeroRotator))
    {
        auto* Light=Sky->GetLightComponent();
        Light->SetMobility(EComponentMobility::Movable);
        Light->SetIntensity(2.30f);
        Light->RecaptureSky();
        Atmosphere.Add(Sky);
    }
    auto Light=[this](FVector At,FColor Color,float Radius,float Lumens)
    {
        auto* Glow=NewObject<UPointLightComponent>(this);
        AddInstanceComponent(Glow);
        Glow->SetupAttachment(GetRootComponent());
        Glow->SetRelativeLocation(At);
        Glow->SetMobility(EComponentMobility::Movable);
        Glow->SetIntensityUnits(ELightUnits::Lumens);
        Glow->SetIntensity(Lumens);
        Glow->SetAttenuationRadius(Radius);
        Glow->SetSourceRadius(37);
        Glow->SetLightColor(FLinearColor(Color));
        Glow->SetCastShadows(false);
        Glow->RegisterComponent();
        Lights.Add(Glow);
    };
    Light({-1010,298,129},{255,123,47},503,270);
    Light({-793,84,349},{255,179,107},881,1190);
    Light({262,-12,440},{165,235,255},720,774);
    Light({868,0,222},{255,192,88},583,385);
    for (int32 I=3;I<=6;++I)
        Light(Station(I)+FVector(0,I%2?97.:-97.,146),I==5?FColor(105,211,255):FColor(255,165,87),436,178);
    LastFrame=GetWorld()->GetRealTimeSeconds();
}

void ARogueliteOutpost::Paint(const FExpeditionProfile& Progress)
{
    LastStories=Progress.Stories | (Progress.bRepaired ? 16u : 0);
    LastTrials=Progress.Trials;
    LastBlueprints=Progress.Blueprints;
    Outpost::FBlocks Art(Progress);
    Art.Basin();
    Art.Yard();
    Art.Gate();
    Art.Gear();
    for (int32 I=3;I<=6;++I) Art.Cabin(I);
    Art.HorizonRoads(bHomecoming);
    Art.Night();
    Art.Upload(BlockGroups);
}

void ARogueliteOutpost::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (BlockGroups.Num()!=Outpost::Count) return;
    const double Now=GetWorld()->GetRealTimeSeconds();
    Age+=FMath::Clamp(Now-LastFrame,0.,.085);
    LastFrame=Now;
    // The opening overview follows a slow arc above the western landing.
    // Move only its camera, including on the paused setup and title screens.
    auto* PC=Cast<ARoguelitePlayerController>(GetWorld()->GetFirstPlayerController());
    auto* Lens=PC ? Cast<ACameraActor>(PC->GetViewTarget()) : nullptr;
    if (Lens && Lens->ActorHasTag(TEXT("SurveyOverlook")) && PC->PlayerCameraManager &&
        PC->Controls.Shake>0.f && !PC->Controls.bLowFlash)
    {
        const double U=FMath::Sin(Age*.106);
        const double V=FMath::Sin(Age*.077);
        Lens->SetActorLocationAndRotation(GetActorLocation()+FVector(-2340+95*V,-985+144*U,795+54*V),
            FRotator(-10.6-.95*V,1.8-1.61*U,0));
        PC->PlayerCameraManager->UpdateCamera(0);
    }
    if (Age>=NextCheck)
    {
        NextCheck=Age+.5;
        const auto* J=RogueJourney::Get(this);
        if (J && ((J->Profile.Stories | (J->Profile.bRepaired?16u:0))!=LastStories || J->Profile.Blueprints!=LastBlueprints || J->Profile.Trials!=LastTrials))
            Paint(J->Profile);
    }
    const bool bCalm=PC && PC->Controls.bLowFlash;
    const double Flicker=bCalm?0.:FMath::Sin(Age*11)*.1+FMath::Sin(Age*17)*.064+FMath::Cos(Age*27)*.035;
    if (Lights.Num()>0) Lights[0]->SetIntensity(270*(1+Flicker));
    using namespace Outpost;
    if (bHomecoming || (LastStories&(8u|16u)))
        BlockGroups[Wheel]->SetRelativeRotation(FRotator(bHomecoming?-FMath::Max(0.,Age-4.28)*32.:-Age*12,0,0));
    if (bHomecoming)
        for (int32 I=4;I<Lights.Num();++I)
            Lights[I]->SetIntensity(380.f*FMath::SmoothStep(4.8f,5.35f,float(Age)-.26f*(I-4)));
    BlockGroups[Bonfire]->SetRelativeScale3D(FVector(1,1,1+Flicker));
    BlockGroups[Bonfire]->SetRelativeRotation(FRotator(0,Age*17,0));
    BlockGroups[Glints]->SetRelativeLocation({16*FMath::Sin(Age*.84),19*FMath::Sin(Age*.71),15*FMath::Sin(Age*.91)});
    BlockGroups[Tide]->SetRelativeLocation({64*FMath::Sin(Age*.33),93*FMath::Sin(Age*.44),7*FMath::Sin(Age*.76)});
    BlockGroups[Dial]->SetRelativeRotation(FRotator(0,0,Age*11));
    BlockGroups[Banners]->SetRelativeLocation({3*FMath::Sin(Age*2),4*FMath::Sin(Age*1.3),0});
    BlockGroups[Embers]->SetRelativeLocation({37*FMath::Sin(Age*.4),15*FMath::Cos(Age*.44),51*FMath::Sin(Age*.8)});
}

void ARogueliteOutpost::EndPlay(const EEndPlayReason::Type Reason)
{
    for (AActor* Item:Atmosphere) if (IsValid(Item)) Item->Destroy();
    Atmosphere.Reset();
    if (Reason==EEndPlayReason::Destroyed)
        for (USceneComponent* Light:Daylights)
            if (IsValid(Light)) Light->SetVisibility(true,true);
    Daylights.Reset();
    Super::EndPlay(Reason);
}
