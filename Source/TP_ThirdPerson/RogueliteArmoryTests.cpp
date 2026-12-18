#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteMVP.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Tests/AutomationCommon.h"

namespace RogueArmoryTests
{
    using ERole = ERogueliteRole;
    using EFoe = ERogueliteEnemyType;
    auto* Spawn(UWorld* World, const FVector& At, EFoe Type = EFoe::Bulwark)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Enemy = World->SpawnActor<ARogueliteEnemy>(At, FRotator::ZeroRotator, Params);
        if (Enemy)
        {
            Enemy->Configure(Type, 2.f);
            Enemy->SetActorTickEnabled(false);
        }
        return Enemy;
    }
    int32 UsageSuffixSize()
    {
        TArray<uint8> Bytes;
        FMemoryWriter Writer(Bytes, true);
        int32 Uses = 0;
        bool bUsed = false, bPartial = false;
        Writer << Uses << bUsed << bPartial;
        return Bytes.Num();
    }
    void Save(ARoguelitePlayerCharacter* Hero, TArray<uint8>& Buffer)
    {
        Buffer.Reset();
        FMemoryWriter Writer(Buffer, true);
        Hero->SerializeExpedition(Writer);
    }
    bool Load(ARoguelitePlayerCharacter* Hero, const TArray<uint8>& Buffer)
    {
        FMemoryReader Reader(Buffer, true);
        Hero->SerializeExpedition(Reader);
        return !Reader.IsError() && Reader.AtEnd();
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueArmoryTest, "Roguelite.Expedition.Combat.Armory",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueArmoryTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("hero"), P)) return false;
    TSet<FString> Names;
    const int32 Capacity[6][3] = {{}, {}, {}, {9,7,9}, {24,24,24}, {15,12,15}};
    for (int32 Family = 0; Family < 6; ++Family)
    {
        for (int32 Variant = 0; Variant < 3; ++Variant)
        {
            P->SetRole(Family < 3 ? ERole::Swordfighter : ERole::Gunner);
            P->ConfigureStartingLoadout(Family, Variant, 0, false);
            Names.Add(P->GetWeaponName());
            TestEqual(TEXT("only the chosen starting family is available"), int32(P->UnlockedWeapons), 1 << Family);
            TestEqual(TEXT("applied variant"), P->GetWeaponVariant(Family), Variant);
            TestEqual(TEXT("loaded capacity"), P->GetMagazineAmmo(), Capacity[Family][Variant]);
            TestTrue(TEXT("all forms have previews"), P->WeaponDescription(Family, Variant).Len() > 16);
            TestTrue(TEXT("positive damage and interval"), P->GetWeaponDamage() > 0 && P->GetAttackIntervalSeconds() > 0);
            TestFalse(TEXT("wrong role cannot be granted"), P->GrantVariant((Family + 3) % 6, Variant));
        }
    }
    TestEqual(TEXT("18 distinct weapon forms"), Names.Num(), 18);
    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    P->MagazineAmmo = 5;
    P->ReloadRemaining = .32f;
    P->Combat.bManualReload = true;
    P->bEnhancedReload = true;
    P->Combat.AttackReadyAt = P->CombatTime() + .38f;
    P->CancelReload();
    TestTrue(TEXT("cancel stops both reload benefits"), !P->bEnhancedReload && !P->Combat.bManualReload && !P->IsReloading());
    TestEqual(TEXT("cancel preserves ammunition"), P->GetMagazineAmmo(), 5);
    TestTrue(TEXT("projected pistol replacement uses the same whole-round rule"),
        P->GetWeaponComparison(3, 1).Contains(TEXT("3 / 7")) && P->GetMagazineAmmo() == 5 && P->GetWeaponVariant(3) == 0);
    TestTrue(TEXT("equip smaller magazine"), P->GrantVariant(3, 1));
    TestEqual(TEXT("inherit the lower whole remaining fraction"), P->GetMagazineAmmo(), 3);
    TestTrue(TEXT("switch keeps existing attack deadline"), FMath::IsNearlyEqual(P->GetAttackCooldownRemaining(), .38f, .001f));
    TestTrue(TEXT("equip larger magazine"), P->GrantVariant(3, 2));
    TestEqual(TEXT("changing form never reloads"), P->GetMagazineAmmo(), 3);
    P->EquipWeapon(5);
    P->MagazineAmmo = 4;
    P->EquipWeapon(3);
    TestEqual(TEXT("independent pistol magazine"), P->GetMagazineAmmo(), 3);
    P->EquipWeapon(5);
    TestEqual(TEXT("independent rifle magazine"), P->GetMagazineAmmo(), 4);
    P->BeginVariantTrial(4, 1);
    TestEqual(TEXT("trial equips temporary form"), P->GetWeaponIndex(), 4);
    TArray<uint8> Snapshot;
    Save(P, Snapshot);
    P->EndVariantTrial();
    TestEqual(TEXT("end trial restores rifle"), P->GetWeaponIndex(), 5);
    TestEqual(TEXT("restore original ammunition"), P->GetMagazineAmmo(), 4);
    TestFalse(TEXT("no borrowed unlock"), P->IsWeaponUnlocked(4));
    TestTrue(TEXT("save during trial can be read"), Load(P, Snapshot));
    TestEqual(TEXT("saved loadout has no trial weapon"), P->GetWeaponVariant(4), -1);
    P->BeginVariantTrial(4, 1);
    TestTrue(TEXT("the workshop exposes the live trial state"), P->IsTryingWeapon());
    P->ConfigureStartingLoadout(3, 1, 1, false);
    Save(P, Snapshot);
    TestTrue(TEXT("a new same-role loadout supersedes its previous trial and saves its actual weapon"),
        !P->IsTryingWeapon() && Load(P, Snapshot) && P->GetWeaponIndex() == 3 &&
        P->GetWeaponVariant(3) == 1 && P->GetMagazineAmmo() == 7 && !P->IsWeaponUnlocked(4));
    P->BeginVariantTrial(4, 0);
    P->SetRole(ERole::Swordfighter);
    Save(P, Snapshot);
    TestTrue(TEXT("changing role never serializes the previous workshop backup"),
        !P->IsTryingWeapon() && Load(P, Snapshot) && P->GetWeaponIndex() == 0 && !P->IsWeaponUnlocked(3));

    P->SetRole(ERole::Swordfighter);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(0, 1, 0, true);
    P->BeginCombatRoom();
    P->RouteTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
    P->Route = ERogueRoute::Sweep;
    P->Stamina = 30;
    P->GrantCircuit(0);
    P->GrantCircuit(4);
    auto* A = Spawn(W, FVector(130, 64, 0));
    auto* B = Spawn(W, FVector(130, -64, 0));
    if (!TestNotNull(TEXT("first contact"), A) || !TestNotNull(TEXT("second contact"), B)) return false;
    const float HP = A->GetHealth();
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(.08f);
    TestEqual(TEXT("windup cannot hit"), A->GetHealth(), HP);
    P->UpdateSwordAnimation(.26f);
    TestTrue(TEXT("first pass contact x0.8 exactly once"), FMath::IsNearlyEqual(HP - A->GetHealth(), 19.2f, .01f));
    P->UpdateSwordAnimation(.18f);
    TestTrue(TEXT("gap before return stroke"), FMath::IsNearlyEqual(HP - A->GetHealth(), 19.2f, .01f));
    P->UpdateSwordAnimation(.48f);
    TestTrue(TEXT("return stroke x0.35 exactly once"), FMath::IsNearlyEqual(HP - A->GetHealth(), 27.6f, .01f));
    TestTrue(TEXT("second enemy also receives both passes"), FMath::IsNearlyEqual(HP - B->GetHealth(), 27.6f, .01f));
    TestEqual(TEXT("one sweep credit for both passes"), P->GetRouteTriggers(), 1);
    TestEqual(TEXT("only one refund"), P->GetStamina(), 34.f);
    TestEqual(TEXT("return cut uses Sweep only once"), P->GetRouteUses(), 1);
    TestEqual(TEXT("one infusion roll for both passes"), P->Combat.Board.Next, 1);
    TestEqual(TEXT("return pass cannot react with its own infusion"), P->Combat.Reactions, 0);
    TestEqual(TEXT("two charges per second across targets"), P->GetBurstCharge(), 2);
    const auto& Melee = P->Combat.Weapons[0];
    TestTrue(TEXT("two targets and two passes count as one landed swing"),
        Melee.Attempts == 1 && Melee.Landed == 1 && FMath::IsNearlyEqual(Melee.Damage, 55.2f, .01f)
        && P->GetWeaponPerformance().Contains(TEXT("1 / 1")));
    // Low frame rate can carry one tick over both active windows. Both
    // sweeps must deal damage, but there is just one refund and route credit.
    const float BeforeSpill = A->GetHealth();
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(1.05f);
    TestTrue(TEXT("lagged swing retains both contact windows"),
        FMath::IsNearlyEqual(BeforeSpill - A->GetHealth(), 27.6f, .01f) && !P->bSwordSwinging);
    TestTrue(TEXT("lagged swing awards once"), Melee.Attempts == 2 && Melee.Landed == 2
        && P->GetRouteTriggers() == 2 && P->GetRouteUses() == 2 && P->GetStamina() == 38.f);
    P->Stamina = P->GetMaxStamina()-.25f;
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(1.05f);
    TestTrue(TEXT("a partial refund counts without ever showing a zero-sized reward"),
        P->GetRouteUses()==3 && P->GetStamina()==P->GetMaxStamina() &&
        P->GetRouteFeedback().Contains(TEXT("体力 +0.")));

    auto* Heavy = Spawn(W, FVector(840, 0, 0));
    if (!TestNotNull(TEXT("heavy stagger target"), Heavy)) return false;
    P->SetRole(ERole::Swordfighter);
    P->ConfigureStartingLoadout(0, 2, 0, false);
    P->DirectHit(Heavy);
    TestTrue(TEXT("first wallbreaker contact applies thirty stagger"), FMath::IsNearlyEqual(Heavy->GetStaggerRatio(), .30f));
    P->DirectHit(Heavy);
    TestTrue(TEXT("second wallbreaker contact applies twenty"), FMath::IsNearlyEqual(Heavy->GetStaggerRatio(), .50f));
    P->ConfigureStartingLoadout(1, 1, 0, false);
    P->Combat.ShadowUntil = P->CombatTime() + 1.5f;
    P->BeginSwordSwing(FVector::ForwardVector);
    TestTrue(TEXT("first shadow thrust gains reach and power"), P->CurrentThrustBonus == 25.f && P->Combat.Strike.bShadow);
    P->ResetSwordPose();
    P->BeginSwordSwing(FVector::ForwardVector);
    TestTrue(TEXT("shadow bonus is spent once"), P->CurrentThrustBonus == 0 && !P->Combat.Strike.bShadow);
    P->ResetSwordPose();
    P->ConfigureStartingLoadout(1, 2, 0, false);
    auto* Plated = Spawn(W, FVector(1100, 0, 0));
    if (!TestNotNull(TEXT("breach target"), Plated)) return false;
    for (int32 I = 0; I < 6; ++I) P->DirectHit(Plated);
    TestTrue(TEXT("six direct contacts open armor"), FMath::IsNearlyEqual(P->DirectDamage(Plated), 5.f * .9f * 1.12f));
    W->TimeSeconds += 3.01;
    TestTrue(TEXT("breach ends after three seconds"), FMath::IsNearlyEqual(P->DirectDamage(Plated), 4.5f));
    P->ConfigureStartingLoadout(2, 2, 0, false);
    P->Combat.KatanaHits = 1;
    P->BeginSwordSwing(FVector::ForwardVector);
    TestEqual(TEXT("moon blade second contact normal arc"), P->SwingHalfAngle, 55.f);
    P->ResetSwordPose();
    P->Combat.KatanaHits = 2;
    P->BeginSwordSwing(FVector::ForwardVector);
    TestEqual(TEXT("moon blade third contact widens"), P->SwingHalfAngle, 70.f);
    P->ResetSwordPose();

    // Body and head shots run through the real camera-independent muzzle
    // query. The training target has no health cap or loot side effects.
    P->SetRole(ERole::Gunner);
    P->SetActorLocation(FVector(0, 1500, 0));
    auto* Front = Spawn(W, FVector(425, 1500, 0));
    auto* Rear = Spawn(W, FVector(680, 1500, 0));
    if (!TestNotNull(TEXT("first bullet target"), Front) || !TestNotNull(TEXT("second bullet target"), Rear)) return false;
    Front->ConfigureTrainingDummy();
    Rear->ConfigureTrainingDummy();
    P->ConfigureStartingLoadout(3, 1, 0, false);
    for (int32 I = 0; I < 3; ++I) P->RifleShot(Front->GetHeadAimPoint());
    TestTrue(TEXT("three practice headshots arm only a practice echo"),
        P->bPracticePistolEcho && !P->Combat.bPistolEcho && P->Combat.PistolHeads == 0);
    TestTrue(TEXT("headshot feedback coexists with the practice tally"),
        P->GetCombatFeedback().Contains(TEXT("爆头")) && !P->GetTrainingReadout().IsEmpty() &&
        P->Combat.TrainingHits == 3 && FMath::IsNearlyEqual(P->Combat.TrainingPrimaryDamage, 84.f, .01f));
    P->RifleShot(Front->GetActorLocation());
    TestTrue(TEXT("echo body shot at 140 percent"), FMath::IsNearlyEqual(P->GetLastHitDamage(), 19.6f, .01f));
    P->RifleShot(Front->GetActorLocation());
    TestTrue(TEXT("echo spent after one discharge"), FMath::IsNearlyEqual(P->GetLastHitDamage(), 14.f));
    P->ConfigureStartingLoadout(3, 2, 0, false);
    P->MagazineAmmo = 2;
    P->BeginCombatRoom();
    P->Combat.bManualReload = true;
    P->ReloadRemaining = .1f;
    P->TickResources(.04f);
    P->ApplyIncomingDamage(1, W->TimeSeconds, true);
    P->ApplyIncomingDamage(1, W->TimeSeconds, true);
    P->CancelReload();
    const auto& Exposure = P->Combat.Weapons[3];
    TestTrue(TEXT("interruption reports elapsed reload time and only damaging hits"),
        Exposure.Interrupted == 1 && Exposure.ExposedHits == 1 && FMath::IsNearlyEqual(Exposure.ReloadSeconds, .04f));
    TestFalse(TEXT("cancelled reload never arms repulsion"), P->Combat.bPistolRepel);
    P->Combat.bManualReload = true;
    P->ReloadRemaining = .1f;
    P->TickResources(.11f);
    TestTrue(TEXT("completed reload arms first bullet"), P->Combat.bPistolRepel);
    P->RifleShot(Front->GetActorLocation());
    TestTrue(TEXT("first bullet consumes repulsion"), P->Combat.Strike.bRepel && !P->Combat.bPistolRepel);
    P->ConfigureStartingLoadout(4, 1, 0, false);
    TestTrue(TEXT("stationary flow penalty"), FMath::IsNearlyEqual(P->GetWeaponDamage(), 6.5f * .9f));
    P->ConfigureStartingLoadout(4, 2, 0, false);
    P->bTriggerHeld = true;
    P->Combat.FiringSince = P->CombatTime() - 1.f;
    TestTrue(TEXT("sustained suppression limits speed"), FMath::IsNearlyEqual(P->GetGroundSpeedBonus(), -.10f));
    P->EndTrigger();
    TestEqual(TEXT("release ends suppression slow"), P->GetGroundSpeedBonus(), 0.f);
    P->ConfigureStartingLoadout(5, 1, 0, false);
    P->RifleShot(Rear->GetActorLocation());
    TestEqual(TEXT("piercing round contacts two targets"), P->Combat.TrainingSpread, 2);
    TestTrue(TEXT("second contact retains 65 percent"), FMath::IsNearlyEqual(P->GetLastHitDamage(), 11.7f, .01f));
    TestTrue(TEXT("piercing practice total includes both contacts"),
        P->Combat.TrainingHits == 2 && FMath::IsNearlyEqual(P->Combat.TrainingDamage, 29.7f, .01f));
    TestTrue(TEXT("piercing separates the primary target from total damage"),
        FMath::IsNearlyEqual(P->Combat.TrainingPrimaryDamage, 18.f, .01f) &&
        P->GetTrainingReadout().Contains(TEXT("首靶")) && P->GetTrainingReadout().Contains(TEXT("合计")));
    W->TimeSeconds += 4.01;
    TestTrue(TEXT("the practice strip disappears after four idle seconds"), P->GetTrainingReadout().IsEmpty());
    P->RifleShot(Rear->GetActorLocation());
    TestTrue(TEXT("a fresh practice series resets old contacts and damage"),
        P->Combat.TrainingHits == 2 && FMath::IsNearlyEqual(P->Combat.TrainingDamage, 29.7f, .01f));
    P->ConfigureStartingLoadout(5, 2, 0, false);
    TestTrue(TEXT("a loadout change clears the previous practice strip"), P->GetTrainingReadout().IsEmpty());
    W->TimeSeconds += .34;
    P->TickAbilities(.34f);
    TestFalse(TEXT("calibration not ready before .35s"), P->Combat.bCalibratedShot);
    W->TimeSeconds += .02;
    P->TickAbilities(.02f);
    P->RifleShot(Front->GetActorLocation());
    TestTrue(TEXT("calibrated first contact"), FMath::IsNearlyEqual(P->GetLastHitDamage(), 24.3f, .01f));
    W->TimeSeconds += .5;
    P->TickAbilities(.5f);
    P->RifleShot(Front->GetActorLocation());
    TestTrue(TEXT("remaining stationary cannot repeat the bonus"), FMath::IsNearlyEqual(P->GetLastHitDamage(), 18.f));
    TArray<uint8> AfterShot;
    Save(P, AfterShot);
    W->TimeSeconds += 2.;
    TestTrue(TEXT("save calibrated rifle after discharge"), Load(P, AfterShot));
    P->TickAbilities(.7f);
    TestTrue(TEXT("reloading the checkpoint does not refresh a spent calibration"),
        P->Combat.CalibrationAt == -2.f && !P->Combat.bCalibratedShot);
    P->SetRole(ERole::Gunner);
    P->ConfigureStartingLoadout(5, 2, 1, false);
    W->TimeSeconds += .36;
    P->TickAbilities(.36f);
    TestTrue(TEXT("standing rifle is prepared before a slide"), P->Combat.bCalibratedShot);
    P->ActivateSkill();
    W->TimeSeconds += .21;
    P->TickAbilities(.21f);
    TestFalse(TEXT("a quick-load slide breaks calibration without walking input"), P->Combat.bCalibratedShot);

    // Fire a real round before gaining mastery, then four misses afterwards.
    // The next hit after a checkpoint is still the fifth eligible round.
    P->SetRole(ERole::Gunner);
    P->ConfigureStartingLoadout(5, 0, 0, false);
    P->SetActorLocation(FVector(0, 3500, 0));
    P->SetActorRotation(FRotator::ZeroRotator);
    P->BeginCombatRoom();
    const FVector Miss = P->GetActorLocation() + FVector(0, 1500, 900);
    auto Fire = [P, W](const FVector& At)
    {
        W->TimeSeconds += .33;
        --P->MagazineAmmo;
        P->RifleShot(At);
    };
    Fire(Miss);
    bool bMastered = false;
    for (int32 Seed = 0; Seed < 50 && !bMastered; ++Seed)
    {
        const auto Guardian = P->QuoteChest(2, Seed, 1, 4, true);
        for (int32 I = 0; I < Guardian.Count && !bMastered; ++I)
            if (Guardian.Choices[I] >= 14 && Guardian.Choices[I] <= 17)
                bMastered = P->CommitOffer(Guardian, I, 2);
    }
    if (!TestTrue(TEXT("neutral guardian card and mastery"), bMastered && P->bChestMastery)) return false;
    for (int32 I = 0; I < 4; ++I) Fire(Miss);
    TestEqual(TEXT("only shots after the mastery count"), P->Combat.MasteryShots, 4);
    TArray<uint8> BeforeFifth;
    Save(P, BeforeFifth);
    P->SetRole(ERole::Gunner);
    if (!TestTrue(TEXT("restore fifth-shot preparation"), Load(P, BeforeFifth))) return false;
    P->BeginCombatRoom();
    auto* Primary = Spawn(W, FVector(425, 3500, 0), EFoe::Grunt);
    auto* Secondary = Spawn(W, FVector(425, 3700, 0), EFoe::Grunt);
    if (!Primary || !Secondary) return false;
    const float AdjacentHP = Secondary->GetHealth();
    Fire(Primary->GetActorLocation());
    TestTrue(TEXT("fifth shot ricochets for half direct damage"),
        FMath::IsNearlyEqual(AdjacentHP - Secondary->GetHealth(), 9.f, .02f) &&
        P->Combat.SecondaryBySource[int32(ERogueSecondary::Ricochet)] == 9.f);
    TestTrue(TEXT("mastery cannot grant a second direct hit or charge"),
        P->Combat.Weapons[5].Attempts == 6 && P->Combat.Weapons[5].Landed == 1 && P->GetBurstCharge() == 1);
    auto* Wall = W->SpawnActor<AActor>();
    if (!Wall) return false;
    auto* Cover = NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Cover);
    Cover->SetBoxExtent(FVector(180, 5, 180));
    Cover->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Cover->SetCollisionResponseToAllChannels(ECR_Block);
    Cover->RegisterComponent();
    Wall->SetActorLocation(FVector(425, 3600, 0));
    for (int32 I = 0; I < 4; ++I) Fire(Miss);
    Fire(Primary->GetActorLocation());
    TestTrue(TEXT("a wall blocks the next ricochet, not the direct bullet"),
        P->Combat.Weapons[5].Landed == 2 && P->Combat.SecondaryDamage == 9.f);

    auto* Clip = FindObjectFast<UStaticMeshComponent>(P, TEXT("MagazineProp"));
    auto* Wrist = FindObjectFast<UStaticMeshComponent>(P, TEXT("FighterHandL"));
    if (!TestNotNull(TEXT("hand-held magazine"), Clip) || !TestNotNull(TEXT("supporting hand"), Wrist)) return false;
    for (int32 Family = 3; Family <= 5; ++Family)
    {
        P->SetRole(ERole::Gunner);
        P->SetRunActive(true);
        P->ConfigureStartingLoadout(Family, 0, 0, false);
        P->MagazineAmmo = 2;
        P->Combat.ReloadLength = P->MagazineReloadTime;
        P->ReloadRemaining = P->Combat.ReloadLength;
        const float ReloadStep = .02f * P->Combat.ReloadLength;
        for (int32 Frame = 1; Frame <= 24; ++Frame)
        {
            W->TimeSeconds += ReloadStep;
            P->TickResources(ReloadStep);
            P->UpdateFighterVisuals(ReloadStep);
            const FVector WristOffset = P->BodyMesh->GetRelativeRotation().UnrotateVector(
                Wrist->GetRelativeLocation() - P->BodyMesh->GetRelativeLocation());
            TestTrue(TEXT("reload wrist clears torso"), FMath::Abs(WristOffset.X) > 26. ||
                FMath::Abs(WristOffset.Y) > 24. || FMath::Abs(WristOffset.Z) > 38.);
        }
        const FVector BeforeCancel = Wrist->GetRelativeLocation();
        TestTrue(TEXT("fresh magazine travels with the hand"),
            Clip->IsVisible() && FVector::Dist(BeforeCancel, Clip->GetRelativeLocation()) < 8.);
        P->CancelReload();
        P->UpdateFighterVisuals(0.f);
        TestTrue(TEXT("interruption removes prop and preserves the wrist on the cancel frame"),
            !Clip->IsVisible() && BeforeCancel.Equals(Wrist->GetRelativeLocation(), .01));
        W->TimeSeconds += .2;
        P->UpdateFighterVisuals(.2f);
        TestTrue(TEXT("interrupted arm returns without reloading"), !P->Combat.bReloadPose && P->GetMagazineAmmo() == 2);
        P->ReloadRemaining = P->Combat.ReloadLength;
        for (int32 Frame = 1; Frame <= 51; ++Frame)
        {
            W->TimeSeconds += ReloadStep;
            P->TickResources(ReloadStep);
            P->UpdateFighterVisuals(ReloadStep);
            if (Frame == 39)
            {
                TestTrue(TEXT("bolt motion clears the clip before ammunition is credited"),
                    !Clip->IsVisible() && P->GetMagazineAmmo() == 2 && Wrist->GetRelativeLocation().Z > BeforeCancel.Z);
            }
        }
        TestTrue(TEXT("completed reload stows the prop and fills the equipped magazine"),
            !Clip->IsVisible() && !P->Combat.bReloadPose && P->GetMagazineAmmo() == P->GetMagazineCapacity());
    }
    P->SetActorRotation(P->GetActorRotation() + FRotator(0,60,0));
    P->UpdateFighterVisuals(.125f);
    TestTrue(TEXT("turn at eight FPS pulls the upper cloth ahead of its hem"),
        P->Combat.MantleRoll > 1.f && P->Combat.MantleRoll > P->Combat.HemRoll);
    const float PausedHem = P->Combat.HemRoll;
    P->UpdateFighterVisuals(0.f);
    TestEqual(TEXT("zero delta preserves cloth state"), P->Combat.HemRoll, PausedHem);
    for (int32 Step = 0; Step < 12; ++Step) P->UpdateFighterVisuals(.125f);
    TestTrue(TEXT("a stationary turn settles at low frame rate"),
        FMath::Abs(P->Combat.MantleRoll) < 3.f && FMath::Abs(P->Combat.HemRoll) < 3.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueFighterPerformanceTest, "Roguelite.Expedition.Combat.FighterPresentation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueFighterPerformanceTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    UWorld* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("live fighter"),P)) return false;
    auto* Trim = FindObjectFast<UInstancedStaticMeshComponent>(P,TEXT("WeaponFittings"));
    auto* Hand = FindObjectFast<UStaticMeshComponent>(P,TEXT("FighterHandR"));
    auto* Support = FindObjectFast<UStaticMeshComponent>(P,TEXT("FighterHandL"));
    auto* Foot = FindObjectFast<UStaticMeshComponent>(P,TEXT("FighterFootR"));
    auto* Knee = FindObjectFast<UStaticMeshComponent>(P,TEXT("RightKnee"));
    auto* Hip = FindObjectFast<UStaticMeshComponent>(P,TEXT("FighterHip"));
    auto* Action = FindObjectFast<UStaticMeshComponent>(P,TEXT("WeaponGuard"));
    if (!TestTrue(TEXT("articulated puppet and fixed assembly"),Trim && Hand && Support && Foot && Knee && Hip && Action)) return false;
    const int32 StartingComponents = P->GetComponents().Num();
    TSet<FString> Silhouettes;
    auto Shape = [&]()
    {
        FString Key;
        for (int32 I=0; I<Trim->GetInstanceCount(); ++I)
        {
            FTransform Local;
            if (!Trim->GetInstanceTransform(I,Local,false) || Local.ContainsNaN()) return FString();
            Key += Local.ToString();
        }
        return Key;
    };
    P->GetCharacterMovement()->DisableMovement();
    for (int32 Family=0; Family<6; ++Family)
        for (int32 V=0; V<3; ++V)
        {
            W->TimeSeconds += 1.;
            P->SetRole(Family<3 ? ERole::Swordfighter : ERole::Gunner);
            P->SetRunActive(true);
            P->ConfigureStartingLoadout(Family,V,0,false);
            const FString Label = P->WeaponLabel(Family,V);
            const FString Signature = Shape();
            TestTrue(Label + TEXT(" has nonempty, unique physical fittings independent of paint"),
                Trim->GetInstanceCount()>0 && Trim->GetInstanceCount()<=32 && !Signature.IsEmpty() &&
                !Silhouettes.Contains(Signature));
            Silhouettes.Add(Signature);
            TestTrue(Label + TEXT(" reuses one collision-free assembly at the authored grip"),
                P->GetComponents().Num()==StartingComponents && Trim->GetAttachParent()==P->WeaponMesh &&
                !Trim->CanEverAffectNavigation() && Trim->GetCollisionEnabled()==ECollisionEnabled::NoCollision &&
                Trim->GetMaterial(0) && Trim->GetMaterial(0)->GetName()==TEXT("M_OutpostVoxel") &&
                Trim->GetComponentTransform().Equals(P->WeaponMesh->GetComponentTransform(),.001));
            if (Family == 1 || Family == 2)
            {
                // The actual tips and grip anchors, in centimetres, from
                // the authored knife and katana. Viewed from behind the
                // short blade must clear the right elbow, the long one
                // must extend past the opposite shoulder.
                const FVector Tip = Family == 1 ? FVector(2.7,0,34) : FVector(-8.1,0,97);
                const FVector Anchor = Family == 1 ? FVector(16,34,2) : FVector(35,-11,-10);
                auto VisibleAtRest = [&]()
                {
                    const FTransform Pose = P->WeaponMesh->GetComponentTransform().GetRelativeTransform(P->GetActorTransform());
                    const FVector Point = Pose.TransformPosition(Tip);
                    return Pose.GetLocation().Equals(Anchor,.01) &&
                        (Family == 1 ? Point.Y > 57. && Point.Z > 5. : Point.Y < -73. && Point.Z > 34.);
                };
                auto BladeClear = [&]()
                {
                    const FTransform Blade = P->WeaponMesh->GetComponentTransform();
                    const FTransform Chest = P->BodyMesh->GetComponentTransform();
                    for (int32 Part = 1; Part <= 10; ++Part)
                    {
                        const FVector At = Blade.TransformPosition(Tip*(Part*.1));
                        const FVector C = Chest.InverseTransformPositionNoScale(At);
                        if (FMath::Abs(C.X)<26. && FMath::Abs(C.Y)<21. && FMath::Abs(C.Z)<32.5) return false;
                        if (FMath::Abs(C.X)<13.5 && FMath::Abs(FMath::Abs(C.Y)-27.)<11. &&
                            FMath::Abs(C.Z-20.)<9.5) return false;
                    }
                    return true;
                };
                TestTrue(Label + TEXT(" projects beyond the coat from the original grip"), VisibleAtRest() && BladeClear());
                P->GetCharacterMovement()->Velocity = P->GetActorForwardVector() * 600.;
                bool Running = true;
                for (int32 Frame=0; Frame<16; ++Frame)
                {
                    P->UpdateFighterVisuals(1.f/30.f);
                    Running &= VisibleAtRest() && BladeClear();
                }
                P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
                TestTrue(Label + TEXT(" keeps the blade visible throughout a stride"), Running);
                // Sample the actual draw, skill slash and guard poses with
                // only the presentation clock advanced. No attack is sent.
                bool Clear = true;
                const float Time = P->CombatTime();
                for (int32 Frame=0; Frame<=16; ++Frame)
                {
                    P->Combat.SwitchReadyAt = Time + .15f*(1.f-Frame/16.f);
                    P->UpdateFighterVisuals(0);
                    Clear &= BladeClear();
                }
                for (int32 Frame=0; Frame<=16; ++Frame)
                {
                    P->Combat.SkillStarted = Time - Frame*.025f;
                    P->UpdateFighterVisuals(0);
                    Clear &= BladeClear();
                }
                P->Combat.SkillStarted = -100.f;
                P->Combat.ParryUntil = Time+.1f;
                P->UpdateFighterVisuals(0);
                Clear &= BladeClear();
                P->Combat.ParryUntil = -1.f;
                P->UpdateFighterVisuals(0);
                TestTrue(Label + TEXT(" clears the breastplate and pauldrons through draw, slash and guard"),
                    Clear && VisibleAtRest());
            }
            const FVector RestFoot = Foot->GetRelativeLocation();
            const FVector RestKnee = Knee->GetRelativeLocation();
            const FVector RestHip = Hip->GetRelativeLocation();
            if (Family<3)
            {
                P->BeginSwordSwing(FVector::ForwardVector);
                auto Move = [&](float Seconds)
                {
                    W->TimeSeconds += Seconds;
                    P->UpdateSwordAnimation(Seconds);
                    P->UpdateFighterVisuals(Seconds);
                };
                const float ContactAt = P->SwordCycleDuration * (P->ActiveStart+P->ActiveEnd) * .5f;
                const float LiftAt = Family == 0 ? P->SwordCycleDuration * P->ActiveStart * .45f : 0.f;
                if (Family == 0)
                {
                    Move(LiftAt);
                    TestTrue(Label + TEXT(" lifts the front boot before contact"),
                        Foot->GetRelativeLocation().Z > RestFoot.Z + 4. && P->GetSwordCyclePhase() < P->ActiveStart);
                }
                Move(ContactAt-LiftAt);
                const FVector Step = Foot->GetRelativeLocation() - RestFoot;
                const FVector Lead = Knee->GetRelativeLocation() - RestKnee;
                TestTrue(FString::Printf(TEXT("%s lead foot advances (dx=%.2f cm)"), *Label, Step.X),
                    Step.X > (Family == 0 ? 17. : 4.));
                TestTrue(FString::Printf(TEXT("%s lead knee advances (dx=%.2f cm)"), *Label, Lead.X),
                    Lead.X > (Family == 0 ? 3. : 1.));
                TestTrue(Label + TEXT(" blade points through contact"), P->WeaponMesh->GetUpVector().X > .97);
                if (Family == 0)
                {
                    const FVector Shift = Hip->GetRelativeLocation() - RestHip;
                    TestTrue(FString::Printf(TEXT("%s bears weight on planted foot (hip=%.2f,%.2f footZ=%.2f cm)"),
                        *Label, Shift.X, Shift.Z, Step.Z), Shift.X > 1. && Shift.Z < -1.5 && FMath::Abs(Step.Z) < .1);
                }
                if (Family != 1)
                {
                    const FVector Pommel = P->WeaponMesh->GetComponentLocation() -
                        P->WeaponMesh->GetUpVector() * (Family == 0 ? 12.5 : 9.);
                    const FVector Wrist = P->BodyMesh->GetComponentQuat().UnrotateVector(
                        Support->GetComponentLocation() - P->BodyMesh->GetComponentLocation());
                    TestTrue(Label + TEXT(" supporting palm holds the pommel outside the breastplate"),
                        Wrist.X > 32.9 && FVector::Dist(Support->GetComponentLocation(),Pommel) < 1.);
                }
                if (Family==0 && V==1)
                {
                    Move(P->SwordCycleDuration*(P->ActiveEnd-P->GetSwordCyclePhase())+.002f);
                    const FQuat Arrived = P->BodyMesh->GetComponentQuat();
                    const FVector Planted = Foot->GetRelativeLocation();
                    const FVector Edge = P->WeaponMesh->GetUpVector();
                    Move(.112f);
                    TestTrue(TEXT("return pause holds the blade, torso and supporting boot together"),
                        P->Combat.Strike.bReturn && P->GetSwordCyclePhase()<P->ActiveStart &&
                        Arrived.Equals(P->BodyMesh->GetComponentQuat(),.001) &&
                        Planted.Equals(Foot->GetRelativeLocation(),.01) && Edge.Equals(P->WeaponMesh->GetUpVector(),.001));
                }
            }
            else
            {
                const double SlideAtRest = Action->GetRelativeLocation().X;
                const double ChestAtRest = P->BodyMesh->GetRelativeRotation().Pitch;
                const FVector Bore = P->Muzzle->GetRelativeLocation();
                P->LastFireTime = P->CombatTime();
                --P->MagazineAmmo;
                P->RifleShot(P->GetActorLocation()+FVector(1400,0,30));
                P->UpdateFighterVisuals(0.f);
                TestTrue(Label + TEXT(" action moves before recoil reaches the chest"),
                    Action->GetRelativeLocation().X < SlideAtRest-2. &&
                    FMath::Abs(P->BodyMesh->GetRelativeRotation().Pitch-ChestAtRest)<.01);
                W->TimeSeconds += .056;
                P->UpdateFighterVisuals(.056f);
                TestTrue(Label + TEXT(" shoulder takes the impulse without detaching the muzzle"),
                    P->BodyMesh->GetRelativeRotation().Pitch>ChestAtRest+2. &&
                    P->Muzzle->GetComponentLocation().Equals(P->WeaponMesh->GetComponentTransform().TransformPosition(Bore),.01));
            }
            TestTrue(Label + TEXT(" real hand, weapon and fittings move together"),
                FVector::Dist(Hand->GetComponentLocation(),P->WeaponMesh->GetComponentLocation())<4. &&
                Trim->GetComponentTransform().Equals(P->WeaponMesh->GetComponentTransform(),.001) &&
                Shape()==Signature);
        }
    TestEqual(TEXT("all forms have geometry of their own"),Silhouettes.Num(),18);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueMeleeMotionTest, "Roguelite.Expedition.Combat.MeleeMovement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueMeleeMotionTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    auto* Flyer = Spawn(W, FVector(500, 0, 0), EFoe::WindDiver);
    if (!TestNotNull(TEXT("melee player"), P) || !TestNotNull(TEXT("low flier"), Flyer)) return false;
    Flyer->PreviewSpecies(EFoe::WindDiver);
    Flyer->SetActorTickEnabled(false);
    P->SetRole(ERole::Swordfighter);
    P->SetRunActive(true);
    const FVector Start = P->GetActorLocation();
    Flyer->SetActorLocation(Start + FVector(0, 0, 24));
    TestTrue(TEXT("flier shares the player's XY"), FVector::DistSquared2D(Flyer->GetActorLocation(), Start) < .01);
    for (int32 Family : {0, 2})
    {
        for (int32 Yaw = 0; Yaw < 360; Yaw += 90)
        {
            const FRotator Rotation(0, Yaw, 0);
            P->SetActorRotation(Rotation);
            P->ConfigureStartingLoadout(Family, 0, 0, true);
            P->BeginSwordSwing(Rotation.Vector());
            P->UpdateSwordAnimation(P->SwordCycleDuration * (P->ActiveStart + .01f));
            TestEqual(TEXT("overlap still waits for the middle of the active sweep"), P->Combat.TrainingHits, 0);
            P->UpdateSwordAnimation(P->SwordCycleDuration);
            TestEqual(TEXT("low overlap struck once at every compass heading"), P->Combat.TrainingHits, 1);
            P->Combat.SkillFacing = Rotation.Vector();
            P->SkillStrike(Start, true);
            TestEqual(TEXT("low overlap struck by a forward skill at every heading"), P->Combat.TrainingHits, 2);
            TestTrue(TEXT("practice yields no direct credit, charge, currency or experience"),
                P->Combat.SkillDamage == 0 && P->Combat.WeaponDamage == 0 && P->GetBurstCharge() == 0 &&
                P->GetGold() == 0 && P->Experience == 0 && P->GetRouteTriggers() == 0);
        }
    }

    P->SetActorRotation(FRotator::ZeroRotator);
    P->Combat.SkillFacing = FVector::ForwardVector;
    auto TryBoth = [&](const FVector& Offset)
    {
        Flyer->SetActorLocation(Start + Offset);
        P->ConfigureStartingLoadout(0, 0, 0, true);
        P->BeginSwordSwing(FVector::ForwardVector);
        P->UpdateSwordAnimation(1.f);
        P->SkillStrike(Start, true);
        return P->Combat.TrainingHits;
    };
    TestEqual(TEXT("immediately behind the capsule footprint is outside both arcs"),
        TryBoth(FVector(-Flyer->GetCapsuleComponent()->GetScaledCapsuleRadius() - 1.f, 0, 0)), 0);
    TestEqual(TEXT("high flier is outside both vertical limits"), TryBoth(FVector(0, 0, 221)), 0);
    TestEqual(TEXT("sword height ends before the skill radius"), TryBoth(FVector(0, 0, 145)), 1);
    TestEqual(TEXT("frontal control before adding cover"), TryBoth(FVector(145, 0, 0)), 2);

    auto Block = [W](const FVector& At, const FVector& Extent)
    {
        AActor* Actor = W->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Box->SetBoxExtent(Extent);
        Box->SetCollisionObjectType(ECC_WorldStatic);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->RegisterComponent();
        Actor->SetActorLocation(At);
        return Box;
    };
    auto* Cover = Block(Start + FVector(84, 0, 0), FVector(4, 230, 180));
    TestEqual(TEXT("thin wall blocks both sword and skill"), TryBoth(FVector(145, 0, 0)), 0);
    P->ConfigureStartingLoadout(0, 1, 0, true);
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(.35f);
    P->SetActorLocation(Start + FVector(145, 0, 0));
    P->UpdateSwordAnimation(.8f);
    TestEqual(TEXT("return stroke keeps the original line of sight when player moves"),
        P->Combat.TrainingHits, 0);
    Cover->SetCollisionEnabled(ECollisionEnabled::NoCollision);

    // Drive the real movement component with continuous acceleration and
    // pre-existing velocity. A stationary TickAbilities test misses both.
    auto* Movement = P->GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    const FVector Ground = Start + FVector(0, 2600, 0);
    Block(Ground - FVector(0, 0, 24), FVector(1000, 1000, 24));
    auto Travel = [&](bool bSword, int32 Hz, int32 Sign, bool bAir, bool bBlocked)
    {
        P->SetRole(bSword ? ERole::Swordfighter : ERole::Gunner);
        P->ConfigureStartingLoadout(bSword ? 0 : 4, 0, bSword ? 0 : 1, true);
        P->SetActorRotation(FRotator::ZeroRotator);
        const float Height = bAir ? 420.f : P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f;
        P->SetActorLocation(Ground + FVector(0, 0, Height));
        Movement->SetMovementMode(bAir ? MOVE_Falling : MOVE_Walking);
        const FVector Held = (bSword ? FVector::ForwardVector : FVector::RightVector) * double(Sign);
        P->AddMovementInput(Held, 1.f, true);
        P->ConsumeMovementInputVector();
        Movement->Velocity = Held * Movement->GetMaxSpeed();
        const FVector Origin = P->GetActorLocation();
        const float Dt = 1.f / float(Hz);
        P->ActivateSkill();
        TestTrue(TEXT("movement skill starts"), P->Combat.bSkillMoving);
        auto TickInput = [&]()
        {
            P->AddMovementInput(Held, 1.f, true);
            W->TimeSeconds += Dt;
            Movement->TickComponent(Dt, LEVELTICK_All, &Movement->PrimaryComponentTick);
            P->TickAbilities(Dt);
        };
        for (int32 I = 0; I < Hz / 5 && P->Combat.bSkillMoving; ++I) TickInput();
        const FVector Distance = P->GetActorLocation() - Origin;
        const FVector Intended = bSword ? FVector(200, 0, 0) : Held * 150.;
        TestFalse(TEXT("movement lock ends after the swept skill displacement"), P->Combat.bSkillMoving);
        if (bBlocked)
        {
            TestTrue(TEXT("a held movement key cannot push the skill through thin cover"), Distance.X > 0 && Distance.X < 100);
            return;
        }
        TestTrue(FString::Printf(TEXT("%s at %d Hz sign %d travels exactly its listed distance, got %s"),
            bSword ? TEXT("step") : TEXT("slide"), Hz, Sign, *Distance.ToString()),
            FVector::Dist2D(Distance, Intended) < .25);
        TestTrue(TEXT("the skill keeps floor support or normal gravity"), bAir ? Distance.Z < -5 : FMath::Abs(Distance.Z) < 2);
        const FVector End = P->GetActorLocation();
        TickInput();
        TestTrue(TEXT("held input resumes after travel"), FVector::DotProduct(P->GetActorLocation() - End, Held) > 0.);
    };
    for (int32 Hz : {30, 120})
        for (int32 Sign : {-1, 1})
            for (bool bSword : {false, true}) Travel(bSword, Hz, Sign, false, false);
    Travel(true, 60, 1, true, false);
    Travel(false, 60, -1, true, false);
    Block(Ground + FVector(100, 0, 90), FVector(3, 175, 175));
    Travel(true, 60, 1, false, true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueRouteUsageTest, "Roguelite.Expedition.Combat.RouteUsage",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueRouteUsageTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    UWorld* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("route player"), P)) return false;
    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(4, 0, 0, false);
    P->RouteTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
    if (!TestNotNull(TEXT("live route tuning"), P->RouteTable.Get())) return false;
    P->Route = ERogueRoute::Skirmish;
    P->BeginCombatRoom();

    AActor* Floor = W->SpawnActor<AActor>();
    auto* Box = NewObject<UBoxComponent>(Floor);
    Floor->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(1500,1500,30));
    Box->SetCollisionObjectType(ECC_WorldStatic);
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->RegisterComponent();
    Floor->SetActorLocation(FVector(0,0,-30));
    const FVector Start(0,0,P->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.f);
    auto* Target = Spawn(W, Start + FVector(360,0,0));
    if (!TestNotNull(TEXT("close-range target"), Target)) return false;
    auto* Movement = P->GetCharacterMovement();
    Movement->bRunPhysicsWithNoController = true;
    auto Ground = [&]()
    {
        P->SetActorLocation(Start);
        P->SetActorRotation(FRotator::ZeroRotator);
        Movement->StopMovementImmediately();
        Movement->SetMovementMode(MOVE_Walking);
    };
    auto Step = [&](bool bWalk)
    {
        constexpr float Dt = 1.f / 60.f;
        if (bWalk) P->AddMovementInput(FVector::RightVector, 1.f, true);
        W->TimeSeconds += Dt;
        Movement->TickComponent(Dt, LEVELTICK_All, &Movement->PrimaryComponentTick);
        P->TickResources(Dt);
    };
    auto EarnSpeed = [&]()
    {
        for (int32 N = 0; N < 4; ++N)
        {
            --P->MagazineAmmo;
            W->TimeSeconds += P->GetAttackIntervalSeconds();
            P->RifleShot(Target->GetActorLocation());
        }
    };

    Ground();
    EarnSpeed();
    Step(false);
    TestTrue(TEXT("a stationary four-shot window is earned but not used"),
        P->GetRouteTriggers()==1 && P->GetRouteUses()==0 && P->GetGroundSpeedBonus()>.14f &&
        P->GetCombatFeedback().Contains(TEXT("移动换位")));
    P->SetActorLocation(Start + FVector(0,0,250));
    Movement->SetMovementMode(MOVE_Falling);
    Step(true);
    TestEqual(TEXT("airborne input does not use a walking bonus"),P->GetRouteUses(),0);
    W->TimeSeconds += 4.;
    Ground();
    Step(true);
    TestEqual(TEXT("movement after expiry does not spend an expired window"),P->GetRouteUses(),0);
    Ground();
    EarnSpeed();
    const FVector Before = P->GetActorLocation();
    Step(true);
    Step(true);
    TestTrue(TEXT("one actual ground transfer per speed window, even after a missed opportunity"),
        P->GetActorLocation().Y > Before.Y && P->GetRouteTriggers()==2 && P->GetRouteUses()==1 &&
        P->GetCombatFeedback().Contains(TEXT("地面移速")));
    TestTrue(TEXT("route rules, build and ledger report the same figures"),
        P->GetRouteRules().Contains(P->GetRouteUsageReadout()) &&
        P->GetBuildReadout().Contains(TEXT("加速移动 1 次")) && P->GetCombatLedger().Contains(TEXT("近距连击 2 次")));

    TArray<uint8> Saved;
    Save(P,Saved);
    if (!TestTrue(TEXT("CUB4 can restore a used movement window"),Load(P,Saved))) return false;
    Step(true);
    TestTrue(TEXT("reload cannot credit a previously used window twice"),
        P->GetRouteTriggers()==2 && P->GetRouteUses()==1);
    const int32 Prefix = Saved.Num() - UsageSuffixSize();
    if (!TestTrue(TEXT("CUB3 prefix is present"),Prefix>4)) return false;
    const uint32 Version3 = 0x43554233;
    TArray<uint8> Legacy = Saved;
    Legacy.SetNum(Prefix);
    FMemory::Memcpy(Legacy.GetData(), &Version3, sizeof(Version3));
    if (!TestTrue(TEXT("CUB3 retains opportunities and explicitly omits historical uses"),
        Load(P,Legacy) && P->GetRouteTriggers()==2 && P->GetRouteUses()==INDEX_NONE &&
        P->GetRouteUsageReadout().Contains(TEXT("旧档未记录")))) return false;
    Step(true);
    TestEqual(TEXT("an ambiguous legacy window cannot be replayed for credit"),P->GetRouteUses(),INDEX_NONE);
    W->TimeSeconds += 4.;
    Ground();
    EarnSpeed();
    Step(true);
    Save(P,Legacy);
    TestTrue(TEXT("CUB3 migration only labels the actions observed since resuming"),
        Load(P,Legacy) && P->GetRouteTriggers()==3 && P->GetRouteUses()==1 &&
        P->GetRouteUsageReadout().Contains(TEXT("续玩后 1 次")));
    const int32 ImpossibleUses = 3;
    FMemory::Memcpy(Saved.GetData()+Prefix, &ImpossibleUses, sizeof(ImpossibleUses));
    TestFalse(TEXT("corrupt usage greater than opportunities is rejected"), Load(P,Saved));

    // A snapshot taken partway through a fast reload preserves its remaining
    // time, but cannot award a use until it actually finishes.
    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    P->Route = ERogueRoute::Precision;
    P->BeginCombatRoom();
    Ground();
    P->bManualAiming = true;
    --P->MagazineAmmo;
    P->RifleShot(Target->GetHeadAimPoint());
    P->BeginReload(true);
    P->TickResources(.24f);
    const float Remaining = P->ReloadRemaining;
    Save(P,Saved);
    if (!TestTrue(TEXT("restoring a partial reload restores its state, not an immediate use"),
        Remaining>.5f && Load(P,Saved) && P->IsEnhancedReload() && P->ReloadRemaining==Remaining &&
        P->GetRouteTriggers()==1 && !P->GetRouteUses())) return false;
    P->TickResources(Remaining+.01f);
    P->TickResources(.1f);
    TestTrue(TEXT("a resumed fast reload credits exactly once"),
        P->GetRouteUses()==1 && P->GetMagazineAmmo()==P->GetMagazineCapacity() && !P->IsEnhancedReload());
    P->SetRole(ERole::Swordfighter);
    TestTrue(TEXT("changing runs clears both counters and any migration label"),
        P->GetRouteUses()==0 && P->GetRouteTriggers()==0 && P->GetRouteUsageReadout().IsEmpty());
    return true;
}

