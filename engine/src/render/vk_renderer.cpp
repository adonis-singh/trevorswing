#include "tse/renderer.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "frame_globals.h"
#include "lights.h"
#include "occlusion.h"
#include "vk_streamer.h"
#include "vk_msm2_hero.h"
#include "vk_msm2_scene.h"
#include "msm2/suit_pose.h"
#include "msm2/web_look.h"
#include "msm2/ledge.h"
#include <filesystem>
#include <optional>
#include "tse/cloudhats.h"
#include "vk.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

namespace tse {

static const uint32_t kGbufferVert[] = {
#include "gbuffer.vert.inc"
};
static const uint32_t kGbufferFrag[] = {
#include "gbuffer.frag.inc"
};
static const uint32_t kFullscreenVert[] = {
#include "fullscreen.vert.inc"
};
static const uint32_t kLightingFrag[] = {
#include "lighting.frag.inc"
};
static const uint32_t kSkyVert[] = {
#include "sky.vert.inc"
};
static const uint32_t kSkyFrag[] = {
#include "sky.frag.inc"
};
static const uint32_t kSkyDiscVert[] = {
#include "skydisc.vert.inc"
};
static const uint32_t kSkyDiscFrag[] = {
#include "skydisc.frag.inc"
};
static const uint32_t kPerlinFrag[] = {
#include "perlin.frag.inc"
};
static const uint32_t kFogFrag[] = {
#include "fog.frag.inc"
};
static const uint32_t kFogRaysFrag[] = {
#include "fograys.frag.inc"
};
static const uint32_t kTonemapFrag[] = {
#include "tonemap.frag.inc"
};
static const uint32_t kBloomFrag[] = {
#include "bloom.frag.inc"
};
static const uint32_t kExposureComp[] = {
#include "exposure.comp.inc"
};
static const uint32_t kSsdoDownscaleComp[] = {
#include "ssdo_downscale.comp.inc"
};
static const uint32_t kSsdoComp[] = {
#include "ssdo.comp.inc"
};
static const uint32_t kSsdoUpscaleComp[] = {
#include "ssdo_upscale.comp.inc"
};
static const uint32_t kTaaComp[] = {
#include "taa.comp.inc"
};
static const uint32_t kTaaResolveFrag[] = {
#include "taa_resolve.frag.inc"
};
static const uint32_t kShadowVert[] = {
#include "shadow.vert.inc"
};
static const uint32_t kShadowFrag[] = {
#include "shadow.frag.inc"
};
static const uint32_t kBillboardVert[] = {
#include "billboard.vert.inc"
};
static const uint32_t kBillboardShadowVert[] = {
#include "billboard_shadow.vert.inc"
};
static const uint32_t kShadowResolveFrag[] = {
#include "shadow_resolve.frag.inc"
};
static const uint32_t kLightVert[] = {
#include "light.vert.inc"
};
static const uint32_t kLightFrag[] = {
#include "light.frag.inc"
};
static const uint32_t kDistantLightsVert[] = {
#include "distant_lights.vert.inc"
};
static const uint32_t kDistantLightsFrag[] = {
#include "distant_lights.frag.inc"
};
static const uint32_t kCoronaVert[] = {
#include "corona.vert.inc"
};
static const uint32_t kCoronaFrag[] = {
#include "corona.frag.inc"
};
static const uint32_t kCloudhatVert[] = {
#include "cloudhat.vert.inc"
};
static const uint32_t kCloudhatFrag[] = {
#include "cloudhat.frag.inc"
};
static const uint32_t kReflectionParabFrag[] = {
#include "reflection_parab.frag.inc"
};
static const uint32_t kReflectionBlurFrag[] = {
#include "reflection_blur.frag.inc"
};
static const uint32_t kReflectionGbufferFrag[] = {
#include "reflection_gbuffer.frag.inc"
};
static const uint32_t kReflectionLightFrag[] = {
#include "reflection_light.frag.inc"
};

static uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; s++) {
        char c = *s;
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
        h += static_cast<uint8_t>(c);
        h += h << 10;
        h ^= h >> 6;
    }
    h += h << 3;
    h ^= h >> 11;
    h += h << 15;
    return h;
}

