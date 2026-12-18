#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"

#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

bool ARogueliteEnemy::IsFrontalShieldHit(const AActor* Source) const
{
	return IsShieldBearer() && IsValid(Source) && !IsStaggered() &&
		FVector::DotProduct(GetActorForwardVector(),(Source->GetActorLocation()-GetActorLocation()).GetSafeNormal2D()) >= .5;
}

void ARogueliteEnemy::AdjustPracticeHit(const AActor* Source, float& Damage, float& Stagger) const
{
	if (!bTrainingDummy) return;
	if (IsDevice() || !CanTakeCombatHit()) { Damage = Stagger = 0.f; return; }
	if (!bPreviewSpecies) return;
	if (IsFrontalShieldHit(Source))
	{
		Damage *= .8f;
		if (EnemyType == ERogueliteEnemyType::BannerBulwark && Mechanism.IsValid() &&
			LinkVisual && LinkVisual->IsVisible()) Damage *= .55f;
	}
	// Heavy commitments queue the break, but still accumulate points.
	if (bStaggerQueued || GetWorld()->GetTimeSeconds() < PoiseUntil) Stagger = 0.f;
	else if (EnemyType == ERogueliteEnemyType::MoltenRam && IsArmorExposed()) Stagger *= 2.f;
}

bool ARogueliteEnemy::HasPracticeSuccess() const
{
	return bPreviewSpecies && !bDead && !bWedgeLit && GetWorld() &&
		GetWorld()->GetTimeSeconds() < Practice.SuccessUntil;
}

FString ARogueliteEnemy::GetPracticePrompt() const
{
	if (!bPreviewSpecies || bDead) return FString();
	if (bWedgeLit) return TEXT("演练击中楔标，实战长按锁楔");
	if (HasPracticeSuccess()) return Practice.Result;
	if (IsStaggered()) return TEXT("已失衡，趁停顿追击");
	if (bSubmerged) return TEXT("潜水时打不中，跟着水纹走");
	if (IsArmorExposed())
		return IsGuard() ? TEXT("三楔已锁，趁四秒开甲集中攻击") : TEXT("撞炉开甲，重击失衡翻倍");
	if (Mechanism.IsValid())
	{
		switch (Mechanism->DeviceKind)
		{
		case EDevice::Flag: return TEXT("旗帜分摊正面伤害，先砍旗或绕后");
		case EDevice::Lamp:
			if (IsElite()) return bEscortsCalled ? TEXT("护卫已到，击碎雾灯驱散灯区") : TEXT("护卫抵达前，先打碎发光雾灯");
			return Practice.bDimmed ? TEXT("远靶变暗，走出灯圈或击碎灯体") : TEXT("进入灯圈观察远靶，再打碎灯体");
		case EDevice::Spikes: return TEXT("钉阵弹起前，打掉齿圈中央的铆钉");
		default: break;
		}
	}
	if (IsInAirRecovery() && HasCounterOpening()) return TEXT("已落低，贴近反击再离开落点");
	if (HasCounterOpening() && !IsShieldBearer())
		return Practice.bTouched ? TEXT("这次碰到了，仍可趁收招反击") : TEXT("两侧亮起，抓住收招反击");
	if (Practice.bTouched && !IsTelegraphing() && Pattern == EPattern::None)
		return TEXT("这次碰到了，下一次提前侧移");
	using E = ERogueliteEnemyType;
	switch (EnemyType)
	{
	case E::Grunt: return TEXT("抬肘时移向侧面，出拳后反击");
	case E::RuinsMite: return TEXT("短扑前横移，落地后用横扫反击");
	case E::Runner: return TEXT("避开窄扇面，在突袭终点反击");
	case E::Bulwark: case E::BannerBulwark:
		if (Pattern == EPattern::Banner) return TEXT("旗帜即将落地，找到发光旗杆");
		return TEXT("正面盾挡两成伤害，绕过盾面攻击");
	case E::Shooter: return TEXT("瞄线过半时横移，或挥刀斩弹");
	case E::TideCaster: return TEXT("三岔潮矢，拉开距离穿过弹隙");
	case E::WindDiver: return TEXT("离开箭纹圆环，落地后靠近攻击");
	case E::HoverArcher: return TEXT("前半追瞄，收翼时侧移，短环处反击");
	case E::WindAlpha: return DiveNumber%2 ? TEXT("避开首个落点，留体力躲第二次") : TEXT("看第二个圆环，落低后追击");
	case E::RootWhip: return TEXT("走进根刺间的空隙，再靠近本体");
	case E::BellKeeper: return Pattern == EPattern::Ward ? TEXT("听见铃声，沿连线打断护盾施法") : TEXT("避开飞弹，近身打断下一次响铃");
	case E::SeedLobber: return TEXT("落点已经锁定，走出石籽圆圈");
	case E::GateRoller: return TEXT("跳离直线，滚轮撞堤后再攻击");
	case E::MistMage: return TEXT("看菱形灯圈，落灯后拆掉灯体");
	case E::WaterAmbusher: return TEXT("连响时侧移，扑出水面后反击");
	case E::Riveter: return TEXT("留意齿圈，拆掉中央铆钉");
	case E::CoreMender: return TEXT("沿修补线攻击本体，用失衡打断");
	case E::MasterMender: return Practice.LinkIndex ? TEXT("修补已换线，追着亮线打断本体") : TEXT("两条线轮换，重击打断当前修补");
	case E::ChainWarden: return TEXT("绕到持锤侧身后，收链时攻击");
	case E::TwinRoller: return Pattern == EPattern::Roll ? TEXT("看双箭头，换到未亮的一侧") : TEXT("避开飞弹，下一轮滚轮将换岸");
	case E::DeepLantern: return TEXT("亮灯后抢先拆灯，阻止护卫入场");
	case E::ForgeCharger: case E::MoltenRam: return TEXT("让开冲锋带，引它撞上条纹挡板");
	case E::Guard:
		if (Pattern == EPattern::Step) return TEXT("踏步没有伤害，留力避开下一招");
		return bGuardCleave ? TEXT("扇形劈砍，走到背后反击") : TEXT("圆震向外退，落锤后靠近");
	case E::Stormcaller:
		if (Pattern == EPattern::Arc) return TEXT("电弧持续三秒，切到另一侧");
		return bRingVolley ? TEXT("十二发环弹，从相邻射线间穿过") : TEXT("扇形五矢，走出边线或穿过弹隙");
	case E::IronRam:
		if (Pattern == EPattern::Vent) return TEXT("炉口喷气，走另一侧通道");
		return bGuardCleave ? TEXT("贴身横扫，绕向背后") : TEXT("走出冲锋带，留意第二次预警");
	case E::ZeroCore:
		if (BossPhase == 3) return TEXT("三阶机臂冲锋，横移离开整条带");
		if (BossPhase == 2) return Pattern == EPattern::Beam ? TEXT("二阶跨区射线，侧移越过边线") : TEXT("二阶扇射，走进弹隙");
		return bGuardCleave ? TEXT("一阶机臂横扫，绕向背后") : TEXT("一阶圆震，原地跳无效，退到圈外");
	default: return TEXT("读预警，避开后攻击");
	}
}

