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
    void lock(void* section);
    void unlock(void* section);
    // The caller must have stopped users of this section before deletion.
    void destroy(void* section);
    static uint32_t threadId();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace tse
