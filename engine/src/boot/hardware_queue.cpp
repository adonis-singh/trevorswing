// Installed GE-Proton11-3 wineserver queue_hardware_message45700 + cold asserts.
#include "hardware_message.h"
#include <bit>
#include <cstring>
#include <stdexcept>
namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>auto call(F& f,A&&... a){
    if(!f)throw std::logic_error("hardware queue native service required");
    return f(std::forward<A>(a)...);
}
uint64_t beginWrite(uint64_t shared){
    const auto seq=read<uint64_t>(shared-16);
    if(seq&1)throw std::logic_error("hardware queue shared writer already active");
    write(shared-16,0,seq+1);return seq;
}
void endWrite(uint64_t shared,uint64_t seq){
    if(read<uint64_t>(shared-16)!=seq+1)throw std::logic_error("hardware queue shared writer changed");
    write(shared-16,0,seq+2);
}
void append(uint64_t sentinel,uint64_t message){
    write(message,0,sentinel);
    const auto tail=read<uint64_t>(sentinel,8);
    write(message,8,tail);write(tail,0,message);write(sentinel,8,message);
}
void moveToTail(uint64_t input,uint64_t message){
    const auto next=read<uint64_t>(message),previous=read<uint64_t>(message,8);
    write(next,8,previous);write(previous,0,read<uint64_t>(message));
    append(input+0x58,message);
}
bool queueSignaled(uint64_t shared){
    if(read<uint32_t>(shared,8)&read<uint32_t>(shared,0xc))return true;
    if(read<uint32_t>(shared,0x10)&read<uint32_t>(shared,0x14))return true;
    return read<uint32_t>(shared,0x18)!=0;
}
void wakeQueue(uint64_t queue,uint32_t bits,HardwareQueueServices& services){
    const auto shared=read<uint64_t>(queue,0x100);
    const uint32_t low=bits&0x3fffffff,high=bits&0xc0000000;
    if(bits&5){
        if(!read<uint32_t>(queue,0xf8)){
            const auto input=read<uint64_t>(queue,0xe8);
            lockHardwareKeyState(read<uint64_t>(input,0x188));
        }
        write(queue,0xf8,uint32_t(1));
    }
    const auto seq=beginWrite(shared);
    write(shared,0xc,read<uint32_t>(shared,0xc)|low);
    write(shared,0x14,read<uint32_t>(shared,0x14)|low);
    write(shared,0x18,read<uint32_t>(shared,0x18)|high);
    endWrite(shared,seq);
    // Native rereads the queue's shared pointer after the writer ends.
    if(queueSignaled(read<uint64_t>(queue,0x100)))call(services.signal,read<uint64_t>(queue,0x50));
}
}
void updateThreadHardwareKeyState(uint64_t shared,uint32_t message,uint64_t wparam){
    const auto seq=beginWrite(shared);
    updateHardwareKeyState(std::span<uint8_t,256>(reinterpret_cast<uint8_t*>(shared+0x34),256),message,wparam,0);
    endWrite(shared,seq);
}
void lockHardwareKeyState(uint64_t shared){
    const auto seq=beginWrite(shared);
    write(shared,0x134,read<uint32_t>(shared,0x134)+1);
    endWrite(shared,seq);
}
uint32_t findHardwareMessageWindow(uint64_t desktop,uint64_t input,uint64_t message,
                                  uint32_t& detail,uint64_t& thread,HardwareWindowServices& services){
    const auto shared=input?read<uint64_t>(input,0x188):0;
    thread=0;
    const auto id=read<uint32_t>(message,0x18);
    detail=id;
    uint32_t window;
    if(uint32_t(id-0x245)<=5||uint32_t(id-0xfe)<=1||uint32_t(id+0x7ffff000)<=0xfff){
        window=read<uint32_t>(message,0x14);
        if(!window&&input)window=read<uint32_t>(shared,8);
    }else if(uint32_t(id-0x100)<=9){
        window=0;
        if(input){
            window=read<uint32_t>(shared,8);
            if(!window){window=read<uint32_t>(shared,4);if(id<=0x103)detail=id+4;}
        }
    }else{
        window=input?read<uint32_t>(shared,0xc):0;
        if(!window){
            bool fromPoint=true;
            if(call(services.visible,read<uint32_t>(message,0x14))&&
               !call(services.transparent,read<uint32_t>(message,0x14))){
                window=read<uint32_t>(message,0x14);fromPoint=false;
            }
            if(fromPoint)window=call(services.shallowWindow,desktop,read<uint32_t>(message,0x30),read<uint32_t>(message,0x34));
            thread=call(services.threadFromPoint,window,read<uint32_t>(message,0x30),read<uint32_t>(message,0x34));
        }
    }
    if(!thread)thread=call(services.thread,window);
    return window;
}
void queueHardwareMessage(uint64_t desktop,uint64_t message,uint32_t flags,
                          HardwareQueueState& state,HardwareQueueServices& services){
    const auto shared=read<uint64_t>(desktop,0x150),payload=read<uint64_t>(message,0x40);
    const auto seq=beginWrite(shared);
    updateHardwareKeyState(std::span<uint8_t,256>(reinterpret_cast<uint8_t*>(shared+0x20),256),
                           read<uint32_t>(message,0x18),read<uint64_t>(message,0x20),1);
    write(shared,0x128,read<uint64_t>(shared,0x128)+1);
    endWrite(shared,seq);
    state.lastInputTime=uint32_t(call(services.monotonicCounter)/10000);
    auto id=read<uint32_t>(message,0x18);
    uint32_t allowed=1,bits;
    uint64_t input=0,thread=0;
    uint32_t window=0,rawFlags=0;
    auto dispose=[&]{
        if(const auto result=read<uint64_t>(message,0x50)){
            write(result,0x10,uint64_t(0));write(result,0x28,uint64_t(0));
            call(services.storeResult,result,uint64_t(0),uint32_t(0xc0000022));
        }
        call(services.releaseMemory,read<uint64_t>(message,0x40));
        call(services.releaseMemory,message);
        if(thread)call(services.releaseObject,thread);
    };
    if(id==0x200||id==0xa0){
        if(id==0xa0)flags=1;
        const auto info=read<uint64_t>(payload);
        const auto time=read<uint32_t>(message,0x38),y=read<uint32_t>(message,0x34),x=read<uint32_t>(message,0x30);
        --state.cursorHistoryLatest;
        const auto entry=reinterpret_cast<uint64_t>(state.cursorHistory.data())+(state.cursorHistoryLatest&63)*24;
        write(entry,0,x);write(entry,4,y);write(entry,8,time);write(entry,0x10,info);
        bits=2;
        allowed=call(services.updateCursor,desktop,read<uint32_t>(message,0x14),x,y)|flags;
    }else if(uint32_t(id-0x245)<=5)bits=0x1000;
    else if(uint32_t(id-0xfe)<=1)bits=0x400;
    else if(uint32_t(id-0x100)<=9){
        const auto key=read<uint64_t>(message,0x20);
        if((id&~4u)==0x100){
            const auto hotkeyShared=read<uint64_t>(desktop,0x150);
            uint32_t modifiers=read<uint8_t>(hotkeyShared,0x32)>>7;
            if(read<uint8_t>(hotkeyShared,0x31)&0x80)modifiers|=2;
            if(read<uint8_t>(hotkeyShared,0x30)&0x80)modifiers|=4;
            if((read<uint8_t>(hotkeyShared,0x7b)|read<uint8_t>(hotkeyShared,0x7c))&0x80)modifiers|=8;
            const auto sentinel=desktop+0xb0;
            for(auto hotkey=read<uint64_t>(desktop,0xb0);hotkey!=sentinel;hotkey=read<uint64_t>(hotkey)){
                if(uint64_t(read<uint32_t>(hotkey,0x20))!=key||(read<uint32_t>(hotkey,0x24)&15)!=modifiers)continue;
                write(message,0x10,uint32_t(6));
                write(message,0x18,uint32_t(0x312));
                write(message,0x14,read<uint32_t>(hotkey,0x18));
                write(message,0x20,uint64_t(int64_t(std::bit_cast<int32_t>(read<uint32_t>(hotkey,0x1c)))));
                write(message,0x28,uint64_t((read<uint32_t>(hotkey,0x20)<<16)|modifiers));
                call(services.releaseMemory,read<uint64_t>(message,0x40));
                write(message,0x40,uint64_t(0));write(message,0x48,uint32_t(0));
                append(read<uint64_t>(hotkey,0x10)+0x80,message);
                wakeQueue(read<uint64_t>(hotkey,0x10),0x188,services);
                const auto queue=read<uint64_t>(hotkey,0x10);
                write(queue,0x5c,read<uint32_t>(queue,0x5c)+1);
                return;
            }
        }
        if(read<uint8_t>(shared,0x32)&0x80)write(message,0x28,read<uint64_t>(message,0x28)|0x20000000ull);
        if(key-0xa0<=1||key==0x10)write(message,0x28,read<uint64_t>(message,0x28)&~0x1000000ull);
        bits=1;
    }else if(uint32_t(id+0x7ffff000)<=0xfff)bits=0x40000000;
    else{
        bits=4;
        allowed=call(services.updateCursor,desktop,read<uint32_t>(message,0x14),
                            read<uint32_t>(message,0x30),read<uint32_t>(message,0x34))|1;
    }
    if(bits==2||bits==4){
        static constexpr uint8_t keys[]={1,4,2,0x10,0x11,5,6};
        static constexpr uint32_t masks[]={1,0x10,2,4,8,0x20,0x40};
        for(unsigned i=0;i<7;++i)if(read<uint8_t>(shared,0x20+keys[i])&0x80)
            write(message,0x20,read<uint64_t>(message,0x20)|masks[i]);
    }
    write(message,0x30,read<uint32_t>(shared,4));write(message,0x34,read<uint32_t>(shared,8));
    if(const auto requested=read<uint32_t>(message,0x14)){
        if(const auto owner=call(services.windowThread,requested)){
            input=read<uint64_t>(read<uint64_t>(owner,0xc0),0xe8);
            call(services.releaseObject,owner);
        }else input=read<uint64_t>(desktop,0xe0);
    }else input=read<uint64_t>(desktop,0xe0);
    uint32_t detail;
    window=call(services.findWindow,desktop,input,message,detail,thread);
    id=read<uint32_t>(message,0x18);
    if(thread){
        const auto queue=read<uint64_t>(thread,0xc0);
        if(uint32_t(id-0x245)<=5||uint32_t(id-0xfe)<=1){
            input=read<uint64_t>(queue,0xe8);
        }else{
            const auto process=read<uint64_t>(thread,0x88);
            uint64_t registration=0;
            if(id==0x200||id==0xa0)registration=read<uint64_t>(process,0x1b0);
            else if(uint32_t(id-0x100)<=9)registration=read<uint64_t>(process,0x1b8);
            else if(uint32_t(id+0x7ffff000)>0xfff)registration=read<uint64_t>(process,0x1b0);
            input=read<uint64_t>(queue,0xe8);
            if(registration)rawFlags=read<uint32_t>(registration,4)&0x30;
        }
    }else if(!input){dispose();return;}
    if(!input){
        // Native no-thread-input branch still permits a real target when its
        // registration does not suppress legacy input; no record is invented.
        if(!window||rawFlags&0x30){dispose();return;}
    }else if(uint32_t(id-0x245)<=5||uint32_t(id-0xfe)<=1){
        if(!thread||!window){
            updateThreadHardwareKeyState(read<uint64_t>(input,0x188),id,read<uint64_t>(message,0x20));
            dispose();return;
        }
    }else if(id!=0x200&&id!=0xa0&&uint32_t(id+0x7ffff000)>0xfff){
        write(input,0x68,uint64_t(state.monotonicTime));
    }
    if(!thread||!window){
        if(input&&!rawFlags)updateThreadHardwareKeyState(read<uint64_t>(input,0x188),id,read<uint64_t>(message,0x20));
        dispose();return;
    }
    if(rawFlags){dispose();return;}
    if(thread&&window==read<uint32_t>(message,0x14)&&!(allowed&1)){dispose();return;}
    if(id==0x200||id==0x20a){
        if(const auto prior=findHardwareMouseMessage(input,message)){
            bool merge=true;
            if(id==0x20a){
                if(read<uint64_t>(prior,0x30)!=read<uint64_t>(message,0x30))merge=false;
                if(merge){
                    const auto param=read<uint64_t>(message,0x20);
                    const int32_t delta=int32_t(std::bit_cast<int16_t>(read<uint16_t>(prior,0x22)))+
                                        (std::bit_cast<int32_t>(uint32_t(param))>>16);
                    if(uint32_t(delta)+0x8000>0xffff)merge=false;
                    else write(prior,0x20,uint64_t((uint32_t(delta)<<16)|uint16_t(param)));
                }
            }else write(prior,0x20,read<uint64_t>(message,0x20));
            if(merge){
                write(prior,0x28,read<uint64_t>(message,0x28));
                write(prior,0x30,read<uint32_t>(message,0x30));write(prior,0x34,read<uint32_t>(message,0x34));
                write(prior,0x38,read<uint32_t>(message,0x38));
                if(read<uint32_t>(message,0x10)==7){
                    const auto priorPayload=read<uint64_t>(prior,0x40);
                    if(priorPayload)if(const auto incomingPayload=read<uint64_t>(message,0x40))
                        write(priorPayload,0,read<uint64_t>(incomingPayload));
                }
                moveToTail(input,prior);dispose();return;
            }
        }
    }else if(id==0x80001ff0||id==0x80001ff1){
        if(mergeHardwareMessage(input,id,message)){dispose();return;}
    }else if(id==0x245){
        const auto sentinel=input+0x58;
        auto prior=read<uint64_t>(input,0x60);
        while(prior!=sentinel){
            const auto priorId=read<uint32_t>(prior,0x18);
            if(priorId==0x245)break;
            if(uint32_t(priorId-0x245)<=5){prior=sentinel;break;}
            prior=read<uint64_t>(prior,8);
        }
        if(prior!=sentinel&&!read<uint64_t>(prior,0x50)&&
           read<uint32_t>(message,0x14)==read<uint32_t>(prior,0x14)&&
           read<uint32_t>(message,0x10)==read<uint32_t>(prior,0x10)&&
           read<uint64_t>(message,0x20)==read<uint64_t>(prior,0x20)&&
           read<uint64_t>(message,0x28)==read<uint64_t>(prior,0x28)){
            const auto next=read<uint64_t>(prior);
            write(prior,0x30,read<uint32_t>(message,0x30));write(prior,0x34,read<uint32_t>(message,0x34));
            write(prior,0x38,read<uint32_t>(message,0x38));
            const auto previous=read<uint64_t>(prior,8);
            write(next,8,previous);write(previous,0,read<uint64_t>(prior));
            append(sentinel,prior);dispose();return;
        }
    }
    write(message,0x4c,uint32_t(0));append(input+0x58,message);
    wakeQueue(read<uint64_t>(thread,0xc0),bits,services);
    if(thread)call(services.releaseObject,thread);
}
}
