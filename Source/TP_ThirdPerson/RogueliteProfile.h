#pragma once
#include "CoreMinimal.h"
#include "RogueliteExpedition.h"

// Explicitly versioned data. No UObjects, transient world timestamps or serialized actor names.
namespace RogueProfile
{
    constexpr int32 Slots = 3;
    constexpr int32 Rules = 1;
    constexpr int32 HistoryLimit = 40;
    constexpr int32 CollectionLimit = 24;
    constexpr int32 MaxPayload = 2 * 1024 * 1024;
    constexpr int32 TrialTargets[] = {3, 4, 3, 3, 3, 3};
    int32 BlueprintGroup(int32 Family, int32 Variant);
    int32 BlueprintBit(int32 Family, int32 Variant);
    FString DisplayTime(int64 UtcTicks);
    FString Duration(float Seconds);
    FString Region(int32 Floor);
    FString ChallengeName(EExpeditionChallenge Kind);
    FString RuleText(int32 Depth);
    FString TrialText(int32 Index);
    FString PointName(int32 EventId);
}

struct FExpeditionSetup
{
    int32 Weapon[2] = {0,3};
    int32 Form[2] = {};
    int32 Skill[2] = {};
    int32 Outfit[2] = {};
    int32 Role = 0;
    int32 Depth = 0;
    int32 Region = 1;
    int32 Goal = 0;
    EExpeditionChallenge Challenge = EExpeditionChallenge::Campaign;
    void Serialize(FArchive& Ar);
    bool IsValid() const;
};

struct FExpeditionRecord
{
    FGuid Id;
    FExpeditionSetup Setup;
    int32 Seed = 0, Rules = RogueProfile::Rules;
    int32 Floor = 1, Room = 0, Kills = 0, Earned = 0, Retries = 0, Level = 1;
    int32 GoldIn = 0, GoldOut = 0, Triggers = 0, Flags = 0;
    float Seconds = 0;
    int64 Time = 0;
    FString Outcome;
    FString Build;
    FString Reason;
    FString Equipment;
    TArray<FString> Acquired;
    TArray<int32> Ledger;
    void Serialize(FArchive& Ar);
    bool IsValid() const;
    bool Credit(int32 EventId, int32 Points);
    FString Summary() const;
    FString Details() const;
};

struct FExpeditionSnapshot
{
    FExpeditionRecord Record;
    FVector Location = FVector::ZeroVector;
    FRotator Facing = FRotator::ZeroRotator;
    FRotator Camera = FRotator::ZeroRotator;
    int32 Dropped = 0;
    TArray<uint8> Player;
    TArray<uint8> Dungeon;
    bool Exists() const { return Record.Id.IsValid(); }
    void Serialize(FArchive& Ar);
    bool IsValid() const;
};

struct FExpeditionProfile
{
    FExpeditionSetup Setup;
    FExpeditionSnapshot Saved;
    TArray<FExpeditionRecord> History;
    TArray<FExpeditionRecord> Favorites;
    int32 Points = 0, Rooms = 0, Wins = 0, MaxDepth = 0, CompletedDepth = 0;
    uint32 Stories = 0, Enemies = 0, Blueprints = 0, Circuits = 0, Relics = 0, Trials = 0, Graduates = 0;
    uint32 Lessons[2] = {};
    uint32 LessonSeen[2] = {}, LessonRepeated[2] = {};
    FString Events[9];
    int64 Modified = 0;
    bool bIntroduced = false;
    bool bRepaired = false;
    bool Owns(int32 Family, int32 Variant) const;
    bool CanBuy(int32 Family, int32 Variant) const;
    bool Buy(int32 Family, int32 Variant);
    int32 UnlockRegion(int32 Floor, int32 Role);
    bool IsValid() const;
    void Serialize(FArchive& Ar);
};

// Only the older bank is replaced. Interrupted writes cannot damage the current generation.
class FRogueProfileStore
{
public:
    explicit FRogueProfileStore(FString Base = {});
    enum class ELoad { Empty, Ready, Recovered, Damaged, Incompatible, LostRun };
    ELoad Read(int32 Slot, FExpeditionProfile& Out) const;
    bool Write(int32 Slot, const FExpeditionProfile& Profile) const;
    FString Bank(int32 Slot, int32 Copy) const;
private:
    FString Folder;
};
