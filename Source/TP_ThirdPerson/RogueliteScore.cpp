#include "RogueliteScore.h"
#include "RogueliteFoley.h"
#include "RogueliteMVP.h"
#include "RogueliteDungeon.h"
#include "Components/AudioComponent.h"
#include "Engine/AssetManager.h"
#include "Engine/Engine.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Quartz/AudioMixerClockHandle.h"
#include "Quartz/QuartzSubsystem.h"
#include "Sound/SoundWave.h"

namespace RogueMusic
{
    struct FTheme { const TCHAR* Id; float Tempo; int32 Tracks; };
    constexpr FTheme Score[] = {
        {TEXT("Camp"),80,1}, {TEXT("Gate"),100,3}, {TEXT("Tide"),96,3}, {TEXT("Furnace"),120,3},
        {TEXT("Axis"),144,3}, {TEXT("Sentinel"),128,3}, {TEXT("Dawn"),80,1}
    };
    constexpr const TCHAR* Layers[] = {TEXT("Base"),TEXT("Drive"),TEXT("Edge")};
    FString Path(const FString& Id)
    {
        return FString::Printf(TEXT("/Game/Roguelite/Audio/%s.%s"),*Id,*Id);
    }
    FString Stem(const FTheme& Theme, int32 Track)
    {
        return FString::Printf(TEXT("MUS_%s_%s"),Theme.Id,Layers[Track]);
    }
    FString Bed(int32 Area)
    {
        return FString::Printf(TEXT("AMB_%s"),Score[Area].Id);
    }
    UAudioComponent* Create(UWorld* World,const FString& Id)
    {
        USoundWave* Asset = LoadObject<USoundWave>(nullptr,*Path(Id));
        if (!Asset || !Asset->bLooping)
        {
            UE_LOG(LogTemp,Warning,TEXT("SCORE invalid loop %s"),*Id);
            return nullptr;
        }
        return UGameplayStatics::CreateSound2D(World,Asset,.0001f,1,0,nullptr,false,false);
    }
    void Release(UAudioComponent* Part, float Time)
    {
        if (!IsValid(Part)) return;
        Part->bAutoDestroy=true;
        if (Time>0 && Part->IsPlaying()) Part->FadeOut(Time,0,EAudioFaderCurve::SCurve);
        else { Part->Stop(); Part->DestroyComponent(); }
    }
}

bool URogueliteScore::DoesSupportWorldType(EWorldType::Type Type) const
{
    return Type==EWorldType::Game || Type==EWorldType::PIE;
}

TStatId URogueliteScore::GetStatId() const
{
    RETURN_QUICK_DECLARE_CYCLE_STAT(URogueliteScore,STATGROUP_Tickables);
}

void URogueliteScore::WarmBank()
{
    using namespace RogueMusic;
    TArray<FSoftObjectPath> Files;
    for (const FTheme& Theme:Score)
        for (int32 I=0; I<Theme.Tracks; ++I) Files.Emplace(Path(Stem(Theme,I)));
    for (int32 I=0; I<=4; ++I) Files.Emplace(Path(Bed(I)));
    // Small one-shots should already be resident before the first encounter.
    FString Names=TEXT("Back Bell BossPhase Bow Burst BurstEnd BurstReady Charge Chest Coin Confirm Dash Deflect Dive Empty GuardBreak GuardRestore Guide Hammer Headshot Heal Hit Hurt Keeper Kill Locked Map MapPin Mechanic Pulse React Reload ReloadCancel ReloadDone Ripple Select Skill0 Skill1 Skill2 Skill3 Stamina Swap Trade Upgrade Vent Warning Wedge");
    TArray<FString> Cues;
    Names.ParseIntoArrayWS(Cues);
    RogueFoley::AppendBank(Cues);
    for (const FString& Cue:Cues) Files.Emplace(Path(TEXT("SFX_")+Cue));
    Bank = UAssetManager::GetStreamableManager().RequestAsyncLoad(MoveTemp(Files));
}

void URogueliteScore::StopSong(float Seconds)
{
    for (UAudioComponent* Part:Stems) RogueMusic::Release(Part,Seconds);
    Stems.Reset();
    if (Transport)
    {
        if (auto* Quartz=UQuartzSubsystem::Get(GetWorld()))
        {
            auto* Handle=Transport.Get();
            Quartz->DeleteClockByHandle(this,Handle);
        }
        Transport=nullptr;
    }
}

void URogueliteScore::BeginSong(int32 Next, double Now)
{
    using namespace RogueMusic;
    StopSong(.84f);
    Song=Next;
    Bar=0;
    Start=Now;
    const FTheme& Theme=Score[Song];
    // Create all voices first, then arm them on the same stopped clock.
    // Muted stems have PlayWhenSilent set in the importer.
    for (int32 I=0; I<Theme.Tracks; ++I)
    {
        Applied[I]=-1;
        Stems.Add(Create(GetWorld(),Stem(Theme,I)));
        Intensity[I]=0;
    }
    if (auto* Quartz=UQuartzSubsystem::Get(GetWorld()); Quartz && Quartz->IsQuartzEnabled())
    {
        const FName Id(*FString::Printf(TEXT("Survey_%u_%s"),GetUniqueID(),Theme.Id));
        Transport=Quartz->CreateNewClock(this,Id,FQuartzClockSettings(),true);
    }
    auto* Clock=Transport.Get();
    FQuartzQuantizationBoundary StartNote(EQuartzCommandQuantization::Bar);
    const FOnQuartzCommandEventBP NoCallback;
    if (Clock) Clock->SetBeatsPerMinute(this,FQuartzQuantizationBoundary(),NoCallback,Clock,Theme.Tempo);
    for (UAudioComponent* Part:Stems)
    {
        if (!Part) continue;
        if (Clock) Part->PlayQuantized(this,Clock,StartNote,NoCallback);
        else Part->Play();
    }
    if (Clock) Clock->StartClock(this,Clock);
    UE_LOG(LogTemp,Display,TEXT("SCORE theme=%s bpm=%.0f stems=%d quartz=%d"),Theme.Id,Theme.Tempo,Theme.Tracks,Clock!=nullptr);
}

