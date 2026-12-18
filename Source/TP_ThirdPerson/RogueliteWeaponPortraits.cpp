#include "RogueliteWeaponVerification.h"
#include "RogueliteMVP.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace RogueWeaponPortrait
{
    // The regular weapon test runs high over the map. Put a floor and
    // workshop wall at the same fixture, clear of the play space. All
    // subjects are the live pawn, equipment, hands and action components.
    bool MakeBay(AActor& Owner, const FVector& Center, double FloorHeight)
    {
        auto* Mesh = LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
        auto* Material = LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel"));
        if (!Mesh || !Material) return false;
        auto* Bay = NewObject<UInstancedStaticMeshComponent>(&Owner,TEXT("InspectionBay"));
        Owner.SetRootComponent(Bay);
        Bay->SetCanEverAffectNavigation(false);
        Bay->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Bay->SetStaticMesh(Mesh);
        Bay->SetNumCustomDataFloats(6);
        Bay->SetMaterial(0,Material);
        Bay->RegisterComponent();
        Owner.SetActorLocation(Center);
        TArray<FTransform> Tiles;
        TArray<float> Paint;
        auto Block = [&](FVector At, FVector Size, FLinearColor Pigment, float Shine = .032f,
            FRotator Angle = FRotator::ZeroRotator)
        {
            Tiles.Emplace(Angle, At, Size*.01);
            Paint.Append({Pigment.R,Pigment.G,Pigment.B,Pigment.R*Shine,Pigment.G*Shine,Pigment.B*Shine});
        };
        const FLinearColor Wall(.057f,.099f,.135f), Mortar(.022f,.035f,.056f), Beam(.095f,.15f,.19f);
        const FLinearColor Brass(.59f,.29f,.091f), Lamp(1.f,.49f,.13f), Tile(.17f,.235f,.26f);
        Block({0,-171,47},{1100,17,575},Mortar);
        for (int32 I=-8; I<=8; ++I)
            Block({I*60.,-161,44},{59.1,5,378},Wall * (I%2 ? .91f : 1.f));
        for (double Z : {-71.,-54.,134.,153.})
            Block({0,-154,Z},{960,12,7},Beam);
        for (double X : {-302.,-143.,166.,319.})
        {
            Block({X,-141,12},{19,28,382},Mortar);
            Block({X,-123,12},{8,9,320},Beam);
            Block({X,-116,12},{3.2,3,200},Brass);
            Block({X,-106,22},{17,16,60},Mortar);
            Block({X,-100,22},{11,9,40},Lamp,2.7f);
            for (double Z : {-3.,47.}) Block({X,-98,Z},{21,22,8},Brass);
        }
        Block({0,0,FloorHeight-9},{850,850,16},Mortar);
        for (int32 I=-5; I<=5; ++I)
            for (int32 J=-2; J<=4; ++J)
                Block({I*78.,J*66.,FloorHeight-2},{77.25,65.25,4},
                    Tile * (.84f + .04f * ((I+6+2*(J+2))%5)));
        for (int32 I=0; I<12; ++I)
        {
            const FRotator Facing(0,30.*I,0);
            Block(Facing.RotateVector({115,0,FloorHeight+.07}),{2.4,61,.14},Brass,.12f,Facing);
        }
        Bay->AddInstances(Tiles,false,false,false);
        Bay->SetCustomData(0,Tiles.Num()-1,Paint,true);
        auto Light = [&](FVector At, FLinearColor Color, float Lumens)
        {
            auto* Source = NewObject<UPointLightComponent>(&Owner);
            Source->SetupAttachment(Bay);
            Source->SetRelativeLocation(At);
            Source->SetIntensityUnits(ELightUnits::Lumens);
            Source->SetIntensity(Lumens);
            Source->SetLightColor(Color);
            Source->SetAttenuationRadius(415.f);
            Source->SetSourceRadius(34.f);
            Source->SetCastShadows(false);
            Source->RegisterComponent();
        };
        Light({118,151,157},FLinearColor(1.f,.83f,.65f),215);
        Light({-110,-56,99},FLinearColor(.37f,.74f,1.f),125);
        return true;
    }

    bool ReloadPose(int32 Family, int32 Variant)
    {
        return Family >= 3 && Variant == (Family == 3 ? 2 : 1);
    }

    const TCHAR* Action(int32 Family, int32 Variant)
    {
        if (ReloadPose(Family,Variant)) return TEXT("reload");
        return Family == 0 ? TEXT("sweep") : Family == 1 ? TEXT("thrust") : Family == 2 ? TEXT("draw") : TEXT("recoil");
    }
}

