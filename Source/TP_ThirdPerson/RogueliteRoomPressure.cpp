#include "RogueliteDungeon.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteEnemyTuningV8.h"
#include "RogueliteMVP.h"
#include "RogueliteHostileProjectile.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"

namespace
{
    bool CollectPressure()
    {
#if !UE_BUILD_SHIPPING
        static const bool bEnabled = FParse::Param(FCommandLine::Get(), TEXT("v8telemetry")) ||
            FParse::Param(FCommandLine::Get(), TEXT("pressureaudit"));
        return bEnabled;
#else
        return false;
#endif
    }

    bool HasDirectionalEscape(const ARoguelitePlayerCharacter& Player, const TArray<const ARogueliteEnemy*, TInlineAllocator<6>>& Foes)
    {
        // Reserve a clear, capsule-wide exit for a short sidestep. Project committed threat
        // directions around the player onto eight sectors, then test exits against cover.
        const FVector Here = Player.GetActorLocation();
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RoguePressureExit), false, &Player);
        const UCapsuleComponent* Capsule = Player.GetCapsuleComponent();
        const auto Shape = FCollisionShape::MakeCapsule(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight() - 2);
        for (int32 Sector = 0; Sector < 8; ++Sector)
        {
            const FVector Dir = FRotator(0, Sector * 45., 0).Vector();
            bool bThreatSide = false;
            for (const ARogueliteEnemy* Foe : Foes)
                if (FVector::DotProduct((Foe->GetActorLocation() - Here).GetSafeNormal2D(), Dir) > .707)
                {
                    bThreatSide = true;
                    break;
                }
            if (!bThreatSide && !Player.GetWorld()->SweepTestByChannel(Here, Here + Dir * 190., FQuat::Identity, ECC_Pawn, Shape, Query))
                return true;
        }
        return false;
    }

    bool BoltCanReachWalkableSpace(const ARogueliteHostileProjectile& Bolt, const ARoguelitePlayerCharacter& Player)
    {
        const FVector Start = Bolt.GetActorLocation(), Hero = Player.GetActorLocation();
        const double Horizon = FMath::Clamp(double(Bolt.GetLifeSpan()), 0., 1.);
        if (Horizon <= 0) return false;
        FVector End = Start + Bolt.GetFlightVelocity() * Horizon;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RoguePressureBolt), false, &Bolt);
        Query.AddIgnoredActor(Bolt.GetOwner());
        Query.AddIgnoredActor(&Player);
        FHitResult Block;
        if (Bolt.GetWorld()->SweepSingleByChannel(Block, Start, End, FQuat::Identity, ECC_Visibility,
            FCollisionShape::MakeSphere(ARogueliteHostileProjectile::Radius), Query)) End = Block.Location;
        const UCapsuleComponent* Capsule = Player.GetCapsuleComponent();
        const FVector Closest = FMath::ClosestPointOnSegment(Hero, Start, End);
        const float Reach = Player.GetCharacterMovement()->GetMaxSpeed() + Capsule->GetScaledCapsuleRadius() + ARogueliteHostileProjectile::Radius;
        if (FMath::Abs(Closest.Z - Hero.Z) > Capsule->GetScaledCapsuleHalfHeight() + ARogueliteHostileProjectile::Radius
            || FVector::DistSquared2D(Closest, Hero) > FMath::Square(Reach)) return false;
        // The one-second reach estimate must also be on the same side of blocking cover.
        return !Player.GetWorld()->LineTraceTestByChannel(Hero, Closest, ECC_Visibility, Query);
    }

    void CloseGap(double& Gap, double& LongGapSeconds)
    {
        if (Gap >= 3.) LongGapSeconds += Gap;
        Gap = 0.;
    }
}

int32 ARogueliteDungeon::LivingEnemyLimit(const FRogueliteRoom& Room) const
{
    if (!RogueV8::UseBehavior()) return Room.EnemyCount;
    return FloorNumber == 1 && Room.Id == 1 && Room.WaveNumber == 1 ? 6 : 6 + 2 * FMath::Clamp(FloorNumber, 1, 3);
}

