#include "RogueliteDungeon.h"
#include "RogueliteExpedition.h"
#include "RogueliteRegionArt.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteRegionSky.h"
#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RoguelitePresentation.h"
#include "RogueliteHostileProjectile.h"
#include "EngineUtils.h"
#include "AIController.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/DirectionalLight.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "NavigationOctree.h"
#include "NavigationData.h"
#include "NavigationPath.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    using RogueRegion::Spacing;
    constexpr float DoorHalfWidth = 260;
    constexpr float WallHeight = 800;
    using RogueRegion::SitesPerPocket;
    constexpr float SpawnWarningSeconds = .85f;
    const FIntPoint Directions[] = { FIntPoint(1,0), FIntPoint(0,1), FIntPoint(-1,0), FIntPoint(0,-1) };
    void Tint(UStaticMeshComponent* Mesh, const FLinearColor& Color)
    {
        if (UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint")))
            if (UMaterialInstanceDynamic* MID = Mesh->CreateDynamicMaterialInstance(0, Material)) MID->SetVectorParameterValue(TEXT("Tint"), Color);
    }
    int32 AtGrid(const TArray<FRogueliteRoom>& Rooms, const FIntPoint& Grid)
    {
        return Rooms.IndexOfByPredicate([&](const FRogueliteRoom& Room) { return Room.Grid == Grid; });
    }
    bool IsBridgeFormation(int32 Floor, const FRogueliteRoom& Room)
    {
        return Floor == 2 && Room.Type == ERogueliteRoomType::Combat && !Room.bElite &&
            Room.TemplateIndex == 7 && Room.WaveNumber <= 2;
    }
    ERogueliteEnemyType BossType(int32 Floor)
    {
        using E = ERogueliteEnemyType;
        return Floor == 1 ? E::Guard : Floor == 2 ? E::Stormcaller : Floor == 3 ? E::IronRam : E::ZeroCore;
    }
}
ARogueliteRoomDoor::ARogueliteRoomDoor()
{
    PrimaryActorTick.bCanEverTick = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Gate")); RootComponent = Mesh;
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Mesh->SetCollisionObjectType(ECC_WorldStatic);
    // A newly registered door is open. A solid placeholder at the spawn
    // transform can otherwise cut the navigation mesh before initialization.
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(true);
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void ARogueliteRoomDoor::Initialize(int32 NewId, int32 A, int32 B, const FVector& InGround, float Yaw, float Height, const FLinearColor& Color)
{
    Id = NewId; RoomA = A; RoomB = B; Ground = InGround;
    SetActorRotation(FRotator(0, Yaw, 0));
    SetActorScale3D(FVector(.65f, DoorHalfWidth * 2 / 100, Height / 100));
    Tint(Mesh, Color);
    SetSealed(false, true);
}

void ARogueliteRoomDoor::SetSealed(bool bSealed, bool bInstant)
{
    TargetAlpha = bSealed ? 1.0f : 0.0f;
    if (bInstant) { Alpha = TargetAlpha; Tick(0); }
    else SetActorTickEnabled(Alpha != TargetAlpha);
}

void ARogueliteRoomDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Alpha = FMath::FInterpConstantTo(Alpha, TargetAlpha, DeltaSeconds, 2.5f);
    const float HalfHeight = GetActorScale3D().Z * 50.f;
    SetActorLocation(Ground + FVector(0, 0, FMath::Lerp(-HalfHeight - 12, HalfHeight, Alpha)));
    Mesh->SetCollisionEnabled(Alpha > .001f ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    if (Alpha == TargetAlpha) SetActorTickEnabled(false);
}

ARogueliteDungeon::ARogueliteDungeon()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

void ARogueliteDungeon::Generate(ARogueliteGameMode* OwnerMode, int32 Seed)
{
    if (!Rooms.IsEmpty() || !Geometry.IsEmpty()) DestroyFloor();
    WedgeCount = 0;
    bChartNextStation = bForgeEligible = false;
    Mode = OwnerMode;
    RunSeed = Seed;
    FloorNumber = FMath::Clamp(RogueExpedition::StartRegion(this), 1, GetTotalFloors());
    Depth = FMath::Clamp(RogueExpedition::Depth(this), 0, 5);
    GenerateFloor(!UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(), TEXT("fallbackmap")));
}

void ARogueliteDungeon::GenerateFloor(bool bForceFallback)
{
    if (!PreviewLayout(RunSeed, Rooms, bUsedFallback, bForceFallback, FloorNumber, bForgeEligible, Depth))
    {
        LastFailure = TEXT("区域结构验证失败");
        UE_LOG(LogTemp, Error, TEXT("DUNGEON_LAYOUT invalid floor=%d seed=%d"), FloorNumber, RunSeed);
        return;
    }
    if (bChartNextStation && FloorNumber == 3) Rooms[7].bCharted = true;
    BuildGeometry();
    UpdateDoors();
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_LAYOUT version=9 floor=%d seed=%d rooms=%d fallback=%d signature=%s"),
        FloorNumber, RunSeed, Rooms.Num(), bUsedFallback, *GetGenerationSignature());
}
AActor* ARogueliteDungeon::MakeBox(const FVector& Location, const FVector& Size, float Yaw, const FLinearColor& Color)
{
    return MakeBox(Location, Size, FRotator(0, Yaw, 0), Color);
}

AActor* ARogueliteDungeon::MakeBox(const FVector& Location, const FVector& Size, FRotator Rotation, const FLinearColor& Color)
{
    AStaticMeshActor* Box = GetWorld()->SpawnActor<AStaticMeshActor>(Location, Rotation);
    if (!Box) return nullptr;
    auto* Mesh = Box->GetStaticMeshComponent();
    // Actor roots default Static; configure runtime geometry while Movable before freezing it.
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Box->SetActorScale3D(Size / 100);
    Mesh->SetCollisionProfileName(TEXT("BlockAll")); Mesh->SetCollisionObjectType(ECC_WorldStatic);
    Tint(Mesh, Color); Mesh->SetMobility(EComponentMobility::Static);
    Geometry.Add(Box); return Box;
}

void ARogueliteDungeon::BuildGeometry()
{
    if (AActor* SkyBackdrop = SpawnRogueliteRegionSky(*GetWorld(), FloorNumber)) Geometry.Add(SkyBackdrop);
    const FLinearColor Wall = IsFinalArena() ? FLinearColor(.075f,.115f,.18f) :
        FloorNumber == 2 ? FLinearColor(.12f,.28f,.32f) : FloorNumber == 3 ? FLinearColor(.28f,.16f,.16f) : FLinearColor(FColor(105,112,91));
    const FLinearColor Trim = FloorNumber == 2 ? FLinearColor(.25f,.52f,.49f) : FloorNumber == 3 ? FLinearColor(.53f,.32f,.21f) : FLinearColor(FColor(159,143,106));
    // The five-metre forest rim clears jumps from the terrace and the full flight envelope.
    const float RimHeight = IsFinalArena() ? 425.f : FloorNumber == 1 ? 500.f : WallHeight;
    for (FRogueliteRoom& Room : Rooms)
    {
        const FLinearColor Floor = IsFinalArena() ? FLinearColor(.12f,.17f,.21f) : FloorNumber == 1 ? FLinearColor(.15f,.30f,.145f) :
            FloorNumber == 2 ? FLinearColor(.16f,.27f,.295f) : FLinearColor(.245f,.175f,.14f);
        MakeBox(Room.Center + FVector(0,0,-20), FVector(2 * Room.HalfExtent.X, 2 * Room.HalfExtent.Y,40), 0, Floor);
        for (const FIntPoint& Direction : Directions)
        {
            const FVector Out(Direction.X,Direction.Y,0), Side(-Direction.Y,Direction.X,0);
            const double Edge = Direction.X ? Room.HalfExtent.X : Room.HalfExtent.Y;
            const double Span = Direction.X ? Room.HalfExtent.Y : Room.HalfExtent.X;
            const int32 Neighbor = AtGrid(Rooms, Room.Grid+Direction);
            const bool Connected = Room.Neighbors.Contains(Neighbor);
            if (Connected)
            {
                const float Segment = Span - DoorHalfWidth;
                for (int32 Sign : {-1,1})
                    MakeBox(Room.Center + Out*Edge + Side * (Sign * (DoorHalfWidth+Segment*.5f)) + FVector(0,0,RimHeight*.5f), FVector(60,Segment+60,RimHeight), Out.Rotation().Yaw, Wall);
            }
            else MakeBox(Room.Center+Out*Edge+FVector(0,0,RimHeight*.5f), FVector(60,2 * Span + 60,RimHeight), Out.Rotation().Yaw, Wall);
        }
        BuildRegion(Room);
        BuildServiceProps(Room);
    }
    for (FRogueliteRoom& Room : Rooms)
        for (int32 Next : Room.Neighbors)
        {
            if (Next <= Room.Id) continue;
            const FVector Out = (Rooms[Next].Center-Room.Center).GetSafeNormal2D(), Side(-Out.Y,Out.X,0);
            const bool bAlongX = Room.Grid.X != Rooms[Next].Grid.X;
            const FVector A = Room.Center + Out * (bAlongX ? Room.HalfExtent.X : Room.HalfExtent.Y);
            const FVector B = Rooms[Next].Center - Out * (bAlongX ? Rooms[Next].HalfExtent.X : Rooms[Next].HalfExtent.Y);
            const FVector Mid = (A + B) * .5;
            const float CorridorLength = FVector::Dist2D(A, B) + 80;
            MakeBox(Mid+FVector(0,0,-20),FVector(CorridorLength,520,40),Out.Rotation().Yaw,Trim);
            for (int32 Sign : {-1,1}) MakeBox(Mid+Side*(Sign*290)+FVector(0,0,RimHeight*.5f),FVector(CorridorLength,60,RimHeight),Out.Rotation().Yaw,Wall);
            BuildConnector(Room,Rooms[Next],Mid,CorridorLength);
            if (ARogueliteRoomDoor* Door = GetWorld()->SpawnActor<ARogueliteRoomDoor>(Mid,Out.Rotation()))
            {
                Door->Initialize(Doors.Num(),Room.Id,Next,Mid,Out.Rotation().Yaw,RimHeight,Trim);
                Room.DoorIds.Add(Door->Id); Rooms[Next].DoorIds.Add(Door->Id); Doors.Add(Door);
            }
        }
    // Long shadows give the gate its silhouette. Keep a cooler, more overhead key on the water.
    static constexpr float Pitch[]={-42,-54,-37,-49};
    static constexpr float Energy[]={2.48f,2.29f,2.14f,2.46f};
    static const FColor Day[]={{255,242,208},{199,232,255},{255,196,152},{239,219,255}};
    static const FColor Bounce[]={{168,208,255},{255,226,191},{136,164,255},{145,201,255}};
    static constexpr float Exposure[]={.55f,.5f,.94f,.54f};
    const int32 Area=FMath::Clamp(FloorNumber-1,0,3);
    // Lighting the lanes manually prevents the camera from washing out the
    // floor as it emerges from a gate and keeps warnings stable while aiming.
    // The camp temporarily takes precedence over this volume at priority 25.
    if (auto* Volume=GetWorld()->SpawnActor<APostProcessVolume>())
    {
        Volume->bUnbound=true;
        Volume->Priority=10;
        auto& Post=Volume->Settings;
        Post.bOverride_AutoExposureMethod=true;
        Post.AutoExposureMethod=AEM_Manual;
        Post.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
        Post.AutoExposureApplyPhysicalCameraExposure=false;
        Post.bOverride_AutoExposureBias=true;
        Post.AutoExposureBias=Exposure[Area];
        Post.bOverride_BloomIntensity=true;
        Post.BloomIntensity=.20f;
        Post.bOverride_VignetteIntensity=true;
        Post.VignetteIntensity=.20f;
        Post.bOverride_LensFlareIntensity=true;
        Post.LensFlareIntensity=0;
        Geometry.Add(Volume);
    }
    if (ADirectionalLight* Sun=GetWorld()->SpawnActor<ADirectionalLight>(FVector(0,0,1200),FRotator(Pitch[Area],-34,0)))
    {
        Sun->Tags.Add(TEXT("SurveyDaylight"));
        auto* Key=Sun->GetLightComponent();
        Key->SetMobility(EComponentMobility::Movable);
        Key->SetLightColor(FLinearColor(Day[Area]));
        Key->SetIntensity(Energy[Area]);
        Geometry.Add(Sun);
    }
    if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>())
    { Sky->Tags.Add(TEXT("SurveyDaylight")); Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sky->GetLightComponent()->SetIntensity(1.2f); Sky->GetLightComponent()->RecaptureSky(); Geometry.Add(Sky); }
    if (auto* Fill=GetWorld()->SpawnActor<ADirectionalLight>(FVector(0,0,1450),FRotator(-22,146,0)))
    {
        Fill->Tags.Add(TEXT("SurveyDaylight"));
        auto* Source=Fill->GetLightComponent();
        Source->SetMobility(EComponentMobility::Movable);
        Source->SetCastShadows(false);
        Source->SetLightColor(FLinearColor(Bounce[Area]));
        Source->SetIntensity(Area==2?1.75f:1.12f);
        Geometry.Add(Fill);
    }
    FBox Extents(ForceInit);
    for (const FRogueliteRoom& Room : Rooms) { Extents+=Room.Center-FVector(Room.HalfExtent.X+200,Room.HalfExtent.Y+200,300); Extents+=Room.Center+FVector(Room.HalfExtent.X+200,Room.HalfExtent.Y+200,1100); }
    if (ANavMeshBoundsVolume* Bounds = GetWorld()->SpawnActor<ANavMeshBoundsVolume>(Extents.GetCenter(),FRotator::ZeroRotator))
    {
        UBoxComponent* Box = NewObject<UBoxComponent>(Bounds); Bounds->AddInstanceComponent(Box);
        Box->SetupAttachment(Bounds->GetRootComponent()); Box->SetBoxExtent(Extents.GetExtent());
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision); Box->SetCanEverAffectNavigation(false); Box->RegisterComponent(); Geometry.Add(Bounds);
        if (UNavigationSystemV1* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()))
        {
            Nav->OnNavigationBoundsUpdated(Bounds);
            const FBox Actual = Bounds->GetComponentsBoundingBox(true);
            UE_LOG(LogTemp,Display,TEXT("REGION_NAV floor=%d seed=%d planned=%s volume=%s"),
                FloorNumber,RunSeed,*Extents.ToCompactString(),*Actual.ToCompactString());
        }
    }
}

