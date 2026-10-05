// SetThreadPriority on this host: the calling thread's niceness the way Proton's wineserver sets it for a
// Windows thread of a NORMAL_PRIORITY_CLASS process (GE-Proton 11-3 server/thread.c: set_thread_base_priority,
// get_effective_thread_priority, apply_thread_priority, init_threading's nice limit from RLIMIT_NICE).
#pragma once
#include <cstdint>

namespace tse {
// `priority` is a THREAD_PRIORITY_* value (a018ca0's table: -15, -2, -1, 0, 0, 1, 2). The process's first thread
// (the host's initial thread) gets wineserver's +1 boost.
void ApplyNativeThreadPriority(int32_t priority);
}  // namespace tse
