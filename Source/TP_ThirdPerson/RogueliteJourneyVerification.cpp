#include "RogueliteJourneyVerification.h"
#include "RogueliteRecoveryAudit.h"
#include "RogueliteChallengeAudit.h"
#include "RogueliteInterfaceAudit.h"
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

namespace
{
    int32 Cases = 0, Failures = 0, ReloadStage = 0;
    FGuid WithdrawnRun;
    bool DefeatLoggedOnce(const URogueliteJourney& Journey)
    {
        const auto& Rows=Journey.Profile.History;
        if (Rows.Num()!=(WithdrawnRun.IsValid()?2:1) || Rows[0].Id!=Journey.Active.Id ||
            Rows[0].Outcome!=TEXT("救援撤回")) return false;
        return !WithdrawnRun.IsValid() || (Rows[1].Id==WithdrawnRun && Rows[1].Outcome==TEXT("主动撤回") &&
            Rows[1].Earned==29 && Journey.Profile.Points==29 && Rows[0].Earned==0);
    }
    void Key(ARoguelitePlayerController& PC, FKey Key, bool Down)
    {
        PC.PlayerInput->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,Key,
            Down ? IE_Pressed : IE_Released,Down ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
    }
    void TapJourney(FKey Code)
    {
        auto& App=FSlateApplication::Get();
        const FKeyEvent Event(Code,FModifierKeysState(),0,false,0,0);
        App.ProcessKeyDownEvent(Event);
        App.ProcessKeyUpEvent(Event);
    }
    void Place(ARoguelitePlayerCharacter& Hero, FVector Floor)
    {
        Hero.GetCharacterMovement()->StopMovementImmediately();
        Hero.SetActorLocation(Floor + FVector(0,0,Hero.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3), false, nullptr, ETeleportType::TeleportPhysics);
    }
}

ARogueliteJourneyVerification::ARogueliteJourneyVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}
void ARogueliteJourneyVerification::Check(bool Passed, const TCHAR* Message)
{
    ++Cases; if (!Passed) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_P1 %s phase=%d %s"), Passed ? TEXT("PASS") : TEXT("FAIL"), Phase, Message);
}
void ARogueliteJourneyVerification::Next(int32 Step, double Delay)
{ Phase = Step; ReadyAt = FPlatformTime::Seconds()+Delay; }
void ARogueliteJourneyVerification::Shot(const TCHAR* Name)
{
    FString Directory;
    if (FParse::Value(FCommandLine::Get(),TEXT("capturefolder="),Directory))
        FScreenshotRequest::RequestScreenshot(Directory / (FString(Name)+TEXT(".png")), true, false);
}
void ARogueliteJourneyVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
    if (FParse::Param(FCommandLine::Get(),TEXT("speciesaudit"))) { TickPracticeAudit(); return; }
    int32 Process=INDEX_NONE;
    if (FParse::Value(FCommandLine::Get(),TEXT("interfaceaudit="),Process))
    {
        InterfaceAudit::Tick(GetWorld(),Process);
        return;
    }
    if (FParse::Value(FCommandLine::Get(),TEXT("challengeaudit="),Process))
    {
        ChallengeAudit::Tick(GetWorld(),Process);
        return;
    }
    if (FParse::Value(FCommandLine::Get(),TEXT("recoveryaudit="),Process))
    {
        RecoveryAudit::Tick(GetWorld(),Process);
        return;
    }
