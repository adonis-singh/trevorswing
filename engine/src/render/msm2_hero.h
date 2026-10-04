// MSM2's suit assets and draw records, independent of a graphics API. Source layouts: 0x2b22030 (GPU subset),
// CS_ModelSkinning (records), and graph G-buffer VS/PS (scene/material records); docs/re/webline-render.md.
#pragma once

#include <array>
#include <span>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "msm2/assets.h"
#include "msm2/suits.h"
#include "msm2/pose.h"
#include "msm2/webmesh_tube.h"

namespace tse {

using Msm2Matrix = std::array<float, 16>;  // row-vector, MSM2 Y-up, metres
struct Camera;
struct DeferredLight;
struct LightingConstants;
struct Conditions;
struct Msm2ViewportSettings {
    float nearClip, farClip;
    std::array<float,2> jitter{}, previousJitter{};  // NDC offsets used by the GTA world frame
    uint32_t miscFlags = 0, temporalIndex = 0;
    float frameRandom = 0, viewRandom = 0;
};
// Camera bridge to GlobalViewportCBuffer (608 B): camera-relative projection, positive view depth,
// GTA reversed-Z infinite perspective and {GTA x,z,-y} -> MSM2 world axes. No graphics API dependency.
std::array<uint32_t,152> msm2Viewport(const Camera& camera, const Camera& previous,
                                    const Msm2ViewportSettings& settings);
// GTA atlas world-to-clip matrix in its column-major GTA axes. Preserve native viewport metadata/origins;
// replace current/prior clip matrices with the same shadow projection in MSM2 camera-relative axes.
std::array<uint32_t,152> msm2ShadowViewport(std::array<uint32_t,152> viewport,
                                          const std::array<float,16>& gtaWorldToClip);

// SkinSSSCBuffer setup 2ab739f..2ab740f: reciprocal mask dimensions, half reciprocal camera projection.
std::array<uint32_t,4> msm2SkinKernel(int32_t width,int32_t height,std::array<float,2> viewToScreen);

// Fur batch 2b08850: b4/b2 numeric writes and VS/count selection. The first0x24
// bytes are the placed authored nine words; +24/+28 are actual runtime wind controls.
struct Msm2FurGpu {
    std::array<uint32_t,8> model{},material{};
    int64_t instances=0;
    bool windShader=false;
};
// Preserves b2's final eight bytes, which the native writer does not initialize.
void msm2FurGpu(Msm2FurGpu& output,std::span<const uint8_t> placedFur,float drawLayers,
               uint32_t drawLengthBits,float viewWindScale);

// Whole2ae02d0 after its thread-safe name initialization: copy native0x50 base,
// then apply each resolved parameter block's scalar and texture entries in order.
// Empty blocks mean native null. Each raw block owns its internal offset/count
// records; texture identities remain caller-owned and are copied without lookup.
void msm2FurParameters(std::span<uint8_t> output,std::span<const uint8_t> base,
                       std::span<const uint8_t> first,std::span<const uint8_t> second,uint32_t subsetId);
struct Msm2DrawPrefixInput {
    std::span<const uint8_t> material,subset,object; // placed material6c/70,ModelSubsetData10,SceneObject90
    uint32_t objectIndex,flags; // collector+168 override(UINT32_MAX inherits object90),resolved native EBX flags
    std::array<float,4> alpha; // actual XMM10/XMM8/XMM11/XMM9 at2b4613d, supplied by the parent
};
// Native2b4613d..1f3: four-word MatDraw prefix, including ordered source reads,
// sign-bit and CVTT4096 alpha packing. Preserves output tails and source aliases.
void msm2DrawPrefix(std::span<uint8_t> output,const Msm2DrawPrefixInput& input);

struct Msm2FurLodSettings {
    bool adaptive;
    float value250,value230,value238,value23C,value700,value334; // native globals 9f5c000 + offset
    static Msm2FurLodSettings Defaults();
};
struct Msm2FurLodInput {
    // Resolved native source records of 2b49710; no pointer lookup or guessed scene state.
    std::span<const uint8_t> fur,subset,material,object,view,viewActor;
    float scaleOverride;
    bool singleLayer;
    const Msm2FurLodSettings* settings;
};
// Original 2b49710..2b498c9 plus 2c92540/2b4b370/2b597e0: actual view/scale/distance LoD.
// Returns raw entry +70 layer count and +74 draw length, before the pass-0x25 queue append.
std::array<uint32_t,2> msm2FurLod(const Msm2FurLodInput& input);
struct Msm2FurCollectorFrame {
    std::span<uint8_t> arena; // unconsumed head/end range of native frame context+240
    std::span<const uint8_t> templates; // current0x70-byte mesh template and remaining entries
    uint32_t flags; // native frame context+350, retained across queues
};
struct Msm2FurCollectorInput {
    Msm2FurLodInput lod; // fur is the resolved material+58, not an authored layer-count substitute
    std::span<const uint8_t> firstParameters,secondParameters; // resolved collector+88/+80
    uint32_t subsetId; // separate16B resource descriptor+8; not the ModelSubsetData LoD record
    uint64_t sortKey;
};
struct Msm2FurCollectorServices {
    // Native2c66940 overflow service. Its optional override allocation may be null;
    // primary entry allocation must succeed. Returned storage stays owned until the frame fence.
    virtual std::span<uint8_t> overflow(uint32_t bytes)=0;
    // Native2c71da0 queue; entry and its placed-fur pointer borrow frame storage.
    virtual void enqueue(uint32_t pass,uint64_t key,std::span<uint8_t> entry)=0;
    virtual ~Msm2FurCollectorServices()=default;
};
// Only the fur branch2b4961e..49902, after the real parent resolves its sources.
// Copies0x70 bytes into0x80 storage, applies native parameters/LoD and queues pass25.
// Advances the template cursor even for non-fur; does not port the rest of2b45460.
std::span<uint8_t> msm2CollectFur(Msm2FurCollectorFrame& frame,const Msm2FurCollectorInput& input,
                                 Msm2FurCollectorServices& services);
// TextureDefaultsInit 2d9ebd9..2d9ee81: original local default RNG, 32 128x128 layers and four mips.
msm2::assets::Texture msm2FurLayerMap();

// Fixed-state choices in 2b08850: retained mesh entry +2e/+37 supplies the optional
// stencil mode/reference. Indices address 2c88630's native state tables.
struct Msm2FurState { uint32_t blend,raster,depth,stencilReference; };
Msm2FurState msm2FurState(std::span<const uint8_t> entry,std::span<const uint8_t> material,
                         bool forceDoubleSided);
struct Msm2FixedStates {
    // Complete installed2c88630 blend/raster/depth tables, indexed by native state identity.
    std::array<std::array<uint32_t,66>,24> blend;
    std::array<std::array<uint32_t,12>,25> raster;
    std::array<std::array<uint32_t,13>,39> depth;
    std::array<std::array<uint32_t,13>,9> samplers; // 2c884a0's native default sampler table
    explicit Msm2FixedStates(const std::string& gameDir,bool conservativeRasterization=true);
};
// Authored texture-header setup2d984e5..598 followed by2d9ad70's primary and four
// quality descriptors, including native streamed bias and resource-kind anisotropy.
std::array<std::array<uint32_t,13>,5> msm2TextureSamplers(std::span<const uint8_t> textureHeader);
// D3D11Device shim2cd43e0 preserves GetDesc's retained words but decodes its >25
// streamed-bias marker by subtracting50 before the actual D3D12 CreateSampler call.
std::array<uint32_t,13> msm2DeviceSampler(std::array<uint32_t,13> retainedDescriptor);

// Global noise t107, skin profiles t88 and default BRDF t63. The textures come from installed assets;
// TextureDefaultsInit 0x2d9f630 assembles BRDF layers from installed PE data. No graphics API dependency.
struct Msm2LightingLookups {
    msm2::assets::Texture noise,skinProfiles,brdf;
    Msm2LightingLookups(const msm2::assets::Archives& archives,const std::string& gameDir);
};

// Native GlobalWorldCB writer 0x2c62bc0. Source views are native placed scene data, with pointer references
// resolved by the caller. Empty optional spans mean native null; output preserves fields the writer does not set.
struct Msm2WorldGpuSettings {
    float value638, value4D0, value6A8, glossInterval, glossThreshold, value1AC;
    float value6B0, value6A0, value6A4, value46C, value470, value474;
    uint32_t frameIndex,performanceMode,terrainQuadsPerMeter;
    bool forceFastSsr,hdrEnabled;
    float hdrValue2910,hdrValue2918;
    // Reflection defaults 2fec560 -> 2ff2370 (RenderSettingsUser) and 2fec590 (RayTracingSettings).
    // Frame/performance/HDR fields start unset; the scene supplies its live state.
    static Msm2WorldGpuSettings Defaults();
};
struct Msm2WorldGpuInput {
    std::span<const uint8_t> context; // RenderContext offsets +0xb4..+0x11d8
    std::span<const uint8_t> view,targets,atmosphere,shadow,cloud,lightLookup,rtProbes,wind; // explicit resolved optional views
    uint32_t rippleBlockerId = UINT32_MAX;
    struct Cascade { std::array<float,4> scale,bias,clamp; };
    std::span<const Cascade> cascades; // 0x2a89f50 results in native shadow cascade order
    std::array<float,3> debugRayOrigin{};float debugRayExtent=0; // debug 0x2c39170 result; normal 0x2c49980 math is native
    const Msm2WorldGpuSettings* settings;
};
void msm2WorldGpu(std::array<uint32_t,296>& output,const Msm2WorldGpuInput& input);

// LightGpu numeric writer 2aae630, for native point/spot/capsule entries without optional volumes.
// Input is the resolved 0x158-byte LightLookup entry; clip/gobo/shadow/projector entries are rejected.
// Light index placement belongs to the lookup owner, outside this 128-byte shader-record calculation.
std::array<uint32_t,32> msm2UnshadowedLightGpu(std::span<const uint8_t> light,float zBinScale);

// Cross-engine emitter bridge: real GTA positions/cones/capsules/linear colours, evaluated by MSM2's own BRDF
// and attenuation. A GTA culling plane needs a native clip volume and is explicitly rejected for now.
std::array<uint8_t,0x158> msm2GtaLightEntry(const DeferredLight& light,float hdrScale);
// Conservative half-open 8x8 tile rectangle from the scene light's world bounds, including TAA edge padding.
std::array<uint32_t,4> msm2GtaLightBounds(const DeferredLight& light,const Camera& camera);
// Native world writer fed by the actual GTA key light, camera, wetness, clock and output HDR scale. Optional
// Manhattan grids/probes/volumes are absent; the scene supplies its converted GTA environment and light lookup.
std::array<uint32_t,296> msm2GtaWorld(const LightingConstants& lighting,const Camera& camera,
                                    const Conditions& conditions,uint32_t frame,uint32_t lightCount,float deltaTime);

// MaterialManager's placed material (256 B) and graph passes (0x280 B each), read by 0x2ae7140.
// BRDF words are the first 64 B of +0xd8, after 0x2ae6f70 merges graph defaults with the material mask.
struct Msm2MaterialGpuInput {
    uint64_t flags = 0, graphFlags = 0;
    uint32_t runtimeFlags = 0, valueE0 = 0;
    float value70 = 1, value74 = 0, value78 = 0;
    uint8_t valueB8 = 0, fadeStart = 0, fadeEnd = 0;
    int16_t valueF4 = 0;
    struct Pass { uint64_t flags; float value44, value48; };
    std::vector<Pass> passes;
    const std::array<uint32_t, 16>* brdf = nullptr;
};
// The 96-byte MaterialGpu record sent by CS_MaterialRegistry. No graphics API or diagnostic defaults.
std::array<uint32_t, 24> msm2MaterialGpu(const Msm2MaterialGpuInput& input);
// Render material configuration globals at c144158/170/174/178/1d8/1dc, supplied by the scene.
struct Msm2MaterialSettings {
    float value158, value170, value174, value178, value1D8, value1DC;
    // Native reflection initializers 2fec860/2feca60/2fec590; scene configuration can override these.
    static Msm2MaterialSettings Defaults();
};
// Asset initialization (0x2ae5dc0), relevant ready-graph fields (0x2ae5160), and BRDF mask merge (0x2ae6f70).
std::array<uint32_t, 24> msm2MaterialGpu(const msm2::assets::Material& asset, const Msm2MaterialSettings& settings);

// Native material shadow pass 2ae8830(pass4), including 2ae8150/2ae7ef0/2ae80b0.
// Each source is an actual placed 0x280-byte graph pass; program/state handles remain caller-owned identities.
struct Msm2ShadowPassGpu {
    // 2c64e90 binds VS/HS/DS/GS, then IA input-layout index (low32) and
    // primitive topology (high32): 4 triangle list or 35 three-point patch.
    std::array<uint64_t,5> pipeline;
    uint64_t pixelState;
    uint32_t resourceMask; // native t32/t33 writes, in that order; actual source views are required by the caller
    uint32_t displacementBits;
};
Msm2ShadowPassGpu msm2ShadowPassGpu(std::span<const uint8_t> passes,uint32_t passIndex,uint32_t renderMode);
struct Msm2ShadowProgram {
    uint64_t flags;
    uint32_t resources;
    std::vector<uint32_t> vs,ps,ds;
};
// Native graph slots11/12/13, with the installed 2aef9b8 VS default. An empty PS stays absent.
Msm2ShadowProgram msm2ShadowProgram(const msm2::assets::Archives& archives,const std::string& graph,
                                   const std::string& install,const std::string& cache,uint32_t passIndex=0);
// Whole2ae81c0's graphless pass4: actual installed default VS/PS identities,
// triangle topology and no extra material resources. Ready graphs use their own path.
Msm2ShadowPassGpu msm2GraphlessCasterPass(uint32_t runtimeFlags,bool forceDefault,
                                        uint64_t vertexState,uint64_t pixelState);
Msm2ShadowProgram msm2GraphlessCasterProgram(const std::string& install,const std::string& cache);
struct Msm2VoxelPassGpu {
    std::array<uint64_t,5> pipeline; // VS/HS/DS/GS/input-layout+triangle topology
    uint64_t pixelState;
    std::span<const uint8_t> textureView; // actual borrowed16B view at selected texture+40
};
struct Msm2VoxelPassInput {
    uint32_t runtimeFlags;
    bool forceDefault;
    std::span<const uint8_t> primaryTexture;
    std::optional<std::span<const uint8_t>> overrideTexture;
    std::span<const uint8_t> defaultTexture;
    std::array<uint64_t,3> programStates; // actual native VS/GS/PS identities
};
//2ae81c0 graphless pass3: native default programs and primary t0 view selection.
// The caller retains every program/view owner through the submitted frame fence.
Msm2VoxelPassGpu msm2GraphlessVoxelPass(const Msm2VoxelPassInput& input);
struct Msm2VoxelProgram {std::vector<uint32_t> vs,gs,ps;};
// Installed initializers276df0/271a80/2731c0, without a diagnostic PS replacement.
Msm2VoxelProgram msm2GraphlessVoxelProgram(const std::string& install,const std::string& cache);
// Numeric2ae7e34..ebc of2ae7db0 copies each native16B ModelCaster entry in order, after its
// shader-type5 source-bit write. Entry spans are borrowed and may alias output.
// Return the actual allocator binding flags after its alignment-service query.
uint32_t msm2CasterEntries(std::span<uint8_t> output,std::span<const std::span<uint8_t>> entries,
                           uint8_t graphShaderType,uint32_t bindingFlags,bool aligned);
struct Msm2CasterServices {
    // Actual2dd61e0 uses the first entry's extended Fx state and the material.
    // This service owns those resolved sources; the prefix copy cannot replace it.
    virtual void bindFx(std::span<uint8_t> firstEntry,uint32_t bindingFlags)=0;
    virtual bool aligned()=0;
    virtual std::span<uint8_t> uniform(uint32_t bytes,uint32_t slot,uint32_t flags,uint32_t stages)=0;
    virtual void raster(uint32_t index)=0;
    virtual void cacheBlend(uint32_t index)=0;
    virtual void blend(uint32_t index,const std::array<uint32_t,4>& factor,uint32_t mask)=0;
    virtual ~Msm2CasterServices()=default;
};
// Whole2ae7db0 orchestration: entryModes2..5 require Fx,0/1 have shader-type2
// extra-clear; others go directly to the prefix copy. firstEntry is the pointer
// list's first slot even when count is zero. These are NOT the shader pipeline pass.
void msm2BindCasterEntries(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> firstEntry,
                           uint8_t graphShaderType,uint32_t bindingFlags,Msm2CasterServices& services,
                           uint32_t entryMode);
struct Msm2CasterState {uint32_t raster,blend;};
//2aea600's installed5d43f80/90 raster choices and special blend24 material/entry
// classification. The caller binds these native identities and caches blend.
Msm2CasterState msm2CasterState(std::span<const uint8_t> firstEntry,std::span<const uint8_t> material,
                               bool forceDoubleSided,uint32_t renderMode);
struct Msm2CasterFxInput {
    std::span<const uint8_t> firstEntry,material,firstBuffer,secondBuffer;
    uint32_t renderMode,modeValue4CC; //actual c0b177c/c1444cc, raw bits
};
// Whole2dd61e0's b11 numeric writer; retains unwritten bytes and copies resolved
// buffer registry IDs only when the native entry's extra-view pointer is present.
void msm2CasterFx(std::span<uint8_t> output,const Msm2CasterFxInput& input);
void msm2BindCasterFx(const Msm2CasterFxInput& input,uint32_t bindingFlags,bool extended,
                      Msm2CasterServices& services);
// Whole2ae8f20's graphless pipeline-pass4 branch, with explicit separate R8
// entry mode. Ready graphs require their own caller. Returns native null pass.
uint64_t msm2BindGraphlessCaster(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> firstEntry,
                                 std::span<const uint8_t> material,uint8_t graphShaderType,uint32_t entryMode,
                                 bool forceDefault,bool forceDoubleSided,uint32_t renderMode,Msm2CasterServices& services);
struct Msm2VoxelServices: Msm2CasterServices {
    // Native2aea880 binds depth table index1 with stencil reference255.
    virtual void depth(uint32_t index,uint32_t stencilReference)=0;
};
// Whole2aea880: snapshot the first entry header before state callbacks, write b8
// in native order, then reuse2ae7db0. Actual source spans and GPU services are required.
void msm2BindVoxelMaterial(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> firstEntry,
                           uint8_t graphShaderType,uint32_t entryMode,uint32_t bindingFlags,Msm2VoxelServices& services);
//2ae8f20's graphless pipeline-pass3 caller selects binding flags0x11 and returns null.
uint64_t msm2BindGraphlessVoxel(std::span<const std::span<uint8_t>> entries,std::span<uint8_t> firstEntry,
                                std::span<const uint8_t> material,uint8_t graphShaderType,uint32_t entryMode,
                                bool forceDefault,Msm2VoxelServices& services);
struct Msm2FurVoxelServices {
    // Required2b08dc0 boundaries: resolved placed sources and actual device/cache operations.
    virtual void clearMaterial()=0; // bd56460=0 before2cc5990 marker
    virtual void begin()=0;
    virtual std::span<const uint8_t> material(uint64_t handle)=0; // entry+48, captured before callbacks
    virtual void select(std::span<const uint8_t> material)=0; //2ae81c0(pass3,0,0)
    virtual void baseMapPixel()=0; // actual c0ba9d4 PS_BaseMapMaterialVoxel
    virtual bool bufferReady(uint64_t handle)=0; //2b3e450 streaming/device service
    virtual uint32_t bufferIndex(uint64_t handle)=0;
    virtual std::span<const uint8_t> baseMapView(uint64_t furHandle)=0; // fur+30 texture, view+40
    virtual void texture(std::span<const uint8_t> view)=0; // t0,16B; empty is native cleanup unbind
    virtual void bind(std::span<const uint8_t> material,std::span<uint8_t> entry)=0; //2ae8f20(pass3,mode0,count1)
    virtual std::array<uint32_t,2> subsetRange()=0; //9f167a8/9f16790, reread after bind
    virtual std::optional<std::span<const uint8_t>> subset(uint32_t index)=0; // native16B descriptor or actual null
    virtual void draw(uint32_t count,uint32_t instances,uint32_t firstIndex,int32_t baseVertex,uint32_t firstInstance)=0;
    virtual void flush()=0; //2c64680, only after a draw
    virtual void clearPass()=0; //29785f0(ctx,0,0,0,ff)
    virtual void end()=0; //2ae7b60: null pipeline then material reset
    virtual ~Msm2FurVoxelServices()=default;
};
// Complete2b08dc0. Entries borrow actual pointer-list sources; no Actor, buffer,
// material, descriptor or environment state is inferred. Signed nonpositive counts still clean up.
void msm2FurVoxelize(std::span<const std::span<uint8_t>> entries,int32_t count,Msm2FurVoxelServices& services);
struct Msm2BufferWaitState {
    std::span<const uint64_t> fences; //actual bd56528 table
    uint32_t count;uint64_t owner; //actual bd56538/9f16be0
};
struct Msm2BufferReadyServices {
    virtual Msm2BufferWaitState waitState()=0;
    virtual void wait(uint64_t fence,uint32_t count,uint64_t owner)=0; //2ccb310
    virtual void progress()=0; //3083450 native20-pause progress boundary
    virtual std::span<const uint8_t> allocation(uint64_t handle)=0; //buffer+8 owner's block count+4
    virtual void copy(uint32_t destinationOffset,int32_t sourceOffset,uint32_t bytes)=0; //2c901e0
    virtual ~Msm2BufferReadyServices()=default;
};
//Complete2b3e450: actual buffer/streaming flags stay borrowed and are reread after
// required waits. Native immediate2c7dd60 exits through literal-false2c836a0.
// No completion, allocation, fence or device source is invented.
bool msm2BufferReady(std::span<uint8_t> buffer,Msm2BufferReadyServices& services);
struct Msm2BufferCopyGpu {uint64_t resource,source;std::array<uint32_t,6> box;};
//Complete2c901e0 packet: native resource/mapped base at+40/+48, signed source
// offset, wrapped destination limit. Original2c572b0 routes resource/box to
// device vf48; its unused flag1 argument is overwritten. Subresource/pitches0.
Msm2BufferCopyGpu msm2BufferCopyGpu(std::span<const uint8_t> registry,uint32_t destinationOffset,
                                  int32_t sourceOffset,uint32_t bytes);

using Msm2SceneObject = std::array<uint8_t, 320>;
// 0x2b16b20: initializes only the native fields; preserves the caller's unwritten bytes.
void msm2InitSceneObject(Msm2SceneObject& object, const Msm2Matrix& world);
// 2b122f0: native ModelInstanceData template constructor, including its prefix reset.
void msm2InitSceneTemplate(Msm2SceneObject& object);
// GPU-consumed fields of2b19ac0 placement. No native model-instance pools/handles
// are created; the caller owns the rigid geometry and its GPU lifetime.
std::array<uint32_t,32> msm2RigidObjectGpu(const Msm2SceneObject& description,
                                        const msm2::assets::Model& model,
                                        const std::array<uint16_t,256>& dither);
// 0x307ee10 reads this fixed binary16 dither table at a018890. Read data from the install, execute no PE code.
std::array<uint16_t, 256> msm2ObjectDither(const std::string& gameDir);
// Resolved references read by 0x2b18450. Model fields +80/+a4 and the scene's selected 0xc0-byte volume.
struct Msm2ObjectGpuRefs {
    int16_t model80 = 0, modelA4 = 0;
    bool defaultModel = false;  // native bd55640 has a separate dither calculation
    struct Volume {
        uint16_t value44, value46;
        int16_t value78;
        uint8_t valueBE, valueBF;
        uint32_t flags40, valueB8;
    };
    const Volume* volume = nullptr;
    const std::array<uint16_t, 256>* dither = nullptr;
};
// 2b59d90: quantized centre (three signed words) and packed extent/radius bytes.
// Procedural tube job2b17040 supplies these as GPU subset words8..11.
std::array<uint32_t,4> msm2PackedBounds(std::array<float,3> centre,std::array<float,3> extent,
                                      float radius,float positionScale);
// Native 128-byte SceneObjectGpu record, before CS_SceneObjectRegistry copies it into the scene buffer.
std::array<uint32_t, 32> msm2ObjectGpu(const Msm2SceneObject& object, const Msm2ObjectGpuRefs& refs);

// The 16 words 0x2b22030 writes, with the managed-buffer offsets still relative to the input record.
std::array<uint32_t, 16> msm2Subset(const std::array<uint32_t, 32>& record);
// Procedural tube job 0x2b17040, after spline geometry and buffer placement.
// Mesh record is the native 128-byte record, previousOffset is spline mesh +0x84,
// uvBits is BuildSplineTube's original 0x2b1f420 result.
std::array<uint32_t,16> msm2TubeSubset(const std::array<uint32_t,32>& record,
                                    std::array<float,3> centre,float positionScale,
                                    uint16_t uvBits,uint32_t previousOffset);
// Remaps the native entity pose by joint hash into each suit model's order, then applies its inverse bind.
// Uses MSM2's matrix multiply (0x31151c0); a missing joint is an error, including suit helpers/cloth joints.
std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model, const msm2::pose::Pose& pose);
// Checked PartPose matrices already use this installed model's joint order.
std::vector<Msm2Matrix> msm2SkinMatrices(const msm2::assets::Model& model,
                                       std::span<const msm2::pose::Matrix> matrices);