void ARogueliteDungeon::StartRun()
{
    if (bStarted || Rooms.IsEmpty()) return;
    const int32 RequestedFloor = FMath::Clamp(RogueExpedition::StartRegion(this),1,GetTotalFloors());
    if (!IsFinalArena() && WedgeCount == 0 && FloorNumber != RequestedFloor)
    {
        DestroyFloor();
        FloorNumber = RequestedFloor;
        GenerateFloor(!UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(),TEXT("fallbackmap")));
    }
    Depth = FMath::Clamp(RogueExpedition::Depth(this),0,5);
    bStarted = true;
    CurrentRoomId = 0;
    ActiveRoomId = INDEX_NONE;
    if (auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0)))
    {
        const FVector Forward = IsFinalArena() ? FVector::ForwardVector : Rooms[1].Center.GetSafeNormal2D();
        if (auto* Controller = Player->GetController()) Controller->SetControlRotation(FRotator(-22.,Forward.Rotation().Yaw,0));
        Player->SetActorRotation(Forward.Rotation());
        if (IsFinalArena())
            Player->SetActorLocation(Rooms[0].Center + FVector(-1500,0,100),false,nullptr,ETeleportType::TeleportPhysics);
    }
}

int32 ARogueliteDungeon::FindRoom(const FVector& Position, float Margin) const
{
    for (const FRogueliteRoom& Room : Rooms)
    {
        const FVector Delta=Position-Room.Center;
        if (FMath::Abs(Delta.X)<Room.HalfExtent.X-Margin && FMath::Abs(Delta.Y)<Room.HalfExtent.Y-Margin && Delta.Z>-100 && Delta.Z<650) return Room.Id;
    }
    return INDEX_NONE;
}

int32 ARogueliteDungeon::FindApproach(const FRogueliteRoom& Room,const FVector& Position,double NeighborInset) const
{
    // Test actual connectors. Adjacent grid cells may have a solid wall,
    // and opposite ends of a connector often have different room widths.
    const FVector Local=Position-Room.Center;
    for (int32 Id : Room.Neighbors)
    {
        const auto& Other=Rooms[Id];
        const FVector Out=(Other.Center-Room.Center).GetSafeNormal2D();
        const bool AlongX=FMath::Abs(Out.X)>.5;
        const double Here=AlongX ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const double There=AlongX ? Other.HalfExtent.X : Other.HalfExtent.Y;
        const double Forward=FVector::DotProduct(Local,Out);
        if (Forward>=Here-230. && Forward<=Spacing-There+NeighborInset &&
            FMath::Abs(AlongX ? Local.Y : Local.X)<=DoorHalfWidth-30.) return Id;
    }
    return INDEX_NONE;
}

FVector ARogueliteDungeon::GetRouteWaypoint(int32 ToRoom,const FVector& From) const
{
    if (!Rooms.IsValidIndex(CurrentRoomId) || !Rooms[CurrentRoomId].Neighbors.Contains(ToRoom)) return From;
    const auto& Room=Rooms[CurrentRoomId];
    // The controller and HUD can see a post-movement position before the
    // dungeon's next pre-physics tick transfers ownership of the room. Keep
    // aiming through the door all the way to the marker during that handoff.
    constexpr double MarkerInset=165.;
    const int32 Passage=FindApproach(Room,From,MarkerInset);
    if (Passage!=INDEX_NONE)
    {
        const auto& Neighbor=Rooms[Passage];
        const FVector Out=(Neighbor.Center-Room.Center).GetSafeNormal2D();
        const bool AlongX=FMath::Abs(Out.X)>.5;
        const double Here=AlongX ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const double There=AlongX ? Neighbor.HalfExtent.X : Neighbor.HalfExtent.Y;
        const FVector Delta=From-Room.Center;
        const double Along=FVector::DotProduct(Delta,Out);
        if (Passage==ToRoom && (FMath::Abs(AlongX ? Delta.Y : Delta.X)<185. || Along>Here-95.))
            return Neighbor.Center-Out*(There-MarkerInset);
        // A new pin while out on a side bridge may require turning back.
        // Re-enter through the same door before turning towards another.
        if (Along>Here-95.) return Room.Center+Out*(Here-225.);
    }
    // Do not rebuild the local visibility graph for repeated HUD reads or
    // tiny camera adjustments. Only the current gate's marker is cached.
    if (RouteGuide.Room==CurrentRoomId && RouteGuide.To==ToRoom &&
        FVector::DistSquared2D(From,RouteGuide.Waypoint)>FMath::Square(22.) &&
        FVector::DistSquared2D(From,RouteGuide.From)<FMath::Square(22.)) return RouteGuide.Waypoint;
    const FVector Out=(Rooms[ToRoom].Center-Room.Center).GetSafeNormal2D();
    const FVector Local=From-Room.Center;
    const auto Path=RogueRegionArt::GateTrail(Room,FloorNumber,Out,&Local);
    const FVector Goal=Path.Num()>=2 ? Room.Center+Path[1] : Room.Center;
    RouteGuide={CurrentRoomId,ToRoom,From,Goal};
    return Goal;
}

