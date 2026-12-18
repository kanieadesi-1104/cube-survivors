#include "RogueliteHUDStyle.h"
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"

#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace CombatUI
{
    // Match Canvas' runtime font, including the fallback glyphs for CJK and controller labels.
    struct FMeasuredText final : FCanvasTextItem
    {
        using FCanvasTextItem::FCanvasTextItem;
        using FCanvasTextItem::GetTextSize;
    };

    FString LocalizedStatus(const FString& Raw)
    {
        // Only player-facing messages are shown; seed and setup diagnostics stay in logs.
        if (Raw.IsEmpty() || Raw.StartsWith(TEXT("Seed ")) || Raw.StartsWith(TEXT("Role selected:"))
            || Raw.StartsWith(TEXT("Locked:")) || Raw == TEXT("Target lock released") || Raw == TEXT("VICTORY") || Raw == TEXT("DEFEAT")) return FString();
        if (Raw.EndsWith(TEXT(" XP")) || Raw.EndsWith(TEXT(" gold"))) return FString(); // The counters already show pickups.
        if (Raw.EndsWith(TEXT(" HP"))) return FString(); // Damage is shown by the health bar and edge flash.
        if (Raw.StartsWith(TEXT("已选择：")) || Raw.StartsWith(TEXT("经验 +")) || Raw.StartsWith(TEXT("金币 +"))) return FString();
        if (Raw.StartsWith(TEXT("Need "))) return TEXT("金币不足，继续击败敌人收集金币");
        if (Raw == TEXT("Upgrade: Power") || Raw == TEXT("Chest upgrade: Power")) return TEXT("力量提升 · 攻击伤害增加");
        if (Raw == TEXT("Upgrade: Attack speed") || Raw == TEXT("Chest upgrade: Attack speed")) return TEXT("攻速提升 · 出手更加迅捷");
        if (Raw == TEXT("Upgrade: Vitality") || Raw == TEXT("Chest upgrade: Vitality")) return TEXT("体魄提升 · 生命上限与生命恢复");
        if (Raw == TEXT("Duplicate technique: power and healing instead")) return TEXT("已掌握此技巧 · 转化为伤害强化与治疗");
        if (Raw == TEXT("Technique: wider sweep + knockback")) return TEXT("获得重击技巧 · 横扫扩大，并击退敌人");
        if (Raw == TEXT("Mastery: every third sweep releases a blade wave")) return TEXT("获得剑气 · 每第三次横扫释放远距剑气");
        if (Raw == TEXT("Technique: bullets pierce one extra enemy")) return TEXT("获得穿透 · 子弹可穿透一名额外敌人");
        if (Raw == TEXT("Mastery: every fifth shot ricochets once")) return TEXT("获得弹射 · 每第五发子弹弹射一次");
        if (Raw == TEXT("The Guard has awakened!")) return TEXT("守卫已苏醒 · 留意地面预警");
        // Keep future localized messages, without leaking untranslated debug text into the HUD.
        for (TCHAR Character : Raw) if (Character >= 0x4e00 && Character <= 0x9fff) return Raw;
        return FString();
    }
}

void ARogueliteHUD::TextHUD(const FString& Text, FVector2D Position, float Size, const FLinearColor& Color, bool Center, bool Bold) const
{
    if (!Canvas || !GEngine || Text.IsEmpty()) return;
    // Canvas in UE 5.8 requires a UFont even when a Slate font description is supplied.
    // The engine owns this runtime font, whose CoreStyleDefault source includes CJK fallback.
    // A composite-only FCoreStyle font has no FontObject and Canvas silently skips it.
    const UFont* RuntimeFont = GEngine->GetMediumFont();
    if (!RuntimeFont) return;
    const FSlateFontInfo Font(RuntimeFont, FMath::Max(8, FMath::RoundToInt(Size * UIScale)), Bold ? "Bold" : "Regular");
    FCanvasTextItem Item(Position * UIScale, FText::FromString(Text), Font, Color);
    Item.bCentreX = Center;
    Item.EnableShadow(FLinearColor(0, 0, 0, 0.70f), FVector2D(0, 1) * UIScale);
    Canvas->DrawItem(Item);
}

