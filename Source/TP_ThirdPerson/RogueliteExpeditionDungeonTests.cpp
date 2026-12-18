#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteDungeon.h"
#include "RogueliteRegionArt.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteMVP.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "Tests/AutomationCommon.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace RogueDungeonTests
{
    bool SameLayout(const TArray<FRogueliteRoom>& A,const TArray<FRogueliteRoom>& B)
    {
        if (A.Num() != B.Num()) return false;
        for (int32 Id=0; Id<A.Num(); ++Id)
        {
            const auto& X = A[Id];
            const auto& Y = B[Id];
            if (X.Id != Y.Id || X.Grid != Y.Grid || X.HalfExtent != Y.HalfExtent || X.Neighbors != Y.Neighbors ||
                X.Type != Y.Type || X.EventId != Y.EventId || X.TemplateIndex != Y.TemplateIndex ||
                X.SpawnPoints != Y.SpawnPoints || X.EnemyTypes != Y.EnemyTypes ||
                X.FirstPocket != Y.FirstPocket || X.WaveCount != Y.WaveCount) return false;
        }
        return true;
    }

    bool HasClearance(int32 Floor,const FRogueliteRoom& Room)
    {
        const auto Features = RogueRegion::Features(Floor,Room);
        for (const auto& Feature : Features)
        {
            const FVector Reach = Feature.Base.GetAbs()+Feature.Size*.5+FVector(Feature.Ramp,0,0);
            if (Reach.X >= Room.HalfExtent.X-125 || Reach.Y >= Room.HalfExtent.Y-125 ||
                (Feature.Ramp > 0 && Feature.Size.Z/Feature.Ramp > .45)) return false;
        }
        for (const FVector& Point : Room.SpawnPoints)
        {
            const FVector Local = Point-Room.Center;
            if (FMath::Abs(Local.X)>Room.HalfExtent.X-128 || FMath::Abs(Local.Y)>Room.HalfExtent.Y-128) return false;
            for (const auto& Feature : Features)
                if (FMath::Abs(Local.X-Feature.Base.X) < Feature.Size.X*.5+Feature.Ramp+125 &&
                    FMath::Abs(Local.Y-Feature.Base.Y) < Feature.Size.Y*.5+125) return false;
        }
        return true;
    }

    bool CheckService(const FRogueliteRoom& Room,int32 Floor)
    {
        TArray<RogueRegionArt::FBlock> Parts;
        RogueRegionArt::ServiceProps(Room,Floor,false,Parts);
        if (Parts.Num()<8) return false;
        if (Room.EventId==0)
        {
            TArray<RogueRegionArt::FBlock> Rifles;
            RogueRegionArt::ServiceProps(Room,Floor,true,Rifles);
            if (Rifles.Num()<8) return false;
            bool Different=Rifles.Num()!=Parts.Num();
            for (int32 K=0; !Different && K<Parts.Num(); ++K)
                Different=Rifles[K].Size!=Parts[K].Size || Rifles[K].Where!=Parts[K].Where;
            if (!Different) return false;
            Parts.Append(MoveTemp(Rifles));
        }
        for (const auto& Part : Parts)
        {
            if (Part.Where.ContainsNaN() || Part.Size.GetMin()<=0 || Part.Size.ContainsNaN() ||
                Part.Facing.ContainsNaN()) return false;
            const FBox Local=FBox(Part.Size*-.5,Part.Size*.5).TransformBy(FTransform(Part.Facing,Part.Where-Room.Center));
            const FVector Ends=Local.GetCenter().GetAbs()+Local.GetExtent();
            if (Ends.X>Room.HalfExtent.X-120 || Ends.Y>Room.HalfExtent.Y-120) return false;
            // Keep the pressure trial's moving safety quadrants unobstructed.
            if (Room.EventId==7)
            {
                const double Radius=FMath::Sqrt(Local.ComputeSquaredDistanceToPoint(FVector(0,0,Local.GetCenter().Z)));
                // The nearest side of a fitting must clear a shoulder boom
                // looking inward from the rim, including the 12 cm probe.
                const double Boom=160.+(Radius-980.)*244./602.;
                if (Radius<980. || Local.Max.Z>235 || Local.Max.Z+12.>=Boom) return false;
            }
        }
        return true;
    }

    bool CheckTrails(const FRogueliteRoom& Room,int32 Level,int32& Bends)
    {
        // Test every potential orientation, including directions not selected
        // as doors by the first seed containing this particular room shape.
        const auto Cover=RogueRegion::Features(Level,Room);
        for (const FVector& Out : {FVector::ForwardVector,FVector::BackwardVector,FVector::RightVector,FVector::LeftVector})
        {
            const double Edge=(FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y)-38;
            const auto Points=RogueRegionArt::GateTrail(Room,Level,Out);
            if (Points.Num()<2 || !Points[0].IsNearlyZero() || !Points.Last().Equals(Out*Edge,1.)) return false;
            double Distance=0;
            for (int32 K=1;K<Points.Num();++K)
            {
                const FVector Delta=Points[K]-Points[K-1];
                if (Delta.ContainsNaN() || Delta.Size2D()<1 || Points[K].Z!=0) return false;
                Distance+=Delta.Size2D();
                // Sample the paint at 20 cm intervals independently of the
                // rectangle intersection used by the trail builder.
                const int32 Segments=FMath::CeilToInt(Delta.Size2D()/20.);
                for (int32 I=0;I<=Segments;++I)
                {
                    const FVector P=Points[K-1]+Delta*(double(I)/Segments);
                    for (const auto& Shape : Cover)
                        if (FMath::Abs(P.X-Shape.Base.X)<Shape.Size.X*.5+Shape.Ramp+98 &&
                            FMath::Abs(P.Y-Shape.Base.Y)<Shape.Size.Y*.5+98) return false;
                }
            }
            if (Distance>2.55*Edge) return false;
            Bends+=Points.Num()>2;
        }
        return true;
    }

    // Project the front elevation into the camera's frame at the entry.
    // Only pieces above the wall cap count towards the landmark. Side-wall
    // variation and distant structures cannot make two identical fronts pass.
    bool CheckDressing(const TArray<FRogueliteRoom>& Plan,const FRogueliteRoom& Room,
        int32 Level,int32 Seed,FString& Elevation)
    {
        TArray<RogueRegionArt::FBlock> Surface, Outline, Detail, Movement;
        RogueRegionArt::Compose(Plan,Room,Level,Seed,Surface,Outline,Detail);
        RogueRegionArt::MovingDetails(Room,Level,Movement);
        if (Surface.IsEmpty() || Outline.IsEmpty() || Detail.IsEmpty() || Movement.IsEmpty()) return false;
        const FVector Front=(Room.Center-Plan[Room.Neighbors[0]].Center).GetSafeNormal2D();
        const FVector Across(-Front.Y,Front.X,0);
        const double Rim=FMath::Abs(Front.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        TArray<FBox> Portals;
        for (int32 Link : Room.Neighbors)
        {
            const FVector Out=(Plan[Link].Center-Room.Center).GetSafeNormal2D();
            const bool AlongX=FMath::Abs(Out.X)>.5;
            const FVector Center=Room.Center+Out*(AlongX ? Room.HalfExtent.X : Room.HalfExtent.Y)+FVector(0,0,198);
            const FVector Bounds=AlongX ? FVector(185,228,198) : FVector(228,185,198);
            Portals.Emplace(Center-Bounds,Center+Bounds);
        }
        for (const auto* Layer : {&Surface,&Outline,&Detail,&Movement})
        {
            for (const auto& Part : *Layer)
            {
                if (Part.Where.ContainsNaN() || Part.Size.ContainsNaN() || Part.Size.GetMin()<=0 ||
                    Part.Facing.ContainsNaN()) return false;
                const FVector P=Part.Where-Room.Center;
                const FBox Bounds=FBox(Part.Size*-.5,Part.Size*.5).TransformBy(FTransform(Part.Facing,Part.Where));
                if (Layer==&Surface)
                {
                    if (Bounds.Max.Z>3 && FMath::Abs(P.X)<Room.HalfExtent.X*.72 &&
                        FMath::Abs(P.Y)<Room.HalfExtent.Y*.72) return false;
                    continue;
                }
                if (Bounds.Max.Z>8)
                    for (const FBox& Portal : Portals)
                        if (Bounds.Intersect(Portal)) return false;
                if (Layer==&Outline && P.Z>(Level==1 ? 565 : 835) &&
                    FMath::Abs(FVector::DotProduct(P,Front)-Rim)<200)
                {
                    Elevation+=FString::Printf(TEXT("%.0f,%.0f,%.0f,%.0f/"),
                        FVector::DotProduct(P,Across),P.Z,Part.Size.Y,Part.Size.Z);
                }
            }
        }
        return !Elevation.IsEmpty();
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueDistrictPlanTest, "Roguelite.Expedition.Dungeon.GraphAndWaves",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueDistrictPlanTest::RunTest(const FString&)
{
    using D = ARogueliteDungeon;
    using R = ERogueliteRoomType;
    using E = ERogueliteEnemyType;
    TSet<int32> Arenas, EliteSites, Events, Species, Sizes;
    TSet<int32> CheckedDressing, CheckedTrails;
    int32 Bends=0;
    TSet<FString> Elevations[3];
    int32 Layouts = 0, NumWaves = 0;
    for (int32 Level=1; Level<=3; ++Level) for (int32 Seed=0; Seed<100; ++Seed) for (bool Forced : {false,true})
    {
        TArray<FRogueliteRoom> A,B;
        bool FallbackA=false,FallbackB=false;
        const bool Forge = (Seed%2 == 1);
        const bool bValid = D::PreviewLayout(Seed,A,FallbackA,Forced,Level,Forge) &&
            D::PreviewLayout(Seed,B,FallbackB,Forced,Level,Forge) && FallbackA==Forced && FallbackB==Forced &&
            RogueRegion::ValidateGraph(A) && RogueDungeonTests::SameLayout(A,B);
        if (!bValid)
        {
            AddError(FString::Printf(TEXT("生成不稳定 · 区域 %d 种子 %d 回退 %d"),Level,Seed,Forced));
            return false;
        }
        if (A[8].EventId == A[9].EventId || (!Forge && (A[8].EventId == 6 || A[9].EventId == 6)) ||
            A[8].EventId/3 != Level-1 || A[9].EventId/3 != Level-1)
        {
            AddError(TEXT("事件重复、跨地区或错误提供升阶"));
            return false;
        }
        ++Layouts;
        Sizes.Add(A.Num());
        Events.Add(A[8].EventId);
        Events.Add(A[9].EventId);
        for (auto& Room : A)
        {
            if (Room.Type==R::Combat || Room.Type==R::Boss || Room.Type==R::Shop || Room.Type==R::Event)
            {
                const int32 Index=Room.Type==R::Event ? 12+Room.EventId%3 :
                    Room.Type==R::Shop ? 11 : Room.Type==R::Boss ? 10 : Room.TemplateIndex+(Room.bElite ? 8 : 0);
                const int32 ShapeId=15*(Level-1)+Index;
                if (!CheckedTrails.Contains(ShapeId))
                {
                    if (!RogueDungeonTests::CheckTrails(Room,Level,Bends))
                    {
                        AddError(FString::Printf(TEXT("门口引导应绕过掩体和坡脚 · 区域 %d 样式 %d"),Level,Index));
                        return false;
                    }
                    CheckedTrails.Add(ShapeId);
                }
            }
            if (Room.Type != R::Combat && Room.Type != R::Boss)
            {
                if ((Room.Type==R::Event || Room.Type==R::Shop) && !RogueDungeonTests::CheckService(Room,Level))
                {
                    AddError(FString::Printf(TEXT("事件或驿站物件缺失或侵入门口和危险圈 · 区域 %d 房 %d 事件 %d"),
                        Level,Room.Id,Room.EventId));
                    return false;
                }
                if (Room.EventId==2 || Room.EventId==4 || Room.EventId==6)
                {
                    if (Room.SpawnPoints.Num()!=20 || !RogueDungeonTests::HasClearance(Level,Room))
                    {
                        AddError(FString::Printf(TEXT("事件护卫刷点占用了装置 · 区域 %d 事件 %d"),Level,Room.EventId));
                        return false;
                    }
                }
                if (Room.WaveCount != 0 || Room.EnemyCount != 0 || !Room.EnemyTypes.IsEmpty())
                {
                    AddError(TEXT("非战斗节点不应自动启动战斗"));
                    return false;
                }
                continue;
            }
            if (Room.SpawnPoints.Num()!=20 || !RogueDungeonTests::HasClearance(Level,Room))
            {
                AddError(FString::Printf(TEXT("地形或刷点净空不合格 · 区域 %d 房 %d 样式 %d"),Level,Room.Id,Room.TemplateIndex));
                return false;
            }
            if (Room.bElite) EliteSites.Add(2*(Level-1)+Room.TemplateIndex);
            else if (Room.Type == R::Combat) Arenas.Add(8*(Level-1)+Room.TemplateIndex);
            const int32 ArtId=(Level-1)*10+Room.TemplateIndex+(Room.bElite ? 8 : 0);
            if (Room.Type==R::Combat && !CheckedDressing.Contains(ArtId))
            {
                FString Elevation;
                if (!RogueDungeonTests::CheckDressing(A,Room,Level,Seed,Elevation) ||
                    Elevations[Level-1].Contains(Elevation))
                {
                    AddError(FString::Printf(TEXT("战场天际线、门口净空或地表异常 · 区域 %d 样式 %d 种子 %d"),
                        Level,ArtId%10,Seed));
                    return false;
                }
                Elevations[Level-1].Add(MoveTemp(Elevation));
                CheckedDressing.Add(ArtId);
            }
            if ((Room.bElite && Room.WaveCount != 3) || Room.WaveCount < 2 || Room.WaveCount>4) return false;
            const int32 Waves = Room.WaveCount;
            for (int32 Wave=1; Wave<=Waves; ++Wave)
            {
                D::PreviewWave(Room,Seed,Level,Wave);
                auto& Other = B[Room.Id];
                D::PreviewWave(Other,Seed,Level,Wave);
                if (Room.EnemyTypes != Other.EnemyTypes || Room.FirstPocket != Other.FirstPocket ||
                    Room.EnemyTypes.IsEmpty() || Room.PendingEnemies != Room.EnemyTypes.Num() || Room.NextSpawnIndex != 0)
                {
                    AddError(TEXT("同种子波次、敌人编组或待生成数量不一致"));
                    return false;
                }
                if (Level == 1 && Room.Id == 1)
                {
                    if (Wave == 1 && (Room.EnemyTypes.Contains(uint8(E::WindDiver)) || Room.EnemyTypes.Num()>6)) return false;
                    if (Wave == 2 && !Room.EnemyTypes.Contains(uint8(E::WindDiver))) return false;
                }
                if (Level==1 && Room.Type==R::Combat && !Room.bElite && Room.TemplateIndex==1 && Wave==1)
                {
                    if (Room.EnemyCount<3 || Room.EnemyTypes[0]!=uint8(E::Grunt) ||
                        Room.EnemyTypes[1]!=uint8(E::Shooter) || Room.EnemyTypes[2]!=uint8(E::Shooter) ||
                        Room.ThreatBudget>11 || Room.EnemyCount>7)
                    {
                        AddError(FString::Printf(TEXT("对角断碑首波缺少近战或双射手，或超出预算 · 种子 %d"),Seed));
                        return false;
                    }
                }
                if (Level==2 && Room.Type==R::Combat && !Room.bElite && Room.TemplateIndex==7)
                {
                    const TArray<uint8> Script[] = {
                        {uint8(E::Grunt),uint8(E::TideCaster),uint8(E::Grunt),uint8(E::Grunt),uint8(E::TideCaster)},
                        {uint8(E::Bulwark),uint8(E::Runner),uint8(E::Runner),uint8(E::HoverArcher)},
                        {uint8(E::Grunt),uint8(E::MistMage),uint8(E::Runner),uint8(E::Grunt)}
                    };
                    if (Waves!=3 || Room.EnemyTypes!=Script[Wave-1])
                    {
                        AddError(FString::Printf(TEXT("引水桥庭应在术士波结束 · 种子 %d 房 %d 波 %d"),Seed,Room.Id,Wave));
                        return false;
                    }
                }
                ++NumWaves;
                for (const uint8 Type : Room.EnemyTypes) Species.Add(int32(Type));
            }
        }
    }
    TestEqual(TEXT("三地区普通及强制回退各一百种子"),Layouts,600);
    TestEqual(TEXT("十到十二个节点均可出现"),Sizes.Num(),3);
    TestEqual(TEXT("普通场地"),Arenas.Num(),24);
    TestEqual(TEXT("精英场地"),EliteSites.Num(),6);
    TestEqual(TEXT("三地区各有十个不同的正面地标，装饰避开门口与中央"),CheckedDressing.Num(),30);
    TestEqual(TEXT("三地区战斗、守卫、驿站和事件的四向引导"),CheckedTrails.Num()*4,180);
    TestTrue(TEXT("有遮挡的引导应实际转向"),Bends>=30);
    TestEqual(TEXT("事件"),Events.Num(),9);
    TestEqual(TEXT("十八普通、六精英和三守卫"),Species.Num(),27);
    TArray<FRogueliteRoom> Final;
    bool Fallback=false;
    TestTrue(TEXT("独立中庭"),D::PreviewLayout(-1,Final,Fallback,false,4) && Final.Num()==1 &&
        Final[0].Type==R::Boss && Final[0].EnemyTypes.Num()==1 && Final[0].EnemyTypes[0]==uint8(E::ZeroCore));
    TSet<int32> ArcVariants;
    for (int32 Seed=0; Seed<3; ++Seed)
    {
        if (!D::PreviewLayout(Seed,Final,Fallback,false,4) || Final.Num()!=1) return false;
        TArray<RogueRegionArt::FBlock> Surface, Skyline, Details;
        RogueRegionArt::Compose(Final,Final[0],4,Seed,Surface,Skyline,Details);
        int32 Middle=0;
        for (const auto& Piece : Surface)
        {
            const FVector Delta=Piece.Where-Final[0].Center;
            if (Delta.Size2D()<1200 || Delta.Size2D()>1420 || Piece.Where.Z+Piece.Size.Z*.5>3 ||
                Piece.Where.ContainsNaN() || Piece.Size.GetMin()<=0) return false;
            if (FMath::Abs(Delta.Size2D()-1319.)<1. && FMath::Abs(Delta.X)>740)
                Middle|=Delta.X>0 ? 1 : 2;
        }
        if (Middle==0 || Skyline.IsEmpty() || !RogueRegion::Features(4,Final[0]).IsEmpty()) return false;
        ArcVariants.Add(Middle);
    }
    TestEqual(TEXT("中庭弧线有三种走法，战场无新增掩体"),ArcVariants.Num(),3);
    TestFalse(TEXT("拒绝未知地区"),D::PreviewLayout(1,Final,Fallback,false,5));
    AddInfo(FString::Printf(TEXT("地区布局 %d · 波次 %d · 普通 %d · 精英 %d · 事件 %d"),
        Layouts,NumWaves,Arenas.Num(),EliteSites.Num(),Events.Num()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueDungeonExpeditionTest, "Roguelite.Expedition.Dungeon.RecoveryAndDoors",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueDungeonExpeditionTest::RunTest(const FString&)
{
    using S = ERogueEventState;
    using R = ERogueliteRoomState;
    FTestWorldWrapper Fixture;
    if (!Fixture.CreateTestWorld(EWorldType::Game))
    {
        Fixture.ForwardErrorMessages(this);
        return false;
    }
    UWorld* World = Fixture.GetTestWorld();
    auto* D = World->SpawnActor<ARogueliteDungeon>();
    if (!TestNotNull(TEXT("地牢夹具"),D)) return false;
    D->RunSeed = 84352;
    D->FloorNumber = 2;
    D->WedgeCount = 1;
    D->CurrentRoomId = 7;
    D->Depth = 3;
    if (!D->PreviewLayout(D->RunSeed,D->Rooms,D->bUsedFallback,false,2,false,D->Depth)) return false;
    D->Station = {4,5,true,true,true,false,true};
    D->bChartNextStation = true;
    for (int32 Id : {1,2,5,6,7,8,9})
    {
        auto& Room = D->Rooms[Id];
        Room.bDiscovered = true;
        Room.State = R::Cleared;
        Room.bRewardGranted = Id < 7;
        Room.bRewardClaimed = Id == 1 || Id == 5;
    }
    D->Rooms[8].EventState = S::Complete;
    D->Rooms[8].ResultIndex = 2;
    D->Rooms[9].EventState = S::Abandoned;
    D->Rooms[6].bCharted = true;
    const FString Signature = D->GetGenerationSignature();
    TArray<uint8> Snapshot;
    {
        FMemoryWriter Write(Snapshot,true);
        D->SerializeExpedition(Write);
        TestFalse(TEXT("写入区域安全快照"),Write.IsError());
    }
    if (Snapshot.IsEmpty()) return false;
    D->Rooms.Reset();
    D->Station = {};
    D->FloorNumber = 1;
    D->WedgeCount = 0;
    {
        FMemoryReader Read(Snapshot,true);
        D->SerializeExpedition(Read);
        if (!TestFalse(TEXT("读取区域安全快照"),Read.IsError()) || D->Rooms.Num()<10) return false;
    }
    TestEqual(TEXT("签名不变"),D->GetGenerationSignature(),Signature);
    TestEqual(TEXT("恢复两间主房，支线不抵扣主房"),D->GetClearedMainRooms(),2);
    TestTrue(TEXT("物理门与两条环线一致"),D->ValidateLayout());
    TestTrue(TEXT("已领宝箱不重建"),D->IsRewardClaimed(1) && !D->Rooms[1].RewardChest.IsValid());
    TestTrue(TEXT("待领普通箱和精英箱各重建一次"),D->Rooms[2].RewardChest.IsValid() && D->Rooms[6].RewardChest.IsValid() &&
        D->Rooms[2].RewardCount == 1 && !D->SpawnReward(D->Rooms[2]));
    TestTrue(TEXT("商店库存、购买和刷新同步"),D->Station.bPaidHeal && D->Station.bFreeHeal && D->Station.bRefreshed &&
        D->Station.bCircuitSold && !D->Station.bWeaponSold && D->Station.Circuit == 4 && D->Station.Weapon == 5);
    TestTrue(TEXT("事件完成与放弃分别保留"),D->Rooms[8].EventState == S::Complete && D->Rooms[8].ResultIndex == 2 &&
        D->Rooms[9].EventState == S::Abandoned && D->Rooms[6].bCharted && D->bChartNextStation);
    {
        TArray<uint8> Invalid;
        auto& Corrupt = D->Rooms[8];
        Corrupt.EventState = S::Available;
        {
            FMemoryWriter OldReceipt(Invalid,true);
            D->SerializeExpedition(OldReceipt);
            TestTrue(TEXT("拒绝可交互事件残留结算选项"),OldReceipt.IsError());
        }
        Invalid.Reset();
        Corrupt.EventState = S::Prize;
        Corrupt.ResultIndex = 0;
        // No tide event may have an unclaimed paid prize without its weapon pair.
        FMemoryWriter Writer(Invalid,true);
        D->SerializeExpedition(Writer);
        TestTrue(TEXT("拒绝缺失候选的待领取事件"),Writer.IsError());
        Corrupt.EventState = S::Complete;
        Corrupt.ResultIndex = 2;
    }
    int32 Closed = 0;
    for (ARogueliteRoomDoor* Door : D->Doors)
    {
        const bool bGuard = Door->RoomA == 4 || Door->RoomB == 4;
        Closed += Door->IsSealed();
        const FVector Dir = (D->Rooms[Door->RoomB].Center-D->Rooms[Door->RoomA].Center).GetSafeNormal2D();
        const FVector At = Door->Ground+FVector(0,0,98);
        FHitResult Hit;
        const bool bBlocked = World->SweepSingleByChannel(Hit,At-Dir*105,At+Dir*105,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeCapsule(35,78),FCollisionQueryParams::DefaultQueryParam);
        TestTrue(TEXT("只有守卫门阻挡角色胶囊"),bGuard ? bBlocked && Hit.GetActor()==Door : !bBlocked);
    }
    TestEqual(TEXT("守卫门仍关闭"),Closed,1);
    D->Rooms[3].bRewardGranted = true;
    D->bStarted = false;
    D->UpdateDoors();
    TestTrue(TEXT("三主房后守卫入口开放"),D->Doors[D->Rooms[4].DoorIds[0]]->IsOpen());
    D->Rooms[6].State = R::Combat;
    D->UpdateDoors();
    for (int32 DoorId : D->Rooms[6].DoorIds)
        TestTrue(TEXT("进入精英房后两端均封闭"),D->Doors[DoorId]->IsSealed());
    D->Rooms[6].State = R::Cleared;
    D->UpdateDoors();
    const int32 DoorCount = D->Doors.Num();
    Snapshot[0] ^= 1;
    FMemoryReader Broken(Snapshot,true);
    D->SerializeExpedition(Broken);
    TestTrue(TEXT("错误版本不覆盖当前地图"),Broken.IsError() && D->Doors.Num() == DoorCount);
    D->DestroyFloor();

    // Saving just after receiving the wedge and saving after backtracking
    // both restore a traversable exit without replaying the first chapter.
    D->FloorNumber = 1;
    D->WedgeCount = 0;
    D->bForgeEligible = D->bChartNextStation = false;
    if (!D->PreviewLayout(D->RunSeed,D->Rooms,D->bUsedFallback,false,1,false,D->Depth)) return false;
    for (int32 Id : {1,2,3,4,7})
    {
        auto& Room = D->Rooms[Id];
        Room.bDiscovered = true;
        Room.State = R::Cleared;
        Room.bRewardGranted = Room.bRewardClaimed = Id != 7;
    }
    for (int32 SavedRoom : {4,7})
    {
        D->CurrentRoomId = SavedRoom;
        TArray<uint8> PostGuardian;
        {
            FMemoryWriter Write(PostGuardian,true);
            D->SerializeExpedition(Write);
            if (!TestFalse(TEXT("首区领取定界楔后仍可保存"),Write.IsError())) return false;
        }
        FMemoryReader Read(PostGuardian,true);
        D->SerializeExpedition(Read);
        if (!TestTrue(TEXT("读回首区守卫或折返驿站的断点"),!Read.IsError() && Read.AtEnd() &&
            D->CurrentRoomId == SavedRoom && D->Rooms.Num() >= 10)) return false;
        TestTrue(TEXT("续档不强制弹窗，不复发奖励，金纹出口仍可交互"),D->bRegionExitReady &&
            !D->bBossLootCollected && !D->IsAwaitingRegionChoice() && D->GetWedgeCount() == 1 &&
            D->IsRewardClaimed(4) && !D->Rooms[4].RewardChest.IsValid() &&
            D->Rooms[4].EventActor.IsValid() && !D->Rooms[4].EventActor->IsHidden() &&
            D->Doors[D->Rooms[4].DoorIds[0]]->IsOpen());
    }
    D->DestroyFloor();

    // No player is possessed yet. A resumed level must use the stored
    // offers, not a default pawn class or the title screen's last choice.
    D->WedgeCount = 0;
    int32 RackId = INDEX_NONE;
    for (int32 Seed=0; Seed<100 && RackId==INDEX_NONE; ++Seed)
    {
        D->RunSeed=Seed;
        if (!D->PreviewLayout(Seed,D->Rooms,D->bUsedFallback,false,1,false,D->Depth)) return false;
        for (int32 Id : {8,9}) if (D->Rooms[Id].EventId==0) RackId=Id;
    }
    if (!TestTrue(TEXT("存在失落武器架测试区"),D->Rooms.IsValidIndex(RackId))) return false;
    D->CurrentRoomId=RackId;
    D->Rooms[RackId].bDiscovered=true;
    D->Rooms[RackId].State=R::Cleared;
    for (int32 First : {10,1})
    {
        D->Rooms[RackId].Choices[0]=First;
        D->Rooms[RackId].Choices[1]=First+1;
        TArray<uint8> Offers;
        {
            FMemoryWriter Write(Offers,true);
            D->SerializeExpedition(Write);
            if (!TestFalse(TEXT("保存未决试用品"),Write.IsError())) return false;
        }
        FMemoryReader Read(Offers,true);
        D->SerializeExpedition(Read);
        if (!TestTrue(TEXT("重建武器架与未决候选"),!Read.IsError() && Read.AtEnd() &&
            D->Rooms.IsValidIndex(RackId) && D->Rooms[RackId].EventActor.IsValid())) return false;
        TInlineComponentArray<UInstancedStaticMeshComponent*> Gear(D->Rooms[RackId].EventActor.Get());
        int32 Visible=0;
        for (const auto* Piece : Gear)
            if (Piece->IsVisible() && (Piece->ComponentHasTag(TEXT("TrialRifles")) || Piece->ComponentHasTag(TEXT("TrialBlades"))))
            {
                ++Visible;
                TestEqual(TEXT("架上武器与持久候选职业一致"),Piece->ComponentHasTag(TEXT("TrialRifles")),First>=9);
            }
        TestEqual(TEXT("两种外观仅显示一种"),Visible,1);
    }
    D->DestroyFloor();

    // Timings are driven by the same game-time path as the live event, never the operating-system clock.
    D->FloorNumber = 1;
    D->CurrentRoomId = 8;
    if (!D->PreviewLayout(27,D->Rooms,D->bUsedFallback,false,1)) return false;
    auto* Hero = World->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("挑战角色"),Hero)) return false;
    Hero->SetRunActive(true);
    auto& Event = D->Rooms[8];
    Event.bDiscovered = true;
    Event.EventId = 1;
    const float Health = Hero->GetHealth();
    D->StartEvent(Event,*Hero);
    D->TickEvent(Event,*Hero,30.1f);
    TestTrue(TEXT("断桥超时只扣一点生命并允许重试"),Hero->GetHealth() == Health-1 &&
        Event.EventState == S::Available && D->ActiveRoomId == INDEX_NONE);
    D->StartEvent(Event,*Hero);
    D->ResolveEvent(Event,S::Abandoned,TEXT("测试放弃"));
    D->StartEvent(Event,*Hero);
    TestTrue(TEXT("放弃后不重复激活"),Event.EventState==S::Abandoned && !D->IsEventRunning());
    Event.EventId = 4;
    Event.EventState = S::Available;
    D->StartEvent(Event,*Hero);
    Hero->SetActorLocation(Event.Center+FVector(0,0,100));
    D->TickEvent(Event,*Hero,9.f);
    Hero->SetActorLocation(Event.Center+FVector(520,0,100));
    D->TickEvent(Event,*Hero,5.f);
    TestEqual(TEXT("离开三米圈停止累计"),D->HoldTime,9.f);
    D->TickEvent(Event,*Hero,31.5f);
    TestTrue(TEXT("打捞超时清除增援并开放出路"),Event.EventState==S::Failed && !D->IsEventRunning() &&
        Event.PendingEnemies==0 && Event.State==R::Cleared);
    Event.EventId = 7;
    Event.EventState = S::Available;
    D->StartEvent(Event,*Hero);
    Hero->SetActorLocation(Event.Center+FVector(1100,0,100));
    D->TickEvent(Event,*Hero,.1f);
    TestTrue(TEXT("离开压力环未获得奖励"),Event.EventState==S::Failed && !D->IsEventRunning() && Hero->GetGold()==0);
    return true;
}
#endif
