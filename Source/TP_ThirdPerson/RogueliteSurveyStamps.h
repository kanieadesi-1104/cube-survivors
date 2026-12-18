#pragma once

#include "RogueliteExpedition.h"
#include "RogueliteSlateArt.h"

namespace SurveyArt
{
    // Bespoke block lettering for 方块幸存者. A compact list of solid
    // strokes allows the wordmark to scale with the menu on any monitor.
    inline void ExpeditionMark(FPaint& P,float X,float Y)
    {
        struct FStroke { uint8 X,Y,W,H; };
        static constexpr FStroke Strokes[]={
            {6,0,3,2},{7,2,3,1},{0,3,16,2},{5,5,3,4},{4,8,3,3},{3,10,3,3},
            {2,12,3,2},{0,14,3,2},{2,13,2,2},{7,7,7,2},{12,8,2,6},{11,13,2,2},
            {8,14,4,2},
            {20,1,2,12},{18,5,6,2},{18,12,3,2},{21,11,3,2},{23,10,1,2},{24,3,9,2},
            {31,4,2,5},{27,0,2,11},{23,8,11,2},{26,10,2,3},{25,12,2,2},{23,14,3,2},
            {29,10,2,2},{30,12,2,2},{31,13,2,2},{32,14,2,2},
            {43,0,2,5},{38,2,12,2},{36,5,16,2},{39,7,2,2},{40,8,2,2},{47,7,2,2},
            {46,8,2,2},{36,9,16,2},{43,11,2,5},{38,12,12,2},
            {59,0,2,4},{54,2,16,2},{58,4,2,2},{57,5,2,2},{56,6,2,10},{55,7,2,2},
            {54,8,2,2},{61,5,8,2},{66,7,2,1},{64,8,3,2},{59,9,11,2},{64,10,2,5},
            {62,14,4,2},
            {78,0,2,6},{73,2,10,2},{72,5,16,2},{85,0,2,2},{84,2,2,2},{83,3,2,2},
            {82,4,2,2},{79,6,3,2},{77,7,3,2},{75,8,3,2},{73,9,3,2},{72,10,2,2},
            {76,8,11,2},{76,9,2,7},{85,9,2,7},{76,11,11,2},{76,14,11,2},
        };
        constexpr float Cell=4.35f;
        for (int32 Pass=2;Pass>=0;--Pass)
        {
            for (const auto& R:Strokes)
            {
                const bool Warm=R.X<35;
                const auto Pigment=Pass==2?Ink:Pass==1?(Warm ? FLinearColor(.62f,.21f,.04f):FLinearColor(.18f,.47f,.49f)):
                    Warm?Gold:Milk;
                P.Box(X+R.X*Cell+Pass*1.8f,Y+R.Y*Cell+Pass*3.2f,R.W*Cell+.12f,R.H*Cell+.12f,Pigment);
            }
            ++P.Layer;
        }
    }

    // One drawing unit is a logical pixel at 720p. Each mark fits a 40 x 40
    // field. Shape and rank bars carry the information without relying on hue.
    struct FStamp
    {
        const FPaint& Brush;
        float X,Y;
        FLinearColor Edge;
        FLinearColor Face;

