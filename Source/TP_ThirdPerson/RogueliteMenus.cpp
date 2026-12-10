#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TOptional<ERogueliteRole> PendingRestartRole;
	const FLinearColor Accent(0.20f, 0.75f, 0.95f);
	const FLinearColor Muted(0.64f, 0.72f, 0.82f);

	bool IsLegacyVerification()
	{
		for (const TCHAR* Flag : { TEXT("mvpverify"), TEXT("navverify"), TEXT("combatverify"), TEXT("fullverify"), TEXT("routeverify"), TEXT("loadverify"), TEXT("feelverify") })
		{
			if (FParse::Param(FCommandLine::Get(), Flag)) return true;
		}
		return false;
	}

	class SRogueliteMenu : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SRogueliteMenu) {} SLATE_ARGUMENT(TWeakObjectPtr<ARoguelitePlayerController>, Controller) SLATE_END_ARGS()
		void Construct(const FArguments& Args)
		{
			Controller = Args._Controller;
			TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);
			ARoguelitePlayerController* PC = Controller.Get();
			if (!PC) return;
			const ERogueliteMenuScreen Screen = PC->GetMenuScreen();
			Content->AddSlot().AutoHeight().Padding(0, 0, 0, 8)
			[ Label(TEXT("CUBE SURVIVORS"), 16, Accent) ];
			Content->AddSlot().AutoHeight().Padding(0, 0, 0, 12)
			[ Label(Screen == ERogueliteMenuScreen::Main ? TEXT("方块幸存者") : Screen == ERogueliteMenuScreen::Pause ? TEXT("游戏已暂停") : Screen == ERogueliteMenuScreen::RegionComplete ? TEXT("石门遗迹已完成") : Screen == ERogueliteMenuScreen::Result ? TEXT("冒险结算") : TEXT("设置"), 36) ];
			Content->AddSlot().AutoHeight().Padding(0, 0, 0, 22)[SNew(SSeparator)];
			if (Screen == ERogueliteMenuScreen::Main)
			{
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 12)[Label(TEXT("从回响营地出发，探索三片地区"), 17, Muted)];
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 16)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).Padding(0, 0, 6, 0)[RoleButton(ERogueliteRole::Swordfighter, TEXT("剑士  [1]"))]
					+ SHorizontalBox::Slot().FillWidth(1).Padding(6, 0, 0, 0)[RoleButton(ERogueliteRole::Gunner, TEXT("枪手  [2]"))]
				];
				AddButton(Content, TEXT("进入回响营地"), [](ARoguelitePlayerController* Target) { Target->BeginAdventure(); }, true);
				Content->AddSlot().AutoHeight().Padding(0, 5, 0, 12)[Label(TEXT("左键攻击 · 枪手右键瞄准 · Tab 地图"), 15, Muted)];
				AddButton(Content, TEXT("设置"), [](ARoguelitePlayerController* Target) { Target->ShowSettings(); });
				AddButton(Content, TEXT("退出游戏"), [](ARoguelitePlayerController* Target) { Target->QuitGame(); });
			}
			else if (Screen == ERogueliteMenuScreen::Pause)
			{
				const ARogueliteGameMode* Mode = PC->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
				if (const auto* Hero = Cast<ARoguelitePlayerCharacter>(PC->GetPawn()))
					Content->AddSlot().AutoHeight().Padding(0, 0, 0, 10)[Label(*Hero->GetWeaponReadout(), 15, Muted)];
				if (Mode && !Mode->IsRunOver()) AddButton(Content, TEXT("继续游戏"), [](ARoguelitePlayerController* Target) { Target->ResumeGame(); }, true);
				else AddButton(Content, TEXT("重新开始"), [](ARoguelitePlayerController* Target) { Target->RestartGame(); }, true);
				AddButton(Content, TEXT("设置"), [](ARoguelitePlayerController* Target) { Target->ShowSettings(); });
				if (Mode && Mode->UsesJourneyFlow() && !Mode->IsInCamp()) AddButton(Content, TEXT("结束本局并返回营地"), [](ARoguelitePlayerController* Target) { Target->ReturnToCamp(); });
				AddButton(Content, TEXT("返回主菜单"), [](ARoguelitePlayerController* Target) { Target->ShowMainMenu(); });
				Content->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Label(TEXT("返回主菜单会结束当前对局"), 15, Muted)];
			}
			else if (Screen == ERogueliteMenuScreen::RegionComplete || Screen == ERogueliteMenuScreen::Result)
            {
                const auto* Mode = PC->GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
                const auto* Hero = Cast<ARoguelitePlayerCharacter>(PC->GetPawn());
                const bool Region = Screen == ERogueliteMenuScreen::RegionComplete;
                if (Mode && Hero)
                {
                    Content->AddSlot().AutoHeight().Padding(0,0,0,12)[Label(Region ? TEXT("首位守卫已击败 · 精通已获得") : Mode->DidWin() ? TEXT("三地区冒险完成") : TEXT("本次冒险结束"), 21, Accent)];
                    const FString Stats = FString::Printf(TEXT("%s · %s · 击败 %d 名敌人\n等级 %d · 到达第 %d 地区"), *Hero->GetRoleLabel(), *Mode->GetRunClock(), Mode->GetKillCount(), Hero->GetLevel(), Mode->GetDungeon() ? Mode->GetDungeon()->GetFloorNumber() : 1);
                    Content->AddSlot().AutoHeight().Padding(0,0,0,14)[Label(*Stats,17,Muted)];
                    Content->AddSlot().AutoHeight().Padding(0,0,0,14)[Label(*Hero->GetRouteReadout(),16)];
                    if (Region) Content->AddSlot().AutoHeight().Padding(0,0,0,14)[Label(Hero->GetRole() == ERogueliteRole::Swordfighter ? TEXT("精通：长刃三击剑气，小刀六刺回体") : TEXT("精通：每五发子弹弹射一次"),16,Accent)];
                    if (!Region && !Mode->DidWin()) Content->AddSlot().AutoHeight().Padding(0,0,0,14)[Label(TEXT("回营地练习闪避，或换一种路线再挑战。"),16,Muted)];
                }
                if (Region) AddButton(Content,TEXT("继续探索潮汐回廊"),[](ARoguelitePlayerController* Target){ Target->ContinueAdventure(); },true);
                AddButton(Content,TEXT("返回营地"),[](ARoguelitePlayerController* Target){ Target->ReturnToCamp(); },!Region);
                Content->AddSlot().AutoHeight().Padding(0,10,0,0)[Label(TEXT("返回营地会结束本局，保留已完成的教学。"),14,Muted)];
            }
            else
            {
                const TWeakObjectPtr<ARoguelitePlayerController> Weak = Controller;
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 10)
				[
					SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 19)).ColorAndOpacity(FLinearColor::White)
					.Text_Lambda([Weak] { return FText::FromString(FString::Printf(TEXT("鼠标灵敏度  %.2f ×"), Weak.IsValid() ? Weak->GetMouseSensitivity() : 1.0f)); })
				];
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 20)
				[
					SNew(SSlider).MinValue(0.25f).MaxValue(2.5f).StepSize(0.05f)
					.Value_Lambda([Weak] { return Weak.IsValid() ? Weak->GetMouseSensitivity() : 1.0f; })
					.OnValueChanged_Lambda([Weak](float Value) { if (Weak.IsValid()) Weak->SetMouseSensitivity(Value); })
				];
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 20)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([Weak] { return Weak.IsValid() && Weak->IsInvertLookY() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([Weak](ECheckBoxState Value) { if (Weak.IsValid()) Weak->SetInvertLookY(Value == ECheckBoxState::Checked); })
					[ Label(TEXT("反转垂直视角"), 19) ]
				];
				Content->AddSlot().AutoHeight().Padding(0, 0, 0, 20)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([Weak] { return Weak.IsValid() && Weak->IsFullscreen() ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([Weak](ECheckBoxState Value) { if (Weak.IsValid()) Weak->SetFullscreen(Value == ECheckBoxState::Checked); })
					[ Label(TEXT("无边框全屏"), 19) ]
				];
				AddButton(Content, TEXT("恢复默认控制设置"), [](ARoguelitePlayerController* Target) { Target->SetMouseSensitivity(1); Target->SetInvertLookY(false); });
				AddButton(Content, TEXT("返回"), [](ARoguelitePlayerController* Target) { Target->BackFromSettings(); }, true);
				Content->AddSlot().AutoHeight().Padding(0, 14, 0, 0)[Label(TEXT("修改立即生效，并自动保存"), 15, Muted)];
			}
			Content->AddSlot().AutoHeight().Padding(0, 24, 0, 0)
			[ Label(Screen == ERogueliteMenuScreen::Main ? TEXT("Enter 进入营地 · Tab 选择 · 鼠标点击") : Screen == ERogueliteMenuScreen::RegionComplete || Screen == ERogueliteMenuScreen::Result ? TEXT("Tab 选择 · Enter 确认 · 鼠标点击") : TEXT("Esc 返回 · Tab 选择 · 鼠标点击"), 14, Muted) ];
			ChildSlot
			[
				SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(0.012f, 0.022f, 0.038f, 0.97f)).Padding(24).HAlign(HAlign_Center).VAlign(VAlign_Center)
				[
					SNew(SBox).WidthOverride(480)
					[
						SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
						.BorderBackgroundColor(FLinearColor(0.035f, 0.055f, 0.085f, 1)).Padding(32)
						[ Content ]
					]
				]
			];
		}
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override
		{
			if (ARoguelitePlayerController* PC = Controller.Get())
			{
				if (Event.GetKey() == EKeys::Escape)
				{
					if (PC->GetMenuScreen() == ERogueliteMenuScreen::Settings) PC->BackFromSettings();
					else if (PC->GetMenuScreen() == ERogueliteMenuScreen::Pause) PC->ResumeGame();
					return FReply::Handled();
				}
				if (PC->GetMenuScreen() == ERogueliteMenuScreen::Main)
				{
					if (Event.GetKey() == EKeys::One || Event.GetKey() == EKeys::Two) { PC->SelectMenuRole(Event.GetKey() == EKeys::One ? ERogueliteRole::Swordfighter : ERogueliteRole::Gunner); return FReply::Handled(); }
					if (Event.GetKey() == EKeys::Enter) { PC->BeginAdventure(); return FReply::Handled(); }
				}
			}
			return SCompoundWidget::OnKeyDown(Geometry, Event);
		}
	private:
		TWeakObjectPtr<ARoguelitePlayerController> Controller;
		static TSharedRef<SWidget> Label(const TCHAR* Text, int32 Size, FLinearColor Color = FLinearColor::White)
		{
			return SNew(STextBlock).Text(FText::FromString(Text)).Font(FCoreStyle::GetDefaultFontStyle("Regular", Size)).ColorAndOpacity(Color).AutoWrapText(true);
		}
		TSharedRef<SWidget> RoleButton(ERogueliteRole Role, const TCHAR* Text)
		{
			const TWeakObjectPtr<ARoguelitePlayerController> Weak = Controller;
			return SNew(SButton).ContentPadding(FMargin(12, 13)).HAlign(HAlign_Center)
				.ButtonColorAndOpacity_Lambda([Weak, Role] { return Weak.IsValid() && Weak->GetSelectedMenuRole() == Role ? Accent : FLinearColor(0.14f, 0.19f, 0.26f); })
				.OnClicked_Lambda([Weak, Role] { if (Weak.IsValid()) Weak->SelectMenuRole(Role); return FReply::Handled(); })
				[Label(Text, 19)];
		}
		void AddButton(TSharedRef<SVerticalBox> Content, const TCHAR* Text, TFunction<void(ARoguelitePlayerController*)> Action, bool Primary = false)
		{
			const TWeakObjectPtr<ARoguelitePlayerController> Weak = Controller;
			Content->AddSlot().AutoHeight().Padding(0, 5)
			[
				SNew(SButton).ContentPadding(FMargin(18, 13)).HAlign(HAlign_Center)
				.ButtonColorAndOpacity(Primary ? FLinearColor(0.08f, 0.40f, 0.60f) : FLinearColor(0.14f, 0.19f, 0.26f))
				.OnClicked_Lambda([Weak, Action] { if (Weak.IsValid()) Action(Weak.Get()); return FReply::Handled(); })
				[Label(Text, 21)]
			];
		}
	};
}

