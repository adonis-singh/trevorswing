// OS file backing for wineserver alloc_shared_object38520: pwrite1/ftruncate/shared mmap.
#pragma once
#include <cstdint>
#include <memory>
#include <system_error>

namespace tse {
struct FileWriteResult {int64_t count=-1;std::error_code error;};
struct FileMapping {void* address=nullptr;uint64_t bytes=0;std::error_code error;};
struct FileDescriptorResult {int32_t fd=-1;std::error_code error;};
class PlatformFile {
public:
    PlatformFile();
    ~PlatformFile();
    PlatformFile(const PlatformFile&)=delete;
    PlatformFile& operator=(const PlatformFile&)=delete;
    uint64_t pageSize() const;
    // Physical memfd_create leaf only. Native create_temp_file36650 supplies
    // its actual name/flags and owns directory fallback; no replacement here.
    // A successful descriptor belongs to the caller, including its close.
    FileDescriptorResult createAnonymous(const char* name,uint32_t flags);
    std::error_code closeDescriptor(int32_t fd);
    // Descriptors are borrowed POSIX/CRT descriptors, never guest fd-object IDs.
    // Writes exactly one zero at offset without changing the descriptor position.
    // Windows has no checked pwrite service yet; it returns operation_not_supported.
    FileWriteResult writeZero(int32_t fd,uint64_t offset);
    std::error_code truncate(int32_t fd,uint64_t bytes);
    // READ|WRITE, shared with the actual backing file; offset must be host-page
    // aligned. Later file growth preserves earlier views. No anonymous fallback.
    FileMapping mapShared(int32_t fd,uint64_t offset,uint64_t bytes);
    // Only an original live address from this owner is releasable. The owner
    // releases all remaining views at destruction; it never closes borrowed fds.
    std::error_code unmap(void* address);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
} // namespace tse
