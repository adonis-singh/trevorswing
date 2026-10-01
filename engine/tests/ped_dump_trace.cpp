// Which code GTA's ped ProcessPhysics 0x1b67620 executes for the player, and which memory it needs: every recorded
// pp_process call is run on the original code in the mapped dump (gta_dump.h). Memory per call: the pages of the
// snapshot (pages read from the live game after the recording, --snap), then the call's pre dumps and the pre
// dumps of every hook call recorded inside it (outer ones last, so they win); other heap pages are mapped zeroed
// and .data pages hold the dump's values, both listed as missing (--missing, live addresses, for the next snapshot
// round). The camera-mode query 0x1b5f3d0 and the control getter 0x1b806f0 return the values recorded inside the
// call, in order (0 / a zeroed block when the recording has none left). A fault outside that memory ends the call
// and is counted by RVA.
//   tse_ped_dump_trace <recording dir> <GTA5_Enhanced.dump.exe> [--hook name (pp_process)] [--snap file]
//                      [--missing out] [--trace out] [--calls N] [--lifted]
// --snap file: records {u64 live address, u64 1 if unreadable in the game, 4096 bytes}.
// --trace out: single-steps the calls and writes one executed RVA per line; prints the indirect call targets.
// --lifted: runs each call on the original code and on the translation (pedphys::processPhysics, with --hook pp_post
// pedphys::postPhysics, with --hook pp_ground pedphys::groundUpdate), compares.
// --loop out: the whole physics step on persistent memory (runLoop): which inputs other GTA code writes.
#include <algorithm>
#include <csetjmp>
#include <dlfcn.h>
#include <csignal>
#include <set>
#include <ucontext.h>

#include "gta_dump.h"
#include "../src/physics/ped/pedphys.h"

