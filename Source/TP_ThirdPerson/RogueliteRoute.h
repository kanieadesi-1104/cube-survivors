#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "RogueliteRoute.generated.h"

enum class ERogueRoute : uint8 { None, Sweep, Stab, Precision, Skirmish };
enum class ERogueOfferKind : uint8 { Supply, Route, Advance, Victory };

USTRUCT(BlueprintType)
struct TP_THIRDPERSON_API FRogueliteRouteRow : public FTableRowBase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Title;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Description;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString Weapons;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 WeaponMask = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Unlock = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) int32 Hits = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Refund = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Slow = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float SlowTime = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Window = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Duration = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Cost = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Reach = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FollowTime = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float ReloadScale = 1;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Shield = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Cooldown = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Distance = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Speed = 0;
};

struct FRogueliteOffer
{
    ERogueOfferKind Kind = ERogueOfferKind::Supply;
    int32 Count = 0;
    int32 Choices[2] = {};
    int32 Prices[2] = {};
    FString Labels[2];
    FString Extra;
    int32 Revision = 0;
    bool Matches(const FRogueliteOffer& Other) const
    {
        if (Revision != Other.Revision || Kind != Other.Kind || Count != Other.Count || Extra != Other.Extra) return false;
        for (int32 I = 0; I < Count; ++I)
            if (Choices[I] != Other.Choices[I] || Prices[I] != Other.Prices[I] || Labels[I] != Other.Labels[I]) return false;
        return true;
    }
};
