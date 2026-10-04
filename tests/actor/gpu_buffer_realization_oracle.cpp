// Original2cd0b70 and28f5380 intact; allocation/residency/upload/destructor services required.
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
uint64_t rng=0x4275665265616c69;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Dirty(void* p,size_t n){auto* b=static_cast<uint8_t*>(p);while(n>=8){Write(b,Random());b+=8;n-=8;}while(n--)*b++=uint8_t(Random());}
struct Arena {
    alignas(16) std::array<uint8_t,0xb0> object;
    std::array<uint8_t,0xb0> allocation;
    std::array<uint8_t,16> heapBox,resource,residency,logger,notifier;
    std::array<std::array<uint8_t,0x300>,2> graphics;
    std::array<uint8_t,1024> mapped;
};
std::vector<uint8_t> events;
template<class T>void Log(T v){const auto* p=reinterpret_cast<const uint8_t*>(&v);events.insert(events.end(),p,p+sizeof v);}
void Bytes(const void* p,size_t n){const auto* b=static_cast<const uint8_t*>(p);events.insert(events.end(),b,b+n);}
struct Services final:msm2::gpu::BufferRealizationServices,msm2::gpu::BufferReferenceServices {
    Arena arena{};uint32_t trial=0;bool mutate=false,allocationNull=false;
    int32_t mapResult=0,queryResult=0,priorityResult=0;
    uint64_t maps=0,queries=0,priorities=0,failures=0,copies=0,destroys=0;
    void State(uint32_t id){Log(id);Bytes(&arena,sizeof arena);}
    void* GpuDevice()override{State(1);return arena.graphics[0].data()+0x100;}
    void* AllocateGpu(void* device,std::span<const uint8_t,20> heap,uint32_t flags,std::span<const uint8_t,56> desc,
                      uint32_t state,const void* clear,int32_t kind,uint32_t userFlags)override{
        State(2);Log(device);Bytes(heap.data(),20);Log(flags);Bytes(desc.data(),56);Log(state);Log(clear);Log(kind);Log(userFlags);
        if(mutate){arena.object[0x9b]^=0x04;Write(arena.object.data()+0x40,arena.graphics[0].data()+0x20);}
        return allocationNull?nullptr:arena.allocation.data();
    }
    int32_t Map(void* resource,uint32_t subresource,const void* range,void** output)override{
        ++maps;State(3);Log(resource);Log(subresource);Log(range);Log(*output);
        *output=arena.mapped.data()+17;if(mutate)arena.object[0x99]^=0x18;return mapResult;
    }
    int32_t QueryResidencyDevice(void* graphics,void** output)override{
        ++queries;State(4);Log(graphics);Log(*output);
        *output=queryResult==0||trial%2?arena.residency.data():nullptr;
        if(mutate)Write(arena.allocation.data()+0x10,trial%3?arena.heapBox.data():nullptr);
        return queryResult;
    }
    int32_t ResidencyPriority(void* device,void* pageable,uint32_t priority)override{
        ++priorities;State(5);Log(device);Log(pageable);Log(priority);
        if(mutate)arena.object[0x3f]^=0x61;
        return priorityResult;
    }
    void LogResidencyFailure(int32_t result)override{++failures;State(6);Log(result);if(mutate)arena.object[0x89]^=0x87;}
    void NotifyDeviceFailure(int32_t result)override{State(7);Log(result);if(mutate)arena.object[0x8a]^=0x16;}
    void ReleaseResidencyDevice(void* device)override{State(8);Log(device);if(mutate)arena.object[0x8b]^=0x49;}
    void RegisterGpu(void* device,void* allocation,void* owner)override{
        State(9);Log(device);Log(allocation);Log(owner);
        if(mutate)Write(arena.object.data()+8,arena.graphics[1].data());
    }
    void UpdateGpu(void* device,void* allocation)override{
        State(10);Log(device);Log(allocation);
        if(mutate)Write(arena.object.data()+0x40,arena.graphics[1].data()+0x20);
    }
    void CopyInitialResource(void* graphics,void* object,void* upload)override{
        ++copies;State(11);Log(graphics);Log(object);Log(upload);if(mutate)arena.object[0x88]=uint8_t(trial);
    }
    void Destroy(void* object,uint32_t flags)override{++destroys;State(12);Log(object);Log(flags);arena.object[0x88]^=0xd4;}
    void ResetCounts(){maps=queries=priorities=failures=copies=destroys=0;}
    auto Counts()const{return std::array<uint64_t,6>{maps,queries,priorities,failures,copies,destroys};}
} services;
std::array<void*,64> physicalVtable{},loggerVtable{},notifierVtable{},objectVtable{};
const void* actualResidencyGuid=nullptr;
void* MSABI Device(){return services.GpuDevice();}
void* MSABI Allocate(void* device,const uint8_t* heap,uint32_t flags,const uint8_t* desc,uint32_t state,const void* clear,int32_t kind,uint32_t userFlags){
    return services.AllocateGpu(device,std::span<const uint8_t,20>(heap,20),flags,std::span<const uint8_t,56>(desc,56),state,clear,kind,userFlags);
}
int32_t MSABI Map(void* resource,uint32_t subresource,const void* range,void** output){return services.Map(resource,subresource,range,output);}
int32_t MSABI Query(void* physical,const void* guid,void** output){
    void* graphics=Read<void*>(services.arena.object.data()+8);
    Require(physical==Read<void*>(static_cast<uint8_t*>(graphics)+0x188),"native residency physical owner");
    Require(guid==actualResidencyGuid,"native residency IID");return services.QueryResidencyDevice(graphics,output);
}
int32_t MSABI Priority(void* device,uint32_t count,void*const* pageable,const uint32_t* priority){Require(count==1,"native residency count");return services.ResidencyPriority(device,*pageable,*priority);}
uint32_t MSABI Release(void* device){services.ReleaseResidencyDevice(device);return 1;}
void* MSABI Logger(){return services.arena.logger.data();}
void MSABI LogFailure(void*,const char* domain,const char* format,const char* operation,uint32_t result,uint32_t same){
    Require(std::strcmp(domain,"D3D")==0&&std::strcmp(format,"%s failed with HRESULT %u (0x%08x)")==0&&
            std::strcmp(operation,"d3d12_device1->SetResidencyPriority(1, buffer_pageable, priorities)")==0&&result==same,"native logger arguments");
    services.LogResidencyFailure(int32_t(result));
}
void* MSABI Notifier(){return services.arena.notifier.data();}
void MSABI Notify(void*,int32_t result){services.NotifyDeviceFailure(result);}
void MSABI Register(void* device,void* allocation,void* owner){services.RegisterGpu(device,allocation,owner);}
void MSABI Update(void* device,void* allocation){services.UpdateGpu(device,allocation);}
void MSABI Copy(void* context,void* object,void* upload){
    void* graphics=Read<void*>(services.arena.object.data()+8);
    Require(context==Read<void*>(static_cast<uint8_t*>(graphics)+0x288),"native upload context");services.CopyInitialResource(graphics,object,upload);
}
void* MSABI Destroy(void* object,uint32_t flags){services.Destroy(object,flags);return object;}
}
int main()try{
    auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
    auto original=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x2cd0b70));
    auto originalRelease=reinterpret_cast<uint32_t(MSABI*)(void*)>(exe.at(0x28f5380));
    std::vector<uint8_t> body(exe.at(0x2cd0b70),exe.at(0x2cd0e56)),releaseBody(exe.at(0x28f5380),exe.at(0x28f53ac));
    actualResidencyGuid=exe.at(0x81216a0);
    physicalVtable[0]=reinterpret_cast<void*>(&Query);physicalVtable[2]=reinterpret_cast<void*>(&Release);
    physicalVtable[8]=reinterpret_cast<void*>(&Map);physicalVtable[46]=reinterpret_cast<void*>(&Priority);
    loggerVtable[9]=reinterpret_cast<void*>(&LogFailure);notifierVtable[49]=reinterpret_cast<void*>(&Notify);objectVtable[11]=reinterpret_cast<void*>(&Destroy);
    exe.patch_jump(0x3175fe0,reinterpret_cast<void*>(&Device));exe.patch_jump(0x31d26a0,reinterpret_cast<void*>(&Allocate));
    exe.patch_jump(0x3175fd0,reinterpret_cast<void*>(&Logger));exe.patch_jump(0x3175f20,reinterpret_cast<void*>(&Notifier));
    exe.patch_jump(0x31e12d0,reinterpret_cast<void*>(&Register));exe.patch_jump(0x31dcb50,reinterpret_cast<void*>(&Update));exe.patch_jump(0x2cd9800,reinterpret_cast<void*>(&Copy));
    uint64_t checks=0,maps=0,queries=0,priorities=0,failures=0,copies=0,destroys=0,nulls=0;
    for(uint32_t trial=0;trial<30000;++trial){
        services.trial=trial;services.mutate=trial%3==0;services.allocationNull=trial%7==0;
        services.mapResult=trial%3==0?-int32_t(0x7219):int32_t(trial%2);
        services.queryResult=trial%4==0?-int32_t(0x367):trial%4==1?1:0;services.priorityResult=trial%5==0?-int32_t(0x1935):int32_t(trial%2);
        auto& a=services.arena;Dirty(&a,sizeof a);Write(a.object.data(),objectVtable.data());Write(a.object.data()+8,a.graphics[0].data());
        for(auto& graphics:a.graphics){Write(graphics.data()+0x188,a.resource.data());Write(graphics.data()+0x288,graphics.data()+0x50);}
        Write(a.resource.data(),physicalVtable.data());Write(a.residency.data(),physicalVtable.data());Write(a.logger.data(),loggerVtable.data());Write(a.notifier.data(),notifierVtable.data());
        Write(a.allocation.data()+8,a.resource.data());Write(a.allocation.data()+0x10,trial%3?a.heapBox.data():nullptr);
        Write(a.heapBox.data(),trial%2?a.graphics[0].data()+0x80:nullptr);Write<uint64_t>(a.allocation.data()+0x20,trial%17);
        Write(a.object.data()+0x40,trial%2?a.graphics[0].data()+0x20:nullptr);
        const std::array<uint32_t,8> bind{0,1,4,8,0x80,0x40,0x4000000,0x4000080};
        Write<uint32_t>(a.object.data()+0x98,bind[trial%bind.size()]);Write<uint32_t>(a.object.data()+0x9c,trial%4<<16);
        auto saved=a;services.ResetCounts();events.clear();original(a.object.data()+0x18);
        auto expected=a;auto expectedEvents=events;auto expectedCounts=services.Counts();a=saved;services.ResetCounts();events.clear();
        msm2::gpu::RealizeBufferObject(a.object.data()+0x18,services);
        if(std::memcmp(&a,&expected,sizeof a)!=0||events!=expectedEvents||services.Counts()!=expectedCounts){
            std::fprintf(stderr,"buffer-realization trial%u arena%d events%d counts%d\n",trial,std::memcmp(&a,&expected,sizeof a)!=0,events!=expectedEvents,services.Counts()!=expectedCounts);return 1;
        }
        checks+=3;maps+=services.maps;queries+=services.queries;priorities+=services.priorities;failures+=services.failures;copies+=services.copies;nulls+=services.allocationNull;
        const std::array<uint32_t,6> references{0,1,2,7,0x7fffffff,0xffffffff};Write<uint32_t>(a.object.data()+0x10,references[trial%references.size()]);
        saved=a;services.ResetCounts();events.clear();const uint32_t expectedResult=originalRelease(a.object.data());
        expected=a;expectedEvents=events;expectedCounts=services.Counts();a=saved;services.ResetCounts();events.clear();
        const uint32_t result=msm2::gpu::ReleaseBufferObject(a.object.data(),services);
        if(result!=expectedResult||std::memcmp(&a,&expected,sizeof a)!=0||events!=expectedEvents||services.Counts()!=expectedCounts){std::fprintf(stderr,"buffer-release trial%u\n",trial);return 1;}
        checks+=4;destroys+=services.destroys;
    }
    Require(std::memcmp(exe.at(0x2cd0b70),body.data(),body.size())==0&&std::memcmp(exe.at(0x28f5380),releaseBody.data(),releaseBody.size())==0,"original realization/reference changed");
    Require(maps&&queries&&priorities&&failures&&copies&&destroys&&nulls,"realization/reference edge coverage missing");
    std::printf("Buffer realization/reference:30000 roots/%llu whole-arena/result/order checks0; map%llu/query%llu/priority%llu/failure%llu/copy%llu/destruct%llu/null%llu; originals intact, required physical services controlled\n",
        (unsigned long long)checks,(unsigned long long)maps,(unsigned long long)queries,(unsigned long long)priorities,(unsigned long long)failures,(unsigned long long)copies,(unsigned long long)destroys,(unsigned long long)nulls);
    return 0;
}catch(const std::exception& error){std::fprintf(stderr,"gpu_buffer_realization_oracle: %s\n",error.what());return 1;}
