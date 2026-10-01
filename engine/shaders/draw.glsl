// Per-draw data (std430), one entry per indirect draw, indexed by gl_InstanceIndex (firstInstance = draw id).
// Must match struct DrawData in engine/src/render/renderer.cpp.
struct DrawData {
    vec4 row[3];                  // object-to-world, row-major 3x4
    uint diffuse, bump, spec, palette;  // bindless texture slots, 0xFFFFFFFF = none
    uint flags;                   // DF_* bits; tint palette row in bits 16..23
    float alphaRef;
    float shadowFalloff;          // trees: ShadowFalloff
    uint pad1;
    vec4 specParams;              // specularIntensityMult, specularFalloffMult, specularFresnel, Bumpiness
    vec4 specMask;                // specMapIntMask.xyz, emissiveMultiplier
    vec4 tree;                    // trees: SelfShadowing, UseTreeNormals, AlphaScale, AlphaTest
    vec4 billboard;               // trees_lod2: treeLod2Params
    vec4 billboardNormal;         // trees_lod2: treeLod2Normal
};

const uint DF_ALPHA_TEST = 1u, DF_DECAL = 2u, DF_TINT0 = 4u, DF_TINT1 = 8u, DF_CPV = 16u, DF_WATER = 32u;
const uint DF_SPEC_PARAMS = 64u;  // the effect has specularIntensityMult/FalloffMult/Fresnel (else GTA's default: 0, 0, 0.98)
const uint DF_EMISSIVE = 128u, DF_EMISSIVE_NIGHT = 256u;
const uint DF_TREE = 512u, DF_TREE_LOD = 1024u;  // PS_PropFoliageDeferred*; _LOD: ambient occlusion from vertex colour r/g
const uint DF_BILLBOARD = 2048u;  // trees_lod2: billboard.vert, PS_PropFoliageDeferredLod2, PS_CascadeShadows_texture
const uint NO_TEX = 0xFFFFFFFFu;

layout(std430, set = 0, binding = 1) readonly buffer Draws { DrawData draws[]; };
