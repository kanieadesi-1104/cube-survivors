#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteExpedition.h"
#include "Kismet/GameplayStatics.h"

namespace RogueRegion
{
    int32 PickWeapon(const ARoguelitePlayerCharacter& Player, FRandomStream& Stream, int32 Exclude)
    {
        TArray<int32> Available, Loans;
        const int32 First = Player.GetRole() == ERogueliteRole::Swordfighter ? 0 : 3;
        for (int32 Family=First; Family<First+3; ++Family) for (int32 Variant : {1,2})
        {
            const int32 Id = 3*Family+Variant;
            if (Id == Exclude || Player.GetWeaponVariant(Family) == Variant) continue;
            (Player.CanOfferVariant(Family,Variant) ? Available : Loans).Add(Id);
        }
        // If a fresh slot lacks two blueprints, borrow the missing forms for this expedition only.
        const TArray<int32>& Pool = Available.IsEmpty() ? Loans : Available;
        return Pool.IsEmpty() ? INDEX_NONE : Pool[Stream.RandRange(0,Pool.Num()-1)];
    }

    FString WeaponTrade(const ARoguelitePlayerCharacter& Player, int32 Weapon)
    {
        if (Weapon < 0 || Weapon >= 18) return TEXT("暂无可用形态");
        const int32 Family = Weapon/3, Form = Weapon%3;
        const bool bLoan = !RogueExpedition::HasVariant(&Player,Family,Form);
        const FString Comparison = Player.GetWeaponComparison(Family,Form);
        return bLoan ? TEXT("本局借用 · ")+Comparison : Comparison;
    }

    int32 PickCircuit(const ARoguelitePlayerCharacter& Player, FRandomStream& Stream, bool bNewOnly, int32 Exclude)
    {
        TArray<int32> Available, Upgrades;
        for (int32 Id=0; Id<18; ++Id)
        {
            if (Id == Exclude || !Player.CanOfferCircuit(Id)) continue;
            const int32 Rank = Player.GetCircuitRank(Id);
            if (Rank == 0) Available.Add(Id);
            else if (Rank == 1 && !bNewOnly) Upgrades.Add(Id);
        }
        const auto& Pool = !Upgrades.IsEmpty() && Stream.FRand() < .5f ? Upgrades : Available;
        return Pool.IsEmpty() ? INDEX_NONE : Pool[Stream.RandRange(0,Pool.Num()-1)];
    }
}

ARoguelitePlayerCharacter* ARogueliteDungeon::HeroInRoom(int32 RoomId) const
{
    if (!bStarted || !Mode || Mode->IsRunOver() || CurrentRoomId != RoomId || !Rooms.IsValidIndex(RoomId)) return nullptr;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    return Hero && !Hero->IsDead() && FindRoom(Hero->GetActorLocation()) == RoomId ? Hero : nullptr;
}

void ARogueliteDungeon::Restock(ARoguelitePlayerCharacter& Player)
{
    FRandomStream Stream(int32(uint32(RunSeed) ^ uint32(FloorNumber*7759 + (Station.bRefreshed ? 1957 : 2137))));
    if (!Station.bCircuitSold) Station.Circuit = RogueRegion::PickCircuit(Player,Stream,false,Station.Circuit);
    if (!Station.bWeaponSold) Station.Weapon = RogueRegion::PickWeapon(Player,Stream,Station.Weapon);
}

