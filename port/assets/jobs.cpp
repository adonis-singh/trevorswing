// MSM2's JobScheduler (2a6c1e0..2a6f080), the bec7150 job queue (2bfc6d0..2bfecb0) and 2c8dce0.
#include "msm2/jobs.h"
#include <atomic>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#include <xmmintrin.h>

namespace msm2::jobs {
namespace {
// Scheduler state is shared with worker threads: every field access is a single aligned access, as natively.
template<class T> T Load(const void* p,uint64_t offset) {
    return std::atomic_ref<T>(*reinterpret_cast<T*>(const_cast<uint8_t*>(static_cast<const uint8_t*>(p))+offset)).load(std::memory_order_relaxed);
}
template<class T> void Store(void* p,uint64_t offset,T v) {
    std::atomic_ref<T>(*reinterpret_cast<T*>(static_cast<uint8_t*>(p)+offset)).store(v,std::memory_order_relaxed);
}
template<class T> T Add(void* p,uint64_t offset,T v) {  // lock xadd: returns the previous value
    return std::atomic_ref<T>(*reinterpret_cast<T*>(static_cast<uint8_t*>(p)+offset)).fetch_add(v);
}
template<class T> void Or(void* p,uint64_t offset,T v) {
    std::atomic_ref<T>(*reinterpret_cast<T*>(static_cast<uint8_t*>(p)+offset)).fetch_or(v);
}
template<class T> T* At(uint64_t address) {return reinterpret_cast<T*>(address);}
[[noreturn]] void Stop(const std::string& what) {throw std::logic_error("MSM2 job system: "+what);}
// Scheduler offsets (from bd24db0).
constexpr uint64_t kWorkers=0,kGatedIndex=0xc,kMainIndex=0x10,kWorkerMask=0x14,kDefaultNoGated=0x18,kDefaultMask=0x20,
                   kGatedBit=0x24,kMainBit=0x28,kGateHeld=0x30,kGateActive=0x31,kGateCursor=0x38,kLists=0xb90,
                   kGateSection=0xbf0;
// Queue offsets.
constexpr uint64_t kQWorkers=0x500,kQJobs=0x508,kQCapacity=0x510,kQUsed=0x514,kQWork=0x518,kQProgress=0x520,
                   kQReady=0x528,kQReadyCapacity=0x530,kQReadyCount=0x534,kQSection=0x538,kQSubmit=0x568,
                   kQGeneration=0x598,kQActive=0x59c,kQShutdown=0x5a0;
// Job offsets.
constexpr uint64_t kJHandle=0,kJDependency=8,kJParent=0x10,kJName=0x18,kJPending=0x20,kJEvent=0x28,kJData=0x30,
                   kJFunction=0x88,kJMask=0x90,kJFlags=0x94,kJStarted=0x98,kJFinished=0x9c,kJItems=0xa0;
uint8_t* Queue(Scheduler& s,uint64_t q) {return s.b+kQueue[q&1];}
const uint8_t* Queue(const Scheduler& s,uint64_t q) {return s.b+kQueue[q&1];}
uint8_t* Lists(Scheduler& s) {return s.b+kLists;}
uint8_t* JobAt(const uint8_t* queue,uint64_t slot) {return Load<uint8_t*>(queue,kQJobs)+slot*0xc0;}
// The resolve sequence inlined everywhere: null for 0, a stale generation or an unused slot.
uint8_t* ResolveIn(const Scheduler& s,uint64_t handle) {
    if(!handle)return nullptr;
    const uint8_t* queue=Queue(s,handle&1);
    const uint32_t slot=uint32_t(handle>>1)&0x3fffffff;
    if(uint32_t(handle>>32)!=Load<uint32_t>(queue,kQGeneration))return nullptr;
    if(int32_t(slot)>=Load<int32_t>(queue,kQUsed))return nullptr;
    return JobAt(queue,slot);
}
// "Unfinished": finished < items, or references remain.
bool Incomplete(const uint8_t* job) {
    return Load<int32_t>(job,kJFinished)<Load<int32_t>(job,kJItems)||Load<int32_t>(job,kJPending)!=0;
}
bool Startable(const uint8_t* job,uint32_t bit) {
    return Load<int32_t>(job,kJStarted)<Load<int32_t>(job,kJItems)&&(Load<uint32_t>(job,kJMask)&bit);
}
// A ready handle that no longer resolves is dereferenced by the original (null + 0x98 / +0x9c / +0x10).
uint8_t* ResolveReady(const Scheduler& s,uint64_t handle,const char* where) {
    uint8_t* job=ResolveIn(s,handle);
    if(!job)Stop(std::string(where)+" reads a stale ready handle through null (native access violation)");
    return job;
}
uint8_t* Tls(SchedulerServices& services) {return services.ModuleTls();}
uint8_t* WorkerScratchAddress(Scheduler& s,SchedulerServices& services) {  // the 2a6c280 family's address
    const uint8_t* tls=Tls(services);
    const int64_t q=Load<int32_t>(tls,0x20);
    if(q==-1)return nullptr;
    const int64_t w=Load<int32_t>(tls,0x24);
    return s.b+0x48+q*0x5a8+w*0x50;  // bd24df8
}
// Main-thread help: run `job` on the main thread's scratch (2af35f0 / 2af4490 / 2af3660).
bool RunOnMain(Scheduler& s,uint8_t* job,uint64_t alignment,SchedulerServices& services) {
    scratch::Scope scope;
    services.BeginScratch(scope);
    void* stack=services.AllocateScratch(0x100000,alignment);
    if(stack)services.RunJob(Load<uint64_t>(job,kJFunction),job,stack,0x100000,Load<uint32_t>(s.b,kMainIndex));
    services.EndScratch(scope);
    return stack!=nullptr;
}
void CopyDescriptor(uint8_t* job,const uint8_t* data) {std::memcpy(job+kJData,data,0x58);}
void ArmEvent(uint8_t* job,SchedulerServices& services) {
    if(!Load<uint64_t>(job,kJEvent))services.CreateEvent(reinterpret_cast<void**>(job+kJEvent));
    else services.ResetEvent(Load<void*>(job,kJEvent));
    std::atomic_thread_fence(std::memory_order_seq_cst);
}
}  // namespace

void ConstructScheduler(Scheduler& s) {
    // 264770: 2a6c1e0 over two queues (sixteen worker records whose scratch headers 3132eb0 constructs, two
    // conditions, two sections); 2647b0/2647c0 zero the list and gate sections. All of it lands on zero .bss.
    for(uint32_t q=0;q<2;++q) {
        uint8_t* queue=Queue(s,q);
        for(uint32_t w=0;w<16;++w)scratch::Construct(*reinterpret_cast<scratch::Header*>(queue+w*0x50+8));
        std::memset(queue+kQWork,0,8);std::memset(queue+kQProgress,0,8);
        std::memset(queue+kQSection,0,0x28);std::memset(queue+kQSubmit,0,0x28);
    }
    std::memset(s.b+kLists+0x30,0,0x28);
    std::memset(s.b+kGateSection,0,0x28);
}

void InitializeLists(Scheduler&,uint8_t* lists,uint32_t capacity,const SchedulerInputs& in,SchedulerServices& services) {
    const uint64_t bytes=uint64_t(capacity)*8;
    Store(lists,0,services.AllocatePermanent(bytes,8,in.listNames[0]));
    Store(lists,8,services.AllocatePermanent(bytes,8,in.listNames[1]));
    Store<int32_t>(lists,0x10,0);
    Store<uint32_t>(lists,0x14,capacity);
    Store(lists,0x18,services.AllocatePermanent(bytes,8,in.listNames[2]));
    Store(lists,0x20,services.AllocatePermanent(bytes,8,in.listNames[3]));
    Store<int32_t>(lists,0x28,0);
    Store<uint32_t>(lists,0x2c,capacity);
    services.InitializeSection(lists+0x30,0x50);
}

bool InitializeScheduler(Scheduler& s,uint32_t capacity,const SchedulerInputs& in,SchedulerServices& services) {
    services.SetMainThreadPriority(6);
    services.InitializeSection(s.b+kGateSection,0x50);
    s.b[kGateHeld]=0;
    s.b[kGateActive]=0;
    InitializeLists(s,Lists(s),capacity,in,services);
    if(!InitializeQueue(s,0,capacity,in,services))return false;
    return InitializeQueue(s,1,capacity,in,services);
}

bool InitializeQueue(Scheduler& s,uint32_t kind,uint32_t capacity,const SchedulerInputs& in,SchedulerServices& services) {
    uint8_t* q=Queue(s,kind);
    q[kQShutdown]=0;
    const int64_t workers=Load<int32_t>(s.b,kWorkers);
    Store<int32_t>(q,kQWorkers,int32_t(workers));
    services.InitializeSection(q+kQSubmit,0x50);
    Store<uint32_t>(q,kQGeneration,1);
    const int64_t n=int32_t(capacity);
    uint8_t* jobs=static_cast<uint8_t*>(services.AllocatePermanent(uint64_t(n*0xc0),0x80,in.queueName));
    Store(q,kQJobs,jobs);
    Store<uint32_t>(q,kQCapacity,capacity);
    Store<int32_t>(q,kQUsed,0);
    std::memset(jobs,0,(uint64_t(n*0xc0)+15)/16*16);  // 3133c60 zeroes whole 16-byte units
    uint8_t* ready=static_cast<uint8_t*>(services.AllocatePermanent(uint64_t(n*8),0x80,in.queueName));
    Store(q,kQReady,ready);
    Store<int32_t>(q,kQReadyCount,0);
    Store<uint32_t>(q,kQReadyCapacity,capacity);
    std::memset(ready,0,(uint64_t(n*8)+15)/16*16);
    services.InitializeSection(q+kQSection,0x50);
    services.InitializeCondition(q+kQWork);
    services.InitializeCondition(q+kQProgress);
    Store<int32_t>(q,kQActive,Load<int32_t>(s.b,kWorkers));
    const uint32_t procedure=in.physicsEnable?0x2a6d700:0x2a6d3f0;
    const int32_t priority=kind==1?5:3;
    for(int64_t w=0;w<workers;++w) {
        uint8_t* worker=q+w*0x50;
        Store<int32_t>(worker,0x48,0);
        if(in.threadScratchSafety) {
            const uint32_t page=uint32_t(in.pageSize);
            if(!page)Stop("2a6d1fa divides by page size 837c948 = 0 (native divide fault)");
            const uint32_t pages=((page+0xfffff)&uint32_t(-int32_t(page)))/page;
            uint8_t* base=static_cast<uint8_t*>(services.ReservePages(in.pageSize,pages+2,1,in.stackName));
            uint8_t* stack=base+in.pageSize;
            services.CommitPages(stack,in.pageSize,pages,0,in.stackName);
            Store(worker,0x40,stack);
            services.RecordAllocation(in.scratchName,0x100000);
        } else Store(worker,0x40,services.AllocatePermanent(0x100000,0x80,in.queueName));
        scratch::Initialize(*reinterpret_cast<scratch::Header*>(worker+8),Load<void*>(worker,0x40),0x100000,8,0,
                            in.workerScratchName,nullptr,0);
        const int32_t affinity=Load<int32_t>(in.affinity.b,kind==1?8:0xc);
        Store<uint64_t>(worker,0,services.CreateThread(procedure,uint64_t(uint32_t(w))|uint64_t(kind)<<32,0xf000,
                                                       in.names[kind*16+w],priority,affinity));
    }
    return true;
}

void WorkerThread(Scheduler& s,uint64_t argument,SchedulerServices& services) {
    const uint32_t w=uint16_t(argument),kind=uint32_t(argument>>32);
    uint8_t* tls=Tls(services);
    Store<int32_t>(tls,0x20,int32_t(kind));
    Store<int32_t>(tls,0x24,int32_t(w));
    uint8_t* q=s.b+kQueue[0]+uint64_t(kind)*0x5a8;
    uint8_t* worker=q+uint64_t(w)*0x50;
    const uint32_t bit=1u<<(w&31);
    _mm_setcsr(_mm_getcsr()|0x8040);
    services.Enter(q+kQSection);
    while(!Load<uint8_t>(q,kQShutdown)) {
        const int32_t cursor=Load<int32_t>(worker,0x48);
        if(cursor<Load<int32_t>(q,kQReadyCount)) {
            const uint64_t handle=Load<uint64_t>(Load<uint8_t*>(q,kQReady),uint64_t(uint32_t(cursor))*8);
            uint8_t* job=ResolveReady(s,handle,"the worker loop 2a6d3f0");
            if(Startable(job,bit)) {
                services.Leave(q+kQSection);
                if(!(Load<uint8_t>(worker,0x20)&1)) {Store<uint64_t>(worker,0x14,0);Store<uint32_t>(worker,0x30,0);}
                services.RunJob(Load<uint64_t>(job,kJFunction),job,Load<void*>(worker,0x40),0x100000,w);
                services.Enter(q+kQSection);
                const uint32_t generation=Load<uint32_t>(q,kQGeneration);
                Store(worker,0x48,Load<int32_t>(worker,0x48)+1);
                Store(tls,0x28,generation);
                services.WakeAll(q+kQProgress);
            } else {
                Store(worker,0x48,Load<int32_t>(worker,0x48)+1);
                services.WakeAll(q+kQProgress);
            }
        } else {
            Store(q,kQActive,Load<int32_t>(q,kQActive)-1);
            services.Sleep(q+kQWork,q+kQSection);
            Store(tls,0x28,Load<uint32_t>(q,kQGeneration));
        }
    }
    Store(q,kQActive,Load<int32_t>(q,kQActive)-1);
    services.Leave(q+kQSection);
    services.ExitThread();
}

void HavokWorkerThread(Scheduler& s,uint64_t argument,SchedulerServices& services) {
    _mm_setcsr(_mm_getcsr()|0x8000);  // 4785160 -> 47d75a0(1): flush-to-zero scope
    WorkerThread(s,argument,services);
}

void InitializeDescriptor(Descriptor& d,const Scheduler& s) {
    Store<uint64_t>(d.b,0,0);Store<uint64_t>(d.b,8,0);Store<uint32_t>(d.b,0x10,0);
    Store(d.b,0x70,Load<uint32_t>(s.b,kDefaultMask));
    Store<uint32_t>(d.b,0x74,0);
    Store<uint64_t>(d.b,0x78,0);Store<uint64_t>(d.b,0x80,0);
}

uint8_t* Resolve(const Scheduler& s,uint64_t handle) {return ResolveIn(s,handle);}

uint64_t Submit(Scheduler& s,Descriptor& d,int32_t references,SchedulerServices& services) {
    const uint32_t flags=Load<uint32_t>(d.b,0x74);
    uint8_t* q=Queue(s,flags&1);
    services.Enter(q+kQSubmit);
    const int32_t slot=Load<int32_t>(q,kQUsed);
    if(slot>=Load<int32_t>(q,kQCapacity)) {services.Leave(q+kQSubmit);return 0;}
    const uint64_t parent=Load<uint64_t>(d.b,0x80),dependency=Load<uint64_t>(d.b,0x78);
    const uint32_t mask=Load<uint32_t>(d.b,0x70);
    if(uint8_t* owner=ResolveIn(s,parent)) {
        services.ResetEvent(Load<void*>(owner,kJEvent));
        Add<int32_t>(owner,kJPending,1);
    }
    uint8_t* job=JobAt(q,uint64_t(slot));
    CopyDescriptor(job,d.b+0x18);
    Store(job,kJFunction,Load<uint64_t>(d.b,0));
    Store(job,kJName,Load<uint64_t>(d.b,8));
    Store(job,kJMask,mask);
    Store(job,kJFlags,Load<uint32_t>(d.b,0x74));
    Store<int32_t>(job,kJStarted,0);Store<int32_t>(job,kJFinished,0);
    Store(job,kJItems,Load<int32_t>(d.b,0x10));
    Store<uint64_t>(job,kJPending,1);
    Store<uint64_t>(job,kJHandle,0);Store<uint64_t>(job,kJDependency,0);Store<uint64_t>(job,kJParent,0);
    ArmEvent(job,services);
    const uint64_t handle=uint64_t(Load<uint32_t>(q,kQGeneration))<<32|(Load<uint32_t>(d.b,0x74)&1)|uint32_t(slot*2);
    Store(job,kJDependency,dependency);
    Store(job,kJHandle,handle);
    Store(job,kJParent,parent);
    Store(job,kJPending,references);
    Add<int32_t>(q,kQUsed,1);
    Schedule(s,job,q,services);
    return handle;
}

uint64_t SubmitJob(Scheduler& s,uint64_t function,uint64_t name,int32_t items,const void* data,uint32_t mask,
                   uint32_t flags,uint64_t dependency,SchedulerServices& services) {
    Descriptor d;
    Store(d.b,0,function);Store(d.b,8,name);Store(d.b,0x10,items);
    std::memcpy(d.b+0x18,data,0x58);
    Store(d.b,0x70,mask);Store(d.b,0x74,flags);Store(d.b,0x78,dependency);Store<uint64_t>(d.b,0x80,0);
    return Submit(s,d,1,services);
}

uint64_t SubmitBarrier(Scheduler& s,uint64_t dependency,uint64_t parent,SchedulerServices& services) {
    // The descriptor's data block (+18..+70) is uninitialized stack in the original; it reaches job+30..+88.
    Descriptor d;
    Store<uint64_t>(d.b,0,0);Store<uint64_t>(d.b,8,0);Store<uint32_t>(d.b,0x10,0);
    Store(d.b,0x70,Load<uint32_t>(s.b,kDefaultMask));
    Store<uint32_t>(d.b,0x74,2);
    Store(d.b,0x78,dependency);Store(d.b,0x80,parent);
    return Submit(s,d,2,services);
}

void InitializeJob(uint8_t* job,uint64_t function,uint64_t name,const void* data,uint32_t items,uint32_t mask,
                   uint32_t flags,SchedulerServices& services) {
    CopyDescriptor(job,static_cast<const uint8_t*>(data));
    Store(job,kJMask,mask);
    Store(job,kJFunction,function);
    Store(job,kJFlags,flags);
    Store(job,kJName,name);
    Store<int32_t>(job,kJStarted,0);Store<int32_t>(job,kJFinished,0);
    Store(job,kJItems,items);
    Store<uint64_t>(job,kJPending,1);
    Store<uint64_t>(job,kJHandle,0);Store<uint64_t>(job,kJDependency,0);Store<uint64_t>(job,kJParent,0);
    ArmEvent(job,services);
}

void Schedule(Scheduler& s,uint8_t* job,uint8_t* q,SchedulerServices& services) {
    if(!job)Stop("2a6db80 schedules a null job (native access violation)");
    uint8_t* lists=Lists(s);
    services.Enter(lists+0x30);
    const uint64_t parent=Load<uint64_t>(job,kJParent),handle=Load<uint64_t>(job,kJHandle),
                   dependency=Load<uint64_t>(job,kJDependency);
    bool parentQueued=true;
    if(const uint8_t* owner=ResolveIn(s,parent))parentQueued=(Load<uint32_t>(owner,kJFlags)>>2)&1;
    bool dependencyDone=true;
    if(const uint8_t* before=ResolveIn(s,dependency))dependencyDone=!Incomplete(before);
    const bool ready=parentQueued&&dependencyDone;
    const bool empty=Load<int32_t>(job,kJItems)==0||(Load<uint32_t>(job,kJFlags)&2);
    if(ready) {
        if(empty) {
            Or<uint32_t>(job,kJFlags,4);
            services.Leave(lists+0x30);
            Complete(s,job,services);
            services.Leave(q+kQSubmit);
        } else {
            services.Leave(lists+0x30);
            const int32_t count=Load<int32_t>(q,kQReadyCount);
            Store(Load<uint8_t*>(q,kQReady),uint64_t(int64_t(count))*8,Load<uint64_t>(job,kJHandle));
            Or<uint32_t>(job,kJFlags,4);
            Store(q,kQReadyCount,Load<int32_t>(q,kQReadyCount)+1);
            services.Leave(q+kQSubmit);
            services.Enter(q+kQSection);
            const int32_t active=Load<int32_t>(q,kQActive),workers=Load<int32_t>(s.b,kWorkers);
            const int32_t items=Load<int32_t>(job,kJItems);
            const uint32_t all=Load<uint32_t>(s.b,kWorkerMask);
            if(workers-active>items&&(Load<uint32_t>(job,kJMask)&all)==all) {
                for(int32_t i=0;i<items;++i) {
                    Store(q,kQActive,Load<int32_t>(q,kQActive)+1);
                    services.Wake(q+kQWork);
                }
            } else {
                Store(q,kQActive,workers);
                services.WakeAll(q+kQWork);
            }
            services.Leave(q+kQSection);
        }
        int32_t& count=*reinterpret_cast<int32_t*>(lists+0x28);
        Release(s,lists,handle,Load<uint64_t*>(lists,0x18),Load<uint64_t*>(lists,0x20),Load<uint32_t>(lists,0x2c),count,services);
        return;
    }
    services.Leave(q+kQSubmit);
    if(!parentQueued) {
        const uint32_t n=Load<uint32_t>(lists,0x28);
        if(n<Load<uint32_t>(lists,0x2c)) {
            Store(Load<uint8_t*>(lists,0x20),uint64_t(n)*8,handle);
            Store(Load<uint8_t*>(lists,0x18),uint64_t(n)*8,parent);
            Store(lists,0x28,n+1);
        }
    } else {
        const uint32_t n=Load<uint32_t>(lists,0x10);
        if(n<Load<uint32_t>(lists,0x14)) {
            Store(Load<uint8_t*>(lists,0),uint64_t(n)*8,handle);
            Store(Load<uint8_t*>(lists,8),uint64_t(n)*8,dependency);
            Store(lists,0x10,n+1);
        }
    }
    services.Leave(lists+0x30);
}

void Complete(Scheduler& s,uint8_t* job,SchedulerServices& services) {
    if(Add<int32_t>(job,kJPending,-1)!=1)return;
    uint8_t* lists=Lists(s);
    for(;;) {
        services.SetEvent(Load<void*>(job,kJEvent));
        const uint64_t parent=Load<uint64_t>(job,kJParent);
        int32_t& count=*reinterpret_cast<int32_t*>(lists+0x10);
        Release(s,lists,Load<uint64_t>(job,kJHandle),Load<uint64_t*>(lists,8),Load<uint64_t*>(lists,0),
                Load<uint32_t>(lists,0x14),count,services);
        job=ResolveIn(s,parent);
        if(!job)return;
        if(Add<int32_t>(job,kJPending,-1)!=1)return;
    }
}

void CompleteHandle(Scheduler& s,uint64_t handle,SchedulerServices& services) {
    if(uint8_t* job=ResolveIn(s,handle))Complete(s,job,services);
}

void AddReference(uint8_t* job,SchedulerServices& services) {
    services.ResetEvent(Load<void*>(job,kJEvent));
    Add<int32_t>(job,kJPending,1);
}

bool IsComplete(const Scheduler& s,uint64_t handle) {
    const uint8_t* job=ResolveIn(s,handle);
    return !job||!Incomplete(job);
}
bool IsPending(const Scheduler& s,uint64_t handle) {return !IsComplete(s,handle);}
bool IsScheduled(const Scheduler& s,uint64_t handle) {
    const uint8_t* job=ResolveIn(s,handle);
    return !job||((Load<uint32_t>(job,kJFlags)>>2)&1);
}

void ResetLists(uint8_t* lists) {Store<int32_t>(lists,0x10,0);Store<int32_t>(lists,0x28,0);}
void AddWaiter(uint8_t* lists,uint64_t waiter,uint64_t dependency) {
    const uint32_t n=Load<uint32_t>(lists,0x10);
    if(n>=Load<uint32_t>(lists,0x14))return;
    Store(Load<uint8_t*>(lists,0),uint64_t(n)*8,waiter);
    Store(Load<uint8_t*>(lists,8),uint64_t(n)*8,dependency);
    Store(lists,0x10,n+1);
}
void AddChild(uint8_t* lists,uint64_t child,uint64_t parent) {
    const uint32_t n=Load<uint32_t>(lists,0x28);
    if(n>=Load<uint32_t>(lists,0x2c))return;
    Store(Load<uint8_t*>(lists,0x20),uint64_t(n)*8,child);
    Store(Load<uint8_t*>(lists,0x18),uint64_t(n)*8,parent);
    Store(lists,0x28,n+1);
}

int64_t FindValue(uint64_t value,const uint64_t* array,uint64_t stride,uint64_t count) {
    // 308e350 compares in groups of four, then linearly; the first match either way.
    const uint8_t* base=reinterpret_cast<const uint8_t*>(array);
    const int64_t s=int32_t(uint32_t(stride));
    for(int64_t i=0;i<int64_t(count);++i)
        if(Load<uint64_t>(base,uint64_t(i*s))==value)return i;
    return -1;
}

void Release(Scheduler& s,uint8_t* lists,uint64_t key,uint64_t* keys,uint64_t* values,uint32_t capacity,
             int32_t& count,SchedulerServices& services) {
    std::vector<uint64_t> released(capacity);  // the original's alloca(capacity*8)
    services.Enter(lists+0x30);
    uint32_t n=0;
    uint64_t index=0;
    int32_t live=Load<int32_t>(&count,0);
    for(int64_t r=FindValue(key,keys,8,uint32_t(live));r!=-1;) {
        index+=uint64_t(r);
        if(n>=capacity)Stop("2a6d8f0 collects more entries than its capacity-sized stack array");
        released[n++]=Load<uint64_t>(values,index*8);
        const int64_t last=live;
        --live;
        Store(values,index*8,Load<uint64_t>(values,uint64_t(last*8-8)));
        Store(keys,index*8,Load<uint64_t>(keys,uint64_t(last*8-8)));
        r=FindValue(key,keys+index,8,uint64_t(uint32_t(live))-index);
    }
    Store(&count,0,live);
    services.Leave(lists+0x30);
    for(uint32_t i=0;i<n;++i) {
        const uint64_t handle=released[i];
        uint8_t* job=ResolveIn(s,handle);
        uint8_t* q=Queue(s,handle&1);
        services.Enter(q+kQSubmit);
        Schedule(s,job,q,services);
    }
}
void ReleaseWaiters(Scheduler& s,uint8_t* lists,uint64_t key,SchedulerServices& services) {
    Release(s,lists,key,Load<uint64_t*>(lists,8),Load<uint64_t*>(lists,0),Load<uint32_t>(lists,0x14),
            *reinterpret_cast<int32_t*>(lists+0x10),services);
}
void ReleaseChildren(Scheduler& s,uint8_t* lists,uint64_t key,SchedulerServices& services) {
    Release(s,lists,key,Load<uint64_t*>(lists,0x18),Load<uint64_t*>(lists,0x20),Load<uint32_t>(lists,0x2c),
            *reinterpret_cast<int32_t*>(lists+0x28),services);
}
uint64_t RemoveAll(uint64_t key,uint64_t* keys,uint64_t* values,uint32_t count,uint64_t* removed) {
    uint32_t n=0;
    uint64_t index=0;
    uint32_t live=count;
    for(int64_t r=FindValue(key,keys,8,count);r!=-1;) {
        index+=uint64_t(r);
        removed[n++]=values[index];
        const int64_t last=int32_t(live);
        --live;
        values[index]=values[last-1];
        keys[index]=keys[last-1];
        r=FindValue(key,keys+index,8,uint64_t(live)-index);
    }
    return uint64_t(live)<<32|n;
}

void Wait(Scheduler& s,uint64_t handle,SchedulerServices& services) {
    uint8_t* job=ResolveIn(s,handle);
    if(!job)return;
    if(services.IsMainThread())WaitHelping(s,job,true,services);
    else WaitBlocking(job,services);
}
void WaitBlocking(uint8_t* job,SchedulerServices& services) {
    while(Incomplete(job))services.WaitEvent(Load<void*>(job,kJEvent));
}
void WaitHandleBlocking(const Scheduler& s,uint64_t handle,SchedulerServices& services) {
    if(uint8_t* job=ResolveIn(s,handle))WaitBlocking(job,services);
}

void WaitHelping(Scheduler& s,uint8_t* job,bool help,SchedulerServices& services) {
    if(!job)Stop("2a6ec40 waits on a null job (native access violation)");
    if(!Incomplete(job))return;
    uint32_t flags=Load<uint32_t>(job,kJFlags);
    const uint32_t mainBit=Load<uint32_t>(s.b,kMainBit);
    while(!(flags&4)) {
        bool ran=false,stop=false;
        if(help&&services.IsMainThread()) {
            const int64_t lowest=Load<uint32_t>(job,kJFlags)&1;
            for(int64_t q=1;q>=lowest&&!stop;--q) {
                uint8_t* queue=Queue(s,uint64_t(q));
                for(int32_t i=0;i<Load<int32_t>(queue,kQReadyCount);++i) {
                    const uint64_t handle=Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(i)*8);
                    uint8_t* other=ResolveIn(s,handle);
                    if(Load<uint32_t>(job,kJFlags)&4) {stop=true;break;}
                    if(!Incomplete(job)) {stop=true;break;}
                    if(!other)Stop("2a6ec40 reads a stale ready handle through null (native access violation)");
                    if(!Incomplete(other))continue;
                    if(!Startable(other,mainBit))continue;
                    if(RunOnMain(s,other,0x80,services))ran=true;
                }
            }
            if(!stop&&!ran)services.Spin();
        } else services.Spin();
        flags=Load<uint32_t>(job,kJFlags);
    }
    if(help&&(flags&2)&&Load<uint32_t>(job,kJPending)>0) {
        do {
            if(!RunChildren(s,job,services))services.WaitEvent(Load<void*>(job,kJEvent));
        } while(Load<uint32_t>(job,kJPending)>0);
    }
    if(Startable(job,mainBit))RunOnMain(s,job,0x40,services);
    while(Incomplete(job))services.WaitEvent(Load<void*>(job,kJEvent));
}

