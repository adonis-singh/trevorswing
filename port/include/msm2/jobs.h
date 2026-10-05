// MSM2's job system: CPU detection 31f35e0, thread topology 2a6ded0, the JobScheduler (2a6cef0, two queues of
// worker threads, submission 2a6e750, dependency/parent tracking, completion, waits, idle flush, frame reset) and
// the bec7150 job queue (2bfe080/2bfc880/2bfe980) plus the render-thread wait 2c8dce0 used by the asset frame.
// State lives in native-layout images of the .bss regions; OS calls are services.
//
// Images:
//   CpuInfo   c1c4b60..c1c4d10: +4 group count, +8 logical, +c cores, +10 class!=0 cores, +14 class-0 cores,
//             +18 hybrid, +19 SMT, +1c L3 count, +20 family, +24 model, +2a valid, +2b AVX, +2c F16C, +2d AVX2,
//             +2e vendor (cpuid 0 ebx/edx/ecx), +3b brand (48 bytes, +6b terminator), +70 L3 masks[8],
//             +b0 first-thread masks[8] (by group), +f0 class!=0 masks[8], +130 class-0 masks[8], +170 group masks[8].
//   Affinity  c149e10..c149e48: +0/+4 reserved-core masks, +8 queue-1 affinity, +c queue-0 affinity,
//             +10 (c149e20, thread affinity read by 3083550), +1c..+34 the same.
//   Scheduler bd24db0..bd259d0: +0 workers N, +4 2N, +8 N+2, +c N (gated worker index), +10 N+1 (main thread index),
//             +14 worker mask, +18 default mask without gated bit, +1c workers|gated, +20 default mask (2a6c250),
//             +24 gated bit, +28 main-thread bit, +2c topology mode, +30 gate section held, +31 gate active,
//             +38/+3c gate cursors, +40/+5e8 queues (0x5a8 each), +b90 dependency lists, +bc0 their section,
//             +bf0 gate section.
//   Queue (0x5a8): worker w at +w*0x50 {+0 thread id, +8 scratch header (0x38), +40 stack, +48 ready cursor};
//             +500 workers, +508 jobs (0xc0 each), +510 capacity, +514 used, +518 work condition, +520 progress
//             condition, +528 ready handles, +530 capacity, +534 ready count, +538 section, +568 submit section,
//             +598 generation, +59c active workers, +5a0 shutdown.
//   Job (0xc0): +0 handle, +8 dependency, +10 parent, +18 name, +20 pending references, +28 event,
//             +30..+88 descriptor data, +88 function, +90 affinity mask, +94 flags (1 queue 1, 2 inline-parent,
//             4 scheduled), +98 started items, +9c finished items, +a0 items.
//   Lists (0x60, bd25940): +0 waiters, +8 dependencies, +10 count, +14 capacity, +18 parents, +20 children,
//             +28 count, +2c capacity, +30 section.
// Handles: generation<<32 | slot<<1 | queue.
#pragma once
#include <cstdint>
#include "msm2/scratch.h"

