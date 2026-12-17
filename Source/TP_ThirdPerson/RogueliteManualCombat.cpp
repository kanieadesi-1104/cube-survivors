#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
#include "RogueliteExpedition.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "Misc/CoreDelegates.h"

namespace
{
    constexpr float MeleeAssistRadius = 1200.0f;
    constexpr float GunAssistRadius = 780.0f;
    constexpr float TargetTieDistance = 5.0f;
}

void ARoguelitePlayerCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    CancelDash();
    FCoreDelegates::ApplicationWillDeactivateDelegate.Remove(DeactivateHandle);
    FCoreDelegates::ApplicationWillEnterBackgroundDelegate.Remove(BackgroundHandle);
    ResetCombatInput();
    Super::EndPlay(EndPlayReason);
}

void ARoguelitePlayerCharacter::ResetCombatInput()
{
    EndTrigger();
    Combat.QueuedSlot = -1;
    bManualAiming = false;
    if (FollowCamera) FollowCamera->SetFieldOfView(90);
    LockedTarget = nullptr;
    AutoTarget = nullptr;
    TargetSearchTimer = 0;
    StopJumping();
    if (APlayerController* PC = Cast<APlayerController>(GetController()))
        if (PC->PlayerInput) PC->PlayerInput->FlushPressedKeys();
}

bool ARoguelitePlayerCharacter::IsValidCombatEnemy(const ARogueliteEnemy* Enemy) const
{
    if (!IsValid(Enemy) || !Enemy->IsAlive() || !GetWorld()) return false;
    if (Enemy->IsDevice()) return Enemy->CanTakeCombatHit();
    const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    return !Mode || !Mode->IsDungeonMode() || Mode->IsEnemyActiveForPlayer(Enemy);
}

void ARoguelitePlayerCharacter::GetAimRay(FVector& Origin, FVector& Direction) const
{
    Origin = FollowCamera ? FollowCamera->GetComponentLocation() : GetActorLocation() + FVector(0, 0, 55);
    Direction = FollowCamera ? FollowCamera->GetForwardVector() : GetActorForwardVector();
    if (const APlayerController* PC = Cast<APlayerController>(GetController()))
    {
        int32 Width = 0, Height = 0;
        PC->GetViewportSize(Width, Height);
        if (Width > 0 && Height > 0) PC->DeprojectScreenPositionToWorld(Width * .5f, Height * .5f, Origin, Direction);
    }
}

FVector ARoguelitePlayerCharacter::GetManualAimPoint() const
{
    FVector Origin, Direction;
    GetAimRay(Origin, Direction);
    const float Assist = FMath::Clamp(RogueExpedition::AimAssist(this), 0.f, 1.f);
    if (Assist > 0.f && bManualAiming && GetWorld())
    {
        float Alignment = FMath::Cos(FMath::DegreesToRadians(3.5f * Assist));
        FVector Assisted = Direction;
        for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
        {
            if (!IsValidCombatEnemy(*It) || !It->CanTakeCombatHit()) continue;
            const FVector Body = (It->GetActorLocation() - Origin).GetSafeNormal();
            const float Match = FVector::DotProduct(Body, Direction);
            if (Match < Alignment || !HasLineOfSightTo(*It)) continue;
            // Preserve deliberate head aim. Assistance bends towards the torso
            // only for near misses. Both physical traces still run normally.
            FVector HeadPoint;
            if (It->TraceHeadZone(Origin, Origin + Direction * 10000, HeadPoint)) { Assisted = Direction; break; }
            Alignment = Match;
            Assisted = FMath::Lerp(Direction, Body, Assist * .65f).GetSafeNormal();
        }
        Direction = Assisted;
    }
    const FVector End = Origin + Direction * 10000;
    FHitResult Hit;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(RogueliteCameraAim), true, this);
    if (!GetWorld() || !GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Params)) return End;
    const ARogueliteEnemy* Enemy = Cast<ARogueliteEnemy>(Hit.GetActor());
    if (IsValidCombatEnemy(Enemy))
    {
        FVector HeadHit;
        if (Enemy->TraceHeadZone(Origin, End, HeadHit)) return HeadHit + Direction * 2;
    }
    return Hit.ImpactPoint;
}

FVector ARoguelitePlayerCharacter::GetCurrentAimDirection() const
{
    if (bSwordSwinging) return SwordAttackDirection;
    FVector Direction = GetActorForwardVector();
    if (bManualAiming) Direction = (GetManualAimPoint() - GetActorLocation()).GetSafeNormal2D();
    else if (IsValidCombatEnemy(AutoTarget)) Direction = (AutoTarget->GetActorLocation() - GetActorLocation()).GetSafeNormal2D();
    return Direction.IsNearlyZero() ? GetActorForwardVector() : Direction;
}

void ARoguelitePlayerCharacter::BeginManualAim()
{
    if (Role == ERogueliteRole::Gunner && bRunActive && !bUpgradePending && CanAcceptGameplayInput()) bManualAiming = true;
}

void ARoguelitePlayerCharacter::EndManualAim()
{
    bManualAiming = false;
    TargetSearchTimer = 0;
}

void ARoguelitePlayerCharacter::BeginTrigger()
{
    if (!CanAcceptGameplayInput()) return;
    bTriggerHeld = true;
    RequestManualAttack();
}

