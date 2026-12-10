#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/SpringArmComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"

namespace
{
    void SnapJourneyCamera(ARoguelitePlayerCharacter& Hero)
    {
        // Camp and dungeon are far apart. Reset spring-arm history at the destination.
        if (auto* Arm = Hero.FindComponentByClass<USpringArmComponent>())
        {
            const bool PositionLag = Arm->bEnableCameraLag;
            const bool RotationLag = Arm->bEnableCameraRotationLag;
            Arm->bEnableCameraLag = Arm->bEnableCameraRotationLag = false;
            Arm->TickComponent(0, LEVELTICK_All, nullptr);
            Arm->bEnableCameraLag = PositionLag;
            Arm->bEnableCameraRotationLag = RotationLag;
        }
        if (auto* PC = Cast<APlayerController>(Hero.GetController()); PC && PC->PlayerCameraManager)
            PC->PlayerCameraManager->SetGameCameraCutThisFrame();
    }
}

URogueliteJourney* RogueJourney::Get(const UObject* Context)
{
    const UWorld* World = Context ? Context->GetWorld() : nullptr;
    return World && World->GetGameInstance() ? World->GetGameInstance()->GetSubsystem<URogueliteJourney>() : nullptr;
}

void URogueliteJourney::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    if (!GConfig || FParse::Param(FCommandLine::Get(), TEXT("p1verify"))) return;
    for (int32 ChosenRole = 0; ChosenRole < 2; ++ChosenRole)
    {
        int32 Value = 0;
        GConfig->GetInt(TEXT("Roguelite.OnboardingV1"), *FString::Printf(TEXT("Lessons%d"), ChosenRole), Value, GGameUserSettingsIni);
        Lessons[ChosenRole] = uint32(Value) & ((1u << 14) - 1);
    }
}

bool URogueliteJourney::HasLesson(ERogueliteRole ChosenRole, ERogueLesson Lesson) const
{
    return (Lessons[ChosenRole == ERogueliteRole::Gunner ? 1 : 0] & (1u << uint8(Lesson))) != 0;
}

void URogueliteJourney::CompleteLesson(ERogueliteRole ChosenRole, ERogueLesson Lesson)
{
    if (HasLesson(ChosenRole, Lesson)) return;
    const int32 Index = ChosenRole == ERogueliteRole::Gunner ? 1 : 0;
    Lessons[Index] |= 1u << uint8(Lesson);
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_LESSON role=%d lesson=%d"), Index, int32(Lesson));
    if (GConfig && !FParse::Param(FCommandLine::Get(), TEXT("p1verify")))
    {
        GConfig->SetInt(TEXT("Roguelite.OnboardingV1"), *FString::Printf(TEXT("Lessons%d"), Index), int32(Lessons[Index]), GGameUserSettingsIni);
        GConfig->Flush(false, GGameUserSettingsIni);
    }
}

void RogueJourney::Complete(const ARoguelitePlayerCharacter* Hero, ERogueLesson Lesson)
{
    const auto* Mode = Hero && Hero->GetWorld() ? Hero->GetWorld()->GetAuthGameMode<ARogueliteGameMode>() : nullptr;
    if (!Mode || !Mode->UsesJourneyFlow()) return;
    if (auto* Journey = Get(Hero)) Journey->CompleteLesson(Hero->GetRole(), Lesson);
}

FString RogueJourney::ResourceText(float Value)
{
    if (Value <= 0) return TEXT("0");
    if (Value < .1f) return TEXT("<0.1");
    return FMath::IsNearlyEqual(Value, FMath::RoundToFloat(Value), .001f)
        ? FString::Printf(TEXT("%.0f"), Value) : FString::Printf(TEXT("%.1f"), Value);
}

