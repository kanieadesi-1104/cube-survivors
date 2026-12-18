#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteExpedition.h"

namespace RogueEventChoices
{
    enum class EAction : uint8
    {
        Leave, GiveUp, Start, TryWeapon, TakeWeapon, Keep, TakeCircuit, Heal, MarkExit,
        SurveyElite, SurveyFurnace, Pay, TakeRelic, Sell
    };

    struct FAction
    {
        EAction Kind;
        int32 Value;
    };

    static FString Result(const FRogueliteRoom& Room)
    {
        if (Room.EventState == ERogueEventState::Abandoned) return TEXT("已放弃 · 通路开放，本次远征不再重试。");
        if (Room.EventState == ERogueEventState::Failed)
        {
            if (Room.EventId == 2) return TEXT("记录员已经撤离，伏击已清除。");
            if (Room.EventId == 4) return TEXT("绞盘已损坏，打捞队撤离了。");
            return TEXT("压力已泄尽，本次挑战结束。");
        }
        const bool bOther = Room.ResultIndex == 2;
        switch (Room.EventId)
        {
        case 0: return Room.ResultIndex == 3 ? TEXT("保留了原来的武器。") : TEXT("已从武器架取走一件变体。");
        case 1: return TEXT("断桥绞盘已复位，50 金和桥梁记录已入账。");
        case 2:
            if (Room.ResultIndex == 3) return TEXT("记录员已安全通过，你保留了原有回路。");
            return bOther ? TEXT("已为记录员标记出口，获得 20 金。") : TEXT("记录员已安全通过，回路已领取。");
        case 3: return bOther ? TEXT("右闸已打开，回路已领取。") : TEXT("左闸已打开，治疗已领取。");
        case 4: return Room.ResultIndex==3 ? TEXT("沉箱已开启，你保留了原有武器。") : TEXT("沉箱已开启，武器变体已领取。");
        case 5: return bOther ? TEXT("已经在航图上标出炉旁驿站。货船到港后，可以先试用商人的武器。") : TEXT("已标记潮汐精英，遗物池包含岸灯、漂流结、闸轮芯与远潮镜。");
        case 6: return TEXT("过载锻台已冷却，回路已升阶。");
        case 7:
            if (Room.ResultIndex == 3) return TEXT("高压挑战完成，已获得 80 金并保留原有遗物。");
            return bOther ? TEXT("已完成强化喷气挑战，80 金与遗物选择已结算。") : TEXT("已泄压，治疗已领取。");
        case 8: return bOther ? TEXT("工匠已交付 30 金。") : TEXT("遗物已交换，工匠准备返程。");
        default: return TEXT("本次事件已结束。");
        }
    }
}

void ARogueliteDungeon::PrepareEventChoices(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player)
{
    if (Room.Choices[0] >= 0 || Room.EventState != ERogueEventState::Available) return;
    FRandomStream Stream(int32(uint32(RunSeed) ^ uint32(39019*(Room.EventId+1)) ^ 0x3c6ef372u));
    switch (Room.EventId)
    {
    case 0: case 4:
        Room.Choices[0] = RogueRegion::PickWeapon(Player,Stream);
        Room.Choices[1] = RogueRegion::PickWeapon(Player,Stream,Room.Choices[0]);
        if (Room.EventId==0) SetEventMarker(Room);
        break;
    case 2: case 3:
        Room.Choices[0] = RogueRegion::PickCircuit(Player,Stream,true);
        Room.Choices[1] = RogueRegion::PickCircuit(Player,Stream,true,Room.Choices[0]);
        break;
    case 7: case 8:
    {
        TArray<int32> Relics{8,9,10,11};
        Relics.Remove(Player.GetRelicId());
        Room.Choices[0] = Relics[Stream.RandRange(0,Relics.Num()-1)];
        Relics.Remove(Room.Choices[0]);
        Room.Choices[1] = Relics[Stream.RandRange(0,Relics.Num()-1)];
        break;
    }
    default: break;
    }
}

