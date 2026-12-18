#include "RogueliteRegionSky.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

AActor* SpawnRogueliteRegionSky(UWorld& World, int32 FloorNumber)
{
    UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/V7/M_RegionSky.M_RegionSky"));
    if (!Sphere || !Material) return nullptr;
    AStaticMeshActor* Sky = World.SpawnActor<AStaticMeshActor>();
    if (!Sky) return nullptr;
    // Sky materials share the far depth plane. Hide the preloaded region's
    // sky as well as its lamps while the camp or the homecoming is visible.
    if (FloorNumber>=1 && FloorNumber<=4) Sky->Tags.Add(TEXT("SurveyDaylight"));
    UStaticMeshComponent* Mesh = Sky->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCastShadow(false);
    Mesh->SetVisibleInRayTracing(false);
    Mesh->SetReceivesDecals(false);
    Mesh->SetStaticMesh(Sphere);
    Mesh->SetWorldScale3D(FVector(2200.f));
    UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0, Material);
    if (MID)
    {
        struct FPalette { FColor Horizon, Zenith, DistantRidge, NearRidge, Cloud, Sun; int32 Elevation; };
        const FPalette Palettes[] = {
            { {91,111,166}, {9,21,57}, {53,74,113}, {34,53,81}, {71,87,138}, {0,0,0}, 41 },
            { {181,206,186}, {70,142,185}, {107,156,144}, {65,111,107}, {216,225,210}, {248,214,150}, 42 },
            { {152,192,208}, {37,94,153}, {93,135,168}, {56,99,131}, {207,221,246}, {148,200,242}, 54 },
            { {219,134,95}, {62,60,109}, {151,92,89}, {84,62,81}, {214,148,124}, {255,162,93}, 37 },
            { {206,154,117}, {56,56,126}, {130,109,143}, {83,69,115}, {234,190,166}, {247,185,149}, 49 },
            { {240,173,136}, {80,110,175}, {154,123,136}, {89,83,118}, {232,177,158}, {251,179,105}, 41 }
        };
        const FPalette& P = Palettes[FMath::Clamp(FloorNumber,0,5)];
        MID->SetVectorParameterValue(TEXT("Horizon"), FLinearColor(P.Horizon));
        MID->SetVectorParameterValue(TEXT("Zenith"), FLinearColor(P.Zenith));
        MID->SetVectorParameterValue(TEXT("DistantRidge"), FLinearColor(P.DistantRidge));
        MID->SetVectorParameterValue(TEXT("NearRidge"), FLinearColor(P.NearRidge));
        MID->SetVectorParameterValue(TEXT("CloudLight"), FLinearColor(P.Cloud));
        MID->SetVectorParameterValue(TEXT("Sunlight"), FLinearColor(P.Sun));
        const FVector Direction=-FRotator(-P.Elevation,-34,0).Vector();
        MID->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(Direction.X,Direction.Y,Direction.Z));
    }
    return Sky;
}
