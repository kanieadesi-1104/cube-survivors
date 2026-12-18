#include "RogueliteFoeVerification.h"
#include "RoguelitePresentation.h"
#include "RogueliteMVP.h"
#include "RogueliteHostileProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    bool CheckForgeLaneGeometry(const ARoguelitePresentation& Warning)
    {
        // Check the two ends of every drawn line in the warning's coordinate frame.
        // The actor's cached bounds can still be empty on the frame instances are added.
        TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(&Warning);
        TArray<FVector2D> Ends;
        FBox2D Bounds(ForceInit);
        for (const UInstancedStaticMeshComponent* Group : Groups)
        {
            if (!Group->IsVisible() || !Group->GetStaticMesh()) continue;
            const FBox MeshBounds = Group->GetStaticMesh()->GetBoundingBox();
            for (int32 Index = 0; Index < Group->GetInstanceCount(); ++Index)
            {
                FTransform ToWorld;
                if (!Group->GetInstanceTransform(Index, ToWorld, true)) continue;
                for (double X : {MeshBounds.Min.X, MeshBounds.Max.X})
                {
                    FVector MeshEnd = MeshBounds.GetCenter();
                    MeshEnd.X = X;
                    const FVector WorldEnd = ToWorld.TransformPosition(MeshEnd);
                    const FVector2D End(Warning.GetActorTransform().InverseTransformPosition(WorldEnd));
                    Ends.Add(End);
                    Bounds += End;
                }
            }
        }
        if (!Bounds.bIsValid) return false;
        // Sample both rails, the two tips and each cap halfway up its curve.
        constexpr double Radius = 145, Travel = 462;
        const double ArcX = FMath::Sqrt(Radius * Radius * .75);
        const FVector2D Expected[] = {{-Radius,0}, {Travel+Radius,0}, {0,-Radius}, {Travel,-Radius},
            {0,Radius}, {Travel,Radius}, {-ArcX,Radius*.5}, {Travel+ArcX,Radius*.5}};
        double LargestError = 0;
        for (const FVector2D& Point : Expected)
        {
            double Nearest = TNumericLimits<double>::Max();
            for (const FVector2D& End : Ends) Nearest = FMath::Min(Nearest, FVector2D::Distance(Point, End));
            LargestError = FMath::Max(LargestError, Nearest);
        }
        UE_LOG(LogTemp, Display, TEXT("FOE_V4 corridor endpoints=%d x=[%.2f,%.2f] y=[%.2f,%.2f] max_sample_error_cm=%.3f"),
            Ends.Num(), Bounds.Min.X, Bounds.Max.X, Bounds.Min.Y, Bounds.Max.Y, LargestError);
        return LargestError < 1 && Bounds.Min.Equals(FVector2D(-Radius,-Radius), 1)
            && Bounds.Max.Equals(FVector2D(Travel+Radius,Radius), 1);
    }
}

ARogueliteFoeVerification::ARogueliteFoeVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARogueliteFoeVerification::Check(bool bSuccess, const TCHAR* What)
{
    ++Cases;
    if (!bSuccess) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("FOE_V3 %s phase=%d %s"), bSuccess ? TEXT("PASS") : TEXT("FAIL"), int32(Step), What);
}

void ARogueliteFoeVerification::Next(EStep NewStep)
{
    Step = NewStep;
    StageStart = GetWorld()->GetTimeSeconds();
}

void ARogueliteFoeVerification::Finish()
{
    Step = EStep::Done;
    UE_LOG(LogTemp, Display, TEXT("FOE_V3 COMPLETE cases=%d failures=%d"), Cases, Failures);
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

void ARogueliteFoeVerification::NewFoe(ERogueliteEnemyType Type, float Distance, int32 Floor)
{
    if (IsValid(Enemy)) Enemy->Destroy();
    for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It) It->Destroy();
    ObservedBolts.Reset();
    bSawFirst = bSawSecond = bHitFirst = bSawImpact = false;
    Player->SetRole(ERogueliteRole::Swordfighter);
    Player->SetRunActive(true);
    Player->SetActorLocation(FVector(0,0,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3), false, nullptr, ETeleportType::TeleportPhysics);
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->GetCharacterMovement()->DisableMovement();
    StartShield = Player->GetShield();
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    InitialPosition = FVector(-Distance, 0, 66);
    Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(InitialPosition, FRotator::ZeroRotator, Params);
    if (Enemy) Enemy->Configure(Type, 1.f + .12f * (Floor - 1), Floor);
}

