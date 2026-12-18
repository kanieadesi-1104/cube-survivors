#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "Engine/World.h"

namespace RogueBoard
{
    // Materials match the three unordered elemental pairs. Infusion order
    // belongs to the player, not to the recipe.
    constexpr int32 Material[3][2] = {{0, 4}, {4, 8}, {8, 0}};

    bool IsMaterial(int32 Recipe, int32 Id)
    {
        return Recipe >= 0 && Recipe < 3 &&
            (Material[Recipe][0] == Id || Material[Recipe][1] == Id);
    }

    struct FCard
    {
        const TCHAR* Name;
        const TCHAR* First;
        const TCHAR* Second = nullptr;
    };

    constexpr FCard Cards[] = {
        {TEXT("余烬锋"), TEXT("赋能直击点燃目标，每秒 2 伤害，持续 3 秒。"), TEXT("赋能直击点燃目标，每秒 3 伤害，持续 3 秒。")},
        {TEXT("灰火"), TEXT("击败燃烧目标，在 2 米内造成 8 伤害。冷却 3 秒。"), TEXT("击败燃烧目标，在 2 米内造成 12 伤害。冷却 3 秒。")},
        {TEXT("热刃"), TEXT("对燃烧目标的武器直击伤害提高 8%。"), TEXT("对燃烧目标的武器直击伤害提高 12%。")},
        {TEXT("炉息"), TEXT("技能命中两敌，3 秒内下次有效武器攻击额外造成 6 伤害。"), TEXT("技能命中两敌，3 秒内下次有效武器攻击额外造成 10 伤害。")},
        {TEXT("凝露"), TEXT("赋能直击浸润目标，造成 15% 减速，持续 3 秒。"), TEXT("赋能直击浸润目标，造成 20% 减速，持续 3 秒。")},
        {TEXT("回潮"), TEXT("闪避结束后 1 秒内未受伤，回 0.5 盾。冷却 6 秒。"), TEXT("闪避结束后 1 秒内未受伤，回 1 盾。冷却 6 秒。")},
        {TEXT("稳流"), TEXT("对浸润目标的失衡积累提高 15%。"), TEXT("对浸润目标的失衡积累提高 25%。")},
        {TEXT("潮步"), TEXT("成功闪过敌方射线，移速提高 8%，持续 1.5 秒。冷却 4 秒。"), TEXT("成功闪过敌方射线，移速提高 12%，持续 2 秒。冷却 4 秒。")},
        {TEXT("鸣电"), TEXT("赋能直击使目标感电。3 秒内下次直击消耗感电，追加 5 伤害。"), TEXT("赋能直击使目标感电。3 秒内下次直击消耗感电，追加 8 伤害。")},
        {TEXT("跳弧"), TEXT("2 秒内直击三名敌人，电弧对附近可见目标追加 6 伤害。冷却 3 秒。"), TEXT("2 秒内直击三名敌人，电弧对附近可见目标追加 9 伤害。冷却 3 秒。")},
        {TEXT("蓄势"), TEXT("手瞄爆头或同挥命中两敌，4 秒内下次技能直伤提高 15%。"), TEXT("手瞄爆头或同挥命中两敌，4 秒内下次技能直伤提高 25%。")},
        {TEXT("换相"), TEXT("切换家族后 2 秒内首个有效直击伤害提高 12%。冷却 3 秒。"), TEXT("切换家族后 2 秒内首个有效直击伤害提高 18%。冷却 3 秒。")},
        {TEXT("磨砺"), TEXT("武器直击伤害提高 8%。"), TEXT("武器直击伤害提高 12%。")},
        {TEXT("迅击"), TEXT("武器攻击频率提高 6%，各家族保留最短间隔。"), TEXT("武器攻击频率提高 10%，各家族保留最短间隔。")},
        {TEXT("耐力"), TEXT("体力上限与当前体力提高 15。"), TEXT("体力上限与当前体力累计提高 25。")},
        {TEXT("呼吸"), TEXT("每秒多回复 3 体力。"), TEXT("每秒多回复 5 体力。")},
        {TEXT("充能"), TEXT("首次自然回盾等待缩短 0.5 秒。"), TEXT("首次自然回盾等待缩短 1 秒。")},
        {TEXT("轻装"), TEXT("移速提高 5%，拾取范围扩大 2 米。"), TEXT("移速提高 8%，拾取范围扩大 3 米。")},
        {TEXT("蒸汽环"), TEXT("保留余烬锋 II 与凝露 II。蒸汽半径增至 3 米，最多波及另外 3 敌。")},
        {TEXT("导流线"), TEXT("保留凝露 II 与鸣电 II。导流最多连接另外 3 名可见敌人。")},
        {TEXT("过载核"), TEXT("保留鸣电 II 与余烬锋 II。过载的额外失衡提高至 30。")}
    };
    constexpr FCard Relics[] = {
        {TEXT("双纹扣"), TEXT("同挥命中两敌或近距连中四发，下次闪避耗费降至 45。与路线取较低值，最低 25。冷却 5 秒。")},
        {TEXT("碎石坠"), TEXT("武器击退轻敌的距离提高 25%，武器直击伤害降低 5%。")},
        {TEXT("门卫铭牌"), TEXT("以不足一半生命进入战斗房，本房首次自然回盾提前 1 秒。")},
        {TEXT("回声铃"), TEXT("每房首次技能直击追加 6 伤害，技能冷却延长 2 秒。")},
        {TEXT("岸灯"), TEXT("护盾全满时，武器直击伤害提高 8%。护盾受损后需重新回满。")},
        {TEXT("漂流结"), TEXT("本房成功闪过三次危险后回复 1 生命。每房一次，空闪无效。")},
        {TEXT("闸轮芯"), TEXT("完成主动换弹或小刀六连刺，下次技能冷却缩短 2 秒。触发间隔 8 秒。")},
        {TEXT("远潮镜"), TEXT("枪械衰减起点与射程提高 15%，近战刃长提高 8%。移速降低 5%。")},
        {TEXT("炉心片"), TEXT("对生命低于 30% 的敌人直击伤害提高 15%。自然回盾等待延长 0.5 秒。")},
        {TEXT("铆钉环"), TEXT("连续直击同一目标五次，下一次对其失衡量提高 30%。换目标清空计数。")},
        {TEXT("余热瓶"), TEXT("本房第一次发动爆发时回复 1 生命。爆发需求由 100 提高至 115。")},
        {TEXT("锻火印"), TEXT("完成组合回路时获得 80 金。普通房的敌人金币掉落减少 10%。")}
    };
}