void ARogueliteHUD::RectHUD(FVector2D Position, FVector2D Size, const FLinearColor& Color) const
{
    FCanvasTileItem Item(Position * UIScale, Size * UIScale, Color);
    Item.BlendMode = SE_BLEND_Translucent;
    Canvas->DrawItem(Item);
}

void ARogueliteHUD::StrokeHUD(FVector2D Start, FVector2D End, const FLinearColor& Color, float Thickness) const
{
    FCanvasLineItem Item(Start * UIScale, End * UIScale);
    Item.SetColor(Color);
    Item.LineThickness = Thickness * UIScale;
    Canvas->DrawItem(Item);
}

void ARogueliteHUD::PanelHUD(FVector2D Position, FVector2D Size, const FLinearColor& Accent) const
{
    RectHUD(Position + FVector2D(0, 4), Size, FLinearColor(0, 0, 0, 0.30f));
    RectHUD(Position, Size, CombatUI::Ink);
    StrokeHUD(Position,Position+FVector2D(Size.X,0),CombatUI::Edge);
    RectHUD(Position,{29,2},Accent);
    RectHUD(Position,{2,13},Accent);
    RectHUD(Position+Size-FVector2D(14,2),{14,2},Accent);
    RectHUD(Position+Size-FVector2D(2,9),{2,9},Accent);
}

void ARogueliteHUD::BarHUD(FVector2D Position, FVector2D Size, float Fraction, const FLinearColor& Color) const
{
    RectHUD(Position, Size, CombatUI::Track);
    RectHUD(Position, FVector2D(Size.X * FMath::Clamp(Fraction, 0.0f, 1.0f), Size.Y), Color);
    StrokeHUD(Position + FVector2D(0, Size.Y), Position + Size, FLinearColor(0, 0, 0, 0.45f));
}

void ARogueliteHUD::RingHUD(FVector2D Center, float Radius, float Fraction, const FLinearColor& Color, float Thickness) const
{
    const float Sweep = FMath::Clamp(Fraction, 0.0f, 1.0f) * 2.0f * PI;
    const int32 Segments = FMath::Max(1, FMath::CeilToInt(48 * Fraction));
    for (int32 Index = 0; Index < Segments; ++Index)
    {
        const float A = -PI * 0.5f + Sweep * Index / Segments;
        const float B = -PI * 0.5f + Sweep * (Index + 1) / Segments;
        StrokeHUD(Center + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius,
            Center + FVector2D(FMath::Cos(B), FMath::Sin(B)) * Radius, Color, Thickness);
    }
}

void ARogueliteHUD::DiamondHUD(FVector2D Center, float Radius, const FLinearColor& Color, float Thickness) const
{
    StrokeHUD(Center + FVector2D(0, -Radius), Center + FVector2D(Radius, 0), Color, Thickness);
    StrokeHUD(Center + FVector2D(Radius, 0), Center + FVector2D(0, Radius), Color, Thickness);
    StrokeHUD(Center + FVector2D(0, Radius), Center + FVector2D(-Radius, 0), Color, Thickness);
    StrokeHUD(Center + FVector2D(-Radius, 0), Center + FVector2D(0, -Radius), Color, Thickness);
}

bool ARogueliteHUD::ProjectHUD(const FVector& WorldPosition, FVector2D& ScreenPosition) const
{
    if (!PlayerOwner->ProjectWorldLocationToScreen(WorldPosition, ScreenPosition)) return false;
    ScreenPosition /= UIScale;
    return true;
}


float ARogueliteHUD::TextSpan(const FString& Value, float Size, bool bBold) const
{
    if (!GEngine || !GEngine->GetMediumFont() || Value.IsEmpty()) return 0;
    const FSlateFontInfo Font(GEngine->GetMediumFont(),FMath::Max(8,FMath::RoundToInt(Size*UIScale)),bBold?"Bold":"Regular");
    const CombatUI::FMeasuredText TextItem(FVector2D::ZeroVector,FText::FromString(Value),Font,CombatUI::White);
    return TextItem.GetTextSize(1.f).X/UIScale;
}

