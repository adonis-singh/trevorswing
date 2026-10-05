#include "msm2_threads.h"
#include "msm2_settings_host.h"
#include "msm2_thread_priority.h"
#include "msm2/installed_image.h"
#include "msm2/threads.h"
#include "tse/platform_sync.h"
#include <array>
#include <condition_variable>
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <pthread.h>
#include <stdexcept>
#include <string>
#include <thread>

namespace tse {
namespace {
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));T v;std::memcpy(&v,bytes.data(),sizeof v);return v;
}
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 threads require "+what);}
// The OS thread behind a native handle: it reports its id, then waits for ResumeThread.
struct HostThread {
    std::mutex mutex;
    std::condition_variable resumed;
    bool running=false;
    uint32_t id=0;
    std::thread thread;
};
}  // namespace

struct Msm2Threads::Impl final : msm2::threads::Services {
    Msm2SettingsHost& host;
    // In the module image: the thread table c149e70, the main stack size c149e68, priorities a018ca0.
    msm2::threads::ThreadTable& table;
    const uint64_t& mainStack;
    std::array<int32_t,8>& priorities;
    uint64_t imageBase;
    std::mutex mutex;
    std::list<HostThread> hosts;
    std::map<uint64_t,std::function<void()>> bodies;  // by native argument/procedure pair

    explicit Impl(Msm2SettingsHost& settings)
        :host(settings),table(*reinterpret_cast<msm2::threads::ThreadTable*>(settings.moduleData(msm2::threads::kTableRva,sizeof(msm2::threads::ThreadTable)))),
         mainStack(*reinterpret_cast<const uint64_t*>(settings.moduleData(0xc149e68,8))),
         priorities(*reinterpret_cast<std::array<int32_t,8>*>(settings.moduleData(0xa018ca0,32))),
         imageBase(settings.image().imageBase()) {
        // 2949b0 (static initializer): GetSystemInfo().dwAllocationGranularity, 64 KiB on Windows and Wine.
        const uint64_t granularity=0x10000;
        std::memcpy(table.b+0x3fc0,&granularity,8);
    }
    uint32_t CurrentThreadId() override {return PlatformSync::threadId();}
    void* CurrentThread() override {return reinterpret_cast<void*>(intptr_t(-2));}
    void RecordStack(uint64_t bytes) override {host.recordThreadStack(bytes);}
    void* CreateSuspended(uint64_t,void* record,uint32_t& id) override {
        HostThread* t;
        {std::lock_guard lock(mutex);t=&hosts.emplace_back();}
        std::mutex started;std::condition_variable ready;bool known=false;
        t->thread=std::thread([this,t,record,&started,&ready,&known] {
            {
                std::lock_guard lock(started);
                t->id=PlatformSync::threadId();known=true;
                ready.notify_one();  // under the lock: the creator's locals end once it sees `known`
            }
            {
                std::unique_lock lock(t->mutex);
                t->resumed.wait(lock,[t]{return t->running;});
            }
            host.process().attach();  // the loader's thread start: TEB, TLS block, stack
            msm2::threads::Start(static_cast<uint8_t*>(record),priorities.data(),*this);
        });
        std::unique_lock lock(started);
        ready.wait(lock,[&]{return known;});
        id=t->id;
        return t;
    }
    bool DebuggerPresent() override {return false;}
    void Name(void* record,const char* name) override {
        // 3083c90 -> SetThreadDescription; the host's thread name holds at most 15 bytes.
        (void)record;
        char shortName[16]{};
        std::strncpy(shortName,name?name:"",15);
        pthread_setname_np(pthread_self(),shortName);
    }
    void Resume(void* handle) override {
        auto* t=static_cast<HostThread*>(handle);
        {std::lock_guard lock(t->mutex);t->running=true;}
        t->resumed.notify_one();
    }
    void SetThreadSlot(uint32_t slot) override {host.setThreadRecord(slot);}
    void SetPriority(void*,int32_t priority) override {ApplyNativeThreadPriority(priority);}  // on the new thread
    void SetAffinity(void*,uint64_t mask) override {
        Required("a host mapping for native thread affinity "+std::to_string(mask));
    }
    void Run(uint64_t procedure,void* argument) override {
        std::function<void()> body;
        {
            std::lock_guard lock(mutex);
            const auto it=bodies.find(procedure^reinterpret_cast<uintptr_t>(argument));
            if(it==bodies.end())Required("a ported body for thread procedure "+std::to_string(procedure-imageBase));
            body=it->second;
        }
        body();
    }
};

Msm2Threads::Msm2Threads(Msm2SettingsHost& host):impl_(std::make_unique<Impl>(host)) {}
Msm2Threads::~Msm2Threads() {
    for(HostThread& t:impl_->hosts)if(t.thread.joinable())t.thread.detach();
}
void Msm2Threads::registerMain() {msm2::threads::RegisterMain(impl_->table,impl_->mainStack,*impl_);}
uint64_t Msm2Threads::create(uint32_t procedureRva,void* argument,uint64_t stack,int32_t priority,const char* name,
                             int32_t affinity,std::function<void()> body) {
    const uint64_t procedure=impl_->imageBase+procedureRva;
    {
        std::lock_guard lock(impl_->mutex);
        impl_->bodies[procedure^reinterpret_cast<uintptr_t>(argument)]=std::move(body);
    }
    return msm2::threads::Create(impl_->table,procedure,argument,stack,priority,name,affinity,*impl_);
}
void Msm2Threads::exit() {msm2::threads::Exit(impl_->table,0,*impl_);}
}  // namespace tse
