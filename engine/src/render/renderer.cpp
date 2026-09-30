#include "tse/renderer.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_set>
#include <vector>

#include "streamer.h"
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
static const uint32_t kSkyFrag[] = {
#include "sky.frag.inc"
};
static const uint32_t kFogFrag[] = {
#include "fog.frag.inc"
};
static const uint32_t kTonemapFrag[] = {
#include "tonemap.frag.inc"
};
static const uint32_t kExposureComp[] = {
#include "exposure.comp.inc"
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
    uint32_t pad0, pad1;
    float specParams[4];
    float specMask[4];
};
static_assert(sizeof(DrawData) == 112);

namespace DF {
constexpr uint32_t AlphaTest = 1, Decal = 2, Tint0 = 4, Tint1 = 8, Cpv = 16, SpecParams = 64, Emissive = 128, EmissiveNight = 256;
}
constexpr uint32_t kNoTex = 0xFFFFFFFFu;

// engine/shaders/globals.glsl
struct Globals {
    float viewProj[16];
    float camPos[4], camRight[4], camUp[4], camForward[4], screenSize[4], projParams[4];
    Vec4f globalScalars, globalScalars2, globalScalars3;
    Vec4f gDirectionalLight, gDirectionalColour;
    Vec4f gLightNaturalAmbient0, gLightNaturalAmbient1;
    Vec4f gLightArtificialIntAmbient0, gLightArtificialIntAmbient1;
    Vec4f gLightArtificialExtAmbient0, gLightArtificialExtAmbient1;
    Vec4f gDirectionalAmbientColour;
    std::array<Vec4f, 5> globalFogParams;
    Vec4f globalFogColor, globalFogColorE, globalFogColorN, globalFogColorMoon;
    Vec4f gDynamicBakesAndWetness;
    Vec4f deferredLightParams1, deferredLightParams3;
    Vec4f TonemapParams, BrightTonemapParams0, BrightTonemapParams1, DarkTonemapParams0, DarkTonemapParams1;
    Vec4f VignettingParams, VignettingColor, ColorCorrectHighLum, ColorShiftLowLum;
    Vec4f DesaturateGamma;
    Vec4f ExposureParams0, ExposureParams1, ExposureParams2, ExposureParams3;
};

enum class MatClass : uint8_t { Opaque, Decal, Alpha, Skip };

// Per material: textures.tsc indices (kNoTex when absent) and the DrawData fields that do not depend on the entity.
struct MatInfo {
    uint32_t diffuse = kNoTex, bump = kNoTex, spec = kNoTex, palette = kNoTex;
    uint32_t flags = 0;
    float alphaRef = 0.5f;
    float specParams[4] = {0, 0, 0.98f, 0};
    float specMask[4] = {0, 0, 0, 0};
    MatClass cls = MatClass::Opaque;
};

struct Target {
    vk::Image img;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

}  // namespace

