// Which code GTA's ped ProcessPhysics 0x1b67620 executes for the player, and which memory it needs: every recorded
// pp_process call is run on the original code in the mapped dump (gta_dump.h). Memory per call: the pages of the
// snapshot (pages read from the live game after the recording, --snap), then the call's pre dumps and the pre
// dumps of every hook call recorded inside it (outer ones last, so they win); other heap pages are mapped zeroed
// and .data pages hold the dump's values, both listed as missing (--missing, live addresses, for the next snapshot
// round). A fault outside that memory ends the call and is counted by RVA.
//   tse_ped_dump_trace <recording dir> <GTA5_Enhanced.dump.exe> [--hook name (pp_process)] [--snap file]
//                      [--missing out] [--trace out] [--calls N] [--call-index N] [--lifted] [--answers] [--translation]
// --snap file: records {u64 live address, u64 1 if unreadable in the game, 4096 bytes}.
// --trace out: single-steps the calls and writes one executed RVA per line; prints the indirect call targets.
// --call-index N: select one zero-based call of --hook for a bounded trace of a reported uncovered path.
// --lifted: runs each call on the original code and on the translation of its hook (pp_process processPhysics, pp_post
// postPhysics, pp_ground groundUpdate, pp_impacts impacts, the pedtask.spec motion-task methods), compares.
// --answers: the MoVE helper calls (mvparams.spec) of the original and the translation are checked against the
// recorded ones inside the call and GetFlag/GetFloat return the recorded results (the dump's network memory is the
// snapshot's, not the call's). --translation: the per-call run takes the translation instead of the original, so
// the post dumps compare it with the game.
// --loop out [--access out] [--trace out]: the whole physics step on persistent memory (runLoop): which inputs other
// GTA code writes; with --access also every call's first accesses and the pages they touch (accessEnd, for
// ped_image.py); with --trace the original functions instead of the translations, single-stepped (the states the
// loop reaches that the per-call traces do not).
#include <algorithm>
#include <array>
#include <csetjmp>
#include <dlfcn.h>
#include <csignal>
#include <set>
#include <sys/time.h>
#include <ucontext.h>

#include "gta_dump.h"
#include "../src/core/lifted/crt.h"
#include "../src/physics/ped/pedphys.h"
#include "../src/ped/motion_task.h"
#include "ped_fixture.h"
#include "tse/ped_runtime.h"

namespace {

using namespace gd;

constexpr uint64_t kDataLo = 0x286a000, kDataHi = 0x4fac000;

std::vector<std::pair<uint64_t, uint64_t>> g_extra;
std::set<uint64_t> g_missing;  // live addresses
std::set<uint64_t> g_touched;  // .data pages (mapped addresses) the fault handler opened during the call
uint8_t* g_trace = nullptr;
std::map<uint64_t, std::set<uint64_t>> g_icalls;
uint64_t g_prev = 0;
uint64_t g_ring[64];
uint32_t g_ringAt = 0;
sigjmp_buf g_callJmp;
uint64_t g_faultRip = 0, g_faultAddr = 0;
// --answers: the recorded mv_* calls inside the current call, the next one's index, and why a helper call stopped
std::vector<const ts::Call*> g_answers;
size_t g_answerAt = 0;
bool g_answering = false;
std::string g_answerStop;

constexpr uint64_t kColliderJob = 0x1077ec0;  // rage collider integration job (pj_vel runs inside it)

// Wine ucrtbase's rand seed in the per-thread data its TlsGetValue gets (msvcrt.h struct __thread_data: tid, handle,
// errno, doserrno, unk1, random_seed); the translations draw from crtRandSeed.
uint32_t& wineRandSeed() { return *(uint32_t*)(g_thread_data + 28); }

bool in_image(uint64_t a) { return a >= g_exe.base && a < g_exe.base + g_exe.size; }

// --access: the call's heap and .data pages are PROT_NONE; each fault records the address's first access in the call
// (read or write, from the page-fault error code) and the instruction, then opens the page for one single step.
bool g_accessOn = false;
std::set<uint64_t> g_accessPages;
struct Access {
    bool write;
    uint64_t rip;
    uint32_t value;  // the 4 bytes at the address before the access
};
std::map<uint64_t, Access> g_firstAccess;
std::map<uint64_t, std::vector<uint8_t>> g_pageBefore;  // each touched page as the call found it
std::vector<uint64_t> g_reprotect;

void on_segv(int, siginfo_t* si, void* ctx) {
    auto* uc = (ucontext_t*)ctx;
    uint64_t rip = uc->uc_mcontext.gregs[REG_RIP];
    uint64_t a = (uint64_t)si->si_addr;
    uint64_t page = a & ~0xfffull;
    bool data = a >= g_exe.base + kDataLo && a < g_exe.base + kDataHi;
    if (g_accessOn && (g_accessPages.count(page) || data)) {
        bool write = uc->uc_mcontext.gregs[REG_ERR] & 2;
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        if (!g_pageBefore.count(page)) g_pageBefore[page].assign((uint8_t*)page, (uint8_t*)page + 0x1000);
        uint32_t v = 0;
        std::memcpy(&v, (void*)a, (a & 0xfff) <= 0xffc ? 4 : 1);
        g_firstAccess.emplace(a, Access{write, rip, v});
        g_reprotect.push_back(page);
        uc->uc_mcontext.gregs[REG_EFL] |= 0x100;
        return;
    }
    if (data) {
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        g_missing.insert(page - g_exe.base + g_live);
        g_touched.insert(page);
        return;
    }
    bool heap = a >= 0x10000 && a < 0x800000000000ull && !in_image(a);
    if (si->si_code == SEGV_MAPERR && heap &&
        mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            (void*)page) {
        g_missing.insert(page);
        g_extra.push_back({page, page + 0x1000});
        if (g_accessOn) {
            g_accessPages.insert(page);
            mprotect((void*)page, 0x1000, PROT_NONE);
        }
        return;
    }
    g_faultRip = rip;
    g_faultAddr = a;
    siglongjmp(g_callJmp, 1);
}

// An integer division by zero on zero-filled missing data ends the call as a fault at address 0.
void on_fpe(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = 0;
    siglongjmp(g_callJmp, 1);
}

// A call running longer than kCallMs (kTraceCallMs single-stepped) ends as a fault at the instruction it was on,
// address kHangAddr. Native calls take microseconds; a list made circular by pages from different times (the index
// chain at +0x18 walked by 0x1ec60ba) spins until the timer.
constexpr unsigned kCallMs = 100, kTraceCallMs = 30000;
constexpr uint64_t kHangAddr = 0xdead;
void hangAfter(unsigned ms) {
    itimerval t{{0, 0}, {ms / 1000, (ms % 1000) * 1000}};
    setitimer(ITIMER_REAL, &t, nullptr);
}
void on_alarm(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = kHangAddr;
    siglongjmp(g_callJmp, 1);
}

bool indirect_call(uint64_t at) {
    const uint8_t* p = (const uint8_t*)at;
    if ((p[0] & 0xf0) == 0x40) p++;
    return p[0] == 0xff && (((p[1] >> 3) & 7) == 2 || ((p[1] >> 3) & 7) == 4);  // call / jmp through r/m
}

// Single steps: the executed RVA and the indirect call targets.
void on_trap(int, siginfo_t*, void* ctx) {
    auto& gr = ((ucontext_t*)ctx)->uc_mcontext.gregs;
    uint64_t rip = gr[REG_RIP];
    if (!g_reprotect.empty()) {
        for (uint64_t p : g_reprotect) mprotect((void*)p, 0x1000, PROT_NONE);
        g_reprotect.clear();
        if (!g_trace) gr[REG_EFL] &= ~0x100ll;
    }
    bool in = in_image(rip);
    if (in) {
        uint64_t r = rip - g_exe.base;
        if (g_trace) g_trace[r >> 3] |= 1 << (r & 7);
        g_ring[g_ringAt++ % 64] = r;
    }
    if (g_prev && indirect_call(g_prev)) g_icalls[g_prev - g_exe.base].insert(rip);
    g_prev = in ? rip : 0;
}

// Win32 synchronisation and timing imports the calls reach. A call runs alone on this thread, so locks and waits
// succeed at once; a wait that comes back to the same site kKeepWaiting times in a row waits for a thread that never
// runs here (memory a missing page leaves in the wrong state: the allocator bucket at .data 0x29a9008 reads every slot
// taken in the dump exe's .data, free in the session's), so the call ends there as a hang.
constexpr uint32_t kKeepWaiting = 64;
MSABI uint64_t stub_wait(uint64_t, uint32_t) {  // WAIT_OBJECT_0
    static uint64_t site, run;
    const uint64_t at = (uint64_t)__builtin_return_address(0);
    run = at == site ? run + 1 : 1, site = at;
    if (run >= kKeepWaiting) {
        run = 0;
        g_faultRip = at;
        g_faultAddr = kHangAddr;
        siglongjmp(g_callJmp, 1);
    }
    return 0;
}
MSABI void stub_cs(void*) {}
MSABI uint64_t stub_one() { return 1; }
MSABI uint64_t stub_qpc(int64_t* t) {
    *t = 0;
    return 1;
}

void bindWin32() {
    pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
        if (dll == "vcruntime140.dll")
            return n == "memcpy" || n == "memmove" || n == "memset" ? g_ucrt.exports.at(n) : 0;
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = g_ucrt.exports.find(n);
            return it == g_ucrt.exports.end() ? 0 : it->second;
        }
        if (n == "WaitForSingleObject" || n == "WaitForSingleObjectEx") return (uint64_t)&stub_wait;
        if (n == "EnterCriticalSection" || n == "LeaveCriticalSection" || n == "AcquireSRWLockExclusive" ||
            n == "ReleaseSRWLockExclusive" || n == "AcquireSRWLockShared" || n == "ReleaseSRWLockShared")
            return (uint64_t)&stub_cs;
        if (n == "TryEnterCriticalSection" || n == "SetEvent" || n == "ResetEvent" || n == "ReleaseSemaphore")
            return (uint64_t)&stub_one;
        if (n == "QueryPerformanceCounter") return (uint64_t)&stub_qpc;
        return 0;
    });
}

