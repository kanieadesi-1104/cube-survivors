#include "RoguelitePressureVerification.h"

#if !UE_BUILD_SHIPPING
#include "RogueliteMVP.h"
#include "RogueliteDungeon.h"
#include "RogueliteHostileProjectile.h"
#include "RoguelitePresentation.h"
#include "DynamicRHI.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "NavigationSystem.h"
#include "RenderTimer.h"
#include "RHI.h"
#include "RHIGlobals.h"
#include "RHIStats.h"
#include "UnrealClient.h"

namespace RoguePressure
{
    constexpr int32 HostileCount = 72;
    constexpr int32 FriendlyCount = 8;
    constexpr double MiB = 1048576.0;
    static int32 Read(const TCHAR* Name)
    {
        if (const auto* Var = IConsoleManager::Get().FindConsoleVariable(Name)) return Var->GetInt();
        return -1;
    }
    static void Override(const TCHAR* Name, int32 Value)
    {
        if (auto* Var = IConsoleManager::Get().FindConsoleVariable(Name)) Var->Set(Value, ECVF_SetByCode);
    }

    // Per-metric valid counts are important. D3D11, for example, can report GPU
    // timings without exposing the process-local memory budget.
    static int32 Distribution(const FString& Scene, const TCHAR* Metric, TArray<double> Values)
    {
        Values.RemoveAll([](double V) { return !FMath::IsFinite(V) || V <= 0; });
        Values.Sort();
        const int32 Count = Values.Num();
        auto Quantile = [&](double P)
        {
            return Count ? Values[FMath::Clamp(FMath::CeilToInt(P * Count) - 1, 0, Count - 1)] : -1.;
        };
        double Total = 0;
        for (double V : Values) Total += V;
        UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT STAT scene=%s metric=%s valid=%d mean=%.4f p50=%.4f p95=%.4f p99=%.4f max=%.4f"),
            *Scene, Metric, Count, Count ? Total / Count : -1., Quantile(.5), Quantile(.95), Quantile(.99), Quantile(1.));
        return Count;
    }
}
#endif

ARoguelitePressureVerification::ARoguelitePressureVerification()
{
#if !UE_BUILD_SHIPPING
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
#endif
}

void ARoguelitePressureVerification::BeginPlay()
{
    Super::BeginPlay();
#if !UE_BUILD_SHIPPING
    if (!FParse::Param(FCommandLine::Get(), TEXT("pressureaudit"))) { Destroy(); return; }
    BeganAt = FPlatformTime::Seconds();
    Scene = TEXT("normal");
    FParse::Value(FCommandLine::Get(), TEXT("pressurescene="), Scene);
    Scene.ToLowerInline();
    if (Scene != TEXT("normal") && Scene != TEXT("elite") && Scene != TEXT("final") && Scene != TEXT("stress"))
    { Finish(TEXT("UnknownScene")); return; }
    FParse::Value(FCommandLine::Get(), TEXT("pressureseconds="), Duration);
    FParse::Value(FCommandLine::Get(), TEXT("pressurewarmup="), Warmup);
    Duration = FMath::Clamp(Duration, 3.f, 300.f);
    Warmup = FMath::Clamp(Warmup, 1.f, 45.f);
    Output = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("PressureAudit"), Scene + TEXT(".csv"));
    FParse::Value(FCommandLine::Get(), TEXT("pressureout="), Output);
    bCapture = FParse::Param(FCommandLine::Get(), TEXT("pressurecapture"));
    if (FPaths::FileExists(Output)) { Finish(TEXT("ExistingEvidence")); return; }
    if (!GEngine || !GDynamicRHI || FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
    { Finish(TEXT("RenderedGameRequired")); return; }

    // Process-local overrides only; do not call SaveSettings or modify the profile.
    GEngine->bSmoothFrameRate = false;
    GEngine->bUseFixedFrameRate = false;
    RoguePressure::Override(TEXT("t.MaxFPS"), 0);
    RoguePressure::Override(TEXT("r.VSync"), 0);
    RoguePressure::Override(TEXT("t.IdleWhenNotForeground"), 0);
    RoguePressure::Override(TEXT("r.DynamicRes.OperationMode"), 0);
    RoguePressure::Override(TEXT("r.ScreenPercentage"), 100);
    RoguePressure::Override(TEXT("r.GPUStatsEnabled"), 1);
    Samples.Reserve(FMath::CeilToInt(Duration * 180));
    UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT START scene=%s kind=%s warmup=%.2f duration=%.2f gpu=\"%s\" driver=\"%s\" rhi=%s cpu=\"%s\" offscreen=%d"),
        *Scene, Scene == TEXT("stress") ? TEXT("injected") : TEXT("scripted-room"), Warmup, Duration,
        *GRHIAdapterName, *GRHIAdapterUserDriverVersion, GDynamicRHI->GetName(), *FPlatformMisc::GetCPUBrand(),
        int32(FParse::Param(FCommandLine::Get(), TEXT("RenderOffScreen"))));
