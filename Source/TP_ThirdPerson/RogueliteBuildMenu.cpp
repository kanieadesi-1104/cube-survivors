#include "RogueliteFrontEnd.h"
#include "RogueliteMVP.h"
#include "RogueliteDungeon.h"
#include "RogueliteJourney.h"
#include "Engine/World.h"

FString ARoguelitePlayerCharacter::GetDamageBreakdown() const
{
    using E = ERogueSecondary;
    auto Amount = [this](E Cause) { return Combat.SecondaryBySource[int32(Cause)]; };
    const float Reactions = Amount(E::Steam) + Amount(E::Conduction) + Amount(E::Overload);
    const float Circuit = Reactions + Amount(E::Burn) + Amount(E::Cinder) + Amount(E::Furnace) + Amount(E::Shock) + Amount(E::Arc);
    const float Total = Combat.WeaponDamage + Combat.SkillDamage + Combat.SecondaryDamage;
    FString Detail = FString::Printf(TEXT("实际扣血与破盾    %.1f\n武器 %.1f    其中爆头 %.1f\n技能 %.1f    回声铃 %.1f\n精通剑气 %.1f    弹射 %.1f\n爆发刃波 %.1f\n回路 %.1f    占比 %.1f%%\n灼烧 %.1f    灰火 %.1f    炉息 %.1f\n感电 %.1f    跳弧 %.1f\n蒸汽 %.1f    导流 %.1f    过载 %.1f"),
        Total, Combat.WeaponDamage, Combat.HeadshotDamage, Combat.SkillDamage, Amount(E::Bell),
        Amount(E::Mastery), Amount(E::Ricochet), Amount(E::Burst), Circuit, Total > 0 ? 100.f * Circuit / Total : 0.f,
        Amount(E::Burn), Amount(E::Cinder), Amount(E::Furnace), Amount(E::Shock), Amount(E::Arc),
        Amount(E::Steam), Amount(E::Conduction), Amount(E::Overload));
    if (Amount(E::Other) > 0) Detail += FString::Printf(TEXT("\n其余次级 %.1f"), Amount(E::Other));
    return Detail;
}

FString ARoguelitePlayerCharacter::GetWeaponPerformance() const
{
    static constexpr const TCHAR* Names[] = {TEXT("大剑"), TEXT("小刀"), TEXT("太刀"), TEXT("手枪"), TEXT("冲锋枪"), TEXT("步枪")};
    const int32 First = Role == ERogueliteRole::Gunner ? 3 : 0;
    FString Result = TEXT("仅战斗房。一次出手命中多敌计一次。");
    for (int32 Id = First; Id < First + 3; ++Id)
    {
        const auto& Row = Combat.Weapons[Id];
        Result += FString::Printf(TEXT("\n%s   %d / %d 命中   %.0f%%"),
            Names[Id], Row.Landed, Row.Attempts, Row.Attempts ? 100.f * Row.Landed / Row.Attempts : 0.f);
        if (Row.Attempts || Row.Reloads)
        {
            if (First == 0) Result += FString::Printf(TEXT("\n直击伤害 %.1f"), Row.Damage);
            else Result += FString::Printf(TEXT("\n换弹 %.1f 秒   中断 %d   受击 %d"), Row.ReloadSeconds, Row.Interrupted, Row.ExposedHits);
        }
    }
    return Result;
}

namespace RogueBuildMenu
{
    using FHero = ARoguelitePlayerCharacter;
    using FController = ARoguelitePlayerController;
    enum ESection : int32 { Overview = -1, Path, Weapon, Ability, Circuit, Relic, Ledger, Objective, Exit };

    bool AtStation(const FHero& Hero)
    {
        const auto* Mode = Hero.GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        const auto* Dungeon = Mode ? Mode->GetDungeon() : nullptr;
        return Dungeon && Dungeon->GetCurrentRoomId() == 7 && Dungeon->IsSafeToSave();
    }

