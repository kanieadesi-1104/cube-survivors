#include "RogueliteTitlePortrait.h"
#include "RogueliteOutpost.h"
#include "RogueliteOutpostArt.h"
#include "RogueliteJourney.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Misc/App.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    const FVector PreviewDeck(-1790,-944,617);
}

RogueUI::FTitleLoadout::FTitleLoadout(const FExpeditionProfile& Profile, int32 Selected, bool bFirst)
{
    bResume=bFirst && Profile.Saved.Exists();
    const auto& Setup=bResume ? Profile.Saved.Record.Setup : Profile.Setup;
    Role=bResume ? Setup.Role : FMath::Clamp(Selected,0,1);
    const bool bFixed=bResume && Setup.Challenge==EExpeditionChallenge::FixedBuild;
    Weapon=bFixed ? Role*3 : Setup.Weapon[Role];
    Form=bFixed ? 0 : Setup.Form[Role];
    Skill=bFixed ? 0 : Setup.Skill[Role];
    Outfit=Setup.Outfit[Role];
}

// A lookout in front of the western landing. It only belongs to the title
// shot, never to the walkable camp or to the rebuilt camp in the epilogue.
void Outpost::FBlocks::Lookout()
{
    Layer=TitleDock;
    Place(PreviewDeck);
    for (int32 I=-4;I<=4;++I)
    {
        const double X=I*22.;
        const double Span=194.-FMath::Max(0,FMath::Abs(I)-2)*32.;
        Box({X,0,-7.5},{21.5,Span,15},I%3 ? Oak : Cedar);
        for (int32 S:{-1,1})
        {
            Box({X,S*(Span*.5-7.),-1.},{2.7,3.,2.9},Brass,.25);
            Box({X,S*Span*.5,-13.},{22.,4.,14.},Slate);
        }
    }
    Ring({0,0,.55},68.,5.,1.4,Ink,16);
    Ring({0,0,1.4},66.,2.,1.3,Gold,16,.49);
    Ring({0,0,1.3},51.,1.6,1.1,Teal,16,.36);
    for (int32 I=0;I<4;++I)
    {
        Place(PreviewDeck,I*90);
        Box({61,0,1.6},{11,11,1.3},Gold,.72,{0,45,0});
        Box({61,0,2.4},{6,6,1.1},Ink,0,{0,45,0});
        Box({72,0,1.4},{10,2,1.4},Brass);
        for (int32 S:{-1,1})
            Box({55,S*14.,1.8},{3,8,1.5},Pale,.4,{0,-S*23.,0});
    }
    Place(PreviewDeck);
    Box({0,0,-29},{159,163,26},Ink);
    Box({0,0,-21},{174,166,6},Brass);
    for (int32 S:{-1,1})
    {
        Box({-17,S*62.,-190},{27,27,328},Bark);
        Box({27,S*62.,-87},{156,18,18},Oak,0,{50,0,0});
        Box({-18,S*62.,-53},{34,34,14},Brass);
        Box({-18,S*62.,-76},{34,34,5},Gold,.36);
        Box({-95,S*54.,-14},{11,17,22},Slate);
        Box({-101,S*54.,-14},{3,9,12},Gold,.28);
    }
    // Two inset front strips read against the menu gradient.
    Box({-99.,0,-9},{4,94,13},Ink);
    Box({-101.,0,-9},{2,69,2},Pale,.89);
    Layer=Village;
    Place();
}

void ARogueliteOutpost::ReleasePortrait()
{
    if (IsValid(Portrait)) Portrait->Destroy();
    Portrait=nullptr;
    PortraitKey=INDEX_NONE;
    if (BlockGroups.IsValidIndex(Outpost::TitleDock) && IsValid(BlockGroups[Outpost::TitleDock]))
        BlockGroups[Outpost::TitleDock]->SetVisibility(false);
    for (UPointLightComponent* Lamp : PortraitLights) if (IsValid(Lamp)) Lamp->SetVisibility(false);
}

