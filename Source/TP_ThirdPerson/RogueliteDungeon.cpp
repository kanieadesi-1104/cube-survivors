#include "RogueliteDungeon.h"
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
#include "Engine/SkyLight.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    constexpr float Spacing = 4700;
    constexpr float DoorHalfWidth = 260;
    constexpr float WallHeight = 800;
    constexpr int32 SitesPerPocket = 5;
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
    void AddRoom(TArray<FRogueliteRoom>& Rooms, const FIntPoint& Grid, ERogueliteRoomType Type, int32 Parent, bool Main)
    {
        FRogueliteRoom Room;
        Room.Id = Rooms.Num(); Room.Grid = Grid; Room.Center = FVector(Grid.X * Spacing, Grid.Y * Spacing, 0);
        Room.Type = Type; Room.bMainRoute = Main;
        if (Parent != INDEX_NONE) { Room.Neighbors.Add(Parent); Rooms[Parent].Neighbors.Add(Room.Id); }
        Rooms.Add(Room);
    }
    ERogueliteEnemyType BossType(int32 Floor)
    {
        return Floor == 1 ? ERogueliteEnemyType::Guard : Floor == 2 ? ERogueliteEnemyType::Stormcaller : ERogueliteEnemyType::IronRam;
    }

    int32 ThreatCost(ERogueliteEnemyType Type)
    {
        switch (Type)
        {
        case ERogueliteEnemyType::Bulwark:
        case ERogueliteEnemyType::TideCaster: return 3;
        case ERogueliteEnemyType::Runner:
        case ERogueliteEnemyType::ForgeCharger:
        case ERogueliteEnemyType::WindDiver:
        case ERogueliteEnemyType::HoverArcher:
        case ERogueliteEnemyType::Shooter: return 2;
        default: return 1;
        }
    }

    void PlanWave(FRogueliteRoom& Room, int32 Seed, int32 Floor, int32 Wave)
    {
        const bool bBossRoom = Room.Type == ERogueliteRoomType::Boss;
        Room.WaveNumber = Wave;
        Room.WaveCount = (Room.Type == ERogueliteRoomType::Start || Room.Type == ERogueliteRoomType::Passage) ? 0 : bBossRoom ? 2
            : !Room.bMainRoute && Floor >= 2 ? 4 : Room.TemplateIndex == 1 && Room.Id != 1 ? 2 : 3;
        Room.EnemyTypes.Reset();
        Room.AnnouncedSpawns.Reset();
        Room.NextSpawnIndex = 0;
        Room.ReinforcementBlockedSince = -1;
        Room.SpawnAt = 0;
        if (Room.WaveCount == 0) { Room.WaveNumber = 0; Room.EnemyCount = Room.PendingEnemies = 0; return; }
        if (bBossRoom && Wave == Room.WaveCount)
            Room.EnemyTypes.Add(uint8(BossType(Floor)));
        else
        {
            const int32 FormationSize[] = {5, 8, Room.WaveCount == 4 ? 9 : 5, 5};
            const int32 Count = bBossRoom ? 3 + Floor : FormationSize[Wave-1] + Floor + (Room.bMainRoute ? 0 : 1);
            FRandomStream Stream(uint32(Seed) ^ (uint32(Room.Id) * 982451653u) ^ uint32(Floor * 97 + Wave));
            Room.FirstPocket = (Room.Id + Floor + Wave + (uint32(Seed) % 4)) % 4;
            const int32 Ranged = Floor == 1 && Wave == 1 && Room.Id != 1 ? 0 : (Wave == 3 && Floor > 1 ? 2 : 1);
            // The first room introduces a single marked dive after the ground-only opening.
            // Later ordinary rooms mix a single flying foe into an existing slot.
            const bool bFlightWave = !bBossRoom && (Wave == Room.WaveCount || Wave == 2);
            const int32 FlightSlot = Ranged + (Floor >= 2 ? 2 : 1);
            const int32 SupportPremium = (bFlightWave ? 1 : 0) + Ranged + (Floor == 2 && Ranged > 0 ? 1 : 0)
                + (Floor == 3 ? 1 : 0) + (Wave >= 2 && Floor >= 2 ? 2 : 0);
            Room.ThreatBudget = Count + SupportPremium + Stream.RandRange(1,2);
            int32 Remaining = Room.ThreatBudget;
            while (Remaining > 0 && Room.EnemyTypes.Num() < Count + 1)
            {
                const int32 Index = Room.EnemyTypes.Num();
                ERogueliteEnemyType Type = ERogueliteEnemyType::Grunt;
                if (bFlightWave && Index == FlightSlot)
                    Type = Floor >= 2 && Wave == 2 ? ERogueliteEnemyType::HoverArcher : ERogueliteEnemyType::WindDiver;
                else if (Index < Ranged) Type = Floor == 2 && Index == 0 ? ERogueliteEnemyType::TideCaster : ERogueliteEnemyType::Shooter;
                else if (Index == Ranged && Floor == 3) Type = ERogueliteEnemyType::ForgeCharger;
                else if (Index == Ranged + 1 && Wave >= 2 && Floor >= 2) Type = ERogueliteEnemyType::Bulwark;
                else if (Floor == 1 && (Index == Ranged || Stream.FRand() < .42f)) Type = ERogueliteEnemyType::RuinsMite;
                else if (Stream.FRand() < .35f) Type = ERogueliteEnemyType::Runner;
                // Reserve one point for each remaining basic foe. Prefer a rusher if cheap picks
                // would leave unused points in the final slots.
                const int32 ReservedBasics = FMath::Max(0, Count - Index - 1) + (bFlightWave && Index < FlightSlot ? 1 : 0);
                if (Type == ERogueliteEnemyType::Grunt && Remaining > Count + 1 - Index && Index > Ranged + 1)
                    Type = ERogueliteEnemyType::Runner;
                if (ThreatCost(Type) + ReservedBasics > Remaining) Type = ERogueliteEnemyType::Grunt;
                Remaining -= ThreatCost(Type);
                Room.EnemyTypes.Add(uint8(Type));
            }
        }
        Room.EnemyCount = Room.PendingEnemies = Room.EnemyTypes.Num();
    }

    bool ValidGraph(const TArray<FRogueliteRoom>& Rooms)
    {
        if (Rooms.Num() < 7 || Rooms.Num() > 9) return false;
        TSet<int32> Seen; TArray<int32> Pending = {0};
        int32 MainCombat = 0, Bosses = 0; bool Fork = false;
        while (Pending.Num())
        {
            const int32 Id = Pending.Pop(EAllowShrinking::No);
            if (!Rooms.IsValidIndex(Id)) return false;
            if (Seen.Contains(Id)) continue;
            Seen.Add(Id);
            for (int32 Next : Rooms[Id].Neighbors)
            {
                if (!Rooms.IsValidIndex(Next) || !Rooms[Next].Neighbors.Contains(Id)) return false;
                const FIntPoint Delta = Rooms[Id].Grid - Rooms[Next].Grid;
                if (FMath::Abs(Delta.X) + FMath::Abs(Delta.Y) != 1) return false;
                Pending.Add(Next);
            }
        }
        for (int32 Index = 0; Index < Rooms.Num(); ++Index)
        {
            const FRogueliteRoom& Room = Rooms[Index];
            if (Room.Id != Index || Room.Neighbors.Num() > 4) return false;
            if (Room.bMainRoute && Room.Type == ERogueliteRoomType::Combat) ++MainCombat;
            if (Room.Type == ERogueliteRoomType::Boss) ++Bosses;
            if (Room.Type == ERogueliteRoomType::Combat && Room.Neighbors.Num() >= 3) Fork = true;
            for (int32 Other = Index + 1; Other < Rooms.Num(); ++Other) if (Room.Grid == Rooms[Other].Grid) return false;
        }
        const FRogueliteRoom* Boss = Rooms.FindByPredicate([](const auto& R) { return R.Type == ERogueliteRoomType::Boss; });
        int32 EdgeEnds = 0;
        for (const auto& Room : Rooms) EdgeEnds += Room.Neighbors.Num();
        return Seen.Num() == Rooms.Num() && MainCombat == 3 && Bosses == 1 && Fork
            && Boss->Neighbors.Num() == 1 && EdgeEnds == 2 * Rooms.Num();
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
    Mesh->SetCanEverAffectNavigation(true);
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
}

