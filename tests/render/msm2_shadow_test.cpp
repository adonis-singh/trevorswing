// Same GTA receiver/depth/cascade/cloud inputs: native UNORM22 shadow vs the existing world raster resolve.
// Includes cloud mips/implicit derivatives, all four cascades, fade/height terms, missing pixels and jitter.
#include "frame_globals.h"
#include "vk_msm2_shadow.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <random>
#include <limits>
#include <filesystem>
#include "stb_image_write.h"

using namespace tse;
using namespace tse::vk;
namespace {
const std::vector<uint32_t> vertex={
#include "fullscreen.vert.inc"
}, worldFragment={
#include "shadow_resolve.frag.inc"
};
template<class T> std::vector<uint8_t> bytes(const std::vector<T>& data) {
    std::vector<uint8_t> out(data.size()*sizeof(T));std::memcpy(out.data(),data.data(),out.size());return out;
}
Programs::Surface borrowed(const Programs::Texture& texture,VkFormat format,uint32_t w,uint32_t h) {
    return {texture.image,texture.view,VK_NULL_HANDLE,format,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,w,h};
}
void checkAtlas(Context& context,Programs& gpu,const std::filesystem::path& output) {
    const std::vector<uint32_t> vs={
#include "msm2_shadow_atlas_test.vert.inc"
    },fs={
#include "msm2_shadow_atlas_test.frag.inc"
    };
    constexpr uint32_t W=129,H=291;
    auto atlas=gpu.createTargets(W,H,{});
    Programs::Draw draw{&vs,nullptr,3,W,H,{}};
    draw.borrowedDepth=&atlas->depth;
    uint64_t checks=0,biasChecks=0,guards=0;
    gpu.clearTargets(*atlas);
    auto invalid=[&](Programs::Draw bad) {
        try {gpu.draw(bad,{});}catch(const std::invalid_argument&) {++guards;return;}
        throw std::runtime_error("invalid atlas draw accepted");
    };
    auto bad=draw;bad.region=VkRect2D{{-1,0},{1,1}};invalid(bad);
    bad=draw;bad.region=VkRect2D{{0,290},{129,2}};invalid(bad);
    bad=draw;bad.region=VkRect2D{{0,0},{0,1}};invalid(bad);
    bad=draw;bad.resident=atlas.get();invalid(bad);
    std::vector<uint32_t> cpu;
    bad=draw;bad.depth=&cpu;invalid(bad);
    bad=draw;bad.targets={{VK_FORMAT_R32_SFLOAT,&cpu}};invalid(bad);
    auto unavailable=atlas->depth;unavailable.layout=VK_IMAGE_LAYOUT_UNDEFINED;
    bad=draw;bad.borrowedDepth=&unavailable;invalid(bad);
    unavailable=atlas->depth;unavailable.format=VK_FORMAT_R32_SFLOAT;
    bad=draw;bad.borrowedDepth=&unavailable;invalid(bad);
    bad=draw;bad.depthBias=std::array<float,2>{std::numeric_limits<float>::infinity(),0};invalid(bad);
    bad=draw;bad.depthBias=std::array<float,2>{0,std::numeric_limits<float>::quiet_NaN()};invalid(bad);
    bad=draw;bad.cull=8;invalid(bad);
    bad=draw;bad.frontFace=VkFrontFace(2);invalid(bad);
    uint64_t warm=0;
    for(uint32_t frame=0;frame<6;++frame) {
        draw.reversedDepth=frame%2;draw.nativeClipY=frame%2;
        const float far=draw.reversedDepth?0.f:1.f;
        std::vector<uint32_t> expected(W*H,std::bit_cast<uint32_t>(far));
        const auto before=gpu.stats();
        const auto cb=context.begin();gpu.beginBatch(cb);gpu.clearTargets(*atlas,true,far);
        for(uint32_t pass=0;pass<4;++pass) {
            // Unequal clipped rectangles cover three cascade-sized bands and
            // overlaps, leaving independent guard pixels at every outer edge.
            const VkRect2D regions[]={{{3,2},{121,91}},{{7,99},{113,91}},{{11,196},{105,91}},{{29,51},{67,173}}};
            draw.region=regions[pass];draw.fs=pass==3?&fs:nullptr;
            const float vertexDepth=.125f*float(pass+1),fragmentDepth=.75f;
            Programs::Resources r;r.pushConstants={std::bit_cast<uint32_t>(vertexDepth),std::bit_cast<uint32_t>(fragmentDepth),0};
            gpu.draw(draw,r);
            const float value=draw.fs?fragmentDepth:vertexDepth;
            const auto& region=*draw.region;
            for(uint32_t y=uint32_t(region.offset.y);y<uint32_t(region.offset.y)+region.extent.height;++y)
                for(uint32_t x=uint32_t(region.offset.x);x<uint32_t(region.offset.x)+region.extent.width;++x) {
                    auto& old=expected[y*W+x];
                    const float z=std::bit_cast<float>(old);
                    old=std::bit_cast<uint32_t>(draw.reversedDepth?std::max(z,value):std::min(z,value));
                }
        }
        auto retained=gpu.endBatch();
        const auto after=gpu.stats();
        if(!retained || after.submissions!=before.submissions || after.imageReadbacks!=before.imageReadbacks ||
           after.imageUploads!=before.imageUploads)throw std::runtime_error("atlas draw left external GPU batch");
        if(frame>=2)warm+=after.pipelineBuilds-before.pipelineBuilds;
        context.submitWait(cb);retained.reset();
        std::vector<uint32_t> actual;gpu.readTargets(*atlas,{},actual);
        if(actual!=expected)throw std::runtime_error("atlas depth/fragment-stage/region preservation differs");
        checks+=actual.size();
        if(!output.empty()) {
            std::vector<uint8_t> rgb(actual.size()*3);
            for(size_t pixel=0;pixel<actual.size();++pixel)for(size_t channel=0;channel<3;++channel)
                rgb[pixel*3+channel]=uint8_t(std::lround(std::bit_cast<float>(actual[pixel])*255));
            const auto path=output/("atlas"+std::to_string(frame)+".png");
            if(!stbi_write_png(path.c_str(),W,H,3,rgb.data(),W*3))throw std::runtime_error("atlas PNG write failed");
        }
    }
    if(warm)throw std::runtime_error("atlas region change rebuilt shader pipelines");
    // Hardware bias must move the actual D32 samples, survive pipeline lookup
    // and restore the original state. No driver-specific numeric bias scale is assumed.
    std::array<float,3> biasDepth{};
    const std::array<float,5> factors{0,1000,2000,1000,0};
    draw.region.reset();draw.reversedDepth=false;draw.nativeClipY=false;draw.fs=nullptr;
    for(size_t step=0;step<factors.size();++step) {
        draw.depthBias=factors[step]?std::optional<std::array<float,2>>{{factors[step],0}}:std::nullopt;
        gpu.clearTargets(*atlas);
        Programs::Resources r;r.pushConstants={std::bit_cast<uint32_t>(.25f),0,0};gpu.draw(draw,r);
        std::vector<uint32_t> actual;gpu.readTargets(*atlas,{},actual);
        if(!std::all_of(actual.begin(),actual.end(),[&](uint32_t z){return z==actual[0];}))
            throw std::runtime_error("constant atlas triangle acquired nonuniform hardware bias");
        const float depth=std::bit_cast<float>(actual[0]);
        if(step<3)biasDepth[step]=depth;
        else if(depth!=biasDepth[step==3?1:0])throw std::runtime_error("restored atlas hardware bias reused wrong pipeline");
        biasChecks+=actual.size();
    }
    if(biasDepth[0]!=.25f || !(biasDepth[1]>biasDepth[0]&&biasDepth[2]>biasDepth[1]&&biasDepth[2]<1.f))
        throw std::runtime_error("actual atlas hardware depth bias missing or reversed");
    std::printf("Borrowed depth atlas: %llu exact pixel checks/0, %llu guards, warm pipeline builds0; 6 external GPU frames, nullable fragment stage distinct\n",
                (unsigned long long)checks,(unsigned long long)guards);
    std::printf("Actual D32 hardware bias: %.9g / %.9g / %.9g, %llu uniform/restored pixel checks, increasing and restored state PASS\n",biasDepth[0],biasDepth[1],biasDepth[2],(unsigned long long)biasChecks);
    draw.depthBias.reset();draw.region=VkRect2D{{7,11},{W-15,H-23}};
    std::vector<uint16_t> indices{0,1,2};auto residentIndices=gpu.createBuffer(std::array<uint32_t,2>{0x10000,2});
    uint64_t instanceChecks=0;const auto builds=gpu.stats().pipelineBuilds;
    for(uint32_t frame=0;frame<12;++frame) {
        draw.instances=frame%4;draw.firstInstance=frame%3;draw.reversedDepth=frame%2;
        draw.indices=frame%3?&indices:nullptr;draw.residentIndices=frame%3==2?residentIndices.get():nullptr;
        const float far=draw.reversedDepth?0.f:1.f;gpu.clearTargets(*atlas,true,far);
        Programs::Resources r;r.pushConstants={std::bit_cast<uint32_t>(.125f),0,std::bit_cast<uint32_t>(.125f)};
        gpu.draw(draw,r);std::vector<uint32_t> actual;gpu.readTargets(*atlas,{},actual);
        std::vector<uint32_t> expected(W*H,std::bit_cast<uint32_t>(far));
        const auto& region=*draw.region;
        for(uint32_t i=0;i<draw.instances;++i) {
            const float sample=.125f+.125f*float(draw.firstInstance+i);
            for(uint32_t y=uint32_t(region.offset.y);y<uint32_t(region.offset.y)+region.extent.height;++y)
                for(uint32_t x=uint32_t(region.offset.x);x<uint32_t(region.offset.x)+region.extent.width;++x) {
                    auto& z=expected[y*W+x];const float old=std::bit_cast<float>(z);
                    z=std::bit_cast<uint32_t>(draw.reversedDepth?std::max(old,sample):std::min(old,sample));
                }
        }
        if(actual!=expected)throw std::runtime_error("actual indexed/nonindexed instance ID/count/base differs");
        instanceChecks+=actual.size();
        if(frame>=2&&gpu.stats().pipelineBuilds!=builds)throw std::runtime_error("instance count/base/index source rebuilt pipeline");
    }
    std::printf("Actual instance draw:12 indexed/resident/nonindexed/count0..3/base0..2/reverse frames/%llu independent depth words0, pipeline reuse PASS\n",(unsigned long long)instanceChecks);
    const std::vector<uint32_t> rasterFs={
#include "msm2_raster_test.frag.inc"
    };
    const VkFormat colourFormat=VK_FORMAT_R32_SFLOAT;
    auto raster=gpu.createTargets(W,H,{&colourFormat,1});
    draw.borrowedDepth=nullptr;draw.resident=raster.get();draw.indices=&indices;draw.residentIndices=nullptr;
    draw.instances=1;draw.firstInstance=0;draw.fs=&rasterFs;draw.region.reset();draw.reversedDepth=false;
    uint64_t rasterChecks=0,equalityChecks=0;
    for(size_t repeat=0;repeat<2;++repeat) {
        const auto before=gpu.stats().pipelineBuilds;
        for(uint32_t flipped=0;flipped<2;++flipped)for(uint32_t winding=0;winding<2;++winding)
            for(uint32_t front=0;front<2;++front)for(uint32_t cull=0;cull<4;++cull) {
                draw.nativeClipY=flipped;draw.frontFace=VkFrontFace(front);draw.cull=cull;
                indices=winding?std::vector<uint16_t>{0,2,1}:std::vector<uint16_t>{0,1,2};
                gpu.clearTargets(*raster);
                Programs::Resources r;r.pushConstants={std::bit_cast<uint32_t>(.25f),std::bit_cast<uint32_t>(.25f),0};
                gpu.draw(draw,r);std::array<std::vector<uint32_t>,1> actualColour;std::vector<uint32_t> actualDepth;
                gpu.readTargets(*raster,actualColour,actualDepth);
                // Vulkan Basic Polygon Rasterization: -1/2 shoelace in framebuffer coordinates.
                // The fixture's original triangle has negative area with positive viewport height.
                const bool positiveArea=bool(flipped)^bool(winding);
                const bool frontFacing=positiveArea==(front==uint32_t(VK_FRONT_FACE_COUNTER_CLOCKWISE));
                const bool culled=cull&(frontFacing?VK_CULL_MODE_FRONT_BIT:VK_CULL_MODE_BACK_BIT);
                for(size_t pixel=0;pixel<size_t(W)*H;++pixel) {
                    if(actualColour[0][pixel]!=std::bit_cast<uint32_t>(culled?0.f:.5f)||
                       actualDepth[pixel]!=std::bit_cast<uint32_t>(culled?1.f:.25f))
                        throw std::runtime_error("native draw culling/front-face/viewport/index winding differs");
                    rasterChecks+=2;
                }
            }
        if(repeat&&gpu.stats().pipelineBuilds!=before)throw std::runtime_error("restored culling state rebuilt pipelines");
    }
    draw.cull=VK_CULL_MODE_NONE;draw.frontFace=VK_FRONT_FACE_COUNTER_CLOCKWISE;
    for(uint32_t reversed=0;reversed<2;++reversed)for(uint32_t inclusive=0;inclusive<2;++inclusive) {
        draw.reversedDepth=reversed;draw.inclusiveDepth=inclusive;
        gpu.clearTargets(*raster,true,.25f);
        Programs::Resources r;r.pushConstants={std::bit_cast<uint32_t>(.25f),std::bit_cast<uint32_t>(.25f),0};
        gpu.draw(draw,r);std::array<std::vector<uint32_t>,1> actualColour;std::vector<uint32_t> actualDepth;
        gpu.readTargets(*raster,actualColour,actualDepth);
        for(size_t pixel=0;pixel<size_t(W)*H;++pixel) {
            if(actualColour[0][pixel]!=std::bit_cast<uint32_t>(inclusive?.5f:0.f)||actualDepth[pixel]!=std::bit_cast<uint32_t>(.25f))
                throw std::runtime_error("strict/inclusive hardware depth equality differs");
            equalityChecks+=2;
        }
    }
    std::printf("Actual culling:64 viewport/winding/front/cull cases/%llu independent colour+depth words0, restored pipeline reuse; depth equality4 cases/%llu words0\n",
                (unsigned long long)rasterChecks,(unsigned long long)equalityChecks);
}
void checkStencil(Programs& gpu,const std::filesystem::path& output) {
    const std::vector<uint32_t> vs={
#include "msm2_shadow_atlas_test.vert.inc"
    },fs={
#include "msm2_raster_test.frag.inc"
    };
    constexpr uint32_t W=31,H=19;
    const VkFormat colourFormat=VK_FORMAT_R32_SFLOAT;
    auto source=gpu.createTargets(W,H,{},VK_FORMAT_D32_SFLOAT_S8_UINT);
    auto target=gpu.createTargets(W,H,{&colourFormat,1},VK_FORMAT_D32_SFLOAT_S8_UINT);
    auto depthOnly=gpu.createTargets(W,H,{});
    Programs::Draw draw{&vs,&fs,3,W,H,{},nullptr,nullptr,target.get()};
    draw.inclusiveDepth=true;draw.region=VkRect2D{{2,1},{W-4,H-2}};
    uint64_t checks=0;uint32_t images=0;
    for(uint32_t repeat=0;repeat<2;++repeat) {
        const auto before=gpu.stats().pipelineBuilds;
        for(uint32_t seed:{0u,1u,127u,255u})for(int ref:{-1,0,1,127,255})
        for(uint32_t reversed=0;reversed<2;++reversed)for(uint32_t equal=0;equal<2;++equal) {
            draw.reversedDepth=reversed;
            draw.stencilReference=ref<0?std::nullopt:std::optional<uint32_t>(uint32_t(ref));
            const float z=equal?.5f:(reversed?.75f:.25f);
            Programs::Resources resources;resources.pushConstants={std::bit_cast<uint32_t>(z),std::bit_cast<uint32_t>(z),0};
            gpu.clearTargets(*source,true,.5f,seed);gpu.clearTargets(*target,true,.125f,seed^255);
            const auto counters=gpu.stats();gpu.beginBatch();
            gpu.copySurface(source->depth,target->depth);gpu.draw(draw,resources);
            if(gpu.stats().submissions!=counters.submissions||gpu.stats().imageReadbacks!=counters.imageReadbacks)
                throw std::runtime_error("stencil draw submitted/read back inside batch");
            auto retained=gpu.endBatch();
            std::array<std::vector<uint32_t>,1> colour;std::vector<uint32_t> depth;std::vector<uint8_t> stencil;
            for(uint32_t load=0;load<2;++load) {
                if(load){gpu.clearTargets(*target,false);gpu.draw(draw,resources);}
                gpu.readTargets(*target,colour,depth);gpu.readStencil(*target,stencil);
                for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x) {
                    const auto p=size_t(y)*W+x;
                    const bool pass=(ref<0||uint32_t(ref)==seed)&&x>=2&&x<W-2&&y>=1&&y<H-1;
                    if(colour[0][p]!=std::bit_cast<uint32_t>(pass?.5f:0.f)||
                       depth[p]!=std::bit_cast<uint32_t>(pass?z:.5f)||stencil[p]!=seed)
                        throw std::runtime_error("native EQUAL/KEEP stencil, depth, copy or colour-only clear differs");
                    checks+=3;
                }
            }
            if(!repeat&&!reversed&&!equal&&((seed==0)||(seed==1&&ref==1))&&!output.empty()) {
                std::vector<uint8_t> rgb(W*H*3);
                for(size_t p=0;p<size_t(W)*H;++p)for(size_t c=0;c<3;++c)rgb[p*3+c]=colour[0][p]?255:0;
                const auto path=(output/("stencil"+std::to_string(images++)+".png")).string();
                if(!stbi_write_png(path.c_str(),W,H,3,rgb.data(),W*3))throw std::runtime_error("stencil PNG write");
            }
        }
        if(repeat&&gpu.stats().pipelineBuilds!=before)throw std::runtime_error("restored stencil/format state rebuilt pipelines");
    }
    // The depth-only borrowed boundary preserves the same stencil plane without owning it.
    gpu.clearTargets(*target,true,.5f,127);
    draw.resident=nullptr;draw.borrowedDepth=&target->depth;draw.fs=nullptr;draw.stencilReference=127;
    Programs::Resources resources;resources.pushConstants={std::bit_cast<uint32_t>(.75f),0,0};
    gpu.draw(draw,resources);
    std::array<std::vector<uint32_t>,1> colour;std::vector<uint32_t> depth;std::vector<uint8_t> stencil;
    gpu.readTargets(*target,colour,depth);gpu.readStencil(*target,stencil);
    for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x) {
        const auto p=size_t(y)*W+x;const bool inside=x>=2&&x<W-2&&y>=1&&y<H-1;
        if(depth[p]!=std::bit_cast<uint32_t>(inside?.75f:.5f)||stencil[p]!=127)
            throw std::runtime_error("borrowed stencil depth differs");
        checks+=2;
    }
    const auto before=gpu.stats();uint32_t guards=0;
    const auto invalid=[&](auto call){try{call();}catch(const std::invalid_argument&){++guards;}};
    invalid([&]{draw.borrowedDepth=&depthOnly->depth;gpu.draw(draw,resources);});
    invalid([&]{draw.borrowedDepth=&target->depth;draw.stencilReference=256;gpu.draw(draw,resources);});
    invalid([&]{draw.borrowedDepth=nullptr;draw.stencilReference=0;gpu.draw(draw,resources);});
    invalid([&]{gpu.createTargets(W,H,{},VK_FORMAT_D16_UNORM);});
    invalid([&]{gpu.clearTargets(*target,true,0,256);});
    invalid([&]{gpu.readStencil(*depthOnly,stencil);});
    if(guards!=6||gpu.stats().submissions!=before.submissions||gpu.stats().pipelineBuilds!=before.pipelineBuilds)
        throw std::runtime_error("stencil validation ran after GPU work");
    std::printf("Actual stencil:160 EQUAL/disabled/reference/reversed/equal-depth cases + LOAD/copy/colour-only clear, %llu exact colour/depth/stencil checks0; borrowed plane, restored pipelines0, guards%u\n",
                (unsigned long long)checks,guards);
}
}
int main(int argc,char** argv) {
    Context context({},true);Programs gpu(context);
    const std::filesystem::path output=argc>1?argv[1]:"";
    if(!output.empty())std::filesystem::create_directories(output);
    checkAtlas(context,gpu,output);
    checkStencil(gpu,output);
    constexpr uint32_t W=126,H=94,S=64,C=64,mips=7;
    std::mt19937 random(0x951724);
    std::uniform_real_distribution<float> unit(0,1);
    std::vector<float> atlas(S*S*4),depth(W*H);
    for(size_t i=0;i<atlas.size();++i)atlas[i]=.15f+.7f*unit(random);
    // Different colours per mip make an accidental compute/lod0 replacement fail this comparison.
    std::vector<uint8_t> cloud;
    for(uint32_t mip=0;mip<mips;++mip)for(uint32_t i=0;i<(C>>mip)*(C>>mip);++i) {
        cloud.push_back(0);cloud.push_back(uint8_t(24+25*mip+(random()%37)));cloud.push_back(0);cloud.push_back(255);
    }
    auto atlasBytes=bytes(atlas);
    auto atlasTexture=gpu.createTexture({{1,1},VK_FORMAT_D32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,S,S*4,1,1,1,&atlasBytes});
    auto cloudTexture=gpu.createTexture({{1,2},VK_FORMAT_R8G8B8A8_UNORM,VK_IMAGE_VIEW_TYPE_2D,C,C,1,1,mips,&cloud});
    auto atlasSurface=borrowed(*atlasTexture,VK_FORMAT_D32_SFLOAT,S,S*4);
    auto cloudSurface=borrowed(*cloudTexture,VK_FORMAT_R8G8B8A8_UNORM,C,C);
    const VkFormat packedFormat=VK_FORMAT_R32_UINT,floatFormat=VK_FORMAT_R32G32B32A32_SFLOAT;
    auto native=gpu.createTargets(W,H,{&packedFormat,1});
    uint64_t checks=0;uint32_t maximumDifference=0;float maximumDecodeError=0;
    for(int test=0;test<24;++test) {
        Globals globals{};
        globals.camPos[0]=float(test*113-1100),globals.camPos[1]=float(1300-test*75),globals.camPos[2]=80+test*11.f;
        globals.camRight[0]=.9f,globals.camUp[2]=.7f,globals.camForward[1]=1;
        globals.projParams[0]=.25f,globals.projParams[2]=float(test%5-2)/W,globals.projParams[3]=float(test%3-1)/H;
        // Rotated sun-space, nested extents, independent depth ranges. Select every cascade and outer fade.
        for(int c=0;c<4;++c) {
            const float r=35.f*float(1<<c);
            auto* m=globals.shadowMat[c];
            m[0]=.8f/r,m[4]=.6f/r,m[1]=-.6f/r,m[5]=.8f/r,m[10]=.002f;
            m[12]=-(.8f*globals.camPos[0]+.6f*globals.camPos[1])/r;
            m[13]=-(-.6f*globals.camPos[0]+.8f*globals.camPos[1]+r*.4f)/r;
            m[14]=.15f+float(c)*.04f;m[15]=1;
        }
        globals.shadowParams[0]=1.f/S,globals.shadowParams[1]=1.5f,globals.shadowParams[2]=150,globals.shadowParams[3]=500;
        globals.cloudShadowParams={.12f,.68f,.15f,float(test)*.019f};
        globals.fogShadowParams={-.002f,1.2f,test%4?.25f:0.f,0};
        for(uint32_t y=0;y<H;++y)for(uint32_t x=0;x<W;++x) {
            const float viewZ=(test%2?10000.f:24.f)+float(x)*3.13f+float(y)*.73f;
            depth[size_t(y)*W+x]=(x+y+uint32_t(test))%19==0?0:.25f/viewZ;
        }
        auto depthBytes=bytes(depth);
        auto depthTexture=gpu.createTexture({{1,0},VK_FORMAT_D32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,W,H,1,1,1,&depthBytes});
        auto depthSurface=borrowed(*depthTexture,VK_FORMAT_D32_SFLOAT,W,H);
        HeroShadowFrame frame{};
        auto four=[](auto& dst,const float* src){std::copy_n(src,4,dst.begin());};
        four(frame.eye,globals.camPos);four(frame.right,globals.camRight);four(frame.up,globals.camUp);
        four(frame.forward,globals.camForward);four(frame.projection,globals.projParams);four(frame.shadowParams,globals.shadowParams);
        std::memcpy(frame.cascades.data(),globals.shadowMat,sizeof(globals.shadowMat));
        std::memcpy(frame.cloudParams.data(),&globals.cloudShadowParams,16);std::memcpy(frame.fogParams.data(),&globals.fogShadowParams,16);
        const auto before=gpu.stats();
        const VkCommandBuffer cb=context.begin();gpu.beginBatch(cb);
        resolveHeroShadow(gpu,frame,depthSurface,atlasSurface,cloudSurface,*native);
        auto retained=gpu.endBatch();
        if(!retained || gpu.stats().submissions!=before.submissions || gpu.stats().imageReadbacks!=before.imageReadbacks ||
           gpu.stats().imageUploads!=before.imageUploads)throw std::runtime_error("shadow bridge submitted/uploaded/read back inside frame");
        context.submitWait(cb);retained.reset();
        std::array<std::vector<uint32_t>,1> actual;std::vector<uint32_t> ignoredDepth;
        gpu.readTargets(*native,actual,ignoredDepth);
        // The world path keeps its full float result, including cloud derivatives and pre-existing shadow gaps.
        std::vector<uint32_t> constants((sizeof(globals)+3)/4);std::memcpy(constants.data(),&globals,sizeof(globals));
        Programs::Resources world;
        world.buffers={{{0,0},Programs::BufferKind::Uniform,&constants}};
        world.residentImages={{{2,4},&depthSurface},{{2,6},&atlasSurface},{{1,0},&cloudSurface}};
        world.samplers={{{0,2},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_LINEAR,VK_SAMPLER_ADDRESS_MODE_REPEAT,VK_COMPARE_OP_NEVER,16},
                        {{0,4},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_LESS_OR_EQUAL,0}};
        std::vector<uint32_t> reference;
        Programs::Draw draw{&vertex,&worldFragment,3,W,H,{{floatFormat,&reference}}};gpu.draw(draw,world);
        for(size_t p=0;p<depth.size();++p) {
            const float shadow=std::bit_cast<float>(reference[p*4+3]);
            const uint32_t expected=uint32_t(std::nearbyint(std::clamp(shadow,0.f,1.f)*4194303.f));
            const uint32_t value=actual[0][p],delta=value>expected?value-expected:expected-value;
            maximumDifference=std::max(maximumDifference,delta);
            const float decoded=float(value)*(1.f/4194303.f);
            maximumDecodeError=std::max(maximumDecodeError,std::abs(decoded-shadow));
            // The adapter and world evaluator use identical raster inputs; integer packing must be exact.
            if(delta || (value>>22) || (!depth[p] && value)) {
                std::fprintf(stderr,"shadow case%d pixel%zu: %08x/%08x float%.9g\n",test,p,value,expected,shadow);return 1;
            }
            ++checks;
        }
    }
    std::printf("GTA/native shadow: %llu packed comparisons/0, max packed difference%u, UNORM22 error%.9g; 24 external GPU frames with no submissions/readbacks/uploads\n",
                (unsigned long long)checks,maximumDifference,maximumDecodeError);
}
