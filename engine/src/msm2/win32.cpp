#include <cstdio>
#include "win32.h"
#include "../game/msm2_io_system.h"
#include "../game/msm2_process.h"
#include "tse/platform_sync.h"
#include <algorithm>
#include <asm/prctl.h>
#include <atomic>
#include <bit>
#include <cerrno>
#include <condition_variable>
#include <cpuid.h>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <set>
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
constexpr uint64_t kPlatformStack=0x400000;
// Deterministic runs: the platform thunks at a fixed address (the module may store their addresses).
constexpr uint64_t kThunkRegion=0x6f0000000000ull;
Msm2Win32* nativeOwner=nullptr;  // the platform the native thunks call (one per process)
// rdtsc in native code: made to fault (PR_SET_TSC) and answered here as the translation's liftRdtsc is.
void TscFault(int,siginfo_t*,void* context);
}  // namespace



struct Msm2Win32::Impl {
    Msm2Win32& owner;
    Msm2Process& process;
    PlatformSync& sync;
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
    uint32_t entry=0;
    Win32Objects objects;
    std::string driveRoot,installDir;
    Win32Registry* registry=nullptr;
    NativeXInputServices* gamepads=nullptr;
    std::atomic<uint64_t> tsc{0x100000000ull},clock{0};
    std::string stopAt;
    std::function<void()> atStop;
    std::mutex logMutex;
    std::vector<std::string> log;
    std::unique_ptr<Msm2IoSystem> storage;  // Nixxes' DirectStorage layer (its hooks)
    std::vector<std::unique_ptr<Msm2Win32::PeModule>> modules;  // DLLs loaded as Windows code (win32_dll.cpp)
    std::set<std::string> moduleExports;  // "dll!name" of the exe's imports from them
    std::string handlerName(const std::string& name);

