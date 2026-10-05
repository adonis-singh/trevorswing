#include "msm2_actor_scratch.h"
#include "msm2_actor_heaps.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2_memory.h"
#include "msm2/settings_source.h"
#include "msm2/installed_image.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T value;std::memcpy(&value,p,sizeof value);return value;}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
std::string InstalledName(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,128);
    const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
    if(!end)throw std::logic_error("MSM2 Scratch installed name is unterminated");
    return {reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data())};
}
[[noreturn]] void Required(const char* service) {
    throw std::logic_error(std::string("MSM2 Scratch requires ")+service);
}
template<class T> T Field(const void* metadata,const void* object,const char* name,uint8_t kind) {
    const int32_t index=msm2::settings::FieldIndex(metadata,msm2::settings::NameHash(name));
    if(index<0 || Read<const uint8_t*>(static_cast<const uint8_t*>(metadata)+0x68)[index]!=kind)
        Required("installed Scratch selector declaration");
    return Read<T>(msm2::settings::FieldAddress(metadata,uint32_t(index),const_cast<void*>(object)));
}
}
struct Msm2ActorScratch::Impl final : msm2::scratch::Env,msm2::scratch::SelectionServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    uint64_t pageBytes;
    msm2::scratch::Header& main;  //bd539a8, in the module image
    msm2::scratch::Header& persistent;  //bd539e0
    std::string debugName,mainName,persistentName,allocationName;
    std::vector<msm2::scratch::Scope> scopes;
    bool attempted=false,ready=false,debug=false;
    void* debugMain=nullptr;
    void* debugPersistent=nullptr;

    Impl(Msm2SettingsHost& runtime,Msm2ActorHeaps& allocation)
        :host(runtime),heaps(allocation),
         pageBytes(Installed<uint64_t>(host.image(),0x837c948)),
         main(*reinterpret_cast<msm2::scratch::Header*>(host.moduleData(0xbd539a8,sizeof(msm2::scratch::Header)))),
         persistent(*reinterpret_cast<msm2::scratch::Header*>(host.moduleData(0xbd539e0,sizeof(msm2::scratch::Header)))),
         debugName(InstalledName(host.image(),0x5d44988)),mainName(InstalledName(host.image(),0x5d44998)),
         persistentName(InstalledName(host.image(),0x5d449a8)),allocationName(InstalledName(host.image(),0x5d449c8)) {
        host.settings().engine();heaps.permanent();
    }
    ~Impl() {
        //31330d0 owns no backing release. Native debug pages belong to this
        //startup owner; normal backing remains in the borrowed InitAllocator.
        if(debugPersistent)host.memory().Release(debugPersistent,pageBytes,persistentName.c_str());
        if(debugMain)host.memory().Release(debugMain,pageBytes,mainName.c_str());
    }
    void requireReady() const {if(!ready)Required("successful normal startup before allocation");}
    bool IsMainThread() override {return host.isMainThread();}
    std::function<msm2::scratch::Header*()> workerScratch;
    msm2::scratch::Header* WorkerScratch() override {
        if(!workerScratch)Required("the job system's worker Scratch 2a6c730 (scheduler not started)");
        return workerScratch();
    }
    void* backing(uint64_t& bytes) {
        if(!debug)return heaps.permanent().Allocate(bytes,0x80,allocationName.c_str()); //2af4298..42bb.
        if(!pageBytes)DivisionFault();
        uint64_t pages=bytes/pageBytes;
        //Unsigned DIV followed by signed64 compare, signed32 extension and
        //native wrapping multiply, as2af41d7..4215/4253..428b.
        if(std::bit_cast<int64_t>(pages)<0x1000)pages=0x1000;
        pages=uint64_t(int64_t(std::bit_cast<int32_t>(uint32_t(pages))));
        void* memory=host.memory().Reserve(pageBytes,pages,0,debugName.c_str());
        if(memory)bytes=pages*pageBytes;
        return memory;
    }
    void* AllocateVirtual(void* address,uint64_t bytes,uint32_t type,uint32_t protection) override {
        return host.memory().AllocateVirtual(address,bytes,type,protection);
    }
    int32_t FreeVirtual(void* address,uint64_t bytes,uint32_t type) override {return host.memory().FreeVirtual(address,bytes,type);}
    uint32_t LastError() override {return host.memory().LastError();}
    void ReserveFailure(uint32_t bytes,const char* name,uint32_t error) override {host.memory().ReserveFailure(bytes,name,error);}
    void DecommitFailure(void* address,uint32_t bytes,uint32_t error) override {host.memory().DecommitFailure(address,bytes,error);}
    void ReleaseFailure(void* address,uint32_t error) override {host.memory().ReleaseFailure(address,error);}
    [[noreturn]] void DivisionFault() override {host.memory().DivisionFault();}
};
Msm2ActorScratch::Msm2ActorScratch(Msm2SettingsHost& host,Msm2ActorHeaps& heaps)
    :impl_(std::make_unique<Impl>(host,heaps)) {}
