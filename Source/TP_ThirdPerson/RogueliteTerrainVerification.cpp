#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionArt.h"
#include "RogueliteRegionPlans.h"
#include "Algo/Reverse.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UnrealClient.h"

namespace RogueTerrainSurvey
{
    using R = ERogueliteRoomType;

    static int32 TemplateKey(int32 Floor,const FRogueliteRoom& Room)
    {
        if (Room.Type!=R::Combat && Room.Type!=R::Boss) return INDEX_NONE;
        return 11*(Floor-1)+(Room.Type==R::Boss ? 10 : Room.TemplateIndex+(Room.bElite ? 8 : 0));
    }

    static const TCHAR* Kind(const FRogueliteRoom& Room)
    {
        return Room.Type==R::Boss ? TEXT("guardian") : Room.bElite ? TEXT("elite") : TEXT("ordinary");
    }

    // Route endpoints are on the floor, including a raised quay when present.
    // Two disconnected approaches must never be joined through a neighbouring
    // room. This also catches high projections which silently snap off a deck.
    static bool Connected(UWorld* World,const FRogueliteRoom& Room,const FVector& A,const FVector& B)
    {
        auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        auto Project=[&](const FVector& P,FNavLocation& OnMesh)
        {
            return Nav && Nav->ProjectPointToNavigation(P,OnMesh,FVector(68,68,115)) &&
                FVector::Dist2D(P,OnMesh.Location)<79. && FMath::Abs(P.Z-OnMesh.Location.Z)<45.;
        };
        FNavLocation Start,End;
        if (!Project(A,Start) || !Project(B,End)) return false;
        if (FVector::DistSquared(Start.Location,End.Location)<1.) return true;
        const auto* Route=Nav->FindPathToLocationSynchronously(World,Start.Location,End.Location);
        if (!Route || !Route->IsValid() || Route->IsPartial()) return false;
        for (const FVector& P : Route->PathPoints)
        {
            const FVector Delta=(P-Room.Center).GetAbs();
            if (Delta.X>Room.HalfExtent.X || Delta.Y>Room.HalfExtent.Y) return false;
        }
        return true;
    }

    static FVector Portal(const FRogueliteRoom& Room,const FVector& Out,double Inset)
    {
        return Room.Center+Out*((FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y)-Inset);
    }

    static void RemoveStagedGroup(FRogueliteRoom& Room)
    {
        for (const auto& Enemy : Room.Enemies)
            if (Enemy.IsValid()) Enemy->Destroy();
        Room.Enemies.Reset();
        Room.StagedFrom=INDEX_NONE;
    }
}

