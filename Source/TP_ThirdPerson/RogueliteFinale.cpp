#include "RogueliteFinale.h"
#include "RogueliteJourney.h"
#include "RogueliteOutpost.h"
#include "RogueliteOutpostArt.h"
#include "RoguelitePresentation.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

ARogueliteFinale::ARogueliteFinale()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stage")));
    Pieces=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("MovingPieces"));
    Pieces->SetupAttachment(GetRootComponent());
    Pieces->SetMobility(EComponentMobility::Movable);
    Pieces->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Pieces->SetGenerateOverlapEvents(false);
    Pieces->SetCanEverAffectNavigation(false);
    Pieces->SetVisibleInRayTracing(false);
    Pieces->SetReceivesDecals(false);
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bTickEvenWhenPaused=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
}

bool ARogueliteFinale::Present(ARoguelitePlayerController& PC,bool bVictory)
{
    auto* World=PC.GetWorld();
    auto* Hero=Cast<ARoguelitePlayerCharacter>(PC.GetPawn());
    const auto* Journey=RogueJourney::Get(&PC);
    if (!World || !PC.IsLocalController() || !Hero || !Journey || !PC.PlayerCameraManager) return false;
    const auto& Record=Journey->Active;
    if (!Record.Id.IsValid() || Record.Outcome.IsEmpty() || (bVictory && Record.Floor!=4)) return false;
    const FVector Facing=Journey->LastImpactDirection.IsNearlyZero()?
        FVector(FRotator(0,PC.GetControlRotation().Yaw,0).Vector()) : Journey->LastImpactDirection;
    const FVector StageAt=bVictory ? ARogueliteCamp::Origin()+FVector(0,0,4400) : Hero->GetActorLocation();
    auto* Stage=World->SpawnActor<ARogueliteFinale>(StageAt,bVictory?FRotator::ZeroRotator:Facing.Rotation());
    if (!Stage) return false;
    if (Stage->Begin(PC,*Hero,bVictory)) return true;
    Stage->Destroy();
    return false;
}

bool ARogueliteFinale::Begin(ARoguelitePlayerController& PC,ARoguelitePlayerCharacter& Hero,bool bVictory)
{
    UStaticMesh* Block=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    auto* Ink=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel"));
    if (!Block || !Ink) return false;
    Pieces->SetStaticMesh(Block);
    Pieces->SetNumCustomDataFloats(6);
    Pieces->SetMaterial(0,Ink);
    Lens=GetWorld()->SpawnActor<ACameraActor>(GetActorLocation(),GetActorRotation());
    if (!Lens) return false;
    Lens->GetCameraComponent()->bConstrainAspectRatio=false;
    bWon=bVictory;
    Viewer=&PC;
    Traveller=&Hero;
    Rest=Hero.GetActorTransform();
    Duration=bWon?12.6f:3.12f;
    if (bWon)
    {
        const FTransform Plinth=GetActorTransform();
        Landing=GetWorld()->SpawnActorDeferred<ARogueliteOutpost>(ARogueliteOutpost::StaticClass(),Plinth);
        if (!Landing) return false;
        Landing->bHomecoming=true;
        Landing->FinishSpawning(Plinth);
    }
    else
    {
        // Look over the downed shoulder along the last attack. Select the
        // clearest side before cutting so a pillar cannot swallow the shot.
        const FVector From=Hero.GetActorLocation()+FVector(0,0,24);
        FCollisionQueryParams Check(SCENE_QUERY_STAT(RescueCamera),false,&Hero);
        double Best=-1;
        for (double A:{-22.,22.,-47.,47.,-83.,83.,128.,-128.,180.})
        {
            const FVector Ray=FRotator(0,A,0).RotateVector({-414,0,167});
            FVector Eye=GetActorTransform().TransformPosition(Ray);
            FHitResult Hit;
            if (GetWorld()->SweepSingleByChannel(Hit,From,Eye,FQuat::Identity,ECC_Camera,
                FCollisionShape::MakeSphere(19),Check)) Eye=Hit.Location;
            const double Score=FVector::Distance(From,Eye)-FMath::Abs(A)*.72;
            if (Score>Best) { Best=Score; RescueEye=GetActorTransform().InverseTransformPosition(Eye); }
            if (Score>404) break;
        }
        if (Best<32) RescueEye={-12,-10,384};
        bWasCollidable=Hero.GetActorEnableCollision();
        Hero.SetActorEnableCollision(false);
    }
    Captions=MakeShared<FExpeditionPage>();
    Captions->bDanger=!bWon;
    Captions->Kicker=bWon?TEXT("终章    /    把世界留给活着的人"):TEXT("救援队    /    正在撤离");
    const auto* Journey=RogueJourney::Get(this);
    Captions->Title=RogueProfile::Region(Journey->Active.Floor)+TEXT("     ·     ")+RogueProfile::Duration(Journey->Active.Seconds);
    Captions->Notes=FString::Printf(TEXT("本次勘测  +%d      击败  %d"),Journey->Active.Earned,Journey->Active.Kills);
    Captions->Add(TEXT("跳过"));
    auto Weak=TWeakObjectPtr<ARogueliteFinale>(this);
    Captions->Cancel=[Weak](){ if (Weak.IsValid()) Weak->Finish(true); };
    Captions->Accept=[Weak](int32){ if (Weak.IsValid()) Weak->Finish(true); };
    PC.ShowPage(Captions,ERogueliteMenuScreen::Cinematic);
    Before=PC.GetViewTarget();
    PC.SetViewTarget(Lens);
    LastTime=GetWorld()->GetRealTimeSeconds();
    Frame(0,0);
    UE_LOG(LogTemp,Display,TEXT("SURVEY_SCENE begin win=%d duration=%.2f"),bWon,Duration);
    return true;
}