bool RunChildren(Scheduler& s,uint8_t* job,SchedulerServices& services) {
    if(!services.IsMainThread())return false;
    const int64_t lowest=(job&&(Load<uint32_t>(job,kJFlags)&1))?1:0;
    const uint32_t mainBit=Load<uint32_t>(s.b,kMainBit);
    for(int64_t q=1;q>=lowest;--q) {
        uint8_t* queue=Queue(s,uint64_t(q));
        for(int32_t i=0;i<Load<int32_t>(queue,kQReadyCount);++i) {
            uint8_t* other=ResolveReady(s,Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(i)*8),"2a6c950");
            if(!job)Stop("2a6c950 compares children against a null job (native access violation)");
            if(Load<uint64_t>(other,kJParent)!=Load<uint64_t>(job,kJHandle))continue;
            if(!Incomplete(other)||!Startable(other,mainBit))continue;
            if(RunOnMain(s,other,0x80,services))return true;
        }
    }
    return false;
}

bool RunOne(Scheduler& s,SchedulerServices& services) {
    if(!services.IsMainThread())return false;
    const uint32_t mainBit=Load<uint32_t>(s.b,kMainBit);
    for(int64_t q=1;q>=0;--q) {
        uint8_t* queue=Queue(s,uint64_t(q));
        for(int32_t i=0;i<Load<int32_t>(queue,kQReadyCount);++i) {
            uint8_t* other=ResolveReady(s,Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(i)*8),"2a6caf0");
            if(!Incomplete(other)||!Startable(other,mainBit))continue;
            if(RunOnMain(s,other,0x80,services))return true;
        }
    }
    return false;
}