bool ARogueliteWeaponVerification::BeginPortraits()
{
    if (FParse::Param(FCommandLine::Get(),TEXT("nullrhi")) ||
        !FParse::Value(FCommandLine::Get(),TEXT("capturefolder="),PortraitFolder) || PortraitFolder.IsEmpty())
    {
        Check(false,TEXT("weaponportraits requires rendering and capturefolder"));
        return false;
    }
    IFileManager::Get().MakeDirectory(*PortraitFolder,true);
    PortraitBay = GetWorld()->SpawnActor<AActor>();
    PortraitCamera = GetWorld()->SpawnActor<ACameraActor>();
    if (AHUD* HUD = PC->GetHUD()) { bPortraitHUD = HUD->bShowHUD; HUD->bShowHUD = false; }
    const FVector Origin = Hero->GetActorLocation();
    const double Foot = -Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()-1.55;
    if (!PortraitCamera.IsValid() || !PortraitBay.IsValid() ||
        !RogueWeaponPortrait::MakeBay(*PortraitBay.Get(),Origin,Foot))
    {
        Check(false,TEXT("rendered weapon inspection fixture"));
        return false;
    }
    PC->PlayerInput->FlushPressedKeys();
    Target->SetActorLocation(Origin + FVector(5100,0,0));
    auto* Lens = PortraitCamera->GetCameraComponent();
    Lens->bConstrainAspectRatio = false;
    Lens->SetFieldOfView(34.f);
    Lens->PostProcessSettings.bOverride_MotionBlurAmount = true;
    Lens->PostProcessSettings.MotionBlurAmount = 0.f;
    Advance(110);
    return true;
}

bool ARogueliteWeaponVerification::FramePortrait(int32 Family, int32 Variant)
{
    Hero->SetRole(Family < 3 ? ERogueliteRole::Swordfighter : ERogueliteRole::Gunner);
    Hero->SetRunActive(true);
    Hero->ConfigureStartingLoadout(Family,Variant,0,true);
    Hero->GetCharacterMovement()->DisableMovement();
    Hero->SetActorRotation(FRotator::ZeroRotator);
    PC->SetControlRotation(FRotator::ZeroRotator);
    const auto* Set = FindObjectFast<UInstancedStaticMeshComponent>(Hero,TEXT("WeaponFittings"));
    if (!Set || !Set->GetStaticMesh() || Set->GetInstanceCount()<1 || Set->GetAttachParent()!=Weapon || !Set->IsVisible() ||
        !HasAuthoredMesh(Family) || !Weapon->IsVisible() || Hero->GetWeaponIndex()!=Family ||
        Hero->GetWeaponVariant(Family)!=Variant || Hero->WeaponLabel(Family,Variant)!=Hero->GetWeaponName())
        return false;

    // At the active swing centre the wide face of a blade points up.
    // Firearms show their sights and bolt in a flatter three-quarter view.
    const FVector Focus[] = {{57,14,7},{59,9,7},{63,5,8},{28,9,36},{24,8,31},{20,6,26}};
    constexpr double Elevation[] = {36.,30.,36.,9.,11.,13.};
    constexpr double Width[] = {361.,342.,336.,213.,226.,248.};
    const bool bReload = RogueWeaponPortrait::ReloadPose(Family,Variant);
    const FVector Center = Hero->GetActorLocation() + (bReload ? FVector(31,5,26) : Focus[Family]);
    const double Angle = bReload ? 65. : (Family < 3 ? 74. : 66.) + (Variant - 1) * 5.;
    const FRotator Toward(bReload ? 16. : Elevation[Family] + 2.*(Variant-1), Angle, 0);
    const double Span = bReload ? 257. : Width[Family] - (Variant == 1 ? 9. : 0.);
    const FVector Eye = Center + Toward.Vector() * (Span / (2.*FMath::Tan(FMath::DegreesToRadians(17.))));
    PortraitCamera->SetActorLocationAndRotation(Eye,(Center-Eye).Rotation());
    PC->SetViewTarget(PortraitCamera.Get());
    PortraitFile = FString::Printf(TEXT("weapon-f%d-v%d.png"),Family,Variant);
    return true;
}

