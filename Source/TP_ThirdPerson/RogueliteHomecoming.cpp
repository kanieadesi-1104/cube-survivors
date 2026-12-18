#include "RogueliteFinale.h"
#include "RogueliteJourney.h"
#include "RogueliteOutpostArt.h"

namespace Homecoming
{
    using namespace Outpost;

    // The surveyor appears twice in the same armour. Transfer the helmet
    // into the right hand in one continuous motion, using a free elbow.
    void Surveyor(FBlocks& A,FVector P,const ARoguelitePlayerCharacter& Hero,double Reach,double Remove,double SetDown,double Heat,double Release=0)
    {
        const bool Gun=Hero.GetRole()==ERogueliteRole::Gunner;
        const uint32 Coat=Gun?0x278B78:0x246684;
        const uint32 Scarf=Gun?Gold:0xDE5337;
        const uint32 Face=0xDC935B;
        const double Lean=8*SetDown+8*Reach;
        const FVector Head=P+FVector(Lean,0,141-4*SetDown);
        for (double S:{-1.,1.})
        {
            A.Box(P+FVector(2,S*14,15),{37,23,30},Ink);
            A.Box(P+FVector(0,S*14,44),{25,22,39},Slate);
            A.Box(P+FVector(Lean*.5,S*32,107),{37,19,18},Coat);
            A.Box(P+FVector(Lean*.5,S*32,114),{39,22,6},Brass,.05);
        }
        A.Box(P+FVector(Lean*.5,0,87),{42,51,59},Coat,.02,{-Lean,0,0});
        A.Box(P+FVector(2,0,63),{46,53,11},Bark);
        A.Box(P+FVector(25,0,63),{6,15,13},Gold,.15);
        A.Box(P+FVector(Lean,0,116),{48,60,15},Scarf);
        A.Box(P+FVector(-24,-10,80),{8,19,77},Scarf,.02,{-5,0,0});
        A.Box(Head,{40,43,42},Face);
        A.Box(Head+FVector(-3,0,19),{47,49,13},Bark);
        A.Box(Head+FVector(-17,0,6),{15,49,32},Bark);
        for (double S:{-1.,1.})
        {
            A.Box(Head+FVector(20,S*11,0),{5,6,9},Ink);
            A.Box(Head+FVector(-7,S*22,9),{19,6,20},Bark);
        }
        const FVector Hat=FMath::Lerp(Head+FVector(0,0,4+Remove*49),P+FVector(49,66,108),SetDown);
        A.Box(Hat+FVector(0,0,20),{53,55,12},Coat,.04);
        A.Box(Hat+FVector(-21,0,-1),{12,55,42},Coat);
        A.Box(Hat+FVector(4,0,27),{48,10,7},Gold,.15);
        for (double S:{-1.,1.})
        {
            A.Box(Hat+FVector(1,S*25,-3),{49,7,37},Coat);
            A.Box(Hat+FVector(2,S*29,2),{35,3,4},Gold,.1);
            A.Box(Hat+FVector(26,S*21,-3),{7,9,37},Coat);
        }
        A.Box(Hat+FVector(26,0,10),{9,55,8},Brass,.19);
        A.Box(Hat+FVector(27,0,-12),{7,52,13},Ink,.07);
        A.Box(Hat+FVector(26,0,0),{6,43,11},Ink);
        A.Box(Hat+FVector(30,0,0),{2,33,4},Pale,.37+Heat*.67);
        for (double S:{-1.,1.})
        {
            const FVector Shoulder=P+FVector(Lean*.5,S*34,104);
            const FVector Rest=P+FVector(31,S*36,64);
            const FVector Grip=P+FVector(79,S*21,103);
            const FVector Palm=S>0 ? FMath::Lerp(FMath::Lerp(Rest,Grip,Reach),Hat+FVector(0,29,4),FMath::Clamp(8*Remove,0.,1.)*(1.-Release)) :
                FMath::Lerp(Rest,Grip,Reach);
            const FVector Elbow=FMath::Lerp(Shoulder,Palm,.5)+FVector(-10,S*(12+6*Remove),-18+12*Remove);
            A.Beam(Shoulder,Elbow,21,Coat);
            A.Beam(Elbow,Palm,18,Slate);
            A.Box(Palm,{18,17,17},Bark);
        }
        // Three separate sockets lose their charge as the machine goes quiet.
        for (int32 I=0;I<3;++I)
        {
            const FVector At=P+FVector(-22+Lean*.5,12,71+I*14.);
            const double Charge=FMath::Clamp(Heat*3-I,0.,1.);
            A.Box(At,{7,12,12},Ink);
            A.Box(At-FVector(4,0,0),{4,8,8},Charge>.1?Pale:Slate,Charge*1.8);
        }
        // A blackened edge remains on the weapon all the way back to camp.
        const FVector Rack=P+FVector(-34,-21,92);
        if (Gun)
        {
            const double L=Hero.GetWeaponIndex()==3?49:99;
            A.Box(Rack,{15,15,L},Slate,.06,{0,0,-8});
            A.Box(Rack+FVector(0,-10,15),{13,38,15},Bark);
            A.Box(Rack+FVector(0,6,L*.4),{17,15,13},Ink);
            A.Box(Rack+FVector(0,8,-8),{17,6,21},Brass);
        }
        else
        {
            const double L=Hero.GetWeaponIndex()==1?54:125;
            A.Beam(Rack-FVector(0,12,L*.45),Rack+FVector(0,16,L*.43),12,Silver,.08,19);
            A.Box(Rack+FVector(0,13,L*.29),{14,42,7},Brass);
            A.Box(Rack+FVector(0,17,L*.42),{12,12,29},Oak);
            for (int32 I=0;I<3;++I) A.Box(Rack+FVector(0,-9+I*2.,-L*.34+I*7),{14,12,5},Ink);
        }
    }

