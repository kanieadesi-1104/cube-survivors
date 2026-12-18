#include "RogueliteEffectPool.h"
#include "RoguelitePresentation.h"
#include "Engine/World.h"

ARoguelitePresentation* URogueliteEffectPool::Take(int32 Layout,float Radius)
{
    if (bClosing || Layout < 2 || Layout >= int32(UE_ARRAY_COUNT(Idle))) return nullptr;
#if !UE_BUILD_SHIPPING
    if (Layout == 2) ++Traces;
    else if (Layout==RogueEffects::RingSegments) ++Rings;
    else ++Impacts;
#endif
    auto& Free = Idle[Layout];
    // An exact radius retains every relative transform. Inspect a small
    // tail only, keeping lookup bounded when many volleys expire together.
    if (Layout==RogueEffects::RingSegments)
    {
        for (int32 I=Free.Num()-1; I>=FMath::Max(0,Free.Num()-12); --I)
        {
            auto* Entry=Free[I].Get();
            if (Entry && Entry->RingRadius==Radius)
            {
                if (I!=Free.Num()-1) Free.Swap(I,Free.Num()-1);
                break;
            }
        }
    }
    while (!Free.IsEmpty())
    {
        auto* Effect = Free.Pop(EAllowShrinking::No).Get();
        if (!Effect || Effect->IsActorBeingDestroyed() || !Effect->bIdle || Effect->GetWorld() != GetWorld()) continue;
        Effect->bIdle = false;
        if (!Effect->LayoutIsIntact(Layout))
        {
            Effect->Destroy();
            continue;
        }
#if !UE_BUILD_SHIPPING
        if (Layout==2) ++TraceReuse;
        else if (Layout==RogueEffects::RingSegments)
        {
            ++RingReuse;
            if (Effect->RingRadius==Radius) ++ExactRadii;
        }
        else ++ImpactReuse;
#endif
        // Cancel the old idle timeout before the same actor becomes visible.
        Effect->SetLifeSpan(0.f);
        return Effect;
    }
    return nullptr;
}

bool URogueliteEffectPool::Return(ARoguelitePresentation& Effect)
{
    const int32 Layout = Effect.ReusableLayout;
    if (bClosing || Layout < 2 || Layout >= int32(UE_ARRAY_COUNT(Idle)) || Effect.bIdle ||
        !GetWorld() || GetWorld()->bIsTearingDown) return false;
    if (!Effect.LayoutIsIntact(Layout))
    {
#if !UE_BUILD_SHIPPING
        static bool bReportedRing=false;
        if (Layout==RogueEffects::RingSegments && !bReportedRing)
        {
            bReportedRing=true;
            UE_LOG(LogTemp,Warning,TEXT("PULSE_LAYOUT rejected ring segments=%d groups=%d materials=%d visible=%d"),
                Effect.Visuals.Num(),Effect.Pieces.Num(),Effect.Materials.Num(),Effect.GetVisiblePieceCount());
        }
#endif
        return false;
    }
    auto& Free = Idle[Layout];
    const int32 Limit = Layout==RogueEffects::RingSegments ? 192 :
        Layout==2 ? 128 : Layout==3 || Layout==7 ? 144 : 12;
    if (Free.Num() >= Limit) return false;
    Effect.bIdle = true;
    Effect.SetActorTickEnabled(false);
    Effect.SetActorHiddenInGame(true);
    Effect.SetLifeSpan(Layout==RogueEffects::RingSegments || Layout==7 || Layout==3 ? .85f : .25f);
    Free.Add(&Effect);
#if !UE_BUILD_SHIPPING
    int32 NumIdle = 0;
    for (const auto& Bin : Idle) NumIdle += Bin.Num();
    PeakIdle = FMath::Max(PeakIdle,NumIdle);
#endif
    return true;
}

void URogueliteEffectPool::Remove(ARoguelitePresentation& Effect)
{
    const int32 Layout = Effect.ReusableLayout;
    if (Layout < 2 || Layout >= int32(UE_ARRAY_COUNT(Idle))) return;
    Idle[Layout].RemoveAllSwap([&](const auto& Weak)
    {
        return !Weak.IsValid() || Weak.Get() == &Effect;
    },EAllowShrinking::No);
}

void URogueliteEffectPool::Clear()
{
    for (auto& Free : Idle) Free.Empty();
}

void URogueliteEffectPool::OnWorldEndPlay(UWorld& InWorld)
{
    // The world routes EndPlay to all its actors, including the hidden ones.
    bClosing = true;
    Clear();
    Super::OnWorldEndPlay(InWorld);
}

void URogueliteEffectPool::Deinitialize()
{
    bClosing = true;
    Clear();
    Super::Deinitialize();
}

#if !UE_BUILD_SHIPPING
void URogueliteEffectPool::StartSample()
{
    Traces = TraceReuse = Impacts = ImpactReuse = PeakIdle = 0;
    Rings = RingReuse = ExactRadii = 0;
    for (const auto& Bin : Idle) PeakIdle += Bin.Num();
}

void URogueliteEffectPool::LogSample(const FString& Scene) const
{
    UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT EFFECT_POOL scene=%s traces=%d trace_reuse=%d impacts=%d impact_reuse=%d peak_idle=%d"),
        *Scene,Traces,TraceReuse,Impacts,ImpactReuse,PeakIdle);
    UE_LOG(LogTemp, Display, TEXT("PRESSURE_AUDIT RING_POOL scene=%s rings=%d reused=%d same_radius=%d"),
        *Scene,Rings,RingReuse,ExactRadii);
}
#endif