void ARogueliteHUD::FitText(const FString& Value, FVector2D Pos, float Width, float Size, const FLinearColor& Tint, bool Center, bool bBold) const
{
    if (Value.IsEmpty() || Width<=0) return;
    const float Extent=TextSpan(Value,Size,bBold);
    if (Extent>Width)
    {
        const float Small=FMath::Max(FMath::Min(10.f,Size), FMath::FloorToFloat(Size*Width/Extent));
        Pos.Y+=(Size-Small)*.66f;
        Size=Small;
        if (TextSpan(Value,Size,bBold)>Width)
        {
            int32 Low=0, High=Value.Len();
            while (Low<High)
            {
                const int32 Mid=(Low+High+1)/2;
                if (TextSpan(Value.Left(Mid)+TEXT("…"),Size,bBold)>Width) High=Mid-1;
                else Low=Mid;
            }
            TextHUD(Value.Left(Low)+TEXT("…"),Pos,Size,Tint,Center,bBold);
            return;
        }
    }
    TextHUD(Value,Pos,Size,Tint,Center,bBold);
}

void ARogueliteHUD::Caption(const FString& Value, float Y, float Width, float Size, const FLinearColor& Tint) const
{
    if (Value.IsEmpty()) return;
    const float Span=FMath::Min(FMath::Min(Width, float(LayoutSize.X)-32),TextSpan(Value,Size,true)+36);
    const float H=Size*1.5f+15;
    const FVector2D TL((LayoutSize.X-Span)*.5,Y);
    RectHUD(TL,{Span,H},CombatUI::Ink);
    RectHUD(TL+FVector2D(0,6), {2,H-12},Tint);
    FitText(Value,{LayoutSize.X*.5,Y+6},Span-24,Size,Tint,true,true);
}

void ARogueliteHUD::ChevronHUD(FVector2D At, FVector2D Facing, float Radius, FLinearColor Tint, float Thickness) const
{
    const FVector2D Side(-Facing.Y,Facing.X);
    for (int Sign:{-1,1})
        StrokeHUD(At+Facing*Radius*.77,At-Facing*Radius*.43+Side*Radius*Sign*.85,Tint,Thickness);
}