#endif
}

void ARoguelitePressureVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
    if (bDone) return;
    const double Now = FPlatformTime::Seconds();
    if (Now - BeganAt > 95. + Warmup + Duration) { Finish(TEXT("SceneNotReady")); return; }
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    auto* Dungeon = Mode ? Mode->GetDungeon() : nullptr;
    if (!Dungeon || !Player || !Player->GetController() || !Mode->IsRunStarted()) return;
    if (Player->IsDead() || Mode->IsRunOver()) { Finish(TEXT("EarlyDeath")); return; }
    if (!bConfigured) { SetUpFloor(*Dungeon, *Player); return; }
    if (!bEntered) { Enter(*Dungeon, *Player); return; }

    auto& Room = Dungeon->Rooms[RoomId];
    if (Room.State != ERogueliteRoomState::Combat || Dungeon->ActiveRoomId != RoomId)
    {
        if (ReadyAt > 0 || Room.bRetryNeedsExit) Finish(TEXT("RoomInterrupted"));
        return;
    }
    FSample Frame;
    for (const auto& Weak : Room.Enemies)
    {
        auto* Enemy = Weak.Get();
        if (!Enemy || !Enemy->IsAlive()) continue;
        ++Frame.Alive;
        if (Enemy->IsAirborneFoe()) ++Frame.Flying;
        if (Enemy->IsElite()) ++Frame.Elite;
        if (Enemy->IsGuard()) Frame.BossPhase = Enemy->GetBossPhase();
    }
    const bool bStress = Scene == TEXT("stress");
    const bool bComplete = Frame.Alive > 0 && (!bStress || (Frame.Alive == 12 && Frame.Flying == 2)) &&
        (Scene != TEXT("elite") || Frame.Elite > 0) && (Scene != TEXT("final") || Frame.BossPhase >= 1);
    Player->Health = Player->MaxHealth;
    if (!bComplete)
    {
        if (ReadyAt > 0) Finish(TEXT("RosterLost"));
        return;
    }
    if (ReadyAt == 0)
    {
        ReadyAt = Now;
        if (bStress)
        {
            Friendly.SetNum(RoguePressure::FriendlyCount);
            Hostile.Reserve(RoguePressure::HostileCount);
            // Keep the same twelve alive through repeated grenade and reaction damage.
            for (const auto& Weak : Room.Enemies)
                if (auto* Enemy = Weak.Get()) Enemy->Health = Enemy->MaxHealth = 1000000.f;
        }
        UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT READY scene=%s seed=%d floor=%d room=%d wave=%d alive=%d flying=%d elites=%d phase=%d"),
            *Scene, Mode->GetRunSeed(), Dungeon->FloorNumber, RoomId, Room.WaveNumber,
            Frame.Alive, Frame.Flying, Frame.Elite, Frame.BossPhase);
    }
    Pilot(*Player, Room);
    if (bStress) Sustain(*Player, Room, Frame, DeltaSeconds);
    else
    {
        for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It) ++Frame.EnemyRounds;
        Frame.PlayerRounds = int32(Player->Combat.bRoundFlying);
    }
    for (const auto& Slot : Dungeon->AttackReservations)
    {
        if (Slot.Enemy.IsValid() && (Slot.bReleased ? GetWorld()->GetTimeSeconds() < Slot.ExpiresAt : true))
        {
            if (!Slot.bReleased) ++Frame.Telegraphs;
            Frame.Points += Slot.Cost;
        }
    }
    if (bCapture && !bMeasuring)
    {
        // A short sequence can be inspected for readability. Screenshot readbacks
        // must finish before the isolated timing window, including one second for
        // the last readback to drain out of the asynchronous render pipeline.
        if (FScreenshotRequest::IsScreenshotRequested()) return;
        if (Captures < 3)
        {
            if (!Captures && (Frame.Telegraphs == 0 || (bStress && Frame.Reactions != 3)) && Now - ReadyAt < Warmup)
                return;
            if (Now - LastCapture < .27) return;
            const FString Path = FPaths::ChangeExtension(Output, FString::Printf(TEXT("%02d.png"), Captures + 1));
            if (FPaths::FileExists(Path)) { Finish(TEXT("ExistingScreenshot")); return; }
            FScreenshotRequest::RequestScreenshot(Path, true, false);
            ++Captures;
            LastCapture = Now;
            return;
        }
        if (Now - LastCapture < 1.) return;
    }
    if (Now - ReadyAt < Warmup) return;
    if (!bMeasuring)
    {
        auto* Viewport = GetWorld()->GetGameViewport();
        const FIntPoint Size = Viewport && Viewport->Viewport ? Viewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
        UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT CAPTURE scene=%s width=%d height=%d screen=%d dynamic=%d maxfps=%.1f vsync=%d quality=%d shadow=%d effects=%d"),
            *Scene, Size.X, Size.Y, RoguePressure::Read(TEXT("r.ScreenPercentage")),
            RoguePressure::Read(TEXT("r.DynamicRes.OperationMode")), GEngine->GetMaxFPS(),
            RoguePressure::Read(TEXT("r.VSync")), RoguePressure::Read(TEXT("sg.ViewDistanceQuality")),
            RoguePressure::Read(TEXT("sg.ShadowQuality")), RoguePressure::Read(TEXT("sg.EffectsQuality")));
        if (Size != FIntPoint(1920, 1080) || GEngine->GetMaxFPS() > 0 || RoguePressure::Read(TEXT("r.VSync")) != 0 ||
            RoguePressure::Read(TEXT("r.ScreenPercentage")) != 100 || RoguePressure::Read(TEXT("r.DynamicRes.OperationMode")) != 0)
        { Finish(TEXT("WrongRenderSettings")); return; }
        FirstShotCount = Player->GetAcceptedAttackCount();
        FirstReactions = Player->Combat.Reactions;
        MeasureAt = LastFrame = Now;
        bMeasuring = true;
        return;
    }
    Sample(Frame, Now);
    if (Now - MeasureAt >= Duration) Finish();