FString ARoguelitePlayerCharacter::CircuitLabel(int32 Id, int32 Rank)
{
    if (Id < 0 || Id >= UE_ARRAY_COUNT(RogueBoard::Cards)) return TEXT("空槽");
    return FString(RogueBoard::Cards[Id].Name) + (Id >= 18 ? TEXT("") : Rank == 2 ? TEXT(" II") : TEXT(" I"));
}

FString ARoguelitePlayerCharacter::CircuitDescription(int32 Id, int32 Rank)
{
    if (Id < 0 || Id >= UE_ARRAY_COUNT(RogueBoard::Cards)) return TEXT("可装入一片回路。");
    const auto& Card = RogueBoard::Cards[Id];
    return Rank == 2 && Card.Second ? Card.Second : Card.First;
}

FString ARoguelitePlayerCharacter::RelicLabel(int32 Id)
{
    return Id >= 0 && Id < UE_ARRAY_COUNT(RogueBoard::Relics) ? RogueBoard::Relics[Id].Name : TEXT("无遗物");
}

FString ARoguelitePlayerCharacter::RelicDescription(int32 Id)
{
    return Id >= 0 && Id < UE_ARRAY_COUNT(RogueBoard::Relics) ? RogueBoard::Relics[Id].First : TEXT("精英支房可获得地区遗物。");
}

int32 FRogueCircuitBoard::Find(int32 Id) const
{
    for (int32 I = 0; I < 3; ++I)
        if (Slots[I] == Id) return I;
    return -1;
}

