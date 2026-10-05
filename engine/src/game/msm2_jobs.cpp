#include "msm2_jobs.h"
#include "msm2_actor_heaps.h"
#include "msm2_actor_scratch.h"
#include "msm2_host_cpu.h"
#include "msm2_memory.h"
#include "msm2_permanent.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2_thread_priority.h"
#include "msm2_threads.h"
#include "msm2/installed_image.h"
#include "tse/platform_sync.h"
#include <array>
#include <chrono>
#include <condition_variable>
#include <cpuid.h>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <stdexcept>
#include <string>
#include <time.h>
#include <vector>
#include <xmmintrin.h>

namespace tse {
namespace {
template<class T> T Read(const void* p,uint64_t offset=0) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+offset,sizeof v);return v;}
template<class T> T Installed(msm2::assets::InstalledImage& image,uint32_t rva) {
    const auto bytes=image.bytes(rva,sizeof(T));return Read<T>(bytes.data());
}
std::string Hex(uint64_t v) {char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 job system requires "+what);}
// A Win32 manual-reset event (CreateEventW(0, TRUE, FALSE, L"")).
struct Event {
    std::mutex mutex;
    std::condition_variable signaled;
    bool set=false;
};
// The module TLS words the job system owns (+20 queue, +24 worker, +28 generation), per host thread and owner,
// starting from the installed TLS template like every PE thread's block.
struct TlsOwner {std::array<uint8_t,0x30> initial;};
struct TlsBlock {std::weak_ptr<TlsOwner> owner;std::array<uint8_t,0x30> bytes;};
}  // namespace

