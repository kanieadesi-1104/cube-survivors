#include "RogueliteHUDStyle.h"
#include "RogueliteJourney.h"
#include "Engine/World.h"
#include "EngineUtils.h"


void ARogueliteHUD::DrawEnemyIndicators(const ARoguelitePlayerCharacter* Hero) const
{
    using namespace CombatUI;
    const auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    const bool Dungeon=Mode && Mode->IsDungeonMode();
    const auto* Locked=Dungeon?nullptr:Hero->GetLockedTarget();
    const auto* Auto=Hero->IsManualAiming()?nullptr:Hero->GetCombatTarget();
    const FVector Origin=Hero->GetActorLocation();
    const FVector2D ScreenMid=LayoutSize*.5;
    const auto* PC=Cast<ARoguelitePlayerController>(PlayerOwner);
    TArray<FVector2D,TInlineAllocator<12>> Occupied;
    TArray<FVector2D,TInlineAllocator<8>> Arrows;
    const auto InView=[this](const FVector2D& P)
    {
        return P.X>59 && P.X<LayoutSize.X-59 && P.Y>82 && P.Y<LayoutSize.Y-74 &&
            !(P.X<357 && P.Y<179) && !(P.X>LayoutSize.X-223 && P.Y<195) &&
            !(P.X<350 && P.Y>LayoutSize.Y-185) && !(P.X>LayoutSize.X-310 && P.Y>LayoutSize.Y-139);
    };
    const auto DrawCue=[&](const ARogueliteEnemy& Enemy,bool Visible)
    {
        FVector Source;
        bool AtFeet=false;
        if (!Enemy.GetThreatIndicator(Origin,Source,AtFeet)) return;
        // The caster and the damaging point need not share a bearing. A
        // vent, a landing mark or a moving ram may be behind the camera.
        const bool Remote=FVector::DistSquared2D(Source,Enemy.GetActorLocation())>FMath::Square(90.f);
        FVector2D Point;
        if (Visible && (!Remote || (!AtFeet && ProjectHUD(Source,Point) && InView(Point)))) return;
        const auto Towards=AtFeet ? FVector2D::ZeroVector :
            Direction((Source-Origin).Rotation().Yaw-PlayerOwner->GetControlRotation().Yaw);
        const auto At=ScreenMid+(AtFeet ? FVector2D(0,FMath::Min(73.,LayoutSize.Y*.13)) :
            FVector2D(Towards.X*LayoutSize.X*.32,Towards.Y*LayoutSize.Y*.24));
        const bool Captioned=PC && PC->Controls.bSubtitles;
        if (Arrows.ContainsByPredicate([At,Captioned](auto P)
            {return FMath::Abs(P.X-At.X)<(Captioned?106:44) && FMath::Abs(P.Y-At.Y)<46;})) return;
        Arrows.Add(At);
        const auto Pointer=[this](const FVector2D& Tip,const FVector2D& Bearing,float Radius)
        {
            ChevronHUD(Tip,Bearing,Radius,Ink,7);
            ChevronHUD(Tip,Bearing,Radius,WarningColor,3);
        };
        float HalfWidth=10.f;
        if (Captioned)
        {
            FString Label=Enemy.GetAttackWarning();
            if (AtFeet) Label=(Source.Z>Origin.Z+75 ? TEXT("头顶 · ") : TEXT("脚下 · "))+Label;
            HalfWidth=FMath::Clamp(TextSpan(Label,12,true)*.5f+7.f,33.f,68.f);
            // Clear the inside of a horizontal chevron as well as the top
            // or bottom of a vertical one. The old fixed inset crossed it.
            const auto TextAt=At-Towards*(18.+FMath::Abs(Towards.X)*HalfWidth+FMath::Abs(Towards.Y)*12.);
            RectHUD(TextAt-FVector2D(HalfWidth,12),{2*HalfWidth,24},Ink);
            FitText(Label,TextAt-FVector2D(0,10),2*HalfWidth-8,12,White,true,true);
        }
        if (AtFeet)
        {
            if (!Captioned)
            {
                RingHUD(At,7,1,Ink,6);
                RingHUD(At,7,1,WarningColor,2);
            }
            // There is no reliable compass heading directly underfoot.
            for (double Side : {-1.,1.}) Pointer(At+FVector2D(Side*(HalfWidth+12),0),{-Side,0},8);
        }
        else Pointer(At,Towards,12);
    };
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
    {
        const auto* Enemy=*It;
        if (!Enemy->IsAlive() || (Dungeon && !Mode->IsEnemyActiveForPlayer(Enemy))) continue;
        const bool Dummy=Enemy->IsTrainingDummy();
        const bool Warning=Enemy->HasVisibleWarning() || Enemy->HasActiveHazard();
        const bool Support=Warning && !Dummy && !Enemy->IsOffensiveAction();
        const auto WarningInk=Support ? ShieldColor : WarningColor;
        const bool Aim=Enemy==Locked || Enemy==Auto;
        const bool Heavy=Enemy->IsElite() || Enemy->IsGuard();
        const float Distance=FVector::Dist2D(Origin,Enemy->GetActorLocation());
        // Devices have no visible head mesh. A learner must be able to
        // identify the objective before aiming at it, even with a sword.
        const bool DeviceLabel=Enemy->IsDevice() && (Dummy || Distance<850) && Enemy->CanTakeCombatHit();
        const FVector Anchor=Enemy->IsDevice() ? Enemy->GetActorLocation()+FVector(0,0,143) :
            Enemy->GetHeadAimPoint()+FVector(0,0,Enemy->GetHeadHitRadius()+17);
        FVector2D Head;
        const bool Visible=Distance<=3000 && ProjectHUD(Anchor,Head)
            && InView(Head) && PlayerOwner->LineOfSightTo(Enemy);
        if (!Dummy && Warning && !Support && Arrows.Num()<4) DrawCue(*Enemy,Visible);
        if (!Visible) continue;
        if (Dummy && !Warning && !Aim && !DeviceLabel) continue;
        const bool IsFocusing=Hero->IsManualAiming() && (Head-ScreenMid).SizeSquared()<FMath::Square(92.f);
        const bool Full=Aim || Heavy || DeviceLabel || IsFocusing || (!Dummy && Enemy->IsStaggered());
        const bool Wounded=Enemy->GetHealth()<Enemy->GetMaxHealth();
        if (!Full && !Warning && !Wounded) continue;
        if ((!Full && !Dummy) || Occupied.ContainsByPredicate([Head](auto P){return FMath::Abs(Head.X-P.X)<105 && FMath::Abs(Head.Y-P.Y)<46;}))
        {
            if (Warning) DiamondHUD(Head-FVector2D(0,9),4,WarningInk,2);
            if (Wounded) BarHUD(Head-FVector2D(17,0),{34,3},Enemy->GetHealth()/FMath::Max(1.f,Enemy->GetMaxHealth()),WarningColor);
            continue;
        }
        if (!Enemy->IsSpeciesPreview()) Occupied.Add(Head);
        const float Width=Heavy?112:84;
        const auto Color=Warning?WarningInk:Enemy->IsStaggered()?RewardColor:Enemy==Locked?ShieldColor:FLinearColor(1,.32f,.23f);
        // The real boss and the camp's primary rehearsal target both have
        // a dedicated title and instruction panel. Keep device labels local.
        const bool MainBoss=(Mode && Mode->GetBoss()==Enemy) || Enemy->IsSpeciesPreview();
        if (!MainBoss)
        {
            if (!Dummy)
            {
                RectHUD(Head-FVector2D(Width*.5+2,2),{Width+4,11},Ink);
                BarHUD(Head-FVector2D(Width*.5,0),{Width,5},Enemy->GetHealth()/FMath::Max(1.f,Enemy->GetMaxHealth()),Color);
                if (Warning || Enemy->GetStaggerRatio()>.02f)
                    BarHUD(Head+FVector2D(-Width*.5,7),{Width,2.5},Warning?Enemy->GetAttackProgress():Enemy->GetStaggerRatio(),
                        Warning?WarningInk:RewardColor);
            }
            RectHUD(Head-FVector2D(Width*.5+2,25),{Width+4,23},Ink);
            const FString Name=Enemy->GetBarrier()>0 ? TEXT("盾  ")+Enemy->GetEnemyLabel() : Enemy->GetEnemyLabel();
            FitText(Name,Head+FVector2D(0,-24),Width,12,DeviceLabel?RewardColor:Enemy==Locked?ShieldColor:White,true,true);
        }
        if ((Aim || DeviceLabel) && !MainBoss)
            DiamondHUD(Head-FVector2D(0,32),4.5,DeviceLabel?RewardColor:ShieldColor,2);
        if (Enemy==Locked)
        {
            FVector2D Body;
            if (ProjectHUD(Enemy->GetActorLocation(),Body))
                for (int X:{-1,1}) for (int Y:{-1,1})
                {
                    const auto C=Body+FVector2D(25*X,29*Y);
                    StrokeHUD(C,C-FVector2D(10*X,0),ShieldColor,2);
                    StrokeHUD(C,C-FVector2D(0,10*Y),ShieldColor,2);
                }
        }
        if (MainBoss) continue;
        FString Action;
        if (Warning) Action=Enemy->GetAttackWarning();
        else if (Enemy->IsStaggered()) Action=TEXT("失衡");
        else if (Enemy->IsArmorExposed()) Action=TEXT("背甲已开");
        else if (Enemy->IsRecovering()) Action=Enemy->IsInAirRecovery()?TEXT("低飞 · 可近战"):TEXT("收招");
        if (!Action.IsEmpty())
        {
            const float Span=FMath::Min(155.f,TextSpan(Action,12,true)+14);
            const auto At=Head-FVector2D(0,Aim?63:52);
            RectHUD(At-FVector2D(Span*.5,0),{Span,23},Ink);
            FitText(Action,At+FVector2D(0,2),Span-8,12,Warning?WarningInk:HealthColor,true,true);
        }
    }
}

