#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteBalanceV8.h"
#include "RoguelitePresentation.h"
#include "RogueliteExpedition.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace
{
	struct FWeaponSpec
	{
		const TCHAR* Label;
		const TCHAR* Mesh;
		float Damage, Interval, Range, HalfAngle, Windup, ActiveEnd;
		int32 Capacity;
		float Reload, MuzzleForward, MuzzleHeight;
		float FalloffStart = 0;
		float MinimumDamageScale = 1;
	};
	const FWeaponSpec Weapons[] = {
		{TEXT("大剑"), TEXT("Greatsword"), 24, .82f, 198, 72, .24f, .63f, 0, 0, 0, 0},
		{TEXT("小刀"), TEXT("Knife"), 5, .10f, 138, 32, .16f, .62f, 0, 0, 0, 0},
		{TEXT("太刀"), TEXT("Katana"), 18, .49f, 171, 55, .28f, .54f, 0, 0, 0, 0},
		{TEXT("手枪"), TEXT("Pistol"), 14, .38f, 2250, 0, 0, 0, 9, 1.05f, 23, 10.7f, 850, .60f},
		{TEXT("冲锋枪"), TEXT("SMG"), 6.5f, .105f, 1700, 0, 0, 0, 24, 1.45f, 34.4f, 10.4f, 580, .48f},
		{TEXT("步枪"), TEXT("Rifle"), 18, .32f, 3000, 0, 0, 0, 15, 1.75f, 47.2f, 10.4f, 1150, .70f}
	};

	const TCHAR* const WeaponForms[][3] = {
		{TEXT("铸锋大剑"), TEXT("回锋大剑"), TEXT("断垣大剑")},
		{TEXT("刻痕短刃"), TEXT("追影短刃"), TEXT("裂甲短刃")},
		{TEXT("折光长刀"), TEXT("踏风长刀"), TEXT("沉月长刀")},
		{TEXT("巡界手枪"), TEXT("余响手枪"), TEXT("护路手枪")},
		{TEXT("短风冲锋枪"), TEXT("环流冲锋枪"), TEXT("钉阵冲锋枪")},
		{TEXT("远标步枪"), TEXT("穿梁步枪"), TEXT("校准步枪")}
	};

	const TCHAR* const WeaponRules[][3] = {
		{TEXT("宽弧横扫，最多命中 5 敌。"), TEXT("主斩 80%，0.25 秒后原地回斩 35%。间隔延长 15%，两段合计一次横扫。"), TEXT("首次击中每名重敌时失衡提高 50%，伤害降低 10%。")},
		{TEXT("持续贴身单体刺击。"), TEXT("闪避后 1.5 秒内首刺前探 0.25 米，伤害提高 30%。"), TEXT("同一目标六连刺，令物理直击伤害提高 12%，持续 3 秒。基础伤害降低 10%。")},
		{TEXT("快速转向，适合追击。"), TEXT("命中时横向移动可多踏 0.3 米。伤害降低 10%。"), TEXT("每第三次有效斩击半角扩大 15°。伤害提高 15%，间隔延长 20%。")},
		{TEXT("精确点射，爆头造成双倍伤害。"), TEXT("同一弹匣三次爆头后，下一发躯干伤害提高 40%。弹匣减至 7 发。"), TEXT("完成主动换弹后首发击退轻敌 0.6 米。伤害降低 10%。")},
		{TEXT("近距压制，移动时散布加大。"), TEXT("移动射击散布降低 20%。站定伤害降低 10%。"), TEXT("连续射击 0.8 秒后失衡提高 40%。射击中移速降低 10%，松开停止。")},
		{TEXT("远距离集中火力，适合瞄准头部。"), TEXT("额外穿透一敌，后续伤害保留 65%。弹匣减至 12 发，墙体阻挡。"), TEXT("停步 0.35 秒后首发伤害提高 35%。移动重新准备，射击间隔延长 10%。")}
	};

	FWeaponSpec FormSpec(int32 Family, int32 Variant)
	{
		FWeaponSpec W = Weapons[Family];
		if (Family == 0 && Variant == 1) W.Interval *= 1.15f;
		if ((Family == 0 && Variant == 2) || (Family == 1 && Variant == 2) ||
			(Family == 2 && Variant == 1) || (Family == 3 && Variant == 2)) W.Damage *= .9f;
		if (Family == 2 && Variant == 2) { W.Damage *= 1.15f; W.Interval *= 1.2f; }
		if (Family == 3 && Variant == 1) W.Capacity = 7;
		if (Family == 5 && Variant == 1) W.Capacity = 12;
		if (Family == 5 && Variant == 2) W.Interval *= 1.1f;
		return W;
	}

	float FormInterval(int32 Family, float BaseInterval, float Frequency, bool bBurstActive)
	{
		const float Limit = Family == 1 ? .075f : Family == 4 ? .080f : Weapons[Family].Interval * .70f;
		return FMath::Max(Limit, BaseInterval * (Family >= 3 && bBurstActive ? .8f : 1.f) / Frequency);
	}

	float FormDamage(int32 Family, int32 Variant, float Base, bool bStationary, float Bonus)
	{
		const float Scale = Family == 4 && Variant == 1 && bStationary ? .9f : 1.f;
		return Base * Scale * (1.f + FMath::Min(.6f, Bonus));
	}

	int32 InheritMagazine(int32 Remaining, int32 Before, int32 After)
	{
		return Before > 0 ? FMath::Clamp(Remaining * After / Before, 0, After) : After;
	}
}

