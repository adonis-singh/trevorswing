// The rage simulator step 0x1080ae0 (tse::physics::simulatorStep, src/physics/simulator) against GTA on a held step.
// engine/tools/gta_ragdoll_session.py holds the game's main thread at the step's entry (ragdoll.spec sim_step), reads
// every page the original code needs into pre.bin (rounds of --missing), then holds at Update's next call 0x1ec8f30
// (sim_after_step) and reads the same pages again into post.bin. Here both runs start from pre.bin in the mapped dump
// (gta_dump.h) on the serial path (job counts 0, inline flags 1) with QueryPerformanceCounter reading 0: the original
// code, then the translation. Reported: the words where the translation's memory differs from the original's, and the
// words the original wrote that differ from post.bin.
//   tse_simulator_replay <dir> [--missing out] [--trace out]
// <dir>: the recording (its last sim_step call is the held one), pre.bin and post.bin ({u64 live page, u64 1 if
// unreadable in the game, 4096 bytes} each). --missing out: only the original run; the pages it needed outside
// pre.bin (live addresses) to out. --trace out (with --missing): single-steps it, executed RVAs to out, indirect call
// targets ("site target", RVAs) to out.icalls.
#include <csetjmp>
#include <csignal>
#include <set>
#include <ucontext.h>

#include "gta_dump.h"
#include "../src/physics/simulator/simulator.h"

namespace {

using namespace gd;

constexpr uint64_t kDataLo = 0x286a000, kDataHi = 0x4fac000;
// job count / inline flag pairs: the solver's prepare job 0x1072020 and iteration 0x1f18430, the collider jobs of
// 0x1080290 and 0x1080640, 0x1080800 and the collision iterations 0x107c670
constexpr uint64_t kSerial[][2] = {{0x4ef09b8, 0x4ef09bc}, {0x4ef09c8, 0x4ef09cc}, {0x4ef09d4, 0x4ef09d8},
                                   {0x4ef09dc, 0x4ef09e0}, {0x4ef09e4, 0x4ef09e8}, {0x4ef09f0, 0x4ef09f4}};
constexpr uint64_t kQpcSlot = 0x512162c;
constexpr unsigned kCallSeconds = 10, kTraceCallSeconds = 600;

struct Page {
    uint64_t live, unreadable;
    uint8_t data[0x1000];
};

std::vector<Page> loadPages(const std::string& path) {
    std::vector<Page> v;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) {
        std::fprintf(stderr, "no %s\n", path.c_str());
        std::exit(2);
    }
    Page p;
    while (std::fread(&p, sizeof p, 1, f) == 1) v.push_back(p);
    std::fclose(f);
    return v;
}

uint8_t* mapped(uint64_t live) { return in_live(live) ? (uint8_t*)(g_exe.base + (live - g_live)) : (uint8_t*)live; }
bool in_image(uint64_t a) { return a >= g_exe.base && a < g_exe.base + g_exe.size; }
bool in_data(uint64_t a) { return a >= g_exe.base + kDataLo && a < g_exe.base + kDataHi; }

std::set<uint64_t> g_missing;              // live pages
std::set<uint64_t> g_extra;                // heap pages a run faulted in, zeroed
std::set<uint64_t> g_opened;               // .data pages outside pre.bin a run faulted in, the dump's values
std::set<uint64_t> g_unreadable;           // mapped pages the game could not read
std::vector<uint8_t> g_dataPristine;       // .data of the mapped dump
uint8_t* g_trace = nullptr;
std::set<std::pair<uint64_t, uint64_t>> g_icalls;
uint64_t g_prev = 0;
sigjmp_buf g_callJmp;
uint64_t g_faultRip = 0, g_faultAddr = 0, g_liftSite = 0, g_liftTarget = 0;

