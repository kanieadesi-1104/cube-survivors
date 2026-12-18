#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;
struct FExpeditionProfile;

// Coordinates use the camp's local frame, facing the three bridges along +X.
namespace Outpost
{
    constexpr uint32 Ink=0x132336, Slate=0x324759, Flint=0x647283, Silver=0xB6C3CB, Linen=0xFFE5BB;
    constexpr uint32 Bark=0x472F36, Oak=0x80523F, Cedar=0xB6754B, Brass=0xDA9347, Gold=0xFFC16B;
    constexpr uint32 Fire=0xFF6B32, Glow=0xFFDB84, Ruby=0xB53336, Teal=0x0F8586, Jade=0x42DFBF, Pale=0x94FCED;
    constexpr uint32 Spruce=0x183C43, Pine=0x176058, Leaf=0x459A6E, Sea=0x193551, Foam=0x7DD8E7;
    constexpr uint32 Plum=0x443651, Blue=0x3F6A9C, Indigo=0x223656;
    enum ELayer : int32 { Village, Horizon, Wheel, Bonfire, Glints, Tide, Dial, Banners, Embers, TitleDock, Count };
    struct FBlocks
    {
        explicit FBlocks(const FExpeditionProfile& InProgress) : Progress(InProgress) {}
        const FExpeditionProfile& Progress;
        FRandomStream Rand{1096};
        struct FBatch
        {
            TArray<FTransform> Transforms;
            TArray<float> Paint;
            FVector Pivot = FVector::ZeroVector;
        };
        FBatch Batches[Count];
        ELayer Layer = Village;
        FVector Offset = FVector::ZeroVector;
        FRotator Angle = FRotator::ZeroRotator;
        void Place(FVector Base = FVector::ZeroVector, float Yaw=0);
        void Box(FVector At, FVector Span, uint32 Color, double Light=0, FRotator Rotation=FRotator::ZeroRotator);
        void Beam(FVector A, FVector B, double Width, uint32 Color, double Light=0, double Height=0);
        void Ring(FVector At, double Radius, double Width, double Depth, uint32 Color, int32 Sides=12, double Light=0);
        void Lamp(FVector At, double Scale=1, uint32 Color=Glow);
        void PineTree(FVector At, double Height);
        void Basin();
        void Yard();
        void Gate();
        void HorizonRoads(bool bRebuilding=false);
        void Cabin(int32 Id);
        void Figure(FVector Foot, uint32 Coat, int32 Job);
        void Gear();
        void Night();
        void Lookout();
        void Upload(TArray<TObjectPtr<UInstancedStaticMeshComponent>>& BlockGroups);
    };
}