const TCHAR* ARoguelitePlayerCharacter::GetWeaponName() const
{
	return WeaponForms[WeaponIndex][Combat.Variants[WeaponIndex]];
}

FString ARoguelitePlayerCharacter::WeaponLabel(int32 Family, int32 Variant)
{
	if (Family < 0 || Family >= 6 || Variant < 0 || Variant > 2) return TEXT("空武器槽");
	return WeaponForms[Family][Variant];
}

FString ARoguelitePlayerCharacter::WeaponDescription(int32 Family, int32 Variant)
{
	if (Family < 0 || Family >= 6 || Variant < 0 || Variant > 2) return TEXT("尚未获得此家族武器。");
	const FWeaponSpec W = FormSpec(Family, Variant);
	const FString Handling = Family < 3 ? FString::Printf(TEXT("刃长 %.2f 米   ·   挥击角度 %.0f°"), W.Range / 100.f, 2.f * W.HalfAngle)
		: FString::Printf(TEXT("%d 发   ·   换弹 %.2f 秒   ·   射程 %.1f 米"), W.Capacity, W.Reload, W.Range / 100.f);
	return FString::Printf(TEXT("%s   ·   伤害 %.1f   ·   间隔 %.3f 秒\n%s\n%s"),
		Family == 1 || Family >= 4 ? TEXT("按住") : TEXT("点按"), W.Damage, W.Interval, *Handling, WeaponRules[Family][Variant]);
}

FString ARoguelitePlayerCharacter::GetWeaponComparison(int32 Family, int32 Variant) const
{
	if (Family < 0 || Family >= 6 || Variant < 0 || Variant > 2) return TEXT("无可用形态。");
	const int32 Old = GetWeaponVariant(Family);
	const FWeaponSpec W = FormSpec(Family, Variant);
	const FRogueEquipment Stats{Combat.Board, Combat.Relic};
	const auto Strength = [&](int32 Form)
	{
		return FormDamage(Family, Form, FormSpec(Family, Form).Damage, true, Stats.DamageBonus(Shield >= MaxShield));
	};
	const auto Period = [&](int32 Form)
	{
		return FormInterval(Family, FormSpec(Family, Form).Interval, Stats.AttackRate(), false);
	};
	FString Result = FString::Printf(TEXT("%s    %s\n%s\n"), WeaponForms[Family][Variant],
		Family == 1 || Family >= 4 ? TEXT("按住攻击") : TEXT("点按攻击"), WeaponRules[Family][Variant]);
	if (Old >= 0 && Old != Variant)
	{
		Result += FString::Printf(TEXT("\n替换%s\n站定直击 %.2f → %.2f\n攻击间隔 %.3f → %.3f 秒"),
			WeaponForms[Family][Old], Strength(Old), Strength(Variant), Period(Old), Period(Variant));
	}
	else Result += FString::Printf(TEXT("\n站定直击 %.2f    间隔 %.3f 秒"), Strength(Variant), Period(Variant));
	if (Family >= 3)
	{
		const int32 Previous = Old >= 0 ? FormSpec(Family, Old).Capacity : 0;
		const int32 Rounds = WeaponIndex == Family ? MagazineAmmo : StoredMagazines[Family];
		Result += FString::Printf(TEXT("\n换入 %d / %d 发    换弹 %.2f 秒\n衰减 %.1f 米起    射程 %.1f 米"),
			InheritMagazine(Rounds, Previous, W.Capacity), W.Capacity, W.Reload,
			W.FalloffStart * Stats.RangeScale(Family) / 100.f, W.Range * Stats.RangeScale(Family) / 100.f);
	}
	else Result += FString::Printf(TEXT("\n有效距离 %.2f 米"), W.Range * Stats.RangeScale(Family) / 100.f);
	if (const auto* Row = FindRouteRow(Route, Advance))
		Result += Row->WeaponMask & (1 << Family) ? TEXT("\n此家族可触发当前路线。") : TEXT("\n需换回配套家族才能触发路线。");
	if (GetCircuitRank(10)) Result += Family == 1 ? TEXT("\n蓄势需用长刃同时命中两敌。") :
		Family < 3 ? TEXT("\n同挥命中两敌可激活蓄势。") : TEXT("\n手瞄爆头可激活蓄势。");
	return Result;
}

