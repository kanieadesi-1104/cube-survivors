#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "RogueliteOutpost.h"
#include "RoguelitePresentation.h"
#include "AIController.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "EngineUtils.h"
#include "Serialization/MemoryReader.h"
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

bool URogueliteJourney::HasLesson(ERogueliteRole ChosenRole, ERogueLesson Lesson) const
{
    return (Profile.Lessons[int32(ChosenRole)] & (1u<<uint8(Lesson))) != 0;
}

void URogueliteJourney::CompleteLesson(ERogueliteRole ChosenRole, ERogueLesson Lesson)
{
    if (HasLesson(ChosenRole,Lesson)) return;
    Profile.Lessons[int32(ChosenRole)] |= 1u << uint8(Lesson);
    bDirty = true;
    UE_LOG(LogTemp,Display,TEXT("JOURNEY_LESSON role=%d lesson=%d"),int32(ChosenRole),int32(Lesson));
}

void URogueliteJourney::ResetHints()
{
    for (int32 Role=0; Role<2; ++Role)
        Profile.Lessons[Role] = Profile.LessonSeen[Role] = Profile.LessonRepeated[Role] = 0;
    ThisVisit.Empty();
    CurrentLesson = INDEX_NONE;
    NextHint = -1;
    Save();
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

void URogueliteJourney::UpdateHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode)
{
    const int32 Role = int32(Hero.GetRole());
    const auto* PC = Cast<ARoguelitePlayerController>(Hero.GetController());
    const float Now = GetWorld()->GetTimeSeconds();
    using L = ERogueLesson;
    if (HintRole != Role || Now < NextHint - 12)
    {
        CurrentLesson = INDEX_NONE;
        HintRole = Role;
        NextHint = -1;
        ThisVisit.Empty();
    }
    const auto* D = Mode.GetDungeon();
    if (!PC || !PC->Controls.bHints || !PC->IsGameplayInputAllowed() || !D || !Mode.UsesJourneyFlow()) return;
    if (CurrentLesson != INDEX_NONE)
    {
        const bool bPast = Mode.IsInCamp() != (CurrentLesson<=int32(L::Reload));
        if (!bPast && HintUntil>Now && !HasLesson(Hero.GetRole(),L(CurrentLesson))) return;
        CurrentLesson = INDEX_NONE;
        NextHint = Now + .45f;
    }
    if (Now < NextHint) return;
    const auto Show = [&](L Lesson)
    {
        const int32 Id = int32(Lesson);
        const uint32 Mask = 1u << Id;
        if (HasLesson(Hero.GetRole(),Lesson) || (Profile.LessonRepeated[Role]&Mask) || ThisVisit.Contains(Id)) return false;
        ThisVisit.Add(Id);
        if (Profile.LessonSeen[Role]&Mask) Profile.LessonRepeated[Role] |= Mask;
        Profile.LessonSeen[Role] |= Mask;
        CurrentLesson = Id;
        HintUntil = Now + 7;
        bDirty = true;
        return true;
    };
    if (Mode.IsInCamp())
    {
        if (Show(L::Move) || Show(L::Hit) || Show(L::Dash)) return;
        if (Role && !Show(L::Aim)) Show(L::Reload);
        return;
    }
    if (D->GetActiveRoomId()!=INDEX_NONE)
    {
        if (D->GetFloorNumber()==1 && D->GetActiveRoomId()==1 && D->GetWaveNumber()==1 && Show(L::Observe)) return;
        if (D->GetFloorNumber()==1 && D->GetWaveNumber()==2 && Show(L::AirCounter)) return;
        if (Hero.GetRoute()!=ERogueRoute::None && Show(L(uint8(L::Sweep)+uint8(Hero.GetRoute())-1))) return;
        if (Hero.GetBurstCharge()>=Hero.GetBurstCost() && Hero.IsBurstUnlocked()) Show(L::Burst);
        return;
    }
    if (Active.Setup.Depth>0 && Show(L::Depth)) return;
    if (D->GetFloorNumber()==1)
    {
        if (!D->GetClearedMainRooms()) return;
        if (Hero.GetRoute()==ERogueRoute::None && Show(L::ChooseRoute)) return;
        if (Show(L::Map)) return;
        if (!Hero.GetAdvance() && D->GetClearedMainRooms()>=2) Show(L::ChooseAdvance);
    }
    else if (D->GetCurrentRoomId()==7) Show(L::Combine);
}

