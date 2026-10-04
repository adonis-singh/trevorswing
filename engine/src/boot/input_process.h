// Installed GE-Proton11-3 wineserver process lifetime3e870/3f5d0.
#pragma once
#include "input_objects.h"
#include "input_kernel.h"
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputProcessLifetimeServices {
    InputObjectServices& objects;
    std::function<void(uint64_t sync)> signalSync;
    std::function<void(uint32_t id)> cleanupFsync;
    std::function<int32_t()> fsyncSupported;
};
uint64_t inputProcessKernelObjectList(uint64_t process);
void closeInputProcessHandles(uint64_t process,InputObjectServices&);
void freeInputProcessId(uint32_t id,InputProcessIds&);
// Actual process_ops and the live do_fsync_cached are borrowed. Destruction
// releases payloads only; canonical releaseInputObject owns the header/SD/free.
void destroyInputProcess(uint64_t process,uint64_t processOps,InputProcessIds&,int32_t& fsync,
                         InputProcessLifetimeServices&);
struct InputHandleTableLifetimeServices {
    InputObjectServices& objects;
    // Native ops+98 result is ignored by31680, but the actual virtual identity,
    // process, handle and side effects remain required whenever table+48 is set.
    std::function<int32_t(uint64_t close,uint64_t object,uint64_t process,uint32_t handle)> closeHandle;
};
void destroyInputHandleTable(uint64_t table,uint64_t handleTableOps,InputHandleTableLifetimeServices&);
}