namespace {

using namespace gd;

constexpr uint64_t kModeQuery = 0x1b5f3d0, kControl = 0x1b806f0;
constexpr uint64_t kDataLo = 0x286a000, kDataHi = 0x4fac000;
std::vector<uint64_t> g_modeAnswers, g_controlAnswers;
size_t g_modeNext = 0, g_controlNext = 0;
alignas(16) uint8_t g_zeroControl[0x10000];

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
std::vector<uint64_t> g_reprotect;

void on_segv(int, siginfo_t* si, void* ctx) {
    auto* uc = (ucontext_t*)ctx;
    uint64_t rip = uc->uc_mcontext.gregs[REG_RIP];
    uint64_t a = (uint64_t)si->si_addr;
    uint64_t page = a & ~0xfffull;
    if (g_accessOn && g_accessPages.count(page)) {
        bool write = uc->uc_mcontext.gregs[REG_ERR] & 2;
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        uint32_t v = 0;
        std::memcpy(&v, (void*)a, (a & 0xfff) <= 0xffc ? 4 : 1);
        g_firstAccess.emplace(a, Access{write, rip, v});
        g_reprotect.push_back(page);
        uc->uc_mcontext.gregs[REG_EFL] |= 0x100;
        return;
    }
    if (a >= g_exe.base + kDataLo && a < g_exe.base + kDataHi) {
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
        return;
    }
    g_faultRip = rip;
    g_faultAddr = a;
    siglongjmp(g_callJmp, 1);
}

// A call running longer than kCallSeconds (kTraceCallSeconds single-stepped) ends as a fault at the instruction it
// was on, address kHangAddr.
constexpr unsigned kCallSeconds = 2, kTraceCallSeconds = 30;
constexpr uint64_t kHangAddr = 0xdead;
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

// Single steps, and the int3 written at the two stubbed entries (rip is one past it): return the next answer.
void on_trap(int, siginfo_t*, void* ctx) {
    auto& gr = ((ucontext_t*)ctx)->uc_mcontext.gregs;
    uint64_t rip = gr[REG_RIP];
    if (!g_reprotect.empty()) {
        for (uint64_t p : g_reprotect) mprotect((void*)p, 0x1000, PROT_NONE);
        g_reprotect.clear();
        if (!g_trace) gr[REG_EFL] &= ~0x100ll;
    }
    for (auto [entry, answers, next] : {std::tuple{kModeQuery, &g_modeAnswers, &g_modeNext},
                                        std::tuple{kControl, &g_controlAnswers, &g_controlNext}})
        if (rip == g_exe.base + entry + 1) {
            uint64_t v = *next < answers->size() ? (*answers)[(*next)++]
                                                 : (entry == kControl ? (uint64_t)g_zeroControl : 0);
            gr[REG_RAX] = (long long)v;
            uint64_t sp = gr[REG_RSP];
            gr[REG_RIP] = (long long)*(uint64_t*)sp;
            gr[REG_RSP] = (long long)(sp + 8);
            // the next trap comes after the instruction at the return address: mark it here
            uint64_t back = *(uint64_t*)sp - g_exe.base;
            if (g_trace) {
                g_trace[entry >> 3] |= 1 << (entry & 7);
                g_trace[back >> 3] |= 1 << (back & 7);
            }
            g_prev = 0;
            return;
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
// succeed at once.
MSABI uint64_t stub_wait(uint64_t, uint32_t) { return 0; }  // WAIT_OBJECT_0
MSABI void stub_cs(void*) {}
MSABI uint64_t stub_one() { return 1; }
MSABI uint64_t stub_qpc(int64_t* t) {
    *t = 0;
    return 1;
}

void bindWin32() {
    pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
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
};

__attribute__((noinline)) void invoke(Args* a) {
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
        "and $-16, %%rsp\n"
        "sub $0x40, %%rsp\n"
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
                if (!snapPages.count(p)) g_missing.insert(p);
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
            if (s.unreadable) continue;
            uint8_t* dst = in_live(s.addr) ? (uint8_t*)(g_exe.base + (s.addr - g_live)) : (uint8_t*)s.addr;
            std::memcpy(dst, s.data, 0x1000);
            rebase(dst, 0x1000, s.addr);
        }
        for (auto* d : dumps) {
            uint8_t* dst = in_live(d->addr) ? (uint8_t*)(g_exe.base + (d->addr - g_live)) : (uint8_t*)d->addr;
            std::memcpy(dst, d->data.data(), d->data.size());
            rebase(dst, d->data.size(), d->addr);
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
            Args a = {(uint64_t)jobCopy, 0, 0, 0, {}, g_exe.base + 0x1077ec0, 0, 0};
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

// --lifted: each call on the original code, then on the translation (processPhysics or postPhysics) from the same memory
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
        std::vector<uint64_t> modes, controls;
        for (auto& d : nested) {
            if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
            if (d.hook->name == "pp_q1b5f3d0" && d.post) modes.push_back(d.post_regs().rax & 0xff);
            if (d.hook->name == "pp_q1b806f0" && d.post) controls.push_back(d.post_regs().rax);
            for (auto* x : memory_dumps(*d.pre)) dumps.push_back(x);
        }
        for (auto* x : memory_dumps(*c.pre)) dumps.push_back(x);
        auto& r = c.pre_regs();
        Memory m;
        auto setUp = [&] {
            restoreData(snapData);
            m.map(snap, dumps);
            g_modeAnswers = modes;
            g_controlAnswers = controls;
            g_modeNext = g_controlNext = 0;
            std::memset(g_zeroControl, 0, sizeof g_zeroControl);
            tse::pedphys::g_3e31acc = *(uint32_t*)(g_exe.base + 0x3e31acc);
            tse::pedphys::g_3e31b2e = *(uint8_t*)(g_exe.base + 0x3e31b2e);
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
        bool ok = sigsetjmp(g_callJmp, 1) == 0;
        if (ok) alarm(kCallSeconds), invoke(&a), alarm(0);
        auto want = ok ? capture(m.runs, snapData) : decltype(capture(m.runs, snapData)){};
        tearDown();
        if (!ok) {
            origFault++;
            continue;
        }
        setUp();
        float dt;
        std::memcpy(&dt, r.xmm[1], 4);
        uint8_t al = 0;
        int code = sigsetjmp(g_callJmp, 1);
        bool post = c.hook->name == "pp_post", ground = c.hook->name == "pp_ground";
        if (code == 0) alarm(kCallSeconds);
        if (code == 0 && post) tse::pedphys::postPhysics(r.rcx, r.rdx, r.r8);
        if (code == 0 && ground) tse::pedphys::groundUpdate(r.rcx, r.rdx);
        if (code == 0 && !post && !ground) al = tse::pedphys::processPhysics(r.rcx, dt, r.r8, r.r9);
        alarm(0);
        post = post || ground;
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
            else std::snprintf(k, sizeof k, "bad target %#lx at %#lx", (unsigned long)g_liftTarget, (unsigned long)g_liftSite);
            liftStops[k]++;
            continue;
        }
        bool eq = post || al == (uint8_t)a.ret;
        if (!eq) diffWords["al"]++;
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

// --loop out: the player's physics step on persistent memory, in recorded order: ProcessPhysics (translation), the
// integration job for the player's collider (translation, on a one-collider copy of the job pj_vel ran in), the
// write-back and the ground update 0x1b50640 (translations). Before each call, memory is compared with
// the call's pre dumps (4-byte words), then the dumps are applied. A word that differs was written outside these
// four functions between the calls: an input the engine's host must produce. Writes per word: hook label +offset
// calls differing, calls compared, first (previous-step value, recorded value).
int runLoop(const ts::Recording& rec, const std::vector<SnapPage>& snap, const char* out) {
    auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
    std::vector<ts::Call> events, nested, jobs = rec.calls("pj_job");
    for (const char* h : {"pp_process", "pj_vel", "pp_post", "pp_ground"})
        for (auto& c : rec.calls(h))
            if (c.pre && c.post) events.push_back(c);
    for (const char* h : {"pp_prestep", "pp_angvel", "pp_desvel", "pp_apply", "pp_q1b5f3d0", "pp_q1b806f0"})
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
        if (in_live(s.addr)) track((uint64_t)dst(s.addr));
    for (auto* d : all)
        for (size_t k = 0; k < d->data.size();) {
            uint64_t a = (uint64_t)dst(d->addr) + k;
            size_t o = a & 0xfff, n = std::min<size_t>(0x1000 - o, d->data.size() - k);
            std::memset(track(a & ~0xfffull).covered.data() + o, 1, n);
            k += n;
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
        std::memcpy(dst(d->addr), d->data.data(), d->data.size());
        rebase(dst(d->addr), d->data.size(), d->addr);
    };
    struct Word {
        uint64_t differ = 0, compared = 0;
        uint32_t got = 0, want = 0;
        uint64_t frame = 0;
    };
    std::map<std::string, Word> words;
    std::map<std::string, uint64_t> stops, ran;
    auto compare = [&](const ts::Call& c, const ts::Dump* d) {
        std::vector<uint8_t> want = d->data;
        rebase(want.data(), want.size(), d->addr);
        const uint8_t* got = dst(d->addr);
        for (uint32_t o = 0; o + 4 <= want.size(); o += 4) {
            char k[96];
            std::snprintf(k, sizeof k, "%s %s +0x%x", c.hook->name.c_str(), label_of(c, d->id).c_str(), o);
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
        std::vector<uint64_t> modes, controls;
        if (h == "pp_process")
            for (auto& d : nested) {
                if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
                if (d.hook->name == "pp_q1b5f3d0" && d.post) modes.push_back(d.post_regs().rax & 0xff);
                if (d.hook->name == "pp_q1b806f0" && d.post) controls.push_back(d.post_regs().rax);
                for (auto* x : memory_dumps(*d.pre)) apply(x);
            }
        if (h != "pj_vel")
            for (auto* d : memory_dumps(*c.pre)) apply(d);
        g_modeAnswers = modes, g_controlAnswers = controls;
        g_modeNext = g_controlNext = 0;
        std::memset(g_zeroControl, 0, sizeof g_zeroControl);
        tse::pedphys::g_3e31acc = *(uint32_t*)(g_exe.base + 0x3e31acc);
        tse::pedphys::g_3e31b2e = *(uint8_t*)(g_exe.base + 0x3e31b2e);
        float dt;
        std::memcpy(&dt, r.xmm[1], 4);
        int code = sigsetjmp(g_callJmp, 1);
        if (code == 0) {
            alarm(kCallSeconds);
            if (h == "pp_process") tse::pedphys::processPhysics(r.rcx, dt, r.r8, r.r9);
            else if (h == "pp_post") tse::pedphys::postPhysics(r.rcx, r.rdx, r.r8);
            else if (h == "pp_ground") tse::pedphys::groundUpdate(r.rcx, r.rdx);
            else {
                counter = 0, index = 0, array = r.rcx, outFlag = 0;
                auto jb = job->pre_dump("job");
                std::memcpy(jobCopy, jb.data(), sizeof jobCopy);
                auto put = [](size_t o, uint64_t val, size_t n) { std::memcpy(jobCopy + o, &val, n); };
                put(0x90, (uint64_t)&counter, 8), put(0x98, 1, 4), put(0xa0, (uint64_t)&index, 8);
                put(0xa8, (uint64_t)&array, 8), put(0xe0, (uint64_t)&outFlag, 8);
                tse::pedphys::colliderJob((uint64_t)jobCopy);
            }
            alarm(0);
            ran[h]++;
        } else {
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
    std::printf("%zu words compared, %lu differ at least once -> %s\n", words.size(), (unsigned long)differ, out);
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

typedef __m128(MSABI* CameraAngle)(uint64_t);

uint64_t slot(uint64_t obj, uint32_t off) { return *(uint64_t*)(*(uint64_t*)obj + off) - g_exe.base; }

uint64_t motionTask(uint64_t ped) {
    uint64_t task = *(uint64_t*)(ped + 0x1898);
    if ((*(uint8_t*)(ped + 0x1092) & 4) || !task) liftBadTarget(0x1b38e00, 0);
    return task;
}
void angVel(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    if (slot(task, 0x2c0) != 0x18f2590) liftBadTarget(0x1b62201, slot(task, 0x2c0));
    desiredAngularVelocity(task, out, matrix, dt);
}
void desVel(uint64_t task, uint64_t out, uint64_t matrix, float dt) {
    uint64_t f = slot(task, 0x248);
    if (f == 0x18eff30) desiredVelocity(task, out, matrix, dt);
    else if (f == 0x1910bc0) rootDesiredVelocity(task, out, matrix, dt);
    else liftBadTarget(0x1b62349, f);
}
uint64_t platformVf398(uint64_t p) { liftBadTarget(0x1b6223c, slot(p, 0x398)); }
__m128 cameraHeading(uint64_t ped) { return ((CameraAngle)(g_exe.base + 0x15f120))(ped); }
__m128 cameraPitch(uint64_t ped) { return ((CameraAngle)(g_exe.base + 0x15f480))(ped); }
uint64_t cameraModeQuery(uint64_t, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
    return g_modeNext < g_modeAnswers.size() ? g_modeAnswers[g_modeNext++] : 0;
}
uint64_t playerControl(uint64_t) {
    return g_controlNext < g_controlAnswers.size() ? g_controlAnswers[g_controlNext++] : (uint64_t)g_zeroControl;
}

}  // namespace tse::pedphys

int main(int argc, char** argv) {
    if (argc < 3) {
        std::fprintf(stderr,
                     "usage: %s <recording dir> <GTA5_Enhanced.dump.exe> [--snap file] [--missing out] [--trace out] "
                     "[--calls N] [--hook name] [--lifted] [--access out]\n",
                     argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    size_t maxCalls = SIZE_MAX;
    const char *snapPath = nullptr, *missingOut = nullptr, *traceOut = nullptr, *jobOut = nullptr, *accessOut = nullptr,
               *loopOut = nullptr;
    std::string hookName = "pp_process";
    bool lifted = false;
    for (int i = 3; i < argc; i += 2) {
        if (!std::strcmp(argv[i], "--lifted")) {
            lifted = true;
            i--;
            continue;
        }
        if (i + 1 == argc) {
            std::fprintf(stderr, "option %s needs a value\n", argv[i]);
            return 2;
        }
        if (!std::strcmp(argv[i], "--calls")) maxCalls = std::strtoull(argv[i + 1], nullptr, 0);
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
    auto rec = ts::Recording::load(argv[1]);
    load_images(argv[2]);
    bindWin32();
    g_live = rec.image_base;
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
    struct sigaction st = {};
    st.sa_sigaction = on_trap;
    st.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGTRAP, &st, nullptr);
    struct sigaction sal = {};
    sal.sa_sigaction = on_alarm;
    sal.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGALRM, &sal, nullptr);
    if (traceOut) g_trace = (uint8_t*)calloc(g_exe.size / 8 + 1, 1);
    for (uint64_t e : {kModeQuery, kControl}) {
        uint8_t* p = (uint8_t*)(g_exe.base + e);
        mprotect((void*)((uint64_t)p & ~0xfffull), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC);
        *p = 0xcc;
    }
    thread_setup();
    _mm_setcsr(tse::pedphys::kGtaMxcsr);
    tse::pedphys::tebOnce();
    std::memcpy(tse::pedphys::g_teb + 0x58, gd::g_teb + 0x58, 8);
    g_dataPristine.assign((const uint8_t*)(g_exe.base + kDataLo), (const uint8_t*)(g_exe.base + kDataHi));

    auto idx = [&](const ts::CallRecord* r) { return static_cast<size_t>(r - rec.records.data()); };
    std::vector<ts::Call> nested;
    for (auto& [id, h] : rec.hooks)
        if (h.name != hookName && h.name != "frame")
            for (auto& c : rec.calls(h.name))
                if (c.pre) nested.push_back(c);
    std::sort(nested.begin(), nested.end(), [&](auto& a, auto& b) { return idx(a.pre) < idx(b.pre); });

    if (jobOut) return runJobs(rec, jobOut);
    if (loopOut) return runLoop(rec, snap, loopOut);
    auto calls = rec.calls(hookName);
    if (lifted) return runLifted(rec, calls, nested, snap, snapData, maxCalls);
    uint64_t entry = calls.empty() ? 0 : calls[0].hook->rva;
    std::map<std::string, uint64_t> reached;
    std::map<std::pair<uint64_t, uint64_t>, uint64_t> faults;  // (rip rva, address) -> calls
    std::map<uint64_t, std::vector<uint64_t>> faultRing;
    struct PostCmp {
        uint64_t calls = 0, differ = 0;
        std::map<uint32_t, uint64_t> words;
    };
    std::map<std::string, PostCmp> postCmp;  // returned calls: memory after the original code vs the post dumps
    size_t n = 0, ran = 0;
    FILE* accessFile = accessOut ? std::fopen(accessOut, "w") : nullptr;
    for (auto& c : calls) {
        if (n++ == maxCalls) break;
        std::vector<const ts::Dump*> dumps;
        g_modeAnswers.clear();
        g_controlAnswers.clear();
        g_modeNext = g_controlNext = 0;
        std::set<std::string> inside;
        for (auto& d : nested) {
            if (d.pre->tid != c.pre->tid || idx(d.pre) < idx(c.pre) || idx(d.pre) > idx(c.post)) continue;
            inside.insert(d.hook->name);
            if (d.hook->name == "pp_q1b5f3d0" && d.post) g_modeAnswers.push_back(d.post_regs().rax & 0xff);
            if (d.hook->name == "pp_q1b806f0" && d.post) g_controlAnswers.push_back(d.post_regs().rax);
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
        std::memset(g_zeroControl, 0, sizeof g_zeroControl);
        g_prev = 0;
        if (accessFile) {
            g_accessPages.clear();
            g_firstAccess.clear();
            for (auto [lo, hi] : m.runs)
                for (uint64_t p = lo; p < hi; p += 0x1000) g_accessPages.insert(p);
            for (uint64_t p : snapData) g_accessPages.insert(p);
            for (uint64_t p : g_accessPages) mprotect((void*)p, 0x1000, PROT_NONE);
            g_accessOn = true;
        }
        if (sigsetjmp(g_callJmp, 1) == 0) {
            alarm(traceOut ? kTraceCallSeconds : kCallSeconds);
            invoke(&a);
            alarm(0);
            if (accessFile) {
                g_accessOn = false;
                for (uint64_t p : g_accessPages) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
                // roots: ped, [ped+0x50], collider, instance, archetype, bound, motion task
                auto q = [](uint64_t a) { return *(uint64_t*)a; };
                uint64_t ped = r.rcx, p50 = q(ped + 0x50), col = q(p50 + 0x50), inst = q(ped + 0x30),
                         arch = q(inst + 0x10), bound = q(arch + 0x20), task = q(ped + 0x1898);
                std::fprintf(accessFile,
                             "call %zu frame %llu base %lx ped %lx p50 %lx col %lx inst %lx arch %lx bound %lx task %lx\n",
                             n - 1, (unsigned long long)c.frame, (unsigned long)g_live, ped, p50, col, inst, arch, bound,
                             task);
                for (auto* d : memory_dumps(*c.pre))
                    std::fprintf(accessFile, "D %s %lx %zx\n", label_of(c, d->id).c_str(), (unsigned long)d->addr,
                                 d->data.size());
                static bool pagesOut = false;
                if (!pagesOut) {  // memory of every page the first call touched, for pointer paths
                    pagesOut = true;
                    std::set<uint64_t> pages;
                    for (auto& [addr, wr] : g_firstAccess) pages.insert(addr & ~0xfffull);
                    for (uint64_t o : {ped, p50, col, inst, arch, bound, task})
                        for (uint64_t k = 0; k < 0x1a00; k += 0x1000) pages.insert((o + k) & ~0xfffull);
                    for (uint64_t pg : pages) {
                        if (!g_accessPages.count(pg) && !in_image(pg)) continue;
                        uint64_t live = in_image(pg) ? pg - g_exe.base + g_live : pg;
                        std::fprintf(accessFile, "P %lx ", (unsigned long)live);
                        for (int k = 0; k < 0x1000; k++) std::fprintf(accessFile, "%02x", ((uint8_t*)pg)[k]);
                        std::fprintf(accessFile, "\n");
                    }
                }
                for (auto& [addr, wr] : g_firstAccess) {
                    uint64_t live = addr >= g_exe.base && addr < g_exe.base + g_exe.size ? addr - g_exe.base + g_live : addr;
                    std::fprintf(accessFile, "%c %lx %lx %08x\n", wr.write ? 'W' : 'R', (unsigned long)live,
                                 (unsigned long)(in_image(wr.rip) ? wr.rip - g_exe.base : wr.rip), wr.value);
                }
            }
            ran++;
            if (c.post)
                for (auto* d : memory_dumps(*c.post)) {
                    std::vector<uint8_t> want = d->data;
                    const uint8_t* got = in_live(d->addr) ? (uint8_t*)(g_exe.base + (d->addr - g_live)) : (uint8_t*)d->addr;
                    rebase(want.data(), want.size(), d->addr);
                    PostCmp& pc = postCmp[label_of(c, d->id)];
                    pc.calls++;
                    bool same = true;
                    for (uint32_t w = 0; w + 4 <= want.size(); w += 4)
                        if (std::memcmp(got + w, want.data() + w, 4) != 0) {
                            pc.words[w]++;
                            same = false;
                        }
                    if (!same) pc.differ++;
                }
        } else {
            if (accessFile) {
                g_accessOn = false;
                for (uint64_t p : g_accessPages) mprotect((void*)p, 0x1000, PROT_READ | PROT_WRITE);
            }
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
    }
    for (auto& [key, k] : faults)
        std::printf("fault at rva %#lx address %#lx in %lu calls\n", (unsigned long)key.first,
                    (unsigned long)key.second, (unsigned long)k);
    if (accessFile) std::fclose(accessFile);
    if (missingOut) {
        FILE* f = std::fopen(missingOut, "w");
        for (uint64_t p : g_missing) std::fprintf(f, "%lx\n", (unsigned long)p);
        std::fclose(f);
    }
    if (traceOut) {
        FILE* f = std::fopen(traceOut, "w");
        uint64_t count = 0;
        for (uint64_t r = 0; r < g_exe.size; r++)
            if (g_trace[r >> 3] & (1 << (r & 7))) {
                std::fprintf(f, "%lx\n", (unsigned long)r);
                count++;
            }
        std::fclose(f);
        std::printf("trace: %lu distinct instructions -> %s\n", (unsigned long)count, traceOut);
        for (auto& [rva, ring] : faultRing) {
            std::printf("last instructions before the fault at %#lx:", (unsigned long)rva);
            for (uint64_t x : ring) std::printf(" %lx", (unsigned long)x);
            std::printf("\n");
        }
        for (auto& [site, ts] : g_icalls)
            for (uint64_t t : ts) {
                bool img = in_image(t);
                std::printf("icall %#lx -> %s%#lx\n", (unsigned long)site, img ? "rva " : "",
                            (unsigned long)(img ? t - g_exe.base : t));
            }
    }
    return 0;
}
