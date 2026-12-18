#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RogueliteEffectPool.generated.h"

class ARoguelitePresentation;

// Only the fixed layouts of brief tracers and sparks are reusable. Warnings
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
    ARoguelitePresentation* Take(int32 Layout);
    bool Return(ARoguelitePresentation& Effect);
    void Remove(ARoguelitePresentation& Effect);
    void Clear();

    // 2 = bullet, 3/7 = ordinary impact, 6/12 = defeat, with and
    // without reduced flash. Each bucket has a fixed material grouping.
    TArray<TWeakObjectPtr<ARoguelitePresentation>> Idle[13];
    bool bClosing = false;
#if !UE_BUILD_SHIPPING
    int32 Traces = 0, TraceReuse = 0, Impacts = 0, ImpactReuse = 0, PeakIdle = 0;
#endif
};
