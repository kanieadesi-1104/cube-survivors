#include "RogueliteMVP.h"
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
	const FLinearColor Ink(0.015f, 0.027f, 0.046f, 0.90f);
	const FLinearColor Track(0.065f, 0.095f, 0.14f, 0.94f);
	const FLinearColor Edge(0.20f, 0.29f, 0.38f, 0.60f);
	const FLinearColor White(0.94f, 0.97f, 1.0f);
	const FLinearColor Muted(0.60f, 0.70f, 0.80f);
	const FLinearColor Blue(0.12f, 0.70f, 0.96f);
	const FLinearColor Gold(1.0f, 0.77f, 0.28f);
	const FLinearColor Danger(1.0f, 0.30f, 0.16f);
	const FLinearColor Green(0.34f, 0.91f, 0.61f);

	const FRogueliteRoom* FindRoom(const ARogueliteDungeon* Dungeon, int32 Id)
	{
		return Dungeon ? Dungeon->GetRooms().FindByPredicate([Id](const FRogueliteRoom& Room) { return Room.Id == Id; }) : nullptr;
	}

	FString EnemyName(const ARogueliteEnemy* Enemy)
	{
		return Enemy->GetEnemyLabel();
	}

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
	StrokeHUD(Position, Position + FVector2D(Size.X, 0), CombatUI::Edge);
	StrokeHUD(Position + FVector2D(0, Size.Y), Position + Size, CombatUI::Edge);
	RectHUD(Position, FVector2D(3, Size.Y), Accent);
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

void ARogueliteHUD::DrawEnemyIndicators(const ARoguelitePlayerCharacter* PawnCharacter) const
{
	const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const bool bDungeon = Mode && Mode->IsDungeonMode();
	ARogueliteEnemy* Locked = bDungeon ? nullptr : PawnCharacter->GetLockedTarget();
	ARogueliteEnemy* Automatic = bDungeon && PawnCharacter->IsManualAiming() ? nullptr : PawnCharacter->GetCombatTarget();
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
	{
		const ARogueliteEnemy* Enemy = *It;
		if (bDungeon && Mode->GetDungeon() && !Mode->IsEnemyActiveForPlayer(Enemy)) continue;
		if (!Enemy->IsAlive() || FVector::DistSquared(PawnCharacter->GetActorLocation(), Enemy->GetActorLocation()) > FMath::Square(2800.0f)
			|| !PlayerOwner->LineOfSightTo(Enemy)) continue;
		FVector2D Head;
		if (!ProjectHUD(Enemy->GetHeadAimPoint() + FVector(0, 0, Enemy->GetHeadHitRadius() + 28), Head)
			|| Head.X < 70 || Head.X > LayoutSize.X - 70 || Head.Y < 140 || Head.Y > LayoutSize.Y - 145) continue;
		const bool bLocked = Enemy == Locked;
		const bool bAutomatic = !bLocked && Enemy == Automatic;
		const bool bWarning = Enemy->IsTelegraphing();
		const bool bFocus = bLocked || bAutomatic || Enemy->IsGuard();
		if (bDungeon && !bFocus)
		{
			if (bWarning) DiamondHUD(Head - FVector2D(0, 9), 4, CombatUI::Danger, 2);
			if (Enemy->GetHealth() < Enemy->GetMaxHealth())
				BarHUD(Head - FVector2D(17, 0), FVector2D(34, 3), Enemy->GetHealth() / Enemy->GetMaxHealth(), CombatUI::Danger);
			continue;
		}
		const float Width = Enemy->IsGuard() ? 112 : 84;
		const FLinearColor Color = bWarning ? CombatUI::Danger : bLocked ? CombatUI::Blue : FLinearColor(0.91f, 0.39f, 0.28f);
		const FString Name = (bLocked ? TEXT("锁定 · ") : TEXT("")) + CombatUI::EnemyName(Enemy);
		TextHUD(Name, Head + FVector2D(0, -23), 13, bLocked ? CombatUI::Blue : CombatUI::White, true, bLocked);
		RectHUD(Head + FVector2D(-Width * 0.5f - 3, -3), FVector2D(Width + 6, 12), FLinearColor(0.01f, 0.02f, 0.03f, 0.85f));
		BarHUD(Head + FVector2D(-Width * 0.5f, 0), FVector2D(Width, 6), Enemy->GetHealth() / FMath::Max(1.0f, Enemy->GetMaxHealth()), Color);
		if (bWarning)
		{
			BarHUD(Head + FVector2D(-Width * 0.5f, 12), FVector2D(Width, 3), Enemy->GetAttackProgress(), CombatUI::Danger);
			TextHUD(Enemy->GetAttackWarning(), Head + FVector2D(0, 19), 12, CombatUI::Danger, true, true);
		}
		else if (Enemy->IsRecovering())
		{
			TextHUD(Enemy->IsInAirRecovery() ? TEXT("低飞 · 可近战") : TEXT("收招中"), Head + FVector2D(0, 12), 12, CombatUI::Green, true);
		}
		FVector2D Body;
		if (ProjectHUD(Enemy->GetActorLocation(), Body))
		{
			if (bLocked)
			{
				// Four open corners leave the model unobscured while making the selected target explicit.
				for (int32 SignX : { -1, 1 }) for (int32 SignY : { -1, 1 })
				{
					const FVector2D Corner = Body + FVector2D(SignX * 25, SignY * 29);
					StrokeHUD(Corner, Corner - FVector2D(SignX * 10, 0), CombatUI::Blue, 2);
					StrokeHUD(Corner, Corner - FVector2D(0, SignY * 10), CombatUI::Blue, 2);
				}
			}
			else if (bAutomatic) DiamondHUD(Head + FVector2D(0, -36), 4, FLinearColor(0.4f, 0.78f, 0.9f, 0.8f), 1.4f);
		}
	}
}

