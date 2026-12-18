#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"

namespace RogueRegion
{
    namespace
    {
        using R = ERogueliteRoomType;
        using E = ERogueliteEnemyType;

        void Link(TArray<FRogueliteRoom>& Rooms, int32 A, int32 B)
        {
            Rooms[A].Neighbors.Add(B);
            Rooms[B].Neighbors.Add(A);
        }

        void Place(TArray<FRogueliteRoom>& Rooms, int32 Id, FIntPoint Grid, R Type, bool bMain)
        {
            FRogueliteRoom& Room = Rooms[Id];
            Room.Id = Id;
            Room.Grid = Grid;
            Room.Center = FVector(Grid.X*Spacing,Grid.Y*Spacing,0);
            Room.Type = Type;
            Room.bMainRoute = bMain;
            Room.bDiscovered = Id == 0;
            if (Type == R::Start) Room.State = ERogueliteRoomState::Cleared;
        }

        void BuildGraph(TArray<FRogueliteRoom>& Rooms, FRandomStream& Map, bool Fallback)
        {
            const FIntPoint Axes[] = {{1,0},{0,1},{-1,0},{0,-1}};
            const FIntPoint Along = Axes[Fallback ? 0 : Map.RandRange(0,3)];
            const FIntPoint Side = FIntPoint(-Along.Y,Along.X) * (Fallback || Map.RandRange(0,1) ? 1 : -1);
            const int32 Passages = Fallback ? 0 : Map.RandRange(0,2);
            Rooms.Reset();
            Rooms.SetNum(10 + Passages);
            Place(Rooms,0,FIntPoint::ZeroValue,R::Start,true);
            Place(Rooms,1,Along,R::Combat,true);
            Place(Rooms,2,Along*2,R::Combat,true);
            Place(Rooms,5,Along+Side,R::Combat,false);
            Place(Rooms,6,Along*2-Side,R::Combat,false);
            Place(Rooms,7,Along*3,R::Shop,true);
            Place(Rooms,8,Along*2+Side,R::Event,false);
            Place(Rooms,9,Along*3-Side,R::Event,false);
            Rooms[6].bElite = true;
            Link(Rooms,0,1);
            Link(Rooms,1,2);
            Link(Rooms,2,7);
            Link(Rooms,1,5);
            Link(Rooms,5,8);
            Link(Rooms,8,2);
            Link(Rooms,2,6);
            Link(Rooms,6,9);
            Link(Rooms,9,7);

            // Passage nodes extend the approach to the last main room or the guard.
            // Turning away from the second loop keeps paths embedded on the grid.
            const int32 Early = Fallback ? 0 : Map.RandRange(0,Passages);
            int32 Previous = 7;
            FIntPoint Direction = Along;
            bool bTurned = false;
            auto Append = [&](int32 Id, R Kind)
            {
                if (!Fallback && !bTurned && Map.RandRange(0,2) == 0)
                {
                    Direction = Previous == 7 || Map.RandRange(0,1) ? Side : Side * -1;
                    bTurned = true;
                }
                Place(Rooms,Id,Rooms[Previous].Grid+Direction,Kind,true);
                Link(Rooms,Previous,Id);
                Previous = Id;
            };
            for (int32 I=0; I<Early; ++I) Append(10+I,R::Passage);
            Append(3,R::Combat);
            for (int32 I=Early; I<Passages; ++I) Append(10+I,R::Passage);
            Append(4,R::Boss);
        }

        int32 Cost(E Type)
        {
            switch (Type)
            {
            case E::Grunt: case E::RuinsMite: return 1;
            case E::Runner: case E::Shooter: case E::RootWhip: case E::WindDiver:
            case E::WaterAmbusher: case E::SeedLobber: return 2;
            case E::TideCaster: case E::Bulwark: case E::ForgeCharger: case E::HoverArcher:
            case E::BellKeeper: case E::Riveter: case E::GateRoller: case E::CoreMender:
            case E::ChainWarden: case E::MistMage: return 3;
            default: return 6;
            }
        }

