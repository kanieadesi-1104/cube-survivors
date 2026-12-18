#include "RogueliteRegionArt.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"

namespace RogueRegionArt::Services
{
    // The chart and the ship that later appears on the outpost share a teal
    // sail. Other small props repeat the glyphs on the two approach signs.
    const FColor Dark(41,54,61), Iron(81,97,105), Edge(177,203,207), Silver(225,232,211);
    const FColor Wood(105,72,48), Plank(151,108,70), Brass(212,148,66), Gold(242,190,90);
    const FColor Sea(63,157,163), Ice(116,222,214), Coal(52,44,46), Heat(242,139,60);

    void Rack(const FBrush& B,bool Gunner)
    {
        for (int32 S : {-1,1})
        {
            const FColor Enamel=S<0 ? Sea : Brass;
            B.Put(96,S*186,207,41,40,19,Enamel);
            B.Put(96,S*186,220,29,29,10,Gold);
            for (int32 Height : {59,142})
            {
                B.Put(74,S*186,Height,17,22,20,Dark);
                B.Put(63,S*186,Height,8,10,10,Gold,45);
            }
            const FBrush Item{B.Parts,B.Origin+FVector(65,S*79,0)};
            if (!Gunner)
            {
                // Distinguish the wide short blade from the long, narrow one.
                const double Width=S<0 ? 42 : 26;
                const double Tip=S<0 ? 174 : 196;
                Item.Put(0,0,68,18,19,56,Enamel);
                for (int32 K=0; K<3; ++K) Item.Put(0,0,55+K*13,21,20,5,Dark,12);
                Item.Put(0,0,44,25,25,19,Gold);
                Item.Put(0,0,94,32,85,15,Gold);
                Item.Put(-17,0,94,8,22,22,Enamel,45);
                Item.Put(0,0,(Tip+101)*.5,16,Width,Tip-101,Edge);
                Item.Put(-9,-Width*.32,(Tip+101)*.5,4,Width*.29,Tip-101,Silver);
                Item.Put(-10,5,124,4,6,45,Enamel);
                Item.Put(0,0,Tip+6,15,Width*.69,14,Edge);
                Item.Put(0,0,Tip+18,14,Width*.35,11,Silver);
            }
            else
            {
                Item.Put(0,-12,61,29,29,43,Plank,-25);
                Item.Put(0,-19,41,32,40,13,Dark);
                Item.Put(0,0,108,33,38,65,Iron);
                Item.Put(0,26,112,20,22,27,Wood);
                Item.Put(-18,-2,112,6,34,36,Enamel);
                Item.Put(-22,-1,112,5,12,12,Gold,45);
                const int32 Length=S<0 ? 50 : 72;
                Item.Put(0,0,140+Length*.5,23,21,Length,Dark);
                Item.Put(0,0,157,28,28,15,Gold);
                Item.Put(0,0,140+Length,29,28,13,Iron);
                if (S>0)
                {
                    Item.Put(0,-21,133,13,21,12,Gold);
                    Item.Put(0,-36,144,15,17,56,Dark);
                    Item.Put(0,-36,174,20,22,10,Sea);
                }
                else Item.Put(0,-18,164,22,16,47,Iron);
            }
        }
    }

    void Bridge(const FRogueliteRoom& Room,TArray<FBlock>& Parts)
    {
        const FBrush Gorge{Parts,Room.Center};
        // The recessed stone channel is a failed landing. Keep its ripple
        // marks below ankle height and well below the stepping surfaces.
        for (int32 K=-7;K<=7;++K)
        {
            const double Bend=(K*K+17*K+77)%5;
            Gorge.Put(K*171,468,6.4,166,709,.98,K%3 ? FColor(52,77,76) : FColor(56,82,80));
            for (int32 S : {-1,1})
            {
                Gorge.Put(K*171,468+S*(327+Bend*8),7.12,168,54+Bend*14,1.19,FColor(65,93,87));
                Gorge.Put(K*171-26,468+S*(301-Bend*17),7.94,89+11*Bend,11,1.05,FColor(92,121,111));
                Gorge.Put(K*171,468+S*(389-Bend*6),8.53,169-4*Bend,30+12*Bend,2.25,
                    K%2 ? FColor(78,95,76) : FColor(88,102,79));
            }
        }
        for (int32 Step=0; Step<5; ++Step)
        {
            const FBrush Deck{Parts,RogueRegion::BridgePoint(Room,Step)};
            for (int32 Slat=-2; Slat<=2; ++Slat)
                Deck.Put(66*Slat,0,1.25,63,302,2.5,Slat%2 ? Wood : Plank);
            for (int32 S : {-1,1})
            {
                Deck.Put(0,S*179,-28,337,12,37,Dark);
                for (int32 Brace=0;Brace<2;++Brace)
                {
                    Deck.Put(0,S*179,-60-Brace*35,339,12,32,Brace ? Wood : Plank);
                    Deck.Put(S*173,0,-60-Brace*35,12,346,32,Brace ? Wood : Plank);
                }
                for (int32 X : {-125,125})
                {
                    Deck.Put(X,S*186,-63,38,14,126,Wood);
                    Deck.Put(X,S*192,-23,41,13,44,Brass);
                    Deck.Put(X,S*195,-25,13,8,13,Edge);
                }
            }
            if (Step==4)
            {
                // Bearing blocks support the hand wheel behind the landing
                // marker without adding a solid obstacle to the final jump.
                Deck.Put(147,0,12,104,258,24,Dark);
                Deck.Put(182,0,81,44,68,146,Wood);
                Deck.Put(182,0,131,55,93,51,Brass);
                for (int32 S : {-1,1})
                {
                    Deck.Bar({182,S*102.,21},{182,0,123},21,33,Plank);
                    Deck.Put(162,S*103,37,53,37,35,Brass);
                }
            }
            // The number of inlays matches the short-platform counter.
            if (Step>0 && Step<4)
                for (int32 K=0; K<Step; ++K)
                    Deck.Put(-102,(2*K-Step+1)*19,4.3,41,19,2.8,Ice,0,0,.16f);
        }
    }

