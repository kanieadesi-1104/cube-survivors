#include "RogueliteCombatVerification.h"
#include "RogueliteMVP.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMisc.h"

ARogueliteCombatVerification::ARogueliteCombatVerification()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

void ARogueliteCombatVerification::Check(bool Value, const TCHAR* Label)
{
	if (!Value) ++Failures;
	UE_LOG(LogTemp, Display, TEXT("MVP_COMBAT %s %s"), Value ? TEXT("PASS") : TEXT("FAIL"), Label);
}

void ARogueliteCombatVerification::ResetFixture(bool Gun)
{
	for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
	for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Destroy();
	if (Obstacle.IsValid()) Obstacle->Destroy();
	PawnCharacter->SetRole(Gun ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
	PawnCharacter->SetRunActive(true);
	PawnCharacter->SetActorLocation(FVector(0, 0, 100));
	PawnCharacter->GetCharacterMovement()->StopMovementImmediately();
	PawnCharacter->SetActorRotation(FRotator::ZeroRotator);
}

ARogueliteEnemy* ARogueliteCombatVerification::Enemy(const FVector& Location, bool Durable)
{
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ARogueliteEnemy* Spawned = GetWorld()->SpawnActor<ARogueliteEnemy>(Location, FRotator::ZeroRotator, Params);
	Spawned->Configure(Durable ? ERogueliteEnemyType::Guard : ERogueliteEnemyType::Grunt);
	Spawned->SetActorTickEnabled(false);
	Spawned->GetCharacterMovement()->DisableMovement();
	return Spawned;
}

void ARogueliteCombatVerification::Wall(const FVector& Location, const FVector& Scale)
{
	if (Obstacle.IsValid()) Obstacle->Destroy();
	AStaticMeshActor* Box = GetWorld()->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
	Box->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Box->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Box->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	Box->SetActorScale3D(Scale);
	Obstacle = Box;
}

void ARogueliteCombatVerification::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ARogueliteGameMode* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	PawnCharacter = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	if (!Mode || !PawnCharacter || Stage == 99) return;
	// Isolated fixtures: suppress the normal wave timer, not the attack implementation.
	GetWorldTimerManager().ClearAllTimersForObject(Mode);
	const double Now = FPlatformTime::Seconds();
	if (Now < Deadline) return;
	const auto Button = [](FKey Code, bool bDown)
	{
		return FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code, bDown ? IE_Pressed : IE_Released,
			bDown ? 1.f : 0.f, false, FPlatformTime::Cycles64());
	};
	switch (Stage++)
	{
	case 0:
		// Include the visible 0.32 s death recovery before asserting Actor cleanup.
		ResetFixture(false); Front = Enemy(FVector(200, 0, 100), false); Deadline = Now + 2.7; break;
	case 1:
		Check(!Front.IsValid(), TEXT("automatic sword attacks kill and destroy a normal enemy"));
		ResetFixture(false); Front = Enemy(FVector(200, 0, 100)); Wall(FVector(100, 0, 200), FVector(0.1, 3, 4)); Deadline = Now + 2; break;
	case 2:
		Check(Front.IsValid() && Front->GetHealth() == 520, TEXT("sword cannot damage through wall"));
		ResetFixture(false); Front = Enemy(FVector(160, 0, 320)); Deadline = Now + 2; break;
	case 3:
		Check(Front.IsValid() && Front->GetHealth() == 520, TEXT("sword cannot hit a different floor"));
		ResetFixture(true); Front = Enemy(FVector(500, 0, 100), false); Wall(FVector(250, 0, 200), FVector(0.1, 3, 4)); Deadline = Now + 1.4; break;
	case 4:
		Check(Front.IsValid() && Front->GetHealth() == 35, TEXT("rifle cannot damage through wall"));
		Obstacle->Destroy(); Deadline = Now + 1.5; break;
	case 5:
		Check(!Front.IsValid(), TEXT("rifle kills after obstruction is removed"));
		ResetFixture(true); PawnCharacter->GrantChestReward(0, 1);
		Front = Enemy(FVector(500, 0, 100)); Back = Enemy(FVector(700, 0, 100)); Deadline = Now + 0.8; break;
	case 6:
		Check(Front->GetHealth() < 520 && Back->GetHealth() < 520, TEXT("purple rifle chest pierces one extra enemy"));
		PreviousHealth = Back->GetHealth(); Wall(FVector(600, 0, 200), FVector(0.1, 3, 4)); Deadline = Now + 1.2; break;
	case 7:
		Check(Back->GetHealth() == PreviousHealth, TEXT("piercing stops at a wall"));
		ResetFixture(true); PawnCharacter->GrantChestReward(0, 2);
		Front = Enemy(FVector(500, 0, 100)); Back = Enemy(FVector(550, 250, 100)); Deadline = Now + 1.6; break;
	case 8:
		Check(Back->GetHealth() < 520, TEXT("gold rifle chest ricochets every fifth shot"));
		PreviousHealth = Back->GetHealth(); Wall(FVector(525, 125, 200), FVector(1, 0.1, 4)); Deadline = Now + 1.4; break;
	case 9:
		Check(Back->GetHealth() == PreviousHealth, TEXT("ricochet checks obstruction between enemies"));
		ResetFixture(false); PawnCharacter->GrantChestReward(0, 2);
		Front = Enemy(FVector(200, 0, 100)); Back = Enemy(FVector(650, 180, 100)); Deadline = Now + 3.2; break;
	case 10:
		Check(Back->GetHealth() < 520, TEXT("gold sword chest reaches distant enemy on third sweep"));
		PreviousHealth = Back->GetHealth(); Wall(FVector(400, 110, 200), FVector(0.1, 3, 4)); Deadline = Now + 3; break;
	case 11:
		Check(Back->GetHealth() == PreviousHealth, TEXT("blade wave cannot pass through wall"));
		ResetFixture(false); PawnCharacter->GrantChestReward(0, 1);
		Front = Enemy(FVector(300, 0, 100)); Deadline = Now + 1.2; break;
	case 12:
		Check(Front->GetHealth() < 520, TEXT("purple sword chest extends the sweep reach"));
		ResetFixture(false); PawnCharacter->SetRunActive(false);
		Front = Enemy(FVector(120, 0, 100), false); Front->SetActorTickEnabled(true);
		Wall(FVector(60, 0, 200), FVector(0.1, 3, 4)); Deadline = Now + 1.5; break;
	case 13:
		Check(PawnCharacter->GetHealth() == PawnCharacter->GetMaxHealth() && PawnCharacter->GetShield() == PawnCharacter->GetMaxShield(), TEXT("enemy melee cannot damage through wall"));
		Obstacle->Destroy(); Deadline = Now + 1.5; break;
	case 14:
		Check(PawnCharacter->GetHealth() < PawnCharacter->GetMaxHealth() || PawnCharacter->GetShield() < PawnCharacter->GetMaxShield(), TEXT("enemy melee damages after removing wall"));
		ResetFixture(false); PawnCharacter->SetRunActive(false);
		Front = Enemy(FVector(120, 0, 320), false); Front->SetActorTickEnabled(true); Deadline = Now + 1.5; break;
	case 15:
	{
		Check(PawnCharacter->GetHealth() == PawnCharacter->GetMaxHealth() && PawnCharacter->GetShield() == PawnCharacter->GetMaxShield(), TEXT("enemy melee cannot hit across floors"));
		ResetFixture(false);
		bool EconomyValid = true;
		for (int32 Tier = 0; Tier < 3; ++Tier)
		{
			PawnCharacter->SetRole(ERogueliteRole::Swordfighter);
			ARogueliteChest* TestChest = GetWorld()->SpawnActor<ARogueliteChest>(FVector(0, 300, 70), FRotator::ZeroRotator);
			TestChest->Configure(Tier);
			const int32 Price = TestChest->GetPrice();
			PawnCharacter->AddGold(Price - 1); TestChest->Interact(PawnCharacter);
			EconomyValid &= TestChest->CanInteract() && PawnCharacter->GetGold() == Price - 1;
			PawnCharacter->AddGold(1); TestChest->Interact(PawnCharacter);
			EconomyValid &= !TestChest->CanInteract() && PawnCharacter->GetGold() == 0;
			PawnCharacter->AddGold(7); TestChest->Interact(PawnCharacter);
			EconomyValid &= PawnCharacter->GetGold() == 7;
			TestChest->Destroy();
		}
		Check(EconomyValid, TEXT("all chest tiers reject insufficient funds, charge exact price, and cannot charge twice"));
		PawnCharacter->SetRole(ERogueliteRole::Swordfighter); PawnCharacter->SetRunActive(true);
		TArray<int32> Counts; Counts.Init(0, 6);
		bool ChoicesValid = true; bool SawFallback = false;
		for (int32 Level = 0; Level < 40; ++Level)
		{
			PawnCharacter->AddExperience(PawnCharacter->GetNextLevelExperience());
			TSet<int32> Offered;
			for (int32 Index = 0; Index < 3; ++Index)
			{
				const int32 Kind = PawnCharacter->GetUpgradeKind(Index); Offered.Add(Kind);
				ChoicesValid &= Kind >= 0 && Kind <= 8;
				if (Kind >= 0 && Kind < 6) ChoicesValid &= Counts[Kind] < (Kind < 3 ? 5 : 4);
			}
			ChoicesValid &= Offered.Num() == 3;
			const int32 Chosen = PawnCharacter->GetUpgradeKind(Level % 3);
			if (Chosen >= 0 && Chosen < 6) ++Counts[Chosen]; else SawFallback = true;
			PawnCharacter->ChooseUpgrade(Level % 3);
		}
		Check(ChoicesValid && SawFallback && !PawnCharacter->HasPendingUpgrade(), TEXT("40 level-ups keep unique choices, exclude capped upgrades, and use fallback rewards"));
		ResetFixture(true); Front = Enemy(FVector(500, 0, 100));
		if (APlayerController* PC = Cast<APlayerController>(PawnCharacter->GetController()))
		{
			PC->SetControlRotation(FRotator(-15, 0, 0));
			PC->PlayerInput->InputKey(Button(EKeys::RightMouseButton, true));
		}
		Deadline = Now + 0.15;
		break;
	}
	case 16:
		Check(!PawnCharacter->GetLockedTargetLabel().IsEmpty(), TEXT("RMB input locks a guard target"));
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::RightMouseButton, false));
		Deadline = Now + 0.1; break;
	case 17:
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::RightMouseButton, true));
		Deadline = Now + 0.1; break;
	case 18:
		Check(PawnCharacter->GetLockedTargetLabel().IsEmpty(), TEXT("RMB input releases target lock"));
		PawnCharacter->SetLockedTarget(Front.Get()); Front->Destroy(); Deadline = Now + 0.3; break;
	case 19:
		Check(PawnCharacter->GetLockedTargetLabel().IsEmpty(), TEXT("destroyed target releases lock"));
		ResetFixture(false); PawnCharacter->SetRunActive(false);
		Wall(FVector(180, 0, 200), FVector(0.4, 6, 4));
		Cast<APlayerController>(PawnCharacter->GetController())->SetControlRotation(FRotator::ZeroRotator);
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::W, true));
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::LeftShift, true));
		Deadline = Now + 0.4; break;
	case 20:
		Check(PawnCharacter->GetDashCooldownRemaining() > 0 && PawnCharacter->GetActorLocation().X < 150 && PawnCharacter->GetActorLocation().X > 40, TEXT("movement and dash stop at physical wall"));
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::W, false));
		Cast<APlayerController>(PawnCharacter->GetController())->PlayerInput->InputKey(Button(EKeys::LeftShift, false));
		ResetFixture(true); Front = Enemy(FVector(500, 0, 400));
		Wall(FVector(300, 0, 250), FVector(6, 6, 0.3)); Deadline = Now + 1.0; break;
	case 21:
		Check(Front.IsValid() && Front->GetHealth() == 520, TEXT("rifle cannot hit through an intervening upper floor"));
		UE_LOG(LogTemp, Display, TEXT("MVP_COMBAT COMPLETE failures=%d"), Failures);
		Stage = 99; FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0); break;
	default: break;
	}
}

