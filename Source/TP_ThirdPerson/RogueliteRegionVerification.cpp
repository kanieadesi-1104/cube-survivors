#include "RogueliteCampaignVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteFieldNotes.h"
#include "RogueliteJourney.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteRegionArt.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "UnrealClient.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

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
        if (bTerrainAudit)
        {
            FinishTerrain();
            return;
        }
        if (bEventAudit)
        {
            Check(SurveyedEvents.Num()==9 && Stations==3,TEXT("all nine event spaces and all station tiers exercised"));
            Check(VerifiedPrizes==4,FString::Printf(TEXT("paid and challenge prize restore transactions=%d/4"),VerifiedPrizes));
            if (bRendered) Check(CapturedScenes.Num()==48,
                FString::Printf(TEXT("EVENT_MEDIA shoulder views captured=%d/48"),CapturedScenes.Num()));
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

bool ARogueliteCampaignVerification::CaptureSurveyViews()
{
    // Only the opt-in, rendered event survey pauses between rooms. The player
    // camera (including its collision and lag) supplies the evidence frame.
    using R = ERogueliteRoomType;
    if (FScreenshotRequest::IsScreenshotRequested()) return false;
    const auto& Rooms = Dungeon->GetRooms();
    for (const auto& Room : Rooms)
    {
        int32 Scene = 0;
        const TCHAR* Kind = TEXT("entry");
        switch (Room.Type)
        {
        case R::Start: break;
        case R::Combat:
            Scene = 1+Room.TemplateIndex+(Room.bElite ? 8 : 0);
            Kind = Room.bElite ? TEXT("elite") : TEXT("arena");
            break;
        case R::Shop: Scene = 11; Kind = TEXT("station"); break;
        case R::Boss: Scene = 12; Kind = TEXT("guardian"); break;
        case R::Event: Scene = 13+Room.EventId%3; Kind = TEXT("event"); break;
        default: continue;
        }
        const int32 KeyId = Scene+(Floor-1)*16;
        if (CapturedScenes.Contains(KeyId)) continue;
        RoomId = Room.Id;
        if (SceneStarted<0)
        {
            const FVector Entry = (Rooms[Room.Neighbors[0]].Center-Room.Center).GetSafeNormal2D();
            const double Edge = FMath::Abs(Entry.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
            FVector Ground = Room.Center+Entry*(Edge-205);
            FVector Facing = -Entry;
            float Pitch = -18;
            if (Room.Type==R::Start)
            {
                Ground = Room.Center-Entry*200;
                Facing = Entry;
                Pitch = -8;
            }
            else if (Room.Type==R::Shop || Room.Type==R::Event)
            {
                const FVector Site = RogueRegion::ServicePoint(Room);
                Ground = Site+FVector(Room.EventId==2 ? -280 : -415,-230,0);
                Facing = (Site+FVector(141,0,0)-Ground).GetSafeNormal2D();
                Pitch = -17;
                if (Room.EventId==1 || Room.EventId==7)
                {
                    Ground = Room.Center+FVector(-782,-461,0);
                    Facing = (Room.Center+FVector(59,Room.EventId==1 ? 430 : 0,0)-Ground).GetSafeNormal2D();
                    Pitch = -16;
                }
            }
            if (Floor==2) Ground.Z += 11;
            // Survey mode suppresses encounter activation, so its regular
            // Tick cannot refresh the location label as the capsule moves.
            Dungeon->CurrentRoomId = Room.Id;
            Player->SetStatusMessage(FString());
            if (auto* Target=RogueRegion::SpawnPracticeTarget(GetWorld(),Room))
                Dungeon->Geometry.Add(Target);
            Place(Ground);
            PC->SetViewTarget(Player);
            PC->SetControlRotation(FRotator(Pitch,Facing.Rotation().Yaw,0));
            Player->SetActorRotation(Facing.Rotation());
            SceneStarted = StepAge;
            return false;
        }
        if (!Dungeon->bStarted) Dungeon->TickScenery(GetWorld()->GetDeltaSeconds());
        if (StepAge-SceneStarted<.58f) return false;
        const FString File = FString::Printf(TEXT("scene-%02d-%s"),KeyId,Kind);
        Shot(*File);
        const FVector Eye = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Player->GetPawnViewLocation();
        // The record keeper faces away from a west-side elite sign on the
        // fixed map. Its back once filled the whole frame at normal pitch.
        if (Room.EventId==2 && Rooms[6].Center.X<Room.Center.X && Room.Neighbors.Contains(6))
        {
            const double Inset=Eye.X-Room.Center.X+Room.HalfExtent.X;
            Check(Inset>116 && FVector::Dist2D(Eye,Player->GetActorLocation())>250,
                FString::Printf(TEXT("EVENT_MEDIA escort lens clears elite sign inset=%.1f"),Inset));
        }
        UE_LOG(LogTemp,Display,TEXT("EVENT_MEDIA scene=%02d level=%d seed=%d room=%d template=%d event=%d eye=%s"),
            KeyId,Floor,Dungeon->RunSeed,RoomId,Room.TemplateIndex,Room.EventId,*Eye.ToCompactString());
        CapturedScenes.Add(KeyId);
        SceneStarted = -1;
        return false;
    }
    Dungeon->CurrentRoomId = 0;
    return true;
}

bool ARogueliteCampaignVerification::CaptureStoryFrame()
{
    // This runs on the campaign route, after resting or opening the last
    // main-room chest. No room is marked safe just to obtain a screenshot.
    if (RoomId!=0 && RoomId!=7 && RoomId!=3) return true;
    if (FScreenshotRequest::IsScreenshotRequested()) return false;
    auto* Journal=RogueJourney::Get(this);
    RogueRegionArt::FStorySite Exhibit;
    FVector Letter;
    if (!Journal || !Dungeon->GetStoryAnchor(RoomId,Letter) ||
        !RogueRegionArt::StorySite(Dungeon->GetRooms(),Floor,RoomId,Exhibit))
    {
        Check(false,TEXT("STORY_CAPTURE missing journal or physical letter"));
        Finish();
        return false;
    }
    const double Now=FPlatformTime::Seconds();
    const double Elapsed=Now-StoryTransition;
    const FKey ChartKey=PC->Controls.Key(ESurveyAction::Map,false);
    auto Advance=[&](EStoryFrame State)
    {
        StoryFrame=State;
        StoryTransition=Now;
    };
    switch (StoryFrame)
    {
    case EStoryFrame::Approach:
    {
        // Stay in the ordinary travel lane, looking along it. The seal
        // and its exhibit should appear side by side, left of the hero.
        const FVector Local=RoomId==0 ? FVector(-284,395,0) :
            RoomId==7 ? FVector(-310,248,0) : FVector(-166,317,0);
        const FVector Ground=Exhibit.Base+Exhibit.Facing.RotateVector(Local)+FVector(0,0,Floor==2 ? 11 : 0);
        const FVector Focus=Exhibit.Base+Exhibit.Facing.RotateVector(FVector(0,295,0));
        const FVector Facing=(Focus-Ground).GetSafeNormal2D();
        Place(Ground);
        PC->SetViewTarget(Player);
        PC->SetControlRotation(FRotator(RoomId==0 ? -17. : RoomId==7 ? -20. : -22.,Facing.Rotation().Yaw,0));
        Player->SetActorRotation(Facing.Rotation());
        Advance(EStoryFrame::Settle);
        return false;
    }
    case EStoryFrame::Settle:
    {
        if (StepAge<.22f) return false;
        // Legacy Campaign omits the journey tick. Call the production
        // observer on the actual character, with all its guards intact.
        if (!Mode->UsesJourneyFlow())
        {
            const bool Read=Journal->KnowsNote(Floor,RoomId);
            const auto Notes=Journal->Profile.FieldNotes;
            const auto Expiry=Journal->DiscoveryUntil;
            Journal->ObserveFieldNote(*Dungeon,*Player);
            if (Read && (Notes!=Journal->Profile.FieldNotes || Expiry!=Journal->DiscoveryUntil))
            {
                Check(false,TEXT("STORY_CAPTURE standing by a letter must not grant or announce it twice"));
                Finish();
                return false;
            }
        }
        if (StepAge<.66f || (!Journal->KnowsNote(Floor,RoomId) && StepAge<2.f)) return false;
        const bool Lamp=Floor==2 && RoomId==3;
        // Wait for a real bright beat. Low/low-flash uses the steady wick
        // instead. Never advance the lamp's time or override its colour.
        if (Lamp && Dungeon->SignalLevel<18 && StepAge<2.85f) return false;
        const int32 NoteId=RogueNotes::Index(Floor,RoomId);
        const bool Caption=NoteId>=0 && Journal->DiscoveryUntil>GetWorld()->GetTimeSeconds() &&
            Journal->Discovery.Contains(RogueNotes::At(NoteId).Title);
        const bool Lit=!Lamp || (Dungeon->HarborSignal.IsValid() && Dungeon->HarborSignal->IsVisible() &&
            Dungeon->SignalLevel>=18 && Dungeon->HarborSignal->PerInstanceSMCustomData.Num()==6 &&
            Dungeon->HarborSignal->PerInstanceSMCustomData[3]>.21f);
        int32 Width=0, Height=0;
        PC->GetViewportSize(Width,Height);
        FVector2D Projected=FVector2D::ZeroVector;
        const bool Framed=PC->ProjectWorldLocationToScreen(Letter,Projected) &&
            Projected.X>.14*Width && Projected.X<.86*Width && Projected.Y>.12*Height && Projected.Y<.82*Height;
        const FVector Eye=PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Player->GetPawnViewLocation();
        const bool Clear=!GetWorld()->LineTraceTestByChannel(Eye,Letter,ECC_Visibility,
            FCollisionQueryParams(SCENE_QUERY_STAT(StorySightline),false,Player));
        // Check the subjects of the letters as well. A readable envelope
        // alone can still cover the lamp glass, boots or the little bell.
        static const FVector Subjects[3][3]={
            {{0,0,110},{29,-32,140},{0,0,132}},
            {{-8,-9,100},{-45,-14,166},{34,-8,133}},
            {{-45,4,69},{-9,0,159},{-27,0,119}}
        };
        const FVector Subject=Exhibit.Base+Exhibit.Facing.RotateVector(Subjects[Floor-1][RoomId==0 ? 0 : RoomId==7 ? 1 : 2]);
        FVector2D Detail=FVector2D::ZeroVector;
        const bool SubjectClear=PC->ProjectWorldLocationToScreen(Subject,Detail) && Detail.X>.13*Width &&
            Detail.X<Projected.X-.025*Width && Detail.Y>.12*Height && Detail.Y<.82*Height &&
            !GetWorld()->LineTraceTestByChannel(Eye,Subject,ECC_Visibility,
                FCollisionQueryParams(SCENE_QUERY_STAT(StorySubject),false,Player));
        Check(SubjectClear,FString::Printf(TEXT("STORY_SUBJECT pixel=%.0f,%.0f clear of seal by %.1f px"),
            Detail.X,Detail.Y,Projected.X-Detail.X));
        const bool Visible=RoomId!=3 || (Dungeon->ExitRecord.IsValid() && Dungeon->ExitRecord->IsVisible());
        const bool Found=Journal->KnowsNote(Floor,RoomId) && Dungeon->GetCurrentRoomId()==RoomId &&
            Dungeon->GetActiveRoomId()==INDEX_NONE && PC->IsGameplayInputAllowed() &&
            Player->GetCharacterMovement()->IsMovingOnGround() && FVector::Dist2D(Player->GetActorLocation(),Letter)<=610.;
        Check(Found && Framed && Clear && Visible && Caption && Lit,FString::Printf(
            TEXT("STORY_CAPTURE field note found=%d framed=%d clear=%d visible=%d title=%d lit=%d pixel=%.0f,%.0f"),
            Found,Framed,Clear,Visible,Caption,Lit,Projected.X,Projected.Y));
        UE_LOG(LogTemp,Display,TEXT("STORY_MEDIA floor=%d room=%d letter=%s eye=%s"),Floor,RoomId,
            *Letter.ToCompactString(),*Eye.ToCompactString());
        Shot(TEXT("story"));
        ++StoryPhotos;
        Advance(EStoryFrame::Captured);
        return false;
    }
    case EStoryFrame::Captured:
        if (RoomId!=7) { Advance(EStoryFrame::Approach); return true; }
        ReleaseNextFrame(ChartKey);
        Advance(EStoryFrame::OpenMap);
        return false;
    case EStoryFrame::OpenMap:
        if (!PC->IsRoomMapVisible() && Elapsed<2.) return false;
        if (!PC->IsRoomMapVisible())
        {
            Check(false,TEXT("STORY_CAPTURE bound map input failed to open the notes"));
            Finish();
            return false;
        }
        MapPauseStart=GetWorld()->GetTimeSeconds();
        Advance(EStoryFrame::ReadMap);
        return false;
    case EStoryFrame::ReadMap:
        if (Elapsed<.24) return false;
        Check(PC->IsRoomMapVisible() && PC->IsPaused() && PC->MapSelection==RoomId &&
            Dungeon->GetRooms()[RoomId].bDiscovered && Journal->KnowsNote(Floor,0) && Journal->KnowsNote(Floor,7) &&
            FMath::IsNearlyEqual(double(GetWorld()->GetTimeSeconds()),MapPauseStart,.001),
            TEXT("STORY_CAPTURE map input pauses on the station note and retains the entrance note"));
        Shot(TEXT("notes"));
        ++NoteMaps;
        Advance(EStoryFrame::CloseMap);
        return false;
    case EStoryFrame::CloseMap:
        if (Elapsed<.16) return false;
        ReleaseNextFrame(ChartKey);
        Advance(EStoryFrame::Resume);
        return false;
    case EStoryFrame::Resume:
        if (PC->IsRoomMapVisible() && Elapsed<2.) return false;
        if (PC->IsRoomMapVisible())
        {
            Check(false,TEXT("STORY_CAPTURE map key failed to close the notes"));
            Finish();
            return false;
        }
        Check(!PC->IsPaused() && PC->IsGameplayInputAllowed() && Dungeon->GetCurrentRoomId()==7,
            TEXT("STORY_CAPTURE same map binding resumes station exploration"));
        Advance(EStoryFrame::Approach);
        return true;
    }
    return false;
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
    int32 ClearViews = 0, ServiceRoutes = 0;
    int32 Trails = 0, TrailCount = 0, Bends = 0;
    int32 Guided = 0, SignedBridges = 0;
    const auto& Rooms = Dungeon->GetRooms();
    // Probe both shoulder views at every portal while its gate is open.
    // A wall behind the spring arm may shorten it, but the player's head and
    // the first two metres must stay in view.
    auto CheckView = [&](const FVector& At,const FVector& Forward)
    {
        const FVector Pivot = At+FVector(0,0,160);
        const FVector Eye = Pivot-Forward*602+FVector(0,0,244);
        FHitResult Hit;
        if (!GetWorld()->SweepSingleByChannel(Hit,Pivot,Eye,FQuat::Identity,ECC_Camera,
            FCollisionShape::MakeSphere(12),FCollisionQueryParams(SCENE_QUERY_STAT(RegionCamera),false,Player)) ||
            Hit.Distance>200) ++ClearViews;
        else UE_LOG(LogTemp, Warning, TEXT("REGION_V7 blocked camera seed=%d floor=%d pivot=%s distance=%.1f actor=%s"),
            Dungeon->RunSeed,Floor,*Pivot.ToCompactString(),Hit.Distance,*GetNameSafe(Hit.GetActor()));
    };
    auto GuideThrough = [&](const FRogueliteRoom& Source,const FRogueliteRoom& Destination)
    {
        const TGuardValue<int32> Pin(Dungeon->CurrentRoomId,Source.Id);
        const FVector Out=(Destination.Center-Source.Center).GetSafeNormal2D();
        const FVector Side(-Out.Y,Out.X,0);
        const bool AlongX=FMath::Abs(Out.X)>.5;
        const FVector Enter=Source.Center+Out*(AlongX ? Source.HalfExtent.X : Source.HalfExtent.Y);
        const FVector Leave=Destination.Center-Out*(AlongX ? Destination.HalfExtent.X : Destination.HalfExtent.Y);
        // The midpoint is behind the player for the last two samples.
        // Re-pinning a different exit must lead back into the current room.
        bool Corridor=true;
        for (double T : {.07,.56,.94}) for (double Offset : {-208.,0.,208.})
        {
            const FVector Here=FMath::Lerp(Enter,Leave,T)+Side*Offset+FVector(0,0,93);
            const FVector Marker=Dungeon->GetRouteWaypoint(Destination.Id,Here);
            Corridor &= Dungeon->FindApproach(Source,Here)==Destination.Id &&
                FVector::DotProduct(Marker-Here,Out)>120 && Dungeon->FindRoom(Marker,120)==Destination.Id;
            if (Source.Neighbors.Num()>1)
            {
                const int32 Other=Source.Neighbors[0]!=Destination.Id ? Source.Neighbors[0] : Source.Neighbors[1];
                const FVector Back=Dungeon->GetRouteWaypoint(Other,Here);
                Corridor &= FVector::DotProduct(Back-Here,Out)<-120 && Dungeon->FindRoom(Back,120)==Source.Id;
            }
        }
        // Crossing the 60 cm room threshold can happen one frame before
        // CurrentRoomId changes. The old room must still point forwards.
        for (double Inset : {65.,75.,130.})
        {
            const FVector Here=Leave+Out*Inset+FVector(0,0,93);
            const FVector Marker=Dungeon->GetRouteWaypoint(Destination.Id,Here);
            Corridor &= FVector::DotProduct(Marker-Here,Out)>25. && Dungeon->FindRoom(Marker,120)==Destination.Id;
        }
        SignedBridges+=Corridor;

        // Steer the possessed pawn only by the waypoint that the map pin
        // exposes. This probes the moving guide, including changes at bends.
        auto* Movement=Player->GetCharacterMovement();
        Place(Source.Center+FVector(0,0,Floor==2 ? 10 : 0));
        Movement->SetMovementMode(MOVE_Walking);
        Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
        Movement->AdjustFloorHeight();
        FVector Waypoint=FVector::ZeroVector;
        bool Entered=false;
        // Reuse SweepLane's conservative 4 cm/step lower bound. The walk
        // includes the source's detour around cover, the complete bridge
        // and the approach to the inset marker, even for a short gallery.
        const double Allowance=FVector::Dist2D(Enter,Leave)+2.55*FVector::Dist2D(Source.Center,Enter)+165.;
        const int32 Limit=8+FMath::CeilToInt(Allowance/4.);
        int32 MoveIndex=0;
        for (; MoveIndex<Limit; ++MoveIndex)
        {
            const FVector Here=Player->GetActorLocation();
            Waypoint=Dungeon->GetRouteWaypoint(Destination.Id,Here);
            if (Waypoint.ContainsNaN()) break;
            Movement->Velocity=(Waypoint-Here).GetSafeNormal2D()*465.;
            Movement->StartNewPhysics(.025f,0);
            const FVector Now=Player->GetActorLocation();
            if (Dungeon->FindRoom(Now,75)==Destination.Id) { Entered=true; break; }
            if (!Movement->IsMovingOnGround() || FVector::DistSquared2D(Now,Here)<.01) break;
        }
        Movement->StopMovementImmediately();
        Guided+=Entered;
        if (!Entered || !Corridor)
            UE_LOG(LogTemp,Warning,TEXT("REGION_V7 pin route seed=%d level=%d from=%d to=%d connector=%d steps=%d/%d inset=%.1f at=%s marker=%s"),
                Dungeon->RunSeed,Floor,Source.Id,Destination.Id,Corridor,MoveIndex,Limit,
                FVector::DotProduct(Player->GetActorLocation()-Leave,Out),*Player->GetActorLocation().ToCompactString(),
                *Waypoint.ToCompactString());
    };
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
        GuideThrough(A,B);
        GuideThrough(B,A);
        CheckView(Exit,Dir);
        CheckView(Entry,-Dir);
        if (SweepLane(Entry,Exit,0) && SweepLane(Exit,Entry,0)) ++Links;
        else UE_LOG(LogTemp,Warning,TEXT("REGION_V7 blocked crossing seed=%d floor=%d a=%d b=%d at=%s"),
            Dungeon->RunSeed,Floor,A.Id,B.Id,*Player->GetActorLocation().ToCompactString());
        if (Locked) Door->SetSealed(true,true);
    }
    for (const auto& Room : Rooms)
    {
        if (Room.Type==ERogueliteRoomType::Event || Room.Type==ERogueliteRoomType::Shop ||
            Room.Type==ERogueliteRoomType::Boss)
        {
            // Check access from every threshold to a usable side of the
            // device. The bridge can be started from the floor beside step 0.
            FVector Stop = RogueRegion::ServicePoint(Room);
            if (Room.EventId==1) Stop += FVector(0,-300,-132);
            if (Floor==2) Stop.Z += 10;
            auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
            FNavLocation Goal;
            bool Access = Nav && Nav->ProjectPointToNavigation(Stop,Goal,FVector(82,82,155));
            for (int32 DoorId : Room.DoorIds)
            {
                if (!Access) break;
                const ARogueliteRoomDoor* Gate = Dungeon->GetDoors()[DoorId];
                const FVector Dir = (Gate->Ground-Room.Center).GetSafeNormal2D();
                const double Edge = FMath::Abs(Dir.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
                FNavLocation Start;
                Access = Nav->ProjectPointToNavigation(Room.Center+Dir*(Edge-110),Start,FVector(80,80,160));
                const auto* RouteToService = Access ?
                    Nav->FindPathToLocationSynchronously(GetWorld(),Start.Location,Goal.Location) : nullptr;
                Access = RouteToService && RouteToService->IsValid() && !RouteToService->IsPartial();
            }
            if (Access && SweepLane(Stop-FVector(268,0,0),Stop,0) &&
                Dungeon->IsNearService(Room,Player->GetActorLocation())) ++ServiceRoutes;
            else UE_LOG(LogTemp,Warning,TEXT("REGION_V7 service unreachable seed=%d level=%d room=%d event=%d at=%s"),
                Dungeon->RunSeed,Floor,Room.Id,Room.EventId,*Player->GetActorLocation().ToCompactString());
        }
        if (Room.Type!=ERogueliteRoomType::Combat) continue;
        TraversedTemplates.Add(10*(Floor-1)+Room.TemplateIndex+(Room.bElite ? 8 : 0));
        // Trace the actual painted path, including the inward leg after
        // passing a pier. A valid path elsewhere in the navmesh cannot hide
        // a blocked arrow or a painted shortcut across an impassable wall.
        for (int32 Other : Room.Neighbors)
        {
            const FVector Out=(Rooms[Other].Center-Room.Center).GetSafeNormal2D();
            const auto Path=RogueRegionArt::GateTrail(Room,Floor,Out);
            ++TrailCount;
            Bends+=Path.Num()>2;
            const FVector Hub=Room.Center+FVector(0,0,Floor==2 ? 10 : 0);
            bool Walkable=Path.Num()>=2;
            for (int32 I=1; Walkable && I<Path.Num(); ++I)
            {
                const FVector A=Hub+Path[I-1], B=Hub+Path[I];
                Walkable=SweepLane(A,B,0) && SweepLane(B,A,0);
                if (!Walkable)
                    UE_LOG(LogTemp,Warning,TEXT("REGION_V7 blocked paint seed=%d floor=%d room=%d gate=%d a=%s b=%s at=%s"),
                        Dungeon->RunSeed,Floor,Room.Id,Other,*A.ToCompactString(),*B.ToCompactString(),
                        *Player->GetActorLocation().ToCompactString());
            }
            Trails+=Walkable;
        }
        if (Floor==1 && Room.TemplateIndex==1 && !Room.bElite)
        {
            Place(Room.Center);
            TArray<FVector> Archers;
            bool ClearLines=Room.EnemyTypes.Num()>=3;
            FCollisionQueryParams Trace(SCENE_QUERY_STAT(SteleVerification),false,Player);
            for (int32 I=1; I<=2 && ClearLines; ++I)
            {
                FVector Spawn;
                ClearLines=Room.EnemyTypes[I]==uint8(ERogueliteEnemyType::Shooter) &&
                    Dungeon->FindFormationPoint(Room,I,Spawn,Archers,true);
                if (ClearLines)
                {
                    Archers.Add(Spawn);
                    ClearLines=!GetWorld()->LineTraceTestByChannel(Spawn+FVector(0,0,35),
                        Room.Center+FVector(0,0,99),ECC_Visibility,Trace);
                }
            }
            if (ClearLines)
            {
                const FVector Left=Archers[0]-Room.Center, Right=Archers[1]-Room.Center;
                ClearLines=Left.X*Right.X<0 && FVector::Dist2D(Left,Right)>1600 &&
                    FMath::Abs(Left.Y)>180 && FMath::Abs(Right.Y)>180 &&
                    FVector::DotProduct(Left.GetSafeNormal2D(),Right.GetSafeNormal2D())<-.55;
            }
            Check(ClearLines,FString::Printf(TEXT("REGION_V7 diagonal court has two visible lines and a clear centre seed=%d"),
                Dungeon->RunSeed));
        }
        if (Floor==2 && Room.TemplateIndex==7 && !Room.bElite)
        {
            Place(Room.Center+FVector(0,0,10));
            FRogueliteRoom Formation = Room;
            auto Form = [&](int32 Wave,TArray<FVector>& Spots)
            {
                ARogueliteDungeon::PreviewWave(Formation,Dungeon->RunSeed,Floor,Wave,Dungeon->Depth);
                if (Formation.WaveCount!=3) return false;
                for (int32 Index=0; Index<Formation.EnemyCount; ++Index)
                {
                    FVector Spawn;
                    if (!Dungeon->FindFormationPoint(Formation,Index,Spawn,Spots,Wave==1)) return false;
                    Spots.Add(Spawn);
                }
                for (FVector& Point : Spots) Point-=Room.Center;
                return true;
            };
            TArray<FVector> Patrol, Reserves;
            bool Positions = Form(1,Patrol) && Patrol.Num()==5 && Patrol[1].Y*Patrol[4].Y<0. &&
                Patrol[1].Z>130. && Patrol[4].Z>130.;
            if (Positions) for (int32 I : {0,2,3})
                Positions &= FMath::Abs(Patrol[I].Y)<215 && FMath::Abs(Patrol[I].X)>630;
            bool TwoBanks = Form(2,Reserves) && Reserves.Num()==4;
            int32 LeftBank = 0;
            for (const FVector& Point : Reserves)
            {
                TwoBanks &= FMath::Abs(Point.Y)>1210 && FMath::Abs(Point.Y)<1540;
                LeftBank += Point.Y<0;
            }
            Check(Positions && TwoBanks && LeftBank==2,
                FString::Printf(TEXT("REGION_V7 bridge court deck patrol=%d two elevated shooters and rear bank pairs=%d/%d seed=%d"),
                    Positions,LeftBank,Reserves.Num()-LeftBank,Dungeon->RunSeed));
        }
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
                    if (SweepLane(Start,End,Shape.Size.Z) &&
                        SweepLane(End+FVector(0,0,Shape.Size.Z),Start,-Shape.Size.Z)) { Climbed=true; break; }
                }
                if (Climbed) ++Slopes;
                else UE_LOG(LogTemp,Warning,TEXT("REGION_V7 blocked climb seed=%d floor=%d room=%d template=%d side=%d at=%s"),
                    Dungeon->RunSeed,Floor,Room.Id,Room.TemplateIndex,Sign,*Player->GetActorLocation().ToCompactString());
            }
        }
    }
    Check(Links==Dungeon->GetDoors().Num() && Slopes==Wanted,
        FString::Printf(TEXT("REGION_V7 movement solver bidirectional seed=%d links=%d/%d slopes=%d/%d"),
            Dungeon->RunSeed,Links,Dungeon->GetDoors().Num(),Slopes,Wanted));
    Check(ClearViews==2*Dungeon->GetDoors().Num() && ServiceRoutes==4,
        FString::Printf(TEXT("REGION_V7 shoulder clearance=%d/%d services=%d/4 seed=%d"),
            ClearViews,2*Dungeon->GetDoors().Num(),ServiceRoutes,Dungeon->RunSeed));
    Check(Trails==TrailCount && Trails>0,FString::Printf(TEXT("REGION_V7 playable painted trails=%d/%d bends=%d seed=%d"),
        Trails,TrailCount,Bends,Dungeon->RunSeed));
    Check(Guided==2*Links && SignedBridges==2*Links && Links>0,
        FString::Printf(TEXT("REGION_V7 pin-guided pawn routes=%d/%d bridge turns=%d/%d seed=%d"),
            Guided,2*Links,SignedBridges,2*Links,Dungeon->RunSeed));
    int32 Readable=0;
    for (int32 Location : {0,7,3})
    {
        const auto& Room=Rooms[Location];
        FVector Letter;
        if (!Dungeon->GetStoryAnchor(Location,Letter)) continue;
        const FVector Out=Location==7 ? FVector::ForwardVector :
            (Rooms[Room.Neighbors.Last()].Center-Room.Center).GetSafeNormal2D();
        const double Edge=FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const FVector Ground=Room.Center+FVector(0,0,Floor==2 ? 10 : 0);
        const FVector From=Ground+Out*(Location==3 ? Edge-332. : Location==7 ? -170. : 0.);
        const FVector To=Ground+Out*(Location==3 ? Edge-152. : Location==7 ? 0. : 350.);
        const bool Reached=SweepLane(From,To,0) && FVector::Dist2D(Player->GetActorLocation(),Letter)<510.;
        const bool InSight=!GetWorld()->LineTraceTestByChannel(Player->GetPawnViewLocation(),Letter,ECC_Visibility,
            FCollisionQueryParams(SCENE_QUERY_STAT(StoryRoute),false,Player));
        if (Reached && InSight) ++Readable;
        else UE_LOG(LogTemp,Warning,TEXT("STORY_ROUTE floor=%d room=%d seed=%d walked=%d clear=%d at=%s marker=%s"),
            Floor,Location,Dungeon->RunSeed,Reached,InSight,*Player->GetActorLocation().ToCompactString(),*Letter.ToCompactString());
    }
    Check(Readable==3,FString::Printf(TEXT("REGION_V7 along-road letters within reach and sight=%d/3 seed=%d"),
        Readable,Dungeon->RunSeed));
    TraversedDoors += Links;
    TraversedSlopes += Slopes;

    // Exercise the optional hazard tests after the route walk. Fallen stones
    // temporarily modify collision, so no route test can inherit the debris.
    if (!bEventAudit) return;
    if (Dungeon->HasUsedFallback())
    {
        // Look through one entrance, then reach the same room through the
        // side loop. The room must stay closed to attacks until admission.
        auto& Arena=Dungeon->Rooms[1];
        const FRogueliteRoom Before=Arena;
        const TGuardValue<bool> Running(Dungeon->bStarted,true);
        const TGuardValue<int32> Cursor(Dungeon->CurrentRoomId,0);
        const TGuardValue<bool> Pending(Dungeon->bNeedsCheckpoint,false);
        auto Peek=[&](int32 Via)
        {
            Dungeon->CurrentRoomId=Via;
            const FVector Axis=(Rooms[Via].Center-Arena.Center).GetSafeNormal2D();
            const double Edge=FMath::Abs(Axis.X)>.5 ? Arena.HalfExtent.X : Arena.HalfExtent.Y;
            Place(Arena.Center+Axis*(Edge+270));
            Dungeon->Tick(.016f);
            bool Valid=Arena.StagedFrom==Via && Arena.State==ERogueliteRoomState::Unvisited &&
                !Arena.bDiscovered && !Arena.Enemies.IsEmpty() && Arena.EnemyTypes==Before.EnemyTypes &&
                Dungeon->ActiveRoomId==INDEX_NONE && !Dungeon->IsSafeToSave();
            for (const auto& Foe : Arena.Enemies)
                Valid &= Foe.IsValid() && !Foe->IsActorTickEnabled() && !Dungeon->IsEnemyActiveForPlayer(Foe.Get());
            return Valid;
        };
        const FVector Wall=(Arena.Center-Rooms[5].Center).GetSafeNormal2D();
        Place(Arena.Center+Wall*((FMath::Abs(Wall.X)>.5 ? Arena.HalfExtent.X : Arena.HalfExtent.Y)+270));
        Dungeon->Tick(.016f);
        const bool NoLeak=Arena.Enemies.IsEmpty();
        const bool First=Peek(0);
        const auto Old=Arena.Enemies;
        const bool Returned=Peek(5);
        const bool Replaced=!Old.ContainsByPredicate([](const auto& Foe){ return Foe.IsValid(); });
        Check(NoLeak && First && Returned && Replaced,
            FString::Printf(TEXT("REGION_V7 staging floor=%d solid_wall=%d entry=%d detour=%d retired=%d"),
                Floor,NoLeak,First,Returned,Replaced));
        for (auto& Foe : Arena.Enemies) if (Foe.IsValid()) Foe->Destroy();
        Arena=Before;
        Place(Rooms[0].Center);
    }
    for (auto& Room : Dungeon->Rooms)
    {
        if (Room.Type!=ERogueliteRoomType::Combat || Room.bElite || Room.TemplateIndex!=6) continue;
        RoomId = Room.Id;
        TArray<uint8> Loadout;
        {
            FMemoryWriter Backup(Loadout,true);
            Player->SerializeExpedition(Backup);
            if (Backup.IsError()) { Check(false,TEXT("hazard loadout backup")); return; }
        }
        const float Shield = Player->GetShield(), Health = Player->GetHealth();
        auto* Movement = Player->GetCharacterMovement();
        const FVector Start = Room.Center+FVector(0,0,Floor==2 ? 10 : 0);
        auto BeginWarning = [&]()
        {
            Dungeon->ResetHazards();
            Place(Start);
            Movement->ClearAccumulatedForces();
            Movement->SetMovementMode(MOVE_Walking);
            Movement->FindFloor(Player->GetActorLocation(),Movement->CurrentFloor,false);
            Movement->AdjustFloorHeight();
            Dungeon->TickHazards(Room,*Player,2.01f);
            return Dungeon->bHazardArmed && Dungeon->HazardClock>=1.29f &&
                Dungeon->Warnings.Num()==(Floor==2 ? 4 : 1) &&
                !Dungeon->Warnings.ContainsByPredicate([](const auto& Mark){ return !Mark.IsValid(); }) &&
                Movement->CurrentFloor.IsWalkableFloor() && Player->GetShield()==Shield && Player->GetHealth()==Health;
        };
        auto ClearWarning = [&]()
        {
            const auto Active = Dungeon->Warnings;
            Dungeon->ResetHazards();
            return !Dungeon->bHazardArmed && Dungeon->Warnings.IsEmpty() &&
                !Active.ContainsByPredicate([](const auto& Mark)
                    { return Mark.IsValid() && !Mark->IsActorBeingDestroyed(); });
        };
        const bool Armed = BeginWarning();
        const FVector Forward = Dungeon->HazardAxis;
        const FVector Walk = Floor==1 ? FVector::RightVector : FVector(-Forward.Y,Forward.X,0);
        const double Clearance = Dungeon->HazardRadius+105;
        constexpr float Dt = 1.f/60.f;
        for (int32 StepIndex=0; StepIndex<200 && Dungeon->bHazardArmed; ++StepIndex)
        {
            const double Left = Clearance-FVector::DotProduct(Player->GetActorLocation()-Room.Center,Walk);
            Movement->Velocity = Walk*FMath::Clamp(Left/Dt,0.,double(Movement->GetMaxSpeed()));
            Movement->StartNewPhysics(Dt,0);
            Dungeon->TickHazards(Room,*Player,Dt);
        }
        Movement->StopMovementImmediately();
        const double Travel = FVector::DotProduct(Player->GetActorLocation()-Room.Center,Walk);
        const bool Avoided = Dungeon->HazardIndex==1 && !Dungeon->bHazardArmed &&
            Travel>Dungeon->HazardRadius+50 && Player->GetShield()==Shield && Player->GetHealth()==Health &&
            Movement->PendingLaunchVelocity.IsNearlyZero() && Movement->IsMovingOnGround();
        int32 Solids=0;
        if (Floor==1)
        {
            for (const auto& Mark : Dungeon->Warnings)
            {
                if (!Mark.IsValid() || !Mark->GetActorEnableCollision()) continue;
                const FVector Base = Mark->GetActorLocation();
                FHitResult Hit;
                if (Mark->ActorLineTraceSingle(Hit,Base+FVector(0,0,180),Base-FVector(0,0,180),
                    ECC_Pawn,FCollisionQueryParams::DefaultQueryParam)) ++Solids;
            }
        }
        const bool Gone = ClearWarning();
        Check(Armed && Avoided && Gone && (Floor!=1 || Solids==4),
            FString::Printf(TEXT("REGION_V7 hazard floor=%d armed=%d travel=%.1f avoided=%d solid_rubble=%d retired=%d"),
                Floor,Armed,Travel,Avoided,Solids,Gone));

        // Staying at the origin must produce the advertised effect, including
        // a real pending launch along the indicated direction in the canal.
        const bool Repeated = BeginWarning();
        Dungeon->TickHazards(Room,*Player,Dungeon->HazardClock+.01f);
        bool Impact = Player->GetShield()+Player->GetHealth()<Shield+Health;
        if (Floor==2)
        {
            const bool Launched = Movement->HandlePendingLaunch();
            Movement->StartNewPhysics(.05f,0);
            Impact = Launched && FVector::DotProduct(Player->GetActorLocation()-Start,Dungeon->HazardAxis)>25 &&
                Player->GetShield()==Shield && Player->GetHealth()==Health;
        }
        const bool Retired = ClearWarning();
        Place(Start);
        Movement->ClearAccumulatedForces();
        Movement->SetMovementMode(MOVE_Walking);
        FMemoryReader Restore(Loadout,true);
        Player->SerializeExpedition(Restore);
        Check(Repeated && Impact && Retired && !Restore.IsError() && Restore.AtEnd() &&
            Player->GetHealth()==Health && Player->GetShield()==Shield,
            FString::Printf(TEXT("REGION_V7 hazard floor=%d direct impact=%d cleanup=%d loadout restored"),
                Floor,Impact,Retired));
    }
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
    int32 Landmarks = 0, MainMarkers = 0, SideMarkers = 0, BadBatches = 0;
    int32 Beds = 0, Facades = 0, Gateways = 0, Services = 0, InvalidDecor = 0;
    TSet<int32> SealedLetters;
    int32 Exhibits=0, Signals=0;
    TArray<const UInstancedStaticMeshComponent*> Accents, Permanent;
    TArray<const AActor*> AmbientActors, Streams;
    const UInstancedStaticMeshComponent* EntryDetail = nullptr;
    TSet<const AActor*> MainLinks, SideLinks;
    TArray<FVector> Emblems;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Instances(*It);
        for (const auto* Mesh : Instances)
        {
            const bool MainRoad = Mesh->ComponentHasTag(TEXT("MainConnector"));
            const bool Branch = Mesh->ComponentHasTag(TEXT("SideConnector"));
            const bool EventSign = Mesh->ComponentHasTag(TEXT("EventTrailMarker"));
            const bool Inlay = Mesh->ComponentHasTag(TEXT("RegionPaving"));
            const bool Skyline = Mesh->ComponentHasTag(TEXT("RegionVista"));
            const bool Gateway = Mesh->ComponentHasTag(TEXT("RegionGateway"));
            const bool Trial = Mesh->ComponentHasTag(TEXT("TrialBlades")) || Mesh->ComponentHasTag(TEXT("TrialRifles"));
            const bool Service = Mesh->ComponentHasTag(TEXT("RegionService")) || (Trial && Mesh->IsVisible());
            const bool Secondary = Mesh->ComponentHasTag(TEXT("RegionDetail"));
            const bool Animated = Mesh->ComponentHasTag(TEXT("RegionAmbient"));
            const bool Record=Mesh->ComponentHasTag(TEXT("RegionFieldNote"));
            const bool Signal=Mesh->ComponentHasTag(TEXT("RegionHarborSignal"));
            if (Record)
            {
                ++Exhibits;
                for (int32 Location : {0,7,3})
                {
                    FVector Seal;
                    if (!Dungeon->GetStoryAnchor(Location,Seal)) continue;
                    for (int32 I=0;I<Mesh->GetInstanceCount();++I)
                    {
                        FTransform Stamp;
                        if (!Mesh->GetInstanceTransform(I,Stamp,true) || !Stamp.GetLocation().Equals(Seal,.1)) continue;
                        if (Mesh->IsVisible()==(Location!=3 || Rooms[3].State==ERogueliteRoomState::Cleared))
                            SealedLetters.Add(Location);
                        if (Location!=3) Permanent.Add(Mesh);
                        break;
                    }
                }
            }
            if (Signal && Mesh->GetInstanceCount()==1 && Dungeon->HarborSignal.Get()==Mesh) ++Signals;
            if (Inlay || Skyline || Gateway || Service || Secondary || Animated || Record || Signal)
            {
                if (!Mesh->GetMaterial(0) || Mesh->NumCustomDataFloats!=6 || !Mesh->GetInstanceCount() ||
                    Mesh->PerInstanceSMCustomData.Num()!=Mesh->GetInstanceCount()*6 ||
                    Mesh->CanEverAffectNavigation() || Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision ||
                    Mesh->CastShadow) ++InvalidDecor;
                Beds+=Inlay;
                Facades+=Skyline;
                Gateways+=Gateway;
                Services+=Service;
                if (Secondary) Accents.Add(Mesh);
                if (Inlay || Skyline || Gateway || Service) Permanent.Add(Mesh);
                if (Animated && It->ActorHasTag(TEXT("RegionAmbient")))
                {
                    AmbientActors.Add(*It);
                    if (FVector::Dist2D(It->GetActorLocation(),Rooms[0].Center)<45) EntryDetail=Mesh;
                }
                if (Animated && It->ActorHasTag(TEXT("RegionCurrent"))) Streams.Add(*It);
            }
            if (MainRoad) MainLinks.Add(*It);
            if (Branch) SideLinks.Add(*It);
            if (EventSign)
            {
                FTransform Plaque;
                if (Mesh->GetInstanceTransform(0,Plaque,true)) Emblems.Add(Plaque.GetLocation());
            }
            if (MainRoad || Branch || EventSign)
            {
                if (!Mesh->GetMaterial(0) || Mesh->NumCustomDataFloats!=6 || Mesh->GetInstanceCount()==0 ||
                    Mesh->PerInstanceSMCustomData.Num()!=Mesh->GetInstanceCount()*6 ||
                    Mesh->CanEverAffectNavigation() || (Mesh->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Block &&
                    Mesh->GetCollisionEnabled()!=ECollisionEnabled::NoCollision))
                    ++BadBatches;
            }
            if (Mesh->ComponentHasTag(TEXT("AreaLandmark"))) Landmarks += Mesh->GetInstanceCount();
            if (Mesh->ComponentHasTag(TEXT("MainTrailMarker"))) MainMarkers += Mesh->GetInstanceCount();
            if (Mesh->ComponentHasTag(TEXT("SideTrailMarker"))) SideMarkers += Mesh->GetInstanceCount();
        }
    }
    Check(Landmarks && MainMarkers && SideMarkers,FString::Printf(TEXT("REGION_V7 live instances landmark=%d main=%d side=%d"),Landmarks,MainMarkers,SideMarkers));
    const auto* Effects=IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
    const bool Detailed=!Effects || Effects->GetInt()>0;
    auto CorrectVisibility=[&](bool Enabled)
    {
        if (Dungeon->bSceneryDetailed!=Enabled || Accents.Num()!=10 || AmbientActors.Num()!=10) return false;
        if (Streams.Num()!=(Floor==1 ? 0 : 2*Rooms.Num())) return false;
        for (const auto* Mesh : Permanent) if (!IsValid(Mesh) || !Mesh->IsVisible()) return false;
        for (const auto* Mesh : Accents) if (!IsValid(Mesh) || Mesh->IsVisible()!=Enabled) return false;
        for (const auto* Actor : AmbientActors) if (!IsValid(Actor) || Actor->IsHidden()==Enabled) return false;
        for (const auto* Actor : Streams) if (!IsValid(Actor) || Actor->IsHidden()==Enabled) return false;
        return true;
    };
    Check(Beds==Rooms.Num() && Facades==10 && Gateways==1 && CorrectVisibility(Detailed) && InvalidDecor==0,
        FString::Printf(TEXT("REGION_V7 visual batches floor=%d beds=%d outlines=%d entry=%d detail=%d motion=%d invalid=%d"),
            Floor,Beds,Facades,Gateways,Accents.Num(),AmbientActors.Num(),InvalidDecor));
    Check(Services==3,FString::Printf(TEXT("REGION_V7 permanent shop and two event props floor=%d count=%d"),Floor,Services));
    Check(Exhibits==3 && SealedLetters.Num()==3 && Signals==int32(Floor==2) && Dungeon->ExitRecord.IsValid(),
        FString::Printf(TEXT("REGION_V7 story exhibits=%d letters=%d/3 signal=%d"),Exhibits,SealedLetters.Num(),Signals));
    if (bEventAudit)
    {
        const FString Signature=Dungeon->GetGenerationSignature();
        const int32 Parts=Dungeon->Geometry.Num();
        Dungeon->ApplySceneryDetail(false);
        const bool Low=CorrectVisibility(false);
        Dungeon->ApplySceneryDetail(true);
        const bool High=CorrectVisibility(true);
        Dungeon->ApplySceneryDetail(Detailed);
        Check(Low && High && CorrectVisibility(Detailed) && Parts==Dungeon->Geometry.Num() &&
            Dungeon->GetGenerationSignature()==Signature,
            FString::Printf(TEXT("REGION_V7 detail toggles live floor=%d low=%d high=%d same actors and route"),Floor,Low,High));
    }
    if (bEventAudit && Detailed)
    {
        FTransform Before, After;
        const bool Sampled=EntryDetail && EntryDetail->GetInstanceTransform(0,Before,true);
        Dungeon->TickScenery(.271f);
        Check(Sampled && EntryDetail->GetInstanceTransform(0,After,true) &&
            !After.GetLocation().Equals(Before.GetLocation(),.001) && !After.ContainsNaN(),
            FString::Printf(TEXT("REGION_V7 ambient movement floor=%d present and finite"),Floor));
    }
    // Both entries to each event need a readable plaque alongside the
    // passage. Keeping its inner edge outside the opening also avoids a
    // foreground sign obscuring the view from the next room's camera.
    int32 SideSigns=0;
    for (const auto& Room : Rooms)
    {
        if (Room.Type!=ERogueliteRoomType::Event) continue;
        for (int32 Id : Room.Neighbors)
        {
            const auto& Other = Rooms[Id];
            const FVector Out=(Room.Center-Other.Center).GetSafeNormal2D();
            const FVector Side(-Out.Y,Out.X,0);
            const double Edge=FMath::Abs(Out.X)>.5 ? Other.HalfExtent.X : Other.HalfExtent.Y;
            const FVector Portal=Other.Center+Out*Edge;
            SideSigns+=Emblems.ContainsByPredicate([&](const FVector& Point)
            {
                const FVector Local=Point-Portal;
                const double Lateral=FMath::Abs(FVector::DotProduct(Local,Side));
                return FMath::Abs(FVector::DotProduct(Local,Out))<170 && Lateral>=343 && Lateral<520 &&
                    Local.Z>200 && Local.Z<480;
            });
        }
    }
    Check(SideLinks.Num()==6 && MainLinks.Num()+SideLinks.Num()==Dungeon->GetDoors().Num() && BadBatches==0 &&
        SideSigns==4,FString::Printf(TEXT("REGION_V7 signs clear of camera=%d/4 main_links=%d side_links=%d bad_batches=%d"),
            SideSigns,MainLinks.Num(),SideLinks.Num(),BadBatches));
    int32 Plaques=0, Protected=0;
    for (const auto& Room : Rooms) for (int32 Link : Room.Neighbors)
    {
        const auto& Target=Rooms[Link];
        if (!Target.bElite && Target.Type!=ERogueliteRoomType::Shop && Target.Type!=ERogueliteRoomType::Event) continue;
        const FVector Out=(Target.Center-Room.Center).GetSafeNormal2D();
        const FVector Side(-Out.Y,Out.X,0);
        const double Extent=FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        for (int32 Sign : {-1,1})
        {
            if (!Target.bElite && Sign<0) continue;
            ++Plaques;
            const FVector Center=Room.Center+Out*(Extent-95)+Side*(369*Sign)+FVector(0,0,337);
            FHitResult Hit;
            const bool Blocked=GetWorld()->SweepSingleByChannel(Hit,Center-Out*223,Center+Out*104,FQuat::Identity,
                ECC_Camera,FCollisionShape::MakeSphere(18),FCollisionQueryParams(SCENE_QUERY_STAT(PlaqueCamera),false,Player));
            const auto* Board=Hit.GetComponent();
            const bool Correct=Blocked && Board && Hit.Distance<=202 && !Board->CanEverAffectNavigation() &&
                Board->GetCollisionResponseToChannel(ECC_Pawn)==ECR_Ignore &&
                Board->GetCollisionResponseToChannel(ECC_Visibility)==ECR_Ignore;
            Protected+=Correct;
            if (!Correct) UE_LOG(LogTemp,Warning,TEXT("REGION_V7 plaque lens room=%d link=%d side=%d actor=%s hit=%s distance=%.1f"),
                Room.Id,Link,Sign,*GetNameSafe(Hit.GetActor()),*GetNameSafe(Board),Hit.Distance);
        }
    }
    Check(Plaques>=10 && Plaques==Protected,
        FString::Printf(TEXT("REGION_V7 sign camera guards=%d/%d gameplay channels clear"),Protected,Plaques));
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






