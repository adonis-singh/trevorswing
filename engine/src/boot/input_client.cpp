#include "input_client.h"
#include <cstring>
#include <stdexcept>
#include <utility>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned offset=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+offset),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned offset,T v){std::memcpy(reinterpret_cast<void*>(p+offset),&v,sizeof v);}
template<class F,class... A>decltype(auto) call(const char* name,F& f,A&&... a){
    if(!f)throw std::logic_error(name);return f(std::forward<A>(a)...);
}
uint64_t end(uint64_t p){while(read<uint16_t>(p))p+=2;return p;}
constexpr std::array<uint16_t,8> station{'W','i','n','S','t','a','0',0},desktop{'D','e','f','a','u','l','t',0};
InputDirectoryAttributes attributes(uint64_t name,uint64_t root){
    const auto bytes=uint16_t(end(name)-name);
    return {{name,bytes},bytes,0x30,0xc0,root,0,0};
}
}
void initializeInputWindowStation(InputClientWindowServices& s){
    const auto initial=call("input client launch context required",s.context);
    const auto* parameters=initial.parameters;
    const auto desktopBytes=parameters->desktopBytes;
    uint64_t copy=0,name=0,explicitStation=0,root=0;
    alignas(8) std::array<uint8_t,0x1000> buffer;
    const auto bufferPointer=reinterpret_cast<uint64_t>(buffer.data());
    const auto stationName=reinterpret_cast<uint64_t>(station.data()),defaultName=reinterpret_cast<uint64_t>(desktop.data());
    auto configureDesktop=[&]{
        const auto current=call("input client launch context required",s.context);
        auto image=reinterpret_cast<uint64_t>(current.parameters->imagePath),last=uint64_t(0);
        for(auto p=image;;p+=2){const auto c=read<uint16_t>(p);if(c=='/')last=p;if(!c)break;}
        if(last)image=last+2;last=0;
        for(auto p=image;;p+=2){const auto c=read<uint16_t>(p);if(c=='\\')last=p;if(!c)break;}
        if(last)image=last+2;
        const auto count=uint32_t((end(image)-image)/2);
        if(count>0x104)return defaultName;
        std::memcpy(buffer.data(),reinterpret_cast<void*>(image),uint64_t(count)*2);
        // Installed readonly1830b5: signed ASCII bytes expanded through NUL.
        const char suffix[]="\\Explorer";auto tail=bufferPointer+uint64_t(count)*2;
        for(unsigned i=0;;++i){write(tail,i*2,uint16_t(int16_t(int8_t(suffix[i]))));if(!suffix[i])break;}
        auto key=call("input client HKCU registry provider required",s.openCurrentUserKey,"Software\\Wine\\AppDefaults");
        if(key){
            const InputUnicodeString subkey{bufferPointer,uint32_t(end(bufferPointer)-bufferPointer)};
            const auto child=call("input client registry key provider required",s.openRegistryKey,key,subkey);
            call("input client NtClose provider required",s.close,key);
            if(child){
                const auto queried=call("input client registry value provider required",s.queryRegistryAscii,child,"Desktop",bufferPointer,uint32_t(0x1000));
                call("input client NtClose provider required",s.close,child);
                if(queried)return bufferPointer+12;
            }
        }
        key=call("input client HKCU registry provider required",s.openCurrentUserKey,"Software\\Wine\\Explorer");
        if(!key)return defaultName;
        const auto queried=call("input client registry value provider required",s.queryRegistryAscii,key,"Desktop",bufferPointer,uint32_t(0x1000));
        call("input client NtClose provider required",s.close,key);
        return queried?bufferPointer+12:defaultName;
    };
    if(!desktopBytes){
        if(call("input client process WindowStation provider required",s.processWindowStation)){
            const auto current=call("input client launch context required",s.context);
            if(call("input client thread Desktop provider required",s.threadDesktop,current.threadId)){
                call("input client NtClose provider required",s.close,uint64_t(0));
                call("input client heap free provider required",s.free,uint64_t(0));return;
            }
            name=configureDesktop();
        }else explicitStation=stationName;
    }else{
        copy=call("input client heap allocator required",s.allocate,uint64_t(desktopBytes)+2);
        std::memcpy(reinterpret_cast<void*>(copy),parameters->desktop,desktopBytes);
        write(copy,uint32_t(parameters->desktopBytes>>1)*2,uint16_t(0));
        auto p=copy;while(read<uint16_t>(p)&&read<uint16_t>(p)!='\\')p+=2;
        if(read<uint16_t>(p)=='\\'){write(p,0,uint16_t(0));explicitStation=copy;name=p+2;}
        else{explicitStation=stationName;name=copy;}
    }
    if(explicitStation){
        auto a=attributes(explicitStation,0);
        root=call("input client WindowStation directory provider required",s.windowStationDirectory);a.root=root;
        const auto created=call("input client create WindowStation provider required",s.createWindowStation,a,uint32_t(0xf037f));
        if(created){
            call("input client set WindowStation provider required",s.setProcessWindowStation,created);
            if(explicitStation==stationName||!call("input client case comparison provider required",s.compareInsensitive,explicitStation,stationName)){
                const std::array<uint32_t,3> flags{0,0,1};
                call("input client object information provider required",s.setObjectInformation,created,uint32_t(1),reinterpret_cast<uint64_t>(flags.data()),uint32_t(12));
            }
        }
        if(!copy){
            const auto current=call("input client launch context required",s.context);
            if(call("input client thread Desktop provider required",s.threadDesktop,current.threadId)){
                call("input client NtClose provider required",s.close,root);call("input client heap free provider required",s.free,copy);return;
            }
        }
        if(!name)name=configureDesktop();
    }
    auto a=attributes(name,root);
    if(!root){root=call("input client WindowStation directory provider required",s.windowStationDirectory);a.root=root;}
    if(const auto created=call("input client create Desktop provider required",s.createDesktop,a,uint32_t(0xf01ff)))
        call("input client set thread Desktop provider required",s.setThreadDesktop,created);
    call("input client NtClose provider required",s.close,root);
    call("input client heap free provider required",s.free,copy);
}
}
