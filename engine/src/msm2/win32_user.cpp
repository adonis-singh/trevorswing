// Windows, displays and messages of the MSM2 program platform (user32), on SDL3: an HWND is the SDL_Window* (the
// D3D12/DXGI provider's window convention), window procedures are module code called back on the window's thread,
// and SDL events become the thread's window messages.
#include <cstdlib>
#include "win32.h"
#include <SDL3/SDL.h>
#include <vulkan/vulkan.h>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include <algorithm>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
std::once_flag videoOnce;
void Video() {
    std::call_once(videoOnce,[]{
        if(!SDL_InitSubSystem(SDL_INIT_VIDEO))Stop(std::string("SDL video: ")+SDL_GetError());
    });
}
// The primary display's desktop mode in physical pixels (the game is per-monitor DPI aware).
void PrimarySize(int& w,int& h,float& rate) {
    Video();
    const SDL_DisplayMode* mode=SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if(!mode)Stop(std::string("SDL display mode: ")+SDL_GetError());
    w=int(std::lround(mode->w*mode->pixel_density));h=int(std::lround(mode->h*mode->pixel_density));rate=mode->refresh_rate;
}
// Monitors: an HMONITOR is the SDL_DisplayID (the D3D12/DXGI provider's convention, DXVK's toHmonitor); a monitor's
// rectangle is SDL's display bounds, as the provider reports it; its device name \\.\DISPLAY<id>.
std::vector<SDL_DisplayID> Displays() {
    Video();
    int n=0;
    SDL_DisplayID* d=SDL_GetDisplays(&n);
    std::vector<SDL_DisplayID> out(d,d+n);
    SDL_free(d);
    return out;
}
void Bounds(SDL_DisplayID id,int32_t r[4],bool usable=false) {
    SDL_Rect b{};
    if(!(usable?SDL_GetDisplayUsableBounds(id,&b):SDL_GetDisplayBounds(id,&b)))Stop(std::string("SDL display bounds: ")+SDL_GetError());
    r[0]=b.x;r[1]=b.y;r[2]=b.x+b.w;r[3]=b.y+b.h;
}
bool IsDisplay(uint64_t monitor) {for(SDL_DisplayID id:Displays())if(id==monitor)return true;return false;}
// The GPU behind the displays as Wine's display driver lists it: the Vulkan physical device (the first discrete one)
// with its name and PCI vendor/device ids; subsystem and revision 0.
struct GpuInfo {std::string name;uint32_t vendor,device;};
const GpuInfo& Gpu() {
    static GpuInfo gpu;static std::once_flag once;
    std::call_once(once,[]{
        VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};app.apiVersion=VK_API_VERSION_1_1;
        VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};info.pApplicationInfo=&app;
        VkInstance instance;
        if(vkCreateInstance(&info,nullptr,&instance)!=VK_SUCCESS)Stop("a Vulkan instance for the display GPU");
        uint32_t n=0;vkEnumeratePhysicalDevices(instance,&n,nullptr);
        std::vector<VkPhysicalDevice> devices(n);vkEnumeratePhysicalDevices(instance,&n,devices.data());
        bool found=false;
        for(VkPhysicalDevice d:devices) {
            VkPhysicalDeviceProperties p;vkGetPhysicalDeviceProperties(d,&p);
            if(p.deviceType!=VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU)continue;
            gpu={p.deviceName,p.vendorID,p.deviceID};found=true;break;
        }
        vkDestroyInstance(instance,nullptr);
        if(!found)Stop("a discrete GPU for the displays");
    });
    return gpu;
}
std::mutex dcMutex;
std::map<uint64_t,uint64_t> dcs;  // device context -> its window (0: the screen)
}  // namespace

