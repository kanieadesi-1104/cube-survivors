#pragma once
#include "CoreMinimal.h"

struct FRogueliteRoom;

namespace RogueFoley
{
    enum class EGround : uint8 { Stone, Board, Iron, Water };

    EGround Surface(int32 Floor, const FRogueliteRoom* Room, const FVector& Center, bool OnDeck);
    FName Contact(EGround Material, bool Right, bool Landing);
    FName Weapon(int32 Family, int32 Variant);
    void AppendBank(TArray<FString>& Names);
}