void ARogueliteEnemy::PracticeCounter(const TCHAR* Message)
{
	if (!bPreviewSpecies || bWedgeLit || !GetWorld()) return;
	const bool bNew = !HasPracticeSuccess();
	Practice.SuccessUntil = GetWorld()->GetTimeSeconds() + 1.15f;
	Practice.Result = Message;
	if (bNew)
	{
		const auto Style = RogueEnemySignals::Read(GetWorld());
		ARoguelitePresentation::Pulse(GetWorld(),GetActorLocation()-FVector(0,0,46),71,Style.Flash(Style.Counter()),.21f);
	}
}

void ARogueliteEnemy::PracticeHit(const AActor* Source)
{
	if (!Source || !Source->IsA<ARoguelitePlayerCharacter>()) return;
	if (IsShieldBearer() && !IsStaggered() && !IsFrontalShieldHit(Source))
		PracticeCounter(TEXT("绕盾成功，这次打出了全额伤害"));
	else if (IsArmorExposed())
		PracticeCounter(IsGuard() ? TEXT("已命中暴露核心，继续输出") : TEXT("已命中开甲部位，失衡翻倍"));
	else if (HasCounterOpening())
		PracticeCounter(IsAirborneFoe() ? TEXT("抓住了低飞反击窗口") : TEXT("抓住了收招反击窗口"));
}

void ARogueliteEnemy::PracticeInterrupted()
{
	Practice.bAwaitWedge = false;
	Practice.ContactAt = Practice.LinkUntil = -1.f;
	Practice.ReturnAt = RecoveryUntil;
	Practice.ReturnFrom = GetActorLocation();
	NextPreview = RecoveryUntil + .78f;
	if (Practice.Stop.IsValid()) Practice.Stop->SetVisibility(false,true);
	PracticeCounter(TEXT("失衡成功，趁停顿继续攻击"));
}

