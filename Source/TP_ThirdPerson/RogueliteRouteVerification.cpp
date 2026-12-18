#include "RogueliteRouteVerification.h"
#include "RogueliteMVP.h"
#include "Components/CapsuleComponent.h"
#if WITH_EDITOR
#include "Components/BoxComponent.h"
#endif
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerInput.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformMisc.h"
#include "TimerManager.h"
#if WITH_EDITOR
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"
#endif
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueRouteTableTest, "Roguelite.Builds.RouteData", EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueRouteTableTest::RunTest(const FString&)
{
    auto* Table = LoadObject<UDataTable>(nullptr,TEXT("/Game/Roguelite/V6/DT_RouteRewards.DT_RouteRewards"));
    if (!TestNotNull(TEXT("Cooked reward asset"), Table)) return false;
    TestEqual(TEXT("Four routes, three ranks"), Table->GetRowNames().Num(), 12);
    for (const FName Key : Table->GetRowNames())
    {
        const auto* Row = Table->FindRow<FRogueliteRouteRow>(Key,TEXT("RouteData"));
        TestTrue(*Key.ToString(), Row && (Row->WeaponMask & (1 << Row->Unlock)) && !Row->Title.IsEmpty() && !Row->Description.IsEmpty());
    }
    return true;
}
#endif

namespace
{
    int32 Errors = 0;
    bool ReturningToMenu = false;
}
ARogueliteRouteVerification::ARogueliteRouteVerification()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = true;
    PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}
