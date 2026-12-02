#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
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
            TArray<int32> Links = Room.Neighbors;
            Links.Sort();
            for (int32 Next : Links) Key += FString::Printf(TEXT("%d,"), Next);
            Key += TEXT("]");
        }
        return Key;
    }

    bool JoinedLoop(const TArray<FRogueliteRoom>& Rooms)
    {
        if (Rooms.Num() < 7 || Rooms.Num() > 9) return false;
        TSet<FIntPoint> Cells;
        TArray<int32> Main, Work{0};
        int32 EdgeEnds = 0, Bosses = 0, Passages = 0;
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
                if (R.bMainRoute || R.WaveCount != 0 || !R.EnemyTypes.IsEmpty()) return false;
                ++Passages;
            }
        }
        for (int32 I = 0; I < Work.Num(); ++I)
            for (int32 N : Rooms[Work[I]].Neighbors) Work.AddUnique(N);
        if (Work.Num() != Rooms.Num() || Main.Num() != 3 || Bosses != 1 || Passages != 1 || EdgeEnds != 2 * Rooms.Num()) return false;
        // Remove every main-to-main edge. A playable side path must still join two different
        // main encounters via both a quiet passage and at least one optional encounter.
        for (int32 Start : Main)
        {
            Work = {Start};
            bool SawEncounter = false, SawPassage = false, Returned = false;
            for (int32 I = 0; I < Work.Num(); ++I)
                for (int32 N : Rooms[Work[I]].Neighbors)
                {
                    if (N == Start) continue;
                    if (Rooms[N].bMainRoute)
                    {
                        Returned |= Work[I] != Start && Main.Contains(N);
                        continue;
                    }
                    Work.AddUnique(N);
                    SawEncounter |= Rooms[N].Type == ERogueliteRoomType::Combat;
                    SawPassage |= Rooms[N].Type == ERogueliteRoomType::Passage;
                }
            if (Returned && SawEncounter && SawPassage) return true;
        }
        return false;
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
    for (uint32 Seed = 0; Seed < 100; ++Seed)
        for (uint32 Level = 0; Level < 3; ++Level)
        {
            const int32 FloorSeed = int32(Seed + Level * 2246822519u);
            TArray<FRogueliteRoom> A, B;
            bool AF = false, BF = false;
            const bool ValidA = ARogueliteDungeon::PreviewLayout(FloorSeed, A, AF);
            const bool ValidB = ARogueliteDungeon::PreviewLayout(FloorSeed, B, BF);
            const FString Key = LayoutKey(A);
            const bool OK = ValidA && ValidB && AF == BF && Key == LayoutKey(B) && JoinedLoop(A);
            if (!OK) UE_LOG(LogTemp, Warning,TEXT("REGION_V7 sampled_seed=%u floor=%u invalid layout=%s"), Seed, Level+1, *Key);
            Passed += OK; UsedFallback += AF; Distinct.Add(Key);
            bool Forced = false;
            FallbackPassed += ARogueliteDungeon::PreviewLayout(FloorSeed,B,Forced,true) && Forced && JoinedLoop(B);
        }
    Check(Passed == 300 && FallbackPassed == 300 && Distinct.Num() > 1,
        FString::Printf(TEXT("REGION_V7 seeds=100 levels=3 deterministic_loops=%d distinct=%d fallback_uses=%d forced_loops=%d"), Passed, Distinct.Num(), UsedFallback, FallbackPassed));
}

void ARogueliteCampaignVerification::AuditFloor()
{
    const auto& Rooms = Dungeon->GetRooms();
    Check(JoinedLoop(Rooms), TEXT("REGION_V7 runtime optional encounter and passage return to another main encounter"));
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
        Shot(Flier->GetEnemyType() == ERogueliteEnemyType::WindDiver ? TEXT("wind-diver") : TEXT("hover-archer"));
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