FString ARoguelitePlayerCharacter::EquipmentChanges(const FRogueEquipment& Next) const
{
	const FRogueEquipment Before{Combat.Board, Combat.Relic};
	FString Lines;
	const auto DamageAt = [&](const FRogueEquipment& Gear)
	{
		return FormDamage(WeaponIndex, Combat.Variants[WeaponIndex], BaseDamage, true, Gear.DamageBonus(Shield >= MaxShield));
	};
	if (DamageAt(Before) != DamageAt(Next))
		Lines += FString::Printf(TEXT("\n站定直击 %.2f → %.2f"), DamageAt(Before), DamageAt(Next));
	if (Before.AttackRate() != Next.AttackRate())
		Lines += FString::Printf(TEXT("\n间隔 %.3f → %.3f 秒"),
			FormInterval(WeaponIndex, AttackInterval, Before.AttackRate(), false),
			FormInterval(WeaponIndex, AttackInterval, Next.AttackRate(), false));
	if (Before.MaxStamina() != Next.MaxStamina())
	{
		const float Expected = FMath::Min(Next.MaxStamina(), Stamina + FMath::Max(0.f, Next.MaxStamina() - MaxStamina));
		Lines += FString::Printf(TEXT("\n体力 %.0f/%.0f → %.0f/%.0f"), Stamina, MaxStamina, Expected, Next.MaxStamina());
	}
	if (Before.StaminaRate() != Next.StaminaRate())
		Lines += FString::Printf(TEXT("\n每秒回体 %.0f → %.0f"), Before.StaminaRate(), Next.StaminaRate());
	if (Before.ShieldDelay() != Next.ShieldDelay())
		Lines += FString::Printf(TEXT("\n回盾等待 %.1f → %.1f 秒"), Before.ShieldDelay(), Next.ShieldDelay());
	if (Before.SpeedBonus() != Next.SpeedBonus())
		Lines += FString::Printf(TEXT("\n常驻移速 %+.0f%% → %+.0f%%"), Before.SpeedBonus() * 100.f, Next.SpeedBonus() * 100.f);
	if (Before.PickupRange() != Next.PickupRange())
		Lines += FString::Printf(TEXT("\n拾取范围 %.1f → %.1f 米"), Before.PickupRange() / 100.f, Next.PickupRange() / 100.f);
	if (Before.RangeScale(WeaponIndex) != Next.RangeScale(WeaponIndex))
		Lines += FString::Printf(TEXT("\n%s %.2f → %.2f 米"), WeaponIndex < 3 ? TEXT("刃长") : TEXT("射程"),
			WeaponRange * Before.RangeScale(WeaponIndex) / 100.f, WeaponRange * Next.RangeScale(WeaponIndex) / 100.f);
	if (Before.SkillDelay() != Next.SkillDelay())
		Lines += FString::Printf(TEXT("\n技能冷却 %.0f → %.0f 秒"), GetSkillCooldownDuration(),
			GetSkillCooldownDuration() - Before.SkillDelay() + Next.SkillDelay());
	if (Before.BurstCost() != Next.BurstCost())
		Lines += FString::Printf(TEXT("\n爆发需求 %d → %d"), Before.BurstCost(), Next.BurstCost());
	return Lines;
}

FString ARoguelitePlayerCharacter::GetRelicComparison(int32 Id) const
{
	if (Id < 0 || Id >= 12) return RelicDescription(-1);
	FString Result = RelicDescription(Id);
	if (Id == Combat.Relic) return Result + TEXT("\n\n正在佩戴。");
	if (Combat.Relic >= 0) Result += TEXT("\n\n换下 ") + RelicLabel(Combat.Relic) + TEXT("，原效果停止。");
	Result += EquipmentChanges(FRogueEquipment{Combat.Board, Id});
	if (Id == 4 && Shield < MaxShield) Result += TEXT("\n当前护盾未满，回满后生效。");
	if (Id == 6 && WeaponIndex < 3 && WeaponIndex != 1) Result += TEXT("\n需换上小刀完成六连刺。");
	if (Id == 11 && Combat.Board.bCombined) Result += TEXT("\n本局已组合，无法再获组合返金。");
	return Result;
}

