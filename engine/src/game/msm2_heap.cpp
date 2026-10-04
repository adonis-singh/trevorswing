#include "msm2_heap.h"
#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> void Write(void* p,T value) {std::memcpy(p,&value,sizeof value);}
[[noreturn]] void Unported(uint64_t callback) {
    throw std::logic_error("MSM2 runtime heap: unported installed backend callback "+std::to_string(callback));
}
}
struct Msm2Heap::Impl {
    Msm2Memory& memory;
    Msm2HeapServices& services;
    uint64_t imageBase;
    std::array<std::array<uint8_t,0x80>,5> tables{};
    std::array<const uint8_t*,5> types{};
    uint32_t limited;
    uint8_t failed;
    std::string unknown;
    std::function<uint64_t(const char*)> budget;
    Msm2HeapPoolServices* pools=nullptr;
    Msm2PrivateHeapServices* privateHeaps=nullptr;
    Impl(msm2::assets::InstalledImage& source,Msm2Memory& backing,Msm2HeapServices& required)
        :memory(backing),services(required),imageBase(source.imageBase()) {
        //312cc30/312d3b0 index the original837c688 table, retaining opaque VAs.
        const auto pointers=source.bytes(0x837c688,uint32_t(types.size()*8));
        for(size_t i=0;i<types.size();++i)if(const auto address=Read<uint64_t>(pointers.data()+i*8)) {
            const auto data=source.bytes(source.rva(address),tables[i].size());
            std::memcpy(tables[i].data(),data.data(),data.size());types[i]=tables[i].data();
        }
        const auto mode=source.bytes(0xa019448,4),failure=source.bytes(0xc1b1290,1);
        limited=Read<uint32_t>(mode.data());failed=failure[0];
        const auto name=source.bytes(0x837c6d0,32);
        for(const auto byte:name) {if(!byte)break;unknown.push_back(char(byte));}
        if(unknown.size()==name.size())throw std::runtime_error("MSM2 heap: unterminated installed failure name");
    }
    void require(void* callback,uint32_t expected) const {
        if(reinterpret_cast<uintptr_t>(callback)!=imageBase+expected)Unported(reinterpret_cast<uintptr_t>(callback));
    }
    Msm2PrivateHeapServices& privateProvider() {
        if(!privateHeaps)throw std::logic_error("MSM2 mode4 requires the actual platform private-heap provider");
        return *privateHeaps;
    }
    uint32_t callback(void* address) const {
        const auto value=reinterpret_cast<uintptr_t>(address);
        if(value<imageBase||value-imageBase>UINT32_MAX)Unported(value);
        return uint32_t(value-imageBase);
    }
};
Msm2Heap::Msm2Heap(msm2::assets::InstalledImage& source,Msm2Memory& memory,Msm2HeapServices& services)
    :impl_(std::make_unique<Impl>(source,memory,services)) {}
