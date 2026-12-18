#pragma once

#include "CoreMinimal.h"

class UInstancedStaticMeshComponent;

namespace RogueGear
{
    // The blade has already followed through while the return pass waits.
    // Keep both the fighter and the mesh at the same end of the swing.
    struct FBladeMotion
    {
        float Blend;
        float Progress;
        float Sweep;

        FBladeMotion(float Phase, float Start, float End, bool bDoubleCut, bool bReturn)
        {
            if (End <= Start) { Blend = Progress = Sweep = 0.f; return; }
            const bool bHolding = bDoubleCut && (bReturn ? Phase < Start : Phase > End);
            Blend = bHolding ? 1.f : Phase < Start ? FMath::SmoothStep(0.f, Start, Phase) :
                1.f - FMath::SmoothStep(End, 1.f, Phase);
            Progress = FMath::Clamp((Phase - Start) / (End - Start), 0.f, 1.f);
            Sweep = bReturn ? 1.f - Progress : Progress;
        }
    };

    // All dimensions and angles are local to the authored grip. The
    // assembly is rebuilt on equip only and follows the real weapon.
    void Fit(UInstancedStaticMeshComponent& Parts, int32 Family, int32 Variant);
}
