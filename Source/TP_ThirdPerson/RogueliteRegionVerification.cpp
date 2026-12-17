#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"

namespace
{
    FString LayoutKey(const TArray<FRogueliteRoom>& Rooms)
    {
        FString Key;
        for (const auto& Room : Rooms)
        {
            Key += FString::Printf(TEXT("%d@%d,%d:%d:%d:%d:%.0f,%.0f["), Room.Id, Room.Grid.X, Room.Grid.Y,
                int32(Room.Type), Room.bMainRoute, Room.TemplateIndex, Room.HalfExtent.X, Room.HalfExtent.Y);
            Key += FString::Printf(TEXT("e%d-w%d"),Room.EventId,Room.WaveCount);
            for (uint8 Kind : Room.EnemyTypes) Key += FString::Printf(TEXT("/%d"),Kind);
            TArray<int32> Links = Room.Neighbors;
            Links.Sort();
            for (int32 Next : Links) Key += FString::Printf(TEXT("%d,"), Next);
            Key += TEXT("]");
        }
        return Key;
    }

    bool JoinedLoop(const TArray<FRogueliteRoom>& Rooms)
    {
        if (Rooms.Num() < 10 || Rooms.Num() > 12) return false;
        TSet<FIntPoint> Cells;
        TArray<int32> Main, Work{0};
        int32 EdgeEnds = 0, Bosses = 0, Passages = 0, Markets = 0, Elites = 0;
        TSet<int32> Events;
        for (int32 Id = 0; Id < Rooms.Num(); ++Id)
        {
            const auto& R = Rooms[Id];
            if (R.Id != Id || Cells.Contains(R.Grid)) return false;
            Cells.Add(R.Grid);
            TSet<int32> Distinct;
            for (int32 N : R.Neighbors)
            {
                if (!Rooms.IsValidIndex(N) || Distinct.Contains(N) || !Rooms[N].Neighbors.Contains(Id)) return false;
                const FIntPoint Gap = R.Grid - Rooms[N].Grid;
                if (FMath::Abs(Gap.X) + FMath::Abs(Gap.Y) != 1) return false;
                Distinct.Add(N);
            }
            EdgeEnds += Distinct.Num();
            if (R.bMainRoute && R.Type == ERogueliteRoomType::Combat) Main.Add(Id);
            if (R.Type == ERogueliteRoomType::Boss)
            {
                if (R.Neighbors.Num() != 1 || !Rooms[R.Neighbors[0]].bMainRoute) return false;
                ++Bosses;
            }
            if (R.Type == ERogueliteRoomType::Passage)
            {
                if (!R.bMainRoute || R.WaveCount || !R.EnemyTypes.IsEmpty() || R.Neighbors.Num()!=2) return false;
                ++Passages;
            }
            if (R.Type == ERogueliteRoomType::Shop && R.bMainRoute) ++Markets;
            if (R.Type == ERogueliteRoomType::Event && !R.bMainRoute && R.EventId>=0) Events.Add(R.EventId);
            if (R.Type == ERogueliteRoomType::Combat && !R.bMainRoute && R.bElite) ++Elites;
        }
        for (int32 I = 0; I < Work.Num(); ++I)
            for (int32 N : Rooms[Work[I]].Neighbors) Work.AddUnique(N);
        if (Work.Num()!=Rooms.Num() || Main.Num()!=3 || Bosses!=1 || Passages!=Rooms.Num()-10 ||
            Markets!=1 || Elites!=1 || Events.Num()!=2 || EdgeEnds!=2*(Rooms.Num()+1)) return false;
        // Each connected component of optional rooms rejoins two adjacent points
        // on the main trail. The first carries ordinary combat, the second an elite.
        TSet<int32> Visited;
        int32 Loops = 0;
        for (const auto& Start : Rooms)
        {
            if (Start.bMainRoute || Visited.Contains(Start.Id)) continue;
            Work = {Start.Id};
            TSet<int32> Exits;
            int32 Encounters = 0, Stops = 0;
            for (int32 I=0; I<Work.Num(); ++I)
            {
                const auto& Node = Rooms[Work[I]];
                Visited.Add(Node.Id);
                Encounters += Node.Type==ERogueliteRoomType::Combat;
                Stops += Node.Type==ERogueliteRoomType::Event;
                for (int32 N : Node.Neighbors)
                {
                    if (Rooms[N].bMainRoute) Exits.Add(N);
                    else Work.AddUnique(N);
                }
            }
            const auto Pair = Exits.Array();
            if (Encounters!=1 || Stops!=1 || Pair.Num()!=2 || !Rooms[Pair[0]].Neighbors.Contains(Pair[1])) return false;
            ++Loops;
        }
        return Loops==2;
    }

