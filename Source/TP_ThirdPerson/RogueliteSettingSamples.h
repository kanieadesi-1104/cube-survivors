#pragma once

#include "RogueliteFrontEnd.h"
#include "RogueliteHUDStyle.h"
#include "RogueliteSlateArt.h"

namespace SurveyArt
{
    // Draw within the lower part of the help pane, using the same palette,
    // crosshair geometry and caption limits as the in-world readout.
    inline bool DrawSettingSample(FPaint& P,const FExpeditionPage& Page,const FSurveyControls& C)
    {
        const int32 S=Page.PreviewSection,I=Page.Focus;
        const bool Reticle=S==0 && I==6;
        const bool Speech=(S==3 && (I==0 || I==1)) || (S==9 && I==1);
        const bool Bars=(S==0 && I==5) || (S==3 && I==3) || (S==9 && I==2);
        if (!Reticle && !Speech && !Bars && S!=1) return false;
        const auto Colors=CombatUI::Scheme(C.Palette);
        P.Box(620,430,534,110,Ink);
        P.Corners(620,430,534,110,Rule);
        ++P.Layer;
        if (Speech)
        {
            const int32 Size=FMath::Clamp(FMath::RoundToInt(14*C.CaptionScale),12,20);
            if (C.bSubtitles) P.Fit(887,484-Size*.8f,493,TEXT("向导  ·  看，桥那头的灯亮起来了。"),Size,Milk,false,1);
            else P.Fit(887,474,493,TEXT("对白字幕已关闭    ·    危险预警仍会显示"),14,Muted,false,1);
        }
        else if (Reticle)
        {
            for (int32 T=0;T<2;++T)
            {
                const FVector2f Mid(754.f+T*262,473);
                const float R=C.Crosshair*C.HUDScale;
                if (!T)
                {
                    for (const auto Axis:{FVector2f(1,0),FVector2f(0,1),FVector2f(-1,0),FVector2f(0,-1)})
                        P.Path({Mid+Axis*(6*R),Mid+Axis*(12*R)},Milk,1.7f*C.HUDScale);
                    P.Box(Mid.X-R,Mid.Y-R,2*R,2*R,Milk);
                }
                else for (float D:{-1.f,1.f})
                {
                    const FVector2f Arm(7*R,D*7*R);
                    P.Path({Mid-Arm,Mid+Arm},Colors.Warning,2.4f*C.HUDScale);
                }
                P.Text(Mid.X,509,T?TEXT("枪口受阻"):TEXT("正常射击"),12,T?Colors.Warning:Muted,false,1);
            }
        }
        else if (Bars)
        {
            const float Scale=C.HUDScale;
            const int32 Size=FMath::RoundToInt(13*Scale);
            for (int32 J=0;J<2;++J)
            {
                const float Y=466+J*42.f;
                const auto Color=J?Colors.Shield:Colors.Health;
                P.Text(644,Y-Size*.83f,J?TEXT("护盾"):TEXT("生命"),Size,Color,true);
                for (int32 K=0;K<5;++K) P.Box(720+K*31*Scale,Y-5*Scale,28*Scale,10*Scale,K<4-J?Color:Rule);
            }
            P.Diamond(996,474,16,Colors.Warning,2);
            P.Text(996,463,TEXT("!"),13,Colors.Warning,true,1);
            P.Cube(1092,474,16,Colors.Reward,2);
            P.Text(996,500,TEXT("危险"),12,Colors.Warning,false,1);
            P.Text(1092,500,TEXT("奖励"),12,Colors.Reward,false,1);
        }
        else
        {
            const float Gains[]={C.Master,C.Music,C.Effects,C.Ambience};
            const float Gain=Gains[FMath::Clamp(I,0,3)];
            P.Text(647,448,Gain>0?TEXT("当前音量"):TEXT("已静音"),13,Gain>0?Milk:Gold);
            for (int32 J=0;J<20;++J)
                P.Box(648+J*24,491,20,19,Gain*20>J+.5f?Mint:Rule);
        }
        return true;
    }
}
