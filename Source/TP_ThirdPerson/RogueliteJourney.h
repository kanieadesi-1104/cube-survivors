#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RogueliteMVP.h"
#include "RogueliteProfile.h"
#include "RogueliteJourney.generated.h"

enum class ERogueLesson : uint8 { Move, Hit, Dash, Aim, Reload, AirCounter, Map, Sweep, Stab, Precision, Skirmish, Observe, ChooseRoute, ChooseAdvance, Burst, Combine, Depth };
enum class ERogueArrival : uint8 { Title, Camp, Restore, Retry };

UCLASS()
class TP_THIRDPERSON_API URogueliteJourney : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    void SelectSlot(int32 Index);
    bool Save();
    void ResetHints();
    void Observe(const ARogueliteGameMode& Mode);
    void ObserveFieldNote(const ARogueliteDungeon& Dungeon,const ARoguelitePlayerCharacter& Hero);
    bool KnowsNote(int32 Floor,int32 RoomId) const;
    void StartRecord(int32 Seed, ERogueliteRole ChosenRole, int32 Retries = 0);
    void UpdateRecord(const ARogueliteGameMode& Mode, const ARoguelitePlayerCharacter& Hero);
    void Finish(ARogueliteGameMode& Mode, bool bVictory, bool bWithdrew = false);
    bool DiscardSnapshot();
    void ResetRoom();
    void BeginTrials(int32 Floor,int32 Room);
    FString TrackedGoal(const ARoguelitePlayerCharacter& Hero) const;
    void UpdateHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode);
    bool HasLesson(ERogueliteRole Role, ERogueLesson Lesson) const;
    void CompleteLesson(ERogueliteRole Role, ERogueLesson Lesson);
    FString GetHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode) const;
    bool IsRecording() const { return Active.Id.IsValid() && Active.Outcome.IsEmpty(); }
    FExpeditionProfile Profile;
    FExpeditionRecord Active;
    FRogueProfileStore Store;
    int32 Slot = 0;
    bool bDirty = false, bReadOnly = false, bSaveFailed = false;
    FString Notice, Discovery, LastDamage, LastAttack, ThreatLabel;
    FVector LastImpact = FVector::ZeroVector, ThreatOrigin = FVector::ZeroVector;
    FVector LastImpactDirection = FVector::ZeroVector;
    float ImpactTime = -100, DiscoveryUntil = -100, ThreatTime = -100;
    int32 TrialProgress[6] = {};
    int32 TrialFloor = -1, TrialRoom = -1, LatestUnlock = -1, StoryPending = -1;
    int32 PendingSeed = 0, PendingRetries = 0;
    int32 PendingPreview = INDEX_NONE;
    TWeakObjectPtr<ARogueliteEnemy> PracticeTarget;
    ERogueArrival Arrival = ERogueArrival::Title;
    ERogueliteRole CampRole = ERogueliteRole::Swordfighter;
private:
    int32 CurrentLesson = INDEX_NONE, HintRole = -1;
    float HintUntil = -1, NextHint = -1;
    TSet<int32> ThisVisit;
};

namespace RogueJourney
{
    URogueliteJourney* Get(const UObject* Context);
    void Complete(const ARoguelitePlayerCharacter* Hero, ERogueLesson Lesson);
    FString ResourceText(float Value);
}

UCLASS()
class TP_THIRDPERSON_API ARogueliteCampStation : public ARogueliteInteractable
{
    GENERATED_BODY()
public:
    // 0 sword, 1 gun, 2 gate, 3 desk, 4 forge, 5 archive, 6 overlook.
    void Initialize(int32 InKind);
    virtual bool CanInteract() const override;
    virtual FString GetPrompt() const override;
    virtual void Interact(ARoguelitePlayerCharacter* Player) override;
    int32 GetKind() const { return Kind; }
private:
    int32 Kind = 0;
};

UCLASS()
class TP_THIRDPERSON_API ARogueliteCamp : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteCamp();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    static FVector Origin() { return FVector(-32000, -32000, 0); }
    static FVector Arrival() { return Origin() + FVector(-500, 0, 100); }
    ARogueliteEnemy* ArrangeTraining(ERogueliteEnemyType Type);
private:
    void Box(FVector Offset, FVector Size, FLinearColor Tint);
    UPROPERTY() TArray<TObjectPtr<AActor>> Props;
};