    bool FlankingPaths(UWorld* World, const FRogueliteRoom& Room)
    {
        auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        if (!Nav) return false;
        const auto PathOnSide = [&](FVector A, FVector B, FVector Mid, FVector Side)
        {
            FNavLocation Points[3];
            const FVector Desired[] = {A, Mid, B};
            for (int32 I = 0; I < 3; ++I)
                if (!Nav->ProjectPointToNavigation(Desired[I], Points[I], FVector(150,150,180))) return false;
            for (int32 I = 0; I < 2; ++I)
            {
                auto* Path = Nav->FindPathToLocationSynchronously(World, Points[I].Location, Points[I+1].Location);
                if (!Path || !Path->IsValid() || Path->IsPartial()) return false;
                for (const FVector& P : Path->PathPoints)
                {
                    const FVector D = P - Room.Center;
                    if (FMath::Abs(D.X) >= Room.HalfExtent.X || FMath::Abs(D.Y) >= Room.HalfExtent.Y || FVector::DotProduct(D,Side) < -180) return false;
                }
            }
            return true;
        };
        for (int32 Axis = 0; Axis < 2; ++Axis)
        {
            const FVector Across = Axis ? FVector::RightVector : FVector::ForwardVector;
            const FVector Side = Axis ? FVector::ForwardVector : FVector::RightVector;
            const FVector Reach = Across * (.72 * (Axis ? Room.HalfExtent.Y : Room.HalfExtent.X));
            const FVector A = Room.Center - Reach, B = Room.Center + Reach;
            int32 Sides = 0;
            for (int32 Sign : {-1,1})
                for (double Offset : {.47, .66, .32, .78})
                {
                    const FVector Mid = Room.Center + Side * (Sign * Offset * (Axis ? Room.HalfExtent.X : Room.HalfExtent.Y));
                    if (PathOnSide(A,B,Mid,Side*Sign)) { ++Sides; break; }
                }
            if (Sides == 2) return true;
        }
        return false;
    }
}

void ARogueliteCampaignVerification::AuditSeeds()
{
    int32 Passed = 0, UsedFallback = 0, FallbackPassed = 0;
    TSet<FString> Distinct;
    for (int32 Level=1; Level<=3; ++Level)
    {
        TSet<int32> Shapes, DistrictEvents;
        TArray<uint32> Templates;
        auto TemplateMask = [](const TArray<FRogueliteRoom>& Plan)
        {
            uint32 Mask = 0;
            for (const auto& Room : Plan)
            {
                if (Room.Type == ERogueliteRoomType::Combat)
                    Mask |= 1u << (Room.TemplateIndex+(Room.bElite ? 8 : 0));
                if (Room.Type == ERogueliteRoomType::Event)
                    Mask |= 1u << (10+Room.EventId%3);
            }
            return Mask;
        };
        uint32 Covered = 0;
        for (int32 Seed=0; Seed<100; ++Seed)
        {
            TArray<FRogueliteRoom> A,B;
            bool AF=false, BF=false;
            const bool ValidA = ARogueliteDungeon::PreviewLayout(Seed,A,AF,false,Level);
            const bool ValidB = ARogueliteDungeon::PreviewLayout(Seed,B,BF,false,Level);
            const FString Key = LayoutKey(A);
            const bool OK = ValidA && ValidB && AF==BF && Key==LayoutKey(B) && JoinedLoop(A);
            if (!OK) UE_LOG(LogTemp,Warning,TEXT("REGION_V7 sampled_seed=%d floor=%d invalid layout=%s"),Seed,Level,*Key);
            Passed += OK; UsedFallback += AF; Distinct.Add(Key);
            for (const auto& Room : A)
            {
                if (Room.Type == ERogueliteRoomType::Combat)
                    Shapes.Add(FMath::Sign(int32(Room.HalfExtent.X-Room.HalfExtent.Y)));
                if (Room.Type == ERogueliteRoomType::Event) DistrictEvents.Add(Room.EventId);
            }
            Templates.Add(TemplateMask(A));
            bool Forced = false;
            FallbackPassed += ARogueliteDungeon::PreviewLayout(Seed,B,Forced,true,Level) && Forced && JoinedLoop(B);
            if (Seed==0)
            {
                Surveys.Add(FIntVector(Seed,Level,1));
                Covered = TemplateMask(B);
            }
        }
        // Choose a small live sample which, including the fixed fallback, spans
        // all eight ordinary rooms and both elite arenas in this region.
        while (Covered != 0x1fffu)
        {
            int32 Picked = INDEX_NONE, Best = 0;
            for (int32 Seed=0; Seed<Templates.Num(); ++Seed)
            {
                const int32 Count = FPlatformMath::CountBits(Templates[Seed] & ~Covered);
                if (Count > Best) { Best = Count; Picked = Seed; }
            }
            if (Picked == INDEX_NONE) break;
            Covered |= Templates[Picked];
            Surveys.Add(FIntVector(Picked,Level,0));
        }
        Check(Shapes.Num()==3 && DistrictEvents.Num()==3 && Covered==0x1fffu,
            FString::Printf(TEXT("REGION_V7 level=%d square/wide/deep footprints, three events and ten distinct arenas"),Level));
    }
    Check(Passed==300 && FallbackPassed==300 && Distinct.Num()>1,
        FString::Printf(TEXT("REGION_V7 seeds=100 levels=3 deterministic_loops=%d distinct=%d fallback_uses=%d forced_loops=%d"),Passed,Distinct.Num(),UsedFallback,FallbackPassed));
}

