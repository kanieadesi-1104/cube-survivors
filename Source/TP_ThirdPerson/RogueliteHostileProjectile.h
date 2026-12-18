#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteHostileProjectile.generated.h"

class UStaticMeshComponent;
class UInstancedStaticMeshComponent;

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
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Fletching;
    FVector FlightVelocity = FVector::ZeroVector;
    float HitDamage = 1.0f;
    bool bSpent = false;
    TSharedPtr<bool> VolleyDamageApplied;
    FString SourceName, AttackName;
    bool bRay = false;
    int32 PaintedPalette = INDEX_NONE;
    void RefreshPigments();
    int32 FiringRoom = INDEX_NONE;
    int32 FiringFloor = INDEX_NONE;
};
