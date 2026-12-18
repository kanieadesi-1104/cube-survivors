#include "RogueliteMVP.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteDungeon.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"

namespace RogueSpecies
{
	using EType = ERogueliteEnemyType;
	struct FEntry
	{
		EType Type;
		const TCHAR* Name;
		const TCHAR* Counter;
		int8 Resist = -1;
		int8 Weak = -1;
	};
	// Discovery, practice, elemental multipliers and the death recap share one catalogue.
	static constexpr FEntry Entries[] = {
		{EType::Grunt, TEXT("巡逻兵"), TEXT("短拳抬肘时往侧面走。轻击可格挡，出拳后有 0.6 秒空隙。")},
		{EType::Runner, TEXT("疾行斥候"), TEXT("俯身时锁定突袭方向，横移避开后追击落脚点。")},
		{EType::Guard, TEXT("铸门守卫"), TEXT("圆震向外退，扇形绕背。七成血后踏步逼近，三成半后准备连续反击。")},
		{EType::Shooter, TEXT("余烬射手"), TEXT("瞄线过半不再跟随。横移、掩体或刀刃都能挡下余烬弹。")},
		{EType::Bulwark, TEXT("重盾卫士"), TEXT("正面盾甲减伤 20%。盾抬起时绕到侧后，避开宽弧横扫。")},
		{EType::Stormcaller, TEXT("风暴唤师"), TEXT("扇形五矢与十二道环弹交替。穿过弹隙，电弧亮起时换岸。"), 1, 2},
		{EType::IronRam, TEXT("熔炉铁角"), TEXT("让铁角撞上炉壁。沿侧廊避开喷气，残血时每次冲锋都要看第二条线。"), 0, 1},
		{EType::RuinsMite, TEXT("石隙爬虫"), TEXT("伏低后短扑。不要退入墙角，横扫可同时清掉一群。")},
		{EType::TideCaster, TEXT("潮汐弩手"), TEXT("三道潮矢之间留有空隙。拉开后穿隙，也可借高堤挡弹。")},
		{EType::ForgeCharger, TEXT("炉甲冲角"), TEXT("冲锋带亮起即固定方向。诱它撞向实体可争取 1.8 秒反击。"), 0, 1},
		{EType::WindDiver, TEXT("风剪翼兽"), TEXT("阴影是当前位置，箭纹圆环是落点。离开圆环后有 1.6 秒低位窗口。")},
		{EType::HoverArcher, TEXT("悬翼射手"), TEXT("高空瞄准，收翼射击。躲开射线，追到低处有 1.8 秒反击。")},
		{EType::RootWhip, TEXT("根鞭守丛"), TEXT("地面根刺成列爆开。穿过分段空隙，沿根茎侧面接近。"), 1, 0},
		{EType::BellKeeper, TEXT("响铃祭工"), TEXT("铃声后为菱形圈内的同伴加盾。沿连线打断施法，或击碎薄盾。")},
		{EType::SeedLobber, TEXT("石籽投手"), TEXT("石籽沿弧线飞往固定圆心。离开落点，或借高墙拦住投石。")},
		{EType::GateRoller, TEXT("闸轮滚卫"), TEXT("滚轮直行，转向需要停顿。跳上侧台，或让它撞堤再近身。")},
		{EType::MistMage, TEXT("雾灯术士"), TEXT("灯区内远处轮廓变暗，危险标记依旧可见。走出雾圈或打碎灯体。"), 1, 2},
		{EType::WaterAmbusher, TEXT("水路潜袭者"), TEXT("跟随水纹判断位置。连响后跃出水面，侧移避开落点再反击。")},
		{EType::Riveter, TEXT("铆钉工兵"), TEXT("钉阵延时弹出。用武器先拆中央铆钉，或离开齿形圈。")},
		{EType::CoreMender, TEXT("炉芯修补者"), TEXT("十字圈标出修补目标。沿连线转火，遮挡、击败或使它失衡都能断开。"), 0, 2},
		{EType::ChainWarden, TEXT("链锤监工"), TEXT("蓄力 0.95 秒后横扫。绕过持锤侧，收链时贴近攻击。")},
		{EType::BannerBulwark, TEXT("持旗重盾"), TEXT("旗帜连接的护卫轮流替主将承伤。先砍旗杆，或绕背避开盾甲与护卫。")},
		{EType::WindAlpha, TEXT("风剪领翼"), TEXT("两次俯冲各有独立落点和低位窗口。第一次反击后留出闪避体力。")},
		{EType::TwinRoller, TEXT("双闸滚卫"), TEXT("两岸依次放行滚轮。盯住通道端点的双箭头，换到未亮的一侧。")},
		{EType::DeepLantern, TEXT("深灯引潮者"), TEXT("亮灯后只召集一队护卫。抢先破灯可阻止增援并驱散雾区。"), 1, 2},
		{EType::MoltenRam, TEXT("熔铠冲角"), TEXT("引它撞炉。护甲张开时失衡收益翻倍，适合重击追打。"), 0, 1},
		{EType::MasterMender, TEXT("总装修补者"), TEXT("两条修补线轮换。打断正在发光的一条，再处理下一个机械目标。"), 0, 2},
		{EType::ZeroCore, TEXT("归零机枢"), TEXT("装甲锁住时前往发光楔台，持续交互一秒。三楔锁定后有四秒输出窗口。")},
		{EType::Device, TEXT("敌方机关"), TEXT("用近战或射击提前拆除。机关不计入房间敌人数。")}
	};
	static_assert(UE_ARRAY_COUNT(Entries) == int32(EType::Device) + 1);
	const FEntry& Get(EType Type)
	{
		const int32 Index = int32(Type);
		return Index < int32(UE_ARRAY_COUNT(Entries)) && Entries[Index].Type == Type ? Entries[Index] : Entries[0];
	}
}

