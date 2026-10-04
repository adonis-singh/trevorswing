// Vulkan execution of the API-independent MSM2 hero records. Global scene buffers/images are supplied by the
// renderer in MSM2's recorded layout, so the same path can replay a capture and draw the hero in the GTA world.
#pragma once
#include "msm2_hero.h"
#include "vk_programs.h"
#include "vk_msm2_lighting.h"
#include "vk_msm2_shadow.h"

namespace tse::vk {

// Retained native D3D11 shim descriptor words from the checked header/default/view path.
// Decode the original shim's streamed-bias marker before constructing the Vulkan sampler.
// Unsupported reduction/mirror-once states reject. Custom float borders require the actual device feature.
Programs::Sampler msm2Sampler(Programs::At at,const std::array<uint32_t,13>& descriptor);

struct HeroFrame {
    uint32_t width, height;
    Programs::Resources globals;  // viewport b0, world b6, volume b7, noise t107 and weather volume bits t81
    std::vector<uint32_t> materials, objects, dynamics;  // 24/32/12 words each, as the graph programs read
    std::vector<std::vector<Msm2Matrix>> skinMatrices;  // each part's model joint order, inverseBind * entity
    std::vector<std::vector<Msm2Matrix>> previousSkinMatrices;  // empty only for a first/static frame
    bool reversedDepth = false;  // matches the supplied viewport projection and seeded world hardware depth
};
struct HeroTargets {
    std::array<std::vector<uint32_t>, 5> colour;
    std::vector<uint32_t> depth;
    Programs::Targets* resident = nullptr;  // optional GPU targets; colour/depth stay empty until explicit readTargets
    bool preserveDepth = false;  // scene depth already copied here; clear only the hero colour targets
};

// Native material constants/textures shared by suit and procedural draws on one Programs device.
struct DrawGpu {
    struct Material {
        Programs::DeviceBuffer* constants = nullptr;
        std::vector<Programs::Texture*> textures;
    };
    std::map<std::string, std::unique_ptr<Programs::Texture>> textures;
    std::map<std::string, std::unique_ptr<Programs::DeviceBuffer>> constants;
    std::unique_ptr<Programs::DeviceBuffer> heap, lodHint;
    explicit DrawGpu(Programs& gpu);
    Material load(Programs& gpu,const Msm2Hero::Material& source);
};
// Static suit assets and skin outputs kept on this Programs device. The CPU hero and device must outlive it.
struct HeroGpu : DrawGpu {
    struct Mesh {
        std::unique_ptr<Programs::DeviceBuffer> raw, subsets, skin, skinRecords, vertices, previousVertices, indices;
        Mesh(Programs& gpu,const Msm2Mesh& source);
    };
    struct Part {
        std::vector<Mesh> meshes;
        std::unique_ptr<Programs::DeviceBuffer> matrices, previousMatrices;
        std::vector<Material> materials;
    };
    const Msm2Hero* hero;
    std::vector<Part> parts;
    HeroGpu(Programs& gpu, const Msm2Hero& hero);
};

std::unique_ptr<Programs::Targets> createHeroTargets(Programs& gpu, uint32_t width, uint32_t height,
                                                  VkFormat depthFormat=VK_FORMAT_D32_SFLOAT);

// Native shell resources from 2b08850: four authored 2D views, original FurLayerMap,
// fixed point/linear-wrap samplers and each texture view's retained primary sampler.
// The source material and Programs device outlive this resident object.
struct FurGpu {
    const Msm2Hero::Material* source;
    std::array<std::unique_ptr<Programs::Texture>,4> textures;
    std::unique_ptr<Programs::Texture> layers;
    msm2::assets::Texture layerMap;
    std::array<Programs::Sampler,6> samplers;
    FurGpu(Programs& gpu,const Msm2Hero::Material& source,const Msm2FixedStates& fixed,
           const msm2::assets::Texture& layerMap);
};
// Explicit native batch/state output, with the caller's actual per-mesh LoD/wind
// inputs already resolved. No layer count, wind selection or scene state is inferred.
uint32_t drawHeroFurMesh(Programs& gpu,Msm2Mesh& mesh,const FurGpu& material,
                        const Msm2FurGpu& batch,const Msm2FurState& state,const std::array<uint32_t,4>& drawEntry,
                        HeroFrame& frame,HeroTargets& targets,
                        HeroGpu::Mesh* resident=nullptr);

// CS_ModelSkinning on the mesh's own records. Input matrices are the model's skin matrices in row-vector order.
void skinHeroMesh(Programs& gpu, const std::vector<uint32_t>& program, Msm2Mesh& mesh, std::span<const Msm2Matrix> matrices,
                  bool previous = false, HeroGpu::Mesh* resident = nullptr, Programs::DeviceBuffer* matrixBuffer = nullptr);
void setHeroPose(HeroFrame& frame, const Msm2Hero& hero, const msm2::pose::Pose& current, const msm2::pose::Pose* previous);
// Native2aea880's depth1 and raster2/23, decoded from the installed fixed-state tables.
void msm2VoxelRasterDepth(Programs::Draw& draw,const Msm2FixedStates& fixed,uint32_t rasterIndex);
struct HeroVoxelDraw {
    std::array<uint32_t,4> entry; // native MatDraw prefix, not the caster entry layout
    uint32_t count,instances,firstIndex;
    int32_t baseVertex;
    uint32_t firstInstance,rasterIndex;
};
// Packed VS_DefaultMaterialForward/GS_DefaultMaterialVoxel and caller-selected
// native pixel program. Supplemental b3/b8/b11,t68,primary/samplers and six live
// volume UAVs are required caller inputs; this never creates a lighting environment.
uint32_t drawHeroVoxelMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2VoxelProgram& program,
                          const HeroVoxelDraw& draw,HeroFrame& frame,Programs::Targets& targets,
                          const Msm2FixedStates& fixed,const Programs::Resources& supplemental,
                          HeroGpu::Mesh* resident=nullptr);
