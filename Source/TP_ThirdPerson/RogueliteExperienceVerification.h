#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteExperienceVerification.generated.h"

class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteGameMode;
class ARogueliteEnemy;
class AStaticMeshActor;
class USceneComponent;

// Opt-in behavior regression. Fixtures are isolated; input and combat use production paths.
UCLASS()
class ARogueliteExperienceVerification : public AActor
{
	GENERATED_BODY()
public:
	ARogueliteExperienceVerification();
	virtual void Tick(float DeltaSeconds) override;
private:
	void Check(bool Condition, const TCHAR* Label);
	void Finish();
	void Key(FKey Code, bool Down);
	void Mouse(FKey Axis, float Amount, float DeltaSeconds);
	void ResetCombat(const FVector& EnemyLocation);
	void ObserveSwing();
	void CheckSwing(const TCHAR* Label);
	void BeginWrapFixture();
	void ObserveWorldContinuity(float DeltaSeconds);
	void StartCameraProbe(int32 Next);
	void Advance(int32 Next, float Delay = 0);
	ARoguelitePlayerController* PC = nullptr;
	ARoguelitePlayerCharacter* Player = nullptr;
	ARogueliteGameMode* Mode = nullptr;
	TWeakObjectPtr<ARogueliteEnemy> Target;
	TWeakObjectPtr<AStaticMeshActor> Wall;
	TWeakObjectPtr<USceneComponent> ObservedWeapon;
	TWeakObjectPtr<USceneComponent> ObservedGrip;
	FTransform GripRest;
	FQuat PreviousWorldRotation = FQuat::Identity;
	FVector PreviousGripLocation = FVector::ZeroVector;
	FVector PreviousRootLocation = FVector::ZeroVector;
	float PreviousWrappedOffset = 0;
	float LargestRotationStep = 0;
	int32 WrapVariant = 0;
	int32 WorldSamples = 0;
	bool bCrossedYawSeam = false;
	bool bWorldSnap = false;
	int32 Stage = 0;
	int32 LastCycles = 0;
	int32 ClosedCycles = 0;
	int32 DamageEvents = 0;
	int32 MoveIndex = 0;
	int32 CameraSamples = 0;
	int32 CameraDrainFrames = 0;
	double Started = 0;
	double Deadline = 0;
	float PreviousHP = 0;
	float ClockBefore = 0;
	float PhaseBefore = 0;
	float LowSensitivityYaw = 0;
	float PitchNormal = 0;
	bool bSwingMoved = false;
	bool bEarlyDamage = false;
	bool bOutsideSweepDamage = false;
	bool bDoubleHit = false;
	bool bPoseDrift = false;
	bool bPausedCycle = false;
	bool bCapturedPause = false;
	int32 LastHitCycle = INDEX_NONE;
	FTransform PoseBefore;
	FVector PositionBefore = FVector::ZeroVector;
	FRotator RotationBefore = FRotator::ZeroRotator;
};