void ARogueliteDungeon::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bStarted || !Mode) return;
    if (GetWorld()->IsPaused())
    {
        // Only the non-interactive backdrop follows real time in a menu.
        TickScenery(0.f);
        return;
    }
    auto* Player=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    if (!Player || Player->IsDead() || Mode->IsRunOver())
    {
        if (Rooms.IsValidIndex(ActiveRoomId) && Pressure.Start >= 0)
            FinishPressureSample(Rooms[ActiveRoomId], TEXT("RunEnded"));
        return;
    }
    TickScenery(DeltaSeconds);
    if (bBossLootCollected && ActiveRoomId == INDEX_NONE)
    {
        bBossLootCollected = false;
        WedgeCount = FMath::Max(WedgeCount,FloorNumber);
        bRegionExitReady = true;
        SetEventMarker(Rooms[4]);
        if (RogueExpedition::Challenge(this) == EExpeditionChallenge::Region)
        {
            Mode->EndRun(true);
            return;
        }
        RogueExpedition::Checkpoint(this);
        if (FloorNumber == 1 && Mode->UsesJourneyFlow())
        {
            bAwaitingRegionChoice = true;
            if (auto* PC = Cast<ARoguelitePlayerController>(Player->GetController())) PC->ShowRegionComplete();
        }
        else Player->SetStatusMessage(FloorNumber == 3 ? TEXT("三枚定界楔已齐 · 前往中庭装置") : TEXT("定界楔已取得 · 前往金纹出口"));
        return;
    }
    if (bAwaitingRegionChoice) return;
    const int32 Inside = FindRoom(Player->GetActorLocation());
    if (Inside != TrialRoom && TrialRoom != INDEX_NONE) ReturnTrialWeapon(*Player);
    if (Inside != CurrentRoomId && CurrentRoomId == 7 && !Station.bFreeHeal && !bStationReminder)
    {
        bStationReminder = true;
        Player->SetStatusMessage(TEXT("驿站还有一次免费治疗，随时可折返"));
    }
    const int32 SafeInside=FindRoom(Player->GetActorLocation(),60);
    if (SafeInside != INDEX_NONE && SafeInside != CurrentRoomId)
    {
        // A detour may return through several cleared rooms before the next
        // fight. Commit once inside the safe room, never out on the bridge.
        if (Rooms[SafeInside].State==ERogueliteRoomState::Cleared) bNeedsCheckpoint=true;
        CurrentRoomId = SafeInside;
    }
    for (FRogueliteRoom& Room:Rooms) if (Room.bRetryNeedsExit && Inside!=Room.Id) Room.bRetryNeedsExit=false;
    if (ActiveRoomId==INDEX_NONE)
    {
        for (auto& Room : Rooms)
        {
            if (Room.Type!=ERogueliteRoomType::Combat || Room.State!=ERogueliteRoomState::Unvisited ||
                Room.bRetryNeedsExit) continue;
            const FVector At=Player->GetActorLocation();
            const FVector Delta=(At-Room.Center).GetAbs();
            if (Delta.X>=Room.HalfExtent.X+850 || Delta.Y>=Room.HalfExtent.Y+850) continue;
            const int32 Approach=FindApproach(Room,At);
            if (Approach==INDEX_NONE && Inside!=Room.Id) continue;
            // A glimpse from one loop must not fix deployment at the wrong
            // entrance after returning around the other side of the loop.
            if (!Room.Enemies.IsEmpty() && Approach!=INDEX_NONE && Room.StagedFrom!=Approach)
            {
                for (auto& Staged : Room.Enemies) if (Staged.IsValid()) Staged->Destroy();
                Room.Enemies.Reset();
            }
            if (Room.Enemies.IsEmpty())
            {
                Room.StagedFrom=Approach;
                StageFirstWave(Room);
            }
        }
        // Wait until the player's capsule clears the room threshold before raising its gates.
        if (Rooms.IsValidIndex(SafeInside))
        {
            FRogueliteRoom& Room=Rooms[SafeInside]; Room.bDiscovered=true;
            if (Room.State == ERogueliteRoomState::Unvisited && !Room.bRetryNeedsExit && !IsFinalArena())
                ActivateRoom(SafeInside,Player);
            if (bNeedsCheckpoint && IsSafeToSave() && Player->GetCharacterMovement()->IsMovingOnGround())
            {
                bNeedsCheckpoint = false;
                RogueExpedition::Checkpoint(this);
            }
        }
        return;
    }
    FRogueliteRoom& Room=Rooms[ActiveRoomId]; StateElapsed+=DeltaSeconds;
    if (Room.Type == ERogueliteRoomType::Event)
    {
        TickEvent(Room,*Player,DeltaSeconds);
        if (!IsEventRunning() || Room.EventId == 1 || Room.EventId == 7 || Player->IsDead()) return;
    }
    if (Room.State==ERogueliteRoomState::Sealing)
    {
        // The interior trigger is capsule-safe. Hold only the admission boundary until all gates finish.
        FVector Safe=Player->GetActorLocation()-Room.Center;
        Safe.X=FMath::Clamp(Safe.X,72.0-Room.HalfExtent.X,Room.HalfExtent.X-72.0);
        Safe.Y=FMath::Clamp(Safe.Y,72.0-Room.HalfExtent.Y,Room.HalfExtent.Y-72.0);
        if (!Safe.Equals(Player->GetActorLocation()-Room.Center,1)) { Player->GetCharacterMovement()->StopMovementImmediately(); Player->SetActorLocation(Room.Center+Safe,false,nullptr,ETeleportType::TeleportPhysics); }
        bool Ready=true; for(int32 Id:Room.DoorIds) Ready &= Doors[Id]->IsSealed();
        if (Ready && StateElapsed>=.45f)
        {
            DeployRoom(Room);
            if (!Room.bDeploymentComplete && StateElapsed>5) AbortDeployment(Room,TEXT("房内导航或合法生成点不可用"));
        }
    }
    else if (Room.State==ERogueliteRoomState::Combat)
    {
        CancelInvalidEscorts(Room);
        TickPressureSample(Room, Player, DeltaSeconds);
        if (Room.Type == ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex == 6)
            TickHazards(Room,*Player,DeltaSeconds);
        if (Player->IsDead()) return;
        if (Room.PendingEnemies > 0 && GetAliveEnemyCount(Room.Id) < LivingEnemyLimit(Room))
            DeployRoom(Room);
        if (Room.State != ERogueliteRoomState::Combat) return;
        RecoveryTimer+=DeltaSeconds;
        if (RecoveryTimer>=.5f) { RecoveryTimer=0; RecoverEnemies(Room); }
        if (Room.State!=ERogueliteRoomState::Combat) return;
        bool Missing=false;
        for (const auto& Enemy:Room.Enemies) if (!Enemy.IsValid() && !DefeatedEnemies.Contains(Enemy)) Missing=true;
        if(Missing) { AbortDeployment(Room,TEXT("遭遇对象异常丢失，已开放重试通路")); return; }
        if (Room.bDeploymentComplete && Room.PendingEnemies==0 && GetAliveEnemyCount(Room.Id)==0 && StateElapsed>.42f)
        {
            if (Room.Type == ERogueliteRoomType::Event)
            {
                if (Room.EventId == 2 && EscortHealth <= 0)
                    ResolveEvent(Room,ERogueEventState::Failed,TEXT("记录员已撤离，伏击已清除"));
                else if (Room.EventId == 6 || bEventWon) EventPrize(Room,*Player);
                return;
            }
            FinishPressureSample(Room, TEXT("Cleared"));
            ResetHazards();
            if (Room.WaveNumber < Room.WaveCount)
            {
                PrepareWave(Room, Room.WaveNumber + 1);
                Room.Enemies.Reset();
                Room.State = ERogueliteRoomState::Sealing;
                Room.bDeploymentComplete = false;
                StateElapsed = 0;
                Player->SetStatusMessage(FString::Printf(TEXT("下一波即将到来 · %d / %d"), Room.WaveNumber, Room.WaveCount));
            }
            else ClearRoom(Room,Player);
        }
    }
    else if(Room.State==ERogueliteRoomState::Opening)
    {
        bool Ready=true; for(int32 Id:Room.DoorIds) Ready &= !Doors[Id]->IsMoving();
        if (Ready)
        {
            Room.State = Room.bDeploymentComplete ? ERogueliteRoomState::Cleared : ERogueliteRoomState::Unvisited;
            ActiveRoomId = INDEX_NONE;
            if (Room.bRewardGranted && !Mode->IsRunOver()) RogueExpedition::Checkpoint(this);
        }
    }
}

void ARogueliteDungeon::ActivateRoom(int32 RoomId, ARoguelitePlayerCharacter* Player)
{
    FRogueliteRoom& Room=Rooms[RoomId];
    if (Room.Type != ERogueliteRoomType::Combat && Room.Type != ERogueliteRoomType::Boss)
    {
        Room.State = ERogueliteRoomState::Cleared;
        if (auto* Target = RogueRegion::SpawnPracticeTarget(GetWorld(),Room)) Geometry.Add(Target);
        bNeedsCheckpoint = true;
        if (Room.Type == ERogueliteRoomType::Shop)
        {
            Restock(*Player);
        }
        if (Room.Type == ERogueliteRoomType::Event)
        {
            PrepareEventChoices(Room,*Player);
        }
        return;
    }
    PrepareWave(Room, 1);
    if(Room.Type==ERogueliteRoomType::Boss && !IsBossUnlocked()) { Player->SetStatusMessage(TEXT("先清理三个主路战斗房，再挑战守卫")); return; }

    bNeedsCheckpoint = false;
    ResetHazards();
    Player->BeginCombatRoom(Room.Type == ERogueliteRoomType::Combat && !Room.bElite);
    if (auto* J=RogueJourney::Get(this); J && J->IsRecording()) J->BeginTrials(FloorNumber,RoomId);
    ActiveRoomId=RoomId; Room.State=ERogueliteRoomState::Sealing; Room.PendingEnemies=Room.EnemyCount;
    Room.bDeploymentComplete=false; Room.FailureReason.Empty(); StateElapsed=0;
    UpdateDoors(); Player->SetStatusMessage(TEXT("房门正在升起 · 准备战斗"));
    UE_LOG(LogTemp,Display,TEXT("DUNGEON_ROOM id=%d state=Sealing pending=%d"),Room.Id,Room.PendingEnemies);
}

