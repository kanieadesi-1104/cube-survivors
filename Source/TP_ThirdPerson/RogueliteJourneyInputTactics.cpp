#include "RogueliteJourneyInputTactics.h"
#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

// Optional campaign policy. The unmodified cycle-and-restore check has
// already finished. Defence, wedge interaction and the existing C/V and
// precision exercises run first, even while a weapon change is in progress.
int32 ARogueliteDungeonVerification::SelectTacticalFamily(const ARogueliteEnemy& Target, float Distance) const
{
    const int32 Current = Player->GetWeaponIndex();
    if (!Target.CanTakeCombatHit() || Target.IsTrainingDummy() || Target.IsDevice() ||
        !PC->LineOfSightTo(&Target)) return Current;

    if (JourneyInput.bGunner)
    {
        // The SMG starts to lose damage beyond 5.8 m. A wider exit
        // threshold lets it finish a string of hits while retreating.
        if (Distance <= 580.f || (Current == 4 && Distance <= 700.f)) return 4;
        if (Distance > 1700.f) return Current;
        if (Distance >= 850.f || (Current == 5 && Distance >= 720.f)) return 5;
        return 3;
    }

    const FVector Here = Player->GetActorLocation();
    const FVector Bearing = (Target.GetActorLocation()-Here).GetSafeNormal2D();
    if (Distance < 255.f)
    {
        // Only count an ally of the target if the player can see it in
        // the same forward sector. A foe behind a pillar is not a group.
        const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
        for (const auto& Weak : Room.Enemies)
        {
            auto* Other = Weak.Get();
            if (!Other || Other == &Target || !Other->IsAlive() || !Other->CanTakeCombatHit() ||
                Other->IsTrainingDummy() || Other->IsDevice()) continue;
            const FVector ToOther = Other->GetActorLocation()-Here;
            if (ToOther.SizeSquared2D() <= FMath::Square(235.) && FMath::Abs(ToOther.Z)<=140. &&
                FVector::DotProduct(Bearing,ToOther.GetSafeNormal2D())>.35 && PC->LineOfSightTo(Other))
                return 0;
        }
    }

    // Have the short blade ready for the first frames of recovery, but
    // still walk into its real reach. Guns and flanking fliers favour a
    // faster draw than the wide sweep. No change alters the attack angle.
    const bool Mobile = !Target.IsGuard() && (Target.IsRanged() || Target.IsAirborneFoe() ||
        Target.GetEnemyType()==ERogueliteEnemyType::Runner);
    if (Mobile && Distance < 520.f) return 2;
    if (Distance < 295.f && (Target.IsGuard() || Target.IsHeavy() || Target.IsStaggered() ||
        (Distance <= 235.f && Target.IsRecovering() && Target.GetHealth() > 16.f))) return 1;
    if (Current == 1 && Distance < 245.f) return 1;
    return Distance < 450.f ? 0 : Current;
}

void ARogueliteDungeonVerification::ReleaseWeaponSight()
{
    if (Weapons.AimAt < 0.) return;
    Key(EKeys::RightMouseButton, false);
    Weapons.AimAt = -1.;
    Weapons.Aiming.Reset();
}

