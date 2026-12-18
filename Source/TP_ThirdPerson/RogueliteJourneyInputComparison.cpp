#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Engine/World.h"

// The two runs use the same room boundaries and the same direct-damage
// ledger. A change in equipped family never reassigns earlier damage.
void ARogueliteDungeonVerification::BeginWeaponRoom()
{
    auto& T = Weapons;
    if (T.Room.Id != INDEX_NONE)
    {
        T.bValid = false;
        FinishWeaponRoom();
    }
    auto& R = T.Room;
    R.Floor = Dungeon->GetFloorNumber();
    R.Id = Destination;
    R.Started = GetWorld()->GetTimeSeconds();
    R.Kills = Mode->GetKillCount();
    R.Cycles = JourneyInput.Cycles;
    R.AttackKeys = AttackKeys;
    R.Opportunities = Player->GetRouteTriggers();
    R.Uses = Player->GetRouteUses();
    R.Skill = Player->Combat.SkillDamage;
    R.Secondary = Player->Combat.SecondaryDamage;
    R.FirstWeapon = Player->GetWeaponIndex();
    InputShieldLost = InputHealthLost = 0.f;
    R.DamageListener = Player->OnDamageReceived.AddUObject(this, &ARogueliteDungeonVerification::RecordInputDamage);
    const int32 First = JourneyInput.bGunner ? 3 : 0;
    for (int32 I = 0; I < 3; ++I)
        T.Previous[I] = R.Before[I] = Player->Combat.Weapons[First+I];
    T.LastHit = R.Started;
    T.LastFamilyCycle = R.Cycles;
    T.Family = R.FirstWeapon;
    T.FamilyKeys = AttackKeys;
    T.Requested = T.Candidate = INDEX_NONE;
    T.HoldUntil = T.NextCycle = T.NextReload = T.NextAim = T.ShotAt = -1.;
    T.NearContacts = T.RecoveryHits = 0;
    T.Stabbed.Reset();
    T.ShotTarget.Reset();
    T.Aiming.Reset();
    T.AimAt = -1.;
    UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS BEGIN mode=%s role=%d floor=%d room=%d family=%d route=%d rank=%d"),
        T.ModeName(), int32(Player->GetRole()), R.Floor, R.Id, R.FirstWeapon,
        int32(Player->GetRoute()), Player->GetAdvance());
}

void ARogueliteDungeonVerification::ObserveWeaponContacts(int32 Slot, double Now)
{
    auto& T = Weapons;
    auto& R = T.Room;
    const auto& Earlier = T.Previous[Slot];
    const auto& Live = Player->Combat.Weapons[T.Family];
    if (T.bAdaptive && Live.Interrupted > Earlier.Interrupted)
    {
        // The real magazine is still partial. Resume it or retry an empty
        // one after the dodge, without crediting a completed fast reload.
        T.NextReload = Now + .2;
        UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS INTERRUPTED action=reload floor=%d room=%d family=%d ammo=%d uses=%d"),
            R.Floor, R.Id, T.Family, Player->GetMagazineAmmo(), Player->GetRouteUses());
    }
    const bool bLanded = Live.Landed > Earlier.Landed && Live.Damage > Earlier.Damage;
    const bool bRecorded = bLanded && AttackKeys > T.FamilyKeys;
    if (bLanded) T.LastHit = Now;
    if (bRecorded)
    {
        auto& C = T.Coverage[Slot];
        C.Landed += Live.Landed - Earlier.Landed;
        if (!R.bCredited[Slot])
        {
            R.bCredited[Slot] = true;
            ++C.Rooms;
            UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS CONTACT floor=%d room=%d family=%d rooms=%d hits=%d damage=%.2f"),
                R.Floor, R.Id, T.Family, C.Rooms, C.Landed, Live.Damage-Earlier.Damage);
        }
    }

    const TCHAR* Proof = nullptr;
    float Range = 0.f;
    double Span = 0.;
    if (T.Family == 1)
    {
        // A hit is delivered during the blade window, not necessarily on
        // the frame when a press is accepted. Read the real contact target.
        if (T.Stabbed.IsValid() && !T.Stabbed->IsRecovering() && !T.Stabbed->IsStaggered())
            T.Stabbed.Reset();
        if (bRecorded)
        {
            auto* Foe = Player->KnifeChainTarget.Get();
            const bool bOpen = Foe && (Foe->IsRecovering() || Foe->IsStaggered());
            if (!bOpen || T.Stabbed.Get()!=Foe || Now-T.RecoveryAt>.8)
            {
                T.Stabbed = Foe;
                T.RecoveryHits = 0;
                T.RecoveryAt = Now;
            }
            if (bOpen && ++T.RecoveryHits == 3)
            {
                Range = float(FVector::Dist2D(Foe->GetActorLocation(), Player->GetActorLocation()));
                Proof = TEXT("three-stabs-in-opening");
                Span = Now-T.RecoveryAt;
            }
        }
    }
    else if (T.Family == 2 && bRecorded)
    {
        for (const auto& Weak : Player->DirectBladeTargets)
        {
            const auto* Foe = Weak.Get();
            if (!Foe || Foe->IsGuard() || (!Foe->IsRanged() && !Foe->IsAirborneFoe() &&
                Foe->GetEnemyType()!=ERogueliteEnemyType::Runner)) continue;
            Range = float(FVector::Dist2D(Foe->GetActorLocation(),Player->GetActorLocation()));
            Proof = TEXT("katana-mobile-or-ranged");
            break;
        }
    }
    else if (T.Family == 4)
    {
        // CloseHits is the gameplay window. Only the fourth direct hit in
        // 0.8 s at <= 7 m consumes three active contacts during uninterrupted
        // fire. Empty magazines and manual reloads also clear it, so exclude
        // those frames even when the bullet happened to land.
        const int32 Near = Player->Combat.CloseHits.Num();
        if (bRecorded && T.NearContacts == 3 && Near == 0 && Player->Combat.bRoomActive &&
            Player->GetMagazineAmmo()>0 && !Player->IsReloading() && Live.Reloads == Earlier.Reloads &&
            Now-T.NearAt <= .8 + UE_KINDA_SMALL_NUMBER)
        {
            Proof = TEXT("four-in-magazine");
            Span = Now-T.NearAt;
        }
        T.NearAt = Near > 0 ? Player->Combat.CloseHits[0] : -1.;
        T.NearContacts = Near;
    }
    else if (T.Family == 5 && T.ShotAt >= 0.)
    {
        const auto* Foe = T.ShotTarget.Get();
        if (bRecorded && Foe && Player->IsManualAiming() && Live.Attempts==T.ShotAttempts+1 &&
            AttackKeys==T.ShotPress && T.ShotRange>780.f && Now-T.ShotAt < .2 &&
            Foe->GetHealth()+Foe->GetBarrier() < T.ShotDurability)
        {
            Range = float(FVector::Dist2D(Foe->GetActorLocation(),Player->GetActorLocation()));
            if (Range > 780.f) Proof = TEXT("aimed-beyond-assist");
        }
        if (Live.Attempts > T.ShotAttempts || Now-T.ShotAt >= .2) T.ShotAt = -1.;
    }
    if (Proof)
    {
        auto& C = T.Coverage[Slot];
        ++C.Examples;
        if (C.Examples == 1 || C.Examples % 10 == 0)
        {
            const FString Where = T.Family == 4 ? TEXT("limit_cm=700") :
                FString::Printf(TEXT("distance=%.1f"),Range);
            UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS PROOF floor=%d room=%d family=%d example=%s count=%d %s window_s=%.3f damage=%.2f"),
                R.Floor, R.Id, T.Family, Proof, C.Examples, *Where, Span, Live.Damage-Earlier.Damage);
        }
    }
}