// The global atom table (Wine's server atom.c add_atom: names case-insensitive, a new name takes the lowest free slot
// from 0xC000). The shipped game shares Wine's table with the session's other processes (explorer.exe, services), so
// its values there depend on the session; here the program is the table's only user.
uint16_t GlobalAtom(const std::u16string& name) {
    static std::mutex mutex;static std::vector<std::u16string> atoms;
    if(name.empty()||name.size()>255)Stop("a global atom name of length "+std::to_string(name.size()));
    std::u16string upper=name;for(char16_t& ch:upper) {if(ch>=0x80)Stop("a non-ASCII atom name");if(ch>=u'a'&&ch<=u'z')ch=char16_t(ch-32);}
    std::lock_guard<std::mutex> lock(mutex);
    for(size_t i=0;i<atoms.size();++i)if(atoms[i]==upper)return uint16_t(0xC000+i);
    atoms.push_back(upper);
    return uint16_t(0xC000+atoms.size()-1);
}
void RegisterWin32User(std::map<std::string,Win32Handler>& h) {
    auto U=[&](const char* name,Win32Handler f) {h[std::string("user32.dll!")+name]=std::move(f);};
    // DPI: the prefix's LogPixels (0x60 = 96, Wine's default; the manifest declares per-monitor awareness)
    U("GetDpiForSystem",[](Win32Call& c){c.ret(96);});
    U("GetDpiForWindow",[](Win32Call& c){c.ret(96);});
    U("SetProcessDpiAwarenessContext",[](Win32Call& c){c.ret(1);});
    U("GetSystemMetrics",[](Win32Call& c){
        int w,hh;float rate;
        switch(int32_t(c.arg(0))) {
        case 0: PrimarySize(w,hh,rate);c.ret(uint32_t(w));return;   // SM_CXSCREEN
        case 1: PrimarySize(w,hh,rate);c.ret(uint32_t(hh));return;  // SM_CYSCREEN
        case 11: case 12: c.ret(32);return;  // SM_CXICON/SM_CYICON: map_to_dpi(32, system dpi 96)
        case 49: case 50: c.ret(16);return;  // SM_CXSMICON/SM_CYSMICON: map_to_dpi(16, 96) & ~1
        case 80: {Video();int n=0;SDL_free(SDL_GetDisplays(&n));c.ret(uint32_t(n));return;}  // SM_CMONITORS
        case 0x1000: c.ret(0);return;  // SM_REMOTESESSION: get_system_metrics's default
        default: Stop("GetSystemMetrics("+std::to_string(int32_t(c.arg(0)))+")");
        }});
    U("GetDC",[](Win32Call& c){
        if(c.arg(0))Stop("GetDC of a window");
        Win32Objects::Object o{Win32Objects::Object::Kind::Other};
        const uint64_t dc=c.win.objects().add(o);
        std::lock_guard<std::mutex> l(dcMutex);dcs[dc]=c.arg(0);
        c.ret(dc);});
    // GetDeviceCaps of the screen DC as Wine's display driver answers it: resolution = the primary monitor, 32 bpp,
    // 96 dpi, the physical size from the resolution at 96 dpi (MulDiv(res, 254, dpi * 10)).
    h["gdi32.dll!GetDeviceCaps"]=[](Win32Call& c){
        {std::lock_guard<std::mutex> l(dcMutex);if(!dcs.count(c.arg(0))||dcs[c.arg(0)])Stop("GetDeviceCaps of a DC other than the screen's");}
        int32_t r[4];Bounds(SDL_GetPrimaryDisplay(),r);
        const int32_t w=r[2]-r[0],hh=r[3]-r[1];
        auto mulDiv=[](int64_t a,int64_t b,int64_t d){return int32_t((a*b+d/2)/d);};
        switch(int32_t(c.arg(1))) {
        case 4: c.ret(uint32_t(mulDiv(w,254,960)));return;   // HORZSIZE (mm)
        case 6: c.ret(uint32_t(mulDiv(hh,254,960)));return;  // VERTSIZE
        case 8: case 118: c.ret(uint32_t(w));return;        // HORZRES, DESKTOPHORZRES
        case 10: case 117: c.ret(uint32_t(hh));return;      // VERTRES, DESKTOPVERTRES
        case 12: c.ret(32);return;                          // BITSPIXEL
        case 14: c.ret(1);return;                           // PLANES
        case 88: case 90: c.ret(96);return;                 // LOGPIXELSX/Y
        default: Stop("GetDeviceCaps("+std::to_string(int32_t(c.arg(1)))+")");
        }};
    U("ReleaseDC",[](Win32Call& c){
        std::lock_guard<std::mutex> l(dcMutex);
        if(!dcs.erase(c.arg(1))) {c.ret(0);return;}
        c.win.objects().close(c.arg(1));c.ret(1);});
    // EnumDisplayMonitors(dc, clip, procedure, data): procedure(monitor, dc, rectangle, data) for each monitor whose
    // rectangle meets the clip (and the screen DC), with that intersection; stops when it returns 0.
    U("EnumDisplayMonitors",[](Win32Call& c){
        if(c.arg(0)) {std::lock_guard<std::mutex> l(dcMutex);if(!dcs.count(c.arg(0))||dcs[c.arg(0)])Stop("EnumDisplayMonitors on a window's DC");}
        const uint64_t rect=c.win.hostAlloc(16,16);
        for(SDL_DisplayID id:Displays()) {
            int32_t r[4];Bounds(id,r);
            if(c.arg(1)) {
                const uint64_t k=c.arg(1);
                r[0]=std::max(r[0],Rd<int32_t>(k));r[1]=std::max(r[1],Rd<int32_t>(k+4));
                r[2]=std::min(r[2],Rd<int32_t>(k+8));r[3]=std::min(r[3],Rd<int32_t>(k+12));
                if(r[0]>=r[2]||r[1]>=r[3])continue;
            }
            std::memcpy(reinterpret_cast<void*>(rect),r,16);
            if(!uint32_t(c.win.callback(c.entryRsp,c.arg(2),{uint64_t(id),c.arg(0),rect,c.arg(3)})))break;
        }
        c.win.hostFree(rect);
        c.ret(1);});
    // GetMonitorInfoW(monitor, MONITORINFO{cbSize, rcMonitor, rcWork, dwFlags[, szDevice[32]]})
    U("GetMonitorInfoW",[](Win32Call& c){
        const uint64_t m=c.arg(0),info=c.arg(1);
        const uint32_t size=Rd<uint32_t>(info);
        if(!IsDisplay(m)||(size!=40&&size!=104)) {c.win.setLastError(1461);c.ret(0);return;}  // ERROR_INVALID_MONITOR_HANDLE
        int32_t r[4];Bounds(SDL_DisplayID(m),r);std::memcpy(reinterpret_cast<void*>(info+4),r,16);
        Bounds(SDL_DisplayID(m),r,true);std::memcpy(reinterpret_cast<void*>(info+20),r,16);
        Wr<uint32_t>(info+36,SDL_DisplayID(m)==SDL_GetPrimaryDisplay()?1:0);
        if(size==104) {
            const std::string name="\\\\.\\DISPLAY"+std::to_string(m);
            for(size_t i=0;i<32;++i)Wr<char16_t>(info+40+2*i,i<name.size()?char16_t(name[i]):0);
        }
        c.ret(1);});
    // EnumDisplayDevicesW(device, index, DISPLAY_DEVICEW{cb, DeviceName[32], DeviceString[128], StateFlags,
    // DeviceID[128], DeviceKey[128]}, flags) as Wine's win32u: the monitors of source \\.\DISPLAY<n> (SDL's n-th
    // display, one monitor each). The monitor has no EDID monitor id (gamescope's headless output, as the shipped game
    // ran), so its id is Default_Monitor.
    U("EnumDisplayDevicesW",[](Win32Call& c){
        const uint64_t info=c.arg(2);
        const uint32_t cb=info?Rd<uint32_t>(info):0;
        if(!cb) {c.ret(0);return;}
        std::u16string device;
        if(c.arg(0))for(uint64_t q=c.arg(0);Rd<char16_t>(q);q+=2)device+=Rd<char16_t>(q);
        auto put=[&](uint64_t offset,uint64_t chars,const std::string& text) {
            if(cb<offset+2*chars)return;
            for(uint64_t i=0;i<chars;++i)Wr<char16_t>(info+offset+2*i,i<text.size()?char16_t(uint8_t(text[i])):0);
        };
        char b[260];
        const auto displays=Displays();
        if(device.empty()) {
            // the sources: \\.\DISPLAY<index + 1>, the GPU's name, attached to the desktop (+ primary for the
            // primary display), the GPU's PCI id, and the source's key under the GPU's video GUID (Wine makes that
            // GUID for a volatile key, new in each session: a fixed one here)
            const uint32_t index=uint32_t(c.arg(1));
            if(index>=displays.size()) {c.ret(0);return;}
            const GpuInfo& g=Gpu();
            std::snprintf(b,sizeof b,"\\\\.\\DISPLAY%u",index+1);put(4,32,b);
            put(68,128,g.name);
            if(cb>=328)Wr<uint32_t>(info+324,1|(displays[index]==SDL_GetPrimaryDisplay()?4:0));
            if(uint32_t(c.arg(3))&1)b[0]=0;
            else std::snprintf(b,sizeof b,"PCI\\VEN_%04X&DEV_%04X&SUBSYS_%08X&REV_%02X",g.vendor,g.device,0u,0u);
            put(328,128,b);
            std::snprintf(b,sizeof b,"\\Registry\\Machine\\System\\CurrentControlSet\\Control\\Video\\"
                          "{6CFC6AD0-1E1F-4C36-AE0F-1D36B9C8B2D1}\\%04x",index);
            put(584,128,b);
            c.ret(1);return;
        }
        const std::u16string prefix=u"\\\\.\\DISPLAY";
        if(device.rfind(prefix,0)!=0) {c.ret(0);return;}
        const std::u16string number=device.substr(prefix.size());
        uint32_t n=0;
        for(char16_t ch:number) {if(ch<u'0'||ch>u'9') {c.ret(0);return;}n=n*10+uint32_t(ch-u'0');}
        if(!n||n>displays.size()||c.arg(1)!=0) {c.ret(0);return;}
        const uint32_t source=n-1,monitor=0;
        std::snprintf(b,sizeof b,"\\\\.\\DISPLAY%u\\Monitor%u",source+1,monitor);put(4,32,b);
        put(68,128,"Generic Non-PnP Monitor");
        if(cb>=328+4)Wr<uint32_t>(info+324,1|2);  // DISPLAY_DEVICE_ATTACHED | ACTIVE
        if(uint32_t(c.arg(3))&1) {  // EDD_GET_DEVICE_INTERFACE_NAME
            std::snprintf(b,sizeof b,"\\\\?\\DISPLAY\\Default_Monitor\\%04X&%04X#{E6F07B5F-EE97-4A90-B076-33F57BF4EAA7}",source,monitor);
            for(char* t=b+4;*t;++t)if(*t=='\\')*t='#';
        } else std::snprintf(b,sizeof b,"MONITOR\\Default_Monitor\\{4D36E96E-E325-11CE-BFC1-08002BE10318}\\%04X",source);
        put(328,128,b);
        std::snprintf(b,sizeof b,"\\Registry\\Machine\\System\\CurrentControlSet\\Control\\Class\\{4D36E96E-E325-11CE-BFC1-08002BE10318}\\%04X",source);
        put(584,128,b);
        c.ret(1);});
    // SystemParametersInfoW(action, val, ptr, winini) as Wine's win32u NtUserSystemParametersInfo for the actions the
    // program uses; entries load from HKCU\Software\Wine\Temporary System Parameters\<key> (volatile) then
    // HKCU\<key> (engine/config/msm2-user.reg) and cache; a set without SPIF_UPDATEINIFILE writes the volatile key.
    // Other actions and SPIF_UPDATEINIFILE (a WM_SETTINGCHANGE broadcast) stop.
    U("SystemParametersInfoW",[](Win32Call& c){
        struct Entry {const char16_t* key;const char16_t* value;bool loaded=false;};
        static std::mutex mutex;
        static Entry trails{u"Control Panel\\Mouse",u"MouseTrails"};static uint32_t trailsVal=0;
        static Entry keyDelay{u"Control Panel\\Keyboard",u"KeyboardDelay"};static uint32_t keyDelayVal=1;
        static Entry keySpeed{u"Control Panel\\Keyboard",u"KeyboardSpeed"};static uint32_t keySpeedVal=31;
        static Entry prefs{u"Control Panel\\Desktop",u"UserPreferencesMask"};
        static uint8_t prefsVal[8]={0x30,0x00,0x00,0x80,0x12,0x00,0x00,0x00};
        const std::u16string temp=u"Software\\Wine\\Temporary System Parameters\\";
        auto load=[&](Entry& e,std::vector<uint8_t>& data,uint32_t& type,size_t size)->size_t {
            if(!Win32RegQuery(c,0x80000001,temp+e.key,e.value,type,data)&&!Win32RegQuery(c,0x80000001,e.key,e.value,type,data))data.clear();
            if(data.size()>size) {data.resize(size);if(type==1) {data[size-2]=0;data[size-1]=0;}}
            e.loaded=true;
            return data.size();
        };
        auto getUint=[&](Entry& e,uint32_t& val) {
            if(e.loaded)return;
            std::vector<uint8_t> d;uint32_t type=0;
            if(!load(e,d,type,64))return;
            std::string n;for(size_t i=0;i+1<d.size();i+=2) {const char16_t ch=char16_t(d[i]|d[i+1]<<8);if(!ch)break;if(ch>=0x80)break;n+=char(ch);}
            val=uint32_t(std::strtol(n.c_str(),nullptr,10));
        };
        auto getPrefs=[&] {
            if(prefs.loaded)return;
            std::vector<uint8_t> d;uint32_t type=0;
            const size_t len=load(prefs,d,type,8);
            if(len) {std::memcpy(prefsVal,d.data(),len);std::memset(prefsVal+len,0,8-len);}
        };
        auto save=[&](Entry& e,uint32_t type,std::vector<uint8_t> data,uint32_t winini) {
            if(winini&1)Stop("SystemParametersInfoW with SPIF_UPDATEINIFILE");
            Win32RegSet(c,0x80000001,temp+e.key,e.value,type,data);
        };
        auto userpref=[&](uint32_t offset,uint8_t mask,bool set,uint64_t ptr,uint32_t winini) {
            if(!set) {
                if(!ptr)return false;
                getPrefs();
                Wr<uint32_t>(ptr,(prefsVal[offset]&mask)!=0);
                return true;
            }
            prefs.loaded=false;getPrefs();
            uint8_t b[8];std::memcpy(b,prefsVal,8);
            if(uint32_t(ptr))b[offset]|=mask;else b[offset]&=uint8_t(~mask);
            save(prefs,3,std::vector<uint8_t>(b,b+8),winini);
            std::memcpy(prefsVal,b,8);prefs.loaded=true;
            return true;
        };
        std::lock_guard<std::mutex> lock(mutex);
        const uint32_t action=uint32_t(c.arg(0)),val=uint32_t(c.arg(1)),winini=uint32_t(c.arg(3));
        const uint64_t ptr=c.arg(2);
        switch(action) {
        case 0x3a:  // SPI_GETSTICKYKEYS: "no StickyKeys feature available"
            if(ptr&&Rd<uint32_t>(ptr)==8) {Wr<uint32_t>(ptr+4,0);c.ret(1);return;}
            c.ret(0);return;
        case 0x3b:  // SPI_SETSTICKYKEYS: unimplemented in Wine
            c.win.setLastError(1439);c.ret(0);return;  // ERROR_INVALID_SPI_VALUE
        case 0x16:  // SPI_GETKEYBOARDDELAY (uint entry, default 1)
            if(!ptr) {c.ret(0);return;}
            getUint(keyDelay,keyDelayVal);Wr<uint32_t>(ptr,keyDelayVal);c.ret(1);return;
        case 0x0a:  // SPI_GETKEYBOARDSPEED (uint entry, default 31)
            if(!ptr) {c.ret(0);return;}
            getUint(keySpeed,keySpeedVal);Wr<uint32_t>(ptr,keySpeedVal);c.ret(1);return;
        case 0x5e:  // SPI_GETMOUSETRAILS
            if(!ptr) {c.ret(0);return;}
            getUint(trails,trailsVal);Wr<uint32_t>(ptr,trailsVal);c.ret(1);return;
        case 0x5d: {  // SPI_SETMOUSETRAILS
            const std::string t=std::to_string(val);
            std::vector<uint8_t> d((t.size()+1)*2,0);for(size_t i=0;i<t.size();++i)d[2*i]=uint8_t(t[i]);
            save(trails,1,d,winini);trailsVal=val;trails.loaded=true;c.ret(1);return;}
        case 0x101c: c.ret(userpref(1,0x40,false,ptr,winini));return;  // SPI_GETMOUSESONAR
        case 0x101d: c.ret(userpref(1,0x40,true,ptr,winini));return;   // SPI_SETMOUSESONAR
        }
        Stop("SystemParametersInfoW action "+std::to_string(action));});
    // RegisterWindowMessageW(name): the name's global atom (Wine: NtUserRegisterWindowMessage -> NtAddAtom).
    U("RegisterWindowMessageW",[](Win32Call& c){
        std::u16string n;for(uint64_t p=c.arg(0);Rd<char16_t>(p);p+=2)n+=Rd<char16_t>(p);
        c.ret(GlobalAtom(n));});
    // IntersectRect(dest, a, b) as Wine's user32: empty or disjoint rectangles give an empty dest and FALSE.
    U("IntersectRect",[](Win32Call& c){
        const uint64_t d=c.arg(0),a=c.arg(1),b=c.arg(2);
        if(!d||!a||!b) {c.ret(0);return;}
        int32_t r1[4],r2[4];std::memcpy(r1,reinterpret_cast<const void*>(a),16);std::memcpy(r2,reinterpret_cast<const void*>(b),16);
        auto empty=[](const int32_t* r){return r[0]>=r[2]||r[1]>=r[3];};
        if(empty(r1)||empty(r2)||r1[0]>=r2[2]||r2[0]>=r1[2]||r1[1]>=r2[3]||r2[1]>=r1[3]) {
            std::memset(reinterpret_cast<void*>(d),0,16);c.ret(0);return;}
        const int32_t out[4]={std::max(r1[0],r2[0]),std::max(r1[1],r2[1]),std::min(r1[2],r2[2]),std::min(r1[3],r2[3])};
        std::memcpy(reinterpret_cast<void*>(d),out,16);c.ret(1);});
    // EnumDisplaySettingsW(device, ENUM_CURRENT_SETTINGS -1, DEVMODEW) as Wine's win32u: device name "Wine Display
    // Driver", spec/driver version 0x401, dmSize 188 (to dmICMMethod), and the X11 driver's current mode from dmFields
    // on (orientation, depth, size, flags, frequency, position: 0x7c00a0), the rest zero. The display's mode is SDL's.
    U("EnumDisplaySettingsW",[](Win32Call& c){
        const uint64_t m=c.arg(2);
        if(uint32_t(c.arg(1))!=0xffffffffu)Stop("EnumDisplaySettingsW of a mode index (the mode list)");
        SDL_DisplayID id=SDL_GetPrimaryDisplay();
        if(c.arg(0)) {
            std::u16string n;for(uint64_t p=c.arg(0);Rd<char16_t>(p);p+=2)n+=Rd<char16_t>(p);
            const std::u16string prefix=u"\\\\.\\DISPLAY";
            if(n.rfind(prefix,0)!=0) {c.ret(0);return;}
            const uint32_t k=uint32_t(std::stoul(std::string(n.begin()+long(prefix.size()),n.end())));
            const auto displays=Displays();
            if(!k||k>displays.size()) {c.ret(0);return;}
            id=displays[k-1];
        }
        const SDL_DisplayMode* mode=SDL_GetCurrentDisplayMode(id);
        if(!mode)Stop(std::string("SDL current display mode: ")+SDL_GetError());
        const char16_t name[]=u"Wine Display Driver";
        for(int i=0;i<32;++i)Wr<char16_t>(m+2*uint64_t(i),i<19?name[i]:0);
        Wr<uint16_t>(m+64,0x401);Wr<uint16_t>(m+66,0x401);Wr<uint16_t>(m+68,188);Wr<uint16_t>(m+70,0);
        std::memset(reinterpret_cast<void*>(m+72),0,188-72);
        int32_t r[4];Bounds(id,r);
        Wr<uint32_t>(m+72,0x7c00a0u);
        Wr<int32_t>(m+76,r[0]);Wr<int32_t>(m+80,r[1]);Wr<uint32_t>(m+84,0);
        Wr<uint32_t>(m+168,32);
        Wr<uint32_t>(m+172,uint32_t(std::lround(mode->w*mode->pixel_density)));
        Wr<uint32_t>(m+176,uint32_t(std::lround(mode->h*mode->pixel_density)));
        Wr<uint32_t>(m+180,0);Wr<uint32_t>(m+184,uint32_t(std::lround(mode->refresh_rate)));
        c.ret(1);});
    // flags: MONITOR_DEFAULTTONULL 0, PRIMARY 1, NEAREST 2
    U("MonitorFromWindow",[](Win32Call& c){
        Video();
        SDL_DisplayID id=c.arg(0)?SDL_GetDisplayForWindow(reinterpret_cast<SDL_Window*>(c.arg(0))):0;
        if(!id&&c.arg(1))id=SDL_GetPrimaryDisplay();
        c.ret(id);});
    U("MonitorFromPoint",[](Win32Call& c){  // (POINT by value: x low, y high; flags)
        Video();
        const SDL_Point p{int32_t(uint32_t(c.arg(0))),int32_t(uint32_t(c.arg(0)>>32))};
        SDL_DisplayID id=0;
        for(SDL_DisplayID d:Displays()) {int32_t r[4];Bounds(d,r);if(p.x>=r[0]&&p.x<r[2]&&p.y>=r[1]&&p.y<r[3]) {id=d;break;}}
        if(!id&&uint32_t(c.arg(1))==1)id=SDL_GetPrimaryDisplay();
        if(!id&&uint32_t(c.arg(1))==2)id=SDL_GetDisplayForPoint(&p);
        c.ret(id);});
}
}  // namespace tse
