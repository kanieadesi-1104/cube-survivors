#pragma once

#include "RogueliteRoute.h"
#include "RogueliteSlateArt.h"

namespace SurveyArt
{
    // A silent three-panel lesson on the first chest. Numbers and balance
    // values stay in the route table above. Each step uses a different pose
    // and a caption and also works at rest with reduced motion enabled.
    inline void DrawFirstMove(FPaint& P,float X,float Y,float Width,ERogueRoute Route,FLinearColor Accent,float Phase)
    {
        using R=ERogueRoute;
        static const TCHAR* Labels[][3]={
            {TEXT("引到同侧"),TEXT("一挥双中"),TEXT("收招回体")},
            {TEXT("贴近一敌"),TEXT("连续三刺"),TEXT("省力闪避")},
            {TEXT("手瞄头部"),TEXT("首敌爆头"),TEXT("主动换弹")},
            {TEXT("拉近距离"),TEXT("连中四发"),TEXT("加速换位")}};
        const int32 Index=int32(Route)-1;
        if (Index<0 || Index>=4) return;
        const float W=(Width-28)/3.f;
        const auto Warm=FLinearColor(1,.41f,.22f);
        P.Box(X,Y-3,Width,1,Fade(Muted,.22f));
        for (int32 I=0;I<3;++I)
        {
            const float Center=X+I*(W+14)+W*.5f;
            const auto Origin=FVector2f(Center,Y+39);
            const bool Active=Phase>=I && Phase<I+1;
            const float L=Center-W*.5f;
            P.Box(L,Y+7,W,92,Fade(Ink,.91f));
            P.Box(L,Y+98,W,2,Active?Accent:Rule);
            if (I) P.Path({{L-10,Y+46},{L-5,Y+51},{L-10,Y+56}},Muted,1.7f);
            ++P.Layer;
            auto Box=[&](float Left,float Top,float DX,float DY,FLinearColor Tint)
            {
                P.Box(Origin.X+Left,Origin.Y+Top,DX,DY,Tint);
            };
            auto Trace=[&](TArray<FVector2f> V,FLinearColor Tint,float T=2.f)
            {
                for (auto& Point:V) Point+=Origin;
                P.Path(MoveTemp(V),Tint,T);
            };
            auto Figure=[&](float A,float B,bool Foe,float FadeFactor=1.f)
            {
                const auto Coat=Fade(Foe?Warm:Accent,FadeFactor);
                Box(A-6,B-16,12,11,Coat);
                Box(A-7,B-4,14,12,Coat);
                Box(A-6,B+9,4,6,Coat);
                Box(A+2,B+9,4,6,Coat);
                ++P.Layer;
                Box(A+(Foe?-6:0),B-12,6,3,Ink);
                if (!Foe) Box(A-10,B-5,9,4,Milk);
            };
            auto Spark=[&](float A,float B)
            {
                for (float D:{-1.f,1.f})
                {
                    Trace({{A+4*D,B-3},{A+10*D,B-10}},Gold);
                    Trace({{A+4*D,B+3},{A+10*D,B+10}},Gold);
                }
                P.Diamond(Center+A,Origin.Y+B,5,Milk,2);
            };
            auto Arrow=[&](float A,float B)
            {
                Trace({{A-7,B-6},{A,B},{A-7,B+6}},Accent);
                Trace({{A-21,B},{A,B}},Accent);
            };
            if (I<2 && Route==R::Sweep)
            {
                Figure(-29,4,false);
                Figure(13,-8,true);
                Figure(29,10,true);
                if (!I)
                {
                    Trace({{-19,1},{-8,-14}},Milk,3);
                    Trace({{5,19},{5,11},{10,11}},Gold);
                    Trace({{38,-15},{38,-7},{33,-7}},Gold);
                }
                else
                {
                    Trace({{-23,-6},{-6,-19},{18,-22},{35,-11},{42,6},{34,19},{22,23}},Accent,3.2f);
                    Trace({{-22,3},{12,-10}},Milk,3);
                    Spark(7,-8); Spark(25,8);
                }
            }
            else if (I==2 && Route==R::Sweep)
            {
                Box(-34,-5,65,12,Rule);
                ++P.Layer;
                Box(-34,-5,29,12,Gold);
                Box(-3,-5,18,12,Accent);
                Box(22,-19,3,15,Mint);
                Box(16,-13,15,3,Mint);
                Trace({{-11,15},{12,15},{9,11}},Accent);
            }
            else if (I<2 && Route==R::Precision)
            {
                Figure(0,7,true);
                P.Diamond(Center,Origin.Y-4,16,Accent,1.3f);
                for (const float D:{-1.f,1.f})
                {
                    Trace({{11*D,-4},{24*D,-4}},Milk);
                    Trace({{0,-4+11*D},{0,-4+21*D}},Milk);
                }
                if (I) { Trace({{-37,16},{-4,-2}},Gold,2.6f);Spark(0,-4); }
            }
            else if (I==2 && Route==R::Precision)
            {
                Box(-24,-15,47,9,Milk);
                Box(-24,-6,12,12,Accent);
                Box(-6,2,11,17,Gold);
                Trace({{19,17},{19,-1},{14,4}},Accent,2.5f);
                Trace({{19,-1},{24,4}},Accent,2.5f);
            }
            else if (I==2)
            {
                Figure(-22,2,false,.28f);
                Figure(4,2,false,.52f);
                Figure(27,2,false);
                for (int32 K=0;K<3;++K) Box(-40+K*4,-10+K*9,21,2,Accent);
                Arrow(13,-19);
            }
            else
            {
                Figure(-30,2,false); Figure(28,2,true);
                if (!I) Arrow(11,0);
                if (Route==R::Stab)
                {
                    if (I)
                    {
                        for (float T:{-11.f,-2.f,7.f}) Trace({{-18,T+3},{18,T-2}},Milk,2.4f);
                        Spark(20,-3);
                    }
                    else Trace({{-20,-2},{-11,-11}},Milk,3);
                }
                else
                {
                    Box(-23,-4,17,5,Milk);
                    if (I)
                    {
                        for (int32 K=0;K<4;++K) Box(-4+K*6,-3+(K%2)*3,4,2,Gold);
                        Spark(21,-1);
                    }
                }
            }
            P.Fit(Center,Y+68,W-6,Labels[Index][I],12,Active?Accent:Milk,true,1);
        }
    }
}
