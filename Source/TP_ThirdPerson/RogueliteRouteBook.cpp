#include "RogueliteRouteBook.h"
#include "RogueliteJourney.h"
#include "RogueliteSlateArt.h"

namespace RogueUI
{
    void RouteBook(ARoguelitePlayerController& PC,const FExpeditionRecord& Record,TFunction<void()> Back)
    {
        if (Record.Stops.IsEmpty()) { if (Back) Back(); return; }
        auto Page=MakeShared<FExpeditionPage>();
        Page->Route=MakeShared<FExpeditionRecord>(Record);
        Page->Title=TEXT("本次航图");
        Page->Kicker=RogueProfile::ChallengeName(Record.Setup.Challenge)+
            FString::Printf(TEXT("    /    %s    /    深层 %d    /    种子 %d"),
                Record.Setup.Role?TEXT("枪手"):TEXT("剑士"),Record.Setup.Depth,Record.Seed);
        Page->Subtitle=Record.Summary();
        for (const FSurveyStop& Stop:Record.Stops) Page->Add(Stop.Name);
        Page->Cancel=MoveTemp(Back);
        Page->Accept=[&PC](int32)
        {
            const auto View=PC.Page;
            if (!View || !View->Route) return;
            if (!View->bFollowing && View->Focus==View->Items.Num()-1) View->Focus=0;
            View->bFollowing=!View->bFollowing;
        };
        Page->Adjust=[&PC](int32 I,int32 D)
        {
            if (PC.Page && PC.Page->Route)
            {
                PC.Page->bFollowing=false;
                PC.FocusPage(I+D);
            }
        };
        PC.ShowPage(Page);
    }
}

namespace SurveyArt
{
    int32 RouteListTop(const FExpeditionPage& Model)
    {
        return FMath::Clamp(Model.Focus-3,0,FMath::Max(0,Model.Items.Num()-7));
    }

    static FString RouteMark(const FSurveyStop& V)
    {
        using M=FSurveyStop;
        if (V.Has(M::Axis)) return TEXT("界轴");
        if (V.Has(M::Guardian)) return V.Has(M::Collected)?TEXT("取楔"):TEXT("守卫");
        if (V.Has(M::Event)) return TEXT("事件");
        if (V.Has(M::Shop)) return TEXT("驿站");
        if (V.Has(M::Elite)) return TEXT("精英");
        if (V.Has(M::Collected)) return TEXT("已开箱");
        if (V.Has(M::Clear)) return TEXT("清场");
        return V.Room==0?TEXT("入口"):V.Has(M::Branch)?TEXT("支线"):TEXT("主路");
    }