FString URogueliteJourney::GetHint(const ARoguelitePlayerCharacter& Hero, const ARogueliteGameMode& Mode) const
{
    const auto* PC = Cast<ARoguelitePlayerController>(Hero.GetController());
    if (!PC || !PC->Controls.bHints || !Mode.UsesJourneyFlow() || Mode.IsRunOver() ||
        CurrentLesson==INDEX_NONE || HintRole!=int32(Hero.GetRole()) || HasLesson(Hero.GetRole(),ERogueLesson(CurrentLesson))) return {};
    using A = ESurveyAction;
    using L = ERogueLesson;
    auto Key = [&](A Action){ return PC->Binding(Action)+TEXT("   "); };
    switch (L(CurrentLesson))
    {
    case L::Move: return PC->UsingPad() ? TEXT("左摇杆移动   ·   右摇杆看向木靶") :
        PC->Binding(A::Forward)+PC->Binding(A::Left)+PC->Binding(A::Back)+PC->Binding(A::Right)+TEXT("   走向木靶   ·   鼠标转动视角");
    case L::Hit: return Key(A::Attack)+TEXT("靠近木靶攻击   ·   观察实际伤害");
    case L::Dash: return Key(A::Dash)+TEXT("朝移动方向闪避   ·   注意体力恢复");
    case L::Aim: return Key(A::Aim)+TEXT("瞄准练习靶头部，再开火");
    case L::Reload: return Key(A::Reload)+TEXT("手动换弹   ·   等待弹匣装满");
    case L::AirCounter: return TEXT("翼兽落点锁定后侧移   ·   等它落低，再反击");
    case L::Sweep: return TEXT("试试横扫   ·   长刃一挥命中两敌，收招时回复体力");
    case L::Stab: return TEXT("试试连刺   ·   小刀连续命中同一目标三次，再接闪避");
    case L::Precision: return TEXT("试试精准   ·   瞄准爆头后，三秒内手动快速换弹");
    case L::Skirmish: return TEXT("试试游击   ·   冲锋枪近距离连续命中四发，再移动换位");
    case L::Observe: return TEXT("盯住射手的瞄准线   ·   绕柱接近，等收招再出手");
    case L::ChooseRoute: return Key(A::Interact)+TEXT("靠近银箱，免费选一条职业路线");
    case L::Map: return Key(A::Map)+TEXT("展开地图   ·   标记支路与汇合点");
    case L::ChooseAdvance: return TEXT("下一只银箱可以强化路线   ·   进阶免费二选一");
    case L::Burst: return Key(A::Burst)+TEXT("发动四秒职业爆发   ·   结束后重新充能");
    case L::Combine: return TEXT("驿站能组合两片指定的二阶回路   ·   组合会腾出一格");
    case L::Depth: return Key(A::Build)+TEXT("查看当前深层规则与本局目标");
    default: return {};
    }
}

void ARogueliteCampStation::Initialize(int32 InKind)
{
    Kind = InKind;
    // Solid footings remain easy to find even with scenery detail reduced.
    Visual->SetCanEverAffectNavigation(false);
    Visual->SetHiddenInGame(true);
    Visual->SetWorldScale3D(Kind==2 ? FVector(.8,2.84,1.7) :
        Kind==6 ? FVector(1.45,1.68,1.6) : Kind>=3 ? FVector(3.3,1.19,1.21) : FVector(1.53,1.41,.9));
}

bool ARogueliteCampStation::CanInteract() const
{
    const auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>();
    return Mode && Mode->IsInCamp();
}

FString ARogueliteCampStation::GetPrompt() const
{
    if (Kind==2)
    {
        const auto* J=RogueJourney::Get(this);
        const bool bRegional=J && J->Profile.Setup.Challenge==EExpeditionChallenge::Region;
        return TEXT("前往")+RogueProfile::Region(bRegional ? J->Profile.Setup.Region : 1)+TEXT("  ·  出发");
    }
    if (Kind<2)
    {
        const auto* J=RogueJourney::Get(this);
        const FString Name=Kind==0?TEXT("选择剑士"):TEXT("选择枪手");
        if (!J) return Name;
        const auto& S=J->Profile.Setup;
        return Name+TEXT("  ·  ")+ARoguelitePlayerCharacter::WeaponLabel(S.Weapon[Kind],S.Form[Kind]);
    }
    static const TCHAR* Facilities[] = {TEXT("任务台  ·  准备出发"),TEXT("工坊  ·  研究蓝图"),TEXT("档案馆  ·  图鉴与训练"),TEXT("观景台  ·  外观与纪念")};
    return Facilities[FMath::Clamp(Kind-3,0,3)];
}