#endif
}

#if !UE_BUILD_SHIPPING
void ARoguelitePressureVerification::SetUpFloor(ARogueliteDungeon& Dungeon, ARoguelitePlayerCharacter& Player)
{
    const bool bFinal = Scene == TEXT("final");
    RoomId = bFinal ? 0 : Scene == TEXT("elite") ? 6 : 3;
    Player.SetRole(ERogueliteRole::Gunner);
    Player.ConfigureStartingLoadout(3, 0, 0, true);
    Player.SetRunActive(true);
    for (int32 Circuit : {0, 4, 8}) Player.GrantCircuit(Circuit);
    Dungeon.DestroyFloor();
    Dungeon.FloorNumber = bFinal ? 4 : 3;
    Dungeon.WedgeCount = Dungeon.FloorNumber - 1;
    Dungeon.GenerateFloor(false);
    if (!Dungeon.Rooms.IsValidIndex(RoomId)) { Finish(TEXT("NoGeneratedRoom")); return; }
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.SetActorLocation(FVector(0,0,104), false, nullptr, ETeleportType::TeleportPhysics);
    Dungeon.StartRun();
    bConfigured = true;
}

void ARoguelitePressureVerification::Enter(ARogueliteDungeon& Dungeon, ARoguelitePlayerCharacter& Player)
{
    auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
    if (!Nav || Nav->IsNavigationBuildInProgress()) return;
    auto& Room = Dungeon.Rooms[RoomId];
    Center = Room.Center;
    FNavLocation Floor;
    if (!Nav->ProjectPointToNavigation(Center + FVector(-Room.HalfExtent.X * .57, 0, 90),
        Floor, FVector(415, 420, 380))) return;
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.SetActorLocation(Floor.Location + FVector(0,0,104), false, nullptr, ETeleportType::TeleportPhysics);
    Dungeon.CurrentRoomId = RoomId;
    Room.bDiscovered = true;
    if (Dungeon.IsFinalArena())
    {
        Dungeon.bFinalConfirmed = true;
        Dungeon.SetEventMarker(Room);
    }
    Dungeon.ActivateRoom(RoomId, &Player);
    // The elite is deployed in the room's final wave. Keep the generated
    // encounter and its real escorts; only skip the two preceding waves.
    if (Scene == TEXT("elite") && Room.bElite) Dungeon.PrepareWave(Room, Room.WaveCount);
    if (Scene == TEXT("stress"))
    {
        // Use the production deployment/visibility/path and staggered warning code.
        using E = ERogueliteEnemyType;
        Room.EnemyTypes.Reset();
        for (E Type : {E::ForgeCharger, E::Shooter, E::WindDiver, E::ChainWarden, E::HoverArcher, E::Bulwark,
            E::Riveter, E::Grunt, E::Runner, E::RootWhip, E::TideCaster, E::SeedLobber})
            Room.EnemyTypes.Add(uint8(Type));
        Room.PendingEnemies = Room.EnemyCount = Room.EnemyTypes.Num();
        Room.NextSpawnIndex = 0;
    }
    bEntered = true;
}

