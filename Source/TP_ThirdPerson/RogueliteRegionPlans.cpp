#include "RogueliteRegionPlans.h"
#include "RogueliteDungeon.h"

namespace RogueRegion
{
    bool OnTidePier(const FRogueliteRoom& Room, const FVector& Center)
    {
        if (Room.Type!=ERogueliteRoomType::Shop) return false;
        const FVector Local = Center - ServicePoint(Room);
        const double Y = FMath::Abs(Local.Y);
        const int32 X = ServiceArtOffset+PierOffset(Local.Y<0 ? -1 : 1);
        return Y>=206. && Y<=900. && FMath::Abs(Local.X-X)<=PierHalfWidth;
    }

    // Shared by ambusher concealment and dry/wet foot contacts.
    bool InShallows(const FRogueliteRoom& Room, const FVector& Center)
    {
        const FVector Here = Center - Room.Center;
        const double X = FMath::Abs(Here.X), Y = FMath::Abs(Here.Y);
        const double W = Room.HalfExtent.X, H = Room.HalfExtent.Y;
        if (Here.Z >= 108. || X > W * .815 || Y < H * .149 || Y > H * .699) return false;
        if (X <= W * .8 && (Y <= 250. || (Room.Type == ERogueliteRoomType::Combat && !Room.bElite &&
            Room.TemplateIndex == 3 && FMath::Abs(Y - H * .46) <= 173.))) return false;
        if (OnTidePier(Room,Center)) return false;
        // Even the low toes of a ramp are dry. Height alone cannot distinguish
        // these from the adjacent shallows.
        for (const auto& Deck : RogueRegion::Features(2, Room))
        {
            if (Deck.Type != RogueRegion::EFeature::Quay && Deck.Type != RogueRegion::EFeature::Dam) continue;
            const FVector Offset = Here - Deck.Base;
            if (FMath::Abs(Offset.X) <= Deck.Size.X * .5 + Deck.Ramp && FMath::Abs(Offset.Y) <= Deck.Size.Y * .5) return false;
        }
        return true;
    }