        void PickWaves(FRogueliteRoom& Room, int32 Floor, int32 Wave, int32 Depth, FRandomStream& Group)
        {
            auto Add = [&](E Type){ Room.EnemyTypes.Add(uint8(Type)); };
            if (Room.Type == R::Boss)
            {
                Room.WaveCount = Floor == 4 ? 1 : 2;
                if (Wave == Room.WaveCount)
                {
                    const E Boss[] = {E::Guard, E::Stormcaller, E::IronRam, E::ZeroCore};
                    Add(Boss[Floor-1]);
                }
                else
                {
                    Add(E::Grunt);
                    Add(Floor == 1 ? E::Shooter : Floor == 2 ? E::TideCaster : E::Riveter);
                    Add(Floor == 1 ? E::RuinsMite : Floor == 2 ? E::GateRoller : E::ForgeCharger);
                    Add(E::Runner);
                }
                return;
            }
            if (Room.Type != R::Combat) return;
            // The bridge court always closes on the lantern caster. Only the
            // optional furnace yard has a fourth wave after the mixed group.
            Room.WaveCount = Room.bElite ? 3 : (Floor == 3 && Room.Id == 5 && Room.TemplateIndex == 7) ? 4 :
                (Room.Id == 1 && Floor == 1) || (Room.TemplateIndex == 2 && Room.Id != 3) ? 2 : 3;
            if (Room.bElite && Wave == 3)
            {
                const E Elites[] = { E::BannerBulwark, E::WindAlpha, E::TwinRoller, E::DeepLantern, E::MoltenRam, E::MasterMender };
                const E Elite = Elites[2*(Floor-1)+Room.TemplateIndex];
                Add(Elite);
                if (Elite == E::BannerBulwark) { Add(E::Grunt); Add(E::Runner); }
                if (Elite == E::MasterMender) { Add(E::ForgeCharger); Add(E::Riveter); }
                if (Elite == E::MoltenRam) Add(E::Riveter);
                if (Elite == E::WindAlpha) { Add(E::RuinsMite); Add(E::RuinsMite); }
                return;
            }
            if (Depth >= 2 && Room.Id == 3 && Wave == Room.WaveCount)
                Add(Floor == 1 ? E::WindAlpha : Floor == 2 ? E::TwinRoller : E::MoltenRam);

            if (Floor == 1 && Room.Id == 1)
            {
                // A bite is a short swept lunge, not another patrol punch.
                // Keep the landing lesson free of it and of straight shots.
                Add(E::Grunt);
                Add(Wave == 1 ? E::Shooter : E::WindDiver);
                Add(E::Grunt);
                Add(E::Grunt);
                if (Wave == 2) Add(E::Grunt);
                return;
            }
            if (Floor == 2 && !Room.bElite && Room.TemplateIndex == 7)
            {
                if (Wave == 1) { Add(E::Grunt); Add(E::TideCaster); Add(E::Grunt); Add(E::Grunt); Add(E::TideCaster); }
                if (Wave == 2) { Add(E::Bulwark); Add(E::Runner); Add(E::Runner); Add(E::HoverArcher); }
                if (Wave == 3) { Add(E::Grunt); Add(E::MistMage); Add(E::Runner); Add(E::Grunt); }
                return;
            }

            // Room 5 can precede room 2. Room 6 always follows room 2 but can
            // precede room 3. Use only lessons guaranteed on every path here,
            // including when the previous template omitted its third wave.
            if (Floor==1)
            {
                E Focus;
                if (Room.Id==2)
                    Focus = Wave==1 ? E::RuinsMite : Wave==2 ? E::Bulwark : E::Runner;
                else if (Room.bElite)
                    Focus = Wave==1 ? E::Runner : E::BellKeeper;
                else if (Room.Id==5)
                {
                    const E Detour[] = {E::Runner,E::RootWhip,E::SeedLobber};
                    Focus = Wave==1 ? E::RuinsMite : Wave==2 ? Detour[Room.TemplateIndex%3] : E::BellKeeper;
                }
                else
                    Focus = Wave==1 ? E::RootWhip : Wave==2 ? E::SeedLobber : E::BellKeeper;

                Add(E::Grunt);
                if (!Room.bElite && Room.TemplateIndex==1 && Wave==1)
                {
                    // Both crossing shots are familiar. Keep their front
                    // slots fixed so the stele deployment has opposite ends.
                    Add(E::Shooter);
                    Add(E::Shooter);
                    Add(Focus);
                }
                else
                {
                    Add(Focus);
                    Add(Wave==2 || Room.TemplateIndex==4 ? E::WindDiver : E::Shooter);
                    if (Focus==E::RuinsMite)
                        Add(Room.TemplateIndex==4 ? E::Shooter : E::WindDiver);
                    else if (Room.bElite || (Room.Id==2 && Wave==3) || (Room.Id==3 && Wave>1))
                        Add(E::Bulwark);
                }
            }
            else
            {
                // The first court introduces the fork and the high shot
                // separately, even if it happens to be the bridge template.
                // In the forge, teach the ram before the disarmable spike.
                const E Tide[] = {E::GateRoller,E::WaterAmbusher,E::MistMage};
                const E Foundry[] = {E::Riveter,E::ChainWarden,E::CoreMender};
                const int32 Column = (Wave-1 + (Room.bMainRoute ? 0 : Room.TemplateIndex)) % 3;
                E Focus = Floor==2 ? Tide[Column] : Foundry[Column];
                if (Room.Id==1)
                {
                    const E FirstTide[] = {E::Bulwark,E::Runner,E::GateRoller};
                    const E FirstForge[] = {E::Bulwark,E::Riveter,E::ChainWarden};
                    const int32 Lesson = FMath::Clamp(Wave-1,0,2);
                    Focus = Floor==2 ? FirstTide[Lesson] : FirstForge[Lesson];
                }
                if (Room.bElite && Floor==2 && Room.TemplateIndex==1)
                    Focus = Wave==1 ? E::MistMage : E::WaterAmbusher;
                Add(Wave==1 ? E::Grunt : E::Runner);
                if (Focus==E::CoreMender)
                {
                    // Deploy the patient first so the mender can take a
                    // visible flank behind its actual reinforcement marker.
                    Add(E::ForgeCharger);
                    Add(Focus);
                }
                else
                {
                    Add(Focus);
                    if (Wave==2) Add(E::HoverArcher);
                    else if (Room.TemplateIndex==4 && !(Floor==2 && Room.Id==1)) Add(E::WindDiver);
                    else Add(Floor==2 ? E::TideCaster : E::Shooter);
                }
                if (Wave>=2 && Focus!=E::ChainWarden) Add(E::Bulwark);
                if (Floor==3 && Wave==1 && Focus!=E::CoreMender) Add(E::ForgeCharger);
            }

            // Roll only familiar fillers. An otherwise optional scout lesson
            // is guaranteed by the gate approach before the second region.
            const int32 Budget = (Room.bElite ? 8 : 7) + Floor*2 + (Wave-1) + Group.RandRange(0,2);
            const bool bScouts = Floor>1 || Room.EnemyTypes.Contains(uint8(E::Runner));
            int32 Spent = 0;
            for (const uint8 Type : Room.EnemyTypes) Spent += Cost(E(Type));
            while (Spent < Budget && Room.EnemyTypes.Num() < 6 + Floor)
            {
                E Filler = Floor == 1 && Group.FRand() < .45f ? E::RuinsMite : E::Grunt;
                if (bScouts && Spent+2 <= Budget && Group.FRand() < .32f) Filler = E::Runner;
                Add(Filler);
                Spent += Cost(Filler);
            }
        }
    }

