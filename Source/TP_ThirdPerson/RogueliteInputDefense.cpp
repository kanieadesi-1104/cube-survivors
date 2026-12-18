#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteHostileProjectile.h"
#include "RogueliteMVP.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "NavigationSystem.h"
#include "NavigationPath.h"

bool ARogueliteDungeonVerification::FindWalkableApproach(const ARogueliteEnemy& Target, FVector& OutPoint) const
{
    const auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Nav || !Dungeon->GetRooms().IsValidIndex(Dungeon->GetActiveRoomId())) return false;
    const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
    const FVector Here = Player->GetActorLocation();
    const FVector EnemyAt = Target.GetActorLocation();
    const FVector Facing = (Here - EnemyAt).GetSafeNormal2D();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(InputApproachSight), false, Player);
    const bool Gunner = Player->GetRole() == ERogueliteRole::Gunner;
    double BestScore = MAX_dbl;
    // Look for a reachable floor position around the obstacle or below a
    // flying foe. A blocked sightline can still be a useful first walking step.
    for (double Radius : {0., 95., 200., 350., 560., 800.})
    {
        const int32 Samples = Radius == 0 ? 1 : 12;
        for (int32 Angle = 0; Angle < Samples; ++Angle)
        {
            FVector Sample = EnemyAt + Facing.RotateAngleAxis(Angle * 30., FVector::UpVector) * Radius;
            Sample.Z = Room.Center.Z + 65;
            FNavLocation Ground;
            if (!Nav->ProjectPointToNavigation(Sample, Ground, FVector(85, 85, 250))) continue;
            const FVector Offset = Ground.Location - Room.Center;
            if (FMath::Abs(Offset.X) > Room.HalfExtent.X - 70 || FMath::Abs(Offset.Y) > Room.HalfExtent.Y - 70 ||
                FVector::Dist2D(Here, Ground.Location) < 55) continue;
            auto* PathToGround = UNavigationSystemV1::FindPathToLocationSynchronously(GetWorld(), Here, Ground.Location);
            if (!PathToGround || !PathToGround->IsValid() || PathToGround->IsPartial()) continue;
            FHitResult Hit;
            const FVector Eye = Ground.Location + FVector(0, 0, 110);
            const bool Clear = !GetWorld()->LineTraceSingleByChannel(Hit, Eye, EnemyAt, ECC_Visibility, Query) || Hit.GetActor() == &Target;
            const double Separation = FVector::Dist2D(Ground.Location, EnemyAt);
            const double RangeError = Gunner ? FMath::Abs(Separation - 410.) : FMath::Abs(Separation - 100.);
            const double Score = (Clear ? 0 : 4500) + RangeError * 2 + PathToGround->GetPathLength() * .35;
            if (Score < BestScore) { BestScore = Score; OutPoint = Ground.Location; }
        }
    }
    return BestScore < MAX_dbl;
}

void ARogueliteDungeonVerification::LogUnreachedEnemies() const
{
    const int32 RoomId = Dungeon->GetActiveRoomId();
    if (!Dungeon->GetRooms().IsValidIndex(RoomId)) return;
    for (const auto& Foe : Dungeon->GetRooms()[RoomId].Enemies)
    {
        if (!Foe.IsValid() || !Foe->IsAlive()) continue;
        FVector Ground = FVector::ZeroVector;
        const bool Reachable = FindWalkableApproach(*Foe.Get(), Ground);
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_UNREACHED floor=%d room=%d wave=%d type=%d enemy=%s hp=%.1f airborne=%d visible=%d hero=%s foe=%s floor_goal=%s reachable=%d"),
            Dungeon->GetFloorNumber(), RoomId, Dungeon->GetWaveNumber(), int32(Foe->GetEnemyType()), *Foe->GetName(),
            Foe->GetHealth(), Foe->IsAirborneFoe(), PC->LineOfSightTo(Foe.Get()), *Player->GetActorLocation().ToCompactString(),
            *Foe->GetActorLocation().ToCompactString(), *Ground.ToCompactString(), Reachable);
    }
}

