#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteDungeon.h"
#include "RogueliteExpedition.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

void ARoguelitePlayerCharacter::BeginCombatRoom(bool bNormalRoom)
{
    Combat.bRoomActive = true;
    Combat.bNormalRoom = bNormalRoom;
    PracticePistolHeads = 0;
    bPracticePistolEcho = false;
    Combat.Kills.Reset();
    Combat.BossPhases.Reset();
    Combat.Threats.Reset();
    Combat.Dodged.Reset();
    Combat.Targets.Reset();
    Combat.ArcHits.Reset();
    Combat.CloseHits.Reset();
    NearShotTimes.Reset();
    StabContacts = 0;
    StabTarget.Reset();
    const float PreviousDelay = ShieldDelay();
    Combat.bEarlyShield = Combat.Relic == 2 && Health < MaxHealth * .5f;
    UpdateShieldDelay(PreviousDelay);
    Combat.bBellUsed = Combat.bDriftUsed = Combat.bFlaskUsed = false;
    Combat.DangerDodges = 0;
    Combat.RivetTarget.Reset();
    Combat.RivetHits = 0;
}

void ARoguelitePlayerCharacter::CollectDroppedGold(int32 Amount)
{
    if (Amount <= 0 || bDead) return;
    int32 Loss = 0;
    if (Combat.Relic == 11 && Combat.bNormalRoom)
    {
        // Carry fractional deductions between small drops. Rounding each 3–5
        // coin pickup separately would make a ten percent trade-off disappear.
        Combat.GoldRemainder += Amount;
        Loss = Combat.GoldRemainder / 10;
        Combat.GoldRemainder %= 10;
        Combat.ForgeDelta -= Loss;
    }
    AddGold(Amount - Loss);
    if (Loss > 0) SetCombatFeedback(FString::Printf(TEXT("锻火印 · 本局净收支 %+d 金"), Combat.ForgeDelta));
    RogueExpedition::Sound(this, TEXT("Coin"), GetActorLocation());
}

void ARoguelitePlayerCharacter::CollectRoomLoot()
{
    if (bDead || !bRunActive) return;
    for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Collect(this);
    Combat.bRoomActive = Combat.bNormalRoom = false;
    Combat.bEarlyShield = false;
    Combat.Threats.Reset();
    Combat.Dodged.Reset();
}

void ARoguelitePlayerCharacter::CollectRoomRewards(bool bBoss)
{
    if (!Combat.bRoomActive || bDead || !bRunActive) return;
    CollectRoomLoot();
    if (!bBoss) AddExperience(6);
    AddGold(bBoss ? 60 : 20);
#if !UE_BUILD_SHIPPING
    LogCombatTotals(false);
#endif
}

#if !UE_BUILD_SHIPPING
void ARoguelitePlayerCharacter::LogCombatTotals(bool bFinal) const
{
    // The core has no reward chest, so the input observer also asks for
    // one final snapshot after the run has ended. Both use the live ledger.
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const auto* Map = Mode ? Mode->GetDungeon() : nullptr;
    const int32 First = Role == ERogueliteRole::Gunner ? 3 : 0;
    FString Families;
    for (int32 Id = First; Id < First + 3; ++Id)
    {
        const auto& Row = Combat.Weapons[Id];
        if (!Row.Attempts && !Row.Reloads) continue;
        Families += FString::Printf(TEXT(" f%d_hits=%d/%d f%d_damage=%.2f f%d_heads=%d f%d_reloads=%d f%d_reload_s=%.2f f%d_breaks=%d f%d_exposed=%d"),
            Id, Row.Landed, Row.Attempts, Id, Row.Damage, Id, Row.Headshots, Id, Row.Reloads,
            Id, Row.ReloadSeconds, Id, Row.Interrupted, Id, Row.ExposedHits);
    }
    float CircuitDamage = 0;
    for (int32 I = int32(ERogueSecondary::Burn); I <= int32(ERogueSecondary::Overload); ++I)
        CircuitDamage += Combat.SecondaryBySource[I];
    const float Total = Combat.WeaponDamage + Combat.SkillDamage + Combat.SecondaryDamage;
    UE_LOG(LogTemp, Display, TEXT("%s seed=%d floor=%d room=%d role=%d weapon=%.2f skill=%.2f secondary=%.2f circuit=%.2f circuit_pct=%.2f reactions=%d route=%d triggers=%d stamina=%.1f gold=%d%s route_uses=%d route_partial=%d route_shield=%.1f"),
        bFinal ? TEXT("EXPEDITION_COMBAT_FINAL") : TEXT("EXPEDITION_COMBAT_TOTAL"),
        Mode ? Mode->GetRunSeed() : 0, Map ? Map->GetFloorNumber() : 0, Map ? Map->GetCurrentRoomId() : 0,
        int32(Role), Combat.WeaponDamage, Combat.SkillDamage, Combat.SecondaryDamage, CircuitDamage,
        Total > 0 ? 100.f * CircuitDamage / Total : 0.f, Combat.Reactions, int32(Route), RouteTriggers, StaminaSpent, Gold, *Families,
        GetRouteUses(), bPartialRouteUses, RouteShieldRestored);
}
#endif

