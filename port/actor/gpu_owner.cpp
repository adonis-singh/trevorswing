#include "msm2/gpu_owner.h"
#include <array>
#include <bit>
#include <cstring>
#include <limits>

namespace msm2::graphics {
namespace {
template<class T>T Read(const void* p){T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T>void Write(void* p,T v){std::memcpy(p,&v,sizeof v);}
void Zero(void* p,size_t bytes){std::memset(p,0,bytes);}
int64_t Divide(int64_t value,int64_t divisor,GpuOwnerServices& services){
    if(!divisor||(value==std::numeric_limits<int64_t>::min()&&divisor==-1))services.DivisionFault();
    return value/divisor;
}
void ConstructAllocationList(uint8_t* record){Zero(record,24);}  //31cd730/31cd750
void ConstructFrameList(uint8_t* record){  //31cdce0, final6 bytes are native padding
    Zero(record,16);Write<uint64_t>(record+0x10,UINT64_MAX);Write<uint64_t>(record+0x18,UINT64_MAX);
    record[0x20]=0;record[0x21]=1;
}
}
uint64_t GpuCounterNanoseconds(GpuOwnerServices& services){
    const int64_t frequency=services.PerformanceFrequency();
    const int64_t counter=services.PerformanceCounter();
    if(frequency==10000000)return uint64_t(counter)*100;
    const int64_t quotient=Divide(counter,frequency,services);
    const int64_t remainder=counter%frequency;
    const int64_t scaled=std::bit_cast<int64_t>(uint64_t(remainder)*1000000000);
    return uint64_t(quotient)*1000000000+uint64_t(Divide(scaled,frequency,services));
}
void* ConstructGpuOwner(void* owner,GpuOwnerServices& services){
    auto* p=static_cast<uint8_t*>(owner);
    Write<uint16_t>(p,1);p[2]=0;Zero(p+8,16);Write<uint64_t>(p+0x18,0x40000);
    Write<uint16_t>(p+0x20,1);Write<uint32_t>(p+0x24,0x3b03126f);
    Write<uint16_t>(p+0x28,0x101);p[0x2a]=0;
    Write<uint64_t>(p+0x30,0x8000000);Write<uint64_t>(p+0x38,0x20000000);
    Write<uint64_t>(p+0x40,0x20000000);Write<uint64_t>(p+0x48,0x40000000);
    Write<uint32_t>(p+0x50,0x3ba3d70a);Write<uint64_t>(p+0x58,0x40000000);
    Zero(p+0x60,0x28);Write<uint32_t>(p+0x88,1);Write<uint32_t>(p+0x8c,1);
    Zero(p+0x90,16);p[0xa0]=1;Write<uint16_t>(p+0xa8,1);
    Write<uint64_t>(p+0xb0,0x20000000);Write<uint64_t>(p+0xb8,0x30000000);
    Write<uint64_t>(p+0xc0,0x400);Write<uint64_t>(p+0xc8,0);
    Write<uint16_t>(p+0xd0,0);p[0xd2]=0;Zero(p+0xd8,0x58);
    Write(p+0x130,GpuCounterNanoseconds(services));Write<uint32_t>(p+0x778,0);Zero(p+0x138,0x640);
    Zero(p+0x780,0x30);Write(p+0x7b0,GpuCounterNanoseconds(services));Write<uint32_t>(p+0xdf8,0);Zero(p+0x7b8,0x640);
    Zero(p+0xe00,0x5c);Zero(p+0xe60,0x5c0);Write<uint32_t>(p+0x1420,0);
    Zero(p+0x1450,0x28);p[0x1478]=0;Write<uint64_t>(p+0x1480,0);Zero(p+0x14b0,0x28);
    Zero(p+0x14d8,16);
    for(unsigned i=0;i<3;++i)ConstructAllocationList(p+0x1510+24*i);
    for(unsigned i=0;i<3;++i)ConstructAllocationList(p+0x1570+24*i);
    Zero(p+0x15b8,0x58);Zero(p+0x1640,0x60);Write<uint32_t>(p+0x18a0,0);Zero(p+0x18a8,0xa8);
    Write<uint64_t>(p+0x1978,0);
    for(unsigned i=0;i<6;++i)ConstructFrameList(p+0x1980+40*i);
    for(unsigned i=0;i<3;++i)Write<uint64_t>(p+0x1a80+8*i,UINT64_MAX);
    p[0x1a98]=0;Write<uint32_t>(p+0x1a9c,0);Zero(p+0x1aa0,0x18);
    return owner;
}
void* CreateGpuOwner(GpuOwnerServices& services){
    void* owner=services.AllocateObject(0x1ab8);
    if(!owner)return nullptr;
    Zero(owner,0x1ab8);return ConstructGpuOwner(owner,services);
}
void InitializeGpuBudget(void* history,void* adapter,uint32_t segment,uint32_t node,GpuOwnerServices& services){
    if(!adapter)return;
    auto* p=static_cast<uint8_t*>(history);
    Write(p,adapter);Write(p+0xc,node);Write(p+8,segment);
    //QueryVideoMemoryInfo always gets node0; the supplied node is retained in the header.
    services.MemoryBudget(adapter,0,segment,std::span<uint8_t,32>(p+0x10,32));
    Write<uint32_t>(p+0x678,0);
    for(unsigned i=0;i<50;++i){std::array<uint8_t,32> data;std::memcpy(data.data(),p+0x10,32);std::memcpy(p+0x38+32*i,data.data(),32);}
    Write(p+0x30,GpuCounterNanoseconds(services));
}
int32_t InitializeGpuOwner(void* owner,void* device,void* adapter,GpuOwnerServices& services){
    auto* p=static_cast<uint8_t*>(owner);
    Write(p+0xd8,device);Write(p+0xf0,adapter);
    services.QueryInterface(device,0x8393c08,reinterpret_cast<void**>(p+0xe0));
    services.QueryInterface(Read<void*>(p+0xd8),0x8393c18,reinterpret_cast<void**>(p+0xe8));
    services.QueryInterface(Read<void*>(p+0xf0),0x8393c28,reinterpret_cast<void**>(p+0xf8));
    std::array<uint8_t,16> architecture{};
    const int32_t result=services.Architecture(Read<void*>(p+0xd8),1,architecture);
    if(result<0)services.Warning("Mem12","Could not get Architecture Feature. Unable to detect if the GPU has UMA");
    else if(Read<uint32_t>(architecture.data()+8)){
        services.Warning("Mem12","Detected a UMA GPU. Disabling Automatic Memory Moving.");p[0x28]=0;
    }
    if(!Read<void*>(p+0xf8)){
        services.Warning("Mem12","Could not get Adapter4. Disabling Automatic Memory Moving.");p[0x28]=0;
    }
    Write(p+0x14d8,owner);services.InitializeCriticalSection(p+0x14e8);
    Zero(p+0x1558,0x18);Write(p+0x1608,owner);services.InitializeCriticalSection(p+0x1610);
    services.InitializeCriticalSection(p+0x1950);Write<uint64_t>(p+0x1638,0);
    for(unsigned i=0;i<64;++i)Write<uint64_t>(p+0x16a0+8*i,0x41d0000000000000);
    Write(p+0x1450,owner);services.InitializeCriticalSection(p+0x1428);
    Write(p+0x1978,owner);
    for(unsigned i=0;i<6;++i){
        auto* record=p+0x1980+40*i;
        if(Read<uint32_t>(record+8))services.InvalidParameter();
        Zero(record,16);Write<uint64_t>(record+0x10,UINT64_MAX);Write<uint64_t>(record+0x18,UINT64_MAX);
        record[0x20]=0;record[0x21]=1;
    }
    Write(p+0x1480,owner);services.InitializeCriticalSection(p+0x1488);
    Zero(p+0xe00,0x5c);Zero(p+0xe60,0x5c0);
    InitializeGpuBudget(p+0x780,Read<void*>(p+0xf8),0,0,services);
    InitializeGpuBudget(p+0x100,Read<void*>(p+0xf8),1,0,services);
    return services.CreateFence(Read<void*>(p+0xd8),0,0,0x811e648,reinterpret_cast<void**>(p+0x1aa8));
}
}  //namespace msm2::graphics
