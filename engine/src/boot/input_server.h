// Installed GE-Proton11-3 wineserver user-handle table: 7eb30/7ec30/7eca0/7ed80.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>

namespace tse::boot {
using InputUserHandleEntry=std::array<uint8_t,32>;
struct InputUserHandleState {
    int32_t& count;
    uint64_t& freeList;
    std::span<InputUserHandleEntry> sharedEntries;
    std::span<uint64_t> objects;
    // Actual server thread layout: process+88, threadID+90, error+170;
    // processID is process+98. Required for allocation, nullable for failed free.
    uint64_t currentThread;
    uint32_t& error;
};
struct InputUserHandleServices {
    // Installed get_shared_object_locator returns RAX,RDX. The actual shared
    // allocator owns both values and lifetime; a nonnull record requires it.
    std::function<std::array<uint64_t,2>(uint64_t shared)> sharedLocator;
};
uint32_t allocateInputUserHandle(uint64_t object,uint64_t shared,uint32_t type,
                                InputUserHandleState&,InputUserHandleServices&);
uint64_t inputUserObject(uint32_t handle,uint32_t type,const InputUserHandleState&);
uint32_t fullInputUserHandle(uint32_t handle,const InputUserHandleState&);
uint64_t freeInputUserHandle(uint32_t handle,InputUserHandleState&);

// Own the cold linker table, not desktop/window/thread records. Callers must
// create those records and bind real shared allocation before registering them.
// Native server_objects is BSS32744 QWORDs; freelist starts at~0, count at0.
class InputServerHandles {
public:
    static constexpr uint32_t capacity=0x7fe8;
    InputServerHandles();
    ~InputServerHandles();
    InputServerHandles(const InputServerHandles&)=delete;
    InputServerHandles& operator=(const InputServerHandles&)=delete;
    InputUserHandleState state(uint64_t currentThread,uint32_t& error);
private:
    struct Storage;
    std::unique_ptr<Storage> storage_;
};
}
