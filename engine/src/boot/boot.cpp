// The host functions the statements of GTA's translated boot steps call (host.h, lifted.cpp): heap blocks, handles,
// files, the CRT string functions and the Win32 calls of the code they reach.
#include "host.h"
#include "boot.h"
#include "window_resources.h"
#include "tse/platform_window.h"
#include "tse/native_xinput.h"
#include <stdexcept>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "../core/lifted/crt.h"
#include "../core/lifted/teb.h"
#include "tse/cache.h"
#include "tse/gta_image.h"
#include "tse/simd.h"

namespace tse::boot::host {

#include "../core/lifted/runtime.h"

uint64_t G(uint64_t rva) { return gtaAddr(rva); }

// Explicit platform boundary; lift.py leaves the import call's return address below rsp.
[[noreturn]] void hostUnportedImport(const char* name, uint64_t rsp) {
    char where[64];
    std::snprintf(where, sizeof where, " (return RVA %#llx)",
                  static_cast<unsigned long long>(rd<uint64_t>(rsp - 8) - G(0)));
    fatal(std::string("boot: unported import ") + name + where);
}


timer::TimerHost* gTimer = nullptr;
uint64_t gFrequency = 0;
std::set<uint64_t> gBlocks;
uint64_t gNextHandle = 0x1000;

// GTA's IAT5121f9c/5121fa4 import installed XINPUT1_4 ordinal2/3.
// Retain the binding across provider calls without holding its registry lock.
std::mutex gXInputMutex;
struct XInputBinding { NativeXInputServices* services; };
std::shared_ptr<XInputBinding> gXInputBinding;
std::shared_ptr<XInputBinding> xInputBinding() {
    std::lock_guard lock(gXInputMutex);
    if(!gXInputBinding)throw std::logic_error("boot: actual XInput device service is not bound");
    return gXInputBinding;
}
uint32_t hostXInputGetState(uint64_t user,uint64_t output) {
    const auto binding=xInputBinding();
    return nativeXInputGetState(*binding->services,uint32_t(user),reinterpret_cast<void*>(output));
}
uint32_t hostXInputSetState(uint64_t user,uint64_t input) {
    const auto binding=xInputBinding();
    return nativeXInputSetState(*binding->services,uint32_t(user),reinterpret_cast<const void*>(input));
}

std::mutex gThreadContextMutex;
struct ThreadContextBinding { ThreadContextServices* services; };
std::shared_ptr<ThreadContextBinding> gThreadContextBinding;
uint64_t hostGetCurrentThread() {
    // Installed KernelBase GetCurrentThread83e40: mov RAX,-2;ret.
    return uint64_t(-2);
}
uint32_t hostGetThreadContext(uint64_t handle,uint64_t context) {
    std::shared_ptr<ThreadContextBinding> binding;
    {
        std::lock_guard lock(gThreadContextMutex);
        if(!gThreadContextBinding)
            throw std::logic_error("boot: actual NT thread-context services are not bound");
        binding=gThreadContextBinding;
    }
    // Installed KernelBase GetThreadContext311c0: exact zero status succeeds;
    // every nonzero status maps LastError, including positive/warning values.
    const auto status=binding->services->getContext(handle,context);
    if(status)hostSetLastError(binding->services->statusToError(status));
    return status==0;
}

std::mutex gProcessDebugMutex;
struct ProcessDebugBinding { ProcessDebugServices* services; };
std::shared_ptr<ProcessDebugBinding> gProcessDebugBinding;
uint32_t hostNtQueryInformationProcess(uint64_t handle,uint64_t informationClass,
                                      uint64_t output,uint64_t size,uint64_t returnLength) {
    std::shared_ptr<ProcessDebugBinding> binding;
    {
        std::lock_guard lock(gProcessDebugMutex);
        if(!gProcessDebugBinding)
            throw std::logic_error("boot: actual process debug-information services are not bound");
        binding=gProcessDebugBinding;
    }
    return queryProcessDebug(handle,uint32_t(informationClass),output,uint32_t(size),returnLength,*binding->services);
}

uint64_t hostCounter() { return gTimer->counter(); }
uint64_t hostFrequency() { return gFrequency; }
// cpuid: the recording machine's answers (AMD Ryzen 9 9950X3D; Wine passes the instruction through), captured on its
// logical processor 8 (APIC id 0x10, which leaves 1, 0x8000001e and 0x80000026 report) for the leaves GTA reads. A
// leaf with subleaves only for the subleaf GTA passes: 0x119d00 walks every extended leaf with the ECX the previous
// cpuid left ("cAMD")
constexpr uint32_t kAnySubleaf = ~0u;
struct CpuidLeaf {
    uint32_t leaf, subleaf, a, b, c, d;
};
constexpr CpuidLeaf kCpuid[] = {
    {0, kAnySubleaf, 0x10, 0x68747541, 0x444d4163, 0x69746e65},
    {1, kAnySubleaf, 0xb40f40, 0x10200800, 0x7ed8320b, 0x178bfbff},
    {7, 0, 0x1, 0xf1bf97ab, 0x19405fde, 0x10000110},
    {0x80000000, kAnySubleaf, 0x80000028, 0x68747541, 0x444d4163, 0x69746e65},
    {0x80000001, kAnySubleaf, 0xb40f40, 0, 0x75c237ff, 0x2fd3fbff},
    {0x80000002, kAnySubleaf, 0x20444d41, 0x657a7952, 0x2039206e, 0x30353939},
    {0x80000003, kAnySubleaf, 0x20443358, 0x432d3631, 0x2065726f, 0x636f7250},
    {0x80000004, kAnySubleaf, 0x6f737365, 0x20202072, 0x20202020, 0x202020},
    {0x80000005, kAnySubleaf, 0xff60ff40, 0xff60ff40, 0x300c0140, 0x20080140},
    {0x80000006, kAnySubleaf, 0x40802040, 0x60804040, 0x4008140, 0x2009140},
    {0x80000007, kAnySubleaf, 0, 0x3b, 0, 0x6799},
    {0x80000008, kAnySubleaf, 0x3030, 0x791ef257, 0x501f, 0x10000},
    {0x80000009, kAnySubleaf, 0, 0, 0, 0},
    {0x8000000a, kAnySubleaf, 0x1, 0x8000, 0, 0xfebfbdff},
    {0x8000000b, kAnySubleaf, 0, 0, 0, 0},
    {0x8000000c, kAnySubleaf, 0, 0, 0, 0},
    {0x8000000d, kAnySubleaf, 0, 0, 0, 0},
    {0x8000000e, kAnySubleaf, 0, 0, 0, 0},
    {0x8000000f, kAnySubleaf, 0, 0, 0, 0},
    {0x80000010, kAnySubleaf, 0, 0, 0, 0},
    {0x80000011, kAnySubleaf, 0, 0, 0, 0},
    {0x80000012, kAnySubleaf, 0, 0, 0, 0},
    {0x80000013, kAnySubleaf, 0, 0, 0, 0},
    {0x80000014, kAnySubleaf, 0, 0, 0, 0},
    {0x80000015, kAnySubleaf, 0, 0, 0, 0},
    {0x80000016, kAnySubleaf, 0, 0, 0, 0},
    {0x80000017, kAnySubleaf, 0, 0, 0, 0},
    {0x80000018, kAnySubleaf, 0, 0, 0, 0},
    {0x80000019, kAnySubleaf, 0xf060f040, 0x40200000, 0, 0},
    {0x8000001a, kAnySubleaf, 0xa, 0, 0, 0},
    {0x8000001b, kAnySubleaf, 0x81bff, 0, 0, 0},
    {0x8000001c, kAnySubleaf, 0, 0, 0, 0},
    {0x8000001d, 0x444d4163, 0, 0, 0, 0},
    {0x8000001e, kAnySubleaf, 0x10, 0x108, 0, 0},
    {0x8000001f, kAnySubleaf, 0x1, 0xb3, 0, 0},
    {0x80000020, 0x444d4163, 0, 0, 0, 0},
    {0x80000021, kAnySubleaf, 0x593fffcf, 0x80382, 0, 0},
    {0x80000022, kAnySubleaf, 0x7, 0x84106, 0x3, 0},
    {0x80000023, kAnySubleaf, 0, 0, 0, 0},
    {0x80000024, kAnySubleaf, 0, 0, 0, 0},
    {0x80000025, kAnySubleaf, 0, 0, 0, 0},
    {0x80000026, 0x444d4163, 0, 0, 0x63, 0x10},
    {0x80000027, kAnySubleaf, 0x3, 0, 0, 0},
    {0x80000028, kAnySubleaf, 0, 0, 0, 0},
};
void cpuid(uint64_t* g) {
    const uint32_t leaf = static_cast<uint32_t>(g[0]), sub = static_cast<uint32_t>(g[1]);
    for (const CpuidLeaf& l : kCpuid)
        if (l.leaf == leaf && (l.subleaf == kAnySubleaf || l.subleaf == sub)) {
            g[0] = l.a, g[3] = l.b, g[1] = l.c, g[2] = l.d;
            return;
        }
    fatal("boot: cpuid leaf " + std::to_string(leaf) + " subleaf " + std::to_string(sub));
}
// Original protection RDTSC reads the physical counter, independently of game QPC.
uint64_t rdtsc() {
    const auto counter=simd::hardwareTimestampCounter();
    if(!counter)throw std::logic_error("boot: physical RDTSC is unavailable");
    return *counter;
}

// 0x149060, whose first 28 bytes the dump lost to two jump stubs, rebuilt from its tail and from 0x155390: the
// config's pool sizes are an atMap<u32 hash, u32 size> at +8 (buckets, u16 slot count at +0x10, bucket hash % slots).
// Absent or -1 gives the default; otherwise the size, raised to the default while [0x2e96fa8] is set.
uint32_t hostPoolSize(uint64_t config, uint32_t hash, int32_t fallback) {
    uint16_t slots = rd<uint16_t>(config + 0x10);
    if (slots == 0) return static_cast<uint32_t>(fallback);
    for (uint64_t e = rd<uint64_t>(rd<uint64_t>(config + 8) + 8ull * (hash % slots)); e; e = rd<uint64_t>(e + 8)) {
        if (rd<uint32_t>(e) != hash) continue;
        int32_t size = rd<int32_t>(e + 4);
        if (size == -1) return static_cast<uint32_t>(fallback);
        return static_cast<uint32_t>(rd<uint8_t>(G(0x2e96fa8)) && fallback > size ? fallback : size);
    }
    return static_cast<uint32_t>(fallback);
}

uint64_t hostAlloc(uint64_t size, uint64_t align) {
    if (align < 16) align = 16;
    void* p = std::aligned_alloc(align, (size + align - 1) & ~(align - 1));
    if (!p) fatal("boot: out of memory");
    std::memset(p, 0, size);
    gBlocks.insert(reinterpret_cast<uint64_t>(p));
    return reinterpret_cast<uint64_t>(p);
}
void hostFree(uint64_t p) {
    if (!p) return;
    if (!gBlocks.erase(p)) fatal("boot: free of a block it did not allocate");
    std::free(reinterpret_cast<void*>(p));
}
// Wine local-blocks probe: LMEM_FIXED/LMEM_ZEROINIT preserve last-error; size0 still owns a block.
uint64_t hostLocalAlloc(uint64_t flags, uint64_t size) {
    if (static_cast<uint32_t>(flags) != 0 && static_cast<uint32_t>(flags) != 0x40)
        fatal("boot: unmeasured LocalAlloc flags");
    return hostAlloc(size ? size : 1, 16);
}
uint64_t hostLocalFree(uint64_t block) {
    hostFree(block);
    return 0;
}
uint64_t hostHandle() { return gNextHandle += 4; }

// VirtualAlloc(address, size, type, protect): a new reservation is zeroed memory at 64 KB alignment, which the host
// commits only when it is touched (calloc of a large block); committing inside a reservation returns the address.
// VirtualFree: MEM_DECOMMIT zeroes the range (recommitted pages read zero), MEM_RELEASE frees the reservation.
struct Reservation {
    void* raw;
    uint64_t size;
};
std::map<uint64_t, Reservation> gReservations;
constexpr uint64_t kAllocationGranularity = 0x10000, kMemDecommit = 0x4000, kMemRelease = 0x8000;

const std::pair<const uint64_t, Reservation>* reservationOf(uint64_t address, uint64_t size) {
    auto it = gReservations.upper_bound(address);
    if (it == gReservations.begin()) return nullptr;
    --it;
    return address + size <= it->first + it->second.size ? &*it : nullptr;
}
uint64_t hostVirtualAlloc(uint64_t address, uint64_t size) {
    if (address) {
        if (!reservationOf(address, size)) fatal("boot: VirtualAlloc outside a reservation");
        return address;
    }
    void* raw = std::calloc(1, size + kAllocationGranularity);
    if (!raw) fatal("boot: VirtualAlloc out of memory");
    const uint64_t at = (reinterpret_cast<uint64_t>(raw) + kAllocationGranularity - 1) & ~(kAllocationGranularity - 1);
    gReservations[at] = {raw, size};
    return at;
}
uint64_t hostVirtualFree(uint64_t address, uint64_t size, uint64_t type) {
    if (type == kMemRelease) {
        const auto it = gReservations.find(address);
        if (it == gReservations.end() || size) fatal("boot: VirtualFree release of no reservation");
        std::free(it->second.raw);
        gReservations.erase(it);
    } else if (type == kMemDecommit) {
        if (!reservationOf(address, size)) fatal("boot: VirtualFree decommit outside a reservation");
        std::memset(reinterpret_cast<void*>(address), 0, size);
    } else {
        fatal("boot: VirtualFree type");
    }
    return 1;
}

// GTA's random seeds (BCryptGenRandom) and wall clock (_time64) are fixed, so runs repeat
uint64_t gRandomState = 0x9e3779b97f4a7c15ull;
constexpr int64_t kWallClock = 1790000000;  // 2026-09-21
uint64_t hostGenRandom(uint64_t buffer, uint64_t count) {
    for (uint64_t k = 0; k < static_cast<uint32_t>(count); ++k) {
        uint64_t z = (gRandomState += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        wr<uint8_t>(buffer + k, static_cast<uint8_t>(z ^ (z >> 31)));
    }
    return 0;
}
// gethostname(name, length): the machine's name, fixed like the seeds
uint64_t hostGethostname(uint64_t name, uint64_t length) {
    static const char kName[] = "tse";
    if (static_cast<int32_t>(length) < static_cast<int32_t>(sizeof kName)) fatal("boot: gethostname buffer");
    for (size_t k = 0; k < sizeof kName; ++k) wr<uint8_t>(name + k, static_cast<uint8_t>(kName[k]));
    return 0;
}
uint64_t hostTime64(uint64_t out) {
    if (out) wr<int64_t>(out, kWallClock);
    return static_cast<uint64_t>(kWallClock);
}

// GTA's threads (host.h). [0] is the process's first thread, [1] GTA's main thread (WinMain's CreateThread). A thread
// waits on an object handle until it is signaled or the clock reaches wakeAt, on a critical section, or (Sleep) for the
// clock to reach wakeAt.
constexpr uint64_t kNever = ~0ull;
// Peek marks all queued messages old even with PM_NOREMOVE. Keep this private
// implementation out of boot.h/the large generated CPU translation's dependencies.
class MessageQueue {
public:
    void post(const WindowMessage& message){messages_.push_back(message);new_=true;}
    bool hasNew()const{return new_;}
    const WindowMessage* front()const{return messages_.empty()?nullptr:&messages_.front();}
    bool peek(void* output,uint32_t remove){
        new_=false;if(messages_.empty())return false;
        std::memcpy(output,&messages_.front(),sizeof(WindowMessage));
        if(remove)messages_.pop_front();return true;
    }
private:
    std::deque<WindowMessage> messages_;bool new_=false;
};
struct Thread {
    size_t index;
    uint32_t id;
    uint64_t routine, parameter, handle;
    std::unique_ptr<uint8_t[]> stack;
    uint64_t stackSize;
    std::unique_ptr<uint8_t[]> tls;
    bool suspended, started;
    uint64_t waitObject = 0, waitSection = 0;
    uint64_t wakeAt = 0;
    bool waitMessages=false;
    MessageQueue messages;
};
// the boot's clock in milliseconds, for Sleep and timed waits: it moves on to the earliest wake when no thread is
// ready. QueryPerformanceCounter and timeGetTime do not see it (they stay on the loop's frame 0 until the boot ends).
uint64_t gNow = 0;
constexpr size_t kMainThread = 1;
std::vector<std::unique_ptr<Thread>> gThreads;
Thread* gCurrent = nullptr;
// never destroyed: the threads waiting for their turn never leave the wait, and glibc's pthread_cond_destroy waits
// for every waiter
std::mutex& gTurnMutex = *new std::mutex;
std::condition_variable& gTurn = *new std::condition_variable;

std::mutex gMessageMutex;
std::shared_ptr<MessageSource> gMessageSource;
std::shared_ptr<MessageSource> messageSource() {
    std::lock_guard lock(gMessageMutex);
    if(!gMessageSource)throw std::logic_error("boot: actual posted-window-message source is not bound");
    return gMessageSource;
}
void pollMessages(const std::shared_ptr<MessageSource>& source,uint32_t timeout) {
    for(const auto& posted:(*source)(timeout)) {
        const auto owner=std::find_if(gThreads.begin(),gThreads.end(),[&](const auto& t){return t->id==posted.thread;});
        if(owner==gThreads.end())throw std::invalid_argument("boot: posted message has no guest owner thread");
        (*owner)->messages.post(posted.message);
    }
}
bool messageWaiter() {
    return std::any_of(gThreads.begin(),gThreads.end(),[](const auto& t){return t->waitMessages;});
}

struct WaitObject {
    enum Kind { kSemaphore, kMutex, kThread, kEvent } kind;
    int32_t count, maximum;  // semaphore; an event's count is 1 when it is set
    Thread* owner;           // mutex
    uint32_t recursion;
    bool manualReset;        // event
};
std::map<uint64_t, WaitObject> gObjects;
// critical sections a leaving owner handed on, one wakeup per waiter it lets in
std::map<uint64_t, uint32_t> gSectionWakeups;
void pollGpuEvents();
bool waitGpuEvent(uint64_t timeoutNs);

WaitObject& objectOf(uint64_t h) {
    const auto it = gObjects.find(h);
    if (it == gObjects.end()) fatal("boot: not a wait object handle");
    return it->second;
}
// GTA's threads do not end in the boot (their routines loop), so a thread handle is never signaled
bool signaled(const WaitObject& o, const Thread& t) {
    switch (o.kind) {
    case WaitObject::kSemaphore: return o.count > 0;
    case WaitObject::kMutex: return !o.owner || o.owner == &t;
    case WaitObject::kThread: return false;
    case WaitObject::kEvent: return o.count > 0;
    }
    return false;
}
bool ready(const Thread& t) {
    if (!t.started || t.suspended) return false;
    if(t.waitMessages)return t.messages.hasNew();
    if (t.waitSection) return gSectionWakeups[t.waitSection] > 0;
    if (t.waitObject && signaled(objectOf(t.waitObject), t)) return true;
    return gNow >= t.wakeAt;
}
// the next ready thread after `me` in creation order, `me` last; when none is ready the clock moves on to the earliest
// wake. Null when every thread waits without a timeout.
Thread* nextReady(const Thread& me) {
    for (;;) {
        pollGpuEvents();
        const bool waitingMessages=messageWaiter();
        if(waitingMessages)pollMessages(messageSource(),0);
        for (size_t k = 1; k <= gThreads.size(); ++k) {
            Thread& t = *gThreads[(me.index + k) % gThreads.size()];
            if (ready(t)) return &t;
        }
        uint64_t wake = kNever;
        for (const auto& t : gThreads)
            if (t->started && !t->suspended && !t->waitSection&&!t->waitMessages) wake = std::min(wake, t->wakeAt);
        // When no guest can run, wait for actual pending GPU completion before
        // advancing a timed wait. Notifications are published on this guest turn.
        const uint64_t gpuWaitMs= wake==kNever ? 50 : std::min<uint64_t>(wake-gNow,50);
        if(waitGpuEvent(gpuWaitMs*1000000))continue;
        if(waitingMessages&&wake==kNever){pollMessages(messageSource(),50);continue;}
        if (wake == kNever) return nullptr;
        gNow = wake;
    }
}
void handOff(Thread& me, Thread& next) {
    std::unique_lock lock(gTurnMutex);
    gCurrent = &next;
    gTurn.notify_all();
    gTurn.wait(lock, [&] { return gCurrent == &me; });
    useTls(reinterpret_cast<uint64_t>(me.tls.get()));
}
// false when every thread waits without a timeout
bool switchFrom(Thread& me) {
    Thread* next = nextReady(me);
    if (!next) return false;
    if (next != &me) handOff(me, *next);
    return true;
}
// rsp of a thread's first frame: its return address slot, 0x8000 below the top like the process's stack
uint64_t stackTop(const Thread& t) { return reinterpret_cast<uint64_t>(t.stack.get()) + t.stackSize - 0x8000 + 8; }
void threadBody(Thread* t) {
    {
        std::unique_lock lock(gTurnMutex);
        gTurn.wait(lock, [&] { return gCurrent == t; });
    }
    runThread({t->routine, t->parameter, stackTop(*t), t->tls.get()});
    fatal("boot: a GTA thread's routine returned (its teardown 0x13871e is not translated)");
}
void start(Thread& t) {
    t.started = true;
    std::thread(threadBody, &t).detach();
    handOff(*gCurrent, t);
}
Thread& addThread(uint64_t routine, uint64_t parameter, uint64_t stackSize) {
    constexpr uint64_t kTlsSize = sizeof gTlsBlock;
    auto t = std::make_unique<Thread>();
    t->index = gThreads.size();
    t->id = static_cast<uint32_t>(4 * (gThreads.size() + 1));
    t->routine = routine;
    t->parameter = parameter;
    t->handle = hostHandle();
    t->stackSize = stackSize;
    if (stackSize) t->stack = std::make_unique<uint8_t[]>(stackSize);
    t->tls = std::make_unique<uint8_t[]>(kTlsSize);
    gObjects[t->handle] = {WaitObject::kThread, 0, 0, nullptr, 0, false};
    gThreads.push_back(std::move(t));
    return *gThreads.back();
}

// CreateThread(security, stack size, routine, parameter, [rsp+0x20] flags, [rsp+0x28] id). Windows reserves the
// exe's SizeOfStackReserve (0x100000) or the size rounded up to 1 MB, whichever is larger.
uint64_t hostCreateThread(uint64_t stackSize, uint64_t routine, uint64_t parameter, uint64_t rsp) {
    constexpr uint64_t kStackReserve = 0x100000;
    constexpr uint32_t kCreateSuspended = 4;
    const uint32_t flags = rd<uint32_t>(rsp + 0x20);
    if (flags & ~kCreateSuspended) fatal("boot: CreateThread flags " + std::to_string(flags));
    Thread& t = addThread(routine, parameter, std::max(kStackReserve, (stackSize + kStackReserve - 1) & ~(kStackReserve - 1)));
    t.suspended = flags & kCreateSuspended;
    if (const uint64_t id = rd<uint64_t>(rsp + 0x28)) wr<uint32_t>(id, t.id);
    if (!t.suspended && t.index != kMainThread) start(t);
    return t.handle;
}
// ResumeThread(thread): the previous suspend count. A resumed thread runs at once; GTA's main thread runs from
// enterMainThread.
uint64_t hostResumeThread(uint64_t h) {
    const auto it = std::find_if(gThreads.begin(), gThreads.end(), [&](const auto& t) { return t->handle == h; });
    if (it == gThreads.end()) fatal("boot: ResumeThread of no thread");
    Thread& t = **it;
    if (!t.suspended) return 0;
    t.suspended = false;
    if (t.index != kMainThread) start(t);
    return 1;
}
ThreadStart enterMainThread() {
    if (gThreads.size() != 2) fatal("boot: WinMain created " + std::to_string(gThreads.size() - 1) + " threads");
    Thread& main = *gThreads[kMainThread];
    if (main.suspended) fatal("boot: WinMain did not resume its main thread");
    // the process's first thread goes on in WinMain to 0x138780, which waits for the main thread to end
    gThreads[0]->waitObject = main.handle;
    gThreads[0]->wakeAt = kNever;
    main.started = true;
    gCurrent = &main;
    return {main.routine, main.parameter, stackTop(main), main.tls.get()};
}
uint8_t* processThreadTls() { return gThreads[0]->tls.get(); }
uint64_t hostGetCurrentThreadId() { return gCurrent->id; }
void validateMessageWindow(uint64_t handle);

uint32_t hostWaitMessage() {
    const auto source=messageSource();
    Thread& me=*gCurrent;
    pollMessages(source,0);
    if(me.messages.hasNew())return 1;
    struct Waiting {
        Thread& thread;uint64_t wake;
        ~Waiting(){thread.waitMessages=false;thread.wakeAt=wake;}
    } waiting{me,me.wakeAt};
    me.waitMessages=true;me.wakeAt=kNever;
    if(!switchFrom(me)||!me.messages.hasNew())throw std::logic_error("boot: window wait resumed without a new message");
    return 1;
}
uint32_t hostPeekMessage(uint64_t output,uint64_t window,uint64_t minimum,uint64_t maximum,uint64_t rsp) {
    const uint32_t remove=rd<uint32_t>(rsp+0x20);
    if(!output||window||uint32_t(minimum)||uint32_t(maximum)||remove>1)
        throw std::invalid_argument("boot: unsupported filtered/flagged PeekMessage request");
    pollMessages(messageSource(),0);
    if(const auto* message=gCurrent->messages.front();message&&message->window)validateMessageWindow(message->window);
    if(!gCurrent->messages.peek(reinterpret_cast<void*>(output),remove))return 0;
    // Original posted-thread-message probe: successful null-HWND peek leaves1400.
    // Window-message validation/error semantics are not inferred from that edge.
    if(!rd<uint64_t>(output))hostSetLastError(1400);
    return 1;
}

constexpr uint32_t kInfinite = 0xffffffff, kWaitTimeout = 0x102;
// WaitForSingleObject(handle, milliseconds): times out when the clock reaches its end with the object not signaled
uint64_t hostWaitForSingleObject(uint64_t h, uint64_t milliseconds) {
    pollGpuEvents();
    const uint32_t ms = static_cast<uint32_t>(milliseconds);
    Thread& me = *gCurrent;
    WaitObject& o = objectOf(h);
    if (!signaled(o, me)) {
        if (ms == 0) return kWaitTimeout;
        me.waitObject = h;
        me.wakeAt = ms == kInfinite ? kNever : gNow + ms;
        const bool switched = switchFrom(me);
        me.waitObject = 0;
        me.wakeAt = 0;
        if (!switched) fatal("boot: every GTA thread waits");
        if (!signaled(o, me)) {
            if (ms == kInfinite) fatal("boot: a wait woke on an object that is not signaled");
            return kWaitTimeout;
        }
    }
    if (o.kind == WaitObject::kSemaphore || (o.kind == WaitObject::kEvent && !o.manualReset)) --o.count;
    if (o.kind == WaitObject::kMutex) {
        o.owner = &me;
        ++o.recursion;
    }
    return 0;
}
// Sleep(milliseconds)
void hostSleep(uint64_t milliseconds) {
    Thread& me = *gCurrent;
    me.wakeAt = gNow + static_cast<uint32_t>(milliseconds);
    switchFrom(me);
    me.wakeAt = 0;
}
// the pause of a spin-wait: the other ready threads run first
void hostYield() { switchFrom(*gCurrent); }
// Wine's synchronous RTL_RUN_ONCE states: 0 unused, 1 pending, context|2 completed.
// GTA 15b8f70 uses Begin/Complete flags 0; contention waits on the boot scheduler's manual-reset event.
std::map<uint64_t, uint64_t> gOnceEvents;
uint64_t hostInitOnceBeginInitialize(uint64_t once, uint64_t flags, uint64_t pending, uint64_t context) {
    if (flags) fatal("boot: InitOnceBeginInitialize flags outside the synchronous path");
    for (;;) {
        const uint64_t state = rd<uint64_t>(once);
        if ((state & 3) == 2) {
            wr<uint32_t>(pending, 0);
            if (context) wr<uint64_t>(context, state & ~3ull);
            return 1;
        }
        uint64_t& event = gOnceEvents[once];
        if (!event) event = hostCreateEvent(1, 0, 0);
        if (state == 0) {
            hostSetEvent(event, false);
            wr<uint64_t>(once, 1);
            wr<uint32_t>(pending, 1);
            return 1;
        }
        if ((state & 3) != 1) fatal("boot: invalid InitOnce state");
        hostWaitForSingleObject(event, kInfinite);
    }
}
uint64_t hostInitOnceComplete(uint64_t once, uint64_t flags, uint64_t context) {
    if ((flags != 0 && flags != 4) || (context & 3) || (flags == 4 && context))
        fatal("boot: InitOnceComplete flags/context outside the synchronous path");
    if (rd<uint64_t>(once) != 1) fatal("boot: InitOnceComplete without a pending initialization");
    wr<uint64_t>(once, flags == 4 ? 0 : context | 2);
    hostSetEvent(gOnceEvents.at(once), true);
    return 1;
}
// CreateSemaphoreA/W(security, initial, maximum, name), unnamed
uint64_t hostCreateSemaphore(uint64_t initial, uint64_t maximum, uint64_t name) {
    if (name) fatal("boot: CreateSemaphore with a name");
    const int32_t count = static_cast<int32_t>(initial), max = static_cast<int32_t>(maximum);
    if (max <= 0 || count < 0 || count > max) fatal("boot: CreateSemaphore counts");
    const uint64_t h = hostHandle();
    gObjects[h] = {WaitObject::kSemaphore, count, max, nullptr, 0, false};
    return h;
}
// ReleaseSemaphore(handle, count, previous)
uint64_t hostReleaseSemaphore(uint64_t h, uint64_t count, uint64_t previous) {
    WaitObject& o = objectOf(h);
    const int32_t n = static_cast<int32_t>(count);
    if (o.kind != WaitObject::kSemaphore || n <= 0 || o.count + n > o.maximum) fatal("boot: ReleaseSemaphore");
    if (previous) wr<int32_t>(previous, o.count);
    o.count += n;
    return 1;
}
// CreateMutexA(security, initial owner, name), unnamed
uint64_t hostCreateMutex(uint64_t initialOwner, uint64_t name) {
    if (name) fatal("boot: CreateMutex with a name");
    const uint64_t h = hostHandle();
    const bool owned = static_cast<uint32_t>(initialOwner);
    gObjects[h] = {WaitObject::kMutex, 0, 0, owned ? gCurrent : nullptr, owned ? 1u : 0u, false};
    return h;
}
// CreateEventA/CreateEventW(security, manual reset, initial state, name), unnamed
uint64_t hostCreateEvent(uint64_t manualReset, uint64_t initialState, uint64_t name) {
    if (name) fatal("boot: CreateEvent with a name");
    const uint64_t h = hostHandle();
    gObjects[h] = {WaitObject::kEvent, static_cast<uint32_t>(initialState) ? 1 : 0, 1, nullptr, 0,
                   static_cast<uint32_t>(manualReset) != 0};
    return h;
}
// Graphics init1e7b721: unnamed auto-reset, initially unsignalled, EVENT_ALL_ACCESS; wine_probe --graphics-event.
uint64_t hostCreateEventExA(uint64_t security, uint64_t name, uint64_t flags, uint64_t access) {
    if (security || name || static_cast<uint32_t>(flags) || static_cast<uint32_t>(access) != 0x1f0003)
        fatal("boot: unmeasured CreateEventExA inputs");
    hostSetLastError(0);
    return hostCreateEvent(0, 0, 0);
}
// SetEvent(handle) and ResetEvent(handle)
uint64_t hostSetEvent(uint64_t h, bool set) {
    WaitObject& o = objectOf(h);
    if (o.kind != WaitObject::kEvent) fatal("boot: SetEvent/ResetEvent of no event");
    o.count = set;
    return 1;
}
// RTL_CRITICAL_SECTION {DebugInfo, LockCount, RecursionCount, OwningThread, LockSemaphore, SpinCount} as GE-Proton
// 11-3 keeps it (wine_probe.c, and 0x2e974e0 in the reference's memory): DebugInfo -1 (no debug info), LockCount -1
// when free and +1 per enter and per waiter, the spin count as given; deleting zeroes all but the spin count.
constexpr uint64_t kSectionLockCount = 8, kSectionRecursion = 0xc, kSectionOwner = 0x10, kSectionSemaphore = 0x18,
                   kSectionSpinCount = 0x20;
void clearCriticalSection(uint64_t cs, uint64_t debugInfo) {
    wr<uint64_t>(cs, debugInfo);
    wr<int32_t>(cs + kSectionLockCount, -1);
    wr<int32_t>(cs + kSectionRecursion, 0);
    wr<uint64_t>(cs + kSectionOwner, 0);
    wr<uint64_t>(cs + kSectionSemaphore, 0);
}
uint64_t hostInitializeCriticalSection(uint64_t cs, uint64_t spinCount) {
    clearCriticalSection(cs, ~0ull);
    wr<uint64_t>(cs + kSectionSpinCount, static_cast<uint32_t>(spinCount));
    return 1;
}
void hostDeleteCriticalSection(uint64_t cs) { clearCriticalSection(cs, 0); }
void hostEnterCriticalSection(uint64_t cs) {
    Thread& me = *gCurrent;
    const int32_t lockCount = rd<int32_t>(cs + kSectionLockCount) + 1;
    wr<int32_t>(cs + kSectionLockCount, lockCount);
    if (lockCount != 0) {
        if (rd<uint64_t>(cs + kSectionOwner) == me.id) {
            wr<int32_t>(cs + kSectionRecursion, rd<int32_t>(cs + kSectionRecursion) + 1);
            return;
        }
        me.waitSection = cs;
        if (!switchFrom(me)) fatal("boot: every GTA thread waits");
        me.waitSection = 0;
        --gSectionWakeups[cs];
    }
    wr<uint64_t>(cs + kSectionOwner, me.id);
    wr<int32_t>(cs + kSectionRecursion, 1);
}
uint64_t hostTryEnterCriticalSection(uint64_t cs) {
    const int32_t lockCount = rd<int32_t>(cs + kSectionLockCount);
    if (lockCount == -1) {
        wr<int32_t>(cs + kSectionLockCount, 0);
        wr<uint64_t>(cs + kSectionOwner, gCurrent->id);
        wr<int32_t>(cs + kSectionRecursion, 1);
        return 1;
    }
    if (rd<uint64_t>(cs + kSectionOwner) != gCurrent->id) return 0;
    wr<int32_t>(cs + kSectionLockCount, lockCount + 1);
    wr<int32_t>(cs + kSectionRecursion, rd<int32_t>(cs + kSectionRecursion) + 1);
    return 1;
}
void hostLeaveCriticalSection(uint64_t cs) {
    if (rd<uint64_t>(cs + kSectionOwner) != gCurrent->id) fatal("boot: LeaveCriticalSection by a thread that does not own it");
    const int32_t recursion = rd<int32_t>(cs + kSectionRecursion) - 1;
    const int32_t lockCount = rd<int32_t>(cs + kSectionLockCount) - 1;
    wr<int32_t>(cs + kSectionRecursion, recursion);
    wr<int32_t>(cs + kSectionLockCount, lockCount);
    if (recursion) return;
    wr<uint64_t>(cs + kSectionOwner, 0);
    if (lockCount >= 0) ++gSectionWakeups[cs];
}

void hostGameLoop(uint64_t rsp) { throw GameLoop{rsp}; }

// SYSTEM_INFO of the recording machine's 32 logical processors (as hostGetLogicalProcessorInformation)
void hostSystemInfo(uint64_t p) {
    std::memset(reinterpret_cast<void*>(p), 0, 0x30);
    wr<uint16_t>(p + 0x00, 9);  // PROCESSOR_ARCHITECTURE_AMD64
    wr<uint32_t>(p + 0x04, 0x1000);
    wr<uint64_t>(p + 0x08, 0x10000);
    wr<uint64_t>(p + 0x10, 0x7ffffffeffffull);
    wr<uint64_t>(p + 0x18, 0xffffffffull);
    wr<uint32_t>(p + 0x20, 32);
    wr<uint32_t>(p + 0x24, 8664);
    wr<uint32_t>(p + 0x28, 0x10000);
}
// MEMORYSTATUSEX: physical memory of the machine the recordings come from (0x138c40 caches the total)
uint64_t hostGlobalMemoryStatusEx(uint64_t p) {
    constexpr uint64_t kPhysical = 0xf99449000ull, kVirtual = 0x7ffffffe0000ull;
    wr<uint32_t>(p + 0x04, 0);
    wr<uint64_t>(p + 0x08, kPhysical);
    wr<uint64_t>(p + 0x10, kPhysical);
    wr<uint64_t>(p + 0x18, kPhysical);
    wr<uint64_t>(p + 0x20, kPhysical);
    wr<uint64_t>(p + 0x28, kVirtual);
    wr<uint64_t>(p + 0x30, kVirtual);
    wr<uint64_t>(p + 0x38, 0);
    return 1;
}
// OSVERSIONINFOA of Windows 10 22H2 (GTA's manifest declares Windows 10, so it is not shown 6.2)
uint64_t hostGetVersionEx(uint64_t p) {
    wr<uint32_t>(p + 0x04, 10);
    wr<uint32_t>(p + 0x08, 0);
    wr<uint32_t>(p + 0x0c, 19045);
    wr<uint32_t>(p + 0x10, 2);
    wr<uint8_t>(p + 0x14, 0);
    return 1;
}
// Installed ntdll.dll VerSetConditionMask RVA3e530: OR condition&7 at the highest selected type bit.
uint64_t hostVerSetConditionMask(uint64_t mask, uint64_t type, uint64_t condition) {
    for (unsigned bit = 8; bit-- > 0;)
        if (type & (1ull << bit)) return mask | ((condition & 7) << (bit * 3));
    return mask;
}
// 23ebb00 asks only build >= threshold and leaves OSVERSIONINFOEXW size0; installed Wine ignores that size.
uint64_t hostVerifyVersionInfoW(uint64_t info, uint64_t type, uint64_t mask) {
    if (static_cast<uint32_t>(type) != 4 || mask != (3ull << 6))
        fatal("boot: unmeasured VerifyVersionInfoW request");
    const bool ok = rd<uint32_t>(info + 0xc) <= 19045;
    if (!ok) hostSetLastError(1150);
    return ok;
}
// Files: GTA's working directory is the player's GTA directory (--gta), named kGameDir in Win32 paths, read-only, and
// Wine's users directory is the cache's files/users, with the local AppData and Documents folders of the user (a
// fresh install: empty until GTA creates directories); every path GTA opens must be inside one of them. Error codes
// are Win32's (GetLastError). The names are the reference's: Proton maps X: to the home directory, and its user is
// steamuser.
constexpr char kGameDir[] = "X:\\Games\\GTAV\\";
constexpr char kExe[] = "GTA5_Enhanced.exe";
constexpr char kUsers[] = "C:\\users";
constexpr char kLocalAppData[] = "C:\\users\\steamuser\\AppData\\Local";
constexpr char kDocuments[] = "C:\\users\\steamuser\\Documents";
constexpr char kGameDrive[] = "\\\\.\\X:";
std::filesystem::path gGameDir, gUsersDir;
// An open file, directory (FILE_FLAG_BACKUP_SEMANTICS) or the game's drive: file is null for the last two; name is
// the full Win32 path
struct OpenHandle {
    std::FILE* file;
    std::string name;
};
std::map<uint64_t, OpenHandle> gHandles;
thread_local uint32_t gLastError = 0;
constexpr uint64_t kInvalidHandle = ~0ull;
constexpr uint32_t kFileNotFound = 2, kPathNotFound = 3, kAccessDenied = 5, kHandleEof = 38, kNotSupported = 50,
                   kAlreadyExists = 183, kInvalidFileAttributes = 0xffffffff, kAttributeNormal = 0x80,
                   kAttributeDirectory = 0x10, kGenericWrite = 0x40000000, kOpenExisting = 3,
                   kFlagOverlapped = 0x40000000, kFlagBackupSemantics = 0x2000000;

std::string readString(uint64_t s) {
    std::string r;
    for (uint8_t c; (c = rd<uint8_t>(s + r.size())) != 0;) r.push_back(static_cast<char>(c));
    return r;
}
std::string wideString(uint64_t wide) {
    std::string s;
    for (uint64_t k = 0;; ++k) {
        const uint16_t c = rd<uint16_t>(wide + 2 * k);
        if (!c) return s;
        if (c > 0x7f) fatal("boot: non-ASCII path");
        s.push_back(static_cast<char>(c));
    }
}
void writeWide(uint64_t out, const std::string& s) {
    for (size_t k = 0; k <= s.size(); ++k) wr<uint16_t>(out + 2 * k, k < s.size() ? static_cast<uint8_t>(s[k]) : 0);
}
std::filesystem::path hostPath(uint64_t wide) {
    std::string p = wideString(wide);
    std::filesystem::path root = gGameDir;
    if (p + "\\" == kGameDir) p.clear();
    if (p.rfind(kGameDir, 0) == 0) p.erase(0, sizeof kGameDir - 1);
    if (p == kUsers || p.rfind(std::string(kUsers) + "\\", 0) == 0)
        p.erase(0, std::min(p.size(), sizeof kUsers)), root = gUsersDir;
    for (char& c : p)
        if (c == '\\') c = '/';
    if ((!p.empty() && p[0] == '/') || p.find(':') != std::string::npos || p.find("..") != std::string::npos)
        fatal("boot: path outside GTA's directory and user folders: " + p);
    return root / p;
}
// The full Win32 path of a name GTA opens: relative names are in its working directory
std::string fullName(uint64_t wide) {
    std::string p = wideString(wide);
    if (p.find(':') == std::string::npos) p = kGameDir + p;
    for (char& c : p)
        if (c == '/') c = '\\';
    return p;
}
// SHGetFolderPathW(window, csidl, token, flags, [rsp+0x20] path): CSIDL_LOCAL_APPDATA (0x1c), CSIDL_PERSONAL (5)
uint32_t hostShGetFolderPath(uint64_t csidl, uint64_t rsp) {
    if (csidl != 0x1c && csidl != 5) fatal("boot: SHGetFolderPathW of folder " + std::to_string(csidl));
    const char* path = csidl == 5 ? kDocuments : kLocalAppData;
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    for (size_t k = 0; k <= std::strlen(path); ++k) wr<uint16_t>(out + 2 * k, path[k]);
    return 0;
}
// GetFullPathNameW(name, size, buffer, filePart): a relative name is under kGameDir; '/' becomes '\\'
uint32_t hostGetFullPathName(uint64_t name, uint32_t size, uint64_t buffer, uint64_t filePart) {
    std::string p = wideString(name);
    for (char& c : p)
        if (c == '/') c = '\\';
    if (p.empty() || p[0] == '\\') fatal("boot: GetFullPathNameW of a rooted name: " + p);
    if (p.find(':') == std::string::npos) p = kGameDir + p;
    if (p.find("\\.") != std::string::npos) fatal("boot: GetFullPathNameW with dot segments: " + p);
    if (p.size() + 1 > size) return static_cast<uint32_t>(p.size() + 1);
    for (size_t k = 0; k <= p.size(); ++k) wr<uint16_t>(buffer + 2 * k, k < p.size() ? p[k] : 0);
    if (filePart) {
        const size_t slash = p.rfind('\\');
        wr<uint64_t>(filePart, slash + 1 == p.size() ? 0 : buffer + 2 * (slash + 1));
    }
    return static_cast<uint32_t>(p.size());
}
const OpenHandle& handleOf(uint64_t h) {
    const auto it = gHandles.find(h);
    if (it == gHandles.end()) fatal("boot: not a file handle");
    return it->second;
}
std::FILE* fileOf(uint64_t h) {
    std::FILE* f = handleOf(h).file;
    if (!f) fatal("boot: file operation on a directory or drive handle");
    return f;
}
uint64_t openHandle(std::FILE* file, const std::string& name) {
    const uint64_t h = hostHandle();
    gHandles[h] = {file, name};
    return h;
}
// CreateFileW(name, access, share, security, [rsp+0x20] disposition, flags, template). A directory opens only with
// FILE_FLAG_BACKUP_SEMANTICS; the game's drive \\.\X: opens as a volume.
uint64_t hostCreateFile(uint64_t name, uint64_t access, uint64_t rsp) {
    const uint32_t flags = rd<uint32_t>(rsp + 0x28);
    if ((access & kGenericWrite) || rd<uint32_t>(rsp + 0x20) != kOpenExisting) fatal("boot: CreateFileW for writing");
    if (flags & kFlagOverlapped) fatal("boot: CreateFileW for asynchronous reads");
    if (wideString(name) == kGameDrive) return openHandle(nullptr, kGameDrive);
    const std::filesystem::path path = hostPath(name);
    if (std::filesystem::is_directory(path)) {
        if (flags & kFlagBackupSemantics) return openHandle(nullptr, fullName(name));
        gLastError = kAccessDenied;
        return kInvalidHandle;
    }
    std::FILE* f = std::filesystem::is_regular_file(path) ? std::fopen(path.c_str(), "rb") : nullptr;
    if (!f) {
        gLastError = kFileNotFound;
        return kInvalidHandle;
    }
    return openHandle(f, fullName(name));
}
uint64_t hostCloseHandle(uint64_t h) {
    const auto it = gHandles.find(h);
    if (it != gHandles.end()) {
        if (it->second.file) std::fclose(it->second.file);
        gHandles.erase(it);
    }
    return 1;
}
// GetFinalPathNameByHandleW(handle, buffer, size, FILE_NAME_NORMALIZED): \\?\ and the full path without a trailing
// backslash (Wine: "\\?\X:\Games\GTAV" for X:\Games\GTAV\); the length without the null, or the size it needs
uint64_t hostGetFinalPathNameByHandle(uint64_t h, uint64_t buffer, uint64_t size, uint64_t flags) {
    if (flags) fatal("boot: GetFinalPathNameByHandleW flags");
    std::string p = "\\\\?\\" + handleOf(h).name;
    if (p.back() == '\\') p.pop_back();
    if (p.size() + 1 > size) return p.size() + 1;
    writeWide(buffer, p);
    return p.size();
}
// DeviceIoControl(handle, code, in, in size, [rsp+0x20] out, out size, returned, overlapped): Wine's volume for a
// drive that maps to a directory answers IOCTL_STORAGE_QUERY_PROPERTY with ERROR_NOT_SUPPORTED, buffers untouched
uint64_t hostDeviceIoControl(uint64_t h, uint64_t code) {
    if (handleOf(h).name != kGameDrive || code != 0x2d1400) fatal("boot: DeviceIoControl " + std::to_string(code));
    gLastError = kNotSupported;
    return 0;
}
// GetVolumeNameForVolumeMountPointW(name, volume, size): GTA asks for its directory, which is no mount point
// (Wine: ERROR_INVALID_NAME)
uint64_t hostGetVolumeNameForVolumeMountPoint(uint64_t name) {
    if (wideString(name) + "\\" != kGameDir) fatal("boot: GetVolumeNameForVolumeMountPointW of " + wideString(name));
    gLastError = 123;
    return 0;
}
// CreateDirectoryW(name, security), in the user folders
uint64_t hostCreateDirectory(uint64_t name) {
    const std::filesystem::path path = hostPath(name);
    if (std::filesystem::exists(path)) {
        gLastError = kAlreadyExists;
        return 0;
    }
    if (!std::filesystem::is_directory(path.parent_path())) {
        gLastError = kPathNotFound;
        return 0;
    }
    std::filesystem::create_directory(path);
    return 1;
}
// ReadFile(handle, buffer, count, read, [rsp+0x20] overlapped). The handles are synchronous, so an OVERLAPPED
// {Internal, InternalHigh, Offset, OffsetHigh, hEvent} reads at its offset, completes before returning (Internal
// STATUS_SUCCESS, InternalHigh the count) and fails with ERROR_HANDLE_EOF at or past the end.
uint64_t hostReadFile(uint64_t h, uint64_t buffer, uint64_t count, uint64_t read, uint64_t rsp) {
    const uint64_t overlapped = rd<uint64_t>(rsp + 0x20);
    const uint32_t n = static_cast<uint32_t>(count);
    std::FILE* f = fileOf(h);
    if (overlapped) {
        const uint64_t offset = rd<uint32_t>(overlapped + 16) | uint64_t{rd<uint32_t>(overlapped + 20)} << 32;
        if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0) fatal("boot: seek failed");
    }
    const size_t got = std::fread(reinterpret_cast<void*>(P(buffer, n)), 1, n, f);
    if (got < n && std::ferror(f)) fatal("boot: read failed");
    if (read) wr<uint32_t>(read, static_cast<uint32_t>(got));
    if (overlapped) {
        wr<uint64_t>(overlapped, 0);
        wr<uint64_t>(overlapped + 8, got);
        if (got == 0 && n > 0) {
            gLastError = kHandleEof;
            return 0;
        }
    }
    return 1;
}
// SetFilePointerEx(handle, distance, new position, method): FILE_BEGIN, FILE_CURRENT, FILE_END are SEEK_SET/CUR/END
uint64_t hostSetFilePointerEx(uint64_t h, uint64_t distance, uint64_t position, uint64_t method) {
    std::FILE* f = fileOf(h);
    if (std::fseek(f, static_cast<long>(static_cast<int64_t>(distance)), static_cast<int>(method)) != 0)
        fatal("boot: seek failed");
    if (position) wr<uint64_t>(position, static_cast<uint64_t>(std::ftell(f)));
    return 1;
}
uint64_t hostGetFileSizeEx(uint64_t h, uint64_t size) {
    std::FILE* f = fileOf(h);
    const long at = std::ftell(f);
    std::fseek(f, 0, SEEK_END);
    wr<uint64_t>(size, static_cast<uint64_t>(std::ftell(f)));
    std::fseek(f, at, SEEK_SET);
    return 1;
}
std::string utf8(uint64_t wide) {
    std::string s;
    for (uint64_t k = 0;; ++k) {
        const uint16_t c = rd<uint16_t>(wide + 2 * k);
        if (!c) return s;
        if (c < 0x80) {
            s.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            s.push_back(static_cast<char>(0xc0 | c >> 6));
            s.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        } else {
            s.push_back(static_cast<char>(0xe0 | c >> 12));
            s.push_back(static_cast<char>(0x80 | (c >> 6 & 0x3f)));
            s.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        }
    }
}
// MessageBoxW(window, text, caption, type): GTA's error report 0x100480 shows the error, then quits
[[noreturn]] void hostMessageBox(uint64_t text, uint64_t caption) {
    fatal("boot: GTA error box \"" + utf8(caption) + "\": " + utf8(text));
}
// _wassert(message, file, line): a failed assert in GTA's libraries
[[noreturn]] void hostWassert(uint64_t message, uint64_t file, uint64_t line) {
    fatal("boot: GTA assert " + utf8(file) + ":" + std::to_string(line) + ": " + utf8(message));
}
uint64_t hostGetFileAttributes(uint64_t name) {
    const std::filesystem::path path = hostPath(name);
    if (!std::filesystem::exists(path)) {
        gLastError = kFileNotFound;
        return kInvalidFileAttributes;
    }
    return std::filesystem::is_directory(path) ? kAttributeDirectory : kAttributeNormal;
}
// GetFileAttributesExW(name, GetFileExInfoStandard, WIN32_FILE_ATTRIBUTE_DATA*): attributes, three FILETIMEs, size
// high, size low. The times are 0: the game files' times are the archive's, which the importer does not keep.
uint64_t hostGetFileAttributesEx(uint64_t name, uint64_t level, uint64_t data) {
    if (level != 0) fatal("boot: GetFileAttributesExW info level");
    const std::filesystem::path path = hostPath(name);
    if (!std::filesystem::exists(path)) {
        gLastError = kFileNotFound;
        return 0;
    }
    const bool dir = std::filesystem::is_directory(path);
    const uint64_t size = dir ? 0 : std::filesystem::file_size(path);
    std::memset(reinterpret_cast<void*>(data), 0, 36);
    wr<uint32_t>(data, dir ? kAttributeDirectory : kAttributeNormal);
    wr<uint32_t>(data + 28, static_cast<uint32_t>(size >> 32));
    wr<uint32_t>(data + 32, static_cast<uint32_t>(size));
    return 1;
}

// GetModuleFileNameW(module, buffer, size) of the exe
uint64_t hostGetModuleFileName(uint64_t module, uint64_t buffer, uint64_t size) {
    const std::string path = std::string(kGameDir) + kExe;
    if (module) fatal("boot: GetModuleFileNameW of a DLL");
    if (path.size() + 1 > size) fatal("boot: GetModuleFileNameW buffer");
    writeWide(buffer, path);
    return path.size();
}
// GetModuleFileNameA(NULL,buffer,260) in23eae40: same executable path as the W startup query.
uint64_t hostGetModuleFileNameA(uint64_t module, uint64_t buffer, uint64_t size) {
    const std::string path = std::string(kGameDir) + kExe;
    if (module) fatal("boot: GetModuleFileNameA of a DLL");
    if (path.size() + 1 > size) fatal("boot: GetModuleFileNameA buffer");
    for (size_t k = 0; k <= path.size(); ++k) wr<uint8_t>(buffer + k, static_cast<uint8_t>(path[k]));
    return path.size();
}
// SetCurrentDirectoryW: GTA's own directory, which already is the working directory
uint64_t hostSetCurrentDirectory(uint64_t path) {
    const std::string p = wideString(path) + "\\";
    if (p != kGameDir && p != std::string(kGameDir) + "\\") fatal("boot: SetCurrentDirectoryW to " + p);
    return 1;
}

// The command line of the reference's GTA5_Enhanced.exe (PlayGTAV.exe -nobattleye -noBE starts it), as ucrtbase's
// _configure_wide_argv splits it: GTA's argc/argv [0x29a8300]/[0x29a8308] in the hook's dump_memory of two sessions
// (argv[0] is the launcher's first argument under Wine). __p___argv stays null, since GTA builds its UTF-8 argv
// itself (WinMain 0x1970).
const std::vector<std::string> kArguments = {"-nobattleye", "-noBE", "-nobattleye", "-scOfflineOnly",
                                             "-rglLanguage=en-US"};
int32_t gArgc = 0;
uint64_t gArgv = 0, gWargv = 0;
// ucrtbase's _commode, which the CRT's C initializer sets through __p__commode
int32_t gCommode = 0;
uint64_t hostCommode() { return reinterpret_cast<uint64_t>(&gCommode); }
uint64_t hostArgc() { return reinterpret_cast<uint64_t>(&gArgc); }
uint64_t hostArgv() { return reinterpret_cast<uint64_t>(&gArgv); }
uint64_t hostWargv() { return reinterpret_cast<uint64_t>(&gWargv); }
// each call (the CRT's C initializer 0x2478ea4, then WinMain) parses into a new block, the pointers then the
// characters, and keeps the one before
uint64_t hostConfigureWideArgv(uint64_t mode) {
    if (mode != 1) fatal("boot: _configure_wide_argv mode " + std::to_string(mode));
    uint64_t characters = 0;
    for (const std::string& a : kArguments) characters += a.size() + 1;
    const uint64_t pointers = 8 * (kArguments.size() + 1);
    const uint64_t block = hostAlloc(pointers + 2 * characters, 8);
    uint64_t at = block + pointers;
    for (size_t k = 0; k < kArguments.size(); ++k) {
        wr<uint64_t>(block + 8 * k, at);
        for (const char ch : kArguments[k]) {
            wr<uint16_t>(at, static_cast<uint8_t>(ch));
            at += 2;
        }
        wr<uint16_t>(at, 0);
        at += 2;
    }
    wr<uint64_t>(block + 8 * kArguments.size(), 0);
    gArgc = static_cast<int32_t>(kArguments.size());
    gWargv = block;
    return 0;
}

// CRT streams GTA reads text through (the error code files): ucrtbase's text mode with ccs=UTF-8 decodes the file
// to UTF-16 and turns CRLF into LF. The streams are read whole on open; a BOM, Ctrl-Z or a character outside the
// BMP (whose handling these files never needed) is fatal
std::map<uint64_t, std::pair<std::u16string, size_t>> gStreams;
std::u16string utf8Text(const std::string& b, const std::string& name) {
    if (b.rfind("\xef\xbb\xbf", 0) == 0 || b.find('\x1a') != std::string::npos) fatal("boot: BOM or Ctrl-Z in " + name);
    std::u16string t;
    for (size_t k = 0; k < b.size();) {
        const uint8_t c = static_cast<uint8_t>(b[k]);
        const size_t n = c < 0x80 ? 1 : (c & 0xe0) == 0xc0 ? 2 : (c & 0xf0) == 0xe0 ? 3 : 0;
        if (!n || k + n > b.size()) fatal("boot: not UTF-8 in the BMP: " + name);
        uint32_t u = n == 1 ? c : c & (0xff >> (n + 1));
        for (size_t j = 1; j < n; ++j) {
            if ((static_cast<uint8_t>(b[k + j]) & 0xc0) != 0x80) fatal("boot: not UTF-8: " + name);
            u = u << 6 | (static_cast<uint8_t>(b[k + j]) & 0x3f);
        }
        k += n;
        if (u == '\r' && k < b.size() && b[k] == '\n') continue;
        t.push_back(static_cast<char16_t>(u));
    }
    return t;
}
uint64_t hostWfopen(uint64_t name, uint64_t mode) {
    if (wideString(mode) != "r, ccs=UTF-8") fatal("boot: _wfopen mode " + wideString(mode));
    const std::filesystem::path path = hostPath(name);
    if (!std::filesystem::is_regular_file(path)) return 0;
    std::FILE* f = std::fopen(path.c_str(), "rb");
    std::string b(std::filesystem::file_size(path), '\0');
    if (!f || std::fread(b.data(), 1, b.size(), f) != b.size()) fatal("boot: reading " + path.string());
    std::fclose(f);
    const uint64_t h = hostHandle();
    gStreams[h] = {utf8Text(b, path.string()), 0};
    return h;
}
// fgetws(buffer, count, stream): up to count - 1 characters, through the first LF
uint64_t hostFgetws(uint64_t buffer, uint64_t count, uint64_t stream) {
    auto& [text, at] = gStreams.at(stream);
    if (at == text.size()) return 0;
    uint64_t n = 0;
    while (n + 1 < static_cast<uint32_t>(count) && at < text.size()) {
        const char16_t c = text[at++];
        wr<uint16_t>(buffer + 2 * n++, c);
        if (c == u'\n') break;
    }
    wr<uint16_t>(buffer + 2 * n, 0);
    return buffer;
}
uint64_t hostFclose(uint64_t stream) {
    if (!gStreams.erase(stream)) fatal("boot: fclose of an unknown stream");
    return 0;
}
// The RT_VERSION resource 1 of a PE file: kernelbase's GetFileVersionInfo(Size)ExW (GE-Proton 11-3) read the file's
// (LoadLibraryEx as an image resource, FindResourceExW for 0x409, else any language)
std::vector<uint8_t> versionResource(uint64_t name) {
    const std::filesystem::path path = hostPath(name);
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) fatal("boot: version info of " + path.string());
    auto read = [&](uint64_t offset, size_t n) {
        std::vector<uint8_t> b(n);
        if (std::fseek(f, static_cast<long>(offset), SEEK_SET) != 0 || std::fread(b.data(), 1, n, f) != n)
            fatal("boot: truncated PE file " + path.string());
        return b;
    };
    auto u16 = [](const std::vector<uint8_t>& b, size_t o) { return uint16_t(b[o] | b[o + 1] << 8); };
    auto u32 = [&](const std::vector<uint8_t>& b, size_t o) { return uint32_t(u16(b, o) | u16(b, o + 2) << 16); };
    const std::vector<uint8_t> head = read(0, 0x1000);
    const uint32_t pe = u32(head, 0x3c), sections = pe + 24 + u16(head, pe + 20);
    const uint32_t rsrc = u32(head, pe + 24 + 0x80);  // PE32+ data directory 2
    auto offset = [&](uint32_t rva) {
        for (uint16_t k = 0; k < u16(head, pe + 6); ++k) {
            const uint32_t s = sections + 40 * k, va = u32(head, s + 12);
            if (va <= rva && rva < va + u32(head, s + 8)) return uint64_t{u32(head, s + 20)} + rva - va;
        }
        fatal("boot: PE address outside the sections");
    };
    auto entry = [&](uint32_t dir, uint32_t id) {
        const std::vector<uint8_t> h = read(offset(rsrc + dir), 16);
        const uint16_t named = u16(h, 12), n = named + u16(h, 14);
        const std::vector<uint8_t> e = read(offset(rsrc + dir + 16), 8 * n);
        for (uint16_t k = named; k < n; ++k)
            if (u32(e, 8 * k) == id) return u32(e, 8 * k + 4);
        fatal("boot: no version resource in " + path.string());
    };
    const uint32_t names = entry(0, 16) & 0x7fffffff, languages = entry(names, 1) & 0x7fffffff;
    const std::vector<uint8_t> h = read(offset(rsrc + languages), 16);
    if (u16(h, 12) + u16(h, 14) != 1) fatal("boot: version resource in several languages");
    const uint32_t leaf = u32(read(offset(rsrc + languages + 16), 8), 4);
    const std::vector<uint8_t> data = read(offset(rsrc + leaf), 8);
    std::vector<uint8_t> r = read(offset(u32(data, 0)), u32(data, 4));
    std::fclose(f);
    return r;
}
// GetFileVersionInfoSizeW(name, handle): room for the ANSI strings VerQueryValueA converts, as Wine's
uint64_t hostGetFileVersionInfoSize(uint64_t name, uint64_t handle) {
    if (handle) wr<uint32_t>(handle, 0);
    return 2 * versionResource(name).size() + 4;
}
// GetFileVersionInfoW(name, handle, length, data): the resource, then "FE2X" after the block where it fits
uint64_t hostGetFileVersionInfo(uint64_t name, uint64_t length, uint64_t data) {
    const std::vector<uint8_t> r = versionResource(name);
    for (size_t k = 0; k < std::min<size_t>(r.size(), length); ++k) wr<uint8_t>(data + k, r[k]);
    const uint32_t block = rd<uint16_t>(data);
    if (length >= block + 4) wr<uint32_t>(data + block, 0x58324546);
    return 1;
}
// VerQueryValueA(block, "\\", buffer, length): the root's value (VS_FIXEDFILEINFO), after its key and padding
uint64_t hostVerQueryValue(uint64_t block, uint64_t subBlock, uint64_t buffer, uint64_t length) {
    if (readString(subBlock) != "\\") fatal("boot: VerQueryValueA of " + readString(subBlock));
    uint64_t key = block + 6;
    while (rd<uint16_t>(key)) key += 2;
    wr<uint64_t>(buffer, (key + 2 + 3) & ~3ull);
    wr<uint32_t>(length, rd<uint16_t>(block + 2));
    return 1;
}

