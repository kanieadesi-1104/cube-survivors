#include "RogueliteDungeonVerification.h"
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformTime.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Crc.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Misc/FileHelper.h"
#include "NavigationPath.h"
#include "NavigationSystem.h"
#include "UnrealClient.h"

namespace
{
    int32 Failures = 0, CompletedRuns = 0;
    bool AuditMain = false;
    int32 CaptureFrame = 0;
    double NextCapture = 0, CaptureStarted = 0;
    FString CaptureDirectory;
    FString Canonical(const TArray<FRogueliteRoom>& Rooms)
    {
        FString Value;
        for (const auto& R : Rooms)
        {
            Value += FString::Printf(TEXT("%d:%d,%d:%d:%d:%d:%d:"), R.Id, R.Grid.X, R.Grid.Y, int32(R.Type), R.TemplateIndex, R.EnemyCount, R.bMainRoute);
            TArray<int32> Links = R.Neighbors; Links.Sort();
            for (int32 N : Links) Value += FString::Printf(TEXT("%d,"), N);
            Value += TEXT("/"); for (uint8 Type : R.EnemyTypes) Value += FString::FromInt(Type) + TEXT(",");
            Value += TEXT(";");
        }
        return Value;
    }

    bool HasReturningTrail(const TArray<FRogueliteRoom>& Rooms)
    {
        if (Rooms.Num() < 7 || Rooms[4].Type != ERogueliteRoomType::Boss || Rooms[4].Neighbors.Num() != 1)
            return false;
        TArray<int32> Queue{1};
        TSet<int32> Seen{1};
        for (int32 I = 0; I < Queue.Num(); ++I)
        {
            for (int32 N : Rooms[Queue[I]].Neighbors)
            {
                if (Seen.Contains(N) || !Rooms.IsValidIndex(N)) continue;
                if (Rooms[N].bMainRoute)
                {
                    if (N == 2 && !Rooms[Queue[I]].bMainRoute && Rooms[Queue[I]].Type == ERogueliteRoomType::Passage)
                        return true;
                    continue;
                }
                Seen.Add(N);
                Queue.Add(N);
            }
        }
        return false;
    }

    bool TerraceHasTwoRamps(UWorld* World, AActor* Terrace, const TArray<AActor*>& Slopes)
    {
        auto* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
        const FVector Center = Terrace->GetActorLocation();
        FNavLocation NavTop;
        auto Fail = [&](const TCHAR* Stage, const FVector& Probe)
        {
            UE_LOG(LogTemp, Display, TEXT("V7_TERRACE failure=%s center=%s probe=%s"),Stage,*Center.ToCompactString(),*Probe.ToCompactString());
            return false;
        };
        if (!Nav || !Nav->ProjectPointToNavigation(Center + FVector(0,0,40),NavTop,FVector(55,55,55))) return Fail(TEXT("top-nav"),Center);
        TArray<FVector> AscentDirections;
        for (AActor* Ramp : Slopes)
        {
            const FVector Middle = Ramp->GetActorLocation();
            if (FVector::Dist2D(Middle,Center)>700) continue;
            const FVector Out = (Middle-Center).GetSafeNormal2D();
            const FVector Foot = Middle + Out*200;
            FHitResult TopHit, MidHit, FootHit;
            auto Probe = [&](FVector Point, FHitResult& Hit)
            {
                return World->LineTraceSingleByChannel(Hit,FVector(Point.X,Point.Y,145),FVector(Point.X,Point.Y,-45),ECC_WorldStatic);
            };
            if (!Probe(Center,TopHit) || !Probe(Middle,MidHit) || !Probe(Foot,FootHit) ||
                TopHit.GetActor()!=Terrace || MidHit.GetActor()!=Ramp ||
                !FMath::IsNearlyEqual(TopHit.ImpactPoint.Z-FootHit.ImpactPoint.Z,72.0,3.0) ||
                !FMath::IsNearlyEqual(MidHit.ImpactPoint.Z-FootHit.ImpactPoint.Z,36.0,3.0))
            {
                UE_LOG(LogTemp, Display, TEXT("V7_TERRACE hit top=%s/%.1f mid=%s/%.1f foot=%s/%.1f expected_mid=%s"),
                    *GetNameSafe(TopHit.GetActor()),TopHit.ImpactPoint.Z,*GetNameSafe(MidHit.GetActor()),MidHit.ImpactPoint.Z,
                    *GetNameSafe(FootHit.GetActor()),FootHit.ImpactPoint.Z,*GetNameSafe(Ramp));
                return Fail(TEXT("surface"),Middle);
            }
            FNavLocation NavFoot;
            if (!Nav->ProjectPointToNavigation(FootHit.ImpactPoint,NavFoot,FVector(50,50,70))) return Fail(TEXT("foot-nav"),FootHit.ImpactPoint);
            UNavigationPath* Path = Nav->FindPathToLocationSynchronously(World,NavFoot.Location,NavTop.Location);
            // Recast interpolates polygon heights around a change of slope. Use the real
            // collision hits for elevation; require a walkable path up this ramp rather
            // than a long route around to the opposite end of the terrace.
            const double Run = FVector::Dist2D(NavFoot.Location,NavTop.Location);
            if (!Path || !Path->IsValid() || Path->IsPartial() || Path->GetPathLength() > Run*1.3 ||
                FMath::Abs(NavTop.Location.Z-TopHit.ImpactPoint.Z)>35 || FMath::Abs(NavFoot.Location.Z-FootHit.ImpactPoint.Z)>35)
                return Fail(TEXT("ascent-path"),NavTop.Location-NavFoot.Location);
            AscentDirections.Add(Out);
        }
        return AscentDirections.Num()==2 && FVector::DotProduct(AscentDirections[0],AscentDirections[1])<-.98;
    }
}
ARogueliteDungeonVerification::ARogueliteDungeonVerification()
{
    PrimaryActorTick.bCanEverTick = true; PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}
