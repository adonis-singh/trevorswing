#pragma once
// Cloud hats: cloudhats.tsc (engine/importer/CloudHats.cs) and the run-time state fn_b28e90 draws them with.
#include <array>
#include <cstdint>
#include <vector>

namespace tse {
namespace fmt {

struct HatManager {
    float desiredTransitionTimeSec, camPositionScaler[3], altitudeScrollScaler;
};
static_assert(sizeof(HatManager) == 20);

struct HatFrag {
    uint32_t name, layerStart, layerCount;
    float position[3], rotation[3], scale[3], transitionAlphaRange, transitionMidPoint;
    uint32_t enabled;
    float angularVelocity[3], animBlendWeights[3], uvVelocity[3][2];
    uint32_t animMode[3], showLayer[3], enableAnimations;
};
static_assert(sizeof(HatFrag) == 136);

struct HatLayer {
    uint32_t frag, filename, materialStart, materialCount, geomStart, geomCount;
    float costFactor, rotationScale, camPositionScalerAdjust, transitionInTimePercent, transitionOutTimePercent,
        transitionInDelayPercent, transitionOutDelayPercent, heightTigger, heightFadeRange;
    uint32_t pad;
};
static_assert(sizeof(HatLayer) == 64);

enum HatEffect : uint32_t { HatFast = 0, HatAnim = 1, HatAnimSoft = 2, HatSoft = 3, HatAltitude = 4 };

struct HatMaterial {
    uint32_t effect;
    uint32_t textures[6];  // Density, Normal, DetailDensity, DetailNormal, DetailDensity2, DetailNormal2 (~0: none)
    float rescaleUV[3][2], uvOffset[3][2], animScale[3][2];
    float softParticleRange, envMapAlphaScale;
    uint32_t pad;
};
static_assert(sizeof(HatMaterial) == 112);

struct HatGeom {
    uint32_t layer, material, firstIndex, indexCount, vertexOffset;
};
static_assert(sizeof(HatGeom) == 20);

struct HatVertex {
    float pos[3], colour[4], normal[3], uv[2], tangent[4];
};
static_assert(sizeof(HatVertex) == 64);

// cloudkeyframes.xml settings set; fields in fn_b2cd00's output order: piercing, scale diffuse/fill/ambient + wrap,
// scale fill colours, light colour, colour, ambient, sky, bounce, east, west, density shift/scale + scattering
struct HatSet {
    uint32_t name, nameHash;
    uint32_t keyStart[11], keyCount[11];
};
static_assert(sizeof(HatSet) == 96);

struct HatKey {
    float time, value[4];
};
static_assert(sizeof(HatKey) == 20);

}  // namespace fmt

// What fn_b28e90 takes from the game at run time (engine/tools/gta_lights_peek.py hat_state, render buffer side).
struct CloudHatState {
    struct Frag {
        bool active = false;              // frag +0x9a
        std::array<float, 3> angle{};     // frag +0x150, rotation accumulated from mAngularVelocity
        std::array<float, 6> uvOffset{};  // frag +0x170 (three layers, xy each), from mUVVelocity
    };
    std::vector<Frag> frags;        // clouds.xml order; empty: no cloud hats drawn
    std::vector<float> layerAlpha;  // per cloudhats.tsc layer (layer +0x84); 0 when not enabled
};

}  // namespace tse