void ARogueliteEnemy::UpdatePracticeContact(const FVector& From, const FVector& To, float Radius)
{
	if (Practice.bTouched) return;
	const auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
	if (!Hero) return;
	const FVector Pos = Hero->GetActorLocation();
	if (Practice.Stop.IsValid() && Practice.Stop->IsVisible() &&
		FVector::DotProduct(Pos-SlamOrigin,AttackDirection) > CommittedChargeTravel+GetCapsuleComponent()->GetScaledCapsuleRadius()) return;
	const FVector Hit = FMath::ClosestPointOnSegment(Pos,From,To);
	if (FVector::DistSquared2D(Pos,Hit)>FMath::Square(Radius) || FMath::Abs(Pos.Z-Hit.Z)>140.f ||
		!HasLine(Hit,Pos,Hero)) return;
	if (EnemyType == ERogueliteEnemyType::GateRoller && Pos.Z-Hero->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() >
		SlamOrigin.Z-GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+47.f) return;
	if (EnemyType == ERogueliteEnemyType::Runner &&
		FVector::DotProduct((Pos-SlamOrigin).GetSafeNormal2D(),AttackDirection) < FMath::Cos(FMath::DegreesToRadians(WindupAngle))) return;
	Practice.bInPath = true;
	Practice.bTouched = !Hero->IsInDashProtection();
}

void ARogueliteEnemy::ResolvePracticeContact()
{
	// Standing outside the demonstration cannot award a dodge. The player
	// must have occupied the forecast shape before actually getting clear.
	if (!Practice.bInPath || Practice.bTouched || HasPracticeSuccess()) return;
	PracticeCounter(TEXT("已避开这招，收招时反击"));
}

void ARogueliteEnemy::ShowPracticeWedge()
{
	if (!bPreviewSpecies || EnemyType != ERogueliteEnemyType::ZeroCore || LockedWedges >= 3) return;
	const float Yaw = LockedWedges == 0 ? -32.f : LockedWedges == 1 ? 32.f : 0.f;
	const FVector Point = Practice.Point + GetActorForwardVector().RotateAngleAxis(Yaw,FVector::UpVector)*276.f;
	if (!PlaceDevice(EDevice::PracticeWedge,Point)) return;
	ClearPracticeVolley();
	Practice.bAwaitWedge = false;
	bWedgeLit = true;
	Health = LockedWedges == 2 ? 1.f : MaxHealth*(LockedWedges == 0 ? .70f : .35f);
	RogueExpedition::Sound(this,TEXT("Wedge"),Point);
}

void ARogueliteEnemy::PracticeDeviceHit(ARogueliteEnemy& Device)
{
	if (!bPreviewSpecies || Mechanism.Get() != &Device || bDead) return;
	const EDevice Kind = Device.DeviceKind;
	const FVector Where = Device.GetActorLocation();
	const bool bPrevented = !bEscortsCalled;
	const float Now = GetWorld()->GetTimeSeconds();
	Device.bDead = true;
	ClearDevice();
	StopSupport();
	Practice.NextPair = -1.f;
	Practice.LinkUntil = EnemyType == ERogueliteEnemyType::MistMage ? Now + 1.5f : -1.f;
	bEscortsCalled = false;
	UpdatePracticeSupport(Now);
	ARoguelitePresentation::Impact(GetWorld(),Where,FVector::UpVector);
	if (Kind == EDevice::PracticeWedge)
	{
		bWedgeLit = false;
		++LockedWedges;
		CombatCycle = 0;
		BossPhase = FMath::Min(LockedWedges + 1,3);
		StrikeStarted = -100.f;
		NextPreview = RecoveryUntil = Now + (LockedWedges == 3 ? 4.f : 1.2f);
		RogueExpedition::Sound(this,TEXT("Wedge"),Where);
		PracticeCounter(LockedWedges == 3 ? TEXT("三楔已锁，四秒内集中攻击核心") :
			LockedWedges == 2 ? TEXT("第二楔已锁，实战此时开放第三楔") : TEXT("第一楔已锁，准备二阶扇射"));
		return;
	}
	if (Kind == EDevice::Spikes)
	{
		CancelCommittedAttack();
		RecoveryUntil = Now + RogueEnemyV8::Attack(EnemyType).MissRecovery;
		NextPreview = FMath::Max(AttackStarted + RogueEnemyV8::Attack(EnemyType).StartPeriod,RecoveryUntil+.55f);
		PracticeCounter(TEXT("铆钉已拆，钉阵不会弹起"));
	}
	else if (Kind == EDevice::Flag) PracticeCounter(TEXT("旗帜已拆，护卫不再分摊伤害"));
	else PracticeCounter(IsElite() && bPrevented ? TEXT("已提前熄灯，阻止了护卫增援") : TEXT("灯区已解除，远处视野恢复"));
}