void ARoguelitePlayerController::InitializeMenuFlow()
{
	LoadControlSettings();
	if (auto* Journey = RogueJourney::Get(this); Journey && Journey->bEnterCampOnLoad)
	{
		Journey->bEnterCampOnLoad = false;
		SelectedMenuRole = Journey->CampRole;
		BeginAdventure();
		return;
	}
	if (PendingRestartRole.IsSet())
	{
		const ERogueliteRole RestartRole = PendingRestartRole.GetValue(); PendingRestartRole.Reset(); StartGame(RestartRole);
	}
	else if (IsLegacyVerification() || (GetWorld()->GetAuthGameMode<ARogueliteGameMode>() && GetWorld()->GetAuthGameMode<ARogueliteGameMode>()->IsCombatTrial())) StartGame(ERogueliteRole::Swordfighter);
	else ShowMainMenu();
}

void ARoguelitePlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->ResetCombatInput();
	RemoveMenuWidget();
	Super::EndPlay(EndPlayReason);
}

bool ARoguelitePlayerController::IsGameplayInputAllowed() const
{
	const ARogueliteGameMode* Mode = GetWorld() ? GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
	return MenuScreen == ERogueliteMenuScreen::None && Mode && (Mode->IsRunStarted() || Mode->IsInCamp()) && !Mode->IsRunOver() && !IsPaused();
}

