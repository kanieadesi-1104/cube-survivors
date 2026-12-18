#include "RogueliteHUDStyle.h"
#include "RogueliteJourney.h"
#include "RogueliteFieldNotes.h"
#include "RogueliteRegionPlans.h"
#include "Engine/World.h"
#include "EngineUtils.h"

namespace SurveyMap
{
    using R = ERogueliteRoomType;
    using State = ERogueliteRoomState;
    using Event = ERogueEventState;

    const TCHAR* Kind(const FRogueliteRoom& Room)
    {
        if (Room.bElite) return TEXT("精英");
        switch (Room.Type)
        {
        case R::Start: return TEXT("入口");
        case R::Shop: return TEXT("驿站");
        case R::Boss: return TEXT("首领");
        case R::Passage: return TEXT("通道");
        case R::Event: return TEXT("事件");
        case R::Reward: return TEXT("补给");
        default: return TEXT("战斗");
        }
    }

    bool Prize(const FRogueliteRoom& Rm)
    {
        return Rm.bDiscovered && ((Rm.RewardChest.IsValid() && Rm.RewardChest->CanInteract()) ||
            Rm.EventState == Event::Prize);
    }

    FString Status(const FRogueliteRoom& Room)
    {
        if (!Room.bDiscovered) return Room.bCharted ? TEXT("航图记录   /   未抵达") : TEXT("未知地点   /   未抵达");
        if (Prize(Room)) return TEXT("奖励待领取");
        if (Room.State == State::Sealing || Room.State == State::Combat) return TEXT("战斗中   /   出口封锁");
        if (Room.State == State::Opening) return TEXT("出口开启中");
        if (Room.Type == R::Event)
        {
            switch (Room.EventState)
            {
            case Event::Available: return TEXT("等待挑战");
            case Event::Running: return TEXT("事件进行中");
            case Event::Abandoned: return TEXT("已放弃");
            case Event::Failed: return TEXT("挑战失败");
            default: return TEXT("事件完成");
            }
        }
        if (Room.Type == R::Shop) return TEXT("安全区   /   可整备");
        if (Room.Type == R::Combat || Room.Type == R::Boss) return Room.State == State::Cleared ? TEXT("已清场") : TEXT("待挑战");
        return TEXT("已探索");
    }

    // Traverse revealed connections only. A closed gate can be marked, but shouldn't
    // attract the player while it remains sealed or their path is still unexplored.
    int32 NextStep(const ARogueliteDungeon& D, int32 Pinned)
    {
        const auto& Rooms = D.GetRooms();
        const int32 Start = D.GetCurrentRoomId();
        if (!Rooms.IsValidIndex(Start) || !Rooms.IsValidIndex(Pinned) || Start == Pinned) return INDEX_NONE;
        TArray<int32, TInlineAllocator<16>> Frontier, First;
        Frontier.Add(Start);
        First.Init(INDEX_NONE, Rooms.Num());
        First[Start] = Start;
        for (int32 Index=0; Index < Frontier.Num(); ++Index)
        {
            const int32 From = Frontier[Index];
            if (!CombatUI::Known(Rooms[From]) && From != Start) continue;
            for (const auto& Door : D.GetDoors())
            {
                if (!IsValid(Door.Get()) || Door->WantsSealed() || !Door->IsOpen()) continue;
                const int32 To = Door->RoomA == From ? Door->RoomB : Door->RoomB == From ? Door->RoomA : INDEX_NONE;
                if (!Rooms.IsValidIndex(To) || First[To] != INDEX_NONE || !CombatUI::Visible(D, Rooms[To])) continue;
                First[To] = From == Start ? To : First[From];
                if (To == Pinned) return First[To];
                Frontier.Add(To);
            }
        }
        return INDEX_NONE;
    }
}