FString ARoguelitePlayerCharacter::GetCircuitComparison(int32 Id, int32 Rank, int32 ReplaceSlot) const
{
	FString Result = CircuitDescription(Id, Rank);
	FRogueCircuitBoard Proposed = Combat.Board;
	if (!Proposed.Fit(Id, Rank, ReplaceSlot))
	{
		if (Id >= 0 && Id < 18 && !GetCircuitRank(Id) && Combat.Board.Find(-1) == -1)
			Result += TEXT("\n\n三槽已满，下一步选择要移除的回路。");
		return Result;
	}
	const int32 Old = GetCircuitId(Proposed.Find(Id));
	if (Old >= 0)
	{
		Result += Old == Id ? TEXT("\n\n升阶前    ") : TEXT("\n\n换下    ");
		Result += CircuitLabel(Old, GetCircuitRank(Old));
		if (Old >= 18) Result += TEXT("\n已用掉组合机会，移除后无法再合成。");
	}
	Result += EquipmentChanges(FRogueEquipment{Proposed, Combat.Relic});
	const FString Order = Proposed.DescribeOrder();
	if (Order != GetInfusionOrder()) Result += Order.IsEmpty() ? TEXT("\n失去全部元素赋能。") : TEXT("\n新顺序    ") + Order;
	if ((Proposed.Rank(1) || Proposed.Rank(2)) && !Proposed.Rank(0)) Result += TEXT("\n灰火、热刃需要余烬锋点燃目标。");
	if (Proposed.Rank(6) && !Proposed.Rank(4)) Result += TEXT("\n稳流需要凝露浸润目标。");
	if ((Id == 3 || Id == 10) && Combat.Skill == 1) Result += TEXT("\n需在驿站换成有直接伤害的技能。");
	if (Id == 10 && WeaponIndex == 1) Result += TEXT("\n蓄势需换用长刃，同时命中两敌。");
	if (Id == 11 && (UnlockedWeapons & (UnlockedWeapons - 1)) == 0) Result += TEXT("\n获得第二个武器家族后可触发。");
	return Result;
}
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKnifeRoleTest, "Roguelite.Weapons.KnifeAndGreatsword",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FKnifeRoleTest::RunTest(const FString&)
{
	const FWeaponSpec& Knife = Weapons[1];
	const FWeaponSpec& Sword = Weapons[0];
	TestTrue(TEXT("A full 16-HP mite survives a shadow thrust at the direct damage cap"),
		FormDamage(1, 1, Knife.Damage, true, .6f) * 1.3f < 16.f);
	TestTrue(TEXT("Starting greatsword can kill a full 24-HP scout on contact"), Sword.Damage >= 24.f);
	TestTrue(TEXT("Knife commits at least seven attacks per greatsword interval"), Sword.Interval / Knife.Interval >= 7.f);
	TestTrue(TEXT("A 90-HP shield bearer favors sustained knife contact from the rear"),
		(FMath::CeilToInt(90.f/Knife.Damage)-1)*Knife.Interval < (FMath::CeilToInt(90.f/Sword.Damage)-1)*Sword.Interval);
	TestTrue(TEXT("Crowd control stays with the longer, wider blade"), Sword.Range > Knife.Range && Sword.HalfAngle > 2.f * Knife.HalfAngle);
	return true;
}
#endif
float ARoguelitePlayerCharacter::CombatTime() const
{
	return GetWorld() ? float(GetWorld()->GetTimeSeconds()) : 0.f;
}

float ARoguelitePlayerCharacter::GetWeaponDamage() const
{
	return DirectDamage(nullptr);
}

float ARoguelitePlayerCharacter::DirectDamage(ARogueliteEnemy* Target) const
{
	const float Now = CombatTime();
	float Bonus = FRogueEquipment{Combat.Board, Combat.Relic}.DamageBonus(Shield >= MaxShield);
	if (Combat.Relic == 8 && Target && Target->GetHealth() < .3f * Target->GetMaxHealth()) Bonus += .15f;
	if (Role == ERogueliteRole::Swordfighter && IsBurstActive()) Bonus += .2f;
	if (Target)
	{
		if (Combat.PhaseUntil > Now) Bonus += CircuitValue(11, .12f, .18f);
		if (const auto* Effects = Combat.Targets.Find(Target))
		{
			if (Effects->BurnTicks) Bonus += CircuitValue(2, .08f, .12f);
			if (Effects->BreachUntil > Now) Bonus += .12f;
		}
	}
	return FormDamage(WeaponIndex, Combat.Variants[WeaponIndex], BaseDamage, GetVelocity().SizeSquared2D() < 25, Bonus);
}

float ARoguelitePlayerCharacter::GetAttackIntervalSeconds() const
{
	return FormInterval(WeaponIndex, AttackInterval, AttackRateMultiplier, IsBurstActive());
}

float ARoguelitePlayerCharacter::GetAttackCooldownRemaining() const
{
	return FMath::Max(0.f, FMath::Max(Combat.AttackReadyAt, Combat.SwitchReadyAt) - CombatTime());
}

FString ARoguelitePlayerCharacter::GetWeaponReadout() const
{
	const bool IsGun = WeaponIndex >= 3;
	const float Interval = GetAttackIntervalSeconds();
	const FWeaponSpec& Spec = Weapons[WeaponIndex];
	const float Damage = GetWeaponDamage();
	const float Reach = WeaponRange * AttackRangeMultiplier;
	FString Card = FString::Printf(TEXT("%s　%s %.2f\n每秒 %.1f %s　出手间隔 %.3f 秒"),
		GetWeaponName(), IsGun ? TEXT("近距躯干") : TEXT("基础直击"), Damage, 1.f / Interval,
		IsGun ? TEXT("发") : TEXT("击"), Interval);
	if (IsGun)
	{
		Card += FString::Printf(TEXT("\n弹匣 %d / %d　换弹 %.2f 秒\n头部双倍　%.1f 米起衰减\n最远 %.1f 米　躯干 %.2f"),
			MagazineAmmo, MagazineCapacity, MagazineReloadTime, Spec.FalloffStart * AttackRangeMultiplier * .01f,
			Reach * .01f, GunDamageAtDistance(Reach));
	}
	else if (WeaponIndex == 1) Card += FString::Printf(TEXT("\n前刺 %.2f 米　单体"), Reach * .01f);
	else
	{
		const bool bWide = IsForm(2, 2) && Combat.KatanaHits % 3 == 2;
		Card += FString::Printf(TEXT("\n挥砍 %.2f 米　下一斩 %.0f°"), Reach * .01f, 2.f * (Spec.HalfAngle + (bWide ? 15.f : 0.f)));
		if (IsForm(0, 1)) Card += FString::Printf(TEXT("\n主斩 %.2f　回斩 %.2f"), Damage * .8f, Damage * .35f);
	}
	Card += FString::Printf(TEXT("\n单次命中失衡 %.1f\n"), GetWeaponStagger());
	Card += WeaponRules[WeaponIndex][Combat.Variants[WeaponIndex]];
	if (bChestMastery)
		Card += IsGun ? TEXT("\n精通 · 每第五发命中后弹射 50% 伤害") :
			WeaponIndex == 1 ? TEXT("\n精通 · 对同一目标六连刺回 6 体力") : TEXT("\n精通 · 每三次有效长刃攻击追加 65% 剑气");
	return Card + TEXT("\n") + GetRouteReadout();
}

