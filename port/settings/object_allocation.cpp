#include "msm2/object_allocation.h"
#include "msm2/settings.h"
#include "msm2/strings.h"
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T>T Read(const void* p,size_t n=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T>void Write(void* p,size_t n,T v) {std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
bool Enabled(const ObjectAllocationState& s) {return Read<uint8_t>(s.configuration,0x28)!=0;}
int32_t Find(const void* array,const char* name) {
    const uint32_t hash=NameHash(name);
    const auto* rows=static_cast<const uint8_t*>(msm2::RelativeData(array));
    const int64_t count=Read<int32_t>(array,8);
    for(int64_t i=0;i<count;++i)if(Read<uint32_t>(rows,uint64_t(i)*32+0xc)==hash)return int32_t(i);
    return -1;
}
uint8_t* Row(const void* array,uint32_t index) {
    return const_cast<uint8_t*>(static_cast<const uint8_t*>(msm2::RelativeData(array)))+uint64_t(index)*32;
}
void Add(ObjectStatistics& s,uint32_t index,uint64_t bytes) {
    auto* current=reinterpret_cast<uint64_t*>(s.b+0x18+uint64_t(index)*8);
    auto* total=reinterpret_cast<uint64_t*>(s.b+0x228);
    std::atomic_ref<uint64_t>(*current).fetch_add(bytes,std::memory_order_seq_cst);
    std::atomic_ref<uint64_t>(*total).fetch_add(bytes,std::memory_order_seq_cst);
}
int32_t CompareSection(const char* a,const char* b,uint64_t count,ObjectStatisticsStartup& env) {
    for(uint64_t i=0;i<count;++i) {
        const int32_t first=env.LowerCase(int8_t(a[i])),second=env.LowerCase(int8_t(b[i]));
        if(first!=second)return std::bit_cast<int32_t>(uint32_t(first)-uint32_t(second));
        if(!first)break;
    }
    return 0;
}
uint64_t Peak(ObjectStatistics& s,uint32_t index) {
    const uint64_t offset=uint64_t(index)*8;
    const uint64_t current=Read<uint64_t>(s.b,0x18+offset),old=Read<uint64_t>(s.b,0x120+offset);
    //30f7b39..49 /30f75a6..af: signed64 compare, CMOVG ECX,EAX, then MOVSXD RAX,ECX.
    const uint32_t selected=uint32_t(std::bit_cast<int64_t>(old)>std::bit_cast<int64_t>(current)?old:current);
    return uint64_t(int64_t(std::bit_cast<int32_t>(selected)));
}
}
void RecordObjectAllocation(const char* name,uint64_t bytes,const ObjectAllocationState& s,ObjectStatisticsServices& env) {
    if(!Enabled(s))return;
    const int32_t found=Find(s.configuration,name);
    if(found==-1)return;
    const uint32_t index=uint32_t(found);const uint64_t offset=uint64_t(index)*8;
    Add(s.statistics,index,bytes);
    const uint64_t peak=Peak(s.statistics,index);
    const bool enabled=Enabled(s); //native CMP precedes peak publication, after both locked adds
    Write(s.statistics.b,0x120+offset,peak);
    if(!enabled)return;
    const uint64_t budget=Read<uint64_t>(Row(s.configuration,index),0x10);
    if(Read<uint64_t>(s.statistics.b,0x120+offset)>budget) {
        const auto* row=Row(s.configuration,index); //316cb90 resolves the live reference again
        env.BudgetExceeded(Read<void*>(s.statistics.b,8),index,name,
            Read<uint64_t>(s.statistics.b,0x120+offset),Read<uint64_t>(row,0x10));
    }
    if(index==32)env.BudgetExceeded(Read<void*>(s.statistics.b,8),index,s.unbudgetedName,
        Read<uint64_t>(s.statistics.b,0x120+offset),0);
}
void* AllocateTrackedObject(uint64_t bytes,const ObjectAllocationState& s,ObjectAllocationServices& env) {
    auto* memory=static_cast<uint8_t*>(env.Malloc(bytes+16));
    Write(memory,0,memory);
    if(env.TrackingSuppressed())Write<uint64_t>(memory,8,0);
    else {Write(memory,8,bytes);RecordObjectAllocation(s.slopName,bytes,s,env);}
    return memory+16;
}
void FreeTrackedObject(void* allocation,const ObjectAllocationState& s,ObjectAllocationServices& env) {
    if(!allocation){env.Free(allocation);return;}
    auto* memory=static_cast<uint8_t*>(allocation)-16;
    if(Read<void*>(memory)!=memory){env.Free(allocation);return;}
    const uint64_t bytes=Read<uint64_t>(memory,8);
    if(bytes && Enabled(s)) {
        const int32_t found=Find(s.configuration,s.slopName);
        if(found!=-1) {
            const uint32_t index=uint32_t(found);const uint64_t offset=uint64_t(index)*8;
            Add(s.statistics,index,0-bytes);
            Write(s.statistics.b,0x120+offset,Peak(s.statistics,index));
            if(std::bit_cast<int64_t>(Read<uint64_t>(s.statistics.b,0x18+offset))<0)
                env.NegativeBalance(s.negativeFormat,s.slopName);
        }
    }
    env.Free(memory);
}
void InitializeObjectStatistics(void* callback,const ObjectAllocationState& s,ObjectStatisticsStartup& env) {
    if(s.statistics.b[0])return;
    std::memset(s.statistics.b+0x18,0,0x108);
    std::memset(s.statistics.b+0x120,0,0x108);
    Write(s.statistics.b,8,callback);
    const auto* image=static_cast<const uint8_t*>(env.ModuleImage());
    const auto* header=image+int64_t(Read<int32_t>(image,0x3c));
    const uint64_t count=Read<uint16_t>(header,6);
    const auto* sections=header+0x18+Read<uint16_t>(header,0x14);
    for(uint64_t index=0;index<count;++index) {
        const auto* section=sections+index*40;
        uint32_t raw=Read<uint32_t>(section,0x10),virtualBytes=Read<uint32_t>(section,8);
        if(raw)RecordObjectAllocation(env.exeName,raw,s,env);
        if(virtualBytes>raw)RecordObjectAllocation(env.exeName,uint32_t(virtualBytes-raw),s,env);
        if(CompareSection(reinterpret_cast<const char*>(section),".tls",5,env)==0) {
            const uint64_t threads=uint64_t(int64_t(Read<int32_t>(s.statistics.b,0x230)));
            RecordObjectAllocation(env.threadsName,threads*Read<uint64_t>(s.statistics.b,0x238),s,env);
            if(virtualBytes>raw)raw=virtualBytes;
            Write(s.statistics.b,0x238,uint64_t(raw)+0x1000);
        }
    }
    if(Enabled(s)) {
        env.TrackingStart();
        if(Read<uint8_t>(s.configuration,0x2a)) {
            auto* first=Row(s.configuration,uint32_t(Find(s.configuration,env.initAllocatorName)));
            auto* second=Row(s.configuration,uint32_t(Find(s.configuration,env.threadScratchName)));
            Write(first,0x10,Read<uint64_t>(first,0x10)-0x1000000);
            Write(second,0x10,Read<uint64_t>(second,0x10)+0x1000000);
        }
    }
    if(void* next=Read<void*>(s.statistics.b,0x10))env.StartupCallback(next);
    s.statistics.b[0]=1;
}
} //namespace msm2::settings
