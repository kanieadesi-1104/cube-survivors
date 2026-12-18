#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    const TCHAR* RouteIds[] = {TEXT(""), TEXT("Sweep"), TEXT("Stab"), TEXT("Precision"), TEXT("Skirmish")};
    const TCHAR* RankSuffix[] = {TEXT(""), TEXT("A"), TEXT("B")};
}

const FRogueliteRouteRow* ARoguelitePlayerCharacter::FindRouteRow(ERogueRoute ID, int32 Rank) const
{
    if (!RouteTable || ID == ERogueRoute::None || int32(ID) > 4 || Rank < 0 || Rank > 2) return nullptr;
    const FName Key(*(FString(RouteIds[static_cast<int32>(ID)]) + RankSuffix[Rank]));
    return RouteTable->FindRow<FRogueliteRouteRow>(Key, TEXT("Chest rewards"));
}

const FRogueliteRouteRow* ARoguelitePlayerCharacter::ActiveRoute() const
{
#if !UE_BUILD_SHIPPING
    if (bDisableRouteForComparison) return nullptr;
#endif
    const FRogueliteRouteRow* Row = FindRouteRow(Route, Advance);
    return Row && (Row->WeaponMask & (1 << WeaponIndex)) ? Row : nullptr;
}

int32 ARoguelitePlayerCharacter::MissingWeapon(int32 Preferred) const
{
    const int32 First = Role == ERogueliteRole::Swordfighter ? 0 : 3;
    if (Preferred >= First && Preferred < First + 3 && !IsWeaponUnlocked(Preferred)) return Preferred;
    for (int32 I = First; I < First + 3; ++I) if (!IsWeaponUnlocked(I)) return I;
    return -1;
}

bool ARoguelitePlayerCharacter::CanOfferCircuit(int32 Id) const
{
    if (Id < 0 || Id >= 18 || GetCircuitRank(Id) >= 2) return false;
    if ((Id == 1 || Id == 2) && !GetCircuitRank(0)) return false;
    if (Id == 6 && !GetCircuitRank(4)) return false;
    if ((Id == 3 || Id == 10) && Combat.Skill != 0) return false;
    if (Id == 11 && (UnlockedWeapons & (UnlockedWeapons - 1)) == 0) return false;
    return true;
}

