#include "tse/platform_sync.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cerrno>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <unordered_map>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(__linux__)
#include <unistd.h>
#include <sys/syscall.h>
#elif defined(__APPLE__)
#include <pthread.h>
#endif

namespace tse {
struct PlatformSync::Impl {
    struct Section {
#if defined(_WIN32)
        CRITICAL_SECTION native;
        explicit Section(uint32_t spin) {
            if(!InitializeCriticalSectionAndSpinCount(&native,spin))
                throw std::system_error(int(GetLastError()),std::system_category(),"native critical section initialization");
        }
        ~Section() {DeleteCriticalSection(&native);}
        void lock() {EnterCriticalSection(&native);}
        void unlock() {LeaveCriticalSection(&native);}
        bool tryLock() {return TryEnterCriticalSection(&native);}
#else
        std::recursive_mutex mutex;
        explicit Section(uint32_t) {}
        void lock() {mutex.lock();}
        void unlock() {mutex.unlock();}
        bool tryLock() {return mutex.try_lock();}
#endif
        std::atomic<uint32_t> users=0;
        std::atomic<uint32_t> owner=0,depth=0;
    };
    std::mutex registryMutex;
    std::unordered_map<void*,std::shared_ptr<Section>> sections;
    std::mutex conditionsMutex;
    std::unordered_map<void*,std::shared_ptr<std::condition_variable_any>> conditions;
    std::shared_ptr<std::condition_variable_any> condition(void* address) {
        std::lock_guard lock(conditionsMutex);
        auto& slot=conditions[address];
        if(!slot)slot=std::make_shared<std::condition_variable_any>();
        return slot;
    }
    std::shared_ptr<Section> find(void* address) {
        std::lock_guard lock(registryMutex);
        const auto it=sections.find(address);
        if(it==sections.end())throw std::logic_error("native critical section is not initialized");
        // Retain an active/waiting user before releasing the registry lock.
        ++it->second->users;
        return it->second;
    }
};
PlatformSync::PlatformSync():impl_(std::make_unique<Impl>()) {}
PlatformSync::~PlatformSync()=default;
uint32_t PlatformSync::threadId() {
    uint64_t value;
#if defined(_WIN32)
    value=GetCurrentThreadId();
#elif defined(__linux__)
    const long result=syscall(SYS_gettid);
    if(result<=0)throw std::system_error(errno,std::generic_category(),"native thread identity");
    value=uint64_t(result);
#elif defined(__APPLE__)
    const int error=pthread_threadid_np(nullptr,&value);
    if(error)throw std::system_error(error,std::generic_category(),"native thread identity");
#else
    throw std::system_error(std::make_error_code(std::errc::operation_not_supported),"native thread identity");
#endif
    if(!value || value>std::numeric_limits<uint32_t>::max())
        throw std::system_error(std::make_error_code(std::errc::value_too_large),"native 32-bit thread identity");
    return uint32_t(value);
}
std::error_code PlatformSync::initialize(void* address,uint32_t spinCount) {
    if(!address)return std::make_error_code(std::errc::invalid_argument);
    // Windows receives its actual spin hint; other hosts own their recursive
    // primitive's wait strategy. Section bytes remain opaque OS state.
    std::lock_guard lock(impl_->registryMutex);
    if(impl_->sections.contains(address))return std::make_error_code(std::errc::device_or_resource_busy);
    try {impl_->sections.emplace(address,std::make_shared<Impl::Section>(spinCount));}
    catch(const std::system_error& error) {return error.code();}
    catch(const std::bad_alloc&) {return std::make_error_code(std::errc::not_enough_memory);}
    return {};
}
bool PlatformSync::initialized(void* address) {
    std::lock_guard lock(impl_->registryMutex);
    return impl_->sections.contains(address);
}
void PlatformSync::lock(void* address) {
    const uint32_t thread=threadId();
    auto section=impl_->find(address);
    try {section->lock();}
    catch(...) {--section->users;throw;}
    if(!section->depth)section->owner=thread;
    ++section->depth;
    // users includes each held recursion until its corresponding unlock.
}
bool PlatformSync::tryLock(void* address) {
    const uint32_t thread=threadId();
    auto section=impl_->find(address);
    if(!section->tryLock()) {--section->users;return false;}
    if(!section->depth)section->owner=thread;
    ++section->depth;
    return true;
}
void PlatformSync::unlock(void* address) {
    const uint32_t thread=threadId();
    auto section=impl_->find(address);
    if(section->owner!=thread || !section->depth) {
        --section->users;
        throw std::logic_error("native critical section unlocked by a non-owner");
    }
    if(!--section->depth)section->owner=0;
    section->unlock();
    section->users.fetch_sub(2); // transient find plus the held lock.
}
void PlatformSync::wake(void* address) {impl_->condition(address)->notify_one();}
void PlatformSync::wakeAll(void* address) {impl_->condition(address)->notify_all();}
bool PlatformSync::sleep(void* condition,void* address,uint32_t milliseconds) {
    const uint32_t thread=threadId();
    auto section=impl_->find(address);
    if(section->owner!=thread || !section->depth) {
        --section->users;
        throw std::logic_error("native condition sleep without its critical section");
    }
    auto variable=impl_->condition(condition);
    const uint32_t depth=section->depth;
    if(!--section->depth)section->owner=0;
    struct Level {
        Impl::Section& section;
        void lock() {section.lock();}
        void unlock() {section.unlock();}
    } level{*section};
    bool woken=true;
    if(milliseconds==0xffffffff)variable->wait(level);
    else woken=variable->wait_for(level,std::chrono::milliseconds(milliseconds))==std::cv_status::no_timeout;
    section->owner=thread;section->depth=depth;
    --section->users;
    return woken;
}
void PlatformSync::destroy(void* address) {
    std::lock_guard lock(impl_->registryMutex);
    const auto it=impl_->sections.find(address);
    if(it==impl_->sections.end())throw std::logic_error("native critical section is not initialized");
    if(it->second->users)throw std::logic_error("native critical section still has users");
    impl_->sections.erase(it);
}
} // namespace tse