void ARogueliteOutpost::UpdatePortrait(ARoguelitePlayerController* PC, ACameraActor* Lens, float Step)
{
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!PC || !PC->PlayerCameraManager || !Mode || Mode->IsInCamp() || Mode->IsRunStarted() ||
        bHomecoming || !Lens || !Lens->ActorHasTag(TEXT("SurveyOverlook")))
    {
        if (Portrait) ReleasePortrait();
        return;
    }
    auto* Camera=Lens->GetCameraComponent();
    int32 W=0,H=0;
    PC->GetViewportSize(W,H);
    const double Ratio=H>0 ? double(W)/H : 16./9.;
    const double Fit=FMath::Max(1.,Ratio*9./16.);
    Camera->bOverrideAspectRatioAxisConstraint=true;
    Camera->SetAspectRatioAxisConstraint(EAspectRatioAxisConstraint::AspectRatio_MaintainXFOV);
    Camera->SetFieldOfView(float(FMath::RadiansToDegrees(2.*FMath::Atan(Fit*FMath::Tan(FMath::DegreesToRadians(31.))))));
    const bool bCalm=PC->Controls.Shake<=0.f || PC->Controls.bLowFlash;
    const double U=bCalm?0.:FMath::Sin(Age*.18);
    const double V=bCalm?0.:FMath::Sin(Age*.11);
    Lens->SetActorLocationAndRotation(GetActorLocation()+FVector(-2340+14*V,-985+14*U,795+7*V),
        FRotator(-10.6-.8*V,1.8-1.25*U,0));
    PC->PlayerCameraManager->UpdateCamera(0);
    const auto* J=RogueJourney::Get(this);
    const bool bVisible=PC->Page && PC->Page->bTitle && J && FApp::CanEverRender();
    if (!bVisible)
    {
        if (IsValid(Portrait) && !Portrait->IsHidden())
        {
            Portrait->SetActorHiddenInGame(true);
            BlockGroups[Outpost::TitleDock]->SetVisibility(false);
            for (UPointLightComponent* Lamp : PortraitLights) if (IsValid(Lamp)) Lamp->SetVisibility(false);
        }
        return;
    }
    const RogueUI::FTitleLoadout Look(J->Profile,int32(PC->GetSelectedMenuRole()),PC->Page->Focus==0);
    const FVector Foot=GetActorLocation()+PreviewDeck;
    if (!IsValid(Portrait))
    {
        FActorSpawnParameters Params;
        Params.Owner=this;
        Params.ObjectFlags |= RF_Transient;
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Portrait=GetWorld()->SpawnActor<ARoguelitePlayerCharacter>(Foot+FVector(0,0,90),FRotator::ZeroRotator,Params);
        if (!Portrait) return;
        // Do not touch the actual player or the suspended run's equipment.
        Portrait->Tags.AddUnique(TEXT("SurveyPortrait"));
        Portrait->SetActorEnableCollision(false);
        Portrait->SetActorTickEnabled(false);
        Portrait->GetCapsuleComponent()->SetCanEverAffectNavigation(false);
        Portrait->GetCharacterMovement()->DisableMovement();
        Portrait->GetCharacterMovement()->SetComponentTickEnabled(false);
        Portrait->SetActorLocation(Foot+FVector(0,0,Portrait->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight()+1.5));
        PortraitKey=INDEX_NONE;
        if (PortraitLights.IsEmpty())
        {
            auto AddLight=[&](FVector At,FColor Color,float Power)
            {
                auto* Lamp=NewObject<UPointLightComponent>(this);
                AddInstanceComponent(Lamp);
                Lamp->SetupAttachment(GetRootComponent());
                Lamp->SetMobility(EComponentMobility::Movable);
                Lamp->SetRelativeLocation(PreviewDeck+At);
                Lamp->SetCastShadows(false);
                Lamp->SetIntensityUnits(ELightUnits::Lumens);
                Lamp->SetIntensity(Power);
                Lamp->SetSourceRadius(49);
                Lamp->SetAttenuationRadius(364);
                Lamp->SetLightColor(FLinearColor(Color));
                Lamp->RegisterComponent();
                PortraitLights.Add(Lamp);
            };
            AddLight({-130,94,203},{255,215,161},238);
            AddLight({110,-87,146},{94,220,255},301);
        }
    }
    if (PortraitKey!=Look.Appearance())
    {
        Portrait->SetRole(ERogueliteRole(Look.Role));
        Portrait->ConfigureStartingLoadout(Look.Weapon,Look.Form,Look.Skill,false,Look.Outfit);
        PortraitKey=Look.Appearance();
    }
    if (Portrait->IsHidden()) Portrait->SetActorHiddenInGame(false);
    for (UPointLightComponent* Lamp : PortraitLights) if (IsValid(Lamp) && !Lamp->IsVisible()) Lamp->SetVisibility(true);
    auto* Deck=BlockGroups[Outpost::TitleDock].Get();
    if (!Deck->IsVisible()) Deck->SetVisibility(true);
    const double Facing=Look.Role==1 ? 133. : 147.;
    Portrait->SetActorRotation(FRotator(0,Facing,0));
    Portrait->UpdateFighterVisuals(Step,float(Age));
}