    bool ValidateGraph(const TArray<FRogueliteRoom>& Rooms)
    {
        if (Rooms.Num() == 1) return Rooms[0].Type == R::Boss && Rooms[0].Neighbors.IsEmpty() && Rooms[0].Id == 0;
        if (Rooms.Num() < 10 || Rooms.Num() > 12) return false;
        const R Required[] = {R::Start,R::Combat,R::Combat,R::Combat,R::Boss,R::Combat,R::Combat,R::Shop,R::Event,R::Event};
        const int32 Degrees[] = {1,3,4,2,1,2,2,3,2,2};
        TSet<FIntPoint> Cells;
        for (int32 Id = 0; Id < Rooms.Num(); ++Id)
        {
            const auto& Room = Rooms[Id];
            if (Id != Room.Id || Cells.Contains(Room.Grid) || Room.Type != (Id < 10 ? Required[Id] : R::Passage) ||
                Room.Neighbors.Num() != (Id < 10 ? Degrees[Id] : 2) || Room.bElite != (Id == 6) ||
                Room.bMainRoute != (Id < 5 || Id == 7 || Id >= 10)) return false;
            Cells.Add(Room.Grid);
            TSet<int32> Visited;
            for (int32 Other : Room.Neighbors)
            {
                if (!Rooms.IsValidIndex(Other) || Visited.Contains(Other) || !Rooms[Other].Neighbors.Contains(Id)) return false;
                const FIntPoint D = Rooms[Other].Grid-Room.Grid;
                if (FMath::Abs(D.X) + FMath::Abs(D.Y) != 1) return false;
                Visited.Add(Other);
            }
        }
        auto Adj = [&](int32 From,int32 To) { return Rooms[From].Neighbors.Contains(To); };
        if (!Adj(0,1) || !Adj(1,2) || !Adj(2,7) || !Adj(1,5) || !Adj(5,8) || !Adj(8,2) ||
            !Adj(2,6) || !Adj(6,9) || !Adj(9,7)) return false;
        TArray<int32> Path{7};
        bool bThroughThird = false;
        for (int32 I=0; I<Path.Num(); ++I)
        {
            for (int32 Next : Rooms[Path[I]].Neighbors)
                if (Next == 3 || Next == 4 || Next >= 10) Path.AddUnique(Next);
            if (Path[I] == 3) bThroughThird = true;
            if (Path[I] == 4 && !bThroughThird) return false;
        }
        return Path.Contains(4) && Path.Num() == Rooms.Num()-7;
    }
}

