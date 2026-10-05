#include "msm2_file_system.h"
#include "msm2_actor_heaps.h"
#include "msm2_io_system.h"
#include "msm2_permanent.h"
#include "msm2_memory.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/asset_queue_identity.h"
#include "msm2/ddl_source.h"
#include "msm2/file_system.h"
#include "msm2/installed_image.h"
#include "tse/platform_sync.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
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

struct Msm2FileSystem::Impl final : msm2::fs::FileSystemServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& actorHeaps;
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
    PlatformSync sync;
    Msm2IoSystem io;  // after sync/heaps: its queue threads stop first
    bool attempted=false,heapInitialized=false;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation,std::string moduleDirectory)
        :host(settings),actorHeaps(allocation),module(std::move(moduleDirectory)),assetMetadata(settings.image(),0x9ffca60),
         data(Installed<msm2::fs::FileSystemData>(settings.image(),msm2::fs::kFileSystemDataRva)),
         heaps(Installed<msm2::fs::FileSystemHeaps>(settings.image(),msm2::fs::kFileSystemHeapsRva)),
         streaming(Installed<msm2::fs::StreamingData>(settings.image(),msm2::fs::kStreamingRva)),
         labels(Installed<msm2::fs::VersionLabels>(settings.image(),msm2::fs::kLabelsRva)),
         pageBytes(Installed<uint64_t>(settings.image(),0x837c948)),
         largePageBytes(Installed<uint64_t>(settings.image(),0x837c938)) {}
    ~Impl() {
        if(heapInitialized) {
            const msm2::settings::LinearHeapState pages{pageBytes,largePageBytes,nullptr};
            msm2::settings::DestroyLinearHeap(heap(),pages,host.memory());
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
                                                             pages,host.memory());
    }
    void* AllocateHeap(msm2::settings::LinearHeap& target,uint64_t bytes,uint64_t alignment,const char* name) override {
        const msm2::settings::LinearHeapState pages{pageBytes,largePageBytes,nullptr};
        return msm2::settings::AllocateLinearHeap(target,bytes,alignment,name,pages,host.memory());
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
    void LabelFailure() override {Required("the four StreamingFileSystem version label objects");}
    uint32_t CreateThread(uint32_t procedure,void*,uint32_t,const char* name) override {
        char rva[16];std::snprintf(rva,sizeof rva,"%x",procedure);
        Required("FileSystem thread \""+std::string(name)+"\" procedure "+rva+
                 " (3083de0 thread records, affinity c149e20 from 2a6ded0)");
    }
    void* CreateEvent() override {return io.createEvent(false,false);}
};

Msm2FileSystem::Msm2FileSystem(Msm2SettingsHost& host,Msm2ActorHeaps& heaps,std::string moduleDirectory)
    :impl_(std::make_unique<Impl>(host,heaps,std::move(moduleDirectory))) {}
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
    const msm2::fs::FileSystemInputs inputs{i.assetMetadata.metadata(),i.host.settings().assetManager(),
        i.host.settings().engine(),dx,image.imageBase()};
    msm2::fs::FileSystemState state{i.data,i.heaps,i.streaming,i.labels};
    return msm2::fs::InitializeFileSystem(state,inputs,i);
}
void* Msm2FileSystem::worker() {
    if(!impl_->data.b[0xc0])throw std::logic_error("MSM2 FileSystem is not initialized");
    return Read<void*>(impl_->data.b,0xb8);
}
}  // namespace tse