bool ARogueliteDungeon::FindSpawnPoint(const FRogueliteRoom& Room,int32 Index,FVector& OutLocation, TConstArrayView<FVector> Reserved, bool bStaging) const
{
    UNavigationSystemV1* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    const auto* Player=UGameplayStatics::GetPlayerCharacter(this,0);
    if(!Nav || !Player) return false;
    FNavLocation PlayerFloor;
    if (!Nav->ProjectPointToNavigation(bStaging ? Room.Center : Player->GetActorLocation(), PlayerFloor, FVector(180,180,650))) return false;
    const int32 Pockets = Depth >= 1 && Room.WaveNumber > 1 ? 4 : Room.EnemyCount > 8 ? 3 : 2;
    const int32 SectorOrder[] = {0, 3, 1, 2};
    const int32 Pocket = Room.FirstPocket ^ SectorOrder[Index % Pockets];
    const auto Type = Room.EnemyTypes.IsValidIndex(Index) ? ERogueliteEnemyType(Room.EnemyTypes[Index]) : ERogueliteEnemyType::Grunt;
    if (Type == ERogueliteEnemyType::ZeroCore)
    {
        OutLocation = Room.Center + FVector(0,0,70);
        return true;
    }
    using E = ERogueliteEnemyType;
    const bool bWing = Type==E::WindDiver || Type==E::WindAlpha || Type==E::HoverArcher;
    auto Valid = [&](const FVector& Where)
    {
        FNavLocation Projected;
        if (!Nav->ProjectPointToNavigation(Where,Projected,FVector(80,80,160)) ||
            FindRoom(Projected.Location)!=Room.Id || FVector::Dist2D(Projected.Location,Player->GetActorLocation())<440) return false;
        const FVector Position = Projected.Location+FVector(0,0,70);
        if (Reserved.ContainsByPredicate([&](const FVector& Other){return FVector::DistSquared2D(Other,Position)<FMath::Square(140.0);})) return false;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonSpawn),false,Player);
        if (GetWorld()->OverlapBlockingTestByChannel(Position,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(43,61),Query)) return false;
        // The marker is on the walking surface. Reserve enough room for
        // the ascent to the real cruise height as well as the landing.
        if (bWing && GetWorld()->SweepTestByChannel(Position,Projected.Location+FVector(0,0,286),
            FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(42,53),Query)) return false;
        auto* Path = Nav->FindPathToLocationSynchronously(GetWorld(),Projected.Location,PlayerFloor.Location);
        if (!Path || !Path->IsValid() || Path->IsPartial()) return false;
        OutLocation = Position;
        return true;
    };
    // Regional roles prefer actual terrain. A blocked ledge, a moving hero or a
    // missing nav link falls through to the same tested sites as the front line.
    if (Room.Type == ERogueliteRoomType::Combat)
    {
        const double Bank = (Pocket & 2) ? 1. : -1.;
        using F = RogueRegion::EFeature;
        if (FloorNumber==1 && Room.Id==1 && Room.WaveNumber==1 && Type==E::Shooter && Rooms.IsValidIndex(0))
        {
            // From the entrance, show the archer just beyond a pillar.
            // Leave more than a second of travel before it can even aim
            // at a stationary newcomer, followed by the full shot warning.
            const int32 From = Rooms.IsValidIndex(Room.StagedFrom) ? Room.StagedFrom : 0;
            const FVector TowardDoor = (Rooms[From].Center-Room.Center).GetSafeNormal2D();
            const FVector Across(-TowardDoor.Y,TowardDoor.X,0);
            const double Edge = FMath::Abs(TowardDoor.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
            const FVector Threshold = Room.Center+TowardDoor*(Edge-96.)+FVector(0,0,96);
            const auto& Bow = RogueEnemyV8::Spec(Type);
            const double MinRange = Bow.NormalAttack.Range+Bow.MoveSpeed*1.25;
            const FCollisionQueryParams Sight(SCENE_QUERY_STAT(EntranceShooter),false,Player);
            for (const auto& Pillar : RogueRegion::Features(FloorNumber,Room))
            {
                if (Pillar.Type!=F::Pillar || FVector::DotProduct(Pillar.Base,TowardDoor)<=0.) continue;
                const double DepthToEdge = FVector::DotProduct(Pillar.Size,TowardDoor.GetAbs())*.5;
                const double WidthToEdge = FVector::DotProduct(Pillar.Size,Across.GetAbs())*.5;
                const FVector Rear = Room.Center+Pillar.Base-TowardDoor*(DepthToEdge+152.);
                const FVector Outside = Across*FMath::Sign(FVector::DotProduct(Pillar.Base,Across));
                for (double Side : {WidthToEdge+244.,-WidthToEdge-163.,WidthToEdge+306.})
                    if (Valid(Rear+Outside*Side) && FVector::Dist2D(OutLocation,Threshold)>MinRange &&
                        !GetWorld()->SweepTestByChannel(Threshold,OutLocation+FVector(0,0,29),FQuat::Identity,
                            ECC_Visibility,FCollisionShape::MakeSphere(28.f),Sight)) return true;
            }
        }
        if (FloorNumber==1 && !Room.bElite && Room.TemplateIndex==1 && Room.WaveNumber==1 && Type==E::Shooter)
        {
            // The stelae are at (+/-645,+/-620), with shorter cover on
            // the opposite diagonals. Keep a lateral escape down the room
            // centre, and require clear crossing sight lines into the court.
            const double End = ((Index & 1) ^ (Room.FirstPocket & 1)) ? 1. : -1.;
            const FCollisionQueryParams Sight(SCENE_QUERY_STAT(SteleVolley),false,Player);
            for (double Y : {376.,234.,-376.,-234.})
                for (double X : {1040.,1270.,875.,1510.})
                {
                    const FVector Site=Room.Center+FVector(End*X,(Room.FirstPocket & 2) ? Y : -Y,0);
                    if (!Valid(Site)) continue;
                    const FVector Eye=OutLocation+FVector(0,0,35);
                    if (!GetWorld()->LineTraceTestByChannel(Eye,Room.Center+FVector(0,0,99),ECC_Visibility,Sight))
                        return true;
                }
        }
        if (IsBridgeFormation(FloorNumber,Room))
        {
            // These positions are paired with the central 5 m deck and the
            // dry strips beyond the ramp ends in the 40 x 34 m bridge court.
            // Placement still uses the live capsule, navigation and path
            // checks, including when the player rushes an announced site.
            const double End = Room.FirstPocket & 1 ? 1. : -1.;
            if (Room.WaveNumber == 1 && Type == E::Grunt)
            {
                const int32 Patrol = Index == 0 ? 0 : Index-1;
                for (const double Forward : {End,-End})
                    for (double X : {1020.,1270.,750.})
                        if (Valid(Room.Center+FVector(Forward*(X + (Patrol ? 92 : -92)),(Patrol==0 ? 0 : Patrol==1 ? 158 : -158),10))) return true;
            }
            if (Room.WaveNumber == 2)
            {
                // One pair per bank. Deep expeditions also split each pair
                // across opposite ends while retaining both clear approaches.
                const double Side = ((Index & 1) ^ ((Room.FirstPocket >> 1) & 1)) ? 1. : -1.;
                const double Rear = Index >= 2 && Depth >= 1 ? -End : End;
                for (const double Forward : {Rear,-Rear})
                    for (double X : {Index >= 2 ? 1440. : 975.,1175.,615.,1570.})
                        if (Valid(Room.Center+FVector(Forward*X,Side*1360,0))) return true;
            }
        }
        if (Index>0 && !Reserved.IsEmpty() && Room.EnemyTypes.IsValidIndex(Index-1))
        {
            // Reserve a diagonal sight line between the support and its
            // actual ally. The side lane also leaves a route to the healer.
            const E Previous = E(Room.EnemyTypes[Index-1]);
            const bool bBehind = (Type==E::CoreMender && Previous==E::ForgeCharger) ||
                (Type==E::BellKeeper && Previous==E::Grunt);
            const bool bAhead = (Previous==E::MasterMender && Type==E::ForgeCharger) ||
                (Previous==E::BannerBulwark && Type==E::Grunt);
            if (bBehind || bAhead)
            {
                const FVector Ally = Reserved.Last();
                const FVector Forward = ((bStaging ? Room.Center : Player->GetActorLocation())-Ally).GetSafeNormal2D();
                const FVector Side(-Forward.Y,Forward.X,0);
                const FCollisionQueryParams Sight(SCENE_QUERY_STAT(SupportSpawn),false,Player);
                for (double Offset : {236.,-236.,354.,-354.})
                {
                    const FVector Site = Ally+Forward*(bBehind ? -268. : 268.)+Side*(Bank*Offset)-FVector(0,0,70);
                    if (Valid(Site) && !GetWorld()->LineTraceTestByChannel(OutLocation+FVector(0,0,32),
                        Ally+FVector(0,0,32),ECC_Visibility,Sight)) return true;
                }
            }
        }
        if (Type==E::SeedLobber || Type==E::TideCaster || (bWing && FloorNumber==3))
        {
            const F Deck = bWing ? F::Gantry : Type==E::SeedLobber ? F::Terrace : F::Quay;
            const auto Features = RogueRegion::Features(FloorNumber,Room);
            for (double Side : {Bank,-Bank})
                for (const auto& Shape : Features)
                {
                    if (Shape.Type!=Deck || Shape.Base.Y*Side<0.) continue;
                    const FVector Top = Room.Center+Shape.Base+FVector(0,0,Shape.Size.Z);
                    for (double Along : {0.,.29,-.29})
                        if (Valid(Top+FVector(Along*Shape.Size.X,0,0)) &&
                            FMath::Abs(OutLocation.Z-70.-Top.Z)<32.) return true;
                }
        }
        else if (Type==E::Riveter || Type==E::RuinsMite || (bWing && FloorNumber==1))
        {
            const auto Features = RogueRegion::Features(FloorNumber,Room);
            if (Type==E::WindDiver && Room.Id==1 && Room.WaveNumber==2 && Depth==0)
            {
                // A new player can finish the first wave anywhere in the
                // court. Prefer a visible outside flank near that position.
                const FVector Hero = Player->GetActorLocation();
                const FCollisionQueryParams Sight(SCENE_QUERY_STAT(FirstFlight),false,Player);
                TArray<FVector,TInlineAllocator<4>> Perches;
                for (const auto& Shape : Features)
                    if (Shape.Type==F::Pillar)
                    {
                        const double X = FMath::Sign(Shape.Base.X), Y = FMath::Sign(Shape.Base.Y);
                        Perches.Add(Room.Center+Shape.Base+FVector(X*(Shape.Size.X*.5+224.),-Y*134.,0));
                        Perches.Add(Room.Center+Shape.Base+FVector(-X*134.,Y*(Shape.Size.Y*.5+224.),0));
                    }
                Perches.StableSort([&](const FVector& A,const FVector& B)
                    { return FVector::DistSquared2D(A,Hero)<FVector::DistSquared2D(B,Hero); });
                for (const FVector& Site : Perches)
                    if (Valid(Site) && !GetWorld()->LineTraceTestByChannel(OutLocation+FVector(0,0,193),
                        Hero,ECC_Visibility,Sight)) return true;
            }
            for (double Side : {Bank,-Bank})
                for (const auto& Shape : Features)
                {
                    if (Shape.Base.Y*Side<0.) continue;
                    if (bWing)
                    {
                        if (Shape.Type!=F::Pillar && Shape.Type!=F::Root) continue;
                        const double Outer = Shape.Base.X>0 ? 1. : -1.;
                        const FVector Flank(Outer*(Shape.Size.X*.5+224.),-Side*134.,0);
                        if (Valid(Room.Center+Shape.Base+Flank)) return true;
                        continue;
                    }
                    if (Shape.Type!=(Type==E::Riveter ? F::Bench : F::Root)) continue;
                    const double Inward = Shape.Base.X>0 ? -1. : 1.;
                    const FVector Along(Inward*(Shape.Size.X*.5+149.),0,0);
                    const FVector Across(0,-Side*(Shape.Size.Y*.5+149.),0);
                    for (const FVector& Offset : {Along,Across,-Along,-Across})
                        if (Valid(Room.Center+Shape.Base+Offset)) return true;
                }
        }
        else if (Type==E::GateRoller || Type==E::TwinRoller)
        {
            const double End = Pocket&1 ? 1. : -1.;
            for (double Side : {Bank,-Bank})
                for (double X : {.48,-.48,.68,-.68,.25,-.25})
                {
                    const FVector Site = Room.Center+FVector(End*X*Room.HalfExtent.X,Side*.789*Room.HalfExtent.Y,0);
                    if (Valid(Site) && FMath::Abs(OutLocation.Y-Site.Y)<74. && OutLocation.Z-Room.Center.Z<108.) return true;
                }
        }
        else if (Type==E::WaterAmbusher)
        {
            for (double Side : {Bank,-Bank})
                for (double Y : {.37,.595,.235})
                    for (double X : {.45,-.45,.17,-.17})
                    {
                        const FVector Site = Room.Center+FVector(X*Room.HalfExtent.X,Y*Side*Room.HalfExtent.Y,0);
                        if (RogueRegion::InShallows(Room,Site) && Valid(Site) &&
                            RogueRegion::InShallows(Room,OutLocation)) return true;
                    }
        }
    }
    const bool Rear = Type == E::Shooter || Type == E::TideCaster || Type == E::SeedLobber ||
        Type == E::CoreMender || Type == E::BellKeeper || Type == E::MistMage;
    const int32 Slot = Rear ? SitesPerPocket-1 : (Index/Pockets)%SitesPerPocket;
    for (int32 Offset=0; Offset<Room.SpawnPoints.Num(); ++Offset)
    {
        const int32 CandidatePocket = (Pocket+Offset/SitesPerPocket)%4;
        const int32 CandidateSlot = (Slot+Offset)%SitesPerPocket;
        if (Valid(Room.SpawnPoints[CandidatePocket*SitesPerPocket+CandidateSlot])) return true;
    }
    return false;
}

