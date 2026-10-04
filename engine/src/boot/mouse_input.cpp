#include "mouse_input.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
template<class T>T read(const void* p,size_t offset){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
template<class T>void write(void* p,size_t offset,T value){std::memcpy(static_cast<uint8_t*>(p)+offset,&value,sizeof value);}
template<class F>F& required(F& function,const char* name){if(!function)throw std::logic_error(name);return function;}
}
void sendMouseInput(uint64_t window,uint64_t xWindow,uint32_t state,MouseInput& input,MouseInputServices& services){
    input.type=0;
    if(window){
        const auto data=required(services.windowData,"mouse window data provider required")(window);
        if(!data)return;
        required(services.releaseWindowData,"mouse window release provider required")(data);
        const auto* thread=required(services.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        if(read<uint64_t>(thread,0x10)!=window&&!(state&0x7f00)){
            const auto x=input.x,y=input.y;
            required(services.cursorRectangle,"mouse server cursor rectangle provider required")(uint32_t(window),x,y,x+1,y+1);
        }
    }else{
        const auto* thread=required(services.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        if(!read<uint32_t>(thread,0x58)||read<uint64_t>(thread,0x50)!=xWindow)return;
    }
    required(services.hardwareInput,"mouse hardware input provider required")(window,input);
}
}

namespace tse::boot {
void mapMouseCoordinates(uint64_t window,uint64_t xWindow,MouseInput& input,const MouseGeometry& geometry,MouseEventServices& services){
    auto x=input.x,y=input.y;
    if(xWindow==geometry.rootWindow){
        const auto mapped=required(services.rootToVirtual,"mouse root coordinate provider required")(x,y);
        x=mapped[0];y=mapped[1];
    }else if(window){
        const auto data=required(services.input.windowData,"mouse window data provider required")(window);
        if(data){
            const auto* record=reinterpret_cast<const void*>(data);
            const size_t origin=read<uint64_t>(record,0x60)==xWindow?0x78:0x88;
            x+=read<uint32_t>(record,origin);y+=read<uint32_t>(record,origin+4);
            required(services.input.releaseWindowData,"mouse window release provider required")(data);
        }
    }else{
        const auto* thread=required(services.input.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        if(!read<uint32_t>(thread,0x58)||read<uint64_t>(thread,0x50)!=xWindow)return;
        x+=geometry.clipOrigin[0];y+=geometry.clipOrigin[1];
    }
    input.x=x;input.y=y;
}
uint32_t handleMouseEvent(MouseEventKind kind,uint64_t window,const void* event,MouseInput& input,
                         WindowMessageClock& clock,const MouseGeometry& geometry,MouseEventServices& services){
    if(!event)throw std::invalid_argument("mouse event storage required");
    const bool press=kind==MouseEventKind::ButtonPress,release=kind==MouseEventKind::ButtonRelease;
    unsigned index=0;
    // Installed winex11 button_*_{data,flags}683e0/68420/68460/684a0.
    constexpr uint32_t downData[]={0,0,0,120,uint32_t(-120),uint32_t(-120),120,1,2};
    constexpr uint32_t upData[]={0,0,0,0,0,0,0,1,2};
    constexpr uint32_t downFlags[]={2,32,8,0x800,0x800,0x1000,0x1000,0x80,0x80};
    constexpr uint32_t upFlags[]={4,64,16,0,0,0,0,0x100,0x100};
    if(press||release){
        const int32_t signedIndex=int32_t(read<uint32_t>(event,0x54)-1);
        if(signedIndex>8)return 0;
        if(signedIndex<0)throw std::invalid_argument("native button table negative index unavailable");
        index=unsigned(signedIndex);
        if(release&&!upFlags[index])return 0;
    }else if(kind==MouseEventKind::Enter){
        auto* thread=required(services.input.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        write(thread,0x20,window);
        thread=required(services.input.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        if(read<uint64_t>(thread,0x10)==window)return 0;
    }else if(kind!=MouseEventKind::Motion)throw std::invalid_argument("native mouse event kind unavailable");
    input.x=read<uint32_t>(event,0x40);input.y=read<uint32_t>(event,0x44);
    input.data=press?downData[index]:release?upData[index]:0;
    input.flags=0x8001|(press?downFlags[index]:release?upFlags[index]:0);
    const auto stamp=read<uint64_t>(event,0x38);
    const auto tick=required(services.cachedTick,"mouse cached tick provider required")();
    const auto time=clock.convert(stamp,tick);
    input.extraInfo=0;input.time=time;
    if(!press&&!release){
        auto* thread=required(services.input.threadData,"mouse thread data provider required")();
        if(!thread)throw std::logic_error("mouse thread data unavailable");
        const auto pending=read<uint64_t>(thread,0x48);
        if(pending){
            // Native CMP/JS tests the wrapped subtraction sign, not signed less.
            if((read<uint64_t>(event,8)-pending)>>63)return 0;
            write(thread,0x48,uint64_t(0));
        }
    }else if(press){
        const auto data=required(services.input.windowData,"mouse window data provider required")(window);
        if(data){
            required(services.windowUserTime,"mouse window user-time provider required")(data,read<uint64_t>(event,0x38),0);
            required(services.input.releaseWindowData,"mouse window release provider required")(data);
        }
    }
    mapMouseCoordinates(window,read<uint64_t>(event,0x20),input,geometry,services);
    sendMouseInput(window,read<uint64_t>(event,0x20),read<uint32_t>(event,kind==MouseEventKind::Enter?0x60:0x50),input,services.input);
    return 1;
}
}

namespace tse::boot {
uint32_t sendHardwareMouse(uint64_t window,uint32_t deliveryFlags,MouseInput& input,MouseHardwareServices& services){
    if(input.type)throw std::invalid_argument("non-mouse hardware input unavailable");
    if(input.flags&0xa)required(services.clipFullscreen,"mouse fullscreen clip provider required")(window,0);
    MouseHardwarePacket packet{};
    write(packet.data(),0,uint32_t(0x7a));write(packet.data(),12,uint32_t(window));
    write(packet.data(),16,input.type);write(packet.data(),56,deliveryFlags);
    if(input.type)throw std::invalid_argument("non-mouse hardware input unavailable after clipping");
    auto x=input.x,y=input.y;
    if((input.flags&0x8000)&&(deliveryFlags&2)){
        const auto dpi=required(services.threadDpi,"mouse thread DPI provider required")();
        const auto rect=required(services.rawToVirtual,"mouse raw-to-virtual DPI provider required")({x,y,x,y},dpi);
        const auto mapped=required(services.virtualToRaw,"mouse virtual-to-raw DPI provider required")(rect,dpi);
        x=mapped[0];y=mapped[1];
    }
    write(packet.data(),20,x);write(packet.data(),24,y);write(packet.data(),28,input.data);
    write(packet.data(),32,input.flags);write(packet.data(),36,input.time);write(packet.data(),40,input.extraInfo);
    const auto status=required(services.server,"mouse hardware server provider required")(packet);
    // Read all reply coordinates before the optional driver callback. It may
    // alter queue/packet state; the saved wait gate and status remain native.
    const auto wait=read<uint32_t>(packet.data(),8);
    const auto oldX=read<uint32_t>(packet.data(),12),oldY=read<uint32_t>(packet.data(),16);
    const auto newX=read<uint32_t>(packet.data(),20),newY=read<uint32_t>(packet.data(),24);
    if(!status&&(deliveryFlags&1)&&(oldX!=newX||oldY!=newY))
        required(services.cursorPosition,"mouse driver cursor provider required")(newX,newY);
    if(wait){
        required(services.waitMessageReply,"mouse reply wait provider required")(0);
        required(services.retrieveReply,"mouse reply retrieval provider required")(window,packet);
    }
    return status;
}
uint64_t callMouseHardware(uint64_t window,uint32_t deliveryFlags,MouseInput& input,MouseHardwareServices& services){
    return uint64_t(int64_t(int32_t(sendHardwareMouse(window,deliveryFlags,input,services))));
}
}
