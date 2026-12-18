#include "RoguelitePresentation.h"
#include "RogueliteFoley.h"
#include "RogueliteEnemySignals.h"
#include "RogueliteEffectPool.h"
#include "EngineUtils.h"
#include "RogueliteMVP.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace
{
    constexpr TCHAR EffectMaterialPath[] = TEXT("/Game/Roguelite/Materials/M_CombatEffect.M_CombatEffect");
    TWeakObjectPtr<UAudioComponent> LastDispatchedSound;

    FVector Radial(float Degrees)
    {
        const float Radians = FMath::DegreesToRadians(Degrees);
        return FVector(FMath::Cos(Radians), FMath::Sin(Radians), 0);
    }

    ARoguelitePresentation* NewEffect(UWorld* World, const FVector& Location)
    {
        if (!World || World->bIsTearingDown) return nullptr;
        FActorSpawnParameters Parameters;
        Parameters.ObjectFlags |= RF_Transient;
        Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        return World->SpawnActor<ARoguelitePresentation>(Location, FRotator::ZeroRotator, Parameters);
    }
}

// Keep the same instanced groups when the player changes accessibility settings
// mid-attack. The outline must stay dark even at the end of the wind-up.
namespace RogueWarningArt
{
    const FLinearColor Border(.043f,.004f,.012f);
    const FLinearColor Fill(1.f,.10f,.025f,.14f);
    const FLinearColor Edge(1.f,.27f,.04f);
    const FLinearColor Guide(1.f,.66f,.24f);
    const FLinearColor Spawn(.79f,.05f,1.f);
    const FLinearColor Pillar(1.f,.67f,1.f);
    const FLinearColor Ward(1.f,.85f,.08f);
    const FLinearColor Repair(.1f,1.f,.8f);
    const FLinearColor Advance(.7f,.8f,1.f);
    const FLinearColor Perch(.09f,.95f,.56f);

    int32 Priority(const FLinearColor& Key)
    {
        if (Key == Fill) return 12;
        if (Key == Border) return 13;
        if (Key == Edge || Key == Spawn) return 14;
        return 15;
    }

    void Paint(UMaterialInstanceDynamic* Material, const FLinearColor& Key,
        const RogueEnemySignals::FStyle& Style, float Progress)
    {
        const float Finish = Style.bLowFlash ? 0.f : FMath::SmoothStep(.35f, 1.f, Progress);
        FLinearColor Color;
        if (Key == Border) Color = Style.Border();
        else if (Key == Guide) Color = Style.Direction();
        else if (Key == Ward) Color = Style.Ward();
        else if (Key == Repair) Color = Style.Repair();
        else if (Key == Advance) Color = Style.Direction();
        else if (Key == Perch) Color = Style.Counter();
        else if (Key == Spawn) Color = Style.Palette == 0 ? Spawn : Style.Ward();
        else if (Key == Pillar) Color = Style.Palette == 0 ? Pillar : Style.Direction();
        else if (Key == Fill)
        {
            Color = Style.Threat();
            Color.A = (Style.HighContrast() ? .16f : .105f) + .055f * Finish;
        }
        else Color = FMath::Lerp(Style.Threat(),Style.Direction(),.21f * Finish);
        Material->SetVectorParameterValue(TEXT("Tint"), Color);
        Material->SetScalarParameterValue(TEXT("Opacity"), Color.A);
    }
}

ARoguelitePresentation::ARoguelitePresentation()
{
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bTickEvenWhenPaused = false;
    SetActorEnableCollision(false);
    SetReplicates(false);
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("EffectRoot"));
}

void ARoguelitePresentation::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    if (bIdle && GetWorld() && !GetWorld()->bIsTearingDown)
        if (auto* Pool = GetWorld()->GetSubsystem<URogueliteEffectPool>()) Pool->Remove(*this);
    bIdle = false;
    WarningSource.Reset();
    Super::EndPlay(EndPlayReason);
}

void ARoguelitePresentation::ResetTransientEffects(UWorld* World)
{
    if (!World || World->bIsTearingDown) return;
    if (auto* Pool = World->GetSubsystem<URogueliteEffectPool>()) Pool->Clear();
    for (TActorIterator<ARoguelitePresentation> It(World); It; ++It)
    {
        if (!It->ReusableLayout) continue;
        It->bIdle = false;
        It->SetLifeSpan(0.f);
        It->Destroy();
    }
}

void ARoguelitePresentation::HoldWarning(AActor* Attacker)
{
    if (!bTelegraph || !IsValid(Attacker) || Attacker->GetWorld() != GetWorld()) return;
    WarningSource = Attacker;
    bAwaitRelease = true;
}

void ARoguelitePresentation::ActivateAreaBoundary()
{
    if (!bTelegraph || !bAwaitRelease) return;
    // Keep both rounded caps and the side rails while the jets are live.
    // The direction arrows only belong to the advance warning.
    bTelegraph = false;
    bAreaBoundary = true;
    Age = Lifetime;
    for (int32 I=0; I<Palette.Num(); ++I)
        if (Palette[I] == RogueWarningArt::Guide) Pieces[I]->SetVisibility(false);
}