    void JoinBridges(FBlocks& Art,float Time)
    {
        for (int32 Id=0;Id<3;++Id)
        {
            const uint32 Tone=Id==0?Jade:Id==1?Foam:Fire;
            const uint32 Pier=Id==0?0x355758:Id==1?0x364F70:0x493448;
            Art.Place({1200,490.*(Id-1),0},(Id-1)*31.f);
            for (int32 I=4;I<=8;++I)
            {
                const float At=3.56f+(8-I)*.27f+(Id==1?0:Id==0?.61f:1.12f);
                const double Q=FMath::SmoothStep(At,At+.63f,Time);
                const double X=I*237.+170.;
                const double Z=I*17.-38.-(1-Q)*(550.+I*21.)+16*FMath::Sin(UE_DOUBLE_PI*Q);
                Art.Box({X,0,Z},{241,391,91},Pier);
                for (double S:{-1.,1.})
                {
                    Art.Box({X,S*181,Z+63},{242,19,39},Brass);
                    Art.Box({X,S*191,Z+70},{214,6,13},Tone,.05+.85*Q);
                    Art.Box({X,S*134,Z+47},{214,9,5},Tone,.13+Q*.95);
                    if (I==6)
                    {
                        Art.Box({X,S*165,Z+108},{47,46,186},Slate);
                        Art.Lamp({X,S*165,Z+270},1.76,Tone);
                    }
                }
                if (I==6) Art.Box({X,0,Z-421},{209,286,821},Pier);
            }
        }
        Art.Place();
    }
}