namespace msm2::jobs {
struct alignas(16) CpuInfo {uint8_t b[0x1b0]{};};
struct alignas(16) Affinity {uint8_t b[0x38]{};};
struct alignas(16) Scheduler {uint8_t b[0xc20]{};};
struct alignas(16) Descriptor {uint8_t b[0x88]{};};  // 2a6c250: +0 function, +8 name, +10 items, +18 data (0x58),
                                                     // +70 mask, +74 flags, +78 dependency, +80 parent
struct alignas(16) JobQueue {uint8_t b[0x8020]{};};  // bec7150: +0 jobs[0x800], +4000 count, +4008 releases[0x800],
                                                     // +8008 count, +8010 flush job, +8018 flush generation
constexpr uint32_t kCpuInfoRva=0xc1c4b60,kAffinityRva=0xc149e10,kSchedulerRva=0xbd24db0,kJobQueueRva=0xbec7150;
constexpr uint32_t kWorkerOverrideRva=0xbae8ea0;  // command-line worker count, 0 without one
constexpr uint32_t kQueue[2]={0x40,0x5e8};

// Logical processor information records as GetLogicalProcessorInformationEx returns them.
struct TopologyServices {
    virtual ~TopologyServices()=default;
    // GetLogicalProcessorInformationEx(relation, buffer, &length): false (with the required length) when the
    // buffer is null or short, or on failure.
    virtual bool ProcessorInformation(uint32_t relation,void* buffer,uint32_t& length)=0;
    virtual void Cpuid(uint32_t leaf,uint32_t subleaf,uint32_t registers[4])=0;  // eax, ebx, ecx, edx
    virtual uint32_t HardwareConcurrency()=0;  //50613bc MSVCP140 _Thrd_hardware_concurrency
    // 3175fd0 logger vf9 (category 5d39da0). `value` is the format's %d argument for 5d39d80/5d39db0.
    virtual void Log(uint32_t formatRva,int32_t value)=0;
    // 3175fc0 vf7(key) -> MessageBoxW, then TerminateProcess(GetCurrentProcess(), -1) when `terminate`.
    virtual void MissingCpuFeature(uint32_t keyRva,bool terminate)=0;
};
void DetectCpu(CpuInfo&,TopologyServices&);  //31f35e0
struct TopologyState {CpuInfo& cpu;Affinity& affinity;Scheduler& scheduler;const uint32_t& workerOverride;};
bool InitializeTopology(TopologyState&,TopologyServices&);  //2a6ded0

struct SchedulerInputs {
    const Affinity& affinity;            // c149e18 queue-1 / c149e1c queue-0 worker affinity
    const uint8_t& physicsEnable;        // c143c98 Physics.PhysicsEnable: workers run 2a6d700 (Havok FTZ scope)
    const uint8_t& threadScratchSafety;  // c1c4882 SystemMemory.ThreadScratchSafety: guarded page stacks
    const uint64_t& pageSize;            // 837c948
    const char* const* names;            // 9f10110: [queue*16 + worker] thread names
    const char* queueName;               // 5d39cd8 (jobs, ready list, worker stacks)
    const char* stackName;               // 5d39d28 (guarded worker stacks)
    const char* scratchName;             // 5d39d48 "ThreadScratch"
    const char* workerScratchName;       // 5d39d58
    const char* listNames[4];            // 5d39f18 m_Waiters, 5d39f30 m_Dependencies, 5d39f50 m_Parents, 5d39f68 m_Children
};
struct SchedulerServices {
    virtual ~SchedulerServices()=default;
    virtual void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name)=0;  //2af4460
    virtual void* ReservePages(uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name)=0;  //31341e0
    virtual bool CommitPages(void* address,uint64_t pageSize,uint64_t pages,uint32_t flags,const char* name)=0;  //3133f50
    virtual void RecordAllocation(const char* name,uint64_t bytes)=0;  //30f7a90
    virtual void SetMainThreadPriority(uint32_t index)=0;  //3083be0: SetThreadPriority(GetCurrentThread(), a018ca0[index])
    // 3083530 -> 3083de0 with procedure 2a6d3f0/2a6d700; returns the thread id (0 on failure).
    virtual uint64_t CreateThread(uint32_t procedureRva,uint64_t argument,uint64_t stack,const char* name,
                                  int32_t priority,int32_t affinity)=0;
    virtual void ExitThread()=0;            //30835e0 (value -1)
    virtual void WaitThread(uint64_t id)=0; //3083ec0 (1000 ms)
    // Kernel objects at their native addresses.
    virtual void InitializeSection(void* section,uint32_t spinCount)=0;  //3083310
    virtual void DeleteSection(void* section)=0;  //3083120 (DeleteCriticalSection; the port zeroes the 0x28 bytes)
    virtual void Enter(void* section)=0;          //3083150
    virtual void Leave(void* section)=0;          //3083340
    virtual bool TryEnter(void* section)=0;       //3083370
    virtual void InitializeCondition(void* condition)=0;  //30832f0
    virtual void Wake(void* condition)=0;         //3083360
    virtual void WakeAll(void* condition)=0;      //30830e0
    virtual void Sleep(void* condition,void* section)=0;  //3083390 (INFINITE)
    virtual bool SleepFor(void* condition,void* section,uint32_t milliseconds)=0;  //30833a0
    virtual bool CreateEvent(void** event)=0;     //30831c0 (manual reset, not signaled, name 52fa863)
    virtual void SetEvent(void* event)=0;         //3083270
    virtual void ResetEvent(void* event)=0;       //3083260
    virtual void WaitEvent(void* event)=0;        //3083290 (INFINITE)
    virtual void Spin()=0;                        //3083450 (20 pause instructions)
    virtual bool IsMainThread()=0;                //30838d0
    virtual uint8_t* ModuleTls()=0;               // this thread's module TLS block (+20 queue, +24 worker, +28 generation)
    // A job's function (job+0x88) at its native address: fn(job, stack, bytes, worker).
    virtual void RunJob(uint64_t function,uint8_t* job,void* stack,uint32_t bytes,uint32_t worker)=0;
    // Main-thread scratch for help loops: 2af35f0 / 2af4490 / 2af3660.
    virtual scratch::Scope* BeginScratch(scratch::Scope&)=0;
    virtual void* AllocateScratch(uint64_t bytes,uint64_t alignment)=0;
    virtual void EndScratch(scratch::Scope&)=0;
    virtual void EndFrameHook()=0;                //2a6c4d0's tail call 2a3fc30(bb51c20)
};
void ConstructScheduler(Scheduler&);  // static initializers 264770 (2a6c1e0 x2), 2647b0, 2647c0
bool InitializeScheduler(Scheduler&,uint32_t capacity,const SchedulerInputs&,SchedulerServices&);  //2a6cef0
bool InitializeQueue(Scheduler&,uint32_t queue,uint32_t capacity,const SchedulerInputs&,SchedulerServices&);  //2a6d030
void WorkerThread(Scheduler&,uint64_t argument,SchedulerServices&);  //2a6d3f0
void HavokWorkerThread(Scheduler&,uint64_t argument,SchedulerServices&);  //2a6d700 (47d75a0 FTZ scope, then 2a6d3f0)
void InitializeDescriptor(Descriptor&,const Scheduler&);  //2a6c250
uint64_t Submit(Scheduler&,Descriptor&,int32_t references,SchedulerServices&);  //2a6e750 (2a6e740: references 1)
uint64_t SubmitJob(Scheduler&,uint64_t function,uint64_t name,int32_t items,const void* data,uint32_t mask,
                   uint32_t flags,uint64_t dependency,SchedulerServices&);  //2a6e490