bool ARogueliteDungeonVerification::CycleTacticalWeapon(double Now, int32 Desired, float Distance)
{
    auto& T = Weapons;
    const int32 Current = Player->GetWeaponIndex();
    if (T.Requested == INDEX_NONE)
    {
        if (Desired == Current || !Player->IsWeaponUnlocked(Desired)) return false;
        T.Requested = Desired;
        T.CycleFrom = INDEX_NONE;
        T.ChangeStart = JourneyInput.Cycles;
    }
    if (Current == T.Requested)
    {
        if (JourneyInput.Cycles <= T.ChangeStart)
        {
            JourneyFail(TEXT("missing-weapon-cycle-key"));
            return true;
        }
        T.HoldUntil = Now + 1.4;
        T.Requested = T.Candidate = INDEX_NONE;
        return false;
    }

    ReleaseWeaponSight();
    Key(EKeys::LeftMouseButton,false);
    // Releasing the knife must precede changing weapons. Never queue Q
    // through a swing, cancel a reload or spend the protected burst window.
    // The normal approach can continue during a committed single swing.
    // A held dagger has to remain released until its last stab finishes.
    if (Player->IsSwordSwinging() && Current!=1) return false;
    if (Now < T.NextCycle || Player->IsReloading() || Player->IsSwordSwinging() ||
        Player->IsDashing() || Player->Combat.SwitchReadyAt > Now ||
        Player->Combat.SkillLockUntil > Now || Player->Combat.bBurstPrimed ||
        Player->IsBurstActive() || Pulses.Contains(EKeys::R)) return true;
    if (JourneyInput.Cycles - T.ChangeStart >= 5)
    {
        JourneyFail(TEXT("tactical-weapon-cycle-stalled"));
        return true;
    }
    if (T.CycleFrom == Current)
        UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS RETRY action=cycle floor=%d room=%d family=%d desired=%d attempts=%d"),
            T.Room.Floor,T.Room.Id,Current,T.Requested,JourneyInput.Cycles-T.ChangeStart);
    T.CycleFrom = Current;
    T.NextCycle = Now + .2;
    Pulse(EKeys::Q);
    UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS CYCLE device=%s floor=%d room=%d from=%d desired=%d distance=%.1f cycle=%d"),
        JourneyInput.Device(), T.Room.Floor, T.Room.Id, Current, T.Requested, Distance, JourneyInput.Cycles);
    return true;
}

bool ARogueliteDungeonVerification::DriveRifleSight(ARogueliteEnemy& Target, float Distance)
{
    auto& T = Weapons;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Distance < 720.f || Distance > 1700.f || Now<T.NextAim ||
        !Target.CanTakeCombatHit() || !PC->LineOfSightTo(&Target) || Target.IsTrainingDummy() ||
        Target.IsDevice() || Target.IsVisibleHazardAt(Player->GetActorLocation()) ||
        Player->IsDashing() || Player->IsReloading() || !Player->GetMagazineAmmo() ||
        Player->Combat.SkillLockUntil>Now || !Player->Muzzle)
    {
        ReleaseWeaponSight();
        return false;
    }
    if (T.Aiming.Get()!=&Target)
    {
        T.Aiming = &Target;
        T.AimAt = Now;
    }
    if (Now-T.AimAt > .85)
    {
        // Losing the firing line must not pin the player in ADS. The
        // regular navigation planner can walk to a new firing position.
        ReleaseWeaponSight();
        T.NextAim = Now + 1.;
        if (Now >= T.NextLog)
        {
            T.NextLog = Now + 3.;
            UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS REPOSITION floor=%d room=%d distance=%.1f blocked=%d"),
                T.Room.Floor, T.Room.Id, Distance, Player->IsMuzzleBlocked());
        }
        return false;
    }

    Move(FVector::ZeroVector);
    Key(EKeys::RightMouseButton,true);
    AimView(Player->ViewRotationTo(Target.GetHeadAimPoint()));
    if (!Player->IsManualAiming() || Player->GetAttackCooldownRemaining()>.001f ||
        Player->IsMuzzleBlocked() || Player->Combat.SwitchReadyAt>Now) return true;

    // Test both physical segments *after* the mouse or right stick has
    // moved the actual camera. The aim request itself is never a hit test.
    const FVector Start = Player->Muzzle->GetComponentLocation();
    const FVector Ray = (Player->GetManualAimPoint()-Start).GetSafeNormal();
    const FVector End = Start + Ray * (Player->WeaponRange * Player->AttackRangeMultiplier);
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(TacticalRifle),true,Player);
    FHitResult Hit;
    if (GetWorld()->LineTraceTestByChannel(Player->GetActorLocation()+FVector(0,0,25),Start,ECC_Visibility,Query) ||
        !GetWorld()->LineTraceSingleByChannel(Hit,Start,End,ECC_Visibility,Query) || Hit.GetActor()!=&Target)
        return true;

    // Give the reticle time to reach a visible head, then accept a valid
    // torso hit if the target moves across the sight instead.
    FVector Contact;
    if (Now-T.AimAt<.16 && !Target.TraceHeadZone(Start,End,Contact)) return true;
    const int32 KeysBefore = AttackKeys;
    Pulse(EKeys::LeftMouseButton);
    if (AttackKeys > KeysBefore)
    {
        T.ShotTarget = &Target;
        T.ShotAt = Now;
        T.ShotRange = Hit.Distance;
        T.ShotDurability = Target.GetHealth() + Target.GetBarrier();
        T.ShotPress = AttackKeys;
        T.ShotAttempts = Player->Combat.Weapons[5].Attempts;
        T.AimAt = Now;
    }
    return true;
}

