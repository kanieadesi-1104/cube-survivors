#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Engine/World.h"

// Let the existing combat planner drive each family. The only new action
// here is cycling through unlocked weapons with the configured Q/Y binding.
// Training contacts, devices, abilities and passive effects cannot supply a
// positive landed attack and real weapon damage in the per-family ledger.
bool ARogueliteDungeonVerification::TryWeaponInput()
{
    auto& W = JourneyInput.Weapons;
    if (!W.Required() || !JourneyInput.bEnabled || !JourneyInput.bSwap || JourneyInput.Precision.Required() ||
        !Mode->IsRunStarted() || Mode->IsRunOver() || !PC->IsGameplayInputAllowed()) return false;
    const int32 Current = Player->GetWeaponIndex();
    const double Now = GetWorld()->GetTimeSeconds();
    auto RecordHit = [&](int32 Family)
    {
        const auto& Stats = Player->Combat.Weapons[Family];
        if (Stats.Attempts<=0 || Stats.Landed<=0 || Stats.Damage<=0.f || AttackKeys<=W.LastPress) return false;
        UE_LOG(LogTemp, Display, TEXT("WEAPON_INPUT HIT device=%s family=%d attempts=%d landed=%d damage=%.2f attack_keys=%d"),
            JourneyInput.Device(), Family, Stats.Attempts, Stats.Landed, Stats.Damage, AttackKeys-W.LastPress);
        W.Mask |= 1 << (Family-W.Primary);
        W.LastPress = AttackKeys;
        W.LastCycle = JourneyInput.Cycles;
        return true;
    };
    if (W.Primary == INDEX_NONE)
    {
        if (Current != JourneyInput.FirstWeapon || Current != (JourneyInput.bGunner ? 3 : 0)) return false;
        W.Primary = Current;
        if (!RecordHit(Current)) { W.Primary = INDEX_NONE; return false; }
        W.CycleStart = JourneyInput.Cycles;
        // The first route for each class grants katana / rifle, then the
        // regular advance grants knife / SMG. Wait for the real grant.
        W.Desired = W.Primary + 2;
    }
    if (Current == W.Desired)
    {
        if (JourneyInput.Cycles <= W.LastCycle) { JourneyFail(TEXT("weapon-change-without-input")); return true; }
        if (W.bRestoring)
        {
            if (Player->Combat.SwitchReadyAt > Now) return true;
            W.bRestoring = false;
            if (W.Mask == 7)
            {
                W.bComplete = true;
                UE_LOG(LogTemp, Display, TEXT("WEAPON_INPUT COMPLETE families=3 restored=1 device=%s role=%d primary=%d cycles=%d"),
                    JourneyInput.Device(), int32(Player->GetRole()), W.Primary, JourneyInput.Cycles-W.CycleStart);
                return false;
            }
            W.LastCycle = JourneyInput.Cycles;
            W.Desired = W.Primary + 1;
        }
        else
        {
            if (!RecordHit(Current)) return false;
            W.bRestoring = true;
            W.Desired = W.Primary;
        }
    }
    if (!Player->IsWeaponUnlocked(W.Desired)) return false;
    // Release a continuous knife or trigger first. Do not interrupt a
    // committed strike, a reload, skill, burst windup or defensive dodge.
    Key(EKeys::LeftMouseButton,false);
    Key(EKeys::RightMouseButton,false);
    if (Now < W.NextCycle || Player->IsSwordSwinging() || Player->IsDashing() || Player->IsReloading() ||
        Player->Combat.SwitchReadyAt>Now || Player->Combat.SkillLockUntil>Now || Player->Combat.bBurstPrimed ||
        Pulses.Contains(EKeys::R)) return true;
    if (JourneyInput.Cycles-W.LastCycle >= 5)
    {
        JourneyFail(TEXT("weapon-cycle-stalled"));
        return true;
    }
    W.LastPress = AttackKeys;
    W.NextCycle = Now+.22;
    Pulse(EKeys::Q);
    UE_LOG(LogTemp, Display, TEXT("WEAPON_INPUT cycle=%d current=%d target=%d room=%d"),
        JourneyInput.Cycles-W.CycleStart, Current, W.Desired, Dungeon->GetCurrentRoomId());
    return true;
}
