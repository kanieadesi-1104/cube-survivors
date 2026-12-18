#include "RogueliteScore.h"
#if !UE_BUILD_SHIPPING
#include "RogueliteMVP.h"
#include "RoguelitePresentation.h"
#include "RogueliteFoley.h"
#include "Sound/SoundBase.h"
#include "AudioMixerBlueprintLibrary.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"

// Exercises the game's mixer in an isolated process. Only the game submix
// is recorded. World ambience, music, and two spatial warnings have separate
// measurement windows following a muted interval.
bool URogueliteScore::Probe(ARoguelitePlayerController& PC, double Now)
{
    static const bool Enabled=FParse::Param(FCommandLine::Get(),TEXT("audiosurvey"));
    if (!Enabled) return false;
    const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("AudioProbe"));
    if (ProbeStart<0)
    {
        FString IsolatedDir;
        if (!FParse::Param(FCommandLine::Get(),TEXT("unattended")) || !FParse::Value(FCommandLine::Get(),TEXT("UserDir="),IsolatedDir))
            return false;
        ProbeStart=Now;
        // This unattended window never acquires keyboard focus.
        FApp::SetUnfocusedVolumeMultiplier(1.f);
        UAudioMixerBlueprintLibrary::StartRecordingOutput(this,85);
        UE_LOG(LogTemp,Display,TEXT("AUDIO_PROBE begin"));
    }
    const double T=Now-ProbeStart;
    struct FSection { double At; int32 Theme, Region, Energy; const TCHAR* Name; };
    static constexpr FSection Sections[] = {
        {0,0,0,0,TEXT("camp")},{5,1,1,0,TEXT("gate")},{8,1,1,1,TEXT("drive")},
        {11,1,1,2,TEXT("elite")},{14,2,2,0,TEXT("tide")},{20,3,3,1,TEXT("forge")},
        {26,5,3,2,TEXT("guard")},{31,4,4,2,TEXT("axis")},{37,6,0,0,TEXT("dawn")},
        {43,6,0,0,TEXT("mute")},{45,6,0,0,TEXT("left")},{47,6,0,0,TEXT("right")},
        {49,6,0,0,TEXT("ambience")},{52,6,0,0,TEXT("music")},{55,6,0,0,TEXT("foley")},{82,6,0,0,TEXT("end")}
    };
    auto& Settings=PC.Controls;
    Settings.Master=(T>=43 && T<45) || T>=82 ? 0.f:.84f;
    Settings.Effects=.9f;
    Settings.Music=(T>=43 && T<52) || T>=55 ? 0:.7f;
    Settings.Ambience=(T>=43 && T<49) || T>=52 ? 0:.72f;
    if (ProbeIndex+1<int32(UE_ARRAY_COUNT(Sections)) && T>=Sections[ProbeIndex+1].At)
    {
        if (ProbeIndex>=0 && ProbeIndex<9)
        {
            const auto& Previous=Sections[ProbeIndex];
            bool Good=Previous.Theme==Song && Previous.Energy==Layer && IsValid(Environment) && Environment->IsPlaying();
            for (UAudioComponent* Stem:Stems) Good &= IsValid(Stem) && Stem->IsPlaying();
            if (!Good) ++ProbeErrors;
            UE_LOG(LogTemp,Display,TEXT("AUDIO_PROBE %s section=%s song=%d layer=%d stems=%d"),Good?TEXT("PASS"):TEXT("FAIL"),Previous.Name,Song,Layer,Stems.Num());
        }
        const int32 Index=++ProbeIndex;
        if (Index==9 && PC.IsPaused()) PC.SetPause(false);
        if (Index==10 || Index==11)
        {
            FVector Eye; FRotator View;
            PC.GetPlayerViewPoint(Eye,View);
            const FVector Position=Eye+View.RotateVector(FVector(120,Index==10?-710:710,0));
            ARoguelitePresentation::Sound(GetWorld(),TEXT("Dive"),Position,.72f);
            if (IsValid(ARoguelitePresentation::GetLastDispatchedSound())) ++ProbePlayed;
            else ++ProbeErrors;
        }
        if (Index==15)
        {
            IFileManager::Get().MakeDirectory(*Folder,true);
            UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,TEXT("Survey"),Folder);
        }
        UE_LOG(LogTemp,Display,TEXT("AUDIO_PROBE section=%s t=%.3f"),Sections[Index].Name,T);
    }
    const auto& Part=Sections[ProbeIndex];
    if (T<82) Mix(Part.Theme,Part.Region,Part.Energy,PC,Now);
    // Play into the game mixer. Check the actual SoundWave selected as well
    // as the samples heard in each isolated recording window.
    if (T>=56 && T<82 && ProbeVoice<=30 && T>=56+.8*ProbeVoice)
    {
        FVector Eye; FRotator View;
        PC.GetPlayerViewPoint(Eye,View);
        const FVector Near=Eye+View.RotateVector(FVector(240,0,0));
        auto Inspect=[&](FName Cue,float Gain)
        {
            ARoguelitePresentation::Sound(GetWorld(),Cue,Near,1.f);
            UAudioComponent* PartSound=ARoguelitePresentation::GetLastDispatchedSound();
            const FString Expected=TEXT("SFX_")+Cue.ToString();
            const bool Good=IsValid(PartSound) && PartSound->IsPlaying() && PartSound->GetSound() &&
                PartSound->GetSound()->GetName()==Expected &&
                FMath::IsNearlyEqual(PartSound->VolumeMultiplier,.84f*.9f*.65f*Gain,.001f);
            if (!Good) ++ProbeErrors;
            UE_LOG(LogTemp,Display,TEXT("AUDIO_PROBE %s sound=%s time=%.3f volume=%.5f"),
                Good?TEXT("VOICE"):TEXT("FAIL"),*Expected,T,IsValid(PartSound)?PartSound->VolumeMultiplier:0.f);
        };
        if (ProbeVoice<30)
        {
            TArray<FString> Names;
            RogueFoley::AppendBank(Names);
            if (Names.IsValidIndex(ProbeVoice)) Inspect(FName(*Names[ProbeVoice]),1.f);
            else ++ProbeErrors;
        }
        else
        {
            Inspect(TEXT("Bow"),1.f);
            Inspect(TEXT("StepWaterL"),.25f);
            Inspect(TEXT("Weapon4"),.42f);
        }
        ++ProbeVoice;
    }
    if (T>84 && (IFileManager::Get().FileSize(*(Folder/TEXT("Survey.wav")))>200000 || T>92))
    {
        UE_LOG(LogTemp,Display,TEXT("AUDIO_PROBE COMPLETE failures=%d cues=%d folder=%s"),ProbeErrors,ProbePlayed,*Folder);
        FPlatformMisc::RequestExit(false);
    }
    return true;
}
#endif
