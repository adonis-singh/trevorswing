// Installed win32u get_winstations_dir_handle1683a0: actual session and NT directory providers.
#pragma once
#include "input_classes.h"
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputDirectoryAttributes {
    InputUnicodeString name;
    uint16_t maximumBytes;
    uint32_t length,attributes;
    uint64_t root,securityDescriptor,securityQualityOfService;
};
struct InputDirectoryResult {uint32_t status;uint64_t handle;};
struct InputNamespaceServices {
    // Actual initialized client PEB.SessionId (+2c0), produced by the server
    // process/session handshake. No OS PID, selected session or synthetic PEB.
    std::function<uint32_t()> sessionId;
    std::function<InputDirectoryResult(uint32_t access,const InputDirectoryAttributes&)> openDirectory;
};
uint64_t openInputWindowStationDirectory(InputNamespaceServices&);
}
