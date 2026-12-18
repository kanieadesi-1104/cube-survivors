#include "RogueliteFrontEnd.h"
#include "Misc/ConfigCacheIni.h"

namespace RogueBindings
{
    constexpr const TCHAR* Section = TEXT("Roguelite.Controls");
    struct FScalar
    {
        const TCHAR* Name;
        float FSurveyControls::* Field;
        float Min,Max;
    };
    struct FSwitch
    {
        const TCHAR* Name;
        bool FSurveyControls::* Field;
    };
    constexpr FScalar Scalars[] = {
        {TEXT("MouseSensitivity"),&FSurveyControls::Sensitivity,.25f,2.5f},
        {TEXT("Aiming"),&FSurveyControls::AimSensitivity,.25f,1.5f},
        {TEXT("StickSpeed"),&FSurveyControls::LookSpeed,.25f,2.5f},
        {TEXT("AimAssist"),&FSurveyControls::Assist,0,1},
        {TEXT("HUDScale"),&FSurveyControls::HUDScale,.8f,1.35f},
        {TEXT("Crosshair"),&FSurveyControls::Crosshair,.6f,2},
        {TEXT("CaptionScale"),&FSurveyControls::CaptionScale,.8f,1.5f},
        {TEXT("CameraShake"),&FSurveyControls::Shake,0,1},
        {TEXT("Music"),&FSurveyControls::Music,0,1}, {TEXT("Effects"),&FSurveyControls::Effects,0,1},
        {TEXT("Ambience"),&FSurveyControls::Ambience,0,1}, {TEXT("Master"),&FSurveyControls::Master,0,1}
    };
    constexpr FSwitch Switches[] = {
        {TEXT("InvertLookY"),&FSurveyControls::bInvertY}, {TEXT("Vibration"),&FSurveyControls::bVibration},
        {TEXT("Subtitles"),&FSurveyControls::bSubtitles}, {TEXT("Hints"),&FSurveyControls::bHints},
        {TEXT("ToggleFire"),&FSurveyControls::bToggleFire}, {TEXT("ToggleAim"),&FSurveyControls::bToggleAim},
        {TEXT("ToggleInteract"),&FSurveyControls::bToggleInteract}, {TEXT("ReduceDamage"),&FSurveyControls::bReduceDamage},
        {TEXT("LongWarnings"),&FSurveyControls::bLongWarnings}, {TEXT("LowFlash"),&FSurveyControls::bLowFlash}
    };
    bool CanBind(FKey Key, bool bPad)
    {
        return Key.IsValid() && Key!=EKeys::AnyKey && Key.IsDigital() && Key.IsGamepadKey()==bPad &&
            Key!=EKeys::LeftCommand && Key!=EKeys::RightCommand && Key!=EKeys::LeftAlt && Key!=EKeys::RightAlt &&
            Key!=EKeys::Tilde && Key!=EKeys::F4;
    }
    bool Fits(ESurveyAction A,FKey Key)
    {
        using E=ESurveyAction;
        if (Key==EKeys::Escape || Key==EKeys::Gamepad_Special_Right) return A==E::Pause;
        if (Key==EKeys::MouseScrollUp || Key==EKeys::MouseScrollDown)
        {
            // A wheel impulse cannot maintain motion, aim, fire or a wedge hold.
            return A!=E::Forward && A!=E::Back && A!=E::Left && A!=E::Right &&
                A!=E::Interact && A!=E::Attack && A!=E::Aim && A!=E::Jump;
        }
        return true;
    }
    bool Shared(ESurveyAction A, ESurveyAction B, bool bPad)
    {
        using E=ESurveyAction;
        return bPad && ((A==E::Interact && B==E::Reload) || (A==E::Reload && B==E::Interact));
    }
    FString FieldName(int32 I, bool bPad) { return FString::Printf(TEXT("Key_%s_%02d"),bPad?TEXT("Pad"):TEXT("KB"),I); }
}