#endif
    const double Now = FPlatformTime::Seconds();
    if (!Started) { Started=Now; ReadyAt=Now+2; }
    const bool bEnding=FParse::Param(FCommandLine::Get(),TEXT("endingaudit"));
    if (Now-Started>(bEnding?290:160))
    { Check(false,TEXT("integration timeout")); Phase=99; }
    if (Now<ReadyAt) return;
    auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    auto* PC=Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this,0));
    auto* Hero=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    auto* Journey=RogueJourney::Get(this);
    if (!Mode || !PC || !Hero || !PC->PlayerInput || !Journey) return;
    auto* Dungeon=Mode->GetDungeon();
    const int32 Floor=Dungeon?Dungeon->GetFloorNumber():0;
    const auto ChosenRole=FParse::Param(FCommandLine::Get(),TEXT("gunner")) ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter;
    if (Phase>=60 && Phase<76)
    {
        const int32 Index=(Phase-60)/4;
        static const TCHAR* Facility[]={TEXT("任务台"),TEXT("工坊"),TEXT("档案馆"),TEXT("观景台")};
        const auto KeyCode=PC->Controls.Key(ESurveyAction::Interact,false);
        switch (Phase%4)
        {
        case 0:
        {
            bool bFound=false;
            for (TActorIterator<ARogueliteCampStation> It(GetWorld());It;++It)
            {
                if (It->GetKind()!=Index+3) continue;
                const auto Position=It->GetActorLocation();
                Place(*Hero,Position+FVector(0,Index%2?-221:221,-Position.Z));
                const FRotator Facing(-12,Index%2?90:-90,0);
                PC->SetControlRotation(Facing);
                Hero->SetActorRotation(FRotator(0,Facing.Yaw,0));
                bFound=true;
                break;
            }
            Check(bFound,TEXT("facility has a physical interaction point"));
            Next(Phase+1,.8);
            break;
        }
        case 1:
            Check(Hero->GetNearbyPrompt().Contains(Facility[Index]),TEXT("nearest facility advertises its action"));
            Shot(*FString::Printf(TEXT("camp-site-%d"),Index));
            Key(*PC,KeyCode,true);
            Next(Phase+1,.34);
            break;
        case 2:
            Key(*PC,KeyCode,false);
            Check(PC->IsPaused() && PC->Page && PC->Page->Title==Facility[Index],TEXT("interaction key opens the matching facility"));
            Shot(*FString::Printf(TEXT("camp-menu-%d"),Index));
            Next(Phase+1,.28);
            break;
        default:
            PC->ResumeGame();
            Check(PC->IsGameplayInputAllowed(),TEXT("leaving facility recovers controls"));
            if (Index==3)
            {
                PC->SetControlRotation(FRotator(-15,0,0));
                Hero->SetActorRotation(FRotator::ZeroRotator);
                Next(bEnding?114:54);
            }
            else Next(Phase+1);
        }
        return;
    }
    switch(Phase)
    {
    case 0:
        if (ReloadStage)
        {
            Check(Mode->IsInCamp() && Hero->GetRole()==ChosenRole && Hero->GetGold()==0 && Hero->GetLevel()==1 && Mode->GetKillCount()==0 && Hero->GetRoute()==ERogueRoute::None, TEXT("map reload returns same role to clean camp"));
            Check(Journey->HasLesson(ChosenRole,ERogueLesson::Hit) && Journey->HasLesson(ChosenRole,ERogueLesson::Dash), TEXT("completed onboarding survives return"));
            Check((Journey->Profile.Stories&1u)!=0 && Journey->Profile.Blueprints!=0 && !Journey->Profile.Saved.Exists(),
                TEXT("return preserves stone wedge and free blueprint without a stale checkpoint"));
            if (ReloadStage==1) { PC->DepartCamp(); Next(40,1); }
            else { Shot(TEXT("returned-camp")); Next(101,.72); }
            break;
        }
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Main,TEXT("normal title entry"));
        if (!Journey->Profile.bIntroduced)
        {
            Check(PC->Page && !PC->Page->bTitle,TEXT("first run offers accessible setup"));
            Shot(TEXT("first-run")); Next(51,.7);break;
        }
        Shot(TEXT("title"));Next(52,.7);break;
    case 51:
        TapJourney(EKeys::Enter);
        Check(Journey->Profile.bIntroduced && PC->Page && PC->Page->bTitle,TEXT("setup accepted through Slate"));
        Shot(TEXT("title"));Next(52,.7);break;
    case 52:
        if (FSlateApplication::IsInitialized())
        {
            TapJourney(ChosenRole==ERogueliteRole::Gunner ? EKeys::Two : EKeys::One); TapJourney(EKeys::Enter);
        }
        else { Check(false,TEXT("Slate available for title input")); Next(99); break; }
        Next(1,1); break;
    case 1:
        Check(Mode->IsInCamp() && !Mode->IsRunStarted() && PC->IsGameplayInputAllowed(),TEXT("title opens playable camp without starting combat"));
        Check(Hero->GetRole()==ChosenRole,TEXT("title role honored")); Shot(TEXT("camp"));
        Before=Hero->GetActorLocation(); Key(*PC,EKeys::W,true); Next(2,.5); break;
    case 2:
        Key(*PC,EKeys::W,false);
        Check(FVector::Dist2D(Before,Hero->GetActorLocation())>80,TEXT("real W moves in camp"));
        Key(*PC,EKeys::LeftShift,true); Next(3,.4); break;
    case 3:
        Key(*PC,EKeys::LeftShift,false);
        Check(Hero->GetCompletedDashCount()>0 && Hero->GetStamina()<Hero->GetMaxStamina(),TEXT("real dash spends stamina"));
        Place(*Hero,ARogueliteCamp::Origin()+FVector(-25,0,0));
        PC->SetControlRotation(FRotator(-15,0,0));
        Key(*PC,EKeys::LeftMouseButton,true); Next(4,1); break;
    case 4:
        Key(*PC,EKeys::LeftMouseButton,false);
        Check(Hero->GetLastHitDamage()>0 && Journey->HasLesson(ChosenRole,ERogueLesson::Hit),TEXT("real weapon collision damages practice target"));
        Check(Hero->GetGold()==0 && Hero->GetExperience()==0 && Mode->GetKillCount()==0,TEXT("practice cannot farm gold experience or kills"));
        Shot(TEXT("practice-hit")); Next(ChosenRole==ERogueliteRole::Gunner ? 46 : 44,.5); break;
    case 46:
        for(TActorIterator<ARogueliteEnemy> It(GetWorld());It;++It)
            if(It->IsTrainingDummy() && FVector::Dist2D(It->GetActorLocation(),ARogueliteCamp::Origin())<1800)
            { PC->SetControlRotation(Hero->ViewRotationTo(It->GetHeadAimPoint())); break; }
        Key(*PC,EKeys::RightMouseButton,true); Next(47,.4); break;
    case 47:
        Key(*PC,EKeys::LeftMouseButton,true); Next(48,.6); break;
    case 48:
        Key(*PC,EKeys::LeftMouseButton,false); Key(*PC,EKeys::RightMouseButton,false);
        Check(Journey->HasLesson(ChosenRole,ERogueLesson::Aim),TEXT("aim lesson requires an actual aimed hit"));
        Key(*PC,EKeys::R,true); Next(49,2); break;
    case 49:
        Key(*PC,EKeys::R,false);
        Check(!Hero->IsReloading() && Hero->GetMagazineAmmo()==Hero->GetMagazineCapacity() && Journey->HasLesson(ChosenRole,ERogueLesson::Reload),TEXT("real reload completes lesson and magazine"));
        Next(44); break;
    case 44:
        Key(*PC,EKeys::C,true);
        Next(55,.38); break;
    case 55:
        Key(*PC,EKeys::C,false);
        Check(Hero->GetSkillCooldownRemaining()>0,TEXT("skill uses the physical input binding and starts cooldown"));
        Check(!Hero->IsBurstUnlocked(),TEXT("new slot cannot spend burst early"));
        Shot(TEXT("practice-skill"));
        Key(*PC,EKeys::V,true);
        Next(56,.32); break;
    case 56:
        Key(*PC,EKeys::V,false);
        Check(Hero->GetBurstRemaining()<=0 && Hero->GetCombatFeedback().Contains(TEXT("守卫")),TEXT("locked burst explains the milestone"));
        FrozenTime=Hero->GetSkillCooldownRemaining();
        PC->ShowPauseMenu(); Shot(TEXT("pause"));Next(45,.2); break;
    case 45:
        Check(FMath::IsNearlyEqual(FrozenTime,double(Hero->GetSkillCooldownRemaining()),.025),TEXT("skill cooldown freezes with the world"));
        FrozenTime=GetWorld()->GetTimeSeconds(); Next(5,.5); break;
    case 5:
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Pause && !PC->IsGameplayInputAllowed() && FMath::IsNearlyEqual(FrozenTime,GetWorld()->GetTimeSeconds()),TEXT("camp pause freezes gameplay"));
        PC->ShowSettings(); PC->BackFromSettings(); PC->ResumeGame();
        Check(PC->IsGameplayInputAllowed(),TEXT("settings returns through pause to camp"));
        for(TActorIterator<ARogueliteCampStation> It(GetWorld());It;++It)
            if(It->GetKind()==(ChosenRole==ERogueliteRole::Swordfighter ? 1 : 0))
            { Place(*Hero,It->GetActorLocation()+FVector(-160,0,-It->GetActorLocation().Z)); break; }
        Key(*PC,EKeys::E,true); Next(6,.3); break;
    case 6:
        Key(*PC,EKeys::E,false);
        Check(Hero->GetRole()!=ChosenRole,TEXT("rack interaction changes role"));
        for(TActorIterator<ARogueliteCampStation> It(GetWorld());It;++It)
            if(It->GetKind()==(ChosenRole==ERogueliteRole::Swordfighter ? 0 : 1))
            { Place(*Hero,It->GetActorLocation()+FVector(-160,0,-It->GetActorLocation().Z)); break; }
        Key(*PC,EKeys::E,true); Next(7,.3); break;
    case 7:
        Key(*PC,EKeys::E,false); Check(Hero->GetRole()==ChosenRole,TEXT("rack can switch back"));
        Check(Journey->Profile.Setup.Role==int32(ChosenRole) && Journey->Profile.Setup.Weapon[int32(ChosenRole)]==Hero->GetWeaponIndex(),
            TEXT("rack and departure loadout agree"));
        Next(60);break;
    case 114:
    {
        const int32 Other=1-int32(ChosenRole);
        RogueUI::Workshop(*PC,Other*9);
        Check(PC->Page && PC->Page->Focus==Other*9 && PC->Page->WeaponSketch.Num()==18 && PC->Page->WeaponOrigin.Num()==18,
            TEXT("workshop offers schematics for all eighteen usable forms"));
        Shot(TEXT("workshop-other")); Next(115,.42); break;
    }
    case 115:
        PC->FocusPage(17);
        Shot(TEXT("workshop-rifle")); Next(116,.42); break;
    case 116:
        PC->FocusPage(4);
        Shot(TEXT("workshop-dagger")); Next(117,.42); break;
    case 117:
        PC->FocusPage((1-int32(ChosenRole))*9); TapJourney(EKeys::Enter);
        if (!PC->Page || PC->Page->Focus!=1 || !PC->Page->Items.IsValidIndex(1))
        { Check(false,TEXT("workshop could not open the known family")); Next(99);break; }
        Check(PC->Page->Items[1].bEnabled,TEXT("the basic weapon is free to try"));
        TapJourney(EKeys::Enter); Next(118,.75); break;
    case 118:
        Check(PC->IsGameplayInputAllowed() && Hero->IsTryingWeapon() && Hero->GetRole()!=ChosenRole &&
            Journey->Profile.Setup.Role==int32(ChosenRole) && Journey->CampRole==ChosenRole,
            TEXT("cross-role tryout only changes the practice body"));
        Place(*Hero,ARogueliteCamp::Origin()+FVector(830,0,0));
        Key(*PC,EKeys::E,true); Next(119,.47); break;
    case 119:
        Key(*PC,EKeys::E,false);
        if (!PC->Page || PC->Page->Title!=TEXT("结束试用并出发？"))
        { Check(false,TEXT("gate bypassed tryout confirmation")); Next(99);break; }
        Check(Mode->IsInCamp() && PC->Page->Focus==0 && PC->IsPaused(),
            TEXT("gate offers to retain the trial and shows the stored loadout"));
        Shot(TEXT("trial-gate")); Next(120,.42); break;
    case 120:
        TapJourney(EKeys::Escape);
        Check(Mode->IsInCamp() && Hero->IsTryingWeapon() && PC->IsGameplayInputAllowed(),
            TEXT("cancelling departure keeps the trial in progress"));
        Next(121,.4); break;
    case 121:
        Key(*PC,EKeys::E,true); Next(122,.44); break;
    case 122:
        Key(*PC,EKeys::E,false);
        if (!PC->Page || PC->Page->Title!=TEXT("结束试用并出发？"))
        { Check(false,TEXT("gate confirmation did not reopen")); Next(99);break; }
        PC->FocusPage(1); TapJourney(EKeys::Enter); Next(8,1); break;
    case 123:
    {
        FVector At=FVector::ZeroVector;
        if (!Dungeon->GetStoryAnchor(0,At)) {Check(false,TEXT("missing entry note"));Next(99);break;}
        At.Z=Dungeon->GetRooms()[0].Center.Z;
        const auto Toward=(Dungeon->GetRooms()[0].Center-At).GetSafeNormal2D();
        Place(*Hero,At+Toward*265);
        Next(124,.68); break;
    }
    case 124:
        Check(Journey->KnowsNote(1,0) && !Journey->KnowsNote(1,7) && !Journey->KnowsNote(4,0),
            TEXT("visiting one letter does not unlock unseen locations"));
        Next(10,.25);break;
    case 125:
        TapJourney(EKeys::Escape);
        Check(PC->Page && PC->Page->Title==TEXT("档案馆") && PC->Page->Focus==7,
            TEXT("reading a letter returns to the same archive entry"));
        PC->FocusPage(0); Next(126,.25);break;
    case 54:
        Place(*Hero,ARogueliteCamp::Origin()+FVector(830,0,0));
        Key(*PC,EKeys::E,true); Next(8,1); break;
    case 8:
        Key(*PC,EKeys::E,false);
        Check(Mode->IsRunStarted() && !Mode->IsInCamp() && Dungeon->GetFloorNumber()==1,TEXT("gate starts formal first region"));
        Check(Hero->GetGold()==0 && Hero->GetAcceptedAttackCount()==0,TEXT("practice resources and attacks reset on departure"));
        { int32 Dummies=0; for(TActorIterator<ARogueliteEnemy> It(GetWorld());It;++It)
            Dummies+=It->IsTrainingDummy() && FVector::Dist2D(It->GetActorLocation(),ARogueliteCamp::Origin())<1800;
          Check(Dummies==0,TEXT("camp dummies removed from campaign")); }
        Check(Journey->Profile.Saved.Exists() && Journey->Profile.Saved.Record.Room==0,TEXT("departure recorded immediately at a safe start"));
        Check(!Hero->IsTryingWeapon() && Hero->GetRole()==ChosenRole && Journey->Active.Setup.Role==int32(ChosenRole)
            && Hero->GetWeaponIndex()==Journey->Active.Setup.Weapon[int32(ChosenRole)],TEXT("departure restores the stored role and family"));
        Next(bEnding?123:10,1); break;
    case 10:
        if (!Dungeon->ValidateNavigation() || !Dungeon->GetRooms().IsValidIndex(RoomId)) break;
        Place(*Hero,Dungeon->GetRooms()[RoomId].Center);
        Next(11,.5); break;
    case 11:
    {
        const auto& Room=Dungeon->GetRooms()[RoomId];
        // This fixture checks state transitions, not player combat skill or difficulty.
        for (const auto& Enemy:Room.Enemies) if(Enemy.IsValid() && Enemy->IsAlive()) Enemy->ReceiveDamage(100000,Hero);
        const bool bFirst=RoomId==1 && Floor==1;
        if (!Room.RewardChest.IsValid() || (Room.State!=ERogueliteRoomState::Cleared &&
            !(bFirst && Room.State==ERogueliteRoomState::Opening))) break;
        if (!bFirst) Check(Room.RewardCount==1,TEXT("room completion produces exactly one reward"));
        const FVector Approach(-134,82,0);
        Place(*Hero,Room.RewardChest->GetActorLocation()+Approach);
        Hero->SetActorRotation((-Approach).Rotation());
        PC->SetControlRotation(FRotator(-19,0,0));
        if (bFirst) Next(57,.215);
        else Next(12,.8);
        break;
    }
    case 57:
        Shot(TEXT("chest-rise")); Next(58,.48); break;
    case 58:
        Check(Dungeon->GetRooms()[1].State==ERogueliteRoomState::Cleared &&
            Dungeon->GetRooms()[1].RewardCount==1 && Dungeon->GetRooms()[1].RewardChest.IsValid(),
            TEXT("first room clears while its single chest rises"));
        Shot(TEXT("chest-prompt")); Next(12,.28); break;
    case 12:
        Key(*PC,EKeys::E,true); Next(13,.12); break;
    case 13:
        Key(*PC,EKeys::E,false);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Choice && PC->IsPaused(),TEXT("reward opens a paused selection before committing"));
        if(Floor==1 && RoomId==1) Shot(TEXT("route-choice"));
        if(Floor==1 && RoomId==2) Shot(TEXT("advance-choice"));
        if(Floor==1 && RoomId==4) Shot(TEXT("guardian-chest"));
        if(Floor==2 && RoomId==2) Shot(TEXT("circuit-comparison"));
        Next(53,.6); break;
    case 53:
        TapJourney(EKeys::Enter);
        if (PC->GetMenuScreen()==ERogueliteMenuScreen::Choice) TapJourney(EKeys::Enter);
        if (RoomId==1 && Floor==1) Next(59,.79);
        else Next(14,2);
        break;
    case 59:
        Shot(TEXT("chest-open")); Next(14,1.21); break;
    case 14:
        Check(Journey->Profile.Saved.Exists() && Journey->Profile.Saved.Record.Room==RoomId && Dungeon->IsRewardClaimed(RoomId),
            TEXT("safe snapshot and lid grant agree on room"));
        if (Floor>1)
        {
            if (RoomId<4) { ++RoomId; Next(10); }
            else
            {
                Check(PC->Page && PC->GetMenuScreen()==ERogueliteMenuScreen::Page &&
                    Dungeon->GetWedgeCount()==Floor && Dungeon->IsRegionExitReady(),
                    TEXT("chapter waits for the guardian reward and exit"));
                Shot(Floor==2?TEXT("second-chapter"):TEXT("third-chapter"));
                Next(80,.41);
            }
            break;
        }
        if(RoomId==1) Check(Hero->GetRoute()==(ChosenRole==ERogueliteRole::Swordfighter ? ERogueRoute::Sweep : ERogueRoute::Precision),TEXT("free first chest grants selected route"));
        if(RoomId==2) Check(Hero->GetAdvance()==1 && Hero->IsWeaponUnlocked(ChosenRole==ERogueliteRole::Swordfighter ? 1 : 4),TEXT("second chest grants advance and weapon access"));
        if (RoomId==1)
        {
            Key(*PC,EKeys::Tab,true);
            Next(30,.23);
        }
        else if(RoomId<4) { ++RoomId; Next(10); }
        else
        {
            Check(Dungeon->IsAwaitingRegionChoice() && PC->GetMenuScreen()==ERogueliteMenuScreen::RegionComplete,TEXT("first guardian opens region summary after loot commits"));
            Check(Dungeon->GetFloorNumber()==1 && PC->IsPaused(),TEXT("region choice does not silently advance or tick"));
            Shot(TEXT("first-region-complete")); Next(20,1);
        }
        break;
    case 30:
        Key(*PC,EKeys::Tab,false);
        Check(PC->IsRoomMapVisible() && PC->IsPaused() && PC->MapSelection==RoomId,TEXT("map opens at current room and pauses the simulation"));
        FrozenTime=GetWorld()->GetTimeSeconds();
        Key(*PC,EKeys::Right,true);
        Next(31,.22); break;
    case 31:
        Key(*PC,EKeys::Right,false);
        Check(PC->MapSelection!=RoomId && Dungeon->GetRooms().IsValidIndex(PC->MapSelection),TEXT("map keyboard selects an accessible revealed neighbor"));
        Key(*PC,EKeys::Gamepad_FaceButton_Bottom,true);
        Next(32,.24); break;
    case 32:
        Key(*PC,EKeys::Gamepad_FaceButton_Bottom,false);
        Check(PC->PinnedRoom==PC->MapSelection && PC->UsingPad() && PC->IsPaused(),TEXT("virtual gamepad accepts the keyboard selection and pins a route"));
        Check(FMath::IsNearlyEqual(double(GetWorld()->GetTimeSeconds()),FrozenTime,.001),TEXT("switching devices on map does not advance combat time"));
        Shot(TEXT("map-pin"));
        Key(*PC,EKeys::Gamepad_FaceButton_Right,true);
        Next(33,.22); break;
    case 33:
        Key(*PC,EKeys::Gamepad_FaceButton_Right,false);
        Check(!PC->IsRoomMapVisible() && PC->IsGameplayInputAllowed() && PC->PinnedRoom!=INDEX_NONE,TEXT("gamepad close retains pin and releases movement"));
        Shot(TEXT("map-trail"));
        ++RoomId; Next(10); break;
    case 20:
        if (FParse::Param(FCommandLine::Get(),TEXT("p1return")))
        { WithdrawnRun=Journey->Active.Id; ReloadStage=1; PC->ReturnToCamp(); Next(98); }
        else
        {
            TapJourney(EKeys::Escape);
            Next(21,.28);
        }
        break;
    case 21:
        Check(!Dungeon->IsAwaitingRegionChoice() && Dungeon->GetFloorNumber()==1 && PC->IsGameplayInputAllowed(),
            TEXT("cancel stays in first region and restores gameplay"));
        Place(*Hero,RogueRegion::ServicePoint(Dungeon->GetRooms()[4]));
        Next(22,.34); break;
    case 22:
        Key(*PC,EKeys::E,true);
        Next(23,.25); break;
    case 23:
        Key(*PC,EKeys::E,false);
        Check(Dungeon->IsAwaitingRegionChoice() && PC->GetMenuScreen()==ERogueliteMenuScreen::RegionComplete &&
            Dungeon->GetRooms()[4].RewardCount==1 && Dungeon->GetWedgeCount()==1,
            TEXT("golden exit reopens first region summary without a second grant"));
        PC->ContinueAdventure(); PC->ContinueAdventure();
        Check(Dungeon->GetFloorNumber()==2 && !Dungeon->IsAwaitingRegionChoice() && PC->IsGameplayInputAllowed(),TEXT("continue is idempotent and enters second region"));
        Check(Hero->GetRoute()!=ERogueRoute::None && Hero->GetAdvance()==1,TEXT("continue retains build"));
        Next(40,1); break;
    case 40:
        if (bEnding) { RoomId=1; Next(10); break; }
        Hero->ReceiveEnemyHit(10000); Next(41,.45); break;
    case 41:
        Check(Mode->IsRunOver() && PC->GetMenuScreen()==ERogueliteMenuScreen::Cinematic && PC->IsPaused() &&
            DefeatLoggedOnce(*Journey) && !Journey->Profile.Saved.Exists(),
            TEXT("rescue starts only after recording defeat once"));
        Shot(TEXT("last-hit")); Next(43,.96); break;
    case 43:
        Shot(TEXT("rescue-hook")); Next(77,.72); break;
    case 77:
        Shot(TEXT("rescue-lift")); Next(78,.21); break;
    case 78:
        if (ChosenRole==ERogueliteRole::Gunner) TapJourney(EKeys::Gamepad_FaceButton_Right);
        Next(79,ChosenRole==ERogueliteRole::Gunner?.33:1.6);break;
    case 79:
        Check(Mode->IsRunOver() && !Mode->DidWin() && PC->GetMenuScreen()==ERogueliteMenuScreen::Result,TEXT("defeat opens actionable result"));
        Check(PC->GetViewTarget()==Hero && Hero->GetActorEnableCollision() && PC->IsPaused() &&
            DefeatLoggedOnce(*Journey),TEXT("rescue restores the pawn and leaves the ledger alone"));
        Shot(TEXT("defeat")); Next(42,.64); break;
    case 42:
    {
        const int32 Goal=RogueProfile::TideGoal(Hero->GetRoute());
        if (Goal!=INDEX_NONE)
        {
            const int32 Row=bEnding ? 7 : 6;
            PC->FocusPage(Row);
            const auto& Original=Journey->Active;
            const int32 Prior=Original.Setup.Goal;
            const int32 Count=Journey->Profile.History.Num();
            const bool bAvailable=PC->Page && PC->Page->Items.IsValidIndex(Row) &&
                PC->Page->Items[Row].Title.Contains(TEXT("下次目标"));
            Check(bAvailable,TEXT("result offers the actual route as a next objective"));
            if (!bAvailable) { Next(113); break; }
            TapJourney(EKeys::Enter);
            FExpeditionProfile Reopened;
            const bool bRead=FRogueProfileStore().Read(Journey->Slot,Reopened)==FRogueProfileStore::ELoad::Ready;
            Check(bRead && Reopened.Setup.Goal==Goal && Journey->Profile.Setup.Goal==Goal &&
                Reopened.History.Num()==Count && Count>0 && Reopened.History[0].Setup.Goal==Prior &&
                Reopened.History[0].Id==Original.Id && Original.Setup.Goal==Prior,
                TEXT("tracking a next-run action never rewrites history or grants progress"));
            Shot(TEXT("next-goal"));
        }
        Next(113,.37); break;
    }
    case 113:
    {
        PC->FocusPage(4);
        TapJourney(EKeys::Enter);
        Check(PC->Page && PC->Page->Title==TEXT("档案馆"),TEXT("the result opens this profile's archive"));
        if (bEnding)
        {
            PC->FocusPage(7);TapJourney(EKeys::Enter);
            FExpeditionProfile Readback;
            Check(PC->Page && PC->Page->Title==TEXT("沿途手记") && PC->Page->Items.Num()==9 &&
                PC->Page->Items[0].Title.Contains(TEXT("石牌上的炭画")) &&
                FRogueProfileStore().Read(Journey->Slot,Readback)==FRogueProfileStore::ELoad::Ready &&
                (Readback.FieldNotes&1)!=0,TEXT("ending keeps a readable field journal on disk"));
            Shot(TEXT("archive-letter"));Next(125,.45);break;
        }
        Next(126,.2);break;
    }
    case 126:
    {
        TapJourney(EKeys::Enter);
        const int32 Index=int32(bEnding?ERogueliteEnemyType::ZeroCore:ERogueliteEnemyType::Guard);
        Check(PC->Page && PC->Page->Title==TEXT("生物与机关") && PC->Page->Items.IsValidIndex(Index) &&
            PC->Page->Items[Index].bEnabled,TEXT("a previously fought guardian unlocks its practice entry"));
        if (!PC->Page || !PC->Page->Items.IsValidIndex(Index) || !PC->Page->Items[Index].bEnabled)
        { Next(99); break; }
        PC->FocusPage(Index);
        Shot(TEXT("practice-index")); Next(104,.37);break;
    }
    case 104:
        ReloadStage=2; TapJourney(EKeys::Enter); Next(98); break;
    case 101:
    {
        auto* Partner=Journey->PracticeTarget.Get();
        Check(Mode->IsInCamp() && PC->IsGameplayInputAllowed() && Partner && Partner->IsSpeciesPreview() &&
            Partner->IsTrainingDummy() && Partner->GetEnemyType()==(bEnding?ERogueliteEnemyType::ZeroCore:ERogueliteEnemyType::Guard) &&
            !Partner->GetPracticePrompt().IsEmpty(),TEXT("archive choice survives travel and shows a safe boss rehearsal"));
        if (!Partner) { Next(99); break; }
        FrozenTime=Hero->GetHealth()+Hero->GetShield();
        RoomId=Journey->Profile.Points;
        Locks=Journey->Profile.History.Num();
        Shot(TEXT("practice-boss"));
        Next(102,2.32); break;
    }
    case 102:
    {
        Check(FMath::IsNearlyEqual(FrozenTime,double(Hero->GetHealth()+Hero->GetShield()),.001) &&
            Hero->GetGold()==0 && Hero->GetExperience()==0 && Mode->GetKillCount()==0 &&
            Journey->Profile.History.Num()==Locks && Journey->Profile.Points==RoomId,
            TEXT("a complete boss telegraph costs no shield or health and awards no progression"));
        Next(bEnding?105:110); break;
    }
    case 105:
    {
        ARogueliteEnemy* Mark=nullptr;
        for (TActorIterator<ARogueliteEnemy> It(GetWorld());It;++It)
            if (It->IsDevice() && It->IsTrainingDummy() && It->CanTakeCombatHit() &&
                It->GetOwner()==Journey->PracticeTarget.Get()) { Mark=*It;break; }
        if (!Mark && Now-ReadyAt<14.) break;
        Check(Mark && Journey->PracticeTarget.IsValid() && Journey->PracticeTarget->GetPracticePrompt().Contains(TEXT("楔")),
            TEXT("practice core generates a hittable wedge and describes the live difference"));
        if (!Mark) { Next(110);break; }
        Shot(TEXT("practice-wedge"));
        Before=Mark->GetActorLocation();
        Next(106,.45); break;
    }
    case 106:
    {
        Place(*Hero,FVector(Before.X-163,Before.Y,0));
        Hero->SetActorRotation(FRotator::ZeroRotator);
        PC->SetControlRotation(Hero->ViewRotationTo(Before));
        Next(107,.33);break;
    }
    case 107:
        PC->SetControlRotation(Hero->ViewRotationTo(Before));
        Key(*PC,EKeys::LeftMouseButton,true);
        Next(108,.45);break;
    case 108:
    {
        Key(*PC,EKeys::LeftMouseButton,false);
        auto* Partner=Journey->PracticeTarget.Get();
        Check(Partner && Partner->GetLockedWedges()==1 && Partner->GetBossPhase()==2 && Partner->HasPracticeSuccess() &&
            !Journey->Profile.Saved.Exists() && Journey->Profile.Wins==1 && Hero->GetExperience()==0,
            TEXT("one weapon input advances the rehearsal to phase two without advancing the campaign"));
        Shot(TEXT("practice-response")); Next(109,.64);break;
    }
    case 109:
    {
        RogueUI::Archive(*PC,false,0);
        TapJourney(EKeys::Enter);
        const int32 Index=int32(ERogueliteEnemyType::Stormcaller);
        if (!PC->Page || !PC->Page->Items.IsValidIndex(Index) || !PC->Page->Items[Index].bEnabled)
        { Check(false,TEXT("second guardian is available after victory")); Next(99); break; }
        PC->FocusPage(Index);TapJourney(EKeys::Enter); Next(111,.64);break;
    }
    case 111:
    {
        const auto* Partner=Journey->PracticeTarget.Get();
        const bool Ring=Partner && Partner->GetEnemyType()==ERogueliteEnemyType::Stormcaller &&
            Partner->HasVisibleWarning() && Partner->GetPracticePrompt().Contains(TEXT("环弹"));
        if (!Ring && Now-ReadyAt<15.) break;
        Check(Ring,TEXT("the second guardian demonstrates a ring attack in the camp"));
        if (Ring) Shot(TEXT("practice-ring"));
        Next(110,1.8);break;
    }
    case 110:
    {
        Check(FMath::IsNearlyEqual(FrozenTime,double(Hero->GetHealth()+Hero->GetShield()),.001) &&
            Journey->Profile.Points==RoomId && Mode->GetKillCount()==0,TEXT("rehearsal effects do not harm or reward the player"));
        RogueUI::Archive(*PC,false,0);
        TapJourney(EKeys::Enter);
        PC->FocusPage(int32(ERogueliteEnemyType::Device));
        TapJourney(EKeys::Enter);
        Next(103,.45);break;
    }
    case 103:
    {
        int32 Dummies=0,Leftovers=0;
        for(TActorIterator<ARogueliteEnemy> It(GetWorld());It;++It)
        {
            if (!It->IsTrainingDummy() || FVector::Dist2D(It->GetActorLocation(),ARogueliteCamp::Origin())>1800) continue;
            if (It->IsSpeciesPreview() || It->IsDevice()) ++Leftovers;
            else if (FMath::IsNearlyEqual(FMath::Abs(It->GetActorLocation().Y-ARogueliteCamp::Origin().Y),85.,1.)) ++Dummies;
        }
        Check(PC->IsGameplayInputAllowed() && !Journey->PracticeTarget.IsValid() && !Leftovers && Dummies==2 &&
            Journey->Profile.History.Num()==Locks && Journey->Profile.Points==RoomId,
            TEXT("restoring wooden targets removes the rehearsal and its devices without another transaction"));
        Shot(TEXT("practice-reset"));Next(99,.57);break;
    }
    case 80:
        TapJourney(EKeys::Enter);
        Place(*Hero,RogueRegion::ServicePoint(Dungeon->GetRooms()[4]));
        Next(81,.46); break;
    case 81:
        if (!PC->IsGameplayInputAllowed() || Dungeon->GetInteractionHint().IsEmpty())
        {
            if (Now-ReadyAt>6) { Check(false,TEXT("no usable exit after the chapter")); Next(99); }
            break;
        }
        Key(*PC,EKeys::E,true);Next(82,.27);break;
    case 82:
        Key(*PC,EKeys::E,false);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Choice,TEXT("reached region exit via E"));
        if (PC->GetMenuScreen()!=ERogueliteMenuScreen::Choice) { Next(99);break; }
        TapJourney(EKeys::Enter);
        Check(Dungeon->GetFloorNumber()==Floor+1,TEXT("exit commits one region transition"));
        if (Dungeon->GetFloorNumber()!=Floor+1) { Next(99);break; }
        RoomId=1;Next(Floor==2 ? 10:83,1.2); break;
    case 83:
        Check(Dungeon->IsFinalArena() && !Mode->GetBoss() && Dungeon->GetWedgeCount()==3,TEXT("axis landing is a safe preparation area"));
        Place(*Hero,RogueRegion::ServicePoint(Dungeon->GetRooms()[0]));
        Next(84,.49);break;
    case 84:
        Key(*PC,EKeys::E,true);Next(85,.28);break;
    case 85:
        Key(*PC,EKeys::E,false);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Choice,TEXT("activate core prompt"));
        Shot(TEXT("axis-launch"));Next(86,.42);break;
    case 86:
        TapJourney(EKeys::Enter); Next(87,.67);break;
    case 87:
    {
        if (Mode->IsRunOver())
        {
            Check(Mode->DidWin() && Locks==3 && PC->GetMenuScreen()==ERogueliteMenuScreen::Cinematic &&
                Journey->Profile.Wins==1 && !Journey->Profile.Saved.Exists() && Journey->Profile.History.Num()==1 &&
                Journey->Profile.MaxDepth==1 && (Journey->Profile.Stories&15u)==15u && Journey->Active.Earned==117,
                TEXT("all three locks, chapters, credit and first victory persist before the film"));
            FrozenTime=GetWorld()->GetTimeSeconds();
            Next(90,.16);break;
        }
        auto* Core=Mode->GetBoss();
        if (!IsValid(Core)) break;
        FVector Pad;
        if (Core->GetWedgeTarget(Pad))
        {
            Pad.Z=0;
            Place(*Hero,Pad);
            PC->SetControlRotation(Hero->ViewRotationTo(Core->GetActorLocation()));
            Next(88,.34);break;
        }
        Core->ReceiveDamage(100000,Hero);
        break;
    }
    case 88:
        Key(*PC,EKeys::E,true);
        Next(89,1.33);break;
    case 89:
        Key(*PC,EKeys::E,false);
        if (auto* Core=Mode->GetBoss(); IsValid(Core))
        {
            Check(Core->GetLockedWedges()==Locks+1,TEXT("actual E hold locks one wedge"));
            Locks=Core->GetLockedWedges();
            Shot(*FString::Printf(TEXT("locked-%d"),Locks));
        }
        Next(87,.34);break;
    case 90:
    {
        if (!PC->Page || PC->GetMenuScreen()!=ERogueliteMenuScreen::Cinematic)
        { Check(false,TEXT("ending unexpectedly interrupted"));Next(99);break; }
        static const float Cue[]={.062f,.191f,.314f,.507f,.766f,.948f};
        static const TCHAR* Name[]={TEXT("axis"),TEXT("silence"),TEXT("mill"),TEXT("bridges"),TEXT("helm"),TEXT("chart")};
        if (Locks>=3 && Locks<9 && PC->Page->SceneProgress>=Cue[Locks-3])
        {
            Shot(*(FString(TEXT("ending-"))+Name[Locks-3]));
            ++Locks;
        }
        if (Locks==9) Next(91,.23);
        break;
    }
    case 91:
        if (ChosenRole==ERogueliteRole::Gunner) TapJourney(EKeys::Escape);
        Next(92,ChosenRole==ERogueliteRole::Gunner?.33:1.75);break;
    case 92:
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Result && PC->GetViewTarget()==Hero && PC->IsPaused() &&
            FMath::IsNearlyEqual(FrozenTime,double(GetWorld()->GetTimeSeconds()),.001),TEXT("ending restores frozen result and camera"));
        Shot(TEXT("victory")); Next(93,.38);break;
    case 93:
        TapJourney(EKeys::Enter);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Credits,TEXT("watch credits"));
        Next(94,1.04);break;
    case 94:
        Shot(TEXT("credits"));Next(95,.4);break;
    case 95:
        TapJourney(EKeys::Escape);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Result && Journey->Profile.History.Num()==1,
            TEXT("credits close without repeating the award"));
        PC->FocusPage(3);
        TapJourney(EKeys::Enter);
        Check(Journey->Profile.Favorites.Num()==1 && Journey->Profile.Favorites[0].Id==Journey->Active.Id,
            TEXT("winning loadout saved once to the archive"));
        PC->FocusPage(6);
        TapJourney(EKeys::Enter);
        Check(PC->Page && PC->Page->Route && PC->Page->Route->Stops.Num()>=13 &&
            PC->Page->Route->Stops.Last().Floor==4 && PC->Page->Route->Id==Journey->Active.Id,
            TEXT("route playback uses this expedition's actual rooms through the final axis"));
        if (!PC->Page || !PC->Page->Route) { Next(99);break; }
        TapJourney(EKeys::Right);
        Check(PC->Page && PC->Page->Focus==1 && !PC->Page->bFollowing,TEXT("manual step advances exactly one real stop"));
        TapJourney(EKeys::Enter);
        Check(PC->Page && PC->Page->bFollowing,TEXT("route accepts playback from selected stop"));
        Next(96,1.62);break;
    case 96:
        Check(PC->Page && PC->Page->Route && PC->Page->Focus==2 && PC->Page->bFollowing && PC->IsPaused(),
            TEXT("route advances one stop in the paused results"));
        TapJourney(EKeys::Left);
        Check(PC->Page && PC->Page->Focus==1 && !PC->Page->bFollowing,TEXT("manual step pauses route playback"));
        Shot(TEXT("route-book"));
        Next(97,.31);break;
    case 97:
        TapJourney(EKeys::Escape);
        Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Result && PC->Page && PC->Page->Focus==6 &&
            Journey->Profile.History.Num()==1 && Journey->Profile.Favorites.Num()==1,
            TEXT("leaving route restores the result without writing another receipt"));
        Next(42,.6);break;
    case 98: break; // This world is being replaced.
    case 99:
        UE_LOG(LogTemp,Display,TEXT("JOURNEY_P1 COMPLETE cases=%d failures=%d"),Cases,Failures);
        FPlatformMisc::RequestExitWithStatus(false,Failures ? 1 : 0); Next(100,1000); break;
    default: break;
    }
}