bool RunUntil(Scheduler& s,uint8_t* job,SchedulerServices& services) {
    if(!services.IsMainThread())return false;
    bool ran=false;
    const int64_t lowest=(job&&(Load<uint32_t>(job,kJFlags)&1))?1:0;
    const uint32_t mainBit=Load<uint32_t>(s.b,kMainBit);
    for(int64_t q=1;q>=lowest;--q) {
        uint8_t* queue=Queue(s,uint64_t(q));
        for(int32_t i=0;i<Load<int32_t>(queue,kQReadyCount);++i) {
            uint8_t* other=ResolveIn(s,Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(i)*8));
            if(job) {
                if(Load<uint32_t>(job,kJFlags)&4)return true;
                if(!Incomplete(job))return true;
            }
            if(!other)Stop("2a6cc60 reads a stale ready handle through null (native access violation)");
            if(!Incomplete(other)||!Startable(other,mainBit))continue;
            scratch::Scope scope;
            services.BeginScratch(scope);
            void* stack=services.AllocateScratch(0x100000,0x80);
            if(stack) {
                services.RunJob(Load<uint64_t>(other,kJFunction),other,stack,0x100000,Load<uint32_t>(s.b,kMainIndex));
                if(!job) {services.EndScratch(scope);return true;}
                ran=true;
            }
            services.EndScratch(scope);
        }
    }
    return ran;
}