void ARogueliteHUD::DrawRoomMap(const ARogueliteGameMode* Mode, bool bExpanded) const
{
    using namespace CombatUI;
    const auto* D = Mode->GetDungeon();
    const auto* PC = Cast<ARoguelitePlayerController>(PlayerOwner);
    if (!D || !PC) return;
    const auto& Rooms = D->GetRooms();
    const int32 Current = D->GetCurrentRoomId();
    const int32 Pinned = PC->MapFloor == D->GetFloorNumber() ? PC->PinnedRoom : INDEX_NONE;
    const int32 Selection = PC->MapSelection;
    const FVector2D Size = bExpanded ? FVector2D(FMath::Min(1080., LayoutSize.X - 72), FMath::Min(620., LayoutSize.Y - 56)) : FVector2D(174, 140);
    const FVector2D TL = bExpanded ? (LayoutSize-Size)*.5 : FVector2D(LayoutSize.X-Size.X-23, 22);
    const double Divider = Size.X - 266;
    const FVector2D A = bExpanded ? TL + FVector2D(22, 98) : TL + FVector2D(13, 12);
    const FVector2D B = bExpanded ? TL + FVector2D(Divider-18, Size.Y-94) : TL + FVector2D(Size.X-13, Size.Y-39);
    const FVector2D Mid = (A+B)*.5;
    const FString MapKey = PC->Binding(ESurveyAction::Map);
    if (bExpanded) RectHUD({}, LayoutSize, FLinearColor(.003f,.011f,.018f,.64f));
    PanelHUD(TL, Size, ShieldColor);
    if (!bExpanded)
    {
        TextHUD(TEXT("N"), TL + FVector2D(13,6), 10, Muted, false, true);
        StrokeHUD(TL + FVector2D(13,Size.Y-32), TL + FVector2D(Size.X-13,Size.Y-32), Edge);
        FitText(MapKey+TEXT("  地图"), TL + FVector2D(13,Size.Y-27), 80, 12, ShieldColor, false, true);
        TextHUD(Mode->GetRunClock(), TL + FVector2D(Size.X-42,Size.Y-28), 13, White, true, true);
    }
    else
    {
        const FString Location = D->IsFinalArena() ? TEXT("终局   /   界轴中庭") :
            FString::Printf(TEXT("%02d    /    %s"), D->GetFloorNumber(), *D->GetFloorName());
        TextHUD(Location, TL+FVector2D(28,16), 24, White, false, true);
        TextHUD(D->IsFinalArena() ? TEXT("归零机枢   ·   按亮起顺序锁定定界楔") :
            FString::Printf(TEXT("主路清场   %d / 3        已收集定界楔   %d / 3"), D->GetClearedMainRooms(), D->GetWedgeCount()),
            TL+FVector2D(29,56), 13, RewardColor);
        TextHUD(TEXT("勘测地图   /   已暂停"), TL+FVector2D(Divider+18,30), 15, ShieldColor, false, true);
        StrokeHUD(TL+FVector2D(22,86),TL+FVector2D(Size.X-22,86),Edge);
        StrokeHUD(TL+FVector2D(Divider,102),TL+FVector2D(Divider,Size.Y-104),Edge);
        TextHUD(TEXT("北"), A+FVector2D(10,18), 12, Muted, true);
        ChevronHUD(A+FVector2D(10,10), {0,-1}, 8, Muted);
        for (int X=0; X<=FMath::FloorToInt((B.X-A.X)/30); ++X)
            for (int Y=0; Y<=FMath::FloorToInt((B.Y-A.Y)/30); ++Y)
                RectHUD(A + FVector2D(X*30,Y*30), {1.5,1.5}, FLinearColor(.18f,.30f,.38f,.35f));
        const FVector2D Info = TL + FVector2D(Divider+20, 108);
        if (Rooms.IsValidIndex(Selection) && Visible(*D,Rooms[Selection]))
        {
            const auto& S = Rooms[Selection];
            const FString Path = S.bMainRoute ? TEXT("主路") : TEXT("支路");
            const FString Route = Path + TEXT("   /   ") + SurveyMap::Kind(S) + (S.bMainRoute && S.Neighbors.Num()>2 ? TEXT("   /   岔口") : TEXT(""));
            TextHUD(Route, Info, 13, S.bMainRoute?RewardColor:HealthColor, false, true);
            FitText(Known(S)?D->GetPlaceName(S):TEXT("尚未勘测"), Info+FVector2D(0,29), 224, 23, White, false, true);
            TextHUD(SurveyMap::Status(S), Info+FVector2D(0,73), 13, SurveyMap::Prize(S)?RewardColor:Muted);
            const FString Marker = S.Id == Current ? TEXT("当前所在") : S.Id == Pinned ? TEXT("已标记") : TEXT("可标记");
            const FString Use = PC->Binding(ESurveyAction::Interact);
            const FString Action = S.Id == Current ? Marker : Use + (S.Id == Pinned ? TEXT("   取消标记") : TEXT("   标记目标"));
            RectHUD(Info+FVector2D(0,111), {222,39}, Track);
            FitText(Action, Info+FVector2D(111,118), 210, 15, ShieldColor, true, true);
            if (S.Id != Current && SurveyMap::NextStep(*D, S.Id)==INDEX_NONE)
                TextHUD(TEXT("通路未开放，标记将保留"), Info+FVector2D(0,157), 12, WarningColor);
            if (S.bDiscovered)
            {
                const auto* Journal=RogueJourney::Get(D);
                const int32 Letter=RogueNotes::Index(D->GetFloorNumber(),S.Id);
                if (Journal && Letter>=0)
                {
                    const auto& Note=RogueNotes::At(Letter);
                    const bool Read=Journal->KnowsNote(D->GetFloorNumber(),S.Id);
                    const FVector2D Card=Info+FVector2D(0,181);
                    RectHUD(Card,{222,91},Track);
                    RectHUD(Card,{3,91},Read?RewardColor:Muted);
                    FitText(Read?Note.Title:TEXT("沿途手记    /    待发现"),Card+FVector2D(12,5),202,13,Read?RewardColor:Muted,false,true);
                    if (Read)
                    {
                        for (int32 Row=0; Row<3; ++Row)
                            FitText(Note.Lines[Row],Card+FVector2D(12,28+Row*19),202,12,White);
                    }
                    else
                    {
                        const TCHAR* LetterHint=S.Id==0 ? TEXT("出发时留意入口路旁") :
                            S.Id==7 ? TEXT("在补给柜台旁找一找") : TEXT("清场后查看出口两旁");
                        FitText(LetterHint,Card+FVector2D(12,32),202,12,White);
                        FitText(TEXT("走近盖有印记的白纸"),Card+FVector2D(12,54),202,12,White);
                    }
                }
            }
        }
        const FVector2D Legend = TL + FVector2D(Divider+25,Size.Y-172);
        for (int32 Row=0; Row<3; ++Row)
        {
            const auto Color = Row==0 ? RewardColor : Row==1 ? HealthColor : WarningColor;
            const auto Dot = Legend + FVector2D(0, Row*23);
            if (Row < 2) StrokeHUD(Dot, Dot+FVector2D(25,0), Color, 2);
            if (Row == 1) StrokeHUD(Dot+FVector2D(0,4), Dot+FVector2D(25,4), Color, 1);
            if (Row == 2) for (int S : {-1,1}) StrokeHUD(Dot+FVector2D(8,S*5),Dot+FVector2D(18,-S*5),Color,2);
            TextHUD(Row==0?TEXT("主路   /   金纹"):Row==1?TEXT("支路   /   双纹"):TEXT("封门   /   暂时无法通过"),Dot+FVector2D(38,-9),12,Muted);
        }
        StrokeHUD(TL+FVector2D(22,Size.Y-84),TL+FVector2D(Size.X-22,Size.Y-84),Edge);
        TextHUD(TEXT("实心   当前位置      菱形   待领奖励      旗帜   标记      信封   沿途手记"), TL+FVector2D(28,Size.Y-73),13,Muted);
        const FString Navigate = PC->UsingPad() ? TEXT("十字键   切换地点") : TEXT("方向键   切换地点");
        FitText(Navigate + TEXT("        ") + PC->Binding(ESurveyAction::Interact) + TEXT("   标记或取消        ") + MapKey + TEXT("   返回冒险"),
            TL+FVector2D(28,Size.Y-45), Size.X-56, 15, White, false, true);
    }

    // Always north-up. Only a visited location can reveal neighbours.
    int32 X0 = MAX_int32, X1 = MIN_int32, Y0 = MAX_int32, Y1 = MIN_int32;
    TArray<const FRogueliteRoom*, TInlineAllocator<16>> Nodes;
    for (const auto& Room : Rooms)
    {
        if (!Visible(*D, Room)) continue;
        Nodes.Add(&Room);
        X0 = FMath::Min(X0,Room.Grid.X); X1 = FMath::Max(X1,Room.Grid.X);
        Y0 = FMath::Min(Y0,Room.Grid.Y); Y1 = FMath::Max(Y1,Room.Grid.Y);
    }
    if (Nodes.IsEmpty()) return;
    const double DX = FMath::Min(bExpanded ? 140. : 34., (B.X-A.X-(bExpanded?78.:14.))/FMath::Max(1,Y1-Y0));
    const double DY = FMath::Min(bExpanded ? 87. : 26., (B.Y-A.Y-(bExpanded?41.:12.))/FMath::Max(1,X1-X0));
    const auto Point = [&](const FRogueliteRoom& R)
    {
        return Mid+FVector2D((R.Grid.Y - (Y0+Y1)*.5)*DX, ((X0+X1)*.5-R.Grid.X)*DY);
    };
    for (const auto& Ref : D->GetDoors())
    {
        const auto* Door = Ref.Get();
        if (!IsValid(Door)) continue;
        const auto* Left = FindRoom(D,Door->RoomA);
        const auto* Right = FindRoom(D,Door->RoomB);
        if (!Nodes.Contains(Left) || !Nodes.Contains(Right) || (!Known(*Left) && !Known(*Right))) continue;
        const bool bClosed = Door->WantsSealed() || !Door->IsOpen();
        const bool bMain = Left->bMainRoute && Right->bMainRoute;
        const auto Color = bClosed ? WarningColor : bMain ? RewardColor : HealthColor;
        const auto U = Point(*Left), V = Point(*Right), Center = (U+V)*.5;
        const auto Dir = (V-U).GetSafeNormal();
        const FVector2D Side = FVector2D(-Dir.Y,Dir.X)*(bExpanded?2.:1.5);
        if (bMain || bClosed) StrokeHUD(U,V,Color,bExpanded?3.f:1.8f);
        else for (int32 S : {-1,1}) StrokeHUD(U+Side*S,V+Side*S,Color,bExpanded?1.6f:1.f);
        if (bClosed)
        {
            const double Radius = bExpanded ? 5 : 2.5;
            RectHUD(Center-FVector2D(Radius,Radius),{Radius*2,Radius*2},Ink);
            for (int32 S : {-1,1}) StrokeHUD(Center-FVector2D(Radius,S*Radius), Center+FVector2D(Radius,S*Radius),Color,bExpanded?2:1.4f);
        }
    }
    const int32 Next = SurveyMap::NextStep(*D,Pinned);
    for (const auto* Room : Nodes)
    {
        const auto At = Point(*Room);
        const bool Here = Current == Room->Id;
        const bool bSelected = bExpanded && Selection==Room->Id;
        const bool bKnown = Known(*Room);
        const auto Color = Here ? ShieldColor : !bKnown ? Muted :
            Room->bElite ? WarningColor : Room->bMainRoute ? RewardColor : HealthColor;
        const FVector2D Half = bExpanded ? FVector2D(FMath::Min(42.,DX*.36),FMath::Min(18.,DY*.31)) : FVector2D(3.6,3.6);
        if (bSelected)
        {
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            {
                const auto Corner = At+FVector2D(X*(Half.X+7),Y*(Half.Y+6));
                StrokeHUD(Corner, Corner-FVector2D(11*X,0), White,2);
                StrokeHUD(Corner, Corner-FVector2D(0,8*Y), White,2);
            }
        }
        const FVector2D Frame(1.5,1.5);
        RectHUD(At-Half-Frame,(Half+Frame)*2,Color);
        RectHUD(At-Half,Half*2,Here ? ShieldColor : Ink);
        if (bExpanded)
        {
            const FString Title = bKnown ? FString(D->GetPlaceName(*Room)) : TEXT("? ")+FString(SurveyMap::Kind(*Room));
            FitText(Title, At-FVector2D(0,9), Half.X*2-4,13,Here ? Ink : Color,true,true);
        }
        else if (Here)
        {
            const auto Bearing = Direction(PC->GetControlRotation().Yaw);
            ChevronHUD(At+Bearing*9,Bearing,4,White,1.6f);
        }
        else if (bKnown) RectHUD(At-FVector2D(1.7,1.7), {3.4,3.4}, Color);
        if (SurveyMap::Prize(*Room))
        {
            const FVector2D Loot = At + FVector2D(-Half.X,-Half.Y);
            RectHUD(Loot-FVector2D(4,4),{8,8},Ink);
            DiamondHUD(Loot,bExpanded?6:4,RewardColor,2);
        }
        if (bExpanded && Room->bDiscovered)
        {
            const auto* Journal=RogueJourney::Get(D);
            if (Journal && Journal->KnowsNote(D->GetFloorNumber(),Room->Id))
            {
                const FVector2D Stamp=At+FVector2D(Half.X-8,Half.Y+3);
                RectHUD(Stamp-FVector2D(2,2),{20,15},Ink);
                RectHUD(Stamp,{16,11},White);
                StrokeHUD(Stamp,Stamp+FVector2D(8,6),Ink,1.5f);
                StrokeHUD(Stamp+FVector2D(16,0),Stamp+FVector2D(8,6),Ink,1.5f);
                DiamondHUD(Stamp+FVector2D(8,6),2.5,WarningColor,2.4f);
            }
        }
        if (Room->Id==Pinned)
        {
            const FVector2D Flag = At+FVector2D(Half.X,-Half.Y);
            const double H = bExpanded ? 18. : 9.;
            StrokeHUD(Flag,Flag-FVector2D(0,H),White,bExpanded?2:1.4f);
            RectHUD(Flag-FVector2D(0,H),{H*.74,H*.48},White);
        }
        if (Here && Rooms.IsValidIndex(Next))
        {
            const FVector2D End = Point(Rooms[Next]);
            const FVector2D Dir = (End-At).GetSafeNormal();
            ChevronHUD((End+At)*.5,Dir,bExpanded?9:4,White,bExpanded?3:1.5f);
        }
    }
}

