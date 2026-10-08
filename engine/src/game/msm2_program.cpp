#include <cstring>
#include <cstdio>
#include "msm2_program.h"
#include "msm2_process.h"
#include "../msm2/win32.h"
#include <exception>
#include <cstdlib>
#include <filesystem>
#include <stdexcept>
#include <sys/mman.h>
#include <system_error>
#include <ucontext.h>

namespace tse {
namespace {
constexpr uint32_t kEngineInitPhase=0x373cb0;   // application vf1 (35070e0 -> 2af6060 -> engine init 2a6b420, then the
                                                 // game's own init), called by the runner at 322e9c7
constexpr uint64_t kHostStack=uint64_t(1)<<30;  // the program's host stack (translated frames): reserved, not committed
}  // namespace

struct Msm2Program::Impl {
    Msm2Process& process;
    std::unique_ptr<Msm2Win32> win;
    ucontext_t game{},program{};
    void* stack=nullptr;
    enum class State {Created,Running,Parked,Ended} state=State::Created;
    uint64_t parkedRsp=0;   // the engine-init phase hook's entry rsp: the lowest live frame of the parked program
    uint64_t application=0; // the phase's rcx
    uint32_t exitCode=0;
    std::exception_ptr failure;

    Impl(Msm2Process& p,PlatformSync& sync,Win32Registry& registry,NativeXInputServices& gamepads,const std::string& gameDir,
         const std::string& driveRoot,const std::u16string& arguments):process(p) {
        // The module path as the shipped game sees it under the user's Proton prefix, whose X: drive is $HOME
        // (dosdevices/x: -> /home/<user>): the install relative to $HOME on X: ("Working directory: X:\Games\MSM2"
        // in its log). The command line as Windows passes it: the quoted module path, then the arguments.
        const std::string install=std::filesystem::canonical(gameDir).string(),home=std::getenv("HOME");
        if(install.rfind(home+"/",0)!=0)throw std::runtime_error("MSM2 program: the install outside $HOME (the X: drive)");
        std::string path="X:";
        for(char ch:install.substr(home.size()))path+=ch=='/'?'\\':ch;
        path+="\\Spider-Man2.exe";
        std::u16string line=u"\""+std::u16string(path.begin(),path.end())+u"\"";
        if(!arguments.empty())line+=u" "+arguments;
        win=std::make_unique<Msm2Win32>(p,sync,path,line,Msm2Win32::Options{});
        // the user's folders a Wine prefix has from its creation (wineboot), as the Proton prefix the shipped game
        // runs in
        for(const char* folder:{"AppData/Local","AppData/Local/Temp","AppData/LocalLow","AppData/Roaming","Contacts","Desktop","Documents",
                                "Downloads","Favorites","Links","Music","Pictures","Saved Games","Searches","Videos"})
            std::filesystem::create_directories(driveRoot+"/drive_c/users/steamuser/"+folder);
        std::filesystem::create_directories(driveRoot+"/drive_c/ProgramData");  // wineboot's C:\ProgramData
        win->setDriveRoot(driveRoot,std::filesystem::canonical(gameDir).string());
        win->setRegistry(registry);
        win->setGamepads(gamepads);
        // Out of scope (crash reporting, UI, movies), not run: each skip and the evidence that the required path
        // reads nothing it writes is in docs/log/claude-standalone.md.
        // NxExceptions vf1 31ab770 (crash handling install, from graphics PreInit 317c7e9): the Sony crash reporter
        // (31ab7e0 -> crs_start_handler), the process's fault handlers (AddVectoredExceptionHandler 31adac0,
        // SetUnhandledExceptionFilter 31adaa0, _set_invalid_parameter_handler 31ac020, _set_purecall_handler
        // 31ac490, set_terminate 31ada90) and its installed byte +38, which no other NxExceptions method reads.
        win->setHook(0x31ab770,[](Win32Call&){});
        // Coherent UI (decision 2: not translated): the static initializers 348950, 3489c0, 3489f0, 348a20 and
        // 348a50 construct cohtml objects (cohtml.WindowsDesktop.dll constructors) into c2a63a0..c2a6640 and register
        // their destructors 5292dd0..5292e10 with atexit; that storage is read only by the COGUI init 4368080 and
        // those destructors.
        for(uint32_t rva:{0x348950u,0x3489c0u,0x3489f0u,0x348a20u,0x348a50u})win->setHook(rva,[](Win32Call&){});
        // The Nixxes launcher (UI; the user's ShowLauncher=1): Launcher vf3 31c4fc0 (vtable 8391f60, called from
        // graphics init 317a0c6) opens a GDI window and runs its message loop until a button sets the result through
        // vf10 31c4fb0. The buttons (376820): 0 Play -> result 2, 1 -> 31c47c0, 2 -> 31c4840, 3 Quit -> result 3;
        // the checkbox 31c50d0 toggles the caller's byte (r8). Answered as Play pressed at once: result 2, the byte
        // and the settings (rdx) unchanged, which is what the window returns then (the window and fonts it creates
        // in 31c3fe0 are destroyed by 31c3db0 before it returns). A launcher without its game interface (+18) logs and
        // returns 1 instead; that case stops.
        win->setHook(0x31c4fc0,[](Win32Call& c) {
            uint64_t game;std::memcpy(&game,reinterpret_cast<const void*>(c.arg(0)+0x18),8);
            if(!game)throw std::runtime_error("MSM2 program: the launcher without its game interface");
            c.ret(2);
        });
        // The module prefetch thread (NxModulePrefetchImpl 31e3dd0; "Initializing module prefetch thread"): every
        // second it enumerates the process's modules (OpenProcess, K32EnumProcessModules, K32GetModuleBaseNameA)
        // and, for the ones on its list (v8, mmdevapi, cohtml.windowsdesktop, renoircore.windowsdesktop,
        // xinput1_4), calls PrefetchVirtualMemory over their images in 1 MiB steps, adding the bytes to +0x40, which
        // only the shutdown log ("Shutting down module prefetch thread - %d MiB was prefetched") reads. A
        // performance hint (decision 2): answered as the loop with nothing to prefetch, waiting on its event +0x20
        // for a second until the stop byte +9 is set.
        win->setHook(0x31e3dd0,[](Win32Call& c) {
            const uint64_t self=c.arg(0);
            for(;;) {
                uint8_t stop;std::memcpy(&stop,reinterpret_cast<const void*>(self+9),1);
                if(stop)return;
                uint64_t event;std::memcpy(&event,reinterpret_cast<const void*>(self+0x20),8);
                c.win.objects().wait(&event,1,false,1000,c.win.threadId());
            }
        });
        // Never run (scope decision 2026-10-05): MSM2's top-level engine init 2a6b420, the users system's initialiser
        // 2dba720, the Steam call 372330, the PSN PC SDK 43a4f00/43a5fb0 and the Steam module 450d730/450d9f0 (they
        // lead into the protected layer). Reaching one stops the program. 372770 (the Steam apps interface) is reached
        // by the language query 3074b00 in pre-init (call chain 3074b14 < 3507b31 < 2a6bf8b < ... < 322dfca), answered by
        // the platform's Steam boundary (win32_steam.cpp); open with the coordinator.
        for(uint32_t rva:{0x2a6b420u,0x2dba720u,0x372330u,0x43a4f00u,0x43a5fb0u,0x450d730u,0x450d9f0u})
            win->setHook(rva,[rva](Win32Call& c) {
                // The distribution platform query 372330 at d10dd1 (d10d70, reached in the loading mode through d1becf):
                // answered without running it, with the shipped game's answer 1 (Steam; 2dba720's esi). The site only
                // tests the answer for 2, so 1 and the static stub's 0 give the same flag (+219).
                uint64_t ret;std::memcpy(&ret,reinterpret_cast<const void*>(c.entryRsp),8);
                if(rva==0x372330u&&ret==c.win.moduleBase()+0xd10dd6) {c.ret(1);return;}
                char b[96];std::snprintf(b,sizeof b,"MSM2 program: %x is reached; it is never run (scope decision)",rva);
                throw std::runtime_error(b+(", call chain "+c.win.callChain(c.entryRsp)));
            });
        // The analytics event builder 30ce650(client, event, ...) (callers 2a2c277, 2a2e398, 2a2e4ac, 2a2e561, 2a344b3;
        // "event_type", "steam:%s" through ISteamApps::GetAppOwner 372690, POST "events") is left out (coordinator
        // decision 2026-10-06: offline telemetry, no gameplay effect; GetAppOwner is an ownership query, never
        // answered): it returns 0, its own answer for an event it does not record. Known difference.
        win->setHook(0x30ce650,[](Win32Call& c){c.ret(0);});
        // WinMain 372ef0(hInstance, hPrevInstance, lpCmdLine, nShowCmd), run by the Game in WinMain's order without its
        // Steam startup (decision 2026-10-05): the platform object's vf20 at 3731ee (the Steam backend's Init 32001f0,
        // given the Steam AppID and the steam_api64 function table built at 373054..373118, which only it takes) is left
        // out, and with it the table. Its locals (the startup config 371950 at rbp+10, the narrow command line) live in
        // a frame below WinMain's entry stack; the module's calls run below that frame.
        win->setHook(0x372ef0,[this](Win32Call& c){WinMain(c);});
        // The engine-init phase: the program parks; the Game runs the engine-init subsystems it needs (Msm2EngineInit).
        // MSM2's top-level engine init 2a6b420 itself is not run (its PSN PC SDK step leads into the protected layer).
        win->setHook(kEngineInitPhase,[this](Win32Call& c) {
            if(state!=State::Running)throw std::logic_error("MSM2 program: the engine-init phase entered twice");
            parkedRsp=c.entryRsp;
            application=c.arg(0);
            state=State::Parked;
            swapcontext(&program,&game);
            throw std::logic_error("MSM2 program: the parked engine-init phase resumed");
        });
    }
    ~Impl() {if(stack)munmap(stack,kHostStack);}
    void WinMain(Win32Call& c) {
        const uint64_t base=win->moduleBase(),hInstance=c.arg(0),hPrevInstance=c.arg(1),commandLine=c.arg(2),show=c.arg(3);
        const uint64_t frame=(c.entryRsp-0x1000)&~0xfull,config=frame+0x100,narrow=frame+0x400,listener=frame+0x440;
        auto at=[&](uint64_t address,std::initializer_list<uint64_t> args){return c.win.callback(frame,address,args);};
        auto call=[&](uint32_t rva,std::initializer_list<uint64_t> args){return at(base+rva,args);};
        auto method=[&](uint64_t object,uint32_t slot,std::initializer_list<uint64_t> args){return at(Rd(Rd(object)+slot),args);};
        auto import=[&](const char* name,std::initializer_list<uint64_t> args) {
            msm2::lifted::Cpu cpu{};const int regs[4]={1,2,8,9};int k=0;
            for(uint64_t a:args)cpu.g[regs[k++]]=a;
            c.win.callHandler(name,cpu,frame-8);
            return cpu.g[0];
        };
        call(0x371950,{config});
        call(0x372d50,{config+0x28,base+0x52f4738,0x2e});  // "Software\Insomniac Games\Marvel's Spider-Man 2"
        std::memcpy(reinterpret_cast<void*>(config+0x88),"\x90\x74\x28\x00",4);  // 0x287490: the Steam AppID
        // the wide L"Insomniac Games\Marvel's Spider-Man 2" (0x25 characters) into config+48 (empty, capacity 7):
        // WinMain's inline growth to capacity 0x27 through 372ce0, the 0x4a bytes of 52f4770 and the terminator
        const uint64_t key=call(0x372ce0,{config+0x48,0x28});
        std::memcpy(reinterpret_cast<void*>(key),reinterpret_cast<const void*>(base+0x52f4770),0x4a);
        Wr(key+0x4a,uint16_t(0));
        Wr(config+0x48,key);Wr(config+0x58,uint64_t(0x25));Wr(config+0x60,uint64_t(0x27));
        call(0x3175880,{0});  // the Nixxes platform objects
        const uint64_t platform=call(0x3176070,{});
        uint64_t length=0;
        while(Rd16(commandLine+2*length))++length;
        call(0x320de10,{narrow,commandLine,length,~0ull});  // the command line, narrowed
        const uint64_t capacity=Rd(narrow+0x18);
        method(platform,0x18,{platform,capacity>=0x10?Rd(narrow):narrow});
        if(capacity>=0x10) {  // the string's buffer freed as WinMain's inline destructor does
            uint64_t buffer=Rd(narrow);
            if(capacity+1>=0x1000)buffer=Rd(buffer-8);
            call(0x50672ac,{buffer});
        }
        Wr(listener,base+0x52f4640);
        method(platform,0x10,{platform,listener});
        // left out: platform vf20 (the Steam startup)
        call(0x372d50,{config+0x1a8,base+0x52f47c0,0x94});  // the crash reporter's upload URL
        // vf28 (3200a60: the platform's byte +114): when set, WinMain asks Steam whether app 0x28af46 is owned (ISteamApps
        // vf30, BIsSubscribedApp) to pick the other upload URL; ownership is never asked (coordinator ruling)
        if(uint8_t(method(platform,0x28,{platform})))
            throw std::runtime_error("MSM2 program: WinMain's Steam ownership query (platform +114 set) is reached");
        import("kernel32.dll!SetThreadPriority",{import("kernel32.dll!GetCurrentThread",{}),2});  // THREAD_PRIORITY_HIGHEST
        const uint64_t code=at(base+0x322dfa0,{base+0x52f48e8,base+0x373980,base+0xac3b7c0,hInstance,hPrevInstance,commandLine,
                                              show,config});  // the NxApp runner
        call(0x371f60,{config});
        c.ret(uint32_t(code));
    }
    static uint64_t Rd(uint64_t p) {uint64_t v;std::memcpy(&v,reinterpret_cast<const void*>(p),8);return v;}
    static uint16_t Rd16(uint64_t p) {uint16_t v;std::memcpy(&v,reinterpret_cast<const void*>(p),2);return v;}
    template<class T> static void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
    static void Body(int hi,int lo) {
        Impl& self=*reinterpret_cast<Impl*>((uintptr_t(uint32_t(hi))<<32)|uintptr_t(uint32_t(lo)));
        try {self.exitCode=self.win->run();}
        catch(...) {self.failure=std::current_exception();}
        self.state=State::Ended;
        swapcontext(&self.program,&self.game);
    }
    void resume() {
        if(swapcontext(&game,&program))throw std::system_error(errno,std::generic_category(),"MSM2 program context");
        if(failure)std::rethrow_exception(std::exchange(failure,nullptr));
    }
};

Msm2Program::Msm2Program(Msm2Process& process,PlatformSync& sync,Win32Registry& registry,NativeXInputServices& gamepads,
                         const std::string& gameDir,const std::string& driveRoot,const std::u16string& arguments)
    :impl_(std::make_unique<Impl>(process,sync,registry,gamepads,gameDir,driveRoot,arguments)) {}
Msm2Program::~Msm2Program()=default;
Msm2Win32& Msm2Program::win32() {return *impl_->win;}
uint64_t Msm2Program::callerFrame() const {
    if(impl_->state!=Impl::State::Parked)throw std::logic_error("MSM2 program caller frame outside the parked engine-init phase");
    // call(): the callee's entry rsp is below (parkedRsp-0x200)&~0xf, its stack arguments end below parkedRsp-0x160
    return (impl_->parkedRsp-0x100)&~0xfull;
}
uint64_t Msm2Program::moduleBase() const {return impl_->win->moduleBase();}
uint64_t Msm2Program::application() const {return impl_->application;}

void Msm2Program::start() {
    Impl& i=*impl_;
    if(i.state!=Impl::State::Created)throw std::logic_error("MSM2 program started twice");
    i.stack=mmap(nullptr,kHostStack,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
    if(i.stack==MAP_FAILED)throw std::system_error(errno,std::generic_category(),"MSM2 program host stack");
    getcontext(&i.program);
    i.program.uc_stack.ss_sp=i.stack;
    i.program.uc_stack.ss_size=kHostStack;
    i.program.uc_link=nullptr;
    const uintptr_t self=uintptr_t(&i);
    makecontext(&i.program,reinterpret_cast<void(*)()>(&Impl::Body),2,int(uint32_t(self>>32)),int(uint32_t(self)));
    i.state=Impl::State::Running;
    i.resume();
    if(i.state==Impl::State::Ended)throw std::runtime_error("MSM2 program ended (exit code "+std::to_string(i.exitCode)+
                                                            ") before the engine-init phase");
}

uint64_t Msm2Program::call(uint32_t rva,std::initializer_list<uint64_t> args) {
    const uint64_t xmm[4]={0,0,0,0};
    uint64_t xmm0;
    return call(rva,args,xmm,&xmm0);
}
uint64_t Msm2Program::call(uint32_t rva,std::initializer_list<uint64_t> args,const uint64_t (&xmm)[4],uint64_t* xmm0) {
    Impl& i=*impl_;
    if(i.state!=Impl::State::Parked)throw std::logic_error("MSM2 program call outside the parked engine-init phase");
    // below the parked program's frames: the platform never nests Game calls
    return i.win->callback(i.parkedRsp,i.win->moduleBase()+rva,args,xmm,xmm0);
}
}  // namespace tse