bool ARogueliteDungeon::FindFormationPoint(const FRogueliteRoom& Room, int32 Index, FVector& OutLocation, TConstArrayView<FVector> Reserved, bool bStaging) const
{
    if (!Room.EnemyTypes.IsValidIndex(Index)) return false;
    const bool bOriginal = FindSpawnPoint(Room, Index, OutLocation, Reserved, bStaging);
    if (!RogueV8::UseBehavior() || Room.Type != ERogueliteRoomType::Combat || IsBridgeFormation(FloorNumber,Room) ||
        (Depth >= 1 && Room.WaveNumber > 1))
        return bOriginal;
    // All first-floor main entrances need a readable approach, including the mixed
    // rooms reached after opening the first chest. Keep the existing enemy roster.
    const bool bVanguard = Index == 0 && !Room.bElite && (!bStaging || (FloorNumber == 1 && Room.bMainRoute));
    const auto Type = ERogueliteEnemyType(Room.EnemyTypes[Index]);
    // Keep the first crawler at a real root, and an elite's front guard
    // within sight. Other melee slots may still close up to the entry.
    if (bOriginal && !bVanguard)
    {
        using E = ERogueliteEnemyType;
        if (Type==E::RuinsMite && Room.EnemyTypes.IndexOfByKey(uint8(E::RuinsMite))==Index)
            for (const auto& Shape : RogueRegion::Features(FloorNumber,Room))
            {
                if (Shape.Type!=RogueRegion::EFeature::Root) continue;
                const FVector Offset = (OutLocation-Room.Center-Shape.Base).GetAbs()-Shape.Size*.5;
                if (FMath::Max(Offset.X,Offset.Y)<230.) return true;
            }
        if (Index>0 && !Reserved.IsEmpty() && FVector::DistSquared2D(Reserved.Last(),OutLocation)<FMath::Square(560.))
        {
            const E Leader = E(Room.EnemyTypes[Index-1]);
            if ((Leader==E::MasterMender && Type==E::ForgeCharger) ||
                (Leader==E::BannerBulwark && Type==E::Grunt)) return true;
        }
    }
    const bool bGroundMelee = Type == ERogueliteEnemyType::Grunt || Type == ERogueliteEnemyType::Runner ||
        Type == ERogueliteEnemyType::RuinsMite || Type == ERogueliteEnemyType::ForgeCharger || Type == ERogueliteEnemyType::Bulwark;
    if (!bGroundMelee && Type != ERogueliteEnemyType::Shooter && Type != ERogueliteEnemyType::TideCaster) return bOriginal;
    if (!bVanguard && (!bGroundMelee || !bOriginal)) return bOriginal;
    return FindPressurePoint(Room, Index, OutLocation, Reserved, bStaging, bVanguard) || bOriginal;
}

bool ARogueliteDungeon::FindPressurePoint(const FRogueliteRoom& Room, int32 Index, FVector& OutLocation, TConstArrayView<FVector> Reserved, bool bStaging, bool bVanguard) const
{
    if (!RogueV8::UseBehavior() || Room.EnemyTypes.IsEmpty()) return false;
    const auto* Hero = UGameplayStatics::GetPlayerCharacter(this, 0);
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Hero || !Nav) return false;

    FVector Anchor = Hero->GetActorLocation();
    if (bStaging)
    {
        // The first actor is placed before entry. Measure from the threshold the hero
        // is approaching, not from the hero's still-moving corridor position.
        const ARogueliteRoomDoor* EntryDoor = nullptr;
        for (int32 DoorId : Room.DoorIds)
        {
            const auto* Door = Doors[DoorId].Get();
            if (Room.StagedFrom!=INDEX_NONE && Door->RoomA!=Room.StagedFrom && Door->RoomB!=Room.StagedFrom) continue;
            if (!EntryDoor || FVector::DistSquared2D(Anchor, Door->Ground) < FVector::DistSquared2D(Anchor, EntryDoor->Ground))
                EntryDoor = Door;
        }
        if (!EntryDoor) return false;
        const FVector Out = (EntryDoor->Ground - Room.Center).GetSafeNormal2D();
        const double Edge = FMath::Abs(Out.X) > .5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        Anchor = Room.Center + Out * (Edge - 72.) + FVector(0, 0, Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    }
    FNavLocation AnchorGround;
    if (!Nav->ProjectPointToNavigation(Anchor, AnchorGround, FVector(110,110,350))) return false;
    const auto Type = ERogueliteEnemyType(Room.EnemyTypes[Index]);
    const auto& Spec = RogueEnemyV8::Spec(Type);
    const double Speed = Spec.MoveSpeed * (1. + .024 * (FloorNumber - 1));
    const double AttackRange = Spec.NormalAttack.Range;
    const double PathLimit = AttackRange + Speed * 2.5;
    double OriginalPathLength = 0;
    if (!bVanguard)
    {
        auto* OriginalPath = Nav->FindPathToLocationSynchronously(GetWorld(), OutLocation - FVector(0,0,70), AnchorGround.Location);
        if (OriginalPath && OriginalPath->IsValid() && !OriginalPath->IsPartial())
        {
            OriginalPathLength = OriginalPath->GetPathLength();
            if (OriginalPathLength <= PathLimit) return true;
        }
    }
    const bool bShooter = Type == ERogueliteEnemyType::Shooter || Type == ERogueliteEnemyType::TideCaster || Type == ERogueliteEnemyType::HoverArcher;
    // A stationed front-line scout is visible before the room seals. Keep a clear
    // short approach from the actual doorway while the rest of the formation spreads.
    const bool bLaterEntrance = bStaging && FloorNumber == 1 && Room.bMainRoute && Room.Id != 1 && !bShooter;
    const float Min = bVanguard ? (bShooter ? 650.f : bLaterEntrance ? 480.f : 550.f) : 570.f;
    const float Max = bVanguard ? (bShooter ? 975.f : bLaterEntrance ? 650.f : 750.f) : float(PathLimit);
    const float Ideal = bVanguard ? (bShooter ? 800.f : bLaterEntrance ? 550.f : 650.f)
        : FMath::Clamp(float(AttackRange + Speed * (1.55 + (Index % 3) * .22)), Min + 35.f, Max - 25.f);
    double FinalPath = 0;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonVanguard), false, Hero);
    auto Accept = [&](const FVector& Candidate)
    {
        FNavLocation Ground;
        if (!Nav->ProjectPointToNavigation(Candidate, Ground, FVector(85,85,180))) return false;
        const FVector Point = Ground.Location + FVector(0,0,70);
        const double Distance = FVector::Dist2D(Point, Anchor);
        if (Distance < Min || Distance > Max || FindRoom(Point, 125.f) != Room.Id) return false;
        if (Reserved.ContainsByPredicate([&](const FVector& P){ return FVector::DistSquared2D(P, Point) < FMath::Square(265.); })) return false;
        if (FVector::DistSquared2D(Point, Hero->GetActorLocation()) < FMath::Square(440.)) return false;
        if (GetWorld()->OverlapBlockingTestByChannel(Point, FQuat::Identity, ECC_Pawn, FCollisionShape::MakeCapsule(43,61), Query)) return false;
        if (bVanguard && GetWorld()->LineTraceTestByChannel(Point, Anchor, ECC_Visibility, Query)) return false;
        if (FMath::Abs(Point.Z - Anchor.Z) > (bShooter ? 175. : 115.)) return false;
        auto* Path = Nav->FindPathToLocationSynchronously(GetWorld(), Ground.Location, AnchorGround.Location);
        if (!Path || !Path->IsValid() || Path->IsPartial()) return false;
        FinalPath = Path->GetPathLength();
        if (FinalPath > (bVanguard ? Distance * 1.40 : PathLimit)) return false;
        OutLocation = Point;
        return true;
    };
    TArray<FVector, TInlineAllocator<20>> Authored;
    for (const FVector& Point : Room.SpawnPoints)
    {
        const double Distance = FVector::Dist2D(Anchor, Point);
        if (Distance >= Min && Distance <= Max) Authored.Add(Point);
    }
    FVector Preferred = (bVanguard ? Room.Center - Anchor : OutLocation - Anchor).GetSafeNormal2D();
    if (Preferred.IsNearlyZero()) Preferred = FRotator(0, Room.FirstPocket * 90., 0).Vector();
    auto Score = [&](const FVector& P)
    {
        const FVector Dir = (P - Anchor).GetSafeNormal2D();
        double Cost = FMath::Abs(FVector::Dist2D(Anchor, P) - Ideal);
        if (!bVanguard)
        {
            Cost += (1. - FVector::DotProduct(Dir, Preferred)) * 140.;
            double NearestDirection = -1.;
            for (const FVector& Other : Reserved)
                NearestDirection = FMath::Max(NearestDirection, FVector::DotProduct(Dir, (Other - Anchor).GetSafeNormal2D()));
            Cost += FMath::Max(0., NearestDirection - .5) * 1200.;
        }
        return Cost;
    };
    Authored.StableSort([&](const FVector& A, const FVector& B){ return Score(A) < Score(B); });
    bool bAuthored = false;
    for (const FVector& Candidate : Authored)
        if (Accept(Candidate)) { bAuthored = true; break; }
    if (!bAuthored)
    {
        const int32 Side = ((Room.FirstPocket + Index) & 1) ? -1 : 1;
        const float Angles[] = {30, -30, 0, 65, -65, 100, -100, 150, -150, 180};
        bool bFound = false;
        TArray<FVector, TInlineAllocator<30>> Alternatives;
        for (float Radius : {Ideal, Min + 25.f, Max - 25.f})
            for (float Yaw : Angles)
                Alternatives.Add(AnchorGround.Location + Preferred.RotateAngleAxis(Side * Yaw, FVector::UpVector) * Radius);
        if (!bVanguard)
            Alternatives.StableSort([&](const FVector& A, const FVector& B){ return Score(A) < Score(B); });
        for (const FVector& Candidate : Alternatives)
        {
            if (Accept(Candidate)) { bFound = true; break; }
        }
        if (!bFound) return false;
    }
    if (!UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(), TEXT("v8telemetry")))
        UE_LOG(LogTemp, Display, TEXT("V8_FORMATION floor=%d room=%d wave=%d type=%d staged=%d source=%s distance=%.1f slot=%d lead=%d originalPath=%.1f path=%.1f approach=%.2f"),
            FloorNumber, Room.Id, Room.WaveNumber, int32(Type), int32(bStaging), bAuthored ? TEXT("authored") : TEXT("navigation"),
            FVector::Dist2D(OutLocation, Anchor), Index, int32(bVanguard), OriginalPathLength, FinalPath, FMath::Max(0., FinalPath - AttackRange) / Speed);
    return true;
}