FString ARogueliteEnemy::SpeciesName(ERogueliteEnemyType Type)
{
	return RogueSpecies::Get(Type).Name;
}

FString ARogueliteEnemy::SpeciesCounter(ERogueliteEnemyType Type)
{
	const auto& Entry = RogueSpecies::Get(Type);
	const TCHAR* Symbols[] = { TEXT("火"), TEXT("水"), TEXT("磁") };
	if (Entry.Resist < 0) return Entry.Counter;
	return FString::Printf(TEXT("%s  抗%s ×0.8 · 弱%s ×1.2"), Entry.Counter, Symbols[Entry.Resist], Symbols[Entry.Weak]);
}

float ARogueliteEnemy::ElementScale(int32 Element) const
{
	if (Element < 0 || Element > 2) return 1.f;
	const auto& Entry = RogueSpecies::Get(EnemyType);
	return Element == Entry.Resist ? .8f : Element == Entry.Weak ? 1.2f : 1.f;
}

bool ARogueliteEnemy::IsHeavy() const
{
	using E = ERogueliteEnemyType;
	return IsGuard() || IsElite() || EnemyType == E::Bulwark || EnemyType == E::GateRoller ||
		EnemyType == E::ForgeCharger || EnemyType == E::ChainWarden;
}

bool ARogueliteEnemy::IsShieldBearer() const
{
	return EnemyType == ERogueliteEnemyType::Bulwark || EnemyType == ERogueliteEnemyType::BannerBulwark;
}

bool ARogueliteEnemy::IsRanged() const
{
	using E = ERogueliteEnemyType;
	switch (EnemyType)
	{
	case E::Shooter: case E::TideCaster: case E::HoverArcher: case E::Stormcaller:
	case E::RootWhip: case E::BellKeeper: case E::SeedLobber: case E::MistMage:
	case E::Riveter: case E::CoreMender: case E::DeepLantern: case E::MasterMender:
	case E::ZeroCore: case E::TwinRoller:
		return true;
	default: return false;
	}
}

float ARogueliteEnemy::WarningTime(float Duration) const
{
	return Duration * FMath::Clamp(RogueExpedition::WarningScale(this), 1.f, 2.f);
}

bool ARogueliteEnemy::CanTakeCombatHit() const
{
	if (bDead || IsActorBeingDestroyed() || !GetWorld()) return false;
	if (bTrainingDummy)
	{
		if (!IsDevice()) return !bPreviewSpecies || (!bSubmerged && !IsDamageLocked());
		const auto* Source = Cast<ARogueliteEnemy>(GetOwner());
		return IsValid(Source) && Source->IsSpeciesPreview() && Source->IsAlive() && Source->Mechanism.Get() == this;
	}
	if (GetWorld()->GetTimeSeconds() < SpawnProtectionUntil || IsDamageLocked() || bSubmerged) return false;
	if (IsDevice())
	{
		const auto* Source = Cast<ARogueliteEnemy>(GetOwner());
		return IsValid(Source) && !Source->IsDevice() && Source->IsAlive() && Source->Mechanism.Get() == this &&
			Source->CanTakeCombatHit();
	}
	const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	return !Mode || (!Mode->IsRunOver() && (!Mode->IsDungeonMode() || Mode->IsEnemyActiveForPlayer(this)));
}