void ARogueliteFoeVerification::ObserveImpact(AActor* Projectile)
{
    Impact = Projectile->GetActorLocation();
    bSawImpact = true;
}

void ARogueliteFoeVerification::ObserveStormShots()
{
    for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
    {
        if (It->GetOwner() != Enemy || ObservedBolts.Contains(*It)) continue;
        ObservedBolts.Add(*It);
        const FVector Direction = It->GetFlightVelocity().GetSafeNormal();
        if (bSawSecond)
        {
            ++RingShots;
            bRingBehind |= Direction.X < -.9;
        }
        else
        {
            ++FanShots;
            bFanLeft |= Direction.Y < -.3;
            bFanRight |= Direction.Y > .3;
        }
    }
}

void ARogueliteFoeVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
    if (Step == EStep::Done) return;
    if (!Started) Started = FPlatformTime::Seconds();
    if (FPlatformTime::Seconds() - Started > 100)
    {
        Check(false, TEXT("fixture exceeded total real-time budget"));
        Finish(); return;
    }
    auto* PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    if (!Player || !Mode) return;
    if (Step == EStep::Start)
    {
        PC->StartGame(ERogueliteRole::Swordfighter);
        GetWorldTimerManager().ClearAllTimersForObject(Mode);
        if (FParse::Param(FCommandLine::Get(), TEXT("v8flightfurnace"))) { StartFurnaceCheck(); return; }
        FString CycleType;
        if (FParse::Value(FCommandLine::Get(), TEXT("v8cycle="), CycleType))
        {
            const int64 Type = StaticEnum<ERogueliteEnemyType>()->GetValueByNameString(CycleType);
            if (Type == INDEX_NONE) { Check(false, TEXT("unknown cycle fixture enemy")); Finish(); return; }
            NewFoe(static_cast<ERogueliteEnemyType>(Type), 115);
            // Keep the timing target alive. Damage and death are checked in the separate standing trial.
            Player->InvulnerableUntil = TNumericLimits<float>::Max();
            Next(EStep::Cadence);
            return;
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("v8foechecks")))
        {
            StartContactSample();
            return;
        }
        NewFoe(ERogueliteEnemyType::Shooter, 800);
        Next(EStep::CommitShot);
        return;
    }

    const float Age = GetWorld()->GetTimeSeconds() - StageStart;
    if (Step == EStep::AirFurnace) { RunFurnaceCheck(Age, DeltaSeconds); return; }
    if (Step == EStep::Cadence) { RunCadenceCheck(Age, DeltaSeconds); return; }
    if (Step >= EStep::ContactSamples && Step < EStep::Done)
    {
        RunBalanceCheck(Age);
        return;
    }
    if (Age > 11 || !IsValid(Enemy) || Player->IsDead())
    {
        UE_LOG(LogTemp, Warning, TEXT("FOE_V3 snapshot age=%.2f enemy=%s position=%s shield=%.1f fan=%d ring=%d"), Age, *GetNameSafe(Enemy), Enemy ? *Enemy->GetActorLocation().ToString() : TEXT("-"), Player->GetShield(), FanShots, RingShots);
        Check(false, TEXT("expected behavior did not occur")); Finish(); return;
    }
    switch (Step)
    {
    case EStep::CommitShot:
        if (Enemy->IsTelegraphing())
        {
            Check(Enemy->IsRanged() && Enemy->GetAttackWarning() == TEXT("瞄准射击"), TEXT("ranged AI commits to a visibly telegraphed shot"));
            auto* Box = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-330, 0, 130), FRotator::ZeroRotator);
            if (!Box) { Check(false, TEXT("could not create cover")); Finish(); return; }
            auto* Mesh = Box->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
            Box->SetActorScale3D(FVector(.8,4,2.6));
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            Cover = Box;
            Next(EStep::Intercept);
        }
        break;
    case EStep::Intercept:
    case EStep::OpenShot:
        for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() != Enemy || ObservedBolts.Contains(*It)) continue;
            ObservedBolts.Add(*It);
            It->OnDestroyed.AddDynamic(this, &ARogueliteFoeVerification::ObserveImpact);
            Check(It->GetFlightVelocity().X > 400, TEXT("enemy emitted a live projectile toward player"));
        }
        if (bSawImpact)
        {
            if (Step == EStep::Intercept)
            {
                Check(FMath::Abs(Impact.X + 382.0) < 8 && FMath::Abs(Impact.Y) < 8, TEXT("moving projectile stops on the near face of physical cover"));
                Check(FMath::IsNearlyEqual(Player->GetShield(), StartShield), TEXT("player shield intact behind cover"));
                Cover->Destroy();
                NewFoe(ERogueliteEnemyType::Shooter, 800);
                Next(EStep::OpenShot);
            }
            else
            {
                Check(FVector::Dist2D(Impact, Player->GetActorLocation()) < 80 && Player->GetShield() < StartShield, TEXT("unobstructed shot reaches capsule and consumes shield"));
                Check(Player->GetHealth() == Player->GetMaxHealth(), TEXT("shield absorbed shot before health"));
                NewFoe(ERogueliteEnemyType::Guard, 190);
                Next(EStep::Guard);
            }
        }
        break;
    case EStep::Guard:
        if (Enemy->IsTelegraphing() && !Enemy->IsCleaveTelegraph()) bSawFirst = true;
        if (!bSawSecond && bSawFirst && Player->GetShield() < StartShield) bHitFirst = true;
        if (!bSawSecond && Enemy->IsTelegraphing() && Enemy->IsCleaveTelegraph())
        {
            bSawSecond = true;
            BeforeSecond = Player->GetShield();
        }
        if (bSawSecond && Player->GetShield() < BeforeSecond)
        {
            Check(bSawFirst && bHitFirst, TEXT("gate guardian performs telegraphed area slam and damages player"));
            Check(true, TEXT("gate guardian follows with damaging frontal cleave"));
            NewFoe(ERogueliteEnemyType::Stormcaller, 800);
            Next(EStep::Storm);
        }
        break;
    case EStep::Storm:
        if (Enemy->IsTelegraphing())
        {
            if (Enemy->GetAttackWarning() == TEXT("扇形弹幕")) bSawFirst = true;
            if (Enemy->GetAttackWarning() == TEXT("环形弹幕")) bSawSecond = true;
        }
        ObserveStormShots();
        if (RingShots >= 12)
        {
            Check(bSawFirst && FanShots == 5 && bFanLeft && bFanRight, TEXT("stormcaller fan launches five diverging live shots"));
            Check(bSawSecond && RingShots == 12 && bRingBehind, TEXT("stormcaller circle launches twelve shots including rearward"));
            NewFoe(ERogueliteEnemyType::IronRam, 570);
            Next(EStep::Ram);
        }
        break;
    case EStep::Ram:
        if (Enemy->IsTelegraphing() && Enemy->GetAttackWarning() == TEXT("直线冲锋")) bSawFirst = true;
        if (!bSawSecond && Player->GetShield() < StartShield) bHitFirst = true;
        if (!bSawSecond && Enemy->IsTelegraphing() && Enemy->GetAttackWarning() == TEXT("重角横扫"))
        {
            bSawSecond = true;
            BeforeSecond = Player->GetShield();
        }
        if (bSawSecond && Player->GetShield() < BeforeSecond)
        {
            const double Travel = Enemy->GetActorLocation().X - InitialPosition.X;
            UE_LOG(LogTemp, Display, TEXT("FOE_V3 RAM travel_cm=%.1f warning=%d contact=%d"), Travel, bSawFirst, bHitFirst);
            Check(bSawFirst && bHitFirst && Travel > 320, TEXT("iron ram advances along its warned lane and damages on contact"));
            Check(true, TEXT("iron ram follows charge with a separate damaging sweep"));
            NewFoe(ERogueliteEnemyType::ForgeCharger, 450);
            Next(EStep::ForgeFlank);
        }
        break;
    case EStep::ForgeFlank:
    case EStep::ForgeOutside:
    case EStep::ForgeWall:
        if (Step == EStep::ForgeWall && bSawImpact)
        {
            if (Age < .55f) break;
            Check(Enemy->IsRecovering() && Enemy->CanTakeCombatHit() && Enemy->GetHealth() < BeforeSecond,
                TEXT("ordinary sword strike at 152 cm lands during the same wall recovery"));
            Cover->Destroy(); NewFoe(ERogueliteEnemyType::RuinsMite, 136); Next(EStep::Bite);
            break;
        }
        if (Enemy->bRunnerLunging && !bSawSecond)
        {
            bSawSecond = true;
            Check(Enemy->CanTakeCombatHit() && !Enemy->IsRecovering(),
                TEXT("the moving charger can take damage without showing a false recovery"));
        }
        if (Enemy->IsTelegraphing() && !bSawFirst)
        {
            bSawFirst = true;
            if (Step == EStep::ForgeFlank)
            {
                bool Matched = false;
                for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It)
                {
                    if (!It->IsTelegraph() || FVector::Dist2D(It->GetActorLocation(), Enemy->GetActorLocation()) > 10) continue;
                    Matched |= CheckForgeLaneGeometry(**It);
                }
                Check(Matched, TEXT("forge charge warning spans 462 cm center travel plus 145 cm rounded cap"));
                Check(Enemy->CanTakeCombatHit(), TEXT("the fixed charge windup is vulnerable"));
            }
            if (Step == EStep::ForgeWall)
            {
                auto* Box = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-160,0,125), FRotator::ZeroRotator);
                auto* Mesh = Box ? Box->GetStaticMeshComponent() : nullptr;
                if (!Mesh) { Check(false, TEXT("missing charge blocking wall")); Finish(); return; }
                Mesh->SetMobility(EComponentMobility::Movable);
                Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
                Box->SetActorScale3D(FVector(.8,5,2.5)); Mesh->SetCollisionProfileName(TEXT("BlockAll")); Cover = Box;
            }
            else
            {
                const FVector Offset(115, Step == EStep::ForgeFlank ? 121 : 172, 0);
                FVector At = Enemy->GetActorLocation() + Offset; At.Z = Player->GetActorLocation().Z;
                Player->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
            }
            StageStart = GetWorld()->GetTimeSeconds();
        }
        if (bSawFirst && Player->GetShield() < StartShield) bHitFirst = true;
        if (bSawFirst && Age > 1.55f && !Enemy->IsTelegraphing())
        {
            if (Step == EStep::ForgeFlank)
            {
                Check(bHitFirst, TEXT("forge charge contacts player on marked flank outside former narrow cone"));
                NewFoe(ERogueliteEnemyType::ForgeCharger, 450); Next(EStep::ForgeOutside);
            }
            else if (Step == EStep::ForgeOutside)
            {
                Check(!bHitFirst, TEXT("player outside 145 cm lane clears charge without damage"));
                NewFoe(ERogueliteEnemyType::ForgeCharger, 450); Next(EStep::ForgeWall);
            }
            else
            {
                Check(!bHitFirst && Enemy->GetActorLocation().X < -215, TEXT("charge stops at new solid cover and player behind it takes no hit"));
                Check(Enemy->bHitWall && Enemy->IsRecovering() && Enemy->GetRecoveryRemaining() > 1.f,
                    TEXT("the real swept wall contact grants an extended counter window"));
                // Recreate the observed approach on the open side of the wall.
                // Keep the obstacle and let the player's own swing tick resolve the hit.
                FVector At = Enemy->GetActorLocation() - FVector(152,0,0);
                At.Z = Player->GetActorLocation().Z;
                Player->SetActorLocation(At, false, nullptr, ETeleportType::TeleportPhysics);
                Player->SetActorRotation(FRotator::ZeroRotator);
                const float Distance = FVector::Dist2D(Player->GetActorLocation(), Enemy->GetActorLocation());
                Check(bSawSecond && Enemy->CanTakeCombatHit() && Player->GetWeaponIndex() == 0 &&
                    FMath::IsNearlyEqual(Distance,152.f,.1f) && Player->GetSwordRange() >= Distance &&
                    Player->HasLineOfSightTo(Enemy), TEXT("the stationary sword user has a clear 152 cm counterattack"));
                BeforeSecond = Enemy->GetHealth();
                Player->RequestManualAttack();
                Check(Player->IsSwordSwinging(), TEXT("the normal manual attack starts a sword swing"));
                bSawImpact = true;
                StageStart = GetWorld()->GetTimeSeconds();
            }
        }
        break;
    case EStep::Bite:
        if (Enemy->IsTelegraphing() && Enemy->GetAttackWarning() == TEXT("近身撕咬")) bSawFirst = true;
        if (bSawFirst && Player->GetShield() < StartShield)
        {
            const float Travel = Enemy->GetActorLocation().X - InitialPosition.X;
            Check(Travel >= 32 && Travel < 65, TEXT("mite uses its own short forward bite before contact"));
            NewFoe(ERogueliteEnemyType::WindDiver, 340); Next(EStep::AirDodge);
        }
        break;
    case EStep::AirDodge: case EStep::AirImpact: case EStep::AirOverflight: case EStep::AirCover: case EStep::AirBolt: case EStep::AirParry: case EStep::AirHead:
        RunFlightCheck(Age);
        break;
    default: break;
    }