// Winsock, as Wine's ws2_32: WSAStartup counts, WSACleanup without one fails with WSANOTINITIALISED
int gWinsockStarts = 0;
uint64_t hostWsaStartup(uint64_t version, uint64_t data) {
    if ((version & 0xffff) != 2) fatal("boot: WSAStartup version " + std::to_string(version & 0xffff));
    wr<uint16_t>(data, 2);
    wr<uint16_t>(data + 2, 0x202);
    wr<uint32_t>(data + 4, 0);
    const char description[] = "WinSock 2.0", status[] = "Running";
    for (size_t k = 0; k < sizeof description; ++k) wr<uint8_t>(data + 0x10 + k, description[k]);
    for (size_t k = 0; k < sizeof status; ++k) wr<uint8_t>(data + 0x111 + k, status[k]);
    ++gWinsockStarts;
    return 0;
}
uint64_t hostWsaCleanup() {
    if (gWinsockStarts) {
        --gWinsockStarts;
        return 0;
    }
    gLastError = 10093;
    return 0xffffffff;
}

// The registry keys GTA opens and the values it reads, as GE-Proton 11-3 has them on the reference machine
// (engine/tools/boot/wine_probe.c): wineboot builds HARDWARE from the CPU and SMBIOS (~MHz is the clock at
// wineboot), CurrentVersion is the prefix's Windows 10. A key without values is absent.
constexpr uint64_t kLocalMachine = 0xffffffff80000002;
constexpr uint32_t kRegString = 1, kRegDword = 4, kMoreData = 234;
struct RegValue {
    const char* name;
    const char* text;
    uint32_t dword;
};
struct RegKey {
    const char* name;
    std::vector<RegValue> values;
};
const RegKey kRegistry[] = {
    {"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",
     {{"Identifier", "AMD64 Family 26 Model 68 Stepping 0", 0},
      {"ProcessorNameString", "AMD Ryzen 9 9950X3D 16-Core Processor", 0},
      {"~MHz", nullptr, 4292}}},
    {"HARDWARE\\DESCRIPTION\\System\\BIOS",
     {{"BaseBoardManufacturer", "Gigabyte Technology Co., Ltd.", 0},
      {"BaseBoardProduct", "X870 AORUS ELITE WIFI7", 0},
      {"BIOSVendor", "American Megatrends International, LLC.", 0},
      {"BIOSVersion", "F10", 0}}},
    {"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
     {{"CurrentBuild", "19045", 0}, {"ReleaseId", "2009", 0}, {"DisplayVersion", "21H1", 0}, {"UBR", nullptr, 0x16a4}}},
    {"SOFTWARE\\Classes\\CLSID\\{A6519E67-7632-4375-AFDF-CAA889744403}\\ServerBinary", {}},
};
std::map<uint64_t, const RegKey*> gKeys;
int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
bool sameName(const std::string& a, const char* b) {
    if (a.size() != std::strlen(b)) return false;
    for (size_t k = 0; k < a.size(); ++k)
        if (lower(a[k]) != lower(b[k])) return false;
    return true;
}
// RegOpenKeyExA/W(root, name, options, access, [rsp+0x20] key)
uint64_t openKey(uint64_t root, std::string name, uint64_t rsp) {
    if (root != kLocalMachine) fatal("boot: registry root " + std::to_string(root));
    while (!name.empty() && name.back() == '\\') name.pop_back();
    for (const RegKey& k : kRegistry) {
        if (!sameName(name, k.name)) continue;
        if (k.values.empty()) return kFileNotFound;
        const uint64_t h = hostHandle();
        gKeys[h] = &k;
        wr<uint64_t>(rd<uint64_t>(rsp + 0x20), h);
        return 0;
    }
    fatal("boot: registry key not in the table: " + name);
}
uint64_t hostRegOpenKeyExA(uint64_t root, uint64_t name, uint64_t rsp) { return openKey(root, readString(name), rsp); }
uint64_t hostRegOpenKeyExW(uint64_t root, uint64_t name, uint64_t rsp) { return openKey(root, wideString(name), rsp); }
// RegQueryValueExA(key, name, reserved, type, [rsp+0x20] data, [rsp+0x28] size): the size alone without data;
// ERROR_MORE_DATA and the size when it does not fit. Strings include their null.
uint64_t hostRegQueryValueExA(uint64_t key, uint64_t name, uint64_t type, uint64_t rsp) {
    const auto it = gKeys.find(key);
    if (it == gKeys.end()) fatal("boot: not a registry key");
    const std::string n = readString(name);
    for (const RegValue& v : it->second->values) {
        if (!sameName(n, v.name)) continue;
        std::vector<uint8_t> bytes;
        if (v.text) bytes.assign(v.text, v.text + std::strlen(v.text) + 1);
        else for (int k = 0; k < 4; ++k) bytes.push_back(static_cast<uint8_t>(v.dword >> 8 * k));
        const uint64_t data = rd<uint64_t>(rsp + 0x20), size = rd<uint64_t>(rsp + 0x28);
        if (type) wr<uint32_t>(type, v.text ? kRegString : kRegDword);
        if (!size) fatal("boot: RegQueryValueExA without a size");
        const uint32_t room = rd<uint32_t>(size);
        wr<uint32_t>(size, static_cast<uint32_t>(bytes.size()));
        if (!data) return 0;
        if (room < bytes.size()) return kMoreData;
        for (size_t k = 0; k < bytes.size(); ++k) wr<uint8_t>(data + k, bytes[k]);
        return 0;
    }
    fatal("boot: registry value not in the table: " + n);
}
uint64_t hostRegCloseKey(uint64_t key) {
    if (!gKeys.erase(key)) fatal("boot: RegCloseKey of a key it did not open");
    return 0;
}

