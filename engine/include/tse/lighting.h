// Timecycle sampling and the shader constants GTA V derives from it (sun, ambient, fog, sky, exposure, tonemap).
// The mapping from timecycle variables to shader constants follows the game's code; see
// docs/engine/LIGHTING_CONSTANTS.md for the functions it was read from.
#pragma once
#include <array>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "tse/cache.h"

namespace tse {

using Vec4f = std::array<float, 4>;

// Scene conditions a frame is rendered under.
struct Conditions {
    float hour = 12.0f;               // 0..24, fractional
    std::string weather = "EXTRASUNNY";
    std::string nextWeather;          // empty: no weather transition
    float weatherBlend = 0.0f;        // 0 = weather, 1 = nextWeather
    float region = 0.0f;              // 0 GLOBAL, 1 URBAN
};

class Timecycle {
public:
    explicit Timecycle(const CacheFile& tc);
    // Values of every timecycle variable, interpolated between weathers then between keyframes.
    std::vector<float> sample(const Conditions& c) const;
    uint32_t var(std::string_view name) const;  // index into sample(); fatal if unknown
    float visual(std::string_view key) const;   // visualsettings.dat scalar; fatal if unknown

private:
    std::vector<float> keyframe(std::string_view weather, int region, int sample) const;
    const CacheFile& tc_;
    std::span<const fmt::TcSample> samples_;
    std::span<const fmt::TcWeather> weathers_;
    std::span<const float> values_;
    std::unordered_map<std::string, uint32_t> vars_;
    std::unordered_map<std::string, float> visual_;
};

// Shader constants, named after the game's shader variables (members of lighting_globals, misc_globals,
// g_more_stuff, lighting_locals, postfx_cbuffer).
struct LightingConstants {
    Vec4f globalScalars, globalScalars2, globalScalars3;
    Vec4f gLightNaturalAmbient0, gLightNaturalAmbient1;
    Vec4f gLightArtificialIntAmbient0, gLightArtificialIntAmbient1;
    Vec4f gLightArtificialExtAmbient0, gLightArtificialExtAmbient1;
    Vec4f gDirectionalAmbientColour;
    std::array<Vec4f, 5> globalFogParams;
    Vec4f globalFogColor, globalFogColorE, globalFogColorN, globalFogColorMoon;
    Vec4f gDynamicBakesAndWetness;
    Vec4f lightDirection;  // direction the directional light travels (from sun or moon towards the ground)
    Vec4f lightColour;     // colour * intensity
    Vec4f TonemapParams, BrightTonemapParams0, BrightTonemapParams1, DarkTonemapParams0, DarkTonemapParams1;
    Vec4f VignettingParams, VignettingColor, ColorCorrectHighLum, ColorShiftLowLum;
    Vec4f DesaturateGamma;
    Vec4f ExposureParams0, ExposureParams1, ExposureParams2, ExposureParams3;
};

LightingConstants lightingConstants(const Timecycle& tc, const Conditions& c);

}  // namespace tse