void ARogueliteDungeon::ChooseCircuit(int32 Id, int32 Rank, int32 Cost, TFunction<void(bool)> Callback)
{
    auto* Hero = HeroInRoom(CurrentRoomId);
    if (!Hero || Id < 0 || Id >= 18 || Hero->GetCircuitRank(Id)+1 != Rank || Cost < 0 || Hero->GetGold() < Cost ||
        (Cost>0 && (!Hero->CanOfferCircuit(Id) || Cost!=(Rank==1 ? 60 : 100))))
    {
        Callback(false);
        return;
    }
    if (Hero->GetCircuitRank(Id) > 0 || Hero->GetCircuitId(0) < 0 || Hero->GetCircuitId(1) < 0 || Hero->GetCircuitId(2) < 0)
    {
        Callback(Hero->GrantCircuit(Id,Rank,INDEX_NONE,Cost));
        return;
    }
    TArray<FExpeditionOption> Slots;
    TArray<FIntPoint,TInlineAllocator<3>> Seen;
    for (int32 I=0; I<3; ++I)
    {
        const int32 Old = Hero->GetCircuitId(I);
        const int32 Grade = Hero->GetCircuitRank(Old);
        Seen.Emplace(Old,Grade);
        Slots.Add({TEXT("移除 ")+Hero->CircuitLabel(Old,Grade),Hero->GetCircuitComparison(Id,Rank,I),
            Old >= 18 ? TEXT("放弃组合") : TEXT("替换"),true,ESurveyEmblem::Circuit,Old,Grade});
    }
    const TWeakObjectPtr<ARogueliteDungeon> Weak(this);
    const int32 At = CurrentRoomId;
    const int32 Level = FloorNumber;
    RogueExpedition::Choose(this,Hero->CircuitLabel(Id,Rank),
        FString::Printf(TEXT("选择要移除的回路 · 余额 %d 金 · 确认支付 %d 金"),Hero->GetGold(),Cost),MoveTemp(Slots),
        [Weak,At,Level,Id,Rank,Cost,Callback,Seen=MoveTemp(Seen)](int32 Slot)
        {
            if (!Weak.IsValid() || Weak->FloorNumber != Level || Slot < 0 || Slot >= 3) return;
            auto* Player = Weak->HeroInRoom(At);
            if (!Player || Weak->ActiveRoomId != INDEX_NONE || Player->GetCircuitRank(Id) != 0 ||
                Player->GetCircuitId(Slot)!=Seen[Slot].X || Player->GetCircuitRank(Seen[Slot].X)!=Seen[Slot].Y) return;
            const FRogueliteRoom& Room = Weak->Rooms[At];
            if (At == 7)
            {
                if (!Weak->IsNearService(Room,Player->GetActorLocation()) || Weak->TrialRoom!=INDEX_NONE ||
                    Rank!=1 || Cost!=60 || !Player->CanOfferCircuit(Id) ||
                    Weak->Station.bCircuitSold || Weak->Station.Circuit != Id) return;
            }
            else
            {
                const bool Escort = Room.EventId==2 && Room.EventState==ERogueEventState::Prize &&
                    (Room.Choices[0]==Id || Room.Choices[1]==Id);
                const bool Sluice = Room.EventId==3 && Room.EventState==ERogueEventState::Available && Room.Choices[0]==Id;
                if ((!Escort && !Sluice) || Cost != 0) return;
            }
            Callback(Player->GrantCircuit(Id,Rank,Slot,Cost));
        });
}