void ARogueliteHUD::DrawObjectiveGuidance(const ARoguelitePlayerCharacter* Hero, const ARogueliteGameMode* Mode)
{
    using namespace CombatUI;
    if (Mode->IsRunOver()) return;
    const auto* PC = Cast<ARoguelitePlayerController>(PlayerOwner);
    const FVector From = Hero->GetActorLocation();
    FVector Goal = FVector::ZeroVector;
    FString Label;
    auto Color = RewardColor;
    float Height = 180, Near = 230;
    bool bOverSign=false;
    if (const auto* D = Mode->GetDungeon())
    {
        const auto* Room = FindRoom(D,D->GetCurrentRoomId());
        const auto* Boss = Mode->GetBoss();
        if (IsValid(Boss) && Boss->GetWedgeTarget(Goal))
        {
            if (Boss->IsWithinWedge()) return;
            Label = FString::Printf(TEXT("定界楔 %d"),Boss->GetLockedWedges()+1);
            Near = 0;
        }
        else if (!Room) return;
        else if (D->GetActiveRoomId()!=INDEX_NONE)
        {
            if (!D->GetEscortLocation(Goal)) return;
            Label = TEXT("记录员");
            Color = ShieldColor;
            Near = 460;
        }
        else if (const int32 To=PC && PC->MapFloor==D->GetFloorNumber() ?
            SurveyMap::NextStep(*D,PC->PinnedRoom) : INDEX_NONE; To!=INDEX_NONE)
        {
            // Once the player has pinned a reachable destination, guide the
            // next traversable leg even if they leave a chest for the return.
            const auto& Next = D->GetRooms()[To];
            Goal = D->GetRouteWaypoint(To,From);
            Label = Known(Next) ? D->GetPlaceName(Next) : SurveyMap::Kind(Next);
            Color = ShieldColor;
            Near = 8; // A tight approach to cover may need a very short leg.
        }
        else if (Room->RewardChest.IsValid() && Room->RewardChest->CanInteract())
        {
            Goal = Room->RewardChest->GetActorLocation();
            Label = Room->RewardChest->GetTier()>=2 ? TEXT("金箱") : TEXT("宝箱");
            Height = 135;
        }
        else if (Room->Type == ERogueliteRoomType::Boss && Room->EventMarker.IsValid() && !Room->EventMarker->IsHidden())
        {
            Goal = RogueRegion::ServicePoint(*Room);
            Label = D->IsFinalArena() ? TEXT("启动机枢") : D->GetFloorNumber()==3 ? TEXT("定界楔座") : TEXT("出口");
            Near = 340;
        }
        else if (Room->Type == ERogueliteRoomType::Shop ||
            (Room->Type==ERogueliteRoomType::Event && (Room->EventState==ERogueEventState::Available || Room->EventState==ERogueEventState::Prize)))
        {
            Goal = RogueRegion::ServicePoint(*Room);
            Label = Room->Type==ERogueliteRoomType::Shop ? TEXT("补给台") : Room->EventState==ERogueEventState::Prize ? TEXT("领取奖励") : TEXT("事件");
            Near = Room->Type==ERogueliteRoomType::Shop ? 510 : 345;
            bOverSign=true;
            Height=Room->EventMarker.IsValid()?FMath::Clamp(float(Room->EventMarker->GetActorLocation().Z-Goal.Z),235.f,310.f):255.f;
        }
        else return;
    }
    else
    {
        if (Mode->IsBossActive() || Mode->GetKillCount()<Mode->GetKillGoal()) return;
        if (!ObjectiveAltar.IsValid()) for (TActorIterator<ARogueliteAltar> It(GetWorld()); It; ++It) { ObjectiveAltar = *It; break; }
        if (!ObjectiveAltar.IsValid()) return;
        Goal = ObjectiveAltar->GetActorLocation();
        Label = TEXT("祭坛");
    }
    const float Range = FVector::Dist2D(From,Goal);
    if (Range<Near) return;
    FVector2D Mark;
    const auto Middle = LayoutSize*.5;
    const bool bAhead = ProjectHUD(Goal+FVector(0,0,Height), Mark);
    // The objective card and minimap occupy the upper corners even when
    // the tracked goal grows to another line. Include the full caption.
    const auto TopLimit=[this](double X){ return X<448 || X>LayoutSize.X-300 ? 184. : 150.; };
    const bool bInside=bAhead && Mark.X>102 && Mark.X<LayoutSize.X-102 &&
        Mark.Y>TopLimit(Mark.X)+(bOverSign?48.:0.) && Mark.Y<LayoutSize.Y-193;
    if (bInside)
    {
        if (!bOverSign)
        {
            DiamondHUD(Mark,10,Ink,5);
            DiamondHUD(Mark,10,Color,2);
        }
    }
    else
    {
        FVector2D Unit = bAhead ? (Mark-Middle).GetSafeNormal() : Direction((Goal-From).Rotation().Yaw - PlayerOwner->GetControlRotation().Yaw);
        if (Unit.IsNearlyZero()) Unit = {0,-1};
        const double Side=(Middle.X-103)/FMath::Max(.01,FMath::Abs(Unit.X));
        const double Vertical=FMath::Max(.01,FMath::Abs(Unit.Y));
        const double Limit=Unit.Y>0 ? 195. : 154.;
        Mark=Middle+Unit*FMath::Min(Side,(Middle.Y-Limit)/Vertical);
        if (Mark.Y<TopLimit(Mark.X)) Mark=Middle+Unit*((Middle.Y-184.)/Vertical);
        ChevronHUD(Mark,Unit,10,Ink,6);
        ChevronHUD(Mark,Unit,10,Color,3);
    }
    const FString CaptionText = Label+FString::Printf(TEXT("   %.0f m"), Range*.01);
    const float Span = FMath::Min(182.f,TextSpan(CaptionText,13,true)+18);
    // The gold 3D sign already marks the post. Keep the label above it
    // and leave the speaker, their face and the approach lane clear.
    const float Offset=bInside && bOverSign?-62.f:Mark.Y>LayoutSize.Y-237?-48.f:16.f;
    RectHUD(Mark+FVector2D(-Span*.5,Offset), {Span,28}, Ink);
    FitText(CaptionText, Mark+FVector2D(0,Offset+4),Span-12,13,Color,true,true);
}