FRogueliteOffer ARoguelitePlayerCharacter::QuoteChest(int32 Tier, int32 Seed, int32 Floor, int32 Room, bool bBoss, bool bElite) const
{
    FRogueliteOffer Offer;
    Offer.Revision = RewardRevision;
    Offer.bGuardian = bBoss;
    const bool Sword = Role == ERogueliteRole::Swordfighter;
    uint32 Key = HashCombineFast(GetTypeHash(Seed), GetTypeHash(Floor));
    Key = HashCombineFast(Key, GetTypeHash(Room));
    Key = HashCombineFast(Key, GetTypeHash(Tier * 2 + (Sword ? 0 : 1)));
    FRandomStream Random(int32(Key ^ 0x3a1052u));
    if (bElite)
    {
        Offer.Kind = ERogueOfferKind::Relic;
        TArray<int32> Choices;
        for (int32 I = 0; I < 4; ++I) Choices.Add((FMath::Clamp(Floor, 1, 3) - 1) * 4 + I);
        bool bCompensation = false;
        for (int32 I = 0; I < 2; ++I)
        {
            const int32 Pick = Random.RandRange(0, Choices.Num() - 1);
            const int32 Id = Choices[Pick];
            Choices.RemoveAtSwap(Pick);
            if (Combat.Relic == Id) { bCompensation = true; continue; }
            const int32 Slot = Offer.Count++;
            Offer.Choices[Slot] = Id;
            Offer.Labels[Slot] = RelicLabel(Id);
            Offer.Details[Slot] = RelicDescription(Id);
        }
        if (Combat.Relic != -1 || bCompensation)
        {
            const int32 Slot = Offer.Count++;
            Offer.Choices[Slot] = FRogueliteOffer::RetainRelic;
            Offer.Labels[Slot] = TEXT("保留旧物 · 领取 60 金");
            Offer.Details[Slot] = FString::Printf(TEXT("继续佩戴%s。%s"), *RelicLabel(Combat.Relic), *RelicDescription(Combat.Relic));
            Offer.Extra = FString::Printf(TEXT("当前佩戴 · %s　%s"), *RelicLabel(Combat.Relic), *RelicDescription(Combat.Relic));
        }
        return Offer;
    }
    if (!bBoss && Tier > 0 && (Route == ERogueRoute::None || !Advance))
    {
        const bool First = Route == ERogueRoute::None;
        Offer.Kind = First ? ERogueOfferKind::Route : ERogueOfferKind::Advance;
        Offer.Extra = First ? TEXT("本局路线固定。下一只合格宝箱可选择进阶。") : TEXT("保留基础路线，选择一项进阶。");
        for (int32 I = 0; I < 2; ++I)
        {
            const ERogueRoute ID = First ? static_cast<ERogueRoute>((Sword ? 1 : 3) + I) : Route;
            const auto* Row = FindRouteRow(ID, First ? 0 : I + 1);
            if (!Row) { Offer.Count = 0; return Offer; }
            Offer.Choices[I] = First ? static_cast<int32>(ID) : I + 1;
            Offer.Labels[I] = FString::Printf(TEXT("%s · %s"), *Row->Title, *Row->Weapons);
            Offer.Details[I] = Row->Description;
            const int32 Grant = MissingWeapon(Row->Unlock);
            if (Grant >= 0) Offer.Details[I] += TEXT("\n获得 ") + WeaponLabel(Grant, 0);
            if (First && !(Row->WeaponMask & (1 << WeaponIndex)))
                Offer.Details[I] += TEXT(" · 自动切至 ") + WeaponLabel(Row->Unlock, Combat.Variants[Row->Unlock]);
            ++Offer.Count;
        }
        return Offer;
    }
    if (bBoss && !bChestMastery)
        Offer.Extra = Sword ? TEXT("同时获得精通 · 长刃三击剑气，短刃六刺回体。解锁爆发。") :
            TEXT("同时获得精通 · 每第五发命中后弹射 50% 伤害。解锁爆发。");

    // Shuffle the full catalogue before filtering. No caller-owned stream is
    // advanced by reading a card, reopening a chest or restoring the room.
    TArray<int32> Pool;
    for (int32 Id = 0; Id < 18; ++Id) Pool.Add(Id);
    for (int32 I = Pool.Num() - 1; I > 0; --I) Pool.Swap(I, Random.RandRange(0, I));
    Pool.RemoveAll([this](int32 Id) { return !CanOfferCircuit(Id); });
    const bool bFull = Combat.Board.Find(-1) == -1;
    const bool bUpgradeable = Pool.ContainsByPredicate([this](int32 Id){ return GetCircuitRank(Id) == 1; });
    const int32 Count = bBoss ? 2 : 3;
    const bool bCapped = bFull && !bUpgradeable;
    const bool bSupplies = !bBoss && (bCapped || Random.RandRange(0, 3) == 0);
    for (int32 Slot = 0; Slot < Count; ++Slot)
    {
        const bool bPaid = !bBoss && Slot == 2;
        // Keep the guardian's first card a rank-II choice. A player with
        // three maxed circuits can decline replacement without losing loot.
        if (Pool.IsEmpty() || (bSupplies && Slot == 0) || (bBoss && bCapped && Slot == 1))
        {
            if (bPaid) break;
            const int32 Heal = Tier >= 1 ? 3 : 2;
            const bool bInjured = Health < MaxHealth;
            Offer.Choices[Slot] = bInjured ? FRogueliteOffer::Heal : FRogueliteOffer::Coins;
            const float Recovered = FMath::Min(float(Heal), MaxHealth - Health);
            Offer.Labels[Slot] = bInjured ? FString::Printf(TEXT("治疗 · 回复 %.1f 生命"), Recovered) : TEXT("补给 · 获得 40 金");
            Offer.Details[Slot] = bInjured ? FString::Printf(TEXT("生命 %.1f → %.1f / %.1f\n本次治疗最多回复 %d 点。"),
                Health, Health + Recovered, MaxHealth, Heal) : TEXT("生命已满，补给自动转换为金币。");
            ++Offer.Count;
            continue;
        }
        int32 Pick = 0;
        if (bPaid || (Tier >= 1 && !Slot))
        {
            const int32 Upgrade = Pool.IndexOfByPredicate([this](int32 Id) { return GetCircuitRank(Id) == 1; });
            if (Upgrade >= 0) Pick = Upgrade;
            else if (bPaid)
            {
                const int32 Best = Pool.IndexOfByPredicate([this](int32 Id)
                {
                    return Id == 0 || Id == 4 || Id == 8 || Id == 12 || Id == 13 ||
                        (Id == 10 && WeaponIndex != 1) || (Id == 11 && MissingWeapon(-1) < 0);
                });
                if (Best >= 0) Pick = Best;
            }
        }
        const int32 Id = Pool[Pick];
        Pool.RemoveAt(Pick);
        const bool bUpgrade = GetCircuitRank(Id) == 1;
        const int32 Rank = (bBoss || Tier == 2 || bUpgrade) ? 2 : 1;
        Offer.Choices[Slot] = Id;
        Offer.Ranks[Slot] = Rank;
        Offer.Labels[Slot] = CircuitLabel(Id, Rank);
        if (bUpgrade) Offer.Labels[Slot] += TEXT(" · 升阶");
        else if (bFull) Offer.Labels[Slot] += TEXT(" · 替换");
        Offer.Details[Slot] = CircuitDescription(Id, Rank);
        Offer.Prices[Slot] = bPaid ? 40 * (1 + FMath::Min(PaidPurchases, 2)) : 0;
        ++Offer.Count;
    }
    return Offer;
}

