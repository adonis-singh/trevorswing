#include "input_names.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input named object provider required");return f(std::forward<A>(a)...);
}
void error(InputDirectoryState& s,uint32_t value){
    s.handles.objects.error=value;
    if(s.handles.objects.currentThread)write(s.handles.objects.currentThread,0x170,value);
}
// Native failure cleanup does not call the object's destructor or unlink virtual.
void discard(uint64_t object,InputObjectServices& services){
    call(services.free,read<uint64_t>(object,0x28));
    const auto type=read<uint64_t>(read<uint64_t>(object,8),8);
    write(type,0x28,read<uint32_t>(type,0x28)-1u);
    const auto previous=read<uint64_t>(object,0x40);
    write(read<uint64_t>(object,0x38),8,previous);
    write(previous,0,read<uint64_t>(object,0x38));
    call(services.free,object);
}
uint64_t security(uint64_t object,uint64_t descriptor,InputDirectoryState& s,
                  InputNamedObjectServices& services){
    const auto current=s.handles.objects.currentThread;
    if(!current)throw std::logic_error("input named object current process token required");
    return call(services.setSecurity,descriptor,read<uint64_t>(object,0x28),uint32_t(15),
                read<uint64_t>(read<uint64_t>(current,0x88),0x170));
}
uint64_t permanent(uint64_t object,uint32_t attributes){
    if(attributes&0x10u){
        const auto refs=read<uint32_t>(object);
        write(object,0x30,uint8_t(read<uint8_t>(object,0x30)|1u));
        if(refs>0x7ffffffeu)throw std::logic_error("input object reference overflow");
        write(object,0,refs+1u);
    }
    return object;
}
}
uint64_t createInputNamedObject(uint64_t root,uint64_t ops,const InputUnicodeString* name,
                               uint32_t attributes,uint64_t descriptor,InputDirectoryState& s,
                               InputDirectoryServices& services,InputNamedObjectServices& named){
    error(s,0);
    if(!name||!name->bytes){
        const auto object=allocateInputObject(ops,s.handles.objects,services.objects);if(!object)return 0;
        if(descriptor){
            const auto value=security(object,descriptor,s,named);
            if(!value){discard(object,services.objects);return 0;}
            call(services.objects.free,read<uint64_t>(object,0x28));write(object,0x28,value);
        }
        return permanent(object,attributes);
    }
    InputUnicodeString remaining;
    const auto directory=lookupInputNamedObject(root,*name,attributes,&remaining,s,services);if(!directory)return 0;
    if(!remaining.bytes){
        if(!(attributes&0x80u)){
            releaseInputObject(directory,services.objects);error(s,0xc0000035);return 0;
        }
        if(read<uint64_t>(directory,8)!=ops){
            releaseInputObject(directory,services.objects);error(s,0xc0000024);return 0;
        }
        error(s,0x40000000);return directory;
    }
    const auto bytes=remaining.bytes;
    const auto record=allocateInputMemory(uint64_t(bytes)+0x26,s.handles.objects,services.objects);
    if(!record){releaseInputObject(directory,services.objects);return 0;}
    write(record,0x18,uint64_t(0));write(record,0x20,bytes);
    std::memcpy(reinterpret_cast<void*>(record+0x24),reinterpret_cast<void*>(remaining.data),bytes);
    const auto object=allocateInputObject(ops,s.handles.objects,services.objects);
    if(object){
        if(descriptor){
            const auto value=security(object,descriptor,s,named);
            if(!value){discard(object,services.objects);
                call(services.objects.free,record);releaseInputObject(directory,services.objects);return 0;}
            call(services.objects.free,read<uint64_t>(object,0x28));write(object,0x28,value);
        }
        if(call(named.linkName,read<uint64_t>(read<uint64_t>(object,8),0x78),object,record,directory)){
            write(record,0x10,object);write(object,0x20,record);
            releaseInputObject(directory,services.objects);return permanent(object,attributes);
        }
        discard(object,services.objects);
    }
    call(services.objects.free,record);releaseInputObject(directory,services.objects);return 0;
}
}
