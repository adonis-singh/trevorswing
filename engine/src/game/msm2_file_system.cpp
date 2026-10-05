#include "msm2_file_system.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_scratch.h"
#include "msm2_platform.h"
#include "msm2_io_system.h"
#include "msm2_permanent.h"
#include "msm2_threads.h"
#include "msm2_memory.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/asset_frame.h"
#include "msm2/asset_load_request.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/ddl_source.h"
#include "msm2/file_system.h"
#include "msm2/installed_image.h"
#include "tse/platform_sync.h"
#include <array>
#include <functional>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

namespace tse {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 FileSystem requires "+what);}
// Native paths name the user's install; Windows separators address the same host files.
std::string HostPath(const char* path) {
    std::string host(path);
    for(char& c:host)if(c=='\\')c='/';
    return host;
}
}  // namespace

struct Msm2FileSystem::Impl final : msm2::fs::FileSystemServices,Msm2MemoryDiagnostics {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& actorHeaps;
    Msm2Threads& threads;
    std::string module;
    msm2::assets::DdlMetadata assetMetadata;
    // The FileSystem's statics in the module image.
    msm2::fs::FileSystemData& data;  //bb8ee98
    msm2::fs::FileSystemHeaps& heaps;  //9f0d860
    msm2::fs::StreamingData& streaming;  //bd0ef80
    msm2::fs::VersionLabels& labels;  //c149d60
    // c1b1790: the static main heap 3133fb0 allocates from, in the module's static storage. Its only writer is the
    // 312bc80 static constructor, which clears all 0x4e8 bytes of this .bss object, so its backend word stays zero.
    msm2::settings::Heap& mainHeap=*reinterpret_cast<msm2::settings::Heap*>(host.moduleData(0xc1b1790,sizeof(msm2::settings::Heap)));
    const uint64_t pageBytes,largePageBytes;
    // The FileSystem heaps' own OS backing: MSM2 never stops its IO threads, so this memory lives as long as they do.
    Msm2Memory backing;
    std::unique_ptr<msm2::fs::FileSystemInputs> inputs;
    PlatformSync& sync;
    // 2a42eb0's inputs: the request table bb8ef80 (.bss), the type hash per manager kind 5d28f20, the seven AssetIds of
    // 5d35168, and the asset loader the jobs go to.
    uint8_t* requests=host.moduleData(0xbb8ef80,msm2::fs::kRequestRows*0x18);
    const int32_t& threadAffinity;  //c149e20
    std::array<uint32_t,25> kindTypes;
    std::array<uint64_t,7> plainIds;
    Msm2AssetLoaderHost* loaderHost=nullptr;
    Msm2IoSystem io;  // after sync/heaps: its queue threads stop first
    bool attempted=false,heapInitialized=false;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation,Msm2Threads& threadOwner,const int32_t& affinity,std::string moduleDirectory)
        :host(settings),actorHeaps(allocation),threads(threadOwner),module(std::move(moduleDirectory)),assetMetadata(settings.image(),0x9ffca60),
         data(*reinterpret_cast<msm2::fs::FileSystemData*>(settings.moduleData(msm2::fs::kFileSystemDataRva,sizeof(msm2::fs::FileSystemData)))),
         heaps(*reinterpret_cast<msm2::fs::FileSystemHeaps*>(settings.moduleData(msm2::fs::kFileSystemHeapsRva,sizeof(msm2::fs::FileSystemHeaps)))),
         streaming(*reinterpret_cast<msm2::fs::StreamingData*>(settings.moduleData(msm2::fs::kStreamingRva,sizeof(msm2::fs::StreamingData)))),
         labels(*reinterpret_cast<msm2::fs::VersionLabels*>(settings.moduleData(msm2::fs::kLabelsRva,sizeof(msm2::fs::VersionLabels)))),
         pageBytes(Installed<uint64_t>(settings.image(),0x837c948)),
         largePageBytes(Installed<uint64_t>(settings.image(),0x837c938)),backing(pageBytes,largePageBytes,*this),
         sync(settings.sync()),threadAffinity(affinity),kindTypes(Installed<decltype(kindTypes)>(settings.image(),0x5d28f20)),
         plainIds(Installed<decltype(plainIds)>(settings.image(),0x5d35168)) {}
    [[noreturn]] void DivisionFault() override {Required("a nonzero native page size");}
    void AllocationFailure(void* callback,msm2::settings::LinearHeap&,const char* name,uint64_t bytes) override {
        Required("FileSystem heap space for "+std::string(name)+" ("+std::to_string(bytes)+" bytes, callback "+
                 std::to_string(reinterpret_cast<uintptr_t>(callback)-host.image().imageBase())+")");
    }
    void LogExhausted(const char* name) override {Required("FileSystem heap "+std::string(name)+" within its reservation");}
    void ReserveFailure(uint32_t bytes,const char* name,uint32_t error) override {
        Required("a "+std::to_string(bytes)+"-byte reservation for "+name+" (error "+std::to_string(error)+")");
    }
    void DecommitFailure(void*,uint32_t,uint32_t error) override {Required("decommit (error "+std::to_string(error)+")");}
    void ReleaseFailure(void*,uint32_t error) override {Required("release (error "+std::to_string(error)+")");}
    void ArenaDiagnostic(const char*,uint64_t,uint64_t) override {Required("no arena diagnostics in the FileSystem heaps");}
    ~Impl() {
        if(heapInitialized) {
            const msm2::settings::LinearHeapState pages{pageBytes,largePageBytes,nullptr};
            msm2::settings::DestroyLinearHeap(heap(),pages,backing);
        }
    }
    msm2::settings::LinearHeap& heap() {return *reinterpret_cast<msm2::settings::LinearHeap*>(heaps.b+0x60);}
    bool InitializeSection(void* section,uint32_t spin) override {return !sync.initialize(section,spin);}
    void InitializeCondition(void* condition) override {std::memset(condition,0,8);}  // CONDITION_VARIABLE_INIT
    const char* ModuleDirectory() override {return module.c_str();}
    int64_t OpenFile(const char* path) override {
        const int fd=::open(HostPath(path).c_str(),O_RDONLY|O_CLOEXEC);
        return fd<0?-1:int64_t(fd);
    }
    int64_t FileSize(int64_t file) override {
        struct stat status;
        if(::fstat(int(file),&status))Required("a stat-able open file");
        return int64_t(status.st_size);
    }
    void ReadFile(int64_t file,void* destination,uint32_t bytes) override {
        auto* out=static_cast<uint8_t*>(destination);
        while(bytes) {
            const ssize_t got=::read(int(file),out,bytes);
            if(got<=0)Required("a complete file read");
            out+=got;bytes-=uint32_t(got);
        }
    }
    void SeekFile(int64_t file,int64_t offset) override {
        if(::lseek(int(file),offset,SEEK_SET)!=offset)Required("a file seek");
    }
    void CloseFile(int64_t file) override {::close(int(file));}
    bool FileExists(const char* path) override {
        struct stat status;
        return !::stat(HostPath(path).c_str(),&status)&&!S_ISDIR(status.st_mode);
    }
    void InitializeHeap(msm2::settings::LinearHeap& target,uint64_t reserve,uint64_t initial,uint64_t commit,
                        uint64_t alignment,const char* name,uint8_t large) override {
        const msm2::settings::LinearHeapState pages{pageBytes,largePageBytes,nullptr};
        heapInitialized=msm2::settings::InitializeLinearHeap(target,reserve,initial,commit,alignment,name,nullptr,0,large,
                                                             pages,backing);
    }
    void* AllocateHeap(msm2::settings::LinearHeap& target,uint64_t bytes,uint64_t alignment,const char* name) override {
        const msm2::settings::LinearHeapState pages{pageBytes,largePageBytes,nullptr};
        return msm2::settings::AllocateLinearHeap(target,bytes,alignment,name,pages,backing);
    }
    void* AllocateMain(uint64_t,const char*) override {
        if(Read<uint64_t>(mainHeap.b))Required("an initialized main heap c1b1790 in 3133fb0");
        return nullptr;  // 3133fb0's first test: no backend, no allocation
    }
    uint64_t Budget(const char* name) override {return host.settings().budget(name);}
    void RingSize(uint32_t bytes) override {std::fprintf(stderr,"FS command ring buffer size: %d bytes\n",int32_t(bytes));}
    // The IO system: one owner per Game, its handle the address of this FileSystem's IO layer.
    void* CreateSystem() override {return &io;}
    void SetErrorCallback(uint64_t callback,uint8_t enable,void* context) override {
        // 2a45ca0 reports DirectStorage device/decompression failures; this layer throws on any failure instead.
        if(callback!=host.image().imageBase()+0x2a45ca0||enable!=1||context)Required("the 2a45ca0 error callback");
    }
    void* CreateQueue(void* system,const Queue& q) override {
        if(system!=&io)Required("the FileSystem's IO system");
        return io.createQueue(q.capacity,q.stagingBytes,q.name);
    }
    uint32_t OpenIoFile(void*,const char* path) override {return io.openFile(path);}
    uint64_t IoFileBytes(void*,uint32_t file) override {return io.fileBytes(file);}
    uint64_t ReadMemory(void* queue,void* destination,uint32_t file,uint32_t offset,uint32_t bytes,uint32_t* status,
                        uint8_t compressed) override {
        return io.readMemory(queue,destination,file,offset,bytes,status,compressed);
    }
    uint64_t ReadObject(void*,void*,uint32_t,const void*,uint32_t,uint32_t,uint32_t,uint32_t*) override {
        Required("IO-system object reads 32265b0/32265c0");
    }
    uint64_t Signal(void* queue,void* event,void* destination,uint64_t value) override {return io.signal(queue,event,destination,value);}
    void Submit(void* queue) override {io.submit(queue);}
    uint32_t WaitAny(void* const* events,uint32_t milliseconds) override {return io.waitAny(events,4,milliseconds);}
    void* AllocatePermanent(uint64_t bytes,uint32_t alignment,const char* name) override {
        return actorHeaps.permanent().Allocate(bytes,alignment,name);
    }
    void* AllocateObject(uint64_t bytes) override {return host.allocateObject(bytes);}
    void Lock(void* section) override {sync.lock(section);}
    void Unlock(void* section) override {sync.unlock(section);}
    void Wake(void* condition) override {sync.wake(condition);}
    void WakeAll(void* condition) override {sync.wakeAll(condition);}
    void Sleep(void* condition,void* section) override {sync.sleep(condition,section,0xffffffff);}
    int64_t Counter() override {return PerformanceCounter();}
    void LabelFailure() override {Required("the four StreamingFileSystem version label objects");}
    msm2::fs::FileSystemState state() {return {data,heaps,streaming,labels};}
    uint32_t CreateThread(uint32_t procedure,void* worker,uint32_t stack,const char* name) override {
        std::function<void()> body;
        if(procedure==0x2a429e0)body=[this,worker]{auto s=state();msm2::fs::AssetIoThread(worker,s,*this);};
        else if(procedure==0x2a43ef0)body=[this,worker]{auto s=state();msm2::fs::LooseIoThread(worker,s,*inputs,*this);};
        else if(procedure==0x2a44730)body=[this,worker]{auto s=state();msm2::fs::ResolveIoThread(worker,s,*this);};
        else Required("a FileSystem thread procedure");
        return uint32_t(threads.create(procedure,worker,stack,3,name,threadAffinity,std::move(body)));
    }
    void HandleAssetRequest(void* worker,uint8_t* message) override {
        if(!loaderHost)Required("the asset loader before the first asset request");
        auto s=state();
        const msm2::fs::AssetIoState assets{loaderHost->loader(),requests,loaderHost->languages(),kindTypes.data(),plainIds.data()};
        msm2::fs::HandleAssetRequest(worker,message,s,assets,*this);
    }
    uint32_t CurrentThreadId() override {return PlatformSync::threadId();}
    bool ArchiveOpen(void* worker,int32_t index) override {auto s=state();return msm2::fs::OpenArchive(worker,index,s,*this);}
    uint8_t LoadCallback(uint64_t callback,void* job,const void* header,void* context) override {
        return loaderHost->loadCallback(callback,job,header,context);
    }
    bool TryLock(void* section) override {return sync.tryLock(section);}
    bool DispatchReads(void*,uint8_t,const void*,uint32_t) override {Required("the DirectStorage read dispatch 2a44e30");}
    uint8_t LooseRead(void*,void*,uint32_t,uint64_t,uint32_t) override {Required("IO-system loose reads 3226650");}
    void ExitThread() override {threads.exit();}
    void* CreateEvent() override {return io.createEvent(false,false);}
};

