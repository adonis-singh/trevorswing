// MSM2's job system in the Game: the native .bss images of the CPU detection (c1c4b60), thread affinity (c149e10),
// JobScheduler (bd24db0) and the bec7150 job queue, with the host OS as their platform: processor records and
// counts as Proton's ntdll answers them on this machine (msm2_host_cpu), thread priorities as wineserver applies
// them (msm2_thread_priority), worker threads through Msm2Threads (3083de0), sections/conditions through
// PlatformSync and manual-reset events.
#pragma once
#include "msm2/jobs.h"
#include <cstdint>
#include <functional>
#include <memory>

namespace tse {
class Msm2SettingsHost;
class Msm2ActorHeaps;
class Msm2ActorScratch;
class Msm2Threads;
class Msm2Jobs {
public:
    // Physics settings container c143be0 (descriptor 9fff288, type 9ffeff0): +4 SingleThreadedInZonePlaceLoads,
    // +5 SingleThreadedInModelPlaceLoads, +b8 PhysicsEnable. Owned by the settings host; they outlive this owner.
    struct Physics {const uint8_t& zonePlaceLoadsSingleThreaded;const uint8_t& modelPlaceLoadsSingleThreaded;
                    const uint8_t& physicsEnable;};
    // A job function at its native address (job+0x88): fn(job, stack, bytes, worker).
    using Body=std::function<void(uint8_t* job,void* stack,uint32_t bytes,uint32_t worker)>;
    // Settings, heaps (2af4460), the main scratch (2af35f0/2af4490/2af3660) and thread records outlive this owner.
    Msm2Jobs(Msm2SettingsHost&,Msm2ActorHeaps&,Msm2ActorScratch&,Msm2Threads&,const Physics&);
    ~Msm2Jobs();  // 2a6e690 after a started scheduler: workers stop and are waited for
    Msm2Jobs(const Msm2Jobs&)=delete;
    Msm2Jobs& operator=(const Msm2Jobs&)=delete;
    // 2a6bcd0's order: InitAllocator 2af3fa0, then these two on the main thread, before FileSystem 2a418d0.
    bool initializeTopology();   //2a6ded0 (31f35e0 inside)
    bool initializeScheduler();  //2a6cef0(Engine.JobBatchMax c142bd8): two queues of workers, main thread priority
    // Asset frame (295ea30 / 295f010).
    void flushJobQueue();        //2bfe080(bec7150)
    float waitForRender(bool all);  //2c8dce0
    void waitIdle();             //2a6ea90
    // General use.
    uint64_t submit(msm2::jobs::Descriptor&,int32_t references=1);  //2a6e750 (2a6e740 when 1)
    void wait(uint64_t handle);  //2a6eb60
    void endFrame();             //2a6c4d0
    void registerJob(uint32_t functionRva,Body);  // ported body for a native job function
    msm2::scratch::Header* workerScratch();  //2a6c730: the scratch SelectionServices::WorkerScratch answer
    const msm2::jobs::Affinity& affinity() const;  // c149e20 is 3083550's thread affinity (FileSystem threads)
    msm2::jobs::Scheduler& scheduler();
    msm2::jobs::SchedulerServices& services();
    msm2::jobs::JobQueue& jobQueue();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// 31f35e0 on this host's processor answers into the module's CpuInfo c1c4b60: 3175880 (Nixxes platform init, from
// WinMain) runs it at 31758b8, before it creates the logger c1c4938 (a message there would be a native null call).
void DetectHostCpu(Msm2SettingsHost&);
}  // namespace tse
