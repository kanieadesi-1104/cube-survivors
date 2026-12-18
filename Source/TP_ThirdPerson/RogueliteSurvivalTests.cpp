#if WITH_DEV_AUTOMATION_TESTS

#include "RogueliteMVP.h"
#include "RogueliteBalanceV8.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Tests/AutomationCommon.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueV8SurvivalTest, "Roguelite.V8.PlayerSurvival",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueV8SurvivalTest::RunTest(const FString& Parameters)
{
	FTestWorldWrapper Fixture;
	if (!Fixture.CreateTestWorld(EWorldType::Game))
	{
		Fixture.ForwardErrorMessages(this);
		return false;
	}
	UWorld* World = Fixture.GetTestWorld();
	auto* Hero = World->SpawnActor<ARoguelitePlayerCharacter>();
	if (!TestNotNull(TEXT("Spawn player"), Hero)) return false;

	auto Restart = [&](ERogueliteRole Role)
	{
		Hero->SetRole(Role);
		Hero->SetRunActive(true);
	};
	auto TickAt = [&](double GameSeconds)
	{
		const float Elapsed = static_cast<float>(GameSeconds - World->TimeSeconds);
		World->TimeSeconds = GameSeconds;
		Hero->TickResources(Elapsed);
	};
	Restart(ERogueliteRole::Swordfighter);
	if (!RogueV8::UseReferenceStats())
	{
		TestEqual(TEXT("Control profile starts with ten HP"), Hero->GetHealth(), 10.f);
		TestEqual(TEXT("Control profile starts with ten shield"), Hero->GetShield(), 10.f);
		Hero->ReceiveEnemyHit(2);
		Hero->ReceiveEnemyHit(2);
		TestEqual(TEXT("Control profile allows consecutive hits"), Hero->GetShield(), 6.f);
		TickAt(World->TimeSeconds + 1);
		TestEqual(TEXT("Control profile recovers on the first second"), Hero->GetShield(), 7.f);
		Hero->AddExperience(8);
		TestEqual(TEXT("Control profile keeps previous level growth"), Hero->GetMaxHealth(), 12.f);
		return true;
	}

	for (const ERogueliteRole Role : {ERogueliteRole::Swordfighter, ERogueliteRole::Gunner})
	{
		Restart(Role);
		TestEqual(TEXT("Starting health"), Hero->GetHealth(), 6.f);
		TestEqual(TEXT("Starting shield"), Hero->GetShield(), 5.f);
		TestEqual(TEXT("Starting stamina"), Hero->GetStamina(), 100.f);
		for (int Shot = 1; Shot <= 6; ++Shot)
		{
			TickAt(World->TimeSeconds + 2);
			Hero->ReceiveEnemyHit(2);
			if (Shot == 2) TestEqual(TEXT("Second shot only hits shield"), Hero->GetHealth(), 6.f);
			if (Shot == 3) TestEqual(TEXT("Third shot penetrates shield"), Hero->GetHealth(), 5.f);
			TestEqual(TEXT("Death occurs on sixth shot"), Hero->IsDead(), Shot == 6);
		}
		TestEqual(TEXT("Repeated hits prevent passive recovery"), Hero->GetPassiveShieldRestored(), 0.f);
	}

	Restart(ERogueliteRole::Gunner);
	const double Start = World->TimeSeconds;
	Hero->ReceiveEnemyHit(2);
	Hero->InvulnerableUntil = static_cast<float>(Start + .18);
	TickAt(Start + .10);
	Hero->ReceiveEnemyHit(2);
	TestEqual(TEXT("Overlapping dash protects"), Hero->GetShield(), 3.f);
	TickAt(Start + .49);
	Hero->ReceiveEnemyHit(2);
	TestEqual(TEXT("Ordinary protection outlives dash"), Hero->GetShield(), 3.f);
	TestEqual(TEXT("Only ordinary protection counted"), Hero->GetGuardedHitCount(), 1);
	TickAt(Start + .50);
	Hero->ReceiveEnemyHit(2);
	TestEqual(TEXT("Exactly half a second permits damage"), Hero->GetShield(), 1.f);
	TickAt(Start + 4.49);
	TestEqual(TEXT("3.99 seconds since effective hit"), Hero->GetShield(), 1.f);
	auto* Pauser = World->SpawnActor<APlayerState>();
	if (!TestNotNull(TEXT("Pause fixture"), Pauser)) return false;
	World->GetWorldSettings()->SetPauserPlayerState(Pauser);
	TestTrue(TEXT("World entered pause"), World->IsPaused());
	Hero->ReceiveEnemyHit(2);
	Hero->TickResources(20);
	TestEqual(TEXT("Pause holds shield and rejects damage"), Hero->GetShield(), 1.f);
	World->GetWorldSettings()->SetPauserPlayerState(nullptr);
	TickAt(Start + 4.50);
	TestEqual(TEXT("First point at four seconds"), Hero->GetShield(), 2.f);
	TickAt(Start + 5.50);
	TestEqual(TEXT("Second point at five seconds"), Hero->GetShield(), 3.f);
	TickAt(Start + 9.25);
	TestEqual(TEXT("Skipped frames consume due ticks up to cap"), Hero->GetShield(), 5.f);
	TestEqual(TEXT("Passive counter excludes overheal"), Hero->GetPassiveShieldRestored(), 4.f);

	Restart(ERogueliteRole::Gunner);
	TestTrue(TEXT("Charge I circuit fits"), Hero->GrantCircuit(16, 1));
	Hero->ReceiveEnemyHit(5);
	const double BuffStart = World->TimeSeconds;
	TickAt(BuffStart + 3.49);
	TestEqual(TEXT("Charge I preserves the 3.5 second threshold"), Hero->GetShield(), 0.f);
	TickAt(BuffStart + 3.5);
	TestEqual(TEXT("Charge affects delay without increasing the point size"), Hero->GetShield(), 1.f);

	Restart(ERogueliteRole::Swordfighter);
	Hero->ReceiveEnemyHit(7);
	TestEqual(TEXT("Overflow from shield reaches health"), Hero->GetHealth(), 4.f);
	const float ExpectedHealth[] = {5, 5, 9, 9, 10, 10, 10};
	const float ExpectedShield[] = {0, 1, 1, 2, 2, 3, 3};
	const int32 ExpectedCosts[] = {22, 34, 46, 60, 76, 94, 114};
	for (int32 Level = 2; Level <= 8; ++Level)
	{
		Hero->AddExperience(Hero->GetNextLevelExperience());
		TestEqual(TEXT("Level reached"), Hero->GetLevel(), Level);
		TestEqual(TEXT("Experience consumed"), Hero->GetExperience(), 0);
		TestEqual(TEXT("Next experience threshold"), Hero->GetNextLevelExperience(), ExpectedCosts[Level - 2]);
		TestEqual(TEXT("Current HP after growth"), Hero->GetHealth(), ExpectedHealth[Level - 2]);
		TestEqual(TEXT("Current shield after growth"), Hero->GetShield(), ExpectedShield[Level - 2]);
		TestEqual(TEXT("Maximum HP milestones"), Hero->GetMaxHealth(), Level >= 4 ? 10.f : 6.f);
		TestEqual(TEXT("Maximum shield milestones"), Hero->GetMaxShield(), Level >= 7 ? 6.f : 5.f);
	}
	TestEqual(TEXT("Level shield distinct from passive"), Hero->GetLevelShieldRestored(), 3.f);
	Restart(ERogueliteRole::Gunner);
	Hero->ReceiveEnemyHit(1);
	TestEqual(TEXT("Restart clears previous hit protection"), Hero->GetShield(), 4.f);
	TestEqual(TEXT("Restart resets passive counter"), Hero->GetPassiveShieldRestored(), 0.f);
	TestEqual(TEXT("Restart resets level shield counter"), Hero->GetLevelShieldRestored(), 0.f);
	TestEqual(TEXT("Restart resets hit protection counter"), Hero->GetGuardedHitCount(), 0);
	Hero->AddExperience(12 + 22);
	TestEqual(TEXT("Multiple levels in one XP grant"), Hero->GetLevel(), 3);
	TestEqual(TEXT("Multi-level shield reward remains capped"), Hero->GetShield(), 5.f);
	Hero->AddExperience(594 - 34 - 1);
	TestEqual(TEXT("One short of cap"), Hero->GetLevel(), 9);
	TestEqual(TEXT("Progress still visible at level nine"), Hero->GetExperienceReadout(), FString(TEXT("经验 135 / 136")));
	Hero->AddExperience(1);
	TestEqual(TEXT("594 cumulative experience reaches cap"), Hero->GetLevel(), 10);
	TestEqual(TEXT("HUD and build page agree at cap"), Hero->GetExperienceReadout(), FString(TEXT("已满级")));
	Hero->AddExperience(500);
	TestEqual(TEXT("Cap cannot be exceeded"), Hero->GetLevel(), 10);
	TestEqual(TEXT("No banked levels above cap"), Hero->GetExperience(), 0);
	return true;
}

#endif
