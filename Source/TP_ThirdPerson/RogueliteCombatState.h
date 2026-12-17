#pragma once

#include "CoreMinimal.h"

class ARogueliteEnemy;

// Slot order determines the next infusion. A fusion keeps the original
// sequence even when the two ingredients were separated by a third element.
struct FRogueCircuitBoard
{
    int32 Slots[3] = {-1, -1, -1};
    int32 Ranks[3] = {};
    int32 Order[3] = {-1, -1, -1};
    int32 Next = 0;
    bool bCombined = false;

    int32 Find(int32 Id) const;
    int32 Rank(int32 Id) const;
    int32 Combination() const;
    bool CanFuse(int32 Recipe) const;
    bool Fuse(int32 Recipe);
    bool Fit(int32 Id, int32 Rank, int32 Replace);
    void SortElements(bool bPreserveOrder);
    bool IsValid() const;
    int32 ConsumeInfusion();
};

// State owned by a target for the duration of one encounter. Actor references
// only live in combat and are never part of a safe-node save.
struct FRogueTargetEffects
{
    float BurnTickAt = -1, BurnDamage = 0, WetUntil = -1, ShockUntil = -1;
    float ReactionReadyAt = -1, BreachUntil = -1;
    int32 BurnTicks = 0, ShockDamage = 0;
    bool bWallBroken = false;
};

struct FRogueStrike
{
    int32 Element = -1;
    bool bRolled = false, bReturn = false, bShadow = false, bCalibrated = false;
    bool bEcho = false, bRepel = false;
    FVector Origin = FVector::ZeroVector;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> Infused;
};

// All countdowns below are game time deadlines. Pausing the world also
// pauses attack restrictions, element preparation and every ability.
struct FRogueCombatState
{
    FRogueCircuitBoard Board;
    int32 Variants[6] = {};
    int32 Relic = -1, Skill = 0, Outfit = 0;
    int32 Burst = 0, BurstStabs = 0;
    bool bBurstUnlocked = false, bBurstPrimed = false;
    float SkillReadyAt = -1, BurstStart = -1, BurstEnd = -1;
    float SkillStarted = -100, SkillLockUntil = -1, ParryUntil = -1, CounterUntil = -1;
    float BurstWaveAt = -1, BurstAmmoAt = -1;
    FVector SkillFacing = FVector::ForwardVector;
    FVector SkillOrigin = FVector::ZeroVector, SkillTravel = FVector::ZeroVector;
    float SkillMoveAlpha = 0;
    bool bSkillMoving = false, bRoundFlying = false;
    FVector RoundPosition = FVector::ZeroVector, RoundDirection = FVector::ForwardVector;
    float RoundTravel = 0, SkillPower = 1;
    float ChargeTimes[2] = {-100, -100};
    TSet<TWeakObjectPtr<ARogueliteEnemy>> Kills;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, int32> BossPhases;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> Threats;
    TSet<TWeakObjectPtr<AActor>> Dodged;

    FRogueStrike Strike;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, FRogueTargetEffects> Targets;
    TMap<TWeakObjectPtr<ARogueliteEnemy>, float> ArcHits;
    float InfusionAt = -1, CinderAt = -1, ArcAt = -1, FurnaceUntil = -1;
    float TidalAt = -1, TidalCheckAt = -1, TideSpeedUntil = -1, TideSpeedAt = -1;
    float BatteryUntil = -1, PhaseUntil = -1, PhaseAt = -1;
    float ClaspAt = -1, RotorAt = -1;
    bool bClaspReady = false, bEarlyShield = false, bBellUsed = false;
    bool bPendingFirstShield = false;
    bool bDriftUsed = false, bRotorReady = false, bFlaskUsed = false;
    bool bRoomActive = false, bNormalRoom = false, bSecondary = false;
    TArray<float> CloseHits;
    int32 DangerDodges = 0, GoldRemainder = 0, ForgeDelta = 0;
    int32 RivetHits = 0, BreachHits = 0, KatanaHits = 0;
    TWeakObjectPtr<ARogueliteEnemy> RivetTarget, BreachTarget;

    float AttackReadyAt = -1, SwitchReadyAt = -1, ShadowUntil = -1;
    float FiringSince = -1, StoppedSince = -1, ReloadLength = 0;
    int32 QueuedSlot = -1, PistolHeads = 0;
    bool bPistolEcho = false, bPistolRepel = false, bCalibratedShot = false, bManualReload = false;
    float LastBlocked = -100, InterruptedReload = -100, LootGlint = -100;
    float MantleAngle = 0, MantleVelocity = 0;
    float FeedbackUntil = -1;
    FString Feedback;
    int32 TrainingHits = 0, TrainingSpread = 0, Reactions = 0;
    float TrainingDamage = 0, TrainingStagger = 0, SecondaryDamage = 0, WeaponDamage = 0;
    TWeakObjectPtr<ARogueliteEnemy> TrainingTarget;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> TrainingContacts;
};