FSurveyControls::FSurveyControls()
{
    const FKey Keys[] = {
        EKeys::W,EKeys::S,EKeys::A,EKeys::D,EKeys::LeftMouseButton,EKeys::RightMouseButton,EKeys::SpaceBar,EKeys::LeftShift,
        EKeys::Q,EKeys::R,EKeys::C,EKeys::V,EKeys::E,EKeys::F,EKeys::Tab,EKeys::Escape,EKeys::B,EKeys::One,EKeys::Two,EKeys::Three};
    const FKey PadKeys[] = {
        {},{},{},{}, EKeys::Gamepad_RightTrigger,EKeys::Gamepad_LeftTrigger,EKeys::Gamepad_FaceButton_Bottom,EKeys::Gamepad_FaceButton_Right,
        EKeys::Gamepad_FaceButton_Top,EKeys::Gamepad_FaceButton_Left,EKeys::Gamepad_RightShoulder,EKeys::Gamepad_LeftShoulder,
        EKeys::Gamepad_FaceButton_Left,EKeys::Gamepad_DPad_Right,EKeys::Gamepad_Special_Left,EKeys::Gamepad_Special_Right,EKeys::Gamepad_DPad_Up,
        {},{},{}};
    static_assert(UE_ARRAY_COUNT(Keys)==Count && UE_ARRAY_COUNT(PadKeys)==Count);
    for (int32 I=0;I<Count;++I) { Keyboard[I]=Keys[I]; Pad[I]=PadKeys[I]; }
}

FString FSurveyControls::ActionName(EAction Action)
{
    static const TCHAR* Labels[] = {
        TEXT("向前"),TEXT("向后"),TEXT("向左"),TEXT("向右"),TEXT("攻击"),TEXT("瞄准"),TEXT("跳跃"),TEXT("闪避"),
        TEXT("循环武器"),TEXT("换弹"),TEXT("职业技能"),TEXT("职业爆发"),TEXT("交互"),TEXT("比较奖励"),
        TEXT("区域地图"),TEXT("暂停"),TEXT("本局构筑"),TEXT("第一武器"),TEXT("第二武器"),TEXT("第三武器")};
    return Labels[FMath::Clamp(int32(Action),0,Count-1)];
}

FString FSurveyControls::Label(EAction Action, bool bPad) const
{
    const FKey K=Key(Action,bPad);
    if (!K.IsValid()) return int32(Action)<4 ? TEXT("左摇杆") : TEXT("—");
    if (K==EKeys::LeftMouseButton) return TEXT("左键");
    if (K==EKeys::RightMouseButton) return TEXT("右键");
    if (K==EKeys::MiddleMouseButton) return TEXT("中键");
    if (K==EKeys::MouseScrollUp) return TEXT("滚轮上");
    if (K==EKeys::MouseScrollDown) return TEXT("滚轮下");
    if (K==EKeys::LeftShift) return TEXT("Shift");
    if (K==EKeys::LeftControl) return TEXT("Ctrl");
    if (K==EKeys::SpaceBar) return TEXT("空格");
    if (K==EKeys::Escape) return TEXT("Esc");
    if (K==EKeys::Gamepad_FaceButton_Bottom) return TEXT("A");
    if (K==EKeys::Gamepad_FaceButton_Right) return TEXT("B");
    if (K==EKeys::Gamepad_FaceButton_Left) return TEXT("X");
    if (K==EKeys::Gamepad_FaceButton_Top) return TEXT("Y");
    if (K==EKeys::Gamepad_RightShoulder) return TEXT("RB");
    if (K==EKeys::Gamepad_LeftShoulder) return TEXT("LB");
    if (K==EKeys::Gamepad_RightTrigger) return TEXT("RT");
    if (K==EKeys::Gamepad_LeftTrigger) return TEXT("LT");
    if (K==EKeys::Gamepad_Special_Left) return TEXT("View");
    if (K==EKeys::Gamepad_Special_Right) return TEXT("Menu");
    if (K==EKeys::Gamepad_LeftThumbstick) return TEXT("LS");
    if (K==EKeys::Gamepad_RightThumbstick) return TEXT("RS");
    if (K==EKeys::Gamepad_DPad_Up) return TEXT("十字上");
    if (K==EKeys::Gamepad_DPad_Down) return TEXT("十字下");
    if (K==EKeys::Gamepad_DPad_Left) return TEXT("十字左");
    if (K==EKeys::Gamepad_DPad_Right) return TEXT("十字右");
    return K.GetDisplayName(false).ToString();
}

