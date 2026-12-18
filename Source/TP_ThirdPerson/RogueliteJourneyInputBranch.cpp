#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteJourney.h"
#include "RogueliteRegionPlans.h"

// Optional second loop for JourneyInput and PadInput. The shared room planner
// fights the elite and opens its chest. Service decisions below go to Slate,
// and movement goes through the same player inputs as the rest of the run.
bool ARogueliteDungeonVerification::JourneyBranch(double Now)
{
    using Stage = FRogueJourneyInput::FBranch::EStage;
    using Icon = ESurveyEmblem;
    auto& B = JourneyInput.Branch;
    if (!B.bEnabled || B.Stage == Stage::Complete || !Mode->IsRunStarted() || Mode->IsRunOver()) return false;

    const int32 Here = Dungeon->GetCurrentRoomId();
    const auto& Rooms = Dungeon->GetRooms();
    const auto Page = PC->Page;
    const auto Fail = [&](const TCHAR* Reason)
    {
        UE_LOG(LogTemp, Error, TEXT("BRANCH_INPUT FAIL stage=%d room=%d objective=%d gold=%d reason=%s"),
            int32(B.Stage), Here, Destination, Player->GetGold(), Reason);
        JourneyFail(Reason);
        return true;
    };
    const auto Advance = [&](Stage Next)
    {
        UE_LOG(LogTemp, Display, TEXT("BRANCH_INPUT stage=%d next=%d room=%d chests=%d gold=%d loc=%s"),
            int32(B.Stage), int32(Next), Here, Bought, Player->GetGold(), *Player->GetActorLocation().ToCompactString());
        B.Stage = Next;
        B.Since = Now;
        NextPathAt = 0;
    };
    if (Dungeon->GetFloorNumber() != 1 || !Rooms.IsValidIndex(9)) return Fail(TEXT("branch-floor"));
    const auto& Elite = Rooms[6];
    const auto& Event = Rooms[9];
    const auto& Station = Rooms[7];
    if (B.Stage == Stage::Before)
    {
        if (Phase || Page || Dungeon->GetClearedMainRooms() < 2) return false;
        if (Here != 2 || !Dungeon->IsRewardClaimed(2) || !Rooms[2].Neighbors.Contains(6) ||
            !Elite.bElite || Elite.bMainRoute || !Elite.Neighbors.Contains(9) || !Event.Neighbors.Contains(7) ||
            Event.EventId != 2 || Event.EventState != ERogueEventState::Available || Player->GetRelicId() >= 0)
            return Fail(TEXT("branch-needs-second-main-elite-recorder-loop"));
        B.InitialChests = Bought;
        Advance(Stage::Elite);
    }
    if (B.Stage == Stage::Elite)
    {
        if (Here != 2 && Here != 6 && Here != INDEX_NONE) return Fail(TEXT("branch-entered-wrong-room"));
        if (Phase == 2 && Destination == 6 && Dungeon->GetActiveRoomId() == 6) B.bFought = true;
        if (Phase == 3 && Destination == 6 && Page && Page->bChoice)
        {
            if (Page->Items.Num() != 2 || !Page->Items.IsValidIndex(Page->Focus) ||
                Page->Items[0].Emblem != Icon::Relic || Page->Items[1].Emblem != Icon::Relic ||
                Page->Items[0].Motif == Page->Items[1].Motif) return Fail(TEXT("branch-elite-cards"));
            B.Relic = Page->Items[Page->Focus].Motif;
        }
        if (Phase || !Dungeon->IsRewardClaimed(6)) return false;
        if (!B.bFought || Here != 6 || B.Relic < 0 || Player->GetRelicId() != B.Relic ||
            Elite.RewardCount != 1 || Elite.State != ERogueliteRoomState::Cleared || Bought != B.InitialChests + 1)
            return Fail(TEXT("branch-elite-receipt"));
        B.BeforeEvent = Player->GetGold();
        B.Spent = Player->GetGoldSpent();
        Advance(Stage::Mark);
    }

    if (Phase || Dungeon->GetClearedMainRooms() != 2 || Dungeon->GetActiveRoomId() != INDEX_NONE ||
        Dungeon->IsBossUnlocked() || Player->GetRelicId() != B.Relic || Bought != B.InitialChests + 1)
        return Fail(TEXT("branch-unexpected-progression"));
    if (Now - B.Since > 35.) return Fail(TEXT("branch-interaction-timeout"));
    if (Now < Deadline) return true;

    // Only follow the real 6–9–7 connection. Approach the visible front of
    // the service instead of pathfinding to the centre of its solid prop.
    const auto Visit = [&](const FRogueliteRoom& Room, int32 From)
    {
        if (Here != From && Here != Room.Id && Here != INDEX_NONE)
        {
            Fail(TEXT("branch-wrong-service-path"));
            return false;
        }
        if (Page) return true;
        if (!PC->IsGameplayInputAllowed()) return false;
        const FVector Service = RogueRegion::ServicePoint(Room);
        const FVector Goal = Service + (Room.Center - Service).GetSafeNormal2D() * 145.;
        if (!WalkTo(Goal, 115, 55)) return false;
        if (Here == Room.Id && !Dungeon->GetInteractionHint().IsEmpty())
        {
            Pulse(EKeys::E);
            Deadline = Now + .35;
        }
        return false;
    };
    const auto At = [&](int32 Room)
    {
        return Here == Room && PC->IsPaused() && Page && Page->bChoice && Page->Items.IsValidIndex(Page->Focus);
    };
    const auto Pick = [&](int32 Index, Stage Next)
    {
        if (!Page || !Page->Items.IsValidIndex(Index) || !Page->Items[Index].bEnabled)
            return Fail(TEXT("branch-disabled-card"));
        if (Page->Focus != Index) JourneyTap(EKeys::Down);
        else
        {
            ++JourneyInput.MenuChoices;
            JourneyTap(EKeys::Enter);
            Advance(Next);
        }
        Deadline = Now + .17;
        return true;
    };
    const auto Close = [&](Stage Next)
    {
        JourneyTap(EKeys::Escape);
        Advance(Next);
        Deadline = Now + .17;
        return true;
    };
    const auto PaidOnce = [&]()
    {
        return B.Price > 0 && Player->GetGoldSpent() == B.Spent + B.Price &&
            Player->GetGold() == B.BeforeEvent + 20 - B.Price && Player->GetCircuitRank(B.Circuit) == B.Rank;
    };
    const auto HealedOnce = [&]()
    {
        return FMath::IsNearlyEqual(Player->GetHealth(), B.Health) && At(7) && Page->Items.Num() >= 2 &&
            Page->Items[0].Emblem == Icon::Heal && !Page->Items[0].bEnabled &&
            Page->Items[0].Tag == (B.bHeal ? TEXT("已领取") : TEXT("生命已满"));
    };
    switch (B.Stage)
    {
    case Stage::Mark:
        if (!Visit(Event, 6)) return true;
        if (!At(9) || Event.EventState != ERogueEventState::Available || Page->Items.Num() < 2 ||
            Page->Items[1].Emblem != Icon::Coins || Page->Items[1].Tag != TEXT("20 金") ||
            Player->GetGold() != B.BeforeEvent) return Fail(TEXT("branch-recorder-choice"));
        return Pick(1, Stage::VerifyMark);
    case Stage::VerifyMark:
        if (Page || Here != 9 || Event.EventState != ERogueEventState::Complete || Event.ResultIndex != 2 ||
            Player->GetGold() != B.BeforeEvent + 20 || Player->GetGoldSpent() != B.Spent)
            return Fail(TEXT("branch-recorder-receipt"));
        Advance(Stage::Station);
        return true;
    case Stage::Station:
        if (!Visit(Station, 9)) return true;
        if (!At(7) || Page->Items.Num() < 2 || Page->Items[0].Emblem != Icon::Heal)
            return Fail(TEXT("branch-station-page"));
        B.bHeal = Player->GetHealth() < Player->GetMaxHealth();
        B.Health = FMath::Min(Player->GetHealth() + 2.f, Player->GetMaxHealth());
        if (B.bHeal) return Pick(0, Stage::VerifyHeal);
        [[fallthrough]];
    case Stage::VerifyHeal:
        if (!HealedOnce() || Player->GetGold() != B.BeforeEvent + 20 || Player->GetGoldSpent() != B.Spent)
            return Fail(TEXT("branch-free-supply"));
        return Pick(1, Stage::Shop);
    case Stage::Shop:
    {
        if (!At(7) || Page->Items.Num() < 2 || Page->Items[1].Emblem != Icon::Circuit)
            return Fail(TEXT("branch-shop-page"));
        const auto& Item = Page->Items[1];
        B.Circuit = Item.Motif;
        B.Rank = Item.Rank;
        B.Price = B.Rank == 1 ? 60 : 100;
        if (B.Circuit < 0 || B.Circuit >= 18 || (B.Rank != 1 && B.Rank != 2) ||
            B.Rank != Player->GetCircuitRank(B.Circuit) + 1 || Player->GetGold() < B.Price ||
            Item.Tag != FString::Printf(TEXT("%d 金"), B.Price)) return Fail(TEXT("branch-circuit-price"));
        return Pick(1, Stage::Receipt);
    }
    case Stage::Receipt:
    case Stage::VerifyStock:
        if (!PaidOnce() || !At(7) || Page->Items.Num() < 2 || Page->Items[1].Emblem != Icon::Circuit ||
            Page->Items[1].Motif != B.Circuit || Page->Items[1].Rank != B.Rank || Page->Items[1].bEnabled ||
            Page->Items[1].Tag != TEXT("已售罄")) return Fail(TEXT("branch-sale-or-stock"));
        return Close(B.Stage == Stage::Receipt ? Stage::ReturnToEvent : Stage::Leave);
    case Stage::ReturnToEvent:
        if (!Visit(Event, 7)) return true;
        if (!At(9) || !PaidOnce() || Page->Items.Num() != 1 || Event.EventState != ERogueEventState::Complete ||
            Event.ResultIndex != 2 || !Page->Subtitle.Contains(TEXT("20 金"))) return Fail(TEXT("branch-event-revisit"));
        return Pick(0, Stage::ReturnToStation);
    case Stage::ReturnToStation:
        if (!Visit(Station, 9)) return true;
        if (!PaidOnce() || !HealedOnce()) return Fail(TEXT("branch-service-revisit"));
        return Pick(1, Stage::VerifyStock);
    case Stage::Leave:
        if (Page || Here != 7 || !PaidOnce() || !PC->IsGameplayInputAllowed()) return Fail(TEXT("branch-exit"));
        Advance(Stage::Complete);
        UE_LOG(LogTemp, Display, TEXT("BRANCH_INPUT COMPLETE elite=1 event=1 service=1 revisit=1 device=%s rooms=2,6,9,7,9,7 relic=%d marked_gold=20 healed=%d circuit=%d rank=%d price=%d wallet=%d"),
            JourneyInput.Device(), B.Relic, B.bHeal, B.Circuit, B.Rank, B.Price, Player->GetGold());
        return true;
    default:
        return Fail(TEXT("branch-stage"));
    }
}