float ARoguelitePlayerCharacter::GunDamageAtDistance(float Distance) const
{
	const FWeaponSpec& W = Weapons[WeaponIndex];
	const float Fraction = FMath::GetRangePct(W.FalloffStart * AttackRangeMultiplier, W.Range * AttackRangeMultiplier, Distance);
	return GetWeaponDamage() * FMath::Lerp(1.f, W.MinimumDamageScale, FMath::Clamp(Fraction, 0.f, 1.f));
}
FVector ARoguelitePlayerCharacter::GetBladeGripRest() const
{
	if (WeaponIndex == 1) return FVector(16, 34, 2);
	// Keep the cross-body katana grip in front of the breastplate both at
	// rest and on the first frame of its horizontal draw.
	if (WeaponIndex == 2) return FVector(35, -11, -10);
	return FVector(20, 28, 0);
}
void ARoguelitePlayerCharacter::ApplyLoadoutParameters()
{
	const FWeaponSpec W = FormSpec(WeaponIndex, Combat.Variants[WeaponIndex]);
	BaseDamage = W.Damage;
	AttackInterval = W.Interval;
	WeaponRange = W.Range;
	SwingHalfAngle = W.HalfAngle;
	ActiveStart = W.Windup;
	ActiveEnd = W.ActiveEnd;
	MagazineCapacity = W.Capacity;
	MagazineReloadTime = W.Reload;
	RefreshEquipment();
}

void ARoguelitePlayerCharacter::ConfigureStartingLoadout(int32 Family, int32 Variant, int32 Skill, bool bUnlockedBurst, int32 Outfit)
{
	if (Family < 0 || Family >= 6 || (Family < 3) != (Role == ERogueliteRole::Swordfighter)) return;
	// A workshop can replace the loadout without changing the profession.
	// Restore first so the borrowed weapon and its snapshot cannot survive.
	EndVariantTrial();
	Combat.Skill = FMath::Clamp(Skill, 0, 1);
	Combat.Outfit = FMath::Max(0, Outfit);
	Combat.bBurstUnlocked = bUnlockedBurst;
	Combat.Variants[Family] = FMath::Clamp(Variant, 0, 2);
	UnlockedWeapons = 0;
	EquipWeapon(Family);
}

void ARoguelitePlayerCharacter::EquipWeapon(int32 NewIndex)
{
	if (NewIndex < 0 || NewIndex >= UE_ARRAY_COUNT(Weapons) || (NewIndex < 3) != (Role == ERogueliteRole::Swordfighter)) return;
	const bool bSwap = bRunActive && NewIndex != WeaponIndex && IsWeaponUnlocked(WeaponIndex) && CombatTime() >= Combat.SwitchReadyAt;
	CancelReload();
	ClearRouteActions();
	ResetSwordPose();
	if (IsWeaponUnlocked(WeaponIndex)) StoredMagazines[WeaponIndex] = MagazineAmmo;
	const bool bOwned = IsWeaponUnlocked(NewIndex);
	UnlockedWeapons |= (1 << NewIndex);
	WeaponIndex = NewIndex;
	Combat.TrainingTarget.Reset();
	Combat.TrainingContacts.Reset();
	Combat.TrainingDamage = Combat.TrainingStagger = Combat.TrainingPrimaryDamage = 0;
	Combat.TrainingVisibleUntil = -1;
	Combat.TrainingHits = Combat.TrainingSpread = Combat.PracticeReactions = 0;
	KnifeChainTarget.Reset();
	KnifeChainHits = 0;
	Combat.BreachTarget.Reset();
	Combat.BreachHits = 0;
	Combat.QueuedSlot = -1;
	if (IsForm(5, 2) && Combat.CalibrationAt == -1.f) Combat.CalibrationAt = CombatTime() + .35f;
	ApplyLoadoutParameters();
	MagazineAmmo = bOwned ? FMath::Clamp(StoredMagazines[WeaponIndex], 0, MagazineCapacity) : MagazineCapacity;
	LastFireTime = -100;
	EndTrigger();
	UpdateRoleVisuals();
	if (bSwap) RogueExpedition::Sound(this, TEXT("Swap"), GetActorLocation());
}