void ARogueliteHUD::DrawObjectiveGuidance(const ARoguelitePlayerCharacter* PawnCharacter, const ARogueliteGameMode* Mode)
{
	if (Mode->IsRunOver()) return;
	FVector Target;
	FString TargetName;
	if (const auto* Dungeon = Mode->GetDungeon())
	{
		const FRogueliteRoom* Room = CombatUI::FindRoom(Dungeon, Dungeon->GetCurrentRoomId());
		if (!Room || !Room->bRewardGranted) return;
		const ARogueliteChest* Chest = nullptr;
		for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It)
			if (It->CanInteract() && FVector::DistSquared2D(Room->Center, It->GetActorLocation()) < FMath::Square(150.0)) { Chest = *It; break; }
		if (!Chest) return;
		Target = Chest->GetActorLocation();
		TargetName = TEXT("宝箱");
	}
	else
	{
		if (Mode->IsBossActive() || Mode->GetKillCount() < Mode->GetKillGoal()) return;
		if (!ObjectiveAltar.IsValid()) for (TActorIterator<ARogueliteAltar> It(GetWorld()); It; ++It) { ObjectiveAltar = *It; break; }
		if (!ObjectiveAltar.IsValid()) return;
		Target = ObjectiveAltar->GetActorLocation();
		TargetName = TEXT("祭坛");
	}
	const float Meters = FVector::Dist2D(PawnCharacter->GetActorLocation(), Target) / 100.0f;
	FVector2D Marker;
	bool bProjected = ProjectHUD(Target + FVector(0, 0, 130), Marker);
	const FVector2D Center(LayoutSize.X * 0.5f, LayoutSize.Y * 0.5f);
	const bool bInFrame = bProjected && Marker.X > 90 && Marker.X < LayoutSize.X - 90 && Marker.Y > 150 && Marker.Y < LayoutSize.Y - 160;
	if (!bInFrame)
	{
		FVector2D Direction;
		if (bProjected) Direction = (Marker - Center).GetSafeNormal();
		else
		{
			const float Yaw = FMath::DegreesToRadians(FRotator::NormalizeAxis((Target - PawnCharacter->GetActorLocation()).Rotation().Yaw - PlayerOwner->GetControlRotation().Yaw));
			Direction = FVector2D(FMath::Sin(Yaw), -FMath::Cos(Yaw)).GetSafeNormal();
		}
		if (Direction.IsNearlyZero()) Direction = FVector2D(0, -1);
		const float Reach = FMath::Min((LayoutSize.X * 0.5f - 90) / FMath::Max(0.001, FMath::Abs(Direction.X)),
			(LayoutSize.Y * 0.5f - 165) / FMath::Max(0.001, FMath::Abs(Direction.Y)));
		Marker = Center + Direction * Reach;
		const FVector2D Perpendicular(-Direction.Y, Direction.X);
		StrokeHUD(Marker + Direction * 10, Marker - Direction * 6 + Perpendicular * 7, CombatUI::Gold, 2);
		StrokeHUD(Marker + Direction * 10, Marker - Direction * 6 - Perpendicular * 7, CombatUI::Gold, 2);
	}
	else DiamondHUD(Marker, 10, CombatUI::Gold, 2);
	TextHUD(FString::Printf(TEXT("%s  %.0f 米"), *TargetName, Meters), Marker + FVector2D(0, 17), 14, CombatUI::Gold, true, true);
}

