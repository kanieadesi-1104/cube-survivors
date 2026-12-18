#include "RogueliteFeelVerification.h"
#include "RogueliteMVP.h"
#include "RoguelitePresentation.h"

#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundWave.h"
#include "TimerManager.h"

namespace
{
    constexpr float FloorTop = 1950.0f;
    const TCHAR* Cues[] = { TEXT("Swing"), TEXT("Hit"), TEXT("Kill"), TEXT("Hurt"), TEXT("Dash"), TEXT("Telegraph"), TEXT("Upgrade") };

    template<typename ComponentType>
    ComponentType* Named(AActor* Owner, const TCHAR* Name)
    {
        if (!Owner) return nullptr;
        TArray<ComponentType*> Components;
        Owner->GetComponents(Components);
        for (ComponentType* Component : Components)
            if (Component->GetFName() == Name) return Component;
        return nullptr;
    }

    bool ReadTint(AActor* Owner, const TCHAR* MeshName, FLinearColor& Color)
    {
        UStaticMeshComponent* Mesh = Named<UStaticMeshComponent>(Owner, MeshName);
        UMaterialInstanceDynamic* Material = Mesh ? Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0)) : nullptr;
        if (!Material) return false;
        Color = Material->K2_GetVectorParameterValue(TEXT("Tint"));
        return true;
    }
}

ARogueliteFeelVerification::ARogueliteFeelVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    // Observe finished actor, movement and timer work rather than partially updated frame state.
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ARogueliteFeelVerification::Check(bool Condition, const FString& Label)
{
    if (!Condition) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("COMBAT_FEEL %s %s"), Condition ? TEXT("PASS") : TEXT("FAIL"), *Label);
}

void ARogueliteFeelVerification::Next(int32 NewStage, float RealDelay)
{
    Stage = NewStage;
    StageBegan = FPlatformTime::Seconds();
    Deadline = StageBegan + RealDelay;
}

void ARogueliteFeelVerification::ClearFixture()
{
    if (PC && PC->PlayerInput) PC->PlayerInput->FlushPressedKeys();
    if (PC) PC->SetPause(false);
    if (Player) { Player->SetRunActive(false); Player->GetCharacterMovement()->StopMovementImmediately(); }
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It) It->Destroy();
    for (TActorIterator<ARoguelitePickup> It(GetWorld()); It; ++It) It->Destroy();
    for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It) It->Destroy();
    Target.Reset(); Warning.Reset();
    if (Mode) GetWorldTimerManager().ClearAllTimersForObject(Mode);
}

void ARogueliteFeelVerification::PlacePlayer(bool Active)
{
    Player->SetRole(ERogueliteRole::Swordfighter);
    Player->SetActorLocation(FVector(0, 0, FloorTop + Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15f), false, nullptr, ETeleportType::TeleportPhysics);
    Player->SetActorRotation(FRotator::ZeroRotator);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->SetRunActive(Active);
    PC->SetControlRotation(FRotator(-25, 0, 0));
}

ARogueliteEnemy* ARogueliteFeelVerification::SpawnEnemy(bool Runner, const FVector& Offset, bool Live, float Pressure)
{
    FActorSpawnParameters Parameters;
    Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    ARogueliteEnemy* Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(FVector(Offset.X, Offset.Y, FloorTop + 62.15f), FRotator::ZeroRotator, Parameters);
    if (Enemy)
    {
        Enemy->Configure(Runner ? ERogueliteEnemyType::Runner : ERogueliteEnemyType::Grunt, Pressure);
        Enemy->SetActorTickEnabled(Live);
        if (!Live) Enemy->GetCharacterMovement()->DisableMovement();
        AddTickPrerequisiteActor(Enemy);
        AddTickPrerequisiteComponent(Enemy->GetCharacterMovement());
    }
    Target = Enemy;
    return Enemy;
}

