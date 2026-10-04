#include "tse/platform_memory.h"
#include <cerrno>
#include <limits>
#include <map>
#include <mutex>
#include <stdexcept>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__unix__) || defined(__APPLE__)
#include <sys/mman.h>
#include <unistd.h>
#endif

namespace tse {
namespace {
std::error_code invalid(){return std::make_error_code(std::errc::invalid_argument);}
[[maybe_unused]] std::error_code unsupported(){return std::make_error_code(std::errc::operation_not_supported);}
#if defined(_WIN32)
std::error_code osError(){return {int(GetLastError()),std::system_category()};}
DWORD protection(MemoryAccess access) {
    switch(access) {
    case MemoryAccess::ReadOnly:return PAGE_READONLY;
    case MemoryAccess::ReadWrite:return PAGE_READWRITE;
    case MemoryAccess::WriteCombine:return PAGE_READWRITE|PAGE_WRITECOMBINE;
    }
    return 0;
}
bool unmap(void* base,uint64_t){return VirtualFree(base,0,MEM_RELEASE)!=0;}
#elif defined(__unix__) || defined(__APPLE__)
std::error_code osError(){return {errno,std::generic_category()};}
int protection(MemoryAccess access) {
    switch(access) {
    case MemoryAccess::ReadOnly:return PROT_READ;
    case MemoryAccess::ReadWrite:return PROT_READ|PROT_WRITE;
    case MemoryAccess::WriteCombine:return -1;
    }
    return -1;
}
bool unmap(void* base,uint64_t bytes){return munmap(base,size_t(bytes))==0;}
#endif
}
struct PlatformMemory::Impl {
    uint64_t page;
    std::mutex mutex;
    std::map<uintptr_t,uint64_t> owned;
    Impl() {
#if defined(_WIN32)
        SYSTEM_INFO info;GetSystemInfo(&info);page=info.dwPageSize;
#elif defined(__unix__) || defined(__APPLE__)
        const long value=sysconf(_SC_PAGESIZE);
        if(value<=0)throw std::system_error(osError(),"host page size");
        page=uint64_t(value);
#else
        throw std::system_error(unsupported(),"virtual memory backing");
#endif
        if(!page||(page&(page-1)))throw std::runtime_error("host page size is not a power of two");
    }
    ~Impl() {
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
        for(const auto& [base,bytes]:owned)unmap(reinterpret_cast<void*>(base),bytes);
#endif
    }
    bool round(uint64_t bytes,uint64_t& rounded) const {
        if(!bytes||bytes>std::numeric_limits<size_t>::max()-(page-1))return false;
        rounded=(bytes+page-1)&~(page-1);return true;
    }
    bool range(void* address,uint64_t bytes,uintptr_t& base,uint64_t& rounded) const {
        const auto p=reinterpret_cast<uintptr_t>(address);
        if(!p||bytes>std::numeric_limits<uintptr_t>::max()-p||!bytes)return false;
        base=p&~uintptr_t(page-1);
        if(!round(bytes+(p-base),rounded))return false;
        auto it=owned.upper_bound(base);if(it==owned.begin())return false;--it;
        return base>=it->first&&base-it->first<=it->second&&rounded<=it->second-(base-it->first);
    }
};
PlatformMemory::PlatformMemory():impl_(std::make_unique<Impl>()){}
PlatformMemory::~PlatformMemory()=default;
uint64_t PlatformMemory::pageSize() const{return impl_->page;}
std::optional<uint64_t> PlatformMemory::reservationBytes(const void* base) const {
    std::lock_guard lock(impl_->mutex);const auto it=impl_->owned.find(reinterpret_cast<uintptr_t>(base));
    return it==impl_->owned.end()?std::nullopt:std::optional<uint64_t>(it->second);
}
MemoryReservation PlatformMemory::reserve(uint64_t bytes,MemoryAccess access) {
    std::lock_guard lock(impl_->mutex);uint64_t rounded;
    if(!impl_->round(bytes,rounded))return {nullptr,0,invalid()};
    void* address=nullptr;
#if defined(_WIN32)
    const auto prot=protection(access);if(!prot)return {nullptr,0,invalid()};
    address=VirtualAlloc(nullptr,size_t(rounded),MEM_RESERVE,prot);
    if(!address)return {nullptr,0,osError()};
#elif defined(__unix__) || defined(__APPLE__)
    if(protection(access)<0)return {nullptr,0,unsupported()};
    address=mmap(nullptr,size_t(rounded),PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
    if(address==MAP_FAILED)return {nullptr,0,osError()};
#else
    return {nullptr,0,unsupported()};
#endif
    try{impl_->owned.emplace(reinterpret_cast<uintptr_t>(address),rounded);}
    catch(...) {
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
        unmap(address,rounded);
#endif
        throw;
    }
    return {address,rounded,{}};
}
std::error_code PlatformMemory::commit(void* address,uint64_t bytes,MemoryAccess access) {
    std::lock_guard lock(impl_->mutex);uintptr_t base;uint64_t rounded;
    if(!impl_->range(address,bytes,base,rounded))return invalid();
#if defined(_WIN32)
    const auto prot=protection(access);if(!prot)return invalid();
    if(VirtualAlloc(reinterpret_cast<void*>(base),size_t(rounded),MEM_COMMIT,prot)!=reinterpret_cast<void*>(base))return osError();
#elif defined(__unix__) || defined(__APPLE__)
    const auto prot=protection(access);if(prot<0)return unsupported();
    if(mprotect(reinterpret_cast<void*>(base),size_t(rounded),prot))return osError();
#else
    return unsupported();
#endif
    return {};
}
std::error_code PlatformMemory::decommit(void* address,uint64_t bytes) {
    std::lock_guard lock(impl_->mutex);uintptr_t base;uint64_t rounded;
    if(reinterpret_cast<uintptr_t>(address)%impl_->page||!impl_->range(address,bytes,base,rounded))return invalid();
#if defined(_WIN32)
    if(!VirtualFree(reinterpret_cast<void*>(base),size_t(rounded),MEM_DECOMMIT))return osError();
#elif defined(__unix__) || defined(__APPLE__)
    // Replace only our validated pages with inaccessible anonymous zero backing.
    // MAP_FIXED keeps the address reserved; advisory discard alone is insufficient.
    if(mmap(reinterpret_cast<void*>(base),size_t(rounded),PROT_NONE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED,-1,0)==MAP_FAILED)return osError();
#else
    return unsupported();
#endif
    return {};
}
std::error_code PlatformMemory::release(void* base) {
    if(!base)return {};
    std::lock_guard lock(impl_->mutex);auto it=impl_->owned.find(reinterpret_cast<uintptr_t>(base));
    if(it==impl_->owned.end())return invalid();
#if defined(_WIN32) || defined(__unix__) || defined(__APPLE__)
    if(!unmap(base,it->second))return osError();
    impl_->owned.erase(it);return {};
#else
    return unsupported();
#endif
}
} // namespace tse