Msm2FileSystem::Msm2FileSystem(Msm2SettingsHost& host,Msm2ActorHeaps& heaps,Msm2Threads& threads,const int32_t& threadAffinity,
                               std::string moduleDirectory)
    :impl_(std::make_unique<Impl>(host,heaps,threads,threadAffinity,std::move(moduleDirectory))) {}
Msm2FileSystem::~Msm2FileSystem()=default;
bool Msm2FileSystem::initialize() {
    Impl& i=*impl_;
    if(i.attempted)throw std::logic_error("MSM2 FileSystem startup already attempted");
    i.attempted=true;
    msm2::assets::InstalledImage& image=i.host.image();
    // 2d2c030: lea rdx,[rip+disp32] at 2d2c036 names the literal 3075160 hashes.
    const auto lea=image.bytes(0x2d2c036,7);
    if(lea[0]!=0x48||lea[1]!=0x8d||lea[2]!=0x15)Required("the installed 2d2c030 literal load");
    int32_t displacement;std::memcpy(&displacement,lea.data()+3,4);
    const auto literal=image.bytes(uint32_t(0x2d2c03d+int64_t(displacement)),64);
    if(!std::memchr(literal.data(),0,literal.size()))Required("a terminated dx_scrnrdr literal");
    uint64_t dx=0;
    msm2::assets::PathIdentity(&dx,reinterpret_cast<const char*>(literal.data()));
    i.inputs=std::make_unique<msm2::fs::FileSystemInputs>(msm2::fs::FileSystemInputs{i.assetMetadata.metadata(),
        i.host.settings().assetManager(),i.host.settings().engine(),dx,image.imageBase()});
    msm2::fs::FileSystemState state=i.state();
    return msm2::fs::InitializeFileSystem(state,*i.inputs,i);
}
bool Msm2FileSystem::openLanguageArchive(uint32_t language) {
    auto state=impl_->state();
    return msm2::fs::OpenLanguageArchive(worker(),language,state,*impl_);
}
void Msm2FileSystem::setLoadCallback(uint64_t callback,void* context) {
    std::memcpy(impl_->streaming.b+0x68,&callback,8);
    std::memcpy(impl_->streaming.b+0x70,&context,8);
}
namespace {
// 2a42210's boundaries: the caller's Scratch, the commit ring bb8ee98 under this FileSystem's sections.
struct RequestServices final : msm2::assets::AssetLoadRequestServices {
    msm2::fs::FileSystemServices& fs;
    Msm2ActorScratch& scratch;
    const uint64_t imageBase;
    RequestServices(msm2::fs::FileSystemServices& owner,Msm2ActorScratch& temporary,uint64_t base)
        :fs(owner),scratch(temporary),imageBase(base) {}
    void BeginScratch(msm2::scratch::Scope& s) override {scratch.BeginScratch(s);}
    void EndScratch(msm2::scratch::Scope& s) override {scratch.EndScratch(s);}
    void* AllocateTransient(uint64_t bytes,uint64_t alignment,uint64_t) override {return scratch.allocateTransient(bytes,alignment);}
    void* Reserve(void* buffer,uint32_t bytes,uint32_t,uint8_t wait) override {return msm2::ring::Reserve(buffer,bytes,nullptr,wait,fs);}
    void Copy(void* destination,const void* source,uint64_t bytes) override {std::memcpy(destination,source,bytes);}
    void QueryPerformanceCounter(int64_t& output) override {output=PerformanceCounter();}
    double PerformanceFrequency() override {return tse::PerformanceFrequency();}
    void Commit(void* buffer,uint32_t bytes) override {msm2::ring::Commit(buffer,bytes,fs);}
    void NotifyWorker(const void* vtable,void* worker) override {
        // ArchiveFileSystem vf19 2a44150 is a complete RET.
        if(reinterpret_cast<uintptr_t>(vtable)!=imageBase+0x5d34f20)Required("the ArchiveFileSystem vtable 5d34f20 for vf19");
        (void)worker;
    }
};
}  // namespace
uint8_t Msm2FileSystem::requestLoads(const void* request,Msm2ActorScratch& scratch,const msm2::assets::ArchiveLanguageState& languages) {
    Impl& i=*impl_;
    worker();
    RequestServices services(i,scratch,i.host.image().imageBase());
    const msm2::assets::AssetLoadRequestState state{i.heaps.b[0],languages,*reinterpret_cast<const uint64_t*>(i.data.b+0xc8),
        *reinterpret_cast<uint32_t*>(i.data.b+0xc4),i.data.b,reinterpret_cast<void* const*>(i.data.b+0xb8)};
    return msm2::assets::RequestAssetLoads(request,state,services);
}
void Msm2FileSystem::submitReads() {msm2::fs::SubmitReads(impl_->streaming,*impl_);}
msm2::actor::AssetPostState Msm2FileSystem::postState() {return {impl_->heaps.b[0],impl_->data.b};}
const int32_t& Msm2FileSystem::readsPending() const {return *reinterpret_cast<const int32_t*>(impl_->data.b+0xe0);}
const uint64_t& Msm2FileSystem::mainHeap() const {return *reinterpret_cast<const uint64_t*>(impl_->mainHeap.b);}
void* Msm2FileSystem::allocateMain(uint64_t bytes,const char* purpose) {return impl_->AllocateMain(bytes,purpose);}
void Msm2FileSystem::setAssetLoader(Msm2AssetLoaderHost& host) {impl_->loaderHost=&host;}
const void* const* Msm2FileSystem::versionLabels() const {return reinterpret_cast<const void* const*>(impl_->labels.b);}
const uint64_t& Msm2FileSystem::streamingIdentity() const {return *reinterpret_cast<const uint64_t*>(impl_->streaming.b);}
void* Msm2FileSystem::scratchProbe() {
    worker();  // bb8ef50 must exist; vf6 2a44500 is a complete `return 0`
    return nullptr;
}
void* Msm2FileSystem::worker() {
    if(!impl_->data.b[0xc0])throw std::logic_error("MSM2 FileSystem is not initialized");
    return Read<void*>(impl_->data.b,0xb8);
}
}  // namespace tse
