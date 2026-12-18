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
                const int32 X=S<0 ? -200 : 228;
                for (int32 I=0; I<12; ++I)
                    B.Put(X,S*(234+I*58),5.75,386,56,2.25,I%3 ? Wood : Plank);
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
        Outpost({Parts,Origin+FVector(204,0,0)},Floor);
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
