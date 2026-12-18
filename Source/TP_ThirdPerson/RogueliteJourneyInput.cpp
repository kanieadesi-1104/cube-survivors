#include "RogueliteJourneyInput.h"
#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteJourney.h"
#include "Engine/World.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace RogueJourneyProof
{
    // A genuine return from the result screen opens a new level. Carry only
    // observations over travel, never actors, controller state or save data.
    struct FReturn
    {
        TWeakObjectPtr<UWorld> PreviousWorld;
        FRogueJourneyInput Observation;
    };
    static TOptional<FReturn> Pending;

    static bool RecordedWin(const FExpeditionProfile& Profile, const FRogueJourneyInput& Probe)
    {
        if (Profile.History.Num() != 1 || Profile.Saved.Exists() || !Profile.bIntroduced ||
            Profile.Wins != 1 || Profile.MaxDepth != 1 || (Profile.Stories & 15u) != 15u) return false;
        const auto& Run = Profile.History[0];
        return Probe.Record.IsValid() && Run.Id == Probe.Record && Run.Setup.Role == int32(Probe.bGunner) &&
            Run.Setup.Challenge == EExpeditionChallenge::Campaign && Run.Setup.Depth == 0 &&
            Run.Floor == 4 && Run.Kills == Probe.Kills && !Run.Outcome.IsEmpty() && Run.Retries == 0 &&
            !Probe.RouteUsage.IsEmpty() && Probe.Opportunities == Run.Triggers && Probe.Uses >= 0 &&
            Probe.Uses <= Probe.Opportunities && Run.Build.Contains(Probe.RouteUsage);
    }

    static bool FullCampaign()
    {
        const TCHAR* Args = FCommandLine::Get();
        FString IsolatedDirectory;
        if (!FParse::Param(Args,TEXT("fullinput")) || !FParse::Value(Args,TEXT("UserDir="), IsolatedDirectory) ||
            IsolatedDirectory.IsEmpty()) return false;
        int32 RequestedRoute = 0;
        if (FParse::Value(Args,TEXT("v6route="),RequestedRoute)) return false;
        for (const TCHAR* Test : {TEXT("v8restart"),TEXT("v8firstfloor"),TEXT("v6baseline"),TEXT("v6bosses"),
            TEXT("startingknife"),TEXT("v6paid"),TEXT("v6rankb"),TEXT("v6bodyrange"),TEXT("v6capture"),
            TEXT("journeyverify"),TEXT("pressureaudit"),TEXT("dungeonplayverify"),TEXT("dungeonfaults")})
            if (FParse::Param(Args,Test)) return false;
        return true;
    }
}

void ARogueliteDungeonVerification::JourneyAdvance(FRogueJourneyInput::EStep Next, double Delay)
{
    auto& Probe = JourneyInput;
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT STAGE device=%s from=%d to=%d keys=%d menu_keys=%d loc=%s"),
        Probe.Device(), int32(Probe.Step), int32(Next), Probe.Keys, Probe.MenuKeys, *Player->GetActorLocation().ToCompactString());
    Probe.Step = Next;
    Probe.StepSince = FPlatformTime::Seconds();
    Probe.ReadyAt = Probe.StepSince + Delay;
    if (Next == FRogueJourneyInput::EStep::ReturnToCamp)
    {
        Probe.bReturning = true;
        RogueJourneyProof::Pending.Emplace(RogueJourneyProof::FReturn{GetWorld(), Probe});
    }
}

void ARogueliteDungeonVerification::JourneyFail(const TCHAR* Reason)
{
    const auto& Probe = JourneyInput;
    if (Probe.Weapons.bEnabled) LogWeaponFailure(Reason);
    const auto Page = PC ? PC->Page : nullptr;
    const FRotator Aim = Probe.View.Get(FRotator::ZeroRotator);
    UE_LOG(LogTemp, Error, TEXT("JOURNEY_INPUT FAIL reason=%s device=%s step=%d seconds=%.2f page=%s focus=%d floor=%d room=%d phase=%d loc=%s velocity=%s camera=%s desired=%s stick=%s look=%s invalid=%d"),
        Reason, Probe.Device(), int32(Probe.Step), FPlatformTime::Seconds() - Probe.StepSince,
        Page ? *Page->Title : TEXT("none"), Page ? Page->Focus : -1, Dungeon ? Dungeon->GetFloorNumber() : -1,
        Dungeon ? Dungeon->GetCurrentRoomId() : -1, Phase,
        Player ? *Player->GetActorLocation().ToCompactString() : TEXT("none"),
        Player ? *Player->GetVelocity().ToCompactString() : TEXT("none"),
        PC ? *PC->GetControlRotation().ToCompactString() : TEXT("none"),
        *Aim.ToCompactString(), *Probe.LastStick.ToString(), *Probe.LastLook.ToString(), Probe.bInvalid);
    JourneyFinish(Reason);
}

