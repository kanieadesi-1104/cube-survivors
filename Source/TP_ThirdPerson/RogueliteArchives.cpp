#include "RogueliteJourney.h"
#include "RogueliteFieldNotes.h"
#include "Engine/World.h"

namespace RogueUI
{
    static const TCHAR* Chapter[] = {TEXT("第一条路"),TEXT("门后的名字"),TEXT("水流记得道路"),TEXT("仍在工作的熔炉"),TEXT("把世界留给活着的人")};
    static const TCHAR* Speaker[] = {TEXT("领航员  阿澜"),TEXT("记录员  宁"),TEXT("修理师  陆桥"),TEXT("领航员  阿澜"),TEXT("记录员  宁")};
    static const TCHAR* Words[] = {
        TEXT("“看见那三盏灯了吗？它们本来连着同一座岛。昨夜一声闷响，岛就散开了。”\n\n修理师陆桥把一截断掉的桥扣放在你的掌心。三个凹槽，分别刻着石纹、水波和火焰。\n\n“去石门、回廊和熔炉，取回定界楔。等路接通，宁就能把大家一个个找回来。”"),
        TEXT("铁盾落下，青苔里露出几列小字。宁用袖口轻轻擦过。一行是陆桥，一行是阿澜，最后一行还是空的。\n\n“小时候，每有一家人在这座岛上安顿下来，守卫就把他们的名字添到门后。”\n\n西桥上，第一盏灯亮了。"),
        TEXT("陆桥蹲在水渠边，把一片铜屑放进水里。它打着转，往山上漂去。\n\n“水从海边升到山顶？原来这是给机枢散热的回水渠。”\n\n你放下潮楔。细细的白线沿着石槽，一路指向炉塔。"),
        TEXT("一枚新铸好的桥扣掉进铁槽。接着又是一枚。没有工人的熔炉，还在不知疲倦地修补断桥。\n\n阿澜读出控制台上的最后一行记录。\n“发现新居民。地貌偏离基准。准备归零。”\n\n“原来我们每次把桥搭好，它就要再拆一次。”"),
        TEXT("三枚楔沉入界轴，齿轮停了一拍。接着，风从石门穿了过来，水车转动，铁槽里滚来一枚小小的桥扣。\n\n宁翻开名册，在最后一页画下了一条新路。\n\n“往后再有人来，我们就把路往前铺一点。”")
    };

    void ShowStory(ARoguelitePlayerController& PC,int32 Id,TFunction<void()> Back)
    {
        Id=FMath::Clamp(Id,0,4);
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=FString::Printf(TEXT("旧路手记    /    %02d"),Id);
        P->Title=Chapter[Id];
        P->Subtitle=Speaker[Id];
        P->Add(TEXT("合上手记"),Words[Id],TEXT("继续"));
        P->Cancel=Back;
        P->Accept=[Back](int32){Back();};
        PC.ShowPage(P);
        RogueExpedition::Sound(&PC,Id==2?TEXT("Mechanic"):Id==0 || Id==3?TEXT("Guide"):TEXT("Keeper"));
    }

    static void Bestiary(ARoguelitePlayerController& PC,bool Result)
    {
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("生物与机关");
        P->Kicker=TEXT("档案馆    /    预警演练");
        P->Subtitle=Result ? TEXT("选择已记录的对手可结束复盘，回到营地演练。按返回保留重试入口。") :
            TEXT("选择已遇到的对手。跟随靶场提示练习应对预警，演练不会扣血或发放奖励。");
        bool bFirst=true;
        for (int32 I=0;I<28;++I)
        {
            const bool bSeen=(J->Profile.Enemies & (1u<<I))!=0;
            const auto Type=ERogueliteEnemyType(I);
            const FString Kind=I==2 || I==5 || I==6 || I==27?TEXT("首领"): I>=21?TEXT("精英"):I==10 || I==11?TEXT("空中"):TEXT("地面");
            const FString Label=ARogueliteEnemy::SpeciesName(Type);
            if (bSeen && (bFirst || (Result && J->LastDamage.Contains(Label)))) {P->Focus=I;bFirst=false;}
            P->Add(bSeen?Label:FString::Printf(TEXT("未记录    %02d"),I+1),
                bSeen?ARogueliteEnemy::SpeciesCounter(Type)+TEXT("\n\n确认进入无伤演练。再次打开本页可换对手或切回木靶。"):
                FString(TEXT("在对应战斗房内遇见这种对手后，会记录动作、反击时机与练习模型。")),Kind,bSeen);
        }
        P->Add(TEXT("切回普通木靶"),TEXT("停止预警演练，回到基础练习。"));
        P->Accept=[&PC,J,Result](int32 I)
        {
            if (Result)
            {
                J->PendingPreview=I;
                PC.ReturnToCamp();
            }
            else
            {
                PC.ResumeGame();
                if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->StartTraining(ERogueliteEnemyType(I));
            }
        };
        P->Cancel=[&PC,Result](){ Archive(PC,Result,0); };
        PC.ShowPage(P);
    }

