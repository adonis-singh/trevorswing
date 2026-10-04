#include "input_classes.h"
#include <bit>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input class provider required");return f(std::forward<A>(a)...);
}
void error(InputObjectState& state,uint32_t value){state.error=value;if(state.currentThread)write(state.currentThread,0x170,value);}
InputUnicodeString name(InputObjectState& state){
    if(!state.currentThread)throw std::logic_error("input class actual current thread required");
    return {read<uint64_t>(state.currentThread,0x1b8),read<uint32_t>(state.currentThread,0x17c)&~1u};
}
}
uint64_t findInputClass(uint64_t process,uint32_t atom,uint64_t instance){
    const auto head=process+0x138;auto type=read<uint64_t>(head);
    while(type!=head){
        if(read<uint32_t>(type,0x28)==atom){
            const auto actual=read<uint64_t>(read<uint64_t>(type,0x38),0x10);
            if(!instance||!read<uint32_t>(type,0x24)||actual==instance||
               ((actual>>16)&&((actual^instance)<=0xffff)))return type;
        }
        type=read<uint64_t>(type);
    }
    return 0;
}
uint64_t grabInputClass(uint64_t process,uint32_t atom,uint64_t instance,int32_t& extraBytes,
                        std::array<uint8_t,16>& descriptor,InputObjectState& state,InputClassServices& services){
    const auto type=findInputClass(process,atom,instance);
    if(!type){error(state,0xc0000008);return 0;}
    write(type,0x20,read<uint32_t>(type,0x20)+1u);
    extraBytes=read<int32_t>(read<uint64_t>(type,0x38),0xc);
    const auto locator=call(services.sharedLocator,read<uint64_t>(type,0x38));std::memcpy(descriptor.data(),locator.data(),16);
    return type;
}
void releaseInputClass(uint64_t type){
    const auto refs=read<uint32_t>(type,0x20);
    if(std::bit_cast<int32_t>(refs)<=0)throw std::logic_error("input class empty reference");write(type,0x20,refs-1u);
}
uint32_t inputDesktopClass(uint64_t type){return read<uint32_t>(read<uint64_t>(type,0x38))==0x8001&&!read<uint32_t>(type,0x24);}
uint32_t inputMessageClass(uint64_t type,InputClassServices& services){
    const auto table=call(services.atomTable);if(read<uint32_t>(type,0x24))return 0;
    // Installed name.3 af140 points to the14B UTF16 string Message.
    const InputUnicodeString message{reinterpret_cast<uint64_t>(u"Message"),14};
    const auto atom=read<uint32_t>(read<uint64_t>(type,0x38));return atom==call(services.findAtom,table,message);
}
void destroyInputClass(uint64_t type,InputClassServices& services){
    const auto table=call(services.atomTable);call(services.releaseAtom,table,read<uint32_t>(type,0x28));
    call(services.releaseAtom,table,read<uint32_t>(read<uint64_t>(type,0x38)));
    const auto next=read<uint64_t>(type),previous=read<uint64_t>(type,8);
    write(next,8,previous);write(previous,0,read<uint64_t>(type));
    call(services.releaseObject,read<uint64_t>(type,0x18));
    if(const auto shared=read<uint64_t>(type,0x38))call(services.freeShared,shared);
    call(services.freeMemory,type);
}
void createInputClass(uint64_t request,uint64_t reply,InputObjectState& state,InputClassServices& services){
    auto text=name(state);const auto table=call(services.atomTable);
    auto atom=read<uint32_t>(request,0x10);uint32_t basename=0,baseAtom;
    std::array<char,16> digits;std::array<char16_t,16> converted;
    if(!atom){atom=call(services.addAtom,table,text);if(!atom)return;}
    else if(!text.bytes){
        const auto length=std::snprintf(digits.data(),digits.size(),"#%u",atom);
        for(int i=length;i>=0;--i)converted[i]=char16_t(int16_t(int8_t(digits[i])));
        text={reinterpret_cast<uint64_t>(converted.data()),uint32_t(length*2)};
    }
    basename=read<uint32_t>(request,0x2c);
    if(text.bytes&&basename&&basename<(text.bytes>>1)){
        const InputUnicodeString tail{text.data+uint64_t(basename)*2,text.bytes-basename*2u};
        baseAtom=call(services.addAtom,table,tail);
        if(!baseAtom){call(services.releaseAtom,table,atom);return;}
    }else{baseAtom=call(services.grabAtom,table,atom);basename=0;}
    auto rollback=[&]{call(services.releaseAtom,table,atom);call(services.releaseAtom,table,baseAtom);};
    const auto process=read<uint64_t>(state.currentThread,0x88),instance=read<uint64_t>(request,0x18);
    const auto found=findInputClass(process,atom,instance);
    const auto local=read<uint32_t>(request,0xc);
    if(found&&(bool(read<uint32_t>(found,0x24))!=!local)){error(state,0xc0010582);rollback();return;}
    const auto classBytes=read<uint16_t>(request,0x28),windowBytes=read<uint16_t>(request,0x2a);
    if(classBytes>0x1000||windowBytes>0x1000){error(state,0xc000000d);rollback();return;}
    const auto type=call(services.allocateMemory,uint64_t(0x40));if(!type){rollback();return;}
    write(type,0x18,call(services.grabObject,process));write(type,0x20,uint32_t(0));write(type,0x24,local);
    const auto shared=call(services.allocateShared,uint64_t(0x220)+classBytes);write(type,0x38,shared);
    if(!shared){call(services.freeMemory,type);rollback();return;}
    const auto sequence=read<uint64_t>(shared-0x10);
    if(sequence&1u)throw std::logic_error("input class odd shared sequence");write(shared-0x10,0,sequence+1u);
    std::memcpy(reinterpret_cast<void*>(shared+0x20),reinterpret_cast<void*>(text.data),text.bytes);
    write(shared,0x18,basename);write(shared,0x1c,text.bytes);write(shared,0,baseAtom);write(shared,0x10,instance);
    write(shared,4,read<uint32_t>(request,0x14));write(shared,0xc,uint32_t(windowBytes));write(shared,8,uint32_t(classBytes));
    std::memset(reinterpret_cast<void*>(shared+0x220),0,classBytes);
    if(read<uint64_t>(shared-0x10)!=sequence+1u)throw std::logic_error("input class concurrent shared write");write(shared-0x10,0,sequence+2u);
    const auto head=process+0x138;
    if(local){
        const auto next=read<uint64_t>(head);write(type,0,std::array<uint64_t,2>{next,head});
        write(next,8,type);write(head,0,type);
    }else{
        write(type,0,head);write(type,8,read<uint64_t>(head,8));write(read<uint64_t>(head,8),0,type);write(head,8,type);
    }
    write(type,0x28,atom);write(type,0x30,read<uint64_t>(request,0x20));
    const auto locator=call(services.sharedLocator,read<uint64_t>(type,0x38));write(reply,8,locator);
    write(reply,0x18,baseAtom);
}
void removeInputClass(uint64_t request,uint64_t reply,InputObjectState& state,InputClassServices& services){
    const auto text=name(state);const auto table=call(services.atomTable);auto atom=read<uint32_t>(request,0xc);
    if(!atom)atom=call(services.findAtom,table,text);
    const auto type=findInputClass(read<uint64_t>(state.currentThread,0x88),atom,read<uint64_t>(request,0x10));
    if(!type){error(state,0xc0010583);return;}
    if(read<uint32_t>(type,0x20)){error(state,0xc0010584);return;}
    write(reply,8,read<uint64_t>(type,0x30));destroyInputClass(type,services);
}
}