void ARogueliteDungeonVerification::JourneyFinish(const TCHAR* Reason)
{
    if (Phase == 999) return;
    const auto& Probe = JourneyInput;
    const bool Passed = Reason == nullptr;
    if (PC && PC->PlayerInput) PC->PlayerInput->FlushPressedKeys();
    Phase = 999;
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT TOTAL device=%s role=%d setup=%d settings=%d camp=%d practice=%d departure=%d movement=%d look=%d map=%d build=%d swap=%d compare=%d pause=%d finale=%d credits=%d return=%d keys=%d menu_keys=%d choices=%d pad_axes=%d mouse_axes=%d aim_keys=%d reload_keys=%d cycles=%d walked=%.1f yaw=%.2f pitch=%.2f scene=%.3f valid=%d"),
        Probe.Device(), int32(Probe.bGunner), Probe.bSetup, Probe.bSettings, Probe.bCamp, Probe.bPractice, Probe.bDeparted,
        Probe.MoveFrames, Probe.LookFrames, Probe.bMap, Probe.bBuild, Probe.bSwap, Probe.bCompared, Probe.bPause,
        Probe.bEnding, Probe.bCredits, Passed, Probe.Keys, Probe.MenuKeys, Probe.MenuChoices, Probe.PadAxes, Probe.MouseAxes,
        Probe.AimKeys, Probe.ReloadKeys, Probe.Cycles, Probe.Walked, Probe.MaxYaw, Probe.MaxPitch, Probe.SceneProgress, Passed);
    UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_V3 COMPLETE failures=%d reason=%s chests=%d kills=%d normal_attacks=%d floors_finished=%d"),
        int32(!Passed), Passed ? TEXT("three-regions-three-wedges-core-victory") : Reason, Probe.bWatchesVictory ? Probe.Chests : Bought,
        Probe.bWatchesVictory ? Probe.Kills : Mode ? Mode->GetKillCount() : 0,
        Probe.bWatchesVictory ? Probe.Attacks : Player ? Player->GetAcceptedAttackCount() : 0,
        Probe.bWatchesVictory ? Probe.Bosses : InputBosses);
    RogueJourneyProof::Pending.Reset();
    FPlatformMisc::RequestExitWithStatus(false, Passed ? 0 : 1);
}

void ARogueliteDungeonVerification::JourneyEndCombat()
{
    const auto* Session = RogueJourney::Get(this);
    auto& Probe = JourneyInput;
    Probe.Chests = Bought;
    Probe.Kills = Mode->GetKillCount();
    Probe.Attacks = Player->GetAcceptedAttackCount();
    Probe.Bosses = InputBosses;
    Probe.RouteUsage = Player->GetRouteUsageReadout();
    Probe.Opportunities = Player->GetRouteTriggers();
    Probe.Uses = Player->GetRouteUses();
    const bool Abilities = AbilityInput.bEnabled && ReportAbilityInput();
    if (Probe.Weapons.Required() || (Probe.Weapons.bEnabled && Probe.Weapons.Primary != Player->GetWeaponIndex()))
    {
        UE_LOG(LogTemp, Error, TEXT("WEAPON_INPUT FAIL device=%s mask=%d current=%d cycles=%d"),
            Probe.Device(), Probe.Weapons.Mask, Player->GetWeaponIndex(), Probe.Cycles-Probe.Weapons.CycleStart);
        JourneyFail(TEXT("incomplete-weapon-evidence"));
        return;
    }
    if (Probe.Precision.Required())
    {
        UE_LOG(LogTemp, Error, TEXT("PRECISION_INPUT FAIL device=%s attempts=%d shots=%d interrupts=%d triggers=%d uses=%d"),
            Probe.Device(), Probe.Precision.Attempts, Probe.Precision.Shots, Probe.Precision.Interrupts,
            Player->GetRouteTriggers(), Player->GetRouteUses());
        JourneyFail(TEXT("incomplete-manual-precision-reload"));
        return;
    }
    if (Probe.Weapons.bEnabled && !ReportWeaponComparison())
    {
        JourneyFail(TEXT("incomplete-weapon-comparison"));
        return;
    }
    if (!Abilities || !Mode->DidWin() || LastInputLockedWedges != 3 || InputBosses != 3 ||
        !Session || Session->bSaveFailed || Session->IsRecording() || !RogueJourneyProof::RecordedWin(Session->Profile, Probe))
    {
        JourneyFail(TEXT("invalid-campaign-record"));
        return;
    }
    if (!Probe.bSetup || !Probe.bSettings || !Probe.bCamp || !Probe.bPractice || !Probe.bDeparted ||
        !Probe.bMap || !Probe.bPause || !Probe.bBuild || !Probe.bSwap || !Probe.bCompared || Probe.MenuChoices < 2 ||
        Probe.MoveFrames < 1 || Probe.LookFrames < 1 || Probe.Cycles < 2 || Probe.bInvalid ||
        (Probe.bGunner && (!Probe.AimKeys || !Probe.ReloadKeys || !Probe.bSawReload)) ||
        (Probe.bPad ? Probe.PadAxes < 1 || Probe.MouseAxes : Probe.MouseAxes < 1 || Probe.PadAxes))
    {
        JourneyFail(TEXT("incomplete-control-evidence"));
        return;
    }
    for (FKey Code : Held.Array()) Key(Code, false);
    Probe.bWatchesVictory = true;
    Probe.FrozenAt = GetWorld()->GetTimeSeconds();
    JourneyAdvance(FRogueJourneyInput::EStep::Finale, 0);
}

