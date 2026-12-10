#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "RogueliteMVP.h"
#include "RogueliteJourney.generated.h"

// Only onboarding preferences survive application restarts. This is not a run save.
enum class ERogueLesson : uint8 { Move, Hit, Dash, Aim, Reload, AirCounter, Map, Sweep, Stab, Precision, Skirmish, Observe, ChooseRoute, ChooseAdvance };

UCLASS()
class TP_THIRDPERSON_API URogueliteJourney : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    bool HasLesson(ERogueliteRole Role, ERogueLesson Lesson) const;
    void CompleteLesson(ERogueliteRole Role, ERogueLesson Lesson);
    FString GetHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode) const;
    bool bEnterCampOnLoad = false;
    ERogueliteRole CampRole = ERogueliteRole::Swordfighter;
private:
    uint32 Lessons[2] = {};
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
    // 0 sword rack, 1 gun rack, 2 expedition gate.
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
private:
    void Box(FVector Offset, FVector Size, FLinearColor Tint);
    UPROPERTY() TArray<TObjectPtr<AActor>> Props;
};