void ARogueliteDungeon::LogHandoff(const FAttackRequest& Dive, const TCHAR* Event, const TCHAR* Reason) const
{
    if (!CollectPressure()) return;
    UE_LOG(LogTemp, Display, TEXT("V8_HANDOFF event=%s reason=%s floor=%d room=%d wave=%d diver=%s shooter=%s t=%.3f since=%.3f ready=%.3f deadline=%.3f"),
        Event, Reason, FloorNumber, ActiveRoomId, Rooms.IsValidIndex(ActiveRoomId) ? Rooms[ActiveRoomId].WaveNumber : -1,
        *GetNameSafe(Dive.Enemy.Get()), *GetNameSafe(Dive.ShortShot.Get()), GetWorld()->GetTimeSeconds(),
        Dive.Since, Dive.ShotReadyAt, Dive.ShotDeadline);
}

void ARogueliteDungeon::CancelHandoff(FAttackRequest& Dive, const TCHAR* Reason)
{
    if (!Dive.bAwaitingShortShot) return;
    LogHandoff(Dive, TEXT("cancel"), Reason);
    Dive.bAwaitingShortShot = false;
}

void ARogueliteDungeon::ConsiderShortShot(FAttackRequest& Dive, double Now, double Frame)
{
    // This is a single service-order exchange before either warning is shown.
    // The diver already has a real queue entry. Its original timestamp is retained.
    if (Frame > .05 || Dive.bTriedHandoff) return;
    float ShotWindup = 0;
    for (const auto& Other : Rooms[ActiveRoomId].Enemies)
    {
        double Ready = 0;
        if (!Other.IsValid() || !Other->GetNextShortShot(Ready, ShotWindup)) continue;
        const double Lead = Ready - Now;
        if (Lead < -Frame || Lead > .25) continue;
        // Only yield if the original order risks a one-second wait and the reverse
        // order fits both deadlines, including tick ordering and timer quantization.
        if (Now + Dive.Windup + Frame - Ready <= 1.
            || FMath::Max(Now, Ready) + ShotWindup + 4. * Frame > Dive.Since + .95) continue;
        if (!Dive.ShortShot.IsValid() || Ready < Dive.ShotReadyAt)
        {
            Dive.ShortShot = Other;
            Dive.ShotReadyAt = Ready;
        }
    }
    if (!Dive.ShortShot.IsValid()) return;
    Dive.ShotDeadline = FMath::Max(Now, Dive.ShotReadyAt) + 2. * Frame;
    Dive.bTriedHandoff = Dive.bAwaitingShortShot = true;
    LogHandoff(Dive, TEXT("plan"), TEXT("RepeatShotDue"));
}