void ARogueliteHUD::DrawBoss(const ARogueliteEnemy& Boss) const
{
    using namespace CombatUI;
    const bool Core=Boss.GetEnemyType()==ERogueliteEnemyType::ZeroCore;
    const bool Early=Core || Boss.GetEnemyType()==ERogueliteEnemyType::Guard;
    const float Width=FMath::Clamp(float(LayoutSize.X)-627.f,288.f,476.f);
    const double X=LayoutSize.X*.5 + FMath::Clamp((1080.-LayoutSize.X)*.5,0.,66.);
    const auto Base=FVector2D(X-Width*.5,19);
    const float Percent=Boss.GetHealth()/FMath::Max(1.f,Boss.GetMaxHealth());
    const FLinearColor Tone=Boss.IsDamageLocked()?ShieldColor:Boss.IsArmorExposed()?RewardColor:FLinearColor(.89f,.24f,.34f);
    PanelHUD(Base,{Width,56},Tone);
    FitText(Boss.GetEnemyLabel()+FString::Printf(TEXT("   /   第 %d 阶段"),Boss.GetBossPhase()),Base+FVector2D(13,7),Width-140,15,White,false,true);
    TextHUD(FString::Printf(TEXT("%.0f / %.0f"),Boss.GetHealth(),Boss.GetMaxHealth()),Base+FVector2D(Width-66,9),12,Muted,true);
    BarHUD(Base+FVector2D(13,35),{Width-26,9},Percent,Tone);
    for (float F:{Early?.35f:.30f,Early?.70f:.65f})
        RectHUD(Base+FVector2D(13+(Width-26)*F,33),{2,13},Ink);

    FString Action;
    FLinearColor Mark=RewardColor;
    FVector Target;
    if (Boss.HasVisibleWarning() || Boss.HasActiveHazard()) { Action=Boss.GetAttackWarning(); Mark=WarningColor; }
    else if (Boss.GetWedgeTarget(Target))
    {
        const float Seconds=Boss.GetWedgeSafetyRemaining();
        Action=FString::Printf(TEXT("定界楔  %d / 3   ·   "),Boss.GetLockedWedges()+1);
        if (Boss.RequiresWedgeRelease()) Action+=TEXT("锁定中断，请松开再按");
        else if (Seconds>0) Action+=FString::Printf(TEXT("安全窗口  %.1f 秒"),Seconds);
        else Action+=TEXT("进入光环，锁定一秒");
    }
    else if (Boss.IsArmorExposed()) Action=TEXT("机枢破防   ·   集中攻击核心");
    else if (Boss.IsRecovering()) { Action=TEXT("收招中   ·   趁机进攻"); Mark=HealthColor; }
    if (!Action.IsEmpty())
    {
        const float W=FMath::Min(Width,TextSpan(Action,14,true)+36);
        RectHUD({X-W*.5,78},{W,31},Ink);
        FitText(Action,{X,82},W-15,14,Mark,true,true);
    }
}


