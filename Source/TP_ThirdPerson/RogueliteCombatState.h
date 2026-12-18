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
    float Value(int32 Id, float First, float Second) const;
    FString DescribeOrder() const;
};

// A read-only view used by both live combat and pending reward cards.
// Changing the highlighted slot never mutates the player's equipment.
struct FRogueEquipment
{
    const FRogueCircuitBoard& Board;
    int32 Relic;
    float MaxStamina() const { return 100.f + Board.Value(14, 15, 25); }
    float StaminaRate() const { return 20.f + Board.Value(15, 3, 5); }
    float ShieldDelay() const { return 4.f - Board.Value(16, .5f, 1.f) + (Relic == 8 ? .5f : 0.f); }
    float PickupRange() const { return 850.f + Board.Value(17, 200, 300); }
    float SpeedBonus() const { return FMath::Min(.25f, Board.Value(17, .05f, .08f) - (Relic == 7 ? .05f : 0.f)); }
    float RangeScale(int32 Family) const { return Relic != 7 ? 1.f : Family < 3 ? 1.08f : 1.15f; }
    float AttackRate() const { return 1.f + Board.Value(13, .06f, .10f); }
    float DamageBonus(bool bFullShield) const
    {
        return Board.Value(12, .08f, .12f) + (Relic == 1 ? -.05f : Relic == 4 && bFullShield ? .08f : 0.f);
    }
    float SkillDelay() const { return Relic == 3 ? 2.f : 0.f; }
    int32 BurstCost() const { return Relic == 10 ? 115 : 100; }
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
    bool bRecorded = false, bLanded = false;
    FVector Origin = FVector::ZeroVector;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> Infused;
};

enum class ERogueSecondary : uint8
{
    Other, Burn, Cinder, Furnace, Shock, Arc, Steam, Conduction, Overload, Mastery, Ricochet, Bell, Burst, Count
};

struct FRogueWeaponRecord
{
    int32 Attempts = 0, Landed = 0, Headshots = 0;
    int32 Reloads = 0, Interrupted = 0, ExposedHits = 0;
    float Damage = 0, ReloadSeconds = 0;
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
    float FiringSince = -1, CalibrationAt = -1, ReloadLength = 0;
    int32 QueuedSlot = -1, PistolHeads = 0;
    bool bPistolEcho = false, bPistolRepel = false, bCalibratedShot = false, bManualReload = false;
    float LastBlocked = -100, InterruptedReload = -100, LootGlint = -100;
    // Presentation state is independent of attack and save timers.
    float RouteGlint = -100;
    float KnifePlantUntil = -1, KnifePlant = 0;
    float MantleAngle = 10, MantleVelocity = 0;
    float MantleRoll = 0, MantleRollVelocity = 0;
    float HemAngle = 10, HemVelocity = 0, HemRoll = 0, HemRollVelocity = 0;
    float LastMantleYaw = 0;
    bool bMantleStarted = false;
    bool bReloadPose = false;
    FVector LastReloadHand = FVector::ZeroVector;
    float FeedbackUntil = -1;
    FString Feedback;
    int32 TrainingHits = 0, TrainingSpread = 0, Reactions = 0;
    int32 PracticeNext = 0, PracticeReactions = 0, MasteryShots = 0;
    float PracticeInfusionAt = -1, SkillDamage = 0, HeadshotDamage = 0;
    float SecondaryBySource[int32(ERogueSecondary::Count)] = {};
    FRogueWeaponRecord Weapons[6];
    float TrainingDamage = 0, TrainingStagger = 0, SecondaryDamage = 0, WeaponDamage = 0;
    float TrainingPrimaryDamage = 0, TrainingVisibleUntil = -1;
    TWeakObjectPtr<ARogueliteEnemy> TrainingTarget;
    TSet<TWeakObjectPtr<ARogueliteEnemy>> TrainingContacts;
};