    FString BurstDetails(const FHero& Hero)
    {
        FString Text = !Hero.IsBurstUnlocked() ? TEXT("击败首位区域守卫后解锁。\n\n") :
            FString::Printf(TEXT("充能 %d / %d    剩余 %.1f 秒\n\n"), Hero.GetBurstCharge(), Hero.GetBurstCost(), Hero.GetBurstRemaining());
        Text += TEXT("起手无敌 0.25 秒，持续 4 秒。\n");
        Text += Hero.GetRole() == ERogueliteRole::Gunner ?
            TEXT("开场补满当前弹匣，射击间隔 ×0.8。\n直接击败返 1 发，每 0.5 秒限一次。") :
            TEXT("武器直击 +20%。长刃命中或小刀\n每六次直击追加 12 伤害的刃波，\n最多打中三敌，间隔至少 0.8 秒。");
        return Text;
    }

    FString CircuitName(const FHero& Hero, int32 Slot)
    {
        const int32 Id = Hero.GetCircuitId(Slot);
        return FHero::CircuitLabel(Id, Hero.GetCircuitRank(Id));
    }

    FString OrderDetails(const FHero& Hero)
    {
        const FString Order = Hero.GetInfusionOrder();
        return Order.IsEmpty() ? TEXT("装入余烬锋、凝露或鸣电可赋能。") :
            TEXT("轮换顺序    ") + Order + TEXT("\n◆ 表示下次赋能。每 0.75 秒准备一次，\n单次攻击最多赋能三敌，空挥保留。");
    }

    void AddSummary(FExpeditionPage& Page, const FHero& Hero, bool bFromPause)
    {
        Page.Title = TEXT("本局构筑");
        Page.Subtitle = FString::Printf(TEXT("%s    ·    等级 %d    ·    %d 金"), *Hero.GetRoleLabel(), Hero.GetLevel(), Hero.GetGold());
        Page.Add(TEXT("职业路线与精通"), Hero.GetRouteRules(), Hero.GetRoute() == ERogueRoute::None ?
            FString(TEXT("未选择")) : FString::Printf(TEXT("触发 %d 次"),Hero.GetRouteTriggers()));
        Page.Add(TEXT("武器家族"), Hero.GetWeaponReadout(), Hero.GetWeaponName());
        const FString Skill = FHero::SkillLabel(Hero.GetRole(), Hero.GetSkillIndex());
        Page.Add(TEXT("技能与爆发"), Skill + TEXT("\n") + FHero::SkillDescription(Hero.GetRole(), Hero.GetSkillIndex()) +
            TEXT("\n\n") + BurstDetails(Hero), Skill);
        FString Cards = OrderDetails(Hero) + TEXT("\n");
        int32 Used = 0;
        for (int32 I = 0; I < 3; ++I)
        {
            Used += Hero.GetCircuitId(I) >= 0 ? 1 : 0;
            Cards += FString::Printf(TEXT("\n%d    %s"), I + 1, *CircuitName(Hero, I));
        }
        Cards += AtStation(Hero) ? TEXT("\n\n选中回路可与其他槽交换。") : TEXT("\n\n抵达安全驿站后可调整槽位。");
        Page.Add(TEXT("回路与元素"), Cards, FString::Printf(TEXT("%d / 3"), Used));
        Page.Add(TEXT("遗物"), FHero::RelicDescription(Hero.GetRelicId()) +
            TEXT("\n\n每区精英支房提供两件候选。\n同时佩戴一件，更换后旧物失效。"), FHero::RelicLabel(Hero.GetRelicId()));
        Page.Add(TEXT("角色数值与收支"), Hero.GetVitalReadout(), FString::Printf(TEXT("%d 金"), Hero.GetGold()));
        const auto* Session=RogueJourney::Get(&Hero);
        const auto& Setup=Session && Session->IsRecording()?Session->Active.Setup:Session?Session->Profile.Setup:FExpeditionSetup();
        const FString GoalText=Setup.Goal>=RogueProfile::FirstTideGoal ?
            RogueUI::TidePlan(Setup.Goal) : RogueUI::Plan(Setup);
        Page.Add(TEXT("目标与深层规则"),GoalText+TEXT("\n\n")+RogueProfile::RuleText(Setup.Depth),
            RogueProfile::ChallengeName(Setup.Challenge));
        Page.Add(bFromPause ? TEXT("返回暂停菜单") : TEXT("继续游戏"));
    }

