#include "msm2/threads.h"
#include <atomic>
#include <cstring>

namespace msm2::threads {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,uint64_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
constexpr uint64_t kSlots=0xff,kGranularity=0x3fc0;
}  // namespace
uint8_t* CreateRecord(ThreadTable& table,const char* name,uint64_t stack,Services& services) {
    for(uint64_t slot=0;slot<kSlots;++slot) {
        uint8_t* record=table.b+slot*0x40;
        uint32_t expected=0;
        if(!std::atomic_ref<uint32_t>(*reinterpret_cast<uint32_t*>(record+0x38)).compare_exchange_strong(expected,1))continue;
        Write(record,0x10,name);
        Write<uint64_t>(record,8,0);
        Write<uint64_t>(record,0x18,0);
        const uint64_t granularity=Read<uint64_t>(table.b,kGranularity);
        Write<uint64_t>(record,0x20,0);
        Write(record,0x28,uint32_t(slot));
        services.RecordStack(((stack?stack:0x100000)-1+granularity)&~(granularity-1));
        return record;
    }
    return nullptr;
}
void RegisterMain(ThreadTable& table,uint64_t mainStack,Services& services) {
    const uint32_t id=services.CurrentThreadId();
    if(id) {
        for(uint64_t slot=0;slot<kSlots;++slot)
            if(Read<uint64_t>(table.b,slot*0x40)==id) {Write(table.b,slot*0x40+0x10,"Main");return;}
    }
    if(uint8_t* record=CreateRecord(table,"Main",mainStack,services)) {
        Write<uint64_t>(record,0,id);
        Write(record,8,services.CurrentThread());
    }
}
uint64_t Create(ThreadTable& table,uint64_t procedure,void* argument,uint64_t stack,int32_t priority,const char* name,
                int32_t affinity,Services& services) {
    uint8_t* record=CreateRecord(table,name,stack,services);
    if(!record)return 0;
    Write(record,0x18,procedure);
    Write(record,0x20,argument);
    Write(record,0x2c,priority);
    uint32_t id=0;
    void* handle=services.CreateSuspended(stack,record,id);
    Write<int64_t>(record,0x30,affinity);
    Write(record,8,handle);
    Write<uint64_t>(record,0,id);
    if(!handle)return 0;
    if(services.DebuggerPresent())services.Name(record,Read<const char*>(record,0x10));
    services.Resume(handle);
    return Read<uint64_t>(record,0);
}
void Start(uint8_t* record,const int32_t* priorities,Services& services) {
    services.SetThreadSlot(Read<uint32_t>(record,0x28));
    services.SetPriority(Read<void*>(record,8),priorities[Read<uint32_t>(record,0x2c)]);
    services.Name(record,Read<const char*>(record,0x10));
    if(const uint64_t mask=Read<uint64_t>(record,0x30))services.SetAffinity(Read<void*>(record,8),mask);
    services.Run(Read<uint64_t>(record,0x18),Read<void*>(record,0x20));
}
uint64_t Exit(ThreadTable& table,uint64_t value,Services& services) {
    const uint32_t id=services.CurrentThreadId();
    if(!id)return 0;
    for(uint64_t slot=0;slot<kSlots;++slot) {
        uint8_t* record=table.b+slot*0x40;
        if(Read<uint64_t>(record,0)!=id)continue;
        Write<uint64_t>(record,0x10,0);Write<uint64_t>(record,8,0);Write<uint64_t>(record,0,0);
        Write<uint32_t>(record,0x38,0);
        return value;
    }
    return value;
}
}  // namespace msm2::threads
