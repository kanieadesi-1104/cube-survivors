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
    enum class EStep { Menu, Walk, Shield, DodgeA, DodgeB, DodgeEmpty, Survey, Floor, Room, Approach,
        Enter, Service, Bridge, Waves, Chest, Collect, Between, Exit, Final, End };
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
    void NextSurvey();
    void AuditCrossings();
    void AuditEvent(FRogueliteRoom& Room);
    void AuditTrading();
    bool SweepLane(FVector Start, FVector End, float Rise);
    void ObserveService();
    void ObserveBridge();
    void ObserveExit();
    void ObserveCore(ARogueliteEnemy* Core);
    bool Pick(int32 Index);
    bool Selectable(int32 Index) const;
    void CompleteService();
    void CheckVictory();
    TArray<FIntVector> Surveys;
    TSet<int32> TraversedTemplates;
    TSet<int32> SurveyedEvents;
    bool bEventAudit = false;
    int32 OriginalSeed = 0, TraversedDoors = 0, TraversedSlopes = 0;
    int32 Stations = 0, Events = 0, BridgeStep = 0, BossPhase = 0, HeldWedges = 0;
    int32 BalanceAtService = 0, GoldGranted = 0;
    bool bHolding = false, bCancelled = false, bCheckedReset = false;
    FVector EntryHeading = FVector::ForwardVector;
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