bool ARoguelitePlayerCharacter::CommitOffer(const FRogueliteOffer& Offer, int32 Slot, int32 Tier, int32 Replacement)
{
    if (bDead || !bRunActive || !TrialBackup.IsEmpty() || Offer.Revision != RewardRevision || Slot < 0 || Slot >= Offer.Count || Slot >= 3) return false;
    const int32 Choice = Offer.Choices[Slot], Price = Offer.Prices[Slot];
    if (Price < 0 || Gold < Price || (Price && Offer.Kind != ERogueOfferKind::Supply)) return false;
    if (Offer.Kind == ERogueOfferKind::Route)
    {
        const auto Chosen = static_cast<ERogueRoute>(Choice);
        const auto* Row = FindRouteRow(Chosen, 0);
        if (!Row || Route != ERogueRoute::None || (Choice <= 2) != (Role == ERogueliteRole::Swordfighter)) return false;
        Route = Chosen;
        const int32 Grant = MissingWeapon(Row->Unlock);
        if (Grant >= 0) UnlockOffhand(Grant);
        if (!(Row->WeaponMask & (1 << WeaponIndex))) EquipWeapon(Row->Unlock);
        bChestTechnique = true;
        RogueJourney::Complete(this, ERogueLesson::ChooseRoute);
    }
    else if (Offer.Kind == ERogueOfferKind::Advance)
    {
        if (Advance || Choice < 1 || Choice > 2 || !FindRouteRow(Route, Choice)) return false;
        Advance = Choice;
        const int32 Grant = MissingWeapon(-1);
        if (Grant >= 0) UnlockOffhand(Grant);
        RogueJourney::Complete(this, ERogueLesson::ChooseAdvance);
    }
    else if (Offer.Kind == ERogueOfferKind::Relic)
    {
        if (Choice == FRogueliteOffer::RetainRelic && Combat.Relic >= 0) AddGold(60);
        else if (!GrantRelic(Choice)) return false;
    }
    else if (Offer.Kind == ERogueOfferKind::Supply)
    {
        if (Choice == FRogueliteOffer::Coins && !Price) AddGold(40);
        else if (Choice == FRogueliteOffer::Heal && !Price)
        {
            if (!BuyHealing(Tier >= 1 ? 3 : 2)) return false;
        }
        else if (!GrantCircuit(Choice, Offer.Ranks[Slot], Replacement, Price)) return false;
        if (Price) ++PaidPurchases;
    }
    else return false;
    if (Offer.bGuardian)
    {
        if (!bChestMastery) { WideBladeSwings = 0; KnifeChainHits = 0; Combat.MasteryShots = 0; }
        bChestMastery = true;
        Combat.bBurstUnlocked = true;
    }
    if (RewardRevision == Offer.Revision) ++RewardRevision;
    Combat.LootGlint = CombatTime();
    SetStatusMessage(Offer.Labels[Slot]);
    UE_LOG(LogTemp, Display, TEXT("ROUTE_REWARD kind=%d choice=%d tier=%d slot=%d price=%d wallet=%d paid=%d route=%d rank=%d revision=%d"),
        int32(Offer.Kind), Choice, Tier, Slot, Price, Gold, PaidPurchases, int32(Route), Advance, RewardRevision);
    return true;
}
void ARoguelitePlayerCharacter::ClearRouteActions()
{
    ReadyUntil = SpeedUntil = FollowUntil = RefundFlashUntil = -1;
    CurrentThrustBonus = 0;
    bDiscountDash = bEnhancedReload = bSpeedCounted = false;
    DirectBladeTargets.Reset();
    StabTarget.Reset();
    StabContacts = 0;
    NearShotTimes.Reset();
    Combat.CloseHits.Reset();
}

