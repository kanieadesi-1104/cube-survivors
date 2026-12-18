#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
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
    Configure(Tier, LootSeed, Floor, Room, bBoss, bElite);
}

void ARogueliteChest::Configure(int32 NewTier, int32 Seed, int32 NewFloor, int32 NewRoom, bool bBossRoom, bool bEliteRoom)
{
    if (bOpened) return;
    Tier = FMath::Clamp(NewTier, 0, 2);
    LootSeed = Seed; Floor = NewFloor; Room = NewRoom; bBoss = bBossRoom;
    bElite = bEliteRoom && !bBoss;
    Quote = {}; Selected = 0; Replacement = -1;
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
    const FRogueliteOffer Current = Player->QuoteChest(Tier, LootSeed, Floor, Room, bBoss, bElite);
    if (!Quote.Matches(Current)) { Quote = Current; Selected = 0; Replacement = -1; }
}

FString ARogueliteChest::Describe(const ARoguelitePlayerCharacter* Player) const
{
    if (!Player || bOpened) return FString();
    RefreshQuote(Player);
    static const TCHAR* Metals[] = {TEXT("铜"), TEXT("银"), TEXT("金")};
    static const TCHAR* Kinds[] = {TEXT("构筑补给"), TEXT("选择路线"), TEXT("选择进阶"), TEXT("守卫奖励"), TEXT("地区遗物")};
    if (!Quote.Count) return TEXT("等待奖励");
    const int32 Cost = Quote.Prices[Selected];
    const FString Price = Cost ? FString::Printf(TEXT("%d 金"), Cost) : TEXT("免费");
    FString Lines = FString::Printf(TEXT("%s箱 · %s　%s　%s"), Metals[Tier], Kinds[int32(Quote.Kind)], *Quote.Labels[Selected], *Price);
    if (Cost > Player->GetGold()) Lines += FString::Printf(TEXT(" · 还差 %d 金"), Cost - Player->GetGold());
    return Lines;
}

void ARogueliteChest::Preview(ARoguelitePlayerCharacter* Player)
{
    if (bOpened || !Player) return;
    RefreshQuote(Player);
    if (Quote.Count > 1) Selected = (Selected + 1) % Quote.Count;
    Replacement = -1;
}

int32 ARogueliteChest::GetChoiceCount(const ARoguelitePlayerCharacter* Player) const
{
    RefreshQuote(Player);
    return Quote.Count;
}

bool ARogueliteChest::NeedsReplacement(const ARoguelitePlayerCharacter* Player) const
{
    if (!Player || bOpened) return false;
    RefreshQuote(Player);
    if (Quote.Kind != ERogueOfferKind::Supply || Selected < 0 || Selected >= Quote.Count) return false;
    const int32 Id = Quote.Choices[Selected];
    return Id < 18 && !Player->GetCircuitRank(Id) && Player->Combat.Board.Find(-1) == -1;
}