template<class T> T& Module(Msm2SettingsHost& host,uint32_t rva) {return *reinterpret_cast<T*>(host.moduleData(rva,sizeof(T)));}
struct Msm2Jobs::Impl final : msm2::jobs::TopologyServices,msm2::jobs::SchedulerServices,msm2::jobs::JobQueueServices,
                              msm2::jobs::RenderWaitServices {
    Msm2SettingsHost& host;
    Msm2ActorHeaps& heaps;
    Msm2ActorScratch& mainScratch;
    Msm2Threads& threads;
    const Physics physics;
    const uint64_t imageBase,pageSize;
    // The job system's statics in the module image (Msm2SettingsHost::moduleData).
    msm2::jobs::CpuInfo& cpu;
    msm2::jobs::Affinity& affinity;
    msm2::jobs::Scheduler& scheduler;
    msm2::jobs::JobQueue& queue;
    const uint32_t& workerOverride;  // bae8ea0: only WinMain's command line writes it; the user's launch passes none
    // The render thread's frame state c0b3c60..c0b3cb0 and c0b4c14: no MSM2 render thread exists before engine
    // init, so its state word keeps the installed 0 and 2c8dce0 returns at once.
    struct alignas(16) RenderFrame {uint8_t b[0x50];};
    RenderFrame& render;
    float& renderWait;
    std::map<uint32_t,std::string> strings;  // installed literals the scheduler's names point at
    std::vector<const char*> names;
    std::shared_ptr<TlsOwner> tls;
    PlatformSync sync;
    std::mutex eventsMutex;
    std::deque<Event> events;
    struct Worker {std::mutex mutex;std::condition_variable done;bool exited=false;};
    std::mutex workersMutex;
    std::map<uint64_t,std::shared_ptr<Worker>> workers;
    std::map<uint32_t,Body> bodies;
    bool loggerCreated=false,started=false,abandoned=false;

    Impl(Msm2SettingsHost& settings,Msm2ActorHeaps& allocation,Msm2ActorScratch& scratch,Msm2Threads& owner,const Physics& p)
        :host(settings),heaps(allocation),mainScratch(scratch),threads(owner),physics(p),
         imageBase(settings.image().imageBase()),pageSize(Installed<uint64_t>(settings.image(),0x837c948)),
         cpu(Module<msm2::jobs::CpuInfo>(settings,msm2::jobs::kCpuInfoRva)),
         affinity(Module<msm2::jobs::Affinity>(settings,msm2::jobs::kAffinityRva)),
         scheduler(Module<msm2::jobs::Scheduler>(settings,msm2::jobs::kSchedulerRva)),
         queue(Module<msm2::jobs::JobQueue>(settings,msm2::jobs::kJobQueueRva)),
         workerOverride(Module<uint32_t>(settings,msm2::jobs::kWorkerOverrideRva)),
         render(Module<RenderFrame>(settings,0xc0b3c60)),renderWait(Module<float>(settings,0xc0b4c14)) {
        msm2::assets::InstalledImage& image=settings.image();
        msm2::jobs::ConstructScheduler(scheduler);
        // 9f10110: "Job Lo 0".."Job Lo 7" and "Job Hi 0".."Job Hi 7" in the first 8 of each queue's 16 slots; the
        // rest are null in the shipped image (workers 8..15 start unnamed).
        for(uint32_t i=0;i<32;++i) {
            const uint64_t va=Installed<uint64_t>(image,0x9f10110+i*8);
            names.push_back(va?InstalledString(image.rva(va)):nullptr);
        }
        const auto bounds=Installed<std::array<uint64_t,2>>(image,0x8ce1380);
        if(bounds[1]-bounds[0]<0x30)Required("an installed module TLS template covering +20..+2c");
        tls=std::make_shared<TlsOwner>();
        const auto initial=image.bytes(image.rva(bounds[0]),0x30);
        std::memcpy(tls->initial.data(),initial.data(),0x30);
    }
    msm2::jobs::SchedulerInputs Inputs() {
        auto name=[this](uint32_t rva){return InstalledString(rva);};
        return {affinity,physics.physicsEnable,host.settings().memory().b[0x2a],pageSize,names.data(),
                name(0x5d39cd8),name(0x5d39d28),name(0x5d39d48),name(0x5d39d58),
                {name(0x5d39f18),name(0x5d39f30),name(0x5d39f50),name(0x5d39f68)}};
    }
    const char* InstalledString(uint32_t rva) {
        auto it=strings.find(rva);
        if(it!=strings.end())return it->second.c_str();
        const auto bytes=host.image().bytes(rva,256);
        const auto* end=static_cast<const uint8_t*>(std::memchr(bytes.data(),0,bytes.size()));
        if(!end)Required("a terminated installed string at "+Hex(rva));
        return strings.emplace(rva,std::string(reinterpret_cast<const char*>(bytes.data()),size_t(end-bytes.data()))).first->second.c_str();
    }

    // TopologyServices.
    bool ProcessorInformation(uint32_t relation,void* buffer,uint32_t& length) override {
        return HostProcessorInformation(relation,buffer,length);
    }
    void Cpuid(uint32_t leaf,uint32_t subleaf,uint32_t r[4]) override {__cpuid_count(leaf,subleaf,r[0],r[1],r[2],r[3]);}
    uint32_t HardwareConcurrency() override {return HostProcessorCount();}
    void Log(uint32_t format,int32_t) override {
        // 3175fd0 -> logger vf9 31c71d0 formats the line and hands it to vf8 31c7820, which writes only to the log
        // file at logger+0x10. That file opens at PreInit ("[NxApp] PreInit", 317c85f), after 2a6bcd0.
        if(!loggerCreated)Required("the Nixxes logger c1c4938 for 31f35e0's message "+Hex(format)+" (3175880 calls 31f35e0 before creating it: native null call)");
    }
    void MissingCpuFeature(uint32_t key,bool terminate) override {
        Required(std::string("a CPU with the feature MSM2 checks (")+InstalledString(key)+(terminate?", fatal)":")"));
    }

    // SchedulerServices.
    void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name) override {
        return heaps.permanent().Allocate(bytes,alignment,name);
    }
    void* ReservePages(uint64_t page,uint64_t pages,uint32_t flags,const char* name) override {
        return host.memory().Reserve(page,pages,flags,name);
    }
    bool CommitPages(void* address,uint64_t page,uint64_t pages,uint32_t flags,const char* name) override {
        return host.memory().Commit(address,page,pages,flags,name);
    }
    void RecordAllocation(const char* name,uint64_t bytes) override {host.recordObjectAllocation(name,bytes);}
    void SetMainThreadPriority(uint32_t index) override {
        ApplyNativeThreadPriority(Installed<int32_t>(host.image(),0xa018ca0+index*4));
    }
    uint64_t CreateThread(uint32_t procedure,uint64_t argument,uint64_t stack,const char* name,int32_t priority,
                          int32_t threadAffinity) override {
        auto worker=std::make_shared<Worker>();
        std::function<void()> body;
        const bool havok=procedure==0x2a6d700;
        if(!havok&&procedure!=0x2a6d3f0)Required("a worker procedure "+Hex(procedure));
        body=[this,havok,argument,worker] {
            if(havok)msm2::jobs::HavokWorkerThread(scheduler,argument,*this);
            else msm2::jobs::WorkerThread(scheduler,argument,*this);
            std::lock_guard lock(worker->mutex);
            worker->exited=true;
            worker->done.notify_all();
        };
        const uint64_t id=threads.create(procedure,reinterpret_cast<void*>(argument),stack,priority,name,threadAffinity,std::move(body));
        std::lock_guard lock(workersMutex);
        workers[id]=worker;
        return id;
    }
    void ExitThread() override {threads.exit();}
    void WaitThread(uint64_t id) override {  // 3083ec0: WaitForSingleObject(handle, 1000)
        std::shared_ptr<Worker> worker;
        {std::lock_guard lock(workersMutex);const auto it=workers.find(id);if(it!=workers.end())worker=it->second;}
        if(!worker)return;
        std::unique_lock lock(worker->mutex);
        // 2a6e690 raises the shutdown byte and wakes the workers without their section, so a worker between its
        // shutdown test and its sleep misses the wake; 3083ec0 then gives up after 1000 ms and closes the handle,
        // leaving that thread asleep for the rest of the process.
        if(!worker->done.wait_for(lock,std::chrono::milliseconds(1000),[&]{return worker->exited;}))abandoned=true;
    }
    void InitializeSection(void* section,uint32_t spin) override {
        if(const auto error=sync.initialize(section,spin))Required("a critical section ("+error.message()+")");
    }
    void DeleteSection(void* section) override {sync.destroy(section);}
    void Enter(void* section) override {sync.lock(section);}
    void Leave(void* section) override {sync.unlock(section);}
    bool TryEnter(void* section) override {return sync.tryLock(section);}
    void InitializeCondition(void* condition) override {std::memset(condition,0,8);}  // CONDITION_VARIABLE_INIT
    void Wake(void* condition) override {sync.wake(condition);}
    void WakeAll(void* condition) override {sync.wakeAll(condition);}
    void Sleep(void* condition,void* section) override {sync.sleep(condition,section,0xffffffff);}
    bool SleepFor(void* condition,void* section,uint32_t milliseconds) override {return sync.sleep(condition,section,milliseconds);}
    bool CreateEvent(void** slot) override {
        std::lock_guard lock(eventsMutex);
        *slot=&events.emplace_back();
        return true;
    }
    void SetEvent(void* handle) override {
        auto* e=static_cast<Event*>(handle);
        std::lock_guard lock(e->mutex);
        e->set=true;
        e->signaled.notify_all();
    }
    void ResetEvent(void* handle) override {
        auto* e=static_cast<Event*>(handle);
        std::lock_guard lock(e->mutex);
        e->set=false;
    }
    void WaitEvent(void* handle) override {
        auto* e=static_cast<Event*>(handle);
        std::unique_lock lock(e->mutex);
        e->signaled.wait(lock,[e]{return e->set;});
    }
    void Spin() override {for(int i=0;i<20;++i)_mm_pause();}
    bool IsMainThread() override {return host.isMainThread();}
    uint8_t* ModuleTls() override {
        thread_local std::vector<std::unique_ptr<TlsBlock>> blocks;
        for(auto i=blocks.begin();i!=blocks.end();) {
            const auto owner=(*i)->owner.lock();
            if(!owner)i=blocks.erase(i);
            else if(owner==tls)return (*i)->bytes.data();
            else ++i;
        }
        blocks.push_back(std::make_unique<TlsBlock>(TlsBlock{tls,tls->initial}));
        return blocks.back()->bytes.data();
    }
    void RunJob(uint64_t function,uint8_t* job,void* stack,uint32_t bytes,uint32_t worker) override {
        const uint64_t rva=function-imageBase;
        if(rva==0x2bfc880) {msm2::jobs::FlushJob(job,physics.modelPlaceLoadsSingleThreaded,scheduler,*this,*this);return;}
        const auto it=bodies.find(uint32_t(rva));
        if(it==bodies.end())Required("a ported body for job function "+Hex(rva));
        it->second(job,stack,bytes,worker);
    }
    msm2::scratch::Scope* BeginScratch(msm2::scratch::Scope& scope) override {mainScratch.BeginScratch(scope);return &scope;}
    void* AllocateScratch(uint64_t bytes,uint64_t alignment) override {return mainScratch.AllocateScratch(bytes,uint32_t(alignment),0);}
    void EndScratch(msm2::scratch::Scope& scope) override {mainScratch.EndScratch(scope);}
    void EndFrameHook() override {Required("2a3fc30(bb51c20), 2a6c4d0's tail call");}
    // JobQueueServices / RenderWaitServices.
    void ReleaseItem(void* item) override {Required("2afcc80, 2bfc880's release of queued item "+Hex(reinterpret_cast<uint64_t>(item)));}
    int64_t Counter() override {
        timespec now;  // Wine's QueryPerformanceCounter: CLOCK_MONOTONIC_RAW in 100 ns units
        clock_gettime(CLOCK_MONOTONIC_RAW,&now);
        return int64_t(now.tv_sec)*10000000+now.tv_nsec/100;
    }
    double Frequency() override {return 1e7;}  //315b160: QueryPerformanceFrequency
    bool PumpQuit() override {Required("2e26f10, the window message pump 2c8dce0 runs while the render thread is late");}
};