void ARogueliteFinale::EndPlay(const EEndPlayReason::Type Reason)
{
    if (IsValid(Landing)) Landing->Destroy();
    if (IsValid(Lens)) Lens->Destroy();
    Captions.Reset();
    Super::EndPlay(Reason);
}

void ARogueliteFinale::Finish(bool bSkipped)
{
    if (bDismissing) return;
    bDismissing=true;
    if (!bWon && Traveller.IsValid())
    {
        Traveller->SetActorTransform(Rest,false,nullptr,ETeleportType::TeleportPhysics);
        Traveller->SetActorEnableCollision(bWasCollidable);
    }
    if (Viewer.IsValid())
    {
        auto* PC=Viewer.Get();
        if (PC->GetViewTarget()==Lens)
        {
            PC->SetViewTarget(Before.IsValid()?Before.Get():PC->GetPawn());
            if (PC->PlayerCameraManager)
            {
                PC->PlayerCameraManager->SetGameCameraCutThisFrame();
                PC->PlayerCameraManager->UpdateCamera(0);
            }
        }
        if (PC->Page==Captions) PC->ShowRunResult();
    }
    UE_LOG(LogTemp,Display,TEXT("SURVEY_SCENE end win=%d skipped=%d seconds=%.2f"),bWon,bSkipped,Age);
    Destroy();
}

void ARogueliteFinale::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bDismissing || !Captions) return;
    if (!Traveller.IsValid() || !Viewer.IsValid() || Viewer->Page!=Captions || !IsValid(Lens))
    { Finish(true); return; }
    const double Now=GetWorld()->GetRealTimeSeconds();
    const float Step=FMath::Clamp(float(Now-LastTime),0.f,.11f);
    LastTime=Now;
    Age+=Step;
    if (Age>=Duration) { Finish(false); return; }
    Frame(Age,Step);
}

void ARogueliteFinale::Camera(FVector Eye,FVector Look,float Field,bool bCut)
{
    const FVector A=GetActorTransform().TransformPosition(Eye);
    const FVector B=GetActorTransform().TransformPosition(Look);
    Lens->SetActorLocationAndRotation(A,(B-A).Rotation());
    Lens->GetCameraComponent()->SetFieldOfView(Field);
    if (auto* Manager=Viewer->PlayerCameraManager.Get())
    {
        if (bCut || LastFrame<0) Manager->SetGameCameraCutThisFrame();
        Manager->UpdateCamera(0);
    }
}

void ARogueliteFinale::Cue(float When,FName Name,float Gain)
{
    if (LastFrame<When && Age>=When) ARoguelitePresentation::Sound(GetWorld(),Name,FVector::ZeroVector,Gain);
}

