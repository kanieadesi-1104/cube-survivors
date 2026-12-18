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
        struct FPalette { FColor Horizon, Zenith, DistantRidge, NearRidge; };
        const FPalette Palettes[] = {
            { FColor(108,118,165), FColor(12,21,52), FColor(53,70,105), FColor(33,50,81) },
            { FColor(215,222,183), FColor(105,165,188), FColor(153,175,155), FColor(108,141,126) },
            { FColor(178,206,211), FColor(85,129,171), FColor(130,164,179), FColor(96,134,155) },
            { FColor(226,166,126), FColor(98,83,119), FColor(170,121,115), FColor(119,88,98) },
            { FColor(229,187,142), FColor(55,76,119), FColor(139,155,173), FColor(77,102,126) }
        };
        const FPalette& P = Palettes[FMath::Clamp(FloorNumber,0,4)];
        MID->SetVectorParameterValue(TEXT("Horizon"), FLinearColor(P.Horizon));
        MID->SetVectorParameterValue(TEXT("Zenith"), FLinearColor(P.Zenith));
        MID->SetVectorParameterValue(TEXT("DistantRidge"), FLinearColor(P.DistantRidge));
        MID->SetVectorParameterValue(TEXT("NearRidge"), FLinearColor(P.NearRidge));
    }
    return Sky;
}
