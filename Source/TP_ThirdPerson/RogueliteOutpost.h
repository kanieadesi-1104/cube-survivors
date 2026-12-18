#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteOutpost.generated.h"

class ACameraActor;
class ARoguelitePlayerCharacter;
class ARoguelitePlayerController;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
struct FExpeditionProfile;

// Only scenery. Interaction, blockers and the practice arena are owned by the camp.
UCLASS()
class ARogueliteOutpost final : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteOutpost();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    static FVector Station(int32 Id);
    // Set before FinishSpawning. The ending animates the missing spans.
    bool bHomecoming = false;

private:
    void Paint(const FExpeditionProfile& Progress);
    void UpdatePortrait(ARoguelitePlayerController* PC, ACameraActor* Lens, float Step);
    void ReleasePortrait();
    int32 PortraitKey=INDEX_NONE;
    UPROPERTY(Transient) TObjectPtr<ARoguelitePlayerCharacter> Portrait;
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> PortraitLights;
    UPROPERTY(Transient) TArray<TObjectPtr<UInstancedStaticMeshComponent>> BlockGroups;
    UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> Lights;
    UPROPERTY(Transient) TArray<TObjectPtr<AActor>> Atmosphere;
    UPROPERTY(Transient) TArray<TObjectPtr<USceneComponent>> Daylights;
    uint32 LastStories = 0, LastBlueprints = 0, LastTrials = 0;
    double Age = 0;
    double LastFrame = 0;
    double NextCheck = 0;
};
