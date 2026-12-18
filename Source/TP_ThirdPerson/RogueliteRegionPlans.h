#pragma once
#include "CoreMinimal.h"

struct FRogueliteRoom;
class ARoguelitePlayerCharacter;
class ARogueliteEnemy;
class UWorld;

namespace RogueRegion
{
    constexpr int32 SitesPerPocket = 5;
    constexpr float Spacing = 4700.f;
    enum class EFeature : uint8 { Pillar, Root, LowWall, Terrace, Quay, Dam, Furnace, Bench, Gantry };
    struct FFeature
    {
        EFeature Type;
        FVector Base;
        FVector Size;
        // Raised decks have a walkable ramp at both ends along X.
        float Ramp = 0.f;
    };
    TArray<FFeature> Features(int32 Floor, const FRogueliteRoom& Room);
    constexpr int32 ServiceArtOffset = 204;
    constexpr int32 PierHalfWidth = 193;
    constexpr int32 PierOffset(int32 Side) { return Side<0 ? -200 : 228; }
    bool OnTidePier(const FRogueliteRoom& Room, const FVector& Center);
    bool InShallows(const FRogueliteRoom& Room, const FVector& Center);
    bool ValidateGraph(const TArray<FRogueliteRoom>& Rooms);
    bool MakeSpawnSites(int32 Floor, FRogueliteRoom& Room);
    const TCHAR* EventName(int32 EventId);
    const TCHAR* EventBrief(int32 EventId);
    FVector ServicePoint(const FRogueliteRoom& Room);
    FVector BridgePoint(const FRogueliteRoom& Room, int32 Step);
    ARogueliteEnemy* SpawnPracticeTarget(UWorld* World, const FRogueliteRoom& Room);
    int32 PickWeapon(const ARoguelitePlayerCharacter& Player, FRandomStream& Stream, int32 Exclude = INDEX_NONE);
    int32 PickCircuit(const ARoguelitePlayerCharacter& Player, FRandomStream& Stream, bool bNewOnly, int32 Exclude = INDEX_NONE);
    FString WeaponTrade(const ARoguelitePlayerCharacter& Player, int32 Weapon);
}
