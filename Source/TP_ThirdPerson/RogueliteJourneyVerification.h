#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "RogueliteJourneyVerification.generated.h"

// Explicit -p1verify integration fixture. Combat clearing is injected; camp input is real.
UCLASS()
class ARogueliteJourneyVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteJourneyVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    void Check(bool bPassed, const TCHAR* Message);
    void Next(int32 Step, double Delay = .2);
    void Shot(const TCHAR* Name);
    int32 Phase = 0, RoomId = 1, Locks = 0;
    double ReadyAt = 0, Started = 0;
    FVector Before;
    double FrozenTime = 0;
#if !UE_BUILD_SHIPPING
    void TickPracticeAudit();
    struct FPracticeAudit
    {
        enum class EStage : uint8 { Boot, Setup, Title, Camp, Start, Warning, Detail, Verify, Restore, Done };
        EStage Stage = EStage::Boot;
        int32 Id = -1, Warnings = 0, Details = 0, Images = 0;
        int32 Points = 0, History = 0, Palette = 0;
        uint32 Discovered = 0;
        bool bRendered = false, bDetail = false, bLowFlash = false, bGunner = false;
        double StartTime = 0, EnteredAt = 0, RequestedAt = 0;
        float Life = 0, Shield = 0;
        FString Directory, PendingImage;
    } PracticeAudit;
#endif
};