void ARoguelitePlayerCharacter::ResetFloorRewards()
{
    ClearRouteActions();
    KnifeChainHits = 0; KnifeChainTarget.Reset(); WideBladeSwings = 0;
    ReloadRemaining = 0;
    PaidPurchases = 0;
    RouteCooldownUntil = -1;
    PendingChest.Reset();
    NearbyChest.Reset();
    ++RewardRevision;
}

void ARoguelitePlayerCharacter::RecordRouteTrigger()
{
    ++RouteTriggers;
    // One qualifying attack is an opportunity even if it refreshes an
    // existing window. Only Sweep's lesson ends on that first action.
    if (Route == ERogueRoute::Sweep) RogueJourney::Complete(this, ERogueLesson::Sweep);
    UE_LOG(LogTemp, Display, TEXT("ROUTE_TRIGGER route=%d rank=%d count=%d attack=%d"), int32(Route), Advance, RouteTriggers, AttackSequence);
}

void ARoguelitePlayerCharacter::RecordRouteUse()
{
    if (Route == ERogueRoute::None || RouteUses >= RouteTriggers) return;
    ++RouteUses;
    if (RouteUses == RouteTriggers) bPartialRouteUses = false;
    if (Route != ERogueRoute::Sweep)
        RogueJourney::Complete(this, ERogueLesson(uint8(ERogueLesson::Sweep) + uint8(Route) - 1));
    UE_LOG(LogTemp, Display, TEXT("ROUTE_USE route=%d rank=%d count=%d opportunities=%d attack=%d partial=%d"),
        int32(Route), Advance, RouteUses, RouteTriggers, AttackSequence, bPartialRouteUses);
    RogueExpedition::RouteUsed(this);
}

void ARoguelitePlayerCharacter::CreditCombatTrial(int32 Id)
{
    if (!Combat.bRoomActive) return;
#if WITH_DEV_AUTOMATION_TESTS && !UE_BUILD_SHIPPING
    if (OnTrialContactForTest) OnTrialContactForTest(Id);
#endif
    RogueExpedition::Trial(this, Id);
}

void ARoguelitePlayerCharacter::OnKnifeContact(ARogueliteEnemy* Enemy)
{
    // The trial measures the short-blade action, even on a different route.
    // Only an equipped Stab route grants a dodge discount. Its three-hit
    // sequence is independent of the six-hit mastery and rotor relic.
    const auto* Equipped = Route == ERogueRoute::Stab ? ActiveRoute() : nullptr;
    const auto* Row = Equipped ? Equipped : FindRouteRow(ERogueRoute::Stab, 0);
    if (!Row || WeaponIndex != 1) return;
    const float Now = GetWorld()->GetTimeSeconds();
    if (StabTarget.Get() != Enemy || Now - ContactTime > Row->Window + UE_KINDA_SMALL_NUMBER) StabContacts = 0;
    StabTarget = Enemy;
    ContactTime = Now;
    if (++StabContacts >= Row->Hits)
    {
        StabContacts = 0;
        CreditCombatTrial(1);
        if (!Equipped) return;
        ReadyUntil = Now + Row->Duration;
        RecordRouteTrigger();
    }
}