void ARogueliteDungeonVerification::Check(bool Result, const FString& Label)
{
    if (!Result) ++Failures;
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 %s %s"), Result ? TEXT("PASS") : TEXT("FAIL"), *Label);
}
void ARogueliteDungeonVerification::Finish()
{
    if (PC && PC->PlayerInput) PC->PlayerInput->FlushPressedKeys();
    Held.Reset();
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 COMPLETE failures=%d seed=%d mode=%s completed_runs=%d"), Failures, Mode ? Mode->GetRunSeed() : 0,
        bPlay ? TEXT("play") : bFaults ? TEXT("faults") : TEXT("structure"), CompletedRuns);
    Phase = 999; FPlatformMisc::RequestExitWithStatus(false, Failures ? 1 : 0);
}
void ARogueliteDungeonVerification::Key(FKey Code, bool Down)
{
    if (!Down && !Held.Contains(Code)) return;
    if (Down && JourneyInput.bEnabled && JourneyInput.Step == FRogueJourneyInput::EStep::Run)
    {
        // Do not pound an empty magazine or press reload every frame of
        // a dodge. Camp practice and the independent baseline are unchanged.
        if (Code == EKeys::R && Weapons.Active())
        {
            // A cycle can briefly put an empty intermediate weapon in
            // hand. Finish the requested switch before deciding to reload.
            if (Weapons.Requested!=INDEX_NONE && Weapons.Requested!=Player->GetWeaponIndex()) return;
            if (GetWorld()->GetTimeSeconds()<Weapons.NextReload) return;
        }
        if (Code == EKeys::R && (!Player->CanStartReload() ||
            (JourneyInput.bPad && !Player->GetNearbyPrompt().IsEmpty()))) return;
        if (Code == EKeys::LeftMouseButton && (Player->IsDashing() || Player->IsReloading() ||
            Player->Combat.bBurstPrimed || Player->Combat.SkillLockUntil > Player->CombatTime() ||
            Pulses.Contains(EKeys::LeftShift) || (JourneyInput.bGunner && !Player->GetMagazineAmmo()))) return;
    }
    const FKey Physical = JourneyInput.bEnabled ? JourneyKey(Code, false) : Code;
    if (!Physical.IsValid() || (JourneyInput.bEnabled && Physical.IsGamepadKey() != JourneyInput.bPad))
    {
        JourneyInput.bInvalid = true;
        return;
    }
    if (Held.Contains(Code) == Down && (!Down || PC->PlayerInput->IsPressed(Physical))) return;
    if (Down && Code == EKeys::LeftMouseButton) ++AttackKeys;
    if (Down && Code == EKeys::LeftShift) ++DashKeys;
    if (Down && JourneyInput.bEnabled)
    {
        ++JourneyInput.Keys;
        JourneyInput.AimKeys += int32(Code == EKeys::RightMouseButton);
        JourneyInput.ReloadKeys += int32(Code == EKeys::R);
        if (Code == EKeys::R && Weapons.Active()) Weapons.NextReload = GetWorld()->GetTimeSeconds() + .25;
        JourneyInput.Cycles += int32(Code == EKeys::Q);
    }
    PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Physical,
        Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    if (Down) Held.Add(Code); else Held.Remove(Code);
}
void ARogueliteDungeonVerification::Pulse(FKey Code)
{
    Key(Code, true);
    // A rejected reload (for instance X near an interaction on a pad)
    // has no release to dispatch and must not postpone a weapon switch.
    if (Held.Contains(Code)) Pulses.AddUnique(Code);
}
void ARogueliteDungeonVerification::Move(const FVector& Direction)
{
    if (JourneyInput.bEnabled)
    {
        JourneyInput.Motion = Direction.GetSafeNormal2D();
        return;
    }
    if (Direction.IsNearlyZero()) { Key(EKeys::W, false); return; }
    // Camera steering supplies the same camera-relative WASD frame; locomotion remains PlayerInput + CharacterMovement.
    PC->SetControlRotation(FRotator(-25, Direction.Rotation().Yaw, 0)); Key(EKeys::W, true);
}
void ARogueliteDungeonVerification::AimView(const FRotator& Target)
{
    if (JourneyInput.bEnabled) JourneyInput.View = Target;
    else PC->SetControlRotation(Target);
}
bool ARogueliteDungeonVerification::WalkTo(const FVector& DestinationPoint, float Radius, float CornerRadius)
{
    const FVector Here = Player->GetActorLocation();
    if (FVector::Dist2D(Here, DestinationPoint) < Radius) { Move(FVector::ZeroVector); return true; }
    const float Time = GetWorld()->GetTimeSeconds();
    if (Time >= NextPathAt || FVector::Dist2D(DestinationPoint, LastDestination) > 100)
    {
        NextPathAt = Time + .3f; LastDestination = DestinationPoint;
        auto NavPath = UNavigationSystemV1::FindPathToLocationSynchronously(this, Here, DestinationPoint);
        Path = NavPath && NavPath->IsValid() && !NavPath->IsPartial() ? NavPath->PathPoints : TArray<FVector>(); PathIndex = 1;
    }
    while (Path.IsValidIndex(PathIndex))
    {
        // Intermediate corners tolerate steering error; consuming the terminal point must obey
        // the caller's arrival radius, otherwise a precise interaction approach stops too early.
        const float PointRadius = PathIndex == Path.Num() - 1 ? Radius : CornerRadius;
        if (FVector::Dist2D(Here, Path[PathIndex]) >= PointRadius) break;
        ++PathIndex;
    }
    Move(Path.IsValidIndex(PathIndex) ? (Path[PathIndex] - Here).GetSafeNormal2D() : FVector::ZeroVector);
    return false;
}
int32 ARogueliteDungeonVerification::NextRoomToward(int32 Start, int32 Goal) const
{
    const auto& Rooms = Dungeon->GetRooms();
    if (!Rooms.IsValidIndex(Start) || !Rooms.IsValidIndex(Goal)) return INDEX_NONE;
    TArray<int32> Queue{Start}; TMap<int32, int32> Parent; Parent.Add(Start, Start);
    for (int32 I = 0; I < Queue.Num(); ++I)
        for (int32 Neighbor : Rooms[Queue[I]].Neighbors)
            if (!Parent.Contains(Neighbor)) { Parent.Add(Neighbor, Queue[I]); Queue.Add(Neighbor); }
    if (!Parent.Contains(Goal)) return INDEX_NONE;
    int32 Step = Goal;
    while (Step != Start && Parent[Step] != Start) Step = Parent[Step];
    return Step;
}
bool ARogueliteDungeonVerification::VerifyGraph()
{
    const auto& Rooms = Dungeon->GetRooms();
    bool Edges = true, Unique = true, Overlap = false, EnemyBudget = true, Fork = false;
    int32 MainCombats = 0, Bosses = 0, Starts = 0;
    TSet<FIntPoint> Cells; TSet<int32> Ids; TSet<int64> DoorEdges;
    for (const auto& R : Rooms)
    {
        Unique &= !Cells.Contains(R.Grid) && !Ids.Contains(R.Id) && Rooms.IsValidIndex(R.Id); Cells.Add(R.Grid); Ids.Add(R.Id);
        Starts += R.Type == ERogueliteRoomType::Start; Bosses += R.Type == ERogueliteRoomType::Boss;
        MainCombats += R.bMainRoute && R.Type == ERogueliteRoomType::Combat;
        Fork |= R.Neighbors.Num() >= 3;
        if (R.Type == ERogueliteRoomType::Combat)
            EnemyBudget &= R.EnemyCount == R.EnemyTypes.Num() && R.EnemyCount >= 3 && R.EnemyCount <= R.ThreatBudget && R.WaveCount >= 2 && R.WaveCount <= 4;
        for (int32 N : R.Neighbors) Edges &= Rooms.IsValidIndex(N) && N != R.Id && Rooms[N].Neighbors.Contains(R.Id);
        for (const auto& Other : Rooms)
            if (R.Id < Other.Id) Overlap |= FMath::Abs(R.Center.X - Other.Center.X) < R.HalfExtent.X + Other.HalfExtent.X
                && FMath::Abs(R.Center.Y - Other.Center.Y) < R.HalfExtent.Y + Other.HalfExtent.Y;
    }
    Check(Rooms.Num() >= 7 && Rooms.Num() <= 9 && Unique && !Overlap, TEXT("G02 7-9 unique non-overlapping room footprints"));
    bool Reachable = true;
    for (const auto& R : Rooms) Reachable &= NextRoomToward(0, R.Id) != INDEX_NONE;
    Check(Edges && Reachable && Fork && Starts == 1 && Bosses == 1 && MainCombats == 3, TEXT("G02 reciprocal connected graph has a branch, one start/boss and three main combat rooms"));
    Check(EnemyBudget, TEXT("R05 encounter plans have finite, threat-budgeted wave populations"));
    bool DoorsValid = true;
    for (auto Door : Dungeon->GetDoors())
    {
        if (!Door || !Rooms.IsValidIndex(Door->RoomA) || !Rooms.IsValidIndex(Door->RoomB)) { DoorsValid = false; continue; }
        const int64 Edge = (int64(FMath::Min(Door->RoomA, Door->RoomB)) << 32) | uint32(FMath::Max(Door->RoomA, Door->RoomB));
        DoorsValid &= !DoorEdges.Contains(Edge) && Rooms[Door->RoomA].Neighbors.Contains(Door->RoomB)
            && Rooms[Door->RoomA].DoorIds.Contains(Door->Id) && Rooms[Door->RoomB].DoorIds.Contains(Door->Id);
        DoorEdges.Add(Edge);
    }
    int32 EdgeCount = 0; for (const auto& R : Rooms) EdgeCount += R.Neighbors.Num();
    Check(DoorsValid && DoorEdges.Num() * 2 == EdgeCount, TEXT("R02 every actual connection references one shared physical door"));
    TArray<FRogueliteRoom> A, B, Fallback; bool FA = false, FB = false, FF = false;
    const bool ForceFallback = FParse::Param(FCommandLine::Get(), TEXT("fallbackmap"));
    const bool PreviewA = ARogueliteDungeon::PreviewLayout(Mode->GetRunSeed(), A, FA, ForceFallback);
    const bool PreviewB = ARogueliteDungeon::PreviewLayout(Mode->GetRunSeed(), B, FB, ForceFallback);
    Check(PreviewA && PreviewB && FA == FB && Canonical(A) == Canonical(B) && Canonical(A) == Canonical(Rooms), TEXT("G01 independent repeated generation reproduces actual graph, templates and encounters"));
    Check(ARogueliteDungeon::PreviewLayout(Mode->GetRunSeed(), Fallback, FF, true) && FF && HasReturningTrail(Fallback), TEXT("G02 forced fallback includes an optional trail back to the main road"));
    bool SeedSetValid = true;
    TSet<FString> Layouts;
    for (int32 Seed = 1; Seed <= 100; ++Seed)
    {
        TArray<FRogueliteRoom> First, Repeat;
        bool FirstFallback = false, RepeatFallback = false;
        const bool FirstOK = ARogueliteDungeon::PreviewLayout(Seed, First, FirstFallback);
        const bool RepeatOK = ARogueliteDungeon::PreviewLayout(Seed, Repeat, RepeatFallback);
        SeedSetValid &= FirstOK && RepeatOK && FirstFallback == RepeatFallback && HasReturningTrail(First) && Canonical(First) == Canonical(Repeat);
        FString Footprint;
        for (const auto& R : First) Footprint += FString::Printf(TEXT("%d,%d;"), R.Grid.X, R.Grid.Y);
        Layouts.Add(Footprint);
    }
    Check(SeedSetValid && Layouts.Num() > 10, FString::Printf(TEXT("V7 seeds=100 repeated layouts, returning trail, independent footprints=%d"), Layouts.Num()));
    TArray<AActor*> Terraces, Ramps;
    UGameplayStatics::GetAllActorsWithTag(this,TEXT("RuinTerrace"),Terraces);
    UGameplayStatics::GetAllActorsWithTag(this,TEXT("RuinRamp"),Ramps);
    int32 Accessible = 0;
    for (AActor* Terrace : Terraces) Accessible += TerraceHasTwoRamps(GetWorld(),Terrace,Ramps);
    Check(Accessible == Rooms.Num() && Accessible == Terraces.Num(), FString::Printf(TEXT("V7 forest terraces physical foot/mid/top=0/36/72cm reachable from both ramps %d/%d"),Accessible,Rooms.Num()));
    UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 GENERATION seed=%d rooms=%d fallback=%d signature=%08x"), Mode->GetRunSeed(), Rooms.Num(), Dungeon->HasUsedFallback(), FCrc::StrCrc32(*Canonical(Rooms)));
    return Reachable && Edges && Unique && !Overlap && DoorsValid;
}
void ARogueliteDungeonVerification::ObserveRooms()
{
    for (const auto& R : Dungeon->GetRooms())
    {
        if (R.bDiscovered) Entered.Add(R.Id);
        if (R.State == ERogueliteRoomState::Cleared && R.Type == ERogueliteRoomType::Combat && !Cleared.Contains(R.Id))
        {
            Cleared.Add(R.Id); RoomRewards.Add(R.Id, R.RewardCount);
            Check(R.bDeploymentComplete && R.PendingEnemies == 0 && Dungeon->GetAliveEnemyCount(R.Id) == 0 && R.RewardCount == 1,
                FString::Printf(TEXT("R03 real combat room %d cleared with completed finite deployment and one reward"), R.Id));
            int32 Choices = 0; for (int32 N : R.Neighbors) if (!Dungeon->GetRooms()[N].bDiscovered) ++Choices;
            if (Choices >= 2) { ++Branches; UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 ROUTE_CHOICE room=%d unexplored_exits=%d"), R.Id, Choices); }
        }
    }
}
int32 ARogueliteDungeonVerification::ChooseDestination() const
{
    const auto& Rooms = Dungeon->GetRooms();
    const int32 Current = Dungeon->GetCurrentRoomId();
    // Explore optional rooms before the boss so the test proves choice/backtracking and a real purchase.
    int32 Best = INDEX_NONE; float BestDistance = MAX_flt;
    for (const auto& R : Rooms)
    {
        if (R.Type == ERogueliteRoomType::Boss || R.Type == ERogueliteRoomType::Start || R.bDiscovered) continue;
        const float Distance = FVector::Dist2D(Player->GetActorLocation(), R.Center);
        if (Distance < BestDistance) { BestDistance = Distance; Best = R.Id; }
    }
    if (Best != INDEX_NONE) return Best;
    if (!Bought) for (const auto& R : Rooms) if (R.Type == ERogueliteRoomType::Shop && Current != R.Id) return R.Id;
    for (const auto& R : Rooms) if (R.Type == ERogueliteRoomType::Boss && Dungeon->IsBossUnlocked()) return R.Id;
    return INDEX_NONE;
}
bool ARogueliteDungeonVerification::TryAbilityInput(ARogueliteEnemy& Target, float Distance)
{
    using EPress = FRogueAbilityInputProbe::EPress;
    auto& Probe = AbilityInput;
    const auto& State = Player->Combat;
    const float Time = Player->CombatTime();
    if (State.bSkillMoving || State.bBurstPrimed) return true;
    if (Probe.Pending != EPress::None || Time < Probe.TryAfter || Player->IsDashing() ||
        Player->IsSwordSwinging() || Player->IsReloading() || State.SkillLockUntil > Time ||
        Player->GetBurstRemaining() > 0 || !Mode->CanPlayerAttack() || !PC->IsGameplayInputAllowed() ||
        !Target.CanTakeCombatHit() || Target.IsTrainingDummy() || Target.IsDevice() ||
        Target.IsPlayerThreatened(Player->GetActorLocation())) return false;

    const bool Gunner = Player->GetRole() == ERogueliteRole::Gunner;
    const FVector Here = Player->GetActorLocation();
    const FVector ToTarget = Target.GetActorLocation() - Here;
    if (Distance > (Gunner ? 1100.f : 460.f) || !PC->LineOfSightTo(&Target)) return false;
    EPress Press = EPress::None;
    if (Player->IsBurstUnlocked() && Player->GetBurstCharge() >= Player->GetBurstCost())
        Press = EPress::Burst;
    else if (Player->GetSkillCooldownRemaining() <= 0)
    {
        if (Gunner)
        {
            // Rotate the ordinary camera and let it settle. The cast uses the
            // game's own reticle ray and swept projectile against world cover.
            if (Player->IsMuzzleBlocked() || Distance < 270.f) return false;
            AimView(Player->ViewRotationTo(Target.GetActorLocation()));
            Move(FVector::ZeroVector);
            FVector Eye, Direction;
            Player->GetAimRay(Eye, Direction);
            if (Probe.AimingSince < 0) Probe.AimingSince = Time;
            if (FVector::DotProduct(Direction, (Target.GetActorLocation() - Eye).GetSafeNormal()) < .999f)
            {
                if (Time - Probe.AimingSince < (JourneyInput.bEnabled ? 1.f : .22f)) return true;
                if (JourneyInput.bEnabled)
                {
                    Probe.AimingSince = -1;
                    Probe.TryAfter = Time + .55f;
                    return false;
                }
            }
        }
        else
        {
            // The sword skill advances two metres, then strikes in a forward
            // cone. Use the real approach, without changing pawn orientation.
            if (Distance < 185.f || Distance > 370.f || FMath::Abs(ToTarget.Z) > 125.f ||
                FVector::DotProduct(Player->GetActorForwardVector(), ToTarget.GetSafeNormal2D()) < .89f) return false;
        }
        Press = EPress::Skill;
    }
    else if (!Probe.CooldownChecks && Probe.SkillCasts > 0 && Player->GetSkillCooldownRemaining() > 1.f)
        Press = EPress::Cooldown;
    if (Press == EPress::None) return false;
    Probe.AimingSince = -1;
    Probe.PressAt = Time;
    Probe.PriorSkill = State.SkillStarted;
    Probe.PriorReady = State.SkillReadyAt;
    Probe.ExpectedCooldown = Player->GetSkillCooldownDuration() - (State.bRotorReady ? 2.f : 0.f);
    Probe.BeforeCharge = Player->GetBurstCharge();
    Probe.Cost = Player->GetBurstCost();
    Probe.Pending = Press;
    Probe.TryAfter = Time + .36f;
    if (Press == EPress::Skill) Probe.SkillBaseline = State.SkillDamage;
    Key(EKeys::LeftMouseButton, false);
    Move(FVector::ZeroVector);
    if (Press == EPress::Burst) { ++Probe.BurstKeys; Pulse(EKeys::V); }
    else { ++Probe.SkillKeys; Pulse(EKeys::C); }
    return true;
}

void ARogueliteDungeonVerification::Combat()
{
    ARogueliteEnemy* Target = nullptr; float Distance = MAX_flt;
    for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
        if (It->IsAlive() && Dungeon->IsEnemyActiveForPlayer(*It))
        {
            const float D = FVector::Dist2D(It->GetActorLocation(), Player->GetActorLocation());
            if (D < Distance) { Distance = D; Target = *It; }
        }
    if (!Target)
    {
        if (Weapons.Active())
        {
            ReleaseWeaponSight();
            if (JourneyInput.bGunner && Player->GetPrecisionReadySeconds()>0.f && !Player->IsBurstActive() &&
                (!JourneyInput.bPad || Player->GetNearbyPrompt().IsEmpty())) Pulse(EKeys::R);
        }
        if (WantedRoute) Key(EKeys::RightMouseButton, false);
        Key(EKeys::LeftMouseButton, false);
        Move(FVector::ZeroVector);
        return;
    }
    bSawBoss |= Target->IsGuard();
    const bool DefensiveInput = JourneyInput.bEnabled || FParse::Param(FCommandLine::Get(), TEXT("v8defense"));
    const FVector Toward = (Target->GetActorLocation() - Player->GetActorLocation()).GetSafeNormal2D();
    const bool Gunner = Player->GetRole() == ERogueliteRole::Gunner;
    const bool CloseShooter = DefensiveInput && !Gunner && Target->IsRanged() && !Target->IsGuard() &&
        !Target->IsAirborneFoe() && Dungeon->GetAliveEnemyCount(Dungeon->GetActiveRoomId()) == 1;
    const bool bAvoiding = DefensiveInput && DriveDefense(*Target, Distance, CloseShooter);
    const float ContactTime = GetWorld()->GetTimeSeconds();
    if (DefensiveInput && ContactTime >= NextContactLog && (Target->IsRecovering() ||
        Target->GetEnemyType() == ERogueliteEnemyType::ForgeCharger || FPlatformTime::Seconds() - LastInputAdvanceAt >= 8.))
    {
        NextContactLog = ContactTime + 2.f;
        const auto& Stats = Player->Combat.Weapons[Player->GetWeaponIndex()];
        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_CONTACT floor=%d room=%d type=%d hp=%.1f distance=%.1f facing=%.2f closing=%.1f visible=%d aimed=%d threatened=%d recovery=%d retreat=%d recovering_shield=%d lmb=%d dash_keys=%d dashes=%d accepted=%d landed=%d family_damage=%.1f"),
            InputFloor, Destination, int32(Target->GetEnemyType()), Target->GetHealth(), Distance,
            FVector::DotProduct(Player->GetActorForwardVector(), Toward), FVector::DotProduct(Player->GetVelocity(), Toward),
            PC->LineOfSightTo(Target), Player->GetCombatTarget() == Target, Target->IsPlayerThreatened(Player->GetActorLocation()),
            Target->IsRecovering(), bAvoiding, bRecoveringShield, AttackKeys, DashKeys, Player->GetCompletedDashCount(),
            Stats.Attempts, Stats.Landed, Stats.Damage);
    }
    if (JourneyInput.Precision.Required() && TryPrecisionInput(*Target, Distance, bAvoiding)) return;
    if (bAvoiding)
    {
        if (Weapons.Active()) ReleaseWeaponSight();
        return;
    }
    if (JourneyInput.Weapons.Required() && TryWeaponInput()) return;
    if (AbilityInput.bEnabled && TryAbilityInput(*Target, Distance))
    {
        if (Weapons.Active())
        {
            ReleaseWeaponSight();
            Key(EKeys::LeftMouseButton,false);
        }
        return;
    }
    if (Weapons.Active() && DriveWeaponTactics(*Target,Distance)) return;
    if (Gunner)
    {
        const float Time = GetWorld()->GetTimeSeconds();
        const FVector Here = Player->GetActorLocation(), EnemyAt = Target->GetActorLocation();
        const auto& Room = Dungeon->GetRooms()[Dungeon->GetActiveRoomId()];
        auto InRoom = [&](const FVector& At)
        {
            return FMath::Abs(At.X - Room.Center.X) < Room.HalfExtent.X - 180
                && FMath::Abs(At.Y - Room.Center.Y) < Room.HalfExtent.Y - 180;
        };
        auto InWarning = [&](const FVector& At)
        {
            if (DefensiveInput && Target->IsGuard() && PC->LineOfSightTo(Target))
                return Target->IsVisibleHazardAt(At);
            if (!Target->IsTelegraphing()) return false;
            const FVector Delta = At - EnemyAt;
            if (Target->IsGuard() && Target->IsCleaveTelegraph())
                return Delta.Size2D() < 700 && FVector::DotProduct(Delta.GetSafeNormal2D(), Target->GetAttackDirection()) > .35f;
            return Delta.Size2D() < (Target->IsGuard() ? 420 : Target->GetEnemyType() == ERogueliteEnemyType::Runner ? 370 : 210);
        };
        auto HasShot = [&](const FVector& From)
        {
            FHitResult Hit; FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonBotGunSight), true, Player);
            if (GetWorld()->LineTraceSingleByChannel(Hit, From, EnemyAt + FVector(0, 0, 35), ECC_Visibility, Query) && Hit.GetActor() == Target) return true;
            return DefensiveInput && GetWorld()->LineTraceSingleByChannel(Hit, From, EnemyAt, ECC_Visibility, Query) && Hit.GetActor() == Target;
        };
        USceneComponent* Muzzle = nullptr;
        TArray<USceneComponent*> Components; Player->GetComponents(Components);
        for (auto* Component : Components) if (Component->GetFName() == TEXT("Muzzle")) { Muzzle = Component; break; }
        FHitResult Clearance; FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonBotGunClearance), true, Player);
        const bool ClearMuzzle = Muzzle && !GetWorld()->LineTraceSingleByChannel(Clearance, Here + FVector(0, 0, 25), Muzzle->GetComponentLocation(), ECC_Visibility, Query)
            && HasShot(Muzzle->GetComponentLocation());
        const bool BodyRange = FParse::Param(FCommandLine::Get(),TEXT("v6bodyrange")) && Player->GetRoute() == ERogueRoute::Precision;
        const bool ClearAim = ClearMuzzle && (BodyRange || Player->GetCombatTarget() == Target) &&
            (!Weapons.Active() || !Player->IsManualAiming());
        const bool SafeStation = InRoom(Here) && !InWarning(Here) && Distance >= (BodyRange ? 780 : 440) && Distance <= (BodyRange ? 1600 : 710) && ClearAim;
        if (SafeStation) { Move(FVector::ZeroVector); NextGunnerPlan = 0; }
        else
        {
            if (Time >= NextGunnerPlan)
            {
                NextGunnerPlan = Time + .45f;
                auto Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
                float BestScore = MAX_flt; FVector Best = Room.Center;
                // These are desired standing positions, not teleports. Every selected point must
                // project to the room's navmesh and have a complete real route from the player.
                for (int32 Ring = 0; Ring < 2; ++Ring)
                    for (int32 Index = 0; Index < 16; ++Index)
                    {
                        const float Angle = Index * PI / 8;
                        FVector Candidate = EnemyAt + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0) * (BodyRange ? (Ring ? 1450 : 1200) : (Ring ? 635 : 515));
                        if (DefensiveInput) Candidate.Z = Room.Center.Z + 65;
                        FNavLocation Ground;
                        if (!Nav || !InRoom(Candidate) || !Nav->ProjectPointToNavigation(Candidate, Ground, FVector(80, 80, 200)) || !InRoom(Ground.Location)) continue;
                        const FVector At = Ground.Location + FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
                        if (InWarning(At) || !HasShot(At + FVector(0, 0, 25)) || (!ClearAim && FVector::Dist2D(Here,At) < 90)) continue;
                        auto Route = UNavigationSystemV1::FindPathToLocationSynchronously(this, Here, Ground.Location);
                        if (!Route || !Route->IsValid() || Route->IsPartial()) continue;
                        float Length = 0, Closest = MAX_flt;
                        for (int32 Point = 1; Point < Route->PathPoints.Num(); ++Point)
                        {
                            const FVector A = Route->PathPoints[Point - 1], B = Route->PathPoints[Point], Segment = B - A;
                            Length += Segment.Size2D();
                            const float Alpha = FMath::Clamp(float(FVector::DotProduct(EnemyAt - A, Segment) / FMath::Max(Segment.SizeSquared(), 1.0)), 0.0f, 1.0f);
                            Closest = FMath::Min(Closest, float(FVector::Dist2D(EnemyAt, A + Segment * Alpha)));
                        }
                        const float Score = Length + FMath::Max(0.0f, 350 - Closest) * 4
                            + FVector::Dist2D(At, GunnerPosition) * .08f;
                        if (Score < BestScore) { BestScore = Score; Best = At; }
                    }
                const bool HasFiringStation = BestScore < MAX_flt;
                const bool HasApproach = DefensiveInput && !HasFiringStation && FindWalkableApproach(*Target, Best);
                GunnerPosition = Best; NextPathAt = 0;
                const double RealNow = FPlatformTime::Seconds();
                if (RealNow > NextGunnerLog)
                {
                    NextGunnerLog = RealNow + 2;
                    UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 GUNNER_ROUTE enemy_hp=%.1f distance=%.1f clear_shot=%d danger=%d route_found=%d goal=%s"),
                        Target->GetHealth(), Distance, ClearAim, InWarning(Here), BestScore < MAX_flt, *GunnerPosition.ToString());
                    if (DefensiveInput && !HasFiringStation)
                        UE_LOG(LogTemp, Display, TEXT("ROOMINPUT_APPROACH type=%d airborne=%d visible=%d foe=%s floor_goal=%s reachable=%d"),
                            int32(Target->GetEnemyType()), Target->IsAirborneFoe(), PC->LineOfSightTo(Target),
                            *EnemyAt.ToCompactString(), *Best.ToCompactString(), HasApproach);
                }
            }
            WalkTo(GunnerPosition, 55);
            const bool Moving = JourneyInput.bEnabled ? !JourneyInput.Motion.IsNearlyZero() : Held.Contains(EKeys::W);
            if (InWarning(Here) && Moving && Player->GetStamina() >= 50 && !Player->IsDashing()) Pulse(EKeys::LeftShift);
        }
        // Camera-only visibility cannot authorize a shot through cover. Both real muzzle segments
        // must be clear, and automatic assistance must actually own this target before pressing LMB.
        bool BodyShotClear=true;
        if (WantedRoute && Player->GetRoute() == ERogueRoute::Precision)
        {
            const bool Aim = SafeStation && ClearMuzzle;
            Key(EKeys::RightMouseButton, Aim);
            if (Aim) AimView(Player->ViewRotationTo(BodyRange ?
                Target->GetActorLocation() - FVector(0,0,16) : Target->GetHeadAimPoint()));
            if (BodyRange)
            {
                // Retreat using the movement camera. ADS while stationary, using the actual
                // camera and muzzle traces to count only clear torso shots in this control.
                BodyShotClear = !Aim && !Player->IsManualAiming() && Player->GetCombatTarget()==Target && Distance<=780;
                if (Aim && Player->IsManualAiming() && Muzzle)
                {
                    const FVector Start=Muzzle->GetComponentLocation();
                    const FVector End=Start+(Player->GetManualAimPoint()-Start).GetSafeNormal()*2250;
                    FHitResult Shot; FVector HeadPoint;
                    BodyShotClear=GetWorld()->LineTraceSingleByChannel(Shot,Start,End,ECC_Visibility,Query) && Shot.GetActor()==Target && !Target->TraceHeadZone(Start,End,HeadPoint);
                }
            }
            if (Player->GetMagazineAmmo() <= Player->GetMagazineCapacity() - 3 && Aim && !Player->IsReloading())
                Pulse(EKeys::R);
        }
        if (Weapons.Active() && Player->GetWeaponIndex()==4)
        {
            // The game, not a per-frame tap loop, supplies the SMG cadence.
            Key(EKeys::LeftMouseButton, ClearAim && Distance <= 700.f && !Player->IsManualAiming() &&
                !Player->IsReloading() && !Player->IsDashing() && Player->Combat.SwitchReadyAt<=Time);
            return;
        }
        if (ClearAim && BodyShotClear && Distance <= (BodyRange ? 1900 : 1100) && Time >= NextAttackAt && Player->GetAttackCooldownRemaining() <= .001f)
        {
            if (BodyRange) UE_LOG(LogTemp,Display,TEXT("BODY_RANGE_SHOT target_cm=%.1f"),Distance);
            Pulse(EKeys::LeftMouseButton); NextAttackAt = Time + .08f;
        }
        return;
    }
    const float Range = Player->GetSwordRange();
    const float Ideal = FMath::Max(85.f, Range * .76f);
    const float Time = GetWorld()->GetTimeSeconds();
    const bool Blocked = !Player->GetCombatTarget() || !PC->LineOfSightTo(Target);
    const bool CounterCharge = DefensiveInput && Target->GetEnemyType() == ERogueliteEnemyType::ForgeCharger &&
        Target->IsRecovering();
    const bool CloseOnTarget = Distance > (CounterCharge ? Ideal + 8.f : Range - 6.f) || Blocked;
    FVector Steering = FVector::ZeroVector;
    if (!DefensiveInput && Target->IsTelegraphing())
    {
        if (Target->IsGuard() && Target->IsCleaveTelegraph())
        {
            const FVector Side(-Target->GetAttackDirection().Y, Target->GetAttackDirection().X, 0);
            Steering = Side * (FVector::DotProduct(Player->GetActorLocation() - Target->GetActorLocation(), Side) >= 0 ? 1 : -1);
        }
        else if (Distance < (Target->IsGuard() ? 410 : Target->GetEnemyType() == ERogueliteEnemyType::Runner ? 340 : 190)) Steering = -Toward;
        if (!Steering.IsNearlyZero() && Player->GetStamina() >= 50 && !Player->IsDashing()) Pulse(EKeys::LeftShift);
    }
    if (!Steering.IsNearlyZero()) Move(Steering);
    else if (CloseOnTarget)
    {
        // The target stands on the navigation surface. Follow the actual route
        // through cover instead of indefinitely walking into the obstacle face.
        if (DefensiveInput && (Target->IsAirborneFoe() || Blocked || CloseShooter))
        {
            if (Time >= NextMeleeApproach || MeleeApproachTarget.Get() != Target)
            {
                NextMeleeApproach = Time + .6;
                MeleeApproachTarget = Target;
                MeleeApproach = Target->GetActorLocation();
                FindWalkableApproach(*Target, MeleeApproach);
            }
            WalkTo(MeleeApproach, CloseShooter ? 28.f : 45.f, CloseShooter ? 25.f : 65.f);
            // Dash into the recovery window along a real path segment. Wait for
            // movement input to turn the pawn before pressing the physical key.
            if (CloseShooter && !bRecoveringShield && !Target->IsTelegraphing() && Distance > Range + 40 &&
                Distance < 510 && Path.IsValidIndex(PathIndex) && Player->GetStamina() >= 50 && !Player->IsDashing())
            {
                const FVector Segment = Path[PathIndex] - Player->GetActorLocation();
                const FVector Input = Player->GetLastMovementInputVector().GetSafeNormal2D();
                if (Segment.Size2D() > 130 && FVector::DotProduct(Input, Segment.GetSafeNormal2D()) > .88 &&
                    FVector::DotProduct(Input, Toward) > .6)
                    Pulse(EKeys::LeftShift);
            }
        }
        else WalkTo(Target->GetActorLocation(), Blocked ? 60.f : Ideal);
    }
    else Move(FVector::ZeroVector);
    if (Player->GetWeaponIndex() == 1)
    {
        Key(EKeys::LeftMouseButton, !Blocked && Distance <= Range + 12 && !Player->IsDashing());
        return;
    }
    if (Distance <= Range - 4 && Time >= NextAttackAt && !Player->IsSwordSwinging() && Player->GetAttackCooldownRemaining() <= .001f)
    {
        Pulse(EKeys::LeftMouseButton); NextAttackAt = Time + .08f;
    }
}
void ARogueliteDungeonVerification::PlayTick(double Now)
{
    if (AuditMain)
    {
        if (Phase == 0)
        {
            Check(PC->GetMenuScreen() == ERogueliteMenuScreen::Main && !Mode->IsRunStarted() && Player->GetGold() == 0 && Player->GetLevel() == 1,
                TEXT("G04 returned main menu cancels previous run and rewards"));
            PC->StartGame(ERogueliteRole::Swordfighter); Phase = 97; Deadline = Now + 1; return;
        }
        if (Phase == 97 && Now >= Deadline)
        {
            bool Fresh = Dungeon->GetActiveRoomId() == INDEX_NONE && Player->GetAcceptedAttackCount() == 0;
            for (const auto& R : Dungeon->GetRooms()) Fresh &= R.RewardCount == 0 && R.Enemies.Num() == 0;
            Check(Fresh, TEXT("G04 post-menu new run has no old room rewards, enemies or attack input")); Finish();
        }
        return;
    }
    if (Phase == 0)
    {
        FString RoleArgument; FParse::Value(FCommandLine::Get(), TEXT("role="), RoleArgument);
        const auto Desired = RoleArgument.Equals(TEXT("gunner"), ESearchCase::IgnoreCase) ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter;
        if (!Mode->IsRunStarted()) PC->StartGame(Desired);
        else if (Player->GetRole() != Desired) { Check(false, TEXT("requested role must be selected at StartGame, never swapped during play")); Finish(); return; }
        Check(Player->GetGold() == 0 && Player->GetLevel() == 1 && Mode->GetKillCount() == 0, TEXT("G04 real run starts with clean progression"));
        Phase = 1; return;
    }
    if (Player->HasPendingUpgrade())
    {
        Move(FVector::ZeroVector);
        if (Now < Deadline) return;
        int32 Choice = 0, Score = -1;
        for (int32 I = 0; I < 3; ++I)
        {
            const int32 Kind = Player->GetUpgradeKind(I);
            const int32 Value = Kind == 2 ? 6 : Kind == 0 ? 5 : Kind == 1 ? 4 : 1;
            if (Value > Score) { Score = Value; Choice = I; }
        }
        Pulse(Choice == 0 ? EKeys::One : Choice == 1 ? EKeys::Two : EKeys::Three); ++UpgradeCount; Deadline = Now + .3; return;
    }
    if (Mode->IsRunOver())
    {
        Move(FVector::ZeroVector);
        if (Phase != 95) { Phase = 95; Deadline = Now + .8; return; }
        if (Now < Deadline) return;
        Check(Mode->DidWin() && !Player->IsDead(), TEXT("G03 real movement and manual clicks defeat boss and show victory"));
        Check(Cleared.Num() >= 3 && Branches >= 1 && Entered.Num() >= 6, TEXT("G03 complete multiple rooms, choose a branch and physically explore"));
        Check(UpgradeCount >= 2 && Bought >= 1 && bSawBoss, TEXT("G03 real rewards fund upgrades and purchase before boss completion"));
        if (!Mode->DidWin()) { Finish(); return; }
        ++CompletedRuns; int32 Repeat = 1; FParse::Value(FCommandLine::Get(), TEXT("repeat="), Repeat);
        if (CompletedRuns < Repeat) { Pulse(EKeys::R); Phase = 998; return; }
        AuditMain = true; PC->ShowMainMenu(); Phase = 998; return;
    }
    ObserveRooms();
    if (Dungeon->GetActiveRoomId() != INDEX_NONE) { Combat(); return; }
    const auto& Rooms = Dungeon->GetRooms(); const int32 Current = Dungeon->GetCurrentRoomId();
    if (!Rooms.IsValidIndex(Current)) { Move(FVector::ZeroVector); return; }
    if (Phase == 3)
    {
        if (!Chest.IsValid() || !Chest->CanInteract())
        {
            Check(!Chest.IsValid() || Player->GetGold() < GoldBefore, TEXT("G03 E buys a real chest and spends earned currency"));
            ++Bought; Phase = 1; Chest.Reset(); Destination = INDEX_NONE; return;
        }
        if (Now > Deadline) { Check(false, TEXT("G03 purchase input timed out")); Phase = 1; Chest.Reset(); Destination = INDEX_NONE; }
        return;
    }
    if (Rooms[Current].Type == ERogueliteRoomType::Shop || Rooms[Current].Type == ERogueliteRoomType::Reward)
    {
        if (!Chest.IsValid())
            for (TActorIterator<ARogueliteChest> It(GetWorld()); It; ++It)
                if (It->CanInteract() && Player->GetGold() >= It->GetPrice() && FVector::Dist2D(It->GetActorLocation(), Rooms[Current].Center) < Rooms[Current].HalfExtent.X)
                    { Chest = *It; break; }
        if (Chest.IsValid())
        {
            const FVector ToChest = Chest->GetActorLocation() - Player->GetActorLocation();
            // The chest collider excludes its center from navigation. Interact inside the production
            // 275 cm reach instead of demanding a path endpoint tightly against that collider.
            if (ToChest.Size2D() <= 240 && FMath::Abs(ToChest.Z) < 150 && Chest->CanInteract())
            {
                Move(FVector::ZeroVector); GoldBefore = Player->GetGold(); Pulse(EKeys::E); Phase = 3; Deadline = Now + .8;
            }
            else
            {
                const FVector Offset = (-ToChest).GetSafeNormal2D() * 210;
                WalkTo(Chest->GetActorLocation() + Offset, 25);
            }
            return;
        }
    }
    if (Destination == INDEX_NONE || Current == Destination) Destination = ChooseDestination();
    if (Destination == INDEX_NONE) { Check(false, TEXT("G03 no valid route to unfinished content/boss")); Finish(); return; }
    const int32 Next = NextRoomToward(Current, Destination);
    if (Rooms.IsValidIndex(Next)) WalkTo(Rooms[Next].Center + FVector(0, 0, 90));
}