    void AddPath(FExpeditionPage& Page, const FHero& Hero)
    {
        Page.Title = TEXT("职业路线与精通");
        Page.Add(TEXT("当前效果"), Hero.GetRouteRules(), Hero.GetAdvance() ? TEXT("已进阶") : TEXT("待进阶"));
        if (Hero.GetRole() == ERogueliteRole::Gunner)
        {
            Page.Add(TEXT("精准"), TEXT("手枪、步枪手瞄爆头后，在提示时间内\n主动换弹。换弹完成才兑现收益。\n换武器或打断快速换弹都会\n失去本次机会。"));
            Page.Add(TEXT("游击"), TEXT("冲锋枪在近距离连续命中目标，\n利用短暂的移速加成改变射击位置。"));
        }
        else
        {
            Page.Add(TEXT("横扫"), TEXT("大剑、太刀同一挥命中两名敌人，\n收招后回复体力。用横移调整角度，\n让多个目标落在同一挥砍范围。"));
            Page.Add(TEXT("连刺"), TEXT("小刀追击同一目标。连续直击后，\n利用提示窗口以较低消耗闪避。"));
        }
    }

    void AddWeapons(FExpeditionPage& Page, const FHero& Hero, const FController& PC)
    {
        Page.Title = TEXT("武器家族");
        Page.Subtitle = TEXT("手持武器显示实际数值，备用槽显示形态基础值");
        const int32 First = Hero.GetRole() == ERogueliteRole::Gunner ? 3 : 0;
        constexpr ESurveyAction Actions[] = {ESurveyAction::One, ESurveyAction::Two, ESurveyAction::Three};
        for (int32 Slot = 0; Slot < 3; ++Slot)
        {
            const int32 Id = First + Slot;
            const int32 Variant = Hero.GetWeaponVariant(Id);
            const bool bEquipped = Id == Hero.GetWeaponIndex();
            const FString Name = FHero::WeaponLabel(Id, FMath::Max(0, Variant));
            const FString Text = bEquipped ? Hero.GetWeaponReadout() : Variant < 0 ?
                TEXT("未取得此家族。职业路线、武器架或\n驿站可补足家族。\n\n") + FHero::WeaponDescription(Id, 0) :
                Hero.GetWeaponComparison(Id, Variant);
            Page.Add(PC.Binding(Actions[Slot]) + TEXT("    ") + Name, Text, bEquipped ? TEXT("手持") : Variant >= 0 ? TEXT("备用") : TEXT("未取得"));
        }
        Page.Add(TEXT("直击与频率上限"), TEXT("同类直击增幅合计上限 +60%。\n爆头、距离、抗性与招式另算。\n\n频率增幅先相加，再折算间隔。\n小刀最短 0.075 秒，冲锋枪 0.080 秒，\n其余家族不低于基础间隔的 70%。"));
    }

    void AddSkills(FExpeditionPage& Page, const FHero& Hero, const FController& PC)
    {
        Page.Title = TEXT("技能与爆发");
        Page.Subtitle = TEXT("主动技能可在驿站更换，爆发期间暂停充能");
        const int32 Id = Hero.GetSkillIndex();
        const auto Role = Hero.GetRole();
        Page.Add(FHero::SkillLabel(Role, Id), FHero::SkillDescription(Role, Id) +
            FString::Printf(TEXT("\n\n装备后冷却 %.1f 秒\n剩余冷却 %.1f 秒"), Hero.GetSkillCooldownDuration(),
                Hero.GetSkillCooldownRemaining()), PC.Binding(ESurveyAction::Skill));
        Page.Add(Role == ERogueliteRole::Gunner ? TEXT("同步射击") : TEXT("展开刃环"), BurstDetails(Hero), PC.Binding(ESurveyAction::Burst));
        Page.Add(TEXT("充能来源"), TEXT("主动武器命中 +1，每秒最多 2 点。\n普通击败 +1，精英击败 +5。\n首领进入新阶段 +10。\n\n回路、持续伤害、训练靶、机关和\n爆发本身不参与充能结算。"),
            FString::Printf(TEXT("%d / %d"), Hero.GetBurstCharge(), Hero.GetBurstCost()));
        Page.Add(FHero::SkillLabel(Role, 1 - Id), FHero::SkillDescription(Role, 1 - Id), TEXT("未装备"));
    }