void ARoguelitePlayerController::SetMenuScreen(ERogueliteMenuScreen Screen)
{
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->ResetCombatInput();
	bRoomMapVisible = false;
	MenuScreen = Screen;
	if (PlayerInput) PlayerInput->FlushPressedKeys();
	bShowMouseCursor = Screen != ERogueliteMenuScreen::None;
	if (Screen == ERogueliteMenuScreen::None)
	{
		RemoveMenuWidget();
		FInputModeGameOnly Mode; Mode.SetConsumeCaptureMouseDown(false); SetInputMode(Mode);
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
	else
	{
		SetPause(true);
		RefreshMenuWidget();
	}
	UE_LOG(LogTemp, Display, TEXT("MVP_MENU screen=%d paused=%d"), static_cast<int32>(Screen), IsPaused());
}

void ARoguelitePlayerController::RefreshMenuWidget()
{
	RemoveMenuWidget();
	if (!IsLocalController() || !GEngine || !GEngine->GameViewport || !FSlateApplication::IsInitialized()) return;
	MenuWidget = SNew(SRogueliteMenu).Controller(this);
	GEngine->GameViewport->AddViewportWidgetContent(MenuWidget.ToSharedRef(), 100);
	FInputModeUIOnly Mode; Mode.SetWidgetToFocus(MenuWidget); Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock); SetInputMode(Mode);
	FSlateApplication::Get().SetKeyboardFocus(MenuWidget, EFocusCause::SetDirectly);
}