void ARogueliteDungeon::StageFirstWave(FRogueliteRoom& Room)
{
    PrepareWave(Room, 1);
    TArray<FVector> Points;
    for (int32 I = 0; I < FMath::Min(Room.EnemyCount, LivingEnemyLimit(Room)); ++I)
    {
        FVector Point;
        if (!FindFormationPoint(Room, I, Point, Points, true)) return;
        Points.Add(Point);
    }
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    for (int32 I = 0; I < Points.Num(); ++I)
    {
        const FRotator Facing(0,(Room.Center - Points[I]).Rotation().Yaw,0);
        auto* Foe = GetWorld()->SpawnActor<ARogueliteEnemy>(Points[I], Facing, Params);
        if (!Foe)
        {
            for (auto& Staged : Room.Enemies) if (Staged.IsValid()) Staged->Destroy();
            Room.Enemies.Reset();
            return;
        }
        Foe->Configure(ERogueliteEnemyType(Room.EnemyTypes[I]), 1.f + (FloorNumber - 1) * .12f, FloorNumber);
        Foe->SetActorTickEnabled(false);
        Room.Enemies.Add(Foe);
    }
}

void ARogueliteDungeon::DeployRoom(FRogueliteRoom& Room)
{
    const bool bOpeningBatch = Room.State == ERogueliteRoomState::Sealing;
    if (!bOpeningBatch && (Room.State != ERogueliteRoomState::Combat || Room.PendingEnemies <= 0)) return;
    if(bFailNextDeployment) { bFailNextDeployment=false; AbortDeployment(Room,TEXT("验证注入：本次部署失败")); return; }
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    if (!Hero) return;
    if (bOpeningBatch && !Room.Enemies.IsEmpty() && Room.WaveNumber == 1)
    {
        Room.NextSpawnIndex = Room.Enemies.Num();
        Room.PendingEnemies = Room.EnemyCount - Room.NextSpawnIndex;
        Room.bDeploymentComplete = Room.PendingEnemies == 0;
        Room.State = ERogueliteRoomState::Combat;
        StateElapsed = 0;
        BeginPressureSample(Room, Hero);
        for (auto& Foe : Room.Enemies)
            if (Foe.IsValid()) { LastEnemyPositions.Add(Foe,Foe->GetActorLocation()); Foe->SetActorTickEnabled(true); }
        UE_LOG(LogTemp,Display,TEXT("DUNGEON_ROOM id=%d state=Combat alive=%d floor=%d wave=1 waves=%d staged=1"),Room.Id,GetAliveEnemyCount(Room.Id),FloorNumber,Room.WaveCount);
        return;
    }
    if (Room.AnnouncedSpawns.IsEmpty())
    {
        TArray<FVector> Points;
        const int32 BatchSize = FMath::Min(Room.PendingEnemies, LivingEnemyLimit(Room) - GetAliveEnemyCount(Room.Id));
        for (int32 Offset = 0; Offset < BatchSize; ++Offset)
        {
            FVector Point;
            const int32 Index = Room.NextSpawnIndex + Offset;
            if (!FindFormationPoint(Room, Index, Point, Points, false)) break;
            Points.Add(Point);
        }
        if (Points.IsEmpty())
        {
            const double Now = GetWorld()->GetTimeSeconds();
            if (!bOpeningBatch && Room.ReinforcementBlockedSince < 0) Room.ReinforcementBlockedSince = Now;
            if (!bOpeningBatch && Now - Room.ReinforcementBlockedSince > 5 && GetAliveEnemyCount(Room.Id) == 0)
                AbortDeployment(Room, TEXT("增援生成点不可用，已开放重试通路"));
            return;
        }
        Room.ReinforcementBlockedSince = -1;
        Room.AnnouncedSpawns = MoveTemp(Points);
        const float Notice = SpawnWarningSeconds * FMath::Max(1.f,RogueExpedition::WarningScale(this));
        Room.SpawnAt = GetWorld()->GetTimeSeconds() + Notice;
        for (const FVector& P : Room.AnnouncedSpawns)
        {
            auto* Mark = ARoguelitePresentation::SpawnWarning(GetWorld(), P - FVector(0,0,66), Notice);
            if (auto* Caller = EscortCaller.Get(); Caller && EscortFirstIndex!=INDEX_NONE && Room.NextSpawnIndex>=EscortFirstIndex)
                Caller->RegisterEscortWarning(Mark);
        }
        return;
    }
    if (GetWorld()->GetTimeSeconds() < Room.SpawnAt) return;
    // A dash into a marked site must not materialize an enemy on the player's capsule.
    if (Room.AnnouncedSpawns.ContainsByPredicate([&](const FVector& P){return FVector::DistSquared2D(P, Hero->GetActorLocation()) < FMath::Square(175.0);}))
    {
        Room.AnnouncedSpawns.Reset();
        if (bOpeningBatch) StateElapsed = .45f;
        return;
    }
    const TArray<FVector> Locations = MoveTemp(Room.AnnouncedSpawns);
    for (const FVector& Location : Locations)
    {
        ARogueliteEnemy* Enemy=nullptr;
        if (Room.Type == ERogueliteRoomType::Boss && Room.EnemyTypes[Room.NextSpawnIndex] == uint8(GetBossTypeForFloor()))
        {
            if (Mode->SpawnBossAt(Location-FVector(0,0,70))) Enemy = Mode->GetBoss();
        }
        else
        {
            FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
            Enemy=GetWorld()->SpawnActor<ARogueliteEnemy>(Location,FRotator::ZeroRotator,Params);
            if(Enemy) Enemy->Configure(ERogueliteEnemyType(Room.EnemyTypes[Room.NextSpawnIndex]), 1.0f + (FloorNumber - 1) * .12f, FloorNumber);
        }
        // A living foe can move onto a marked site. Reannounce the unspawned remainder.
        if (!Enemy) break;
        if (RogueV8::UseBehavior()) Enemy->ArmSpawnProtection(.25f);
        Room.Enemies.Add(Enemy);
        LastEnemyPositions.Add(Enemy, Enemy->GetActorLocation());
        ++Room.NextSpawnIndex;
        --Room.PendingEnemies;
    }
    if (Room.Enemies.IsEmpty()) return;
    Room.bDeploymentComplete = Room.PendingEnemies == 0;
    if (!bOpeningBatch && Pressure.Start >= 0) Pressure.PeakAlive = FMath::Max(Pressure.PeakAlive, GetAliveEnemyCount(Room.Id));
    if (bOpeningBatch)
    {
        Room.State = ERogueliteRoomState::Combat;
        StateElapsed = 0;
        BeginPressureSample(Room, Hero);
        Hero->SetStatusMessage(FString::Printf(TEXT("%s · 第 %d / %d 波"), *GetFloorName(), Room.WaveNumber, Room.WaveCount));
    }
    UE_LOG(LogTemp,Display,TEXT("DUNGEON_ROOM id=%d state=Combat alive=%d pending=%d floor=%d wave=%d waves=%d"),Room.Id,GetAliveEnemyCount(Room.Id),Room.PendingEnemies,FloorNumber,Room.WaveNumber,Room.WaveCount);
}

void ARogueliteDungeon::AbortDeployment(FRogueliteRoom& Room,const FString& Reason)
{
    ResetHazards();
    if (Room.Type == ERogueliteRoomType::Event)
    {
        LastFailure = Reason;
        StopEvent(Room);
        Room.EventState = ERogueEventState::Available;
        SetEventMarker(Room);
        if (auto* Hero = HeroInRoom(Room.Id)) Hero->SetStatusMessage(TEXT("护卫部署中断 · 可重新尝试"));
        return;
    }
    if (IsFinalArena())
    {
        bFinalConfirmed = false;
        SetEventMarker(Room);
    }
    FinishPressureSample(Room, TEXT("Retry"));
    for(const auto& Enemy:Room.Enemies)
	{
		LastEnemyPositions.Remove(Enemy); EnemyStuckTime.Remove(Enemy);
		if(Enemy.IsValid()) Enemy->Destroy();
	}
    Room.Enemies.Reset(); Room.PendingEnemies=Room.EnemyCount; Room.bDeploymentComplete=false;
    Room.FailureReason=LastFailure=Reason; Room.bRetryNeedsExit=!IsFinalArena(); Room.State=ERogueliteRoomState::Opening;
    StateElapsed=0; UpdateDoors();
    if(auto* Player=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0))) Player->SetStatusMessage(TEXT("遭遇暂不可用 · 房门已开放，请退出后重新进入"));
    UE_LOG(LogTemp,Warning,TEXT("DUNGEON_RECOVERY room=%d reason=%s reward=0"),Room.Id,*Reason);
}