// GTA's administrator check 0x113dc0 under Wine: the process token (OpenProcessToken(process, TOKEN_QUERY, token))
// is a member of BUILTIN\Administrators
uint64_t hostOpenProcessToken(uint64_t token) {
    wr<uint64_t>(token, hostHandle());
    return 1;
}
// CreateWellKnownSid(WinBuiltinAdministratorsSid, domain, sid, size): S-1-5-32-544
uint64_t hostCreateWellKnownSid(uint64_t type, uint64_t domain, uint64_t sid, uint64_t size) {
    constexpr uint8_t kAdministrators[] = {1, 2, 0, 0, 0, 0, 0, 5, 0x20, 0, 0, 0, 0x20, 2, 0, 0};
    if (type != 0x1a || domain) fatal("boot: CreateWellKnownSid " + std::to_string(type));
    if (rd<uint32_t>(size) < sizeof kAdministrators) fatal("boot: CreateWellKnownSid buffer");
    for (size_t k = 0; k < sizeof kAdministrators; ++k) wr<uint8_t>(sid + k, kAdministrators[k]);
    wr<uint32_t>(size, sizeof kAdministrators);
    return 1;
}
// CheckTokenMembership(token, sid, member)
uint64_t hostCheckTokenMembership(uint64_t member) {
    wr<uint32_t>(member, 1);
    return 1;
}
// GetProcessGroupAffinity(process, count, groups): Wine does not implement it (ERROR_CALL_NOT_IMPLEMENTED)
uint64_t hostGetProcessGroupAffinity() {
    gLastError = 120;
    return 0;
}
// GetProcessAffinityMask(process, process mask, system mask): the reference runs GTA on all 32 CPUs
uint64_t hostGetProcessAffinityMask(uint64_t processMask, uint64_t systemMask) {
    wr<uint64_t>(processMask, 0xffffffff);
    wr<uint64_t>(systemMask, 0xffffffff);
    return 1;
}
// The DLLs GTA gets by name and the functions it looks up in them, at their addresses in a GE-Proton 11-3 process
// (engine/tools/boot/wine_probe.c); GTA calls the functions through a register at call sites lift_boot.sh hosts
struct ProcAddress {
    const char* name;
    uint64_t address;
};
struct Module {
    const char* name;
    uint64_t base;
    std::vector<ProcAddress> exports;
};
// D3D12Core.dll's data export RVA461be0 in the native display probe; owned data, no DLL execution.
const uint32_t kD3d12SdkVersion = 619;
const Module kModules[] = {
    // Ordinary SDK --process-debug-query: actual module identity plus installed
    // export RVAed20, metadata only. Calls go through the required CPU services.
    {"ntdll.dll",0x6fffffef0000,{{"NtQueryInformationProcess",0x6fffffefed20}}},
    {"kernel32.dll",
     0x6fffffe70000,
     {{"GetLogicalProcessorInformation", 0x6fffffe7e6dc},
      {"GetThreadGroupAffinity", 0x6fffffe7ee5c},
      {"SetThreadGroupAffinity", 0x6fffffe80b84}}},
    // the API set resolves to kernelbase; WakeAllConditionVariable is ntdll's (the thread-safe statics 0x241a4ec)
    {"api-ms-win-core-synch-l1-2-0.dll",
     0x6fffffbb0000,
     {{"SleepConditionVariableCS", 0x6fffffc12b10}, {"WakeAllConditionVariable", 0x6ffffff2ab70}}},
    {"dbghelp.dll", 0x6ffffe600000, {{"MiniDumpWriteDump", 0x6ffffe6049d0}}},
    {"rpcrt4.dll", 0x6fffff800000, {{"UuidCreate", 0x6fffff836ef0}}},
    // 23eae40's driver libraries, held together in wine_probe --driver-libs; no DLL code runs here.
    {"msasn1.dll", 0x6ffffe670000, {}},
    {"cryptnet.dll", 0x6ffffe640000, {}},
    {"wldp.dll", 0x6ffffe390000, {}},
    {"cryptbase.dll", 0x6fffff7e0000, {}},
    {"nvapi64.dll", 0x6ffffe1b0000, {{"nvapi_QueryInterface", 0x6ffffe307e30}}},
    // 22f0030: GDI exports from wine_probe --gdi; forwarders are win32u identities, absent entries return0/error127.
    {"gdi32.dll", 0x6fffff380000, {
        {"D3DKMTCloseAdapter", 0x6fffff33d420ull},
        {"D3DKMTCreateAllocation", 0x6fffff33d460ull},
        {"D3DKMTCreateAllocation2", 0x6fffff33d480ull},
        {"D3DKMTCreateContext", 0x0ull},
        {"D3DKMTCreateContextVirtual", 0x0ull},
        {"D3DKMTCreateDevice", 0x6fffff33d520ull},
        {"D3DKMTCreatePagingQueue", 0x0ull},
        {"D3DKMTCreateSynchronizationObject", 0x6fffff33d660ull},
        {"D3DKMTCreateSynchronizationObject2", 0x6fffff33d680ull},
        {"D3DKMTDestroyAllocation", 0x6fffff33d6c0ull},
        {"D3DKMTDestroyAllocation2", 0x6fffff33d6e0ull},
        {"D3DKMTDestroyContext", 0x0ull},
        {"D3DKMTDestroyDevice", 0x6fffff33d740ull},
        {"D3DKMTDestroyPagingQueue", 0x0ull},
        {"D3DKMTDestroySynchronizationObject", 0x6fffff33d840ull},
        {"D3DKMTEscape", 0x6fffff33d900ull},
        {"D3DKMTEvict", 0x0ull},
        {"D3DKMTFreeGpuVirtualAddress", 0x0ull},
        {"D3DKMTGetDeviceState", 0x0ull},
        {"D3DKMTLock", 0x0ull},
        {"D3DKMTLock2", 0x0ull},
        {"D3DKMTMakeResident", 0x0ull},
        {"D3DKMTMapGpuVirtualAddress", 0x0ull},
        {"D3DKMTOpenAdapterFromDeviceName", 0x6fffff33dea0ull},
        {"D3DKMTOpenAdapterFromGdiDisplayName", 0x6fffff393f90ull},
        {"D3DKMTOpenAdapterFromHdc", 0x6fffff33dec0ull},
        {"D3DKMTOpenAdapterFromLuid", 0x6fffff33dee0ull},
        {"D3DKMTOpenResourceFromNtHandle", 0x6fffff33e000ull},
        {"D3DKMTPresent", 0x0ull},
        {"D3DKMTQueryAdapterInfo", 0x6fffff33e220ull},
        {"D3DKMTQueryAllocationResidency", 0x0ull},
        {"D3DKMTQueryStatistics", 0x6fffff33e360ull},
        {"D3DKMTRender", 0x0ull},
        {"D3DKMTReserveGpuVirtualAddress", 0x0ull},
        {"D3DKMTSignalSynchronizationObject", 0x0ull},
        {"D3DKMTSignalSynchronizationObject2", 0x0ull},
        {"D3DKMTSignalSynchronizationObjectFromCpu", 0x6fffff33e7e0ull},
        {"D3DKMTSignalSynchronizationObjectFromGpu", 0x0ull},
        {"D3DKMTSignalSynchronizationObjectFromGpu2", 0x0ull},
        {"D3DKMTSubmitCommand", 0x0ull},
        {"D3DKMTSubmitSignalSyncObjectsToHwQueue", 0x0ull},
        {"D3DKMTSubmitWaitForSyncObjectsToHwQueue", 0x0ull},
        {"D3DKMTUnlock", 0x0ull},
        {"D3DKMTUnlock2", 0x0ull},
        {"D3DKMTUpdateGpuVirtualAddress", 0x0ull},
        {"D3DKMTWaitForSynchronizationObject", 0x0ull},
        {"D3DKMTWaitForSynchronizationObject2", 0x0ull},
        {"D3DKMTWaitForSynchronizationObjectFromCpu", 0x6fffff33e9e0ull},
        {"D3DKMTWaitForSynchronizationObjectFromGpu", 0x0ull},
    }},
    // 781ab0 resolves these from the installed sl.interposer.dll (PE exports, recorded module base).
    {"sl.interposer.dll", 0x6ffff4890000, {
        {"CreateDXGIFactory", 0x6ffff48b66e0},
        {"CreateDXGIFactory1", 0x6ffff48b6730},
        {"CreateDXGIFactory2", 0x6ffff48b6780},
        {"D3D12CreateDevice", 0x6ffff48b0d90},
        {"DXGIGetDebugInterface1", 0x6ffff48b67e0},
        {"slAllocateResources", 0x6ffff4897320},
        {"slEvaluateFeature", 0x6ffff48975a0},
        {"slFreeResources", 0x6ffff4897470},
        {"slGetFeatureFunction", 0x6ffff489abc0},
        {"slGetFeatureRequirements", 0x6ffff48994e0},
        {"slGetNewFrameToken", 0x6ffff489ad60},
        {"slInit", 0x6ffff4896710},
        {"slIsFeatureLoaded", 0x6ffff4896d80},
        {"slIsFeatureSupported", 0x6ffff4898440},
        {"slSetConstants", 0x6ffff48972c0},
        {"slSetD3DDevice", 0x6ffff48976b0},
        {"slSetFeatureLoaded", 0x6ffff4896dd0},
        {"slSetTagForFrame", 0x6ffff4897180},
        {"slShutdown", 0x6ffff4896ad0},
    }},
    // Native init exports from d3d_probe: opaque module identity normalized, installed DLL RVAs retained.
    {"d3d12.dll", 0x6ffffdae0000, {
        {"D3D12CreateDevice", 0x6ffffdaef610},
        {"D3D12SerializeVersionedRootSignature", 0x6ffffdaef9f0},
        {"D3D12CreateVersionedRootSignatureDeserializer", 0x6ffffdaef6f0},
        {"D3D12GetDebugInterface", 0x6ffffdaef800},
        {"D3D12GetInterface", 0x6ffffdaef870},
        {"D3D12SerializeRootSignature", 0x6ffffdaef980},
        {"D3D12CreateRootSignatureDeserializer", 0x6ffffdaef680},
    }},
    {"d3d12core.dll", 0x6ffffc5e0000,
     {{"D3D12SDKVersion", reinterpret_cast<uint64_t>(&kD3d12SdkVersion)}}},
    // GE-Proton11-3's installed dxgi.dll exports; 146ab0 resolves these before choosing the CPU RAGE device.
    {"dxgi.dll", 0x6ffffd650000, {{"CreateDXGIFactory", 0x6ffffd669170},
                               {"CreateDXGIFactory1", 0x6ffffd669180},
                               {"CreateDXGIFactory2", 0x6ffffd669190},
                               {"DXGIGetDebugInterface1", 0x6ffffd669360}}},
};
const Module& moduleNamed(const std::string& name) {
    for (const Module& m : kModules)
        if (sameName(name, m.name) || sameName(name + ".dll", m.name)) return m;
    fatal("boot: no DLL " + name);
}
// Native 147ab6 chooses PER_MONITOR_AWARE_V2 once; subsequent requests fail ERROR_ACCESS_DENIED.
bool gProcessDpiSet = false;
uint64_t hostSetProcessDpiAwarenessContext(uint64_t context) {
    if (context != uint64_t(-4)) fatal("boot: unmeasured process DPI context");
    if (gProcessDpiSet) { hostSetLastError(5); return 0; }
    gProcessDpiSet = true;
    return 1;
}
PlatformVideo* gWindowVideo = nullptr;
UiInvoke gWindowInvoke;
WindowPaint gWindowPaint;
// Platform time is distinct from the deterministic frame/QPC counter. Use the
// actual WinMM/GetTickCount domain, distinct from X11 event time; never invent an uptime.
uint32_t hostTimeGetTime() {
    if(!gWindowVideo||!gWindowInvoke)throw std::logic_error("boot: actual platform clock service is not bound");
    std::optional<uint32_t> sample;
    gWindowInvoke([&]{sample=gWindowVideo->nativeUptime();});
    if(!sample)
        throw std::logic_error("boot: this platform clock domain remains required");
    return *sample;
}
// Borrowed SDL cursor and owned native brush/class metadata; every platform query runs on the UI owner.
uint64_t gWindowCursor = 0;
const uint64_t gBlackBrush[2] = {0,0}; // Native LOGBRUSH: BS_SOLID0,RGB0,hatch0.
struct WindowClass {
    uint32_t style; uint64_t procedure,module,icon,cursor,brush;
    std::u16string name; uint16_t atom;
};
std::map<std::u16string,WindowClass> gWindowClasses;
std::unique_ptr<WindowIcon> gWindowIcon;
// Installed user32 --keyboard-layout metadata (locale en_GB), not key events.
// Physical key state/symbol delivery still comes from the actual platform service.
constexpr uint64_t kKeyboardLayout=0x08090809;
uint64_t hostGetKeyboardLayout(uint64_t thread) {
    if(uint32_t(thread)&&uint32_t(thread)!=hostGetCurrentThreadId())
        fatal("boot: unported other-thread keyboard layout query");
    return kKeyboardLayout;
}
uint64_t hostGetKeyboardLayoutList(uint64_t capacity,uint64_t output) {
    if(!uint32_t(capacity)){hostSetLastError(0);return 1;}
    if(!output||int32_t(capacity)<0)fatal("boot: unmeasured keyboard layout list request");
    wr<uint64_t>(output,kKeyboardLayout);return 1;
}
struct NativeWindow {
    std::unique_ptr<PlatformWindow> platform;
    uint64_t procedure,parent,module;
    uint32_t style,extended;
    bool paintPending=true;
    Thread* owner=gCurrent;
};
std::map<uint64_t,std::unique_ptr<NativeWindow>> gWindows;
NativeWindow* windowOf(uint64_t handle) {
    const auto found=gWindows.find(handle);
    if(found==gWindows.end()){hostSetLastError(1400);return nullptr;}
    return found->second.get();
}
void validateMessageWindow(uint64_t handle) {
    auto* window=windowOf(handle);
    if(!window)throw std::invalid_argument("boot: posted message refers to a dead native window");
    if(window->owner!=gCurrent)throw std::logic_error("boot: foreign-thread message dispatch remains required");
}
uint64_t windowMessage(uint64_t handle,uint32_t message,uint64_t wparam,uint64_t lparam) {
    auto* window=windowOf(handle);if(!window)return 0;
    // A real Win32 callback owns an entry frame below the API's frame. Keep the
    // translated callback on the requesting guest/TLS, away from the UI executor.
    alignas(16)std::array<uint8_t,0x20000> stack{};
    const auto rsp=(uint64_t)stack.data()+stack.size()-0x100+8;
    return runCallback(rsp,window->procedure,handle,message,wparam,lparam);
}
uint32_t hostTranslateMessage(uint64_t input) {
    const auto message=rd<WindowMessage>(input);
    // Original --window-key-messages: WM_CHAR is recognized (BOOL1), but
    // produces no further character message and preserves its entire input.
    if(message.message==0x102)return 1;
    // Installed user32 --window-mouse-messages: all15 non-key mouse kinds
    // return0 and preserve the original MSG48 and LastError.
    if(message.message>=0x200&&message.message<=0x20e)return 0;
    // Original WM_APP probe: non-keyboard translation returns0/preserves error.
    // Key/text and other system-message cases require their own native contracts.
    if(message.message<0x8000)throw std::logic_error("boot: system/key message translation remains required");
    return 0;
}
uint64_t hostDispatchMessage(uint64_t input) {
    const auto message=rd<WindowMessage>(input);
    const bool mouse=message.message>=0x200&&message.message<=0x20e;
    if(message.message<0x8000&&message.message!=0x102&&!mouse)
        throw std::logic_error("boot: system/timer/paint message dispatch remains required");
    if(!message.window)return 0; // Measured thread-message edge, no callback/error mutation.
    auto* window=windowOf(message.window);if(!window)return 0;
    validateMessageWindow(message.window);
    return windowMessage(message.window,message.message,message.wparam,message.lparam);
}
void releaseWindow(uint64_t handle) {
    auto found=gWindows.find(handle);if(found==gWindows.end())return;
    gWindowInvoke([&]{found->second->platform.reset();});
    gWindows.erase(found);
}
uint64_t hostGetClientRect(uint64_t handle,uint64_t output) {
    auto* window=windowOf(handle);if(!window)return 0;
    WindowRect rect{};gWindowInvoke([&]{rect=window->platform->rectangle();});
    wr<int32_t>(output,0);wr<int32_t>(output+4,0);
    wr<int32_t>(output+8,rect.width);wr<int32_t>(output+12,rect.height);return 1;
}
uint64_t hostGetWindowRect(uint64_t handle,uint64_t output) {
    auto* window=windowOf(handle);if(!window)return 0;
    WindowRect rect{};WindowBorders borders{};std::array<int,2> origin{};
    gWindowInvoke([&]{rect=window->platform->rectangle();borders=window->platform->borders();origin=window->platform->clientToScreen(0,0);});
    wr<uint32_t>(output,uint32_t(origin[0])-uint32_t(borders.left));
    wr<uint32_t>(output+4,uint32_t(origin[1])-uint32_t(borders.top));
    wr<uint32_t>(output+8,uint32_t(origin[0])+uint32_t(rect.width)+uint32_t(borders.right));
    wr<uint32_t>(output+12,uint32_t(origin[1])+uint32_t(rect.height)+uint32_t(borders.bottom));return 1;
}
uint32_t hostLogicalToPhysicalPoint(uint64_t handle,uint64_t point) {
    auto* window=windowOf(handle);if(!window)return 0;
    if(!point)fatal("boot: unmeasured null DPI point request");
    WindowDisplay display{};gWindowInvoke([&]{display=window->platform->display();});
    if(display.contentScale!=1)fatal("boot: non-unit DPI point conversion remains required");
    std::array<int32_t,4> bounds{};hostGetWindowRect(handle,(uint64_t)bounds.data());
    const auto x=rd<int32_t>(point),y=rd<int32_t>(point+4);
    // Original user32 --window-geometry: unchanged POINT at DPI96; inclusive
    // right/bottom bounds decide BOOL, and both valid edges preserve LastError.
    return x>=bounds[0]&&x<=bounds[2]&&y>=bounds[1]&&y<=bounds[3];
}
uint64_t hostGetWindowLongPtrA(uint64_t handle,uint64_t field) {
    auto* window=windowOf(handle);if(!window)return 0;
    if(int32_t(field)==-16)return window->style;
    if(int32_t(field)==-20)return window->extended;
    fatal("boot: unmeasured window-long field");
}
uint64_t hostShowWindow(uint64_t handle,uint64_t command) {
    auto* window=windowOf(handle);if(!window)return 0;
    WindowState state{};gWindowInvoke([&]{state=window->platform->state();});
    // Native --window-show: NORMAL1/RESTORE9 on an already visible normal
    // window preserves LastError and emits no callbacks. Transitioning requests
    // require actual platform geometry/focus plus the guest message protocol.
    if((uint32_t(command)==1||uint32_t(command)==9)&&!state.hidden&&!state.minimized&&!state.maximized&&state.keyboardFocus&&
       (window->style&0x31000000)==0x10000000)return 1;
    fatal("boot: unported transitioning ShowWindow request "+std::to_string(uint32_t(command)));
}
uint64_t hostUpdateWindow(uint64_t handle) {
    auto* window=windowOf(handle);if(!window)return 0;
    // Native window-position probe: the initial invalid region sends one
    // synchronous WM_PAINT; DefWindowProc validates it after actual painting.
    if(window->paintPending)windowMessage(handle,0xf,0,0);
    return windowOf(handle)?1:0;
}
uint64_t hostSetFocus(uint64_t handle) {
    if(!windowOf(handle))return 0;
    uint64_t focus=0;gWindowInvoke([&]{focus=(uint64_t)gWindowVideo->keyboardFocus();});
    if(focus!=handle)fatal("boot: unported changing native window focus");
    return handle; // Native already-focused request preserves LastError and sends no messages.
}
uint64_t hostSetWindowPos(uint64_t handle,uint64_t after,uint64_t x,uint64_t y,uint64_t rsp) {
    auto* window=windowOf(handle);if(!window)return 0;
    const uint32_t flags=rd<uint32_t>(rsp+0x30);
    if(flags!=3||(after!=uint64_t(-1)&&after!=uint64_t(-2)))
        fatal("boot: unported window-position geometry/z-order request");
    alignas(16)std::array<uint8_t,40> position{};const auto at=(uint64_t)position.data();
    wr<uint64_t>(at,handle);wr<uint64_t>(at+8,after);
    wr<uint32_t>(at+0x10,uint32_t(x));wr<uint32_t>(at+0x14,uint32_t(y));
    wr<uint32_t>(at+0x18,rd<uint32_t>(rsp+0x20));wr<uint32_t>(at+0x1c,rd<uint32_t>(rsp+0x28));
    wr<uint32_t>(at+0x20,flags);
    windowMessage(handle,0x46,0,at); // WM_WINDOWPOSCHANGING may rewrite the actual request.
    if(rd<uint64_t>(at)!=handle||rd<uint32_t>(at+0x20)!=3||
       (rd<uint64_t>(at+8)!=uint64_t(-1)&&rd<uint64_t>(at+8)!=uint64_t(-2)))
        fatal("boot: unported position callback request rewrite");
    window=windowOf(handle);if(!window)return 0;
    const bool topmost=rd<uint64_t>(at+8)==uint64_t(-1),changed=bool(window->extended&8)!=topmost;
    gWindowInvoke([&]{window->platform->topmost(topmost);});
    window->extended=(window->extended&~8u)|(topmost?8u:0u);
    if(changed){
        std::array<uint32_t,4> outer{};hostGetWindowRect(handle,(uint64_t)outer.data());
        wr<uint32_t>(at+0x10,outer[0]);wr<uint32_t>(at+0x14,outer[1]);
        wr<uint32_t>(at+0x18,outer[2]-outer[0]);wr<uint32_t>(at+0x1c,outer[3]-outer[1]);
        wr<uint32_t>(at+0x20,flags|0x1800); // Native no-client-move/no-client-size flags.
        windowMessage(handle,0x47,0,at);
    }
    return 1;
}
uint64_t hostGetWindowDpiAwarenessContext(uint64_t handle) {return windowOf(handle)?18:0;}
uint64_t hostGetWindowDpiHostingBehavior(uint64_t handle) {return windowOf(handle)?0:uint64_t(-1);}
uint64_t hostDestroyWindow(uint64_t handle) {
    if(!windowOf(handle))return 0;
    windowMessage(handle,2,0,0);windowMessage(handle,0x82,0,0);releaseWindow(handle);return 1;
}
uint64_t hostEnableNonClientDpiScaling(uint64_t handle) {
    if(!windowOf(handle))return 0;
    hostSetLastError(120);return 0; // Reference user32 on PER_MONITOR_V2 windows, window-create probe.
}
uint64_t geometryParameter(int32_t first,int32_t second) {
    // Native MAKELONG is a signed LONG before widening to LPARAM. Preserve the
    // high32 sign for negative client origins, not merely the low16 coordinates.
    return uint64_t(int64_t(int32_t((uint32_t(first)&0xffffu)|(uint32_t(second)<<16))));
}
void windowGeometry(uint64_t handle,bool size) {
    auto* window=windowOf(handle);if(!window)return;
    WindowRect client{};std::array<int,2> origin{};
    gWindowInvoke([&]{client=window->platform->rectangle();origin=window->platform->clientToScreen(0,0);});
    if(size){
        if(window->style&0x21000000)fatal("boot: minimized/maximized geometry notification remains required");
        windowMessage(handle,5,0,geometryParameter(client.width,client.height));
    }else windowMessage(handle,3,0,geometryParameter(origin[0],origin[1]));
}
uint64_t hostDefWindowProcW(uint64_t handle,uint64_t message,uint64_t wparam,uint64_t lparam) {
    if(!windowOf(handle))return 0;
    switch(uint32_t(message)) {
    case 0x81:return 1; // WM_NCCREATE accepts the construction.
    case 0x1:case 0x2:case 0x82:return 0; // WM_CREATE / WM_DESTROY / WM_NCDESTROY.
    case 0x3:case 0x5:return 0; // Original user32 --window-geometry WM_MOVE/WM_SIZE defaults.
    case 0x18: // Original --window-create: explicit show notification has no default mutation.
        if(wparam!=1||lparam)fatal("boot: other default show causes remain required");
        return 0;
    case 0x7f: // WM_GETICON reads a per-window icon, not the registered class icon.
        if(wparam>1||lparam)fatal("boot: other default icon requests remain required");
        return 0; // No WM_SETICON has occurred; the actual class icon is retained separately.
    case 0x30f: // WM_QUERYNEWPALETTE, native class has no logical palette.
        if(wparam||lparam)fatal("boot: other palette query parameters remain required");
        return 0;
    case 0x129: // WM_QUERYUISTATE, before any UI-state mutation.
        if(wparam||lparam)fatal("boot: other UI-state query parameters remain required");
        return 0;
    case 0xf: { // WM_PAINT: no GDI/window substitute; actual device/window backend is required.
        if(wparam||lparam)fatal("boot: unported default paint parameters");
        if(!gWindowPaint)fatal("boot: actual native window paint service is not bound");
        auto* window=windowOf(handle);
        gWindowInvoke([&]{gWindowPaint(*window->platform,0);});
        window->paintPending=false;return 0;
    }
    case 0x46: // Native unchanged geometry request.
        if((rd<uint32_t>(lparam+0x20)&3)!=3)fatal("boot: unported position default geometry change");
        return 0;
    case 0x47: { // Original user32: client-change bits, not SWP_NOMOVE/NOSIZE.
        const auto flags=rd<uint32_t>(lparam+0x20);
        if(!(flags&0x1000))windowGeometry(handle,false);
        if(!(flags&0x800))windowGeometry(handle,true);
        return 0;
    }
    case 0x83: { // WM_NCCALCSIZE: retain actual platform client bounds inside the outer rectangle.
        if(wparam)fatal("boot: unported NCCALCSIZE extended request");
        auto& window=*windowOf(handle);WindowBorders borders{};
        gWindowInvoke([&]{borders=window.platform->borders();});
        wr<uint32_t>(lparam,rd<uint32_t>(lparam)+uint32_t(borders.left));
        wr<uint32_t>(lparam+4,rd<uint32_t>(lparam+4)+uint32_t(borders.top));
        wr<uint32_t>(lparam+8,rd<uint32_t>(lparam+8)-uint32_t(borders.right));
        wr<uint32_t>(lparam+12,rd<uint32_t>(lparam+12)-uint32_t(borders.bottom));return 0;
    }
    case 0x24: { // WM_GETMINMAXINFO: native119x34 minimum, actual display maximum/tracking extent.
        WindowDisplay display{};gWindowInvoke([&]{display=windowOf(handle)->platform->display();});
        wr<int32_t>(lparam+8,display.bounds.width);wr<int32_t>(lparam+12,display.bounds.height);
        wr<int32_t>(lparam+16,0);wr<int32_t>(lparam+20,0);
        wr<int32_t>(lparam+24,119);wr<int32_t>(lparam+28,34);
        wr<uint32_t>(lparam+32,uint32_t(display.bounds.width)+12);
        wr<uint32_t>(lparam+36,uint32_t(display.bounds.height)+12);return 0;
    }
    default:fatal("boot: unported default window message "+std::to_string(uint32_t(message)));
    }
}
uint64_t hostCreateWindowExW(uint64_t extended,uint64_t className,uint64_t title,uint64_t style,uint64_t rsp) {
    if(!gWindowVideo||!gWindowInvoke)fatal("boot: window video/executor service is not bound");
    if(className<=0xffff||!title)fatal("boot: unported window class atom/title request");
    std::u16string name;
    for(unsigned i=0;;++i){const auto ch=rd<uint16_t>(className+2*i);if(!ch)break;name.push_back(char16_t(ch));}
    const auto found=gWindowClasses.find(name);
    if(found==gWindowClasses.end()){hostSetLastError(1407);return 0;}
    const int32_t x=rd<int32_t>(rsp+0x20),y=rd<int32_t>(rsp+0x28);
    const int32_t width=rd<int32_t>(rsp+0x30),height=rd<int32_t>(rsp+0x38);
    const auto parent=rd<uint64_t>(rsp+0x40),menu=rd<uint64_t>(rsp+0x48);
    const auto module=rd<uint64_t>(rsp+0x50),parameter=rd<uint64_t>(rsp+0x58);
    if(parent||menu||parameter||(module&&module!=G(0))||width<=0||height<=0||
       (uint32_t(extended)&~0x100u)||(uint32_t(style)&0x40000000))
        fatal("boot: unported child/default-size window creation");
    const auto& definition=found->second;
    const uint32_t requested=uint32_t(style),ex=uint32_t(extended)|((requested&0xc00000)?0x100:0);
    auto window=std::make_unique<NativeWindow>();
    window->procedure=definition.procedure;window->parent=parent;window->module=module?module:definition.module;
    window->style=requested|0x4000000;window->extended=ex;
    uint64_t handle=0;
    gWindowInvoke([&]{
        WindowSpec spec{wideString(title),width,height,x,y,true,!(requested&0x80000000),bool(requested&0x40000),bool(ex&8)};
        auto created=std::make_unique<PlatformWindow>(spec);
        created->icon(gWindowIcon->rgba,int(gWindowIcon->width),int(gWindowIcon->height),int(gWindowIcon->width*4));
        handle=reinterpret_cast<uint64_t>(created->handle());window->platform=std::move(created);
    });
    if(!handle||gWindows.contains(handle))fatal("boot: actual window identity collision");
    gWindows.emplace(handle,std::move(window));
    try {
        alignas(16)std::array<uint8_t,80> create{};
        const auto cs=(uint64_t)create.data();
        wr<uint64_t>(cs,parameter);wr<uint64_t>(cs+8,module?module:definition.module);
        wr<uint64_t>(cs+16,menu);wr<uint64_t>(cs+24,parent);
        wr<int32_t>(cs+32,height);wr<int32_t>(cs+36,width);wr<int32_t>(cs+40,y);wr<int32_t>(cs+44,x);
        wr<uint32_t>(cs+48,requested);wr<uint64_t>(cs+56,title);wr<uint64_t>(cs+64,className);wr<uint32_t>(cs+72,ex);
        if(requested&0x40000){alignas(16)std::array<uint8_t,40> minmax{};
            hostDefWindowProcW(handle,0x24,0,(uint64_t)minmax.data());windowMessage(handle,0x24,0,(uint64_t)minmax.data());}
        bool accepted=windowMessage(handle,0x81,0,cs)!=0;
        if(accepted){alignas(16)std::array<uint8_t,16> rect{};hostGetWindowRect(handle,(uint64_t)rect.data());
            windowMessage(handle,0x83,0,(uint64_t)rect.data());accepted=windowMessage(handle,1,0,cs)!=uint64_t(-1);}
        if(!accepted){windowMessage(handle,0x82,0,0);releaseWindow(handle);hostSetLastError(1400);return 0;}
        // Native creation without WS_THICKFRAME delivers Size then Move before
        // showing the window. Later WINDOWPOSCHANGED defaults have a different order.
        if(!(requested&0x40000)){windowGeometry(handle,true);windowGeometry(handle,false);}
        if(requested&0x10000000){
            windowMessage(handle,0x18,1,0); // Native Show callback precedes the physical show request.
            gWindowInvoke([&]{gWindows.at(handle)->platform->show();});
            if(requested&0x40000){windowGeometry(handle,true);windowGeometry(handle,false);}
        }
        hostSetLastError(0);return handle;
    }catch(...){releaseWindow(handle);throw;}
}
// Wine user32 CPU contracts around1f42dd0, wine_probe --window-dpi/--window-metadata.
uint64_t hostGetDpiAwarenessContextForProcess(uint64_t process) {
    if(process||!gProcessDpiSet)fatal("boot: unmeasured process DPI query");
    return 34; // Native encoded PER_MONITOR_AWARE_V2 context; equal to pseudo-handle -4.
}
uint64_t hostAreDpiAwarenessContextsEqual(uint64_t first,uint64_t second) {
    if(first!=34||!(second==0||second==34||second>=uint64_t(-5)))
        fatal("boot: unmeasured DPI context comparison");
    return second==34||second==uint64_t(-4);
}
uint64_t hostSetThreadDpiHostingBehavior(uint64_t behavior) {
    const uint32_t value=uint32_t(behavior);
    if(value!=0&&value!=1&&value!=0xffffffff)fatal("boot: unmeasured DPI hosting behavior");
    // Reference user32 returns DEFAULT0 on every request, including invalid-1;
    // a real new worker and its parent both retain this result and LastError.
    return 0;
}
uint64_t hostAdjustWindowRectExForDpi(uint64_t rect,uint64_t style,uint64_t menu,uint64_t extended,uint64_t rsp) {
    constexpr uint32_t styles[]={0,0xcf0000,0x80000000,0x40000000,0x10000000,0x20000000,
        0x01000000,0xffffffff,0x10cf0000,0x90000000,0x96000000,
        0x4ca0000,0x4cb0000,0x4ce0000,0x4cf0000,0x5ca0000,0x5cb0000,0x5ce0000,0x5cf0000,0x14ca0000,0x14cb0000,0x14ce0000,0x14cf0000,0x15ca0000,0x15cb0000,0x15ce0000,0x15cf0000};
    const uint32_t s=uint32_t(style),ex=uint32_t(extended),dpi=rd<uint32_t>(rsp+0x20);
    if(!rect||uint32_t(menu)||std::find(std::begin(styles),std::end(styles),s)==std::end(styles)||
        (ex!=0&&ex!=0x40000&&ex!=0xffffffff)||(dpi!=96&&dpi!=144&&dpi!=192))
        fatal("boot: unmeasured window rectangle request");
    uint32_t border=0,caption=0;
    if(ex==0xffffffff&&(s==0x80000000||s==0x90000000||s==0x96000000))border=5;
    if(ex==0xffffffff&&s==0xffffffff){
        const unsigned index=(dpi-96)/48;
        constexpr uint32_t borders[]={6,7,7},captions[]={18,27,35};
        border=borders[index];caption=captions[index];
    }
    // Native unsigned LONG additions retain wrapped coordinates without C++ signed overflow.
    wr<uint32_t>(rect,rd<uint32_t>(rect)-border);
    wr<uint32_t>(rect+4,rd<uint32_t>(rect+4)-border-caption);
    wr<uint32_t>(rect+8,rd<uint32_t>(rect+8)+border);
    wr<uint32_t>(rect+12,rd<uint32_t>(rect+12)+border);
    return 1;
}
uint64_t hostGetSystemMetricsForDpi(uint64_t metric,uint64_t dpi) {
    if((uint32_t(metric)!=59&&uint32_t(metric)!=60)||(uint32_t(dpi)!=96&&uint32_t(dpi)!=144&&uint32_t(dpi)!=192))
        fatal("boot: unmeasured DPI system metric");
    if(!gWindowVideo||!gWindowInvoke)fatal("boot: window video/executor service is not bound");
    uint64_t dimension=0;
    gWindowInvoke([&]{
        const auto displays=gWindowVideo->displays();
        if(displays.empty())fatal("boot: no actual display for window metric");
        dimension=uint32_t(uint32_t(metric)==59?displays.front().bounds.width:displays.front().bounds.height);
    });
    return uint32_t(dimension+12); // Native MAXTRACK dimensions include12 at96/144/192 DPI.
}
uint64_t hostLoadCursorA(uint64_t module,uint64_t resource) {
    if(module||resource!=32512)fatal("boot: unmeasured LoadCursorA request");
    if(!gWindowVideo||!gWindowInvoke)fatal("boot: window video/executor service is not bound");
    gWindowInvoke([]{gWindowCursor=reinterpret_cast<uint64_t>(gWindowVideo->defaultCursor());});
    return gWindowCursor;
}
uint64_t hostGetStockObject(uint64_t index) {
    if(static_cast<uint32_t>(index)!=4)fatal("boot: unmeasured stock window brush");
    return reinterpret_cast<uint64_t>(gBlackBrush);
}
// LoadIconA(GTA module,32512): installed group at native32px, shared identity and LastError0.
uint64_t hostLoadIconA(uint64_t module,uint64_t resource) {
    if(module!=G(0)||resource!=32512)fatal("boot: unmeasured LoadIconA request");
    if(!gWindowIcon){
        gWindowIcon=std::make_unique<WindowIcon>(loadWindowIcon(gGameDir.string()));
        hostSetLastError(0);
    }
    return reinterpret_cast<uint64_t>(gWindowIcon.get());
}
// RegisterClassW retains the native72-byte definition for later real window creation.
uint64_t hostRegisterClassW(uint64_t definition) {
    if(rd<uint32_t>(definition)!=8||rd<uint64_t>(definition+8)<G(0)||rd<uint64_t>(definition+8)-G(0)>UINT32_MAX||
       rd<uint32_t>(definition+16)||rd<uint32_t>(definition+20)||rd<uint64_t>(definition+24)!=G(0)||
       rd<uint64_t>(definition+32)!=reinterpret_cast<uint64_t>(gWindowIcon.get())||
       !gWindowCursor||rd<uint64_t>(definition+40)!=gWindowCursor||
       rd<uint64_t>(definition+48)!=reinterpret_cast<uint64_t>(gBlackBrush)||rd<uint64_t>(definition+56))
        fatal("boot: unmeasured window class definition");
    std::u16string name;const uint64_t text=rd<uint64_t>(definition+64);
    if(!text)fatal("boot: window class has no name");
    for(unsigned i=0;;++i){const auto ch=rd<uint16_t>(text+2*i);if(!ch)break;name.push_back(char16_t(ch));}
    if(gWindowClasses.contains(name)){hostSetLastError(1410);return 0;}
    const uint16_t atom=uint16_t(0xc000+gWindowClasses.size());
    if(!atom)fatal("boot: window class atom exhausted");
    gWindowClasses.emplace(name,WindowClass{8,rd<uint64_t>(definition+8),G(0),reinterpret_cast<uint64_t>(gWindowIcon.get()),
        gWindowCursor,reinterpret_cast<uint64_t>(gBlackBrush),name,atom});
    return atom;
}
uint64_t hostGetModuleHandleA(uint64_t name) { return name ? moduleNamed(readString(name)).base : G(0); }
uint64_t hostGetModuleHandleW(uint64_t name) { return name ? moduleNamed(wideString(name)).base : G(0); }
uint64_t hostLoadLibraryA(uint64_t name) { return moduleNamed(readString(name)).base; }
uint64_t hostLoadLibraryW(uint64_t name) { return moduleNamed(wideString(name)).base; }
// Native GE-Proton11-3 --driver-libs: absent drvstore/devobj return126; the five loads leave203.
uint64_t hostLoadLibraryExW(uint64_t name, uint64_t file, uint64_t flags) {
    if (file || (static_cast<uint32_t>(flags) != 0 && static_cast<uint32_t>(flags) != 0x800))
        fatal("boot: unmeasured LoadLibraryExW flags or file handle");
    const std::string n = wideString(name);
    if (sameName(n, "drvstore.dll") || sameName(n, "devobj.dll")) {
        hostSetLastError(126);
        return 0;
    }
    if (!sameName(n, "msasn1.dll") && !sameName(n, "cryptnet.dll") &&
        !sameName(n, "wldp.dll") && !sameName(n, "cryptbase.dll") && !sameName(n, "nvapi64.dll"))
        fatal("boot: unmeasured LoadLibraryExW module " + n);
    const uint64_t module = moduleNamed(n).base;
    hostSetLastError(203);
    return module;
}
uint64_t hostFreeLibrary(uint64_t module) {
    for (const Module& m : kModules)
        if (m.base == module) {
            if (sameName(m.name, "nvapi64.dll")) hostSetLastError(6);  // native DLL detach, driver-libs probe
            return 1;
        }
    fatal("boot: FreeLibrary of an unknown module");
}
uint64_t procAddress(const Module& module, const std::string& name) {
    for (const ProcAddress& p : module.exports)
        if (name == p.name) return p.address;
    fatal("boot: no export " + name + " in " + module.name);
}
uint64_t hostGetProcAddress(uint64_t module, uint64_t name) {
    for (const Module& m : kModules)
        if (m.base == module) {
            const uint64_t address = procAddress(m, readString(name));
            if (!address) hostSetLastError(127);  // native GetProcAddress: ERROR_PROC_NOT_FOUND
            return address;
        }
    fatal("boot: GetProcAddress in an unknown module");
}
void checkTarget(uint64_t target, const char* module, const char* name) {
    if (target != procAddress(moduleNamed(module), name)) fatal(std::string("boot: call meant for ") + name);
}
void hostCheckProcessQueryTarget(uint64_t target) {
    if(target!=procAddress(moduleNamed("ntdll.dll"),"NtQueryInformationProcess"))
        throw std::invalid_argument("boot: export callback requires NtQueryInformationProcess identity");
}
// 23a6630 private IDs: DXVK-NVAPI0.9.2 reports three absent; Initialize resolves to DLL RVA43e80.
uint64_t hostNvQueryInterface(uint64_t target, uint64_t id) {
    checkTarget(target, "nvapi64.dll", "nvapi_QueryInterface");
    switch (static_cast<uint32_t>(id)) {
        case 0xad298d3f: case 0x33c7358c: case 0x593e8644: return 0;
        case 0x0150e828: return moduleNamed("nvapi64.dll").base + 0x43e80;
        case 0x2926aaad: return moduleNamed("nvapi64.dll").base + 0x46460;
        case 0x9abdd40d: return moduleNamed("nvapi64.dll").base + 0x35180;
        case 0xe5ac921f: return moduleNamed("nvapi64.dll").base + 0x356b0;
        case 0x34ef9506: return moduleNamed("nvapi64.dll").base + 0x429f0;
        case 0xceee8e9f: return moduleNamed("nvapi64.dll").base + 0x39dc0;
        case 0xc7026a87: return moduleNamed("nvapi64.dll").base + 0x3a7d0;
        case 0x46fbeb03: return moduleNamed("nvapi64.dll").base + 0x3ca50;
        case 0x5a04b644: return moduleNamed("nvapi64.dll").base + 0x3f010;
        case 0xdcb616c3: return moduleNamed("nvapi64.dll").base + 0x36500;
        default: fatal("boot: unmeasured NVAPI query " + std::to_string(id));
    }
}
bool gNvapiInitialized = false;
// Wine probe with GTA's Proton/display setup: success0, first lastError122, later calls preserve error.
uint64_t hostNvInitialize(uint64_t target) {
    if (target != moduleNamed("nvapi64.dll").base + 0x43e80) fatal("boot: call meant for NvAPI_Initialize");
    if (!gNvapiInitialized) hostSetLastError(122);
    gNvapiInitialized = true;
    return 0;
}
// Native SYS_GetDriverAndBranchVersion: writes version and string through its NUL, leaves the tail/error.
uint64_t hostNvDriverVersion(uint64_t target, uint64_t version, uint64_t branch) {
    if (target != moduleNamed("nvapi64.dll").base + 0x46460 || !gNvapiInitialized)
        fatal("boot: invalid NvAPI_SYS_GetDriverAndBranchVersion call");
    wr<uint32_t>(version, 61571);
    constexpr char kBranch[] = "r61050_v0.9.2";
    for (size_t k = 0; k < sizeof kBranch; ++k) wr<uint8_t>(branch + k, kBranch[k]);
    return 0;
}
// Driver objects are opaque identities; the native display probe has one display and one physical GPU.
constexpr uint64_t kNvGpuHandle = 0x4e56475000000001ull, kNvDisplayHandle = 0x4e56445300000001ull;
uint64_t hostNvEnumDisplay(uint64_t target, uint64_t index, uint64_t output) {
    if (target != moduleNamed("nvapi64.dll").base + 0x35180 || !gNvapiInitialized || !output)
        fatal("boot: invalid NvAPI_EnumNvidiaDisplayHandle call");
    if (static_cast<uint32_t>(index)) return static_cast<uint32_t>(-7);  // untouched output/error, incl UINT_MAX
    wr<uint64_t>(output, kNvDisplayHandle);
    return 0;
}
uint64_t hostNvEnumPhysical(uint64_t target, uint64_t handles, uint64_t count) {
    if (target != moduleNamed("nvapi64.dll").base + 0x356b0 || !gNvapiInitialized || !handles || !count)
        fatal("boot: invalid NvAPI_EnumPhysicalGPUs call");
    wr<uint64_t>(handles, kNvGpuHandle);
    wr<uint32_t>(count, 1);  // the remaining63 slots are untouched
    return 0;
}
uint64_t hostNvPhysicalFromDisplay(uint64_t target, uint64_t display, uint64_t handles, uint64_t count) {
    if (target != moduleNamed("nvapi64.dll").base + 0x429f0 || display != kNvDisplayHandle)
        fatal("boot: invalid NvAPI_GetPhysicalGPUsFromDisplay call");
    return hostNvEnumPhysical(moduleNamed("nvapi64.dll").base + 0x356b0, handles, count);
}
// wine_probe --nvapi: GPU metadata on the installed DXVK-NVAPI driver. Failed queries leave all output bytes.
void checkNvGpu(uint64_t target, uint64_t rva, uint64_t gpu, uint64_t output) {
    if (target != moduleNamed("nvapi64.dll").base + rva || !gNvapiInitialized || gpu != kNvGpuHandle || !output)
        fatal("boot: invalid NVIDIA physical GPU query");
}
uint64_t hostNvFullName(uint64_t target, uint64_t gpu, uint64_t output) {
    checkNvGpu(target, 0x39dc0, gpu, output);
    constexpr char kName[] = "NVIDIA GeForce RTX 5090";
    for (size_t k = 0; k < sizeof kName; ++k) wr<uint8_t>(output + k, kName[k]);
    return 0;
}
uint64_t hostNvGpuScalar(uint64_t target, uint64_t gpu, uint64_t output, uint64_t rva) {
    checkNvGpu(target, rva, gpu, output);
    if (rva == 0x3a7d0) return static_cast<uint32_t>(-3);  // GPU_GetGpuCoreCount: NOT_SUPPORTED
    if (rva != 0x3ca50 && rva != 0x3f010) fatal("boot: unmeasured NVIDIA GPU scalar query");
    wr<uint32_t>(output, 33389568);  // physical/virtual framebuffer size, KiB
    return 0;
}
uint64_t hostNvClocks(uint64_t target, uint64_t gpu, uint64_t output) {
    checkNvGpu(target, 0x36500, gpu, output);
    // 1ecbe05 supplies NV_GPU_CLOCK_FREQUENCIES_V2, clockType=boost; native driver leaves the whole264B.
    if (rd<uint32_t>(output) != 0x20108 || rd<uint32_t>(output + 4) != 2)
        fatal("boot: unmeasured NVIDIA clock query version/type");
    return static_cast<uint32_t>(-104);
}
constexpr const char* kInterfaceNames[]={
        "\\\\?\\PCI#VEN_10DE&DEV_2503&SUBSYS_00000000&REV_00#00000000#{1ca05180-a699-450a-9a0c-de4fbe3ddd89}",
        "\\\\?\\PCI#VEN_10DE&DEV_2B85&SUBSYS_00000000&REV_00#00000001#{1ca05180-a699-450a-9a0c-de4fbe3ddd89}",
};
// 1ecc14d/1ecc1a5 adapter GUID271a718: Wine CM list probe, two physical PCI interface names.
void checkInterfaceQuery(uint64_t guid, uint64_t device, uint64_t flags) {
    constexpr uint8_t kGuid[]={0x80,0x51,0xa0,0x1c,0x99,0xa6,0x0a,0x45,0x9a,0x0c,0xde,0x4f,0xbe,0x3d,0xdd,0x89};
    if (!guid || device || flags) fatal("boot: unmeasured CM device interface query");
    for (size_t k=0;k<sizeof kGuid;++k)
        if (rd<uint8_t>(guid+k)!=kGuid[k]) fatal("boot: unmeasured CM device interface class");
}
uint64_t hostCmInterfaceSize(uint64_t size, uint64_t guid, uint64_t device, uint64_t flags) {
    checkInterfaceQuery(guid,device,flags);
    if (!size) fatal("boot: invalid CM interface size output");
    wr<uint32_t>(size,195);
    return 0;
}
uint64_t hostCmInterfaceList(uint64_t guid, uint64_t device, uint64_t output, uint64_t capacity, uint64_t rsp) {
    checkInterfaceQuery(guid,device,rd<uint32_t>(rsp+0x20));
    if (!output) fatal("boot: invalid CM interface list output");
    capacity=static_cast<uint32_t>(capacity);
    if (capacity>32768) fatal("boot: unmeasured CM interface list capacity");
    // Native clears the requested capacity first, then writes only whole names;194 succeeds without the extra NUL.
    for (uint64_t k=0;k<capacity;++k) wr<uint16_t>(output+2*k,0);

    uint64_t used=0;
    for (const char* name:kInterfaceNames) {
        const uint64_t n=std::strlen(name)+1;
        if (used+n>capacity) return 26;  // CR_BUFFER_SMALL, completed earlier names remain
        for (uint64_t k=0;k<n;++k) wr<uint16_t>(output+2*(used+k),static_cast<uint8_t>(name[k]));
        used+=n;
    }
    return 0;
}
// Native GDI thunk probes: open assigns a handle/LUID, adapter-info70 writes7, types15/62/63 are NOT_IMPLEMENTED.
// Opaque host handle identities; native handle numbers depend on earlier DXGI allocations.
uint32_t gNextGdiAdapter=0x40000000;
std::map<uint32_t,unsigned> gGdiAdapters;
uint64_t hostGdiOpenAdapter(uint64_t target, uint64_t desc) {
    checkTarget(target,"gdi32.dll","D3DKMTOpenAdapterFromDeviceName");
    const std::string name=wideString(rd<uint64_t>(desc));
    unsigned index=0;
    while(index<std::size(kInterfaceNames) && name!=kInterfaceNames[index])++index;
    if(index==std::size(kInterfaceNames))fatal("boot: unmeasured GDI device name");
    const uint32_t handle=gNextGdiAdapter;
    gNextGdiAdapter+=0x40;
    gGdiAdapters.emplace(handle,index);
    wr<uint32_t>(desc+8,handle);
    wr<uint32_t>(desc+12,0x3f2+index);  // same RTX5090 LUID3f3 as native IDXGIAdapter4::GetDesc3
    wr<uint32_t>(desc+16,0);
    return 0;
}
uint64_t hostGdiQueryAdapter(uint64_t target, uint64_t desc) {
    checkTarget(target,"gdi32.dll","D3DKMTQueryAdapterInfo");
    if(!gGdiAdapters.count(rd<uint32_t>(desc)))fatal("boot: unknown GDI adapter query");
    const uint32_t type=rd<uint32_t>(desc+4),size=rd<uint32_t>(desc+16);
    const uint64_t output=rd<uint64_t>(desc+8);
    if(!output)fatal("boot: invalid GDI query output");
    if(type==70 && size==4) { wr<uint32_t>(output,7); return 0; }
    if((type==15 && size==4)||(type==63 && size==40)||(type==62 && size==64)) return 0xc0000002;
    fatal("boot: unmeasured GDI adapter query");
}
uint64_t hostGdiCloseAdapter(uint64_t target, uint64_t desc) {
    checkTarget(target,"gdi32.dll","D3DKMTCloseAdapter");
    if(!gGdiAdapters.erase(rd<uint32_t>(desc)))fatal("boot: unknown GDI adapter close");
    return 0;  // input handle and LastError untouched
}
// Native QueryStatistics0 on either adapter LUID reports success but writes none of the824-byte request/result.
uint64_t hostGdiStatistics(uint64_t target, uint64_t desc) {
    checkTarget(target,"gdi32.dll","D3DKMTQueryStatistics");
    const uint64_t luid=rd<uint64_t>(desc+4);
    if(rd<uint32_t>(desc)!=0 || (luid!=0x3f2 && luid!=0x3f3))
        fatal("boot: unmeasured GDI adapter statistics");
    return 0;
}
// 146ab0 chooses the Streamline proxies after 781ab0 has resolved them; the host graphics
// service owns the COM call for either export. No Streamline code is executed by the engine.
void checkGraphicsTarget(uint64_t target, const char* module, const char* name) {
    if (target == procAddress(moduleNamed(module), name) ||
        target == procAddress(moduleNamed("sl.interposer.dll"), name)) return;
    fatal(std::string("boot: graphics call meant for ") + name);
}
// UuidCreate(uuid) as Wine's rpcrt4: random bytes, then the version 4 and RFC 4122 variant bits
uint64_t hostUuidCreate(uint64_t target, uint64_t uuid) {
    checkTarget(target, "rpcrt4.dll", "UuidCreate");
    hostGenRandom(uuid, 16);
    wr<uint16_t>(uuid + 6, static_cast<uint16_t>((rd<uint16_t>(uuid + 6) & 0x0fff) | 0x4000));
    wr<uint8_t>(uuid + 8, static_cast<uint8_t>((rd<uint8_t>(uuid + 8) & 0x3f) | 0x80));
    return 0;
}
// SetUnhandledExceptionFilter and ucrtbase's _set_invalid_parameter_handler and _set_purecall_handler return the
// handler set before (none at the start)
uint64_t gExceptionFilter = 0, gInvalidParameterHandler = 0, gPurecallHandler = 0;
uint64_t hostSetUnhandledExceptionFilter(uint64_t filter) { return std::exchange(gExceptionFilter, filter); }
uint64_t hostSetInvalidParameterHandler(uint64_t handler) { return std::exchange(gInvalidParameterHandler, handler); }
uint64_t hostSetPurecallHandler(uint64_t handler) { return std::exchange(gPurecallHandler, handler); }
// GetLogicalProcessorInformation(buffer, length) as Wine builds it on the reference machine (a Ryzen 9 9950X3D: 16
// cores of 2 threads, CPUs c and c + 16; 96 MB of L3 on cores 0-7, 32 MB on 8-15). SYSTEM_LOGICAL_PROCESSOR_INFORMATION
// {mask, relationship, 16-byte union}: the package, per core the core (Wine leaves its index in the union's second
// qword), L1d, L1i and L2, each L3 after its first core, then the NUMA node.
std::vector<uint8_t> logicalProcessors() {
    std::vector<uint8_t> b;
    auto entry = [&](uint64_t mask, uint32_t relationship, uint64_t u0, uint64_t u1) {
        for (const uint64_t v : {mask, uint64_t{relationship}, u0, u1})
            for (int k = 0; k < 8; ++k) b.push_back(static_cast<uint8_t>(v >> 8 * k));
    };
    auto cache = [](uint64_t level, uint64_t associativity, uint64_t size) {
        return level | associativity << 8 | 64 << 16 | size << 32;
    };
    constexpr uint32_t kCore = 0, kNumaNode = 1, kCache = 2, kPackage = 3, kUnified = 0, kInstruction = 1, kData = 2;
    entry(0xffffffff, kPackage, 0, 0);
    for (uint64_t c = 0; c < 16; ++c) {
        const uint64_t mask = 1ull << c | 1ull << (c + 16);
        entry(mask, kCore, 0, c);
        entry(mask, kCache, cache(1, 12, 0xc000), kData);
        entry(mask, kCache, cache(1, 8, 0x8000), kInstruction);
        entry(mask, kCache, cache(2, 16, 0x100000), kUnified);
        if (c == 0) entry(0x00ff00ff, kCache, cache(3, 16, 0x6000000), kUnified);
        if (c == 8) entry(0xff00ff00, kCache, cache(3, 16, 0x2000000), kUnified);
    }
    entry(0xffffffff, kNumaNode, 0, 0);
    return b;
}
uint64_t hostGetLogicalProcessorInformation(uint64_t target, uint64_t buffer, uint64_t length) {
    checkTarget(target, "kernel32.dll", "GetLogicalProcessorInformation");
    const std::vector<uint8_t> b = logicalProcessors();
    const uint32_t room = rd<uint32_t>(length);
    wr<uint32_t>(length, static_cast<uint32_t>(b.size()));
    if (room < b.size()) {
        gLastError = 122;
        return 0;
    }
    for (size_t k = 0; k < b.size(); ++k) wr<uint8_t>(buffer + k, b[k]);
    return 1;
}