bool ARogueliteDungeon::TryStartEnemyAttack(ARogueliteEnemy* Enemy, float WindupSeconds, float ActiveSeconds)
{
    if (!IsEnemyActiveForPlayer(Enemy)) return false;
    if (!RogueV8::UseBehavior() && !CollectPressure()) return true;
    const FRogueliteRoom& Room = Rooms[ActiveRoomId];
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 Budget = FloorNumber == 1 && Room.Id == 1 && Room.WaveNumber == 1 ? 2 : 2 + FMath::Clamp(FloorNumber, 1, 3);
    const bool bTeachDive = FloorNumber == 1 && Room.Id == 1 && Room.WaveNumber == 2 && !bDiveTutorialShown;
    AttackReservations.RemoveAll([Now](const FAttackReservation& Slot)
    {
        return !Slot.Enemy.IsValid() || !Slot.Enemy->IsAlive()
            // A long frame may cross the nominal deadline before a real
            // release or the last swept movement sample. Preserve that cost.
            || (Slot.bReleased ? Now >= Slot.ExpiresAt && !Slot.Enemy->HasActiveHazard()
                               : Now > Slot.ReleaseAt + 2. && !Slot.Enemy->HasVisibleWarning());
    });
    AttackQueue.RemoveAll([this](FAttackRequest& R)
    {
        const bool bStale = !R.Enemy.IsValid() || !R.Enemy->IsAlive() || GFrameCounter - R.Frame > 1;
        if (bStale) CancelHandoff(R, TEXT("DiveRequestExpired"));
        return bStale;
    });
    auto* Request = AttackQueue.FindByPredicate([Enemy](const FAttackRequest& R){ return R.Enemy.Get() == Enemy; });
    if (!Request)
    {
        Request = &AttackQueue.AddDefaulted_GetRef();
        Request->Enemy = Enemy;
        Request->Since = Now;
    }
    Request->Windup = WindupSeconds;
    Request->Frame = GFrameCounter;

    int32 Used = 0, Ranged = 0, Heavy = 0, GroundPoints = 0;
    bool bExclusive = false;
    for (const FAttackReservation& Slot : AttackReservations)
    {
        Used += Slot.Cost;
        GroundPoints += Slot.bRanged ? 0 : Slot.Cost;
        Ranged += Slot.bRanged;
        Heavy += Slot.Cost > 1;
        bExclusive |= Slot.bExclusive;
    }
    bool bDiveReady = bTeachDive && AttackQueue.ContainsByPredicate([](const FAttackRequest& R)
        { return R.Enemy->GetEnemyType() == ERogueliteEnemyType::WindDiver; });
    // Timer callbacks execute on frame boundaries. Reserve a frame of tolerance before
    // displaying warnings, so a small late callback does not collapse the release spacing.
    const double Spacing = .18 + FMath::Clamp(double(GetWorld()->GetDeltaSeconds()) * 2., .016, .10);
    auto CanGrant = [&](const FAttackRequest& R)
    {
        const ARogueliteEnemy& Foe = *R.Enemy.Get();
        if (bExclusive || (bDiveReady && (Foe.GetEnemyType() != ERogueliteEnemyType::WindDiver || Used > 0))) return false;
        const int32 Cost = RogueEnemyV8::AttackCost(Foe.GetEnemyType());
        if (Used + Cost > Budget || (Cost > 1 && Heavy > 0)) return false;
        if ((Foe.IsRanged() || Foe.IsAirborneFoe()) && Ranged >= (FloorNumber == 1 ? 1 : 2)) return false;
        const double Release = Now + R.Windup;
        if (Release - LastAttackRelease < Spacing) return false;
        for (const FAttackReservation& Slot : AttackReservations)
            if (Slot.Enemy.Get() == &Foe || FMath::Abs(Slot.ReleaseAt - Release) < Spacing) return false;
        if (FloorNumber >= 3 && Used > 0)
        {
            const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
            TArray<const ARogueliteEnemy*, TInlineAllocator<6>> Threats{&Foe};
            for (const FAttackReservation& Slot : AttackReservations) Threats.Add(Slot.Enemy.Get());
            if (Player && !HasDirectionalEscape(*Player, Threats)) return false;
        }
        return true;
    };
    if (RogueV8::UseBehavior())
    {
        FAttackRequest& Head = AttackQueue[0];
        const double Frame = FMath::Max(.001, double(GetWorld()->GetDeltaSeconds()));
        if (Head.bAwaitingShortShot)
        {
            double Ready = 0;
            float ShotWindup = 0;
            if (Now > Head.ShotDeadline) CancelHandoff(Head, TEXT("ReadyDeadline"));
            else if (!Head.ShortShot.IsValid() || !Head.ShortShot->GetNextShortShot(Ready, ShotWindup)
                || FMath::Abs(Ready - Head.ShotReadyAt) > .001) CancelHandoff(Head, TEXT("ShotUnavailable"));
        }
        else if (Request == &Head && AttackQueue.Num() == 1 && AttackReservations.IsEmpty()
            && FloorNumber == 1 && !bTeachDive && Enemy->GetEnemyType() == ERogueliteEnemyType::WindDiver && CanGrant(Head))
        {
            ConsiderShortShot(Head, Now, Frame);
        }
        auto CanTakeTurn = [&](const FAttackRequest& R)
        {
            const bool bProtectShot = Head.bAwaitingShortShot && R.Enemy != Head.ShortShot;
            const bool bReturnToDive = Head.ShotGrantedAt >= 0 && &R != &Head;
            if (bProtectShot || bReturnToDive)
            {
                const ARogueliteEnemy& Foe = *R.Enemy.Get();
                const int32 Cost = RogueEnemyV8::AttackCost(Foe.GetEnemyType());
                const int32 DiveCost = RogueEnemyV8::AttackCost(ERogueliteEnemyType::WindDiver);
                if (Foe.IsRanged() || Foe.IsAirborneFoe() || Cost > 1 || GroundPoints + Cost + DiveCost > Budget) return false;
                // Allow independent light melee without consuming the returning diver's
                // capacity or promising a release that would collide with either ally.
                const double ShotStart = bProtectShot ? Head.ShotReadyAt : Head.ShotGrantedAt;
                const double ShotRelease = ShotStart + RogueEnemyV8::Attack(ERogueliteEnemyType::Shooter).Windup;
                const double DiveRelease = FMath::Max(Now, ShotRelease) + Head.Windup;
                if (FMath::Abs(Now + R.Windup - ShotRelease) < Spacing + 2. * Frame
                    || FMath::Abs(Now + R.Windup - DiveRelease) < Spacing + 2. * Frame) return false;
            }
            return CanGrant(R);
        };
        for (const FAttackRequest& R : AttackQueue)
        {
            if (R.Enemy.Get() == Enemy) break;
            if (R.bAwaitingShortShot && R.ShortShot.Get() == Enemy) continue;
            // Give long-waiting heavy/ranged attacks a chance to drain current slots.
            if ((!bDiveReady && Now - R.Since > .7) || CanTakeTurn(R))
            {
                Request->bBudgetBlocked = true;
                return false;
            }
        }
        if (!CanTakeTurn(*Request))
        {
            Request->bBudgetBlocked = true;
            return false;
        }
        if (Head.bAwaitingShortShot && Head.ShortShot.Get() == Enemy)
        {
            LogHandoff(Head, TEXT("shot"), TEXT("Granted"));
            Head.bAwaitingShortShot = false;
            Head.ShotGrantedAt = Now;
        }
        if (Request->bTriedHandoff) LogHandoff(*Request, TEXT("diver"), TEXT("Granted"));
    }

    const double Wait = Now - Request->Since;
    const bool bBlocked = Request->bBudgetBlocked;
    AttackQueue.RemoveAll([Enemy](const FAttackRequest& R){ return R.Enemy.Get() == Enemy; });
    FAttackReservation& Slot = AttackReservations.AddDefaulted_GetRef();
    Slot.Enemy = Enemy;
    Slot.Cost = RogueEnemyV8::AttackCost(Enemy->GetEnemyType());
    Slot.bRanged = Enemy->IsRanged() || Enemy->IsAirborneFoe();
    Slot.bExclusive = RogueV8::UseBehavior() && bDiveReady && Enemy->GetEnemyType() == ERogueliteEnemyType::WindDiver;
    Slot.ReleaseAt = Now + WindupSeconds;
    Slot.ExpiresAt = Slot.ReleaseAt + FMath::Max(.001f, ActiveSeconds);
    if (Slot.bExclusive) bDiveTutorialShown = true;
    if (Pressure.Start >= 0)
    {
        ++Pressure.Starts;
        Pressure.PeakBudget = FMath::Max(Pressure.PeakBudget, Used + Slot.Cost);
        Pressure.WaitTimes.Add(float(Wait));
        if (!bBlocked) Pressure.UnblockedWaits.Add(float(Wait));
        Pressure.EligibleSeconds.FindOrAdd(Enemy->GetFName()) += GetWorld()->GetDeltaSeconds();
        UE_LOG(LogTemp, Display, TEXT("V8_ATTACK event=start floor=%d room=%d wave=%d enemy=%s type=%d t=%.3f release=%.3f budget=%d limit=%d wait=%.3f blocked=%d exclusive=%d"),
            FloorNumber, Room.Id, Room.WaveNumber, *Enemy->GetName(), int32(Enemy->GetEnemyType()), Now, Slot.ReleaseAt,
            Used + Slot.Cost, Budget, Wait, int32(bBlocked), int32(Slot.bExclusive));
    }
    return true;
}

