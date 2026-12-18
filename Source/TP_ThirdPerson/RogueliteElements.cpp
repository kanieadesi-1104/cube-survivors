#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "Engine/World.h"
#include "EngineUtils.h"

TArray<ARogueliteEnemy*> ARoguelitePlayerCharacter::NearbyTargets(const FVector& From, const ARogueliteEnemy* Ignore, float Range) const
{
    TArray<ARogueliteEnemy*> Candidates;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RogueChainTrace), false, this);
    if (Ignore) Query.AddIgnoredActor(Ignore);
    const bool bPractice = Ignore && Ignore->IsTrainingDummy();
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
    {
        ARogueliteEnemy* Other = *It;
        if (Other == Ignore || Other->IsDevice() || Other->IsTrainingDummy() != bPractice || !IsValidCombatEnemy(Other) ||
            !Other->CanTakeCombatHit() || FVector::DistSquared(From, Other->GetActorLocation()) > FMath::Square(Range)) continue;
        FHitResult Obstruction;
        if (!GetWorld()->LineTraceSingleByChannel(Obstruction, From, Other->GetActorLocation(), ECC_Visibility, Query) ||
            Obstruction.GetActor() == Other) Candidates.Add(Other);
    }
    Candidates.Sort([From](const ARogueliteEnemy& A, const ARogueliteEnemy& B)
    {
        const double D1 = FVector::DistSquared(From, A.GetActorLocation());
        const double D2 = FVector::DistSquared(From, B.GetActorLocation());
        return D1 == D2 ? A.GetFName().LexicalLess(B.GetFName()) : D1 < D2;
    });
    return Candidates;
}

float ARoguelitePlayerCharacter::RecordTraining(ARogueliteEnemy* Enemy, float Damage, float Stagger, bool bDirect)
{
    if (!Enemy->IsTrainingDummy() || Enemy->IsDevice() || !Enemy->CanTakeCombatHit()) return 0;
    Enemy->AdjustPracticeHit(this, Damage, Stagger);
    if (Damage <= 0.f) return 0;
    // Secondary effects contribute damage, not extra direct contacts.
    // Stray burn ticks after a loadout change cannot begin a new series.
    const float Now = CombatTime();
    if (!Combat.TrainingTarget.IsValid() || Now >= Combat.TrainingVisibleUntil ||
        (bDirect && Combat.TrainingContacts.IsEmpty() && Combat.TrainingTarget.Get() != Enemy))
    {
        if (!bDirect) return 0;
        Combat.TrainingTarget = Enemy;
        Combat.TrainingDamage = Combat.TrainingStagger = Combat.TrainingPrimaryDamage = 0;
        Combat.TrainingHits = Combat.PracticeReactions = 0;
    }
    Combat.TrainingContacts.Add(Enemy);
    Combat.TrainingSpread = Combat.TrainingContacts.Num();
    Combat.TrainingDamage += Damage;
    if (Combat.TrainingTarget.Get() == Enemy) Combat.TrainingPrimaryDamage += Damage;
    Combat.TrainingStagger += Stagger;
    if (bDirect) ++Combat.TrainingHits;
    Combat.TrainingVisibleUntil = Now + 4.f;
    return Damage;
}

void ARoguelitePlayerCharacter::BeginWeaponStrike(const FVector& Origin)
{
    ++AttackSequence;
    Combat.Strike = {};
    Combat.Strike.Origin = Origin;
    Combat.TrainingContacts.Reset();
    Combat.Strike.bRecorded = Combat.bRoomActive;
    if (Combat.Strike.bRecorded) ++Combat.Weapons[WeaponIndex].Attempts;
}

FString ARoguelitePlayerCharacter::GetTrainingReadout() const
{
    if (!Combat.TrainingTarget.IsValid() || CombatTime() >= Combat.TrainingVisibleUntil) return {};
    return FString::Printf(TEXT("靶 %d 击　首靶 %.1f　合计 %.1f　波及 %d　失衡 %.0f　反应 %d"),
        Combat.TrainingHits, Combat.TrainingPrimaryDamage, Combat.TrainingDamage,
        Combat.TrainingSpread, Combat.TrainingStagger, Combat.PracticeReactions);
}

