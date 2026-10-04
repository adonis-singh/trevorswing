// OS file backing for wineserver alloc_shared_object38520: pwrite1/ftruncate/shared mmap.
#pragma once
#include <array>
#include <cstdint>
#include <memory>
#include <system_error>

namespace tse {
struct FileWriteResult {int64_t count=-1;std::error_code error;};
struct FileMapping {void* address=nullptr;uint64_t bytes=0;std::error_code error;};
struct FileDescriptorResult {int32_t fd=-1;std::error_code error;};
struct FileDescriptorPairResult {std::array<int32_t,2> descriptors{-1,-1};std::error_code error;};
struct FileSyscallResult {int64_t value=-1;int32_t errorNumber=0;};
class PlatformFile {
public:
    PlatformFile();
    ~PlatformFile();
    PlatformFile(const PlatformFile&)=delete;
    PlatformFile& operator=(const PlatformFile&)=delete;
    uint64_t pageSize() const;
    // Native687f0/69380 needs actual UNIX getuid. Unsupported hosts throw;
    // a guest process ID or a selected UID is never supplied instead.
    uint32_t userId() const;
    // Connected local UNIX stream endpoints for the native process/thread FD
    // boundary. Both successful descriptors belong to the caller; no transport,
    // client initialization, close-on-exec policy or guest identity is supplied.
    FileDescriptorPairResult createLocalStreamPair();
    // Physical memfd_create leaf only. Native create_temp_file36650 supplies
    // its actual name/flags and owns directory fallback; no replacement here.
    // A successful descriptor belongs to the caller, including its close.
    FileDescriptorResult createAnonymous(const char* name,uint32_t flags);
    // Native input34940/34a60/2a4b0 supplies actual device path, ioctl packet,
    // request and poll size. These Linux leaves own no guest support/cache policy.
    FileDescriptorResult openDevice(const char* path,uint32_t flags);
    FileDescriptorResult ioctlEvent(int32_t fd,uint32_t request,const std::array<uint32_t,2>& packet);
    FileDescriptorResult createPoll(int32_t size);
    // Native2ba80 supplies packed epoll_event {events,index,zero}, exactly 12B.
    FileSyscallResult controlPoll(int32_t poll,int32_t operation,int32_t fd,const std::array<uint32_t,3>& packet);
    // Native30d30 probes futex_waitv with five zero arguments. Preserve actual
    // requesting-thread errno, including across later environment/strtol calls.
    FileSyscallResult probeFutexWait();
    int32_t errorNumber() const;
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