void ARogueliteDungeon::OpenEvent(FRogueliteRoom& Room)
{
    using namespace RogueEventChoices;
    using P = ARoguelitePlayerCharacter;
    using A = EAction;
    using S = ERogueEventState;
    auto* Hero = HeroInRoom(Room.Id);
    if (!Hero || Room.Type != ERogueliteRoomType::Event || ActiveRoomId != INDEX_NONE) return;
    if (Room.EventState >= S::Complete)
    {
        TArray<FExpeditionOption> Receipt;
        Receipt.Add({TEXT("继续探索"),TEXT("沿青色双纹回到主路。"),TEXT("返回"),true,ESurveyEmblem::Keep});
        if (Room.EventId==5 && Room.EventState==S::Complete && Room.ResultIndex==1)
        {
            // This is a reference to the whole tidal pool, never an extra
            // draw. The actual candidates are generated only by the chest.
            for (int32 Id=4; Id<8; ++Id)
                Receipt.Add({P::RelicLabel(Id),P::RelicDescription(Id),
                    Hero->GetRelicId()==Id ? TEXT("当前佩戴") : TEXT("精英遗物"),false,ESurveyEmblem::Relic,Id});
            Receipt[0].Detail=Rooms[6].bRewardGranted && IsRewardClaimed(6) ? TEXT("本区精英箱已领取。航图仍保留四件遗物的说明。") :
                TEXT("闸轮和灯塔指向精英房。下列四件为完整奖励池，实际候选以精英箱为准。");
        }
        RogueExpedition::Choose(this,GetPlaceName(Room),Result(Room),MoveTemp(Receipt),[](int32){});
        return;
    }
    PrepareEventChoices(Room,*Hero);
    const bool bPrize = Room.EventState == S::Prize;
    const int32 Event = Room.EventId;
    const int32 Relic = Hero->GetRelicId();
    const bool Wounded = Hero->GetHealth() < Hero->GetMaxHealth();
    TArray<FExpeditionOption> Options;
    TArray<FAction> Actions;
    auto Add = [&](A Kind,int32 Value,FString Title,FString Detail,FString Tag,bool bEnabled=true)
    {
        using Icon = ESurveyEmblem;
        FExpeditionOption Card{MoveTemp(Title),MoveTemp(Detail),MoveTemp(Tag),bEnabled};
        switch (Kind)
        {
        case A::TryWeapon: case A::TakeWeapon:
            Card.Emblem=Icon::Weapon;
            Card.Motif=Value/3;
            Card.Rank=Value%3;
            break;
        case A::TakeCircuit:
            Card.Emblem=Icon::Circuit;
            Card.Motif=Value;
            Card.Rank=FMath::Clamp(Hero->GetCircuitRank(Value)+1,1,2);
            break;
        case A::TakeRelic: Card.Emblem=Icon::Relic; Card.Motif=Value; break;
        case A::Heal: Card.Emblem=Icon::Heal; break;
        case A::MarkExit: case A::Pay: case A::Sell: Card.Emblem=Icon::Coins; break;
        case A::Keep: case A::Leave: Card.Emblem=Icon::Keep; break;
        case A::SurveyElite: case A::SurveyFurnace: Card.Emblem=Icon::Travel; break;
        case A::Start:
            if (Event==1 || Event==2) Card.Emblem=Icon::Travel;
            else if (Event==7) Card.Emblem=Icon::Coins;
            break;
        default: break;
        }
        Actions.Add(FAction{Kind,Value});
        Options.Add(MoveTemp(Card));
    };
    FString Subtitle = RogueRegion::EventBrief(Event);
    if (Event == 0 || (Event == 4 && bPrize))
    {
        Subtitle = Event == 0 ? TEXT("可在木靶处试用，离开时归还。选择带走后只在本局生效。") :
            TEXT("沉箱已打开。退出后仍能返回此处，从两件变体中选择一件。");
        for (int32 Weapon : Room.Choices)
        {
            if (Weapon < 0 || Weapon >= 18) continue;
            const FString Name = P::WeaponLabel(Weapon/3,Weapon%3);
            const FString Description = RogueRegion::WeaponTrade(*Hero,Weapon);
            const bool bNew = Hero->GetWeaponVariant(Weapon/3) != Weapon%3;
            if (Event == 0) Add(A::TryWeapon,Weapon,TEXT("试用 ")+Name,Description,TEXT("练习"),bNew);
            Add(A::TakeWeapon,Weapon,TEXT("带走 ")+Name,Description,bNew ? TEXT("免费") : TEXT("已装备"),bNew);
        }
        Add(A::Keep,0,TEXT("保留原有武器"),TEXT("结束事件，维持当前装备。"),TEXT("保留"));
    }
    else if (Event == 1)
    {
        Add(A::Start,0,TEXT("跳过断桥"),TEXT("按顺序落到三座短台，再到桥头拉下绞盘。坠落或超时扣 1 生命，可重试。"),TEXT("50 金"));
    }
    else if (Event == 2 && !bPrize)
    {
        Add(A::Start,0,TEXT("护送记录员"),TEXT("靠近记录员前进，消灭伏击。三格耐久耗尽时撤离，清敌后出门。"),TEXT("回路二选一"));
        Add(A::MarkExit,0,TEXT("在石碑上标出出口"),TEXT("免去伏击，记录员自行离开。"),TEXT("20 金"));
    }
    else if ((Event == 2 && bPrize) || Event == 3)
    {
        if (Event == 2) Subtitle = TEXT("护送成功 · 选择一片回路，离开后可返回领取。");
        else Add(A::Heal,2,TEXT("开启左闸"),TEXT("引流至浅池，恢复 2 生命。"),Wounded ? TEXT("治疗") : TEXT("生命已满"),Wounded);
        const int32 Count = Event == 2 ? 2 : 1;
        for (int32 I=0; I<Count; ++I)
        {
            const int32 Id = Room.Choices[I];
            const int32 Rank = Hero->GetCircuitRank(Id)+1;
            const FString Label = Event == 3 ? TEXT("开启右闸 · ") : TEXT("");
            Add(A::TakeCircuit,Id,Label+P::CircuitLabel(Id,FMath::Min(2,Rank)),Hero->GetCircuitComparison(Id,FMath::Min(2,Rank)),
                Rank <= 2 ? TEXT("免费") : TEXT("已满阶"),Id>=0 && Rank<=2);
        }
        if (bPrize) Add(A::Keep,0,TEXT("保留当前回路"),TEXT("不替换回路，结束事件。"),TEXT("保留"));
    }
    else if (Event == 4)
    {
        Add(A::Pay,40,TEXT("修复绞盘"),TEXT("支付后打开沉箱，领取武器变体。选择中途退出可继续领取。"),TEXT("40 金"),Hero->GetGold()>=40);
        Add(A::Start,0,TEXT("守住绞盘"),TEXT("45 秒内在 3 米圈中累计驻留 25 秒并清敌。离圈暂停，超时损坏。"),TEXT("不收费"));
    }
    else if (Event == 5)
    {
        Subtitle = TEXT("航图上画着北堤的闸轮、灯塔下的暗渠和通向赤铁的货船。选择一个优先标记。");
        Add(A::SurveyElite,0,TEXT("标记闸轮和灯塔"),TEXT("标出精英房并查看潮汐遗物池。"),TEXT("本区"));
        Add(A::SurveyFurnace,0,TEXT("追踪货船航线"),TEXT("提前标出炉旁驿站。货船到港后可免费试用商人的武器，带走需付 90 金。"),TEXT("赤铁熔炉"));
    }
    else if (Event == 6)
    {
        int32 Eligible = 0;
        for (int32 I=0; I<18; ++I) if (Hero->GetCircuitRank(I) == 1)
        {
            ++Eligible;
            if (bPrize) Add(A::TakeCircuit,I,P::CircuitLabel(I,2),Hero->GetCircuitComparison(I,2),TEXT("升阶"));
        }
        if (bPrize) Subtitle = Eligible ? TEXT("锻台已稳定 · 选择一片已持有的 I 阶回路。") : TEXT("当前没有可升阶回路，可带一片 I 阶回路回来。");
        else
        {
            Add(A::Start,0,TEXT("迎战精英护卫"),TEXT("再击败一组护卫，选择一片已持有的 I 阶回路升至 II 阶。"),TEXT("不收费"),Eligible>0);
            Add(A::Pay,100,TEXT("直接修好锻台"),TEXT("付款后获得一次升阶，离开后仍可回来使用。"),TEXT("100 金"),Eligible>0 && Hero->GetGold()>=100);
            if (!Eligible) Subtitle = TEXT("当前没有可升阶回路，持有 I 阶回路时可回来。");
        }
    }
    else if (Event == 7 && !bPrize)
    {
        Add(A::Heal,3,TEXT("泄压降温"),TEXT("安全引出蒸汽，回复 3 生命。"),Wounded ? TEXT("治疗") : TEXT("生命已满"),Wounded);
        Add(A::Start,0,TEXT("维持高压"),TEXT("在黄铜环内坚持 20 秒，四个喷口轮换。离环挑战失败。"),TEXT("80 金与遗物"));
    }
    else if (Event == 7 || Event == 8)
    {
        const FString Old = P::RelicLabel(Relic) + TEXT(" · ") + P::RelicDescription(Relic);
        Subtitle = (Event==7 ? FString(TEXT("已获得 80 金 · 当前 ")) : FString(TEXT("当前 "))) + Old;
        const int32 Count = Event == 7 ? 2 : 1;
        for (int32 I=0; I<Count; ++I)
        {
            const int32 Id = Room.Choices[I];
            Add(A::TakeRelic,Id,P::RelicLabel(Id),Hero->GetRelicComparison(Id),
                Event == 8 ? (Relic>=0 ? TEXT("交换") : TEXT("需旧遗物")) : TEXT("装备"),
                Id >= 0 && Relic != Id && (Event==7 || Relic>=0));
        }
        if (Event == 7) Add(A::Keep,0,TEXT("维持原有装备"),TEXT("保留本次挑战得到的 80 金。"),TEXT("保留"));
        else Add(A::Sell,30,TEXT("取走工钱"),TEXT("无需交出遗物，工匠委托完成。"),TEXT("30 金"));
    }
    if (!bPrize && Event != 0)
        Add(A::GiveUp,0,TEXT("永久放弃本次事件"),TEXT("本局不再重试。只想稍后再来，可直接返回场景。"),TEXT("放弃"));
    if (Options.IsEmpty()) Add(A::Leave,0,TEXT("稍后再来"),TEXT("保留已经取得的资格。"),TEXT("返回"));
    const int32 At = Room.Id;
    const S Before = Room.EventState;
    const int32 Region = FloorNumber;
    const TWeakObjectPtr<ARogueliteDungeon> Weak(this);
    RogueExpedition::Choose(this,GetPlaceName(Room),FString::Printf(TEXT("%d 金 · %s"),Hero->GetGold(),*Subtitle),MoveTemp(Options),
        [Weak,At,Region,Event,Before,Relic,Actions=MoveTemp(Actions)](int32 I)
        {
            auto* Self = Weak.Get();
            if (!Self || !Actions.IsValidIndex(I) || Self->ActiveRoomId != INDEX_NONE ||
                Self->TrialRoom!=INDEX_NONE || Self->FloorNumber!=Region) return;
            auto* Player = Self->HeroInRoom(At);
            if (!Player) return;
            auto& Target = Self->Rooms[At];
            if (Target.EventId != Event || Target.EventState != Before || Before >= S::Complete) return;
            if (Before==S::Available && !Self->IsNearService(Target,Player->GetActorLocation())) return;
            const int32 Id = Actions[I].Value;
            auto Complete = [&](const FString& Text,uint8 Choice=1)
                { Self->ResolveEvent(Target,S::Complete,Text,Choice); };
            switch (Actions[I].Kind)
            {
            case A::GiveUp: case A::Keep:
            {
                const bool Keep=Actions[I].Kind==A::Keep;
                RogueExpedition::Choose(Self,Self->GetPlaceName(Target),
                    Before==S::Prize ? TEXT("结束后将失去待领奖励。已支付的费用不会退还。") :
                        TEXT("结束后本次远征不能重试。稍后再来仍可保留选择。"),
                    {{TEXT("稍后决定"),TEXT("先返回场景，保留本次选择。"),TEXT("返回"),true,ESurveyEmblem::Keep},
                     {Keep ? TEXT("保留原有装备") : TEXT("放弃本次事件"),
                      Keep ? TEXT("不领取新的装备，结束事件。") : TEXT("结束事件，继续探索。"),TEXT("确认结束")}},
                    [Weak,At,Region,Before,Event,Keep](int32 Confirm)
                    {
                        if (Confirm!=1 || !Weak.IsValid() || Weak->FloorNumber!=Region ||
                            Weak->ActiveRoomId!=INDEX_NONE || Weak->TrialRoom!=INDEX_NONE || !Weak->HeroInRoom(At)) return;
                        auto& Current=Weak->Rooms[At];
                        if (Current.EventState!=Before || Current.EventId!=Event) return;
                        if (Keep) Weak->ResolveEvent(Current,S::Complete,TEXT("已保留原有装备"),3);
                        else Weak->ResolveEvent(Current,S::Abandoned,TEXT("本次事件已结束，通路开放"));
                    });
                return;
            }
            case A::Start:
                Self->StartEvent(Target,*Player);
                return;
            case A::TryWeapon:
                if (Player->GetWeaponVariant(Id/3) == Id%3) return;
                Player->BeginVariantTrial(Id/3,Id%3);
                if (Player->GetWeaponVariant(Id/3)==Id%3) Self->TrialRoom = At;
                return;
            case A::TakeWeapon:
                if (Player->GrantVariant(Id/3,Id%3)) Complete(TEXT("已带走 ")+P::WeaponLabel(Id/3,Id%3));
                return;
            case A::TakeCircuit:
            {
                const int32 Rank = Player->GetCircuitRank(Id)+1;
                if (Rank>2 || (Event == 6 && Rank != 2)) return;
                Self->ChooseCircuit(Id,Rank,0,[Weak,At,Event,Before,Id,Rank](bool Ok)
                {
                    if (!Ok || !Weak.IsValid() || !Weak->HeroInRoom(At)) return;
                    auto& Current = Weak->Rooms[At];
                    if (Current.EventState == Before && Current.EventId == Event)
                        Weak->ResolveEvent(Current,S::Complete,TEXT("已获得 ")+P::CircuitLabel(Id,Rank),Event==3 ? 2 : 1);
                });
                return;
            }
            case A::Heal:
                if (Player->BuyHealing(Id)) Complete(FString::Printf(TEXT("回复 %d 生命"),Id));
                return;
            case A::MarkExit:
                Player->AddGold(20);
                Complete(TEXT("已为记录员标路 · 获得 20 金"),2);
                return;
            case A::SurveyElite:
                Self->Rooms[6].bCharted = true;
                Complete(TEXT("已标记潮汐精英 · 岸灯、漂流结、闸轮芯、远潮镜"));
                Self->OpenEvent(Target);
                return;
            case A::SurveyFurnace:
                Self->bChartNextStation = true;
                Complete(TEXT("已标记炉旁驿站 · 货船到港后可试用武器"),2);
                return;
            case A::Pay:
                if (Before != S::Available) return;
                if (Event == 6)
                {
                    bool bEligible = false;
                    for (int32 C=0; C<18; ++C) bEligible |= Player->GetCircuitRank(C) == 1;
                    if (!bEligible) return;
                }
                if (Player->SpendGold(Id))
                {
                    RogueExpedition::Loot(Self,FString::Printf(TEXT("%s · −%d 金"),Self->GetPlaceName(Target),Id));
                    Self->EventPrize(Target,*Player);
                }
                return;
            case A::TakeRelic:
                if (Relic != Player->GetRelicId() || (Event==8 && Relic<0)) return;
                if (Player->GrantRelic(Id)) Complete(TEXT("已佩戴 ")+P::RelicLabel(Id),Event==7 ? 2 : 1);
                return;
            case A::Sell:
                Player->AddGold(Id);
                Complete(TEXT("工匠交付 30 金"),2);
                return;
            default: return;
            }
        });
}