struct Args {
    uint64_t rcx, rdx, r8, r9;
    uint8_t xmm[4][16];
    uint64_t fn, trace, ret;
    uint8_t xmmHi[12][16];  // xmm4..xmm15: the callee-saved ones reach memory through prologue saves
    uint64_t stack;         // rsp before the call (invoke sets it)
};
static_assert(offsetof(Args, stack) == 0x138);

// The stack the original and the --rsp-arg translations run on, zeroed before each run, so stack addresses the code
// stores (the narrow phase keeps one in its contacts) and stack bytes it reads unwritten are the same in both.
alignas(16) uint8_t g_callStack[0x40000];
// The entry rsp (return address slot), 0x1000 below the top for the callee's home and argument slots.
uint64_t freshStack() {
    std::memset(g_callStack, 0, sizeof g_callStack);
    return (uint64_t)g_callStack + sizeof g_callStack - 0x1000 - 8;
}

__attribute__((noinline)) void invoke(Args* a) {
    a->stack = freshStack() + 8;
    asm volatile(
        "push %%rbx\n"
        "mov %0, %%rbx\n"
        "movdqu 0x20(%%rbx), %%xmm0\n"
        "movdqu 0x30(%%rbx), %%xmm1\n"
        "movdqu 0x40(%%rbx), %%xmm2\n"
        "movdqu 0x50(%%rbx), %%xmm3\n"
        "movdqu 0x78(%%rbx), %%xmm4\n"
        "movdqu 0x88(%%rbx), %%xmm5\n"
        "movdqu 0x98(%%rbx), %%xmm6\n"
        "movdqu 0xa8(%%rbx), %%xmm7\n"
        "movdqu 0xb8(%%rbx), %%xmm8\n"
        "movdqu 0xc8(%%rbx), %%xmm9\n"
        "movdqu 0xd8(%%rbx), %%xmm10\n"
        "movdqu 0xe8(%%rbx), %%xmm11\n"
        "movdqu 0xf8(%%rbx), %%xmm12\n"
        "movdqu 0x108(%%rbx), %%xmm13\n"
        "movdqu 0x118(%%rbx), %%xmm14\n"
        "movdqu 0x128(%%rbx), %%xmm15\n"
        "mov 0x00(%%rbx), %%rcx\n"
        "mov 0x08(%%rbx), %%rdx\n"
        "mov 0x10(%%rbx), %%r8\n"
        "mov 0x18(%%rbx), %%r9\n"
        "mov %%rsp, %%r12\n"
        "mov 0x138(%%rbx), %%rsp\n"
        "cmpq $0, 0x68(%%rbx)\n"
        "je 1f\n"
        "pushfq\n"
        "orq $0x100, (%%rsp)\n"
        "popfq\n"
        "1:\n"
        "call *0x60(%%rbx)\n"
        "pushfq\n"
        "andq $-0x101, (%%rsp)\n"
        "popfq\n"
        "mov %%r12, %%rsp\n"
        "mov %%rax, 0x70(%%rbx)\n"
        "pop %%rbx\n"
        :
        : "r"(a)
        : "rax", "rcx", "rdx", "rsi", "rdi", "r8", "r9", "r10", "r11", "r12", "r13", "r14", "r15", "xmm0", "xmm1",
          "xmm2", "xmm3", "xmm4", "xmm5", "xmm6", "xmm7", "xmm8", "xmm9", "xmm10", "xmm11", "xmm12", "xmm13", "xmm14",
          "xmm15", "memory", "cc");
}

struct SnapPage {
    uint64_t addr, unreadable;
    uint8_t data[0x1000];
};

std::vector<SnapPage> loadSnap(const char* path) {
    std::vector<SnapPage> v;
    FILE* f = std::fopen(path, "rb");
    if (!f) return v;
    SnapPage p;
    while (std::fread(&p, sizeof p, 1, f) == 1) v.push_back(p);
    std::fclose(f);
    return v;
}

// Heap pages of one call: snapshot pages, then the dumps (bytes neither covers are 0).
// The live image outside .data is the dump's (the live code also holds the hook DLL's entry patches).
bool liveConst(uint64_t a) { return in_live(a) && (a - g_live < kDataLo || a - g_live >= kDataHi); }

// The live range [lo, hi) of a dump that the run takes: all of it, or in the live image its .data part.
std::pair<uint64_t, uint64_t> dataPart(const ts::Dump* d) {
    uint64_t lo = d->addr, hi = d->addr + d->data.size();
    if (in_live(lo)) lo = std::max(lo, g_live + kDataLo), hi = std::min(hi, g_live + kDataHi);
    return {lo, std::max(lo, hi)};
}

struct Memory {
    std::vector<std::pair<uint64_t, uint64_t>> runs;
    void map(const std::vector<SnapPage>& snap, const std::vector<const ts::Dump*>& dumps) {
        std::set<uint64_t> pages, snapPages;
        for (auto& s : snap) {
            snapPages.insert(s.addr);
            if (!in_live(s.addr)) pages.insert(s.addr);
        }
        // A page a dump covers only in part is missing too, unless the snapshot has it (dumps still win).
        for (auto* d : dumps)
            for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) {
                if (!snapPages.count(p) && !liveConst(p)) g_missing.insert(p);
                if (!in_live(p)) pages.insert(p);
            }
        for (auto it = pages.begin(); it != pages.end();) {
            uint64_t lo = *it, hi = lo + 0x1000;
            for (++it; it != pages.end() && *it == hi; ++it) hi += 0x1000;
            void* m =
                mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (m != (void*)lo) {
                std::fprintf(stderr, "cannot map recorded heap %#lx-%#lx\n", (unsigned long)lo, (unsigned long)hi);
                std::abort();
            }
            runs.push_back({lo, hi});
        }
        for (auto& s : snap) {
            if (s.unreadable || liveConst(s.addr)) continue;
            uint8_t* dst = in_live(s.addr) ? (uint8_t*)(g_exe.base + (s.addr - g_live)) : (uint8_t*)s.addr;
            std::memcpy(dst, s.data, 0x1000);
            rebase(dst, 0x1000, s.addr);
        }
        for (auto* d : dumps) {
            auto [lo, hi] = dataPart(d);
            if (lo == hi) continue;
            uint8_t* dst = in_live(lo) ? (uint8_t*)(g_exe.base + (lo - g_live)) : (uint8_t*)lo;
            std::memcpy(dst, d->data.data() + (lo - d->addr), hi - lo);
            rebase(dst, hi - lo, lo);
        }
    }
    void unmap() {
        for (auto [lo, hi] : runs) munmap((void*)lo, hi - lo);
        runs.clear();
    }
};

