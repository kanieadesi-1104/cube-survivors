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
    enum EPart { Head, Visor, Hip, UpperL, LowerL, HandL, UpperR, LowerR, HandR, LegL, FootL, LegR, FootR, Crest, PartCount };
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
    UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
    for (const TCHAR* Name : Names)
    {
        UStaticMeshComponent* Part = CreateDefaultSubobject<UStaticMeshComponent>(Name);
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(Cube);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        FighterParts.Add(Part);
    }
}

void ARoguelitePlayerCharacter::TintFighterVisuals()
{
    UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint"));
    BodyMesh->CreateDynamicMaterialInstance(0, Material);
    for (int32 Index = 0; Index < FighterParts.Num(); ++Index)
    {
        FighterParts[Index]->SetVisibility(true);
        UMaterialInstanceDynamic* MID = FighterParts[Index]->CreateDynamicMaterialInstance(0, Material);
        if (!MID) continue;
        const bool Dark = Index == Hip || Index == LowerL || Index == LowerR || Index == LegL || Index == LegR;
        const bool Bright = Index == Visor || Index == Crest;
        MID->SetVectorParameterValue(TEXT("Tint"), Bright ? FLinearColor(.95f, .66f, .16f) : Dark ? FLinearColor(.025f, .06f, .11f) : FLinearColor(.035f, .35f, .57f));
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
    const float Bob = Air ? 0 : FMath::Abs(FMath::Cos(LocomotionPhase)) * Run * 3;
    const float Land = FMath::Max(0.0f, 1 - (Now - LandingTime) / .18f);
    const float Hurt = FMath::Max(0.0f, 1 - (Now - RecentDamageTime) / .22f);
    const float Phase = GetSwordCyclePhase();
    const bool Gun = Role == ERogueliteRole::Gunner;
    const float Blend = bSwordSwinging ? (Phase < ActiveStart ? FMath::SmoothStep(0.f, ActiveStart, Phase) : 1 - FMath::SmoothStep(ActiveEnd, 1.f, Phase)) : 0;
    const float Sweep = bSwordSwinging ? FMath::Clamp((Phase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f) : 0;
    const float Aim = bSwordSwinging ? SwordAimOffset * Blend : 0;
    const float GunTwist = Gun ? (WeaponIndex == 3 ? -13.f : -22.f) : 0.f;
    const FRotator TorsoRotation = bDead ? FRotator(25, 0, 18) : FRotator(-Run * 5 - (IsDashing() ? 15 : 0) + Hurt * 9,
        GunTwist + Aim * .72f + FMath::Lerp(-12.0f, 16.0f, Sweep) * Blend, Gait * 2 - Blend * 5);
    const FVector TorsoOffset(0, 0, Bob - Land * 6);
    BodyMesh->SetRelativeLocation(TorsoOffset);
    BodyMesh->SetRelativeRotation(TorsoRotation);
    BodyMesh->SetRelativeScale3D(FVector(.54f, .4f, .65f));
    if (UMaterialInstanceDynamic* MID = Cast<UMaterialInstanceDynamic>(BodyMesh->GetMaterial(0)))
        MID->SetVectorParameterValue(TEXT("Tint"), FMath::Lerp(Gun ? FLinearColor(.02f, .65f, .7f) : FLinearColor(.055f, .34f, .92f), FLinearColor(1.0f, .8f, .55f), Hurt));
    auto Place = [&](int32 Index, FVector Location, FVector Scale, FRotator Rotation = FRotator::ZeroRotator)
    {
        FighterParts[Index]->SetRelativeLocation(Location);
        FighterParts[Index]->SetRelativeRotation(Rotation);
        FighterParts[Index]->SetRelativeScale3D(Scale);
    };
    const FRotator HeadRotation = bDead ? FRotator(18, 0, 8) : FRotator(0, Aim * .85f, 0);
    const FVector HeadAt = TorsoOffset + FVector(0, 0, 53);
    Place(Head, HeadAt, FVector(.36f, .38f, .35f), HeadRotation);
    Place(Visor, HeadAt + HeadRotation.RotateVector(FVector(19, 0, 2)), FVector(.025f, .31f, .09f), HeadRotation);
    Place(Crest, HeadAt + HeadRotation.RotateVector(FVector(-3, 0, 20)), FVector(.20f, .08f, .07f), HeadRotation);
    Place(Hip, FVector(0, 0, -36 + Bob - Land * 4), FVector(.39f, .36f, .16f));
    const FVector ShoulderR = TorsoOffset + TorsoRotation.RotateVector(FVector(0, 27, 20));
    const FVector ShoulderL = TorsoOffset + TorsoRotation.RotateVector(FVector(0, -27, 20));
    const float ReloadPhase = IsReloading() ? 1.f - ReloadRemaining / MagazineReloadTime : 0.f;
    const float ReloadLift = FMath::Sin(PI * ReloadPhase);
    if (Gun)
    {
        const bool Pistol = WeaponIndex == 3;
        const float Recoil = FMath::Square(FMath::Clamp(1.f - (Now - LastFireTime) / (Pistol ? .16f : .10f), 0.f, 1.f));
        const float Kick = Pistol ? 16.f : WeaponIndex == 4 ? 5.f : 10.f;
        const FVector HipGrip = Pistol ? FVector(46, 19, 15) : WeaponIndex == 4 ? FVector(25, 19, 17) : FVector(19, 19, 23);
        FVector GunGrip = HipGrip + FVector(-Recoil * 6, 0, Recoil * 2 + Bob);
        GunGrip += FVector(-15, -4, 12) * ReloadLift;
        const float Pitch = bManualAiming ? FMath::Clamp((GetManualAimPoint() - GetActorTransform().TransformPosition(GunGrip)).Rotation().Pitch, -64.f, 68.f) : 0.f;
        SwordPivot->SetRelativeLocation(GunGrip);
        SwordPivot->SetRelativeRotation(FRotator(Pitch + Recoil * Kick + ReloadLift * (Pistol ? 33.f : 16.f),
            ReloadLift * (WeaponIndex == 5 ? -22.f : 6.f), ReloadLift * (Pistol ? -44.f : -28.f)));
    }
    const FVector Grip = SwordPivot->GetRelativeLocation();
    const FVector ElbowR = (ShoulderR + Grip) * .5f + TorsoRotation.RotateVector(FVector(-14, 13, -11));
    const FVector LeftRest = ShoulderL + FVector(-Gait * 12, -1, -39);
    const FVector LeftBrace = Grip + SwordPivot->GetRelativeRotation().RotateVector(FVector(-9, -9, -2));
    FVector LeftHand = FMath::Lerp(LeftRest, LeftBrace, WeaponIndex == 1 ? 0.f : Blend * .88f);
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
        }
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
        const FVector HipAt(0, Sign * 13, -39 + Bob - Land * 4);
        const FVector Ankle(Air ? -12 : LocalTravel.X * Step * 25, Sign * 14 + (Air ? 0 : LocalTravel.Y * Step * 18), Air ? -62 : -75 + FMath::Max(0.0f, Step) * 12);
        Segment(FighterParts[Side ? LegR : LegL], HipAt, Ankle, 16, 17);
        Place(Side ? FootR : FootL, Ankle + FVector(7, 0, -4), FVector(.29f, .21f, .15f), FRotator(Air ? -18 : -Step * 10, 0, 0));
    }
}
