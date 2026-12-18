#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteHostileProjectile.generated.h"

class UInstancedStaticMeshComponent;
namespace RogueEnemySignals { struct FStyle; }

// Identical head, sweep centre, and trailing feathers in practice and combat.
namespace RogueBoltShape
{
    constexpr int32 PartCount = 8;
    void Prepare(UInstancedStaticMeshComponent& Mesh);
    void Paint(UInstancedStaticMeshComponent& Mesh, const RogueEnemySignals::FStyle& Style);
}

UCLASS()
class TP_THIRDPERSON_API ARogueliteHostileProjectile : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteHostileProjectile();
    void Launch(AActor* Shooter, const FVector& Direction, float Speed, float Damage, TSharedPtr<bool> SharedVolleyDamage = nullptr);
    virtual void Tick(float DeltaSeconds) override;
    bool Dispel();
    FString GetDamageLabel() const { return SourceName + TEXT(" · ") + AttackName; }
    FVector GetFlightVelocity() const { return FlightVelocity; }
    static constexpr float Radius = 12.0f;
    static constexpr float TravelSeconds = 4.5f;
private:
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BoltMesh;
    FVector FlightVelocity = FVector::ZeroVector;
    float HitDamage = 1.0f;
    bool bSpent = false;
    TSharedPtr<bool> VolleyDamageApplied;
    FString SourceName, AttackName;
    bool bRay = false;
    int32 PaintedPalette = INDEX_NONE;
    bool bPaintedLowFlash = false;
    void RefreshPigments();
    int32 FiringRoom = INDEX_NONE;
    int32 FiringFloor = INDEX_NONE;
};