    // Coordinates in centimetres. The centre is reserved for a reward or a combat objective.
    TArray<FFeature> Features(int32 Floor, const FRogueliteRoom& Room)
    {
        using E = EFeature;
        TArray<FFeature> Result;
        auto Add = [&](E Kind, float X, float Y, float Width, float Length, float Height, float Ramp = 0)
        {
            Result.Add(FFeature{Kind, FVector(X,Y,0), FVector(Width,Length,Height), Ramp});
        };
        if (Room.Type==ERogueliteRoomType::Event)
        {
            // Keep the guarded service furniture out of the enemy landing grid.
            if (Room.EventId==4) Add(E::Bench,355,0,134,166,143);
            if (Room.EventId==6) Add(E::Bench,476,0,232,292,119);
            return Result;
        }
        if (Room.Type == ERogueliteRoomType::Boss)
        {
            if (Floor == 1)
            {
                for (int32 X : {-1,1}) for (int32 Y : {-1,1})
                    Add(E::Pillar, X*840,Y*840,215,215,235 + (X + Y)*27);
            }
            if (Floor == 2)
                for (int32 S : {-1,1}) Add(E::Dam, S*620,S*650,400,195,174);
            if (Floor == 3)
                for (int32 S : {-1,1}) Add(E::Furnace, 0,S*830,520,410,420);
            return Result;
        }
        if (Room.Type != ERogueliteRoomType::Combat) return Result;
        if (Room.bElite)
        {
            const bool Second = Room.TemplateIndex == 1;
            for (int32 S : {-1,1})
            {
                if (Floor == 1 && !Second)
                {
                    Add(E::Pillar, S*920,S*640,210,220,260);
                    Add(E::LowWall, -S*590,S*1120,440,130,72);
                }
                else if (Floor == 1)
                {
                    Add(E::Terrace, S*590,-S*1090,640,430,86,310);
                    Add(E::Root, S*1190,S*710,165,176,235);
                }
                else if (Floor == 2 && !Second)
                {
                    Add(E::Quay, S*300,S*1230,1220,370,66,275);
                    Add(E::Dam, S*820,-S*505,370,150,177);
                }
                else if (Floor == 2)
                {
                    Add(E::Dam, S*620,S*650,164,490,197);
                    Add(E::Quay, S*780,-S*850,440,480,98,318);
                }
                else if (Floor == 3 && !Second)
                {
                    Add(E::Furnace, S*1050,S*480,410,380,310);
                    Add(E::Bench, -S*360,S*1200,510,126,72);
                }
                else
                {
                    Add(E::Gantry, S*710,S*810,320,380,72,280);
                    Add(E::Furnace, -S*910,S*590,285,245,269);
                    Add(E::Bench, 0,S*1270,430,125,82);
                }
            }
            return Result;
        }
        switch (8*(Floor-1) + Room.TemplateIndex)
        {
        // 石门遗迹。双柱、交叉断碑、回转根道、三台、坡桥、窄门、塌方、方庭。
        case 0:
            Add(E::Pillar, -350,-605,185,195,276);
            Add(E::Pillar, 350,605,185,195,212);
            Add(E::Terrace, 660,-1080,590,415,66,280);
            break;
        case 1:
            for (int32 S : {-1,1})
            {
                Add(E::Pillar, S*645,S*620,315,160,222);
                Add(E::LowWall, -S*900,S*840,156,450,80);
            }
            break;
        case 2:
            Add(E::Root, -640,420,202,206,240);
            Add(E::Root, -245,810,192,215,280);
            Add(E::Root, 285,885,169,168,202);
            Add(E::LowWall, -635,-420,158,565,68);
            Add(E::Terrace, 750,-625,480,450,87,340);
            break;
        case 3:
            for (int32 S : {-1,1}) Add(E::Terrace,S*785,-675,355,420,74,270);
            Add(E::Terrace,0,810,690,450,90,315);
            Add(E::Pillar,-1075,860,158,178,223);
            break;
        case 4:
            Add(E::Terrace,0,-880,1260,490,128,418);
            Add(E::Terrace,0,845,865,465,81,286);
            for (int32 S : {-1,1}) Add(E::Root,S*1130,S*490,150,150,237);
            break;
        case 5:
            for (int32 S : {-1,1})
            {
                Add(E::Pillar, 225,S*660,267,738,266);
                Add(E::LowWall,-630,-S*940,210,284,75);
            }
            break;
        case 6:
            for (int32 S : {-1,1})
            {
                Add(E::Root,S*870,S*900,177,198,245);
                Add(E::Pillar,-S*920,S*690,265,142,195);
            }
            break;
        case 7:
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
                Add(X==Y?E::Pillar:E::Root, X*1100,Y*955,210,186,225);
            for (int32 S : {-1,1}) Add(E::LowWall,S*675,-S*510,440,158,74);
            break;

        // 潮汐回廊。两岸高差和有实物碰撞的堤坝决定可用射线。
        case 8:
            for (int32 S : {-1,1})
            {
                Add(E::Dam,S*675,S*620,150,450,174);
                Add(E::Quay,-S*680,S*890,510,390,60,255);
            }
            break;
        case 9:
            for (int32 S : {-1,1})
            {
                Add(E::Quay, S*525,S*1040,1080,460,S==1?124:65,375);
                Add(E::Dam,-S*605,S*670,510,191,185);
            }
            break;
        case 10:
            for (int32 S : {-1,1})
            {
                Add(E::Dam, S*650,0,170,700,200);
                Add(E::Quay,0,S*860,930,420,70,298);
            }
            break;
        case 11:
            for (int32 S : {-1,1})
            {
                Add(E::Quay,S*680,-780,390,480,70,278);
                Add(E::Dam,S*887,645,245,360,153);
            }
            Add(E::Quay,0,875,625,458,80,276);
            break;
        case 12:
            for (int32 S : {-1,1})
            {
                Add(E::Quay,0,S*885,1750,538,S==1?127:93,400);
                Add(E::Dam,S*770,-S*405,290,145,164);
            }
            break;
        case 13:
            for (int32 S : {-1,1})
            {
                Add(E::Dam,S*255,S*719,205,890,189);
                Add(E::Quay,-S*865,S*960,310,472,88,285);
            }
            break;
        case 14:
            for (int32 S : {-1,1})
            {
                Add(E::Dam,S*916,S*766,416,154,190);
                Add(E::LowWall,-S*724,S*647,420,120,61);
            }
            break;
        case 15:
            for (int32 S : {-1,1})
            {
                Add(E::Dam, S*615,S*655,485,184,186);
                Add(E::Quay,-S*785,S*1010,610,375,86,318);
            }
            break;

        // 赤铁熔炉。双炉、错位炉、回转铸台、工位、吊架、锅炉、喷气、炉心。
        case 16:
            for (int32 S : {-1,1}) Add(E::Furnace,185,S*814,419,378,287);
            Add(E::Bench,-940,490,395,136,76);
            break;
        case 17:
            for (int32 S : {-1,1})
            {
                Add(E::Furnace,S*535,-S*675,356,432,275);
                Add(E::Bench,S*920,S*911,425,156,80);
            }
            break;
        case 18:
            Add(E::Furnace,-564,515,446,366,291);
            Add(E::Bench,55,665,665,195,105);
            Add(E::Furnace,655,-386,375,401,264);
            Add(E::Gantry,-480,-810,610,476,64,258);
            break;
        case 19:
            for (int32 S : {-1,1}) Add(E::Bench,S*797,360,519,272,148);
            Add(E::Furnace,0,-895,494,394,275);
            Add(E::Gantry,0,1160,636,414,69,272);
            break;
        case 20:
            for (int32 S : {-1,1})
            {
                Add(E::Gantry,S*625,S*840,741,521,106,346);
                Add(E::Furnace,S*1030,-S*655,325,370,285);
            }
            break;
        case 21:
            for (int32 S : {-1,1})
            {
                Add(E::Furnace,-115,S*614,625,650,315);
                Add(E::Bench,S*930,-S*858,330,143,76);
            }
            break;
        case 22:
            for (int32 S : {-1,1})
            {
                Add(E::Furnace,S*945,S*869,371,360,291);
                Add(E::Bench,-S*910,S*747,371,156,71);
            }
            break;
        case 23:
            for (int32 S : {-1,1})
            {
                Add(E::Furnace,S*1120,S*931,465,350,338);
                Add(E::Gantry,S*672,-S*921,513,430,84,309);
                Add(E::Bench,-S*709,-S*485,351,127,78);
            }
            break;
        }
        return Result;
    }