void ARogueliteRoomDoor::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Alpha = FMath::FInterpConstantTo(Alpha, TargetAlpha, DeltaSeconds, 2.5f);
    const float HalfHeight = GetActorScale3D().Z * 50.f;
    SetActorLocation(Ground + FVector(0, 0, FMath::Lerp(-HalfHeight - 12, HalfHeight, Alpha)));
    Mesh->SetCollisionEnabled(Alpha > .001f ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
}

ARogueliteDungeon::ARogueliteDungeon()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PrePhysics;
}

bool ARogueliteDungeon::PreviewLayout(int32 Seed, TArray<FRogueliteRoom>& OutRooms, bool& bFallback, bool bForceFallback)
{
    FRandomStream Random(Seed);
    bool Valid = false;
    for (int32 Attempt = 0; Attempt < 32 && !Valid && !bForceFallback; ++Attempt)
    {
        OutRooms.Reset();
        AddRoom(OutRooms, FIntPoint::ZeroValue, ERogueliteRoomType::Start, INDEX_NONE, true);
        for (int32 Main = 1; Main <= 4; ++Main)
        {
            TArray<FIntPoint> Choices;
            for (const FIntPoint& Direction : Directions)
            {
                FIntPoint Grid = OutRooms.Last().Grid + Direction;
                if (AtGrid(OutRooms, Grid) == INDEX_NONE) Choices.Add(Grid);
            }
            if (Choices.IsEmpty()) break;
            AddRoom(OutRooms, Choices[Random.RandRange(0, Choices.Num()-1)], Main == 4 ? ERogueliteRoomType::Boss : ERogueliteRoomType::Combat, Main-1, true);
        }
        if (OutRooms.Num() != 5) continue;
        // The trail visits one extra encounter, then a quiet landmark, before rejoining the main road.
        // Place the loop at the first fork so new players can choose it after their first reward.
        const FIntPoint Spine = OutRooms[2].Grid - OutRooms[1].Grid;
        const FIntPoint Side(-Spine.Y, Spine.X);
        const int32 Preferred = Random.RandRange(0, 1) ? 1 : -1;
        for (int32 Sign : {Preferred, -Preferred})
        {
            const FIntPoint Turn = Side * Sign;
            const FIntPoint First = OutRooms[1].Grid + Turn;
            const FIntPoint Second = OutRooms[2].Grid + Turn;
            if (AtGrid(OutRooms, First) != INDEX_NONE || AtGrid(OutRooms, Second) != INDEX_NONE) continue;
            AddRoom(OutRooms, First, ERogueliteRoomType::Combat, 1, false);
            AddRoom(OutRooms, Second, ERogueliteRoomType::Passage, 5, false);
            OutRooms[6].Neighbors.Add(2);
            OutRooms[2].Neighbors.Add(6);
            break;
        }
        if (OutRooms.Num() != 7) continue;
        const int32 Total = Random.RandRange(7, 9);
        while (OutRooms.Num() < Total)
        {
            TArray<TPair<int32,FIntPoint>> Choices;
            // Attach all optional branches before the boss; no branch can bypass main-route combat.
            for (int32 Parent = 1; Parent <= 3; ++Parent)
                for (const FIntPoint& Direction : Directions)
                {
                    const FIntPoint Grid = OutRooms[Parent].Grid + Direction;
                    if (AtGrid(OutRooms, Grid) == INDEX_NONE) Choices.Emplace(Parent, Grid);
                }
            if (Choices.IsEmpty()) break;
            const auto Choice = Choices[Random.RandRange(0, Choices.Num()-1)];
            AddRoom(OutRooms, Choice.Value, ERogueliteRoomType::Combat, Choice.Key, false);
        }
        Valid = ValidGraph(OutRooms);
    }
    bFallback = !Valid;
    if (bFallback)
    {
        OutRooms.Reset();
        AddRoom(OutRooms, FIntPoint(0,0), ERogueliteRoomType::Start, INDEX_NONE, true);
        AddRoom(OutRooms, FIntPoint(1,0), ERogueliteRoomType::Combat, 0, true);
        AddRoom(OutRooms, FIntPoint(2,0), ERogueliteRoomType::Combat, 1, true);
        AddRoom(OutRooms, FIntPoint(3,0), ERogueliteRoomType::Combat, 2, true);
        AddRoom(OutRooms, FIntPoint(4,0), ERogueliteRoomType::Boss, 3, true);
        AddRoom(OutRooms, FIntPoint(1,1), ERogueliteRoomType::Combat, 1, false);
        AddRoom(OutRooms, FIntPoint(2,1), ERogueliteRoomType::Passage, 5, false);
        OutRooms[6].Neighbors.Add(2);
        OutRooms[2].Neighbors.Add(6);
    }
    const int32 Rotation = Random.RandRange(0, 2);
    for (FRogueliteRoom& Room : OutRooms)
    {
        Room.TemplateIndex = Room.Type == ERogueliteRoomType::Combat ? (Rotation + Room.Id) % 3 : 0;
        if (Room.TemplateIndex == 1) Room.HalfExtent = FVector2D(2180, 1610);
        if (Room.TemplateIndex == 2) Room.HalfExtent = FVector2D(1610, 2180);
        PlanWave(Room, Seed, 1, 1);
        // Four groups of ground sites. Melee can spawn on the inside edge and shooters behind them.
        for (int32 Pocket = 0; Pocket < 4; ++Pocket)
        {
            const double X = (Pocket & 1 ? 1 : -1) * Room.HalfExtent.X;
            const double Y = (Pocket & 2 ? 1 : -1) * Room.HalfExtent.Y;
            for (FVector2D P : {FVector2D(.34,.12), FVector2D(.28,.61), FVector2D(.72,.48), FVector2D(.48,.83), FVector2D(.82,.82)})
            {
                // The deep footprint turns its terrain through 90 degrees. Keep the same safe
                // clearances from parapets and furnace bodies in these room-local coordinates.
                if (Room.TemplateIndex == 2) Swap(P.X, P.Y);
                Room.SpawnPoints.Add(Room.Center + FVector(X * P.X, Y * P.Y, 70));
            }
        }
    }
    OutRooms[0].State = ERogueliteRoomState::Cleared; OutRooms[0].bDiscovered = true;
    return ValidGraph(OutRooms);
}