bool ARogueliteDungeonVerification::DriveWeaponTactics(ARogueliteEnemy& Target, float Distance)
{
    auto& T = Weapons;
    if (!T.Active() || !PC->IsGameplayInputAllowed() || !Mode->CanPlayerAttack()) return false;
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 Current = Player->GetWeaponIndex();
    const int32 Primary = JourneyInput.Weapons.Primary;
    // At the first lock, switch back for the remaining core phases. This
    // keeps the original end-of-campaign equipped-family assertion intact.
    const bool FinishOnPrimary = Dungeon->IsFinalArena() && LastInputLockedWedges >= 1;
    if (FinishOnPrimary && T.Requested != Primary) T.Requested = INDEX_NONE;

    // A headshot refreshes a three-second window. Continue firing a
    // useful string before spending it, rather than reloading every round.
    // A close threat or the final objective still takes precedence.
    const float Window = JourneyInput.bGunner ? Player->GetPrecisionReadySeconds() : 0.f;
    const bool KeepWindow = Window > 0.f && !FinishOnPrimary && Distance >= 580.f &&
        (T.Requested==INDEX_NONE || T.Requested==Current);
    const int32 Spent = Player->GetMagazineCapacity()-Player->GetMagazineAmmo();
    if (KeepWindow && Now>=T.NextReload && (Spent>=4 || (Window<=.4f && Spent>=2)) &&
        !Target.IsPlayerThreatened(Player->GetActorLocation()) && !Player->IsBurstActive() &&
        (!JourneyInput.bPad || Player->GetNearbyPrompt().IsEmpty()))
    {
        ReleaseWeaponSight();
        Key(EKeys::LeftMouseButton,false);
        Pulse(EKeys::R);
        return true;
    }

    if (Player->IsReloading() || Player->IsDashing() || Player->Combat.bBurstPrimed ||
        Player->Combat.SkillLockUntil>Now || Pulses.Contains(EKeys::R))
    {
        ReleaseWeaponSight();
        return false;
    }
    if (!KeepWindow && Now-T.LastHit > 7. && Now-T.LastFallback > 6. && Current != Primary && !Player->IsBurstActive())
    {
        // A target on the far side of a wall or beyond knife reach should
        // not lock tactical selection or reset the campaign's stuck timer.
        T.LastFallback = Now;
        T.Requested = T.Candidate = INDEX_NONE;
        T.HoldUntil = Now+2.;
        UE_LOG(LogTemp, Display, TEXT("WEAPON_TACTICS REASSESS floor=%d room=%d family=%d distance=%.1f dry_seconds=%.2f"),
            T.Room.Floor, T.Room.Id, Current, Distance, Now-T.LastHit);
        return CycleTacticalWeapon(Now,Primary,Distance);
    }
    if (T.Requested != INDEX_NONE && !Player->IsBurstActive())
    {
        if (CycleTacticalWeapon(Now,T.Requested,Distance)) return true;
    }
    else if (!KeepWindow && (Now>=T.HoldUntil || FinishOnPrimary) && !Player->IsBurstActive())
    {
        const int32 Choice = FinishOnPrimary ? Primary : SelectTacticalFamily(Target,Distance);
        if (Choice != T.Candidate)
        {
            T.Candidate = Choice;
            T.CandidateAt = Now;
        }
        if (Choice != Current && (FinishOnPrimary || Now-T.CandidateAt >= .12))
        {
            if (CycleTacticalWeapon(Now,Choice,Distance)) return true;
        }
    }
    if (Current == 5) return DriveRifleSight(Target,Distance);
    ReleaseWeaponSight();
    return false;
}