void ARogueliteCampaignVerification::NextSurvey()
{
    RoomId = 0;
    Place(FVector::ZeroVector);
    if (Surveys.IsEmpty())
    {
        Check(TraversedTemplates.Num()==30 && TraversedDoors>0 && TraversedSlopes>0,
            FString::Printf(TEXT("REGION_V7 live maps ordinary_and_elite=%d links=%d slopes=%d"),
                TraversedTemplates.Num(),TraversedDoors,TraversedSlopes));
        if (bEventAudit)
        {
            Check(SurveyedEvents.Num()==9 && Stations==3,TEXT("all nine event spaces and all station tiers exercised"));
            UE_LOG(LogTemp,Display,TEXT("EVENT_VERIFY COMPLETE cases=%d failures=%d events=%d stations=%d"),
                Cases,Failures,SurveyedEvents.Num(),Stations);
            Finish();
            return;
        }
        Dungeon->Generate(Mode,OriginalSeed);
        Dungeon->StartRun();
        Next(EStep::Floor);
        return;
    }
    const FIntVector Choice = Surveys[0];
    Surveys.RemoveAt(0);
    Dungeon->DestroyFloor();
    Floor = Dungeon->FloorNumber = Choice.Y;
    Dungeon->RunSeed = Choice.X;
    Dungeon->bForgeEligible = true;
    Dungeon->GenerateFloor(Choice.Z != 0);
    Check(Dungeon->ValidateLayout() && Dungeon->HasUsedFallback()==(Choice.Z != 0),
        FString::Printf(TEXT("REGION_V7 built live survey seed=%d level=%d fallback=%d"),Choice.X,Choice.Y,Choice.Z));
    Next(EStep::Survey);
}

bool ARogueliteCampaignVerification::SweepLane(FVector Start, FVector End, float Rise)
{
    // Exercise the possessed character's actual walking solver including floor
    // detection, step-up, slope limits and capsule collisions at fixed 40 Hz.
    auto* Movement = Player->GetCharacterMovement();
    Place(Start);
    Movement->SetMovementMode(MOVE_Walking);
    Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
    if (!Movement->CurrentFloor.IsWalkableFloor()) return false;
    Movement->AdjustFloorHeight();
    const FVector Axis = (End-Start).GetSafeNormal2D();
    const float Ground = Player->GetActorLocation().Z;
    const int32 Limit = 8 + FMath::CeilToInt(FVector::Dist2D(Start,End)/4.);
    for (int32 I=0; I<Limit; ++I)
    {
        const FVector Prior = Player->GetActorLocation();
        Movement->Velocity = Axis*465.;
        Movement->StartNewPhysics(.025f,0);
        const FVector Position = Player->GetActorLocation();
        if (!Movement->IsMovingOnGround() || FVector::DotProduct(Position-Prior,Axis)<.1) return false;
        if (FVector::DotProduct(End-Position,Axis)<=5.)
        {
            Movement->StopMovementImmediately();
            return FVector::Dist2D(Position,End)<26. && FMath::Abs(Position.Z-Ground-Rise)<14.;
        }
    }
    return false;
}

