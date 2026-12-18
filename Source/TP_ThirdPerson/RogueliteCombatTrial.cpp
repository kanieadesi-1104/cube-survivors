#include "RogueliteMVP.h"
#include "Engine/World.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "NavigationSystem.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void ARogueliteGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
    Super::InitGame(MapName, Options, ErrorMessage);
#if UE_BUILD_SHIPPING
    bCombatTrial=false;
    bDungeonMode=true;
#else
    const FString TrialOption = UGameplayStatics::ParseOption(Options, TEXT("trial"));
    bCombatTrial = TrialOption == TEXT("1") || (TrialOption.IsEmpty() && FParse::Param(FCommandLine::Get(), TEXT("combattrial")));
	const bool bManualFixture = FParse::Param(FCommandLine::Get(), TEXT("buildrewardverify")) || FParse::Param(FCommandLine::Get(), TEXT("weaponverify")) || FParse::Param(FCommandLine::Get(), TEXT("manualverify")) || FParse::Param(FCommandLine::Get(), TEXT("manualmotionverify"));
	if (bManualFixture || FParse::Param(FCommandLine::Get(), TEXT("foeverify"))) bCombatTrial = true;
	bDungeonMode = !bCombatTrial && !FParse::Param(FCommandLine::Get(), TEXT("legacyarena"))
		&& UGameplayStatics::ParseOption(Options, TEXT("legacyarena")) != TEXT("1");
    if (bCombatTrial) KillGoal = 12;
#endif
}

void ARogueliteGameMode::BuildCombatTrialArena()
{
    // A compact authored encounter space: space to evade, readable cover, no mandatory jumping.
    RoomCenters = { FVector::ZeroVector, FVector(700, 0, 0), FVector(-700, 0, 0), FVector(0, 650, 0) };
    SpawnBox(FVector(0, 0, -35), FVector(36, 30, .7f), FRotator::ZeroRotator, FLinearColor(.115f, .16f, .20f));
    for (int32 X = -3; X <= 3; ++X)
        for (int32 Y = -2; Y <= 2; ++Y)
        {
            const bool Alternate = (X + Y) % 2 == 0;
            SpawnBox(FVector(X * 480, Y * 480, 1), FVector(4.72f, 4.72f, .02f), FRotator::ZeroRotator,
                Alternate ? FLinearColor(.19f, .245f, .29f) : FLinearColor(.165f, .215f, .26f));
        }
    const FLinearColor Stone(.055f, .09f, .14f);
    const FLinearColor Brass(.56f, .30f, .08f);
    SpawnBox(FVector(0, -1490, 70), FVector(36, .35f, 1.4f), FRotator::ZeroRotator, Stone);
    SpawnBox(FVector(0, 1490, 70), FVector(36, .35f, 1.4f), FRotator::ZeroRotator, Stone);
    SpawnBox(FVector(-1790, 0, 70), FVector(.35f, 30, 1.4f), FRotator::ZeroRotator, Stone);
    SpawnBox(FVector(1790, 0, 70), FVector(.35f, 30, 1.4f), FRotator::ZeroRotator, Stone);
    for (float X : { -1300.0f, 1300.0f })
        for (float Y : { -950.0f, 950.0f })
        {
            SpawnBox(FVector(X, Y, 110), FVector(1.4f, 1.4f, 2.2f), FRotator::ZeroRotator, Stone);
            SpawnBox(FVector(X, Y, 225), FVector(1.6f, 1.6f, .12f), FRotator::ZeroRotator, Brass);
        }
    for (float Y : { -570.0f, 570.0f })
        SpawnBox(FVector(-550, Y, 52), FVector(2.5f, .65f, 1.04f), FRotator(0, Y < 0 ? 25 : -25, 0), Stone);
    // Decorative arena boundary is collision-free so movement remains predictable.
    for (int32 Index = 0; Index < 64; ++Index)
    {
        const float Angle = Index * 2 * PI / 64;
        AStaticMeshActor* Trim = SpawnBox(FVector(FMath::Cos(Angle) * 1050, FMath::Sin(Angle) * 1050, 3), FVector(1.04f, .045f, .025f), FRotator(0, FMath::RadiansToDegrees(Angle) + 90, 0), Brass);
        if (Trim) { Trim->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision); Trim->GetStaticMeshComponent()->SetCanEverAffectNavigation(false); }
    }
    if (ARogueliteAltar* Altar = GetWorld()->SpawnActor<ARogueliteAltar>(FVector(1050, 650, 95), FRotator::ZeroRotator)) GeneratedActors.Add(Altar);
    for (int32 Tier = 0; Tier < 2; ++Tier)
        if (ARogueliteChest* Chest = GetWorld()->SpawnActor<ARogueliteChest>(FVector(-1050, Tier == 0 ? -200 : 200, 70), FRotator::ZeroRotator))
        { Chest->Configure(Tier); GeneratedActors.Add(Chest); }
    if (ADirectionalLight* Sun = GetWorld()->SpawnActor<ADirectionalLight>(FVector(0, 0, 1200), FRotator(-58, -28, 0)))
    { Sun->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sun->GetLightComponent()->SetIntensity(4); }
    if (ASkyLight* Sky = GetWorld()->SpawnActor<ASkyLight>())
    { Sky->GetLightComponent()->SetMobility(EComponentMobility::Movable); Sky->GetLightComponent()->SetIntensity(1.2f); Sky->GetLightComponent()->RecaptureSky(); }
    if (ANavMeshBoundsVolume* Bounds = GetWorld()->SpawnActor<ANavMeshBoundsVolume>())
    {
        UBoxComponent* Box = NewObject<UBoxComponent>(Bounds);
        Bounds->AddInstanceComponent(Box); Box->SetupAttachment(Bounds->GetRootComponent());
        Box->SetBoxExtent(FVector(2100, 1800, 550)); Box->SetCollisionEnabled(ECollisionEnabled::NoCollision); Box->SetCanEverAffectNavigation(false); Box->RegisterComponent();
        if (UNavigationSystemV1* Nav = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld())) Nav->OnNavigationBoundsUpdated(Bounds);
    }
    UE_LOG(LogTemp, Display, TEXT("COMBAT_TRIAL arena ready goal=%d rooms=%d"), KillGoal, RoomCenters.Num());
}

void ARoguelitePlayerController::StartCombatTrial()
{
    SetPause(false);
    RemoveMenuWidget();
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")), true, TEXT("trial=1"));
}