void ARogueliteRouteVerification::Check(bool Good, const TCHAR* Label)
{
    if (!Good) ++Errors;
    UE_LOG(LogTemp, Display, TEXT("ROUTE_V6 %s %s"), Good ? TEXT("PASS") : TEXT("FAIL"), Label);
}
ARogueliteChest* ARogueliteRouteVerification::Chest(int32 Tier, int32 Room, int32 Floor, bool Boss)
{
    auto* Box = GetWorld()->SpawnActor<ARogueliteChest>(Origin + FVector(150,0,0), FRotator::ZeroRotator);
    check(Box);
    Box->Configure(Tier, 441, Floor, Room, Boss);
    return Box;
}
void ARogueliteRouteVerification::Open(ARogueliteChest* Box, int32 Slot)
{
    Box->ResetPreview();
    for (int32 I = 0; I < Slot; ++I) Box->Preview(Hero);
    if (Box->NeedsReplacement(Hero)) Box->SelectReplacement(0);
    Box->Interact(Hero);
    Box->Tick(.45f);
    Check(Box->IsRewardGranted(), TEXT("opening commits at hinge"));
    Box->Tick(1.05f);
}
void ARogueliteRouteVerification::Build(ERogueRoute Route, int32 Rank)
{
    const bool Gun = Route == ERogueRoute::Precision || Route == ERogueRoute::Skirmish;
    Hero->SetRole(Gun ? ERogueliteRole::Gunner : ERogueliteRole::Swordfighter);
    Hero->SetRunActive(true);
    Hero->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
    Hero->SetActorRotation(FRotator::ZeroRotator);
    Hero->GetCharacterMovement()->DisableMovement();
    Open(Chest(1), Route == ERogueRoute::Stab || Route == ERogueRoute::Skirmish);
    if (Rank) Open(Chest(1,8), Rank-1);
    Check(Hero->Route == Route && Hero->Advance == Rank, TEXT("route and rank selected through chest"));
}
ARogueliteEnemy* ARogueliteRouteVerification::Foe(ERogueliteEnemyType Type, FVector Offset)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Enemy = GetWorld()->SpawnActor<ARogueliteEnemy>(Origin+Offset, FRotator::ZeroRotator, Params);
    Enemy->Configure(Type, 2.f);
    Enemy->GetCharacterMovement()->DisableMovement();
    Enemy->SetActorTickEnabled(false);
    Foes.Add(Enemy);
    return Enemy;
}
void ARogueliteRouteVerification::ClearFoes()
{
    for (const auto& Enemy : Foes) if (Enemy.IsValid()) Enemy->Destroy();
    Foes.Reset();
}
void ARogueliteRouteVerification::Swing()
{
    Hero->BeginSwordSwing(FVector::ForwardVector);
    if (Hero->WeaponIndex == 1) Hero->StrikeKnifeTarget();
    else Hero->SwordSweep(-72,72);
    Hero->OnSwingFinished();
    Hero->ResetSwordPose();
}
void ARogueliteRouteVerification::TestEconomy()
{
    Hero->SetRole(ERogueliteRole::Gunner); Hero->SetRunActive(true);
    Hero->MagazineAmmo = 4;
    Open(Chest(2),0);
    Check(Hero->Route == ERogueRoute::Precision && Hero->WeaponIndex == 3 && Hero->IsWeaponUnlocked(5) && Hero->MagazineAmmo == 4 && Hero->bChestTechnique && !Hero->bChestMastery, TEXT("normal gold grants route without premature guardian mastery, keeps pistol magazine"));
    auto* Saved = Chest(1,9);
    Saved->Preview(Hero);
    Open(Chest(2,10),0);
    Check(Hero->IsWeaponUnlocked(4) && Hero->WeaponIndex == 3 && Hero->MagazineAmmo == 4, TEXT("second chest grants missing weapon without forced equip or refill"));
    const auto Before = Hero->QuoteChest(1,441,1,9,false);
    Check(Before.Count == 3 && Before.Choices[0] != Before.Choices[1] && Before.Matches(Hero->QuoteChest(1,441,1,9,false)), TEXT("stable distinct room options"));
    Saved->Describe(Hero);
    Check(Saved->GetPrice() == 0, TEXT("old chest reprices and resets after progress"));
    Saved->Preview(Hero);
    Saved->Preview(Hero);
    Saved->Interact(Hero);
    Check(Saved->CanInteract() && Hero->Gold == 0, TEXT("zero coins leaves chest closed"));
    Hero->AddGold(39); Saved->Interact(Hero);
    Check(Saved->CanInteract() && Saved->Describe(Hero).Contains(TEXT("还差 1 金")), TEXT("39 coins shows exact shortage"));
    Hero->AddGold(1); Saved->Interact(Hero); Saved->Interact(Hero); Saved->Preview(Hero);
    auto* Other = Chest(0,11); Other->Interact(Hero);
    Check(Other->CanInteract(), TEXT("single pending transaction across two boxes"));
    Saved->Tick(.43f);
    Check(Hero->Gold == 40 && !Saved->IsRewardGranted(), TEXT("no charge before commit"));
    Hero->SpendGold(1); Saved->Tick(.02f);
    Check(Saved->CanInteract() && !Saved->IsRewardGranted() && Hero->PaidPurchases == 0, TEXT("lost affordability aborts without partial reward"));
    Hero->AddGold(1); Open(Saved,2);
    Check(Hero->Gold == 0 && Hero->PaidPurchases == 1, TEXT("exactly 40 charged once"));
    Hero->AddGold(400);
    Open(Other,2); Open(Chest(0,12),2); Open(Chest(0,13),2);
    Check(Hero->PaidPurchases == 4 && Hero->Gold == 80, TEXT("floor ladder charges 40 80 120 120"));
    const int32 Wallet = Hero->Gold;
    Open(Chest(2,4,1,true),1);
    Check(Hero->Gold == Wallet && Hero->PaidPurchases == 4 && Hero->bChestMastery, TEXT("guardian grants mastery with a free circuit"));
    Hero->ResetFloorRewards();
    Check(Hero->PaidPurchases == 0 && Hero->Gold == Wallet && Hero->QuoteChest(0,441,2,1,false).Prices[2] == 40, TEXT("floor keeps wallet and resets price"));
    auto* Final = Chest(2,4,3,true);
    const int32 BeforeRank = Hero->Advance;
    int32 Calls = 0;
    Final->OnLootCollected.AddLambda([&Calls](){ ++Calls; });
    if (Final->NeedsReplacement(Hero)) Final->SelectReplacement(0);
    Final->Interact(Hero); Final->Tick(.44f);
    Check(Calls == 0 && Hero->Advance == BeforeRank && Hero->Gold == Wallet && Final->IsRewardGranted(), TEXT("third guardian grants a free circuit before the independent final arena"));
    Final->Tick(1.05f);
    Check(Calls == 1, TEXT("boss advances exactly once after animation"));
    auto* AtDoor = Chest(0,19);
    Hero->SetActorLocation(Origin); Hero->NearbyChest = AtDoor; AtDoor->Preview(Hero);
    Hero->SetActorLocation(Origin+FVector(700,0,0)); Hero->TrackNearbyChest();
    Check(AtDoor->GetPrice()==0,TEXT("walking out of interaction range resets the selection"));
    Hero->SetActorLocation(Origin); AtDoor->Destroy();
    auto* Abandoned = Chest(0); Abandoned->Interact(Hero); Abandoned->Destroy();
    Check(!Hero->PendingChest.IsValid() && Hero->Gold == Wallet, TEXT("destroyed pending chest releases transaction"));
}
void ARogueliteRouteVerification::TestBlades()
{
    for (int32 Rank = 0; Rank <= 2; ++Rank)
    {
        Build(ERogueRoute::Sweep,Rank);
        auto* A = Foe(ERogueliteEnemyType::Bulwark,{110,-55,0});
        Hero->Stamina = 5; Swing();
        Check(Hero->RouteTriggers == 0 && Hero->Stamina == 5, TEXT("one direct blade contact earns zero"));
        auto* B = Foe(ERogueliteEnemyType::Bulwark,{120,60,0});
        Swing();
        const float Expected = Rank == 1 ? 8 : 4;
        Check(Hero->RouteTriggers == 1 && Hero->Stamina == 5+Expected, TEXT("two direct contacts refund once at recovery"));
        Check(Hero->GetRouteUses() == 1 && Hero->GetCombatFeedback().Contains(TEXT("体力 +")),
            TEXT("sweep counts and displays restored stamina at recovery"));
        auto* Boss = Foe(ERogueliteEnemyType::Guard,{140,0,0}); Swing();
        Check(Hero->RouteTriggers == 2 && Hero->Stamina == 5+2*Expected && FMath::IsNearlyEqual(Boss->GetSlowFraction(),Rank==2?.10f:0.f), TEXT("third foe does not multiply refund; guardians take forty percent slow"));
        Check(Rank != 2 || (A->GetSlowFraction()==.25f && B->GetSlowFraction()==.25f && FMath::IsNearlyEqual(A->SlowUntil-float(GetWorld()->GetTimeSeconds()),.8f,.001f)), TEXT("suppression slows surviving ordinary contacts"));
        Hero->Stamina = Hero->GetMaxStamina();
        Swing();
        Check(Hero->GetRouteTriggers() == 3 && Hero->GetRouteUses() == 2 && Hero->LastRefund == 0.f,
            TEXT("a full bar can trigger Sweep or suppression but cannot restore more stamina"));
        ClearFoes();
    }
    Build(ERogueRoute::Sweep,0); Hero->bChestMastery = true; Hero->WideBladeSwings = 2;
    Foe(ERogueliteEnemyType::Bulwark,{105,85,0}); auto* Far=Foe(ERogueliteEnemyType::Bulwark,{600,0,0});
    const float Hp=Far->GetHealth(); Swing();
    Check(Far->GetHealth()<Hp && !Hero->RouteTriggers, TEXT("far sword wave deals damage without counting for sweep"));
    ClearFoes();
    for (int32 Rank = 0; Rank <= 2; ++Rank)
    {
        Build(ERogueRoute::Stab,Rank);
        auto* A=Foe(ERogueliteEnemyType::Bulwark,{105,0,0});
        Swing(); Swing(); Swing();
        const float Cost=Rank==1 ? 36 : 42;
        Check(Hero->GetRouteDashCost()==Cost && Hero->RouteTriggers==1, TEXT("three physical knife contacts grant discount"));
        Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Hero->Stamina = Cost-1; Hero->Dash();
        Check(!Hero->IsDashing() && Hero->GetRouteUses()==0 && Hero->GetRouteDashCost()==Cost,
            TEXT("an unaffordable dodge does not consume a triple"));
        Hero->Stamina = 80; Hero->Dash();
        Check(Hero->IsDashing() && Hero->Stamina==80-Cost && Hero->GetRouteDashCost()==50, TEXT("discounted dash spends exact cost once"));
        Hero->Dash();
        Check(Hero->GetRouteUses()==1 && Hero->GetCombatFeedback().Contains(TEXT("连刺闪避")),
            TEXT("only a successful Stab discount counts, even on repeated dash input"));
        Hero->FinishDashMovement(.20f);
        const float Beyond=Hero->GetSwordRange()+A->GetCapsuleComponent()->GetScaledCapsuleRadius()+10;
        A->SetActorLocation(Origin+FVector(Beyond,0,0));
        const float Before = A->GetHealth(); Swing(); Swing();
        Check(FMath::IsNearlyEqual(Before-A->GetHealth(), Rank==2 ? 5.f : 0.f),TEXT("pursuit reaches extra twenty cm on next thrust only"));
        A->SetActorLocation(Origin+FVector(105,0,0)); Swing(); Swing();
        A->SetActorLocation(Origin+FVector(390,0,0)); Swing();
        A->SetActorLocation(Origin+FVector(105,0,0)); Swing();
        Check(Hero->StabContacts==1,TEXT("whiff breaks three-hit chain"));
        Hero->ContactTime-=.41f; Swing();
        Check(Hero->StabContacts==1,TEXT("contact gap beyond .40 restarts chain"));
        Hero->ReadyUntil=GetWorld()->GetTimeSeconds()-.1f;
        Check(Hero->GetRouteDashCost()==50,TEXT("expired discount restores normal dash price"));
        Hero->EquipWeapon(0);
        Check(!Hero->ActiveRoute() && !Hero->StabContacts && Hero->ReadyUntil<0,TEXT("off-route weapon clears pending stab state"));
        ClearFoes();
    }
    // A previously earned knife discount is cleared by swapping family.
    // A clasp earned with that greatsword can still pay for a dodge, but it
    // must never redeem the stale route opportunity.
    Build(ERogueRoute::Stab,0);
    Foe(ERogueliteEnemyType::Bulwark,{105,0,0});
    Swing(); Swing(); Swing();
    Hero->EquipWeapon(0);
    Hero->GrantRelic(0);
    Foe(ERogueliteEnemyType::Bulwark,{110,65,0});
    Swing();
    Hero->EquipWeapon(1);
    Check(Hero->GetRouteTriggers()==1 && Hero->GetRouteDashCost()==45,TEXT("replacing a knife discount with a clasp leaves only the relic price"));
    Hero->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    Hero->Stamina=80;
    Hero->Dash();
    Check(Hero->Stamina==35 && !Hero->GetRouteUses(),TEXT("a relic-only discount never counts as a Stab use"));
    Hero->FinishDashMovement(.20f);
    ClearFoes();
#if WITH_EDITOR
    // Isolate visible blade contact, lateral placement and cover against the same enemy.
    Build(ERogueRoute::Stab,2);
    auto* Patrol=Foe(ERogueliteEnemyType::Grunt,{115,0,0});
    const float StartHP=Patrol->GetHealth();
    Swing();
    Check(FMath::IsNearlyEqual(StartHP-Patrol->GetHealth(),5.f),TEXT("stationary frontal knife tip contacts patrol capsule"));
    Hero->SetActorLocation(Origin+FVector(0,38,0));
    Swing();
    Check(FMath::IsNearlyEqual(StartHP-Patrol->GetHealth(),10.f),TEXT("lateral close knife contact reaches the same patrol"));
    Hero->SetActorLocation(Origin);
    auto* Wall=GetWorld()->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Wall);
    Wall->SetRootComponent(Box); Box->SetBoxExtent(FVector(4,90,145));
    Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Box->SetCollisionResponseToAllChannels(ECR_Block);
    Box->RegisterComponent(); Wall->SetActorLocation(Origin+FVector(60,0,0));
    const float OccludedHP=Patrol->GetHealth();
    Swing();
    Check(Patrol->GetHealth()==OccludedHP && !Hero->StabContacts,TEXT("intervening wall blocks knife contact and resets chain"));
    Build(ERogueRoute::Precision,1);
    Hero->BeginManualAim(); Hero->RifleShot(Patrol->GetHeadAimPoint());
    Check(Patrol->GetHealth()==OccludedHP && !Hero->RouteTriggers && Hero->ReadyUntil<0,TEXT("occluded aimed headshot grants zero damage and zero reload coupons"));
    Wall->Destroy(); ClearFoes();
    Build(ERogueRoute::Stab,2);
    auto* Beyond=Foe(ERogueliteEnemyType::Grunt,{138,0,0});
    Beyond->SetActorLocation(Origin+FVector(148+Beyond->GetCapsuleComponent()->GetScaledCapsuleRadius(),0,0));
    Hero->FollowUntil=GetWorld()->GetTimeSeconds()-.01f;
    const float OutHP=Beyond->GetHealth(); Swing();
    Check(Beyond->GetHealth()==OutHP && Hero->CurrentThrustBonus==0,TEXT("expired pursuit restores base reach before the next thrust"));
    ClearFoes();
