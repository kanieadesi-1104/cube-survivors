#pragma once

#if !UE_BUILD_SHIPPING
class UWorld;
namespace ChallengeAudit
{
    void Tick(UWorld* World, int Process);
}
#endif
