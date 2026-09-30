// Per-draw data (std430), one entry per indirect draw, indexed by gl_InstanceIndex (firstInstance = draw id).
// Must match struct DrawData in engine/src/render/renderer.cpp.
struct DrawData {
    vec4 row[3];                  // object-to-world, row-major 3x4
    uint diffuse, bump, spec, palette;  // bindless texture slots, 0xFFFFFFFF = none
    uint flags;                   // DF_* bits; tint palette row in bits 16..23
    float alphaRef;
    uint pad0, pad1;
    vec4 specParams;              // specularIntensityMult, specularFalloffMult, specularFresnel, Bumpiness
    vec4 specMask;                // specMapIntMask.xyz, emissiveMultiplier
};

const uint DF_ALPHA_TEST = 1u, DF_DECAL = 2u, DF_TINT0 = 4u, DF_TINT1 = 8u, DF_CPV = 16u, DF_WATER = 32u;
const uint DF_SPEC_PARAMS = 64u;  // the effect has specularIntensityMult/FalloffMult/Fresnel (else GTA's default: 0, 0, 0.98)
const uint DF_EMISSIVE = 128u, DF_EMISSIVE_NIGHT = 256u;
const uint NO_TEX = 0xFFFFFFFFu;

layout(std430, set = 0, binding = 1) readonly buffer Draws { DrawData draws[]; };