void ARoguelitePlayerCharacter::LoseEventHealth(float Amount)
{
    LoseEventHealth(Amount, TEXT("跌落"));
}

void ARoguelitePlayerCharacter::LoseEventHealth(float Amount, const FString& Cause)
{
    if (!bRunActive || bDead || Amount <= 0 || GetWorld()->IsPaused()) return;
    const float Lost = FMath::Min(Amount, Health);
    Health -= Lost;
    RecentDamageTime = CombatTime();
    Combat.TidalCheckAt = -1;
    RogueExpedition::Threat(this, GetActorLocation(), TEXT("断桥机关"), Cause);
    RogueExpedition::Hit(this, 0, Lost);
    OnDamageReceived.Broadcast(0, Lost);
    if (Health > 0) return;
    bDead = true;
    SetRunActive(false);
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->EndRun(false);
}

FString ARoguelitePlayerCharacter::GetRouteUsageReadout() const
{
    const TCHAR* Trigger;
    const TCHAR* Benefit;
    switch (Route)
    {
    case ERogueRoute::Sweep:     Trigger = TEXT("一挥多敌"); Benefit = TEXT("实际回体"); break;
    case ERogueRoute::Stab:      Trigger = TEXT("三连刺");   Benefit = TEXT("优惠闪避"); break;
    case ERogueRoute::Precision: Trigger = TEXT("手瞄爆头"); Benefit = TEXT("快装完成"); break;
    case ERogueRoute::Skirmish:  Trigger = TEXT("近距连击"); Benefit = TEXT("加速移动"); break;
    default: return {};
    }
    const FString Count = GetRouteUses() < 0 ? FString(TEXT("旧档未记录")) :
        FString::Printf(TEXT("%s%d 次"), bPartialRouteUses ? TEXT("续玩后 ") : TEXT(""), RouteUses);
    return FString::Printf(TEXT("%s %d 次　%s %s"), Trigger, RouteTriggers, Benefit, *Count);
}

FString ARoguelitePlayerCharacter::GetRouteRules() const
{
    const auto* Row = FindRouteRow(Route, Advance);
    FString Result = GetRouteReadout();
    if (Row)
    {
        Result += TEXT("\n") + GetRouteUsageReadout();
        if (Advance)
            if (const auto* Base = FindRouteRow(Route, 0)) Result += TEXT("\n基础    ") + Base->Description;
        Result += (Advance ? TEXT("\n进阶    ") : TEXT("\n")) + Row->Description;
    }
    if (!Row) Result += Role == ERogueliteRole::Gunner ?
        TEXT("\n精准靠手瞄爆头抢换弹时间。\n游击靠近距连射争取移速。") :
        TEXT("\n横扫同时命中多敌能回体力。\n连刺持续追击能降低闪避消耗。");
    else if (!Advance) Result += TEXT("\n下一只银箱或金箱可选择进阶。");
    Result += bChestMastery ? TEXT("\n\n已取得本局精通") : TEXT("\n\n首位区域守卫金箱授予精通。");
    Result += Role == ERogueliteRole::Gunner ? TEXT("\n每射出五发，若第五发命中，\n向可见次目标弹射 50% 伤害。") :
        TEXT("\n长刃每三次有效攻击追加 65% 剑气。\n小刀对同一目标六连刺回 6 体力。");
    return Result;
}