FString URogueliteJourney::GetHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode) const
{
    const auto Has = [&](ERogueLesson Lesson) { return HasLesson(Hero.GetRole(), Lesson); };
    if (Mode.IsInCamp())
    {
        if (!Has(ERogueLesson::Move)) return TEXT("WASD 走向练习靶 · 鼠标转动镜头");
        if (!Has(ERogueLesson::Hit)) return TEXT("靠近木色练习靶，左键攻击 · 命中显示实际伤害");
        if (!Has(ERogueLesson::Dash)) return TEXT("移动时按 Shift 闪避 · 留意体力消耗与恢复");
        if (Hero.GetRole() == ERogueliteRole::Gunner && !Has(ERogueLesson::Aim)) return TEXT("按住右键瞄准练习靶头部，再按左键射击");
        if (Hero.GetRole() == ERogueliteRole::Gunner && !Has(ERogueLesson::Reload)) return TEXT("射击后按 R 换弹 · 等待弹匣装填完成");
        return TEXT("走近金色石门按 E 出发 · 营地随时可以练习");
    }
    const auto* Dungeon = Mode.GetDungeon();
    if (!Dungeon || Dungeon->GetFloorNumber() != 1 || Mode.IsRunOver()) return FString();
    if (Hero.GetRoute() != ERogueRoute::None)
    {
        const auto Lesson = ERogueLesson(uint8(ERogueLesson::Sweep) + uint8(Hero.GetRoute()) - 1);
        if (!Has(Lesson))
        {
            switch (Hero.GetRoute())
            {
            case ERogueRoute::Sweep: return TEXT("试试横扫：用大剑或太刀同一挥命中两敌，收招回体力");
            case ERogueRoute::Stab: return TEXT("试试连刺：小刀连续命中同一目标三次，再接闪避");
            case ERogueRoute::Precision: return TEXT("试试精准：右键瞄准爆头，3 秒内按 R 加速换弹");
            case ERogueRoute::Skirmish: return TEXT("试试游击：冲锋枪近距离连续命中四发，再移动换位");
            default: break;
            }
        }
    }
    if (Dungeon->GetActiveRoomId() != INDEX_NONE)
    {
        if (!Has(ERogueLesson::AirCounter) && Dungeon->GetWaveNumber() >= 2)
            return TEXT("翼兽落点固定后侧移 · 等它落低收招，再用武器反击");
        if (!Has(ERogueLesson::Observe) && Dungeon->GetActiveRoomId() == 1 && Dungeon->GetWaveNumber() == 1) return TEXT("先看射手的射线 · 绕石柱接近，等收招再出手");
        return FString();
    }
    if (Hero.GetRoute() == ERogueRoute::None && !Has(ERogueLesson::ChooseRoute))
        return Dungeon->GetClearedMainRooms() ? TEXT("清场后找银箱 · F 比较两条路线，E 免费领取")
            : TEXT("门外观察敌人 · 进房后封门，利用石柱挡住射线");
    if (!Has(ERogueLesson::Map)) return TEXT("Tab 查看地图 · 金色主路，青绿支路可绕行后汇合");
    if (!Hero.GetAdvance() && !Has(ERogueLesson::ChooseAdvance)) return TEXT("下一只银箱选择进阶 · 强化已选路线，免费二选一");
    return FString();
}

void ARogueliteCampStation::Initialize(int32 InKind)
{
    Kind = InKind;
    SetTint(Kind == 2 ? FLinearColor(.95f,.62f,.12f) : Kind == 0 ? FLinearColor(.3f,.72f,.7f) : FLinearColor(.4f,.55f,.95f));
    Visual->SetWorldScale3D(Kind == 2 ? FVector(1.1f, 1.1f, 1.8f) : FVector(1.2f, 1.2f, .8f));
}

bool ARogueliteCampStation::CanInteract() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    return Mode && Mode->IsInCamp();
}

FString ARogueliteCampStation::GetPrompt() const
{
    return Kind == 2 ? TEXT("E  前往石门遗迹 · 开始正式冒险") : Kind == 0 ? TEXT("E  选择剑士 · 大剑练习") : TEXT("E  选择枪手 · 手枪练习");
}

void ARogueliteCampStation::Interact(ARoguelitePlayerCharacter* Player)
{
    if (!CanInteract() || !Player || Player->IsDead()) return;
    auto* PC = Cast<ARoguelitePlayerController>(Player->GetController());
    if (!PC || !PC->IsGameplayInputAllowed() || FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 275) return;
    if (Kind == 2) PC->DepartCamp();
    else
    {
        Player->SetRole(Kind == 0 ? ERogueliteRole::Swordfighter : ERogueliteRole::Gunner);
        Player->SetRunActive(true);
        PC->SelectMenuRole(Player->GetRole());
        if (auto* Journey = RogueJourney::Get(this)) Journey->CampRole = Player->GetRole();
        Player->SetStatusMessage(Player->GetRoleLabel() + TEXT(" · 已准备好，练习后走向金色石门"));
    }
}

