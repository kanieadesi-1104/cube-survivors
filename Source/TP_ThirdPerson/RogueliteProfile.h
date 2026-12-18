#pragma once
#include "CoreMinimal.h"
#include "RogueliteExpedition.h"
#include "RogueliteRoute.h"

// Explicitly versioned data. No UObjects, transient world timestamps or serialized actor names.
namespace RogueProfile
{
    constexpr int32 Slots = 3;
    constexpr int32 Rules = 1;
    constexpr int32 SaveSchema = 4;
    constexpr int32 FirstTideGoal=13, LastGoal=16, TideTarget=3;
    int32 TideGoal(ERogueRoute Route);
    FString TideAction(int32 Goal);
    constexpr int32 StopLimit = 128;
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
    bool CanTrack(int32 Id) const;
    void SelectRole(int32 Selected)
    {
        Role=Selected;
        if (!CanTrack(Goal)) Goal=0;
    }
    void Serialize(FArchive& Ar);
    bool IsValid() const;
};

// Real visits in traversal order. Consecutive updates of the same room
// refresh its state, but returning via a branch creates a separate stop.
struct FSurveyStop
{
    enum EMark : uint8 { Clear=1, Collected=2, Elite=4, Guardian=8, Event=16, Shop=32, Axis=64, Branch=128 };
    int32 Floor=1, Room=0;
    FIntPoint Grid=FIntPoint::ZeroValue;
    FString Name;
    float Seconds=0, Health=0, Shield=0;
    int32 Kills=0, Gold=0;
    uint8 Marks=0;
    bool Has(EMark Mark) const { return (Marks & Mark)!=0; }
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
    TArray<FSurveyStop> Stops;
    int32 EarlierStops=0;
    bool bGoalMet=false;
    int32 TideProgress=0;
    bool CountTideUse(int32 Region,ERogueRoute Route);
    void Visit(FSurveyStop Stop);
    void Serialize(FArchive& Ar, int32 Schema=RogueProfile::SaveSchema);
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
    void Serialize(FArchive& Ar, int32 Schema=RogueProfile::SaveSchema);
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
    uint16 FieldNotes=0;
    int64 Modified = 0;
    bool bIntroduced = false;
    bool bRepaired = false;
    bool Owns(int32 Family, int32 Variant) const;
    bool CanBuy(int32 Family, int32 Variant) const;
    bool Buy(int32 Family, int32 Variant);
    int32 UnlockRegion(int32 Floor, int32 Role);
    bool IsValid() const;
    void Serialize(FArchive& Ar, int32 Schema=RogueProfile::SaveSchema);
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