bool RunGated(Scheduler& s,void* stack,uint64_t bytes,SchedulerServices& services) {
    if(!s.b[kGateActive]||bytes<0x100000)return false;
    const bool fresh1=Load<int32_t>(s.b,kGateCursor+4)<Load<int32_t>(Queue(s,1),kQReadyCount);
    const bool fresh0=Load<int32_t>(s.b,kGateCursor)<Load<int32_t>(Queue(s,0),kQReadyCount);
    if(!fresh1&&!fresh0)return false;
    if(!services.TryEnter(s.b+kGateSection))return false;
    if(!s.b[kGateActive]) {services.Leave(s.b+kGateSection);return false;}
    const uint32_t gated=Load<uint32_t>(s.b,kGatedBit);
    for(int64_t q=1;q>=0;--q) {
        uint8_t* queue=Queue(s,uint64_t(q));
        const uint64_t cursorAt=kGateCursor+uint64_t(q)*4;
        const int32_t cursor=Load<int32_t>(s.b,cursorAt);
        if(cursor>=Load<int32_t>(queue,kQReadyCount))continue;
        uint8_t* job=ResolveReady(s,Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(int64_t(cursor))*8),"2a6c780");
        if(Incomplete(job)&&Startable(job,gated)) {
            services.RunJob(Load<uint64_t>(job,kJFunction),job,stack,uint32_t(bytes),Load<uint32_t>(s.b,kGatedIndex));
            const int32_t advance=Incomplete(job)?0:1;
            Store(s.b,cursorAt,Load<int32_t>(s.b,cursorAt)+advance);
            services.Leave(s.b+kGateSection);
            return true;
        }
        Store(s.b,cursorAt,cursor+1);
    }
    services.Leave(s.b+kGateSection);
    return false;
}

