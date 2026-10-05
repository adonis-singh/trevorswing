#include "msm2_settings_host.h"
#include "msm2_settings.h"
#include "msm2_heap.h"
#include "msm2/scratch.h"
#include "msm2/object_allocation.h"
#include "tse/platform_sync.h"
#include <array>
#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <locale>
#include <stdexcept>
#include <system_error>
#include <sys/mman.h>
#include <vector>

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
struct ModuleThreads {
    uint32_t& nextIndex;  //a018c94
    uint32_t& mainIndex;  //a018c98
    uint32_t initialCurrent,initialRecord;
    uint8_t initialSuppression;
    ModuleThreads(msm2::assets::InstalledImage& image,uint8_t* module)
        :nextIndex(*reinterpret_cast<uint32_t*>(module+0xa018c94)),mainIndex(*reinterpret_cast<uint32_t*>(module+0xa018c98)) {
        //The PE loader copies the installed TLS template for every real thread.
        //Native+b0 is the thread index, +b4 its thread record slot (3083860), +b8 object-accounting suppression.
        const auto bounds=Installed<std::array<uint64_t,2>>(image,0x8ce1380);
        if(bounds[1]<bounds[0] || bounds[1]-bounds[0]<0xb9)Required("installed module TLS object/thread extent");
        initialCurrent=Installed<uint32_t>(image,image.rva(bounds[0])+0xb0);
        initialSuppression=Installed<uint8_t>(image,image.rva(bounds[0])+0xb8);
        initialRecord=Installed<uint32_t>(image,image.rva(bounds[0])+0xb4);
    }
};
// The module's address range: SizeOfImage bytes, 64 KiB aligned like the Windows loader's ASLR bases. Not executable;
// it holds the image's bytes as loaded (code and constants are identities and data, never run).
struct MappedImage {
    uint8_t* base;
    uint64_t bytes,mapped;
    explicit MappedImage(uint32_t size):bytes(size),mapped(uint64_t(size)+0x10000) {
        void* m=mmap(nullptr,mapped,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
        if(m==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 module image mapping");
        const uintptr_t start=uintptr_t(m),aligned=(start+0xffff)&~uintptr_t(0xffff);
        if(aligned>start)munmap(m,aligned-start);
        const uintptr_t end=start+mapped,used=aligned+((bytes+0xfff)&~uint64_t(0xfff));
        if(end>used)munmap(reinterpret_cast<void*>(used),end-used);
        base=reinterpret_cast<uint8_t*>(aligned);mapped=used-aligned;
    }
    ~MappedImage() {munmap(base,mapped);}
    MappedImage(const MappedImage&)=delete;
    MappedImage& operator=(const MappedImage&)=delete;
};
struct ModuleThreadSlot {std::weak_ptr<ModuleThreads> module;uint32_t index;uint8_t suppression;uint32_t record;};
ModuleThreadSlot& CurrentThread(const std::shared_ptr<ModuleThreads>& module) {
    //Real C++ TLS dies with its host thread. Weak module ownership prevents a
    //later SettingsHost at a reused address from inheriting an old thread slot.
    thread_local std::vector<std::unique_ptr<ModuleThreadSlot>> slots;
    for(auto i=slots.begin();i!=slots.end();) {
        const auto owner=(*i)->module.lock();
        if(!owner)i=slots.erase(i);
        else if(owner==module)return **i;
        else ++i;
    }
    slots.push_back(std::make_unique<ModuleThreadSlot>(ModuleThreadSlot{module,module->initialCurrent,module->initialSuppression,module->initialRecord}));
    return *slots.back();
}
}
struct Msm2SettingsHost::Impl final : Msm2SettingsServices,Msm2HeapServices,Msm2MemoryDiagnostics,
                                    msm2::settings::ObjectAllocationServices,msm2::settings::ObjectStatisticsStartup {
    MappedImage mapped;
    msm2::assets::InstalledImage installed;
    const bool loaded;  // the image is laid out in `mapped` before anything below binds its statics
    uint64_t pageBytes,largePageBytes;
    PlatformSync sync;
    Msm2Memory backing;
    Msm2Heap dispatch;
    const uint8_t* entries;
    const uint64_t* ids;
    int32_t contextCount;
    void* fallback;
    std::string module;
    std::shared_ptr<ModuleThreads> threads;
    msm2::settings::ObjectStatistics& objectStats;  //c1b0e40
    std::array<std::string,7> objectNames;
    std::unique_ptr<Msm2Settings> owner; // Released before every borrowed service/state above.

    explicit Impl(const std::string& gameDir)
        :mapped(msm2::assets::InstalledImage(gameDir).imageBytes()),installed(gameDir,uint64_t(uintptr_t(mapped.base))),
         loaded((installed.load(mapped.base),true)),pageBytes(Installed<uint64_t>(installed,0x837c948)),
         largePageBytes(Installed<uint64_t>(installed,0x837c938)),backing(pageBytes,largePageBytes,*this),
         dispatch(installed,*reinterpret_cast<uint32_t*>(mapped.base+0xa019448),mapped.base[0xc1b1290],backing,*this),
         entries(Installed<const uint8_t*>(installed,0xc14df68)),ids(Installed<const uint64_t*>(installed,0xc14df70)),
         contextCount(Installed<int32_t>(installed,0xc14df7c)),fallback(Installed<void*>(installed,0xc14df80)),
         module((std::filesystem::path(gameDir)/"Spider-Man2.exe").string()),
         threads(std::make_shared<ModuleThreads>(installed,mapped.base)),
         objectStats(*reinterpret_cast<msm2::settings::ObjectStatistics*>(mapped.base+0xc1b0e40)) {
        // Actual cold PE state is valid. Non-cold native VAs need their live producer;
        // they cannot be replaced by a selected default context or captured table.
        if(entries || ids || contextCount || fallback)Required("live initialized DDL context producer");
        owner=std::make_unique<Msm2Settings>(installed,dispatch,*this);
        constexpr std::array<uint32_t,7> strings{0x837b140,0x837b160,0x837b178,0x837b148,0x837b158,0x52f5450,0x5d39d48};
        for(size_t i=0;i<strings.size();++i) {
            const auto bytes=installed.bytes(strings[i],256);
            const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
            if(!end)Required("installed allocation statistic name extent");
            objectNames[i].assign(reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data()));
        }
        exeName=objectNames[3].c_str();threadsName=objectNames[4].c_str();
        initAllocatorName=objectNames[5].c_str();threadScratchName=objectNames[6].c_str();
        //2af63c0 ->30f7d90 requires parser-complete c1b10a4, then2a6bcd0 ->30f7670.
        //Both native startup callbacks used here (2a6bcc0,3073ab0) are return-only.
        for(uint32_t rva:{0x2a6bcc0u,0x3073ab0u}) {
            const auto body=installed.bytes(rva,3);
            if(body[0]!=0xc2 || body[1] || body[2])Required("installed native statistics return-only callback");
        }
        dispatch.setBudgetProvider([this](const char* name) {return owner->budget(name);});
    }
    msm2::settings::ObjectAllocationState ObjectState() {
        return {owner->memoryState().b,objectStats,objectNames[0].c_str(),objectNames[1].c_str(),objectNames[2].c_str()};
    }
    void* Malloc(uint64_t bytes) override {return std::malloc(size_t(bytes));}
    void Free(void* allocation) override {std::free(allocation);}
    uint8_t TrackingSuppressed() override {return CurrentThread(threads).suppression;}
    void BudgetExceeded(void* callback,uint32_t,const char*,uint64_t,uint64_t) override {
        if(reinterpret_cast<uintptr_t>(callback)!=installed.imageBase()+0x2a6bcc0)
            Required("live memory budget callback");
        //Installed2a6bcc0 RET0: no diagnostic/state write, not a selected fallback.
    }
    void NegativeBalance(const char*,const char*) override {Required("native negative allocation diagnostic307e3b0");}
    const void* ModuleImage() override {return mapped.base;}  // GetModuleHandleA(NULL): the loaded image's headers
    void TrackingStart() override {} //Installed3073ab0 RET0, checked before startup.
    void StartupCallback(void*) override {Required("live native statistics startup callback");}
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
    uint8_t* ModuleData(uint32_t rva,uint32_t bytes) override {
        if(uint64_t(rva)+bytes>mapped.bytes)throw std::logic_error("MSM2 module data outside the image: "+std::to_string(rva));
        return mapped.base+rva;
    }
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
bool Msm2SettingsHost::initializeSettings() {
    if(!impl_->owner->initialize())return false;
    msm2::settings::InitializeObjectStatistics(reinterpret_cast<void*>(impl_->installed.imageBase()+0x2a6bcc0),impl_->ObjectState(),*impl_);
    return true;
}
uint32_t Msm2SettingsHost::registerMainThread() {
    auto& module=*impl_->threads;
    msm2::scratch::MainThreadState state{module.nextIndex,module.mainIndex,CurrentThread(impl_->threads).index};
    return msm2::scratch::RegisterMainThread(state);
}
bool Msm2SettingsHost::isMainThread() {
    auto& module=*impl_->threads;
    const msm2::scratch::MainThreadState state{module.nextIndex,module.mainIndex,CurrentThread(impl_->threads).index};
    return msm2::scratch::IsMainThread(state);
}
void* Msm2SettingsHost::allocateObject(uint64_t bytes) {return msm2::settings::AllocateTrackedObject(bytes,impl_->ObjectState(),*impl_);}
void Msm2SettingsHost::releaseObject(void* allocation) {msm2::settings::FreeTrackedObject(allocation,impl_->ObjectState(),*impl_);}
uint8_t Msm2SettingsHost::trackingSuppressed() {return impl_->TrackingSuppressed();}
void Msm2SettingsHost::setThreadRecord(uint32_t slot) {CurrentThread(impl_->threads).record=slot;}
uint32_t Msm2SettingsHost::threadRecord() {return CurrentThread(impl_->threads).record;}
void Msm2SettingsHost::recordThreadStack(uint64_t bytes) {
    //30f75f0: thread count c1b1070 (statistics+0x230), then "Threads" when SystemMemory c1c4881 is set.
    auto* count=impl_->objectStats.b+0x230;
    uint32_t value;std::memcpy(&value,count,4);++value;std::memcpy(count,&value,4);
    if(impl_->owner->memoryState().b[0x29])
        msm2::settings::RecordObjectAllocation(impl_->threadsName,bytes,impl_->ObjectState(),static_cast<msm2::settings::ObjectAllocationServices&>(*impl_));
}
void Msm2SettingsHost::recordObjectAllocation(const char* name,uint64_t bytes) {
    msm2::settings::RecordObjectAllocation(name,bytes,impl_->ObjectState(),static_cast<msm2::settings::ObjectAllocationServices&>(*impl_));
}
const msm2::settings::ObjectStatistics& Msm2SettingsHost::objectStatistics() const {return impl_->objectStats;}
msm2::assets::InstalledImage& Msm2SettingsHost::image() {return impl_->installed;}
Msm2Memory& Msm2SettingsHost::memory() {return impl_->backing;}
PlatformSync& Msm2SettingsHost::sync() {return impl_->sync;}
uint8_t* Msm2SettingsHost::moduleData(uint32_t rva,uint32_t bytes) {
    if(uint64_t(rva)+bytes>impl_->mapped.bytes)
        throw std::logic_error("MSM2 module data outside the image: "+std::to_string(rva));
    return impl_->mapped.base+rva;
}
Msm2Heap& Msm2SettingsHost::heap() {return impl_->dispatch;}
Msm2Settings& Msm2SettingsHost::settings() {return *impl_->owner;}
} // namespace tse
