// Actual physical providers for native28d40/34940/34a60 and poll registration.
#pragma once
#include "input_kernel.h"
#include "tse/platform_file.h"

namespace tse::boot {
// The borrowed file owner outlives every call and guest worker. Fsync callbacks
// remain explicit: a real fallback requiring one stops if it is unbound.
InputSyncServices inputSyncPlatformServices(PlatformFile&,
    std::function<int32_t(uint32_t,uint32_t)> allocateFsync={},
    std::function<void(uint32_t)> freeFsync={});
InputFdEventServices inputFdPlatformServices(PlatformFile&);
// Bind only physical poll/close leaves. Canonical object/heap/ref providers and
// native sync/device callbacks are supplied by the actual kernel owner.
void bindInputKernelPlatform(InputKernelObjectServices&,PlatformFile&);
}
