#include "RogueliteFoeVerification.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"

void ARogueliteFoeVerification::StartFurnaceCheck()
{
    if (IsValid(Cover)) Cover->Destroy();
    // Same dimensions and collision as the tall and short furnaces in BuildRegion.
    // The first clips only the capsule side; the second blocks the direct sightline.
    const bool bEdge = Sample == 0;
    const double Height = Sample == 2 ? 220. : 270.;
    NewFoe(ERogueliteEnemyType::WindDiver, 1480, 3);
    auto* Furnace = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-800, bEdge ? 190. : 0., Height * .5), FRotator::ZeroRotator);
    if (!Enemy || !Furnace) { Check(false, TEXT("flight furnace fixture spawned")); Finish(); return; }
    // Spawned actors may tick in the remainder of the setup frame. Start sampling at a frame boundary.
    Enemy->SetActorTickEnabled(false);
    auto* Mesh = Furnace->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
    Furnace->SetActorScale3D(FVector(3.62,3.42,Height / 100.));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Mesh->SetCollisionObjectType(ECC_WorldStatic);
    Mesh->SetMobility(EComponentMobility::Static);
    Cover = Furnace;
    const FVector Eye(-1480,0,263);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(FlightFixture),false,Enemy);
    Query.AddIgnoredActor(Player);
    FHitResult Hit;
    const bool bRayBlocked = GetWorld()->LineTraceTestByChannel(Eye,Player->GetActorLocation(),ECC_Visibility,Query);
    const bool bBodyBlocked = GetWorld()->SweepSingleByChannel(Hit,Eye,FVector(-400,0,263),FQuat::Identity,
        ECC_Pawn,Enemy->GetCapsuleComponent()->GetCollisionShape(),Query) && Hit.GetActor()==Furnace;
    Check(bBodyBlocked && bRayBlocked != bEdge, TEXT("production-size furnace intersects body with specified eye clearance"));
    PreviousFlightPosition = Enemy->GetActorLocation();
    MaxSideTravel = 0;
    PeakFlightStep = 0;
    Next(EStep::AirFurnace);
}

void ARogueliteFoeVerification::RunFurnaceCheck(float Age, float DeltaSeconds)
{
    if (!IsValid(Enemy)) { Check(false, TEXT("flight obstacle test lost enemy")); Finish(); return; }
    const FVector Here = Enemy->GetActorLocation();
    if (!Enemy->IsActorTickEnabled())
    {
        PreviousFlightPosition = Here;
        Enemy->SetActorTickEnabled(true);
        return;
    }
    const float StepDistance = FVector::Dist2D(PreviousFlightPosition, Here);
    PeakFlightStep = FMath::Max(PeakFlightStep, StepDistance);
    // This checks discontinuous crossings, not movement speed. Activation can place two actor
    // updates between verifier samples. Their measured total at 60 FPS is 13.8 cm.
    const float MaxStep = FMath::Max(Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(),
        2.f * Enemy->MoveSpeed * DeltaSeconds + 2.f);
    FHitResult Crossing;
    FCollisionQueryParams Trace(SCENE_QUERY_STAT(FlightFurnaceCrossing),false,Enemy);
    const bool bCrossedFurnace = GetWorld()->LineTraceSingleByChannel(Crossing, PreviousFlightPosition,
        Here, ECC_Visibility, Trace) && Crossing.GetActor() == Cover;
    if (StepDistance > MaxStep || bCrossedFurnace)
    {
        UE_LOG(LogTemp, Error, TEXT("V8_FLIGHT_FURNACE step from=%s to=%s dt=%.5f"),
            *PreviousFlightPosition.ToCompactString(), *Here.ToCompactString(), DeltaSeconds);
        Check(false, TEXT("flier bypassed furnace by discontinuous displacement"));
        if (++Sample == 3) Finish();
        else StartFurnaceCheck();
        return;
    }
    PreviousFlightPosition = Here;
    MaxSideTravel = FMath::Max(MaxSideTravel, float(FMath::Abs(Here.Y)));
    if (!Enemy->IsTelegraphing() && Age < 12.f) return;
    UE_LOG(LogTemp, Display, TEXT("V8_FLIGHT_FURNACE case=%d elapsed=%.3f max_side=%.1f max_step=%.1f warning=%d position=%s"),
        Sample, Age, MaxSideTravel, PeakFlightStep, Enemy->IsTelegraphing(), *Here.ToCompactString());
    const bool bClearedSide = Sample == 0 ? MaxSideTravel > 24.f : Sample == 1 ? MaxSideTravel > 171.f : true;
    Check(Enemy->IsTelegraphing() && Here.X > -590 && bClearedSide
        && Enemy->GetAttackProgress() < .2f && Player->GetShield() == StartShield,
        TEXT("flier clears furnace and starts its real warning on stationary player without reset"));
    if (++Sample == 3) Finish();
    else StartFurnaceCheck();
}
