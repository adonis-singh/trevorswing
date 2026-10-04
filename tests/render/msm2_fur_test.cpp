// Original fur programs/resources on authored suit meshes: resident indexed shells
// versus independently expanded packed triangles and independently assembled bindings.
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <numeric>
#include "tse/renderer.h"
#include "msm2/programs.h"
#include "vk_msm2_hero.h"
#include "stb_image_write.h"
#include "capture_inputs.h"
#include <fstream>
using namespace tse;
using namespace tse::vk;
namespace {
uint32_t bits(float f) {return std::bit_cast<uint32_t>(f);}
VkFormat textureFormat(uint32_t format) {
    switch(format) {
        case 28:return VK_FORMAT_R8G8B8A8_UNORM;case 29:return VK_FORMAT_R8G8B8A8_SRGB;
        case 61:return VK_FORMAT_R8_UNORM;case 71:return VK_FORMAT_BC1_RGBA_UNORM_BLOCK;
        case 72:return VK_FORMAT_BC1_RGBA_SRGB_BLOCK;case 80:return VK_FORMAT_BC4_UNORM_BLOCK;
        case 83:return VK_FORMAT_BC5_UNORM_BLOCK;case 98:return VK_FORMAT_BC7_UNORM_BLOCK;
        case 99:return VK_FORMAT_BC7_SRGB_BLOCK;
        default:throw std::runtime_error("reference texture format "+std::to_string(format));
    }
}
void reference(Programs& gpu,Msm2Mesh& mesh,const FurGpu& material,const Msm2FurGpu& batch,
               const Msm2FurState& state,HeroFrame& frame,Programs::Targets& targets,uint32_t index,uint32_t objectIndex) {
    using K=Programs::BufferKind;
    auto resources=frame.globals;
    // Independent full-opacity native packet, including a nonzero scene identity.
    std::vector<uint32_t> draw{0,objectIndex,index<<18,0x10001000,0,0,0,0},model(20),constants(16);
    std::copy(batch.model.begin(),batch.model.end(),model.begin());
    std::copy(batch.material.begin(),batch.material.end(),constants.begin());
    resources.buffers.insert(resources.buffers.end(),{{{0,1},K::Uniform,&draw},{{0,4},K::Uniform,&model},
        {{0,2},K::Uniform,&constants},{{1,97},K::UniformTexel,&mesh.raw},{{1,101},K::UniformTexel,&mesh.subsets},
        {{1,102},K::UniformTexel,&frame.materials},{{1,103},K::UniformTexel,&frame.objects},
        {{1,104},K::UniformTexel,&frame.dynamics},
        {{1,78},K::UniformTexel,&mesh.vertices,VK_FORMAT_A2B10G10R10_UNORM_PACK32},
        {{1,79},K::UniformTexel,&mesh.vertices,VK_FORMAT_R16G16B16A16_SINT}});
    constexpr std::array<uint32_t,4> slots{0,1,3,4};
    const auto& source=*material.source->fur;
    for(size_t i=0;i<slots.size();++i) {
        const auto& texture=*source.textures[i];
        resources.images.push_back({{1,slots[i]},textureFormat(texture.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D,
            texture.width,texture.height,1,1,texture.mips,&texture.data});
        resources.images.back().resident=material.textures[i].get();
    }
    const auto& map=material.layerMap;
    resources.images.push_back({{1,2},VK_FORMAT_R8_UNORM,VK_IMAGE_VIEW_TYPE_2D_ARRAY,128,128,1,32,4,&map.data});
    resources.images.back().resident=material.layers.get();
    resources.samplers.assign(material.samplers.begin(),material.samplers.end());
    Programs::Draw d{&source.vs[batch.windShader],&source.ps,0,frame.width,frame.height,{},&mesh.indices,nullptr,&targets,true};
    d.nativeClipY=true;d.inclusiveDepth=true;d.instances=uint32_t(batch.instances);
    d.cull=state.raster<2?VK_CULL_MODE_BACK_BIT:VK_CULL_MODE_NONE;
    d.frontFace=(state.raster&1)?VK_FRONT_FACE_CLOCKWISE:VK_FRONT_FACE_COUNTER_CLOCKWISE;
    if(state.depth==12)d.stencilReference=state.stencilReference;
    gpu.draw(d,resources);
}
void save(const HeroTargets& image,uint32_t w,uint32_t h,const std::string& path) {
    std::vector<uint8_t> rgb(size_t(w)*h*3);
    for(size_t p=0;p<size_t(w)*h;++p)for(uint32_t c=0;c<3;++c) {
        const float q=float((image.colour[3][2*p]>>(8*c))&(c==2?127:255))/(c==2?127:255);
        const float x=q*q,s=x<=.0031308f?12.92f*x:1.055f*std::pow(x,1/2.4f)-.055f;
        rgb[p*3+c]=uint8_t(std::clamp(std::lround(s*255),0l,255l));
    }
    if(!stbi_write_png(path.c_str(),int(w),int(h),3,rgb.data(),int(w*3)))throw std::runtime_error("fur PNG write");
}
void casterReference(Programs& gpu,Msm2Mesh& mesh,const Msm2ShadowProgram& program,HeroFrame& frame,
                     const std::array<uint32_t,4>& entry,Programs::Surface& depth,VkRect2D region,bool inclusive) {
    using K=Programs::BufferKind;auto resources=frame.globals;
    std::vector<uint32_t> record(8);std::copy(entry.begin(),entry.end(),record.begin());
    resources.buffers.insert(resources.buffers.end(),{{{0,1},K::Uniform,&record},
        {{1,97},K::UniformTexel,&mesh.raw},{{1,101},K::UniformTexel,&mesh.subsets},
        {{1,102},K::UniformTexel,&frame.materials},{{1,103},K::UniformTexel,&frame.objects},
        {{1,79},K::UniformTexel,&mesh.vertices,VK_FORMAT_R16G16B16A16_SINT}});
    Programs::Draw draw{&program.vs,&program.ps,0,depth.width,depth.height,{},&mesh.indices};
    draw.borrowedDepth=&depth;draw.region=region;draw.inclusiveDepth=inclusive;gpu.draw(draw,resources);
}
void checkCaster(Context& context,Programs& gpu,Msm2Mesh& mesh,const msm2::assets::ModelMesh& input,
                 HeroGpu::Mesh& resident,const Msm2ShadowProgram& program,HeroFrame& frame,
                 const std::array<uint32_t,152>& viewport,const Vec3& target,float extent,
                 uint32_t index,uint64_t& checks,uint32_t& guards,const std::string& output) {
    std::array<float,16> projection{};projection[0]=1/extent;projection[9]=1/extent;
    projection[6]=-.25f/extent;projection[12]=-target.x/extent;projection[13]=-target.z/extent;
    projection[14]=.5f+.25f*target.y/extent;projection[15]=1;
    const auto shadowViewport=msm2ShadowViewport(viewport,projection);
    std::vector<uint32_t> vp(shadowViewport.begin(),shadowViewport.end());
    auto casterFrame=frame;casterFrame.globals={};casterFrame.reversedDepth=false;
    casterFrame.globals.buffers={{{0,0},Programs::BufferKind::Uniform,&vp}};
    auto actual=gpu.createTargets(frame.width,frame.height,{}),expected=gpu.createTargets(frame.width,frame.height,{});
    // Native type0 entries are controlled source inputs, not a live mesh collector.
    std::array<uint32_t,4> source{0,input.material<<18,bits(.37f),bits(.81f)},entry{};
    const std::array<std::span<uint8_t>,1> sources{{{reinterpret_cast<uint8_t*>(source.data()),16}}};
    const auto flags=msm2CasterEntries({reinterpret_cast<uint8_t*>(entry.data()),16},sources,0,0x17,true);
    if(flags!=1||entry!=source)throw std::runtime_error("native caster parameter composition differs");
    const VkRect2D region{{3+int(index%2)*4,5},{frame.width-13,frame.height-17}};
    const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);gpu.clearTargets(*actual,true,1);
    drawHeroGraphlessCasterMesh(gpu,mesh,program,entry,casterFrame,actual->depth,region,&resident,{std::nullopt,bool(index%2)});
    auto retained=gpu.endBatch();context.submitWait(cb);retained.reset();
    const auto after=gpu.stats();
    if(after.imageUploads!=before.imageUploads||after.imageReadbacks!=before.imageReadbacks||after.submissions!=before.submissions)
        throw std::runtime_error("resident graphless caster performed a CPU roundtrip");
    gpu.beginBatch();gpu.clearTargets(*expected,true,1);
    for(size_t first=0;first<input.idx.size();first+=60000) {
        const size_t count=std::min<size_t>(60000,input.idx.size()-first);auto expanded=input;
        expanded.skin.clear();expanded.skinClusters=0;expanded.verts.resize(count*16);expanded.idx.resize(count);
        std::iota(expanded.idx.begin(),expanded.idx.end(),uint16_t(0));
        for(size_t u=0;u<2;++u)expanded.uv[u].resize(count*input.uv[u].size()/(input.verts.size()/16));
        for(size_t i=0;i<count;++i) {
            const auto vertex=input.idx[first+i];std::memcpy(expanded.verts.data()+i*16,mesh.vertices.data()+vertex*4,16);
            for(size_t u=0;u<2;++u) {const size_t stride=input.uv[u].size()/(input.verts.size()/16);
                std::copy_n(input.uv[u].begin()+vertex*stride,stride,expanded.uv[u].begin()+i*stride);}
        }
        Msm2Mesh packed(expanded);casterReference(gpu,packed,program,casterFrame,entry,expected->depth,region,index%2);
    }
    gpu.endBatch();std::vector<uint32_t> a,b;gpu.readTargets(*actual,{},a);gpu.readTargets(*expected,{},b);
    size_t differences=0,covered=0;for(size_t pixel=0;pixel<a.size();++pixel) {
        ++checks;differences+=a[pixel]!=b[pixel];covered+=a[pixel]!=bits(1);
        const size_t x=pixel%frame.width,y=pixel/frame.width;
        if((x<size_t(region.offset.x)||x>=size_t(region.offset.x)+region.extent.width||
            y<size_t(region.offset.y)||y>=size_t(region.offset.y)+region.extent.height)&&a[pixel]!=bits(1))
            throw std::runtime_error("native caster modified atlas guard bands");
    }
    std::printf("graphless caster%u:coverage%zu/%zu depth differences\n",index,covered,differences);
    if(differences||!covered)throw std::runtime_error("native graphless caster empty or differs from expanded source");
    if(!output.empty()) {
        std::vector<uint8_t> rgb(a.size()*3);
        for(size_t p=0;p<a.size();++p)for(size_t c=0;c<3;++c)
            rgb[p*3+c]=uint8_t(std::clamp(std::lround((1-std::bit_cast<float>(a[p]))*255),0l,255l));
        const auto path=output+"/caster"+std::to_string(index)+".png";
        if(!stbi_write_png(path.c_str(),int(frame.width),int(frame.height),3,rgb.data(),int(frame.width*3)))
            throw std::runtime_error("native caster PNG write");
    }
    if(index==0) {
        auto reject=[&](auto change){auto invalid=program;auto invalidEntry=entry;change(invalid,invalidEntry);
            bool threw=false;try{drawHeroGraphlessCasterMesh(gpu,mesh,invalid,invalidEntry,casterFrame,actual->depth,region,&resident);}
            catch(const std::invalid_argument&){threw=true;}if(!threw)throw std::runtime_error("invalid native caster accepted");++guards;};
        reject([](auto& p,auto&){p.flags=0x40;});reject([](auto& p,auto&){p.resources=1;});
        reject([](auto& p,auto&){p.ps.clear();});reject([](auto& p,auto&){p.vs.clear();});
        reject([](auto&,auto& e){e[1]|=0x3ffff;});
    }
}
// Authored packed triangle, native skin output, original VS/GS/regular PS. The
// environment is an actual frame capture; projection/actor/primitive are explicit
// controlled fixture inputs, not a captured voxel pass or a live Actor collector.
struct VoxelFixture {
    test::CaptureDispatch capture;
    Programs::Resources globals;
    std::vector<uint32_t> viewport,procedural=std::vector<uint32_t>(56,0x3f000000),
        cleared=std::vector<uint32_t>(48),source=std::vector<uint32_t>(4,0x13572468),constants=std::vector<uint32_t>(8);
    std::vector<std::unique_ptr<Programs::DeviceBuffer>> buffers;
    std::vector<std::unique_ptr<Programs::Texture>> textures;
    std::array<std::unique_ptr<Programs::Volume>,6> actual,expected;
    std::unique_ptr<Programs::Targets> a,b;
    Msm2VoxelProgram program;
    uint64_t checks=0,cells=0,lit=0,warm=0;
    uint32_t frames=0,guards=0;
    static constexpr uint32_t size=16;
    VoxelFixture(Programs& gpu,const std::string& inputs,const std::string& install,const std::string& cache) {
        test::LoadBindings(inputs,"bindings.txt",capture,capture.ours,true);globals=capture.ours.resources;
        for(auto& buffer:globals.buffers) {
            if(buffer.at.set==0&&buffer.at.binding==0) {
                if(!buffer.data||buffer.data->size()!=152)throw std::runtime_error("voxel captured viewport absent");
                viewport=*buffer.data;buffer.data=&viewport;
            }else {buffers.push_back(gpu.createBuffer(*buffer.data));buffer.resident=buffers.back().get();}
        }
        if(viewport.empty())throw std::runtime_error("voxel captured viewport missing");
        for(auto& image:globals.images){textures.push_back(gpu.createTexture(image));image.resident=textures.back().get();}
        program=msm2GraphlessVoxelProgram(install,cache);
        //2b08dc0 overrides2ae81c0's graphless pixel selection with this original program.
        program.ps=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"PS_BaseMapMaterialVoxel"));
        for(size_t v=0;v<6;++v) {
            actual[v]=gpu.createVolume(size,size,size,VK_FORMAT_R32G32_UINT);
            expected[v]=gpu.createVolume(size,size,size,VK_FORMAT_R32G32_UINT);
        }
        a=gpu.createTargets(size,size,{});b=gpu.createTargets(size,size,{});
        constants[1]=bits(1);constants[4]=bits(0);constants[5]=bits(2);
    }
    void check(Context& context,Programs& gpu,Msm2Hero& hero,Msm2Mesh& mesh,const msm2::assets::ModelMesh& input,
               const FurGpu& fur,const Msm2FixedStates& fixed,const std::array<uint16_t,256>& dither,
               HeroGpu::Mesh& resident,const std::string& output) {
        auto point=[&](size_t i){std::array<float,3> p{};for(size_t c=0;c<3;++c){int16_t q;
            std::memcpy(&q,reinterpret_cast<const uint8_t*>(mesh.vertices.data())+size_t(input.idx[i])*16+c*2,2);
            p[c]=q*input.positionScale;}return p;};
        size_t first=0;float largest=0;
        for(size_t i=0;i+2<input.idx.size();i+=3) {
            const auto p=point(i),q=point(i+1),r=point(i+2);
            const std::array<float,3> u{q[0]-p[0],q[1]-p[1],q[2]-p[2]},v{r[0]-p[0],r[1]-p[1],r[2]-p[2]};
            const float x=u[1]*v[2]-u[2]*v[1],y=u[2]*v[0]-u[0]*v[2],z=u[0]*v[1]-u[1]*v[0];
            const float area=x*x+y*y+z*z;if(area>largest){largest=area;first=i;}
        }
        if(!largest)throw std::runtime_error("authored voxel triangle degenerate");
        std::array<std::array<float,3>,3> points{point(first),point(first+1),point(first+2)};
        std::array<float,3> centre{};float extent=.0001f;
        for(size_t c=0;c<3;++c){centre[c]=(points[0][c]+points[1][c]+points[2][c])/3;
            for(const auto& p:points)extent=std::max(extent,std::abs(p[c]-centre[c]));}
        Msm2Matrix world{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        for(size_t c=0;c<3;++c)world[12+c]=std::bit_cast<float>(viewport[12+c])-centre[c];
        Msm2HeroObject object{{},world};msm2InitSceneObject(object.placed,world);object.placed[0xa0]=1;
        const auto scene=msm2HeroScene(hero,{&object,1},Msm2MaterialSettings::Defaults(),dither);
        HeroFrame frame{size,size,globals,scene.materials,scene.objects,scene.dynamics,{}};
        frame.objects.insert(frame.objects.end(),scene.objects.begin(),scene.objects.end());
        frame.dynamics.insert(frame.dynamics.end(),scene.dynamics.begin(),scene.dynamics.end());
        std::fill(viewport.begin()+16,viewport.begin()+32,0);
        viewport[16]=viewport[21]=bits(.75f/extent);viewport[26]=bits(.375f/extent);
        viewport[30]=bits(.5f);viewport[31]=bits(1);
        viewport[132]=viewport[133]=viewport[134]=bits(float(size));viewport[136]=viewport[137]=bits(1.f/size);
        auto extras=Programs::Resources{};using K=Programs::BufferKind;
        //2ae7db0 type2/mode0 clears native b11. Standard packed flags0 never
        // read b3/t68, but their distinct sentinel descriptors are still explicit.
        extras.buffers={{{0,3},K::Uniform,&procedural},{{0,8},K::Uniform,&constants},{{0,11},K::Uniform,&cleared},
                        {{1,68},K::UniformTexel,&source}};
        const auto& primary=*fur.source->fur->textures[0];
        extras.images={{{1,0},textureFormat(primary.dxgiFormat),VK_IMAGE_VIEW_TYPE_2D,primary.width,primary.height,
                         1,1,primary.mips,&primary.data}};extras.images[0].resident=fur.textures[0].get();
        for(uint32_t slot:{2u,4u,5u})extras.samplers.push_back(msm2Sampler({3,slot},fixed.samplers[slot]));
        for(uint32_t v=0;v<6;++v)extras.residentImages.push_back({{5,v},&actual[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
        const HeroVoxelDraw draw{{0,frames%2,uint32_t(input.material)<<18,0x10001000},3,1,uint32_t(first),
                                 int32_t(frames%3),frames%2,frames%2?23u:2u};
        const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);
        for(auto& volume:actual)gpu.clearVolume(*volume);gpu.clearTargets(*a,true,.25f);
        if(drawHeroVoxelMesh(gpu,mesh,program,draw,frame,*a,fixed,extras,&resident)!=1)
            throw std::runtime_error("native packed voxel draw omitted");
        auto owner=gpu.endBatch();const auto after=gpu.stats();context.submitWait(cb);owner.reset();
        if(after.imageUploads!=before.imageUploads||after.imageReadbacks!=before.imageReadbacks||
           after.volumeAllocations!=before.volumeAllocations||after.submissions!=before.submissions)
            throw std::runtime_error("native packed voxel resident draw left GPU");
        if(frames>=2)warm+=after.pipelineBuilds-before.pipelineBuilds;
        // Independent original triangle expansion and resource assembly; no
        // production drawMesh helper is used on the reference side.
        auto expanded=input;expanded.skin.clear();expanded.skinClusters=0;expanded.verts.resize(48);expanded.idx={0,1,2};
        for(size_t u=0;u<2;++u)expanded.uv[u].resize(3*input.uv[u].size()/(input.verts.size()/16));
        for(size_t i=0;i<3;++i){const auto v=input.idx[first+i];std::memcpy(expanded.verts.data()+16*i,mesh.vertices.data()+4*v,16);
            for(size_t u=0;u<2;++u){const size_t stride=input.uv[u].size()/(input.verts.size()/16);
                std::copy_n(input.uv[u].begin()+v*stride,stride,expanded.uv[u].begin()+i*stride);}}
        Msm2Mesh packed(expanded);std::vector<uint32_t> entry(8);std::copy(draw.entry.begin(),draw.entry.end(),entry.begin());
        auto r=frame.globals;r.buffers.insert(r.buffers.end(),extras.buffers.begin(),extras.buffers.end());
        r.images=frame.globals.images;r.images.insert(r.images.end(),extras.images.begin(),extras.images.end());r.samplers=extras.samplers;
        r.buffers.insert(r.buffers.end(),{{{0,1},K::Uniform,&entry},{{1,77},K::UniformTexel,&packed.raw,VK_FORMAT_R8G8B8A8_UNORM},
            {{1,96},K::UniformTexel,&packed.raw,VK_FORMAT_R16G16B16A16_SFLOAT},{{1,97},K::UniformTexel,&packed.raw},
            {{1,78},K::UniformTexel,&packed.vertices,VK_FORMAT_A2B10G10R10_UNORM_PACK32},
            {{1,79},K::UniformTexel,&packed.vertices,VK_FORMAT_R16G16B16A16_SINT},{{1,101},K::UniformTexel,&packed.subsets},
            {{1,102},K::UniformTexel,&frame.materials},{{1,103},K::UniformTexel,&frame.objects}});
        for(uint32_t v=0;v<6;++v)r.residentImages.push_back({{5,v},&expected[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
        Programs::Draw reference{&program.vs,&program.ps,0,size,size,{},&packed.indices,nullptr,b.get()};
        reference.gs=&program.gs;reference.nativeClipY=true;reference.firstInstance=draw.firstInstance;
        msm2VoxelRasterDepth(reference,fixed,draw.rasterIndex);
        gpu.beginBatch();for(auto& volume:expected)gpu.clearVolume(*volume);gpu.clearTargets(*b,true,.25f);gpu.draw(reference,r);gpu.endBatch();
        uint64_t changed=0,positive=0;std::vector<uint8_t> image(size*size*size*6*3,8);
        for(uint32_t v=0;v<6;++v){std::vector<uint8_t> x,y;gpu.readVolume(*actual[v],x);gpu.readVolume(*expected[v],y);
            checks+=x.size()/4;if(x!=y)throw std::runtime_error("authored packed voxel differs from expanded original triangle");
            for(size_t p=0;p<x.size()/8;++p){uint32_t words[2];std::memcpy(words,x.data()+p*8,8);if(!words[0]&&!words[1])continue;
                ++changed;const std::array<uint16_t,3> half{uint16_t(words[0]>>16),uint16_t(words[0]),uint16_t(words[1]>>16)};
                bool litPixel=false;for(size_t c=0;c<3;++c){const auto h=half[c];const uint32_t exponent=(h>>10)&31;
                    if(exponent==31)throw std::runtime_error("authored voxel RGB nonfinite");
                    const float colour=(h&0x8000?-1.f:1.f)*std::ldexp(float(h&1023)+(exponent?1024.f:0.f),exponent?int(exponent)-25:-24);
                    litPixel|=colour>0;const float q=std::max(0.f,colour);
                    image[((p/size*size*6)+(v*size)+(p%size))*3+c]=uint8_t(std::lround(255*std::pow(q/(1+q),1/2.2f)));}
                positive+=litPixel;}}
        std::vector<uint32_t> z,rz;gpu.readTargets(*a,{},z);gpu.readTargets(*b,{},rz);checks+=z.size();
        if(z!=rz||!std::all_of(z.begin(),z.end(),[](auto x){return x==bits(.25f);})||!changed||!positive)
            throw std::runtime_error("authored voxel depth/no-write or positive lighting proof failed");
        cells+=changed;lit+=positive;
        std::printf("authored voxel%u triangle%zu/base%d/instance%u raster%u: %llu cells/%llu finite lit/words0\n",
            frames,first/3,draw.baseVertex,draw.firstInstance,draw.rasterIndex,(unsigned long long)changed,(unsigned long long)positive);
        if(!output.empty()&&!stbi_write_png((output+"/voxel"+std::to_string(frames)+".png").c_str(),size*6,size*size,3,image.data(),size*6*3))
            throw std::runtime_error("authored voxel PNG write");
        if(!frames) {
            const auto stats=gpu.stats();auto reject=[&](auto mutate){auto bad=draw;auto resource=extras;auto p=program;
                mutate(bad,resource,p);bool rejected=false;try{drawHeroVoxelMesh(gpu,mesh,p,bad,frame,*a,fixed,resource,&resident);}
                catch(const std::invalid_argument&){rejected=true;}if(!rejected)throw std::runtime_error("invalid authored voxel accepted");++guards;};
            reject([](auto& d,auto&,auto&){d.entry[0]=2;});reject([](auto& d,auto&,auto&){d.firstIndex=UINT32_MAX;});
            reject([](auto& d,auto&,auto&){d.instances=2;});reject([](auto&,auto&,auto& p){p.gs.clear();});
            reject([](auto&,auto& r,auto&){r.buffers.erase(r.buffers.begin());});
            reject([](auto&,auto& r,auto&){r.residentImages.pop_back();});reject([](auto&,auto& r,auto&){r.samplers.pop_back();});
            reject([](auto&,auto& r,auto&){r.images.clear();});
            if(gpu.stats().pipelineBuilds!=stats.pipelineBuilds||gpu.stats().submissions!=stats.submissions)
                throw std::runtime_error("authored voxel guard mutated GPU");
        }
        ++frames;
    }
};

}
int main(int argc,char** argv) {
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2",cache="data/engine/cache/msm2_programs";
    const msm2::assets::Archives archives(install);
    const auto catalogue=msm2::LoadSuitCatalogue(archives);
    const Msm2FixedStates fixed(install);const auto map=msm2FurLayerMap();
    const Msm2LightingLookups lookups(archives,install);
    const auto skin=msm2::programs::CachedTranslate(cache,msm2::programs::ExeProgram(install,"CS_ModelSkinning"));
    const auto caster=msm2GraphlessCasterProgram(install,cache);
    Context context({},true);Programs gpu(context);
    std::unique_ptr<VoxelFixture> voxel;
    if(argc>2)voxel=std::make_unique<VoxelFixture>(gpu,argv[2],install,cache);
    constexpr uint32_t w=320,h=384;
    const auto dither=msm2ObjectDither(install);
    uint64_t checks=0,differences=0,casterChecks=0;uint32_t frames=0,guards=0,casterGuards=0;
    for(const std::string family:{"hero_spiderman_miles_theend","hero_spiderman_flyfresh","hero_spiderman_miles_flyfresh"}) {
        std::optional<msm2::SuitLook> selected;
        for(const auto& suit:catalogue) {
            auto look=msm2::ResolveSuit(archives,suit,nullptr);
            for(const auto& part:look.parts)if(part.model.find(family)!=std::string::npos) {
                const auto path=part.model.ends_with(".actor")?msm2::assets::ActorModel(archives,part.model):part.model;
                const auto model=msm2::assets::LoadModel(archives,path);
                bool fur=false;
                for(size_t m=0;m<model.materials.size();++m) {
                    auto material=model.materials[m];
                    for(const auto& override:look.materials)if(override.slot==model.materialNames[m])material=override.material;
                    if(!material.empty())fur|=msm2::assets::LoadMaterial(archives,material).fur.has_value();
                }
                if(fur) {look.parts={part};selected=std::move(look);break;}
            }
            if(selected)break;
        }
        if(!selected)throw std::runtime_error("authored fur suit absent: "+family);
        Msm2Hero hero(archives,*selected,cache,install);auto& part=hero.parts.at(0);
        size_t meshIndex=part.meshes.size(),largest=0;
        for(size_t i=0;i<part.meshes.size();++i)if(part.materials[part.model.meshes[i].material].fur && part.meshes[i].indices.size()>largest)
            meshIndex=i,largest=part.meshes[i].indices.size();
        if(meshIndex==part.meshes.size())throw std::runtime_error("authored fur mesh absent");
        auto& input=part.model.meshes[meshIndex];auto& mesh=part.meshes[meshIndex];auto& material=part.materials[input.material];
        FurGpu fur(gpu,material,fixed,map);HeroGpu resident(gpu,hero);
        const msm2::pose::Rig rig(archives.Extract(part.path));
        const Msm2Matrix identity{1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
        Msm2HeroObject object{{},identity};msm2InitSceneObject(object.placed,identity);object.placed[0xa0]=1;
        const auto scene=msm2HeroScene(hero,{&object,1},Msm2MaterialSettings::Defaults(),dither);
        HeroFrame frame{w,h,{},scene.materials,scene.objects,scene.dynamics,{}};frame.reversedDepth=true;
        frame.objects.insert(frame.objects.end(),scene.objects.begin(),scene.objects.end());
        frame.dynamics.insert(frame.dynamics.end(),scene.dynamics.begin(),scene.dynamics.end());
        std::array<float,3> low{1e9,1e9,1e9},high{-1e9,-1e9,-1e9};
        for(size_t v=0;v<input.verts.size()/16;++v)for(size_t c=0;c<3;++c) {
            int16_t packed;std::memcpy(&packed,input.verts.data()+16*v+2*c,2);const float p=packed*input.positionScale;
            low[c]=std::min(low[c],p);high[c]=std::max(high[c],p);
        }
        const Vec3 target{(low[0]+high[0])/2,-(low[2]+high[2])/2,(low[1]+high[1])/2};
        const float extent=std::max({high[0]-low[0],high[1]-low[1],high[2]-low[2],.1f});
        Camera camera{{target.x,target.y-extent*2.2f,target.z},target,45,int(w),int(h)};
        const auto viewport=msm2Viewport(camera,camera,{.01f,1000});
        std::vector<uint32_t> vp(viewport.begin(),viewport.end()),world(296);world[1]=bits(1);world[230]=bits(1);
        world[4]=bits(.2f);world[6]=bits(.1f);world[257]=bits(.18f);
        frame.globals.buffers={{{0,0},Programs::BufferKind::Uniform,&vp},{{0,6},Programs::BufferKind::Uniform,&world}};
        frame.globals.images={{{1,107},VK_FORMAT_R8_UNORM,VK_IMAGE_VIEW_TYPE_2D_ARRAY,lookups.noise.width,
            lookups.noise.height,1,lookups.noise.layers,lookups.noise.mips,&lookups.noise.data}};
        auto noise=gpu.createTexture(frame.globals.images[0]);frame.globals.images[0].resident=noise.get();
        auto actual=createHeroTargets(gpu,w,h,VK_FORMAT_D32_SFLOAT_S8_UINT),expected=createHeroTargets(gpu,w,h,VK_FORMAT_D32_SFLOAT_S8_UINT);
        std::printf("authored %s mesh%zu: %s, %zu triangles, extent%.4f\n",part.path.c_str(),meshIndex,material.path.c_str(),input.idx.size()/3,extent);
        for(uint32_t f=0;f<4;++f,++frames) {
            const float angle=(float(f)-1.5f)*.06f,c=std::cos(angle),s=std::sin(angle);
            msm2::pose::Matrix parent{};parent.m[0][0]=c;parent.m[0][2]=s;parent.m[1][1]=1;parent.m[2][0]=-s;parent.m[2][2]=c;parent.m[3][3]=1;
            msm2::pose::Commands commands(0x2000,0x32,0);commands.Empty(0,0);commands.Finish();
            const auto pose=msm2::pose::Run(commands,rig,parent);setHeroPose(frame,hero,pose,&pose);
            // Read skin output once solely for the independent expanded reference.
            skinHeroMesh(gpu,skin,mesh,frame.skinMatrices[0]);
            std::array<uint8_t,0x50> base{},placed{};std::memcpy(base.data(),material.data.fur->words.data(),36);
            std::array<uint8_t,0x60> parameters{};
            auto put=[]<class T>(auto& data,size_t offset,T value){std::memcpy(data.data()+offset,&value,sizeof(value));};
            put(parameters,8,int16_t(2));
            put(parameters,0x20,input.material);put(parameters,0x24,msm2::assets::NameHash("Fur_WindStrength"));
            put(parameters,0x30,(f&1)?.4f:0.f);
            put(parameters,0x40,input.material);put(parameters,0x44,msm2::assets::NameHash("Fur_WindTurbulence"));
            put(parameters,0x50,.25f);
            msm2FurParameters(placed,base,parameters,{},input.material);
            Msm2FurGpu batch;batch.material[6]=0x12345678;batch.material[7]=0x76543210;
            msm2FurGpu(batch,placed,float(f==0?1:material.data.fur->words[0]),material.data.fur->words[2],.75f);
            std::array<uint8_t,0x80> entry{};if(f>=2)entry[0x2e]=4;entry[0x37]=37;
            // Native default material is double-sided; alternate the actual selector's force input.
            std::array<uint8_t,0x100> placedMaterial{};placedMaterial[0x60]=uint8_t(f&1);
            const auto state=msm2FurState(entry,placedMaterial,f==2);
            put(placedMaterial,0x6c,uint16_t(input.material));put(placedMaterial,0x70,1.f);
            std::array<uint8_t,0x80> placedSubset{};
            std::array<uint32_t,4> prefix{};
            const Msm2DrawPrefixInput prefixInput{placedMaterial,placedSubset,{},f&1,0,{1,1,0,0}};
            msm2DrawPrefix({reinterpret_cast<uint8_t*>(prefix.data()),sizeof prefix},prefixInput);
            if(prefix!=std::array<uint32_t,4>{0,f&1,uint32_t(input.material)<<18,0x10001000})
                throw std::runtime_error("native full-opacity draw packet composition differs");
            const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);
            gpu.clearTargets(*actual,true,0,37);skinHeroMesh(gpu,skin,mesh,frame.skinMatrices[0],false,&resident.parts[0].meshes[meshIndex]);
            HeroTargets targetGpu{{},{},actual.get()};
            if(drawHeroFurMesh(gpu,mesh,fur,batch,state,prefix,frame,targetGpu,&resident.parts[0].meshes[meshIndex])!=1)
                throw std::runtime_error("resident native fur draw omitted");
            auto retained=gpu.endBatch();context.submitWait(cb);retained.reset();
            if(gpu.stats().imageUploads!=before.imageUploads || gpu.stats().imageReadbacks!=before.imageReadbacks || gpu.stats().submissions!=before.submissions)
                throw std::runtime_error("resident fur performed a CPU roundtrip");
            gpu.beginBatch();gpu.clearTargets(*expected,true,0,37);
            for(size_t first=0;first<input.idx.size();first+=60000) {
                const size_t count=std::min<size_t>(60000,input.idx.size()-first);auto expanded=input;
                expanded.skin.clear();expanded.skinClusters=0;expanded.verts.resize(count*16);expanded.idx.resize(count);
                std::iota(expanded.idx.begin(),expanded.idx.end(),uint16_t(0));
                for(size_t u=0;u<2;++u)expanded.uv[u].resize(count*input.uv[u].size()/(input.verts.size()/16));
                for(size_t i=0;i<count;++i) {
                    const auto vertex=input.idx[first+i];std::memcpy(expanded.verts.data()+i*16,mesh.vertices.data()+vertex*4,16);
                    for(size_t u=0;u<2;++u) {const size_t stride=input.uv[u].size()/(input.verts.size()/16);
                        std::copy_n(input.uv[u].begin()+vertex*stride,stride,expanded.uv[u].begin()+i*stride);}
                }
                Msm2Mesh packed(expanded);reference(gpu,packed,fur,batch,state,frame,*expected,input.material,f&1);
            }
            gpu.endBatch();HeroTargets a,b;gpu.readTargets(*actual,a.colour,a.depth);gpu.readTargets(*expected,b.colour,b.depth);
            size_t diff=0,covered=0;for(size_t t=0;t<5;++t)for(size_t word=0;word<a.colour[t].size();++word)++checks,diff+=a.colour[t][word]!=b.colour[t][word];
            for(size_t word=0;word<a.depth.size();++word)++checks,diff+=a.depth[word]!=b.depth[word],covered+=a.depth[word]!=0;
            std::vector<uint8_t> stencil;gpu.readStencil(*actual,stencil);
            for(auto value:stencil)++checks,diff+=value!=37;
            differences+=diff;std::printf("frame%u wind%d shells%lld raster%u depth%u: coverage%zu, %zu differences\n",frames,batch.windShader,(long long)batch.instances,state.raster,state.depth,covered,diff);
            if(diff || !covered)throw std::runtime_error("fur expanded/resident mismatch or empty coverage");
            if(argc>1) {std::filesystem::create_directories(argv[1]);save(a,w,h,std::string(argv[1])+"/frame"+std::to_string(frames)+".png");}
            checkCaster(context,gpu,mesh,input,resident.parts[0].meshes[meshIndex],caster,frame,viewport,target,
                        extent,frames,casterChecks,casterGuards,argc>1?argv[1]:"");
            if(voxel)voxel->check(context,gpu,hero,mesh,input,fur,fixed,dither,resident.parts[0].meshes[meshIndex],argc>1?argv[1]:"");
            if(f==0) {
                auto reject=[&](auto change) {auto invalid=batch;auto invalidState=state;auto invalidFrame=frame;HeroTargets destination{{},{},actual.get()};change(invalid,invalidState,invalidFrame,destination);
                    bool threw=false;try{drawHeroFurMesh(gpu,mesh,fur,invalid,invalidState,prefix,invalidFrame,destination);}catch(const std::invalid_argument&){threw=true;}
                    if(!threw)throw std::runtime_error("fur unsupported input accepted");++guards;};
                reject([](auto& b,auto&,auto&,auto&){b.instances=-1;});reject([](auto& b,auto&,auto&,auto&){b.instances=int64_t(UINT32_MAX)+1;});
                reject([](auto&,auto& s,auto&,auto&){s.raster=4;});reject([](auto&,auto& s,auto&,auto&){s.depth=1;});
                reject([](auto&,auto&,auto& f,auto&){f.reversedDepth=false;});reject([](auto&,auto&,auto&,auto& t){t.resident=nullptr;});
                for(size_t missing=0;missing<3;++missing) {
                    auto invalid=prefix;
                    if(missing==0)invalid[2]|=0x3ffff;
                    if(missing==1)invalid[1]=UINT32_MAX;
                    if(missing==2)invalid[2]=0xfffc0000;
                    bool threw=false;try{drawHeroFurMesh(gpu,mesh,fur,batch,state,invalid,frame,targetGpu);}
                    catch(const std::invalid_argument&){threw=true;}
                    if(!threw)throw std::runtime_error("native fur missing packet identity accepted");++guards;
                }
            }
        }
    }
    std::printf("native fur:%u frames/%llu colour-depth-stencil words/%llu differences/%u guards\n",frames,(unsigned long long)checks,(unsigned long long)differences,guards);
    std::printf("native graphless caster:%u frames/%llu exact depth words/0 differences/%u guards\n",frames,(unsigned long long)casterChecks,casterGuards);
    if(voxel){if(voxel->frames!=12||voxel->warm)throw std::runtime_error("authored voxel warm/coverage incomplete");
        std::printf("native authored voxel:12 frames/%llu six-volume+depth words0/%llu cells/%llu finite positive RGB/%u guards/warm0;controlled actor/projection,actual captured environment\n",
            (unsigned long long)voxel->checks,(unsigned long long)voxel->cells,(unsigned long long)voxel->lit,voxel->guards);}
    return differences?1:0;
}