int32 FRogueCircuitBoard::Rank(int32 Id) const
{
    if (Id < 0) return 0;
    const int32 Index = Find(Id);
    if (Index >= 0) return Ranks[Index];
    return RogueBoard::IsMaterial(Combination(), Id) ? 2 : 0;
}

int32 FRogueCircuitBoard::Combination() const
{
    for (int32 Id : Slots) if (Id >= 18 && Id < 21) return Id - 18;
    return -1;
}

bool FRogueCircuitBoard::CanFuse(int32 Recipe) const
{
    if (bCombined || Recipe < 0 || Recipe >= 3) return false;
    return Rank(RogueBoard::Material[Recipe][0]) == 2 && Rank(RogueBoard::Material[Recipe][1]) == 2;
}

bool FRogueCircuitBoard::Fuse(int32 Recipe)
{
    if (!CanFuse(Recipe)) return false;
    const int32 A = Find(RogueBoard::Material[Recipe][0]);
    const int32 B = Find(RogueBoard::Material[Recipe][1]);
    Slots[FMath::Min(A, B)] = 18 + Recipe;
    Slots[FMath::Max(A, B)] = -1;
    Ranks[FMath::Max(A, B)] = 0;
    bCombined = true;
    // Neither the prepared element nor the rotation is consumed by fusion.
    return true;
}

bool FRogueCircuitBoard::Fit(int32 Id, int32 NewRank, int32 Replace)
{
    if (Id < 0 || Id >= 18 || NewRank < 1 || NewRank > 2 || Rank(Id) >= NewRank) return false;
    int32 Index = Find(Id);
    if (Index >= 0)
    {
        Ranks[Index] = NewRank;
        return true;
    }
    Index = Find(-1);
    if (Index < 0)
    {
        if (Replace < 0 || Replace >= 3) return false;
        Index = Replace;
    }
    Slots[Index] = Id;
    Ranks[Index] = NewRank;
    SortElements(Combination() >= 0);
    return true;
}

void FRogueCircuitBoard::SortElements(bool bPreserveOrder)
{
    int32 Elements[3] = {-1, -1, -1};
    int32 Count = 0;
    auto Add = [&](int32 Id)
    {
        if ((Id != 0 && Id != 4 && Id != 8) || !Rank(Id)) return;
        for (int32 Value : Elements) if (Value == Id) return;
        if (Count < 3) Elements[Count++] = Id;
    };
    const int32 Pending = Order[Next];
    if (bPreserveOrder) for (int32 Id : Order) Add(Id);
    for (int32 Id : Slots)
    {
        if (Id < 18) Add(Id);
        else
        {
            // A moved fusion keeps the internal orientation the player chose.
            for (int32 Old : Order) if (RogueBoard::IsMaterial(Id - 18, Old)) Add(Old);
        }
    }
    Next = 0;
    for (int32 I = 0; I < 3; ++I)
    {
        Order[I] = Elements[I];
        if (Pending >= 0 && Order[I] == Pending) Next = I;
    }
}

bool FRogueCircuitBoard::IsValid() const
{
    if (Next < 0 || Next > 2) return false;
    int32 Combinations = 0;
    for (int32 I = 0; I < 3; ++I)
    {
        const int32 Id = Slots[I];
        if (Id == -1)
        {
            if (Ranks[I]) return false;
            continue;
        }
        if (Id < 0 || Id >= 21 || Ranks[I] < 1 || Ranks[I] > 2 || Find(Id) != I) return false;
        if (Id >= 18 && (!bCombined || Ranks[I] != 2 || ++Combinations > 1)) return false;
        if (RogueBoard::IsMaterial(Combination(), Id)) return false;
    }
    int32 Count = 0;
    for (int32 Id : {0, 4, 8}) if (Rank(Id)) ++Count;
    for (int32 I = 0; I < 3; ++I)
    {
        const int32 Id = Order[I];
        if (I >= Count)
        {
            if (Id != -1) return false;
            continue;
        }
        if ((Id != 0 && Id != 4 && Id != 8) || !Rank(Id)) return false;
        for (int32 J = 0; J < I; ++J) if (Order[J] == Id) return false;
    }
    return Next < FMath::Max(Count, 1);
}