bool ARoguelitePresentation::LayoutIsIntact(int32 Layout) const
{
    const bool Ring=Layout==RogueEffects::RingSegments;
    const int32 Groups=Ring?1:2;
    if (ReusableLayout!=Layout || Visuals.Num()!=Layout || Pieces.Num()!=Groups || Materials.Num()!=Groups ||
        Palette.Num()!=Groups || GetActorEnableCollision() || bTelegraph || bAreaBoundary || bAwaitRelease ||
        bPulse!=Ring || bBurst!=(!Ring && Layout!=2)) return false;
    const int32 First=Ring ? Layout : (Layout+2)/3;
    for (int32 I=0; I<Groups; ++I)
    {
        const auto* Group = Pieces[I].Get();
        if (!IsValid(Group) || !Group->IsRegistered() || !Group->GetStaticMesh() ||
            !IsValid(Materials[I]) || Group->GetMaterial(0) != Materials[I].Get() ||
            Group->GetCollisionEnabled() != ECollisionEnabled::NoCollision || Group->CanEverAffectNavigation() ||
            Group->GetInstanceCount() != (I ? Layout-First : First)) return false;
    }
    return true;
}

ARoguelitePresentation* ARoguelitePresentation::AcquireEffect(UWorld* World, const FVector& Position, int32 Layout,float Radius)
{
    if (!World || World->bIsTearingDown) return nullptr;
    if (auto* Pool = World->GetSubsystem<URogueliteEffectPool>())
        if (auto* Effect = Pool->Take(Layout,Radius))
        {
            Effect->Age = 0.f;
            Effect->RewriteIndex = 0;
            Effect->SetActorLocationAndRotation(Position,FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            return Effect;
        }
    auto* Effect = NewEffect(World,Position);
    if (Effect) Effect->ReusableLayout = Layout;
    return Effect;
}

void ARoguelitePresentation::FinishRewrite()
{
    if (RewriteIndex == INDEX_NONE) return;
    check(RewriteIndex == Visuals.Num());
    RewriteIndex = INDEX_NONE;
    // Topology and materials are fixed for a given lease. Reuse the render
    // proxy when writing transforms, including the last spark of a volley.
    for (auto& Group : Pieces) Group->MarkRenderInstancesDirty();
    SetActorHiddenInGame(false);
    SetActorTickEnabled(true);
}

float ARoguelitePresentation::GetProgress() const
{
    return FMath::Clamp(Age / FMath::Max(Lifetime, 0.001f), 0.0f, 1.0f);
}

#if !UE_BUILD_SHIPPING
void ARoguelitePresentation::AppendDangerEdgeSamples(TArray<FVector>& Points) const
{
    // Observe the actual outer ink in actor space, including a tracking
    // warning's latest yaw. Do not count support symbols and spawn rings.
    if ((!bTelegraph && !bAreaBoundary) || IsHidden() || IsActorBeingDestroyed()) return;
    const int32 Group = Palette.IndexOfByKey(RogueWarningArt::Edge);
    if (!Pieces.IsValidIndex(Group) || !Pieces[Group]->IsVisible()) return;
    auto* Rail = Pieces[Group].Get();
    const int32 Count = Rail->GetInstanceCount();
    const int32 Step = FMath::Max(1,FMath::DivideAndRoundUp(Count,16));
    for (int32 I=0; I<Count; ++I)
    {
        FTransform Segment;
        if (!Rail->GetInstanceTransform(I,Segment,true)) continue;
        if (I%Step == 0) Points.Add(Segment.GetLocation());
        if (Segment.GetScale3D().X >= 2.5)
        {
            Points.Add(Segment.TransformPosition({-33,0,0}));
            Points.Add(Segment.TransformPosition({33,0,0}));
        }
    }
}
#endif

int32 ARoguelitePresentation::GetVisiblePieceCount() const
{
    if (IsActorBeingDestroyed() || IsHidden()) return 0;
    int32 Count = 0;
    for (const UInstancedStaticMeshComponent* Group : Pieces)
        if (Group && Group->IsVisible()) Count += Group->GetInstanceCount();
    return Count;
}

void ARoguelitePresentation::AddPiece(const FVector& Location, const FVector& Scale, const FRotator& Rotation,
    const FLinearColor& Color, const FVector& Velocity, const FVector& Spin)
{
    if (RewriteIndex != INDEX_NONE)
    {
        // Repaint every group, including alpha left over from the previous
        // fade. Each lease has the same fixed ordering and instance counts.
        auto& Rewritten = Visuals[RewriteIndex++];
        Rewritten.Initial = FTransform(Rotation, Location, Scale);
        Rewritten.Velocity = Velocity;
        Rewritten.Spin = Spin;
        if (Rewritten.Instance == 0)
        {
            Palette[Rewritten.Group] = Color;
            auto* Material = Materials[Rewritten.Group].Get();
            Material->SetVectorParameterValue(TEXT("Tint"),Color);
            Material->SetScalarParameterValue(TEXT("Opacity"),Color.A);
        }
        Pieces[Rewritten.Group]->UpdateInstanceTransform(Rewritten.Instance,Rewritten.Initial,false,false,true);
        return;
    }
    int32 GroupIndex = INDEX_NONE;
    for (int32 Index = 0; Index < Palette.Num(); ++Index)
        if (Palette[Index].Equals(Color, 0.001f)) { GroupIndex = Index; break; }
    if (GroupIndex == INDEX_NONE)
    {
        UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
        UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, EffectMaterialPath);
        if (!Cube || !Material)
        {
            static bool ReportedMissingMaterial = false;
            if (!ReportedMissingMaterial)
            {
                ReportedMissingMaterial = true;
                UE_LOG(LogTemp, Error, TEXT("Combat presentation requires cube mesh and %s. Run Scripts/ImportCombatPresentation.py and cook /Game/Roguelite."), EffectMaterialPath);
            }
            return;
        }
        UInstancedStaticMeshComponent* Group = NewObject<UInstancedStaticMeshComponent>(this);
        AddInstanceComponent(Group);
        Group->SetupAttachment(RootComponent);
        Group->SetMobility(EComponentMobility::Movable);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetGenerateOverlapEvents(false);
        Group->SetCanEverAffectNavigation(false);
        Group->SetStaticMesh(Cube);
        Group->SetCastShadow(false);
        Group->SetReceivesDecals(false);
        UMaterialInstanceDynamic* Dynamic = UMaterialInstanceDynamic::Create(Material, this);
        if (bTelegraph)
        {
            Group->SetTranslucentSortPriority(RogueWarningArt::Priority(Color));
            RogueWarningArt::Paint(Dynamic,Color,RogueEnemySignals::Read(GetWorld()),0.f);
        }
        else
        {
            Dynamic->SetVectorParameterValue(TEXT("Tint"), Color);
            Dynamic->SetScalarParameterValue(TEXT("Opacity"), Color.A);
        }
        Group->SetMaterial(0, Dynamic);
        Group->RegisterComponent();
        GroupIndex = Pieces.Add(Group);
        Materials.Add(Dynamic);
        Palette.Add(Color);
    }
    FVisualPiece Piece;
    Piece.Group = GroupIndex;
    Piece.Initial = FTransform(Rotation, Location, Scale);
    Piece.Instance = Pieces[GroupIndex]->AddInstance(Piece.Initial);
    Piece.Velocity = Velocity;
    Piece.Spin = Spin;
    Visuals.Add(Piece);
}