    void Sluices(const FBrush& B)
    {
        for (int32 S : {-1,1})
        {
            const FBrush Plate{B.Parts,B.Origin+FVector(63,431*S,236)};
            Plate.Put(0,0,0,19,144,144,Dark);
            Plate.Arch(-9,0,0,86,12,12,S<0 ? Sea : Brass,14,12);
            if (S<0)
            {
                Plate.Put(-17,0,0,12,102,27,Ice,0,0,.32f);
                Plate.Put(-17,0,0,14,27,104,Ice,0,0,.32f);
            }
            else
            {
                Plate.Put(-18,0,0,14,79,79,Gold,45,0,.29f);
                Plate.Put(-23,0,0,11,54,54,Dark,45);
                Plate.Put(-29,0,0,9,24,24,Ice,45,0,.25f);
            }
        }
    }

    void Winch(const FBrush& B)
    {
        // Keep the actual winch circle completely clear at ground level.
        B.Put(355,0,76,138,188,133,Wood);
        for (int32 Side : {-1,1})
        {
            B.Put(355,0,76+Side*57,143,197,17,Brass);
            B.Put(355,75*Side,78,147,18,144,Iron);
            B.Put(344,126*Side,161,33,34,316,Iron);
            B.Put(344,126*Side,290,45,46,23,Brass);
            B.Put(286,126*Side,126,106,29,22,Iron);
        }
        B.Put(344,0,313,59,311,34,Wood);
        for (int32 I=-2; I<=2; ++I) B.Put(344,I*16,312,68,13,47,I%2 ? Plank : Gold);
        B.Put(353,0,233,10,10,133,Gold);
        B.Put(353,0,153,25,31,23,Sea);
    }

    void SeaChart(const FBrush& B)
    {
        for (int32 S : {-1,1})
        {
            B.Put(0,S*172,129,287,29,26,Plank);
            for (int32 X : {-121,121}) B.Put(X,S*172,129,23,33,30,Brass);
        }
        for (int32 I=-5; I<=5; ++I)
            B.Put(-79+4*I,I*23,122,10,13,3,Sea,0,-10);
        // North quay wheel. Its turquoise plinth matches the sluice gates.
        const FBrush Wheel{B.Parts,B.Origin+FVector(-40,-106,178)};
        Wheel.Put(9,0,-27,16,18,55,Iron);
        Wheel.Arch(0,0,0,34,10,10,Wood,15,10);
        for (int32 I=0; I<3; ++I) Wheel.Put(0,0,0,11+I,66,6,Brass,60*I);
        Wheel.Put(-9,0,0,13,14,14,Ice,45,0,.23f);
        // The central beacon marks the hidden channel under the lighthouse.
        B.Put(0,0,143,53,53,29,Iron);
        B.Put(0,0,168,38,39,27,Silver);
        B.Put(0,0,188,35,36,17,Sea);
        B.Put(0,0,204,49,51,11,Dark);
        B.Put(0,0,221,33,34,24,Gold,0,0,.54f);
        B.Put(0,0,236,49,50,9,Dark);
        B.Put(0,0,244,29,29,10,Sea);
        // Merchant ship with a stepped fore-and-aft rig.
        const FBrush Hull{B.Parts,B.Origin+FVector(40,106,131)};
        for (int32 I=0; I<3; ++I) Hull.Put(0,0,4+I*9,31+I*5,59+I*16,9,I==1 ? Brass : Wood);
        Hull.Put(0,4,64,7,7,82,Dark);
        for (int32 K=0; K<4; ++K)
        {
            Hull.Put(-2,-17+K*4,37+K*14,9,41-8*K,14,Sea);
            Hull.Put(-2,22-3*K,37+K*14,9,29-6*K,14,Silver);
        }
        Hull.Put(0,14,100,8,22,11,Gold);
    }

    void Forge(const FBrush& B)
    {
        B.Put(0,0,64,211,264,115,Coal);
        B.Put(0,0,32,230,293,42,Iron);
        B.Put(-107,0,81,9,151,67,Wood);
        for (int32 I=-2; I<=2; ++I) B.Put(-115,I*28,79,11,16,49,Heat,0,0,.27f);
        B.Put(-14,0,156,93,131,19,Dark);
        B.Put(-14,0,185,65,79,46,Iron);
        B.Put(-14,0,211,87,148,21,Dark);
        B.Put(-14,0,228,89,163,15,Edge);
        for (int32 I=0; I<3; ++I)
            B.Put(-14,-90-I*16,223+I*3,65-19*I,17,26-7*I,Iron);
        B.Put(-18,2,243,38,81,15,Heat,0,0,.41f);
        B.Put(109,0,291,47,339,39,Iron);
        B.Put(109,0,291,54,76,51,Brass);
        B.Put(101,0,249,19,39,69,Dark);
    }

