// Original CS_CopyVoxels, seven real persistent 3D UAV/SRV images, exact offsets
// and native xyzx/xyxx stores. CPU readback only occurs after submitted frames.
#include "vk_programs.h"
#include "msm2/programs.h"
#include "queue_gate.h"
#include "tse/render_device.h"
#include "stb_image_write.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <limits>
#include <random>
#include <stdexcept>
using namespace tse::vk;
namespace {
const std::vector<uint32_t> nullImageProgram={
#include "msm2_null_image_test.comp.inc"
};
constexpr uint32_t W=13,H=11,D=10;
using Data=std::array<std::vector<uint32_t>,7>;
using Volumes=std::array<std::unique_ptr<Programs::Volume>,7>;
uint32_t components(size_t volume){return volume==6?2:4;}
VkFormat format(size_t volume){return volume==6?VK_FORMAT_R32G32_UINT:VK_FORMAT_R32G32B32A32_SFLOAT;}
uint32_t bits(float value){return std::bit_cast<uint32_t>(value);}
std::span<const uint8_t> bytes(const std::vector<uint32_t>& data){return {reinterpret_cast<const uint8_t*>(data.data()),data.size()*4};}
Data pattern(uint32_t seed){
    std::mt19937 random(seed);Data data;
    for(size_t v=0;v<data.size();++v){
        data[v].resize(size_t(W)*H*D*components(v));
        for(auto& word:data[v])word=v==6?random():bits(float(random()%1024)/1024);
    }
    return data;
}
void allocate(Programs& gpu,Volumes& volumes,const Data& data){
    for(size_t v=0;v<volumes.size();++v){
        volumes[v]=gpu.createVolume(W,H,D,format(v));gpu.updateVolume(*volumes[v],bytes(data[v]));
    }
}
Programs::Resources resources(Volumes& source,Volumes& destination,std::vector<uint32_t>& constants){
    Programs::Resources r;r.buffers={{{0,2},Programs::BufferKind::Uniform,&constants}};
    for(uint32_t v=0;v<7;++v){
        r.residentImages.push_back({{1,v==6?29:5+v},&source[v]->surface});
        r.residentImages.push_back({{5,v},&destination[v]->surface,VK_DESCRIPTOR_TYPE_STORAGE_IMAGE});
    }
    return r;
}
void copy(Data& out,const Data& input,const std::array<uint32_t,3>& from,
          const std::array<uint32_t,3>& to,const std::array<uint32_t,3>& cells){
    for(size_t v=0;v<out.size();++v)for(uint32_t z=0;z<cells[2];++z)
        for(uint32_t y=0;y<cells[1];++y)for(uint32_t x=0;x<cells[0];++x){
            const size_t source=(((z+from[2])*H+y+from[1])*W+x+from[0])*components(v);
            const size_t target=(((z+to[2])*H+y+to[1])*W+x+to[0])*components(v);
            for(uint32_t c=0;c<components(v);++c)out[v][target+c]=input[v][source+((c==3)?0:c)];
        }
}
void verify(Programs& gpu,Volumes& volumes,const Data& expected,uint64_t& checks){
    for(size_t v=0;v<volumes.size();++v){
        std::vector<uint8_t> actual;gpu.readVolume(*volumes[v],actual);
        if(actual.size()!=expected[v].size()*4||std::memcmp(actual.data(),expected[v].data(),actual.size()))
            throw std::runtime_error("native volume differs at index "+std::to_string(v));
        checks+=expected[v].size();
    }
}
void save(std::span<const uint8_t> data,uint32_t slice,const std::filesystem::path& path){
    std::vector<uint8_t> rgb(W*H*3);
    for(size_t p=0;p<size_t(W)*H;++p)for(size_t c=0;c<3;++c){
        uint32_t word;std::memcpy(&word,data.data()+4*(4*(size_t(slice)*W*H+p)+c),4);
        rgb[3*p+c]=uint8_t(std::bit_cast<float>(word)*255);
    }
    if(!stbi_write_png(path.c_str(),W,H,3,rgb.data(),W*3))throw std::runtime_error("volume PNG write");
}
void check(VkResult result){if(result!=VK_SUCCESS)throw std::runtime_error("volume Vulkan error "+std::to_string(result));}
void checkNullImages(Context& context,Programs& gpu) {
    constexpr uint32_t lanes=16,operations=7,wordCount=lanes*operations*4;
    const std::array<uint32_t,4> floats{bits(.25f),bits(.5f),bits(.75f),bits(1)};
    const std::array<uint32_t,4> integers{0x12345678,0x80000001,37,0xffffffff};
    auto source=[&](uint32_t texels,const auto& values){std::vector<uint8_t> out(texels*16);
        for(uint32_t p=0;p<texels;++p)std::memcpy(out.data()+p*16,values.data(),16);
        return out;};
    const auto floatData=source(16,floats),uintData=source(16,integers),arrayData=source(32,floats),volumeData=source(64,floats);
    Programs::Image a{{0,0},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D,4,4,1,1,1,&floatData};
    Programs::Image b{{0,1},VK_FORMAT_R32G32B32A32_UINT,VK_IMAGE_VIEW_TYPE_2D,4,4,1,1,1,&uintData};
    Programs::Image c{{0,2},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_2D_ARRAY,4,4,1,2,1,&arrayData};
    Programs::Image d{{0,3},VK_FORMAT_R32G32B32A32_SFLOAT,VK_IMAGE_VIEW_TYPE_3D,4,4,4,1,1,&volumeData};
    auto ta=gpu.createTexture(a),tb=gpu.createTexture(b),tc=gpu.createTexture(c),td=gpu.createTexture(d);
    a.resident=ta.get();b.resident=tb.get();c.resident=tc.get();d.resident=td.get();
    a.data=b.data=c.data=d.data=nullptr;
    auto output=gpu.createBuffer(std::vector<uint32_t>(wordCount,0xdeadbeef));
    auto resources=[&](bool isNull,Programs::DeviceBuffer& target){Programs::Resources r;
        r.buffers={{{0,5},Programs::BufferKind::Storage,nullptr,VK_FORMAT_UNDEFINED,&target}};
        r.samplers={{{0,4},VK_FILTER_LINEAR,VK_SAMPLER_MIPMAP_MODE_NEAREST,VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,VK_COMPARE_OP_NEVER,0}};
        if(isNull)r.nullSampledImages={{0,0},{0,1},{0,2},{0,3}};else r.images={a,b,c,d};return r;};
    uint64_t checks=0;
    auto verify=[&](Programs::DeviceBuffer& target,bool isNull){std::vector<uint32_t> actual(wordCount);gpu.readBuffer(target,actual);
        for(uint32_t lane=0;lane<lanes;++lane)for(uint32_t op=0;op<operations;++op)for(uint32_t component=0;component<4;++component){
            const uint32_t expected=isNull?0:(op==1?integers:floats)[component];++checks;
            if(actual[(lane*operations+op)*4+component]!=expected)
                throw std::runtime_error("physical native-null/regular image load differs");}};
    for(uint32_t frame=0;frame<12;++frame){
        const bool isNull=frame%2;auto r=resources(isNull,*output);const auto before=gpu.stats();
        const auto cb=context.begin();gpu.beginBatch(cb);gpu.compute(nullImageProgram,2,r);auto owner=gpu.endBatch();
        const auto after=gpu.stats();
        if(after.imageUploads!=before.imageUploads||after.imageReadbacks!=before.imageReadbacks||after.submissions!=before.submissions||
           (frame&&(after.hostBufferAllocations!=before.hostBufferAllocations||after.pipelineBuilds!=before.pipelineBuilds)))
            throw std::runtime_error("null/regular descriptor restore allocated or rebuilt a warm frame");
        context.submitWait(cb);owner.reset();verify(*output,isNull);
    }
    // Separate captured descriptors survive two pending submissions even though the second is null.
    auto secondOutput=gpu.createBuffer(std::vector<uint32_t>(wordCount,0xdeadbeef));
    std::array<std::unique_ptr<Programs::Recorded>,2> owners;
    std::array<VkCommandBuffer,2> commands{};std::array<VkFence,2> fences{};
    {
        test::QueueGate gate(context.dev,context.queue);
        for(uint32_t frame=0;frame<2;++frame){auto r=resources(frame!=0,frame?*secondOutput:*output);
            commands[frame]=context.begin();gpu.beginBatch(commands[frame]);gpu.compute(nullImageProgram,2,r);owners[frame]=gpu.endBatch();
            check(vkEndCommandBuffer(commands[frame]));VkFenceCreateInfo create{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
            check(vkCreateFence(context.dev,&create,nullptr,&fences[frame]));
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&commands[frame];
            check(vkQueueSubmit(context.queue,1,&submit,fences[frame]));gate.requirePending();
            if(vkGetFenceStatus(context.dev,fences[frame])!=VK_NOT_READY)throw std::runtime_error("null image fence completed prematurely");
        }
        gate.release();check(vkWaitForFences(context.dev,2,fences.data(),VK_TRUE,5000000000ull));
    }
    for(auto& owner:owners)owner.reset();for(auto fence:fences)vkDestroyFence(context.dev,fence,nullptr);
    vkFreeCommandBuffers(context.dev,context.pool,2,commands.data());verify(*output,false);verify(*secondOutput,true);
    uint32_t guards=0;auto reject=[&](auto action){const auto before=gpu.stats();bool threw=false;
        try{action();}catch(const std::invalid_argument&){threw=true;}
        const auto after=gpu.stats();if(!threw||after.pipelineBuilds!=before.pipelineBuilds||after.hostBufferAllocations!=before.hostBufferAllocations||
           after.imageUploads!=before.imageUploads||after.submissions!=before.submissions)
            throw std::runtime_error("invalid null/image request mutated GPU state");
        ++guards;};
    reject([&]{auto r=resources(true,*output);r.images.push_back(a);gpu.compute(nullImageProgram,2,r);});
    reject([&]{auto r=resources(true,*output);r.nullSampledImages.push_back({0,0});gpu.compute(nullImageProgram,2,r);});
    reject([&]{auto r=resources(false,*output);r.images[0].resident=nullptr;gpu.compute(nullImageProgram,2,r);});
    reject([&]{auto r=resources(true,*output);r.nullSampledImages.pop_back();r.residentImages.push_back({{0,3},nullptr});gpu.compute(nullImageProgram,2,r);});
    reject([&]{auto r=resources(true,*output);r.nullSampledImages.pop_back();Programs::Surface absent;
        r.residentImages.push_back({{0,3},&absent});gpu.compute(nullImageProgram,2,r);});
    // A borrowed device's enabled feature declaration is mandatory, even on capable hardware.
    tse::RenderDevice disabled{context.instance,context.phys,context.dev,context.queueFamily,context.conservativeRasterization,false};
    Context borrowed({},true,&disabled);Programs withoutNull(borrowed);bool rejected=false;
    try{auto r=resources(true,*output);withoutNull.compute(nullImageProgram,2,r);}catch(const std::invalid_argument&){rejected=true;}
    if(!rejected||withoutNull.stats().pipelineBuilds||withoutNull.stats().hostBufferAllocations)
        throw std::runtime_error("borrowed device without nullDescriptor was accepted");
    ++guards;
    std::printf("physical native-null SRVs:12 regular/null/restore+2 held frames/%llu float,uint,array,3D fetch/sample words0;"
                "%u guards;warm pipeline/host allocations0\n",(unsigned long long)checks,guards);
}
}
int main(int argc,char** argv){
    const std::string install=std::string(std::getenv("HOME"))+"/Games/MSM2";
    const auto program=msm2::programs::CachedTranslate("data/engine/cache/msm2_programs",msm2::programs::ExeProgram(install,"CS_CopyVoxels"));
    const std::filesystem::path output=argc==2?argv[1]:"";if(!output.empty())std::filesystem::create_directories(output);
    tse::GraphicsDevice device;const auto handle=device.handle();Context context({},true,&handle);Programs gpu(context);
    if(!handle.nullDescriptor||!context.nullDescriptor)throw std::runtime_error("actual nullDescriptor capability lost");
    checkNullImages(context,gpu);
    const auto original=pattern(0x4f37581);auto expected=pattern(0xa75237);
    Volumes source,destination,later;allocate(gpu,source,original);allocate(gpu,destination,expected);
    Data expectedLater;for(size_t v=0;v<7;++v)expectedLater[v].resize(expected[v].size());
    allocate(gpu,later,expectedLater);
    auto clone=gpu.createVolume(W,H,D,format(0));gpu.clearVolume(*clone);
    std::vector<uint32_t> constants(16);auto r=resources(source,destination,constants);
    uint64_t checks=0,cloneChecks=0,warmBuilds=0;uint32_t guards=0;
    for(uint32_t frame=0;frame<12;++frame){
        const std::array<uint32_t,3> groups{1+frame%2,1+(frame/2)%2,1+(frame/4)%2};
        const std::array<uint32_t,3> cells{groups[0]*4,groups[1]*4,groups[2]*4};
        const std::array<uint32_t,3> from{(frame*2)%(W-cells[0]+1),(frame*3)%(H-cells[1]+1),(frame*4)%(D-cells[2]+1)};
        const std::array<uint32_t,3> to{(frame*3+1)%(W-cells[0]+1),(frame*2+2)%(H-cells[1]+1),(frame+1)%(D-cells[2]+1)};
        std::copy(from.begin(),from.end(),constants.begin());std::copy(to.begin(),to.end(),constants.begin()+4);
        copy(expected,original,from,to,cells);
        const auto before=gpu.stats();const auto cb=context.begin();gpu.beginBatch(cb);
        gpu.compute(program,groups[0],r,groups[1],groups[2]);gpu.copySurface(destination[0]->surface,clone->surface);
        auto retained=gpu.endBatch();const auto after=gpu.stats();
        if(after.submissions!=before.submissions||after.imageReadbacks!=before.imageReadbacks||
           after.imageUploads!=before.imageUploads||after.volumeAllocations!=before.volumeAllocations)
            throw std::runtime_error("native voxel frame left resident GPU storage");
        if(frame)warmBuilds+=after.pipelineBuilds-before.pipelineBuilds;
        context.submitWait(cb);retained.reset();verify(gpu,destination,expected,checks);
        std::vector<uint8_t> actual;gpu.readVolume(*clone,actual);
        if(actual.size()!=expected[0].size()*4||std::memcmp(actual.data(),expected[0].data(),actual.size()))
            throw std::runtime_error("full 3D surface copy lost slices");
        cloneChecks+=expected[0].size();
        if(!output.empty())save(actual,to[2],output/("volume"+std::to_string(frame)+".png"));
    }
    if(warmBuilds)throw std::runtime_error("voxel origins/dispatches rebuilt native pipeline");
    // The existing queue gate is shared with the native character lifetime check.
    // Declare owners before the gate so failure unwinding waits before freeing them.
    std::array<std::unique_ptr<Programs::Recorded>,2> owners;
    std::array<VkCommandBuffer,2> commands{};std::array<VkFence,2> fences{};
    auto first=pattern(0x81827),second=pattern(0x82937);
    constants.assign(16,0);copy(expected,first,{0,0,0},{0,0,0},{4,4,4});
    copy(expectedLater,second,{0,0,0},{0,0,0},{4,4,4});
    {
        test::QueueGate gate(context.dev,context.queue);
        uint64_t beforeSecond=0;
        for(uint32_t frame=0;frame<2;++frame){
            auto& input=frame?second:first;commands[frame]=context.begin();gpu.beginBatch(commands[frame]);
            for(size_t v=0;v<7;++v)gpu.updateVolume(*source[v],bytes(input[v]));
            auto held=resources(source,frame?later:destination,constants);gpu.compute(program,1,held,1,1);
            owners[frame]=gpu.endBatch();check(vkEndCommandBuffer(commands[frame]));
            VkFenceCreateInfo create{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};check(vkCreateFence(context.dev,&create,nullptr,&fences[frame]));
            VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&commands[frame];
            check(vkQueueSubmit(context.queue,1,&submit,fences[frame]));gate.requirePending();
            if(vkGetFenceStatus(context.dev,fences[frame])!=VK_NOT_READY)throw std::runtime_error("held volume frame already finished");
            for(auto& volume:input)std::fill(volume.begin(),volume.end(),0xdead1234);
            if(!frame)beforeSecond=gpu.stats().hostBufferAllocations;
        }
        if(gpu.stats().hostBufferAllocations<=beforeSecond)throw std::runtime_error("pending volume snapshot storage was recycled early");
        gate.requirePending();gate.release();check(vkWaitForFences(context.dev,2,fences.data(),VK_TRUE,5000000000ull));
    }
    for(auto& owner:owners)owner.reset();
    for(auto fence:fences)vkDestroyFence(context.dev,fence,nullptr);
    vkFreeCommandBuffers(context.dev,context.pool,2,commands.data());
    verify(gpu,destination,expected,checks);verify(gpu,later,expectedLater,checks);
    // Read the restored sampled source as well; caller memory changed after recording.
    verify(gpu,source,pattern(0x82937),checks);
    auto reject=[&](auto action){const auto before=gpu.stats();bool threw=false;
        try{action();}catch(const std::invalid_argument&){threw=true;}
        if(!threw||gpu.stats().volumeAllocations!=before.volumeAllocations||gpu.stats().imageUploads!=before.imageUploads)
            throw std::runtime_error("invalid volume did not reject before mutation");
        ++guards;};
    reject([&]{gpu.createVolume(0,1,1,format(0));});reject([&]{gpu.createVolume(1,0,1,format(0));});
    reject([&]{gpu.createVolume(1,1,0,format(0));});reject([&]{gpu.createVolume(1,1,1,VK_FORMAT_D32_SFLOAT);});
    reject([&]{gpu.createVolume(std::numeric_limits<uint32_t>::max(),1,1,format(0));});
    reject([&]{gpu.updateVolume(*clone,bytes(std::vector<uint32_t>{1}));});
    auto uninitialized=gpu.createVolume(4,4,1,format(0));std::vector<uint8_t> empty;
    reject([&]{gpu.readVolume(*uninitialized,empty);});
    auto one=gpu.createVolume(4,4,1,format(0));gpu.clearVolume(*one);
    std::vector<uint32_t> slice(4*4*4);for(auto& word:slice)word=bits(.375f);gpu.updateVolume(*uninitialized,bytes(slice));
    gpu.beginBatch();gpu.copySurface(uninitialized->surface,one->surface);gpu.endBatch();
    gpu.readVolume(*one,empty);
    if(one->surface.imageType!=VK_IMAGE_TYPE_3D||one->surface.depth!=1||empty.size()!=slice.size()*4||
       std::memcmp(empty.data(),slice.data(),empty.size()))throw std::runtime_error("depth-one volume used a 2D view or lost data");
    cloneChecks+=slice.size();
    std::printf("native voxel copy:12 regular+2 held frames/%llu seven-volume words/0;3D clone+singleton %llu words/0;"
                "%u guards;warm pipelines/volume allocations/uploads/readbacks/submissions0;two held snapshots PASS\n",
        (unsigned long long)checks,(unsigned long long)cloneChecks,guards);
}