bool ARogueliteWeaponVerification::CheckPortrait(int32 Family)
{
    const auto* Hand = FindObjectFast<UStaticMeshComponent>(Hero,TEXT("FighterHandR"));
    const auto* Set = FindObjectFast<UInstancedStaticMeshComponent>(Hero,TEXT("WeaponFittings"));
    if (!Hand || !Set || !Set->GetStaticMesh() || !Weapon->GetStaticMesh() || !Hand->IsVisible() ||
        PC->GetViewTarget()!=PortraitCamera.Get() || Set->GetInstanceCount()<1 ||
        FVector::Dist(Hand->GetComponentLocation(),Weapon->GetComponentLocation())>4. ||
        Rest.Equals(Weapon->GetComponentTransform(),.01f) || Hero->GetAcceptedAttackCount()!=BeforeShots+1)
        return false;
    int32 W=0, H=0;
    PC->GetViewportSize(W,H);
    if (W<=0 || H<=0) return false;
    // Validate the entire equipped mesh and all its trims against the
    // actual viewport. The measured span excludes arm and trail effects.
    FBox2D Region(ForceInit);
    auto Project = [&](const FTransform& Transform,const FBox& Box)
    {
        for (int32 Corner=0; Corner<8; ++Corner)
        {
            const FVector P(Corner&1 ? Box.Max.X : Box.Min.X, Corner&2 ? Box.Max.Y : Box.Min.Y,
                Corner&4 ? Box.Max.Z : Box.Min.Z);
            FVector2D Screen;
            if (!PC->ProjectWorldLocationToScreen(Transform.TransformPosition(P),Screen)) return false;
            Region += Screen;
        }
        return true;
    };
    if (!Project(Weapon->GetComponentTransform(),Weapon->GetStaticMesh()->GetBoundingBox())) return false;
    for (int32 I=0; I<Set->GetInstanceCount(); ++I)
    {
        FTransform Transform;
        if (!Set->GetInstanceTransform(I,Transform,true) || !Project(Transform,Set->GetStaticMesh()->GetBoundingBox())) return false;
    }
    const FVector2D Span = Region.GetSize();
    PortraitPixels = float(FMath::Max(Span.X,Span.Y));
    UE_LOG(LogTemp,Display,TEXT("WEAPON_PORTRAIT FRAME family=%d phase=%.3f bounds=%.0f,%.0f %.0f,%.0f viewport=%dx%d"),
        Family,Hero->GetSwordCyclePhase(),Region.Min.X,Region.Min.Y,Region.Max.X,Region.Max.Y,W,H);
    return Region.Min.X>W*.025 && Region.Min.Y>H*.025 && Region.Max.X<W*.975 && Region.Max.Y<H*.975 &&
        PortraitPixels>W*.10f;
}

