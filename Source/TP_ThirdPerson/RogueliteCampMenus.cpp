#include "RogueliteJourney.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace RogueUI
{
    using FHero=ARoguelitePlayerCharacter;
    static FHero* Hero(ARoguelitePlayerController& PC){return Cast<FHero>(PC.GetPawn());}
    static FString Profession(int32 I) {return I?TEXT("枪手"):TEXT("剑士");}
    static void EquipCamp(ARoguelitePlayerController& PC)
    {
        auto* J=RogueJourney::Get(&PC);
        auto* H=Hero(PC);
        if (!J || !H || J->IsRecording()) return;
        const auto& S=J->Profile.Setup;
        const int32 I=S.Role;
        PC.SelectMenuRole(ERogueliteRole(I));
        H->SetRole(ERogueliteRole(I));
        H->ConfigureStartingLoadout(S.Weapon[I],S.Form[I],S.Skill[I],RogueExpedition::HasBurst(&PC,I),S.Outfit[I]);
        H->SetRunActive(true);
        J->bDirty=true;
    }

    static FString Equipment(const FExpeditionProfile& P)
    {
        const auto& S=P.Setup;
        const int32 I=S.Role;
        const bool bFixed=S.Challenge==EExpeditionChallenge::FixedBuild;
        return Profession(I)+TEXT("   /   ")+FHero::WeaponLabel(bFixed?I*3:S.Weapon[I],bFixed?0:S.Form[I])+TEXT("   /   ")+
            FHero::SkillLabel(ERogueliteRole(I),bFixed?0:S.Skill[I])+TEXT("   /   ")+RogueProfile::ChallengeName(S.Challenge)+
            FString::Printf(TEXT("   /   深层 %d"),S.Depth);
    }

    FString Goal(int32 Id)
    {
        if (Id>=1 && Id<=6) return RogueProfile::TrialText(Id-1);
        if (Id>=7 && Id<=9) return TEXT("合成  ·  ")+FHero::CircuitLabel(18+Id-7);
        if (Id==10) return TEXT("击败铸门守卫，找回石楔");
        if (Id==11) return TEXT("让三枚楔归位，停止归零协议");
        if (Id==12) return TEXT("发现一件未记录的遗物");
        if (Id>=RogueProfile::FirstTideGoal && Id<=RogueProfile::LastGoal)
            return FString::Printf(TEXT("潮汐回廊    %s %d 次"),*RogueProfile::TideAction(Id),RogueProfile::TideTarget);
        return TEXT("沿旧路取回定界楔，修复三段断桥");
    }

    FString Plan(const FExpeditionSetup& Setup)
    {
        if (Setup.Goal==0)
        {
            if (Setup.Challenge==EExpeditionChallenge::Timed) return TEXT("尽快清完石门遗迹的三间主路战斗房");
            if (Setup.Challenge==EExpeditionChallenge::Region) return TEXT("击败")+RogueProfile::Region(Setup.Region)+TEXT("的守卫并开启金箱");
            if (Setup.Challenge==EExpeditionChallenge::FixedBuild) return TEXT("带上指定组合出发，抵达中庭并关闭归零机枢");
        }
        return Goal(Setup.Goal);
    }

    FString TidePlan(int32 Id)
    {
        if (Id<RogueProfile::FirstTideGoal || Id>RogueProfile::LastGoal) return {};
        const TCHAR* Steps[]={
            TEXT("首箱选横扫。带大剑或太刀，把敌人引到同一侧。体力未满时，一挥命中多人并回体。"),
            TEXT("首箱选连刺。用小刀对同一名敌人连刺三次，折扣生效后闪避。"),
            TEXT("首箱选精准。用手枪或步枪瞄准头部，命中后主动换弹。换弹结束前先别换枪或闪避。"),
            TEXT("首箱选游击。用冲锋枪在近处连中四发，趁加速时移动离开敌人的射线。")
        };
        return Goal(Id)+TEXT("\n\n")+Steps[Id-RogueProfile::FirstTideGoal]+
            TEXT("\n\n只计第二区，可跨房累计。达到目标后不增加奖励，也不改变难度。");
    }

    static void SetGoal(ARoguelitePlayerController& PC)
    {
        auto* J=RogueJourney::Get(&PC);
        const auto& S=J->Profile.Setup;
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("选择本次目标");
        P->Kicker=TEXT("任务台    /    ")+Profession(S.Role);
        P->Subtitle=TEXT("目标只用于追踪进度。职业考验按房间计算，潮汐目标可在第二区跨房累计。");
        TArray<int32> Ids={0,10,11};
        for (int32 I=0;I<3;++I) Ids.Add(1+S.Role*3+I);
        Ids.Append({7,8,9,12});
        for (int32 I=0; I<2; ++I) Ids.Add(RogueProfile::FirstTideGoal+S.Role*2+I);
        for (const int32 Id:Ids)
        {
            const bool bTrial=Id>0 && Id<=6;
            auto Preview=S;
            Preview.Goal=Id;
            const bool bTide=Id>=RogueProfile::FirstTideGoal;
            FString Copy=bTide?TidePlan(Id):Plan(Preview);
            if (bTrial)
            {
                Copy+=FString::Printf(TEXT("\n\n单房累计 %d 次。换房或本房重开时清零。\n达成后在观景台领取对应外观。"),RogueProfile::TrialTargets[Id-1]);
            }
            if (Id>=7 && Id<=9) Copy+=TEXT("\n\n")+FHero::CircuitDescription(18+Id-7)+TEXT("\n\n潮汐回廊起可在驿站花费 180 金组合。");
            const bool bComplete=Id==12 && (J->Profile.Relics&0xfffu)==0xfffu;
            const bool bOpen=S.CanTrack(Id) && !bComplete;
            if (!bOpen) Copy+=bComplete?TEXT("\n\n遗物图鉴已经集齐。"):TEXT("\n\n所选挑战没有对应地点。请先调整冒险类型。");
            P->Add(bTrial?TEXT("考验   /   ")+Goal(Id).Left(2):bTide?TEXT("潮汐   /   ")+RogueProfile::TideAction(Id):Plan(Preview),Copy,
                !bOpen?TEXT("不可追踪"):Id==S.Goal?TEXT("当前"):
                bTrial && (J->Profile.Trials & (1u<<(Id-1)))?TEXT("已解锁"):TEXT(""),bOpen);
        }
        P->Focus=FMath::Max(0,Ids.IndexOfByKey(S.Goal));
        P->Accept=[J,&PC,Ids](int32 I){J->Profile.Setup.Goal=Ids[I];J->Save();Camp(PC,3,5);};
        P->Cancel=[&PC](){Camp(PC,3,5);};
        PC.ShowPage(P);
    }

    static void SetJourneyType(ARoguelitePlayerController& PC,int32 PreviewRegion=0)
    {
        auto* J=RogueJourney::Get(&PC);
        const auto& S=J->Profile.Setup;
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("远征与挑战");
        P->Kicker=TEXT("任务台    /    领航员  阿澜");
        P->Subtitle=TEXT("首次完成战役后开放挑战。每次挑战单独记录职业、种子、用时、规则版本和辅助选项。");
        P->Add(TEXT("定界之旅"),TEXT("从石门遗迹出发，找回石楔、潮楔与铁楔。抵达界轴中庭，阻止世界被重置。\n\n首次通关解锁深层 1。此后每完成一级深层，再开放下一级。"),TEXT("战役"));
        const bool bUnlocked=J->Profile.Wins>0;
        P->Add(TEXT("固定构筑试炼"),S.Role ? TEXT("以手枪和基础技能出发，携带凝露 II、鸣电 II、跳弧 I 和闸轮芯。练习跨目标导流，直至击败机枢。") :
            TEXT("以大剑和基础技能出发，携带余烬锋 II、凝露 II、耐力 I 和双纹扣。练习聚敌与蒸汽反应，直至击败机枢。"),bUnlocked?TEXT("全程"):TEXT("首胜开放"),bUnlocked);
        const int32 Region=PreviewRegion?PreviewRegion:S.Region;
        P->Add(TEXT("地区连战"),TEXT("用左右方向键预览地区，确认后生效。清完三间主战斗房，再取回守卫的定界楔。"),bUnlocked?RogueProfile::Region(Region):FString(TEXT("首胜开放")),bUnlocked);
        P->Add(TEXT("计时勘探"),TEXT("从石门出发，清空第三间主战斗房即停止计时。可选择绕路，暂停和选卡时间不计入成绩。"),bUnlocked?TEXT("3 房"):TEXT("首胜开放"),bUnlocked);
        P->Focus=PreviewRegion?2:int32(S.Challenge);
        P->AdjustableRows=1u<<2;
        P->Adjust=[&PC,Region,bUnlocked](int32 I,int32 D)
        {
            if (I==2 && bUnlocked && D) SetJourneyType(PC,1+(Region+2+D)%3);
        };
        P->Accept=[&PC,J,Region,bUnlocked](int32 I)
        {
            if (I<0 || I>3 || (I && !bUnlocked)) return;
            if (I==2) J->Profile.Setup.Region=Region;
            J->Profile.Setup.Challenge=EExpeditionChallenge(I);
            if (!J->Profile.Setup.CanTrack(J->Profile.Setup.Goal)) J->Profile.Setup.Goal=0;
            J->Save();
            Camp(PC,3,3);
        };
        P->Cancel=[&PC](){Camp(PC,3,3);};
        PC.ShowPage(P);
    }

    static void Loadout(ARoguelitePlayerController& PC,bool bSkill)
    {
        auto* J=RogueJourney::Get(&PC);
        const auto& S=J->Profile.Setup;
        const int32 I=S.Role;
        const bool bGraduated=RogueExpedition::HasSecondSkill(&PC,I);
        auto P=MakeShared<FExpeditionPage>();
        P->Title=bSkill?TEXT("选择职业技能"):TEXT("选择起手形态");
        P->Kicker=TEXT("任务台    /    ")+Profession(I);
        P->Subtitle=bGraduated?TEXT("更换配置后即可在营地木靶上试用。"):TEXT("用本职业击败铸门守卫后开放第二个技能和全部基础家族起手。");
        if (bSkill)
        {
            const auto ClassId=ERogueliteRole(I);
            for (int32 K=0;K<2;++K)
                P->Add(FHero::SkillLabel(ClassId,K),FHero::SkillDescription(ClassId,K),K==S.Skill[I]?TEXT("已装备"):bGraduated?TEXT("可用"):TEXT("待解锁"),!K || bGraduated);
            P->Focus=S.Skill[I];
        }
        else
        {
            for (int32 W=I*3;W<I*3+3;++W)
                for (int32 V=0;V<3;++V)
                {
                    const bool bOpen=J->Profile.Owns(W,V) && (bGraduated || W==I*3 || V>0);
                    const bool bSelected=W==S.Weapon[I] && V==S.Form[I];
                    FString Description=FHero::WeaponDescription(W,V);
                    if (!bOpen) Description+=V?TEXT("\n\n可在工坊研究蓝图。"):TEXT("\n\n先以本职业找回石楔。");
                    if (bSelected) P->Focus=P->Items.Num();
                    P->WeaponSketch.Add(P->Items.Num(),W*3+V);
                    P->Add(FHero::WeaponLabel(W,V),Description,bSelected?TEXT("已装备"):bOpen?TEXT("可用"):TEXT("待解锁"),bOpen);
                }
        }
        P->Accept=[&PC,J,I,bSkill](int32 K)
        {
            auto& Config=J->Profile.Setup;
            if (bSkill) Config.Skill[I]=K;
            else { Config.Weapon[I]=I*3+K/3; Config.Form[I]=K%3; }
            EquipCamp(PC);
            J->Save();
            Camp(PC,3,bSkill?2:1);
        };
        P->Cancel=[&PC,bSkill](){Camp(PC,3,bSkill?2:1);};
        PC.ShowPage(P);
    }
    static void Outlook(ARoguelitePlayerController& PC,int32 Focus=0)
    {
        auto* J=RogueJourney::Get(&PC);
        const auto& Profile=J->Profile;
        const int32 I=Profile.Setup.Role;
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("观景台");
        P->Kicker=TEXT("回响营地    /    ")+Profession(I);
        P->Subtitle=TEXT("外观不改变战斗数值。选择一件外观后即可在营地查看。");
        P->Focus=Focus;
        for (int32 K=0;K<4;++K)
        {
            const int32 T=I*3+K-1;
            const bool bOpen=K==0 || (Profile.Trials & (1u<<T))!=0;
            FString Name=K ? RogueProfile::TrialText(T).Left(2):FString(TEXT("勘探队原装"));
            P->Add(Name,K ? TEXT("职业考验\n")+RogueProfile::TrialText(T) : FString(TEXT("初次出发时的营地制服。")),
                K==Profile.Setup.Outfit[I]?TEXT("穿戴中"):bOpen?TEXT("可穿戴"):TEXT("未解锁"),bOpen);
        }
        const int32 Id=Profile.Wins?4:(Profile.Stories&4u)?3:(Profile.Stories&2u)?2:(Profile.Stories&1u)?1:0;
        P->Add(TEXT("眺望旧路"),FString::Printf(TEXT("定界之旅完成 %d 次\n深层勘探最高通过 %d 级\n\n%s\n%s\n%s"),
            Profile.Wins,Profile.CompletedDepth,Id>=1?TEXT("西桥的灯已经点亮。"):TEXT("石桥在崖边断开。"),
            (Profile.bRepaired || Id>=4)?TEXT("水车重新转起来了。"):TEXT("水车停在半空，等着修通旧水渠。"),
            Id>=3?TEXT("炉塔向夜空吐出一缕暖烟。"):TEXT("炉塔的烟囱还没有回应。")),TEXT("纪念"));
        P->Add(TEXT("和记录员宁交谈"),TEXT("看看远方的桥，她总能读出不一样的故事。"),TEXT("对白"));
        P->Add(TEXT("返回任务台"));
        P->Accept=[J,I,Id,&PC](int32 K)
        {
            if (K<4)
            {
                J->Profile.Setup.Outfit[I]=K;
                EquipCamp(PC);
                J->Save();
                PC.ResumeGame();
                if (Hero(PC)) Hero(PC)->SetStatusMessage(TEXT("外观已更换"));
            }
            else if (K==4 || K==5) ShowStory(PC,Id,[&PC,K](){Outlook(PC,K);});
            else Camp(PC);
        };
        P->Cancel=[&PC](){PC.ResumeGame();};
        PC.ShowPage(P);
    }

    void Camp(ARoguelitePlayerController& PC,int32 Station,int32 Focus)
    {
        if (Station==4) {Workshop(PC,Focus);return;}
        if (Station==5) {Archive(PC,false,Focus);return;}
        if (Station==6) {Outlook(PC,Focus);return;}
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        auto& S=J->Profile.Setup;
        const int32 R=S.Role;
        const bool bFixed=S.Challenge==EExpeditionChallenge::FixedBuild;
        P->Title=TEXT("任务台");
        P->Kicker=TEXT("回响营地    /    领航员  阿澜");
        P->Subtitle=Equipment(J->Profile);
        P->Focus=Focus;
        const auto Skill=ERogueliteRole(R);
        P->Add(TEXT("出发"),Equipment(J->Profile)+TEXT("\n\n目标    ")+Plan(S)+TEXT("\n\n")+RogueProfile::RuleText(S.Depth),
            RogueProfile::Region(S.Challenge==EExpeditionChallenge::Region?S.Region:1));
        P->Add(TEXT("起手武器"),bFixed?TEXT("固定构筑使用基础武器。"):FHero::WeaponDescription(S.Weapon[R],S.Form[R]),
            FHero::WeaponLabel(bFixed?R*3:S.Weapon[R],bFixed?0:S.Form[R]),!bFixed);
        P->Add(TEXT("职业技能"),FHero::SkillDescription(Skill,bFixed?0:S.Skill[R]),FHero::SkillLabel(Skill,bFixed?0:S.Skill[R]),!bFixed);
        P->Add(TEXT("冒险类型"),TEXT("一次完整战役会穿过三片地区，最后抵达界轴中庭。首次通关后可以选择专项挑战。"),RogueProfile::ChallengeName(S.Challenge));
        P->Add(TEXT("深层勘探"),RogueProfile::RuleText(S.Depth)+TEXT("\n\n左右调整难度，每通过一级战役开放下一级。"),
            J->Profile.Wins ? FString::Printf(TEXT("等级 %d / %d"),S.Depth,J->Profile.MaxDepth):FString(TEXT("首胜开放")),J->Profile.MaxDepth>0);
        P->Add(TEXT("本局目标"),Plan(S),TEXT("追踪"));
        P->Add(TEXT("切换职业"),R?TEXT("枪手\n通过手动瞄准和掩体建立射线，利用弱点、换弹与快速转移维持输出。"):TEXT("剑士\n用长刃聚敌横扫，或用小刀贴身连刺。迎着弹体挥击可以直接消弹。"),Profession(R));
        P->Add(TEXT("工坊"),TEXT("研究武器蓝图，免费试用已解锁装备，查看组合配方。"),FString::Printf(TEXT("%d 点"),J->Profile.Points));
        P->Add(TEXT("档案馆"),TEXT("收藏构筑、复盘成绩、查阅故事与事件记录。可在木靶上练习见过的敌人。"));
        P->Add(TEXT("观景台"),TEXT("更换职业外观，眺望桥梁，查看通关纪念。"));
        P->Add(TEXT("重温序章"),TEXT("认识营地的三名同伴，了解三枚定界楔的来历。"));
        P->Add(TEXT("返回练习场"),TEXT("在木靶上试用当前准备的装备。练习不会获得资源或消耗本局物品。"));
        P->WeaponSketch.Add(1,bFixed?R*9:S.Weapon[R]*3+S.Form[R]);
        P->AdjustableRows=(1u<<4)|(1u<<6);
        P->Adjust=[&PC,J](int32 K,int32 D)
        {
            auto& Config=J->Profile.Setup;
            if (K==4 && J->Profile.MaxDepth>0)
            {
                const int32 Count=J->Profile.MaxDepth+1;
                Config.Depth=(Config.Depth+Count+D)%Count;
            }
            else if (K==6)
            {
                Config.SelectRole(1-Config.Role);
                EquipCamp(PC);
            }
            else return;
            J->Save();
            Camp(PC,3,K);
        };
        P->Accept=[&PC,J,Adjust=P->Adjust](int32 K)
        {
            switch (K)
            {
            case 0:
                if (J->Save()) {PC.ResumeGame();PC.DepartCamp();}
                else Camp(PC);
                break;
            case 1: case 2: Loadout(PC,K==2);break;
            case 3:SetJourneyType(PC);break;
            case 4: case 6:Adjust(K,1);break;
            case 5:SetGoal(PC);break;
            case 7:Workshop(PC);break;
            case 8:Archive(PC);break;
            case 9:Outlook(PC);break;
            case 10:ShowStory(PC,0,[&PC](){Camp(PC);});break;
            default:PC.ResumeGame();break;
            }
        };
        P->Cancel=[&PC](){PC.ResumeGame();};
        PC.ShowPage(P);
    }
    void LeaveWeaponTrial(ARoguelitePlayerController& PC)
    {
        auto* J=RogueJourney::Get(&PC);
        if (!J) return;
        const FString Details=FString(TEXT("试用装备会留在营地。本次将使用任务台的配置。\n\n"))+Equipment(J->Profile)
            +TEXT("\n\n目标    ")+Plan(J->Profile.Setup)+TEXT("\n\n要带走其他装备，请在工坊选择「设为起手」。");
        Confirm(PC,TEXT("结束试用并出发？"),Details,TEXT("按原配置出发"),[&PC,J]()
        {
            EquipCamp(PC);
            if (!J->Save()) {Camp(PC);return;}
            PC.ResumeGame();
            if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->LeaveCamp();
        },[&PC](){PC.ResumeGame();});
    }

    static void Workpiece(ARoguelitePlayerController& PC,int32 Value)
    {
        const int32 W=Value/3,V=Value%3;
        auto* J=RogueJourney::Get(&PC);
        const auto& Profile=J->Profile;
        const auto& S=Profile.Setup;
        const int32 G=RogueProfile::BlueprintGroup(W,V);
        const bool bOwned=Profile.Owns(W,V);
        const bool bUnlocked=bOwned || (G>0 && (Profile.Stories & (1u<<(G-1))));
        const bool bStart=bOwned && (V!=0 || W%3==0 || RogueExpedition::HasSecondSkill(&PC,W/3));
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("工坊    /    修理师  陆桥");
        P->Title=FHero::WeaponLabel(W,V);
        P->Subtitle=FString::Printf(TEXT("%s    ·    勘测点 %d"),*Profession(W/3),Profile.Points);
        const auto Info=FHero::WeaponDescription(W,V);
        const int32 Due=FMath::Max(0,60*G-Profile.Points);
        P->Add(bOwned?TEXT("已解锁"):TEXT("研究蓝图"),Info+TEXT("\n\n")+(bOwned?TEXT("已加入后续冒险的可用装备。"):
            bUnlocked?FString::Printf(TEXT("研究需要 %d 点。解锁后可在工坊试用，并在事件和商店中找到。"),G*60):
            TEXT("先击败")+RogueProfile::Region(G)+TEXT("的区域守卫。")),
            bOwned?FString(TEXT("已持有")):!bUnlocked?FString(TEXT("尚未开放")):
            Due?FString::Printf(TEXT("还差 %d 点"),Due):FString::Printf(TEXT("%d 点"),60*G),Profile.CanBuy(W,V));
        P->Add(TEXT("在练习场试用"),Info+TEXT("\n\n临时装备到适用职业，起手配置保持不变。"),TEXT("免费"),bOwned);
        P->Add(TEXT("设为起手"),bStart ? Info : TEXT("完成该职业首位守卫并解锁对应形态。"),
            S.Weapon[W/3]==W && S.Form[W/3]==V ? TEXT("已装备"):TEXT("保存"),bStart);
        P->Add(TEXT("返回工坊"));
        for (int32 K=0;K<3;++K) P->WeaponSketch.Add(K,Value);
        P->Focus=bOwned?1:0;
        P->Cancel=[&PC,Value](){Workshop(PC,Value);};
        P->Accept=[&PC,J,W,V,G,Value](int32 I)
        {
            if (I==0)
            {
                Confirm(PC,TEXT("研究这张蓝图？"),FString::Printf(TEXT("%s\n将消耗 %d 勘测点。研究后剩余 %d 点。"),*FHero::WeaponLabel(W,V),60*G,J->Profile.Points-60*G),
                    TEXT("研究蓝图"),[&PC,J,W,V,Value]()
                    {
                        const FExpeditionProfile Before=J->Profile;
                        if (J->Profile.Buy(W,V))
                        {
                            if (!J->Save()) J->Profile=Before;
                            else RogueExpedition::Sound(&PC,TEXT("Upgrade"));
                        }
                        Workpiece(PC,Value);
                    },[&PC,Value](){Workpiece(PC,Value);});
            }
            else if (I==1 || I==2)
            {
                auto& Config=J->Profile.Setup;
                if (I==1)
                {
                    auto* Preview=Hero(PC);
                    if (!Preview) return;
                    const int32 Role=W/3;
                    Preview->SetRole(ERogueliteRole(Role));
                    Preview->ConfigureStartingLoadout(Config.Weapon[Role],Config.Form[Role],Config.Skill[Role],
                        RogueExpedition::HasBurst(&PC,Role),Config.Outfit[Role]);
                    Preview->SetRunActive(true);
                    Preview->BeginVariantTrial(W,V);
                }
                else
                {
                    Config.SelectRole(W/3);
                    Config.Weapon[W/3]=W;
                    Config.Form[W/3]=V;
                    EquipCamp(PC);
                }
                if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->StartTraining(ERogueliteEnemyType::Device);
                if (Hero(PC)) Hero(PC)->SetStatusMessage((I==1?TEXT("试用    "):TEXT("起手装备    "))+FHero::WeaponLabel(W,V));
                J->Save();
                PC.ResumeGame();
            }
            else Workshop(PC,Value);
        };
        PC.ShowPage(P);
    }

    void Workshop(ARoguelitePlayerController& PC,int32 Focus)
    {
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("工坊");
        P->Kicker=TEXT("回响营地    /    修理师  陆桥");
        P->Subtitle=FString::Printf(TEXT("勘测点 %d    ·    每个地区首次击败守卫会赠送一张蓝图。点击装备可研究、试用或设为起手。"),J->Profile.Points);
        for (int32 W=0;W<6;++W)
            for (int32 V=0;V<3;++V)
            {
                const int32 G=RogueProfile::BlueprintGroup(W,V);
                const bool bOwned=J->Profile.Owns(W,V);
                P->WeaponOrigin.Add(P->Items.Num(),Profession(W/3)+TEXT("   /   ")+(V?RogueProfile::Region(G):FString(TEXT("基础装备"))));
                const FString Info=FHero::WeaponDescription(W,V);
                P->WeaponSketch.Add(P->Items.Num(),W*3+V);
                P->Add(FHero::WeaponLabel(W,V),Info,bOwned ? FString(TEXT("可试用")) : FString::Printf(TEXT("%d 点"),60*G));
            }
        for (int32 I=18;I<21;++I)
        {
            const bool CanSet=J->Profile.Setup.CanTrack(7+I-18);
            const FString Extra=CanSet?TEXT("\n\n确认后设为下次目标。"):TEXT("\n\n本次挑战没有合成台。切换到战役即可追踪。");
            P->Add(FHero::CircuitLabel(I),FHero::CircuitDescription(I)+TEXT("\n\n潮汐回廊起，驿站组合台每局可合成一次。消耗 180 金和两片对应的二阶回路，腾出一个空槽。")+Extra,TEXT("组合配方"),CanSet);
        }
        P->Add(TEXT("返回任务台"));
        P->Focus=Focus;
        P->Accept=[&PC,J](int32 I)
        {
            if (I<18) Workpiece(PC,I);
            else if (I<21) { J->Profile.Setup.Goal=7+I-18;J->Save();Camp(PC,3,5); }
            else Camp(PC);
        };
        P->Cancel=[&PC](){PC.ResumeGame();};
        PC.ShowPage(P);
    }
}
