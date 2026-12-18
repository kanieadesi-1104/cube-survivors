#pragma once

#include "CoreMinimal.h"

class AActor;
struct FRogueliteRoom;

namespace RogueRegionArt
{
    // Scene dressing in centimetres. The dungeon publishes these through its
    // shared voxel material. None of the pieces participate in collision.
    struct FBlock
    {
        FVector Where;
        FVector Size;
        FRotator Facing;
        FColor Tint;
        float Glow = 0.f;
    };

    void Compose(const TArray<FRogueliteRoom>& Rooms,const FRogueliteRoom& Site,int32 Floor,
        int32 Seed,TArray<FBlock>& Surface,TArray<FBlock>& Outline);
    void MovingDetails(const FRogueliteRoom& Site,int32 Floor,TArray<FBlock>& Parts);
    void Animate(AActor& Group,const FRogueliteRoom& Site,int32 Floor,float Time,float Delta);
}