void ARogueliteHUD::DrawRoomProgress(const ARogueliteGameMode* Mode)
{
	const ARogueliteDungeon* Dungeon = Mode->GetDungeon();
	if (!Dungeon) return;
	const FRogueliteRoom* Room = CombatUI::FindRoom(Dungeon, Dungeon->GetCurrentRoomId());
	const bool bFighting = Room && (Room->State == ERogueliteRoomState::Sealing || Room->State == ERogueliteRoomState::Combat);
	const FLinearColor Accent = bFighting ? CombatUI::Danger : Dungeon->IsBossUnlocked() ? CombatUI::Gold : CombatUI::Blue;
	PanelHUD(FVector2D(28, 26), FVector2D(330, 106), Accent);
	const TCHAR* RoomTitle = Room ? Dungeon->GetPlaceName(*Room) : TEXT("连接通道");
	TextHUD(FString::Printf(TEXT("第 %d / %d 层 · %s · %s"), Dungeon->GetFloorNumber(), Dungeon->GetTotalFloors(), *Dungeon->GetFloorName(), RoomTitle), FVector2D(44, 36), 12, CombatUI::Muted);
	FString Objective = Dungeon->IsBossUnlocked() ? TEXT("前往首领房") : TEXT("探索出口，清理主路战斗房");
	if (Room)
	{
		if (Room->State == ERogueliteRoomState::Sealing) Objective = FString::Printf(TEXT("房门封锁 · 第 %d / %d 波即将到来"), Room->WaveNumber, Room->WaveCount);
		else if (Room->State == ERogueliteRoomState::Combat)
			Objective = FString::Printf(TEXT("第 %d / %d 波 · 剩余 %d 名敌人"), Room->WaveNumber, Room->WaveCount, Dungeon->GetAliveEnemyCount(Room->Id) + Room->PendingEnemies);
		else if (Room->State == ERogueliteRoomState::Opening) Objective = TEXT("房间已清空 · 出口正在下降");
		else if (Room->Type == ERogueliteRoomType::Boss && Room->bRewardGranted) Objective = Dungeon->GetFloorNumber() == Dungeon->GetTotalFloors() ? TEXT("开启金箱，完成冒险") : TEXT("开启金箱，进入下一层");
		else if (Room->Type == ERogueliteRoomType::Combat && Room->State == ERogueliteRoomState::Cleared) Objective = Room->Neighbors.Num() >= 3 ? TEXT("出口已开 · 选主路或绕行") : TEXT("房间已清空 · 选择出口");
		else if (Room->Type == ERogueliteRoomType::Boss && !Dungeon->IsBossUnlocked()) Objective = TEXT("先清理三间主路战斗房");
		if (!Room->FailureReason.IsEmpty() && Room->State == ERogueliteRoomState::Unvisited)
			Objective = TEXT("遭遇暂未就绪 · 离开后重试");
	}
	TextHUD(Objective, FVector2D(44, 58), 17, CombatUI::White, false, true);
	TextHUD(FString::Printf(TEXT("主路清场  %d / 3   ·   Tab 查看地图"), Dungeon->GetClearedMainRooms()), FVector2D(44, 89), 12, CombatUI::Muted);
	BarHUD(FVector2D(44, 118), FVector2D(298, 3), Dungeon->GetClearedMainRooms() / 3.0f, CombatUI::Gold);

	// Announce only the director's confirmed one-time reward, never an inferred zero-enemy state.
	const int32 AnnouncementId = Room ? Dungeon->GetFloorNumber() * 100 + Room->Id : INDEX_NONE;
	if (Room && Room->Type == ERogueliteRoomType::Combat && Room->bRewardGranted && !AnnouncedClearedRooms.Contains(AnnouncementId))
	{
		AnnouncedClearedRooms.Add(AnnouncementId);
		RoomClearMessageUntil = GetWorld()->GetTimeSeconds() + 4.0f;
	}
	if (Room && Room->RewardChest.IsValid() && Room->RewardChest->CanInteract()
		&& GetWorld()->GetTimeSeconds() < RoomClearMessageUntil && !Mode->IsRunOver())
	{
		const FVector2D Banner(LayoutSize.X * .5f - 180, 178);
		PanelHUD(Banner, FVector2D(360, 66), CombatUI::Green);
		TextHUD(TEXT("房间已清空"), Banner + FVector2D(180, 9), 22, CombatUI::Green, true, true);
		const auto* OwnerPC=Cast<ARoguelitePlayerController>(PlayerOwner);
		const FString UseKey=OwnerPC ? OwnerPC->Binding(ESurveyAction::Interact) : TEXT("E");
		const FString Anchor=Dungeon->GetFloorNumber()==2 && Room->TemplateIndex==7 && !Room->bElite ? TEXT("桥外高堤") : TEXT("房间中央");
		TextHUD(Anchor+TEXT("出现宝箱 · 靠近按 ")+UseKey+TEXT(" 开启"), Banner + FVector2D(180, 41), 13, CombatUI::White, true);
	}

	static const bool bRoomDebug = FParse::Param(FCommandLine::Get(), TEXT("roomdebug"));
	if (bRoomDebug)
	{
		const FVector2D Origin(28, 151);
		PanelHUD(Origin, FVector2D(400, 103), CombatUI::Muted);
		TextHUD(FString::Printf(TEXT("RoomID %d  Active %d  State %d"), Dungeon->GetCurrentRoomId(), Dungeon->GetActiveRoomId(), Room ? static_cast<int32>(Room->State) : -1), Origin + FVector2D(12, 10), 12, CombatUI::White);
		TextHUD(FString::Printf(TEXT("Pending %d  Alive %d  Rewards %d  Fallback %d"), Room ? Room->PendingEnemies : 0, Room ? Dungeon->GetAliveEnemyCount(Room->Id) : 0, Room ? Room->RewardCount : 0, Dungeon->HasUsedFallback()), Origin + FVector2D(12, 35), 12, CombatUI::White);
		TextHUD(TEXT("Failure: ") + (Dungeon->GetLastFailure().IsEmpty() ? FString(TEXT("none")) : Dungeon->GetLastFailure().Left(45)), Origin + FVector2D(12, 62), 11, CombatUI::Danger);
	}
}