// GTA's adapter query 0x1ecd390 through DXVK's dxgi and vkd3d-proton's d3d12 as on the reference (one RTX 5090),
// from engine/tools/boot/d3d_probe.c run as gta/harness/run-gta5.sh runs GTA; the answers fill GTA's adapter table
// 0x2e89660 byte for byte as in the reference's memory dumps. GTA reads each method pointer from the object's
// vtable before each call; supported methods use opaque translated-dispatch tokens, other slots stay zero.
enum class ComObject { Factory, Adapter, Device, Output, Resource, Queue, Allocator, CommandList, Fence, Count };
struct ComState { ComObject kind; uint32_t refs; };
std::map<uint64_t, ComState> gComObjects;
uint64_t gGraphicsDevice = 0;  // vkd3d shares a live device across repeated creates for the one measured adapter.
uint64_t comObject(ComObject kind) {
    // Opaque translated-dispatch tokens, never executable addresses. Reserve every Device6 slot.
    static uint64_t tables[static_cast<unsigned>(ComObject::Count)]{};
    auto& vtable = tables[static_cast<unsigned>(kind)];
    if (!vtable) {
        vtable = hostAlloc(0x300, 16);
        std::memset(reinterpret_cast<void*>(vtable), 0, 0x300);
        wr<uint64_t>(vtable+8, G(0x8000010));
        wr<uint64_t>(vtable+16, G(0x8000020));
        if (kind == ComObject::Device) {
            wr<uint64_t>(vtable, G(0x8000090));
            wr<uint64_t>(vtable+0xd8, G(0x8000080));
            wr<uint64_t>(vtable+0x40, G(0x80000a0));
            wr<uint64_t>(vtable+0x48, G(0x80000b0));
            wr<uint64_t>(vtable+0x60, G(0x80000c0));
            wr<uint64_t>(vtable+0x120, G(0x80000d0));
        } else if (kind == ComObject::Resource) {
            wr<uint64_t>(vtable, G(0x8000000));
            wr<uint64_t>(vtable+0x38, G(0x8000030));
            wr<uint64_t>(vtable+0x40, G(0x8000040));
            wr<uint64_t>(vtable+0x48, G(0x8000050));
            wr<uint64_t>(vtable+0x58, G(0x8000060));
            wr<uint64_t>(vtable+0x70, G(0x8000070));
        } else if(kind==ComObject::Queue||kind==ComObject::Allocator||kind==ComObject::CommandList||kind==ComObject::Fence) {
            wr<uint64_t>(vtable,G(0x80000e0));
            wr<uint64_t>(vtable+0x38,G(0x80000f0));
            if(kind==ComObject::Queue){
                wr<uint64_t>(vtable+0x50,G(0x8000100));
                wr<uint64_t>(vtable+0x70,G(0x8000110));
            }else if(kind==ComObject::Allocator)wr<uint64_t>(vtable+0x40,G(0x8000120));
            else if(kind==ComObject::CommandList){
                wr<uint64_t>(vtable+0x48,G(0x8000130));
                wr<uint64_t>(vtable+0x50,G(0x8000140));
                wr<uint64_t>(vtable+0x78,G(0x8000150));
                wr<uint64_t>(vtable+0xd0,G(0x8000160));
            }else{
                wr<uint64_t>(vtable+0x40,G(0x8000170));
                wr<uint64_t>(vtable+0x48,G(0x8000180));
            }
        }
    }
    const uint64_t p = hostAlloc(16, 16);
    wr<uint64_t>(p, vtable);
    gComObjects[p] = {kind, 1};
    return p;
}
void checkObject(uint64_t p, ComObject kind, const char* method) {
    const auto it = gComObjects.find(p);
    if (it == gComObjects.end() || it->second.kind != kind) fatal(std::string("boot: ") + method + " on another object");
}
void checkIid(uint64_t riid, const uint8_t (&iid)[16], const char* method) {
    for (size_t k = 0; k < sizeof iid; ++k)
        if (rd<uint8_t>(riid + k) != iid[k]) fatal(std::string("boot: ") + method + " for another interface");
}
constexpr uint32_t kEFail = 0x80004005, kDxgiErrorNotFound = 0x887a0002;
// CreateDXGIFactory2(flags, IID_IDXGIFactory7, factory)
uint64_t hostCreateDxgiFactory2(uint64_t target, uint64_t flags, uint64_t riid, uint64_t factory) {
    constexpr uint8_t kFactory7[16] = {0xed, 0x6e, 0x96, 0xa4, 0xdb, 0x76, 0xda, 0x44,
                                       0x84, 0xc1, 0xee, 0x9a, 0x7a, 0xfb, 0x20, 0xa8};
    checkGraphicsTarget(target, "dxgi.dll", "CreateDXGIFactory2");
    if (static_cast<uint32_t>(flags)) fatal("boot: CreateDXGIFactory2 flags");
    checkIid(riid, kFactory7, "CreateDXGIFactory2");
    wr<uint64_t>(factory, comObject(ComObject::Factory));
    return 0;
}
// Installed DXVK dxgi.dll vf+f0 RVA2a100 returns E_NOTIMPL without writing the cookie.
// The reference-probe confirms 80004001/deadbeef and the event remains unsignaled.
uint64_t hostRegisterAdaptersChangedEvent(uint64_t factory, uint64_t event, uint64_t cookie) {
    checkObject(factory, ComObject::Factory, "RegisterAdaptersChangedEvent");
    if (objectOf(event).kind != WaitObject::kEvent) fatal("boot: adapter registration without an event");
    (void)cookie;
    return 0x80004001;
}
// IDXGIFactory5::CheckFeatureSupport(PRESENT_ALLOW_TEARING, BOOL*, 4), measured in d3d_probe.display.out.
uint64_t hostFactoryCheckFeatureSupport(uint64_t factory, uint64_t feature, uint64_t output, uint64_t size) {
    checkObject(factory, ComObject::Factory, "FactoryCheckFeatureSupport");
    if (static_cast<uint32_t>(feature) || static_cast<uint32_t>(size) != 4)
        fatal("boot: unmeasured DXGI factory feature");
    wr<uint32_t>(output, 1);
    return 0;
}
// IDXGIFactory6::EnumAdapterByGpuPreference(index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_IDXGIAdapter4,
// [rsp+0x20] adapter)
uint64_t hostEnumAdapterByGpuPreference(uint64_t factory, uint64_t index, uint64_t preference, uint64_t riid,
                                        uint64_t rsp) {
    constexpr uint8_t kAdapter4[16] = {0xd1, 0x99, 0x8d, 0x3c, 0xbf, 0x4f, 0x81, 0x41,
                                       0xa8, 0x2c, 0xaf, 0x66, 0xbf, 0x7b, 0xd2, 0x4e};
    checkObject(factory, ComObject::Factory, "EnumAdapterByGpuPreference");
    if (static_cast<uint32_t>(preference) != 2) fatal("boot: EnumAdapterByGpuPreference preference");
    checkIid(riid, kAdapter4, "EnumAdapterByGpuPreference");
    const uint64_t adapter = rd<uint64_t>(rsp + 0x20);
    if (static_cast<uint32_t>(index)) {
        wr<uint64_t>(adapter, 0);
        return kDxgiErrorNotFound;
    }
    wr<uint64_t>(adapter, comObject(ComObject::Adapter));
    return 0;
}
// IDXGIAdapter4::GetDesc3(desc): DXGI_ADAPTER_DESC3 {Description[128], VendorId, DeviceId, SubSysId, Revision,
// DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory, AdapterLuid, Flags, preemption granularities}
void writeAdapterDescription(uint64_t desc) {
    for (uint64_t k = 0; k < 0x100; k += 8) wr<uint64_t>(desc + k, 0);
    writeWide(desc, "NVIDIA GeForce RTX 5090");
    wr<uint32_t>(desc + 0x100, 0x10de);
    wr<uint32_t>(desc + 0x104, 0x2b85);
    wr<uint32_t>(desc + 0x108, 0);
    wr<uint32_t>(desc + 0x10c, 0);
    wr<uint64_t>(desc + 0x110, 0x7f5f00000);
    wr<uint64_t>(desc + 0x118, 0);
    wr<uint64_t>(desc + 0x120, 0xbb2f36c00);
    wr<uint64_t>(desc + 0x128, 0x3f3);
}
// 781f05 uses the base DXGI_ADAPTER_DESC304, which ends before Desc1's Flags word.
uint64_t hostGetAdapterDesc(uint64_t adapter, uint64_t desc) {
    checkObject(adapter, ComObject::Adapter, "GetAdapterDesc");
    writeAdapterDescription(desc);
    return 0;
}
// 781ec0 queries the installed Streamline SDK before slInit in this boot: all ten IDs return21/no writes.
uint64_t hostSlIsFeatureSupported(uint64_t target, uint64_t feature, uint64_t info) {
    checkTarget(target, "sl.interposer.dll", "slIsFeatureSupported");
    constexpr uint8_t kAdapterInfo[16] = {0x5f, 0x31, 0x77, 0x06, 0x46, 0xa7, 0x92, 0x44,
                                         0x9f, 0x42, 0xcb, 0x61, 0x42, 0xc9, 0xc3, 0xd4};
    const uint32_t f = static_cast<uint32_t>(feature);
    if (!((f <= 5) || f == 1000 || f == 1001 || f == 1002 || f == 9999) || !info ||
        rd<uint64_t>(info) || rd<uint32_t>(info + 24) != 1 || rd<uint32_t>(info + 28) ||
        rd<uint32_t>(info + 40) != 8 || rd<uint64_t>(info + 48))
        fatal("boot: unmeasured pre-init Streamline support query");
    checkIid(info + 8, kAdapterInfo, "StreamlineAdapterInfo");
    const uint64_t luid = rd<uint64_t>(info + 32);
    if (!luid || rd<uint64_t>(luid) != 0x3f3) fatal("boot: Streamline support for another adapter");
    return 21;
}
uint64_t hostGetDesc1(uint64_t adapter, uint64_t desc) {
    checkObject(adapter, ComObject::Adapter, "GetDesc1");
    writeAdapterDescription(desc);
    wr<uint32_t>(desc + 0x130, 0);
    return 0;  // four padding bytes at134 and bytes past sizeof312 are untouched, as native.
}
uint64_t hostGetDesc3(uint64_t adapter, uint64_t desc) {
    checkObject(adapter, ComObject::Adapter, "GetDesc3");
    writeAdapterDescription(desc);
    wr<uint32_t>(desc + 0x130, 0);
    wr<uint32_t>(desc + 0x134, 0);
    wr<uint32_t>(desc + 0x138, 0);
    return 0;
}
// 147bda/147c09: native DXVK exposes one1920x1080 output; the first enumeration initializes Wine display state.
bool gOutputInitialized = false;
uint64_t hostEnumOutputs(uint64_t adapter, uint64_t index, uint64_t output) {
    checkObject(adapter, ComObject::Adapter, "EnumOutputs");
    if (!output) fatal("boot: missing output object storage");
    if (static_cast<uint32_t>(index)) { wr<uint64_t>(output, 0); return kDxgiErrorNotFound; }
    wr<uint64_t>(output, comObject(ComObject::Output));
    if (!gOutputInitialized) { gOutputInitialized = true; hostSetLastError(183); }
    return 0;
}
// 147c36: DXGI_OUTPUT_DESC. Name suffix after NUL is unspecified native stack residue (DXVK RVA1e7f0/1e880),
// normalized to zero here; the name, rectangle, attachment, rotation and opaque monitor identity are measured.
uint64_t hostGetOutputDesc(uint64_t output, uint64_t desc) {
    checkObject(output, ComObject::Output, "OutputGetDesc");
    for (uint64_t k = 0; k < 64; k += 8) wr<uint64_t>(desc + k, 0);
    writeWide(desc, "\\\\.\\DISPLAY1");
    wr<uint32_t>(desc + 64, 0);
    wr<uint32_t>(desc + 68, 0);
    wr<uint32_t>(desc + 72, 1920);
    wr<uint32_t>(desc + 76, 1080);
    wr<uint32_t>(desc + 80, 1);
    wr<uint32_t>(desc + 84, 0);
    wr<uint64_t>(desc + 88, 1);
    return 0;
}
// 146f9b/147311 query IID_IDXGIOutput6 at248f138; native aliases the same object and increments its reference.
uint64_t hostOutputQueryInterface(uint64_t output, uint64_t riid, uint64_t result) {
    constexpr uint8_t kOutput6[16] = {0xe8, 0x46, 0x83, 0x06, 0xec, 0xaa, 0x84, 0x4b,
                                      0xad, 0xd7, 0x13, 0x7f, 0x51, 0x3f, 0x77, 0xa1};
    checkObject(output, ComObject::Output, "OutputQueryInterface");
    checkIid(riid, kOutput6, "OutputQueryInterface");
    if (!result) fatal("boot: missing output interface storage");
    ++gComObjects.at(output).refs;
    wr<uint64_t>(result, output);
    return 0;
}
// 1472a1 asks MONITORINFO40 after display initialization; native full/work rectangles match, LastError preserved.
uint64_t hostGetMonitorInfoA(uint64_t monitor, uint64_t info) {
    if (!gOutputInitialized || monitor != 1 || rd<uint32_t>(info) != 40)
        fatal("boot: unmeasured monitor information request");
    constexpr uint32_t kInfo[9] = {0, 0, 1920, 1080, 0, 0, 1920, 1080, 1};
    for (uint64_t k = 0; k < std::size(kInfo); ++k) wr<uint32_t>(info + 4 + 4*k, kInfo[k]);
    return 1;
}
// 1477a9 enumerates the reference's single monitor; Wine preserves LastError and returns the callback's BOOL.
uint64_t hostEnumDisplayMonitors(uint64_t dc, uint64_t clip, uint64_t callback, uint64_t data, uint64_t rsp) {
    if (!gOutputInitialized || dc || clip || callback != G(0x147740) || !data)
        fatal("boot: unmeasured monitor enumeration request");
    const int32_t rect[4] = {0, 0, 1920, 1080};
    return runMonitorCallback(rsp - 8, 1, 0, reinterpret_cast<uint64_t>(rect), data);
}
// 1477c2 asks primary at0,0; 1ecb937 asks nearest at1,1 from mode geometry. Identity1, LastError preserved.
uint64_t hostMonitorFromPoint(uint64_t point, uint64_t flags) {
    if (!gOutputInitialized || !((point == 0 && static_cast<uint32_t>(flags) == 1) ||
                                  (point == 0x100000001 && static_cast<uint32_t>(flags) == 2)))
        fatal("boot: unmeasured monitor point " + std::to_string(point) + " flags " + std::to_string(flags));
    return 1;
}
//15b9381: native NULL HWND sets ERROR_INVALID_WINDOW_HANDLE, with primary fallback for flags1/2.
uint64_t hostMonitorFromWindow(uint64_t window, uint64_t flags) {
    if (static_cast<uint32_t>(flags) > 2) fatal("boot: unmeasured MonitorFromWindow flags");
    if(window){
        auto* actual=windowOf(window);if(!actual)fatal("boot: unmeasured dead-window monitor fallback");
        WindowDisplay selected{};std::vector<WindowDisplay> displays;
        gWindowInvoke([&]{selected=actual->platform->display();displays=gWindowVideo->displays();});
        // Native output descriptors use opaque monitor1. Bind that identity to
        // the actual sole SDL display; multiple-display selection still needs its schema.
        if(displays.size()!=1||selected.id!=displays[0].id)fatal("boot: multi-display native monitor mapping remains required");
        return 1;
    }
    hostSetLastError(1400);
    return static_cast<uint32_t>(flags) ? 1 : 0;
}
// 1ecb94f/1ecba8c effective DPI on monitor1: native shcore writes96/96, preserves guards and LastError.
uint64_t hostGetDpiForMonitor(uint64_t monitor, uint64_t type, uint64_t x, uint64_t y) {
    if (!gOutputInitialized || monitor != 1 || static_cast<uint32_t>(type) || !x || !y)
        fatal("boot: unmeasured monitor DPI request");
    wr<uint32_t>(x, 96);
    wr<uint32_t>(y, 96);
    return 0;
}
// 1ecb85b QDC_ONLY_ACTIVE_PATHS: one path/two modes on Wine's display adapter LUID3f2, not GPU LUID3f3.
uint64_t hostQueryDisplayConfig(uint64_t flags, uint64_t pathCount, uint64_t paths, uint64_t modeCount, uint64_t rsp) {
    const uint64_t modes = rd<uint64_t>(rsp + 0x20), topology = rd<uint64_t>(rsp + 0x28);
    if (!gOutputInitialized || static_cast<uint32_t>(flags) != 2 || !pathCount || !modeCount || !paths || !modes || topology)
        fatal("boot: unmeasured display-config request");
    const uint32_t capacity = rd<uint32_t>(pathCount);
    if (capacity != rd<uint32_t>(modeCount) || (capacity != 0 && capacity != 1 && capacity != 256))
        fatal("boot: unmeasured display-config capacities");
    if (!capacity) return 87;
    constexpr uint32_t kSource[9] = {1, 0, 0x3f2, 0, 1920, 1080, 4, 0, 0};
    for (uint64_t k = 0; k < std::size(kSource); ++k) wr<uint32_t>(modes + 4*k, kSource[k]);
    // Wine writes the first source mode before discovering insufficient room for the target mode.
    if (capacity == 1) return 122;
    constexpr uint32_t kTarget[16] = {2, 0, 0x3f2, 0, 0x76a7000, 0, 0x1c200, 1, 60, 1,
                                      1920, 1080, 1920, 1080, 0xff, 1};
    constexpr uint32_t kPath[18] = {0x3f2, 0, 0, 0, 1, 0x3f2, 0, 0, 1, 10, 1, 1, 60, 1, 1, 1, 1, 1};
    for (uint64_t k = 0; k < std::size(kTarget); ++k) wr<uint32_t>(modes + 64 + 4*k, kTarget[k]);
    for (uint64_t k = 0; k < std::size(kPath); ++k) wr<uint32_t>(paths + 4*k, kPath[k]);
    wr<uint32_t>(pathCount, 1);
    wr<uint32_t>(modeCount, 2);
    return 0;
}
// DXVK GetDisplayModeList1 flags0 on the headless reference output:31 modes; format is the requested enum.
uint64_t hostGetDisplayModeList1(uint64_t output, uint64_t format, uint64_t flags, uint64_t count, uint64_t rsp) {
    checkObject(output, ComObject::Output, "GetDisplayModeList1");
    const uint32_t f = static_cast<uint32_t>(format);
    if (flags || !count) fatal("boot: unmeasured display-mode flags/count");
    if (f == 0) { wr<uint32_t>(count, 0); return 0; }
    if (f != 28 && f != 29 && f != 24 && f != 10 && f != 87 && f != 27)
        fatal("boot: unmeasured display-mode format " + std::to_string(f));
    constexpr uint32_t kModes[31][7] = {
        {320, 200, 60000, 1000, 1, 0, 0},
        {320, 240, 60000, 1000, 1, 0, 0},
        {640, 350, 60000, 1000, 1, 0, 0},
        {640, 400, 60000, 1000, 1, 0, 0},
        {640, 480, 60000, 1000, 1, 0, 0},
        {720, 400, 60000, 1000, 1, 0, 0},
        {720, 480, 60000, 1000, 1, 0, 0},
        {768, 480, 60000, 1000, 1, 0, 0},
        {800, 500, 60000, 1000, 1, 0, 0},
        {800, 600, 60000, 1000, 1, 0, 0},
        {864, 486, 60000, 1000, 1, 0, 0},
        {928, 580, 60000, 1000, 1, 0, 0},
        {960, 540, 60000, 1000, 1, 0, 0},
        {960, 600, 60000, 1000, 1, 0, 0},
        {1024, 576, 60000, 1000, 1, 0, 0},
        {1024, 768, 60000, 1000, 1, 0, 0},
        {1152, 720, 60000, 1000, 1, 0, 0},
        {1152, 864, 60000, 1000, 1, 0, 0},
        {1280, 720, 60000, 1000, 1, 0, 0},
        {1280, 800, 60000, 1000, 1, 0, 0},
        {1280, 960, 60000, 1000, 1, 0, 0},
        {1280, 1024, 60000, 1000, 1, 0, 0},
        {1368, 768, 60000, 1000, 1, 0, 0},
        {1400, 1050, 60000, 1000, 1, 0, 0},
        {1440, 900, 60000, 1000, 1, 0, 0},
        {1440, 960, 60000, 1000, 1, 0, 0},
        {1440, 1080, 60000, 1000, 1, 0, 0},
        {1600, 900, 60000, 1000, 1, 0, 0},
        {1680, 1050, 60000, 1000, 1, 0, 0},
        {1920, 800, 60000, 1000, 1, 0, 0},
        {1920, 1080, 60000, 1000, 1, 0, 0}
    };
    const uint64_t modes = rd<uint64_t>(rsp + 0x20);
    hostSetLastError(18);  // native EnumDisplaySettings end:ERROR_NO_MORE_FILES, including count-only queries
    if (!modes) { wr<uint32_t>(count, std::size(kModes)); return 0; }
    const uint32_t capacity = rd<uint32_t>(count);
    const uint32_t n = std::min<uint32_t>(capacity, std::size(kModes));
    for (uint32_t k = 0; k < n; ++k) {
        for (uint32_t j = 0; j < 4; ++j) wr<uint32_t>(modes + 32*k + 4*j, kModes[k][j]);
        wr<uint32_t>(modes + 32*k + 16, f);
        for (uint32_t j = 4; j < 7; ++j) wr<uint32_t>(modes + 32*k + 4*(j+1), kModes[k][j]);
    }
    wr<uint32_t>(count, n);
    return capacity < std::size(kModes) ? 0x887a0003 : 0;
}
// 1ecb768 current settings, dmSize0: native writes name through NUL and bytes64..187; preserves both tails.
uint64_t hostEnumDisplaySettingsW(uint64_t device, uint64_t mode, uint64_t settings) {
    if (!gOutputInitialized || !device || wideString(device) != "\\\\.\\DISPLAY1" ||
        static_cast<uint32_t>(mode) != 0xffffffff || !settings || rd<uint16_t>(settings + 68))
        fatal("boot: unmeasured display settings request");
    for (uint64_t k = 64; k < 188; k += 4) wr<uint32_t>(settings + k, 0);
    writeWide(settings, "Wine Display Driver");
    wr<uint16_t>(settings + 64, 0x401);
    wr<uint16_t>(settings + 66, 0x401);
    wr<uint16_t>(settings + 68, 188);
    wr<uint32_t>(settings + 72, 0x7c00a0);
    wr<uint32_t>(settings + 168, 32);
    wr<uint32_t>(settings + 172, 1920);
    wr<uint32_t>(settings + 176, 1080);
    wr<uint32_t>(settings + 184, 60);
    return 1;
}
// 15b94e8 SM_REMOTESESSION: native Wine returns0 and preserves LastError on first/repeated calls.
uint64_t hostGetSystemMetrics(uint64_t metric) {
    if (static_cast<uint32_t>(metric) != 0x1000) fatal("boot: unmeasured system metric " + std::to_string(metric));
    return 0;
}
// Native output6 desc:10-bit/SRGB, measured chromaticities/luminances; four trailing padding bytes untouched.
uint64_t hostGetOutputDesc1(uint64_t output, uint64_t desc) {
    hostGetOutputDesc(output, desc);
    constexpr uint32_t kMetadata[13] = {0xa, 0x0, 0x3f23d70a, 0x3ea8f5c3, 0x3e99999a, 0x3f19999a, 0x3e19999a, 0x3d75c28f, 0x3ea01a37, 0x3ea872b0, 0x3f000000, 0x43870000, 0x43870000};
    for (uint64_t k = 0; k < std::size(kMetadata); ++k) wr<uint32_t>(desc + 96 + 4*k, kMetadata[k]);
    return 0;
}
// IDXGIAdapter::CheckInterfaceSupport at146d8d: native DXVK, IID_IDXGIDevice at248f158.
uint64_t hostAdapterCheckInterfaceSupport(uint64_t adapter, uint64_t riid, uint64_t version) {
    constexpr uint8_t kDxgiDevice[16] = {0xfa, 0x77, 0xec, 0x54, 0x77, 0x13, 0xe6, 0x44,
                                         0x8c, 0x32, 0x88, 0xfd, 0x5f, 0x44, 0xc8, 0x4c};
    checkObject(adapter, ComObject::Adapter, "AdapterCheckInterfaceSupport");
    checkIid(riid, kDxgiDevice, "AdapterCheckInterfaceSupport");
    if (!version) fatal("boot: missing adapter driver version output");
    wr<uint64_t>(version, 0x002300000013270f);
    return 0;
}
// Device0..6 queried/created by1e7fc20; d3d_probe measures aliases, reference counts and LastError.
constexpr uint8_t kDeviceIids[][16] = {
    {0xf1,0x19,0x98,0x18,0xb6,0x1d,0x57,0x4b,0xbe,0x54,0x18,0x21,0x33,0x9b,0x85,0xf7},
    {0x80,0xce,0xac,0x77,0x8e,0x63,0x65,0x4e,0x88,0x95,0xc1,0xf2,0x33,0x86,0x86,0x3e},
    {0x1e,0xa4,0xba,0x30,0x5b,0xb1,0x5c,0x47,0xa0,0xbb,0x1a,0xf5,0xc5,0xb6,0x43,0x28},
    {0x15,0xdc,0xda,0x81,0xad,0x2b,0x92,0x43,0x93,0xc5,0x10,0x13,0x45,0xc4,0xaa,0x98},
    {0x17,0xdf,0x65,0xe8,0xee,0xa9,0xf9,0x46,0xa4,0x63,0x30,0x98,0x31,0x5a,0xa2,0xe5},
    {0x3b,0x17,0x4f,0x8b,0xea,0x2f,0x80,0x4b,0x8f,0x58,0x43,0x07,0x19,0x1a,0xb9,0x5d},
    {0x1b,0x22,0x0b,0xc7,0xe4,0x40,0x17,0x4a,0x89,0xaf,0x02,0x5a,0x07,0x27,0xa6,0xdc},
};
void checkDeviceIid(uint64_t riid) {
    if (riid)
        for (const auto& iid : kDeviceIids)
            if (!std::memcmp(reinterpret_cast<const void*>(riid), iid, sizeof iid)) return;
    fatal("boot: unmeasured D3D12 device interface");
}
uint64_t hostDeviceQueryInterface(uint64_t device, uint64_t riid, uint64_t output) {
    checkObject(device, ComObject::Device, "DeviceQueryInterface");
    checkDeviceIid(riid);
    wr<uint64_t>(output, device);
    ++gComObjects.at(device).refs;
    return 0;
}
// D3D12CreateDevice(adapter, D3D_FEATURE_LEVEL_12_0, IID_ID3D12Device0..6, device).
uint64_t hostD3d12CreateDevice(uint64_t target, uint64_t adapter, uint64_t level, uint64_t riid, uint64_t device) {
    checkGraphicsTarget(target, "d3d12.dll", "D3D12CreateDevice");
    checkObject(adapter, ComObject::Adapter, "D3D12CreateDevice");
    if (static_cast<uint32_t>(level) != 0xc000) fatal("boot: D3D12CreateDevice feature level");
    checkDeviceIid(riid);
    if (!gGraphicsDevice) gGraphicsDevice = comObject(ComObject::Device);
    else ++gComObjects.at(gGraphicsDevice).refs;
    wr<uint64_t>(device, gGraphicsDevice);
    hostSetLastError(203);
    return 0;
}
uint64_t hostGetNodeCount(uint64_t device) {
    checkObject(device, ComObject::Device, "GetNodeCount");
    return 1;
}
// ID3D12Device::CheckFeatureSupport(feature, data, size) for the features GTA asks: the input words GTA sets (the
// rest of the input zero) and the answer
struct FeatureAnswer {
    uint32_t feature;
    std::vector<uint32_t> in, out;
};
const FeatureAnswer kFeatureAnswers[] = {
    {0, {}, {1, 1, 2, 4, 3, 0, 1, 1, 3, 0x28, 0, 0, 0, 1, 2}},  // OPTIONS
    {1, {0}, {0, 0, 0, 0}},                                     // ARCHITECTURE of node 0
    {6, {}, {0x28, 0x28}},                                      // GPU_VIRTUAL_ADDRESS_SUPPORT
    {7, {0x60}, {0x60}},                                        // SHADER_MODEL up to 6.0
    {8, {}, {1, 0x20, 0x20, 0x3fc0, 1, 1}},                     // OPTIONS1
    {12, {2}, {2}},                                             // ROOT_SIGNATURE up to 1.1
    {16, {}, {0, 0, 0, 0, 1}},                                  // ARCHITECTURE1
    {18, {}, {1, 0}},                                           // OPTIONS2
    {19, {}, {0xf}},                                            // SHADER_CACHE
    {27, {}, {1, 0, 0xb}},                                      // OPTIONS5
};
// FORMAT_SUPPORT {format, Support1, Support2} of each format GTA asks; the others it asks are unsupported (E_FAIL)
struct FormatSupport {
    uint32_t format, support1, support2;
};
const FormatSupport kFormatSupport[] = {
    {0, 0x1, 0x200}, {1, 0x1010f0, 0x200}, {2, 0x2f4d3fb, 0x2c0}, {3, 0x2f051fb, 0x3c0}, {4, 0x2f051fb, 0x2c0},
    {5, 0x1010f0, 0x0}, {6, 0x9013fb, 0x0}, {7, 0x9011fb, 0x0}, {8, 0x9011fb, 0x0}, {9, 0x1010f0, 0x200},
    {10, 0x2fcd3f3, 0x2ff}, {11, 0x2f4d3f3, 0x2c0}, {12, 0x2f051f3, 0x3c0}, {13, 0x2f4d3f3, 0x2c0},
    {14, 0x2f051f3, 0x2c0}, {15, 0x1010f0, 0x200}, {16, 0x2f4d3fb, 0x2c0}, {17, 0x2f051fb, 0x3c0},
    {18, 0x2f051fb, 0x2c0}, {19, 0x1010b0, 0x0}, {20, 0x3110b0, 0x0}, {21, 0x4d017b0, 0x200}, {22, 0xd011b0, 0x200},
    {23, 0x1010f0, 0x200}, {24, 0x3fcd3f3, 0x2c0}, {25, 0x2f051f3, 0x3c0}, {26, 0x2e4d3f3, 0x2c0},
    {27, 0x1010f0, 0x200}, {28, 0x3fcd3f3, 0x2c0}, {29, 0x1fcd3f1, 0x200}, {30, 0x2f051f3, 0x3c0},
    {31, 0x2f4d3f3, 0x2c0}, {32, 0x2f051f3, 0x2c0}, {33, 0x1010f0, 0x200}, {34, 0x2f4d3f3, 0x2ff},
    {35, 0x2f4d3f3, 0x2c0}, {36, 0x2f051f3, 0x3c0}, {37, 0x2f4d3f3, 0x2c0}, {38, 0x2f051f3, 0x2c0},
    {39, 0x1010f0, 0x200}, {40, 0x3110b0, 0x200}, {41, 0x6f4d7fb, 0x2ff}, {42, 0x2f051ff, 0x3ff},
    {43, 0x2f051fb, 0x2ff}, {44, 0x1010b0, 0x0}, {45, 0x3110b0, 0x0}, {46, 0x4d017b0, 0x200}, {47, 0xd011b0, 0x200},
    {48, 0x1010f0, 0x200}, {49, 0x2f4d3f3, 0x2c0}, {50, 0x2f051f3, 0x3c0}, {51, 0x2f4d3f3, 0x2c0},
    {52, 0x2f051f3, 0x2c0}, {53, 0x1010f0, 0x200}, {54, 0x2f4d3f3, 0x2c0}, {55, 0x3110b0, 0x200},
    {56, 0x6f4d7f3, 0x2c0}, {57, 0x2f051f7, 0x3c0}, {58, 0x2f4d3f3, 0x2c0}, {59, 0x2f051f3, 0x2c0},
    {60, 0x1010f0, 0x200}, {61, 0x2f4d3f3, 0x2c0}, {62, 0x2f051f3, 0x3c0}, {63, 0x2f4d3f3, 0x2c0},
    {64, 0x2f051f3, 0x2c0}, {65, 0x2e4d3f1, 0x2c0}, {67, 0x8013f1, 0x200}, {70, 0x1010e0, 0x200},
    {71, 0x9013e0, 0x200}, {72, 0x9013e0, 0x200}, {73, 0x1010e0, 0x200}, {74, 0x9013e0, 0x200}, {75, 0x9013e0, 0x200},
    {76, 0x1010e0, 0x200}, {77, 0x9013e0, 0x200}, {78, 0x9013e0, 0x200}, {79, 0x1010e0, 0x200}, {80, 0x9013e0, 0x200},
    {81, 0x9013e0, 0x200}, {82, 0x1010e0, 0x200}, {83, 0x9013e0, 0x200}, {84, 0x9013e0, 0x200}, {85, 0xe4d3f1, 0x200},
    {86, 0xe4d3f1, 0x200}, {87, 0x3fcd3f3, 0x2c0}, {88, 0x2f4d3f3, 0x2c0}, {90, 0x1010f0, 0x200},
    {91, 0x1fcd3f1, 0x200}, {92, 0x2f4d3f3, 0x2c0}, {93, 0xf4d3f1, 0x200}, {94, 0x1010e0, 0x200},
    {95, 0x9013e0, 0x200}, {96, 0x9013e0, 0x200}, {97, 0x1010e0, 0x200}, {98, 0x9013e0, 0x200}, {99, 0x9013e0, 0x200},
    {103, 0x2a0c320, 0xc0}, {104, 0x2a0c320, 0xc0}, {105, 0x2a0c320, 0xc0}, {115, 0x8013f1, 0x200}};