void ARoguelitePlayerCharacter::SelectWeaponSlot(int32 Slot)
{
	if (!bRunActive || !CanAcceptGameplayInput() || Slot < 0 || Slot > 2 || Combat.SkillLockUntil > CombatTime() ||
		Combat.bBurstPrimed || !TrialBackup.IsEmpty()) return;
	const int32 Index = (Role == ERogueliteRole::Gunner ? 3 : 0) + Slot;
	if (Index == WeaponIndex) return;
	if (!IsWeaponUnlocked(Index)) { SetCombatFeedback(TEXT("此家族尚未获得")); return; }
	if (bSwordSwinging)
	{
		Combat.QueuedSlot = Slot;
		EndTrigger();
		return;
	}
	EquipWeapon(Index);
	const float Now = CombatTime();
	Combat.SwitchReadyAt = Now + .15f;
	if (GetCircuitRank(11) && Now >= Combat.PhaseAt) Combat.PhaseUntil = Now + 2.f;
	SetStatusMessage(FString::Printf(TEXT("已装备 · %s"), GetWeaponName()));
}

void ARoguelitePlayerCharacter::CycleWeapon()
{
	const int32 First = Role == ERogueliteRole::Gunner ? 3 : 0;
	for (int32 Offset = 1; Offset < 3; ++Offset)
	{
		const int32 Slot = (WeaponIndex - First + Offset) % 3;
		if (!IsWeaponUnlocked(First + Slot)) continue;
		SelectWeaponSlot(Slot);
		return;
	}
}

bool ARoguelitePlayerCharacter::CanOfferVariant(int32 Family, int32 Variant) const
{
	return Family >= 0 && Family < 6 && (Family < 3) == (Role == ERogueliteRole::Swordfighter) &&
		Variant > 0 && Variant <= 2 && GetWeaponVariant(Family) != Variant && RogueExpedition::HasVariant(this, Family, Variant);
}