void ARoguelitePresentation::AddLine(const FVector& Start, const FVector& End, float Width, const FLinearColor& Color, float Thickness)
{
    const FVector Delta = End - Start;
    if (Delta.IsNearlyZero()) return;
    AddPiece((Start + End) * 0.5f, FVector(Delta.Size() / 100, Width / 100, Thickness / 100), Delta.Rotation(), Color);
}

void ARoguelitePresentation::Tracer(UWorld* World, const FVector& A, const FVector& B, const FLinearColor& Color, float Duration)
{
    if (Duration <= 0.f || A.Equals(B, 1.f)) return;
    if (auto* Effect = AcquireEffect(World, A, 2))
    {
        Effect->Lifetime = Duration;
        Effect->AddLine(FVector::ZeroVector, B - A, 2.4f, Color, 2.4f);
        Effect->AddLine((B - A) * .72, B - A, 1.6f, Color * FLinearColor(1.6f, 1.6f, 1.6f, .92f), 1.6f);
        Effect->FinishRewrite();
    }
}

void ARoguelitePresentation::AddArc(float Radius, float FromAngle, float ToAngle, float Width, const FLinearColor& Color, float Height)
{
    // Pooled pulses have a fixed topology. Never infer its size by rounding a
    // floating point division, even under the packaged build's FP options.
    const int32 Segments = bPulse ? RogueEffects::RingSegments :
        FMath::Clamp(FMath::CeilToInt(FMath::Abs(ToAngle - FromAngle) / 7.5f), 1, 64);
    for (int32 Index = 0; Index < Segments; ++Index)
    {
        const FVector Start = Radial(FMath::Lerp(FromAngle, ToAngle, float(Index) / Segments)) * Radius + FVector(0, 0, Height);
        const FVector End = Radial(FMath::Lerp(FromAngle, ToAngle, float(Index + 1) / Segments)) * Radius + FVector(0, 0, Height);
        AddLine(Start, End, Width, Color);
    }
}

