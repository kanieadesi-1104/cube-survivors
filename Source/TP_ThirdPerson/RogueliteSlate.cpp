#include "RogueliteJourney.h"
#include "RogueliteSlateArt.h"
#include "RogueliteRouteBook.h"
#include "RogueliteSurveyStamps.h"
#include "RogueliteSettingSamples.h"
#include "RogueliteWorkshopArt.h"
#include "RogueliteFirstMove.h"
#include "Input/Events.h"
#include "Input/Reply.h"

namespace SurveyArt
{
    class SSurveyMenu final : public SLeafWidget
    {
    public:
        SLATE_BEGIN_ARGS(SSurveyMenu) {}
            SLATE_ARGUMENT(ARoguelitePlayerController*,Controller)
        SLATE_END_ARGS()

        void Construct(const FArguments& Args)
        {
            Owner=Args._Controller;
            Model=Owner->Page;
            Born=FPlatformTime::Seconds();
            SetCanTick(true);
        }
        virtual bool SupportsKeyboardFocus() const override { return true; }
        virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280,720); }
        virtual void Tick(const FGeometry& G,const double Now,const float Dt) override
        {
            if (Live() && Model->RevertAt>0)
            {
                const int32 Seconds=FMath::CeilToInt(Model->RevertAt-FPlatformTime::Seconds());
                if (Seconds<=0) return; // Core ticker owns rollback, including when Slate is not drawing.
                if (Seconds!=LastCountdown)
                {
                    LastCountdown=Seconds;
                    Model->Subtitle=FString::Printf(TEXT("请确认窗口和文字是否清晰。%d 秒内未确认将恢复原来的显示方式。"),Seconds);
                    Invalidate(EInvalidateWidgetReason::Paint);
                }
            }
            if (Live() && Model->Route)
            {
                if (!Model->bFollowing) NextStop=0;
                else if (!NextStop) NextStop=Now+1.25;
                else if (Now>=NextStop)
                {
                    NextStop=Now+1.25;
                    if (Model->Focus+1<Model->Items.Num()) ++Model->Focus;
                    if (Model->Focus+1>=Model->Items.Num()) Model->bFollowing=false;
                    Invalidate(EInvalidateWidgetReason::Paint);
                }
            }
            if (Live() && (Model->bTitle || IsCredits() || IsScene() || FPlatformTime::Seconds()-Born<.5 ||
                (Model->bChoice && !Owner->Controls.bLowFlash && Model->Items.IsValidIndex(Model->Focus) &&
                 Model->Items[Model->Focus].Emblem==ESurveyEmblem::Route)))
                Invalidate(EInvalidateWidgetReason::Paint);
        }
        virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent& Event) override
        {
            if (!Live()) return FReply::Handled();
            const auto K=Event.GetKey();
            const bool bPad=K.IsGamepadKey();
            Owner->FlagInputDevice(bPad);
            const bool bBack=K==EKeys::Escape || K==EKeys::Gamepad_FaceButton_Right;
            if (Model->Capture)
            {
                if (!Event.IsRepeat())
                {
                    if (K==EKeys::Escape || K==EKeys::Gamepad_Special_Right) Owner->BackPage();
                    else Model->Capture(K);
                }
            }
            else if (K==EKeys::Up || K==EKeys::Gamepad_DPad_Up || K==EKeys::W) Move(-1);
            else if (K==EKeys::Down || K==EKeys::Gamepad_DPad_Down || K==EKeys::S || K==EKeys::Tab ||
                (Model->bChoice && K==Owner->Controls.Key(ESurveyAction::Compare,bPad))) Move(1);
            else if (K==EKeys::Left || K==EKeys::Gamepad_DPad_Left || K==EKeys::A) Adjust(-1);
            else if (K==EKeys::Right || K==EKeys::Gamepad_DPad_Right || K==EKeys::D) Adjust(1);
            else if (K==EKeys::PageDown || K==EKeys::Gamepad_RightShoulder) Scroll(4);
            else if (K==EKeys::PageUp || K==EKeys::Gamepad_LeftShoulder) Scroll(-4);
            else if (!Event.IsRepeat())
            {
                if (bBack || (K==EKeys::Gamepad_Special_Right && !Model->bTitle)) Owner->BackPage();
                else if (Model->bTitle && (K==EKeys::One || K==EKeys::Two))
                {
                    Owner->SelectMenuRole(K==EKeys::One?ERogueliteRole::Swordfighter:ERogueliteRole::Gunner);
                    RogueExpedition::Sound(Owner.Get(),TEXT("Select"));
                }
                else if (K==EKeys::Enter || K==EKeys::SpaceBar || K==EKeys::Gamepad_FaceButton_Bottom ||
                    K==EKeys::Gamepad_FaceButton_Left || K==Owner->Controls.Key(ESurveyAction::Interact,bPad))
                    Owner->AcceptPage(Model->Focus);
                else if (K==Owner->Controls.Key(ESurveyAction::Pause,bPad)) Owner->BackPage();
            }
            Invalidate(EInvalidateWidgetReason::Paint);
            return FReply::Handled();
        }
        virtual FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent& Ev) override
        {
            if (!Live() || Model->Capture) return FReply::Handled();
            const float V=Ev.GetAnalogValue();
            if (FMath::Abs(V)<.54f) return FReply::Handled();
            const double Now=FPlatformTime::Seconds();
            if (Now<Model->StickRepeatAt) return FReply::Handled();
            if (Ev.GetKey()!=EKeys::Gamepad_LeftY && Ev.GetKey()!=EKeys::Gamepad_LeftX &&
                Ev.GetKey()!=EKeys::Gamepad_RightY) return FReply::Handled();
            Model->StickRepeatAt=Now+.21;
            Owner->FlagInputDevice(true);
            if (Ev.GetKey()==EKeys::Gamepad_LeftY) Move(V>0?-1:1);
            else if (Ev.GetKey()==EKeys::Gamepad_LeftX) Adjust(V>0?1:-1);
            else if (Ev.GetKey()==EKeys::Gamepad_RightY) Scroll(V>0?-2:2);
            else return FReply::Handled();
            return FReply::Handled();
        }
        virtual FReply OnMouseMove(const FGeometry& Geo,const FPointerEvent& Ev) override
        {
            if (Live() && !Model->Capture && !Ev.GetCursorDelta().IsNearlyZero())
            {
                Owner->FlagInputDevice(false);
                const int32 Index=Hit(Geo,Ev);
                if (!Model->Route && Index>=0 && Index!=Model->Focus)
                {
                    Owner->FocusPage(Index);
                    Offset=0;
                    Invalidate(EInvalidateWidgetReason::Paint);
                }
            }
            return FReply::Handled();
        }
        virtual FReply OnMouseButtonDown(const FGeometry& Geo,const FPointerEvent& Ev) override
        {
            if (!Live()) return FReply::Handled();
            const FKey Key=Ev.GetEffectingButton();
            Owner->FlagInputDevice(false);
            int32 Change=0;
            const int32 Index=Hit(Geo,Ev,&Change);
            if (Model->Capture)
            {
                if (Index==-2 && Key==EKeys::LeftMouseButton) Owner->BackPage();
                else Model->Capture(Key);
                return FReply::Handled();
            }
            if (Key==EKeys::RightMouseButton || Index==-2) Owner->BackPage();
            else if (Key==EKeys::LeftMouseButton)
            {
                if (Index==-3 || Index==-4)
                {
                    Owner->SelectMenuRole(Index==-3?ERogueliteRole::Swordfighter:ERogueliteRole::Gunner);
                    RogueExpedition::Sound(Owner.Get(),TEXT("Select"));
                    Invalidate(EInvalidateWidgetReason::Paint);
                }
                else if (Index>=0 && Change)
                {
                    Owner->FocusPage(Index);
                    Adjust(Change);
                }
                else if (Index==-5) Owner->AcceptPage(Model->Focus);
                else if (Index>=0 && Model->Route)
                {
                    Model->bFollowing=false;
                    Owner->FocusPage(Index);
                    Invalidate(EInvalidateWidgetReason::Paint);
                }
                else if (Index>=0) Owner->AcceptPage(Index);
            }
            return FReply::Handled();
        }
        virtual FReply OnMouseWheel(const FGeometry& Geo,const FPointerEvent& Ev) override
        {
            if (!Live()) return FReply::Handled();
            if (Model->Capture) Model->Capture(Ev.GetWheelDelta()>0 ? EKeys::MouseScrollUp : EKeys::MouseScrollDown);
            else if (MaxOffset>0 && (Model->bChoice ? Hit(Geo,Ev)==Model->Focus:Local(Geo,Ev).X>580)) Scroll(Ev.GetWheelDelta()>0?-3:3);
            else Move(Ev.GetWheelDelta()>0?-1:1);
            return FReply::Handled();
        }
        virtual int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Elements,
            int32 LayerId,const FWidgetStyle&,bool) const override
        {
            if (!Live()) return LayerId;
            FPaint P(G,Elements,LayerId+1);
            Targets.Reset();
            MaxOffset=0;
            if (IsScene())
            {
                Interlude(P);
                return P.Layer+1;
            }
            if (Model->Route)
            {
                DrawRouteBook(P,*Model);
                const int32 First=RouteListTop(*Model);
                for (int32 I=0;I<7 && First+I<Model->Items.Num();++I)
                    Target(First+I,64,181+I*60.f,401,52);
            }
            else if (Model->bTitle) Title(P);
            else if (IsCredits()) Roll(P);
            else if (Model->bChoice && Model->Items.Num()<=3 && Model->Items.Num()>1) Cards(P);
            else Standard(P);
            Footer(P);
            return P.Layer+1;
        }
    private:
        struct FTarget
        {
            FVector2f TopLeft,BottomRight;
            int32 Id;
            int32 Change;
        };
        TWeakObjectPtr<ARoguelitePlayerController> Owner;
        TSharedPtr<FExpeditionPage> Model;
        mutable TArray<FTarget> Targets;
        mutable int32 MaxOffset=0, Offset=0;
        double Born=0,NextStop=0;
        int32 LastCountdown=INDEX_NONE;
        bool Live() const { return Owner.IsValid() && Model && Owner->Page==Model; }
        bool IsCredits() const { return Owner->GetMenuScreen()==ERogueliteMenuScreen::Credits; }
        bool IsScene() const { return Owner->GetMenuScreen()==ERogueliteMenuScreen::Cinematic; }
        const FLinearColor& Accent() const { return Model->bDanger?Danger:Mint; }
        static FVector2f Local(const FGeometry& G,const FPointerEvent& Ev)
        {
            const FVector2f Size(G.GetLocalSize());
            const float Scale=FMath::Max(.01f,FMath::Min(Size.X/1280,Size.Y/720));
            return (FVector2f(G.AbsoluteToLocal(Ev.GetScreenSpacePosition()))-Size*.5f)/Scale+FVector2f(640,360);
        }
        void Target(int32 Id,float X,float Y,float W,float H,int32 Change=0) const
        { Targets.Add({{X,Y},{X+W,Y+H},Id,Change}); }
        int32 Hit(const FGeometry& G,const FPointerEvent& Ev,int32* Change=nullptr) const
        {
            const FVector2f Cursor=Local(G,Ev);
            for (int32 I=Targets.Num()-1;I>=0;--I)
            {
                const auto& T=Targets[I];
                if (Cursor.X>=T.TopLeft.X && Cursor.Y>=T.TopLeft.Y && Cursor.X<T.BottomRight.X && Cursor.Y<T.BottomRight.Y)
                {
                    if (Change) *Change=T.Change;
                    return T.Id;
                }
            }
            return -1;
        }
        void Move(int32 Direction)
        {
            if (Model->Route) Model->bFollowing=false;
            Owner->FocusPage(Model->Focus+Direction);
            Offset=0;
            Invalidate(EInvalidateWidgetReason::Paint);
        }
        void Adjust(int32 Direction)
        {
            Owner->AdjustPage(Direction);
            Offset=0;
            Invalidate(EInvalidateWidgetReason::Paint);
        }
        void Scroll(int32 Delta)
        {
            if (Model->Route) { Move(Delta>0?1:-1); return; }
            Offset=FMath::Clamp(Offset+Delta,0,MaxOffset);
            Invalidate(EInvalidateWidgetReason::Paint);
        }
        void Title(FPaint& P) const
        {
            const float T=float(FPlatformTime::Seconds()-Born);
            const float ExtraX=P.Origin.X/P.S,ExtraY=P.Origin.Y/P.S;
            P.Cover(Fade(Ink,.075f));
            P.Shade(-ExtraX,-ExtraY,820+ExtraX,720+ExtraY*2,Fade(Ink,.98f),Fade(Ink,0));
            P.Shade(-ExtraX,476,1280+ExtraX*2,244+ExtraY,Fade(Ink,0),Fade(Ink,.94f),true);
            P.Box(-ExtraX,-ExtraY,ExtraX+6,720+ExtraY*2,Fade(Ink,.95f));
            P.Layer++;
            P.Cube(88,76,22,Gold,2.4f);
            P.Diamond(88,76,31,Fade(Gold,.45f));
            P.Text(130,55,TEXT("回  响  营  地"),15,Mint,true);
            P.Text(130,81,TEXT("SURVEY  /  00"),10,Muted,true);
            ExpeditionMark(P,68,126);
            P.Text(70,222,TEXT("C  U  B  E      S  U  R  V  I  V  O  R  S"),12,Gold,true);
            P.Box(70,259,351,1,Rule);
            P.Box(70,258,44,3,Gold);
            P.Diamond(432,259,4,Gold);
            const bool bGunner=Owner->GetSelectedMenuRole()==ERogueliteRole::Gunner;
            for (int32 I=0;I<Model->Items.Num();++I)
            {
                const float Y=Model->Items.Num()>5 ? 274+I*52 : 282+I*56;
                const bool bFocus=I==Model->Focus;
                const auto& It=Model->Items[I];
                if (bFocus)
                {
                    P.Shade(63,Y,406,50,Fade(Mint,.95f),Fade(Mint,.63f));
                    P.Box(57,Y,3,50,Gold);
                    P.Diamond(87,Y+25,6,Ink,2);
                }
                else P.Box(65,Y+6,342,38,Fade(Ink,.27f));
                P.Fit(109,Y+8,236,It.Title,18,bFocus?Ink:It.bEnabled?Milk:Muted,bFocus);
                P.Fit(432,Y+14,125,It.Tag,12,bFocus?Ink:Muted,false,2);
                Target(I,57,Y,412,52);
            }
            for (int32 I=0;I<2;++I)
            {
                const bool Selected=bool(I)==bGunner;
                const float X=64+I*199;
                const auto Tone=Selected?Mint:Muted;
                P.Box(X,596,189,44,Fade(Selected?Surface:Ink,.93f));
                P.Box(X,596,189,Selected?2:1,Selected?Mint:Rule);
                P.Text(X+14,607,Owner->UsingPad()?(I?TEXT("→"):TEXT("←")):(I?TEXT("2"):TEXT("1")),14,Tone,true);
                P.Text(X+46,606,I?TEXT("枪手  /  远程"):TEXT("剑士  /  近战"),15,Selected?Milk:Muted,true);
                if (Selected) P.Diamond(X+171,618,5,Gold,2);
                Target(-3-I,X,596,189,44);
            }
            P.Shade(700,502,517,137,Fade(Ink,.2f),Fade(Ink,.9f));
            P.Box(1212,503,3,136,Gold);
            P.Diamond(1184,481,5+1.7f*FMath::Sin(2*T),Gold);
            P.Fit(1189,520,454,Model->Kicker,14,Gold,true,2);
            const FString Info=!Model->Notes.IsEmpty() ? Model->Notes :
                (Model->Items.IsValidIndex(Model->Focus)?Model->Items[Model->Focus].Detail:FString());
            const auto Lines=P.Wrap(Info,15,460);
            for (int32 I=0;I<FMath::Min(Lines.Num(),3);++I) P.Text(1189,551+I*25,Lines[I],15,Milk,false,2);
        }

        void Standard(FPaint& P) const
        {
            const FLinearColor A=Accent();
            P.Cover(Fade(Ink,.53f));
            P.Box(62,39,1156,600,Fade(Ink,.946f));
            P.Shade(62,39,1156,117,Fade(Slate,.9f),Fade(Ink,0),true);
            P.Corners(62,39,1156,600,Fade(A,.7f));
            P.Layer++;
            P.Cube(101,79,13,A,1.7f);
            P.Fit(127,67,900,Model->Kicker,13,A,true);
            P.Fit(91,100,1030,Model->Title,27,Milk,true);
            P.Fit(1182,68,180,FString::Printf(TEXT("%02d   /   %02d"),Model->Focus+1,Model->Items.Num()),13,Muted,true,2);
            P.Box(93,154,1094,1,Rule);
            P.Box(93,153,54,3,A);
            P.Multi(93,168,1088,Model->Subtitle,14,23,Muted,2);
            const int32 Total=Model->Items.Num();
            const int32 Max=7;
            // Keep the same row under a pointing device. Scroll only when focus
            // actually crosses the visible edge, including wrap from end to start.
            if (Model->FirstVisible<0) Model->FirstVisible=Model->Focus-3;
            const int32 First=FMath::Clamp(FMath::Clamp(Model->FirstVisible,Model->Focus-Max+1,Model->Focus),0,FMath::Max(0,Total-Max));
            Model->FirstVisible=First;
            constexpr float ListX=91, ListY=228, Step=54, ListW=461;
            for (int32 I=First;I<Total && I<First+Max;++I)
            {
                const auto& Entry=Model->Items[I];
                const float Y=ListY+(I-First)*Step;
                const bool bFocus=I==Model->Focus;
                P.Box(ListX,Y,ListW,47,bFocus?Fade(A,.96f):Fade(Slate,.57f));
                if (bFocus)
                {
                    P.Box(ListX-6,Y,3,47,Gold);
                    P.Diamond(ListX+19,Y+23.5f,5.5f,Ink,1.8f);
                }
                const FLinearColor C=bFocus?Ink:Entry.bEnabled?Milk:Muted;
                const bool CanAdjust=Model->HasAdjustment(I);
                const float TagW=Entry.Tag.IsEmpty()?0:FMath::Clamp(P.Width(Entry.Tag,14)+19,76.f,190.f);
                const float Far=ListX+ListW;
                const float Right=Far-(CanAdjust?42:17);
                P.Fit(ListX+38,Y+9,ListW-58-TagW-(CanAdjust?59:0),Entry.Title,16,C,bFocus);
                P.Fit(Right,Y+11,TagW,Entry.Tag,14,bFocus?Ink:Entry.bEnabled?Gold:Muted,false,2);
                Target(I,ListX,Y-3,ListW,Step);
                if (CanAdjust)
                {
                    for (int32 Change:{-1,1})
                    {
                        const float Center=Change<0?Right-TagW-12:Far-18;
                        const float D=Change*3.6f;
                        P.Path({{Center-D,Y+17},{Center+D,Y+23.5f},{Center-D,Y+30}},bFocus?Ink:Mint,2);
                        Target(I,Center-18,Y-2,36,52,Change);
                    }
                }
            }
            if (Total>Max)
            {
                P.Box(564,ListY,2,371,Rule);
                P.Box(563,ListY+371.f*First/Total,4,371.f*Max/Total,A);
            }
            P.Box(593,226,594,375,Fade(Surface,.96f));
            P.Corners(593,226,594,375,Rule);
            P.Layer++;
            const auto* Item=Model->Items.IsValidIndex(Model->Focus)?&Model->Items[Model->Focus]:nullptr;
            const auto* Origin=Model->WeaponOrigin.Find(Model->Focus);
            P.Fit(620,246,Origin?287.f:508.f,Item?Item->Title:Model->EmptyText,19,Item && !Item->bEnabled ? Gold:Milk,true);
            if (Origin) P.Fit(1154,251,234,*Origin,14,Mint,false,2);
            P.Box(620,289,534,1,Rule);
            FString Copy=Item?Item->Detail:FString();
            if (!Model->Notes.IsEmpty()) Copy+=(Copy.IsEmpty()?TEXT(""):TEXT("\n\n"))+Model->Notes;
            const int32 Size=FMath::Clamp(FMath::RoundToInt(15*Owner->Controls.HUDScale),13,19);
            const int32* Blueprint=Model->WeaponSketch.Find(Model->Focus);
            const float Lead=FMath::RoundToFloat(Size*(Blueprint?1.59f:1.77f));
            if (Blueprint) DrawWeaponSketch(P,*Blueprint);
            const bool Preview=Blueprint!=nullptr || DrawSettingSample(P,*Model,Owner->Controls);
            const float Height=Blueprint?120.f:Preview?118.f:245.f;
            const int32 Lines=FMath::FloorToInt(Height/Lead);
            const auto Rows=P.Wrap(Copy,Size,530);
            MaxOffset=FMath::Max(0,Rows.Num()-Lines);
            Offset=FMath::Clamp(Offset,0,MaxOffset);
            for (int32 I=Offset;I<Rows.Num() && I<Offset+Lines;++I)
                P.Text(620,305+Lead*(I-Offset),Rows[I],Size,Milk);
            if (MaxOffset)
            {
                P.Box(1169,306,2,Height-9,Rule);
                P.Box(1168,306+(Height-9)*Offset/Rows.Num(),4,(Height-9)*Lines/Rows.Num(),A);
                P.Text(620,561,Owner->UsingPad()?TEXT("右摇杆  阅读"):TEXT("滚轮 / PgDn  阅读"),12,Muted);
            }
            if (Model->HasAdjustment(Model->Focus))
            {
                for (int32 I=0;I<2;++I)
                {
                    P.Box(1047+I*60,551,49,36,Slate);
                    P.Text(1071+I*60,553,I?TEXT("+"):TEXT("−"),19,A,true,1);
                    Target(I?-4:-3,1045+I*60,546,56,48);
                }
            }
            else if (Item && !Item->Tag.IsEmpty()) P.Fit(1154,558,300,Item->Tag,14,Item->bEnabled?Gold:Muted,true,2);
        }
        void Cards(FPaint& P) const
        {
            const int32 N=Model->Items.Num();
            const float Left=N==2 ? 380 : 45;
            const float W=(1232-Left-18*(N-1))/N;
            P.Cover(Fade(Ink,.26f));
            P.Shade(Left-110,0,1360-Left,720,Fade(Ink,0),Fade(Ink,.8f));
            P.Box(Left,67,1232-Left,123,Fade(Ink,.93f));
            P.Box(Left,67,4,123,Gold);
            P.Layer++;
            P.Fit(Left+27,84,960-Left,Model->Title,24,Milk,true);
            P.Fit(1203,94,191,TEXT("选择后生效"),13,Mint,false,2);
            P.Multi(Left+27,131,1178-Left,Model->Subtitle,14,23,Muted,2);
            for (int32 I=0;I<N;++I)
            {
                const auto& Opt=Model->Items[I];
                const bool bFocus=I==Model->Focus;
                const float X=Left+I*(W+18);
                const float Y=bFocus?209:219;
                const FLinearColor C=!Opt.bEnabled ? Danger:bFocus ? Gold:Mint;
                P.Box(X,Y,W,391,Fade(bFocus?Surface:Ink,.965f));
                P.Shade(X,Y,W,144,Fade(C,bFocus?.16f:.07f),Fade(C,0),true);
                P.Box(X,Y,W,bFocus?4:2,C);
                P.Corners(X,Y,W,391,bFocus?C:Rule);
                ++P.Layer;
                PrintEmblem(P,X+51,Y+46,Opt,I,C);
                P.Text(X+96,Y+31,FString::Printf(TEXT("0%d"),I+1),15,C,true);
                P.Fit(X+W-22,Y+29,207,Opt.Tag,16,C,true,2);
                P.Fit(X+23,Y+82,W-46,Opt.Title,20,Milk,true);
                P.Box(X+23,Y+131,W-46,1,Rule);
                const bool bFirst=Opt.Emblem==ESurveyEmblem::Route && N==2 &&
                    Opt.Motif>=int32(ERogueRoute::Sweep) && Opt.Motif<=int32(ERogueRoute::Skirmish);
                const int32 Size=bFirst?FMath::Clamp(FMath::RoundToInt(15*Owner->Controls.HUDScale),13,17):Opt.Detail.Len()>118?13:15;
                const float Height=bFirst?FMath::RoundToFloat(Size*1.73f):Size==13?23:26;
                const int32 Lines=bFirst?FMath::FloorToInt(81/Height):Size==13?8:7;
                if (bFocus)
                {
                    MaxOffset=FMath::Max(0,P.Wrap(Opt.Detail,Size,W-46).Num()-Lines);
                    Offset=FMath::Min(Offset,MaxOffset);
                }
                P.Multi(X+23,Y+149,W-46,Opt.Detail,Size,Height,Milk,Lines,bFocus?Offset:0);
                if (bFirst)
                {
                    const float At=bFocus && !Owner->Controls.bLowFlash?
                        float(FMath::Fmod(FPlatformTime::Seconds()-Born,3.75)*.8):-1.f;
                    DrawFirstMove(P,X+23,Y+231,W-46,ERogueRoute(Opt.Motif),C,At);
                }
                if (bFocus && MaxOffset>0)
                {
                    const float Span=bFirst?76.f:174.f;
                    const float Step=Span/(Lines+MaxOffset);
                    P.Box(X+W-12,Y+149,2,Span,Rule);
                    P.Box(X+W-13,Y+149+Offset*Step,4,Lines*Step,C);
                }
                P.Box(X+23,Y+338,W-46,33,bFocus?C:Slate);
                P.Text(X+W*.5f,Y+344,!Opt.bEnabled?TEXT("暂不可用"):bFocus?TEXT("确认选择"):TEXT("查看"),13,bFocus?Ink:Muted,true,1);
                Target(I,X,Y,W,391);
            }
        }
        void Interlude(FPaint& P) const
        {
            const float ExtraX=P.Origin.X/P.S,ExtraY=P.Origin.Y/P.S;
            if (Model->Curtain>0) P.Cover(Fade(Ink,Model->Curtain));
            P.Box(-ExtraX,-ExtraY,1280+2*ExtraX,48+ExtraY,Ink);
            P.Box(-ExtraX,658,1280+2*ExtraX,62+ExtraY,Ink);
            P.Box(0,657,1280*Model->SceneProgress,2,Model->bDanger?Gold:Mint);
            P.Diamond(48,24,6,Model->bDanger?Gold:Mint,2.1f);
            P.Fit(72,13,450,Model->Kicker,13,Milk,true);
            P.Fit(1236,13,640,Model->Title,13,Muted,false,2);
            if (Owner->Controls.bSubtitles && !Model->Subtitle.IsEmpty())
            {
                const int32 Pt=FMath::Clamp(FMath::RoundToInt(17*Owner->Controls.CaptionScale),13,27);
                const float W=FMath::Min(1116.f,P.Width(Model->Subtitle,Pt)+56.f);
                P.Box(640-W*.5f,572,W,62,Fade(Ink,.88f));
                P.Fit(640,603-Pt*.81f,W-32,Model->Subtitle,Pt,Milk,false,1);
            }
            P.Fit(48,679,780,Model->Notes,13,Model->bDanger?Gold:Mint,false);
            P.Box(1005,669,227,39,Slate);
            P.Text(1118,677,Owner->UsingPad()?TEXT("A   跳过"):TEXT("Enter   跳过"),14,Milk,true,1);
            Target(-5,987,660,270,60);
        }
        void Roll(FPaint& P) const
        {
            P.Cover(Fade(Ink,.94f));
            const float Time=float(FPlatformTime::Seconds()-Born);
            const float Shift=FMath::Max(0.f,Time-2.f)*33.f;
            const float Lead=78;
            for (int32 I=0;I<Model->Items.Num();++I)
            {
                const float Y=230+I*Lead-FMath::Min(Shift,FMath::Max(0.f,Model->Items.Num()*Lead-338.f));
                if (Y<132 || Y>568) continue;
                const float Alpha=FMath::Min(1.f,(Y-132)/55);
                P.Text(640,Y,Model->Items[I].Title,14,Fade(Mint,Alpha),true,1);
                P.Fit(640,Y+26,960,Model->Items[I].Detail,18,Fade(Milk,Alpha),false,1);
            }
            P.Cube(640,50,17,Gold);
            P.Text(640,85,Model->Title,21,Gold,true,1);
            P.Text(640,610,TEXT("回响营地   /   风又从旧桥穿过"),14,Muted,false,1);
            Target(-5,160,100,960,520);
        }
        void Footer(FPaint& P) const
        {
            ++P.Layer;
            P.Box(0,653,1280,67,Fade(Ink,.89f));
            P.Box(63,653,1154,1,Rule);
            const bool bPad=Owner->UsingPad();
            const bool bCredits=IsCredits();
            FString Entry=bPad?TEXT("十字键   选择"):TEXT("↑ ↓   选择");
            if (Model->bTitle || Model->HasAdjustment(Model->Focus) || Model->bChoice) Entry+=TEXT("      ← →   切换");
            if (Model->bChoice && MaxOffset>0) Entry+=bPad?TEXT("      右摇杆   阅读"):TEXT("      滚轮 / PgDn   阅读");
            if (Model->Capture) Entry=TEXT("按下要绑定的按键");
            if (bCredits) Entry=TEXT("片尾可以随时跳过");
            if (Model->Route) Entry=bPad?TEXT("十字键   逐站查看"):TEXT("↑ ↓    或滚轮   逐站查看");
            P.Fit(65,675,680,Entry,14,Muted);
            if (Model->Cancel)
            {
                P.Text(969,675,bPad?(Model->Capture?TEXT("Menu   返回"):TEXT("B   返回")):TEXT("Esc   返回"),14,Milk,true,2);
                Target(-2,820,659,164,53);
            }
            if (Model->Accept && !Model->Capture)
            {
                P.Box(1007,665,207,42,Slate);
                const bool ShowInteract=Model->bChoice && Owner->Controls.Key(ESurveyAction::Interact,false)==EKeys::E;
                const FString Key=bPad?TEXT("A"):ShowInteract?TEXT("E"):TEXT("Enter");
                const TCHAR* Verb=Model->Route?(Model->bFollowing?TEXT("    暂停"):TEXT("    回放")):
                    bCredits?TEXT("    返回结算"):TEXT("    确认");
                P.Text(1111,675,Key+Verb,14,Mint,true,1);
                Target(-5,1007,665,207,42);
            }
        }
    };
}

TSharedRef<SWidget> RogueUI::CreateWidget(ARoguelitePlayerController& PC)
{
    return SNew(SurveyArt::SSurveyMenu).Controller(&PC);
}
