#include "RogueliteWeaponVerification.h"
#include "RogueliteMVP.h"
#include "RogueliteHostileProjectile.h"
#include "Camera/CameraActor.h"
#include "GameFramework/HUD.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

namespace
{
	const FVector FixtureOrigin(0, 0, 2650);
	const TCHAR* MeshNames[] = {TEXT("SM_Greatsword"), TEXT("SM_Knife"), TEXT("SM_Katana"), TEXT("SM_Pistol"), TEXT("SM_SMG"), TEXT("SM_Rifle")};
	const float Damage[] = {24, 5, 18, 14, 6.5f, 18};
	const ERogueliteEnemyType FoeSamples[] = {ERogueliteEnemyType::RuinsMite, ERogueliteEnemyType::Runner, ERogueliteEnemyType::Grunt, ERogueliteEnemyType::Bulwark};
	// First-appearance health from encounters.md. These fixtures face away
	// from the player, so even the bulwark receives the full knife damage.
	constexpr float ExpectedHealth[] = {16, 24, 40, 90};
	static_assert(UE_ARRAY_COUNT(FoeSamples) == UE_ARRAY_COUNT(ExpectedHealth));
	// (Center distance, lateral angle) after the swing direction has been committed.
	const FVector2D KnifeCases[] = {{86, -52}, {86, 52}, {170, 0}, {210, 0}, {90, 155}};
}
ARogueliteWeaponVerification::ARogueliteWeaponVerification()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}
void ARogueliteWeaponVerification::Check(bool Passed, const TCHAR* Label)
{
	if (!Passed) ++Failures;
	UE_LOG(LogTemp, Display, TEXT("WEAPON_V3 %s index=%d %s"), Passed ? TEXT("PASS") : TEXT("FAIL"), Index, Label);
}
void ARogueliteWeaponVerification::Advance(int32 Phase, float Delay)
{
	Stage = Phase;
	Deadline = GetWorld()->GetTimeSeconds() + Delay;
}
void ARogueliteWeaponVerification::Key(FKey Code, bool Press)
{
	PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Code,
		Press ? IE_Pressed : IE_Released, Press ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
}
void ARogueliteWeaponVerification::Finish()
{
	PC->PlayerInput->FlushPressedKeys();
	if (PortraitCamera.IsValid())
	{
		PC->SetViewTarget(Hero);
		if (AHUD* HUD = PC->GetHUD()) HUD->bShowHUD = bPortraitHUD;
		PortraitCamera->Destroy();
	}
	if (PortraitBay.IsValid()) PortraitBay->Destroy();
	Stage = 999;
	UE_LOG(LogTemp, Display, TEXT("WEAPON_V3 COMPLETE failures=%d"), Failures);
	FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}