int32 FRogueCircuitBoard::ConsumeInfusion()
{
    const int32 Id = Order[Next];
    Next = Next < 2 && Order[Next + 1] >= 0 ? Next + 1 : 0;
    return Id;
}

float FRogueCircuitBoard::Value(int32 Id, float First, float Second) const
{
    const int32 Level = Rank(Id);
    return Level == 2 ? Second : Level == 1 ? First : 0.f;
}

float ARoguelitePlayerCharacter::CircuitValue(int32 Id, float First, float Second) const
{
    return Combat.Board.Value(Id, First, Second);
}

void ARoguelitePlayerCharacter::RefreshEquipment()
{
    const FRogueEquipment Stats{Combat.Board, Combat.Relic};
    const float Limit = Stats.MaxStamina();
    Stamina = FMath::Clamp(Stamina + FMath::Max(0.f, Limit - MaxStamina), 0.f, Limit);
    MaxStamina = Limit;
    StaminaPerSecond = Stats.StaminaRate();
    AttackRangeMultiplier = Stats.RangeScale(WeaponIndex);
    AttackRateMultiplier = Stats.AttackRate();
    Combat.Burst = FMath::Min(Combat.Burst, GetBurstCost());
}

void ARoguelitePlayerCharacter::ResetCircuitEffects(int32 Removed)
{
    if (Removed < 0) return;
    if (Removed == 1) Combat.CinderAt = -1;
    if (Removed == 3) Combat.FurnaceUntil = -1;
    if (Removed == 5) Combat.TidalAt = Combat.TidalCheckAt = -1;
    if (Removed == 7) Combat.TideSpeedUntil = Combat.TideSpeedAt = -1;
    if (Removed == 9) { Combat.ArcAt = -1; Combat.ArcHits.Reset(); }
    if (Removed == 10) Combat.BatteryUntil = -1;
    if (Removed == 11) Combat.PhaseUntil = Combat.PhaseAt = -1;
    for (auto& Pair : Combat.Targets)
    {
        if (!GetCircuitRank(0)) Pair.Value.BurnTicks = 0;
        if (!GetCircuitRank(4) && Pair.Value.WetUntil > 0)
        {
            Pair.Value.WetUntil = -1;
            if (Pair.Key.IsValid()) Pair.Key->SetDrenched(0.f, 0.f);
        }
        if (!GetCircuitRank(8)) Pair.Value.ShockUntil = -1;
    }
}

bool ARoguelitePlayerCharacter::GrantCircuit(int32 Id, int32 Rank, int32 ReplaceSlot, int32 Price)
{
    if (bDead || Price < 0 || Price > Gold || !TrialBackup.IsEmpty()) return false;
    FRogueCircuitBoard Proposed = Combat.Board;
    if (!Proposed.Fit(Id, Rank, ReplaceSlot) || !Proposed.IsValid()) return false;
    const int32 Old = GetCircuitId(Proposed.Find(Id));
    if (Price && !SpendGold(Price)) return false;
    const float PreviousDelay = ShieldDelay();
    Combat.Board = Proposed;
    Combat.PracticeNext = Combat.Board.Next;
    if (Old != Id) ResetCircuitEffects(Old);
    RefreshEquipment();
    UpdateShieldDelay(PreviousDelay);
    ++RewardRevision;
    RogueExpedition::DiscoverCircuit(this, Id);
    SetStatusMessage(FString::Printf(TEXT("已装入 · %s"), *CircuitLabel(Id, Rank)));
    return true;
}

bool ARoguelitePlayerCharacter::CanCombineCircuits(int32 Recipe, int32 Floor) const
{
    return Floor >= 2 && Floor <= 3 && Combat.Board.CanFuse(Recipe);
}

