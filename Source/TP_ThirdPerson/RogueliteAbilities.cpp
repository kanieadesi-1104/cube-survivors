#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace RogueAbilities
{
    struct FSkill
    {
        const TCHAR* Name;
        const TCHAR* Rule;
        float Cooldown;
    };
    constexpr FSkill Skills[2][2] = {
        {
            {TEXT("破阵步"), TEXT("向前冲出 2 米，前方 120° 斩击造成 20 伤害、30 失衡并推开轻敌。起步无敌 0.15 秒。"), 14.f},
            {TEXT("守锋"), TEXT("前方 120° 架刃 0.65 秒，挡下一次轻击或可斩弹体。成功后 2 秒内下一次武器直击失衡提高 30%。"), 12.f}
        },
        {
            {TEXT("牵制弹"), TEXT("向准星射出弹体，2.5 米内造成 8 伤害和 10 失衡。减速 2 秒，普通 25%、精英 15%、首领 10%。"), 16.f},
            {TEXT("快装滑步"), TEXT("向侧面滑步 1.5 米，当前弹匣补充容量的 30%，向上取整。不会触发主动换弹奖励。"), 18.f}
        }
    };

    const FSkill& Get(ERogueliteRole Role, int32 Id)
    {
        return Skills[Role == ERogueliteRole::Gunner ? 1 : 0][Id == 1 ? 1 : 0];
    }
}

FString ARoguelitePlayerCharacter::SkillLabel(ERogueliteRole InRole, int32 Id)
{
    return RogueAbilities::Get(InRole, Id).Name;
}

FString ARoguelitePlayerCharacter::SkillDescription(ERogueliteRole InRole, int32 Id)
{
    const auto& Info = RogueAbilities::Get(InRole, Id);
    return FString::Printf(TEXT("%s 冷却 %.0f 秒。"), Info.Rule, Info.Cooldown);
}

float ARoguelitePlayerCharacter::GetSkillCooldownDuration() const
{
    return RogueAbilities::Get(Role, Combat.Skill).Cooldown + FRogueEquipment{Combat.Board, Combat.Relic}.SkillDelay();
}

float ARoguelitePlayerCharacter::GetSkillCooldownRemaining() const
{
    return FMath::Max(0.f, Combat.SkillReadyAt - CombatTime());
}

float ARoguelitePlayerCharacter::GetBurstRemaining() const
{
    return FMath::Clamp(Combat.BurstEnd - CombatTime(), 0.f, 4.f);
}

bool ARoguelitePlayerCharacter::IsBurstActive() const
{
    return !Combat.bBurstPrimed && CombatTime() >= Combat.BurstStart && CombatTime() < Combat.BurstEnd;
}

bool ARoguelitePlayerCharacter::CanEquipSkill(int32 Id) const
{
    return (Id == 0 || (Id == 1 && (bChestMastery || RogueExpedition::HasSecondSkill(this, int32(Role))))) &&
        Id != Combat.Skill && !bDead && TrialBackup.IsEmpty();
}

bool ARoguelitePlayerCharacter::EquipSkill(int32 Id)
{
    if (!CanEquipSkill(Id)) return false;
    Combat.Skill = Id;
    Combat.SkillReadyAt = CombatTime() + GetSkillCooldownDuration();
    Combat.SkillLockUntil = Combat.ParryUntil = Combat.CounterUntil = -1;
    Combat.bSkillMoving = Combat.bRoundFlying = false;
    ++RewardRevision;
    SetStatusMessage(FString::Printf(TEXT("%s · 冷却 %.0f 秒"), *SkillLabel(Role, Id), GetSkillCooldownDuration()));
    return true;
}

void ARoguelitePlayerCharacter::SetCombatFeedback(const FString& Text, float Duration)
{
    Combat.Feedback = Text;
    Combat.FeedbackUntil = CombatTime() + Duration;
}

