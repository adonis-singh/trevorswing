// Recorded CTaskVehicleCruiseNew state calls (gta-re/hook/specs/traffic.spec) replayed on GTA5_Enhanced's own code
// (the runtime dump mapped at its preferred base) and on the translation (engine/src/traffic/lifted.cpp), each from
// the call's recorded pre state, against the recorded post state. The recorded heap pages are mapped at their
// addresses; the image dumps go into the mapped image and from there into the translation's image ranges
// (tse::traffic::kImageGlobals). Path regions are paths.tsc's, in the slots the game had loaded (CPathFind +0x1640).
// Calls the translation leaves to the host (camera frame, sphere visibility, navmesh tests and probes, task and
// aligned allocations) are answered on both sides from the records of those calls inside the replayed call.
// A call is complete when both sides read only recorded memory and made only recorded host calls, and neither
// called rand (its state is per thread in ucrt and not recorded). For complete calls the exe's result must equal the
// recording (the recording is enough) and the translation's must equal both; bytes only the recording changed
// (neither side wrote them) are other threads' writes and are counted apart. Every call neither side abandoned is
// also compared translation against exe: both sides see the same inputs, unrecorded pages zero on both. Regd references are plain pointers on
// both sides (0x33e90 / 0x8ba40 / 0x33580 stubbed in the exe, as in tse_cruise_oracle).
// Only states 0 and 2 are translated; calls in other states are counted per state and event.
//   tse_cruise_replay <paths.tsc> <GTA5_Enhanced.dump.exe> <recording dir> [max calls]
#include <asm/prctl.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>

#include <xmmintrin.h>

#include <algorithm>
#include <climits>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../../tests/common/recording.h"
#include "../../tests/math/pe.h"
#include "tse/traffic.h"

using namespace tse;