#else
    Destroy();
#endif
}

void ARogueliteFoeVerification::FaceFoeFrom(float Distance)
{
    FVector At = Enemy->GetActorLocation() + FVector(Distance,0,0);
    At.Z = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3;
    Player->SetActorLocation(At,false,nullptr,ETeleportType::TeleportPhysics);
    Player->SetActorRotation(FRotator(0,180,0));
    Player->SwordAttackDirection = FVector(-1,0,0);
}

void ARogueliteFoeVerification::RunFlightCheck(float Age)
{
    if (Step == EStep::AirOverflight)
    {
        const FVector At = Enemy->GetActorLocation();
        const FVector Center = Cover->GetActorLocation();
        if (FMath::Abs(At.X - Center.X) < 60 && FMath::Abs(At.Y - Center.Y) < 200 &&
            At.Z - Enemy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() >= 82)
            bSawFirst = true;
        if (At.X >= Center.X + 84)
        {
            Check(bSawFirst, TEXT("physical flying capsule crosses above an 84 cm solid low cover"));
            Cover->Destroy();
            NewFoe(ERogueliteEnemyType::WindDiver, 365); Next(EStep::AirCover);
        }
        return;
    }
    if (Enemy->IsTelegraphing() && !bSawFirst)
    {
        bSawFirst = true;
        Check(Enemy->IsAirborneFoe() && Enemy->GetCharacterMovement()->IsFlying() &&
            Enemy->GetActorLocation().Z > 220, TEXT("air capsule is physically airborne at attack commitment"));
        const FVector Marked = Enemy->GetTelegraphLocation();
        Check(FVector::Dist2D(Marked, Player->GetActorLocation()) < 8 && Marked.Z < 25,
            TEXT("ground signal marks player's position before committing"));
        if (Step == EStep::AirDodge)
        {
            Impact = Marked;
            FaceFoeFrom(99);
            Player->EquipWeapon(1);
            const float Before = Enemy->GetHealth();
            Player->StrikeKnifeTarget();
            Check(Enemy->GetHealth()==Before, TEXT("grounded knife cannot damage high flyer directly overhead"));
            Player->SetActorLocation(FVector(10,215,Player->GetActorLocation().Z));
        }
        if (Step == EStep::AirCover || Step == EStep::AirBolt)
        {
            FVector Center = FMath::Lerp(Enemy->GetActorLocation(),Player->GetActorLocation(),.52);
            Center.Z = 190;
            auto* Wall = GetWorld()->SpawnActor<AStaticMeshActor>(Center,FRotator::ZeroRotator);
            if (!Wall) { Check(false,TEXT("flight wall fixture spawned")); Finish(); return; }
            auto* Mesh = Wall->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
            Wall->SetActorScale3D(FVector(.40,5,3.8));
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
            Cover = Wall;
        }
        if (Step == EStep::AirHead)
        {
            Player->SetRole(ERogueliteRole::Gunner);
            Player->SetRunActive(true);
            Player->SetActorRotation((Enemy->GetActorLocation() - Player->GetActorLocation()).Rotation());
            const float Before = Enemy->GetHealth();
            const int32 Heads = Player->GetHeadshotCount();
            Player->BeginManualAim();
            Player->RifleShot(Enemy->GetHeadAimPoint());
            Check(Enemy->GetHealth() < Before && Player->GetHeadshotCount() > Heads,
                TEXT("aimed gun hits the actual head of a hovering airborne enemy"));
            Finish();
            return;
        }
    }
    if (Step == EStep::AirBolt && bSawFirst)
    {
        for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner() == Enemy && !ObservedBolts.Contains(*It))
            {
                ObservedBolts.Add(*It);
                It->OnDestroyed.AddDynamic(this,&ARogueliteFoeVerification::ObserveImpact);
                Check(It->GetFlightVelocity().Z < -70, TEXT("aerial archer fires a visible diving deflectable bolt"));
            }
        }
    }
    if (Step == EStep::AirParry && bSawFirst)
    {
        for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
        {
            if (It->GetOwner()!=Enemy || bSawSecond) continue;
            const float Lead = FVector::Dist2D(It->GetActorLocation(),Player->GetActorLocation());
            if (Lead > 268) continue;
            bSawSecond = true;
            const FVector Toward = (It->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
            Player->SetActorRotation(Toward.Rotation());
            Player->BeginSwordSwing(Toward);
        }
        if (bSawSecond && (Player->GetDeflectedCount() > int32(BeforeSecond) || Player->GetShield() < StartShield))
        {
            Check(Player->GetDeflectedCount() > int32(BeforeSecond) && Player->GetShield()==StartShield,
                TEXT("front-facing active greatsword intercepts the live downward air bolt"));
            NewFoe(ERogueliteEnemyType::HoverArcher, 490); Next(EStep::AirHead);
            return;
        }
    }
    if (Step == EStep::AirDodge && bSawSecond)
    {
        if (!Enemy->IsInAirRecovery() && Enemy->GetActorLocation().Z > 208)
        {
            Check(true, TEXT("surviving diver takes off again after low counterattack window"));
            NewFoe(ERogueliteEnemyType::WindDiver, 355); Next(EStep::AirImpact);
        }
        return;
    }
    if (!bSawFirst || !Enemy->IsInAirRecovery()) return;
    const bool bLow = Enemy->GetActorLocation().Z < 146;
    if (Step == EStep::AirDodge)
    {
        Check(FVector::Dist2D(Enemy->GetActorLocation(),Impact)<15 && Player->GetShield()==StartShield,
            TEXT("diver attacks old marker, leaving sidestepping swordfighter unharmed"));
        Check(bLow && Enemy->GetRecoveryRemaining()>1.2f,TEXT("landed diver leaves a grounded melee window"));
        FaceFoeFrom(100);
        const float Before = Enemy->GetHealth();
        Player->StrikeKnifeTarget();
        Check(Enemy->GetHealth() < Before,TEXT("grounded knife counterattack damages landed diver"));
        bSawSecond = true;
    }
    else if (Step == EStep::AirImpact)
    {
        Check(Player->GetShield() < StartShield, TEXT("unmoved target inside the impact circle takes shield damage"));
        NewFoe(ERogueliteEnemyType::WindDiver, 780);
        auto* Barrier = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(-588,0,42),FRotator::ZeroRotator);
        if (!Barrier) { Check(false,TEXT("low cover fixture spawned")); Finish(); return; }
        auto* Mesh = Barrier->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
        Barrier->SetActorScale3D(FVector(.55,5,.84));
        Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        Cover=Barrier;
        Next(EStep::AirOverflight);
    }
    else if (Step == EStep::AirCover)
    {
        Check(Player->GetShield()==StartShield && Enemy->GetActorLocation().X < Cover->GetActorLocation().X,
            TEXT("solid tall cover interrupts a committed dive without wall damage"));
        Cover->Destroy(); NewFoe(ERogueliteEnemyType::HoverArcher, 465); Next(EStep::AirBolt);
    }
    else if (Step == EStep::AirBolt && bSawImpact)
    {
        Check(Player->GetShield()==StartShield && Impact.X <= Cover->GetActorLocation().X + 2,
            TEXT("airborne shot collides with the wall and shield remains intact"));
        Check(bLow && Enemy->GetRecoveryRemaining()>.7f,TEXT("archer descends into a reachable extended counter window"));
        Cover->Destroy();
        FaceFoeFrom(100);
        const float Before = Enemy->GetHealth();
        Player->SwordSweep(-70,70);
        Check(Enemy->GetHealth() < Before, TEXT("grounded greatsword can defeat the ranged flyer after release"));
        NewFoe(ERogueliteEnemyType::HoverArcher, 565); BeforeSecond=Player->GetDeflectedCount(); Next(EStep::AirParry);
    }
}

