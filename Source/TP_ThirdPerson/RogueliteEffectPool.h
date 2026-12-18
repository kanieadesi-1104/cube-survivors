#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RogueliteEffectPool.generated.h"

class ARoguelitePresentation;

namespace RogueEffects
{
    // Pulse uses one whole revolution sampled every 7.5 degrees.
    inline constexpr int32 RingSegments=48;
}

// Only the fixed layouts of tracers, sparks and expanding rings are reusable. Warnings
// have gameplay owners and never enter the cache. No reference can keep a
// level alive, and no cache is shared by different worlds or PIE sessions.
UCLASS(Transient)
class URogueliteEffectPool : public UWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Deinitialize() override;
    virtual void OnWorldEndPlay(UWorld& InWorld) override;

#if !UE_BUILD_SHIPPING
    void StartSample();
    void LogSample(const FString& Scene) const;
#endif
private:
    friend class ARoguelitePresentation;
    friend class FRogueEnemyEffectTest;
    ARoguelitePresentation* Take(int32 Layout,float Radius);
    bool Return(ARoguelitePresentation& Effect);
    void Remove(ARoguelitePresentation& Effect);
    void Clear();

    // 2 = bullet, 3/7 = ordinary impact, 6/12 = defeat, with and
    // without reduced flash. Each bucket has a fixed material grouping.
    // A ring has one material, one component and 48 short tangent segments.
    TArray<TWeakObjectPtr<ARoguelitePresentation>> Idle[RogueEffects::RingSegments+1];
    bool bClosing = false;
#if !UE_BUILD_SHIPPING
    int32 Traces = 0, TraceReuse = 0, Impacts = 0, ImpactReuse = 0, PeakIdle = 0;
    int32 Rings = 0, RingReuse = 0, ExactRadii = 0;
#endif
};