    void DrawRouteBook(FPaint& P,const FExpeditionPage& Model)
    {
        const auto& R=*Model.Route;
        if (!R.Stops.IsValidIndex(Model.Focus)) return;
        const FSurveyStop& V=R.Stops[Model.Focus];
        const int32 Top=RouteListTop(Model);
        const int32 Total=R.Stops.Num();
        P.Cover(Fade(Ink,.965f));
        P.Shade(0,0,1280,420,Fade(Slate,.74f),Fade(Ink,0),true);
        P.Cube(86,66,19,Gold);
        P.Text(123,40,Model.Title,25,Milk,true);
        P.Fit(124,88,775,Model.Kicker,13,Mint);
        P.Fit(1212,50,630,Model.Subtitle,15,Muted,true,2);
        P.Text(1212,87,FString::Printf(TEXT("%s     /     %d 站"),*RogueProfile::Duration(R.Seconds),R.EarlierStops+Total),13,Gold,false,2);
        P.Box(64,123,1150,1,Rule);
        P.Text(72,142,TEXT("勘探足迹"),14,Muted,true);
        P.Fit(452,142,265,R.EarlierStops?TEXT("显示最近 128 站"):TEXT("按到访顺序"),13,Muted,false,2);
        const FLinearColor Regions[]={Mint,FLinearColor(.35f,.71f,1.f),FLinearColor(1.f,.53f,.29f),Gold};
        const auto& Accent=Regions[FMath::Clamp(V.Floor-1,0,3)];
        P.Box(495,143,718,352,Surface);
        P.Corners(495,143,718,352,Rule);
        P.Shade(497,144,714,214,Fade(Accent,.075f),Fade(Ink,0),true);
        for (int32 I=0;I<7 && Top+I<Total;++I)
        {
            const int32 Index=Top+I;
            const FSurveyStop& Visit=R.Stops[Index];
            const bool bSelected=Index==Model.Focus;
            const float Y=181+I*60.f;
            const auto& Tone=Regions[FMath::Clamp(Visit.Floor-1,0,3)];
            if (bSelected)
            {
                P.Box(64,Y,401,52,Slate);
                P.Box(64,Y,4,52,Accent);
            }
            if (I<6 && Index<Total-1) P.Box(91,Y+35,1,40,Rule);
            P.Diamond(91,Y+26,bSelected?7:4,Tone,bSelected?2.5f:1.5f);
            P.Fit(115,Y+16,52,FString::Printf(TEXT("%02d"),R.EarlierStops+Index+1),13,Tone,true);
            P.Fit(168,Y+13,160,Visit.Name,16,bSelected?Milk:Muted,bSelected);
            P.Fit(355,Y+16,72,RouteMark(Visit),12,Tone,false,1);
            P.Fit(453,Y+16,62,RogueProfile::Duration(Visit.Seconds),12,bSelected?Milk:Muted,false,2);
        }
        if (Total>7)
        {
            P.Box(472,181,2,412,Rule);
            P.Box(471,181+412.f*Top/Total,4,412.f*7/Total,Muted);
        }
        ++P.Layer;
        P.Text(523,163,RogueProfile::Region(V.Floor),18,Accent,true);
        P.Fit(1180,168,360,TEXT("北 ↑     /     实际到访的房间"),12,Muted,false,2);
        // Use the same north-up world grid as the in-run map, including
        // branches and reversals. Never generate a path for unseen rooms.
        int32 X0=V.Grid.X, X1=X0, Y0=V.Grid.Y, Y1=Y0;
        for (const auto& Stop:R.Stops)
        {
            if (Stop.Floor!=V.Floor) continue;
            X0=FMath::Min(X0,Stop.Grid.X); X1=FMath::Max(X1,Stop.Grid.X);
            Y0=FMath::Min(Y0,Stop.Grid.Y); Y1=FMath::Max(Y1,Stop.Grid.Y);
        }
        const float DX=FMath::Min(110.f,221.f/FMath::Max(1,X1-X0));
        const float DY=FMath::Min(137.f,530.f/FMath::Max(1,Y1-Y0));
        const auto Point=[&](const FSurveyStop& S)
        {
            return FVector2f(854.f+(S.Grid.Y-(Y0+Y1)*.5f)*DY,334.f+((X0+X1)*.5f-S.Grid.X)*DX);
        };
        for (float X=548;X<1186;X+=27)
            for (float Y=218;Y<465;Y+=27) P.Box(X,Y,2,2,Fade(Rule,.53f));
        ++P.Layer;
        for (int32 I=Total-1;I>0;--I)
        {
            const auto& Stop=R.Stops[I];
            if (Stop.Floor!=V.Floor || R.Stops[I-1].Floor!=V.Floor) continue;
            const auto A=Point(R.Stops[I-1]), B=Point(Stop);
            P.Path({A,B},I<=Model.Focus?Fade(Accent,.7f):Rule,I<=Model.Focus?3:2);
        }
        ++P.Layer;
        if (Model.Focus && R.Stops[Model.Focus-1].Floor==V.Floor)
        {
            const auto A=Point(R.Stops[Model.Focus-1]), B=Point(V);
            const auto Dir=(B-A).GetSafeNormal();
            const FVector2f N(-Dir.Y,Dir.X);
            const float Gap=(B-A).Size();
            const auto Mid=(A+B)*.5f-Dir*3.f;
            if (Gap>44) P.Path({Mid-Dir*3.f+N*4.f,Mid+Dir*2.f,Mid-Dir*3.f-N*4.f},Gold,2.1f);
        }
        TSet<int32> Shown;
        for (int32 I=0;I<Total;++I)
        {
            const auto& Stop=R.Stops[I];
            if (Stop.Floor!=V.Floor || Shown.Contains(Stop.Room)) continue;
            Shown.Add(Stop.Room);
            const auto At=Point(Stop);
            const bool Here=Stop.Room==V.Room;
            const auto& Tone=Here?Gold:I<=Model.Focus?Accent:Muted;
            P.Box(At.X-14,At.Y-14,28,28,Surface);
            if (Stop.Has(FSurveyStop::Guardian) || Stop.Has(FSurveyStop::Axis))
                P.Cube(At.X,At.Y,13,Tone);
            else if (Stop.Has(FSurveyStop::Branch))
                P.Diamond(At.X,At.Y,10,Tone,2.3f);
            else
                P.Corners(At.X-9,At.Y-9,18,18,Tone);
            if (Here)
            {
                P.Diamond(At.X,At.Y,18,Gold,1.8f);
                P.Box(At.X-3,At.Y-3,6,6,Gold);
            }
            else
            {
                // A turn, backtrack or branch can share this row. Place the
                // name on an unoccupied side, away from the active marker.
                float Right=1194-At.X-18,Left=At.X-532;
                for (const auto& Near:R.Stops)
                {
                    if (Near.Floor!=V.Floor || Near.Room==Stop.Room) continue;
                    const auto D=Point(Near)-At;
                    if (FMath::Abs(D.Y)>29.f) continue;
                    if (D.X>0) Right=FMath::Min(Right,D.X-42);
                    else if (D.X<0) Left=FMath::Min(Left,-D.X-42);
                }
                const bool ToLeft=Right<75 && Left>Right;
                const float Width=FMath::Min(90.f,ToLeft?Left:Right);
                if (Width>45)
                {
                    const float X=At.X+(ToLeft?-18.f:18.f);
                    P.Box(ToLeft?X-Width:X,At.Y-10,Width,20,Surface);
                    P.Fit(X,At.Y-10,Width,Stop.Name,11,Tone,false,ToLeft?2:0);
                }
            }
        }
        ++P.Layer;
        P.Box(495,505,718,93,Slate);
        P.Fit(522,518,360,V.Name+TEXT("   /   ")+RouteMark(V),17,Milk,true);
        P.Fit(1184,519,248,RogueProfile::Duration(V.Seconds),16,Gold,true,2);
        P.Fit(522,559,660,FString::Printf(TEXT("生命 %.1f       护盾 %.1f       累计击败 %d       持有 %d 金"),
            V.Health,V.Shield,V.Kills,V.Gold),14,Muted);
        P.Box(65,624,1148,3,Rule);
        P.Box(65,624,1148.f*(Model.Focus+1)/Total,3,Accent);
    }
}