void ARoguelitePlayerCharacter::AfterDirectHit(ARogueliteEnemy* Enemy, bool bWeapon)
{
    if (Enemy->IsTrainingDummy() || Enemy->IsDevice() || Combat.Kills.Contains(Enemy)) return;
    if (bWeapon) ChargeBurst(1, true);
    if (Enemy->IsAlive()) return;
    Combat.Kills.Add(Enemy);
    if (!Enemy->IsGuard()) ChargeBurst(Enemy->IsElite() ? 5 : 1);
    const float Now = CombatTime();
    if (bWeapon && WeaponIndex >= 3 && IsBurstActive() && Now >= Combat.BurstAmmoAt)
    {
        MagazineAmmo = FMath::Min(MagazineCapacity, MagazineAmmo + 1);
        Combat.BurstAmmoAt = Now + .5f;
    }
    const FRogueTargetEffects* Status = Combat.Targets.Find(Enemy);
    if (Status && Status->BurnTicks && GetCircuitRank(1) && Now >= Combat.CinderAt)
    {
        Combat.CinderAt = Now + 3.f;
        const FVector Center = Enemy->GetActorLocation();
        ARoguelitePresentation::Pulse(GetWorld(), Center - FVector(0, 0, 55), 200, FLinearColor(1.f, .31f, .08f), .15f);
        for (ARogueliteEnemy* Other : NearbyTargets(Center, Enemy, 200.f))
            SecondaryHit(Other, CircuitValue(1, 8, 12), 0, 0, ERogueSecondary::Cinder);
    }
}

// All secondary effects terminate here. In particular, a ricochet/DoT kill
// cannot feed charge, counters, a second reaction, or another explosion.
void ARoguelitePlayerCharacter::SecondaryHit(ARogueliteEnemy* Enemy, float Damage, int32 Element, float Stagger, ERogueSecondary Source)
{
    if (!IsValid(Enemy) || !Enemy->IsAlive() || Enemy->IsDevice() || !Enemy->CanTakeCombatHit()) return;
    const float Adjusted = Damage * (Element >= 0 ? Enemy->ElementScale(Element) : 1.f);
    if (Enemy->IsTrainingDummy() && RecordTraining(Enemy, Adjusted, Stagger, false) <= 0.f) return;
    const float Before = Enemy->GetHealth() + Enemy->GetBarrier();
    {
        TGuardValue<bool> NonWeapon(Combat.bSecondary, true);
        Enemy->ReceiveDamage(Adjusted, this);
    }
    if (!Enemy->IsTrainingDummy())
    {
        const float Loss = FMath::Max(0.f, Before - Enemy->GetHealth() - Enemy->GetBarrier());
        Combat.SecondaryDamage += Loss;
        Combat.SecondaryBySource[int32(Source)] += Loss;
    }
    if (Stagger > 0 && Enemy->IsAlive()) Enemy->AddStagger(Stagger);
}

float ARoguelitePlayerCharacter::GetWeaponStagger() const
{
    static constexpr float Impact[] = {20, 3, 12, 6, 2, 10};
    float Amount = IsForm(0, 1) ? 10.f : Impact[WeaponIndex];
    if (IsForm(4, 2) && Combat.FiringSince >= 0 && CombatTime() - Combat.FiringSince >= .8f) Amount *= 1.4f;
    if (Combat.CounterUntil > CombatTime()) Amount *= 1.3f;
    return Amount;
}

