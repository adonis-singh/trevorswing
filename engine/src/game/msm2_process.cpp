#include "msm2_process.h"
#include "msm2_host_cpu.h"
#include "tse/platform_sync.h"
#include <atomic>
#include <cerrno>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <sys/mman.h>
#include <system_error>
#include <unistd.h>
#include <vector>

namespace tse {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::logic_error("MSM2 process: "+what);}
constexpr uint64_t kTebBytes=0x2000;
constexpr uint64_t kArenaBase=0x6e0000000000ull,kArenaBytes=0x400000000ull;
// The calling thread's attachments, by process serial (several processes can exist in one host process: tests).
thread_local std::vector<std::pair<uint64_t,Msm2Process::Thread*>> attachments;
std::atomic<uint64_t> serials{0};
}  // namespace

void ThreadAttachTls(uint8_t* tls,const uint8_t* image) {
    // 5067b14: reason 2 only; TLS+164 guards __dyn_tls_init over the initializer table 52f3270..52f3270 (empty:
    // checked when the process starts)
    (void)image;
    if(tls[0x164]==1)return;
    tls[0x164]=1;
}

struct Msm2Process::Impl {
    const uint64_t serial=++serials;
    std::mutex mutex;
    uint64_t arenaNext=kArenaBase;
    uint32_t nextThreadId=0x100;
    bool first=true;
    std::vector<std::unique_ptr<Thread>> threads;
};

Msm2Process::Msm2Process(const std::string& gameDir,Options options)
    :options_(options),image_(gameDir,options.imageBase),
     impl_(std::make_unique<Impl>()) {
    if(options_.deterministic) {
        void* a=mmap(reinterpret_cast<void*>(kArenaBase),kArenaBytes,PROT_READ|PROT_WRITE,
                     MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0);
        if(a!=reinterpret_cast<void*>(kArenaBase))Stop("the deterministic arena's address range is taken");
    }
    const uint8_t* m=image_.base();
    const uint64_t base=uint64_t(uintptr_t(m));
    const uint8_t* opt=m+Read<uint32_t>(m+0x3c)+24;
    stackReserve_=Read<uint64_t>(opt+72);
    const uint32_t tlsDir=Read<uint32_t>(opt+112+9*8);
    tlsStart_=uint32_t(Read<uint64_t>(m+tlsDir)-base);tlsEnd_=uint32_t(Read<uint64_t>(m+tlsDir+8)-base);
    tlsIndex_=uint32_t(Read<uint64_t>(m+tlsDir+16)-base);
    tlsZeroFill_=Read<uint32_t>(m+tlsDir+32);
    // The TLS callback's initializer table must be empty for ThreadAttachTls to be the whole callback.
    if(Read<uint32_t>(m+0x5067b4b)+0x5067b4f!=Read<uint32_t>(m+0x5067b52)+0x5067b56)
        Stop("a non-empty dynamic TLS initializer table behind the TLS callback 5067b14");
    // _tls_index: the loader's index for the module's TLS (the only TLS module: 0).
    Write<uint32_t>(image_.base()+tlsIndex_,0);
    // PEB: the fields the module reads (Proton's Windows 10, 10.0.19045).
    peb_=allocate(0x1000,0x1000);
    Write<uint64_t>(peb_+0x10,base);                                       // ImageBaseAddress
    Write<uint32_t>(peb_+0x118,10);Write<uint32_t>(peb_+0x11c,0);Write<uint16_t>(peb_+0x120,19045);Write<uint32_t>(peb_+0x128,2);
    // ProcessHeap (Wine's headers read it inline for GetProcessHeap), OSPlatformId, NumberOfProcessors
    Write<uint64_t>(peb_+0x30,kProcessHeap);Write<uint32_t>(peb_+0x124,2);Write<uint32_t>(peb_+0xb8,HostProcessorCount());
}
Msm2Process::~Msm2Process()=default;

uint32_t Msm2Process::processId() const {return options_.deterministic?0x20:uint32_t(getpid());}