Msm2Jobs::Msm2Jobs(Msm2SettingsHost& host,Msm2ActorHeaps& heaps,Msm2ActorScratch& scratch,Msm2Threads& threads,const Physics& physics)
    :impl_(std::make_unique<Impl>(host,heaps,scratch,threads,physics)) {}
Msm2Jobs::~Msm2Jobs() {
    if(!impl_->started)return;
    msm2::jobs::Shutdown(impl_->scheduler,*impl_);
    // An abandoned worker still sleeps on the scheduler's condition: its state (native .bss) stays, as in the game.
    if(impl_->abandoned)impl_.release();
}
void Msm2Jobs::detectCpu() {
    msm2::jobs::DetectCpu(impl_->cpu,*impl_);
}
bool Msm2Jobs::initializeTopology() {
    Impl& i=*impl_;
    i.loggerCreated=true;  // 3175880 created c1c4938 before the application's pre-init runs
    msm2::jobs::TopologyState state{i.cpu,i.affinity,i.scheduler,i.workerOverride};
    return msm2::jobs::InitializeTopology(state,i);
}
bool Msm2Jobs::initializeScheduler() {
    Impl& i=*impl_;
    if(i.started)throw std::logic_error("MSM2 job scheduler already started");
    const uint32_t capacity=Read<uint32_t>(i.host.settings().engine().b,0x98);  // Engine.JobBatchMax (c142bd8)
    const msm2::jobs::SchedulerInputs inputs=i.Inputs();
    i.started=true;
    return msm2::jobs::InitializeScheduler(i.scheduler,capacity,inputs,i);
}
void Msm2Jobs::flushJobQueue() {msm2::jobs::FlushQueue(impl_->scheduler,impl_->queue,impl_->imageBase,*impl_);}
float Msm2Jobs::waitForRender(bool all) {
    Impl& i=*impl_;
    msm2::jobs::RenderWaitState state{i.host.settings().render().b[0],*reinterpret_cast<int32_t*>(i.render.b),i.render.b[4],
        i.render.b[5],i.render.b+0x18,i.render.b+0x20,i.renderWait,nullptr};
    return msm2::jobs::WaitForRender(i.scheduler,state,all,i,i);
}
void Msm2Jobs::waitIdle() {msm2::jobs::WaitIdle(impl_->scheduler,*impl_);}
uint64_t Msm2Jobs::submit(msm2::jobs::Descriptor& d,int32_t references) {return msm2::jobs::Submit(impl_->scheduler,d,references,*impl_);}
void Msm2Jobs::wait(uint64_t handle) {msm2::jobs::Wait(impl_->scheduler,handle,*impl_);}
void Msm2Jobs::endFrame() {msm2::jobs::EndFrame(impl_->scheduler,*impl_);}
void Msm2Jobs::registerJob(uint32_t rva,Body body) {impl_->bodies[rva]=std::move(body);}
msm2::scratch::Header* Msm2Jobs::workerScratch() {return msm2::jobs::CurrentWorkerScratch(impl_->scheduler,*impl_);}
const msm2::jobs::Affinity& Msm2Jobs::affinity() const {return impl_->affinity;}
msm2::jobs::Scheduler& Msm2Jobs::scheduler() {return impl_->scheduler;}
msm2::jobs::SchedulerServices& Msm2Jobs::services() {return *impl_;}
msm2::jobs::JobQueue& Msm2Jobs::jobQueue() {return impl_->queue;}
}  // namespace tse