    void Valves(const FBrush& B)
    {
        // The pressure gauge is on the back of each nozzle, clear of the
        // sweeping attack telegraph and all four escape quadrants.
        B.Put(0,0,94,274,342,19,Iron);
        B.Put(0,0,109,72,72,32,Wood);
        // A horizontal handwheel stays below the shoulder camera even at
        // the near edge of the ring. Its footprint fits on the casing.
        for (int32 K=0;K<12;++K)
        {
            const double Angle=K*30.;
            const FVector Axis=FRotator(0,Angle,0).Vector();
            B.Put(Axis.X*59,Axis.Y*59,127,15,35,16,Brass,0,Angle);
        }
        for (int32 K=0; K<3; ++K) B.Put(0,0,127,113,12,12,Heat,0,60*K);
        B.Put(0,0,131,35,35,23,Iron,0,45);
        for (int32 S : {-1,1})
        {
            B.Put(127,S*168,19,56,32,159,Brass);
            B.Put(34,S*123,106,141,29,17,Coal);
        }
    }

    void Outpost(const FBrush& B,int32 Floor)
    {
        if (Floor==1)
        {
            for (int32 K=-6; K<=6; ++K)
            {
                const int32 Leaves=FMath::Abs(K)<=2 ? 1 : 2+((K*K+K+9)%4);
                B.Put(-141,K*34,259,30,39,28,K%2 ? FColor(76,128,72) : FColor(112,151,81),K*5);
                for (int32 Leaf=0; Leaf<Leaves; ++Leaf)
                    B.Put(-143,K*34+9*(Leaf%2),240-Leaf*15,18,21,19,Leaf%2 ? FColor(93,150,76) : FColor(49,102,77),34);
                if (!(K%3)) B.Put(-156,K*34,238,12,16,16,Gold,45);
            }
        }
        else if (Floor==2)
        {
            // Land both the workbench and the target on short wooden docks.
            // Their visual tops stay below all route and practice inlays.
            for (int32 S : {-1,1})
            {
                const int32 X=RogueRegion::PierOffset(S);
                for (int32 I=0; I<12; ++I)
                    B.Put(X,S*(234+I*58),5.75,2*RogueRegion::PierHalfWidth,56,2.25,I%3 ? Wood : Plank);
                for (int32 Side : {-1,1})
                {
                    B.Put(X+Side*187,S*557,6.4,15,717,2.6,Brass);
                    B.Put(X+Side*187,S*897,28,33,33,51,Iron);
                    B.Put(X+Side*187,S*897,57,39,39,13,Brass);
                }
                B.Put(-127,S*250,215,10,10,81,Brass);
                B.Put(-127,S*250,161,39,42,48,Ice,0,0,.17f);
                for (int32 K : {-1,1}) B.Put(-127,S*250,161+26*K,49,51,13,Dark);
            }
        }
        else
        {
            for (int32 S : {-1,1})
            {
                B.Put(96,S*192,360,61,63,141,Iron);
                for (int32 K=0; K<3; ++K)
                    B.Put(96,S*192,349+K*37,69,71,16,K%2 ? Heat : Brass);
                B.Put(96,S*192,431,79,80,19,Dark);
                B.Put(96,S*192,443,53,54,7,Coal);
                B.Put(-143,S*129,246,19,30,42,Iron);
                B.Put(-156,S*129,243,14,17,17,Gold,45);
            }
        }
    }
}

void RogueRegionArt::ServiceProps(const FRogueliteRoom& Site,int32 Floor,bool bGunner,TArray<FBlock>& Parts)
{
    using namespace Services;
    const FVector Origin=RogueRegion::ServicePoint(Site);
    if (Site.Type==ERogueliteRoomType::Shop)
    {
        Outpost({Parts,Origin+FVector(RogueRegion::ServiceArtOffset,0,0)},Floor);
        return;
    }
    if (Site.Type!=ERogueliteRoomType::Event) return;
    const FBrush B{Parts,Origin};
    switch (Site.EventId)
    {
    case 0: Rack(B,bGunner); break;
    case 1: Bridge(Site,Parts); break;
    case 2:
        for (int32 S : {-1,1})
        {
            const FBrush Flag{Parts,Site.Center+FVector(889,S*126,0)};
            Flag.Put(0,0,232,48,53,23,Gold);
            Flag.Put(0,S*58,179,16,92,74,Sea);
            Flag.Put(-11,S*58,180,9,32,32,Silver,45);
            Flag.Put(-16,S*58,180,5,15,15,Gold,45);
            Flag.Put(0,0,265,33,33,33,Ice,45,0,.18f);
        }
        break;
    case 3: Sluices(B); break;
    case 4: Winch(B); break;
    case 5: SeaChart({Parts,Origin+FVector(244,0,0)}); break;
    case 6: Forge({Parts,Origin+FVector(236,0,0)}); break;
    case 7:
        for (int32 I=0; I<4; ++I)
        {
            const FRotator Rot(0,I*90,0);
            Valves({Parts,Site.Center+Rot.RotateVector(FVector(-1260,-450,88)),Rot});
        }
        break;
    case 8:
        for (int32 S : {-1,1})
        {
            B.Put(40+S*47,-209,87,17,103,144,Iron);
            B.Put(40+S*47,-263,105,24,12,31,Gold);
        }
        B.Put(-34,-209,93,15,37,46,Services::Brass);
        B.Put(-43,-209,89,9,12,19,Dark);
        B.Bar({-9,-196,160},{78,-224,160},12,13,Plank);
        B.Put(79,-224,167,29,61,23,Iron,0,-15);
        B.Put(81,-224,167,33,18,28,Gold,0,-15);
        break;
    default: break;
    }
}