#if !UE_BUILD_SHIPPING
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueTrialContactTest, "Roguelite.Expedition.Combat.TrialContacts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueTrialContactTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("combatant"), P)) return false;
    auto* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
    if (!TestNotNull(TEXT("live route values"), Table)) return false;

    // This world has collision but no profile. Observe the signals immediately
    // before delivery to the real trial ledger. Do not award or inject credit.
    TArray<int32> Contacts;
    Contacts.Init(0, 6);
    P->OnTrialContactForTest = [&](int32 Index) { if (Contacts.IsValidIndex(Index)) ++Contacts[Index]; };
    auto Prepare = [&](int32 Family, int32 Form, ERogueRoute Route, int32 Lane)
    {
        P->SetRole(Family < 3 ? ERole::Swordfighter : ERole::Gunner);
        P->SetRunActive(true);
        P->SetActorLocation(FVector(0, Lane * 1500., 0));
        P->ConfigureStartingLoadout(Family, Form, 0, false);
        P->RouteTable = Table;
        P->Route = Route;
        P->BeginCombatRoom();
    };
    auto Swing = [&](FVector Along = FVector::ForwardVector)
    {
        const float Interval = P->GetAttackIntervalSeconds();
        W->TimeSeconds += Interval;
        P->BeginSwordSwing(Along);
        P->UpdateSwordAnimation(Interval * 1.05f);
    };
    auto Fire = [&](const FVector& Aim)
    {
        TestTrue(TEXT("shot must fit the current magazine"), P->MagazineAmmo > 0);
        --P->MagazineAmmo;
        W->TimeSeconds += P->GetAttackIntervalSeconds();
        P->RifleShot(Aim);
    };
    auto Reload = [&](bool Manual)
    {
        // This controller-free world bypasses only the input gate. Enhanced
        // eligibility, reload time, magazine refill and credit are production.
        P->BeginReload(Manual);
        const float Elapsed = P->ReloadRemaining + .01f;
        W->TimeSeconds += Elapsed;
        P->TickResources(Elapsed);
    };

    Prepare(0, 1, ERogueRoute::Sweep, 0);
    auto* First = Spawn(W, FVector(130, 64, 0));
    auto* Second = Spawn(W, FVector(130,-64, 0));
    if (!TestNotNull(TEXT("sweep first"), First) || !TestNotNull(TEXT("sweep second"), Second)) return false;
    Swing(-FVector::ForwardVector);
    TestEqual(TEXT("a sweep through empty air does not qualify"), Contacts[0], 0);
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(.33f);
    TestTrue(TEXT("the second contact is credited before recovery or room closure"),
        P->bSwordSwinging && Contacts[0] == 1);
    P->UpdateSwordAnimation(.72f);
    Swing(); Swing();
    TestEqual(TEXT("a two-pass strike counts once for two distinct live targets"), Contacts[0], 3);
    TestTrue(TEXT("full stamina earns opportunities only"), P->GetRouteTriggers()==3 && !P->GetRouteUses());
    Second->ConfigureTrainingDummy();
    Swing();
    TestEqual(TEXT("a dummy cannot be the second target"), Contacts[0], 3);

    Prepare(1, 0, ERogueRoute::Stab, 1);
    auto* Close = Spawn(W, FVector(110,1500,0));
    auto* Other = Spawn(W, FVector(110,3000,0));
    if (!TestNotNull(TEXT("knife target"), Close) || !TestNotNull(TEXT("knife alternate"), Other)) return false;
    Swing(); Swing();
    P->SetActorLocation(FVector(0,3000,0));
    Swing();
    P->SetActorLocation(FVector(0,1500,0));
    Swing(); Swing(); Swing(-FVector::ForwardVector); Swing();
    W->TimeSeconds += .41;
    Swing(); Swing();
    TestEqual(TEXT("switching, missing and a long pause break the triple"), Contacts[1], 0);
    P->BeginCombatRoom();
    Swing(); Swing();
    TestEqual(TEXT("two contacts before changing room cannot prime the next"), Contacts[1], 0);
    Swing();
    TestEqual(TEXT("the third stab qualifies without mastery"), Contacts[1], 1);
    for (int32 I = 0; I < 9; ++I) Swing();
    TestTrue(TEXT("four triples, no extra trial signals from six-stab mastery"),
        Contacts[1] == 4 && P->GetRouteTriggers() == 4 && !P->GetRouteUses() && Close->GetHealth() > 0);

    Prepare(0, 0, ERogueRoute::Sweep, 3);
    const FVector Home = P->GetActorLocation();
    P->Combat.SkillFacing = FVector::ForwardVector;
    P->Combat.ParryUntil = P->CombatTime() + .3f;
    TestFalse(TEXT("practice parries still need a frontal projectile"),
        P->TryDeflectProjectile(Home - FVector(130,0,0), Home - FVector(40,0,0), 5, true));
    TestTrue(TEXT("a practice parry consumes the stance without a counter, score or trial"),
        P->TryDeflectProjectile(Home + FVector(130,0,0), Home + FVector(40,0,0), 5, true)
        && P->Combat.ParryUntil < 0 && P->Combat.CounterUntil < 0 && P->DeflectedCount == 0 && Contacts[2] == 0);
    P->Combat.ParryUntil = P->CombatTime() + .3f;
    TestTrue(TEXT("a frontal melee parry succeeds"), P->Parry(Home + FVector(100,0,0), false));
    TestEqual(TEXT("a melee parry does not remove a projectile"), Contacts[2], 0);
    P->BeginSwordSwing(FVector::ForwardVector);
    P->UpdateSwordAnimation(P->SwordCycleDuration * (P->ActiveStart + P->ActiveEnd) * .5f);
    const FVector Hilt = P->SwordPivot->GetComponentLocation();
    TestTrue(TEXT("a practice round touches the same active blade without combat credit"),
        P->TryDeflectProjectile(Hilt + FVector(200,0,0), Hilt + FVector(30,0,0), 5, true)
        && P->DeflectedCount == 0 && Contacts[2] == 0);
    TestFalse(TEXT("a distant projectile survives"), P->TryDeflectProjectile(Hilt+FVector(200,300,0), Hilt+FVector(0,300,0), 5));
    for (int32 I = 0; I < 3; ++I)
        TestTrue(TEXT("crossing a live blade deflects"), P->TryDeflectProjectile(
            Hilt + FVector(200,0,0), Hilt + FVector(25 + I * 10,0,0), 5));
    TestEqual(TEXT("only physical projectile interceptions grant mirror"), Contacts[2], 3);
    P->CollectRoomLoot();
    TestTrue(TEXT("the same blade works outside a scored room"), P->TryDeflectProjectile(Hilt + FVector(200,0,0), Hilt, 5));
    TestEqual(TEXT("outside a live room there is no trial credit"), Contacts[2], 3);

    Prepare(3, 0, ERogueRoute::Precision, 4);
    auto* Head = Spawn(W, FVector(425,6000,0));
    if (!TestNotNull(TEXT("precision target"), Head)) return false;
    Fire(Head->GetHeadAimPoint()); Reload(true);
    P->bManualAiming = true;
    Fire(Head->GetActorLocation()); Reload(true);
    Fire(Head->GetHeadAimPoint()); Reload(false);
    Fire(Head->GetHeadAimPoint());
    TestTrue(TEXT("precision window is active, but no input prompt without a controller"),
        P->PrecisionWindowSeconds() > 2.9f && P->GetPrecisionReadySeconds() == 0.f);
    P->BeginReload(true);
    TestTrue(TEXT("a manual headshot starts a fast reload and consumes the window"),
        P->IsEnhancedReload() && P->PrecisionWindowSeconds() == 0.f && P->GetPrecisionReadySeconds() == 0.f);
    P->CancelReload();
    TestTrue(TEXT("interruption clears the fast reload indicator"),
        !P->IsEnhancedReload() && P->GetCombatFeedback().Contains(TEXT("快装中断")));
    Fire(Head->GetHeadAimPoint()); W->TimeSeconds += 10.;
    TestEqual(TEXT("precision window expires"), P->PrecisionWindowSeconds(), 0.f);
    Reload(true);
    TestEqual(TEXT("auto aim, torso, automatic, interrupted or expired reload do not count"), Contacts[3], 0);
    auto* Marks = Spawn(W, FVector(425,7500,0));
    if (!TestNotNull(TEXT("second precision target"), Marks)) return false;
    P->SetActorLocation(FVector(0,7500,0));
    for (int32 I = 0; I < 3; ++I)
    {
        Fire(Marks->GetHeadAimPoint());
        TestEqual(TEXT("aiming alone never gives reload credit"), Contacts[3], I);
        Reload(true);
    }
    TestEqual(TEXT("three completed manual enhanced reloads"), Contacts[3], 3);
    TestTrue(TEXT("automatic, interrupted and expired windows do not count as fast reload completions"),
        P->GetRouteTriggers()==6 && P->GetRouteUses()==3);
    TestTrue(TEXT("completion clears the indicator and confirms the advantage"),
        !P->IsEnhancedReload() && P->GetCombatFeedback().Contains(TEXT("快装完成")));

    Prepare(4, 0, ERogueRoute::Skirmish, 6);
    auto* Near = Spawn(W, FVector(335,9000,0));
    auto* Far = Spawn(W, FVector(1000,10500,0));
    if (!TestNotNull(TEXT("near SMG target"), Near) || !TestNotNull(TEXT("far SMG target"), Far)) return false;
    auto Four = [&](ARogueliteEnemy* Target)
    {
        for (int32 I = 0; I < 4; ++I) Fire(Target->GetActorLocation());
    };
    Four(Near);
    TestEqual(TEXT("a stationary group can earn speed but not the movement trial"), P->GetRouteTriggers(), 1);
    P->GetCharacterMovement()->Velocity = FVector(0,210,0);
    Four(Near);
    W->TimeSeconds += 3.1;
    P->SetActorLocation(FVector(0,10500,0));
    Four(Far);
    TestEqual(TEXT("stationary, cooldown or long range cannot grant skirmish credit"), Contacts[4], 0);
    P->SetActorLocation(FVector(0,9000,0));
    P->GetCharacterMovement()->Velocity = FVector(0,210,0);
    for (int32 I = 0; I < 3; ++I)
    {
        W->TimeSeconds += 3.1;
        Four(Near);
    }
    TestTrue(TEXT("three genuine moving speed procs fit a stock magazine"),
        Contacts[4] == 3 && P->GetRouteTriggers() == 4 && P->GetMagazineAmmo() == 0);

    Prepare(3, 0, ERogueRoute::None, 8);
    P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
    auto* Left = Spawn(W, FVector(450,11790,0));
    auto* Mid = Spawn(W, FVector(450,12000,0));
    auto* Right = Spawn(W, FVector(450,12210,0));
    if (!TestNotNull(TEXT("left"), Left) || !TestNotNull(TEXT("mid"), Mid) || !TestNotNull(TEXT("right"), Right)) return false;
    for (int32 I = 0; I < 3; ++I) Fire(Left->GetActorLocation());
    P->SecondaryHit(Mid, 5, -1, 0, ERogueSecondary::Ricochet);
    P->SecondaryHit(Right, 5, -1, 0, ERogueSecondary::Ricochet);
    W->TimeSeconds += 2.1;
    Fire(Mid->GetActorLocation()); Fire(Right->GetActorLocation());
    TestEqual(TEXT("one target, secondary hits and stale shots give no spread credit"), Contacts[5], 0);
    Reload(true);
    W->TimeSeconds += 2.1;
    for (int32 I = 0; I < 3; ++I)
    {
        Fire(Left->GetActorLocation()); Fire(Mid->GetActorLocation()); Fire(Right->GetActorLocation());
    }
    TestTrue(TEXT("three distinct targets in two seconds, repeatable with a stock pistol"),
        Contacts[5] == 3 && P->GetMagazineAmmo() == 0);
    P->OnTrialContactForTest = nullptr;
    return true;
}
#endif

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueInfusionTest, "Roguelite.Expedition.Combat.Circuits",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueInfusionTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    const int32 Pairs[3][2] = {{0, 4}, {4, 8}, {8, 0}};
    for (int32 Recipe = 0; Recipe < 3; ++Recipe)
    {
        FRogueCircuitBoard Board;
        TestTrue(TEXT("fit first material"), Board.Fit(Pairs[Recipe][0], 2, -1));
        TestTrue(TEXT("fit third element between materials"), Board.Fit(12 - Pairs[Recipe][0] - Pairs[Recipe][1], 2, -1));
        TestFalse(TEXT("missing second material"), Board.Fuse(Recipe));
        TestTrue(TEXT("fit second material"), Board.Fit(Pairs[Recipe][1], 1, -1));
        TestFalse(TEXT("rank I cannot be combined"), Board.Fuse(Recipe));
        TestTrue(TEXT("upgrade in a full board"), Board.Fit(Pairs[Recipe][1], 2, -1));
        TestEqual(TEXT("first infusion follows slots"), Board.ConsumeInfusion(), Pairs[Recipe][0]);
        const FRogueCircuitBoard Prior = Board;
        TestTrue(TEXT("fuse across nonadjacent slots"), Board.Fuse(Recipe));
        TestTrue(TEXT("fusion validates"), Board.IsValid());
        TestEqual(TEXT("one physical slot released"), Board.Find(-1), 2);
        TestFalse(TEXT("no duplicate raw material"), Board.Fit(Pairs[Recipe][0], 2, -1));
        TestFalse(TEXT("no second fusion"), Board.Fuse(Recipe));
        TestEqual(TEXT("fusion preserves next element"), Board.Next, Prior.Next);
        for (int32 I = 0; I < 3; ++I) TestEqual(TEXT("fusion preserves order"), Board.Order[I], Prior.Order[I]);
        TestTrue(TEXT("new free slot is usable"), Board.Fit(14, 1, -1));
        TestTrue(TEXT("replace fusion"), Board.Fit(15, 2, 0));
        TestEqual(TEXT("removed material effect disappears"), Board.Rank(Pairs[Recipe][0]), 0);
        TestTrue(TEXT("new board has no stale elements"), Board.IsValid());
    }

    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("hero"), P)) return false;
    P->SetRole(ERole::Swordfighter);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(1, 0, 0, true);
    P->GrantCircuit(0, 2);
    P->GrantCircuit(4, 2);
    P->GrantCircuit(14, 2);
    P->AddGold(179);
    TestFalse(TEXT("decline insufficient funds"), P->CombineCircuits(0, 2));
    TestEqual(TEXT("failed transaction unchanged"), P->GetGold(), 179);
    P->AddGold(1);
    TestFalse(TEXT("first region denies fusion"), P->CombineCircuits(0, 1));
    TestTrue(TEXT("pay exactly 180"), P->CombineCircuits(0, 2));
    TestEqual(TEXT("deducted once"), P->GetGold(), 0);
    TestFalse(TEXT("double submit"), P->CombineCircuits(0, 3));
    TestEqual(TEXT("stamina II raises cap"), P->GetMaxStamina(), 125.f);
    P->GrantCircuit(13, 2);
    TestFalse(TEXT("full board needs explicit slot"), P->GrantCircuit(16, 1));
    const FString ReplacementInfo = P->GetCircuitComparison(16, 1, 2);
    TestTrue(TEXT("changing highlights projects outgoing stamina and incoming shield delay without spending"),
        ReplacementInfo.Contains(TEXT("125/125")) && ReplacementInfo.Contains(TEXT("100/100")) &&
        ReplacementInfo.Contains(TEXT("3.5")) && P->GetMaxStamina() == 125 && P->GetCircuitId(2) == 14);
    TestTrue(TEXT("replace stamina"), P->GrantCircuit(16, 1, 2));
    TestEqual(TEXT("remove bonus and clamp current stamina"), P->GetStamina(), 100.f);
    auto* Center = Spawn(W, FVector(600, 0, 0));
    auto* Flank = Spawn(W, FVector(600, 275, 0));
    auto* Far = Spawn(W, FVector(600, -340, 0));
    if (!Center || !Flank || !Far) return false;
    P->Combat.Strike = {};
    P->DirectHit(Center);
    TestEqual(TEXT("first weapon contact ignites"), P->Combat.Targets.FindChecked(Center).BurnTicks, 3);
    W->TimeSeconds += .80;
    const float CenterHP = Center->GetHealth(), FlankHP = Flank->GetHealth(), FarHP = Far->GetHealth();
    P->Combat.Strike = {};
    P->DirectHit(Center);
    TestEqual(TEXT("steam triggered once"), P->Combat.Reactions, 1);
    TestEqual(TEXT("physical damage then reaction"), CenterHP - Center->GetHealth(), 13.f);
    TestEqual(TEXT("fusion reaches 2.75 metres"), FlankHP - Flank->GetHealth(), 8.f);
    TestEqual(TEXT("fusion stops at 3 metres"), FarHP, Far->GetHealth());
    TestEqual(TEXT("secondary never infuses another actor"), P->Combat.Targets.Num(), 1);
    TestEqual(TEXT("burn consumed"), P->Combat.Targets.FindChecked(Center).BurnTicks, 0);
    TestEqual(TEXT("secondary contacts add no charge"), P->GetBurstCharge(), 2);
    const int32 Cursor = P->Combat.Board.Next;
    P->SecondaryHit(Flank, 3, 1);
    TestEqual(TEXT("secondary cannot advance order"), P->Combat.Board.Next, Cursor);
    TestEqual(TEXT("secondary cannot react"), P->Combat.Reactions, 1);

    // Use a new group so the third conduction target is in range, while
    // previously used enemies and the fourth witness remain unaffected.
    P->SetRole(ERole::Swordfighter);
    P->ConfigureStartingLoadout(1, 0, 0, true);
    P->GrantCircuit(4, 2);
    P->GrantCircuit(8, 2);
    P->AddGold(180);
    TestTrue(TEXT("conduction fusion"), P->CombineCircuits(1, 2));
    ARogueliteEnemy* Group[] = {
        Spawn(W, FVector(1800, 0, 0)), Spawn(W, FVector(1800, 180, 0)),
        Spawn(W, FVector(1800, -190, 0)), Spawn(W, FVector(2000, 0, 0)),
        Spawn(W, FVector(1540, 0, 0))};
    for (auto* Other : Group) if (!TestNotNull(TEXT("conduction fixture"), Other)) return false;
    for (auto* Other : Group) P->DirectHit(Other);
    TestEqual(TEXT("one attack shares one rotation step"), P->Combat.Board.Next, 1);
    TestEqual(TEXT("one attack spreads to three contacts"), P->Combat.Strike.Infused.Num(), 3);
    TestTrue(TEXT("first three drenched"), P->Combat.Targets.FindChecked(Group[2]).WetUntil > P->CombatTime());
    TestTrue(TEXT("fourth only receives physical contact"), P->Combat.Targets.FindChecked(Group[3]).WetUntil < 0);
    W->TimeSeconds += .74;
    P->Combat.Strike = {};
    P->DirectHit(Group[0]);
    TestEqual(TEXT("early contact does not rotate"), P->Combat.Board.Next, 1);
    const float HP0 = Group[0]->GetHealth(), HP3 = Group[3]->GetHealth(), HP4 = Group[4]->GetHealth();
    W->TimeSeconds += .02;
    P->Combat.Strike = {};
    P->DirectHit(Group[0]);
    TestEqual(TEXT("conduction triggers"), P->Combat.Reactions, 1);
    TestEqual(TEXT("conduction does not strike the center again"), HP0 - Group[0]->GetHealth(), 5.f);
    TestEqual(TEXT("third visible enemy receives combination arc"), HP3 - Group[3]->GetHealth(), 6.f);
    TestEqual(TEXT("fourth enemy receives no arc"), HP4, Group[4]->GetHealth());
    TestEqual(TEXT("secondary chain terminates at three"), P->Combat.SecondaryDamage, 18.f);
    TestTrue(TEXT("the two reacted states were consumed"),
        P->Combat.Targets.FindChecked(Group[0]).WetUntil < 0 && P->Combat.Targets.FindChecked(Group[0]).ShockUntil < 0);

    P->SetRole(ERole::Swordfighter);
    P->ConfigureStartingLoadout(1, 0, 0, true);
    P->GrantCircuit(8, 2);
    P->GrantCircuit(0, 2);
    P->AddGold(180);
    TestTrue(TEXT("overload fusion"), P->CombineCircuits(2, 3));
    auto* OverTarget = Spawn(W, FVector(3000, 0, 0));
    if (!TestNotNull(TEXT("overload fixture"), OverTarget)) return false;
    P->DirectHit(OverTarget);
    const float HPMarked = OverTarget->GetHealth();
    W->TimeSeconds += .8;
    P->Combat.Strike = {};
    P->DirectHit(OverTarget);
    TestEqual(TEXT("old shock reacts before it can discharge"), HPMarked - OverTarget->GetHealth(), 15.f);
    TestEqual(TEXT("overload once"), P->Combat.Reactions, 1);
    TestTrue(TEXT("overload fusion contributes thirty stagger"), FMath::IsNearlyEqual(OverTarget->GetStaggerRatio(), .36f, .001f));
    TestTrue(TEXT("reaction blocks another on the same target for one second"),
        FMath::IsNearlyEqual(P->Combat.Targets.FindChecked(OverTarget).ReactionReadyAt - P->CombatTime(), 1.f));
    W->TimeSeconds += .8;
    P->Combat.Strike = {};
    P->DirectHit(OverTarget);
    const float HPRearmed = OverTarget->GetHealth();
    P->Combat.Strike = {};
    P->DirectHit(OverTarget);
    TestEqual(TEXT("unreacted old shock released on next direct hit"), HPRearmed - OverTarget->GetHealth(), 13.f);
    TestEqual(TEXT("unreacted discharge does not add reaction count"), P->Combat.Reactions, 1);
    TestTrue(TEXT("separate actual shock and overload damage in ledger"),
        P->GetDamageBreakdown().Contains(TEXT("过载 10.0")) && P->GetDamageBreakdown().Contains(TEXT("感电 8.0")));
    TArray<uint8> Breakdown;
    Save(P, Breakdown);
    TestTrue(TEXT("round trip damage by source"), Load(P, Breakdown)
        && P->Combat.SecondaryBySource[int32(ERogueSecondary::Overload)] == 10.f
        && P->Combat.SecondaryBySource[int32(ERogueSecondary::Shock)] == 8.f);

    // CUB2 has no detailed damage or calibration suffix. Ask the archive
    // for its bool encoding instead of depending on the platform's sizeof(bool).
    TArray<uint8> LastFields;
    {
        FMemoryWriter Writer(LastFields, true);
        bool bSpent = false;
        double Seconds = -1.;
        Writer << bSpent << Seconds;
    }
    constexpr int32 ExtraWords = 3 + int32(ERogueSecondary::Count) + 6 * 8;
    const int32 OldSize = Breakdown.Num() - UsageSuffixSize() - ExtraWords * int32(sizeof(uint32)) - LastFields.Num();
    if (!TestTrue(TEXT("valid CUB2 prefix"), OldSize > 4)) return false;
    const uint32 OldHeader = 0x43554232;
    FMemory::Memcpy(Breakdown.GetData(), &OldHeader, sizeof(OldHeader));
    Breakdown.SetNum(OldSize);
    TestTrue(TEXT("CUB2 preserves combination and unsplit historical damage"), Load(P, Breakdown)
        && P->GetRouteUses()==0 && P->GetCombinationId() == 2 && P->Combat.SecondaryBySource[int32(ERogueSecondary::Other)] == 18.f
        && P->Combat.SecondaryBySource[int32(ERogueSecondary::Shock)] == 0.f);

    // First recharge follows equipment changes. Later pulses keep cadence.
    P->SetRole(ERole::Swordfighter);
    P->ApplyIncomingDamage(4, W->TimeSeconds, true);
    const double ImpactTime = W->TimeSeconds;
    TestTrue(TEXT("initial four-second shield delay"), FMath::IsNearlyEqual(P->NextShieldPointAt - ImpactTime, 4., .001));
    TestTrue(TEXT("equip charge II"), P->GrantCircuit(16, 2));
    TestTrue(TEXT("active delay follows charge II"), FMath::IsNearlyEqual(P->NextShieldPointAt - ImpactTime, 3., .001));
    P->GrantRelic(8);
    TestTrue(TEXT("furnace fragment offsets charge by half a second"), FMath::IsNearlyEqual(P->NextShieldPointAt - ImpactTime, 3.5, .001));
    TArray<uint8> Timers;
    W->TimeSeconds += 1.;
    Save(P, Timers);
    W->TimeSeconds += 260.;
    TestTrue(TEXT("restore recharge in progress"), Load(P, Timers));
    P->GrantRelic(4);
    TestTrue(TEXT("restored first recharge preserves elapsed wait"), FMath::IsNearlyEqual(P->NextShieldPointAt - W->TimeSeconds, 2., .001));
    W->TimeSeconds += 2.1;
    P->TickShield(.1f, W->TimeSeconds);
    const double NextPulse = P->NextShieldPointAt;
    P->GrantRelic(8);
    TestTrue(TEXT("equipment cannot change subsequent one-second pulses"), FMath::IsNearlyEqual(P->NextShieldPointAt, NextPulse, .001));

    P->SetRole(ERole::Swordfighter);
    P->ConfigureStartingLoadout(1, 0, 0, true);
    P->GrantCircuit(0, 2);
    P->GrantCircuit(1, 2);
    P->GrantCircuit(2, 2);
    auto* Burning = Spawn(W, FVector(4000, 0, 0));
    auto* Witness = Spawn(W, FVector(4000, 157, 0));
    if (!TestNotNull(TEXT("fire target"), Burning) || !TestNotNull(TEXT("fire witness"), Witness)) return false;
    P->DirectHit(Burning);
    const float BurnHP = Burning->GetHealth(), WitnessHP = Witness->GetHealth();
    TestTrue(TEXT("heat rewards direct attacks against burning enemies only"),
        FMath::IsNearlyEqual(P->DirectDamage(Burning), 5.6f) && P->DirectDamage(Witness) == 5.f);
    W->TimeSeconds += 1.01;
    P->TickElements();
    TestEqual(TEXT("one second produces one rank II burn tick"), BurnHP - Burning->GetHealth(), 3.f);
    TestEqual(TEXT("burn ticks cannot charge burst"), P->GetBurstCharge(), 1);
    P->Combat.Strike = {};
    P->DirectHit(Burning, 100);
    TestEqual(TEXT("a burning kill deals exactly one cinder explosion to the witness"), WitnessHP - Witness->GetHealth(), 12.f);
    TestTrue(TEXT("cinder explosion cannot start a burn chain"), !P->Combat.Targets.Contains(Witness) && P->Combat.CinderAt > P->CombatTime());

    P->SetRole(ERole::Swordfighter);
    P->ConfigureStartingLoadout(1, 0, 0, true);
    P->GrantCircuit(4, 2);
    P->GrantCircuit(5, 2);
    P->GrantCircuit(6, 2);
    auto* Wet = Spawn(W, FVector(5000, 0, 0));
    if (!TestNotNull(TEXT("wet target"), Wet)) return false;
    P->DirectHit(Wet);
    TestTrue(TEXT("wet debuff reaches the enemy movement system"), FMath::IsNearlyEqual(Wet->GetSlowFraction(), .20f));
    P->Combat.Strike = {};
    P->DirectHit(Wet);
    TestTrue(TEXT("wet targets take additional stagger on later contacts"), FMath::IsNearlyEqual(Wet->GetStaggerRatio(), .0675f, .001f));
    TestTrue(TEXT("replace water source"), P->GrantCircuit(15, 2, 0));
    TestEqual(TEXT("removing water clears enemy slow immediately"), Wet->GetSlowFraction(), 0.f);
    TestEqual(TEXT("breathing II changes actual stamina regeneration"), P->StaminaPerSecond, 25.f);
    P->Shield = P->MaxShield - 2;
    P->Combat.TidalCheckAt = P->CombatTime() + 1.f;
    W->TimeSeconds += .5;
    P->ReceiveEnemyHit(1, Wet);
    const float AfterHit = P->GetShield();
    W->TimeSeconds += .6;
    P->TickAbilities(.6f);
    TestEqual(TEXT("a hit invalidates pending tidal recovery"), P->GetShield(), AfterHit);
    P->Combat.TidalCheckAt = P->CombatTime() + 1.f;
    W->TimeSeconds += 1.01;
    P->TickAbilities(1.01f);
    TestEqual(TEXT("a clean recovery grants one shield"), P->GetShield(), AfterHit + 1.f);
    TestTrue(TEXT("tidal recovery starts a six second cooldown"), FMath::IsNearlyEqual(P->Combat.TidalAt - P->CombatTime(), 6.f, .001f));
    TestTrue(TEXT("replace recovery with light equipment"), P->GrantCircuit(17, 2, 1));
    TestTrue(TEXT("old timer cleared, new speed and radius applied"), P->Combat.TidalAt < 0 &&
        FMath::IsNearlyEqual(P->GetGroundSpeedBonus(), .08f) && P->GetPickupRange() == 1150.f);

    P->SetRole(ERole::Gunner);
    P->ConfigureStartingLoadout(3, 0, 0, true);
    P->GrantCircuit(3, 2);
    P->GrantCircuit(9, 2);
    P->GrantCircuit(10, 2);
    auto* First = Spawn(W, FVector(6280, -100, 0));
    auto* Second = Spawn(W, FVector(6280, 100, 0));
    auto* Third = Spawn(W, FVector(6510, 0, 0));
    if (!TestNotNull(TEXT("first arc target"), First) || !TestNotNull(TEXT("second arc target"), Second) ||
        !TestNotNull(TEXT("third arc target"), Third)) return false;
    P->bManualAiming = true;
    P->DirectHit(First, 2.f, true);
    TestTrue(TEXT("aimed head contact prepares the next skill"), P->Combat.BatteryUntil > P->CombatTime());
    P->ActivateSkill();
    TestTrue(TEXT("rank II battery boosts one skill and is consumed"), P->Combat.SkillPower == 1.25f && P->Combat.BatteryUntil < 0);
    P->Combat.bRoundFlying = false;
    const float SecondHP = Second->GetHealth();
    P->SkillStrike(FVector(6200, 0, 0), false);
    TestTrue(TEXT("area skill hits two and prepares furnace"), SecondHP - Second->GetHealth() == 10.f && P->Combat.FurnaceUntil > P->CombatTime());
    P->Combat.Strike = {};
    P->DirectHit(Second);
    TestTrue(TEXT("furnace adds ten on first weapon contact only"), P->Combat.SecondaryDamage == 10.f && P->Combat.FurnaceUntil < 0);
    P->Combat.Strike = {};
    P->DirectHit(Third);
    TestTrue(TEXT("three distinct direct hits trigger a single nine-damage arc"), P->Combat.SecondaryDamage == 19.f &&
        P->Combat.ArcAt > P->CombatTime() && P->Combat.ArcHits.IsEmpty());
    TestEqual(TEXT("arc and skill effects cannot exceed weapon charge cap"), P->GetBurstCharge(), 2);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueAdventureRewardsTest, "Roguelite.Expedition.Combat.RewardsAndRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueAdventureRewardsTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("hero"), P)) return false;
    P->RouteTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
    if (!TestNotNull(TEXT("authored routes"), P->RouteTable.Get())) return false;
    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(3, 0, 1, false);
    TestTrue(TEXT("one weapon with a movement skill cannot use swap, furnace or battery cards"),
        !P->CanOfferCircuit(11) && !P->CanOfferCircuit(3) && !P->CanOfferCircuit(10));
    TestTrue(TEXT("a card pool needs real elemental sources and excludes recipes"),
        !P->CanOfferCircuit(-1) && !P->CanOfferCircuit(1) && !P->CanOfferCircuit(2) &&
        !P->CanOfferCircuit(6) && !P->CanOfferCircuit(18));
    TestTrue(TEXT("rank one opens elemental support and its own upgrade"),
        P->GrantCircuit(0) && P->GrantCircuit(4) && P->CanOfferCircuit(0) &&
        P->CanOfferCircuit(1) && P->CanOfferCircuit(2) && P->CanOfferCircuit(6));
    TestTrue(TEXT("max rank sources leave the pool while keeping support available"),
        P->GrantCircuit(0,2) && !P->CanOfferCircuit(0) && P->CanOfferCircuit(1));
    for (int32 Family = 0; Family < 6; ++Family)
    {
        for (int32 Layout = 0; Layout < 6; ++Layout)
        {
            const int32 Variant = Layout / 2, Path = Layout % 2;
            P->SetRole(Family < 3 ? ERole::Swordfighter : ERole::Gunner);
            P->SetRunActive(true);
            P->ConfigureStartingLoadout(Family, Variant, 0, false);
            const auto First = P->QuoteChest(1, 123, 1, 1, false);
            TestEqual(TEXT("two free route cards"), First.Count, 2);
            TestTrue(TEXT("choose one valid route"), P->CommitOffer(First, Path, 1));
            TestFalse(TEXT("stale first quote rejected"), P->CommitOffer(First, 1 - Path, 1));
            TestNotNull(TEXT("equipped family can trigger route"), P->ActiveRoute());
            TestEqual(TEXT("opening variant retained"), P->GetWeaponVariant(Family), Variant);
            TestTrue(TEXT("two families and the damaging skill enable swap and skill offers"),
                P->CanOfferCircuit(11) && P->CanOfferCircuit(3) && P->CanOfferCircuit(10));
            const auto Next = P->QuoteChest(2, 123, 1, 2, false);
            TestTrue(TEXT("advance"), P->CommitOffer(Next, 1 - Path, 2));
            TestEqual(TEXT("both rewards complete the correct role"), int32(P->UnlockedWeapons), Family < 3 ? 7 : 56);
            TestFalse(TEXT("a normal gold chest never grants mastery"), P->bChestMastery);
        }
    }
    P->GrantCircuit(0, 2);
    P->GrantCircuit(4, 2);
    P->GrantCircuit(14, 2);
    for (int32 Seed = 0; Seed < 100; ++Seed)
    {
        const auto Offer = P->QuoteChest(Seed % 3, Seed, 2, 3, false);
        TestTrue(TEXT("stable reopened offers"), Offer.Matches(P->QuoteChest(Seed % 3, Seed, 2, 3, false)));
        TestEqual(TEXT("three ordinary candidates"), Offer.Count, 3);
        TestTrue(TEXT("free instant benefit at full rank"), Offer.Choices[0] == FRogueliteOffer::Coins &&
            !Offer.Prices[0] && !Offer.Prices[1] && Offer.Prices[2] == 40);
        TestTrue(TEXT("no duplicate or capped alternatives"), Offer.Choices[1] != Offer.Choices[2] &&
            !P->GetCircuitRank(Offer.Choices[1]) && !P->GetCircuitRank(Offer.Choices[2]));
        TestTrue(TEXT("chests and station use the same candidate predicate"),
            P->CanOfferCircuit(Offer.Choices[1]) && P->CanOfferCircuit(Offer.Choices[2]));
        const auto Relic = P->QuoteChest(2, Seed, 2, 6, false, true);
        TestTrue(TEXT("distinct regional relics"), Relic.Count == 2 && Relic.Choices[0] != Relic.Choices[1] &&
            Relic.Choices[0] >= 4 && Relic.Choices[0] < 8 && Relic.Choices[1] >= 4 && Relic.Choices[1] < 8);
    }
    const auto Capped = P->QuoteChest(2, 54, 2, 4, true);
    TestTrue(TEXT("a maxed guardian chest offers a free way to keep all three slots"),
        Capped.Count == 2 && Capped.Ranks[0] == 2 && Capped.Choices[1] == FRogueliteOffer::Coins &&
        Capped.Prices[0] == 0 && Capped.Prices[1] == 0);
    P->Health -= .5f;
    const auto Wounded = P->QuoteChest(2, 54, 2, 4, true);
    TestTrue(TEXT("healing card states the actual capped recovery"), Wounded.Choices[1] == FRogueliteOffer::Heal
        && Wounded.Labels[1].Contains(TEXT("0.5")) && !Wounded.Matches(Capped));
    P->Health = P->MaxHealth;
    auto* Box = W->SpawnActor<ARogueliteChest>(FVector(180,0,0), FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("reward chest"), Box)) return false;
    Box->Configure(1, 54, 2, 3, false);
    Box->Preview(P); Box->Preview(P);
    TestTrue(TEXT("replacement screen required"), Box->NeedsReplacement(P));
    TestFalse(TEXT("no implicit overwrite"), Box->Confirm(P));
    Box->SelectReplacement(2);
    P->AddGold(39);
    TestFalse(TEXT("insufficient gold"), Box->Confirm(P));
    P->AddGold(1);
    P->UpdateFighterVisuals(0.f);
    const FTransform RestMuzzle = P->Muzzle->GetComponentTransform();
    const double RestPitch = P->BodyMesh->GetRelativeRotation().Pitch;
    TestTrue(TEXT("accept quoted option"), Box->Confirm(P));
    TestFalse(TEXT("rapid repeated confirm blocked"), Box->Confirm(P));
    P->UpdateFighterVisuals(.2f);
    TestTrue(TEXT("chest reach follows the pending lid without moving the muzzle"),
        P->BodyMesh->GetRelativeRotation().Pitch < RestPitch - 10. &&
        RestMuzzle.Equals(P->Muzzle->GetComponentTransform(), .01));
    Box->Tick(.42f);
    TestEqual(TEXT("no money removed before hinge commits"), P->GetGold(), 40);
    P->SpendGold(1); Box->Tick(.04f);
    TestTrue(TEXT("recheck wallet and abort"), Box->CanInteract() && !Box->IsRewardGranted() && P->GetCircuitId(2) == 14);
    P->UpdateFighterVisuals(.22f);
    TestTrue(TEXT("aborted opening releases interaction pose"), FMath::IsNearlyZero(P->InteractionBlend));
    P->AddGold(1);
    Box->Preview(P); Box->Preview(P); Box->SelectReplacement(2);
    TestTrue(TEXT("retry after funding"), Box->Confirm(P));
    Box->Tick(.46f);
    TestTrue(TEXT("one charge and one grant"), Box->IsRewardGranted() && P->GetPaidPurchases() == 1 && P->GetGold() == 0);
    TestFalse(TEXT("completed chest cannot confirm"), Box->Confirm(P));
    TestEqual(TEXT("second purchase costs 80"), P->QuoteChest(0, 71, 2, 5, false).Prices[2], 80);
    Box->Tick(1.1f);
    P->GrantRelic(11);
    P->BeginCombatRoom();
    for (int32 I = 0; I < 5; ++I) P->CollectDroppedGold(4);
    TestEqual(TEXT("forge seal fractional deductions"), P->GetGold(), 18);
    P->CollectRoomRewards(false);
    P->CollectRoomRewards(false);
    TestEqual(TEXT("clear reward once"), P->GetGold(), 38);
    TestEqual(TEXT("clear experience once"), P->GetExperience(), 6);
    P->AddGold(142);
    TestTrue(TEXT("sealing grants refund on successful fusion"), P->CombineCircuits(0, 2));
    TestEqual(TEXT("exact fusion refund"), P->GetGold(), 80);
    const auto Elite = P->QuoteChest(2, 101, 3, 6, false, true);
    TestTrue(TEXT("one retain option"), Elite.Choices[Elite.Count - 1] == FRogueliteOffer::RetainRelic);
    TestTrue(TEXT("retain current relic"), P->CommitOffer(Elite, Elite.Count - 1, 2));
    TestFalse(TEXT("retention cannot be repeated"), P->CommitOffer(Elite, Elite.Count - 1, 2));
    TestEqual(TEXT("retain pays exactly sixty"), P->GetGold(), 140);
    const auto Boss = P->QuoteChest(2, 93, 3, 4, true);
    TestTrue(TEXT("guardian still offers progression before final arena"), Boss.Count == 2 && !Boss.Prices[1] && Boss.Ranks[1] == 2);
    TestTrue(TEXT("guardian grants mastery"), P->CommitOffer(Boss, 1, 2) && P->bChestMastery);
    TestTrue(TEXT("unlocked alternative skill"), P->EquipSkill(1));
    TestTrue(TEXT("station change starts full cooldown"), FMath::IsNearlyEqual(P->GetSkillCooldownRemaining(), 18.f));
    P->Combat.Burst = 51;
    P->MagazineAmmo = 2;
    W->TimeSeconds += 3.;
    TArray<uint8> Snapshot;
    Save(P, Snapshot);
    P->SetRole(ERole::Gunner);
    W->TimeSeconds += 420.;
    TestTrue(TEXT("load after large world clock change"), Load(P, Snapshot));
    TestEqual(TEXT("wallet"), P->GetGold(), 140);
    TestEqual(TEXT("combination"), P->GetCombinationId(), 0);
    TestEqual(TEXT("relic"), P->GetRelicId(), 11);
    TestEqual(TEXT("charge"), P->GetBurstCharge(), 51);
    TestEqual(TEXT("ammunition"), P->GetMagazineAmmo(), 2);
    TestTrue(TEXT("relative cooldown survives world change"), FMath::IsNearlyEqual(P->GetSkillCooldownRemaining(), 15.f));
    Snapshot.SetNum(Snapshot.Num() / 2);
    TestFalse(TEXT("truncated data rejected"), Load(P, Snapshot));
    TestEqual(TEXT("failed load does not consume player data"), P->GetGold(), 140);
    P->ResetFloorRewards();
    TestEqual(TEXT("wallet crosses floors"), P->GetGold(), 140);
    TestEqual(TEXT("price resets"), P->QuoteChest(1, 43, 3, 1, false).Prices[2], 40);

    P->SetRole(ERole::Swordfighter);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(0, 0, 0, false);
    const FVector RewardPoint(142,0,0);
    auto* Silver = W->SpawnActor<ARogueliteChest>(RewardPoint, FRotator::ZeroRotator);
    if (!TestNotNull(TEXT("first silver chest"), Silver)) return false;
    Silver->Configure(1, 44, 1, 1, false);
    auto* Case = FindObjectFast<UStaticMeshComponent>(Silver, TEXT("InteractableVisual"));
    auto* Lid = FindObjectFast<UStaticMeshComponent>(Silver, TEXT("HingedLid"));
    auto* Lamp = FindObjectFast<UPointLightComponent>(Silver, TEXT("RewardLight"));
    auto* Gleam = FindObjectFast<UStaticMeshComponent>(P, TEXT("WeaponGleamL"));
    auto* Armor = FindObjectFast<UStaticMeshComponent>(P, TEXT("RightPauldron"));
    if (!TestNotNull(TEXT("rising chest"), Case) || !TestNotNull(TEXT("hinged lid"), Lid) ||
        !TestNotNull(TEXT("reward light"), Lamp) || !TestNotNull(TEXT("weapon highlight"), Gleam) ||
        !TestNotNull(TEXT("right pauldron"), Armor)) return false;
    const FVector Ridge = P->WeaponMesh->GetComponentTransform().TransformPosition(FVector(0,0,20));
    TestTrue(TEXT("resting blade clears the right pauldron"),
        Armor->GetComponentTransform().InverseTransformPosition(Ridge).GetAbsMax() > 50.);
    TestTrue(TEXT("closed case starts below ground"), Case->GetRelativeLocation().Z < -65 && !Lamp->IsVisible());
    Silver->Tick(.2f);
    const double RiseHeight = Case->GetRelativeLocation().Z;
    TestTrue(TEXT("rising case does not displace its interaction point"),
        RiseHeight > -70. && RiseHeight < -5. && Silver->GetActorLocation().Equals(RewardPoint, .01));
    Silver->Tick(.4f);
    TestTrue(TEXT("case lands before opening"), Case->GetRelativeLocation().IsNearlyZero(.01));
    if (!TestTrue(TEXT("first free route accepted"), Silver->Confirm(P))) return false;
    Silver->Tick(.25f);
    TestTrue(TEXT("open lid casts local light without granting early"),
        Lid->GetRelativeRotation().Vector().Z > .95 && Lamp->IsVisible() && Lamp->AttenuationRadius < 180.f &&
        !Silver->IsRewardGranted() && !Gleam->IsVisible() && P->GetRouteStaminaCue() == 0.f);
    Silver->Tick(.21f);
    W->TimeSeconds += .18;
    P->UpdateFighterVisuals(.18f);
    const double FirstPosition = Gleam->GetRelativeLocation().Z;
    TestTrue(TEXT("committed sweep links the weapon and stamina feedback"),
        Silver->IsRewardGranted() && P->GetRoute() == ERogueRoute::Sweep && P->GetRouteStaminaCue() > .9f && Gleam->IsVisible());
    W->TimeSeconds += .28;
    P->UpdateFighterVisuals(.28f);
    TestTrue(TEXT("highlight moves up the equipped blade"), Gleam->GetRelativeLocation().Z > FirstPosition + 10.);
    Silver->Tick(.8f);
    W->TimeSeconds += 1.35;
    P->UpdateFighterVisuals(.15f);
    TestTrue(TEXT("cosmetic feedback ends, awarded route remains"),
        !Gleam->IsVisible() && !Lamp->IsVisible() && P->GetRouteStaminaCue() == 0.f && P->GetRoute() == ERogueRoute::Sweep);
    Silver->Tick(.3f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueActiveAbilityTest, "Roguelite.Expedition.Combat.Abilities",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)