void on_segv(int, siginfo_t* si, void* ctx) {
    auto* uc = (ucontext_t*)ctx;
    uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
    if (in_data(a) && !g_unreadable.count(page)) {
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        g_missing.insert(page - g_exe.base + g_live);
        g_opened.insert(page);
        return;
    }
    bool heap = a >= 0x10000 && a < 0x800000000000ull && !in_image(a) && !g_unreadable.count(page);
    if (si->si_code == SEGV_MAPERR && heap &&
        mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            (void*)page) {
        g_missing.insert(page);
        g_extra.insert(page);
        return;
    }
    g_faultRip = uc->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = a;
    siglongjmp(g_callJmp, 1);
}

void on_fpe(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = 0;
    siglongjmp(g_callJmp, 1);
}

void on_alarm(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = 0xdead;
    siglongjmp(g_callJmp, 1);
}

bool indirect_call(uint64_t at) {
    const uint8_t* p = (const uint8_t*)at;
    if ((p[0] & 0xf0) == 0x40) p++;
    return p[0] == 0xff && (((p[1] >> 3) & 7) == 2 || ((p[1] >> 3) & 7) == 4);  // call / jmp through r/m
}

void on_trap(int, siginfo_t*, void* ctx) {
    uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    bool in = in_image(rip);
    if (in) g_trace[(rip - g_exe.base) >> 3] |= 1 << ((rip - g_exe.base) & 7);
    if (g_prev && indirect_call(g_prev) && in) g_icalls.insert({g_prev - g_exe.base, rip - g_exe.base});
    g_prev = in ? rip : 0;
}

// pre.bin into memory: heap pages at their addresses (mapped once), .data pages into the mapped image, both rebased;
// the rest of .data as the dump has it and PROT_NONE (a run that reads it faults it in as missing).
std::vector<std::pair<uint64_t, uint64_t>> g_heapRuns;
void place(const std::vector<Page>& pre) {
    if (g_heapRuns.empty()) {
        std::set<uint64_t> pages;
        for (auto& p : pre)
            if (!in_live(p.live) && !p.unreadable) pages.insert(p.live);
        for (auto it = pages.begin(); it != pages.end();) {
            uint64_t lo = *it, hi = lo + 0x1000;
            for (++it; it != pages.end() && *it == hi; ++it) hi += 0x1000;
            if (mmap((void*)lo, hi - lo, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1,
                     0) != (void*)lo) {
                std::fprintf(stderr, "cannot map recorded heap %#lx-%#lx\n", (unsigned long)lo, (unsigned long)hi);
                std::exit(2);
            }
            g_heapRuns.push_back({lo, hi});
        }
        for (auto& p : pre)
            if (p.unreadable) g_unreadable.insert((uint64_t)mapped(p.live));
    }
    std::memcpy((void*)(g_exe.base + kDataLo), g_dataPristine.data(), g_dataPristine.size());
    for (auto& p : pre) {
        if (p.unreadable) continue;
        std::memcpy(mapped(p.live), p.data, 0x1000);
        rebase(mapped(p.live), 0x1000, p.live);
    }
    for (auto [count, flag] : kSerial) {
        std::memset((void*)(g_exe.base + count), 0, 4);
        std::memset((void*)(g_exe.base + flag), 1, 1);
    }
    mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
    for (auto& p : pre)
        if (in_live(p.live) && !p.unreadable) mprotect(mapped(p.live), 0x1000, PROT_READ | PROT_WRITE);
    for (auto [count, flag] : kSerial)
        for (uint64_t a : {count, flag}) {
            uint64_t page = (g_exe.base + a) & ~0xfffull;
            bool have = false;
            for (auto& p : pre) have |= (uint64_t)mapped(p.live) == page;
            if (!have) g_missing.insert(page - g_exe.base + g_live), g_opened.insert(page);
            mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        }
}

using Memory = std::map<uint64_t, std::vector<uint8_t>>;  // mapped page -> bytes

