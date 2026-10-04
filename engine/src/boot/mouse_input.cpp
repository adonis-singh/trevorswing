#include "mouse_input.h"
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
template<class T>T read(const void* p,size_t offset){T value;std::memcpy(&value,static_cast<const uint8_t*>(p)+offset,sizeof value);return value;}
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
