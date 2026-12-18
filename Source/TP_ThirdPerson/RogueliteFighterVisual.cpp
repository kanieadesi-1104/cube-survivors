#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"

namespace
{
    enum EPart
    {
        Head, Visor, Hip, UpperL, LowerL, HandL, UpperR, LowerR, HandR, LegL, FootL, LegR, FootR, Crest,
        Gorget, MantleTop, MantleHem, MantleBand, BackPlate, Emblem, PauldronL, PauldronR, RimL, RimR,
        Holster, Buckle, VisorFrame, BurstLeft, BurstRight, MagazineProp,
        CuffL, CuffR, HeelL, HeelR, ScuffL, ScuffR, MantleClasp, ChestBadge,
        FormCore, FormPlate, FormPin, FormTip, GleamL, GleamR, PartCount
    };

    FLinearColor CoatColor(bool Gun, int32 Outfit)
    {
        const FLinearColor Colors[] = {Gun ? FLinearColor(.025f,.57f,.60f) : FLinearColor(.055f,.28f,.83f),
            FLinearColor(.78f,.19f,.08f), FLinearColor(.15f,.26f,.35f), FLinearColor(.44f,.18f,.64f)};
        return Colors[FMath::Clamp(Outfit, 0, 3)];
    }
    void Segment(UStaticMeshComponent* Mesh, const FVector& A, const FVector& B, float Width, float Depth)
    {
        const FVector Delta = B - A;
        Mesh->SetRelativeTransform(FTransform(FRotationMatrix::MakeFromZ(Delta).ToQuat(),
            (A + B) * .5f, FVector(Width / 100, Depth / 100, Delta.Size() / 100)));
    }

    void FollowCloth(float& Angle, float& Velocity, float Goal, float Frequency, float Step, float Low, float High)
    {
        Velocity += (Frequency * Frequency * (Goal - Angle) - 1.42f * Frequency * Velocity) * Step;
        Angle += Step * Velocity;
        if (Angle < Low || Angle > High)
        {
            Angle = FMath::Clamp(Angle, Low, High);
            Velocity = 0.f;
        }
    }

    // Both hinges follow the jacket. The hem has less stiffness and inherits
    // motion from the upper hinge. Bounded substeps also cover low frame rates.
    void AnimateMantle(FRogueCombatState& State, float Dt, float Yaw, float RearGoal, float SideGoal)
    {
        if (Dt <= 0.f) return;
        const float Turn = State.bMantleStarted ? FMath::FindDeltaAngleDegrees(State.LastMantleYaw, Yaw) / Dt : 0.f;
        State.bMantleStarted = true;
        State.LastMantleYaw = Yaw;
        SideGoal += FMath::Clamp(.045f * Turn, -12.f, 12.f);
        const int32 Steps = FMath::Clamp(FMath::CeilToInt(Dt * 120.f), 1, 30);
        const float Step = FMath::Min(Dt, .25f) / Steps;
        for (int32 I = 0; I < Steps; ++I)
        {
            FollowCloth(State.MantleAngle, State.MantleVelocity, RearGoal, 13.f, Step, 3.f, 72.f);
            FollowCloth(State.MantleRoll, State.MantleRollVelocity, SideGoal, 12.f, Step, -25.f, 25.f);
            FollowCloth(State.HemAngle, State.HemVelocity, State.MantleAngle + .016f * State.MantleVelocity,
                9.f, Step, 2.f, 78.f);
            FollowCloth(State.HemRoll, State.HemRollVelocity, State.MantleRoll * 1.22f, 8.f, Step, -32.f, 32.f);
        }
    }

    FVector HandArc(const FVector& A, const FVector& B, float T, const FVector& Bow)
    {
        const float Progress = FMath::SmoothStep(0.f, 1.f, T);
        return FMath::Lerp(A, B, Progress) + Bow * (4.f * Progress * (1.f - Progress));
    }

    // Bend toward the edge of the coat when the hand crosses the chest.
    // A midpoint elbow alone cuts straight through the rib cage.
    FVector ElbowAt(const FVector& Shoulder, const FVector& Hand, const FVector& Center, const FRotator& Chest,
        bool Gun, double Side)
    {
        const FVector LocalHand = Chest.UnrotateVector(Hand - Center);
        const FVector LocalShoulder = Chest.UnrotateVector(Shoulder - Center);
        const double Across = 1. - FMath::SmoothStep(17., 34., Side * LocalHand.Y);
        const double Front = FMath::SmoothStep(0., 25., LocalHand.X) * Across;
        const double Reach = FMath::SmoothStep(40., 82., FVector::Dist(Hand, Shoulder));
        FVector Bend = (LocalShoulder + LocalHand) * .5 + FVector(-14., Side * 13., -10.) * (1. - Reach * .72);
        Bend.X = FMath::Lerp(Bend.X, FMath::Max(Bend.X, Gun ? 29. : 34.), Front);
        Bend.Y = Side * FMath::Max(Side * Bend.Y, (Gun ? 25. : 28.) + (1. - Front) * 2.);
        return Center + Chest.RotateVector(Bend);
    }