void ARogueliteHUD::DrawRoomMap(const ARogueliteGameMode* Mode) const
{
	const ARogueliteDungeon* Dungeon = Mode->GetDungeon();
	if (!Dungeon) return;
	// This is a live map: leave the health/dash strip and outer battlefield visible.
	const FVector2D Origin(LayoutSize.X * .5f - 470, LayoutSize.Y * .5f - 322);
	PanelHUD(Origin, FVector2D(940, 496), CombatUI::Blue);
	TextHUD(FString::Printf(TEXT("第 %d 层 · %s"), Dungeon->GetFloorNumber(), *Dungeon->GetFloorName()), Origin + FVector2D(32, 22), 28, CombatUI::White, false, true);
	TextHUD(FString::Printf(TEXT("主路清场  %d / 3"), Dungeon->GetClearedMainRooms()), Origin + FVector2D(812, 31), 16, CombatUI::Gold, true);
	TextHUD(TEXT("金色路标通往主路，青绿路标通往支线。走进新地点后会记下地名。"), Origin + FVector2D(32, 69), 15, CombatUI::Muted);
	StrokeHUD(Origin + FVector2D(32, 101), Origin + FVector2D(908, 101), CombatUI::Edge);

	TSet<int32> Visible;
	for (const FRogueliteRoom& Room : Dungeon->GetRooms())
	{
		if (!Room.bDiscovered) continue;
		Visible.Add(Room.Id);
		for (int32 Neighbor : Room.Neighbors) Visible.Add(Neighbor);
	}
	// Layout bounds use revealed nodes only: the unexplored graph is never leaked by the scale.
	int32 MinX = MAX_int32, MinY = MAX_int32, MaxX = MIN_int32, MaxY = MIN_int32;
	for (const FRogueliteRoom& Room : Dungeon->GetRooms()) if (Visible.Contains(Room.Id))
	{
		MinX = FMath::Min(MinX, Room.Grid.X); MaxX = FMath::Max(MaxX, Room.Grid.X);
		MinY = FMath::Min(MinY, Room.Grid.Y); MaxY = FMath::Max(MaxY, Room.Grid.Y);
	}
	if (!Visible.IsEmpty())
	{
		// Keep north fixed as exploration reveals branches so landmarks keep their bearing.
		const int32 HorizontalSpan = MaxY - MinY;
		const int32 VerticalSpan = MaxX - MinX;
		const float Step = FMath::Min(110.0f, FMath::Min(780.0f / FMath::Max(1, HorizontalSpan), 228.0f / FMath::Max(1, VerticalSpan)));
		const FVector2D MapCenter = Origin + FVector2D(470, 260);
		auto NodePosition = [&](const FRogueliteRoom& Room)
		{
			return MapCenter + FVector2D(Room.Grid.Y - (MinY + MaxY) * .5f, (MinX + MaxX) * .5f - Room.Grid.X) * Step;
		};
		TextHUD(TEXT("北 ↑"), Origin + FVector2D(853, 117), 12, CombatUI::Muted);
		for (const TObjectPtr<ARogueliteRoomDoor>& DoorRef : Dungeon->GetDoors())
		{
			const ARogueliteRoomDoor* Door = DoorRef.Get();
			if (!IsValid(Door) || !Visible.Contains(Door->RoomA) || !Visible.Contains(Door->RoomB)) continue;
			const FRogueliteRoom* A = CombatUI::FindRoom(Dungeon, Door->RoomA);
			const FRogueliteRoom* B = CombatUI::FindRoom(Dungeon, Door->RoomB);
			if (!A || !B || (!A->bDiscovered && !B->bDiscovered)) continue;
			const bool bClosed = Door->WantsSealed() || !Door->IsOpen();
			const bool bMainPath = A->bMainRoute && B->bMainRoute;
			const FLinearColor Color = bClosed ? CombatUI::Danger : bMainPath ? CombatUI::Gold : CombatUI::Green;
			const FVector2D Start = NodePosition(*A), End = NodePosition(*B);
			StrokeHUD(Start, End, Color, bClosed ? 3 : 2);
			const FVector2D Mid = (Start + End) * .5f;
			if (bClosed || bMainPath) RectHUD(Mid - FVector2D(4, 4), FVector2D(8, 8), Color);
			else DiamondHUD(Mid, 5, Color, 1.7f);
		}
		for (const FRogueliteRoom& Room : Dungeon->GetRooms())
		{
			if (!Visible.Contains(Room.Id)) continue;
			const FVector2D Node = NodePosition(Room);
			const bool bCurrent = Room.Id == Dungeon->GetCurrentRoomId();
			const bool bClear = Room.State == ERogueliteRoomState::Cleared;
			const bool bCombat = Room.State == ERogueliteRoomState::Sealing || Room.State == ERogueliteRoomState::Combat;
			const FLinearColor Color = bCurrent ? CombatUI::Blue : !Room.bDiscovered ? CombatUI::Muted : bCombat ? CombatUI::Danger : bClear ? CombatUI::Green : CombatUI::Gold;
			const FVector2D Dimensions = Room.bDiscovered ? Room.HalfExtent : FVector2D(1900,1900);
			const FVector2D Half(FMath::Min(35 * Dimensions.Y / 1900, Step * .44), FMath::Min(24 * Dimensions.X / 1900, Step * .40));
			RectHUD(Node - Half - FVector2D(2, 2), Half * 2 + FVector2D(4, 4), Color);
			RectHUD(Node - Half, Half * 2, CombatUI::Track);
			const TCHAR* Name = Room.bDiscovered ? Dungeon->GetPlaceName(Room) : TEXT("?");
			TextHUD(Name, Node + FVector2D(0, Room.bDiscovered ? -16 : -14), Room.bDiscovered ? 11 : 21, Color, true, true);
			if (Room.bDiscovered)
				TextHUD(bCurrent ? TEXT("当前位置") : bCombat ? TEXT("封锁中") : Room.State == ERogueliteRoomState::Opening ? TEXT("开门中") : bClear ? (Room.Type == ERogueliteRoomType::Combat ? TEXT("已清空") : TEXT("已探索")) : TEXT("待挑战"), Node + FVector2D(0, 4), 10, bCurrent ? CombatUI::Blue : CombatUI::Muted, true);
			if (bCurrent)
			{
				DiamondHUD(Node + FVector2D(Half.X, -Half.Y), 5, CombatUI::Blue, 2);
			}
		}
	}
	StrokeHUD(Origin + FVector2D(32, 407), Origin + FVector2D(908, 407), CombatUI::Edge);
	TextHUD(TEXT("蓝框  当前位置"), Origin + FVector2D(40, 423), 13, CombatUI::Blue);
	TextHUD(TEXT("绿框  已清空 / 已探索"), Origin + FVector2D(234, 423), 13, CombatUI::Green);
	TextHUD(TEXT("?  未探索"), Origin + FVector2D(488, 423), 13, CombatUI::Muted);
	TextHUD(TEXT("红色出口  暂时封锁"), Origin + FVector2D(672, 423), 13, CombatUI::Danger);
	TextHUD(TEXT("Tab 关闭地图 · 战斗仍在继续，请留意敌人"), Origin + FVector2D(470, 461), 15, CombatUI::Gold, true);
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
	TextHUD(TEXT("R  重新开始"), Origin + FVector2D(180, 245), 19, CombatUI::Blue, true, true);
	TextHUD(TEXT("Esc  打开菜单"), Origin + FVector2D(420, 245), 19, CombatUI::White, true);
}

void ARogueliteHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || !PlayerOwner || Canvas->SizeX <= 0 || Canvas->SizeY <= 0) return;
	const ARoguelitePlayerController* PC = Cast<ARoguelitePlayerController>(PlayerOwner);
	if (PC && PC->GetMenuScreen() != ERogueliteMenuScreen::None) return;
	const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const ARoguelitePlayerCharacter* PawnCharacter = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Mode || !PawnCharacter || (!Mode->IsRunStarted() && !Mode->IsInCamp())) return;
	UIScale = FMath::Max(0.5f, FMath::Min(Canvas->SizeX / 1280.0f, Canvas->SizeY / 720.0f));
	LayoutSize = FVector2D(Canvas->SizeX, Canvas->SizeY) / UIScale;
	const float Now = GetWorld()->GetTimeSeconds();
	const bool bSword = PawnCharacter->GetRole() == ERogueliteRole::Swordfighter;
	const bool bDungeon = Mode->IsDungeonMode();
	const bool bManualAim = bDungeon && PawnCharacter->IsManualAiming();
	const float HealthFraction = PawnCharacter->GetHealth() / FMath::Max(1.0f, PawnCharacter->GetMaxHealth());

	DrawEnemyIndicators(PawnCharacter);
	if (!Mode->IsInCamp()) DrawObjectiveGuidance(PawnCharacter, Mode);
	else
	{
		const auto* J=RogueJourney::Get(this);
		const FString Shortcut=PC ? PC->Binding(ESurveyAction::Map) : TEXT("Tab");
		PanelHUD({26,24},{272,74},CombatUI::Gold);
		TextHUD(TEXT("回响营地"),{42,31},21,CombatUI::White,false,true);
		TextHUD(Shortcut+TEXT("  任务台   /   勘测点  ")+FString::FromInt(J?J->Profile.Points:0),{43,65},14,CombatUI::Gold);
		static const TCHAR* Signs[]={TEXT("剑士"),TEXT("枪手"),TEXT("出发"),TEXT("任务台"),TEXT("工坊"),TEXT("档案馆"),TEXT("观景台")};
		TArray<FVector2D> Placed;
		for (TActorIterator<ARogueliteCampStation> It(GetWorld()); It; ++It)
		{
			const int32 Id=It->GetKind();
			const double Range=FVector::Dist2D(PawnCharacter->GetActorLocation(),It->GetActorLocation());
			FVector2D Point;
			if (Id<0 || Id>=7 || Range>1980 || !ProjectHUD(It->GetActorLocation()+FVector(0,0,Id==2?172:Id>=3?220:154),Point)) continue;
			if (Point.X<56 || Point.X>LayoutSize.X-56 || Point.Y<70 || Point.Y>LayoutSize.Y*.72 ||
				(Point.X<338 && Point.Y<138) || (Point.Y>LayoutSize.Y-205 && Point.X<385)) continue;
			if (Placed.ContainsByPredicate([Point](FVector2D Other)
				{ return FMath::Abs(Point.X-Other.X)<102 && FMath::Abs(Point.Y-Other.Y)<43; })) continue;
			Placed.Add(Point);
			const bool bNear=Range<275;
			const auto& Accent=Id==2 ? CombatUI::Gold : Id==0 || Id==3 ? CombatUI::Green : CombatUI::Blue;
			const double Width=Id<3 || Id==4 ? 64 : 86;
			RectHUD(Point-FVector2D(Width*.5,5),{Width,32},bNear ? Accent : CombatUI::Ink);
			TextHUD(Signs[Id],Point,15,bNear?CombatUI::Ink:CombatUI::White,true,true);
			StrokeHUD(Point+FVector2D(-5,31),Point+FVector2D(0,35),Accent,2);
			StrokeHUD(Point+FVector2D(0,35),Point+FVector2D(5,31),Accent,2);
		}
	}
	if (Mode->UsesJourneyFlow()) if (const auto* Journey = RogueJourney::Get(this))
	{
		const FString Hint = Journey->GetHint(*PawnCharacter, *Mode);
		if (!Hint.IsEmpty()) TextHUD(Hint, FVector2D(LayoutSize.X*.5f, Mode->IsInCamp() ? 176 : 270), 16, CombatUI::Gold, true);
	}

	// A small center reticle leaves most of the arena clear.
	const FVector2D Center = LayoutSize * 0.5f;
	if (!bSword)
	{
		const FLinearColor Reticle = bManualAim ? CombatUI::Gold : FLinearColor(0.85f, 0.94f, 1, 0.40f);
		StrokeHUD(Center + FVector2D(-8, 0), Center + FVector2D(-4, 0), Reticle);
		StrokeHUD(Center + FVector2D(4, 0), Center + FVector2D(8, 0), Reticle);
		StrokeHUD(Center + FVector2D(0, -8), Center + FVector2D(0, -4), Reticle);
		StrokeHUD(Center + FVector2D(0, 4), Center + FVector2D(0, 8), Reticle);
		if (bManualAim) RingHUD(Center, 13, 1, CombatUI::Gold, 1);
		if (bDungeon && (bManualAim || PawnCharacter->GetCombatTarget()))
			TextHUD(bManualAim ? TEXT("手动瞄准") : TEXT("辅助朝向 · 左键攻击"), Center + FVector2D(0, 23), 11, bManualAim ? CombatUI::Gold : CombatUI::Muted, true);
	}

	if (bDungeon && !Mode->IsInCamp()) DrawRoomProgress(Mode);
	else if (!bDungeon)
	{
		PanelHUD(FVector2D(28, 26), FVector2D(298, 88), Mode->GetKillCount() >= Mode->GetKillGoal() ? CombatUI::Gold : CombatUI::Blue);
		TextHUD(Mode->IsCombatTrial() ? TEXT("铜环试炼 · 旧版调试") : TEXT("遗迹探索 · 旧版调试"), FVector2D(44, 36), 12, CombatUI::Muted);
		const FString Objective = Mode->IsBossActive() ? TEXT("击败高台守卫") : Mode->GetKillCount() >= Mode->GetKillGoal() ? TEXT("前往祭坛，唤醒守卫") : FString::Printf(TEXT("击败敌人  %02d / %d"), Mode->GetKillCount(), Mode->GetKillGoal());
		TextHUD(Objective, FVector2D(44, 57), 19, CombatUI::White, false, true);
		BarHUD(FVector2D(44, 94), FVector2D(266, 4), static_cast<float>(Mode->GetKillCount()) / FMath::Max(1, Mode->GetKillGoal()), CombatUI::Gold);
	}
	TextHUD(Mode->GetRunClock(), FVector2D(LayoutSize.X - 74, 30), 25, CombatUI::White, true, true);
	const bool bSurge = !bDungeon && Mode->GetRunTime() >= Mode->GetSurgeTime();
	TextHUD(bSurge ? TEXT("敌群已强化") : TEXT("冒险用时"), FVector2D(LayoutSize.X - 74, 67), 12, bSurge ? CombatUI::Danger : CombatUI::Muted, true);

	if (ARogueliteEnemy* Boss = Mode->GetBoss(); Boss && Boss->IsAlive())
	{
		const float Left = LayoutSize.X * 0.5f - 220;
		TextHUD(Boss->GetEnemyLabel(), FVector2D(LayoutSize.X * 0.5f, 24), 20, CombatUI::White, true, true);
		RectHUD(FVector2D(Left - 5, 59), FVector2D(450, 19), CombatUI::Ink);
		BarHUD(FVector2D(Left, 64), FVector2D(440, 9), Boss->GetHealth() / FMath::Max(1.0f, Boss->GetMaxHealth()), FLinearColor(0.76f, 0.34f, 0.92f));
		TextHUD(FString::Printf(TEXT("%.0f / %.0f"), Boss->GetHealth(), Boss->GetMaxHealth()), FVector2D(LayoutSize.X * 0.5f, 82), 13, CombatUI::Muted, true);
		if (Boss->IsTelegraphing()) TextHUD(Boss->GetAttackWarning(), FVector2D(LayoutSize.X * 0.5f, 108), 17, CombatUI::Danger, true, true);
		else if (Boss->IsRecovering()) TextHUD(TEXT("守卫收招中 · 趁机进攻"), FVector2D(LayoutSize.X * 0.5f, 108), 15, CombatUI::Green, true);
	}

	const FVector2D Vitals(28, LayoutSize.Y - 181);
	const float HitAge = Now - PawnCharacter->GetRecentDamageTime();
	const bool bJustHit = HitAge >= 0 && HitAge < .4f;
	PanelHUD(Vitals, FVector2D(330, 157), bJustHit ? CombatUI::Danger : CombatUI::Blue);
	TextHUD(FString::Printf(TEXT("%s  ·  等级 %d"), PawnCharacter->GetWeaponName(), PawnCharacter->GetLevel()), Vitals + FVector2D(15, 8), 19, CombatUI::White, false, true);
	TextHUD(FString::Printf(TEXT("金币 %d"), PawnCharacter->GetGold()), Vitals + FVector2D(256, 12), 13, CombatUI::Gold);
	auto Resource = [&](const TCHAR* Name, float Current, float Maximum, float Y, FLinearColor Color)
	{
		TextHUD(Name, Vitals + FVector2D(15, Y), 13, Color, false, true);
		BarHUD(Vitals + FVector2D(58, Y + 6), FVector2D(158, 9), Current / FMath::Max(1.f, Maximum), Color);
		TextHUD(FString::Printf(TEXT("%s / %s"), *RogueJourney::ResourceText(Current), *RogueJourney::ResourceText(Maximum)), Vitals + FVector2D(230, Y), 12, CombatUI::White);
	};
	Resource(TEXT("生命"), PawnCharacter->GetHealth(), PawnCharacter->GetMaxHealth(), 41, HealthFraction < .25f ? CombatUI::Danger : CombatUI::Green);
	Resource(TEXT("护盾"), PawnCharacter->GetShield(), PawnCharacter->GetMaxShield(), 67, CombatUI::Blue);
	Resource(TEXT("体力"), PawnCharacter->GetStamina(), PawnCharacter->GetMaxStamina(), 93, CombatUI::Gold);
	TextHUD(FString::Printf(TEXT("经验 %d / %d"), PawnCharacter->GetExperience(), PawnCharacter->GetNextLevelExperience()), Vitals + FVector2D(15, 124), 12, CombatUI::Muted);
	BarHUD(Vitals + FVector2D(126, 132), FVector2D(184, 4), float(PawnCharacter->GetExperience()) / FMath::Max(1, PawnCharacter->GetNextLevelExperience()), CombatUI::Gold);
	if (!bSword)
	{
		const FString Ammo = PawnCharacter->IsReloading() ? TEXT("换弹中…") : FString::Printf(TEXT("%d / %d   ·   R 换弹"), PawnCharacter->GetMagazineAmmo(), PawnCharacter->GetMagazineCapacity());
		TextHUD(Ammo, FVector2D(LayoutSize.X * .5f, LayoutSize.Y - 55), 18, PawnCharacter->IsReloading() ? CombatUI::Gold : CombatUI::White, true, true);
	}
	const FString Feedback = PawnCharacter->GetRouteFeedback();
	if (!Feedback.IsEmpty())
	{
		const bool AtAmmo = PawnCharacter->GetRoute() == ERogueRoute::Precision;
		TextHUD(Feedback, AtAmmo ? FVector2D(LayoutSize.X * .5f, LayoutSize.Y - 82) : Vitals - FVector2D(0, 30),
			15, CombatUI::Gold, AtAmmo, true);
	}
	const FString Prompt = PawnCharacter->GetNearbyPrompt();
	if (!Prompt.IsEmpty())
	{
		TArray<FString> Lines;
		Prompt.ParseIntoArrayLines(Lines);
		const float Width = Lines.Num() > 1 ? 710.f : 500.f;
		const float Height = 19.f + 25.f * Lines.Num();
		const FVector2D BoxOrigin((LayoutSize.X - Width) * .5f, LayoutSize.Y - 190.f - Height);
		PanelHUD(BoxOrigin, FVector2D(Width, Height), CombatUI::Gold);
		for (int32 I = 0; I < Lines.Num(); ++I)
		{
			const bool Selected = Lines[I].StartsWith(TEXT("▶"));
			TextHUD(Lines[I], BoxOrigin + FVector2D(19, 8 + 25 * I), I == 0 ? 18 : 15,
				Selected || !I ? CombatUI::Gold : CombatUI::White, false, Selected || !I);
		}
	}
	const FString Status = CombatUI::LocalizedStatus(PawnCharacter->GetStatusMessage());
	if (!Status.IsEmpty()) TextHUD(Status, FVector2D(LayoutSize.X * 0.5f, 142), 16, CombatUI::Green, true);
	if (bDungeon)
	{
		const float Left = LayoutSize.X - 325;
		if (!Mode->UsesJourneyFlow() && Mode->GetRunTime() < 30)
		{
			TextHUD(TEXT("WASD 移动 · 鼠标 转动镜头"), FVector2D(Left, LayoutSize.Y - 138), 13, CombatUI::Muted);
			const TCHAR* WeaponHint = bSword ? TEXT("左键 挥击 · 自动朝向附近敌人") : PawnCharacter->GetWeaponIndex() == 3 ? TEXT("左键 单发 · 右键 集中瞄准 · R 换弹") : TEXT("按住左键 连射 · 右键 集中瞄准 · R 换弹");
			if (PawnCharacter->GetWeaponIndex() == 1) WeaponHint = TEXT("左键 点刺 · 按住左键连续刺击");
			TextHUD(WeaponHint, FVector2D(Left, LayoutSize.Y - 113), 13, CombatUI::White);
			TextHUD(TEXT("Space 跳跃 · Shift 闪避 · E 交互"), FVector2D(Left, LayoutSize.Y - 88), 13, CombatUI::Muted);
		}
		TextHUD(Mode->IsInCamp() ? TEXT("E 使用台座或石门 · Esc 暂停") : TEXT("Q 切换武器 · Tab 房间地图 · Esc 暂停"), FVector2D(Left, LayoutSize.Y - 57), 13, CombatUI::Muted);
	}
	else if (Mode->GetRunTime() < 15)
	{
		TextHUD(TEXT("WASD 移动  ·  鼠标 转动镜头"), FVector2D(LayoutSize.X - 295, LayoutSize.Y - 107), 13, CombatUI::Muted);
		TextHUD(TEXT("Space 跳跃  ·  Shift 闪避"), FVector2D(LayoutSize.X - 295, LayoutSize.Y - 82), 13, CombatUI::Muted);
		TextHUD(bSword ? TEXT("左键 挥击 · Esc 暂停") : TEXT("右键 瞄准 · Esc 暂停"), FVector2D(LayoutSize.X - 295, LayoutSize.Y - 57), 13, CombatUI::Muted);
	}
	if (bJustHit && !Mode->IsRunOver())
	{
		const float Alpha = (1 - HitAge / 0.4f) * 0.20f;
		RectHUD(FVector2D::ZeroVector, FVector2D(6, LayoutSize.Y), FLinearColor(1, 0.12f, 0.05f, Alpha));
		RectHUD(FVector2D(LayoutSize.X - 6, 0), FVector2D(6, LayoutSize.Y), FLinearColor(1, 0.12f, 0.05f, Alpha));
	}
	if (bDungeon && !Mode->IsInCamp() && PC && PC->IsRoomMapVisible() && !PawnCharacter->HasPendingUpgrade() && !Mode->IsRunOver()) DrawRoomMap(Mode);
	if (Mode->IsRunOver()) DrawResultPanel(PawnCharacter, Mode);
}