struct Msm2Mesh {
    std::vector<uint32_t> raw, subsets, skinRecords, skin, vertices, previousVertices;
    std::vector<uint16_t> indices;
    // Copies vertices and optional UV streams into the managed buffer; fixes the subset's offsets to that buffer.
    explicit Msm2Mesh(const msm2::assets::ModelMesh& mesh);
    // Native procedural layout (2b1cccf..2b1cd4f), placed at offset/subset0 in
    // this draw's owned buffers. First frame has no previous spline stream.
    explicit Msm2Mesh(const msm2::SplineTube& tube);
};

struct Msm2Hero {
    struct Material {
        struct Fur {
            std::array<std::vector<uint32_t>,2> vs; // original ordinary and wind shell programs
            std::vector<uint32_t> ps;
            std::array<std::optional<msm2::assets::Texture>,4> textures; // native slots0/1/3/4; absent needs real default service
        };
        std::string path;
        msm2::assets::Material data;
        std::vector<uint32_t> vs, ps;
        std::vector<uint32_t> lighting; // original graph +80 compute program; empty is native generic Uber
        std::vector<msm2::assets::Texture> textures;  // parallel to data.slots
        std::optional<Fur> fur;
    };
    struct Part {
        std::string path;
        uint16_t skinFlags = 0;
        msm2::assets::Model model;
        std::vector<Material> materials;
        std::vector<Msm2Mesh> meshes;
    };
    std::vector<Part> parts;
    // Resolves an actor's primary model and the suit's material mapping overrides. Programs/textures are read
    // from the user's install; modules come through the disk cache. A forward-only material keeps vs/ps empty.
    Msm2Hero(const msm2::assets::Archives& archives, const msm2::SuitLook& look, const std::string& programCache,
             const std::string& installation = {});
};