void ARogueliteWeaponVerification::TickPortraits()
{
    if (!PortraitCamera.IsValid() || !PortraitBay.IsValid())
    {
        Check(false,TEXT("weapon inspection camera was lost"));
        Finish();
        return;
    }
    const int32 Family = PortraitIndex / 3, Variant = PortraitIndex % 3;
    Index = Family;
    if (Stage == 110)
    {
        if (!FramePortrait(Family,Variant))
        {
            Check(false,TEXT("could not equip the live weapon for its portrait"));
            Finish();
            return;
        }
        Advance(111,.38f);
        return;
    }
    if (Stage == 111)
    {
        Rest = Weapon->GetComponentTransform();
        BeforeShots = Hero->GetAcceptedAttackCount();
        Key(EKeys::LeftMouseButton,true);
        Advance(112);
        return;
    }
    const bool bReload = RogueWeaponPortrait::ReloadPose(Family,Variant);
    if (Stage == 112)
    {
        if (Hero->GetAcceptedAttackCount() == BeforeShots && GetWorld()->GetTimeSeconds() < Deadline+.3f) return;
        Key(EKeys::LeftMouseButton,false);
        if (Hero->GetAcceptedAttackCount()!=BeforeShots+1)
        {
            Check(false,TEXT("portrait requires a single accepted attack key"));
            Finish();
            return;
        }
        if (bReload)
        {
            Key(EKeys::R,true);
            Advance(113);
            return;
        }
        // At low refresh rates the first frame with an accepted input
        // can already be the extended thrust of the 92 ms knife cycle.
        Advance(114);
    }
    if (Stage == 113 || Stage == 114)
    {
        if (Stage == 113 && bReload) Key(EKeys::R,false);
        Stage = 114;
        bool bPose = false;
        if (Family<3)
        {
            // Sample both directions of the double cut, the extended knife
            // and the crossing point of the descending katana.
            const float Phase = Hero->GetSwordCyclePhase();
            const float Start = Hero->ActiveStart, End = Hero->ActiveEnd;
            const float Progress = (Phase-Start)/(End-Start);
            const bool bReturn = Family==0 && Variant==1 && !Hero->Combat.Strike.bReturn;
            const float Limit = Family == 1 ? 1.f : .655f;
            const float Step = GetWorld()->GetDeltaSeconds() / (Hero->SwordCycleDuration * (End-Start));
            const bool bEarly = Progress < (Family == 1 ? .42f : .46f) &&
                (Progress < (Family == 1 ? .12f : .21f) || Progress+Step <= Limit);
            if (Hero->IsSwordSwinging() && (bReturn || bEarly)) return;
            bPose = Hero->IsSwordSwinging() && Progress >= 0.f && Progress <= Limit;
        }
        else if (bReload)
        {
            const float Phase = 1.f-Hero->ReloadRemaining/FMath::Max(.01f,Hero->Combat.ReloadLength);
            if (Hero->IsReloading() && Phase<.495f) return;
            const auto* Clip = FindObjectFast<UStaticMeshComponent>(Hero,TEXT("MagazineProp"));
            bPose = Hero->IsReloading() && Clip && Clip->IsVisible() && Phase < .63f;
        }
        else
        {
            const float Age = GetWorld()->GetTimeSeconds()-Hero->LastFireTime;
            if (Age < .019f) return;
            bPose = Age < .092f && Hero->GetMagazineAmmo()==Hero->GetMagazineCapacity()-1 &&
                Weapon->GetComponentRotation().Pitch>.1;
        }
        if (!bPose || !CheckPortrait(Family))
        {
            if (++PortraitRetry <= 2)
            {
                UE_LOG(LogTemp,Display,TEXT("WEAPON_PORTRAIT RETRY family=%d variant=%d pose=%d"),
                    Family,Variant,bPose);
                Advance(110);
                return;
            }
            Check(false,TEXT("could not frame a live action within the viewport"));
            Finish();
            return;
        }
        if (FScreenshotRequest::IsScreenshotRequested())
        {
            Check(false,TEXT("overlapping weapon screenshot requests"));
            Finish();
            return;
        }
        const FString Path = PortraitFolder / PortraitFile;
        PreviousWrite = IFileManager::Get().GetTimeStamp(*Path);
        PortraitRequestedAt = FPlatformTime::Seconds();
        FScreenshotRequest::RequestScreenshot(Path,false,false);
        Advance(115);
        return;
    }
    if (Stage == 115)
    {
        const FString Path = PortraitFolder / PortraitFile;
        if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*Path)<=0 ||
            IFileManager::Get().GetTimeStamp(*Path)==PreviousWrite)
        {
            if (FPlatformTime::Seconds()-PortraitRequestedAt<3.) return;
            Check(false,TEXT("weapon portrait write failed or reused a stale frame"));
            Finish();
            return;
        }
        UE_LOG(LogTemp,Display,TEXT("WEAPON_PORTRAIT SAVED family=%d variant=%d action=%s file=%s pixels=%.1f"),
            Family,Variant,RogueWeaponPortrait::Action(Family,Variant),*PortraitFile,PortraitPixels);
        PortraitMask |= 1<<Family;
        PortraitRetry = 0;
        if (++PortraitIndex<18) { Advance(110); return; }
        Check(PortraitMask==63,TEXT("live action portrait for every family and variant"));
        if (PortraitMask==63) UE_LOG(LogTemp,Display,TEXT("WEAPON_PORTRAIT COMPLETE saved=18 families=6 actions=18"));
        Finish();
    }
}