FString ARoguelitePlayerCharacter::GetExperienceReadout() const
{
    return NextLevelExperience>0 ? FString::Printf(TEXT("经验 %d / %d"),Experience,NextLevelExperience) : TEXT("已满级");
}

FString ARoguelitePlayerCharacter::GetVitalReadout() const
{
    const FString Progress = GetExperienceReadout();
    return FString::Printf(TEXT("等级 %d    %s\n生命 %.1f / %.0f    护盾 %.1f / %.0f\n自然回盾等待 %.1f 秒\n体力 %.1f / %.0f    每秒回复 %.0f\n下次闪避耗 %.0f    位移 %.1f 米\n持续 %.2f 秒    无敌 0.18 秒\n地面移速 %+.0f%%    拾取 %.1f 米"),
        Level, *Progress, Health, MaxHealth, Shield, MaxShield, ShieldDelay(), Stamina, MaxStamina, StaminaPerSecond,
        GetRouteDashCost(), DashDistanceCm / 100.f, DashDurationSeconds, GetGroundSpeedBonus() * 100.f, GetPickupRange() / 100.f);
}

FString ARoguelitePlayerCharacter::GetCombatLedger() const
{
    FString Result = FString::Printf(TEXT("总伤害 %.1f    武器 %.1f\n技能 %.1f    次级伤害 %.1f\n反应 %d 次\n%s\n爆头 %d 次    弹开 %d 次\n体力消耗 %.0f    换弹 %d 次\n\n收入 %d 金    已花 %d 金\n钱包 %d 金    本区付费箱 %d 次"),
        Combat.WeaponDamage + Combat.SkillDamage + Combat.SecondaryDamage, Combat.WeaponDamage,
        Combat.SkillDamage, Combat.SecondaryDamage, Combat.Reactions,
        Route == ERogueRoute::None ? TEXT("路线未选") : *GetRouteUsageReadout(), HeadshotCount,
        DeflectedCount, StaminaSpent, ReloadCount, GoldCollected, GoldSpent, Gold, PaidPurchases);
    if (Route == ERogueRoute::Precision && Advance == 2)
        Result += FString::Printf(TEXT("\n整备回盾 %.0f"), RouteShieldRestored);
    if (Combat.Relic == 11 || Combat.ForgeDelta)
        Result += FString::Printf(TEXT("\n锻火印本局 %+d 金"), Combat.ForgeDelta);
    return Result;
}

FString ARoguelitePlayerCharacter::GetInfusionOrder() const
{
    return Combat.Board.DescribeOrder();
}

FString FRogueCircuitBoard::DescribeOrder() const
{
    FString Text;
    for (int32 I = 0; I < 3 && Order[I] >= 0; ++I)
    {
        if (!Text.IsEmpty()) Text += TEXT(" → ");
        if (I == Next) Text += TEXT("◆");
        const int32 Id = Order[I];
        Text += Id == 0 ? TEXT("火") : Id == 4 ? TEXT("水") : TEXT("磁");
    }
    return Text;
}

FString ARoguelitePlayerCharacter::GetBuildReadout() const
{
    FString Result = GetRouteReadout();
    if (const auto* Row = FindRouteRow(Route, Advance))
        Result += TEXT("\n") + GetRouteUsageReadout() + TEXT("\n") + Row->Description;
    Result += FString::Printf(TEXT("\n%s　%s · 冷却 %.1f 秒　%s %d/%d"), GetWeaponName(), *SkillLabel(Role, Combat.Skill),
        GetSkillCooldownDuration(), !Combat.bBurstUnlocked ? TEXT("爆发待解锁") :
        Role == ERogueliteRole::Gunner ? TEXT("同步射击") : TEXT("展开刃环"), Combat.Burst, GetBurstCost());
    const int32 First = Role == ERogueliteRole::Gunner ? 3 : 0;
    FString Gear;
    for (int32 Id = First; Id < First + 3; ++Id)
    {
        if (!Gear.IsEmpty()) Gear += TEXT("　");
        Gear += FString::Printf(TEXT("%d · %s"), Id - First + 1, *WeaponLabel(Id, GetWeaponVariant(Id)));
    }
    Result += TEXT("\n") + Gear;
    for (int32 Slot = 0; Slot < 3; ++Slot)
    {
        const int32 Id = GetCircuitId(Slot), Rank = GetCircuitRank(Id);
        Result += FString::Printf(TEXT("\n%d　%s　%s"), Slot + 1, *CircuitLabel(Id, Rank), *CircuitDescription(Id, Rank));
    }
    const FString Order = GetInfusionOrder();
    if (!Order.IsEmpty()) Result += TEXT("\n赋能每 0.75 秒 · ") + Order;
    Result += FString::Printf(TEXT("\n%s　%s"), *RelicLabel(Combat.Relic), *RelicDescription(Combat.Relic));
    if (Combat.Relic == 11 || Combat.ForgeDelta)
        Result += FString::Printf(TEXT("　锻火印本局 %+d 金"), Combat.ForgeDelta);
    Result += FString::Printf(TEXT("\n直击 %.1f　次级 %.1f　元素反应 %d 次　体力每秒 +%.0f　回盾等待 %.1f 秒"),
        Combat.WeaponDamage, Combat.SecondaryDamage, Combat.Reactions, StaminaPerSecond, ShieldDelay());
    return Result;
}