void ARogueliteHUD::DrawVitals(const ARoguelitePlayerCharacter* Hero, bool Camp) const
{
    using namespace CombatUI;
    using A=ESurveyAction;
    const bool Sword=Hero->GetRole()==ERogueliteRole::Swordfighter;
    const bool Reload=Hero->IsReloading();
    const float Health=Hero->GetHealth()/FMath::Max(1.f,Hero->GetMaxHealth());
    const bool Low=Health<.3f;
    const bool Hurt=GetWorld()->GetTimeSeconds()-Hero->GetRecentDamageTime()<.42f;
    const float Width=FMath::Min(328.f,float(LayoutSize.X)*.316f);
    const float H=Camp?94.f:164.f;
    const FVector2D V(22,LayoutSize.Y-21-H);
    const auto Accent=Low || Hurt ? WarningColor : HealthColor;
    PanelHUD(V,{Width,H},Accent);

    // A two-tone stamped weapon silhouette. Variations share their family's shape.
    const int32 Family=Hero->GetWeaponIndex();
    const FVector2D Crest=V+FVector2D(28,25);
    RectHUD(Crest-FVector2D(15,15),{30,30},Track);
    const auto Metal=Sword ? RewardColor : ShieldColor;
    if (Sword)
    {
        const int32 Scale=Family==1?6:11;
        StrokeHUD(Crest+FVector2D(-10,10),Crest+FVector2D(Scale,-Scale),Metal,Family==0?5:3);
        StrokeHUD(Crest+FVector2D(-10,1),Crest+FVector2D(-1,10),White,3);
        if (Family==2) StrokeHUD(Crest+FVector2D(-5,11),Crest+FVector2D(10,-4),White,1.5f);
    }
    else
    {
        RectHUD(Crest-FVector2D(10,6),{Family==3?15.:22.,6},Metal);
        StrokeHUD(Crest+FVector2D(-5,-2),Crest+FVector2D(-8,8),White,4);
        if (Family==4) RectHUD(Crest+FVector2D(1,0),{3,7},Metal);
        if (Family==5) RectHUD(Crest-FVector2D(6,10),{11,3},White);
    }
    FitText(Hero->GetWeaponName(),V+FVector2D(54,10),Width-156,17,White,false,true);
    const float Right=Width-58.f;
    const FString Cycle=Key(PlayerOwner,A::Cycle);
    if (Sword)
    {
        const auto Info=Camp ? Hero->GetRoleLabel() : FString::Printf(TEXT("Lv. %d"),Hero->GetLevel());
        FitText(Info,V+FVector2D(Right,13),89,14,RewardColor,true,true);
    }
    else
    {
        const float Quick=Hero->GetPrecisionReadySeconds();
        const FString ReloadKey=Key(PlayerOwner,A::Reload);
        const bool Fast=Reload && Hero->IsEnhancedReload();
        const auto Info=Reload ? FString(Fast?TEXT("快速换弹"):TEXT("换弹中")) :
            FString::Printf(TEXT("%02d / %02d"),Hero->GetMagazineAmmo(),Hero->GetMagazineCapacity());
        FitText(Info,V+FVector2D(Right,8),91,15,Fast?HealthColor:Reload || Hero->GetMagazineAmmo()==0 ? RewardColor : White,true,true);
        const FString Action=Quick>0 ? FString::Printf(TEXT("%s  快装 %.1f"),*ReloadKey,Quick) :
            Fast?TEXT("精准加速"):ReloadKey+TEXT("  换弹");
        FitText(Action,V+FVector2D(Right,29),96,10,Quick>0?RewardColor:Fast?HealthColor:Muted,true,Quick>0 || Fast);
        if (Quick>0) RectHUD(V+FVector2D(Right-42,46),{84*FMath::Clamp(Quick/3.f,0.f,1.f),2},RewardColor);
    }
    auto Resource=[&](const TCHAR* Name,float Current,float Max,float Y,const FLinearColor& Tone,float Tall,bool Segments)
    {
        const float Available=Width-151.f;
        TextHUD(Name,V+FVector2D(15,Y),12,Tone,false,true);
        const auto Start=V+FVector2D(58,Y+9-Tall*.5);
        BarHUD(Start,{Available,Tall},Current/FMath::Max(1.f,Max),Tone);
        if (Segments && Max>1 && Max<=20)
            for (int I=1;I<FMath::RoundToInt(Max);++I)
                RectHUD(Start+FVector2D(Available*I/Max-.75,0),{1.5,Tall},Ink);
        FitText(RogueJourney::ResourceText(Current)+TEXT(" / ")+RogueJourney::ResourceText(Max),
            V+FVector2D(Width-49,Y),80,12,White,true);
    };
    if (!Camp)
    {
        Resource(TEXT("生命"),Hero->GetHealth(),Hero->GetMaxHealth(),48,Low?WarningColor:HealthColor,11,true);
        Resource(TEXT("护盾"),Hero->GetShield(),Hero->GetMaxShield(),73,ShieldColor,9,true);
    }
    const float Refund=Hero->GetRouteStaminaCue();
    const float StaminaY=Camp?48.f:98.f;
    Resource(TEXT("体力"),Hero->GetStamina(),Hero->GetMaxStamina(),StaminaY,RewardColor,6,false);
    if (Refund>0.f)
    {
        // Highlight the route's stamina benefit at acquisition and on each
        // successful refund. Follow the live bar if another swing spends it.
        const auto Tip=V+FVector2D(50,StaminaY+9);
        FLinearColor Recovery=HealthColor;
        Recovery.A=FMath::Min(1.f,Refund*3.f);
        StrokeHUD(Tip-FVector2D(4,0),Tip+FVector2D(4,0),Recovery,2);
        StrokeHUD(Tip-FVector2D(0,4),Tip+FVector2D(0,4),Recovery,2);
        const float W=(Width-151.f)*FMath::Clamp(Hero->GetStamina()/FMath::Max(1.f,Hero->GetMaxStamina()),0.f,1.f);
        const float Trail=bReduceFlash?0.f:W*FMath::Pow(1.f-Refund,3.f);
        RectHUD(V+FVector2D(58+Trail,StaminaY+13),{W-Trail,2},Recovery);
    }
    if (Camp)
    {
        FitText(Key(PlayerOwner,A::Attack)+TEXT("  攻击      ")+Key(PlayerOwner,A::Dash)+TEXT("  闪避      ")+Key(PlayerOwner,A::Build)+TEXT("  构筑"),
            V+FVector2D(15,69),Width-30,11,Muted);
    }
    else
    {
        BarHUD(V+FVector2D(15,123), {Width-30,3},float(Hero->GetExperience())/FMath::Max(1,Hero->GetNextLevelExperience()),ShieldColor);
        const FString Level=Sword ? TEXT("") : FString::Printf(TEXT("Lv. %d   "),Hero->GetLevel());
        FitText(Level+FString::Printf(TEXT("经验  %d / %d"),Hero->GetExperience(),Hero->GetNextLevelExperience()),
            V+FVector2D(15,133),Width-132,12,Muted);
        FitText(FString::Printf(TEXT("%d  金"),Hero->GetGold()),V+FVector2D(Right,132),96,13,RewardColor,true,true);
    }

    const float RightW=FMath::Min(285.f,float(LayoutSize.X)*.26f);
    const FVector2D Plate(LayoutSize.X-RightW-22,LayoutSize.Y-21-(Camp?80:112));
    const bool Unlocked=Hero->IsBurstUnlocked();
    const int32 Cost=Hero->GetBurstCost();
    const int32 Charge=Hero->GetBurstCharge();
    const float Active=Hero->GetBurstRemaining();
    const float Cooling=Hero->GetSkillCooldownRemaining();
    const bool Ready=Unlocked && Charge>=Cost;
    PanelHUD(Plate,{RightW,Camp?80.:112.},Ready || Active>0?RewardColor:ShieldColor);
    for (int Index=0;Index<2;++Index)
    {
        const bool Burst=Index==1;
        const bool Off=Burst && !Unlocked;
        const float Half=RightW*.5f;
        const FVector2D At=Plate+FVector2D(Half*Index+11,11);
        const FString KeyName=Key(PlayerOwner,Burst?A::Burst:A::Skill);
        const FString Name=Burst?(Sword?TEXT("展开刃环"):TEXT("同步射击")):Hero->SkillLabel(Hero->GetRole(),Hero->GetSkillIndex());
        const FString State=Off ? TEXT("首胜守卫解锁") : Burst ? (Active>0 ? FString::Printf(TEXT("%.1f 秒"),Active) :
            Ready ? FString(TEXT("爆发就绪")) : FString::Printf(TEXT("%d / %d"),Charge,Cost)) :
            Cooling<=0 ? FString(TEXT("可用")) : FString::Printf(TEXT("%.1f 秒"),Cooling);
        const auto Tone=Off ? Muted : Burst ? RewardColor : ShieldColor;
        const float Fill=Burst ? (Active>0 ? Active/4.f : float(Charge)/FMath::Max(1,Cost)) :
            1-Cooling/FMath::Max(.1f,Hero->GetSkillCooldownDuration());
        RectHUD(At,{28,24},Off || (Burst ? !Ready : Cooling>0) ? Track : Tone);
        FitText(KeyName,At+FVector2D(14,2),24,13,Off || (Burst ? !Ready : Cooling>0) ? White : Ink,true,true);
        FitText(Name,At+FVector2D(35,2),Half-54,13,Off ? Muted : White,false,true);
        BarHUD(At+FVector2D(0,32),{Half-22,5},Off?0:Fill,Tone);
        FitText(State,At+FVector2D(0,42),Half-20,12,Tone,false,true);
    }
    StrokeHUD(Plate+FVector2D(RightW*.5,13),Plate+FVector2D(RightW*.5,66),Edge);
    if (!Camp)
    {
        const auto Tip=Cycle+TEXT("  切换     ")+Key(PlayerOwner,A::Build)+TEXT("  构筑     ")+Key(PlayerOwner,A::Pause)+TEXT("  暂停");
        FitText(Tip,Plate+FVector2D(RightW*.5,81),RightW-22,12,Muted,true);
    }
}


