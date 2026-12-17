#pragma once

#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SLeafWidget.h"

namespace SurveyArt
{
    inline const FLinearColor Ink(.006f,.015f,.025f);
    inline const FLinearColor Surface(.014f,.034f,.05f);
    inline const FLinearColor Slate(.025f,.060f,.076f);
    inline const FLinearColor Rule(.085f,.15f,.17f);
    inline const FLinearColor Milk(.90f,.94f,.90f);
    inline const FLinearColor Muted(.42f,.60f,.60f);
    inline const FLinearColor Mint(.24f,.89f,.72f);
    inline const FLinearColor Gold(1.f,.66f,.25f);
    inline const FLinearColor Danger(1.f,.36f,.25f);
    inline FLinearColor Fade(FLinearColor Color,float A) { Color.A=A;return Color; }

    // Coordinates use one 1280 x 720 safe rectangle even on an ultrawide viewport.
    struct FPaint
    {
        const FGeometry& G;
        FSlateWindowElementList& List;
        int32 Layer;
        float S;
        FVector2f Origin;
        TSharedRef<FSlateFontMeasure> Fonts;
        FPaint(const FGeometry& Geometry,FSlateWindowElementList& DrawList,int32 InLayer)
            : G(Geometry),List(DrawList),Layer(InLayer),
            S(FMath::Max(.01f,FMath::Min(float(Geometry.GetLocalSize().X)/1280.f,float(Geometry.GetLocalSize().Y)/720.f))),
            Origin((FVector2f(Geometry.GetLocalSize())-FVector2f(1280,720)*S)*.5f),
            Fonts(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()) {}
        FPaintGeometry At(float X,float Y,float W=1280,float H=720) const
        {
            return G.ToPaintGeometry(FVector2f(W,H),FSlateLayoutTransform(S,Origin+FVector2f(X,Y)*S));
        }
        void Box(float X,float Y,float W,float H,FLinearColor C) const
        {
            if (W<=0 || H<=0) return;
            FSlateDrawElement::MakeBox(List,Layer,At(X,Y,W,H),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,C);
        }
        void Cover(FLinearColor C) const
        {
            FSlateDrawElement::MakeBox(List,Layer,G.ToPaintGeometry(),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,C);
        }
        void Shade(float X,float Y,float W,float H,FLinearColor Start,FLinearColor End,bool bDown=false) const
        {
            TArray<FSlateGradientStop> Stops;
            Stops.Emplace(FVector2f(0,0),Start);
            Stops.Emplace(FVector2f(W,H),End);
            FSlateDrawElement::MakeGradient(List,Layer,At(X,Y,W,H),MoveTemp(Stops),bDown ? Orient_Horizontal : Orient_Vertical);
        }
        void Path(TArray<FVector2f> P,FLinearColor C,float T=1) const
        {
            FSlateDrawElement::MakeLines(List,Layer,At(0,0),MoveTemp(P),ESlateDrawEffect::None,C,true,T);
        }
        void Diamond(float X,float Y,float R,FLinearColor C,float T=1.5f) const
        {
            Path({{X,Y-R},{X+R,Y},{X,Y+R},{X-R,Y},{X,Y-R}},C,T);
        }
        void Cube(float X,float Y,float R,FLinearColor C,float T=2) const
        {
            const float B=R*.87f,H=R*.5f;
            Path({{X,Y-R},{X+B,Y-H},{X+B,Y+H},{X,Y+R},{X-B,Y+H},{X-B,Y-H},{X,Y-R}},C,T);
            Path({{X-B,Y-H},{X,Y},{X+B,Y-H}},C,T);
            Path({{X,Y},{X,Y+R}},C,T);
        }
        void Corners(float X,float Y,float W,float H,FLinearColor C) const
        {
            Box(X,Y,12,2,C); Box(X,Y,2,12,C);
            Box(X+W-12,Y+H-2,12,2,C); Box(X+W-2,Y+H-12,2,12,C);
        }
        static FSlateFontInfo Font(int32 Size,bool bBold=false)
        {
            return FCoreStyle::GetDefaultFontStyle(bBold ? TEXT("Bold") : TEXT("Regular"),Size);
        }
        float Width(const FString& Value,int32 Size,bool bBold=false) const
        { return Fonts->Measure(FStringView(Value),Font(Size,bBold)).X; }
        void Text(float X,float Y,const FString& Value,int32 Size,FLinearColor C,bool bBold=false,int32 Align=0) const
        {
            if (Value.IsEmpty()) return;
            const auto Face=Font(Size,bBold);
            if (Align) X-=Fonts->Measure(FStringView(Value),Face).X*(Align==1?.5f:1.f);
            FSlateDrawElement::MakeText(List,Layer,At(X,Y),Value,Face,ESlateDrawEffect::None,C);
        }
        void Fit(float X,float Y,float W,const FString& Value,int32 Size,FLinearColor C,bool bBold=false,int32 Align=0) const
        {
            if (Value.IsEmpty()) return;
            FString Str=Value.Replace(TEXT("\n"),TEXT("   "));
            int32 Pt=Size;
            while (Pt>11 && Width(Str,Pt,bBold)>W) --Pt;
            if (Width(Str,Pt,bBold)>W)
            {
                Str.LeftInline(Count(Str,Pt,FMath::Max(0.f,W-Width(TEXT("…"),Pt,bBold)),bBold));
                Str+=TEXT("…");
            }
            Text(X,Y+float(Size-Pt)*.74f,Str,Pt,C,bBold,Align);
        }
        int32 Count(const FString& Str,int32 Pt,float W,bool bBold=false) const
        {
            int32 Lo=0,Hi=Str.Len();
            const auto Face=Font(Pt,bBold);
            while (Lo<Hi)
            {
                const int32 Mid=(Hi+Lo+1)/2;
                if (Fonts->Measure(FStringView(Str).Left(Mid),Face).X<=W) Lo=Mid;
                else Hi=Mid-1;
            }
            return Lo;
        }
        TArray<FString> Wrap(const FString& Str,int32 Pt,float W) const
        {
            TArray<FString> Rows,Paragraphs;
            Str.ParseIntoArray(Paragraphs,TEXT("\n"),false);
            for (FString Part:Paragraphs)
            {
                Part.TrimStartAndEndInline();
                if (Part.IsEmpty()) { Rows.Add(TEXT(""));continue; }
                while (!Part.IsEmpty())
                {
                    int32 N=FMath::Max(1,Count(Part,Pt,W));
                    if (N<Part.Len() && N>3 && FString(TEXT("，。、！）》？")).Contains(Part.Mid(N,1))) --N;
                    Rows.Add(Part.Left(N));
                    Part.RightChopInline(N);
                    Part.TrimStartInline();
                }
            }
            return Rows;
        }
        int32 Multi(float X,float Y,float W,const FString& Str,int32 Pt,float Height,FLinearColor C,int32 Max=10,int32 Skip=0) const
        {
            const auto Rows=Wrap(Str,Pt,W);
            for (int32 I=Skip;I<Rows.Num() && I<Skip+Max;++I) Text(X,Y+(I-Skip)*Height,Rows[I],Pt,C);
            return Rows.Num();
        }
    };
}