void ARogueliteChest::OpenChoices(ARoguelitePlayerCharacter* Player)
{
    if (bOpened || !IsValid(Player) || Player->IsDead() || Player->PendingChest.IsValid()) return;
    RefreshQuote(Player);
    if (!Quote.Count) return;
    static const TCHAR* Titles[] = {TEXT("选择构筑补给"), TEXT("选择职业路线"), TEXT("选择路线进阶"), TEXT("领取奖励"), TEXT("选择地区遗物")};
    TArray<FExpeditionOption> Options;
    for (int32 I = 0; I < Quote.Count; ++I)
    {
        const int32 Cost = Quote.Prices[I];
        const int32 Short = Cost - Player->GetGold();
        FString Price = Cost ? FString::Printf(TEXT("%d 金"), Cost) : TEXT("免费");
        if (Short > 0) Price = FString::Printf(TEXT("还差 %d 金"), Short);
        // The deterministic quote owns eligibility and price. Equipment
        // projections use the latest shield, ammo and slots at menu open.
        const int32 Choice = Quote.Choices[I];
        FString Detail = Quote.Details[I];
        if (Quote.Kind == ERogueOfferKind::Relic && Choice != FRogueliteOffer::RetainRelic)
            Detail = Player->GetRelicComparison(Choice);
        else if (Quote.Kind == ERogueOfferKind::Supply && Choice >= 0 && Choice < 18)
            Detail = Player->GetCircuitComparison(Choice, Quote.Ranks[I]);
        Options.Add(FExpeditionOption{Quote.Labels[I], MoveTemp(Detail), Price, Short <= 0});
    }
    const auto WeakChest = TWeakObjectPtr<ARogueliteChest>(this);
    const auto WeakHero = TWeakObjectPtr<ARoguelitePlayerCharacter>(Player);
    const FString Sub = FString::Printf(TEXT("钱包 %d 金　%s"), Player->GetGold(), *Quote.Extra);
    RogueExpedition::Choose(this, Titles[int32(Quote.Kind)], Sub, MoveTemp(Options),
        [WeakChest, WeakHero, Previewed = Quote](int32 Index)
        {
            ARogueliteChest* Box = WeakChest.Get();
            ARoguelitePlayerCharacter* Hero = WeakHero.Get();
            if (!Box || !Hero || Box->bOpened || Index < 0 || Index >= Previewed.Count) return;
            Box->RefreshQuote(Hero);
            if (!Box->Quote.Matches(Previewed)) { Box->OpenChoices(Hero); return; }
            Box->Selected = Index;
            Box->Replacement = -1;
            if (!Box->NeedsReplacement(Hero)) { Box->Confirm(Hero); return; }
            TArray<FExpeditionOption> Slots;
            for (int32 I = 0; I < 3; ++I)
            {
                const int32 Old = Hero->GetCircuitId(I), Rank = Hero->GetCircuitRank(Old);
                Slots.Add(FExpeditionOption{ARoguelitePlayerCharacter::CircuitLabel(Old, Rank),
                    Hero->GetCircuitComparison(Previewed.Choices[Index], Previewed.Ranks[Index], I) + TEXT("\n移除效果    ") +
                        ARoguelitePlayerCharacter::CircuitDescription(Old, Rank),
                    Old >= 18 ? TEXT("移除组合，无法再组合") : TEXT("移除此片")});
            }
            RogueExpedition::Choose(Box, TEXT("选择要移除的回路"),
                FString::Printf(TEXT("即将装入 %s · %d 金　替换后旧效果立即消失"), *Box->Quote.Labels[Index], Box->Quote.Prices[Index]),
                MoveTemp(Slots), [WeakChest, WeakHero, Previewed, Index](int32 Slot)
                {
                    if (!WeakChest.IsValid() || !WeakHero.IsValid() || Slot < 0 || Slot >= 3) return;
                    WeakChest->RefreshQuote(WeakHero.Get());
                    if (!WeakChest->Quote.Matches(Previewed) || Index != WeakChest->Selected) return;
                    WeakChest->SelectReplacement(Slot);
                    WeakChest->Confirm(WeakHero.Get());
                }, [WeakChest, WeakHero]()
                {
                    if (WeakChest.IsValid() && WeakHero.IsValid()) WeakChest->OpenChoices(WeakHero.Get());
                });
        }, {}, Selected);
}

void ARogueliteChest::Interact(ARoguelitePlayerCharacter* Player)
{
    Confirm(Player);
}

bool ARogueliteChest::Confirm(ARoguelitePlayerCharacter* Player)
{
    if (bOpened || !IsValid(Player) || !Player->bRunActive || Player->IsDead() || Player->PendingChest.IsValid()) return false;
    RefreshQuote(Player);
    if (!Quote.Count || (NeedsReplacement(Player) && (Replacement < 0 || Replacement >= 3))) return false;
    if (Player->GetGold() < Quote.Prices[Selected])
    {
        Player->SetStatusMessage(FString::Printf(TEXT("还差 %d 金，可选择免费项"), Quote.Prices[Selected] - Player->GetGold()));
        return false;
    }
    Opener = Player;
    Player->PendingChest = this;
    bOpened = true;
    RogueExpedition::Sound(this, TEXT("Chest"), GetActorLocation());
    SetActorTickEnabled(true);
    return true;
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
    Replacement = -1;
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
            !Quote.Matches(Opener->QuoteChest(Tier, LootSeed, Floor, Room, bBoss, bElite)) || !Opener->CommitOffer(Quote, Selected, Tier, Replacement))
        {
            AbortOpening();
            return;
        }
        bRewardGranted = true;
        ARoguelitePresentation::Pulse(GetWorld(), GetActorLocation() + FVector(0, 0, 50), 85.f, FLinearColor(1.f,.69f,.18f));
        RogueExpedition::Loot(this, Quote.Labels[Selected]);
        RogueExpedition::Checkpoint(this);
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