int32 FSurveyControls::Conflict(EAction Action,FKey Binding,bool bPad) const
{
    if (!Binding.IsValid()) return INDEX_NONE;
    for (int32 I=0;I<Count;++I)
        if (I!=int32(Action) && Key(EAction(I),bPad)==Binding && !RogueBindings::Shared(Action,EAction(I),bPad)) return I;
    return INDEX_NONE;
}

bool FSurveyControls::Remap(EAction Action,FKey Binding,bool bPad,bool bSwap)
{
    if (int32(Action)>=Count || !RogueBindings::CanBind(Binding,bPad)) return false;
    FKey* Keys=bPad ? Pad : Keyboard;
    const int32 I=int32(Action);
    const FKey Prev=Keys[I];
    if (!Prev.IsValid()) return false;
    const int32 Other=Conflict(Action,Binding,bPad);
    if (Other!=INDEX_NONE && !bSwap) return false;
    auto Draft=*this;
    FKey* Dest=bPad ? Draft.Pad : Draft.Keyboard;
    if (Other!=INDEX_NONE)
        for (int32 J=0;J<Count;++J) if (Dest[J]==Binding) Dest[J]=Prev;
    Dest[I]=Binding;
    for (int32 J=0;J<Count;++J)
        if (Dest[J].IsValid() && (!RogueBindings::Fits(EAction(J),Dest[J]) ||
            Draft.Conflict(EAction(J),Dest[J],bPad)!=INDEX_NONE)) return false;
    *this=Draft;
    return true;
}

void FSurveyControls::Load()
{
    using namespace RogueBindings;
    if (!GConfig) return;
    *this=FSurveyControls();
    for (const auto& F : Scalars)
    {
        float Value=0;
        if (GConfig->GetFloat(Section,F.Name,Value,GGameUserSettingsIni) && FMath::IsFinite(Value))
            this->*F.Field=FMath::Clamp(Value,F.Min,F.Max);
    }
    for (const auto& B : Switches) GConfig->GetBool(Section,B.Name,this->*B.Field,GGameUserSettingsIni);
    GConfig->GetInt(Section,TEXT("Palette"),Palette,GGameUserSettingsIni);
    Palette=FMath::Clamp(Palette,0,2);
    for (bool bPad : {false,true})
    {
        auto Draft=*this;
        FKey* Keys=bPad ? Draft.Pad : Draft.Keyboard;
        bool bValid=true;
        for (int32 I=0;I<Count;++I)
        {
            FString Name;
            if (!Keys[I].IsValid() || !GConfig->GetString(Section,*FieldName(I,bPad),Name,GGameUserSettingsIni)) continue;
            const FKey K{FName(*Name)};
            if (CanBind(K,bPad)) Keys[I]=K;
        }
        // Older profiles could swap a reserved escape key into a combat
        // action. Undo only that exchange and preserve the rest of the layout.
        const FKey Escape=bPad?EKeys::Gamepad_Special_Right:EKeys::Escape;
        const int32 Pause=int32(EAction::Pause);
        if (Keys[Pause]!=Escape && Draft.Conflict(EAction::Pause,Escape,bPad)!=INDEX_NONE)
        {
            const FKey Displaced=Keys[Pause];
            for (int32 I=0;I<Count;++I) if (Keys[I]==Escape) Keys[I]=Displaced;
            Keys[Pause]=Escape;
        }
        for (int32 I=0;I<Count;++I)
            if (Keys[I].IsValid() && Draft.Conflict(EAction(I),Keys[I],bPad)!=INDEX_NONE) bValid=false;
        if (bValid) *this=Draft;
    }
}

void FSurveyControls::Save() const
{
    using namespace RogueBindings;
    if (!GConfig) return;
    for (const auto& F : Scalars) GConfig->SetFloat(Section,F.Name,this->*F.Field,GGameUserSettingsIni);
    for (const auto& B : Switches) GConfig->SetBool(Section,B.Name,this->*B.Field,GGameUserSettingsIni);
    GConfig->SetInt(Section,TEXT("Palette"),Palette,GGameUserSettingsIni);
    for (bool bPad : {false,true})
        for (int32 I=0;I<Count;++I)
            if (Key(EAction(I),bPad).IsValid())
                GConfig->SetString(Section,*FieldName(I,bPad),*Key(EAction(I),bPad).ToString(),GGameUserSettingsIni);
    GConfig->Flush(false,GGameUserSettingsIni);
}
