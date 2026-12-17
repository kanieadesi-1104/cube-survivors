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
	const FString Handling = Family < 3 ? FString::Printf(TEXT("刃长 %.2f 米"), W.Range / 100.f)
		: FString::Printf(TEXT("%d 发 · 换弹 %.2f 秒 · 射程 %.1f 米"), W.Capacity, W.Reload, W.Range / 100.f);
	return FString::Printf(TEXT("%s · %.1f 伤害 · %.3f 秒 · %s\n%s"),
		Family == 1 || Family >= 4 ? TEXT("按住") : TEXT("点按"), W.Damage, W.Interval, *Handling, WeaponRules[Family][Variant]);
}
#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FKnifeRoleTest, "Roguelite.Weapons.KnifeAndGreatsword",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FKnifeRoleTest::RunTest(const FString&)
{
	const FWeaponSpec& Knife = Weapons[1];
	const FWeaponSpec& Sword = Weapons[0];
	TestTrue(TEXT("A full 14-HP light enemy survives even the strongest single knife strike"), Knife.Damage * 2 < 14.f);
	TestTrue(TEXT("Starting greatsword can kill a full 18-HP scout on contact"), Sword.Damage >= 18.f);
	TestTrue(TEXT("Knife commits at least seven attacks per greatsword interval"), Sword.Interval / Knife.Interval >= 7.f);
	TestTrue(TEXT("A 68-HP shield bearer favors sustained knife contact"), (FMath::CeilToInt(68.f/Knife.Damage)-1)*Knife.Interval < (FMath::CeilToInt(68.f/Sword.Damage)-1)*Sword.Interval);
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
	float Bonus = CircuitValue(12, .08f, .12f);
	if (Combat.Relic == 1) Bonus -= .05f;
	if (Combat.Relic == 4 && Shield >= MaxShield) Bonus += .08f;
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
	const float FormScale = IsForm(4, 1) && GetVelocity().SizeSquared2D() < 25 ? .9f : 1.f;
	return BaseDamage * FormScale * (1.f + FMath::Min(.6f, Bonus));
}

float ARoguelitePlayerCharacter::GetAttackIntervalSeconds() const
{
	const float Limit = WeaponIndex == 1 ? .075f : WeaponIndex == 4 ? .080f : Weapons[WeaponIndex].Interval * .70f;
	const float Scale = Role == ERogueliteRole::Gunner && IsBurstActive() ? .8f : 1.f;
	return FMath::Max(Limit, AttackInterval * Scale / AttackRateMultiplier);
}

float ARoguelitePlayerCharacter::GetAttackCooldownRemaining() const
{
	return FMath::Max(0.f, FMath::Max(Combat.AttackReadyAt, Combat.SwitchReadyAt) - CombatTime());
}