// --job out: the collider integration job 0x1077ec0 on the original code for every pj_vel call, exactly as
// tse_ped_replay runs its translation (the enclosing pj_job with its work list cut to the player's collider, memory
// from the job's and pj_vel's pre dumps). Writes per pj_vel call {u32 ran, 0x320 bytes of the collider after}.
int runJobs(const ts::Recording& rec, const char* out) {
    auto idx = [&](const ts::CallRecord* r) { return r - rec.records.data(); };
    auto jobs = rec.calls("pj_job");
    FILE* f = std::fopen(out, "wb");
    size_t ran = 0, faulted = 0;
    for (const ts::Call& v : rec.calls("pj_vel")) {
        const ts::Call* job = nullptr;
        for (const ts::Call& j : jobs)
            if (j.pre->tid == v.pre->tid && idx(j.pre) < idx(v.pre) && idx(v.post) < idx(j.post)) job = &j;
        uint32_t ok = 0;
        static uint8_t col[0x320];
        std::memset(col, 0, sizeof col);
        if (job) {
            std::vector<const ts::Dump*> dumps = memory_dumps(*job->pre);
            for (auto* x : memory_dumps(*v.pre)) dumps.push_back(x);
            Memory m;
            m.map({}, dumps);
            uint64_t c = v.pre_regs().rcx;
            static uint32_t counter;
            static uint16_t index;
            static uint64_t array;
            static uint8_t outFlag;
            alignas(16) static uint8_t jobCopy[0x110];
            counter = 0;
            index = 0;
            array = c;
            outFlag = 0;
            auto jb = job->pre_dump("job");
            std::memcpy(jobCopy, jb.data(), sizeof jobCopy);
            auto put = [](size_t o, uint64_t val, size_t n) { std::memcpy(jobCopy + o, &val, n); };
            put(0x90, (uint64_t)&counter, 8);
            put(0x98, 1, 4);
            put(0xa0, (uint64_t)&index, 8);
            put(0xa8, (uint64_t)&array, 8);
            put(0xe0, (uint64_t)&outFlag, 8);
            bool sleep = false;
            for (auto& d : v.hook->dumps) sleep |= d.label == "sleep";
            if (!sleep) put(0xd0, 0, 1);  // the sleep tracker update 0x1076270 needs [collider+0x20]
            Args a = {(uint64_t)jobCopy, 0, 0, 0, {}, g_exe.base + kColliderJob, 0, 0};
            if (sigsetjmp(g_callJmp, 1) == 0) {
                invoke(&a);
                std::memcpy(col, (void*)c, sizeof col);
                for (size_t o = 0; o + 8 <= sizeof col; o += 8) {  // image pointers back to the recording's base
                    uint64_t p;
                    std::memcpy(&p, col + o, 8);
                    if (p >= kPreferred && p < kPreferred + g_exe.size) {
                        p = p - kPreferred + g_live;
                        std::memcpy(col + o, &p, 8);
                    }
                }
                ok = 1;
                ran++;
            } else {
                if (faulted++ < 3)
                    std::printf("job fault at rva %#lx address %#lx\n", (unsigned long)(g_faultRip - g_exe.base),
                                (unsigned long)g_faultAddr);
            }
            for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
            g_extra.clear();
            m.unmap();
        }
        std::fwrite(&ok, 4, 1, f);
        std::fwrite(col, 1, sizeof col, f);
    }
    std::fclose(f);
    std::printf("job: %zu runs, %zu faulted -> %s\n", ran, faulted, out);
    return 0;
}

uint64_t g_liftSite = 0, g_liftTarget = 0;
std::vector<uint8_t> g_dataPristine;  // .data of the mapped dump before any call

// .data pages a run opened or the snapshot rewrites, back to the dump's values
void restoreData(const std::set<uint64_t>& snapData) {
    for (const std::set<uint64_t>* s : {static_cast<const std::set<uint64_t>*>(&g_touched), &snapData})
        for (uint64_t p : *s) std::memcpy((void*)p, g_dataPristine.data() + (p - g_exe.base - kDataLo), 0x1000);
    g_touched.clear();
}

// every page a run can reach: the heap runs, heap misses mapped zeroed, and the open .data pages
std::map<uint64_t, std::vector<uint8_t>> capture(const std::vector<std::pair<uint64_t, uint64_t>>& runs,
                                                 const std::set<uint64_t>& snapData) {
    std::map<uint64_t, std::vector<uint8_t>> st;
    auto add = [&](uint64_t lo, uint64_t hi) {
        for (uint64_t p = lo; p < hi; p += 0x1000) st[p].assign((const uint8_t*)p, (const uint8_t*)p + 0x1000);
    };
    for (auto [lo, hi] : runs) add(lo, hi);
    for (auto [lo, hi] : g_extra) add(lo, hi);
    for (uint64_t p : g_touched) add(p, p + 0x1000);
    for (uint64_t p : snapData) add(p, p + 0x1000);
    return st;
}

// The translation of hook `h` on the call's registers, at a fresh stack; its al.
uint8_t translate(const std::string& h, const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    uint32_t root=0;
    if(h=="pp_process")root=0x1b67620;else if(h=="pp_post")root=0x1b42d00;
    else if(h=="pp_ground")root=0x1b50640;else if(h=="pp_impacts")root=0x1b53480;
    else if(h=="nf_pair")root=0x106f530;else if(h=="pp_mover")root=0x1b49250;
    if(root) {
        LiftCpu cpu{};cpu.g[4]=freshStack();cpu.g[1]=r.rcx;cpu.g[2]=r.rdx;cpu.g[8]=r.r8;cpu.g[9]=r.r9;
        cpu.x[1]=simd::set_ss(dt);tse::pedphys::runPedPhysics(cpu,G(root),reinterpret_cast<uint64_t>(gd::g_teb));
        return static_cast<uint8_t>(cpu.g[0]);
    }
    if (h == "tl_post") return tse::pedtask::locoPost(freshStack(), r.rcx);
    else if (h == "tl_signals") return tse::pedtask::locoSignals(freshStack(), r.rcx);
    else if (h == "tm_pre") return tse::pedtask::motionPre(freshStack(), r.rcx);
    else if (h == "tm_post") return tse::pedtask::motionPost(freshStack(), r.rcx);
    else if (h == "tm_f0") tse::pedtask::motionF0(freshStack(), r.rcx);
    else if (h == "tm_signals") return tse::pedtask::motionSignals(freshStack(), r.rcx);
    else {
        std::fprintf(stderr, "no translation of hook %s\n", h.c_str());
        std::exit(2);
    }
    return 0;
}
// translations whose al the callers read
bool hasAl(const std::string& h) {
    return h == "pp_process" || h == "tl_post" || h == "tl_signals" || h == "tm_pre" || h == "tm_post" ||
           h == "tm_signals";
}

