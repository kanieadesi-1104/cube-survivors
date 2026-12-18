#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace RogueUI
{
    static FString FileSummary(const FExpeditionProfile& Profile)
    {
        return FString::Printf(TEXT("勘测点 %d   ·   清场 %d   ·   首席深层 %d   ·   通关 %d"),Profile.Points,Profile.Rooms,Profile.CompletedDepth,Profile.Wins);
    }

    void Confirm(ARoguelitePlayerController& PC,FString Title,FString Detail,FString Positive,TFunction<void()> Yes,TFunction<void()> No)
    {
        auto P=MakeShared<FExpeditionPage>();
        P->Title=MoveTemp(Title);
        P->Kicker=TEXT("请确认");
        P->Subtitle=TEXT("返回可以保留当前选择");
        P->bDanger=true;
        P->Add(TEXT("返回"),Detail,TEXT("取消"));
        P->Add(MoveTemp(Positive),Detail,TEXT("确认"));
        P->Accept=[Yes,No](int32 I){ if (I) Yes(); else No(); };
        P->Cancel=MoveTemp(No);
        PC.ShowPage(P);
    }

    FPage Home(ARoguelitePlayerController& PC)
    {
        auto P=MakeShared<FExpeditionPage>();
        auto* J=RogueJourney::Get(&PC);
        P->bTitle=true;
        P->Title=TEXT("方块幸存者");
        if (!J) return P;
        const auto& Profile=J->Profile;
        const auto& S=Profile.Saved;
        const bool bResume=S.Exists();
        P->Kicker=FString::Printf(TEXT("档案 %02d    /    勘测 %d    /    通关 %d"),J->Slot+1,Profile.Points,Profile.Wins);
        P->Notes=J->Notice;
        if (bResume) P->Add(TEXT("继续冒险"),FString::Printf(TEXT("%s\n房间 %02d    ·    等级 %d    ·    已击败 %d\n上次保存    %s"),
            *S.Record.Summary(),S.Record.Room,S.Record.Level,S.Record.Kills,*RogueProfile::DisplayTime(S.Record.Time)),
            RogueProfile::Region(S.Record.Floor));
        P->Add(TEXT("开始冒险"),bResume ? TEXT("前往营地重新准备。将先确认是否结束已保存的冒险。") :
            TEXT("沿三条旧路取回定界楔，\n让营地的桥重新接到中央机枢。"),TEXT("回响营地"),!J->bReadOnly);
        P->Add(TEXT("选择档案"),TEXT("三个本地档案，各自保留营地、收藏和一局进行中的冒险。"),FString::Printf(TEXT("%02d  /  03"),J->Slot+1));
        P->Add(TEXT("设置"),TEXT("调整画面、声音、操作、字幕和辅助功能。"));
        P->Add(TEXT("勘探手册"),TEXT("查看当前按键、战斗提示、路线和存档规则。"));
        P->Add(TEXT("退出游戏"),TEXT("关闭游戏。已保存的安全断点会留在本机。"));
        P->Adjust=[&PC](int32,int32)
        {
            PC.SelectMenuRole(PC.GetSelectedMenuRole()==ERogueliteRole::Swordfighter ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
        };
        P->Cancel=[&PC]()
        {
            Confirm(PC,TEXT("退出游戏？"),TEXT("已入账的勘测点和安全断点会保留在此设备上。"),TEXT("退出到桌面"),[&PC](){PC.QuitGame();},[&PC](){PC.ShowMainMenu();});
        };
        P->Accept=[&PC,J,bResume,Quit=P->Cancel](int32 I)
        {
            if (bResume && I==0)
            {
                if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->RestoreAdventure();
                return;
            }
            if (bResume) --I;
            switch (I)
            {
            case 0:
                if (!bResume) PC.BeginAdventure();
                else Confirm(PC,TEXT("结束已保存的冒险？"),J->Profile.Saved.Record.Details()+TEXT("\n\n本次装备、地图和金币将清空。营地与发现的内容全部保留。"),
                    TEXT("结束旧冒险，进入营地"),[&PC,J](){if (J->DiscardSnapshot()) PC.BeginAdventure();else PC.ShowMainMenu();},[&PC](){PC.ShowMainMenu();});
                break;
            case 1: Slots(PC); break;
            case 2: PC.ShowSettings(); break;
            case 3: Tips(PC,[&PC](){PC.ShowMainMenu();});break;
            case 4: Quit();break;
            }
        };
        if (J->bReadOnly) P->Focus=1;
        return P;
    }

    void Slots(ARoguelitePlayerController& PC)
    {
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("方块幸存者    /    本地存档");
        P->Title=TEXT("选择档案");
        P->Subtitle=TEXT("切换档位保留原档。每档保留最近的安全断点和上一份通过校验的备份。");
        P->Focus=J->Slot;
        using E=FRogueProfileStore::ELoad;
        for (int32 I=0;I<RogueProfile::Slots;++I)
        {
            FExpeditionProfile Record;
            const auto Loaded=J->Store.Read(I,Record);
            const bool bSafe=Loaded!=E::Damaged && Loaded!=E::Incompatible;
            FString Label=FString::Printf(TEXT("档案    %02d"),I+1);
            FString Info=FileSummary(Record)+TEXT("\n\n上次保存    ")+RogueProfile::DisplayTime(Record.Modified);
            if (Record.Saved.Exists()) Info+=TEXT("\n")+Record.Saved.Record.Summary();
            FString Tag=I==J->Slot?TEXT("当前"):Record.Saved.Exists()?TEXT("冒险中"):TEXT("营地");
            if (Loaded==E::Empty) { Tag=TEXT("新档"); Info=TEXT("从回响营地开始新旅程。"); }
            if (Loaded==E::Recovered) { Tag=TEXT("可恢复"); Info+=TEXT("\n将从备份恢复。"); }
            if (!bSafe) { Tag=TEXT("已保护"); Info=Loaded==E::Damaged?TEXT("记录已损坏，保留原文件。"):TEXT("存档来自更高版本。"); }
            P->Add(Label,Info,Tag,bSafe);
        }
        P->Accept=[&PC,J](int32 I)
        {
            J->SelectSlot(I);
            PC.SelectMenuRole(J->CampRole);
            PC.ShowMainMenu();
        };
        P->Cancel=[&PC](){ PC.ShowMainMenu(); };
        PC.ShowPage(P);
    }

    FPage Pause(ARoguelitePlayerController& PC)
    {
        auto P=MakeShared<FExpeditionPage>();
        const auto* GM=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* J=RogueJourney::Get(&PC);
        const bool bCamp=GM && GM->IsInCamp();
        const auto* D=GM ? GM->GetDungeon():nullptr;
        const bool bSafe=bCamp || (D && D->IsSafeToSave());
        P->Kicker=TEXT("方块幸存者    /    已暂停");
        P->Title=bCamp?TEXT("回响营地"):D ? D->GetFloorName() : TEXT("勘探途中");
        P->Subtitle=J && !J->Notice.IsEmpty()?J->Notice:bCamp && J ? FileSummary(J->Profile) :
            FString::Printf(TEXT("用时  %s     击败  %d     种子  %d"),GM ? *GM->GetRunClock():TEXT(""),GM?GM->GetKillCount():0,GM?GM->GetRunSeed():0);
        P->Add(TEXT("继续"),bCamp ? TEXT("走向金色石门出发。通过营地设施也可以直接选择任务和起手装备。") :
            D ? D->GetObjectiveText() : TEXT("继续冒险"),TEXT("返回"));
        P->Add(bCamp?TEXT("营地设施"):TEXT("本局构筑"),bCamp ? TEXT("任务台、工坊、档案馆与观景台。") :
            TEXT("查看武器、路线、回路、遗物与实际运行数值。安全地点可调整回路的触发顺序。"));
        P->Add(TEXT("勘探手册"),TEXT("当前按键、地图图例、职业动作、区域危险和存档规则。"));
        P->Add(TEXT("设置"),TEXT("画面、声音、操作、字幕与辅助。设置会跨档位保留。"));
        P->Add(bCamp?TEXT("返回标题"):bSafe?TEXT("保存并返回标题"):TEXT("从断点退出"),
            bSafe?TEXT("写入本地档案，返回标题画面。"):TEXT("当前正在战斗或位于通道，将保留上个安全节点。尚未完成的房间需要重新进行。"),bSafe?TEXT("安全"):TEXT("需确认"));
        if (!bCamp && J && J->IsRecording()) P->Add(TEXT("主动撤回"),TEXT("结束本次冒险，保留图鉴、勘测点与蓝图。"),TEXT("需确认"));
        P->Accept=[&PC,bCamp](int32 I)
        {
            switch (I)
            {
            case 0: PC.ResumeGame();break;
            case 1: if (bCamp) Camp(PC);else Build(PC);break;
            case 2: Tips(PC,[&PC](){PC.ShowPauseMenu();});break;
            case 3: PC.ShowSettings();break;
            case 4: PC.RequestQuitToTitle();break;
            case 5: PC.RequestRetreat();break;
            }
        };
        P->Cancel=[&PC](){PC.ResumeGame();};
        return P;
    }
    FPage Region(ARoguelitePlayerController& PC)
    {
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("第一章    /    石楔已归位");
        P->Title=TEXT("门后的名字");
        const auto& R=J->Active;
        P->Subtitle=FString::Printf(TEXT("%s   ·   击败 %d   ·   路线触发 %d   ·   勘测 +%d"),
            *RogueProfile::Duration(R.Seconds),R.Kills,R.Triggers,R.Earned);
        FString Bonus;
        if (J->LatestUnlock>=0) Bonus=TEXT("\n工坊新蓝图    ")+ARoguelitePlayerCharacter::WeaponLabel(J->LatestUnlock/3,J->LatestUnlock%3);
        const auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        int32 Chests=0, Prizes=0;
        if (const auto* Dungeon=Mode?Mode->GetDungeon():nullptr)
        {
            for (const auto& Room:Dungeon->GetRooms())
            {
                Chests+=Room.bRewardGranted && !Dungeon->IsRewardClaimed(Room.Id);
                Prizes+=Room.EventState==ERogueEventState::Prize;
            }
        }
        const FString Pending=Chests || Prizes ?
            FString::Printf(TEXT("还有 %d 个宝箱、%d 份事件奖励未领。"),Chests,Prizes) : TEXT("已发现的奖励均已领取。");
        const FString Exit=Pending+TEXT("离开后无法返回本区。");
        P->Add(TEXT("前往潮汐回廊"),TEXT("守卫放下了盾。大门背面刻满熟悉的名字，每个名字旁都画着一间小屋。\n\n记录员  ·  “它在守着我们回家的路。”\n\n保留当前装备与资源。职业爆发已开放。")+Bonus+TEXT("\n\n")+Exit,TEXT("继续"));
        P->Add(TEXT("查看本区构筑"),R.Details(),TEXT("复盘"));
        P->Add(TEXT("保存并返回标题"),TEXT("下次从石楔出口继续，保留当前冒险的装备与资源。"));
        P->Add(TEXT("结束冒险，回营地"),TEXT("保留首区勘测收入与新蓝图，营地可以试用新技能。结束后将清空本局装备。")+Bonus,TEXT("需确认"));
        P->Add(TEXT("留在本区"),Pending+TEXT("\n\n可以回头探索支路。准备好后，在古门禁地的金纹出口再次打开本页。"),TEXT("探索"));
        auto Stay=[&PC,J]()
        {
            auto* GM=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
            if (!GM || !GM->GetDungeon()) return;
            J->StoryPending=-1;
            GM->GetDungeon()->StayInRegion();
            PC.ResumeGame();
        };
        P->Accept=[&PC,J,Stay](int32 I)
        {
            J->StoryPending=-1;
            if (I==0) PC.ContinueAdventure();
            else if (I==1)
            {
                auto Q=MakeShared<FExpeditionPage>();
                Q->Kicker=TEXT("石门遗迹    /    安全断点");
                Q->Title=TEXT("首区复盘");
                Q->Add(TEXT("返回区域结算"),J->Active.Details());
                Q->Accept=[&PC](int32){PC.ShowRegionComplete();};
                Q->Cancel=[&PC](){PC.ShowRegionComplete();};
                PC.ShowPage(Q);
            }
            else if (I==2) PC.RequestQuitToTitle();
            else if (I==3) PC.RequestRetreat();
            else Stay();
        };
        P->Cancel=Stay;
        return P;
    }

    FPage Result(ARoguelitePlayerController& PC)
    {
        auto P=MakeShared<FExpeditionPage>();
        auto* J=RogueJourney::Get(&PC);
        if (!J) return P;
        const auto& R=J->Active;
        const auto* GM=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const bool bWin=GM && GM->DidWin();
        const bool bEnd=bWin && R.Floor==4;
        const bool bStar=J->Profile.Favorites.ContainsByPredicate([&R](const auto& It){ return R.Id==It.Id; });
        P->Kicker=FString::Printf(TEXT("%s    /    深层 %d    /    %s"),*RogueProfile::ChallengeName(R.Setup.Challenge),R.Setup.Depth,R.Flags?TEXT("已使用辅助"):TEXT("标准规则"));
        P->Title=bEnd?TEXT("把世界留给活着的人"):bWin?TEXT("挑战达成"):TEXT("救援队已抵达");
        P->Subtitle=R.Summary()+FString::Printf(TEXT("     击败 %d     勘测 +%d     结余 %d 点"),R.Kills,R.Earned,J->Profile.Points);
        if (J->bSaveFailed) P->Subtitle=J->Notice;
        FString Overview=R.Reason+FString::Printf(TEXT("\n\n等级 %d   ·   获得 %d 金   ·   花费 %d 金\n"),R.Level,R.GoldIn,R.GoldOut)+
            (R.Build.IsEmpty()?R.Equipment:R.Build);
        if (R.Setup.Goal>0) Overview+=TEXT("\n目标    ")+Goal(R.Setup.Goal)+
            (R.bGoalMet?TEXT("    本次完成"):TEXT("    本次未完成"));
        if (J->LatestUnlock>=0) Overview+=TEXT("\n工坊    ")+ARoguelitePlayerCharacter::WeaponLabel(J->LatestUnlock/3,J->LatestUnlock%3);
        if (bEnd && J->Profile.MaxDepth>R.Setup.Depth) Overview+=FString::Printf(TEXT("\n任务台    深层 %d 已开放"),J->Profile.MaxDepth);
        P->Add(bEnd?TEXT("观看片尾"):TEXT("回到营地"),Overview,bEnd?TEXT("终章"):TEXT("休整"));
        P->Add(TEXT("再试这张图"),R.Details(),FString::Printf(TEXT("种子 %d"),R.Seed));
        P->Add(TEXT("重新出发"),TEXT("保留职业、起手装备、挑战和深层规则，生成新种子，清空本局成长。\n\n下次目标    ")+Plan(J->Profile.Setup),TEXT("新地图"));
        P->Add(bStar?TEXT("已收藏构筑"):TEXT("收藏构筑"),R.Details(),FString::Printf(TEXT("%d / %d"),J->Profile.Favorites.Num(),RogueProfile::CollectionLimit),!bStar);
        P->Add(TEXT("查看敌人和记录"),TEXT("复习敌人的预警与应对方法，可回到营地练习。\n\n")+R.Reason,TEXT("档案"));
        if (bEnd) P->Add(TEXT("直接回营地"),TEXT("跳过片尾。已解锁的纪念和深层规则保留。"));
        const int32 RouteIndex=P->Items.Num();
        P->Add(TEXT("回放航图"),TEXT("沿实际走过的房间复盘。可以逐站查看清场、开箱、生命和金币，也可自动播放。"),
            FString::Printf(TEXT("%d 站"),R.EarlierStops+R.Stops.Num()),!R.Stops.IsEmpty());
        const auto* Hero=Cast<ARoguelitePlayerCharacter>(PC.GetPawn());
        const int32 Suggested=Hero ? RogueProfile::TideGoal(Hero->GetRoute()) : INDEX_NONE;
        const bool CanSet=R.Setup.CanTrack(Suggested) && J->Profile.Setup.CanTrack(Suggested);
        const int32 GoalIndex=CanSet ? P->Items.Num() : INDEX_NONE;
        if (CanSet)
        {
            const bool Tracked=J->Profile.Setup.Goal==Suggested;
            FString Copy=Hero->GetRouteUsageReadout()+TEXT("\n\n")+TidePlan(Suggested);
            if (!Tracked) Copy+=TEXT("\n\n确认后替换下次目标。重试这张图或回营地都会保留新目标。");
            P->Add(TEXT("下次目标   /   ")+RogueProfile::TideAction(Suggested),Copy,
                Tracked?TEXT("已追踪"):TEXT("追踪"),!Tracked);
        }
        if (J->bSaveFailed) P->Add(TEXT("重试保存"),J->Notice,TEXT("未写入"));
        P->Accept=[&PC,J,bEnd,RouteIndex,GoalIndex,Suggested](int32 I)
        {
            if (I==0 || (I==5 && bEnd))
            {
                if (!I && bEnd) Credits(PC); else PC.ReturnToCamp();
            }
            else if (I==1 || I==2)
            {
                if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->ReplayAdventure(I==1);
            }
            else if (I==3)
            {
                auto Add=[&PC,J]()
                {
                    auto& Favorites=J->Profile.Favorites;
                    if (Favorites.Num()>=RogueProfile::CollectionLimit) Favorites.Pop();
                    Favorites.Insert(J->Active,0);
                    J->Save();
                    PC.ShowRunResult();
                };
                if (J->Profile.Favorites.Num()>=RogueProfile::CollectionLimit)
                    Confirm(PC,TEXT("收藏已经满了"),TEXT("替换最早的这份收藏？\n")+J->Profile.Favorites.Last().Details(),
                        TEXT("替换收藏"),Add,[&PC](){PC.ShowRunResult();});
                else Add();
            }
            else if (I==4) Archive(PC,true);
            else if (I==RouteIndex)
                RouteBook(PC,J->Active,[&PC,RouteIndex](){ PC.ShowRunResult(); PC.FocusPage(RouteIndex); });
            else if (I==GoalIndex && J->Profile.Setup.CanTrack(Suggested))
            {
                J->Profile.Setup.Goal=Suggested;
                J->Save();
                PC.ShowRunResult();
                PC.FocusPage(GoalIndex);
            }
            else { J->Save(); PC.ShowRunResult(); }
        };
        P->Cancel=[&PC](){PC.ReturnToCamp();};
        return P;
    }

    void Credits(ARoguelitePlayerController& PC)
    {
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("终章");
        P->Title=TEXT("方块幸存者");
        P->Add(TEXT("记录员  ·  宁"),TEXT("“今天的名单上，又多了两个平安回家的人。”"));
        P->Add(TEXT("修理师  ·  陆桥"),TEXT("“把最后一块挪过来。留条缝，明天好种树。”"));
        P->Add(TEXT("领航员  ·  阿澜"),TEXT("“那就把下一条路，留给明天吧。”"));
        P->Add(TEXT("路途"),TEXT("石门遗迹    ·    潮汐回廊    ·    赤铁熔炉    ·    界轴中庭"));
        P->Add(TEXT("项目与创作"),TEXT("方块幸存者开发组"));
        P->Add(TEXT("开发与制作工具"),TEXT("Unreal Engine 5.8    ·    C++    ·    Python    ·    OpenAI Codex"));
        P->Add(TEXT("声音与场景"),TEXT("原创合成乐曲与音效    ·    程序化方块场景"));
        P->Add(TEXT("引擎"),TEXT("Unreal® Engine, Copyright 1998–2026, Epic Games, Inc. All rights reserved."));
        P->Add(TEXT("致每一个再次出发的人"),TEXT("谢谢你把他们带回家。"));
        P->Accept=[&PC](int32){PC.ShowRunResult();};
        P->Cancel=[&PC](){PC.ShowRunResult();};
        PC.ShowPage(P,ERogueliteMenuScreen::Credits);
    }
}
