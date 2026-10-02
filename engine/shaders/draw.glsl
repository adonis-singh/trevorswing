// Per-draw data (std430), one entry per indirect draw, indexed by gl_InstanceIndex (firstInstance = draw id).
// Must match struct DrawData in engine/src/render/renderer.cpp.
struct DrawData {
    vec4 row[3];                  // object-to-world, row-major 3x4
    uint diffuse, bump, spec, palette;  // bindless texture slots, 0xFFFFFFFF = none
    uint flags;                   // DF_* bits; tint palette row in bits 16..23
    float alphaRef;
    float shadowFalloff;          // trees: ShadowFalloff
    uint terrain;                 // DF_TERRAIN: index into terrains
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
const uint DF_TERRAIN = 4096u;    // terrain_cb_w_4lyr*: gbuffer.frag terrain()
const uint NO_TEX = 0xFFFFFFFFu;

// Per terrain material of the frame. Must match struct TerrainData in engine/src/render/renderer.cpp.
struct TerrainData {
    uint diffuse[4], bump[4], height[4];  // texturesampler_layer0-3, bumpsampler_layer0-3, heightmapsamplerlayer0-3
    uint lookup;                          // lookupsampler
    uint mode;                            // TM_* bits
    uint pad[2];
    vec4 params;   // specularIntensityMult, specularFalloffMult, Bumpiness, bumpSelfShadowAmount
    vec4 specMap;  // _spm: specularIntensityMultSpecMap, specularFalloffMultSpecMap, specIntensityAdjust, specFalloffAdjust
};
const uint TM_BUMP = 1u;          // bump maps (every effect but the _lod ones)
const uint TM_SPEC_MAP = 2u;      // _spm: specular from the height maps' green
const uint TM_LOOKUP_BLEND = 4u;  // _2tex_blend: layer weights lerp(lookup, colour 1, colour 0 alpha)
const uint TM_LOOKUP = 8u;        // _cm: layer weights from the lookup map
const uint TM_UV1 = 16u;          // _2tex: layers 1-3 at uv1
const uint TM_PARALLAX = 32u;     // _pxm: self shadow 1 within 16 m of the parallax centre, as with parallax off

layout(std430, set = 0, binding = 1) readonly buffer Draws { DrawData draws[]; };
layout(std430, set = 0, binding = 12) readonly buffer Terrains { TerrainData terrains[]; };
