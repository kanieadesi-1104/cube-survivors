#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "RogueliteExpedition.h"

class ARoguelitePlayerController;
class SWidget;
struct FExpeditionRecord;
struct FExpeditionSetup;

enum class ESurveyAction : uint8
{
    Forward, Back, Left, Right, Attack, Aim, Jump, Dash, Cycle, Reload, Skill, Burst, Interact, Compare,
    Map, Pause, Build, One, Two, Three, Count
};

struct FSurveyControls
{
    using EAction = ESurveyAction;
    static constexpr int32 Count = int32(EAction::Count);
    FKey Keyboard[Count];
    FKey Pad[Count];
    float Sensitivity = 1, AimSensitivity = .72f, LookSpeed = 1, Assist = 1;
    float HUDScale = 1, Crosshair = 1, CaptionScale = 1, Shake = .65f;
    float Music = .7f, Effects = .85f, Ambience = .72f, Master = .82f;
    int32 Palette = 0;
    bool bInvertY = false, bVibration = true, bSubtitles = true, bHints = true;
    bool bToggleFire = false, bToggleInteract = false, bToggleAim = false;
    bool bReduceDamage = false, bLongWarnings = false, bLowFlash = false;
    FSurveyControls();
    void Load();
    void Save() const;
    FKey Key(EAction Action, bool bPad) const { return (bPad ? Pad : Keyboard)[int32(Action)]; }
    FString Label(EAction Action, bool bPad) const;
    static FString ActionName(EAction Action);
    int32 Conflict(EAction Action, FKey Binding, bool bPad) const;
    bool Remap(EAction Action, FKey Binding, bool bPad, bool bSwap);
    int32 AssistFlags() const { return int32(bReduceDamage) | (int32(bLongWarnings)<<1); }
};

struct FExpeditionPage
{
    FString Kicker, Title, Subtitle, Notes, EmptyText;
    TArray<FExpeditionOption> Items;
    TSharedPtr<const FExpeditionRecord> Route;
    bool bFollowing=false;
    TFunction<void(int32)> Accept;
    TFunction<void()> Cancel;
    TFunction<void(int32,int32)> Adjust;
    TFunction<void(FKey)> Capture;
    int32 Focus = 0;
    float SceneProgress = 0, Curtain = 0;
    double RevertAt = 0, StickRepeatAt = 0;
    int32 FirstVisible = INDEX_NONE;
    int32 PreviewSection = -2;
    TMap<int32,int32> WeaponSketch;
    TMap<int32,FString> WeaponOrigin;
    uint32 AdjustableRows=0;
    bool HasAdjustment(int32 I) const
    {
        if (!Adjust || !Items.IsValidIndex(I) || !Items[I].bEnabled) return false;
        if (PreviewSection>=0 && PreviewSection<4) return PreviewSection!=3 || I!=8;
        if (PreviewSection==9) return I>0;
        return I<32 && (AdjustableRows & (1u<<I))!=0;
    }
    bool bChoice = false, bTitle = false, bDanger = false;
    void Add(FString Name, FString Help = {}, FString Tag = {}, bool bEnabled = true)
    {
        Items.Add(FExpeditionOption{MoveTemp(Name),MoveTemp(Help),MoveTemp(Tag),bEnabled});
    }
};

namespace RogueUI
{
    FString Goal(int32 Id);
    FString TidePlan(int32 Id);
    FString Plan(const FExpeditionSetup& Setup);
    using FPage = TSharedPtr<FExpeditionPage>;
    FPage Home(ARoguelitePlayerController& PC);
    FPage Pause(ARoguelitePlayerController& PC);
    FPage Region(ARoguelitePlayerController& PC);
    FPage Result(ARoguelitePlayerController& PC);
    FPage Settings(ARoguelitePlayerController& PC, int32 Section = -1, int32 Focus = 0);
    void FirstRun(ARoguelitePlayerController& PC);
    void Camp(ARoguelitePlayerController& PC, int32 Station = 3, int32 Focus = 0);
    void Archive(ARoguelitePlayerController& PC, bool bFromResult = false, int32 Focus = 0);
    void Workshop(ARoguelitePlayerController& PC, int32 Focus = 0);
    void LeaveWeaponTrial(ARoguelitePlayerController& PC);
    void Build(ARoguelitePlayerController& PC, bool bFromPause = true, int32 Focus = 0);
    void Slots(ARoguelitePlayerController& PC);
    void Confirm(ARoguelitePlayerController& PC, FString Title, FString Detail, FString Positive, TFunction<void()> Yes, TFunction<void()> No);
    void Credits(ARoguelitePlayerController& PC);
    void RouteBook(ARoguelitePlayerController& PC,const FExpeditionRecord& Record,TFunction<void()> Back);
    void Tips(ARoguelitePlayerController& PC, TFunction<void()> Back);
    void ShowStory(ARoguelitePlayerController& PC, int32 Id, TFunction<void()> Back);
    TSharedRef<SWidget> CreateWidget(ARoguelitePlayerController& PC);
}