Msm2ActorScratch::~Msm2ActorScratch()=default;
bool Msm2ActorScratch::initialize() {
    if(impl_->attempted)Required("a single normal Scratch startup attempt");
    impl_->attempted=true;
    msm2::assets::SettingsSource source(impl_->host.image());
    const auto& settings=impl_->host.settings();
    uint64_t mainBytes=source.engineScratchBytes(settings.engine(),false);
    uint64_t persistentBytes=source.engineScratchBytes(settings.engine(),true);
    impl_->debug=Field<uint8_t>(source.engineAllocatorSelectorMetadata(),&settings.allocator(),"DebugScratch",15)!=0;
    void* main=impl_->backing(mainBytes);
    if(!main)return false;
    if(impl_->debug)impl_->debugMain=main;
    const uint32_t flags=impl_->debug?0xe:0xc; //Actual branch2af4232/42d9.
    msm2::scratch::Initialize(impl_->main,main,uint32_t(mainBytes),8,flags,impl_->mainName.c_str(),nullptr,0);
    void* persistent=impl_->backing(persistentBytes);
    if(!persistent)return false;
    if(impl_->debug)impl_->debugPersistent=persistent;
    msm2::scratch::Initialize(impl_->persistent,persistent,uint32_t(persistentBytes),8,flags,impl_->persistentName.c_str(),nullptr,0);
    impl_->ready=true;return true;
}
void Msm2ActorScratch::BeginScratch() {
    impl_->requireReady();
    impl_->scopes.emplace_back();
    BeginScratch(impl_->scopes.back());
}
void Msm2ActorScratch::EndScratch() {
    impl_->requireReady();
    if(impl_->scopes.empty())Required("matching caller-owned Scratch scope");
    EndScratch(impl_->scopes.back());
    impl_->scopes.pop_back();
}
void Msm2ActorScratch::BeginScratch(msm2::scratch::Scope& scope) {
    impl_->requireReady();
    msm2::scratch::BeginScope(scope,impl_->main,*impl_);
}
void Msm2ActorScratch::EndScratch(msm2::scratch::Scope& scope) {
    impl_->requireReady();
    msm2::scratch::EndScope(scope,impl_->pageBytes);
}
void* Msm2ActorScratch::AllocateScratch(uint64_t bytes,uint32_t alignment,uint32_t flags) {
    impl_->requireReady();
    return msm2::scratch::AllocateCurrent(bytes,alignment,flags,impl_->main,*impl_,impl_->pageBytes,*impl_);
}
const msm2::scratch::Header& Msm2ActorScratch::header() const {impl_->requireReady();return impl_->main;}
msm2::scratch::Header& Msm2ActorScratch::header() {impl_->requireReady();return impl_->main;}
msm2::scratch::Header& Msm2ActorScratch::threadScratch() {
    impl_->requireReady();
    if(!impl_->IsMainThread())impl_->WorkerScratch();
    return impl_->main;
}
void* Msm2ActorScratch::allocateTransient(uint64_t bytes,uint64_t alignment) {
    return allocateFrom(threadScratch(),bytes?bytes:1,alignment);
}
void* Msm2ActorScratch::allocateFrom(msm2::scratch::Header& header,uint64_t bytes,uint64_t alignment) {
    impl_->requireReady();
    return msm2::scratch::Allocate(header,bytes,alignment,impl_->pageBytes,*impl_);
}
const msm2::scratch::Header& Msm2ActorScratch::persistentHeader() const {impl_->requireReady();return impl_->persistent;}
} //namespace tse
namespace tse {
void Msm2ActorScratch::setWorkerScratch(std::function<msm2::scratch::Header*()> answer) {impl_->workerScratch=std::move(answer);}
}  // namespace tse