void ARogueliteFinale::Reconnect(Outpost::FBlocks& Art,float Time)
{
    using namespace Outpost;
    const bool Motion=!Viewer->Controls.bLowFlash && Viewer->Controls.Shake>0.f;
    Homecoming::JoinBridges(Art,Time);
    if (Time<3.42f)
    {
        // The last wedge drops into a slot in the axis. Plates and locks
        // settle independently, then the beacon contracts to a dark prism.
        const FVector Axis(2680,0,1570);
        Art.Place(Axis);
        const double Drop=FMath::SmoothStep(.42f,1.04f,Time);
        const double Quiet=FMath::SmoothStep(1.22f,2.63f,Time);
        const double Reach=1-FMath::SmoothStep(1.09f,2.25f,Time);
        const double Spin=68*(1-FMath::Square(1.-FMath::Min(1.,Time*.59)));
        Art.Box({0,0,-109},{340,340,148},Ink);
        Art.Box({0,0,-30},{389,371,61},Slate);
        for (int32 I=0;I<16;++I)
        {
            const FRotator R(0,22.5*I,0);
            const float At=.49f+I*.074f;
            const double Fall=(1.-FMath::SmoothStep(At,At+.42f,Time))*(I%2?74:113);
            const FVector T=R.RotateVector({229,0,-33-Fall});
            Art.Box(T,{139,91,65},I%2?Flint:Slate,.05,R);
            Art.Box(T+R.RotateVector({22,0,33}),{79,10,5},Gold,.73*(1.-Quiet),R);
            Art.Box(T+R.RotateVector({58,0,39}),{16,72,17},Brass,.09,R);
        }
        Art.Ring({0,0,11},92,17,19,Brass,16);
        Art.Ring({0,0,57},47,9,11,Pale,12,1.96*(1-Quiet));
        for (int32 I=0;I<6;++I)
        {
            const FRotator R(0,Spin+60*I,0);
            const FVector T=R.RotateVector({67+75*Quiet,0,62-43*Quiet});
            const FRotator Tilt(-52*Quiet,R.Yaw,0);
            Art.Box(T,{26,36,119},Indigo,.05,Tilt);
            Art.Box(T+Tilt.RotateVector({14,0,18}),{6,21,53},Brass,.14,Tilt);
            Art.Box(T+Tilt.RotateVector({17,0,18}),{5,8,49},Quiet>.87?Ink:Fire,1.15*(1-Quiet),Tilt);
        }
        const double Core=64.-Quiet*26.;
        Art.Box({0,0,162-Quiet*97},{Core,Core,Core},Quiet>.88?Ink:Glow,2.3*(1.-Quiet),{35,Spin*1.52,45});
        Art.Box({-107,-35,32},{58,54,64},Flint);
        Art.Box({-107,-35,64},{62,61,9},Brass);
        Art.Box({-107,-35,98-28*Drop},{30,18,56},Gold,1.15-.84*Quiet);
        Homecoming::Surveyor(Art,{-182,-35,0},*Traveller.Get(),Reach,0.,0.,1.-Quiet);
        const double Tremor=Motion?Viewer->Controls.Shake*FMath::Sin(Time*47.)*FMath::Sin(UE_DOUBLE_PI*Quiet)*2.:0.;
        const double Pan=Motion?Time/3.42:0.;
        Camera(Axis+FVector(-411-132*Pan,310+151*Pan,216+74*Pan+Tremor),Axis+FVector(-76,0,94),56);
        Captions->Subtitle=Time<1.33f?TEXT("归零机枢  ·  复位中止。"):TEXT("向导  ·  等一下。听。");
        Cue(.91f,TEXT("Wedge"),.73f);
        Cue(1.57f,TEXT("ReloadDone"),.39f);
        Cue(2.16f,TEXT("BurstEnd"),.42f);
    }
    else
    {
        // A pulse travels down the mill race as the axle starts. The first
        // metre of free fall accelerates. Droplets then follow ballistic arcs.
        Art.Place({1200,0,0});
        const double Flow=FMath::Max(0.,Time-3.51);
        for (int32 I=0;I<18;++I)
        {
            const double U=FMath::Frac(Flow*.94+I/18.);
            const double V=U*U;
            const FVector At=V<.43 ? FMath::Lerp(FVector(4560,0,1146),FVector(4716,0,885),V/.43):
                FMath::Lerp(FVector(4716,0,885),FVector(4646,0,448),(V-.43)/.57);
            Art.Box(At+FVector(-13,363+33.*(I%6),0),{15,18,24+26*V},Pale,.8);
            const double T=FMath::Frac(Flow*1.51+I*.38197);
            Art.Box({4547-147*T,439+((I*73)%137-68)*(1+1.3*T),452+338*T-365*T*T},
                FVector(11+(I%3)*5),I%2?Pale:Foam,.58);
        }
        Art.Place();
        const double Pull=Motion?FMath::SmoothStep(3.43f,7.86f,Time):.69;
        const FVector Eye=FMath::Lerp(FVector(3795,2147,1527),FVector(-1289,4264,3210),Pull);
        const FVector Look=FMath::Lerp(FVector(5172,281,737),FVector(1930,0,297),Pull);
        Camera(Eye,Look,54+14*Pull,LastFrame<3.42f);
        Captions->Subtitle=Time<5.35f?TEXT("修理师  ·  水车……它又转起来了。"):TEXT("记录员  ·  三座桥都亮了。所有人，点灯！");
        Cue(3.75f,TEXT("Mechanic"),.62f);
        Cue(4.17f,TEXT("ReloadDone"),.34f);
        Cue(4.94f,TEXT("ReloadDone"),.38f);
        Cue(5.52f,TEXT("Keeper"),.63f);
        Cue(6.48f,TEXT("Wedge"),.42f);
    }
}