// Every page the run could reach, then the run's own pages dropped and .data opened again.
Memory takeDown(const std::vector<Page>& pre) {
    Memory m;
    auto add = [&](uint64_t p) { m[p].assign((const uint8_t*)p, (const uint8_t*)p + 0x1000); };
    for (auto& p : pre)
        if (!p.unreadable) add((uint64_t)mapped(p.live));
    for (uint64_t p : g_extra) add(p);
    for (uint64_t p : g_opened) add(p);
    for (uint64_t p : g_extra) munmap((void*)p, 0x1000);
    g_extra.clear();
    g_opened.clear();
    mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_READ | PROT_WRITE);
    return m;
}

std::string where(uint64_t a) {
    char b[64];
    if (in_image(a)) std::snprintf(b, sizeof b, "img+%#lx", (unsigned long)(a - g_exe.base));
    else std::snprintf(b, sizeof b, "%#lx", (unsigned long)a);
    return b;
}

std::string stopReason(int code) {
    char b[128];
    if (code == 1 && in_image(g_faultRip))
        std::snprintf(b, sizeof b, "fault at rva %#lx address %#lx", (unsigned long)(g_faultRip - g_exe.base),
                      (unsigned long)g_faultAddr);
    else if (code == 1)
        std::snprintf(b, sizeof b, "fault at %#lx address %#lx", (unsigned long)g_faultRip, (unsigned long)g_faultAddr);
    else if (code == 2) std::snprintf(b, sizeof b, "unreached %#lx", (unsigned long)g_liftSite);
    else std::snprintf(b, sizeof b, "bad target rva %#lx at %#lx", (unsigned long)g_liftTarget,
                       (unsigned long)g_liftSite);
    return b;
}

typedef MSABI void (*Step)(uint64_t, float, uint32_t);

MSABI int qpcZero(uint64_t* counter) {
    *counter = 0;
    return 1;
}

