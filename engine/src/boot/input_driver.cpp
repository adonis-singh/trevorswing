#include "input_driver.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned offset=0){
    T value;std::memcpy(&value,reinterpret_cast<const void*>(p+offset),sizeof value);return value;
}
template<class T>void write(uint64_t p,unsigned offset,T value){
    std::memcpy(reinterpret_cast<void*>(p+offset),&value,sizeof value);
}
template<class F,class... A>decltype(auto) required(F& function,const char* name,A&&... args){
    if(!function)throw std::logic_error(name);
    return function(std::forward<A>(args)...);
}
}
uint64_t allocateDriverWindow(uint64_t display,uint64_t window,
                              const DriverWindowState& state,DriverWindowServices& services){
    const auto data=required(services.calloc,"driver window calloc required",uint64_t(1),uint64_t(0x438));
    if(!data)return 0;
    write(data,0,display);write(data,0x50,window);write(data,0xd8,~uint64_t(0));
    // Four ordered native 16-byte loads/stores; preserve their alias behavior.
    for(unsigned i=0;i<4;++i){
        std::array<uint8_t,16> part;
        std::memcpy(part.data(),state.defaultVisual.data()+i*16,16);
        std::memcpy(reinterpret_cast<void*>(data+8+i*16),part.data(),16);
    }
    required(services.lock,"driver window mutex required");
    required(services.saveContext,"driver window context save required",state.gdiDisplay,window,state.dataContext,data);
    return data;
}
uint64_t getDriverWindow(uint64_t window,const DriverWindowState& state,DriverWindowServices& services){
    if(!window)return 0;
    required(services.lock,"driver window mutex required");
    uint64_t data;
    if(!required(services.findContext,"driver window context lookup required",state.gdiDisplay,window,state.dataContext,data))
        return data;
    required(services.unlock,"driver window mutex release required");return 0;
}
void releaseDriverWindow(uint64_t data,DriverWindowServices& services){
    if(data)required(services.unlock,"driver window mutex release required");
}
uint32_t changingDriverWindowPosition(uint64_t window,uint32_t /*flags*/,uint32_t hasShape,
                                      const DriverWindowRectangles& rectangles,
                                      const DriverWindowState& state,DriverWindowServices& services){
    auto data=getDriverWindow(window,state,services);
    if(!data){
        const auto parent=required(services.ancestor,"driver window ancestor required",window,uint32_t(1));
        if(!parent)return 0;
        const auto desktop=required(services.desktopWindow,"driver desktop handle required");
        if(parent!=uint64_t(desktop)&&!required(services.ancestor,"driver window ancestor required",parent,uint32_t(1)))return 0;
        const auto thread=required(services.windowThread,"driver window thread required",window);
        if(uint32_t(thread)!=required(services.currentThreadId,"driver current thread identity required"))return 0;
        const auto threadData=required(services.initializeThreadData,"driver thread initialization required");
        if(!threadData)throw std::logic_error("driver thread data required");
        const auto display=read<uint64_t>(threadData);
        required(services.initializeClipWindow,"driver clip window initialization required");
        data=allocateDriverWindow(display,window,state,services);
        if(!data)return 0;
        // Source40737..40752 produces these fields, rather than a lookup fixture.
        for(unsigned i=0;i<3;++i){
            const auto rectangle=rectangles[i];write(data,0x68+i*16,rectangle);
        }
        if(parent==uint64_t(required(services.desktopWindow,"driver desktop handle required")))
            required(services.createWholeWindow,"driver whole window producer required",data);
    }
    const auto flags=uint8_t((read<uint8_t>(data,0xa8)&0xfbu)|((hasShape&1u)<<2));
    write(data,0xa8,flags);
    const uint32_t result=read<uint64_t>(data,0x58)!=0;
    required(services.unlock,"driver window mutex release required");return result;
}
void destroyDriverWindow(uint64_t window,const DriverWindowState& state,DriverWindowServices& services){
    // Native3b404 reads TEB+800 even on the null-window edge.
    const auto thread=required(services.threadData,"driver thread data provider required");
    const auto data=getDriverWindow(window,state,services);
    if(!data)return;
    required(services.destroyWholeWindow,"driver whole window destruction required",data,uint32_t(0));
    if(!thread)throw std::logic_error("driver thread data required");
    if(read<uint64_t>(thread,0x18)==window)write(thread,0x18,uint64_t(0));
    if(read<uint64_t>(thread,0x30)==window)write(thread,0x30,uint64_t(0));
    if(const auto pixmap=read<uint64_t>(data,0xb8))
        required(services.freePixmap,"driver pixmap release required",state.gdiDisplay,pixmap);
    if(const auto pixmap=read<uint64_t>(data,0xc0))
        required(services.freePixmap,"driver pixmap release required",state.gdiDisplay,pixmap);
    if(const auto host=read<uint64_t>(data,0x98))
        required(services.releaseHostWindow,"driver host window release required",host);
    required(services.free,"driver name storage release required",read<uint64_t>(data,0xc8));
    required(services.deleteContext,"driver window context deletion required",state.gdiDisplay,window,state.dataContext);
    required(services.unlock,"driver window mutex release required");
    required(services.free,"driver record release required",data);
}
}