bool FRogueActiveAbilityTest::RunTest(const FString&)
{
    using namespace RogueArmoryTests;
    FTestWorldWrapper Session;
    if (!Session.CreateTestWorld(EWorldType::Game)) { Session.ForwardErrorMessages(this); return false; }
    auto* W = Session.GetTestWorld();
    auto* P = W->SpawnActor<ARoguelitePlayerCharacter>();
    if (!TestNotNull(TEXT("hero"), P)) return false;
    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    P->ChargeBurst(120);
    TestEqual(TEXT("locked burst rejects gain"), P->GetBurstCharge(), 0);
    P->UnlockBurst();
    P->ChargeBurst(1, true); P->ChargeBurst(1, true); P->ChargeBurst(1, true);
    TestEqual(TEXT("weapon meter bounded to two per second"), P->GetBurstCharge(), 2);
    W->TimeSeconds += .90;
    P->ChargeBurst(1, true);
    TestEqual(TEXT("rolling time window"), P->GetBurstCharge(), 2);
    W->TimeSeconds += .12;
    P->ChargeBurst(1, true);
    TestEqual(TEXT("new charge opportunity"), P->GetBurstCharge(), 3);
    auto* Boss = Spawn(W, FVector(820, 0, 0), EFoe::Guard);
    if (!TestNotNull(TEXT("guardian"), Boss)) return false;
    P->NotifyBossPhase(Boss, 2); P->NotifyBossPhase(Boss, 2);
    TestEqual(TEXT("phase only credited once"), P->GetBurstCharge(), 13);
    P->ActivateBurst();
    TestEqual(TEXT("incomplete activation consumes nothing"), P->GetBurstCharge(), 13);
    P->GrantRelic(10);
    P->ChargeBurst(87);
    P->ActivateBurst();
    TestEqual(TEXT("flask raises requirement to 115"), P->GetBurstCharge(), 100);
    P->GrantRelic(7);
    TestEqual(TEXT("replacing flask removes cost"), P->GetBurstCost(), 100);
    P->MagazineAmmo = 1;
    P->ActivateBurst();
    P->ChargeBurst(5);
    TestEqual(TEXT("windup consumes charge and suspends gain"), P->GetBurstCharge(), 0);
    TestEqual(TEXT("refill waits for active phase"), P->GetMagazineAmmo(), 1);
    P->ReceiveEnemyHit(1);
    TestEqual(TEXT("protected windup"), P->GetShield(), P->GetMaxShield());
    W->TimeSeconds += .26;
    P->TickAbilities(.26f);
    TestEqual(TEXT("one refill"), P->GetMagazineAmmo(), P->GetMagazineCapacity());
    TestTrue(TEXT("gun burst interval scales"), FMath::IsNearlyEqual(P->GetAttackIntervalSeconds(), .38f * .8f));
    P->MagazineAmmo = 2;
    P->ChargeBurst(5);
    W->TimeSeconds += 1.;
    P->TickAbilities(1.f);
    TestEqual(TEXT("ongoing burst does not refill again"), P->GetMagazineAmmo(), 2);
    TestEqual(TEXT("burst suspends all gain"), P->GetBurstCharge(), 0);
    W->TimeSeconds += 3.1;
    P->TickAbilities(3.1f);
    P->ChargeBurst(1);
    TestEqual(TEXT("normal charging resumes"), P->GetBurstCharge(), 1);
    auto* Dummy = Spawn(W, FVector(400, 0, 0));
    if (!TestNotNull(TEXT("practice target"), Dummy)) return false;
    Dummy->ConfigureTrainingDummy();
    P->DirectHit(Dummy);
    TestEqual(TEXT("training does not grant burst"), P->GetBurstCharge(), 1);
    TestEqual(TEXT("training records real contact"), P->Combat.TrainingHits, 1);
    P->GrantCircuit(0, 2);
    P->GrantCircuit(4, 2);
    P->Combat.Strike = {};
    P->DirectHit(Dummy);
    W->TimeSeconds += .76;
    P->Combat.Strike = {};
    P->DirectHit(Dummy);
    TestTrue(TEXT("practice reactions use their own cursor, clock and counters"),
        P->Combat.PracticeReactions == 1 && P->Combat.Reactions == 0 && P->GetBurstCharge() == 1
        && P->Combat.Board.Next == 0 && P->Combat.InfusionAt < 0);
    TestTrue(TEXT("steam contributes damage without inventing another practice contact"),
        P->Combat.TrainingHits == 3 && P->GetTrainingReadout().Contains(TEXT("反应 1")));
    P->Combat.Strike = {};
    auto* Victim = Spawn(W, FVector(650,250,0), EFoe::RuinsMite);
    if (!TestNotNull(TEXT("lethal fixture"), Victim)) return false;
    P->DirectHit(Victim, 100);
    const int32 Once = P->GetBurstCharge();
    P->AfterDirectHit(Victim, false);
    TestEqual(TEXT("repeated death message cannot grant again"), P->GetBurstCharge(), Once);
    P->ConfigureStartingLoadout(4, 0, 1, true);
    P->MagazineAmmo = 5;
    P->ActivateSkill();
    TestEqual(TEXT("slide refills ceil(24*30%)"), P->GetMagazineAmmo(), 13);
    TestTrue(TEXT("full 18s cooldown"), FMath::IsNearlyEqual(P->GetSkillCooldownRemaining(), 18.f));
    W->TimeSeconds += .25;
    P->TickAbilities(.25f);
    TestTrue(TEXT("slide moves 150cm"), FMath::IsNearlyEqual(P->GetActorLocation().Y, 150., .1));
    P->ActivateSkill();
    TestEqual(TEXT("reject second use during cooldown"), P->GetMagazineAmmo(), 13);
    P->SetRole(ERole::Swordfighter);
    P->SetRunActive(true);
    P->ConfigureStartingLoadout(0, 0, 1, false);
    P->ActivateSkill();
    TestFalse(TEXT("rear bypasses guard"), P->Parry(P->GetActorLocation() - FVector(100,0,0)));
    TestTrue(TEXT("front guard succeeds"), P->Parry(P->GetActorLocation() + FVector(100,0,0)));
    TestFalse(TEXT("guard consumed once"), P->Parry(P->GetActorLocation() + FVector(100,0,0)));
    P->SetRole(ERole::Swordfighter);
    auto* Wall = W->SpawnActor<AActor>();
    auto* Cover = NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Cover);
    Cover->SetBoxExtent(FVector(5, 280, 180));
    Cover->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Cover->SetCollisionResponseToAllChannels(ECR_Block);
    Cover->RegisterComponent();
    Wall->SetActorLocation(FVector(140, 100, 0));
    P->ActivateSkill();
    W->TimeSeconds += .21;
    P->TickAbilities(.21f);
    TestTrue(TEXT("skill uses swept collision and cannot tunnel through thin cover"), P->GetActorLocation().X > 0 && P->GetActorLocation().X < 140);

    // Exercise the room-scoped triggers with actual hit sources. Missing a
    // warning, re-entering a lingering hit or dashing in open space is free
    // of rewards. A subsequent committed attack may count independently.
    P->SetRole(ERole::Gunner);
    P->ConfigureStartingLoadout(4, 0, 0, true);
    P->BeginCombatRoom();
    auto* Caster = Spawn(W, FVector(500, 1700, 0));
    if (!TestNotNull(TEXT("ray caster"), Caster)) return false;
    P->GrantCircuit(7, 2);
    P->GrantRelic(5);
    P->Health = 2;
    P->DashStartTime = P->CombatTime();
    P->InvulnerableUntil = P->CombatTime() + .18f;
    P->ReceiveEnemyHit(1, nullptr, false, true);
    TestEqual(TEXT("dash without a real source does not earn a dodge"), P->Combat.DangerDodges, 0);
    P->ReceiveEnemyHit(1, Caster, false, true);
    P->ReceiveEnemyHit(1, Caster, false, true);
    TestEqual(TEXT("one ray counts once across repeated hits"), P->Combat.DangerDodges, 1);
    TestTrue(TEXT("tide step II after a genuine ray dodge"), FMath::IsNearlyEqual(P->GetGroundSpeedBonus(), .12f));
    P->NotifyThreatReleased(Caster, true);
    P->ReceiveEnemyHit(1, Caster, false, true);
    TestEqual(TEXT("two dodges do not heal"), P->GetHealth(), 2.f);
    P->NotifyThreatReleased(Caster, true);
    P->ReceiveEnemyHit(1, Caster, false, true);
    TestEqual(TEXT("third distinct attack heals one"), P->GetHealth(), 3.f);
    for (int32 I = 0; I < 3; ++I)
    {
        P->NotifyThreatReleased(Caster, true);
        P->ReceiveEnemyHit(1, Caster, false, true);
    }
    TestEqual(TEXT("drift knot is spent for the room"), P->GetHealth(), 3.f);
    W->TimeSeconds += 2.1;
    TestEqual(TEXT("temporary tide speed expires"), P->GetGroundSpeedBonus(), 0.f);
    P->GrantRelic(0);
    for (int32 I = 0; I < 4; ++I) P->OnDirectShot(Caster, false, 310);
    TestEqual(TEXT("close burst lowers next dash cost without a route"), P->GetRouteDashCost(), 45.f);
    P->GrantRelic(1);
    TestEqual(TEXT("replacement removes prior discount"), P->GetRouteDashCost(), 50.f);
    TestTrue(TEXT("fragment has a real damage cost"), FMath::IsNearlyEqual(P->GetWeaponDamage(), 6.5f * .95f));
    const FString LampOffer = P->GetRelicComparison(4);
    TestTrue(TEXT("relic card previews both the displaced effect and actual replacement damage"),
        LampOffer.Contains(P->RelicLabel(1)) && LampOffer.Contains(TEXT("7.02")) && P->GetRelicId() == 1);
    P->GrantRelic(4);
    TestTrue(TEXT("full shield activates shore lamp"), FMath::IsNearlyEqual(P->GetWeaponDamage(), 6.5f * 1.08f));
    P->ReceiveEnemyHit(2, Caster);
    TestEqual(TEXT("shore lamp needs a full shield"), P->GetWeaponDamage(), 6.5f);
    P->Health = 2;
    P->GrantRelic(2);
    P->BeginCombatRoom();
    TestTrue(TEXT("low health entry advances first recharge"), FMath::IsNearlyEqual(P->NextShieldPointAt - W->TimeSeconds, 3., .001));
    P->GrantRelic(7);
    TestTrue(TEXT("mirror increases range"), FMath::IsNearlyEqual(P->GetSwordRange(), 1700.f * 1.15f));
    TestTrue(TEXT("mirror movement tradeoff"), FMath::IsNearlyEqual(P->GetGroundSpeedBonus(), -.05f));
    P->GrantRelic(6);
    P->Combat.bManualReload = true;
    P->ReloadRemaining = .2f;
    P->TickResources(.25f);
    TestTrue(TEXT("manual reload arms rotor"), P->Combat.bRotorReady);
    P->ActivateSkill();
    TestTrue(TEXT("rotor discounts precisely the next cast"), FMath::IsNearlyEqual(P->GetSkillCooldownRemaining(), 14.f, .001f) && !P->Combat.bRotorReady);
    P->GrantRelic(3);
    P->SkillStrike(Caster->GetActorLocation(), false);
    const float AtBell = P->Combat.SecondaryDamage;
    P->SkillStrike(Caster->GetActorLocation(), false);
    TestTrue(TEXT("echo bell grants six once and extends cooldown"), AtBell == 6.f && P->Combat.SecondaryDamage == AtBell && P->GetSkillCooldownDuration() == 18.f);
    P->GrantRelic(9);
    auto* Rivet = Spawn(W, FVector(700, 2200, 0));
    if (!TestNotNull(TEXT("rivet target"), Rivet)) return false;
    for (int32 I = 0; I < 6; ++I) P->DirectHit(Rivet);
    TestTrue(TEXT("the sixth hit delivers the rivet bonus"), FMath::IsNearlyEqual(Rivet->GetStaggerRatio(), .126f, .001f));
    P->GrantRelic(10);
    P->Combat.bRoundFlying = false;
    W->TimeSeconds += .3;
    P->ChargeBurst(115);
    P->ActivateBurst();
    TestEqual(TEXT("first flask activation grants a health point"), P->GetHealth(), 3.f);
    W->TimeSeconds += 4.5;
    P->TickAbilities(4.5f);
    P->ChargeBurst(115);
    P->ActivateBurst();
    TestEqual(TEXT("later flask activation in same room cannot heal"), P->GetHealth(), 3.f);

    P->SetRole(ERole::Gunner);
    P->SetRunActive(true);
    W->TimeSeconds += 1.;
    P->ApplyIncomingDamage(1.f, W->TimeSeconds, true);
    TestTrue(TEXT("partial absorption does not use the shield-break pose"), P->GetShieldBreakTime() < 0.f);
    W->TimeSeconds += .6;
    // Idle breathing moves the grip. Sample both poses at the same render time,
    // 60 ms after impact, so the only difference is the resolved shield hit.
    const double ImpactTime = W->TimeSeconds;
    W->TimeSeconds += .06;
    P->UpdateFighterVisuals(.06f);
    const FTransform StableMuzzle = P->Muzzle->GetComponentTransform();
    const double IdlePitch = P->BodyMesh->GetRelativeRotation().Pitch;
    P->ApplyIncomingDamage(P->GetShield(), ImpactTime, true);
    const float FracturedAt = P->GetShieldBreakTime();
    TestTrue(TEXT("shield break is stamped at depletion"), FMath::IsNearlyEqual(FracturedAt, float(ImpactTime)));
    P->UpdateFighterVisuals(0.f);
    TestTrue(TEXT("shield break recoils the torso"), P->BodyMesh->GetRelativeRotation().Pitch > IdlePitch + 10.);
    TestTrue(TEXT("shield break preserves muzzle position and aim at the same breathing phase"),
        StableMuzzle.Equals(P->Muzzle->GetComponentTransform(), .01));
    W->TimeSeconds += .6;
    P->ApplyIncomingDamage(1.f, W->TimeSeconds, true);
    TestEqual(TEXT("unshielded health loss does not replay shield break"), P->GetShieldBreakTime(), FracturedAt);
    P->SetRole(ERole::Swordfighter);
    TestTrue(TEXT("new run clears shield-break feedback"), P->GetShieldBreakTime() < 0.f);
    return true;
}
#endif