void ARogueliteCampStation::Interact(ARoguelitePlayerCharacter* Player)
{
    if (!CanInteract() || !Player || Player->IsDead()) return;
    auto* PC = Cast<ARoguelitePlayerController>(Player->GetController());
    if (!PC || !PC->IsGameplayInputAllowed() || FVector::Dist2D(Player->GetActorLocation(), GetActorLocation()) > 275) return;
    if (Kind==2) { PC->DepartCamp(); return; }
    if (Kind>=3)
    {
        static const TCHAR* Reactions[]={TEXT("Guide"),TEXT("Mechanic"),TEXT("Keeper"),TEXT("Map")};
        ARoguelitePresentation::Sound(GetWorld(),Reactions[FMath::Clamp(Kind-3,0,3)],FVector::ZeroVector,.93f);
        RogueUI::Camp(*PC,Kind);
        return;
    }
    if (auto* J=RogueJourney::Get(this))
    {
        auto& S=J->Profile.Setup;
        PC->SelectMenuRole(Kind==0?ERogueliteRole::Swordfighter:ERogueliteRole::Gunner);
        Player->SetRole(J->CampRole);
        Player->ConfigureStartingLoadout(S.Weapon[Kind],S.Form[Kind],S.Skill[Kind],RogueExpedition::HasBurst(this,Kind),S.Outfit[Kind]);
        Player->SetRunActive(true);
        J->bDirty=true;
        ARoguelitePresentation::Sound(GetWorld(),TEXT("Swap"),GetActorLocation(),.9f);
        Player->SetStatusMessage(Player->GetRoleLabel()+TEXT("  ·  ")+ARoguelitePlayerCharacter::WeaponLabel(S.Weapon[Kind],S.Form[Kind]));
    }
}

ARogueliteCamp::ARogueliteCamp() { PrimaryActorTick.bCanEverTick = true; }

