#include "input_desktop.h"
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,uint64_t off=0){T v;std::memcpy(&v,reinterpret_cast<const void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,uint64_t off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(const F& f,const char* name,A&&... a){
    if(!f)throw std::runtime_error(std::string("required input Desktop service: ")+name);
    return f(std::forward<A>(a)...);
}
void error(InputDesktopState& s,uint32_t value){
    s.objects.error=value;if(s.objects.currentThread)write(s.objects.currentThread,0x170,value);
}
[[noreturn]] void assertion(InputDesktopServices& v,uint32_t line){
    call(v.assertion,"native assertion",line);throw std::runtime_error("input Desktop assertion returned");
}
uint32_t allocateEntry(uint64_t table,uint64_t object,uint32_t access,InputDesktopState& s,InputDesktopServices& v){
    uint32_t index=read<uint32_t>(table,0x58),last=read<uint32_t>(table,0x54);
    auto entries=read<uint64_t>(table,0x60);
    auto slot=entries+uint64_t(int64_t(int32_t(index)))*16;
    while(int32_t(index)<=int32_t(last)){
        if(!read<uint64_t>(slot))break;
        ++index;slot+=16;
    }
    if(int32_t(index)>int32_t(last)){
        const auto capacity=read<uint32_t>(table,0x50);
        if(int32_t(capacity)<=int32_t(index)){
            auto grown=capacity*2;
            if(int32_t(grown)>0xffffff)grown=0xffffff;
            if(grown==capacity){error(s,0xc000009a);return 0;}
            entries=call(v.reallocate,"reallocate kernel handle entries",entries,uint64_t(int64_t(int32_t(grown)))*16);
            if(!entries){error(s,0xc000009a);return 0;}
            write(table,0x50,grown);write(table,0x60,entries);
            slot=entries+uint64_t(int64_t(int32_t(index)))*16;
        }
        write(table,0x54,index);
    }
    write(table,0x58,index+1);
    write(object,4,read<uint32_t>(object,4)+1);
    auto type=read<uint64_t>(read<uint64_t>(object,8),8);
    write(type,0x2c,read<uint32_t>(type,0x2c)+1);
    // Native rereads the ops/type after incrementing its live handle counter.
    type=read<uint64_t>(read<uint64_t>(object,8),8);
    const auto live=read<uint32_t>(type,0x2c),peak=read<uint32_t>(type,0x34);
    write(type,0x34,peak<live?live:peak);
    const auto grabbed=grabInputObject(object);
    write(slot,8,access);write(slot,0,grabbed);return (index+1)*4;
}
uint64_t beginShared(uint64_t shared,uint32_t line,InputDesktopServices& v){
    const auto seq=read<uint64_t>(shared-0x10);
    if(seq&1)assertion(v,line);
    write(shared-0x10,0,seq+1);return seq;
}
void endShared(uint64_t shared,uint64_t seq,uint32_t line,InputDesktopServices& v){
    if(read<uint64_t>(shared-0x10)!=seq+1)assertion(v,line);
    write(shared-0x10,0,seq+2);
}
}
uint64_t inputKernelHandle(uint64_t table,uint32_t handle,const InputDesktopState& s){
    const auto decoded=handle^0x544a4def;
    if(decoded<=0x3fffffc){table=s.globalHandleTable;handle=decoded;}
    if(!table)return 0;
    const auto shifted=handle>>2;if(!shifted)return 0;
    const auto index=shifted-1;
    if(int32_t(index)>read<int32_t>(table,0x54))return 0;
    const auto slot=read<uint64_t>(table,0x60)+uint64_t(index)*16;
    return read<uint64_t>(slot)?slot:0;
}
uint64_t inputKernelObject(uint64_t process,uint32_t handle,uint32_t access,uint64_t ops,
                            InputDesktopState& s,InputDesktopServices& v){
    uint64_t object=0;
    switch(handle){
    case 0xfffffffa:object=call(v.impersonationToken,"thread impersonation token",s.objects.currentThread);break;
    case 0xfffffffb:object=read<uint64_t>(s.objects.currentThread,0x268);break;
    case 0xfffffffc:object=read<uint64_t>(read<uint64_t>(s.objects.currentThread,0x88),0x170);break;
    case 0xfffffffe:object=s.objects.currentThread;break;
    case 0xffffffff:case 0x7fffffff:object=read<uint64_t>(s.objects.currentThread,0x88);break;
    default:break;
    }
    if(object){
        if(ops&&read<uint64_t>(object,8)!=ops){error(s,0xc0000024);return 0;}
        return grabInputObject(object);
    }
    const auto entry=inputKernelHandle(read<uint64_t>(process,0x88),handle,s);
    if(!entry){error(s,0xc0000008);return 0;}
    object=read<uint64_t>(entry);
    if(ops&&read<uint64_t>(object,8)!=ops){error(s,0xc0000024);return 0;}
    if((read<uint32_t>(entry,8)&access)!=access){error(s,0xc0000022);return 0;}
    return grabInputObject(object);
}
uint32_t allocateInputHandleEntry(uint64_t process,uint64_t object,uint32_t access,uint32_t attributes,
                                  InputDesktopState& s,InputDesktopServices& v){
    if(access&0xc000000)assertion(v,0x105);
    const auto table=read<uint64_t>(process,0x88);
    if(attributes&2)access|=0x4000000;
    if(!table){error(s,0xc000010a);return 0;}
    return allocateEntry(table,object,access,s,v);
}
uint32_t allocateInputHandle(uint64_t process,uint64_t object,uint32_t access,uint32_t attributes,
                             InputDesktopState& s,InputDesktopServices& v){
    access=call(v.mapAccess,"object map access",read<uint64_t>(read<uint64_t>(object,8),0x50),object,access)&0xf3ffffff;
    if(!access){error(s,0xc0000022);return 0;}
    if(!call(v.checkAccess,"object security access",uint64_t(0),object,access))return 0;
    return allocateInputHandleEntry(process,object,access,attributes,s,v);
}
uint64_t inputDesktopObject(uint64_t process,uint32_t handle,uint32_t access,const InputDesktopOps& o,
                             InputDesktopState& s,InputDesktopServices& v){return inputKernelObject(process,handle,access,o.desktop,s,v);}
uint64_t inputThreadDesktop(uint64_t thread,uint32_t access,const InputDesktopOps& o,
                             InputDesktopState& s,InputDesktopServices& v){
    return inputDesktopObject(read<uint64_t>(thread,0x88),read<uint32_t>(thread,0x240),access,o,s,v);
}
void addInputDesktopThread(uint64_t desktop,uint64_t thread,InputDesktopServices& v){
    const auto link=thread+0x78,head=desktop+0x68;
    write(thread,0x78,head);const auto tail=read<uint64_t>(desktop,0x70);
    write(thread,0x80,tail);write(tail,0,link);write(desktop,0x70,link);
    call(v.hookCount,"add Desktop hook count",desktop,thread,int32_t(1));
    if(!(read<uint8_t>(read<uint64_t>(thread,0x88),0xf0)&1)){
        const auto timeout=read<uint64_t>(desktop,0xd0);
        write(desktop,0xec,read<uint32_t>(desktop,0xec)+1);
        if(timeout){call(v.removeTimeout,"remove Desktop timeout",timeout);write(desktop,0xd0,uint64_t(0));}
    }
    if(read<uint64_t>(read<uint64_t>(desktop,0x48),0x70)==desktop)
        call(v.rawInputProcess,"set raw input process",read<uint64_t>(thread,0x88),int32_t(1));
}
void setInputThreadDefaultDesktop(uint64_t thread,uint64_t desktop,uint32_t handle,InputDesktopServices& v){
    if(read<uint32_t>(thread,0x240))return;
    write(thread,0x240,handle);addInputDesktopThread(desktop,thread,v);
}
void setInputProcessDefaultDesktop(uint64_t process,uint64_t desktop,uint32_t handle,InputDesktopServices& v){
    if(read<uint32_t>(process,0x16c)==handle)return;
    write(process,0x16c,handle);
    const auto head=process+0x68;auto link=read<uint64_t>(head);
    while(link!=head){
        const auto thread=link-0x68;
        if(!read<uint32_t>(thread,0x240)){write(thread,0x240,handle);addInputDesktopThread(desktop,thread,v);}
        link=read<uint64_t>(thread,0x68);
    }
}
int32_t setInputDesktop(uint64_t station,uint64_t desktop,InputDesktopState& s,InputDesktopServices& v){
    if(!(read<uint8_t>(station,0x48)&1))return 0;
    const auto old=read<uint64_t>(station,0x70);
    if(desktop){write(desktop,0x50,s.currentTime);if(old==desktop)return 1;}
    else if(!old)return 1;
    auto notify=[&](uint64_t object,int32_t enabled){
        const auto head=object+0x68;auto link=read<uint64_t>(head);
        while(link!=head){const auto thread=link-0x78;
            call(v.rawInputProcess,"set raw input process",read<uint64_t>(thread,0x88),enabled);
            link=read<uint64_t>(thread,0x78);
        }
    };
    if(old)notify(old,0);
    write(station,0x70,desktop);if(desktop)notify(desktop,1);return 1;
}
void createInputDesktop(uint64_t request,uint64_t reply,const InputDesktopOps& o,
                        InputDesktopState& s,InputDesktopServices& v){
    const auto current=s.objects.currentThread;
    const InputUnicodeString name{read<uint64_t>(current,0x1b8),read<uint32_t>(current,0x17c)&~1u};
    write(reply,8,uint32_t(0));
    if(!name.bytes){error(s,0xc0000008);return;}
    const auto process=read<uint64_t>(current,0x88);
    const auto station=inputKernelObject(process,read<uint32_t>(process,0x168),8,o.winstation,s,v);
    if(!station)return;
    auto flags=read<uint32_t>(request,0xc);
    const auto desktop=call(v.namedObject,"create named Desktop",station,o.desktop,name,read<uint32_t>(request,0x14),uint64_t(0));
    if(!desktop){call(v.releaseObject,"release WinStation",station);return;}
    const auto status=s.objects.currentThread?read<uint32_t>(s.objects.currentThread,0x170):s.objects.error;
    if(status==0x40000000){
        const auto shared=read<uint64_t>(desktop,0x150),seq=beginShared(shared,0x151,v);
        write(shared,0,(flags&0xc0000000)|read<uint32_t>(shared));
        endShared(shared,seq,0x155,v);error(s,0);
    }else{
        if(flags<=0x3fffffff){
            const auto old=inputThreadDesktop(s.objects.currentThread,0,o,s,v);
            if(old){flags|=read<uint32_t>(read<uint64_t>(old,0x150))&0xc0000000;
                call(v.releaseObject,"release prior Desktop",old);}
        }
        const auto grabbed=grabInputObject(station);
        write(desktop,0xa8,uint64_t(0));write(desktop,0x48,grabbed);
        std::memset(reinterpret_cast<void*>(desktop+0x78),0,0x30);
        write(desktop,0x58,station+0x60);
        write(desktop,0x68,std::array<uint64_t,2>{desktop+0x68,desktop+0x68});
        std::memset(reinterpret_cast<void*>(desktop+0xf8),0,0x50);
        for(auto off:{0xd0,0xd8,0xe0,0xe8,0x148})write(desktop,off,uint64_t(0));
        write(desktop,0xf0,uint8_t(0));
        const auto tail=read<uint64_t>(station,0x68);
        write(desktop,0x60,tail);write(tail,0,desktop+0x58);write(station,0x68,desktop+0x58);
        write(desktop,0xb0,std::array<uint64_t,2>{desktop+0xb0,desktop+0xb0});
        write(desktop,0xc0,std::array<uint64_t,2>{desktop+0xc0,desktop+0xc0});
        const auto shared=call(v.allocateShared,"allocate Desktop shared",uint64_t(0x130));
        write(desktop,0x150,shared);
        if(!shared){call(v.releaseObject,"release Desktop",desktop);call(v.releaseObject,"release WinStation",station);return;}
        const auto seq=beginShared(shared,0x13f,v);
        write(shared,0,flags);std::memset(reinterpret_cast<void*>(shared+4),0,0x11c);
        write(shared,0x128,uint64_t(1));write(shared,0x120,read<uint64_t>(station,0xa0));
        endShared(shared,seq,0x14d,v);
    }
    if(!read<uint64_t>(station,0x70))setInputDesktop(station,desktop,s,v);
    const auto actualProcess=read<uint64_t>(s.objects.currentThread,0x88);
    const auto handle=allocateInputHandle(actualProcess,desktop,read<uint32_t>(request,0x10),read<uint32_t>(request,0x14),s,v);
    write(reply,8,handle);
    call(v.releaseObject,"release Desktop",desktop);call(v.releaseObject,"release WinStation",station);
}
}