const uint32_t kFormatsUnsupported[] = {66,  68,  69,  89,  100, 101, 102, 106, 107, 108,
                                        109, 110, 111, 112, 113, 114, 130, 131, 132};
uint64_t checkFeatureLevels(uint64_t data, uint32_t size) {
    constexpr uint32_t kLevels[12] = {0xc000, 0xc100, 0xc200, 0xd000, 0xd100, 0xd200,
                                      0xe000, 0xe100, 0xe200, 0xf000, 0xf100, 0xf200};
    if (size != 0x18 || rd<uint32_t>(data) != 12) fatal("boot: CheckFeatureSupport FEATURE_LEVELS request");
    const uint64_t levels = rd<uint64_t>(data + 8);
    for (uint32_t k = 0; k < 12; ++k)
        if (rd<uint32_t>(levels + 4 * k) != kLevels[k]) fatal("boot: CheckFeatureSupport FEATURE_LEVELS request");
    wr<uint32_t>(data + 0x10, 0xc200);
    return 0;
}
uint64_t checkFormatSupport(uint64_t data, uint32_t size) {
    const uint32_t format = rd<uint32_t>(data);
    if (size != 12 || rd<uint32_t>(data + 4) || rd<uint32_t>(data + 8))
        fatal("boot: CheckFeatureSupport FORMAT_SUPPORT request");
    for (const FormatSupport& s : kFormatSupport)
        if (s.format == format) {
            wr<uint32_t>(data + 4, s.support1);
            wr<uint32_t>(data + 8, s.support2);
            return 0;
        }
    for (const uint32_t f : kFormatsUnsupported)
        if (f == format) return kEFail;
    fatal("boot: CheckFeatureSupport FORMAT_SUPPORT of format " + std::to_string(format));
}
uint64_t hostCheckFeatureSupport(uint64_t device, uint64_t feature, uint64_t data, uint64_t size) {
    checkObject(device, ComObject::Device, "CheckFeatureSupport");
    const uint32_t f = static_cast<uint32_t>(feature), n = static_cast<uint32_t>(size);
    if (f == 2) return checkFeatureLevels(data, n);
    if (f == 3) return checkFormatSupport(data, n);
    // 146e9d..146f4b request RGBA8 MSAA counts1/2/4/8; native reports one quality level for each.
    if (f == 4) {
        const uint32_t count = rd<uint32_t>(data + 4);
        if (n != 16 || rd<uint32_t>(data) != 28 ||
            (count != 1 && count != 2 && count != 4 && count != 8) ||
            rd<uint32_t>(data + 8) || rd<uint32_t>(data + 12))
            fatal("boot: unmeasured MULTISAMPLE_QUALITY_LEVELS request");
        wr<uint32_t>(data + 12, 1);
        return 0;
    }
    for (const FeatureAnswer& a : kFeatureAnswers) {
        if (a.feature != f) continue;
        if (n != 4 * a.out.size()) fatal("boot: CheckFeatureSupport size of feature " + std::to_string(f));
        // OPTIONS5 is output-only:146e4d passes uninitialized stack; native zero/poison probes overwrite all12B.
        for (uint32_t k = 0; f != 27 && k < a.out.size(); ++k)
            if (rd<uint32_t>(data + 4 * k) != (k < a.in.size() ? a.in[k] : 0))
                fatal("boot: CheckFeatureSupport request of feature " + std::to_string(f));
        for (uint32_t k = 0; k < a.out.size(); ++k) wr<uint32_t>(data + 4 * k, a.out[k]);
        return 0;
    }
    fatal("boot: CheckFeatureSupport of feature " + std::to_string(f));
}
// Six native heap probes: resource retains the device; Map failure preserves output/LastError.
struct ResourceState {
    uint64_t device;
    GpuHeapProperties heap;
    uint32_t flags;
    std::unique_ptr<GpuBuffer> buffer;
};
std::map<uint64_t, ResourceState> gResources;
BufferFactory gBufferFactory;
constexpr uint8_t kResourceIid[16]={0xbe,0x42,0x64,0x69,0x2e,0xa7,0x59,0x40,0xbc,0x79,0x5b,0x5c,0x98,0x04,0x0f,0xad};
constexpr uint32_t kInvalidArg=0x80070057;
ResourceState& resourceState(uint64_t resource) {
    checkObject(resource, ComObject::Resource, "Resource");
    return gResources.at(resource);
}
uint64_t hostComAddRef(uint64_t object) {
    const auto it=gComObjects.find(object);
    if(it==gComObjects.end()) fatal("boot: AddRef of an unknown object");
    return ++it->second.refs;
}
uint64_t hostCreateCommittedResource(uint64_t device,uint64_t heap,uint64_t flags,uint64_t desc,
                                     uint64_t state,uint64_t clear,uint64_t iid,uint64_t output) {
    checkObject(device,ComObject::Device,"CreateCommittedResource");
    checkIid(iid,kResourceIid,"CreateCommittedResource");
    if(!heap||!desc||!output||clear) fatal("boot: unmeasured committed resource parameters");
    if(!gBufferFactory) fatal("boot: actual GPU buffer service is not bound");
    GpuHeapProperties h{rd<uint32_t>(heap),rd<uint32_t>(heap+4),rd<uint32_t>(heap+8),
                        rd<uint32_t>(heap+12),rd<uint32_t>(heap+16)};
    GpuBufferDescription d{rd<uint32_t>(desc),rd<uint64_t>(desc+8),rd<uint64_t>(desc+16),
        rd<uint32_t>(desc+24),rd<uint16_t>(desc+28),rd<uint16_t>(desc+30),rd<uint32_t>(desc+32),
        rd<uint32_t>(desc+36),rd<uint32_t>(desc+40),rd<uint32_t>(desc+44),rd<uint32_t>(desc+48)};
    // Unsupported backend contracts stop explicitly; they are not a native creation failure.
    auto storage=gBufferFactory(h,static_cast<uint32_t>(flags),d,static_cast<uint32_t>(state));
    if(!storage || storage->size()!=d.width || !storage->gpuAddress()) fatal("boot: invalid GPU buffer service result");
    const uint64_t resource=comObject(ComObject::Resource);
    gResources.emplace(resource,ResourceState{device,h,static_cast<uint32_t>(flags),std::move(storage)});
    hostComAddRef(device);
    wr<uint64_t>(output,resource);
    return 0;
}
uint64_t hostResourceQueryInterface(uint64_t resource,uint64_t iid,uint64_t output) {
    resourceState(resource);checkIid(iid,kResourceIid,"ResourceQueryInterface");
    if(!output) fatal("boot: unmeasured null ResourceQueryInterface output");
    hostComAddRef(resource);wr<uint64_t>(output,resource);return 0;
}
uint64_t hostResourceGetDevice(uint64_t resource,uint64_t iid,uint64_t output) {
    return hostDeviceQueryInterface(resourceState(resource).device,iid,output);
}
const GpuRange* resourceRange(uint64_t address,uint64_t size,GpuRange& range) {
    if(!address)return nullptr;
    range={rd<uint64_t>(address),rd<uint64_t>(address+8)};
    // vkd3d accepts advisory ranges outside the resource; conservatively flush/invalidate all.
    if(range.begin>size||range.end>size)return nullptr;
    return &range;
}
uint64_t hostResourceMap(uint64_t resource,uint64_t subresource,uint64_t range,uint64_t output) {
    auto& r=resourceState(resource);
    if(static_cast<uint32_t>(subresource) || r.heap.type==1 || (r.heap.type==4&&r.heap.cpuPageProperty==1))return kInvalidArg;
    if(!output) fatal("boot: unmeasured null ResourceMap output");
    GpuRange value{};
    void* data=r.buffer->map(0,resourceRange(range,r.buffer->size(),value));
    if(!data)fatal("boot: GPU buffer Map returned no storage");
    wr<uint64_t>(output,reinterpret_cast<uint64_t>(data));return 0;
}
void hostResourceUnmap(uint64_t resource,uint64_t subresource,uint64_t range) {
    auto& r=resourceState(resource);GpuRange value{};
    r.buffer->unmap(static_cast<uint32_t>(subresource),resourceRange(range,r.buffer->size(),value));
}
uint64_t hostResourceGpuAddress(uint64_t resource) {return resourceState(resource).buffer->gpuAddress();}
uint64_t hostResourceHeapProperties(uint64_t resource,uint64_t heap,uint64_t flags) {
    auto& r=resourceState(resource);
    if(!heap||!flags)fatal("boot: unmeasured null ResourceGetHeapProperties outputs");
    wr<uint32_t>(heap,r.heap.type);wr<uint32_t>(heap+4,r.heap.cpuPageProperty);
    wr<uint32_t>(heap+8,r.heap.memoryPoolPreference);wr<uint32_t>(heap+12,r.heap.creationNodeMask);
    wr<uint32_t>(heap+16,r.heap.visibleNodeMask);wr<uint32_t>(flags,r.flags);return 0;
}
// Measured vkd3d-proton queue/list/fence contracts, d3d_probe --queues.
constexpr uint8_t kQueueIid[16]={0xa6,0x70,0xc8,0x0e,0x7e,0x5d,0x22,0x4c,0x8c,0xfc,0x5b,0xaa,0xe0,0x76,0x16,0xed};
constexpr uint8_t kFenceIid[16]={0xcf,0x3d,0x75,0x0a,0xd8,0xc4,0x91,0x4b,0xad,0xf6,0xbe,0x5a,0x60,0xd9,0x5a,0x76};
constexpr uint8_t kAllocatorIid[16]={0xe4,0xde,0x02,0x61,0x59,0xaf,0x09,0x4b,0xb9,0x99,0xb4,0x4d,0x73,0xf0,0x9b,0x24};
constexpr uint8_t kListIid[16]={0x0f,0x0d,0x16,0x5b,0x1b,0xac,0x85,0x41,0x8b,0xa8,0xb3,0xae,0x42,0xa5,0xa4,0x55};
QueueFactory gQueueFactory;
CommandListFactory gCommandListFactory;
FenceFactory gFenceFactory;
struct CommandListState;
struct AllocatorState {
    uint64_t device,generation=0;uint32_t type;
    std::vector<std::weak_ptr<CommandListState>> lists;
};
struct CommandListState {
    uint64_t device,generation;uint32_t type;bool closed=false;
    std::shared_ptr<AllocatorState> allocator;
    std::unique_ptr<GpuCommandList> backend;
};
struct QueueState {
    uint64_t device;uint32_t type;std::unique_ptr<GpuQueue> backend;
    // Client list/allocator Release cannot discard their pending GPU lifetime.
    std::vector<std::shared_ptr<CommandListState>> pending;
};
struct FenceState {uint64_t device;std::shared_ptr<GpuFence> backend;};
std::map<uint64_t,QueueState> gQueues;
std::map<uint64_t,std::shared_ptr<AllocatorState>> gAllocators;
std::map<uint64_t,std::shared_ptr<CommandListState>> gCommandLists;
std::map<uint64_t,FenceState> gFences;
struct FenceEvent {std::shared_ptr<GpuFence> fence;uint64_t value,event;};
std::vector<FenceEvent> gFenceEvents;
void pollGpuEvents() {
    std::erase_if(gFenceEvents,[](const auto& request){
        if(request.fence->completedValue()<request.value)return false;
        hostSetEvent(request.event,true);return true;
    });
}
bool waitGpuEvent(uint64_t timeoutNs) {
    if(gFenceEvents.empty())return false;
    const auto begin=std::chrono::steady_clock::now();
    auto request=gFenceEvents.front();
    request.fence->wait(request.value,std::min<uint64_t>(timeoutNs,50000000));
    const auto elapsed=std::chrono::ceil<std::chrono::milliseconds>(std::chrono::steady_clock::now()-begin).count();
    gNow+=uint64_t(elapsed);pollGpuEvents();return true;
}
void collectQueue(QueueState& queue) {
    std::erase_if(queue.pending,[](const auto& list){return !list->backend->inFlight();});
}
uint64_t commandDevice(uint64_t object) {
    const auto found=gComObjects.find(object);
    if(found==gComObjects.end())fatal("boot: unknown command object");
    switch(found->second.kind){
    case ComObject::Queue:return gQueues.at(object).device;
    case ComObject::Allocator:return gAllocators.at(object)->device;
    case ComObject::CommandList:return gCommandLists.at(object)->device;
    case ComObject::Fence:return gFences.at(object).device;
    default:fatal("boot: expected queue/list/allocator/fence");
    }
}
uint64_t hostCreateCommandQueue(uint64_t device,uint64_t desc,uint64_t iid,uint64_t output) {
    checkObject(device,ComObject::Device,"CreateCommandQueue");checkIid(iid,kQueueIid,"CreateCommandQueue");
    if(!desc||!output||!gQueueFactory)fatal("boot: actual GPU queue service is not bound");
    GpuQueueDescription d{rd<uint32_t>(desc),rd<int32_t>(desc+4),rd<uint32_t>(desc+8),rd<uint32_t>(desc+12)};
    if((d.type!=0&&d.type!=2)||d.priority||d.flags||d.nodeMask!=1)fatal("boot: unmeasured command queue descriptor");
    auto backend=gQueueFactory(d);if(!backend)fatal("boot: GPU queue factory returned null");
    const auto object=comObject(ComObject::Queue);
    gQueues.emplace(object,QueueState{device,d.type,std::move(backend),{}});
    hostComAddRef(device);wr<uint64_t>(output,object);return 0;
}
uint64_t hostCreateFence(uint64_t device,uint64_t initial,uint64_t flags,uint64_t iid,uint64_t rsp) {
    checkObject(device,ComObject::Device,"CreateFence");checkIid(iid,kFenceIid,"CreateFence");
    const auto output=rd<uint64_t>(rsp+0x20);
    if(!output||uint32_t(flags)||!gFenceFactory)fatal("boot: actual GPU fence service is not bound or flags unmeasured");
    auto backend=gFenceFactory(initial,0);if(!backend)fatal("boot: GPU fence factory returned null");
    const auto object=comObject(ComObject::Fence);
    gFences.emplace(object,FenceState{device,std::move(backend)});
    hostComAddRef(device);wr<uint64_t>(output,object);return 0;
}
uint64_t hostCreateCommandAllocator(uint64_t device,uint64_t type,uint64_t iid,uint64_t output) {
    checkObject(device,ComObject::Device,"CreateCommandAllocator");checkIid(iid,kAllocatorIid,"CreateCommandAllocator");
    if(!output||(uint32_t(type)!=0&&uint32_t(type)!=2)||!gCommandListFactory)fatal("boot: unmeasured allocator type or missing command service");
    const auto object=comObject(ComObject::Allocator);
    auto state=std::make_shared<AllocatorState>();state->device=device;state->type=uint32_t(type);
    gAllocators.emplace(object,std::move(state));hostComAddRef(device);wr<uint64_t>(output,object);return 0;
}
uint64_t hostCreateCommandList(uint64_t device,uint64_t node,uint64_t type,uint64_t allocator,uint64_t rsp) {
    checkObject(device,ComObject::Device,"CreateCommandList");checkObject(allocator,ComObject::Allocator,"CreateCommandList");
    const auto pipeline=rd<uint64_t>(rsp+0x20),iid=rd<uint64_t>(rsp+0x28),output=rd<uint64_t>(rsp+0x30);
    checkIid(iid,kListIid,"CreateCommandList");auto state=gAllocators.at(allocator);
    if(!output||uint32_t(node)!=1||uint32_t(type)!=state->type||device!=state->device||pipeline||!gCommandListFactory)
        fatal("boot: unmeasured command-list creation");
    auto backend=gCommandListFactory(uint32_t(type));
    if(!backend||backend->type()!=uint32_t(type))fatal("boot: invalid GPU command-list factory result");
    const auto object=comObject(ComObject::CommandList);
    auto list=std::make_shared<CommandListState>();list->device=device;list->generation=state->generation;
    list->type=uint32_t(type);list->allocator=state;list->backend=std::move(backend);
    state->lists.push_back(list);gCommandLists.emplace(object,std::move(list));
    hostComAddRef(device);wr<uint64_t>(output,object);return 0;
}
uint64_t hostCommandGetDevice(uint64_t object,uint64_t iid,uint64_t output) {
    return hostDeviceQueryInterface(commandDevice(object),iid,output);
}
uint64_t hostCommandQueryInterface(uint64_t object,uint64_t iid,uint64_t output) {
    commandDevice(object);if(!output)fatal("boot: null command QueryInterface output");
    const auto kind=gComObjects.at(object).kind;
    const uint8_t (&wanted)[16]=kind==ComObject::Queue?kQueueIid:kind==ComObject::Allocator?kAllocatorIid:
        kind==ComObject::CommandList?kListIid:kFenceIid;
    checkIid(iid,wanted,"CommandQueryInterface");hostComAddRef(object);wr<uint64_t>(output,object);return 0;
}
uint64_t hostCommandAllocatorReset(uint64_t allocator) {
    checkObject(allocator,ComObject::Allocator,"AllocatorReset");auto& state=*gAllocators.at(allocator);
    std::erase_if(state.lists,[](const auto& list){return list.expired();});
    for(const auto& weak:state.lists)if(auto list=weak.lock();list&&list->allocator.get()==&state){
        if(!list->closed)return kEFail; // Native probe: allocator with an open list returns E_FAIL.
        if(list->backend->inFlight())throw std::logic_error("boot: allocator GPU work has not completed");
    }
    ++state.generation;return 0;
}
uint64_t hostCommandListClose(uint64_t object) {
    checkObject(object,ComObject::CommandList,"CommandListClose");auto& list=*gCommandLists.at(object);
    if(list.closed)return kEFail;list.backend->close();list.closed=true;return 0;
}
uint64_t hostCommandListReset(uint64_t object,uint64_t allocator,uint64_t pipeline) {
    checkObject(object,ComObject::CommandList,"CommandListReset");checkObject(allocator,ComObject::Allocator,"CommandListReset");
    auto list=gCommandLists.at(object);auto state=gAllocators.at(allocator);
    if(pipeline||list->type!=state->type||list->device!=state->device)fatal("boot: unmeasured list reset");
    if(!list->closed)return kEFail; // Native probe: Reset of an open list returns E_FAIL.
    list->backend->reset();list->closed=false;list->allocator=state;list->generation=state->generation;
    std::erase_if(state->lists,[](const auto& weak){return weak.expired();});
    if(std::none_of(state->lists.begin(),state->lists.end(),[&](const auto& weak){return weak.lock()==list;}))state->lists.push_back(list);
    return 0;
}
void hostCommandListBarrier(uint64_t object,uint64_t count,uint64_t barriers) {
    checkObject(object,ComObject::CommandList,"ResourceBarrier");auto& list=*gCommandLists.at(object);
    if(list.closed||list.generation!=list.allocator->generation)throw std::logic_error("boot: barrier on inactive list");
    if(!barriers||uint32_t(count)>256)fatal("boot: unmeasured barrier count");
    for(unsigned i=0;i<uint32_t(count);++i){
        const auto record=barriers+32*i;
        if(rd<uint32_t>(record)!=0||rd<uint32_t>(record+4)!=0)fatal("boot: unhosted barrier kind/flags");
        auto& resource=resourceState(rd<uint64_t>(record+8));
        if(resource.device!=list.device)fatal("boot: barrier on another device");
        list.backend->bufferBarrier(*resource.buffer,rd<uint32_t>(record+20),rd<uint32_t>(record+24),rd<uint32_t>(record+16),0);
    }
}
void hostCommandListCopy(uint64_t object,uint64_t destination,uint64_t offset,uint64_t source,uint64_t rsp) {
    checkObject(object,ComObject::CommandList,"CopyBufferRegion");auto& list=*gCommandLists.at(object);
    if(list.closed||list.generation!=list.allocator->generation)throw std::logic_error("boot: copy on inactive list");
    auto& dst=resourceState(destination);auto& src=resourceState(source);
    if(dst.device!=list.device||src.device!=list.device)fatal("boot: copy on another device");
    list.backend->copyBuffer(*dst.buffer,offset,*src.buffer,rd<uint64_t>(rsp+0x20),rd<uint64_t>(rsp+0x28));
}
void hostQueueExecute(uint64_t object,uint64_t count,uint64_t lists) {
    checkObject(object,ComObject::Queue,"ExecuteCommandLists");auto& queue=gQueues.at(object);collectQueue(queue);
    if(!lists||!uint32_t(count)||uint32_t(count)>256)fatal("boot: unmeasured execute count");
    std::vector<std::shared_ptr<CommandListState>> retained;std::vector<GpuCommandList*> backends;
    for(unsigned i=0;i<uint32_t(count);++i){
        const auto listObject=rd<uint64_t>(lists+8*i);checkObject(listObject,ComObject::CommandList,"ExecuteCommandLists");
        auto list=gCommandLists.at(listObject);
        if(list->device!=queue.device||list->type!=queue.type||!list->closed||list->generation!=list->allocator->generation)
            throw std::logic_error("boot: execute of inactive/other command list");
        retained.push_back(list);backends.push_back(list->backend.get());
    }
    queue.pending.reserve(queue.pending.size()+retained.size());queue.backend->execute(backends);
    queue.pending.insert(queue.pending.end(),retained.begin(),retained.end());
}
uint64_t hostQueueSignal(uint64_t object,uint64_t fence,uint64_t value) {
    checkObject(object,ComObject::Queue,"QueueSignal");checkObject(fence,ComObject::Fence,"QueueSignal");
    auto& queue=gQueues.at(object);auto& state=gFences.at(fence);
    if(queue.device!=state.device)fatal("boot: signal on another device");
    queue.backend->signal(*state.backend,value);collectQueue(queue);pollGpuEvents();return 0;
}
uint64_t hostFenceCompleted(uint64_t object) {
    checkObject(object,ComObject::Fence,"GetCompletedValue");pollGpuEvents();return gFences.at(object).backend->completedValue();
}
uint64_t hostFenceEvent(uint64_t object,uint64_t value,uint64_t event) {
    checkObject(object,ComObject::Fence,"SetEventOnCompletion");
    if(objectOf(event).kind!=WaitObject::kEvent)fatal("boot: fence completion needs a native event");
    auto backend=gFences.at(object).backend;
    if(backend->completedValue()>=value)hostSetEvent(event,true);
    else gFenceEvents.push_back({std::move(backend),value,event});
    return 0;
}
uint64_t releaseCommandObject(uint64_t object) {
    const auto parent=commandDevice(object);gQueues.erase(object);gAllocators.erase(object);
    gCommandLists.erase(object);gFences.erase(object);return parent;
}

