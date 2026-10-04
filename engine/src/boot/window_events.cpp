#include "window_events.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
template<class T>T read(const void* source,size_t offset){T out;std::memcpy(&out,static_cast<const uint8_t*>(source)+offset,sizeof out);return out;}
template<class F>F& required(F& function,const char* name){if(!function)throw std::logic_error(name);return function;}
}
uint32_t handleWindowExpose(uint64_t window,const void* event,const uint64_t& rootWindow,WindowExposeServices& services){
    auto x=read<uint32_t>(event,0x28),y=read<uint32_t>(event,0x2c);
    if(read<uint64_t>(event,0x20)==rootWindow){
        const auto point=required(services.rootToVirtual,"window expose root coordinate provider required")(x,y);
        x=point[0];y=point[1];
    }
    const auto data=required(services.windowData,"window expose driver record provider required")(window);
    if(!data)return 0;
    required(services.clearFullscreenPadding,"window expose fullscreen padding provider required")(data);
    auto right=x+read<uint32_t>(event,0x30),bottom=y+read<uint32_t>(event,0x34);
    const auto xWindow=read<uint64_t>(event,0x20);
    if(xWindow!=read<uint64_t>((const void*)data,0x60)){
        const auto dx=read<uint32_t>((const void*)data,0x88)-read<uint32_t>((const void*)data,0x78);
        const auto dy=read<uint32_t>((const void*)data,0x8c)-read<uint32_t>((const void*)data,0x7c);
        x+=dx;right+=dx;y+=dy;bottom+=dy;
    }
    const bool root=xWindow==rootWindow;
    if(!root){
        const auto wholeX=read<uint32_t>((const void*)data,0x78),wholeY=read<uint32_t>((const void*)data,0x7c);
        required(services.cursorRectangle,"window expose server rectangle provider required")(
            uint32_t(window),{x+wholeX,y+wholeY,right+wholeX,bottom+wholeY});
    }
    required(services.releaseWindowData,"window expose driver release provider required")(data);
    const auto dpi=required(services.windowDpi,"window expose DPI provider required")(window,0x10001);
    const WindowRedraw descriptor{root?0x405u:0x485u,0,{x,y,right,bottom},dpi};
    required(services.redraw,"window expose native redraw provider required")(window,descriptor);
    return 1;
}
}
