#pragma once
#include "CoreMinimal.h"

class ARoguelitePlayerCharacter;
class ARogueliteEnemy;

enum class ESurveyEmblem : uint8 { Choice, Route, Advance, Circuit, Relic, Heal, Coins, Keep, Weapon, Travel };

// UI data is a preview only. The owner revalidates the selection at commit time.
struct FExpeditionOption
{
    FString Title;
    FString Detail;
    FString Tag;
    bool bEnabled = true;
    ESurveyEmblem Emblem = ESurveyEmblem::Choice;
    int32 Motif = 0;
    int32 Rank = 0;
};

enum class EExpeditionChallenge : uint8 { Campaign, FixedBuild, Region, Timed };

namespace RogueExpedition
{
    int32 Depth(const UObject* Context);
    EExpeditionChallenge Challenge(const UObject* Context);
    int32 StartRegion(const UObject* Context);
    bool HasVariant(const UObject* Context, int32 Weapon, int32 Variant);
    bool HasSecondSkill(const UObject* Context, int32 Role);
    bool HasBurst(const UObject* Context, int32 Role);
    bool IsHoldingInteract(const UObject* Context);
    float DamageScale(const UObject* Context);
    float WarningScale(const UObject* Context);
    float AimAssist(const UObject* Context);
    int32 Outfit(const UObject* Context, int32 Role);
    // In-game selections pause all combat timers. The callback runs after focus returns to gameplay.
    void Choose(const UObject* Context, FString Title, FString Subtitle, TArray<FExpeditionOption> Options,
        TFunction<void(int32)> OnConfirm, TFunction<void()> OnCancel = {}, int32 InitialIndex = 0);
    void SaveAndExit(const UObject* Context);
    bool Checkpoint(const UObject* Context);
    void RoomCleared(const UObject* Context, int32 Floor, int32 Room, bool bElite, bool bBoss);
    void EventResolved(const UObject* Context, int32 EventId, const FString& Outcome);
    void Loot(const UObject* Context, const FString& Label);
    void DiscoverCircuit(const UObject* Context, int32 Id);
    void DiscoverRelic(const UObject* Context, int32 Id);
    // Trials: sweep, chain, deflect, manual reload, close-range transfer, distinct targets.
    void Trial(const UObject* Context, int32 Id, int32 Count = 1);
    void RouteUsed(ARoguelitePlayerCharacter* Hero);
    void Threat(const UObject* Context, const FVector& Origin, const FString& Source, const FString& Attack);
    void Hit(const UObject* Context, float Absorbed, float Lost);
    void Sound(const UObject* Context, FName Cue, const FVector& Position = FVector::ZeroVector);
}