uint64_t hostComRelease(uint64_t object) {
    const auto it = gComObjects.find(object);
    if (it == gComObjects.end()) fatal("boot: Release of an unknown object");
    if (--it->second.refs) return it->second.refs;
    uint64_t parent=0;
    if(const auto resource=gResources.find(object);resource!=gResources.end()) {
        parent=resource->second.device;
        gResources.erase(resource);
    }else if(it->second.kind==ComObject::Queue||it->second.kind==ComObject::Allocator||
             it->second.kind==ComObject::CommandList||it->second.kind==ComObject::Fence)parent=releaseCommandObject(object);
    gComObjects.erase(it);
    if(parent)hostComRelease(parent);
    if (object == gGraphicsDevice) gGraphicsDevice = 0;
    hostFree(object);
    return 0;
}
// SHGetKnownFolderPath(FOLDERID_LocalAppData, flags, token, path): the path in memory CoTaskMemFree releases
uint64_t hostShGetKnownFolderPath(uint64_t id, uint64_t flags, uint64_t path) {
    constexpr uint8_t kLocalAppDataId[] = {0x85, 0x27, 0xb3, 0xf1, 0xba, 0x6f, 0xcf, 0x4f,
                                           0x9d, 0x55, 0x7b, 0x8e, 0x7f, 0x15, 0x70, 0x91};
    for (size_t k = 0; k < sizeof kLocalAppDataId; ++k)
        if (rd<uint8_t>(id + k) != kLocalAppDataId[k]) fatal("boot: SHGetKnownFolderPath of another folder");
    if (flags) fatal("boot: SHGetKnownFolderPath flags");
    const uint64_t p = hostAlloc(2 * sizeof kLocalAppData, 16);
    writeWide(p, kLocalAppData);
    wr<uint64_t>(path, p);
    return 0;
}
// getenv: GTA asks for the IncrediBuild job variable, which the reference's environment does not have
uint64_t hostGetenv(uint64_t name) {
    if (readString(name) != "xgJobID") fatal("boot: getenv(" + readString(name) + ")");
    return 0;
}