bool ARogueliteCampaignVerification::CaptureTerrainRooms()
{
    using namespace RogueTerrainSurvey;
    if (FScreenshotRequest::IsScreenshotRequested()) return false;
    if (TerrainPhotoRoom!=INDEX_NONE)
    {
        auto& Previous=Dungeon->Rooms[TerrainPhotoRoom];
        RemoveStagedGroup(Previous);
        if (Previous.Type==R::Boss) Dungeon->Doors[Previous.DoorIds[0]]->SetSealed(true,true);
        TerrainPhotoRoom=INDEX_NONE;
    }
    for (auto& Room : Dungeon->Rooms)
    {
        const int32 Id=TemplateKey(Floor,Room);
        if (Id==INDEX_NONE || CapturedScenes.Contains(Id)) continue;
        RoomId=Room.Id;
        if (SceneStarted<0)
        {
            const int32 Via=Room.Neighbors[0];
            const FVector Out=(Dungeon->Rooms[Via].Center-Room.Center).GetSafeNormal2D();
            // Look through the same doorway used for first contact. The
            // stationary guards are the actual unvisited-room formation.
            if (Room.Type==R::Combat)
            {
                Place(Portal(Room,Out,-132));
                Room.StagedFrom=Dungeon->FindApproach(Room,Player->GetActorLocation());
                Dungeon->StageFirstWave(Room);
                Check(Room.StagedFrom==Via && !Room.Enemies.IsEmpty(),
                    TEXT("TERRAIN_MEDIA patrol is present on approach"));
            }
            else Dungeon->Doors[Room.DoorIds[0]]->SetSealed(false,true);
            Dungeon->CurrentRoomId=Room.Id;
            Player->SetStatusMessage(FString());
            Place(Portal(Room,Out,198));
            PC->SetViewTarget(Player);
            PC->SetControlRotation(FRotator(-21.,(-Out).Rotation().Yaw,0));
            Player->SetActorRotation((-Out).Rotation());
            SceneStarted=StepAge;
            return false;
        }
        if (!Dungeon->bStarted) Dungeon->TickScenery(GetWorld()->GetDeltaSeconds());
        if (StepAge-SceneStarted<.62f) return false;
        const FVector Eye=PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Player->GetActorLocation();
        const FVector Pivot=Player->GetActorLocation()+FVector(0,0,65);
        int32 Width=0, Height=0;
        PC->GetViewportSize(Width,Height);
        FVector2D Pixel=FVector2D::ZeroVector;
        const bool Clear=FVector::Dist2D(Eye,Pivot)>245 && !GetWorld()->LineTraceTestByChannel(
            Pivot,Eye,ECC_Camera,FCollisionQueryParams(SCENE_QUERY_STAT(TerrainLens),false,Player));
        const bool Framed=PC->ProjectWorldLocationToScreen(Pivot,Pixel) &&
            Pixel.X>.32*Width && Pixel.X<.68*Width && Pixel.Y>.2*Height && Pixel.Y<.78*Height;
        Check(Clear && Framed && Player->GetCharacterMovement()->IsMovingOnGround(),
            FString::Printf(TEXT("TERRAIN_MEDIA kind=%s template=%d player=%.0f,%.0f clear=%d eye=%s"),
                Kind(Room),Room.TemplateIndex,Pixel.X,Pixel.Y,Clear,*Eye.ToCompactString()));
        Shot(*FString::Printf(TEXT("terrain-%s-%d"),Kind(Room),Room.TemplateIndex));
        CapturedScenes.Add(Id);
        TerrainPhotoRoom=Room.Id;
        SceneStarted=-1;
        return false;
    }
    Dungeon->CurrentRoomId=0;
    return true;
}

// A single placement at the origin of the trip, then one continuous capsule
// walk across every bend, step and ramp. No teleporting between waypoints.
bool ARogueliteCampaignVerification::WalkTerrain(const FRogueliteRoom& Room,TConstArrayView<FVector> LocalPath)
{
    if (LocalPath.Num()<2) return false;
    const double Half=Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    auto* Movement=Player->GetCharacterMovement();
    Place(Room.Center+LocalPath[0]+FVector(0,0,Floor==2 && LocalPath[0].Z==0 ? 10 : 0));
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
    if (!Movement->CurrentFloor.IsWalkableFloor()) return false;
    Movement->AdjustFloorHeight();
    for (int32 I=1; I<LocalPath.Num(); ++I)
    {
        const FVector Goal=Room.Center+LocalPath[I];
        int32 Left=10+FMath::CeilToInt(FVector::Dist2D(Goal,Player->GetActorLocation())/4.);
        while (FVector::DistSquared2D(Goal,Player->GetActorLocation())>FMath::Square(9.))
        {
            const FVector Prior=Player->GetActorLocation();
            Movement->Velocity=(Goal-Prior).GetSafeNormal2D()*465.;
            Movement->StartNewPhysics(.025f,0);
            const FVector Here=Player->GetActorLocation();
            if (--Left<0 || !Movement->IsMovingOnGround() || FVector::DistSquared2D(Here,Prior)<.01 ||
                FMath::Abs(Here.X-Room.Center.X)>Room.HalfExtent.X || FMath::Abs(Here.Y-Room.Center.Y)>Room.HalfExtent.Y)
            {
                Movement->StopMovementImmediately();
                return false;
            }
        }
        // The tide bridge rises ten centimetres above the common floor.
        if (FMath::Abs(Player->GetActorLocation().Z-Half-Goal.Z)>17.)
        {
            Movement->StopMovementImmediately();
            return false;
        }
    }
    Movement->StopMovementImmediately();
    return true;
}

