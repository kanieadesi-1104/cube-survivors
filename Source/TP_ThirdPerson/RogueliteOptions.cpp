#include "RogueliteJourney.h"
#include "Engine/Engine.h"
#include "Containers/Ticker.h"
#include "GameFramework/GameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"

namespace RogueUI
{
    static FString Percent(float Value){return FString::Printf(TEXT("%d %%"),FMath::RoundToInt(100*Value));}
    static FString Toggle(bool Value){return Value?TEXT("开"):TEXT("关");}
    static void Step(float& V,int32 Delta,float Low=0,float High=1,float Amount=.1f)
    {
        V=FMath::Clamp(FMath::RoundToFloat((V+Delta*Amount)*100)/100.f,Low,High);
    }

    static void Quick(ARoguelitePlayerController& PC, int32 Index)
    {
        auto& C=PC.Controls;
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("回响营地    /    初次抵达");
        P->PreviewSection=9;
        P->Title=TEXT("准备好出发了吗？");
        P->Subtitle=TEXT("使用左右方向键调整。按确认保留选择，或按返回跳过。所有选项都能在设置中再次修改。");
        P->Add(TEXT("进入标题画面"),TEXT("沿三条旧路取回定界楔，让营地的桥重新接到中央机枢。\n\n进入营地后可以试招、切换职业，或直接走向金色石门。"),TEXT("确认"));
        P->Add(TEXT("对白字幕"),TEXT("显示营地人物和故事中的对白。关闭后，重要交互和危险警告仍然保留。"),Toggle(C.bSubtitles));
        P->Add(TEXT("界面缩放"),TEXT("调整战斗信息和详细说明的字号。"),Percent(C.HUDScale));
        P->Add(TEXT("镜头灵敏度"),TEXT("调整鼠标和右摇杆转速。瞄准速度可单独设置。"),Percent(PC.UsingPad()?C.LookSpeed:C.Sensitivity));
        P->Add(TEXT("辅助瞄准"),TEXT("适度修正近准星的瞄准方向。弱点命中仍以实际弹道为准。"),Percent(C.Assist));
        P->Focus=Index;
        auto Done=[&PC]()
        {
            PC.Controls.Save();
            if (auto* J=RogueJourney::Get(&PC))
            {
                J->Profile.bIntroduced=true;
                J->Save();
                PC.ShowPage(Home(PC),ERogueliteMenuScreen::Main);
            }
        };
        P->Adjust=[&PC](int32 I,int32 D)
        {
            auto& V=PC.Controls;
            if (I==1) V.bSubtitles=!V.bSubtitles;
            else if (I==2) Step(V.HUDScale,D,.8f,1.35f,.05f);
            else if (I==3) Step(PC.UsingPad()?V.LookSpeed:V.Sensitivity,D,.25f,2.5f);
            else if (I==4) Step(V.Assist,D);
            else return;
            Quick(PC,I);
        };
        P->Accept=[Done,Adjust=P->Adjust](int32 I){ if (I==0) Done();else Adjust(I,1); };
        P->Cancel=Done;
        PC.ShowPage(P,ERogueliteMenuScreen::Main);
    }
    void FirstRun(ARoguelitePlayerController& PC){ Quick(PC,0); }

    static void OpenSettings(ARoguelitePlayerController& PC,int32 Section,int32 I=0)
    { PC.ShowPage(Settings(PC,Section,I),ERogueliteMenuScreen::Settings); }