uint64_t wideLength(uint64_t s) {
    uint64_t n = 0;
    while (rd<uint16_t>(s + 2 * n)) ++n;
    return n;
}
uint64_t result(int r) { return static_cast<uint64_t>(static_cast<int64_t>(r)); }

uint64_t hostStrcmp(uint64_t a, uint64_t b) { return result(std::strcmp(readString(a).c_str(), readString(b).c_str())); }
uint64_t hostStrncmp(uint64_t a, uint64_t b, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) {
        const int x = rd<uint8_t>(a + k), y = rd<uint8_t>(b + k);
        if (x != y || !x) return result(x - y);
    }
    return 0;
}
uint64_t hostStrnicmp(uint64_t a, uint64_t b, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) {
        const int x = lower(rd<uint8_t>(a + k)), y = lower(rd<uint8_t>(b + k));
        if (x != y || !x) return result(x - y);
    }
    return 0;
}
uint64_t hostStricmp(uint64_t a, uint64_t b) { return hostStrnicmp(a, b, ~0ull); }
uint64_t hostStrchr(uint64_t s, uint64_t c) {
    for (uint64_t k = 0;; ++k) {
        const uint8_t x = rd<uint8_t>(s + k);
        if (x == static_cast<uint8_t>(c)) return s + k;
        if (!x) return 0;
    }
}
uint64_t hostStrrchr(uint64_t s, uint64_t c) {
    uint64_t last = 0;
    for (uint64_t k = 0;; ++k) {
        const uint8_t x = rd<uint8_t>(s + k);
        if (x == static_cast<uint8_t>(c)) last = s + k;
        if (!x) return last;
    }
}
uint64_t hostStrstr(uint64_t s, uint64_t t) {
    const std::string a = readString(s), b = readString(t);
    const size_t at = a.find(b);
    return at == std::string::npos ? 0 : s + at;
}
uint64_t hostWcscmp(uint64_t a, uint64_t b) {
    for (uint64_t k = 0;; k += 2) {
        const int x = rd<uint16_t>(a + k), y = rd<uint16_t>(b + k);
        if (x != y || !x) return result(x < y ? -1 : x > y ? 1 : 0);
    }
}
uint64_t hostWcsrchr(uint64_t s, uint64_t c) {
    uint64_t last = 0;
    for (uint64_t k = 0;; k += 2) {
        const uint16_t x = rd<uint16_t>(s + k);
        if (x == static_cast<uint16_t>(c)) last = s + k;
        if (!x) return last;
    }
}
uint64_t hostWcschr(uint64_t s, uint64_t c) {
    for (uint64_t k = 0;; k += 2) {
        const uint16_t x = rd<uint16_t>(s + k);
        if (x == static_cast<uint16_t>(c)) return s + k;
        if (!x) return 0;
    }
}
// _wcsnicmp and towupper as ucrtbase's in the C locale: only ASCII letters change case; the result is the
// difference of the first differing lowered characters
uint64_t hostWcsnicmp(uint64_t a, uint64_t b, uint64_t n) {
    int x = 0, y = 0;
    for (uint64_t k = 0; k < n; ++k) {
        x = lower(rd<uint16_t>(a + 2 * k)), y = lower(rd<uint16_t>(b + 2 * k));
        if (!x || x != y) break;
    }
    return result(x - y);
}
uint64_t hostTowupper(uint64_t c) {
    const uint16_t w = static_cast<uint16_t>(c);
    return w >= 'a' && w <= 'z' ? w - 32 : w;
}
uint64_t hostStrcspn(uint64_t s, uint64_t reject) {
    const std::string a = readString(s), b = readString(reject);
    return std::strcspn(a.c_str(), b.c_str());
}
uint64_t hostMemchr(uint64_t p, uint64_t c, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k)
        if (rd<uint8_t>(p + k) == static_cast<uint8_t>(c)) return p + k;
    return 0;
}
// memcmp as Wine's ucrtbase: 1 or -1 at the first differing byte
uint64_t hostMemcmp(uint64_t a, uint64_t b, uint64_t n) {
    for (uint64_t k = 0; k < n; ++k) {
        const uint8_t x = rd<uint8_t>(a + k), y = rd<uint8_t>(b + k);
        if (x != y) return result(x > y ? 1 : -1);
    }
    return 0;
}
// strtok(s, delimiters) on GTA's memory, with the CRT's one saved position
thread_local uint64_t gStrtokNext = 0;
uint64_t hostStrtok(uint64_t s, uint64_t delimiters) {
    auto& next = gStrtokNext;
    const std::string d = readString(delimiters);
    uint64_t p = s ? s : next;
    if (!p) return 0;
    while (rd<uint8_t>(p) && d.find(static_cast<char>(rd<uint8_t>(p))) != std::string::npos) ++p;
    if (!rd<uint8_t>(p)) {
        next = 0;
        return 0;
    }
    uint64_t e = p;
    while (rd<uint8_t>(e) && d.find(static_cast<char>(rd<uint8_t>(e))) == std::string::npos) ++e;
    if (rd<uint8_t>(e)) {
        wr<uint8_t>(e, 0);
        next = e + 1;
    } else {
        next = 0;
    }
    return p;
}
// wcstok_s(s, delimiters, context): strtok with the position in *context
uint64_t hostWcstokS(uint64_t s, uint64_t delimiters, uint64_t context) {
    auto delimiter = [&](uint16_t c) { return c && hostWcschr(delimiters, c); };
    uint64_t p = s ? s : rd<uint64_t>(context);
    while (delimiter(rd<uint16_t>(p))) p += 2;
    if (!rd<uint16_t>(p)) {
        wr<uint64_t>(context, p);
        return 0;
    }
    uint64_t e = p;
    while (rd<uint16_t>(e) && !delimiter(rd<uint16_t>(e))) e += 2;
    if (rd<uint16_t>(e)) {
        wr<uint16_t>(e, 0);
        e += 2;
    }
    wr<uint64_t>(context, e);
    return p;
}
// wcstombs(dst, src, count) in the C locale for ASCII text that fits with its terminator (anything else is fatal)
uint64_t hostWcstombs(uint64_t dst, uint64_t src, uint64_t count) {
    const std::string s = wideString(src);
    if (s.size() >= count) fatal("boot: wcstombs does not fit: " + s);
    for (size_t k = 0; k <= s.size(); ++k) wr<uint8_t>(dst + k, k < s.size() ? static_cast<uint8_t>(s[k]) : 0);
    return s.size();
}
uint64_t hostIsspace(uint64_t c) { return c == ' ' || (c >= '\t' && c <= '\r') ? 8 : 0; }
uint64_t hostAtoi(uint64_t s) { return result(std::atoi(readString(s).c_str())); }
// the CRT's errno, which GTA sets and reads around the number parsers (_set_errno, _get_errno)
thread_local int32_t gErrno = 0;
constexpr int32_t kErange = 34;
uint64_t hostSetErrno(uint64_t value) {
    gErrno = static_cast<int32_t>(value);
    return 0;
}
uint64_t hostGetErrno(uint64_t value) {
    wr<int32_t>(value, gErrno);
    return 0;
}
// The integer parsers as Wine's msvcrt (_strtoi64_l, _strtoui64_l) in the C locale: spaces, a sign, for base 0 or 16
// a 0x prefix, then digits; overflow saturates with ERANGE; end is s when no digit was read
struct Digits {
    uint64_t at;
    int base;
    bool negative;
};
Digits digitsOf(uint64_t s, uint64_t base) {
    if (base == 1 || base > 36) fatal("boot: strtol base " + std::to_string(base));
    Digits d{s, static_cast<int>(base), false};
    while (hostIsspace(rd<uint8_t>(d.at))) ++d.at;
    if (rd<uint8_t>(d.at) == '-' || rd<uint8_t>(d.at) == '+') d.negative = rd<uint8_t>(d.at++) == '-';
    if ((d.base == 0 || d.base == 16) && rd<uint8_t>(d.at) == '0' && lower(rd<uint8_t>(d.at + 1)) == 'x') {
        d.base = 16;
        d.at += 2;
    }
    if (d.base == 0) d.base = rd<uint8_t>(d.at) == '0' ? 8 : 10;
    return d;
}
int digitValue(int c, int base) {
    c = lower(c);
    if (c >= '0' && c <= '9') return c < '0' + base ? c - '0' : -1;
    return c >= 'a' && c < 'a' + base - 10 ? c - 'a' + 10 : -1;
}
int64_t strtoi64(uint64_t s, uint64_t end, uint64_t base) {
    Digits d = digitsOf(s, base);
    const int64_t b = d.base;
    int64_t r = 0;
    bool digit = false;
    for (int v; (v = digitValue(rd<uint8_t>(d.at), d.base)) >= 0; ++d.at) {
        digit = true;
        if (d.negative) v = -v;
        if (!d.negative && (r > INT64_MAX / b || r * b > INT64_MAX - v)) {
            r = INT64_MAX;
            gErrno = kErange;
        } else if (d.negative && (r < INT64_MIN / b || r * b < INT64_MIN - v)) {
            r = INT64_MIN;
            gErrno = kErange;
        } else {
            r = r * b + v;
        }
    }
    if (end) wr<uint64_t>(end, digit ? d.at : s);
    return r;
}
uint64_t hostStrtoui64(uint64_t s, uint64_t end, uint64_t base) {
    Digits d = digitsOf(s, base);
    const uint64_t b = static_cast<uint64_t>(d.base);
    uint64_t r = 0;
    bool digit = false;
    for (int v; (v = digitValue(rd<uint8_t>(d.at), d.base)) >= 0; ++d.at) {
        digit = true;
        if (r > UINT64_MAX / b || r * b > UINT64_MAX - static_cast<uint64_t>(v)) {
            r = UINT64_MAX;
            gErrno = kErange;
        } else {
            r = r * b + static_cast<uint64_t>(v);
        }
    }
    if (end) wr<uint64_t>(end, digit ? d.at : s);
    return d.negative ? 0 - r : r;
}
uint64_t hostStrtoul(uint64_t s, uint64_t end, uint64_t base) {
    int64_t r = strtoi64(s, end, base);
    if (r > int64_t{UINT32_MAX}) {
        r = UINT32_MAX;
        gErrno = kErange;
    } else if (r < -int64_t{UINT32_MAX}) {
        r = 1;
        gErrno = kErange;
    }
    return static_cast<uint32_t>(r);
}
double hostStrtod(uint64_t s, uint64_t end) {
    const std::string a = readString(s);
    char* e = nullptr;
    const double v = std::strtod(a.c_str(), &e);
    if (end) wr<uint64_t>(end, s + static_cast<uint64_t>(e - a.c_str()));
    return v;
}
uint64_t hostStrtol(uint64_t s, uint64_t end, uint64_t base) {
    int64_t r = strtoi64(s, end, base);
    if (r > INT32_MAX || r < INT32_MIN) {
        r = r > INT32_MAX ? INT32_MAX : INT32_MIN;
        gErrno = kErange;
    }
    return static_cast<uint32_t>(r);
}
uint64_t hostWcslen(uint64_t s) { return wideLength(s); }
uint64_t hostWcscpy(uint64_t dst, uint64_t src) {
    const uint64_t bytes = 2 * (wideLength(src) + 1);
    std::memcpy(reinterpret_cast<void*>(dst), reinterpret_cast<const void*>(src), bytes);
    return dst;
}