// Prepare once before shadow casting; the later colour samples reuse these same current/prior GPU outputs.
void skinHero(Programs& gpu,const std::vector<uint32_t>& skinProgram,Msm2Hero& hero,HeroFrame& frame,
              HeroGpu* resident = nullptr);
// Indexed G-buffer draw; targets preserve colour/depth across meshes. materialIndex selects the scene's MaterialView
// record (the material's graph constants/textures come from material). The caller supplies every referenced global.
void drawHeroMesh(Programs& gpu, Msm2Mesh& mesh, const Msm2Hero::Material& material, HeroFrame& frame,
                  HeroTargets& targets, uint32_t materialIndex, uint32_t objectIndex = 0,
                  HeroGpu::Mesh* resident = nullptr, const DrawGpu::Material* gpuMaterial = nullptr, const DrawGpu* residency = nullptr);
struct HeroCasterRaster {
    std::optional<std::array<float,2>> depthBias;
    bool inclusiveDepth = false;
};
void drawHeroShadowMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2Hero::Material& material,
                       const Msm2ShadowProgram& program,HeroFrame& frame,Programs::Surface& depth,
                       VkRect2D region,uint32_t materialIndex,uint32_t objectIndex=0,
                       HeroGpu::Mesh* resident=nullptr,const DrawGpu::Material* gpuMaterial=nullptr,
                       const DrawGpu* residency=nullptr,HeroCasterRaster raster={});
// Original graphless VS_ModelShadowCaster/PS_ShadowCaster and native b1 entry
// (object, packed subset/material, alpha, dissolve), into the caller's atlas.
// The caller supplies actual caster selection/raster state and prepared skin.
void drawHeroGraphlessCasterMesh(Programs& gpu,Msm2Mesh& mesh,const Msm2ShadowProgram& program,
                                const std::array<uint32_t,4>& entry,HeroFrame& frame,
                                Programs::Surface& depth,VkRect2D region,HeroGpu::Mesh* resident=nullptr,
                                HeroCasterRaster raster={});
// All parts of the chosen suit through their runtime-translated G-buffer programs. Returns the number of drawn
// meshes; forward-only materials await the forward pass and are not included in that count.
uint32_t drawHero(Programs& gpu, const std::vector<uint32_t>& skinProgram, Msm2Hero& hero, HeroFrame& frame, HeroTargets& targets,
                  HeroGpu* resident = nullptr,bool skinPrepared = false);

// One selected suit and frame-size target set on the renderer's Programs device. Resize targets only after all
// frame fences complete; static suit/program residency survives. CPU hero/context outlive this object.
struct HeroFrameGpu {
    HeroGpu suit;
    LightingPrograms lightingPrograms;
    std::vector<uint32_t> skinProgram;
    std::unique_ptr<Programs::Targets> gbuffer,shadow;
    HeroLighting lighting;
    std::map<std::string,std::vector<Msm2ShadowProgram>> casters;
    HeroFrameGpu(Programs& gpu,const Msm2Hero& hero,uint32_t width,uint32_t height,
                 const std::string& install,const std::string& programCache);
    void resize(Programs& gpu,uint32_t width,uint32_t height);
    void loadCasters(const msm2::assets::Archives& archives,const std::string& install,const std::string& cache);
};
// LOD0 suit meshes into one cascade region of the caller's initialized atlas. skinHero must already have
// recorded this frame's skin outputs; no upload, readback or submission occurs here.
uint32_t drawHeroCasters(Programs& gpu,Msm2Hero& hero,HeroFrame& frame,HeroFrameGpu& resident,
                         Programs::Surface& depth,VkRect2D region,uint32_t graphPassIndex=0,HeroCasterRaster raster={});
// Additional native G-buffer meshes (e.g. procedural rope cores) in the same
// scene registry and lighting pass. Dynamic geometry uses the fence-owned
// Programs host-buffer pool; material constants/textures stay resident.
struct NativeMeshDraw {
    Msm2Mesh* mesh;
    const Msm2Hero::Material* material;
    uint32_t materialIndex,objectIndex;
    const DrawGpu::Material* gpuMaterial;
    const DrawGpu* residency;
    HeroGpu::Mesh* residentMesh = nullptr;
    std::span<const Msm2Matrix> currentSkin{}, previousSkin{};
};
// Record into an active batch, after world lighting and before fog/post. Scene bindings are native, including b2
// kernel and b6 RT shadow bit8/radiance boost1 for the GTA shadow bridge. Borrowed images track their new layouts.
// Caller retains endBatch()'s Recorded resources until its frame fence; this operation never submits or reads back.
uint32_t recordHeroFrame(Programs& gpu,Msm2Hero& hero,HeroFrame& frame,HeroFrameGpu& resident,
                         const HeroShadowFrame& shadowFrame,Programs::Surface& gtaAtlas,Programs::Surface& gtaCloudNoise,
                         Programs::Surface& worldHdr,Programs::Surface& worldDepth,bool subsurface,
                         std::span<const NativeMeshDraw> additional = {},bool skinPrepared=false);

}  // namespace tse::vk