bool ARogueliteFeelVerification::EffectIsSafe(ARoguelitePresentation* Effect) const
{
    if (!IsValid(Effect) || Effect->GetActorEnableCollision() || Effect->GetVisiblePieceCount() <= 0
        || Effect->PrimaryActorTick.bTickEvenWhenPaused || !Effect->HasAnyFlags(RF_Transient)) return false;
    TArray<UInstancedStaticMeshComponent*> Meshes;
    Effect->GetComponents(Meshes);
    if (Meshes.IsEmpty()) return false;
    for (UInstancedStaticMeshComponent* Mesh : Meshes)
    {
        if (!Mesh->GetStaticMesh() || Mesh->GetCollisionEnabled() != ECollisionEnabled::NoCollision
            || Mesh->GetGenerateOverlapEvents() || Mesh->CanEverAffectNavigation() || Mesh->CastShadow
            || !Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0))) return false;
    }
    return true;
}

void ARogueliteFeelVerification::BeginSwordProbe(bool Upgraded)
{
    ClearFixture(); PlacePlayer(true);
    bUpgraded = Upgraded;
    if (Upgraded)
    {
        bool Speed = false, Range = false;
        for (int32 Attempt = 0; Attempt < 20 && (!Speed || !Range); ++Attempt)
        {
            Player->AddExperience(Player->GetNextLevelExperience() - Player->GetExperience());
            int32 Choice = 0;
            for (int32 Index = 0; Index < 3; ++Index)
                if ((!Speed && Player->GetUpgradeKind(Index) == 1) || (!Range && Player->GetUpgradeKind(Index) == 5)) { Choice = Index; break; }
            const int32 Kind = Player->GetUpgradeKind(Choice);
            Player->ChooseUpgrade(Choice);
            Speed |= Kind == 1; Range |= Kind == 5;
        }
        Check(Speed && Range && Player->GetSwordRange() > 260, TEXT("real level choices apply attack-speed and range upgrades"));
    }
    SpawnEnemy(false, FVector(0, 190, 0), false, 100);
    BodyRest = Body.IsValid() ? Body->GetRelativeTransform() : FTransform::Identity;
    LastCycle = Player->GetCompletedSwordCycles();
    ClosedCycles = HealthDrops = 0; PreviousCompletionTime = CompletionSpacing = MaxHandError = 0;
    PreviousHP = Target.IsValid() ? Target->GetHealth() : 0;
    bBodyMoves = bPoseDrift = bHandDrift = bSeenTrail = false;
    Next(10);
}

void ARogueliteFeelVerification::ObserveSword()
{
    if (!Target.IsValid()) return;
    if (Grip.IsValid() && Hand.IsValid())
    {
        MaxHandError = FMath::Max(MaxHandError, float(FVector::Distance(Grip->GetComponentLocation(), Hand->GetComponentLocation())));
        bHandDrift |= MaxHandError > 0.5f;
    }
    else bHandDrift = true;
    const float Phase = Player->GetSwordCyclePhase();
    if (Body.IsValid() && Player->IsSwordSwinging() && Phase > .15f && Phase < .85f)
        bBodyMoves |= !Body->GetRelativeTransform().Equals(BodyRest, .02f);
    for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It)
        if (!It->IsTelegraph() && EffectIsSafe(*It)) bSeenTrail = true;
    if (Target->GetHealth() < PreviousHP) ++HealthDrops;
    PreviousHP = Target->GetHealth();
    const int32 Cycles = Player->GetCompletedSwordCycles();
    if (Cycles > LastCycle)
    {
        ++ClosedCycles;
        const float Now = GetWorld()->GetTimeSeconds();
        if (PreviousCompletionTime > 0) CompletionSpacing += Now - PreviousCompletionTime;
        PreviousCompletionTime = Now;
        bPoseDrift |= !Player->GetSwordRelativeTransform().Equals(Player->GetSwordRestTransform(), .001f)
            || (Grip.IsValid() && (!Grip->GetRelativeLocation().Equals(FVector(20, 28, 0), .001f) || !Grip->GetRelativeRotation().IsNearlyZero(.001f)))
            || (Body.IsValid() && !Body->GetRelativeRotation().IsNearlyZero(.05f));
        LastCycle = Cycles;
    }
}

