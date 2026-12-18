#include "RogueliteOutpostArt.h"
#include "RogueliteOutpost.h"
#include "RogueliteProfile.h"

namespace Outpost
{
void FBlocks::Figure(FVector Foot,uint32 Coat,int32 Job)
{
    auto Block=[&](FVector Local,FVector Size,uint32 Tint,double Light=0,FRotator R=FRotator::ZeroRotator)
    {
        Box(Foot+Local,Size,Tint,Light,R);
    };
    const uint32 Skin=Job==4?0xB8734E:0xEBA574;
    const uint32 Hair=Job==3?0x2C253B:Job==4?Bark:Silver;
    for (double S:{-1.,1.})
    {
        Block({-5,S*14,11},{34,23,22},Ink);
        Block({0,S*14,38},{24,21,39},Slate);
        Block({0,S*36,94},{23,21,39},Coat);
        Block({-14,S*36,73},{43,19,21},Cedar);
        Block({-39,S*36,73},{16,16,18},Skin);
    }
    Block({0,0,82},{37,52,67},Coat);
    Block({-21,0,82},{6,12,67},Linen);
    Block({0,0,63},{41,57,10},Bark);
    Block({-23,7,64},{6,11,11},Brass);
    Block({2,0,135},{45,46,47},Skin);
    Block({4,0,160},{52,50,15},Hair);
    Block({21,0,136},{16,48,45},Hair);
    for (double S:{-1.,1.})
    {
        Block({-21,S*11,135},{4,5,9},Ink);
        Block({0,S*23,149},{49,6,20},Hair);
    }
    if (Job==3) // The guide has a split scarf and a crested cap.
    {
        Block({0,0,113},{48,59,17},Ruby);
        Block({-17,-24,89},{27,16,51},Ruby);
        Block({-6,0,157},{62,56,8},Indigo);
        Block({0,0,169},{46,49,16},Teal);
        Block({-24,0,168},{6,13,13},Gold,.3,{0,0,45});
        Block({30,0,123},{17,21,64},Hair);
    }
    else if (Job==4) // Brass goggles and a leather forging apron.
    {
        Block({2,0,110},{52,46,18},Bark);
        Block({-24,0,121},{15,40,17},Bark);
        Block({-24,1,69},{12,45,60},Bark);
        for (double S:{-1.,1.})
        {
            Block({-29,S*14,154},{13,22,22},Brass);
            Block({-37,S*14,154},{5,14,14},Pale,.27);
        }
    }
    else
    {
        Block({0,0,113},{49,55,11},Indigo);
        Block({19,0,173},{23,26,23},Hair);
        Block({-26,0,135},{4,33,3},Brass);
        Block({-29,11,135},{4,12,16},Foam,.18);
        Block({-36,-35,86},{16,33,33},Linen,0,{22,0,0});
        Block({-40,-35,86},{12,36,36},Teal,0,{22,0,0});
    }
}

void FBlocks::Cabin(int32 Id)
{
    const FVector At=ARogueliteOutpost::Station(Id);
    Place({At.X,At.Y,0},Id%2?-90:90);
    const uint32 Color=Id==3?Teal:Id==4?Ruby:Id==5?Blue:Plum;
    Layer=Village;
    if (Id==6)
    {
        // Observation plinth, engraved medal sockets and a long brass telescope.
        Ring({0,0,13},119,31,25,Brass,8);
        Box({0,0,42},{139,154,82},Slate);
        Box({0,0,89},{156,167,17},Brass);
        Box({0,0,126},{26,25,72},Oak);
        Beam({-6,86,135},{17,-110,203},39,Gold);
        Beam({17,-81,193},{22,-135,212},54,Bark);
        Beam({22,-135,212},{25,-146,216},47,Pale,.9);
        for (int32 I=0;I<6;++I)
        {
            const double Y=I*46.-115;
            const bool bEarned=!!(Progress.Trials&(1u<<I));
            Box({112,Y,102},{31,40,200},Oak);
            Box({94,Y,164},{9,26,26},bEarned?Gold:Slate,bEarned?.49:0,{0,0,45});
        }
        for (double S:{-1.,1.})
        {
            Box({67,S*176,92},{36,36,184},Cedar);
            Lamp({67,S*176,222},1.23,Jade);
        }
        Place();
        return;
    }
    const bool bForge=Id==4;
    Box({131,0,19},{268,475,38},Bark);
    Box({212,0,140},{31,464,268},Oak);
    for (int32 I=-5;I<=5;++I)
        Box({189,42.*I,148},{16,39,231},I%2?Cedar:Oak);
    for (double S:{-1.,1.})
    {
        Box({39,S*203,143},{34,39,280},Bark);
        Box({39,S*203,50},{54,54,93},Slate);
        Box({39,S*203,96},{51,50,11},Brass);
        Beam({42,S*205,190},{44,S*105,288},25,Oak);
        Beam({-62,S*176,288},{-62,S*176,233},5,Bark);
        Lamp({-62,S*176,212},1.14,Id==5?Foam:Glow);
    }
    Box({67,0,280},{348,498,27},Bark);
    for (int32 I=0;I<6;++I)
    {
        const double H=306.+I*13;
        Box({I*61.-75,0,H},{71,529,22},I%2?Color:Indigo);
        for (double S:{-1.,1.}) Box({I*61.-75,S*261,H+9},{74,16,16},Brass);
    }
    for (int32 I=0;I<9;++I)
        Box({-102,54.*(I-4),276},{12,52,48.-(I%3)*8.},I%2?Color:0xF1C290);
    Box({-14,0,50},{83,312,95},Oak);
    Box({-17,0,99},{105,352,19},Cedar);
    Box({-62,0,55},{8,310,39},Color);
    Box({-68,0,55},{7,26,26},Gold,.41,{0,0,45});
    Figure({80,42,37},Color,Id);
    if (Id==3)
    {
        // The physical map has three bright pins matching the bridge order.
        Box({153,-70,173},{18,197,142},Bark);
        Box({141,-70,173},{9,178,128},Linen);
        Box({134,-64,167},{5,129,24},Teal);
        Box({134,-105,194},{5,32,54},Pine);
        for (int32 I=0;I<3;++I)
        {
            Box({127,I*53.-119,I*16.+151},{11,17,17},I==0?Leaf:I==1?Blue:Ruby,1,{0,0,45});
            Box({-19,I*30.-135,114},{84,19,16},Linen);
        }
    }
    else if (bForge)
    {
        Box({152,-114,107},{121,137,154},Slate);
        Box({82,-114,110},{23,110,101},Ink);
        Box({66,-114,93},{24,94,56},Fire,1.4);
        Box({63,-114,83},{30,64,34},Glow,2.1);
        for (int32 I=0;I<4;++I)
            Box({53,I*23.-147,104},{10,8,85},Bark);
        Box({173,-114,308},{99,121,272},Slate);
        Box({173,-114,449},{112,142,25},Ink);
        Box({-22,-102,125},{33,55,38},Ink);
        Box({-21,-115,148},{58,112,18},Flint);
        Beam({-26,111,118},{-16,17,118},9,Bark);
        Box({-22,17,124},{32,24,26},Slate);
        const int32 Owned=FPlatformMath::CountBits(Progress.Blueprints);
        for (int32 I=0;I<12;++I)
        {
            const FVector Rack(140,106+26.*(I%4),115+(I/4)*53.);
            Box(Rack,{45,11,32},I<Owned?Gold:Ink,I<Owned?.22:0);
        }
    }
    else
    {
        constexpr uint32 Covers[]={Ruby,Brass,Teal,Linen,Indigo,Leaf,Plum};
        for (int32 I=0;I<4;++I)
        {
            const double Z=62+I*51.;
            Box({156,0,Z},{63,397,13},Bark);
            for (int32 J=0;J<21;++J)
            {
                const double H=Rand.FRandRange(21,38);
                Box({136,18.*(J-10),Z+6+H*.5},{35,16,H},Covers[Rand.RandRange(0,6)]);
            }
            Box({-14,-90,114+I*12.},{52,69,11},Covers[I],0,{0,I*6.,0});
        }
    }
    Place();
}

void FBlocks::Gear()
{
    for (int32 I=0;I<2;++I)
    {
        const FVector Rack=ARogueliteOutpost::Station(I);
        Place({Rack.X,Rack.Y,0});
        Box({0,0,22},{154,142,44},Ink);
        Box({0,0,55},{131,115,55},Oak);
        Box({0,0,81},{158,143,13},Cedar);
        Box({0,0,89},{138,131,6},I?Blue:Teal,.3);
        for (double S:{-1.,1.})
        {
            Box({-68,S*51,60},{9,15,46},Brass);
            Box({47,S*52,129},{13,15,99},Bark);
        }
        Box({47,0,154},{18,122,16},Cedar);
        Box({-69,0,55},{6,26,26},I?Foam:Jade,.53,{0,0,45});
    }
    Place();
}
}
