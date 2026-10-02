// Prints the engine's timecycle frame and shader constants as one JSON line per input line, for the bit-exact
// comparison with engine/tools/tc_constants.py and live GTA frames (engine/tools/tc_check.py).
// Usage: tse_tc_dump <cache_dir> < conditions
// Input line: <weather> <hh> <mm> <ss> <region 0..1|auto> <next_weather|-> <weather_blend> <cam_x> <cam_y> <cam_z>
// <days_since_2000> <low_sun 0|1>; region auto is urbanWeight at the camera. World box modifiers apply at the camera.
#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>

#include "tse/cache.h"
#include "tse/lighting.h"

namespace {

void num(float v) { std::printf("%.9g", static_cast<double>(v)); }

template <class A>
void arr(const A& a, size_t n) {
    std::printf("[");
    for (size_t i = 0; i < n; i++) {
        if (i) std::printf(",");
        num(a[i]);
    }
    std::printf("]");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) tse::fatal("usage: tse_tc_dump <cache_dir> < conditions");
    tse::CacheFile file(std::string(argv[1]) + "/timecycle.tsc");
    tse::Timecycle tc(file);
    tse::CacheFile world(std::string(argv[1]) + "/world.tsc");
    auto boxes = world.get<tse::fmt::TcModBox>("tcmods");
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        tse::Conditions c;
        std::string region, next;
        float camX, camY;
        int lowSun;
        in >> c.weather >> c.hour >> c.minute >> c.second >> region >> next >> c.weatherBlend >> camX >> camY >> c.camZ >> c.daysSince2000 >> lowSun;
        if (!in) tse::fatal("bad condition line: " + line);
        c.region = region == "auto" ? tse::urbanWeight(camX, camY, c.camZ) : std::stof(region);
        c.nextWeather = next == "-" ? "" : next;
        c.lowSun = lowSun != 0;
        c.boxWeights = tc.boxWeights(boxes, camX, camY, c.camZ, c);
        tse::TimecycleFrame f = tc.update(c);
        tse::LightingConstants L = tse::lightingConstants(tc, f, c);
        const tse::SunMoon& sm = f.sm;
        std::printf("{\"sun_moon\":{\"sun_dir\":");
        arr(sm.sunDir, 3);
        std::printf(",\"moon_dir\":");
        arr(sm.moonDir, 3);
        std::printf(",\"light_dir\":");
        arr(sm.lightDir, 3);
        std::printf(",\"light_intensity\":"), num(sm.lightIntensity);
        std::printf(",\"sun_weight\":"), num(sm.sunWeight);
        std::printf(",\"moon_weight\":"), num(sm.moonWeight);
        std::printf("},\"fog_height_factor\":"), num(L.fogHeightFactor);
        std::printf(",\"lighting_globals\":{");
        const std::pair<const char*, const tse::Vec4f*> lg[] = {
            {"gDirectionalLight", &L.gDirectionalLight}, {"gDirectionalColour", &L.gDirectionalColour},
            {"gLightNaturalAmbient0", &L.gLightNaturalAmbient0}, {"gLightNaturalAmbient1", &L.gLightNaturalAmbient1},
            {"gLightArtificialIntAmbient0", &L.gLightArtificialIntAmbient0}, {"gLightArtificialIntAmbient1", &L.gLightArtificialIntAmbient1},
            {"gLightArtificialExtAmbient0", &L.gLightArtificialExtAmbient0}, {"gLightArtificialExtAmbient1", &L.gLightArtificialExtAmbient1},
            {"gDirectionalAmbientColour", &L.gDirectionalAmbientColour}, {"globalFogParams[1]", &L.globalFogParams[1]},
            {"globalFogParams[2]", &L.globalFogParams[2]}, {"globalFogParams[3]", &L.globalFogParams[3]},
            {"globalFogParams[4]", &L.globalFogParams[4]}, {"globalFogColor", &L.globalFogColor}, {"globalFogColorE", &L.globalFogColorE},
            {"globalFogColorN", &L.globalFogColorN}, {"globalFogColorMoon", &L.globalFogColorMoon}};
        for (const auto& [name, v] : lg) std::printf("\"%s\":", name), arr(*v, 4), std::printf(",");
        std::printf("\"globalFogParams[0]\":");
        arr(L.globalFogParams[0], 2);
        std::printf("},\"misc_globals\":{\"globalScalars2.w\":"), num(L.globalScalars2[3]);
        std::printf(",\"globalScalars3\":"), arr(L.globalScalars3, 4);
        std::printf(",\"gGlobalFogIntensity\":"), num(L.gGlobalFogIntensity);
        std::printf("},\"gAmbientOcclusionEffect\":"), arr(L.gAmbientOcclusionEffect, 4);
        std::printf(",\"postfx_cbuffer\":{\"TonemapParams.xy\":"), arr(L.TonemapParams, 2);
        std::printf(",\"BrightTonemapParams0\":"), arr(L.BrightTonemapParams0, 4);
        std::printf(",\"BrightTonemapParams1\":"), arr(L.BrightTonemapParams1, 4);
        std::printf(",\"DarkTonemapParams0\":"), arr(L.DarkTonemapParams0, 4);
        std::printf(",\"DarkTonemapParams1.xyz\":"), arr(L.DarkTonemapParams1, 3);
        std::printf(",\"BloomParams\":"), arr(L.BloomParams, 4);
        std::printf("},\"sky_system_locals\":{\"azimuthEastColor\":"), arr(L.azimuthEastColor, 3);
        std::printf(",\"azimuthWestColor\":"), arr(L.azimuthWestColor, 3);
        std::printf(",\"azimuthTransitionColor\":"), arr(L.azimuthTransitionColor, 3);
        std::printf(",\"azimuthTransitionPosition\":"), num(L.azimuthTransitionColor[3]);
        std::printf(",\"zenithColor\":"), arr(L.zenithColor, 3);
        std::printf(",\"zenithTransitionColor\":"), arr(L.zenithTransitionColor, 3);
        std::printf(",\"zenithConstants\":"), arr(L.zenithConstants, 4);
        std::printf(",\"hdrIntensity\":"), num(L.hdrIntensity);
        std::printf(",\"sunColorHdr\":"), arr(L.sunColorHdr, 3);
        std::printf(",\"sunConstants\":"), arr(L.sunConstants, 4);
        std::printf(",\"sunDiscColorHdr\":"), arr(L.sunDiscColorHdr, 3);
        std::printf(",\"moonIntensity\":"), num(L.moonIntensity);
        std::printf(",\"speedConstants\":"), arr(L.speedConstants, 4);
        std::printf(",\"lunarCycle\":"), arr(L.lunarCycle, 4);
        const std::pair<const char*, const tse::Vec4f*> clouds[] = {
            {"sunColor", &L.sunColor}, {"moonColor", &L.moonColor}, {"cloudBaseMinusMidColour", &L.cloudBaseMinusMidColour},
            {"cloudMidColour", &L.cloudMidColour}, {"cloudShadowMinusBaseColourTimesShadowStrength", &L.cloudShadowMinusBaseColourTimesShadowStrength},
            {"cloudDetailConstants", &L.cloudDetailConstants}, {"cloudConstants1", &L.cloudConstants1}, {"cloudConstants2", &L.cloudConstants2},
            {"cloudConstants3", &L.cloudConstants3}, {"smallCloudConstants", &L.smallCloudConstants},
            {"smallCloudColorHdr", &L.smallCloudColorHdr}, {"effectsConstants", &L.effectsConstants}, {"noiseParams0", &L.noiseParams0}};
        for (const auto& [name, v] : clouds) std::printf(",\"%s\":", name), arr(*v, 4);
        std::printf(",\"noiseDensityOffset\":"), num(L.noiseParams1[0]);
        std::printf("},\"timecycle\":{");
        for (size_t i = 0; i < tc.varCount(); i++) std::printf("%s\"%s\":", i ? "," : "", tc.varName(i).c_str()), num(f.kf[i]);
        std::printf("}}\n");
    }
    return 0;
}