FString ARoguelitePlayerCharacter::GetCombatFeedback() const
{
    if (CombatTime() < Combat.ParryUntil) return TEXT("守锋 · 前方架刃");
    if (Combat.bBurstPrimed) return TEXT("爆发 · 起手");
    // A short follow-up window must not disappear behind a persistent
    // weapon badge. Precision has its own prompt beside the magazine.
    if (Route != ERogueRoute::Precision)
    {
        const FString Window = GetRouteFeedback();
        if (!Window.IsEmpty()) return Window;
    }
    if (Combat.FeedbackUntil > CombatTime()) return Combat.Feedback;
    if (Combat.CounterUntil > CombatTime()) return TEXT("反击 · 下次失衡 +30%");
    if (Combat.bCalibratedShot && IsForm(5, 2)) return TEXT("已校准 · 下一发 +35%");
    if ((Combat.bPistolEcho || bPracticePistolEcho) && IsForm(3, 1)) return TEXT("余响 · 下一发躯干 +40%");
    if (Combat.bPistolRepel && IsForm(3, 2)) return TEXT("护路 · 下一发击退轻敌");
    if (Combat.ShadowUntil > CombatTime() && IsForm(1, 1)) return TEXT("追影 · 首刺加长，伤害 +30%");
    if (IsForm(2, 2) && Combat.KatanaHits % 3 == 2) return TEXT("沉月 · 下一斩 140°");
    if (IsForm(4, 2) && Combat.FiringSince >= 0 && CombatTime() - Combat.FiringSince >= .8f)
        return TEXT("钉阵 · 失衡 +40%");
    if (Combat.PhaseUntil > CombatTime()) return TEXT("换相 · 首击强化");
    if (Combat.FurnaceUntil > CombatTime()) return TEXT("炉息 · 直击追加伤害");
    if (Combat.bClaspReady) return FString::Printf(TEXT("双纹扣 · 闪避耗 %.0f"), GetRouteDashCost());
    return {};
}

void ARoguelitePlayerCharacter::UseSkill()
{
    if (CanAcceptGameplayInput()) ActivateSkill();
}

void ARoguelitePlayerCharacter::ActivateSkill()
{
    if (!bRunActive || bDead || bSwordSwinging || Combat.bBurstPrimed || IsDashing() ||
        GetWorld()->IsPaused() || Combat.SkillLockUntil > CombatTime()) return;
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (Mode && !Mode->CanPlayerAttack()) return;
    if (GetSkillCooldownRemaining() > 0)
    {
        SetCombatFeedback(FString::Printf(TEXT("%s · 还需 %.1f 秒"), *SkillLabel(Role, Combat.Skill), GetSkillCooldownRemaining()), .7f);
        return;
    }
    const float Now = CombatTime();
    const bool bSword = Role == ERogueliteRole::Swordfighter;
    const bool bMove = bSword == (Combat.Skill == 0);
    CancelReload();
    Combat.SkillReadyAt = Now + GetSkillCooldownDuration() - (Combat.bRotorReady ? 2.f : 0.f);
    Combat.bRotorReady = false;
    Combat.SkillStarted = Now;
    Combat.SkillFacing = GetActorForwardVector().GetSafeNormal2D();
    Combat.SkillOrigin = GetActorLocation();
    Combat.SkillLockUntil = Now + (bMove ? .2f : bSword ? .65f : .16f);
    Combat.SkillPower = 1.f;
    if (Combat.Skill == 0 && Combat.BatteryUntil > Now)
    {
        Combat.SkillPower += CircuitValue(10, .15f, .25f);
        Combat.BatteryUntil = -1;
    }
    SetCombatFeedback(SkillLabel(Role, Combat.Skill), .8f);
    RogueExpedition::Sound(this, FName(*FString::Printf(TEXT("Skill%d"), Combat.Skill + (bSword ? 0 : 2))), GetActorLocation());
    GetCharacterMovement()->bOrientRotationToMovement = false;
    if (bMove)
    {
        const float Side = FVector::DotProduct(GetLastMovementInputVector(), GetActorRightVector()) < 0 ? -1.f : 1.f;
        Combat.SkillTravel = bSword ? Combat.SkillFacing * 200.f : GetActorRightVector() * (Side * 150.f);
        Combat.SkillMoveAlpha = 0;
        Combat.bSkillMoving = true;
        if (bSword) InvulnerableUntil = FMath::Max(InvulnerableUntil, Now + .15f);
        else MagazineAmmo = FMath::Min(MagazineCapacity, MagazineAmmo + FMath::CeilToInt(MagazineCapacity * .30f));
        ARoguelitePresentation::Pulse(GetWorld(), Combat.SkillOrigin - FVector(0, 0, 78), 70, FLinearColor(.29f, .9f, 1.f), .16f);
    }
    else if (bSword)
    {
        Combat.ParryUntil = Combat.SkillLockUntil;
        ARoguelitePresentation::SweepTrail(GetWorld(), GetActorLocation(), Combat.SkillFacing, 105, -60, 60, true);
    }
    else
    {
        const FVector Shoulder = GetActorLocation() + FVector(0, 0, 25);
        const FVector Tip = Muzzle->GetComponentLocation();
        FHitResult Wall;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueControlRound), false, this);
        // Begin against the near side of a wall even if the muzzle extends through it.
        Combat.RoundPosition = GetWorld()->LineTraceSingleByChannel(Wall, Shoulder, Tip, ECC_Visibility, Query) ? Shoulder : Tip;
        Combat.RoundDirection = (GetManualAimPoint() - Combat.RoundPosition).GetSafeNormal();
        Combat.RoundTravel = 0;
        Combat.bRoundFlying = true;
    }
}

