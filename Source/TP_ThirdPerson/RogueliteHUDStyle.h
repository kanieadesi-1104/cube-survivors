#pragma once

#include "RogueliteMVP.h"
#include "RogueliteDungeon.h"

namespace CombatUI
{
    FString LocalizedStatus(const FString& Raw);
    inline const FLinearColor Ink(0.015f, 0.027f, 0.046f, 0.90f);
    inline const FLinearColor Track(0.065f, 0.095f, 0.14f, 0.94f);
    inline const FLinearColor Edge(0.20f, 0.29f, 0.38f, 0.60f);
    inline const FLinearColor White(0.94f, 0.97f, 1.0f);
    inline const FLinearColor Muted(0.60f, 0.70f, 0.80f);
    inline const FLinearColor Blue(0.12f, 0.70f, 0.96f);
    inline const FLinearColor Gold(1.0f, 0.77f, 0.28f);
    inline const FLinearColor Danger(1.0f, 0.30f, 0.16f);
    inline const FLinearColor Green(0.34f, 0.91f, 0.61f);

    struct FColors
    {
        FLinearColor Health,Shield,Warning,Reward;
    };
    inline FColors Scheme(int32 Id)
    {
        if (Id==1) return {FLinearColor(.35f,.95f,.98f),FLinearColor(.16f,.51f,1),FLinearColor(1,.35f,.035f),Gold};
        if (Id==2) return {FLinearColor::White,FLinearColor(.09f,1,1),FLinearColor(1,.16f,.48f),FLinearColor(1,1,.025f)};
        return {Green,Blue,Danger,Gold};
    }

    inline const FRogueliteRoom* FindRoom(const ARogueliteDungeon* Dungeon, int32 Id)
    {
        return Dungeon ? Dungeon->GetRooms().FindByPredicate([Id](const FRogueliteRoom& Room) { return Room.Id == Id; }) : nullptr;
    }

    inline bool Known(const FRogueliteRoom& R) { return R.bDiscovered || R.bCharted; }
    inline bool Visible(const ARogueliteDungeon& D, const FRogueliteRoom& R)
    {
        return Known(R) || R.Neighbors.ContainsByPredicate([&](int32 N)
        {
            const auto* Other = FindRoom(&D, N);
            return Other && Other->bDiscovered;
        });
    }

    inline FString Key(const APlayerController* Player, ESurveyAction Action)
    {
        const auto* PC = Cast<ARoguelitePlayerController>(Player);
        return PC ? PC->Binding(Action) : FSurveyControls().Label(Action, false);
    }

    inline FVector2D Direction(double Yaw)
    {
        const double Angle = FMath::DegreesToRadians(Yaw);
        return {FMath::Sin(Angle), -FMath::Cos(Angle)};
    }
}
