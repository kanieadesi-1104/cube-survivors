#include "RogueliteChallengeAudit.h"

#if !UE_BUILD_SHIPPING
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace ChallengeAudit
{
    using EType=EExpeditionChallenge;
    using EScreen=ERogueliteMenuScreen;
    using FPC=ARoguelitePlayerController;
    using FHero=ARoguelitePlayerCharacter;

    // Twelve launches share only the game's two real save banks and preferences.
    // Movement and combat outcomes are injected. Menus, rule selection, room
    // transitions, every payout, locks and same-seed reload use production code.
    struct FRun
    {
        int32 Step=0, Stage=0, Room=1, Locks=0, Cases=0, Failures=0;
        int32 Balance=0, History=0, StartFloor=1, Depth=0, Role=0;
        double Start=0, Ready=0;
        float Frozen=0;
        bool bDone=false, bTried=false;
        FGuid RunId;
        EType Kind=EType::Campaign;
        FString Signature, Captures;

        void Next(int32 Index,double Delay=.12)
        {
            Stage=Index;
            Ready=FPlatformTime::Seconds()+Delay;
        }
        void End()
        {
            if (bDone) return;
            bDone=true;
            UE_LOG(LogTemp,Display,TEXT("CHALLENGE COMPLETE process=%d cases=%d failures=%d"),Step,Cases,Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        bool Check(bool Ok,const TCHAR* Name)
        {
            ++Cases;
            if (!Ok) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("CHALLENGE %s process=%d phase=%d room=%d %s"),
                Ok?TEXT("PASS"):TEXT("FAIL"),Step,Stage,Room,Name);
            if (!Ok) End();
            return Ok;
        }
        void Capture(const TCHAR* Name) const
        {
            if (!Captures.IsEmpty())
                FScreenshotRequest::RequestScreenshot(Captures / FString::Printf(TEXT("%02d-%s.png"),Step,Name),true,false);
        }
        static void Move(FHero& Hero,FVector To)
        {
            Hero.GetCharacterMovement()->StopMovementImmediately();
            To.Z=Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3;
            Hero.SetActorLocation(To,false,nullptr,ETeleportType::TeleportPhysics);
        }
        static void Use(FPC& PC,bool Down)
        {
            const FKey Code=PC.Controls.Key(ESurveyAction::Interact,false);
            PC.PlayerInput->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,Code,Down?IE_Pressed:IE_Released,
                Down?1.f:0.f,false,FPlatformTime::Cycles64()));
        }
        static bool Available(const FPC& PC,int32 Id)
        {
            return PC.Page && PC.Page->Items.IsValidIndex(Id) && PC.Page->Items[Id].bEnabled;
        }
        bool Pick(FPC& PC,int32 Id)
        {
            if (!Available(PC,Id) || !PC.Page->Accept)
            {
                UE_LOG(LogTemp,Display,TEXT("CHALLENGE unavailable item=%d page=%s"),Id,PC.Page?*PC.Page->Title:TEXT("-"));
                return Check(false,TEXT("menu action must be available"));
            }
            PC.AcceptPage(Id);
            return true;
        }
        void TrialReceipts(FHero& Hero,URogueliteJourney& J)
        {
            // Inject trial signals, never write the profile bits. Physical
            // attack qualifications are checked separately by combat tests.
            const int32 Index=Role*3;
            const int32 Before=J.Profile.Points;
            const uint32 Have=J.Profile.Trials;
            RogueExpedition::Trial(&Hero,Role?0:3,12);
            if (!Check(J.Profile.Trials==Have,TEXT("other profession cannot claim a trial"))) return;
            for (int32 Id=Index;Id<Index+3;++Id)
            {
                const int32 Need=RogueProfile::TrialTargets[Id];
                RogueExpedition::Trial(&Hero,Id,Need-1);
                if (!Check(J.TrialProgress[Id]==Need-1 && !(J.Profile.Trials&(1u<<Id)),
                    TEXT("incomplete trial remains locked"))) return;
                RogueExpedition::Trial(&Hero,Id,1);
                RogueExpedition::Trial(&Hero,Id,Need);
                if (!Check(J.TrialProgress[Id]==Need && (J.Profile.Trials&(1u<<Id)) && J.Profile.Points==Before,
                    TEXT("one permanent cosmetic with capped count and no currency"))) return;
            }
        }
        void Configure(int32 Process);
        bool Select(FPC& PC,URogueliteJourney& J);
        void FinishRun(FPC& PC,URogueliteJourney& J,ARogueliteGameMode& M);
        void Update(UWorld* World,int32 Process);
    };

    void FRun::Configure(int32 Process)
    {
        Step=Process;
        Start=FPlatformTime::Seconds();
        FString Sandbox;
        if (!Check(Step>=0 && Step<=11 && FParse::Param(FCommandLine::Get(),TEXT("unattended")) &&
            FParse::Value(FCommandLine::Get(),TEXT("UserDir="),Sandbox) && Sandbox.Contains(TEXT("ChallengeProfile")),
            TEXT("isolated profile and finite challenge sequence"))) return;
        FParse::Value(FCommandLine::Get(),TEXT("capturefolder="),Captures);
        Kind=Step<=5?EType::Campaign:Step<=8?EType::Region:Step==9?EType::Timed:EType::FixedBuild;
        Role=Step%2;
        Depth=Step<=5?Step:Step==9?1:0;
        StartFloor=Kind==EType::Region?Step-5:1;
        Next(0,1.);
    }

    bool FRun::Select(FPC& PC,URogueliteJourney& J)
    {
        const auto& P=J.Profile;
        if (!Check(P.Wins==FMath::Min(Step,6) && P.MaxDepth==FMath::Min(Step,5) &&
            P.CompletedDepth==FMath::Clamp(Step-1,0,5) && !P.Saved.Exists() && !J.bReadOnly,
            TEXT("previous process owns the expected campaign depth and no live run"))) return false;
        Balance=P.Points;
        History=P.History.Num();
        if (!Check(History==Step+FMath::Max(0,Step-6) && (Step<1 || ((P.Stories&15u)==15u &&
            (P.Trials&7u)==7u && P.Wins>0)) && (Step<2 || (P.Trials&63u)==63u),
            TEXT("history, first victory, stories, cosmetics persist across launches"))) return false;
        if (!Check(FMath::IsNearlyEqual(PC.Controls.Sensitivity,1.65f) && PC.Controls.bInvertY &&
            (P.Lessons[0]&2u) && (P.Lessons[1]&4u),TEXT("legacy look and tutorial preferences imported"))) return false;
        if (Step==0)
        {
            if (!Check(!P.bIntroduced && PC.Page && !PC.Page->bTitle,TEXT("old preferences do not skip the setup page")) ||
                !Pick(PC,0)) return false;
        }
        if (!Check(PC.Page && PC.Page->bTitle && P.bIntroduced,TEXT("normal title with a clean slot"))) return false;
        PC.SelectMenuRole(ERogueliteRole(Role));
        return Pick(PC,0);
    }

    void FRun::FinishRun(FPC& PC,URogueliteJourney& J,ARogueliteGameMode& M)
    {
        const auto& P=J.Profile;
        const int32 Gain=Kind==EType::Region?29:Kind==EType::Timed?9:117;
        const int32 LastFloor=Kind==EType::Region?StartFloor:Kind==EType::Timed?1:4;
        if (!Check(M.DidWin() && !J.IsRecording() && PC.IsPaused() && !P.Saved.Exists() &&
            P.History.Num()==History+1 && P.Points==Balance+Gain && P.History[0].Id==RunId,
            TEXT("one winning ledger, exact points and no resumable terminal room"))) return;
        const auto& R=P.History[0];
        if (!Check(R.Seed==M.GetRunSeed() && R.Setup.Role==Role && R.Setup.Depth==Depth && R.Setup.Challenge==Kind &&
            R.Floor==LastFloor && R.Earned==Gain && R.Seconds>0 && R.Rules==RogueProfile::Rules &&
            R.Flags==PC.Controls.AssistFlags() && !R.Build.IsEmpty() && !R.Equipment.IsEmpty() &&
            R.Ledger.Num()==(LastFloor==4?13:Kind==EType::Timed?3:4) && (LastFloor!=4 || Locks==3),
            TEXT("rule set, time, seed, role, assists, build and receipts match the run"))) return;
        if (!Check(P.Wins==FMath::Min(Step+1,6) && P.MaxDepth==FMath::Min(5,Step+1) &&
            P.CompletedDepth==FMath::Min(5,Step),TEXT("only campaign wins increase depth, capped at five"))) return;
        FExpeditionProfile Copy;
        if (!Check(J.Store.Read(J.Slot,Copy)==FRogueProfileStore::ELoad::Ready && Copy.Points==P.Points &&
            Copy.History.Num()==P.History.Num() && Copy.History[0].Id==RunId && !Copy.Saved.Exists() &&
            Copy.Trials==P.Trials && Copy.Wins==P.Wins && Copy.CompletedDepth==P.CompletedDepth,
            TEXT("winning state reached the on-disk profile before leaving results"))) return;
        UE_LOG(LogTemp,Display,TEXT("CHALLENGE RESULT process=%d mode=%d role=%d depth=%d region=%d framesec=%.2f points=%d history=%d trials=%u flags=%d"),
            Step,int32(Kind),Role,Depth,StartFloor,R.Seconds,Gain,P.History.Num(),P.Trials,R.Flags);
        Capture(TEXT("result"));
        Next(81,.26);
    }

    void FRun::Update(UWorld* World,int32 Process)
    {
        if (!World || bDone) return;
        if (Start<=0) { Configure(Process); return; }
        const double Now=FPlatformTime::Seconds();
        if (Now<Ready) return;
        if (Now-Start>270 || Now-Ready>26)
        {
            Check(false,TEXT("challenge state stalled"));
            return;
        }
        auto* J=RogueJourney::Get(World);
        auto* PC=Cast<FPC>(World->GetFirstPlayerController());
        auto* H=PC?Cast<FHero>(PC->GetPawn()):nullptr;
        auto* M=World->GetAuthGameMode<ARogueliteGameMode>();
        auto* D=M?M->GetDungeon():nullptr;
        if (!J || !PC || !H || !M || !D || !PC->PlayerInput) return;
        const auto& P=J->Profile;
        const auto& S=P.Setup;
        const int32 Floor=D->GetFloorNumber();
        const EScreen Screen=PC->GetMenuScreen();
        if (M->IsRunOver() && Stage<80)
        {
            if (!Check(M->DidWin(),TEXT("fixture survived until the actual win condition"))) return;
            Next(80,.92);
            return;
        }
        switch (Stage)
        {
        case 0:
            if (Select(*PC,*J)) Next(1,.32);
            break;
        case 1:
        {
            if (!Check(M->IsInCamp() && int32(H->GetRole())==Role,TEXT("selected profession in camp"))) return;
            if (Step>=2)
            {
                RogueUI::Camp(*PC,6);
                if (!Check(Available(*PC,1) && Available(*PC,2) && Available(*PC,3),
                    TEXT("three earned outfits can be equipped after restarting"))) return;
                const int32 Outfit=1+Step%3;
                if (!Pick(*PC,Outfit) || !Check(S.Outfit[Role]==Outfit && PC->IsGameplayInputAllowed(),
                    TEXT("overlook applies outfit and releases control"))) return;
            }
            RogueUI::Camp(*PC);
            if (!Check(Available(*PC,4)==(Step>0),TEXT("desk depth lock follows first victory"))) return;
            PC->FocusPage(4);
            for (int32 Try=0;Try<6 && S.Depth!=Depth;++Try) PC->AdjustPage(1);
            TArray<FString> RuleLines;
            RogueProfile::RuleText(Depth).ParseIntoArrayLines(RuleLines,true);
            if (!Check(S.Depth==Depth && RuleLines.Num()==FMath::Max(Depth,1),
                TEXT("cumulative rule descriptions and selected depth agree"))) return;
            if (!Pick(*PC,3)) return;
            for (int32 I=1;I<=3;++I)
                if (!Check(Available(*PC,I)==(Step>0),TEXT("challenge lock follows first victory"))) return;
            const EType Existing=S.Challenge;
            const int32 ExistingRegion=S.Region;
            PC->FocusPage(2);
            PC->AdjustPage(1);
            PC->BackPage();
            if (!Check(Existing==S.Challenge && ExistingRegion==S.Region,TEXT("preview and cancel preserve committed settings"))) return;
            if (!Pick(*PC,3)) return;
            PC->FocusPage(int32(Kind));
            if (Kind==EType::Region)
                for (int32 I=0;I<(StartFloor-ExistingRegion+3)%3;++I) PC->AdjustPage(1);
            Capture(TEXT("modes"));
            Next(2,.19);
            break;
        }
        case 2:
            if (!Pick(*PC,int32(Kind))) return;
            if (!Check(S.Challenge==Kind && (Kind!=EType::Region || S.Region==StartFloor) &&
                Available(*PC,1)==(Kind!=EType::FixedBuild) && Available(*PC,2)==(Kind!=EType::FixedBuild),
                TEXT("confirmed mode and weapon and skill availability agree"))) return;
            if (Step<2)
            {
                if (!Pick(*PC,5) || !Pick(*PC,3) || !Check(S.Goal==1+3*Role,
                    TEXT("desk accepts a trial belonging to the current profession"))) return;
            }
            PC->FocusPage(4);
            Capture(TEXT("depth"));
            Next(3,.19);
            break;
        case 3:
            if (Pick(*PC,0)) Next(4,.72);
            break;
        case 4:
            if (!M->IsRunStarted() || !D->ValidateNavigation() || !J->IsRecording()) break;
            RunId=J->Active.Id;
            Signature=D->GetGenerationSignature();
            if (!Check(Floor==StartFloor && D->GetDepth()==Depth && RogueExpedition::Challenge(H)==Kind &&
                M->GetRunSeed()==J->Active.Seed && J->Active.Setup.Role==Role && J->Active.Retries==0 &&
                P.Saved.Record.Id==RunId && P.Saved.Record.Setup.Challenge==Kind && P.Saved.Record.Floor==StartFloor,
                TEXT("campaign starts at selected region with a matching safe snapshot"))) return;
            if (Kind==EType::FixedBuild)
            {
                if (!Check(H->GetWeaponIndex()==Role*3 && H->GetWeaponVariant(Role*3)==0 && H->GetSkillIndex()==0 &&
                    H->GetCircuitRank(Role?4:0)==2 && H->GetCircuitRank(Role?8:4)==2 &&
                    H->GetCircuitRank(Role?9:14)==1 && H->GetRelicId()==(Role?6:0),
                    TEXT("fixed trial equipment matches the desk description"))) return;
                PC->ShowBuild();
                Capture(TEXT("fixed"));
                Next(6,.25);
            }
            else Next(10);
            break;
        case 6:
            if (!Check(PC->IsPaused() && PC->Page.IsValid(),TEXT("fixed loadout can be inspected"))) return;
            PC->ResumeGame();
            Next(10);
            break;
        case 10:
            if (!D->ValidateNavigation() || !D->GetRooms().IsValidIndex(Room)) break;
            Move(*H,D->GetRooms()[Room].Center);
            Next(11,.27);
            break;
        case 11:
        {
            if (!D->GetRooms().IsValidIndex(Room)) break;
            const auto& Site=D->GetRooms()[Room];
            if (!bTried && Step<2 && D->GetActiveRoomId()==Room && Site.State==ERogueliteRoomState::Combat)
            {
                TrialReceipts(*H,*J);
                if (!bDone && !Check(J->Active.bGoalMet,TEXT("tracked trial completes in this run"))) return;
                bTried=true;
                if (bDone) return;
            }
            for (const auto& Enemy:Site.Enemies)
                if (Enemy.IsValid() && Enemy->IsAlive()) Enemy->ReceiveDamage(100000,H);
            if (Site.State!=ERogueliteRoomState::Cleared || !Site.RewardChest.IsValid() ||
                !Site.RewardChest->CanInteract()) break;
            if (!Check(!D->IsRewardClaimed(Room) && Site.RewardCount==1 && J->Active.Ledger.Contains(100*Floor+Room),
                TEXT("one receipt and one unclaimed reward in a cleared room"))) return;
            Move(*H,Site.RewardChest->GetActorLocation()+FVector(-143,0,0));
            Next(12,.24);
            break;
        }
        case 12:
            if (!PC->IsGameplayInputAllowed()) break;
            H->TryInteract();
            Next(13,.23);
            break;
        case 13:
            if (!Check(Screen==EScreen::Choice && PC->IsPaused(),TEXT("reward selection pauses the run"))) return;
            Frozen=M->GetRunTime();
            Next(14,.25);
            break;
        case 14:
            if (!Check(FMath::IsNearlyEqual(Frozen,M->GetRunTime(),.001f),TEXT("choice reading time excluded"))) return;
            if (!Pick(*PC,0)) return;
            if (PC->GetMenuScreen()==EScreen::Choice && !Pick(*PC,0)) return;
            Next(15,1.55);
            break;
        case 15:
            if (!D->IsRewardClaimed(Room) || P.Saved.Record.Room!=Room) break;
            if (Room<4) { ++Room; Next(10); break; }
            if (!D->IsRegionExitReady()) break;
            if (!Check(D->GetWedgeCount()==Floor,TEXT("guardian completes the selected region"))) return;
            if (Floor==1)
            {
                if (!Check(Screen==EScreen::RegionComplete,TEXT("stone summary opens once")) || !Pick(*PC,0)) return;
                Room=1;
                Next(10,.67);
                break;
            }
            if (Screen==EScreen::Page && !Pick(*PC,0)) return;
            Move(*H,RogueRegion::ServicePoint(D->GetRooms()[4]));
            Next(18,.28);
            break;
        case 18:
            if (!PC->IsGameplayInputAllowed() || D->GetInteractionHint().IsEmpty()) break;
            if (!Check(D->TryInteract(H),TEXT("region exit unlocked")) || !Pick(*PC,0)) return;
            if (!Check(D->GetFloorNumber()==Floor+1,TEXT("one exit advances exactly one area"))) return;
            Room=1;
            Next(Floor==3?20:10,.7);
            break;
        case 20:
            if (!D->ValidateNavigation() || !D->IsFinalArena()) break;
            Move(*H,RogueRegion::ServicePoint(D->GetRooms()[0]));
            Next(21,.38);
            break;
        case 21:
            if (!PC->IsGameplayInputAllowed() || D->GetInteractionHint().IsEmpty()) break;
            if (!Check(D->GetWedgeCount()==3 && !M->GetBoss() && D->TryInteract(H),TEXT("safe axis activation")) ||
                !Pick(*PC,0)) return;
            Next(22,.56);
            break;
        case 22:
        {
            auto* Core=M->GetBoss();
            if (!IsValid(Core)) break;
            FVector Pad;
            if (Core->GetWedgeTarget(Pad))
            {
                Move(*H,Pad);
                Next(23,.22);
            }
            else Core->ReceiveDamage(100000,H);
            break;
        }
        case 23:
            if (!IsValid(M->GetBoss()) || !M->GetBoss()->IsWithinWedge()) break;
            Use(*PC,true);
            Next(24,1.32);
            break;
        case 24:
            Use(*PC,false);
            if (!Check(IsValid(M->GetBoss()) && M->GetBoss()->GetLockedWedges()==Locks+1,
                TEXT("real interact hold locks one wedge"))) return;
            ++Locks;
            Next(22,.21);
            break;
        case 80:
            if (Screen==EScreen::Cinematic)
            {
                PC->BackPage();
                Next(80,.35);
                break;
            }
            if (Screen!=EScreen::Result) break;
            FinishRun(*PC,*J,*M);
            break;
        case 81:
            if (Kind==EType::Campaign) { End(); return; }
            if (Pick(*PC,1)) Next(82,1.);
            break;
        case 82:
            if (!M->IsRunStarted() || M->IsRunOver() || !D->ValidateNavigation() || !J->IsRecording()) break;
            if (!Check(J->Active.Retries==1 && J->Active.Id!=RunId && J->Active.Seed==P.History[0].Seed &&
                P.History[0].Id==RunId && Signature==D->GetGenerationSignature() && J->Active.Setup.Challenge==Kind &&
                H->GetGold()==0 && H->GetLevel()==1 && int32(H->GetRole())==Role && J->Active.Ledger.IsEmpty(),
                TEXT("same-seed retry has identical terrain, new run id and clean wallet"))) return;
            RunId=J->Active.Id;
            PC->ReturnToCamp();
            Next(83,.85);
            break;
        case 83:
            if (!M->IsInCamp()) break;
            Check(!P.Saved.Exists() && P.History.Num()==History+2 && P.History[0].Id==RunId &&
                P.History[0].Retries==1 && P.History[0].Outcome==TEXT("主动撤回") && !P.History[0].Earned &&
                P.Points==Balance+P.History[1].Earned && P.History[1].Outcome!=P.History[0].Outcome,
                TEXT("retry retreat does not duplicate challenge points"));
            End();
            return;
        default:
            Check(false,TEXT("unsupported test stage"));
            return;
        }
    }

    void Tick(UWorld* World,int Process)
    {
        static FRun State;
        State.Update(World,Process);
    }
}
#endif
