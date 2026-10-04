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
