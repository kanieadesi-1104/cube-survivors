#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteEnemySignals.h"
#include "RoguelitePresentation.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UAudioComponent;

// Lightweight, collision-free runtime effects. No debug drawing dependency.
UCLASS()
class TP_THIRDPERSON_API ARoguelitePresentation : public AActor
{
    GENERATED_BODY()
public:
    ARoguelitePresentation();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    static void ResetTransientEffects(UWorld* World);
    void HoldWarning(AActor* Attacker);
    void ActivateAreaBoundary();
    static ARoguelitePresentation* Telegraph(UWorld* World, const FVector& Ground, const FVector& Direction, float Radius, float HalfAngle, float Duration,
        RogueEnemySignals::EMarker Marker = RogueEnemySignals::EMarker::Strike);
    static ARoguelitePresentation* AirStrikeMark(UWorld* World, const FVector& Ground, const FVector& Incoming, float Radius, float Duration, bool bShot);
    static ARoguelitePresentation* ChargeLane(UWorld* World, const FVector& Ground, const FVector& Direction,
        float Travel, float ContactRadius, float ForwardLimit, float Duration, bool bProjectile = false);
    static void SweepTrail(UWorld* World, const FVector& Center, const FVector& Direction, float Radius, float FromAngle, float ToAngle, bool Empowered = false, bool bHostile = false);
    static void ThrustTrail(UWorld* World, const FVector& Center, const FVector& Direction, float Range);
    static void Impact(UWorld* World, const FVector& Location, const FVector& Direction, bool Lethal = false);
    static void Pulse(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color, float Duration = .36f);
    static void Tracer(UWorld* World, const FVector& A, const FVector& B, const FLinearColor& Color, float Duration = .10f);
    static ARoguelitePresentation* SpawnWarning(UWorld* World, const FVector& Ground, float Duration);
    static void Sound(UWorld* World, FName Cue, const FVector& Location, float Volume = 1.0f);
    // Observes the last component actually allocated by the audio device, not a requested-play counter.
    static UAudioComponent* GetLastDispatchedSound();
    float GetProgress() const;
    bool IsTelegraph() const { return bTelegraph; }
#if !UE_BUILD_SHIPPING
    void AppendDangerEdgeSamples(TArray<FVector>& Points) const;
#endif
    int32 GetVisiblePieceCount() const;
private:
    struct FVisualPiece
    {
        int32 Group = INDEX_NONE;
        int32 Instance = INDEX_NONE;
        FTransform Initial;
        FVector Velocity = FVector::ZeroVector;
        FVector Spin = FVector::ZeroVector;
    };
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> Pieces;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
    TArray<FLinearColor> Palette;
    TArray<FVisualPiece> Visuals;
    float Age = 0;
    float Lifetime = 0.3f;
    bool bTelegraph = false;
    bool bBurst = false;
    bool bPulse = false;
    bool bAwaitRelease = false;
    bool bAreaBoundary = false;
    TWeakObjectPtr<AActor> WarningSource;
    friend class URogueliteEffectPool;
    static ARoguelitePresentation* AcquireEffect(UWorld* World, const FVector& Position, int32 Layout,float Radius=0);
    float RingRadius = 0;
    bool LayoutIsIntact(int32 Layout) const;
    void FinishRewrite();
    bool bIdle = false;
    int32 ReusableLayout = 0;
    int32 RewriteIndex = INDEX_NONE;
    uint32 BurstRevision = 0;
    FLinearColor EffectColor = FLinearColor::White;
    void AddPiece(const FVector& Location, const FVector& Scale, const FRotator& Rotation, const FLinearColor& Color, const FVector& Velocity = FVector::ZeroVector, const FVector& Spin = FVector::ZeroVector);
    void AddArc(float Radius, float FromAngle, float ToAngle, float Width, const FLinearColor& Color, float Height = 0);
    void AddLine(const FVector& Start, const FVector& End, float Width, const FLinearColor& Color, float Thickness = 1.0f);
};
