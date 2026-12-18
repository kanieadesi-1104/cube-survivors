#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"

// Observer for one ordinary, aimed shot followed by a manual fast reload.
// Position and camera changes are dispatched by JourneyDrive at the end
// of the frame. The probes below never alter the pawn, enemy or clock.
void ARogueliteDungeonVerification::RetryPrecisionInput(const TCHAR* Reason)
{
    auto& P = JourneyInput.Precision;
    if (!P.InProgress()) return;
    Key(EKeys::RightMouseButton, false);
    Key(EKeys::LeftMouseButton, false);
    if (P.Stage == FRogueJourneyInput::FPrecision::EStage::Reloading) ++P.Interrupts;
    UE_LOG(LogTemp, Display, TEXT("PRECISION_INPUT retry=%s stage=%d attempts=%d shots=%d ammo=%d heads=%d triggers=%d uses=%d"),
        Reason, int32(P.Stage), P.Attempts, P.Shots, Player->GetMagazineAmmo(), Player->GetHeadshotCount(),
        Player->GetRouteTriggers(), Player->GetRouteUses());
    P.Stage = FRogueJourneyInput::FPrecision::EStage::Seek;
    P.RetryAt = GetWorld()->GetTimeSeconds() + .75;
}

void ARogueliteDungeonVerification::ObservePrecisionInput()
{
    using Stage = FRogueJourneyInput::FPrecision::EStage;
    auto& P = JourneyInput.Precision;
    if (!P.InProgress()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Player->GetRoute()!=ERogueRoute::Precision || P.Floor!=Dungeon->GetFloorNumber() ||
        P.Room!=Dungeon->GetActiveRoomId() || !PC->IsGameplayInputAllowed())
    {
        RetryPrecisionInput(TEXT("left-combat"));
        return;
    }
    if (P.Stage==Stage::Aim && Now-P.Started>1.3)
    {
        RetryPrecisionInput(TEXT("sight-not-settled"));
        return;
    }
    if (P.Stage==Stage::Shot)
    {
        if (Player->GetAcceptedAttackCount()==P.Attacks && Now-P.Fired<.25) return;
        Key(EKeys::RightMouseButton, false);
        if (AttackKeys!=P.AttackKeys+1 || Player->GetAcceptedAttackCount()!=P.Attacks+1 ||
            Player->GetHeadshotCount()!=P.Headshots+1 || Player->GetRouteTriggers()!=P.Opportunities+1 ||
            Player->GetMagazineAmmo()!=P.Ammo-1 || Player->GetPrecisionReadySeconds()<=0.f)
        {
            RetryPrecisionInput(TEXT("no-head-window"));
            return;
        }
        UE_LOG(LogTemp, Display, TEXT("PRECISION_INPUT headshot device=%s target=%s floor=%d room=%d window=%.2f ammo=%d"),
            JourneyInput.Device(), *P.Target.ToString(), P.Floor, P.Room, Player->GetPrecisionReadySeconds(), Player->GetMagazineAmmo());
        P.Stage = Stage::Window;
    }
    if (P.Stage==Stage::Window)
    {
        // A dodge may temporarily hide the command without expiring the
        // opportunity. Continue evasion and try again while the window lasts.
        if (Player->PrecisionWindowSeconds()<=0.f || Player->IsReloading())
            RetryPrecisionInput(TEXT("window-lost"));
        return;
    }
    if (P.Stage==Stage::ReloadKey)
    {
        if (Player->GetReloadCount()==P.Reloads && Now-P.ReloadAt<.25) return;
        if (JourneyInput.ReloadKeys!=P.ReloadKeys+1 || Player->GetReloadCount()!=P.Reloads+1 ||
            !Player->IsEnhancedReload() || !FMath::IsNearlyEqual(Player->Combat.ReloadLength,P.Expected,.001f) ||
            Player->GetRouteUses()!=P.Uses)
        {
            RetryPrecisionInput(TEXT("no-fast-reload"));
            return;
        }
        P.Stage = Stage::Reloading;
    }
    if (P.Stage!=Stage::Reloading) return;
    const double Elapsed = Now-P.ReloadAt;
    if (Player->IsEnhancedReload() && Elapsed < P.Expected+.4) return;
    if (Player->IsReloading() || Player->GetRouteUses()!=P.Uses+1 || Player->GetRouteTriggers()!=P.Opportunities+1 ||
        Player->GetReloadCount()!=P.Reloads+1 || Player->GetMagazineAmmo()!=Player->GetMagazineCapacity() ||
        FMath::Abs(Elapsed-P.Expected)>FMath::Max(.08, 2. * JourneyInput.Delta))
    {
        RetryPrecisionInput(TEXT("interrupted-or-timing"));
        return;
    }
    P.Stage=Stage::Complete;
    UE_LOG(LogTemp, Display, TEXT("PRECISION_INPUT COMPLETE aim=1 head=1 manual=1 enhanced=1 completed=1 device=%s floor=%d room=%d attempts=%d shots=%d interrupts=%d seconds=%.3f expected=%.3f triggers=%d uses=%d aim_keys=%d reload_keys=%d"),
        JourneyInput.Device(), P.Floor, P.Room, P.Attempts, P.Shots, P.Interrupts, Elapsed, P.Expected,
        Player->GetRouteTriggers(), Player->GetRouteUses(), JourneyInput.AimKeys, JourneyInput.ReloadKeys);
}

