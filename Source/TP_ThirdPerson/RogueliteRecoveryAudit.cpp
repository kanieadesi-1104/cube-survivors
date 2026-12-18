#include "RogueliteRecoveryAudit.h"
#if !UE_BUILD_SHIPPING
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/PlatformMisc.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Serialization/MemoryWriter.h"

namespace RecoveryAudit
{
    // One process owns one step of the recovery chain. All durable state
    // crosses the actual game save boundary. No test sidecar is read back.
    struct FRun
    {
        double Start=0, Ready=0;
        int32 Cases=0, Failures=0, Phase=0, Room=1, Step=0;
        int32 Points=0, Wallet=0;
        FGuid Previous;
        bool bDone=false;
        bool Check(bool Pass,const TCHAR* Detail)
        {
            ++Cases;
            if (!Pass) ++Failures;
            UE_LOG(LogTemp,Display,TEXT("RECOVERY %s process=%d phase=%d %s"),Pass?TEXT("PASS"):TEXT("FAIL"),Step,Phase,Detail);
            return Pass;
        }
        void Next(int32 Index,double Delay=.13)
        {
            Phase=Index;
            Ready=FPlatformTime::Seconds()+Delay;
        }
        void Finish()
        {
            if (bDone) return;
            bDone=true;
            UE_LOG(LogTemp,Display,TEXT("RECOVERY COMPLETE process=%d cases=%d failures=%d"),Step,Cases,Failures);
            FPlatformMisc::RequestExitWithStatus(false,Failures?1:0);
        }
        bool Pick(ARoguelitePlayerController& PC,int32 Item)
        {
            const TSharedPtr<FExpeditionPage> P=PC.Page;
            if (!P || !P->Accept || !P->Items.IsValidIndex(Item) || !P->Items[Item].bEnabled)
            {
                UE_LOG(LogTemp,Display,TEXT("RECOVERY unavailable selection title=%s index=%d"),P?*P->Title:TEXT("-"),Item);
                Check(false,TEXT("expected available menu item"));
                Finish();
                return false;
            }
            P->Accept(Item);
            return true;
        }
        void Confirm()
        {
            auto& App=FSlateApplication::Get();
            const FKeyEvent Input(EKeys::Enter,FModifierKeysState(),0,false,0,0);
            App.ProcessKeyDownEvent(Input);
            App.ProcessKeyUpEvent(Input);
        }
        void Move(ARoguelitePlayerCharacter& Hero,FVector To)
        {
            Hero.GetCharacterMovement()->StopMovementImmediately();
            To.Z=Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2;
            Hero.SetActorLocation(To,false,nullptr,ETeleportType::TeleportPhysics);
        }
        void Fingerprint(const TCHAR* Boundary,const URogueliteJourney& J)
        {
            auto S=J.Profile.Saved;
            TArray<uint8> Bytes;
            FMemoryWriter Writer(Bytes,true);
            S.Serialize(Writer);
            Check(!Writer.IsError() && S.Exists() && S.IsValid(),TEXT("well-formed snapshot at process boundary"));
            UE_LOG(LogTemp,Display,TEXT("RECOVERY %s hash=%08x id=%s seed=%d role=%d floor=%d room=%d points=%d ledger=%d kills=%d"),
                Boundary,FCrc::MemCrc32(Bytes.GetData(),Bytes.Num()),*S.Record.Id.ToString(),S.Record.Seed,S.Record.Setup.Role,
                S.Record.Floor,S.Record.Room,J.Profile.Points,S.Record.Ledger.Num(),S.Record.Kills);
        }
        void Run(UWorld* World,int32 Process);
    };

