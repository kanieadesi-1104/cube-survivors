#pragma once

#if !UE_BUILD_SHIPPING
class UWorld;
namespace InterfaceAudit
{
    void Tick(UWorld* World,int Process);
}
#endif