void ARoguelitePressureVerification::Pilot(ARoguelitePlayerCharacter& Player, const FRogueliteRoom& Room)
{
    const float Now = GetWorld()->GetTimeSeconds();
    const FVector Eye = Player.GetActorLocation();
    const double Clock = Now * .62;
    const FVector Goal = Center + FVector(-810 + FMath::Sin(Clock) * 220, FMath::Cos(Clock) * 620, 100);
    if (FVector::DistSquared2D(Eye, Goal) > 48.*48.)
        Player.AddMovementInput((Goal - Eye).GetSafeNormal2D(), .64f);
    const ARogueliteEnemy* Focus = nullptr;
    double Best = TNumericLimits<double>::Max();
    for (const auto& Weak : Room.Enemies)
    {
        const auto* Enemy = Weak.Get();
        if (!Enemy || !Enemy->IsAlive()) continue;
        const double Weight = FVector::DistSquared2D(Enemy->GetActorLocation(), Eye) +
            (Enemy->IsElite() ? 1e7 : 0.);
        if (Weight < Best) { Best = Weight; Focus = Enemy; }
    }
    if (!Focus) return;
    const FVector Direction = Focus->GetActorLocation() - Eye;
    auto* PC = Player.GetController();
    const FRotator Facing(-17., Direction.Rotation().Yaw, 0.);
    PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), Facing, GetWorld()->GetDeltaSeconds(), 4.5f));
    if (Now > NextShot)
    {
        Player.RequestManualAttack();
        NextShot = Now + (Scene == TEXT("stress") ? .44f : 1.35f);
    }
}

