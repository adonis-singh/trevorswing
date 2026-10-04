#include "tse/platform_file.h"
#include "tse/platform_memory.h"
#include <bit>
#include <cerrno>
#include <cstring>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#if defined(__linux__)
#include <fcntl.h>
#include <sys/epoll.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#endif

namespace tse {
namespace {
std::error_code invalid(){return std::make_error_code(std::errc::invalid_argument);}
[[maybe_unused]] std::error_code badFd(){return std::make_error_code(std::errc::bad_file_descriptor);}
[[maybe_unused]] std::error_code unsupported(){return std::make_error_code(std::errc::operation_not_supported);}
#if defined(_WIN32)
std::error_code osError(){return {int(GetLastError()),std::system_category()};}
bool releaseView(void* base,uint64_t){return UnmapViewOfFile(base)!=0;}
#elif defined(__unix__) || defined(__APPLE__)
std::error_code osError(){return {errno,std::generic_category()};}
bool releaseView(void* base,uint64_t bytes){return munmap(base,size_t(bytes))==0;}
#endif
}
struct PlatformFile::Impl {
    PlatformMemory memory;
    struct View {void* base;uint64_t bytes;};
    std::mutex mutex;
    std::map<uintptr_t,View> views;
#if defined(_WIN32)
    uint64_t granularity;
    Impl(){SYSTEM_INFO info;GetSystemInfo(&info);granularity=info.dwAllocationGranularity;}
#endif
    ~Impl(){
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
        for(const auto& [address,view]:views)releaseView(view.base,view.bytes);
#endif
    }
};
PlatformFile::PlatformFile():impl_(std::make_unique<Impl>()){}
PlatformFile::~PlatformFile()=default;
uint64_t PlatformFile::pageSize() const{return impl_->memory.pageSize();}
uint32_t PlatformFile::userId() const{
#if defined(__unix__) || defined(__APPLE__)
    static_assert(sizeof(uid_t)<=sizeof(uint32_t));
    return uint32_t(getuid());
#else
    throw std::logic_error("actual UNIX user ID service unavailable on this host");
#endif
}
FileDescriptorPairResult PlatformFile::createLocalStreamPair(){
#if defined(__unix__) || defined(__APPLE__)
    std::array<int32_t,2> endpoints;
    static_assert(sizeof(int)==sizeof(int32_t));
    if(socketpair(AF_UNIX,SOCK_STREAM,0,endpoints.data()))return {{-1,-1},osError()};
    return {endpoints,{}};
#else
    return {{-1,-1},unsupported()};
#endif
}
FileDescriptorResult PlatformFile::createAnonymous(const char* name,uint32_t flags){
#if defined(__linux__)
    const auto fd=memfd_create(name,flags);
    return {fd,fd<0?osError():std::error_code{}};
#else
    (void)name;(void)flags;return {-1,unsupported()};
#endif
}
FileDescriptorResult PlatformFile::openDevice(const char* path,uint32_t flags){
#if defined(__linux__)
    const auto fd=open(path,std::bit_cast<int32_t>(flags),mode_t(0));
    return {fd,fd<0?osError():std::error_code{}};
#else
    (void)path;(void)flags;return {-1,unsupported()};
#endif
}
FileDescriptorResult PlatformFile::ioctlEvent(int32_t fd,uint32_t request,const std::array<uint32_t,2>& packet){
#if defined(__linux__)
    auto input=packet; // Native caller does not consume ioctl writeback.
    const auto event=ioctl(fd,request,input.data());
    return {event,event<0?osError():std::error_code{}};
#else
    (void)fd;(void)request;(void)packet;return {-1,unsupported()};
#endif
}
FileDescriptorResult PlatformFile::createPoll(int32_t size){
#if defined(__linux__)
    const auto fd=epoll_create(size);
    return {fd,fd<0?osError():std::error_code{}};
#else
    (void)size;return {-1,unsupported()};
#endif
}
FileSyscallResult PlatformFile::controlPoll(int32_t poll,int32_t operation,int32_t fd,const std::array<uint32_t,3>& packet){
#if defined(__linux__)
    epoll_event event;
    static_assert(sizeof(event)==sizeof(packet));
    std::memcpy(&event,packet.data(),sizeof(event));
    const auto value=epoll_ctl(poll,operation,fd,&event);
    return {value,errno};
#else
    (void)poll;(void)operation;(void)fd;(void)packet;errno=ENOTSUP;return {-1,errno};
#endif
}
FileSyscallResult PlatformFile::probeFutexWait(){
#if defined(__linux__) && defined(SYS_futex_waitv)
    const auto value=syscall(SYS_futex_waitv,0L,0L,0L,0L,0L);
    return {int64_t(value),errno};
#else
    errno=ENOTSUP;return {-1,errno};
#endif
}
int32_t PlatformFile::errorNumber() const{return errno;}
std::error_code PlatformFile::closeDescriptor(int32_t fd){
#if defined(_WIN32)
    if(fd<0)return badFd();
    return _close(fd)?std::error_code(errno,std::generic_category()):std::error_code{};
#elif defined(__unix__) || defined(__APPLE__)
    return close(fd)?osError():std::error_code{};
#else
    (void)fd;return unsupported();
#endif
}
FileWriteResult PlatformFile::writeZero(int32_t fd,uint64_t offset){
#if defined(__unix__) || defined(__APPLE__)
    static_assert(sizeof(off_t)==sizeof(offset));
    const uint8_t zero=0;
    const auto count=pwrite(fd,&zero,1,std::bit_cast<off_t>(offset));
    return {int64_t(count),count<0?osError():std::error_code{}};
#else
    // Synchronous WriteFile with OVERLAPPED still changes the file position;
    // seek/write/restore would race other users of this borrowed descriptor.
    (void)fd;(void)offset;
    return {-1,unsupported()};
#endif
}
std::error_code PlatformFile::truncate(int32_t fd,uint64_t bytes){
#if defined(_WIN32)
    if(fd<0)return badFd();
    if(bytes>uint64_t(INT64_MAX))return invalid();
    const auto error=_chsize_s(fd,int64_t(bytes));
    return error?std::error_code(int(error),std::generic_category()):std::error_code{};
#elif defined(__unix__) || defined(__APPLE__)
    return ftruncate(fd,std::bit_cast<off_t>(bytes))?osError():std::error_code{};
#else
    return unsupported();
#endif
}
FileMapping PlatformFile::mapShared(int32_t fd,uint64_t offset,uint64_t bytes){
    if(bytes>std::numeric_limits<size_t>::max())
        return {nullptr,0,invalid()};
    void* base=nullptr;void* address=nullptr;uint64_t extent=bytes;
#if defined(_WIN32)
    if(fd<0)return {nullptr,0,badFd()};
    if(!bytes||offset>uint64_t(INT64_MAX)||offset%pageSize())return {nullptr,0,invalid()};
    const auto raw=_get_osfhandle(fd);
    if(raw==-1)return {nullptr,0,badFd()};
    const auto file=reinterpret_cast<HANDLE>(raw);
    const auto mapping=CreateFileMappingW(file,nullptr,PAGE_READWRITE,0,0,nullptr);
    if(!mapping)return {nullptr,0,osError()};
    // Windows view offsets use allocation granularity, not the host page size.
    const auto aligned=offset-(offset%impl_->granularity),delta=offset-aligned;
    if(bytes>std::numeric_limits<size_t>::max()-delta){CloseHandle(mapping);return {nullptr,0,invalid()};}
    extent=bytes+delta;
    base=MapViewOfFile(mapping,FILE_MAP_READ|FILE_MAP_WRITE,DWORD(aligned>>32),DWORD(aligned),size_t(extent));
    const auto error=base?std::error_code{}:osError();
    CloseHandle(mapping);
    if(!base)return {nullptr,0,error};
    address=static_cast<uint8_t*>(base)+delta;
#elif defined(__unix__) || defined(__APPLE__)
    base=mmap(nullptr,size_t(bytes),PROT_READ|PROT_WRITE,MAP_SHARED,fd,std::bit_cast<off_t>(offset));
    if(base==MAP_FAILED)return {nullptr,0,osError()};
    address=base;
#else
    return {nullptr,0,unsupported()};
#endif
    try{
        std::lock_guard lock(impl_->mutex);
        impl_->views.emplace(reinterpret_cast<uintptr_t>(address),Impl::View{base,extent});
    }catch(...){
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
        releaseView(base,extent);
#endif
        throw;
    }
    return {address,bytes,{}};
}
std::error_code PlatformFile::unmap(void* address){
    std::lock_guard lock(impl_->mutex);
    const auto it=impl_->views.find(reinterpret_cast<uintptr_t>(address));
    if(it==impl_->views.end())return invalid();
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
    if(!releaseView(it->second.base,it->second.bytes))return osError();
    impl_->views.erase(it);return {};
#else
    return unsupported();
#endif
}
} // namespace tse