void ARogueliteCamp::Box(FVector Offset, FVector Size, FLinearColor Tint)
{
    auto* Actor = GetWorld()->SpawnActor<AStaticMeshActor>(Origin() + Offset, FRotator::ZeroRotator);
    if (!Actor) return;
    auto* Mesh = Actor->GetStaticMeshComponent();
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Mesh->SetWorldScale3D(Size / 100);
    if (Tint.A<.5f)
    {
        Mesh->SetHiddenInGame(true);
        Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
        Mesh->SetCollisionResponseToChannel(ECC_Pawn,ECR_Block);
        if (Size.Z>280 && FMath::Abs(Offset.Y)<1030) Mesh->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
    }
    else if (auto* Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/Materials/M_RogueliteTint.M_RogueliteTint")))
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
    if (auto* Decor=GetWorld()->SpawnActor<ARogueliteOutpost>(Origin(),FRotator::ZeroRotator)) Props.Add(Decor);
    Box({0,0,-45},{2700,2400,90},FLinearColor::Transparent);
    for (double Sign:{-1.,1.})
    {
        Box({0,Sign*1194,260},{2700,66,520},FLinearColor::Transparent);
        Box({Sign*1341,0,260},{62,2400,520},FLinearColor::Transparent);
        Box({1034,Sign*218,202},{116,121,404},FLinearColor::Transparent);
    }
    Box({-1028,298,55},{198,198,110},FLinearColor::Transparent);
    FVector Stations[7];
    for (int32 Index=0;Index<7;++Index)
    {
        Stations[Index]=ARogueliteOutpost::Station(Index);
        if (auto* Station=GetWorld()->SpawnActor<ARogueliteCampStation>(Origin()+Stations[Index],FRotator::ZeroRotator))
        { Station->Initialize(Index); Props.Add(Station); }
        if (Index>=3 && Index<=5)
            Box(Stations[Index]+FVector(0,Index%2?-130:130,92),{448,254,304},FLinearColor::Transparent);
    }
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

void ARogueliteGameMode::StageCamp()
{
    if (bRunStarted || bInCamp || !bDungeonMode) return;
    auto* PC = GetWorld()->GetFirstPlayerController();
    if (!PC) return;
    if (!IsValid(Camp)) Camp = GetWorld()->SpawnActor<ARogueliteCamp>();
    const FVector Eye = ARogueliteCamp::Origin()+FVector(-2340,-985,795);
    const FRotator Facing = FRotator(-10.6,1.8,0);
    auto* Camera = Cast<ACameraActor>(PC->GetViewTarget());
    if (!Camera) Camera = GetWorld()->SpawnActor<ACameraActor>(Eye,Facing);
    if (Camera)
    {
        Camera->Tags.AddUnique(TEXT("SurveyOverlook"));
        Camera->GetCameraComponent()->bConstrainAspectRatio=false;
        Camera->GetCameraComponent()->FieldOfView=62;
        PC->SetViewTarget(Camera);
    }
}

ARogueliteEnemy* ARogueliteCamp::ArrangeTraining(ERogueliteEnemyType Type)
{
    // Only the original two targets belong to the camp. A rehearsal may
    // spawn temporary targets, which must never replace the wooden pair.
    ARogueliteEnemy* Partner=nullptr;
    int32 Slot=0;
    const bool Preview=Type!=ERogueliteEnemyType::Device;
    for (AActor* Prop:Props)
    {
        auto* Target=Cast<ARogueliteEnemy>(Prop);
        if (!IsValid(Target) || Target->IsDevice() || !Target->IsTrainingDummy()) continue;
        const int32 Side=Preview ? (Slot ? 465 : 0) : (Slot ? 85 : -85);
        Target->ConfigureTrainingDummy();
        Target->SetActorLocationAndRotation(Origin()+FVector(150,Side,95),FRotator(0,180,0),false,nullptr,ETeleportType::TeleportPhysics);
        if (Preview && !Slot) Partner=Target;
        ++Slot;
    }
    if (Partner) Partner->PreviewSpecies(Type);
    return Partner;
}

void ARogueliteGameMode::StartTraining(ERogueliteEnemyType Type)
{
    if (!bInCamp || !IsValid(Camp)) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    if (!Hero || Type>ERogueliteEnemyType::Device) return;
    auto* Partner=Camp->ArrangeTraining(Type);
    if (auto* J=RogueJourney::Get(this)) J->PracticeTarget=Partner;
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocation(ARogueliteCamp::Arrival(),false,nullptr,ETeleportType::TeleportPhysics);
    Hero->SetActorRotation(FRotator::ZeroRotator);
    if (auto* PC=Cast<APlayerController>(Hero->GetController())) PC->SetControlRotation(FRotator(-16,0,0));
    SnapJourneyCamera(*Hero);
    Hero->SetStatusMessage(Type==ERogueliteEnemyType::Device ? TEXT("木靶已归位") :
        ARogueliteEnemy::SpeciesName(Type)+TEXT("   ·   预警演练，不会造成伤害"));
}

void ARogueliteGameMode::BeginRecordedRun(ERogueliteRole ChosenRole, int32 Seed)
{
    if (!Dungeon || bRunOver || bRunStarted) return;
    auto* J = RogueJourney::Get(this);
    if (!J || J->bReadOnly || J->Profile.Saved.Exists()) return;
    if (IsValid(Camp)) Camp->Destroy();
    Camp = nullptr;
    bJourneyFlow = true;
    bInCamp = false;
    J->StartRecord(Seed,ChosenRole,J->PendingRetries);
    J->PendingRetries = 0;
    J->Arrival = ERogueArrival::Title;
    if (RunSeed!=Seed || Dungeon->GetFloorNumber()!=RogueExpedition::StartRegion(this) ||
        Dungeon->GetDepth()!=J->Active.Setup.Depth || J->Active.Setup.Depth>0)
    {
        RunSeed=Seed;
        RandomStream.Initialize(Seed);
        Dungeon->Generate(this,Seed);
    }
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    if (Hero)
    {
        Hero->GetCharacterMovement()->StopMovementImmediately();
        Hero->SetActorLocation(FVector(0,-200,100),false,nullptr,ETeleportType::TeleportPhysics);
        if (auto* PC=Cast<APlayerController>(Hero->GetController())) PC->SetViewTarget(Hero);
    }
    StartRun(ChosenRole);
    if (Hero) SnapJourneyCamera(*Hero);
    RogueExpedition::Checkpoint(this);
}

void ARogueliteGameMode::RestoreAdventure()
{
    auto* J=RogueJourney::Get(this);
    auto* Hero=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    auto* PC=Cast<ARoguelitePlayerController>(GetWorld()->GetFirstPlayerController());
    if (!J || !Hero || !PC || !Dungeon || bRunStarted || !J->Profile.Saved.Exists()) return;
    auto& S=J->Profile.Saved;
    J->Arrival=ERogueArrival::Title;
    J->ResetRoom();
    J->Active=S.Record;
    bJourneyFlow=true;
    J->CampRole=ERogueliteRole(S.Record.Setup.Role);
    PC->SelectMenuRole(J->CampRole);
    if (RunSeed!=S.Record.Seed)
    {
        RunSeed=S.Record.Seed;
        RandomStream.Initialize(RunSeed);
        Dungeon->Generate(this,RunSeed);
    }
    Hero->SetRole(J->CampRole);
    FMemoryReader PawnData(S.Player,true), MapData(S.Dungeon,true);
    Hero->SerializeExpedition(PawnData);
    if (!PawnData.IsError() && PawnData.AtEnd()) Dungeon->SerializeExpedition(MapData);
    if (PawnData.IsError() || !PawnData.AtEnd() || MapData.IsError() || !MapData.AtEnd() ||
        Dungeon->GetFloorNumber()!=S.Record.Floor || Dungeon->GetCurrentRoomId()!=S.Record.Room ||
        !Dungeon->GetRooms().IsValidIndex(S.Record.Room) ||
        !Dungeon->IsCheckpointLocation(S.Location) || Hero->GetHealth()<=0 ||
        Hero->GetLevel()!=S.Record.Level || Hero->GetGoldCollected()!=S.Record.GoldIn ||
        Hero->GetGoldSpent()!=S.Record.GoldOut || Hero->GetRouteTriggers()!=S.Record.Triggers ||
        (S.Record.TideProgress>0 && (RogueProfile::TideGoal(Hero->GetRoute())!=S.Record.Setup.Goal ||
            Hero->GetRouteUses()<S.Record.TideProgress)))
    {
        UE_LOG(LogTemp,Warning,TEXT("SURVEY_RESTORE_REJECTED pawn=%d map=%d"),PawnData.IsError(),MapData.IsError());
        J->Active={};
        J->Notice=TEXT("此断点不能安全恢复。可选择开始冒险回到营地，保留勘测点、图鉴和蓝图。");
        bJourneyFlow=false;
        Dungeon->Generate(this,RunSeed);
        PC->ShowMainMenu();
        return;
    }
    if (IsValid(Camp)) Camp->Destroy();
    Camp=nullptr;
    bInCamp=false;
    KillCount=S.Record.Kills;
    GoldDropped=S.Dropped;
    RunStartTime=GetWorld()->GetTimeSeconds()-S.Record.Seconds;
    bRunStarted=true;
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocationAndRotation(S.Location,S.Facing,false,nullptr,ETeleportType::TeleportPhysics);
    Hero->SetRunActive(true);
    PC->SetViewTarget(Hero);
    PC->SetControlRotation(S.Camera);
    PC->ResumeGame();
    SnapJourneyCamera(*Hero);
    Hero->SetStatusMessage(TEXT("已恢复  ·  ")+S.Record.Summary());
    UE_LOG(LogTemp,Display,TEXT("SURVEY_RESTORED seed=%d floor=%d room=%d kills=%d hp=%.2f shield=%.2f gold=%d points=%d"),
        RunSeed,S.Record.Floor,S.Record.Room,KillCount,Hero->GetHealth(),Hero->GetShield(),Hero->GetGold(),J->Profile.Points);
}

void ARogueliteGameMode::ReplayAdventure(bool bSameSeed)
{
    auto* J=RogueJourney::Get(this);
    if (!J || J->IsRecording() || J->bReadOnly || J->Profile.Saved.Exists() ||
        !J->Active.Id.IsValid() || J->Arrival!=ERogueArrival::Title) return;
    if (J->bDirty && !J->Save()) return;
    J->PendingSeed=bSameSeed ? J->Active.Seed : int32(FDateTime::UtcNow().GetTicks() & 0x7fffffff);
    if (!bSameSeed && J->PendingSeed==J->Active.Seed) J->PendingSeed^=0x3ac31;
    J->PendingRetries=bSameSeed ? J->Active.Retries+1 : 0;
    // Retrying keeps the run's loadout and seed rules. A next-run goal
    // selected at debrief must not rewrite the finished record.
    const int32 NextGoal=J->Profile.Setup.Goal;
    J->Profile.Setup=J->Active.Setup;
    if (J->Profile.Setup.CanTrack(NextGoal)) J->Profile.Setup.Goal=NextGoal;
    J->CampRole=ERogueliteRole(J->Active.Setup.Role);
    J->Arrival=ERogueArrival::Retry;
    if (auto* PC=GetWorld()->GetFirstPlayerController()) PC->SetPause(false);
    UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/Roguelite/Maps/RogueliteArena")),true,TEXT("trial=0"));
}

void ARogueliteGameMode::EnterCamp(ERogueliteRole ChosenRole)
{
    if (bRunStarted || bRunOver || bInCamp) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero) return;
    if (!IsValid(Camp)) Camp = GetWorld()->SpawnActor<ARogueliteCamp>();
    if (!Camp) return;
    bJourneyFlow = bInCamp = true;
    Hero->SetRole(ChosenRole);
    Hero->SetRunActive(true);
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocation(ARogueliteCamp::Arrival(), false, nullptr, ETeleportType::TeleportPhysics);
    Hero->SetActorRotation(FRotator::ZeroRotator);
    if (auto* PC = Cast<APlayerController>(Hero->GetController()))
    {
        PC->SetViewTarget(Hero);
        PC->SetControlRotation(FRotator(-15,0,0));
    }
    SnapJourneyCamera(*Hero);
    if (auto* Journey = RogueJourney::Get(this))
    {
        Journey->CampRole = ChosenRole;
        Journey->Profile.Setup.SelectRole(int32(ChosenRole));
        const auto& S = Journey->Profile.Setup;
        Hero->ConfigureStartingLoadout(S.Weapon[S.Role],S.Form[S.Role],S.Skill[S.Role],
            RogueExpedition::HasBurst(this,S.Role),S.Outfit[S.Role]);
        Journey->ResetRoom();
        Journey->bDirty = true;
    }
    UE_LOG(LogTemp, Display, TEXT("JOURNEY_CAMP entered role=%d"), int32(ChosenRole));
}

void ARogueliteGameMode::LeaveCamp()
{
    if (!bInCamp || bRunStarted || bRunOver) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero) return;
    const auto* J=RogueJourney::Get(this);
    const auto ChosenRole=J ? ERogueliteRole(J->Profile.Setup.Role) : Hero->GetRole();
    Hero->SetRunActive(false);
    bInCamp = false;
    if (Camp) Camp->Destroy();
    Camp = nullptr;
    Hero->GetCharacterMovement()->StopMovementImmediately();
    Hero->SetActorLocation(FVector(0,-200,100), false, nullptr, ETeleportType::TeleportPhysics);
    if (auto* PC = Cast<APlayerController>(Hero->GetController())) PC->SetControlRotation(FRotator(-28,0,0));
    SnapJourneyCamera(*Hero);
    BeginRecordedRun(ChosenRole,RunSeed);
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
    if (auto* Mode=GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); Mode && Mode->IsInCamp())
    {
        const auto* Hero=GetRoguelitePawn();
        if (Hero && Hero->IsTryingWeapon()) RogueUI::LeaveWeaponTrial(*this);
        else Mode->LeaveCamp();
    }
}