void ARogueliteFeelVerification::EndSwordProbe()
{
    const FString Prefix = bUpgraded ? TEXT("upgraded") : TEXT("baseline");
    if (ClosedCycles < 3 || HealthDrops < 3)
    {
        UE_LOG(LogTemp, Display, TEXT("COMBAT_FEEL SWORD_FIXTURE upgraded=%d player=%s target=%s cycles=%d hits=%d pending_upgrade=%d combat_target=%s"),
            bUpgraded, *Player->GetActorLocation().ToString(), Target.IsValid() ? *Target->GetActorLocation().ToString() : TEXT("missing"),
            ClosedCycles, HealthDrops, Player->HasPendingUpgrade(), *GetNameSafe(Player->GetCombatTarget()));
    }
    Check(ClosedCycles >= 3 && !bPoseDrift, Prefix + TEXT(" three sword cycles return blade, grip and torso to rest"));
    Check(bBodyMoves && !bHandDrift && MaxHandError <= .5f, Prefix + FString::Printf(TEXT(" torso animates and right hand stays on grip (max error %.3f cm)"), MaxHandError));
    Check(HealthDrops >= 3 && bSeenTrail, Prefix + TEXT(" real enemy loses health and runtime sweep/impact meshes appear"));
    const float Spacing = ClosedCycles > 1 ? CompletionSpacing / (ClosedCycles - 1) : 0;
    if (bUpgraded) Check(Spacing > 0 && Spacing < BaselineSpacing - .025f, FString::Printf(TEXT("upgrades shorten observed full-cycle spacing %.3f -> %.3f s"), BaselineSpacing, Spacing));
    else BaselineSpacing = Spacing;
}

void ARogueliteFeelVerification::BeginEnemyProbe(int32 Variant)
{
    ClearFixture(); PlacePlayer(false);
    EnemyVariant = Variant;
    SpawnEnemy(Variant == 1, FVector(110, 0, 0), true);
    PreviousHP = Player->GetHealth(); HealthDrops = 0; HitAt = WarningStarted = 0;
    bSeenWarning = bEarlyDamage = false; bWarningFixed = true;
    Next(20);
}

void ARogueliteFeelVerification::ObserveEnemy()
{
    if (!Target.IsValid()) return;
    if (Target->IsTelegraphing())
    {
        if (!bSeenWarning)
        {
            WarningStarted = GetWorld()->GetTimeSeconds();
            WarningDirection = Target->GetAttackDirection();
            for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It)
                if (It->IsTelegraph()) { Warning = *It; break; }
            Check(Warning.IsValid() && EffectIsSafe(Warning.Get()), FString::Printf(TEXT("enemy variant %d opens visible collision-free mesh telegraph"), EnemyVariant));
            if (Warning.IsValid())
            {
                WarningPose = Warning->GetActorTransform();
                Check(Warning->GetActorLocation().Equals(Target->GetTelegraphLocation() + FVector(0, 0, 3), .2f), TEXT("warning mesh is anchored on actual traced ground"));
            }
            bSeenWarning = true;
            if (EnemyVariant == 2)
                Player->SetActorLocation(FVector(220, 0, Player->GetActorLocation().Z), false, nullptr, ETeleportType::TeleportPhysics);
        }
        if (Warning.IsValid()) bWarningFixed &= Warning->GetActorTransform().Equals(WarningPose, .001f);
        bWarningFixed &= Target->GetAttackDirection().Equals(WarningDirection, .001f);
        bEarlyDamage |= Player->GetHealth() < PreviousHP;
    }
    if (Player->GetHealth() < PreviousHP)
    {
        ++HealthDrops;
        if (HitAt == 0) HitAt = GetWorld()->GetTimeSeconds();
    }
    PreviousHP = Player->GetHealth();
}

