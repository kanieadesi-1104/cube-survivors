#include "RogueliteMVP.h"
#include "RogueliteJourney.h"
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
    bTriggerHeld = false;
    KnifeChainHits = 0;
    KnifeChainTarget.Reset();
    bCycleAfterThrust = false;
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
    const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    return Mode && (!Mode->IsDungeonMode() || Mode->IsEnemyActiveForPlayer(Enemy));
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
    if (!bRunActive || bDead || bUpgradePending || !CanAcceptGameplayInput() || bSwordSwinging || IsReloading()) return;
    const ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Mode || (Mode->IsDungeonMode() && !Mode->CanPlayerAttack())) return;
    const float Interval = GetAttackIntervalSeconds();
    if (AttackTimer + KINDA_SMALL_NUMBER < Interval) return;

    if (Role == ERogueliteRole::Gunner && MagazineAmmo <= 0) { ReloadWeapon(false); return; }
    // Unfocused shots use the nearest visible enemy's torso. ADS uses the player's crosshair.
    AutoTarget = FindNearestVisibleEnemy(Role == ERogueliteRole::Gunner ? GunAssistRadius : MeleeAssistRadius);
    const FVector Direction = GetCurrentAimDirection();
    FVector AimPoint = GetActorLocation() + Direction * 1800 + FVector(0, 0, 35);
    if (bManualAiming) AimPoint = GetManualAimPoint();
    else if (IsValidCombatEnemy(AutoTarget)) AimPoint = AutoTarget->GetActorLocation();
    SetActorRotation(FRotator(0, Direction.Rotation().Yaw, 0));
    GetCharacterMovement()->bOrientRotationToMovement = false;
    // Carry only the fractional frame of a held thrust; idle time cannot bank a burst.
    AttackTimer = bHeldRepeat && WeaponIndex == 1 ? FMath::Clamp(AttackTimer - Interval, 0.f, GetWorld()->GetDeltaSeconds()) : 0.f;
    if (Role == ERogueliteRole::Swordfighter) BeginSwordSwing(Direction);
    else
    {
        --MagazineAmmo;
        LastFireTime = GetWorld()->GetTimeSeconds();
        RifleShot(AimPoint);
        if (MagazineAmmo == 0) ReloadWeapon(false);
    }
}

void ARoguelitePlayerCharacter::SearchAndAttack(float DeltaSeconds)
{
    AttackTimer = FMath::Min(10.0f, AttackTimer + DeltaSeconds);
    if (bTriggerHeld && (WeaponIndex == 1 || WeaponIndex >= 4)) RequestManualAttack(true);
    TargetSearchTimer -= DeltaSeconds;
    if (TargetSearchTimer <= 0 || !IsValidCombatEnemy(AutoTarget))
    {
        TargetSearchTimer = .1f;
        AutoTarget = FindNearestVisibleEnemy(Role == ERogueliteRole::Gunner ? GunAssistRadius : MeleeAssistRadius);
    }
    if (bSwordSwinging)
    {
        GetCharacterMovement()->bOrientRotationToMovement = false;
        UpdateSwordAnimation(DeltaSeconds);
        return;
    }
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
        if (!IsValidCombatEnemy(Enemy)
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
    if (IsGameplayInputAllowed())
    {
        const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
        if (Mode && Mode->IsInCamp()) return;
        bRoomMapVisible = !bRoomMapVisible;
        if (bRoomMapVisible) RogueJourney::Complete(GetRoguelitePawn(), ERogueLesson::Map);
    }
}