void ARogueliteDungeon::Generate(ARogueliteGameMode* OwnerMode, int32 Seed)
{
    Mode = OwnerMode; RunSeed = Seed;
    const int32 FloorSeed = int32(uint32(Seed) + uint32(FloorNumber - 1) * 2246822519u);
    PreviewLayout(FloorSeed, Rooms, bUsedFallback, FParse::Param(FCommandLine::Get(), TEXT("fallbackmap")));
    for (auto& Room : Rooms) PrepareWave(Room, 1);
    BuildGeometry();
    UpdateDoors();
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_LAYOUT version=7 floor=%d seed=%d rooms=%d fallback=%d signature=%s"), FloorNumber, FloorSeed, Rooms.Num(), bUsedFallback, *GetGenerationSignature());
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
    const FLinearColor Wall = FloorNumber == 2 ? FLinearColor(.12f,.28f,.32f) : FloorNumber == 3 ? FLinearColor(.28f,.16f,.16f) : FLinearColor(FColor(105,112,91));
    const FLinearColor Trim = FloorNumber == 2 ? FLinearColor(.25f,.52f,.49f) : FloorNumber == 3 ? FLinearColor(.53f,.32f,.21f) : FLinearColor(FColor(159,143,106));
    // The five-metre forest rim clears jumps from the terrace and the full flight envelope.
    const float RimHeight = FloorNumber == 1 ? 500.f : WallHeight;
    for (FRogueliteRoom& Room : Rooms)
    {
        const FLinearColor Floor = FloorNumber == 1 ? FLinearColor(.15f,.30f,.145f) :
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
            if (ARogueliteRoomDoor* Door = GetWorld()->SpawnActor<ARogueliteRoomDoor>())
            {
                Door->Initialize(Doors.Num(),Room.Id,Next,Mid,Out.Rotation().Yaw,RimHeight,Trim);
                Room.DoorIds.Add(Door->Id); Rooms[Next].DoorIds.Add(Door->Id); Doors.Add(Door);
            }
        }
    if (ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0,0,1200),FRotator(-58,-28,0)))
    { Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sun->GetLightComponent()->SetIntensity(4); Geometry.Add(Sun); }
    if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>())
    { Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sky->GetLightComponent()->SetIntensity(1.2f); Sky->GetLightComponent()->RecaptureSky(); Geometry.Add(Sky); }
    FBox Extents(ForceInit);
    for (const FRogueliteRoom& Room : Rooms) { Extents+=Room.Center-FVector(Room.HalfExtent.X+200,Room.HalfExtent.Y+200,300); Extents+=Room.Center+FVector(Room.HalfExtent.X+200,Room.HalfExtent.Y+200,1100); }
    if (ANavMeshBoundsVolume* Bounds = GetWorld()->SpawnActor<ANavMeshBoundsVolume>(Extents.GetCenter(),FRotator::ZeroRotator))
    {
        UBoxComponent* Box = NewObject<UBoxComponent>(Bounds); Bounds->AddInstanceComponent(Box);
        Box->SetupAttachment(Bounds->GetRootComponent()); Box->SetBoxExtent(Extents.GetExtent());
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision); Box->SetCanEverAffectNavigation(false); Box->RegisterComponent(); Geometry.Add(Bounds);
        if (UNavigationSystemV1* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld())) Nav->OnNavigationBoundsUpdated(Bounds);
    }
}