uint64_t SubmitBarrier(Scheduler&,uint64_t dependency,uint64_t parent,SchedulerServices&);  //2a6de80
void InitializeJob(uint8_t* job,uint64_t function,uint64_t name,const void* data,uint32_t items,uint32_t mask,
                   uint32_t flags,SchedulerServices&);  //2a6ce30
uint8_t* Resolve(const Scheduler&,uint64_t handle);  //2a6c690
void Schedule(Scheduler&,uint8_t* job,uint8_t* queue,SchedulerServices&);  //2a6db80 (submit section held)
void Complete(Scheduler&,uint8_t* job,SchedulerServices&);  //2a6d800
void CompleteHandle(Scheduler&,uint64_t handle,SchedulerServices&);  //2a6c3f0
void AddReference(uint8_t* job,SchedulerServices&);  //2a6da90
bool IsComplete(const Scheduler&,uint64_t handle);   //2a6d310
bool IsPending(const Scheduler&,uint64_t handle);    //2a6d3e0
bool IsScheduled(const Scheduler&,uint64_t handle);  //2a6d380
// Dependency lists (2a6dab0 layout).
void InitializeLists(Scheduler&,uint8_t* lists,uint32_t capacity,const SchedulerInputs&,SchedulerServices&);  //2a6dab0
void ResetLists(uint8_t* lists);  //2a6db70
void AddWaiter(uint8_t* lists,uint64_t waiter,uint64_t dependency);  //2a6d7d0
void AddChild(uint8_t* lists,uint64_t child,uint64_t parent);  //2a6d7a0
void Release(Scheduler&,uint8_t* lists,uint64_t key,uint64_t* keys,uint64_t* values,uint32_t capacity,
             int32_t& count,SchedulerServices&);  //2a6d8f0
