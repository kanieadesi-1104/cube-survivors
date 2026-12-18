#include "RogueliteRegionArt.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace RogueRegionArt
{
    namespace
    {
        using R = ERogueliteRoomType;
        const FColor Pine(34,69,57), Leaf(63,106,68), Bud(116,146,78), Cedar(88,65,46);
        const FColor Slate(74,86,81), Ashlar(116,121,100), Lime(162,160,122), Ocher(168,107,55);
        const FColor Deep(27,61,80), Blue(47,91,112), Verdigris(57,132,137), Ivory(199,192,150);
        const FColor Brass(187,141,74), Beam(97,75,64), Sail(169,87,64), Wick(238,188,93);
        const FColor Coal(47,46,53), Steel(88,79,77), Rust(144,72,51), Alloy(179,109,62), Melt(229,130,61);

        void RuinFloor(const FBrush& B, const FRogueliteRoom& Site, double W,double H,FRandomStream& Noise)
        {
            // One unbroken earthen floor. Short, irregular remnants of paving
            // fade out before the wall, leaving no dark seam across the room.
            B.Put(0,0,.05,W*2,H*2,1.55,FColor(81,95,74));
            const FColor Flag[] = {FColor(88,102,77),FColor(83,100,72),FColor(91,103,81),
                FColor(77,92,73),FColor(92,99,78),FColor(77,96,70)};
            const int32 Columns=FMath::Max(2,FMath::FloorToInt32(W/432.));
            const int32 Rows=FMath::Max(2,FMath::FloorToInt32(H/406.));
            for (int32 I=-Columns;I<Columns;++I) for (int32 J=-Rows;J<Rows;++J)
            {
                const double X=(I+.5)*W/Columns+Noise.FRandRange(-46,46);
                const double Y=(J+.5)*H/Rows+Noise.FRandRange(-44,44);
                const int32 Pick=Noise.RandRange(0,5);
                const int32 Hand=Noise.RandRange(0,1) ? 1 : -1;
                const double Span=Noise.FRandRange(161,269);
                const double Rise=Noise.FRandRange(91,174);
                const FColor Tint=Flag[Pick];
                B.Put(X,Y,1.02,Span,Rise,.58,Tint);
                B.Put(X-Span*.18,Y+Hand*Rise*.63,1.04,Span*.64,Rise*.26,.53,Tint);
                B.Put(X+Span*.46,Y-Hand*Rise*.21,1.27,Span*.31,Rise*.59,.6,Flag[(Pick+1)%6]);
                if (Pick%2)
                {
                    // The chips cut short joints back into the old stone.
                    B.Put(X-Span*.29,Y-Hand*Rise*.17,1.54,13,Rise*.57,.39,FColor(72,87,68));
                    B.Put(X-Span*.34,Y+Hand*Rise*.08,1.56,Span*.14,12,.42,FColor(73,89,67));
                }
                else
                {
                    B.Put(X+Span*.37,Y+Hand*(Rise*.55+25),1.35,53,31,.5,FColor(74,94,65),0,Hand*13);
                    B.Put(X+Span*.54,Y+Hand*(Rise*.55+6),1.75,19,15,.61,FColor(99,108,78),0,Hand*13);
                }
            }

            // A worn compass at each junction completes the spokes coming
            // from the gates. Muted stone is distinct from reward and attack
            // rings. Nothing here rises into the character's feet.
            const double Radius=FMath::Min(211.,FMath::Min(W,H)*.153);
            for (int32 I=0;I<16;++I)
            {
                const double Angle=22.5*I;
                const FVector N=FRotator(0,Angle,0).Vector();
                if (I%4)
                    B.Put(N.X*Radius,N.Y*Radius,2.2,33,Radius*.35,.7,
                        I%2 ? FColor(101,110,88) : FColor(107,111,87),0,Angle);
                else
                    B.Put(N.X*(Radius-51),N.Y*(Radius-51),2.28,51,51,.7,FColor(115,114,87),0,Angle+45);
            }
            // A worn four-leaf relief joins the paths at the hub. Keep the
            // stone in the same tonal range as the rest of the pavement.
            for (int32 I=0;I<4;++I)
            {
                const FRotator Turn(0,90.*I,0);
                const FVector Foot=Turn.RotateVector(FVector(24,9,0));
                const FVector Tip=Turn.RotateVector(FVector(83,55,0));
                const FVector Chip=Turn.RotateVector(FVector(88,23,0));
                B.Put(Tip.X,Tip.Y,2.16,65,44,.66,FColor(97,106,80),0,Turn.Yaw+32);
                B.Put(Chip.X,Chip.Y,2.24,25,17,.65,FColor(111,116,84),0,Turn.Yaw+35);
                B.Bar(Foot+FVector(0,0,2.58),Tip+FVector(0,0,2.58),10,.57,FColor(82,94,68));
            }
            B.Put(0,0,2.37,39,39,.76,FColor(104,110,79),0,45);

            // Follow real pillar foundations, including the low stumps and
            // roots in the chase room. Taper each root into a split, avoiding
            // elevated parts on the playable floor and the telegraph layer.
            auto Roots = [&](FVector Base, double RadiusX, double RadiusY)
            {
                const double Heading = (-Base).Rotation().Yaw;
                for (int32 Fork : {-1,1})
                {
                    const FVector Axis=FRotator(0,Heading+Fork*51,0).Vector();
                    const FVector Cross(-Axis.Y*Fork,Axis.X*Fork,0);
                    const FVector Foot = Base+FVector(Axis.X*RadiusX,Axis.Y*RadiusY,0);
                    const double Length=Noise.FRandRange(195,287);
                    const FVector Knot=Foot+Axis*(Length*.57)-Cross*26;
                    const FVector End=Foot+Axis*Length+Cross*32;
                    B.Put(Foot.X,Foot.Y,1.69,149,128,.59,FColor(67,88,62),0,Heading);
                    B.Put(Knot.X,Knot.Y,1.79,112,94,.66,FColor(72,91,63),0,Heading+18);
                    B.Bar(Foot+FVector(0,0,2.18),Knot+FVector(0,0,2.18),36,.57,FColor(80,72,56));
                    B.Bar(Knot+FVector(0,0,2.41),End+FVector(0,0,2.41),19,.53,FColor(91,82,61));
                    B.Bar(Knot+FVector(0,0,2.51),Knot+Axis*44-Cross*86+FVector(0,0,2.51),12,.62,FColor(79,77,55));
                    B.Put(Knot.X+Cross.X*48,Knot.Y+Cross.Y*48,2.34,29,24,.57,FColor(112,123,75),0,Heading);
                }
            };
            for (const auto& Shape : RogueRegion::Features(1,Site))
                if (Shape.Type==RogueRegion::EFeature::Pillar || Shape.Type==RogueRegion::EFeature::Root)
                    Roots(Shape.Base,.43*Shape.Size.X,.43*Shape.Size.Y);
            if (Site.Type==R::Start)
            {
                // The real start gate can face any of the four directions.
                for (int32 S : {-1,1}) Roots(FVector(1110,S*530,0),96,96);
            }
        }

        // Keep the short panel joints on the paved harbour and furnace floors.
        void Bed(const FBrush& B,const FRogueliteRoom& Site,int32 Floor,FRandomStream& Noise)
        {
            const double W = Site.HalfExtent.X-24, H = Site.HalfExtent.Y-24;
            if (Floor==1) { RuinFloor(B,Site,W,H,Noise); return; }
            const FColor BedColor[] = {FColor(56,78,88),FColor(52,49,55)};
            const FColor Tiles[][5] = {
                {{73,95,104},{75,98,104},{77,97,108},{69,92,101},{74,96,102}},
                {{75,68,64},{73,68,68},{72,65,63},{69,65,66},{73,66,62}}
            };
            B.Put(0,0,-.6,W*2,H*2,2,BedColor[Floor-2]);
            const double Seam = Floor==2 ? 4 : 6;
            const int32 Rows=FMath::Max(5,FMath::RoundToInt(H/168.));
            const double Rise=2*H/Rows;
            for (int32 Row=0;Row<Rows;++Row)
            {
                const double Y = (Row+.5)*Rise-H;
                double Start = -W;
                while (Start < W-5)
                {
                    double Length = Floor==2 ? 522 : 398;
                    if (Start == -W && Row%2) Length *= .5;
                    if (W-Start-Length < 150) Length = W-Start;
                    const double X = Start+Length*.5;
                    Start += Length;
                    const bool Outer = FMath::Abs(Y)>H*.74 || FMath::Abs(X)>W*.74;
                    const int32 Pick = Noise.RandRange(0,4);
                    const FColor Pigment=Tiles[Floor-2][Pick];
                    B.Put(X,Y,.7,Length-Seam,Rise-Seam,1.,Pigment);
                    if (Floor==3)
                    {
                        const double Corner=X-Length*.5+22;
                        for (int32 Side : {-1,1})
                            B.Put(Corner,Y+Side*(Rise*.5-21),1.65,14,14,.9,FColor(105,86,65),0,45);
                        if (Outer && Pick < 2)
                            for (int32 K=-2;K<=2;++K)
                                B.Put(X+K*22,Y+Rise*.24,1.7,9,74,.9,Coal);
                        if (Pick==3 && Length>274)
                        {
                            // Wheel scuffs and the occasional double rivet
                            // interrupt a run of identical metal plates.
                            B.Put(Corner+22,Y+Rise*.5-21,1.68,13,13,.92,FColor(105,86,65),0,45);
                            B.Put(X-23,Y-54,1.51,131,12,.55,FColor(79,73,69),0,-14);
                            B.Put(X-51,Y-67,1.59,79,6,.53,FColor(89,77,70),0,-14);
                        }
                    }
                }
            }
        }

        // Shadows in the vegetation are hand-coloured instead of depending on
        // small, flickering dynamic shadows at the player's feet.
        void Bank(const FBrush& B,const FBrush& Chips,double Reach,int32 Sign,FRandomStream& Noise)
        {
            const double Y=Sign*Reach*Noise.FRandRange(.52f,.86f);
            const double X=-Noise.FRandRange(96,171);
            B.Put(X,Y,2.45,227,288,1.3,FColor(63,86,62));
            B.Put(X-74,Y-Sign*47,3.05,152,176,1.4,FColor(70,95,60));
            for (int32 J=0;J<6;++J)
            {
                const double U=X+Noise.FRandRange(-82,41), V=Y+Noise.FRandRange(-115,115);
                const double Size=Noise.FRandRange(19,47);
                B.Put(U,V,Size*.35,Size*1.3,Size,Size*.72,J%2 ? Pine : FColor(56,84,64),0,14*J);
                B.Put(U-2,V,Size*.755,Size,Size*.72,Size*.18,J%2 ? Leaf : FColor(92,112,72),0,14*J);
            }
            for (int32 I=0;I<10;++I)
            {
                const double U=X-Noise.FRandRange(55,206), V=Y+Noise.FRandRange(-114,118);
                Chips.Put(U,V,3.4,Noise.FRandRange(14,33),Noise.FRandRange(7,18),1.9,
                    I%3 ? FColor(70,89,59) : FColor(127,122,65),0,49*I);
            }
        }

        void Tree(const FBrush& B,double Y,double Foot,double Scale,int32 Hand)
        {
            const FVector Stem(65,Y,Foot), Fork(47,Y+50*Scale*Hand,Foot+327*Scale);
            B.Bar(Stem,Fork,119*Scale,135*Scale,Cedar);
            for (int32 S : {-1,1})
            {
                const FVector Tip=Fork+FVector(-21,S*241,S==Hand ? 213 : 81)*Scale;
                B.Bar(Fork-FVector(0,0,80*Scale),Tip,68*Scale,62*Scale,Cedar);
                B.Put(Tip.X,Tip.Y,Tip.Z,252*Scale,431*Scale,169*Scale,Pine);
                B.Put(Tip.X-31,Tip.Y+S*41,Tip.Z+79*Scale,227*Scale,357*Scale,97*Scale,Leaf);
                B.Put(Tip.X-14,Tip.Y+S*82,Tip.Z+143*Scale,171*Scale,209*Scale,49*Scale,Bud);
                for (int32 I=0;I<3;++I)
                {
                    const double Reach = (95+((I+S+2)*37)%113)*Scale;
                    B.Put(Tip.X-124*Scale,Tip.Y+S*(136-I*35)*Scale,Tip.Z-Reach*.5,
                        29*Scale,33*Scale,Reach,I==1 ? Leaf : FColor(48,85,57));
                }
            }
        }

        void Pillar(const FBrush& B,double Y,double Top,double Width,int32 Side)
        {
            B.Put(75,Y,Top*.5,157,Width,Top,Slate);
            for (int32 I=0;I<4;++I)
            {
                const double X=-5-(I%2)*8;
                B.Put(X,Y,Top-65-I*131,73,Width-9,124,I%3 ? Ashlar : FColor(99,114,100));
                B.Put(X-41,Y+Side*Width*.27,Top-65-I*131,16,31,124,Slate);
            }
            B.Put(39,Y,Top,193,Width+71,43,Lime);
            B.Put(39,Y+Side*11,Top+36,197,Width+56,38,Leaf);
            B.Put(-52,Y,Top-184,14,75,75,Ocher,45);
            for (int32 K=0;K<4;++K)
            {
                const double Length=90+(K*83)%153;
                B.Put(-62,Y-Side*(Width*.36-22*K),Top+46-Length*.5,23,22,Length,K%2 ? Leaf : Pine);
            }
        }

        void BrokenGate(const FBrush& B,double Spread,int32 Extra)
        {
            // Two offset halves of a fallen lintel, with an empty keystone
            // between them and a vine extending below the intact right edge.
            for (int32 Side : {-1,1})
            {
                const double Height=787+Side*102+Extra;
                Pillar(B,Side*Spread,Height,246,Side);
                const FVector End(57,Side*(Spread*.38),Height+43+Side*126);
                B.Bar(FVector(57,Side*Spread,Height+96),End,169,137,Ashlar);
                B.Put(7,End.Y,End.Z,151,96,155,Slate,Side*12);
                B.Put(-16,End.Y-42*Side,End.Z+31,105,58,76,Lime,Side*12);
                for (int32 K=0;K<3;++K)
                    B.Put(-58,Side*(Spread-98*K),Height+167+Side*K*21,67,105,38,Leaf,Side*8);
            }
        }

        void Ruins(const FBrush& B,int32 Scene,double Span)
        {
            const double A=FMath::Clamp(Span*.48,498.,882.);
            switch (Scene)
            {
            case 0: case 10:
                BrokenGate(B,A,Scene==0 ? 0 : 171);
                Tree(B,-A-237,386,.82,-1);
                if (Scene==0)
                {
                    // The giant's remaining arm is part of the broken left
                    // pier. Only the brass-bound head reaches into the sky
                    // over the trail. Leave the right half of the breach open.
                    const double Grip=-A*.56, Crown=Grip+142;
                    B.Put(-44,-A,483,212,288,259,Slate);
                    B.Put(-75,-A,593,225,301,54,Ashlar);
                    B.Put(-74,-A,628,207,284,34,Leaf);
                    B.Bar({-21,-A,502},{-21,Grip-101,632},206,161,Slate);
                    B.Bar({-84,-A+16,546},{-84,Grip-107,669},118,87,Ashlar);
                    B.Bar({-116,-A+27,458},{-116,Grip-97,559},99,88,Slate);
                    B.Put(-36,Grip-114,638,221,72,221,Brass,19);
                    B.Bar({-64,Grip-52,466},{-64,Crown,1110},87,79,Cedar);
                    B.Put(-49,Grip,677,201,189,198,Ashlar);
                    for (int32 Finger=-1;Finger<=1;++Finger)
                        B.Put(-144,Grip,676+Finger*59,48,191-15*Finger,50,Finger ? Ashlar : Lime);
                    B.Put(-137,Grip+82,719,71,58,125,Lime,-21);
                    B.Put(-64,Crown-53,888,126,123,56,Brass,17);
                    B.Put(-64,Crown-41,927,135,133,35,Slate,17);
                    B.Put(-64,Crown,1056,198,426,153,Slate,17);
                    B.Put(-64,Crown+19,1114,212,435,52,Ashlar,17);
                    B.Put(-168,Crown,1055,18,75,75,Ocher,62);
                    B.Put(-179,Crown,1055,12,37,37,Lime,62);
                    for (int32 S : {-1,1})
                        B.Put(-64,Crown+S*146,1063-S*45,227,37,188,Brass,17);
                }
                break;
            case 1:
                for (int32 S : {-1,1})
                {
                    const FVector Tip(62,S*(A-165),757+S*136);
                    B.Bar(FVector(62,S*A,376),Tip,185,214,Slate);
                    B.Bar(FVector(-18,S*(A-83),481),Tip-FVector(91,0,27),36,132,Ashlar);
                    B.Put(21,Tip.Y,Tip.Z,213,251,51,Lime,-S*21);
                    B.Put(21,Tip.Y,Tip.Z+44,171,176,49,Leaf,-S*21);
                }
                break;
            case 2:
                Tree(B,A,293,1.24,-1);
                B.Bar(FVector(-47,A,892),FVector(-47,-A*.42,629),71,86,Cedar);
                B.Bar(FVector(-47,-A*.42,629),FVector(12,-A,606),69,77,Cedar);
                Pillar(B,-A,582,153,-1);
                break;
            case 3:
                for (int32 K=0;K<3;++K)
                {
                    const double Y=(K-1)*A;
                    if (K==1)
                    {
                        for (int32 S : {-1,1})
                        {
                            B.Bar({75,S*A,520+S*139.},{75,S*107.,692},153,135,Slate);
                            B.Bar({32,S*A,575+S*139.},{32,S*107.,751},97,58,Ashlar);
                        }
                        B.Put(65,Y,708,184,319,161,Slate);
                        B.Put(65,Y,739,203,342,38,Leaf);
                    }
                    else Pillar(B,Y,505+149*K,213,1);
                    Tree(B,Y,530+K*98,.46,K==0 ? -1 : 1);
                }
                break;
            case 4:
                Tree(B,-A,334,1.21,1);
                Tree(B,A,422,.95,-1);
                for (int32 I=-7;I<=7;++I)
                {
                    const double Height=658+I*I*1.75;
                    B.Put(11,I*A/7,Height,155,A/7-6,39,Cedar);
                    B.Put(-57,I*A/7,Height+92,21,A/7+4,15,Brass);
                    if (I%2) B.Put(-57,I*A/7,Height+45,17,18,95,Cedar);
                }
                break;
            case 5:
                BrokenGate(B,A*.79,23);
                B.Arch(26,0,600,398,18,8,Slate,151,51);
                break;
            case 6:
                for (int32 S : {-1,1}) for (int32 I=0;I<4;++I)
                {
                    const double Y=S*(411+I*156), Height=292+(175*I+S*141+162)%363;
                    B.Bar(FVector(60,Y,311),FVector(34,Y-S*(61+I*28),311+Height),163,131,I%2 ? Slate : Ashlar);
                    B.Put(26,Y-S*(61+I*28),311+Height,172,143,35,I%2 ? Leaf : Lime,-S*17);
                }
                break;
            case 7:
                for (int32 S : {-1,1})
                {
                    Pillar(B,S*A,669,214,S);
                    B.Put(12,S*471,498,175,157,211,Slate);
                    B.Put(12,S*471,549,204,185,32,Lime);
                }
                B.Arch(12,0,561,471,24,12,Slate,169,119);
                B.Arch(-66,0,561,470,24,12,Lime,33,32);
                B.Put(-58,0,923,69,152,152,Ocher,45);
                B.Put(-98,0,923,18,79,79,Lime,45);
                break;
            case 8:
                for (int32 S : {-1,1})
                {
                    Pillar(B,S*A,609,241,S);
                    B.Put(0,S*A,805,47,47,567,Cedar);
                    B.Put(0,S*A,657,92,92,119,Slate);
                    B.Bar({12,S*A,731},{-16,S*(A-156),1008},29,31,Brass);
                    B.Put(0,S*A,1093,53,53,53,Brass,45);
                    B.Put(-21,S*A,1008,33,364,27,Cedar);
                    for (int32 J=-2;J<=2;++J)
                    {
                        const double Drop=269-25*FMath::Abs(J);
                        B.Put(-31,S*A+J*53,991-Drop*.5,22,53,Drop,J%2 ? Sail : Rust);
                    }
                    B.Put(-49,S*A,867,17,91,91,Brass,45);
                }
                break;
            case 9:
                B.Put(-37,0,698,93,221,94,Slate);
                B.Put(-92,0,671,31,86,86,Brass,45);
                for (int32 S : {-1,1})
                {
                    Tree(B,S*A,412,.85,S);
                    B.Bar({47,S*A,649},{-37,S*465.,923},113,96,Cedar);
                    B.Bar({-37,S*465.,923},{-37,S*96.,699},77,81,Slate);
                    for (int32 J=0;J<5;++J)
                        B.Put(-37,S*(98+J*92),699+J*56,68,185+J*23,53,
                            J%2 ? Lime : Ashlar,-S*(12+J*7));
                }
                break;
            case 11: break; // The guardian's own hammer occupies this skyline.
            default: Tree(B,A,329,.97,-1); break;
            }
        }

        void Beacon(const FBrush& B,double Y,double Top,double Size)
        {
            B.Put(71,Y,Top*.5-82,168*Size,224*Size,Top-96,Blue);
            for (int32 K : {-1,1})
                B.Put(7,Y+K*74*Size,Top-331,35,42,347,Deep);
            B.Put(52,Y,Top-144,258*Size,267*Size,41,Verdigris);
            B.Put(52,Y,Top-82,156*Size,149*Size,94,Wick,0,0,.15f);
            for (int32 K : {-1,0,1})
                B.Put(-37,Y+K*59*Size,Top-81,29,17,113,Deep);
            B.Put(53,Y,Top-23,244*Size,259*Size,44,Deep);
            B.Put(53,Y,Top+14,164*Size,159*Size,45,Verdigris);
            B.Put(53,Y,Top+88,24,21,119,Brass);
        }

        void Rotor(const FBrush& B,double Y,double Z,double Radius,bool bIron=false)
        {
            const FColor Rim=bIron ? Rust : Brass, Arm=bIron ? Steel : Blue;
            B.Arch(0,Y,Z,Radius,16,16,Rim,82,39);
            B.Arch(12,Y,Z,Radius*.87,16,16,Arm,55,32);
            for (int32 K=0;K<8;++K)
            {
                const double Angle=K*PI*.25;
                const FVector Edge(0,Radius*FMath::Cos(Angle),Radius*FMath::Sin(Angle));
                B.Bar(FVector(0,Y,Z),FVector(0,Y,Z)+Edge,31,36,Arm);
                B.Put(-12,Y+Edge.Y,Z+Edge.Z,118,95,67,Rim,-45*K);
            }
            B.Put(-36,Y,Z,84,127,127,Rim,45);
            B.Put(-84,Y,Z,42,75,75,Arm,45);
        }

        void Mast(const FBrush& B,double Y,double Z,double Scale,int32 Sign)
        {
            B.Put(67,Y,Z-321*Scale,28,27,775*Scale,Beam);
            B.Put(63,Y,Z-76*Scale,27,485*Scale,23,Beam);
            B.Put(52,Y+Sign*79*Scale,Z+25*Scale,17,133*Scale,57*Scale,Sail);
            for (int32 K=0;K<5;++K)
                B.Put(56-9*FMath::Sin(K*.72),Y+Sign*K*11*Scale,Z-(121+K*55)*Scale,
                    21,(375-K*19)*Scale,56*Scale,K==3 ? Sail : Ivory);
            for (int32 S : {-1,1})
                B.Bar(FVector(85,Y,Z-21),FVector(85,Y+S*377*Scale,Z-552*Scale),11,12,Beam);
        }

        void Harbor(const FBrush& B,int32 Scene,double Span)
        {
            const double A = FMath::Clamp(.51*Span,517.,941.);
            switch (Scene)
            {
            case 0: case 10:
                Beacon(B,A,1090,1.13);
                Beacon(B,-A,951,.86);
                break;
            case 1:
                for (int32 S : {-1,1})
                {
                    const double Z=912+S*86;
                    B.Put(102,S*A,Z-157,127,731,288,Blue);
                    B.Put(43,S*A,Z-108,86,749,24,Verdigris);
                    for (int32 J=-1;J<=1;++J)
                        B.Put(18,S*A+J*165,Z-54,63,99,48,J ? Deep : Wick);
                    for (int32 J : {-1,1})
                        B.Bar(FVector(72,S*A+J*395,Z),FVector(72,S*A,Z+173),139,62,Deep);
                }
                break;
            case 2:
                Rotor(B,-A,797,344);
                B.Put(103,A*.19,852,108,1.73*A,67,Blue);
                Beacon(B,A,946,.77);
                break;
            case 3:
                for (int32 I=-1;I<=1;++I)
                    Mast(B,A*I,1065-103*FMath::Abs(I),I==0 ? .90 : .69,1);
                B.Put(89,0,735,123,2.55*A,142,Deep);
                B.Put(68,0,806,148,2.64*A,37,Verdigris);
                break;
            case 4:
                B.Put(84,0,938,159,A*2.74,52,Deep);
                for (int32 J=-1;J<=1;++J)
                    B.Arch(54,J*.89*A,702,A*.4,18,9,Verdigris,96,55);
                for (int32 J=-3;J<=3;++J)
                    B.Put(28,J*.409*A,993,38,98,89,J%2 ? Brass : Deep);
                break;
            case 5:
                for (int32 S : {-1,1})
                {
                    Beacon(B,S*A,1097,.81);
                    for (int32 J=0;J<7;++J)
                    {
                        const double Y=S*(J+.5)*A/7, Rise=78+J*J*4.4;
                        B.Put(39,Y,758+Rise*.5,24,21,Rise,Deep);
                        B.Put(39,Y,758+Rise,36,A/7+7,22,Brass,-S*J*4);
                    }
                }
                B.Put(45,0,761,137,2*A,57,Verdigris);
                break;
            case 6:
                for (int32 S : {-1,1})
                {
                    B.Put(14,S*A,653,169,266,542,Deep);
                    B.Bar(FVector(21,S*A,853),FVector(21,S*153,984),83,99,Blue);
                    B.Put(27,S*152,982,121,67,144,Brass);
                    for (int32 I=0;I<5;++I)
                        B.Put(-81,S*A+(I-2)*37,687,29,24,326,Verdigris);
                }
                break;
            case 7:
                Mast(B,-A*.17,1261,1.21,-1);
                Mast(B,A*.59,1084,.73,-1);
                B.Put(71,0,778,165,A*2,132,Beam);
                B.Put(32,0,856,167,A*2.21,41,Brass);
                for (int32 I=-4;I<=4;++I) B.Put(-32,I*A/5,779,24,73,36,Deep);
                break;
            case 8:
                for (int32 S : {-1,1}) Rotor(B,S*A,716,286);
                break;
            case 9:
                Beacon(B,-A*.8,1191,1.56);
                Mast(B,A*.8,995,.83,1);
                break;
            case 11:
                for (int32 S : {-1,1}) Beacon(B,S*A,1017,.86);
                Rotor(B,0,826,407);
                break;
            default: Mast(B,A,1091,.78,-1); break;
            }
        }

        void Stack(const FBrush& B,double Y,double Top,double Size)
        {
            B.Put(81,Y,Top*.5,153*Size,201*Size,Top,Coal);
            for (int32 K=0;K<3;++K)
                B.Put(81,Y,Top-39-133*K,171*Size,236*Size,37,K==1 ? Rust : Steel);
            B.Put(81,Y,Top+12,166*Size,192*Size,24,Alloy);
            for (int32 K=-1;K<=1;++K)
                B.Put(-4,Y+K*32,Top-106,39,17,55,K ? Rust : Melt);
        }

        void Hoist(const FBrush& B,double Y,double Height,int32 Sign,double Span)
        {
            for (int32 S : {-1,1})
                B.Put(41,Y+S*81,Height-227,94,42,547,Coal);
            for (int32 K=0;K<3;++K)
                B.Bar(FVector(42,Y-80,Height-471+K*138),FVector(42,Y+80,Height-333+K*138),31,25,Steel);
            B.Put(39,Y-Span*.29*Sign,Height,110,Span*1.57,79,Rust);
            B.Put(34,Y+Span*.43*Sign,Height-85,193,157,158,Steel);
            B.Bar(FVector(39,Y,Height+225),FVector(39,Y+Span*.47*Sign,Height+24),14,16,Coal);
            B.Bar(FVector(39,Y,Height+225),FVector(39,Y-Span*Sign,Height+24),14,16,Coal);
            B.Put(39,Y,Height+106,47,47,239,Steel);
            const double Hook=Y-Span*.92*Sign;
            for (int32 S : {-1,1}) B.Put(39,Hook+S*28,Height-149,18,14,243,Coal);
            B.Put(39,Hook,Height-256,101,121,71,Alloy);
            B.Put(39,Hook-12,Height-312,41,57,56,Coal);
            B.Put(39,Hook+21,Height-351,43,117,39,Coal);
        }

        void LiftFrame(const FBrush& B,const RogueRegion::FFeature& Deck,double HalfDepth)
        {
            // Carry the hoist cables back to the near parapet, keeping the
            // lower rail clear of flight and the ordinary jump camera.
            const double Wall=FMath::Sign(Deck.Base.Y)*HalfDepth-Deck.Base.Y;
            const double Underside=Deck.Size.Z+746.;
            const double Run=FMath::Abs(Wall)+78.;
            B.Put(0,0,Underside,Deck.Size.X+87,68,39,Coal);
            B.Put(0,-18,Underside+24,Deck.Size.X+111,92,14,Alloy);
            for (int32 Side : {-1,1})
            {
                const double X=Side*Deck.Size.X*.38;
                B.Put(X,Wall,930,87,122,332,Steel);
                B.Put(X,Wall,950,99,138,36,Alloy);
                B.Put(X,Wall*.5,1091,78,Run,61,Coal);
                B.Put(X,Wall*.5,1121,88,Run+12,18,Rust);
                B.Bar({X,Wall,806.},{X,Wall*.30,1078.},37,41,Steel);
                B.Put(X,0,1079,91,88,81,Steel,45);
                B.Put(X,0,1046,96,91,22,Alloy);
                B.Put(X,0,(1050+Underside)*.5,22,25,1050-Underside,Coal);
                B.Put(X,0,Underside+38,46,51,53,Rust);
            }
        }

        void Smelter(const FBrush& B,double A,double Height)
        {
            B.Put(92,0,816,135,1.41*A,467,Steel);
            B.Put(4,0,808,71,1.13*A,359,Coal);
            for (int32 S : {-1,1})
            {
                Stack(B,S*A,Height,1.15);
                B.Bar(FVector(-44,S*.59*A,728),FVector(-44,S*.36*A,1015),72,78,Rust);
            }
            B.Put(2,0,1011,141,.81*A,56,Alloy);
            for (int32 K=-3;K<=3;++K)
                B.Put(-47,K*A*.089,807,34,31,232-35*FMath::Abs(K),Melt,0,0,.10f);
        }

        void Foundry(const FBrush& B,int32 Scene,double Span)
        {
            const double A = FMath::Clamp(.48*Span,537.,849.);
            switch (Scene)
            {
            case 0: case 10:
                for (int32 S : {-1,1})
                {
                    Stack(B,S*A,1031,1.3);
                    Stack(B,S*(A+236),918,.71);
                    B.Bar(FVector(41,S*A,906),FVector(41,S*193,717),77,79,Alloy);
                }
                break;
            case 1:
                for (int32 S : {-1,1})
                {
                    Stack(B,S*A,951+S*193,1.65);
                    B.Put(29,S*(A-212),749,172,127,405,Steel);
                }
                B.Bar(FVector(39,-A,730),FVector(39,A,997),62,56,Rust);
                break;
            case 2:
                Rotor(B,-A*.64,803,363,true);
                Rotor(B,A*.39,753,218,true);
                B.Put(93,0,803,84,A*2,75,Coal);
                break;
            case 3:
                for (int32 K=-1;K<=1;++K)
                {
                    B.Put(31,K*A,901,167,219,267,Steel);
                    B.Put(31,K*A,1022,179,236,61,Alloy);
                    for (int32 Slot=-1;Slot<=1;++Slot)
                        B.Put(-61,K*A+Slot*51,908,21,31,105,Melt);
                }
                B.Put(12,0,791,125,A*2.55,67,Coal);
                break;
            case 4:
                for (int32 S : {-1,1}) Hoist(B,S*A,914+S*89,S, .76*A);
                break;
            case 5:
                for (int32 S : {-1,1})
                {
                    B.Put(26,S*A,712,157,421,512,Steel);
                    for (int32 K=0;K<3;++K) B.Put(26,S*A,731+K*101,176,453,38,K==2 ? Rust : Coal);
                    B.Bar(FVector(56,S*A,921),FVector(56,S*(A-169),1089),99,104,Rust);
                }
                B.Put(56,0,1089,99,(A-130)*2,105,Rust);
                break;
            case 6:
                for (int32 S : {-1,1}) for (int32 K=0;K<3;++K)
                {
                    const double Y = S*(A+K*141-137);
                    B.Bar(FVector(42,Y,566),FVector(42,Y+S*105,926+K*47),83,94,Coal);
                    B.Put(41,Y+S*105,926+K*47,105,122,66,Alloy,-S*14);
                }
                break;
            case 7: case 11:
                Smelter(B,A,Scene==11 ? 1251 : 1054);
                break;
            case 8:
                for (int32 S : {-1,1})
                {
                    B.Put(44,S*A,731,109,118,520,Coal);
                    B.Put(44,S*151,890,44,50,286,Steel);
                }
                B.Put(44,0,998,188,A*2.46,99,Rust);
                B.Put(44,0,738,164,547,162,Steel);
                B.Put(44,0,676,181,593,65,Alloy);
                break;
            case 9:
                Hoist(B,-A,1024,-1,1.65*A);
                Rotor(B,A,813,242,true);
                break;
            default: Hoist(B,A,1001,1,A*.75); break;
            }
        }

        int32 Feature(const FRogueliteRoom& Site)
        {
            if (Site.Type==R::Combat) return Site.bElite ? 8+Site.TemplateIndex : Site.TemplateIndex;
            if (Site.Type==R::Start) return 10;
            if (Site.Type==R::Boss) return 11;
            return 12;
        }

        // Keep the relief between a door sign and the corner buttress. It
        // stays well above the floor and never occupies a portal opening.
        void Relief(const FBrush& B,int32 Floor,int32 Style,double Y)
        {
            if (Floor==1)
            {
                if (Style==0)
                {
                    B.Put(-83,Y,231,21,173,182,Pine);
                    B.Arch(-98,Y,318,102,14,7,Ashlar,28,34);
                    for (int32 S : {-1,1}) B.Put(-97,Y+S*106,222,26,37,203,Slate);
                    B.Put(-107,Y,115,39,274,41,FColor(104,119,83));
                    for (int32 S=-1;S<=1;++S) B.Put(-105,Y+S*49,239,19,12,156,Cedar);
                }
                else if (Style==1)
                {
                    B.Put(-86,Y,284,38,217,121,Slate);
                    B.Put(-110,Y,298,21,157,13,FColor(121,127,92));
                    for (int32 I=-2;I<=2;++I)
                        B.Put(-112,Y+35*I,271,23,15,27+9*(I*I%3),I%2 ? Leaf : Ashlar);
                    B.Put(-89,Y,354,49,265,26,Bud);
                    B.Bar(FVector(-112,Y+117,88),FVector(-125,Y+80,332),27,26,Cedar);
                }
                else
                {
                    for (int32 I=-3;I<=3;++I)
                    {
                        const double Fall=91+((I+4)*97)%195;
                        B.Put(-87,Y+I*37,484-Fall*.5,24,38,Fall,I%2 ? Pine : Leaf);
                        B.Put(-101,Y+I*37,486-Fall,22,41,19,I%3 ? Leaf : Bud);
                    }
                }
                return;
            }
            if (Floor==2)
            {
                if (Style==0)
                {
                    B.Put(-68,Y,319,28,236,223,Deep);
                    B.Put(-88,Y,319,16,173,173,FColor(92,143,148));
                    B.Arch(-108,Y,319,95,12,12,Beam,29,26);
                    B.Put(-119,Y,319,17,179,17,Brass);
                    B.Put(-119,Y,319,17,17,179,Brass);
                }
                else if (Style==1)
                {
                    B.Put(-62,Y,302,36,298,223,Blue);
                    for (int32 I=0;I<5;++I)
                        B.Put(-91,Y,233+I*32,37,235,19,I%2 ? Verdigris : Deep);
                    for (int32 S : {-1,1}) B.Put(-108,Y+S*132,302,21,31,243,Beam);
                }
                else
                {
                    B.Put(-59,Y,336,44,279,166,Deep);
                    for (int32 I=-2;I<=2;++I)
                        B.Put(-86,Y+I*47,336,31,35,121,I==-1 ? Wick : FColor(77,131,140));
                    B.Put(-93,Y,255,77,319,21,Blue);
                    B.Put(-96,Y,423,86,307,19,Brass);
                }
                return;
            }
            if (Style==1)
            {
                // Handwheel on the distribution pipe, above the eye line.
                B.Arch(-126,Y,583,72,12,12,Alloy,29,21);
                for (int32 I=0;I<3;++I) B.Put(-133,Y,583,17,155,14,Steel,60*I+15);
                B.Put(-151,Y,583,31,37,37,Coal,45);
            }
            if (Style==0)
            {
                B.Put(-77,Y,489,123,331,47,Steel);
                for (int32 S : {-1,1})
                {
                    for (int32 K=0;K<6;++K)
                        B.Put(-117,Y+S*101,436-K*36,K%2 ? 28 : 15,K%2 ? 15 : 28,45,K%2 ? Coal : Steel);
                    B.Put(-116,Y+S*101,219,41,43,41,Alloy,45);
                }
                B.Put(-95,Y,167,93,273,69,Coal);
            }
            else if (Style==1)
            {
                B.Put(-59,Y,301,26,274,164,Coal);
                for (int32 I=-2;I<=2;++I) B.Put(-81,Y+I*43,301,26,26,128,I%2 ? Rust : Alloy);
                for (int32 S : {-1,1}) B.Put(-94,Y,301+S*31,12,255,17,Steel);
            }
            else
            {
                for (int32 S : {-1,1})
                {
                    B.Bar(FVector(-75,Y+S*119,140),FVector(-75,Y-S*119,459),42,42,Steel);
                    for (int32 H : {141,455}) B.Put(-102,Y+S*118,H,22,39,39,Alloy,45);
                }
                B.Put(-117,Y,305,42,63,63,Coal,45);
            }
        }

        void Hinterland(const FBrush& B,int32 Floor,double Extent,int32 Sign,FRandomStream& Noise)
        {
            // An empty grid cell gives room for a second plane of scenery.
            // Anchor its silhouette to the wall so orbiting the camera reveals
            // the side of the ruin, harbour or works without a painted backdrop.
            const double Depth=Noise.FRandRange(740,1190);
            const double Y=Noise.FRandRange(.25f,.81f)*Sign*Extent;
            const double Top=Noise.FRandRange(789,1177);
            const FBrush Back{B.Parts,B.Origin+B.Turn.RotateVector(FVector(Depth,Y,0)),B.Turn};
            if (Floor==1)
            {
                Back.Put(171,0,Top*.5,401,429,Top,FColor(74,92,80),0,11);
                Back.Put(182,0,Top,439,466,74,Leaf,0,11);
                Tree(Back,0,Top+20,.78,Sign);
                Back.Put(141,Sign*324,Top*.31,385,296,Top*.62,Slate,0,-9);
            }
            else if (Floor==2)
            {
                Back.Put(72,0,388,289,819,776,Deep);
                Back.Put(0,0,767,246,874,49,Blue);
                if (Sign>0) Mast(Back,0,Top+231,.92,1);
                else Beacon(Back,-102,Top+76,.81);
                for (int32 K=-2;K<=2;++K)
                    Back.Put(-81,K*143,693,38,85,41,K%2 ? Verdigris : Brass);
            }
            else
            {
                if (Sign>0)
                {
                    Back.Put(39,0,Top*.36,207,296,Top*.72,Coal);
                    Back.Put(39,0,Top*.68,235,319,73,Rust);
                    Hoist(Back,0,Top+113,Sign,677);
                }
                else
                {
                    Stack(Back,0,Top+275,1.34);
                    Stack(Back,-254,Top,.73);
                    Back.Bar(FVector(0,-212,Top-110),FVector(0,-45,Top+60),67,61,Rust);
                }
            }
        }
    }

    // Sluices share the blocking dam's orientation and sit on its broad
    // face. The special cross-channel piers drain just beside the bridge.
    static FBrush Outfall(TArray<FBlock>& Parts,FVector Origin,const RogueRegion::FFeature& Dam)
    {
        const bool AlongX=Dam.Size.X>Dam.Size.Y;
        const FRotator Turn(0,AlongX ? (Dam.Base.Y<0 ? 90 : -90) : (Dam.Base.X<0 ? 0 : 180),0);
        FVector Position=Origin+Dam.Base+Turn.Vector()*(AlongX ? Dam.Size.Y*.5 : Dam.Size.X*.5);
        if (Dam.Base.Y==0.) Position.Y+=Dam.Base.X<0 ? -277 : 277;
        return FBrush{Parts,Position,Turn};
    }

    static TArray<FVector> BuildTrail(const FRogueliteRoom& Site,int32 Floor,const FVector& Goal,
        const FVector* Approach,double Margin)
    {
        // The room is built before Recast has tiles. Use the exact local
        // footprints (including both ramp runs) to route the painted trail.
        // The map marker uses the same footprints from a moving position.
        const FVector Start=Approach ? FVector(Approach->X,Approach->Y,0) : FVector::ZeroVector;
        TArray<FBox,TInlineAllocator<8>> Obstacles;
        auto Cover = [&](FVector At,double Width,double Span)
        {
            double Padding=Margin;
            if (Approach)
            {
                // A player may stand against a prop or on top of a platform.
                // Keep a route out even when the usual shoulder margin would
                // surround the start point on every side.
                const FVector Delta=(Start-At).GetAbs();
                const double Gap=FMath::Max(Delta.X-Width*.5,Delta.Y-Span*.5);
                if (Gap<=1.) return;
                Padding=FMath::Min(Padding,Gap-1.);
            }
            const FVector Half(Width*.5+Padding,Span*.5+Padding,20);
            Obstacles.Emplace(At-Half,At+Half);
        };
        for (const auto& Part : RogueRegion::Features(Floor,Site))
            Cover(Part.Base,Part.Size.X+2*Part.Ramp,Part.Size.Y);
        if (Site.Type==R::Start)
        {
            const FVector Outward=Goal.GetSafeNormal2D();
            const FVector Side(-Outward.Y,Outward.X,0);
            for (int32 Sign : {-1,1}) Cover(Outward*1110+Side*(Sign*530),213,213);
        }
        if (Site.Type==R::Shop)
        {
            Cover({461,0,0},94,408);
            Cover({295,-415,0},152,164);
            if (Floor==1) Cover({749,-235,0},115,126);
        }
        if (Site.Type==R::Shop || Site.EventId==0) Cover({727,741,0},100,100);
        if (Site.EventId==0) Cover({352,0,0},60,403);
        if (Site.EventId==1) Cover({0,485,0},2495,485);
        if (Site.EventId==5) Cover({484,0,0},265,361);
        if (Site.EventId==7)
        {
            // Valve housings are outside the challenge ring, but a player
            // circling the room after the event may approach from behind.
            for (int32 Sign : {-1,1})
            {
                Cover({1260.*Sign,450.*Sign,0},321,376);
                Cover({450.*Sign,-1260.*Sign,0},376,321);
            }
        }
        if (Site.EventId==8) Cover({280,-209,0},137,86);
        auto Clear = [&](const FVector& A,const FVector& B)
        {
            for (const FBox& Box : Obstacles)
                if (FMath::LineBoxIntersection(Box,A,B,B-A)) return false;
            return true;
        };
        if (Clear(Start,Goal)) return {Start,Goal};

        // A short visibility graph connects the gate to the hub around one
        // or more pieces of cover. Include the near corners on both sides
        // so a long furnace cannot steer players into a second obstacle.
        TArray<FVector,TInlineAllocator<32>> Vertices{Start,Goal};
        for (const FBox& Box : Obstacles)
        {
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            {
                const FVector Extent=Box.GetExtent();
                const FVector Corner=Box.GetCenter()+FVector(X*(Extent.X+13),Y*(Extent.Y+13),0);
                if (FMath::Abs(Corner.X)>Site.HalfExtent.X-146 || FMath::Abs(Corner.Y)>Site.HalfExtent.Y-146 ||
                    Obstacles.ContainsByPredicate([&](const FBox& Other){return Other.IsInsideOrOn(Corner);})) continue;
                Vertices.Add(Corner);
            }
        }
        TArray<double,TInlineAllocator<32>> Distance;
        TArray<int32,TInlineAllocator<32>> Parent;
        TBitArray<> Used(false,Vertices.Num());
        Distance.Init(UE_DOUBLE_BIG_NUMBER,Vertices.Num());
        Parent.Init(INDEX_NONE,Vertices.Num());
        Distance[0]=0;
        for (;;)
        {
            int32 Next=INDEX_NONE;
            double Best=UE_DOUBLE_BIG_NUMBER;
            for (int32 I=0; I<Vertices.Num(); ++I)
                if (!Used[I] && Distance[I]<Best) { Best=Distance[I]; Next=I; }
            if (Next==INDEX_NONE) return {};
            if (Next==1) break;
            Used[Next]=true;
            for (int32 I=1; I<Vertices.Num(); ++I)
            {
                if (Used[I]) continue;
                const double NewDistance=Best+FVector::Dist2D(Vertices[Next],Vertices[I]);
                if (NewDistance>=Distance[I] || !Clear(Vertices[Next],Vertices[I])) continue;
                Distance[I]=NewDistance;
                Parent[I]=Next;
            }
        }
        TArray<FVector> Result;
        for (int32 I=1; I!=INDEX_NONE; I=Parent[I]) Result.Insert(Vertices[I],0);
        if (Approach && Result.Num()>2 && FVector::DistSquared2D(Start,Result[1])<FMath::Square(90.))
        {
            // Move the marker around the corner only when the segment from
            // the current position still clears the full capsule footprint.
            const FVector Ahead=Result[1]+(Result[2]-Result[1]).GetClampedToMaxSize(110.);
            if (Clear(Start,Ahead)) Result[1]=Ahead;
        }
        return Result;
    }

    TArray<FVector> GateTrail(const FRogueliteRoom& Site,int32 Floor,const FVector& Outward,const FVector* Approach)
    {
        // The broad painted road needs room for two tracks. A single moving
        // player also fits through the smaller service aisles at either end.
        const double Radius=FMath::Abs(Outward.X)>.5 ? Site.HalfExtent.X : Site.HalfExtent.Y;
        const FVector Gate=Outward*(Radius-(Approach ? 152. : 38.));
        auto Path=BuildTrail(Site,Floor,Gate,Approach,Approach ? 63. : 109.);
        if (Approach && Path.IsEmpty()) return BuildTrail(Site,Floor,Gate,Approach,50.);
        return Path;
    }

    TArray<FVector> CenterTrail(const FRogueliteRoom& Site,int32 Floor,const FVector& Approach)
    {
        if (Site.Type!=R::Combat && Site.Type!=R::Boss) return {};
        auto Path=BuildTrail(Site,Floor,FVector::ZeroVector,&Approach,76.);
        if (Path.IsEmpty()) return BuildTrail(Site,Floor,FVector::ZeroVector,&Approach,57.);
        return Path;
    }

    void AtriumTrails(const FRogueliteRoom& Site,TArray<FBlock>& Surface)
    {
        // Inlaid routes lead from the entrance to the first lock and on
        // around the core. Only the side of the middle arc varies. Neither
        // arc implies immunity or changes the timing of a wedge interaction.
        const FBrush B{Surface,Site.Center};
        const FColor Colors[] = {FColor(150,168,117),FColor(84,157,173),FColor(184,134,101)};
        auto Arc=[&](int32 Index,double Start,double Sweep,double Reach)
        {
            const int32 Count=FMath::RoundToInt(FMath::Abs(Sweep)/9.);
            for (int32 K=0;K<Count;++K)
            {
                const double Angle=Start+Sweep*(K+.5)/Count;
                const FVector Axis=FRotator(0,Angle,0).Vector();
                const FVector Along(-Axis.Y,Axis.X,0);
                const FVector Base=Axis*Reach;
                B.Put(Base.X,Base.Y,1.18,38,Reach*.152,1.2,FColor(66,89,113),0,Angle);
                B.Put(Base.X,Base.Y,2.05,12,Reach*.131,1.,Colors[Index],0,Angle);
                if (K%5==2)
                    for (int32 Tick=0;Tick<=Index;++Tick)
                    {
                        const FVector Mark=Base+Along*(Tick*29-Index*14.5);
                        B.Put(Mark.X,Mark.Y,2.63,67,12,.72,Colors[Index],0,Angle);
                    }
            }
        };
        Arc(0,180,90,1252);
        if (Site.TemplateIndex!=2) Arc(1,270,180,1319);
        if (Site.TemplateIndex!=1) Arc(1,270,-180,1319);
        Arc(2,90,-90,1386);
        for (int32 K=0;K<3;++K)
        {
            const double Angle=K==0 ? -90. : K==1 ? 90. : 0.;
            const FVector Axis=FRotator(0,Angle,0).Vector();
            const double Gap=48+67*K;
            B.Put(Axis.X*(1204+Gap*.5),Axis.Y*(1204+Gap*.5),1.85,Gap,18,1.,Colors[K],0,Angle);
        }
    }

    static void AtriumHorizon(const FRogueliteRoom& Site,TArray<FBlock>& Outline)
    {
        const FColor Rim(63,83,108), Rhombus(112,134,150), Shadow(42,57,83);
        const FColor Trim[] = {FColor(178,197,120),FColor(100,185,194),FColor(216,139,87),Brass};
        for (int32 K=0;K<4;++K)
        {
            const FRotator Turn(0,K==0 ? -90 : K==1 ? 90 : K==2 ? 0 : 180,0);
            const FVector Out=Turn.Vector();
            const FBrush Wall{Outline,Site.Center+Out*2100,Turn};
            // Shallow relief against the inside of the 425 cm wall. Keep
            // the view above its coping clear for the twelve moving sectors.
            for (int32 I=-4;I<=4;++I)
            {
                Wall.Put(-31,I*456,203,14,449,357,I%2 ? Shadow : Rim);
                Wall.Put(-39,I*456,53,20,449,42,Rim);
                Wall.Put(-39,I*456,362,15,433,16,Rhombus);
                Wall.Put(-39,I*456,392,17,446,9,Trim[K]);
                if (I%3==0)
                {
                    Wall.Put(-40,I*456,217,13,137,137,Rhombus,45);
                    Wall.Put(-48,I*456,217,11,98,98,Shadow,45);
                    Wall.Put(-56,I*456,217,8,47,47,Trim[K],45,0,.13f);
                }
            }
            if (K==3) continue;
            // The skyline behind each lock repeats a recognisable silhouette
            // from its region. Seat every assembly on a stepped promontory.
            const double Top=K==0 ? 1253. : 1440.;
            const FVector Foot=Site.Center+Out*4320;
            const FBrush Cliff{Outline,Foot,Turn};
            Cliff.Put(244,0,Top-1200,748,2651,2400,Shadow);
            Cliff.Put(197,0,Top-38,728,2690,93,Rim);
            for (int32 Side : {-1,1})
            {
                Cliff.Put(219,Side*1472,Top-1423,612,357,2132,Shadow);
                Cliff.Put(161,Side*1472,Top-379,586,385,64,Trim[K]);
            }
            const FBrush Landmark{Outline,Foot+FVector(0,0,852),Turn};
            if (K==0) Ruins(Landmark,0,1730);
            if (K==1) Harbor(Landmark,2,1720);
            if (K==2) Foundry(Landmark,11,1760);
        }
    }

    void Compose(const TArray<FRogueliteRoom>& Rooms,const FRogueliteRoom& Site,int32 Floor,
        int32 Seed,TArray<FBlock>& Surface,TArray<FBlock>& Outline,TArray<FBlock>& Detail)
    {
        if (Floor==4 && Site.Type==R::Boss)
        {
            AtriumTrails(Site,Surface);
            AtriumHorizon(Site,Outline);
            return;
        }
        if (Floor<1 || Floor>3 || Site.Neighbors.IsEmpty()) return;
        FRandomStream Noise(int32(uint32(Seed) ^ (uint32(Site.Id+1)*0x7f4a7c15u) ^ uint32(Floor*1943)));
        FVector Forward=(Rooms[Site.Neighbors[0]].Center-Site.Center).GetSafeNormal2D();
        if (Site.Type!=R::Start) Forward=-Forward;
        const FRotator BedTurn = Floor==1 && Site.Type==R::Start ? Forward.Rotation() : FRotator::ZeroRotator;
        Bed(FBrush{Surface,Site.Center,BedTurn},Site,Floor,Noise);
        if (Floor==2)
        {
            for (const auto& Dam : RogueRegion::Features(Floor,Site))
            {
                if (Dam.Type!=RogueRegion::EFeature::Dam) continue;
                const FBrush B=Outfall(Detail,Site.Center,Dam);
                const double Height=Dam.Size.Z-47;
                B.Put(9,0,Height,22,131,39,Deep);
                B.Put(14,0,Height+21,34,141,9,Brass);
                for (int32 Lane=-2; Lane<=2; ++Lane)
                    B.Put(21,Lane*18,Height*.5,9,16,Height,Lane%2 ? Verdigris : FColor(65,149,163));
                for (int32 S : {-1,1}) B.Put(17,S*54,Height-13,29,12,58,Steel);
                B.Put(33,0,5,51,106,3,FColor(95,162,166));
            }
        }
        if (Floor==3)
            for (const auto& Deck : RogueRegion::Features(Floor,Site))
                if (Deck.Type==RogueRegion::EFeature::Gantry)
                    LiftFrame(FBrush{Outline,Site.Center+Deck.Base},Deck,Site.HalfExtent.Y);
        const int32 Scene = Feature(Site);
        for (int32 Face=0;Face<4;++Face)
        {
            const FRotator Turn(0,Face*90,0);
            const FVector Out=Turn.Vector();
            const double Distance = Face%2 ? Site.HalfExtent.Y : Site.HalfExtent.X;
            const double Span = Face%2 ? Site.HalfExtent.X : Site.HalfExtent.Y;
            const FVector Rim=Site.Center+Out*Distance;
            const FBrush B{Outline,Rim,Turn};
            const FBrush Trim{Detail,Rim,Turn};
            const bool Front=FVector::DotProduct(Forward,Out)>.9;
            const bool Neighbor=Rooms.ContainsByPredicate([&](const FRogueliteRoom& Other)
                { return FVector::DistSquared2D(Other.Center,Site.Center+Out*RogueRegion::Spacing)<1; });
            if (Front && Site.Type!=R::Passage)
            {
                // The harbour and works have an eight-metre rim. Seat their
                // skyline on the coping so wheels and crane hooks clear it.
                const FBrush Sill{Outline,Rim+FVector(0,0,97),Turn};
                if (Floor==1) Ruins(B,Scene,Span);
                if (Floor==2) Harbor(Sill,Scene,Span);
                if (Floor==3) Foundry(Sill,Scene,Span);
            }
            if (Scene==6 && Floor>=2)
            {
                // Inactive shutters and furnace mouths identify the four
                // source walls. Keep the centre, portal and live warning
                // colours free so only an armed attack reads as dangerous.
                for (int32 Sign : {-1,1})
                {
                    const double Y=Sign*531.;
                    B.Put(-58,Y,105,115,299,181,Floor==2 ? Blue : Steel);
                    B.Put(-116,Y,84,13,254,117,Floor==2 ? Deep : Coal);
                    B.Put(-111,Y,167,68,314,25,Floor==2 ? Verdigris : Rust);
                    for (int32 Slat=-3;Slat<=3;++Slat)
                        B.Put(-128,Y+Slat*35,86,16,17,114,Floor==2 ? Verdigris : Alloy);
                    if (Floor==2)
                        B.Put(-143,Y,8,162,244,12,FColor(65,116,126));
                    else
                        for (int32 Bolt : {-1,1})
                            B.Put(-147,Y+Bolt*113,166,16,18,18,Brass,45);
                }
            }
            if (Site.Type!=R::Passage)
            {
                const int32 Hand=(Face+Site.Id)%2 ? 1 : -1;
                Relief((Face+Site.Id)%2 ? Trim : B,Floor,(Face+Scene+Site.Id)%3,Hand*Span*.476);
            }
            if (!Neighbor && Site.Type!=R::Passage)
            {
                const int32 Sign=((Face+Site.Id)%2) ? -1 : 1;
                Hinterland(B,Floor,Span,Sign,Noise);
                if (Front) Hinterland(Trim,Floor,Span,-Sign,Noise);
            }
            if (Floor==1 && Site.Type!=R::Passage)
            {
                for (int32 Sign : {-1,1})
                {
                    Bank(FBrush{Surface,Rim,Turn},Trim,Span,Sign,Noise);
                    const double Canopy = Sign*Span*(.51+.04*((Site.Id+Face)%5));
                    B.Put(-74,Canopy,501,91,205,43,Pine);
                    B.Put(-69,Canopy-34*Sign,531,89,161,24,Leaf);
                    if ((Site.Id+Face+(Sign+1)/2)%3==1)
                    {
                        const double Y=Sign*.73*Span;
                        B.Bar(FVector(-124,Y,11),FVector(-84,Y-Sign*122,273),63,61,Cedar);
                        B.Bar(FVector(-84,Y-Sign*122,269),FVector(-53,Y,512),49,59,Cedar);
                        for (int32 K=0;K<4;++K)
                            B.Put(-91,Y+Sign*K*31,473-K*21,76,51,116+K*39,K%2 ? Leaf : Pine);
                    }
                }
            }
        }
    }

    namespace
    {
        // Low drifting embers only above the sealed slag channels. Stagger
        // their birth and cool the tail by shrinking it on the way up.
        FTransform EmberAt(const FRogueliteRoom& Site,int32 Index,double Time)
        {
            const int32 Side=Index%2 ? -1 : 1;
            const double Phase=FMath::Fmod(Time*(.35+.025*(Index%7))+Index*.618+Site.Id*.33,1.);
            // Only the exposed ends of the channel emit. No spark can rise
            // through the covered gate crossings, even on the diagonal path.
            const double X=(Index%4<2 ? -1. : 1.)*(.591+((Index*37+11)%19)*.007)*Site.HalfExtent.X;
            const double Size=FMath::Max(.03,FMath::Sin(PI*Phase));
            const double Drift=17*FMath::Sin(Phase*9+Index*5);
            const FVector At(X+Phase*59+Drift,Side*(.805*Site.HalfExtent.Y+Drift),
                16+Phase*(224+Index%4*39)-66*Phase*Phase);
            return FTransform(FRotator(13,Index*71,14),At,FVector(.054,.048,.102)*Size);
        }

        void Ripple(const FBrush& B,double X,double Y,int32 Index,double Time)
        {
            // Warmer broken lines represent the lit glass. The longer blue
            // facets on either side echo the brass housing and pier.
            for (int32 J=-3;J<=3;++J)
            {
                const double Wave=Index+J*1.8+Time*1.75;
                const double Width=112-17*FMath::Abs(J)+11*FMath::Sin(Wave);
                const double V=Y+J*19+3.4*FMath::Sin(Wave*1.7);
                const double U=X+16*FMath::Sin(Wave);
                B.Put(U,V,4.03,Width,9+2*FMath::Sin(Wave),1.02,FMath::Abs(J)>1 ? FColor(68,130,137) :
                    J==0 ? FColor(196,166,97) : FColor(107,136,115),0,3*FMath::Sin(Wave*.89));
            }
        }

        void WaterMotion(const FRogueliteRoom& Site,TArray<FBlock>& Parts,const FVector& Origin,double Time)
        {
            const FBrush Marks{Parts,Origin};
            int32 Index=0;
            for (int32 S : {-1,1}) for (int32 End : {-1,1})
                Ripple(Marks,End*.747*Site.HalfExtent.X,S*.598*Site.HalfExtent.Y,Index++,Time);
            for (const auto& F : RogueRegion::Features(2,Site))
            {
                if (F.Type!=RogueRegion::EFeature::Dam && F.Type!=RogueRegion::EFeature::Quay) continue;
                const double Y=FMath::Clamp(FMath::Abs(F.Base.Y)+F.Size.Y*.5+85,351.,.61*Site.HalfExtent.Y);
                Ripple(Marks,F.Base.X,F.Base.Y<0 ? -Y : Y,Index++,Time);
                if (F.Type!=RogueRegion::EFeature::Dam) continue;
                const FBrush B=Outfall(Parts,Origin,F);
                for (int32 Lane=-2; Lane<=2; ++Lane)
                {
                    const double T=FMath::Fmod(Time*(.89+.07*Lane)+.41*(Lane+3)+Index,1.);
                    const double Fall=.37*T+.63*T*T;
                    B.Put(27+4*Fall,Lane*18,14+(F.Size.Z-66)*(1-Fall),5,12,
                        3+21*FMath::Sin(PI*T),FColor(141,206,204));
                    B.Put(39+12*T,Lane*19,7.82,8+12*T,14,1.8,FColor(98,171,180));
                }
            }
        }
    }

    void MovingDetails(const FRogueliteRoom& Site,int32 Floor,TArray<FBlock>& Parts)
    {
        if (Floor<1 || Floor>3 || Site.Type==R::Passage) return;
        if (Floor==1)
        {
            for (int32 Face=0;Face<4;++Face)
            {
                const FRotator Facing(0,Face*90,0);
                const double Depth=Face%2 ? Site.HalfExtent.Y : Site.HalfExtent.X;
                const double Span=Face%2 ? Site.HalfExtent.X : Site.HalfExtent.Y;
                const FBrush B{Parts,Site.Center+Facing.Vector()*Depth,Facing};
                for (int32 S : {-1,1})
                {
                    const double Y = S*Span*(.51+.04*((Site.Id+Face)%5));
                    for (int32 I=-2;I<=2;++I)
                    {
                        const double Drop=87+((I+Face+3)*71)%116;
                        B.Put(-93,Y+I*33,503-Drop*.5,23,31,Drop,I%2 ? Pine : Leaf);
                        B.Put(-102,Y+I*33,505-Drop,26,34,31,I%2 ? Leaf : Bud);
                    }
                }
            }
        }
        else if (Floor==2) WaterMotion(Site,Parts,Site.Center,Site.Id);
        else
        {
            for (int32 I=0;I<20;++I)
            {
                const FTransform T=EmberAt(Site,I,0);
                Parts.Add(FBlock{Site.Center+T.GetTranslation(),T.GetScale3D()*100,T.Rotator(),
                    I%3 ? Melt : Wick,.49f});
            }
        }
    }

    void Animate(AActor& Group,const FRogueliteRoom& Site,int32 Floor,float Time,float Delta)
    {
        if (Delta<=0.f || Group.IsHidden()) return;
        const double Cycle=Time+Site.Id;
        if (Floor==2 || Floor==3)
        {
            // One batched update for the occupied room, at most 24 Hz.
            if (FMath::FloorToInt(Time*24)==FMath::FloorToInt((Time-Delta)*24)) return;
            auto* Mesh=Group.FindComponentByClass<UInstancedStaticMeshComponent>();
            if (!Mesh) return;
            TArray<FTransform,TInlineAllocator<96>> Next;
            if (Floor==2)
            {
                TArray<FBlock> Stream;
                Stream.Reserve(Mesh->GetInstanceCount());
                WaterMotion(Site,Stream,FVector::ZeroVector,Cycle);
                if (Stream.Num()!=Mesh->GetInstanceCount()) return;
                for (const auto& Piece : Stream) Next.Emplace(Piece.Facing,Piece.Where,Piece.Size/100.);
            }
            else for (int32 I=0;I<Mesh->GetInstanceCount();++I) Next.Add(EmberAt(Site,I,Cycle));
            if (Mesh->BatchUpdateInstancesTransforms(0,TArrayView<const FTransform>(Next.GetData(),Next.Num()),false,false,true))
                Mesh->MarkRenderInstancesDirty();
            return;
        }
        const double Breeze=FMath::Sin(Cycle*1.7)+.41*FMath::Sin(Cycle*3.2+1.7);
        const FVector Offset(3*Breeze,2*Breeze,2.7*FMath::Sin(Cycle));
        Group.SetActorLocationAndRotation(Site.Center+Offset,FRotator(0,.15*Breeze,0));
    }
}