bool ARogueliteCampaignVerification::AuditOpening(FRogueliteRoom& Room,int32 Via)
{
    using namespace RogueTerrainSurvey;
    const FVector Out=(Dungeon->Rooms[Via].Center-Room.Center).GetSafeNormal2D();
    const FVector Inside=Portal(Room,Out,154.);
    const auto Approach=RogueRegionArt::CenterTrail(Room,Floor,Inside-Room.Center);
    const bool Walked=WalkTerrain(Room,Approach) && Connected(GetWorld(),Room,Inside,Room.Center);
    const bool Staged=Room.Type==R::Combat;
    const FRogueliteRoom Before=Room;
    // The shortest guardian corridor is 4.8 m long with a sealed door at
    // its midpoint. Stand on this side of the door for the reverse approach.
    const FVector Origin=Staged ? Portal(Room,Out,-132.) : Inside;
    Place(Origin);
    const auto* Capsule=Player->GetCapsuleComponent();
    const bool ClearStart=!GetWorld()->OverlapBlockingTestByChannel(Player->GetActorLocation(),FQuat::Identity,ECC_Pawn,
        FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(),Capsule->GetScaledCapsuleHalfHeight()),
        FCollisionQueryParams(SCENE_QUERY_STAT(TerrainPortalStart),false,Player));
    bool Announced=true;
    if (Staged)
    {
        Room.StagedFrom=Dungeon->FindApproach(Room,Player->GetActorLocation());
        Dungeon->StageFirstWave(Room);
    }
    else
    {
        // Guardian antechambers announce their escort after sealing. Use
        // the real reservation, collision and deployment code. The survey
        // checks geometry, so only the wait between those calls is skipped.
        Dungeon->PrepareWave(Room,1);
        Room.State=ERogueliteRoomState::Sealing;
        Dungeon->DeployRoom(Room);
        Announced=Room.AnnouncedSpawns.Num()==Room.EnemyCount && Room.SpawnAt>GetWorld()->GetTimeSeconds();
        Room.SpawnAt=0;
        if (Announced) Dungeon->DeployRoom(Room);
    }
    const int32 Expected=FMath::Min(Room.EnemyCount,Dungeon->LivingEnemyLimit(Room));
    bool Valid=Walked && Announced && ClearStart && (!Staged || Room.StagedFrom==Via) &&
        Expected>0 && Room.Enemies.Num()==Expected &&
        Room.WaveNumber==1 && Room.EnemyTypes==Before.EnemyTypes;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainFormation),false,Player);
    for (const auto& Weak : Room.Enemies) if (Weak.IsValid()) Query.AddIgnoredActor(Weak.Get());
    TArray<FVector> Occupied;
    int32 Exposed=0;
    for (int32 I=0; I<Room.Enemies.Num(); ++I)
    {
        const auto* Foe=Room.Enemies[I].Get();
        if (!Foe || !Room.EnemyTypes.IsValidIndex(I)) { Valid=false; continue; }
        const FVector Position=Foe->GetActorLocation();
        const FVector Delta=Position-Room.Center;
        const auto Type=Foe->GetEnemyType();
        const bool Correct=Foe->IsAlive() && uint8(Type)==Room.EnemyTypes[I] &&
            (!Staged || (!Foe->IsActorTickEnabled() && !Dungeon->IsEnemyActiveForPlayer(Foe)));
        const bool Spaced=FVector::Dist2D(Position,Origin)>=439. && Dungeon->FindRoom(Position)==Room.Id &&
            !Occupied.ContainsByPredicate([&](const FVector& P){return FVector::DistSquared2D(Position,P)<FMath::Square(139.);});
        Occupied.Add(Position);
        FHitResult Base;
        const bool Grounded=GetWorld()->LineTraceSingleByChannel(Base,Position+FVector(0,0,24),
            FVector(Position.X,Position.Y,Room.Center.Z-36),ECC_Visibility,Query) && Base.ImpactNormal.Z>.7;
        const bool Reachable=Grounded && Connected(GetWorld(),Room,Base.ImpactPoint,Inside);
        const bool Free=!GetWorld()->OverlapBlockingTestByChannel(Position+FVector(0,0,4),FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeCapsule(42,60),Query);
        const FVector Target=Position+FVector(0,0,16);
        const bool Seen=!GetWorld()->LineTraceTestByChannel(Inside+FVector(0,0,124),Target,ECC_Visibility,Query);
        if (Floor==1 && Room.Id==1 && Type==ERogueliteEnemyType::Shooter)
        {
            const FVector Threshold=Portal(Room,Out,96.)+FVector(0,0,96);
            const double Distance=FVector::Dist2D(Threshold,Position);
            const bool ShotClear=!GetWorld()->SweepTestByChannel(Threshold,Position+FVector(0,0,29),FQuat::Identity,
                ECC_Visibility,FCollisionShape::MakeSphere(28.f),Query);
            UE_LOG(LogTemp,Display,TEXT("TERRAIN_ARCHER floor=1 room=1 via=%d slot=%d distance=%.1f sweep28=%d"),
                Via,I,Distance,ShotClear);
        }
        Exposed+=Seen;
        bool FiringLane=Seen;
        // Cover may deliberately hide the patrol at the door. Require a
        // nearby ground-level firing position accessible from that door.
        for (int32 Side=0; !FiringLane && Side<8; ++Side)
        {
            const FVector Offset=FRotator(0,Side*45.,0).Vector()*222.;
            const FVector Point=Position+Offset;
            FHitResult Hit;
            if (!GetWorld()->LineTraceSingleByChannel(Hit,FVector(Point.X,Point.Y,Room.Center.Z+490),
                FVector(Point.X,Point.Y,Room.Center.Z-30),ECC_Visibility,Query) || Hit.ImpactNormal.Z<.7 ||
                Dungeon->FindRoom(Hit.ImpactPoint,75)!=Room.Id || !Connected(GetWorld(),Room,Inside,Hit.ImpactPoint)) continue;
            FiringLane=!GetWorld()->LineTraceTestByChannel(Hit.ImpactPoint+FVector(0,0,124),Target,ECC_Visibility,Query);
        }
        Valid &= Correct && Spaced && Free && Reachable && FiringLane;
        UE_LOG(LogTemp,Display,TEXT("TERRAIN_WAVE floor=%d kind=%s template=%d seed=%d room=%d via=%d slot=%d type=%d name=%s local=%s stationed=%d spaced=%d free=%d path=%d visible=%d fire=%d"),
            Floor,Kind(Room),Room.TemplateIndex,Dungeon->RunSeed,Room.Id,Via,I,int32(Type),*ARogueliteEnemy::SpeciesName(Type),
            *Delta.ToCompactString(),Correct,Spaced,Free,Reachable,Seen,FiringLane);
        Dungeon->LastEnemyPositions.Remove(Room.Enemies[I]);
    }
    if (!Valid)
        UE_LOG(LogTemp,Warning,TEXT("TERRAIN_FAIL floor=%d kind=%s template=%d seed=%d room=%d opening via=%d walked=%d fit=%d approach=%d notice=%d spawned=%d/%d exposed=%d"),
            Floor,Kind(Room),Room.TemplateIndex,Dungeon->RunSeed,Room.Id,Via,Walked,ClearStart,Room.StagedFrom,
            Announced,Room.Enemies.Num(),Expected,Exposed);
    RemoveStagedGroup(Room);
    Room=Before;
    Player->SetStatusMessage(FString());
    return Valid;
}

