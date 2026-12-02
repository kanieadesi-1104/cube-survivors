#include "RogueliteMVP.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

namespace
{
    constexpr float OpenSeconds = 0.44f;
    constexpr float CloseStart = 0.91f;
    constexpr float ShutTime = 1.25f;
    constexpr float VanishTime = 1.48f;

    float HingePitch(float Elapsed)
    {
        // Match the opening overshoot, hold and closing poses in the editable Blender actions.
        const FVector2D Poses[] = {
            {0, 0}, {OpenSeconds * 3 / 21, 4}, {OpenSeconds * 12 / 21, 91},
            {OpenSeconds * 17 / 21, 105}, {OpenSeconds, 102}, {CloseStart, 102},
            {CloseStart + (ShutTime - CloseStart) * 5 / 21, 98},
            {CloseStart + (ShutTime - CloseStart) * 13 / 21, 30},
            {CloseStart + (ShutTime - CloseStart) * 18 / 21, 0}
        };
        for (int32 Index = 1; Index < UE_ARRAY_COUNT(Poses); ++Index)
        {
            const auto& A = Poses[Index - 1];
            const auto& B = Poses[Index];
            if (Elapsed <= B.X) return FMath::Lerp(A.Y, B.Y, FMath::SmoothStep(A.X, B.X, double(Elapsed)));
        }
        return 0;
    }

    UStaticMesh* ChestPart(int32 Tier, const TCHAR* Part)
    {
        static const TCHAR* Metals[] = {TEXT("Copper"), TEXT("Silver"), TEXT("Gold")};
        const FString Name = FString::Printf(TEXT("SM_Chest%s%s"), Metals[Tier], Part);
        return LoadObject<UStaticMesh>(nullptr, *FString::Printf(TEXT("/Game/Roguelite/V3/%s.%s"), *Name, *Name));
    }
}

ARogueliteChest::ARogueliteChest()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    Visual->SetMobility(EComponentMobility::Movable);
    Visual->SetCanEverAffectNavigation(false);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Lid = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HingedLid"));
    Lid->SetupAttachment(Visual);
    Lid->SetMobility(EComponentMobility::Movable);
    Lid->SetCanEverAffectNavigation(false);
    Lid->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Lid->SetRelativeLocation(FVector(-30, 0, 45));
}

void ARogueliteChest::BeginPlay()
{
    Super::BeginPlay();
    Configure(Tier, LootSeed, Floor, Room, bBoss);
}

void ARogueliteChest::Configure(int32 NewTier, int32 Seed, int32 NewFloor, int32 NewRoom, bool bBossRoom)
{
    if (bOpened) return;
    Tier = FMath::Clamp(NewTier, 0, 2);
    LootSeed = Seed; Floor = NewFloor; Room = NewRoom; bBoss = bBossRoom;
    Quote = {}; Selected = 0;
    if (HasActorBegunPlay() || IsActorBeginningPlay())
    {
        Visual->SetStaticMesh(ChestPart(Tier, TEXT("Base")));
        Lid->SetStaticMesh(ChestPart(Tier, TEXT("Lid")));
    }
}

FString ARogueliteChest::GetPrompt() const
{
    static const TCHAR* Names[] = {TEXT("铜"), TEXT("银"), TEXT("金")};
    return FString::Printf(TEXT("E  打开%s宝箱"), Names[Tier]);
}

void ARogueliteChest::RefreshQuote(const ARoguelitePlayerCharacter* Player) const
{
    if (bOpened || !Player) return;
    const FRogueliteOffer Current = Player->QuoteChest(Tier, LootSeed, Floor, Room, bBoss);
    if (!Quote.Matches(Current)) { Quote = Current; Selected = 0; }
}