void WaitGated(Scheduler& s,uint64_t handle,void* const& stack,const uint32_t& bytes,SchedulerServices& services) {
    uint8_t* job=ResolveIn(s,handle);
    if(!job)return;
    void* const buffer=stack;
    const uint32_t size=bytes;
    while(Incomplete(job))RunGated(s,buffer,size,services);
}

void OpenGate(Scheduler& s,SchedulerServices& services) {
    if(s.b[kGateActive])return;
    Store(s.b,kGateCursor,Load<int32_t>(Queue(s,0),kQReadyCount));
    Store(s.b,kGateCursor+4,Load<int32_t>(Queue(s,1),kQReadyCount));
    s.b[kGateActive]=1;
    if(s.b[kGateHeld])services.Leave(s.b+kGateSection);
}
void CloseGate(Scheduler& s,SchedulerServices& services) {
    if(!s.b[kGateActive])return;
    services.Enter(s.b+kGateSection);
    s.b[kGateActive]=0;
    s.b[kGateHeld]=1;
}

void WaitIdle(Scheduler& s,SchedulerServices& services) {
    for(uint32_t k=0;k<2;++k) {
        uint8_t* q=Queue(s,k);
        services.Enter(q+kQSection);
        for(;;) {
            Store(q,kQActive,Load<int32_t>(s.b,kWorkers));
            services.WakeAll(q+kQWork);
            bool busy=false;
            const int32_t workers=Load<int32_t>(q,kQWorkers);
            for(int32_t w=0;w<workers;++w)
                if(Load<int32_t>(q,uint64_t(w)*0x50+0x48)<Load<int32_t>(q,kQReadyCount)) {busy=true;break;}
            if(!busy)break;
            services.Sleep(q+kQProgress,q+kQSection);
            services.Leave(q+kQSection);
            for(uint32_t i=0;i<Load<uint32_t>(s.b,kWorkers);++i)services.Spin();
            services.Enter(q+kQSection);
        }
        services.Leave(q+kQSection);
    }
}