    void FRun::Run(UWorld* World,int32 Process)
    {
        if (bDone || !World) return;
        const double Now=FPlatformTime::Seconds();
        if (Start<=0)
        {
            Start=Now;
            Step=Process;
            FString Profile;
            if (!Check(Step>=0 && Step<=5 && FParse::Param(FCommandLine::Get(),TEXT("unattended")) &&
                FParse::Value(FCommandLine::Get(),TEXT("UserDir="),Profile) && Profile.Contains(TEXT("RecoveryProfile")),
                TEXT("unattended isolated recovery profile required"))) { Finish(); return; }
            Ready=Now+1.1;
        }
        if (Now-Start>112) { Check(false,TEXT("timeout")); Finish(); return; }
        if (Now<Ready) return;
        auto* J=RogueJourney::Get(World);
        auto* PC=Cast<ARoguelitePlayerController>(World->GetFirstPlayerController());
        auto* H=PC?Cast<ARoguelitePlayerCharacter>(PC->GetPawn()):nullptr;
        auto* M=World->GetAuthGameMode<ARogueliteGameMode>();
        auto* D=M?M->GetDungeon():nullptr;
        if (!J || !PC || !H || !M || !D) return;
        const auto Role=FParse::Param(FCommandLine::Get(),TEXT("gunner"))?ERogueliteRole::Gunner:ERogueliteRole::Swordfighter;
        const auto& S=J->Profile.Saved;
        switch (Phase)
        {
        case 0:
        {
            if (!Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Main && !J->bReadOnly && PC->Page.IsValid(),
                TEXT("booted into usable slot at title"))) { Finish(); return; }
            if (Step==0)
            {
                if (!Check(!S.Exists() && J->Profile.History.IsEmpty() && !J->Profile.bIntroduced,TEXT("brand-new player profile")))
                { Finish(); return; }
                Confirm();
                PC->SelectMenuRole(Role);
                Next(1);return;
            }
            if (Step==5)
            {
                Check(!S.Exists() && PC->Page->Focus==0 && PC->Page->Items[0].Title==TEXT("开始冒险"),TEXT("no old continue on completed runs"));
                Check(J->Profile.History.Num()==2 && J->Profile.History[0].Retries==1 &&
                    J->Profile.History[0].Seed==J->Profile.History[1].Seed && J->Profile.History[0].Id!=J->Profile.History[1].Id,
                    TEXT("defeat and same-seed retry persist separately"));
                Check(J->Profile.Points==29 && J->Profile.Rooms==4 && J->Profile.Blueprints && (J->Profile.Stories&1u),
                    TEXT("three rooms, one guardian and no duplicate permanent credit"));
                Check(J->Profile.History.Num()==2 && J->Profile.History[0].Setup.Goal==(Role==ERogueliteRole::Gunner?15:13) &&
                    J->Profile.History[1].Setup.Goal==0,TEXT("retry objective survives a process restart without rewriting the earlier failure"));
                const int32 Old=J->Slot;
                for (int32 I:{1,2})
                {
                    J->SelectSlot(I);
                    Check(J->Slot==I && J->Profile.Points==0 && !J->Profile.Saved.Exists() && J->Profile.History.IsEmpty(),
                        TEXT("other slot is independent"));
                    J->Profile.bIntroduced=true;
                    Check(J->Save(),TEXT("other slot can be saved"));
                }
                J->SelectSlot(Old);
                Check(J->Profile.Points==29 && J->Profile.History.Num()==2,TEXT("switching slots cannot overwrite the first"));
                Finish();return;
            }
            if (!Check(S.Exists() && PC->Page->Focus==0 && PC->Page->Items[0].Title==TEXT("继续冒险"),TEXT("continue focused by default")))
            { Finish(); return; }
            Fingerprint(TEXT("LOAD"),*J);
            const FExpeditionSnapshot Original=S;
            Confirm();
            if (!Check(J->IsRecording() && M->IsRunStarted() && !M->IsInCamp() && PC->IsGameplayInputAllowed(),
                TEXT("keyboard continue opened a playable adventure"))) { Finish(); return; }
            Check(H->GetRole()==Role && J->Active.Id==Original.Record.Id && M->GetRunSeed()==441 && D->GetFloorNumber()==Original.Record.Floor &&
                D->GetCurrentRoomId()==Original.Record.Room && M->GetKillCount()==Original.Record.Kills &&
                J->Active.Ledger==Original.Record.Ledger && H->GetGoldSpent()==Original.Record.GoldOut && H->GetGoldCollected()==Original.Record.GoldIn,
                TEXT("restored role seed location credits kills and purchases"));
            Check(FVector::Dist(H->GetActorLocation(),Original.Location)<1. && FMath::Abs(M->GetRunTime()-Original.Record.Seconds)<.1,
                TEXT("restored exact safe position and play clock"));
            if (Step==1)
            {
                Check(J->Profile.Points==3 && D->GetRooms().IsValidIndex(1) && !D->IsRewardClaimed(1) && D->GetRooms()[1].RewardChest.IsValid(),
                    TEXT("first silver chest survives process exit before selection"));
                Next(12,.7);
            }
            else if (Step==2 || Step==3)
            {
                Check(D->GetCurrentRoomId()==7 && D->IsRewardClaimed(1) && D->IsRewardClaimed(2) && H->GetAdvance()==1 &&
                    H->GetRoute()!=ERogueRoute::None && J->Profile.Points==6 && H->GetGoldSpent()==60 &&
                    H->GetCircuitId(0)>=0 && H->GetSkillCooldownRemaining()>1,
                    TEXT("station state, equipment, path, cooldown and single payment restored"));
                Next(30,.55);
            }
            else
            {
                Check(D->GetFloorNumber()==2 && J->Profile.Points==29 && H->IsBurstUnlocked() && H->GetGoldSpent()==60 &&
                    (J->Profile.Stories&1u) && J->Profile.Blueprints,TEXT("next floor kept the free blueprint, burst and build"));
                Next(40,.85);
            }
            break;
        }
        case 1:
            Confirm();Next(2,.48);break;
        case 2:
            Check(M->IsInCamp() && H->GetRole()==Role,TEXT("selected class entered camp"));
            PC->DepartCamp();
            Next(10,.6);break;
        case 10:
            if (!D->ValidateNavigation() || !D->GetRooms().IsValidIndex(Room)) break;
            Move(*H,D->GetRooms()[Room].Center);
            Next(11,.3);break;
        case 11:
        {
            if (!D->GetRooms().IsValidIndex(Room)) break;
            const auto& Site=D->GetRooms()[Room];
            for (const auto& Enemy:Site.Enemies)
                if (Enemy.IsValid() && Enemy->IsAlive()) Enemy->ReceiveDamage(100000,H);
            if (Site.State!=ERogueliteRoomState::Cleared || !Site.RewardChest.IsValid()) break;
            if (Step==0)
            {
                if (!S.Exists() || S.Record.Room!=1 || !D->IsSafeToSave()) break;
                Check(S.Record.Earned==3 && !D->IsRewardClaimed(1) && J->Profile.Points==3,TEXT("clear credits once before chest"));
                Fingerprint(TEXT("SAVE"),*J);
                Finish();return;
            }
            Next(12,.51);break;
        }
        case 12:
            if (!D->GetRooms().IsValidIndex(Room) || !D->GetRooms()[Room].RewardChest.IsValid()) break;
            Move(*H,D->GetRooms()[Room].RewardChest->GetActorLocation()-FVector(142,0,0));
            Next(13,.43);break;
        case 13:
            H->TryInteract();Next(14,.22);break;
        case 14:
            if (!Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Choice,TEXT("reached unclaimed reward choice"))) { Finish();return; }
            Confirm();
            if (PC->GetMenuScreen()==ERogueliteMenuScreen::Choice) Confirm();
            Next(15,1.47);break;
        case 15:
            if (!D->IsRewardClaimed(Room) || S.Record.Room!=Room) break;
            if (Room==1 || Room==3) { ++Room; Next(10);break; }
            if (Room==2)
            {
                Check(J->Profile.Points==6,TEXT("continued room did not double count survey points"));
                Move(*H,RogueRegion::ServicePoint(D->GetRooms()[7])+FVector(-164,0,0));
                Next(20,.52);
            }
            else
            {
                if (!D->IsAwaitingRegionChoice()) break;
                PC->ContinueAdventure();
                Next(35,.88);
            }
            break;
        case 20:
        {
            if (D->GetCurrentRoomId()!=7 || !D->IsSafeToSave()) break;
            H->UseSkill();
            Next(21,.41);break;
        }
        case 21:
            if (H->GetGold()<60)
            {
                UE_LOG(LogTemp,Display,TEXT("RECOVERY fixture tops up shop test by %d gold"),60-H->GetGold());
                H->AddGold(60-H->GetGold());
            }
            Wallet=H->GetGold();
            H->TryInteract();
            if (!Pick(*PC,1) || !Pick(*PC,1)) return;
            Check(H->GetGold()==Wallet-60 && H->GetGoldSpent()==60 && H->GetCircuitId(0)>=0 && H->GetSkillCooldownRemaining()>1,
                TEXT("one shop payment and a live skill cooldown"));
            Check(S.Exists() && S.Record.GoldOut==60 && S.Record.Room==7,TEXT("purchase committed a new safe snapshot"));
            Check(PC->Page && PC->Page->Items.IsValidIndex(1) && PC->Page->Focus==1 &&
                !PC->Page->Items[1].bEnabled,TEXT("sold item stays focused and disabled"));
            Confirm();
            Check(PC->Page && PC->Page->Focus==1 && H->GetGold()==Wallet-60 &&
                H->GetGoldSpent()==60 && S.Record.GoldOut==60,
                TEXT("a repeated confirm on a sold item cannot buy another service"));
            Fingerprint(TEXT("SAVE"),*J);
            Finish();return;
        case 30:
        {
            Wallet=H->GetGold();
            H->TryInteract();
            if (!Pick(*PC,1)) return;
            const auto Shop=PC->Page;
            if (!Check(Shop && Shop->Items.IsValidIndex(1) && !Shop->Items[1].bEnabled && Shop->Items[1].Tag.Contains(TEXT("售")),
                TEXT("merchant did not restock a sold circuit"))) { Finish();return; }
            // An old selection callback must also be unable to pay twice.
            Shop->Accept(1);
            Check(H->GetGold()==Wallet && H->GetGoldSpent()==60,TEXT("repeated confirmation was harmless"));
            PC->ResumeGame();
            Room=3;
            if (Step==2)
            {
                // Enabling a lesson at the station may update its safe timer.
                // Compare the last safe state with the one kept during combat.
                Fingerprint(TEXT("SAFE"),*J);
                Move(*H,D->GetRooms()[3].Center);
                Next(31,.31);
            }
            else Next(10,.29);
            break;
        }
        case 31:
            if (D->GetActiveRoomId()!=3) break;
            H->AddGold(41);
            Check(!D->IsSafeToSave() && !RogueExpedition::Checkpoint(H) && S.Record.Room==7 && H->GetGold()==Wallet+41,
                TEXT("combat cannot overwrite the prior safe wallet or checkpoint"));
            Fingerprint(TEXT("SAVE"),*J);
            Finish();return;
        case 35:
            if (D->GetFloorNumber()!=2 || !S.Exists() || S.Record.Floor!=2 || S.Record.Room!=0) break;
            Check(J->Profile.Points==29 && J->Profile.Blueprints && (J->Profile.Stories&1u),TEXT("guardian payout and region transition"));
            Fingerprint(TEXT("SAVE"),*J);
            Finish();return;
        case 40:
            H->ReceiveEnemyHit(10000);
            Next(41,1.78);break;
        case 41:
            if (!M->IsRunOver()) { H->ReceiveEnemyHit(10000); Next(41,.85);break; }
            if (PC->GetMenuScreen()!=ERogueliteMenuScreen::Result) break;
            Check(!S.Exists() && !J->IsRecording() && J->Profile.Points==29 && J->Profile.History.Num()==1,
                TEXT("defeat kept earned credit and retired the snapshot"));
            if (!Pick(*PC,6)) { Finish();return; }
            Check(J->Profile.Setup.Goal==RogueProfile::TideGoal(H->GetRoute()) &&
                J->Active.Setup.Goal==0 && J->Profile.History.Num()==1 && J->Profile.History[0].Setup.Goal==0,
                TEXT("result tracks the completed run's route without changing its receipt"));
            Previous=J->Active.Id;
            Points=J->Profile.Points;
            M->ReplayAdventure(true);
            Next(42,.83);break;
        case 42:
            if (!M->IsRunStarted() || M->IsRunOver() || !J->IsRecording()) break;
            Check(J->Active.Id!=Previous && J->Active.Retries==1 && J->Active.Seed==441 && D->GetFloorNumber()==1 &&
                S.Record.Room==0 && H->GetGold()==0 && H->GetGoldSpent()==0 && H->GetRoute()==ERogueRoute::None &&
                H->GetCircuitId(0)<0 && J->Profile.Points==Points,TEXT("same-seed retry has a fresh id, no build or wallet and unchanged credit"));
            Check(J->Active.Setup.Goal==(Role==ERogueliteRole::Gunner?15:13) &&
                S.Record.Setup.Goal==J->Active.Setup.Goal && !J->Active.TideProgress && !J->Active.bGoalMet,
                TEXT("same-seed retry keeps a fresh goal chosen at debrief"));
            PC->ReturnToCamp();
            Next(43,.8);break;
        case 43:
            if (!M->IsInCamp()) break;
            Check(!S.Exists() && J->Profile.History.Num()==2 && J->Profile.Points==Points &&
                J->Profile.History[0].Outcome==TEXT("主动撤回") && J->Profile.History[1].Outcome==TEXT("救援撤回"),
                TEXT("retreat and defeat have distinct, nonduplicated records"));
            Finish();return;
        default:
            Check(false,TEXT("unreachable state"));Finish();return;
        }
    }

    void Tick(UWorld* World,int32 Process)
    {
        static FRun Run;
        Run.Run(World,Process);
    }
}
#endif