void ARoguelitePlayerCharacter::DirectHit(ARogueliteEnemy* Enemy, float Scale, bool bHeadshot)
{
    if (!IsValid(Enemy) || !Enemy->CanTakeCombatHit()) return;
    const float Now = CombatTime();
    LastHitDamage = DirectDamage(Enemy) * Scale;
    if (Enemy->IsDevice())
    {
        Enemy->ReceiveDamage(LastHitDamage, this);
        return;
    }

    float Stagger = GetWeaponStagger();
    FRogueTargetEffects& Effects = Combat.Targets.FindOrAdd(Enemy);
    if (IsForm(0, 2) && Enemy->IsHeavy() && !Effects.bWallBroken)
    {
        Stagger *= 1.5f;
        Effects.bWallBroken = true;
    }
    if (Effects.WetUntil > Now) Stagger *= 1.f + CircuitValue(6, .15f, .25f);
    if (Combat.CounterUntil > Now) Combat.CounterUntil = -1;
    if (Combat.Relic == 9)
    {
        if (Combat.RivetTarget.Get() != Enemy) Combat.RivetHits = 0;
        Combat.RivetTarget = Enemy;
        if (++Combat.RivetHits >= 6) { Combat.RivetHits = 0; Stagger *= 1.3f; }
    }
    if (IsForm(1, 2))
    {
        if (Combat.BreachTarget.Get() != Enemy) Combat.BreachHits = 0;
        Combat.BreachTarget = Enemy;
        if (++Combat.BreachHits == 6)
        {
            Combat.BreachHits = 0;
            Effects.BreachUntil = Now + 3.f;
            SetCombatFeedback(TEXT("裂甲 · 直击伤害 +12%"));
        }
    }
    if (!Enemy->IsTrainingDummy() && Combat.PhaseUntil > Now) { Combat.PhaseUntil = -1; Combat.PhaseAt = Now + 3.f; }
    // The readout predicts the target's armor. Pass the unmodified hit
    // onward so the target can apply its own mitigation exactly once.
    const float Incoming = LastHitDamage;
    if (Enemy->IsTrainingDummy())
    {
        LastHitDamage = RecordTraining(Enemy, Incoming, Stagger);
        if (LastHitDamage <= 0.f) return;
    }
    const FVector ImpactAt = Enemy->GetActorLocation();
    const float Before = Enemy->GetHealth() + Enemy->GetBarrier();
    Enemy->ReceiveDamage(Incoming, this);
    if (!Enemy->IsTrainingDummy())
    {
        LastHitDamage = FMath::Max(0.f, Before - Enemy->GetHealth() - Enemy->GetBarrier());
        Combat.WeaponDamage += LastHitDamage;
        if (bHeadshot) Combat.HeadshotDamage += LastHitDamage;
        if (Combat.Strike.bRecorded)
        {
            auto& Record = Combat.Weapons[WeaponIndex];
            if (!Combat.Strike.bLanded) ++Record.Landed;
            Combat.Strike.bLanded = true;
            Record.Damage += LastHitDamage;
            if (bHeadshot) ++Record.Headshots;
        }
    }
    if (Enemy->IsAlive()) Enemy->AddStagger(Stagger);
    AfterDirectHit(Enemy, true);

    // The first *valid* contact consumes an infusion. Every target hit by
    // this attack shares the same element and the same three-target budget.
    ResolveElements(Enemy);
    if (Enemy->IsTrainingDummy()) return;
    if (Combat.FurnaceUntil > Now)
    {
        Combat.FurnaceUntil = -1;
        SecondaryHit(Enemy, CircuitValue(3, 6, 10), 0, 0, ERogueSecondary::Furnace);
    }
    if (bHeadshot && bManualAiming && GetCircuitRank(10)) Combat.BatteryUntil = Now + 4.f;
    if (GetCircuitRank(9) || (WeaponIndex >= 3 && Combat.bRoomActive))
    {
        for (auto It = Combat.ArcHits.CreateIterator(); It; ++It)
            if (It.Value() + 2.f < Now) It.RemoveCurrent();
        Combat.ArcHits.Add(Enemy, Now);
        if (Combat.ArcHits.Num() >= 3)
        {
            Combat.ArcHits.Reset();
            if (WeaponIndex >= 3) CreditCombatTrial(5);
            if (GetCircuitRank(9) && Combat.ArcAt <= Now)
            {
                const auto Others = NearbyTargets(ImpactAt, Enemy, 400);
                if (!Others.IsEmpty())
                {
                    Combat.ArcAt = Now + 3.f;
                    ARoguelitePresentation::Tracer(GetWorld(), ImpactAt, Others[0]->GetActorLocation(), FLinearColor(.56f, .74f, 1), .14f);
                    SecondaryHit(Others[0], CircuitValue(9, 6, 9), 2, 0, ERogueSecondary::Arc);
                }
            }
        }
    }
}

