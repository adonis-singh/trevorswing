// Installed GE-Proton11-3 wineserver req_send_hardware_message4b380, mouse path.
#include "hardware_message.h"
#include <cstring>
#include <stdexcept>
namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>auto call(F& f,A&&... a){
    if(!f)throw std::logic_error("hardware server native service required");return f(std::forward<A>(a)...);
}
}
void sendServerMouse(std::span<const uint8_t,68> request,std::span<uint8_t,28> reply,
                     HardwareMouseServerState& state,HardwareMouseServerServices& services,
                     HardwareMessageHeap& heap,HardwareQueueState& queueState,HardwareQueueServices& queue){
    const auto req=reinterpret_cast<uint64_t>(request.data()),rep=reinterpret_cast<uint64_t>(reply.data());
    if(read<uint32_t>(req,0x10)!=0)throw std::logic_error("hardware server key/HID branch required");
    uint32_t origin=1;
    uint64_t senderQueue=0,desktop=0;
    if(read<uint32_t>(req,0x38)&1){
        if(!state.currentThread)throw std::logic_error("hardware server current thread required");
        origin=2;senderQueue=read<uint64_t>(state.currentThread,0xc0);
        if(!senderQueue)senderQueue=call(services.createQueue,state.currentThread,uint32_t(0));
    }
    if(const auto window=read<uint32_t>(req,0xc)){
        if(const auto thread=call(queue.windowThread,window)){
            const auto input=read<uint64_t>(read<uint64_t>(thread,0xc0),0xe8);
            desktop=call(services.grabObject,read<uint64_t>(input,0x48));
            call(queue.releaseObject,thread);
        }
    }
    if(!desktop){
        const auto station=call(services.visibleWindowStation);
        if(!station)return;
        desktop=call(services.inputDesktop,station);
        if(!desktop)return;
    }
    const auto denied=[&]{
        call(queue.releaseObject,desktop);
        state.error=0xc0000022;
        if(state.currentThread)write(state.currentThread,0x170,state.error);
    };
    if(origin==2){
        const auto input=read<uint64_t>(read<uint64_t>(state.currentThread,0xc0),0xe8);
        if(read<uint64_t>(input,0x48)!=desktop){denied();return;}
    }
    if(!call(services.setInputDesktop,read<uint64_t>(desktop,0x48),desktop)){denied();return;}
    const auto replyShared=read<uint64_t>(desktop,0x150);
    write(rep,0xc,read<uint32_t>(replyShared,4));write(rep,0x10,read<uint32_t>(replyShared,8));
    if(read<uint32_t>(req,0x10)!=0)throw std::logic_error("hardware server changed key/HID branch required");
    const auto delivery=read<uint32_t>(req,0x38);
    const auto sampleShared=read<uint64_t>(desktop,0x150);
    const auto requestedWindow=read<uint32_t>(req,0xc);
    const auto ticks=call(queue.monotonicCounter)/10000;
    const auto legacyData=read<uint32_t>(req,0x1c);
    const auto seq=read<uint64_t>(sampleShared-16);
    if(seq&1)throw std::logic_error("hardware server shared writer active");
    write(sampleShared-16,0,seq+1);write(sampleShared,0xc,uint32_t(ticks));
    if(read<uint64_t>(sampleShared-16)!=seq+1)throw std::logic_error("hardware server shared writer changed");
    write(sampleShared-16,0,seq+2);
    auto time=read<uint32_t>(req,0x24);
    auto flags=read<uint32_t>(req,0x20);
    if(!time)time=read<uint32_t>(sampleShared,0xc);
    uint32_t x,y;
    if(flags&1){
        x=read<uint32_t>(req,0x14);y=read<uint32_t>(req,0x18);
        if(!(flags&0x8000)){x+=read<uint32_t>(sampleShared,4);y+=read<uint32_t>(sampleShared,8);}
        if(x==read<uint32_t>(sampleShared,4)&&y==read<uint32_t>(sampleShared,8)&&
           (!requestedWindow||requestedWindow==read<uint32_t>(desktop,0x14c)))flags&=~1u;
    }else{x=read<uint32_t>(sampleShared,4);y=read<uint32_t>(sampleShared,8);}
    if(!(delivery&2)){
        auto rawWindow=requestedWindow;
        if(const auto input=read<uint64_t>(desktop,0xe0)){
            const auto shared=read<uint64_t>(input,0x188);
            rawWindow=read<uint32_t>(shared,8);
            if(!rawWindow)rawWindow=read<uint32_t>(shared,4);
        }
        if(rawWindow){
            if(const auto rawThread=call(queue.windowThread,rawWindow)){
                HardwareRawMousePacket packet{};
                const auto p=reinterpret_cast<uint64_t>(packet.data());
                write(p,0,rawThread);write(p,8,uint32_t(2));write(p,0xc,origin);write(p,0x10,time);
                const auto extra=read<uint64_t>(req,0x28),coordinates=read<uint64_t>(req,0x14);
                const auto data=read<uint32_t>(req,0x1c);
                write(p,0x14,uint32_t(0xff));write(p,0x18,flags);write(p,0x20,uint32_t(1));write(p,0x28,uint32_t(0x10002));
                uint16_t movement=0,buttons=0;
                if(flags&0x8000)movement|=1;if(flags&0x4000)movement|=2;
                write(p,0x2c,movement);
                for(unsigned i=1;i<7;++i)if(flags&(1u<<i))buttons|=uint16_t(1u<<(i-1));
                uint32_t buttonData=buttons;
                if(flags&0x800)buttonData=uint16_t(buttonData|0x400)|(data<<16);
                if(flags&0x1000)buttonData=uint16_t(buttonData|0x800)|(data<<16);
                if(flags&0x80){if(data==1)buttonData=(buttonData&0xffff0000)|uint16_t(buttonData|0x40);
                    else if(data==2)buttonData=(buttonData&0xffff0000)|uint16_t(buttonData|0x100);}
                if(flags&0x100){if(data==1)buttonData=(buttonData&0xffff0000)|uint16_t(buttonData|0x80);
                    else if(data==2)buttonData=(buttonData&0xffff0000)|uint16_t(buttonData|0x200);}
                write(p,0x30,buttonData);write(p,0x38,coordinates);write(p,0x40,uint32_t(extra));
                for(auto node=read<uint64_t>(state.rawProcessList);node!=state.rawProcessList;){
                    const auto process=node-0x1c0;
                    call(services.rawInput,desktop,process,packet);
                    node=read<uint64_t>(process,0x1c0);
                }
                call(queue.releaseObject,rawThread);
            }
        }
    }
    uint32_t wait=0;
    if(!(delivery&4)){
        // Installed messages.15 maps input bits0..12; bits9/10 have no message.
        static constexpr uint32_t ids[]={0x200,0x201,0x202,0x204,0x205,0x207,0x208,0x20b,0x20c,0,0,0x20a,0x20e};
        uint32_t lastHook=0;bool failed=false;
        for(unsigned bit=0;bit<13;++bit){
            if(!ids[bit]||!(flags&(1u<<bit)))continue;
            flags&=~(1u<<bit);
            const auto message=allocateHardwareMessage(read<uint64_t>(req,0x28),(uint64_t(origin)<<32)|2,time,0,heap);
            if(!message){failed=true;break;}
            const auto payload=read<uint64_t>(message,0x40);
            const auto window=call(services.fullWindowHandle,requestedWindow);
            const uint64_t param=legacyData<<16;
            write(message,0x28,uint64_t(0));write(message,0x20,param);
            write(message,0x14,window);write(message,0x18,ids[bit]);
            write(message,0x30,x);write(message,0x34,y);
            if(origin==2)write(payload,0x14,uint32_t(1));
            uint32_t result;
            if(flags&0x1fff)result=call(services.lowLevelHook,desktop,message,uint32_t(14),param,uint64_t(0));
            else{result=call(services.lowLevelHook,desktop,message,uint32_t(14),param,senderQueue);lastHook=result;}
            if(!result)queueHardwareMessage(desktop,message,0,queueState,queue);
        }
        if(!failed)wait=lastHook&uint32_t(senderQueue!=0);
    }
    write(rep,8,wait);write(rep,0x14,read<uint32_t>(replyShared,4));write(rep,0x18,read<uint32_t>(replyShared,8));
    call(queue.releaseObject,desktop);
}
}