void ARogueliteDungeon::StartRun()
{
    bStarted = true; CurrentRoomId = 0; ActiveRoomId = INDEX_NONE;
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

void ARogueliteDungeon::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bStarted || !Mode) return;
    auto* Player=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    if (!Player || Player->IsDead() || Mode->IsRunOver())
    {
        if (Rooms.IsValidIndex(ActiveRoomId) && Pressure.Start >= 0)
            FinishPressureSample(Rooms[ActiveRoomId], TEXT("RunEnded"));
        return;
    }
    if (bBossLootCollected)
    {
        bBossLootCollected = false;
        if (FloorNumber == GetTotalFloors()) Mode->EndRun(true);
        else if (FloorNumber == 1 && Mode->UsesJourneyFlow())
        {
            bAwaitingRegionChoice = true;
            if (auto* PC = Cast<ARoguelitePlayerController>(Player->GetController())) PC->ShowRegionComplete();
        }
        else AdvanceFloor(Player);
        return;
    }
    if (bAwaitingRegionChoice) return;
    const int32 Inside=FindRoom(Player->GetActorLocation());
    if (Inside!=INDEX_NONE) CurrentRoomId=Inside;
    for (FRogueliteRoom& Room:Rooms) if (Room.bRetryNeedsExit && Inside!=Room.Id) Room.bRetryNeedsExit=false;
    if (ActiveRoomId==INDEX_NONE)
    {
        for (auto& Room : Rooms)
        {
            const FVector Delta = Player->GetActorLocation() - Room.Center;
            if (Room.Type == ERogueliteRoomType::Combat && Room.State == ERogueliteRoomState::Unvisited
                && Room.Enemies.IsEmpty() && !Room.bRetryNeedsExit
                && FMath::Abs(Delta.X) < Room.HalfExtent.X + 850 && FMath::Abs(Delta.Y) < Room.HalfExtent.Y + 850)
                StageFirstWave(Room);
        }
        // Wait until the player's capsule clears the room threshold before raising its gates.
        const int32 SafeInside=FindRoom(Player->GetActorLocation(),60);
        if (Rooms.IsValidIndex(SafeInside))
        {
            FRogueliteRoom& Room=Rooms[SafeInside]; Room.bDiscovered=true;
            if (Room.State==ERogueliteRoomState::Unvisited && !Room.bRetryNeedsExit) ActivateRoom(SafeInside,Player);
        }
        return;
    }
    FRogueliteRoom& Room=Rooms[ActiveRoomId]; StateElapsed+=DeltaSeconds;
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
        TickPressureSample(Room, Player, DeltaSeconds);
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
            FinishPressureSample(Room, TEXT("Cleared"));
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
        if(Ready)
		{
			Room.State=Room.bDeploymentComplete?ERogueliteRoomState::Cleared:ERogueliteRoomState::Unvisited;
			ActiveRoomId=INDEX_NONE;

		}
    }
}

