#include "RogueliteOutpost.h"
#include "RogueliteOutpostArt.h"
#include "RogueliteProfile.h"

namespace Outpost
{
void FBlocks::Basin()
{
    Place();
    Layer=Horizon;
    // Endless shallow sea, islands of clean stepped strata, clear gaps below the broken roads.
    Box({0,0,-805},{31700,31700,128},Sea,.13);
    for (int32 I=0;I<144;++I)
    {
        const double A=Rand.FRandRange(0,6.2832f);
        const double Radius=Rand.FRandRange(5500,14700);
        const double H=Rand.FRandRange(680,1390);
        const double W=Rand.FRandRange(275,1180);
        const FVector P{Radius*FMath::Cos(A),Radius*FMath::Sin(A),H*.5-800};
        const uint32 Tone=I%2?0x1F324D:0x243C54;
        Box(P,{W,W*.8,H},Tone,.17,FRotator(0,I*51.,0));
        Box(P+FVector(0,0,H*.41),{W*.65,W*.56,H*.47},Tone,.17,FRotator(0,I*51.,0));
    }
    for (int32 S:{-1,1})
    {
        for (int32 I=0;I<18;++I)
        {
            const double L=(I-8.5)*157;
            const double Fall=Rand.FRandRange(460,980);
            const double Y=Rand.FRandRange(1050,1130);
            Box({L,S*Y,-51-Fall*.5},{167,241,Fall},I%2?Slate:Ink);
            Box({S*(Y+142),L*.885,-51-Fall*.5},{240,165,Fall},I%2?Ink:Slate);
        }
        for (int32 I=0;I<9;++I)
        {
            const double X=(I-4)*315.;
            Box({X,S*1199.,-45},{310,128,92},Slate);
            Box({S*1350.,X*.88,-45},{126,273,92},Flint);
            Box({X,S*1152.,33},{31,42,129},Bark);
            Box({S*1309.,X*.88,33},{42,31,129},Bark);
            if (I%2==0)
            {
                Lamp({X,S*1152.,130},.85);
                if (S<0 || I!=4) Lamp({S*1309.,X*.88,130},.85,Jade);
            }
        }
        for (double Z:{46.,82.})
        {
            Box({0,S*1152.,Z},{2600,18,15},Cedar);
            Box({S*1309.,0,Z},{18,2270,15},Cedar);
        }
        for (int32 I=0;I<16;++I)
        {
            const double X=Rand.FRandRange(-1510,1375), Y=Rand.FRandRange(1290,1630)*S;
            const double Z=Rand.FRandRange(-268,-10);
            Box({X,Y,Z-380},{345,382,760},Spruce);
            if (I%2==0) PineTree({X,Y,Z},Rand.FRandRange(315,700));
            else Box({X,Y,Z+65},{334,284,175},Pine);
        }
        for (int32 I=0;I<10;++I)
        {
            const double X=Rand.FRandRange(1520,2380)*S;
            const double Y=Rand.FRandRange(-1460,1420);
            if (S>0 && FMath::Abs(Y)<810) continue;
            const double Z=Rand.FRandRange(-545,-190);
            Box({X,Y,Z-370},{528,411,760},Slate);
            Box({X,Y,Z},{529,414,50},Pine);
            PineTree({X,Y,Z+20},Rand.FRandRange(348,730));
        }
    }
    Layer=Tide;
    for (int32 I=0;I<385;++I)
    {
        const double X=Rand.FRandRange(-8300,11900), Y=Rand.FRandRange(-10600,10600);
        Box({X,Y,-721},{Rand.FRandRange(26,127),Rand.FRandRange(83,525),8},I%4?Blue:Foam,I%4?.04:.33);
    }
    Layer=Village;
}

void FBlocks::Yard()
{
    Place();
    Layer=Village;
    constexpr uint32 Pavers[]={0x415060,0x475764,0x435766,0x465362,0x485363};
    // Fill the subpixel seams with mortar and joists of similar value. At
    // the title's viewing distance black gaps flickered through the boards.
    Box({0,0,-9},{2610,2262,14},0x354653,.03);
    for (int32 Side:{-1,1}) Box({0,Side*783.,-6},{2262,696,10},0x69473B,.04);
    for (int32 I=-7; I<=7; ++I)
        for (int32 J=-6;J<=6;++J)
        {
            const double X=I*174., Y=J*174.;
            if (FMath::Abs(J)>=3 && FMath::Abs(I)<=6)
            {
                for (int32 K=-1;K<2;++K)
                {
                    constexpr uint32 Boards[]={0x6C493F,0x865745,0x875239,0x885C44};
                    Box({X,Y+K*58.,-8},{172.4,56.65,18},Boards[Rand.RandRange(0,3)]);
                    if (K==1 && I%3==0) Box({X+65,Y+58,1},{6,6,1},Brass);
                }
            }
            else
            {
                Box({X,Y,-9},{172.4,172.4,19},Pavers[Rand.RandRange(0,4)]);
                if (Rand.FRand()<.16f)
                    Box({X+58,Y-41,.6},{24,10,.7},0x354759);
            }
        }
    for (int32 S:{-1,1})
    {
        Box({0,S*434.,1},{2212,15,3},Oak);
        Box({0,S*407.,1},{2212,3,2},Brass,.04);
        for (int32 I=0;I<9;++I)
        {
            const double X=(I-4)*265.;
            Box({X,S*409.,2},{14,14,2},Gold,.16,{0,45,0});
        }
        for (int32 I=0;I<10;++I)
        {
            const double X=-565.+I*169.;
            Box({X,S*118.,1},{165,7,2},Brass,.08);
            Box({X-27,S*136.,1},{115,6,2},Jade,.21);
        }
        for (double X:{-460.,-290.,550.,720.,890.})
            Beam({X-22,S*42.,2},{X+9,0,2},12,Gold,.28,1);
    }
    Ring({150,0,2},296,14,2,Ink,16);
    Ring({150,0,2.25},285,4,2,Brass,16,.075);
    Ring({150,0,2.25},252,7,2,Slate,16);
    for (int32 I=0;I<12;++I)
    {
        const FRotator A(0,I*30.,0);
        Box(A.RotateVector({266,0,0})+FVector(150,0,3),{24,10,2},Gold,.2,A);
    }
    // Hearth on the western jetty, clear of the arrival and the chase camera.
    const FVector FirePit(-1028,298,2);
    Ring(FirePit+FVector(0,0,23),107,42,45,Ink);
    Ring(FirePit+FVector(0,0,37),88,26,28,Flint);
    Ring(FirePit+FVector(0,0,26),54,49,22,Fire,10,1.8);
    for (int32 I=0;I<5;++I)
        Box(FirePit+FVector(0,0,55+7.*I),{135,30,20},Bark,0,{0,I*41.,0});
    Layer=Bonfire;
    Batches[Bonfire].Pivot=FirePit;
    for (int32 I=0;I<15;++I)
    {
        const double R=I<6?40:26;
        const double H=Rand.FRandRange(43,107)+(I<6?0:38);
        const FVector P=FRotator(0,I*137.,0).RotateVector(FVector(R,0,58+H*.5));
        Box(FirePit+P,{24,24,H},I<6?Fire:Glow,2.25,FRotator(6,I*137.,0));
    }
    Layer=Embers;
    for (int32 I=0;I<26;++I)
        Box(FirePit+FVector(Rand.FRandRange(-68,68),Rand.FRandRange(-55,55),Rand.FRandRange(135,358)),
            FVector(Rand.FRandRange(2,7)),I%2?Fire:Gold,2);
    Layer=Village;
}

void FBlocks::Gate()
{
    Place({1034,0,0});
    for (int32 S:{-1,1})
    {
        const double Y=218.*S;
        Box({0,Y,208},{105,111,416},Bark);
        for (double H:{44.,362.})
        {
            Box({0,Y,H},{143,147,86},Slate);
            Box({0,Y,H+35},{156,157,12},Brass);
            Box({-76,Y,H},{13,40,40},Gold,.34,{0,0,45});
        }
        for (double OffsetY:{-43.,43.}) Box({-55,Y+OffsetY,215},{7,7,238},Cedar);
        Box({-54,Y,212},{8,21,187},Brass,.16);
        Box({-61,Y,213},{7,10,145},Glow,.97);
        Beam({-4,Y,255},{-4,Y*.34,415},38,Oak);
        Beam({0,Y,271},{0,Y*1.75,447},38,Oak);
        Beam({0,S*364.,447},{0,S*364.,345},6,Bark);
        Lamp({0,S*364.,317},1.42);
        // A pair of red cloth tails outside the gate posts.
        Layer=Banners;
        for (int32 J=0;J<5;++J)
            Box({34.,S*(281.+J*9),309.}, {14,11,162.-J*13.},J%2?Ruby:0xD04B36,.08);
        Layer=Village;
    }
    Box({0,0,431},{129,845,62},Oak);
    Box({-66,0,430},{13,851,15},Brass);
    for (int32 I=0;I<3;++I)
    {
        const double W=921-I*68.;
        Box({0,0,472+I*24.},{199-I*47.,W,25},I==0?Teal:Indigo);
        for (int32 S:{-1,1}) Box({0,S*W*.5,480+I*24.},{194-I*47.,77,28},Brass);
    }
    Box({-95,0,443},{32,116,116},Slate,0,{0,0,45});
    const FVector H(-123,0,442);
    Layer=Dial;
    Batches[Dial].Pivot=Offset+H;
    for (int32 I=0;I<4;++I)
    {
        const FRotator Turn(0,0,I*90.+45);
        Box(H+Turn.RotateVector({0,44,0}),{17,11,91},Glow,.96,Turn);
    }
    Box(H,{23,49,49},Jade,1.45);
    Layer=Village;
    Ring({-68,0,5},114,13,6,Brass,12,.45);
    for (int32 I=0; I<3; ++I)
    {
        const bool bRecovered=(Progress.Stories&(1u<<I))!=0;
        const double Y=I*101.-101;
        Box({-62,Y,99},{33,61,61},Bark,0,{0,0,45});
        Box({-81,Y,99},{15,43,43},bRecovered?Jade:Gold,bRecovered?1.7:.27,{0,0,45});
    }
    Place();
}
}
