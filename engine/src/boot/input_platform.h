// Actual physical providers for native28d40/34940/34a60 and poll registration.
#pragma once
#include "input_kernel.h"
#include "input_token.h"
#include "tse/platform_file.h"

namespace tse::boot {
// The borrowed file owner outlives every call and guest worker. Fsync callbacks
// remain explicit: a real fallback requiring one stops if it is unbound.
InputSyncServices inputSyncPlatformServices(PlatformFile&,
    std::function<int32_t(uint32_t,uint32_t)> allocateFsync={},
    std::function<void(uint32_t)> freeFsync={});
InputFdEventServices inputFdPlatformServices(PlatformFile&);
InputFdLifetimeServices inputFdLifetimePlatformServices(PlatformFile&,
    std::function<void(uint64_t)> releaseObject,std::function<void(uint64_t)> freeMemory);
// Bind only physical poll/close leaves. Canonical object/heap/ref providers and
// native sync/device callbacks are supplied by the actual kernel owner.
void bindInputKernelPlatform(InputKernelObjectServices&,PlatformFile&);
// Only actual standard FILE/parser/error leaves are supplied. UID/security and
// canonical object lifetime are required providers, never selected answers.
InputTokenServices inputTokenPlatformServices(InputObjectServices objects,
    std::function<uint32_t()> userId,
    std::function<int32_t(uint64_t,uint32_t)> validDescriptor={},
    std::function<int32_t(uint64_t,uint64_t,uint32_t,uint64_t)> setDescriptor={});
}