void ARogueliteFeelVerification::Finish()
{
    ClearFixture();
    if (Player)
    {
        Player->SetRole(ERogueliteRole::Swordfighter);
        Player->SetActorTransform(SavedPlayerTransform, false, nullptr, ETeleportType::TeleportPhysics);
        Player->SetRunActive(true);
    }
    if (PC) { PC->SetControlRotation(SavedControlRotation); PC->SetPause(false); }
    if (Floor.IsValid()) Floor->Destroy();
    for (TWeakObjectPtr<UAudioComponent> Audio : AudioComponents) if (Audio.IsValid()) Audio->Stop();
    UE_LOG(LogTemp, Display, TEXT("COMBAT_FEEL COMPLETE failures=%d duration=%.2f"), Failures, FPlatformTime::Seconds() - Started);
    Stage = 999;
    FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}

void ARogueliteFeelVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Stage == 999) return;
    const double Now = FPlatformTime::Seconds();
    if (!Started) { Started = Now; Deadline = Now + .3; }
    PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (Now - Started > 35) { Check(false, TEXT("verification exceeded real-time deadline")); Finish(); return; }
    if (!PC || !Player || !Mode || !PC->PlayerInput) return;
    GetWorldTimerManager().ClearAllTimersForObject(Mode);
    if (Stage == 10) ObserveSword();
    if (Stage == 12) bSeenMovingAttack |= Player->IsSwordSwinging();
    if (Stage == 20) ObserveEnemy();
    if (Stage == 31 && Target.IsValid())
    {
        FLinearColor Color;
        if (ReadTint(Target.Get(), TEXT("EnemyBlockBody"), Color))
            bSeenFlash |= Color.G > TintBefore.G + .15f && Color.B > TintBefore.B + .15f;
        if (EnemyRoot.IsValid()) bSeenReaction |= !EnemyRoot->GetRelativeTransform().Equals(RecoilRest, .2f);
    }
    if (Now < Deadline) return;
    switch (Stage)
    {
    case 0:
    {
        SavedPlayerTransform = Player->GetActorTransform(); SavedControlRotation = PC->GetControlRotation();
        AddTickPrerequisiteActor(Player); AddTickPrerequisiteComponent(Player->GetCharacterMovement());
        ClearFixture();
        Check(Mode->IsRunStarted() && PC->IsGameplayInputAllowed(), TEXT("feelverify enters a real started gameplay session"));
        AStaticMeshActor* Ground = GetWorld()->SpawnActor<AStaticMeshActor>(FVector(0, 0, FloorTop - 50), FRotator::ZeroRotator);
        if (!Ground) { Check(false, TEXT("isolated fixture floor spawned")); Finish(); return; }
        // StaticMeshActor defaults to Static; runtime SetStaticMesh rejects that mobility.
        // The floor is movable for construction, but remains WorldStatic for production floor probes.
        Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Ground->SetActorScale3D(FVector(30, 30, 1));
        Ground->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
        Ground->GetStaticMeshComponent()->SetCollisionObjectType(ECC_WorldStatic);
        Ground->GetStaticMeshComponent()->SetCollisionResponseToAllChannels(ECR_Block);
        Floor = Ground;
        bool FloorReady = Ground->GetStaticMeshComponent()->GetStaticMesh() != nullptr;
        const FVector FloorProbes[] = { FVector(0, 0, FloorTop), FVector(110, 0, FloorTop), FVector(0, 190, FloorTop) };
        for (const FVector& Probe : FloorProbes)
        {
            FHitResult Hit;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(FeelFixtureFloor), false, Player);
            const bool HitFloor = GetWorld()->LineTraceSingleByObjectType(Hit, Probe + FVector(0, 0, 100), Probe - FVector(0, 0, 100),
                FCollisionObjectQueryParams(ECC_WorldStatic), Query);
            FloorReady &= HitFloor && Hit.GetActor() == Ground && FMath::Abs(Hit.ImpactPoint.Z - FloorTop) < .1f && Hit.ImpactNormal.Z > .99f;
        }
        Check(FloorReady, TEXT("isolated runtime floor has a real mesh and WorldStatic collision under all combat fixtures"));
        if (!FloorReady) { Finish(); return; }
        PlacePlayer(false);
        Body = Named<USceneComponent>(Player, TEXT("BlockBody"));
        Grip = Named<USceneComponent>(Player, TEXT("SwordGripPivot"));
        Hand = Named<USceneComponent>(Player, TEXT("FighterHandR"));
        bool AllParts = true;
        const TCHAR* Names[] = { TEXT("FighterHead"), TEXT("FighterUpperArmL"), TEXT("FighterForearmL"), TEXT("FighterHandL"), TEXT("FighterUpperArmR"), TEXT("FighterForearmR"), TEXT("FighterHandR"), TEXT("FighterLegL"), TEXT("FighterLegR"), TEXT("FighterFootL"), TEXT("FighterFootR") };
        for (const TCHAR* Name : Names)
        {
            UStaticMeshComponent* Part = Named<UStaticMeshComponent>(Player, Name);
            AllParts &= Part && Part->GetStaticMesh() && Part->IsVisible() && Part->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
        }
        Check(AllParts && Body.IsValid() && Grip.IsValid() && Hand.IsValid(), TEXT("swordfighter has visible head, articulated arms/hands and legs/feet without extra collision"));
        UMaterial* Material = LoadObject<UMaterial>(nullptr, TEXT("/Game/Roguelite/Materials/M_CombatEffect.M_CombatEffect"));
        Check(Material && Material->GetBlendMode() == BLEND_Translucent && Material->GetShadingModels().HasShadingModel(MSM_Unlit), TEXT("runtime-path combat material is translucent and unlit"));
        Next(1, .2f); break;
    }
    case 1:
    {
        const FString Name = FString::Printf(TEXT("SFX_%s"), Cues[AudioIndex]);
        const FString Path = FString::Printf(TEXT("/Game/Roguelite/Audio/%s.%s"), *Name, *Name);
        USoundWave* Wave = LoadObject<USoundWave>(nullptr, *Path);
        Check(Wave && Wave->GetDuration() > .05f && Wave->NumChannels > 0, Name + TEXT(" imported SoundWave has nonzero duration and channels"));
        ARoguelitePresentation::Sound(GetWorld(), Cues[AudioIndex], Player->GetActorLocation(), .5f);
        UAudioComponent* Audio = ARoguelitePresentation::GetLastDispatchedSound();
        Check(Audio && Audio->GetSound() == Wave && Audio->IsPlaying() && Audio->bAutoDestroy, Name + TEXT(" audio device allocates an actually playing auto-destroy component"));
        if (Audio) AudioComponents.Add(Audio);
        ++AudioIndex;
        Next(AudioIndex < UE_ARRAY_COUNT(Cues) ? 1 : 2, .12f); break;
    }
    case 2:
    {
        Warning = ARoguelitePresentation::Telegraph(GetWorld(), FVector(0, 0, FloorTop), FVector::ForwardVector, 150, 70, .65f);
        ARoguelitePresentation::SweepTrail(GetWorld(), Player->GetActorLocation(), FVector::ForwardVector, 140, -65, 65);
        ARoguelitePresentation::Impact(GetWorld(), Player->GetActorLocation(), FVector::ForwardVector, true);
        ARoguelitePresentation::Pulse(GetWorld(), FVector(0, 0, FloorTop), 100, FLinearColor(.2f, .8f, 1));
        int32 Count = 0; bool Safe = true;
        for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It) { ++Count; Safe &= EffectIsSafe(*It); }
        Check(Count >= 5 && Safe, TEXT("telegraph, sweep, lethal burst and pulses own visible collision-free transient mesh instances"));
        Next(3, .12f); break;
    }
    case 3:
        Check(Warning.IsValid() && Warning->GetProgress() > 0, TEXT("telegraph progresses in game time"));
        if (Warning.IsValid()) { WarningProgress = Warning->GetProgress(); WarningPose = Warning->GetActorTransform(); }
        PC->SetPause(true); Next(4, .4f); break;
    case 4:
        Check(PC->IsPaused() && Warning.IsValid() && FMath::IsNearlyEqual(Warning->GetProgress(), WarningProgress, .0001f)
            && Warning->GetActorTransform().Equals(WarningPose, .0001f), TEXT("pause freezes actual effect age and transform for real-time interval"));
        PC->SetPause(false); Next(5, .85f); break;
    case 5:
    {
        int32 Remaining = 0; for (TActorIterator<ARoguelitePresentation> It(GetWorld()); It; ++It) if (!It->IsActorBeingDestroyed()) ++Remaining;
        Check(!Warning.IsValid() && Remaining == 0, TEXT("resume allows all expired effect actors to be reclaimed without residue"));
        bool AudioStopped = true; for (TWeakObjectPtr<UAudioComponent> Audio : AudioComponents) AudioStopped &= !Audio.IsValid();
        Check(AudioStopped && AudioComponents.Num() == UE_ARRAY_COUNT(Cues), TEXT("all seven dispatched one-shot audio components auto-destroy after playback"));
        BeginSwordProbe(false); break;
    }
    case 10:
        if (ClosedCycles >= 3 || Now - StageBegan > 5)
        {
            EndSwordProbe();
            if (!bUpgraded) BeginSwordProbe(true);
            else
            {
                Player->GetCharacterMovement()->StopMovementImmediately();
                StartPosition = Player->GetActorLocation(); bSeenMovingAttack = false;
                PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::W,
                    IE_Pressed, 1.f, false, FPlatformTime::Cycles64()));
                Next(12, .45f);
            }
        }
        break;
    case 12:
    {
        PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, INPUTDEVICEID_NONE, EKeys::W,
            IE_Released, 0.f, false, FPlatformTime::Cycles64()));
        const FVector Moved = Player->GetActorLocation() - StartPosition;
        Check(bSeenMovingAttack && Moved.X > 80 && FMath::Abs(Moved.Y) < 3
            && FMath::Abs(FMath::FindDeltaAngleDegrees(0, Player->GetActorRotation().Yaw)) < 2
            && FMath::Abs(FMath::FindDeltaAngleDegrees(0, PC->GetControlRotation().Yaw)) < 2,
            FString::Printf(TEXT("real W input moves straight during side-target attacks without body/camera steering (%.1f, %.1f cm)"), Moved.X, Moved.Y));
        BeginEnemyProbe(0); break;
    }
    case 20:
        if (bSeenWarning && GetWorld()->GetTimeSeconds() - WarningStarted > .85f)
        {
            Check(!bEarlyDamage && bWarningFixed, FString::Printf(TEXT("enemy variant %d keeps warning origin/direction fixed and never damages during windup"), EnemyVariant));
            if (EnemyVariant < 2)
            {
                const float Delay = HitAt > 0 ? HitAt - WarningStarted : 0;
                Check(HealthDrops == 1 && Delay >= (EnemyVariant == 0 ? .47f : .30f), FString::Printf(TEXT("enemy variant %d lands exactly one real health hit after visible warning (%.3f s)"), EnemyVariant, Delay));
                if (EnemyVariant == 0) GruntDelay = Delay; else RunnerDelay = Delay;
            }
            else Check(HealthDrops == 0, TEXT("moving behind a committed warning avoids the real strike"));
            if (EnemyVariant < 2) BeginEnemyProbe(EnemyVariant + 1);
            else
            {
                Check(RunnerDelay > 0 && GruntDelay - RunnerDelay > .10f, FString::Printf(TEXT("Runner and Grunt have distinct observed attack timing (%.3f / %.3f s)"), RunnerDelay, GruntDelay));
                ClearFixture(); PlacePlayer(false);
                SpawnEnemy(false, FVector(200, 0, 0), true);
                // Actor remains ticking for visual reaction; fixed movement and distant player prevent a new attack.
                if (Target.IsValid()) Target->GetCharacterMovement()->DisableMovement();
                Next(30, .1f);
            }
        }
        else if (Now - StageBegan > 2.5)
        {
            Check(false, FString::Printf(TEXT("enemy variant %d did not complete observable warning/strike"), EnemyVariant));
            if (EnemyVariant < 2) BeginEnemyProbe(EnemyVariant + 1); else Next(40);
        }
        break;
    case 30:
        if (!Target.IsValid()) { Check(false, TEXT("reaction fixture exists")); Next(40); break; }
        EnemyRoot = Named<USceneComponent>(Target.Get(), TEXT("EnemyVisualRoot"));
        RecoilRest = EnemyRoot.IsValid() ? EnemyRoot->GetRelativeTransform() : FTransform::Identity;
        ReadTint(Target.Get(), TEXT("EnemyBlockBody"), TintBefore);
        StartPosition = Target->GetActorLocation(); bSeenReaction = bSeenFlash = false;
        Target->ReceiveDamage(1, Player); Next(31, .22f); break;
    case 31:
        Check(Target.IsValid() && Target->GetHealth() == Target->GetMaxHealth() - 1 && bSeenReaction && bSeenFlash,
            TEXT("production damage changes health, flashes the actual material and recoils visual components"));
        Check(Target.IsValid() && Target->GetActorLocation().Equals(StartPosition, .2f), TEXT("hit reaction leaves enemy collision root in place"));
        Next(32, .12f); break;
    case 32:
    {
        FLinearColor Restored;
        Check(Target.IsValid() && EnemyRoot.IsValid() && EnemyRoot->GetRelativeTransform().Equals(RecoilRest, .1f)
            && ReadTint(Target.Get(), TEXT("EnemyBlockBody"), Restored) && Restored.Equals(TintBefore, .01f), TEXT("hit reaction returns mesh pose and material tint to their original values"));
        if (!Target.IsValid()) { Next(40); break; }
        KillBefore = Mode->GetKillCount();
        Target->SetActorTickEnabled(false);
        Target->ReceiveDamage(10000, Player);
        Target->ReceiveDamage(10000, Player);
        Check(Target.IsValid() && !Target->IsAlive() && !Target->GetActorEnableCollision()
            && Target->GetCapsuleComponent()->GetCollisionEnabled() == ECollisionEnabled::NoCollision
            && Mode->GetKillCount() == KillBefore + 1, TEXT("lethal hit immediately disables collision and notifies exactly once even after duplicate damage"));
        Next(33, .12f); break;
    }
    case 33:
        Check(Target.IsValid() && EnemyRoot.IsValid() && EnemyRoot->GetRelativeScale3D().Size() < RecoilRest.GetScale3D().Size() * .98f,
            TEXT("death re-enables presentation on a tick-disabled fixture and visibly shrinks its corpse"));
        Next(34, .32f); break;
    case 34:
        Check(!Target.IsValid() && Mode->GetKillCount() == KillBefore + 1, TEXT("corpse is destroyed after 0.32 seconds without a second defeat notification"));
        Next(40, .2f); break;
    case 40:
        Finish(); break;
    default:
        Check(false, TEXT("unknown verifier stage")); Finish(); break;
    }
}