        void Line(TArray<FVector2f> Points,float W=2.6f,bool Bright=false) const
        {
            for (auto& Point:Points) Point+=FVector2f(X,Y);
            Brush.Path(MoveTemp(Points),Bright?Face:Edge,W);
        }
        void Block(float Left,float Top,float Width,float Height,bool Bright=false) const
        {
            Brush.Box(X+Left,Y+Top,Width,Height,Bright?Face:Edge);
        }
        void Gem(float DX,float DY,float R,bool Bright=false) const
        {
            Brush.Diamond(X+DX,Y+DY,R,Bright?Face:Edge,2.5f);
        }
        void Loop(float DX,float DY,float R,bool Bright=false) const
        {
            const float A=R*.42f;
            Line({{DX-A,DY-R},{DX+A,DY-R},{DX+R,DY-A},{DX+R,DY+A},{DX+A,DY+R},
                {DX-A,DY+R},{DX-R,DY+A},{DX-R,DY-A},{DX-A,DY-R}},2.6f,Bright);
        }
        void Blade(float Length, float Thickness) const
        {
            Line({{-13,13},{Length,-Length}},Thickness,true);
            Line({{-14,1},{-1,14}},3.6f);
            Block(-17,13,5,5);
        }
        void Weapon(int32 Family) const
        {
            switch(Family)
            {
            case 0: Blade(14,6); break;
            case 1: Blade(6,4); Line({{2,-12},{10,-12},{10,-4}},2.5f,true); break;
            case 2: Blade(15,3); Line({{0,9},{12,-3},{15,-11}},2); break;
            default:
                Block(-16,-7,Family==3?25:32,7,true);
                Block(-14,-11,10,3);
                Line({{-7,-3},{-11,12}},6);
                if (Family==4) Line({{3,0},{7,10}},5,true);
                if (Family==5) { Block(-7,-14,13,5); Block(12,1,5,3); }
                else Block(-3,1,7,3);
                break;
            }
        }
        void Route(int32 Id) const
        {
            switch (Id)
            {
            case 1:
                Blade(13,4);
                Line({{-15,-2},{-18,-7},{-15,-11},{-9,-13},{1,-12}},2.4f);
                Line({{8,-9},{15,-4},{18,2},{15,5},{9,5},{0,3}},2.4f);
                break;
            case 2:
                for (float D:{-9.f,0.f,9.f})
                {
                    Line({{-14,D+4},{10,D-3}},2.7f,D==0);
                    Line({{3,D-6},{13,D-4},{6,D+2}},2.f,true);
                }
                break;
            case 3:
                Loop(0,0,13,true); Block(-2,-2,4,4);
                Block(-19,-1,10,2); Block(9,-1,10,2);
                Block(-1,-19,2,10); Block(-1,9,2,10);
                break;
            default:
                Block(-7,-11,23,6,true); Line({{-3,-6},{-7,4}},5);
                Line({{-18,-5},{-11,-5}},2); Line({{-18,1},{-12,1}},2);
                Line({{-14,13},{12,7},{9,13},{17,5},{6,3}},2.6f,true);
                break;
            }
        }
        void Circuit(int32 Id) const
        {
            switch (Id)
            {
            case 0:
                Line({{-12,10},{-14,-5},{-8,-1},{-3,-15},{3,-7},{5,-12},{13,3},{10,12},{1,16},{-12,10}});
                Line({{-5,9},{1,1},{5,9},{0,13}},3,true); break;
            case 1:
                Gem(0,0,7,true); Block(-2,-17,4,7); Block(-2,10,4,7);
                Block(-17,-2,7,4); Block(10,-2,7,4); Block(9,-12,4,4); Block(-13,8,4,4); break;
            case 2: Blade(14,5); Line({{-16,-5},{-10,-11},{-6,-7},{0,-15}},3); break;
            case 3:
                Line({{-15,4},{-10,14},{10,14},{15,4}}); Block(-15,1,30,3,true);
                for (float D:{-9.f,0.f,9.f}) Line({{D,-3},{D+3,-8},{D,-14}},2.5f,true);
                break;
            case 4:
                Line({{0,-17},{-12,2},{-12,8},{-5,14},{5,14},{12,8},{12,2},{0,-17}});
                Line({{-6,4},{-3,9},{2,9}},3,true); break;
            case 5:
                Line({{13,-9},{7,-14},{-6,-14},{-14,-5},{-14,5},{-5,14},{6,14},{13,8},{13,-1},{5,-7},{-1,0}},3);
                Line({{-6,2},{0,9},{7,2}},3,true); break;
            case 6: case 7:
                for (float D:{-5.f,5.f}) Line({{-16,D},{-8,D-5},{0,D+1},{9,D-5},{16,D}},2.6f,D>0);
                if (Id==7) Line({{2,13},{12,9},{9,14}},2.2f,true);
                else Block(-9,12,18,3);
                break;
            case 8:
                Line({{0,-16},{-12,2},{1,2},{-5,17},{13,-4},{2,-4},{7,-16},{0,-16}},3);
                Line({{1,-11},{-3,-4},{4,-4}},2.6f,true); break;
            case 9:
                Gem(-13,8,5,true); Gem(2,-12,5); Gem(13,5,5,true);
                Line({{-10,4},{-5,-4},{-9,-4},{-2,-11}}); Line({{5,-9},{12,-3},{8,-3},{12,1}}); break;
            case 10:
                for (float D:{-7.f,3.f,13.f}) Line({{-12,D},{0,D-8},{12,D}},3.2f,D<0); break;
            case 11:
                Line({{-15,-2},{-15,-10},{11,-10},{4,-16}},3);
                Line({{15,2},{15,10},{-11,10},{-4,16}},3,true); Gem(0,0,4); break;
            case 12: Blade(14,5); Block(-15,-9,12,3); Block(-11,-13,3,12); break;
            case 13:
                for (float D:{-10.f,0.f,10.f}) Line({{D-6,10},{D+6,-10}},4,D>0); break;
            case 14:
                Line({{-15,-11},{0,-16},{15,-11},{13,4},{0,16},{-13,4},{-15,-11}});
                Block(-8,-3,16,5,true); Block(-2,-9,4,17,true); break;
            case 15:
                Line({{-18,2},{-9,2},{-4,-9},{2,12},{8,-4},{11,2},{18,2}},3.5f,true);
                Block(-17,9,8,3); Block(6,-12,10,3); break;
            case 16:
                Loop(0,0,14); Line({{-8,1},{-2,1},{-2,-7},{6,-7}},3,true);
                Line({{8,1},{2,1},{2,8},{-6,8}},3,true); break;
            case 17:
                Line({{-14,9},{-7,-3},{16,-13},{9,1},{-4,11},{-14,9}},2.8f);
                Line({{-16,15},{8,-5}},3,true); break;
            case 18: Loop(0,0,15); Loop(0,0,8,true); break;
            case 19: Loop(-6,-5,10); Loop(6,5,10,true); break;
            default: Gem(0,0,15); Gem(0,0,7,true); break;
            }
        }
        void Relic(int32 Id) const
        {
            switch (Id)
            {
            case 0: Gem(-6,0,11); Gem(6,0,11,true); break;
            case 1:
                Line({{-14,-12},{-10,2},{-2,0},{-4,14},{13,3},{9,-10},{-14,-12}},3);
                Line({{3,-10},{-4,-4},{4,1},{-1,7}},2.5f,true); break;
            case 2:
                Line({{-11,-15},{11,-15},{11,8},{0,16},{-11,8},{-11,-15}});
                Gem(0,-3,6,true); Block(-2,5,4,5); break;
            case 3:
                Line({{-15,9},{-10,2},{-9,-6},{-5,-11},{5,-11},{9,-6},{10,2},{15,9},{-15,9}});
                Block(-3,-16,6,5); Block(-4,12,8,4,true); break;
            case 4:
                Gem(0,-6,10); Block(-13,-6,26,3,true); Block(-11,9,22,4);
                Block(-9,-4,2,14,true); Block(7,-4,2,14,true); Block(-2,0,4,5,true); break;
            case 5:
                Line({{-16,0},{0,-15},{15,0},{0,15},{-16,0}});
                Line({{-13,-11},{12,11}},3,true);Line({{13,-11},{-12,11}},3,true); break;
            case 6:
                Loop(0,0,13); Block(-2,-17,4,34); Block(-17,-2,34,4); Gem(0,0,6,true); break;
            case 7:
                Loop(-4,-4,11); Line({{4,4},{15,15}},5); Line({{-9,-4},{-3,-10}},3,true); break;
            case 8:
                Gem(0,0,16); Gem(0,0,9,true); Block(-2,-2,4,4); break;
            case 9:
                Loop(0,0,14); Loop(0,0,8,true);
                for (float A:{-10.f,10.f}) for(float B:{-10.f,10.f}) Block(A-2,B-2,4,4,true);
                break;
            case 10:
                Line({{-5,-12},{-5,-6},{-12,1},{-12,13},{12,13},{12,1},{5,-6},{5,-12}});
                Block(-8,-16,16,4); Block(-8,3,16,7,true); break;
            default:
                Block(-14,10,28,5); Line({{-11,5},{-4,-4},{-8,-12},{8,-12},{4,-4},{11,5},{-11,5}},3,true); break;
            }
        }
        void Draw(const FExpeditionOption& Option,int32 Index) const
        {
            using E=ESurveyEmblem;
            switch (Option.Emblem)
            {
            case E::Route: case E::Advance: Route(Option.Motif); break;
            case E::Weapon: Weapon(Option.Motif); break;
            case E::Circuit: Circuit(Option.Motif); break;
            case E::Relic: Relic(Option.Motif); break;
            case E::Heal: Block(-6,-16,12,32); Block(-16,-6,32,12); Block(-3,-3,6,6,true); break;
            case E::Coins:
                Loop(3,-4,12); Gem(3,-4,5,true);
                Line({{-14,-5},{-16,6},{-9,14},{4,15},{11,10}},2.7f); break;
            case E::Keep: Line({{-14,0},{-4,11},{15,-10}},4,true); break;
            case E::Travel:
                Line({{-12,14},{-12,-13},{11,-13},{11,14}});
                Line({{-7,1},{15,1}},3,true); Line({{7,-6},{15,1},{7,8}},3,true); break;
            default:
                Brush.Cube(X,Y,15,Edge,2);
                for (int32 N=0;N<=Index;++N) Block(-2-Index*4+N*8,-2,4,4,true);
                break;
            }
        }
    };
    inline void PrintEmblem(FPaint& P,float X,float Y,const FExpeditionOption& Opt,int32 Index,FLinearColor Accent)
    {
        using E=ESurveyEmblem;
        const int32 Id=Opt.Motif;
        FLinearColor Pigment=Accent;
        if (Opt.Emblem==E::Circuit && Id>=0 && Id<12)
            Pigment=Id<4?FLinearColor(1.f,.39f,.15f):Id<8?FLinearColor(.2f,.72f,1.f):FLinearColor(.75f,.53f,1.f);
        else if (Opt.Emblem==E::Relic) Pigment=Gold;
        else if (Opt.Emblem==E::Heal) Pigment=Mint;
        P.Box(X-28,Y-28,56,56,Fade(Ink,.84f));
        P.Corners(X-28,Y-28,56,56,Fade(Pigment,.72f));
        FStamp{P,X,Y,Pigment,Milk}.Draw(Opt,Index);
        const int32 Bars=Opt.Emblem==E::Weapon ? 1+Opt.Rank:Opt.Rank;
        if (Bars>0 && Bars<=3)
            for (int32 I=0;I<Bars;++I)
                P.Box(X-5.5f*Bars+I*11+1,Y+23,9,3,Pigment);
    }
}
