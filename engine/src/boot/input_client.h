// Installed win32u winstation_init16a500, actual client launch/context providers.
#pragma once
#include "input_namespace.h"

namespace tse::boot {
struct InputClientLaunchParameters {
    uint16_t desktopBytes;
    const uint16_t* desktop;
    const uint16_t* imagePath; // actual NUL-terminated launch image path
};
struct InputClientContext {
    const InputClientLaunchParameters* parameters;
    uint32_t threadId; // actual initialized client/native thread identity
};
struct InputClientWindowServices {
    std::function<InputClientContext()> context;
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(uint64_t)> free;
    std::function<uint64_t()> processWindowStation,windowStationDirectory;
    std::function<uint64_t(uint32_t thread)> threadDesktop;
    // Native station/device/layout/options and Desktop device/mode/flags are
    // all explicitly0 in this parent. Providers retain those native arguments.
    std::function<uint64_t(const InputDirectoryAttributes&,uint32_t access)> createWindowStation,createDesktop;
    std::function<void(uint64_t)> setProcessWindowStation,setThreadDesktop,close;
    std::function<void(uint64_t station,uint32_t index,uint64_t bytes,uint32_t size)> setObjectInformation;
    std::function<int32_t(uint64_t a,uint64_t b)> compareInsensitive;
    std::function<uint64_t(const char* key)> openCurrentUserKey;
    std::function<uint64_t(uint64_t root,const InputUnicodeString& name)> openRegistryKey;
    std::function<int32_t(uint64_t key,const char* value,uint64_t output,uint32_t bytes)> queryRegistryAscii;
};
// Borrows actual launch parameters rather than constructing a substitute PEB.
// Current context is re-queried only at the original NtCurrentTeb boundaries.
void initializeInputWindowStation(InputClientWindowServices&);
}
