#pragma once
#include "CoreMinimal.h"

namespace RogueNotes
{
    // Archive order follows the route, independent of the room ID ordering.
    constexpr int32 Count=9;
    struct FLetter
    {
        const TCHAR* Title;
        const TCHAR* Lines[3];
        const TCHAR* Postscript;
    };
    constexpr int32 Index(int32 Floor,int32 Room)
    {
        const int32 Visit=Room==0 ? 0 : Room==7 ? 1 : Room==3 ? 2 : INDEX_NONE;
        return Floor>=1 && Floor<=3 && Visit>=0 ? (Floor-1)*3+Visit : INDEX_NONE;
    }
    const FLetter& At(int32 Index);
    FString Hint(int32 Index);
}