void ARogueliteDungeon::ActivateRoom(int32 RoomId, ARoguelitePlayerCharacter* Player)
{
    FRogueliteRoom& Room=Rooms[RoomId];
    if(Room.Type==ERogueliteRoomType::Start || Room.Type==ERogueliteRoomType::Passage) { Room.State=ERogueliteRoomState::Cleared; return; }
    PrepareWave(Room, 1);
    if(Room.Type==ERogueliteRoomType::Boss && !IsBossUnlocked()) { Player->SetStatusMessage(TEXT("先清理三个主路战斗房，再挑战守卫")); return; }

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
    const int32 Pockets = Room.EnemyCount > 8 ? 3 : 2;
    const int32 SectorOrder[] = {0, 3, 1};
    const int32 Pocket = (Room.FirstPocket + SectorOrder[Index % Pockets]) % 4;
    const auto Type = Room.EnemyTypes.IsValidIndex(Index) ? ERogueliteEnemyType(Room.EnemyTypes[Index]) : ERogueliteEnemyType::Grunt;
    const bool bRear = Type == ERogueliteEnemyType::Shooter || Type == ERogueliteEnemyType::TideCaster;
    const int32 Slot = bRear ? SitesPerPocket - 1 : (Index / Pockets) % SitesPerPocket;
    for(int32 Offset=0;Offset<Room.SpawnPoints.Num();++Offset)
    {
        const int32 CandidatePocket = (Pocket + Offset / SitesPerPocket) % 4;
        const int32 CandidateSlot = (Slot + Offset) % SitesPerPocket;
        const FVector Candidate=Room.SpawnPoints[CandidatePocket * SitesPerPocket + CandidateSlot]; FNavLocation Projected;
        if(!Nav->ProjectPointToNavigation(Candidate,Projected,FVector(80,80,160))) continue;
        if(FindRoom(Projected.Location)!=Room.Id || FVector::Dist2D(Projected.Location,Player->GetActorLocation())<440) continue;
        const FVector Position=Projected.Location+FVector(0,0,70);
        if (Reserved.ContainsByPredicate([&](const FVector& Other){return FVector::DistSquared2D(Other, Position) < FMath::Square(140.0);})) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonSpawn),false);
        Query.AddIgnoredActor(Player);
        if(GetWorld()->OverlapBlockingTestByChannel(Position,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(43,61),Query)) continue;
        UNavigationPath* Path=Nav->FindPathToLocationSynchronously(GetWorld(),Projected.Location,PlayerFloor.Location);
        if(!Path || !Path->IsValid() || Path->IsPartial()) continue;
        OutLocation=Position; return true;
    }
    return false;
}

