#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteFinale.generated.h"

class ACameraActor;
class ARoguelitePlayerCharacter;
class ARoguelitePlayerController;
class ARogueliteOutpost;
class UInstancedStaticMeshComponent;
struct FExpeditionPage;
namespace Outpost { struct FBlocks; }

// A real-time stage for the short rescue and the three shots of the ending.
// It starts only after the expedition ledger is closed. The simulation stays
// paused and the stage owns neither rewards nor profile transitions.
UCLASS()
class ARogueliteFinale final : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteFinale();
    static bool Present(ARoguelitePlayerController& PC,bool bVictory);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    bool Begin(ARoguelitePlayerController& PC,ARoguelitePlayerCharacter& Hero,bool bVictory);
    void Finish(bool bSkipped);
    void Frame(float Time,float Step);
    void Camera(FVector Eye,FVector Look,float Field,bool bCut=false);
    void Rescue(Outpost::FBlocks& Art,float Time,float Step);
    void Reconnect(Outpost::FBlocks& Art,float Time);
    void Table(Outpost::FBlocks& Art,float Time);
    void Cue(float When,FName Name,float Gain);
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Pieces;
    UPROPERTY(Transient) TObjectPtr<ACameraActor> Lens;
    UPROPERTY(Transient) TObjectPtr<ARogueliteOutpost> Landing;
    TWeakObjectPtr<AActor> Before;
    TWeakObjectPtr<ARoguelitePlayerController> Viewer;
    TWeakObjectPtr<ARoguelitePlayerCharacter> Traveller;
    TSharedPtr<FExpeditionPage> Captions;
    FTransform Rest;
    FVector RescueEye=FVector::ZeroVector;
    bool bWon=false, bDismissing=false, bWasCollidable=false;
    double LastTime=0;
    float Duration=0, Age=0, LastFrame=-1;
};