void ARogueliteDungeonVerification::ObserveWeaponRoom()
{
    auto& T = Weapons;
    const int32 Family = Player->GetWeaponIndex();
    const int32 First = JourneyInput.bGunner ? 3 : 0;
    const double Now = GetWorld()->GetTimeSeconds();
    // Neither the tutorial, the manual reload check nor the one-hit
    // weapon check can provide coverage for a tactical comparison.
    if (!T.bStarted && JourneyInput.Weapons.bComplete)
    {
        T.bStarted = true;
        T.FamilyKeys = AttackKeys;
        T.Family = Family;
        T.LastFamilyCycle = JourneyInput.Cycles;
        T.LastHit = Now;
        UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS START mode=%s floor=%d room=%d family=%d cycles=%d"),
            T.ModeName(), T.Room.Floor, T.Room.Id, Family, JourneyInput.Cycles);
    }
    if (T.bStarted && Family != T.Family)
    {
        if (JourneyInput.Cycles<=T.LastFamilyCycle)
        {
            T.bValid = false;
            UE_LOG(LogTemp, Error, TEXT("WEAPON_TACTICS UNREQUESTED previous=%d current=%d cycles=%d"),
                T.Family, Family, JourneyInput.Cycles);
        }
        ++T.Changes;
        T.LastFamilyCycle = JourneyInput.Cycles;
        T.Family = Family;
        T.FamilyKeys = AttackKeys;
        T.NearContacts = T.RecoveryHits = 0;
        T.ShotAt = -1.;
    }
    if (T.bStarted && Family >= First && Family < First+3)
        ObserveWeaponContacts(Family-First, Now);
    for (int32 I = 0; I < 3; ++I) T.Previous[I] = Player->Combat.Weapons[First+I];

    const auto& Map = Dungeon->GetRooms();
    if (Mode->IsRunOver() || T.Room.Floor!=Dungeon->GetFloorNumber() || !Map.IsValidIndex(T.Room.Id) ||
        Map[T.Room.Id].State != ERogueliteRoomState::Combat) FinishWeaponRoom();
}