void ARogueliteWeaponVerification::AimAtHead()
{
	PC->SetControlRotation(Hero->ViewRotationTo(Target->GetHeadAimPoint()));
}
bool ARogueliteWeaponVerification::HasAuthoredMesh(int32 Family) const
{
	return Weapon && Weapon->GetStaticMesh() && Family >= 0 && Family < int32(UE_ARRAY_COUNT(MeshNames)) &&
		Weapon->GetStaticMesh()->GetName() == MeshNames[Family];
}
void ARogueliteWeaponVerification::PrepareWeapon()
{
	const bool Gun = Index >= 3;
	Hero->SetRole(Gun ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
	Hero->SetRunActive(true);
	Hero->EquipWeapon(Index);
	PC->SetControlRotation(FRotator::ZeroRotator);
	Target->SetActorLocation(FixtureOrigin + FVector(Gun ? 520 : 98, 0, 0));
	Hero->SetActorRotation(FRotator::ZeroRotator);
	if (!Gun)
	{
		PC->SetControlRotation(FRotator(-10, 145, 0));
		Key(EKeys::RightMouseButton, true);
	}
	Check(HasAuthoredMesh(Index), TEXT("authored mesh bound at the gameplay grip"));
	Check(FMath::IsNearlyEqual(Hero->GetWeaponDamage(), Damage[Index]), TEXT("independent damage profile"));
	bSawAnimation = false;
	Advance(2, .2f);
}
void ARogueliteWeaponVerification::EndWeapon()
{
	Key(EKeys::LeftMouseButton, false);
	Key(EKeys::RightMouseButton, false);
	if (++Index < 6) Advance(1, .15f);
	else Advance(30, .2f);
}
void ARogueliteWeaponVerification::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Stage >= 999) return;
	if (!Started) Started = FPlatformTime::Seconds();
	PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
	Hero = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
	auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
	if (!Hero || !PC->PlayerInput || !Mode) return;
	if (FPlatformTime::Seconds() - Started > (Stage >= 110 ? 140. : 100.)) { Check(false, TEXT("fixture timeout")); Finish(); return; }
	GetWorldTimerManager().ClearAllTimersForObject(Mode);
	if (Stage && !Target.IsValid()) { Check(false, TEXT("fixture target disappeared")); Finish(); return; }
	const float Now = GetWorld()->GetTimeSeconds();
	if (Stage == 3 || Stage == 4 || Stage == 6 || Stage == 8)
		bSawAnimation |= !Rest.Equals(Weapon->GetComponentTransform(), .01f);
	if (Now + KINDA_SMALL_NUMBER < Deadline) return;
	if (Stage >= 110) { TickPortraits(); return; }
	switch (Stage)
	{
	case 0:
	{
		if (!Mode->IsRunStarted()) PC->StartGame(ERogueliteRole::Swordfighter);
		AddTickPrerequisiteActor(Hero);
		Hero->SetActorLocation(FixtureOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		Hero->GetCharacterMovement()->DisableMovement();
		TArray<UStaticMeshComponent*> Meshes;
		Hero->GetComponents(Meshes);
		for (UStaticMeshComponent* Mesh : Meshes) if (Mesh->GetFName() == TEXT("WeaponMesh")) Weapon = Mesh;
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Target = GetWorld()->SpawnActor<ARogueliteEnemy>(FixtureOrigin + FVector(620, 0, 0), FRotator::ZeroRotator, Spawn);
		if (!Weapon || !Target.IsValid()) { Check(false, TEXT("fixture assets missing")); Finish(); return; }
		Target->Configure(ERogueliteEnemyType::Grunt, 100.f);
		Target->SetActorTickEnabled(false);
		Target->GetCharacterMovement()->DisableMovement();
		Advance(1, .25f);
		break;
	}
	case 1: PrepareWeapon(); break;
	case 2:
		if (Index < 3)
		{
			Check(!Hero->IsManualAiming() && Hero->GetCombatTarget() == Target.Get() &&
				FVector::DotProduct(Hero->GetCurrentAimDirection(), FVector::ForwardVector) > .99f,
				TEXT("swords ignore held RMB and keep the nearby target despite camera facing away"));
		}
		BeforeHealth = Target->GetHealth();
		BeforeShots = Hero->GetAcceptedAttackCount();
		BeforeDeflections = Hero->GetDeflectedCount();
		Rest = Weapon->GetComponentTransform();
		Key(EKeys::LeftMouseButton, true);
		Advance(Index < 3 ? 3 : 6);
		break;
	case 3:
		if (Index == 1) Key(EKeys::LeftMouseButton, false);
		if (Hero->GetSwordCyclePhase() < .32f) break;
		// A live projectile travels across the blade near its middle; its own Tick decides the result.
		{
			const FVector Point = Weapon->GetComponentLocation() + Weapon->GetUpVector() * (Index == 1 ? 20.f : 48.f);
			Bolt = GetWorld()->SpawnActor<ARogueliteHostileProjectile>(Point, FRotator::ZeroRotator);
			if (Bolt.IsValid()) Bolt->Launch(Target.Get(), FVector::UpVector, 3, 2);
		}
		Advance(4, .75f);
		break;
	case 4:
		Check(Hero->GetAcceptedAttackCount() == BeforeShots + 1 && !Hero->IsSwordSwinging(), TEXT("greatsword and katana hold, or a knife tap, produce one closed attack"));
		Check(FMath::IsNearlyEqual(BeforeHealth - Target->GetHealth(), Damage[Index], .02f), TEXT("sweep applies weapon damage once"));
		Check(bSawAnimation && Hero->GetSwordRestTransform().Equals(Hero->GetSwordRelativeTransform(), .01f), TEXT("observed weapon movement and return to rest"));
		Check(!Bolt.IsValid() && Hero->GetDeflectedCount() == BeforeDeflections + 1, TEXT("live projectile destroyed by active blade"));
		Check(!Hero->TryDeflectProjectile(Hero->GetActorLocation(), Hero->GetActorLocation() + FVector(100,0,0), 12), TEXT("recovered weapon cannot erase bullets"));
		if (Index == 1)
		{
			Key(EKeys::LeftMouseButton, false);
			Key(EKeys::RightMouseButton, false);
			Advance(40, .1f);
		}
		else EndWeapon();
		break;
	case 6:
		if (Hero->GetAcceptedAttackCount() < BeforeShots + 1 || !bSawAnimation) break;
		Key(EKeys::LeftMouseButton, false);
		Check(Hero->GetMagazineAmmo() == Hero->GetMagazineCapacity() - 1, TEXT("trigger consumes a round"));
		Check(FMath::IsNearlyEqual(BeforeHealth - Target->GetHealth(), Damage[Index], .02f), TEXT("hip-fired body hit uses base damage"));
		Check(!Hero->TryDeflectProjectile(Hero->GetActorLocation(), Hero->GetActorLocation()+FVector(100, 0, 0), 12), TEXT("guns cannot dispel"));
		Advance(7, .32f); break;
	case 7:
		bSawAnimation = false;
		Rest = Weapon->GetComponentTransform();
		Key(EKeys::R, true);
		Advance(8, .18f); break;
	case 8:
		Key(EKeys::R, false);
		Check(Hero->IsReloading() && bSawAnimation && Hero->GetMagazineAmmo() < Hero->GetMagazineCapacity(), TEXT("manual R starts animated reload before refill"));
		Advance(9, 1.82f); break;
	case 9:
		Check(!Hero->IsReloading() && Hero->GetMagazineAmmo() == Hero->GetMagazineCapacity(), TEXT("manual reload fills magazine"));
		AimAtHead();
		Key(EKeys::RightMouseButton, true);
		Advance(10, .6f); break;
	case 10:
		AimAtHead();
		BeforeShots = Hero->GetAcceptedAttackCount();
		BeforeHealth = Target->GetHealth();
		Key(EKeys::LeftMouseButton, true);
		Advance(11); break;
	case 11:
		if (Hero->GetAcceptedAttackCount() < BeforeShots + 1) break;
		Check(Hero->IsManualAiming() && Hero->GetHeadshotCount() > 0 && FMath::IsNearlyEqual(BeforeHealth - Target->GetHealth(), Damage[Index] * 2, .02f), TEXT("aimed center-ray head hit deals double damage"));
		if (Index == 3) Advance(12, .5f); else Advance(13);
		break;
	case 12:
		Check(Hero->GetAcceptedAttackCount() == BeforeShots + 1, TEXT("held pistol is semiautomatic"));
		Key(EKeys::LeftMouseButton, false); Advance(14, .34f); break;
	case 13:
		if (!Hero->IsReloading()) break;
		Check(Hero->GetMagazineAmmo() == 0 && Hero->GetAcceptedAttackCount() - BeforeShots == Hero->GetMagazineCapacity(), TEXT("held automatic weapon fires magazine and triggers empty reload"));
		Key(EKeys::LeftMouseButton, false); Advance(15, 1.86f); break;
	case 14:
		if (Hero->IsReloading()) { Advance(15, 1.15f); break; }
		Key(EKeys::LeftMouseButton, true); Advance(16, .05f); break;
	case 16:
		Key(EKeys::LeftMouseButton, false); Advance(14, .34f); break;
	case 15:
		Check(!Hero->IsReloading() && Hero->GetMagazineAmmo() == Hero->GetMagazineCapacity(), TEXT("empty magazine reload completed"));
		Key(EKeys::RightMouseButton, false);
		Target->SetActorLocation(FixtureOrigin + FVector(1500, 0, 0));
		Hero->SetActorRotation(FRotator(0, 90, 0));
		Advance(20, .2f); break;
	case 20:
		Check(!Hero->GetCombatTarget(), TEXT("unfocused firearm requires manual direction at fifteen metres"));
		AimAtHead();
		Key(EKeys::RightMouseButton, true);
		Advance(21, .5f); break;
	case 21:
		BeforeHealth = Target->GetHealth();
		BeforeShots = Hero->GetHeadshotCount();
		Key(EKeys::LeftMouseButton, true);
		Advance(22, .045f); break;
	case 22:
	{
		const float Observed = BeforeHealth - Target->GetHealth();
		const float Ratio = Observed / (Damage[Index] * 2);
		// Physical hit distance is measured muzzle-to-capsule, slightly under 15 m.
		const FVector2D Expected[] = {{.81, .87}, {.58, .64}, {.93, .98}};
		const FVector2D Band = Expected[Index - 3];
		Check(Hero->GetHeadshotCount() == BeforeShots + 1 && Ratio >= Band.X && Ratio <= Band.Y, TEXT("manual long-range headshot uses distinct weapon falloff"));
		UE_LOG(LogTemp, Display, TEXT("BALANCE_GUN index=%d near_body=%.2f far_head=%.2f retained_fraction=%.3f"), Index, Damage[Index], Observed, Ratio);
		EndWeapon(); break;
	}
	case 30:
		Hero->SetRole(ERogueliteRole::Gunner); Hero->SetRunActive(true);
		Hero->ApplyChestReward(2); Hero->ApplyChestReward(1);
		for (int32 Repeat = 0; Repeat != 3; ++Repeat) Hero->ApplyChestReward(0);
		Check(Hero->GetWeaponIndex() == 3 && Hero->IsWeaponUnlocked(4) && Hero->IsWeaponUnlocked(5), TEXT("gold then silver unlock both offhands and preserve starting pistol"));
		Hero->EquipWeapon(5);
		Key(EKeys::Q, true); Advance(31,.08f); break;
	case 31:
		Check(Hero->GetWeaponIndex() == 3, TEXT("Q cycles to retained pistol"));
		Key(EKeys::Q, false); Advance(32,.06f); break;
	case 32: Key(EKeys::Q, true); Advance(33,.08f); break;
	case 33:
		Check(Hero->GetWeaponIndex() == 4, TEXT("Q cycles to retained SMG"));
		Key(EKeys::Q, false);
		Hero->SetRole(ERogueliteRole::Swordfighter); Hero->SetRunActive(true);
		Hero->ApplyChestReward(1);
		Hero->EquipWeapon(1);
		Check(Hero->GrantCircuit(12, 2) && Hero->GrantCircuit(13, 2), TEXT("fit rank II damage and frequency circuits"));
		Check(!Hero->GrantCircuit(12, 2) && !Hero->GrantCircuit(13, 2), TEXT("duplicates cannot stack past rank II"));
		Check(FMath::IsNearlyEqual(Hero->GetWeaponDamage(),5.6f) && FMath::IsNearlyEqual(Hero->GetAttackIntervalSeconds(),.1f/1.1f),
			TEXT("knife damage and frequency use percentage bonuses"));
		Target->Configure(ERogueliteEnemyType::RuinsMite,1.f);
		Target->SetActorLocation(FixtureOrigin+FVector(94,0,0));
		Key(EKeys::LeftMouseButton,true); Advance(70); break;
	case 70:
		Key(EKeys::LeftMouseButton,false); Advance(71,.16f); break;
	case 71:
		Check(Target.IsValid() && Target->IsAlive() && Target->GetMaxHealth() == ExpectedHealth[0] &&
			FMath::IsNearlyEqual(Target->GetHealth(), ExpectedHealth[0] - 5.6f, .01f),
			TEXT("a rank-II sharpened knife tap leaves the full-strength mite with 10.4 HP"));
		Index = 0;
		Advance(72, .2f); break;
	case 72:
	{
		// Exercise the twelve alternate forms with the same real key path,
		// collision queries and gameplay grip as the six basic families.
		const int32 Family = Index / 2, Variant = 1 + Index % 2;
		Hero->SetRole(Family < 3 ? ERogueliteRole::Swordfighter : ERogueliteRole::Gunner);
		Hero->SetRunActive(true);
		Hero->ConfigureStartingLoadout(Family, 0, 0, true);
		Hero->SetActorLocation(FixtureOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		Hero->SetActorRotation(FRotator::ZeroRotator);
		Hero->GetCharacterMovement()->DisableMovement();
		PC->SetControlRotation(FRotator::ZeroRotator);
		Target->Configure(ERogueliteEnemyType::Grunt, 100.f);
		Target->GetCharacterMovement()->DisableMovement();
		Target->SetActorLocation(FixtureOrigin + FVector(Family < 3 ? 98 : 420, 0, 0));
		Target->SetActorRotation(FRotator::ZeroRotator);
		const FString Preview = Hero->WeaponLabel(Family, Variant);
		Check(Hero->GrantVariant(Family, Variant) && Hero->GetWeaponVariant(Family) == Variant &&
			Hero->GetWeaponReadout().Contains(Preview) && Hero->WeaponDescription(Family, Variant).Len() > 16,
			TEXT("variant preview and equipped card agree"));
		Check(Weapon->GetStaticMesh() && Weapon->GetStaticMesh()->GetName() == MeshNames[Family],
			TEXT("variant preserves its authored weapon grip"));
		Advance(73, .46f); break;
	}
	case 73:
		BeforeShots = Hero->GetAcceptedAttackCount();
		BeforeHealth = Target->GetHealth();
		Key(EKeys::LeftMouseButton, true); Advance(74); break;
	case 74:
		Key(EKeys::LeftMouseButton, false); Advance(75, .9f); break;
	case 75:
	{
		// Stationary hip fire, prepared calibration, both return-sword
		// passes, no relic or route multipliers.
		constexpr float Expected[] = {27.6f, 21.6f, 5.f, 4.5f, 16.2f, 20.7f, 14.f, 12.6f, 5.85f, 6.5f, 18.f, 24.3f};
		const float Observed = BeforeHealth - Target->GetHealth();
		UE_LOG(LogTemp, Display, TEXT("ARMORY_INPUT family=%d variant=%d form=%s expected=%.2f observed=%.2f shots=%d"),
			Index / 2, 1 + Index % 2, Hero->GetWeaponName(), Expected[Index], Observed, Hero->GetAcceptedAttackCount() - BeforeShots);
		Check(Hero->GetAcceptedAttackCount() == BeforeShots + 1 && FMath::IsNearlyEqual(Observed, Expected[Index], .03f),
			TEXT("one alternate-form attack yields its expected contact damage"));
		if (++Index < UE_ARRAY_COUNT(Expected)) Advance(72);
		else Advance(80);
		break;
	}
	case 80:
		Hero->SetRole(ERogueliteRole::Gunner);
		Hero->SetRunActive(true);
		Hero->ConfigureStartingLoadout(3, 2, 1, true);
		Hero->GrantVariant(4, 2);
		Hero->GrantVariant(5, 1);
		Hero->GrantCircuit(11, 2);
		Key(EKeys::One, true); Advance(81, .22f); break;
	case 81:
		Key(EKeys::One, false);
		Check(Hero->GetWeaponIndex() == 3, TEXT("number one selects pistol"));
		BeforeShots = Hero->GetAcceptedAttackCount();
		BeforeHealth = Target->GetHealth();
		Key(EKeys::LeftMouseButton, true); Advance(82, .04f); break;
	case 82:
		Key(EKeys::LeftMouseButton, false);
		Check(Hero->GetMagazineAmmo() == 8, TEXT("pistol magazine contains eight after the first shot"));
		Check(FMath::IsNearlyEqual(BeforeHealth - Target->GetHealth(), 14.f * .90f * 1.18f, .03f),
			TEXT("a real family swap primes the first direct contact with phase II"));
		Key(EKeys::Two, true); Advance(83, .18f); break;
	case 83:
		Key(EKeys::Two, false);
		Check(Hero->GetWeaponIndex() == 4 && Hero->GetAttackCooldownRemaining() > 0,
			TEXT("number two selects SMG but long pistol interval outlasts switch preparation"));
		Key(EKeys::LeftMouseButton, true); Advance(84, .03f); break;
	case 84:
		Key(EKeys::LeftMouseButton, false);
		Check(Hero->GetAcceptedAttackCount() == BeforeShots + 1 && Hero->GetMagazineAmmo() == 24,
			TEXT("fast family switch cannot borrow another shot"));
		Key(EKeys::Three, true); Advance(85, .2f); break;
	case 85:
		Key(EKeys::Three, false);
		Check(Hero->GetWeaponIndex() == 5 && Hero->GetMagazineAmmo() == 12,
			TEXT("number three selects a piercing rifle with its own magazine"));
		Key(EKeys::One, true); Advance(86, .2f); break;
	case 86:
		Key(EKeys::One, false);
		Check(Hero->GetMagazineAmmo() == 8, TEXT("return to pistol restores unspent rounds"));
		Key(EKeys::R, true); Advance(87, .15f); break;
	case 87:
		Key(EKeys::R, false);
		Check(Hero->IsReloading(), TEXT("active reload can be interrupted"));
		Hero->GetCharacterMovement()->GravityScale = 0.f;
		Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Key(EKeys::LeftShift, true); Advance(88, .3f); break;
	case 88:
		Key(EKeys::LeftShift, false);
		Hero->GetCharacterMovement()->DisableMovement();
		Check(!Hero->IsReloading() && Hero->GetMagazineAmmo() == 8 && Hero->GetCompletedDashCount() == 1,
			TEXT("dash cancels reload without granting ammo"));
		Check(Hero->GrantVariant(3, 1) && Hero->GetMagazineAmmo() == 6,
			TEXT("switching after cancellation floors the remaining magazine fraction"));
		Key(EKeys::C, true); Advance(89, .34f); break;
	case 89:
		Key(EKeys::C, false);
		Check(Hero->GetSkillCooldownRemaining() > 17.f && Hero->GetMagazineAmmo() == 7,
			TEXT("skill key spends slide cooldown and caps the refill at new capacity"));
		Key(EKeys::V, true); Advance(90, .15f); break;
	case 90:
		Key(EKeys::V, false);
		Check(Hero->GetBurstRemaining() == 0 && Hero->GetBurstCharge() < Hero->GetBurstCost(),
			TEXT("empty burst key cannot bypass charge"));
		Key(EKeys::B, true); Advance(91); break;
	case 91:
		Key(EKeys::B, false);
		Check(PC->Page && PC->Page->Title == TEXT("本局构筑") && UGameplayStatics::IsGamePaused(GetWorld()),
			TEXT("build key pauses the world and opens loadout"));
		PC->AcceptPage(1);
		Check(PC->Page && PC->Page->Items.IsValidIndex(0) && PC->Page->Items[0].Detail.Contains(TEXT("余响手枪")) &&
			PC->Page->Items[0].Detail.Contains(TEXT("7 / 7")), TEXT("build details reflect the equipped form and current ammo"));
		PC->BackPage();
		PC->BackPage();
		Check(PC->IsGameplayInputAllowed() && !UGameplayStatics::IsGamePaused(GetWorld()),
			TEXT("back from build hotkey returns to gameplay"));
		Advance(92, .2f); break;
	case 92:
		// A fresh magazine and two infused rounds, through the ordinary
		// input path. The second bullet must consume the mark, not stack DoT.
		Hero->SetRole(ERogueliteRole::Gunner);
		Hero->SetRunActive(true);
		Hero->ConfigureStartingLoadout(3, 0, 0, true);
		Hero->SetActorLocation(FixtureOrigin, false, nullptr, ETeleportType::TeleportPhysics);
		Hero->SetActorRotation(FRotator::ZeroRotator);
		Hero->GetCharacterMovement()->DisableMovement();
		PC->SetControlRotation(FRotator::ZeroRotator);
		Target->Configure(ERogueliteEnemyType::Grunt, 100.f);
		Target->GetCharacterMovement()->DisableMovement();
		Target->SetActorLocation(FixtureOrigin + FVector(420, 0, 0));
		Hero->BeginCombatRoom();
		Check(Hero->GrantCircuit(0, 2) && Hero->GrantCircuit(4, 2) &&
			Hero->GetInfusionOrder().Contains(TEXT("◆火")), TEXT("two elemental circuits prime fire first"));
		Advance(93, .22f); break;
	case 93:
		BeforeHealth = Target->GetHealth();
		Key(EKeys::LeftMouseButton, true); Advance(94, .05f); break;
	case 94:
		Key(EKeys::LeftMouseButton, false);
		Check(FMath::IsNearlyEqual(BeforeHealth - Target->GetHealth(), 14.f, .04f) &&
			Hero->GetInfusionOrder().Contains(TEXT("◆水")), TEXT("direct pistol hit ignites and advances to water"));
		Key(EKeys::B, true); Advance(95); break;
	case 95:
		Key(EKeys::B, false);
		PC->AcceptPage(3);
		Check(PC->Page && PC->Page->Items.IsValidIndex(1) &&
			PC->Page->Items[1].Detail.Contains(Hero->GetInfusionOrder()) && UGameplayStatics::IsGamePaused(GetWorld()),
			TEXT("circuit panel shows the exact pending infusion"));
		{
			FString Folder;
			if (FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), Folder))
			{
				IFileManager::Get().MakeDirectory(*Folder, true);
				FScreenshotRequest::RequestScreenshot(Folder / TEXT("circuit-order-card.png"), true, false);
			}
		}
		MenuOpenedAt = FPlatformTime::Seconds();
		BeforeHealth = Target->GetHealth();
		StartTime = Hero->GetAttackCooldownRemaining();
		Advance(96); break;
	case 96:
		if (FPlatformTime::Seconds() - MenuOpenedAt < 1.1) break;
		Check(FMath::IsNearlyEqual(StartTime, Hero->GetAttackCooldownRemaining(), .002f) &&
			BeforeHealth == Target->GetHealth(), TEXT("menu freezes attack readiness and the burning target"));
		PC->BackPage();
		PC->BackPage();
		Advance(97, .78f); break;
	case 97:
		Key(EKeys::LeftMouseButton, true); Advance(98, .06f); break;
	case 98:
		Key(EKeys::LeftMouseButton, false);
		Check(Hero->GetInfusionOrder().Contains(TEXT("◆火")) && Hero->GetMagazineAmmo() == 7 &&
			Hero->GetDamageBreakdown().Contains(TEXT("蒸汽 8.0")) && Hero->GetWeaponPerformance().Contains(TEXT("2 / 2")),
			TEXT("second physical bullet produces one steam reaction without extra weapon credit"));
		BeforeHealth = Target->GetHealth();
		Advance(99, 1.10f); break;
	case 99:
		Check(BeforeHealth == Target->GetHealth(), TEXT("consumed burn deals no later tick"));
		if (!FParse::Param(FCommandLine::Get(), TEXT("weaponportraits")) || !BeginPortraits()) Finish();
		break;
	case 40:
		Target->SetActorLocation(FixtureOrigin + FVector(98, 0, 0));
		BeforeHealth = Target->GetHealth();
		Hero->BeginTrigger();
		Hero->EndTrigger();
		{
			const FVector2D Test = KnifeCases[KnifeCase];
			const FVector Offset = FVector::ForwardVector.RotateAngleAxis(Test.Y, FVector::UpVector) * Test.X;
			Target->SetActorLocation(FixtureOrigin + Offset);
		}
		Advance(42, .31f); break;
	case 42:
	{
		const float Observed = BeforeHealth - Target->GetHealth();
		const float Expected = KnifeCase < 3 ? Damage[1] : 0.f;
		Check(FMath::IsNearlyEqual(Observed, Expected, .02f), TEXT("committed knife thrust detects capsule sides and tip; rear and distant cases stay undamaged"));
		UE_LOG(LogTemp, Display, TEXT("BALANCE_KNIFE contact_case=%d cm=%.0f degrees=%.0f damage=%.2f"), KnifeCase, KnifeCases[KnifeCase].X, KnifeCases[KnifeCase].Y, Observed);
		if (++KnifeCase < UE_ARRAY_COUNT(KnifeCases)) Advance(40, .05f);
		else Advance(43);
		break;
	}
	case 43:
	{
		Target->SetActorLocation(FixtureOrigin + FVector(0, 2500, 0));
		FActorSpawnParameters Spawn;
		Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		KnifeDummy = GetWorld()->SpawnActor<ARogueliteEnemy>(FixtureOrigin + FVector(94, 0, 0), FRotator::ZeroRotator, Spawn);
		if (!KnifeDummy.IsValid()) { Check(false, TEXT("spawn standard patrol foe")); Finish(); break; }
		KnifeDummy->Configure(FoeSamples[EnemySample], 1.f);
		KnifeDummy->SetActorTickEnabled(false);
		KnifeDummy->GetCharacterMovement()->DisableMovement();
		BeforeShots = Hero->GetAcceptedAttackCount();
		MeasuredHealth = KnifeDummy->GetHealth();
		Check(MeasuredHealth == ExpectedHealth[EnemySample] && MeasuredHealth == KnifeDummy->GetMaxHealth(),
			TEXT("fixture has the full first-appearance health for this species"));
		LandedHits = 0;
		Advance(44, .1f); break;
	}
	case 44:
		Key(EKeys::LeftMouseButton, true); Advance(45); break;
	case 45:
	{
		const float HP = KnifeDummy.IsValid() ? KnifeDummy->GetHealth() : 0.f;
		if (HP < MeasuredHealth)
		{
			if (!FMath::IsNearlyEqual(HP, FMath::Max(0.f, MeasuredHealth - Damage[1]), .01f))
				Check(false, TEXT("a single knife contact must remove five HP or the remainder"));
			if (++LandedHits == 1) FirstKnifeHitTime = Now;
			MeasuredHealth = HP;
		}
		if (HP > 0.f) break;
		Key(EKeys::LeftMouseButton, false);
		const float Elapsed = Now - FirstKnifeHitTime;
		const float Hz = (LandedHits - 1) / FMath::Max(.001f, Elapsed);
		const int32 RequiredHits = FMath::CeilToInt(ExpectedHealth[EnemySample] / Damage[1]);
		Check(LandedHits == RequiredHits && LandedHits == Hero->GetAcceptedAttackCount() - BeforeShots,
			TEXT("each committed thrust lands once and a full-health enemy takes multiple contacts"));
		Check(FMath::Abs(Elapsed - (LandedHits-1)*.1f) < .065f, TEXT("held knife maintains its ten thrusts per second cadence"));
		UE_LOG(LogTemp, Display, TEXT("KNIFE_V5 sample=%d hits=%d first_to_last=%.3f hz=%.2f hp=%.0f expected=%d committed=%d"),
			EnemySample, LandedHits, Elapsed, Hz, ExpectedHealth[EnemySample], RequiredHits,
			Hero->GetAcceptedAttackCount() - BeforeShots);
		if (++EnemySample < UE_ARRAY_COUNT(FoeSamples)) Advance(43, .2f);
		else Advance(50, .2f);
		break;
	}
	case 50:
	{
		Target->SetActorLocation(FixtureOrigin + FVector(96, 0, 0));
		Crowd.Add(Target);
		for (float Side : {-88.f, 88.f})
		{
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Extra = GetWorld()->SpawnActor<ARogueliteEnemy>(FixtureOrigin + FVector(106,Side,0), FRotator::ZeroRotator, Spawn);
			if (!Extra) { Check(false,TEXT("spawn crowd fixture")); Finish(); return; }
			Extra->Configure(ERogueliteEnemyType::Grunt, 10.f);
			Extra->SetActorTickEnabled(false);
			Extra->GetCharacterMovement()->DisableMovement();
			Crowd.Add(Extra);
		}
		Advance(51,.1f); break;
	}
	case 51:
		CrowdHealth.Reset();
		for (const auto& Foe : Crowd) CrowdHealth.Add(Foe->GetHealth());
		Key(EKeys::LeftMouseButton,true); Advance(52); break;
	case 52:
		Key(EKeys::LeftMouseButton,false); Advance(53,.84f); break;
	case 53:
	{
		int32 Damaged = 0;
		for (int32 I=0; I<Crowd.Num(); ++I) if (Crowd[I]->GetHealth() < CrowdHealth[I]) ++Damaged;
		const bool Knife = Hero->GetWeaponIndex() == 1;
		Check(Damaged == (Knife ? 1 : 3), TEXT("same three targets: knife hits one while the greatsword sweeps all three"));
		UE_LOG(LogTemp, Display, TEXT("KNIFE_V5 crowd weapon=%d contacts=%d"),Hero->GetWeaponIndex(),Damaged);
		if (Knife) { Hero->EquipWeapon(0); Advance(51,.1f); break; }
		for (int32 I=1; I<Crowd.Num(); ++I) Crowd[I]->Destroy();
		Hero->ApplyChestReward(2);
		// Isolate the six-hit mastery from weapon damage/frequency bonuses.
		// The guardian promotes an existing rank I shield-delay circuit first.
		Hero->GrantCircuit(16);
		if (auto* Guardian = GetWorld()->SpawnActor<ARogueliteChest>(FixtureOrigin + FVector(0,180,0), FRotator::ZeroRotator))
		{
			Guardian->Configure(2, 421, 1, 4, true);
			Guardian->Interact(Hero);
			Guardian->Tick(.45f);
			Check(Guardian->IsRewardGranted() && Hero->GetCircuitRank(16) == 2, TEXT("guardian mastery and neutral circuit upgrade"));
			Guardian->Tick(1.05f);
		}
		else { Check(false, TEXT("guardian reward fixture")); Finish(); return; }
		Hero->EquipWeapon(1);
		Hero->GetCharacterMovement()->GravityScale = 0.f;
		Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		Key(EKeys::LeftShift,true); Advance(54,.30f); break;
	}
	case 54:
		Key(EKeys::LeftShift,false);
		Hero->GetCharacterMovement()->DisableMovement();
		Hero->SetActorLocation(FixtureOrigin,false,nullptr,ETeleportType::TeleportPhysics);
		Target->SetActorLocation(FixtureOrigin + FVector(96,0,0));
		StartStamina = Hero->GetStamina(); StartTime = Now;
		BeforeHealth = Target->GetHealth();
		Check(StartStamina < 75, TEXT("normal dodge creates room for a stamina reward"));
		Key(EKeys::LeftMouseButton,true); Advance(55); break;
	case 55:
		if (BeforeHealth - Target->GetHealth() < 30.f) break;
		Key(EKeys::LeftMouseButton,false);
		Check(Hero->GetKnifeChainHits()==0 && FMath::IsNearlyEqual(Hero->GetStamina()-StartStamina-(Now-StartTime)*20.f,6.f,1.f),
			TEXT("gold mastery grants six stamina only after six real hits on the same target"));
		Advance(60,.22f); break;
	case 60:
		PC->ShowPauseMenu();
		Check(PC->GetMenuScreen()==ERogueliteMenuScreen::Pause && UGameplayStatics::IsGamePaused(GetWorld()),
			TEXT("pausing during held knife input freezes combat"));
		RogueUI::Build(*PC, true, 1);
		PC->AcceptPage(1);
		Check(PC->Page && PC->Page->Items.IsValidIndex(1) && PC->Page->Items[1].Detail.Contains(TEXT("0.100"))
			&& PC->Page->Items[1].Detail.Contains(TEXT("六连刺")),
			TEXT("pause displays the live knife interval and unlocked six-contact mastery"));
		{
			FString Folder;
			if (FParse::Value(FCommandLine::Get(),TEXT("capturefolder="),Folder))
			{
				IFileManager::Get().MakeDirectory(*Folder,true);
				FScreenshotRequest::RequestScreenshot(Folder / TEXT("knife-pause-card.png"),true,false);
			}
		}
		MenuOpenedAt = FPlatformTime::Seconds();
		Advance(61); break;
	case 61:
		if (FPlatformTime::Seconds() - MenuOpenedAt < .5) break;
		PC->BackPage();
		PC->BackPage();
		Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Pause, TEXT("build returns to pause when opened from pause"));
		PC->ResumeGame();
		BeforeShots = Hero->GetAcceptedAttackCount();
		Advance(62,.25f); break;
	case 62:
		Check(BeforeShots == Hero->GetAcceptedAttackCount(), TEXT("resuming combat does not restart held thrusts"));
		Advance(56); break;
	case 56:
		Target->SetActorLocation(FixtureOrigin + FVector(420,0,0));
		BeforeHealth = Target->GetHealth();
		Key(EKeys::LeftMouseButton,true); Advance(57,.48f); break;
	case 57:
		Check(Target->GetHealth()==BeforeHealth && Hero->GetKnifeChainHits()==0,TEXT("gold knife cannot fire a ranged sword wave or build chain on whiffs"));
		Key(EKeys::Q,true); Advance(58,.22f); break;
	case 58:
		Key(EKeys::Q,false);
		Check(Hero->GetWeaponIndex()==2,TEXT("Q switches away during held rapid thrusts"));
		BeforeShots = Hero->GetAcceptedAttackCount(); Advance(59,.65f); break;
	case 59:
		Check(BeforeShots==Hero->GetAcceptedAttackCount(),TEXT("held input cannot swing the newly equipped blade"));
		Key(EKeys::LeftMouseButton,false);
		EndWeapon(); break;
	}
}
