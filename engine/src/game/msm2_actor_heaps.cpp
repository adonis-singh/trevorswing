#include "msm2_actor_heaps.h"
#include "msm2_heap.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/pool.h"
#include "msm2/strings.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
std::string InstalledName(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,64);
    const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
    if(!end)throw std::logic_error("MSM2 Actor heap installed name is unterminated");
    return {reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data())};
}
//30f7d30 tests name presence, including a configured zero budget; it does not test budget!=0.
bool HasLimit(const msm2::settings::SystemMemorySettings& memory,const char* name) {
    const uint32_t hash=msm2::settings::NameHash(name);
    const auto* rows=static_cast<const uint8_t*>(msm2::RelativeData(memory.b));
    const int32_t count=Read<int32_t>(memory.b+8);
    for(int64_t i=0;i<count;++i)if(Read<uint32_t>(rows+i*32+0xc)==hash)return true;
    return false;
}
}
struct Msm2ActorHeaps::Impl final : Msm2HeapPoolServices,msm2::pool::Env {
    Msm2SettingsHost& host;
    uint64_t pageBytes,largePageBytes,poolGranularity;
    std::string unknownName,initName,dynamicName;
    msm2::settings::LinearHeap permanentHeader;
    Msm2Permanent permanent;
    msm2::settings::Heap dynamic;
    msm2::pool::Header pool;
    bool attempted=false,ready=false,poolInitialized=false;
    explicit Impl(Msm2SettingsHost& runtime)
        :host(runtime),pageBytes(Installed<uint64_t>(host.image(),0x837c948)),
         largePageBytes(Installed<uint64_t>(host.image(),0x837c938)),
         poolGranularity(Installed<uint64_t>(host.image(),0x837c930)),
         unknownName(InstalledName(host.image(),0x5d29e38)),
         initName(InstalledName(host.image(),0x52f5450)),dynamicName(InstalledName(host.image(),0x5d44960)),
         permanentHeader(Installed<msm2::settings::LinearHeap>(host.image(),0x9f162e0)),
         permanent(permanentHeader,{pageBytes,largePageBytes,unknownName.c_str()},host.memory()),
         dynamic(Installed<msm2::settings::Heap>(host.image(),0xbd523b0)),
         pool(Installed<msm2::pool::Header>(host.image(),0xbd52d90)) {
        host.settings().allocator(); // Actual parsed startup is mandatory before heap production.
        host.heap().construct(dynamic);
        host.heap().bindPools(*this);
    }
    ~Impl() {
        host.heap().destroy(dynamic); // Deferred frees require the still-live native pool.
        if(poolInitialized)msm2::pool::Destroy(pool,*this);
        host.heap().unbindPools(*this);
    }
    void requireReady() const {
        if(!ready)throw std::logic_error("MSM2 Actor allocations require initialized DynamicHeap");
    }
    void InitializePool(void* address,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,const char* name,uint32_t flags) override {
        if(address!=&pool)throw std::logic_error("MSM2 Actor pool storage owner differs");
        poolInitialized=true;
        msm2::pool::Initialize(pool,bytes,sizes,count,exponent,name,flags,poolGranularity,*this);
    }
    void* PoolAllocate(void* address,uint64_t bytes) override {return msm2::pool::Allocate(*static_cast<msm2::pool::Header*>(address),bytes,*this);}
    bool PoolFree(void* address,void* allocation) override {return msm2::pool::Free(*static_cast<msm2::pool::Header*>(address),allocation,*this);}
    uint64_t PoolSize(void* address,void* allocation) override {return msm2::pool::Size(*static_cast<msm2::pool::Header*>(address),allocation);}
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {return host.memory().AllocateVirtual(address,bytes,type,protection);}
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {return host.memory().FreeVirtual(address,bytes,type);}
    uint32_t LastError() override {return host.memory().LastError();}
    void ReserveFailure(uint32_t bytes,const char* name,uint32_t error) override {host.memory().ReserveFailure(bytes,name,error);}
    void DecommitFailure(void* address,uint32_t bytes,uint32_t error) override {host.memory().DecommitFailure(address,bytes,error);}
    void ReleaseFailure(void* address,uint32_t error) override {host.memory().ReleaseFailure(address,error);}
    uint32_t ThreadId() override {return host.heap().ThreadId();}
    [[noreturn]] void DivisionFault() override {host.memory().DivisionFault();}
};
Msm2ActorHeaps::Msm2ActorHeaps(Msm2SettingsHost& host):impl_(std::make_unique<Impl>(host)) {}
Msm2ActorHeaps::~Msm2ActorHeaps()=default;
bool Msm2ActorHeaps::initialize() {
    if(impl_->attempted)throw std::logic_error("MSM2 Actor heap startup already attempted");
    impl_->attempted=true;
    if(!impl_->permanent.Initialize(impl_->initName.c_str()))return false;
    //2af400b..408e retains native mode/profile selection. Missing-limit fallback
    //requires the actual default-template context producer, never a forced mode.
    if(impl_->host.heap().limitedMode()&&!HasLimit(impl_->host.settings().memory(),impl_->dynamicName.c_str()))
        throw std::logic_error("MSM2 Actor heap requires limited DynamicHeap default-template context");
    impl_->ready=msm2::settings::InitializeConfiguredHeap(impl_->dynamic,impl_->dynamicName.c_str(),
        impl_->host.settings().allocator().b,&impl_->pool,nullptr,
        reinterpret_cast<void*>(impl_->host.image().imageBase()+0x2af35a0),nullptr,impl_->largePageBytes,
        impl_->host.heap().heapState(),impl_->host.heap());
    return impl_->ready;
}
void* Msm2ActorHeaps::allocate(uint64_t bytes,const char* purpose,uint32_t alignment) {
    impl_->requireReady();
    return msm2::settings::AllocateHeap(impl_->dynamic,bytes,purpose,
        uint64_t(int64_t(std::bit_cast<int32_t>(alignment))),impl_->host.heap().allocationState(),impl_->host.heap());
}
void Msm2ActorHeaps::release(void* allocation) {
    impl_->requireReady();msm2::settings::FreeHeap(impl_->dynamic,allocation,impl_->host.heap());
}
Msm2Permanent& Msm2ActorHeaps::permanent() {impl_->requireReady();return impl_->permanent;}
msm2::settings::Heap& Msm2ActorHeaps::dynamic() {impl_->requireReady();return impl_->dynamic;}
msm2::pool::Header& Msm2ActorHeaps::pool() {impl_->requireReady();return impl_->pool;}
} //namespace tse