void ARoguelitePressureVerification::Sustain(ARoguelitePlayerCharacter& Player, const FRogueliteRoom& Room,
    FSample& Frame, float Dt)
{
    const float Now = GetWorld()->GetTimeSeconds();
    const FVector Eye = Player.GetActorLocation();
    TArray<ARogueliteEnemy*, TInlineAllocator<12>> Alive;
    for (const auto& Weak : Room.Enemies)
        if (auto* Enemy = Weak.Get(); Enemy && Enemy->IsAlive()) Alive.Add(Enemy);
    if (Alive.Num() != 12) return;

    // Keep the injected pool separate from naturally fired volleys. All 72 run the
    // real swept projectile, terrain, parry, damage and lifetime code every tick.
    Hostile.RemoveAllSwap([](const auto& Bolt){ return !Bolt.IsValid(); }, EAllowShrinking::No);
    while (Hostile.Num() < RoguePressure::HostileCount)
    {
        const float Angle = Pattern.FRandRange(-1.34f, 1.34f);
        const FVector Start = Center + FVector(FMath::Cos(Angle) * Pattern.FRandRange(750,1420),
            FMath::Sin(Angle) * 1320, Pattern.FRandRange(135,340));
        const FVector Aim = Eye + FVector(0, Pattern.FRandRange(-490,490), Pattern.FRandRange(-80,115));
        const FVector Dir = (Aim - Start).GetSafeNormal();
        auto* Bolt = GetWorld()->SpawnActor<ARogueliteHostileProjectile>(Start, Dir.Rotation());
        if (!Bolt) { Finish(TEXT("ProjectileSpawn")); return; }
        Bolt->Launch(Alive[1], Dir, Pattern.FRandRange(740,1180), 1.f);
        Hostile.Add(Bolt);
        ++EnemySpawned;
    }
    Frame.EnemyRounds = Hostile.Num();

    // Eight independent copies of the gunner's actual control round. Tick exactly
    // the flying part of the ability; running the whole ability tick would also
    // multiply the player's unrelated cooldown, resource and movement updates.
    auto& Combat = Player.Combat;
    const bool bWasFlying = Combat.bRoundFlying;
    const FVector OldPosition = Combat.RoundPosition, OldDirection = Combat.RoundDirection;
    const float OldTravel = Combat.RoundTravel;
    for (auto& Round : Friendly)
    {
        auto Launch = [&]()
        {
            const float Yaw = Pattern.FRandRange(-53,53);
            Round.Direction = FRotator(Pattern.FRandRange(-1.6f, 5.5f), Yaw, 0).Vector();
            Round.Position = Eye + Round.Direction * 76 + FVector(0,0,34);
            Round.Travel = 0;
            ++PlayerSpawned;
        };
        if (Round.Travel < 0) Launch();
        Combat.RoundDirection = Round.Direction;
        Combat.RoundPosition = Round.Position;
        Combat.RoundTravel = Round.Travel;
        Combat.bRoundFlying = true;
        Player.TickControlRound(Dt);
        if (Combat.bRoundFlying) { Round.Position = Combat.RoundPosition; Round.Travel = Combat.RoundTravel; }
        else Launch();
        ++Frame.PlayerRounds;
    }
    Combat.bRoundFlying = bWasFlying;
    Combat.RoundPosition = OldPosition;
    Combat.RoundDirection = OldDirection;
    Combat.RoundTravel = OldTravel;

    // The fixture supplies simultaneous primed targets, bypassing rotation and
    // cooldown only for these attacks. ResolveElements owns actual reaction
    // selection, spread, damage, sound and the 170 ms presentation.
    if (Now - LastPulseAt >= .11f)
    {
        const int32 Before = Combat.Reactions;
        FRogueStrike Saved = MoveTemp(Combat.Strike);
        for (int32 I = 0; I < 3; ++I)
        {
            auto* Enemy = Alive[(ReactSequence + I) % Alive.Num()];
            auto& Status = Combat.Targets.FindOrAdd(Enemy);
            Status = {};
            if (I == 1) Status.WetUntil = Now + 1.f;
            else Status.BurnTicks = 1;
            Combat.Strike = {};
            Combat.Strike.bRolled = true;
            Combat.Strike.Element = I == 0 ? 4 : 8;
            Player.ResolveElements(Enemy);
        }
        Combat.Strike = MoveTemp(Saved);
        PulseCount = Combat.Reactions - Before;
        ReactSequence = (ReactSequence + 3) % Alive.Num();
        LastPulseAt = Now;
    }
    Frame.Reactions = Now - LastPulseAt < .17f ? PulseCount : 0;
}

void ARoguelitePressureVerification::Sample(FSample& Frame, double Now)
{
    // Capture consecutive real frame intervals. Simulation delta is clamped by
    // Unreal on hitches. Keep every wall sample including long intervals.
    Frame.Seconds = Now - MeasureAt;
    Frame.Wall = (Now - LastFrame) * 1000.;
    LastFrame = Now;
    Frame.Game = FPlatformTime::ToMilliseconds(GGameThreadTime);
    Frame.Render = FPlatformTime::ToMilliseconds(GRenderThreadTime);
    Frame.RHI = FPlatformTime::ToMilliseconds(GRHIThreadTime);
    Frame.GPU = FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles());
    Frame.DrawCalls = GNumDrawCallsRHI[0];
    Frame.Primitives = GNumPrimitivesDrawnRHI[0];
    FRHIMemoryStats Memory;
    RHIGetMemoryStats(Memory);
    if (Memory.BudgetLocal)
    {
        Frame.Local = Memory.UsedLocal / RoguePressure::MiB;
        Frame.Budget = Memory.BudgetLocal / RoguePressure::MiB;
        Frame.Demoted = Memory.DemotedLocal / RoguePressure::MiB;
    }
    // Avoid forcing a D3D12 memory collection and texture pool update in the
    // measured path. These counters are the latest RHI snapshot, as for stat unit.
    Frame.Textures = (GRHIGlobals.StreamingTextureMemorySizeInKB +
        GRHIGlobals.NonStreamingTextureMemorySizeInKB) / 1024.;
    Samples.Add(Frame);
}

