#include "msm2_file_system.h"
#include "msm2_actor_heaps.h"
#include "msm2_io_system.h"
#include "msm2_permanent.h"
#include "msm2_threads.h"
#include "msm2_memory.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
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
    msm2::fs::FileSystemData data;
    msm2::fs::FileSystemHeaps heaps;
    msm2::fs::StreamingData streaming;
    msm2::fs::VersionLabels labels;
    // c1b1790: the static main heap 3133fb0 allocates from. Its only writer is the 312bc80 static constructor,
    // which clears all 0x4e8 bytes, so its backend word stays zero in the shipped executable.
    msm2::settings::Heap mainHeap{};
    const uint64_t pageBytes,largePageBytes;
    // The FileSystem heaps' own OS backing: MSM2 never stops its IO threads, so this memory lives as long as they do.
    Msm2Memory backing;
    std::unique_ptr<msm2::fs::FileSystemInputs> inputs;
    PlatformSync sync;
    Msm2IoSystem io;  // after sync/heaps: its queue threads stop first
    bool attempted=false,heapInitialized=false;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation,Msm2Threads& threadOwner,std::string moduleDirectory)
        :host(settings),actorHeaps(allocation),threads(threadOwner),module(std::move(moduleDirectory)),assetMetadata(settings.image(),0x9ffca60),
         data(Installed<msm2::fs::FileSystemData>(settings.image(),msm2::fs::kFileSystemDataRva)),
         heaps(Installed<msm2::fs::FileSystemHeaps>(settings.image(),msm2::fs::kFileSystemHeapsRva)),
         streaming(Installed<msm2::fs::StreamingData>(settings.image(),msm2::fs::kStreamingRva)),
         labels(Installed<msm2::fs::VersionLabels>(settings.image(),msm2::fs::kLabelsRva)),
         pageBytes(Installed<uint64_t>(settings.image(),0x837c948)),
         largePageBytes(Installed<uint64_t>(settings.image(),0x837c938)),backing(pageBytes,largePageBytes,*this) {}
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
    int64_t Counter() override {
        // Wine's QueryPerformanceCounter: CLOCK_MONOTONIC_RAW in 100 ns units (frequency 10 MHz).
        timespec now;
        clock_gettime(CLOCK_MONOTONIC_RAW,&now);
        return int64_t(now.tv_sec)*10000000+now.tv_nsec/100;
    }
    void LabelFailure() override {Required("the four StreamingFileSystem version label objects");}
    msm2::fs::FileSystemState state() {return {data,heaps,streaming,labels};}
    uint32_t CreateThread(uint32_t procedure,void* worker,uint32_t stack,const char* name) override {
        std::function<void()> body;
        if(procedure==0x2a429e0)body=[this,worker]{auto s=state();msm2::fs::AssetIoThread(worker,s,*this);};
        else if(procedure==0x2a43ef0)body=[this,worker]{auto s=state();msm2::fs::LooseIoThread(worker,s,*inputs,*this);};
        else if(procedure==0x2a44730)body=[this,worker]{auto s=state();msm2::fs::ResolveIoThread(worker,s,*this);};
        else Required("a FileSystem thread procedure");
        // c149e20: 2a6ded0 stores it only for a command-line topology mode; the user's launch passes none,
        // so the installed value stands.
        const int32_t affinity=Installed<int32_t>(host.image(),0xc149e20);
        return uint32_t(threads.create(procedure,worker,stack,3,name,affinity,std::move(body)));
    }
    void HandleAssetRequest(void*,uint8_t*) override {Required("the asset request handler 2a42eb0");}
    bool DispatchReads(void*,uint8_t,const void*,uint32_t) override {Required("the DirectStorage read dispatch 2a44e30");}
    uint8_t LooseRead(void*,void*,uint32_t,uint64_t,uint32_t) override {Required("IO-system loose reads 3226650");}
    void ExitThread() override {threads.exit();}
    void* CreateEvent() override {return io.createEvent(false,false);}
};

Msm2FileSystem::Msm2FileSystem(Msm2SettingsHost& host,Msm2ActorHeaps& heaps,Msm2Threads& threads,std::string moduleDirectory)
    :impl_(std::make_unique<Impl>(host,heaps,threads,std::move(moduleDirectory))) {}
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