bool ARogueliteDungeon::NotifyEnemyDefeated(ARogueliteEnemy* Enemy)
{
	if (!Enemy || Enemy->IsAlive()) return false;
    const int32 Id=GetEnemyRoomId(Enemy);
    if(!Rooms.IsValidIndex(Id) || Id!=ActiveRoomId || DefeatedEnemies.Contains(Enemy)) return false;
    if (Enemy->GetEnemyType() == ERogueliteEnemyType::ZeroCore)
        bFinalDefeated = IsFinalArena() && bFinalConfirmed && Enemy->GetLockedWedges() == 3;
    DefeatedEnemies.Add(Enemy); StateElapsed=0; // Resolve on a later tick; player death wins simultaneous outcomes.
    CancelEnemyAttack(Enemy);
	LastEnemyPositions.Remove(Enemy); EnemyStuckTime.Remove(Enemy);
    return true;
}

bool ARogueliteDungeon::SpawnReward(FRogueliteRoom& Room)
{
    if (Room.RewardChest.IsValid() || Room.bRewardClaimed || IsFinalArena()) return false;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const bool bBoss = Room.Type == ERogueliteRoomType::Boss;
    const bool bHighBank=FloorNumber==2 && !bBoss && !Room.bElite && Room.TemplateIndex==7;
    const FVector ChestGround = Room.Center + (bHighBank ? FVector(-785,1010,88) :
        FloorNumber==2 ? FVector(0,0,12) : FVector::ZeroVector);
    auto* Chest = GetWorld()->SpawnActor<ARogueliteChest>(ChestGround, FRotator::ZeroRotator, Params);
    if (!Chest) return false;
    FRandomStream Loot(int32(uint32(RunSeed) ^ uint32(Room.Id * 15991 + FloorNumber * 7177)));
    const int32 Roll = Loot.RandRange(0,99);
    int32 Tier = bBoss || Room.bElite || Roll < 8 + FloorNumber * 2 ? 2 : Roll < 35 + FloorNumber * 6 ? 1 : 0;
    if (FloorNumber == 1 && !bBoss && !Room.bElite) Tier = FMath::Min(Tier, 1);
    if (Room.Id == 1) Tier = 1;
    if (Room.Id == 2) Tier = FMath::Max(1,Tier);
    Chest->Configure(Tier, RunSeed, FloorNumber, Room.Id, bBoss, Room.bElite);
    Room.RewardChest = Chest;
    Chest->OnLootCollected.AddUObject(this, &ARogueliteDungeon::MarkLootClaimed, Room.Id);
    Geometry.Add(Chest);
    return true;
}

void ARogueliteDungeon::MarkLootClaimed(int32 RoomId)
{
    if (!Rooms.IsValidIndex(RoomId) || Rooms[RoomId].bRewardClaimed) return;
    FRogueliteRoom& Room = Rooms[RoomId];
    Room.bRewardClaimed = true;
    if (Room.Type == ERogueliteRoomType::Boss) OnBossLootCollected();
}

bool ARogueliteDungeon::IsRewardClaimed(int32 RoomId) const
{
    if (!Rooms.IsValidIndex(RoomId)) return false;
    const FRogueliteRoom& Room = Rooms[RoomId];
    // The chest checkpoints the grant before its lid animation has finished.
    return Room.bRewardClaimed || (Room.RewardChest.IsValid() && Room.RewardChest->IsRewardGranted());
}

int32 ARogueliteDungeon::GetWedgeCount() const
{
    return !IsFinalArena() && IsRewardClaimed(4) ? FloorNumber : WedgeCount;
}

void ARogueliteDungeon::ClearRoom(FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player)
{
    if (!Player || Player->IsDead() || Mode->IsRunOver() || Room.State != ERogueliteRoomState::Combat ||
        Room.bRewardGranted || Room.PendingEnemies > 0 || !Room.bDeploymentComplete || GetAliveEnemyCount(Room.Id) != 0) return;
    if (IsFinalArena())
    {
        if (!bFinalDefeated)
        {
            AbortDeployment(Room,TEXT("界轴装甲尚未解除"));
            return;
        }
        Room.State = ERogueliteRoomState::Cleared;
        ActiveRoomId = INDEX_NONE;
        Mode->EndRun(true);
        return;
    }
    if (!SpawnReward(Room)) return;
    const bool bBoss = Room.Type == ERogueliteRoomType::Boss;
    Room.bRewardGranted = true;
    ++Room.RewardCount;
    Room.State = ERogueliteRoomState::Opening;
    StateElapsed = 0;
    UpdateDoors();
    if (FloorNumber == 1 && Room.Id == 1) RogueJourney::Complete(Player, ERogueLesson::Observe);
    Player->CollectRoomRewards(bBoss);
    RogueExpedition::RoomCleared(this,FloorNumber,Room.Id,Room.bElite,bBoss);
    Player->SetStatusMessage(bBoss ? TEXT("守卫已败 · 开启金箱取得定界楔") :
        Room.bElite ? TEXT("精英已败 · 前往中央选择遗物") :
        FloorNumber==2 && Room.TemplateIndex==7 ? TEXT("清场奖励已入账 · 宝箱在桥外高堤上") :
        TEXT("清场奖励已入账 · 中央宝箱可领取"));
    ARoguelitePresentation::Sound(GetWorld(),TEXT("Upgrade"),Room.Center,.45f);
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_CLEAR floor=%d room=%d waves=%d rewards=%d"),
        FloorNumber, Room.Id, Room.WaveCount, Room.RewardCount);
    if (GetClearedMainRooms() == 3 && RogueExpedition::Challenge(this) == EExpeditionChallenge::Timed)
        Mode->EndRun(true);
}
void ARogueliteDungeon::UpdateDoors()
{
    for(ARogueliteRoomDoor* Door:Doors)
    {
        const auto IsFighting=[&](int32 Id){ return Rooms[Id].State==ERogueliteRoomState::Sealing || Rooms[Id].State==ERogueliteRoomState::Combat; };
        const bool BossGate=(Rooms[Door->RoomA].Type==ERogueliteRoomType::Boss || Rooms[Door->RoomB].Type==ERogueliteRoomType::Boss) && !IsBossUnlocked();
        Door->SetSealed(BossGate || IsFighting(Door->RoomA) || IsFighting(Door->RoomB),!bStarted);
    }
}

void ARogueliteDungeon::RecoverEnemies(FRogueliteRoom& Room)
{
    const auto* Player=UGameplayStatics::GetPlayerCharacter(this,0);
    for(int32 Index=0;Index<Room.Enemies.Num();++Index)
    {
        ARogueliteEnemy* Enemy=Room.Enemies[Index].Get(); if(!Enemy || !Enemy->IsAlive()) continue;
        if (Enemy->GetEnemyType() == ERogueliteEnemyType::ZeroCore) continue;
        const FVector Position=Enemy->GetActorLocation(), Delta=Position-Room.Center;
        const bool Outside=FMath::Abs(Delta.X)>Spacing *.5 || FMath::Abs(Delta.Y)>Spacing *.5 || Delta.Z<20 || Delta.Z>450;
        float& Stuck=EnemyStuckTime.FindOrAdd(Enemy);
        const FVector Last=LastEnemyPositions.FindRef(Enemy);
        const float StandOff = Enemy->IsRanged() ? 1350.0f : 180.0f;
        if(Player && FVector::Dist2D(Position,Player->GetActorLocation())>StandOff && FVector::Dist2D(Position,Last)<8 && !Enemy->IsTelegraphing() && !Enemy->IsRecovering()) Stuck+=.5f; else Stuck=0;
        LastEnemyPositions.Add(Enemy,Position);
        if(Outside || Stuck>6)
        {
            FVector Point;
            if(FindSpawnPoint(Room,Index,Point))
            { if(auto* AI=Cast<AAIController>(Enemy->GetController())) AI->StopMovement(); Enemy->GetCharacterMovement()->StopMovementImmediately(); Enemy->SetActorLocation(Point,false,nullptr,ETeleportType::TeleportPhysics); if (Enemy->IsAirborneFoe()) Enemy->ResetFlightAtFloor(Point-FVector(0,0,70)); else Enemy->GetCharacterMovement()->SetMovementMode(MOVE_Walking); Stuck=0; UE_LOG(LogTemp,Warning,TEXT("DUNGEON_ENEMY_RECOVER room=%d"),Room.Id); }
            else { AbortDeployment(Room,TEXT("敌人无法恢复到房内合法点")); return; }
        }
    }
}