// --lifted: each call on the original code, then on its hook's translation from the same memory
// (snapshot, dumps, the dump's .data); compares al and every page either run can reach.
int runLifted(const ts::Recording& rec, const std::vector<ts::Call>& calls, const std::vector<ts::Call>& nested,
              const std::vector<SnapPage>& snap, const std::set<uint64_t>& snapData, size_t maxCalls) {
    auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
    uint64_t entry = calls.empty() ? 0 : calls[0].hook->rva;
    size_t n = 0, origFault = 0, same = 0;
    std::map<std::string, uint64_t> liftStops;
    std::map<std::string, uint64_t> diffWords;
    size_t shown = 0;
    for (auto& c : calls) {
        if (n++ == maxCalls) break;
        std::vector<const ts::Dump*> dumps;
        g_answers.clear();
        for (auto& d : nested) {
            if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
            if (d.hook->name.starts_with("mv_")) g_answers.push_back(&d);
            for (auto* x : memory_dumps(*d.pre)) dumps.push_back(x);
        }
        for (auto* x : memory_dumps(*c.pre)) dumps.push_back(x);
        auto& r = c.pre_regs();
        Memory m;
        auto setUp = [&] {
            restoreData(snapData);
            m.map(snap, dumps);
            mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
            for (uint64_t p : snapData) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
        };
        auto tearDown = [&] {
            mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_READ | PROT_WRITE | PROT_EXEC);
            for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
            g_extra.clear();
            m.unmap();
        };
        setUp();
        Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.base + entry, 0, 0};
        for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
        std::memcpy(a.xmmHi, r.xmm[4], sizeof a.xmmHi);
        const uint32_t seedBefore = wineRandSeed();
        g_answerAt = 0;
        bool ok = sigsetjmp(g_callJmp, 1) == 0;
        if (ok) hangAfter(kCallMs), invoke(&a), hangAfter(0);
        const uint32_t seedWant = wineRandSeed();
        crtRandSeed = seedBefore;
        auto want = ok ? capture(m.runs, snapData) : decltype(capture(m.runs, snapData)){};
        tearDown();
        if (!ok) {
            origFault++;
            continue;
        }
        setUp();
        uint8_t al = 0;
        g_answerAt = 0;
        int code = sigsetjmp(g_callJmp, 1);
        const std::string& h = c.hook->name;
        if (code == 0) hangAfter(kCallMs), al = translate(h, r);
        hangAfter(0);
        auto got = code == 0 ? capture(m.runs, snapData) : decltype(capture(m.runs, snapData)){};
        tearDown();
        if (code != 0) {
            char k[96];
            Dl_info dl{};
            if (code == 1 && !in_image(g_faultRip)) dladdr((void*)g_faultRip, &dl);
            if (code == 1 && in_image(g_faultRip))
                std::snprintf(k, sizeof k, "fault at rva %#lx address %#lx", (unsigned long)(g_faultRip - g_exe.base),
                              (unsigned long)g_faultAddr);
            else if (code == 1)
                std::snprintf(k, sizeof k, "fault at %s+%#lx address %#lx", dl.dli_fname ? dl.dli_fname : "?",
                              (unsigned long)(g_faultRip - (uint64_t)dl.dli_fbase), (unsigned long)g_faultAddr);
            else if (code == 2) std::snprintf(k, sizeof k, "unreached %#lx", (unsigned long)g_liftSite);
            else if (code == 4) std::snprintf(k, sizeof k, "helper call %s", g_answerStop.c_str());
            else std::snprintf(k, sizeof k, "bad target %#lx at %#lx", (unsigned long)g_liftTarget, (unsigned long)g_liftSite);
            if(liftStops[k]++==0)
                std::printf("first translation stop at call-index %zu frame %lu: %s\n",n-1,
                            (unsigned long)c.frame,k);
            continue;
        }
        bool eq = !hasAl(h) || al == (uint8_t)a.ret;
        if (!eq) diffWords["al"]++;
        if (crtRandSeed != seedWant) eq = false, diffWords["rand seed"]++;
        for (auto& [p, w] : want) {
            auto it = got.find(p);
            if (it == got.end()) {
                diffWords["page only in the original run"]++;
                eq = false;
                continue;
            }
            for (uint32_t o = 0; o < 0x1000; o += 4)
                if (std::memcmp(w.data() + o, it->second.data() + o, 4) != 0) {
                    eq = false;
                    uint64_t addr = p + o;
                    std::string where;
                    for (auto* d : memory_dumps(*c.pre)) {
                        uint64_t lo = in_live(d->addr) ? d->addr - g_live + g_exe.base : d->addr;
                        if (addr >= lo && addr < lo + d->data.size()) {
                            char b[64];
                            std::snprintf(b, sizeof b, "%s+0x%lx", label_of(c, d->id).c_str(), (unsigned long)(addr - lo));
                            where = b;
                        }
                    }
                    if (where.empty()) {
                        char b[64];
                        std::snprintf(b, sizeof b, in_image(addr) ? "img+0x%lx" : "0x%lx",
                                      (unsigned long)(in_image(addr) ? addr - g_exe.base : addr));
                        where = b;
                    }
                    diffWords[where]++;
                    if (shown++ < 20) {
                        uint32_t x, y;
                        std::memcpy(&x, w.data() + o, 4);
                        std::memcpy(&y, it->second.data() + o, 4);
                        std::printf("frame %lu: %s original %08x translation %08x\n", (unsigned long)c.frame,
                                    where.c_str(), x, y);
                    }
                }
        }
        for (auto& [p, w] : got)
            if (!want.count(p)) {
                diffWords["page only in the translation run"]++;
                eq = false;
            }
        if (eq) same++;
    }
    size_t total = std::min(maxCalls, calls.size());
    size_t stopped = 0;
    for (auto& [k, v] : liftStops) stopped += v;
    std::printf("%zu calls: original faulted in %zu; translation stopped in %zu; of the rest %zu equal, %zu differ\n",
                total, origFault, stopped, same, total - origFault - stopped - same);
    for (auto& [k, v] : liftStops) std::printf("  translation %s: %lu calls\n", k.c_str(), (unsigned long)v);
    std::vector<std::pair<uint64_t, std::string>> top;
    for (auto& [k, v] : diffWords) top.push_back({v, k});
    std::sort(top.rbegin(), top.rend());
    for (size_t i = 0; i < top.size() && i < 40; i++)
        std::printf("  differs: %s in %lu calls\n", top[i].second.c_str(), (unsigned long)top[i].first);
    return same == total - origFault ? 0 : 1;
}

// --access with --loop: around each call the tracked heap and .data pages are PROT_NONE (on_segv logs first accesses).
// Per call: "call <n> hook <name> frame <f> base <live image> <root> <addr>..." (roots: ped, [ped+0x50], collider,
// instance, archetype, bound, motion task, TLS block), "D <label> <addr> <size>" per pre dump, "P <page> <hex>" for
// each page the first time any call touches it (its bytes before the call), then "R|W <addr> <rip> <value>" per first
// access.
void accessBegin(const std::set<uint64_t>& pages) {
    g_accessPages = pages;
    g_firstAccess.clear();
    g_pageBefore.clear();
    for (uint64_t p : g_accessPages) mprotect((void*)p, 0x1000, PROT_NONE);
    g_accessOn = true;
}