void ARogueliteDungeonVerification::FinishWeaponRoom()
{
    auto& T = Weapons;
    auto& R = T.Room;
    if (T.Active())
    {
        ReleaseWeaponSight();
        Key(EKeys::LeftMouseButton,false);
    }
    Player->OnDamageReceived.Remove(R.DamageListener);
    const int32 First = JourneyInput.bGunner ? 3 : 0;
    FString Summary;
    float Damage = 0.f;
    int32 Landed = 0;
    for (int32 I = 0; I < 3; ++I)
    {
        const int32 Id = First+I;
        const auto& A = R.Before[I];
        const auto& B = Player->Combat.Weapons[Id];
        Summary += FString::Printf(TEXT(" f%d_hits=%d/%d f%d_damage=%.2f f%d_reloads=%d f%d_reload_s=%.2f f%d_breaks=%d f%d_heads=%d"),
            Id, B.Landed-A.Landed, B.Attempts-A.Attempts, Id, B.Damage-A.Damage, Id, B.Reloads-A.Reloads,
            Id, B.ReloadSeconds-A.ReloadSeconds, Id, B.Interrupted-A.Interrupted, Id, B.Headshots-A.Headshots);
        Damage += B.Damage - A.Damage;
        Landed += B.Landed - A.Landed;
    }
    const int32 SceneKey = R.Floor*100 + R.Id;
    const double Elapsed = GetWorld()->GetTimeSeconds()-R.Started;
    const bool bCore = R.Floor == 4 && R.Id == 0;
    const bool bComplete = !Player->IsDead() && Elapsed > 0. && !T.Completed.Contains(SceneKey) &&
        Mode->GetKillCount() > R.Kills && Damage > 0.f && Landed > 0 && AttackKeys > R.AttackKeys &&
        (!bCore || Mode->DidWin());
    T.Completed.Add(SceneKey);
    T.bValid &= bComplete;
    T.bCore |= bCore && bComplete;
    ++T.Rooms;
    T.Cycles += JourneyInput.Cycles - R.Cycles;
    UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS ROOM mode=%s role=%d floor=%d room=%d seconds=%.3f shield=%.2f hp=%.2f kills=%d cycles=%d opportunities=%d uses=%d%s weapon=%.2f skill=%.2f secondary=%.2f attack_keys=%d start_family=%d end_family=%d complete=%d"),
        T.ModeName(), int32(Player->GetRole()), R.Floor, R.Id, Elapsed, InputShieldLost, InputHealthLost,
        Mode->GetKillCount()-R.Kills, JourneyInput.Cycles-R.Cycles, Player->GetRouteTriggers()-R.Opportunities,
        Player->GetRouteUses()-R.Uses, *Summary, Damage, Player->Combat.SkillDamage-R.Skill,
        Player->Combat.SecondaryDamage-R.Secondary, AttackKeys-R.AttackKeys, R.FirstWeapon, Player->GetWeaponIndex(), bComplete);
    R = FRogueWeaponComparison::FRoom();
}

bool ARogueliteDungeonVerification::ReportWeaponComparison() const
{
    const auto& T = Weapons;
    const auto& Close = T.Coverage[1];
    const auto& Reach = T.Coverage[2];
    const bool bPractised = T.Changes >= 3 && Close.Landed >= 8 && Reach.Landed >= 8 &&
        Close.Rooms >= 2 && Reach.Rooms >= 2 && Close.Examples > 0 && Reach.Examples > 0;
    bool bMainRooms = true;
    for (int32 Region=1; Region<=3; ++Region)
        for (int32 Id=1; Id<=4; ++Id)
            bMainRooms &= T.Completed.Contains(Region*100+Id);
    const bool bComplete = T.bStarted && T.bValid && bMainRooms && T.bCore && LastInputLockedWedges == 3 &&
        T.Rooms == Bought+1 && T.Room.Id == INDEX_NONE && (!T.bAdaptive || bPractised);
    UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS COMPLETE mode=%s role=%d rooms=%d core=%d wedges=%d cycles=%d close_hits=%d close_rooms=%d reach_hits=%d reach_rooms=%d close_proof=%d reach_proof=%d valid=%d"),
        T.ModeName(), int32(Player->GetRole()), T.Rooms, T.bCore, LastInputLockedWedges, T.Cycles,
        Close.Landed, Close.Rooms, Reach.Landed, Reach.Rooms, Close.Examples, Reach.Examples, bComplete);
    return bComplete;
}

void ARogueliteDungeonVerification::LogWeaponFailure(const TCHAR* Reason) const
{
    const auto& T = Weapons;
    UE_LOG(LogTemp, Error, TEXT("WEAPON_TACTICS FAIL mode=%s reason=%s floor=%d room=%d rooms=%d smoke=%d family=%d requested=%d cycles=%d changes=%d aiming=%d ammo=%d close_hits=%d close_rooms=%d reach_hits=%d reach_rooms=%d close_proof=%d reach_proof=%d"),
        T.ModeName(), Reason, T.Room.Floor, T.Room.Id, T.Rooms, JourneyInput.Weapons.bComplete,
        Player ? Player->GetWeaponIndex() : -1, T.Requested, JourneyInput.Cycles, T.Changes, T.Aiming.IsValid(),
        Player ? Player->GetMagazineAmmo() : -1, T.Coverage[1].Landed, T.Coverage[1].Rooms,
        T.Coverage[2].Landed, T.Coverage[2].Rooms, T.Coverage[1].Examples, T.Coverage[2].Examples);
}
