#include "msm2_actor_heaps.h"
#include "msm2_heap.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/pool.h"
#include "msm2/strings.h"
#include "tse/platform_heap.h"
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
template<class T> T& Module(Msm2SettingsHost& host,uint32_t rva) {return *reinterpret_cast<T*>(host.moduleData(rva,sizeof(T)));}
struct Msm2ActorHeaps::Impl final : Msm2HeapPoolServices,Msm2PrivateHeapServices,msm2::pool::Env {
    Msm2SettingsHost& host;
    PlatformHeap privateHeaps;
    uint64_t pageBytes,largePageBytes,poolGranularity;
    std::string unknownName,initName,dynamicName,assetBudgetName,smallAssetName,largeAssetName;
    // The module's statics at their rvas in the module image.
    msm2::settings::LinearHeap& permanentHeader;  //9f162e0
    Msm2Permanent permanent;
    msm2::settings::Heap& dynamic;  //bd523b0
    msm2::settings::Heap& smallAssets;  //bd519d0
    msm2::settings::Heap& largeAssets;  //bd51ec0
    msm2::pool::Header& pool;  //bd52d90
    uint64_t& assetThreshold;  //bd519c8
    uint64_t& assetBegin;  //bd52898
    uint64_t& assetEnd;  //bd52d88
    uint32_t& assetFailures;  //bd519c4
    bool attempted=false,ready=false,poolInitialized=false;
    bool assetsAttempted=false,assetsReady=false;
    explicit Impl(Msm2SettingsHost& runtime)
        :host(runtime),pageBytes(Installed<uint64_t>(host.image(),0x837c948)),
         largePageBytes(Installed<uint64_t>(host.image(),0x837c938)),
         poolGranularity(Installed<uint64_t>(host.image(),0x837c930)),
         unknownName(InstalledName(host.image(),0x5d29e38)),
         initName(InstalledName(host.image(),0x52f5450)),dynamicName(InstalledName(host.image(),0x5d44960)),
         assetBudgetName(InstalledName(host.image(),0x5d449e0)),
         smallAssetName(InstalledName(host.image(),0x5d449f0)),largeAssetName(InstalledName(host.image(),0x5d44a00)),
         permanentHeader(Module<msm2::settings::LinearHeap>(host,0x9f162e0)),
         permanent(permanentHeader,{pageBytes,largePageBytes,unknownName.c_str()},host.memory()),
         dynamic(Module<msm2::settings::Heap>(host,0xbd523b0)),
         smallAssets(Module<msm2::settings::Heap>(host,0xbd519d0)),
         largeAssets(Module<msm2::settings::Heap>(host,0xbd51ec0)),
         pool(Module<msm2::pool::Header>(host,0xbd52d90)),
         assetThreshold(Module<uint64_t>(host,0xbd519c8)),
         assetBegin(Module<uint64_t>(host,0xbd52898)),assetEnd(Module<uint64_t>(host,0xbd52d88)),
         assetFailures(Module<uint32_t>(host,0xbd519c4)) {
        host.settings().allocator(); // Actual parsed startup is mandatory before heap production.
        host.heap().construct(dynamic);
        host.heap().construct(smallAssets);host.heap().construct(largeAssets);
        host.heap().bindPools(*this);
        try {host.heap().bindPrivateHeaps(*this);}
        catch(...) {host.heap().unbindPools(*this);throw;}
    }
    ~Impl() {
        host.heap().destroy(smallAssets);host.heap().destroy(largeAssets);
        host.heap().destroy(dynamic); // Deferred frees require the still-live native pool.
        if(poolInitialized)msm2::pool::Destroy(pool,*this);
        host.heap().unbindPools(*this);
        host.heap().unbindPrivateHeaps(*this);
    }
    void requireReady() const {
        if(!ready)throw std::logic_error("MSM2 Actor allocations require initialized DynamicHeap");
    }
    void requireAssets() const {
        if(!assetsReady)throw std::logic_error("MSM2 asset backing requires initialized Small/Large AssetHeap");
    }
    msm2::settings::Heap& assetHeap(void* allocation) {
        const auto address=reinterpret_cast<uintptr_t>(allocation);
        return address>=assetBegin&&address<assetEnd?smallAssets:largeAssets;
    }
    void InitializePool(void* address,uint64_t bytes,const uint16_t* sizes,int64_t count,uint32_t exponent,const char* name,uint32_t flags) override {
        if(address!=&pool)throw std::logic_error("MSM2 Actor pool storage owner differs");
        poolInitialized=true;
        msm2::pool::Initialize(pool,bytes,sizes,count,exponent,name,flags,poolGranularity,*this);
    }
    void* PoolAllocate(void* address,uint64_t bytes) override {return msm2::pool::Allocate(*static_cast<msm2::pool::Header*>(address),bytes,*this);}
    bool PoolFree(void* address,void* allocation) override {return msm2::pool::Free(*static_cast<msm2::pool::Header*>(address),allocation,*this);}
    uint64_t PoolSize(void* address,void* allocation) override {return msm2::pool::Size(*static_cast<msm2::pool::Header*>(address),allocation);}
    void* CreatePrivateHeap(uint32_t flags,uint64_t initial,uint64_t maximum) override {return privateHeaps.create(flags,initial,maximum);}
    bool DestroyPrivateHeap(void* handle) override {return privateHeaps.destroy(handle);}
    void* AllocatePrivateHeap(void* handle,uint32_t flags,uint64_t bytes) override {return privateHeaps.allocate(handle,flags,bytes);}
    bool FreePrivateHeap(void* handle,uint32_t flags,void* allocation) override {return privateHeaps.free(handle,flags,allocation);}
    uint64_t PrivateHeapSize(void* handle,uint32_t flags,void* allocation) override {return privateHeaps.size(handle,flags,allocation);}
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
bool Msm2ActorHeaps::initializeAssets() {
    impl_->requireReady();
    if(impl_->assetsAttempted)throw std::logic_error("MSM2 AssetHeap startup already attempted");
    impl_->assetsAttempted=true;
    impl_->assetThreshold=0; //2af4356 clears the live native selection threshold, not the budget.
    struct Percentage {const char* name;uint32_t percent;} percentage{impl_->assetBudgetName.c_str(),0};
    auto& host=impl_->host;
    const auto* configuration=host.settings().allocator().b+0xc0; //Actual c142d20 AssetHeap template.
    void* allocator=reinterpret_cast<void*>(host.image().imageBase()+0x2af35a0);
    if(!msm2::settings::InitializeConfiguredHeap(impl_->smallAssets,impl_->smallAssetName.c_str(),
        configuration,nullptr,&impl_->dynamic,allocator,&percentage,impl_->largePageBytes,
        host.heap().heapState(),host.heap()))return false;
    percentage.percent=100;
    if(!msm2::settings::InitializeConfiguredHeap(impl_->largeAssets,impl_->largeAssetName.c_str(),
        configuration,nullptr,&impl_->dynamic,allocator,&percentage,impl_->largePageBytes,
        host.heap().heapState(),host.heap()))return false;
    //312c540/312d5b0 return the initialized heap's retained backing and byte count.
    impl_->assetBegin=Read<uint64_t>(impl_->smallAssets.b+0x70);
    impl_->assetEnd=impl_->assetBegin?impl_->assetBegin+Read<uint64_t>(impl_->smallAssets.b+0x78):0;
    impl_->assetsReady=true;return true;
}
void* Msm2ActorHeaps::allocate(uint64_t bytes,const char* purpose,uint32_t alignment) {
    impl_->requireReady();
    return msm2::settings::AllocateHeap(impl_->dynamic,bytes,purpose,
        uint64_t(int64_t(std::bit_cast<int32_t>(alignment))),impl_->host.heap().allocationState(),impl_->host.heap());
}
void Msm2ActorHeaps::release(void* allocation) {
    impl_->requireReady();msm2::settings::FreeHeap(impl_->dynamic,allocation,impl_->host.heap());
}
void* Msm2ActorHeaps::allocateAsset(uint64_t bytes,const char* purpose,uint64_t alignment) {
    if(!bytes)return nullptr; //2af3761 returns before reading the live heaps.
    impl_->requireAssets();
    auto& first=bytes<=impl_->assetThreshold?impl_->smallAssets:impl_->largeAssets;
    auto& second=&first==&impl_->largeAssets?impl_->smallAssets:impl_->largeAssets;
    auto state=impl_->host.heap().allocationState();
    void* allocation=msm2::settings::AllocateHeap(first,bytes,purpose,alignment,state,impl_->host.heap());
    if(!allocation)allocation=msm2::settings::AllocateHeap(second,bytes,purpose,alignment,state,impl_->host.heap());
    if(!allocation&&++impl_->assetFailures==1) {
        impl_->host.heap().Failure(impl_->smallAssets,0);
        impl_->host.heap().Failure(impl_->largeAssets,0);
    }
    return allocation;
}
void Msm2ActorHeaps::releaseAsset(void* allocation) {
    if(!allocation)return; //Canonical312c2f0's null path requires no heap provider.
    impl_->requireAssets();
    msm2::settings::FreeHeap(impl_->assetHeap(allocation),allocation,impl_->host.heap());
}
uint64_t Msm2ActorHeaps::assetAllocationSize(void* allocation) {
    if(!allocation)return 0;
    impl_->requireAssets();
    return msm2::settings::HeapAllocationSize(impl_->assetHeap(allocation),allocation,impl_->host.heap());
}
uintptr_t Msm2ActorHeaps::assetRangeBegin() const {impl_->requireAssets();return impl_->assetBegin;}
uintptr_t Msm2ActorHeaps::assetRangeEnd() const {impl_->requireAssets();return impl_->assetEnd;}
Msm2Permanent& Msm2ActorHeaps::permanent() {impl_->requireReady();return impl_->permanent;}
msm2::settings::Heap& Msm2ActorHeaps::dynamic() {impl_->requireReady();return impl_->dynamic;}
msm2::settings::Heap& Msm2ActorHeaps::smallAssets() {impl_->requireAssets();return impl_->smallAssets;}
msm2::settings::Heap& Msm2ActorHeaps::largeAssets() {impl_->requireAssets();return impl_->largeAssets;}
msm2::pool::Header& Msm2ActorHeaps::pool() {impl_->requireReady();return impl_->pool;}
} //namespace tse
