// Modules of the MSM2 program platform: the program's own module, the DLLs loaded as Windows code (win32_dll.cpp),
// and the DLLs it loads by name. A DLL this host implements is a pseudo module whose exports are the platform's (D3D12/DXGI: claude-d3d's Microsoft x64 entry
// points over vkd3d-proton/DXVK; others: handlers by name). Any other DLL does not load (ERROR_MOD_NOT_FOUND), as a
// Windows DLL cannot on this host.
#include "win32.h"
#include "../game/msm2_module_image.h"
#include "tse/d3d12_msabi.h"
#include "tse/d3d12_recorder.h"
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace tse {
namespace {
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::string Lower(std::string s) {for(char& ch:s)if(ch>='A'&&ch<='Z')ch=char(ch-'A'+'a');return s;}
std::string NarrowAt(uint64_t p) {std::string s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p)s+=ch;return s;}
std::string WideAsciiAt(uint64_t p) {
    std::string s;if(!p)return s;
    for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2) {if(ch>=0x80)Stop("a non-ASCII module name");s+=char(ch);}
    return s;
}
// The DLL's file name, lower case, with ".dll" when the name has no extension (LoadLibrary's rule).
std::string ModuleName(std::string name) {
    const size_t slash=name.find_last_of("\\/");
    if(slash!=std::string::npos)name=name.substr(slash+1);
    name=Lower(name);
    if(name.find('.')==std::string::npos)name+=".dll";
    return name;
}
constexpr uint64_t kModuleBase=0x7ffd00000000ull;
struct Modules {
    std::mutex mutex;
    std::map<std::string,uint64_t> handles;
    std::map<uint64_t,std::string> names;
    std::unique_ptr<d3d12::Recorder> recorder;
};
Modules& TheModules() {static Modules m;return m;}
// The DLLs this host provides: Windows' own (as Wine's builtins; their functions are the platform's handlers, a
// function without one stops the program when called) and D3D12/DXGI (claude-d3d's provider). Anything else, e.g.
// the vendor upscaler and frame generation DLLs in the install (nvngx_*, libxess, amd_fidelityfx_dx12, sl.*), does not
// load on this host: LoadLibrary fails with ERROR_MOD_NOT_FOUND, the answer the program gets for an unsupported
// feature (coordinator 2026-10-05, decision 3).
bool Provided(const std::string& name) {
    static const char* system[]={"kernel32.dll","kernelbase.dll","ntdll.dll","user32.dll","gdi32.dll","advapi32.dll",
        "shell32.dll","shlwapi.dll","ole32.dll","oleaut32.dll","combase.dll","winmm.dll","ws2_32.dll","dbghelp.dll",
        "version.dll","setupapi.dll","hid.dll","iphlpapi.dll","winhttp.dll","bcrypt.dll","crypt32.dll","uxtheme.dll",
        "dwmapi.dll","powrprof.dll","xinput1_4.dll","d3d12.dll","dxgi.dll",
        "ucrtbase.dll","vcruntime140.dll",  // the C runtime: handlers (the api-ms-win-crt-* sets forward to ucrtbase)
        "steam_api64.dll"};  // Steam: a platform service (win32_steam.cpp)
    for(const char* s:system)if(name==s)return true;
    return false;
}
// The program's events and semaphores for the D3D12/DXGI passthrough (tse/d3d12_msabi.h).
class ProgramEvents final : public d3d12::PlatformEvents {
public:
    explicit ProgramEvents(Msm2Win32& w):win(w) {}
    void set(void* event) override {win.objects().set(uint64_t(uintptr_t(event)));}
    void* createSemaphore(long maximum) override {
        Win32Objects::Object o{Win32Objects::Object::Kind::Semaphore};o.count=0;o.maximum=maximum;
        return reinterpret_cast<void*>(uintptr_t(win.objects().add(std::move(o))));
    }
    void release(void* semaphore) override {win.objects().release(uint64_t(uintptr_t(semaphore)),1,nullptr);}
private:
    Msm2Win32& win;
};
d3d12::PlatformEvents& D3d12Events(Msm2Win32& w) {static ProgramEvents events(w);return events;}
// Wine's apiset schema (dlls/apisetschema): the API set names the program loads by name, to their host DLLs.
std::string ApiSetHost(const std::string& name) {
    if(name=="api-ms-win-core-winrt-l1-1-0.dll")return "combase.dll";
    return name;
}
uint64_t Load(Win32Call& c,const std::string& requested) {
    const std::string name=ApiSetHost(ModuleName(requested));
    if(Msm2Win32::PeModule* dll=c.win.peModule(name))return dll->base;
    if(!Provided(name)) {c.win.setLastError(126);return 0;}
    Modules& m=TheModules();
    std::lock_guard<std::mutex> lock(m.mutex);
    auto it=m.handles.find(name);
    if(it!=m.handles.end())return it->second;
    const uint64_t handle=kModuleBase+0x10000*m.handles.size();
    m.handles.emplace(name,handle);m.names.emplace(handle,name);
    if((name=="d3d12.dll"||name=="dxgi.dll")&&c.win.options().recordD3D12&&!m.recorder)
        m.recorder=std::make_unique<d3d12::Recorder>(d3d12::Host(),d3d12::MsAbiVtables());
    return handle;
}
}  // namespace