void ARogueliteHUD::DrawRoomProgress(const ARogueliteGameMode* Mode)
{
    using namespace CombatUI;
    const auto* D=Mode->GetDungeon();
    if (!D) return;
    const auto* R=FindRoom(D,D->GetCurrentRoomId());
    using S=ERogueliteRoomState;
    const bool Sealing=R && R->State==S::Sealing;
    const bool Battle=R && (Sealing || R->State==S::Combat);
    const bool Core=D->IsFinalArena();
    const bool Event=D->IsEventRunning();
    const auto* Boss=Mode->GetBoss();
    const bool HasCore=Core && IsValid(Boss) && Boss->IsAlive();
    const int32 Steps=Core ? (HasCore ? Boss->GetLockedWedges() : 0) : D->GetClearedMainRooms();
    const auto Accent=Battle?WarningColor:Steps==3?RewardColor:ShieldColor;
    const FVector2D Origin(22,22);
    const float Width=FMath::Min(320.f,float(LayoutSize.X)*.319f);
    const auto* Session=RogueJourney::Get(this);
    const auto* Hero=Cast<ARoguelitePlayerCharacter>(PlayerOwner->GetPawn());
    const FString Target=Session && Hero?Session->TrackedGoal(*Hero):FString();
    PanelHUD(Origin,{Width,Target.IsEmpty()?108.:139.},Accent);
    if (!Target.IsEmpty())
    {
        RectHUD(Origin+FVector2D(14,101),{Width-28.,1},Track);
        FitText(Target,Origin+FVector2D(15,109),Width-30,13,
            Session->Active.bGoalMet?RewardColor:ShieldColor,false,true);
    }
    const FString Where=Core ? TEXT("终局    /    界轴中庭") : FString::Printf(TEXT("%02d   %s    /    %s"),
        D->GetFloorNumber(), *D->GetFloorName(), R?D->GetPlaceName(*R):TEXT("连接通道"));
    FitText(Where,Origin+FVector2D(15,10),Width-30,13,Muted,false,true);
    FString What=D->GetObjectiveText();
    if (HasCore) What=Steps==3 ? TEXT("击破归零机枢") : Steps==2 ? TEXT("锁定最后一楔，解除机枢护甲") :
        Boss->IsDamageLocked() ? TEXT("前往亮起的楔座，锁定定界楔") : TEXT("攻击机枢，让下一枚楔子亮起");
    else if (Battle && !Event)
    {
        if (Sealing) What=FString::Printf(TEXT("封门   ·   第 %d 波即将出现"),R->WaveNumber);
        else What=FString::Printf(TEXT("第 %d / %d 波    ·    剩余 %d"),R->WaveNumber,R->WaveCount,D->GetAliveEnemyCount(R->Id)+R->PendingEnemies);
    }
    else if (R && R->State==S::Opening) What=TEXT("已清场   ·   出口正在开启");
    else if (R && !R->FailureReason.IsEmpty() && R->State==S::Unvisited) What=TEXT("遭遇未就绪   ·   离开后重试");
    if (What.IsEmpty()) What=D->IsBossUnlocked()?TEXT("前往区域守卫的领地"):TEXT("沿金纹前进，清理主路");
    // Split time-limited objectives before the last clause, retaining all counters.
    FString Extra;
    if (Event && TextSpan(What,15,true)>Width-30)
    {
        int32 Dot=What.Find(TEXT(" · "),ESearchCase::CaseSensitive,ESearchDir::FromEnd);
        if (Dot!=INDEX_NONE) {Extra=What.Mid(Dot+3);What=What.Left(Dot);}
    }
    FitText(What,Origin+FVector2D(15,37),Width-30,16,White,false,true);
    const FString Count=FString::Printf(TEXT("%s   %d / 3"),Core?TEXT("定界楔"):TEXT("主路"),Steps);
    if (!Extra.IsEmpty()) FitText(Extra,Origin+FVector2D(15,74),Width-30,13,RewardColor);
    else
    {
        TextHUD(Count,Origin+FVector2D(15,75),12,Muted,false,true);
        const float Measure=(Width-130.f)/3;
        for (int32 I=0;I<3;++I)
        {
            const auto At=Origin+FVector2D(105+Measure*I,82);
            RectHUD(At,{Measure-5,6},I<Steps ? RewardColor : Track);
            if (I==Steps && Battle) RectHUD(At,{4,6},WarningColor);
        }
    }
    static const bool bRoomDebug = !UE_BUILD_SHIPPING && FParse::Param(FCommandLine::Get(), TEXT("roomdebug"));
    if (bRoomDebug)
    {
        const FVector2D DebugAt(28, 151);
        PanelHUD(DebugAt, FVector2D(400, 103), CombatUI::Muted);
        TextHUD(FString::Printf(TEXT("RoomID %d  Active %d  State %d"), D->GetCurrentRoomId(), D->GetActiveRoomId(), R ? static_cast<int32>(R->State) : -1), DebugAt + FVector2D(12, 10), 12, CombatUI::White);
        TextHUD(FString::Printf(TEXT("Pending %d  Alive %d  Rewards %d  Fallback %d"), R ? R->PendingEnemies : 0, R ? D->GetAliveEnemyCount(R->Id) : 0, R ? R->RewardCount : 0, D->HasUsedFallback()), DebugAt + FVector2D(12, 35), 12, CombatUI::White);
        TextHUD(TEXT("Failure: ") + (D->GetLastFailure().IsEmpty() ? FString(TEXT("none")) : D->GetLastFailure().Left(45)), DebugAt + FVector2D(12, 62), 11, CombatUI::Danger);
    }
}