uint8_t* Msm2Process::allocate(uint64_t bytes,uint64_t alignment) {
    if(alignment<16)alignment=16;
    if(options_.deterministic) {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        impl_->arenaNext=(impl_->arenaNext+alignment-1)&~(alignment-1);
        uint8_t* p=reinterpret_cast<uint8_t*>(impl_->arenaNext);
        impl_->arenaNext+=bytes?bytes:1;
        if(impl_->arenaNext>kArenaBase+kArenaBytes)Stop("the deterministic arena is full");
        return p;
    }
    void* p=nullptr;
    if(bytes>=0x10000) {
        const uint64_t reserve=bytes+alignment;
        p=mmap(nullptr,reserve,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
        if(p==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 process memory");
        return reinterpret_cast<uint8_t*>((uintptr_t(p)+alignment-1)&~uintptr_t(alignment-1));
    }
    if(posix_memalign(&p,alignment,bytes?bytes:1))throw std::bad_alloc();
    std::memset(p,0,bytes);
    return static_cast<uint8_t*>(p);
}
void Msm2Process::release(uint8_t*) {}  // module memory lives as long as the process (the arena never reuses)

std::pair<const uint8_t*,uint64_t> Msm2Process::arenaUsed() {
    std::lock_guard<std::mutex> lock(impl_->mutex);
    return {reinterpret_cast<const uint8_t*>(kArenaBase),impl_->arenaNext-kArenaBase};
}

Msm2Process::Thread& Msm2Process::attach(uint64_t stackBytes) {
    if(currentOrNull())Stop("a thread attached twice");
    if(!stackBytes)stackBytes=stackReserve_;
    auto t=std::make_unique<Thread>();
    t->teb=allocate(kTebBytes,0x1000);
    t->stackBytes=stackBytes;t->stack=allocate(stackBytes,0x10000);
    auto* tlsArray=reinterpret_cast<uint64_t*>(allocate(64*8,16));
    t->tls=allocate(uint64_t(tlsEnd_-tlsStart_)+tlsZeroFill_,16);
    std::memcpy(t->tls,image_.base()+tlsStart_,tlsEnd_-tlsStart_);
    tlsArray[0]=uint64_t(uintptr_t(t->tls));
    bool first;
    {
        std::lock_guard<std::mutex> lock(impl_->mutex);
        t->id=options_.deterministic?(impl_->nextThreadId+=4):PlatformSync::threadId();
        first=impl_->first;impl_->first=false;
    }
    uint8_t* teb=t->teb;
    Write<uint64_t>(teb+0x08,uint64_t(uintptr_t(t->stack+stackBytes)));  // StackBase
    Write<uint64_t>(teb+0x10,uint64_t(uintptr_t(t->stack)));             // StackLimit
    Write<uint64_t>(teb+0x30,uint64_t(uintptr_t(teb)));                  // Self
    Write<uint64_t>(teb+0x40,processId());                               // ClientId.UniqueProcess
    Write<uint64_t>(teb+0x48,t->id);                                     // ClientId.UniqueThread
    Write<uint64_t>(teb+0x58,uint64_t(uintptr_t(tlsArray)));             // ThreadLocalStoragePointer
    Write<uint64_t>(teb+0x60,uint64_t(uintptr_t(peb_)));                 // ProcessEnvironmentBlock
    if(!first)ThreadAttachTls(t->tls,image_.base());
    Thread* raw=t.get();
    {std::lock_guard<std::mutex> lock(impl_->mutex);impl_->threads.push_back(std::move(t));}
    attachments.emplace_back(impl_->serial,raw);
    return *raw;
}
void Msm2Process::detach() {
    for(auto i=attachments.begin();i!=attachments.end();++i)if(i->first==impl_->serial) {attachments.erase(i);return;}
}
Msm2Process::Thread* Msm2Process::currentOrNull() {
    for(auto& [serial,thread]:attachments)if(serial==impl_->serial)return thread;
    return nullptr;
}
Msm2Process::Thread& Msm2Process::current() {
    Thread* t=currentOrNull();
    if(!t)Stop("module state on a thread that did not attach");
    return *t;
}
}  // namespace tse