namespace {

#define MS __attribute__((ms_abi))

constexpr uint64_t kPreferred = 0x140000000, kDataLo = 0x286a000, kDataHi = 0x4fac000;
const char* UCRT = "/Games/prefixes/gta5/pfx/drive_c/windows/system32/ucrtbase.dll";

thread_local uint8_t t_thread_data[4096];
MS uint64_t stub_zero() { return 0; }
MS void stub_void() {}
MS void* stub_tlsget(uint32_t) { return t_thread_data; }
MS void* ms_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MS void* ms_memcpy(void* d, const void* s, size_t n) { return std::memcpy(d, s, n); }
MS void* ms_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

pe::Image g_exe;
uint64_t g_live = 0;
bool inLive(uint64_t v) { return v >= g_live && v < g_live + g_exe.size; }
void rebase(uint8_t* p, size_t n, uint64_t addr) {
    for (size_t off = (8 - addr % 8) % 8; off + 8 <= n; off += 8) {
        uint64_t v;
        std::memcpy(&v, p + off, 8);
        if (inLive(v)) {
            v = v - g_live + kPreferred;
            std::memcpy(p + off, &v, 8);
        }
    }
}
uint64_t toMapped(uint64_t live) { return inLive(live) ? live - g_live + g_exe.base : live; }

// Why a call is not complete: rand called, an unrecorded page touched, a host call with no matching record.
struct Incomplete {
    bool rand = false, page = false, host = false;
    bool any() const { return rand || page || host; }
} g_inc;
std::vector<std::pair<uint64_t, uint64_t>> g_faultPages;  // page, rip
const char* g_phase = "setup";
// A side that faults (or reaches an int3 / ud2) after reading unrecorded memory, a missing host record or rand is
// abandoned: its inputs were not the game's. A fault on recorded state is fatal.
sigjmp_buf g_sideJmp;
bool g_inSide = false;
uint64_t g_abandoned = 0;

void onSegv(int sig, siginfo_t* si, void* ctx) {
    uint64_t a = uint64_t(si->si_addr), page = a & ~0xfffull;
    uint64_t rip = uint64_t(static_cast<ucontext_t*>(ctx)->uc_mcontext.gregs[REG_RIP]);
    bool heap = a >= 0x10000 && a < 0x800000000000ull && !(a >= g_exe.base && a < g_exe.base + g_exe.size);
    if (sig == SIGSEGV && si->si_code == SEGV_MAPERR && heap && g_faultPages.size() < 4096 &&
        mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            (void*)page) {
        g_faultPages.push_back({page, rip});
        g_inc.page = true;
        return;
    }
    if (g_inSide && g_inc.any()) {
        g_abandoned++;
        siglongjmp(g_sideJmp, 1);
    }
    char buf[200];
    int n = std::snprintf(buf, sizeof buf, "cruise replay: signal %d in %s at %p, rip %#llx\n", sig, g_phase,
                          si->si_addr, (unsigned long long)rip);
    (void)!write(2, buf, n);
    _exit(3);
}

// Recorded host calls inside the replayed call, per hook, in call order; each side takes them from its own cursor.
struct HostCall {
    const ts::CallRecord *pre, *post;
};
struct HostCalls {
    std::map<std::string, std::vector<HostCall>> byHook;
    std::map<std::string, size_t> cursor;
    const HostCall* next(const std::string& hook, uint64_t rcx) {
        auto& v = byHook[hook];
        size_t& k = cursor[hook];
        if (k >= v.size()) return g_inc.host = true, nullptr;
        const HostCall* c = &v[k++];
        if (regs(c->pre).rcx != rcx) return g_inc.host = true, nullptr;
        return c;
    }
    static const ts::Regs& regs(const ts::CallRecord* r) {
        for (auto& d : r->dumps)
            if (d.kind == 1) return *reinterpret_cast<const ts::Regs*>(d.data.data());
        tse::fatal("cruise replay: host call without registers");
    }
} g_host;
const ts::Recording* g_rec = nullptr;

// Writes a host call's post memory dumps back (rebased) and returns its rax.
uint64_t applyPost(const HostCall* c) {
    for (auto& d : c->post->dumps) {
        if (d.kind != 0 || !d.ok) continue;
        std::memcpy((void*)d.addr, d.data.data(), d.data.size());
        rebase((uint8_t*)d.addr, d.data.size(), d.addr);
    }
    for (auto& d : c->post->dumps)
        if (d.kind == 1) return reinterpret_cast<const ts::Regs*>(d.data.data())->rax;
    return 0;
}
void mapFresh(uint64_t addr, uint64_t size) {
    for (uint64_t p = addr & ~0xfffull; p < addr + size; p += 0x1000)
        if (mmap((void*)p, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            (void*)p)
            g_faultPages.push_back({p, 0});
}

uint64_t hostCamera(uint64_t frame, uint64_t) {
    const HostCall* c = g_host.next("camera_frame", frame);
    return c ? applyPost(c) : 0;
}
uint64_t hostVisible(uint64_t pos, float) {
    const HostCall* c = g_host.next("sphere_visible", pos);
    return c ? applyPost(c) : 0;
}
uint64_t hostNavmesh(uint64_t pos, uint64_t) {
    const HostCall* c = g_host.next("navmesh_loaded", pos);
    return c ? applyPost(c) : 0;
}
uint64_t hostProbeStart(uint64_t probe, uint64_t, uint64_t, float, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t,
                        uint64_t) {
    const HostCall* c = g_host.next("probe_start", probe);
    return c ? applyPost(c) : 0;
}
uint64_t hostProbePoll(uint64_t probe, uint64_t, uint64_t, uint64_t, uint64_t, uint64_t) {
    const HostCall* c = g_host.next("probe_poll", probe);
    return c ? applyPost(c) : 0;
}
void hostProbeCancel(uint64_t probe) {
    if (const HostCall* c = g_host.next("probe_cancel", probe)) applyPost(c);
}
uint64_t hostAlloc(const char* hook, uint64_t size) {
    auto& v = g_host.byHook[hook];
    size_t& k = g_host.cursor[hook];
    if (k >= v.size()) return g_inc.host = true, 0;
    uint64_t a = HostCalls::regs(v[k++].post).rax;
    mapFresh(a, size);
    return a;
}
uint64_t hostTaskAlloc(uint64_t size) { return hostAlloc("task_alloc", size); }
uint64_t hostAlignedAlloc(uint64_t size) { return hostAlloc("aligned_alloc", size); }
void hostDeleteTask(uint64_t) {}
uint64_t g_mwcTranslation = 0;
uint32_t g_randTranslation = 0;

MS void exeCamera(uint64_t frame, uint64_t mode) { hostCamera(frame, mode); }
MS uint8_t exeVisible(uint64_t pos, float r) { return uint8_t(hostVisible(pos, r)); }
MS uint8_t exeNavmesh(uint64_t pos, uint64_t b) { return uint8_t(hostNavmesh(pos, b)); }
MS uint64_t exeProbeStart(uint64_t probe, uint64_t a, uint64_t b, float r, uint64_t p5, uint64_t p6, uint64_t p7,
                          uint64_t p8, uint64_t p9, uint64_t p10) {
    return hostProbeStart(probe, a, b, r, p5, p6, p7, p8, p9, p10);
}
MS uint64_t exeProbePoll(uint64_t probe, uint64_t s, uint64_t o1, uint64_t o2, uint64_t p5, uint64_t p6) {
    return hostProbePoll(probe, s, o1, o2, p5, p6);
}
MS void exeProbeCancel(uint64_t probe) { hostProbeCancel(probe); }
MS uint64_t exePoolAlloc(uint64_t, uint64_t size, uint64_t) { return hostTaskAlloc(size); }
MS uint64_t exeAlignedAlloc(uint64_t, uint64_t size, uint64_t) { return hostAlignedAlloc(size); }
MS void exeDeleteTask(uint64_t, uint64_t) {}
MS void exeRefSet(uint64_t slot, uint64_t e) { std::memcpy((void*)slot, &e, 8); }
MS uint64_t exeRefCopy(uint64_t d, uint64_t s) {
    std::memcpy((void*)d, (const void*)s, 2), std::memcpy((void*)(d + 8), (const void*)(s + 8), 8);
    return d;
}
MS void exeRefUnregister(uint64_t, uint64_t) {}
MS int exeRand() { return g_inc.rand = true, 0; }

void patchJump(uint64_t at, const void* target) {
    uint8_t* p = reinterpret_cast<uint8_t*>(at);
    p[0] = 0x48, p[1] = 0xb8;
    std::memcpy(p + 2, &target, 8);
    p[10] = 0xff, p[11] = 0xe0;
}

alignas(16) uint8_t g_teb[0x2000], g_tls[0x1000];
void* g_tlsArray[64];

struct Heap {
    std::vector<std::pair<uint64_t, uint64_t>> runs;
    void map(const std::vector<const ts::Dump*>& dumps) {
        std::map<uint64_t, bool> pages;
        for (auto* d : dumps)
            for (uint64_t p = d->addr & ~0xfffull; p < d->addr + d->data.size(); p += 0x1000) pages[p] = true;
        for (auto it = pages.begin(); it != pages.end();) {
            uint64_t lo = it->first, hi = lo + 0x1000;
            for (++it; it != pages.end() && it->first == hi; ++it) hi += 0x1000;
            void* m = mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
            if (m != (void*)lo) {
                std::fprintf(stderr, "cruise replay: cannot map recorded heap %#llx-%#llx\n", (unsigned long long)lo,
                             (unsigned long long)hi);
                std::exit(3);
            }
            std::memset(m, 0xcd, hi - lo);
            runs.push_back({lo, hi});
        }
    }
    void unmap() {
        for (auto [lo, hi] : runs) munmap((void*)lo, hi - lo);
        runs.clear();
    }
};

struct Count {
    const char* name;
    uint64_t checks = 0, mismatches = 0;
    bool check(bool eq) {
        checks++;
        if (!eq) mismatches++;
        return eq;
    }
};

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4)
        fatal("usage: tse_cruise_replay <paths.tsc> <GTA5_Enhanced.dump.exe> <recording dir> [max calls]");
    const std::string hookName = "cruise_fsm";
    const uint64_t maxCalls = argc > 4 ? std::strtoull(argv[4], nullptr, 0) : ~0ull;
    paths::PathFind pf(argv[1]);
    std::string home = getenv("HOME");
    pe::Image ucrt = pe::map(home + UCRT);
    pe::bind_imports(ucrt, [](const std::string&, const std::string& n) -> uint64_t {
        if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
            return (uint64_t)&stub_zero;
        if (n == "SetLastError") return (uint64_t)&stub_void;
        if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
        return 0;
    });
    for (uint8_t* q = (uint8_t*)ucrt.base; q + 8 < (uint8_t*)(ucrt.base + ucrt.size); ++q)
        if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
    g_exe = pe::map(argv[2]);
    if (g_exe.base != kPreferred) fatal("cruise replay: the dump is not at its preferred base");
    pe::bind_imports(g_exe, [&](const std::string& dll, const std::string& n) -> uint64_t {
        if (n == "memset") return (uint64_t)&ms_memset;
        if (n == "memcpy") return (uint64_t)&ms_memcpy;
        if (n == "memmove") return (uint64_t)&ms_memmove;
        if (n == "rand") return (uint64_t)&exeRand;
        if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
            auto it = ucrt.exports.find(n);
            return it == ucrt.exports.end() ? 0 : it->second;
        }
        return 0;
    });
    auto at = [&](uint64_t rva) { return reinterpret_cast<uint8_t*>(g_exe.va(rva)); };

    const std::set<std::string> hostHooks = {"camera_frame", "sphere_visible", "navmesh_loaded", "probe_start",
                                             "probe_poll",   "probe_cancel",   "task_alloc",     "aligned_alloc"};
    std::set<std::string> keep = hostHooks;
    keep.insert(hookName);
    auto rec = ts::Recording::load(argv[3], keep);
    g_rec = &rec;
    g_live = rec.image_base;
    std::vector<uint32_t> hostIds;
    for (auto& [id, h] : rec.hooks)
        if (hostHooks.count(h.name)) hostIds.push_back(id);

    for (auto& s : g_tlsArray) s = g_tls;
    int32_t epoch = INT_MAX;
    std::memcpy(g_tls + 0x634, &epoch, 4);
    std::memcpy(traffic::gTlsBlock + 0x634, &epoch, 4);
    uint64_t self = (uint64_t)g_teb;
    std::memcpy(g_teb + 0x30, &self, 8);
    void* arr = g_tlsArray;
    std::memcpy(g_teb + 0x58, &arr, 8);
    if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) fatal("arch_prctl");
    _mm_setcsr(_mm_getcsr() | 0x8040);
    struct sigaction sa{};
    sa.sa_sigaction = onSegv;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGTRAP, &sa, nullptr);
    sigaction(SIGILL, &sa, nullptr);

    traffic::InitGlobals(pf);
    patchJump(g_exe.va(0xd6ba20), (const void*)&exeCamera);
    patchJump(g_exe.va(0x160e10), (const void*)&exeVisible);
    patchJump(g_exe.va(0xf4dd70), (const void*)&stub_void);  // path region streaming request
    patchJump(g_exe.va(0x15a7c0), (const void*)&exeAlignedAlloc);
    patchJump(g_exe.va(0x16195e0), (const void*)&exeProbeStart);
    patchJump(g_exe.va(0x1619530), (const void*)&exeProbePoll);
    patchJump(g_exe.va(0x1618860), (const void*)&exeProbeCancel);
    patchJump(g_exe.va(0x11320b0), (const void*)&exeNavmesh);
    patchJump(g_exe.va(0x1392b0), (const void*)&exePoolAlloc);
    patchJump(g_exe.va(0xfddad0), (const void*)&exeDeleteTask);
    patchJump(g_exe.va(0x33e90), (const void*)&exeRefSet);
    patchJump(g_exe.va(0x8ba40), (const void*)&exeRefCopy);
    patchJump(g_exe.va(0x33580), (const void*)&exeRefUnregister);
    traffic::gCameraFrame = [](uint64_t f, uint64_t m) { hostCamera(f, m); };
    traffic::gSphereVisible = hostVisible;
    traffic::gNavmeshLoaded = hostNavmesh;
    traffic::gProbeStart = hostProbeStart, traffic::gProbePoll = hostProbePoll, traffic::gProbeCancel = hostProbeCancel;
    traffic::gAlloc = hostTaskAlloc, traffic::gAllocAligned = hostAlignedAlloc, traffic::gDeleteTask = hostDeleteTask;
    traffic::gRouteWorld.mwc = &g_mwcTranslation, traffic::gRouteWorld.crtRand = &g_randTranslation;

    auto exeFsm = reinterpret_cast<uint32_t(MS*)(void*, uint32_t, uint32_t)>(g_exe.va(0xf87540));

    std::vector<uint8_t> pristine(at(kDataLo), at(kDataHi));
    const uint8_t* regionSlots = nullptr;
    auto calls = rec.calls(hookName);
    Count cExe{"exe_vs_recording"}, cTrans{"translation_vs_recording"}, cSame{"translation_vs_exe"};
    uint64_t replayed = 0, ucrtDumps = 0, incRand = 0, incPage = 0, incHost = 0, slotsMissing = 0, dlcSlots = 0;
    std::map<std::string, uint64_t> labelMismatch, labelMismatchExe, otherThreads;
    std::map<uint64_t, uint64_t> missingRips;
    std::map<std::pair<uint32_t, uint32_t>, uint64_t> byStateEvent, untranslated;
    for (const ts::Call& call : calls) {
        if (replayed >= maxCalls) break;
        const uint32_t state = uint32_t(call.pre_regs().rdx), event = uint32_t(call.pre_regs().r8);
        byStateEvent[{state, event}]++;
        if (state != 0 && state != 2) {
            untranslated[{state, event}]++;
            continue;
        }
        replayed++;
        std::memcpy(at(kDataLo), pristine.data(), pristine.size());
        std::vector<const ts::Dump*> heapDumps;
        for (auto& d : call.pre->dumps) {
            if (d.kind != 0 || !d.ok) continue;
            if (inLive(d.addr)) {
                uint8_t* dst = (uint8_t*)toMapped(d.addr);
                std::memcpy(dst, d.data.data(), d.data.size());
                rebase(dst, d.data.size(), d.addr);
            } else if (d.addr < ucrt.base + ucrt.size && d.addr + d.data.size() > ucrt.base) {
                ucrtDumps++;
            } else {
                heapDumps.push_back(&d);
            }
        }
        Heap heap;
        heap.map(heapDumps);
        for (auto* d : heapDumps) {
            std::memcpy((void*)d->addr, d->data.data(), d->data.size());
            rebase((uint8_t*)d->addr, d->data.size(), d->addr);
        }
        // Region table: the engine's region where the game had one loaded.
        regionSlots = at(0x4428450);
        uint64_t slots[0x800];
        std::memcpy(slots, regionSlots, sizeof slots);
        for (uint32_t s = 0; s < 0x800; s++) {
            if (s >= 0x400) {
                dlcSlots += slots[s] != 0;
                slots[s] = 0;
                continue;
            }
            if (slots[s] && !pf.regions[s]) slotsMissing++;
            slots[s] = slots[s] ? uint64_t(pf.regions[s]) : 0;
        }
        std::memcpy(at(0x4428450), slots, sizeof slots);
        for (size_t k = 0; k < traffic::kImageGlobalCount; k++) {
            const traffic::ImageGlobal& g = traffic::kImageGlobals[k];
            std::memcpy(g.data, at(g.rva), g.size);
        }
        std::memcpy(&g_mwcTranslation, at(0x286ad30), 8);

        g_host.byHook.clear();
        size_t ipre = size_t(call.pre - rec.records.data()), ipost = size_t(call.post - rec.records.data());
        std::map<std::pair<uint32_t, uint64_t>, const ts::CallRecord*> openPre;
        for (size_t k = ipre + 1; k < ipost; k++) {
            const ts::CallRecord& r = rec.records[k];
            if (r.tid != call.pre->tid) continue;
            if (std::find(hostIds.begin(), hostIds.end(), r.hook) == hostIds.end()) continue;
            if (r.phase == 0) {
                openPre[{r.hook, r.seq}] = &r;
            } else if (auto it = openPre.find({r.hook, r.seq}); it != openPre.end()) {
                g_host.byHook[rec.hooks.at(r.hook).name].push_back({it->second, &r});
                openPre.erase(it);
            }
        }

        // Saved start state: recorded heap runs and the image's .data.
        std::vector<std::vector<uint8_t>> heapStart;
        for (auto [lo, hi] : heap.runs) heapStart.emplace_back((uint8_t*)lo, (uint8_t*)hi);
        std::vector<uint8_t> dataStart(at(kDataLo), at(kDataHi));
        const uint64_t task = call.pre_regs().rcx;

        g_inc = {};
        g_faultPages.clear();
        g_host.cursor.clear();
        g_phase = "exe";
        const uint64_t abandonedBefore = g_abandoned;
        volatile uint32_t exeRet = 0;
        g_inSide = true;
        if (sigsetjmp(g_sideJmp, 1) == 0) exeRet = exeFsm((void*)task, state, event);
        g_inSide = false;
        Incomplete incExe = g_inc;
        std::vector<std::vector<uint8_t>> exeOut;
        for (auto& d : call.post->dumps)
            if (d.kind == 0 && d.ok) exeOut.emplace_back((uint8_t*)toMapped(d.addr), (uint8_t*)toMapped(d.addr) + d.data.size());
        uint64_t exeMwc;
        std::memcpy(&exeMwc, at(0x286ad30), 8);

        for (size_t k = 0; k < heap.runs.size(); k++)
            std::memcpy((void*)heap.runs[k].first, heapStart[k].data(), heapStart[k].size());
        std::memcpy(at(kDataLo), dataStart.data(), dataStart.size());
        for (auto [p, rip] : g_faultPages) std::memset((void*)p, 0, 0x1000);
        g_host.cursor.clear();
        g_phase = "translation";
        volatile uint32_t transRet = 0;
        g_inSide = true;
        if (sigsetjmp(g_sideJmp, 1) == 0) transRet = traffic::CruiseUpdateFSM(task, state, event);
        g_inSide = false;
        Incomplete incTrans = g_inc;
        // The translation's image ranges back into the mapped image, where the post dumps are compared.
        for (size_t k = 0; k < traffic::kImageGlobalCount; k++) {
            const traffic::ImageGlobal& g = traffic::kImageGlobals[k];
            if (g.rva != 0x4426e10) std::memcpy(at(g.rva), g.data, g.size);
        }
        std::memcpy(at(0x286ad30), &g_mwcTranslation, 8);

        bool rand = incExe.rand || incTrans.rand, page = incExe.page || incTrans.page;
        bool host = incExe.host || incTrans.host;
        incRand += rand, incPage += page && !rand, incHost += host && !rand && !page;
        for (auto [p, rip] : g_faultPages)
            if (rip) missingRips[rip - g_exe.base < g_exe.size ? rip - g_exe.base : rip]++;
        bool complete = !rand && !page && !host, abandoned = g_abandoned != abandonedBefore;
        size_t k = 0;
        bool exeEq = exeRet == uint32_t(HostCalls::regs(call.post).rax), transEq = transRet == exeRet,
             transRecEq = transRet == exeRet && exeEq;
        for (auto& d : call.post->dumps) {
            if (d.kind != 0 || !d.ok) continue;
            std::vector<uint8_t> want(d.data.begin(), d.data.end());
            rebase(want.data(), want.size(), d.addr);
            const uint8_t* got = (const uint8_t*)toMapped(d.addr);
            const std::string label = [&] {
                for (auto& dd : call.hook->dumps)
                    if (dd.id == d.id) return dd.label;
                return std::string("?");
            }();
            // Bytes only the recording changed (neither side wrote them) were written by other threads.
            for (auto& p : call.pre->dumps) {
                if (p.kind != 0 || !p.ok || p.addr != d.addr || p.data.size() != d.data.size()) continue;
                std::vector<uint8_t> in(p.data.begin(), p.data.end());
                rebase(in.data(), in.size(), p.addr);
                for (size_t b = 0; b < want.size(); b++)
                    if (want[b] != in[b] && exeOut[k][b] == in[b] && got[b] == in[b]) {
                        if (complete) otherThreads[label]++;
                        want[b] = in[b];
                    }
            }
            bool e = std::memcmp(exeOut[k].data(), want.data(), want.size()) == 0;
            bool t = std::memcmp(got, want.data(), want.size()) == 0;
            bool s = std::memcmp(got, exeOut[k].data(), want.size()) == 0;
            if (complete && !t) labelMismatch[label]++;
            if (complete && !e) labelMismatchExe[label]++;
            if (complete && (!t || !e) && cTrans.mismatches + cExe.mismatches < 6) {
                for (size_t b = 0; b < want.size(); b++)
                    if (got[b] != want[b] || exeOut[k][b] != want[b]) {
                        std::printf("call seq %llu %s +%#zx: recorded %02x exe %02x translation %02x\n",
                                    (unsigned long long)call.seq, label.c_str(), b, want[b], exeOut[k][b], got[b]);
                        break;
                    }
            }
            exeEq &= e, transRecEq &= t, transEq &= s;
            k++;
        }
        if (complete) cExe.check(exeEq), cTrans.check(transRecEq);
        if (!abandoned) cSame.check(transEq);

        for (auto [p, rip] : g_faultPages) munmap((void*)p, 0x1000);
        heap.unmap();
    }
    std::printf("cruise replay %s: %llu calls replayed of %zu; incomplete: rand %llu, unrecorded pages %llu, host "
                "calls %llu; loaded region slots not in paths.tsc %llu, DLC slots %llu\n",
                hookName.c_str(), (unsigned long long)replayed, calls.size(), (unsigned long long)incRand,
                (unsigned long long)incPage, (unsigned long long)incHost, (unsigned long long)slotsMissing,
                (unsigned long long)dlcSlots);
    std::printf("  sides abandoned after a fault on unrecorded input: %llu; recorded dumps inside ucrtbase (the same "
                "module is mapped there) %llu\n",
                (unsigned long long)g_abandoned, (unsigned long long)ucrtDumps);
    std::printf("  calls by (state, event):");
    for (auto [se, n] : byStateEvent) std::printf(" (%u,%u):%llu", se.first, se.second, (unsigned long long)n);
    std::printf("\n  not translated:");
    for (auto [se, n] : untranslated) std::printf(" (%u,%u):%llu", se.first, se.second, (unsigned long long)n);
    std::printf("\n");
    for (auto [label, n] : otherThreads)
        std::printf("  bytes only the recording changed (other threads), complete calls, %s: %llu\n", label.c_str(),
                    (unsigned long long)n);
    for (auto [label, n] : labelMismatchExe) std::printf("  exe != recording in %s: %llu\n", label.c_str(), (unsigned long long)n);
    for (auto [label, n] : labelMismatch) std::printf("  translation != recording in %s: %llu\n", label.c_str(), (unsigned long long)n);
    int shown = 0;
    for (auto [rip, n] : missingRips)
        if (shown++ < 20) std::printf("  unrecorded page read at rip %#llx: %llu\n", (unsigned long long)rip, (unsigned long long)n);
    bool ok = true;
    for (const Count* c : {&cExe, &cTrans, &cSame}) {
        std::printf("%-26s %llu checks, %llu mismatches\n", c->name, (unsigned long long)c->checks,
                    (unsigned long long)c->mismatches);
        ok &= c->mismatches == 0 && c->checks > 0;
    }
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
