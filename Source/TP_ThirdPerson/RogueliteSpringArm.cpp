#include "RogueliteSpringArm.h"

FVector URogueliteSpringArm::BlendLocations(const FVector& Desired, const FVector& Hit, bool bBlocked, float Dt)
{
    const FVector Pivot=GetComponentLocation()+TargetOffset;
    const double Length=FVector::Dist(Desired,Pivot);
    const float Safe=bBlocked && Length>1 ? FMath::Clamp(float(FVector::Dist(Hit,Pivot)/Length),0.f,1.f) : 1.f;
    const bool bReset=Dt<=0 || FVector::DistSquared(Pivot,PreviousPivot)>FMath::Square(360.);
    PreviousPivot=Pivot;
    // Immediately respect the hard stop. Ease back out over ~0.2 s and keep
    // a small cushion on the wall to avoid oscillating at the trace boundary.
    if (bReset || Extension>=Safe) Extension=Safe;
    else Extension=FMath::Lerp(Extension,Safe,1.f-FMath::Exp(-16.f*Dt));
    if (Safe-Extension<.002f) Extension=Safe;
    return Extension<1.f ? FMath::Lerp(Pivot,Desired,Extension) : Desired;
}
