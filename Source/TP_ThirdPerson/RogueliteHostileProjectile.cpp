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
#include "Materials/MaterialInstanceDynamic.h"

ARogueliteHostileProjectile::ARogueliteHostileProjectile()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostPhysics;
    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("EmberBolt"));
    SetRootComponent(Visual);
    Visual->SetCanEverAffectNavigation(false);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Visual->SetRelativeScale3D(FVector(.34f, .24f, .24f));
    Visual->SetCastShadow(false);
    Visual->SetGenerateOverlapEvents(false);
    Fletching = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DirectionalTail"));
    Fletching->SetupAttachment(Visual);
    Fletching->SetAbsolute(false, false, true);
    Fletching->SetCanEverAffectNavigation(false);
    Fletching->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Fletching->SetGenerateOverlapEvents(false);
    Fletching->SetCastShadow(false);
    Fletching->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    // Use the same opaque instanced pigment as the room blocks. The character
    // tint is compiled for individual meshes only in packaged builds.
    Fletching->SetNumCustomDataFloats(6);
    Fletching->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel")));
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
    // The swept hit remains centered in the bright head. The dark split tail
    // points back along the path, including when the bolt descends from above.
    if (!Fletching->GetInstanceCount())
    {
        for (float Side : {-1.f,1.f})
        {
            const FVector Tip(-3,0,0), End(-32,13*Side,0);
            Fletching->AddInstance(FTransform((Tip-End).Rotation(), (Tip+End)*.5, FVector(.32,.064,.073)));
        }
        Fletching->AddInstance(FTransform(FRotator::ZeroRotator, FVector(-16,0,0), FVector(.27,.062,.145)));
    }
    if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint")))
        Visual->CreateDynamicMaterialInstance(0, Material);
    PaintedPalette = INDEX_NONE;
    RefreshPigments();
    SetLifeSpan(TravelSeconds);
}

void ARogueliteHostileProjectile::RefreshPigments()
{
    const auto Style = RogueEnemySignals::Read(GetWorld());
    if (PaintedPalette == Style.Palette) return;
    PaintedPalette = Style.Palette;
    if (auto* MID = Cast<UMaterialInstanceDynamic>(Visual->GetMaterial(0)))
        MID->SetVectorParameterValue(TEXT("Tint"), Style.Bolt());
    const FLinearColor Tail = Style.Border();
    const float Pigments[] = {
        Tail.R,Tail.G,Tail.B, 0,0,0,
        Tail.R,Tail.G,Tail.B, 0,0,0,
        Tail.R,Tail.G,Tail.B, Tail.R,Tail.G,Tail.B
    };
    if (Fletching->GetInstanceCount() == 3)
        Fletching->SetCustomData(0,2,MakeArrayView(Pigments),true);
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
