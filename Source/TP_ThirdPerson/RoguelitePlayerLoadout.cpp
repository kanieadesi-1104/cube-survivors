#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteBalanceV8.h"
#include "RoguelitePresentation.h"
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
}
const TCHAR* ARoguelitePlayerCharacter::GetWeaponName() const { return Weapons[WeaponIndex].Label; }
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
float ARoguelitePlayerCharacter::GetWeaponDamage() const
{
	// A flat per-hit bonus would multiply the value of every whetstone on a fast blade.
	if (WeaponIndex == 1) return BaseDamage * (1.f + FMath::Min(DamageBonus / Weapons[0].Damage, 1.f));
	return BaseDamage + DamageBonus;
}
float ARoguelitePlayerCharacter::GetAttackIntervalSeconds() const
{
	return FMath::Max(WeaponIndex == 1 ? .075f : .045f, AttackInterval / AttackRateMultiplier);
}
FString ARoguelitePlayerCharacter::GetWeaponReadout() const
{
	const bool IsGun = WeaponIndex >= 3;
	const float Interval = GetAttackIntervalSeconds();
	FString Card = FString::Printf(TEXT("%s　%s %.2f　每秒 %.1f %s\n%s %.2f 米　出手间隔 %.3f 秒"),
		GetWeaponName(), IsGun ? TEXT("近距躯干") : TEXT("单击伤害"), GetWeaponDamage(), 1.f / Interval,
		IsGun ? TEXT("发") : TEXT("击"), IsGun ? TEXT("射程") : TEXT("刃长判定"), WeaponRange * AttackRangeMultiplier / 100.f, Interval);
	if (WeaponIndex == 1) Card += bChestMastery ? TEXT("\n单体连刺 · 同一目标六次命中回复 6 体力") : TEXT("\n点按刺一次 · 按住连刺 · 每刺一个目标");
	else if (!IsGun) Card += bChestMastery ? TEXT("\n横扫最多五敌 · 每三击释放剑气") : TEXT("\n点按出刀 · 横扫最多五敌");
	else Card += FString::Printf(TEXT("\n弹匣 %d 发 · 换弹 %.2f 秒 · 手动爆头双倍"), MagazineCapacity, MagazineReloadTime);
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
void ARoguelitePlayerCharacter::EquipWeapon(int32 NewIndex)
{
	if (NewIndex < 0 || NewIndex >= UE_ARRAY_COUNT(Weapons) || (NewIndex < 3) != (Role == ERogueliteRole::Swordfighter)) return;
	ClearRouteActions();
	ResetSwordPose();
	if (IsWeaponUnlocked(WeaponIndex)) StoredMagazines[WeaponIndex] = MagazineAmmo;
	const bool bOwned = IsWeaponUnlocked(NewIndex);
	UnlockedWeapons |= (1 << NewIndex);
	WeaponIndex = NewIndex;
	KnifeChainTarget.Reset();
	KnifeChainHits = 0;
	bCycleAfterThrust = false;
	const FWeaponSpec& W = Weapons[NewIndex];
	BaseDamage = W.Damage;
	AttackInterval = W.Interval;
	WeaponRange = W.Range;
	SwingHalfAngle = W.HalfAngle;
	ActiveStart = W.Windup;
	ActiveEnd = W.ActiveEnd;
	MagazineCapacity = W.Capacity;
	MagazineAmmo = bOwned ? StoredMagazines[WeaponIndex] : MagazineCapacity;
	MagazineReloadTime = W.Reload;
	AttackTimer = AttackInterval;
	ReloadRemaining = 0;
	LastFireTime = -100;
	bTriggerHeld = false;
	UpdateRoleVisuals();
}
void ARoguelitePlayerCharacter::CycleWeapon()
{
	if (!bRunActive || !CanAcceptGameplayInput()) return;
	if (bSwordSwinging)
	{
		if (WeaponIndex == 1) { bCycleAfterThrust = true; bTriggerHeld = false; }
		return;
	}
	const int32 First = Role == ERogueliteRole::Gunner ? 3 : 0;
	for (int32 Offset = 1; Offset < 3; ++Offset)
	{
		const int32 Index = First + (WeaponIndex - First + Offset) % 3;
		if (!IsWeaponUnlocked(Index)) continue;
		EquipWeapon(Index);
		AttackTimer = FMath::Max(0.f, AttackInterval - .22f);
		SetStatusMessage(FString::Printf(TEXT("已装备 · %s"), GetWeaponName()));
		return;
	}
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

FString ARoguelitePlayerCharacter::SupplyLabel(int32 Id, int32 Tier) const
{
	const int32 Strength = Tier + 1;
	const int32 Index = Route == ERogueRoute::Stab ? 1 : WeaponIndex;
	const FWeaponSpec& W = Weapons[Index];
	if (Id == 0)
	{
		const float Add = 1.5f * Strength;
		const float Delta = Index == 1 ? W.Damage * (FMath::Min(1.f, (DamageBonus + Add) / Weapons[0].Damage) - FMath::Min(1.f, DamageBonus / Weapons[0].Damage)) : Add;
		return Delta > UE_KINDA_SMALL_NUMBER ? FString::Printf(TEXT("磨砺 · %s每击 +%.2f"), W.Label, Delta) : FString();
	}
	if (Id == 1)
	{
		const float Limit = Index == 1 ? .075f : .045f;
		const float Old = FMath::Max(Limit, W.Interval / AttackRateMultiplier);
		const float New = FMath::Max(Limit, W.Interval / (AttackRateMultiplier + .07f * Strength));
		return Old - New > UE_SMALL_NUMBER ? FString::Printf(TEXT("迅击 · %s间隔 %.3f → %.3f 秒"), W.Label, Old, New) : FString();
	}
	if (Id == 2) return FString::Printf(TEXT("耐力 · 体力上限 +%d"), Strength * 25);
	if (Id == 3) return FString::Printf(TEXT("呼吸 · 每秒体力回复 +%d"), Strength * 3);
	if (Id == 4) return FString::Printf(TEXT("充能 · 每次自然回盾额外 +%.1f"), Strength * .5f);
	return FString();
}

void ARoguelitePlayerCharacter::ApplySupply(int32 Id, int32 Tier)
{
	const int32 Strength = Tier + 1;
	switch (Id)
	{
	case 0: DamageBonus += Strength * 1.5f; break;
	case 1: AttackRateMultiplier += Strength * .07f; break;
	case 2: MaxStamina += Strength * 25; Stamina = FMath::Min(MaxStamina, Stamina + Strength * 25); break;
	case 3: StaminaPerSecond += Strength * 3; break;
	case 4: ShieldPerSecond += Strength * .5f; break;
	}
}

void ARoguelitePlayerCharacter::ApplyChestReward(int32 Tier)
{
	if (Tier < 0 || Tier > 2 || PendingChest.IsValid()) return;
	CommitOffer(QuoteChest(Tier, UpgradeRandom.GetInitialSeed(), 1, RewardRevision, false), 0, Tier);
}

void ARoguelitePlayerCharacter::ReloadWeapon(bool bManual)
{
	if (!bRunActive || bDead || !CanAcceptGameplayInput() || MagazineCapacity == 0 || MagazineAmmo >= MagazineCapacity || IsReloading()) return;
	const float Now = GetWorld()->GetTimeSeconds();
	const auto* Row = ActiveRoute();
	bEnhancedReload = bManual && Row && Route == ERogueRoute::Precision && ReadyUntil > Now;
	ReloadRemaining = MagazineReloadTime * (bEnhancedReload ? Row->ReloadScale : 1.f);
	if (bEnhancedReload) ReadyUntil = -1;
	NearShotTimes.Reset();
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
			return;
		}
		if (NextShieldPointAt < 0) NextShieldPointAt = GameSeconds + 4.0;
		if (GameSeconds < NextShieldPointAt) return;
		Ticks = 1 + FMath::FloorToInt(GameSeconds - NextShieldPointAt);
		NextShieldPointAt += Ticks;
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
	TickShield(DeltaSeconds, GetWorld()->GetTimeSeconds());
	Stamina = FMath::Min(MaxStamina, Stamina + DeltaSeconds * StaminaPerSecond);
	if (IsReloading())
	{
		ReloadRemaining = FMath::Max(0.f, ReloadRemaining - DeltaSeconds);
		if (!IsReloading())
		{
			MagazineAmmo = MagazineCapacity;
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
		++DeflectedCount;
		return true;
	}
	const float Progress = FMath::Clamp((Phase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
	const float LastProgress = FMath::Clamp((LastPhase - ActiveStart) / (ActiveEnd - ActiveStart), 0.f, 1.f);
	const float SweepFrom = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, LastProgress);
	const float SweepTo = FMath::Lerp(-SwingHalfAngle, SwingHalfAngle, Progress);
	const FVector Hilt = SwordPivot->GetComponentLocation();
	const float BladeLength = (WeaponIndex == 0 ? 125.f : 97.f) * AttackRangeMultiplier;
	const int32 Steps = FMath::Max(1, FMath::CeilToInt((SweepTo - SweepFrom) / 6.f));
	for (int32 Step = 0; Step <= Steps; ++Step)
	{
		const float Fraction = static_cast<float>(Step) / Steps;
		const float Angle = FMath::Lerp(SweepFrom, SweepTo, Fraction);
		const float Pitch = WeaponIndex == 2 ? FMath::Lerp(28.f, -20.f, FMath::Lerp(LastProgress, Progress, Fraction)) : 0.f;
		const FVector Tip = Hilt + FRotator(Pitch, SwordAttackDirection.Rotation().Yaw + Angle, 0).Vector() * BladeLength;
		FVector OnBlade, OnProjectile;
		FMath::SegmentDistToSegmentSafe(Hilt, Tip, Start, End, OnBlade, OnProjectile);
		if (FVector::DistSquared(OnBlade, OnProjectile) > FMath::Square(Radius + 12.f)) continue;
		++DeflectedCount;
		
		return true;
	}
	return false;
}