void accessEnd(FILE* f, size_t n, const ts::Call& c, const std::vector<const ts::Dump*>& dumps, uint64_t ped) {
    g_accessOn = false;
    for (uint64_t p : g_accessPages) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
    auto q = [](uint64_t a) { return *(uint64_t*)a; };
    uint64_t p50 = q(ped + 0x50), col = q(p50 + 0x50), inst = q(ped + 0x30), arch = q(inst + 0x10),
             bound = q(arch + 0x20), task = q(ped + 0x1898);
    std::fprintf(f,
                 "call %zu hook %s frame %llu base %lx ped %lx p50 %lx col %lx inst %lx arch %lx bound %lx task %lx "
                 "tls %lx\n",
                 n, c.hook->name.c_str(), (unsigned long long)c.frame, (unsigned long)g_live, ped, p50, col, inst, arch,
                 bound, task, (unsigned long)gd::g_tls_slots[0]);
    for (auto* d : dumps)
        std::fprintf(f, "D %s %lx %zx\n", label_of(c, d->id).c_str(), (unsigned long)d->addr, d->data.size());
    static std::set<uint64_t> pagesOut;
    std::set<uint64_t> pages;
    for (auto& [addr, wr] : g_firstAccess) pages.insert(addr & ~0xfffull);
    for (uint64_t o : {ped, p50, col, inst, arch, bound, task})
        if (o)
            for (uint64_t k = 0; k < 0x1a00; k += 0x1000) pages.insert((o + k) & ~0xfffull);
    for (uint64_t pg : pages) {
        if ((!g_accessPages.count(pg) && !in_image(pg)) || !pagesOut.insert(pg).second) continue;
        uint64_t live = in_image(pg) ? pg - g_exe.base + g_live : pg;
        std::fprintf(f, "P %lx ", (unsigned long)live);
        auto before = g_pageBefore.find(pg);
        const uint8_t* bytes = before != g_pageBefore.end() ? before->second.data() : (const uint8_t*)pg;
        for (int k = 0; k < 0x1000; k++) std::fprintf(f, "%02x", bytes[k]);
        std::fprintf(f, "\n");
    }
    for (auto& [addr, wr] : g_firstAccess) {
        uint64_t live = in_image(addr) ? addr - g_exe.base + g_live : addr;
        std::fprintf(f, "%c %lx %lx %08x\n", wr.write ? 'W' : 'R', (unsigned long)live,
                     (unsigned long)(in_image(wr.rip) ? wr.rip - g_exe.base : wr.rip), wr.value);
    }
}

// --loop out: the player's physics step on persistent memory, in recorded order: ProcessPhysics (translation), the
// integration job for the player's collider (translation, on a one-collider copy of the job pj_vel ran in), the
// ground from the contacts 0x1b53480, the write-back and the ground update 0x1b50640 (translations). Before each
// call, memory is compared with the call's pre dumps (4-byte words), then the dumps are applied. A word that differs
// was written outside these five functions between the calls: an input the engine's host must produce. Writes per
// word: hook label +offset calls differing, calls compared, first (previous-step value, recorded value).
void writeMissing(const char* path) {
    if (!path) return;
    FILE* f = std::fopen(path, "w");
    for (uint64_t p : g_missing) std::fprintf(f, "%lx\n", (unsigned long)p);
    std::fclose(f);
}

// --trace: one executed RVA per line, then the indirect call targets seen
void writeTrace(const char* path) {
    FILE* f = std::fopen(path, "w");
    uint64_t count = 0;
    for (uint64_t r = 0; r < g_exe.size; r++)
        if (g_trace[r >> 3] & (1 << (r & 7))) {
            std::fprintf(f, "%lx\n", (unsigned long)r);
            count++;
        }
    std::fclose(f);
    std::printf("trace: %lu distinct instructions -> %s\n", (unsigned long)count, path);
    for (auto& [site, ts] : g_icalls)
        for (uint64_t t : ts) {
            bool img = in_image(t);
            std::printf("icall %#lx -> %s%#lx\n", (unsigned long)site, img ? "rva " : "",
                        (unsigned long)(img ? t - g_exe.base : t));
        }
}