void ARogueliteHUD::DrawAwareness(const ARoguelitePlayerCharacter* Hero, const ARogueliteGameMode* Mode) const
{
    using namespace CombatUI;
    const auto* PC=Cast<ARoguelitePlayerController>(PlayerOwner);
    const FVector2D Mid=LayoutSize*.5;
    const float Now=GetWorld()->GetTimeSeconds();
    if (Hero->GetRole()==ERogueliteRole::Gunner)
    {
        const bool Aim=Hero->IsManualAiming();
        const bool Blocked=Hero->IsMuzzleBlocked();
        const auto Tint=Blocked?WarningColor:Aim?RewardColor:White;
        const float Radius=PC?PC->Controls.Crosshair:1.f;
        if (Blocked)
        {
            for (int S:{-1,1})
            {
                const FVector2D Half(7*Radius,S*7*Radius);
                StrokeHUD(Mid-Half,Mid+Half,Ink,5);
                StrokeHUD(Mid-Half,Mid+Half,Tint,2.4f);
            }
            RectHUD(Mid+FVector2D(-44,27),{88,25},Ink);
            TextHUD(TEXT("枪口受阻"), Mid+FVector2D(0,30),12,WarningColor,true,true);
        }
        else
        {
            const float Spread=FMath::Clamp(Hero->GetAttackCooldownRemaining()/FMath::Max(.04f,Hero->GetAttackIntervalSeconds()),0.f,1.f);
            const float Gap=(Aim ? 4 : 6) + Spread*3;
            for (FVector2D Axis:{FVector2D(1,0),FVector2D(0,1)}) for (int S:{-1,1})
            {
                const auto Dir=Axis*Radius*S;
                StrokeHUD(Mid+Dir*(Gap-1),Mid+Dir*(Gap+7),Ink,3.5);
                StrokeHUD(Mid+Dir*Gap,Mid+Dir*(Gap+6),Tint,1.7f);
            }
            RectHUD(Mid-FVector2D(Radius,Radius),{Radius*2,Radius*2},Tint);
            if (Aim) RingHUD(Mid,16*Radius,1,Tint,1);
        }
    }
    if (Mode->IsRunOver() || Mode->IsInCamp()) return;
    const float HitAge=Now-Hero->GetRecentDamageTime();
    const float BreakAge=Now-Hero->GetShieldBreakTime();
    const bool Cracked=BreakAge>=0 && BreakAge<.75f;
    const bool Wounded=HitAge>=0 && HitAge<.55f;
    const bool Low=Hero->GetHealth()<Hero->GetMaxHealth()*.3f;
    if (Wounded || Cracked || Low)
    {
        const float Pulse=bReduceFlash ? .45f : .6f+.35f*FMath::Cos(Now*4.7f);
        FLinearColor Color=Cracked?ShieldColor:WarningColor;
        Color.A=bReduceFlash?.28f:Cracked?.8f-.58f*BreakAge/.75f:Wounded?.62f-.45f*HitAge/.55f:.37f*Pulse;
        const FVector2D Width(5, LayoutSize.Y);
        RectHUD({},Width,Color);
        RectHUD({LayoutSize.X-5,0},Width,Color);
        if (Cracked)
        {
            for (double X:{0.,LayoutSize.X-81})
                for (double Y:{0.,LayoutSize.Y-5}) RectHUD({X,Y},{81,5},Color);
        }
    }
    if (Cracked || Low)
    {
        const auto Tint=Cracked?ShieldColor:WarningColor;
        const FVector2D TL(22,LayoutSize.Y-218);
        RectHUD(TL,{110,28},Ink);
        TextHUD(Cracked?TEXT("护盾击破"):TEXT("生命垂危"),TL+FVector2D(55,4),13,Tint,true,true);
    }
    const auto* J=RogueJourney::Get(this);
    if (!J || J->ImpactTime<0 || Now<J->ImpactTime || Now-J->ImpactTime>1.05f || J->LastImpactDirection.IsNearlyZero()) return;
    // Store the world-space bearing at impact: walking past the old impact point
    // must not flip the indicator. Only rotating the camera changes its angle.
    const auto Unit=Direction(J->LastImpactDirection.Rotation().Yaw-PlayerOwner->GetControlRotation().Yaw);
    const auto At=Mid+Unit*108;
    ChevronHUD(At,Unit,16,Ink,8);
    ChevronHUD(At,Unit,16,WarningColor,4);
    ChevronHUD(At-Unit*10,Unit,9,WarningColor,2);
}