void ReleaseWaiters(Scheduler&,uint8_t* lists,uint64_t key,SchedulerServices&);   //2a6d770
void ReleaseChildren(Scheduler&,uint8_t* lists,uint64_t key,SchedulerServices&);  //2a6d740
uint64_t RemoveAll(uint64_t key,uint64_t* keys,uint64_t* values,uint32_t count,uint64_t* removed);  //2a6e3c0
int64_t FindValue(uint64_t value,const uint64_t* array,uint64_t stride,uint64_t count);  //308e350
// Waiting and helping.
void Wait(Scheduler&,uint64_t handle,SchedulerServices&);  //2a6eb60
void WaitBlocking(uint8_t* job,SchedulerServices&);  //2a6ebf0
void WaitHelping(Scheduler&,uint8_t* job,bool help,SchedulerServices&);  //2a6ec40
void WaitHandleBlocking(const Scheduler&,uint64_t handle,SchedulerServices&);  //2a6ef20
bool RunChildren(Scheduler&,uint8_t* job,SchedulerServices&);  //2a6c950
bool RunOne(Scheduler&,SchedulerServices&);  //2a6caf0
bool RunUntil(Scheduler&,uint8_t* job,SchedulerServices&);  //2a6cc60
bool RunGated(Scheduler&,void* stack,uint64_t bytes,SchedulerServices&);  //2a6c780
void WaitGated(Scheduler&,uint64_t handle,void* const& stack,const uint32_t& bytes,SchedulerServices&);  //2a6efd0 (c0b1118/c0b1120, read once)
void OpenGate(Scheduler&,SchedulerServices&);   //2a6c480
void CloseGate(Scheduler&,SchedulerServices&);  //2a6c450
void WaitIdle(Scheduler&,SchedulerServices&);   //2a6ea90
void EndFrame(Scheduler&,SchedulerServices&);   //2a6c4d0
uint64_t Snapshot(const Scheduler&);            //2a6e660 (queue 0 used | queue 1 used << 32)
void WaitSince(Scheduler&,uint64_t snapshot,SchedulerServices&);  //2a6e940
void Shutdown(Scheduler&,SchedulerServices&);   //2a6e690
bool AnyActive(const Scheduler&);               //2a6c3d0
int32_t Remaining(const Scheduler&,bool queue1);  //2a6c670
bool IsGatedWorker(const Scheduler&,uint32_t worker);  //2a6e680
// Current-thread worker queries over module TLS (+20 queue, +24 worker).
scratch::Header* CurrentWorkerScratch(Scheduler&,SchedulerServices&);  //2a6c730
int32_t CurrentWorkerIndex(SchedulerServices&);  //2a6c650
int32_t CurrentGlobalWorker(const Scheduler&,SchedulerServices&);  //2a6c6f0
uint32_t WorkerScratchFront(Scheduler&,SchedulerServices&);  //2a6e590
uint32_t* WorkerScratchFront(Scheduler&,uint32_t* out,SchedulerServices&);  //2a6c280
void SetWorkerScratchFront(Scheduler&,uint64_t front,const uint64_t& pageSize,SchedulerServices&);  //2a6e5e0
void SetWorkerScratchFront(Scheduler&,const uint32_t* front,const uint64_t& pageSize,SchedulerServices&);  //2a6c350
void* AllocateWorkerScratch(Scheduler&,uint32_t bytes,int64_t alignment,const uint64_t& pageSize,
                            scratch::Env&,SchedulerServices&);  //2a6e520

// bec7150.
struct JobQueueServices {
    virtual ~JobQueueServices()=default;
    virtual void ReleaseItem(void* item)=0;  //2afcc80 (2bfc880's per-item release)
};
void FlushQueue(Scheduler&,JobQueue&,uint64_t imageBase,SchedulerServices&);  //2bfe080 (job 2bfc880, name 5d51030)
void FlushJob(uint8_t* job,const uint8_t& singleThreaded,Scheduler&,JobQueueServices&,SchedulerServices&);  //2bfc880
uint64_t QueueJob(Scheduler&,JobQueue&,uint64_t function,const void* data,const uint8_t& serial,uint64_t imageBase,
                  SchedulerServices&);  //2bfe980 (name 5d50f00, Physics.SingleThreadedInZonePlaceLoads)
void** AddRelease(JobQueue&,void* const* item);  //2bfc6d0 (releases at +4008): the slot, null when full
void WaitFlush(Scheduler&,JobQueue&,SchedulerServices&);   //2bfec70
void WaitQueued(Scheduler&,JobQueue&,SchedulerServices&);  //2bfecb0

// 2c8dce0: waits for the render thread's frame (state c0b3c60) while running jobs; 0.0 without one.
struct RenderWaitState {
    const uint8_t& renderEnable;  // c144400 Render settings +0
    volatile int32_t& state;      // c0b3c60
    uint8_t& waiting;uint8_t& mainOnly;  // c0b3c64/c0b3c65
    void* condition;void* section;  // c0b3c78/c0b3c80
    float& waitTime;              // c0b4c14
    uint8_t* application;         // bd53ce0 (+8a8, +8ac)
};
struct RenderWaitServices {
    virtual ~RenderWaitServices()=default;
    virtual int64_t Counter()=0;     //QueryPerformanceCounter
    virtual double Frequency()=0;    //315b160
    virtual bool PumpQuit()=0;       //2e26f10 (PeekMessage loop, WM_QUIT)
};
float WaitForRender(Scheduler&,RenderWaitState&,bool all,RenderWaitServices&,SchedulerServices&);  //2c8dce0
}  // namespace msm2::jobs
