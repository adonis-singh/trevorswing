// Original2cd17e0 constructor/upload/reuse/lazy parent intact; GPU services controlled.
#include "msm2/gpu_resources.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
uint64_t randomState=0x4275666665724f62;
uint64_t Random(){randomState^=randomState<<13;randomState^=randomState>>7;randomState^=randomState<<17;return randomState;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
std::vector<uint8_t> events;
template<class T>void Log(T v){const auto* b=reinterpret_cast<const uint8_t*>(&v);events.insert(events.end(),b,b+sizeof v);}
void Bytes(const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);events.insert(events.end(),b,b+n);}
int32_t MSABI Map(void*,uint32_t,const void*,void**);
void MSABI Unmap(void*,uint32_t,const void*);
struct Services final:msm2::gpu::BufferObjectServices{
    std::array<uint8_t,0xb0> object;std::array<uint8_t,0xb0> allocation;std::array<uint8_t,0x50> info;
    std::array<uint8_t,1024> source,mapped;std::array<uint8_t,24> description;
    std::array<uint8_t,0xa00> graphics;std::array<void*,10> resourceVtable{};
    std::array<uint8_t,16> resource;int32_t mapResult=0;bool mutate=false;uint32_t trial=0;
    void* result=nullptr;void* initialPointer=nullptr;uint64_t copies=0,lazy=0,reuses=0,mapCalls=0;
    Services(){resourceVtable[8]=reinterpret_cast<void*>(&::Map);resourceVtable[9]=reinterpret_cast<void*>(&::Unmap);}
    void* AllocateObject(uint64_t bytes)override{Log(uint32_t(1));Log(bytes);Log(object);return object.data();}
    void* GpuDevice()override{Log(uint32_t(2));Log(object);if(mutate)info[0x29]^=0x83;return graphics.data()+0x400;}
    void* AllocateGpu(void* device,std::span<const uint8_t,20> heap,uint32_t flags,
                     std::span<const uint8_t,56> desc,uint32_t state,const void* clear,int32_t kind,uint32_t userFlags)override{
        Log(uint32_t(3));Log(device);Bytes(heap.data(),20);Log(flags);
        //Only these eight stack-padding bytes are undefined in the native
        //upload descriptor. The physical API consumes named fields, not padding.
        Bytes(desc.data(),4);Bytes(desc.data()+8,0x2c);Log(state);Log(clear);Log(kind);Log(userFlags);Log(object);
        if(mutate)object[0x67]^=0xa5;
        return allocation.data();
    }
    int32_t Map(void* actual,uint32_t subresource,const void* range,void** output)override{
        ++mapCalls;Log(uint32_t(4));Log(actual);Log(subresource);Log(range);Log(bool(*output));Log(object);Log(allocation);
        *output=mapped.data();if(mutate)object[0x86]^=0x97;return mapResult;
    }
    void Unmap(void* actual,uint32_t subresource,const void* range)override{
        Log(uint32_t(5));Log(actual);Log(subresource);Log(range);Log(object);Log(allocation);
        if(mutate)object[0x89]^=0xe2;
    }
    void Copy(void* destination,const void* input,uint64_t bytes)override{
        ++copies;Log(uint32_t(6));Log(destination);Log(input);Log(bytes);Log(object);Log(allocation);
        std::memcpy(destination,input,bytes);
    }
    uint32_t CompletionCounter(void* counter)override{Log(uint32_t(7));Log(counter);Log(object);Log(allocation);if(mutate)object[0x8a]^=0x19;return trial+0x775500;}
    void* ReuseInfo(uint32_t kind,void* actual,void* destination)override{Log(uint32_t(8));Log(kind);Log(actual);Log(destination);Log(object);return info.data();}
    void* ReuseGpu(void* device,void* actual,std::span<const uint8_t,56> desc,uint32_t flags,const void* clear,uint32_t state,uint32_t userFlags)override{
        ++reuses;Log(uint32_t(9));Log(device);Log(actual);Bytes(desc.data(),56);Log(flags);Log(clear);Log(state);Log(userFlags);Log(object);
        if(mutate)object[0x83]^=0x46;
        return allocation.data();
    }
    void RegisterGpu(void* device,void* actual,void* owner)override{Log(uint32_t(10));Log(device);Log(actual);Log(owner);Log(object);if(mutate)object[0x87]^=0x3c;}
    void* LazyManager(void* actual)override{return Read<void*>(static_cast<uint8_t*>(actual)+0x9c8);}
    void RegisterLazy(void* manager,void* interface)override{++lazy;Log(uint32_t(11));Log(manager);Log(interface);Log(object);if(mutate)object[0x8b]^=0x71;}
} services;
void* MSABI Allocate(uint64_t bytes){return services.AllocateObject(bytes);}
void* MSABI Device(){return services.GpuDevice();}
void* MSABI Gpu(void* device,const uint8_t* heap,uint32_t flags,const uint8_t* desc,uint32_t state,const void* clear,int32_t kind,uint32_t userFlags){return services.AllocateGpu(device,std::span<const uint8_t,20>(heap,20),flags,std::span<const uint8_t,56>(desc,56),state,clear,kind,userFlags);}
int32_t MSABI Map(void* resource,uint32_t subresource,const void* range,void** output){return services.Map(resource,subresource,range,output);}
void MSABI Unmap(void* resource,uint32_t subresource,const void* range){services.Unmap(resource,subresource,range);}
void* MSABI Copy(void* output,const void* input,uint64_t bytes){services.Copy(output,input,bytes);return output;}
uint32_t MSABI Counter(void* actual){return services.CompletionCounter(actual);}
void* MSABI Info(uint32_t kind,void* actual,void* destination){return services.ReuseInfo(kind,actual,destination);}
void* MSABI Reuse(void* device,void* actual,const uint8_t* desc,uint32_t flags,const void* clear,uint32_t state,uint32_t userFlags){return services.ReuseGpu(device,actual,std::span<const uint8_t,56>(desc,56),flags,clear,state,userFlags);}
void MSABI Register(void* device,void* allocation,void* owner){services.RegisterGpu(device,allocation,owner);}
void MSABI Lazy(void* manager,void* interface){services.RegisterLazy(manager,interface);}
}
int main()try{
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    const auto original=reinterpret_cast<int32_t(MSABI*)(void*,const void*,const void*,void**,void*)>(exe.at(0x2cd17e0));
    const std::vector<uint8_t> body(exe.at(0x2cd17e0),exe.at(0x2cd1acd));
    const msm2::gpu::BufferObjectTypes types{exe.at(0x5d245e0),exe.at(0x5d24648),exe.at(0x5d246c0),exe.at(0x5d245d0),exe.at(0x5d24728)};
    exe.patch_jump(0x30f7460,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x3175fe0,reinterpret_cast<void*>(&Device));
    exe.patch_jump(0x31d26a0,reinterpret_cast<void*>(&Gpu));exe.patch_jump(0x506fbf9,reinterpret_cast<void*>(&Copy));
    exe.patch_jump(0x31dab50,reinterpret_cast<void*>(&Counter));exe.patch_jump(0x2cb0940,reinterpret_cast<void*>(&Info));
    exe.patch_jump(0x31d0ef0,reinterpret_cast<void*>(&Reuse));exe.patch_jump(0x31e12d0,reinterpret_cast<void*>(&Register));
    exe.patch_jump(0x2cda1e0,reinterpret_cast<void*>(&Lazy));
    uint64_t checks=0,copies=0,lazy=0,reuses=0,failedMaps=0;
    for(uint32_t trial=0;trial<24000;++trial){
        services.trial=trial;services.mutate=trial%3==0;services.mapResult=trial%5==0?-int32_t(0x7654):int32_t(trial%2);
        Dirty(services.object.data(),services.object.size());Dirty(services.allocation.data(),services.allocation.size());Dirty(services.info.data(),services.info.size());
        Dirty(services.description.data(),services.description.size());Dirty(services.source.data(),services.source.size());Dirty(services.mapped.data(),services.mapped.size());
        const uint32_t width=trial%513;Write(services.description.data(),width);
        Write(services.resource.data(),services.resourceVtable.data());Write(services.allocation.data()+8,services.resource.data());
        Write<uint64_t>(services.allocation.data()+0x20,trial%17);Write(services.allocation.data()+0x98,services.info.data()+0x10);
        Write(services.graphics.data()+0x9c8,services.info.data());services.initialPointer=services.source.data();
        const auto savedObject=services.object,savedAllocation=services.allocation;const auto savedInfo=services.info;const auto savedMapped=services.mapped;
        const void* initial=trial%2?&services.initialPointer:nullptr;void* reuse=trial%4?services.info.data():nullptr;
        services.result=nullptr;services.copies=services.lazy=services.reuses=services.mapCalls=0;events.clear();
        const auto expectedResult=original(services.graphics.data(),services.description.data(),initial,&services.result,reuse);
        const auto expectedObject=services.object,expectedAllocation=services.allocation;const auto expectedInfo=services.info;const auto expectedMapped=services.mapped;
        const auto expectedEvents=events;const auto expectedCounts=std::array<uint64_t,4>{services.copies,services.lazy,services.reuses,services.mapCalls};const auto expectedPointer=services.result;
        services.object=savedObject;services.allocation=savedAllocation;services.info=savedInfo;services.mapped=savedMapped;
        services.result=nullptr;services.copies=services.lazy=services.reuses=services.mapCalls=0;events.clear();
        const auto actualResult=msm2::gpu::CreateBufferObject(services.graphics.data(),services.description.data(),initial,&services.result,reuse,types,services);
        if(actualResult!=expectedResult||services.result!=expectedPointer||services.object!=expectedObject||services.allocation!=expectedAllocation||services.info!=expectedInfo||services.mapped!=expectedMapped||events!=expectedEvents||
            std::array<uint64_t,4>{services.copies,services.lazy,services.reuses,services.mapCalls}!=expectedCounts){
            std::fprintf(stderr,"buffer-object trial%u result%d/%d object%d allocation%d info%d mapped%d events%d\n",trial,actualResult,expectedResult,
                services.object!=expectedObject,services.allocation!=expectedAllocation,services.info!=expectedInfo,services.mapped!=expectedMapped,events!=expectedEvents);return 1;
        }
        checks+=8;copies+=services.copies;lazy+=services.lazy;reuses+=services.reuses;failedMaps+=actualResult<0;
    }
    Require(std::memcmp(exe.at(0x2cd17e0),body.data(),body.size())==0,"original buffer parent changed");
    Require(copies&&lazy&&reuses&&failedMaps,"buffer parent edge coverage absent");
    std::printf("Buffer object:24000 original roots/%llu whole-header/allocation/payload/result/order checks0;copy%llu/lazy%llu/reuse%llu/mapfail%llu; original parent intact; actualGPU/allocator services controlled\n",(unsigned long long)checks,(unsigned long long)copies,(unsigned long long)lazy,(unsigned long long)reuses,(unsigned long long)failedMaps);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_buffer_object_oracle: %s\n",error.what());return 1;}