void ARogueliteDungeonVerification::FaultTick(double Now)
{
    const auto& Rooms = Dungeon->GetRooms();
    auto Relocate = [&](const FVector& Point)
    {
        Move(FVector::ZeroVector); Player->GetCharacterMovement()->StopMovementImmediately();
        Player->SetActorLocation(Point + FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15f), false, nullptr, ETeleportType::TeleportPhysics);
        Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    };
    auto Entry = [&](int32 Id)
    {
        FaultRoom = Id; const auto& Room = Rooms[Id];
        ObservedDoor = Dungeon->GetDoors()[Room.DoorIds[0]];
        const FVector In = (Room.Center - ObservedDoor->Ground).GetSafeNormal2D();
        FaultOutside = ObservedDoor->Ground - In * 180;
        FaultInside = Room.Center;
        Relocate(FaultOutside); Deadline = Now + 6;
    };
    auto IsInsideRoom = [&](const ARogueliteEnemy& Enemy, const FRogueliteRoom& Room)
    {
        const FVector D = Enemy.GetActorLocation() - Room.Center;
        return FMath::Abs(D.X) < Room.HalfExtent.X && FMath::Abs(D.Y) < Room.HalfExtent.Y && D.Z > 20 && D.Z < 450;
    };
    if (Player->HasPendingUpgrade() && Phase != 2 && Phase != 18 && Phase != 19) { Player->ChooseUpgrade(0); return; }
    if (Phase == 0)
    {
        if (!Mode->IsRunStarted()) PC->StartGame(ERogueliteRole::Swordfighter);
        // Give the fixture an observable, non-default state before pressing the old class shortcut.
        Player->ReceiveEnemyHit(Player->GetShield() + 1); Player->AddGold(3);
        FaultPlayerHealth = Player->GetHealth(); GoldBefore = Player->GetGold();
        Pulse(EKeys::Two); Phase = 100; Deadline = Now + .25; return;
    }
    if (Phase == 100 && Now >= Deadline)
    {
        Check(Player->GetRole() == ERogueliteRole::Swordfighter && Player->GetHealth() == FaultPlayerHealth
            && FaultPlayerHealth < Player->GetMaxHealth() && Player->GetGold() == GoldBefore && Mode->GetKillCount() == 0,
            TEXT("A09/G04 real Two key during an active zero-kill run cannot change class or reset damaged health/rewards"));
        Check(Dungeon->DebugFailNextDeployment(), TEXT("R07 explicit diagnostic deployment-failure fixture armed"));
        Entry(1); Phase = 1; return;
    }
    if (Phase == 1 || Phase == 4)
    {
        Move((FaultInside - Player->GetActorLocation()).GetSafeNormal2D());
        if (Phase == 4 && FaultEntry == 1 && Frame % 12 == 0) Pulse(EKeys::SpaceBar);
        if (Phase == 4 && FaultEntry == 2 && Frame % 12 == 0 && Player->GetStamina() >= 50 && !Player->IsDashing()) Pulse(EKeys::LeftShift);
        const auto& Room = Rooms[FaultRoom];
        if (Room.State == ERogueliteRoomState::Sealing)
        {
            Move(FVector::ZeroVector);
            if (Phase == 1 && ObservedDoor->GetClosure() > .05f && ObservedDoor->GetClosure() < .95f)
            {
                DoorClosure = ObservedDoor->GetClosure(); PC->ShowPauseMenu(); Phase = 2; Deadline = Now + .35;
            }
            else if (Phase == 4) { Phase = 5; Deadline = Now + 8; }
        }
        if (Now > Deadline) { Check(false, TEXT("R01 crossing fixture never triggered room admission")); Finish(); }
        return;
    }
    if (Phase == 2 && Now >= Deadline)
    {
        Check(PC->IsPaused() && ObservedDoor.IsValid() && FMath::IsNearlyEqual(DoorClosure, ObservedDoor->GetClosure(), .0001f)
            && Rooms[FaultRoom].State == ERogueliteRoomState::Sealing, TEXT("R06 pause freezes actual raising door and room deployment"));
        PC->ResumeGame(); Phase = 3; Deadline = Now + 8; return;
    }
    if (Phase == 3)
    {
        const auto& Room = Rooms[FaultRoom];
        if (Room.State == ERogueliteRoomState::Unvisited && !Room.FailureReason.IsEmpty())
        {
            bool Open = true; for (int32 Id : Room.DoorIds) Open &= Dungeon->GetDoors()[Id]->IsOpen();
            Check(Open && Room.RewardCount == 0 && !Room.bDeploymentComplete && Dungeon->GetAliveEnemyCount(Room.Id) == 0 && !Dungeon->IsBossUnlocked(),
                TEXT("R07 failed deployment reopens route, records reason and grants neither clear credit nor rewards"));
            Entry(FaultRoom); Phase = 31; Deadline = Now + .25;
        }
        else if (Now > Deadline) { Check(false, TEXT("R07 deployment failure failed to recover")); Finish(); }
        return;
    }
    if (Phase == 31 && Now >= Deadline) { Phase = 4; Deadline = Now + 6; return; }
    if (Phase == 5)
    {
        const auto& Room = Rooms[FaultRoom];
        if (Room.State == ERogueliteRoomState::Combat)
        {
            bool Closed = true; for (int32 Id : Room.DoorIds) Closed &= Dungeon->GetDoors()[Id]->IsSealed();
            const int32 InitialGroup = FMath::Min(Room.EnemyCount, Dungeon->LivingEnemyLimit(Room));
            Check(Closed && InitialGroup > 0 && Room.PendingEnemies == Room.EnemyCount - InitialGroup &&
                Room.bDeploymentComplete == (Room.PendingEnemies == 0) && Dungeon->GetAliveEnemyCount(FaultRoom) == InitialGroup,
                FString::Printf(TEXT("R01 mode=%d actual entry seals every exit before finite enemy deployment"), FaultEntry));
            for (auto Enemy : Room.Enemies) if (Enemy.IsValid()) { Enemy->SetActorTickEnabled(false); Enemy->GetCharacterMovement()->DisableMovement(); }
            FaultDoorIndex = 0; Phase = 6;
        }
        else if (Now > Deadline) { Check(false, TEXT("R01 admitted room failed to deploy after valid retry")); Finish(); }
        return;
    }
    if (Phase == 6)
    {
        const auto& Room = Rooms[FaultRoom];
        if (FaultDoorIndex >= Room.DoorIds.Num() + 4)
        {
            Relocate(Room.Center);
            Corpse = Room.Enemies[0];
            Corpse->SetActorLocation(Room.Center + FVector(3000, 0, 70), false, nullptr, ETeleportType::TeleportPhysics);
            Phase = 9; Deadline = Now + .8; return;
        }
        if (FaultDoorIndex >= Room.DoorIds.Num())
        {
            const int32 Corner = FaultDoorIndex - Room.DoorIds.Num();
            const FVector Out((Corner & 1) ? 1 : -1, (Corner & 2) ? 1 : -1, 0);
            ObservedDoor.Reset(); Relocate(Room.Center + FVector(Out.X * (Room.HalfExtent.X - 180), Out.Y * (Room.HalfExtent.Y - 180), 0));
            Move(Out.GetSafeNormal()); Pulse(EKeys::SpaceBar); Pulse(EKeys::LeftShift);
            Phase = 7; Deadline = Now + .7; return;
        }
        ObservedDoor = Dungeon->GetDoors()[Room.DoorIds[FaultDoorIndex]];
        const FVector In = (Room.Center - ObservedDoor->Ground).GetSafeNormal2D();
        Relocate(ObservedDoor->Ground + In * 150); Move(-In); Pulse(EKeys::SpaceBar); Pulse(EKeys::LeftShift);
        FHitResult Hit; FCollisionQueryParams Query(SCENE_QUERY_STAT(DungeonDoorStrike), false, Player);
        const bool Blocked = GetWorld()->LineTraceSingleByChannel(Hit, ObservedDoor->Ground + In * 180 + FVector(0, 0, 100),
            ObservedDoor->Ground - In * 180 + FVector(0, 0, 100), ECC_Visibility, Query);
        Check(Blocked && Hit.GetActor() == ObservedDoor.Get(), TEXT("R02 sealed physical door blocks an attack visibility ray"));
        Phase = 7; Deadline = Now + .7; return;
    }
    if (Phase == 7 && Now >= Deadline)
    {
        if (ObservedDoor.IsValid())
        {
            const FVector In = (Rooms[FaultRoom].Center - ObservedDoor->Ground).GetSafeNormal2D();
            Check(FVector::DotProduct(Player->GetActorLocation() - ObservedDoor->Ground, In) > 40,
                FString::Printf(TEXT("R02 door %d blocks real forward+jump+dash traversal"), ObservedDoor->Id));
        }
        else
        {
            const FVector Delta = Player->GetActorLocation() - Rooms[FaultRoom].Center;
            const FVector2D Bounds = Rooms[FaultRoom].HalfExtent;
            Check(FMath::Abs(Delta.X) < Bounds.X && FMath::Abs(Delta.Y) < Bounds.Y, TEXT("R02 physical corner walls contain real diagonal movement/jump/dash"));
        }
        Move(FVector::ZeroVector); ++FaultDoorIndex; Phase = 6; return;
    }
    if (Phase == 9 && Now >= Deadline)
    {
        Check(Corpse.IsValid() && Corpse->IsAlive() && IsInsideRoom(*Corpse.Get(), Rooms[FaultRoom])
            && Rooms[FaultRoom].RewardCount == 0, TEXT("R07 out-of-room enemy recovers inside the same room alive without false clear"));
        KillsBefore = Mode->GetKillCount(); GoldBefore = Player->GetGold();
        FaultEnemyHealth = Corpse.IsValid() ? Corpse->GetHealth() : 0;
        if (Corpse.IsValid())
        {
            // Its real Tick must run here: a disabled enemy tick would hide the old Z<-800 Die path.
            Corpse->SetActorTickEnabled(true);
            const FVector At = Corpse->GetActorLocation();
            Corpse->SetActorLocation(FVector(At.X, At.Y, -1200), false, nullptr, ETeleportType::TeleportPhysics);
        }
        Phase = 91; Deadline = Now + .8; return;
    }
    if (Phase == 91 && Now >= Deadline)
    {
        Check(Corpse.IsValid() && Corpse->IsAlive() && Corpse->GetHealth() == FaultEnemyHealth
            && IsInsideRoom(*Corpse.Get(), Rooms[FaultRoom])
            && Rooms[FaultRoom].State == ERogueliteRoomState::Combat && Rooms[FaultRoom].RewardCount == 0
            && Mode->GetKillCount() == KillsBefore && Player->GetGold() == GoldBefore,
            TEXT("R07 ticking enemy dropped below Z=-1200 returns alive to its room without damage, kill credit or reward"));
        if (Corpse.IsValid()) { Corpse->SetActorTickEnabled(false); Corpse->GetCharacterMovement()->DisableMovement(); }
        Corpse.Reset();
        const int32 Other = FaultRoom == 1 ? 2 : 1;
        FActorSpawnParameters Params; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Corpse = GetWorld()->SpawnActor<ARogueliteEnemy>(Rooms[Other].Center + FVector(0, 0, 70), FRotator::ZeroRotator, Params);
        LastProgress = Corpse.IsValid() ? Corpse->GetActorLocation() : FVector::ZeroVector;
        Phase = 10; Deadline = Now + .35; return;
    }
    if (Phase == 10 && Now >= Deadline)
    {
        Check(Corpse.IsValid() && !Dungeon->IsEnemyActiveForPlayer(Corpse.Get()) && !Player->IsValidCombatEnemy(Corpse.Get())
            && FVector::Dist2D(Corpse->GetActorLocation(), LastProgress) < 5, TEXT("R05/A07 non-active neighboring enemy neither chases nor enters player target candidates"));
        if (Corpse.IsValid()) Corpse->Destroy(); Corpse.Reset();
        KillsBefore = Mode->GetKillCount(); GoldBefore = Player->GetGold();
        Phase = 101; Deadline = Now + 30; return;
    }
    if (Phase == 101)
    {
        const auto& Room = Rooms[FaultRoom];
        if (Now > Deadline) { Check(false, TEXT("R03 timed out waiting for complete encounter")); Finish(); return; }
        if (Room.State != ERogueliteRoomState::Combat || Dungeon->GetAliveEnemyCount(FaultRoom) == 0) return;
        const int32 PriorKills = Mode->GetKillCount();
        for (const auto& Foe : Room.Enemies)
        {
            if (!Foe.IsValid() || !Foe->IsAlive()) continue;
            Corpse = Foe;
            Foe->ReceiveDamage(100000, Player);
            if (Foe->IsAlive()) continue;
            const bool bFirstDuplicate = Dungeon->NotifyEnemyDefeated(Foe.Get());
            const bool bSecondDuplicate = Dungeon->NotifyEnemyDefeated(Foe.Get());
            if (bFirstDuplicate || bSecondDuplicate) Check(false, TEXT("R03 duplicate death granted a second clear credit"));
        }
        if (Mode->GetKillCount() == PriorKills) return;
        if (Room.WaveNumber == Room.WaveCount && Room.PendingEnemies == 0 && Dungeon->GetAliveEnemyCount(FaultRoom) == 0)
        {
            Check(Corpse.IsValid() && !Corpse->IsAlive() && !Corpse->GetActorEnableCollision() && Room.RewardCount == 0,
                TEXT("R03 final death disables corpse collision before reward evaluation"));
            Phase = 11; Deadline = Now + 3;
        }
        else Check(Room.RewardCount == 0 && !Room.RewardChest.IsValid(), TEXT("R03 pending batches and later waves keep the room sealed without a chest"));
        return;
    }
    if (Phase == 11)
    {
        const auto& Room = Rooms[FaultRoom];
        if (Room.State != ERogueliteRoomState::Opening)
        {
            if (Now > Deadline) { Check(false, TEXT("R03 no opening transition after final defeated wave")); Finish(); }
            return;
        }
        Check(Room.RewardCount == 1 && Room.RewardChest.IsValid(), TEXT("R03 final wave unlocks opening and exactly one real chest"));
        ObservedDoor = Dungeon->GetDoors()[Room.DoorIds[0]];
        DoorClosure = ObservedDoor->GetClosure(); PC->ShowPauseMenu(); Phase = 18; Deadline = Now + .3; return;
    }
    if (Phase == 18 && Now >= Deadline)
    {
        Check(FMath::IsNearlyEqual(DoorClosure, ObservedDoor->GetClosure(), .0001f), TEXT("R06 opening-door animation also freezes in menu"));
        PC->ResumeGame();
        const int32 PriorLevel = Player->GetLevel();
        Player->AddExperience(Player->GetNextLevelExperience() - Player->GetExperience());
        Check(Player->GetLevel() == PriorLevel + 1 && !Player->HasPendingUpgrade() && !PC->IsPaused(), TEXT("R06 current automatic leveling leaves opening doors unpaused"));
        DoorClosure = ObservedDoor->GetClosure(); Phase = 19; Deadline = Now + .3; return;
    }
    if (Phase == 19 && Now >= Deadline)
    {
        Check(ObservedDoor->GetClosure() < DoorClosure, TEXT("R06 opening door resumes physical travel after pause and automatic leveling"));
        Phase = 12; Deadline = Now + .8; return;
    }
    if (Phase == 12 && Now >= Deadline)
    {
        const auto& Room = Rooms[FaultRoom];
        Check(Room.State == ERogueliteRoomState::Cleared && Room.RewardCount == 1 && Room.RewardChest.IsValid() && Room.RewardChest->CanInteract() && Mode->GetKillCount() > KillsBefore,
            TEXT("R03 room reaches permanent cleared state with a real interactable chest and credited kills"));
        Entry(FaultRoom); Phase = 13; Deadline = Now + .25; return;
    }
    if (Phase == 13 && Now >= Deadline) { Relocate(Rooms[FaultRoom].Center); Phase = 14; Deadline = Now + .6; return; }
    if (Phase == 14 && Now >= Deadline)
    {
        Check(Rooms[FaultRoom].State == ERogueliteRoomState::Cleared && Rooms[FaultRoom].RewardCount == 1 && Dungeon->GetActiveRoomId() == INDEX_NONE,
            TEXT("R04 cleared-room revisit does not respawn, seal or repeat rewards"));
        if (++FaultEntry < 3) { Entry(FaultEntry + 1); Phase = 31; Deadline = Now + .25; return; }
        Check(Dungeon->IsBossUnlocked(), TEXT("R07 only three actually cleared main rooms unlock boss"));
        Relocate(Rooms[4].Center); Phase = 15; Deadline = Now + 8; return;
    }
    if (Phase == 15)
    {
        const auto& BossRoom = Rooms[4];
        if (BossRoom.State == ERogueliteRoomState::Combat)
        {
            bool bDefeatedBoss = false;
            for (auto Enemy : BossRoom.Enemies)
                if (Enemy.IsValid() && Enemy->IsAlive())
                {
                    Enemy->ReceiveDamage(100000, Player);
                    bDefeatedBoss |= Enemy->IsGuard() && !Enemy->IsAlive();
                }
            if (bDefeatedBoss)
            {
                Check(BossRoom.WaveNumber == BossRoom.WaveCount && Dungeon->GetAliveEnemyCount(4) == 0, TEXT("R07 final boss really died in the same simulation step"));
                Player->ReceiveEnemyHit(100000); Phase = 16; Deadline = Now + .2;
            }
        }
        else if (Now > Deadline) { Check(false, TEXT("R07 boss death-priority fixture could not deploy")); Finish(); }
        return;
    }
    if (Phase == 16 && Now >= Deadline)
    {
        Check(Mode->IsRunOver() && Player->IsDead() && !Mode->DidWin() && Rooms[4].RewardCount == 0,
            TEXT("R07 simultaneous player and final-enemy death preserves defeat priority")); Finish();
    }
}

void ARogueliteDungeonVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Phase >= 998) return;
    const double Now = FPlatformTime::Seconds();
    if (!Started)
    {
        Started = Now; bPlay = FParse::Param(FCommandLine::Get(), TEXT("dungeonplayverify"));
        bFaults = FParse::Param(FCommandLine::Get(), TEXT("dungeonfaults"));
        JourneyInput.bPad = FParse::Param(FCommandLine::Get(), TEXT("padinput"));
        JourneyInput.bEnabled = JourneyInput.bPad || FParse::Param(FCommandLine::Get(), TEXT("journeyinput"));
        JourneyInput.bGunner = FParse::Param(FCommandLine::Get(), TEXT("gunner"));
        JourneyInput.Branch.bEnabled = FParse::Param(FCommandLine::Get(), TEXT("branchinput"));
        JourneyInput.Precision.bEnabled = FParse::Param(FCommandLine::Get(), TEXT("precisioninput"));
        JourneyInput.Weapons.bEnabled = FParse::Param(FCommandLine::Get(), TEXT("weaponinput"));
        Weapons.bAdaptive = FParse::Param(FCommandLine::Get(), TEXT("weapontactics"));
    }
    PC = Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this, 0));
    Player = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Dungeon) for (TActorIterator<ARogueliteDungeon> It(GetWorld()); It; ++It) { Dungeon = *It; break; }
    if (!PC || !Player || !Mode || !Dungeon || !PC->PlayerInput)
    {
        if (JourneyInput.bEnabled && Now - Started > 20.) { JourneyFail(TEXT("world-initialization")); return; }
        if (Now - Started > 20) { Check(false, TEXT("gameplay/dungeon initialization timed out")); Finish(); } return;
    }
    if (FParse::Param(FCommandLine::Get(), TEXT("roominputverify")) || FParse::Param(FCommandLine::Get(), TEXT("fullinput")))
    {
        for (FKey Code : Pulses) Key(Code, false);
        Pulses.Reset();
        if (JourneyInput.bEnabled) JourneyTick(Now, DeltaSeconds);
        else RoomInputTick(Now);
        return;
    }
    if (!AuditMain && !Mode->IsRunStarted())
    {
        FString RoleArgument; FParse::Value(FCommandLine::Get(), TEXT("role="), RoleArgument);
        PC->StartGame(RoleArgument.Equals(TEXT("gunner"), ESearchCase::IgnoreCase) ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
    }
    ++Frame;
    if (bPlay && FParse::Param(FCommandLine::Get(), TEXT("capture")) && Now >= NextCapture && !FScreenshotRequest::IsScreenshotRequested())
    {
        if (CaptureDirectory.IsEmpty())
        {
            if (!FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), CaptureDirectory)) CaptureDirectory = FPaths::ProjectSavedDir() / TEXT("DungeonV2Frames");
            IFileManager::Get().MakeDirectory(*CaptureDirectory, true); CaptureStarted = Now;
            FFileHelper::SaveStringToFile(TEXT("frame,real_seconds,world_seconds,seed,role,room,x,y,z\n"), *(CaptureDirectory / TEXT("Frames.csv")));
        }
        const FString File = FString::Printf(TEXT("frame-%06d.png"), CaptureFrame);
        FScreenshotRequest::RequestScreenshot(CaptureDirectory / File, false, false);
        const FVector At = Player->GetActorLocation();
        const FString Row = FString::Printf(TEXT("%d,%.6f,%.6f,%d,%s,%d,%.3f,%.3f,%.3f\n"), CaptureFrame++, Now - CaptureStarted,
            GetWorld()->GetTimeSeconds(), Mode->GetRunSeed(), *Player->GetRoleLabel(), Dungeon->GetCurrentRoomId(), At.X, At.Y, At.Z);
        FFileHelper::SaveStringToFile(Row, *(CaptureDirectory / TEXT("Frames.csv")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
        NextCapture = Now + .1;
    }
    for (FKey Code : Pulses) Key(Code, false); Pulses.Reset();
    if (Now - Started > (bPlay ? 720 : bFaults ? 100 : 40)) { Check(false, TEXT("suite real-time deadline exceeded")); Finish(); return; }
    if (!bGraphChecked)
    {
        AddTickPrerequisiteActor(Player); AddTickPrerequisiteActor(Dungeon);
        if (Now - Started < 2) return;
        if (AuditMain && bPlay) { bGraphChecked = true; PlayTick(Now); return; }
        if (!Dungeon->ValidateNavigation() && Now - Started < 20) return;
        Check(Dungeon->ValidateNavigation(), TEXT("G02 actual navigation reaches each room spawn from its interior"));
        VerifyGraph(); bGraphChecked = true;
        if (!bPlay && !bFaults)
        {
            // Structural fixture opens gates so navigation can independently prove the underlying connected geometry.
            for (auto Door : Dungeon->GetDoors()) Door->SetSealed(false, true);
            Deadline = Now + 2; Phase = 90; return;
        }
    }
    if (!bPlay && !bFaults)
    {
        if (Now < Deadline) return;
        bool Connected = true;
        auto Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
        for (const auto& Room : Dungeon->GetRooms())
        {
            FNavLocation Start, End;
            const bool Projected = Nav && Nav->ProjectPointToNavigation(Dungeon->GetRooms()[0].Center, Start, FVector(80, 80, 160))
                && Nav->ProjectPointToNavigation(Room.Center, End, FVector(80, 80, 160));
            // A valid projected point reaches itself without a path segment. UE may omit a zero-length path.
            const bool SamePoint = Projected && Start.Location.Equals(End.Location, 1.0f);
            auto PathResult = Projected && !SamePoint ? UNavigationSystemV1::FindPathToLocationSynchronously(this, Start.Location, End.Location) : nullptr;
            const bool Valid = Projected && (SamePoint || (PathResult && PathResult->IsValid() && !PathResult->IsPartial())); Connected &= Valid;
            UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 NAV seed=%d room=%d reachable=%d spawnpoints=%d"), Mode->GetRunSeed(), Room.Id, Valid, Room.SpawnPoints.Num());
        }
        if (!Connected && Now - Started < 25) { Deadline = Now + .5; return; }
        Check(Connected, TEXT("G02 actual navigation crosses all generated corridors from start to every room and boss")); Finish(); return;
    }
    if (Now > NextLog)
    {
        NextLog = Now + 8;
        UE_LOG(LogTemp, Display, TEXT("DUNGEON_V2 PROGRESS phase=%d seed=%d room=%d active=%d goal=%d hp=%.1f gold=%d level=%d accepted=%d pos=%s"),
            Phase, Mode->GetRunSeed(), Dungeon->GetCurrentRoomId(), Dungeon->GetActiveRoomId(), Destination, Player->GetHealth(), Player->GetGold(), Player->GetLevel(), Player->GetAcceptedAttackCount(), *Player->GetActorLocation().ToString());
    }
    if (bPlay) PlayTick(Now); else FaultTick(Now);
}
