#include "RogueliteCampaignVerification.h"
#include "RogueliteBalanceV8.h"
#include "Camera/CameraActor.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

ARogueliteCampaignVerification::ARogueliteCampaignVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARogueliteCampaignVerification::Check(bool Result, const FString& What)
{
    ++Cases;
    if (!Result) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("CAMPAIGN_V3 %s floor=%d room=%d %s"), Result ? TEXT("PASS") : TEXT("FAIL"), Floor, RoomId, *What);
}

void ARogueliteCampaignVerification::Next(EStep InStep)
{
    Step = InStep;
    StepAge = 0;
}

void ARogueliteCampaignVerification::Finish()
{
    UE_LOG(LogTemp, Display, TEXT("CAMPAIGN_V3 COMPLETE cases=%d failures=%d chests=%d bosses=%d"), Cases, Failures, Collected, Bosses.Num());
    Step = EStep::End;
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

void ARogueliteCampaignVerification::Key(FKey InKey, bool Press)
{
    PC->PlayerInput->InputKey(FInputKeyParams(InKey, Press ? IE_Pressed : IE_Released, Press ? 1.0 : 0.0));
}

void ARogueliteCampaignVerification::ReleaseNextFrame(FKey InKey)
{
    Key(InKey, true);
    PendingRelease.AddUnique(InKey);
}

void ARogueliteCampaignVerification::Place(const FVector& FloorPoint)
{
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->SetActorLocation(FloorPoint + FVector::UpVector * (Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 3), false, nullptr, ETeleportType::TeleportPhysics);
}

void ARogueliteCampaignVerification::Shot(const TCHAR* Name)
{
    if (!bRendered || FScreenshotRequest::IsScreenshotRequested()) return;
    const FString File = FString::Printf(TEXT("floor-%d-room-%d-%s.png"), Floor, RoomId, Name);
    FScreenshotRequest::RequestScreenshot(CaptureDirectory / File, false, false);
}

bool ARogueliteCampaignVerification::VerifyFloor()
{
    if (!Dungeon->ValidateNavigation()) return false;
    Floor = Dungeon->GetFloorNumber();
    Check(Dungeon->ValidateLayout() && Floor > 0 && Floor <= 3 && Dungeon->GetTotalFloors() == 3, TEXT("connected random floor and runnable navigation"));
    const FString Signature = Dungeon->GetGenerationSignature();
    Layouts.Add(Signature);
    if (bRegionAudit) AuditFloor();
    Route.Reset();
    const auto& Rooms = Dungeon->GetRooms();
    bool RoomSize = true, NoRewardRoom = true, RealCover = true;
    int32 Boss = INDEX_NONE;
    TArray<AActor*> Cover;
    TSet<int32> Shapes;
    UGameplayStatics::GetAllActorsWithTag(this, TEXT("RoomCover"), Cover);
    for (const auto& Room : Rooms)
    {
        NoRewardRoom &= Room.Type != ERogueliteRoomType::Reward && Room.Type != ERogueliteRoomType::Shop;
        if (Room.Type != ERogueliteRoomType::Boss && Room.Type != ERogueliteRoomType::Combat) continue;
        RoomSize &= Room.HalfExtent.X * Room.HalfExtent.Y >= 4.0 * 900.0 * 900.0;
        if (Room.Type == ERogueliteRoomType::Combat)
        {
            Shapes.Add(FMath::Sign(int32(Room.HalfExtent.X - Room.HalfExtent.Y)));
            RealCover &= Cover.ContainsByPredicate([&](const AActor* A)
            {
                const FVector D = A->GetActorLocation() - Room.Center;
                const auto* Mesh = Cast<UStaticMeshComponent>(A->GetRootComponent());
                return Mesh && Mesh->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block && FMath::Abs(D.X) < Room.HalfExtent.X && FMath::Abs(D.Y) < Room.HalfExtent.Y;
            });
            if (Room.bMainRoute) Route.Add(Room.Id);
        }
        else Boss = Room.Id;
    }
    Check(RoomSize && RealCover && Shapes.Num() == 3, TEXT("square, wide and deep combat footprints with physical cover on every floor"));
    Check(NoRewardRoom && Boss != INDEX_NONE && Route.Num() == 3, TEXT("three main encounters, boss and no chest-only rooms"));
    TActorIterator<ARogueliteChest> First(GetWorld());
    Check(!First, TEXT("no chest before first encounter"));
    if (Boss == INDEX_NONE || Route.IsEmpty()) { Finish(); return true; }
    const int32 Branch = Rooms.IndexOfByPredicate([](const FRogueliteRoom& R){return R.Type == ERogueliteRoomType::Combat && !R.bMainRoute;});
    Check(Branch != INDEX_NONE,TEXT("floor contains a playable optional combat branch"));
    if (Branch != INDEX_NONE) Route.Add(Branch);
    Route.Add(Boss);
    Next(EStep::Room);
    return true;
}

void ARogueliteCampaignVerification::StartRoom()
{
    RoomId = Route[0];
    Route.RemoveAt(0);
    const auto& Room = Dungeon->GetRooms()[RoomId];
    bSoleAirObserved = false; SoleAirSince = -1;
    const bool bObserveApproach = Room.Type == ERogueliteRoomType::Combat;
    const FVector ToDoor = (Dungeon->GetRooms()[Room.Neighbors[0]].Center - Room.Center).GetSafeNormal2D();
    const float ToEdge = FMath::Abs(ToDoor.X) > .5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
    Place(bObserveApproach ? Room.Center + ToDoor * (ToEdge + 95.f) : Room.Center);
    LastWave = 0;
    LastWaveSize = 0;
    MarkedSites.Reset();
    Delay = 0;
    Next(bObserveApproach ? EStep::Approach : EStep::Waves);
}

void ARogueliteCampaignVerification::ObserveWaves(const FRogueliteRoom& Room)
{
    if (Room.bRetryNeedsExit) { Check(false, Room.FailureReason); Finish(); return; }
    if (Room.State == ERogueliteRoomState::Cleared || Room.State == ERogueliteRoomState::Opening)
    {
        if (!Room.bRewardGranted) return;
        Check(LastWave == Room.WaveCount && Room.RewardCount == 1, TEXT("only final wave clears room and grants one chest"));
        if (bSoleAirObserved)
        {
            Check(Room.RewardCount == 1 && Room.RewardChest.IsValid(), TEXT("last living flying enemy dies, room grants exactly one real chest"));
            SoleAirClears.Add(Floor);
        }
        Next(EStep::Chest);
        return;
    }
    if (Room.State == ERogueliteRoomState::Sealing && !Room.AnnouncedSpawns.IsEmpty() && MarkedSites.IsEmpty())
    {
        MarkedSites = Room.AnnouncedSpawns;
        WarningStart = GetWorld()->GetTimeSeconds();
        if (bRendered && !bRegionAudit && Floor == 1 && RoomId == 1 && Room.WaveNumber == 2)
        {
            OverviewCamera = GetWorld()->SpawnActor<ACameraActor>(Room.Center + FVector(0,0,4750), FRotator(-90,0,0));
            if (OverviewCamera.IsValid()) PC->SetViewTarget(OverviewCamera.Get());
            bOverviewTaken = false;
        }
    }
    if (Room.State == ERogueliteRoomState::Sealing && OverviewCamera.IsValid() && !bOverviewTaken
        && GetWorld()->GetTimeSeconds() - WarningStart >= .24f)
    {
        Shot(TEXT("wave-warning"));
        bOverviewTaken = true;
    }
    if (Room.State != ERogueliteRoomState::Combat) return;
    TArray<ARogueliteEnemy*> Alive;
    for (const auto& Handle : Room.Enemies)
        if (auto* Enemy = Handle.Get(); Enemy && Enemy->IsAlive())
            Alive.Add(Enemy);
    if (Alive.IsEmpty()) return;
    if (Room.WaveNumber != LastWave || LastWaveSize == 0)
    {
        bool DoorsSealed = true;
        for (int32 Id : Room.DoorIds) DoorsSealed &= Dungeon->GetDoors()[Id]->IsSealed();
        Check(DoorsSealed && !Room.bRewardGranted, TEXT("gates hold during deployed wave"));
        TActorIterator<ARogueliteChest> Chest(GetWorld());
        Check(!Chest, TEXT("no reward chest between waves"));
        if (Room.Type == ERogueliteRoomType::Combat)
        {
            Check(Room.WaveCount >= 2 && Room.WaveCount <= 4 && Alive.Num() >= 6 && Alive.Num() <= 14 && (Room.WaveNumber != 2 || Alive.Num() > LastWaveSize), TEXT("finite encounter fields dense groups, with a stronger second wave"));
            TSet<int32> Pockets;
            for (auto* Foe : Alive)
            {
                const FVector P = Foe->GetActorLocation() - Room.Center;
                Pockets.Add((P.X > 0 ? 1 : 0) + (P.Y > 0 ? 2 : 0));
            }
            Check(Pockets.Num() >= 2, TEXT("multiple approach directions are occupied"));
            if (Room.WaveNumber >= 2)
            {
                bool Marked = MarkedSites.Num() == Alive.Num();
                for (auto* Foe : Alive) Marked &= MarkedSites.ContainsByPredicate([&](const FVector& P){return FVector::Dist2D(P,Foe->GetActorLocation()) < 90;});
                Check(Marked && GetWorld()->GetTimeSeconds() - WarningStart >= .78f, TEXT("reinforcements appear at the telegraphed sites after a visible delay"));
            }
        }
        else if (Room.WaveNumber == Room.WaveCount)
        {
            const int32 Expected = int32(Dungeon->GetBossTypeForFloor());
            bool FoundBoss = false;
            for (auto* Enemy : Alive)
                if (int32(Enemy->GetEnemyType()) == Expected) { FoundBoss = true; Bosses.Add(Expected); }
            Check(FoundBoss, TEXT("floor deploys its assigned boss"));
        }
        for (auto* Enemy : Alive) EnemyKinds.Add(int32(Enemy->GetEnemyType()));
        MarkedSites.Reset();
        LastWave = Room.WaveNumber;
        LastWaveSize = Alive.Num();
        Delay = StepAge + .3f;
        if (bRendered && !bRegionAudit && Room.Type == ERogueliteRoomType::Combat && Room.Id <= 3 && Floor == 1 && LastWave == 2)
        {
            if (!OverviewCamera.IsValid())
                OverviewCamera = GetWorld()->SpawnActor<ACameraActor>(Room.Center + FVector(0,0,4750),FRotator(-90,0,0));
            if (OverviewCamera.IsValid()) PC->SetViewTarget(OverviewCamera.Get());
            bOverviewTaken = false;
            Delay = StepAge + .6f;
        }
        if (Room.Type == ERogueliteRoomType::Boss && LastWave == Room.WaveCount)
        {
            const FVector Toward = Alive[0]->GetActorLocation() - Player->GetActorLocation();
            PC->SetControlRotation(FRotator(-12, Toward.Rotation().Yaw, 0));
        }
    }
    if (OverviewCamera.IsValid() && !bOverviewTaken && StepAge >= Delay - .25f)
    {
        Shot(TEXT("formation"));
        bOverviewTaken = true;
    }
    if (StepAge >= Delay)
    {
        if (bRegionAudit && ObserveAir(Room, Alive)) return;
        if (OverviewCamera.IsValid()) { PC->SetViewTarget(Player); OverviewCamera->Destroy(); OverviewCamera.Reset(); }
        if (Room.Type == ERogueliteRoomType::Boss && LastWave == Room.WaveCount)
            Shot(TEXT("boss"));
        // The campaign fixture isolates room progression. Weapon input and individual damage windows
        // are exercised separately, so this path uses the normal damage/death notification directly.
        for (auto* Enemy : Alive) Enemy->ReceiveDamage(Enemy->GetMaxHealth() + 100.0f, Player);
    }
}

void ARogueliteCampaignVerification::ObserveChest()
{
    TArray<ARogueliteChest*> InRoom;
    const auto& Room = Dungeon->GetRooms()[RoomId];
    for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It)
        if (FVector::Dist2D(It->GetActorLocation(), Room.Center) < Room.HalfExtent.X) InRoom.Add(*It);
    if (InRoom.IsEmpty()) return;
    if (StepAge < .8f) return;
    Check(InRoom.Num() == 1 && InRoom[0]->CanInteract() && InRoom[0]->GetPrice() == 0, TEXT("one free interactive chest at cleared encounter"));
    Loot = InRoom[0];
    TArray<UStaticMeshComponent*> Parts;
    Loot->GetComponents(Parts);
    int32 AuthoredParts = 0;
    for (auto* Part : Parts)
        if (Part->GetStaticMesh() && Part->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Roguelite/V3/SM_Chest"))) ++AuthoredParts;
    Check(AuthoredParts == 2, TEXT("both original chest meshes load from cooked game content"));
    const FVector At = Loot->GetActorLocation();
    Place(At + FVector(125, 150, 0));
    PC->SetControlRotation(FRotator(-18, 180, 0));
    GoldAtOpen = Player->GetGold();
    TopAngle = 0; bClosing = false; bRewardSeen = false;
    ReleaseNextFrame(EKeys::E);
    Next(EStep::Collect);
}

void ARogueliteCampaignVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Step == EStep::End) return;
    const double Now = FPlatformTime::Seconds();
    if (Started == 0) Started = Now;
    PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    Dungeon = Mode ? Mode->GetDungeon() : nullptr;
    if (!PC || !Player || !Mode || !Dungeon || !PC->PlayerInput) return;
    for (auto K : PendingRelease) Key(K, false);
    PendingRelease.Reset();
    StepAge += DeltaSeconds;
    if (Now - Started > 235 || StepAge > 45.0f || Player->IsDead())
    {
        Check(false, FString::Printf(TEXT("unexpected stop at phase %d wave %d age %.1f dead %d"), int32(Step), LastWave, StepAge, Player->IsDead()));
        Finish(); return;
    }
    switch (Step)
    {
    case EStep::Menu:
        if (Now - Started < .75) return;
        Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Main && !Mode->IsRunStarted(), TEXT("normal executable starts at role selection"));
        PC->ShowSettings(); PC->BackFromSettings();
        Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Main, TEXT("settings returns to main menu"));
        bRegionAudit = FParse::Param(FCommandLine::Get(), TEXT("v7audit"));
        if (bRegionAudit) AuditSeeds();
        PC->StartGame(FParse::Param(FCommandLine::Get(), TEXT("gunner")) ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
        PC->ShowPauseMenu(); PC->ShowSettings(); PC->BackFromSettings();
        Check(PC->IsPaused() && PC->GetMenuScreen() == ERogueliteMenuScreen::Pause, TEXT("in-run settings returns to paused game"));
        PC->ResumeGame();
        Check(Player->GetHealth() == (RogueV8::UseReferenceStats() ? 6 : 10) && Player->GetShield() == (RogueV8::UseReferenceStats() ? 5 : 10) && Player->GetStamina() == Player->GetMaxStamina(), TEXT("starts with the selected profile's full health, shield and stamina"));
        bRendered = FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory);
        if (bRendered) IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
        PositionBefore = Player->GetActorLocation();
        Key(EKeys::W, true);
        Next(EStep::Walk);
        break;
    case EStep::Walk:
        if (StepAge < .65f) break;
        Key(EKeys::W, false);
        Check(FVector::Dist2D(PositionBefore, Player->GetActorLocation()) > 65, TEXT("W key moves the possessed player"));
        Player->ReceiveEnemyHit(3);
        Check(Player->GetHealth() == Player->GetMaxHealth() && Player->GetShield() == Player->GetMaxShield() - 3, TEXT("shield absorbs three incoming damage"));
        Next(EStep::Shield);
        break;
    case EStep::Shield:
        if (StepAge < (RogueV8::UseReferenceStats() ? 4.15f : 2.15f)) break;
        Check(Player->GetShield() > Player->GetMaxShield() - 3 && Player->GetShield() <= Player->GetMaxShield(), TEXT("shield passively regenerates"));
        {
            const int32 OldLevel = Player->GetLevel();
            const float PreviousMaxHealth = Player->GetMaxHealth();
            Player->AddExperience(Player->GetNextLevelExperience());
            Check(Player->GetLevel() == OldLevel + 1 && !Player->HasPendingUpgrade() && !PC->IsPaused() && Player->GetMaxHealth() == PreviousMaxHealth + (RogueV8::UseReferenceStats() ? 0 : 2), TEXT("level two uses the profile's health progression without a selection screen"));
        }
        ReleaseNextFrame(EKeys::LeftShift);
        Next(EStep::DodgeA);
        break;
    case EStep::DodgeA:
        if (StepAge < .27f) break;
        FirstDash = FVector::Dist2D(Player->GetDashStartLocation(), Player->GetLastDashEndLocation());
        Check(Player->GetCompletedDashCount() == 1 && FMath::Abs(FirstDash - 300) < 3, TEXT("ground dodge travels 300 cm"));
        ReleaseNextFrame(EKeys::SpaceBar);
        Next(EStep::DodgeB);
        break;
    case EStep::DodgeB:
        if (StepAge < .1f) break;
        Check(Player->GetCharacterMovement()->IsFalling(), TEXT("space input starts a jump"));
        ReleaseNextFrame(EKeys::LeftShift);
        Next(EStep::DodgeEmpty);
        break;
    case EStep::DodgeEmpty:
        if (StepAge < .28f) break;
        if (Delay == 0)
        {
            const float Air = FVector::Dist2D(Player->GetDashStartLocation(), Player->GetLastDashEndLocation());
            Check(Player->GetCompletedDashCount() == 2 && FMath::Abs(Air - FirstDash) < 3, TEXT("second dodge works immediately in air and covers the same distance"));
            ReleaseNextFrame(EKeys::LeftShift); Delay = StepAge + .33f; break;
        }
        if (StepAge < Delay) break;
        Check(Player->GetCompletedDashCount() == 2 && Player->GetStamina() < Player->GetMaxStamina() * .5f, TEXT("third immediate dodge is refused by stamina"));
        Next(EStep::Floor);
        break;
    case EStep::Floor:
        if (StepAge >= .5f) VerifyFloor();
        break;
    case EStep::Room:
        StartRoom();
        break;
    case EStep::Approach:
    {
        const auto& Room = Dungeon->GetRooms()[RoomId];
        if (Room.Enemies.IsEmpty() || StepAge < .3f) break;
        const int32 Staged = FMath::Min(Room.EnemyCount, Dungeon->LivingEnemyLimit(Room));
        bool Dormant = Room.State == ERogueliteRoomState::Unvisited && Room.Enemies.Num() == Staged;
        for (const auto& Foe : Room.Enemies)
            Dormant &= Foe.IsValid() && !Foe->IsActorTickEnabled() && !Dungeon->IsEnemyActiveForPlayer(Foe.Get());
        if (StepAge < .33f || !bRegionAudit || !bRendered || Room.Id != 1) Check(Dormant,TEXT("first group is already stationed in the room and dormant while player is in entry corridor"));
        if (bRegionAudit && bRendered && Room.Id == 1 && !CapturedFloors.Contains(Floor))
        {
            CaptureFloor(Room);
            if (!CapturedFloors.Contains(Floor)) break;
        }
        EndInspectionCamera();
        Place(Room.Center);
        Next(EStep::Waves);
        break;
    }
    case EStep::Waves:
        ObserveWaves(Dungeon->GetRooms()[RoomId]);
        break;
    case EStep::Chest:
        ObserveChest();
        break;
    case EStep::Collect:
        if (Loot.IsValid())
        {
            if (!Loot->CanInteract())
            {
                const auto* Lid = FindObjectFast<UStaticMeshComponent>(Loot.Get(), TEXT("HingedLid"));
                if (Lid)
                {
                    const float Angle = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Lid->GetRelativeRotation().Vector().Z, -1.0, 1.0)));
                    bClosing |= TopAngle > 75 && Angle < 15;
                    TopAngle = FMath::Max(TopAngle, Angle);
                }
                if (Loot->IsRewardGranted() && !bRewardSeen)
                {
                    bRewardSeen = true;
                    ReleaseNextFrame(EKeys::E);
                    if (Collected == 0 || RoomId == 4) Shot(TEXT("opened-chest"));
                }
            }
            break;
        }
        Check(bRewardSeen && TopAngle > 75 && bClosing, TEXT("E opens lid, grants once, closes before disappearance"));
        Check(Player->GetGold() >= GoldAtOpen, TEXT("repeat interaction does not charge the player"));
        ++Collected;
        Next(EStep::Between);
        break;
    case EStep::Between:
        if (StepAge < .25f && !Mode->IsRunOver()) break;
        if (Route.IsEmpty())
        {
            if (Floor < 3)
            {
                if (Dungeon->GetFloorNumber() != Floor + 1) break;
                Next(EStep::Floor);
            }
            else if (Mode->IsRunOver())
            {
                Check(Mode->DidWin() && Bosses.Num() == 3 && Collected == 15 && EnemyKinds.Num() >= 12, TEXT("nine ordinary species including both airborne foes, three bosses, fifteen main/side room chests and victory"));
                if (!FParse::Param(FCommandLine::Get(), TEXT("fallbackmap")))
                    Check(Layouts.Num() == 3, TEXT("each floor has a distinct layout or encounter signature"));
                if (bRegionAudit)
                {
                    Check(SoleAirClears.Num() > 0, TEXT("held final flying foe through room seal then verified one chest"));
                    if (bRendered) Check(CapturedFloors.Num() == 3 && CapturedFliers.Num() == 2, TEXT("three regional scenes and both airborne silhouettes captured in running game"));
                }
                Finish();
            }
        }
        else
        {
            const auto& Prior = Dungeon->GetRooms()[RoomId];
            bool Passage = false;
            for (int32 Id : Prior.DoorIds) Passage |= Dungeon->GetDoors()[Id]->IsOpen();
            Check(Prior.State == ERogueliteRoomState::Cleared && Prior.RewardCount == 1 && Passage, TEXT("cleared room retains one reward and opens a passage"));
            Next(EStep::Room);
        }
        break;
    default: break;
    }
}