struct Renderer::Impl {
    static constexpr int kSupersample = 2;
    static constexpr float kNear = 0.25f;
    static constexpr VkFormat kGbufFormats[4] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_A2B10G10R10_UNORM_PACK32, VK_FORMAT_R8G8B8A8_UNORM,
                                                 VK_FORMAT_R8G8B8A8_UNORM};
    static constexpr VkFormat kDepth = VK_FORMAT_D32_SFLOAT, kHdr = VK_FORMAT_R16G16B16A16_SFLOAT, kLdr = VK_FORMAT_R8G8B8A8_UNORM;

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

    vk::Context ctx;
    Streamer streamer;
    VkSampler sampler = VK_NULL_HANDLE;
    VkDescriptorSetLayout frameLayout = VK_NULL_HANDLE, targetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descPool = VK_NULL_HANDLE;
    VkDescriptorSet frameSet = VK_NULL_HANDLE, targetSet = VK_NULL_HANDLE;
    VkPipelineLayout layout = VK_NULL_HANDLE;
    VkPipeline pGbuffer = VK_NULL_HANDLE, pDecal = VK_NULL_HANDLE, pLighting = VK_NULL_HANDLE, pSky = VK_NULL_HANDLE, pFog = VK_NULL_HANDLE,
               pTonemap = VK_NULL_HANDLE, pExposure = VK_NULL_HANDLE;
    vk::Buffer globalsBuf, exposureBuf;

    Impl(const Cache& c, const std::unordered_set<std::string>& ipl)
        : cache(c),
          world(c, ipl),
          timecycle(c.timecycle),
          drawables(c.drawables.get<fmt::Drawable>("drawables")),
          models(c.drawables.get<fmt::Model>("models")),
          geoms(c.drawables.get<fmt::Geom>("geoms")),
          materials(c.drawables.get<fmt::Material>("materials")),
          params(c.drawables.get<fmt::Param>("params")),
          values(c.drawables.get<Vec4f>("values")),
          streamer(ctx, c, StreamBudget{}) {
        classifyMaterials();
        globalsBuf = ctx.buffer(sizeof(Globals), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        exposureBuf = ctx.buffer(16, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                 VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        createLayouts();
        createPipelines();
    }

    ~Impl() {
        vkDeviceWaitIdle(ctx.dev);
        for (VkPipeline p : {pGbuffer, pDecal, pLighting, pSky, pFog, pTonemap, pExposure}) vkDestroyPipeline(ctx.dev, p, nullptr);
        vkDestroyPipelineLayout(ctx.dev, layout, nullptr);
        vkDestroyDescriptorPool(ctx.dev, descPool, nullptr);
        vkDestroyDescriptorSetLayout(ctx.dev, frameLayout, nullptr);
        vkDestroyDescriptorSetLayout(ctx.dev, targetLayout, nullptr);
        vkDestroySampler(ctx.dev, sampler, nullptr);
        ctx.destroy(globalsBuf);
        ctx.destroy(exposureBuf);
    }

    // Material setup per GTA effect (shader name) and render bucket (0 opaque, 1 alpha, 2 decal, 3 cutout, 6 water).
    // Textures and parameters are the effect's own (see the deferred pixel shaders listed in gbuffer.frag): diffuse
    // (first terrain layer for terrain effects), bump, spec, tint palette; specularIntensityMult, specularFalloffMult,
    // specularFresnel, specMapIntMask, Bumpiness, emissiveMultiplier. Effects that write no albedo (shadow proxies,
    // normal/spec/ambient/emissive-only decals), cables, distance maps and water are not drawn.
    void classifyMaterials() {
        static const std::unordered_set<std::string> skip = {"trees_shadow_proxy", "decal_shadow_only", "decal_normal_only", "decal_spec_only",
                                                             "decal_amb_only", "spec_decal", "decal_emissive_only", "decal_emissivenight_only",
                                                             "distance_map", "cable"};
        const uint32_t hDiffuse = joaat("diffusesampler"), hLayer0 = joaat("texturesampler_layer0"), hBump = joaat("bumpsampler"),
                       hSpec = joaat("specsampler"), hPalette = joaat("tintpalettesampler"), hSpecInt = joaat("specularintensitymult"),
                       hFalloff = joaat("specularfalloffmult"), hFresnel = joaat("specularfresnel"), hMask = joaat("specmapintmask"),
                       hBumpiness = joaat("bumpiness"), hEmissive = joaat("emissivemultiplier");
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
                    continue;
                }
                const float* v = values[pa.valueStart].data();
                if (pa.hash == hSpecInt) mi.specParams[0] = v[0], hasInt = true;
                else if (pa.hash == hFalloff) mi.specParams[1] = v[0];
                else if (pa.hash == hFresnel) mi.specParams[2] = v[0];
                else if (pa.hash == hBumpiness) mi.specParams[3] = v[0];
                else if (pa.hash == hMask) std::copy(v, v + 3, mi.specMask), hasMask = true;
                else if (pa.hash == hEmissive) mi.specMask[3] = v[0];
            }
            if (mi.diffuse == kNoTex) mi.diffuse = layer0;
            // terrain_cb_* and normal_diffspec* carry only part of the set; their own pixel programs are not ported yet
            if (hasInt) mi.flags |= DF::SpecParams;
            if (mi.spec != kNoTex && !hasMask) fatal("material of " + shader + " has a spec map without specMapIntMask");
            if (mi.palette != kNoTex) mi.flags |= shader.starts_with("trees") ? DF::Tint1 : DF::Tint0;
            if (shader == "cpv_only") mi.flags |= DF::Cpv;
            if (shader.starts_with("emissive") || shader.find("_emissive") != std::string::npos) mi.flags |= DF::Emissive;
            if (shader.find("emissivenight") != std::string::npos) mi.flags |= DF::EmissiveNight;
            switch (ma.renderBucket) {
                case 0: mi.cls = MatClass::Opaque; break;
                case 3: mi.cls = MatClass::Opaque; mi.flags |= DF::AlphaTest; break;
                case 2: mi.cls = MatClass::Decal; mi.flags |= DF::Decal; break;
                case 6: mi.cls = MatClass::Skip; break;
                default: mi.cls = MatClass::Alpha; mi.flags |= DF::Decal; break;
            }
            if (skip.count(shader)) mi.cls = MatClass::Skip;
        }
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

        const VkShaderStageFlags all = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
        VkDescriptorSetLayoutBinding fb[4] = {{0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, all, nullptr},
                                              {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr},
                                              {2, VK_DESCRIPTOR_TYPE_SAMPLER, 1, all, nullptr},
                                              {3, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, all, nullptr}};
        VkDescriptorSetLayoutCreateInfo lci{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
        lci.bindingCount = 4;
        lci.pBindings = fb;
        VK(vkCreateDescriptorSetLayout(ctx.dev, &lci, nullptr, &frameLayout));
        VkDescriptorSetLayoutBinding tb[6];
        for (uint32_t i = 0; i < 6; i++) tb[i] = {i, VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 1, all, nullptr};
        lci.bindingCount = 6;
        lci.pBindings = tb;
        VK(vkCreateDescriptorSetLayout(ctx.dev, &lci, nullptr, &targetLayout));

        VkDescriptorPoolSize sizes[4] = {{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1},
                                         {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2},
                                         {VK_DESCRIPTOR_TYPE_SAMPLER, 1},
                                         {VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, 6}};
        VkDescriptorPoolCreateInfo dpi{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        dpi.maxSets = 2;
        dpi.poolSizeCount = 4;
        dpi.pPoolSizes = sizes;
        VK(vkCreateDescriptorPool(ctx.dev, &dpi, nullptr, &descPool));
        VkDescriptorSetLayout sl[2] = {frameLayout, targetLayout};
        VkDescriptorSet sets[2];
        VkDescriptorSetAllocateInfo dai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        dai.descriptorPool = descPool;
        dai.descriptorSetCount = 2;
        dai.pSetLayouts = sl;
        VK(vkAllocateDescriptorSets(ctx.dev, &dai, sets));
        frameSet = sets[0];
        targetSet = sets[1];

        VkDescriptorBufferInfo gi{globalsBuf.buf, 0, VK_WHOLE_SIZE}, ei{exposureBuf.buf, 0, VK_WHOLE_SIZE};
        VkDescriptorImageInfo si{sampler, VK_NULL_HANDLE, VK_IMAGE_LAYOUT_UNDEFINED};
        VkWriteDescriptorSet w[3]{{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}, {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET}};
        w[0].dstSet = frameSet, w[0].dstBinding = 0, w[0].descriptorCount = 1, w[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, w[0].pBufferInfo = &gi;
        w[1].dstSet = frameSet, w[1].dstBinding = 2, w[1].descriptorCount = 1, w[1].descriptorType = VK_DESCRIPTOR_TYPE_SAMPLER, w[1].pImageInfo = &si;
        w[2].dstSet = frameSet, w[2].dstBinding = 3, w[2].descriptorCount = 1, w[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, w[2].pBufferInfo = &ei;
        vkUpdateDescriptorSets(ctx.dev, 3, w, 0, nullptr);

        VkDescriptorSetLayout all3[3] = {frameLayout, streamer.textureSetLayout(), targetLayout};
        VkPipelineLayoutCreateInfo pli{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pli.setLayoutCount = 3;
        pli.pSetLayouts = all3;
        VK(vkCreatePipelineLayout(ctx.dev, &pli, nullptr, &layout));
    }

    struct PipeDesc {
        const uint32_t *vs, *fs;
        size_t vsBytes, fsBytes;
        bool vertexInput, depthTest, depthWrite, depthBias;
        std::vector<VkFormat> colors;
        std::vector<VkPipelineColorBlendAttachmentState> blend;
    };

    VkPipeline graphics(const PipeDesc& d) {
        VkShaderModule vs = ctx.shader(d.vs, d.vsBytes), fs = ctx.shader(d.fs, d.fsBytes);
        VkPipelineShaderStageCreateInfo st[2] = {{VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}, {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO}};
        st[0].stage = VK_SHADER_STAGE_VERTEX_BIT, st[0].module = vs, st[0].pName = "main";
        st[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT, st[1].module = fs, st[1].pName = "main";
        VkVertexInputBindingDescription vb{0, sizeof(fmt::Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
        VkVertexInputAttributeDescription va[7] = {{0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fmt::Vertex, pos)},
                                                   {1, 0, VK_FORMAT_R16G16B16A16_SNORM, offsetof(fmt::Vertex, nrm)},
                                                   {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv0)},
                                                   {3, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(fmt::Vertex, uv1)},
                                                   {4, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col0)},
                                                   {5, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(fmt::Vertex, col1)},
                                                   {6, 0, VK_FORMAT_R8G8B8A8_SNORM, offsetof(fmt::Vertex, tan)}};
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
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.lineWidth = 1.0f;
        if (d.depthBias) {
            rs.depthBiasEnable = VK_TRUE;
            rs.depthBiasConstantFactor = 2.0f;
            rs.depthBiasSlopeFactor = 1.0f;
        }
        VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
        ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
        VkPipelineDepthStencilStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO};
        ds.depthTestEnable = d.depthTest;
        ds.depthWriteEnable = d.depthWrite;
        ds.depthCompareOp = VK_COMPARE_OP_GREATER_OR_EQUAL;  // reversed Z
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
        std::vector<VkFormat> gb(kGbufFormats, kGbufFormats + 4);
        pGbuffer = graphics({kGbufferVert, kGbufferFrag, sizeof(kGbufferVert), sizeof(kGbufferFrag), true, true, true, false, gb, {opaque, opaque, opaque, opaque}});
        pDecal = graphics({kGbufferVert, kGbufferFrag, sizeof(kGbufferVert), sizeof(kGbufferFrag), true, true, false, true, gb, {over, over, over, none}});
        pLighting = graphics({kFullscreenVert, kLightingFrag, sizeof(kFullscreenVert), sizeof(kLightingFrag), false, false, false, false, {kHdr}, {opaque}});
        pSky = graphics({kFullscreenVert, kSkyFrag, sizeof(kFullscreenVert), sizeof(kSkyFrag), false, false, false, false, {kHdr}, {opaque}});
        VkPipelineColorBlendAttachmentState fog = over;
        fog.colorWriteMask = 0xF;
        fog.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        pFog = graphics({kFullscreenVert, kFogFrag, sizeof(kFullscreenVert), sizeof(kFogFrag), false, false, false, false, {kHdr}, {fog}});
        pTonemap = graphics({kFullscreenVert, kTonemapFrag, sizeof(kFullscreenVert), sizeof(kTonemapFrag), false, false, false, false, {kLdr}, {opaque}});

        VkShaderModule cs = ctx.shader(kExposureComp, sizeof(kExposureComp));
        VkComputePipelineCreateInfo cpi{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        cpi.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
        cpi.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        cpi.stage.module = cs;
        cpi.stage.pName = "main";
        cpi.layout = layout;
        VK(vkCreateComputePipelines(ctx.dev, VK_NULL_HANDLE, 1, &cpi, nullptr, &pExposure));
        vkDestroyShaderModule(ctx.dev, cs, nullptr);
    }

    Globals globals(const Camera& cam, const LightingConstants& L, uint32_t W, uint32_t H) {
        Globals g{};
        // right-handed view (z-up world), reversed-Z infinite perspective, Vulkan clip space (y down)
        auto norm = [](Vec3 v) {
            float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
            return Vec3{v.x / l, v.y / l, v.z / l};
        };
        auto cross = [](Vec3 a, Vec3 b) { return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; };
        Vec3 f = norm({cam.target.x - cam.eye.x, cam.target.y - cam.eye.y, cam.target.z - cam.eye.z});
        Vec3 r = norm(cross(f, {0, 0, 1}));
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
        g.gDirectionalLight = L.lightDirection, g.gDirectionalColour = L.lightColour;
        g.gLightNaturalAmbient0 = L.gLightNaturalAmbient0, g.gLightNaturalAmbient1 = L.gLightNaturalAmbient1;
        g.gLightArtificialIntAmbient0 = L.gLightArtificialIntAmbient0, g.gLightArtificialIntAmbient1 = L.gLightArtificialIntAmbient1;
        g.gLightArtificialExtAmbient0 = L.gLightArtificialExtAmbient0, g.gLightArtificialExtAmbient1 = L.gLightArtificialExtAmbient1;
        g.gDirectionalAmbientColour = L.gDirectionalAmbientColour;
        g.globalFogParams = L.globalFogParams;
        g.globalFogColor = L.globalFogColor, g.globalFogColorE = L.globalFogColorE, g.globalFogColorN = L.globalFogColorN, g.globalFogColorMoon = L.globalFogColorMoon;
        g.gDynamicBakesAndWetness = L.gDynamicBakesAndWetness;
        g.deferredLightParams1 = L.lightDirection, g.deferredLightParams3 = L.lightColour;
        g.TonemapParams = L.TonemapParams, g.BrightTonemapParams0 = L.BrightTonemapParams0, g.BrightTonemapParams1 = L.BrightTonemapParams1;
        g.DarkTonemapParams0 = L.DarkTonemapParams0, g.DarkTonemapParams1 = L.DarkTonemapParams1;
        g.VignettingParams = L.VignettingParams, g.VignettingColor = L.VignettingColor;
        g.ColorCorrectHighLum = L.ColorCorrectHighLum, g.ColorShiftLowLum = L.ColorShiftLowLum, g.DesaturateGamma = L.DesaturateGamma;
        g.ExposureParams0 = L.ExposureParams0, g.ExposureParams1 = L.ExposureParams1, g.ExposureParams2 = L.ExposureParams2, g.ExposureParams3 = L.ExposureParams3;
        return g;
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

    void layoutTo(VkCommandBuffer cb, Target& t, VkImageLayout to, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage,
                  VkAccessFlags2 dstAccess) {
        VkImageAspectFlags aspect = t.img.format == kDepth ? VK_IMAGE_ASPECT_DEPTH_BIT : VK_IMAGE_ASPECT_COLOR_BIT;
        vk::transition(cb, t.img.img, aspect, t.layout, to, srcStage, srcAccess, dstStage, dstAccess);
        t.layout = to;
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

    RenderStats render(const Camera& cam, const Conditions& cond, const std::string& png) {
        uint32_t W = cam.width * kSupersample, H = cam.height * kSupersample;
        LightingConstants L = lightingConstants(timecycle, cond);
        Globals g = globals(cam, L, W, H);
        std::memcpy(globalsBuf.mapped, &g, sizeof(g));
        StreamStats before = streamer.stats();

        // draw list: LOD walk, frustum cull, stream in what the frame uses
        std::vector<DrawData> draws;
        std::vector<VkDrawIndexedIndirectCommand> opaque, decal;
        std::vector<std::pair<float, VkDrawIndexedIndirectCommand>> alpha;  // drawn back to front after the decals
        auto visible = world.visibleEntities(cam.eye);
        uint64_t tris = 0;
        uint32_t drawnEntities = 0;
        streamer.beginFrame();
        for (uint32_t ei : visible) {
            const auto& e = world.entities[ei];
            const auto& a = world.archetypes[e.archetype];
            if (a.drawable == fmt::kNone) continue;
            Mat34 em = entityMatrix(e, true);
            Vec3 c = em.apply({a.bsCentre[0], a.bsCentre[1], a.bsCentre[2]});
            if (!inFrustum(g, c, a.bsRadius * std::max(e.scaleXY, e.scaleZ))) continue;
            const auto& d = drawables[a.drawable];
            float dx = e.pos[0] - cam.eye.x, dy = e.pos[1] - cam.eye.y, dz = e.pos[2] - cam.eye.z;
            float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
            int lod = drawableLod(d, dist);
            if (lod < 0) continue;
            drawnEntities++;
            const std::vector<GeomPlace>& places = streamer.drawable(a.drawable, lod);
            size_t k = 0;
            for (uint32_t mi = d.modelStart[lod]; mi < d.modelStart[lod] + d.modelCount[lod]; mi++) {
                const auto& mo = models[mi];
                Mat34 m = em * Mat34::from(mo.xform);
                for (uint32_t gi = mo.geomStart; gi < mo.geomStart + mo.geomCount; gi++, k++) {
                    const auto& geo = geoms[gi];
                    const MatInfo& mat = mats[geo.material];
                    if (mat.cls == MatClass::Skip) continue;
                    DrawData dd{};
                    std::memcpy(dd.row, m.m.data(), sizeof(dd.row));
                    auto slot = [&](uint32_t t) { return t == kNoTex ? kNoTex : streamer.texture(t); };
                    dd.diffuse = slot(mat.diffuse);
                    dd.bump = slot(mat.bump);
                    dd.spec = slot(mat.spec);
                    dd.palette = slot(mat.palette);
                    dd.flags = mat.flags | (std::min(e.tint, 255u) << 16);
                    dd.alphaRef = mat.alphaRef;
                    std::memcpy(dd.specParams, mat.specParams, sizeof(dd.specParams));
                    std::memcpy(dd.specMask, mat.specMask, sizeof(dd.specMask));
                    VkDrawIndexedIndirectCommand cmd{geo.indexCount, 1, places[k].firstIndex, places[k].vertexOffset, static_cast<uint32_t>(draws.size())};
                    if (mat.cls == MatClass::Alpha) alpha.push_back({dist, cmd});
                    else (mat.cls == MatClass::Decal ? decal : opaque).push_back(cmd);
                    draws.push_back(dd);
                    tris += geo.indexCount / 3;
                }
            }
        }
        streamer.endFrame();
        std::stable_sort(alpha.begin(), alpha.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        for (auto& [dist, cmd] : alpha) decal.push_back(cmd);

        vk::Buffer drawBuf = ctx.buffer(std::max<size_t>(sizeof(DrawData), draws.size() * sizeof(DrawData)), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        std::memcpy(drawBuf.mapped, draws.data(), draws.size() * sizeof(DrawData));
        const size_t cmdSize = sizeof(VkDrawIndexedIndirectCommand);
        vk::Buffer cmdBuf = ctx.buffer(std::max<size_t>(cmdSize, (opaque.size() + decal.size()) * cmdSize), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT,
                                       VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        std::memcpy(cmdBuf.mapped, opaque.data(), opaque.size() * cmdSize);
        std::memcpy(static_cast<uint8_t*>(cmdBuf.mapped) + opaque.size() * cmdSize, decal.data(), decal.size() * cmdSize);
        VkDescriptorBufferInfo dbi{drawBuf.buf, 0, VK_WHOLE_SIZE};
        VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wd.dstSet = frameSet, wd.dstBinding = 1, wd.descriptorCount = 1, wd.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, wd.pBufferInfo = &dbi;
        vkUpdateDescriptorSets(ctx.dev, 1, &wd, 0, nullptr);

        // targets
        const VkImageUsageFlags rt = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        Target gbuf[4], depth, hdr, ldr;
        for (int i = 0; i < 4; i++) gbuf[i].img = ctx.image(kGbufFormats[i], W, H, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        depth.img = ctx.image(kDepth, W, H, 1, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
        hdr.img = ctx.image(kHdr, W, H, 1, rt, VK_IMAGE_ASPECT_COLOR_BIT);
        ldr.img = ctx.image(kLdr, W, H, 1, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        VkDescriptorImageInfo ti[6];
        for (int i = 0; i < 4; i++) ti[i] = {VK_NULL_HANDLE, gbuf[i].img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[4] = {VK_NULL_HANDLE, depth.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        ti[5] = {VK_NULL_HANDLE, hdr.img.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet wt{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wt.dstSet = targetSet, wt.dstBinding = 0, wt.descriptorCount = 6, wt.descriptorType = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, wt.pImageInfo = ti;
        vkUpdateDescriptorSets(ctx.dev, 1, &wt, 0, nullptr);

        vk::Buffer readback = ctx.buffer(VkDeviceSize(W) * H * 4, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                         VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
        VkCommandBuffer cb = ctx.begin();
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
        const auto FRAG = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, COMPUTE = VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;
        const auto SAMPLED = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

        // G-buffer: opaque, then decals and alpha
        for (auto& t : gbuf) layoutTo(cb, t, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        layoutTo(cb, depth, VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, DEPTH_STAGES, DEPTH_RW);
        VkClearValue gclear[4] = {};
        gclear[2].color = {{0, 0, 0.98f, 1}};  // no specular, shadow 1
        VkRenderingAttachmentInfo ga[4];
        for (int i = 0; i < 4; i++) ga[i] = attach(gbuf[i], VK_ATTACHMENT_LOAD_OP_CLEAR, gclear[i]);
        VkClearValue dclear{};
        dclear.depthStencil = {0.0f, 0};
        VkRenderingAttachmentInfo da = attach(depth, VK_ATTACHMENT_LOAD_OP_CLEAR, dclear);
        VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
        ri.renderArea = sc;
        ri.layerCount = 1;
        ri.colorAttachmentCount = 4;
        ri.pColorAttachments = ga;
        ri.pDepthAttachment = &da;
        vkCmdBeginRendering(cb, &ri);
        VkDeviceSize zero = 0;
        VkBuffer vb = streamer.vertexBuffer();
        vkCmdBindVertexBuffers(cb, 0, 1, &vb, &zero);
        vkCmdBindIndexBuffer(cb, streamer.indexBuffer(), 0, VK_INDEX_TYPE_UINT16);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pGbuffer);
        if (!opaque.empty()) vkCmdDrawIndexedIndirect(cb, cmdBuf.buf, 0, static_cast<uint32_t>(opaque.size()), cmdSize);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pDecal);
        if (!decal.empty()) vkCmdDrawIndexedIndirect(cb, cmdBuf.buf, opaque.size() * cmdSize, static_cast<uint32_t>(decal.size()), cmdSize);
        vkCmdEndRendering(cb);

        // lighting, sky and fog into the HDR target
        for (auto& t : gbuf) layoutTo(cb, t, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, FRAG, SAMPLED);
        layoutTo(cb, depth, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, DEPTH_STAGES, DEPTH_RW, FRAG, SAMPLED);
        layoutTo(cb, hdr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        VkRenderingAttachmentInfo ha = attach(hdr, VK_ATTACHMENT_LOAD_OP_CLEAR);
        ri.colorAttachmentCount = 1;
        ri.pColorAttachments = &ha;
        ri.pDepthAttachment = nullptr;
        vkCmdBeginRendering(cb, &ri);
        for (VkPipeline p : {pLighting, pSky, pFog}) {
            vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, p);
            vkCmdDraw(cb, 3, 1, 0, 0);
        }
        vkCmdEndRendering(cb);

        // exposure from the scene luminance, then the composite
        layoutTo(cb, hdr, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, COLOR_OUT, COLOR_W, COMPUTE | FRAG, SAMPLED);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pExposure);
        vkCmdDispatch(cb, 1, 1, 1);
        VkMemoryBarrier2 mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER_2};
        mb.srcStageMask = COMPUTE;
        mb.srcAccessMask = VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT;
        mb.dstStageMask = FRAG | VK_PIPELINE_STAGE_2_HOST_BIT;
        mb.dstAccessMask = VK_ACCESS_2_SHADER_STORAGE_READ_BIT | VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo di{VK_STRUCTURE_TYPE_DEPENDENCY_INFO};
        di.memoryBarrierCount = 1;
        di.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cb, &di);
        layoutTo(cb, ldr, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_2_NONE, 0, COLOR_OUT, COLOR_W);
        VkRenderingAttachmentInfo la = attach(ldr, VK_ATTACHMENT_LOAD_OP_DONT_CARE);
        ri.pColorAttachments = &la;
        vkCmdBeginRendering(cb, &ri);
        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pTonemap);
        vkCmdDraw(cb, 3, 1, 0, 0);
        vkCmdEndRendering(cb);

        layoutTo(cb, ldr, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, COLOR_OUT, COLOR_W, VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkBufferImageCopy rc{};
        rc.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        rc.imageExtent = {W, H, 1};
        vkCmdCopyImageToBuffer(cb, ldr.img.img, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback.buf, 1, &rc);
        ctx.submitWait(cb);

        // box-filter the supersampled image in linear light (the composite encodes with gamma DesaturateGamma.y)
        float gamma = L.DesaturateGamma[1];
        std::vector<uint8_t> out(size_t(cam.width) * cam.height * 3);
        const uint8_t* px = static_cast<const uint8_t*>(readback.mapped);
        float toLin[256];
        for (int i = 0; i < 256; i++) toLin[i] = std::pow(i / 255.0f, 1.0f / gamma);
        const int ss = kSupersample;
        for (int y = 0; y < cam.height; y++)
            for (int x = 0; x < cam.width; x++)
                for (int ch = 0; ch < 3; ch++) {
                    float s = 0;
                    for (int sy = 0; sy < ss; sy++)
                        for (int sx = 0; sx < ss; sx++) s += toLin[px[(size_t(y * ss + sy) * W + (x * ss + sx)) * 4 + ch]];
                    float enc = std::pow(s / (ss * ss), gamma);
                    out[(size_t(y) * cam.width + x) * 3 + ch] = static_cast<uint8_t>(std::clamp(enc * 255.0f + 0.5f, 0.0f, 255.0f));
                }
        if (!stbi_write_png(png.c_str(), cam.width, cam.height, 3, out.data(), cam.width * 3)) fatal("cannot write " + png);
        const float* ex = static_cast<const float*>(exposureBuf.mapped);

        for (auto& t : gbuf) ctx.destroy(t.img);
        for (Target* t : {&depth, &hdr, &ldr}) ctx.destroy(t->img);
        ctx.destroy(readback);
        ctx.destroy(drawBuf);
        ctx.destroy(cmdBuf);
        StreamStats after = streamer.stats();
        return {drawnEntities,
                static_cast<uint32_t>(draws.size()),
                static_cast<uint32_t>(decal.size()),
                static_cast<uint32_t>(tris),
                ex[1],
                ex[3],
                after.vertexBytes + after.indexBytes + after.textureBytes,
                after.loadedBytes - before.loadedBytes,
                after.drawableEvictions,
                after.textureEvictions};
    }
};

Renderer::Renderer(const Cache& cache, const std::unordered_set<std::string>& ipl) : impl_(std::make_unique<Impl>(cache, ipl)) {}
Renderer::~Renderer() = default;
RenderStats Renderer::render(const Camera& cam, const Conditions& cond, const std::string& png) { return impl_->render(cam, cond, png); }

}  // namespace tse
