#pragma once

#include "CoreMinimal.h"

struct FExpeditionProfile;

namespace RogueUI
{
    // The launch kit is public record data. Never deserialize player state
    // or amend the active run just to render a title-screen figure.
    struct FTitleLoadout
    {
        FTitleLoadout(const FExpeditionProfile& Profile, int32 Selected, bool bFirst);
        int32 Role, Weapon, Form, Skill, Outfit;
        bool bResume;
        int32 Appearance() const { return (((Weapon*3+Form)*2+Skill)*4+Outfit); }
    };
}