void ARogueliteFinale::Frame(float Time,float Step)
{
    const auto* Session=RogueJourney::Get(this);
    if (!Session) { Finish(true); return; }
    Outpost::FBlocks Art(Session->Profile);
    Captions->SceneProgress=Time/Duration;
    Captions->Curtain=FMath::SmoothStep(Duration-.38f,Duration,Time);
    if (!bWon) Rescue(Art,Time,Step);
    else
    {
        // The cut on the stamp is masked by a dip, not a white flash.
        Captions->Curtain=FMath::Max(Captions->Curtain,1.f-FMath::SmoothStep(.02f,.32f,FMath::Abs(Time-7.75f)));
        if (Time<7.75f) Reconnect(Art,Time);
        else Table(Art,Time-7.75f);
    }
    auto& Batch=Art.Batches[Outpost::Village];
    const int32 Count=Batch.Transforms.Num();
    if (Count!=Pieces->GetInstanceCount())
    {
        Pieces->ClearInstances();
        Pieces->AddInstances(Batch.Transforms,false,false,false);
    }
    else if (Count) Pieces->BatchUpdateInstancesTransforms(0,Batch.Transforms,false,false,true);
    if (Count)
    {
        Pieces->SetCustomData(0,Count-1,Batch.Paint,false);
        Pieces->MarkRenderInstancesDirty();
    }
    LastFrame=Time;
}

void ARogueliteFinale::Rescue(Outpost::FBlocks& Art,float Time,float Step)
{
    using namespace Outpost;
    const float Fall=FMath::SmoothStep(.25f,.95f,Time);
    const float Lower=FMath::SmoothStep(.47f,1.18f,Time);
    const float Tension=FMath::SmoothStep(1.19f,1.56f,Time);
    const float Lift=FMath::SmoothStep(1.52f,3.54f,Time);
    const FVector Carry(-22*Lift,14*Lift,537*Lift);
    auto* Hero=Traveller.Get();
    if (Time>.25f) Hero->UpdateFighterVisuals(Step);
    Hero->SetActorLocation(Rest.GetLocation()+GetActorRotation().RotateVector(Carry),false,nullptr,ETeleportType::TeleportPhysics);
    const double Slack=(1.-Tension)*FMath::Sin(Time*8.7)*14.;
    // Clip into two shoulder loops on the moving torso. The harness stays
    // outside the scarf even if the killing blow came from behind.
    const auto Torso=Hero->BodyMesh->GetComponentTransform();
    const auto Clip=[&](double Side,double Z)
    {
        const double Back=Hero->GetRole()==ERogueliteRole::Gunner?-29.:-34.;
        return GetActorTransform().InverseTransformPosition(
            Torso.TransformPositionNoScale({Back,Side*18.,Z}));
    };
    const FVector Hub=Clip(0.,20.)+FVector(0,Slack,102+647*(1-Lower)+23*Tension);
    const FVector Hook(-89.,92.,1160.);
    Art.Beam(Hub,Hook,6.5,Brass,.63);
    for (int32 I=0;I<8;++I)
    {
        const FVector Stripe=FMath::Lerp(Hub,Hook,(I+1)*.069);
        Art.Box(Stripe,{8,9,10},Ink,.12);
    }
    Art.Box(Hub,{23,24,23},Bark);
    Art.Box(Hub,{25,26,8},Gold,1.3);
    for (double Y:{-1.,1.})
    {
        const FVector Anchor=Clip(Y,20.);
        const FVector Cleat=Anchor+FVector(0,Slack*.33,614*(1-Lower));
        const FVector Guide=FMath::Lerp(Hub,Cleat,.69)+FVector(0,0,-11*(1-Tension));
        Art.Beam(Hub,Guide,4.1,Gold,.59);
        Art.Beam(Guide,Cleat,4.1,Gold,.59);
        Art.Beam(Clip(Y,-17.),Anchor,7.,Bark,.08);
        Art.Beam(Anchor,GetActorTransform().InverseTransformPosition(
            Torso.TransformPositionNoScale({0,Y*18.,34})),6.,Brass,.1);
        Art.Box(Cleat,{12,13,12},Brass,.38);
        Art.Box(Cleat+FVector(0,0,5),{10,9,6},Pale,.75);
    }
    if (Time>.82f) Captions->Subtitle=TEXT("向导  ·  抓紧绳索，跟着灯回家！");
    else
    {
        const auto* Journey=RogueJourney::Get(this);
        Captions->Subtitle=Journey->LastImpactDirection.IsNearlyZero()?TEXT("队伍失去联络"):
            Journey->ThreatLabel+TEXT("   /   ")+Journey->LastAttack;
    }
    Cue(.75f,TEXT("Guide"),.76f);
    Cue(1.15f,TEXT("ReloadDone"),.84f);
    Cue(1.73f,TEXT("GuardRestore"),.66f);
    const bool Motion=!Viewer->Controls.bLowFlash && Viewer->Controls.Shake>0;
    const FVector Eye=RescueEye*(Motion?1.-.045*Fall:1.);
    const FVector Focus(40*(1-Fall),0,7-3*Fall+Carry.Z*.87);
    Camera(Eye,Focus,Motion?64-4*Fall+11*Lift:67);
}