void ARoguelitePlayerCharacter::OnSwingFinished()
{
    if (WeaponIndex == 1 && SwordHitTargets.IsEmpty()) { StabContacts = 0; StabTarget.Reset(); }
    if (!DirectBladeTargets.IsEmpty())
    {
        ++WideBladeSwings;
        if (WeaponIndex == 2) ++Combat.KatanaHits;
        if (IsForm(2, 1))
        {
            const float Side = FVector::DotProduct(GetLastMovementInputVector(), GetActorRightVector());
            if (FMath::Abs(Side) > .1f) AddActorWorldOffset(GetActorRightVector() * (FMath::Sign(Side) * 30.f), true);
        }
        if (bChestMastery && WideBladeSwings % 3 == 0) BladeWave((WeaponIndex == 0 ? 24.f : 18.f) * .65f, ERogueSecondary::Mastery);
        if (IsBurstActive() && CombatTime() >= Combat.BurstWaveAt)
        {
            Combat.BurstWaveAt = CombatTime() + .8f;
            BladeWave(12.f);
        }
        if (DirectBladeTargets.Num() >= 2)
        {
            TriggerClasp();
            if (GetCircuitRank(10)) Combat.BatteryUntil = CombatTime() + 4.f;
        }
    }
    const auto* Row = ActiveRoute();
    if (Route != ERogueRoute::Sweep || !Row || DirectBladeTargets.Num() < Row->Hits) return;
    LastRefund = FMath::Min(MaxStamina - Stamina, Row->Refund);
    Stamina += LastRefund;
    if (LastRefund > 0)
    {
        RefundFlashUntil = GetWorld()->GetTimeSeconds() + .85f;
        RogueExpedition::Sound(this, TEXT("Stamina"), GetActorLocation());
    }
    else
    {
        RefundFlashUntil = -1;
        if (Combat.FeedbackUntil <= CombatTime()) SetCombatFeedback(TEXT("横扫 · 体力已满"), .58f);
    }
    for (const auto& Hit : DirectBladeTargets)
        if (Hit.IsValid() && Row->Slow > 0) Hit->ApplyRouteSlow(Row->Slow, Row->SlowTime);
    RecordRouteTrigger();
    if (LastRefund > 0.f) RecordRouteUse();
}

void ARoguelitePlayerCharacter::OnDirectShot(ARogueliteEnemy* Enemy, bool Headshot, float Distance)
{
    const auto* Row = ActiveRoute();
    const float Now = GetWorld()->GetTimeSeconds();
    if (WeaponIndex == 4 && Distance <= 700.f)
    {
        Combat.CloseHits.RemoveAll([Now](float Time) { return Now - Time > .8f + UE_KINDA_SMALL_NUMBER; });
        Combat.CloseHits.Add(Now);
        if (Combat.CloseHits.Num() >= 4)
        {
            Combat.CloseHits.Reset();
            TriggerClasp();
        }
    }
    if (!Row) return;
    if (Route == ERogueRoute::Precision && bManualAiming && Headshot)
    {
        ReadyUntil = Now + Row->Duration;
        RecordRouteTrigger();
    }
    if (Route != ERogueRoute::Skirmish || Distance > Row->Distance || Now < RouteCooldownUntil) return;
    NearShotTimes.RemoveAll([&](float Time) { return Now - Time > Row->Window + UE_KINDA_SMALL_NUMBER; });
    NearShotTimes.Add(Now);
    if (NearShotTimes.Num() < Row->Hits) return;
    NearShotTimes.Reset();
    SpeedUntil = Now + Row->Duration;
    bSpeedCounted = false;
    RouteCooldownUntil = Now + Row->Cooldown;
    if (GetVelocity().SizeSquared2D() > 100.f) CreditCombatTrial(4);
    if (Row->Slow > 0) Enemy->ApplyRouteSlow(Row->Slow, Row->SlowTime);
    RecordRouteTrigger();
}

float ARoguelitePlayerCharacter::GetRouteDashCost() const
{
    float Cost = Combat.bClaspReady ? DashCost - 5.f : DashCost;
    if (Route == ERogueRoute::Stab && GetWorld()->GetTimeSeconds() < ReadyUntil)
        if (const auto* Row = ActiveRoute()) Cost = FMath::Min(Cost, Row->Cost);
    return FMath::Max(25.f, Cost);
}

float ARoguelitePlayerCharacter::GetGroundSpeedBonus() const
{
    if (!GetWorld() || IsDashing()) return 0;
    float Bonus = FRogueEquipment{Combat.Board, Combat.Relic}.SpeedBonus();
    if (Route == ERogueRoute::Skirmish && CombatTime() < SpeedUntil)
        if (const auto* Row = ActiveRoute()) Bonus += Row->Speed;
    if (Combat.TideSpeedUntil > CombatTime()) Bonus += CircuitValue(7, .08f, .12f);
    if (IsForm(4, 2) && bTriggerHeld && Combat.FiringSince >= 0) Bonus -= .10f;
    return FMath::Min(.4f, Bonus);
}

