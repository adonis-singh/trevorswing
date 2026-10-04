// Installed GE-Proton11-3 ntdll.so NtQueryInformationProcess3a160, class31 branch.
#pragma once
#include <cstdint>
#include <functional>

namespace tse::boot {
struct ProcessDebugReply {
    uint32_t status,debugObject,debugFlags;
};
struct ProcessDebugServices {
    // Native server get_process_debug_info request10. The provider resolves the
    // actual process handle and owns its debugger/object lifetime. All reply
    // fields stay required even on failure; no captured/zero process answers.
    std::function<ProcessDebugReply(uint32_t handle)> information;
    // Native success closes the sign-extended reply object before returnLength
    // is written. Its status is discarded, but the operation is still required.
    std::function<uint32_t(uint64_t handle)> close;
};
// Supports only class31, with native ULONG truncation and store/call ordering.
// Other classes fail explicitly. No installed library executes at runtime.
uint32_t queryProcessDebug(uint64_t handle,uint32_t informationClass,uint64_t output,
                           uint32_t size,uint64_t returnLength,ProcessDebugServices&);
}
