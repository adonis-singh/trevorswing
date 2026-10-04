#include "msm2/scratch.h"
#include <atomic>
#include <bit>
#include <cstring>

namespace msm2::scratch {
namespace {
template<class T> T Read(const void* p,size_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> void Write(void* p,size_t offset,T v) {std::memcpy(static_cast<uint8_t*>(p)+offset,&v,sizeof v);}
Header* Select(Header& main,SelectionServices& services) {
    return services.IsMainThread()?&main:services.WorkerScratch();
}
}
uint32_t RegisterMainThread(MainThreadState& state) {
    uint32_t index=state.currentIndex;
    if(!index) {
        index=std::atomic_ref<uint32_t>(state.nextIndex).fetch_add(1,std::memory_order_seq_cst);
        state.currentIndex=index;
    }
    state.mainIndex=index;return index;
}
bool IsMainThread(const MainThreadState& state) {
    const uint32_t index=state.currentIndex;return state.mainIndex==index;
}
void Construct(Header& h) {std::memset(h.b,0,0x30);}
void Initialize(Header& h,void* backing,uint32_t capacity,uint32_t alignment,uint32_t flags,
                const char* name,void* extra,uint32_t count) {
    Write(h.b,0,backing);Write(h.b,8,capacity);Write(h.b,0xc,uint64_t(0));
    Write(h.b,0x1c,uint32_t(0));Write(h.b,0x28,uint32_t(0));
    --alignment;alignment|=alignment>>1;alignment|=alignment>>2;
    alignment|=alignment>>4;alignment|=alignment>>8;alignment|=alignment>>16;
    Write(h.b,0x14,alignment+1);Write(h.b,0x18,flags);
    Write(h.b,0x30,name?name:"(unnamed)");Write(h.b,0x20,extra);Write(h.b,0x2c,count);
}
void* Allocate(Header& h,uint64_t bytes,uint64_t alignment,const uint64_t& pageSize,Env& env) {
    uint64_t minimum=Read<uint32_t>(h.b,0x14);
    if(std::bit_cast<int64_t>(alignment)>int64_t(minimum))minimum=alignment;
    if(Read<uint8_t>(h.b,0x18)&1)return nullptr;
    const uint32_t flags=Read<uint32_t>(h.b,0x18);
    if(flags&2) {
        const uint32_t size32=std::bit_cast<int64_t>(bytes)>1?uint32_t(bytes):1;
        const uint64_t size=uint64_t(int64_t(std::bit_cast<int32_t>(size32)));
        const uint64_t base=Read<uint64_t>(h.b,0)+Read<uint32_t>(h.b,0xc);
        const uint64_t page=pageSize,mask=page-1;
        const uint64_t rounded=(size+page*2-1)&~mask;
        if(!page)env.DivisionFault();
        const uint64_t pages=rounded/page;
        (void)settings::DecommitMemoryPages(reinterpret_cast<void*>(uintptr_t(base)),page,pages,env);
        //Native reloads837c948 after decommit, but retains the first page/mask for offset updates.
        (void)settings::CommitMemoryPages(reinterpret_cast<void*>(uintptr_t(base)),pageSize,pages-1,0,env);
        const uint64_t tail=((size&mask)-1+minimum)&(0-minimum);
        Write(h.b,0xc,Read<uint32_t>(h.b,0xc)+uint32_t(page)*uint32_t(pages));
        return reinterpret_cast<void*>(uintptr_t(base+((page-tail)&mask)));
    }
    const uint64_t base=Read<uint64_t>(h.b,0),mask=minimum-1,remainder=base&mask;
    const uint64_t offset=((uint64_t(Read<uint32_t>(h.b,0xc))+remainder+mask)&~mask)-remainder;
    if(uint64_t(Read<uint32_t>(h.b,0x10))+offset+bytes<=Read<uint32_t>(h.b,8)) {
        Write(h.b,0xc,uint32_t(offset+bytes));return reinterpret_cast<void*>(uintptr_t(base+offset));
    }
    if((flags&0x18)!=0x18 && !(flags&0x20))Write(h.b,0x18,flags|0x10);
    return nullptr;
}
Scope* BeginScope(Scope& scope,Header& mainScratch,SelectionServices& services) {
    Header* h=Select(mainScratch,services);Write(scope.b,0,h);
    Write(scope.b,8,Read<uint32_t>(h->b,0xc));Write(scope.b,0xc,Read<uint32_t>(h->b,0x28));
    return &scope;
}
void EndScope(Scope& scope,const uint64_t& pageSize) {
    uint64_t front=Read<uint32_t>(scope.b,8);Header* h=Read<Header*>(scope.b);
    if(!(Read<uint8_t>(h->b,0x18)&1)) {
        if(Read<uint8_t>(h->b,0x18)&2) {
            const uint64_t page=pageSize;front=(front-1+page)&~(page-1);
        }
        Write(h->b,0xc,uint32_t(front));
    }
    h=Read<Header*>(scope.b);Write(h->b,0x28,Read<uint32_t>(scope.b,0xc));
}
void* AllocateCurrent(uint64_t bytes,uint64_t alignment,uint64_t,Header& mainScratch,
                      SelectionServices& services,const uint64_t& pageSize,Env& env) {
    Header* h=Select(mainScratch,services);return Allocate(*h,bytes,alignment,pageSize,env);
}
}  // namespace msm2::scratch