void RegisterWin32Modules(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    K("LoadLibraryW",[](Win32Call& c){c.ret(Load(c,WideAsciiAt(c.arg(0))));});
    K("LoadLibraryA",[](Win32Call& c){c.ret(Load(c,NarrowAt(c.arg(0))));});
    K("LoadLibraryExW",[](Win32Call& c){c.ret(Load(c,WideAsciiAt(c.arg(0))));});
    K("FreeLibrary",[](Win32Call& c){c.ret(1);});
    auto handle=[](Win32Call& c,const std::string& requested) {
        const std::string name=ModuleName(requested);
        if(name=="spider-man2.exe") {c.ret(c.win.moduleBase());return;}
        if(Msm2Win32::PeModule* dll=c.win.peModule(name)) {c.ret(dll->base);return;}
        if(!Provided(name)) {c.win.setLastError(126);c.ret(0);return;}
        c.ret(Load(c,name));};
    K("GetModuleHandleW",[handle](Win32Call& c){if(!c.arg(0)) {c.ret(c.win.moduleBase());return;}handle(c,WideAsciiAt(c.arg(0)));});
    K("GetModuleHandleA",[handle](Win32Call& c){if(!c.arg(0)) {c.ret(c.win.moduleBase());return;}handle(c,NarrowAt(c.arg(0)));});
    K("GetModuleHandleExW",[](Win32Call& c){
        const uint32_t flags=uint32_t(c.arg(0));
        if(flags&4) {  // GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS
            const uint64_t a=c.arg(1);
            if(a>=c.win.moduleBase()&&a-c.win.moduleBase()<c.win.image().bytes()) {Wr<uint64_t>(c.arg(2),c.win.moduleBase());c.ret(1);return;}
            if(Msm2Win32::PeModule* dll=c.win.peModuleAt(a)) {Wr<uint64_t>(c.arg(2),dll->base);c.ret(1);return;}
            Stop("GetModuleHandleExW from an address outside the modules");
        }
        if(!c.arg(1)) {Wr<uint64_t>(c.arg(2),c.win.moduleBase());c.ret(1);return;}
        const std::string name=ModuleName(WideAsciiAt(c.arg(1)));
        if(name=="spider-man2.exe") {Wr<uint64_t>(c.arg(2),c.win.moduleBase());c.ret(1);return;}
        if(Msm2Win32::PeModule* dll=c.win.peModule(name)) {Wr<uint64_t>(c.arg(2),dll->base);c.ret(1);return;}
        if(!Provided(name)) {Wr<uint64_t>(c.arg(2),0);c.win.setLastError(126);c.ret(0);return;}
        Wr<uint64_t>(c.arg(2),Load(c,name));c.ret(1);});
    K("GetProcAddress",[](Win32Call& c){
        const uint64_t module=c.arg(0);
        if(c.arg(1)<0x10000)Stop("GetProcAddress by ordinal");
        const std::string symbol=NarrowAt(c.arg(1));
        if(!module||module==c.win.moduleBase()) {  // the exe (a null handle is the process's main module)
            const uint8_t* m=c.win.image().base();
            const uint32_t nt=Rd<uint32_t>(uint64_t(uintptr_t(m))+0x3c);
            const uint64_t opt=uint64_t(uintptr_t(m))+nt+24;
            const uint32_t rva=Rd<uint32_t>(opt+112),size=Rd<uint32_t>(opt+116);
            if(size) {
                const uint64_t e=uint64_t(uintptr_t(m))+rva;
                const uint32_t count=Rd<uint32_t>(e+24),functions=Rd<uint32_t>(e+28),names=Rd<uint32_t>(e+32),ordinals=Rd<uint32_t>(e+36);
                for(uint32_t i=0;i<count;++i) {
                    if(symbol!=reinterpret_cast<const char*>(m+Rd<uint32_t>(uint64_t(uintptr_t(m))+names+4*i)))continue;
                    const uint32_t target=Rd<uint32_t>(uint64_t(uintptr_t(m))+functions+4*Rd<uint16_t>(uint64_t(uintptr_t(m))+ordinals+2*i));
                    if(target>=rva&&target<rva+size)Stop("a forwarded export of the program: "+symbol);
                    c.ret(c.win.moduleBase()+target);return;
                }
            }
            c.win.setLastError(127);c.ret(0);return;
        }
        if(Msm2Win32::PeModule* dll=c.win.peModuleAt(module)) {
            if(dll->base!=module)Stop("GetProcAddress on an address inside "+dll->name);
            auto f=dll->forwards.find(symbol);
            const uint64_t address=f!=dll->forwards.end()?c.win.thunk(f->second):dll->exportAddress(symbol);
            if(!address)c.win.setLastError(127);
            c.ret(address);return;
        }
        Modules& m=TheModules();
        std::string name;
        {std::lock_guard<std::mutex> lock(m.mutex);auto it=m.names.find(module);if(it!=m.names.end())name=it->second;}
        if(name=="d3d12.dll"||name=="dxgi.dll") {
            const void* f=c.win.options().recordD3D12?d3d12::MsAbiExport(symbol.c_str())
                                                      :d3d12::MsAbiPassthrough(symbol.c_str(),D3d12Events(c.win));
            if(!f) {c.win.setLastError(127);c.ret(0);return;}
            c.ret(uint64_t(uintptr_t(f)));return;
        }
        if(name.empty())Stop("GetProcAddress("+symbol+") on module handle "+std::to_string(module));
        c.ret(c.win.thunk(name+"!"+symbol));});
}
}  // namespace tse