void ARogueliteDungeon::CancelEnemyAttack(ARogueliteEnemy* Enemy)
{
    if (!AttackQueue.IsEmpty() && (AttackQueue[0].Enemy.Get() == Enemy || AttackQueue[0].ShortShot.Get() == Enemy))
        CancelHandoff(AttackQueue[0], TEXT("EnemyCancelled"));
    AttackReservations.RemoveAll([Enemy](const FAttackReservation& Slot){ return Slot.Enemy.Get() == Enemy; });
    AttackQueue.RemoveAll([Enemy](const FAttackRequest& Request){ return Request.Enemy.Get() == Enemy; });
}

bool ARogueliteEnemy::IsOffensiveAction() const
{
    if (bTrainingDummy || bDead || IsDevice()) return false;
    switch (Pattern)
    {
    case EPattern::Ward: case EPattern::Banner: case EPattern::Fog: case EPattern::Repair: return false;
    case EPattern::Step: return EnemyType == ERogueliteEnemyType::ZeroCore;
    default: return true;
    }
}

void ARogueliteEnemy::RecordOffensiveWarning() const
{
    // Reservation precedes action selection. Measure the warning after the
    // actual move has been chosen, especially for mixed melee/ranged bosses.
    if (!bAttackReserved || !IsOffensiveAction()) return;
    auto* Dungeon = GetCombatDungeon();
    if (!Dungeon || Dungeon->Pressure.Start < 0) return;
    auto& Sample = Dungeon->Pressure;
    const double Elapsed = GetWorld()->GetTimeSeconds() - Sample.Start;
    if (Sample.FirstThreat < 0) Sample.FirstThreat = Elapsed;
    const bool bContact = (Pattern == EPattern::None && !IsRay()) ||
        Pattern == EPattern::Leg || Pattern == EPattern::Emerge || Pattern == EPattern::Roll;
    if (bContact && Sample.FirstMelee < 0) Sample.FirstMelee = Elapsed;
}