FString ARogueliteChest::Describe(const ARoguelitePlayerCharacter* Player) const
{
    if (!Player || bOpened) return FString();
    RefreshQuote(Player);
    static const TCHAR* Metals[] = {TEXT("铜"), TEXT("银"), TEXT("金")};
    static const TCHAR* Kinds[] = {TEXT("补给"), TEXT("选择路线"), TEXT("选择进阶"), TEXT("通关")};
    FString Lines = FString::Printf(TEXT("%s箱 · %s　　　钱包 %d 金"), Metals[Tier], Kinds[int32(Quote.Kind)], Player->GetGold());
    for (int32 I = 0; I < Quote.Count; ++I)
    {
        const FString Price = Quote.Prices[I] ? FString::Printf(TEXT("%d 金"), Quote.Prices[I]) : TEXT("免费");
        Lines += FString::Printf(TEXT("\n%s　%s　%s"), I == Selected ? TEXT("▶") : TEXT("　"), *Price, *Quote.Labels[I]);
    }
    if (!Quote.Extra.IsEmpty()) Lines += TEXT("\n") + Quote.Extra;
    if (Quote.Count && Player->GetGold() < Quote.Prices[Selected])
        Lines += FString::Printf(TEXT("\n还差 %d 金 · F 选免费项"), Quote.Prices[Selected] - Player->GetGold());
    else Lines += Quote.Count > 1 ? TEXT("\nF 切换选项　　 E 确认领取") : TEXT("\nE 确认领取");
    return Lines;
}

void ARogueliteChest::Preview(ARoguelitePlayerCharacter* Player)
{
    if (bOpened || !Player) return;
    RefreshQuote(Player);
    if (Quote.Count > 1) Selected = 1 - Selected;
}

void ARogueliteChest::Interact(ARoguelitePlayerCharacter* Player)
{
    if (bOpened || !IsValid(Player) || !Player->bRunActive || Player->IsDead() || Player->PendingChest.IsValid()) return;
    RefreshQuote(Player);
    if (!Quote.Count) return;
    if (Player->GetGold() < Quote.Prices[Selected])
    {
        Player->SetStatusMessage(FString::Printf(TEXT("还差 %d 金，按 F 选免费项"), Quote.Prices[Selected] - Player->GetGold()));
        return;
    }
    Opener = Player;
    Player->PendingChest = this;
    bOpened = true;
    SetActorTickEnabled(true);
}

void ARogueliteChest::EndPlay(const EEndPlayReason::Type Reason)
{
    if (Opener.IsValid() && Opener->PendingChest.Get() == this) Opener->PendingChest.Reset();
    Super::EndPlay(Reason);
}

void ARogueliteChest::AbortOpening()
{
    if (Opener.IsValid() && Opener->PendingChest.Get() == this) Opener->PendingChest.Reset();
    Opener.Reset();
    bOpened = false;
    Elapsed = 0;
    Selected = 0;
    Lid->SetRelativeRotation(FRotator::ZeroRotator);
    SetActorScale3D(FVector::OneVector);
    SetActorTickEnabled(false);
}

void ARogueliteChest::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!bOpened || GetWorld()->IsPaused()) return;
    Elapsed += DeltaSeconds;
    Lid->SetRelativeRotation(FRotator(HingePitch(Elapsed), 0.0f, 0.0f));
    if (!bRewardGranted && Elapsed >= OpenSeconds)
    {
        if (!Opener.IsValid() || Opener->PendingChest.Get() != this ||
            !Quote.Matches(Opener->QuoteChest(Tier, LootSeed, Floor, Room, bBoss)) || !Opener->CommitOffer(Quote, Selected, Tier))
        {
            AbortOpening();
            return;
        }
        bRewardGranted = true;
        UE_LOG(LogTemp, Display, TEXT("CHEST_V6 floor=%d room=%d tier=%d boss=%d time=%.3f"), Floor, Room, Tier, bBoss, Elapsed);
    }
    if (Elapsed >= ShutTime)
    {
        SetActorScale3D(FVector(1.0f - FMath::SmoothStep(ShutTime, VanishTime, Elapsed)));
    }
    if (Elapsed >= VanishTime)
    {
        SetActorTickEnabled(false);
        if (bRewardGranted) OnLootCollected.Broadcast();
        Destroy();
    }
}
