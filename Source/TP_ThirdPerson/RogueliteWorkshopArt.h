#pragma once

#include "RogueliteSlateArt.h"

namespace SurveyArt
{
    // Side elevations for the workshop. The coloured parts correspond to the
    // family fittings on the real meshes, and use shape as well as colour.
    inline void DrawWeaponSketch(FPaint& P,int32 Id)
    {
        if (Id<0 || Id>=18) return;
        const int32 F=Id/3,V=Id%3;
        const FLinearColor Bronze(.46f,.21f,.068f), Birch(.80f,.48f,.19f), Leather(.21f,.082f,.04f);
        const FLinearColor Iron(.092f,.16f,.19f), Steel(.26f,.42f,.45f), Edge(.56f,.76f,.75f);
        const auto Accent=V==1?Mint:V==2?Danger:Gold;
        P.Box(620,430,534,110,Ink);
        for (int32 I=1;I<5;++I) P.Box(621,435+I*20,532,1,Fade(Rule,.33f));
        for (int32 I=0;I<26;++I) P.Box(636+20*I,431,1,108,Fade(Rule,.33f));
        P.Corners(620,430,534,110,Rule);
        ++P.Layer;
        P.Text(638,445,FString::Printf(TEXT("%02d   /   %02d"),F+1,V+1),12,Muted,true);
        static const TCHAR* Legend[]={
            TEXT("横扫"),TEXT("回斩"),TEXT("失衡"),TEXT("连刺"),TEXT("追击"),TEXT("裂甲"),
            TEXT("快斩"),TEXT("侧踏"),TEXT("宽弧"),TEXT("点射"),TEXT("爆头"),TEXT("击退"),
            TEXT("连发"),TEXT("游击"),TEXT("压制"),TEXT("远射"),TEXT("穿透"),TEXT("校准")
        };
        P.Text(638,470,Legend[Id],17,Accent,true);
        for (int32 I=0;I<3;++I) P.Box(639+I*19,510,14,4,I==V?Accent:Rule);
        P.Box(722,449,1,72,Rule);
        // A 92 x 24 drafting grid keeps the silhouettes aligned to a four-pixel module.
        const auto B=[&P](int32 X,int32 Y,int32 W,int32 H,FLinearColor Color)
        {
            P.Box(752.f+4*X,436.f+4*Y,4.f*W,4.f*H,Color);
        };
        if (F<3)
        {
            const bool Great=F==0, Knife=F==1;
            const int32 Hilt=Knife?31:Great?20:23;
            const int32 Length=Knife?37:Great?62:65;
            const int32 Width=Great?9:Knife?6:4;
            const int32 Start=Hilt-(Knife?12:18);
            B(Start,10,Hilt-Start,5,Iron);
            B(Start+1,11,Hilt-Start,3,Leather);
            for (int32 X=Start+3;X<Hilt-2;X+=3) B(X,11,1,3,Bronze);
            B(Start-1,10,3,5,Birch);
            B(Start-1,10,3,1,Gold);
            B(Hilt-1,7,3,11,Bronze);
            B(Hilt-2,7,3,11,Birch);
            B(Hilt+1,9,5,7,Iron);
            for (int32 X=2;X<Length;++X)
            {
                const int32 Curl=F==2 ? FMath::Max(0,(X-36)/6) : 0;
                const int32 Taper=FMath::Max(0,X-Length+(Great?9:6));
                const int32 Tall=FMath::Max(1,Width-Taper);
                const int32 Top=12-Width/2-Curl+(Great?Taper/2:0);
                B(Hilt+X,Top,1,Tall,Steel);
                B(Hilt+X,Top,1,1,Edge);
                if (Tall>4) B(Hilt+X,Top+1,1,Tall/2-1,Iron);
                if (Tall>1) B(Hilt+X,Top+Tall-1,1,1,Milk);
            }
            B(Hilt-1,10,5,5,Iron);
            B(Hilt,11,3,3,Accent);
            B(Hilt+5,11,Knife?10:24,1,Accent);
            if (Great && V!=2)
            {
                for (int32 S : {-1,1})
                {
                    B(Hilt-2,12+S*6,5,2,Birch);
                    B(Hilt+2,12+S*7,4,2,Accent);
                    if (V==1)
                    {
                        B(Hilt+5,12+S*7,7,1,Edge);
                        B(Hilt+12,12+S*6,3,1,Mint);
                    }
                }
            }
            if (Great && V==2)
            {
                B(Hilt+3,7,12,3,Iron); B(Hilt+3,14,12,4,Iron);
                for (int32 I=0;I<3;++I)
                {
                    B(Hilt+4+I*4,7,2,3,Bronze);
                    B(Hilt+4+I*4,15,2,3,Accent);
                }
                B(Hilt+53,7,3,11,Birch); B(Hilt+56,8,1,9,Accent);
            }
            if (Knife && V==1)
            {
                B(Start,15,2,4,Steel); B(Start+2,18,9,1,Mint);
                B(Hilt-2,15,2,4,Edge);
                for (int32 I=0;I<2;++I) { B(Hilt+2+I*5,7,4,2,Steel); B(Hilt+I*5,6,3,1,Accent); }
            }
            if (Knife && V==2)
                for (int32 I=0;I<6;++I)
                {
                    B(Hilt+4+I*4,7,2,4,Iron);
                    B(Hilt+4+I*4,7,1,2,Accent);
                }
            if (F==2)
            {
                B(Hilt-1,7,3,11,Steel); B(Hilt,8,1,9,Accent);
                if (V==1) for (int32 I=0;I<4;++I) B(Hilt-5-2*I,7-I,5,1,Accent);
                if (V==2)
                {
                    B(Hilt-4,8,2,9,Bronze);
                    B(Hilt-3,7,4,1,Accent); B(Hilt-3,17,4,1,Accent);
                    for (int32 I=0;I<3;++I) B(Hilt+6+I*7,9,4,2,Accent);
                }
            }
        }
        else
        {
            const bool Pistol=F==3, Auto=F==4;
            const int32 Grip=Pistol?31:Auto?28:30;
            const int32 End=Pistol?67:Auto?76:89;
            const int32 Chamber=Grip+(Pistol?24:Auto?30:24);
            if (!Pistol)
            {
                const int32 Back=Auto?6:1;
                B(Back,9,Grip-Back,5,Steel); B(Back,10,Grip-Back,3,Iron);
                B(Back,9,4,9,Bronze); B(Back,9,1,9,Birch);
                if (!Auto || V==2)
                    for (int32 I=0;I<5;++I) B(Back+3+I*3,14-I,4,3,Bronze);
            }
            B(Grip-3,6,Chamber-Grip+3,8,Iron);
            B(Grip-3,6,Chamber-Grip+3,2,Edge);
            B(Grip-3,8,Chamber-Grip+3,2,Steel);
            B(Grip-3,9,7,1,Iron); B(Grip+6,9,8,2,Ink);
            B(Grip+6,14,6,1,Birch);
            B(Grip+11,14,1,3,Steel); B(Grip+4,17,8,1,Steel);
            for (int32 I=0;I<4;++I)
            {
                B(Grip-I,13+I*2,7,2,Iron); B(Grip-I,13+I*2,5,2,Bronze);
                B(Grip-I+1,13+I*2,4,1,Leather);
            }
            B(Grip-4,21,9,1,Birch);
            if (!Pistol)
            {
                B(Grip+14,14,8,Auto?9:6,Steel); B(Grip+14,15,6,Auto?7:4,Iron);
                B(Grip+15,16,1,Auto?5:3,Birch);
            }
            B(Chamber,8,End-Chamber,4,Steel); B(Chamber,9,End-Chamber,2,Iron);
            B(End-4,7,5,6,Steel); B(End-1,8,2,4,Ink);
            B(Grip+16,11,Chamber-Grip-16,1,Accent);
            if (Pistol)
            {
                B(Chamber,6,9,2,Edge); B(Chamber,8,8,5,Steel); B(Chamber+5,4,2,2,Gold);
                if (V==1)
                    for (int32 I=0;I<3;++I) { B(Grip+I*7,4,5,4,Iron);B(Grip+I*7+1,4,3,2,Mint); }
                if (V==2)
                {
                    B(End-7,5,5,11,Bronze);B(End-5,6,2,8,Accent);
                    B(End-10,15,5,3,Steel);B(End-18,17,10,1,Edge);
                }
            }
            else if (Auto)
            {
                B(Chamber,7,13,6,Iron);
                if (V==1) { B(Grip+1,4,3,3,Steel); B(Grip+2,3,15,2,Accent); B(Grip+15,4,3,3,Steel); }
                for (int32 I=0;I<3;++I)
                {
                    B(Chamber+I*4,7-V,3,6+V,Steel); B(Chamber+1+I*4,7-V,1,5+V,Accent);
                }
            }
            else
            {
                B(Chamber,7,11,6,Bronze);
                B(Chamber+10,7,2,6,Birch);
                if (V==1)
                {
                    B(Chamber+12,6,19,1,Edge); B(Chamber+12,13,19,1,Edge);
                    B(Chamber+12,9,19,1,Accent);
                }
                if (V==2)
                {
                    B(Grip-4,2,22,4,Steel); B(Grip,3,16,2,Iron);
                    B(Grip-5,1,4,6,Bronze); B(Grip+14,1,6,6,Iron);
                    B(Grip+19,1,2,6,Accent);
                }
                else B(Grip+15,4,3,2,Iron);
                B(End-6,5,2,8,Birch);
            }
        }
    }
}