bool ARogueliteDungeonVerification::DriveDefense(ARogueliteEnemy& Target, float Distance, bool bClosingOnShooter)
{
    // Use visible warnings, airborne projectiles and the player's HUD to select
    // movement. Every dodge and counterattack goes through ordinary player input.
    const FVector Here = Player->GetActorLocation();
    const double Now = GetWorld()->GetTimeSeconds();
    const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
    const bool Gunner = Player->GetRole() == ERogueliteRole::Gunner;
    // A visible charge recovery is a safe chance to counter even with low
    // shields. Other warnings and live projectiles still take precedence.
    const bool FacingCharger = !Gunner && Target.GetEnemyType() == ERogueliteEnemyType::ForgeCharger;
    const bool CounterCharge = FacingCharger && Target.IsRecovering() &&
        Target.CanTakeCombatHit() && PC->LineOfSightTo(&Target);
    if (Player->GetShield() <= 1 && Player->GetHealth() <= Player->GetMaxHealth() * .80f)
        bRecoveringShield = true;
    if (Player->GetShield() >= FMath::Min(3.f, Player->GetMaxShield())) bRecoveringShield = false;
    FVector Escape = FVector::ZeroVector;
    bool Urgent = false;
    TArray<FVector, TInlineAllocator<16>> VisibleFoes;
    for (const auto& Foe : Room.Enemies)
    {
        if (!Foe.IsValid() || !Foe->IsAlive() || !PC->LineOfSightTo(Foe.Get())) continue;
        VisibleFoes.Add(Foe->GetActorLocation());
        if (!Foe->IsTelegraphing()) continue;
        // A lone shooter's visible windup is an opportunity to close the gap.
        // Its fired projectile still requests a sidestep below when it approaches.
        if (bClosingOnShooter && !bRecoveringShield) continue;
        const auto Type = Foe->GetEnemyType();
        const FVector From = Here - Foe->GetActorLocation();
        const FVector Axis = Foe->GetAttackDirection();
        const double Along = FVector::DotProduct(From, Axis);
        const bool Charge = Type == ERogueliteEnemyType::Runner || Type == ERogueliteEnemyType::ForgeCharger || Type == ERogueliteEnemyType::IronRam;
        // With shield available a blade user can commit a strike instead of
        // endlessly backing off from every ordinary windup in a group.
        if (!Gunner && !bRecoveringShield && Player->GetShield() >= 3 && !Charge &&
            !Foe->IsGuard() && !Foe->IsAirborneFoe() && !Foe->IsRanged() &&
            Distance <= Player->GetSwordRange() + 50) continue;
        FVector Out;
        if (Type == ERogueliteEnemyType::WindDiver)
        {
            Out = Here - Foe->GetTelegraphLocation();
            if (Out.Size2D() > 185) continue;
        }
        else if (!Gunner && Type == ERogueliteEnemyType::ForgeCharger)
        {
            // The committed strip includes round end caps. A fixed 120 cm
            // lateral cutoff used to send the player back into the charge.
            if (!Foe->IsPlayerThreatened(Here)) continue;
            Out = From - Axis * Along;
            if (Out.Size2D() < 20) Out = FVector(-Axis.Y, Axis.X, 0);
        }
        else if (Foe->IsRanged() || Charge || Foe->IsCleaveTelegraph())
        {
            Out = From - Axis * Along;
            const double Range = Foe->IsRanged() ? 1250 : (Charge ? 800 : 620);
            if (Along < -25 || Along > Range || Out.Size2D() > (Foe->IsCleaveTelegraph() ? 360 : 120)) continue;
            if (Out.Size2D() < 20) Out = FVector(-Axis.Y, Axis.X, 0);
        }
        else
        {
            Out = From;
            if (Out.Size2D() > (Foe->IsGuard() ? 355 : 230)) continue;
            if (!Gunner && !bRecoveringShield && !Foe->IsGuard())
            {
                // Circle across the edge of the swing, staying close enough
                // to counterattack with a short knife.
                FVector Side(-Axis.Y, Axis.X, 0);
                if (FVector::DotProduct(Side, From) < 0) Side *= -1;
                Out = Side + From.GetSafeNormal2D() * .35;
            }
        }
        Escape += Out.GetSafeNormal2D();
        Urgent |= (Foe->IsGuard() || Charge || Type == ERogueliteEnemyType::WindDiver || Player->GetShield() < 2)
            && Foe->GetAttackProgress() >= .66f;
    }
    for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
    {
        const FVector From = Here - It->GetActorLocation();
        const FVector Velocity = It->GetFlightVelocity();
        const double Arrival = FVector::DotProduct(From, Velocity) / FMath::Max(1.0, Velocity.SizeSquared());
        const FVector AtClosest = From - Velocity * Arrival;
        const double ReactionTime = bClosingOnShooter && !bRecoveringShield ? .25 : .52;
        if (Arrival <= 0 || Arrival > ReactionTime || AtClosest.Size2D() > 85 || FMath::Abs(AtClosest.Z) > 100 || !PC->LineOfSightTo(*It)) continue;
        FVector Side(-Velocity.Y, Velocity.X, 0);
        if (FVector::DotProduct(Side, From) < 0) Side *= -1;
        Escape += Side.GetSafeNormal2D() * 2;
        if (bClosingOnShooter && !bRecoveringShield && Distance > Player->GetSwordRange())
            Escape += (Target.GetActorLocation() - Here).GetSafeNormal2D() * 1.25;
        Urgent |= Arrival <= .23;
    }
    if (bRecoveringShield && !CounterCharge && Distance < 780 && PC->LineOfSightTo(&Target))
        Escape += (Here - Target.GetActorLocation()).GetSafeNormal2D();
    if (Escape.IsNearlyZero() && (CounterCharge || Now >= EvadeThrough)) return false;
    if (!Escape.IsNearlyZero())
    {
        const FVector Desired = Escape.GetSafeNormal2D();
        float BestScore = -MAX_flt;
        FVector Best = FVector::ZeroVector;
        FCollisionObjectQueryParams Geometry(ECC_WorldStatic);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(DefenseWalk), false, Player);
        const FVector Start = Here - FVector(0, 0, 10);
        for (int32 Index = 0; Index < 12; ++Index)
        {
            const FVector Dir = Desired.RotateAngleAxis(Index * 30.f, FVector::UpVector);
            const FVector End = Start + Dir * 260;
            if (FMath::Abs(End.X - Room.Center.X) > Room.HalfExtent.X - 80 ||
                FMath::Abs(End.Y - Room.Center.Y) > Room.HalfExtent.Y - 80) continue;
            FHitResult Wall;
            if (GetWorld()->SweepSingleByObjectType(Wall, Start, End, FQuat::Identity, Geometry, FCollisionShape::MakeSphere(32), Query)) continue;
            float Score = FVector::DotProduct(Dir, Desired) + .3f * FVector::DotProduct(Dir, EvasionDirection);
            for (const FVector& Foe : VisibleFoes)
                if (FVector::DistSquared2D(End, Foe) < FMath::Square(130.f))
                    Score -= 1;
            if (Score > BestScore) { Best = Dir; BestScore = Score; }
        }
        if (Best.IsNearlyZero()) return false;
        EvasionDirection = Best;
        EvadeThrough = Now + (bClosingOnShooter && !bRecoveringShield ? .06 : .18);
    }
    Key(EKeys::RightMouseButton, false);
    Move(EvasionDirection);
    // A dash uses the previous movement input. Turn first and spend stamina
    // once facing the chosen escape direction near the end of the warning.
    if (Urgent && !Player->IsDashing() && Player->GetStamina() >= 50 &&
        FVector::DotProduct(Player->GetLastMovementInputVector().GetSafeNormal2D(), EvasionDirection) > .80)
        Pulse(EKeys::LeftShift);
    const float Windup = Player->GetWeaponIndex() == 1 ? .02f : .2f;
    const FVector StrikeAt = Here + Player->GetVelocity() * Windup;
    const bool InReach = Distance < (Gunner ? 740.f : Player->GetSwordRange() - 4) &&
        (!FacingCharger || (!Urgent && !Player->IsDashing() &&
        FVector::Dist2D(StrikeAt, Target.GetActorLocation()) < Player->GetSwordRange() - 4));
    const bool CanHit = InReach && Player->GetCombatTarget() == &Target && PC->LineOfSightTo(&Target);
    if (Player->GetWeaponIndex() == 1)
        Key(EKeys::LeftMouseButton, CanHit && !Player->IsDashing());
    else if (CanHit && !Player->IsSwordSwinging() && !Player->IsReloading() && Player->GetAttackCooldownRemaining() <= .001f)
        Pulse(EKeys::LeftMouseButton);
    return true;
}
