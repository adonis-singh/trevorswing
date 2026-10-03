// Runtime hero records: indexed G-buffer draws vs independently expanded triangle lists, with MSM2's own graph
// programs, material textures and skinning DXIL. Six camera/skin transforms; colour and depth must match word for
// word, exercising preservation between meshes. Optional output dir writes diagnostic (unlit G-buffer) PNGs.
#include <algorithm>
#include <bit>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numeric>

#include "msm2/programs.h"
#include "vk_msm2_hero.h"
#include "vk_msm2_composite.h"
#include "stb_image_write.h"

using namespace tse;
using namespace tse::vk;
namespace {
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
void save(const HeroTargets& t, uint32_t width, uint32_t height, const std::string& path) {
    // GBuffer1.x stores sqrt(linear RGB), R/G 8 bits and B 7, plus sheen; show the decoded linear RGB as sRGB.
    std::vector<uint8_t> rgb(size_t(width) * height * 3);
    for (size_t p = 0; p < size_t(width) * height; ++p) {
        const uint32_t c = t.colour[3][2 * p];
        for (uint32_t k = 0; k < 3; ++k) {
            const uint32_t max = k == 2 ? 127 : 255;
            const float q = float((c >> (8 * k)) & max) / float(max), x = q * q;
            const float srgb = x <= 0.0031308f ? x * 12.92f : 1.055f * std::pow(x, 1 / 2.4f) - 0.055f;
            rgb[p * 3 + k] = uint8_t(std::clamp(std::lround(srgb * 255), 0l, 255l));
        }
    }
    if (!stbi_write_png(path.c_str(), int(width), int(height), 3, rgb.data(), int(width * 3))) throw std::runtime_error("PNG write");
}
}
int main(int argc, char** argv) {
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const msm2::assets::Archives archives(install);
    const std::string cache = "msm2_hero_programs_cache";
    msm2::SuitLook look;
    look.parts.push_back({"kTypeBareTorsoAndArms", "characters/hero/hero_spiderman/hero_spiderman_body.model"});
    Msm2Hero hero(archives, look, cache);
    const msm2::pose::Rig rig(archives.Extract(hero.parts[0].path));
    const msm2::assets::AnimClip nativeClip(archives.Extract("characters/hero/hero_spiderman/animations/stand_chargejump_idle_spiderman.animclip"));
    const msm2::pose::Clip clip(nativeClip);
    const auto skin = msm2::programs::CachedTranslate(cache, msm2::programs::ExeProgram(install, "CS_ModelSkinning"));
    Context context({}, true);
    Programs gpu(context);
    constexpr uint32_t width = 256, height = 384;
    std::vector<uint32_t> vp(152), world(296), volumes(1024);
    vp[0] = vp[5] = vp[15] = bits(1);
    vp[10] = bits(-1), vp[13] = bits(0.9f), vp[14] = bits(3);
    vp[16] = bits(3), vp[21] = bits(-2), vp[26] = bits(-1000 / 999.95f), vp[27] = bits(-1);
    vp[30] = bits(-0.05f * 1000 / 999.95f);
    std::copy(vp.begin() + 16, vp.begin() + 32, vp.begin() + 32);
    std::copy(vp.begin(), vp.begin() + 16, vp.begin() + 48);
    vp[111] = bits(1e6f), vp[115] = 1u << 20;
    vp[124] = bits(2 / 3.f), vp[125] = bits(-1), vp[126] = bits(-1 / 3.f), vp[127] = bits(0.5f), vp[128] = bits(1);
    vp[132] = bits(float(width)), vp[133] = bits(float(height)), vp[136] = bits(1.f / width), vp[137] = bits(1.f / height);
    vp[140] = bits(0.05f), vp[141] = bits(1000);
    world[1] = bits(1), world[8] = bits(1), world[9] = bits(1), world[230] = bits(1), world[257] = bits(0.18f);
    std::vector<uint8_t> noise(128 * 128 * 128 * 4), flags(16 * 16 * 4);
    for (size_t i = 0; i < noise.size(); i += 4) { const uint32_t u = bits(0.5f); std::memcpy(noise.data() + i, &u, 4); }
    HeroFrame frame{width, height, {}, {}, {}, {}, {}};
    using K = Programs::BufferKind;
    frame.globals.buffers = {{{0, 0}, K::Uniform, &vp}, {{0, 6}, K::Uniform, &world}, {{0, 7}, K::Uniform, &volumes}};
    frame.globals.images = {{{1, 107}, VK_FORMAT_R32_SFLOAT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 128, 128, 1, 128, 1, &noise},
                           {{1, 81}, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 16, 16, 1, 1, 1, &flags}};
    frame.materials.resize(hero.parts[0].materials.size() * 24);
    for (size_t i = 0; i < hero.parts[0].materials.size(); ++i) {
        const auto record=msm2MaterialGpu(hero.parts[0].materials[i].data,Msm2MaterialSettings::Defaults());
        std::copy(record.begin(),record.end(),frame.materials.begin()+24*i);
    }
    frame.objects.resize(32), frame.dynamics.resize(12);
    frame.objects[0] = frame.objects[5] = frame.objects[10] = bits(1);
    frame.objects[12] = frame.objects[13] = frame.objects[14] = bits(1);
    frame.objects[16] = 0x3c00, frame.objects[27] = 2u << 2;
    frame.dynamics[0] = frame.dynamics[5] = frame.dynamics[10] = bits(1);
    frame.skinMatrices.resize(1);
    frame.skinMatrices[0].resize(hero.parts[0].model.joints.size());
    HeroGpu residentHero(gpu, hero);
    std::vector<std::unique_ptr<Programs::Texture>> globals;
    for (auto& image : frame.globals.images) {
        globals.push_back(gpu.createTexture(image));
        image.resident = globals.back().get();
    }
    auto resident = createHeroTargets(gpu, width, height);
    const uint32_t copyShader[] = {
#include "msm2_targets_test.comp.inc"
    };
    const std::vector<uint32_t> copyProgram(std::begin(copyShader), std::end(copyShader));
    const VkFormat copiedFormat = VK_FORMAT_R32G32B32A32_UINT;
    auto copied = gpu.createTargets(width, height, {&copiedFormat, 1});
    int failures = 0;
    uint64_t warmBuilds = 0;
    std::vector<uint32_t> lastDepth;
    for (int f = 0; f < 6; ++f) {
        const float angle = -0.5f + 0.2f * f, c = std::cos(angle), s = std::sin(angle);
        for (auto& m : frame.skinMatrices[0]) m = {c, 0, s, 0, 0, 1, 0, 0, -s, 0, c, 0, 0, 0, 0, 1};
        if (f >= 3) {
            auto native = [&](float time) {
                msm2::pose::Commands commands(0x2000, 0x32, 0);
                commands.Clip(clip, 0, time, time, time, 0, 0);
                commands.Finish();
                msm2::pose::Matrix parent{};
                for (size_t i = 0; i < 4; ++i) parent.m[i][i] = 1;
                return msm2::pose::Run(commands, rig, parent);
            };
            const float time = nativeClip.duration * (0.15f + 0.2f * (f - 3));
            auto current = native(time), previous = native(std::max(0.f, time - 1 / 60.f));
            setHeroPose(frame, hero, current, &previous);
            // The rig and each suit model can have different joint orders. Permuting the rig changes none of
            // the rendered matrices; removing a helper must fail rather than silently supply an identity.
            std::reverse(current.hashes.begin(), current.hashes.end());
            std::reverse(current.model.begin(), current.model.end());
            if (msm2SkinMatrices(hero.parts[0].model, current) != frame.skinMatrices[0])
                throw std::runtime_error("native pose depended on rig joint order");
            current.hashes.pop_back(), current.model.pop_back();
            bool rejected = false;
            try { msm2SkinMatrices(hero.parts[0].model, current); }
            catch (const std::runtime_error&) { rejected = true; }
            if (!rejected) throw std::runtime_error("missing native joint was accepted");
        }
        HeroTargets actual, expected;
        const uint32_t drawn = drawHero(gpu, skin, hero, frame, actual);
        HeroTargets retained{{}, {}, resident.get()};
        const uint64_t beforeReadbacks = gpu.stats().imageReadbacks;
        const uint64_t beforeUploads = gpu.stats().imageUploads, beforeSubmissions = gpu.stats().submissions;
        const auto start = std::chrono::steady_clock::now();
        const bool external = (f % 2) != 0;
        const VkCommandBuffer cb = external ? context.begin() : VK_NULL_HANDLE;
        gpu.beginBatch(cb);
        const uint32_t residentDrawn = drawHero(gpu, skin, hero, frame, retained, &residentHero);
        if (!retained.depth.empty() || std::any_of(retained.colour.begin(), retained.colour.end(), [](const auto& v) { return !v.empty(); }))
            throw std::runtime_error("resident draws performed a CPU readback");
        if (gpu.stats().imageReadbacks != beforeReadbacks) throw std::runtime_error("resident draw read targets back");
        gpu.clearTargets(*copied);
        Programs::Resources copy;
        copy.pushConstants = {width, height};
        copy.residentImages = {{{1, 0}, &resident->colour[3]}, {{1, 1}, &resident->depth},
                               {{5, 0}, &copied->colour[0], VK_DESCRIPTOR_TYPE_STORAGE_IMAGE}};
        gpu.compute(copyProgram, (width * height + 63) / 64, copy);
        auto recorded = gpu.endBatch();
        if (external) {
            if (!recorded) throw std::runtime_error("renderer frame resources were not retained");
            context.submitWait(cb);  // the actual renderer retains recorded in its frame slot until its fence
            recorded.reset();
        }
        const double residentMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
        if (gpu.stats().imageUploads != beforeUploads) throw std::runtime_error("resident frame uploaded a texture");
        if (gpu.stats().submissions != beforeSubmissions + (external ? 0 : 1))
            throw std::runtime_error("resident frame submitted more than once");
        std::array<std::vector<uint32_t>, 1> copiedColour;
        std::vector<uint32_t> copiedDepth;
        gpu.readTargets(*copied, copiedColour, copiedDepth);
        gpu.readTargets(*resident, retained.colour, retained.depth);
        // Expand posed positions/normal/tangent/UV0 and each extra stream in the original triangle order. Separate
        // chunks keep local indices in u16; neither the original index array nor its vertex sharing survives.
        const auto& part = hero.parts[0];
        for (size_t mesh = 0; mesh < part.meshes.size(); ++mesh) {
            const auto& input = part.model.meshes[mesh];
            const auto& posed = part.meshes[mesh];
            const auto& mat = part.materials[input.material];
            if (mat.vs.empty()) continue;
            for (size_t first = 0; first < input.idx.size(); first += 60000) {
                const size_t count = std::min<size_t>(60000, input.idx.size() - first);
                auto expanded = input;
                expanded.skin.clear(), expanded.skinClusters = 0;
                expanded.verts.resize(count * 16), expanded.idx.resize(count);
                std::iota(expanded.idx.begin(), expanded.idx.end(), uint16_t(0));
                for (size_t stream = 0; stream < 2; ++stream) expanded.uv[stream].resize(count * input.uv[stream].size() / (input.verts.size() / 16));
                for (size_t i = 0; i < count; ++i) {
                    const uint16_t v = input.idx[first + i];
                    std::memcpy(expanded.verts.data() + i * 16, posed.vertices.data() + v * 4, 16);
                    for (size_t stream = 0; stream < 2; ++stream) {
                        const size_t stride = input.uv[stream].size() / (input.verts.size() / 16);
                        for (size_t j = 0; j < stride; ++j) expanded.uv[stream][i * stride + j] = input.uv[stream][v * stride + j];
                    }
                }
                Msm2Mesh data(expanded);
                for (size_t i = 0; i < count; ++i)
                    std::memcpy(data.previousVertices.data() + i * 4, posed.previousVertices.data() + input.idx[first + i] * 4, 16);
                drawHeroMesh(gpu, data, mat, frame, expected, input.material);
            }
        }
        size_t covered = 0, different = 0;
        for (size_t p = 0; p < size_t(width) * height; ++p) covered += actual.colour[2][p * 2 + 1] != 0;
        for (size_t t = 0; t < 5; ++t)
            for (size_t w = 0; w < actual.colour[t].size(); ++w) different += actual.colour[t][w] != expected.colour[t][w];
        for (size_t w = 0; w < actual.depth.size(); ++w) different += actual.depth[w] != expected.depth[w];
        size_t residentDifferent = 0;
        for (size_t t = 0; t < 5; ++t)
            for (size_t w = 0; w < actual.colour[t].size(); ++w) residentDifferent += actual.colour[t][w] != retained.colour[t][w];
        for (size_t w = 0; w < actual.depth.size(); ++w) residentDifferent += actual.depth[w] != retained.depth[w];
        for (size_t p = 0; p < size_t(width) * height; ++p) {
            residentDifferent += copiedColour[0][4 * p] != actual.colour[3][2 * p];
            residentDifferent += copiedColour[0][4 * p + 1] != actual.colour[3][2 * p + 1];
            residentDifferent += copiedColour[0][4 * p + 2] != actual.depth[p];
            residentDifferent += copiedColour[0][4 * p + 3] != p;
        }
        std::printf("frame %d (%s): %u drawn meshes, %zu covered pixels, %zu expanded / %zu resident differing words\n", f,
                     f < 3 ? "bind rotation" : "native charge-jump idle", drawn, covered, different, residentDifferent);
        failures += different != 0 || residentDifferent != 0 || residentDrawn != drawn || covered < 1000 || drawn == 0;
        lastDepth = actual.depth;
        if (f == 0) warmBuilds = gpu.stats().pipelineBuilds;
        else if (gpu.stats().pipelineBuilds != warmBuilds) throw std::runtime_error("repeated frame rebuilt a pipeline");
        std::printf("resident phase %.2f ms, %llu cached pipelines, 0 texture uploads/readbacks, 1 submission\n", residentMs, (unsigned long long)warmBuilds);
        if (argc > 1 && !failures) {
            std::filesystem::create_directories(argv[1]);
            save(actual, width, height, std::string(argv[1]) + "/frame" + std::to_string(f) + ".png");
        }
    }

    // A world surface in front of half the hero must survive native drawing and HDR composition. Three masks
    // exercise both sides and disconnected regions. Native HDR is a constant fixture here; arithmetic of the
    // seven lighting models is checked separately by msm2_lighting_test --resident.
    const VkFormat hdrFormat = VK_FORMAT_R16G16B16A16_SFLOAT;
    auto worldTargets = gpu.createTargets(width,height,{&hdrFormat,1});
    auto occludedTargets = createHeroTargets(gpu,width,height);
    std::vector<uint32_t> hdrSource(size_t(width)*height, (15u<<6) | (14u<<6)<<11 | (13u<<5)<<22);
    std::vector<uint32_t> backgroundSource(size_t(width)*height*2);
    for(size_t p=0;p<size_t(width)*height;++p) backgroundSource[p*2]=0x34003000,backgroundSource[p*2+1]=0x3a003800;
    auto textureSurface = [&](const std::vector<uint32_t>& words, VkFormat format) {
        std::vector<uint8_t> bytes(words.size()*4);
        std::memcpy(bytes.data(),words.data(),bytes.size());
        Programs::Image input{{0,0},format,VK_IMAGE_VIEW_TYPE_2D,width,height,1,1,1,&bytes};
        return gpu.createTexture(input);
    };
    auto nativeHdrTexture=textureSurface(hdrSource,VK_FORMAT_B10G11R11_UFLOAT_PACK32);
    auto backgroundTexture=textureSurface(backgroundSource,hdrFormat);
    auto borrowed = [&](Programs::Texture& t,VkFormat format) {
        return Programs::Surface{t.image,t.view,VK_NULL_HANDLE,format,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,width,height};
    };
    auto nativeHdr=borrowed(*nativeHdrTexture,VK_FORMAT_B10G11R11_UFLOAT_PACK32);
    auto background=borrowed(*backgroundTexture,hdrFormat);
    for(uint32_t mask=0;mask<6;++mask) {
        if(mask==3) {
            // GTA uses reversed-Z infinite perspective: clip z=near, clip w=-view z; every native draw and
            // composition must use GREATER/far0. Draw a direct reference rather than algebraically reversing depth.
            frame.reversedDepth=true;
            vp[26]=bits(0),vp[30]=bits(0.05f);
            std::copy(vp.begin()+16,vp.begin()+32,vp.begin()+32);
            HeroTargets reverseReference;
            drawHero(gpu,skin,hero,frame,reverseReference);
            lastDepth=reverseReference.depth;
        }
        std::vector<uint32_t> originalDepth(size_t(width)*height);
        for(uint32_t y=0;y<height;++y) for(uint32_t x=0;x<width;++x) {
            const bool covered=mask%3==0 ? x<width/2 : mask%3==1 ? y<height/2 : ((x/32+y/32)&1)==0;
            originalDepth[size_t(y)*width+x]=bits(covered != frame.reversedDepth ? 0.f : 1.f);
        }
        auto worldDepthTexture=textureSurface(originalDepth,VK_FORMAT_D32_SFLOAT);
        auto depthInput=borrowed(*worldDepthTexture,VK_FORMAT_D32_SFLOAT);
        HeroTargets occluded{{},{},occludedTargets.get(),true};
        const auto before=gpu.stats();
        gpu.beginBatch();
        gpu.copySurface(background,worldTargets->colour[0]);
        gpu.copySurface(depthInput,worldTargets->depth);
        gpu.copySurface(worldTargets->depth,occludedTargets->depth);
        drawHero(gpu,skin,hero,frame,occluded,&residentHero);
        compositeHero(gpu,nativeHdr,occludedTargets->depth,worldTargets->colour[0],worldTargets->depth,frame.reversedDepth);
        gpu.endBatch();
        if(gpu.stats().imageUploads!=before.imageUploads || gpu.stats().imageReadbacks!=before.imageReadbacks ||
           gpu.stats().bufferReadbacks!=before.bufferReadbacks || gpu.stats().submissions!=before.submissions+1)
            throw std::runtime_error("hero composition performed CPU round trip");
        std::array<std::vector<uint32_t>,1> output;
        std::vector<uint32_t> composedDepth;
        gpu.readTargets(*worldTargets,output,composedDepth);
        gpu.readTargets(*occludedTargets,occluded.colour,occluded.depth);
        size_t different=0,visible=0;
        for(size_t p=0;p<size_t(width)*height;++p) {
            const float nativeZ=std::bit_cast<float>(lastDepth[p]),worldZ=std::bit_cast<float>(originalDepth[p]);
            const bool front=frame.reversedDepth ? nativeZ>worldZ : nativeZ<worldZ;
            different += output[0][p*2] != (front ? 0x38003c00u : backgroundSource[p*2]);
            different += output[0][p*2+1] != (front ? 0x3a003400u : backgroundSource[p*2+1]);
            const uint32_t expectedDepth=front ? lastDepth[p] : originalDepth[p];
            different += composedDepth[p]!=expectedDepth;
            different += occluded.depth[p]!=expectedDepth;
            if(!front) for(size_t t=0;t<5;++t) {
                const size_t stride=occluded.colour[t].size()/(size_t(width)*height);
                for(size_t k=0;k<stride;++k) different += occluded.colour[t][p*stride+k]!=0;
            }
            visible+=front;
        }
        std::printf("world occlusion %u (%s): %zu visible hero pixels / %zu differing colour/depth words\n",mask,frame.reversedDepth?"reversed":"conventional",visible,different);
        failures += different!=0 || visible<1000 || visible>=6000;
        if(argc>1 && !failures) save(occluded,width,height,std::string(argv[1])+"/frame"+std::to_string(mask+6)+".png");
    }
    std::printf(failures ? "FAIL\n" : "PASS\n");
    return failures ? 1 : 0;
}
