#include "RogueliteHostileProjectile.h"
#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RoguelitePresentation.h"
#include "RogueliteExpedition.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"

void RogueBoltShape::Prepare(UInstancedStaticMeshComponent& Mesh)
{
    Mesh.SetCanEverAffectNavigation(false);
    Mesh.SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh.SetGenerateOverlapEvents(false);
    Mesh.SetMobility(EComponentMobility::Movable);
    Mesh.SetCastShadow(false);
    Mesh.SetReceivesDecals(false);
    Mesh.SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh.SetNumCustomDataFloats(6);
    Mesh.SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel")));
}

void RogueBoltShape::Paint(UInstancedStaticMeshComponent& Mesh, const RogueEnemySignals::FStyle& Style)
{
    if (!Mesh.GetInstanceCount())
    {
        // The first diamond is centred on the 12 cm sweep. Its dark rim
        // reads head-on, the pale nose and swept wings read in profile.
        static const TArray<FTransform> Shape = {
            FTransform(FRotator(0,0,45), FVector(0,0,0), FVector(.16,.14,.14)),
            FTransform(FRotator(0,0,45), FVector(-6,0,0), FVector(.09,.17,.17)),
            FTransform(FRotator(0,0,45), FVector(9.75,0,0), FVector(.045,.067,.067)),
            FTransform(FRotator(0,0,45), FVector(-23,0,0), FVector(.31,.059,.059)),
            FTransform(FRotator(0,22,0), FVector(-11,-6,0), FVector(.32,.06,.07)),
            FTransform(FRotator(0,-22,0), FVector(-11,6,0), FVector(.32,.06,.07)),
            FTransform(FRotator(0,22,0), FVector(-18,-8.8,4), FVector(.17,.029,.028)),
            FTransform(FRotator(0,-22,0), FVector(-18,8.8,4), FVector(.17,.029,.028))
        };
        Mesh.AddInstances(Shape,false,false,false);
    }
    if (Mesh.GetInstanceCount() != PartCount) return;
    float Pigments[PartCount*6]{};
    auto Color = [&](int32 Index, const FLinearColor& Dye, float Glow)
    {
        const FLinearColor Emission = Dye * (Style.bLowFlash ? Glow*.5f : Glow);
        float* Data = Pigments + 6*Index;
        Data[0]=Dye.R; Data[1]=Dye.G; Data[2]=Dye.B;
        Data[3]=Emission.R; Data[4]=Emission.G; Data[5]=Emission.B;
    };
    Color(0,Style.Bolt(),.28f);
    Color(1,Style.Border(),0);
    Color(2,Style.Direction(),.8f);
    Color(3,Style.Bolt()*.34f,.17f);
    Color(4,Style.Border(),0);
    Color(5,Style.Border(),0);
    Color(6,Style.Direction()*.82f,.28f);
    Color(7,Style.Direction()*.82f,.28f);
    Mesh.SetCustomData(0,PartCount-1,MakeArrayView(Pigments),true);
}

ARogueliteHostileProjectile::ARogueliteHostileProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    BoltMesh = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("EmberBolt"));
    SetRootComponent(BoltMesh);
    RogueBoltShape::Prepare(*BoltMesh);
}

void ARogueliteHostileProjectile::Launch(AActor* Shooter, const FVector& Direction, float Speed, float Damage, TSharedPtr<bool> SharedVolleyDamage)
{
    SetOwner(Shooter);
    if (const auto* Foe = Cast<ARogueliteEnemy>(Shooter))
    {
        SourceName = Foe->GetEnemyLabel();
        AttackName = Foe->GetAttackWarning();
        bRay = Foe->IsRanged();
    }
    FlightVelocity = Direction.GetSafeNormal() * Speed;
    HitDamage = Damage;
    VolleyDamageApplied = MoveTemp(SharedVolleyDamage);
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (Mode && Mode->GetDungeon() && RogueV8::UseBehavior())
    {
        FiringFloor = Mode->GetDungeon()->GetFloorNumber();
        FiringRoom = Mode->GetDungeon()->GetEnemyRoomId(Cast<ARogueliteEnemy>(Shooter));
    }
    SetActorRotation(Direction.Rotation());
    PaintedPalette = INDEX_NONE;
    RefreshPigments();
    SetLifeSpan(TravelSeconds);
}