void ARoguelitePlayerController::ReturnToCamp()
{
    auto* Journey = RogueJourney::Get(this);
    if (!Journey || Journey->Arrival!=ERogueArrival::Title) return;
    if (auto* Mode = GetWorld()->GetAuthGameMode<ARogueliteGameMode>(); Mode && Journey->IsRecording())
        Journey->Finish(*Mode,false,true);
    if (Journey->bDirty && !Journey->Save()) return;
    if (auto* Hero = GetRoguelitePawn())
    { Journey->CampRole = Hero->GetRole(); Hero->SetRunActive(false); }
    Journey->Arrival = ERogueArrival::Camp;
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

void ARogueliteDungeon::StayInRegion()
{
    if (!bAwaitingRegionChoice || !bRegionExitReady || !Mode || Mode->IsRunOver()) return;
    bAwaitingRegionChoice = false;
    if (auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0)))
        Hero->SetStatusMessage(TEXT("随时可回到古门禁地，从金纹出口继续"));
}

void ARogueliteDungeon::ContinueAfterRegion()
{
    if (!bAwaitingRegionChoice || !Mode || Mode->IsRunOver()) return;
    auto* Hero = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
    if (!Hero || Hero->IsDead()) return;
    bAwaitingRegionChoice = false;
    AdvanceFloor(Hero);
}