namespace RogueTerrainSurvey
{
    static bool CheckCover(UWorld* World,const ARoguelitePlayerCharacter* Player,const FRogueliteRoom& Room,
        const RogueRegion::FFeature& Feature)
    {
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainCoverFaces),false,Player);
        const FVector Base=Room.Center+Feature.Base;
        const auto* Capsule=Player->GetCapsuleComponent();
        const float Radius=Capsule->GetScaledCapsuleRadius();
        const float Height=Capsule->GetScaledCapsuleHalfHeight();
        for (const FVector& Axis : {FVector::ForwardVector,FVector::RightVector})
        {
            const double Extent=.5*FVector::DotProduct(Feature.Size,Axis);
            const FVector Low=Base+FVector(0,0,FMath::Min(110.,Feature.Size.Z*.6));
            const FVector High=Base+FVector(0,0,Feature.Size.Z+35.);
            const FVector Arm=Axis*(Extent+15.);
            FHitResult Hit;
            if (!World->LineTraceSingleByChannel(Hit,Low+Arm,Low-Arm,ECC_Visibility,Query) ||
                !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(TEXT("RoomCover")) ||
                FVector::Dist2D(Hit.GetActor()->GetActorLocation(),Base)>1. ||
                World->LineTraceTestByChannel(High+Arm,High-Arm,ECC_Visibility,Query)) return false;
            // A low wall should stop a body even where a high shot and
            // the shoulder camera can pass over its top.
            const FVector Body=Base+FVector(0,0,Height+15);
            FHitResult Block;
            if (!World->SweepSingleByChannel(Block,Body+Axis*(Extent+Radius+18.),Body,FQuat::Identity,
                ECC_Pawn,FCollisionShape::MakeCapsule(Radius,Height),Query) ||
                Block.bStartPenetrating || Block.GetActor()!=Hit.GetActor()) return false;
            FHitResult Lens;
            if (!World->SweepSingleByChannel(Lens,Low+Axis*(Extent+54.),Low,FQuat::Identity,
                ECC_Camera,FCollisionShape::MakeSphere(18.),Query) || Lens.bStartPenetrating) return false;
            // A wide relief can stop the camera a few centimetres in front
            // of its masonry. Verify the nearer face is camera-only.
            const auto* Panel=Lens.GetComponent();
            if (Lens.GetActor()!=Hit.GetActor() && (!Panel || !Panel->ComponentHasTag(TEXT("AreaLandmark")) ||
                Panel->CanEverAffectNavigation() || Panel->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Ignore ||
                Panel->GetCollisionResponseToChannel(ECC_Visibility)!=ECR_Ignore)) return false;
        }
        if (Feature.Type==RogueRegion::EFeature::Furnace)
        {
            const FVector Center=Base+FVector(0,0,Feature.Size.Z+130.);
            const FVector Side=Center+FVector(129,0,0);
            FHitResult Lens;
            if (!World->LineTraceSingleByChannel(Lens,Side,Center,ECC_Camera,Query) ||
                !Lens.GetComponent() || Lens.GetComponent()->GetCollisionObjectType()==ECC_WorldStatic ||
                Lens.GetComponent()->CanEverAffectNavigation() ||
                World->LineTraceTestByChannel(Side,Center,ECC_Pawn,Query) ||
                World->LineTraceTestByChannel(Side,Center,ECC_Visibility,Query)) return false;
        }
        return true;
    }

    static bool CheckRamp(UWorld* World,const ARoguelitePlayerCharacter* Player,const FRogueliteRoom& Room,
        const RogueRegion::FFeature& Feature,int32 Floor,int32 Sign)
    {
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainRampSurface),false,Player);
        const FVector Rim=Room.Center+Feature.Base+FVector(Sign*Feature.Size.X*.5,0,0);
        const FVector Middle=Rim+FVector(Sign*Feature.Ramp*.5,0,Feature.Size.Z*.5);
        FHitResult Hit;
        if (!World->LineTraceSingleByChannel(Hit,Middle+FVector(0,0,90),Middle-FVector(0,0,90),ECC_Visibility,Query) ||
            !Hit.GetActor() || !Hit.GetActor()->ActorHasTag(Floor==1 ? TEXT("RuinRamp") : TEXT("ServiceRamp")) ||
            FMath::Abs(Hit.ImpactPoint.Z-Middle.Z)>3. ||
            Hit.ImpactNormal.Z<Player->GetCharacterMovement()->GetWalkableFloorZ()) return false;
        // AuditCrossings walks the matched inclines in each direction. Also
        // require the actual ramp surface and crest to be on the navmesh.
        const FVector Foot=Rim+FVector(Sign*(Feature.Ramp+50.),0,0);
        const FVector Crest=Rim+FVector(-Sign*62.,0,Feature.Size.Z);
        return Connected(World,Room,Foot,Hit.ImpactPoint) && Connected(World,Room,Hit.ImpactPoint,Crest);
    }

    static TArray<FVector> BridgeRoute(const FRogueliteRoom& Room,int32 Band,int32 Turn)
    {
        const double Width=Room.HalfExtent.X;
        const double Y=Band==0 ? 0. : Band*Room.HalfExtent.Y*.46+60.;
        const double End=Width*.8+94.;
        TArray<FVector> Route;
        Route.Emplace(-End,Y,0);
        if (Room.Type==R::Combat && !Room.bElite && Room.TemplateIndex==2)
        {
            // Both piers run through the central bridge. Reach the other
            // end via the turnouts, fording on opposite sides each way.
            for (int32 S : {-1,1})
            {
                const double Ford=S*Turn*482.;
                Route.Emplace(S*(S<0 ? 960. : 379.),0,10);
                Route.Emplace(S*(S<0 ? 895. : 393.),Ford,0);
                Route.Emplace(S*(S<0 ? 393. : 895.),Ford,0);
                Route.Emplace(S*(S<0 ? 379. : 960.),0,10);
            }
        }
        else if (Band!=0)
        {
            // The side bridges carry walkable quays. Preserve their height
            // in the route so a collapse onto the deck below is detected.
            for (const auto& Feature : RogueRegion::Features(2,Room))
                if (Feature.Ramp>0 && FMath::Abs(Y-Feature.Base.Y)<Feature.Size.Y*.5)
                    Route.Emplace(Feature.Base.X,Y,Feature.Size.Z);
            Route.Sort([](const FVector& A,const FVector& B){return A.X<B.X;});
        }
        else Route.Emplace(0,Y,10);
        Route.Emplace(End,Y,0);
        if (Turn<0) Algo::Reverse(Route);
        return Route;
    }
}