void EndFrame(Scheduler& s,SchedulerServices& services) {
    WaitIdle(s,services);
    CloseGate(s,services);
    for(uint32_t k=0;k<2;++k) {
        uint8_t* q=Queue(s,k);
        services.Enter(q+kQSubmit);
        services.Enter(q+kQSection);
        const int64_t count=Load<int32_t>(q,kQReadyCount);
        Store(q,kQGeneration,Load<uint32_t>(q,kQGeneration)+1);
        Store<int32_t>(q,kQUsed,0);
        Store<int32_t>(q,kQReadyCount,0);
        const uint64_t bytes=uint64_t(count*8+0x7f)&~uint64_t(0x7f);
        std::memset(Load<uint8_t*>(q,kQReady),0,(bytes+15)/16*16);
        for(int32_t w=0;w<Load<int32_t>(q,kQWorkers);++w)Store<int32_t>(q,uint64_t(w)*0x50+0x48,0);
        services.Leave(q+kQSection);
        services.Leave(q+kQSubmit);
    }
    Store<int32_t>(Lists(s),0x10,0);
    Store<int32_t>(Lists(s),0x28,0);
    services.EndFrameHook();
}

uint64_t Snapshot(const Scheduler& s) {
    return uint64_t(uint32_t(Load<int32_t>(Queue(s,0),kQReadyCount)))|
           uint64_t(uint32_t(Load<int32_t>(Queue(s,1),kQReadyCount)))<<32;
}

