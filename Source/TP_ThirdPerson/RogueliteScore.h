#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "RogueliteScore.generated.h"

class UAudioComponent;
class UQuartzClockHandle;
class ARoguelitePlayerController;
struct FStreamableHandle;

// A fresh transport belongs to one playable world. Pausing a fight leaves
// menu music alive and lets gain changes be heard before closing Settings.
UCLASS()
class URogueliteScore final : public UTickableWorldSubsystem
{
    GENERATED_BODY()
public:
    virtual void Tick(float DeltaTime) override;
    virtual void PreDeinitialize() override;
    virtual bool IsTickableWhenPaused() const override { return true; }
    virtual TStatId GetStatId() const override;
    virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;

private:
    void BeginSong(int32 Next, double Now);
    void StopSong(float Seconds);
    void SetAmbience(int32 Region);
    void Mix(int32 Theme, int32 Region, int32 Energy, const ARoguelitePlayerController& PC, double Now);
    void WarmBank();
    UPROPERTY(Transient) TObjectPtr<UQuartzClockHandle> Transport;
    UPROPERTY(Transient) TArray<TObjectPtr<UAudioComponent>> Stems;
    UPROPERTY(Transient) TObjectPtr<UAudioComponent> Environment;
    TSharedPtr<FStreamableHandle> Bank;
    int32 Song = INDEX_NONE;
    int32 Area = INDEX_NONE;
    int32 Bar = INDEX_NONE;
    int32 Layer = 0;
    double Start = 0;
    double LastUpdate = 0;
    float Intensity[3] = {1,0,0};
    float Duck = 1;
    float Applied[4] = {-1,-1,-1,-1};
#if !UE_BUILD_SHIPPING
    bool Probe(ARoguelitePlayerController& PC, double Now);
    double ProbeStart = -1;
    int32 ProbeIndex = INDEX_NONE;
    int32 ProbeErrors = 0;
    int32 ProbePlayed = 0;
    int32 ProbeVoice = 0;
#endif
};