int runLoop(const ts::Recording& rec, const std::vector<SnapPage>& snap, const char* out, FILE* accessFile,
            bool original) {
    auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
    std::vector<ts::Call> events, nested, jobs = rec.calls("pj_job");
    for (const char* h : {"pp_process", "pj_vel", "pp_impacts", "pp_post", "pp_ground"})
        for (auto& c : rec.calls(h))
            if (c.pre && c.post) events.push_back(c);
    for (const char* h : {"pp_prestep", "pp_angvel", "pp_desvel", "pp_apply"})
        for (auto& c : rec.calls(h))
            if (c.pre) nested.push_back(c);
    auto byIdx = [&](auto& a, auto& b) { return idx(a.pre) < idx(b.pre); };
    std::sort(events.begin(), events.end(), byIdx);
    std::sort(nested.begin(), nested.end(), byIdx);
    std::vector<const ts::Dump*> all;
    for (auto* v : {&events, &nested, &jobs})
        for (auto& c : *v)
            for (auto* d : memory_dumps(*c.pre)) all.push_back(d);
    Memory m;
    m.map(snap, all);
    auto dst = [](uint64_t live) { return in_live(live) ? (uint8_t*)(g_exe.base + (live - g_live)) : (uint8_t*)live; };
    // Only bytes some dump covers carry over between calls; the rest (level and broadphase internals the frame's
    // other code maintains, e.g. the deferred-update bitset 0x1ec7750 sets) go back to the snapshot before each
    // call, and .data pages neither the snapshot nor a dump holds to the dump exe's.
    struct Tracked {
        std::vector<uint8_t> base, covered;
        std::vector<std::pair<uint32_t, uint32_t>> free;  // uncovered runs (offset, length)
    };
    std::map<uint64_t, Tracked> tracked;
    auto track = [&](uint64_t page) -> Tracked& {
        Tracked& t = tracked[page];
        if (t.base.empty()) t.base.assign((uint8_t*)page, (uint8_t*)page + 0x1000), t.covered.assign(0x1000, 0);
        return t;
    };
    for (auto [lo, hi] : m.runs)
        for (uint64_t p = lo; p < hi; p += 0x1000) track(p);
    for (auto& s : snap)
        if (in_live(s.addr) && !liveConst(s.addr)) track((uint64_t)dst(s.addr));
    for (auto* d : all) {
        auto [lo, hi] = dataPart(d);
        for (uint64_t k = lo; k < hi;) {
            uint64_t a = (uint64_t)dst(k);
            size_t o = a & 0xfff, n = std::min<uint64_t>(0x1000 - o, hi - k);
            std::memset(track(a & ~0xfffull).covered.data() + o, 1, n);
            k += n;
        }
    }
    for (auto& [page, t] : tracked)
        for (uint32_t o = 0; o < 0x1000;) {
            if (t.covered[o]) {
                o++;
                continue;
            }
            uint32_t e = o;
            while (e < 0x1000 && !t.covered[e]) e++;
            t.free.push_back({o, e - o});
            o = e;
        }
    auto protectData = [&] {
        mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
        for (auto& [page, t] : tracked)
            if (in_image(page)) mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
    };
    auto reset = [&] {
        for (auto& [page, t] : tracked)
            for (auto [o, n] : t.free) std::memcpy((uint8_t*)page + o, t.base.data() + o, n);
        for (uint64_t p : g_touched) {
            std::memcpy((void*)p, g_dataPristine.data() + (p - g_exe.base - kDataLo), 0x1000);
            mprotect((void*)p, 0x1000, PROT_NONE);
        }
        g_touched.clear();
    };
    protectData();
    auto apply = [&](const ts::Dump* d) {
        auto [lo, hi] = dataPart(d);
        std::memcpy(dst(lo), d->data.data() + (lo - d->addr), hi - lo);
        rebase(dst(lo), hi - lo, lo);
    };
    struct Word {
        uint64_t differ = 0, compared = 0;
        uint32_t got = 0, want = 0;
        uint64_t frame = 0;
    };
    std::map<std::string, Word> words;
    std::map<std::string, uint64_t> stops, ran;
    auto compare = [&](const ts::Call& c, const ts::Dump* d) {
        std::vector<uint8_t> want(d->data.begin(), d->data.end());
        rebase(want.data(), want.size(), d->addr);
        const uint8_t* got = dst(d->addr);
        auto [lo, hi] = dataPart(d);
        for (uint64_t o = lo - d->addr; o + 4 <= hi - d->addr; o += 4) {
            char k[96];
            std::snprintf(k, sizeof k, "%s %s +0x%x", c.hook->name.c_str(), label_of(c, d->id).c_str(), (unsigned)o);
            Word& w = words[k];
            w.compared++;
            if (std::memcmp(got + o, want.data() + o, 4) != 0 && w.differ++ == 0) {
                std::memcpy(&w.got, got + o, 4), std::memcpy(&w.want, want.data() + o, 4);
                w.frame = c.frame;
            }
        }
    };
    alignas(16) static uint8_t jobCopy[0x110];
    static uint32_t counter;
    static uint16_t index;
    static uint64_t array;
    static uint8_t outFlag;
    uint64_t ped = 0;
    for (auto& c : events)
        if (c.hook->name == "pp_process") ped = c.pre_regs().rcx;
    size_t n = 0;
    for (auto& c : events) {
        reset();
        const std::string& h = c.hook->name;
        auto& r = c.pre_regs();
        const ts::Call* job = nullptr;
        if (h == "pj_vel") {
            for (const ts::Call& j : jobs)
                if (j.pre->tid == c.pre->tid && idx(j.pre) < idx(c.pre) && idx(c.post) < idx(j.post)) job = &j;
            if (!job) {
                stops["pj_vel outside a recorded job"]++;
                continue;
            }
            for (auto* d : memory_dumps(*job->pre))
                if (in_live(d->addr)) compare(*job, d), apply(d);
        } else {
            for (auto* d : memory_dumps(*c.pre)) compare(c, d);
        }
        if (h == "pp_process")
            for (auto& d : nested) {
                if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
                for (auto* x : memory_dumps(*d.pre)) apply(x);
            }
        if (h != "pj_vel")
            for (auto* d : memory_dumps(*c.pre)) apply(d);
        float dt;
        std::memcpy(&dt, r.xmm[1], 4);
        std::vector<const ts::Dump*> callDumps = memory_dumps(h == "pj_vel" ? *job->pre : *c.pre);
        if (accessFile) {
            std::set<uint64_t> pages;
            for (auto& [page, t] : tracked) pages.insert(page);
            accessBegin(pages);
        }
        int code = sigsetjmp(g_callJmp, 1);
        if (code == 0) {
            hangAfter(original ? kTraceCallMs : kCallMs);
            if (h == "pj_vel") {
                counter = 0, index = 0, array = r.rcx, outFlag = 0;
                auto jb = job->pre_dump("job");
                std::memcpy(jobCopy, jb.data(), sizeof jobCopy);
                auto put = [](size_t o, uint64_t val, size_t n) { std::memcpy(jobCopy + o, &val, n); };
                put(0x90, (uint64_t)&counter, 8), put(0x98, 1, 4), put(0xa0, (uint64_t)&index, 8);
                put(0xa8, (uint64_t)&array, 8), put(0xe0, (uint64_t)&outFlag, 8);
            }
            crtRandSeed = wineRandSeed();
            if (original) {
                Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.base + c.hook->rva, 1, 0};
                for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
                std::memcpy(a.xmmHi, r.xmm[4], sizeof a.xmmHi);
                if (h == "pj_vel") a.rcx = (uint64_t)jobCopy, a.fn = g_exe.base + kColliderJob;
                g_prev = 0;
                invoke(&a);
            } else if (h == "pp_process") tse::pedphys::processPhysics(freshStack(), r.rcx, dt, r.r8, r.r9);
            else if (h == "pp_post") tse::pedphys::postPhysics(freshStack(), r.rcx, r.rdx, r.r8);
            else if (h == "pp_ground") tse::pedphys::groundUpdate(freshStack(), r.rcx, r.rdx);
            else if (h == "pp_impacts") tse::pedphys::impacts(freshStack(), r.rcx, r.rdx);
            else tse::pedphys::colliderJob((uint64_t)jobCopy);
            hangAfter(0);
            if (!original) wineRandSeed() = crtRandSeed;
            ran[h]++;
        } else {
            hangAfter(0);
            char k[160];
            Dl_info dl{};
            if (code == 1 && !in_image(g_faultRip)) dladdr((void*)g_faultRip, &dl);
            if (code == 1 && in_image(g_faultRip))
                std::snprintf(k, sizeof k, "%s fault at rva %#lx address %#lx", h.c_str(),
                              (unsigned long)(g_faultRip - g_exe.base), (unsigned long)g_faultAddr);
            else if (code == 1)
                std::snprintf(k, sizeof k, "%s fault at %s+%#lx address %#lx", h.c_str(), dl.dli_fname ? dl.dli_fname : "?",
                              (unsigned long)(g_faultRip - (uint64_t)dl.dli_fbase), (unsigned long)g_faultAddr);
            else if (code == 2) std::snprintf(k, sizeof k, "%s unreached %#lx", h.c_str(), (unsigned long)g_liftSite);
            else std::snprintf(k, sizeof k, "%s bad target %#lx at %#lx", h.c_str(), (unsigned long)g_liftTarget,
                               (unsigned long)g_liftSite);
            stops[k]++;
        }
        if (accessFile) accessEnd(accessFile, n++, c, callDumps, ped);
        for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
        g_extra.clear();
    }
    FILE* f = std::fopen(out, "w");
    uint64_t differ = 0;
    for (auto& [k, w] : words) {
        if (!w.differ) continue;
        differ++;
        std::fprintf(f, "%s %lu %lu %08x %08x %lu\n", k.c_str(), (unsigned long)w.differ, (unsigned long)w.compared,
                     w.got, w.want, (unsigned long)w.frame);
    }
    std::fclose(f);
    for (auto& [k, v] : ran) std::printf("ran %s: %lu\n", k.c_str(), (unsigned long)v);
    for (auto& [k, v] : stops) std::printf("stopped: %s: %lu\n", k.c_str(), (unsigned long)v);
    std::printf("%zu words compared, %lu differ at least once, %zu pages missing (zero-filled) -> %s\n", words.size(),
                (unsigned long)differ, g_missing.size(), out);
    if (accessFile) std::fclose(accessFile);
    return 0;
}

}  // namespace

// Host side of the translations in this process: the dump's code and memory are mapped natively, so translated
// code addresses GTA memory directly (engine build of the lifted runtime, no TSE_LIFT_REPLAY).
uint64_t G(uint64_t rva) { return g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    g_liftSite = site;
    g_liftTarget = target;
    siglongjmp(g_callJmp, 3);
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    g_liftSite = rva;
    siglongjmp(g_callJmp, 2);
}

namespace tse::pedphys {

typedef simd::f32x4(MSABI* CameraAngle)(uint64_t);

simd::f32x4 cameraHeading(uint64_t ped) { return ((CameraAngle)(g_exe.base + 0x15f120))(ped); }
simd::f32x4 cameraPitch(uint64_t ped) { return ((CameraAngle)(g_exe.base + 0x15f480))(ped); }
// the original runs with 0xc15d50 returning at once (main), so neither run does the anim side
void animAfterMover(uint64_t, float) {}

}  // namespace tse::pedphys

// The motion tasks' MoVE helper calls run the exe's helper functions, which take the id by address. With --answers
// they are the recorded mv_* calls inside the task call instead, in call order, for the translation and (through
// the patched exe functions) the original: each helper call must be the next one (hook, helper, id, value) and
// GetFlag/GetFloat return its recorded result. SetClipSet 0x1630a50 has no hook and runs the exe's either way.