ARoguelitePresentation* ARoguelitePresentation::ChargeLane(UWorld* World, const FVector& Ground, const FVector& Direction,
    float Travel, float ContactRadius, float ForwardLimit, float Duration, bool bProjectile)
{
    ARoguelitePresentation* Effect = NewEffect(World, Ground + FVector(0, 0, 3));
    if (!Effect) return nullptr;
    Effect->SetActorRotation(Direction.Rotation());
    Effect->Lifetime = Duration;
    Effect->bTelegraph = true;
    using namespace RogueWarningArt;
    const bool bStrong = RogueEnemySignals::Read(World).HighContrast();
    auto Rail = [&](const FVector& A, const FVector& B, bool bArrow = false)
    {
        if (bProjectile)
        {
            // A 5 cm stripe can project to less than one pixel on the far
            // side of the ring. Keep the whole stroke inside a 24 cm bolt,
            // lift it clear of floor inlays and separate the arrowheads.
            const FVector Lift(0,0,bArrow ? 5.f : 3.f);
            Effect->AddLine(A+Lift-FVector::UpVector,B+Lift-FVector::UpVector,bStrong ? 22.f : 18.f,Border);
            Effect->AddLine(A+Lift,B+Lift,bStrong ? 12.f : 10.f,bArrow ? Guide : Edge);
            return;
        }
        Effect->AddLine(A - FVector::UpVector, B - FVector::UpVector, bStrong ? 18.f : 13.f, Border);
        Effect->AddLine(A, B, bStrong ? 7.f : 5.f, bArrow ? Guide : Edge);
    };
    if (bProjectile)
    {
        // A line is a future projectile path. It leaves the gaps between
        // volley rays clear, unlike the filled footprint of a charging body.
        const float Distance = FMath::Min(Travel,ForwardLimit);
        Rail(FVector(0,0,1),FVector(Distance,0,1));
        if (Distance > 145.f)
            for (float Fraction : {.45f,.83f})
            {
                const FVector Tip(Distance*Fraction,0,1);
                Rail(Tip-FVector(29,ContactRadius,0),Tip,true);
                Rail(Tip-FVector(29,-ContactRadius,0),Tip,true);
            }
        return Effect;
    }
    // Horizontal strips make the two round caps and stop on the near side of a wall.
    const int32 Strips = 24;
    const float Width = 2 * ContactRadius / Strips;
    FVector PriorA, PriorB;
    for (int32 I = 0; I <= Strips; ++I)
    {
        const float Y = -ContactRadius + I * Width;
        const float Cap = FMath::Sqrt(FMath::Max(0.f, ContactRadius * ContactRadius - Y * Y));
        const FVector A(-Cap, Y, 1), B(FMath::Min(Travel + Cap, ForwardLimit), Y, 1);
        if (I > 0)
        {
            Rail(PriorA, A);
            Rail(PriorB, B);
            Effect->AddLine((PriorA+A)*.5-FVector::UpVector, (PriorB+B)*.5-FVector::UpVector, Width, Fill);
        }
        if (I == 0 || I == Strips) Rail(A, B);
        PriorA = A; PriorB = B;
    }
    // Keep directional marks wholly inside the clipped contact capsule.
    if (Travel >= 145 && ContactRadius >= 22 && Travel <= ForwardLimit)
    {
        const float HalfWidth = FMath::Min(43.f,ContactRadius*.56f);
        for (float Fraction : {.39f, .75f})
        {
            const FVector Tip(Travel * Fraction,0,1);
            Rail(Tip - FVector(34,HalfWidth,0),Tip,true);
            Rail(Tip - FVector(34,-HalfWidth,0),Tip,true);
        }
    }
    return Effect;
}