void ARogueliteCampaignVerification::AuditCrossings()
{
    int32 Links = 0, Slopes = 0, Wanted = 0;
    const auto& Rooms = Dungeon->GetRooms();
    for (auto& Door : Dungeon->GetDoors())
    {
        const auto& A = Rooms[Door->RoomA];
        const auto& B = Rooms[Door->RoomB];
        const FVector Dir = (B.Center-A.Center).GetSafeNormal2D();
        const bool AlongX = FMath::Abs(Dir.X)>.5;
        const FVector Entry = A.Center + Dir*((AlongX ? A.HalfExtent.X : A.HalfExtent.Y)-85);
        const FVector Exit = B.Center - Dir*((AlongX ? B.HalfExtent.X : B.HalfExtent.Y)-85);
        const bool Locked = Door->IsSealed();
        if (Locked) Door->SetSealed(false,true);
        if (SweepLane(Entry,Exit,0)) ++Links;
        else UE_LOG(LogTemp,Warning,TEXT("REGION_V7 blocked crossing seed=%d floor=%d a=%d b=%d at=%s"),
            Dungeon->RunSeed,Floor,A.Id,B.Id,*Player->GetActorLocation().ToCompactString());
        if (Locked) Door->SetSealed(true,true);
    }
    for (const auto& Room : Rooms)
    {
        if (Room.Type!=ERogueliteRoomType::Combat) continue;
        TraversedTemplates.Add(10*(Floor-1)+Room.TemplateIndex+(Room.bElite ? 8 : 0));
        for (const auto& Shape : RogueRegion::Features(Floor,Room))
        {
            if (Shape.Ramp<=0) continue;
            for (int32 Sign : {-1,1})
            {
                ++Wanted;
                bool Climbed = false;
                for (double Offset : {0., .24, -.24})
                {
                    const FVector Boundary = Room.Center+Shape.Base+FVector(Sign*Shape.Size.X*.5,Offset*Shape.Size.Y,0);
                    const FVector Start = Boundary+FVector(Sign*(Shape.Ramp+50),0,Floor==2 ? 10 : 0);
                    const FVector End = Boundary-FVector(Sign*60,0,0);
                    if (SweepLane(Start,End,Shape.Size.Z)) { Climbed=true; break; }
                }
                if (Climbed) ++Slopes;
                else UE_LOG(LogTemp,Warning,TEXT("REGION_V7 blocked climb seed=%d floor=%d room=%d template=%d side=%d at=%s"),
                    Dungeon->RunSeed,Floor,Room.Id,Room.TemplateIndex,Sign,*Player->GetActorLocation().ToCompactString());
            }
        }
    }
    Check(Links==Dungeon->GetDoors().Num() && Slopes==Wanted,
        FString::Printf(TEXT("REGION_V7 movement solver seed=%d links=%d/%d slopes=%d/%d"),
            Dungeon->RunSeed,Links,Dungeon->GetDoors().Num(),Slopes,Wanted));
    TraversedDoors += Links;
    TraversedSlopes += Slopes;
}