#endif
    Build(ERogueRoute::Stab,2);
    auto* Light=Foe(ERogueliteEnemyType::RuinsMite,{100,0,0});
    Light->Configure(ERogueliteEnemyType::RuinsMite,1.f);
    Check(Light->GetHealth() == 16.f && Hero->GrantCircuit(12, 2) && FMath::IsNearlyEqual(Hero->GetWeaponDamage(), 5.6f),
        TEXT("a full-strength mite and rank-II sharpening set up a lethal third thrust"));
    Swing(); Swing();
    Check(FMath::IsNearlyEqual(Light->GetHealth(), 4.8f, .01f) && Hero->GetRouteDashCost() == 50 && Hero->RouteTriggers == 0,
        TEXT("two physical 5.6 hits leave a living target and no early discount"));
    Swing();
    Check(!Light->IsAlive() && Hero->GetRouteDashCost() == 42 && Hero->RouteTriggers == 1,
        TEXT("the third killing contact on a 16 HP mite still grants one discount"));
    Hero->GrantCircuit(13,2);
    const auto Filtered=Hero->QuoteChest(0,441,1,6,false);
    Check(Filtered.Count==3 && !Hero->GetCircuitRank(Filtered.Choices[0]) && !Hero->GetCircuitRank(Filtered.Choices[1]) &&
        !Hero->GetCircuitRank(Filtered.Choices[2]),TEXT("capped damage and speed circuits filtered from effective supply"));
    ClearFoes();
}
void ARogueliteRouteVerification::TestGuns()
{
    for (int32 Rank=0; Rank<=2; ++Rank)
    {
        Build(ERogueRoute::Precision,Rank);
        auto* A=Foe(ERogueliteEnemyType::Bulwark,{500,0,0});
        Hero->RifleShot(A->GetHeadAimPoint());
        Check(!Hero->RouteTriggers,TEXT("unaimed headshot earns no reload coupon"));
        Hero->BeginManualAim(); Hero->RifleShot(A->GetActorLocation());
        Check(!Hero->RouteTriggers,TEXT("aimed body shot earns no reload coupon"));
        Hero->RifleShot(A->GetHeadAimPoint());
        Check(Hero->RouteTriggers==1,TEXT("first direct aimed headshot earns coupon"));
        Hero->MagazineAmmo=0;
        Check(Hero->GetPrecisionReadySeconds()>2.9f && !Hero->GetRouteUses(),TEXT("the prompt shows a live manual reload opportunity"));
        Hero->ReloadWeapon(false);
        Check(Hero->ReloadRemaining==Hero->MagazineReloadTime && !Hero->bEnhancedReload,TEXT("empty automatic reload costs full time"));
        Check(!Hero->IsEnhancedReload() && !Hero->GetPrecisionReadySeconds(),TEXT("automatic reload hides the manual prompt"));
        Hero->TickResources(2);
        Check(!Hero->GetRouteUses() && !Hero->GetPrecisionReadySeconds(),TEXT("a full magazine cannot spend an active window"));
        Hero->MagazineAmmo=4; Hero->ReloadWeapon();
        Check(Hero->IsEnhancedReload() && !Hero->GetRouteUses() && !Hero->GetPrecisionReadySeconds(),
            TEXT("starting a fast reload is not completing it"));
        const float Scale=Rank==1?.70f:.85f;
        Check(FMath::IsNearlyEqual(Hero->ReloadRemaining,Hero->MagazineReloadTime*Scale),TEXT("manual reload spends accurate precision scale"));
        Hero->Shield = 4;
        Hero->ReceiveEnemyHit(2);
        Hero->ShieldPerSecond = 0;
        Hero->TickResources(2);
        Check(Hero->Shield==(Rank==2?3:2),TEXT("equipment gives shield only at reload completion"));
        Check(Hero->GetRouteUses()==1 && !Hero->IsEnhancedReload() && Hero->GetCombatLedger().Contains(TEXT("快装完成 1 次")),
            TEXT("one completed fast reload is recorded even without the shield upgrade"));
        Check(Hero->GetRouteShieldRestored() == (Rank == 2 ? 1.f : 0.f) && Hero->GetPassiveShieldRestored() == 0,
            TEXT("precision reload refund is counted separately from passive shield after a real hit"));
        if (Rank==2)
        {
            Hero->RifleShot(A->GetHeadAimPoint()); Hero->MagazineAmmo=3; Hero->ReloadWeapon(); Hero->TickResources(2);
            Check(Hero->Shield==3,TEXT("shield refund has an eight-second cooldown"));
            Hero->RouteCooldownUntil=-1; Hero->RifleShot(A->GetHeadAimPoint()); Hero->MagazineAmmo=3; Hero->ReloadWeapon(); Hero->EquipWeapon(5); Hero->TickResources(2);
            Check(Hero->Shield==3 && !Hero->bEnhancedReload,TEXT("switch cancels reload without shield refund"));
            Check(Hero->GetRouteTriggers()==3 && Hero->GetRouteUses()==2 && Hero->GetRouteShieldRestored()==1.f,
                TEXT("equipment cooldown permits a second fast reload, while a cancelled third one gives no credit"));
        }
        ClearFoes();
    }
    Build(ERogueRoute::Precision,0);
    Hero->GrantVariant(5,1);
    auto* Front=Foe(ERogueliteEnemyType::Bulwark,{340,0,0});
    auto* Back=Foe(ERogueliteEnemyType::Bulwark,{670,0,0});
    Hero->bChestMastery=true; Hero->BeginManualAim();
    const float BackHealth=Back->GetHealth();
    Hero->RifleShot(Front->GetActorLocation());
    Check(Back->GetHealth()<BackHealth && !Hero->RouteTriggers,TEXT("piercing a second enemy never converts a first-target body shot"));
    auto* Side=Foe(ERogueliteEnemyType::Bulwark,{350,170,0});
    const float SideHealth=Side->GetHealth();
    for(int32 I=0;I<4;++I) Hero->RifleShot(Front->GetActorLocation());
    Check(Side->GetHealth()<SideHealth && !Hero->RouteTriggers,TEXT("fifth-shot ricochet cannot grant aimed headshot status"));
    Hero->ReadyUntil=GetWorld()->GetTimeSeconds()-.1f;
    Hero->MagazineAmmo=3; Hero->ReloadWeapon(); Check(!Hero->bEnhancedReload,TEXT("expired headshot coupon does not accelerate reload"));
    ClearFoes();
    for(int32 Rank=0;Rank<=2;++Rank)
    {
        Build(ERogueRoute::Skirmish,Rank);
        auto* A=Foe(ERogueliteEnemyType::Bulwark,{860,0,0});
        for(int32 I=0;I<4;++I) Hero->RifleShot(A->GetActorLocation());
        Check(Hero->NearShotTimes.IsEmpty() && !Hero->RouteTriggers,TEXT("beyond seven metres four hits do not count"));
        A->SetActorLocation(Origin+FVector(480,0,0));
        for(int32 I=0;I<3;++I) Hero->RifleShot(A->GetActorLocation());
        Check(Hero->NearShotTimes.Num()==3 && !Hero->RouteTriggers,TEXT("three close shots cannot trigger speed"));
        Hero->MagazineAmmo=3; Hero->ReloadWeapon(); Hero->TickResources(2);
        Check(Hero->NearShotTimes.IsEmpty(),TEXT("reload clears magazine hit count"));
        for(int32 I=0;I<4;++I) Hero->RifleShot(A->GetActorLocation());
        const float Now=GetWorld()->GetTimeSeconds();
        Check(Hero->RouteTriggers==1 && FMath::IsNearlyEqual(Hero->SpeedUntil-Now,Rank==1?2.f:1.2f,.001f),TEXT("four successive direct hits grant configured speed duration"));
        Check(Rank!=2 || (A->GetSlowFraction()==.25f && FMath::IsNearlyEqual(A->SlowUntil-Now,1.f,.001f)),TEXT("fourth hit slows its surviving target for one second"));
        auto* Move=Hero->GetCharacterMovement(); Move->SetMovementMode(MOVE_Walking);
        Check(FMath::IsNearlyEqual(Move->GetMaxSpeed(),Move->MaxWalkSpeed*1.15f),TEXT("ground walk speed increases fifteen percent"));
        Move->SetMovementMode(MOVE_Falling);
        Check(FMath::IsNearlyEqual(Move->GetMaxSpeed(),Move->MaxWalkSpeed),TEXT("air speed keeps original maximum"));
        Check(!Hero->GetRouteUses(),TEXT("reading the speed limit without moving never consumes a speed opportunity"));
        Hero->RifleShot(A->GetActorLocation());
        Check(Hero->NearShotTimes.IsEmpty(),TEXT("shots during cooldown do not enter rolling window"));
        Hero->EquipWeapon(3); Hero->EquipWeapon(4);
        Check(Hero->NearShotTimes.IsEmpty() && Hero->RouteCooldownUntil>Now && Hero->GetGroundSpeedBonus()==0,TEXT("cooldown cannot prebank hits and survives swapping"));
        ClearFoes();
    }
    Build(ERogueRoute::Skirmish,2);
    auto* Boss=Foe(ERogueliteEnemyType::Guard,{450,0,0});
    Hero->OnDirectShot(Boss,false,700.01f);
    Check(Hero->NearShotTimes.IsEmpty(),TEXT("outer edge of seven metre boundary excluded"));
    Hero->OnDirectShot(Boss,false,700.f); Hero->NearShotTimes[0]-=.81f;
    for(int32 I=0;I<3;++I) Hero->OnDirectShot(Boss,false,700.f);
    Check(!Hero->RouteTriggers && Hero->NearShotTimes.Num()==3,TEXT("expired first shot cannot complete the rolling window"));
    Hero->OnDirectShot(Boss,false,700.f);
    Check(Hero->RouteTriggers==1 && FMath::IsNearlyEqual(Boss->GetSlowFraction(),.1f),TEXT("exact boundary qualifies with reduced boss slow"));
    ClearFoes();
}
#if WITH_EDITOR
void ARogueliteRouteVerification::TickKnifeViews()
{
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Mode) return;
    const float Now = GetWorld()->GetTimeSeconds();
    const TCHAR* Names[] = {TEXT("KnifeFront"), TEXT("KnifeStrafe"), TEXT("KnifeCover")};
    auto Key = [&](FKey Code, bool Down)
    {
        PC->PlayerInput->InputKey(FInputKeyEventArgs(nullptr, FInputDeviceId::CreateFromInternalId(0), Code,
            Down ? IE_Pressed : IE_Released, Down ? 1.f : 0.f, false, FPlatformTime::Cycles64()));
    };
    if (Stage == 0)
    {
        if (!FParse::Value(FCommandLine::Get(), TEXT("capturefolder="), KnifeCaptureDirectory))
        {
            UE_LOG(LogTemp, Error, TEXT("KNIFE_VIEWS requires -capturefolder"));
            SetActorTickEnabled(false); FPlatformMisc::RequestExitWithStatus(false, 1); return;
        }
        if (!Mode->IsRunStarted()) PC->StartGame(ERogueliteRole::Swordfighter);
        GetWorldTimerManager().ClearAllTimersForObject(Mode);
        IFileManager::Get().MakeDirectory(*KnifeCaptureDirectory, true);
        Origin = FVector(0,-190,92);
        Hero->EquipWeapon(1);
        Hero->SetActorLocation(Origin, false, nullptr, ETeleportType::TeleportPhysics);
        AddTickPrerequisiteActor(Hero);
        auto* Enemy = Foe(ERogueliteEnemyType::Grunt, FVector(132,0,-30));
        Enemy->Configure(ERogueliteEnemyType::Grunt,1.f);
        Enemy->SetActorRotation(FRotator(0,180,0));
        const FVector Eye = Origin + FVector(185,-445,103);
        auto* Camera = GetWorld()->SpawnActor<ACameraActor>(Eye,(Origin+FVector(64,0,-5)-Eye).Rotation());
        Camera->GetCameraComponent()->SetFieldOfView(49);
        PC->SetViewTarget(Camera);
        Stage = 1;
    }
    auto* Enemy = Foes[0].Get();
    if (!Enemy) { SetActorTickEnabled(false); FPlatformMisc::RequestExitWithStatus(false, 1); return; }
    if (Stage == 1)
    {
        Hero->GetCharacterMovement()->StopMovementImmediately();
        Hero->SetActorLocation(Origin + (KnifeCase == 1 ? FVector(16,-32,0) : FVector::ZeroVector), false, nullptr, ETeleportType::TeleportPhysics);
        Hero->SetActorRotation(FRotator::ZeroRotator);
        PC->SetControlRotation(FRotator::ZeroRotator);
        if (KnifeCase == 2)
        {
            auto* Wall=GetWorld()->SpawnActor<AStaticMeshActor>(Origin + FVector(65,0,-4), FRotator::ZeroRotator);
            auto* Mesh=Wall->GetStaticMeshComponent();
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
            Mesh->SetWorldScale3D(FVector(.20,.69,1.80));
            Mesh->SetCollisionProfileName(TEXT("BlockAll"));
        }
        Wake = Now + .5; Stage = 2;
    }
    if (Stage == 2 && Now >= Wake)
    {
        if (KnifeCase == 1) Key(EKeys::D,true);
        Wake = Now + (KnifeCase == 1 ? .12 : .04); Stage = 3;
    }
    if (Stage == 3 && Now >= Wake)
    {
        BeforeKnifeHit = Enemy->GetHealth();
        Key(EKeys::LeftMouseButton,true);
        Wake=Now+.8; Stage=4; return;
    }
    if (Stage == 4)
    {
        Key(EKeys::LeftMouseButton,false);
        const float Phase = Hero->GetSwordCyclePhase();
        if (Phase < .35f)
        {
            if (Now > Wake) { UE_LOG(LogTemp, Error, TEXT("KNIFE_VIEWS missed attack window")); SetActorTickEnabled(false); FPlatformMisc::RequestExitWithStatus(false,1); }
            return;
        }
        // Intersect the actual thrust ray with the horizontal cross section of the target capsule.
        const FVector Offset=Enemy->GetActorLocation()-Hero->GetActorLocation();
        const float Bearing=FMath::FindDeltaAngleDegrees(Hero->SwordAttackDirection.Rotation().Yaw,Offset.Rotation().Yaw);
        const FVector Ray=Hero->SwordAttackDirection.RotateAngleAxis(FMath::Clamp(Bearing,-Hero->SwingHalfAngle, Hero->SwingHalfAngle),FVector::UpVector);
        const float Along=FVector::DotProduct(Offset,Ray);
        const auto* Capsule=Enemy->GetCapsuleComponent();
        const float Radius=Capsule->GetScaledCapsuleRadius();
        const float Height=FMath::Abs(Hero->SwordPivot->GetComponentLocation().Z-Enemy->GetActorLocation().Z);
        const float CapOffset=FMath::Max(0.f, Height-(Capsule->GetScaledCapsuleHalfHeight()-Radius));
        const float Discriminant=Radius*Radius-CapOffset*CapOffset-FMath::Max(0.f,float(Offset.SizeSquared2D())-Along*Along);
        const float Edge=Discriminant>=0 ? Along-FMath::Sqrt(Discriminant) : MAX_flt;
        const float Length=Hero->GetSwordRange();
        const bool Sight=Hero->HasLineOfSightTo(Enemy);
        const float Damage=BeforeKnifeHit-Enemy->GetHealth();
        const float Speed=Hero->GetVelocity().Size2D();
        const bool Pass=Edge>0 && Edge<=Length && Sight==(KnifeCase!=2) && FMath::IsNearlyEqual(Damage,KnifeCase==2?0.f:5.f) && (KnifeCase!=1 || Speed>50);
        Check(Pass,TEXT("knife view physical result"));
        UE_LOG(LogTemp, Display,TEXT("KNIFE_VIEWS case=%s actor=%u length_cm=%.2f capsule_radius_cm=%.2f center_cm=%.2f edge_cm=%.2f tip_past_edge_cm=%.2f moving_cms=%.2f los=%d damage=%.1f hp_before=%.1f hp_after=%.1f phase=%.3f pass=%d"),
            Names[KnifeCase],Enemy->GetUniqueID(),Length,Radius,Offset.Size2D(),Edge,Length-Edge,Speed,Sight,Damage,BeforeKnifeHit,Enemy->GetHealth(),Phase,Pass);
        FScreenshotRequest::RequestScreenshot(KnifeCaptureDirectory / (FString(Names[KnifeCase])+TEXT(".png")),false,false);
        if (KnifeCase==1) Key(EKeys::D,false);
        Wake=Now+.55; Stage=5; return;
    }
    if (Stage==5 && Now>=Wake && !FScreenshotRequest::IsScreenshotRequested())
    {
        if (++KnifeCase<3) { Stage=1; return; }
        UE_LOG(LogTemp,Display,TEXT("KNIFE_VIEWS COMPLETE failures=%d"),Errors);
        SetActorTickEnabled(false); FPlatformMisc::RequestExitWithStatus(false,Errors?1:0);
    }
}
#endif
void ARogueliteRouteVerification::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PC=Cast<ARoguelitePlayerController>(UGameplayStatics::GetPlayerController(this,0));
    Hero=PC?Cast<ARoguelitePlayerCharacter>(PC->GetPawn()):nullptr;
    if(!Hero || !PC->PlayerInput) return;