void ARoguelitePlayerController::RemoveMenuWidget()
{
	if (MenuWidget.IsValid() && GEngine && GEngine->GameViewport) GEngine->GameViewport->RemoveViewportWidgetContent(MenuWidget.ToSharedRef());
	MenuWidget.Reset();
}

void ARoguelitePlayerController::SelectMenuRole(ERogueliteRole NewRole) { SelectedMenuRole = NewRole; }

void ARoguelitePlayerController::StartGame(ERogueliteRole ChosenRole)
{
	if (ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>())
	{
		if (Mode->IsRunStarted()) return;
		SelectedMenuRole = ChosenRole;
		SetPause(false);
		SetMenuScreen(ERogueliteMenuScreen::None);
		Mode->StartRun(ChosenRole);
	}
}

void ARoguelitePlayerController::ShowMainMenu()
{
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->ResetCombatInput();
	PendingRestartRole.Reset();
	if (ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); Mode && (Mode->IsRunStarted() || Mode->IsInCamp()))
	{
		if (auto* Hero = GetRoguelitePawn()) Hero->SetRunActive(false);
		MenuScreen = ERogueliteMenuScreen::Main;
		RemoveMenuWidget(); SetPause(false);
		UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")), true, TEXT("trial=0"));
		return;
	}
	SetMenuScreen(ERogueliteMenuScreen::Main);
}