Msm2Heap::~Msm2Heap()=default;
msm2::settings::HeapState Msm2Heap::heapState() const {return {impl_->types.data(),impl_->limited};}
msm2::settings::HeapAllocationState Msm2Heap::allocationState() {return {impl_->failed,impl_->unknown.c_str()};}
uint32_t& Msm2Heap::limitedMode() {return impl_->limited;}
void Msm2Heap::setBudgetProvider(std::function<uint64_t(const char*)> provider) {impl_->budget=std::move(provider);}
void Msm2Heap::bindPools(Msm2HeapPoolServices& pools) {
    if(impl_->pools)throw std::logic_error("MSM2 heap pool provider is already bound");
    impl_->pools=&pools;
}
void Msm2Heap::unbindPools(Msm2HeapPoolServices& pools) {
    if(impl_->pools!=&pools)throw std::logic_error("MSM2 heap pool provider owner differs");
    impl_->pools=nullptr;
}
void Msm2Heap::bindPrivateHeaps(Msm2PrivateHeapServices& provider) {
    if(impl_->privateHeaps)throw std::logic_error("MSM2 private-heap provider is already bound");
    impl_->privateHeaps=&provider;
}
void Msm2Heap::unbindPrivateHeaps(Msm2PrivateHeapServices& provider) {
    if(impl_->privateHeaps!=&provider)throw std::logic_error("MSM2 private-heap provider owner differs");
    impl_->privateHeaps=nullptr;
}
void Msm2Heap::construct(msm2::settings::Heap& heap) {
    //312bc80 clears the30830c0 critical-section prefix, then the whole native object.
    std::memset(heap.b+8,0,0x28);std::memset(heap.b,0,sizeof heap.b);
}
void Msm2Heap::destroy(msm2::settings::Heap& heap) {
    //312c230: two deferred lists; node count+0, allocations+8, next+1fe8.
    for(unsigned offset:{0xa0u,0xa8u}) {
        auto* node=Read<uint8_t*>(heap.b+offset);
        while(node) {
            const auto count=Read<uint64_t>(node);
            auto* next=Read<uint8_t*>(node+0x1fe8);
            for(uint64_t i=0;i<count;++i)
                msm2::settings::FreeHeap(heap,Read<void*>(node+8+i*8),*this);
            // Original rereads the deferred-storage owner after each list node.
            msm2::settings::FreeHeap(*Read<msm2::settings::Heap*>(heap.b+0x98),node,*this);
            node=next;
        }
        Write<uint64_t>(heap.b+offset,0);
    }
    std::memset(heap.b+0x98,0,24);
    if(auto* child=Read<msm2::settings::Heap*>(heap.b+0x50)) {
        destroy(*child);Write<uint64_t>(heap.b+0x50,0);
    }
    if(Read<uint32_t>(heap.b+0x64)&0x40) {
        impl_->services.DeleteCriticalSection(heap.b+8);
        std::memset(heap.b+8,0,0x28); //3083120 after the actual platform deletion.
    }
    if(Read<void*>(heap.b))destroyBackend(heap);
    std::memset(heap.b,0,sizeof heap.b);
}
void Msm2Heap::destroyBackend(msm2::settings::Heap& heap) {
    const auto* type=Read<const uint8_t*>(heap.b);
    if(!type)throw std::logic_error("MSM2 heap backend destruction without an initialized type");
    void* callback=Read<void*>(type+8);
    if(impl_->callback(callback)==0x3131480) {
        impl_->privateProvider().DestroyPrivateHeap(Read<void*>(heap.b+0xd8));
        Write<uint64_t>(heap.b+0xd8,0); //3131480 ignores the OS return value.
    } else {
        impl_->require(callback,0x3131190);
        msm2::settings::DestroyTlsfHeap(heap,impl_->memory);
    }
}
uint64_t Msm2Heap::Reserve(void* callback,void*) {
    if(impl_->callback(callback)!=0x3131530)impl_->require(callback,0x3131310);
    return 0; //Both complete native reserve callbacks return zero.
}
void Msm2Heap::CriticalSection(void* p,uint32_t spin,const char* name,bool tracked) {impl_->services.CriticalSection(p,spin,name,tracked);}
uint32_t Msm2Heap::ThreadId() {return impl_->services.ThreadId();}
bool Msm2Heap::Initialize(void* callback,msm2::settings::Heap& heap,void* memory,uint64_t bytes,uint32_t,uint64_t,uint64_t) {
    if(impl_->callback(callback)==0x3131440) {
        void* handle=impl_->privateProvider().CreatePrivateHeap(0,bytes<=0x100000?bytes:0x100000,0);
        Write(heap.b+0xd8,handle);return handle!=nullptr;
    }
    impl_->require(callback,0x31310e0);return msm2::settings::InitializeTlsfHeap(heap,memory,bytes,impl_->memory);
}
bool Msm2Heap::InitializeBookkeeping(void* callback,msm2::settings::Heap& heap,void* memory,uint64_t bytes,void*,uint64_t,uint64_t) {
    if(impl_->callback(callback)==0x3131440)return Initialize(callback,heap,memory,bytes,0,0,0);
    //31310e0 consumes only its first three arguments, including on the312d3b0 path.
    impl_->require(callback,0x31310e0);return msm2::settings::InitializeTlsfHeap(heap,memory,bytes,impl_->memory);
}
void Msm2Heap::Snapshot(void* callback,msm2::settings::Heap& heap,std::span<uint8_t,72> out) {
    if(impl_->callback(callback)==0x3131540) {
        Write<uint64_t>(out.data(),0);Write<uint64_t>(out.data()+8,0);
        Write(out.data()+0x10,Read<uint64_t>(heap.b+0x88));
        Write(out.data()+0x18,Read<uint64_t>(heap.b+0x80));
        Write(out.data()+0x20,Read<uint64_t>(heap.b+0x88));
        Write<uint64_t>(out.data()+0x28,0);Write<uint64_t>(out.data()+0x30,UINT64_MAX);
        Write(out.data()+0x38,uint32_t(impl_->memory.hostPageSize()));
        Write<uint32_t>(out.data()+0x40,4);return; //Native +3c padding remains untouched.
    }
    impl_->require(callback,0x3131320);msm2::settings::SnapshotTlsfHeap(heap,out);
}
uint64_t Msm2Heap::Budget(const char* name) {
    if(!impl_->budget)throw std::logic_error("MSM2 heap: actual configured budget source is not bound");
    return impl_->budget(name);
}
void* Msm2Heap::AllocateBookkeeping(void* callback,uint64_t bytes,uint32_t alignment,const char* name) {return impl_->services.AllocateBookkeeping(callback,bytes,alignment,name);}
void Msm2Heap::InitializePool(void* pool,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,const char* name,uint32_t flags) {
    if(impl_->pools)impl_->pools->InitializePool(pool,bytes,sizes,count,exponent,name,flags);
    else impl_->services.InitializePool(pool,bytes,sizes,count,exponent,name,flags);
}
void Msm2Heap::Lock(void* section) {impl_->services.Lock(section);}
void Msm2Heap::Unlock(void* section) {impl_->services.Unlock(section);}
void* Msm2Heap::BackendAllocate(void* callback,msm2::settings::Heap& heap,uint64_t bytes,const char*,uint64_t alignment) {
    if(impl_->callback(callback)==0x31314c0)
        return impl_->privateProvider().AllocatePrivateHeap(Read<void*>(heap.b+0xd8),(Read<uint32_t>(heap.b+0x64)&2)<<2,bytes);
    impl_->require(callback,0x3131210);return msm2::settings::AllocateTlsfHeap(heap,bytes,alignment);
}
void* Msm2Heap::BackendReallocate(void* callback,msm2::settings::Heap&,void*,uint64_t,const char*,uint64_t) {
    // Actual mode1/mode4 table+28 is NULL: canonical312d1a0 uses allocate/copy/free.
    Unported(reinterpret_cast<uintptr_t>(callback));
}
void Msm2Heap::BackendFree(void* callback,msm2::settings::Heap& heap,void* allocation) {
    if(impl_->callback(callback)==0x31314e0) {
        impl_->privateProvider().FreePrivateHeap(Read<void*>(heap.b+0xd8),0,allocation);return;
    }
    impl_->require(callback,0x3131260);msm2::settings::FreeTlsfHeap(heap,allocation);
}
uint64_t Msm2Heap::BackendSize(void* callback,msm2::settings::Heap& heap,void* allocation) {
    if(impl_->callback(callback)==0x3131510)
        return impl_->privateProvider().PrivateHeapSize(Read<void*>(heap.b+0xd8),0,allocation);
    impl_->require(callback,0x31312d0);return msm2::settings::ArenaSize(allocation);
}
bool Msm2Heap::BackendContains(void* callback,msm2::settings::Heap& heap,void* allocation) {
    if(impl_->callback(callback)==0x3131500)return false; //Complete native callback32c0c3.
    impl_->require(callback,0x31312a0);return msm2::settings::ContainsTlsfHeap(heap,allocation);
}
void* Msm2Heap::PoolAllocate(void* pool,uint64_t bytes) {return impl_->pools?impl_->pools->PoolAllocate(pool,bytes):impl_->services.PoolAllocate(pool,bytes);}
bool Msm2Heap::PoolFree(void* pool,void* allocation) {return impl_->pools?impl_->pools->PoolFree(pool,allocation):impl_->services.PoolFree(pool,allocation);}
uint64_t Msm2Heap::PoolSize(void* pool,void* allocation) {return impl_->pools?impl_->pools->PoolSize(pool,allocation):impl_->services.PoolSize(pool,allocation);}
uint32_t Msm2Heap::Random() {return impl_->services.Random();}
void Msm2Heap::Pattern(void* allocation,uint64_t bytes) {impl_->services.Pattern(allocation,bytes);}
void Msm2Heap::Failure(msm2::settings::Heap& heap,uint32_t flags) {impl_->services.Failure(heap,flags);}
} // namespace tse