ARoguelitePresentation* ARoguelitePresentation::Telegraph(UWorld* World, const FVector& Ground, const FVector& Direction,
    float Radius, float HalfAngle, float Duration, RogueEnemySignals::EMarker Marker)
{
    ARoguelitePresentation* Effect = NewEffect(World, Ground + FVector(0, 0, 3));
    if (!Effect) return nullptr;
    Effect->Lifetime = FMath::Clamp(Duration, 0.05f, 8.0f);
    Effect->bTelegraph = true;
    Radius = FMath::Clamp(Radius, 20.0f, 1400.0f);
    const bool Circle = HalfAngle >= 179;
    HalfAngle = Circle ? 180.0f : FMath::Clamp(HalfAngle, 5.0f, 178.0f);
    const float Heading = Direction.IsNearlyZero() ? 0.0f : Direction.Rotation().Yaw;
    using namespace RogueWarningArt;
    const bool bStrong = RogueEnemySignals::Read(World).HighContrast();
    const float Start = Heading - HalfAngle, End = Heading + HalfAngle;
    using EMarker = RogueEnemySignals::EMarker;
    if (Marker != EMarker::Strike)
    {
        // No damaging footprint. Leave the ground empty under a broken ring.
        const FLinearColor Ink = Marker == EMarker::Repair ? Repair : Marker == EMarker::Advance ? Advance :
            Marker == EMarker::Perch ? Perch : Ward;
        for (int32 I=0; I<8; ++I)
        {
            const float Angle = 45.f * I;
            Effect->AddArc(Radius,Angle,Angle+27.f,bStrong ? 17.f : 13.f,Border,0.f);
            Effect->AddArc(Radius,Angle,Angle+27.f,bStrong ? 7.f : 5.f,Ink,1.f);
        }
        const FVector D = Radial(Heading) * Radius;
        const FVector R(-D.Y,D.X,0);
        auto Draw = [&](FVector A, FVector B)
        {
            Effect->AddLine(A,B,bStrong ? 19.f : 15.f,Border);
            Effect->AddLine(A+FVector::UpVector,B+FVector::UpVector,bStrong ? 9.f : 6.f,Ink);
        };
        if (Marker == EMarker::Repair)
        {
            Draw(FVector(-.53f*Radius,0,0),FVector(.53f*Radius,0,0));
            Draw(FVector(0,-.53f*Radius,0),FVector(0,.53f*Radius,0));
        }
        else if (Marker == EMarker::Perch)
        {
            // The archer's landing spot is a future melee opening, distinct
            // from the solid, cross-marked circle of the incoming shot.
            for (float Sign : {-1.f,1.f})
                Draw(-D*.18f+R*(Sign*.13f),D*.24f+R*(Sign*.59f));
        }
        else if (Marker == EMarker::Advance)
        {
            for (float Offset : {-.03f,.48f})
                for (float Sign : {-1.f,1.f})
                    Draw(D*(Offset-.37f)+R*(.45f*Sign),D*Offset);
        }
        else
        {
            for (float Sign : {-1.f,1.f})
            {
                Draw(D*.46f,R*(Sign*.44f));
                Draw(R*(Sign*.44f),-D*.46f);
            }
        }
        return Effect;
    }
    // Separate the bright line from sunlit ground without moving its center.
    Effect->AddArc(Radius, Start, End, bStrong ? 18.f : 13.f, Border, 0);
    Effect->AddArc(Radius, Start, End, bStrong ? 7.f : 5.f, Edge, 1);
    for (int32 Ring = 1; Ring <= 5; ++Ring)
        Effect->AddArc(Radius * (Ring - 0.5f) / 5, Start, End, Radius / 5.1f, Fill, 0);
    if (!Circle)
    {
        for (float Angle : {Start, End})
        {
            const FVector Tip = Radial(Angle) * Radius;
            Effect->AddLine(FVector::ZeroVector, Tip, bStrong ? 18.f : 13.f, Border);
            Effect->AddLine(FVector::UpVector, Tip + FVector::UpVector, bStrong ? 7.f : 5.f, Edge);
        }
    }
    if (Radius >= 85.f)
    {
        // Short inward ticks distinguish the dangerous side of the arc even
        // with the target hidden behind another character.
        const int32 Ticks = Circle ? 8 : HalfAngle >= 45 ? 3 : 1;
        for (int32 I=0; I<Ticks; ++I)
        {
            const FVector D = Radial(Start + 2.f*HalfAngle*(I+.5f)/Ticks);
            const FVector A = D*(Radius-30.f), B = D*(Radius-8.f);
            Effect->AddLine(A,B,bStrong ? 16.f : 12.f,Border);
            Effect->AddLine(A+FVector::UpVector,B+FVector::UpVector,bStrong ? 6.f : 4.f,Guide);
        }
    }
    Effect->AddArc(20, 0, 360, 3.5f, Guide, 2);
    return Effect;
}

ARoguelitePresentation* ARoguelitePresentation::AirStrikeMark(UWorld* World, const FVector& Ground,
    const FVector& Incoming, float Radius, float Duration, bool bShot)
{
    auto* Effect = Telegraph(World, Ground, Incoming, Radius, 180, Duration);
    if (!Effect) return nullptr;
    const FVector Along = Incoming.GetSafeNormal2D();
    const FVector Side(-Along.Y, Along.X, 0);
    const FVector Up(0,0,5);
    const bool bStrong = RogueEnemySignals::Read(World).HighContrast();
    auto Arrow = [&](const FVector& A, const FVector& B)
    {
        Effect->AddLine(A-FVector::UpVector,B-FVector::UpVector,bStrong ? 16.f : 12.f,RogueWarningArt::Border,2.f);
        Effect->AddLine(A,B,bStrong ? 7.f : 5.f,RogueWarningArt::Guide,2.f);
    };
    // Converging chevrons show which side the committed attack comes from.
    for (float Distance : { Radius + 42.f, Radius + 85.f })
    {
        const FVector Tip = Up - Along * Distance;
        for (int32 Sign : {-1,1})
            Arrow(Tip - Along*22.f + Side*(18.f*Sign),Tip);
    }
    if (bShot)
        for (int32 Sign : {-1,1})
            Arrow(Up + Side*(Radius*.45f*Sign),Up + Side*(Radius*1.2f*Sign));
    return Effect;
}

