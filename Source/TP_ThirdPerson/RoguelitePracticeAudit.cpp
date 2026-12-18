#include "RogueliteJourneyVerification.h"

#if !UE_BUILD_SHIPPING

#include "RogueliteJourney.h"
#include "RogueliteHostileProjectile.h"
#include "RogueliteEnemySignals.h"
#include "RoguelitePresentation.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerInput.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

namespace RoguePracticeAudit
{
    using E = ERogueliteEnemyType;
    constexpr int32 Species = int32(E::Device);
    static_assert(Species==28);

    void Tap(FKey Button)
    {
        FSlateApplication& Slate = FSlateApplication::Get();
        const FKeyEvent Event(Button,FModifierKeysState(),0,false,0,0);
        Slate.ProcessKeyDownEvent(Event);
        Slate.ProcessKeyUpEvent(Event);
    }

    FString Key(int32 Id)
    {
        return StaticEnum<E>()->GetNameStringByValue(Id);
    }
}

// -p1verify -speciesaudit drives the normal camp and its two reusable targets.
// It bypasses discovery only when choosing the lesson. The archive, combat
// record, release callbacks, damage, and gesture clocks are never fabricated.
void ARogueliteJourneyVerification::TickPracticeAudit()
{
    using E = ERogueliteEnemyType;
    using P = ARogueliteEnemy::EPattern;
    using D = ARogueliteEnemy::EDevice;
    using Step = FPracticeAudit::EStage;
    auto& A = PracticeAudit;
    if (A.Stage==Step::Done) return;
    const double Now = FPlatformTime::Seconds();
    auto NextStep = [&](Step Stage)
    {
        A.Stage = Stage;
        A.EnteredAt = Now;
    };
    auto Fail = [&](const TCHAR* Why)
    {
        if (const auto* Journey=RogueJourney::Get(this))
            if (const auto* Target=Journey->PracticeTarget.Get())
                UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT STATE key=%s pattern=%d cycle=%d warning=%d progress=%.3f counter=%d remaining=%.3f device=%d dives=%d pending=%s"),
                    *RoguePracticeAudit::Key(int32(Target->GetEnemyType())),int32(Target->Pattern),Target->CombatCycle,
                    int32(Target->HasVisibleWarning()),Target->GetAttackProgress(),int32(Target->HasCounterOpening()),
                    Target->GetRecoveryRemaining(),int32(Target->Mechanism.IsValid()),Target->DiveNumber,*A.PendingImage);
        UE_LOG(LogTemp,Error,TEXT("SPECIES_AUDIT FAIL id=%02d reason=%s step=%d warnings=%d details=%d images=%d"),
            A.Id,Why,int32(A.Stage),A.Warnings,A.Details,A.Images);
        A.Stage = Step::Done;
        FPlatformMisc::RequestExitWithStatus(false,1);
    };
    if (A.Stage==Step::Boot)
    {
        const TCHAR* Args = FCommandLine::Get();
        FString UserDir;
        if (!FParse::Value(Args,TEXT("UserDir="),UserDir) || UserDir.TrimStartAndEnd().IsEmpty())
        { Fail(TEXT("MissingIsolatedProfile")); return; }
        A.bDetail = FParse::Param(Args,TEXT("speciesdetail"));
        A.bRendered = !FParse::Param(Args,TEXT("nullrhi"));
        A.bGunner = FParse::Param(Args,TEXT("gunner"));
        A.bLowFlash = FParse::Param(Args,TEXT("specieslowflash"));
        FString Palette;
        if (FParse::Value(Args,TEXT("speciespalette="),Palette))
        {
            if (Palette!=TEXT("0") && Palette!=TEXT("1") && Palette!=TEXT("2"))
            { Fail(TEXT("BadPalette")); return; }
            A.Palette = FCString::Atoi(*Palette);
        }
        if (A.bRendered)
        {
            if (!FParse::Value(Args,TEXT("capturefolder="),A.Directory) || A.Directory.IsEmpty())
            { Fail(TEXT("MissingCaptureDirectory")); return; }
            A.Directory = FPaths::ConvertRelativePathToFull(A.Directory);
            if (!IFileManager::Get().MakeDirectory(*A.Directory,true))
            { Fail(TEXT("CreateCaptureDirectory")); return; }
        }
        A.StartTime = Now;
        UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT BEGIN species=%d rendered=%d detail=%d role=%d palette=%d lowflash=%d"),
            RoguePracticeAudit::Species,int32(A.bRendered),int32(A.bDetail),int32(A.bGunner),A.Palette,int32(A.bLowFlash));
        NextStep(Step::Setup);
        return;
    }
    if (Now-A.StartTime>215. || Now-A.EnteredAt>24.) { Fail(TEXT("Timeout")); return; }
    if (!A.PendingImage.IsEmpty())
    {
        // Never overwrite an in-flight request or count an unflushed image.
        if (Now-A.RequestedAt>10.) { Fail(TEXT("ScreenshotNotWritten")); return; }
        if (FScreenshotRequest::IsScreenshotRequested() || IFileManager::Get().FileSize(*A.PendingImage)<128) return;
        A.PendingImage.Reset();
        ++A.Images;
    }

    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    auto* PC = Cast<ARoguelitePlayerController>(GetWorld()->GetFirstPlayerController());
    auto* Hero = PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
    auto* J = RogueJourney::Get(this);
    if (!Mode || !PC || !PC->PlayerInput || !Hero || !J) return;
    if (A.Stage==Step::Setup)
    {
        if (Now-A.EnteredAt<1. || PC->GetMenuScreen()!=ERogueliteMenuScreen::Main || !PC->Page) return;
        if (!FSlateApplication::IsInitialized() || J->bReadOnly || J->Profile.Saved.Exists() ||
            J->IsRecording() || !J->Profile.History.IsEmpty()) { Fail(TEXT("ExpectedFreshProfile")); return; }
        if (!J->Profile.bIntroduced) RoguePracticeAudit::Tap(EKeys::Enter);
        NextStep(Step::Title);
        return;
    }
    if (A.Stage==Step::Title)
    {
        if (Now-A.EnteredAt<.25 || !PC->Page || !PC->Page->bTitle || !J->Profile.bIntroduced) return;
        RoguePracticeAudit::Tap(A.bGunner ? EKeys::Two : EKeys::One);
        RoguePracticeAudit::Tap(EKeys::Enter);
        NextStep(Step::Camp);
        return;
    }
    if (A.Stage==Step::Camp)
    {
        if (Now-A.EnteredAt<.35 || !Mode->IsInCamp() || !PC->IsGameplayInputAllowed()) return;
        if (Hero->GetRole()!=(A.bGunner ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter))
        { Fail(TEXT("WrongRole")); return; }
        PC->Controls.Palette = A.Palette;
        PC->Controls.bLowFlash = A.bLowFlash;
        A.Life = Hero->GetHealth();
        A.Shield = Hero->GetShield();
        A.Points = J->Profile.Points;
        A.History = J->Profile.History.Num();
        A.Discovered = J->Profile.Enemies;
        NextStep(Step::Start);
        return;
    }

    if (!Mode->IsInCamp() || Mode->IsRunStarted() || !PC->IsGameplayInputAllowed() ||
        Hero->GetHealth()!=A.Life || Hero->GetShield()!=A.Shield || Hero->GetExperience() ||
        Hero->GetGold() || Hero->GetBurstCharge() || Mode->GetKillCount() || J->IsRecording() ||
        J->Profile.History.Num()!=A.History || J->Profile.Points!=A.Points ||
        J->Profile.Enemies!=A.Discovered || J->Profile.Saved.Exists())
    { Fail(TEXT("RehearsalChangedRun")); return; }
    if (A.Stage==Step::Start)
    {
        // Hold weak references across the real transition. Old warning actors
        // or a live gadget must not leak into the next lesson or wooden pair.
        TArray<TWeakObjectPtr<AActor>,TInlineAllocator<16>> Prior;
        TArray<TWeakObjectPtr<UStaticMeshComponent>,TInlineAllocator<48>> PriorParts;
        if (auto* Old = J->PracticeTarget.Get())
        {
            Prior.Add(Old->ActiveTelegraph.Get());
            Prior.Add(Old->AreaBoundary.Get());
            Prior.Add(Old->Mechanism.Get());
            for (const auto& Extra : Old->AdditionalWarnings) Prior.Add(Extra.Get());
            for (const auto& Part : Old->Decorations) PriorParts.Add(Part.Get());
        }
        ++A.Id;
        Mode->StartTraining(E(A.Id));
        for (const auto& Weak : Prior)
            if (Weak.IsValid() && !Weak->IsActorBeingDestroyed()) { Fail(TEXT("StaleWarningOrDevice")); return; }
        for (const auto& Weak : PriorParts)
            if (Weak.IsValid() && Weak->IsRegistered()) { Fail(TEXT("StaleModelOrProjectile")); return; }
        NextStep(A.Id==RoguePracticeAudit::Species ? Step::Restore : Step::Warning);
        return;
    }
    if (A.Stage==Step::Restore)
    {
        if (Now-A.EnteredAt<.2) return;
        int32 Wooden = 0;
        for (TActorIterator<ARogueliteEnemy> It(GetWorld()); It; ++It)
        {
            if (!It->IsTrainingDummy() || FVector::Dist2D(It->GetActorLocation(),ARogueliteCamp::Origin())>1800.) continue;
            if (It->IsSpeciesPreview() || It->IsDevice() || It->HasVisibleWarning() || !It->Practice.Bolts.IsEmpty())
            { Fail(TEXT("IncompleteReset")); return; }
            if (FMath::IsNearlyEqual(FMath::Abs(It->GetActorLocation().Y-ARogueliteCamp::Origin().Y),85.,1.)) ++Wooden;
        }
        if (J->PracticeTarget.IsValid() || Wooden!=2 || A.Warnings!=RoguePracticeAudit::Species ||
            A.Details!=(A.bDetail ? RoguePracticeAudit::Species : 0) || A.Images!=(A.bRendered ? A.Warnings+A.Details : 0))
        { Fail(TEXT("IncompleteCoverage")); return; }
        UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT COMPLETE species=%d warnings=%d details=%d images=%d failures=0 restored=1"),
            RoguePracticeAudit::Species,A.Warnings,A.Details,A.Images);
        NextStep(Step::Done);
        FPlatformMisc::RequestExitWithStatus(false,0);
        return;
    }
    auto* T = J->PracticeTarget.Get();
    const E Type = E(A.Id);
    if (!IsValid(T) || T->GetEnemyType()!=Type || !T->IsTrainingDummy() || !T->IsSpeciesPreview() ||
        !T->IsAlive() || T->IsHidden() || T->bAttackReserved || T->CanSummonEscorts() ||
        T->IsVisibleHazardAt(Hero->GetActorLocation()) || T->IsPlayerThreatened(Hero->GetActorLocation()))
    { Fail(TEXT("WrongOrUnsafePreview")); return; }
    if (A.Stage==Step::Verify)
    {
        UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT PASS id=%02d key=%s role=%d hp=%.1f shield=%.1f kills=0 gold=0 xp=0"),
            A.Id,*RoguePracticeAudit::Key(A.Id),int32(A.bGunner),Hero->GetHealth(),Hero->GetShield());
        NextStep(Step::Start);
        return;
    }

    const float GameTime = GetWorld()->GetTimeSeconds();
    const float Age = GameTime-T->StrikeStarted;
    const auto& Practice = T->Practice;
    const auto* Device = T->Mechanism.Get();
    auto Gadget = [&](D Kind)
    {
        return Device && Device->IsDevice() && Device->IsTrainingDummy() && Device->DeviceKind==Kind &&
            Device->GetOwner()==T && !Device->IsActorBeingDestroyed() && Device->CanTakeCombatHit() &&
            Device->ActionVisual && Device->ActionVisual->IsVisible();
    };
    auto Ally = [&](int32 Index)
    {
        return Practice.Allies[Index].IsValid() && Practice.Allies[Index]->IsVisible() &&
            Practice.Allies[Index]->GetCollisionEnabled()==ECollisionEnabled::NoCollision;
    };
    const bool bWarning = A.Stage==Step::Warning;
    const float Progress = T->GetAttackProgress();
    const bool bMid = T->IsTelegraphing() && T->HasVisibleWarning() && Progress>=.56f && Progress<.94f;
    const bool bCounter = T->HasCounterOpening() && T->CounterFins.Num()==2 &&
        T->CounterFins[0]->IsVisible() && T->CounterFins[1]->IsVisible();
    const bool bLink = T->LinkVisual && T->LinkVisual->IsVisible();
    // The second leader dive would otherwise land exactly on the avatar.
    // Move through the ordinary movement component after lock-on, keeping
    // both the low posture and the actual player's dodge visible together.
    const bool bDodge = !bWarning && (Type==E::WindDiver || (Type==E::WindAlpha && T->DiveNumber==2));
    const double Moved = Hero->GetActorLocation().Y-ARogueliteCamp::Arrival().Y;
    if (bDodge && Moved<163. && ((T->IsTelegraphing() && Progress>=.56f) ||
        T->AirPhase==ARogueliteEnemy::EAirPhase::Descent))
        Hero->AddMovementInput(FVector::RightVector);
    auto Representative = [&]() -> const TCHAR*
    {
        if (bWarning)
        {
            if (!bMid || (!T->ActiveTelegraph.IsValid() && T->AdditionalWarnings.IsEmpty())) return nullptr;
            if (Type==E::Riveter && !Gadget(D::Spikes)) return nullptr;
            if (Type==E::RootWhip && T->RootMarks.Num()<2) return nullptr;
            if (Type==E::SeedLobber && (!T->ActionVisual || !T->ActionVisual->IsVisible())) return nullptr;
            if (Type==E::HoverArcher && T->AdditionalWarnings.Num()!=1) return nullptr;
            return TEXT("telegraph");
        }
        switch (Type)
        {
        case E::Guard: return bMid && T->bGuardCleave ? TEXT("sweep") : nullptr;
        case E::Stormcaller: return bMid && T->bRingVolley && T->AdditionalWarnings.Num()==11 ? TEXT("ring12") : nullptr;
        case E::IronRam:
            return T->Pattern==P::Vent && !T->IsTelegraphing() && T->ActionVisual &&
                T->ActionVisual->IsVisible() && T->AreaBoundary.IsValid() && Age>.28f ? TEXT("vent") : nullptr;
        case E::ZeroCore:
            return T->IsDamageLocked() && !T->CanTakeCombatHit() && Gadget(D::PracticeWedge) &&
                T->GetPracticePrompt().Contains(TEXT("实战长按")) ? TEXT("plate") : nullptr;
        case E::WindAlpha: case E::WindDiver:
            if (!bDodge || Moved<=120. || Practice.bTouched || (Practice.bInPath && !T->HasPracticeSuccess())) return nullptr;
            [[fallthrough]];
        case E::HoverArcher:
            return T->IsInAirRecovery() && bCounter && Age>.08f ? TEXT("low") : nullptr;
        case E::Shooter: case E::TideCaster:
            return Practice.LastTravel>110.f && Practice.Directions.Num()==T->ProjectileCount() &&
                Practice.Bolts.Num() && Practice.Bolts[0].IsValid() && Practice.Bolts[0]->IsVisible() ?
                TEXT("flight") : nullptr;
        case E::BellKeeper:
            return !T->IsTelegraphing() && GameTime<Practice.LinkUntil && Ally(0) ? TEXT("ward") : nullptr;
        case E::BannerBulwark:
            return Gadget(D::Flag) && Ally(0) && Ally(1) && bLink ? TEXT("banner") : nullptr;
        case E::MistMage: return Gadget(D::Lamp) && Ally(0) ? TEXT("mist") : nullptr;
        case E::DeepLantern:
            return Gadget(D::Lamp) && T->bEscortsCalled && Ally(0) && Ally(1) ? TEXT("pair") : nullptr;
        case E::MasterMender:
            if (Practice.LinkIndex!=1 || !Ally(0)) return nullptr;
            [[fallthrough]];
        case E::CoreMender:
            return T->Pattern==P::Repair && !T->IsTelegraphing() && bLink && Ally(Practice.LinkIndex) &&
                Age>.15f ? TEXT("repair") : nullptr;
        case E::TwinRoller:
            return T->Pattern==P::Roll && !T->IsTelegraphing() && T->ActionVisual && T->ActionVisual->IsVisible() &&
                FVector::Dist2D(T->PatternStart,T->ActionVisual->GetComponentLocation())>154. ? TEXT("drum") : nullptr;
        case E::GateRoller: case E::ForgeCharger:
            return T->bRunnerLunging && FVector::Dist2D(T->SlamOrigin,T->GetActorLocation())>142. ? TEXT("charge") : nullptr;
        case E::MoltenRam: return T->IsArmorExposed() && bCounter && T->GetRecoveryRemaining()<1.58f ? TEXT("armor") : nullptr;
        case E::WaterAmbusher: return bCounter && T->CanTakeCombatHit() && Age>.15f ? TEXT("surfaced") : nullptr;
        case E::Riveter: return !Device && bCounter ? TEXT("teeth") : nullptr;
        case E::Runner: case E::RuinsMite:
            return bCounter && FVector::Dist2D(T->SlamOrigin,T->GetActorLocation())>20. ? TEXT("lunge") : nullptr;
        case E::ChainWarden: case E::Bulwark: case E::Grunt: case E::RootWhip: case E::SeedLobber:
            return bCounter && Age>.06f ? TEXT("recovery") : nullptr;
        default: return nullptr;
        }
    };
    const TCHAR* Pose = Representative();
    if (!Pose || (A.bRendered && FScreenshotRequest::IsScreenshotRequested())) return;
    if (bDodge)
        UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT SIDESTEP id=%02d moved=%.1f dives=%d touched=0 counter=1 avoided=%d"),
            A.Id,Moved,T->DiveNumber,int32(T->HasPracticeSuccess()));
    const FString Prompt = T->GetPracticePrompt();
    const FString Key = RoguePracticeAudit::Key(A.Id);
    const auto Style = RogueEnemySignals::Read(GetWorld());
    if (Prompt.IsEmpty() || Prompt.Len()>22 || T->GetEnemyLabel().IsEmpty() ||
        T->GetEnemyLabel()!=ARogueliteEnemy::SpeciesName(Type) || (bWarning && T->GetAttackWarning().IsEmpty()) ||
        Style.Palette!=A.Palette || Style.bLowFlash!=A.bLowFlash) { Fail(TEXT("InvalidCue")); return; }
    for (TActorIterator<ARogueliteHostileProjectile> It(GetWorld()); It; ++It)
        if (!It->IsActorBeingDestroyed() && It->GetOwner()==T) { Fail(TEXT("LiveProjectile")); return; }
    const TCHAR* Stage = bWarning ? TEXT("warn") : TEXT("detail");
    FVector2D Pixel(-1,-1);
    if (A.bRendered)
    {
        int32 Width = 0, Height = 0;
        PC->GetViewportSize(Width,Height);
        if (!PC->ProjectWorldLocationToScreen(T->GetActorLocation(),Pixel) ||
            Pixel.X<0 || Pixel.X>=Width || Pixel.Y<0 || Pixel.Y>=Height)
        { Fail(TEXT("PreviewOffscreen")); return; }
        A.PendingImage = A.Directory / FString::Printf(TEXT("%02d-%s-%s.png"),A.Id,*Key,Stage);
        if (IFileManager::Get().FileExists(*A.PendingImage)) { Fail(TEXT("ExistingScreenshot")); return; }
        A.RequestedAt = Now;
        FScreenshotRequest::RequestScreenshot(A.PendingImage,true,false,false,FIntRect(),true);
    }
    UE_LOG(LogTemp,Display,TEXT("SPECIES_AUDIT FRAME id=%02d key=%s stage=%s captured=%d pose=%s palette=%d lowflash=%d progress=%.3f phase=%d at=%.0f,%.0f name=\"%s\" prompt=\"%s\""),
        A.Id,*Key,Stage,int32(A.bRendered),Pose,Style.Palette,int32(Style.bLowFlash),Progress,T->GetBossPhase(),
        Pixel.X,Pixel.Y,*T->GetEnemyLabel(),*Prompt);
    if (bWarning) ++A.Warnings;
    else ++A.Details;
    NextStep(bWarning && A.bDetail ? Step::Detail : Step::Verify);
}

#endif