void ARoguelitePlayerCharacter::RequestManualAttack(bool bHeldRepeat)
{
    if (!bRunActive || bDead || bUpgradePending || !CanAcceptGameplayInput() || bSwordSwinging || IsReloading() ||
        IsDashing() || Combat.SkillLockUntil > CombatTime() || Combat.bBurstPrimed || GetWorld()->IsPaused()) return;
    const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Mode || (Mode->IsDungeonMode() && !Mode->CanPlayerAttack())) return;
    const float Interval = GetAttackIntervalSeconds();
    if (GetAttackCooldownRemaining() > KINDA_SMALL_NUMBER) return;

    if (Role == ERogueliteRole::Gunner && MagazineAmmo <= 0) { ReloadWeapon(false); return; }
    // Unfocused shots use the nearest visible enemy's torso. ADS uses the player's crosshair.
    AutoTarget = FindNearestVisibleEnemy(Role == ERogueliteRole::Gunner ? GunAssistRadius : MeleeAssistRadius);
    const FVector Direction = GetCurrentAimDirection();
    FVector AimPoint = GetActorLocation() + Direction * 1800 + FVector(0, 0, 35);
    if (bManualAiming) AimPoint = GetManualAimPoint();
    else if (IsValidCombatEnemy(AutoTarget)) AimPoint = AutoTarget->GetActorLocation();
    SetActorRotation(FRotator(0, Direction.Rotation().Yaw, 0));
    GetCharacterMovement()->bOrientRotationToMovement = false;
    const float Now = CombatTime();
    // Carry a past-frame fraction only for continuous fire. A held trigger
    // after a reload, swap or long break starts a full new interval.
    const float LateBy = Now - Combat.AttackReadyAt;
    const float Overrun = bHeldRepeat && Combat.AttackReadyAt > Combat.SwitchReadyAt &&
        LateBy <= GetWorld()->GetDeltaSeconds() + KINDA_SMALL_NUMBER ? FMath::Clamp(LateBy, 0.f, .5f * Interval) : 0.f;
    Combat.AttackReadyAt = Now + Interval - Overrun;
    if (Role == ERogueliteRole::Swordfighter) BeginSwordSwing(Direction);
    else
    {
        --MagazineAmmo;
        if (Combat.FiringSince < 0 || Now - LastFireTime > Interval * 2.f) Combat.FiringSince = Now;
        LastFireTime = GetWorld()->GetTimeSeconds();
        RifleShot(AimPoint);
        if (MagazineAmmo == 0) ReloadWeapon(false);
    }
}

void ARoguelitePlayerCharacter::SearchAndAttack(float DeltaSeconds)
{
    if (GetWorld()->IsPaused() || Combat.SkillLockUntil > CombatTime() || Combat.bBurstPrimed) return;
    if (bSwordSwinging)
    {
        GetCharacterMovement()->bOrientRotationToMovement = false;
        UpdateSwordAnimation(DeltaSeconds);
        if (bSwordSwinging) return;
    }
    if (bTriggerHeld && (WeaponIndex == 1 || WeaponIndex >= 4)) RequestManualAttack(true);
    TargetSearchTimer -= DeltaSeconds;
    if (TargetSearchTimer <= 0 || (AutoTarget && !IsValidCombatEnemy(AutoTarget)))
    {
        TargetSearchTimer = .1f;
        AutoTarget = FindNearestVisibleEnemy(Role == ERogueliteRole::Gunner ? GunAssistRadius : MeleeAssistRadius);
    }
    if (bSwordSwinging || IsDashing()) return;
    const bool bFacingTarget = bManualAiming || IsValidCombatEnemy(AutoTarget);
    GetCharacterMovement()->bOrientRotationToMovement = !bFacingTarget;
    if (bFacingTarget)
        SetActorRotation(FMath::RInterpTo(GetActorRotation(), FRotator(0, GetCurrentAimDirection().Rotation().Yaw, 0), DeltaSeconds, 14));
}

ARogueliteEnemy* ARoguelitePlayerCharacter::FindNearestVisibleEnemy(float MaxRange) const
{
    TArray<ARogueliteEnemy*> Candidates;
    float Nearest = MaxRange;
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
    {
        ARogueliteEnemy* Enemy = *It;
        if (!IsValidCombatEnemy(Enemy) || !Enemy->CanTakeCombatHit()
            || FMath::Abs(Enemy->GetActorLocation().Z - GetActorLocation().Z) > (Role == ERogueliteRole::Swordfighter ? 140 : 500)) continue;
        const float Distance = FVector::Dist2D(GetActorLocation(), Enemy->GetActorLocation());
        if (Distance > MaxRange || !HasLineOfSightTo(Enemy)) continue;
        Candidates.Add(Enemy);
        Nearest = FMath::Min(Nearest, Distance);
    }
    ARogueliteEnemy* Best = nullptr;
    for (ARogueliteEnemy* Enemy : Candidates)
    {
        if (FVector::Dist2D(GetActorLocation(), Enemy->GetActorLocation()) > Nearest + TargetTieDistance) continue;
        if (Enemy == AutoTarget) return Enemy;
        if (!Best || Enemy->GetName().Compare(Best->GetName(), ESearchCase::CaseSensitive) < 0) Best = Enemy;
    }
    return Best;
}

void ARoguelitePlayerController::OnManualAttack()
{
    if (IsGameplayInputAllowed()) if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->BeginTrigger();
}

void ARoguelitePlayerController::OnEndAttack()
{
    if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->EndTrigger();
}

void ARoguelitePlayerController::OnBeginAim()
{
    if (IsGameplayInputAllowed()) if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->BeginManualAim();
}

void ARoguelitePlayerController::OnEndAim()
{
    if (ARoguelitePlayerCharacter* PawnCharacter = GetRoguelitePawn()) PawnCharacter->EndManualAim();
}

void ARoguelitePlayerController::OnRoomMap()
{
    ToggleRoomMap();
}