void ARogueliteDungeon::PreviewWave(FRogueliteRoom& Room, int32 Seed, int32 Floor, int32 Wave, int32 Depth)
{
    FRandomStream Group(int32(uint32(Seed) ^ (uint32(Room.Id)*982451653u) ^ uint32(Floor*97+Wave)));
    Room.WaveCount = 0;
    Room.EnemyTypes.Reset();
    Room.AnnouncedSpawns.Reset();
    Room.NextSpawnIndex = 0;
    Room.ReinforcementBlockedSince = -1;
    Room.SpawnAt = 0;
    Room.FirstPocket = Group.RandRange(0,3);
    Room.ThreatBudget = 0;
    if (Floor >= 1 && Floor <= 4 && (Floor < 4 || Room.Type == ERogueliteRoomType::Boss))
        RogueRegion::PickWaves(Room,Floor,Wave,Depth,Group);
    Room.WaveNumber = Room.WaveCount ? Wave : 0;
    Room.EnemyCount = Room.PendingEnemies = Room.EnemyTypes.Num();
    for (const uint8 Type : Room.EnemyTypes) Room.ThreatBudget += RogueRegion::Cost(ERogueliteEnemyType(Type));
}

bool ARogueliteDungeon::PreviewLayout(int32 Seed, TArray<FRogueliteRoom>& OutRooms, bool& bFallback,
    bool bForceFallback, int32 Floor, bool bCanForge, int32 Depth)
{
    using namespace RogueRegion;
    using R = ERogueliteRoomType;
    OutRooms.Reset();
    bFallback = false;
    if (Floor < 1 || Floor > 4) return false;
    if (Floor == 4)
    {
        OutRooms.SetNum(1);
        Place(OutRooms,0,FIntPoint::ZeroValue,R::Boss,true);
        OutRooms[0].HalfExtent = FVector2D(2100,2100);
        OutRooms[0].TemplateIndex = int32(uint32(Seed)%3);
        PreviewWave(OutRooms[0],Seed,Floor,1,Depth);
        return MakeSpawnSites(Floor,OutRooms[0]);
    }

    for (int32 Pass = bForceFallback ? 1 : 0; Pass <= 1; ++Pass)
    {
        bFallback = Pass == 1;
        const uint32 RegionSeed = uint32(Seed) + uint32(Floor-1)*2246822519u;
        FRandomStream Map(int32(RegionSeed ^ 0xb3c2df09u));
        BuildGraph(OutRooms,Map,bFallback);
        if (!ValidateGraph(OutRooms)) continue;

        FRandomStream Terrain(int32(RegionSeed ^ 0xe4d879d5u));
        TArray<int32> Pool{0,1,2,3,4,5,6,7};
        for (int32 Id : {1,2,3,5})
        {
            const int32 Index = (bFallback || (Floor == 1 && Id == 1)) ? 0 : Terrain.RandRange(0,Pool.Num()-1);
            OutRooms[Id].TemplateIndex = Pool[Index];
            Pool.RemoveAt(Index);
        }
        OutRooms[6].TemplateIndex = bFallback ? 0 : Terrain.RandRange(0,1);
        TArray<int32> Events;
        for (int32 Id=3*(Floor-1); Id<3*Floor; ++Id)
            if (Id != 6 || bCanForge) Events.Add(Id);
        FRandomStream Encounters(int32(RegionSeed ^ 0x9e3779b9u));
        for (int32 Id : {8,9})
        {
            const int32 Pick = Encounters.RandRange(0,Events.Num()-1);
            OutRooms[Id].EventId = Events[Pick];
            Events.RemoveAt(Pick);
        }
        bool bSitesValid = true;
        for (auto& Room : OutRooms)
        {
            if (Room.Type == R::Passage)
            {
                Room.HalfExtent = FVector2D(920,920);
                Room.TemplateIndex = Room.Id%2;
            }
            else if (Room.Type == R::Start || Room.Type == R::Shop) Room.HalfExtent = FVector2D(1420,1420);
            else if (Room.Type == R::Event) Room.HalfExtent = FVector2D(1700,1550);
            else if (Room.Type == R::Boss) Room.HalfExtent = FVector2D(2080,2080);
            else if (Room.bElite) Room.HalfExtent = FVector2D(1960,1830);
            else if (Floor == 2 && Room.TemplateIndex == 7) Room.HalfExtent = FVector2D(2000,1700);
            else if (Room.TemplateIndex == 7) Room.HalfExtent = FVector2D(2140,2060);
            else if (Room.TemplateIndex == 1 || Room.TemplateIndex == 4) Room.HalfExtent = FVector2D(2070,1690);
            else if (Room.TemplateIndex == 2 || Room.TemplateIndex == 5) Room.HalfExtent = FVector2D(1710,2020);
            PreviewWave(Room,Seed,Floor,1,Depth);
            bSitesValid &= MakeSpawnSites(Floor,Room);
        }
        if (bSitesValid) return true;
    }
    OutRooms.Reset();
    return false;
}
