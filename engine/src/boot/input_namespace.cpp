#include "input_namespace.h"
#include <array>
#include <cstdio>
#include <stdexcept>

namespace tse::boot {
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
}