void ARoguelitePresentation::SweepTrail(UWorld* World, const FVector& Center, const FVector& Direction, float Radius,
    float FromAngle, float ToAngle, bool Empowered, bool bHostile)
{
    ARoguelitePresentation* Effect = NewEffect(World, Center);
    if (!Effect) return;
    Effect->Lifetime = Empowered ? 0.24f : 0.16f;
    Radius = FMath::Clamp(Radius, 20.0f, 1000.0f);
    const float Heading = Direction.IsNearlyZero() ? 0.0f : Direction.Rotation().Yaw;
    if (bHostile)
    {
        const auto Style = RogueEnemySignals::Read(World);
        auto Body = Style.Threat();
        Body.A = Style.bLowFlash ? .13f : .26f;
        Effect->AddArc(Radius, Heading+FromAngle, Heading+ToAngle, 15.f, Body);
        Effect->AddArc(Radius, Heading+FromAngle, Heading+ToAngle, Style.HighContrast() ? 6.f : 4.f,
            Style.Flash(Style.Threat()),.8f);
        return;
    }
    const FLinearColor Glow = Empowered ? FLinearColor(0.25f, 0.85f, 1.0f, 0.24f) : FLinearColor(0.25f, 0.78f, 1.0f, 0.19f);
    const FLinearColor Edge = Empowered ? FLinearColor(0.80f, 1.0f, 1.0f, 0.90f) : FLinearColor(0.67f, 0.93f, 1.0f, 0.78f);
    Effect->AddArc(Radius, Heading + FromAngle, Heading + ToAngle, Empowered ? 13.0f : 8.0f, Glow);
    Effect->AddArc(Radius, Heading + FromAngle, Heading + ToAngle, 2.4f, Edge, 0.8f);
}

void ARoguelitePresentation::ThrustTrail(UWorld* World, const FVector& Center, const FVector& Direction, float Range)
{
    if (auto* Effect = NewEffect(World, Center))
    {
        Effect->Lifetime = .075f;
        Effect->AddLine(Direction * (Range * .45f), Direction * Range, 3.f, FLinearColor(.67f,.95f,1.f,.78f));
    }
}

void ARoguelitePresentation::Impact(UWorld* World, const FVector& Location, const FVector& Direction, bool Lethal)
{
    const bool bLowFlash = RogueEnemySignals::Read(World).bLowFlash;
    const int32 Count = bLowFlash ? (Lethal ? 6 : 3) : (Lethal ? 12 : 7);
    ARoguelitePresentation* Effect = AcquireEffect(World,Location,Count);
    if (!Effect) return;
    Effect->Lifetime = Lethal ? .32f : .18f;
    Effect->bBurst = true;
    FRandomStream Random(int32(Effect->GetUniqueID() ^ (++Effect->BurstRevision * 0x9E3779B9u)));
    const FVector Facing = Direction.IsNearlyZero() ? FVector::ForwardVector : Direction.GetSafeNormal();
    const float Strength = bLowFlash ? .32f : .9f;
    const FLinearColor Spark = Lethal ? FLinearColor(.48f,1.f,.75f,Strength) : FLinearColor(1.f,.72f,.32f,Strength);
    const FLinearColor Highlight(1.f,.96f,.76f,Strength);
    for (int32 Index = 0; Index < Count; ++Index)
    {
        const FVector Outward = (Random.VRand() + Facing * 0.6f + FVector(0, 0, 0.35f)).GetSafeNormal();
        const FVector Velocity = Outward * Random.FRandRange(Lethal ? 150 : 100, Lethal ? 290 : 180);
        Effect->AddPiece(Outward * 5, FVector(Random.FRandRange(0.07f, 0.14f), 0.022f, 0.022f), Velocity.Rotation(),
            Index % 3 == 0 ? Highlight : Spark, Velocity, FVector(0, Random.FRandRange(-90, 90), 0));
    }
    Effect->FinishRewrite();
    if (Lethal && !bLowFlash) Pulse(World, Location, 80, FLinearColor(0.25f, 0.95f, 0.68f, 0.45f));
}

ARoguelitePresentation* ARoguelitePresentation::SpawnWarning(UWorld* World, const FVector& Ground, float Duration)
{
    ARoguelitePresentation* Effect = NewEffect(World, Ground + FVector(0, 0, 5));
    if (!Effect) return nullptr;
    Effect->Lifetime = Duration;
    Effect->bTelegraph = true;
    const FLinearColor Violet = RogueWarningArt::Spawn;
    const FLinearColor Light = RogueWarningArt::Pillar;
    Effect->AddArc(108.f,0.f,360.f,23.f,RogueWarningArt::Border,0.f);
    Effect->AddArc(108.f, 0.f, 360.f, 14.f, Violet, 1.f);
    Effect->AddPiece(FVector(0,0,80), FVector(.14f,.14f,1.60f), FRotator::ZeroRotator, Light);
    for (int32 Corner = 0; Corner < 4; ++Corner)
    {
        const FVector Out = Radial(Corner * 90.f + 45.f);
        Effect->AddLine(Out * 62.f, Out * 103.f, 13.f, Light, 5.f);
        Effect->AddPiece(Out * 103.f + FVector(0,0,25), FVector(.12f,.12f,.5f), FRotator::ZeroRotator, Violet);
    }
    return Effect;
}

