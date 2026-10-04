// Installed voxel/caster geometry stages on controlled stage inputs. Compare all
// voxel outputs and depth against independently projected/expanded source vertices.
#include "vk_programs.h"
#include "msm2/programs.h"
#include "stb_image_write.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
using namespace tse::vk;
namespace {
const std::vector<uint32_t> vertex={
#include "msm2_geometry_test.vert.inc"
},referenceVertex={
#include "msm2_geometry_reference.vert.inc"
},fragment={
#include "msm2_geometry_test.frag.inc"
};
using Point=std::array<float,4>;
struct Source {
    std::array<Point,48> original{},projected{};
    std::array<Point,15> attributes{};
    Point normal{};
};
std::vector<uint32_t> words(const Source& source) {
    std::vector<uint32_t> out(sizeof(source)/4);
    std::memcpy(out.data(),&source,sizeof(source));return out;
}
uint32_t bits(float value) {return std::bit_cast<uint32_t>(value);}
void compare(Programs& gpu,Programs::Targets& actual,Programs::Targets& expected,
             uint64_t& checks,const std::filesystem::path& png) {
    std::vector<std::vector<uint32_t>> a(actual.colour.size()),b(expected.colour.size());
    std::vector<uint32_t> az,bz;gpu.readTargets(actual,a,az);gpu.readTargets(expected,b,bz);
    uint64_t differences=0,covered=0;
    for(size_t i=0;i<a.size();++i)for(size_t word=0;word<a[i].size();++word)
        ++checks,differences+=a[i][word]!=b[i][word];
    for(size_t word=0;word<az.size();++word)
        ++checks,differences+=az[word]!=bz[word],covered+=az[word]!=bits(1);
    std::printf("geometry: %zu targets/%llu covered/%llu raw-word differences\n",a.size(),
        (unsigned long long)covered,(unsigned long long)differences);
    if(differences||!covered)throw std::runtime_error("native geometry stage differs or is empty");
    if(!png.empty()) {
        std::vector<uint8_t> rgb(az.size()*3);
        for(size_t p=0;p<az.size();++p)for(size_t c=0;c<3;++c) {
            const float value=a.empty()?1-std::bit_cast<float>(az[p]):std::bit_cast<float>(a[0][4*p+c]);
            rgb[3*p+c]=uint8_t(std::clamp(std::lround(value*255),0l,255l));
        }
        if(!stbi_write_png(png.c_str(),int(actual.width),int(actual.height),3,rgb.data(),int(actual.width*3)))
            throw std::runtime_error("geometry PNG write");
    }
}
void recordPair(Context& context,Programs& gpu,Programs::Draw actual,Programs::Draw expected,
                Programs::Resources& resources,Programs::Targets& a,Programs::Targets& b,
                bool warm,uint64_t& builds) {
    const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);
    gpu.clearTargets(a);gpu.clearTargets(b);gpu.draw(actual,resources);gpu.draw(expected,resources);
    auto retained=gpu.endBatch();const auto after=gpu.stats();
    if(after.submissions!=before.submissions||after.imageUploads!=before.imageUploads||
       after.imageReadbacks!=before.imageReadbacks)
        throw std::runtime_error("geometry resident phase performed a CPU roundtrip");
    if(warm)builds+=after.pipelineBuilds-before.pipelineBuilds;
    context.submitWait(cb);retained.reset();
}
}
int main(int argc,char** argv) {
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    const std::string cache="data/engine/cache/msm2_programs";
    const auto voxel=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"GS_DefaultMaterialVoxel"));
    const auto caster=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"GS_ModelShadowCaster"));
    const std::filesystem::path output=argc==2?argv[1]:"";
    if(!output.empty())std::filesystem::create_directories(output);
    Context context({},true);Programs gpu(context);
    constexpr uint32_t W=129,H=131;
    std::array<VkFormat,7> formats;formats.fill(VK_FORMAT_R32G32B32A32_SFLOAT);
    auto a=gpu.createTargets(W,H,formats),b=gpu.createTargets(W,H,formats);
    auto depthA=gpu.createTargets(W,H,{}),depthB=gpu.createTargets(W,H,{});
    uint64_t checks=0,depthChecks=0,warmBuilds=0;uint32_t guards=0;
    std::vector<uint32_t> geometryConstants(8),input;
    Programs::Resources resources;
    resources.buffers={{{0,7},Programs::BufferKind::Uniform,&input},
                       {{0,8},Programs::BufferKind::Uniform,&geometryConstants}};
    Source source;
    for(uint32_t frame=0;frame<12;++frame) {
        const uint32_t axis=frame%3;const bool negative=(frame/3)%2,flip=frame>=6;
        const float offset=float(frame/6)/16;
        std::array<std::array<float,2>,3> xy{{{-.5f+offset,-.375f},{.5f+offset,-.375f},{-.5f+offset,.625f}}};
        if(negative)std::swap(xy[1],xy[2]);
        for(size_t i=0;i<3;++i) {
            const auto [x,y]=xy[i];
            source.original[i]=axis==0?Point{.375f,x,(y+1)*.5f,1}:
                               axis==1?Point{x,.375f,(y+1)*.5f,1}:Point{x,y,.375f,1};
            source.projected[i]={x,y,.5f,1};
            for(size_t attribute=0;attribute<5;++attribute)
                source.attributes[i*5+attribute]={.125f*float(i+1),.0625f*float(attribute+1),
                                                 .125f*float(axis+1),.25f*float(i+1)};
        }
        const float scale=.25f*float(frame+1),sign=(negative?-1.f:1.f)*(axis==1?-1.f:1.f);
        source.normal={0,0,0,0};source.normal[axis]=sign*scale;
        geometryConstants[1]=bits(scale);input=words(source);
        Programs::Draw actual{&vertex,&fragment,3,W,H,{},nullptr,nullptr,a.get()};
        actual.gs=&voxel;actual.nativeClipY=flip;
        Programs::Draw expected=actual;expected.vs=&referenceVertex;expected.gs=nullptr;expected.resident=b.get();
        recordPair(context,gpu,actual,expected,resources,*a,*b,frame>0,warmBuilds);
        compare(gpu,*a,*b,checks,output.empty()?output:output/("voxel"+std::to_string(frame)+".png"));
        if(frame==0) {
            std::vector<uint32_t> empty;auto invalid=actual;invalid.gs=&empty;
            const auto before=gpu.stats();bool rejected=false;
            try{gpu.draw(invalid,resources);}catch(const std::invalid_argument&){rejected=true;}
            if(!rejected||gpu.stats().pipelineBuilds!=before.pipelineBuilds)
                throw std::runtime_error("empty geometry program was not rejected before allocation");
            ++guards;
        }
    }
    // The same VS, resources and depth attachments must distinguish voxel GS,
    // caster GS and an absent GS in their pipeline identity. Restore all three.
    for(uint32_t cycle=0;cycle<2;++cycle)for(uint32_t stage=0;stage<3;++stage) {
        source={};source.original[0]={-.5f,-.375f,.375f,1};
        source.original[1]={.5f,-.375f,.375f,1};source.original[2]={-.5f,.625f,.375f,1};
        uint32_t referenceCount=3;
        if(stage==1) {
            // Original GS_ModelShadowCaster emits one eighteen-vertex strip,
            // with vertex-i offset float(i)*1e-6 in each XYZ, layer0. Independently
            // expand its sixteen triangles, preserving strip winding/order.
            std::array<Point,18> strip;
            for(uint32_t i=0;i<18;++i) {
                strip[i]=source.original[i%3];const float shift=float(i)*1e-6f;
                for(uint32_t c=0;c<3;++c)strip[i][c]+=shift;
            }
            referenceCount=48;
            for(uint32_t t=0;t<16;++t) {
                const uint32_t ids[]{t+(t%2),t+(1-t%2),t+2};
                for(uint32_t i=0;i<3;++i)source.projected[t*3+i]=strip[ids[i]];
            }
        } else for(uint32_t i=0;i<3;++i) {
            source.projected[i]=source.original[i];if(stage==0)source.projected[i][2]=.5f;
        }
        input=words(source);
        Programs::Draw actual{&vertex,nullptr,3,W,H,{},nullptr,nullptr,depthA.get()};
        actual.gs=stage==0?&voxel:stage==1?&caster:nullptr;
        Programs::Draw expected=actual;expected.vs=&referenceVertex;expected.gs=nullptr;
        expected.vertices=referenceCount;expected.resident=depthB.get();
        recordPair(context,gpu,actual,expected,resources,*depthA,*depthB,cycle>0,warmBuilds);
        compare(gpu,*depthA,*depthB,depthChecks,{});
    }
    if(warmBuilds)throw std::runtime_error("restored geometry stage rebuilt a pipeline");
    std::printf("native geometry:12 voxel frames/%llu attribute-colour-depth words/0;"
                "6 caster/voxel/absent stage frames/%llu depth words/0;%u guard;warm pipelines0\n",
        (unsigned long long)checks,(unsigned long long)depthChecks,guards);
}