ARogueliteCamp::ARogueliteCamp() { PrimaryActorTick.bCanEverTick = true; }

void ARogueliteCamp::Box(FVector Offset, FVector Size, FLinearColor Tint)
{
    auto* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(Origin() + Offset, FRotator::ZeroRotator);
    if (!Actor) return;
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetWorldScale3D(Size / 100);
    Mesh->SetCanEverAffectNavigation(false);
    if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint")))
    {
        auto* Instance = UMaterialInstanceDynamic::Create(Material, Mesh);
        Instance->SetVectorParameterValue(TEXT("Tint"), Tint);
        Mesh->SetMaterial(0, Instance);
    }
    Props.Add(Actor);
}

void ARogueliteCamp::BeginPlay()
{
    Super::BeginPlay();
    Box(FVector(0,0,-45), FVector(2700,2400,90), FLinearColor(.17f,.24f,.25f));
    for (int32 Sign : {-1,1})
    {
        Box(FVector(0,Sign*1180,130), FVector(2700,60,260), FLinearColor(.26f,.32f,.32f));
        Box(FVector(Sign*1320,0,130), FVector(60,2400,260), FLinearColor(.26f,.32f,.32f));
        Box(FVector(1040,Sign*190,200), FVector(100,100,400), FLinearColor(.42f,.40f,.26f));
    }
    Box(FVector(1040,0,425), FVector(100,480,70), FLinearColor(.8f,.6f,.2f));
    for (int32 Index = 0; Index < 7; ++Index)
        Box(FVector(-650+Index*240,0,2), FVector(160,200,4), FLinearColor(.38f,.39f,.3f));
    const FVector Stations[] = {FVector(-150,-480,50), FVector(-150,480,50), FVector(1040,0,90)};
    for (int32 Index=0; Index<3; ++Index)
        if (auto* Station = GetWorld()->SpawnActor<ARogueliteCampStation>(Origin()+Stations[Index], FRotator::ZeroRotator))
        { Station->Initialize(Index); Props.Add(Station); }
    for (int32 Index=0; Index<2; ++Index)
    {
        auto* Display = GetWorld()->SpawnActor<AStaticMeshActor>(Origin()+Stations[Index]+FVector(0,0,55), FRotator(0,90,0));
        if (!Display) continue;
        auto* Mesh = Display->GetStaticMeshComponent();
        Mesh->SetMobility(EComponentMobility::Movable);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Index==0 ? TEXT("/Game/Roguelite/V3/SM_Greatsword.SM_Greatsword") : TEXT("/Game/Roguelite/V3/SM_Pistol.SM_Pistol")));
        Props.Add(Display);
    }
    for (int32 Sign : {-1,1})
        if (auto* Dummy = GetWorld()->SpawnActor<ARogueliteEnemy>(Origin()+FVector(150,Sign*85,95), FRotator(0,180,0)))
        { Dummy->ConfigureTrainingDummy(); Props.Add(Dummy); }
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_CAMP built props=%d"), Props.Num());
}

void ARogueliteCamp::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Hero || !Mode || !Mode->IsInCamp() || GetWorld()->IsPaused()) return;
    if (Hero->GetVelocity().Size2D() > 100) RogueJourney::Complete(Hero, ERogueLesson::Move);
    // Guard against unusual physics launches without turning practice into a death trap.
    const FVector Delta = Hero->GetActorLocation() - Origin();
    if (FMath::Abs(Delta.X) > 1500 || FMath::Abs(Delta.Y) > 1350 || Delta.Z < -100)
    { Hero->GetCharacterMovement()->StopMovementImmediately(); Hero->SetActorLocation(Arrival(), false, nullptr, ETeleportType::TeleportPhysics); }
}

void ARogueliteCamp::EndPlay(const EEndPlayReason::Type Reason)
{
    for (AActor* Prop : Props) if (IsValid(Prop)) Prop->Destroy();
    Props.Empty();
    Super::EndPlay(Reason);
}