#if WITH_EDITOR
    if (FParse::Param(FCommandLine::Get(),TEXT("v6knifeviews"))) { TickKnifeViews(); return; }
#endif
    if(ReturningToMenu)
    {
        Check(Hero->Gold==0 && Hero->Route==ERogueRoute::None && !Hero->PendingChest.IsValid(),TEXT("return to menu during opening cannot charge next run"));
        UE_LOG(LogTemp,Display,TEXT("ROUTE_V6 COMPLETE failures=%d"),Errors);
        FPlatformMisc::RequestExitWithStatus(false,Errors?1:0); SetActorTickEnabled(false); return;
    }
    auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if(!Mode) return;
    if(Stage==0)
    {
        if(!Mode->IsRunStarted()) PC->StartGame(ERogueliteRole::Swordfighter);
        GetWorldTimerManager().ClearAllTimersForObject(Mode);
        TestEconomy(); TestBlades(); TestGuns();
        // Keep currency dropped by the physical kill fixture outside pickup range.
        Origin += FVector(0,4000,0);
        Build(ERogueRoute::Sweep,1);
        Hero->Gold=40; Waiting=Chest(0); Waiting->Preview(Hero); Waiting->Preview(Hero); Waiting->Interact(Hero);
        Waiting->Tick(.40f); PC->ShowPauseMenu();
        Wake=FPlatformTime::Seconds()+.6; Stage=1; return;
    }
    if(Stage==1 && FPlatformTime::Seconds()>=Wake)
    {
        Check(PC->IsPaused() && Waiting.IsValid() && !Waiting->IsRewardGranted() && Hero->Gold==40,TEXT("pause before .44 freezes payment and reward"));
        PC->ResumeGame(); Stage=2; return;
    }
    if(Stage==2 && Waiting.IsValid() && Waiting->IsRewardGranted())
    {
        Check(Hero->Gold==0 && Hero->PaidPurchases==1,TEXT("resume commits the paused purchase once"));
        Waiting->Destroy(); Waiting=Chest(0,13); Hero->AddGold(80); Waiting->Preview(Hero); Waiting->Preview(Hero); Waiting->Interact(Hero);
        ReturningToMenu=true; PC->ShowMainMenu();
        if (Waiting.IsValid()) Waiting->Tick(.46f);
        Check(Hero->Gold==80 && (!Waiting.IsValid() || !Waiting->IsRewardGranted()),TEXT("old-world transaction cannot charge after choosing main menu"));
        SetActorTickEnabled(false);
    }
}