void ARogueliteCampaignVerification::AuditFloor()
{
    const auto& Rooms = Dungeon->GetRooms();
    Check(JoinedLoop(Rooms),TEXT("REGION_V7 both optional combat and event loops rejoin the main trail"));
    int32 Count = 0, Good = 0, LockedBoss = 0, OpenConnections = 0;
    for (const auto& Room : Rooms)
        if (Room.Type == ERogueliteRoomType::Combat)
        {
            ++Count;
            if (FlankingPaths(GetWorld(), Room)) ++Good;
            else UE_LOG(LogTemp, Warning, TEXT("REGION_V7 missing two navmesh approaches floor=%d room=%d"),Floor,Room.Id);
        }
    Check(Count > 0 && Count == Good, FString::Printf(TEXT("REGION_V7 two separated navigable flanks rejoin inside %d/%d combat rooms"),Good,Count));
    for (ARogueliteRoomDoor* Door : Dungeon->GetDoors())
    {
        const auto& A = Rooms[Door->RoomA];
        const auto& B = Rooms[Door->RoomB];
        const bool Boss = A.Type == ERogueliteRoomType::Boss || B.Type == ERogueliteRoomType::Boss;
        const FVector Axis = (B.Center - A.Center).GetSafeNormal2D();
        const FVector Center = Door->Ground + FVector(0,0,86);
        FHitResult Hit;
        const bool Blocked = GetWorld()->SweepSingleByChannel(Hit,Center-Axis*110,Center+Axis*110,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeCapsule(32,70),FCollisionQueryParams(SCENE_QUERY_STAT(RegionDoor),false,Player));
        if (Boss) LockedBoss += Blocked && Hit.GetActor() == Door && Door->IsSealed();
        else OpenConnections += !Blocked && Door->IsOpen();
    }
    Check(LockedBoss == 1 && OpenConnections + LockedBoss == Dungeon->GetDoors().Num(),
        FString::Printf(TEXT("REGION_V7 physical pawn gate sweeps closed_boss=%d clear_connections=%d"),LockedBoss,OpenConnections));
    const FName Feature = Floor==1 ? TEXT("RuinTerrace") : Floor==2 ? TEXT("TideParapet") : TEXT("ForgeFurnace");
    TArray<AActor*> Solids;
    UGameplayStatics::GetAllActorsWithTag(this, Feature, Solids);
    int32 HitFeature = 0;
    for (AActor* A : Solids)
    {
        FVector Center, Extent;
        A->GetActorBounds(true,Center,Extent);
        FHitResult Hit;
        if (Extent.Z > 0 && A->ActorLineTraceSingle(Hit,Center+FVector(0,0,Extent.Z+15), Center-FVector(0,0,Extent.Z+15),ECC_Visibility,FCollisionQueryParams::DefaultQueryParam)) ++HitFeature;
    }
    Check(HitFeature > 0, FString::Printf(TEXT("REGION_V7 terrain collision %s physical=%d"),*Feature.ToString(),HitFeature));
    int32 Landmarks = 0, MainMarkers = 0, SideMarkers = 0;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Instances(*It);
        for (const auto* Mesh : Instances)
        {
            if (Mesh->ComponentHasTag(TEXT("AreaLandmark"))) Landmarks += Mesh->GetInstanceCount();
            if (Mesh->ComponentHasTag(TEXT("MainTrailMarker"))) MainMarkers += Mesh->GetInstanceCount();
            if (Mesh->ComponentHasTag(TEXT("SideTrailMarker"))) SideMarkers += Mesh->GetInstanceCount();
        }
    }
    Check(Landmarks && MainMarkers && SideMarkers,FString::Printf(TEXT("REGION_V7 live instances landmark=%d main=%d side=%d"),Landmarks,MainMarkers,SideMarkers));
}

bool ARogueliteCampaignVerification::SetInspectionCamera(FVector Eye, FVector Target, float FieldOfView)
{
    if (!InspectionCamera.IsValid())
        InspectionCamera = GetWorld()->SpawnActor<ACameraActor>();
    if (!InspectionCamera.IsValid()) return false;
    InspectionCamera->SetActorLocationAndRotation(Eye, (Target-Eye).Rotation());
    InspectionCamera->GetCameraComponent()->SetFieldOfView(FieldOfView);
    PC->SetViewTarget(InspectionCamera.Get());
    return true;
}
void ARogueliteCampaignVerification::EndInspectionCamera()
{
    if (!InspectionCamera.IsValid()) return;
    PC->SetViewTarget(Player);
    InspectionCamera->Destroy();
    InspectionCamera.Reset();
}

void ARogueliteCampaignVerification::CaptureFloor(const FRogueliteRoom& Room)
{
    const FVector Entry = (Dungeon->GetRooms()[Room.Neighbors[0]].Center-Room.Center).GetSafeNormal2D();
    const FVector Right(-Entry.Y,Entry.X,0);
    const double Width = FMath::Abs(Entry.X) > .5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
    const bool Wide = PhotoStart < 0;
    const FVector Eye = Wide
        ? Room.Center + Entry*(Width*.93) - Right*(Width*.62) + FVector(0,0,Width*1.38)
        : Room.Center + Entry*(Width*.8) + Right*(Width*.38) + FVector(0,0,1120);
    if (!SetInspectionCamera(Eye, Room.Center - Entry*(Wide ? 0. : 230.) + FVector(0,0,Wide ? 50 : 180), Wide ? 84 : 78)) return;
    if (PhotoStart == 0 && StepAge > 1.25)
    {
        Shot(TEXT("region-landmark"));
        PhotoStart = StepAge;
        bOverviewTaken = false;
    }
    else if (PhotoStart > 0 && StepAge > PhotoStart+.2f) PhotoStart = -StepAge;
    else if (Wide && !bOverviewTaken && StepAge > .5f-PhotoStart)
    {
        Shot(TEXT("region-routes"));
        bOverviewTaken = true;
    }
    else if (Wide && bOverviewTaken && StepAge > .75f-PhotoStart)
    {
        CapturedFloors.Add(Floor);
        PhotoStart = 0;
    }
}