void ARogueliteEnemy::RecordProjectileLaunch() const
{
    if (!bAttackReserved || !bReleaseRecorded || bTrainingDummy) return;
    auto* Dungeon = GetCombatDungeon();
    if (!Dungeon || Dungeon->Pressure.Start < 0 || Dungeon->Pressure.FirstShot >= 0) return;
    Dungeon->Pressure.FirstShot = GetWorld()->GetTimeSeconds() - Dungeon->Pressure.Start;
}

void ARogueliteDungeon::RecordEnemyRelease(ARogueliteEnemy* Enemy)
{
    if (!IsEnemyActiveForPlayer(Enemy)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    for (FAttackReservation& Slot : AttackReservations)
    {
        if (Slot.Enemy.Get() != Enemy || Slot.bReleased) continue;
        Slot.ExpiresAt = Now + FMath::Max(.001, Slot.ExpiresAt - Slot.ReleaseAt);
        Slot.ReleaseAt = Now;
        Slot.bReleased = true;
        break;
    }
    if (Pressure.Start >= 0)
    {
        ++Pressure.Releases;
        UE_LOG(LogTemp, Display, TEXT("V8_ATTACK event=release floor=%d room=%d wave=%d enemy=%s type=%d t=%.3f spacing=%.3f"),
            FloorNumber, ActiveRoomId, Rooms[ActiveRoomId].WaveNumber, *Enemy->GetName(), int32(Enemy->GetEnemyType()),
            Now, LastAttackRelease < 0 ? -1. : Now - LastAttackRelease);
    }
    LastAttackRelease = Now;
}

void ARogueliteDungeon::RecordEnemyGate(ARogueliteEnemy* Enemy, FName Reason, float Dt)
{
    if (!Enemy || Dt <= 0) return;
    static const FName Budget(TEXT("Budget"));
    // Path is an additional diagnostic from movement and can accompany a legal Budget
    // wait in the same tick. Only an actual eligibility failure forfeits queue seniority.
    if (Reason != Budget && Reason != TEXT("Path"))
    {
        if (!AttackQueue.IsEmpty() && AttackQueue[0].Enemy.Get() == Enemy)
            CancelHandoff(AttackQueue[0], TEXT("DiveNoLongerEligible"));
        AttackQueue.RemoveAll([Enemy](const FAttackRequest& R){ return R.Enemy.Get() == Enemy; });
    }
    if (Pressure.Start < 0 || !IsEnemyActiveForPlayer(Enemy)) return;
    if (Reason == Budget) Pressure.EligibleSeconds.FindOrAdd(Enemy->GetFName()) += Dt;
    Pressure.EnemyGates.FindOrAdd(Enemy->GetFName()).FindOrAdd(Reason) += Dt;
}

void ARogueliteDungeon::BeginPressureSample(const FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player)
{
    if (!AttackQueue.IsEmpty()) CancelHandoff(AttackQueue[0], TEXT("WaveChanged"));
    AttackReservations.Reset();
    AttackQueue.Reset();
    LastAttackRelease = -100.;
    if (!CollectPressure() || !Player) return;
    Pressure = FPressureSample();
    Pressure.Start = GetWorld()->GetTimeSeconds();
    Pressure.PeakAlive = GetAliveEnemyCount(Room.Id);
    Pressure.KillsAtStart = Mode->GetKillCount();
    Pressure.EnterLevel = Player->GetLevel();
    Pressure.PassiveAtStart = Player->GetPassiveShieldRestored();
    Pressure.RouteAtStart = Player->GetRouteShieldRestored();
    Pressure.LevelAtStart = Player->GetLevelShieldRestored();
    Pressure.GuardedAtStart = Player->GetGuardedHitCount();
    for (const auto& Foe : Room.Enemies)
        if (Foe.IsValid()) Pressure.SpawnPositions.Add(Foe->GetFName(), Foe->GetActorLocation());
    Player->OnDamageReceived.RemoveAll(this);
    Player->OnDamageReceived.AddUObject(this, &ARogueliteDungeon::RecordPressureDamage);
    UE_LOG(LogTemp, Display, TEXT("V8_PRESSURE event=begin profile=%s seed=%d floor=%d room=%d wave=%d t=%.3f planned=%d cap=%d"),
        RogueV8::ProfileName(), RunSeed, FloorNumber, Room.Id, Room.WaveNumber, Pressure.Start, Room.EnemyCount, LivingEnemyLimit(Room));
}

void ARogueliteDungeon::TickPressureSample(const FRogueliteRoom& Room, ARoguelitePlayerCharacter* Player, float Dt)
{
    if (Pressure.Start < 0 || Dt <= 0) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const int32 Alive = GetAliveEnemyCount(Room.Id);
    Pressure.PeakAlive = FMath::Max(Pressure.PeakAlive, Alive);
    bool bWarning = false;
    bool bTutorial = false;
    for (const FAttackReservation& Slot : AttackReservations)
    {
        if (!Slot.Enemy.IsValid() || !Slot.Enemy->IsAlive()
            || (Slot.bReleased ? Now >= Slot.ExpiresAt && !Slot.Enemy->HasActiveHazard()
                               : Now > Slot.ReleaseAt + 2. && !Slot.Enemy->HasVisibleWarning())) continue;
        // Count active area/charge hazards even when their caster is ranged.
        // A harmless sidestep or support channel should not mask a long gap.
        bWarning |= (!Slot.bReleased && Slot.Enemy->IsOffensiveAction()) || Slot.Enemy->HasActiveHazard();
        bTutorial |= Slot.bExclusive;
    }
    ++Pressure.Frames;
    Pressure.FrameWallSeconds += FApp::GetDeltaTime();
    if (!Alive || bTutorial) { CloseGap(Pressure.Gap, Pressure.LongGapSeconds); return; }
    Pressure.CombatSeconds += Dt;
    for (const auto& Enemy : Room.Enemies)
    {
        if (!Enemy.IsValid() || !Enemy->IsAlive()) continue;
        const FName Name = Enemy->GetFName();
        Pressure.ObservedSeconds.FindOrAdd(Name) += Dt;
        bWarning |= Enemy->HasVisibleWarning() && Enemy->IsOffensiveAction();
        if (Pressure.FirstPursuit >= 0) continue;
        const FVector Here = Enemy->GetActorLocation();
        if (const auto* Spawn = Pressure.SpawnPositions.Find(Name))
        {
            if (FVector::DistSquared2D(Here, *Spawn) >= FMath::Square(3.)) Pressure.FirstPursuit = Now - Pressure.Start;
        }
        else Pressure.SpawnPositions.Add(Name, Here);
    }
    bool bBolt = false;
    for (TActorIterator<ARogueliteHostileProjectile> Bolt(GetWorld()); Bolt; ++Bolt)
        if (!Bolt->IsActorBeingDestroyed() && BoltCanReachWalkableSpace(**Bolt, *Player)) { bBolt = true; break; }
    if (bBolt && Pressure.FirstBoltReach < 0) Pressure.FirstBoltReach = Now - Pressure.Start;
    if ((bWarning || bBolt) && Pressure.FirstThreat < 0) Pressure.FirstThreat = Now - Pressure.Start;
    if (bWarning || bBolt) CloseGap(Pressure.Gap, Pressure.LongGapSeconds);
    else Pressure.Gap += Dt;
}

void ARogueliteDungeon::RecordPressureDamage(float Absorbed, float Lost)
{
    if (Pressure.Start < 0 || Absorbed + Lost <= 0) return;
    const double Now = GetWorld()->GetTimeSeconds();
    ++Pressure.Hits;
    if (Pressure.FirstHit < 0) Pressure.FirstHit = Now - Pressure.Start;
    Pressure.ShieldLost += Absorbed;
    Pressure.HealthLost += Lost;
    Pressure.RecentDamage.RemoveAll([Now](const TPair<double,float>& Hit){ return Now - Hit.Key >= .50; });
    Pressure.RecentDamage.Emplace(Now, Absorbed + Lost);
    double Sum = 0.;
    for (const auto& Hit : Pressure.RecentDamage) Sum += Hit.Value;
    Pressure.PeakHalfSecondDamage = FMath::Max(Pressure.PeakHalfSecondDamage, Sum);
    // EndRun pauses the world in the same damage callback, so a later dungeon tick is
    // not guaranteed. Include the lethal hit before closing this censored wave sample.
    const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (Player && Player->GetHealth() <= 0 && Rooms.IsValidIndex(ActiveRoomId))
        FinishPressureSample(Rooms[ActiveRoomId], TEXT("Defeat"));
}

void ARogueliteDungeon::FinishPressureSample(const FRogueliteRoom& Room, const TCHAR* Reason)
{
    if (!AttackQueue.IsEmpty()) CancelHandoff(AttackQueue[0], TEXT("WaveFinished"));
    AttackQueue.Reset();
    AttackReservations.Reset();
    if (Pressure.Start < 0) return;
    CloseGap(Pressure.Gap, Pressure.LongGapSeconds);
    Pressure.WaitTimes.Sort();
    Pressure.UnblockedWaits.Sort();
    const int32 N = Pressure.WaitTimes.Num();
    const int32 U = Pressure.UnblockedWaits.Num();
    const double PerMinute = Pressure.CombatSeconds > 0 ? 60. / Pressure.CombatSeconds : 0.;
    const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    UE_LOG(LogTemp, Display, TEXT("V8_PRESSURE event=end profile=%s seed=%d floor=%d room=%d wave=%d reason=%s role=%d weapon=%d route=%d level=%d kills=%d elapsed=%.3f combat=%.3f gap3=%.3f gapRatio=%.4f firstThreat=%.3f firstMelee=%.3f firstShot=%.3f firstBoltReach=%.3f firstHit=%.3f starts=%d releases=%d hits=%d startsPerMin=%.2f releasesPerMin=%.2f hitsPerMin=%.2f shieldLost=%.2f hpLost=%.2f passive=%.2f routeShield=%.2f levelShield=%.2f guarded=%d peakHalfSecond=%.2f peakBudget=%d peakAlive=%d waitP95=%.3f waitMax=%.3f fps=%.1f"),
        RogueV8::ProfileName(), RunSeed, FloorNumber, Room.Id, Room.WaveNumber, Reason, Player ? int32(Player->GetRole()) : -1,
        Player ? Player->GetWeaponIndex() : -1, Player ? int32(Player->GetRoute()) : -1, Pressure.EnterLevel,
        Mode ? Mode->GetKillCount() - Pressure.KillsAtStart : 0, GetWorld()->GetTimeSeconds() - Pressure.Start,
        Pressure.CombatSeconds, Pressure.LongGapSeconds, Pressure.LongGapSeconds * PerMinute / 60, Pressure.FirstThreat,
        Pressure.FirstMelee, Pressure.FirstShot, Pressure.FirstBoltReach, Pressure.FirstHit, Pressure.Starts, Pressure.Releases, Pressure.Hits,
        Pressure.Starts * PerMinute, Pressure.Releases * PerMinute, Pressure.Hits * PerMinute, Pressure.ShieldLost, Pressure.HealthLost,
        Player ? Player->GetPassiveShieldRestored() - Pressure.PassiveAtStart : 0., Player ? Player->GetRouteShieldRestored() - Pressure.RouteAtStart : 0.,
        Player ? Player->GetLevelShieldRestored() - Pressure.LevelAtStart : 0., Player ? Player->GetGuardedHitCount() - Pressure.GuardedAtStart : 0,
        Pressure.PeakHalfSecondDamage, Pressure.PeakBudget, Pressure.PeakAlive,
        N ? Pressure.WaitTimes[FMath::CeilToInt(.95f * N) - 1] : -1.f, N ? Pressure.WaitTimes.Last() : -1.f,
        Pressure.FrameWallSeconds > 0. ? Pressure.Frames / Pressure.FrameWallSeconds : 0.);
    UE_LOG(LogTemp, Display, TEXT("V8_PRESSURE event=eligibility floor=%d room=%d wave=%d firstMovement=%.3f unblockedP95=%.3f granted=%d"),
        FloorNumber, Room.Id, Room.WaveNumber, Pressure.FirstPursuit, U ? Pressure.UnblockedWaits[FMath::CeilToInt(.95f * U) - 1] : -1.f, N);
    for (const auto& Entry : Pressure.EnemyGates)
    {
        const double Total = Pressure.ObservedSeconds.FindRef(Entry.Key);
        UE_LOG(LogTemp, Display, TEXT("V8_GATE floor=%d room=%d wave=%d enemy=%s reason=Eligible seconds=%.3f observed=%.3f"),
            FloorNumber, Room.Id, Room.WaveNumber, *Entry.Key.ToString(), Pressure.EligibleSeconds.FindRef(Entry.Key), Total);
        for (const auto& Gate : Entry.Value)
            UE_LOG(LogTemp, Display, TEXT("V8_GATE floor=%d room=%d wave=%d enemy=%s reason=%s seconds=%.3f share=%.4f"),
                FloorNumber, Room.Id, Room.WaveNumber, *Entry.Key.ToString(), *Gate.Key.ToString(), Gate.Value, Total > 0. ? Gate.Value / Total : 0.);
    }
    Pressure.Start = -1.;
}
