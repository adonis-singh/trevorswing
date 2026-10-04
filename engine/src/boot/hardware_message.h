// Installed GE-Proton11-3 wineserver alloc_hardware_message444f0.
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <span>
namespace tse::boot {
struct HardwareMessageHeap {
    // Native mem_alloc owns real heap/error state. Allocation0 is a real
    // failure; storage remains owned until its native message lifetime ends.
    std::function<uint64_t(uint64_t bytes)> allocate;
    std::function<void(uint64_t memory)> release;
};
// Message88: kind7+10,time+38,payload+40,payloadSize+48; payload48+extra:
// extraInfo+0,size+8,raw-input flags+18. Other authored bytes start zero.
// First allocation failure returns0; second failure releases only the first.
// Allocation length is64-bit48+extra; stored payload length wraps asDWORD.
uint64_t allocateHardwareMessage(uint64_t extraInfo,uint64_t rawInputFlags,uint32_t time,
                                 uint32_t extraSize,HardwareMessageHeap&);
// Installed update_key_state451c0; caller owns/serializes the actual256B table.
// Down toggles bit0 only from released state; asynchronous mode also sets40.
// Mouse X-button selection compares the entire64-bit wParam>>16 to1/2.
void updateHardwareKeyState(std::span<uint8_t,256> state,uint32_t message,uint64_t wparam,uint32_t asynchronous);
// Native thread-input hardware list sentinel+58/tail+60. Message links+0/+8,
// kind+10/window+14/message+18/result-lock+50. Borrowed actual live records.
uint64_t findHardwareMouseMessage(uint64_t threadInput,uint64_t incoming);
uint32_t mergeHardwareMessage(uint64_t threadInput,uint32_t message,uint64_t incoming);
// Native shared input record has sequence at-10, sync keys+34 and lockCount+134.
void updateThreadHardwareKeyState(uint64_t sharedKeys,uint32_t message,uint64_t wparam);
void lockHardwareKeyState(uint64_t sharedKeys);
struct HardwareWindowServices {
    std::function<uint64_t(uint32_t window)> thread;
    std::function<uint32_t(uint32_t window)> visible;
    std::function<uint32_t(uint32_t window)> transparent;
    std::function<uint32_t(uint64_t desktop,uint32_t x,uint32_t y)> shallowWindow;
    std::function<uint64_t(uint32_t window,uint32_t x,uint32_t y)> threadFromPoint;
};
// Installed find_hardware_message_window44cf0. Input+188 holds actual native
// shared capture/focus/active fields; required services own live window lookup.
uint32_t findHardwareMessageWindow(uint64_t desktop,uint64_t input,uint64_t message,
                                  uint32_t& detail,uint64_t& thread,HardwareWindowServices&);

// Installed queue_hardware_message45700 globals are live server-owned state.
// Cached monotonicTime differs from the fresh counter used for lastInputTime.
struct HardwareQueueState {
    int64_t& monotonicTime;
    uint32_t& lastInputTime;
    uint32_t& cursorHistoryLatest;
    std::span<uint8_t,1536> cursorHistory; // 64 native24B entries; padding retained
};
struct HardwareQueueServices {
    std::function<int64_t()> monotonicCounter;
    std::function<uint32_t(uint64_t desktop,uint32_t window,uint32_t x,uint32_t y)> updateCursor;
    std::function<uint64_t(uint32_t window)> windowThread;
    std::function<void(uint64_t object)> releaseObject;
    // The native finder writes both output slots; its return is the target HWND.
    std::function<uint32_t(uint64_t desktop,uint64_t input,uint64_t message,
                           uint32_t& detail,uint64_t& thread)> findWindow;
    std::function<void(uint64_t result,uint64_t value,uint32_t status)> storeResult;
    std::function<void(uint64_t memory)> releaseMemory;
    std::function<void(uint64_t sync)> signal;
};
// Caller serializes actual desktop, thread/queue/input records and message
// lifetime. Required services remain explicit on each used native branch.
void queueHardwareMessage(uint64_t desktop,uint64_t message,uint32_t flags,
                          HardwareQueueState&,HardwareQueueServices&);
struct HardwareMouseServerState {
    uint64_t& currentThread;
    uint32_t& error;
    uint64_t rawProcessList; // actual process-list sentinel, nodes at process+1c0
};
using HardwareRawMousePacket=std::array<uint8_t,80>;
struct HardwareMouseServerServices {
    std::function<uint64_t(uint64_t thread,uint32_t flags)> createQueue;
    std::function<uint64_t(uint64_t object)> grabObject;
    std::function<uint64_t()> visibleWindowStation;
    std::function<uint64_t(uint64_t station)> inputDesktop;
    std::function<uint32_t(uint64_t station,uint64_t desktop)> setInputDesktop;
    std::function<uint32_t(uint32_t window)> fullWindowHandle;
    std::function<void(uint64_t desktop,uint64_t process,HardwareRawMousePacket&)> rawInput;
    std::function<uint32_t(uint64_t desktop,uint64_t message,uint32_t hook,
                           uint64_t wparam,uint64_t queue)> lowLevelHook;
};
// Installed request7A parent4b380, mouse branch only. Actual live server state,
// heap, registration and external raw/hook services are mandatory on used edges.
void sendServerMouse(std::span<const uint8_t,68> request,std::span<uint8_t,28> reply,
                     HardwareMouseServerState&,HardwareMouseServerServices&,
                     HardwareMessageHeap&,HardwareQueueState&,HardwareQueueServices&);
enum class HardwareObjectKind {ThreadInput,MessageQueue};
struct HardwareQueueCreationServices {
    std::function<uint64_t(HardwareObjectKind)> allocateObject;
    std::function<uint64_t(uint32_t bytes)> allocateShared;
    std::function<uint64_t(uint64_t thread,uint32_t access)> threadDesktop;
    std::function<uint64_t(uint64_t object)> grabObject;
    std::function<void(uint64_t object)> releaseObject;
    std::function<uint64_t(uint32_t type,uint32_t signaled)> createSync;
    std::function<void(uint64_t desktop,uint64_t thread,uint32_t amount)> addDesktopHooks;
};
// Installed constructors44600/44840, actual provider-owned object/shared memory.
// Supplied input is borrowed; input0 runs the complete native input constructor.
uint64_t createHardwareThreadInput(uint64_t thread,HardwareQueueCreationServices&);
uint64_t createHardwareQueue(uint64_t thread,uint64_t input,int64_t& cachedMonotonicTime,
                             HardwareQueueCreationServices&);
}