void ARoguelitePlayerCharacter::SkillStrike(const FVector& Center, bool bMelee)
{
    const float Radius = bMelee ? 210.f : 250.f;
    if (bMelee) ARoguelitePresentation::SweepTrail(GetWorld(), Center, Combat.SkillFacing, Radius, -60, 60, true);
    else ARoguelitePresentation::Pulse(GetWorld(), Center, Radius, FLinearColor(.12f,.79f,1.f), .21f);
    int32 HitCount = 0;
    Combat.TrainingContacts.Reset();
    // A control round stops on the first body. Its area hit ignores other
    // bodies, while a wall between the impact and the target still blocks it.
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueSkillSight), false, this);
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
    {
        ARogueliteEnemy* Enemy = *It;
        if (!IsValidCombatEnemy(Enemy) || !Enemy->CanTakeCombatHit()) continue;
        const FVector Offset = Enemy->GetActorLocation() - Center;
        if (Offset.SizeSquared() > FMath::Square(Radius)) continue;
        const FVector Bearing = bMelee ? MeleeBearing(*Enemy, Offset, Combat.SkillFacing) : FVector::ZeroVector;
        if (bMelee && FVector::DotProduct(Bearing, Combat.SkillFacing) < .5) continue;
        FHitResult Obstacle;
        if (GetWorld()->LineTraceSingleByChannel(Obstacle, Center, Enemy->GetActorLocation(), ECC_Visibility, Query)) continue;
        const float Stagger = bMelee ? 30.f : 10.f;
        const float Damage = (bMelee ? 20.f : 8.f) * Combat.SkillPower;
        if (Enemy->IsTrainingDummy() && !Enemy->IsDevice() && RecordTraining(Enemy, Damage, Stagger) <= 0) continue;
        const float Before = Enemy->GetHealth() + Enemy->GetBarrier();
        Enemy->ReceiveDamage(Damage, this);
        if (Enemy->IsDevice()) continue;
        if (Enemy->IsAlive())
        {
            Enemy->AddStagger(Stagger);
            if (!bMelee) Enemy->ApplyRouteSlow(.25f, 2);
            else if (!Enemy->IsHeavy()) Enemy->PushBy(Bearing * 75.f);
        }
        if (Enemy->IsTrainingDummy()) continue;
        Combat.SkillDamage += FMath::Max(0.f, Before - Enemy->GetHealth() - Enemy->GetBarrier());
        ++HitCount;
        AfterDirectHit(Enemy, false);
        if (Combat.Relic == 3 && !Combat.bBellUsed)
        {
            Combat.bBellUsed = true;
            SecondaryHit(Enemy, 6.f, -1, 0, ERogueSecondary::Bell);
        }
    }
    if (HitCount >= 2 && GetCircuitRank(3)) Combat.FurnaceUntil = CombatTime() + 3.f;
}

void ARoguelitePlayerCharacter::TickControlRound(float DeltaSeconds)
{
    if (Combat.bRoundFlying)
    {
        const float Step = FMath::Min(4000.f - Combat.RoundTravel, 2900.f * DeltaSeconds);
        const FVector End = Combat.RoundPosition + Combat.RoundDirection * Step;
        FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueControlFlight), false, this);
        const bool bCollision = GetWorld()->SweepSingleByChannel(Hit, Combat.RoundPosition, End, FQuat::Identity,
            ECC_Visibility, FCollisionShape::MakeSphere(5), Query);
        Combat.RoundTravel += Step;
        const FVector Next = bCollision ? Hit.Location : End;
        ARoguelitePresentation::Tracer(GetWorld(), Combat.RoundPosition, Next, FLinearColor(.12f,.78f,1.f), .08f);
        Combat.RoundPosition = Next;
        if (bCollision || Combat.RoundTravel >= 4000.f)
        {
            Combat.bRoundFlying = false;
            SkillStrike(Next, false);
        }
    }
}