    static void Records(ARoguelitePlayerController& PC,bool Result,bool Favorite,int32 Index=0)
    {
        auto* J=RogueJourney::Get(&PC);
        const auto& Rows=Favorite?J->Profile.Favorites:J->Profile.History;
        auto P=MakeShared<FExpeditionPage>();
        P->Title=Favorite?TEXT("收藏的构筑"):TEXT("勘探记录");
        P->Kicker=TEXT("档案馆    /    个人成绩");
        P->Subtitle=Result?TEXT("选择记录查看完整配置，按返回可回到本局复盘。"):
            TEXT("从已完成的记录查看配置和获取顺序。当前规则版本的战役可以保留种子、装备与深层条件重新挑战。");
        P->Focus=Index;
        for (const auto& R:Rows)
        {
            const FString Status=R.Flags?TEXT(" · 辅助"):TEXT("");
            P->Add(R.Summary(),R.Details(),FString::Printf(TEXT("深层 %d%s"),R.Setup.Depth,*Status));
        }
        if (!Rows.Num()) P->Add(TEXT("暂无记录"),Favorite?TEXT("在一局冒险结算时选择“收藏构筑”。"):TEXT("结束第一次冒险后，勘探记录会出现在这里。"),TEXT("返回"));
        P->Cancel=[&PC,Result,Favorite](){Archive(PC,Result,Favorite?2:1);};
        P->Accept=[&PC,J,Result,Favorite](int32 I)
        {
            const auto& List=Favorite?J->Profile.Favorites:J->Profile.History;
            if (!List.IsValidIndex(I)) { Archive(PC,Result,Favorite?2:1);return; }
            const auto Row=List[I];
            auto Info=MakeShared<FExpeditionPage>();
            Info->Kicker=TEXT("档案馆    /    本地记录");
            Info->Title=Row.Summary();
            Info->Subtitle=RogueProfile::DisplayTime(Row.Time);
            Info->Add(TEXT("查看记录"),Row.Details(),TEXT("返回"));
            Info->Add(TEXT("再试这张图"),TEXT("保留原种子、起手装备和深层规则。角色成长从头开始。\n\n")+Row.Details(),TEXT("重试"),
                !Result && Row.Rules==RogueProfile::Rules && !J->Profile.Saved.Exists());
            Info->Add(TEXT("回放航图"),Row.Stops.IsEmpty()?TEXT("这份记录没有房间足迹。"):
                TEXT("按到访顺序回看房间、支线、折返和当时的生命、金币。"),
                FString::Printf(TEXT("%d 站"),Row.EarlierStops+Row.Stops.Num()),!Row.Stops.IsEmpty());
            if (Favorite) Info->Add(TEXT("取消收藏"),TEXT("只从收藏夹移除，不修改历史成绩。"));
            Info->Cancel=[&PC,I,Result,Favorite](){Records(PC,Result,Favorite,I);};
            Info->Accept=[&PC,I,J,Row,Result,Favorite](int32 K)
            {
                if (!K) Records(PC,Result,Favorite,I);
                else if (K==1)
                {
                    J->Active=Row;
                    if (auto* Mode=PC.GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->ReplayAdventure(true);
                }
                else if (K==2)
                    RouteBook(PC,Row,[&PC,I,Result,Favorite](){Records(PC,Result,Favorite,I);});
                else Confirm(PC,TEXT("取消这份收藏？"),Row.Details(),TEXT("取消收藏"),[&PC,J,I,Result]()
                {
                    if (J->Profile.Favorites.IsValidIndex(I)) J->Profile.Favorites.RemoveAt(I);
                    J->Save();
                    Records(PC,Result,true,I);
                },[&PC,I,Result](){Records(PC,Result,true,I);});
            };
            PC.ShowPage(Info);
        };
        PC.ShowPage(P);
    }
    static void IndexPage(ARoguelitePlayerController& PC,bool Result,int32 Kind)
    {
        auto* J=RogueJourney::Get(&PC);
        auto P=MakeShared<FExpeditionPage>();
        const auto& F=J->Profile;
        P->Title=Kind==7?TEXT("沿途手记"):Kind==3?TEXT("旧路手记"):Kind==4?TEXT("地区见闻"):Kind==5?TEXT("回路图鉴"):TEXT("遗物图鉴");
        P->Kicker=TEXT("档案馆    /    记录员  宁");
        if (Kind==3)
        {
            for (int32 I=0;I<5;++I)
            {
                const bool bRead=I==0 || (F.Stories & (1u<<(I-1)))!=0;
                P->Add(Chapter[I],bRead?FString(Words[I]):TEXT("完成以下地区的任务后开放。\n")+RogueProfile::Region(I),
                    bRead?TEXT("阅读"):TEXT("尚未记录"),bRead);
            }
        }
        else if (Kind==7)
        {
            for (int32 I=0;I<RogueNotes::Count;++I)
            {
                const bool Recorded=(F.FieldNotes & (1u<<I))!=0;
                const auto& Letter=RogueNotes::At(I);
                const FString Caption=FString::Printf(TEXT("%02d   %s"),I+1,Recorded?Letter.Title:TEXT("未发现"));
                const FString Body=Recorded?FString::Printf(TEXT("%s%s%s\n\n%s"),Letter.Lines[0],Letter.Lines[1],
                    Letter.Lines[2],Letter.Postscript):RogueNotes::Hint(I);
                P->Add(Caption,Body,RogueProfile::Region(I/3+1));
            }
        }
        else if (Kind==4)
        {
            for (int32 I=0;I<9;++I)
            {
                const auto& S=F.Events[I];
                P->Add(RogueProfile::PointName(I),S.IsEmpty()?FString(TEXT("在事件房做出选择后，记录会在这里出现。")):S,
                    RogueProfile::Region(I/3+1),!S.IsEmpty());
            }
        }
        else
        {
            for (int32 I=0;I<(Kind==5?21:12);++I)
            {
                using H=ARoguelitePlayerCharacter;
                const bool bFound=((Kind==5?F.Circuits:F.Relics) & (1u<<I))!=0;
                const FString Description=Kind==5 ? H::CircuitDescription(I)+(I<18?TEXT("\n\n二阶    ")+H::CircuitDescription(I,2):FString()) : H::RelicDescription(I);
                const FString Hint=Kind==5 ? (I<18 ? TEXT("获得这片回路后记录。可在补给箱或驿站寻找。"):TEXT("合成后记录。前往工坊查看配方。")) :
                    TEXT("在区域内通过精英或守卫等途径取得这件遗物。");
                P->Add(Kind==5?H::CircuitLabel(I):H::RelicLabel(I),bFound?Description:Hint,bFound?TEXT("已记录"):TEXT("未收集"),bFound);
            }
        }
        P->Subtitle=TEXT("选择条目阅读详情，按返回回到档案目录。");
        const auto Back=[&PC,Result,Kind](){Archive(PC,Result,Kind);};
        P->Cancel=Back;
        P->Accept=[&PC,Kind,Back](int32 I){ if (Kind==3) ShowStory(PC,I,Back);else Back(); };
        PC.ShowPage(P);
    }
    void Archive(ARoguelitePlayerController& PC,bool bFromResult,int32 Focus)
    {
        const auto& F=RogueJourney::Get(&PC)->Profile;
        auto P=MakeShared<FExpeditionPage>();
        P->Title=TEXT("档案馆");
        P->Kicker=TEXT("回响营地    /    记录员  宁");
        P->Subtitle=FString::Printf(TEXT("清场 %d 次   ·   通关 %d 次   ·   深层最高通过 %d 级   ·   勘测点 %d"),F.Rooms,F.Wins,F.CompletedDepth,F.Points);
        auto Count=[](uint32 Mask,int32 Size)
        {
            int32 Bits=0;
            for (int32 I=0;I<Size;++I) Bits+=(Mask>>I)&1u;
            return FString::Printf(TEXT("%d / %d"),Bits,Size);
        };
        int32 Seen=0;
        for (const auto& E:F.Events) if (!E.IsEmpty()) ++Seen;
        P->Add(TEXT("生物与机关"),TEXT("读懂预警、练习闪避、寻找反击时机。已经见过的机械与生物可以在木靶上模拟。"),Count(F.Enemies,28));
        P->Add(TEXT("勘探记录"),TEXT("最近四十次冒险。回放航图，查看职业、用时、种子、交易、回路与最后一击。"),FString::FromInt(F.History.Num()));
        P->Add(TEXT("构筑收藏"),TEXT("从结算页保存的构筑和获取顺序。"),FString::FromInt(F.Favorites.Num()));
        P->Add(TEXT("旧路手记"),TEXT("三枚定界楔的来历与重连后的故事。"),Count((F.Stories<<1)|1u,5));
        P->Add(TEXT("地区见闻"),TEXT("在岔路上遇见的人与做过的决定。"),FString::Printf(TEXT("%d / 9"),Seen));
        P->Add(TEXT("回路图鉴"),TEXT("十八种基础回路和三种组合，记录实际发现的效果。"),Count(F.Circuits,21));
        P->Add(TEXT("遗物图鉴"),TEXT("每次只能佩戴一件，替换时旧效果消失。"),Count(F.Relics,12));
        P->Add(TEXT("沿途手记"),TEXT("三只羊、一盏船灯和一串铜铃。靠近主路上的白纸收录手记，在地图上读原文，回营读大家的补记。"),Count(F.FieldNotes,RogueNotes::Count));
        P->Add(bFromResult?TEXT("返回结算"):TEXT("返回任务台"));
        P->Focus=Focus;
        P->Accept=[&PC,bFromResult](int32 I)
        {
            if (!I) Bestiary(PC,bFromResult);
            else if (I==1 || I==2) Records(PC,bFromResult,I==2);
            else if (I<=7) IndexPage(PC,bFromResult,I);
            else if (bFromResult) PC.ShowRunResult();
            else Camp(PC);
        };
        P->Cancel=[&PC,bFromResult](){if (bFromResult) PC.ShowRunResult();else PC.ResumeGame();};
        PC.ShowPage(P);
    }

    void Tips(ARoguelitePlayerController& PC,TFunction<void()> Back)
    {
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("回响营地    /    勘探手册");
        P->Title=TEXT("从木靶到界轴");
        P->Subtitle=TEXT("按键按照当前设备和自定义绑定显示。选择章节阅读，确认或返回关闭手册。");
        using A=ESurveyAction;
        auto Input=[&PC](A K){return PC.Binding(K)+TEXT("    ")+FSurveyControls::ActionName(K)+TEXT("\n");};
        P->Add(TEXT("移动与观察"),(PC.UsingPad()?FString(TEXT("左摇杆移动，右摇杆转动视角。\n")):
            Input(A::Forward)+Input(A::Back)+Input(A::Left)+Input(A::Right)+TEXT("鼠标转动视角。\n"))+
            Input(A::Jump)+Input(A::Dash)+TEXT("闪避沿移动方向释放。注意保留下一次闪避的体力。"));
        P->Add(TEXT("手动战斗"),Input(A::Attack)+Input(A::Aim)+Input(A::Reload)+Input(A::Cycle)+Input(A::Skill)+Input(A::Burst)+
            TEXT("小刀、冲锋枪、步枪支持持续攻击。其他武器按一次攻击一次。"));
        P->Add(TEXT("互动与冒险"),Input(A::Interact)+Input(A::Compare)+Input(A::Map)+Input(A::Build)+Input(A::Pause)+
            TEXT("每间战斗房清场后领取一次宝箱。银箱先选路线，再选进阶。留意免费选项。"));
        P->Add(TEXT("剑士与枪手"),TEXT("剑士\n长刃能在一挥里打中多名敌人，也能斩落可消除的弹体。小刀适合贴住同一目标。\n\n枪手\n瞄准弱点并留意枪口遮挡。短枪近距压制，步枪适合调换目标。手动换弹与空匣自动换弹的收益不同。"));
        P->Add(TEXT("预警与反击"),TEXT("直线指向射击，扇面表示横扫，圆圈标记落点。落点锁定后再向侧面闪避。\n\n飞敌会在俯冲或射击之后下降，抓住这段时间反击。精英失衡后有短暂的保护时间。"));
        P->Add(TEXT("回路与遗物"),TEXT("三个回路槽按顺序赋能。相同回路可以升阶，二阶材料在第二区起可花 180 金组合。\n\n火与水产生蒸汽，水与电产生导流，电与火产生过载。遗物同时只能生效一件。"));
        P->Add(TEXT("探索与地图"),TEXT("金色线通向守卫，青色线连接支路。清完三间主战斗房后守卫门开放。\n\n地图里用方向键选择房间，确认标记，再次确认取消。菱形是战斗，方框是驿站，问号是未知地点。"));
        P->Add(TEXT("保存与撤回"),TEXT("清场、选卡、交易、区域切换会更新安全断点。战斗中退出会重新进行本房。\n\n主动撤回或生命耗尽会结束本局，清空临时装备与金币。勘测点、蓝图、图鉴和营地进度保留。"));
        P->Add(TEXT("定界楔"),TEXT("每区的守卫金箱藏着一枚楔，集齐三枚后进入界轴中庭。\n\n机枢封锁时前往对应楔台，持续交互一秒。受击或离开会打断动作，利用攻击收招或掩体靠近。"));
        P->Accept=[Back](int32){Back();};
        P->Cancel=MoveTemp(Back);
        PC.ShowPage(P);
    }
}