void WaitSince(Scheduler& s,uint64_t snapshot,SchedulerServices& services) {
    for(int64_t q=1;q>=0;--q) {
        uint8_t* queue=Queue(s,uint64_t(q));
        for(int32_t i=int32_t(snapshot>>(q*32));i<Load<int32_t>(queue,kQReadyCount);++i) {
            uint8_t* job=ResolveIn(s,Load<uint64_t>(Load<uint8_t*>(queue,kQReady),uint64_t(int64_t(i))*8));
            if(!job)Stop("2a6e940 waits on a stale ready handle through null (native access violation)");
            WaitHelping(s,job,true,services);
        }
    }
}

void Shutdown(Scheduler& s,SchedulerServices& services) {
    WaitIdle(s,services);
    s.b[kGateActive]=0;
    s.b[kGateHeld]=0;
    services.DeleteSection(s.b+kGateSection);
    std::memset(s.b+kGateSection,0,0x28);
    for(uint32_t k=0;k<2;++k) {
        uint8_t* q=Queue(s,k);
        q[kQShutdown]=1;
        services.DeleteSection(q+kQSubmit);
        std::memset(q+kQSubmit,0,0x28);
        services.WakeAll(q+kQWork);
        for(int32_t w=0;w<Load<int32_t>(q,kQWorkers);++w)services.WaitThread(Load<uint64_t>(q,uint64_t(w)*0x50));
    }
}

bool AnyActive(const Scheduler& s) {
    return Load<int32_t>(Queue(s,0),kQActive)!=0||Load<int32_t>(Queue(s,1),kQActive)!=0;
}
int32_t Remaining(const Scheduler& s,bool queue1) {
    const uint8_t* q=Queue(s,queue1?1:0);
    return Load<int32_t>(q,kQCapacity)-Load<int32_t>(q,kQUsed);
}
bool IsGatedWorker(const Scheduler& s,uint32_t worker) {return worker==Load<uint32_t>(s.b,kGatedIndex);}

scratch::Header* CurrentWorkerScratch(Scheduler& s,SchedulerServices& services) {
    return reinterpret_cast<scratch::Header*>(WorkerScratchAddress(s,services));
}
int32_t CurrentWorkerIndex(SchedulerServices& services) {return Load<int32_t>(Tls(services),0x24);}
int32_t CurrentGlobalWorker(const Scheduler& s,SchedulerServices& services) {
    const uint8_t* tls=Tls(services);
    const int32_t q=Load<int32_t>(tls,0x20);
    if(q<0)return -1;
    const int32_t w=Load<int32_t>(tls,0x24);
    if(w<0)return -1;
    return q*Load<int32_t>(s.b,kWorkers)+w;
}
uint32_t WorkerScratchFront(Scheduler& s,SchedulerServices& services) {
    const uint8_t* header=WorkerScratchAddress(s,services);
    return header?Load<uint32_t>(header,0xc):0;
}
uint32_t* WorkerScratchFront(Scheduler& s,uint32_t* out,SchedulerServices& services) {
    *out=WorkerScratchFront(s,services);
    return out;
}
namespace {
void SetFront(uint8_t* header,uint64_t front,const uint64_t& pageSize) {
    if(!header||(Load<uint8_t>(header,0x18)&1))return;
    if(Load<uint8_t>(header,0x18)&2) {const uint64_t page=pageSize;front=(front-1+page)&~(page-1);}
    Store(header,0xc,uint32_t(front));
}
}  // namespace
void SetWorkerScratchFront(Scheduler& s,uint64_t front,const uint64_t& pageSize,SchedulerServices& services) {
    SetFront(WorkerScratchAddress(s,services),front,pageSize);
}
void SetWorkerScratchFront(Scheduler& s,const uint32_t* front,const uint64_t& pageSize,SchedulerServices& services) {
    uint8_t* header=WorkerScratchAddress(s,services);
    if(!header||(Load<uint8_t>(header,0x18)&1))return;
    SetFront(header,*front,pageSize);
}
void* AllocateWorkerScratch(Scheduler& s,uint32_t bytes,int64_t alignment,const uint64_t& pageSize,scratch::Env& env,
                            SchedulerServices& services) {
    const uint64_t align=alignment>1?uint64_t(alignment):1;
    uint8_t* header=WorkerScratchAddress(s,services);
    if(!header)return nullptr;
    return scratch::Allocate(*reinterpret_cast<scratch::Header*>(header),bytes,align,pageSize,env);
}