void ARoguelitePlayerCharacter::TickAbilities(float DeltaSeconds)
{
    const float Now = CombatTime();
    const bool bSkillTravel = Combat.bSkillMoving;
    if (bSkillTravel)
    {
        const float Alpha = FMath::SmoothStep(0.f, .20f, Now - Combat.SkillStarted);
        const FVector Delta = Combat.SkillTravel * (Alpha - Combat.SkillMoveAlpha);
        Combat.SkillMoveAlpha = Alpha;
        FHitResult Hit;
        AddActorWorldOffset(Delta, true, &Hit);
        if (Hit.bBlockingHit || Alpha >= 1.f - UE_SMALL_NUMBER)
        {
            Combat.bSkillMoving = false;
            if (Role == ERogueliteRole::Swordfighter) SkillStrike(GetActorLocation(), true);
        }
    }
    TickControlRound(DeltaSeconds);
    if (GetWeaponVariant(5) == 2)
    {
        // A slide uses swept offsets. It can cover the full 1.5 m without
        // ever setting CharacterMovement's planar velocity.
        if (bSkillTravel || IsDashing() || GetVelocity().SizeSquared2D() >= 25.)
        {
            Combat.CalibrationAt = -1;
            Combat.bCalibratedShot = false;
        }
        else if (Combat.CalibrationAt == -1.f) Combat.CalibrationAt = Now + .35f;
        else if (Combat.CalibrationAt >= 0 && Now >= Combat.CalibrationAt) Combat.bCalibratedShot = true;
    }
    if (Combat.TidalCheckAt > 0 && Now >= Combat.TidalCheckAt)
    {
        Combat.TidalCheckAt = -1;
        if (Shield < MaxShield)
        {
            Shield = FMath::Min(MaxShield, Shield + CircuitValue(5, .5f, 1.f));
            Combat.TidalAt = Now + 6.f;
            SetCombatFeedback(TEXT("回潮 · 护盾恢复"));
        }
    }
    if (Combat.bBurstPrimed && Now >= Combat.BurstStart)
    {
        Combat.bBurstPrimed = false;
        if (Role == ERogueliteRole::Gunner) MagazineAmmo = MagazineCapacity;
        ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation(), 111, FLinearColor(1, .8f, .23f), .18f);
    }
    if (Combat.BurstEnd > 0 && Combat.BurstEnd <= Now)
    {
        Combat.BurstStart = Combat.BurstEnd = -1;
        RogueExpedition::Sound(this, TEXT("BurstEnd"), GetActorLocation());
        SetCombatFeedback(TEXT("爆发结束"), .7f);
    }
}

void ARoguelitePlayerCharacter::ChargeBurst(int32 Amount, bool bWeapon)
{
    if (!Combat.bBurstUnlocked || Combat.bSecondary || Combat.bBurstPrimed || IsBurstActive() || Amount <= 0 || Combat.Burst >= GetBurstCost()) return;
    const float Now = CombatTime();
    if (bWeapon)
    {
        if (Now - Combat.ChargeTimes[0] < 1.f) return;
        Combat.ChargeTimes[0] = Combat.ChargeTimes[1];
        Combat.ChargeTimes[1] = Now;
    }
    Combat.Burst = FMath::Min(GetBurstCost(), Combat.Burst + Amount);
    if (Combat.Burst == GetBurstCost())
    {
        SetCombatFeedback(TEXT("爆发就绪"));
        RogueExpedition::Sound(this, TEXT("BurstReady"), GetActorLocation());
    }
}

void ARoguelitePlayerCharacter::NotifyBossPhase(ARogueliteEnemy* Enemy, int32 Phase)
{
    if (!IsValid(Enemy) || !Enemy->IsGuard() || Enemy->IsTrainingDummy() || Phase <= 1 || Phase > 3) return;
    int32& Last = Combat.BossPhases.FindOrAdd(Enemy);
    if (Phase <= Last) return;
    Last = Phase;
    ChargeBurst(10);
}

void ARoguelitePlayerCharacter::UseBurst()
{
    if (CanAcceptGameplayInput()) ActivateBurst();
}