// Words of a that differ from b, printed up to `show`; returns the count.
size_t diff(const char* what, const Memory& a, const Memory& b, const Memory* only, size_t show) {
    size_t n = 0;
    for (auto& [p, wa] : a) {
        auto ib = b.find(p);
        if (ib == b.end()) continue;
        const Memory::mapped_type* wo = nullptr;
        if (only) {
            auto io = only->find(p);
            if (io == only->end()) continue;
            wo = &io->second;
        }
        for (uint32_t o = 0; o < 0x1000; o += 4) {
            if (std::memcmp(wa.data() + o, ib->second.data() + o, 4) == 0) continue;
            if (wo && std::memcmp(wo->data() + o, wa.data() + o, 4) == 0) continue;
            if (n++ < show) {
                uint32_t x, y;
                std::memcpy(&x, wa.data() + o, 4), std::memcpy(&y, ib->second.data() + o, 4);
                std::printf("  %s %s: %08x vs %08x\n", what, where(p + o).c_str(), x, y);
            }
        }
    }
    return n;
}

}  // namespace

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

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir> [--missing out] [--trace out]\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::string dir = argv[1];
    const char *missingOut = nullptr, *traceOut = nullptr;
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--missing")) missingOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--trace")) traceOut = argv[i + 1];
        else {
            std::fprintf(stderr, "unknown option %s\n", argv[i]);
            return 2;
        }
    }
    auto rec = ts::Recording::load(dir);
    auto calls = rec.calls("sim_step");
    if (calls.empty()) {
        std::fprintf(stderr, "%s: no sim_step call\n", dir.c_str());
        return 2;
    }
    const ts::Regs& r = calls.back().pre_regs();
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    const uint32_t lastSlice = static_cast<uint32_t>(r.r8);
    load_images(TSE_GTA_DUMP);
    *(uint64_t*)(g_exe.base + kQpcSlot) = (uint64_t)&qpcZero;
    g_live = rec.image_base;
    std::vector<Page> pre = loadPages(dir + "/pre.bin");
    g_dataPristine.assign((const uint8_t*)(g_exe.base + kDataLo), (const uint8_t*)(g_exe.base + kDataHi));

    static char altstack[1 << 16];
    stack_t ss = {altstack, 0, sizeof altstack};
    sigaltstack(&ss, nullptr);
    struct sigaction sa = {};
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sa.sa_sigaction = on_segv;
    sigaction(SIGSEGV, &sa, nullptr);
    sigaction(SIGBUS, &sa, nullptr);
    sa.sa_sigaction = on_fpe;
    sigaction(SIGFPE, &sa, nullptr);
    sa.sa_sigaction = on_alarm;
    sigaction(SIGALRM, &sa, nullptr);
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sa.sa_sigaction = on_trap;
    sigaction(SIGTRAP, &sa, nullptr);
    thread_setup();
    tse::physics::gTeb = gd::g_teb;
    std::printf("step: simulator %#lx dt %g last slice %u, %zu pages\n", (unsigned long)r.rcx, dt, lastSlice,
                pre.size());

    place(pre);
    const Memory before = takeDown(pre);
    place(pre);
    Step original = (Step)(g_exe.base + 0x1080ae0);
    if (traceOut) g_trace = (uint8_t*)calloc(g_exe.size / 8 + 1, 1);
    int code = sigsetjmp(g_callJmp, 1);
    if (code == 0) {
        alarm(traceOut ? kTraceCallSeconds : kCallSeconds);
        if (traceOut) asm volatile("pushfq\n orq $0x100, (%%rsp)\n popfq" ::: "cc", "memory");
        original(r.rcx, dt, lastSlice);
        if (traceOut) asm volatile("pushfq\n andq $-0x101, (%%rsp)\n popfq" ::: "cc", "memory");
        alarm(0);
    } else {
        alarm(0);
        std::printf("original: %s\n", stopReason(code).c_str());
    }
    const Memory orig = takeDown(pre);
    if (missingOut) {
        FILE* f = std::fopen(missingOut, "w");
        for (uint64_t p : g_missing) std::fprintf(f, "%lx\n", (unsigned long)p);
        std::fclose(f);
        std::printf("original %s, %zu missing pages\n", code ? "stopped" : "returned", g_missing.size());
        if (traceOut) {
            f = std::fopen(traceOut, "w");
            size_t k = 0;
            for (uint64_t a = 0; a < g_exe.size; a++)
                if (g_trace[a >> 3] & (1 << (a & 7))) std::fprintf(f, "%lx\n", (unsigned long)a), k++;
            std::fclose(f);
            f = std::fopen((std::string(traceOut) + ".icalls").c_str(), "w");
            for (auto [site, t] : g_icalls) std::fprintf(f, "%lx %lx\n", (unsigned long)site, (unsigned long)t);
            std::fclose(f);
            std::printf("trace: %zu instructions, %zu indirect call targets\n", k, g_icalls.size());
        }
        return code ? 1 : 0;
    }
    if (code || !g_missing.empty()) {
        std::printf("the original needs %zu pages outside pre.bin\n", g_missing.size());
        return 1;
    }

    place(pre);
    code = sigsetjmp(g_callJmp, 1);
    if (code == 0) {
        alarm(kCallSeconds);
        tse::physics::simulatorStep(r.rcx, dt, lastSlice);
        alarm(0);
    } else {
        alarm(0);
    }
    const Memory lifted = takeDown(pre);
    if (code) {
        std::printf("translation: %s\n", stopReason(code).c_str());
        return 1;
    }

    Memory post;
    for (const Page& p : loadPages(dir + "/post.bin")) {
        if (p.unreadable) continue;
        auto& v = post[(uint64_t)mapped(p.live)];
        v.assign(p.data, p.data + 0x1000);
        rebase(v.data(), 0x1000, p.live);
    }
    size_t written = diff("written", orig, before, nullptr, 0);
    size_t liftDiff = diff("translation vs original", lifted, orig, nullptr, 20);
    size_t gameDiff = diff("original vs game, written", orig, post, &before, 20);
    std::printf("step: original wrote %zu words; translation differs from the original in %zu, the original from the "
                "game in %zu of its writes\n",
                written, liftDiff, gameDiff);
    return liftDiff || gameDiff ? 1 : 0;
}