    bool MakeSpawnSites(int32 Floor, FRogueliteRoom& Room)
    {
        Room.SpawnPoints.Reset();
        if (Room.Type != ERogueliteRoomType::Combat && Room.Type != ERogueliteRoomType::Boss &&
            (Room.Type != ERogueliteRoomType::Event || (Room.EventId != 2 && Room.EventId != 4 && Room.EventId != 6)))
            return true;
        const TArray<FFeature> Geometry = Features(Floor, Room);
        for (int32 Sector = 0; Sector < 4; ++Sector)
        {
            const double W = (Sector & 1 ? 1 : -1) * Room.HalfExtent.X;
            const double H = (Sector & 2 ? 1 : -1) * Room.HalfExtent.Y;
            // Prefer a front, two flanks and a back line. Avoid ledges and their ramp ends.
            for (FVector2D Goal : {FVector2D(.33,.14), FVector2D(.26,.60), FVector2D(.71,.44),
                                   FVector2D(.48,.78), FVector2D(.78,.78)})
            {
                double Score = MAX_dbl;
                FVector Best(0);
                for (int32 X = 1; X <= 8; ++X) for (int32 Y = 1; Y <= 8; ++Y)
                {
                    const FVector P(W*X*.1,H*Y*.1,0);
                    const double Dist = FVector::DistSquared2D(P, FVector(Goal.X*W,Goal.Y*H,0));
                    if (Dist >= Score || P.SizeSquared2D() < FMath::Square(430.)) continue;
                    if (Geometry.ContainsByPredicate([&](const FFeature& F)
                        {
                            return FMath::Abs(P.X - F.Base.X) < .5*F.Size.X+F.Ramp+140 &&
                                   FMath::Abs(P.Y - F.Base.Y) < .5*F.Size.Y+140;
                        })) continue;
                    const FVector World = P+Room.Center;
                    if (Room.SpawnPoints.ContainsByPredicate([&](const FVector& Existing)
                        { return FVector::DistSquared2D(World, Existing) < FMath::Square(253.); })) continue;
                    Best = World + FVector(0,0,70);
                    Score = Dist;
                }
                if (Score == MAX_dbl) return false;
                Room.SpawnPoints.Add(Best);
            }
        }
        return true;
    }
}