void ARogueliteDungeon::OpenStation(int32 Page, FString Message, int32 InitialIndex)
{
    using P = ARoguelitePlayerCharacter;
    using Icon = ESurveyEmblem;
    P* Hero = HeroInRoom(7);
    if (!Hero || ActiveRoomId != INDEX_NONE || TrialRoom != INDEX_NONE || !IsNearService(Rooms[7],Hero->GetActorLocation())) return;
    const int32 Balance = Hero->GetGold(), Heal = Depth >= 3 ? 1 : 2;
    const bool Wounded = Hero->GetHealth() < Hero->GetMaxHealth();
    const int32 Id = Station.Circuit;
    const int32 Weapon = Station.Weapon;
    const bool bShipment = FloorNumber == 3 && bChartNextStation && Rooms[7].bCharted;
    const bool bNewWeapon = Weapon >= 0 && Hero->GetWeaponVariant(Weapon/3) != Weapon%3;
    const int32 Rank = Id < 0 ? 3 : Station.bCircuitSold ? FMath::Max(1,Hero->GetCircuitRank(Id)) : Hero->GetCircuitRank(Id)+1;
    const int32 Cost = Rank == 1 ? 60 : 100;
    const bool bCanOffer=Hero->CanOfferCircuit(Id);
    const auto Profession = Hero->GetRole();
    const int32 Other = 1-Hero->GetSkillIndex();
    const bool SkillReady = Hero->CanEquipSkill(Other);
    TArray<FExpeditionOption> Options;
    FString Title = GetPlaceName(Rooms[7]);
    if (Page == 0)
    {
        Options.Add({FloorNumber == 1 ? TEXT("树荫补给") : FloorNumber == 2 ? TEXT("岸灯补给") : TEXT("炉旁补给"),
            FString::Printf(TEXT("回复 %d 生命，本区一次"),Heal),
            Station.bFreeHeal ? TEXT("已领取") : Wounded ? TEXT("免费") : TEXT("生命已满"),Wounded && !Station.bFreeHeal,Icon::Heal});
        Options.Add({bShipment ? TEXT("商人 · 货船到港") : TEXT("商人"),
            bShipment ? TEXT("航图指引货船抵达。未售出的武器可先试用，再决定是否购买。另售治疗与回路。") :
            TEXT("额外治疗、回路和武器变体。可花 30 金刷新一次。"),TEXT("查看货架"),true,Icon::Coins});
        Options.Add({TEXT("切换为 ")+P::SkillLabel(Profession,Other),SkillReady ? P::SkillDescription(Profession,Other)+TEXT(" · 更换后需等待完整冷却") :
            TEXT("当前职业击败首位守卫后解锁。"),SkillReady ? TEXT("免费") : TEXT("未解锁"),SkillReady});
        Options.Add({TEXT("调整回路顺序"),TEXT("交换两个插槽，按新的顺序轮换赋能。"),TEXT("调整")});
        if (FloorNumber >= 2) Options.Add({TEXT("组合台"),TEXT("两片 II 阶回路组合为一片，腾出一个槽。"),TEXT("查看配方")});
        Options.Add({TEXT("保存并退出"),TEXT("从本驿站继续，保留本局装备、冷却和交易。"),TEXT("返回标题"),true,Icon::Keep});
    }
    else if (Page == 1)
    {
        Title = bShipment ? TEXT("驿站商人 · 货船到港") : TEXT("驿站商人");
        auto Price = [Balance](int32 Amount,bool bSold) -> FString
        {
            if (bSold) return TEXT("已售罄");
            return Balance<Amount ? FString::Printf(TEXT("%d 金 · 还差 %d"),Amount,Amount-Balance) :
                FString::Printf(TEXT("%d 金"),Amount);
        };
        Options.Add({TEXT("额外治疗"),TEXT("恢复 3 生命，每站一次。"),
            !Wounded && !Station.bPaidHeal ? FString(TEXT("生命已满")) : Price(60,Station.bPaidHeal),
            Wounded && !Station.bPaidHeal && Balance>=60,Icon::Heal});
        Options.Add({Id < 0 ? FString(TEXT("暂无回路")) : P::CircuitLabel(Id,FMath::Min(2,Rank)),
            Station.bCircuitSold ? P::CircuitDescription(Id,Rank) :
                Rank > 2 ? FString(TEXT("已达最高阶。")) : Hero->GetCircuitComparison(Id,Rank),
            Station.bCircuitSold || bCanOffer ? Price(Cost,Station.bCircuitSold) :
                FString(Rank>2 ? TEXT("已满阶") : TEXT("缺少前置")),
            !Station.bCircuitSold && bCanOffer && Balance>=Cost,
            Id>=0 ? Icon::Circuit : Icon::Choice,FMath::Max(0,Id),Id<0 ? 0 : FMath::Min(2,Rank)});
        Options.Add({Weapon < 0 ? FString(TEXT("暂无变体")) : P::WeaponLabel(Weapon/3,Weapon%3),
            RogueRegion::WeaponTrade(*Hero,Weapon),!Station.bWeaponSold && !bNewWeapon ? FString(TEXT("已装备")) : Price(90,Station.bWeaponSold),
            !Station.bWeaponSold && bNewWeapon && Balance>=90,Weapon>=0 ? Icon::Weapon : Icon::Choice,
            FMath::Max(0,Weapon)/3,FMath::Max(0,Weapon)%3});
        Options.Add({TEXT("刷新货架"),TEXT("更换未售出的回路和变体。已购买的商品不会补货。"),
            Station.bRefreshed ? FString(TEXT("已刷新")) : Price(30,false),
            !Station.bRefreshed && (!Station.bWeaponSold || !Station.bCircuitSold) && Balance>=30,Icon::Coins});
        if (bShipment)
        {
            Options.Add({Weapon < 0 ? FString(TEXT("暂无试用品")) : TEXT("试用 ")+P::WeaponLabel(Weapon/3,Weapon%3),
                TEXT("到金环中的木靶试招。交互或离站时归还。要带走这件武器，请归还后在货架购买。"),
                Station.bWeaponSold ? TEXT("已售罄") : bNewWeapon ? TEXT("免费试用") : TEXT("已装备"),
                !Station.bWeaponSold && bNewWeapon,Weapon>=0 ? Icon::Weapon : Icon::Choice,
                FMath::Max(0,Weapon)/3,FMath::Max(0,Weapon)%3});
        }
        Options.Add({TEXT("返回驿站"),TEXT("保留当前货架与余额。"),TEXT("返回")});
    }
    else if (Page == 2)
    {
        Title = TEXT("回路顺序");
        for (int32 I=0; I<3; ++I)
        {
            const int32 J = (I+1)%3;
            auto Name = [&](int32 Slot)
            {
                const int32 Item = Hero->GetCircuitId(Slot);
                return Item < 0 ? FString(TEXT("空槽")) : P::CircuitLabel(Item,Hero->GetCircuitRank(Item));
            };
            Options.Add({FString::Printf(TEXT("%d · %s    ↔    %d · %s"),I+1,*Name(I),J+1,*Name(J)),
                TEXT("交换后从第一片有效回路开始赋能。"),TEXT("交换"),Hero->GetCircuitId(I) != Hero->GetCircuitId(J)});
        }
        Options.Add({TEXT("返回驿站"),TEXT("保留当前顺序。"),TEXT("返回")});
    }
    else
    {
        Title = TEXT("回路组合台");
        const TCHAR* Materials[] = {TEXT("余烬锋 II 与凝露 II"),TEXT("凝露 II 与鸣电 II"),TEXT("鸣电 II 与余烬锋 II")};
        for (int32 Recipe=0; Recipe<3; ++Recipe)
        {
            const bool bReady = Hero->CanCombineCircuits(Recipe,FloorNumber);
            Options.Add({P::CircuitLabel(18+Recipe),FString::Printf(TEXT("消耗%s · %s · 腾出一槽"),
                Materials[Recipe],*P::CircuitDescription(18+Recipe)),Hero->HasCombinedCircuits() ? TEXT("本局已组合") :
                bReady ? TEXT("180 金") : TEXT("材料未齐"),bReady && Balance>=180,Icon::Circuit,18+Recipe,2});
        }
        Options.Add({TEXT("返回驿站"),TEXT("每局只能组合一次。替换掉组合回路也不会返还机会。"),TEXT("返回")});
    }
    const FString Summary = FString::Printf(TEXT("%d 金 · 生命 %.1f / %.0f · %s%s%s"),Balance,
        Hero->GetHealth(),Hero->GetMaxHealth(),*P::SkillLabel(Profession,Hero->GetSkillIndex()),
        Message.IsEmpty() ? TEXT("") : TEXT(" · "),*Message);
    const TWeakObjectPtr<ARogueliteDungeon> Weak(this);
    const int32 Level = FloorNumber;
    auto Done = [Weak,Page,Level](bool Success,const FString& Label,int32 Selected)
    {
        if (!Weak.IsValid() || Weak->FloorNumber != Level || !Weak->HeroInRoom(7)) return;
        if (Success)
        {
            RogueExpedition::Loot(Weak.Get(),Label);
            RogueExpedition::Sound(Weak.Get(),TEXT("Trade"),Weak->Rooms[7].Center);
            if (Weak->Mode->UsesJourneyFlow() && !RogueExpedition::Checkpoint(Weak.Get()))
            {
                Weak->OpenStation(Page,TEXT("已生效 · 存档失败，请重试保存"),Selected);
                return;
            }
        }
        // Keep focus on the completed transaction. Repeated confirmation
        // must never jump to the first shelf and purchase healing.
        Weak->OpenStation(Page,Success ? Label : FString(TEXT("未成交 · 请检查资格与余额")),Selected);
    };
    RogueExpedition::Choose(this,MoveTemp(Title),Summary,MoveTemp(Options),
        [Weak,Level,Page,Heal,Id,Rank,Cost,Weapon,Other,bShipment,Done](int32 I)
        {
            auto* Self = Weak.Get();
            if (!Self || Self->FloorNumber != Level || Self->ActiveRoomId != INDEX_NONE || Self->TrialRoom != INDEX_NONE) return;
            auto* Player = Self->HeroInRoom(7);
            if (!Player || !Self->IsNearService(Self->Rooms[7],Player->GetActorLocation())) return;
            FRogueStation& Shop = Self->Station;
            if (Page == 0)
            {
                if (I == 0)
                {
                    const bool Ok = !Shop.bFreeHeal && Player->BuyHealing(Heal);
                    Shop.bFreeHeal |= Ok;
                    Done(Ok,TEXT("免费治疗已领取"),I);
                }
                else if (I == 1) Self->OpenStation(1);
                else if (I == 2) Done(Player->EquipSkill(Other),TEXT("已装备 ")+P::SkillLabel(Player->GetRole(),Other),I);
                else if (I == 3) Self->OpenStation(2);
                else if (I == 4 && Level >= 2) Self->OpenStation(3);
                else if (I == (Level>=2 ? 5 : 4)) RogueExpedition::SaveAndExit(Self);
                return;
            }
            if (Page == 1)
            {
                if (I == 0)
                {
                    const bool Ok = !Shop.bPaidHeal && Player->BuyHealing(3,60);
                    Shop.bPaidHeal |= Ok;
                    Done(Ok,TEXT("额外治疗 · −60 金"),I);
                }
                else if (I == 1 && Id >= 0 && Shop.Circuit == Id && !Shop.bCircuitSold && Rank <= 2)
                {
                    Self->ChooseCircuit(Id,Rank,Cost,[Weak,Id,Rank,Cost,Done](bool Ok)
                    {
                        if (!Weak.IsValid()) return;
                        Weak->Station.bCircuitSold |= Ok;
                        Done(Ok,FString::Printf(TEXT("%s · −%d 金"),*P::CircuitLabel(Id,Rank),Cost),1);
                    });
                }
                else if (I == 2 && Weapon>=0 && Shop.Weapon==Weapon && !Shop.bWeaponSold)
                {
                    const bool Ok = Player->GrantVariant(Weapon/3,Weapon%3,90);
                    Shop.bWeaponSold |= Ok;
                    Done(Ok,P::WeaponLabel(Weapon/3,Weapon%3)+TEXT(" · −90 金"),I);
                }
                else if (I == 3)
                {
                    const bool Ok = !Shop.bRefreshed && (!Shop.bCircuitSold || !Shop.bWeaponSold) && Player->SpendGold(30);
                    if (Ok) { Shop.bRefreshed = true; Self->Restock(*Player); }
                    Done(Ok,TEXT("货架已刷新 · −30 金"),I);
                }
                else if (I == 4 && bShipment)
                {
                    if (!Self->bChartNextStation || !Self->Rooms[7].bCharted || Shop.bWeaponSold ||
                        Weapon < 0 || Weapon != Shop.Weapon || Player->GetWeaponVariant(Weapon/3)==Weapon%3) return;
                    Player->BeginVariantTrial(Weapon/3,Weapon%3);
                    if (Player->GetWeaponVariant(Weapon/3)==Weapon%3) Self->TrialRoom = 7;
                }
                else Self->OpenStation();
                return;
            }
            if (I < 0 || I > 2) { Self->OpenStation(); return; }
            if (Page == 2) Done(Player->SwapCircuitSlots(I,(I+1)%3),TEXT("顺序已保存"),I);
            else Done(Player->CombineCircuits(I,Level),P::CircuitLabel(18+I)+TEXT(" · −180 金"),I);
        },{},InitialIndex);
}
