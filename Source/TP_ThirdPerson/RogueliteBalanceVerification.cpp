#include "RogueliteFoeVerification.h"
#include "RogueliteMVP.h"
#include "RogueliteEnemyTuningV8.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Controller.h"

namespace
{
    using EFoe = ERogueliteEnemyType;
    constexpr EFoe ContactTypes[] = {EFoe::Grunt, EFoe::RuinsMite, EFoe::Runner, EFoe::Bulwark,
        EFoe::Shooter, EFoe::TideCaster, EFoe::ForgeCharger, EFoe::WindDiver, EFoe::HoverArcher};
    constexpr int32 Repeats = 10;
}

void ARogueliteFoeVerification::StartContactSample()
{
    NewFoe(ContactTypes[Sample / Repeats], 115);
    if (Enemy && Enemy->IsAirborneFoe())
    {
        // The timer measures eligible -> windup. Takeoff is a separate real flight test.
        FVector Cruise = Enemy->GetActorLocation();
        Cruise.Z = Enemy->FlightFloor + 263.f;
        Enemy->SetActorLocation(Cruise, false, nullptr, ETeleportType::TeleportPhysics);
        Enemy->AirPhaseEnd = GetWorld()->GetTimeSeconds();
    }
    Next(EStep::ContactSamples);
}

void ARogueliteFoeVerification::RunCadenceCheck(float Age, float DeltaSeconds)
{
    if (!IsValid(Enemy)) { Check(false, TEXT("cadence fixture lost enemy")); Finish(); return; }
    LongestFrame = FMath::Max(LongestFrame, DeltaSeconds);
    const bool bWarning = Enemy->IsTelegraphing();
    const bool bFlight = Enemy->IsAirborneFoe();
    const float Period = RogueEnemyV8::Attack(Enemy->GetEnemyType()).StartPeriod;
    if (bWarning && !bWarningLastFrame)
    {
        if (LastStart >= 0.f)
        {
            const float Interval = Age - LastStart;
            const float Error = bFlight ? FMath::Max(0.f, Period - Interval) : FMath::Abs(Interval - Period);
            MaxCadenceError = FMath::Max(MaxCadenceError, Error);
            UE_LOG(LogTemp, Display, TEXT("V8_CYCLE type=%d interval=%.4f target=%.3f"), int32(Enemy->GetEnemyType()), Interval, Period);
        }
        LastStart = Age;
        ++Sample;
    }
    // Reset only the geometry between attacks. Windup, active motion, recovery and AI clocks run normally.
    if (!bFlight && !bWarning && !Enemy->IsRecovering() && !Enemy->bRunnerLunging)
        Enemy->SetActorLocation(InitialPosition, false, nullptr, ETeleportType::TeleportPhysics);
    bWarningLastFrame = bWarning;
    if (Age < 30.f) return;
    UE_LOG(LogTemp, Display, TEXT("V8_CYCLE end type=%d starts=%d duration=%.3f max_error=%.4f max_frame=%.4f"), int32(Enemy->GetEnemyType()), Sample, Age, MaxCadenceError, LongestFrame);
    Check(Sample >= (bFlight ? 4 : 8) && MaxCadenceError <= LongestFrame + .05f,
        TEXT("thirty-second isolated attack cycles respect the configured timing"));
    Finish();
}

void ARogueliteFoeVerification::StartKnifeSample()
{
    NewFoe(EFoe::HoverArcher, 350, 3);
    Check(Enemy && Enemy->GetMaxHealth() == 93.f, TEXT("third-floor archer spawns with 93 HP"));
    Player->EquipWeapon(1);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Windows = 0;
    bPreviouslyLow = false;
    Next(EStep::LowKnife);
}

void ARogueliteFoeVerification::RunBalanceCheck(float Age)
{
    if (!IsValid(Enemy) || Age > 25.f)
    {
        Check(false, TEXT("balance scenario lost its actor or timed out"));
        Finish();
        return;
    }
    if (Step == EStep::ContactSamples)
    {
        if (!Enemy->IsTelegraphing() && Age < 4.f) return;
        UE_LOG(LogTemp, Display, TEXT("V8_FIXTURE contact type=%d trial=%d first_windup=%.4f"),
            int32(Enemy->GetEnemyType()), Sample % Repeats + 1, Age);
        Check(Enemy->IsTelegraphing() && Age <= .15f, TEXT("eligible unblocked contact produces a visible windup within 0.15 s"));
        if (++Sample < UE_ARRAY_COUNT(ContactTypes) * Repeats) { StartContactSample(); return; }
        NewFoe(EFoe::Grunt, 600);
        Next(EStep::Approach);
        return;
    }
    if (Step == EStep::Approach)
    {
        if (!Enemy->IsTelegraphing() && Age < 3.f) return;
        UE_LOG(LogTemp, Display, TEXT("V8_FIXTURE approach distance=600 first_windup=%.4f"), Age);
        Check(Enemy->IsTelegraphing() && Age <= 1.8f, TEXT("600 cm open approach reaches first windup within 1.8 s"));
        Sample = 0;
        StartKnifeSample();
        return;
    }
    if (Step == EStep::LowKnife)
    {
        const bool bLow = Enemy->IsInAirRecovery();
        if (bLow && !bPreviouslyLow) ++Windows;
        const FVector Direction = (Enemy->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
        Player->GetController()->SetControlRotation(Direction.Rotation());
        if (FVector::Dist2D(Enemy->GetActorLocation(), Player->GetActorLocation()) > 86.f)
            Player->AddMovementInput(Direction);
        if (bLow && Enemy->IsAlive()) Player->RequestManualAttack(true);
        const bool bKilled = !Enemy->IsAlive();
        const bool bWindowClosed = bPreviouslyLow && !bLow && Windows == 2;
        bPreviouslyLow = bLow;
        if (!bKilled && !bWindowClosed && !Player->IsDead()) return;
        if (bKilled && Windows <= 2) ++KnifeWins;
        UE_LOG(LogTemp, Display, TEXT("V8_FIXTURE knife trial=%d windows=%d attacks=%d enemy_hp=%.1f"),
            Sample + 1, Windows, Player->GetAcceptedAttackCount(), Enemy->GetHealth());
        if (++Sample < 3) { StartKnifeSample(); return; }
        Check(KnifeWins >= 2, TEXT("base knife defeats third-floor archer within two low windows in at least two of three trials"));
        NewFoe(EFoe::Shooter, 700);
        LastPool = Player->GetHealth() + Player->GetShield();
        Check(LastPool == 11.f && Enemy->GetMaxHealth() == 37.f, TEXT("isolated first-floor fight starts with reference pools"));
        Next(EStep::Standing);
        return;
    }
    const float Pool = Player->GetHealth() + Player->GetShield();
    if (Pool < LastPool)
    {
        ++Hits;
        UE_LOG(LogTemp, Display, TEXT("V8_FIXTURE standing hit=%d health=%.1f shield=%.1f time=%.4f"),
            Hits, Player->GetHealth(), Player->GetShield(), Age);
        if (Hits <= 2) Check(Player->GetHealth() == 6.f, TEXT("first two shots only remove shield"));
        if (Hits == 3) Check(Player->GetHealth() == 5.f, TEXT("third shot breaks shield and removes one HP"));
    }
    LastPool = Pool;
    if (!Player->IsDead()) return;
    Check(Hits == 6 && Player->GetPassiveShieldRestored() == 0.f, TEXT("six live shots kill a stationary target before armor can regenerate"));
    Finish();
}
