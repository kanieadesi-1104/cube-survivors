#pragma once

#include "CoreMinimal.h"

struct FExpeditionPage;
namespace SurveyArt
{
    struct FPaint;
    int32 RouteListTop(const FExpeditionPage& Model);
    void DrawRouteBook(FPaint& P,const FExpeditionPage& Model);
}