void ARogueliteEnemy::PushBy(const FVector& Delta)
{
	if (bTrainingDummy || IsHeavy() || IsDevice() || !CanTakeCombatHit() || Delta.ContainsNaN()) return;
	const FVector Step = FVector(Delta.X, Delta.Y, 0).GetClampedToMaxSize(250.f);
	FVector Ground;
	if (!IsAirborneFoe() && (!FindGround(GetActorLocation() + Step, Ground) ||
		GetActorLocation().Z - GetCapsuleComponent()->GetScaledCapsuleHalfHeight() - Ground.Z > 55.f)) return;
	FHitResult Hit;
	const FVector From = GetActorLocation();
	AddActorWorldOffset(Step, true, &Hit);
	// Forced displacement is not an attack sweep.
	PreviousContact += GetActorLocation()-From;
	if ((!IsTelegraphing() && (!bAttackReserved || bReleaseRecorded)) || IsAirborneFoe() || Pattern != EPattern::None) return;
	// A real displacement translates the warning with the caster without changing its aim.
	const FVector Travel = GetActorLocation() - From;
	SlamOrigin += Travel;
	GroundTelegraphLocation += Travel;
	if (ActiveTelegraph.IsValid()) ActiveTelegraph->AddActorWorldOffset(Travel);
	for (const auto& Warning : AdditionalWarnings)
		if (Warning.IsValid()) Warning->AddActorWorldOffset(Travel);
}

void ARogueliteEnemy::RefreshSlow(float Now)
{
	const float Scale = IsGuard() ? .4f : IsElite() ? .6f : 1.f;
	if (Now >= DrenchedUntil) DrenchStrength = 0.f;
	RouteStrength = 0.f;
	SlowUntil = -1.f;
	SlowSources.RemoveAllSwap([Now](const FVector2f& S){ return S.Y <= Now; }, EAllowShrinking::No);
	for (const FVector2f& Source : SlowSources)
	{
		RouteStrength = FMath::Max(RouteStrength, Source.X);
		SlowUntil = SlowUntil < 0 ? Source.Y : FMath::Min(SlowUntil, Source.Y);
	}
	const float Value = FMath::Max(DrenchStrength, RouteStrength);
	SlowFraction = FMath::Clamp(Value, 0.f, .35f) * Scale;
	GetCharacterMovement()->MaxWalkSpeed = MoveSpeed * (1.f - SlowFraction);
}

void ARogueliteEnemy::SetDrenched(float Fraction, float Duration)
{
	if (bDead || IsDevice()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	DrenchStrength = FMath::IsFinite(Duration) && Duration > 0 && FMath::IsFinite(Fraction) ? FMath::Clamp(Fraction, 0.f, .35f) : 0.f;
	DrenchedUntil = DrenchStrength > 0 ? Now + Duration : -1.f;
	RefreshSlow(Now);
}

float ARogueliteEnemy::StaggerLimit() const
{
	return IsGuard() ? 240.f : IsElite() ? 150.f : IsHeavy() ? 100.f : 60.f;
}

float ARogueliteEnemy::GetStaggerRatio() const
{
	return FMath::Clamp(StaggerPoints / StaggerLimit(), 0.f, 1.f);
}

bool ARogueliteEnemy::IsStaggered() const
{
	return !bDead && GetWorld() && GetWorld()->GetTimeSeconds() < StunUntil;
}

bool ARogueliteEnemy::IsCommittedHeavy() const
{
	if (!GetWorld()) return false;
	const float Now = GetWorld()->GetTimeSeconds();
	return bCommittedBlow || (bRunnerLunging && IsHeavy() && (!IsGuard() || EnemyType == ERogueliteEnemyType::IronRam))
		|| (Pattern == EPattern::Leg && (bReleaseRecorded || (bPreviewSpecies && !IsTelegraphing())) && Now < PatternUntil);
}

bool ARogueliteEnemy::IsStaggerProtected() const
{
	return !bDead && GetWorld() && (GetWorld()->GetTimeSeconds() < PoiseUntil || IsCommittedHeavy());
}

void ARogueliteEnemy::AddStagger(float Amount)
{
	if (IsDevice() || bStaggerQueued || !CanTakeCombatHit() || Amount <= 0.f || !FMath::IsFinite(Amount)) return;
	const float Now = GetWorld()->GetTimeSeconds();
	if (Now < PoiseUntil) return;
	LastStaggerHit = Now;
	StaggerPoints += Amount * (EnemyType == ERogueliteEnemyType::MoltenRam && IsArmorExposed() ? 2.f : 1.f);
	if (StaggerPoints < StaggerLimit()) return;
	if (IsCommittedHeavy()) bStaggerQueued = true;
	else Stagger();
}

void ARogueliteEnemy::Stagger()
{
	const float Now = GetWorld()->GetTimeSeconds();
	bStaggerQueued = false;
	StaggerPoints = 0.f;
	StunUntil = Now + (IsGuard() ? .5f : IsElite() ? .6f : .8f);
	PoiseUntil = Now + (IsGuard() ? 8.f : IsElite() ? 6.f : 4.f);
	CancelCommittedAttack();
	if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
	GetCharacterMovement()->StopMovementImmediately();
	RecoveryUntil = FMath::Max(RecoveryUntil, StunUntil);
	NextAttackTime = FMath::Max(NextAttackTime, StunUntil + .08f);
	if (IsAirborneFoe() && !IsInAirRecovery())
	{
		// Descend under collision, keeping the cancelled dive harmless.
		AirPhase = EAirPhase::Rest;
		AirPhaseEnd = RecoveryUntil = FMath::Max(RecoveryUntil, Now + 1.6f);
		AirEndpoint = GetFlightLootOrigin() + FVector(0, 0, 37);
	}
	if (bPreviewSpecies) PracticeInterrupted();
	const auto Style = RogueEnemySignals::Read(GetWorld());
	ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation(), 86.f, Style.Flash(Style.Counter()), .24f);
	RogueExpedition::Sound(this, TEXT("Hammer"), GetActorLocation());
}

