#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"
#include "RogueliteWeaponVerification.generated.h"

class ARoguelitePlayerController;
class ARoguelitePlayerCharacter;
class ARogueliteEnemy;
class ARogueliteHostileProjectile;
class UStaticMeshComponent;
class ACameraActor;

UCLASS()
class TP_THIRDPERSON_API ARogueliteWeaponVerification : public AActor
{
	GENERATED_BODY()
public:
	ARogueliteWeaponVerification();
	virtual void Tick(float DeltaSeconds) override;
private:
	void Check(bool Passed, const TCHAR* Label);
	void Advance(int32 Phase, float Delay = 0);
	void Key(FKey Code, bool Press);
	void Finish();
	void AimAtHead();
	void PrepareWeapon();
	bool HasAuthoredMesh(int32 Family) const;
	void EndWeapon();
	bool BeginPortraits();
	void TickPortraits();
	bool FramePortrait(int32 Family, int32 Variant);
	bool CheckPortrait(int32 Family);
	TWeakObjectPtr<ACameraActor> PortraitCamera;
	TWeakObjectPtr<AActor> PortraitBay;
	FString PortraitFolder, PortraitFile;
	FDateTime PreviousWrite;
	int32 PortraitIndex = 0, PortraitMask = 0, PortraitRetry = 0;
	double PortraitRequestedAt = 0.;
	float PortraitPixels = 0;
	bool bPortraitHUD = false;
	ARoguelitePlayerController* PC = nullptr;
	ARoguelitePlayerCharacter* Hero = nullptr;
	TWeakObjectPtr<ARogueliteEnemy> Target;
	TWeakObjectPtr<ARogueliteEnemy> KnifeDummy;
	TArray<TWeakObjectPtr<ARogueliteEnemy>> Crowd;
	TArray<float> CrowdHealth;
	TWeakObjectPtr<ARogueliteHostileProjectile> Bolt;
	UStaticMeshComponent* Weapon = nullptr;
	FTransform Rest;
	float Deadline = 0, BeforeHealth = 0;
	double Started = 0;
	double MenuOpenedAt = 0;
	int32 Stage = 0, Index = 0, Failures = 0, BeforeShots = 0, BeforeDeflections = 0;
	bool bSawAnimation = false;
	int32 KnifeCase = 0;
	float FirstKnifeHitTime = 0;
	int32 EnemySample = 0, LandedHits = 0;
	float MeasuredHealth = 0, StartStamina = 0, StartTime = 0;
};