bool ARogueliteDungeonVerification::JourneyChoice(double Now)
{
    auto& Probe = JourneyInput;
    const auto Page = PC->Page;
    if (!Page || !Page->bChoice) return false;
    if (!Probe.bCompared)
    {
        if (Bought || Page->Items.Num() != 2 || Page->Focus != (Probe.Comparison == 1 ? 1 : 0))
        {
            JourneyFail(TEXT("route-card-focus"));
            return true;
        }
        if (Probe.Comparison < 2)
        {
            JourneyTap(Probe.Comparison++ == 0 ? EKeys::F : EKeys::Left);
            Deadline = Now + .18;
            return true;
        }
        Probe.bCompared = true;
    }
    if (Page->Items.IsValidIndex(Page->Focus) && Page->Items[Page->Focus].bEnabled) ++Probe.MenuChoices;
    return false;
}

void ARogueliteDungeonVerification::JourneyTick(double Now, float DeltaSeconds)
{
    using Step = FRogueJourneyInput::EStep;
    auto& Probe = JourneyInput;
    auto* Session = RogueJourney::Get(this);
    if (!Probe.StepSince) Probe.StepSince = Now;
    if (Now - Started < .8) return;
    if (!Session || Session->bReadOnly || Session->bSaveFailed)
    {
        JourneyFail(TEXT("profile-unavailable"));
        return;
    }
    if (auto& Pending = RogueJourneyProof::Pending; Pending.IsSet())
    {
        if (Now - Pending->Observation.StepSince > 30.) { JourneyFail(TEXT("return-travel")); return; }
        if (Pending->PreviousWorld.Get() == GetWorld() || !Mode->IsInCamp() || !PC->IsGameplayInputAllowed()) return;
        const bool SameDevice = Pending->Observation.bPad == Probe.bPad;
        Probe = Pending->Observation;
        FExpeditionProfile Cold;
        const bool Readable = Session->Store.Read(Session->Slot, Cold) == FRogueProfileStore::ELoad::Ready;
        if (!SameDevice || !Probe.bEnding || !Probe.bCredits || Probe.bInvalid || !Readable ||
            !RogueJourneyProof::RecordedWin(Cold,Probe) || !RogueJourneyProof::RecordedWin(Session->Profile, Probe) ||
            Mode->IsRunStarted() || Mode->IsRunOver() || Mode->GetKillCount() || Session->IsRecording() ||
            int32(Player->GetRole()) != int32(Probe.bGunner) || Player->GetLevel() != 1 ||
            Player->GetGold() != 0 || Player->GetRoute() != ERogueRoute::None)
        {
            JourneyFail(TEXT("camp-return-or-cold-profile"));
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT ROUTE archived=1 cold_read=1 device=%s opportunities=%d uses=%d text=%s"),
            Probe.Device(), Probe.Opportunities, Probe.Uses, *Probe.RouteUsage);
        UE_LOG(LogTemp, Display, TEXT("JOURNEY_INPUT RETURN new_world=1 clean_camp=1 cold_read=1 history=%d depth=%d wins=%d record=%s"),
            Cold.History.Num(), Cold.MaxDepth, Cold.Wins, *Probe.Record.ToString());
        JourneyFinish(nullptr);
        return;
    }
    if (Probe.Step == Step::FirstRun && Weapons.bAdaptive && !Probe.Weapons.bEnabled)
    {
        JourneyFail(TEXT("weapontactics-requires-weaponinput"));
        return;
    }
    if (Probe.Step == Step::FirstRun && Probe.Precision.bEnabled && !Probe.bGunner)
    {
        JourneyFail(TEXT("precisioninput-requires-gunner"));
        return;
    }
    if (Probe.Step == Step::FirstRun && (!RogueJourneyProof::FullCampaign() || Session->Profile.bIntroduced ||
        Session->Profile.Saved.Exists() || Session->Profile.History.Num() || Session->Profile.Wins || PC->Controls.AssistFlags()))
    {
        JourneyFail(TEXT("requires-isolated-new-full-campaign"));
        return;
    }
    if (Now - Started > 2100. || (Probe.Step != Step::Run && Now - Probe.StepSince > 28.))
    {
        JourneyFail(TEXT("journey-stage-timeout"));
        return;
    }
    if (!FMath::IsNearlyEqual(UGameplayStatics::GetGlobalTimeDilation(GetWorld()),1.f))
    {
        JourneyFail(TEXT("unexpected-time-dilation"));
        return;
    }
    Probe.Motion = FVector::ZeroVector;
    Probe.View.Reset();
    if (DeltaSeconds > 0) Probe.Delta = FMath::Clamp(DeltaSeconds,.00005f,.1f);
    if (Now >= Probe.ReadyAt) JourneyStage(Now);
    if (Phase == 999) return;
    if (!Probe.bReturning) JourneyDrive();
    if (Probe.bInvalid) JourneyFail(TEXT("invalid-device-input"));
}