// strcpy_s / strncpy_s / wcsncpy_s / wcsncat_s: up to count characters of src at dst + at; a copy that does not
// fit is fatal unless count is _TRUNCATE (~0), which cuts it and returns STRUNCATE (80)
constexpr uint64_t kTruncate = ~0ull;
uint64_t copyBounded(uint64_t dst, uint64_t dstSize, uint64_t at, uint64_t src, uint64_t count, unsigned width) {
    auto get = [&](uint64_t a) -> uint16_t { return width == 1 ? rd<uint8_t>(a) : rd<uint16_t>(a); };
    auto put = [&](uint64_t a, uint16_t v) { width == 1 ? wr<uint8_t>(a, static_cast<uint8_t>(v)) : wr<uint16_t>(a, v); };
    uint64_t n = 0;
    while (n < count && get(src + width * n)) ++n;
    bool cut = false;
    if (at + n + 1 > dstSize) {
        if (count != kTruncate) fatal("boot: string copy does not fit");
        n = dstSize - at - 1;
        cut = true;
    }
    for (uint64_t k = 0; k < n; ++k) put(dst + width * (at + k), get(src + width * k));
    put(dst + width * (at + n), 0);
    return cut ? 80 : 0;
}
uint64_t hostStrcpyS(uint64_t dst, uint64_t size, uint64_t src) {
    return copyBounded(dst, size, 0, src, readString(src).size(), 1);
}
uint64_t hostStrncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, 0, src, count, 1);
}
uint64_t hostWcsncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, 0, src, count, 2);
}
uint64_t hostWcscpyS(uint64_t dst, uint64_t size, uint64_t src) {
    return copyBounded(dst, size, 0, src, wideLength(src), 2);
}
uint64_t hostWcsncatS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count) {
    return copyBounded(dst, size, wideLength(dst), src, count, 2);
}
uint64_t hostItowS(uint64_t value, uint64_t buf, uint64_t size, uint64_t radix) {
    char text[72];
    const int32_t v = static_cast<int32_t>(value);
    if (radix == 10) std::snprintf(text, sizeof text, "%d", v);
    else if (radix == 16) std::snprintf(text, sizeof text, "%x", static_cast<uint32_t>(v));
    else fatal("boot: _itow_s radix " + std::to_string(radix));
    const uint64_t n = std::strlen(text);
    if (n + 1 > size) fatal("boot: _itow_s buffer too small");
    for (uint64_t k = 0; k <= n; ++k) wr<uint16_t>(buf + 2 * k, static_cast<uint8_t>(text[k]));
    return 0;
}

// MultiByteToWideChar(code page, flags, string, bytes (-1: through the terminator), out, out size): ASCII only
uint64_t hostMultiByteToWideChar(uint64_t, uint64_t, uint64_t s, uint64_t bytes, uint64_t rsp) {
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    const int32_t outSize = rd<int32_t>(rsp + 0x28);
    const int32_t inSize = static_cast<int32_t>(bytes);
    const uint64_t n = inSize < 0 ? readString(s).size() + 1 : static_cast<uint64_t>(inSize);
    if (outSize == 0) return n;
    if (n > static_cast<uint64_t>(outSize)) fatal("boot: MultiByteToWideChar buffer too small");
    for (uint64_t k = 0; k < n; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        if (c >= 0x80) fatal("boot: MultiByteToWideChar of a non-ASCII string");
        wr<uint16_t>(out + 2 * k, c);
    }
    return n;
}
// WideCharToMultiByte(codePage, flags, s, chars, [rsp+0x20] out, [rsp+0x28] outSize, defaultChar, usedDefault)
uint64_t hostWideCharToMultiByte(uint64_t s, uint64_t chars, uint64_t rsp) {
    const uint64_t out = rd<uint64_t>(rsp + 0x20);
    const int32_t outSize = rd<int32_t>(rsp + 0x28);
    const int32_t inSize = static_cast<int32_t>(chars);
    const uint64_t n = inSize < 0 ? wideString(s).size() + 1 : static_cast<uint64_t>(inSize);
    if (outSize == 0) return n;
    if (n > static_cast<uint64_t>(outSize)) fatal("boot: WideCharToMultiByte buffer too small");
    for (uint64_t k = 0; k < n; ++k) {
        const uint16_t c = rd<uint16_t>(s + 2 * k);
        if (c >= 0x80) fatal("boot: WideCharToMultiByte of a non-ASCII string");
        wr<uint8_t>(out + k, static_cast<uint8_t>(c));
    }
    return n;
}

// The MSVC printf formatting of f with the va_list at arg (consecutive 8-byte slots, doubles for %f / %g / %e).
// wideStrings: a plain %s / %c is wide (the wide functions with _CRT_INTERNAL_PRINTF_LEGACY_WIDE_SPECIFIERS);
// %hs / %hc are narrow and %ls / %lc wide in either
std::string printfFormat(const std::string& f, uint64_t arg, bool wideStrings) {
    auto next = [&] { const uint64_t v = rd<uint64_t>(arg); arg += 8; return v; };
    std::string out;
    for (size_t i = 0; i < f.size(); ++i) {
        if (f[i] != '%') { out.push_back(f[i]); continue; }
        std::string spec = "%";
        while (++i < f.size() && std::strchr("-+ #0", f[i])) spec.push_back(f[i]);
        if (f[i] == '*') { spec += std::to_string(static_cast<int32_t>(next())); ++i; }
        while (i < f.size() && f[i] >= '0' && f[i] <= '9') spec.push_back(f[i++]);
        if (f[i] == '.') {
            spec.push_back(f[i++]);
            if (f[i] == '*') { spec += std::to_string(static_cast<int32_t>(next())); ++i; }
            while (i < f.size() && f[i] >= '0' && f[i] <= '9') spec.push_back(f[i++]);
        }
        bool wide = false, wideText = wideStrings;
        if (f.compare(i, 3, "I64") == 0 || f.compare(i, 2, "ll") == 0) { wide = true; i += f[i] == 'I' ? 3 : 2; }
        else if (f[i] == 'l' || f[i] == 'h' || f[i] == 'z') { wide = f[i] == 'z'; wideText = f[i] == 'l'; ++i; }
        const char c = f[i];
        char piece[512];
        if (c == '%') { out.push_back('%'); continue; }
        if (c == 'd' || c == 'i') {
            const uint64_t v = next();
            std::snprintf(piece, sizeof piece, (spec + "lld").c_str(),
                          wide ? static_cast<long long>(v) : static_cast<long long>(static_cast<int32_t>(v)));
        } else if (c == 'u' || c == 'x' || c == 'X' || c == 'o') {
            const uint64_t v = next();
            std::snprintf(piece, sizeof piece, (spec + "ll" + c).c_str(),
                          static_cast<unsigned long long>(wide ? v : static_cast<uint32_t>(v)));
        } else if (c == 'c') {
            const uint64_t v = next();
            if (wideText && (v & 0xffff) > 0x7f) fatal("boot: vsprintf of a non-ASCII wide character");
            std::snprintf(piece, sizeof piece, (spec + "c").c_str(), static_cast<int>(static_cast<uint8_t>(v)));
        } else if (c == 's') {
            const uint64_t s = next();
            std::snprintf(piece, sizeof piece, (spec + "s").c_str(), (wideText ? wideString(s) : readString(s)).c_str());
        } else if (c == 'p') {
            std::snprintf(piece, sizeof piece, "%016llX", static_cast<unsigned long long>(next()));
        } else if (c == 'f' || c == 'g' || c == 'e' || c == 'G' || c == 'E') {
            const uint64_t bits = next();
            double v;
            std::memcpy(&v, &bits, 8);
            std::snprintf(piece, sizeof piece, (spec + c).c_str(), v);
        } else {
            fatal(std::string("boot: vsprintf conversion %") + c);
        }
        out += piece;
    }
    return out;
}
// __stdio_common_vsprintf / __stdio_common_vswprintf(options, buffer, count, format, locale, va_list); count in
// characters
constexpr uint64_t kLegacyWideSpecifiers = 4;
uint64_t hostVsprintf(uint64_t, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp) {
    const std::string out = printfFormat(readString(format), rd<uint64_t>(rsp + 0x28), false);
    if (out.size() + 1 > count) fatal("boot: vsprintf output does not fit");
    for (size_t k = 0; k < out.size(); ++k) wr<uint8_t>(buffer + k, static_cast<uint8_t>(out[k]));
    wr<uint8_t>(buffer + out.size(), 0);
    return out.size();
}
uint64_t hostVswprintf(uint64_t options, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp) {
    const std::string out =
        printfFormat(wideString(format), rd<uint64_t>(rsp + 0x28), (options & kLegacyWideSpecifiers) != 0);
    if (out.size() + 1 > count) fatal("boot: vswprintf output does not fit");
    for (size_t k = 0; k < out.size(); ++k) wr<uint16_t>(buffer + 2 * k, static_cast<uint8_t>(out[k]));
    wr<uint16_t>(buffer + 2 * out.size(), 0);
    return out.size();
}
// __stdio_common_vsscanf(options, buffer, count, format, locale, va_list) for the conversions GTA's version parsing
// uses, %d and %s without widths (the version.txt values, 0x31110; "%d.%d.%d.%d", 0x509270), as ucrtbase: format
// whitespace skips any input whitespace, both conversions skip leading whitespace, and the result is the number of
// fields assigned, or EOF when the input ends before the first one
uint64_t hostVsscanf(uint64_t options, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp) {
    constexpr uint64_t kSecureScanf = 1;
    constexpr int32_t kEof = -1;
    if (options & kSecureScanf || count != ~0ull) fatal("boot: vsscanf options " + std::to_string(options));
    const std::string in = readString(buffer), f = readString(format);
    uint64_t arg = rd<uint64_t>(rsp + 0x28);
    auto next = [&] { const uint64_t v = rd<uint64_t>(arg); arg += 8; return v; };
    auto space = [](char c) { return c == ' ' || (c >= '\t' && c <= '\r'); };
    size_t at = 0;
    int32_t assigned = 0;
    auto ended = [&] { return result(assigned ? assigned : kEof); };
    for (size_t i = 0; i < f.size(); ++i) {
        if (space(f[i])) {
            while (at < in.size() && space(in[at])) ++at;
            continue;
        }
        if (f[i] != '%') {
            if (at == in.size()) return ended();
            if (in[at] != f[i]) break;
            ++at;
            continue;
        }
        const char c = f[++i];
        if (c != 'd' && c != 's') fatal(std::string("boot: vsscanf conversion %") + c);
        while (at < in.size() && space(in[at])) ++at;
        if (at == in.size()) return ended();
        if (c == 's') {
            const uint64_t out = next();
            size_t n = 0;
            for (; at < in.size() && !space(in[at]); ++at, ++n) wr<uint8_t>(out + n, static_cast<uint8_t>(in[at]));
            wr<uint8_t>(out + n, 0);
        } else {
            const size_t start = at;
            if (in[at] == '+' || in[at] == '-') ++at;
            const size_t digits = at;
            int64_t v = 0;
            for (; at < in.size() && in[at] >= '0' && in[at] <= '9'; ++at) {
                v = v * 10 + (in[at] - '0');
                if (v > INT32_MAX) fatal("boot: vsscanf %d overflow: " + in);
            }
            if (at == digits) break;
            wr<int32_t>(next(), static_cast<int32_t>(in[start] == '-' ? -v : v));
        }
        ++assigned;
    }
    return result(assigned);
}

uint64_t hostStrcat(uint64_t d, uint64_t s) {
    uint64_t at = d;
    while (rd<uint8_t>(at)) ++at;
    for (uint64_t k = 0;; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        wr<uint8_t>(at + k, c);
        if (!c) return d;
    }
}
uint64_t hostStrspn(uint64_t s, uint64_t accept) {
    const std::string a = readString(s), b = readString(accept);
    return std::strspn(a.c_str(), b.c_str());
}
uint64_t hostStrncat(uint64_t d, uint64_t s, uint64_t n) {
    uint64_t at = d;
    while (rd<uint8_t>(at)) ++at;
    for (uint64_t k = 0; k < n; ++k) {
        const uint8_t c = rd<uint8_t>(s + k);
        if (!c) break;
        wr<uint8_t>(at++, c);
    }
    wr<uint8_t>(at, 0);
    return d;
}

uint32_t hostGetLastError() { return gLastError; }
void hostSetLastError(uint64_t error) { gLastError = static_cast<uint32_t>(error); }
void resetThreadState() {
    crtRandSeed=1;gLastError=0;gErrno=0;gStrtokNext=0;
}

void init(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency) {
    resetThreadState(); // Fresh process guest; new workers reset once in runThread.
    gNvapiInitialized = false;
    gGdiAdapters.clear();
    gNextGdiAdapter=0x40000000;
    gProcessDpiSet=false;
    gOutputInitialized=false;
    gGameDir = gtaDir;
    gUsersDir = cacheDir + "/files/users";
    std::filesystem::create_directories(gUsersDir / "steamuser/AppData/Local");
    std::filesystem::create_directories(gUsersDir / "steamuser/Documents");
    gTimer = &timer;
    gFrequency = frequency;
    Thread& process = addThread(0, 0, 0);
    process.started = true;
    gCurrent = &process;
}

}  // namespace tse::boot::host

namespace tse::boot {
void setMessageSource(MessageSource source) {
    std::lock_guard lock(host::gMessageMutex);
    if(host::gMessageSource&&host::gMessageSource.use_count()!=1)
        throw std::logic_error("boot: message source has an active import/window wait");
    host::gMessageSource=source?std::make_shared<MessageSource>(std::move(source)):nullptr;
}
void setXInputServices(NativeXInputServices* services) {
    std::lock_guard lock(host::gXInputMutex);
    if(host::gXInputBinding&&host::gXInputBinding.use_count()!=1)
        throw std::logic_error("boot: XInput service has an active import");
    host::gXInputBinding=services?std::make_shared<host::XInputBinding>(host::XInputBinding{services}):nullptr;
}
void setThreadContextServices(ThreadContextServices* services) {
    if(services&&(!services->getContext||!services->statusToError))
        throw std::invalid_argument("boot: both NT thread-context services are required");
    std::lock_guard lock(host::gThreadContextMutex);
    if(host::gThreadContextBinding&&host::gThreadContextBinding.use_count()!=1)
        throw std::logic_error("boot: thread-context service has an active import");
    host::gThreadContextBinding=services?
        std::make_shared<host::ThreadContextBinding>(host::ThreadContextBinding{services}):nullptr;
}
void setProcessDebugServices(ProcessDebugServices* services) {
    if(services&&(!services->information||!services->close))
        throw std::invalid_argument("boot: both process debug-information/object services are required");
    std::lock_guard lock(host::gProcessDebugMutex);
    if(host::gProcessDebugBinding&&host::gProcessDebugBinding.use_count()!=1)
        throw std::logic_error("boot: process debug-information service has an active export call");
    host::gProcessDebugBinding=services?
        std::make_shared<host::ProcessDebugBinding>(host::ProcessDebugBinding{services}):nullptr;
}
void setBufferFactory(BufferFactory factory) {
    if(!host::gResources.empty()) fatal("boot: cannot replace GPU service with live resources");
    host::gBufferFactory=std::move(factory);
}
void setCommandFactories(QueueFactory queue,CommandListFactory list,FenceFactory fence) {
    if(bool(queue)!=bool(list)||bool(queue)!=bool(fence))throw std::invalid_argument("boot: command services must be bound together");
    if(!host::gQueues.empty()||!host::gAllocators.empty()||!host::gCommandLists.empty()||!host::gFences.empty()||!host::gFenceEvents.empty())
        throw std::logic_error("boot: cannot replace command services with live objects/work");
    host::gQueueFactory=std::move(queue);host::gCommandListFactory=std::move(list);host::gFenceFactory=std::move(fence);
}
void setWindowServices(PlatformVideo* video, UiInvoke invoke, WindowPaint paint) {
    if(bool(video)!=bool(invoke))throw std::invalid_argument("boot: video and UI executor must be bound together");
    if(paint&&!video)throw std::invalid_argument("boot: painting requires bound video/UI services");
    if(!host::gWindows.empty())throw std::logic_error("boot: window services still own live windows");
    host::gWindowVideo=video;host::gWindowInvoke=std::move(invoke);host::gWindowPaint=std::move(paint);
    if(!video)host::gWindowCursor=0;
}

} // namespace tse::boot
