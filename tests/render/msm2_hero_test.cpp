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
#include <random>

#include "tse/renderer.h"

#include "msm2/programs.h"
#include "vk_msm2_hero.h"
#include "vk_msm2_composite.h"
#include "stb_image_write.h"

using namespace tse;
using namespace tse::vk;
namespace {
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
// Independent double-precision GTA view: project world points before converting axes. Compare both current
// and prior native records, then recover world offsets by MSM2's actual lighting reconstruction equations.
void checkViewport() {
    std::mt19937 random(0x123ab45);
    std::uniform_real_distribution<float> unit(-1,1);
    uint64_t checks=0;
    double maxPixel=0,maxWorld=0;
    using D=std::array<double,3>;
    auto dot=[](D a,D b) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; };
    auto norm=[&](D a) { const double n=std::sqrt(dot(a,a));for(auto& x:a)x/=n;return a; };
    for(int view=0;view<24;++view) {
        const float yaw=unit(random)*3.14f,pitch=unit(random)*1.4f;
        Camera current{{unit(random)*8000,unit(random)*8000,unit(random)*2000},{},35.f+view*4,257+17*view,383+5*view};
        current.target={current.eye.x+100*std::cos(yaw)*std::cos(pitch),current.eye.y+100*std::sin(yaw)*std::cos(pitch),current.eye.z+100*std::sin(pitch)};
        Camera previous=current;
        previous.eye.x+=.5f;previous.target.z+=.2f;previous.vfovDeg+=1;
        Msm2ViewportSettings settings{.25f,10000};
        settings.jitter={unit(random)*2/current.width,unit(random)*2/current.height};
        settings.previousJitter={-settings.jitter[0],-settings.jitter[1]};
        const auto record=msm2Viewport(current,previous,settings);
        const auto value=[&](size_t byte) { return double(std::bit_cast<float>(record[byte/4])); };
        for(int prior=0;prior<2;++prior) {
            const auto& c=prior?previous:current;
            const auto jitter=prior?settings.previousJitter:settings.jitter;
            const size_t viewOffset=prior?192:0,clipOffset=prior?128:64,screenOffset=prior?256:496;
            const D eye{c.eye.x,c.eye.y,c.eye.z};
            const D f=norm({double(c.target.x)-c.eye.x,double(c.target.y)-c.eye.y,double(c.target.z)-c.eye.z});
            const D r=norm({f[1],-f[0],0}),u{r[1]*f[2],-r[0]*f[2],r[0]*f[1]-r[1]*f[0]};
            const double tv=std::tan(double(c.vfovDeg)*3.141592653589793/360),th=tv*c.width/c.height;
            for(int point=0;point<2048;++point) {
                const double depth=.5+999*std::abs(unit(random)),nx=unit(random)*.95,ny=unit(random)*.95;
                D offset{};
                for(size_t axis=0;axis<3;++axis) offset[axis]=depth*(f[axis]+nx*th*r[axis]+ny*tv*u[axis]);
                const D native{offset[0],offset[2],-offset[1]};
                std::array<double,4> clip{};
                for(size_t column=0;column<4;++column) {
                    clip[column]=value(clipOffset+48+4*column);
                    for(size_t axis=0;axis<3;++axis) clip[column]+=native[axis]*value(clipOffset+16*axis+4*column);
                }
                const double gtaDepth=dot(offset,f),gx=dot(offset,r)/(th*gtaDepth)-jitter[0],gy=-dot(offset,u)/(tv*gtaDepth)-jitter[1];
                // Native clip Y is upward; the negative Vulkan viewport maps it to GTA's downward pixel Y.
                const double pixel=std::max(std::abs(clip[0]/clip[3]-gx)*c.width/2,std::abs(-clip[1]/clip[3]-gy)*c.height/2);
                const double depthError=std::abs(clip[2]/clip[3]-settings.nearClip/gtaDepth);
                const double px=(gx+1)/2,py=(gy+1)/2;
                const double vx=depth*(value(screenOffset)*px+value(screenOffset+8)),vy=depth*(value(screenOffset+4)*py+value(screenOffset+12));
                double worldError=0;
                for(size_t axis=0;axis<3;++axis) {
                    const double recovered=depth*value(viewOffset+32+4*axis)+vy*value(viewOffset+16+4*axis)+vx*value(viewOffset+4*axis);
                    worldError=std::max(worldError,std::abs(recovered-native[axis]));
                }
                maxPixel=std::max(maxPixel,pixel),maxWorld=std::max(maxWorld,worldError);
                if(pixel>.001 || depthError>2e-7 || worldError>.001)
                    throw std::runtime_error("GTA/native viewport projection or reconstruction mismatch");
                checks+=6;
            }
            if(value(viewOffset+48)!=eye[0] || value(viewOffset+52)!=eye[2] || value(viewOffset+56)!=-eye[1])
                throw std::runtime_error("native current/prior camera origin mismatch");
        }
    }
    std::printf("GTA viewport: %llu projection/depth/reconstruction checks, max %.6f pixels / %.6f metres\n",(unsigned long long)checks,maxPixel,maxWorld);
}
void checkShadowViewport() {
    std::mt19937 random(0x5ad0);
    uint64_t checks=0;
    for(uint32_t test=0;test<10000;++test) {
        std::array<uint32_t,152> source;for(auto& word:source)word=random();
        std::array<float,16> projection;for(auto& v:projection)v=float(int(random()%33)-16)/256;
        for(size_t origin:{size_t(12),size_t(60)})for(size_t c=0;c<3;++c)
            source[origin+c]=bits(float(int(random()%1025)-512)/4);
        const auto native=msm2ShadowViewport(source,projection);
        for(size_t word=0;word<source.size();++word)if(word<16||word>=48) {
            if(native[word]!=source[word])throw std::runtime_error("shadow bridge altered native viewport metadata");
            ++checks;
        }
        for(size_t prior=0;prior<2;++prior) {
            const size_t origin=prior?60:12,clip=prior?32:16;
            const std::array<double,3> eye{std::bit_cast<float>(source[origin]),
                                          -std::bit_cast<float>(source[origin+2]),std::bit_cast<float>(source[origin+1])};
            for(uint32_t point=0;point<4;++point) {
                std::array<double,3> world;for(auto& v:world)v=double(int(random()%1025)-512)/4;
                const std::array<float,3> relative{float(world[0]-eye[0]),float(world[2]-eye[2]),float(-(world[1]-eye[1]))};
                for(size_t component=0;component<4;++component) {
                    double expected=projection[12+component];
                    for(size_t c=0;c<3;++c)expected+=world[c]*projection[c*4+component];
                    float actual=std::bit_cast<float>(native[clip+12+component]);
                    for(size_t c=0;c<3;++c)actual+=relative[c]*std::bit_cast<float>(native[clip+c*4+component]);
                    if(actual!=float(expected))throw std::runtime_error("GTA/MSM2 atlas projection differs");
                    ++checks;
                }
            }
        }
    }
    std::printf("GTA shadow viewport: %llu independent world/relative projection and untouched metadata checks/0\n",(unsigned long long)checks);
}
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
    checkViewport();
    checkShadowViewport();
    const std::string install = std::string(std::getenv("HOME")) + "/Games/MSM2";
    const msm2::assets::Archives archives(install);
    const Msm2LightingLookups lookups(archives,install);
    const std::string cache = "data/engine/cache/msm2_programs";
    msm2::SuitLook look;
    look.parts.push_back({"kTypeBareTorsoAndArms", "characters/hero/hero_spiderman/hero_spiderman_body.model"});
    Msm2Hero hero(archives, look, cache);
    const msm2::pose::Rig rig(archives.Extract(hero.parts[0].path));
    const msm2::assets::AnimClip nativeClip(archives.Extract("characters/hero/hero_spiderman/animations/stand_chargejump_idle_spiderman.animclip"), msm2::assets::AnimClip::Frames::kBulk);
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
    std::vector<uint8_t> flags(16 * 16 * 4);
    HeroFrame frame{width, height, {}, {}, {}, {}, {}};
    using K = Programs::BufferKind;
    frame.globals.buffers = {{{0, 0}, K::Uniform, &vp}, {{0, 6}, K::Uniform, &world}, {{0, 7}, K::Uniform, &volumes}};
    frame.globals.images = {{{1, 107}, VK_FORMAT_R8_UNORM, VK_IMAGE_VIEW_TYPE_2D_ARRAY, lookups.noise.width, lookups.noise.height, 1,
                            lookups.noise.layers, lookups.noise.mips, &lookups.noise.data},
                           {{1, 81}, VK_FORMAT_R32_UINT, VK_IMAGE_VIEW_TYPE_2D_ARRAY, 16, 16, 1, 1, 1, &flags}};
    const auto dither=msm2ObjectDither(install);
    const Msm2Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    Msm2HeroObject source{{},identity};
    msm2InitSceneObject(source.placed,identity);
    source.placed[0xa0]=1; // explicit moving-object fixture; native GPU kind = placed mode + 1
    auto setScene=[&](std::span<const Msm2HeroObject> objects) {
        auto scene=msm2HeroScene(hero,objects,Msm2MaterialSettings::Defaults(),dither);
        frame.materials=std::move(scene.materials),frame.objects=std::move(scene.objects),frame.dynamics=std::move(scene.dynamics);
    };
    setScene({&source,1});
    frame.skinMatrices.resize(1);
    frame.skinMatrices[0].resize(hero.parts[0].model.joints.size());
    HeroGpu residentHero(gpu, hero);
    std::vector<std::unique_ptr<Programs::Texture>> globals;
    for (auto& image : frame.globals.images) {
        globals.push_back(gpu.createTexture(image));
        image.resident = globals.back().get();
    }
    auto resident = createHeroTargets(gpu, width, height);
    auto caster = gpu.createTargets(width,height,{});
    auto expandedCaster = gpu.createTargets(width,height,{});
    auto positionCaster = gpu.createTargets(width,height,{});
    std::map<std::string,Msm2ShadowProgram> casterPrograms;
    for(const auto& material:hero.parts[0].materials)if(!material.vs.empty())
        casterPrograms.try_emplace(material.data.graph,msm2ShadowProgram(archives,material.data.graph,install,cache));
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
        // The graph's standard position VS and its shadow/default VS are independently translated programs.
        // Native D3D clip Y flips in the G-buffer view; the GTA atlas uses a positive viewport instead.
        const auto casterBefore=gpu.stats();
        const auto casterCb=context.begin();gpu.beginBatch(casterCb);gpu.clearTargets(*caster);
        for(size_t m=0;m<hero.parts[0].meshes.size();++m) {
            auto& part=hero.parts[0];const uint32_t material=part.model.meshes[m].material;
            if(part.materials[material].vs.empty())continue;
            drawHeroShadowMesh(gpu,part.meshes[m],part.materials[material],casterPrograms.at(part.materials[material].data.graph),
                               frame,caster->depth,{{0,0},{width,height}},material,0,&residentHero.parts[0].meshes[m],
                               &residentHero.parts[0].materials[material],&residentHero);
        }
        auto casterRetained=gpu.endBatch();context.submitWait(casterCb);casterRetained.reset();
        if(gpu.stats().imageReadbacks!=casterBefore.imageReadbacks || gpu.stats().imageUploads!=casterBefore.imageUploads ||
           gpu.stats().submissions!=casterBefore.submissions)throw std::runtime_error("native shadow caster performed a CPU round trip");
        std::vector<uint32_t> casterDepth;gpu.readTargets(*caster,{},casterDepth);
        size_t rasterDifferences=0,coverageDifferences=0;uint32_t maxRasterUlp=0;
        for(uint32_t y=0;y<height;++y)for(uint32_t x=0;x<width;++x) {
            const auto a=casterDepth[y*width+x],b=actual.depth[(height-1-y)*width+x];
            rasterDifferences+=a!=b;coverageDifferences+=(a!=bits(1))!=(b!=bits(1));
            maxRasterUlp=std::max(maxRasterUlp,a>b?a-b:b-a);
        }
        // Isolate opposite-viewport raster interpolation from the two installed vertex programs.
        gpu.beginBatch();gpu.clearTargets(*positionCaster);
        for(size_t m=0;m<hero.parts[0].meshes.size();++m) {
            auto& part=hero.parts[0];const uint32_t material=part.model.meshes[m].material;
            if(part.materials[material].vs.empty())continue;
            const Msm2ShadowProgram position{0,0,part.materials[material].vs,{},{}};
            drawHeroShadowMesh(gpu,part.meshes[m],part.materials[material],position,frame,positionCaster->depth,
                               {{0,0},{width,height}},material,0,&residentHero.parts[0].meshes[m],
                               &residentHero.parts[0].materials[material],&residentHero);
        }
        gpu.endBatch();std::vector<uint32_t> positionDepth;gpu.readTargets(*positionCaster,{},positionDepth);
        if(positionDepth!=casterDepth)throw std::runtime_error("installed G-buffer/shadow VS positions differ with the same atlas raster state");
        std::printf("native shadow frame%d: G-buffer VS/same positive viewport exact; opposite viewport %zu depth differences(max%uULP)/%zu coverage differences\n",
                    f,rasterDifferences,maxRasterUlp,coverageDifferences);
        if(coverageDifferences)throw std::runtime_error("G-buffer/shadow viewports differ in coverage");
        gpu.clearTargets(*expandedCaster);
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
                drawHeroShadowMesh(gpu,data,mat,casterPrograms.at(mat.data.graph),frame,expandedCaster->depth,
                                   {{0,0},{width,height}},input.material);
            }
        }
        std::vector<uint32_t> expandedCasterDepth;gpu.readTargets(*expandedCaster,{},expandedCasterDepth);
        if(expandedCasterDepth!=casterDepth)throw std::runtime_error("native indexed/resident shadow differs from independent expanded packed triangles");
        std::printf("native shadow frame%d: %zu independent expanded/resident depth words/0\n",f,casterDepth.size());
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
        size_t different=0,visible=0,referenceCovered=0;
        for(size_t p=0;p<size_t(width)*height;++p) {
            const float nativeZ=std::bit_cast<float>(lastDepth[p]),worldZ=std::bit_cast<float>(originalDepth[p]);
            referenceCovered+=nativeZ!=(frame.reversedDepth?0.f:1.f);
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
        std::printf("world occlusion %u (%s): %zu/%zu reference hero pixels visible / %zu differing colour/depth words\n",mask,frame.reversedDepth?"reversed":"conventional",visible,referenceCovered,different);
        failures += different!=0 || visible==0 || visible>=referenceCovered;
        if(argc>1 && !failures) save(occluded,width,height,std::string(argv[1])+"/frame"+std::to_string(mask+6)+".png");
    }
    // Native graph rasterization under real GTA eye/target/FOV/jitter and a scene object's placed transform.
    // The G-buffer's positive linear depth must reconstruct the same surface as GTA's hardware reversed Z.
    const Vec3 position{303.28f,-62.07f,111.72f};
    Msm2Matrix placed{1,0,0,0,0,1,0,0,0,0,1,0,position.x,position.z,-position.y,1};
    Msm2SceneObject object{};
    msm2InitSceneObject(object,placed);
    source={object,placed};setScene({&source,1});
    frame.reversedDepth=true;
    uint64_t depthChecks=0;
    double maximumRelative=0;
    for(int view=0;view<6;++view) {
        const float angle=.7f*view,pitch=-.12f+.045f*view;
        Camera c{{position.x+3.1f*std::sin(angle),position.y+3.1f*std::cos(angle),position.z+.9f+3.1f*pitch},
                 {position.x,position.y,position.z+.9f},40.f+view*3,int(width),int(height)};
        Camera previous=c;previous.eye.x+=.02f;previous.target.x+=.02f;
        Msm2ViewportSettings settings{.25f,10000};
        settings.jitter={float(view%3-1)/width,float(view%2?1:-1)/height};
        settings.previousJitter={0,0};settings.miscFlags=1u<<20;
        const auto record=msm2Viewport(c,previous,settings);
        vp.assign(record.begin(),record.end());
        HeroTargets visible{{},{},resident.get()};
        gpu.beginBatch();
        const auto drawn=drawHero(gpu,skin,hero,frame,visible,&residentHero);
        gpu.endBatch();
        gpu.readTargets(*resident,visible.colour,visible.depth);
        size_t covered=0;
        for(size_t p=0;p<size_t(width)*height;++p) if(visible.colour[2][p*2+1]) {
            const float linear=std::bit_cast<float>(visible.colour[0][p]),hardware=std::bit_cast<float>(visible.depth[p]);
            const double expected=settings.nearClip/double(hardware),relative=std::abs(linear-expected)/expected;
            maximumRelative=std::max(maximumRelative,relative);
            if(!std::isfinite(relative) || relative>8e-6) throw std::runtime_error("native graph depth does not match GTA reversed Z");
            ++covered,++depthChecks;
        }
        std::printf("GTA camera %d: %u meshes / %zu depth-checked pixels\n",view,drawn,covered);
        failures+=drawn==0 || covered<1000;
        if(argc>1 && !failures)save(visible,width,height,std::string(argv[1])+"/frame"+std::to_string(view+12)+".png");
    }
    std::printf("native GTA camera depth: %llu checks, max relative %.9f\n",(unsigned long long)depthChecks,maximumRelative);
    // Two independently placed/prior-moving parts catch accidentally selecting object zero for every mesh.
    hero.parts.push_back(hero.parts.front());
    frame.skinMatrices.push_back(frame.skinMatrices.front());
    frame.previousSkinMatrices.push_back(frame.previousSkinMatrices.front());
    std::array<Msm2HeroObject,2> partObjects{source,source};
    for(size_t p=0;p<2;++p) {
        auto actor=placed;actor[12]+=(p? .5f:-.5f);
        msm2InitSceneObject(partObjects[p].placed,actor);partObjects[p].placed[0xa0]=1;
        partObjects[p].previousWorld=actor;partObjects[p].previousWorld[12]+=(p?.1f:-.1f);
    }
    setScene(partObjects);
    HeroGpu twoGpu(gpu,hero);
    auto twoTargets=createHeroTargets(gpu,width,height);
    HeroTargets two{{},{},twoTargets.get()},twoExpected;
    const auto before=gpu.stats();
    gpu.beginBatch();
    const auto twoDrawn=drawHero(gpu,skin,hero,frame,two,&twoGpu);
    gpu.endBatch();
    if(gpu.stats().imageUploads!=before.imageUploads || gpu.stats().imageReadbacks!=before.imageReadbacks ||
       gpu.stats().submissions!=before.submissions+1) throw std::runtime_error("multipart draw performed CPU round trip");
    gpu.readTargets(*twoTargets,two.colour,two.depth);
    uint32_t materialBase=0;
    for(size_t p=0;p<hero.parts.size();++p) {
        auto& part=hero.parts[p];
        for(size_t i=0;i<part.meshes.size();++i) {
            const auto material=part.model.meshes[i].material;
            if(part.materials[material].vs.empty())continue;
            skinHeroMesh(gpu,skin,part.meshes[i],frame.skinMatrices[p]);
            skinHeroMesh(gpu,skin,part.meshes[i],frame.previousSkinMatrices[p],true);
            drawHeroMesh(gpu,part.meshes[i],part.materials[material],frame,twoExpected,materialBase+material,uint32_t(p));
        }
        materialBase+=uint32_t(part.materials.size());
    }
    size_t partChecks=two.depth.size(),partDifferences=0;
    for(size_t t=0;t<two.colour.size();++t)for(size_t w=0;w<two.colour[t].size();++w)
        ++partChecks,partDifferences+=two.colour[t][w]!=twoExpected.colour[t][w];
    for(size_t w=0;w<two.depth.size();++w)partDifferences+=two.depth[w]!=twoExpected.depth[w];
    std::printf("multipart records: %u meshes/%zu words/%zu differences\n",twoDrawn,partChecks,partDifferences);
    failures+=partDifferences!=0 || twoDrawn==0;
    std::printf(failures ? "FAIL\n" : "PASS\n");
    return failures ? 1 : 0;
}
