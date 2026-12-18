#pragma once

#include "CoreMinimal.h"

class UWorld;

// Shared by the world markers, weapons, support links and enemy animation.
// Shape and collision remain independent of all colour and flash preferences.
namespace RogueEnemySignals
{
    enum class EMarker : uint8 { Strike, Ward, Repair, Advance, Perch };

    struct FStyle
    {
        int32 Palette = 0;
        bool bLowFlash = false;

        bool HighContrast() const { return Palette == 2; }
        FLinearColor Threat() const
        {
            if (HighContrast()) return {2.1f,.025f,.52f};
            return Palette == 1 ? FLinearColor(2.05f,.47f,.012f) : FLinearColor(1.42f,.18f,.037f);
        }
        FLinearColor Border() const
        {
            if (HighContrast()) return {.002f,.002f,.006f};
            return Palette == 1 ? FLinearColor(.006f,.015f,.075f) : FLinearColor(.043f,.004f,.012f);
        }
        FLinearColor Direction() const
        {
            return HighContrast() ? FLinearColor(1.5f,1.5f,1.5f) : FLinearColor(1.64f,1.13f,.42f);
        }
        FLinearColor Counter() const
        {
            if (HighContrast()) return {.035f,1.9f,1.95f};
            return Palette == 1 ? FLinearColor(.085f,.59f,2.25f) : FLinearColor(.12f,1.55f,.83f);
        }
        FLinearColor Ward() const
        {
            return HighContrast() ? FLinearColor(1.7f,1.67f,.08f) :
                Palette == 1 ? FLinearColor(.12f,.43f,1.78f) : FLinearColor(1.82f,1.05f,.14f);
        }
        FLinearColor Repair() const
        {
            return HighContrast() ? FLinearColor(1.4f,1.4f,1.4f) :
                Palette == 1 ? FLinearColor(.22f,1.55f,1.98f) : FLinearColor(.16f,1.78f,1.21f);
        }
        FLinearColor Bolt() const
        {
            if (HighContrast()) return {3.4f,.015f,.45f};
            return Palette == 1 ? FLinearColor(3.8f,.39f,.008f) : FLinearColor(3.9f,.245f,.022f);
        }
        FLinearColor Flash(FLinearColor Color) const
        {
            if (bLowFlash) Color.A *= .32f;
            return Color;
        }
        float HitStrength(float Amount) const { return Amount * (bLowFlash ? .14f : .8f); }
    };

    FStyle Read(const UWorld* World);
}
