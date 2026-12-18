#include "RogueliteManualVerification.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CoreDelegates.h"
#include "TimerManager.h"

namespace
{
    int32 ManualFailures = 0; bool ReloadAudit = false; constexpr float GroundZ = 1950;
    USceneComponent* MuzzleOf(AActor* Owner)
    {
        TArray<USceneComponent*> Components; Owner->GetComponents(Components);
        for (auto* Component : Components) if (Component->GetFName() == TEXT("Muzzle")) return Component;
        return nullptr;
    }
}
ARogueliteManualVerification::ARogueliteManualVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}
void ARogueliteManualVerification::Check(bool Result, const FString& Label)
{
    if (!Result) ++ManualFailures;
    UE_LOG(LogTemp, Display, TEXT("MANUAL_V2 %s %s"), Result ? TEXT("PASS") : TEXT("FAIL"), *Label);
}
void ARogueliteManualVerification::Next(int32 NewStage, float Delay) { Stage = NewStage; Deadline = FPlatformTime::Seconds() + Delay; }
void ARogueliteManualVerification::Key(FKey Code, bool Down)
{
    if (Held.Contains(Code) == Down) return;
    PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, Code,
        Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    if (Down) Held.Add(Code); else Held.Remove(Code);
}
void ARogueliteManualVerification::Click() { Key(EKeys::LeftMouseButton, true); }
void ARogueliteManualVerification::ClearEnemies()
{
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
    for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Destroy();
    NearEnemy.Reset(); FarEnemy.Reset();
    if (Wall.IsValid()) Wall->Destroy();
}
AStaticMeshActor* ARogueliteManualVerification::Box(const FVector& Location, const FVector& Scale)
{
    AStaticMeshActor* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(Location, FRotator::ZeroRotator);
    if (Actor)
    {
        auto Mesh = Actor->GetStaticMeshComponent(); Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Actor->SetActorScale3D(Scale); Mesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Mesh->SetCollisionObjectType(ECC_WorldStatic); Mesh->SetCollisionResponseToAllChannels(ECR_Block);
    }
    return Actor;
}
void ARogueliteManualVerification::ResetPlayer(bool Gunner)
{
    ClearEnemies(); PC->SetPause(false); PC->PlayerInput->FlushPressedKeys(); Held.Reset();
    Player->SetRole(Gunner ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
    Player->SetRunActive(true); Player->SetActorRotation(FRotator::ZeroRotator);
    Player->SetActorLocation(FVector(0, 0, GroundZ + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15f), false, nullptr, ETeleportType::TeleportPhysics);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking); Player->GetCharacterMovement()->StopMovementImmediately();
    PC->SetControlRotation(FRotator(-12, 0, 0));
}
ARogueliteEnemy* ARogueliteManualVerification::Enemy(const FVector& Offset)
{
    FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto Actor = GetWorld()->SpawnActor<ARogueliteEnemy>(FVector(Offset.X, Offset.Y, GroundZ + 62.15f + Offset.Z), FRotator::ZeroRotator, Params);
    if (Actor) { Actor->Configure(ERogueliteEnemyType::Grunt, 100); Actor->SetActorTickEnabled(false); Actor->GetCharacterMovement()->DisableMovement(); }
    return Actor;
}
void ARogueliteManualVerification::Finish()
{
    if (PC) { PC->PlayerInput->FlushPressedKeys(); PC->SetPause(false); }
    Held.Reset(); ClearEnemies(); if (Floor.IsValid()) Floor->Destroy();
    UE_LOG(LogTemp, Display, TEXT("MANUAL_V2 COMPLETE failures=%d"), ManualFailures);
    Stage = 999; FPlatformMisc::RequestExitWithStatus(false, ManualFailures ? 1 : 0);
}
void ARogueliteManualVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Stage >= 998) return;
    const double Now = FPlatformTime::Seconds();
    if (!Started) { Started = Now; Deadline = Now + .5; }
    PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!PC || !Player || !Mode || !PC->PlayerInput) return;
    GetWorldTimerManager().ClearAllTimersForObject(Mode);
    if (Now - Started > 85) { Check(false, TEXT("timeout")); Finish(); return; }
    if (Stage == 2 && NearEnemy.IsValid())
    {
        if (NearEnemy->GetHealth() < LastHP) { ++Changes; bEarlyHit |= Player->GetSwordCyclePhase() < .20f; }
        LastHP = NearEnemy->GetHealth();
    }
    if (Stage == 17 && Player->IsSwordSwinging()) bDirectionDrift |= !Player->GetSwordAttackDirection().Equals(CommittedDirection, .001f);
    if (Now < Deadline) return;
    switch (Stage)
    {
    case 0:
        AddTickPrerequisiteActor(Player); AddTickPrerequisiteComponent(Player->GetCharacterMovement());
        if (ReloadAudit)
        {
            Check(Player->GetAcceptedAttackCount() == 0 && !Player->IsManualAiming() && Player->GetLevel() == 1 && Player->GetGold() == 0, TEXT("A09/G04 main-menu reload owns fresh combat input and run state"));
            PC->StartGame(ERogueliteRole::Swordfighter); Next(90, 1.2f); break;
        }
        Floor = Box(FVector(0, 0, GroundZ - 50), FVector(35, 35, 1));
        Check(Floor.IsValid() && Floor->GetStaticMeshComponent()->GetStaticMesh(), TEXT("fixture owns a real collision floor"));
        ResetPlayer(false); NearEnemy = Enemy(FVector(180, 0, 0)); HPBefore = NearEnemy.IsValid() ? NearEnemy->GetHealth() : 0;
        CountBefore = Player->GetAcceptedAttackCount(); Next(1, 10); break;
    case 1:
        Check(Player->GetAcceptedAttackCount() == CountBefore && !Player->IsSwordSwinging() && NearEnemy.IsValid() && NearEnemy->GetHealth() == HPBefore,
            TEXT("A01 sword: ten seconds beside enemy produces no attack or damage"));
        LastHP = HPBefore; Changes = 0; bEarlyHit = false; Click(); Next(2, 3); break;
    case 2:
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && Player->GetCompletedSwordCycles() == 1 && Changes == 1 && !bEarlyHit,
            TEXT("A02/A08 sword: holding LMB three seconds gives one complete sweep and one active-phase hit"));
        Key(EKeys::LeftMouseButton, false); Next(3, .15f); break;
    case 3:
        CountBefore = Player->GetAcceptedAttackCount(); Click(); Next(4, .04f); break;
    case 4:
        Key(EKeys::LeftMouseButton, false); Next(5, .04f); break;
    case 5:
        Click(); Next(6, .04f); break;
    case 6:
        Key(EKeys::LeftMouseButton, false); Next(7, 1.6f); break;
    case 7:
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && !Player->IsSwordSwinging(), TEXT("A03 busy click is rejected and never replayed after cooldown"));
        ClearEnemies(); CountBefore = Player->GetAcceptedAttackCount(); Click(); Next(8, 1.1f); break;
    case 8:
        Key(EKeys::LeftMouseButton, false);
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), .001f), TEXT("A04 no-target click completes an empty swing and exact return"));
        NearEnemy = Enemy(FVector(200, 0, 0)); FarEnemy = Enemy(FVector(0, 350, 0)); Next(9, .5f); break;
    case 9:
        Check(Player->GetCombatTarget() == NearEnemy.Get(), TEXT("A05 nearest valid enemy is selected"));
        FarEnemy->SetActorLocation(FVector(0, 150, GroundZ + 62.15f)); Next(10, .4f); break;
    case 10:
        Check(Player->GetCombatTarget() == FarEnemy.Get(), TEXT("A05 a clearly closer replacement wins without sticky lock"));
        NearEnemy->SetActorLocation(FVector(150, 0, GroundZ + 62.15f)); Next(11, .4f); break;
    case 11:
        Check(Player->GetCombatTarget() == FarEnemy.Get(), TEXT("A05 tied horizontal distances retain stable current target"));
        PC->SetControlRotation(FRotator(0, 180, 0)); Key(EKeys::RightMouseButton, true); Next(12, .5f); break;
    case 12:
        Check(!Player->IsManualAiming() && Player->GetCombatTarget() == FarEnemy.Get() && FVector::DotProduct(Player->GetActorForwardVector(), FVector::RightVector) > .95f, TEXT("A06 sword ignores RMB while facing nearest visible foe"));
        HPBefore = FarEnemy->GetHealth();
        CountBefore = Player->GetAcceptedAttackCount(); Click(); Next(13, .12f); break;
    case 13:
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && FVector::DotProduct(Player->GetSwordAttackDirection(), FVector::RightVector) > .95f, TEXT("A06 sword commits toward assisted foe with camera facing away"));
        Key(EKeys::LeftMouseButton, false); Key(EKeys::RightMouseButton, false); Next(14, 1.1f); break;
    case 14:
        // Both were at 150 cm. A landed greatsword hit pushes the committed
        // target farther away. Automatic assistance must follow the new nearest.
        Check(FarEnemy.IsValid() && NearEnemy.IsValid() && FarEnemy->GetHealth() < HPBefore &&
            FVector::Dist2D(FarEnemy->GetActorLocation(), Player->GetActorLocation()) >
                FVector::Dist2D(NearEnemy->GetActorLocation(), Player->GetActorLocation()) &&
            !Player->IsManualAiming() && Player->GetCombatTarget() == NearEnemy.Get(),
            TEXT("A06 releasing RMB retains assistance after a real knockback changes the nearest enemy"));
        ClearEnemies(); NearEnemy = Enemy(FVector(-180, 0, 0)); FarEnemy = Enemy(FVector(0, 100, 400)); Next(15, .5f); break;
    case 15:
        Check(Player->GetCombatTarget() == NearEnemy.Get() && FVector::DotProduct(Player->GetActorForwardVector(), FVector::BackwardVector) > .95f, TEXT("A07 rear enemy can be acquired while an enemy on another floor is excluded"));
        Wall = Box(FVector(-90, 0, GroundZ + 150), FVector(.2f, 3, 4)); Next(16, .4f); break;
    case 16:
        Check(Player->GetCombatTarget() == nullptr, TEXT("A07 opaque wall rejects enemy from nearest-target assistance"));
        HPBefore = NearEnemy->GetHealth(); Click(); Next(165, 1.1f); break;
    case 165:
        Key(EKeys::LeftMouseButton, false);
        Check(NearEnemy.IsValid() && NearEnemy->GetHealth() == HPBefore && FarEnemy.IsValid() && FarEnemy->GetHealth() == FarEnemy->GetMaxHealth(), TEXT("A07 real attack does not damage an enemy behind a wall or on another floor"));
        ClearEnemies(); NearEnemy = Enemy(FVector(200, 0, 0)); Next(160, .4f); break;
    case 160:
        Click(); Next(161, .12f); break;
    case 161:
        CommittedDirection = Player->GetSwordAttackDirection(); bDirectionDrift = false;
        NearEnemy->SetActorLocation(FVector(-200, 0, GroundZ + 62.15f));
        NearEnemy->ReceiveDamage(100000, Player); FarEnemy = Enemy(FVector(0, 150, 0));
        Key(EKeys::LeftMouseButton, false); Next(17, 1.1f); break;
    case 17:
        Check(!bDirectionDrift && Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), .001f), TEXT("A08 moving/dead target and new candidate do not retarget a committed swing"));
        CountBefore = Player->GetAcceptedAttackCount(); Key(EKeys::RightMouseButton, true); Next(18, .2f); break;
    case 18:
        PC->ShowPauseMenu(); Click(); Next(19, .3f); break;
    case 19:
        Check(PC->IsPaused() && !Player->IsManualAiming() && Player->GetAcceptedAttackCount() == CountBefore, TEXT("A09 pause clears aim and rejects combat click"));
        Key(EKeys::LeftMouseButton, false); Key(EKeys::RightMouseButton, false); PC->ResumeGame(); Next(20, 1.1f); break;
    case 20:
        Check(Player->GetAcceptedAttackCount() == CountBefore && !Player->IsManualAiming(), TEXT("A09 resume has no buffered attack/aim"));
        Changes = Player->GetLevel();
        Player->AddExperience(Player->GetNextLevelExperience() - Player->GetExperience());
        Click(); Next(201, 1.1f); break;
    case 201:
        Check(Player->GetLevel() == Changes + 1 && !Player->HasPendingUpgrade() && PC->IsGameplayInputAllowed() &&
            Player->GetAcceptedAttackCount() == CountBefore + 1 && !Player->IsSwordSwinging(),
            TEXT("A09 instant level growth permits one complete attack without an overlay"));
        Key(EKeys::LeftMouseButton, false);
        ResetPlayer(true);
        CountBefore = Player->GetAcceptedAttackCount();
        Key(EKeys::B, true); Next(202, .2f); break;
    case 202:
        Key(EKeys::B, false); Click(); Key(EKeys::RightMouseButton, true); Next(21, .25f); break;
    case 21:
    {
        Check(PC->IsPaused() && PC->Page && PC->Page->Title == TEXT("本局构筑") &&
            Player->GetAcceptedAttackCount() == CountBefore && !Player->IsManualAiming(),
            TEXT("A09 build overlay rejects gunner attack and aim input"));
        Key(EKeys::LeftMouseButton, false); Key(EKeys::RightMouseButton, false);
        auto& App = FSlateApplication::Get();
        const FKeyEvent Escape(EKeys::Escape, FModifierKeysState(), 0, false, 0, 0);
        App.ProcessKeyDownEvent(Escape); App.ProcessKeyUpEvent(Escape);
        Next(22, .2f); break;
    }
    case 22:
        Check(PC->IsGameplayInputAllowed() && Player->GetAcceptedAttackCount() == CountBefore &&
            !Player->IsManualAiming(), TEXT("A09 build exit has no deferred combat input"));
        Key(EKeys::RightMouseButton, true); Next(23, .2f); break;
    case 23:
        Check(Player->IsManualAiming(), TEXT("A09 gunner is aiming before focus loss"));
        FCoreDelegates::ApplicationWillDeactivateDelegate.Broadcast();
        PC->PlayerInput->FlushPressedKeys(); Held.Reset(); Next(24, .3f); break;
    case 24:
        Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Pause && PC->IsPaused() &&
            !Player->IsManualAiming() && Player->GetAcceptedAttackCount() == CountBefore,
            TEXT("A09 real application-deactivate delegate pauses and clears aim without deferred attack"));
        PC->ResumeGame();
        Check(PC->IsGameplayInputAllowed(), TEXT("A09 resuming the focus-loss menu restores input"));
        ResetPlayer(true); NearEnemy = Enemy(FVector(300, 0, 0)); HPBefore = NearEnemy->GetHealth(); CountBefore = 0; Next(25, 10); break;
    case 25:
        Check(Player->GetAcceptedAttackCount() == 0 && NearEnemy->GetHealth() == HPBefore, TEXT("A01 gunner: ten seconds beside enemy never fires automatically"));
        Click(); Next(26, 3); break;
    case 26:
        Check(Player->GetAcceptedAttackCount() == 1 && NearEnemy->GetHealth() < HPBefore, TEXT("A02 gunner: held LMB fires exactly one damaging shot"));
        Key(EKeys::LeftMouseButton, false); ClearEnemies(); Next(27, .3f); break;
    case 27:
        Click(); Next(28, .3f); break;
    case 28:
        Check(Player->GetAcceptedAttackCount() == 2, TEXT("A04 gunner supports an empty-space shot"));
        Key(EKeys::LeftMouseButton, false);
        NearEnemy = Enemy(FVector(200, 200, 0)); FarEnemy = Enemy(FVector(800, 0, 0));
        // Align the live shoulder camera's center ray with the distant capsule.
        PC->SetControlRotation(Player->ViewRotationTo(FarEnemy->GetActorLocation() + FVector(0, 0, 35)));
        Key(EKeys::RightMouseButton, true); Next(29, .65f); break;
    case 29:
        Check(Player->IsManualAiming() && FVector::Dist(Player->GetManualAimPoint(), FarEnemy->GetActorLocation()) < 80,
            TEXT("A06 gunner center camera ray selects farther enemy while closer candidate remains off-axis"));
        CountBefore = Player->GetAcceptedAttackCount(); HPBefore = FarEnemy->GetHealth(); LastHP = NearEnemy->GetHealth();
        Click(); Next(30, .3f); break;
    case 30:
    {
        Key(EKeys::LeftMouseButton, false);
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && FarEnemy->GetHealth() < HPBefore && NearEnemy->GetHealth() == LastHP,
            TEXT("A06 gunner real RMB/LMB damages farther manually aimed enemy instead of nearest candidate"));
        USceneComponent* Muzzle = MuzzleOf(Player);
        Check(Muzzle != nullptr, TEXT("gunner fixture observes the actual muzzle component"));
        if (!Muzzle) { Finish(); break; }
        const FVector CoverPoint = FMath::Lerp(Muzzle->GetComponentLocation(), Player->GetManualAimPoint(), .18);
        Wall = Box(CoverPoint, FVector(.06f, .5f, .25f));
        Next(31, .3f); break;
    }
    case 31:
    {
        USceneComponent* Muzzle = MuzzleOf(Player);
        const FVector Aim = Player->GetManualAimPoint(); FHitResult Hit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ManualCameraMuzzleDifference), true, Player);
        const bool Obstructed = Muzzle && GetWorld()->LineTraceSingleByChannel(Hit, Muzzle->GetComponentLocation(), FarEnemy->GetActorLocation() + FVector(0, 0, 35), ECC_Visibility, Query);
        Check(FVector::Dist(Aim, FarEnemy->GetActorLocation()) < 80 && Obstructed && Hit.GetActor() == Wall.Get(),
            TEXT("A07 fixture proves camera sees enemy while the independent muzzle ray hits low cover"));
        CountBefore = Player->GetAcceptedAttackCount(); HPBefore = FarEnemy->GetHealth(); Click(); Next(32, .3f); break;
    }
    case 32:
    {
        Key(EKeys::LeftMouseButton, false);
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && FarEnemy->GetHealth() == HPBefore,
            TEXT("A07 actual manually aimed shot respects muzzle obstruction despite clear camera ray"));
        if (Wall.IsValid()) Wall->Destroy();
        USceneComponent* Muzzle = MuzzleOf(Player);
        const FVector Chest = Player->GetActorLocation() + FVector(0, 0, 25);
        // This low, 2 cm wall sits behind the muzzle but ahead of the character capsule.
        Wall = Box(FMath::Lerp(Chest, Muzzle->GetComponentLocation(), .85), FVector(.02f, .8f, .24f));
        Next(33, .3f); break;
    }
    case 33:
    {
        USceneComponent* Muzzle = MuzzleOf(Player); FHitResult BodyHit, BulletHit;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ManualThinWallClearance), true, Player);
        const bool BodyBlocked = GetWorld()->LineTraceSingleByChannel(BodyHit, Player->GetActorLocation() + FVector(0, 0, 25), Muzzle->GetComponentLocation(), ECC_Visibility, Query);
        const bool MuzzleRayHit = GetWorld()->LineTraceSingleByChannel(BulletHit, Muzzle->GetComponentLocation(), FarEnemy->GetActorLocation() + FVector(0, 0, 35), ECC_Visibility, Query);
        Check(FVector::Dist(Player->GetManualAimPoint(), FarEnemy->GetActorLocation()) < 80 && BodyBlocked && BodyHit.GetActor() == Wall.Get()
            && MuzzleRayHit && BulletHit.GetActor() == FarEnemy.Get(),
            TEXT("A07 thin-wall fixture proves camera and muzzle see enemy but body-to-muzzle segment crosses wall"));
        CountBefore = Player->GetAcceptedAttackCount(); HPBefore = FarEnemy->GetHealth(); Click(); Next(34, .3f); break;
    }
    case 34:
        Key(EKeys::LeftMouseButton, false);
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && FarEnemy->GetHealth() == HPBefore,
            TEXT("A07 real RMB/LMB cannot shoot through thin cover with protruding muzzle"));
        if (Wall.IsValid()) Wall->Destroy(); Next(35, .3f); break;
    case 35:
        CountBefore = Player->GetAcceptedAttackCount(); Click(); Next(36, .3f); break;
    case 36:
        Key(EKeys::LeftMouseButton, false); Key(EKeys::RightMouseButton, false);
        Check(Player->GetAcceptedAttackCount() == CountBefore + 1 && FarEnemy->GetHealth() < HPBefore,
            TEXT("A07 removing cover restores actual damaging manual shots"));
        ReloadAudit = true; PC->ShowMainMenu(); Stage = 998; break;
    case 90:
        Check(Player->GetAcceptedAttackCount() == 0 && !Player->IsManualAiming(), TEXT("A09 starting after main-menu reload does not replay input")); Finish(); break;
    default: Check(false, TEXT("invalid stage")); Finish(); break;
    }
}
