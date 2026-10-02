// Per-draw data (std430), one entry per indirect draw, indexed by gl_InstanceIndex (firstInstance = draw id).
// Must match struct DrawData in engine/src/render/renderer.cpp.
struct DrawData {
    vec4 row[3];                  // object-to-world, row-major 3x4
    uint diffuse, bump, spec, palette;  // bindless texture slots, 0xFFFFFFFF = none
    uint flags;                   // DF_* bits; tint palette row in bits 16..23, DF_FUR: the shell layer in bits 24..26
    float alphaRef;
    float shadowFalloff;          // trees: ShadowFalloff
    uint local;                   // DF_TERRAIN: index into terrains, DF_FUR: into furs
    vec4 specParams;              // specularIntensityMult, specularFalloffMult, specularFresnel, Bumpiness
    vec4 specMask;                // specMapIntMask.xyz, emissiveMultiplier
    vec4 tree;                    // trees: SelfShadowing, UseTreeNormals, AlphaScale, AlphaTest
    vec4 billboard;               // trees_lod2: treeLod2Params
    vec4 billboardNormal;         // trees_lod2: treeLod2Normal
    uint uv2;                     // DF_FUR_MASK: uv2s row of the draw's vertex 0, minus the draw's vertex offset
    float wetness;                // wetnessMultiplier (1 for effects without it)
    uint detail;                  // DF_DETAIL: DetailSampler slot
    uint pad;
    vec4 detailSettings;          // DF_DETAIL: detailSettings (intensity, bump intensity, uv scale)
};

const uint DF_ALPHA_TEST = 1u, DF_DECAL = 2u, DF_TINT0 = 4u, DF_TINT1 = 8u, DF_CPV = 16u, DF_WATER = 32u;
const uint DF_SPEC_PARAMS = 64u;  // the effect has specularIntensityMult/FalloffMult/Fresnel (else GTA's default: 0, 0, 0.98)
const uint DF_EMISSIVE = 128u, DF_EMISSIVE_NIGHT = 256u;
const uint DF_TREE = 512u, DF_TREE_LOD = 1024u;  // PS_PropFoliageDeferred*; _LOD: ambient occlusion from vertex colour r/g
const uint DF_BILLBOARD = 2048u;  // trees_lod2: billboard.vert, PS_PropFoliageDeferredLod2, PS_CascadeShadows_texture
const uint DF_TERRAIN = 4096u;    // terrain_cb_w_4lyr*: gbuffer.frag terrain()
const uint DF_FUR = 8192u;        // grass_fur*: one draw per shell layer, gbuffer.frag fur()
const uint DF_FUR_MASK = 16384u;  // grass_fur_mask: fur strength from furMaskSampler, albedo times diffuseHfSampler
const uint DF_EMISSIVE_DECAL = 32768u;  // decal_emissive_only, decal_emissivenight_only: pDecalEmissive
const uint DF_DETAIL = 1u << 27, DF_DETAIL_DIFFUSE_MASK = 1u << 28;  // *_detail effects; _DIFFUSE_MASK: normal_diffspec_detail*
const uint NO_TEX = 0xFFFFFFFFu;

// Per terrain material of the frame. Must match struct TerrainData in engine/src/render/renderer.cpp.
struct TerrainData {
    uint diffuse[4], bump[4], height[4];  // texturesampler_layer0-3, bumpsampler_layer0-3, heightmapsamplerlayer0-3
    uint lookup;                          // lookupsampler
    uint mode;                            // TM_* bits
    uint pad[2];
    vec4 params;   // specularIntensityMult, specularFalloffMult, Bumpiness, bumpSelfShadowAmount
    vec4 specMap;  // _spm: specularIntensityMultSpecMap, specularFalloffMultSpecMap, specIntensityAdjust, specFalloffAdjust
    vec4 wetness;  // materialWetnessMultiplier, per layer
};
const uint TM_BUMP = 1u;          // bump maps (every effect but the _lod ones)
const uint TM_SPEC_MAP = 2u;      // _spm: specular from the height maps' green
const uint TM_LOOKUP_BLEND = 4u;  // _2tex_blend: layer weights lerp(lookup, colour 1, colour 0 alpha)
const uint TM_LOOKUP = 8u;        // _cm: layer weights from the lookup map
const uint TM_UV1 = 16u;          // _2tex: layers 1-3 at uv1
const uint TM_PARALLAX = 32u;     // _pxm: self shadow 1 within 16 m of the parallax centre, as with parallax off

// Per fur material of the frame (grass_fur_locals). Must match struct FurData in engine/src/render/renderer.cpp.
struct FurData {
    uint mask[4];         // fur_grass_rgba4_0..3: layers 2i and 2i+1 clip on mask i's green and alpha
    uint furMask, diffuseHf;  // grass_fur_mask: furMaskSampler, diffuseHfSampler
    uint pad[2];
    vec4 layerParams;     // furLayerParams: x shell spacing along the normal, w albedo scale at full fade
    vec4 uvScales;        // furUvScales: x diffuse and spec, y masks, z bump, w diffuseHf
    vec4 alphaDistance;   // furAlphaDistance: the fade from x to y metres
    vec4 alphaClip[2];    // furAlphaClip03, furAlphaClip47
    vec4 shadow[2];       // furShadow03, furShadow47
};

layout(std430, set = 0, binding = 1) readonly buffer Draws { DrawData draws[]; };
layout(std430, set = 0, binding = 12) readonly buffer Terrains { TerrainData terrains[]; };
layout(std430, set = 0, binding = 14) readonly buffer Furs { FurData furs[]; };
layout(std430, set = 0, binding = 16) readonly buffer Uv2s { vec2 uv2s[]; };  // drawables.tsc uv2
