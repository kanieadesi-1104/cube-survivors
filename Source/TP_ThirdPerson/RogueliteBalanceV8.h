#pragma once

#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace RogueV8
{
    enum class EProfile : uint8 { Legacy, Behavior, Reference };

    inline EProfile Profile()
    {
        static const EProfile Selected = []
        {
#if !UE_BUILD_SHIPPING
            FString Value;
            FParse::Value(FCommandLine::Get(), TEXT("v8profile="), Value);
            if (Value.Equals(TEXT("Legacy"), ESearchCase::IgnoreCase)) return EProfile::Legacy;
            if (Value.Equals(TEXT("A"), ESearchCase::IgnoreCase)) return EProfile::Behavior;
#endif
            return EProfile::Reference;
        }();
        return Selected;
    }

    inline bool UseBehavior() { return Profile() != EProfile::Legacy; }
    inline bool UseReferenceStats() { return Profile() == EProfile::Reference; }
    inline const TCHAR* ProfileName()
    {
        if (!UseBehavior()) return TEXT("Legacy");
        return UseReferenceStats() ? TEXT("B") : TEXT("A");
    }
}