    FVector ClearChest(const FVector& Hand, const FVector& Center, const FRotator& Chest, bool Gun)
    {
        FVector Local = Chest.UnrotateVector(Hand - Center);
        const double Front = Gun ? 27.5 : 33.;
        const double Side = Gun ? 25. : 28.;
        if (FMath::Abs(Local.Z) < 39. && FMath::Abs(Local.Y) < Side && FMath::Abs(Local.X) < Front)
        {
            // Project continuously around the front/left corner as the
            // magazine hand crosses from the hip to the weapon.
            const double Distance = FMath::Max(FMath::Abs(Local.X) / Front, FMath::Abs(Local.Y) / Side);
            if (Distance < .001) Local.X = Front;
            else { Local.X /= Distance; Local.Y /= Distance; }
        }
        return Center + Chest.RotateVector(Local);
    }
}

void ARoguelitePlayerCharacter::CreateFighterVisuals()
{
    const TCHAR* Names[] = { TEXT("FighterHead"), TEXT("FighterVisor"), TEXT("FighterHip"), TEXT("FighterUpperArmL"), TEXT("FighterForearmL"), TEXT("FighterHandL"), TEXT("FighterUpperArmR"), TEXT("FighterForearmR"), TEXT("FighterHandR"), TEXT("FighterLegL"), TEXT("FighterFootL"), TEXT("FighterLegR"), TEXT("FighterFootR"), TEXT("FighterCrest") };
    const TCHAR* Armor[] = {
        TEXT("Collar"), TEXT("MantleUpper"), TEXT("MantleLower"), TEXT("MantleStripe"), TEXT("Harness"), TEXT("Insignia"),
        TEXT("LeftPauldron"), TEXT("RightPauldron"), TEXT("LeftRim"), TEXT("RightRim"), TEXT("BeltPouch"), TEXT("Buckle"),
        TEXT("VisorFrame"), TEXT("BurstLeft"), TEXT("BurstRight"), TEXT("MagazineProp"),
        TEXT("LeftBracer"), TEXT("RightBracer"), TEXT("LeftHeel"), TEXT("RightHeel"),
        TEXT("LeftWear"), TEXT("RightWear"), TEXT("ClothClasp"), TEXT("ChestBadge"),
        TEXT("WeaponInlay"), TEXT("WeaponGuard"), TEXT("WeaponLock"), TEXT("WeaponFin"),
        TEXT("WeaponGleamL"), TEXT("WeaponGleamR")
    };
    static_assert(UE_ARRAY_COUNT(Names) + UE_ARRAY_COUNT(Armor) == PartCount);
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (int32 Index = 0; Index < PartCount; ++Index)
    {
        const TCHAR* Name = Index < Gorget ? Names[Index] : Armor[Index - Gorget];
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        if (Index >= FormCore) Part->SetupAttachment(WeaponMesh);
        else Part->SetupAttachment(GetRootComponent());
        Part->SetCanEverAffectNavigation(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetStaticMesh(Cube);
        Part->SetCastShadow(Index < RimL);
        FighterParts.Add(Part);
    }
}

void ARoguelitePlayerCharacter::TintFighterVisuals()
{
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint"));
    UMaterialInterface* GlowMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_CombatEffect.M_CombatEffect"));
    if (!Cast<UMaterialInstanceDynamic>(BodyMesh->GetMaterial(0))) BodyMesh->CreateDynamicMaterialInstance(0, Material);
    const bool Gun = Role == ERogueliteRole::Gunner;
    const FLinearColor Coat = CoatColor(Gun, Combat.Outfit);
    const FLinearColor Brass(.91f,.53f,.13f), Steel(.21f,.28f,.36f), Ink(.025f,.052f,.09f);
    const int32 Variant = Combat.Variants[WeaponIndex];
    for (int32 Index = 0; Index < FighterParts.Num(); ++Index)
    {
        FighterParts[Index]->SetVisibility(true);
        UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(FighterParts[Index]->GetMaterial(0));
        if (!MID) MID = FighterParts[Index]->CreateDynamicMaterialInstance(0, Index >= GleamL ? GlowMaterial : Material);
        if (!MID) continue;
        FLinearColor Tint = Coat;
        switch (Index)
        {
        case Hip: case LowerL: case LowerR: case LegL: case LegR: case FootL: case FootR:
        case Holster: case VisorFrame: case BackPlate: case HandL: case HandR: Tint = Ink; break;
        case Visor: case Crest: case RimL: case RimR: case MantleBand: case Emblem:
        case Buckle: case BurstLeft: case BurstRight: case FormPin: case MantleClasp: case ChestBadge: Tint = Brass; break;
        case MantleTop: case MantleHem: case Gorget:
            Tint = Gun ? FLinearColor(.74f, .33f, .08f) : FLinearColor(.62f,.064f,.052f);
            if (Combat.Outfit) Tint = Combat.Outfit == 1 ? FLinearColor(.08f,.19f,.27f) : FLinearColor(.72f,.58f,.32f);
            break;
        case FormPlate: case MagazineProp: case CuffL: case CuffR: case HeelL: case HeelR: Tint = Steel; break;
        case ScuffL: case ScuffR: Tint = FLinearColor(.68f, .70f, .61f); break;
        case GleamL: case GleamR:
            MID->SetScalarParameterValue(TEXT("Opacity"), .94f);
            Tint = FLinearColor(3.5f, 1.92f, .15f);
            break;
        case FormCore: case FormTip: Tint = Variant == 1 ? FLinearColor(.08f,.91f,1.f) :
            Variant == 2 ? FLinearColor(1.f,.28f,.065f) : Brass; break;
        default: break;
        }
        MID->SetVectorParameterValue(TEXT("Tint"), Tint);
    }
    // Preserve the imported blades/guns and add attachments in their authored
    // grip space. +Z follows the melee edge, +X follows a barrel.
    auto Mount = [&](int32 Index, FVector Offset, FVector Dimensions, FRotator Angle = FRotator::ZeroRotator)
    {
        auto* Part = FighterParts[Index].Get();
        Part->SetRelativeTransform(FTransform(Angle, Offset, Dimensions * .01));
        Part->SetVisibility(!Dimensions.IsNearlyZero());
    };
    if (Gun)
    {
        const float Tip = Muzzle->GetRelativeLocation().X;
        const float Width = WeaponIndex == 3 ? 2.2f : 2.9f;
        Mount(FormCore, FVector(5, Width + .35f, 11), FVector(Variant ? 14 : 7, .8, 1.55));
        Mount(FormPlate, FVector(Tip - 5, 0, 10.4), Variant == 1 ? FVector(7, 5.9, 5.9) : FVector::ZeroVector);
        Mount(FormPin, FVector(-3, 0, 16), Variant == 2 ? FVector(11, 5, 3) : FVector(3, 3, 1.4));
        Mount(FormTip, FVector(WeaponIndex == 5 ? -3 : 10, 0, 19),
            Variant == 2 ? (WeaponIndex == 5 ? FVector(15, 4.4, 4.4) : FVector(2, 5, 4)) : FVector::ZeroVector);
    }
    else
    {
        const float Blade = WeaponIndex == 0 ? 124.f : WeaponIndex == 1 ? 34.f : 97.f;
        const float Guard = WeaponIndex == 0 ? 13.f : WeaponIndex == 1 ? 7.f : 10.f;
        const float Width = WeaponIndex == 0 ? 2.25f : .92f;
        const float Half = WeaponIndex == 0 ? 14.f : 6.f;
        Mount(FormCore, FVector(0, Width, Guard + Blade * .17f), FVector(1.9, .8, Blade * .28));
        Mount(FormPlate, FVector(0, 0, Guard), Variant == 2 ? FVector(Half * 2.35, 6, 4.5) : FVector::ZeroVector);
        Mount(FormPin, FVector(0, Width + .95f, Guard + 3), FVector(4, 1.5, 4), FRotator(45,0,0));
        Mount(FormTip, FVector(-Half, 0, Guard + 3), Variant == 1 ? FVector(3, 3, Half) : FVector::ZeroVector, FRotator(28,0,0));
    }
    BodyMesh->SetRelativeLocation(FVector::ZeroVector);
    BodyMesh->SetRelativeRotation(FRotator::ZeroRotator);
    BodyMesh->SetRelativeScale3D(Role == ERogueliteRole::Swordfighter ? FVector(.54f, .40f, .65f) : FVector(.75f, .55f, .88f));
    UpdateFighterVisuals(0);
}

ARogueliteEnemy* ARoguelitePlayerCharacter::GetCombatTarget() const
{
    return IsValidCombatEnemy(AutoTarget) ? AutoTarget.Get() : nullptr;
}

float ARoguelitePlayerCharacter::GetRouteStaminaCue() const
{
    if (Route != ERogueRoute::Sweep || bDead) return 0.f;
    const float Now = CombatTime();
    const float Grant = 1.f - FMath::SmoothStep(.58f, 1.64f, Now - Combat.RouteGlint);
    const float Refund = FMath::SmoothStep(0.f, .62f, RefundFlashUntil - Now);
    return FMath::Max(Grant, Refund);
}

void ARoguelitePlayerCharacter::UpdateFighterVisuals(float DeltaSeconds)
{
    if (FighterParts.Num() != PartCount) return;
    const float Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0;
    const float Speed = GetVelocity().Size2D();
    const float Run = FMath::Clamp(Speed / 650, 0.0f, 1.0f);
    const bool Air = GetCharacterMovement()->IsFalling();
    if (!bDead) LocomotionPhase += DeltaSeconds * Speed * .022f;
    const float Gait = FMath::Sin(LocomotionPhase) * Run;
    const FVector LocalTravel = GetActorTransform().InverseTransformVectorNoScale(GetVelocity()).GetSafeNormal2D();
    if (bDead) DeathVisualElapsed = FMath::Min(DeathVisualElapsed + DeltaSeconds, 1.f);
    const float Fall = bDead ? FMath::SmoothStep(.02f, .62f, DeathVisualElapsed) : 0.f;
    const float Bob = Air ? 0 : FMath::Abs(FMath::Cos(LocomotionPhase)) * Run * 3 + FMath::Sin(Now * 2.8f) * (1.f - Run) * 1.1f;
    const float Land = FMath::Max(0.0f, 1 - (Now - LandingTime) / .18f);
    const float Hurt = FMath::Clamp(1.f - (Now - RecentDamageTime) / .22f, 0.f, 1.f);
    const float BrokenAge = Now - ShieldBreakTime;
    const float Fracture = bDead ? 0.f : FMath::SmoothStep(0.f, .055f, BrokenAge) *
        (1.f - FMath::SmoothStep(.055f, .36f, BrokenAge));
    const float Phase = GetSwordCyclePhase();
    const bool Gun = Role == ERogueliteRole::Gunner;
    const float Blend = bSwordSwinging ? (Phase < ActiveStart ? FMath::SmoothStep(0.f, ActiveStart, Phase) : 1 - FMath::SmoothStep(ActiveEnd, 1.f, Phase)) : 0;
    const float SwingProgress = bSwordSwinging ? FMath::Clamp((Phase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f) : 0;
    const float Sweep = Combat.Strike.bReturn ? 1.f - SwingProgress : SwingProgress;
    const float Aim = bSwordSwinging ? SwordAimOffset * Blend : 0;
    const float GunTwist = Gun ? (WeaponIndex == 3 ? -13.f : WeaponIndex == 4 ? -14.f : -10.f) : 0.f;
    const float SkillPhase = FMath::Clamp((Now - Combat.SkillStarted) / (Gun ? .32f : .40f), 0.f, 1.f);
    const float SkillPose = FMath::Sin(PI * SkillPhase);
    const float Ready = Combat.bBurstPrimed ? FMath::Sin(PI * FMath::Clamp((Combat.BurstStart - Now) * 4.f, 0.f, 1.f)) : 0.f;
    const float Draw = FMath::Clamp((Combat.SwitchReadyAt - Now) / .15f, 0.f, 1.f);
    const float Recoil = Gun ? FMath::Square(FMath::Clamp(1.f - (Now - LastFireTime) / (WeaponIndex == 3 ? .16f : .10f), 0.f, 1.f)) : 0.f;
    const float Fend = Combat.ParryUntil > Now ? 1.f : 0.f;
    const float Slide = Gun && Combat.Skill == 1 ? SkillPose : 0.f;
    const FVector CutDirection = bSwordSwinging ?
        GetActorTransform().InverseTransformVectorNoScale(SwordAttackDirection).GetSafeNormal2D() : FVector::ZeroVector;
    const float Thrust = WeaponIndex == 1 ? Blend * FMath::Sin(PI * Phase) : 0.f;
    const FVector WeightShift = CutDirection * (Thrust * 25.f + Blend * (WeaponIndex == 2 ? 10.f : 6.f));
    const float ReloadPhase = IsReloading() ? FMath::Clamp(1.f - ReloadRemaining / FMath::Max(.01f, Combat.ReloadLength), 0.f, 1.f) : 0.f;
    const float ReloadLift = FMath::SmoothStep(0.f, .17f, ReloadPhase) * (1.f - FMath::SmoothStep(.76f, .975f, ReloadPhase));

    // The free arm reaches for the moving lid or the live wedge. Keep the
    // character root, attack direction, weapon pivot and muzzle untouched.
    const bool bFree = !bDead && !bSwordSwinging && !IsReloading() && !IsDashing() &&
        !bManualAiming && Fend <= 0.f && Recoil <= 0.f && SkillPose < .01f && !Combat.bBurstPrimed;
    const auto* Chest = PendingChest.Get();
    const auto* PC = Cast<ARoguelitePlayerController>(GetController());
    bool bReach = bFree && Chest && !Chest->IsRewardGranted();
    FVector Contact = bReach ? Chest->GetActorLocation() : FVector::ZeroVector;
    if (bFree && !bReach && PC && PC->HoldingInteract())
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* Core = Mode ? Mode->GetBoss() : nullptr;
        bReach = IsValid(Core) && !Core->RequiresWedgeRelease() && Core->IsWithinWedge() && Core->GetWedgeTarget(Contact);
    }
    if (bReach)
    {
        const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Contact);
        InteractionBearing = FMath::Clamp(float(Local.Rotation().Yaw), -50.f, 42.f);
    }
    InteractionBlend = bFree ? FMath::FInterpConstantTo(InteractionBlend, bReach ? 1.f : 0.f, DeltaSeconds, bReach ? 6.f : 5.f) : 0.f;
    const float Reach = FMath::SmoothStep(0.f, 1.f, InteractionBlend) * (1.f - Hurt);
    const float Lean = 9.f * Blend + 12.f * Thrust + 14.f * SkillPose + 6.f * Ready + 17.f * Reach +
        5.f * ReloadLift + (bManualAiming ? 3.f : 0.f);
    const FRotator TorsoRotation = bDead ? FRotator(-55 * Fall, 0, 22 * Fall) :
        FRotator(-Run * 5 - (IsDashing() ? 18 : 0) + Hurt * 9 + Fracture * 10 + Recoil * 6 - Lean,
            FMath::Lerp(GunTwist, InteractionBearing * .65f + 11.f, Reach) + Aim * .72f +
                FMath::Lerp(-16.f, 21.f, Sweep) * Blend + SkillPose * 18 - 16 * Fend + 8.f * ReloadLift,
            Gait * 2 - Blend * 5 - 14.f * Slide - 8.f * Fracture - ReloadLift * 4.f);
    // The stock extends 25/36 cm behind the firing grip. Place the shoulder
    // beside it and preserve the gameplay sight line.
    const FVector StockPose = Gun && WeaponIndex != 3 ? FVector(-5, -7, 0) : FVector::ZeroVector;
    const FVector TorsoOffset = StockPose + WeightShift + FVector(12 * Fall - Recoil * 3 + Reach * 8 - Fracture * 6, 0,
        Bob - Land * 6 - Slide * 21 - Fall * 42 - Blend * 3 - Reach * 8 - Fracture * 4 - (Gun ? 0 : 3));
    BodyMesh->SetRelativeLocation(TorsoOffset);
    BodyMesh->SetRelativeRotation(TorsoRotation);
    BodyMesh->SetRelativeScale3D(Gun ? FVector(.41f,.36f,.61f) : FVector(.52f,.42f,.65f));
    if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(BodyMesh->GetMaterial(0)))
    {
        const auto Impact = FMath::Lerp(CoatColor(Gun, Combat.Outfit), FLinearColor(1.0f, .8f, .55f), Hurt);
        MID->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(Impact, FLinearColor(.16f, 1.4f, 2.1f), Fracture));
    }
    auto Place = [&](int32 Index, FVector Location, FVector Scale, FRotator Rotation = FRotator::ZeroRotator)
    {
        FighterParts[Index]->SetRelativeTransform(FTransform(Rotation, Location, Scale));
    };
    const FRotator HeadRotation = bDead ? TorsoRotation : FRotator(Recoil * 4 - Reach * 21 + Fracture * 8 - ReloadLift * 13,
        Aim * .85f + InteractionBearing * Reach + ReloadLift * 6, Slide * -7 + Fracture * 6);
    const FVector HeadAt = TorsoOffset + TorsoRotation.RotateVector(FVector(0, 0, 32)) + HeadRotation.RotateVector(FVector(0, 0, 21));
    Place(Head, HeadAt, FVector(.36f, .38f, .35f), HeadRotation);
    Place(Visor, HeadAt + HeadRotation.RotateVector(FVector(19, 0, 2)), FVector(.025f, .31f, .09f), HeadRotation);
    Place(VisorFrame, HeadAt + HeadRotation.RotateVector(FVector(18.2,0,2)), FVector(.022f,.39f,.15f), HeadRotation);
    Place(Crest, HeadAt + HeadRotation.RotateVector(Gun ? FVector(14,0,18) : FVector(-3, 0, 20)),
        Gun ? FVector(.20f,.42f,.035f) : FVector(.32f,.085f,.085f), HeadRotation);
    const FVector Waist = (StockPose + WeightShift) * .46 +
        FVector(0, 0, -36 + Bob - Land * 4 - Slide * 16 - Fall * 25 - Reach * 6 - Fracture * 3);
    Place(Hip, Waist, FVector(.39f, .38f, .16f));
    Place(Buckle, Waist + FVector(20,0,1), FVector(.04f,.125f,.10f));
    Place(Holster, Waist + FVector(0,-20,-3), FVector(.17f,.105f,.18f), FRotator(12,0,0));
    auto OnChest = [&](int32 Index, const FVector& Offset, const FVector& Size)
    {
        Place(Index, TorsoOffset + TorsoRotation.RotateVector(Offset), Size, TorsoRotation);
    };
    OnChest(Gorget, FVector(0,0,31), FVector(.46f,.46f,.12f));
    const float BackX = Gun ? -22.f : -27.f;
    OnChest(BackPlate, FVector(BackX, 8, 7), FVector(.05f,.18f,.39f));
    OnChest(MantleClasp, FVector(BackX - 3, -9, 29), FVector(.064,.232,.053));
    Place(ChestBadge, TorsoOffset + TorsoRotation.RotateVector(FVector(-BackX, -10, 17)),
        FVector(.031, .10, .10), TorsoRotation + FRotator(0, 0, 45));
    Place(Emblem, TorsoOffset + TorsoRotation.RotateVector(FVector(BackX - 3,8,10)),
        FVector(.04f,.105f,.105f), TorsoRotation + FRotator(0,0,45));
    const float RearGoal = 10.f + 33.f * Run + 14.f * Thrust + 17.f * (IsDashing() ? 1.f : 0.f) +
        5.f * Gait + 1.5f * FMath::Sin(Now * 2.8f);
    const float SideGoal = 13.f * float(LocalTravel.Y) * Run + Gait * 6.f + 2.f * FMath::Sin(Now * 3.f);
    AnimateMantle(Combat, DeltaSeconds, float(GetActorRotation().Yaw + TorsoRotation.Yaw), RearGoal, SideGoal);
    const FVector Tie = TorsoOffset + TorsoRotation.RotateVector(FVector(BackX - 5,-9,28));
    // When the character leans forward the cloth must stay behind the coat.
    const double PitchLimit = TorsoRotation.Pitch - 3.;
    const FRotator ClothAngle(FMath::Min(-double(Combat.MantleAngle), PitchLimit), TorsoRotation.Yaw, Combat.MantleRoll);
    const FRotator HemAngle(FMath::Min(-double(Combat.HemAngle), PitchLimit), TorsoRotation.Yaw, Combat.HemRoll);
    const float Length = Gun ? 20.f : 30.f;
    const FVector Hinge = Tie + ClothAngle.RotateVector(FVector(0,0,-Length));
    Place(MantleTop, (Tie + Hinge) * .5f, FVector(.035,.205,Length * .01f), ClothAngle);
    Place(MantleHem, Hinge + HemAngle.RotateVector(FVector(0,0,-Length * .5f)), FVector(.035,.18,Length * .01f), HemAngle);
    Place(MantleBand, Hinge + HemAngle.RotateVector(FVector(0,0,-Length * .84f)), FVector(.041,.184,.033), HemAngle);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const int32 Index = Side ? BurstLeft : BurstRight;
        const bool bVisible = IsBurstActive() || Combat.bBurstPrimed;
        FighterParts[Index]->SetVisibility(bVisible);
        if (bVisible)
        {
            const FRotator Vane(Gun ? -30 : 0, 270.f * Now + Side * 180.f, 12);
            Place(Index, Vane.RotateVector(FVector(Gun ? 58 : 90, 0, 6)), FVector(.07,.37,.033), Vane);
        }
    }
    if (auto* Glow = Cast<UMaterialInstanceDynamic>(FighterParts[FormCore]->GetMaterial(0)))
    {
        const bool bGold = IsBurstActive() || Now < Combat.LootGlint + .9f || Combat.CounterUntil > Now;
        const FLinearColor Normal = Combat.Variants[WeaponIndex] == 1 ? FLinearColor(.08f,.91f,1.f) :
            Combat.Variants[WeaponIndex] == 2 ? FLinearColor(1.f,.28f,.065f) : FLinearColor(.91f,.53f,.13f);
        const bool bPrepared = (IsForm(5, 2) && Combat.bCalibratedShot) ||
            (IsForm(3, 1) && Combat.bPistolEcho) || (IsForm(3, 2) && Combat.bPistolRepel)
            || (IsForm(1, 1) && Combat.ShadowUntil > Now) || (IsForm(2, 2) && Combat.KatanaHits % 3 == 2);
        Glow->SetVectorParameterValue(TEXT("Tint"), bGold ? FLinearColor(3.f,1.65f,.12f) : bPrepared ? FLinearColor(.3f,1.8f,1.2f) : Normal);
    }
    // A granted route sweeps both faces in local grip space. Following the
    // katana's curved ridge keeps the stripe on the blade throughout the swing.
    const float TrailAge = Now - Combat.RouteGlint;
    const bool bGleam = !bDead && TrailAge >= 0.f && TrailAge < .76f;
    FighterParts[GleamL]->SetVisibility(bGleam);
    FighterParts[GleamR]->SetVisibility(bGleam);
    if (bGleam)
    {
        const float Travel = FMath::SmoothStep(0.f, .76f, TrailAge);
        const float Pulse = .18f + .82f * FMath::Sin(PI * Travel);
        for (int32 Side = 0; Side < 2; ++Side)
        {
            const int32 Index = Side ? GleamR : GleamL;
            const float Sign = Side ? 1.f : -1.f;
            if (Gun)
            {
                const double Tip = Muzzle->GetRelativeLocation().X;
                const double Y = WeaponIndex == 3 ? 2.72 : 3.48;
                Place(Index, FVector(FMath::Lerp(-1., Tip * .81, Travel), Y * Sign, 11.35),
                    FVector(Tip * .004 * Pulse, .013, .029 * Pulse), FRotator(-4,0,0));
            }
            else
            {
                const float StripeLength = WeaponIndex == 0 ? 26.f : WeaponIndex == 1 ? 9.f : 18.f;
                const float Start = WeaponIndex == 0 ? 18.f : WeaponIndex == 1 ? 11.f : 13.f;
                const float End = WeaponIndex == 0 ? 111.f : WeaponIndex == 1 ? 30.f : 86.f;
                const float Y = WeaponIndex == 0 ? 2.54f : WeaponIndex == 1 ? 1.12f : .96f;
                const float Curvature = WeaponIndex == 0 ? 0.f : WeaponIndex == 1 ? 1.4f : -5.8f;
                const float Slope = -FMath::RadiansToDegrees(FMath::Atan(2.f * Curvature * Travel / (End - Start)));
                Place(Index, FVector(Curvature * Travel * Travel, Sign * Y, FMath::Lerp(Start, End, Travel)),
                    FVector((WeaponIndex == 0 ? .038 : .022) * Pulse, .012, StripeLength * .01 * Pulse), FRotator(Slope,0,0));
            }
        }
    }
    const FVector ShoulderR = TorsoOffset + TorsoRotation.RotateVector(FVector(0, 27, 20));
    const FVector ShoulderL = TorsoOffset + TorsoRotation.RotateVector(FVector(0, -27, 20));
    const FVector PadScale = Gun ? FVector(.20,.17,.14) : FVector(.27,.22,.19);
    Place(PauldronL, ShoulderL, PadScale, TorsoRotation);
    Place(PauldronR, ShoulderR, PadScale, TorsoRotation);
    Place(RimL, ShoulderL + TorsoRotation.RotateVector(FVector(0,0, Gun ? 5 : 7)), FVector(PadScale.X+.01, PadScale.Y+.01,.035), TorsoRotation);
    Place(RimR, ShoulderR + TorsoRotation.RotateVector(FVector(0,0, Gun ? 5 : 7)), FVector(PadScale.X+.01, PadScale.Y+.01,.035), TorsoRotation);
    const double WearZ = PadScale.Z * 50. + .15;
    Place(ScuffL, ShoulderL + TorsoRotation.RotateVector(FVector(-PadScale.X * 32, -3, WearZ)),
        FVector(.073,.025,.009), (TorsoRotation.Quaternion() * FRotator(0,32,0).Quaternion()).Rotator());
    Place(ScuffR, ShoulderR + TorsoRotation.RotateVector(FVector(-PadScale.X * 19, 5, WearZ)),
        FVector(.052,.032,.009), (TorsoRotation.Quaternion() * FRotator(0,-24,0).Quaternion()).Rotator());
    if (Gun)
    {
        const bool Pistol = WeaponIndex == 3;
        const float Kick = Pistol ? 16.f : WeaponIndex == 4 ? 5.f : 10.f;
        const FVector HipGrip = Pistol ? FVector(46, 19, 15) : WeaponIndex == 4 ? FVector(25, 19, 17) : FVector(19, 19, 23);
        FVector GunGrip = HipGrip + FVector(-Recoil * 6, 0, Recoil * 2 + Bob);
        GunGrip = FMath::Lerp(GunGrip, FVector(37, 20, 24 + Bob), ReloadLift);
        const float Interrupted = FMath::Clamp(1.f - (Now - Combat.InterruptedReload) / .15f, 0.f, 1.f);
        GunGrip += FVector(-10 * Draw - Slide * 11 - 6 * Interrupted, 0, -24 * Draw - 16 * Slide + Ready * 16 - 38 * Fall);
        const float Pitch = bManualAiming ? FMath::Clamp((GetManualAimPoint() - GetActorTransform().TransformPosition(GunGrip)).Rotation().Pitch, -64.f, 68.f)
            * (1.f - ReloadLift) : 0.f;
        SwordPivot->SetRelativeLocation(GunGrip);
        SwordPivot->SetRelativeRotation(FRotator(Pitch + Recoil * Kick + ReloadLift * (Pistol ? 33.f : 16.f) - 52.f * Draw + 42.f * Ready - 17 * Interrupted,
            ReloadLift * (WeaponIndex == 5 ? -22.f : 6.f), ReloadLift * (Pistol ? -44.f : -28.f)));
    }
    else if (!bSwordSwinging)
    {
        const float Guard = FMath::Max(Ready, Fend);
        const float Slash = Combat.Skill == 0 ? SkillPose : 0.f;
        SwordPivot->SetRelativeLocation(GetBladeGripRest() + FVector(22 * Guard + 24 * Slash, -13 * Guard, 19 * Guard - Draw * 18 - 30 * Fall));
        SwordPivot->SetRelativeRotation(FRotator(-22 * Draw, 0, 0));
        FQuat Rotation = SwordRestTransform.GetRotation();
        if (Guard > 0) Rotation = FQuat::Slerp(Rotation, FRotator(0, 0, -63).Quaternion(), Guard);
        else if (Slash > 0) Rotation = FQuat::Slerp(Rotation, FRotator(-85, FMath::Lerp(-60.f, 60.f, SkillPhase), 0).Quaternion(), Slash);
        WeaponMesh->SetRelativeRotation(Rotation);
    }
    const FVector Grip = SwordPivot->GetRelativeLocation();
    const FVector ElbowR = ElbowAt(ShoulderR, Grip, TorsoOffset, TorsoRotation, Gun, 1.);
    const FVector LeftRest = ShoulderL + FVector(-Gait * 12, -1, -39);
    const FVector LeftBrace = Grip + SwordPivot->GetRelativeRotation().RotateVector(FVector(-9, -9, -2));
    FVector LeftHand = FMath::Lerp(LeftRest, LeftBrace, FMath::Max(Fend, WeaponIndex == 1 ? 0.f : Blend * .88f));
    const bool CarryMagazine = Gun && IsReloading() &&
        ((ReloadPhase >= .145f && ReloadPhase < .305f) || (ReloadPhase >= .375f && ReloadPhase < .635f));
    FighterParts[MagazineProp]->SetVisibility(CarryMagazine);
    if (Gun)
    {
        const bool Pistol = WeaponIndex == 3;
        const FRotator WeaponRotation = SwordPivot->GetRelativeRotation();
        const FVector Support = Grip + WeaponRotation.RotateVector(
            Pistol ? FVector(-2,-13,-3) : WeaponIndex == 4 ? FVector(20,-4,4) : FVector(30,-4,6));
        LeftHand = Pistol && !bManualAiming ? LeftRest : Support;
        if (IsReloading())
        {
            const FVector Belt(21, -30, -29 + Bob);
            const FVector Magazine = Grip + WeaponRotation.RotateVector(Pistol ? FVector(-2,-4,-10) : FVector(11,-4,-11));
            const FVector Bolt = Grip + WeaponRotation.RotateVector(FVector(Pistol ? -2 : 9,-6,11));
            const FVector Rack = Bolt + WeaponRotation.RotateVector(FVector(-7,0,0));
            if (ReloadPhase < .15f) LeftHand = HandArc(LeftHand, Magazine, ReloadPhase / .15f, FVector(14,-6,-5));
            else if (ReloadPhase < .34f) LeftHand = HandArc(Magazine, Belt, (ReloadPhase - .15f) / .19f, FVector(5,-5,-7));
            else if (ReloadPhase < .64f) LeftHand = HandArc(Belt, Magazine, (ReloadPhase - .34f) / .3f, FVector(13,-5,-3));
            else if (ReloadPhase < .78f) LeftHand = HandArc(Magazine, Bolt, (ReloadPhase - .64f) / .14f, FVector(2,-10,2));
            else if (ReloadPhase < .86f) LeftHand = HandArc(Bolt, Rack, (ReloadPhase - .78f) / .08f, FVector::ZeroVector);
            else LeftHand = HandArc(Rack, LeftHand, (ReloadPhase - .86f) / .14f, FVector(14,-6,2));
        }
        else if (Combat.bReloadPose && Now - Combat.InterruptedReload < .15f)
            LeftHand = HandArc(Combat.LastReloadHand, LeftHand, (Now - Combat.InterruptedReload) / .15f, FVector(5,-5,2));
        else Combat.bReloadPose = false;
    }
    else Combat.bReloadPose = false;
    if (Reach > 0.f)
    {
        const FVector Toward = FRotator(0, InteractionBearing, 0).RotateVector(FVector(41, 4, -21));
        LeftHand = FMath::Lerp(LeftHand, ShoulderL + Toward, Reach);
    }
    LeftHand = ClearChest(LeftHand, TorsoOffset, TorsoRotation, Gun);
    if (Gun && IsReloading())
    {
        Combat.bReloadPose = true;
        Combat.LastReloadHand = LeftHand;
        if (CarryMagazine)
        {
            const FRotator ClipRotation = SwordPivot->GetRelativeRotation();
            Place(MagazineProp, LeftHand + ClipRotation.RotateVector(FVector(1,2,5)),
                WeaponIndex == 3 ? FVector(.052,.04,.128) : FVector(.077,.05,.16), ClipRotation);
        }
    }
    const FVector ElbowL = ElbowAt(ShoulderL, LeftHand, TorsoOffset, TorsoRotation, Gun, -1.);
    Segment(FighterParts[UpperR], ShoulderR, ElbowR, 15, 16);
    Segment(FighterParts[LowerR], ElbowR, Grip, 12, 13);
    Segment(FighterParts[UpperL], ShoulderL, ElbowL, 15, 16);
    Segment(FighterParts[LowerL], ElbowL, LeftHand, 12, 13);
    Segment(FighterParts[CuffL], FMath::Lerp(ElbowL, LeftHand, .58f), FMath::Lerp(ElbowL, LeftHand, .81f), 14, 15);
    Segment(FighterParts[CuffR], FMath::Lerp(ElbowR, Grip, .58f), FMath::Lerp(ElbowR, Grip, .81f), 14, 15);
    Place(HandR, Grip, FVector(.15f, .15f, .15f), SwordPivot->GetRelativeRotation());
    Place(HandL, LeftHand, FVector(.14f, .14f, .14f), TorsoRotation);
    // Allow the movement component's floor gap. Keep planted soles above the
    // tiles even during jumps in render time and shield recoil.
    const float StandingZ = 10.f - GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight();
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Sign = Side ? 1.0f : -1.0f;
        const float Step = Gait * Sign;
        const FVector HipAt = Waist + FVector(0, Sign * 13, -3);
        const float Stance = (Gun ? -6.f : 7.f) * (1.f - Run);
        const FVector Ankle = FVector(Air ? -12 + Sign * 10 : LocalTravel.X * Step * 25 +
            Sign * (Stance + Blend * 12 + Slide * 24 + SkillPose * 6), Sign * 14 + (Air ? 0 : LocalTravel.Y * Step * 9),
            Air ? -60 - Sign * 6 : StandingZ + FMath::Max(0.0f, Step) * 12) + (Side && !Air ? WeightShift * .72 : FVector::ZeroVector);
        Segment(FighterParts[Side ? LegR : LegL], HipAt, Ankle, 16, 17);
        const FRotator Toe(Air ? -18 + Sign * 8 : -FMath::Max(0.f, Step) * 10, Sign * (6 - 4 * Run), 0);
        const FVector FootAt = Ankle + Toe.RotateVector(FVector(7, 0, -4));
        Place(Side ? FootR : FootL, FootAt, FVector(.29f, .21f, .15f), Toe);
        Place(Side ? HeelR : HeelL, FootAt + Toe.RotateVector(FVector(-13.25,0,-2)), FVector(.041,.216,.075), Toe);
    }
}
