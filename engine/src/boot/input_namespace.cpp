#include "input_namespace.h"
#include <array>
#include <cstdio>
#include <cstring>
#include <stdexcept>

namespace tse::boot {
namespace {
template<class T>T read(uint64_t p,unsigned offset=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+offset),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned offset,T v){std::memcpy(reinterpret_cast<void*>(p+offset),&v,sizeof v);}
uint32_t validateAttributes(uint64_t attributes){
    if(!attributes||read<uint32_t>(attributes)!=0x30)return 0xc000000d;
    const auto name=read<uint64_t>(attributes,0x10);
    if(!name)return read<uint64_t>(attributes,8)?0xc0000033u:0u;
    if(read<uint64_t>(name,8)&1u)return 0x80000002;
    return read<uint16_t>(name)&1u?0xc0000033u:0u;
}
}
uint64_t openInputWindowStationDirectory(InputNamespaceServices& services){
    if(!services.sessionId)throw std::logic_error("actual input client session provider required");
    const auto session=services.sessionId();
    // Installed win32u readonly194068. snprintf's64B bound and signed byte→
    // UTF16 expansion are retained; the terminating code unit counts in Max.
    std::array<char,64> path;
    std::snprintf(path.data(),path.size(),"\\Sessions\\%u\\Windows\\WindowStations",session);
    std::array<uint16_t,64> wide;unsigned count=0;
    do{wide[count]=uint16_t(int16_t(int8_t(path[count])));}while(path[count++]);
    const auto bytes=uint16_t(count*2);
    const InputDirectoryAttributes attributes{{reinterpret_cast<uint64_t>(wide.data()),uint16_t(bytes-2)},bytes,0x30,0,0,0,0};
    if(!services.openDirectory)throw std::logic_error("actual NtOpenDirectoryObject provider required");
    const auto result=services.openDirectory(6,attributes);
    return result.status?0:result.handle;
}
uint32_t openInputDirectoryObject(uint64_t& output,uint32_t access,uint64_t attributes,
                                  InputDirectoryServerServices& services){
    output=0;
    if(const auto status=validateAttributes(attributes))return status;
    std::array<uint8_t,64> request{};
    const auto packet=reinterpret_cast<uint64_t>(request.data());
    const auto root=read<uint64_t>(attributes,8);
    const auto signedRoot=uint64_t(int64_t(int32_t(uint32_t(root))));
    write(packet,0,uint32_t(0xf4));write(packet,0xc,access);
    write(packet,0x10,read<uint32_t>(attributes,0x18));
    write(packet,0x14,uint32_t(signedRoot==root?root:uint64_t(0xfffffff0u)));
    std::span<const uint8_t> name;
    if(const auto text=read<uint64_t>(attributes,0x10)){
        if(const auto bytes=read<uint16_t>(text)){
            name={reinterpret_cast<const uint8_t*>(read<uint64_t>(text,8)),bytes};
            write(packet,4,uint32_t(bytes));
        }
    }
    if(!services.call)throw std::logic_error("actual input directory server requestf4 provider required");
    const auto status=services.call(request,name);
    output=uint64_t(int64_t(read<int32_t>(packet,8)));
    return status;
}
}
