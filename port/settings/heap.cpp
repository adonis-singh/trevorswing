#include "msm2/settings.h"
#include "msm2/strings.h"
#include "tse/simd.h"
#include <bit>
#include <cstring>

namespace msm2::settings {
namespace {
template<class T> T Read(const void* p) { T v;std::memcpy(&v,p,sizeof v);return v; }
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
void ClearLinearHeap(LinearHeap& heap) {
    for(unsigned offset:{0u,8u,0x10u,0x18u,0x34u,0x20u,0x28u})Write<uint64_t>(heap.b+offset,0);
    Write<uint32_t>(heap.b+0x30,0);
}
uint32_t PageProtection(uint32_t flags) {
    switch(flags) {
    case 0:case 2:case 4:return 4;
    case 1:return 2;
    case 3:return 0x404;
    default:return 0;
    }
}
}

uint64_t MemoryBudget(const void* configuredArray,const char* name) {
    const uint32_t hash=NameHash(name);
    const auto* rows=static_cast<const uint8_t*>(msm2::RelativeData(configuredArray));
    const int32_t count=Read<int32_t>(static_cast<const uint8_t*>(configuredArray)+8);
    for(int64_t i=0;i<count;++i)if(Read<uint32_t>(rows+i*32+0xc)==hash) {
        // Original316cb90 resolves the retained array again after the search.
        rows=static_cast<const uint8_t*>(msm2::RelativeData(configuredArray));
        return Read<uint64_t>(rows+uint64_t(uint32_t(i))*32+0x10);
    }
    return 0;
}

void* ReserveMemoryPages(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name,PageMemoryEnv& env) {
    const uint64_t bytes=pageSize*pages;
    if(void* memory=env.AllocateVirtual(nullptr,bytes,0x2000,PageProtection(flags)))return memory;
    const uint32_t error=env.LastError();
    env.ReserveFailure(uint32_t(bytes),name?name:"(unnamed)",error);
    return nullptr;
}
bool CommitMemoryPages(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,PageMemoryEnv& env) {
    return env.AllocateVirtual(address,pageSize*pages,0x1000,PageProtection(flags))==address;
}
bool DecommitMemoryPages(void* address,uint64_t pageSize,uint64_t pages,PageMemoryEnv& env) {
    const uint64_t bytes=pageSize*pages;
    if(env.FreeVirtual(address,bytes,0x4000))return true;
    const uint32_t error=env.LastError();env.DecommitFailure(address,uint32_t(bytes),error);return false;
}
bool ReleaseMemoryPages(void* address,PageMemoryEnv& env) {
    if(!address)return true;
    if(env.FreeVirtual(address,0,0x8000))return true;
    const uint32_t error=env.LastError();env.ReleaseFailure(address,error);return false;
}
void* AllocateMemoryPages(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name,PageMemoryEnv& env) {
    void* memory=ReserveMemoryPages(pageSize,pages,flags,name,env);
    if(!memory)return nullptr;
    if(CommitMemoryPages(memory,pageSize,pages,flags,env))return memory;
    ReleaseMemoryPages(memory,env);return nullptr;
}
bool AllocateHeapBacking(uint32_t flags,void*& memory,uint64_t& bytes,uint64_t requested,const char* name,
                         const LinearHeapState& state,HeapPageEnv& env) {
    const uint64_t page=(flags&0x400)?state.largePageSize:state.pageSize;
    if(!page)env.DivisionFault();
    const uint64_t pages=(requested-1+page)/page;
    const uint32_t protection=(flags&0x4000)?2:(flags&0x8000)?1:(flags&0x10000)?3:0;
    if(void* backing=AllocateMemoryPages(page,pages,protection,name,env)) {
        memory=backing;bytes=pages*page;return true;
    }
    return false;
}
bool FreeHeapBacking(uint32_t flags,void* memory,const LinearHeapState& state,PageMemoryEnv& env) {
    //312c3e0 reads the selected page quantum;3134090 does not consume it.
    const uint64_t page=(flags&0x400)?state.largePageSize:state.pageSize;(void)page;
    return ReleaseMemoryPages(memory,env);
}

void DestroyLinearHeap(LinearHeap& heap,const LinearHeapState& state,LinearHeapBackingEnv& env) {
    const uint32_t flags=Read<uint32_t>(heap.b+0x24);
    if(flags&1)if(void* memory=Read<void*>(heap.b+8)) {
        const uint64_t page=(flags&2)?state.largePageSize:state.pageSize;
        const uint64_t committed=Read<uint32_t>(heap.b+0x18);
        if(committed) {
            if(!page)env.DivisionFault();
            if(env.Decommit(memory,page,(committed-1+page)/page,"MemAllocLinear"))Write<uint32_t>(heap.b+0x18,0);
        }
        env.Release(Read<void*>(heap.b+8),page,"MemAllocLinear");
    }
    ClearLinearHeap(heap);
}
bool InitializeLinearHeap(LinearHeap& heap,uint64_t reserveBytes,uint64_t initialBytes,uint64_t commitBytes,
                          uint64_t alignment,const char* name,void* log,int32_t logCount,uint8_t largePages,
                          const LinearHeapState& state,LinearHeapBackingEnv& env) {
    Write(heap.b,name);
    const uint64_t minimum=std::bit_cast<int64_t>(alignment)>1?alignment:1;
    const uint64_t page=largePages?state.largePageSize:state.pageSize;
    if(!page)env.DivisionFault();
    const uint64_t pages=(reserveBytes-1+page)/page;
    void* memory=env.Reserve(page,pages,0,name);Write(heap.b+8,memory);
    if(!memory) {DestroyLinearHeap(heap,state,env);return false;}
    Write(heap.b+0x14,uint32_t(commitBytes));Write<uint64_t>(heap.b+0x18,0);Write<uint32_t>(heap.b+0x38,0);
    Write(heap.b+0x10,uint32_t(page)*uint32_t(pages));
    uint32_t rounded=uint32_t(minimum)-1;
    for(unsigned shift:{1u,2u,4u,8u,16u})rounded|=rounded>>shift;
    Write(heap.b+0x20,rounded+1);Write(heap.b+0x24,uint32_t(largePages)*2|1);
    if(initialBytes) {
        const uint64_t initialPages=(initialBytes-1+page)/page;
        if(!env.Commit(memory,page,initialPages,0,name)) {DestroyLinearHeap(heap,state,env);return false;}
        Write(heap.b+0x18,uint32_t(page)*uint32_t(initialPages));
    }
    Write(heap.b+0x28,log);Write(heap.b+0x34,logCount);Write<uint32_t>(heap.b+0x30,0);
    return true;
}

bool CommitLinearHeap(LinearHeap& heap,uint64_t requested,const LinearHeapState& state,LinearHeapEnv& env) {
    const uint64_t quantum=Read<uint32_t>(heap.b+0x14);
    const uint32_t committed=Read<uint32_t>(heap.b+0x18);
    uint64_t page=state.pageSize;
    uint64_t bytes=std::bit_cast<int64_t>(quantum)>std::bit_cast<int64_t>(requested)?quantum:requested;
    const uint64_t remaining=uint32_t(Read<uint32_t>(heap.b+0x10)-committed);
    if(heap.b[0x24]&2)page=state.largePageSize;
    if(std::bit_cast<int64_t>(remaining)<std::bit_cast<int64_t>(bytes))bytes=remaining;
    if(!page)env.DivisionFault();
    const uint64_t pages=(page-1+bytes)/page,rounded=pages*page;
    if(requested>rounded)return false;
    const uintptr_t address=uintptr_t(Read<void*>(heap.b+8))+committed;
    const char* name=Read<const char*>(heap.b);
    const bool result=env.Commit(reinterpret_cast<void*>(address),page,pages,0,name);
    if(result)Write(heap.b+0x18,Read<uint32_t>(heap.b+0x18)+uint32_t(rounded));
    return result;
}
//Complete3131670: cache aligned offset/end across commit; log fields remain live after publication.
void* AllocateLinearHeap(LinearHeap& heap,uint64_t bytes,uint64_t alignment,const char* name,
                         const LinearHeapState& state,LinearHeapEnv& env) {
    uint64_t minimum=Read<uint32_t>(heap.b+0x20);
    uint64_t offset=Read<uint32_t>(heap.b+0x1c);
    if(std::bit_cast<int64_t>(alignment)>std::bit_cast<int64_t>(minimum))minimum=alignment;
    offset=(offset+minimum-1)&~(minimum-1);
    const uint64_t end=offset+bytes;
    bool accepted=end<=Read<uint32_t>(heap.b+0x10);
    if(accepted && (heap.b[0x24]&1)) {
        const uint32_t committed=Read<uint32_t>(heap.b+0x18);
        if(end>committed)accepted=CommitLinearHeap(heap,end-committed,state,env);
    }
    if(!accepted) {
        if(void* callback=Read<void*>(heap.b+0x40))env.AllocationFailure(callback,heap,name?name:state.unknownName,bytes);
        return nullptr;
    }
    const uint32_t prior=Read<uint32_t>(heap.b+0x38),lowEnd=uint32_t(end);
    const int64_t index=Read<int32_t>(heap.b+0x30);
    auto* log=Read<uint8_t*>(heap.b+0x28);
    Write(heap.b+0x1c,lowEnd);
    void* allocation=reinterpret_cast<void*>(uintptr_t(Read<void*>(heap.b+8))+offset);
    Write(heap.b+0x38,lowEnd>prior?lowEnd:prior);Write(heap.b+0x30,uint32_t(index)+1);
    if(log && index<Read<int32_t>(heap.b+0x34)) {
        const uint64_t position=uint64_t(index)*24;
        Write(log+position,name?name:state.unknownName);
        Write(Read<uint8_t*>(heap.b+0x28)+position+8,allocation);
        Write(Read<uint8_t*>(heap.b+0x28)+position+0x10,bytes);
    }
    const int32_t capacity=Read<int32_t>(heap.b+0x34);
    if(capacity && index==capacity)env.LogExhausted(Read<const char*>(heap.b));
    return allocation;
}

namespace {
template<class Initialize>
bool InitializeHeapBody(Heap& heap,void* memory,uint64_t bytes,void* bookkeeping,uint64_t reserve,
                        const char* name,uint32_t flags,uint64_t alignment,int32_t mode,
                        const HeapState& state,HeapEnv& env,Initialize initialize) {
    Write(heap.b+0x4d8,alignment);
    Write<uint64_t>(heap.b+0x48,0);Write<uint64_t>(heap.b+0x50,0);Write<uint64_t>(heap.b+0x58,0);
    if(!mode) {
        if(bookkeeping)mode=2;
        else if(state.limitedMode && !memory) {
            mode=4;flags&=~uint32_t(0x40);
            //312cce9..cef: signed64 cap followed by unconditional signed32 extension.
            if(std::bit_cast<int64_t>(bytes)>0x100000)bytes=0x100000;
            bytes=uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(bytes))));
        } else mode=1;
    }
    std::memset(heap.b+0xd8,0,0x400);
    Write(heap.b+0x38,name);Write(heap.b+0x60,mode);Write(heap.b+0x64,flags);
    Write(heap.b,state.types[mode]);
    const uint32_t lowAlignment=std::bit_cast<int64_t>(alignment)>8?uint32_t(alignment):8;
    Write(heap.b+0x40,uint64_t(int64_t(std::bit_cast<int32_t>(lowAlignment))));
    if(flags&0x40)env.CriticalSection(heap.b+8,0x50,"Unnamed Critical Section",true);
    else Write<uint64_t>(heap.b+0x4e0,env.ThreadId());
    //312cd67: platform initialization may replace the backend. Its vf0 is mandatory.
    const uint8_t* type=Read<const uint8_t*>(heap.b);
    if(!initialize(Read<void*>(type),heap,memory,bytes,bookkeeping,reserve,alignment))return false;
    Write(heap.b+0x70,memory);
    if(!memory) {
        std::array<uint8_t,72> snapshot{};
        type=Read<const uint8_t*>(heap.b);
        if(type)if(void* callback=Read<void*>(type+0x58))env.Snapshot(callback,heap,snapshot);
        Write(heap.b+0x70,Read<uint64_t>(snapshot.data()));
    }
    Write(heap.b+0x78,bytes);
    return true;
}
}
bool InitializeHeap(Heap& heap,void* memory,uint64_t bytes,const char* name,uint32_t flags,
                    uint64_t alignment,void* parent,int32_t mode,const HeapState& state,HeapEnv& env) {
    //312cc79..ca8: reserve is optional and precedes the live mode0 configuration read.
    uint64_t reserve=0;
    const uint8_t* type=state.types[mode?mode:1];
    if(type)if(void* callback=Read<void*>(type+0x48))
        reserve=(env.Reserve(callback,parent)+0xffffu)&~uint64_t(0xffffu);
    return InitializeHeapBody(heap,memory,bytes,nullptr,reserve,name,flags,alignment,mode,state,env,
        [&env](void* callback,Heap& h,void* m,uint64_t b,void*,uint64_t r,uint64_t a) {return env.Initialize(callback,h,m,b,0,r,a);});
}
bool InitializeHeapWithBookkeeping(Heap& heap,void* memory,uint64_t bytes,void* bookkeeping,uint64_t reserve,
                                   const char* name,uint32_t flags,uint64_t alignment,int32_t mode,
                                   const HeapState& state,ConfiguredHeapEnv& env) {
    return InitializeHeapBody(heap,memory,bytes,bookkeeping,reserve,name,flags,alignment,mode,state,env,
        [&env](void* callback,Heap& h,void* m,uint64_t b,void* book,uint64_t r,uint64_t a) {return env.InitializeBookkeeping(callback,h,m,b,book,r,a);});
}
bool InitializeConfiguredHeap(Heap& heap,const char* name,const void* configuration,void* pool,Heap* tracking,
                              void* allocator,const void* percentage,const uint64_t& largePageBytes,
                              const HeapState& state,ConfiguredHeapEnv& env) {
    const auto* config=static_cast<const uint8_t*>(configuration);
    uint64_t bytes;
    if(percentage) {
        const auto* source=static_cast<const uint8_t*>(percentage);
        const uint64_t budget=env.Budget(Read<const char*>(source));
        const uint32_t percent=Read<uint32_t>(source+8);
        const uint64_t product=budget*percent;
        const uint64_t high=uint64_t((static_cast<unsigned __int128>(product)*0x47ae147ae147ae15ull)>>64);
        uint64_t part=(((product-high)>>1)+high)>>6;
        const uint64_t page=largePageBytes;
        if(percent<50)part=part-1+page;
        part&=~(page-1);
        bytes=part>0x10000?part:0x10000;
    } else bytes=env.Budget(name);
    const uint64_t page=largePageBytes;
    int32_t mode=Read<int32_t>(config+0x10);
    if(!mode)mode=state.limitedMode?4:1;
    const float fraction=Read<float>(config+0x2c);
    double budget;
    if(std::bit_cast<int64_t>(bytes)<0) {
        const uint64_t half=(bytes>>1)|(bytes&1);
        budget=simd::cvtsd_f64(simd::cvtsi64_sd(simd::setzero_pd(),int64_t(half)));
        budget=simd::add_sd(budget,budget);
    } else budget=simd::cvtsd_f64(simd::cvtsi64_sd(simd::setzero_pd(),int64_t(bytes)));
    double split=simd::mul_sd(simd::cvtss_sd(fraction),budget);
    uint64_t upper=0;
    if(!simd::comi_sd(simd::set_sd(split),simd::set_sd(0x1p63)).cf) {
        split=simd::sub_sd(split,0x1p63);
        if(simd::comi_sd(simd::set_sd(split),simd::set_sd(0x1p63)).cf)upper=uint64_t(1)<<63;
    }
    uint64_t poolBytes=(uint64_t(simd::cvttsd_si64(simd::set_sd(split)))+upper-1+page)&~(page-1);
    const uint64_t total=bytes;bytes-=poolBytes;
    int32_t count=0;while(count<16&&Read<uint16_t>(config+0x30+count*2))++count;
    const bool fractionZero=simd::comi_ss(simd::set_ss(fraction),simd::setzero_ps()).zf;
    if(fractionZero?(pool||count):(!pool||!count)) {bytes=total;poolBytes=0;}
    uint32_t flags=Read<uint32_t>(config+0x14);
    const uint64_t alignment=Read<uint64_t>(config+0x18);
    void* parent=reinterpret_cast<void*>(uint64_t(int64_t(Read<int32_t>(config+0x28))));
    if(flags&0x18000) {
        uint64_t reserve=0;
        if(const uint8_t* type=state.types[mode?mode:1])if(void* callback=Read<void*>(type+0x48))
            reserve=(env.Reserve(callback,parent)+0xffffu)&~uint64_t(0xffffu);
        void* bookkeeping=env.AllocateBookkeeping(allocator,reserve,0x40,"Bookkeeping");
        if(!bookkeeping)return false;
        flags=Read<uint32_t>(config+0x14);
        if(!InitializeHeapWithBookkeeping(heap,nullptr,bytes,bookkeeping,reserve,name,flags,alignment,mode,state,env))return false;
    } else if(!InitializeHeap(heap,nullptr,bytes,name,flags,alignment,parent,mode,state,env))return false;
    if(Read<uint32_t>(config+0x50)) {
        Write(heap.b+0x98,tracking?tracking:&heap);Write<uint64_t>(heap.b+0xa0,0);Write<uint64_t>(heap.b+0xa8,0);
    }
    if(poolBytes) {
        uint32_t exponent=0;
        for(int32_t i=0;i<count;++i) {
            const uint32_t size=Read<uint16_t>(config+0x30+i*2);
            while(size>=std::rotl(uint32_t(1),int(exponent)))++exponent;
        }
        env.InitializePool(pool,poolBytes,reinterpret_cast<const uint16_t*>(config+0x30),count,
                           exponent>12?exponent:12,name,Read<uint32_t>(config+0x14));
        Write(heap.b+0x48,pool);Write(heap.b+0x58,Read<uint64_t>(static_cast<const uint8_t*>(pool)+0x20));
    }
    return true;
}