bool ARogueliteDungeon::FindFormationPoint(const FRogueliteRoom& Room, int32 Index, FVector& OutLocation, TConstArrayView<FVector> Reserved, bool bStaging) const
{
    const bool bOriginal = FindSpawnPoint(Room, Index, OutLocation, Reserved, bStaging);
    if (!RogueV8::UseBehavior() || Room.Type != ERogueliteRoomType::Combat) return bOriginal;
    // All first-floor main entrances need a readable approach, including the mixed
    // rooms reached after opening the first chest. Keep the existing enemy roster.
    const bool bVanguard = Index == 0 && (!bStaging || (FloorNumber == 1 && Room.bMainRoute));
    const auto Type = ERogueliteEnemyType(Room.EnemyTypes[Index]);
    const bool bGroundMelee = Type == ERogueliteEnemyType::Grunt || Type == ERogueliteEnemyType::Runner ||
        Type == ERogueliteEnemyType::RuinsMite || Type == ERogueliteEnemyType::ForgeCharger || Type == ERogueliteEnemyType::Bulwark;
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
    if (FParse::Param(FCommandLine::Get(), TEXT("v8telemetry")))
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
        Room.SpawnAt = GetWorld()->GetTimeSeconds() + SpawnWarningSeconds;
        for (const FVector& P : Room.AnnouncedSpawns)
            ARoguelitePresentation::SpawnWarning(GetWorld(), P - FVector(0,0,66), SpawnWarningSeconds);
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
        if(Room.Type==ERogueliteRoomType::Boss && Room.WaveNumber == Room.WaveCount) { if(Mode->SpawnBossAt(Location-FVector(0,0,70))) Enemy=Mode->GetBoss(); }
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
    FinishPressureSample(Room, TEXT("Retry"));
    for(const auto& Enemy:Room.Enemies)
	{
		LastEnemyPositions.Remove(Enemy); EnemyStuckTime.Remove(Enemy);
		if(Enemy.IsValid()) Enemy->Destroy();
	}
    Room.Enemies.Reset(); Room.PendingEnemies=Room.EnemyCount; Room.bDeploymentComplete=false;
    Room.FailureReason=LastFailure=Reason; Room.bRetryNeedsExit=true; Room.State=ERogueliteRoomState::Opening;
    StateElapsed=0; UpdateDoors();
    if(auto* Player=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0))) Player->SetStatusMessage(TEXT("遭遇暂不可用 · 房门已开放，请退出后重新进入"));
    UE_LOG(LogTemp,Warning,TEXT("DUNGEON_RECOVERY room=%d reason=%s reward=0"),Room.Id,*Reason);
}