void ARogueliteCampaignVerification::AuditTerrain()
{
    using namespace RogueTerrainSurvey;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(TerrainSites),false,Player);
    for (auto& Room : Dungeon->Rooms)
    {
        const int32 Id=TemplateKey(Floor,Room);
        if (Id==INDEX_NONE || TerrainRooms.Contains(Id)) continue;
        TerrainRooms.Add(Id);
        RoomId=Room.Id;
        UE_LOG(LogTemp,Display,TEXT("TERRAIN_ROOM floor=%d kind=%s template=%d room=%d seed=%d fallback=%d width=%.0f depth=%.0f"),
            Floor,Kind(Room),Room.TemplateIndex,Room.Id,Dungeon->RunSeed,Dungeon->HasUsedFallback(),
            Room.HalfExtent.X*2,Room.HalfExtent.Y*2);
        auto Failure=[&](const TCHAR* Detail,int32 Slot,FVector Point)
        {
            UE_LOG(LogTemp,Warning,TEXT("TERRAIN_FAIL floor=%d kind=%s template=%d room=%d seed=%d check=%s index=%d local=%s pawn=%s"),
                Floor,Kind(Room),Room.TemplateIndex,Room.Id,Dungeon->RunSeed,Detail,Slot,
                *Point.ToCompactString(),*(Player->GetActorLocation()-Room.Center).ToCompactString());
        };

        int32 Reached=0, Openings=0, Solids=0, Tested=0;
        for (int32 I=0; I<Room.SpawnPoints.Num(); ++I)
        {
            const FVector Point=Room.SpawnPoints[I]-FVector(0,0,70);
            const FVector Local=Point-Room.Center;
            auto Path=RogueRegionArt::CenterTrail(Room,Floor,Local);
            FHitResult Ground;
            const bool ClearSite=GetWorld()->LineTraceSingleByChannel(Ground,Point+FVector(0,0,180),
                Point-FVector(0,0,42),ECC_Visibility,Query) && FMath::Abs(Ground.ImpactPoint.Z-Point.Z)<13. &&
                !GetWorld()->OverlapBlockingTestByChannel(Ground.ImpactPoint+FVector(0,0,70),FQuat::Identity,ECC_Pawn,
                    FCollisionShape::MakeCapsule(43,61),Query);
            const bool Nav=ClearSite && Connected(GetWorld(),Room,Ground.ImpactPoint,Room.Center);
            const bool Inbound=Nav && WalkTerrain(Room,Path);
            Algo::Reverse(Path);
            const bool Outbound=Inbound && WalkTerrain(Room,Path);
            if (Outbound) ++Reached;
            else Failure(!ClearSite ? TEXT("spawn-fit") : !Nav ? TEXT("spawn-nav") :
                !Inbound ? TEXT("spawn-in") : TEXT("spawn-out"),I,Local);
        }
        TerrainSpawns+=Reached;
        Check(Reached==4*RogueRegion::SitesPerPocket && Reached==Room.SpawnPoints.Num(),
            FString::Printf(TEXT("TERRAIN ground slots navigated and walked both ways=%d/%d"),Reached,Room.SpawnPoints.Num()));

        for (const auto& Feature : RogueRegion::Features(Floor,Room))
        {
            if (Feature.Ramp>0)
            {
                for (int32 Sign : {-1,1})
                {
                    ++Tested;
                    if (CheckRamp(GetWorld(),Player,Room,Feature,Floor,Sign)) ++Solids;
                    else Failure(TEXT("incline"),Sign,Feature.Base);
                }
            }
            else
            {
                ++Tested;
                if (CheckCover(GetWorld(),Player,Room,Feature)) { ++Solids; ++TerrainCover; }
                else Failure(TEXT("cover"),int32(Feature.Type),Feature.Base);
            }
        }
        Check(Tested>0 && Tested==Solids,FString::Printf(TEXT("TERRAIN ramp surfaces and cover lines=%d/%d"),Solids,Tested));

        if (Floor==2)
        {
            // Step from each end of both banks into the shallows and back.
            // Query the live capsule centre used for foot contacts rather
            // than classifying the nominal floor point from the plan.
            int32 Fords=0;
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            {
                const FVector Wet=Room.Center+FVector(X*Room.HalfExtent.X*.787,Y*Room.HalfExtent.Y*.637,0);
                const FVector Dry=Room.Center+FVector(X*Room.HalfExtent.X*.787,Y*Room.HalfExtent.Y*.77,0);
                const bool Usable=Connected(GetWorld(),Room,Dry,Wet) && SweepLane(Dry,Wet,0) &&
                    RogueRegion::InShallows(Room,Player->GetActorLocation()) && SweepLane(Wet,Dry,0) &&
                    !RogueRegion::InShallows(Room,Player->GetActorLocation());
                if (Usable) ++Fords;
                else Failure(TEXT("wet-bank"),Y,Wet-Room.Center);
            }
            Check(Fords==4,FString::Printf(TEXT("TERRAIN dry to shallow and back=%d/4"),Fords));
            const int32 Side=Room.Type==R::Combat && !Room.bElite && Room.TemplateIndex==3 ? 1 : 0;
            for (int32 Band=-Side; Band<=Side; ++Band)
            {
                bool Deck=true;
                for (int32 Sign : {-1,1})
                {
                    const FVector Point=Room.Center+FVector(Sign*(Room.HalfExtent.X*.8-85.),Band*Room.HalfExtent.Y*.46,0);
                    FHitResult Hit;
                    Deck &= GetWorld()->LineTraceSingleByChannel(Hit,Point+FVector(0,0,120),Point-FVector(0,0,30),
                        ECC_Visibility,Query) && Hit.GetActor() && Hit.GetActor()->ActorHasTag(TEXT("TideBridge")) &&
                        FMath::Abs(Hit.ImpactPoint.Z-Point.Z-10.)<2. && !RogueRegion::InShallows(Room,Point+FVector(0,0,70));
                    const auto Path=BridgeRoute(Room,Band,Sign);
                    bool Pass=WalkTerrain(Room,Path);
                    for (int32 I=1; I<Path.Num(); ++I)
                        Pass &= Connected(GetWorld(),Room,Room.Center+Path[I-1],Room.Center+Path[I]);
                    if (!Pass) Failure(TEXT("bridge-crossing"),Sign,Path[0]);
                    Deck &= Pass;
                }
                if (Deck) ++TerrainBridges;
                Check(Deck,FString::Printf(TEXT("TERRAIN tide bridge lane=%d both banks, crest and dry deck"),Band));
            }
        }

        for (int32 Via : Room.Neighbors) Openings+=AuditOpening(Room,Via);
        TerrainWaves+=Openings;
        Check(Openings>0 && Openings==Room.DoorIds.Num(),
            FString::Printf(TEXT("TERRAIN door-to-centre walks, actual first formations and firing lanes=%d/%d"),
                Openings,Room.DoorIds.Num()));
    }
}

