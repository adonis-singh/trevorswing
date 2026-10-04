// Installed voxel/caster geometry stages on controlled stage inputs. Compare all
// voxel outputs and depth against independently projected/expanded source vertices.
#include "vk_programs.h"
#include "vk_msm2_hero.h"
#include "tse/render_device.h"
#include "msm2/programs.h"
#include "stb_image_write.h"
#include "capture_inputs.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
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
struct VoxelServices final:tse::Msm2VoxelServices {
    std::vector<uint32_t>& constants;
    std::array<uint32_t,4> entry{};
    uint32_t selectedRaster=UINT32_MAX,cached=UINT32_MAX;
    bool alignment;
    std::vector<uint32_t> order;
    VoxelServices(std::vector<uint32_t>& values,bool aligned):constants(values),alignment(aligned){}
    void depth(uint32_t index,uint32_t reference)override {
        if(index!=1||reference!=255)throw std::runtime_error("native voxel depth binding differs");order.push_back(19);
    }
    void cacheBlend(uint32_t index)override{cached=index;}
    void blend(uint32_t index,const std::array<uint32_t,4>& factor,uint32_t mask)override {
        if(index!=12||cached!=index||mask!=UINT32_MAX||factor!=std::array<uint32_t,4>{bits(1),bits(1),bits(1),bits(1)})
            throw std::runtime_error("native voxel blend/cache binding differs");
        order.push_back(17);
    }
    void raster(uint32_t index)override{selectedRaster=index;order.push_back(16);}
    bool aligned()override{order.push_back(13);return alignment;}
    std::span<uint8_t> uniform(uint32_t bytes,uint32_t slot,uint32_t flags,uint32_t stages)override {
        if(stages!=2||flags!=uint32_t(alignment?1:slot==8?31:0x11))
            throw std::runtime_error("native voxel allocation flags differ");
        if(bytes==32&&slot==8){order.push_back(20);return {reinterpret_cast<uint8_t*>(constants.data()),32};}
        if(bytes==16&&slot==1){order.push_back(14);return {reinterpret_cast<uint8_t*>(entry.data()),16};}
        throw std::runtime_error("unexpected native voxel uniform allocation");
    }
    void bindFx(std::span<uint8_t>,uint32_t)override{throw std::runtime_error("unexpected voxel fixture Fx input");}
};
void checkFragmentVolumes(Context& context,Programs& gpu,const std::vector<uint32_t>& geometry,
                         const std::vector<uint32_t>& pixel,const std::filesystem::path& output,
                         const tse::Msm2FixedStates* fixed=nullptr) {
    constexpr uint32_t size=8;
    std::array<std::unique_ptr<Programs::Volume>,6> volumes;
    std::array<std::vector<uint32_t>,6> expected;
    for(size_t v=0;v<6;++v) {
        volumes[v]=gpu.createVolume(size,size,size,VK_FORMAT_R32G32_UINT);
        expected[v].resize(size*size*size*2,0x12345678u+uint32_t(v));
        gpu.updateVolume(*volumes[v],{reinterpret_cast<const uint8_t*>(expected[v].data()),expected[v].size()*4});
    }
    auto targets=gpu.createTargets(size,size,{});
    std::vector<uint32_t> viewport(152),constants(8),input;
    viewport[33*4]=viewport[33*4+1]=viewport[33*4+2]=bits(float(size));
    Programs::Resources resources;
    resources.buffers={{{0,0},Programs::BufferKind::Uniform,&viewport},
        {{0,7},Programs::BufferKind::Uniform,&input},{{0,8},Programs::BufferKind::Uniform,&constants}};
    for(uint32_t v=0;v<6;++v)resources.residentImages.push_back({{5,v},&volumes[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
    Source source;
    constexpr std::array<std::array<float,2>,12> limits{{{0,1},{.5f,1.5f},{1.25f,2},{-1,.25f},
        {2,3},{4,4},{-2,-1},{1,1},{.75f,.75f},{2.5f,1.25f},{0,2},{-.5f,.5f}}};
    uint64_t checks=0,depthChecks=0,warmBuilds=0;uint32_t paired=0,single=0,conservative=0,ordinary=0;
    constexpr std::array<uint64_t,6> headers{0,uint64_t(1)<<40,uint64_t(0x80)<<48,
        uint64_t(0x250)<<48,(uint64_t(12)<<40)|(uint64_t(0x800)<<48),uint64_t(0x810)<<48};
    for(uint32_t frame=0;frame<12;++frame) {
        const float z=.5f+.0625f*float(frame%4);
        source.original[0]={-1,-1,z,1};source.original[1]={3,-1,z,1};source.original[2]={-1,3,z,1};
        if(frame%2)std::swap(source.original[1],source.original[2]);
        input=words(source);
        constants[1]=bits(.25f*float(frame+1));constants[4]=bits(limits[frame][0]);constants[5]=bits(limits[frame][1]);
        constants[6]=0x80000001u|((frame+1)<<16);
        uint32_t payload;
        uint32_t raster=UINT32_MAX;
        if(fixed) {
            std::array<uint8_t,0x30> entry{};const uint64_t header=headers[frame%headers.size()];
            std::memcpy(entry.data()+0x28,&header,8);std::array<std::span<uint8_t>,1> entries{{entry}};
            VoxelServices services(constants,frame%2);
            tse::msm2BindVoxelMaterial(entries,entry,0,6,0x11,services);
            if(services.order!=std::vector<uint32_t>{19,17,16,13,20,13,14})
                throw std::runtime_error("native voxel GPU composition order differs");
            raster=services.selectedRaster;
            // Independent packing from the controlled native header, not the generated b8 bytes.
            const uint32_t high=uint32_t(header>>48);
            const uint32_t multiplier=!(header&(uint64_t(127)<<40))&&!(high&0x80)?2:1;
            payload=(127*multiplier<<8)|((high&0x40)?4:0)|((high&0x200)?3:0);
        }else {
            const float clamped=std::min(std::max(std::min(std::max(1.f,limits[frame][0]),limits[frame][1]),0.f),2.f);
            payload=(uint32_t(clamped*127)<<8)|constants[6];
        }
        // Actual PS offsets are +/-1/sqrt(3)*.001 in volume-cell coordinates.
        // Pixel centres are x+.5,y+.5. Integer Z planes write both adjacent cells.
        const float cell=float(size)*(1-z);constexpr float epsilon=.0005773502634838223457f;
        const uint32_t lower=uint32_t(int(cell-epsilon)),upper=uint32_t(int(cell+epsilon));
        if(lower==upper)++single;else ++paired;
        for(auto& volume:expected)for(auto slice:{lower,upper})for(uint32_t y=0;y<size;++y)for(uint32_t x=0;x<size;++x) {
            const size_t at=((slice*size+y)*size+x)*2;volume[at]=0x3c000000;volume[at+1]=payload;
        }
        Programs::Draw draw{&vertex,&pixel,3,size,size,{},nullptr,nullptr,targets.get()};
        draw.gs=&geometry;draw.nativeClipY=true;
        if(fixed)tse::vk::msm2VoxelRasterDepth(draw,*fixed,raster);
        conservative+=draw.conservativeRaster;ordinary+=!draw.conservativeRaster;
        const float farDepth=fixed?(frame%2?.75f:.25f):1.f;
        const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);gpu.clearTargets(*targets,true,farDepth);
        gpu.draw(draw,resources);auto retained=gpu.endBatch();const auto after=gpu.stats();
        if(after.imageUploads!=before.imageUploads||after.imageReadbacks!=before.imageReadbacks||
           after.submissions!=before.submissions||after.volumeAllocations!=before.volumeAllocations)
            throw std::runtime_error("native fragment voxel pass left resident GPU storage");
        if(frame>=uint32_t(fixed?2:1))warmBuilds+=after.pipelineBuilds-before.pipelineBuilds;
        context.submitWait(cb);retained.reset();
        std::vector<uint8_t> first;
        for(size_t v=0;v<6;++v) {
            std::vector<uint8_t> actual;gpu.readVolume(*volumes[v],actual);
            if(actual.size()!=expected[v].size()*4||std::memcmp(actual.data(),expected[v].data(),actual.size()))
                throw std::runtime_error("native diagnostic voxel PS payload/cells/preservation differs");
            checks+=expected[v].size();if(!v)first=std::move(actual);
        }
        std::vector<uint32_t> depth;gpu.readTargets(*targets,{},depth);
        if(!std::all_of(depth.begin(),depth.end(),[&](uint32_t value){return value==bits(fixed?farDepth:.5f);}))
            throw std::runtime_error("native voxel GS/PS coverage or depth differs");
        depthChecks+=depth.size();
        if(!output.empty()) {
            std::vector<uint8_t> rgb(size*size*size*3,8);
            for(size_t p=0;p<size_t(size)*size*size;++p) {
                uint32_t value[2];std::memcpy(value,first.data()+p*8,8);
                if(value[0]==0x3c000000) {
                    const size_t x=(p%size)+(p/(size*size))*size,y=(p/size)%size,at=(y*size*size+x)*3;
                    rgb[at]=uint8_t(value[1]>>8);rgb[at+1]=uint8_t((value[1]>>16)*16);rgb[at+2]=192;
                }
            }
            const auto path=output/((fixed?"native-fragment":"fragment")+std::to_string(frame)+".png");
            if(!stbi_write_png(path.c_str(),size*size,size,3,rgb.data(),size*size*3))
                throw std::runtime_error("fragment volume PNG write");
        }
    }
    if(warmBuilds||!paired||!single)throw std::runtime_error("voxel fragment cache/two-cell coverage missing");
    if(fixed&&(!conservative||!ordinary))throw std::runtime_error("native voxel raster variants not both exercised");
    std::printf("native diagnostic voxel GS/PS%s:12 frames/%llu six-volume payload words/0 +%llu exact depth words/0;"
                "%u paired/%u single planes;%u conservative/%u ordinary;warm pipelines/volume allocations/GPU roundtrips0\n",
        fixed?" +original material/state binder":"",(unsigned long long)checks,(unsigned long long)depthChecks,paired,single,conservative,ordinary);
}
// Real captured global views/CBs, installed samplers and the regular voxel PS.
// Geometry, primary selection and voxel viewport are controlled: no captured voxel draw is claimed.
void checkVoxelEnvironment(Context& context,Programs& gpu,const std::vector<uint32_t>& geometry,
                           const tse::Msm2FixedStates& fixed,const std::string& install,
                           const std::filesystem::path& inputs,const std::filesystem::path& output) {
    uint32_t guards=0;
    if(output.empty())throw std::invalid_argument("environment fixture requires its diagnostic output directory");
    {std::ofstream file(output/"reject-zero.txt");file<<"1 65 0 zero texture2D\n";}
    bool rejected=false;
    try{test::CaptureDispatch bad;test::LoadBindings(output.string(),"reject-zero.txt",bad,bad.ours,true);}
    catch(const std::runtime_error&){rejected=true;}
    if(!rejected)throw std::runtime_error("strict environment reader accepted an undumped zero placeholder");
    ++guards;
    {std::ofstream file(output/"reject-bytes.bin",std::ios::binary);file.write("bad",3);}
    rejected=false;
    try{test::ReadFile<uint32_t>((output/"reject-bytes.bin").string());}catch(const std::runtime_error&){rejected=true;}
    if(!rejected)throw std::runtime_error("captured buffer reader truncated an incomplete word");
    ++guards;
    test::CaptureDispatch capture;test::LoadBindings(inputs.string(),"bindings.txt",capture,capture.ours,true);
    auto resources=capture.ours.resources;
    constexpr uint32_t size=8;
    constexpr std::array<uint32_t,19> globals{58,59,60,61,62,63,64,65,69,71,72,73,74,75,76,80,99,105,107};
    std::set<uint32_t> present;
    auto add=[&](Programs::At at){if(at.set!=1||at.element||!present.insert(at.binding).second)
        throw std::runtime_error("captured voxel global duplicate/layout differs");};
    std::vector<uint32_t>* viewport=nullptr;
    for(const auto& b:resources.buffers){
        if(b.at.set==1)add(b.at);
        else if(b.at.set!=0||b.at.element||(b.at.binding!=0&&b.at.binding!=6)||
                !b.data||b.kind!=Programs::BufferKind::Uniform||b.data->size()<(b.at.binding==0?152:296))
            throw std::runtime_error("captured voxel constant layout/data missing");
        else if(b.at.binding==0)viewport=b.data;
    }
    for(const auto& i:resources.images)add(i.at);
    if(resources.nullSampledImages.size()!=1||resources.nullSampledImages[0].set!=1||
       resources.nullSampledImages[0].binding!=99||resources.nullSampledImages[0].element)
        throw std::runtime_error("only the recorded actual-null global99 is allowed");
    add(resources.nullSampledImages[0]);
    if(!viewport||present!=std::set<uint32_t>(globals.begin(),globals.end())||resources.buffers.size()!=9||
       resources.images.size()!=11||!resources.samplers.empty()||!resources.storageImages.empty()||!resources.residentImages.empty())
        throw std::runtime_error("full captured voxel environment is incomplete");
    // Native b0 voxel dimensions are a separate controlled viewport, not the lighting capture's1920x1080 target.
    (*viewport)[33*4]=(*viewport)[33*4+1]=(*viewport)[33*4+2]=bits(float(size));
    (*viewport)[34*4]=(*viewport)[34*4+1]=bits(1.f/size);
    std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers;
    std::vector<std::unique_ptr<Programs::Texture>> textures;
    Programs::DeviceBuffer* viewportGpu=nullptr;
    for(auto& b:resources.buffers){buffers.push_back(gpu.createBuffer(*b.data));b.resident=buffers.back().get();
        if(b.at.set==0&&b.at.binding==0)viewportGpu=b.resident;}
    for(auto& i:resources.images){textures.push_back(gpu.createTexture(i));i.resident=textures.back().get();}
    const auto primary=std::find_if(resources.images.begin(),resources.images.end(),[](const auto& i){return i.at.binding==65;});
    if(primary==resources.images.end())throw std::runtime_error("captured primary fixture view absent");
    auto primaryView=*primary;primaryView.at={1,0};resources.images.push_back(primaryView);
    for(uint32_t index:{2u,4u,5u})resources.samplers.push_back(msm2Sampler({3,index},fixed.samplers[index]));
    const auto pixel=msm2::programs::CachedTranslate("data/engine/cache/msm2_programs",
        msm2::programs::ExeProgram(install,"PS_BaseMapMaterialVoxel"));
    std::array<std::unique_ptr<Programs::Volume>,6> actual,expected;
    for(size_t v=0;v<6;++v){actual[v]=gpu.createVolume(size,size,size,VK_FORMAT_R32G32_UINT);
        expected[v]=gpu.createVolume(size,size,size,VK_FORMAT_R32G32_UINT);gpu.clearVolume(*actual[v]);gpu.clearVolume(*expected[v]);}
    auto a=gpu.createTargets(size,size,{}),b=gpu.createTargets(size,size,{});
    std::vector<uint32_t> constants(8),input;resources.buffers.push_back({{0,7},Programs::BufferKind::Uniform,&input});
    resources.buffers.push_back({{0,8},Programs::BufferKind::Uniform,&constants});
    uint64_t checks=0,changed=0,coloured=0,nonfinite=0,warmBuilds=0;std::set<uint32_t> written;
    for(uint32_t frame=0;frame<12;++frame){
        const uint32_t axis=frame%3;const bool negative=(frame/3)%2;
        std::array<std::array<float,2>,3> xy{{{-.5f,-.375f},{.5f,-.375f},{-.5f,.625f}}};
        if(negative)std::swap(xy[1],xy[2]);
        Source source{};
        for(uint32_t i=0;i<3;++i){const auto[x,y]=xy[i];
            source.original[i]=axis==0?Point{.375f,x,(y+1)*.5f,1}:axis==1?Point{x,.375f,(y+1)*.5f,1}:Point{x,y,.375f,1};
            source.projected[i]={x,y,.5f,1};
            source.attributes[i*5]={.5f,.5f,.25f,0};
        }
        std::array<uint8_t,0x30> entry{};const uint64_t header=uint64_t(frame%3)<<40;
        std::memcpy(entry.data()+0x28,&header,8);std::array<std::span<uint8_t>,1> entries{{entry}};
        VoxelServices services(constants,frame%2);tse::msm2BindVoxelMaterial(entries,entry,0,6,0x11,services);
        source.normal[axis]=(negative?-1.f:1.f)*(axis==1?-1.f:1.f)*std::bit_cast<float>(constants[1]);input=words(source);
        auto ar=resources,br=resources;
        for(uint32_t v=0;v<6;++v){ar.residentImages.push_back({{5,v},&actual[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
            br.residentImages.push_back({{5,v},&expected[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});}
        Programs::Draw native{&vertex,&pixel,3,size,size,{},nullptr,nullptr,a.get()};native.gs=&geometry;native.nativeClipY=true;
        msm2VoxelRasterDepth(native,fixed,services.selectedRaster);
        auto reference=native;reference.vs=&referenceVertex;reference.gs=nullptr;reference.resident=b.get();
        const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);
        // Keep six captured far-range negative cases; six local voxel-camera cases must read lit GI.
        // Only fixture clip-range changes. The capture's eye/basis/world/light data remain actual.
        if(frame==6)(*viewport)[35*4+1]=bits(8.1f);
        gpu.updateBuffer(*viewportGpu,*viewport);
        for(size_t v=0;v<6;++v){gpu.clearVolume(*actual[v]);gpu.clearVolume(*expected[v]);}
        gpu.clearTargets(*a);gpu.clearTargets(*b);gpu.draw(native,ar);gpu.draw(reference,br);auto owner=gpu.endBatch();
        const auto after=gpu.stats();
        if(after.imageUploads!=before.imageUploads||after.imageReadbacks!=before.imageReadbacks||
           after.volumeAllocations!=before.volumeAllocations||after.submissions!=before.submissions)
            throw std::runtime_error("regular voxel environment left resident resources");
        if(frame>=2)warmBuilds+=after.pipelineBuilds-before.pipelineBuilds;
        context.submitWait(cb);owner.reset();
        std::vector<uint8_t> image(size*size*size*6*3,8);
        uint64_t frameChanged=0,frameColoured=0,frameNonfinite=0;
        std::ofstream raw(output/("environment"+std::to_string(frame)+".bin"),std::ios::binary);
        for(uint32_t v=0;v<6;++v){std::vector<uint8_t> x,y;gpu.readVolume(*actual[v],x);gpu.readVolume(*expected[v],y);
            if(x!=y)throw std::runtime_error("regular voxel PS native GS differs from independent projected inputs");
            checks+=x.size()/4;if(raw)raw.write(reinterpret_cast<const char*>(x.data()),std::streamsize(x.size()));
            for(size_t p=0;p<x.size()/8;++p){uint32_t packed[2];std::memcpy(packed,x.data()+p*8,8);
                if(packed[0]||packed[1]){++frameChanged;written.insert(v);
                    // Native PS packs half R/G in word0 high/low, B in word1 high (base-map.glsl _3795/_3804).
                    // Nonzero NaN payloads must never count as lit RGB.
                    const std::array<uint16_t,3> half{uint16_t(packed[0]>>16),uint16_t(packed[0]),uint16_t(packed[1]>>16)};
                    std::array<float,3> colour{};bool finite=true,positive=false;
                    for(size_t ch=0;ch<3;++ch){const auto h=half[ch];const uint32_t exponent=h>>10&31;
                        finite&=exponent!=31;
                        colour[ch]=(h&0x8000?-1.f:1.f)*std::ldexp(float(h&1023)+(exponent?1024.f:0.f),exponent?int(exponent)-25:-24);
                        positive|=colour[ch]>0;
                    }
                    frameNonfinite+=!finite;frameColoured+=finite&&positive;
                    const size_t x=p%size,y=p/size;
                    const size_t at=(y*size*6+v*size+x)*3;
                    for(size_t ch=0;ch<3;++ch){const float c=std::max(0.f,colour[ch]);
                        image[at+ch]=finite?uint8_t(std::lround(255*std::pow(c/(1+c),1/2.2f))):uint8_t(ch==1?0:255);
                    }}}
        }
        if(!frameChanged)throw std::runtime_error("regular captured-environment voxel PS wrote no cells");
        changed+=frameChanged;coloured+=frameColoured;nonfinite+=frameNonfinite;
        std::printf("regular voxel frame%u: %llu cells/%llu finite positive RGB/%llu nonfinite\n",frame,
            (unsigned long long)frameChanged,(unsigned long long)frameColoured,(unsigned long long)frameNonfinite);
        std::vector<uint32_t> az,bz;gpu.readTargets(*a,{},az);gpu.readTargets(*b,{},bz);
        if(az!=bz||!std::all_of(az.begin(),az.end(),[](auto x){return x==bits(1);}))
            throw std::runtime_error("native regular voxel depth/no-write state differs");
        checks+=az.size();
        if(!output.empty()&&!stbi_write_png((output/("environment"+std::to_string(frame)+".png")).c_str(),size*6,size*size,3,image.data(),size*6*3))
            throw std::runtime_error("regular voxel environment PNG write");
    }
    if(warmBuilds||written.size()!=6||!coloured||nonfinite)throw std::runtime_error("regular voxel warm pipeline/axis/finite lit-colour coverage incomplete");
    std::printf("regular PS_BaseMapMaterialVoxel:12 controlled frames/%llu six-volume+depth words0;19 actual captured globalviews/null99;"
                "%llu written cells/%llu finite positive RGB/all6 directions;%u input guards;installed samplers/native pass3 binder;warm pipelines0;no captured voxel draw\n",
        (unsigned long long)checks,(unsigned long long)changed,(unsigned long long)coloured,guards);
}
void checkConservative(Context& context,Programs& gpu,const tse::Msm2FixedStates& fixed) {
    constexpr uint32_t size=8;
    auto target=gpu.createTargets(size,size,{});
    Source source;
    constexpr std::array<std::array<float,2>,3> points{{{1.15f,1.15f},{1.35f,1.15f},{1.15f,1.35f}}};
    for(size_t i=0;i<3;++i)source.projected[i]={points[i][0]*2/size-1,1-points[i][1]*2/size,.5f,1};
    auto input=words(source);Programs::Resources resources;
    resources.buffers={{{0,7},Programs::BufferKind::Uniform,&input}};
    uint32_t guards=0;
    Programs::Draw draw{&referenceVertex,nullptr,3,size,size,{},nullptr,nullptr,target.get()};draw.nativeClipY=true;
    const auto reject=[&](auto operation){try{operation();}catch(const std::invalid_argument&){++guards;}};
    reject([&]{msm2VoxelRasterDepth(draw,fixed,0);});
    auto malformed=fixed;malformed.depth[1][1]=1;
    reject([&]{msm2VoxelRasterDepth(draw,malformed,23);});
    auto invalid=draw;invalid.depthCompare=VK_COMPARE_OP_MAX_ENUM;
    const auto beforeGuards=gpu.stats();reject([&]{gpu.draw(invalid,resources);});
    if(guards!=3||gpu.stats().pipelineBuilds!=beforeGuards.pipelineBuilds||gpu.stats().submissions!=beforeGuards.submissions)
        throw std::runtime_error("native voxel state guards did not reject before GPU work");
    uint64_t checks=0;
    constexpr bool conservative[]{false,true,true,false,true,true};
    constexpr VkCompareOp comparison[]{VK_COMPARE_OP_ALWAYS,VK_COMPARE_OP_ALWAYS,VK_COMPARE_OP_LESS,
        VK_COMPARE_OP_LESS,VK_COMPARE_OP_LESS,VK_COMPARE_OP_ALWAYS};
    for(uint32_t pass=0;pass<6;++pass) {
        draw.conservativeRaster=conservative[pass];draw.depthCompare=comparison[pass];
        const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);gpu.clearTargets(*target,true,.25f);
        gpu.draw(draw,resources);auto retained=gpu.endBatch();const auto after=gpu.stats();
        if((pass>=4&&after.pipelineBuilds!=before.pipelineBuilds)||after.imageUploads!=before.imageUploads||
           after.imageReadbacks!=before.imageReadbacks||after.submissions!=before.submissions)
            throw std::runtime_error("conservative pipeline restore rebuilt or left the GPU");
        context.submitWait(cb);retained.reset();
        std::vector<uint32_t> depth;gpu.readTargets(*target,{},depth);
        for(size_t p=0;p<depth.size();++p) {
            const uint32_t expected=bits(draw.conservativeRaster&&comparison[pass]==VK_COMPARE_OP_ALWAYS&&p==size+1?.5f:.25f);++checks;
            if(depth[p]!=expected)throw std::runtime_error("conservative subpixel-triangle coverage differs");
        }
    }
    std::printf("native conservative coverage:6 ordinary/overestimate/depth-LESS/depth-ALWAYS/restore frames/%llu exact depth words/0;"
                "subpixel triangle ordinary0/conservative1pixel;guards%u/3,warm pipelines0\n",(unsigned long long)checks,guards);
}
}
int main(int argc,char** argv) {
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    const std::string cache="data/engine/cache/msm2_programs";
    const auto voxelPrograms=tse::msm2GraphlessVoxelProgram(install,cache);
    const auto& voxel=voxelPrograms.gs;
    const auto caster=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"GS_ModelShadowCaster"));
    const auto diagnosticPixel=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"PS_InvalidMaterialVoxel"));
    const std::filesystem::path output=argc>=2?argv[1]:"";
    if(!output.empty())std::filesystem::create_directories(output);
    tse::GraphicsDevice device;const auto handle=device.handle();Context context({},true,&handle);Programs gpu(context);
    if(!handle.conservativeRasterization||context.conservativeRasterization!=handle.conservativeRasterization)
        throw std::runtime_error("shared conservative raster device capability unavailable or lost");
    const tse::Msm2FixedStates fixed(install,context.conservativeRasterization);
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
    checkFragmentVolumes(context,gpu,voxel,diagnosticPixel,output);
    checkFragmentVolumes(context,gpu,voxel,diagnosticPixel,output,&fixed);
    checkConservative(context,gpu,fixed);
    if(argc==3)checkVoxelEnvironment(context,gpu,voxel,fixed,install,argv[2],output);
}
