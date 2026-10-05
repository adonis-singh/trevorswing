#include "win32.h"
#include "../game/msm2_module_image.h"
#include "tse/platform_sync.h"
#include <algorithm>
#include <asm/prctl.h>
#include <atomic>
#include <bit>
#include <cerrno>
#include <condition_variable>
#include <cpuid.h>
#include <csignal>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <stdexcept>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <system_error>
#include <thread>
#include <ucontext.h>
#include <unistd.h>
#include <unordered_map>
#include <x86intrin.h>

extern "C" uint64_t tse_msabi_call(uint64_t fn,const uint64_t* regs,const uint64_t* stack,uint64_t count,uint64_t* xmm0);
extern "C" uint64_t tse_msabi_call_on(uint64_t fn,const uint64_t* regs,const uint64_t* stack,uint64_t count,uint64_t* xmm0,uint64_t rsp);
extern "C" void tse_native_thunk_entry();
extern "C" void tse_msabi_call_on_return();
extern "C" {uint64_t tse_msabi_return_address=0;}

namespace tse {
namespace {
template<class T> T Read(const void* p) {T v;std::memcpy(&v,p,sizeof v);return v;}
template<class T> void Write(void* p,T v) {std::memcpy(p,&v,sizeof v);}
std::string Hex(uint64_t v) {char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string Lower(std::string s) {for(char& ch:s)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');return s;}
constexpr uint64_t kTebBytes=0x2000,kPlatformStack=0x400000;
// Deterministic runs: memory the module sees comes from fixed address ranges, so two runs (the exe's own code and
// the translation, in two processes) that make the same calls get the same addresses.
constexpr uint64_t kArenaBase=0x6e0000000000ull,kArenaBytes=0x400000000ull,kThunkRegion=0x6f0000000000ull;
// One thread running module code: its TEB, TLS array and block, the module stack and the platform stack.
struct ThreadState {
    uint8_t* teb=nullptr;
    uint8_t* stack=nullptr;
    uint64_t stackBytes=0;
    uint64_t* tlsArray=nullptr;
    uint8_t* tlsBlock=nullptr;
    uint8_t* platformStack=nullptr;
    uint32_t id=0;
};
thread_local ThreadState* current=nullptr;
Msm2Win32* nativeOwner=nullptr;  // the platform the native thunks call (one per process)
// rdtsc in native code: made to fault (PR_SET_TSC) and answered here as the translation's liftRdtsc is.
void TscFault(int,siginfo_t*,void* context);
}  // namespace



struct Msm2Win32::Impl {
    Msm2Win32& owner;
    Options options;
    uint64_t base;
    std::unordered_map<uint32_t,std::string> imports;   // IAT slot rva -> "dll!name" / "dll#ordinal" (dll lower case)
    std::map<std::string,Win32Handler> handlers;
    std::unordered_map<uint32_t,Win32Handler*> bySlot;
    std::mutex thunkMutex;
    std::map<std::string,uint64_t> thunkAddress;
    std::unordered_map<uint64_t,std::string> thunkName;
    std::vector<std::string> thunkNames;                 // by index
    uint8_t* thunks=nullptr;
    uint8_t* peb=nullptr;
    uint32_t tlsStart=0,tlsEnd=0,tlsIndex=0,tlsZeroFill=0;
    std::vector<uint64_t> tlsCallbacks;
    uint32_t entry=0;
    uint64_t stackReserve=0;
    std::mutex threadsMutex;
    std::vector<std::unique_ptr<ThreadState>> threads;
    uint32_t nextThreadId=0x100;
    Win32Objects objects;
    PlatformSync sync;
    std::string driveRoot,installDir;
    std::mutex arenaMutex;
    uint64_t arenaNext=kArenaBase;
    std::atomic<uint64_t> tsc{0x100000000ull},clock{0};
    std::string stopAt;
    std::function<void()> atStop;
    std::mutex logMutex;
    std::vector<std::string> log;

    Impl(Msm2Win32& w,Options o):owner(w),options(o),base(uint64_t(uintptr_t(w.image_.base()))) {
        auto& image=w.image_;
        const uint8_t* m=image.base();
        const uint32_t nt=Read<uint32_t>(m+0x3c);
        const uint8_t* opt=m+nt+24;
        entry=Read<uint32_t>(opt+16);
        stackReserve=Read<uint64_t>(opt+72);
        if(options.deterministic) {
            void* a=mmap(reinterpret_cast<void*>(kArenaBase),kArenaBytes,PROT_READ|PROT_WRITE,
                         MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE|MAP_FIXED_NOREPLACE,-1,0);
            if(a!=reinterpret_cast<void*>(kArenaBase))Stop("the deterministic arena's address range is taken");
        }
        const uint64_t thunkBytes=0x200000;
        void* t=mmap(options.deterministic?reinterpret_cast<void*>(kThunkRegion):nullptr,thunkBytes,PROT_READ|PROT_WRITE|PROT_EXEC,
                     MAP_PRIVATE|MAP_ANONYMOUS|(options.deterministic?MAP_FIXED_NOREPLACE:0),-1,0);
        if(t==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 program thunks");
        thunks=static_cast<uint8_t*>(t);
        // slot 0: the return trampoline of calls into module code (jmp [rip+0] to tse_msabi_call_on_return)
        thunks[0]=0xff;thunks[1]=0x25;Write<uint32_t>(thunks+2,0);
        Write<uint64_t>(thunks+6,uint64_t(uintptr_t(&tse_msabi_call_on_return)));
        tse_msabi_return_address=uint64_t(uintptr_t(thunks));
        // Imports (data directory 1): descriptors {ILT, stamp, chain, name, IAT}.
        const uint32_t importRva=Read<uint32_t>(opt+112+8);
        std::vector<std::pair<uint32_t,std::string>> slots;
        for(uint32_t d=importRva;;d+=20) {
            const uint32_t ilt=Read<uint32_t>(m+d),nameRva=Read<uint32_t>(m+d+12),iat=Read<uint32_t>(m+d+16);
            if(!ilt&&!nameRva)break;
            const std::string dll=Lower(reinterpret_cast<const char*>(m+nameRva));
            for(uint32_t k=0;;++k) {
                const uint64_t e=Read<uint64_t>(m+ilt+8*k);
                if(!e)break;
                const std::string name=(e>>63)?dll+"#"+std::to_string(e&0xffff)
                                              :dll+"!"+reinterpret_cast<const char*>(m+uint32_t(e)+2);
                imports.emplace(iat+8*k,name);
                slots.emplace_back(iat+8*k,name);
            }
        }
        // TLS (data directory 9): raw data, index, callbacks.
        const uint32_t tlsDir=Read<uint32_t>(opt+112+9*8);
        tlsStart=uint32_t(Read<uint64_t>(m+tlsDir)-base);tlsEnd=uint32_t(Read<uint64_t>(m+tlsDir+8)-base);
        tlsIndex=uint32_t(Read<uint64_t>(m+tlsDir+16)-base);
        const uint32_t callbacks=uint32_t(Read<uint64_t>(m+tlsDir+24)-base);
        tlsZeroFill=Read<uint32_t>(m+tlsDir+32);
        for(uint32_t k=0;;++k) {const uint64_t cb=Read<uint64_t>(m+callbacks+8*k);if(!cb)break;tlsCallbacks.push_back(cb);}
        BindWin32Heap(w);
        RegisterWin32Handlers(handlers);
        RegisterWin32Files(handlers);
        RegisterWin32Modules(handlers);
        RegisterWin32System(handlers);
        RegisterWin32User(handlers);
        RegisterWin32CrtInline(handlers);
        for(auto& [slot,name]:imports) {auto it=handlers.find(name);if(it!=handlers.end())bySlot.emplace(slot,&it->second);}
        // The loader binds every import: the IAT holds the platform's thunk for it (code that copies an import's
        // address and calls it later reaches the same handler).
        std::sort(slots.begin(),slots.end());
        for(auto& [slot,name]:slots)Write<uint64_t>(image.base()+slot,thunkFor(name));
        // PEB (the fields the module reads; Proton's Windows 10).
        peb=alloc(0x1000,0x1000);
        Write<uint64_t>(peb+0x10,base);                // ImageBaseAddress
        Write<uint32_t>(peb+0x118,10);Write<uint32_t>(peb+0x11c,0);Write<uint16_t>(peb+0x120,19045);Write<uint32_t>(peb+0x128,2);
        // _tls_index: the loader's index for the module's TLS (the only TLS module here: 0).
        Write<uint32_t>(image.base()+tlsIndex,0);
        if(options.native) {
            if(mprotect(image.base(),image.bytes(),PROT_READ|PROT_WRITE|PROT_EXEC))
                throw std::system_error(errno,std::generic_category(),"MSM2 program: executable module image");
            nativeOwner=&w;
            if(options.deterministic) {
                // each rdtsc of the module traps (ud2) and is answered as the translation's liftRdtsc
                if(options.rdtscSites.empty())Stop("a deterministic native run without the module's rdtsc sites");
                for(uint32_t rva:options.rdtscSites) {
                    uint8_t* at=image.base()+rva;
                    if(at[0]!=0x0f||at[1]!=0x31)Stop("rdtsc site "+Hex(rva)+" is not an rdtsc");
                    at[1]=0x0b;
                }
                struct sigaction sa{};sa.sa_sigaction=TscFault;sa.sa_flags=SA_SIGINFO;sigaction(SIGILL,&sa,nullptr);
            }
        }
    }
    uint8_t* alloc(uint64_t bytes,uint64_t alignment) {
        if(alignment<16)alignment=16;
        if(options.deterministic) {
            std::lock_guard<std::mutex> lock(arenaMutex);
            arenaNext=(arenaNext+alignment-1)&~(alignment-1);
            uint8_t* p=reinterpret_cast<uint8_t*>(arenaNext);
            arenaNext+=bytes?bytes:1;
            if(arenaNext>kArenaBase+kArenaBytes)Stop("the deterministic arena is full");
            return p;
        }
        void* p=nullptr;
        if(posix_memalign(&p,alignment,bytes?bytes:1))return nullptr;
        std::memset(p,0,bytes);
        return static_cast<uint8_t*>(p);
    }
    uint64_t thunkFor(const std::string& name) {
        std::lock_guard<std::mutex> lock(thunkMutex);
        auto it=thunkAddress.find(name);
        if(it!=thunkAddress.end())return it->second;
        const uint32_t index=uint32_t(thunkNames.size());
        if(32ull*(index+2)>0x200000)Stop("too many platform thunks");
        uint8_t* code=thunks+32*(index+1);
        // mov r11d, index ; jmp [rip+0] ; tse_native_thunk_entry
        code[0]=0x41;code[1]=0xbb;Write<uint32_t>(code+2,index);
        code[6]=0xff;code[7]=0x25;Write<uint32_t>(code+8,0);
        Write<uint64_t>(code+12,uint64_t(uintptr_t(&tse_native_thunk_entry)));
        const uint64_t address=uint64_t(uintptr_t(code));
        thunkAddress.emplace(name,address);thunkName.emplace(address,name);thunkNames.push_back(name);
        return address;
    }
    ThreadState& newThread(uint64_t stackBytes) {
        auto t=std::make_unique<ThreadState>();
        t->teb=alloc(kTebBytes,0x1000);
        t->stackBytes=stackBytes;t->stack=alloc(stackBytes,0x10000);
        t->tlsArray=reinterpret_cast<uint64_t*>(alloc(64*8,16));
        t->tlsBlock=alloc(uint64_t(tlsEnd-tlsStart)+tlsZeroFill,16);
        std::memcpy(t->tlsBlock,owner.image_.base()+tlsStart,tlsEnd-tlsStart);
        t->tlsArray[0]=uint64_t(uintptr_t(t->tlsBlock));
        t->platformStack=static_cast<uint8_t*>(mmap(nullptr,kPlatformStack,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0));
        uint8_t* teb=t->teb;
        Write<uint64_t>(teb+0x08,uint64_t(uintptr_t(t->stack+stackBytes)));  // StackBase
        Write<uint64_t>(teb+0x10,uint64_t(uintptr_t(t->stack)));             // StackLimit
        Write<uint64_t>(teb+0x30,uint64_t(uintptr_t(teb)));                  // Self
        Write<uint64_t>(teb+0x40,options.deterministic?0x20:uint64_t(getpid()));  // ClientId.UniqueProcess
        {
            std::lock_guard<std::mutex> lock(threadsMutex);
            t->id=options.deterministic?(nextThreadId+=4):PlatformSync::threadId();
        }
        Write<uint64_t>(teb+0x48,t->id);                                     // ClientId.UniqueThread
        Write<uint64_t>(teb+0x58,uint64_t(uintptr_t(t->tlsArray)));          // ThreadLocalStoragePointer
        Write<uint64_t>(teb+0x60,uint64_t(uintptr_t(peb)));                  // ProcessEnvironmentBlock
        // the platform's own stack for handlers of natively run code (native_entry.S)
        Write<uint64_t>(teb+0x1f00,uint64_t(uintptr_t(t->platformStack+kPlatformStack)));
        std::lock_guard<std::mutex> lock(threadsMutex);
        threads.push_back(std::move(t));
        return *threads.back();
    }
    void enter(ThreadState& t) {
        current=&t;
        if(options.native&&syscall(SYS_arch_prctl,ARCH_SET_GS,t.teb))Stop("arch_prctl ARCH_SET_GS");
    }
    ThreadState& thread() {
        if(!current)Stop("module code on a thread the platform did not start");
        return *current;
    }
    void record(const std::string& name,msm2::lifted::Cpu& c,uint64_t entryRsp) {
        if(!options.record||Win32InlineCrt(name))return;
        char line[256];
        std::snprintf(line,sizeof line,"%s %llx %llx %llx %llx",name.c_str(),(unsigned long long)c.g[1],
                      (unsigned long long)c.g[2],(unsigned long long)c.g[8],(unsigned long long)c.g[9]);
        (void)entryRsp;
        std::lock_guard<std::mutex> lock(logMutex);
        log.push_back(line);
    }
    void dispatch(const std::string& name,Win32Handler& h,msm2::lifted::Cpu& c,uint64_t entryRsp) {
        record(name,c,entryRsp);
        if(!stopAt.empty()&&name==stopAt)atStop();
        Win32Call call{c,entryRsp,owner};
        h(call);
    }
};

namespace {
void TscFault(int sig,siginfo_t* info,void* context) {
    auto* uc=static_cast<ucontext_t*>(context);
    const auto* rip=reinterpret_cast<const uint8_t*>(uc->uc_mcontext.gregs[REG_RIP]);
    if(nativeOwner&&rip[0]==0x0f&&rip[1]==0x0b&&nativeOwner->isRdtscSite(uint64_t(uintptr_t(rip)))) {
        const uint64_t t=nativeOwner->Rdtsc();
        uc->uc_mcontext.gregs[REG_RAX]=int64_t(t&0xffffffffull);uc->uc_mcontext.gregs[REG_RDX]=int64_t(t>>32);
        uc->uc_mcontext.gregs[REG_RIP]+=2;
        return;
    }
    (void)info;
    signal(sig,SIG_DFL);
    raise(sig);
}
}  // namespace

// A platform thunk called by natively run module code (native_entry.S).
extern "C" uint64_t tse_native_thunk(uint32_t index,uint8_t* regs,uint64_t entryRsp) {
    Msm2Win32& w=*nativeOwner;
    msm2::lifted::Cpu c{};
    for(int i=0;i<16;++i)c.g[i]=Read<uint64_t>(regs+8*i);
    for(int i=0;i<6;++i)c.x[i]=simd::loadu_ps(reinterpret_cast<const float*>(regs+128+16*i));
    c.g[4]=entryRsp;
    w.callThunk(index,c,entryRsp);
    // back to the caller: the volatile registers as the handler leaves them in the register file, as the
    // translation's caller sees them
    for(int i:{1,2,8,9,10,11})Write<uint64_t>(regs+8*i,c.g[i]);
    for(int i=0;i<6;++i)simd::storeu_ps(reinterpret_cast<float*>(regs+128+16*i),c.x[i]);
    return c.g[0];
}

uint64_t Win32Call::arg(int i) const {
    switch(i) {
    case 0: return c.g[1];
    case 1: return c.g[2];
    case 2: return c.g[8];
    case 3: return c.g[9];
    default: return Read<uint64_t>(reinterpret_cast<const void*>(entryRsp+8+8*uint64_t(i)));
    }
}
double Win32Call::argDouble(int i) const {
    if(i>3)return std::bit_cast<double>(arg(i));
    alignas(16) double d[2];simd::storeu_ps(reinterpret_cast<float*>(d),c.x[i]);return d[0];
}
float Win32Call::argFloat(int i) const {
    if(i>3)return std::bit_cast<float>(uint32_t(arg(i)));
    return simd::cvtss_f32(c.x[i]);
}
void Win32Call::retFloat(float v) {c.x[0]=simd::set_ss(v);}
void Win32Call::retDouble(double v) {alignas(16) double d[2]={v,0};c.x[0]=simd::loadu_ps(reinterpret_cast<const float*>(d));}

Msm2Win32::Msm2Win32(Msm2ModuleImage& image,std::string modulePath,std::u16string commandLine,Options options)
    :image_(image),modulePath_(std::move(modulePath)),commandLine_(std::move(commandLine)),impl_(std::make_unique<Impl>(*this,options)) {
    msm2::lifted::Bind(*this,impl_->base);
    BindWin32Heap(*this);
}
Msm2Win32::~Msm2Win32()=default;
const Msm2Win32::Options& Msm2Win32::options() const {return impl_->options;}
uint64_t Msm2Win32::moduleBase() const {return impl_->base;}
Win32Objects& Msm2Win32::objects() {return impl_->objects;}
PlatformSync& Msm2Win32::sync() {return impl_->sync;}
uint32_t Msm2Win32::threadId() {return impl_->thread().id;}
uint32_t Msm2Win32::processId() const {return impl_->options.deterministic?0x20:uint32_t(getpid());}
uint64_t Msm2Win32::hostAlloc(uint64_t bytes,uint64_t alignment) {return uint64_t(uintptr_t(impl_->alloc(bytes,alignment)));}
void Msm2Win32::hostFree(uint64_t p) {if(!impl_->options.deterministic)std::free(reinterpret_cast<void*>(p));}
void Msm2Win32::stopAt(std::string import,std::function<void()> atStop) {impl_->stopAt=std::move(import);impl_->atStop=std::move(atStop);}
std::pair<const uint8_t*,uint64_t> Msm2Win32::arenaUsed() {
    std::lock_guard<std::mutex> lock(impl_->arenaMutex);
    return {reinterpret_cast<const uint8_t*>(kArenaBase),impl_->arenaNext-kArenaBase};
}
std::vector<std::string> Msm2Win32::callLog() {std::lock_guard<std::mutex> lock(impl_->logMutex);return impl_->log;}
uint64_t Msm2Win32::performanceCounter() {
    if(impl_->options.deterministic)return impl_->clock+=1000;  // 100 us per query
    timespec ts;clock_gettime(CLOCK_MONOTONIC_RAW,&ts);
    return uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100;
}
uint64_t Msm2Win32::systemFileTime() {
    if(impl_->options.deterministic)return 133000000000000000ull+(impl_->clock+=1000);
    timespec ts;clock_gettime(CLOCK_REALTIME,&ts);
    return uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100+116444736000000000ull;
}
void Msm2Win32::setDriveRoot(std::string root,std::string installDir) {impl_->driveRoot=std::move(root);impl_->installDir=std::move(installDir);}
bool Msm2Win32::isInstallPath(const std::string& p) const {
    return !impl_->installDir.empty()&&p.rfind(impl_->installDir,0)==0;
}
std::u16string Msm2Win32::moduleDirectory() const {
    const std::u16string path(modulePath_.begin(),modulePath_.end());
    return path.substr(0,path.rfind(u'\\'));
}
std::string Msm2Win32::hostPath(const std::u16string& windows) const {
    std::string p;
    for(char16_t ch:windows) {
        if(ch>=0x80)Stop("a non-ASCII Windows path");
        p+=ch=='\\'?'/':char(ch);
    }
    const std::u16string dir=moduleDirectory();
    std::string module;
    for(char16_t ch:dir)module+=ch=='\\'?'/':char(ch);
    auto lower=[](std::string s){for(char& ch:s)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');return s;};
    if(lower(p).rfind(lower(module),0)==0)return impl_->installDir+p.substr(module.size());
    if(p.size()>=2&&p[1]==':') {
        if(impl_->driveRoot.empty())Stop("a drive path before the program's drive root is set");
        return impl_->driveRoot+"/drive_"+lower(p.substr(0,1))+p.substr(2);
    }
    // relative: the current directory is the module's
    return impl_->installDir+"/"+p;
}
uint32_t Msm2Win32::startThread(uint64_t address,uint64_t param,uint64_t stackBytes,bool suspended,uint64_t& handle) {
    Win32Objects::Object o{Win32Objects::Object::Kind::Thread};
    o.suspended=suspended;
    handle=impl_->objects.add(o);
    const uint64_t h=handle;
    const uint64_t bytes=stackBytes?((stackBytes+0xffff)&~0xffffull):impl_->stackReserve;
    ThreadState& t=impl_->newThread(bytes);
    if(auto obj=impl_->objects.get(h))obj->threadId=t.id;
    std::thread([this,address,param,h,&t] {
        impl_->enter(t);
        impl_->objects.waitResumed(h);
        const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
        // TLS callbacks run with DLL_THREAD_ATTACH before the thread's start routine.
        for(uint64_t cb:impl_->tlsCallbacks)callback(top-0x100,cb,{impl_->base,2,0});
        const uint32_t code=uint32_t(callback(top-0x100,address,{param}));
        for(uint64_t cb:impl_->tlsCallbacks)callback(top-0x100,cb,{impl_->base,3,0});
        impl_->objects.threadExited(h,code);
        current=nullptr;
    }).detach();
    return t.id;
}
uint8_t* Msm2Win32::Teb() {return impl_->thread().teb;}
void Msm2Win32::setLastError(uint32_t v) {Write<uint32_t>(impl_->thread().teb+0x68,v);}
uint32_t Msm2Win32::lastError() {return Read<uint32_t>(impl_->thread().teb+0x68);}

uint32_t Msm2Win32::run() {
    ThreadState& t=impl_->newThread(impl_->stackReserve);
    impl_->enter(t);
    const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
    // The loader runs the module's TLS callbacks (DLL_PROCESS_ATTACH) before the entry point.
    for(uint64_t cb:impl_->tlsCallbacks)callback(top-0x100,cb,{impl_->base,1,0});
    const uint64_t code=callback(top-0x1000+0x200+8,impl_->base+impl_->entry,{});
    current=nullptr;
    return uint32_t(code);
}

uint64_t Msm2Win32::callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args) {
    if(address<impl_->base||address-impl_->base>=image_.bytes())Stop("a callback to "+Hex(address)+", outside the module");
    // The callee's entry stack: below the import's frame, 16-aligned at the call.
    const uint64_t callRsp=(importEntryRsp-0x200)&~0xfull;
    if(impl_->options.native) {
        uint64_t regs[8]={0,0,0,0,0,0,0,0},stack[16]={};
        int k=0;
        for(uint64_t a:args) {if(k<4)regs[k]=a;else stack[k-4]=a;++k;}
        // nested platform calls from this callback use the platform stack below this frame
        uint8_t* teb=impl_->thread().teb;
        const uint64_t saved=Read<uint64_t>(teb+0x1f00);
        Write<uint64_t>(teb+0x1f00,(uint64_t(uintptr_t(__builtin_frame_address(0)))-0x400)&~0xfull);
        uint64_t xmm0=0;
        const uint64_t r=tse_msabi_call_on(address,regs,stack,k>4?uint64_t(k-4):0,&xmm0,callRsp);
        Write<uint64_t>(teb+0x1f00,saved);
        return r;
    }
    msm2::lifted::Cpu c{};
    const uint64_t entryRsp=callRsp-8;
    Write<uint64_t>(reinterpret_cast<void*>(entryRsp),tse_msabi_return_address);  // the return trampoline, as native calls
    c.g[4]=entryRsp;
    c.g[0]=address;  // as native_entry.S's tse_msabi_call_on calls through rax
    const int regs[4]={1,2,8,9};
    int k=0;
    for(uint64_t a:args) {
        if(k<4)c.g[regs[k]]=a;
        else Write<uint64_t>(reinterpret_cast<void*>(entryRsp+8+8*uint64_t(k)),a);
        ++k;
    }
    msm2::lifted::Call(c,uint32_t(address-impl_->base));
    return c.g[0];
}

uint64_t Msm2Win32::thunk(const std::string& name) {return impl_->thunkFor(name);}
void Msm2Win32::callThunk(uint32_t index,msm2::lifted::Cpu& c,uint64_t entryRsp) {
    std::string name;
    {std::lock_guard<std::mutex> lock(impl_->thunkMutex);name=impl_->thunkNames.at(index);}
    if(!impl_->stopAt.empty()&&name==impl_->stopAt) {impl_->record(name,c,entryRsp);impl_->atStop();}
    auto h=impl_->handlers.find(name);
    if(h==impl_->handlers.end())Stop("import "+name+" (no handler)");
    impl_->dispatch(name,h->second,c,entryRsp);
}

void Msm2Win32::Import(msm2::lifted::Cpu& c,uint32_t slot,uint64_t entryRsp) {
    auto n=impl_->imports.find(slot);
    if(n!=impl_->imports.end()&&!impl_->stopAt.empty()&&n->second==impl_->stopAt) {
        impl_->record(n->second,c,entryRsp);
        impl_->atStop();
    }
    auto it=impl_->bySlot.find(slot);
    if(it==impl_->bySlot.end())Stop("import "+(n==impl_->imports.end()?"slot "+Hex(slot):n->second)+" (no handler)");
    impl_->dispatch(n->second,*it->second,c,entryRsp);
}

bool Msm2Win32::Foreign(msm2::lifted::Cpu& c,uint64_t site,uint64_t address) {
    {
        std::unique_lock<std::mutex> lock(impl_->thunkMutex);
        auto it=impl_->thunkName.find(address);
        if(it!=impl_->thunkName.end()) {
            const std::string name=it->second;
            lock.unlock();
            auto h=impl_->handlers.find(name);
            if(h==impl_->handlers.end())Stop("a call of "+name+" (resolved by GetProcAddress; no handler) at "+Hex(site));
            impl_->dispatch(name,h->second,c,c.g[4]);
            return true;
        }
    }
    Dl_info info;
    if(!dladdr(reinterpret_cast<void*>(address),&info)||!info.dli_fname)
        Stop("a call at "+Hex(site)+" to "+Hex(address)+" (module base "+Hex(impl_->base)+"), outside the module and its platform");
    // native code with the Microsoft x64 convention (the platform's COM objects and exports): rcx rdx r8 r9,
    // xmm0..3, and the caller's stack arguments from entry rsp + 0x28 (12 of them, more than any such method takes)
    uint64_t regs[8]={c.g[1],c.g[2],c.g[8],c.g[9],0,0,0,0};
    for(int i=0;i<4;++i) {alignas(16) uint64_t q[2];simd::storeu_ps(reinterpret_cast<float*>(q),c.x[i]);regs[4+i]=q[0];}
    uint64_t xmm0=0;
    c.g[0]=tse_msabi_call(address,regs,reinterpret_cast<const uint64_t*>(c.g[4]+0x28),12,&xmm0);
    alignas(16) uint64_t q[2]={xmm0,0};c.x[0]=simd::loadu_ps(reinterpret_cast<const float*>(q));
    return true;
}

void Msm2Win32::Cpuid(uint64_t* g) {
    unsigned a,b,cc,d;
    __cpuid_count(uint32_t(g[0]),uint32_t(g[1]),a,b,cc,d);
    g[0]=a;g[3]=b;g[1]=cc;g[2]=d;
}
bool Msm2Win32::isRdtscSite(uint64_t address) const {
    if(address<impl_->base||address-impl_->base>=image_.bytes())return false;
    for(uint32_t rva:impl_->options.rdtscSites)if(rva==address-impl_->base)return true;
    return false;
}
uint64_t Msm2Win32::Rdtsc() {return impl_->options.deterministic?(impl_->tsc+=0x1000):__rdtsc();}
void Msm2Win32::BadTarget(uint64_t site,uint64_t address) {
    Stop("an indirect call at "+Hex(site)+" to module address "+Hex(address-impl_->base)+", not in the translation");
}
}  // namespace tse
