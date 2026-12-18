#pragma once

#include "CoreMinimal.h"
#include "RogueliteCombatState.h"

class ARogueliteEnemy;

// Only used by the campaign input verifier. Nothing below is copied into
// the player, their loadout, the running expedition or the saved history.
struct FRogueWeaponComparison
{
    struct FRoom
    {
        int32 Floor = 0, Id = INDEX_NONE, Kills = 0, Cycles = 0, Opportunities = 0, Uses = 0;
        int32 FirstWeapon = INDEX_NONE, AttackKeys = 0;
        double Started = 0.;
        float Skill = 0.f, Secondary = 0.f;
        FRogueWeaponRecord Before[3];
        bool bCredited[3] = {};
        FDelegateHandle DamageListener;
    } Room;

    struct FCoverage
    {
        int32 Landed = 0, Rooms = 0, Examples = 0;
    } Coverage[3];

    bool bAdaptive = false, bStarted = false, bCore = false, bValid = true;
    int32 Rooms = 0, Cycles = 0, Family = INDEX_NONE, FamilyKeys = 0;
    int32 LastFamilyCycle = 0, Changes = 0;
    FRogueWeaponRecord Previous[3];
    TSet<int32> Completed;

    // Observed live contacts. An ordinary hit, a headshot or a key press
    // on its own cannot stand in for an opening or a ranged shot.
    TWeakObjectPtr<ARogueliteEnemy> Stabbed, ShotTarget;
    int32 RecoveryHits = 0, NearContacts = 0, ShotPress = 0, ShotAttempts = 0;
    double RecoveryAt = -1., NearAt = -1., ShotAt = -1.;
    float ShotRange = 0.f, ShotDurability = 0.f;

    // Every change goes through the ordinary cycle button, including the
    // intervening weapon when two presses are needed to reach a slot.
    int32 Requested = INDEX_NONE, ChangeStart = 0, Candidate = INDEX_NONE, CycleFrom = INDEX_NONE;
    double NextReload = -1.;
    double CandidateAt = -1., HoldUntil = -1., NextCycle = -1., NextAim = -1., AimAt = -1.;
    double LastHit = -1., LastFallback = -1., NextLog = -1.;
    TWeakObjectPtr<ARogueliteEnemy> Aiming;

    const TCHAR* ModeName() const { return bAdaptive ? TEXT("adaptive") : TEXT("control"); }
    bool Active() const { return bAdaptive && bStarted && Room.Id != INDEX_NONE; }
};
