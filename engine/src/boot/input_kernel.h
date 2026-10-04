// Installed GE-Proton11-3 wineserver alloc_ptid3f450/create_thread63ad0.
#pragma once
#include <array>
#include <cstdint>
#include <functional>

namespace tse::boot {
struct InputProcessIds {
    uint32_t &freeCount,&lastFree,&nextFree,&capacity,&used;
    uint64_t& entries; // actual16-byte table, realloc-owned; cold linker state is zero
};
struct InputKernelState {
    uint64_t& currentThread;
    uint32_t& error;
    std::array<uint64_t,2>& threadList; // actual intrusive head, initialized to self
    int64_t& currentTime; // actual server clock provider, not a frame/time default
    InputProcessIds ids;
};
struct InputThreadServices {
    std::function<uint64_t(uint64_t old,uint64_t bytes)> reallocateIds;
    std::function<int32_t(std::array<int32_t,2>&)> pipe;
    std::function<int32_t(uint64_t process,int32_t fd,uint32_t tag)> sendClientFd;
    std::function<void(int32_t fd)> close;
    std::function<void()> fileError;
    // Actual alloc_object(thread_ops), including type/header/list accounting.
    std::function<uint64_t()> allocateThread;
    std::function<uint64_t(uint64_t)> grabObject;
    std::function<void(uint64_t)> releaseObject;
    std::function<uint32_t(uint64_t object,uint64_t descriptor,uint32_t access,uint64_t token)> setSecurity;
    std::function<uint64_t(int32_t fd,uint64_t thread,uint32_t flags)> createThreadFd;
    std::function<uint64_t(uint32_t type,uint32_t signaled)> createSync,createInProcessSync;
    std::function<int32_t()> inProcessDeviceFd;
    std::function<void(uint64_t fd,uint32_t events)> setFdEvents;
    std::function<void(uint64_t process,uint64_t thread)> addProcessThread;
    std::function<uint64_t(uint64_t process,uint32_t handle,uint32_t access)> desktopObject;
    std::function<void(uint64_t thread,uint64_t desktop,uint32_t handle)> defaultDesktop;
};
uint32_t allocateInputProcessId(uint64_t object,InputKernelState&,InputThreadServices&);
// Returns the actual server thread object; its+88 process,+90 ID,+240 Desktop
// are consumed by input_server/driver. fd=-1 calls a real pipe/provider; no stub
// FD, OS-ID substitution, prefilled header or captured process state is accepted.
uint64_t createInputThread(int32_t fd,uint64_t process,uint64_t securityDescriptor,
                           InputKernelState&,InputThreadServices&);
}