void ARogueliteFinale::Table(Outpost::FBlocks& Art,float Time)
{
    using namespace Outpost;
    const auto& Record=RogueJourney::Get(this)->Active;
    const bool Pan=!Viewer->Controls.bLowFlash && Viewer->Controls.Shake>0.f;
    Homecoming::JoinBridges(Art,8.f);
    const FVector Workshop(-455,0,2);
    Art.Place(Workshop);
    const double Lift=FMath::SmoothStep(.41f,1.31f,Time);
    const double Lower=FMath::SmoothStep(1.41f,2.5f,Time);
    const double Press=FMath::SmoothStep(2.48f,2.83f,Time)-FMath::SmoothStep(3.11f,3.84f,Time);
    const double Release=FMath::SmoothStep(2.56f,3.09f,Time);
    Homecoming::Surveyor(Art,{-109,0,0},*Traveller.Get(),0,Lift,Lower,0,Release);
    Art.Figure({114,0,0},Indigo,5);
    Art.Box({0,0,80},{145,179,10},Cedar);
    for (double S:{-1.,1.})
    {
        Art.Box({0,S*83,72},{137,11,15},Brass);
        for (double Q:{-1.,1.}) Art.Box({Q*55,S*70,36},{15,14,72},Bark);
    }
    Art.Box({5,-17,85.8},{116,116,1.4},Linen,.07);
    // Three folds of the traveller's own chart. Scale each area to its
    // occupied cells so an optional detour changes the marks on the table.
    const uint32 Inks[]={Teal,Blue,Ruby};
    for (int32 Area=1;Area<=3;++Area)
    {
        const double Row=-20.+(Area-2)*34.;
        if (Area>1) Art.Box({4,Row-17,86.6},{106,.8,.45},Brass);
        FBox2D Bounds(ForceInit);
        for (const FSurveyStop& Stop:Record.Stops)
            if (Stop.Floor==Area) Bounds+=FVector2D(Stop.Grid.X,Stop.Grid.Y);
        if (!Bounds.bIsValid) continue;
        const auto Origin=Bounds.GetCenter();
        const auto Span=Bounds.GetSize();
        // Fit the long axis of a district along its own strip of parchment.
        // Most northbound routes would otherwise collapse into a few pixels.
        const bool Rotate=Span.Y>Span.X;
        const double DX=FMath::Min(24.,82./FMath::Max(1.,Rotate?Span.Y:Span.X));
        const double DY=FMath::Min(13.,22./FMath::Max(1.,Rotate?Span.X:Span.Y));
        FVector Last=FVector::ZeroVector;
        bool bFirst=true;
        for (const FSurveyStop& Stop:Record.Stops)
        {
            if (Stop.Floor!=Area) continue;
            const double X=Stop.Grid.X-Origin.X;
            const double Y=Stop.Grid.Y-Origin.Y;
            const FVector At(-3.+(Rotate?Y:X)*DX,Row+(Rotate?-X:Y)*DY,87.2);
            if (!bFirst) Art.Beam(Last,At,1.9,Inks[Area-1],.08,1.);
            const bool bGuard=Stop.Has(FSurveyStop::Guardian);
            const double Width=bGuard?6.:Stop.Has(FSurveyStop::Branch)?3.:4.4;
            Art.Box(At+FVector(0,0,.5),{Width,Width,1.7},bGuard?Gold:Indigo,.16,{0,45,0});
            Last=At;
            bFirst=false;
        }
    }
    // Lift the die before drawing the hand away, so the last inked route
    // remains completely visible during the final hold.
    const double Withdraw=FMath::SmoothStep(3.28f,3.97f,Time);
    const FVector Stamp(42+28*Withdraw,17+42*Withdraw,120-29*Press+5*Withdraw);
    Art.Box(Stamp,{23,22,8},Brass,.07);
    Art.Box(Stamp+FVector(0,0,11),{13,12,19},Bark);
    Art.Box(Stamp+FVector(0,0,20),{19,16,7},Ruby);
    const FVector Palm=Stamp+FVector(1,0,17);
    const FVector Elbow=FMath::Lerp(FVector(109,34,107),Palm,.5)+FVector(4+14*Withdraw,13,5-19*Withdraw);
    Art.Beam({109,34,107},Elbow,17,Indigo);
    Art.Beam(Elbow,Palm,15,Indigo);
    Art.Box(Stamp+FVector(4,0,17),{19,19,15},0xEBA574);
    if (Time>=2.81f)
    {
        Art.Box({42,17,87.5},{18,18,1.8},Ruby,.11,{0,45,0});
        Art.Box({42,17,88.5},{8,8,1.8},Gold,.43,{0,45,0});
    }
    const double Q=Pan?FMath::SmoothStep(0.f,4.34f,Time):.74;
    Camera(Workshop+FVector(-62+60*Q,436-418*Q,232+148*Q),Workshop+FVector(-6+4*Q,-7-12*Q,122-30*Q),55,LastFrame<7.75f);
    Captions->Subtitle=Time<2.83f?TEXT("记录员  ·  头盔搁这儿吧。我来压印航图。"):TEXT("记录员  ·  这一次，地图上有了回家的路。");
    if (Time>=2.83f) Captions->Notes=FString::Printf(TEXT("航图已收录    /    种子 %d      路线触发 %d 次"),Record.Seed,Record.Triggers);
    Cue(8.19f,TEXT("Keeper"),.71f);
    Cue(10.19f,TEXT("Swap"),.58f);
    Cue(10.57f,TEXT("Trade"),.85f);
    Cue(11.44f,TEXT("Map"),.39f);
}