bool ARogueliteDungeonVerification::TryPrecisionInput(ARogueliteEnemy& Target, float Distance, bool bAvoiding)
{
    using Stage = FRogueJourneyInput::FPrecision::EStage;
    auto& P = JourneyInput.Precision;
    if (!P.Required() || !JourneyInput.bEnabled || !JourneyInput.bSwap || Player->GetRoute()!=ERogueRoute::Precision)
        return false;
    if (bAvoiding)
    {
        if (P.Stage==Stage::Aim) RetryPrecisionInput(TEXT("warning"));
        return false;
    }
    const double Now = GetWorld()->GetTimeSeconds();
    if (P.Stage==Stage::Window)
    {
        const auto* Row = Player->ActiveRoute();
        if (Row && Player->GetPrecisionReadySeconds()>0.f && (!JourneyInput.bPad || Player->GetNearbyPrompt().IsEmpty()))
        {
            P.ReloadKeys=JourneyInput.ReloadKeys;
            P.Reloads=Player->GetReloadCount();
            P.ReloadAt=Now;
            P.Expected=Player->MagazineReloadTime*Row->ReloadScale;
            Pulse(EKeys::R);
            P.Stage=Stage::ReloadKey;
        }
        return true;
    }
    if (P.Stage!=Stage::Seek && P.Stage!=Stage::Aim) return true;
    const bool Available = !Target.IsTrainingDummy() && !Target.IsDevice() && Target.CanTakeCombatHit() &&
        PC->LineOfSightTo(&Target) && !Target.IsVisibleHazardAt(Player->GetActorLocation()) &&
        !Player->IsReloading() && Player->GetMagazineAmmo()>=2 && !Player->IsDashing() &&
        Player->Combat.SkillLockUntil<=Now && !Player->Combat.bBurstPrimed && Player->GetBurstRemaining()<=0.f &&
        Player->GetWeaponIndex()==3 && Player->ActiveRoute() && Player->Muzzle;
    if (P.Stage==Stage::Seek)
    {
        if (Now<P.RetryAt || !Available || Distance<420.f || Distance>810.f ||
            Player->GetAttackCooldownRemaining()>.12f || Player->IsManualAiming()) return false;
        ++P.Attempts;
        P.Target=Target.GetFName();
        P.Floor=Dungeon->GetFloorNumber();
        P.Room=Dungeon->GetActiveRoomId();
        P.AimKeys=JourneyInput.AimKeys;
        P.Started=Now;
        P.Stage=Stage::Aim;
        UE_LOG(LogTemp, Display, TEXT("PRECISION_INPUT aim device=%s attempt=%d floor=%d room=%d target=%s distance=%.0f"),
            JourneyInput.Device(), P.Attempts, P.Floor, P.Room, *P.Target.ToString(), Distance);
    }
    if (!Available || Target.GetFName()!=P.Target || Distance<235.f || Distance>1000.f)
    {
        RetryPrecisionInput(TEXT("unsafe-or-moving"));
        return false;
    }
    Move(FVector::ZeroVector);
    Key(EKeys::RightMouseButton, true);
    AimView(Player->ViewRotationTo(Target.GetHeadAimPoint()));
    if (!Player->IsManualAiming() || JourneyInput.AimKeys<=P.AimKeys ||
        Player->GetAttackCooldownRemaining()>.0001f || Player->IsMuzzleBlocked()) return true;

    // Wait for the real camera and muzzle to agree. Check the first
    // blocking body, not just the distance from the crosshair to the head.
    const FVector Start = Player->Muzzle->GetComponentLocation();
    const FVector End = Start + (Player->GetManualAimPoint()-Start).GetSafeNormal() *
        (Player->WeaponRange * Player->AttackRangeMultiplier);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PrecisionInputSight), true, Player);
    FHitResult Shot;
    FVector Contact;
    if (GetWorld()->LineTraceTestByChannel(Player->GetActorLocation()+FVector(0,0,25),Start,ECC_Visibility,Query) ||
        !GetWorld()->LineTraceSingleByChannel(Shot,Start,End,ECC_Visibility,Query) || Shot.GetActor()!=&Target ||
        !Target.TraceHeadZone(Start,End,Contact)) return true;

    P.AttackKeys=AttackKeys;
    P.Attacks=Player->GetAcceptedAttackCount();
    P.Headshots=Player->GetHeadshotCount();
    P.Opportunities=Player->GetRouteTriggers();
    P.Uses=Player->GetRouteUses();
    P.Ammo=Player->GetMagazineAmmo();
    P.Fired=Now;
    ++P.Shots;
    Pulse(EKeys::LeftMouseButton);
    P.Stage=Stage::Shot;
    return true;
}
