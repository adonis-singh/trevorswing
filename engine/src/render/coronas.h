// GTA V's coronas (CCoronas, .data 0x1441b4210): glow sprites at light sources. Entity lights register records through
// fn_b3a850 (from fn_400100), the LOD light job fn_2c15c0 writes its own; per view fn_b3b0b0 fades, sizes and z-biases
// them and fn_b3b9b0 builds the camera-facing quads that VS_corona / PS_corona draw (fn_b22640).
#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "tse/lighting.h"
#include "tse/world.h"

namespace tse {

// One CCoronas record (0x30 bytes). flags as the main view reads them: 2 cone, 8 skipped, 0x10 no flare, 0x20 the cone
// opens up with distance, 0x80 no rotation (one layer), 0x100 no size ramp-up; byte 3 inner and byte 2 outer cone angle
// (whole degrees, 0..90).
struct CoronaRecord {
    float pos[3];
    uint32_t flags;
    float dir[4];  // unit direction, w = 1
    float size;
    uint32_t argb;  // colour 0xffRRGGBB
    float intensity, zBias;
};
static_assert(sizeof(CoronaRecord) == 0x30);
constexpr uint32_t kMaxCoronas = 0x440;

// misc.coronas.* and lodlight.* of visualsettings.dat (fn_b3cab0, CCoronas + 0xcc18..), sprite_brightness and
// sprite_size of the timecycle frame (keyframe 297, 298: globals 0x14481c184, 0x14481c188).
struct CoronaSettings {
    float sizeScaleGlobal, intensityScaleGlobal, screenspaceExpansion, zBiasMultiplier, zBiasDistanceNear, zBiasDistanceFar;
    float zBiasMin, zBiasMax, zBiasFromFinalSizeMultiplier, occlusionSizeScale, occlusionSizeMax, screenEdgeMinDistForFade;
    float doNGCoronas, layer1Multiplier, layer2Multiplier, scaleRampUp, scaleRampUpAngle, dirFadeoffStart, dirFadeoffDist;
    std::array<float, 3> baseValue;
    std::array<float, 3> lodCoronaRange;  // lodlight.{small,medium,large}.corona.range
    float lodCoronaSize, spriteBrightness, spriteSize, spriteScreenspaceExpansion;
    static CoronaSettings load(const Timecycle& tc, const TimecycleFrame& tf);
};

// A corona after fn_b3b0b0 for the main view, as engine/shaders/corona.vert reads it: biased centre and half size,
// colour and the vertex intensity (the record's processed intensity times the layer multipliers).
struct CoronaQuad {
    float centre[3], size;
    float colour[3], intensity;
};
static_assert(sizeof(CoronaQuad) == 32);

// fn_b3b0b0 for the main view (view type 0, size and intensity scales 1, camera above water) and fn_b3b9b0's layers.
// The screen-space expansion grows a corona by expansion x (1 - fade) x tanHalfH / width (viewport +0x408 over the
// screen width 0x142fa3600) times its view depth: a constant size in pixels.
std::vector<CoronaQuad> coronaQuads(const std::vector<CoronaRecord>& recs, const CoronaSettings& s, Vec3 eye, Vec3 forward, float tanHalfH,
                                    int width);

}  // namespace tse