void ARoguelitePressureVerification::Finish(const FString& Failure)
{
    if (bDone) return;
    bDone = true;
    FString Reason = Failure;
    auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    const int32 Shots = Player ? Player->GetAcceptedAttackCount() - FirstShotCount : 0;
    const int32 Reactions = Player ? Player->Combat.Reactions - FirstReactions : 0;
    const int32 Count = Samples.Num();
    int32 Over16 = 0, Over33 = 0, Hitches = 0, Full = 0, Warn = 0, Peak = 0, OverBudget = 0;
    FString Csv = TEXT("elapsed_s,wall_ms,game_ms,render_ms,gpu_ms,rhi_ms,local_mib,budget_mib,textures_mib,demoted_mib,alive,flyers,elites,boss_phase,enemy_rounds,player_rounds,injected_reactions,warnings,points,draw_calls,primitives\n");
    for (const auto& F : Samples)
    {
        if (F.Wall > 1000. / 60.) ++Over16;
        if (F.Wall > 1000. / 30.) ++Over33;
        if (F.Wall > 50.) ++Hitches;
        if (F.Telegraphs > 0) ++Warn;
        if (F.Points > 5) ++OverBudget;
        Peak = FMath::Max(Peak, F.Points);
        if (F.Alive == 12 && F.Flying == 2 && F.EnemyRounds >= 72 && F.PlayerRounds >= 8 && F.Reactions == 3)
            ++Full;
        Csv += FString::Printf(TEXT("%.6f,%.5f,%.5f,%.5f,%.5f,%.5f,%.3f,%.3f,%.3f,%.3f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d\n"),
            F.Seconds, F.Wall, F.Game, F.Render, F.GPU, F.RHI, F.Local, F.Budget, F.Textures, F.Demoted,
            F.Alive, F.Flying, F.Elite, F.BossPhase, F.EnemyRounds, F.PlayerRounds, F.Reactions, F.Telegraphs,
            F.Points, F.DrawCalls, F.Primitives);
    }
    if (Count && !FFileHelper::SaveStringToFile(Csv, *Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,
        &IFileManager::Get(), FILEWRITE_NoReplaceExisting) && Reason.IsEmpty()) Reason = TEXT("CsvWriteFailed");

    auto Report = [&](const TCHAR* Metric, double FSample::* Field)
    {
        TArray<double> Values;
        Values.Reserve(Count);
        for (const auto& F : Samples) Values.Add(F.*Field);
        return RoguePressure::Distribution(Scene, Metric, MoveTemp(Values));
    };
    const int32 Wall = Report(TEXT("wall_ms"), &FSample::Wall);
    const int32 Game = Report(TEXT("game_ms"), &FSample::Game);
    const int32 Render = Report(TEXT("render_ms"), &FSample::Render);
    const int32 GPU = Report(TEXT("gpu_ms"), &FSample::GPU);
    Report(TEXT("rhi_ms"), &FSample::RHI);
    const int32 Memory = Report(TEXT("local_mib"), &FSample::Local);
    Report(TEXT("budget_mib"), &FSample::Budget);
    Report(TEXT("textures_mib"), &FSample::Textures);
    const double Elapsed = Count ? Samples.Last().Seconds : 0.;
    if (Reason.IsEmpty())
    {
        if (Count < 30 || Wall != Count || Elapsed < Duration) Reason = TEXT("ShortSample");
        else if (Game < Count * .9 || Render < Count * .9) Reason = TEXT("MissingFrameCounters");
        else if (Scene == TEXT("stress") && Full != Count) Reason = TEXT("PressureGap");
        else if (Shots <= 0) Reason = TEXT("PlayerNotAttacking");
        else if (Warn == 0) Reason = TEXT("NoTelegraphs");
    }
    UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT COMPLETE scene=%s status=%s reason=%s frames=%d elapsed=%.4f fps=%.3f over16=%d over33=%d over50=%d gpu_valid=%d memory_valid=%d warnings=%d peak_points=%d over_budget=%d shots=%d reactions=%d full_pressure=%d injected_enemy=%d injected_player=%d"),
        *Scene, Reason.IsEmpty() ? TEXT("captured") : TEXT("failed"), Reason.IsEmpty() ? TEXT("None") : *Reason,
        Count, Elapsed, Elapsed > 0. ? Count / Elapsed : 0., Over16, Over33, Hitches, GPU, Memory, Warn, Peak,
        OverBudget, Shots, Reactions, Full, EnemySpawned, PlayerSpawned);
    FPlatformMisc::RequestExitWithStatus(false, Reason.IsEmpty() ? 0 : 1);
}
#endif