void ARoguelitePlayerCharacter::ResolveElements(ARogueliteEnemy* Enemy)
{
    const float Now = CombatTime();
    auto& Strike = Combat.Strike;
    if (!Strike.bRolled)
    {
        Strike.bRolled = true;
        if (Enemy->IsTrainingDummy())
        {
            if (Combat.PracticeInfusionAt <= Now)
            {
                FRogueCircuitBoard Practice = Combat.Board;
                if (Practice.Order[Combat.PracticeNext] >= 0) Practice.Next = Combat.PracticeNext;
                Strike.Element = Practice.ConsumeInfusion();
                Combat.PracticeNext = Practice.Next;
                if (Strike.Element >= 0) Combat.PracticeInfusionAt = Now + .75f;
            }
        }
        else if (Combat.InfusionAt <= Now)
        {
            Strike.Element = Combat.Board.ConsumeInfusion();
            if (Strike.Element >= 0) Combat.InfusionAt = Now + .75f;
        }
    }
    if (!Enemy->IsAlive()) return;
    auto& E = Combat.Targets.FindOrAdd(Enemy);
    const int32 Incoming = Strike.Infused.Num() < 3 && !Strike.Infused.Contains(Enemy) ? Strike.Element : -1;
    if (Incoming >= 0) Strike.Infused.Add(Enemy);
    const bool bFire = E.BurnTicks > 0, bWater = E.WetUntil > Now, bMagnet = E.ShockUntil > Now;
    const FVector Center = Enemy->GetActorLocation();

    int32 Reaction = -1;
    if (Incoming >= 0 && E.ReactionReadyAt <= Now)
    {
        if ((Incoming == 0 && bWater) || (Incoming == 4 && bFire)) Reaction = 0;
        else if ((Incoming == 4 && bMagnet) || (Incoming == 8 && bWater)) Reaction = 1;
        else if ((Incoming == 8 && bFire) || (Incoming == 0 && bMagnet)) Reaction = 2;
    }
    if (Reaction >= 0)
    {
        if (Enemy->IsTrainingDummy()) ++Combat.PracticeReactions;
        else ++Combat.Reactions;
        E.ReactionReadyAt = Now + 1.f;
        if (Reaction != 1) E.BurnTicks = 0;
        if (Reaction != 2) { E.WetUntil = -1; Enemy->SetDrenched(0, 0); }
        if (Reaction != 0) E.ShockUntil = -1;
        const bool bCombined = GetCombinationId() == Reaction;
        const FLinearColor Color = Reaction == 0 ? FLinearColor(.86f,.97f,1.f) :
            Reaction == 1 ? FLinearColor(.15f,.72f,1.f) : FLinearColor(1.f,.44f,.12f);
        const float Radius = Reaction == 0 ? (bCombined ? 300.f : 250.f) : Reaction == 1 ? 400.f : 58.f;
        ARoguelitePresentation::Pulse(GetWorld(), Center - FVector(0, 0, 55), Reaction == 1 ? 55 : Radius, Color, .17f);
        RogueExpedition::Sound(this, TEXT("React"), Center);
        SetCombatFeedback(Reaction == 0 ? TEXT("蒸汽") : Reaction == 1 ? TEXT("导流") : TEXT("过载"));
        if (Reaction == 2)
        {
            SecondaryHit(Enemy, 10, 2, bCombined ? 30.f : 20.f, ERogueSecondary::Overload);
            return;
        }
        const auto Neighbors = NearbyTargets(Center, Enemy, Radius);
        if (Reaction == 0) SecondaryHit(Enemy, 8, 0, 0, ERogueSecondary::Steam);
        for (int32 I = 0; I < FMath::Min(Neighbors.Num(), bCombined ? 3 : 2); ++I)
        {
            if (Reaction == 1) ARoguelitePresentation::Tracer(GetWorld(), Center, Neighbors[I]->GetActorLocation(), Color, .17f);
            SecondaryHit(Neighbors[I], Reaction == 0 ? 8.f : 6.f, Reaction == 0 ? 0 : 1, 0,
                Reaction == 0 ? ERogueSecondary::Steam : ERogueSecondary::Conduction);
        }
        return;
    }

    // Old shock is discharged before a new mark can be installed.
    if (bMagnet)
    {
        E.ShockUntil = -1;
        SecondaryHit(Enemy, E.ShockDamage, 2, 0, ERogueSecondary::Shock);
        if (!Enemy->IsAlive()) return;
    }
    if (Incoming < 0) return;
    if (Incoming == 0)
    {
        if (!E.BurnTicks) E.BurnTickAt = Now + 1.f;
        E.BurnDamage = FMath::Max(E.BurnTicks ? E.BurnDamage : 0.f, CircuitValue(0, 2, 3));
        E.BurnTicks = 3;
    }
    else if (Incoming == 4)
    {
        E.WetUntil = Now + 3.f;
        Enemy->SetDrenched(CircuitValue(4, .15f, .20f), 3.f);
    }
    else
    {
        E.ShockUntil = Now + 3.f;
        E.ShockDamage = GetCircuitRank(8) == 2 ? 8 : 5;
    }
    const FLinearColor Tint = Incoming == 0 ? FLinearColor(1, .25f, .03f) :
        Incoming == 4 ? FLinearColor(.04f, .73f, 1.f) : FLinearColor(.75f, .47f, 1.f);
    ARoguelitePresentation::Pulse(GetWorld(), Center, 32, Tint, .15f);
}

void ARoguelitePlayerCharacter::TickElements()
{
    const float Now = CombatTime();
    for (auto It = Combat.Targets.CreateIterator(); It; ++It)
    {
        ARogueliteEnemy* Enemy = It.Key().Get();
        if (!Enemy || !Enemy->IsAlive()) { It.RemoveCurrent(); continue; }
        auto& E = It.Value();
        while (E.BurnTicks && E.BurnTickAt <= Now && Enemy->IsAlive())
        {
            --E.BurnTicks;
            E.BurnTickAt += 1.f;
            SecondaryHit(Enemy, E.BurnDamage, 0, 0, ERogueSecondary::Burn);
            ARoguelitePresentation::Pulse(GetWorld(), Enemy->GetActorLocation(), 25, FLinearColor(1.f,.28f,.07f), .12f);
        }
    }
}