bool ARoguelitePlayerCharacter::GrantVariant(int32 Family, int32 Variant, int32 Price)
{
	if (bDead || Family < 0 || Family >= 6 || (Family < 3) != (Role == ERogueliteRole::Swordfighter) ||
		Variant < 0 || Variant > 2 || GetWeaponVariant(Family) == Variant || Price < 0 || !TrialBackup.IsEmpty()) return false;
	if (Price && !SpendGold(Price)) return false;
	const int32 PreviousCapacity = FormSpec(Family, Combat.Variants[Family]).Capacity;
	const int32 NewCapacity = FormSpec(Family, Variant).Capacity;
	const int32 Remaining = Family == WeaponIndex ? MagazineAmmo : StoredMagazines[Family];
	const int32 Ammo = InheritMagazine(Remaining, IsWeaponUnlocked(Family) ? PreviousCapacity : 0, NewCapacity);
	if (Family == 3)
	{
		Combat.bPistolEcho = Combat.bPistolRepel = false;
		Combat.PistolHeads = PracticePistolHeads = 0;
		bPracticePistolEcho = false;
	}
	if (Family == 2) Combat.KatanaHits = 0;
	if (Family == 5)
	{
		Combat.CalibrationAt = -1;
		Combat.bCalibratedShot = false;
	}
	Combat.Variants[Family] = Variant;
	if (WeaponIndex == Family) MagazineAmmo = Ammo;
	StoredMagazines[Family] = Ammo;
	UnlockedWeapons |= 1 << Family;
	if (WeaponIndex == Family && bRunActive && CombatTime() >= Combat.SwitchReadyAt)
		RogueExpedition::Sound(this, TEXT("Swap"), GetActorLocation());
	EquipWeapon(Family);
	Combat.SwitchReadyAt = CombatTime() + .15f;
	++RewardRevision;
	SetStatusMessage(FString::Printf(TEXT("已装备 · %s"), GetWeaponName()));
	return true;
}
void ARoguelitePlayerCharacter::UpdateRoleVisuals()
{
	const FWeaponSpec& W = Weapons[WeaponIndex];
	WeaponMesh->AttachToComponent(SwordPivot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
	const FString Path = FString::Printf(TEXT("/Game/Roguelite/V3/SM_%s.SM_%s"), W.Mesh, W.Mesh);
	if (UStaticMesh* Model = LoadObject<UStaticMesh>(nullptr, *Path)) WeaponMesh->SetStaticMesh(Model);
	else UE_LOG(LogTemp, Error, TEXT("Missing equipped weapon asset %s"), *Path);
	const bool bMelee = WeaponIndex < 3;
	// Present the short blade outside the right elbow and the katana
	// diagonally to the left. Keep the grip and active sweep independent.
	const FRotator Rest = WeaponIndex == 1 ? FRotator(-62, 112, -40) : WeaponIndex == 2 ? FRotator(-58, -88, -14) : FRotator(-25, 64, 14);
	SwordRestTransform = FTransform(bMelee ? Rest : FRotator::ZeroRotator);
	WeaponMesh->SetRelativeTransform(SwordRestTransform);
	SwordPivot->SetRelativeLocation(bMelee ? GetBladeGripRest() : FVector(22, 20, 18));
	SwordPivot->SetRelativeRotation(FRotator::ZeroRotator);
	Muzzle->SetRelativeLocation(FVector(W.MuzzleForward, 0, W.MuzzleHeight));
	TintFighterVisuals();
}
void ARoguelitePlayerCharacter::UnlockOffhand(int32 Index)
{
	if (IsWeaponUnlocked(Index)) return;
	UnlockedWeapons |= 1 << Index;
	StoredMagazines[Index] = Weapons[Index].Capacity;
}

void ARoguelitePlayerCharacter::CancelReload()
{
	if (IsReloading())
	{
		if (Combat.bRoomActive) ++Combat.Weapons[WeaponIndex].Interrupted;
		if (IsEnhancedReload() && bRunActive && !bDead) SetCombatFeedback(TEXT("精准 · 快装中断"), .8f);
		const float Now = CombatTime();
		if (bRunActive && !bDead && Now - Combat.InterruptedReload > .18f)
			RogueExpedition::Sound(this, TEXT("ReloadCancel"), GetActorLocation());
		Combat.InterruptedReload = Now;
	}
	ReloadRemaining = 0;
	Combat.bManualReload = bEnhancedReload = false;
}
void ARoguelitePlayerCharacter::ApplyChestReward(int32 Tier)
{
	if (Tier < 0 || Tier > 2 || PendingChest.IsValid()) return;
	CommitOffer(QuoteChest(Tier, UpgradeRandom.GetInitialSeed(), 1, RewardRevision, false), 0, Tier);
}

bool ARoguelitePlayerCharacter::CanStartReload() const
{
	return bRunActive && CanAcceptGameplayInput() && MagazineCapacity > 0 && MagazineAmmo < MagazineCapacity &&
		!IsReloading() && !IsDashing() && !Combat.bBurstPrimed && Combat.SkillLockUntil <= CombatTime();
}

float ARoguelitePlayerCharacter::PrecisionWindowSeconds() const
{
	if (Route != ERogueRoute::Precision || ReadyUntil < 0 || !ActiveRoute()) return 0.f;
	return FMath::Max(0.f, ReadyUntil - CombatTime());
}

float ARoguelitePlayerCharacter::GetPrecisionReadySeconds() const
{
	const float Seconds = PrecisionWindowSeconds();
	return Seconds > 0.f && CanStartReload() ? Seconds : 0.f;
}

void ARoguelitePlayerCharacter::ReloadWeapon(bool bManual)
{
	if (CanStartReload()) BeginReload(bManual);
}

void ARoguelitePlayerCharacter::BeginReload(bool bManual)
{
	bEnhancedReload = bManual && PrecisionWindowSeconds() > 0.f;
	ReloadRemaining = MagazineReloadTime * (bEnhancedReload ? ActiveRoute()->ReloadScale : 1.f);
	Combat.ReloadLength = ReloadRemaining;
	Combat.bManualReload = bManual;
	Combat.FiringSince = -1;
	if (!bManual && MagazineAmmo == 0) RogueExpedition::Sound(this, TEXT("Empty"), GetActorLocation());
	RogueExpedition::Sound(this, TEXT("Reload"), GetActorLocation());
	if (bEnhancedReload) ReadyUntil = -1;
	NearShotTimes.Reset();
	Combat.CloseHits.Reset();
	++ReloadCount;
	if (Combat.bRoomActive) ++Combat.Weapons[WeaponIndex].Reloads;
	UE_LOG(LogTemp, Display, TEXT("ROUTE_RELOAD manual=%d enhanced=%d seconds=%.3f"), bManual, bEnhancedReload, ReloadRemaining);
}
void ARoguelitePlayerCharacter::TickShield(float DeltaSeconds, double GameSeconds)
{
	int32 Ticks = 0;
	if (RogueV8::UseReferenceStats())
	{
		if (Shield >= MaxShield)
		{
			NextShieldPointAt = -1;
			Combat.bPendingFirstShield = false;
			return;
		}
		if (NextShieldPointAt < 0)
		{
			NextShieldPointAt = GameSeconds + ShieldDelay();
			Combat.bPendingFirstShield = true;
		}
		if (GameSeconds < NextShieldPointAt) return;
		Ticks = 1 + FMath::FloorToInt(GameSeconds - NextShieldPointAt);
		NextShieldPointAt += Ticks;
		if (Combat.bPendingFirstShield && ShieldPerSecond > 0 && bRunActive)
			RogueExpedition::Sound(this, TEXT("GuardRestore"), GetActorLocation());
		Combat.bPendingFirstShield = Combat.bEarlyShield = false;
	}
	else
	{
		ShieldRegenElapsed += DeltaSeconds;
		Ticks = FMath::FloorToInt(ShieldRegenElapsed);
		ShieldRegenElapsed -= Ticks;
	}
	if (Ticks > 0)
	{
		const float Before = Shield;
		Shield = FMath::Min(MaxShield, Shield + Ticks * ShieldPerSecond);
		PassiveShieldRestored += Shield - Before;
	}
}

void ARoguelitePlayerCharacter::TickResources(float DeltaSeconds)
{
	if (GetWorld()->IsPaused()) return;
	TickAbilities(DeltaSeconds);
	TickElements();
	TickShield(DeltaSeconds, GetWorld()->GetTimeSeconds());
	Stamina = FMath::Min(MaxStamina, Stamina + DeltaSeconds * StaminaPerSecond);
	if (IsReloading())
	{
		if (Combat.bRoomActive) Combat.Weapons[WeaponIndex].ReloadSeconds += FMath::Min(ReloadRemaining, DeltaSeconds);
		ReloadRemaining = FMath::Max(0.f, ReloadRemaining - DeltaSeconds);
		if (!IsReloading())
		{
			MagazineAmmo = MagazineCapacity;
			if (WeaponIndex == 3)
			{
				Combat.PistolHeads = PracticePistolHeads = 0;
				Combat.bPistolEcho = bPracticePistolEcho = false;
				Combat.bPistolRepel = Combat.bManualReload && IsForm(3, 2);
			}
			if (Combat.bManualReload)
			{
				TriggerRotor();
				if (bEnhancedReload)
				{
					SetCombatFeedback(TEXT("精准 · 快装完成"), .8f);
					RecordRouteUse();
					CreditCombatTrial(3);
				}
			}
			Combat.bManualReload = false;
			RogueExpedition::Sound(this, TEXT("ReloadDone"), GetActorLocation());
			const auto* Row = ActiveRoute();
			const float Now = GetWorld()->GetTimeSeconds();
			if (bEnhancedReload && Row && Row->Shield > 0 && Now >= RouteCooldownUntil && Shield < MaxShield)
			{
				const float Before = Shield;
				Shield = FMath::Min(MaxShield, Shield + Row->Shield);
				RouteShieldRestored += Shield - Before;
				RouteCooldownUntil = Now + Row->Cooldown;
			}
			RogueJourney::Complete(this, ERogueLesson::Reload);
			bEnhancedReload = false;
		}
	}
	const float TargetFOV = bManualAiming && Role == ERogueliteRole::Gunner ? 67.f : 90.f;
	FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaSeconds, 13));
}