bool ARogueliteCampaignVerification::ObserveAir(const FRogueliteRoom& Room, const TArray<ARogueliteEnemy*>& Alive)
{
    ARogueliteEnemy* Flier = nullptr;
    for (ARogueliteEnemy* Enemy : Alive)
        if (Enemy->IsAirborneFoe()) { Flier = Enemy; break; }
    if (!Flier) return false;
    const int32 Kind = int32(Flier->GetEnemyType());
    if (bRendered && !CapturedFliers.Contains(Kind))
    {
        const float Now = GetWorld()->GetTimeSeconds();
        if (PhotoTarget != Flier)
        {
            PhotoTarget = Flier; PhotoStart = Now; bOverviewTaken = false;
            PC->SetViewTarget(Player);
        }
        const FVector Body = Flier->GetActorLocation();
        if (Now - PhotoStart < .85f)
        {
            PC->SetControlRotation(FRotator(-12, (Body-Player->GetActorLocation()).Rotation().Yaw, 0));
            if (Now-PhotoStart >= .45f && !bOverviewTaken)
            {
                Shot(TEXT("player-view-air"));
                bOverviewTaken = true;
            }
            return true;
        }
        const FVector Toward = (Player->GetActorLocation()-Body).GetSafeNormal2D();
        // Pick an unobstructed view towards the player's side of the wings, above the ground marker.
        for (double Angle : {30., -30., 72., -72., 160.})
        {
            const FVector Eye = Body + Toward.RotateAngleAxis(Angle,FVector::UpVector)*420 + FVector(0,0,125);
            FHitResult Hit;
            FCollisionQueryParams Q(SCENE_QUERY_STAT(RegionPortrait),false,Flier);
            if (!GetWorld()->LineTraceSingleByChannel(Hit,Body,Eye,ECC_Visibility,Q))
            {
                SetInspectionCamera(Eye,Body-FVector(0,0,22),50);
                break;
            }
        }
        if (Now - PhotoStart < 1.40 || (Body.Z < 120 && Now - PhotoStart < 3.25)) return true;
        Shot(Flier->GetEnemyType()==ERogueliteEnemyType::WindAlpha ? TEXT("wind-alpha") :
            Flier->GetEnemyType()==ERogueliteEnemyType::WindDiver ? TEXT("wind-diver") : TEXT("hover-archer"));
        CapturedFliers.Add(Kind);
        Delay = StepAge + .2f;
        PhotoTarget.Reset(); PhotoStart = 0;
        return true;
    }
    EndInspectionCamera();
    if (Room.WaveNumber != Room.WaveCount || bSoleAirObserved) return false;
    for (auto* Enemy : Alive)
        if (Enemy != Flier) Enemy->ReceiveDamage(Enemy->GetMaxHealth()+100.f,Player);
    // A capped final wave can still have an announced reinforcement, and a freshly
    // spawned enemy rejects damage during its protection window. Start the debounce
    // observation only once the flier really is the last enemy in the full roster.
    if (Room.PendingEnemies != 0 || Dungeon->GetAliveEnemyCount(Room.Id) != 1)
    {
        SoleAirSince = -1;
        return true;
    }
    if (SoleAirSince < 0) SoleAirSince = StepAge;
    if (StepAge-SoleAirSince < 1.05) return true;
    bool Sealed = true;
    for (int32 Id : Room.DoorIds) Sealed &= Dungeon->GetDoors()[Id]->IsSealed();
    Check(Sealed && Dungeon->GetAliveEnemyCount(Room.Id)==1 && !Room.bRewardGranted && !Room.RewardChest.IsValid()
        && Dungeon->IsEnemyActiveForPlayer(Flier), TEXT("REGION_V7 single remaining airborne enemy holds every gate past room-clear debounce; no chest"));
    bSoleAirObserved = true;
    return false;
}