bool RogueRegionArt::StorySite(const TArray<FRogueliteRoom>& Rooms,int32 Floor,int32 RoomId,FStorySite& OutSite)
{
    if (Floor<1 || Floor>3 || !Rooms.IsValidIndex(RoomId)) return false;
    const auto& Room=Rooms[RoomId];
    if (RoomId==7 && Room.Type==ERogueliteRoomType::Shop)
    {
        // The shop faces west even when the generated main road turns.
        OutSite={RogueRegion::ServicePoint(Room)+FVector(0,-415,0),FRotator::ZeroRotator};
        return true;
    }
    const bool Entry=RoomId==0 && Room.Type==ERogueliteRoomType::Start;
    const bool Exit=RoomId==3 && Room.Type==ERogueliteRoomType::Combat;
    if ((!Entry && !Exit) || Room.Neighbors.Num()!=(Entry ? 1 : 2)) return false;
    // Link order encodes the incoming edge first. A gallery can intervene
    // between room 3 and the guardian, even around a ninety-degree corner.
    const int32 Next=Room.Neighbors.Last();
    if (!Rooms.IsValidIndex(Next)) return false;
    const FVector Along=(Rooms[Next].Center-Room.Center).GetSafeNormal2D();
    if (Along.IsNearlyZero()) return false;
    const FVector Side(-Along.Y,Along.X,0);
    const double Edge=FMath::Abs(Along.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
    OutSite={Room.Center+Along*(Entry ? 696. : Edge-174.)-Side*(Entry ? 422. : 470.),Along.Rotation()};
    return true;
}

namespace RogueRegionArt::FieldNotes
{
    using Services::Dark;
    using Services::Iron;
    using Services::Wood;
    using Services::Plank;
    using Services::Brass;
    using Services::Gold;
    using Services::Ice;
    using Services::Coal;
    using Services::Heat;
    const FColor Chalk(248,240,207), Paper(255,251,230), Wax(212,65,42);
    const FColor Slate(94,104,92), Stone(178,174,138), Moss(87,137,69), Leaf(137,165,86);
    const FColor Enamel(54,92,106), Patina(55,131,129), Burnish(251,197,98);

    void CharcoalSketch(const FBrush& B,double Size)
    {
        // The four legs can pass for a work table until the head, tail and
        // little horn are noticed. Three sizes appear on the last tablet.
        auto Smudge=[&](double Y,double Z,double W,double H,double Angle=0.)
        {
            B.Put(0,Y*Size,Z*Size,2.1,W*Size,H*Size,Coal,Angle);
        };
        Smudge(0,2,34,9);
        for (int32 X : {-14,-8,7,14}) Smudge(X,-6,3,12);
        Smudge(-20,6,9,9);
        Smudge(-18,12,4,7,-24);
        Smudge(19,7,4,8,32);
    }

    // A wax seal sits at the actual observation coordinate. Turn the face
    // towards the walkway so it can be read from beside the object as well.
    void Letter(const FBrush& B)
    {
        B.Put(14,0,-65,14,17,128,Wood);
        B.Put(14,0,-116,26,26,19,Brass);
        B.Put(11,0,0,12,87,61,Dark);
        B.Put(5,0,0,6,79,54,Paper,0,0,.24f);
        for (int32 S : {-1,1})
        {
            B.Put(1,20*S,11,3,44,4,FColor(145,117,87),-S*29);
            B.Put(0,6*S,-12,4,7,18,Wax,S*17);
        }
        B.Put(0,0,0,9,18,18,Wax,45,0,.18f);
        B.Put(-5,0,0,3,8,8,Burnish,45,0,.19f);
    }

    // Match the notch, two bronze fasteners and impressed strokes on the
    // fallen plaque to its place in the row at the outer gate.
    void Plaque(const FBrush& B,int32 Mark,bool Fresh=false)
    {
        B.Put(0,0,0,18,64,85,Fresh ? Chalk : Stone);
        B.Put(0,0,45,18,54,11,Fresh ? Chalk : Stone);
        B.Put(-10,0,-32,4,49,5,Fresh ? Burnish : Slate);
        for (int32 S : {-1,1}) B.Put(-10,20*S,34,6,8,8,Fresh ? Burnish : Brass,45);
        if (Fresh) return;
        const FColor Stroke(52,66,65);
        if (Mark==0)
        {
            // The central name 陆桥 is engraved vertically above the sheep.
            auto Line=[&](double Y,double Z,double Length,double Angle=0.)
            {
                B.Put(-10,Y,Z,4,Length,2.45,Stroke,Angle);
            };
            Line(-12,13,21,90); Line(-8,22,10);
            Line(-6,18,9,-35); Line(-6,11,9,35); Line(-7,7,7);
            Line(6,18,14); Line(6,13,19); Line(6,13,23,90);
            Line(6,4,16); Line(-1,7,8,90); Line(13,7,8,90);
            Line(-10,-13,22,90); Line(-10,-8,12);
            Line(-13,-13,10,-56); Line(-7,-13,8,54);
            Line(6,-4,13,-10); Line(6,-9,17);
            Line(2,-11,12,-43); Line(10,-12,12,43);
            Line(2,-20,10,-76); Line(10,-20,11,90);
        }
        else if (Mark==1)
        {
            B.Put(-10,0,23,5,6,7,Stroke,19);
            B.Put(-10,0,16,5,45,5,Stroke);
            for (int32 S : {-1,1}) B.Put(-10,20*S,11,5,5,12,Stroke);
            B.Put(-10,0,1,5,41,5,Stroke);
            B.Put(-10,3,-10,5,6,22,Stroke);
            B.Put(-10,-1,-20,5,14,5,Stroke);
        }
        else
        {
            for (int32 S : {-1,1})
            {
                B.Put(-10,11*S,1,5,6,43,Stroke);
                B.Put(-10,0,10*S,5,45,6,Stroke);
            }
        }
    }

    void NameStones(const FBrush& B,int32 RoomId)
    {
        if (RoomId==0)
        {
            B.Put(14,0,24,124,267,48,Slate);
            B.Put(16,0,57,109,251,22,Stone);
            B.Put(32,0,112,44,245,96,Slate);
            B.Put(35,0,170,78,259,24,Stone);
            for (int32 J=-1; J<=1; ++J)
            {
                const FVector Base=B.Origin+B.Turn.RotateVector(FVector(0,J*80,110));
                Plaque({B.Parts,Base,B.Turn},J<0 ? 1 : J==0 ? 0 : 2);
                B.Put(16,J*79-9,186,63,64,13,J ? Moss : Leaf);
            }
            for (int32 I=0;I<4;++I) B.Put(-38,-93+I*29,62+6*(I%2),25,29,16+9*(I%2),I%2 ? Moss : Leaf,19*I);
            B.Put(-49,-15,26,7,101,37,Stone);
            CharcoalSketch({B.Parts,B.Origin+B.Turn.RotateVector({-53.,-15.,26.}),B.Turn},1.14);
        }
        else if (RoomId==7)
        {
            // Narrow copy desk. The loose slate tilts against the back rail,
            // half covered by moss. A rubbed sheet and charcoal lie below it.
            for (int32 X : {-53,53}) for (int32 Y : {-65,65})
                B.Put(X,Y,43,20,20,86,Wood);
            B.Put(0,0,73,143,153,16,Wood);
            B.Put(0,0,87,154,178,13,Plank);
            // The rear of the tablet has its own sketch. Leave a window
            // between the two supports so it can be read from the far side.
            for (int32 S : {-1,1}) B.Put(47,-32+S*28,126,17,9,65,Slate);
            B.Put(51,-32,105,19,84,18,Slate);
            const FVector Loose=B.Origin+B.Turn.RotateVector(FVector(29,-32,140));
            Plaque({B.Parts,Loose,B.Turn},1);
            CharcoalSketch({B.Parts,Loose+FVector(9.8,0,0),FRotator(0,180,0)},.72);
            for (int32 I=0; I<4; ++I)
                B.Put(11,-60+I*17,107+I%2*9,28,19,24+I%2*15,I%2 ? Leaf : Moss,-14+I*13);
            B.Put(4,39,96,76,47,5,Chalk,0,-7,.06f);
            for (int32 I=0;I<4;++I) B.Put(21-I*12,36+I*2,99,5,26-(I%2)*11,2,Slate,0,-7);
            B.Put(-43,26,99,9,84,9,Coal,0,16);
            B.Put(-54,65,99,14,21,14,Brass,0,16);
            B.Put(-71,-36,73,7,57,31,Chalk);
            CharcoalSketch({B.Parts,B.Origin+B.Turn.RotateVector({-75.,-36.,73.}),B.Turn},.72);
        }
        else
        {
            B.Put(19,0,26,121,223,51,Slate);
            B.Put(19,0,55,116,234,18,Stone);
            for (int32 S : {-1,1})
            {
                B.Put(18,90*S,125,37,34,151,Wood);
                B.Put(18,90*S,91,43,39,18,Brass);
                B.Bar({16.,S*41.,201.},{-3.,S*20.,166.},6,6,Brass);
            }
            B.Put(17,0,204,47,234,24,Plank);
            B.Put(12,0,214,50,248,12,Moss);
            Plaque({B.Parts,B.Origin+B.Turn.RotateVector(FVector(0,0,132)),B.Turn},0,true);
            for (int32 I=0; I<3; ++I)
            {
                const FVector Back=B.Origin+B.Turn.RotateVector(FVector(9.8,I==1 ? 10 : -6,111+22*I));
                CharcoalSketch({B.Parts,Back,FRotator(0,B.Turn.Yaw+180.,0)},.76-I*.1);
            }
            // Spare chisel and the pale offcuts from the repaired stone.
            B.Put(-32,-73,74,28,41,22,Chalk,0,18);
            B.Put(-24,-28,75,18,24,24,Stone,0,-22);
            B.Put(-42,15,69,9,69,10,Iron,0,16);
        }
    }

    void EmptySkiff(const FBrush& B)
    {
        // Exposed sand under the keel, empty thwarts and the oar left
        // against the near gunwale. Keep a clear strip along the boardwalk.
        B.Put(10,-7,4,142,271,7,FColor(150,135,101),0,8);
        B.Put(2,-15,13,85,218,15,Wood);
        for (int32 I=-2;I<=2;++I) B.Put(1,I*39,26,101,37,16,I%2 ? Plank : Wood);
        for (int32 S : {-1,1})
        {
            const int32 Lip=S<0 ? 66 : 84;
            B.Put(S*56,0,(Lip+18)*.5,18,174,Lip-17,Patina);
            B.Put(S*61,0,Lip,19,180,12,Chalk);
            B.Put(S*61,0,43,15,172,8,Brass);
            B.Put(S*49,0,21,16,191,17,Enamel);
            B.Put(0,S*52,64,111,22,11,Plank);
            // Taper the bow into the higher, uncovered corner. The lower
            // gunwale faces an approaching player and leaves both cuffs in view.
            B.Put(S*39,102,53,21,55,64,Enamel,0,S*42);
            B.Put(S*39,102,87,23,56,11,Chalk,0,S*42);
            B.Put(S*37,-111,53,20,74,63,Enamel,0,-S*34);
            B.Put(S*16,-141,63,21,42,69,Patina,0,-S*33);
            B.Bar({S*61.,-84.,double(Lip)},{S*5.,-155.,107.},17,14,Chalk);
            B.Bar({S*57.,-85.,24.},{S*6.,-144.,39.},17,18,Wood);
        }
        B.Put(0,122,65,54,19,72,Patina);
        B.Put(0,123,103,61,20,12,Brass);
        B.Put(0,-153,84,20,19,111,Wood);
        B.Put(0,-153,139,24,26,14,Brass);
        B.Bar({-80.,-132.,26.},{46.,-46.,111.},10,11,Plank);
        B.Put(-85,-139,24,27,47,15,Plank,0,-34);
        B.Put(-80,-130,33,28,9,8,Chalk,0,-34);
        B.Bar({0.,-153.,127.},{-54.,-118.,87.},8,8,Stone);
        B.Bar({-54.,-118.,87.},{-76.,-93.,64.},8,8,Stone);
        B.Put(-56,-117,88,29,18,16,Stone,34);
        B.Put(-58,-115,93,18,27,11,Chalk,-22);
        // A child's pair of oilskin boots remains between the empty seats.
        for (int32 S : {-1,1})
        {
            const int32 Y=S*18-9;
            B.Put(-8,Y,71,22,23,59,Gold,0,0,.08f);
            B.Put(-16,Y,47,36,24,16,Burnish);
            B.Put(-16,Y,38,36,24,7,Dark);
            B.Put(-8,Y,100,27,28,10,Burnish,0,0,.17f);
            B.Put(-8,Y,105,17,17,4,Coal);
        }
        // The wet prints continue onto the landing, even when a rotated
        // entrance runs parallel to the water instead of across it.
        for (int32 I=0;I<5;++I)
            B.Put(-97-I*36,-28,6,34,132,7,I%2 ? Wood : Plank);
        for (int32 I=0;I<4;++I)
        {
            B.Put(-108-I*40,-66+I*14+I%2*20,10.4,22,14,2,Dark,0,-18);
            B.Put(-92-I*40,-71+I*14+I%2*20,10.4,7,13,2,Dark,0,-18);
        }
    }

    void WaterGauge(const FBrush& B)
    {
        // A closed valve and three high-water lines. The fixed hand wheel
        // sits in front of the taller, turning water mill on the dock.
        B.Put(13,0,99,132,159,15,Dark);
        B.Put(46,-14,169,28,107,129,Enamel);
        B.Put(18,-14,165,54,73,82,Iron);
        B.Put(-8,-14,165,61,43,43,Brass);
        for (int32 S : {-1,1})
        {
            B.Put(32,-14+S*48,157,23,15,128,Brass);
            B.Put(12,-14+S*41,134,21,18,56,Patina);
        }
        B.Arch(-45,-14,166,47,12,12,Wax,18,13);
        B.Put(-46,-14,166,22,19,19,Gold,45);
        for (int32 I=0; I<3; ++I) B.Put(-44,-14,166,12,89,7,Brass,I*60);
        B.Put(29,62,175,28,44,145,Dark);
        B.Put(12,62,175,9,36,146,Stone);
        for (int32 I=0;I<9;++I)
        {
            const bool Long=I%3==1;
            B.Put(5,62-(Long ? 0 : 8),118+I*14,8,Long ? 42 : 17,Long ? 8 : 4,Long ? Ice : Dark,0,0,Long ? .15f : 0.f);
        }
        B.Put(26,62,253,33,52,13,Brass);
        B.Put(46,-14,234,35,109,12,Chalk);
        B.Put(-78,-22,47,7,99,30,Chalk);
        for (int32 K=0;K<3;++K) B.Put(-83,-59+K*16,47,4,9,9,Enamel);
        B.Put(-83,2,47,4,29,9,Enamel);
    }

    void FusionPanel(const FBrush& B)
    {
        // The two working benches still offer circuit fusion. Connect the
        // two coloured sockets to a single result on the front apron.
        B.Put(-79,57,44,11,43,65,Dark);
        B.Put(-86,57,39,5,4,18,Brass);
        for (int32 S : {-1,1})
        {
            B.Put(-86,57+S*6,51,5,5,19,S<0 ? Gold : Ice,-S*38);
            B.Put(-88,57+S*10,62,7,13,13,S<0 ? Gold : Ice,45,0,.17f);
        }
        B.Put(-87,57,27,8,18,18,Burnish,45,0,.16f);
        B.Put(-92,57,27,5,9,9,Chalk,45,0,.29f);
    }

    void SignalLamp(const FBrush& B,TArray<FBlock>& Lens)
    {
        B.Put(28,0,19,97,202,39,Dark);
        B.Put(28,0,41,104,213,13,Brass);
        B.Put(42,-74,138,32,32,188,Wood);
        B.Put(42,-19,226,38,158,26,Plank);
        B.Bar({42.,-74.,155.},{42.,-27.,222.},16,16,Wood);
        // The screen-space silhouette of the flashing glass must clear
        // the wax seal, including at an oblique approach to the gate.
        const FBrush Lamp{B.Parts,B.Origin+B.Turn.RotateVector(FVector(34,-8,133)),B.Turn};
        Lamp.Put(0,0,62,10,10,43,Brass);
        Lamp.Put(0,0,49,72,72,14,Dark);
        Lamp.Put(0,0,39,84,84,10,Brass);
        Lamp.Put(0,0,-43,78,78,16,Dark);
        Lamp.Put(0,0,-37,81,81,8,Brass);
        for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            Lamp.Put(33*X,33*Y,0,9,9,75,Enamel);
        const FBrush Glass{Lens,Lamp.Origin,B.Turn};
        Glass.Put(0,0,0,62,62,70,Burnish,0,0,.36f);
        // Three studs and a bar stay readable even with reduced flashing.
        B.Put(-15,0,54,28,213,42,Enamel);
        for (int32 K=0; K<3; ++K) B.Put(-31,-78+K*37,54,10,21,19,Ice,0,0,.27f);
        B.Put(-31,57,54,10,69,19,Ice,0,0,.27f);
        B.Put(42,-74,147,43,43,19,Brass);
        B.Put(42,-74,85,46,45,14,Brass);
        B.Put(-71,-39,6,116,158,8,FColor(136,108,76));
        for (int32 I=0;I<2;++I)
        {
            const int32 Y=I*68-88;
            B.Put(-87+I*28,Y,11,26,16,3,Coal);
            B.Put(-107+I*28,Y,11,9,15,3,Coal);
            B.Put(-88+I*25,Y+32,11,15,18,3,Dark);
            for (int32 K=-1;K<=1;++K) B.Put(-73+I*25-K*K*4,Y+32+K*10,11,7,7,3,Dark);
        }
    }

    // Reuse the flanged halves, alignment holes and centre pin across the
    // failed joint, the casting tray, and the completed fitting for the camp.
    void Clasp(const FBrush& B,int32 Stage)
    {
        const int32 Gap=Stage==2 ? 0 : 14;
        const FColor Metal=Stage==0 ? FColor(194,117,64) : Stage==1 ? Heat : Burnish;
        for (int32 S : {-1,1})
        {
            if (Stage==0 && S>0) continue;
            const int32 Z=(Stage==0 ? S*12 : 0);
            const int32 Wing=S*(48+Gap);
            B.Put(0,Wing,Z,17,19,78,Metal,0,0,Stage==1 ? .13f : 0.f);
            B.Put(0,Wing+S*11,Z,21,11,43,Stage==0 ? Iron : Brass);
            B.Put(-11,Wing,Z,7,13,13,Coal,45);
            for (int32 Edge : {-1,1})
            {
                B.Put(0,S*(24+Gap),Z+Edge*37,18,57,17,Metal,0,0,Stage==1 ? .13f : 0.f);
                B.Put(0,S*(47+Gap),Z+Edge*33,20,18,18,Metal,45);
                B.Put(-10,S*(39+Gap),Z+Edge*37,7,10,10,Iron,45);
                if (Stage!=2) B.Put(-9,S*(Gap+2),Z+Edge*37,5,12,15,Burnish,0,0,.18f);
            }
        }
        if (Stage==2)
        {
            B.Put(-2,0,0,22,16,102,Gold);
            B.Put(-14,0,0,8,26,26,Brass,45);
            B.Put(-19,0,0,4,13,13,Chalk,45,0,.24f);
        }
    }

    void Bell(const FBrush& B)
    {
        B.Put(0,0,16,15,15,13,Brass,45);
        B.Put(0,0,2,24,27,23,Burnish,0,0,.15f);
        B.Put(0,0,-10,31,35,9,Brass);
        B.Put(0,0,-17,11,11,11,Gold,45);
        B.Put(-13,-6,5,4,6,10,Chalk);
    }

    void Destination(const FBrush& B)
    {
        // Stencil the same four characters as the waybill, 回响营地.
        // Use broad joined strokes so the ink survives at shoulder distance.
        B.Put(-37,12,46,9,129,35,Chalk);
        auto Ink=[&](int32 Index,double X,double Z,double W,double H,double Angle=0.)
        {
            B.Put(-43,12+(Index-1.5)*30+X,46+Z,4,W,H,Enamel,Angle);
        };
        auto Box=[&](int32 Index,double X,double Z,double W,double H)
        {
            for (int32 S : {-1,1})
            {
                Ink(Index,X+S*W*.5,Z,2.25,H);
                Ink(Index,X,Z+S*H*.5,W+2.25,2.25);
            }
        };
        Box(0,0,0,21,22); Box(0,0,0,10,10);
        Box(1,-8,0,5,13);
        Ink(1,2,10,7,2.5,-47); Ink(1,4,7,15,2.5);
        Ink(1,-2.5,-2,2.4,19); Ink(1,11,-2,2.4,19);
        Ink(1,9,-10,5,2.5); Box(1,4,-1,6,8);
        Ink(2,0,10,24,2.2); Ink(2,0,5,23,2.2);
        for (int32 S : {-1,1})
        {
            Ink(2,5*S,10,2.5,6);
            Ink(2,10*S,3.4,2.5,4.6);
        }
        Box(2,0,0,11,4.6); Box(2,0,-8.3,16,5);
        Ink(3,-8,1,2.6,21); Ink(3,-8,3,8,2.6);
        Ink(3,-8,-8,9,2.6,-21); Ink(3,4,3,16,2.6,-20);
        Ink(3,-1,-1,2.5,19); Ink(3,4,4,2.5,17);
        Ink(3,10,2,2.5,10); Ink(3,9,-2,4,2.4);
        Ink(3,5,-10,13,2.5); Ink(3,11,-8,2.5,6);
    }

    void BridgeFitting(const FBrush& B,int32 RoomId)
    {
        auto Face=[&](FVector Local)
        {
            return FBrush{B.Parts,B.Origin+B.Turn.RotateVector(Local),B.Turn};
        };
        if (RoomId==0)
        {
            for (int32 S : {-1,1})
            {
                B.Put(23,S*77,19,115,103,38,Iron);
                B.Put(23,S*77,39,123,103,13,Brass);
                B.Put(36,S*70,86+12*S,53,111,91+24*S,Coal);
                B.Put(31,S*89,135+24*S,66,67,17,Iron);
                B.Put(3,S*97,82,16,22,74,Wood);
                B.Put(-9,S*97,92,12,14,14,Brass,45);
                for (int32 K=0;K<3;++K)
                    B.Put(29,S*(21+K*12),116+S*19+K*7,23,15,33,Wood,S*17);
            }
            Clasp(Face({-2,-16,111}),0);
            B.Put(-32,-16,9,39,28,17,Iron,0,19);
            B.Put(-56,-39,14,26,23,23,Brass,0,-24);
            for (int32 I=0;I<3;++I) B.Put(37,0,9+I*28,92,19,14,Iron);
            B.Bar({-13.,-29.,136.},{-33.,-13.,117.},8,8,Wax);
            B.Bar({-33.,-13.,117.},{-45.,4.,88.},8,8,Wax);
            Bell(Face({-45,4,69}));
        }
        else if (RoomId==7)
        {
            B.Put(8,0,100,138,168,21,Iron);
            B.Put(17,0,158,34,159,124,Coal);
            for (int32 S : {-1,1})
            {
                B.Put(9,S*81,159,36,11,134,Brass);
                B.Put(9,0,159+S*61,35,169,13,Iron);
                B.Bar({24.,S*64.,210.},{62.,S*64.,102.},13,13,Iron);
                B.Put(-42,S*60,112,32,32,9,Dark);
                B.Put(-42,S*60,118,14,14,6,Gold,45);
            }
            Clasp(Face({-9,0,159}),1);
            B.Put(-1,0,159,6,8,93,Iron);
            B.Put(-46,-4,113,47,75,5,Enamel);
            for (int32 S : {-1,1})
            {
                B.Put(-46,-4+26*S,116,29,4,3,Chalk);
                B.Put(-46+S*13,-4,116,4,56,3,Chalk);
                B.Put(-46,-4+25*S,118,7,7,3,Gold,0,45);
            }
            B.Put(-77,-12,49,5,91,46,Enamel);
            B.Put(-81,-34,48,5,26,5,Chalk);
            B.Put(-81,-34,60,5,26,5,Chalk);
            B.Put(-81,-47,54,5,5,16,Chalk);
            B.Put(-81,7,54,5,20,20,Gold,45);
            B.Put(-84,7,54,5,10,10,Enamel,45);
        }
        else
        {
            // Freight case on a runner trolley. The finished pin is clipped
            // through the centre of both halves, above the return label.
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            {
                B.Put(29+X*38,Y*86,27,23,42,42,Coal,45);
                B.Put(29+X*51,Y*86,27,8,19,19,Brass,45);
            }
            B.Put(27,0,53,124,226,23,Iron);
            B.Put(31,0,108,89,188,92,Wood);
            for (int32 K=0;K<4;++K) B.Put(26,0,79+K*26,89,181,23,K%2 ? Wood : Plank);
            for (int32 S : {-1,1})
            {
                B.Put(28,S*80,119,104,15,112,Dark);
                B.Put(-28,S*80,97,9,14,14,Brass,45);
                B.Put(-28,S*80,146,9,14,14,Brass,45);
            }
            B.Put(26,0,168,103,196,13,Plank);
            Clasp(Face({-27,0,119}),2);
            B.Put(27,0,177,28,195,9,Patina);
            B.Put(27,71,182,46,37,6,Paper,0,9);
            B.Bar({-39.,-48.,119.},{-48.,-69.,113.},7,7,Wax);
            B.Bar({-48.,-69.,113.},{-55.,-51.,103.},7,7,Wax);
            Bell(Face({-55,-51,84}));
            Destination(B);
        }
    }
}

void RogueRegionArt::StoryProps(const FStorySite& Site,int32 Floor,int32 RoomId,TArray<FBlock>& Parts,TArray<FBlock>& Lens)
{
    const FBrush B{Parts,Site.Base,Site.Facing};
    FieldNotes::Letter({Parts,Site.Letter(),FRotator(0,Site.Facing.Yaw-34.,0)});
    if (Floor==1) FieldNotes::NameStones(B,RoomId);
    else if (Floor==3) FieldNotes::BridgeFitting(B,RoomId);
    else if (RoomId==0) FieldNotes::EmptySkiff(B);
    else if (RoomId==7) FieldNotes::WaterGauge(B);
    else FieldNotes::SignalLamp(B,Lens);
    if (RoomId==7 && Floor>=2) FieldNotes::FusionPanel(B);
}

float RogueRegionArt::SignalPulse(float Time)
{
    // A quiet gap separates the four-beat signals. Ease both edges of each
    // pulse and leave a dim pilot flame between them.
    const float Phase=FMath::Fmod(Time,5.8f);
    const float Width=Phase>=2.7f ? 1.62f : .54f;
    const float InBeat=Phase>=2.7f ? Phase-2.7f : FMath::Fmod(Phase,.9f);
    return FMath::SmoothStep(0.f,.16f,FMath::Min(InBeat,Width-InBeat));
}