void ARogueliteHUD::DrawCamp(const ARoguelitePlayerCharacter* Hero) const
{
    using namespace CombatUI;
    const auto* J=RogueJourney::Get(this);
    const auto Shortcut=Key(PlayerOwner,ESurveyAction::Map);
    const auto Gear=Key(PlayerOwner,ESurveyAction::Pause);
    PanelHUD({22,22},{264,75},RewardColor);
    TextHUD(TEXT("回响营地"),{39,29},19,White,false,true);
    FitText(Shortcut+TEXT("   任务台     /     勘测点  ")+FString::FromInt(J?J->Profile.Points:0),{40,62},230,13,RewardColor);
    const auto PauseWidth=FMath::Min(185.f,TextSpan(Gear+TEXT("   暂停"),13,true)+29);
    RectHUD({LayoutSize.X-22-PauseWidth,22},{PauseWidth,34},Ink);
    FitText(Gear+TEXT("   暂停"),{LayoutSize.X-22-PauseWidth*.5,29},PauseWidth-15,13,White,true,true);

    // Keep the nearest physical signs and the exit legible even from behind a counter.
    static const TCHAR* Signs[]={TEXT("剑士"),TEXT("枪手"),TEXT("出发"),TEXT("任务台"),TEXT("工坊"),TEXT("档案馆"),TEXT("观景台")};
    struct FSite { int32 Id; double Range; FVector2D Point; };
    TArray<FSite,TInlineAllocator<7>> Sites;
    // Keep the practice board, its counter target and the enemy silhouette
    // clear. Nearby facilities remain identifiable when walking up to them.
    const auto* Practice=J?J->PracticeTarget.Get():nullptr;
    FVector2D Partner=FVector2D::ZeroVector;
    const bool bRehearsal=Practice && ProjectHUD(Practice->GetActorLocation(),Partner);
    for (TActorIterator<ARogueliteCampStation> It(GetWorld());It;++It)
    {
        const int32 Id=It->GetKind();
        const double Range=FVector::Dist2D(Hero->GetActorLocation(),It->GetActorLocation());
        FVector2D At;
        if (Id<0 || Id>=7 || Range>2020 || !ProjectHUD(It->GetActorLocation()+FVector(0,0,Id==2?181:Id>=3?222:165),At)) continue;
        if (At.X<53 || At.X>LayoutSize.X-53 || At.Y<62 || At.Y>LayoutSize.Y*.68 ||
            (At.X<335 && At.Y<119) || (At.X>LayoutSize.X-204 && At.Y<88)) continue;
        if (bRehearsal && Range>275 &&
            ((FMath::Abs(At.X-Partner.X)<158 && At.Y>Partner.Y-190 && At.Y<Partner.Y+100) ||
             (At.Y<115 && FMath::Abs(At.X-LayoutSize.X*.5)<320))) continue;
        Sites.Add({Id,Range,At});
    }
    Sites.Sort([](const FSite& A,const FSite& B){return A.Range<B.Range;});
    TArray<FVector2D,TInlineAllocator<7>> Placed;
    for (const auto& Site:Sites)
    {
        const auto At=Site.Point;
        if (Placed.ContainsByPredicate([At](const auto& P){ return FMath::Abs(P.X-At.X)<99 && FMath::Abs(P.Y-At.Y)<47; })) continue;
        Placed.Add(At);
        const int32 Id=Site.Id;
        const auto Accent=Id==2 ? RewardColor : Id==0 || Id==3 ? HealthColor : ShieldColor;
        const bool Near=Site.Range<275;
        const double Width=Id<3 || Id==4?62:80;
        RectHUD(At-FVector2D(Width*.5,6),{Width,32},Near?Accent:Ink);
        RectHUD(At-FVector2D(Width*.5,6),{Width,2},Accent);
        TextHUD(Signs[Id],At,14,Near?Ink:White,true,true);
        ChevronHUD(At+FVector2D(0,31),{0,1},5,Accent);
    }
}

