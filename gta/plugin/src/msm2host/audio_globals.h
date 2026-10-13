// The Wwise states and game parameters the host sets on its own (docs/log/claude-audio-combat.md round ten): the boot state HeroAudio's constructor sets, and the names of the
// parameters it sets while it runs. tests/host/wwise_resolve.h evaluates a hosted event's gain with them and lists the events whose gain depends on anything else.
#pragma once
#include <cstdint>

#include "wwise_engine.h"

namespace msm2host {

// MSM2's global audio state as its boot sets it (dev/claude_audio_global, from the main menu on): states that are
// not None and the settings' game parameters.
struct GlobalState {
    uint32_t group, value;
};
inline const GlobalState kGlobalStates[] = {
    {0x9cf8e770, WwiseId("Normal")},
    {WwiseId("VoiceBoost"), WwiseId("VoiceBoost_Off")},
    {WwiseId("Haptics_Setting"), WwiseId("Haptics_Setting_Experiential")},
    {WwiseId("Frequency_Removal_Low_Cut_Setting"), WwiseId("Frequency_Removal_Low_Cut_Setting_Disabled")},
    {WwiseId("Frequency_Removal_High_Cut_Setting"), WwiseId("Frequency_Removal_High_Cut_Setting_Disabled")},
    {WwiseId("Controller_Speaker_Setting"), WwiseId("Controller_Speaker_Setting_Experiential")},
    {WwiseId("Accessibility_Narration_ASL"), WwiseId("Narration_ASL_Off")},
    {0xd65c5771, 0xe7115f43},
    {0xc6946232, WwiseId("Notch_Frequency_Filter_Setting_Disabled")},
    {0x708b5f31, WwiseId("SpiderPete")},
    {WwiseId("LightingModeGame"), WwiseId("kDay")},
};
struct GlobalParameter {
    const char* name;
    float value;
};
inline const GlobalParameter kGlobalParameters[] = {
    {"MasterVolume", 1}, {"MusicVolume", 1}, {"DialogueVolume", 1}, {"SFXVolume", 1}, {"UIVolume", 1},
    {"HapticsIntensity", 10}, {"ControllerSpeakerVolume", 10}, {"VoiceBoost", 0}, {"ScreenReaderVolume", 0},
    {"Descriptive_Audio_Volume_Value", 0}, {"TimeScaleGame", 1}, {"TimeScale", 1},
};

// Parameters HeroAudio sets with values that change while it runs (the value is not evaluated by the resolver): the camera height and the speed on the
// listener, the combo depth on an impact, the hero source's mask flag (1), the spider sense's focus (sense_focus.h; the second one's name is not known).
inline const uint32_t kCameraHeight = WwiseId("CameraHeight"), kSpeed3D = WwiseId("Speed3D"), kComboDepth = WwiseId("Hero_Combo_Depth"), kHasMask = WwiseId("CHR_HASMASK"),
                      kGlobalFocus = WwiseId("SpiderSenseGlobalFocus"), kInstigatorFocus = WwiseId("SpiderSenseInstigatorFocus"), kGlobalFocusSlow = 0x18ae24f5;

}  // namespace msm2host