bool ARoguelitePlayerCharacter::TryDeflectProjectile(const FVector& Start, const FVector& End, float Radius, bool bPractice)
{
	if (Combat.ParryUntil > CombatTime() && FVector::DistSquared(FMath::ClosestPointOnSegment(GetActorLocation(), Start, End), GetActorLocation()) <= FMath::Square(108.f + Radius) && Parry(Start, true, bPractice))
		return true;
	if (!bSwordSwinging || Role != ERogueliteRole::Swordfighter || !bRunActive || bDead) return false;
	const float Phase = GetSwordCyclePhase();
	const float LastPhase = Phase - GetWorld()->GetDeltaSeconds() / SwordCycleDuration;
	if (Phase < ActiveStart || (WeaponIndex == 1 ? LastPhase >= ActiveEnd : Phase > ActiveEnd)) return false;
	if (WeaponIndex == 1)
	{
		const FVector Hilt = WeaponMesh->GetComponentLocation();
		const FVector Tip = Hilt + WeaponMesh->GetUpVector() * (34.f * AttackRangeMultiplier);
		FVector OnBlade, OnProjectile;
		FMath::SegmentDistToSegmentSafe(Hilt, Tip, Start, End, OnBlade, OnProjectile);
		if (FVector::DistSquared(OnBlade, OnProjectile) > FMath::Square(Radius + 12.f)) return false;
		if (!bPractice) RecordDeflection(OnProjectile);
		return true;
	}
	const float Progress = FMath::Clamp((Phase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
	const float LastProgress = FMath::Clamp((LastPhase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
	const float SweepFrom = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, Combat.Strike.bReturn ? 1.f - LastProgress : LastProgress);
	const float SweepTo = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, Combat.Strike.bReturn ? 1.f - Progress : Progress);
	const FVector Hilt = SwordPivot->GetComponentLocation();
	const float BladeLength = (WeaponIndex == 0 ? 125.f : 97.f) * AttackRangeMultiplier;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt(FMath::Abs(SweepTo - SweepFrom) / 6.f));
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Fraction = static_cast<float>(Step) / Steps;
		const float Angle = FMath::Lerp(SweepFrom, SweepTo, Fraction);
		const float Pitch = WeaponIndex == 2 ? FMath::Lerp(28.f, -20.f, FMath::Lerp(LastProgress, Progress, Fraction)) : 0.f;
		const FVector Tip = Hilt + FRotator(Pitch, SwordAttackDirection.Rotation().Yaw + Angle, 0).Vector() * BladeLength;
		FVector OnBlade, OnProjectile;
		FMath::SegmentDistToSegmentSafe(Hilt, Tip, Start, End, OnBlade, OnProjectile);
		if (FVector::DistSquared(OnBlade, OnProjectile) > FMath::Square(Radius + 12.f)) continue;
		if (!bPractice) RecordDeflection(OnProjectile);
		return true;
	}
	return false;
}
