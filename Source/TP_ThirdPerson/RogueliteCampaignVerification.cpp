#include "RogueliteCampaignVerification.h"
#include "RogueliteBalanceV8.h"
#include "RogueliteRegionPlans.h"
#include "RogueliteFrontEnd.h"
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

namespace RogueCampaign
{
    static int32 VisibleWedges(const UObject* Context)
    {
        TArray<AActor*> Stones;
        UGameplayStatics::GetAllActorsWithTag(Context,TEXT("ExitWedge"),Stones);
        int32 Count = 0;
        for (const auto* Stone : Stones)
            if (IsValid(Stone) && !Stone->IsHidden()) ++Count;
        return Count;
    }
}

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
    if (bStoryFrames)
        Check(StoryPhotos==9 && NoteMaps==3,
            FString::Printf(TEXT("STORY_COVERAGE exhibits=%d/9 notes=%d/3"),StoryPhotos,NoteMaps));
    if (Failures == 0 && !bEventAudit && !bTerrainAudit && (!Mode || !Mode->DidWin() || Floor != 4))
        Check(false,TEXT("campaign stopped before victory"));
    UE_LOG(LogTemp, Display, TEXT("CAMPAIGN_V3 COMPLETE cases=%d failures=%d chests=%d bosses=%d"), Cases, Failures, Collected, Bosses.Num());
    Step = EStep::End;
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

void ARogueliteCampaignVerification::Key(FKey InKey, bool Press)
{
    PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr,FInputDeviceId::CreateFromInternalId(0),InKey,
        Press ? IE_Pressed : IE_Released,Press ? 1.f : 0.f,false,FPlatformTime::Cycles64()));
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
    using R = ERogueliteRoomType;
    if (!Dungeon->ValidateNavigation()) return false;
    Floor = Dungeon->GetFloorNumber();
    RoomId = 0;
    Check(Dungeon->ValidateLayout() && Floor > 0 && Floor <= 4 && Dungeon->GetTotalFloors() == 3,
        TEXT("connected floor with runnable navigation"));
    Layouts.Add(Dungeon->GetGenerationSignature());
    Route.Reset();
    const auto& Rooms = Dungeon->GetRooms();
    TActorIterator<ARogueliteChest> First(GetWorld());
    Check(!First, TEXT("no chest before first encounter"));
    if (Floor == 4)
    {
        Check(Rooms.Num() == 1 && Rooms[0].Type == R::Boss && Rooms[0].Neighbors.IsEmpty() &&
            Dungeon->IsFinalArena() && Dungeon->IsSafeToSave() && Dungeon->GetWedgeCount() == 3 &&
            !Mode->IsRunOver() && Dungeon->GetActiveRoomId() == INDEX_NONE,
            TEXT("three wedges admit player to an independent safe atrium before final activation"));
        Check(RogueCampaign::VisibleWedges(this)==3,TEXT("all three earned wedges are visible at the atrium entrance"));
        Next(EStep::Final);
        return true;
    }
    if (bRegionAudit) AuditFloor();
    bool RoomSize = true, NoRewardRoom = true, RealCover = true;
    int32 Boss = INDEX_NONE, Markets = 0, Elite = 0, Main = 0, SideEvents = 0;
    TArray<AActor*> Cover;
    TSet<int32> Shapes;
    UGameplayStatics::GetAllActorsWithTag(this, TEXT("RoomCover"), Cover);
    for (const auto& Room : Rooms)
    {
        NoRewardRoom &= Room.Type != R::Reward;
        Markets += Room.Type == R::Shop;
        SideEvents += Room.Type == R::Event;
        Elite += Room.bElite;
        if (Room.Type != R::Boss && Room.Type != R::Combat) continue;
        RoomSize &= Room.HalfExtent.X * Room.HalfExtent.Y >= 4.0 * 900.0 * 900.0;
        if (Room.Type == R::Combat)
        {
            if (!Room.bElite) Shapes.Add(Room.TemplateIndex);
            RealCover &= Cover.ContainsByPredicate([&](const AActor* A)
            {
                const FVector D = A->GetActorLocation() - Room.Center;
                const auto* Mesh = Cast<UStaticMeshComponent>(A->GetRootComponent());
                return Mesh && Mesh->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block && FMath::Abs(D.X) < Room.HalfExtent.X && FMath::Abs(D.Y) < Room.HalfExtent.Y;
            });
            Main += Room.bMainRoute;
        }
        else Boss = Room.Id;
    }
    Check(RoomSize && RealCover && Shapes.Num() == 4, TEXT("four distinct ordinary layouts and physical cover in every combat room"));
    Check(NoRewardRoom && Boss == 4 && Main == 3 && Elite == 1 && Markets == 1 && SideEvents == 2,
        TEXT("three main encounters, guard, elite, station and two events without chest-only rooms"));
    if (Boss != 4 || Rooms.Num() < 10 || Rooms.Num() > 12) { Finish(); return true; }
    Route = {1,5,8,2,6,9,7};
    while (Route.Last() != Boss && Route.Num() < Rooms.Num())
    {
        const int32* NextId = Rooms[Route.Last()].Neighbors.FindByPredicate([&](int32 Id)
            { return Rooms[Id].bMainRoute && !Route.Contains(Id); });
        if (!NextId) break;
        Route.Add(*NextId);
    }
    bool Linked = Route.Last() == Boss && Route.Num() == Rooms.Num()-1;
    for (int32 I=0; I<Route.Num(); ++I) Linked &= Rooms[Route[I]].Neighbors.Contains(I ? Route[I-1] : 0);
    Check(Linked && Rooms[5].Type == R::Combat && Rooms[6].bElite, TEXT("both optional paths and every passage rejoin the main route"));
    if (!Linked) { Finish(); return true; }
    Next(EStep::Room);
    return true;
}

