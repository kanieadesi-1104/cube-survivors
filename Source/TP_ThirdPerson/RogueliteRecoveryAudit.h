#pragma once
#include "CoreMinimal.h"

#if !UE_BUILD_SHIPPING
namespace RecoveryAudit
{
    void Tick(UWorld* World, int32 Process);
}
#endif