namespace tse::pedtask {

template <class R, class... A>
R exe(uint64_t rva, A... a) {
    return ((R(MSABI*)(A...))(g_exe.base + rva))(a...);
}

[[noreturn]] void answerStop(const char* hook, uint32_t id, const char* why) {
    char b[128];
    std::snprintf(b, sizeof b, "%s %08x: %s", hook, id, why);
    g_answerStop = b;
    siglongjmp(g_callJmp, 4);
}
// The next recorded helper call, which must be `hook` on helper `h` with id `id`.
const ts::Call& answer(const char* hook, uint64_t h, uint32_t id) {
    if (g_answerAt == g_answers.size()) answerStop(hook, id, "not recorded");
    const ts::Call& c = *g_answers[g_answerAt++];
    uint32_t rid;
    std::memcpy(&rid, c.pre_dump("id").data(), 4);
    if (c.hook->name != hook || rid != id) answerStop(hook, id, ("recorded " + c.hook->name).c_str());
    if (c.pre_regs().rcx != h) answerStop(hook, id, "other helper");
    return c;
}

void mvSetFloat(uint64_t h, uint32_t id, float v) {
    if (!g_answering) return exe<void>(0x162d380, h, &id, v);
    if (answer("mv_float", h, id).pre_regs().xmm_u(2) != std::bit_cast<uint32_t>(v)) answerStop("mv_float", id, "value");
}
void mvSetFlag(uint64_t h, uint32_t id, bool v) {
    if (!g_answering) return exe<void>(0x162d430, h, (uint64_t)v, &id);
    if ((answer("mv_flag", h, id).pre_regs().rdx & 0xff) != v) answerStop("mv_flag", id, "value");
}
void mvSetBool(uint64_t h, uint32_t id, bool v) {
    if (!g_answering) return exe<void>(0x1630be0, h, &id, (uint64_t)v);
    if ((answer("mv_bool", h, id).pre_regs().r8 & 0xff) != v) answerStop("mv_bool", id, "value");
}
void mvTrigger(uint64_t h, uint32_t id) {
    if (!g_answering) return exe<void>(0x1615400, h, &id);
    answer("mv_trig", h, id);
}
bool mvGetFlag(uint64_t h, uint32_t id) {
    if (!g_answering) return exe<uint8_t>(0x16156b0, h, &id);
    return answer("mv_getflag", h, id).post_regs().rax & 0xff;
}
float mvGetFloat(uint64_t h, uint32_t id) {
    if (!g_answering) return exe<float>(0x16157e0, h, &id);
    return answer("mv_getfloat", h, id).post_regs().xmm_f(0);
}
void mvSetClip(uint64_t h, uint32_t id, uint64_t clip) {
    if (!g_answering) return exe<void>(0x162d2c0, h, clip, &id);
    if (answer("mv_clip", h, id).pre_regs().rdx != clip) answerStop("mv_clip", id, "clip");
}
void mvSetClipSet(uint64_t h, uint32_t var, uint32_t set) { exe<void>(0x1630a50, h, &set, &var); }

// A single-stepped call (--trace) does not step through the host's answers: EFLAGS.TF off while one runs.
struct NoStep {
    bool on;
    NoStep() {
        uint64_t f;
        asm volatile("pushfq\npop %0" : "=r"(f));
        on = f & 0x100;
        if (on) asm volatile("pushfq\nandq $-0x101, (%%rsp)\npopfq" ::: "cc");
    }
    ~NoStep() {
        if (on) asm volatile("pushfq\norq $0x100, (%%rsp)\npopfq" ::: "cc");
    }
};
// the exe's helper functions as answered by the hosts above (--answers)
MSABI void exeSetFloat(uint64_t h, const uint32_t* id, float v) { NoStep n; mvSetFloat(h, *id, v); }
MSABI void exeSetFlag(uint64_t h, uint64_t v, const uint32_t* id) { NoStep n; mvSetFlag(h, *id, v & 0xff); }
MSABI void exeSetBool(uint64_t h, const uint32_t* id, uint64_t v) { NoStep n; mvSetBool(h, *id, v & 0xff); }
MSABI void exeTrigger(uint64_t h, const uint32_t* id) { NoStep n; mvTrigger(h, *id); }
MSABI uint64_t exeGetFlag(uint64_t h, const uint32_t* id) { NoStep n; return mvGetFlag(h, *id); }
MSABI float exeGetFloat(uint64_t h, const uint32_t* id) { NoStep n; return mvGetFloat(h, *id); }
MSABI void exeSetClip(uint64_t h, uint64_t clip, const uint32_t* id) { NoStep n; mvSetClip(h, *id, clip); }
void patchAnswers() {
    run::patch_jump(0x162d380, (const void*)&exeSetFloat);
    run::patch_jump(0x162d430, (const void*)&exeSetFlag);
    run::patch_jump(0x1630be0, (const void*)&exeSetBool);
    run::patch_jump(0x1615400, (const void*)&exeTrigger);
    run::patch_jump(0x16156b0, (const void*)&exeGetFlag);
    run::patch_jump(0x16157e0, (const void*)&exeGetFloat);
    run::patch_jump(0x162d2c0, (const void*)&exeSetClip);
}

}  // namespace tse::pedtask

