#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteExpedition.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

void ARoguelitePlayerCharacter::BeginCombatRoom(bool bNormalRoom)
{
    Combat.bRoomActive = true;
    Combat.bNormalRoom = bNormalRoom;
    Combat.Kills.Reset();
    Combat.BossPhases.Reset();
    Combat.Threats.Reset();
    Combat.Dodged.Reset();
    Combat.Targets.Reset();
    Combat.ArcHits.Reset();
    Combat.CloseHits.Reset();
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
}

void ARoguelitePlayerCharacter::LoseEventHealth(float Amount)
{
    if (!bRunActive || bDead || Amount <= 0 || GetWorld()->IsPaused()) return;
    const float Lost = FMath::Min(Amount, Health);
    Health -= Lost;
    RecentDamageTime = CombatTime();
    Combat.TidalCheckAt = -1;
    RogueExpedition::Threat(this, GetActorLocation(), TEXT("断桥机关"), TEXT("跌落"));
    RogueExpedition::Hit(this, 0, Lost);
    OnDamageReceived.Broadcast(0, Lost);
    if (Health > 0) return;
    bDead = true;
    SetRunActive(false);
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->EndRun(false);
}

FString ARoguelitePlayerCharacter::GetRouteRules() const
{
    const auto* Row = FindRouteRow(Route, Advance);
    FString Result = GetRouteReadout();
    if (Row) Result += TEXT("\n") + Row->Description;
    if (!Row) Result += Role == ERogueliteRole::Gunner ?
        TEXT("\n精准靠手瞄爆头抢换弹时间。\n游击靠近距连射争取移速。") :
        TEXT("\n横扫同时命中多敌能回体力。\n连刺持续追击能降低闪避消耗。");
    else if (!Advance) Result += TEXT("\n下一只银箱或金箱可选择进阶。");
    Result += bChestMastery ? TEXT("\n\n已取得本局精通") : TEXT("\n\n首位区域守卫金箱授予精通。");
    Result += Role == ERogueliteRole::Gunner ? TEXT("\n每第五发有效命中弹射 50% 伤害。") :
        TEXT("\n长刃每三次有效攻击追加 65% 剑气。\n小刀对同一目标六连刺回 6 体力。");
    return Result;
}

FString ARoguelitePlayerCharacter::GetVitalReadout() const
{
    const FString Progress = Level < 10 ? FString::Printf(TEXT("经验 %d / %d"), Experience, NextLevelExperience) : TEXT("已满级");
    return FString::Printf(TEXT("等级 %d    %s\n生命 %.1f / %.0f    护盾 %.1f / %.0f\n自然回盾等待 %.1f 秒\n体力 %.1f / %.0f    每秒回复 %.0f\n下次闪避耗 %.0f    冷却 %.1f 秒\n地面移速 %+.0f%%    拾取 %.1f 米"),
        Level, *Progress, Health, MaxHealth, Shield, MaxShield, ShieldDelay(), Stamina, MaxStamina, StaminaPerSecond,
        GetRouteDashCost(), GetDashCooldownDuration(), GetGroundSpeedBonus() * 100.f, GetPickupRange() / 100.f);
}

FString ARoguelitePlayerCharacter::GetCombatLedger() const
{
    FString Result = FString::Printf(TEXT("武器直击 %.1f    次级伤害 %.1f\n反应 %d 次    路线 %d 次\n爆头 %d 次    弹开 %d 次\n体力消耗 %.0f    换弹 %d 次\n\n收入 %d 金    已花 %d 金\n钱包 %d 金    本区付费箱 %d 次"),
        Combat.WeaponDamage, Combat.SecondaryDamage, Combat.Reactions, RouteTriggers, HeadshotCount,
        DeflectedCount, StaminaSpent, ReloadCount, GoldCollected, GoldSpent, Gold, PaidPurchases);
    if (Combat.Relic == 11 || Combat.ForgeDelta)
        Result += FString::Printf(TEXT("\n锻火印本局 %+d 金"), Combat.ForgeDelta);
    return Result;
}

FString ARoguelitePlayerCharacter::GetInfusionOrder() const
{
    FString Order;
    for (int32 I = 0; I < 3 && Combat.Board.Order[I] >= 0; ++I)
    {
        if (!Order.IsEmpty()) Order += TEXT(" → ");
        if (I == Combat.Board.Next) Order += TEXT("◆");
        const int32 Id = Combat.Board.Order[I];
        Order += Id == 0 ? TEXT("火") : Id == 4 ? TEXT("水") : TEXT("磁");
    }
    return Order;
}

FString ARoguelitePlayerCharacter::GetBuildReadout() const
{
    FString Result = GetRouteReadout();
    if (const auto* Row = FindRouteRow(Route, Advance)) Result += TEXT("\n") + Row->Description;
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
    constexpr uint32 Header = 0x43554232;
    uint32 Magic = Header;
    uint8 SavedRole = uint8(Role);
    Ar << Magic << SavedRole;
    if (Ar.IsError() || Magic != Header || SavedRole != uint8(Role)) { Ar.SetError(); return; }
    if (bLoad) Combat = FRogueCombatState();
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
        if (bLoad) T = float(Now) - Age;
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
        Advance >= 0 && Advance <= 2 && (SavedRoute || !Advance) && PaidPurchases >= 0 && RewardRevision >= 0 &&
        Level >= 1 && (!RogueV8::UseReferenceStats() || Level <= 10) && Experience >= 0 && NextLevelExperience >= 0 &&
        Gold >= 0 && GoldCollected >= 0 && GoldSpent >= 0 && InBounds(MaxHealth, 10000) && InBounds(Health, MaxHealth) &&
        InBounds(MaxShield, 10000) && InBounds(Shield, MaxShield) && InBounds(MaxStamina, 125.f) && InBounds(Stamina, MaxStamina) &&
        InBounds(ReloadRemaining, 3.f) && InBounds(Combat.ReloadLength, 3.f) && InBounds(ShieldPerSecond, 10.f) &&
        InBounds(Combat.WeaponDamage, 1.e9f) && InBounds(Combat.SecondaryDamage, 1.e9f);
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