    Impl(Msm2Win32& w,Msm2Process& p,PlatformSync& s,Options o)
        :owner(w),process(p),sync(s),options(o),base(uint64_t(uintptr_t(p.image().base()))) {
        auto& image=p.image();
        const uint8_t* m=image.base();
        const uint32_t nt=Read<uint32_t>(m+0x3c);
        const uint8_t* opt=m+nt+24;
        entry=Read<uint32_t>(opt+16);
        const bool fixed=process.deterministic();
        const uint64_t thunkBytes=0x200000;
        void* t=mmap(fixed?reinterpret_cast<void*>(kThunkRegion):nullptr,thunkBytes,PROT_READ|PROT_WRITE|PROT_EXEC,
                     MAP_PRIVATE|MAP_ANONYMOUS|(fixed?MAP_FIXED_NOREPLACE:0),-1,0);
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
        BindWin32Heap(w);
        RegisterWin32Handlers(handlers);
        RegisterWin32Files(handlers);
        RegisterWin32Modules(handlers);
        RegisterWin32System(handlers);
        RegisterWin32User(handlers);
        RegisterWin32Window(handlers);
        RegisterWin32Input(handlers);
        RegisterWin32WinRT(handlers);
        RegisterWin32Audio(handlers);
        RegisterWin32Network(handlers);
        RegisterWin32Timezone(handlers);
        RegisterWin32Locale(handlers);
        RegisterWin32Registry(handlers);
        RegisterWin32BCrypt(handlers);
        RegisterWin32Steam(handlers);
        RegisterWin32Environment(handlers);
        RegisterWin32Version(handlers);
        for(auto& [slot,name]:imports) {auto it=handlers.find(name);if(it!=handlers.end())bySlot.emplace(slot,&it->second);}
        // The loader binds every import: the IAT holds the platform's thunk for it (code that copies an import's
        // address and calls it later reaches the same handler).
        std::sort(slots.begin(),slots.end());
        for(auto& [slot,name]:slots)Write<uint64_t>(image.base()+slot,thunkFor(name));
        if(options.native) {
            if(mprotect(image.base(),image.bytes(),PROT_READ|PROT_WRITE|PROT_EXEC))
                throw std::system_error(errno,std::generic_category(),"MSM2 program: executable module image");
            nativeOwner=&w;
            if(process.deterministic()) {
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
    // The calling thread joins the process (TEB, TLS, stack) with, for natively run code, the platform's own stack.
    Msm2Process::Thread& attach(uint64_t stackBytes) {
        Msm2Process::Thread& t=process.attach(stackBytes);
        enter(t);
        return t;
    }
    void enter(Msm2Process::Thread& t) {
        if(!options.native)return;
        void* stack=mmap(nullptr,kPlatformStack,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(stack==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 platform stack");
        Write<uint64_t>(t.teb+0x1f00,uint64_t(uintptr_t(stack))+kPlatformStack);
        if(syscall(SYS_arch_prctl,ARCH_SET_GS,t.teb))Stop("arch_prctl ARCH_SET_GS");
    }
    void record(const std::string& name,msm2::lifted::Cpu& c,uint64_t entryRsp) {
        // calls of a loaded DLL's exports are module code, as when run natively (no platform call)
        if(!options.record||moduleExports.count(name))return;
        char line[256];
        std::snprintf(line,sizeof line,"%s %llx %llx %llx %llx",name.c_str(),(unsigned long long)c.g[1],
                      (unsigned long long)c.g[2],(unsigned long long)c.g[8],(unsigned long long)c.g[9]);
        (void)entryRsp;
        std::lock_guard<std::mutex> lock(logMutex);
        log.push_back(line);
    }
    const bool trace=std::getenv("TSE_MSM2_TRACE")!=nullptr;  // every platform call to stderr
    void dispatch(const std::string& name,Win32Handler& h,msm2::lifted::Cpu& c,uint64_t entryRsp) {
        record(name,c,entryRsp);
        if(trace)
            std::fprintf(stderr,"[msm2] %lu %s(%llx, %llx, %llx, %llx) <- %llx\n",(unsigned long)gettid(),name.c_str(),(unsigned long long)c.g[1],
                (unsigned long long)c.g[2],(unsigned long long)c.g[8],(unsigned long long)c.g[9],
                (unsigned long long)(Read<uint64_t>(reinterpret_cast<const void*>(entryRsp))-base));
        if(!stopAt.empty()&&name==stopAt)atStop();
        Win32Call call{c,entryRsp,owner};
        h(call);
        if(trace)std::fprintf(stderr,"[msm2]   = %llx\n",(unsigned long long)c.g[0]);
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
    // xmm6..xmm15: native_entry.S's save area, 160 bytes below the block
    for(int i=6;i<16;++i)c.x[i]=simd::loadu_ps(reinterpret_cast<const float*>(regs-160+16*(i-6)));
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

Msm2Win32::Msm2Win32(Msm2Process& process,PlatformSync& sync,std::string modulePath,std::u16string commandLine,Options options)
    :image_(process.image()),modulePath_(std::move(modulePath)),commandLine_(std::move(commandLine)),
     impl_(std::make_unique<Impl>(*this,process,sync,options)) {
    msm2::lifted::Program().Bind(*this,impl_->base);
    BindWin32Heap(*this);
    impl_->storage=std::make_unique<Msm2IoSystem>();
    RegisterNxStorage(*this,*impl_->storage);
    // Wine's builtin C and C++ runtime (as the shipped game loads it under GE-Proton), translated, in dependency
    // order; $TSE_MSM2_MODULE_LIBS overrides the directory of the translations (lib<name>lifted.so).
    const char* libs=std::getenv("TSE_MSM2_MODULE_LIBS");
    for(const char* dll:{"ucrtbase","vcruntime140","msvcp140","cfgmgr32","setupapi"})
        loadPeModule(std::string(dll)+".dll",std::string(TSE_WINE_DLL_DIR)+"/"+dll+".dll",
                     std::string(libs?libs:TSE_MSM2_MODULE_LIBS)+"/lib"+dll+"lifted.so");
    // the install's HBAO+, a static import render init calls (MSVC-built, KERNEL32 only), translated
    loadPeModule("gfsdk_ssao_d3d11.win64.dll",image_.gameDir()+"/GFSDK_SSAO_D3D11.win64.dll",
                 std::string(libs?libs:TSE_MSM2_MODULE_LIBS)+"/libgfsdkssaolifted.so");
}

// An import "dll!name" as the loader binds it: a loaded module's export (its forwarder followed; the
// api-ms-win-crt-* sets are ucrtbase's), else the platform's thunk.
uint64_t Msm2Win32::bindImport(const std::string& name) {
    const size_t bang=name.find('!');
    std::string dll=name.substr(0,bang);
    const std::string symbol=name.substr(bang+1);
    if(dll.rfind("api-ms-win-crt-",0)==0&&peModule("ucrtbase.dll"))dll="ucrtbase.dll";
    if(PeModule* m=peModule(dll)) {
        auto f=m->forwards.find(symbol);
        if(f!=m->forwards.end())return bindImport(f->second);
        const uint64_t address=m->exportAddress(symbol);
        if(!address)Stop("the import "+name+": "+dll+" does not export it");
        return address;
    }
    return thunk(impl_->handlerName(name));
}

Msm2Win32::PeModule& Msm2Win32::addPeModule(std::unique_ptr<PeModule> module) {
    PeModule& m=*module;
    impl_->modules.push_back(std::move(module));
    // each export: a handler running the translation there on the caller's register file (entry stack = its
    // return address slot), under the module's name and, for ucrtbase, under every api-ms-win-crt-* name the exe
    // imports it by
    for(auto& [symbol,rva]:m.exports) {
        const uint32_t at=rva;
        impl_->handlers[m.name+"!"+symbol]=[&m,at](Win32Call& c) {
            const uint64_t saved=c.c.g[4];
            c.c.g[4]=c.entryRsp;
            m.library->Call(c.c,at);
            c.c.g[4]=saved;
        };
        impl_->moduleExports.insert(m.name+"!"+symbol);
    }
    // each forwarder: the handler of what it forwards to (a module loaded before it, or the platform's)
    for(auto& [symbol,target]:m.forwards) {
        auto h=impl_->handlers.find(target);
        if(h==impl_->handlers.end())continue;  // a call of it stops as an import without a handler
        impl_->handlers[m.name+"!"+symbol]=h->second;
        if(impl_->moduleExports.count(target))impl_->moduleExports.insert(m.name+"!"+symbol);
    }
    // the exe's imports of it: their addresses in its import table (data exports are read there), their calls the
    // export's handler
    for(auto& [slot,name]:impl_->imports) {
        const size_t bang=name.find('!');
        const std::string dll=name.substr(0,bang),symbol=name.substr(bang+1);
        const bool crt=dll.rfind("api-ms-win-crt-",0)==0&&m.name=="ucrtbase.dll";
        if(dll!=m.name&&!crt)continue;
        if(!m.exports.count(symbol)&&!m.forwards.count(symbol))Stop("the exe's import "+name+": "+m.name+" does not export it");
        Write<uint64_t>(image_.base()+slot,bindImport(name));
        impl_->handlers[name]=impl_->handlers.at(m.name+"!"+symbol);
        impl_->bySlot[slot]=&impl_->handlers[name];
        impl_->moduleExports.insert(name);
    }
    return m;
}
Msm2Win32::PeModule* Msm2Win32::peModule(const std::string& name) {
    for(auto& m:impl_->modules)if(m->name==name)return m.get();
    return nullptr;
}
Msm2Win32::PeModule* Msm2Win32::peModuleAt(uint64_t address) {
    for(auto& m:impl_->modules)if(address>=m->base&&address-m->base<m->bytes)return m.get();
    return nullptr;
}
// A handler's name: kernelbase.dll's functions (Wine's builtin DLLs import them there) are the platform's under the
// DLL that forwards to kernelbase (kernel32, advapi32, user32, shlwapi).
std::string Msm2Win32::Impl::handlerName(const std::string& name) {
    if(handlers.count(name)||name.rfind("kernelbase.dll!",0)!=0)return name;
    const std::string symbol=name.substr(15);
    for(const char* dll:{"kernel32.dll!","advapi32.dll!","user32.dll!","shlwapi.dll!"})
        if(handlers.count(dll+symbol))return dll+symbol;
    return name;
}
void Msm2Win32::callHandler(const std::string& requested,msm2::lifted::Cpu& c,uint64_t entryRsp) {
    const std::string name=impl_->handlerName(requested);
    auto h=impl_->handlers.find(name);
    if(h==impl_->handlers.end())Stop("import "+name+" (no handler), call chain "+callChain(entryRsp));
    impl_->dispatch(name,h->second,c,entryRsp);
}
// DllMain(base, reason, reserved) on the calling thread below entryRsp (process attach: reserved 1, a static load).
void Msm2Win32::dllMain(PeModule& m,uint32_t reason,uint64_t reserved,uint64_t entryRsp) {
    if(!uint32_t(callback(entryRsp,m.base+m.entry,{m.base,reason,reserved})))
        Stop(m.name+" DllMain("+std::to_string(reason)+") failed");
}
Msm2Win32::~Msm2Win32()=default;
const Msm2Win32::Options& Msm2Win32::options() const {return impl_->options;}
uint64_t Msm2Win32::moduleBase() const {return impl_->base;}
Win32Objects& Msm2Win32::objects() {return impl_->objects;}
void Msm2Win32::setRegistry(Win32Registry& r) {impl_->registry=&r;}
void Msm2Win32::setGamepads(NativeXInputServices& g) {impl_->gamepads=&g;}
NativeXInputServices& Msm2Win32::gamepads() {
    if(!impl_->gamepads)Stop("xinput before the gamepads are bound");
    return *impl_->gamepads;
}
Win32Registry& Msm2Win32::registry() {
    if(!impl_->registry)Stop("the registry before the platform settings are bound");
    return *impl_->registry;
}
PlatformSync& Msm2Win32::sync() {return impl_->sync;}
Msm2Process& Msm2Win32::process() {return impl_->process;}
uint64_t Msm2Win32::processHeap() const {return Msm2Process::kProcessHeap;}
uint32_t Msm2Win32::threadId() {return impl_->process.current().id;}
uint32_t Msm2Win32::processId() const {return impl_->process.processId();}
uint64_t Msm2Win32::hostAlloc(uint64_t bytes,uint64_t alignment) {return uint64_t(uintptr_t(impl_->process.allocate(bytes,alignment)));}
void Msm2Win32::hostFree(uint64_t p) {impl_->process.release(reinterpret_cast<uint8_t*>(p));}
void Msm2Win32::stopAt(std::string import,std::function<void()> atStop) {impl_->stopAt=std::move(import);impl_->atStop=std::move(atStop);}
std::pair<const uint8_t*,uint64_t> Msm2Win32::arenaUsed() {return impl_->process.arenaUsed();}
std::vector<std::string> Msm2Win32::callLog() {std::lock_guard<std::mutex> lock(impl_->logMutex);return impl_->log;}
uint64_t Msm2Win32::performanceCounter() {
    if(impl_->process.deterministic())return impl_->clock+=1000;  // 100 us per query
    timespec ts;clock_gettime(CLOCK_MONOTONIC_RAW,&ts);
    return uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100;
}
uint64_t Msm2Win32::systemFileTime() {
    if(impl_->process.deterministic())return 133000000000000000ull+(impl_->clock+=1000);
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
    const uint64_t bytes=stackBytes?((stackBytes+0xffff)&~0xffffull):0;
    struct Start {std::mutex m;std::condition_variable cv;uint32_t id=0;bool ready=false;} start;
    std::thread([this,address,param,bytes,h,&start] {
        Msm2Process::Thread& t=impl_->attach(bytes);
        {std::lock_guard<std::mutex> lock(start.m);start.id=t.id;start.ready=true;}
        start.cv.notify_all();
        impl_->objects.waitResumed(h);
        const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
        uint32_t code=0;
        try {
            for(auto& m:impl_->modules)if(m->threadCalls)dllMain(*m,2,0,top-0x100);  // DLL_THREAD_ATTACH
            code=uint32_t(callback(top-0x100,address,{param}));
            for(auto& m:impl_->modules)if(m->threadCalls)dllMain(*m,3,0,top-0x100);  // DLL_THREAD_DETACH
        } catch(const std::exception& e) {  // a stop on a program thread ends the process with it
            std::fprintf(stderr,"%s (thread %u)\n",e.what(),t.id);
            std::fflush(stderr);
            std::_Exit(3);
        }
        impl_->objects.threadExited(h,code);
        impl_->process.detach();
    }).detach();
    std::unique_lock<std::mutex> lock(start.m);
    start.cv.wait(lock,[&]{return start.ready;});
    if(auto obj=impl_->objects.get(h))obj->threadId=start.id;
    return start.id;
}
uint8_t* Msm2Win32::Teb() {return impl_->process.current().teb;}
void Msm2Win32::setLastError(uint32_t v) {Write<uint32_t>(impl_->process.current().teb+0x68,v);}
uint32_t Msm2Win32::lastError() {return Read<uint32_t>(impl_->process.current().teb+0x68);}

uint32_t Msm2Win32::run() {
    // the calling thread is the process's first thread (attached when the process was made)
    Msm2Process::Thread& t=impl_->process.current();
    impl_->enter(t);
    const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
    // the loader initializes the exe's DLLs (process attach) before its entry point
    for(auto& m:impl_->modules)dllMain(*m,1,1,top-0x1000+0x200+8);
    return uint32_t(callback(top-0x1000+0x200+8,impl_->base+impl_->entry,{}));
}
uint64_t Msm2Win32::runExport(const std::string& dll,const std::string& symbol,std::initializer_list<uint64_t> args) {
    Msm2Process::Thread& t=impl_->process.current();
    impl_->enter(t);
    const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
    for(auto& m:impl_->modules)dllMain(*m,1,1,top-0x1000+0x200+8);
    PeModule* m=peModule(dll);
    if(!m)Stop("runExport: "+dll+" is not loaded");
    const uint64_t address=m->exportAddress(symbol);
    if(!address)Stop("runExport: "+dll+" does not export "+symbol);
    return callback(top-0x1000+0x200+8,address,args);
}
void Msm2Win32::attachThread() {impl_->attach(0);}

uint64_t Msm2Win32::callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args) {
    const uint64_t xmm[4]={0,0,0,0};
    uint64_t xmm0;
    return callback(importEntryRsp,address,args,xmm,&xmm0);
}
uint64_t Msm2Win32::callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args,
                             const uint64_t (&xmm)[4],uint64_t* xmm0) {
    PeModule* dll=peModuleAt(address);
    if(!dll&&(address<impl_->base||address-impl_->base>=image_.bytes()))Stop("a callback to "+Hex(address)+", outside the modules");
    // The callee's entry stack: below the import's frame, 16-aligned at the call.
    const uint64_t callRsp=(importEntryRsp-0x200)&~0xfull;
    if(impl_->options.native) {
        uint64_t regs[8]={0,0,0,0,0,0,0,0},stack[16]={};
        int k=0;
        for(uint64_t a:args) {if(k<4)regs[k]=a;else stack[k-4]=a;++k;}
        for(int i=0;i<4;++i)regs[4+i]=xmm[i];
        // nested platform calls from this callback use the platform stack below this frame
        uint8_t* teb=impl_->process.current().teb;
        const uint64_t saved=Read<uint64_t>(teb+0x1f00);
        Write<uint64_t>(teb+0x1f00,(uint64_t(uintptr_t(__builtin_frame_address(0)))-0x400)&~0xfull);
        *xmm0=0;
        const uint64_t r=tse_msabi_call_on(address,regs,stack,k>4?uint64_t(k-4):0,xmm0,callRsp);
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
    for(int i=0;i<4;++i)std::memcpy(&c.x[i],&xmm[i],8);
    if(dll)dll->library->Call(c,uint32_t(address-dll->base));
    else msm2::lifted::Program().Call(c,uint32_t(address-impl_->base));
    std::memcpy(xmm0,&c.x[0],8);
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

// The module return addresses on the calling thread's stack above rsp (values after a call instruction: e8 rel32,
// ff /2 with a register, [reg+disp8], [reg+disp32] or [rip+disp32]), innermost first: a stop's call chain.
std::string Msm2Win32::callChain(uint64_t rsp) {
    const auto& t=impl_->process.current();
    const uint64_t top=uint64_t(uintptr_t(t.stack+t.stackBytes));
    const uint8_t* m=image_.base();
    std::string out;
    int n=0;
    for(uint64_t p=rsp;p+8<=top&&n<40;p+=8) {
        const uint64_t v=Read<uint64_t>(reinterpret_cast<const void*>(p));
        if(v<impl_->base+16||v-impl_->base>=image_.bytes())continue;
        const uint8_t* r=m+(v-impl_->base);
        const bool call=r[-5]==0xe8||(r[-2]==0xff&&(r[-1]&0x38)==0x10&&(r[-1]>>6)==3)||
                        (r[-3]==0xff&&(r[-2]&0x38)==0x10&&(r[-2]>>6)==1)||(r[-6]==0xff&&(r[-5]&0x38)==0x10&&(r[-5]>>6)==2)||
                        (r[-6]==0xff&&r[-5]==0x15);
        if(!call)continue;
        out+=(n?" < ":"")+Hex(v-impl_->base);
        ++n;
    }
    return out;
}

void Msm2Win32::Import(msm2::lifted::Cpu& c,uint32_t slot,uint64_t entryRsp) {
    auto n=impl_->imports.find(slot);
    if(n!=impl_->imports.end()&&!impl_->stopAt.empty()&&n->second==impl_->stopAt) {
        impl_->record(n->second,c,entryRsp);
        impl_->atStop();
    }
    auto it=impl_->bySlot.find(slot);
    if(it==impl_->bySlot.end())
        Stop("import "+(n==impl_->imports.end()?"slot "+Hex(slot):n->second)+" (no handler), call chain "+
             callChain(entryRsp));
    impl_->dispatch(n->second,*it->second,c,entryRsp);
}

static std::string HookName(uint32_t rva) {char b[48];std::snprintf(b,sizeof b,"spider-man2.exe!%x",rva);return b;}
void Msm2Win32::setHook(uint32_t rva,Win32Handler handler) {
    const std::string name=HookName(rva);
    impl_->handlers[name]=std::move(handler);
    if(!impl_->options.native)msm2::lifted::Program().SetHook(rva);
    else {
        // jmp [rip+0]; the hook's thunk (14 bytes over the entry)
        uint8_t* at=image_.base()+rva;
        const uint64_t thunk=impl_->thunkFor(name);
        at[0]=0xff;at[1]=0x25;Write<uint32_t>(at+2,0);Write<uint64_t>(at+6,thunk);
    }
}
void Msm2Win32::Hook(msm2::lifted::Cpu& c,uint32_t rva,uint64_t entryRsp) {
    const std::string name=HookName(rva);
    auto h=impl_->handlers.find(name);
    if(h==impl_->handlers.end())Stop("hooked function "+Hex(rva)+" without a handler");
    impl_->dispatch(name,h->second,c,entryRsp);
}
bool Msm2Win32::Foreign(msm2::lifted::Cpu& c,uint64_t site,uint64_t address) {
    {
        std::unique_lock<std::mutex> lock(impl_->thunkMutex);
        auto it=impl_->thunkName.find(address);
        if(it!=impl_->thunkName.end()) {
            const std::string name=it->second;
            lock.unlock();
            auto h=impl_->handlers.find(name);
            if(h==impl_->handlers.end())Stop("a call of "+name+" ("+Hex(address)+", resolved by GetProcAddress; no handler) at "+Hex(site)+
                                             ", call chain "+callChain(c.g[4]));
            impl_->dispatch(name,h->second,c,c.g[4]);
            return true;
        }
    }
    if(PeModule* dll=peModuleAt(address)) {dll->library->Call(c,uint32_t(address-dll->base));return true;}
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
uint64_t Msm2Win32::Rdtsc() {return impl_->process.deterministic()?(impl_->tsc+=0x1000):__rdtsc();}
void Msm2Win32::BadTarget(uint64_t site,uint64_t address) {
    Stop("an indirect call at "+Hex(site)+" to module address "+Hex(address-impl_->base)+", not in the translation");
}
}  // namespace tse