// bec7150.
void FlushQueue(Scheduler& s,JobQueue& queue,uint64_t imageBase,SchedulerServices& services) {
    const int32_t count=Load<int32_t>(queue.b,0x8008);
    if(!count)return;
    // 2a6c250 leaves the data block uninitialized; 2bfe080 sets +18 (releases) and +20 (count).
    Descriptor d;
    InitializeDescriptor(d,s);
    Store<uint64_t>(d.b,0,imageBase+0x2bfc880);
    Store(d.b,0x10,count);
    Store(d.b,0x18,queue.b+0x4008);
    Store(d.b,0x70,Load<uint32_t>(s.b,kDefaultNoGated));
    Store<uint64_t>(d.b,8,imageBase+0x5d51030);
    Store(d.b,0x20,count);
    Store<uint32_t>(d.b,0x74,1);
    Store(queue.b,0x8010,Submit(s,d,1,services));
}

void FlushJob(uint8_t* job,const uint8_t& singleThreaded,Scheduler& s,JobQueueServices& items,SchedulerServices& services) {
    const int32_t count=Load<int32_t>(job,kJItems);
    const int32_t batch=singleThreaded?count:1;
    int32_t done=0;
    int32_t i=Add<int32_t>(job,kJStarted,batch);
    while(i<count) {
        const int64_t first=i;
        const int64_t end=int64_t(i)+(batch<count-i?batch:count-i);
        if(first<end) {
            done+=int32_t(end-first);
            void* const* releases=Load<void* const*>(job,kJData);
            for(int64_t k=first;k<end;++k)items.ReleaseItem(releases[first+k]);  // native indexes first+k
        }
        i=Add<int32_t>(job,kJStarted,batch);
    }
    if(done<=0)return;
    const int32_t before=Add<int32_t>(job,kJFinished,done);
    const int32_t total=Load<int32_t>(job,kJItems);
    if(before<total&&before+done>=total)Complete(s,job,services);
}

uint64_t QueueJob(Scheduler& s,JobQueue& queue,uint64_t function,const void* data,const uint8_t& serial,uint64_t imageBase,
                  SchedulerServices& services) {
    Descriptor d;
    InitializeDescriptor(d,s);
    std::memcpy(d.b+0x18,data,0x58);
    Store(d.b,0x70,Load<uint32_t>(s.b,kDefaultNoGated));
    Store(d.b,0,function);
    Store<int32_t>(d.b,0x10,1);
    Store<uint32_t>(d.b,0x74,1);
    Store<uint64_t>(d.b,8,imageBase+0x5d50f00);
    if(serial) {
        const int32_t n=Load<int32_t>(queue.b,0x4000);
        if(n>0)Store(d.b,0x78,Load<uint64_t>(queue.b,uint64_t(int64_t(n))*8-8));
    }
    const uint64_t handle=Submit(s,d,1,services);
    const int32_t n=Load<int32_t>(queue.b,0x4000);
    if(n<0x800) {Store(queue.b,uint64_t(int64_t(n))*8,handle);Store(queue.b,0x4000,n+1);}
    return handle;
}

void** AddRelease(JobQueue& queue,void* const* item) {
    uint8_t* releases=queue.b+0x4008;
    const int32_t n=Load<int32_t>(releases,0x4000);
    if(n>=0x800)return nullptr;
    void** slot=reinterpret_cast<void**>(releases+uint64_t(int64_t(n))*8);
    Store(releases,uint64_t(int64_t(n))*8,*item);
    Store(releases,0x4000,n+1);
    return slot;
}

void WaitFlush(Scheduler& s,JobQueue& queue,SchedulerServices& services) {
    const uint64_t handle=Load<uint64_t>(queue.b,0x8010);
    if(!handle)return;
    Wait(s,handle,services);
    Store<uint16_t>(queue.b,0x8018,uint16_t(Load<uint16_t>(queue.b,0x8018)+1));
    Store<uint64_t>(queue.b,0x8010,0);
    Store<int32_t>(queue.b,0x8008,0);
}

void WaitQueued(Scheduler& s,JobQueue& queue,SchedulerServices& services) {
    const int64_t n=Load<int32_t>(queue.b,0x4000);
    for(int64_t i=0;i<n;++i)Wait(s,Load<uint64_t>(queue.b,uint64_t(i)*8),services);
    Store<int32_t>(queue.b,0x4000,0);
}

float WaitForRender(Scheduler& s,RenderWaitState& r,bool all,RenderWaitServices& render,SchedulerServices& services) {
    if(!r.renderEnable)return 0.0f;
    if(r.state==0)return 0.0f;
    if(r.state==1)return 0.0f;
    r.waiting=1;
    r.mainOnly=all?0:1;
    const int64_t start=render.Counter();
    services.Enter(r.section);
    bool ran=true;
    while(r.state!=1) {
        if(ran) {
            services.Leave(r.section);
            ran=RunOne(s,services);
            services.Enter(r.section);
        } else if(!services.SleepFor(r.condition,r.section,100)&&render.PumpQuit()&&r.application) {
            r.application[0x8ac]=1;
            std::memset(r.application+0x8a8,0,4);
        }
    }
    services.Leave(r.section);
    const double elapsed=double(render.Counter()-start)/render.Frequency();
    r.waiting=0;
    r.waitTime=0.0f;
    r.mainOnly=0;
    return float(elapsed);
}
}  // namespace msm2::jobs
