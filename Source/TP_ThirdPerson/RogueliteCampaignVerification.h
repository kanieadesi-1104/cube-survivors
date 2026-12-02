#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteCampaignVerification.generated.h"

class ARogueliteChest;
class ACameraActor;
class ARogueliteDungeon;
class ARogueliteEnemy;
class ARogueliteGameMode;
class ARoguelitePlayerCharacter;
class ARoguelitePlayerController;
struct FRogueliteRoom;

UCLASS()
class ARogueliteCampaignVerification : public AActor
{
    GENERATED_BODY()
public:
    ARogueliteCampaignVerification();
    virtual void Tick(float DeltaSeconds) override;
private:
    enum class EStep { Menu, Walk, Shield, DodgeA, DodgeB, DodgeEmpty, Floor, Room, Approach, Waves, Chest, Collect, Between, End };
    void Check(bool Result, const FString& What);
    void Next(EStep InStep);
    void Finish();
    void Key(FKey InKey, bool Press);
    void ReleaseNextFrame(FKey InKey);
    void Place(const FVector& FloorPoint);
    void Shot(const TCHAR* Name);
    bool VerifyFloor();
    void ObserveWaves(const FRogueliteRoom& Room);
    void ObserveChest();
    void StartRoom();
    void AuditSeeds();
    void AuditFloor();
    void CaptureFloor(const FRogueliteRoom& Room);
    bool ObserveAir(const FRogueliteRoom& Room, const TArray<ARogueliteEnemy*>& Alive);
    bool SetInspectionCamera(FVector Eye, FVector Target, float FieldOfView);
    void EndInspectionCamera();
    bool bRegionAudit = false;
    TSet<int32> CapturedFloors, CapturedFliers, SoleAirClears;
    TWeakObjectPtr<ARogueliteEnemy> PhotoTarget;
    float PhotoStart = 0, SoleAirSince = -1;
    bool bSoleAirObserved = false;
    TWeakObjectPtr<ACameraActor> InspectionCamera;
    ARoguelitePlayerController* PC = nullptr;
    ARoguelitePlayerCharacter* Player = nullptr;
    ARogueliteGameMode* Mode = nullptr;
    ARogueliteDungeon* Dungeon = nullptr;
    TWeakObjectPtr<ARogueliteChest> Loot;
    TArray<FKey> PendingRelease;
    TSet<int32> Bosses;
    TSet<int32> EnemyKinds;
    TArray<FVector> MarkedSites;
    TWeakObjectPtr<ACameraActor> OverviewCamera;
    bool bOverviewTaken = false;
    float WarningStart = 0;
    TSet<FString> Layouts;
    TArray<int32> Route;
    EStep Step = EStep::Menu;
    FVector PositionBefore = FVector::ZeroVector;
    float StepAge = 0, Delay = 0, FirstDash = 0, TopAngle = 0;
    int32 Floor = 0, RoomId = INDEX_NONE, LastWave = 0, LastWaveSize = 0, Collected = 0, Cases = 0, Failures = 0;
    int32 GoldAtOpen = 0;
    double Started = 0;
    bool bClosing = false, bRewardSeen = false, bRendered = false;
    FString CaptureDirectory;
};