void ARoguelitePlayerController::ShowPauseMenu()
{
	if (const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); Mode && (Mode->IsRunStarted() || Mode->IsInCamp())) SetMenuScreen(ERogueliteMenuScreen::Pause);
}

void ARoguelitePlayerController::ShowSettings()
{
	if (MenuScreen != ERogueliteMenuScreen::Main && MenuScreen != ERogueliteMenuScreen::Pause) return;
	SettingsReturnMenu = MenuScreen;
	SetMenuScreen(ERogueliteMenuScreen::Settings);
}

void ARoguelitePlayerController::BackFromSettings()
{
	if (MenuScreen == ERogueliteMenuScreen::Settings) SetMenuScreen(SettingsReturnMenu);
}

void ARoguelitePlayerController::ResumeGame()
{
	const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!Mode || (!Mode->IsRunStarted() && !Mode->IsInCamp()) || Mode->IsRunOver()) return;
	SetMenuScreen(ERogueliteMenuScreen::None);
	const ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn();
	SetPause(PawnCharacter && PawnCharacter->HasPendingUpgrade());
}

void ARoguelitePlayerController::RestartGame()
{
	if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->ResetCombatInput();
	PendingRestartRole = GetRoguelitePawn() ? GetRoguelitePawn()->GetRole() : ERogueliteRole::Swordfighter;
	const ARogueliteGameMode* ActiveMode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	const FString RestartOptions = ActiveMode && ActiveMode->IsCombatTrial() ? TEXT("trial=1") : TEXT("trial=0");
	RemoveMenuWidget(); SetPause(false);
	UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")), true, RestartOptions);
}

void ARoguelitePlayerController::QuitGame() { UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); }

void ARoguelitePlayerController::LoadControlSettings()
{
	if (!GConfig) return;
	GConfig->GetFloat(TEXT("Roguelite.Controls"), TEXT("MouseSensitivity"), MouseSensitivity, GGameUserSettingsIni);
	GConfig->GetBool(TEXT("Roguelite.Controls"), TEXT("InvertLookY"), bInvertLookY, GGameUserSettingsIni);
	MouseSensitivity = FMath::Clamp(MouseSensitivity, 0.25f, 2.5f);
}

void ARoguelitePlayerController::SaveControlSettings()
{
	if (!GConfig) return;
	GConfig->SetFloat(TEXT("Roguelite.Controls"), TEXT("MouseSensitivity"), MouseSensitivity, GGameUserSettingsIni);
	GConfig->SetBool(TEXT("Roguelite.Controls"), TEXT("InvertLookY"), bInvertLookY, GGameUserSettingsIni);
	GConfig->Flush(false, GGameUserSettingsIni);
}

void ARoguelitePlayerController::SetMouseSensitivity(float Value) { MouseSensitivity = FMath::Clamp(Value, 0.25f, 2.5f); SaveControlSettings(); }
void ARoguelitePlayerController::SetInvertLookY(bool Value) { bInvertLookY = Value; SaveControlSettings(); }
bool ARoguelitePlayerController::IsFullscreen() const
{
	const UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr;
	return Settings && Settings->GetFullscreenMode() != EWindowMode::Windowed;
}
void ARoguelitePlayerController::SetFullscreen(bool Value)
{
	if (UGameUserSettings* Settings = GEngine ? GEngine->GetGameUserSettings() : nullptr)
	{
		Settings->SetFullscreenMode(Value ? EWindowMode::WindowedFullscreen : EWindowMode::Windowed);
		Settings->ApplyResolutionSettings(false);
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
	}
}
