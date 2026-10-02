// Timecycle sampling and the shader constants GTA V derives from it (sun, moon, ambient, fog, tonemap).
// Port of the game's update (CTimeCycle, float16 keyframes, modifiers, sun/moon orbit) and constant setup, specified
// with function addresses in docs/engine/LIGHTING_CONSTANTS.md. engine/tools/tc_constants.py is the reference
// implementation; engine/tools/tc_check.py compares the two bit for bit.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "tse/cache.h"
#include "tse/cloudhats.h"

namespace tse {

using Vec4f = std::array<float, 4>;

// Scene conditions a frame is rendered under.
struct Conditions {
    int hour = 12, minute = 0, second = 0;
    std::string weather = "EXTRASUNNY";
    std::string nextWeather;          // empty: no weather transition
    float weatherBlend = 0.0f;        // 0 = weather, 1 = nextWeather
    float region = 0.0f;              // urban blend: 0 GLOBAL, 1 URBAN (the renderer sets it from the camera)
    int daysSince2000 = 4018;         // game clock date, days since 2000-01-01 (2011-01-01 is the value in the dump)
    float camZ = 0.0f;                // camera height: fog height terms and the visualsettings height multipliers
    std::vector<float> boxWeights;    // world box modifier weight per timecycle modifier (Timecycle::boxWeights); empty: none
    float wetness = 0.0f;             // CWeather +0x1b00 (0x1447125d8), the ground wetness the weather update accumulates
    bool lowSun = false;              // settings byte 0x481c940: minimum light z 0.03 instead of 0.33
    uint32_t timerMs = 0;             // game timer (global 0x142a7dd30, ms): light flashiness patterns
    std::array<float, 2> noisePhase{};  // sky table noisePhase (+0x450), the wind-driven offset fn_b77b80 accumulates
    CloudHatState hats;               // GTA's cloud hat state; no frags: none drawn
    // fn_1c26750's overrides of lod_mult_hd/lod/slod1/slod2/slod3/orphanhd/slod4 (rage::eLodType order), read from
    // the object at [0x29c7e28] (not traced); -1 keeps the timecycle value. The values are GTA's per-level scales
    // 0x1442e2ba0 in both gta_lights_peek shots (persp_mazebank_close and persp_street_level, 2300 EXTRASUNNY).
    std::array<float, 7> lodMultOverride{0.95f, 0.95f, 0.9f, 0.7f, 1.0f, 0.9f, 1.0f};
};

// State of fn_1c2b4a0 (sun and moon).
struct SunMoon {
    std::array<float, 3> sunDir, moonDir, lightDir;  // towards the sun / moon / the light used for shading
    float lightIntensity, sunWeight, moonWeight;
    double days;  // timecycle +0x2488 (render frame +0x728): days since 2000-01-01 plus the time of day; the sky timer
};

struct TimecycleFrame {
    std::vector<float> kf;  // the 429 variables in the game's code index order after the full update
    SunMoon sm;
    float cloudTime;        // hours: the timecycle sample pair's hours lerped by its fraction (fn_b14c10)
};

class Timecycle {
public:
    explicit Timecycle(const CacheFile& tc);
    TimecycleFrame update(const Conditions& c) const;  // fn_1c25a80 without interior and script modifiers
    // fn_cf5db0: the weight of each modifier from the ymap boxes at a camera position and the clock of c
    std::vector<float> boxWeights(std::span<const fmt::TcModBox> boxes, float x, float y, float z, const Conditions& c) const;
    uint32_t var(std::string_view name) const;         // code index; fatal if unknown
    float visual(std::string_view key) const;          // visualsettings.dat scalar; fatal if unknown
    const std::string& varName(uint32_t i) const { return names_[i]; }
    size_t varCount() const { return names_.size(); }
    const std::string& cloudSettings(std::string_view weather) const;  // weather.xml CloudSettingsName; fatal if unknown
    std::span<const fmt::LensArtefact> lensArtefacts() const { return tc_.get<fmt::LensArtefact>("lensartefacts"); }

private:
    struct TimePair {
        int a, b;  // sample indices
        float t;
    };
    TimePair timePair(const Conditions& c) const;  // fn_cf60f0
    std::vector<float> blend(const Conditions& c) const;
    SunMoon sunMoon(const std::vector<float>& kf, const Conditions& c) const;
    struct Mod {
        uint32_t hash, userFlags;
        std::span<const fmt::TcModValue> values;
    };
    const Mod& mod(std::string_view name) const;  // fatal if unknown
    void applyMod(std::vector<float>& kf, const Mod& m, float strength) const;
    const float* keyframe(uint32_t weather, int region, int sample) const;
    uint32_t weather(std::string_view name) const;