bool InitializeTlsfHeap(Heap& heap,void* memory,uint64_t bytes,HeapBackingEnv& env) {
    Write<uint64_t>(heap.b+0xe0,0);Write<uint64_t>(heap.b+0xe8,0);
    Write<uint64_t>(heap.b+0xd8,0);Write<uint64_t>(heap.b+0xf0,0);
    if(!memory) {
        const char* name=Read<const char*>(heap.b+0x38);
        if(!env.Backing(heap,Read<uint32_t>(heap.b+0x64),memory,bytes,bytes,name?name:"Unnamed"))return false;
        Write(heap.b+0xe8,memory);
    }
    Write(heap.b+0xe0,memory);Write(heap.b+0xf0,bytes);
    Write(heap.b+0xd8,InitializeArena(memory,bytes,env));
    return true;
}
void ResetTlsfHeap(Heap& heap,ArenaEnv& env) {
    void* memory=Read<void*>(heap.b+0xe0);
    const uint64_t bytes=Read<uint64_t>(heap.b+0xf0);
    Write(heap.b+0xd8,InitializeArena(memory,bytes,env));
}
void DestroyTlsfHeap(Heap& heap,HeapBackingEnv& env) {
    //3131199 calls31362f0, an empty RET;owned backing is released before field clears.
    if(void* memory=Read<void*>(heap.b+0xe8))env.FreeBacking(Read<uint32_t>(heap.b+0x64),memory);
    Write<uint64_t>(heap.b+0xd8,0);Write<uint64_t>(heap.b+0xe0,0);
    Write<uint64_t>(heap.b+0xe8,0);Write<uint64_t>(heap.b+0xf0,0);
}
void SnapshotTlsfHeap(Heap& heap,std::span<uint8_t,72> out) {
    Write(out.data(),Read<uint64_t>(heap.b+0xe0));Write<uint64_t>(out.data()+8,0);
    Write(out.data()+0x10,Read<uint64_t>(heap.b+0xf0));
    Write(out.data()+0x18,Read<uint64_t>(heap.b+0x80));
    Write(out.data()+0x20,Read<uint64_t>(heap.b+0x88));
    Write<uint32_t>(out.data()+0x40,1);Write<uint32_t>(out.data()+0x38,0);
}
void RecordHeapAllocation(Heap& heap,void* allocation,uint64_t bytes,bool skipCount) {
    if(!allocation) {
        Write(heap.b+0xb0,Read<uint32_t>(heap.b+0xb0)+1);
        Write(heap.b+0xb8,Read<uint64_t>(heap.b+0xb8)+bytes);return;
    }
    if(!skipCount) {
        const uint32_t count=Read<uint32_t>(heap.b+0x68)+1;
        Write(heap.b+0x68,count);
        const uint32_t peak=Read<uint32_t>(heap.b+0x6c);
        Write(heap.b+0x6c,std::bit_cast<int32_t>(peak)>std::bit_cast<int32_t>(count)?peak:count);
    }
    const uint64_t current=Read<uint64_t>(heap.b+0x80)+bytes;
    Write(heap.b+0x80,current);
    const uint64_t prior=Read<uint64_t>(heap.b+0x88);
    const uint64_t peak=std::bit_cast<int64_t>(prior)>std::bit_cast<int64_t>(current)?prior:current;
    Write(heap.b+0x88,peak);Write(heap.b+0x90,peak);
}
void RecordHeapFree(Heap& heap,uint64_t bytes) {
    Write(heap.b+0x68,Read<uint32_t>(heap.b+0x68)-1);
    Write(heap.b+0x80,Read<uint64_t>(heap.b+0x80)-bytes);
}
void* AllocateTlsfHeap(Heap& heap,uint64_t bytes,uint64_t alignment) {
    void* allocation=AllocateArena(Read<void*>(heap.b+0xd8),alignment,bytes);
    if(allocation)RecordHeapAllocation(heap,allocation,ArenaSize(allocation),false);
    return allocation;
}
void FreeTlsfHeap(Heap& heap,void* allocation) {
    RecordHeapFree(heap,ArenaSize(allocation));
    FreeArena(Read<void*>(heap.b+0xd8),allocation);
}
bool ContainsTlsfHeap(Heap& heap,void* allocation) {
    const uint64_t pointer=reinterpret_cast<uintptr_t>(allocation),start=Read<uint64_t>(heap.b+0xe0);
    return pointer>=start && pointer<start+Read<uint64_t>(heap.b+0xf0);
}
uint64_t HeapAllocationSize(Heap& heap,void* allocation,HeapAllocationEnv& env) {
    if(!allocation)return 0;
    const uint32_t flags=Read<uint32_t>(heap.b+0x64);
    if(flags&0x800)allocation=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(allocation)-0x100);
    if(flags&0x40)env.Lock(heap.b+8);
    uint64_t size=0;
    Heap* child=Read<Heap*>(heap.b+0x50);
    if(child) {
        if(HeapContains(*child,allocation,env))size=HeapAllocationSize(*child,allocation,env);
        else size=env.BackendSize(Read<void*>(Read<const uint8_t*>(heap.b)+0x38),heap,allocation);
    } else {
        void* pool=Read<void*>(heap.b+0x48);
        if(pool)size=env.PoolSize(pool,allocation);
        if(!size)size=env.BackendSize(Read<void*>(Read<const uint8_t*>(heap.b)+0x38),heap,allocation);
    }
    if(Read<uint32_t>(heap.b+0x64)&0x40)env.Unlock(heap.b+8);
    if(Read<uint32_t>(heap.b+0x64)&0x800)size-=0x100;
    if(Read<uint32_t>(heap.b+0x64)&0x1000)size-=0x100;
    return size;
}
bool HeapContains(Heap& heap,void* allocation,HeapAllocationEnv& env) {
    const uint32_t flags=Read<uint32_t>(heap.b+0x64);
    if(flags&0x800)allocation=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(allocation)-0x100);
    if(flags&0x40)env.Lock(heap.b+8);
    Heap* child=Read<Heap*>(heap.b+0x50);
    //312ceee: native successful child/pool lookups return before the parent's unlock.
    if(child) {if(HeapContains(*child,allocation,env))return true;}
    else if(void* pool=Read<void*>(heap.b+0x48))if(env.PoolSize(pool,allocation))return true;
    const bool result=env.BackendContains(Read<void*>(Read<const uint8_t*>(heap.b)+0x30),heap,allocation);
    if(Read<uint32_t>(heap.b+0x64)&0x40)env.Unlock(heap.b+8);
    return result;
}
void* AllocateHeap(Heap& heap,uint64_t bytes,const char* name,uint64_t alignment,
                    const HeapAllocationState& state,HeapAllocationEnv& env) {
    const uint32_t flags=Read<uint32_t>(heap.b+0x64);
    if(!Read<void*>(heap.b) || !bytes)return nullptr;
    if(!alignment)alignment=Read<uint64_t>(heap.b+0x40);
    uint64_t actual=bytes;
    if(flags&0x800)actual+=0x100;
    if(flags&0x1000)actual+=0x100;
    if(flags&0x40)env.Lock(heap.b+8);
    void* allocation=nullptr;
    if(actual<=Read<uint64_t>(heap.b+0x58)) {
        if(Heap* child=Read<Heap*>(heap.b+0x50))allocation=AllocateHeap(*child,actual,name,alignment,state,env);
        else if(void* pool=Read<void*>(heap.b+0x48))
            allocation=env.PoolAllocate(pool,(actual-1+alignment)&~(alignment-1));
    }
    if(!allocation) {
        allocation=env.BackendAllocate(Read<void*>(Read<const uint8_t*>(heap.b)+0x18),heap,actual,name,alignment);
        if(!allocation)if(Heap* child=Read<Heap*>(heap.b+0x50))
            if(actual>Read<uint64_t>(heap.b+0x58))allocation=AllocateHeap(*child,actual,name,alignment,state,env);
    }
    if(Read<uint32_t>(heap.b+0x64)&0x40)env.Unlock(heap.b+8);
    if(!allocation) {
        Write(heap.b+0xb0,Read<uint32_t>(heap.b+0xb0)+1);
        Write(heap.b+0xb8,Read<uint64_t>(heap.b+0xb8)+bytes);
        if(bytes>Read<uint64_t>(heap.b+0xc8)) {
            Write(heap.b+0xc8,bytes);Write(heap.b+0xc0,name?name:state.unknownName);
        }
        if(!(flags&0x200)) {
            state.failed=1;
            if(Read<uint32_t>(heap.b+0xb0)==1)env.Failure(heap,0);
        }
        return nullptr;
    }
    if(Read<uint32_t>(heap.b+0x64)) {
        if(Read<uint32_t>(heap.b+0x64)&0x800) {
            std::memset(allocation,0xef,0x100);
            allocation=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(allocation)+0x100);
        }
        if(flags&0x100e) {
            const uint64_t size=HeapAllocationSize(heap,allocation,env);
            if(flags&8)std::memset(allocation,int(env.Random()),size_t(size));
            else if(flags&4)env.Pattern(allocation,size);
            else if(Read<int32_t>(heap.b+0x60)!=4 && (flags&2))std::memset(allocation,0,size_t(size));
            if(Read<uint32_t>(heap.b+0x64)&0x1000)
                std::memset(reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(allocation)+size),0xef,0x100);
        }
    }
    return allocation;
}
void FreeHeap(Heap& heap,void* allocation,HeapAllocationEnv& env) {
    if(!allocation)return;
    const uint32_t flags=Read<uint32_t>(heap.b+0x64);
    if(flags) {
        if(flags&0x1000)HeapAllocationSize(heap,allocation,env);
        if(Read<uint32_t>(heap.b+0x64)&1)std::memset(allocation,0xcd,size_t(HeapAllocationSize(heap,allocation,env)));
        if(Read<uint32_t>(heap.b+0x64)&0x800)allocation=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(allocation)-0x100);
    }
    if(Read<uint32_t>(heap.b+0x64)&0x40)env.Lock(heap.b+8);
    bool freed=false;
    if(Heap* child=Read<Heap*>(heap.b+0x50)) {
        if(HeapContains(*child,allocation,env)) {FreeHeap(*child,allocation,env);freed=true;}
    } else if(void* pool=Read<void*>(heap.b+0x48))freed=env.PoolFree(pool,allocation);
    if(!freed)if(const uint8_t* type=Read<const uint8_t*>(heap.b))env.BackendFree(Read<void*>(type+0x20),heap,allocation);
    if(Read<uint32_t>(heap.b+0x64)&0x40)env.Unlock(heap.b+8);
}
void* ReallocateHeap(Heap& heap,uint64_t bytes,const char* name,uint64_t alignment,void* allocation,
                     const HeapAllocationState& state,HeapReallocationEnv& env) {
    if(!allocation)return AllocateHeap(heap,bytes,name,alignment,state,env);
    if(!bytes) {FreeHeap(heap,allocation,env);return nullptr;}
    Heap* child=Read<Heap*>(heap.b+0x50);
    const uint8_t* type=Read<const uint8_t*>(heap.b);
    if(Read<void*>(type+0x28)) {
        void* pool=Read<void*>(heap.b+0x48);
        if((!pool || !env.PoolSize(pool,allocation)) && child && HeapContains(*child,allocation,env)) {
            if(Read<uint32_t>(heap.b+0x64)&0x40)env.Lock(heap.b+8);
            void* result=env.BackendReallocate(Read<void*>(type+0x28),heap,allocation,bytes,name,alignment);
            if(Read<uint32_t>(heap.b+0x64)&0x40)env.Unlock(heap.b+8);
            return result;
        }
    }
    void* result=AllocateHeap(heap,bytes,name,alignment,state,env);
    if(!result)return nullptr;
    const uint64_t oldSize=HeapAllocationSize(heap,allocation,env);
    //312d28a..295: signed CMOVL selects low32, then MOVSXD; tail growth uses unsigned JAE.
    const uint32_t selected=std::bit_cast<int64_t>(oldSize)<std::bit_cast<int64_t>(bytes)?uint32_t(oldSize):uint32_t(bytes);
    const uint64_t copyBytes=uint64_t(int64_t(std::bit_cast<int32_t>(selected)));
    if(oldSize<bytes) {
        const uint32_t flags=Read<uint32_t>(heap.b+0x64);
        void* tail=reinterpret_cast<void*>(reinterpret_cast<uintptr_t>(result)+oldSize);
        if(flags&4)env.Pattern(tail,bytes-oldSize);
        else if(flags&2)std::memset(tail,0,size_t(bytes-oldSize));
    }
    std::memcpy(result,allocation,size_t(copyBytes));
    FreeHeap(heap,allocation,env);
    return result;
}
}  //namespace msm2::settings
