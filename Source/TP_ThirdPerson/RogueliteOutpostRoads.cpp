#include "RogueliteOutpostArt.h"
#include "RogueliteProfile.h"

namespace Outpost
{
void FBlocks::HorizonRoads(bool bRebuilding)
{
    Layer=Horizon;
    for (int32 Id=0; Id<3; ++Id)
    {
        const bool bRepaired=bRebuilding || !!(Progress.Stories&(1u<<Id));
        const uint32 Hue=Id==0?Jade:Id==1?Foam:Fire;
        const uint32 Rock=Id==0?0x355758:Id==1?0x364F70:0x493448;
        Place({1200,490.*(Id-1),0},(Id-1)*31.f);
        for (int32 I=0;I<15;++I)
        {
            if (bRebuilding && I>=4 && I<=8) continue;
            const bool bBroken=!bRepaired && I>3 && I<9;
            const double X=I*237.+170.;
            if (bBroken)
            {
                if (I%2==0)
                    Box({X,(I-5)*93.,-118-I*47.},{141,246,76},Rock,0,{13.*I,0,11.*I});
                continue;
            }
            const double Z=I*17.-38;
            Box({X,0,Z},{241,391,91},Rock);
            for (int32 S:{-1,1})
            {
                Box({X,S*181.,Z+63},{242,19,39},Brass);
                Box({X,S*191.,Z+69},{214,6,11},Hue,bRepaired?.81:.05);
                if (I%3==0)
                {
                    Box({X,S*164.,Z+108},{47,46,186},Slate);
                    Box({X,S*164.,Z+202},{59,57,29},Brass);
                    if (bRepaired || !I) Lamp({X,S*164.,Z+266},1.76,Hue);
                }
            }
            if (I%3==0)
            {
                Box({X,0,Z*.5-395},{209,286,Z+785},Rock);
                Box({X,0,Z-91},{315,370,144},Slate);
            }
        }
        for (int32 I=0;I<39;++I)
        {
            const double X=Rand.FRandRange(3450,5720);
            const double Y=Rand.FRandRange(-945,945);
            const double Z=Rand.FRandRange(-140,345);
            Box({X,Y,Z*.5-437},{Rand.FRandRange(350,680),Rand.FRandRange(330,668),Z+874},Rock);
        }
        Box({4496,0,224},{1690,1646,265},Rock);
        if (Id==0) // West gate. Reclaimed stone, a broken lintel and warm windows.
        {
            for (int32 I=0;I<14;++I)
            {
                const double S=I%2?-1.:1.;
                PineTree({Rand.FRandRange(3600,5200),S*Rand.FRandRange(470,910),210},Rand.FRandRange(415,1127));
            }
            for (double S:{-1.,1.})
            {
                const double Y=S*365.;
                for (int32 J=0;J<6;++J)
                    Box({4300,Y,365.+J*198},{341,315,194},J%2?0x455D5D:0x536E65,.05);
                Box({4300,Y,1412},{395,421,122},Cedar);
                Box({4122,Y,926},{30,45,927},Jade,bRepaired?.78:.18);
                Box({4307,S*436,1563},{475,692,231},0x627A6E,.04);
                Box({4317,S*512,1705},{373,620,99},Pine);
                for (int32 I=0;I<5;++I)
                {
                    const double Fall=Rand.FRandRange(96,453);
                    Box({4045,Y+S*I*66,1640-Fall*.5},{54,57,Fall},I%2?Leaf:Pine);
                }
            }
            Box({4298,0,1254},{85,194,194},Jade,bRepaired?1.93:.24,{0,0,45});
        }
        if (Id==1) // Layered aqueduct, falling curtains and the mill.
        {
            for (int32 I=0;I<5;++I)
            {
                const double Y=(I-2)*408.;
                Box({5160,Y,749},{360,157,1138},Blue);
                Box({5160,Y,1316},{397,399,112},Indigo);
                Box({5160,Y,1394},{411,410,54},Foam,bRepaired?.97:.23);
                if (I<4)
                {
                    Box({5131,Y+205,602},{53,204,1332},Teal,.14);
                    Box({5096,Y+168,631},{26,28,1449},Pale,.62);
                }
            }
            Box({4380,0,390},{450,1120,76},Teal,.07);
            for (int32 I=0;I<5;++I)
                Box({4420+I*80.,-773,-24},{76,148,943},I%2?Teal:Foam,.26);
            // Rotation is about the Y axle. The rim shares one rigid instanced group.
            const FVector Center(4234,445,843);
            Beam({4234,203,843},{4234,762,843},132,Brass);
            // The shaft bears on both sides of the wheel. The outer brace
            // stays below the rim's upper arc so the buckets remain legible.
            for (const double Side:{241.,707.})
            {
                for (const double Sign:{-1.,1.})
                {
                    const FVector Foot(4234+Sign*224,Side,356);
                    Box(Foot,{162,122,122},Flint);
                    Beam(Foot+FVector(0,0,54),{4234,Side,841},68,Cedar);
                }
                Box({4234,Side,825},{184,74,145},Oak);
                Box({4234,Side,907},{192,85,28},Brass,.09);
            }
            Box({4234,776,843},{86,32,86},Indigo,.07,{0,0,0});
            Box({4234,802,843},{58,24,58},bRepaired?Foam:Brass,bRepaired?.73:.08,{45,0,0});
            Box({4908,445,1198},{503,231,65},Slate);
            for (const double Side:{344.,546.})
                Box({4908,Side,1261},{503,33,92},Brass);
            Box({4908,445,1245},{502,170,34},bRepaired?Foam:Teal,bRepaired?.4:.075);
            if (bRepaired)
            {
                // Spill onto the descending bank and return to the mill race.
                for (int32 I=0;I<6;++I)
                {
                    const double Y=361.+I*33;
                    Beam({4660,Y,1243},{4565,Y,1135},32,I%3==0?Foam:Teal,.32);
                    Beam({4565,Y,1135},{4690,Y,903},34,I%3==0?Pale:Foam,.32);
                    Beam({4690,Y,903},{4610,Y,386},34,I%3==0?Foam:Teal,.27);
                }
                Box({4516,405,410},{355,396,54},Teal,.14);
                Box({4557,415,433},{215,232,35},Foam,.42);
            }
            Layer=Wheel;
            Batches[Wheel].Pivot=Offset+Angle.RotateVector(Center);
            for (int32 I=0;I<16;++I)
            {
                auto Point=[&](int32 J){return Center+FRotator(J*22.5,0,0).RotateVector({449,0,0});};
                Beam(Point(I),Point(I+1),67,Cedar);
                Beam(Center,Point(I),38,Bark);
                Box(Point(I),{77,172,67},I%2?Brass:Oak,0,{I*22.5,0,0});
            }
            Layer=Horizon;
        }
        if (Id==2) // Foundry stacks and furnace windows.
        {
            for (int32 I=0;I<5;++I)
            {
                const double X=I%2?4115.:4710.;
                const double Y=(I-2)*298.;
                const double H=I==2?1825:I%2?1005:1467;
                Box({X,Y,H*.5+230},{278,243,H},I%2?Plum:Bark);
                for (int32 J=0;J<4;++J)
                {
                    const double Z=H*(J+1)*.246+224;
                    Box({X,Y,Z},{325,292,62},Ink);
                    Box({X-164,Y,Z-47},{19,258,35},Fire,bRepaired?.3:1.25);
                    Box({X-147,Y,Z-161},{25,69,146},Fire,bRepaired?.35:1.54);
                }
                Box({X,Y,H+264},{344,337,66},Brass);
                if (!bRepaired)
                {
                    Layer=Embers;
                    for (int32 J=0;J<11;++J)
                        Box({X+Rand.FRandRange(-114,141),Y+Rand.FRandRange(-68,141),H+398+J*29.},
                            FVector(Rand.FRandRange(7,22)),I%2?Glow:Fire,1.63);
                    Layer=Horizon;
                }
            }
            for (double Y:{-612.,-320.,320.,612.})
            {
                Beam({3586,Y,-603},{4087,Y,630},85,Oak);
                Beam({3540,Y,-603},{4051,Y,630},37,Fire,.79);
            }
        }
    }
    Place();
    Layer=Village;
}

void FBlocks::Night()
{
    Layer=Horizon;
    // A stepped full moon cut from a single warm palette, floating above the water.
    const FVector Moon(12430,2690,2472);
    constexpr int32 HalfWidths[]={4,6,7,8,9,9,10,10,10,10,10,10,10,10,9,9,8,7,6,4};
    for (int32 I=0;I<20;++I)
    {
        const double W=HalfWidths[I]*113.;
        Box(Moon+FVector(0,0,(I-9.5)*56.),{74,W,56.8},I<5?0xFFD595:0xFFF7D8,1.24);
    }
    Box(Moon+FVector(-40,208,123),{16,226,85},0xFFE7B4,1.14);
    Box(Moon+FVector(-40,281,57),{16,105,124},0xFFE7B4,1.14);
    for (int32 I=0;I<624;++I)
    {
        const double Theta=Rand.FRandRange(-3.14159f,3.14159f);
        const double Z=Rand.FRandRange(.086f,.94f);
        const double R=12928*FMath::Sqrt(1-Z*Z);
        const FVector At(R*FMath::Cos(Theta),R*FMath::Sin(Theta),12928*Z);
        const double Width=Rand.FRandRange(5,26);
        if (FVector::Dist(At,Moon)<899) continue;
        Box(At,FVector(Width),I%4?Foam:Linen,.91);
        if (I%18==0)
        {
            Box(At,{8,17,106},Linen,1.83);
            Box(At,{8,73,12},Linen,1.83);
        }
    }
    for (int32 I=0;I<32;++I)
    {
        const double Theta=Rand.FRandRange(0,6.2832f);
        const FVector P(9830*FMath::Cos(Theta),9830*FMath::Sin(Theta),Rand.FRandRange(1320,3190));
        const double Length=Rand.FRandRange(510,2130);
        Box(P,{110,Length,39},0x758ABD,.25,{0,FMath::RadiansToDegrees(Theta),0});
        Box(P+FVector(-18,152,54),{104,Length*.65,69},0x758ABD,.22,{0,FMath::RadiansToDegrees(Theta),0});
    }
    Layer=Glints;
    for (int32 I=0;I<112;++I)
    {
        const double Y=Rand.FRandRange(478,1750)*(I%2?1:-1);
        Box({Rand.FRandRange(-1445,1920),Y,Rand.FRandRange(34,554)},FVector(Rand.FRandRange(2,5)),I%2?Glow:Jade,1.43);
    }
    Layer=Village;
}
}