void ARoguelitePresentation::Pulse(UWorld* World, const FVector& Location, float Radius, const FLinearColor& Color, float Duration)
{
    if (Duration<=0.f || !FMath::IsFinite(Radius)) return;
    Radius=FMath::Clamp(Radius,10.f,1000.f);
    auto* Effect=AcquireEffect(World,Location+FVector(0,0,2),RogueEffects::RingSegments,Radius);
    if (!Effect) return;
    Effect->Lifetime=Duration;
    Effect->bPulse=true;
    Effect->SetActorScale3D(FVector(.5,.5,1));
    if (Effect->RewriteIndex!=INDEX_NONE && Effect->RingRadius==Radius)
    {
        // The arc is unchanged. Restore the material (including any old
        // fade) before showing it, without resubmitting 48 transforms.
        Effect->RewriteIndex=INDEX_NONE;
        Effect->Palette[0]=Color;
        Effect->Materials[0]->SetVectorParameterValue(TEXT("Tint"),Color);
        Effect->Materials[0]->SetScalarParameterValue(TEXT("Opacity"),Color.A);
        Effect->SetActorHiddenInGame(false);
        Effect->SetActorTickEnabled(true);
        return;
    }
    Effect->RingRadius=Radius;
    Effect->AddArc(Radius,0,360,3.f,Color,0);
    Effect->FinishRewrite();
#if !UE_BUILD_SHIPPING
    static bool bSampled=false;
    if (!bSampled)
    {
        bSampled=true;
        if (FParse::Param(FCommandLine::Get(),TEXT("pressureaudit")))
        {
            UE_LOG(LogTemp,Display,TEXT("PULSE_LAYOUT segments=%d groups=%d pieces=%d valid=%d"),
                Effect->Visuals.Num(),Effect->Pieces.Num(),Effect->GetVisiblePieceCount(),
                int32(Effect->LayoutIsIntact(RogueEffects::RingSegments)));
        }
    }
#endif
}

void ARoguelitePresentation::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bIdle) return;
    if (bAwaitRelease && !WarningSource.IsValid()) { Destroy(); return; }
    Age += DeltaSeconds;
    if (Age >= Lifetime)
    {
        // A long frame can overshoot an entire release interval. The owner
        // removes its final bright frame on actual impact or cancellation.
        if (bAwaitRelease) Age = Lifetime;
        else
        {
            if (ReusableLayout && GetWorld())
                if (auto* Pool = GetWorld()->GetSubsystem<URogueliteEffectPool>(); Pool && Pool->Return(*this)) return;
            Destroy();
            return;
        }
    }
    const float Progress = GetProgress();
    if (bTelegraph || bAreaBoundary)
    {
        const auto Style = RogueEnemySignals::Read(GetWorld());
        for (int32 Index = 0; Index < Materials.Num(); ++Index)
            RogueWarningArt::Paint(Materials[Index],Palette[Index],Style,Progress);
    }
    else
    {
        const float Fade = FMath::Square(1 - Progress);
        for (int32 Index = 0; Index < Materials.Num(); ++Index)
            Materials[Index]->SetScalarParameterValue(TEXT("Opacity"), Palette[Index].A * Fade);
    }
    if (bPulse)
    {
        const float Scale = FMath::Lerp(0.5f, 1.25f, FMath::InterpEaseOut(0.0f, 1.0f, Progress, 2.0f));
        SetActorScale3D(FVector(Scale, Scale, 1));
    }
    if (bBurst)
    {
        for (const FVisualPiece& Piece : Visuals)
        {
            FTransform Transform = Piece.Initial;
            Transform.SetLocation(Piece.Initial.GetLocation() + Piece.Velocity * Age - FVector(0, 0, 190 * Age * Age));
            Transform.SetScale3D(Piece.Initial.GetScale3D() * FMath::Lerp(1.0f, 0.25f, Progress));
            Transform.SetRotation(FRotator(Piece.Spin.X * Age, Piece.Spin.Y * Age, Piece.Spin.Z * Age).Quaternion() * Piece.Initial.GetRotation());
            Pieces[Piece.Group]->UpdateInstanceTransform(Piece.Instance, Transform, false, false, true);
        }
        for (UInstancedStaticMeshComponent* Group : Pieces) Group->MarkRenderInstancesDirty();
    }
}

void RogueExpedition::Sound(const UObject* Context, FName Cue, const FVector& Position)
{
    if (!Context || !Context->GetWorld()) return;
    ARoguelitePresentation::Sound(Context->GetWorld(),Cue,Position,1.f);
}

