// Owned virtual-address backing for native heaps; caller retains logical page counts
// and MSM2 3134* flag/error adaptation. Physical host pages are queried at creation.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <system_error>

namespace tse {
enum class MemoryAccess { ReadOnly,ReadWrite,WriteCombine };
struct MemoryReservation {void* address=nullptr;uint64_t bytes=0;std::error_code error;};
class PlatformMemory {
public:
    PlatformMemory();
    ~PlatformMemory();
    PlatformMemory(const PlatformMemory&)=delete;
    PlatformMemory& operator=(const PlatformMemory&)=delete;
    uint64_t pageSize() const;
    // Actual rounded extent of an owned original base; foreign/interior/released
    // addresses are absent. Native VirtualFree(base,0,MEM_DECOMMIT) uses this.
    std::optional<uint64_t> reservationBytes(const void* base) const;
    // Reserve rounds bytes up to host pages and grants no access. WriteCombine
    // fails explicitly on hosts without that memory protection.
    MemoryReservation reserve(uint64_t bytes,MemoryAccess=MemoryAccess::ReadWrite);
    // Commit preserves already-committed contents; first access to fresh pages
    // reads zero. The addressed host pages must belong to this owner.
    std::error_code commit(void* address,uint64_t bytes,MemoryAccess=MemoryAccess::ReadWrite);
    // Address must be host-page aligned. Discards contents and revokes access;
    // recommit returns zero without changing the reserved virtual address.
    std::error_code decommit(void* address,uint64_t bytes);
    // Only the original reservation base is releasable; null succeeds.
    std::error_code release(void* base);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace tse
