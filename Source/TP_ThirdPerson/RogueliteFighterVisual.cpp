#include "RogueliteMVP.h"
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
        FormCore, FormPlate, FormPin, FormTip, PartCount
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
        Mesh->SetRelativeLocation((A + B) * .5f);
        Mesh->SetRelativeRotation(FRotationMatrix::MakeFromZ(Delta).Rotator());
        Mesh->SetRelativeScale3D(FVector(Width / 100, Depth / 100, Delta.Size() / 100));
    }
}

void ARoguelitePlayerCharacter::CreateFighterVisuals()
{
    const TCHAR* Names[] = { TEXT("FighterHead"), TEXT("FighterVisor"), TEXT("FighterHip"), TEXT("FighterUpperArmL"), TEXT("FighterForearmL"), TEXT("FighterHandL"), TEXT("FighterUpperArmR"), TEXT("FighterForearmR"), TEXT("FighterHandR"), TEXT("FighterLegL"), TEXT("FighterFootL"), TEXT("FighterLegR"), TEXT("FighterFootR"), TEXT("FighterCrest") };
    const TCHAR* Armor[] = {
        TEXT("Collar"), TEXT("MantleUpper"), TEXT("MantleLower"), TEXT("MantleStripe"), TEXT("Harness"), TEXT("Insignia"),
        TEXT("LeftPauldron"), TEXT("RightPauldron"), TEXT("LeftRim"), TEXT("RightRim"), TEXT("BeltPouch"), TEXT("Buckle"),
        TEXT("VisorFrame"), TEXT("BurstLeft"), TEXT("BurstRight"), TEXT("MagazineProp"),
        TEXT("WeaponInlay"), TEXT("WeaponGuard"), TEXT("WeaponLock"), TEXT("WeaponFin")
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
    if (!Cast<UMaterialInstanceDynamic>(BodyMesh->GetMaterial(0))) BodyMesh->CreateDynamicMaterialInstance(0, Material);
    const bool Gun = Role == ERogueliteRole::Gunner;
    const FLinearColor Coat = CoatColor(Gun, Combat.Outfit);
    const FLinearColor Brass(.91f,.53f,.13f), Steel(.21f,.28f,.36f), Ink(.025f,.052f,.09f);
    const int32 Variant = Combat.Variants[WeaponIndex];
    for (int32 Index = 0; Index < FighterParts.Num(); ++Index)
    {
        FighterParts[Index]->SetVisibility(true);
        UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(FighterParts[Index]->GetMaterial(0));
        if (!MID) MID = FighterParts[Index]->CreateDynamicMaterialInstance(0, Material);
        if (!MID) continue;
        FLinearColor Tint = Coat;
        switch (Index)
        {
        case Hip: case LowerL: case LowerR: case LegL: case LegR: case FootL: case FootR:
        case Holster: case VisorFrame: case BackPlate: case HandL: case HandR: Tint = Ink; break;
        case Visor: case Crest: case RimL: case RimR: case MantleBand: case Emblem:
        case Buckle: case BurstLeft: case BurstRight: case FormPin: Tint = Brass; break;
        case MantleTop: case MantleHem: case Gorget:
            Tint = Gun ? FLinearColor(.74f, .33f, .08f) : FLinearColor(.62f,.064f,.052f);
            if (Combat.Outfit) Tint = Combat.Outfit == 1 ? FLinearColor(.08f,.19f,.27f) : FLinearColor(.72f,.58f,.32f);
            break;
        case FormPlate: case MagazineProp: Tint = Steel; break;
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
    const float GunTwist = Gun ? (WeaponIndex == 3 ? -13.f : -22.f) : 0.f;
    const float SkillPhase = FMath::Clamp((Now - Combat.SkillStarted) / (Gun ? .32f : .40f), 0.f, 1.f);
    const float SkillPose = FMath::Sin(PI * SkillPhase);
    const float Ready = Combat.bBurstPrimed ? FMath::Sin(PI * FMath::Clamp((Combat.BurstStart - Now) * 4.f, 0.f, 1.f)) : 0.f;
    const float Draw = FMath::Clamp((Combat.SwitchReadyAt - Now) / .15f, 0.f, 1.f);
    const float Recoil = Gun ? FMath::Square(FMath::Clamp(1.f - (Now - LastFireTime) / (WeaponIndex == 3 ? .16f : .10f), 0.f, 1.f)) : 0.f;
    const float Fend = Combat.ParryUntil > Now ? 1.f : 0.f;
    const float Slide = Gun && Combat.Skill == 1 ? SkillPose : 0.f;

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
    const float Lean = (Gun ? 4.f : 9.f) * Blend + 14.f * SkillPose + 6.f * Ready + 17.f * Reach;
    const FRotator TorsoRotation = bDead ? FRotator(-55 * Fall, 0, 22 * Fall) :
        FRotator(-Run * 5 - (IsDashing() ? 18 : 0) + Hurt * 9 + Fracture * 10 + Recoil * 6 - Lean,
            FMath::Lerp(GunTwist, InteractionBearing * .65f + 11.f, Reach) + Aim * .72f +
                FMath::Lerp(-16.f, 21.f, Sweep) * Blend + SkillPose * 18 - 16 * Fend,
            Gait * 2 - Blend * 5 - 14.f * Slide - 8.f * Fracture);
    const FVector TorsoOffset(12 * Fall - Recoil * 3 + Reach * 8 - Fracture * 6, 0,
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
        FighterParts[Index]->SetRelativeLocation(Location);
        FighterParts[Index]->SetRelativeRotation(Rotation);
        FighterParts[Index]->SetRelativeScale3D(Scale);
    };
    const FRotator HeadRotation = bDead ? TorsoRotation : FRotator(Recoil * 4 - Reach * 21 + Fracture * 8,
        Aim * .85f + InteractionBearing * Reach, Slide * -7 + Fracture * 6);
    const FVector HeadAt = TorsoOffset + TorsoRotation.RotateVector(FVector(0, 0, 32)) + HeadRotation.RotateVector(FVector(0, 0, 21));
    Place(Head, HeadAt, FVector(.36f, .38f, .35f), HeadRotation);
    Place(Visor, HeadAt + HeadRotation.RotateVector(FVector(19, 0, 2)), FVector(.025f, .31f, .09f), HeadRotation);
    Place(VisorFrame, HeadAt + HeadRotation.RotateVector(FVector(18.2,0,2)), FVector(.022f,.39f,.15f), HeadRotation);
    Place(Crest, HeadAt + HeadRotation.RotateVector(Gun ? FVector(14,0,18) : FVector(-3, 0, 20)),
        Gun ? FVector(.20f,.42f,.035f) : FVector(.32f,.085f,.085f), HeadRotation);
    const FVector Waist(0, 0, -36 + Bob - Land * 4 - Slide * 16 - Fall * 25 - Reach * 6 - Fracture * 3);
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
    Place(Emblem, TorsoOffset + TorsoRotation.RotateVector(FVector(BackX - 3,8,10)),
        FVector(.04f,.105f,.105f), TorsoRotation + FRotator(0,0,45));
    // A damped hinge follows movement and settles naturally after the body stops.
    float ClothDt = FMath::Min(DeltaSeconds, .1f);
    const float TargetAngle = 10.f + 35.f * Run + 18.f * (IsDashing() ? 1.f : 0.f) + 5.f * FMath::Sin(LocomotionPhase);
    while (ClothDt > 0.f)
    {
        const float Step = FMath::Min(ClothDt, 1.f / 90.f);
        Combat.MantleVelocity += ((TargetAngle - Combat.MantleAngle) * 125.f - 14.f * Combat.MantleVelocity) * Step;
        Combat.MantleAngle = FMath::Clamp(Combat.MantleAngle + Step * Combat.MantleVelocity, 0.f, 80.f);
        ClothDt -= Step;
    }
    const FVector Tie = TorsoOffset + TorsoRotation.RotateVector(FVector(BackX - 2,-9,30));
    const FRotator ClothAngle(-Combat.MantleAngle, TorsoRotation.Yaw, Gait * 6);
    const FRotator HemAngle(-FMath::Clamp(Combat.MantleAngle - Combat.MantleVelocity * .034f, 0.f, 75.f),
        TorsoRotation.Yaw, Gait * 10 + 3 * FMath::Sin(Now * 3.f));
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
    const FVector ShoulderR = TorsoOffset + TorsoRotation.RotateVector(FVector(0, 27, 20));
    const FVector ShoulderL = TorsoOffset + TorsoRotation.RotateVector(FVector(0, -27, 20));
    const FVector PadScale = Gun ? FVector(.20,.17,.14) : FVector(.27,.22,.19);
    Place(PauldronL, ShoulderL, PadScale, TorsoRotation);
    Place(PauldronR, ShoulderR, PadScale, TorsoRotation);
    Place(RimL, ShoulderL + TorsoRotation.RotateVector(FVector(0,0, Gun ? 5 : 7)), FVector(PadScale.X+.01, PadScale.Y+.01,.035), TorsoRotation);
    Place(RimR, ShoulderR + TorsoRotation.RotateVector(FVector(0,0, Gun ? 5 : 7)), FVector(PadScale.X+.01, PadScale.Y+.01,.035), TorsoRotation);
    const float ReloadPhase = IsReloading() ? FMath::Clamp(1.f - ReloadRemaining / FMath::Max(.01f, Combat.ReloadLength), 0.f, 1.f) : 0.f;
    const float ReloadLift = FMath::Sin(PI * ReloadPhase);
    if (Gun)
    {
        const bool Pistol = WeaponIndex == 3;
        const float Kick = Pistol ? 16.f : WeaponIndex == 4 ? 5.f : 10.f;
        const FVector HipGrip = Pistol ? FVector(46, 19, 15) : WeaponIndex == 4 ? FVector(25, 19, 17) : FVector(19, 19, 23);
        FVector GunGrip = HipGrip + FVector(-Recoil * 6, 0, Recoil * 2 + Bob);
        GunGrip += FVector(-15, -4, 12) * ReloadLift;
        const float Interrupted = FMath::Clamp(1.f - (Now - Combat.InterruptedReload) / .15f, 0.f, 1.f);
        GunGrip += FVector(-10 * Draw - Slide * 11 - 6 * Interrupted, 0, -24 * Draw - 16 * Slide + Ready * 16 - 38 * Fall);
        const float Pitch = bManualAiming ? FMath::Clamp((GetManualAimPoint() - GetActorTransform().TransformPosition(GunGrip)).Rotation().Pitch, -64.f, 68.f) : 0.f;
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
    const FVector ElbowR = (ShoulderR + Grip) * .5f + TorsoRotation.RotateVector(FVector(-14, 13, -11));
    const FVector LeftRest = ShoulderL + FVector(-Gait * 12, -1, -39);
    const FVector LeftBrace = Grip + SwordPivot->GetRelativeRotation().RotateVector(FVector(-9, -9, -2));
    FVector LeftHand = FMath::Lerp(LeftRest, LeftBrace, FMath::Max(Fend, WeaponIndex == 1 ? 0.f : Blend * .88f));
    FighterParts[MagazineProp]->SetVisibility(Gun && IsReloading() && ReloadPhase >= .23f && ReloadPhase < .64f);
    if (Gun)
    {
        const bool Pistol = WeaponIndex == 3;
        const FVector Support = Grip + SwordPivot->GetRelativeRotation().RotateVector(
            Pistol ? FVector(-2, -8, -4) : WeaponIndex == 4 ? FVector(20,-3,2) : FVector(32,-4,2));
        LeftHand = Pistol && !bManualAiming ? LeftRest : Support;
        if (IsReloading())
        {
            const FVector Belt(3, -23, -33 + Bob);
            const FVector Magazine = Grip + SwordPivot->GetRelativeRotation().RotateVector(FVector(Pistol ? 0 : 8, -2, -10));
            const FVector Bolt = Grip + SwordPivot->GetRelativeRotation().RotateVector(FVector(Pistol ? -5 : 9,-6,11));
            if (ReloadPhase < .3f) LeftHand = FMath::Lerp(LeftHand, Belt, ReloadPhase / .3f);
            else if (ReloadPhase < .63f) LeftHand = FMath::Lerp(Belt, Magazine, (ReloadPhase - .3f) / .33f);
            else if (ReloadPhase < .82f) LeftHand = FMath::Lerp(Magazine, Bolt, (ReloadPhase - .63f) / .19f);
            else LeftHand = FMath::Lerp(Bolt, LeftHand, (ReloadPhase - .82f) / .18f);
            Place(MagazineProp, LeftHand + FVector(2,0,6), FVector(.077,.05,.16), FRotator(13,0,8));
        }
    }
    if (Reach > 0.f)
    {
        const FVector Toward = FRotator(0, InteractionBearing, 0).RotateVector(FVector(41, 4, -21));
        LeftHand = FMath::Lerp(LeftHand, ShoulderL + Toward, Reach);
    }
    const FVector ElbowL = (ShoulderL + LeftHand) * .5f + TorsoRotation.RotateVector(FVector(-14, -12, -8));
    Segment(FighterParts[UpperR], ShoulderR, ElbowR, 15, 16);
    Segment(FighterParts[LowerR], ElbowR, Grip, 12, 13);
    Segment(FighterParts[UpperL], ShoulderL, ElbowL, 15, 16);
    Segment(FighterParts[LowerL], ElbowL, LeftHand, 12, 13);
    Place(HandR, Grip, FVector(.15f, .15f, .15f), SwordPivot->GetRelativeRotation());
    Place(HandL, LeftHand, FVector(.14f, .14f, .14f), TorsoRotation);
    for (int32 Side = 0; Side < 2; ++Side)
    {
        const float Sign = Side ? 1.0f : -1.0f;
        const float Step = Gait * Sign;
        const FVector HipAt = Waist + FVector(0, Sign * 13, -3);
        const FVector Ankle(Air ? -12 : LocalTravel.X * Step * 25 + Sign * (Blend * 12 + Slide * 24 + SkillPose * 6),
            Sign * 14 + (Air ? 0 : LocalTravel.Y * Step * 18), Air ? -62 : -75 + FMath::Max(0.0f, Step) * 12);
        Segment(FighterParts[Side ? LegR : LegL], HipAt, Ankle, 16, 17);
        Place(Side ? FootR : FootL, Ankle + FVector(7, 0, -4), FVector(.29f, .21f, .15f), FRotator(Air ? -18 : -Step * 10, 0, 0));
    }
}