void ARoguelitePlayerCharacter::ActivateBurst()
{
    if (!bRunActive || bDead || bSwordSwinging || IsDashing() ||
        GetWorld()->IsPaused() || Combat.bBurstPrimed || IsBurstActive() || Combat.SkillLockUntil > CombatTime()) return;
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (Mode && !Mode->CanPlayerAttack()) return;
    if (!Combat.bBurstUnlocked || Combat.Burst < GetBurstCost())
    {
        SetCombatFeedback(!Combat.bBurstUnlocked ? TEXT("击败首位守卫后解锁爆发") :
            FString::Printf(TEXT("爆发 · 还需 %d 点"), GetBurstCost() - Combat.Burst), .85f);
        return;
    }
    CancelReload();
    Combat.Burst = Combat.BurstStabs = 0;
    Combat.BurstStart = CombatTime() + .25f;
    Combat.BurstEnd = Combat.BurstStart + 4.f;
    Combat.bBurstPrimed = true;
    Combat.BurstWaveAt = Combat.BurstAmmoAt = -1;
    InvulnerableUntil = Combat.BurstStart;
    if (Combat.Relic == 10 && !Combat.bFlaskUsed && Combat.bRoomActive)
    {
        Combat.bFlaskUsed = true;
        RestoreHealth(1);
    }
    SetCombatFeedback(Role == ERogueliteRole::Swordfighter ? TEXT("展开刃环") : TEXT("同步射击"));
    RogueExpedition::Sound(this, TEXT("Burst"), GetActorLocation());
}

bool ARoguelitePlayerCharacter::Parry(const FVector& From, bool bProjectile, bool bPractice)
{
    if (Combat.ParryUntil <= CombatTime() || Role != ERogueliteRole::Swordfighter || !bRunActive || bDead) return false;
    if (FVector::DotProduct(Combat.SkillFacing, (From - GetActorLocation()).GetSafeNormal2D()) < .5) return false;
    Combat.ParryUntil = Combat.SkillLockUntil = -1;
    if (bPractice) return true;
    Combat.CounterUntil = CombatTime() + 2.f;
    RecordDeflection(GetActorLocation() + Combat.SkillFacing * 65.f, bProjectile);
    return true;
}

void ARoguelitePlayerCharacter::RecordDeflection(const FVector& At, bool bProjectile)
{
    if (bProjectile)
    {
        ++DeflectedCount;
        CreditCombatTrial(2);
    }
    RogueExpedition::Sound(this, TEXT("Deflect"), At);
    ARoguelitePresentation::Pulse(GetWorld(), At, 34.f, FLinearColor(1,.72f,.15f), .13f);
    SetCombatFeedback(Combat.CounterUntil > CombatTime() ? TEXT("守锋 · 反击失衡 +30%") : TEXT("消弹"), .72f);
}

void ARoguelitePlayerCharacter::NotifyThreatReleased(ARogueliteEnemy* Enemy, bool bRay)
{
    // A new release from the same source starts a new dodge opportunity.
    Combat.Dodged.Remove(Enemy);
    if (Combat.Threats.Remove(Enemy) && IsValid(Enemy) && !Enemy->IsPlayerThreatened(GetActorLocation()))
        RecordDodge(Enemy, bRay);
}

void ARoguelitePlayerCharacter::CancelThreat(ARogueliteEnemy* Enemy)
{
    Combat.Threats.Remove(Enemy);
}

void ARoguelitePlayerCharacter::RecordDodge(AActor* Source, bool bRay)
{
    if (!IsValid(Source) || !Combat.bRoomActive) return;
    AActor* Key = Cast<ARogueliteEnemy>(Source->GetOwner()) ? Source->GetOwner() : Source;
    if (Combat.Dodged.Contains(Key)) return;
    Combat.Dodged.Add(Key);
    if (Combat.Relic == 5 && !Combat.bDriftUsed && ++Combat.DangerDodges >= 3)
    {
        Combat.bDriftUsed = true;
        RestoreHealth(1.f);
        SetCombatFeedback(TEXT("漂流结 · 生命 +1"));
    }
    if (bRay && GetCircuitRank(7) && CombatTime() >= Combat.TideSpeedAt)
    {
        Combat.TideSpeedUntil = CombatTime() + CircuitValue(7, 1.5f, 2.f);
        Combat.TideSpeedAt = CombatTime() + 4.f;
        SetCombatFeedback(TEXT("潮步 · 闪过射线"));
    }
}