int main(int argc, char** argv) {
    PedFixture physicsFixture(tse::pedphys::cameraHeading,tse::pedphys::cameraPitch);tse::traffic::TrafficServiceScope physicsServices(physicsFixture);
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> [--snap file] [--missing out] [--trace out] "
                     "[--calls N] [--call-index N] [--hook name] [--lifted] [--answers] [--translation] [--loop out [--access out]]\n",
                     argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    size_t maxCalls = SIZE_MAX;
    size_t callIndex = SIZE_MAX;
    const char *snapPath = nullptr, *missingOut = nullptr, *traceOut = nullptr, *jobOut = nullptr, *accessOut = nullptr,
               *loopOut = nullptr;
    std::string hookName = "pp_process";
    bool lifted = false, answers = false, translation = false;
    for (int i = 3; i < argc; i += 2) {
        if (!std::strcmp(argv[i], "--lifted") || !std::strcmp(argv[i], "--answers") ||
            !std::strcmp(argv[i], "--translation")) {
            (argv[i][2] == 'l' ? lifted : argv[i][2] == 'a' ? answers : translation) = true;
            i--;
            continue;
        }
        if (i + 1 == argc) {
            std::fprintf(stderr, "option %s needs a value\n", argv[i]);
            return 2;
        }
        if (!std::strcmp(argv[i], "--calls")) maxCalls = std::strtoull(argv[i + 1], nullptr, 0);
        else if (!std::strcmp(argv[i], "--call-index")) callIndex = std::strtoull(argv[i + 1], nullptr, 0);
        else if (!std::strcmp(argv[i], "--snap")) snapPath = argv[i + 1];
        else if (!std::strcmp(argv[i], "--missing")) missingOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--trace")) traceOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--job")) jobOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--hook")) hookName = argv[i + 1];
        else if (!std::strcmp(argv[i], "--access")) accessOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--loop")) loopOut = argv[i + 1];
        else {
            std::fprintf(stderr, "unknown option %s\n", argv[i]);
            return 2;
        }
    }
    if(callIndex!=SIZE_MAX&&(jobOut||loopOut)) {
        std::fprintf(stderr,"--call-index selects per-call replay; it cannot select a collider job or persistent loop\n");
        return 2;
    }
    auto rec = ts::Recording::load(argv[1]);
    load_images(argv[2]);
    bindWin32();
    g_live = rec.image_base;
    if (hookName == "pp_mover") {
        // vf +0x210's tail 0xc15d50 is the engine's anim side (tse::pedphys::animAfterMover): return at once
        uint8_t* p = (uint8_t*)(g_exe.base + 0xc15d50);
        mprotect((void*)((uint64_t)p & ~0xfffull), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC);
        *p = 0xc3;
    }
    // 0x701cb0 asks vf +0x10 of the object at .data 0x3e0c630, which lives in another module (not in the memory
    // dump); false, as in the vehicle and traffic recordings (docs/re-gta/vehicles.md)
    run::patch_jump(0x701cb0, (const void*)&stub_zero);
    if (answers) tse::pedtask::patchAnswers(), g_answering = true;
    std::vector<SnapPage> snap = snapPath ? loadSnap(snapPath) : std::vector<SnapPage>{};
    std::set<uint64_t> snapData;  // .data pages the snapshot holds (mapped addresses)
    for (auto& s : snap)
        if (in_live(s.addr)) snapData.insert(s.addr - g_live + g_exe.base);

    static char altstack[1 << 16];
    stack_t ss = {altstack, 0, sizeof altstack};
    sigaltstack(&ss, nullptr);
    struct sigaction sa = {};
    sa.sa_sigaction = on_segv;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    struct sigaction sf = {};
    sf.sa_sigaction = on_fpe;
    sf.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigaction(SIGFPE, &sf, nullptr);
    struct sigaction st = {};
    st.sa_sigaction = on_trap;
    st.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGTRAP, &st, nullptr);
    struct sigaction sal = {};
    sal.sa_sigaction = on_alarm;
    sal.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGALRM, &sal, nullptr);
    if (traceOut) g_trace = (uint8_t*)calloc(g_exe.size / 8 + 1, 1);
    thread_setup();
    simd::setcsr(tse::kGtaMxcsr);
    tse::pedphys::tebOnce();
    std::memcpy(tse::pedphys::g_teb + 0x58, gd::g_teb + 0x58, 8);
    // the game thread's TLS block at its recorded address (pp_process's tls dump; the snapshot holds the rest)
    for (auto& c : rec.calls("pp_process"))
        for (auto* d : memory_dumps(*c.pre))
            if (label_of(c, d->id) == "tls")
                for (auto& slot : gd::g_tls_slots) slot = d->addr;
    if (!rec.calls("pp_process").empty() && gd::g_tls_slots[0] == (uint64_t)gd::g_tls_block) {
        std::fprintf(stderr, "%s: pp_process has no tls dump (pedphys.spec from 0506c56a)\n", argv[1]);
        return 2;
    }
    g_dataPristine.assign((const uint8_t*)(g_exe.base + kDataLo), (const uint8_t*)(g_exe.base + kDataHi));

    auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
    std::vector<ts::Call> nested;
    for (auto& [id, h] : rec.hooks)
        if (h.name != hookName && h.name != "frame")
            for (auto& c : rec.calls(h.name))
                if (c.pre) nested.push_back(c);
    std::sort(nested.begin(), nested.end(), [&](auto& a, auto& b) { return idx(a.pre) < idx(b.pre); });

    if (jobOut) return runJobs(rec, jobOut);
    if (loopOut) {
        int rc = runLoop(rec, snap, loopOut, accessOut ? std::fopen(accessOut, "w") : nullptr, traceOut != nullptr);
        writeMissing(missingOut);
        if (traceOut) writeTrace(traceOut);
        return rc;
    }
    auto calls = rec.calls(hookName);
    if(callIndex!=SIZE_MAX) {
        if(callIndex>=calls.size()) {
            std::fprintf(stderr,"--call-index %zu is outside %zu %s calls\n",callIndex,calls.size(),hookName.c_str());
            return 2;
        }
        auto selected=calls[callIndex];calls.assign(1,selected);
        std::printf("selected %s call-index %zu frame %lu\n",hookName.c_str(),callIndex,(unsigned long)selected.frame);
    }
    if (lifted) return runLifted(rec, calls, nested, snap, snapData, maxCalls);
    uint64_t entry = calls.empty() ? 0 : calls[0].hook->rva;
    std::map<std::string, uint64_t> reached;
    std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
    std::map<uint64_t, std::vector<uint64_t>> faultRing;
    struct PostCmp {
        uint64_t calls = 0, differ = 0;
        std::map<uint32_t, uint64_t> words;
        std::map<uint32_t, std::array<uint32_t, 3>> first;  // word -> frame, traced value, recorded value
    };
    std::map<std::string, PostCmp> postCmp;  // returned calls: memory after the original code vs the post dumps
    std::map<std::string, uint64_t> answerStops;  // --answers: calls a helper call or the translation stopped
    size_t n = 0, ran = 0;
    for (auto& c : calls) {
        if (n++ == maxCalls) break;
        std::vector<const ts::Dump*> dumps;
        std::set<std::string> inside;
        g_answers.clear(), g_answerAt = 0;
        for (auto& d : nested) {
            if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
            inside.insert(d.hook->name);
            if (d.hook->name.starts_with("mv_")) g_answers.push_back(&d);
            for (auto* x : memory_dumps(*d.pre)) dumps.push_back(x);
        }
        for (auto& s : inside) reached[s]++;
        for (auto* x : memory_dumps(*c.pre)) dumps.push_back(x);
        Memory m;
        m.map(snap, dumps);
        mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
        for (uint64_t p : snapData) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
        auto& r = c.pre_regs();
        Args a = {r.rcx, r.rdx, r.r8, r.r9, {}, g_exe.base + entry, traceOut != nullptr, 0};
        for (int i = 0; i < 4; i++) std::memcpy(a.xmm[i], r.xmm[i], 16);
        std::memcpy(a.xmmHi, r.xmm[4], sizeof a.xmmHi);
        g_prev = 0;
        int code = sigsetjmp(g_callJmp, 1);
        if (code == 0) {
            hangAfter(traceOut ? kTraceCallMs : kCallMs);
            if (translation) translate(c.hook->name, r);
            else invoke(&a);
            hangAfter(0);
            if (g_answering && g_answerAt < g_answers.size()) {
                auto& next = *g_answers[g_answerAt];
                uint32_t id;
                std::memcpy(&id, next.pre_dump("id").data(), 4);
                tse::pedtask::answerStop(next.hook->name.c_str(), id, "recorded, not made");
            }
            ran++;
            if (c.post)
                for (auto* d : memory_dumps(*c.post)) {
                    std::vector<uint8_t> want(d->data.begin(), d->data.end());
                    const uint8_t* got = in_live(d->addr) ? (uint8_t*)(g_exe.base + (d->addr - g_live)) : (uint8_t*)d->addr;
                    rebase(want.data(), want.size(), d->addr);
                    PostCmp& pc = postCmp[label_of(c, d->id)];
                    pc.calls++;
                    bool same = true;
                    for (uint32_t w = 0; w + 4 <= want.size(); w += 4)
                        if (std::memcmp(got + w, want.data() + w, 4) != 0) {
                            if (pc.words[w]++ == 0) {
                                auto& e = pc.first[w];
                                e[0] = (uint32_t)c.frame;
                                std::memcpy(&e[1], got + w, 4), std::memcpy(&e[2], want.data() + w, 4);
                            }
                            same = false;
                        }
                    if (!same) pc.differ++;
                }
        } else if (code == 4) {
            answerStops[g_answerStop]++;
        } else if (code != 1) {
            char k[96];
            std::snprintf(k, sizeof k, code == 2 ? "translation unreached %#lx" : "translation bad target at %#lx",
                          (unsigned long)g_liftSite);
            answerStops[k]++;
        } else {
            uint64_t rva = g_faultRip - g_exe.base;
            if (faults[{rva, g_faultAddr}]++ == 0)
                for (uint32_t k = 0; k < 64; ++k) faultRing[rva].push_back(g_ring[(g_ringAt + k) % 64]);
        }
        mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_READ | PROT_WRITE | PROT_EXEC);
        for (auto [lo, hi] : g_extra) munmap((void*)lo, hi - lo);
        g_extra.clear();
        m.unmap();
    }
    size_t total = std::min(maxCalls, calls.size());
    std::printf("%zu calls, %zu returned, %zu snapshot pages, %zu missing pages\n", total, ran, snap.size(),
                g_missing.size());
    for (auto& [name, k] : reached) std::printf("hook %s inside %lu calls\n", name.c_str(), (unsigned long)k);
    for (auto& [label, pc] : postCmp) {
        std::printf("post %s: %lu returned calls, %lu differ from the recording", label.c_str(), (unsigned long)pc.calls,
                    (unsigned long)pc.differ);
        std::vector<std::pair<uint64_t, uint32_t>> top;
        for (auto [w, k] : pc.words) top.push_back({k, w});
        std::sort(top.rbegin(), top.rend());
        for (size_t i = 0; i < top.size() && i < 12; i++)
            std::printf("%s +0x%x:%lu", i ? "" : ";", top[i].second, (unsigned long)top[i].first);
        std::printf("\n");
        for (size_t i = 0; i < top.size() && i < 12; i++) {
            auto& e = pc.first[top[i].second];
            std::printf("  +0x%x first at frame %u: traced %08x recorded %08x\n", top[i].second, e[0], e[1], e[2]);
        }
    }
    for (auto& [why, k] : answerStops) std::printf("stopped: %s in %lu calls\n", why.c_str(), (unsigned long)k);
    for (auto& [key, k] : faults)
        std::printf("fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first,
                    (unsigned long)key.second, (unsigned long)k);
    writeMissing(missingOut);
    if (traceOut) {
        for (auto& [rva, ring] : faultRing) {
            std::printf("last instructions before the fault at %#lx:", (unsigned long)rva);
            for (uint64_t x : ring) std::printf(" %lx", (unsigned long)x);
            std::printf("\n");
        }
        writeTrace(traceOut);
    }
    return 0;
}
