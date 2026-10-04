// Installed win32u get_winstations_dir_handle1683a0: actual session and NT directory providers.
#pragma once
#include "input_classes.h"
#include <array>
#include <cstdint>
#include <functional>
#include <span>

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
struct InputDirectoryServerServices {
    // Native requestf4's defined64B union and borrowed name bytes. The actual
    // server writes reply handle+8 even on failure; namespace/transport required.
    std::function<uint32_t(std::array<uint8_t,64>& request,std::span<const uint8_t> name)> call;
};
// Complete ntdll5a190/56970, with actual NT OBJECT_ATTRIBUTES/UNICODE_STRING
// layouts. Output is cleared before validation, then signed reply handle stored.
uint32_t openInputDirectoryObject(uint64_t& output,uint32_t access,uint64_t attributes,
                                  InputDirectoryServerServices&);
}