void ARoguelitePlayerCharacter::BeginVariantTrial(int32 Family, int32 Variant)
{
    if (bDead || Family < 0 || Family >= 6 || Variant < 0 || Variant > 2 ||
        (Family < 3) != (Role == ERogueliteRole::Swordfighter)) return;
    EndVariantTrial();
    TArray<uint8> Saved;
    {
        FMemoryWriter Writer(Saved, true);
        SerializeCombat(Writer);
        if (Writer.IsError()) return;
    }
    if (GetWeaponVariant(Family) != Variant)
    {
        if (!GrantVariant(Family, Variant)) return;
    }
    else EquipWeapon(Family);
    TrialBackup = MoveTemp(Saved);
    MagazineAmmo = MagazineCapacity;
    Combat.TrainingTarget.Reset();
    SetStatusMessage(FString::Printf(TEXT("试用 · %s　结束后恢复原装备"), GetWeaponName()));
}

void ARoguelitePlayerCharacter::EndVariantTrial()
{
    if (TrialBackup.IsEmpty()) return;
    TArray<uint8> Saved = MoveTemp(TrialBackup);
    FMemoryReader Reader(Saved, true);
    SerializeCombat(Reader);
    ensure(!Reader.IsError() && Reader.AtEnd());
}

void ARoguelitePlayerCharacter::SerializeExpedition(FArchive& Ar)
{
    if (Ar.IsSaving() && !TrialBackup.IsEmpty())
    {
        Ar.Serialize(TrialBackup.GetData(), TrialBackup.Num());
        return;
    }
    if (!Ar.IsLoading()) { SerializeCombat(Ar); return; }
    // The outer file owns checksums. A schema or value failure still leaves
    // the current character intact, including its original equipped family.
    TArray<uint8> Previous;
    {
        FMemoryWriter Backup(Previous, true);
        SerializeCombat(Backup);
    }
    SerializeCombat(Ar);
    if (Ar.IsError())
    {
        FMemoryReader Restore(Previous, true);
        SerializeCombat(Restore);
    }
    else TrialBackup.Reset();
}