int32 ARogueliteDungeon::GetWaveNumber() const
{
    return Rooms.IsValidIndex(CurrentRoomId) ? Rooms[CurrentRoomId].WaveNumber : 0;
}
int32 ARogueliteDungeon::GetWaveCount() const
{
    return Rooms.IsValidIndex(CurrentRoomId) ? Rooms[CurrentRoomId].WaveCount : 0;
}
FString ARogueliteDungeon::GetFloorName() const
{
    return FloorNumber == 1 ? TEXT("石门遗迹") : FloorNumber == 2 ? TEXT("潮汐回廊") :
        FloorNumber == 3 ? TEXT("赤铁熔炉") : TEXT("界轴中庭");
}
ERogueliteEnemyType ARogueliteDungeon::GetBossTypeForFloor() const
{
    return BossType(FloorNumber);
}
void ARogueliteDungeon::PrepareWave(FRogueliteRoom& Room, int32 Wave)
{
    PreviewWave(Room, RunSeed, FloorNumber, Wave, Depth);
}
void ARogueliteDungeon::OnBossLootCollected()
{
    bBossLootCollected = true;
}
void ARogueliteDungeon::DestroyFloor()
{
    ARoguelitePresentation::ResetTransientEffects(GetWorld());
    ResetHazards();
    for (const auto& Room : Rooms)
        for (const auto& Foe : Room.Enemies) if (Foe.IsValid()) Foe->Destroy();
    for (AActor* Actor : Geometry) if (IsValid(Actor)) Actor->Destroy();
    for (ARogueliteRoomDoor* Door : Doors) if (IsValid(Door)) Door->Destroy();
    for (TActorIterator<ARoguelitePickup> Pickup(GetWorld()); Pickup; ++Pickup) Pickup->Destroy();
    for (TActorIterator<ARogueliteHostileProjectile> Bolt(GetWorld()); Bolt; ++Bolt) Bolt->Destroy();
    Doors.Reset();
    Geometry.Reset();
    LastEnemyPositions.Reset();
    EnemyStuckTime.Reset();
    DefeatedEnemies.Reset();
    LastFailure.Empty();
    StateElapsed = RecoveryTimer = 0;
    Rooms.Reset();
    RouteGuide={};
    MovingProps.Reset();
    AttackReservations.Reset();
    AttackQueue.Reset();
    bStarted = false;
    bAwaitingRegionChoice = bBossLootCollected = bRegionExitReady = false;
    bFinalConfirmed = bFinalDefeated = bStationReminder = bNeedsCheckpoint = false;
    Station = {};
    TrialRoom = ActiveRoomId = INDEX_NONE;
    CurrentRoomId = 0;
    SceneryClock = 0;
    RegionAmbientClock = 0;
    ExitRecord.Reset();
    HarborSignal.Reset();
    SignalTime = 0;
    SignalLevel = INDEX_NONE;
    bSceneryDetailed = true;
}

void ARogueliteDungeon::AdvanceFloor(ARoguelitePlayerCharacter* Player)
{
    if (!Player || ActiveRoomId != INDEX_NONE || !bRegionExitReady || IsFinalArena() || GetWedgeCount() < FloorNumber) return;
    RogueExpedition::Checkpoint(this);
    WedgeCount = FloorNumber;
    DestroyFloor();
    Player->ResetFloorRewards();
    ++FloorNumber;
    bForgeEligible = false;
    for (int32 I=0; I<18; ++I) bForgeEligible |= Player->GetCircuitRank(I) == 1;
    GenerateFloor(!UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(),TEXT("fallbackmap")));
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->SetActorLocation(FVector(0,0,100), false, nullptr, ETeleportType::TeleportPhysics);
    StartRun();
    Player->SetStatusMessage(IsFinalArena() ? TEXT("界轴中庭 · 检查构筑，确认后启动机枢") :
        FString::Printf(TEXT("抵达第 %d 区 · %s"), FloorNumber, *GetFloorName()));
    RogueExpedition::Checkpoint(this);
}
int32 ARogueliteDungeon::GetAliveEnemyCount(int32 RoomId) const
{
    int32 Count=0; if(Rooms.IsValidIndex(RoomId)) for(const auto& Enemy:Rooms[RoomId].Enemies) if(Enemy.IsValid() && Enemy->IsAlive()) ++Count; return Count;
}
int32 ARogueliteDungeon::GetEnemyRoomId(const ARogueliteEnemy* Enemy) const
{
    if(!Enemy) return INDEX_NONE;
    for(const FRogueliteRoom& Room:Rooms) for(const auto& Candidate:Room.Enemies) if(Candidate.Get()==Enemy) return Room.Id;
    return INDEX_NONE;
}
bool ARogueliteDungeon::IsEnemyActiveForPlayer(const ARogueliteEnemy* Enemy) const
{
    if (!IsValid(Enemy) || !Enemy->IsAlive()) return false;
    if (Enemy->IsTrainingDummy())
        return ActiveRoomId == INDEX_NONE && Rooms.IsValidIndex(CurrentRoomId) &&
            (CurrentRoomId == 7 || Rooms[CurrentRoomId].EventId == 0) &&
            FindRoom(Enemy->GetActorLocation()) == CurrentRoomId;
    if (Enemy->GetEnemyType() == ERogueliteEnemyType::Device) return Enemy->CanTakeCombatHit();
    return Rooms.IsValidIndex(ActiveRoomId) && Rooms[ActiveRoomId].State == ERogueliteRoomState::Combat &&
        GetEnemyRoomId(Enemy) == ActiveRoomId;
}
bool ARogueliteDungeon::CanPlayerAttack() const
{
    return bStarted && Mode && !Mode->IsRunOver() && (!Rooms.IsValidIndex(ActiveRoomId) || Rooms[ActiveRoomId].State==ERogueliteRoomState::Combat);
}
int32 ARogueliteDungeon::GetClearedMainRooms() const
{
    int32 Count=0; for(const auto& Room:Rooms) if(Room.bMainRoute && Room.Type==ERogueliteRoomType::Combat && Room.bRewardGranted) ++Count; return Count;
}
FString ARogueliteDungeon::GetGenerationSignature() const
{
    FString Value = FString::Printf(TEXT("v9-f%d-d%d"),FloorNumber,Depth);
    for (const auto& Room : Rooms)
    {
        Value += FString::Printf(TEXT("|%d:%d,%d:%d:%d:%d"), Room.Id, Room.Grid.X, Room.Grid.Y,
            int32(Room.Type), Room.TemplateIndex,Room.EventId);
        for (int32 Next : Room.Neighbors) Value += FString::Printf(TEXT("n%d"), Next);
    }
    return Value;
}
bool ARogueliteDungeon::ValidateLayout() const
{
    if (!RogueRegion::ValidateGraph(Rooms) || Doors.Num() != (IsFinalArena() ? 0 : Rooms.Num()+1)) return false;
    for (const FRogueliteRoom& Room : Rooms)
    {
        TSet<int32> Seen;
        for (int32 Id : Room.DoorIds)
        {
            if (!Doors.IsValidIndex(Id) || !IsValid(Doors[Id].Get())) return false;
            const auto* Door = Doors[Id].Get();
            const int32 Other = Door->RoomA == Room.Id ? Door->RoomB : Door->RoomB == Room.Id ? Door->RoomA : INDEX_NONE;
            if (!Room.Neighbors.Contains(Other) || Seen.Contains(Other) || !Rooms[Other].DoorIds.Contains(Id)) return false;
            Seen.Add(Other);
        }
        if (Seen.Num() != Room.Neighbors.Num()) return false;
    }
    return true;
}
bool ARogueliteDungeon::ValidateNavigation() const
{
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    auto NotReady = [&](const TCHAR* Reason, int32 Id, const FVector& Point, FVector From = FVector::ZeroVector)
    {
        static double NextReport = 0;
        if (FPlatformTime::Seconds() >= NextReport)
        {
            const auto* Data = Nav ? Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate) : nullptr;
            const FBox Bounds = Data ? Data->GetBounds() : FBox(ForceInit);
            FNavLocation Closest;
            const bool Found = Nav && Nav->ProjectPointToNavigation(Point,Closest,FVector(500,500,500));
#if !UE_BUILD_SHIPPING
            if (Nav && Nav->GetNavOctree() && !Nav->IsNavigationBuildInProgress())
            {
                const FBox Probe = FBox::BuildAABB(Point,FVector(110,110,200));
                Nav->GetNavOctree()->FindElementsWithBoundsTest(Probe, [](const FNavigationOctreeElement& E)
                {
                    UE_LOG(LogTemp,Display,TEXT("REGION_NAV occupied=%s box=%s"),
                        *E.GetSourceElement()->GetFullName(),*E.Bounds.GetBox().ToCompactString());
                });
            }
#endif
            UE_LOG(LogTemp,Display,TEXT("REGION_NAV waiting=%s floor=%d id=%d point=%s from=%s nearest=%s seed=%d generating=%d data=%s bounds=%s"),
                Reason,FloorNumber,Id,*Point.ToCompactString(),*From.ToCompactString(),
                Found ? *Closest.Location.ToCompactString() : TEXT("none"),RunSeed,
                int32(Nav && Nav->IsNavigationBuildInProgress()),*GetNameSafe(Data),*Bounds.ToCompactString());
            NextReport = FPlatformTime::Seconds() + 3;
        }
        return false;
    };
    if (!Nav || !Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate))
        return NotReady(TEXT("navigation-system"),INDEX_NONE,FVector::ZeroVector);
    auto Connected = [&](FVector A,FVector B)
    {
        // Recast can return an empty path when both ends project to one point.
        if (FVector::DistSquared(A,B)<=1.) return true;
        const auto* Path = Nav->FindPathToLocationSynchronously(GetWorld(),A,B);
        return Path && Path->IsValid() && !Path->IsPartial();
    };
    // Closed boss gates intentionally split the graph. Every other projected
    // spawn, room centre and corridor segment must have a complete path.
    for (const auto& Room : Rooms)
    {
        FNavLocation Center;
        if (!Nav->ProjectPointToNavigation(Room.Center,Center,FVector(80,80,160)))
            return NotReady(TEXT("room-center"),Room.Id,Room.Center);
        for (const FVector& Point : Room.SpawnPoints)
        {
            FNavLocation End;
            if (!Nav->ProjectPointToNavigation(Point,End,FVector(100,100,160)))
                return NotReady(TEXT("spawn-projection"),Room.Id,Point);
            if (!Connected(Center.Location,End.Location))
                return NotReady(TEXT("spawn-path"),Room.Id,End.Location,Center.Location);
        }
    }
    for (const ARogueliteRoomDoor* Door : Doors)
    {
        const FVector Direction = (Rooms[Door->RoomB].Center-Rooms[Door->RoomA].Center).GetSafeNormal2D();
        const FVector Points[] = {Rooms[Door->RoomA].Center,Door->Ground-Direction*100,
            Door->Ground+Direction*100,Rooms[Door->RoomB].Center};
        FNavLocation Previous;
        for (int32 I=0; I<4; ++I)
        {
            FNavLocation Here;
            if (!Nav->ProjectPointToNavigation(Points[I],Here,FVector(50,50,160)))
                return NotReady(TEXT("gate-projection"),Door->Id,Points[I]);
            if (I && (I!=2 || Door->IsOpen()) && !Connected(Previous.Location,Here.Location))
                return NotReady(TEXT("gate-path"),Door->Id,Here.Location,Previous.Location);
            Previous = Here;
        }
    }
    return true;
}
bool ARogueliteDungeon::DebugFailNextDeployment()
{
    if (UE_BUILD_SHIPPING || (!FParse::Param(FCommandLine::Get(),TEXT("dungeonverify")) &&
        !FParse::Param(FCommandLine::Get(),TEXT("dungeonfaults")))) return false;
    bFailNextDeployment=true; return true;
}