    const CacheFile& tc_;
    std::vector<std::string> names_;
    std::vector<uint32_t> blendType_;
    std::unordered_map<std::string, uint32_t> index_;
    std::vector<std::pair<float, float>> samples_;  // hour, duration
    std::vector<std::string> weatherNames_;
    std::vector<float> keyframes_;                  // [weather][region][sample][kKfFloats], decoded float16
    std::unordered_map<std::string, float> visual_;
    std::unordered_map<std::string, std::string> timeXml_;
    std::unordered_map<std::string, std::string> cloudSettings_;  // upper-case weather name -> CloudSettingsName
    std::vector<Mod> mods_;                                    // in the cache's order (the timecycle_mods files')
    std::unordered_map<std::string, uint32_t> modByName_;      // lower-case name -> mods_ index
    std::unordered_map<uint32_t, uint32_t> modByHash_;         // name hash -> mods_ index
};

// Shader constants, named after the game's shader variables (members of lighting_globals, misc_globals,
// lighting_locals, postfx_cbuffer).
struct LightingConstants {
    Vec4f globalScalars, globalScalars2, globalScalars3;
    Vec4f gLightNaturalAmbient0, gLightNaturalAmbient1;
    Vec4f gLightArtificialIntAmbient0, gLightArtificialIntAmbient1;
    Vec4f gLightArtificialExtAmbient0, gLightArtificialExtAmbient1;
    Vec4f gDirectionalAmbientColour;
    std::array<Vec4f, 5> globalFogParams;
    Vec4f globalFogColor, globalFogColorE, globalFogColorN, globalFogColorMoon;
    Vec4f gDynamicBakesAndWetness;
    Vec4f gDirectionalLight;  // (-light direction, reflection_tweak_directional): the direction the light travels
    Vec4f gDirectionalColour; // colour * intensity
    Vec4f TonemapParams, BrightTonemapParams0, BrightTonemapParams1, DarkTonemapParams0, DarkTonemapParams1;
    Vec4f VignettingParams, VignettingColor, ColorCorrectHighLum, ColorShiftLowLum;
    Vec4f DesaturateGamma;
    Vec4f BloomParams;
    Vec4f DistortionParams;
    Vec4f LensArtefactsParams0, LensArtefactsParams2;  // the composite's lens artefact weight
    Vec4f globalFogRayParam, globalFogRayFadeParam;
    Vec4f ExposureParams0, ExposureParams1, ExposureParams2, ExposureParams3;
    Vec4f gAmbientOcclusionEffect;
    float gGlobalFogIntensity;
    float fogHeightFactor;
    // sky_system_locals, main pass; azimuthTransitionColor.w = azimuthTransitionPosition as packed in the cbuffer
    Vec4f azimuthEastColor, azimuthWestColor, azimuthTransitionColor;
    Vec4f zenithColor, zenithTransitionColor, zenithConstants;
    Vec4f sunColorHdr, sunConstants, sunDiscColorHdr;
    float hdrIntensity, moonIntensity;
    // sky_system_locals cloud terms (main pass)
    Vec4f sunColor, moonColor;
    Vec4f cloudBaseMinusMidColour, cloudMidColour, cloudShadowMinusBaseColourTimesShadowStrength;
    Vec4f cloudDetailConstants, cloudConstants1, cloudConstants2, cloudConstants3, smallCloudConstants, smallCloudColorHdr;
    Vec4f effectsConstants;
    Vec4f noiseParams0;  // noiseFrequency, noiseScale, noiseThreshold, noiseSoftness
    Vec4f noiseParams1;  // noiseDensityOffset, noisePhase.xy, 0
    Vec4f speedConstants, lunarCycle;  // from SunMoon::days
};

LightingConstants lightingConstants(const Timecycle& tc, const TimecycleFrame& f, const Conditions& c);

// fn_b14c10 without the script and override branches: the cloud hat settings (0x1442d56e0) from the cloudkeyframes.xml
// sets of weather and nextWeather (cloudhats.tsc "hatsets"/"hatkeys") at f.cloudTime, lerped by weatherBlend; the light
// colour from the timecycle sun and moon colours; the sun direction, or the moon's when the sun weight is 0.
std::array<float, 52> cloudHatSettings(const CacheFile& hats, const Timecycle& tc, const TimecycleFrame& f, const LightingConstants& L,
                                       const Conditions& c);

// Conditions::region at a camera position: fn_cf5ba0's region loop over the five URBAN boxes CTimeCycle::Init
// (fn_1c25260) adds with fn_cf6690 (range 750, no hours).
float urbanWeight(float x, float y, float z);

}  // namespace tse
