#include "RogueliteFoley.h"
#include "RogueliteMVP.h"
#include "RogueliteDungeon.h"
#include "RogueliteRegionPlans.h"
#include "RoguelitePresentation.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Sound/SoundBase.h"
#include "GameFramework/CharacterMovementComponent.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#endif

namespace RogueFoley
{
    EGround Surface(int32 Floor, const FRogueliteRoom* Room, const FVector& Center, bool OnDeck)
    {
        if (Floor==0 || OnDeck || (Floor==2 && Room && RogueRegion::OnTidePier(*Room,Center))) return EGround::Board;
        if (Floor>=3) return EGround::Iron;
        if (Floor==2 && Room && RogueRegion::InShallows(*Room,Center)) return EGround::Water;
        return EGround::Stone;
    }

    FName Contact(EGround Material, bool Right, bool Landing)
    {
        static const FName Cues[][3]={
            {TEXT("StepStoneL"),TEXT("StepStoneR"),TEXT("LandStone")},
            {TEXT("StepBoardL"),TEXT("StepBoardR"),TEXT("LandBoard")},
            {TEXT("StepIronL"),TEXT("StepIronR"),TEXT("LandIron")},
            {TEXT("StepWaterL"),TEXT("StepWaterR"),TEXT("LandWater")}
        };
        return Cues[int32(Material)][Landing ? 2 : int32(Right)];
    }

    FName Weapon(int32 Family, int32 Variant)
    {
        static const FName Cues[][3]={
            {TEXT("Weapon0"),TEXT("Weapon0V1"),TEXT("Weapon0V2")},
            {TEXT("Weapon1"),TEXT("Weapon1V1"),TEXT("Weapon1V2")},
            {TEXT("Weapon2"),TEXT("Weapon2V1"),TEXT("Weapon2V2")},
            {TEXT("Weapon3"),TEXT("Weapon3V1"),TEXT("Weapon3V2")},
            {TEXT("Weapon4"),TEXT("Weapon4V1"),TEXT("Weapon4V2")},
            {TEXT("Weapon5"),TEXT("Weapon5V1"),TEXT("Weapon5V2")}
        };
        return Cues[FMath::Clamp(Family,0,5)][FMath::Clamp(Variant,0,2)];
    }

    void AppendBank(TArray<FString>& Names)
    {
        for (int32 SurfaceId=0;SurfaceId<4;++SurfaceId)
        {
            const auto Material=EGround(SurfaceId);
            Names.Add(Contact(Material,false,false).ToString());
            Names.Add(Contact(Material,true,false).ToString());
            Names.Add(Contact(Material,false,true).ToString());
        }
        for (int32 Family=0;Family<6;++Family)
            for (int32 Variant=0;Variant<3;++Variant)
                Names.Add(Weapon(Family,Variant).ToString());
    }
}

void ARoguelitePlayerCharacter::FootContact(bool bRight, bool bLanding, float Speed, AActor* FloorActor)
{
    using namespace RogueFoley;
    UWorld* World=GetWorld();
    if (!World || !World->bAllowAudioPlayback || !GEngine || !GEngine->UseSound() ||
        !IsLocallyControlled() || bDead || IsHidden() || IsDashing() || !FloorActor) return;
    const auto* PC=Cast<ARoguelitePlayerController>(GetController());
    const auto* Mode=World->GetAuthGameMode<ARogueliteGameMode>();
    if (!PC || PC->GetMenuScreen()!=ERogueliteMenuScreen::None || !Mode || Mode->IsRunOver()) return;

    // Sample the actual support under the capsule. A low ramp beside the
    // water, or a dry wooden bridge above it, must never sound like water.
    const auto* Dungeon=Mode->IsInCamp() ? nullptr : Mode->GetDungeon();
    const int32 Floor=Dungeon ? Dungeon->GetFloorNumber() : 0;
    const FRogueliteRoom* Room=nullptr;
    if (Floor==2 && Dungeon && Dungeon->GetRooms().IsValidIndex(Dungeon->GetCurrentRoomId()))
        Room=&Dungeon->GetRooms()[Dungeon->GetCurrentRoomId()];
    const EGround Ground=Surface(Floor,Room,GetActorLocation(),FloorActor->ActorHasTag(TEXT("TideBridge")));
    const FVector Sole=GetActorLocation()+GetActorRightVector()*(bLanding?0.:bRight?14.:-14.)
        -FVector(0,0,GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const float Strength=bLanding?FMath::Clamp(Speed/790.f,.45f,.88f):FMath::Clamp(Speed/1060.f,.22f,.67f);
    ARoguelitePresentation::Sound(World,Contact(Ground,bRight,bLanding),Sole,Strength);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueTraversalSoundTest,"Roguelite.Expedition.Sound.FootfallsAndForms",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FRogueTraversalSoundTest::RunTest(const FString& Parameters)
{
    using namespace RogueFoley;
    TArray<FString> Bank;
    AppendBank(Bank);
    TSet<FString> Seen;
    for (const auto& Name : Bank)
    {
        Seen.Add(Name);
        const FString Path=FString::Printf(TEXT("/Game/Roguelite/Audio/SFX_%s.SFX_%s"),*Name,*Name);
        TestNotNull(*Name,LoadObject<USoundBase>(nullptr,*Path));
    }
    TestEqual(TEXT("Six families, eighteen voicings and twelve ground contacts"),Seen.Num(),30);
    FRogueliteRoom Room;
    Room.Center=FVector(2400,3300,0);
    Room.HalfExtent=FVector2D(1500,1600);
    Room.Type=ERogueliteRoomType::Boss;
    const FVector Wet=Room.Center+FVector(90,562,90);
    TestTrue(TEXT("Dry stone in the first region"),Surface(1,&Room,Wet,false)==EGround::Stone);
    TestTrue(TEXT("No splashing in the hub"),Surface(0,nullptr,Wet,false)==EGround::Board);
    TestTrue(TEXT("Central walkway stays dry"),Surface(2,&Room,Room.Center,true)==EGround::Board);
    TestTrue(TEXT("Low bank splashes"),Surface(2,&Room,Wet,false)==EGround::Water);
    TestTrue(TEXT("Raised stone stays dry"),Surface(2,&Room,Wet+FVector(0,0,55),false)==EGround::Stone);
    TestTrue(TEXT("The dam overrides water"),Surface(2,&Room,Room.Center+FVector(620,650,90),false)==EGround::Stone);
    TestTrue(TEXT("The core uses metal"),Surface(4,nullptr,Wet,false)==EGround::Iron);
    Room.Type=ERogueliteRoomType::Shop;
    const FVector Service=RogueRegion::ServicePoint(Room);
    for (const int32 Side : {-1,1})
    {
        const FVector Pier=Service+FVector(Side<0 ? 4 : 432,Side*542,90);
        TestTrue(TEXT("A wooden pier covers each side of the tide station"),
            Surface(2,&Room,Pier,false)==EGround::Board && !RogueRegion::InShallows(Room,Pier));
        TestTrue(TEXT("Stepping off its edge leaves the planks"),
            Surface(2,&Room,Pier-FVector(205,0,0),false)!=EGround::Board);
    }
    return true;
}
#endif