bool ARoguelitePlayerCharacter::CombineCircuits(int32 Recipe, int32 Floor)
{
    if (bDead || !TrialBackup.IsEmpty() || !CanCombineCircuits(Recipe, Floor)) return false;
    FRogueCircuitBoard Proposed = Combat.Board;
    if (!Proposed.Fuse(Recipe) || !Proposed.IsValid() || !SpendGold(180)) return false;
    Combat.Board = Proposed;
    Combat.PracticeNext = Combat.Board.Next;
    if (Combat.Relic == 11) { AddGold(80); Combat.ForgeDelta += 80; }
    ++RewardRevision;
    RogueExpedition::DiscoverCircuit(this, 18 + Recipe);
    RogueExpedition::Sound(this, TEXT("React"), GetActorLocation());
    SetStatusMessage(FString::Printf(TEXT("组合成功 · %s%s"), *CircuitLabel(18 + Recipe),
        Combat.Relic == 11 ? TEXT(" · 锻火印返还 80 金") : TEXT("")));
    return true;
}

bool ARoguelitePlayerCharacter::SwapCircuitSlots(int32 A, int32 B)
{
    if (bDead || !TrialBackup.IsEmpty() || A == B || A < 0 || A > 2 || B < 0 || B > 2) return false;
    Swap(Combat.Board.Slots[A], Combat.Board.Slots[B]);
    Swap(Combat.Board.Ranks[A], Combat.Board.Ranks[B]);
    Combat.Board.SortElements(false);
    Combat.Board.Next = 0;
    Combat.PracticeNext = 0;
    ++RewardRevision;
    return true;
}

bool ARoguelitePlayerCharacter::GrantRelic(int32 Id)
{
    if (bDead || Id < 0 || Id >= 12 || Id == Combat.Relic || !TrialBackup.IsEmpty()) return false;
    const float PreviousDelay = ShieldDelay();
    Combat.Relic = Id;
    Combat.ClaspAt = Combat.RotorAt = -1;
    Combat.bClaspReady = Combat.bEarlyShield = Combat.bRotorReady = false;
    Combat.bBellUsed = Combat.bDriftUsed = Combat.bFlaskUsed = false;
    Combat.DangerDodges = Combat.RivetHits = 0;
    Combat.RivetTarget.Reset();
    RefreshEquipment();
    UpdateShieldDelay(PreviousDelay);
    ++RewardRevision;
    RogueExpedition::DiscoverRelic(this, Id);
    SetStatusMessage(FString::Printf(TEXT("已佩戴 · %s"), *RelicLabel(Id)));
    return true;
}

bool ARoguelitePlayerCharacter::BuyHealing(float Amount, int32 Price)
{
    if (bDead || Amount <= 0 || Health >= MaxHealth || Price < 0 || !TrialBackup.IsEmpty()) return false;
    if (Price && !SpendGold(Price)) return false;
    RestoreHealth(Amount);
    ++RewardRevision;
    return true;
}

float ARoguelitePlayerCharacter::GetPickupRange() const
{
    return FRogueEquipment{Combat.Board, Combat.Relic}.PickupRange();
}

float ARoguelitePlayerCharacter::ShieldDelay() const
{
    return FRogueEquipment{Combat.Board, Combat.Relic}.ShieldDelay() - (Combat.bEarlyShield ? 1.f : 0.f);
}

void ARoguelitePlayerCharacter::UpdateShieldDelay(float PreviousDelay)
{
    // Re-equipping adjusts only the initial delay, never the one-second pulses.
    if (!Combat.bPendingFirstShield || NextShieldPointAt < 0 || Shield >= MaxShield) return;
    NextShieldPointAt = FMath::Max(double(CombatTime()), NextShieldPointAt + ShieldDelay() - PreviousDelay);
}

void ARoguelitePlayerCharacter::TriggerClasp()
{
    if (Combat.Relic != 0 || CombatTime() < Combat.ClaspAt) return;
    Combat.bClaspReady = true;
    Combat.ClaspAt = CombatTime() + 5;
}

void ARoguelitePlayerCharacter::TriggerRotor()
{
    if (Combat.Relic != 6 || CombatTime() < Combat.RotorAt) return;
    Combat.bRotorReady = true;
    Combat.RotorAt = CombatTime() + 8;
    SetCombatFeedback(TEXT("闸轮芯 · 下次技能冷却 −2 秒"));
}