    static void PreviewDisplay(ARoguelitePlayerController& PC,UGameUserSettings& Video,int32 Row,FIntPoint Size,EWindowMode::Type Mode)
    {
        const FIntPoint OldSize=Video.GetScreenResolution();
        const EWindowMode::Type OldMode=Video.GetFullscreenMode();
        if (OldMode==Mode && OldSize==Size) return;
        Video.SetScreenResolution(Size);
        Video.SetFullscreenMode(Mode);
        // Do not persist an unconfirmed mode. A crash or a lost window before
        // confirmation must not put the next launch on the wrong display.
        Video.ApplyResolutionSettings(false);
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=TEXT("设置    /    画面与显示");
        P->Title=TEXT("保留这次显示更改吗？");
        P->Subtitle=TEXT("15 秒后自动恢复。");
        P->RevertAt=FPlatformTime::Seconds()+15.;
        const FString Detail=Mode==EWindowMode::Windowed ?
            FString::Printf(TEXT("窗口模式    %d × %d\n\n检查画面四周是否完整，确认后记住这个尺寸。"),Size.X,Size.Y) :
            TEXT("无边框全屏\n\n使用桌面显示区域。确认后下次启动仍然使用无边框全屏。");
        P->Add(TEXT("保留更改"),Detail,TEXT("保存"));
        P->Add(TEXT("恢复原设置"),Detail,TEXT("撤销"));
        auto Finish=[&PC,&Video,Row,OldSize,OldMode](bool Keep)
        {
            if (!Keep)
            {
                Video.SetScreenResolution(OldSize);
                Video.SetFullscreenMode(OldMode);
                Video.ApplyResolutionSettings(false);
            }
            Video.ConfirmVideoMode();
            Video.SaveSettings();
            OpenSettings(PC,0,Row);
        };
        P->Accept=[Finish,Deadline=P->RevertAt](int32 I){Finish(I==0 && FPlatformTime::Seconds()<Deadline);};
        P->Cancel=[Finish](){Finish(false);};
        PC.ShowPage(P,ERogueliteMenuScreen::Settings);
        // A minimized or non-drawing viewport may not tick Slate. Keep the
        // rollback on the engine's real-time clock even while the world is
        // paused. A cancelled preview must never close a later preview.
        const TWeakPtr<FExpeditionPage> Pending=P;
        const TWeakObjectPtr<ARoguelitePlayerController> Owner=&PC;
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Owner,Pending](float)
        {
            const auto Preview=Pending.Pin();
            auto* Controller=Owner.Get();
            if (!Preview || !Controller || Controller->Page!=Preview || IsEngineExitRequested()) return false;
            if (FPlatformTime::Seconds()>=Preview->RevertAt) Controller->BackPage();
            return Controller->Page==Preview;
        }),.05f);
    }

    static void Rebind(ARoguelitePlayerController& PC,bool Pad,int32 I,ESurveyAction Act)
    {
        auto P=MakeShared<FExpeditionPage>();
        P->Kicker=Pad?TEXT("设置    /    手柄"):TEXT("设置    /    键盘和鼠标");
        P->Title=TEXT("重新绑定   ")+FSurveyControls::ActionName(Act);
        P->Subtitle=Pad?TEXT("按下新的手柄按钮。Menu 或 Esc 取消。"):TEXT("按下新的键鼠按钮。Esc 取消。");
        const FString Hint=Act==ESurveyAction::Pause ?
            TEXT("选择空闲按键作为暂停快捷键。Esc 和 Menu 始终可以暂停和返回。") :
            TEXT("相同按钮被其他操作占用时可以交换。\n\n手柄的交互与换弹可以共用一个按钮。滚轮适合切换武器等单次操作。");
        P->Add(TEXT("等待输入"),Hint,PC.Controls.Label(Act,Pad));
        const auto Back=[&PC,Pad,I](){OpenSettings(PC,Pad?5:4,I);};
        P->Cancel=Back;
        P->Capture=[&PC,Pad,Act,Back](FKey K)
        {
            auto Assign=[&PC,Pad,Act,K,Back]()
            {
                if (PC.Controls.Remap(Act,K,Pad,true))
                {
                    PC.Controls.Save();
                    PC.ReloadBindings();
                    Back();
                }
                else if (PC.Page)
                {
                    PC.Page->Subtitle=TEXT("这个按键无法使用，或会造成多项冲突。请先换一个空闲按键。");
                    RogueExpedition::Sound(&PC,TEXT("Locked"));
                }
            };
            if (K.IsGamepadKey()!=Pad) return;
            const int32 Other=PC.Controls.Conflict(Act,K,Pad);
            if (Other<0) Assign();
            else
            {
                FSurveyControls Test=PC.Controls;
                if (!Test.Remap(Act,K,Pad,true)) { Assign();return; }
                Confirm(PC,TEXT("交换两个按键？"),
                    FSurveyControls::ActionName(Act)+TEXT("    →    ")+Test.Label(Act,Pad)+TEXT("\n")+
                    FSurveyControls::ActionName(ESurveyAction(Other))+TEXT("    →    ")+Test.Label(ESurveyAction(Other),Pad),
                    TEXT("交换按键"),Assign,Back);
            }
        };
        PC.ShowPage(P,ERogueliteMenuScreen::Settings);
    }

    FPage Settings(ARoguelitePlayerController& PC,int32 Section,int32 Focus)
    {
        auto P=MakeShared<FExpeditionPage>();
        auto& C=PC.Controls;
        P->Focus=Focus;
        P->Kicker=TEXT("方块幸存者    /    设置");
        P->PreviewSection=Section;
        P->Subtitle=TEXT("用左右方向键调整，返回后保留设置。");
        P->Cancel=[&PC,Section](){ if (Section<0) PC.BackFromSettings();else OpenSettings(PC,-1,Section); };
        if (Section<0)
        {
            P->Title=TEXT("设置");
            P->Subtitle=TEXT("偏好在本机共享。难度辅助会在本局成绩上标记，勘测和剧情照常推进。");
            P->Add(TEXT("画面与显示"),TEXT("窗口模式、分辨率、画面质量、垂直同步、帧率和界面比例。"));
            P->Add(TEXT("音量"),TEXT("主音量、音乐、环境和动作反馈。"));
            P->Add(TEXT("操作与镜头"),TEXT("灵敏度、瞄准、反转、振动和镜头震动。"));
            P->Add(TEXT("字幕与辅助"),TEXT("字幕与字号、色彩方案、瞄准辅助、预警与伤害选项。"));
            P->Add(TEXT("键盘和鼠标"),TEXT("移动、武器、技能、交互、地图与菜单。"));
            P->Add(TEXT("手柄"),TEXT("手柄按钮可独立绑定。摇杆用于移动和镜头，菜单方向键和确认键始终可用。"));
            P->Add(TEXT("恢复默认偏好"),TEXT("重置操作、界面、声音和辅助选项。保留存档、显示模式与画质。"),TEXT("需确认"));
            P->Accept=[&PC](int32 I)
            {
                if (I<6) OpenSettings(PC,I);
                else Confirm(PC,TEXT("恢复默认偏好？"),TEXT("自定义按键、音量、镜头与辅助选项将恢复默认值。"),TEXT("恢复默认"),
                    [&PC](){PC.Controls=FSurveyControls();PC.Controls.Save();PC.ReloadBindings();OpenSettings(PC,-1);},
                    [&PC](){OpenSettings(PC,-1,6);});
            };
            return P;
        }
        if (Section>=4)
        {
            const bool Pad=Section==5;
            P->Title=Pad?TEXT("手柄"):TEXT("键盘和鼠标");
            P->Subtitle=TEXT("选择操作并按确认，然后按新键。按返回取消。");
            TArray<ESurveyAction> Actions;
            for (int32 I=0;I<FSurveyControls::Count;++I)
            {
                auto Action=ESurveyAction(I);
                if (!C.Key(Action,Pad).IsValid()) continue;
                Actions.Add(Action);
                FString Info=TEXT("按确认开始重绑。\n\n移动始终相对镜头方向。切换武器保留弹匣，职业技能和爆发各自计时。");
                if (Action==ESurveyAction::Pause)
                    Info=TEXT("按确认添加暂停快捷键。请选用空闲按键。\n\nEsc 和 Menu 始终可以暂停游戏或从菜单返回。");
                if (Pad && (Action==ESurveyAction::Interact || Action==ESurveyAction::Reload))
                    Info=TEXT("共用按键时，靠近交互物优先交互。战斗中短按换弹。楔台附近按住一秒锁定，短按松开才换弹。");
                P->Add(C.ActionName(Action),Info,C.Label(Action,Pad));
            }
            P->Add(TEXT("重置这组按键"),TEXT("只重置当前设备的按键。"),TEXT("默认"));
            P->Accept=[&PC,Pad,Actions,Section](int32 I)
            {
                if (Actions.IsValidIndex(I)) Rebind(PC,Pad,I,Actions[I]);
                else
                {
                    Confirm(PC,TEXT("恢复默认按键？"),TEXT("本组自定义按键将被清除。"),TEXT("恢复默认按键"),
                        [&PC,Pad,Section]()
                        {
                            FSurveyControls Defaults;
                            for (int32 J=0;J<FSurveyControls::Count;++J)
                                (Pad?PC.Controls.Pad:PC.Controls.Keyboard)[J]=Defaults.Key(ESurveyAction(J),Pad);
                            PC.Controls.Save(); PC.ReloadBindings(); OpenSettings(PC,Section);
                        },[&PC,Section,I](){OpenSettings(PC,Section,I);});
                }
            };
            return P;
        }
        auto* Video=GEngine ? GEngine->GetGameUserSettings():nullptr;
        if (Section==0 && Video)
        {
            P->Title=TEXT("画面与显示");
            P->Add(TEXT("窗口模式"),TEXT("无边框全屏将使用桌面显示区域。窗口模式可以单独调整分辨率。"),PC.IsFullscreen()?TEXT("无边框全屏"):TEXT("窗口"));
            const FIntPoint Res=Video->GetScreenResolution();
            P->Add(TEXT("窗口分辨率"),TEXT("只影响窗口模式。可以先试用 15 秒。预览期间按返回可撤销。"),FString::Printf(TEXT("%d × %d"),Res.X,Res.Y),!PC.IsFullscreen());
            const TCHAR* Presets[]={TEXT("自定义"),TEXT("低"),TEXT("中"),TEXT("高"),TEXT("极高"),TEXT("电影")};
            P->Add(TEXT("画面质量"),TEXT("调整环境细节、渲染比例和阴影。较低设置保留危险预警、目标轮廓和交互指示。"),Presets[FMath::Clamp(Video->GetOverallScalabilityLevel()+1,0,5)]);
            P->Add(TEXT("垂直同步"),TEXT("减少画面撕裂，可能增加操作延迟。"),Toggle(Video->IsVSyncEnabled()));
            P->Add(TEXT("帧率上限"),TEXT("帧率过低时可以先降低阴影和环境质量。"),Video->GetFrameRateLimit()>0?FString::Printf(TEXT("%.0f 帧"),Video->GetFrameRateLimit()):TEXT("不限"));
            P->Add(TEXT("界面比例"),TEXT("调整战斗 HUD 和面板说明。"),Percent(C.HUDScale));
            P->Add(TEXT("准星大小"),TEXT("只改变显示大小，瞄准判定保持不变。"),Percent(C.Crosshair));
        }
        else if (Section==1)
        {
            P->Title=TEXT("音量");
            P->Add(TEXT("主音量"),TEXT("控制游戏中的全部声音。"),Percent(C.Master));
            P->Add(TEXT("音乐"),TEXT("探索、战斗、守卫与结局音乐。"),Percent(C.Music));
            P->Add(TEXT("动作与提示"),TEXT("武器、攻击预警、人物反应、命中与菜单提示。"),Percent(C.Effects));
            P->Add(TEXT("环境"),TEXT("风声、流水与熔炉的机械律动。"),Percent(C.Ambience));
        }
        else if (Section==2)
        {
            P->Title=TEXT("操作与镜头");
            P->Add(TEXT("鼠标灵敏度"),TEXT("转动镜头的速度。"),Percent(C.Sensitivity));
            P->Add(TEXT("右摇杆灵敏度"),TEXT("摇杆轻推微调，推到底快速转向。"),Percent(C.LookSpeed));
            P->Add(TEXT("瞄准速度倍率"),TEXT("枪手集中瞄准时的水平和垂直转速。"),Percent(C.AimSensitivity));
            P->Add(TEXT("反转垂直视角"),TEXT("反转鼠标与右摇杆的垂直方向。"),Toggle(C.bInvertY));
            P->Add(TEXT("手柄振动"),TEXT("手柄支持振动时反馈命中和受到的攻击。"),Toggle(C.bVibration));
            P->Add(TEXT("镜头震动"),TEXT("设为零可关闭额外的镜头震动。"),Percent(C.Shake));
            P->Add(TEXT("连续攻击"),TEXT("只对小刀、冲锋枪、步枪生效。切换武器和打开菜单会结束连发。"),C.bToggleFire?TEXT("按键切换"):TEXT("按住"));
            P->Add(TEXT("集中瞄准"),TEXT("枪手按一次进入瞄准，再次按下松开。"),C.bToggleAim?TEXT("按键切换"):TEXT("按住"));
            P->Add(TEXT("长按交互"),TEXT("适用于终局楔台。切换模式按一次开始，再按取消，离开范围自动停止。"),C.bToggleInteract?TEXT("按键切换"):TEXT("按住"));
        }
        else
        {
            P->Title=TEXT("字幕与辅助");
            P->Add(TEXT("对白字幕"),TEXT("关闭后仍然保留任务目标和交互提示。"),Toggle(C.bSubtitles));
            P->Add(TEXT("字幕大小"),TEXT("调整营地和地区对白的显示字号。"),Percent(C.CaptionScale));
            P->Add(TEXT("即时教学"),TEXT("每个职业按实际动作记录进度。可随时在勘探手册回顾。"),Toggle(C.bHints));
            P->Add(TEXT("颜色方案"),TEXT("调整战斗资源、预警和地图标记的配色。危险区域同时保留形状提示。"),C.Palette==0?TEXT("原色"):C.Palette==1?TEXT("蓝与橙"):TEXT("高对比"));
            P->Add(TEXT("减弱闪光"),TEXT("减轻受伤边缘和命中闪烁，保留数值与攻击形状。"),Toggle(C.bLowFlash));
            P->Add(TEXT("辅助瞄准"),TEXT("调整目标吸附强度。爆头仍需要命中头部。"),Percent(C.Assist));
            P->Add(TEXT("敌人伤害降低 30%"),TEXT("只影响敌人造成的伤害。开启后会在本局成绩标记辅助，剧情与收集照常推进。"),Toggle(C.bReduceDamage));
            P->Add(TEXT("预警时长增加 35%"),TEXT("为敌人蓄力和增援增加反应时间。开启后本局成绩保留辅助标记。"),Toggle(C.bLongWarnings));
            P->Add(TEXT("重新学习"),TEXT("重置当前档案两职业的教学标记。保留装备、勘测点与冒险。"),TEXT("需确认"));
        }
        P->Adjust=[&PC,Section,Video](int32 I,int32 D)
        {
            auto& V=PC.Controls;
            if (Section==0 && Video)
            {
                static const FIntPoint Sizes[]={{1280,720},{1366,768},{1600,900},{1920,1080},{2560,1440}};
                static const int32 Frames[]={0,30,60,90,120,144,165};
                if (!I)
                {
                    PreviewDisplay(PC,*Video,I,Video->GetScreenResolution(),
                        PC.IsFullscreen()?EWindowMode::Windowed:EWindowMode::WindowedFullscreen);
                    return;
                }
                if (I==1)
                {
                    if (PC.IsFullscreen()) return;
                    int32 Current=0;
                    for (int32 J=0;J<5;++J) if (Sizes[J].X<=Video->GetScreenResolution().X) Current=J;
                    PreviewDisplay(PC,*Video,I,Sizes[(Current+D+5)%5],EWindowMode::Windowed);
                    return;
                }
                if (I==2) Video->SetOverallScalabilityLevel((FMath::Max(0,Video->GetOverallScalabilityLevel())+4+D)%4);
                if (I==3) Video->SetVSyncEnabled(!Video->IsVSyncEnabled());
                if (I==4)
                {
                    int32 Current=0;
                    for (int32 J=0;J<7;++J) if (Frames[J]<=Video->GetFrameRateLimit()) Current=J;
                    Video->SetFrameRateLimit(Frames[(Current+D+7)%7]);
                }
                if (I==5) Step(V.HUDScale,D,.8f,1.35f,.05f);
                if (I==6) Step(V.Crosshair,D,.6f,2);
                if (I>=2 && I<=4) Video->ApplyNonResolutionSettings();
                if (I<=4) Video->SaveSettings();
            }
            else if (Section==1)
            {
                float* Gains[]={&V.Master,&V.Music,&V.Effects,&V.Ambience};
                Step(*Gains[I],D,0,1,.05f);
            }
            else if (Section==2)
            {
                switch (I)
                {
                case 0:Step(V.Sensitivity,D,.25f,2.5f,.05f);break;
                case 1:Step(V.LookSpeed,D,.25f,2.5f,.05f);break;
                case 2:Step(V.AimSensitivity,D,.25f,1.5f,.05f);break;
                case 3:V.bInvertY=!V.bInvertY;break;
                case 4:V.bVibration=!V.bVibration; PC.PlayRumble(.3f);break;
                case 5:Step(V.Shake,D);break;
                case 6:V.bToggleFire=!V.bToggleFire;break;
                case 7:V.bToggleAim=!V.bToggleAim;break;
                case 8:V.bToggleInteract=!V.bToggleInteract;break;
                }
            }
            else
            {
                switch (I)
                {
                case 0:V.bSubtitles=!V.bSubtitles;break;
                case 1:Step(V.CaptionScale,D,.8f,1.5f);break;
                case 2:V.bHints=!V.bHints;break;
                case 3:V.Palette=(V.Palette+D+3)%3;break;
                case 4:V.bLowFlash=!V.bLowFlash;break;
                case 5:Step(V.Assist,D);break;
                case 6:V.bReduceDamage=!V.bReduceDamage;break;
                case 7:V.bLongWarnings=!V.bLongWarnings;break;
                case 8:
                    Confirm(PC,TEXT("重新开启教学？"),TEXT("首次移动、命中、闪避和路线等提示将重新显示。"),TEXT("重置教学"),
                        [&PC,I](){ if (auto* J=RogueJourney::Get(&PC)) J->ResetHints(); PC.Controls.bHints=true;PC.Controls.Save(); OpenSettings(PC,3,I); },
                        [&PC,I](){OpenSettings(PC,3,I);});
                    return;
                }
                if (auto* J=RogueJourney::Get(&PC); J && J->IsRecording()) J->Active.Flags|=V.AssistFlags();
            }
            V.Save();
            OpenSettings(PC,Section,I);
        };
        P->Accept=[Adjust=P->Adjust](int32 I){ Adjust(I,1); };
        return P;
    }
}