namespace {

// engine/shaders/draw.glsl
struct DrawData {
    float row[12];
    uint32_t diffuse, bump, spec, palette;
    uint32_t flags;
    float alphaRef;
    float shadowFalloff;
    uint32_t local;
    float specParams[4];
    float specMask[4];
    float tree[4];
    float billboard[4], billboardNormal[4];
    uint32_t uv2;
    float wetness;
    uint32_t detail, pad;
    float detailSettings[4];
};
static_assert(sizeof(DrawData) == 192);

// engine/shaders/draw.glsl
struct TerrainData {
    uint32_t diffuse[4], bump[4], height[4];
    uint32_t lookup, mode, pad[2];
    float params[4], specMap[4], wetness[4];
};
static_assert(sizeof(TerrainData) == 112);

// engine/shaders/draw.glsl
struct FurData {
    uint32_t mask[4], furMask, diffuseHf, pad[2];
    float layerParams[4], uvScales[4], alphaDistance[4], alphaClip[2][4], shadow[2][4];
};
static_assert(sizeof(FurData) == 144);
constexpr uint32_t kFurLayers = 8;
// drawables.tsc uv2geoms
struct Uv2Geom {
    uint32_t geom, row;
};  // the passes of grass_fur's deferred technique (VS/PS _Zero.._Seven)

// sky.tsc "skyverts" (engine/importer/Sky.cs)
struct SkyVertex {
    float pos[3], uv0[2], uv1[2];
};

// engine/shaders/cloudhat.glsl
struct HatDraw {
    float world[12];
    Vec4f skyColor, eastMinusWest, west, sunDir, sunColor, cloudColor, ambient, bounce;
    Vec4f densityShiftScale, scatter, piercing, scaleDFA, wrap, animCombine, animSculpt, animBlendWeights;
    Vec4f uvOffset[2];
    float rescaleUV[3][2], uvOffset1to3[3][2], animScale[3][2];
    float softParticleRange;
    uint32_t effect;
    uint32_t tex[6];
    uint32_t firstIndex, vertexOffset;
};
static_assert(sizeof(HatDraw) == 448);

namespace DF {
constexpr uint32_t AlphaTest = 1, Decal = 2, Tint0 = 4, Tint1 = 8, Cpv = 16, SpecParams = 64, Emissive = 128, EmissiveNight = 256, Tree = 512, TreeLod = 1024,
                   Billboard = 2048, Terrain = 4096, Fur = 8192, FurMask = 16384, EmissiveDecal = 32768,
                   Detail = 1u << 27, DetailDiffuseMask = 1u << 28;
}
namespace TM {
constexpr uint32_t Bump = 1, SpecMap = 2, LookupBlend = 4, Lookup = 8, Uv1 = 16, Parallax = 32;
}
constexpr uint32_t kNoTex = 0xFFFFFFFFu;
// fxtextures.tsc order (engine/importer/FxTextures.cs)
constexpr uint32_t kFxCloudNoise = 0, kFxDistantLight = 1, kFxWaterNoise = 2, kFxPerlinBase = 3, kFxNoise16 = 4, kFxDither = 5, kFxMoon = 6,
                   kFxCorona = 7, kFxStarfield = 8, kFxBlueNoise = 9;
constexpr uint32_t kPerlinRes = 512;  // PERLIN_NOISE_MAP (fn_b745e0)
constexpr uint32_t kSsdoDivisor = 4;  // SSDO targets: screen / table 0x1424a6658[0x142fa61e0] (fn_339fe0), index 0 in the dump
// Snapshot SSDO warmup: the history (weight 0.8) holds 0.8^32 = 8e-4 of the first sample.
constexpr uint32_t kSsdoFrames = 32;
// GTA's TAA jitter cycle: frame i (1..8) samples each pixel at (H2(i) - 1/2, 1/2 - H3(i)) pixels from its centre (x
// right, y down), H_b the radical inverse in base b (TemporalAAParams1.xy x TextureSize in all 40 frames of the live
// fn_300010 cbuffer, gta_taa_peek)
constexpr uint32_t kTaaFrames = 8;

// REFLECTION_MAP_COLOUR (fn_2760c0 @0x276310..0x2763be) at settings ReflectionQuality 2: height S = the power of two
// at or below sqrt(max(1, W / 2) * max(1, H / 2)), width 2 S; 6 mips below S = 1024, else 7 + log2(S / 1024). The
// cube faces (REFLECTION_MAP_COLOUR_CUBE, fn_44a0d0 from @0x27647f) are S x S.
struct ReflectionSize {
    uint32_t s, mips;
};
ReflectionSize reflectionSize(uint32_t W, uint32_t H) {
    uint32_t a = std::max(1u, W / 2), b = std::max(1u, H / 2);
    uint32_t side = static_cast<uint32_t>(std::sqrt(static_cast<float>(a * b)));
    uint32_t log2s = static_cast<uint32_t>(std::bit_width(side)) - 1;
    return {1u << log2s, log2s < 10 ? 6u : 7u + (log2s - 10)};
}

float radicalInverse(uint32_t i, uint32_t base) {
    float f = 1.0f, r = 0.0f;
    for (; i; i /= base) f /= static_cast<float>(base), r += f * static_cast<float>(i % base);
    return r;
}

// Opaque also covers alpha-clipped materials. ShadowProxy materials are drawn only into the shadow maps.
enum class MatClass : uint8_t { Opaque, Decal, Alpha, ShadowProxy, Skip };

constexpr int kCascades = 4;
constexpr uint32_t kShadowRes = 2048;  // per cascade; the atlas is kShadowRes x 4 kShadowRes

// Orthographic sun cascades. Light space: lx, ly across the light, lz towards the sun.
struct Cascades {
    Vec3 lx, ly, lz;
    float cx[kCascades], cy[kCascades], radius[kCascades];
    float zNear[kCascades], zFar[kCascades];  // light-space depth range (along lz): sun end, far end
    // Sphere against the cascade box.
    bool touches(int i, Vec3 c, float r) const {
        float x = c.x * lx.x + c.y * lx.y + c.z * lx.z - cx[i], y = c.x * ly.x + c.y * ly.y + c.z * ly.z - cy[i];
        float z = c.x * lz.x + c.y * lz.y + c.z * lz.z;
        return std::abs(x) <= radius[i] + r && std::abs(y) <= radius[i] + r && z >= zFar[i] - r && z <= zNear[i] + r;
    }
};

// Per material: textures.tsc indices (kNoTex when absent) and the DrawData fields that do not depend on the entity.
struct MatInfo {
    uint32_t diffuse = kNoTex, bump = kNoTex, spec = kNoTex, palette = kNoTex;
    bool castsShadow = false;
    uint32_t flags = 0;
    float alphaRef = 0.5f;
    float specParams[4] = {0, 0, 0.98f, 0};
    float specMask[4] = {0, 0, 0, 0};
    float shadowFalloff = 0;
    float tree[4] = {0, 0, 0, 0};
    float billboard[4] = {0, 0, 0, 0}, billboardNormal[4] = {0, 0, 0, 0};
    float wetness = 1;  // wetnessMultiplier; effects without it (emissive*) apply the wetness unscaled
    uint32_t detail = kNoTex;
    float detailSettings[4] = {0, 0, 0, 0};
    uint32_t local = kNoTex;  // DF::Terrain: index into terrainMats, DF::Fur: into furMats
    MatClass cls = MatClass::Opaque;
};

struct Target {
    vk::Image img;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

// the push constant range at offset 0: shadow.vert's cascade index, ssdo*.comp's frame and history
constexpr VkShaderStageFlags kVertexCompute = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_COMPUTE_BIT;

// engine/shaders/bloom.frag push constants (offset 16)
struct BloomPush {
    float texel[2], weight, pad;
    uint32_t src, mode, taps, pad2;
    Vec4f a, b, c;
};

// Bloom chain targets (fn_2c9530): the bloom buffer and level 0 at 1/2, levels 1..3 at 1/4, 1/8, 1/16, each level with
// a blur temporary of the same size. Lens artefacts (fn_309940): the lens target 0x2ed3170 and the streak ghost's target
// 0x2ed3100 at 1/2, the streak levels 0x2ed30d8 / e0 / e8 at 1/4, 1/8, 1/16.
constexpr uint32_t kBloomTargets = 14;
enum BloomTarget : uint32_t {
    kBloomBuffer, kBloomL0, kBloomT0, kBloomL1, kBloomT1, kBloomL2, kBloomT2, kBloomL3, kBloomT3,
    kLens, kLensGhost, kStreak1, kStreak2, kStreak3
};
constexpr uint32_t kBloomShift[kBloomTargets] = {1, 1, 1, 2, 2, 3, 3, 4, 4, 1, 1, 2, 3, 4};

}  // namespace

// reflection cube face f: clip (sc, tc, near, ma) of P - centre, with Vulkan's cube face selection (sc, tc, ma per
// major axis; reflection_light.frag kFaceAxes)
constexpr Vec3 kFaceAxes[6][3] = {{{0, 0, -1}, {0, -1, 0}, {1, 0, 0}},  {{0, 0, 1}, {0, -1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
                                  {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};

struct Renderer::Impl {
    static constexpr float kNear = 0.25f;
    static constexpr VkFormat kGbufFormats[4] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_R8G8B8A8_UNORM,
                                                 VK_FORMAT_R8G8B8A8_UNORM};
    static constexpr VkFormat kDepth = VK_FORMAT_D32_SFLOAT, kHdr = VK_FORMAT_R16G16B16A16_SFLOAT, kLdr = VK_FORMAT_R8G8B8A8_UNORM,
                              kFogRays = VK_FORMAT_R32G32_SFLOAT, kReflGbuf = VK_FORMAT_R8G8B8A8_UNORM;

    const Cache& cache;
    WorldView world;
    Timecycle timecycle;
    std::span<const fmt::Drawable> drawables;
    std::span<const fmt::Model> models;
    std::span<const fmt::Geom> geoms;
    std::span<const fmt::Material> materials;
    std::span<const fmt::Param> params;
    std::span<const Vec4f> values;  // float4s
    std::vector<MatInfo> mats;
    std::vector<DrawData> matDraw;        // per material, render()'s materialDraw
    std::vector<uint64_t> matDrawFrame;   // the frame each was built in
    std::vector<TerrainData> terrainMats;  // textures as textures.tsc indices
    std::vector<FurData> furMats;          // textures as textures.tsc indices
    std::unordered_map<uint32_t, uint32_t> geomUv2;  // grass_fur_mask geometry -> first drawables.tsc uv2 row
    SceneLights sceneLights;
    Occlusion occlusion;
    std::span<const fmt::TcModBox> tcBoxes;
    uint32_t lightFalloffVar, lodlightRangeVar;
    uint32_t cloudDensityVar, cloudSoftnessVar, cloudOpacityVar, fogShadowAmountVar, fogShadowFalloffVar, fogShadowBaseVar;
    uint32_t shadowDistanceMultVar;
    uint32_t spriteBrightnessVar, spriteTwinkleVar;
    uint32_t skySunHdrVar, skyMoonItenVar, skyStarsItenVar, skySunDiscSizeVar, skyMoonDiscSizeVar;
    uint32_t lodMultVar, ssaoIntenVar, reflectionHdrMultVar;
    std::array<uint32_t, 7> lodMultLevelVar;  // per rage::eLodType
    DistantHours distantHours;

    vk::Context ctx;
    std::string msm2Dir,programCache;
    std::unique_ptr<msm2::assets::Archives> msm2Assets;
    std::unique_ptr<vk::Programs> nativePrograms;
    std::unique_ptr<vk::HeroScene> nativeScene;
    struct NativeSuit {
        std::unique_ptr<Msm2Hero> hero;
        std::unique_ptr<vk::HeroFrameGpu> frame; // destroyed before its CPU source
        uint64_t used=0;
    };
    std::map<std::string,NativeSuit> nativeSuits;
    Msm2Hero* nativeHero=nullptr;
    vk::HeroFrameGpu* nativeFrame=nullptr;
    uint64_t nativeSuitUse=0;
    bool nativeSuitCacheHit=false;
    std::unique_ptr<vk::HeroEnvironment> nativeEnvironment;
    std::unique_ptr<vk::HeroLightLookup> nativeLightLookup;
    std::array<uint16_t,256> nativeDither{};
    vk::HeroFrame nativeInput{};
    std::unique_ptr<msm2::WebLook> nativeWebLook;
    std::unique_ptr<Msm2Hero::Material> nativeWebMaterial;
    std::unique_ptr<vk::DrawGpu> nativeWebResidency;
    vk::DrawGpu::Material nativeWebGpuMaterial;
    struct NativeKnotModel {
        std::vector<Msm2Mesh> meshes;
        std::vector<Msm2Hero::Material> materials;
        std::vector<vk::HeroGpu::Mesh> gpuMeshes;
        std::vector<vk::DrawGpu::Material> gpuMaterials;
    };
    std::vector<NativeKnotModel> nativeKnotModels;
    NativeKnotModel nativeConeModel;
    struct NativeConeMesh {
        std::vector<Msm2Mesh> meshes;
        std::vector<vk::HeroGpu::Mesh> gpuMeshes;
        std::vector<Msm2Matrix> current,previous;
    };
    std::unordered_map<uint32_t,std::shared_ptr<NativeConeMesh>> nativeConeMeshes;
    struct NativeRopeMesh {
        std::vector<msm2::Vec3> points;
        msm2::SplineTube tube;
        Msm2Mesh mesh{msm2::SplineTube{}};
        Msm2SceneObject instance{};
    };
    std::unordered_map<uint32_t,NativeRopeMesh> nativeRopeMeshes;
    uint64_t nativeRopeSourceAsset=0;
    uint32_t nativeWebRebuilds=0,nativeWebHistoryDraws=0;
    uint32_t nativeConeDraws=0;
    std::vector<vk::NativeMeshDraw> nativeWebDraws;
    std::optional<Camera> previousCamera;
    VkImageView nativeAoView = VK_NULL_HANDLE;
    RenderStats lastStats{};
    Streamer streamer;
    VkSampler sampler = VK_NULL_HANDLE, shadowSampler = VK_NULL_HANDLE, clampSampler = VK_NULL_HANDLE, trilinearClampSampler = VK_NULL_HANDLE,
              trilinearWrapClampSampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout frameLayout = VK_NULL_HANDLE, targetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet targetSet = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pGbuffer = VK_NULL_HANDLE, pDecal = VK_NULL_HANDLE, pDecalEmissive = VK_NULL_HANDLE, pLighting = VK_NULL_HANDLE, pSky = VK_NULL_HANDLE, pFog = VK_NULL_HANDLE, pFogRays = VK_NULL_HANDLE,
               pTonemap = VK_NULL_HANDLE, pExposure = VK_NULL_HANDLE, pShadow = VK_NULL_HANDLE, pShadowResolve = VK_NULL_HANDLE,
               pLight = VK_NULL_HANDLE, pDistantLights = VK_NULL_HANDLE, pCorona = VK_NULL_HANDLE, pPerlin = VK_NULL_HANDLE, pBloom = VK_NULL_HANDLE,
               pLensAdd = VK_NULL_HANDLE, pHat = VK_NULL_HANDLE, pSkyDisc = VK_NULL_HANDLE, pGbufferTwoSided = VK_NULL_HANDLE,
               pBillboard = VK_NULL_HANDLE, pBillboardShadow = VK_NULL_HANDLE, pSsdoDownscale = VK_NULL_HANDLE, pSsdo = VK_NULL_HANDLE,
               pSsdoUpscale = VK_NULL_HANDLE, pTaa = VK_NULL_HANDLE, pTaaResolve = VK_NULL_HANDLE, pSkyCube = VK_NULL_HANDLE,
               pReflectionParab = VK_NULL_HANDLE, pReflectionBlur = VK_NULL_HANDLE, pReflectionGbuffer = VK_NULL_HANDLE,
               pReflectionGbufferTwoSided = VK_NULL_HANDLE, pReflectionLight = VK_NULL_HANDLE, pReflectionCorona = VK_NULL_HANDLE;
    vk::Image shadowAtlas, perlinMap;
    vk::Buffer globalsBuf, exposureBuf, skyBuf, hatMeshBuf, uv2Buf;
    uint32_t skyIndexCount = 0;
    // the frame's render targets for one output size, kept between frames
    struct Targets {
        struct {
            Target gbuf[4], depth, hdr, ldr, bloom[kBloomTargets], ssdoDepth, ssdoPacked, ao, ssdoHistory[2], taaAcc, fogRays, reflCube, reflMap,
                reflGb[2], reflDepth;
        } t;
        uint32_t w = 0, h = 0;
        std::vector<VkImageView> reflViews;  // the cube faces, then the paraboloid mips
        vk::Buffer readback;
        std::vector<Target*> all() {
            std::vector<Target*> v{&t.depth, &t.hdr, &t.ldr, &t.ssdoDepth, &t.ssdoPacked, &t.ao, &t.taaAcc, &t.fogRays, &t.reflCube, &t.reflMap, &t.reflDepth};
            for (Target& a : t.gbuf) v.push_back(&a);
            for (Target& a : t.bloom) v.push_back(&a);
            for (Target& a : t.ssdoHistory) v.push_back(&a);
            for (Target& a : t.reflGb) v.push_back(&a);
            return v;
        }
    } tg;
    // per frame in flight: the frame set over the frame's host-visible buffers (grown when a frame needs more), the
    // command buffer and its fence
    static constexpr uint32_t kFramesInFlight = 2;
    struct FrameSlot {
        VkDescriptorSet frameSet = VK_NULL_HANDLE;
        vk::Buffer drawBuf, cmdBuf, dynVB, dynIB, lightBuf, spriteBuf, hatBuf, coronaBuf, terrainBuf, furBuf, cubeLightBuf;
        VkCommandBuffer cb = VK_NULL_HANDLE;
        VkFence done = VK_NULL_HANDLE;
        std::vector<std::unique_ptr<vk::Programs::Recorded>> nativeRecorded;
        std::vector<std::shared_ptr<NativeConeMesh>> nativeConeAssets;  // retained until this frame fence
    } slots[kFramesInFlight];
    uint64_t frameCount = 0;
    const fmt::HatManager& hatManager;
    std::span<const fmt::HatFrag> hatFrags;
    std::span<const fmt::HatLayer> hatLayers;
    std::span<const fmt::HatMaterial> hatMaterials;
    std::span<const fmt::HatGeom> hatGeoms;

    Impl(const Cache& c, const std::unordered_set<std::string>& ipl, const std::vector<const char*>& instanceExtensions,
         const std::string& install,const RenderDevice* sharedDevice)
        : cache(c),
          world(c, ipl),
          timecycle(c.timecycle),
          drawables(c.drawables.get<fmt::Drawable>("drawables")),
          models(c.drawables.get<fmt::Model>("models")),
          geoms(c.drawables.get<fmt::Geom>("geoms")),
          materials(c.drawables.get<fmt::Material>("materials")),
          params(c.drawables.get<fmt::Param>("params")),
          values(c.drawables.get<Vec4f>("values")),
          sceneLights(c),
          occlusion(c),
          tcBoxes(c.world.get<fmt::TcModBox>("tcmods")),
          lightFalloffVar(timecycle.var("light_falloff_mult")),
          lodlightRangeVar(timecycle.var("lodlight_range_mult")),
          cloudDensityVar(timecycle.var("cloud_shadow_density")),
          cloudSoftnessVar(timecycle.var("cloud_shadow_softness")),
          cloudOpacityVar(timecycle.var("cloud_shadow_opacity")),
          fogShadowAmountVar(timecycle.var("fog_shadow_amount")),
          fogShadowFalloffVar(timecycle.var("fog_shadow_falloff")),
          fogShadowBaseVar(timecycle.var("fog_shadow_base_height")),
          shadowDistanceMultVar(timecycle.var("dir_shadow_distance_multiplier")),
          spriteBrightnessVar(timecycle.var("sprite_brightness")),
          spriteTwinkleVar(timecycle.var("sprite_distant_light_twinkle")),
          skySunHdrVar(timecycle.var("sky_sun_hdr")),
          skyMoonItenVar(timecycle.var("sky_moon_iten")),
          skyStarsItenVar(timecycle.var("sky_stars_iten")),
          skySunDiscSizeVar(timecycle.var("sky_sun_disc_size")),
          skyMoonDiscSizeVar(timecycle.var("sky_moon_disc_size")),
          lodMultVar(timecycle.var("lod_mult")),
          ssaoIntenVar(timecycle.var("ssao_inten")),
          reflectionHdrMultVar(timecycle.var("reflection_hdr_mult")),
          lodMultLevelVar{timecycle.var("lod_mult_hd"), timecycle.var("lod_mult_lod"), timecycle.var("lod_mult_slod1"),
                          timecycle.var("lod_mult_slod2"), timecycle.var("lod_mult_slod3"), timecycle.var("lod_mult_orphanhd"),
                          timecycle.var("lod_mult_slod4")},
          distantHours{timecycle.visual("distantlights.hourStart"), timecycle.visual("distantlights.hourEnd"),
                       timecycle.visual("distantlights.streetLightHourStart"), timecycle.visual("distantlights.streetLighthourEnd")},
          ctx(instanceExtensions,!install.empty(),sharedDevice),
          msm2Dir(install),
          programCache((std::filesystem::path(c.world.path()).parent_path()/"msm2_programs").string()),
          streamer(ctx, c, StreamBudget{}),
          hatManager(c.cloudhats.get<fmt::HatManager>("hatmanager")[0]),
          hatFrags(c.cloudhats.get<fmt::HatFrag>("hatfrags")),
          hatLayers(c.cloudhats.get<fmt::HatLayer>("hatlayers")),
          hatMaterials(c.cloudhats.get<fmt::HatMaterial>("hatmaterials")),
          hatGeoms(c.cloudhats.get<fmt::HatGeom>("hatgeoms")) {
        classifyMaterials();
        matDraw.resize(mats.size());
        matDrawFrame.assign(mats.size(), 0);
        globalsBuf = ctx.buffer(sizeof(Globals), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        exposureBuf = ctx.buffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        shadowAtlas = ctx.image(kDepth, kShadowRes, kShadowRes * kCascades, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                                VK_IMAGE_ASPECT_DEPTH_BIT);
        perlinMap = ctx.image(VK_FORMAT_R8G8B8A8_UNORM, kPerlinRes, kPerlinRes, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                              VK_IMAGE_ASPECT_COLOR_BIT);
        // sky.vert's storage buffer: index count, the u32 indices, then position, uv0, uv1 per vertex
        auto skyVerts = c.sky.get<SkyVertex>("skyverts");
        auto skyIdx = c.sky.get<uint32_t>("skyindices");
        skyIndexCount = static_cast<uint32_t>(skyIdx.size());
        size_t skyBytes = 4 + skyIdx.size_bytes() + skyVerts.size_bytes();
        skyBuf = ctx.buffer(skyBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        auto* sb = static_cast<uint8_t*>(skyBuf.mapped);
        std::memcpy(sb, &skyIndexCount, 4);
        std::memcpy(sb + 4, skyIdx.data(), skyIdx.size_bytes());
        std::memcpy(sb + 4 + skyIdx.size_bytes(), skyVerts.data(), skyVerts.size_bytes());
        // cloudhat.vert's mesh buffer, laid out as the sky's
        auto hatVerts = c.cloudhats.get<fmt::HatVertex>("hatverts");
        auto hatIdx = c.cloudhats.get<uint32_t>("hatindices");
        uint32_t hatIndexCount = static_cast<uint32_t>(hatIdx.size());
        hatMeshBuf = ctx.buffer(4 + hatIdx.size_bytes() + hatVerts.size_bytes(), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        auto* hb = static_cast<uint8_t*>(hatMeshBuf.mapped);
        std::memcpy(hb, &hatIndexCount, 4);
        std::memcpy(hb + 4, hatIdx.data(), hatIdx.size_bytes());
        std::memcpy(hb + 4 + hatIdx.size_bytes(), hatVerts.data(), hatVerts.size_bytes());
        auto uv2 = c.drawables.get<std::array<float, 2>>("uv2");
        for (const Uv2Geom& u : c.drawables.get<Uv2Geom>("uv2geoms")) geomUv2[u.geom] = u.row;
        uv2Buf = ctx.buffer(std::max<size_t>(8, uv2.size_bytes()), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        std::memcpy(uv2Buf.mapped, uv2.data(), uv2.size_bytes());
        createLayouts();
        createPipelines();
    }

    ~Impl() {
        vkDeviceWaitIdle(ctx.dev);
        for(auto& slot:slots) { slot.nativeRecorded.clear();slot.nativeConeAssets.clear(); }
        nativeSuits.clear();nativeLightLookup.reset();nativeEnvironment.reset();
        for (VkPipeline p : {pGbuffer, pDecal, pDecalEmissive, pLighting, pSky, pFog, pFogRays, pTonemap, pExposure, pShadow, pShadowResolve, pLight, pDistantLights, pCorona, pPerlin,
                             pBloom, pLensAdd, pHat, pSkyDisc, pGbufferTwoSided, pBillboard, pBillboardShadow, pSsdoDownscale, pSsdo, pSsdoUpscale,
                             pTaa, pTaaResolve, pSkyCube, pReflectionParab, pReflectionBlur, pReflectionGbuffer, pReflectionGbufferTwoSided,
                             pReflectionLight, pReflectionCorona})
            vkDestroyPipeline(ctx.dev, p, nullptr);
        ctx.destroy(shadowAtlas);
        ctx.destroy(perlinMap);
        ctx.destroy(skyBuf);
        ctx.destroy(hatMeshBuf);
        ctx.destroy(uv2Buf);
        vkDestroySampler(ctx.dev, shadowSampler, nullptr);
        vkDestroySampler(ctx.dev, clampSampler, nullptr);
        vkDestroySampler(ctx.dev, trilinearClampSampler, nullptr);
        vkDestroySampler(ctx.dev, trilinearWrapClampSampler, nullptr);
        vkDestroyPipelineLayout(ctx.dev, layout, nullptr);
        vkDestroyDescriptorPool(ctx.dev, descPool, nullptr);
        vkDestroyDescriptorSetLayout(ctx.dev, frameLayout, nullptr);
        vkDestroyDescriptorSetLayout(ctx.dev, targetLayout, nullptr);
        vkDestroySampler(ctx.dev, sampler, nullptr);
        ctx.destroy(globalsBuf);
        ctx.destroy(exposureBuf);
        destroyTargets();
        for (FrameSlot& s : slots) {
            for (vk::Buffer* b : {&s.drawBuf, &s.cmdBuf, &s.dynVB, &s.dynIB, &s.lightBuf, &s.spriteBuf, &s.hatBuf, &s.coronaBuf, &s.terrainBuf, &s.furBuf,
                                  &s.cubeLightBuf})
                ctx.destroy(*b);
            vkDestroyFence(ctx.dev, s.done, nullptr);
        }
    }

    // Material setup per GTA effect (shader name) and render bucket (0 opaque, 1 alpha, 2 decal, 3 cutout, 6 water).
    // Textures and parameters are the effect's own (see the deferred pixel shaders listed in gbuffer.frag): diffuse
    // (first terrain layer for terrain effects), bump, spec, tint palette; specularIntensityMult, specularFalloffMult,
    // specularFresnel, specMapIntMask, Bumpiness, emissiveMultiplier. Effects that write no albedo (shadow proxies,
    // normal/spec/ambient-only decals), cables, distance maps and water are not drawn. Tree effects (cutout
    // bucket) clip in their own programs, not by gAlphaRefVec0.
    void classifyMaterials() {
        static const std::unordered_set<std::string> skip = {"trees_shadow_proxy", "decal_shadow_only", "decal_normal_only", "decal_spec_only",
                                                             "decal_amb_only", "spec_decal", "distance_map", "cable"};
        const uint32_t hDiffuse = joaat("diffusesampler"), hLayer0 = joaat("texturesampler_layer0"), hBump = joaat("bumpsampler"),
                       hSpec = joaat("specsampler"), hPalette = joaat("tintpalettesampler"), hSpecInt = joaat("specularintensitymult"),
                       hFalloff = joaat("specularfalloffmult"), hFresnel = joaat("specularfresnel"), hMask = joaat("specmapintmask"),
                       hBumpiness = joaat("bumpiness"), hEmissive = joaat("emissivemultiplier"), hSelfShadow = joaat("selfshadowing"),
                       hTreeNormals = joaat("usetreenormals"), hAlphaScale = joaat("alphascale"), hAlphaTest = joaat("alphatest"),
                       hShadowFalloff = joaat("shadowfalloff"), hLod2Params = joaat("treelod2params"), hLod2Normal = joaat("treelod2normal"),
                       hWetness = joaat("wetnessmultiplier"), hDetail = joaat("detailsampler"), hDetailSettings = joaat("detailsettings");
        mats.resize(materials.size());
        auto texOf = [](uint32_t t) { return (t == fmt::kTexNull || t == fmt::kTexUnresolved) ? kNoTex : t; };
        for (size_t m = 0; m < materials.size(); m++) {
            const auto& ma = materials[m];
            MatInfo& mi = mats[m];
            std::string shader = cache.drawables.str(ma.shaderName);
            uint32_t layer0 = kNoTex;
            bool hasInt = false, hasMask = false;
            for (uint32_t p = ma.paramStart; p < ma.paramStart + ma.paramCount; p++) {
                const auto& pa = params[p];
                if (pa.type == fmt::ParamTexture) {
                    uint32_t t = texOf(pa.texture);
                    if (pa.hash == hDiffuse) mi.diffuse = t;
                    else if (pa.hash == hLayer0) layer0 = t;
                    else if (pa.hash == hBump) mi.bump = t;
                    else if (pa.hash == hSpec) mi.spec = t;
                    else if (pa.hash == hPalette) mi.palette = t;
                    else if (pa.hash == hDetail) mi.detail = t;
                    continue;
                }
                const float* v = values[pa.valueStart].data();
                if (pa.hash == hSpecInt) mi.specParams[0] = v[0], hasInt = true;
                else if (pa.hash == hFalloff) mi.specParams[1] = v[0];
                else if (pa.hash == hFresnel) mi.specParams[2] = v[0];
                else if (pa.hash == hBumpiness) mi.specParams[3] = v[0];
                else if (pa.hash == hMask) std::copy(v, v + 3, mi.specMask), hasMask = true;
                else if (pa.hash == hEmissive) mi.specMask[3] = v[0];
                else if (pa.hash == hSelfShadow) mi.tree[0] = v[0];
                else if (pa.hash == hTreeNormals) mi.tree[1] = v[0];
                else if (pa.hash == hAlphaScale) mi.tree[2] = v[0];
                else if (pa.hash == hAlphaTest) mi.tree[3] = v[0];
                else if (pa.hash == hShadowFalloff) mi.shadowFalloff = v[0];
                else if (pa.hash == hLod2Params) std::copy(v, v + 4, mi.billboard);
                else if (pa.hash == hLod2Normal) std::copy(v, v + 4, mi.billboardNormal);
                else if (pa.hash == hWetness) mi.wetness = v[0];
                else if (pa.hash == hDetailSettings) std::copy(v, v + 4, mi.detailSettings);
            }
            if (mi.diffuse == kNoTex) mi.diffuse = layer0;
            if (shader.starts_with("terrain_cb_w_4lyr")) classifyTerrain(ma, shader, mi);
            if (shader.starts_with("grass_fur")) classifyFur(ma, shader, mi);
            // terrain_cb_* and normal_diffspec* carry only part of the set; their own pixel programs are not ported yet
            if (hasInt) mi.flags |= DF::SpecParams;
            // ped and vehicle effects have no specMapIntMask; intensity from the spec map's red channel (inferred, their
            // pixel programs are not ported)
            if (mi.spec != kNoTex && !hasMask && (shader.starts_with("ped") || shader.starts_with("vehicle")))
                mi.specMask[0] = 1, hasMask = true;
            if (mi.spec != kNoTex && !hasMask) fatal("material of " + shader + " has a spec map without specMapIntMask");
            if (mi.palette != kNoTex) mi.flags |= shader.starts_with("trees") ? DF::Tint1 : DF::Tint0;
            if (shader == "cpv_only") mi.flags |= DF::Cpv;
            if (shader == "trees_lod2") mi.flags |= DF::Billboard;
            else if (shader.starts_with("trees")) mi.flags |= shader.starts_with("trees_lod") ? DF::Tree | DF::TreeLod : DF::Tree;
            if (shader.starts_with("emissive") || shader.find("_emissive") != std::string::npos) mi.flags |= DF::Emissive;
            if (shader.find("emissivenight") != std::string::npos) mi.flags |= DF::EmissiveNight;
            if (shader == "decal_emissive_only" || shader == "decal_emissivenight_only") mi.flags |= DF::EmissiveDecal;
            if (shader.find("_detail") != std::string::npos) {
                if (mi.detail == kNoTex) fatal("material of " + shader + " has no detail map");
                mi.flags |= shader.starts_with("normal_diffspec") ? DF::Detail | DF::DetailDiffuseMask : DF::Detail;
            }
            switch (ma.renderBucket) {
                case 0: mi.cls = MatClass::Opaque; break;
                case 3: mi.cls = MatClass::Opaque; mi.flags |= shader.starts_with("trees") ? 0 : DF::AlphaTest; break;
                case 2: mi.cls = MatClass::Decal; mi.flags |= DF::Decal; break;
                case 6: mi.cls = MatClass::Skip; break;
                default: mi.cls = MatClass::Alpha; mi.flags |= DF::Decal; break;
            }
            if (skip.count(shader)) mi.cls = MatClass::Skip;
            if (shader == "trees_shadow_proxy") mi.cls = MatClass::ShadowProxy;
            // grass_fur has no shadow technique
            mi.castsShadow = (mi.cls == MatClass::Opaque || mi.cls == MatClass::ShadowProxy) && !(mi.flags & DF::Fur);
        }
    }

    // grass_fur, grass_fur_mask: the textures and grass_fur_locals of PS_FurDeferredTextured (gbuffer.frag fur). The
    // four layer masks are parameters 0x65E15377, 0xAEA56292, 0x958EB755, 0x533D9FB8 (fur_grass_rgba4_0..3 in every
    // material; their names are not in the hash list).
    void classifyFur(const fmt::Material& ma, const std::string& shader, MatInfo& mi) {
        FurData f{};
        f.furMask = f.diffuseHf = kNoTex;
        bool masked = shader == "grass_fur_mask";
        std::unordered_map<uint32_t, uint32_t*> texSlot = {{0x65E15377u, &f.mask[0]}, {0xAEA56292u, &f.mask[1]}, {0x958EB755u, &f.mask[2]},
                                                           {0x533D9FB8u, &f.mask[3]}};
        if (masked) texSlot[joaat("furmasksampler")] = &f.furMask, texSlot[joaat("diffusehfsampler")] = &f.diffuseHf;
        std::unordered_map<uint32_t, float*> vecSlot = {{joaat("furlayerparams"), f.layerParams},    {joaat("furuvscales"), f.uvScales},
                                                        {joaat("furalphadistance"), f.alphaDistance}, {joaat("furalphaclip03"), f.alphaClip[0]},
                                                        {joaat("furalphaclip47"), f.alphaClip[1]},    {joaat("furshadow03"), f.shadow[0]},
                                                        {joaat("furshadow47"), f.shadow[1]}};
        size_t texFound = 0, vecFound = 0;
        for (uint32_t p = ma.paramStart; p < ma.paramStart + ma.paramCount; p++) {
            const auto& pa = params[p];
            if (pa.type == fmt::ParamTexture) {
                auto it = texSlot.find(pa.hash);
                if (it == texSlot.end()) continue;
                if (pa.texture == fmt::kTexNull || pa.texture == fmt::kTexUnresolved) fatal("material of " + shader + " has an unresolved fur texture");
                *it->second = pa.texture, texFound++;
            } else if (auto it = vecSlot.find(pa.hash); it != vecSlot.end()) {
                std::copy_n(values[pa.valueStart].data(), 4, it->second), vecFound++;
            }
        }
        if (texFound != texSlot.size() || vecFound != vecSlot.size() || mi.diffuse == kNoTex || mi.bump == kNoTex || mi.spec == kNoTex)
            fatal("material of " + shader + " lacks a grass_fur parameter");
        mi.flags |= DF::Fur | (masked ? DF::FurMask : 0);
        mi.local = static_cast<uint32_t>(furMats.size());
        furMats.push_back(f);
    }

    // terrain_cb_w_4lyr*: the textures and terrain_cb_common_locals of the effect's pixel program (gbuffer.frag terrain).
    // A material missing a texture its program samples (10 in the import, unresolved dictionaries) stays untextured.
    void classifyTerrain(const fmt::Material& ma, const std::string& shader, MatInfo& mi) {
        TerrainData t{};
        for (int i = 0; i < 4; i++) t.diffuse[i] = t.bump[i] = t.height[i] = kNoTex;
        t.lookup = kNoTex;
        bool lod = shader.ends_with("_lod");
        t.mode = (lod ? 0 : TM::Bump) | (shader.ends_with("_spm") ? TM::SpecMap : 0) | (shader.find("_2tex_blend") != std::string::npos ? TM::LookupBlend : 0) |
                 (shader.find("_2tex") != std::string::npos && shader.find("_2tex_blend") == std::string::npos ? TM::Uv1 : 0) |
                 (shader.find("_cm") != std::string::npos ? TM::Lookup : 0) | (shader.find("_pxm") != std::string::npos ? TM::Parallax : 0);
        std::unordered_map<uint32_t, uint32_t*> texSlot = {{joaat("lookupsampler"), &t.lookup}};
        for (int i = 0; i < 4; i++) {
            std::string n = std::to_string(i);
            texSlot[joaat(("texturesampler_layer" + n).c_str())] = &t.diffuse[i];
            texSlot[joaat(("bumpsampler_layer" + n).c_str())] = &t.bump[i];
            texSlot[joaat(("heightmapsamplerlayer" + n).c_str())] = &t.height[i];
        }
        const char* floatNames[8] = {"specularintensitymult", "specularfalloffmult", "bumpiness", "bumpselfshadowamount",
                                     "specularintensitymultspecmap", "specularfalloffmultspecmap", "specintensityadjust", "specfalloffadjust"};
        bool needed[8] = {true, true, !lod, true, false, false, false, false};
        if (t.mode & TM::SpecMap) needed[0] = needed[1] = false, std::fill_n(needed + 4, 4, true);
        float* floats[8] = {&t.params[0], &t.params[1], &t.params[2], &t.params[3], &t.specMap[0], &t.specMap[1], &t.specMap[2], &t.specMap[3]};
        bool found[8] = {}, wet = false;
        for (uint32_t p = ma.paramStart; p < ma.paramStart + ma.paramCount; p++) {
            const auto& pa = params[p];
            if (pa.type == fmt::ParamTexture) {
                if (auto it = texSlot.find(pa.hash); it != texSlot.end() && pa.texture != fmt::kTexNull && pa.texture != fmt::kTexUnresolved) *it->second = pa.texture;
                continue;
            }
            for (int i = 0; i < 8; i++)
                if (pa.hash == joaat(floatNames[i])) *floats[i] = values[pa.valueStart][0], found[i] = true;
            if (pa.hash == joaat("materialwetnessmultiplier")) std::copy_n(values[pa.valueStart].data(), 4, t.wetness), wet = true;
        }
        for (int i = 0; i < 8; i++)
            if (needed[i] && !found[i]) fatal("material of " + shader + " has no " + floatNames[i]);
        if (!wet) fatal("material of " + shader + " has no materialWetnessMultiplier");
        for (int i = 0; i < 4; i++)
            if (t.diffuse[i] == kNoTex || ((t.mode & TM::Bump) && t.bump[i] == kNoTex) || ((t.mode & TM::SpecMap) && t.height[i] == kNoTex)) return;
        if ((t.mode & (TM::Lookup | TM::LookupBlend)) && t.lookup == kNoTex) return;
        mi.flags |= DF::Terrain;
        mi.local = static_cast<uint32_t>(terrainMats.size());
        terrainMats.push_back(t);
    }

    void createLayouts() {
        VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        sci.magFilter = sci.minFilter = VK_FILTER_LINEAR;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        sci.anisotropyEnable = VK_TRUE;
        sci.maxAnisotropy = 16;
        sci.maxLod = VK_LOD_CLAMP_NONE;
        VK(vkCreateSampler(ctx.dev, &sci, nullptr, &sampler));
        VkSamplerCreateInfo ssi{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        ssi.magFilter = ssi.minFilter = VK_FILTER_LINEAR;
        ssi.addressModeU = ssi.addressModeV = ssi.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        ssi.compareEnable = VK_TRUE;
        ssi.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;  // lit when the receiver is not farther from the sun than the map
        VK(vkCreateSampler(ctx.dev, &ssi, nullptr, &shadowSampler));
        VkSamplerCreateInfo csi{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        csi.magFilter = csi.minFilter = VK_FILTER_LINEAR;
        csi.addressModeU = csi.addressModeV = csi.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        VK(vkCreateSampler(ctx.dev, &csi, nullptr, &clampSampler));
        csi.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
        csi.maxLod = VK_LOD_CLAMP_NONE;
        VK(vkCreateSampler(ctx.dev, &csi, nullptr, &trilinearClampSampler));  // sdiTrilinearClamp
        csi.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
        VK(vkCreateSampler(ctx.dev, &csi, nullptr, &trilinearWrapClampSampler));  // sdiTrilinearWrapClamp

        const VkShaderStageFlags all = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutBinding fb[18] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, all, nullptr},
                                              {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},
                                              {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},
                                              {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},
                                              {4, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},
                                              {5, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // scene lights
                                              {6, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // LOD light sprites
                                              {7, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // sky dome
                                              {8, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},         // bilinear clamp
                                              {9, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // cloud hat meshes
                                              {10, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // cloud hat draws
                                              {11, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // coronas
                                              {12, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // terrain materials
                                              {13, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},         // trilinear clamp
                                              {14, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},  // fur materials
                                              {15, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},         // trilinear wrap u, clamp v
                                              {16, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},   // grass_fur_mask uv2
                                              {17, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr}};  // reflection cube lights
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 18;
        lci.pBindings = fb;
        VK(vkCreateDescriptorSetLayout(ctx.dev, &lci, nullptr, &frameLayout));
        // G-buffer 0-3, depth, HDR, shadow atlas, perlin map, bloom chain; SSDO linear depth, packed result and AO
        // sampled (9-11) and as storage images (12-14); the two SSDO histories sampled (15) and as storage (16); the
        // TAA accumulator (17, storage); the fog rays (18); the reflection cube (19) and paraboloid map (20); the reflection
        // G-buffer of a cube face (21, 22) and its depth (23)
        VkDescriptorSetLayoutBinding tb[24];
        for (uint32_t i = 0; i < 24; i++)
            tb[i] = {i, (i >= 12 && i <= 14) || i == 16 || i == 17 ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                     i == 8 ? kBloomTargets : i == 15 || i == 16 ? 2u : 1u, all, nullptr};
        // the bloom chain is indexed by a push constant; partially bound so only the image a pass reads must be in
        // the shader-read layout
        VkDescriptorBindingFlags tflags[24] = {};
        tflags[8] = VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT;
        VkDescriptorSetLayoutBindingFlagsCreateInfo tfi{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO};
        tfi.bindingCount = 24;
        tfi.pBindingFlags = tflags;
        lci.pNext = &tfi;
        lci.bindingCount = 24;
        lci.pBindings = tb;
        VK(vkCreateDescriptorSetLayout(ctx.dev, &lci, nullptr, &targetLayout));
        lci.pNext = nullptr;

        VkDescriptorPoolSize sizes[5] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, kFramesInFlight},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 12 * kFramesInFlight},
                                         {VK_DESCRIPTOR_TYPE_SAMPLER, 5 * kFramesInFlight},
                                         {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 19 + kBloomTargets},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 6}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = kFramesInFlight + 1;
        dpi.poolSizeCount = 5;
        dpi.pPoolSizes = sizes;
        VK(vkCreateDescriptorPool(ctx.dev, &dpi, nullptr, &descPool));
        VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dai.descriptorPool = descPool;
        dai.descriptorSetCount = 1;
        dai.pSetLayouts = &targetLayout;
        VK(vkAllocateDescriptorSets(ctx.dev, &dai, &targetSet));
        dai.pSetLayouts = &frameLayout;
        VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        cai.commandPool = ctx.pool;
        cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cai.commandBufferCount = 1;
        VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        for (FrameSlot& slot : slots) {
            VK(vkAllocateDescriptorSets(ctx.dev, &dai, &slot.frameSet));
            VK(vkAllocateCommandBuffers(ctx.dev, &cai, &slot.cb));
            VK(vkCreateFence(ctx.dev, &fci, nullptr, &slot.done));
        }

        VkDescriptorBufferInfo gi{globalsBuf.buf, 0, VK_WHOLE_SIZE}, ei{exposureBuf.buf, 0, VK_WHOLE_SIZE}, ki{skyBuf.buf, 0, VK_WHOLE_SIZE},
            hi{hatMeshBuf.buf, 0, VK_WHOLE_SIZE}, ui{uv2Buf.buf, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo si{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}, ssi2{shadowSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED},
            csi2{clampSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED}, tsi{trilinearClampSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED},
            twi{trilinearWrapClampSampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        for (FrameSlot& slot : slots) {
            VkWriteDescriptorSet w[10]{{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                                       {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                                       {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                                       {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
            w[0].dstSet = slot.frameSet, w[0].dstBinding = 0, w[0].descriptorCount = 1, w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pBufferInfo = &gi;
            w[1].dstSet = slot.frameSet, w[1].dstBinding = 2, w[1].descriptorCount = 1, w[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[1].pImageInfo = &si;
            w[2].dstSet = slot.frameSet, w[2].dstBinding = 3, w[2].descriptorCount = 1, w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[2].pBufferInfo = &ei;
            w[3].dstSet = slot.frameSet, w[3].dstBinding = 4, w[3].descriptorCount = 1, w[3].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[3].pImageInfo = &ssi2;
            w[4].dstSet = slot.frameSet, w[4].dstBinding = 7, w[4].descriptorCount = 1, w[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[4].pBufferInfo = &ki;
            w[5].dstSet = slot.frameSet, w[5].dstBinding = 8, w[5].descriptorCount = 1, w[5].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[5].pImageInfo = &csi2;
            w[6].dstSet = slot.frameSet, w[6].dstBinding = 9, w[6].descriptorCount = 1, w[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[6].pBufferInfo = &hi;
            w[7].dstSet = slot.frameSet, w[7].dstBinding = 13, w[7].descriptorCount = 1, w[7].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[7].pImageInfo = &tsi;
            w[8].dstSet = slot.frameSet, w[8].dstBinding = 15, w[8].descriptorCount = 1, w[8].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[8].pImageInfo = &twi;
            w[9].dstSet = slot.frameSet, w[9].dstBinding = 16, w[9].descriptorCount = 1, w[9].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[9].pBufferInfo = &ui;
            vkUpdateDescriptorSets(ctx.dev, 10, w, 0, nullptr);
        }

        VkDescriptorSetLayout all3[3] = {frameLayout, streamer.textureSetLayout(), targetLayout};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3;
        pli.pSetLayouts = all3;
        VkPushConstantRange pcr[2] = {{kVertexCompute, 0, 8}, {VK_SHADER_STAGE_FRAGMENT_BIT, 16, sizeof(BloomPush)}};
        pli.pushConstantRangeCount = 2;
        pli.pPushConstantRanges = pcr;
        VK(vkCreatePipelineLayout(ctx.dev, &pli, nullptr, &layout));
    }

    struct PipeDesc {
        const uint32_t *vs, *fs;
        size_t vsBytes, fsBytes;
        bool vertexInput, depthTest, depthWrite, depthBias;
        std::vector<VkFormat> colors;
        std::vector<VkPipelineColorBlendAttachmentState> blend;
        bool shadowDepth = false;  // standard depth (0 at the sun end), slope-scaled bias
        bool cullBack = false;
        bool mirrored = false;  // reflection cube faces: clip space is mirrored, front faces wind clockwise
        bool billboard = false;  // col1 and tan read as one float each (trees_lod2 vertices, cache_format.h)
        const VkSpecializationInfo *vsSpec = nullptr, *fsSpec = nullptr;
    };

    VkPipeline graphics(const PipeDesc& d) {
        VkShaderModule vs = ctx.shader(d.vs, d.vsBytes), fs = ctx.shader(d.fs, d.fsBytes);
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main", st[1].pSpecializationInfo = d.fsSpec;
        st[0].pSpecializationInfo = d.vsSpec;
        VkVertexInputBindingDescription vb{0, sizeof(fmt::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription va[7] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fmt::Vertex, pos)},
                                                   {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(fmt::Vertex, nrm)},
                                                   {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv0)},
                                                   {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv1)},
                                                   {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col0)},
                                                   {5, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col1)},
                                                   {6, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(fmt::Vertex, tan)}};
        if (d.billboard) va[5].format = va[6].format = VK_FORMAT_R32_SFLOAT;
        VkPipelineVertexInputStateCreateInfo vi{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
        if (d.vertexInput) {
            vi.vertexBindingDescriptionCount = 1;
            vi.pVertexBindingDescriptions = &vb;
            vi.vertexAttributeDescriptionCount = 7;
            vi.pVertexAttributeDescriptions = va;
        }
        VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
        ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
        VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
        vp.viewportCount = vp.scissorCount = 1;
        VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = d.cullBack ? VK_CULL_MODE_BACK_BIT : VK_CULL_MODE_NONE;
        rs.frontFace = d.mirrored ? VK_FRONT_FACE_CLOCKWISE : VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;
        if (d.depthBias) {
            rs.depthBiasEnable = VK_TRUE;
            rs.depthBiasConstantFactor = d.shadowDepth ? 1000.0f : 2.0f;
            rs.depthBiasSlopeFactor = d.shadowDepth ? 2.0f : 1.0f;
        }
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = d.depthTest;
        ds.depthWriteEnable = d.depthWrite;
        ds.depthCompareOp = d.shadowDepth ? VK_COMPARE_OP_LESS_OR_EQUAL : VK_COMPARE_OP_GREATER_OR_EQUAL;  // scene: reversed Z
        VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
        cb.attachmentCount = static_cast<uint32_t>(d.blend.size());
        cb.pAttachments = d.blend.data();
        VkDynamicState dyn[2] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
        VkPipelineDynamicStateCreateInfo dy{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
        dy.dynamicStateCount = 2;
        dy.pDynamicStates = dyn;
        VkPipelineRenderingCreateInfo pr{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
        pr.colorAttachmentCount = static_cast<uint32_t>(d.colors.size());
        pr.pColorAttachmentFormats = d.colors.data();
        pr.depthAttachmentFormat = d.depthTest ? kDepth : VK_FORMAT_UNDEFINED;
        VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
        gp.pNext = &pr;
        gp.stageCount = 2;
        gp.pStages = st;
        gp.pVertexInputState = &vi;
        gp.pInputAssemblyState = &ia;
        gp.pViewportState = &vp;
        gp.pRasterizationState = &rs;
        gp.pMultisampleState = &ms;
        gp.pDepthStencilState = &ds;
        gp.pColorBlendState = &cb;
        gp.pDynamicState = &dy;
        gp.layout = layout;
        VkPipeline p;
        VK(vkCreateGraphicsPipelines(ctx.dev, VK_NULL_HANDLE, 1, &gp, nullptr, &p));
        vkDestroyShaderModule(ctx.dev, vs, nullptr);
        vkDestroyShaderModule(ctx.dev, fs, nullptr);
        return p;
    }

    void createPipelines() {
        VkPipelineColorBlendAttachmentState opaque{};
        opaque.colorWriteMask = 0xF;
        // decals blend albedo, normal and specular over the G-buffer by their alpha and keep the destination alpha
        // (GB2.a is the shadow channel); they do not write ambient/emissive
        VkPipelineColorBlendAttachmentState over{};
        over.blendEnable = VK_TRUE;
        over.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        over.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        over.colorBlendOp = VK_BLEND_OP_ADD;
        over.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        over.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        over.alphaBlendOp = VK_BLEND_OP_ADD;
        over.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        VkPipelineColorBlendAttachmentState none{};
        // decal_emissive_only / decal_emissivenight_only blend state 0 (fxdb effect record): albedo rgb and GBuffer3 b
        // (emissive) by source alpha, normal and specular untouched
        VkPipelineColorBlendAttachmentState overEmissive = over;
        overEmissive.colorWriteMask = VK_COLOR_COMPONENT_B_BIT;
        std::vector<VkFormat> gb(kGbufFormats, kGbufFormats + 4);
        // Rasterizer states of the fxdb effect records: none for the map effects (the default culls back faces), cull
        // none among the trees effects' records; trees are drawn two-sided (which record their deferred passes select
        // is not decoded)
        PipeDesc gd{kGbufferVert, kGbufferFrag, sizeof(kGbufferVert), sizeof(kGbufferFrag), true, true, true, false, gb, {opaque, opaque, opaque, opaque}};
        pGbufferTwoSided = graphics(gd);
        PipeDesc bd = gd;
        bd.vs = kBillboardVert, bd.vsBytes = sizeof(kBillboardVert), bd.billboard = true;
        pBillboard = graphics(bd);
        gd.cullBack = true;
        pGbuffer = graphics(gd);
        PipeDesc dd{kGbufferVert, kGbufferFrag, sizeof(kGbufferVert), sizeof(kGbufferFrag), true, true, false, true, gb, {over, over, over, none}};
        dd.cullBack = true;
        pDecal = graphics(dd);
        dd.blend = {over, none, none, overEmissive};
        pDecalEmissive = graphics(dd);
        pLighting = graphics({kFullscreenVert, kLightingFrag, sizeof(kFullscreenVert), sizeof(kLightingFrag), false, false, false, false, {kHdr}, {opaque}});
        pSky = graphics({kSkyVert, kSkyFrag, sizeof(kSkyVert), sizeof(kSkyFrag), false, false, false, false, {kHdr}, {opaque}});
        const VkBool32 cubeSky = VK_TRUE;
        const VkSpecializationMapEntry cubeEntry{0, 0, sizeof(cubeSky)};
        const VkSpecializationInfo cubeSpec{1, &cubeEntry, sizeof(cubeSky), &cubeSky};
        PipeDesc cd{kSkyVert, kSkyFrag, sizeof(kSkyVert), sizeof(kSkyFrag), false, false, false, false, {kHdr}, {opaque}};
        cd.fsSpec = &cubeSpec;
        pSkyCube = graphics(cd);
        pReflectionParab = graphics({kFullscreenVert, kReflectionParabFrag, sizeof(kFullscreenVert), sizeof(kReflectionParabFrag), false, false, false,
                                     false, {kHdr}, {opaque}});
        pReflectionBlur = graphics({kFullscreenVert, kReflectionBlurFrag, sizeof(kFullscreenVert), sizeof(kReflectionBlurFrag), false, false, false,
                                    false, {kHdr}, {opaque}});
        PipeDesc rgd{kGbufferVert, kReflectionGbufferFrag, sizeof(kGbufferVert), sizeof(kReflectionGbufferFrag), true, true, true, false,
                     {kReflGbuf, kReflGbuf}, {opaque, opaque}};
        rgd.mirrored = true;
        pReflectionGbufferTwoSided = graphics(rgd);
        rgd.cullBack = true;
        pReflectionGbuffer = graphics(rgd);
        pReflectionLight = graphics({kFullscreenVert, kReflectionLightFrag, sizeof(kFullscreenVert), sizeof(kReflectionLightFrag), false, false, false,
                                     false, {kHdr}, {opaque}});
        // sky + 0x65c: colour src x dest alpha + dst, alpha src
        VkPipelineColorBlendAttachmentState disc{};
        disc.blendEnable = VK_TRUE;
        disc.srcColorBlendFactor = VK_BLEND_FACTOR_DST_ALPHA;
        disc.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        disc.colorBlendOp = VK_BLEND_OP_ADD;
        disc.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        disc.dstAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        disc.alphaBlendOp = VK_BLEND_OP_ADD;
        disc.colorWriteMask = 0xF;
        pSkyDisc = graphics({kSkyDiscVert, kSkyDiscFrag, sizeof(kSkyDiscVert), sizeof(kSkyDiscFrag), false, false, false, false, {kHdr}, {disc}});
        pPerlin = graphics({kFullscreenVert, kPerlinFrag, sizeof(kFullscreenVert), sizeof(kPerlinFrag), false, false, false, false,
                            {VK_FORMAT_R8G8B8A8_UNORM}, {opaque}});
        VkPipelineColorBlendAttachmentState fog = over;
        fog.colorWriteMask = 0xF;
        fog.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        pFog = graphics({kFullscreenVert, kFogFrag, sizeof(kFullscreenVert), sizeof(kFogFrag), false, false, false, false, {kHdr}, {fog}});
        pFogRays = graphics({kFullscreenVert, kFogRaysFrag, sizeof(kFullscreenVert), sizeof(kFogRaysFrag), false, false, false, false, {kFogRays}, {opaque}});
        VkPipelineColorBlendAttachmentState add{};
        add.blendEnable = VK_TRUE;
        add.srcColorBlendFactor = add.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        add.colorBlendOp = VK_BLEND_OP_ADD;
        add.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        add.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        add.alphaBlendOp = VK_BLEND_OP_ADD;
        add.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
        pLight = graphics({kLightVert, kLightFrag, sizeof(kLightVert), sizeof(kLightFrag), false, false, false, false, {kHdr}, {add}});
        pDistantLights = graphics({kDistantLightsVert, kDistantLightsFrag, sizeof(kDistantLightsVert), sizeof(kDistantLightsFrag), false, false,
                                   false, false, {kHdr}, {add}});
        // fn_b22640: additive (ONE, ONE), no depth test (occlusion is sampled in the vertex program), no culling
        PipeDesc crd{kCoronaVert, kCoronaFrag, sizeof(kCoronaVert), sizeof(kCoronaFrag), false, false, false, false, {kHdr}, {add}};
        pCorona = graphics(crd);
        crd.vsSpec = &cubeSpec;
        pReflectionCorona = graphics(crd);
        // the clouds techniques' blend state is not decoded; alpha over, as the pixel programs output unpremultiplied colour
        pHat = graphics({kCloudhatVert, kCloudhatFrag, sizeof(kCloudhatVert), sizeof(kCloudhatFrag), false, false, false, false, {kHdr}, {over}});
        pTonemap = graphics({kFullscreenVert, kTonemapFrag, sizeof(kFullscreenVert), sizeof(kTonemapFrag), false, false, false, false, {kLdr}, {opaque}});
        // blending off for every bloom pass, PS_BloomComposite included (fn_2c3870 binds 0x2884dbe; postfx pass blend 0)
        pBloom = graphics({kFullscreenVert, kBloomFrag, sizeof(kFullscreenVert), sizeof(kBloomFrag), false, false, false, false, {kHdr}, {opaque}});
        // the ghosts and the streak composites add into their targets (fn_2972b0 binds the lens blend state for the
        // ghost and its streak chain; inferred additive: seven ghosts share the lens target)
        pLensAdd = graphics({kFullscreenVert, kBloomFrag, sizeof(kFullscreenVert), sizeof(kBloomFrag), false, false, false, false, {kHdr}, {add}});

        auto compute = [&](const uint32_t* code, size_t bytes) {
            VkShaderModule cs = ctx.shader(code, bytes);
            VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
            cpi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
            cpi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
            cpi.stage.module = cs;
            cpi.stage.pName = "main";
            cpi.layout = layout;
            VkPipeline p;
            VK(vkCreateComputePipelines(ctx.dev, VK_NULL_HANDLE, 1, &cpi, nullptr, &p));
            vkDestroyShaderModule(ctx.dev, cs, nullptr);
            return p;
        };
        pExposure = compute(kExposureComp, sizeof(kExposureComp));
        pSsdoDownscale = compute(kSsdoDownscaleComp, sizeof(kSsdoDownscaleComp));
        pSsdo = compute(kSsdoComp, sizeof(kSsdoComp));
        pSsdoUpscale = compute(kSsdoUpscaleComp, sizeof(kSsdoUpscaleComp));
        pTaa = compute(kTaaComp, sizeof(kTaaComp));
        pTaaResolve = graphics({kFullscreenVert, kTaaResolveFrag, sizeof(kFullscreenVert), sizeof(kTaaResolveFrag), false, false, false, false, {kHdr}, {opaque}});

        PipeDesc sd{kShadowVert, kShadowFrag, sizeof(kShadowVert), sizeof(kShadowFrag), true, true, true, true, {}, {}};
        sd.shadowDepth = true;
        pShadow = graphics(sd);
        sd.vs = kBillboardShadowVert, sd.vsBytes = sizeof(kBillboardShadowVert), sd.billboard = true;
        pBillboardShadow = graphics(sd);
        // the resolve multiplies into GB2.a, which holds the material's self-shadowing (1, trees SelfShadowing); inferred
        VkPipelineColorBlendAttachmentState alphaOnly{};
        alphaOnly.blendEnable = VK_TRUE;
        alphaOnly.srcColorBlendFactor = VK_BLEND_FACTOR_ZERO;
        alphaOnly.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        alphaOnly.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        alphaOnly.dstAlphaBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        alphaOnly.colorWriteMask = VK_COLOR_COMPONENT_A_BIT;
        pShadowResolve = graphics({kFullscreenVert, kShadowResolveFrag, sizeof(kFullscreenVert), sizeof(kShadowResolveFrag), false, false, false, false,
                                   {kGbufFormats[2]}, {alphaOnly}});
    }

    Globals globals(const Camera& cam, const LightingConstants& L, uint32_t W, uint32_t H) {
        Globals g{};
        // Right-handed view with the supplied camera up, reversed-Z infinite perspective, Vulkan clip space (y down).
        auto norm = [](Vec3 v) {
            float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return Vec3{v.x / l, v.y / l, v.z / l};
        };
        auto cross = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
        Vec3 f = norm({cam.target.x - cam.eye.x, cam.target.y - cam.eye.y, cam.target.z - cam.eye.z});
        Vec3 r = norm(cross(f, cam.up));
        Vec3 u = cross(r, f);
        float tv = std::tan(cam.vfovDeg * 0.5f * 3.14159265f / 180.0f), aspect = static_cast<float>(cam.width) / cam.height, th = tv * aspect;
        auto dotE = [&](Vec3 a) { return -(a.x * cam.eye.x + a.y * cam.eye.y + a.z * cam.eye.z); };
        float rows[4][4] = {{r.x / th, r.y / th, r.z / th, dotE(r) / th}, {-u.x / tv, -u.y / tv, -u.z / tv, -dotE(u) / tv}, {0, 0, 0, kNear}, {f.x, f.y, f.z, dotE(f)}};
        for (int i = 0; i < 4; i++)
            for (int j = 0; j < 4; j++) g.viewProj[j * 4 + i] = rows[i][j];  // column-major for GLSL
        auto set4 = [](float* d, Vec3 v, float s, float w) { d[0] = v.x * s, d[1] = v.y * s, d[2] = v.z * s, d[3] = w; };
        set4(g.camPos, cam.eye, 1.0f, 1.0f);
        set4(g.camRight, r, th, 0.0f);
        set4(g.camUp, u, tv, 0.0f);
        set4(g.camForward, f, 1.0f, 0.0f);
        g.screenSize[0] = static_cast<float>(W), g.screenSize[1] = static_cast<float>(H), g.screenSize[2] = 1.0f / W, g.screenSize[3] = 1.0f / H;
        g.projParams[0] = kNear;

        g.globalScalars = L.globalScalars, g.globalScalars2 = L.globalScalars2, g.globalScalars3 = L.globalScalars3;
        g.gDirectionalLight = L.gDirectionalLight, g.gDirectionalColour = L.gDirectionalColour;
        g.gLightNaturalAmbient0 = L.gLightNaturalAmbient0, g.gLightNaturalAmbient1 = L.gLightNaturalAmbient1;
        g.gLightArtificialIntAmbient0 = L.gLightArtificialIntAmbient0, g.gLightArtificialIntAmbient1 = L.gLightArtificialIntAmbient1;
        g.gLightArtificialExtAmbient0 = L.gLightArtificialExtAmbient0, g.gLightArtificialExtAmbient1 = L.gLightArtificialExtAmbient1;
        g.gDirectionalAmbientColour = L.gDirectionalAmbientColour;
        g.globalFogParams = L.globalFogParams;
        g.globalFogColor = L.globalFogColor, g.globalFogColorE = L.globalFogColorE, g.globalFogColorN = L.globalFogColorN, g.globalFogColorMoon = L.globalFogColorMoon;
        g.gDynamicBakesAndWetness = L.gDynamicBakesAndWetness;
        g.deferredLightParams1 = {L.gDirectionalLight[0], L.gDirectionalLight[1], L.gDirectionalLight[2], 0.0f};
        g.deferredLightParams3 = L.gDirectionalColour;
        g.TonemapParams = L.TonemapParams, g.BrightTonemapParams0 = L.BrightTonemapParams0, g.BrightTonemapParams1 = L.BrightTonemapParams1;
        g.DarkTonemapParams0 = L.DarkTonemapParams0, g.DarkTonemapParams1 = L.DarkTonemapParams1;
        g.VignettingParams = L.VignettingParams, g.VignettingColor = L.VignettingColor;
        g.ColorCorrectHighLum = L.ColorCorrectHighLum, g.ColorShiftLowLum = L.ColorShiftLowLum, g.DesaturateGamma = L.DesaturateGamma;
        g.BloomParams = L.BloomParams, g.DistortionParams = L.DistortionParams;
        g.LensArtefactsParams0 = L.LensArtefactsParams0, g.LensArtefactsParams2 = L.LensArtefactsParams2;
        g.globalFogRayParam = L.globalFogRayParam, g.globalFogRayFadeParam = L.globalFogRayFadeParam;
        g.ExposureParams0 = L.ExposureParams0, g.ExposureParams1 = L.ExposureParams1, g.ExposureParams2 = L.ExposureParams2, g.ExposureParams3 = L.ExposureParams3;
        g.azimuthEastColor = L.azimuthEastColor, g.azimuthWestColor = L.azimuthWestColor, g.azimuthTransitionColor = L.azimuthTransitionColor;
        g.zenithColor = L.zenithColor, g.zenithTransitionColor = L.zenithTransitionColor, g.zenithConstants = L.zenithConstants;
        g.sunColorHdr = L.sunColorHdr, g.sunConstants = L.sunConstants;
        // horizonLevel is the global at 0x1441526a4 (0 in the process dump; its writer is not located)
        g.skyParams = {L.hdrIntensity, 0.0f, 0.0f, 0.0f};
        g.skySunDir = {L.globalFogParams[3][0], L.globalFogParams[3][1], L.globalFogParams[3][2], 0.0f};
        return g;
    }

    // Cascade fit. The split distances are fn_42a270's: the CSM table +0xe20..+0xe60 times dir_shadow_distance_multiplier
    // (+0xee8), as distances along the frustum corner ray, turned into view depth with 1 / sqrt(1 + tanH^2 + tanV^2).
    // The live table (gta_postfx_peek, 4 cameras) is 0.93 log + 0.07 uniform splits from 0.5 to 256 m, 0.93 being the
    // setting Shadow_SplitZStart; its writer is not located. The distance fade is the uploaded gCSMShaderVars_shared
    // rows 0.w / 1.w: view depth F/2 to F, F the last split (0x42c137). Inferred: each cascade is the bounding sphere of
    // its frustum slice (the live cascades 1-3 are 3-6 % smaller; cascade 0 is a fixed 4.98 m box placed elsewhere), as an
    // orthographic box snapped to whole texels. Depth runs from casterExtent beyond the sphere towards the sun down to
    // the plane z = kGroundFloor across the whole box: the resolve picks a cascade by shadow-space x and y only (as
    // PS_ShadowRender_CSM does), so every receiver in a cascade's column must be inside its depth range.
    static Cascades fitCascades(Globals& g, const Vec4f& lightDir, float distanceMult) {
        constexpr float kCasterExtent = 600.0f, kGroundFloor = -100.0f;
        Cascades cs{};
        auto norm = [](Vec3 v) {
            float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return Vec3{v.x / l, v.y / l, v.z / l};
        };
        auto cross = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
        cs.lz = norm({-lightDir[0], -lightDir[1], -lightDir[2]});
        if (cs.lz.z <= 0) fatal("directional light from below the horizon");
        cs.lx = norm(cross(std::abs(cs.lz.z) > 0.99f ? Vec3{0, 1, 0} : Vec3{0, 0, 1}, cs.lz));
        cs.ly = cross(cs.lz, cs.lx);
        Vec3 e{g.camPos[0], g.camPos[1], g.camPos[2]}, f{g.camForward[0], g.camForward[1], g.camForward[2]};
        Vec3 r{g.camRight[0], g.camRight[1], g.camRight[2]}, u{g.camUp[0], g.camUp[1], g.camUp[2]};  // scaled by tan(fov/2)
        constexpr float kSplitNear = 0.5f, kSplitFar = 256.0f, kSplitLog = 0.93f;
        float cornerZ = 1.0f / std::sqrt(1.0f + g.camRight[0] * g.camRight[0] + g.camRight[1] * g.camRight[1] + g.camRight[2] * g.camRight[2] +
                                         g.camUp[0] * g.camUp[0] + g.camUp[1] * g.camUp[1] + g.camUp[2] * g.camUp[2]);
        float split[kCascades + 1];
        for (int i = 0; i <= kCascades; i++) {
            float t = static_cast<float>(i) / kCascades;
            float d = kSplitLog * kSplitNear * std::pow(kSplitFar / kSplitNear, t) + (1 - kSplitLog) * (kSplitNear + (kSplitFar - kSplitNear) * t);
            split[i] = d * distanceMult * cornerZ;
        }
        const float shadowFar = kSplitFar * distanceMult;
        auto dot = [](Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; };
        for (int i = 0; i < kCascades; i++) {
            Vec3 corners[8];
            int k = 0;
            for (float d : {split[i], split[i + 1]})
                for (float sx : {-1.0f, 1.0f})
                    for (float sy : {-1.0f, 1.0f})
                        corners[k++] = {e.x + d * (f.x + sx * r.x + sy * u.x), e.y + d * (f.y + sx * r.y + sy * u.y), e.z + d * (f.z + sx * r.z + sy * u.z)};
            Vec3 c{0, 0, 0};
            for (auto& p : corners) c = {c.x + p.x / 8, c.y + p.y / 8, c.z + p.z / 8};
            float rad = 0;
            for (auto& p : corners) rad = std::max(rad, std::sqrt((p.x - c.x) * (p.x - c.x) + (p.y - c.y) * (p.y - c.y) + (p.z - c.z) * (p.z - c.z)));
            float texel = 2 * rad / kShadowRes;
            cs.radius[i] = rad;
            cs.cx[i] = std::floor(dot(c, cs.lx) / texel) * texel;
            cs.cy[i] = std::floor(dot(c, cs.ly) / texel) * texel;
            float cz = dot(c, cs.lz);
            cs.zNear[i] = cz + rad + kCasterExtent;
            // a point (x, y, t) in light space lies on z = kGroundFloor at t = (kGroundFloor - x lx.z - y ly.z) / lz.z (lz.z > 0)
            cs.zFar[i] = cz - rad;
            for (float sx : {-rad, rad})
                for (float sy : {-rad, rad})
                    cs.zFar[i] = std::min(cs.zFar[i], (kGroundFloor - (cs.cx[i] + sx) * cs.lx.z - (cs.cy[i] + sy) * cs.ly.z) / cs.lz.z);
            // rows: x' = (p.lx - cx) / rad, y' = (p.ly - cy) / rad, z' = (zNear - p.lz) / (zNear - zFar)
            float depthRange = cs.zNear[i] - cs.zFar[i];
            float rows[4][4] = {{cs.lx.x / rad, cs.lx.y / rad, cs.lx.z / rad, -cs.cx[i] / rad},
                                {cs.ly.x / rad, cs.ly.y / rad, cs.ly.z / rad, -cs.cy[i] / rad},
                                {-cs.lz.x / depthRange, -cs.lz.y / depthRange, -cs.lz.z / depthRange, cs.zNear[i] / depthRange},
                                {0, 0, 0, 1}};
            for (int a = 0; a < 4; a++)
                for (int b = 0; b < 4; b++) g.shadowMat[i][b * 4 + a] = rows[a][b];
        }
        g.shadowParams[0] = 1.0f / kShadowRes;
        g.shadowParams[1] = 1.4f;
        g.shadowParams[2] = shadowFar * 0.5f;
        g.shadowParams[3] = shadowFar;
        return cs;
    }

    // Sphere against the four side planes of the view frustum (no far plane: the projection is infinite).
    static bool inFrustum(const Globals& g, Vec3 c, float radius) {
        float p[3] = {c.x - g.camPos[0], c.y - g.camPos[1], c.z - g.camPos[2]};
        auto dot = [&](const float* a) { return p[0] * a[0] + p[1] * a[1] + p[2] * a[2]; };
        float z = dot(g.camForward);
        if (z < -radius) return false;
        float th = std::sqrt(g.camRight[0] * g.camRight[0] + g.camRight[1] * g.camRight[1] + g.camRight[2] * g.camRight[2]);
        float tv = std::sqrt(g.camUp[0] * g.camUp[0] + g.camUp[1] * g.camUp[1] + g.camUp[2] * g.camUp[2]);
        float x = dot(g.camRight) / th, y = dot(g.camUp) / tv;
        return std::abs(x) <= z * th + radius * std::sqrt(1 + th * th) && std::abs(y) <= z * tv + radius * std::sqrt(1 + tv * tv);
    }

    // The same four side planes, unit normals pointing inside.
    static Frustum frustumPlanes(const Globals& g) {
        Frustum f;
        int k = 0;
        for (const float* axis : {g.camRight, g.camUp}) {
            float t = std::sqrt(axis[0] * axis[0] + axis[1] * axis[1] + axis[2] * axis[2]), s = 1.0f / std::sqrt(1 + t * t);
            for (float sign : {-1.0f, 1.0f}) {
                float n[3];
                for (int i = 0; i < 3; i++) n[i] = (t * g.camForward[i] + sign * axis[i] / t) * s;
                f.planes[k++] = {n[0], n[1], n[2], -(n[0] * g.camPos[0] + n[1] * g.camPos[1] + n[2] * g.camPos[2])};
            }
        }
        return f;
    }

    void layoutTo(VkCommandBuffer cb, Target& t, VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
                  VkAccessFlags2 dstAccess) {
        VkImageAspectFlags aspect = t.img.format == kDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        vk::transition(cb, t.img.img, aspect, t.layout, to, srcStage, srcAccess, dstStage, dstAccess);
        t.layout = to;
    }

    void prepareNative(const NativeCharacter& character,const Camera& cam,const LightingConstants& lighting,
                       const Conditions& conditions,std::span<const DeferredLight> lights,const ReflectionSize& reflection,FrameSlot& slot) {
        if(msm2Dir.empty()||!character.rig||!character.pose||!character.previous||!character.look||!character.suit)
            throw std::invalid_argument("native character requires install, rig, current/prior poses, suit look and simulation SuitPose");
        if(character.pose->model.size()!=character.rig->Joints()||character.previous->model.size()!=character.rig->Joints())
            throw std::invalid_argument("native character source pose/rig differs");
        if(!character.rig->AssetId())throw std::invalid_argument("native character source rig needs its installed asset id");
        if(character.suit->SourceAssetId()!=character.rig->AssetId())
            throw std::invalid_argument("native suit/source asset differs");
        std::string key;
        for(const auto& part:character.look->parts) {
            key+=part.type;key+='\0';key+=part.model;key+='\0';key+=std::to_string(part.skinFlags);key+='\0';
        }
        for(const auto& material:character.look->materials)key+=material.slot+'\0'+material.material+'\0';
        if(!nativePrograms) {
            msm2Assets=std::make_unique<msm2::assets::Archives>(msm2Dir);
            nativePrograms=std::make_unique<vk::Programs>(ctx);
            nativeScene=std::make_unique<vk::HeroScene>(*nativePrograms,*msm2Assets,msm2Dir);
            nativeDither=msm2ObjectDither(msm2Dir);
        }
        // Validate the immutable snapshots before advancing any retained rope or
        // cone history. A rejected frame must leave the next valid frame intact.
        std::unordered_set<uint32_t> identities,coneIdentities;
        if(!character.webs.empty()||!character.cones.empty()) {
            if(!nativeWebLook)nativeWebLook=std::make_unique<msm2::WebLook>(msm2::LoadWebLook(*msm2Assets));
        }
        for(const auto& web:character.webs) {
            if(!identities.insert(web.identity).second)throw std::invalid_argument("native rope identity duplicated");
            if(web.points.size()<2||web.points.size()>128)throw std::invalid_argument("native rope point count");
            if(web.knots&&web.knots->modelCount && (web.knots->modelCount!=nativeWebLook->knotModels.size() ||
                web.knots->listAssetId!=nativeWebLook->knotListAssetId))
                throw std::invalid_argument("native rope knot list differs from installed manager list");
        }
        for(const auto& cone:character.cones) {
            if(!coneIdentities.insert(cone.identity).second)throw std::invalid_argument("native cone identity duplicated");
            if(cone.modelAssetId!=nativeWebLook->coneAssetId || cone.current.size()!=nativeWebLook->cone.joints.size() ||
                cone.previous.size()!=nativeWebLook->cone.joints.size())
                throw std::invalid_argument("native cone installed model/joint snapshot differs");
            if(cone.sceneObject.size()!=sizeof(Msm2SceneObject) ||
               std::memcmp(cone.sceneObject.data(),cone.actor.data(),64))
                throw std::invalid_argument("native cone published scene object/placement differs");
        }
        auto selected=nativeSuits.find(key);nativeSuitCacheHit=selected!=nativeSuits.end();
        if(selected==nativeSuits.end()) {
            auto hero=std::make_unique<Msm2Hero>(*msm2Assets,*character.look,programCache,msm2Dir);
            if(character.suit->Parts()!=hero->parts.size())throw std::invalid_argument("native suit part count differs");
            for(const auto& part:hero->parts)for(const auto& material:part.materials)if(material.fur)
                throw std::invalid_argument("native fur per-mesh LoD/wind and graphless caster inputs are not hosted: "+material.path);
            // Two most recently selected suits retain independent mesh/texture/pose
            // buffers. Their source Models are owned, never borrowed Game Rigs.
            if(nativeSuits.size()==2) {
                vkDeviceWaitIdle(ctx.dev);
                for(auto& slot:slots) {slot.nativeRecorded.clear();slot.nativeConeAssets.clear();}
                const auto oldest=std::min_element(nativeSuits.begin(),nativeSuits.end(),[](const auto& a,const auto& b) {
                    return a.second.used<b.second.used;
                });
                nativeSuits.erase(oldest);
            }
            selected=nativeSuits.try_emplace(std::move(key)).first;selected->second.hero=std::move(hero);
        }
        auto& suit=selected->second;suit.used=++nativeSuitUse;nativeHero=suit.hero.get();nativeFrame=suit.frame.get();
        if(character.suit->Parts()!=nativeHero->parts.size())throw std::invalid_argument("native suit part count differs");
        for(const auto& part:nativeHero->parts)for(const auto& material:part.materials)if(material.fur)
            throw std::invalid_argument("native fur per-mesh LoD/wind and graphless caster inputs are not hosted: "+material.path);
        if(!nativeFrame) {
            suit.frame=std::make_unique<vk::HeroFrameGpu>(*nativePrograms,*nativeHero,
                                               uint32_t(cam.width),uint32_t(cam.height),msm2Dir,programCache);
            nativeFrame=suit.frame.get();
        }
        else nativeFrame->resize(*nativePrograms,uint32_t(cam.width),uint32_t(cam.height));
        nativeFrame->loadCasters(*msm2Assets,msm2Dir,programCache);
        // Reject unsupported source requirements while the frame fence remains signalled, before recording.
        for(const auto& [graph,passes]:nativeFrame->casters) {
            const auto& pass=passes.front();
            if((pass.flags&0xc0)||!pass.ds.empty())throw std::invalid_argument("native suit displaced shadow pipeline is not hosted: "+graph);
            if(pass.resources)throw std::invalid_argument("native suit shadow t32/t33 source is unavailable: "+graph);
        }
        if(!nativeEnvironment)nativeEnvironment=std::make_unique<vk::HeroEnvironment>(ctx,reflection.s,reflection.mips);
        if(!nativeLightLookup)nativeLightLookup=std::make_unique<vk::HeroLightLookup>(ctx,uint32_t(cam.width),uint32_t(cam.height),
            uint32_t(SceneLights::kMaxLights)+SceneLights::kMaxLodLights[0]+SceneLights::kMaxLodLights[1]+SceneLights::kMaxLodLights[2]);
        nativeScene->prepare(lighting,cam,conditions,uint32_t(frameCount),lights,character.deltaTime);
        nativeInput={};nativeInput.width=uint32_t(cam.width);nativeInput.height=uint32_t(cam.height);nativeInput.reversedDepth=true;
        std::vector<Msm2HeroObject> objects;
        for(size_t p=0;p<nativeHero->parts.size();++p) {
            const auto& target=character.suit->Part(p);
            const auto& model=nativeHero->parts[p];
            if(character.suit->Path(p)!=model.path||target.ModelRig().AssetId()!=msm2::assets::AssetId(model.path))
                throw std::invalid_argument("native suit part asset/order differs");
            nativeInput.skinMatrices.push_back(msm2SkinMatrices(model.model,target.Current()));
            nativeInput.previousSkinMatrices.push_back(msm2SkinMatrices(model.model,target.Previous()));
            objects.push_back({{},character.previousActor});
            msm2InitSceneObject(objects.back().placed,character.actor);
            objects.back().placed[0xa0]=1; // native active SceneObject, included in the registry
        }
        auto records=msm2HeroScene(*nativeHero,objects,Msm2MaterialSettings::Defaults(),nativeDither);
        nativeInput.materials=std::move(records.materials);nativeInput.objects=std::move(records.objects);
        nativeInput.dynamics=std::move(records.dynamics);
        nativeWebDraws.clear();
        nativeWebRebuilds=0;nativeWebHistoryDraws=0;nativeConeDraws=0;
        if(nativeRopeSourceAsset!=character.rig->AssetId()) {
            nativeRopeMeshes.clear();nativeRopeSourceAsset=character.rig->AssetId();
        }
        if(!character.webs.empty()||!character.cones.empty()) {
            if(!nativeWebResidency)nativeWebResidency=std::make_unique<vk::DrawGpu>(*nativePrograms);
        }
        if(!character.webs.empty()) {
            if(!nativeWebMaterial) {
                Msm2MaterialLoader loader(*msm2Assets,programCache);
                nativeWebMaterial=std::make_unique<Msm2Hero::Material>(loader.load(nativeWebLook->innerMaterial));
                nativeWebGpuMaterial=nativeWebResidency->load(*nativePrograms,*nativeWebMaterial);
            }
            const uint32_t materialIndex=uint32_t(nativeInput.materials.size()/24);
            const auto material=msm2MaterialGpu(nativeWebMaterial->data,Msm2MaterialSettings::Defaults());
            nativeInput.materials.insert(nativeInput.materials.end(),material.begin(),material.end());
            nativeWebDraws.reserve(character.webs.size());
            for(const auto& web:character.webs) {
                const msm2::SplineTubeDesc description{web.points.data(),uint32_t(web.points.size()),web.radius,
                                                       {1,1,1,1},web.tileDistance,-1,6,uint8_t(web.linear?2:3)};
                auto& retained=nativeRopeMeshes[web.identity];
                // Native ready-mesh cache2b1c8b2..8bb; no new prior stream on a hit.
                if(retained.tube.idx.empty()||retained.tube.cacheKey!=msm2::SplineTubeCacheKey(description)) {
                    const msm2::SplineTubeHistory history{retained.points.data(),uint32_t(retained.points.size()),
                                                          retained.tube.center,retained.tube.scale};
                    retained.tube=msm2::BuildRopeTube(web.points.data(),uint32_t(web.points.size()),web.radius,
                                                      web.tileDistance,web.linear,retained.tube.idx.empty()?nullptr:&history);
                    retained.points.assign(web.points.begin(),web.points.end());
                    retained.mesh=Msm2Mesh(retained.tube);
                    ++nativeWebRebuilds;
                }
                const auto& tube=retained.tube;
                if(tube.idx.empty())continue;
                nativeWebHistoryDraws+=!tube.previousVerts.empty();
                auto matrix=Msm2Matrix{1,0,0,0,0,1,0,0,0,0,1,0,tube.center.x,tube.center.y,tube.center.z,1};
                auto& object=retained.instance;msm2InitSceneObject(object,matrix);
                msm2::ledge::CurveXform placement{};std::memcpy(&placement,object.data(),128);
                msm2::Mat4 nativeMatrix;std::memcpy(&nativeMatrix,matrix.data(),64);
                // Native first spline mesh: identity translated by the tube centre, local bounds at0.
                msm2::ledge::SetHeader(placement,nativeMatrix,{},msm2::Len(tube.extent),tube.extent,0);
                std::memcpy(object.data(),&placement,128);
                const uint32_t objectIndex=uint32_t(nativeInput.objects.size()/32);
                const auto packed=msm2ObjectGpu(object,{0,0,false,nullptr,&nativeDither});
                nativeInput.objects.insert(nativeInput.objects.end(),packed.begin(),packed.end());
                auto previousMatrix=matrix;
                if(!tube.previousVerts.empty()) {
                    previousMatrix[12]=tube.previousCenter.x;previousMatrix[13]=tube.previousCenter.y;
                    previousMatrix[14]=tube.previousCenter.z;
                }
                for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)
                    nativeInput.dynamics.push_back(std::bit_cast<uint32_t>(previousMatrix[row*4+column]));
                nativeWebDraws.push_back({&retained.mesh,nativeWebMaterial.get(),materialIndex,objectIndex,
                                         &nativeWebGpuMaterial,nativeWebResidency.get()});
                if(web.knots&&web.knots->modelCount) {
                    if(nativeKnotModels.empty()) {
                        Msm2MaterialLoader loader(*msm2Assets,programCache);
                        nativeKnotModels.reserve(nativeWebLook->knotModels.size());
                        for(const auto& model:nativeWebLook->knotModels) {
                            auto& draw=nativeKnotModels.emplace_back();
                            for(const auto& path:model.materials) {
                                draw.materials.push_back(loader.load(path));
                                draw.gpuMaterials.push_back(nativeWebResidency->load(*nativePrograms,draw.materials.back()));
                            }
                            for(const auto& mesh:model.meshes) {
                                if(mesh.flags&1)throw std::invalid_argument("native rope knot requires skinning");
                                draw.meshes.emplace_back(mesh);
                                draw.gpuMeshes.emplace_back(*nativePrograms,draw.meshes.back());
                            }
                        }
                    }
                    auto parameters=nativeWebLook->knots();
                    parameters.flags=web.knots->flags;
                    float* const values[]{&parameters.minInterval,&parameters.maxInterval,&parameters.minScaleXY,
                        &parameters.maxScaleXY,&parameters.minScaleZ,&parameters.maxScaleZ,&parameters.fadeDistance,
                        &parameters.startOffset,&parameters.endOffset};
                    for(size_t i=0;i<9;++i)*values[i]=web.knots->values[i];
                    msm2::RopeKnotView view;
                    std::vector<std::array<float,4>> spheres;
                    for(const auto& model:nativeWebLook->knotModels)spheres.push_back(model.boundsSphere);
                    view.modelSpheres=spheres;
                    // The same near/far interval and supplied basis as the native viewport bridge.
                    const Msm2ViewportSettings settings{kNear,10000};
                    const auto viewport=msm2Viewport(cam,cam,settings);
                    const auto at=[&](size_t offset){return std::bit_cast<float>(viewport[offset/4]);};
                    const msm2::Vec3 eye{at(48),at(52),at(56)},forward{at(32),at(36),at(40)};
                    const auto dot=[](msm2::Vec3 a,msm2::Vec3 b){return (a.x*b.x+a.y*b.y)+a.z*b.z;};
                    const msm2::Vec3 axes[]={{at(0),at(4),at(8)},{at(16),at(20),at(24)}};
                    const float tangent[]{at(496)*.5f,-at(500)*.5f};
                    size_t plane=0;
                    for(size_t axis=0;axis<2;++axis)for(float sign:{-1.f,1.f}) {
                        const auto normal=(forward*tangent[axis]+axes[axis]*sign)*(1/std::sqrt(1+tangent[axis]*tangent[axis]));
                        view.planes[plane++]={normal.x,normal.y,normal.z,-dot(normal,eye)};
                    }
                    view.planes[4]={forward.x,forward.y,forward.z,-dot(forward,eye)-settings.nearClip};
                    view.planes[5]={-forward.x,-forward.y,-forward.z,dot(forward,eye)+settings.farClip};
                    // Native seed is the tube instance address, not its handle. The retained
                    // node's actual instance has stable lifetime across unordered-map rehashes.
                    const uint32_t seed=uint32_t(reinterpret_cast<uintptr_t>(&retained.instance)%65535);
                    const auto knots=msm2::BuildRopeKnots(web.points.data(),uint32_t(web.points.size()),web.linear,
                                                        parameters,seed,eye,&view);
                    std::vector<uint32_t> materialBases;
                    for(const auto& model:nativeKnotModels) {
                        materialBases.push_back(uint32_t(nativeInput.materials.size()/24));
                        for(const auto& material:model.materials) {
                            const auto record=msm2MaterialGpu(material.data,Msm2MaterialSettings::Defaults());
                            nativeInput.materials.insert(nativeInput.materials.end(),record.begin(),record.end());
                        }
                    }
                    for(const auto& knot:knots) {
                        Msm2Matrix transform;std::memcpy(transform.data(),&knot.transform,64);
                        Msm2SceneObject description{};msm2InitSceneTemplate(description);
                        msm2InitSceneObject(description,transform);
                        std::memcpy(description.data()+0x9a,&knot.dither,2);
                        // Native generator inherits colour and shader mode bits from the core.
                        std::memcpy(description.data()+0xf0,object.data()+0xf0,12);
                        uint64_t flags;std::memcpy(&flags,object.data()+0x88,8);flags&=0x4300000000ull;
                        std::memcpy(description.data()+0x88,&flags,8);
                        const auto& source=nativeWebLook->knotModels[knot.model];
                        const uint32_t index=uint32_t(nativeInput.objects.size()/32);
                        const auto packed=msm2RigidObjectGpu(description,source,nativeDither);
                        nativeInput.objects.insert(nativeInput.objects.end(),packed.begin(),packed.end());
                        for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)
                            nativeInput.dynamics.push_back(std::bit_cast<uint32_t>(transform[row*4+column]));
                        auto& draw=nativeKnotModels[knot.model];
                        for(size_t mesh=0;mesh<draw.meshes.size();++mesh) {
                            const auto material=source.meshes[mesh].material;
                            if(draw.materials[material].vs.empty())continue;
                            nativeWebDraws.push_back({&draw.meshes[mesh],&draw.materials[material],
                                materialBases[knot.model]+material,index,&draw.gpuMaterials[material],
                                nativeWebResidency.get(),&draw.gpuMeshes[mesh]});
                        }
                    }
                }
            }
        }
        std::erase_if(nativeRopeMeshes,[&](const auto& entry) { return !identities.contains(entry.first); });
        if(!character.cones.empty()) {
            const auto& model=nativeWebLook->cone;
            if(nativeConeModel.meshes.empty()) {
                Msm2MaterialLoader loader(*msm2Assets,programCache);
                for(const auto& path:model.materials) {
                    nativeConeModel.materials.push_back(loader.load(path));
                    nativeConeModel.gpuMaterials.push_back(nativeWebResidency->load(*nativePrograms,nativeConeModel.materials.back()));
                }
                for(const auto& mesh:model.meshes)nativeConeModel.meshes.emplace_back(mesh);
            }
            const uint32_t materialBase=uint32_t(nativeInput.materials.size()/24);
            for(const auto& material:nativeConeModel.materials) {
                const auto packed=msm2MaterialGpu(material.data,Msm2MaterialSettings::Defaults());
                nativeInput.materials.insert(nativeInput.materials.end(),packed.begin(),packed.end());
            }
            for(const auto& cone:character.cones) {
                auto& retained=nativeConeMeshes[cone.identity];
                if(!retained) {
                    retained=std::make_shared<NativeConeMesh>();
                    retained->meshes=nativeConeModel.meshes;
                    for(const auto& mesh:retained->meshes)retained->gpuMeshes.emplace_back(*nativePrograms,mesh);
                }
                retained->current=msm2SkinMatrices(model,cone.current);
                retained->previous=msm2SkinMatrices(model,cone.previous);
                Msm2SceneObject placed;std::memcpy(placed.data(),cone.sceneObject.data(),placed.size());
                const uint32_t objectIndex=uint32_t(nativeInput.objects.size()/32);
                const auto packed=msm2ObjectGpu(placed,{model.sceneFields[0],model.sceneFields[1],false,nullptr,&nativeDither});
                nativeInput.objects.insert(nativeInput.objects.end(),packed.begin(),packed.end());
                for(size_t column=0;column<3;++column)for(size_t row=0;row<4;++row)
                    nativeInput.dynamics.push_back(std::bit_cast<uint32_t>(cone.previousActor[row*4+column]));
                for(size_t m=0;m<retained->meshes.size();++m) {
                    const auto material=model.meshes[m].material;
                    if(nativeConeModel.materials[material].vs.empty())continue;
                    const bool skin=!retained->meshes[m].skinRecords.empty();
                    nativeWebDraws.push_back({&retained->meshes[m],&nativeConeModel.materials[material],
                        materialBase+material,objectIndex,&nativeConeModel.gpuMaterials[material],nativeWebResidency.get(),
                        &retained->gpuMeshes[m],skin?std::span<const Msm2Matrix>(retained->current):std::span<const Msm2Matrix>{},
                        skin?std::span<const Msm2Matrix>(retained->previous):std::span<const Msm2Matrix>{}});
                    ++nativeConeDraws;
                }
                slot.nativeConeAssets.push_back(retained);
            }
        }
        std::erase_if(nativeConeMeshes,[&](const auto& entry) { return !coneIdentities.contains(entry.first); });
    }

    // b holds at least `bytes`, with half again as headroom when it grows
    void reserve(vk::Buffer& b, VkBufferUsageFlags usage, size_t bytes) {
        if (b.size >= bytes) return;
        ctx.destroy(b);
        b = ctx.buffer(bytes + bytes / 2, usage, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }

    // b holds v (at least one element)
    template <class T>
    void fill(vk::Buffer& b, VkBufferUsageFlags usage, const std::vector<T>& v) {
        reserve(b, usage, std::max<size_t>(1, v.size()) * sizeof(T));
        std::memcpy(b.mapped, v.data(), v.size() * sizeof(T));
    }

    void destroyTargets() {
        nativeLightLookup.reset();nativeEnvironment.reset();
        if(nativeAoView)vkDestroyImageView(ctx.dev,nativeAoView,nullptr);
        nativeAoView=VK_NULL_HANDLE;
        for (Target* t : tg.all()) {
            ctx.destroy(t->img);
            t->layout=VK_IMAGE_LAYOUT_UNDEFINED; // replacement images do not inherit the retired image's layout
        }
        for (VkImageView v : tg.reflViews) vkDestroyImageView(ctx.dev, v, nullptr);
        tg.reflViews.clear();
        ctx.destroy(tg.readback);
    }

    // the targets for a W x H frame and their target-set descriptors
    void createTargets(uint32_t W, uint32_t H) {
        vkDeviceWaitIdle(ctx.dev);
        for(auto& slot:slots) { slot.nativeRecorded.clear();slot.nativeConeAssets.clear(); }
        destroyTargets();
        tg.w = W, tg.h = H;
        auto& [gbuf, depth, hdr, ldr, bloom, ssdoDepth, ssdoPacked, ao, ssdoHistory, taaAcc, fogRays, reflCube, reflMap, reflGb, reflDepth] = tg.t;
        const ReflectionSize refl = reflectionSize(W, H);
        const VkImageUsageFlags rt = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        for (int i = 0; i < 4; i++) gbuf[i].img = ctx.image(kGbufFormats[i], W, H, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        depth.img = ctx.image(kDepth, W, H, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                              VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        hdr.img = ctx.image(kHdr, W, H, 1, rt | VK_IMAGE_USAGE_STORAGE_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        // transfer dst: the view SDL's Vulkan renderer makes of a wrapped texture asks for it
        ldr.img = ctx.image(kLdr, W, H, 1, rt | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        VkDescriptorImageInfo ti[8];
        for (int i = 0; i < 4; i++) ti[i] = {VK_NULL_HANDLE, gbuf[i].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[4] = {VK_NULL_HANDLE, depth.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[5] = {VK_NULL_HANDLE, hdr.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[6] = {VK_NULL_HANDLE, shadowAtlas.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[7] = {VK_NULL_HANDLE, perlinMap.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkDescriptorImageInfo bi[kBloomTargets];
        for (uint32_t i = 0; i < kBloomTargets; i++) {
            bloom[i].img = ctx.image(kHdr, W >> kBloomShift[i], H >> kBloomShift[i], 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
            bi[i] = {VK_NULL_HANDLE, bloom[i].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        }
        // SSDO targets ("Linear Depth Sixteenth", "SSDO Result Packed", "CP/QS mix SSAO final" of fn_339fe0), kept in
        // the general layout for both uses
        const VkImageUsageFlags su = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        const uint32_t sw = W / kSsdoDivisor, sh = H / kSsdoDivisor;
        ssdoDepth.img = ctx.image(VK_FORMAT_R32_SFLOAT, sw, sh, 1, su, VK_IMAGE_ASPECT_COLOR_BIT);
        ssdoPacked.img = ctx.image(VK_FORMAT_R32G32_UINT, sw, sh, 1, su | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        ao.img = ctx.image(VK_FORMAT_R8G8B8A8_UNORM, W, H, 1, su, VK_IMAGE_ASPECT_COLOR_BIT);
        // MSM2 t66.g is SSR weight; GTA supplies AO only. Read its actual AO red channel with inactive SSR zero.
        VkImageViewCreateInfo avi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        avi.image=ao.img.img;avi.viewType=VK_IMAGE_VIEW_TYPE_2D;avi.format=ao.img.format;
        avi.components={VK_COMPONENT_SWIZZLE_R,VK_COMPONENT_SWIZZLE_ZERO,VK_COMPONENT_SWIZZLE_ZERO,VK_COMPONENT_SWIZZLE_ONE};
        avi.subresourceRange={VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
        VK(vkCreateImageView(ctx.dev,&avi,nullptr,&nativeAoView));
        for (Target& t : ssdoHistory) t.img = ctx.image(VK_FORMAT_R8G8B8A8_UNORM, W, H, 1, su | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        taaAcc.img = ctx.image(VK_FORMAT_R32G32B32A32_SFLOAT, W, H, 1, VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        VkDescriptorImageInfo si[5] = {{VK_NULL_HANDLE, ssdoDepth.img.view, VK_IMAGE_LAYOUT_GENERAL},
                                       {VK_NULL_HANDLE, ssdoPacked.img.view, VK_IMAGE_LAYOUT_GENERAL},
                                       {VK_NULL_HANDLE, ao.img.view, VK_IMAGE_LAYOUT_GENERAL},
                                       {VK_NULL_HANDLE, ssdoHistory[0].img.view, VK_IMAGE_LAYOUT_GENERAL},
                                       {VK_NULL_HANDLE, ssdoHistory[1].img.view, VK_IMAGE_LAYOUT_GENERAL}};
        VkDescriptorImageInfo accInfo{VK_NULL_HANDLE, taaAcc.img.view, VK_IMAGE_LAYOUT_GENERAL};
        fogRays.img = ctx.image(kFogRays, W / 2, H / 2, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        VkDescriptorImageInfo fogRaysInfo{VK_NULL_HANDLE, fogRays.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        // the paraboloid map stays in the general layout: each blur pass renders one mip and samples the one above
        reflCube.img = ctx.image(kHdr, refl.s, refl.s, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT, {}, 6);
        reflMap.img = ctx.image(kHdr, refl.s * 2, refl.s, refl.mips, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        for (uint32_t f = 0; f < 6; f++) tg.reflViews.push_back(ctx.view(reflCube.img, 0, f));
        for (uint32_t i = 0; i < refl.mips; i++) tg.reflViews.push_back(ctx.view(reflMap.img, i, 0));
        VkDescriptorImageInfo reflInfo[2] = {{VK_NULL_HANDLE, reflCube.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                             {VK_NULL_HANDLE, reflMap.img.view, VK_IMAGE_LAYOUT_GENERAL}};
        // the G-buffer of one cube face at a time (fn_44e1d0 renders the faces in turn)
        for (Target& t : reflGb) t.img = ctx.image(kReflGbuf, refl.s, refl.s, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        reflDepth.img = ctx.image(kDepth, refl.s, refl.s, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        VkDescriptorImageInfo reflGbInfo[3] = {{VK_NULL_HANDLE, reflGb[0].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                               {VK_NULL_HANDLE, reflGb[1].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},
                                               {VK_NULL_HANDLE, reflDepth.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}};
        VkWriteDescriptorSet wt[14];
        for (auto& w : wt) w = {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, nullptr, targetSet, 0, 0, 1, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE};
        wt[0].dstBinding = 0, wt[0].descriptorCount = 8, wt[0].pImageInfo = ti;
        wt[1].dstBinding = 8, wt[1].descriptorCount = kBloomTargets, wt[1].pImageInfo = bi;
        // sampled 9-11 and 15 (the histories), storage 12-14 and 16
        for (uint32_t i = 0; i < 4; i++) {
            uint32_t binding = i == 3 ? 15 : 9 + i, count = i == 3 ? 2 : 1;
            wt[2 + i].dstBinding = binding, wt[2 + i].descriptorCount = count, wt[2 + i].pImageInfo = &si[i];
            wt[6 + i] = wt[2 + i];
            wt[6 + i].dstBinding = binding + (i == 3 ? 1 : 3), wt[6 + i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        }
        wt[10].dstBinding = 17, wt[10].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, wt[10].pImageInfo = &accInfo;
        wt[11].dstBinding = 18, wt[11].pImageInfo = &fogRaysInfo;
        wt[12].dstBinding = 19, wt[12].descriptorCount = 2, wt[12].pImageInfo = reflInfo;
        wt[13].dstBinding = 21, wt[13].descriptorCount = 3, wt[13].pImageInfo = reflGbInfo;
        vkUpdateDescriptorSets(ctx.dev, 14, wt, 0, nullptr);
        tg.readback = ctx.buffer(VkDeviceSize(W) * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        // the cube faces' corona.vert declares the scene depth too (unread there) before the main view writes it; a
        // frame leaves it read-only, so the first frame finds it that way as well
        VkCommandBuffer cb = ctx.begin();
        layoutTo(cb, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, VK_PIPELINE_STAGE_2_NONE, 0);
        ctx.submitWait(cb);
    }

    static VkRenderingAttachmentInfo attach(const Target& t, VkAttachmentLoadOp load, VkClearValue clear = {}) {
        VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        a.imageView = t.img.view;
        a.imageLayout = t.layout;
        a.loadOp = load;
        a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        a.clearValue = clear;
        return a;
    }

    // Constants of the CSM_ST_CLOUDS resolve. gCSMSmoothStepTexture is drawn by fn_42f890 with PS_SmoothStep over
    // u 0..1: smoothstep from 2 density - 0.5 - softness / 2 to + softness, lerped from the quad colour's green,
    // int((1 - opacity) * 255) / 255, to 1, then ^2.2; the shader evaluates that curve instead of sampling a texture.
    // gCSMShadowParams.w = fmod(2 (h + m / 60 + s / 3600) / 24, 1) (fn_426bb0); gCSMShaderVars_shared[3] from the
    // fog_shadow_* variables (fn_42cf70, fn_42a270 0x42c1e5).
    void cloudShadows(Globals& g, const TimecycleFrame& tf, const Conditions& c) {
        float density = tf.kf[cloudDensityVar], softness = tf.kf[cloudSoftnessVar], opacity = tf.kf[cloudOpacityVar];
        float mid = density + density - 0.5f, half = softness * 0.5f;
        int floor8 = std::clamp(static_cast<int>((1.0f - opacity) * 255.0f), 0, 255);
        float t = ((static_cast<float>(c.hour) + static_cast<float>(c.minute) / 60.0f) + static_cast<float>(c.second) / 3600.0f) / 24.0f;
        g.cloudShadowParams = {mid - half, mid + half, static_cast<float>(floor8) / 255.0f, std::fmod(t + t, 1.0f)};
        float a = -1.0f / tf.kf[fogShadowFalloffVar];
        g.fogShadowParams = {a, 1.0f - tf.kf[fogShadowBaseVar] * a, tf.kf[fogShadowAmountVar],
                             static_cast<float>(streamer.fxTexture(kFxCloudNoise))};
    }

    // ssdo_locals of the SSDO passes, for the dump's state 0x142fa61e0 (resolution index 0: 1/4 per axis, the divisor
    // table 0x1424a6658 of fn_339fe0 and the scale table 0x1425e7570 of fn_34e540) and a perspective view
    // (fn_346e30's g_projParams with the engine's infinite far plane). The SSDO targets are 1/4 of the screen;
    // gSSAOParams5.x is that ratio. fn_34e540: gSSAOParams0 = (ssao_inten x 0.25
    // (fn_33e5e0), ssdo.reflection_occlusion_strength, ssdo.screen_space_width_min, _max), gSSAOParams5 = (scale,
    // ssdo.obscurance_normalizer_exterior (the interior lerp weight is 0), ssdo.obscurance_radius_min, _max), each width
    // and radius times 1 (0x1428863f8); fn_34f620: the upscale's gSSAOParams0.x = ssdo.upscale_dither_radius.
    void ssdoConstants(Globals& g, const TimecycleFrame& tf, uint32_t W, uint32_t H) {
        float th = std::sqrt(g.camRight[0] * g.camRight[0] + g.camRight[1] * g.camRight[1] + g.camRight[2] * g.camRight[2]);
        float tv = std::sqrt(g.camUp[0] * g.camUp[0] + g.camUp[1] * g.camUp[1] + g.camUp[2] * g.camUp[2]);
        g.ssdoProjParams = {th, tv, -kNear, -1.0f};
        g.gSSAOParams0 = {tf.kf[ssaoIntenVar] * 0.25f, timecycle.visual("ssdo.reflection_occlusion_strength"),
                          timecycle.visual("ssdo.screen_space_width_min"), timecycle.visual("ssdo.screen_space_width_max")};
        g.gSSAOParams5 = {1.0f / kSsdoDivisor, timecycle.visual("ssdo.obscurance_normalizer_exterior"), timecycle.visual("ssdo.obscurance_radius_min"),
                          timecycle.visual("ssdo.obscurance_radius_max")};
        float w = static_cast<float>(W / kSsdoDivisor), h = static_cast<float>(H / kSsdoDivisor);
        g.ssdoResultSize = {w, h, 1.0f / w, 1.0f / h};
        g.ssdoProj = {1.0f / th, 1.0f / tv, static_cast<float>(streamer.fxTexture(kFxBlueNoise)), 0.0f};
        g.ssdoParams = {timecycle.visual("ssdo.upscale_dither_radius"), static_cast<float>(kSsdoDivisor),
                        timecycle.visual("ssdo.temporal_blend_taa_on"), 0.0f};
        g.viewInverse = {Vec4f{g.camRight[0] / th, g.camRight[1] / th, g.camRight[2] / th, 0.0f},
                         Vec4f{g.camUp[0] / tv, g.camUp[1] / tv, g.camUp[2] / tv, 0.0f},
                         Vec4f{-g.camForward[0], -g.camForward[1], -g.camForward[2], 0.0f}};
    }

    // fn_b405d0's GeneralParams for the main view. GeneralParams0.x = 2 size x k, k = 1 below sizeDistStart, else
    // 1 + min(1, (z - sizeDistStart) / sizeDist), z the camera height (viewport 0x142e978d8, read live = eye z); .w =
    // 0x1442d5e38 (distantlights HDR intensity, 2.0 for both street and car lights) x sprite_brightness.
    // GeneralParams1.x = tan(hfov / 2) (viewport 0x142e97be8, read live) / (GeneralParams0.x x 1024 / sizeMin /
    // sizeUpscale), .y = 1 - flicker, .z = timer x twinkleSpeed / 256 (0 here: the twinkle phase is not reproduced),
    // .w = 1 - twinkleAmount x sprite_distant_light_twinkle.
    void distantLightConstants(Globals& g, const TimecycleFrame& tf, float camZ) {
        float t = (camZ - timecycle.visual("distantlights.sizeDistStart")) / timecycle.visual("distantlights.sizeDist");
        float k = t < 0.0f ? 1.0f : std::min(1.0f, t) + 1.0f;
        float gp0x = 2.0f * timecycle.visual("distantlights.size") * k;
        float tanHalfH = std::sqrt(g.camRight[0] * g.camRight[0] + g.camRight[1] * g.camRight[1] + g.camRight[2] * g.camRight[2]);
        float upscale = 1024.0f / timecycle.visual("distantlights.sizeMin") / timecycle.visual("distantlights.sizeUpscale");
        g.distantLightParams0 = {gp0x, 0.0f, 1.0f, timecycle.visual("distantlights.streetlight.HDRIntensity") * tf.kf[spriteBrightnessVar]};
        g.distantLightParams1 = {tanHalfH / (gp0x * upscale), 1.0f - timecycle.visual("distantlights.flicker"), 0.0f,
                                 1.0f - timecycle.visual("distantlights.twinkleAmount") * tf.kf[spriteTwinkleVar]};
        g.distantLightTextures = {static_cast<float>(streamer.fxTexture(kFxDistantLight)), static_cast<float>(streamer.fxTexture(kFxWaterNoise)), 0.0f,
                                  0.0f};
    }

    // sky_system_locals cloud constants and fn_b1cca0's technique variant: clouds when sky_cloud_density_mult >
    // sky_cloud_density_bias or (small cloud detail strength > 0 and small density_mult > density_bias), sun when
    // sky_sun_hdr >= 1e-4 and the sun direction z >= -0.1, moon likewise with sky_moon_iten, stars when sky_stars_iten >=
    // 1e-4; starfieldIntensity is sky_stars_iten (fn_1c2cd60 sky table +0x4f4, uploaded by fn_b75d00)
    void skyConstants(Globals& g, const LightingConstants& L, const TimecycleFrame& tf) {
        g.skyMoonDir = {tf.sm.moonDir[0], tf.sm.moonDir[1], tf.sm.moonDir[2], 0.0f};
        g.sunColor = L.sunColor, g.moonColor = L.moonColor;
        g.cloudBaseMinusMidColour = L.cloudBaseMinusMidColour, g.cloudMidColour = L.cloudMidColour;
        g.cloudShadowMinusBaseColourTimesShadowStrength = L.cloudShadowMinusBaseColourTimesShadowStrength;
        g.cloudDetailConstants = L.cloudDetailConstants;
        g.cloudConstants1 = L.cloudConstants1, g.cloudConstants2 = L.cloudConstants2, g.cloudConstants3 = L.cloudConstants3;
        g.smallCloudConstants = L.smallCloudConstants, g.smallCloudColorHdr = L.smallCloudColorHdr;
        g.effectsConstants = L.effectsConstants, g.speedConstants = L.speedConstants, g.lunarCycle = L.lunarCycle;
        g.noiseParams0 = L.noiseParams0, g.noiseParams1 = L.noiseParams1;
        const Vec4f &c1 = L.cloudConstants1, &sc = L.smallCloudConstants;
        bool clouds = c1[1] > c1[2] || (sc[1] > 0.0f && sc[2] > sc[3]);
        bool sun = tf.kf[skySunHdrVar] >= 1e-4f && g.skySunDir[2] >= -0.1f;
        bool moon = tf.kf[skyMoonItenVar] >= 1e-4f && tf.sm.moonDir[2] >= -0.1f;
        g.skyVariant = {sun ? 1.0f : 0.0f, moon ? 1.0f : 0.0f, clouds ? 1.0f : 0.0f, 0.0f};
        g.skyTextures = {static_cast<float>(streamer.fxTexture(kFxPerlinBase)), static_cast<float>(streamer.fxTexture(kFxNoise16)),
                         static_cast<float>(streamer.fxTexture(kFxDither)), static_cast<float>(streamer.fxTexture(kFxMoon))};
        // fn_b1cca0: sun radius sky_sun_disc_size x [sky + 0x668] (250), moon radius sky_moon_disc_size x 250
        g.skyParams[2] = tf.kf[skySunDiscSizeVar] * 250.0f, g.skyParams[3] = tf.kf[skyMoonDiscSizeVar] * 250.0f;
        g.sunDisc = {L.sunDiscColorHdr[0], L.sunDiscColorHdr[1], L.sunDiscColorHdr[2], L.moonIntensity};
        float stars = tf.kf[skyStarsItenVar];
        g.skyStars = {stars >= 1e-4f ? stars : 0.0f, static_cast<float>(streamer.fxTexture(kFxStarfield)), 0.0f, 0.0f};
    }

    // fn_b28320 / fn_b28e90 (main pass): every active frag's layers that have alpha > 0 and, when height triggered, the
    // camera at or above mHeightTigger, one draw per geometry. Constants from the cloud settings (0x1442d56e0), the
    // layer alpha and the frag animation state; the world matrix rotates by mRotation plus the accumulated angle times
    // mRotationScale, scales per world axis, and follows the camera by mCamPositionScaler (z by mCamPositionScalerAdjust).
    void hatDraws(const Vec3& cam, const CloudHatState& hs, const std::array<float, 52>& settings, std::vector<HatDraw>& out,
                  std::vector<uint32_t>& counts) {
        if (hs.frags.size() != hatFrags.size() || hs.layerAlpha.size() != hatLayers.size()) fatal("cloud hat state does not match cloudhats.tsc");
        const float* S = settings.data();
        auto v4 = [&](int i) { return Vec4f{S[i], S[i + 1], S[i + 2], S[i + 3]}; };
        auto mul = [](float k, const Vec4f& v) { return Vec4f{k * v[0], k * v[1], k * v[2], k * v[3]}; };
        Vec4f sunDir = v4(48), east = mul(S[10], v4(32)), west = mul(S[11], v4(36));
        float g = std::clamp(S[44], -0.999999f, 0.999999f), g2 = g * g;
        float wr = 1.0f / (S[46] + 1.0f);
        HatDraw base{};
        base.skyColor = mul(S[8], v4(24));
        base.bounce = mul(S[9], v4(28));
        base.eastMinusWest = {east[0] - west[0], east[1] - west[1], east[2] - west[2], east[3] - west[3]};
        base.west = west;
        base.sunDir = sunDir;
        base.cloudColor = v4(16);
        base.ambient = v4(20);
        base.scatter = {g, g2, (1.0f - g2) * 3.0f / (g2 + 2.0f + g2 + 2.0f), S[45]};
        base.piercing = v4(0);
        base.scaleDFA = v4(4);
        base.wrap = {wr, S[46] * wr, S[47], wr};
        float sunFade = 1.0f - std::clamp((0.05f - sunDir[2]) / (0.05f + 0.1f), 0.0f, 1.0f);
        const float* cs = hatManager.camPositionScaler;
        for (size_t f = 0; f < hatFrags.size(); f++) {
            const auto& fr = hatFrags[f];
            const auto& st = hs.frags[f];
            if (!st.active) continue;
            HatDraw fd = base;
            auto is = [](uint32_t m, uint32_t v) { return m == v ? 1.0f : 0.0f; };
            fd.animCombine = {is(fr.animMode[0], 0), is(fr.animMode[1], 0), is(fr.animMode[2], 0), is(fr.animMode[0], 0)};
            fd.animSculpt = {is(fr.animMode[0], 1), is(fr.animMode[1], 1), is(fr.animMode[2], 1), is(fr.animMode[0], 1)};
            auto shown = [&](int i) { return fr.showLayer[i] ? 1.0f : 0.0f; };
            fd.animBlendWeights = {fr.animBlendWeights[0] * shown(0), fr.animBlendWeights[1] * shown(1), fr.animBlendWeights[2] * shown(2), shown(0)};
            for (uint32_t l = fr.layerStart; l < fr.layerStart + fr.layerCount; l++) {
                const auto& L = hatLayers[l];
                float a = hs.layerAlpha[l];
                bool height = L.heightTigger > 0.0f;
                if (a <= 0.0f || (height && cam.z < L.heightTigger)) continue;
                HatDraw d = fd;
                d.sunColor = mul(height ? sunFade : 1.0f, v4(12));
                float t = fr.transitionAlphaRange > 0.0f ? std::clamp(a / fr.transitionAlphaRange, 0.0f, 1.0f) : 1.0f;
                float ds = (S[40] - 1.0f) * a + 1.0f;
                float y = ds < 1.0f ? (t * S[41]) / (1.0f - ds) : 0.0f;
                d.densityShiftScale = {ds, (S[41] - y) * a + y, 1.0f, 0.0f};

                float ang[3], sn[3], cn[3];
                for (int i = 0; i < 3; i++) {
                    ang[i] = L.rotationScale * st.angle[i] + fr.rotation[i];
                    sn[i] = std::sin(ang[i]), cn[i] = std::cos(ang[i]);
                }
                float ax[3] = {cn[1] * cn[2], cn[1] * sn[2], -sn[1]};
                float bx[3] = {-cn[0] * sn[2] + sn[0] * sn[1] * cn[2], cn[0] * cn[2] + sn[0] * sn[1] * sn[2], sn[0] * cn[1]};
                float cx[3] = {sn[1] * cn[2] * cn[0] + sn[2] * sn[0], sn[1] * sn[2] * cn[0] - cn[2] * sn[0], cn[1] * cn[0]};
                float tr[3] = {fr.position[0] + (cs[0] - 1.0f) * cam.x, fr.position[1] + (cs[1] - 1.0f) * cam.y,
                               fr.position[2] + (L.camPositionScalerAdjust * cs[2] - 1.0f) * cam.z};
                for (int r = 0; r < 3; r++) {
                    d.world[r * 4 + 0] = ax[r] * fr.scale[r];
                    d.world[r * 4 + 1] = bx[r] * fr.scale[r];
                    d.world[r * 4 + 2] = cx[r] * fr.scale[r];
                    d.world[r * 4 + 3] = tr[r];
                }
                float k = hatManager.altitudeScrollScaler, alt[2] = {0.0f, 0.0f};
                if (height) {
                    alt[0] = ax[0] * k * cam.x + ax[1] * k * cam.y;
                    alt[1] = bx[0] * k * cam.x + bx[1] * k * cam.y;
                }
                d.uvOffset[0] = {st.uvOffset[0], st.uvOffset[1], st.uvOffset[2], st.uvOffset[3]};
                d.uvOffset[1] = {st.uvOffset[4], st.uvOffset[5], alt[0], alt[1]};

                for (uint32_t gi = L.geomStart; gi < L.geomStart + L.geomCount; gi++) {
                    const auto& geo = hatGeoms[gi];
                    const auto& m = hatMaterials[geo.material];
                    HatDraw gd = d;
                    std::memcpy(gd.rescaleUV, m.rescaleUV, sizeof(gd.rescaleUV));
                    std::memcpy(gd.uvOffset1to3, m.uvOffset, sizeof(gd.uvOffset1to3));
                    std::memcpy(gd.animScale, m.animScale, sizeof(gd.animScale));
                    gd.softParticleRange = m.softParticleRange;
                    gd.effect = m.effect;
                    for (int i = 0; i < 6; i++) gd.tex[i] = m.textures[i] == ~0u ? 0u : streamer.hatTexture(m.textures[i]);
                    gd.firstIndex = geo.firstIndex;
                    gd.vertexOffset = geo.vertexOffset;
                    out.push_back(gd);
                    counts.push_back(geo.indexCount);
                }
            }
        }
    }

    // The frame into the output image (tg.t.ldr). With `out`, waits for it and reads it back (exposure and luminance
    // in the stats); without, leaves it in the shader-read layout for a presenter that samples it on the same queue
    // later, and returns once it is submitted.
    RenderStats render(const Camera& cam, const Conditions& cond, std::vector<uint8_t>* out, std::span<const SkinnedMesh> meshes,
                       const NativeCharacter* character) {
        const auto nativeBuildsBefore=nativePrograms?nativePrograms->stats().pipelineBuilds:0;
        const auto nativeTexturesBefore=nativePrograms?nativePrograms->stats().imageUploads:0;
        const auto nativeBuffersBefore=nativePrograms?nativePrograms->stats().hostBufferAllocations:0;
        const uint32_t sceneSamples=out?kTaaFrames:1,obscuranceSteps=out?kSsdoFrames:1;
        uint32_t W = cam.width, H = cam.height;
        Conditions c = cond;
        c.camZ = cam.eye.z;
        c.region = urbanWeight(cam.eye.x, cam.eye.y, cam.eye.z);
        c.boxWeights = timecycle.boxWeights(tcBoxes, cam.eye.x, cam.eye.y, cam.eye.z, c);
        TimecycleFrame tf = timecycle.update(c);
        // fn_1c26750: the per-level overrides replace the frame's lod_mult_* (-1 keeps the timecycle value)
        for (int k = 0; k < 7; k++)
            if (c.lodMultOverride[k] != -1.0f) tf.kf[lodMultLevelVar[k]] = c.lodMultOverride[k];
        // fn_c580a0: per-level scales are the frame's multipliers when lod_mult >= 0.2, times the global LOD scale
        // (settings LodScale x fn_436fa0's FOV term, 1 in every peeked shot)
        std::array<float, 7> lodScale;
        for (int k = 0; k < 7; k++) lodScale[k] = tf.kf[lodMultVar] >= 0.2f ? tf.kf[lodMultLevelVar[k]] : 1.0f;
        LightingConstants L = lightingConstants(timecycle, tf, c);
        Globals g = globals(cam, L, W, H);
        streamer.beginFrame();
        cloudShadows(g, tf, c);
        ssdoConstants(g, tf, W, H);
        // No previous-view AO reprojection yet. A live frame cannot blend a cleared history into its one sample.
        if(!out)g.ssdoParams[2]=0;
        distantLightConstants(g, tf, cam.eye.z);
        skyConstants(g, L, tf);
        // fn_b22640's im_cbuffer; the occlusion radius limit is in units of 1 / screen width
        CoronaSettings coronaSettings = CoronaSettings::load(timecycle, tf);
        g.coronaParams = {coronaSettings.occlusionSizeScale, coronaSettings.occlusionSizeMax * 2.0f / static_cast<float>(cam.width),
                          std::clamp(coronaSettings.screenEdgeMinDistForFade, 0.0f, 1.0f), static_cast<float>(streamer.fxTexture(kFxCorona))};
        g.coronaBase = {coronaSettings.baseValue[0], coronaSettings.baseValue[1], coronaSettings.baseValue[2], 0.0f};
        Cascades cs = fitCascades(g, L.gDirectionalLight, tf.kf[shadowDistanceMultVar]);
        const ReflectionSize refl = reflectionSize(W, H);
        g.reflection = {static_cast<float>(refl.mips), 0.0f, 0.0f, 0.0f};
        StreamStats before = streamer.stats();

        // draw list: LOD walk, frustum cull, stream in what the frame uses
        std::vector<DrawData> draws;
        std::vector<TerrainData> terrains;
        std::vector<uint32_t> terrainOf(terrainMats.size(), kNoTex);
        auto frameTerrain = [&](uint32_t m) {
            if (terrainOf[m] == kNoTex) {
                TerrainData t = terrainMats[m];
                for (uint32_t* s : {&t.diffuse[0], &t.diffuse[1], &t.diffuse[2], &t.diffuse[3], &t.bump[0], &t.bump[1], &t.bump[2], &t.bump[3], &t.height[0],
                                    &t.height[1], &t.height[2], &t.height[3], &t.lookup})
                    if (*s != kNoTex) *s = streamer.texture(*s);
                terrainOf[m] = static_cast<uint32_t>(terrains.size());
                terrains.push_back(t);
            }
            return terrainOf[m];
        };
        // the material's DrawData fields with this frame's texture slots, built on its first use in the frame
        const uint64_t frameStamp = frameCount + 1;
        auto materialDraw = [&](uint32_t m) -> const DrawData& {
            if (matDrawFrame[m] != frameStamp) {
                const MatInfo& mat = mats[m];
                DrawData& dd = matDraw[m];
                dd = {};
                auto slot = [&](uint32_t t) { return t == kNoTex ? kNoTex : streamer.texture(t); };
                dd.diffuse = slot(mat.diffuse);
                dd.bump = slot(mat.bump);
                dd.spec = slot(mat.spec);
                dd.palette = slot(mat.palette);
                dd.detail = slot(mat.detail);
                std::memcpy(dd.detailSettings, mat.detailSettings, sizeof(dd.detailSettings));
                dd.flags = mat.flags;
                dd.alphaRef = mat.alphaRef;
                std::memcpy(dd.specParams, mat.specParams, sizeof(dd.specParams));
                std::memcpy(dd.specMask, mat.specMask, sizeof(dd.specMask));
                std::memcpy(dd.tree, mat.tree, sizeof(dd.tree));
                std::memcpy(dd.billboard, mat.billboard, sizeof(dd.billboard));
                std::memcpy(dd.billboardNormal, mat.billboardNormal, sizeof(dd.billboardNormal));
                dd.shadowFalloff = mat.shadowFalloff;
                dd.wetness = mat.wetness;
                if (mat.flags & DF::Terrain) dd.local = frameTerrain(mat.local);
                matDrawFrame[m] = frameStamp;
            }
            return matDraw[m];
        };
        std::vector<FurData> furs;
        std::vector<uint32_t> furOf(furMats.size(), kNoTex);
        auto frameFur = [&](uint32_t m) {
            if (furOf[m] == kNoTex) {
                FurData f = furMats[m];
                for (uint32_t& t : f.mask) t = streamer.texture(t);
                if (f.furMask != kNoTex) f.furMask = streamer.texture(f.furMask), f.diffuseHf = streamer.texture(f.diffuseHf);
                furOf[m] = static_cast<uint32_t>(furs.size());
                furs.push_back(f);
            }
            return furOf[m];
        };
        std::vector<VkDrawIndexedIndirectCommand> opaque, twoSided, billboard, decal, emissiveDecal;
        std::vector<std::pair<float, VkDrawIndexedIndirectCommand>> alpha;  // drawn back to front after the decals
        std::vector<VkDrawIndexedIndirectCommand> shadow[kCascades], shadowBillboard[kCascades];
        // reflection cube: every visible entity (the reflection phase's own LOD ranges are not located), opaque
        // programs with a reflection technique
        std::vector<VkDrawIndexedIndirectCommand> reflOpaque, reflTwoSided;
        auto visible = world.visibleEntities(cam.eye, lodScale);
        // fn_c79240: a time archetype (kind 1) exists during the hours whose bit is set in its time flags
        std::erase_if(visible, [&](const VisibleEntity& v) {
            const auto& a = world.archetypes[world.entities[v.entity].archetype];
            return a.kind == 1 && !((a.timeFlags >> c.hour) & 1u);
        });
        occlusion.build(cam);
        LightList lightList = sceneLights.build(world, visible, lodScale, cam.eye, c, {tf.kf[lightFalloffVar], tf.kf[lodlightRangeVar]},
                                                frustumPlanes(g), occlusion, coronaSettings);
        const std::vector<DeferredLight>& lights = lightList.lights;
        std::vector<CoronaQuad> coronas =
            coronaQuads(lightList.coronas, coronaSettings, cam.eye, {g.camForward[0], g.camForward[1], g.camForward[2]},
                        std::sqrt(g.camRight[0] * g.camRight[0] + g.camRight[1] * g.camRight[1] + g.camRight[2] * g.camRight[2]), cam.width);
        // the reflection cube centre: the camera position plus 0.1 m along its forward axis (fn_44a980); fn_44c220 queues
        // the corona draw (fn_b22620, view 3) per face, so each face has its own quads after the main view's
        Vec3 reflCentre{g.camPos[0] + 0.1f * g.camForward[0], g.camPos[1] + 0.1f * g.camForward[1], g.camPos[2] + 0.1f * g.camForward[2]};
        uint32_t reflCoronaFirst[7];
        const uint32_t mainCoronas = static_cast<uint32_t>(coronas.size());
        for (int f = 0; f < 6; f++) {
            reflCoronaFirst[f] = static_cast<uint32_t>(coronas.size());
            std::vector<CoronaQuad> q = coronaQuads(lightList.coronas, coronaSettings, reflCentre, kFaceAxes[f][2], 1.0f, static_cast<int>(refl.s));
            coronas.insert(coronas.end(), q.begin(), q.end());
        }
        reflCoronaFirst[6] = static_cast<uint32_t>(coronas.size());
        std::vector<DistantSprite> sprites = sceneLights.distantSprites(world, cam.eye, c, distantHours);
        std::vector<HatDraw> hats;
        std::vector<uint32_t> hatCounts;
        if (!c.hats.frags.empty()) hatDraws(cam.eye, c.hats, cloudHatSettings(cache.cloudhats, timecycle, tf, L, c), hats, hatCounts);
        uint64_t tris = 0;
        uint32_t drawnEntities = 0;
        for (const VisibleEntity& v : visible) {
            uint32_t ei = v.entity;
            const auto& e = world.entities[ei];
            const auto& a = world.archetypes[e.archetype];
            if (a.drawable == fmt::kNone) continue;
            const Mat34& em = world.matrices[ei];
            Vec3 c = em.apply({a.bsCentre[0], a.bsCentre[1], a.bsCentre[2]});
            float rad = a.bsRadius * std::max(e.scaleXY, e.scaleZ);
            bool inView = inFrustum(g, c, rad) && occlusion.entity(em, a);
            bool inCascade[kCascades];
            bool anyCascade = false;
            for (int i = 0; i < kCascades; i++) anyCascade |= inCascade[i] = cs.touches(i, c, rad);
            const auto& d = drawables[a.drawable];
            float dx = e.pos[0] - cam.eye.x, dy = e.pos[1] - cam.eye.y, dz = e.pos[2] - cam.eye.z;
            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            int lod = drawableLod(d, dist);
            if (lod < 0) continue;
            drawnEntities += inView;
            const std::vector<GeomPlace>& places = streamer.drawable(a.drawable, lod);
            size_t k = 0;
            for (uint32_t mi = d.modelStart[lod]; mi < d.modelStart[lod] + d.modelCount[lod]; mi++) {
                const auto& mo = models[mi];
                Mat34 m = em * Mat34::from(mo.xform);
                for (uint32_t gi = mo.geomStart; gi < mo.geomStart + mo.geomCount; gi++, k++) {
                    const auto& geo = geoms[gi];
                    const MatInfo& mat = mats[geo.material];
                    if (mat.cls == MatClass::Skip) continue;
                    bool drawView = inView && mat.cls != MatClass::ShadowProxy, drawShadow = anyCascade && mat.castsShadow;
                    bool drawCube = mat.cls == MatClass::Opaque && !(mat.flags & (DF::Billboard | DF::Fur | DF::EmissiveDecal));
                    if (!drawView && !drawShadow && !drawCube) continue;
                    DrawData dd = materialDraw(geo.material);
                    std::memcpy(dd.row, m.m.data(), sizeof(dd.row));
                    dd.flags |= std::min(e.tint, 255u) << 16;
                    if (mat.flags & DF::Fur) {
                        dd.local = frameFur(mat.local);
                        if (mat.flags & DF::FurMask) dd.uv2 = geomUv2.at(gi) - static_cast<uint32_t>(places[k].vertexOffset);
                        for (uint32_t layer = 0; layer < kFurLayers; layer++) {
                            opaque.push_back({geo.indexCount, 1, places[k].firstIndex, places[k].vertexOffset, static_cast<uint32_t>(draws.size())});
                            draws.push_back(dd);
                            draws.back().flags |= layer << 24;
                        }
                        tris += kFurLayers * geo.indexCount / 3;
                        continue;
                    }
                    VkDrawIndexedIndirectCommand cmd{geo.indexCount, 1, places[k].firstIndex, places[k].vertexOffset, static_cast<uint32_t>(draws.size())};
                    bool isBillboard = mat.flags & DF::Billboard;
                    if (drawView) {
                        if (mat.cls == MatClass::Alpha) alpha.push_back({dist, cmd});
                        else if (isBillboard) billboard.push_back(cmd);
                        else if (mat.flags & DF::EmissiveDecal) emissiveDecal.push_back(cmd);
                        else (mat.cls == MatClass::Decal ? decal : (mat.flags & DF::Tree) ? twoSided : opaque).push_back(cmd);
                        tris += geo.indexCount / 3;
                    }
                    if (drawShadow)
                        for (int i = 0; i < kCascades; i++)
                            if (inCascade[i]) (isBillboard ? shadowBillboard : shadow)[i].push_back(cmd);
                    if (drawCube) ((mat.flags & DF::Tree) ? reflTwoSided : reflOpaque).push_back(cmd);
                    draws.push_back(dd);
                }
            }
        }
        // world-space meshes: own vertex/index buffers, drawn directly after the indirect draws of the same pass
        std::vector<fmt::Vertex> dynVerts;
        std::vector<uint16_t> dynIdx;
        std::vector<VkDrawIndexedIndirectCommand> dynOpaque, dynDecal, dynShadow;
        for (const SkinnedMesh& sm : meshes) {
            const MatInfo& mat = mats[sm.material];
            if (mat.cls == MatClass::Skip) continue;
            DrawData dd = materialDraw(sm.material);
            Mat34 id = Mat34::identity();
            std::memcpy(dd.row, id.m.data(), sizeof(dd.row));
            VkDrawIndexedIndirectCommand cmd{static_cast<uint32_t>(sm.idx.size()), 1, static_cast<uint32_t>(dynIdx.size()),
                                             static_cast<int32_t>(dynVerts.size()), static_cast<uint32_t>(draws.size())};
            dynVerts.insert(dynVerts.end(), sm.verts.begin(), sm.verts.end());
            dynIdx.insert(dynIdx.end(), sm.idx.begin(), sm.idx.end());
            if (mat.cls != MatClass::ShadowProxy) (mat.cls == MatClass::Opaque ? dynOpaque : dynDecal).push_back(cmd);
            if (mat.castsShadow) dynShadow.push_back(cmd);
            tris += sm.idx.size() / 3;
            draws.push_back(dd);
        }
        streamer.endFrame();
        std::stable_sort(alpha.begin(), alpha.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        for (auto& [dist, cmd] : alpha) decal.push_back(cmd);

        // the slot's buffers were last read kFramesInFlight frames ago
        FrameSlot& slot = slots[frameCount++ % kFramesInFlight];
        VK(vkWaitForFences(ctx.dev, 1, &slot.done, VK_TRUE, UINT64_MAX));
        slot.nativeRecorded.clear();slot.nativeConeAssets.clear();
        auto& [frameSet, drawBuf, cmdBuf, dynVB, dynIB, lightBuf, spriteBuf, hatBuf, coronaBuf, terrainBuf, furBuf, cubeLightBuf, cb, done,nativeRecorded,nativeConeAssets] = slot;
        constexpr VkBufferUsageFlags SSBO = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        fill(drawBuf, SSBO, draws);
        const size_t cmdSize = sizeof(VkDrawIndexedIndirectCommand);
        std::vector<VkDrawIndexedIndirectCommand> allCmds;
        auto put = [&](const std::vector<VkDrawIndexedIndirectCommand>& l) {
            size_t first = allCmds.size();
            allCmds.insert(allCmds.end(), l.begin(), l.end());
            return first;
        };
        size_t opaqueFirst = put(opaque), twoSidedFirst = put(twoSided), billboardFirst = put(billboard), decalFirst = put(decal),
               emissiveDecalFirst = put(emissiveDecal);
        size_t shadowFirst[kCascades], shadowBillboardFirst[kCascades];
        for (int i = 0; i < kCascades; i++) shadowFirst[i] = put(shadow[i]), shadowBillboardFirst[i] = put(shadowBillboard[i]);
        size_t reflOpaqueFirst = put(reflOpaque), reflTwoSidedFirst = put(reflTwoSided);
        fill(cmdBuf, VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, allCmds);
        fill(dynVB, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, dynVerts);
        fill(dynIB, VK_BUFFER_USAGE_INDEX_BUFFER_BIT, dynIdx);
        fill(lightBuf, SSBO, lights);
        fill(spriteBuf, SSBO, sprites);
        fill(hatBuf, SSBO, hats);
        fill(coronaBuf, SSBO, coronas);
        fill(terrainBuf, SSBO, terrains);
        fill(furBuf, SSBO, furs);
        // the light count, then the records (deferred_cube's light buffer)
        reserve(cubeLightBuf, SSBO, 4 + std::max<size_t>(1, lightList.cube.size()) * sizeof(CubeLight));
        const uint32_t cubeLights = static_cast<uint32_t>(lightList.cube.size());
        std::memcpy(cubeLightBuf.mapped, &cubeLights, 4);
        std::memcpy(static_cast<char*>(cubeLightBuf.mapped) + 4, lightList.cube.data(), lightList.cube.size() * sizeof(CubeLight));
        VkDescriptorBufferInfo dbi{drawBuf.buf, 0, VK_WHOLE_SIZE}, lbi{lightBuf.buf, 0, VK_WHOLE_SIZE}, sbi{spriteBuf.buf, 0, VK_WHOLE_SIZE},
            hbi{hatBuf.buf, 0, VK_WHOLE_SIZE}, cbi{coronaBuf.buf, 0, VK_WHOLE_SIZE}, tbi{terrainBuf.buf, 0, VK_WHOLE_SIZE},
            fbi{furBuf.buf, 0, VK_WHOLE_SIZE}, clbi{cubeLightBuf.buf, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wd[8]{{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                                   {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET},
                                   {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        wd[0].dstSet = frameSet, wd[0].dstBinding = 1, wd[0].descriptorCount = 1, wd[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[0].pBufferInfo = &dbi;
        wd[1].dstSet = frameSet, wd[1].dstBinding = 5, wd[1].descriptorCount = 1, wd[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[1].pBufferInfo = &lbi;
        wd[2].dstSet = frameSet, wd[2].dstBinding = 6, wd[2].descriptorCount = 1, wd[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[2].pBufferInfo = &sbi;
        wd[3].dstSet = frameSet, wd[3].dstBinding = 10, wd[3].descriptorCount = 1, wd[3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[3].pBufferInfo = &hbi;
        wd[4].dstSet = frameSet, wd[4].dstBinding = 11, wd[4].descriptorCount = 1, wd[4].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[4].pBufferInfo = &cbi;
        wd[5].dstSet = frameSet, wd[5].dstBinding = 12, wd[5].descriptorCount = 1, wd[5].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[5].pBufferInfo = &tbi;
        wd[6].dstSet = frameSet, wd[6].dstBinding = 14, wd[6].descriptorCount = 1, wd[6].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[6].pBufferInfo = &fbi;
        wd[7].dstSet = frameSet, wd[7].dstBinding = 17, wd[7].descriptorCount = 1, wd[7].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd[7].pBufferInfo = &clbi;
        vkUpdateDescriptorSets(ctx.dev, 8, wd, 0, nullptr);

        if (tg.w != W || tg.h != H) createTargets(W, H);
        if(character)prepareNative(*character,cam,L,c,lights,refl,slot);
        for (Target* t : tg.all()) t->layout = VK_IMAGE_LAYOUT_UNDEFINED;
        auto& [gbuf, depth, hdr, ldr, bloom, ssdoDepth, ssdoPacked, ao, ssdoHistory, taaAcc, fogRays, reflCube, reflMap, reflGb, reflDepth] = tg.t;
        const uint32_t sw = W / kSsdoDivisor, sh = H / kSsdoDivisor;
        VkExtent2D bloomSize[kBloomTargets];
        for (uint32_t i = 0; i < kBloomTargets; i++) bloomSize[i] = {W >> kBloomShift[i], H >> kBloomShift[i]};
        VK(vkResetCommandBuffer(cb, 0));
        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VK(vkBeginCommandBuffer(cb, &begin));
        // the targets and the globals are shared by the frames in flight: this frame starts after the queue's earlier
        // work (the previous frame and the presenter's reads of the output image)
        VkMemoryBarrier2 fb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                            VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                            VK_ACCESS_2_MEMORY_READ_BIT | VK_ACCESS_2_MEMORY_WRITE_BIT};
        VkDependencyInfo fbd{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        fbd.memoryBarrierCount = 1;
        fbd.pMemoryBarriers = &fb;
        vkCmdPipelineBarrier2(cb, &fbd);
        vkCmdUpdateBuffer(cb, globalsBuf.buf, 0, sizeof(Globals), &g);
        vkCmdPipelineBarrier2(cb, &fbd);
        VkDescriptorSet sets[3] = {frameSet, streamer.textureSet(), targetSet};
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 3, sets, 0, nullptr);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, layout, 0, 3, sets, 0, nullptr);
        VkViewport vpt{0, 0, static_cast<float>(W), static_cast<float>(H), 0, 1};
        VkRect2D sc{{0, 0}, {W, H}};
        vkCmdSetViewport(cb, 0, 1, &vpt);
        vkCmdSetScissor(cb, 0, 1, &sc);
        const auto COLOR_OUT = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        const auto COLOR_W = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;
        const auto DEPTH_STAGES = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
        const auto DEPTH_RW = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT | VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
        const auto FRAG = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, COMPUTE = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT,
                   VERTEX = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT;
        const auto SAMPLED = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

        VkDeviceSize zero = 0;
        VkBuffer vb = streamer.vertexBuffer();
        vkCmdBindVertexBuffers(cb, 0, 1, &vb, &zero);
        vkCmdBindIndexBuffer(cb, streamer.indexBuffer(), 0, VK_INDEX_TYPE_UINT16);
        auto drawDyn = [&](const std::vector<VkDrawIndexedIndirectCommand>& l) {
            if (l.empty()) return;
            vkCmdBindVertexBuffers(cb, 0, 1, &dynVB.buf, &zero);
            vkCmdBindIndexBuffer(cb, dynIB.buf, 0, VK_INDEX_TYPE_UINT16);
            for (const auto& c : l) vkCmdDrawIndexed(cb, c.indexCount, 1, c.firstIndex, c.vertexOffset, c.firstInstance);
            vkCmdBindVertexBuffers(cb, 0, 1, &vb, &zero);
            vkCmdBindIndexBuffer(cb, streamer.indexBuffer(), 0, VK_INDEX_TYPE_UINT16);
        };
        auto drawList = [&](size_t first, const std::vector<VkDrawIndexedIndirectCommand>& l) {
            if (!l.empty()) vkCmdDrawIndexedIndirect(cb, cmdBuf.buf, first * cmdSize, static_cast<uint32_t>(l.size()), cmdSize);
        };

        auto borrowed=[](const vk::Image& image,VkImageLayout imageLayout) {
            return vk::Programs::Surface{image.img,image.view,VK_NULL_HANDLE,image.format,imageLayout,image.width,image.height};
        };
        auto restoreGta=[&] {
            vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_GRAPHICS,layout,0,3,sets,0,nullptr);
            vkCmdBindDescriptorSets(cb,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,3,sets,0,nullptr);
            vkCmdSetViewport(cb,0,1,&vpt);vkCmdSetScissor(cb,0,1,&sc);
            const VkDeviceSize offset=0;const auto vertices=streamer.vertexBuffer();
            vkCmdBindVertexBuffers(cb,0,1,&vertices,&offset);
            vkCmdBindIndexBuffer(cb,streamer.indexBuffer(),0,VK_INDEX_TYPE_UINT16);
        };

        // sun shadow atlas: one viewport per cascade
        Target atlas{shadowAtlas, VK_IMAGE_LAYOUT_UNDEFINED};
        layoutTo(cb, atlas, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, DEPTH_STAGES, DEPTH_RW);
        VkClearValue one{};
        one.depthStencil = {1.0f, 0};
        VkRenderingAttachmentInfo sa = attach(atlas, VK_ATTACHMENT_LOAD_OP_CLEAR, one);
        VkRenderingInfo sri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        sri.renderArea = {{0, 0}, {kShadowRes, kShadowRes * kCascades}};
        sri.layerCount = 1;
        sri.pDepthAttachment = &sa;
        vkCmdBeginRendering(cb, &sri);
        for (uint32_t i = 0; i < kCascades; i++) {
            VkViewport svp{0, static_cast<float>(i * kShadowRes), static_cast<float>(kShadowRes), static_cast<float>(kShadowRes), 0, 1};
            VkRect2D ssc{{0, static_cast<int32_t>(i * kShadowRes)}, {kShadowRes, kShadowRes}};
            vkCmdSetViewport(cb, 0, 1, &svp);
            vkCmdSetScissor(cb, 0, 1, &ssc);
            vkCmdPushConstants(cb, layout, kVertexCompute, 0, 4, &i);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pShadow);
            drawList(shadowFirst[i], shadow[i]);
            drawDyn(dynShadow);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pBillboardShadow);
            drawList(shadowBillboardFirst[i], shadowBillboard[i]);
        }
        vkCmdEndRendering(cb);
        uint32_t nativeShadowDraws=0;
        if(character) {
            auto nativeAtlas=borrowed(shadowAtlas,atlas.layout);
            const auto before=nativePrograms->stats();
            nativePrograms->beginBatch(cb);
            vk::skinHero(*nativePrograms,nativeFrame->skinProgram,*nativeHero,nativeInput,&nativeFrame->suit);
            Msm2ViewportSettings settings{.25f,10000};settings.temporalIndex=uint32_t(frameCount);
            const auto viewport=msm2Viewport(cam,previousCamera.value_or(cam),settings);
            for(uint32_t cascade=0;cascade<kCascades;++cascade) {
                std::array<float,16> projection;std::copy_n(g.shadowMat[cascade],16,projection.begin());
                nativeInput.globals=nativeScene->casterBindings(msm2ShadowViewport(viewport,projection));
                const VkRect2D region{{0,int32_t(cascade*kShadowRes)},{kShadowRes,kShadowRes}};
                // Match the atlas owner's existing GTA shadow raster state (graphics(sd)).
                nativeShadowDraws+=vk::drawHeroCasters(*nativePrograms,*nativeHero,nativeInput,*nativeFrame,
                                                      nativeAtlas,region,0,{{{1000.f,2.f}},true});
            }
            nativeRecorded.push_back(nativePrograms->endBatch());atlas.layout=nativeAtlas.layout;
            restoreGta();
            const auto after=nativePrograms->stats();
            if(after.imageReadbacks!=before.imageReadbacks || after.imageUploads!=before.imageUploads ||
               after.bufferReadbacks!=before.bufferReadbacks || after.submissions!=before.submissions)
                throw std::logic_error("native shadow caster left frame GPU batch");
        }
        layoutTo(cb, atlas, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, DEPTH_STAGES, DEPTH_RW, FRAG, SAMPLED);

        // PERLIN_NOISE_MAP for the sky clouds
        Target perlin{perlinMap, VK_IMAGE_LAYOUT_UNDEFINED};
        layoutTo(cb, perlin, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        VkRenderingAttachmentInfo pa = attach(perlin, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        VkRenderingInfo pri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        pri.renderArea = {{0, 0}, {kPerlinRes, kPerlinRes}};
        pri.layerCount = 1;
        pri.colorAttachmentCount = 1;
        pri.pColorAttachments = &pa;
        VkViewport pvp{0, 0, static_cast<float>(kPerlinRes), static_cast<float>(kPerlinRes), 0, 1};
        VkRect2D psc{{0, 0}, {kPerlinRes, kPerlinRes}};
        vkCmdSetViewport(cb, 0, 1, &pvp);
        vkCmdSetScissor(cb, 0, 1, &psc);
        vkCmdBeginRendering(cb, &pri);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pPerlin);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);
        layoutTo(cb, perlin, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);

        // Reflection map (fn_44d110): the sky into the cube at the eye with the reflection pass's sky constants
        // (fn_b75d00 pass 3: hdrIntensity and sky_sun_hdr times reflection_hdr_mult; fn_1c29910 likewise the fog
        // colours), then paraboloid level 0 and the mip blur. Level i > 0 uses n x n taps, n = 2a - 1 with
        // a = i + 5 - mips, at least 1 (a = i when mips < 6).
        auto uploadGlobals = [&](const Globals& v) {
            VkMemoryBarrier2 ub{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            ub.srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | FRAG, ub.dstStageMask = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
            ub.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            VkDependencyInfo ud{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            ud.memoryBarrierCount = 1;
            ud.pMemoryBarriers = &ub;
            vkCmdPipelineBarrier2(cb, &ud);
            vkCmdUpdateBuffer(cb, globalsBuf.buf, 0, sizeof(Globals), &v);
            ub = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | FRAG | COMPUTE, VK_ACCESS_2_UNIFORM_READ_BIT};
            vkCmdPipelineBarrier2(cb, &ud);
        };
        auto renderTo = [&](VkImageView view, VkImageLayout layout, uint32_t w, uint32_t h, VkPipeline p, uint32_t vertices,
                            VkAttachmentLoadOp load, uint32_t instances = 1, uint32_t firstInstance = 0) {
            VkRenderingAttachmentInfo a{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            a.imageView = view;
            a.imageLayout = layout;
            a.loadOp = load;
            a.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo r{VK_STRUCTURE_TYPE_RENDERING_INFO};
            r.renderArea = {{0, 0}, {w, h}};
            r.layerCount = 1;
            r.colorAttachmentCount = 1;
            r.pColorAttachments = &a;
            VkViewport v{0, 0, static_cast<float>(w), static_cast<float>(h), 0, 1};
            vkCmdSetViewport(cb, 0, 1, &v);
            vkCmdSetScissor(cb, 0, 1, &r.renderArea);
            vkCmdBeginRendering(cb, &r);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
            vkCmdDraw(cb, vertices, instances, 0, firstInstance);
            vkCmdEndRendering(cb);
        };
        Globals rg = g;
        float hdrMult = tf.kf[reflectionHdrMultVar];
        rg.skyParams[0] *= hdrMult;
        for (int i = 0; i < 3; i++) {
            rg.sunColorHdr[i] *= hdrMult;
            rg.globalFogColor[i] *= hdrMult, rg.globalFogColorE[i] *= hdrMult, rg.globalFogColorN[i] *= hdrMult, rg.globalFogColorMoon[i] *= hdrMult;
        }
        VkMemoryBarrier2 rb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, COLOR_OUT, COLOR_W, FRAG | COLOR_OUT, SAMPLED | COLOR_W};
        VkDependencyInfo rbd{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        rbd.memoryBarrierCount = 1;
        rbd.pMemoryBarriers = &rb;
        // the cube centre: the camera position plus 0.1 m along its forward axis (fn_44a980)
        rg.camPos[0] = reflCentre.x, rg.camPos[1] = reflCentre.y, rg.camPos[2] = reflCentre.z;
        layoutTo(cb, reflCube, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        for (uint32_t f = 0; f < 6; f++) {
            auto row = [&](Vec3 a) { return std::array<float, 4>{a.x, a.y, a.z, -(a.x * reflCentre.x + a.y * reflCentre.y + a.z * reflCentre.z)}; };
            std::array<float, 4> rows[4] = {row(kFaceAxes[f][0]), row(kFaceAxes[f][1]), {0, 0, 0, kNear}, row(kFaceAxes[f][2])};
            for (int i = 0; i < 4; i++)
                for (int j = 0; j < 4; j++) rg.viewProj[j * 4 + i] = rows[i][j];
            for (int i = 0; i < 3; i++) {
                const float* a[3] = {&kFaceAxes[f][0].x, &kFaceAxes[f][1].x, &kFaceAxes[f][2].x};
                rg.camRight[i] = a[0][i], rg.camUp[i] = -a[1][i], rg.camForward[i] = a[2][i];
            }
            uploadGlobals(rg);
            renderTo(tg.reflViews[f], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, refl.s, refl.s, pSkyCube, skyIndexCount, VK_ATTACHMENT_LOAD_OP_CLEAR);

            for (Target& t : reflGb) layoutTo(cb, t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG, SAMPLED, COLOR_OUT, COLOR_W);
            layoutTo(cb, reflDepth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VERTEX | FRAG, SAMPLED, DEPTH_STAGES, DEPTH_RW);
            VkRenderingAttachmentInfo rga[2] = {attach(reflGb[0], VK_ATTACHMENT_LOAD_OP_CLEAR), attach(reflGb[1], VK_ATTACHMENT_LOAD_OP_CLEAR)};
            VkRenderingAttachmentInfo rda = attach(reflDepth, VK_ATTACHMENT_LOAD_OP_CLEAR);
            VkRenderingInfo rgi{VK_STRUCTURE_TYPE_RENDERING_INFO};
            rgi.renderArea = {{0, 0}, {refl.s, refl.s}};
            rgi.layerCount = 1;
            rgi.colorAttachmentCount = 2;
            rgi.pColorAttachments = rga;
            rgi.pDepthAttachment = &rda;
            VkViewport rvp{0, 0, static_cast<float>(refl.s), static_cast<float>(refl.s), 0, 1};
            vkCmdSetViewport(cb, 0, 1, &rvp);
            vkCmdSetScissor(cb, 0, 1, &rgi.renderArea);
            vkCmdBeginRendering(cb, &rgi);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pReflectionGbuffer);
            drawList(reflOpaqueFirst, reflOpaque);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pReflectionGbufferTwoSided);
            drawList(reflTwoSidedFirst, reflTwoSided);
            vkCmdEndRendering(cb);
            for (Target& t : reflGb) layoutTo(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);
            layoutTo(cb, reflDepth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, DEPTH_STAGES, DEPTH_RW, VERTEX | FRAG, SAMPLED);

            vkCmdPipelineBarrier2(cb, &rbd);
            vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 16, 4, &f);
            renderTo(tg.reflViews[f], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, refl.s, refl.s, pReflectionLight, 3, VK_ATTACHMENT_LOAD_OP_LOAD);
            if (reflCoronaFirst[f + 1] > reflCoronaFirst[f]) {
                vkCmdPipelineBarrier2(cb, &rbd);
                renderTo(tg.reflViews[f], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, refl.s, refl.s, pReflectionCorona, 6, VK_ATTACHMENT_LOAD_OP_LOAD,
                         reflCoronaFirst[f + 1] - reflCoronaFirst[f], reflCoronaFirst[f]);
            }
        }
        uploadGlobals(g);
        layoutTo(cb, reflCube, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);
        layoutTo(cb, reflMap, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        for (uint32_t i = 0; i < refl.mips; i++) {
            if (i > 0) {
                int32_t a = refl.mips < 6 ? static_cast<int32_t>(i) : std::max(1, static_cast<int32_t>(i) + 5 - static_cast<int32_t>(refl.mips));
                struct {
                    float params[4];
                    uint32_t srcMip;
                } bp{{0.0f, static_cast<float>(2 * a - 1), 1.0f, static_cast<float>(1u << i) / static_cast<float>(2 * refl.s)}, i - 1};
                vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 16, sizeof(bp), &bp);
            }
            renderTo(tg.reflViews[6 + i], VK_IMAGE_LAYOUT_GENERAL, (refl.s * 2) >> i, refl.s >> i, i == 0 ? pReflectionParab : pReflectionBlur, 3,
                     VK_ATTACHMENT_LOAD_OP_CLEAR);
            vkCmdPipelineBarrier2(cb, &rbd);
        }
        vkCmdSetViewport(cb, 0, 1, &vpt);
        vkCmdSetScissor(cb, 0, 1, &sc);

        if(character) {
            auto reflection=borrowed(reflMap.img,reflMap.layout);
            nativePrograms->beginBatch(cb);
            nativeEnvironment->record(*nativePrograms,reflection);
            nativeLightLookup->record(*nativePrograms,nativeScene->bounds());
            nativeRecorded.push_back(nativePrograms->endBatch());
            reflMap.layout=reflection.layout;
            layoutTo(cb,reflMap,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT,
                     FRAG,SAMPLED);
            restoreGta();
        }
        uint32_t nativeDraws=0;

        // SSDO (fn_346e30): per frame the input downscale, directional obscurance, and the temporal upscale into the AO
        // target. Snapshots warm the static view to steady state; live frames record one step without history.
        const auto STORAGE_W = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT, STORAGE_RW = STORAGE_W | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
        auto computeDone = [&](VkPipelineStageFlags2 dst) {
            VkMemoryBarrier2 b{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            b.srcStageMask = COMPUTE | VK_PIPELINE_STAGE_2_CLEAR_BIT;
            b.srcAccessMask = STORAGE_W | VK_ACCESS_2_TRANSFER_WRITE_BIT;
            b.dstStageMask = dst;
            b.dstAccessMask = SAMPLED | STORAGE_RW;
            VkDependencyInfo d{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            d.memoryBarrierCount = 1;
            d.pMemoryBarriers = &b;
            vkCmdPipelineBarrier2(cb, &d);
        };
        for (Target* t : {&ssdoDepth, &ssdoPacked, &ao, &ssdoHistory[0], &ssdoHistory[1], &taaAcc})
            layoutTo(cb, *t, VK_IMAGE_LAYOUT_GENERAL, VK_PIPELINE_STAGE_2_NONE, 0, COMPUTE | VK_PIPELINE_STAGE_2_CLEAR_BIT, STORAGE_W | VK_ACCESS_2_TRANSFER_WRITE_BIT);
        // sky texels are not written by the DO pass; the upscale rejects them by their depth
        VkClearColorValue zeroColor{};
        VkImageSubresourceRange whole{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        for (Target* t : {&ssdoPacked, &ssdoHistory[0], &ssdoHistory[1], &taaAcc}) vkCmdClearColorImage(cb, t->img.img, VK_IMAGE_LAYOUT_GENERAL, &zeroColor, 1, &whole);
        uint32_t ssdoFrame = out?0:uint32_t(frameCount);
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = sc;
        ri.layerCount = 1;

        auto recordFogRays=[&] {
            layoutTo(cb, fogRays, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG, 0, COLOR_OUT, COLOR_W);
            VkRenderingAttachmentInfo fra = attach(fogRays, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
            VkRenderingInfo fri = ri;
            fri.colorAttachmentCount=1;fri.pDepthAttachment=nullptr;
            fri.renderArea = {{0, 0}, {W / 2, H / 2}};
            fri.pColorAttachments = &fra;
            VkViewport hvp{0, 0, static_cast<float>(W / 2), static_cast<float>(H / 2), 0, 1};
            vkCmdSetViewport(cb, 0, 1, &hvp);
            vkCmdSetScissor(cb, 0, 1, &fri.renderArea);
            vkCmdBeginRendering(cb, &fri);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pFogRays);
            vkCmdDraw(cb, 3, 1, 0, 0);
            vkCmdEndRendering(cb);
            vkCmdSetViewport(cb, 0, 1, &vpt);
            vkCmdSetScissor(cb, 0, 1, &sc);
            layoutTo(cb, fogRays, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);

        };

        // Snapshot jitter-cycle reconstruction (fn_300010) retains the static-view reference. Live presentation
        // reconstructs its single unjittered scene; this is not previous-frame temporal TAA.
        for (uint32_t k = 0; k < sceneSamples; k++) {
            float dx = out?2.0f * (radicalInverse(k + 1, 2) - 0.5f) / W:0;
            float dy = out?2.0f * (0.5f - radicalInverse(k + 1, 3)) / H:0;
            float vp[16], pp[4] = {g.projParams[0], g.projParams[1], dx, dy};
            std::memcpy(vp, g.viewProj, sizeof(vp));
            for (int j = 0; j < 4; j++) vp[j * 4] -= dx * vp[j * 4 + 3], vp[j * 4 + 1] -= dy * vp[j * 4 + 3];
            const auto SHADERS = VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT | FRAG | COMPUTE, TRANSFER = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
            VkMemoryBarrier2 ub{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            ub.srcStageMask = SHADERS, ub.dstStageMask = TRANSFER, ub.dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
            VkDependencyInfo ud{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            ud.memoryBarrierCount = 1;
            ud.pMemoryBarriers = &ub;
            vkCmdPipelineBarrier2(cb, &ud);
            vkCmdUpdateBuffer(cb, globalsBuf.buf, offsetof(Globals, viewProj), sizeof(vp), vp);
            vkCmdUpdateBuffer(cb, globalsBuf.buf, offsetof(Globals, projParams), sizeof(pp), pp);
            uint32_t frame[4] = {k + 1, 0, 0, 0};
            vkCmdUpdateBuffer(cb, globalsBuf.buf, offsetof(Globals, taaFrame), sizeof(frame), frame);
            ub = {VK_STRUCTURE_TYPE_MEMORY_BARRIER_2, nullptr, TRANSFER, VK_ACCESS_2_TRANSFER_WRITE_BIT, SHADERS, VK_ACCESS_2_UNIFORM_READ_BIT};
            vkCmdPipelineBarrier2(cb, &ud);

            // G-buffer: opaque, then decals and alpha
            for (auto& t : gbuf) layoutTo(cb, t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG | COMPUTE, 0, COLOR_OUT, COLOR_W);
            layoutTo(cb, depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, FRAG | COMPUTE, 0, DEPTH_STAGES, DEPTH_RW);
            VkClearValue gclear[4] = {};
            gclear[2].color = {{0, 0, 0.98f, 1}};  // no specular, shadow 1
            VkRenderingAttachmentInfo ga[4];
            for (int i = 0; i < 4; i++) ga[i] = attach(gbuf[i], VK_ATTACHMENT_LOAD_OP_CLEAR, gclear[i]);
            VkClearValue dclear{};
            dclear.depthStencil = {0.0f, 0};
            VkRenderingAttachmentInfo da = attach(depth, VK_ATTACHMENT_LOAD_OP_CLEAR, dclear);
            ri.colorAttachmentCount = 4;
            ri.pColorAttachments = ga;
            ri.pDepthAttachment = &da;
            vkCmdBeginRendering(cb, &ri);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pGbuffer);
            drawList(opaqueFirst, opaque);
            drawDyn(dynOpaque);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pGbufferTwoSided);
            drawList(twoSidedFirst, twoSided);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pBillboard);
            drawList(billboardFirst, billboard);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pDecal);
            drawList(decalFirst, decal);
            drawDyn(dynDecal);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pDecalEmissive);
            drawList(emissiveDecalFirst, emissiveDecal);
            vkCmdEndRendering(cb);

            // shadow resolve into GBuffer2.a
            layoutTo(cb, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, DEPTH_STAGES, DEPTH_RW, FRAG | COMPUTE, SAMPLED);
            layoutTo(cb, gbuf[2], VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, COLOR_OUT, COLOR_W, COLOR_OUT, COLOR_W);
            VkRenderingAttachmentInfo g2a = attach(gbuf[2], VK_ATTACHMENT_LOAD_OP_LOAD);
            ri.colorAttachmentCount = 1;
            ri.pColorAttachments = &g2a;
            ri.pDepthAttachment = nullptr;
            vkCmdBeginRendering(cb, &ri);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pShadowResolve);
            vkCmdDraw(cb, 3, 1, 0, 0);
            vkCmdEndRendering(cb);

            if(!character)recordFogRays();

            for (auto& t : gbuf) layoutTo(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG | COMPUTE, SAMPLED);

            for (uint32_t n = k == 0 ? obscuranceSteps - sceneSamples + 1 : 1; n; n--, ssdoFrame++) {
                uint32_t push[2] = {ssdoFrame & 15, ssdoFrame & 1};
                vkCmdPushConstants(cb, layout, kVertexCompute, 0, sizeof(push), push);
                computeDone(COMPUTE);
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pSsdoDownscale);
                vkCmdDispatch(cb, (sw + 7) / 8, (sh + 7) / 8, 1);
                computeDone(COMPUTE);
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pSsdo);
                vkCmdDispatch(cb, (sw + 7) / 8, (sh + 7) / 8, 1);
                computeDone(COMPUTE);
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pSsdoUpscale);
                vkCmdDispatch(cb, (W + 7) / 8, (H + 7) / 8, 1);
            }
            computeDone(FRAG);

            // sun, local lights, sky, fog and cloud hats into the HDR target
            layoutTo(cb, hdr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG | COMPUTE, 0, COLOR_OUT, COLOR_W);
            VkRenderingAttachmentInfo ha = attach(hdr, VK_ATTACHMENT_LOAD_OP_CLEAR);
            ri.pColorAttachments = &ha;
            vkCmdBeginRendering(cb, &ri);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pLighting);
            vkCmdDraw(cb, 3, 1, 0, 0);
            if (!lights.empty()) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pLight);
                vkCmdDraw(cb, 36, static_cast<uint32_t>(lights.size()), 0, 0);
            }
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pSky);
            vkCmdDraw(cb, skyIndexCount, 1, 0, 0);
            if (g.skyVariant[1] != 0.0f || g.skyVariant[0] != 0.0f) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pSkyDisc);
                if (g.skyVariant[1] != 0.0f) vkCmdDraw(cb, 264, 1, 0, 0);
                if (g.skyVariant[0] != 0.0f) vkCmdDraw(cb, 264, 1, 0, 1);
            }
            if(character) {
                vkCmdEndRendering(cb);
                auto worldHdr=borrowed(hdr.img,hdr.layout),worldDepth=borrowed(depth.img,depth.layout);
                auto nativeAo=borrowed(ao.img,ao.layout);nativeAo.view=nativeAoView;
                auto atlas=borrowed(shadowAtlas,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                auto cloud=borrowed(streamer.fxImage(kFxCloudNoise),VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
                Msm2ViewportSettings settings{.25f,10000};settings.jitter={dx,dy};
                settings.previousJitter={dx,dy};settings.temporalIndex=uint32_t(frameCount);
                const auto viewport=msm2Viewport(cam,previousCamera.value_or(cam),settings);
                nativeInput.globals=nativeScene->bindings(viewport,*nativeEnvironment,*nativeLightLookup,nativeAo,atlas,cloud);
                vk::HeroShadowFrame shadows{};
                std::memcpy(shadows.eye.data(),g.camPos,16);std::memcpy(shadows.right.data(),g.camRight,16);
                std::memcpy(shadows.up.data(),g.camUp,16);std::memcpy(shadows.forward.data(),g.camForward,16);
                std::memcpy(shadows.projection.data(),pp,16);std::memcpy(shadows.cascades.data(),g.shadowMat,256);
                std::memcpy(shadows.shadowParams.data(),g.shadowParams,16);
                std::memcpy(shadows.cloudParams.data(),&g.cloudShadowParams,16);
                std::memcpy(shadows.fogParams.data(),&g.fogShadowParams,16);
                const auto beforeNative=nativePrograms->stats();
                nativePrograms->beginBatch(cb);
                const auto drawn=vk::recordHeroFrame(*nativePrograms,*nativeHero,nativeInput,*nativeFrame,
                                                    shadows,atlas,cloud,worldHdr,worldDepth,true,nativeWebDraws,true);
                nativeRecorded.push_back(nativePrograms->endBatch());
                if(nativePrograms->stats().imageUploads!=beforeNative.imageUploads||
                   nativePrograms->stats().imageReadbacks!=beforeNative.imageReadbacks||
                   nativePrograms->stats().bufferReadbacks!=beforeNative.bufferReadbacks||
                   nativePrograms->stats().submissions!=beforeNative.submissions)
                    throw std::logic_error("native character frame performed a CPU image round trip or submission");
                if(k&&drawn!=nativeDraws)throw std::logic_error("native character TAA mesh count changed");
                nativeDraws=drawn;hdr.layout=worldHdr.layout;depth.layout=worldDepth.layout;ao.layout=nativeAo.layout;
                restoreGta();
                layoutTo(cb,ao,VK_IMAGE_LAYOUT_GENERAL,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,VK_ACCESS_2_MEMORY_READ_BIT,
                         COMPUTE,STORAGE_RW);
                layoutTo(cb,depth,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                         VK_ACCESS_2_MEMORY_WRITE_BIT,FRAG,SAMPLED);
                layoutTo(cb,hdr,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT,
                         VK_ACCESS_2_MEMORY_WRITE_BIT,COLOR_OUT,COLOR_W);
                recordFogRays();
                ha=attach(hdr,VK_ATTACHMENT_LOAD_OP_LOAD);ri.pColorAttachments=&ha;
                vkCmdBeginRendering(cb,&ri);
            }
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pFog);
            vkCmdDraw(cb, 3, 1, 0, 0);
            if (!hats.empty()) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pHat);
                for (uint32_t i = 0; i < hats.size(); i++) vkCmdDraw(cb, hatCounts[i], 1, 0, i);
            }
            if (!sprites.empty()) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pDistantLights);
                vkCmdDraw(cb, 6, static_cast<uint32_t>(sprites.size()), 0, 0);
            }
            if (mainCoronas > 0) {
                vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pCorona);
                vkCmdDraw(cb, 6, mainCoronas, 0, 0);
            }
            vkCmdEndRendering(cb);

            // exposure from the scene luminance (the TAA's tonemapped space and the composite), then the frame's TAA term
            layoutTo(cb, hdr, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, COMPUTE | FRAG, SAMPLED);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pExposure);
            vkCmdDispatch(cb, 1, 1, 1);
            VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
            mb.srcStageMask = COMPUTE;
            mb.srcAccessMask = STORAGE_W;
            mb.dstStageMask = COMPUTE | FRAG | VK_PIPELINE_STAGE_2_HOST_BIT;
            mb.dstAccessMask = STORAGE_RW | VK_ACCESS_2_HOST_READ_BIT;
            VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
            di.memoryBarrierCount = 1;
            di.pMemoryBarriers = &mb;
            vkCmdPipelineBarrier2(cb, &di);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pTaa);
            vkCmdDispatch(cb, (W + 7) / 8, (H + 7) / 8, 1);
            vkCmdPipelineBarrier2(cb, &di);
        }

        layoutTo(cb, hdr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG | COMPUTE, 0, COLOR_OUT, COLOR_W);
        VkRenderingAttachmentInfo ta = attach(hdr, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        ri.pColorAttachments = &ta;
        vkCmdBeginRendering(cb, &ri);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pTaaResolve);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);
        layoutTo(cb, hdr, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, COMPUTE | FRAG, SAMPLED);

        // bloom: bright pass, four blurred levels, each composite overwriting the next larger level (fn_2e99f0, fn_2d5d70)
        auto beginPost = [&](uint32_t dst, VkAttachmentLoadOp load) {
            Target& t = bloom[dst];
            layoutTo(cb, t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, FRAG | COLOR_OUT, COLOR_W, COLOR_OUT, COLOR_W);
            VkRenderingAttachmentInfo ba = attach(t, load);
            VkRenderingInfo bri{VK_STRUCTURE_TYPE_RENDERING_INFO};
            bri.renderArea = {{0, 0}, bloomSize[dst]};
            bri.layerCount = 1;
            bri.colorAttachmentCount = 1;
            bri.pColorAttachments = &ba;
            VkViewport bvp{0, 0, static_cast<float>(bloomSize[dst].width), static_cast<float>(bloomSize[dst].height), 0, 1};
            vkCmdSetViewport(cb, 0, 1, &bvp);
            vkCmdSetScissor(cb, 0, 1, &bri.renderArea);
            vkCmdBeginRendering(cb, &bri);
        };
        auto endPost = [&](uint32_t dst) {
            vkCmdEndRendering(cb);
            layoutTo(cb, bloom[dst], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);
        };
        auto postPass = [&](uint32_t dst, BloomPush bp, VkPipeline pipe, VkAttachmentLoadOp load) {
            beginPost(dst, load);
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipe);
            bp.texel[0] = 1.0f / cam.width, bp.texel[1] = 1.0f / cam.height;
            vkCmdPushConstants(cb, layout, VK_SHADER_STAGE_FRAGMENT_BIT, 16, sizeof(bp), &bp);
            vkCmdDraw(cb, 3, 1, 0, 0);
            endPost(dst);
        };
        auto bloomPass = [&](uint32_t dst, uint32_t src, uint32_t mode, float weight) {
            BloomPush bp{};
            bp.weight = weight, bp.src = src, bp.mode = mode;
            postPass(dst, bp, pBloom, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        };
        auto blur = [&](uint32_t level, uint32_t n) {
            for (uint32_t i = 0; i < n; i++) bloomPass(level + 1, level, 2, 0.0f), bloomPass(level, level + 1, 3, 0.0f);
        };
        bloomPass(kBloomBuffer, 0, 0, 0.0f);
        bloomPass(kBloomL0, kBloomBuffer, 1, 0.0f);
        blur(kBloomL0, 1);
        bloomPass(kBloomL1, kBloomL0, 1, 0.0f);
        blur(kBloomL1, 1);
        bloomPass(kBloomL2, kBloomL1, 1, 0.0f);
        blur(kBloomL2, 2);
        bloomPass(kBloomL3, kBloomL2, 1, 0.0f);
        blur(kBloomL3, 2);
        bloomPass(kBloomL2, kBloomL3, 4, timecycle.visual("bloom.blurblendmult.large"));
        bloomPass(kBloomL1, kBloomL2, 4, timecycle.visual("bloom.blurblendmult.med"));
        bloomPass(kBloomL0, kBloomL1, 4, timecycle.visual("bloom.blurblendmult.small"));
        blur(kBloomL0, 1);
        bloomPass(kBloomBuffer, kBloomL0, 4, timecycle.visual("bloom.blurblendmult.small"));

        // lens artefacts (fn_296960): each enabled ghost of lensartefacts.ymt adds into the cleared lens target, except a
        // streak ghost, which goes to its own target; per direction fn_29a660 blurs that down to 1/16 (Low 4, Med 16,
        // High 96 taps, each pass reading the previous) and adds each level into the next larger one, the last into the
        // lens target. Not ported (fatal): the paired PS_LensArtefactsCombined path (off in the live frame), streaks
        // from bloom levels 1..3, diagonal streaks, fade axis enums above 1.
        constexpr uint32_t kGhostSource[4] = {kBloomBuffer, kBloomL1, kBloomL2, kBloomL3};  // fn_2c9530 @0x2ca42e
        constexpr uint32_t kStreakTaps[3] = {4, 16, 96};
        beginPost(kLens, VK_ATTACHMENT_LOAD_OP_CLEAR);
        endPost(kLens);
        for (const fmt::LensArtefact& g : timecycle.lensArtefacts()) {
            if (!g.enabled) continue;
            if (g.buffer > 3 || g.fadeAxis > 1) fatal("lens artefact source level or fade axis not ported");
            BloomPush bp{};
            bp.src = kGhostSource[g.buffer], bp.mode = 5;
            bp.a = {g.scale[0], g.scale[1], g.offset[0], g.offset[1]};
            bp.b = {g.intensity, static_cast<float>(g.fadeAxis), g.fadeStart, g.fadeEnd};
            bp.c = {((g.argb >> 16) & 0xff) / 255.0f, ((g.argb >> 8) & 0xff) / 255.0f, (g.argb & 0xff) / 255.0f, 1.0f};
            if (g.streak == 4) {
                postPass(kLens, bp, pLensAdd, VK_ATTACHMENT_LOAD_OP_LOAD);
                continue;
            }
            if (g.buffer != 0 || g.streak > 1) fatal("lens streak from a smaller bloom level or diagonal not ported");
            postPass(kLensGhost, bp, pBloom, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
            for (float s : {-1.0f, 1.0f}) {  // fn_298b90: (-1, 0) and (1, 0), or (0, -1) and (0, 1)
                BloomPush sp{};
                sp.mode = 6, sp.b = bp.b, sp.c = bp.c;
                sp.a = g.streak == 0 ? Vec4f{s, 0.0f, 0.0f, 0.0f} : Vec4f{0.0f, s, 0.0f, 0.0f};
                for (uint32_t l = 0; l < 3; l++) {
                    sp.src = l == 0 ? kLensGhost : kStreak1 + l - 1, sp.taps = kStreakTaps[l];
                    postPass(kStreak1 + l, sp, pBloom, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
                }
                for (uint32_t l = 3; l-- > 0;) {
                    BloomPush cp{};
                    cp.weight = 1.0f, cp.src = kStreak1 + l, cp.mode = 4;
                    postPass(l == 0 ? kLens : kStreak1 + l - 1, cp, pLensAdd, VK_ATTACHMENT_LOAD_OP_LOAD);
                }
            }
        }
        vkCmdSetViewport(cb, 0, 1, &vpt);
        vkCmdSetScissor(cb, 0, 1, &sc);

        layoutTo(cb, ldr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        VkRenderingAttachmentInfo la = attach(ldr, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        ri.pColorAttachments = &la;
        vkCmdBeginRendering(cb, &ri);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pTonemap);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);

        if (out) {
            layoutTo(cb, ldr, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, COLOR_OUT, COLOR_W, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
            VkBufferImageCopy rc{};
            rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            rc.imageExtent = {W, H, 1};
            vkCmdCopyImageToBuffer(cb, ldr.img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, tg.readback.buf, 1, &rc);
        } else {
            layoutTo(cb, ldr, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);
        }
        VK(vkEndCommandBuffer(cb));
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cb;
        // Preparation can reject an invalid native snapshot. Keep the completed
        // fence signalled until there is actual work to submit, so retry remains safe.
        VK(vkResetFences(ctx.dev, 1, &slot.done));
        VK(vkQueueSubmit(ctx.queue, 1, &si, done));

        float ev = 0.0f, lum = 0.0f;
        if (out) {
            VK(vkWaitForFences(ctx.dev, 1, &done, VK_TRUE, UINT64_MAX));
            out->resize(size_t(W) * H * 3);
            const uint8_t* px = static_cast<const uint8_t*>(tg.readback.mapped);
            for (size_t i = 0; i < size_t(W) * H; i++) std::memcpy(&(*out)[i * 3], &px[i * 4], 3);
            const float* ex = static_cast<const float*>(exposureBuf.mapped);
            ev = ex[1], lum = ex[3];
        }

        StreamStats after = streamer.stats();
        previousCamera=cam;
        lastStats={drawnEntities,
                static_cast<uint32_t>(draws.size()),
                static_cast<uint32_t>(decal.size()),
                static_cast<uint32_t>(tris),
                ev,
                lum,
                after.vertexBytes + after.indexBytes + after.textureBytes,
                after.loadedBytes - before.loadedBytes,
                after.drawableEvictions,
                after.textureEvictions,
                lightList.entity,
                lightList.lod[0] + lightList.lod[1] + lightList.lod[2],
                static_cast<uint32_t>(sprites.size()),
                lightList.entityCoronas,
                static_cast<uint32_t>(lightList.coronas.size()) - lightList.entityCoronas,
                mainCoronas,nativeDraws,
                (nativePrograms?nativePrograms->stats().pipelineBuilds:0)-nativeBuildsBefore,
                (nativePrograms?nativePrograms->stats().imageUploads:0)-nativeTexturesBefore,
                (nativePrograms?nativePrograms->stats().hostBufferAllocations:0)-nativeBuffersBefore,
                sceneSamples,obscuranceSteps,character?uint32_t(nativeWebDraws.size())-nativeConeDraws:0,
                character?nativeWebRebuilds:0,character?nativeWebHistoryDraws:0,character?nativeConeDraws:0,nativeShadowDraws,
                uint32_t(nativeSuits.size()),uint32_t(character&&nativeSuitCacheHit)};
        return lastStats;
    }
};

Renderer::Renderer(const Cache& cache, const std::unordered_set<std::string>& ipl,
                   const std::vector<const char*>& instanceExtensions,const std::string& msm2Dir,const RenderDevice* sharedDevice)
    : impl_(std::make_unique<Impl>(cache, ipl, instanceExtensions,msm2Dir,sharedDevice)) {}
Renderer::~Renderer() = default;
RenderDevice Renderer::device() const {
    const vk::Context& c = impl_->ctx;
    return {c.instance,c.phys,c.dev,c.queueFamily,c.conservativeRasterization,c.nullDescriptor,c.customBorderColorWithoutFormat};
}
uint64_t Renderer::present(const Camera& cam, const Conditions& cond, std::span<const SkinnedMesh> meshes,
                           const NativeCharacter* character) {
    impl_->render(cam, cond, nullptr, meshes,character);
    return reinterpret_cast<uint64_t>(impl_->tg.t.ldr.img.img);
}
const RenderStats& Renderer::lastStats() const { return impl_->lastStats; }
RenderStats Renderer::render(const Camera& cam, const Conditions& cond, std::vector<uint8_t>& rgb,
                            std::span<const SkinnedMesh> meshes,const NativeCharacter* character) {
    return impl_->render(cam, cond, &rgb, meshes,character);
}
RenderStats Renderer::render(const Camera& cam, const Conditions& cond, const std::string& png) { return render(cam, cond, png, {}); }
RenderStats Renderer::render(const Camera& cam, const Conditions& cond, const std::string& png,
                            std::span<const SkinnedMesh> meshes,const NativeCharacter* character) {
    std::vector<uint8_t> rgb;
    const RenderStats st = render(cam, cond, rgb, meshes,character);
    if (!stbi_write_png(png.c_str(), cam.width, cam.height, 3, rgb.data(), cam.width * 3)) fatal("cannot write " + png);
    return st;
}

}  // namespace tse