void ARogueliteHUD::DrawMessages(const ARoguelitePlayerCharacter* Hero, const ARogueliteGameMode* Mode) const
{
    using namespace CombatUI;
    const auto* PC=Cast<ARoguelitePlayerController>(PlayerOwner);
    const auto* J=RogueJourney::Get(this);
    const auto* D=Mode->IsInCamp()?nullptr:Mode->GetDungeon();
    const float Now=GetWorld()->GetTimeSeconds();
    const auto* Boss=Mode->GetBoss();
    const bool Wedge=IsValid(Boss) && Boss->IsWithinWedge();
    const bool Camp=Mode->IsInCamp();
    const bool Battle=D && D->GetActiveRoomId()!=INDEX_NONE;
    const FString Prompt=Hero->GetNearbyPrompt();
    const FString Feedback=Hero->GetCombatFeedback();
    const FString Tutorial=J ? J->GetHint(*Hero,*Mode) : FString();
    const FString Training=Hero->GetTrainingReadout();
    const bool HasTraining=!Training.IsEmpty() && !Prompt.Contains(TEXT("\n"));
    const auto* Practice=Camp && J ? J->PracticeTarget.Get() : nullptr;
    const bool Rehearsing=Practice && Practice->IsSpeciesPreview() &&
        FVector::Dist2D(Hero->GetActorLocation(),Practice->GetActorLocation())<1140;
    const float InputBand=FMath::Max(296.f,float(LayoutSize.X)*.401f-59.f);
    const float AltY=LayoutSize.Y-(Camp?126.f:203.f);
    const float PromptY=LayoutSize.Y-(Camp?86.f:97.f);
    const float CaptionSize=FMath::Clamp(14.f*(PC?PC->Controls.CaptionScale:1.f),12.f,20.f);
    if (Wedge)
    {
        const bool Repeat=Boss->RequiresWedgeRelease();
        const auto CurrentInput=Key(PlayerOwner,ESurveyAction::Interact);
        const auto Message=Repeat ? (PC && PC->Controls.bToggleInteract ?
            CurrentInput+TEXT("   取消并再次启动") : TEXT("松开并重新按住   ")+CurrentInput) : Prompt;
        Caption(Message,PromptY-20,InputBand,15,Repeat?WarningColor:RewardColor);
        const float Width=FMath::Min(InputBand-40,240.f);
        BarHUD({(LayoutSize.X-Width)*.5, PromptY+20},{Width,7},Boss->GetWedgeProgress(),RewardColor);
    }
    else if (!Prompt.IsEmpty())
    {
        TArray<FString> Lines;
        Prompt.ParseIntoArrayLines(Lines);
        if (Lines.Num()==1)
        {
            // "View or abandon" is secondary to the timed action on the arena.
            if (D && D->IsEventRunning() && Prompt.Contains(TEXT("放弃")))
                Caption(Prompt,LayoutSize.Y-57,InputBand,12,Muted);
            else Caption(Prompt,PromptY,InputBand,17,RewardColor);
        }
        else if (Lines.Num()>1)
        {
            const float Width=FMath::Min(float(LayoutSize.X)-70,750.f);
            const float Y=AltY-28.f*Lines.Num()-12;
            const FVector2D At((LayoutSize.X-Width)*.5,Y);
            PanelHUD(At,{Width,28.*Lines.Num()+14},RewardColor);
            for (int I=0;I<Lines.Num();++I)
            {
                const bool Selected=!I || Lines[I].StartsWith(TEXT("▶"));
                FitText(Lines[I],At+FVector2D(17,6+I*28),Width-34,I?14:16,Selected?RewardColor:White,false,Selected);
            }
        }
    }
    if (HasTraining)
        Caption(Training,AltY-39,LayoutSize.X*.72,14,HealthColor);
    if (!Feedback.IsEmpty() && !Feedback.Contains(TEXT("练习靶")))
    {
        if (Wedge || (!Prompt.IsEmpty() && !Camp))
            Caption(Feedback,LayoutSize.Y-169,InputBand,13,ShieldColor);
        else Caption(Feedback,LayoutSize.Y-57,InputBand,13,ShieldColor);
    }
    FString Status=LocalizedStatus(Hero->GetStatusMessage());
    if (Status==Feedback || (D && (Status.StartsWith(D->GetFloorName()) || Status.StartsWith(TEXT("清场")) ||
        Status==D->GetObjectiveText()))) Status.Reset();
    const bool Discovery=J && Now<J->DiscoveryUntil && !J->Discovery.IsEmpty();
    // Reserve separate lanes for lessons, interact prompts and short readouts.
    const bool BossFight=IsValid(Boss) && Boss->IsAlive();
    const float TopWidth=FMath::Max(290.f,float(LayoutSize.X)-665.f);
    const float TopY=BossFight?116.f:24.f;
    if (J && J->bSaveFailed)
        Caption(TEXT("存档未写入，请检查磁盘空间"),TopY,TopWidth,14,WarningColor);
    else if (Rehearsing)
    {
        const bool Success=Practice->HasPracticeSuccess();
        const bool Warning=Practice->HasVisibleWarning();
        const auto Accent=Success?HealthColor:Warning?WarningColor:RewardColor;
        const float W=FMath::Min(530.f,float(LayoutSize.X)-605.f);
        const float Size=FMath::Clamp(CaptionSize,13.f,18.f);
        const float H=Size*1.5f+47;
        const FVector2D At((LayoutSize.X-W)*.5,18);
        PanelHUD(At,{W,H},Accent);
        FitText(TEXT("无伤演练    /    ")+Practice->GetEnemyLabel(),At+FVector2D(15,7),W-113,14,White,false,true);
        FitText(Success?TEXT("应对成功"):Warning?TEXT("预警中"):TEXT("观察动作"),
            At+FVector2D(W-54,8),78,12,Accent,true,true);
        FitText(Practice->GetPracticePrompt(),At+FVector2D(W*.5,31),W-26,Size,Accent,true,true);
        if (Warning) BarHUD(At+FVector2D(13,H-8),{W-26,3},Practice->GetAttackProgress(),WarningColor);
    }
    else if (!Status.IsEmpty() && Hero->IsDamageNotice() && !HasTraining)
        Caption(Status,TopY,TopWidth,14,WarningColor);
    else if (Discovery && !BossFight && !HasTraining)
        Caption(J->Discovery,TopY,TopWidth,13,ShieldColor);
    else if (!Status.IsEmpty() && !Status.Contains(TEXT("\n")) && !HasTraining)
        Caption(Status,TopY,TopWidth,14,HealthColor);
    if (!Tutorial.IsEmpty() && !Rehearsing && !HasTraining && !Wedge && !BossFight && Prompt.IsEmpty())
    {
        if (Battle) Caption(Tutorial,LayoutSize.Y-102,InputBand,FMath::Min(CaptionSize,14.f),RewardColor);
        else Caption(Tutorial,LayoutSize.Y-(Camp?124.f:152.f),InputBand,CaptionSize,RewardColor);
    }
}