bool ARogueliteDungeon::NotifyEnemyDefeated(ARogueliteEnemy* Enemy)
{
	if (!Enemy || Enemy->IsAlive()) return false;
    const int32 Id=GetEnemyRoomId(Enemy);
    if(!Rooms.IsValidIndex(Id) || Id!=ActiveRoomId || DefeatedEnemies.Contains(Enemy)) return false;
    DefeatedEnemies.Add(Enemy); StateElapsed=0; // Resolve on a later tick; player death wins simultaneous outcomes.
    CancelEnemyAttack(Enemy);
	LastEnemyPositions.Remove(Enemy); EnemyStuckTime.Remove(Enemy);
    return true;
}

void ARogueliteDungeon::ClearRoom(FRogueliteRoom& Room,ARoguelitePlayerCharacter* Player)
{
    if(!Player || Player->IsDead() || Mode->IsRunOver() || Room.State!=ERogueliteRoomState::Combat) return;
    if (!Room.bRewardGranted)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        const FVector ChestGround = Room.Center;
        auto* Chest = GetWorld()->SpawnActor<ARogueliteChest>(ChestGround, FRotator::ZeroRotator, Params);
        if (!Chest) return; // Keep state consistent; retry next tick.
        const bool bBoss = Room.Type == ERogueliteRoomType::Boss;
        FRandomStream Loot(uint32(RunSeed) ^ uint32(Room.Id * 15991 + FloorNumber * 7177));
        const int32 Roll = Loot.RandRange(0,99);
        int32 Tier = bBoss || Roll < 8 + FloorNumber * 2 ? 2 : Roll < 35 + FloorNumber * 6 ? 1 : 0;
        if (FloorNumber == 1 && !bBoss) Tier = FMath::Min(Tier, 1); // First mastery belongs to the guardian.
        if (FloorNumber == 1 && Room.Id == 1) RogueJourney::Complete(Player, ERogueLesson::Observe);
        if (FloorNumber == 1 && Room.bMainRoute && !bBoss)
        {
            if (Room.Id == 1) Tier = 1;
            if (Room.Id == 2) Tier = FMath::Max(1, Tier);
        }
        Chest->Configure(Tier, RunSeed, FloorNumber, Room.Id, bBoss);
        Room.RewardChest = Chest;
        if (bBoss) Chest->OnLootCollected.AddUObject(this, &ARogueliteDungeon::OnBossLootCollected);
        Geometry.Add(Chest);
        Room.bRewardGranted = true;
        ++Room.RewardCount;
        for (TActorIterator<ARogueliteHostileProjectile> Bolt(GetWorld()); Bolt; ++Bolt) Bolt->Destroy();
        Player->AddExperience(6);
        Player->SetStatusMessage(bBoss ? TEXT("首领已败 · 开启中央金箱完成本层") : TEXT("房间清空 · 中央宝箱已掉落，门已开启"));
        ARoguelitePresentation::Sound(GetWorld(),TEXT("Upgrade"),ChestGround,.45f);
        UE_LOG(LogTemp, Display, TEXT("DUNGEON_CLEAR floor=%d room=%d waves=%d tier=%d rewards=%d"), FloorNumber, Room.Id, Room.WaveCount, Tier, Room.RewardCount);
    }
    Room.State=ERogueliteRoomState::Opening; StateElapsed=0;
    UpdateDoors();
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
    return FloorNumber == 1 ? TEXT("石门遗迹") : FloorNumber == 2 ? TEXT("潮汐回廊") : TEXT("赤铁熔炉");
}
ERogueliteEnemyType ARogueliteDungeon::GetBossTypeForFloor() const
{
    return BossType(FloorNumber);
}
void ARogueliteDungeon::PrepareWave(FRogueliteRoom& Room, int32 Wave)
{
    PlanWave(Room, RunSeed, FloorNumber, Wave);
}
void ARogueliteDungeon::OnBossLootCollected()
{
    bBossLootCollected = true;
}
void ARogueliteDungeon::AdvanceFloor(ARoguelitePlayerCharacter* Player)
{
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
    bStarted = false;
    Player->ResetFloorRewards();
    ++FloorNumber;
    Generate(Mode, RunSeed);
    StartRun();
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->SetActorLocation(Rooms[0].Center + FVector(0,0,110), false, nullptr, ETeleportType::TeleportPhysics);
    Player->SetStatusMessage(FString::Printf(TEXT("抵达第 %d 层 · %s"), FloorNumber, *GetFloorName()));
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
    return Enemy && Enemy->IsAlive() && Rooms.IsValidIndex(ActiveRoomId) && Rooms[ActiveRoomId].State==ERogueliteRoomState::Combat && GetEnemyRoomId(Enemy)==ActiveRoomId;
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
    FString Value = FString::Printf(TEXT("v7-f%d"), FloorNumber);
    for (const auto& Room : Rooms)
    {
        Value += FString::Printf(TEXT("|%d:%d,%d:%d:%d"), Room.Id, Room.Grid.X, Room.Grid.Y, int32(Room.Type), Room.TemplateIndex);
        for (int32 Next : Room.Neighbors) Value += FString::Printf(TEXT("n%d"), Next);
    }
    return Value;
}
bool ARogueliteDungeon::ValidateLayout() const { return ValidGraph(Rooms) && Doors.Num()==Rooms.Num(); }
bool ARogueliteDungeon::ValidateNavigation() const
{
    auto* Nav=FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld()); if(!Nav) return false;
    auto NotReady = [&](const TCHAR* Check, int32 Id, const FVector& P)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("v7audit")))
        {
            static double NextReport = 0;
            if (FPlatformTime::Seconds() >= NextReport)
            {
                UE_LOG(LogTemp, Display, TEXT("REGION_NAV waiting=%s floor=%d id=%d point=%s"),Check,FloorNumber,Id,*P.ToCompactString());
                NextReport = FPlatformTime::Seconds() + 3;
            }
        }
        return false;
    };
    // Closed boss gates intentionally split the graph. Validate every room's walkable spawn/entry region.
    for(const auto& Room:Rooms)
    {
        FNavLocation Center; if(!Nav->ProjectPointToNavigation(Room.Center,Center,FVector(80,80,160))) return NotReady(TEXT("room-center"),Room.Id,Room.Center);
        for (const FVector& Point : Room.SpawnPoints)
        {
            FNavLocation End;
            if (!Nav->ProjectPointToNavigation(Point,End,FVector(100,100,160))) return NotReady(TEXT("spawn-projection"),Room.Id,Point);
            // Both projections succeeded; an identical nav location needs no traversal.
            // Recast may return no valid path for a zero-length request.
            if (FVector::DistSquared(Center.Location,End.Location)<=1.0) continue;
            UNavigationPath* Path=Nav->FindPathToLocationSynchronously(GetWorld(),Center.Location,End.Location);
            if (!Path || !Path->IsValid() || Path->IsPartial()) return NotReady(TEXT("spawn-path"),Room.Id,Point);
        }
    }
	for (const ARogueliteRoomDoor* Door : Doors)
	{
		const FVector Direction = (Rooms[Door->RoomB].Center-Rooms[Door->RoomA].Center).GetSafeNormal2D();
		const FVector Points[] = {Rooms[Door->RoomA].Center, Door->Ground-Direction*100, Door->Ground+Direction*100, Rooms[Door->RoomB].Center};
		for (int32 Segment=0; Segment<3; ++Segment)
		{
			if (Segment==1 && !Door->IsOpen()) continue; // A closed gate is an intentional navigation barrier.
			FNavLocation Start,End;
			if (!Nav->ProjectPointToNavigation(Points[Segment],Start,FVector(50,50,160)) || !Nav->ProjectPointToNavigation(Points[Segment+1],End,FVector(50,50,160))) return NotReady(TEXT("gate-projection"),Door->Id,Points[Segment]);
			if (FVector::DistSquared(Start.Location,End.Location)<=1.0) continue;
			UNavigationPath* Path=Nav->FindPathToLocationSynchronously(GetWorld(),Start.Location,End.Location);
			if (!Path || !Path->IsValid() || Path->IsPartial()) return NotReady(TEXT("gate-path"),Door->Id,Points[Segment]);
		}
	}
    return true;
}
bool ARogueliteDungeon::DebugFailNextDeployment()
{
    if(!FParse::Param(FCommandLine::Get(),TEXT("dungeonverify")) && !FParse::Param(FCommandLine::Get(),TEXT("dungeonfaults"))) return false;
    bFailNextDeployment=true; return true;
}