    void AddCircuits(FExpeditionPage& Page, const FHero& Hero, int32 Moving)
    {
        const bool bCanSwap = AtStation(Hero);
        Page.Title = Moving < 0 ? TEXT("回路与元素") : TEXT("选择交换位置");
        Page.Subtitle = Moving >= 0 ? TEXT("移动    ") + CircuitName(Hero, Moving) :
            bCanSwap ? TEXT("选择一片回路，再选择目标槽位") : TEXT("当前仅可查看，驿站内可调整顺序");
        for (int32 Slot = 0; Slot < 3; ++Slot)
        {
            const int32 Id = Hero.GetCircuitId(Slot);
            const int32 Rank = Hero.GetCircuitRank(Id);
            FString Detail = FHero::CircuitDescription(Id, Rank);
            if (Id >= 0 && Rank == 1 && Id < 18) Detail += TEXT("\n\n升至 II 阶\n") + FHero::CircuitDescription(Id, 2);
            Detail += TEXT("\n\n") + OrderDetails(Hero);
            const bool bTarget = Moving >= 0 && Moving != Slot;
            if (bTarget) Detail += TEXT("\n\n确认后从新顺序的第一项开始赋能。");
            Page.Add(FString::Printf(TEXT("%d    %s"), Slot + 1, *CircuitName(Hero, Slot)), Detail,
                bTarget ? TEXT("交换") : Moving == Slot ? TEXT("已选") : bCanSwap && Id >= 0 ? TEXT("移动") : TEXT("查看"));
        }
        if (Moving >= 0) return;
        Page.Add(TEXT("反应规则"), TEXT("火 + 水    蒸汽对中心及 2.5 米内\n另外两敌各造成 8 伤害。\n水 + 磁    导流对 4 米内另外两名\n可见敌人各造成 6 伤害。\n磁 + 火    过载对中心追加 10 伤害，\n增加 20 失衡。\n\n同一目标每秒最多反应一次。"));
        const auto* Journey = RogueJourney::Get(&Hero);
        const uint32 Discovered = Journey ? Journey->Profile.Circuits : 0;
        for (int32 Recipe = 0; Recipe < 3; ++Recipe)
        {
            const int32 A = Recipe * 4, B = ((Recipe + 1) % 3) * 4;
            if (!Hero.GetCircuitRank(A) && !Hero.GetCircuitRank(B) && !(Discovered & ((1u << A) | (1u << B)))) continue;
            const FString Material = FHero::CircuitLabel(A, 2) + TEXT("  +  ") + FHero::CircuitLabel(B, 2);
            Page.Add(FHero::CircuitLabel(18 + Recipe), Material + TEXT("\n\n") + FHero::CircuitDescription(18 + Recipe) +
                TEXT("\n\n第二、三区驿站花费 180 金。\n合为一槽，保留原顺序，每局一次。"),
                Hero.GetCombinationId() == Recipe ? TEXT("已装备") : Hero.HasCombinedCircuits() ? TEXT("已组合") : TEXT("配方"));
        }
    }

