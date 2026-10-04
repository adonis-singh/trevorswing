// Actual OS sources for the checked shared-time writer and protected GTA startup.
#pragma once
#include "boot.h"

namespace tse::boot {
class ProtectionTimeSource {
public:
    // Borrowed UI services outlive this source; guest calls/refreshes are serial.
    ProtectionTimeSource(PlatformVideo&,UiInvoke);
    ~ProtectionTimeSource();
    ProtectionTimeSource(const ProtectionTimeSource&)=delete;
    ProtectionTimeSource& operator=(const ProtectionTimeSource&)=delete;
    // Native initial set_current_time before a page, then main_loop's first
    // page update/server_start_time assignment. Requires actual OS providers.
    void initialise();
    // Caller refreshes after actual event waits, before delivering their events.
    // No fixed-period worker or hidden refresh inside a cached-time read.
    void refresh();
    uint32_t systemTimeLow()const;
    // Installed ntdll NtGetTickCount5c410 reads the retained shared page+320.
    // X11 event conversion uses this cached millisecond value, not fresh WinMM.
    uint32_t tickCountLow()const;
    // Required server input producers use a fresh100ns sample, while queue
    // recency reads the retained native monotonic_time. Neither refreshes cache.
    int64_t monotonicCounter()const;
    int64_t cachedMonotonicTime()const;
    // create_thread63ad0/Desktop assignment read retained server current_time.
    // This returns the full100ns value; it never refreshes or truncates the cache.
    int64_t cachedCurrentTime()const;
    uint64_t timestampCounter()const;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
