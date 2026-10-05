// Windows, displays and messages of the MSM2 program platform (user32), on SDL3: an HWND is the SDL_Window* (the
// D3D12/DXGI provider's window convention), window procedures are module code called back on the window's thread,
// and SDL events become the thread's window messages.
#include "win32.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <stdexcept>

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
}  // namespace

void RegisterWin32User(std::map<std::string,Win32Handler>& h) {
    auto U=[&](const char* name,Win32Handler f) {h[std::string("user32.dll!")+name]=std::move(f);};
    U("GetSystemMetrics",[](Win32Call& c){
        int w,hh;float rate;
        switch(int32_t(c.arg(0))) {
        case 0: PrimarySize(w,hh,rate);c.ret(uint32_t(w));return;   // SM_CXSCREEN
        case 1: PrimarySize(w,hh,rate);c.ret(uint32_t(hh));return;  // SM_CYSCREEN
        case 80: {Video();int n=0;SDL_free(SDL_GetDisplays(&n));c.ret(uint32_t(n));return;}  // SM_CMONITORS
        default: Stop("GetSystemMetrics("+std::to_string(int32_t(c.arg(0)))+")");
        }});
}
}  // namespace tse
