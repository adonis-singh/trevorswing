#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "tse/platform_sync.h"
#include <cstring>
#include <filesystem>
#include <locale>
#include <stdexcept>
#include <system_error>

namespace tse {
namespace {
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));T value;std::memcpy(&value,bytes.data(),sizeof value);return value;
}
[[noreturn]] void Required(const char* service) {
    throw std::logic_error(std::string("MSM2 settings host requires ")+service);
}
[[noreturn]] void MemoryFailure(const char* service,uint64_t bytes,uint32_t error) {
    throw std::runtime_error(std::string("MSM2 settings ")+service+" bytes="+std::to_string(bytes)+" error="+std::to_string(error));
}
}
struct Msm2SettingsHost::Impl final : Msm2SettingsServices,Msm2HeapServices,Msm2MemoryDiagnostics {
    msm2::assets::InstalledImage installed;
    uint64_t pageBytes,largePageBytes;
    PlatformSync sync;
    Msm2Memory backing;
    Msm2Heap dispatch;
    const uint8_t* entries;
    const uint64_t* ids;
    int32_t contextCount;
    void* fallback;
    std::string module;
    std::unique_ptr<Msm2Settings> owner; // Released before every borrowed service/state above.

    explicit Impl(const std::string& gameDir)
        :installed(gameDir),pageBytes(Installed<uint64_t>(installed,0x837c948)),
         largePageBytes(Installed<uint64_t>(installed,0x837c938)),backing(pageBytes,largePageBytes,*this),
         dispatch(installed,backing,*this),
         entries(Installed<const uint8_t*>(installed,0xc14df68)),ids(Installed<const uint64_t*>(installed,0xc14df70)),
         contextCount(Installed<int32_t>(installed,0xc14df7c)),fallback(Installed<void*>(installed,0xc14df80)),
         module((std::filesystem::path(gameDir)/"Spider-Man2.exe").string()) {
        // Actual cold PE state is valid. Non-cold native VAs need their live producer;
        // they cannot be replaced by a selected default context or captured table.
        if(entries || ids || contextCount || fallback)Required("live initialized DDL context producer");
        owner=std::make_unique<Msm2Settings>(installed,dispatch,*this);
        dispatch.setBudgetProvider([this](const char* name) {return owner->budget(name);});
    }
    uint32_t ModuleFilename(std::span<char,256> out) override {
        if(module.size()>=out.size())Required("installed module filename fitting the native buffer");
        std::memcpy(out.data(),module.c_str(),module.size()+1);return uint32_t(module.size());
    }
    int32_t LowerCase(int32_t byte) override {
        // Bootstrap folds the installed module path in UCRT's initial C locale.
        if(byte<0 || byte>127)Required("checked non-ASCII installed module lowercase");
        return static_cast<unsigned char>(std::use_facet<std::ctype<char>>(std::locale::classic()).tolower(char(byte)));
    }
    msm2::settings::ContextState Contexts() override {return {entries,ids,contextCount,fallback};}
    void* AllocateAlias(void*,uint64_t,uint32_t,uint32_t) override {Required("native alias allocation3131670");}
    void CopyStruct(void*,void*,const void*) override {Required("native borrowed DDL copy callback");}
    void DestroyHeap(msm2::settings::Heap& heap) override {dispatch.destroy(heap);}
    void CriticalSection(void* section,uint32_t spin,const char*,bool) override {
        if(auto error=sync.initialize(section,spin))throw std::system_error(error,"MSM2 settings critical section");
    }
    void DeleteCriticalSection(void* section) override {sync.destroy(section);}
    uint32_t ThreadId() override {return PlatformSync::threadId();}
    void Lock(void* section) override {sync.lock(section);}
    void Unlock(void* section) override {sync.unlock(section);}
    void* AllocateBookkeeping(void*,uint64_t,uint32_t,const char*) override {Required("native bookkeeping allocator");}
    void InitializePool(void*,uint64_t,const uint16_t*,int64_t,uint32_t,const char*,uint32_t) override {Required("native pool initializer31323b0");}
    void* PoolAllocate(void*,uint64_t) override {Required("native pool allocation3132850");}
    bool PoolFree(void*,void*) override {Required("native pool release31329a0");}
    uint64_t PoolSize(void*,void*) override {Required("native pool size31322f0");}
    uint32_t Random() override {Required("native random307ec20");}
    void Pattern(void*,uint64_t) override {Required("native heap pattern3133850");}
    void Failure(msm2::settings::Heap& heap,uint32_t flags) override {
        uint64_t bytes;std::memcpy(&bytes,heap.b+0xb8,sizeof bytes);
        MemoryFailure("heap allocation failure312c060",bytes,flags);
    }
    [[noreturn]] void DivisionFault() override {Required("valid native heap/page division");}
    void AllocationFailure(void*,msm2::settings::LinearHeap&,const char*,uint64_t bytes) override {MemoryFailure("linear allocation failure",bytes,0);}
    void LogExhausted(const char*) override {Required("native heap log diagnostic");}
    void ReserveFailure(uint32_t bytes,const char*,uint32_t error) override {MemoryFailure("reserve failure",bytes,error);}
    void DecommitFailure(void*,uint32_t bytes,uint32_t error) override {MemoryFailure("decommit failure",bytes,error);}
    void ReleaseFailure(void*,uint32_t error) override {MemoryFailure("release failure",0,error);}
    void ArenaDiagnostic(const char* format,uint64_t first,uint64_t second) override {
        throw std::runtime_error(std::string("MSM2 settings arena diagnostic: ")+format+" "+std::to_string(first)+" "+std::to_string(second));
    }
};
Msm2SettingsHost::Msm2SettingsHost(const std::string& gameDir):impl_(std::make_unique<Impl>(gameDir)) {}
Msm2SettingsHost::~Msm2SettingsHost()=default;
bool Msm2SettingsHost::initializeSettings() {return impl_->owner->initialize();}
msm2::assets::InstalledImage& Msm2SettingsHost::image() {return impl_->installed;}
Msm2Memory& Msm2SettingsHost::memory() {return impl_->backing;}
Msm2Heap& Msm2SettingsHost::heap() {return impl_->dispatch;}
Msm2Settings& Msm2SettingsHost::settings() {return *impl_->owner;}
} // namespace tse