void ARoguelitePlayerCharacter::SerializeCombat(FArchive& Ar)
{
    const bool bLoad = Ar.IsLoading();
    constexpr uint32 BaseHeader = 0x43554232, DetailedHeader = 0x43554233, Header = 0x43554234;
    uint32 Magic = Header;
    uint8 SavedRole = uint8(Role);
    Ar << Magic << SavedRole;
    if (Ar.IsError() || (Magic != Header && Magic != DetailedHeader && Magic != BaseHeader) || SavedRole != uint8(Role)) { Ar.SetError(); return; }
    if (bLoad)
    {
        Combat = FRogueCombatState();
        PracticePistolHeads = 0;
        bPracticePistolEcho = false;
    }
    const double Now = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.;
    auto Timer = [&](auto& Value)
    {
        double Left = Value < 0 ? -1. : FMath::Max(0., double(Value) - Now);
        Ar << Left;
        if (!FMath::IsFinite(Left) || Left < -1. || Left > 600.) { Ar.SetError(); return; }
        if (bLoad) Value = Left < 0 ? -1. : Now + Left;
    };
    uint8 SavedRoute = uint8(Route);
    Ar << Health << MaxHealth << Shield << MaxShield << Stamina << MaxStamina
       << Experience << Level << NextLevelExperience << Gold << GoldCollected << GoldSpent
       << PaidPurchases << RewardRevision << SavedRoute << Advance << RouteTriggers
       << AttackSequence << WideBladeSwings << bChestTechnique << bChestMastery << WeaponIndex << UnlockedWeapons
       << MagazineAmmo << ReloadRemaining << bEnhancedReload << ReloadCount << HeadshotCount << DeflectedCount
       << StaminaSpent << CompletedDashCount << PassiveShieldRestored << LevelShieldRestored << RouteShieldRestored
       << GuardedHitCount << ShieldRegenElapsed << ShieldPerSecond;
    for (int32 I = 0; I < 6; ++I) Ar << Combat.Variants[I] << StoredMagazines[I];
    for (int32 I = 0; I < 3; ++I) Ar << Combat.Board.Slots[I] << Combat.Board.Ranks[I] << Combat.Board.Order[I];
    Ar << Combat.Board.Next << Combat.Board.bCombined << Combat.Relic << Combat.Skill << Combat.Outfit
       << Combat.Burst << Combat.BurstStabs << Combat.bBurstUnlocked << Combat.bBurstPrimed
       << Combat.bClaspReady << Combat.bRotorReady << Combat.GoldRemainder << Combat.ForgeDelta
       << Combat.KatanaHits << Combat.PistolHeads << Combat.bPistolEcho << Combat.bPistolRepel
       << Combat.bCalibratedShot << Combat.bManualReload << Combat.ReloadLength
       << Combat.WeaponDamage << Combat.SecondaryDamage << Combat.Reactions << Combat.bPendingFirstShield;
    Timer(NextShieldPointAt); Timer(HitProtectionUntil); Timer(InvulnerableUntil);
    Timer(ReadyUntil); Timer(SpeedUntil); Timer(RouteCooldownUntil); Timer(FollowUntil);
    Timer(Combat.AttackReadyAt); Timer(Combat.SwitchReadyAt); Timer(Combat.ShadowUntil);
    Timer(Combat.SkillReadyAt); Timer(Combat.BurstStart); Timer(Combat.BurstEnd);
    Timer(Combat.BurstWaveAt); Timer(Combat.BurstAmmoAt); Timer(Combat.CounterUntil);
    Timer(Combat.InfusionAt); Timer(Combat.CinderAt); Timer(Combat.ArcAt); Timer(Combat.FurnaceUntil);
    Timer(Combat.TidalAt); Timer(Combat.TidalCheckAt); Timer(Combat.TideSpeedUntil); Timer(Combat.TideSpeedAt);
    Timer(Combat.BatteryUntil); Timer(Combat.PhaseUntil); Timer(Combat.PhaseAt);
    Timer(Combat.ClaspAt); Timer(Combat.RotorAt);
    for (float& T : Combat.ChargeTimes)
    {
        float Age = FMath::Clamp(float(Now) - T, 0.f, 1.f);
        Ar << Age;
        if (!FMath::IsFinite(Age) || Age < 0.f || Age > 1.f) { Ar.SetError(); return; }
        if (bLoad) T = float(Now) - Age;
    }
    // CUB2 ended after the two rolling charge ages. Its historical totals
    // remain available, without inventing a weapon or source distribution.
    if (Magic != BaseHeader)
    {
        Ar << Combat.SkillDamage << Combat.HeadshotDamage << Combat.MasteryShots;
        for (float& Amount : Combat.SecondaryBySource) Ar << Amount;
        for (FRogueWeaponRecord& Row : Combat.Weapons)
            Ar << Row.Attempts << Row.Landed << Row.Headshots << Row.Reloads << Row.Interrupted
               << Row.ExposedHits << Row.Damage << Row.ReloadSeconds;
        bool bSpent = Combat.CalibrationAt == -2.f;
        Ar << bSpent;
        Timer(Combat.CalibrationAt);
        if (bLoad && bSpent) Combat.CalibrationAt = -2.f;
    }
    else
    {
        Combat.SecondaryBySource[int32(ERogueSecondary::Other)] = Combat.SecondaryDamage;
        Combat.MasteryShots = bChestMastery && Role == ERogueliteRole::Gunner ? AttackSequence : 0;
    }
    // CUB4 only appends to CUB3. A reconstructed live speed window may
    // already have been used, so never credit that old window a second time.
    if (Magic == Header)
        Ar << RouteUses << bSpeedCounted << bPartialRouteUses;
    else
    {
        RouteUses = 0;
        bPartialRouteUses = RouteTriggers > 0;
        bSpeedCounted = SpeedUntil > Now;
    }
    if (!bLoad) return;
    const int32 Offset = Role == ERogueliteRole::Swordfighter ? 0 : 3;
    auto InBounds = [](float Value, float Max)
    {
        return FMath::IsFinite(Value) && Value >= 0.f && Value <= Max;
    };
    bool bValid = !Ar.IsError() && WeaponIndex >= Offset && WeaponIndex < Offset + 3 &&
        IsWeaponUnlocked(WeaponIndex) && (UnlockedWeapons & ~(7 << Offset)) == 0 &&
        Combat.Board.IsValid() && Combat.Relic >= -1 && Combat.Relic < 12 &&
        Combat.Skill >= 0 && Combat.Skill <= 1 && Combat.Outfit >= 0 && Combat.Outfit <= 3 &&
        Combat.Burst >= 0 && Combat.Burst <= GetBurstCost() && Combat.GoldRemainder >= 0 && Combat.GoldRemainder <= 9 &&
        SavedRoute <= 4 && (!SavedRoute || (SavedRoute <= 2) == (Offset == 0)) &&
        RouteTriggers >= 0 && RouteUses >= 0 && RouteUses <= RouteTriggers && (SavedRoute || !RouteTriggers) &&
        (!bSpeedCounted || SavedRoute == uint8(ERogueRoute::Skirmish)) &&
        (!bPartialRouteUses || RouteUses < RouteTriggers) &&
        Advance >= 0 && Advance <= 2 && (SavedRoute || !Advance) && PaidPurchases >= 0 && RewardRevision >= 0 &&
        Level >= 1 && (!RogueV8::UseReferenceStats() || Level <= 10) && Experience >= 0 && NextLevelExperience >= 0 &&
        Gold >= 0 && GoldCollected >= 0 && GoldSpent >= 0 && InBounds(MaxHealth, 10000) && InBounds(Health, MaxHealth) &&
        InBounds(MaxShield, 10000) && InBounds(Shield, MaxShield) && InBounds(MaxStamina, 125.f) && InBounds(Stamina, MaxStamina) &&
        InBounds(ReloadRemaining, 3.f) && InBounds(Combat.ReloadLength, 3.f) && InBounds(ShieldPerSecond, 10.f) &&
        InBounds(Combat.WeaponDamage, 1.e9f) && InBounds(Combat.SecondaryDamage, 1.e9f) &&
        InBounds(Combat.SkillDamage, 1.e9f) && InBounds(Combat.HeadshotDamage, Combat.WeaponDamage) &&
        Combat.MasteryShots >= 0 && Combat.MasteryShots <= AttackSequence;
    for (float Damage : Combat.SecondaryBySource) bValid &= InBounds(Damage, 1.e9f);
    for (const FRogueWeaponRecord& Row : Combat.Weapons)
        bValid &= Row.Attempts >= 0 && Row.Attempts <= AttackSequence && Row.Landed >= 0 && Row.Landed <= Row.Attempts &&
            Row.Headshots >= 0 && Row.Reloads >= 0 && Row.Interrupted >= 0 && Row.ExposedHits >= 0 &&
            InBounds(Row.Damage, 1.e9f) && InBounds(Row.ReloadSeconds, 1.e8f);
    for (int32 I = 0; I < 6; ++I)
        bValid &= Combat.Variants[I] >= 0 && Combat.Variants[I] <= 2 && StoredMagazines[I] >= 0 && StoredMagazines[I] <= 24;
    if (!bValid) { Ar.SetError(); return; }
    Route = ERogueRoute(SavedRoute);
    ApplyLoadoutParameters();
    if (MagazineAmmo < 0 || MagazineAmmo > MagazineCapacity) { Ar.SetError(); return; }
    ResetSwordPose();
    EndTrigger();
    StabTarget.Reset();
    StabContacts = KnifeChainHits = 0;
    KnifeChainTarget.Reset();
    DirectBladeTargets.Reset();
    NearShotTimes.Reset();
    UpdateRoleVisuals();
}