// Shared suit/procedural material loading. Graph programs are translated once per graph;
// native null material slots remain empty. No graphics device is needed here.
class Msm2MaterialLoader {
    const msm2::assets::Archives& archives_;
    std::string cache_,installation_;
    std::map<std::string,std::array<std::vector<uint32_t>,3>> programs_;
    std::optional<std::array<std::vector<uint32_t>,3>> furPrograms_;
public:
    Msm2MaterialLoader(const msm2::assets::Archives& archives,std::string cache,std::string installation = {})
        :archives_(archives),cache_(std::move(cache)),installation_(std::move(installation)) {}
    Msm2Hero::Material load(const std::string& path);
};

struct Msm2HeroObject {
    Msm2SceneObject placed;
    Msm2Matrix previousWorld;
    const Msm2ObjectGpuRefs::Volume* volume = nullptr;
};
struct Msm2HeroScene {
    std::vector<uint32_t> materials, objects, dynamics;
};
// One scene object per suit part. Materials use native asset initialization; model fallback fields come from
// each part's native header. DynamicSceneObjectGpu is the previous world matrix's three transposed float4s (#788).
Msm2HeroScene msm2HeroScene(const Msm2Hero& hero, std::span<const Msm2HeroObject> objects,
                          const Msm2MaterialSettings& settings, const std::array<uint16_t,256>& dither);

}  // namespace tse