void ARoguelitePlayerCharacter::BladeWave(float Damage, ERogueSecondary Source)
{
    const FVector Start = GetActorLocation();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueBladeWave), false, this);
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    FHitResult Wall;
    const float Range = GetWorld()->LineTraceSingleByChannel(Wall, Start, Start + SwordAttackDirection * 850, ECC_Visibility, Query)
        ? Wall.Distance : 850.f;
    ARoguelitePresentation::SweepTrail(GetWorld(), Start, SwordAttackDirection, Range, -16, 16, true);
    ARoguelitePresentation::Tracer(GetWorld(), Start, Start + SwordAttackDirection * Range, FLinearColor(.4f, .92f, 1.f), .17f);
    TArray<ARogueliteEnemy*> Targets;
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
    {
        const FVector Offset = It->GetActorLocation() - Start;
        const float Ahead = FVector::DotProduct(SwordAttackDirection, Offset);
        if (Ahead < 0 || Ahead > Range || FMath::Abs(Offset.Z) > 135 ||
            FVector::DistSquared2D(Offset, SwordAttackDirection * Ahead) > FMath::Square(75.f) ||
            !IsValidCombatEnemy(*It) || It->IsDevice() || !It->CanTakeCombatHit()) continue;
        if (!GetWorld()->LineTraceSingleByChannel(Wall, Start, It->GetActorLocation(), ECC_Visibility, Query)) Targets.Add(*It);
    }
    Targets.Sort([Start](const ARogueliteEnemy& A, const ARogueliteEnemy& B)
    {
        return FVector::DistSquared(Start, A.GetActorLocation()) < FVector::DistSquared(Start, B.GetActorLocation());
    });
    for (int32 I = 0; I < FMath::Min(3, Targets.Num()); ++I) SecondaryHit(Targets[I], Damage, -1, 0, Source);
}

FString ARoguelitePlayerCharacter::GetRouteReadout() const
{
    const auto* Base = FindRouteRow(Route, 0);
    if (!Base) return TEXT("路线未选 · 银箱或金箱可选择");
    const auto* Row = FindRouteRow(Route, Advance);
    return FString::Printf(TEXT("%s · %s　%s%s"), *Base->Title, Advance && Row ? *Row->Title : TEXT("入门"),
        *Base->Weapons, ActiveRoute() ? TEXT("") : TEXT(" · 当前武器未启用"));
}

FString ARoguelitePlayerCharacter::GetRouteFeedback() const
{
    const float Now = CombatTime();
    if (RefundFlashUntil > Now)
        return TEXT("横扫收招　体力 +") + RogueJourney::ResourceText(LastRefund);
    if (ReadyUntil > Now && Route == ERogueRoute::Stab) return FString::Printf(TEXT("连刺　闪避耗 %.0f　%.1f 秒"), GetRouteDashCost(), ReadyUntil-Now);
    if (FollowUntil > Now) return FString::Printf(TEXT("追击　下一刺 +0.20 米　%.1f 秒"), FollowUntil-Now);
    if (const float Seconds = GetPrecisionReadySeconds(); Seconds > 0.f)
        return FString::Printf(TEXT("精准　可快速换弹　%.1f 秒"), Seconds);
    if (IsEnhancedReload()) return TEXT("精准 · 加速换弹中");
    if (SpeedUntil > Now)
        return FString::Printf(TEXT("游击　%s +15%%　%.1f 秒"), bSpeedCounted ? TEXT("地面移速") : TEXT("移动换位"), SpeedUntil-Now);
    return FString();
}

void ARoguelitePlayerCharacter::TrackNearbyChest()
{
    auto* Chest = Cast<ARogueliteChest>(FindNearbyInteractable());
    if (Chest == NearbyChest.Get()) return;
    if (NearbyChest.IsValid()) NearbyChest->ResetPreview();
    NearbyChest = Chest;
}

void ARoguelitePlayerCharacter::PreviewChest()
{
    if (CanAcceptGameplayInput() && bRunActive && !PendingChest.IsValid())
        if (auto* Chest = Cast<ARogueliteChest>(FindNearbyInteractable())) Chest->Preview(this);
}