void ARogueliteHostileProjectile::RefreshPigments()
{
    const auto Style = RogueEnemySignals::Read(GetWorld());
    if (PaintedPalette == Style.Palette && bPaintedLowFlash == Style.bLowFlash) return;
    PaintedPalette = Style.Palette;
    bPaintedLowFlash = Style.bLowFlash;
    RogueBoltShape::Paint(*BoltMesh, Style);
}

bool ARogueliteHostileProjectile::Dispel()
{
    if (bSpent || IsActorBeingDestroyed()) return false;
    bSpent = true;
    ARoguelitePresentation::Impact(GetWorld(), GetActorLocation(), -FlightVelocity.GetSafeNormal());
    Destroy();
    return true;
}

void ARogueliteHostileProjectile::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bSpent || FlightVelocity.IsNearlyZero() || DeltaSeconds <= 0) return;
    auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Player || Player->IsDead() || !Mode || Mode->IsRunOver()) { Destroy(); return; }
    if (FiringRoom != INDEX_NONE && (!Mode->GetDungeon() || Mode->GetDungeon()->GetFloorNumber() != FiringFloor ||
        Mode->GetDungeon()->GetActiveRoomId() != FiringRoom || !Mode->GetDungeon()->CanPlayerAttack())) { Destroy(); return; }
    RefreshPigments();
    const FVector Start = GetActorLocation(), End = Start + FlightVelocity * DeltaSeconds;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueliteBoltSweep), false, this);
    Query.AddIgnoredActor(GetOwner());
    FHitResult Hit;
    // Static and moving dungeon geometry and pawn capsules share the visibility response.
    const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(Radius), Query);
    const FVector Stop = bHit ? Hit.Location : End;
    auto* Dungeon = Mode->GetDungeon();
    FVector Escort;
    // Only the portion of this frame before terrain/body contact can threaten the escort.
    const bool bEscort = Dungeon && Dungeon->GetEscortLocation(Escort) &&
        FMath::PointDistToSegmentSquared(Escort, Start, Stop) <= FMath::Square(51.f);
    const FVector Contact = bEscort ? FMath::ClosestPointOnSegment(Escort, Start, Stop) : Stop;
    if (Player->TryDeflectProjectile(Start, Contact, Radius))
    {
        SetActorLocation(Contact);
        Dispel();
        return;
    }
    SetActorLocation(Contact);
    if (bEscort)
    {
        if (auto* Foe = Cast<ARogueliteEnemy>(GetOwner()); Foe && (!VolleyDamageApplied || !*VolleyDamageApplied))
        {
            Dungeon->DamageEscort(Foe);
            if (VolleyDamageApplied) *VolleyDamageApplied = true;
        }
        Dispel();
        return;
    }
    if (bHit)
    {
        if (Hit.GetActor() == Player)
        {
            const bool bDuplicate = VolleyDamageApplied && *VolleyDamageApplied;
            const float Before = Player->GetHealth() + Player->GetShield();
            if (!bDuplicate)
            {
                RogueExpedition::Threat(this, Start - FlightVelocity.GetSafeNormal() * 75.f, SourceName, AttackName);
                Player->ReceiveEnemyHit(HitDamage, this, true, bRay);
            }
            const float Applied = Before - Player->GetHealth() - Player->GetShield();
            if (Applied > 0.f && VolleyDamageApplied) *VolleyDamageApplied = true;
            UE_LOG(LogTemp, Log, TEXT("V8_PROJECTILE_CONTACT time=%.3f shooter=%s damage=%.2f applied=%.2f repeated_volley=%d"),
                GetWorld()->GetTimeSeconds(), *GetNameSafe(GetOwner()), HitDamage, Applied, bDuplicate);
        }
        bSpent = true;
        ARoguelitePresentation::Impact(GetWorld(), Stop, -FlightVelocity.GetSafeNormal());
        Destroy();
    }
}