void ARoguelitePresentation::Sound(UWorld* World, FName Cue, const FVector& Location, float Volume)
{
    LastDispatchedSound.Reset();
    if (!World || World->bIsTearingDown || Volume <= 0 || !World->bAllowAudioPlayback || !GEngine || !GEngine->UseSound()) return;
    // A multi-target sweep should sound like one contact, not several stacked copies.
    static TWeakObjectPtr<UWorld> LastWorld;
    static TMap<FName, float> LastPlayback;
    static float WarnUntil = -1;
    if (LastWorld.Get() != World) { LastWorld = World; LastPlayback.Reset(); WarnUntil=-1; }
    const float Now = World->GetRealTimeSeconds();
    const FString Name = Cue.ToString();
    const bool bWeapon = Name.Len()==7 && Name.StartsWith(TEXT("Weapon")) && Name[6]>='0' && Name[6]<='5';
    const bool bImportant = Cue==TEXT("Dive") || Cue==TEXT("Charge") || Cue==TEXT("Bow") || Cue==TEXT("Vent") ||
        Cue==TEXT("Bell") || Cue==TEXT("Ripple") ||
        Cue==TEXT("Hammer") || Cue==TEXT("Pulse") || Cue==TEXT("BossPhase") || Cue==TEXT("Warning") || Cue==TEXT("GuardBreak");
    if (const auto* PC=Cast<ARoguelitePlayerController>(World->GetFirstPlayerController()))
        Volume *= PC->Controls.Master*PC->Controls.Effects;
    if (Volume<=.0001f) return;
    if (bImportant) WarnUntil = Now+.7f;
    const bool bFootfall = Name.StartsWith(TEXT("Step")) || Name.StartsWith(TEXT("Land"));
    if (!bImportant && Now<WarnUntil && (bWeapon || bFootfall || Cue==TEXT("Hit") || Cue==TEXT("Coin")))
        Volume*=bFootfall?.25f:.42f;
    const float Gap=Cue==TEXT("Coin")?.12f:Cue==TEXT("Select")?.06f:Cue==TEXT("Stamina")?.38f:.035f;
    if (const float* Last = LastPlayback.Find(Cue); Last && Now >= *Last && Now - *Last < Gap) return;
    LastPlayback.Add(Cue, Now);
    static TMap<FName, TWeakObjectPtr<USoundBase>> Cache;
    // Fire rate limiting belongs to the action. The cache is per recording.
    FName Voice=Cue;
    if (bWeapon)
    {
        const int32 Family=Name[6]-'0';
        if (const auto* Hero=Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(World,0)))
            Voice=RogueFoley::Weapon(Family,Hero->GetWeaponVariant(Family));
    }
    USoundBase* Asset = Cache.FindRef(Voice).Get();
    if (!Asset)
    {
        const FString Stem = Voice.ToString();
        const FString Path = FString::Printf(TEXT("/Game/Roguelite/Audio/SFX_%s.SFX_%s"), *Stem, *Stem);
        Asset = LoadObject<USoundBase>(nullptr, *Path);
        if (!Asset)
        {
            static TSet<FName> Reported;
            if (!Reported.Contains(Cue)) { Reported.Add(Cue); UE_LOG(LogTemp, Warning, TEXT("Missing cue %s. Check the combat and expedition audio manifests."), *Path); }
            return;
        }
        Cache.Add(Voice, Asset);
    }
    if (Cue == TEXT("Upgrade") || (!bImportant && Location.IsNearlyZero()) || Cue==TEXT("Wedge") || Cue==TEXT("BurstReady") || Cue==TEXT("Trade") || Cue==TEXT("Chest"))
    {
        LastDispatchedSound = UGameplayStatics::SpawnSound2D(World, Asset, FMath::Clamp(Volume, 0.0f, 1.5f) * 0.65f);
        return;
    }
    static TWeakObjectPtr<USoundAttenuation> CachedAttenuation;
    USoundAttenuation* Attenuation = CachedAttenuation.Get();
    if (!Attenuation)
    {
        Attenuation = NewObject<USoundAttenuation>(GetTransientPackage());
        Attenuation->Attenuation.bAttenuate = true;
        Attenuation->Attenuation.bSpatialize = true;
        Attenuation->Attenuation.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
        Attenuation->Attenuation.AttenuationShape = EAttenuationShape::Sphere;
        Attenuation->Attenuation.AttenuationShapeExtents = FVector(900, 0, 0);
        Attenuation->Attenuation.FalloffDistance = 2200;
        CachedAttenuation = Attenuation;
    }
    const float Pitch = bFootfall ? 1.f+.049f*FMath::Sin(Now*17.81f) : FMath::FRandRange(.975f,1.025f);
    LastDispatchedSound = UGameplayStatics::SpawnSoundAtLocation(World, Asset, Location, FRotator::ZeroRotator,
        FMath::Clamp(Volume, 0.0f, 1.5f) * 0.65f, Pitch, 0, Attenuation, nullptr, true);
}

UAudioComponent* ARoguelitePresentation::GetLastDispatchedSound()
{
    return LastDispatchedSound.Get();
}