FString ARoguelitePlayerCharacter::GetWeaponReadout() const
{
	const bool IsGun = WeaponIndex >= 3;
	const float Interval = GetAttackIntervalSeconds();
	FString Card = FString::Printf(TEXT("%s　%s %.2f　每秒 %.1f %s\n%s %.2f 米　出手间隔 %.3f 秒"),
		GetWeaponName(), IsGun ? TEXT("近距躯干") : TEXT("基础直击"), GetWeaponDamage(), 1.f / Interval,
		IsGun ? TEXT("发") : TEXT("击"), IsGun ? TEXT("射程") : TEXT("刃长判定"), WeaponRange * AttackRangeMultiplier / 100.f, Interval);
	if (IsGun) Card += FString::Printf(TEXT("\n弹匣 %d / %d · 换弹 %.2f 秒 · 头部双倍"), MagazineAmmo, MagazineCapacity, MagazineReloadTime);
	Card += TEXT("\n");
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
	if (WeaponIndex == 2) return FVector(3, -20, -14);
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
	CancelReload();
	ClearRouteActions();
	ResetSwordPose();
	if (IsWeaponUnlocked(WeaponIndex)) StoredMagazines[WeaponIndex] = MagazineAmmo;
	const bool bOwned = IsWeaponUnlocked(NewIndex);
	UnlockedWeapons |= (1 << NewIndex);
	WeaponIndex = NewIndex;
	KnifeChainTarget.Reset();
	KnifeChainHits = 0;
	Combat.BreachTarget.Reset();
	Combat.BreachHits = 0;
	Combat.QueuedSlot = -1;
	Combat.StoppedSince = CombatTime();
	Combat.bCalibratedShot = false;
	ApplyLoadoutParameters();
	MagazineAmmo = bOwned ? FMath::Clamp(StoredMagazines[WeaponIndex], 0, MagazineCapacity) : MagazineCapacity;
	LastFireTime = -100;
	EndTrigger();
	UpdateRoleVisuals();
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
	const int32 Ammo = IsWeaponUnlocked(Family) && PreviousCapacity > 0
		? FMath::Clamp(Remaining * NewCapacity / PreviousCapacity, 0, NewCapacity) : NewCapacity;
	if (Family == 3)
	{
		Combat.bPistolEcho = Combat.bPistolRepel = false;
		Combat.PistolHeads = 0;
	}
	if (Family == 2) Combat.KatanaHits = 0;
	Combat.Variants[Family] = Variant;
	if (WeaponIndex == Family) MagazineAmmo = Ammo;
	StoredMagazines[Family] = Ammo;
	UnlockedWeapons |= 1 << Family;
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
	const FRotator Rest = WeaponIndex == 1 ? FRotator(-48, 8, -42) : WeaponIndex == 2 ? FRotator(-72, -14, 6) : FRotator(0, 90, 35);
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
	if (IsReloading()) Combat.InterruptedReload = CombatTime();
	ReloadRemaining = 0;
	Combat.bManualReload = bEnhancedReload = false;
}
void ARoguelitePlayerCharacter::ApplyChestReward(int32 Tier)
{
	if (Tier < 0 || Tier > 2 || PendingChest.IsValid()) return;
	CommitOffer(QuoteChest(Tier, UpgradeRandom.GetInitialSeed(), 1, RewardRevision, false), 0, Tier);
}

void ARoguelitePlayerCharacter::ReloadWeapon(bool bManual)
{
	if (!bRunActive || bDead || !CanAcceptGameplayInput() || MagazineCapacity == 0 || MagazineAmmo >= MagazineCapacity ||
		IsReloading() || IsDashing() || Combat.bBurstPrimed || Combat.SkillLockUntil > CombatTime()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const auto* Row = ActiveRoute();
	bEnhancedReload = bManual && Row && Route == ERogueRoute::Precision && ReadyUntil > Now;
	ReloadRemaining = MagazineReloadTime * (bEnhancedReload ? Row->ReloadScale : 1.f);
	Combat.ReloadLength = ReloadRemaining;
	Combat.bManualReload = bManual;
	Combat.FiringSince = -1;
	RogueExpedition::Sound(this, TEXT("Reload"), GetActorLocation());
	if (bEnhancedReload) ReadyUntil = -1;
	NearShotTimes.Reset();
	Combat.CloseHits.Reset();
	++ReloadCount;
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
		ReloadRemaining = FMath::Max(0.f, ReloadRemaining - DeltaSeconds);
		if (!IsReloading())
		{
			MagazineAmmo = MagazineCapacity;
			if (WeaponIndex == 3)
			{
				Combat.PistolHeads = 0;
				Combat.bPistolEcho = false;
				Combat.bPistolRepel = Combat.bManualReload && IsForm(3, 2);
			}
			if (Combat.bManualReload)
			{
				TriggerRotor();
				if (bEnhancedReload && Combat.bRoomActive) RogueExpedition::Trial(this, 3);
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

bool ARoguelitePlayerCharacter::TryDeflectProjectile(const FVector& Start, const FVector& End, float Radius)
{
	if (Combat.ParryUntil > CombatTime() && FVector::DistSquared(FMath::ClosestPointOnSegment(GetActorLocation(), Start, End), GetActorLocation()) <= FMath::Square(108.f + Radius) && Parry(Start))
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
		RecordDeflection(OnProjectile);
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
		RecordDeflection(OnProjectile);
		
		return true;
	}
	return false;
}