void ARogueliteCampaignVerification::StartRoom()
{
    using R = ERogueliteRoomType;
    const int32 Previous = RoomId;
    RoomId = Route[0];
    Route.RemoveAt(0);
    const auto& Room = Dungeon->GetRooms()[RoomId];
    bSoleAirObserved = false; SoleAirSince = -1;
    LastWave = LastWaveSize = BossPhase = 0;
    MarkedSites.Reset();
    Delay = 0;
    if (Room.Type != R::Combat && Room.Type != R::Boss)
    {
        Place(Room.Type == R::Passage ? Room.Center : RogueRegion::ServicePoint(Room));
        Next(EStep::Service);
        return;
    }
    EntryHeading = (Room.Center - Dungeon->GetRooms()[Previous].Center).GetSafeNormal2D();
    const float ToEdge = FMath::Abs(EntryHeading.X) > .5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
    Place(Room.Center - EntryHeading * (ToEdge + 110.f) + FVector(0,0,12));
    PositionBefore = Player->GetActorLocation();
    PC->SetControlRotation(FRotator(-20, EntryHeading.Rotation().Yaw, 0));
    if (Room.Type == R::Boss)
    {
        Check(Dungeon->IsBossUnlocked() && Dungeon->GetClearedMainRooms() == 3 &&
            Dungeon->GetDoors()[Room.DoorIds[0]]->IsOpen(), TEXT("three main clears physically open the guard approach"));
        Key(EKeys::W, true);
        Next(EStep::Enter);
        return;
    }
    Next(EStep::Approach);
}

