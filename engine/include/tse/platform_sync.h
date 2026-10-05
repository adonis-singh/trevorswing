// Actual recursive locks and thread identities for native 3083310/3150/3340/36f0.
// Native critical-section addresses identify provider-owned opaque OS state.
#pragma once
#include <cstdint>
#include <memory>
#include <system_error>

namespace tse {
class PlatformSync {
public:
    PlatformSync();
    ~PlatformSync();
    PlatformSync(const PlatformSync&)=delete;
    PlatformSync& operator=(const PlatformSync&)=delete;
    std::error_code initialize(void* section,uint32_t spinCount);
    bool initialized(void* section);  // initialize succeeded for it and it was not destroyed since
    void lock(void* section);
    void unlock(void* section);
    bool tryLock(void* section);  // 3083370 TryEnterCriticalSection
    // The caller must have stopped users of this section before deletion.
    void destroy(void* section);
    // Native 3083360/30830e0/3083390: Wake(All)ConditionVariable and SleepConditionVariableCS over a section of
    // this owner. A condition is identified by its native address; its 8 bytes are not interpreted. Sleep releases
    // one recursion level, as Windows does, and returns false on timeout (0xffffffff waits forever).
    void wake(void* condition);
    void wakeAll(void* condition);
    bool sleep(void* condition,void* section,uint32_t milliseconds);
    static uint32_t threadId();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