void ARogueliteCampaignVerification::FinishTerrain()
{
    int32 Ordinary=0, Elite=0, Guardians=0;
    for (int32 Id : TerrainRooms)
    {
        if (Id%11<8) ++Ordinary;
        else if (Id%11<10) ++Elite;
        else ++Guardians;
    }
    Check(Ordinary==24 && Elite==6 && Guardians==3 && TerrainBridges==13 &&
        TerrainSpawns==33*4*RogueRegion::SitesPerPocket && TerrainCover>0 && TerrainWaves>=33,
        TEXT("TERRAIN three regions with 33 distinct arenas, 13 tide bridges and four full pockets apiece"));
    if (bRendered) Check(CapturedScenes.Num()==33,
        FString::Printf(TEXT("TERRAIN_MEDIA shoulder views captured=%d/33"),CapturedScenes.Num()));
    UE_LOG(LogTemp,Display,TEXT("TERRAIN_VERIFY COMPLETE failures=%d ordinary=%d elite=%d guardians=%d rooms=%d doors=%d ramps=%d bridges=%d spawns=%d cover=%d first_waves=%d"),
        Failures,Ordinary,Elite,Guardians,TerrainRooms.Num(),TraversedDoors,TraversedSlopes,TerrainBridges,TerrainSpawns,
        TerrainCover,TerrainWaves);
    Finish();
}
