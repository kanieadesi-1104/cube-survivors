#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
    const TCHAR* RouteIds[] = {TEXT(""), TEXT("Sweep"), TEXT("Stab"), TEXT("Precision"), TEXT("Skirmish")};
    const TCHAR* RankSuffix[] = {TEXT(""), TEXT("A"), TEXT("B")};
}

const FRogueliteRouteRow* ARoguelitePlayerCharacter::FindRouteRow(ERogueRoute ID, int32 Rank) const
{
    if (!RouteTable || ID == ERogueRoute::None || Rank < 0 || Rank > 2) return nullptr;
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

FRogueliteOffer ARoguelitePlayerCharacter::QuoteChest(int32 Tier, int32 Seed, int32 Floor, int32 Room, bool bBoss) const
{
    FRogueliteOffer Offer;
    Offer.Revision = RewardRevision;
    const bool Sword = Role == ERogueliteRole::Swordfighter;
    if (bBoss && Floor >= 3)
    {
        Offer.Kind = ERogueOfferKind::Victory;
        Offer.Count = 1;
        Offer.Labels[0] = TEXT("完成冒险");
        Offer.Extra = GetRouteReadout();
        return Offer;
    }
    if (Tier > 0 && !bChestTechnique) Offer.Extra = Sword ? TEXT("长刃击退") : TEXT("子弹穿透");
    if (Tier == 2 && !bChestMastery)
    {
        if (!Offer.Extra.IsEmpty()) Offer.Extra += TEXT("  ·  ");
        Offer.Extra += Sword ? TEXT("三击剑气／六刺回体") : TEXT("每五发弹射");
    }
    if (Tier > 0 && (Route == ERogueRoute::None || !Advance))
    {
        const bool First = Route == ERogueRoute::None;
        Offer.Kind = First ? ERogueOfferKind::Route : ERogueOfferKind::Advance;
        if (!First)
        {
            if (!Offer.Extra.IsEmpty()) Offer.Extra += TEXT("  ·  ");
            const TCHAR* NewWeapon = Route == ERogueRoute::Sweep ? TEXT("小刀") : Route == ERogueRoute::Stab ? TEXT("太刀") :
                Route == ERogueRoute::Precision ? TEXT("冲锋枪") : TEXT("步枪");
            Offer.Extra += FString::Printf(TEXT("%s收入武器栏"), NewWeapon);
        }
        for (int32 I = 0; I < 2; ++I)
        {
            const ERogueRoute ID = First ? static_cast<ERogueRoute>((Sword ? 1 : 3) + I) : Route;
            const auto* Row = FindRouteRow(ID, First ? 0 : I + 1);
            if (!Row) { Offer.Count = 0; return Offer; }
            Offer.Choices[I] = First ? static_cast<int32>(ID) : I + 1;
            Offer.Labels[I] = FString::Printf(TEXT("%s · %s　%s"), *Row->Title, *Row->Weapons, *Row->Description);
            ++Offer.Count;
        }
        return Offer;
    }
    TArray<int32> Pool;
    for (int32 Id = 0; Id < 5; ++Id)
        if (!SupplyLabel(Id, Tier).IsEmpty()) Pool.Add(Id);
    uint32 Key = HashCombineFast(GetTypeHash(Seed), GetTypeHash(Floor));
    Key = HashCombineFast(Key, GetTypeHash(Room));
    Key = HashCombineFast(Key, GetTypeHash(Tier * 2 + (Sword ? 0 : 1)));
    FRandomStream Random(static_cast<int32>(Key));
    while (Pool.Num() && Offer.Count < 2)
    {
        const int32 Pick = Random.RandRange(0, Pool.Num() - 1), Slot = Offer.Count++;
        Offer.Choices[Slot] = Pool[Pick];
        Offer.Labels[Slot] = SupplyLabel(Pool[Pick], Tier);
        Offer.Prices[Slot] = Slot && !bBoss ? 40 * (1 + FMath::Min(PaidPurchases, 2)) : 0;
        Pool.RemoveAtSwap(Pick);
    }
    return Offer;
}

bool ARoguelitePlayerCharacter::CommitOffer(const FRogueliteOffer& Offer, int32 Slot, int32 Tier)
{
    if (bDead || !bRunActive || Offer.Revision != RewardRevision || Slot < 0 || Slot >= Offer.Count) return false;
    const int32 Choice = Offer.Choices[Slot], Price = Offer.Prices[Slot];
    if (Gold < Price) return false;
    if (Offer.Kind == ERogueOfferKind::Route)
    {
        const auto Chosen = static_cast<ERogueRoute>(Choice);
        const auto* Row = FindRouteRow(Chosen, 0);
        if (!Row || Route != ERogueRoute::None) return false;
        Route = Chosen;
        if (Row->WeaponMask & (1 << WeaponIndex)) UnlockOffhand(Row->Unlock);
        else EquipWeapon(Row->Unlock);
    }
    else if (Offer.Kind == ERogueOfferKind::Advance)
    {
        if (Advance || !FindRouteRow(Route, Choice)) return false;
        Advance = Choice;
        const int32 Start = Role == ERogueliteRole::Swordfighter ? 0 : 3;
        for (int32 I = Start; I < Start + 3; ++I) UnlockOffhand(I);
    }
    else if (Offer.Kind == ERogueOfferKind::Supply)
    {
        if (SupplyLabel(Choice, Tier).IsEmpty()) return false;
        if (Price && !SpendGold(Price)) return false;
        if (Price) ++PaidPurchases;
        ApplySupply(Choice, Tier);
    }
    if (Tier > 0) bChestTechnique = true;
    if (Tier == 2) bChestMastery = true;
    ++RewardRevision;
    if (Offer.Kind == ERogueOfferKind::Route) RogueJourney::Complete(this, ERogueLesson::ChooseRoute);
    if (Offer.Kind == ERogueOfferKind::Advance) RogueJourney::Complete(this, ERogueLesson::ChooseAdvance);
    SetStatusMessage(Offer.Labels[Slot]);
    UE_LOG(LogTemp, Display, TEXT("ROUTE_REWARD kind=%d choice=%d tier=%d slot=%d price=%d wallet=%d paid=%d route=%d rank=%d revision=%d"),
        int32(Offer.Kind), Choice, Tier, Slot, Price, Gold, PaidPurchases, int32(Route), Advance, RewardRevision);
    return true;
}

void ARoguelitePlayerCharacter::ClearRouteActions()
{
    ReadyUntil = SpeedUntil = FollowUntil = RefundFlashUntil = -1;
    CurrentThrustBonus = 0;
    bDiscountDash = bEnhancedReload = false;
    DirectBladeTargets.Reset();
    StabTarget.Reset();
    StabContacts = 0;
    NearShotTimes.Reset();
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
    if (Route != ERogueRoute::None)
        RogueJourney::Complete(this, ERogueLesson(uint8(ERogueLesson::Sweep) + uint8(Route) - 1));
    UE_LOG(LogTemp, Display, TEXT("ROUTE_TRIGGER route=%d rank=%d count=%d attack=%d"), int32(Route), Advance, RouteTriggers, AttackSequence);
}

void ARoguelitePlayerCharacter::OnKnifeContact(ARogueliteEnemy* Enemy)
{
    const auto* Row = ActiveRoute();
    if (Route != ERogueRoute::Stab || !Row) return;
    const float Now = GetWorld()->GetTimeSeconds();
    if (StabTarget.Get() != Enemy || Now - ContactTime > Row->Window + UE_KINDA_SMALL_NUMBER) StabContacts = 0;
    StabTarget = Enemy;
    ContactTime = Now;
    if (++StabContacts >= Row->Hits)
    {
        StabContacts = 0;
        ReadyUntil = Now + Row->Duration;
        RecordRouteTrigger();
    }
}

void ARoguelitePlayerCharacter::OnSwingFinished()
{
    if (WeaponIndex == 1 && SwordHitTargets.IsEmpty()) { StabContacts = 0; StabTarget.Reset(); }
    const auto* Row = ActiveRoute();
    if (Route != ERogueRoute::Sweep || !Row || DirectBladeTargets.Num() < Row->Hits) return;
    LastRefund = FMath::Min(MaxStamina - Stamina, Row->Refund);
    Stamina += LastRefund;
    RefundFlashUntil = GetWorld()->GetTimeSeconds() + .85f;
    for (const auto& Hit : DirectBladeTargets)
        if (Hit.IsValid() && Row->Slow > 0) Hit->ApplyRouteSlow(Row->Slow, Row->SlowTime);
    RecordRouteTrigger();
}

void ARoguelitePlayerCharacter::OnDirectShot(ARogueliteEnemy* Enemy, bool Headshot, float Distance)
{
    const auto* Row = ActiveRoute();
    if (!Row) return;
    const float Now = GetWorld()->GetTimeSeconds();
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
    RouteCooldownUntil = Now + Row->Cooldown;
    if (Row->Slow > 0) Enemy->ApplyRouteSlow(Row->Slow, Row->SlowTime);
    RecordRouteTrigger();
}

float ARoguelitePlayerCharacter::GetRouteDashCost() const
{
    if (Route == ERogueRoute::Stab && GetWorld()->GetTimeSeconds() < ReadyUntil)
        if (const auto* Row = ActiveRoute()) return Row->Cost;
    return DashCost;
}

float ARoguelitePlayerCharacter::GetGroundSpeedBonus() const
{
    if (GetWorld() && Route == ERogueRoute::Skirmish && GetWorld()->GetTimeSeconds() < SpeedUntil && !IsDashing())
        if (const auto* Row = ActiveRoute()) return Row->Speed;
    return 0;
}

FString ARoguelitePlayerCharacter::GetRouteReadout() const
{
    const auto* Base = FindRouteRow(Route, 0);
    if (!Base) return TEXT("路线未选 · 银箱或金箱可选择");
    const auto* Row = FindRouteRow(Route, Advance);
    return FString::Printf(TEXT("%s · %s　%s　触发 %d 次%s"), *Base->Title, Advance && Row ? *Row->Title : TEXT("入门"),
        *Base->Weapons, RouteTriggers, ActiveRoute() ? TEXT("") : TEXT(" · 当前武器未启用"));
}

FString ARoguelitePlayerCharacter::GetRouteFeedback() const
{
    const float Now = GetWorld()->GetTimeSeconds();
    if (RefundFlashUntil > Now) return FString::Printf(TEXT("横扫收招　体力 +%.0f"), LastRefund);
    if (ReadyUntil > Now && Route == ERogueRoute::Stab) return FString::Printf(TEXT("下次闪避 %.0f　%.1f 秒"), GetRouteDashCost(), ReadyUntil-Now);
    if (FollowUntil > Now) return FString::Printf(TEXT("追击　下一刺 +0.20 米　%.1f 秒"), FollowUntil-Now);
    if (ReadyUntil > Now && Route == ERogueRoute::Precision) return FString::Printf(TEXT("精准　R 快速换弹　%.1f 秒"), ReadyUntil-Now);
    if (bEnhancedReload) return TEXT("精准 · 加速换弹中");
    if (SpeedUntil > Now) return FString::Printf(TEXT("游击　地面移速 +15%%　%.1f 秒"), SpeedUntil-Now);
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