float ARogueliteEnemy::GetBarrier() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < BarrierUntil ? Barrier : 0.f;
}

void ARogueliteEnemy::TickDebuffs(float Now, float Dt)
{
	if ((DrenchStrength > 0.f && Now >= DrenchedUntil) || (RouteStrength > 0.f && Now >= SlowUntil)) RefreshSlow(Now);
	if (bStaggerQueued && !IsCommittedHeavy()) Stagger();
	if (StaggerPoints > 0.f && !bStaggerQueued && Now > LastStaggerHit + 3.f)
		StaggerPoints = FMath::Max(0.f, StaggerPoints - 20.f * FMath::Min(Dt, Now - LastStaggerHit - 3.f));
	if (IsStaggered() && IsInAirRecovery())
		AddActorWorldOffset((AirEndpoint - GetActorLocation()).GetClampedToMaxSize(410.f * Dt), true);
	if (Barrier > 0.f && Now >= BarrierUntil) Barrier = 0.f;
}

FString ARogueliteEnemy::GetDamageLabel() const
{
	return GetEnemyLabel() + TEXT(" · ") + GetAttackWarning();
}

void ARogueliteEnemy::HitHero(ARoguelitePlayerCharacter& Hero, float Amount, const FVector& Origin, bool bParryable,
	bool bRay, const FString& Name)
{
	if (bTrainingDummy || bDead || Hero.IsDead() || Amount <= 0.f) return;
	RogueExpedition::Threat(this, Origin, GetEnemyLabel(), Name.IsEmpty() ? GetAttackWarning() : Name);
	Hero.ReceiveEnemyHit(Amount, this, bParryable, bRay);
}

bool ARogueliteEnemy::HasLine(const FVector& Start, const FVector& End, const AActor* Target) const
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(EnemyLineCheck), false, this);
	if (Target) Query.AddIgnoredActor(Target);
	if (Mechanism.IsValid()) Query.AddIgnoredActor(Mechanism.Get());
	FHitResult Hit;
	return !GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query);
}

bool ARogueliteEnemy::GetEscortTarget(FVector& OutTarget) const
{
	auto* Dungeon = GetCombatDungeon();
	return Dungeon && !IsGuard() && !IsElite() && !IsDevice() && !bTrainingDummy &&
		Dungeon->GetEscortLocation(OutTarget);
}

FVector ARogueliteEnemy::TargetPosition(const ARoguelitePlayerCharacter& Player) const
{
	FVector Escort;
	if (GetEscortTarget(Escort) && FVector::DistSquared2D(GetActorLocation(), Escort) <
		FVector::DistSquared2D(GetActorLocation(), Player.GetActorLocation()) * 1.2)
		return Escort;
	return Player.GetActorLocation();
}

void ARogueliteEnemy::TryHitEscort(const FVector& Origin, float Radius, float HalfAngle)
{
	FVector Escort;
	if (bEscortHit || !GetEscortTarget(Escort) || FVector::Dist2D(Origin, Escort) > Radius ||
		FMath::Abs(Escort.Z - Origin.Z) > 160 || (HalfAngle < 179.f && FVector::DotProduct(
		(Escort - Origin).GetSafeNormal2D(), AttackDirection) < FMath::Cos(FMath::DegreesToRadians(HalfAngle))) ||
		!HasLine(Origin, Escort)) return;
	bEscortHit = true;
	GetCombatDungeon()->DamageEscort(this);
}
