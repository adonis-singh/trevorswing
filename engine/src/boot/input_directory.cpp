#include "input_directory.h"
#include <bit>
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(F& f,A&&... a){
    if(!f)throw std::logic_error("input directory lookup provider required");return f(std::forward<A>(a)...);
}
void error(InputDirectoryState& s,uint32_t value){
    auto& objects=s.handles.objects;objects.error=value;if(objects.currentThread)write(objects.currentThread,0x170,value);
}
uint32_t error(const InputDirectoryState& s){
    const auto& objects=s.handles.objects;return objects.currentThread?read<uint32_t>(objects.currentThread,0x170):objects.error;
}
void increment(int32_t& value,uint32_t delta){value=std::bit_cast<int32_t>(std::bit_cast<uint32_t>(value)+delta);}
}
uint64_t inputRootDirectory(InputDirectoryState& s){
    if(!s.rootDirectory)throw std::logic_error("input directory root producer required");
    return grabInputObject(s.rootDirectory);
}
uint64_t lookupInputNamedObject(uint64_t root,const InputUnicodeString& input,uint32_t attributes,
                                InputUnicodeString* remaining,InputDirectoryState& s,InputDirectoryServices& v){
    InputUnicodeString name;std::memcpy(&name,&input,sizeof name);
    InputUnicodeString* cursor=nullptr;
    if(root){
        if(name.bytes){
            if(read<uint16_t>(name.data)==0x5c){error(s,0xc000003b);return 0;}
            cursor=&name;
        }
        root=grabInputObject(root);
    }else{
        if(!name.bytes||read<uint16_t>(name.data)!=0x5c){error(s,0xc000003b);return 0;}
        name.data+=2;name.bytes-=2;root=inputRootDirectory(s);
        if(name.bytes)cursor=&name;
    }
    if(s.recursion>32){error(s,0xc000000d);releaseInputObject(root,v.objects);return 0;}
    error(s,0);increment(s.recursion,1);
    auto object=root;
    for(;;){
        const auto next=call(v.lookupName,read<uint64_t>(read<uint64_t>(object,8),0x70),object,cursor,attributes,root);
        if(!next)break;
        releaseInputObject(object,v.objects);object=next;
    }
    increment(s.recursion,UINT32_MAX);
    if(error(s)){releaseInputObject(object,v.objects);return 0;}
    if(remaining)std::memcpy(remaining,&name,sizeof name);
    return object;
}
uint64_t openInputNamedObject(uint64_t root,uint64_t ops,const InputUnicodeString& name,uint32_t attributes,
                              InputDirectoryState& s,InputDirectoryServices& v){
    InputUnicodeString remaining;
    const auto object=lookupInputNamedObject(root,name,attributes,&remaining,s,v);if(!object)return 0;
    if(remaining.bytes)error(s,0xc0000034);
    else if(ops&&read<uint64_t>(object,8)!=ops)error(s,0xc0000024);
    else return object;
    releaseInputObject(object,v.objects);return 0;
}
uint32_t openInputObject(uint64_t process,uint32_t rootHandle,uint32_t access,uint64_t ops,
                         const InputUnicodeString& name,uint32_t attributes,InputDirectoryState& s,InputDirectoryServices& v){
    if(name.bytes>0xfffd){error(s,0xc0000033);return 0;}
    uint64_t root=0;
    if(rootHandle){
        root=inputKernelObject(process,rootHandle,0,name.bytes?s.directoryOps:0,s.handles,v.handles);
        if(!root)return 0;
    }
    const auto object=openInputNamedObject(root,ops,name,attributes,s,v);
    uint32_t handle=0;
    if(object){handle=allocateInputHandle(process,object,access,attributes,s.handles,v.handles);releaseInputObject(object,v.objects);}
    if(root)releaseInputObject(root,v.objects);
    return handle;
}
void openInputDirectory(uint64_t request,uint64_t reply,InputDirectoryState& s,InputDirectoryServices& v){
    const auto current=s.handles.objects.currentThread;
    InputUnicodeString name;name.data=read<uint64_t>(current,0x1b8);name.bytes=read<uint32_t>(current,0x17c)&0xfffffffeu;
    const auto result=openInputObject(read<uint64_t>(current,0x88),read<uint32_t>(request,0x14),read<uint32_t>(request,0xc),
        s.directoryOps,name,read<uint32_t>(request,0x10),s,v);
    write(reply,8,result);
}
}