    void Show(FController& PC, bool bFromPause, int32 Section, int32 Focus, int32 Moving = -1, FString Notice = {})
    {
        FHero* Hero = Cast<FHero>(PC.GetPawn());
        if (!Hero) { PC.ShowPauseMenu(); return; }
        auto Page = MakeShared<FExpeditionPage>();
        Page->Kicker = TEXT("冒险记录    /    构筑");
        Page->Focus = Focus;
        Page->Notes = MoveTemp(Notice);
        switch (Section)
        {
        case Overview: AddSummary(*Page, *Hero, bFromPause); break;
        case Path: AddPath(*Page, *Hero); break;
        case Weapon: AddWeapons(*Page, *Hero, PC); break;
        case Ability: AddSkills(*Page, *Hero, PC); break;
        case Circuit: AddCircuits(*Page, *Hero, Moving); break;
        case Relic:
            Page->Title = TEXT("遗物");
            Page->Add(FHero::RelicLabel(Hero->GetRelicId()), FHero::RelicDescription(Hero->GetRelicId()));
            Page->Add(TEXT("精英支房"), TEXT("每区精英房提供两件不同候选。\n同时佩戴一件。保留已有遗物时，\n可选 60 金补偿，同一来源限一次。"));
            Page->Add(TEXT("本局记录"), Hero->GetCombatLedger());
            break;
        case Objective:
        {
            const auto* Session=RogueJourney::Get(Hero);
            const auto& Setup=Session && Session->IsRecording()?Session->Active.Setup:Session?Session->Profile.Setup:FExpeditionSetup();
            Page->Title=TEXT("目标与深层规则");
            Page->Add(TEXT("本局目标"),RogueUI::Plan(Setup)+TEXT("\n\n")+
                (Session?Session->TrackedGoal(*Hero):FString()),RogueProfile::ChallengeName(Setup.Challenge));
            Page->Add(TEXT("深层勘探"),RogueProfile::RuleText(Setup.Depth),FString::Printf(TEXT("等级 %d"),Setup.Depth));
            for (int32 I=Setup.Role*3;I<Setup.Role*3+3;++I)
            {
                const int32 Count=Session?Session->TrialProgress[I]:0;
                const bool Unlocked=Session && (Session->Profile.Trials&(1u<<I));
                Page->Add(RogueProfile::TrialText(I).Left(2),RogueProfile::TrialText(I)+
                    TEXT("\n\n换房或重开此房时重新计数。获得的外观可以在观景台穿戴。"),
                    FString::Printf(TEXT("%d / %d    %s"),Count,RogueProfile::TrialTargets[I],Unlocked?TEXT("已解锁"):TEXT("考验")));
            }
            break;
        }
        case Ledger:
            Page->Title = TEXT("角色数值与收支");
            Page->Add(TEXT("资源与恢复"), Hero->GetVitalReadout());
            Page->Add(TEXT("本局累计"), Hero->GetCombatLedger());
            Page->Add(TEXT("伤害来源"), Hero->GetDamageBreakdown());
            Page->Add(TEXT("各家族命中率"), Hero->GetWeaponPerformance());
            Page->Add(TEXT("成长与上限"), TEXT("4 级生命上限与当前值 +4。\n7 级护盾上限与当前值 +1。\n其他偶数级回 1 生命，奇数级回 1 盾。\n10 级封顶。\n\n常驻移速加成最高 25%，\n叠加短时效果后最高 40%。"));
            Page->Add(TEXT("普通箱付费档位"), TEXT("每区首次付费候选需 40 金，\n第二次 80 金，之后 120 金。\n只在确认领取时扣款，换区重置。"),
                FString::Printf(TEXT("下次 %d 金"), FMath::Min(3, 1 + Hero->GetPaidPurchases()) * 40));
            break;
        default: return;
        }
        if (Section != Overview) Page->Add(Moving >= 0 ? TEXT("取消交换") : TEXT("返回构筑"));
        const TWeakObjectPtr<FController> Weak(&PC);
        const auto Back = [Weak, bFromPause, Section, Moving]()
        {
            auto* Owner = Weak.Get();
            if (!Owner) return;
            if (Moving >= 0) Show(*Owner, bFromPause, Circuit, Moving);
            else if (Section != Overview) Show(*Owner, bFromPause, Overview, Section);
            else if (bFromPause) Owner->ShowPauseMenu();
            else Owner->ResumeGame();
        };
        Page->Cancel = Back;
        Page->Accept = [Weak, bFromPause, Section, Moving, Back](int32 Index)
        {
            auto* Owner = Weak.Get();
            if (!Owner) return;
            auto* Player = Cast<FHero>(Owner->GetPawn());
            if (!Player) { Back(); return; }
            if (Section == Overview && Index < Exit)
            {
                Show(*Owner, bFromPause, Index, Index == Weapon ? Player->GetWeaponIndex() % 3 : 0);
                return;
            }
            if (Section != Circuit || Index >= 3 || Moving == Index || !AtStation(*Player)) { Back(); return; }
            if (Moving < 0)
            {
                if (Player->GetCircuitId(Index) < 0) { Back(); return; }
                Show(*Owner, bFromPause, Circuit, (Index + 1) % 3, Index);
                return;
            }
            FString Result = TEXT("未调整，请检查当前槽位");
            if (Player->GetCircuitId(Moving) >= 0 && Player->SwapCircuitSlots(Moving, Index))
                Result = RogueExpedition::Checkpoint(Player) ? TEXT("已调整顺序并保存") : TEXT("已调整顺序，保存失败，请重试");
            Show(*Owner, bFromPause, Circuit, Index, -1, Result);
        };
        PC.ShowPage(Page);
    }
}

void RogueUI::Build(ARoguelitePlayerController& PC, bool bFromPause, int32 Focus)
{
    RogueBuildMenu::Show(PC, bFromPause, RogueBuildMenu::Overview, Focus);
}
