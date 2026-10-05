// Modules of the MSM2 program platform: the program's own module, and the DLLs it loads by name. A DLL this host
// implements is a pseudo module whose exports are the platform's (D3D12/DXGI: claude-d3d's Microsoft x64 entry
// points over vkd3d-proton/DXVK; others: handlers by name). Any other DLL does not load (ERROR_MOD_NOT_FOUND), as a
// Windows DLL cannot on this host.
#include "win32.h"
#include "tse/d3d12_recorder.h"
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace tse {
namespace {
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
// The DLLs this host provides.
bool Provided(const std::string& name) {return name=="d3d12.dll"||name=="dxgi.dll";}
uint64_t Load(Win32Call& c,const std::string& requested) {
    const std::string name=ModuleName(requested);
    if(!Provided(name)) {c.win.setLastError(126);return 0;}
    Modules& m=TheModules();
    std::lock_guard<std::mutex> lock(m.mutex);
    auto it=m.handles.find(name);
    if(it!=m.handles.end())return it->second;
    const uint64_t handle=kModuleBase+0x10000*m.handles.size();
    m.handles.emplace(name,handle);m.names.emplace(handle,name);
    if((name=="d3d12.dll"||name=="dxgi.dll")&&!m.recorder)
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
    K("GetProcAddress",[](Win32Call& c){
        const uint64_t module=c.arg(0);
        if(c.arg(1)<0x10000)Stop("GetProcAddress by ordinal");
        const std::string symbol=NarrowAt(c.arg(1));
        if(module==c.win.moduleBase())Stop("GetProcAddress of the program's own export "+symbol);
        Modules& m=TheModules();
        std::string name;
        {std::lock_guard<std::mutex> lock(m.mutex);auto it=m.names.find(module);if(it!=m.names.end())name=it->second;}
        if(name=="d3d12.dll"||name=="dxgi.dll") {
            const void* f=d3d12::MsAbiExport(symbol.c_str());
            if(!f) {c.win.setLastError(127);c.ret(0);return;}
            c.ret(uint64_t(uintptr_t(f)));return;
        }
        if(name.empty())Stop("GetProcAddress("+symbol+") on module handle "+std::to_string(module));
        c.ret(c.win.thunk(name+"!"+symbol));});
}
}  // namespace tse