void ARogueliteEnemy::ConfigureTrainingDummy()
{
    Configure(ERogueliteEnemyType::Grunt);
    bTrainingDummy = true;
    if (auto* AI = Cast<AAIController>(GetController())) AI->StopMovement();
    GetCharacterMovement()->DisableMovement();
    for (auto& Tint : PartTints) Tint = FLinearColor(.65f,.4f,.16f);
    // A warm wood tint distinguishes the passive practice target from a live foe.
    for (UStaticMeshComponent* Part : VisualParts)
        if (Part)
            if (auto* Material = Part->CreateAndSetMaterialInstanceDynamic(0))
                Material->SetVectorParameterValue(TEXT("Tint"), FLinearColor(.65f,.4f,.16f));
}

void ARogueliteGameMode::EnterCamp(ERogueliteRole ChosenRole)
{
    if (bRunStarted || bRunOver || bInCamp) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero) return;
    Camp = GetWorld()->SpawnActor<ARogueliteCamp>();
    if (!Camp) return;
    bJourneyFlow = bInCamp = true;
    Hero->SetRole(ChosenRole);
    Hero->SetRunActive(true);
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocation(ARogueliteCamp::Arrival(), false, nullptr, ETeleportType::TeleportPhysics);
    Hero->SetActorRotation(FRotator::ZeroRotator);
    if (auto* PC = Cast<APlayerController>(Hero->GetController())) PC->SetControlRotation(FRotator(-15,0,0));
    SnapJourneyCamera(*Hero);
    if (auto* Journey = RogueJourney::Get(this)) Journey->CampRole = ChosenRole;
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_CAMP entered role=%d"), int32(ChosenRole));
}

void ARogueliteGameMode::LeaveCamp()
{
    if (!bInCamp || bRunStarted || bRunOver) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero) return;
    const auto ChosenRole = Hero->GetRole();
    Hero->SetRunActive(false);
    bInCamp = false;
    if (Camp) Camp->Destroy();
    Camp = nullptr;
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocation(FVector(0,-200,100), false, nullptr, ETeleportType::TeleportPhysics);
    if (auto* PC = Cast<APlayerController>(Hero->GetController())) PC->SetControlRotation(FRotator(-28,0,0));
    SnapJourneyCamera(*Hero);
    StartRun(ChosenRole);
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_DEPART role=%d"), int32(ChosenRole));
}

void ARoguelitePlayerController::BeginAdventure()
{
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (!Mode || Mode->IsRunStarted() || Mode->IsInCamp()) return;
    Mode->EnterCamp(SelectedMenuRole);
    if (!Mode->IsInCamp()) return;
    SetPause(false);
    SetMenuScreen(ERogueliteMenuScreen::None);
}

void ARoguelitePlayerController::DepartCamp()
{
    if (!IsGameplayInputAllowed()) return;
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>()) Mode->LeaveCamp();
}

void ARoguelitePlayerController::ReturnToCamp()
{
    auto* Journey = RogueJourney::Get(this);
    if (!Journey || Journey->bEnterCampOnLoad) return;
    if (auto* Hero = GetRoguelitePawn())
    { Journey->CampRole = Hero->GetRole(); Hero->SetRunActive(false); }
    Journey->bEnterCampOnLoad = true;
    RemoveMenuWidget();
    SetPause(false);
    UGameplayStatics::OpenLevel(this, FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")), true, TEXT("trial=0"));
}

void ARoguelitePlayerController::ShowRegionComplete()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (Mode && Mode->UsesJourneyFlow() && Mode->GetDungeon() && Mode->GetDungeon()->IsAwaitingRegionChoice())
        SetMenuScreen(ERogueliteMenuScreen::RegionComplete);
}

void ARoguelitePlayerController::ContinueAdventure()
{
    auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    if (MenuScreen != ERogueliteMenuScreen::RegionComplete || !Mode || !Mode->GetDungeon() || !Mode->GetDungeon()->IsAwaitingRegionChoice()) return;
    SetMenuScreen(ERogueliteMenuScreen::None);
    SetPause(false);
    Mode->GetDungeon()->ContinueAfterRegion();
}

void ARoguelitePlayerController::ShowRunResult() { SetMenuScreen(ERogueliteMenuScreen::Result); }

void ARogueliteDungeon::ContinueAfterRegion()
{
    if (!bAwaitingRegionChoice || !Mode || Mode->IsRunOver()) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero || Hero->IsDead()) return;
    bAwaitingRegionChoice = false;
    AdvanceFloor(Hero);
}