void ARogueliteCampaignVerification::ObserveWaves(const FRogueliteRoom& Room)
{
    if (Mode->IsRunOver()) { CheckVictory(); return; }
    if (Room.bRetryNeedsExit || !Room.FailureReason.IsEmpty()) { Check(false, Room.FailureReason); Finish(); return; }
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
            const bool Tutorial = Floor == 1 && Room.Id == 1;
            const bool Strength = !Tutorial || (Room.WaveNumber == 1 ? Alive.Num() == 4 : Alive.Num() == 6 && Alive.Num() > LastWaveSize);
            Check(Room.WaveCount >= 2 && Room.WaveCount <= 4 && Alive.Num() <= Dungeon->LivingEnemyLimit(Room) &&
                Alive.Num() + Room.PendingEnemies == Room.EnemyCount && Room.ThreatBudget >= Room.EnemyCount &&
                (Room.bElite || Alive.Num() >= 3) && Strength, TEXT("bounded roster and threat budget, tutorial second wave reinforces the first"));
            TSet<int32> Pockets;
            for (auto* Foe : Alive)
            {
                const FVector P = Foe->GetActorLocation() - Room.Center;
                Pockets.Add((P.X > 0 ? 1 : 0) + (P.Y > 0 ? 2 : 0));
            }
            if (Alive.Num() >= 3) Check(Pockets.Num() >= 2, TEXT("multiple approach directions are occupied"));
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
        {
            auto* Guard = Mode->GetBoss();
            if (!IsValid(Guard) || !Guard->IsAlive()) return;
            if (BossPhase == 0)
            {
                Shot(TEXT("boss"));
                Check(Guard->GetBossPhase() == 1 && Guard->GetEnemyType() == Dungeon->GetBossTypeForFloor(),
                    TEXT("guard begins in its first phase"));
                BossPhase = 1;
            }
            if (Dungeon->IsFinalArena()) { ObserveCore(Guard); return; }
            if (BossPhase < 3)
            {
                Guard->ReceiveDamage(Guard->GetMaxHealth() * (BossPhase == 1 ? .44f : .36f), Player);
                if (Guard->GetBossPhase() == BossPhase) return;
                ++BossPhase;
                Check(Guard->GetBossPhase() == BossPhase && !Room.bRewardGranted && !Mode->IsRunOver(),
                    FString::Printf(TEXT("guard enters phase %d without an early clear"),BossPhase));
                Delay = StepAge + .12f;
                return;
            }
        }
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
    InRoom[0]->Describe(Player);
    Check(InRoom.Num() == 1 && InRoom[0]->CanInteract() && InRoom[0]->GetPrice() == 0 && !Dungeon->IsRewardClaimed(RoomId) &&
        ((!Room.bElite && Room.Type != ERogueliteRoomType::Boss) || InRoom[0]->GetTier() == 2),
        TEXT("one unclaimed chest with a free option, gold tier on elite and guard clears"));
    Loot = InRoom[0];
    if (Room.Type==ERogueliteRoomType::Boss)
    {
        Check(Room.EventActor.IsValid() && Room.EventActor->IsHidden() &&
            RogueCampaign::VisibleWedges(this)==Floor-1 && Dungeon->GetWedgeCount()==Floor-1,
            TEXT("unclaimed guardian wedge remains hidden, earlier stones still visible"));
    }
    TArray<UStaticMeshComponent*> Parts;
    Loot->GetComponents(Parts);
    int32 AuthoredParts = 0;
    for (auto* Part : Parts)
        if (Part->GetStaticMesh() && Part->GetStaticMesh()->GetPathName().StartsWith(TEXT("/Game/Roguelite/V3/SM_Chest"))) ++AuthoredParts;
    Check(AuthoredParts == 2, TEXT("both original chest meshes load from cooked game content"));
    const FVector At = Loot->GetActorLocation();
    if (Floor==2 && Room.Type==ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex==7)
    {
        const auto Quays = RogueRegion::Features(Floor,Room);
        Check(Quays.ContainsByPredicate([&](const RogueRegion::FFeature& F)
        {
            const FVector Local = At-Room.Center-F.Base;
            return F.Type==RogueRegion::EFeature::Quay && FMath::Abs(Local.X)<F.Size.X*.5-45 &&
                FMath::Abs(Local.Y)<F.Size.Y*.5-45 && Local.Z>=F.Size.Z-4;
        }) && Dungeon->GetObjectiveText().Contains(TEXT("高堤")),
            TEXT("tidal courtyard reward sits on a dry high quay and the objective names it"));
    }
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
    // The story capture run also waits for nine camera settles, three map
    // inputs and a live signal beat. Keep the same per-action stall guard.
    const double TimeBudget=bStoryFrames ? 390. : bTerrainAudit ? 250. : 235.;
    if (Now - Started > TimeBudget || StepAge > 45.0f || Player->IsDead())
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
        bEventAudit = FParse::Param(FCommandLine::Get(),TEXT("eventaudit"));
        bTerrainAudit = FParse::Param(FCommandLine::Get(),TEXT("terrainaudit"));
        bRegionAudit = bEventAudit || bTerrainAudit || FParse::Param(FCommandLine::Get(), TEXT("v7audit"));
        if (bRegionAudit) AuditSeeds();
        PC->StartGame(FParse::Param(FCommandLine::Get(), TEXT("gunner")) ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
        PC->ShowPauseMenu(); PC->ShowSettings(); PC->BackFromSettings();
        Check(PC->IsPaused() && PC->GetMenuScreen() == ERogueliteMenuScreen::Pause, TEXT("in-run settings returns to paused game"));
        PC->ResumeGame();
        PC->SetViewTarget(Player);
        bRendered = FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory);
        bStoryFrames=bRendered && bRegionAudit && !bEventAudit && !bTerrainAudit && FParse::Param(FCommandLine::Get(),TEXT("storyframes"));
        if (bRendered) IFileManager::Get().MakeDirectory(*CaptureDirectory, true);
        if (bEventAudit || bTerrainAudit) { NextSurvey(); break; }
        Check(Player->GetHealth() == (RogueV8::UseReferenceStats() ? 6 : 10) && Player->GetShield() == (RogueV8::UseReferenceStats() ? 5 : 10) && Player->GetStamina() == Player->GetMaxStamina(), TEXT("starts with the selected profile's full health, shield and stamina"));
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
        if (bRegionAudit)
        {
            OriginalSeed = Dungeon->RunSeed;
            NextSurvey();
        }
        else Next(EStep::Floor);
        break;
    case EStep::Survey:
        if (!bSurveyReady)
        {
            if (StepAge < .45f || !Dungeon->ValidateNavigation()) break;
            bSurveyReady = true;
        }
        if (bEventAudit && bRendered && !CaptureSurveyViews()) break;
        if (bTerrainAudit && bRendered && !CaptureTerrainRooms()) break;
        bSurveyReady = false;
        AuditFloor();
        AuditCrossings();
        if (bTerrainAudit) AuditTerrain();
        if (bEventAudit)
        {
            for (auto& Room : Dungeon->Rooms) if (Room.EventId >= 0) AuditEvent(Room);
            AuditTrading();
            AuditPrizeReloads();
        }
        NextSurvey();
        break;
    case EStep::Floor:
        if (StepAge >= .5f) VerifyFloor();
        break;
    case EStep::Room:
        if (bStoryFrames && !CaptureStoryFrame()) break;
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
        PC->SetControlRotation(FRotator(-20, EntryHeading.Rotation().Yaw, 0));
        Key(EKeys::W,true);
        Next(EStep::Enter);
        break;
    }
    case EStep::Enter:
        if (Dungeon->GetActiveRoomId() != RoomId) break;
        Key(EKeys::W,false);
        Check(FVector::DotProduct(Player->GetActorLocation()-PositionBefore,EntryHeading) > 150 && !Dungeon->IsSafeToSave(),
            TEXT("possessed player crosses the connected threshold under W input before gates close"));
        Player->GetCharacterMovement()->StopMovementImmediately();
        Next(EStep::Waves);
        break;
    case EStep::Service: ObserveService(); break;
    case EStep::Bridge: ObserveBridge(); break;
    case EStep::Exit: ObserveExit(); break;
    case EStep::Final:
        if (StepAge < .15f) break;
        if (!Dungeon->TryInteract(Player) || !Pick(1)) { Finish(); return; }
        Check(!Mode->IsRunOver() && Dungeon->IsSafeToSave() && Dungeon->GetActiveRoomId()==INDEX_NONE,
            TEXT("cancelled activation leaves the atrium safe"));
        if (!Dungeon->TryInteract(Player) || !Pick(0)) { Finish(); return; }
        LastWave = LastWaveSize = BossPhase = 0;
        Delay = 0;
        Check(Dungeon->GetActiveRoomId()==0 && !Dungeon->IsSafeToSave(),
            TEXT("confirmed activation starts the only final encounter"));
        Next(EStep::Waves);
        break;
    case EStep::Waves:
        ObserveWaves(Dungeon->GetRooms()[RoomId]);
        break;
    case EStep::Chest:
        ObserveChest();
        break;
    case EStep::Collect:
        if (PC->Page && PC->Page->bChoice)
        {
            if (!Pick(0)) Finish();
            break;
        }
        if (Loot.IsValid())
        {
            if (!Loot->CanInteract())
            {
                const auto* Lid = FindObjectFast<UStaticMeshComponent>(Loot.Get(), TEXT("HingedLid"));
                if (Lid)
                {
                    const float Angle = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(Lid->GetRelativeRotation().Vector().Z, -1.0, 1.0)));
                    if (!bClosing && TopAngle > 75 && Angle < 15)
                    {
                        bClosing = true;
                        if (RoomId==4)
                            Check(Loot->IsRewardGranted() && RogueCampaign::VisibleWedges(this)==Floor &&
                                Dungeon->GetWedgeCount()==Floor,
                                TEXT("guardian wedge appears on grant before the chest disappears"));
                    }
                    TopAngle = FMath::Max(TopAngle, Angle);
                }
                if (Loot->IsRewardGranted() && !bRewardSeen)
                {
                    bRewardSeen = true;
                    GoldGranted = Player->GetGold();
                    Check(Dungeon->IsRewardClaimed(RoomId) && !Loot->Confirm(Player),
                        TEXT("reward recorded during the hinge animation and duplicate commit rejected"));
                    ReleaseNextFrame(EKeys::E);
                    if (Collected == 0 || RoomId == 4) Shot(TEXT("opened-chest"));
                }
            }
            break;
        }
        Check(bRewardSeen && TopAngle > 75 && bClosing, TEXT("E opens lid, grants once, closes before disappearance"));
        Check(Player->GetGold() >= GoldAtOpen && Player->GetGold() == GoldGranted && Dungeon->IsRewardClaimed(RoomId),
            TEXT("repeat interaction neither spends nor grants additional gold"));
        ++Collected;
        Next(EStep::Between);
        break;
    case EStep::Between:
    {
        if (StepAge < .22f) break;
        const auto& Prior = Dungeon->GetRooms()[RoomId];
        bool Passage = false;
        for (int32 Id : Prior.DoorIds) Passage |= Dungeon->GetDoors()[Id]->IsOpen();
        Check(Prior.State == ERogueliteRoomState::Cleared && Prior.RewardCount == 1 && Passage &&
            !Prior.RewardChest.IsValid() && Dungeon->GetActiveRoomId() == INDEX_NONE && !Mode->IsRunOver(),
            TEXT("cleared room retains one reward and opens a passage without premature victory"));
        if (Route.IsEmpty())
        {
            Place(RogueRegion::ServicePoint(Prior));
            Next(EStep::Exit);
        }
        else Next(EStep::Room);
        break;
    }
    default: break;
    }
}