void URogueliteScore::SetAmbience(int32 Region)
{
    if (Area==Region) return;
    RogueMusic::Release(Environment,.74f);
    Area=Region;
    Applied[3]=-1;
    Environment=Area>=0 ? RogueMusic::Create(GetWorld(),RogueMusic::Bed(Area)) : nullptr;
    if (Environment) Environment->FadeIn(.86f,1,0,EAudioFaderCurve::SCurve);
}

void URogueliteScore::Mix(int32 Theme, int32 Region, int32 Energy, const ARoguelitePlayerController& PC, double Now)
{
    const float Step=FMath::Clamp(float(Now-LastUpdate),0.f,.09f);
    LastUpdate=Now;
    SetAmbience(Region);
    int32 BeatBar = 0;
    if (Song>=0)
    {
        BeatBar=Transport ? Transport->GetCurrentTimestamp(this).Bars :
            FMath::FloorToInt((Now-Start)*RogueMusic::Score[Song].Tempo/240.);
    }
    // Only switch at a bar boundary. Victory cuts the encounter immediately.
    if (Song==INDEX_NONE || BeatBar!=Bar || (Theme==6 && Song!=6))
    {
        Bar=BeatBar;
        if (Theme!=Song) BeginSong(Theme,Now);
        if (Layer!=Energy)
            UE_LOG(LogTemp,Display,TEXT("SCORE bar=%d theme=%s layer=%d"),Bar,RogueMusic::Score[Song].Id,Energy);
        Layer=Energy;
    }
    const auto& C=PC.Controls;
    const bool bReading=PC.IsPaused() && Song!=0 && Song!=6;
    Duck=FMath::FInterpConstantTo(Duck,bReading?.54f:1.f,Step,1.7f);
    auto Apply=[&](int32 I,UAudioComponent* Voice,float Gain)
    {
        if (!Voice || FMath::IsNearlyEqual(Applied[I],Gain,.00002f)) return;
        Voice->SetVolumeMultiplier(Gain);
        Applied[I]=Gain;
    };
    for (int32 I=0; I<Stems.Num(); ++I)
    {
        const float Target=I<=Layer ? 1.f : 0.f;
        Intensity[I]=FMath::FInterpConstantTo(Intensity[I],Target,Step,I==0?1.25f:1.8f);
        const float Weight=I==0 ? (Layer?.54f:.66f) : .52f;
        Apply(I,Stems[I],C.Master*C.Music*Weight*Duck*Intensity[I]);
    }
    Apply(3,Environment,C.Master*C.Ambience*(Layer?.24f:.40f)*Duck);
}

void URogueliteScore::Tick(float DeltaTime)
{
    Super::Tick(DeltaTime);
    auto* World=GetWorld();
    if (!World || World->bIsTearingDown || !World->bAllowAudioPlayback || !GEngine || !GEngine->UseSound()) return;
    auto* Mode=World->GetAuthGameMode<ARogueliteGameMode>();
    auto* PC=Cast<ARoguelitePlayerController>(World->GetFirstPlayerController());
    if (!PC || !Mode || !PC->IsLocalController() || !World->HasBegunPlay()) return;
    if (!Bank) WarmBank();
    const double Now=World->GetRealTimeSeconds();
#if !UE_BUILD_SHIPPING
    if (Probe(*PC,Now)) return;
#endif
    auto* Dungeon=Mode->GetDungeon();
    const auto* Pawn=Cast<ARoguelitePlayerCharacter>(PC->GetPawn());
    const bool bOnRoute=Mode->IsRunStarted() && Dungeon && !Mode->IsInCamp();
    const int32 Region=bOnRoute? FMath::Clamp(Dungeon->GetFloorNumber(),1,4):0;
    int32 Theme=Region, Energy=0;
    if (Mode->DidWin() || PC->GetMenuScreen()==ERogueliteMenuScreen::Credits)
    {
        Mix(6,0,0,*PC,Now);
        return;
    }
    if (bOnRoute && !Mode->IsRunOver())
    {
        const int32 Id=Dungeon->GetActiveRoomId();
        if (Dungeon->GetRooms().IsValidIndex(Id))
        {
            const FRogueliteRoom& Room=Dungeon->GetRooms()[Id];
            if (Room.Type==ERogueliteRoomType::Boss && Region!=4) Theme=5;
            const bool bCrisis=Pawn && Pawn->GetHealth()<=Pawn->GetMaxHealth()*.25f && Pawn->GetShield()<1;
            const auto* Guard=Mode->GetBoss();
            Energy=(Room.bElite || bCrisis || (IsValid(Guard) && Guard->GetBossPhase()>1))?2:1;
        }
    }
    Mix(Theme,Region,Energy,*PC,Now);
}

void URogueliteScore::PreDeinitialize()
{
    StopSong(0);
    RogueMusic::Release(Environment,0);
    Environment=nullptr;
    Bank.Reset();
    Super::PreDeinitialize();
}