void ARogueliteHUD::DrawResultPanel(const ARoguelitePlayerCharacter* PawnCharacter, const ARogueliteGameMode* Mode) const
{
    RectHUD(FVector2D::ZeroVector, LayoutSize, FLinearColor(0.005f, 0.012f, 0.025f, 0.76f));
    const FVector2D Origin(LayoutSize.X * 0.5f - 290, LayoutSize.Y * 0.5f - 154);
    const FLinearColor Accent = Mode->DidWin() ? CombatUI::Green : CombatUI::Danger;
    PanelHUD(Origin, FVector2D(580, 308), Accent);
    TextHUD(Mode->DidWin() ? TEXT("挑战成功") : TEXT("本次冒险结束"), Origin + FVector2D(290, 30), 32, Accent, true, true);
    TextHUD(Mode->DidWin() ? TEXT("守卫已被击败，战场属于你。") : TEXT("留意攻击预警，利用闪避寻找下一次机会。"), Origin + FVector2D(290, 81), 16, CombatUI::Muted, true);
    static const TCHAR* Labels[] = { TEXT("用时"), TEXT("击杀"), TEXT("等级") };
    const FString Values[] = { Mode->GetRunClock(), FString::FromInt(Mode->GetKillCount()), FString::FromInt(PawnCharacter->GetLevel()) };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const float X = Origin.X + 100 + Index * 190;
        TextHUD(Labels[Index], FVector2D(X, Origin.Y + 130), 14, CombatUI::Muted, true);
        TextHUD(Values[Index], FVector2D(X, Origin.Y + 155), 27, CombatUI::White, true, true);
    }
    TextHUD(PawnCharacter->GetRouteReadout(), Origin + FVector2D(290, 192), 15, Accent, true);
    StrokeHUD(Origin + FVector2D(30, 215), Origin + FVector2D(550, 215), CombatUI::Edge);
    TextHUD(CombatUI::Key(PlayerOwner,ESurveyAction::Reload)+TEXT("  重新开始"), Origin + FVector2D(180, 245), 19, CombatUI::Blue, true, true);
    TextHUD(CombatUI::Key(PlayerOwner,ESurveyAction::Pause)+TEXT("  打开菜单"), Origin + FVector2D(420, 245), 19, CombatUI::White, true);
}

void ARogueliteHUD::DrawHUD()
{
    Super::DrawHUD();
    using namespace CombatUI;
    if (!Canvas || !PlayerOwner || Canvas->SizeX<=0 || Canvas->SizeY<=0) return;
    const auto* PC=Cast<ARoguelitePlayerController>(PlayerOwner);
    if (!PC || PC->GetMenuScreen()!=ERogueliteMenuScreen::None) return;
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const auto* Hero=Cast<ARoguelitePlayerCharacter>(PC->GetPawn());
    if (!Mode || !Hero || (!Mode->IsRunStarted() && !Mode->IsInCamp())) return;
    const bool Map=Mode->IsDungeonMode() && !Mode->IsInCamp() && PC->IsRoomMapVisible() && !Mode->IsRunOver();
    const float Base=FMath::Min(Canvas->SizeX/1280.f,Canvas->SizeY/720.f);
    UIScale=Base*FMath::Clamp(PC->Controls.HUDScale,.8f,Map?1.15f:1.35f);
    LayoutSize=FVector2D(Canvas->SizeX,Canvas->SizeY)/UIScale;
    const auto Colors=CombatUI::Scheme(PC->Controls.Palette);
    WarningColor=Colors.Warning;
    ShieldColor=Colors.Shield;
    HealthColor=Colors.Health;
    RewardColor=Colors.Reward;
    bReduceFlash=PC->Controls.bLowFlash;
    if (Map) { DrawRoomMap(Mode,true); return; }
    if (Mode->IsRunOver()) { DrawResultPanel(Hero,Mode); return; }
    DrawEnemyIndicators(Hero);
    DrawAwareness(Hero,Mode);
    if (Mode->IsInCamp()) DrawCamp(Hero);
    else
    {
        DrawObjectiveGuidance(Hero,Mode);
        if (Mode->IsDungeonMode())
        {
            DrawRoomProgress(Mode);
            DrawRoomMap(Mode,false);
        }
        else
        {
            PanelHUD({22,22},{307,84},ShieldColor);
            TextHUD(Mode->IsCombatTrial()?TEXT("铜环试炼"):TEXT("遗迹探索"),{39,32},14,Muted);
            const FString What=Mode->IsBossActive()?TEXT("击败高台守卫"):Mode->GetKillCount()>=Mode->GetKillGoal()?
                TEXT("前往祭坛，唤醒守卫"):FString::Printf(TEXT("击败敌人    %d / %d"),Mode->GetKillCount(),Mode->GetKillGoal());
            TextHUD(What,{39,59},18,White,false,true);
            TextHUD(Mode->GetRunClock(),{LayoutSize.X-74,32},22,White,true,true);
        }
        if (const auto* Boss=Mode->GetBoss();IsValid(Boss) && Boss->IsAlive()) DrawBoss(*Boss);
    }
    DrawVitals(Hero,Mode->IsInCamp());
    DrawMessages(Hero,Mode);
}
