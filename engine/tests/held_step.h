// Replay of one translated GTA call against the original code on a held call. The session (engine/tools/
// gta_held_step.py) holds the game's thread at the call's entry, reads every page the original code needs into
// pre.bin (rounds of --missing), then holds the call at its return and reads the same pages again into post.bin. Here
// both runs start from pre.bin in the mapped dump (gta_dump.h) with the given job count / inline flag pairs forced to
// the serial path: the original code, then the translation, on the game's stack (mapStack). Their TLS slots point at
// the held thread's TLS block (the hook's 8-byte pre dump tls_block, `[teb+0x58]+8*w[img+0x2e97518]`), whose pages
// are read like the heap's. The original runs twice, on two fills of the stack below its entry rsp (random, NaNs);
// the words that differ between the two came from stack memory the call read before writing. Reported: the words where the
// translation's memory differs from the original's on the same fill, and the original's other writes that differ
// from post.bin.
//   <test> <dir> [--missing out [--fetch ctl]] [--trace out] [--serial out] [--poison seed]
// <dir>: the recording (its last call of the hook is the held one), pre.bin and post.bin ({u64 live page, u64 1 if
// unreadable in the game, 4096 bytes} each), and run/, the recording made while the game ran the held call (from
// the release at its entry to the hold at its return). --missing out: only the original run; the pages it needed
// outside pre.bin (live addresses) to out; with --fetch ctl (the held game's control directory) each page it misses
// is read from the game when the run reaches it and appended to pre.bin, and out lists only what the game cannot
// read. --trace out: only the original run, single-stepped; executed RVAs to out,
// indirect call targets in the image to out.icalls ("SITE rva TARGET", for engine/tools/traffic/icall_sites.py).
// --serial out: the Call.serial pairs to out ("count flag", hex rvas). --poison seed: only the original, single-stepped
// with every write of a Call.residue word replaced by a random value from seed, against the original. --chain-out
// file: the translation's memory after its run to file (mapped pages; the words the original took from stack it had
// not written, the Call.residue words and the dead stack below the entry rsp hold post.bin's). --chain file:dir: the translation starts from
// file (the --chain-out of dir's held call, an earlier call of the same session) in every word the game left alone
// from dir's post.bin to this pre.bin, so consecutive calls run on the translation's own state.
// One test per binary: it defines the lift.py runtime hooks (G, liftCode, liftBadTarget, liftUnreached).
#pragma once
#include <algorithm>
#include <cerrno>
#include <csetjmp>
#include <csignal>
#include <cstddef>
#include <functional>
#include <set>
#include <string>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>

#include "gta_dump.h"
#include "../src/core/lifted/crt.h"

namespace held {

using namespace gd;

constexpr uint64_t kDataLo = 0x286a000, kDataHi = 0x4fac000;
// a call runs in milliseconds; on pages still missing it can loop, and the game drops a held thread after ~40 s
// a fetching run stops before gta_held_step's 600 s replay timeout, so it reports where it was
constexpr unsigned kCallSeconds = 2, kFetchCallSeconds = 300, kTraceCallSeconds = 600;

struct Page {
    uint64_t live, unreadable;
    uint8_t data[0x1000];
};

inline std::vector<Page> loadPages(const std::string& path) {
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

inline uint8_t* mapped(uint64_t live) {
    return in_live(live) ? (uint8_t*)(g_exe.base + (live - g_live)) : (uint8_t*)live;
}
inline bool in_image(uint64_t a) { return a >= g_exe.base && a < g_exe.base + g_exe.size; }
inline bool in_data(uint64_t a) { return a >= g_exe.base + kDataLo && a < g_exe.base + kDataHi; }

inline std::set<uint64_t> g_missing;         // live pages
inline std::set<uint64_t> g_extra;           // heap pages a run faulted in, zeroed
inline std::set<uint64_t> g_opened;          // .data pages outside pre.bin a run faulted in, the dump's values
inline std::set<uint64_t> g_unreadable;      // mapped pages the game could not read
inline std::set<uint64_t> g_prePages;        // mapped pages of pre.bin, with the ones a run fetched into it
inline std::function<void()> g_placed;       // the Call's placed, run again on each page a run fetches
inline std::vector<uint8_t> g_dataPristine;  // .data of the mapped dump
inline std::vector<std::pair<uint64_t, uint64_t>> g_serial;
inline uint8_t* g_trace = nullptr;
inline std::set<std::pair<uint64_t, uint64_t>> g_icalls;
inline std::vector<uint32_t*> g_poisonWords;  // --poison: Call.residue, their last values, the xorshift state
inline std::vector<uint32_t> g_poisonLast;
inline uint64_t g_poisonState = 0;
inline size_t g_poisoned = 0;
inline uint64_t g_prev = 0;
inline sigjmp_buf g_callJmp;
inline uint64_t g_faultRip = 0, g_faultAddr = 0, g_liftSite = 0, g_liftTarget = 0;
inline std::vector<uint64_t> g_counter;  // the game's QueryPerformanceCounter reads in the call (Call.counter)
inline size_t g_counterNext = 0;
inline bool g_counterZero = false;  // --missing: the pages are read before the game runs the call

// The next QueryPerformanceCounter read of the call, for the original's import and the translation's host.
inline uint64_t counter() {
    if (g_counterZero) return 0;
    if (g_counterNext == g_counter.size()) siglongjmp(g_callJmp, 6);
    return g_counter[g_counterNext++];
}
inline std::vector<uint32_t> g_time;  // the game's timeGetTime reads in the call (Call.time)
inline size_t g_timeNext = 0;

// The next timeGetTime read of the call, for the original's import and the translation's liftTimeGetTime.
inline uint32_t timeRead() {
    if (g_counterZero) return 0;
    if (g_timeNext == g_time.size()) siglongjmp(g_callJmp, 7);
    return g_time[g_timeNext++];
}
inline uint64_t g_tlsBlock = 0;  // the held thread's TLS block, a live address
inline bool g_hasCrt = false;  // Call.crt: the game thread's rand seed (crt dump +0x1c) for every run
inline uint32_t g_crtSeed = 0;
inline uint64_t g_faultCaller = 0;  // a call outside the image: its return address

// --fetch <ctl dir>: a page the run misses is read from the held game through its control channel (gta-re/ctl.py,
// the DLL's peek_pages) and appended to pre.bin, so one run reaches what rounds of --missing would.
inline std::string g_fetchCtl, g_preBin;
inline uint64_t g_fetchCount = 0;
inline std::string winPath(const std::string& p) {
    std::string w = "Z:" + p;
    for (char& ch : w)
        if (ch == '/') ch = '\\';
    return w;
}
// The page at live address `live` into `to`; false if the game cannot read it.
inline bool fetchPage(uint64_t live, uint8_t* to) {
    const std::string in = g_fetchCtl + "/fetch.in", out = g_fetchCtl + "/fetch.out", replies = g_fetchCtl + "/out.txt";
    FILE* f = std::fopen(in.c_str(), "w");
    std::fprintf(f, "w %lx\n", (unsigned long)live);
    std::fclose(f);
    struct stat st;
    stat(replies.c_str(), &st);
    char rid[64];
    std::snprintf(rid, sizeof rid, "fetch.%d.%lu ", getpid(), (unsigned long)++g_fetchCount);
    f = std::fopen((g_fetchCtl + "/in.txt").c_str(), "a");
    std::fprintf(f, "%speek_pages %s %s 0 1\n", rid, winPath(in).c_str(), winPath(out).c_str());
    std::fclose(f);
    char line[512];
    for (int tries = 0;; tries++) {
        if (tries == 10000) {
            std::fprintf(stderr, "fetch: no reply for page %#lx\n", (unsigned long)live);
            std::exit(2);
        }
        usleep(1000);
        f = std::fopen(replies.c_str(), "r");
        std::fseek(f, st.st_size, SEEK_SET);
        bool done = false;
        while (!done && std::fgets(line, sizeof line, f))
            done = !std::strncmp(line, rid, std::strlen(rid)) && std::strchr(line, '\n');
        std::fclose(f);
        if (done) break;
    }
    if (std::strncmp(line + std::strlen(rid), "ok", 2)) {
        std::fprintf(stderr, "fetch: page %#lx: %s", (unsigned long)live, line);
        std::exit(2);
    }
    uint8_t rec[16 + 0x1000];
    f = std::fopen(out.c_str(), "rb");
    const size_t n = std::fread(rec, 1, sizeof rec, f);
    std::fclose(f);
    uint64_t page, unreadable;
    std::memcpy(&page, rec, 8);
    std::memcpy(&unreadable, rec + 8, 8);
    if (n != sizeof rec || page != live) {
        std::fprintf(stderr, "fetch: page %#lx: %zu bytes for %#lx\n", (unsigned long)live, n, (unsigned long)page);
        std::exit(2);
    }
    f = std::fopen(g_preBin.c_str(), "ab");
    std::fwrite(rec, 1, sizeof rec, f);
    std::fclose(f);
    if (unreadable) return false;
    std::memcpy(to, rec + 16, 0x1000);
    rebase(to, 0x1000, live);
    return true;
}

inline void on_segv(int, siginfo_t* si, void* ctx) {
    auto* uc = (ucontext_t*)ctx;
    uint64_t a = (uint64_t)si->si_addr, page = a & ~0xfffull;
    if (in_data(a) && !g_unreadable.count(page)) {
        mprotect((void*)page, 0x1000, PROT_READ | PROT_WRITE);
        g_opened.insert(page);
        if (g_fetchCtl.empty() || !fetchPage(page - g_exe.base + g_live, (uint8_t*)page))
            g_missing.insert(page - g_exe.base + g_live);
        else {
            g_prePages.insert(page);
            if (g_placed) g_placed();
        }
        return;
    }
    const uint64_t rip = uc->uc_mcontext.gregs[REG_RIP];
    if (a == rip && !in_image(a)) {
        g_faultRip = rip;
        g_faultAddr = a;
        g_faultCaller = *(const uint64_t*)uc->uc_mcontext.gregs[REG_RSP];
        siglongjmp(g_callJmp, 4);
    }
    bool heap = a >= 0x10000 && a < 0x800000000000ull && !in_image(a) && !g_unreadable.count(page);
    if (si->si_code == SEGV_MAPERR && heap &&
        mmap((void*)page, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            (void*)page) {
        g_extra.insert(page);
        if (g_fetchCtl.empty()) {
            g_missing.insert(page);
            return;
        }
        if (fetchPage(page, (uint8_t*)page)) {
            g_prePages.insert(page);
            if (g_placed) g_placed();
            return;
        }
        g_unreadable.insert(page);
    }
    g_faultRip = uc->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = a;
    siglongjmp(g_callJmp, 1);
}

inline void on_fpe(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    g_faultAddr = 0;
    siglongjmp(g_callJmp, 1);
}

inline void on_alarm(int, siginfo_t*, void* ctx) {
    g_faultRip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    siglongjmp(g_callJmp, 5);
}

inline bool indirect_call(uint64_t at) {
    const uint8_t* p = (const uint8_t*)at;
    if ((p[0] & 0xf0) == 0x40) p++;
    return p[0] == 0xff && (((p[1] >> 3) & 7) == 2 || ((p[1] >> 3) & 7) == 4);  // call / jmp through r/m
}

inline void on_trap(int, siginfo_t*, void* ctx) {
    for (size_t i = 0; i < g_poisonWords.size(); i++)
        if (*g_poisonWords[i] != g_poisonLast[i]) {
            g_poisonState ^= g_poisonState << 13, g_poisonState ^= g_poisonState >> 7, g_poisonState ^= g_poisonState << 17;
            *g_poisonWords[i] = g_poisonLast[i] = (uint32_t)g_poisonState;
            g_poisoned++;
        }
    if (!g_trace) return;
    uint64_t rip = ((ucontext_t*)ctx)->uc_mcontext.gregs[REG_RIP];
    bool in = in_image(rip);
    if (in) g_trace[(rip - g_exe.base) >> 3] |= 1 << ((rip - g_exe.base) & 7);
    if (g_prev && indirect_call(g_prev) && in) g_icalls.insert({g_prev - g_exe.base, rip - g_exe.base});
    g_prev = in ? rip : 0;
}

// pre.bin into memory: heap pages at their addresses (mapped once), .data pages into the mapped image, both rebased;
// the rest of .data as the dump has it and PROT_NONE (a run that reads it faults it in as missing).
inline std::vector<std::pair<uint64_t, uint64_t>> g_heapRuns;
// a (mapped) is on a page of pre.bin: Call.placed may write it without the run counting a missing page
inline bool inPre(uint64_t a) { return g_prePages.count(a & ~0xfffull); }
// The CRT's WakeAllConditionVariable, a .data pointer it resolves at startup that _Init_thread_notify 0x241a6e8 calls
// (a thread-safe static's first initialisation), wakes nobody: the replay runs one thread. A Call.placed; only a call
// that reads the pointer has its page.
MSABI inline void wakeNobody(void*) {}
inline void placeWakeNobody() {
    const uint64_t a = g_exe.base + 0x2e97510;
    if (inPre(a)) *(uint64_t*)a = (uint64_t)&wakeNobody;
}
inline void place(const std::vector<Page>& pre) {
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
            else g_prePages.insert((uint64_t)mapped(p.live));
    }
    std::memcpy((void*)(g_exe.base + kDataLo), g_dataPristine.data(), g_dataPristine.size());
    for (auto& p : pre) {
        if (p.unreadable) continue;
        std::memcpy(mapped(p.live), p.data, 0x1000);
        rebase(mapped(p.live), 0x1000, p.live);
    }
    for (auto [count, flag] : g_serial) {
        std::memset((void*)(g_exe.base + count), 0, 4);
        std::memset((void*)(g_exe.base + flag), 1, 1);
    }
    mprotect((void*)(g_exe.base + kDataLo), kDataHi - kDataLo, PROT_NONE);
    for (auto& p : pre)
        if (in_live(p.live) && !p.unreadable) mprotect(mapped(p.live), 0x1000, PROT_READ | PROT_WRITE);
    for (auto [count, flag] : g_serial)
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
inline Memory takeDown(const std::vector<Page>& pre) {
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

inline std::string where(uint64_t a) {
    char b[64];
    if (in_image(a)) std::snprintf(b, sizeof b, "img+%#lx", (unsigned long)(a - g_exe.base));
    else std::snprintf(b, sizeof b, "%#lx", (unsigned long)a);
    return b;
}

inline std::string stopReason(int code) {
    char b[128];
    if (code == 1 && in_image(g_faultRip))
        std::snprintf(b, sizeof b, "fault at rva %#lx address %#lx", (unsigned long)(g_faultRip - g_exe.base),
                      (unsigned long)g_faultAddr);
    else if (code == 1)
        std::snprintf(b, sizeof b, "fault at %#lx address %#lx", (unsigned long)g_faultRip, (unsigned long)g_faultAddr);
    else if (code == 2) std::snprintf(b, sizeof b, "unreached %#lx", (unsigned long)g_liftSite);
    else if (code == 4 && in_image(g_faultCaller))
        std::snprintf(b, sizeof b, "call to %#lx outside the image from rva %#lx", (unsigned long)g_faultRip,
                      (unsigned long)(g_faultCaller - g_exe.base));
    else if (code == 4)
        std::snprintf(b, sizeof b, "call to %#lx outside the image, return address %#lx", (unsigned long)g_faultRip,
                      (unsigned long)g_faultCaller);
    else if (code == 5 && in_image(g_faultRip))
        std::snprintf(b, sizeof b, "timed out at rva %#lx", (unsigned long)(g_faultRip - g_exe.base));
    else if (code == 5) std::snprintf(b, sizeof b, "timed out at %#lx", (unsigned long)g_faultRip);
    else if (code == 6) std::snprintf(b, sizeof b, "read the counter more than the game's %zu times", g_counter.size());
    else if (code == 7) std::snprintf(b, sizeof b, "read timeGetTime more than the game's %zu times", g_time.size());
    else std::snprintf(b, sizeof b, "bad target rva %#lx at %#lx", (unsigned long)g_liftTarget,
                       (unsigned long)g_liftSite);
    return b;
}

// The call runs at the game's entry rsp. Below it, the stack is ours: kStackBelow bytes mapped where pre.bin has
// no page and filled with a pattern for each run (the game's held thread has the hook's frames there); the page
// holding the entry rsp, with the caller's frames above it, comes from the game like any heap page. Memory below
// the entry rsp, the return address slot and the shadow space are dead after the return and left out of every diff.
constexpr uint64_t kStackBelow = 0x100000;
inline uint64_t g_entryRsp = 0;

inline void mapStack() {
    for (uint64_t p = (g_entryRsp & ~0xfffull) - kStackBelow; p < (g_entryRsp & ~0xfffull); p += 0x1000)
        if (mmap((void*)p, 0x1000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) ==
            MAP_FAILED && errno != EEXIST) {
            std::fprintf(stderr, "cannot map the stack page %#lx\n", (unsigned long)p);
            std::exit(2);
        }
}

// nan: every float lane a quiet NaN with a random payload. Vector code multiplies the unwritten w lanes of stack
// vectors by 0, which hides a random fill (0) but not a NaN one; the game's stack there holds NaNs (0xffffffff).
inline void fillStack(uint64_t seed, bool nan) {
    for (uint64_t a = (g_entryRsp & ~0xfffull) - kStackBelow; a < (g_entryRsp & ~7ull); a += 8) {
        seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
        *(uint64_t*)a = nan ? seed | 0x7fc000007fc00000ull : seed;
    }
}

inline std::set<uint64_t> g_placedWords;  // the words Call.placed changes: the replay's own, like the dead stack
// Words no comparison looks at: the stack below the entry rsp (and its argument slots) and the placed words.
inline bool unchecked(uint64_t a) {
    return (a >= (g_entryRsp & ~0xfffull) - kStackBelow && a < g_entryRsp + 0x28) || g_placedWords.count(a);
}

// Jumps to fn with every register of *regs, rsp included ([rsp] gets the return address), and comes back on the
// host's stack with the host's callee-saved registers.
extern "C" void heldEnter(const ts::Regs* regs, uint64_t fn);
asm(R"(
    .intel_syntax noprefix
    .data
    .balign 8
heldHostRsp: .quad 0
heldFn: .quad 0
    .text
    .globl heldEnter
heldEnter:
    push rbx
    push rbp
    push r12
    push r13
    push r14
    push r15
    mov [rip + heldHostRsp], rsp
    mov [rip + heldFn], rsi
    mov r11, rdi
    mov rsp, [r11 + 288]
    lea rax, [rip + heldBack]
    mov [rsp], rax
    movdqu xmm0, [r11 + 0]
    movdqu xmm1, [r11 + 16]
    movdqu xmm2, [r11 + 32]
    movdqu xmm3, [r11 + 48]
    movdqu xmm4, [r11 + 64]
    movdqu xmm5, [r11 + 80]
    movdqu xmm6, [r11 + 96]
    movdqu xmm7, [r11 + 112]
    movdqu xmm8, [r11 + 128]
    movdqu xmm9, [r11 + 144]
    movdqu xmm10, [r11 + 160]
    movdqu xmm11, [r11 + 176]
    movdqu xmm12, [r11 + 192]
    movdqu xmm13, [r11 + 208]
    movdqu xmm14, [r11 + 224]
    movdqu xmm15, [r11 + 240]
    mov rax, [r11 + 256]
    mov rcx, [r11 + 264]
    mov rdx, [r11 + 272]
    mov rbx, [r11 + 280]
    mov rbp, [r11 + 296]
    mov rsi, [r11 + 304]
    mov rdi, [r11 + 312]
    mov r8, [r11 + 320]
    mov r9, [r11 + 328]
    mov r10, [r11 + 336]
    mov r12, [r11 + 352]
    mov r13, [r11 + 360]
    mov r14, [r11 + 368]
    mov r15, [r11 + 376]
    mov r11, [r11 + 344]
    jmp [rip + heldFn]
heldBack:
    mov rsp, [rip + heldHostRsp]
    pop r15
    pop r14
    pop r13
    pop r12
    pop rbp
    pop rbx
    ret
    .att_syntax prefix
)");
static_assert(offsetof(ts::Regs, rax) == 256 && offsetof(ts::Regs, rsp) == 288 && offsetof(ts::Regs, r15) == 376);

// Words of a that differ from b, printed up to `show`; returns the count. With only: the words where a also differs
// from only; with except: not the words where a differs from except; with skip: not the words it accepts.
inline size_t diff(const char* what, const Memory& a, const Memory& b, const Memory* only, size_t show,
                   const Memory* except = nullptr, const std::function<bool(uint64_t)>* skip = nullptr) {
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
        const Memory::mapped_type* we = nullptr;
        if (except) {
            auto ie = except->find(p);
            if (ie != except->end()) we = &ie->second;
        }
        for (uint32_t o = 0; o < 0x1000; o += 4) {
            if (unchecked(p + o)) continue;
            if (std::memcmp(wa.data() + o, ib->second.data() + o, 4) == 0) continue;
            if (wo && std::memcmp(wo->data() + o, wa.data() + o, 4) == 0) continue;
            if (we && std::memcmp(we->data() + o, wa.data() + o, 4) != 0) continue;
            if (skip && (*skip)(p + o)) continue;
            if (n++ < show) {
                uint32_t x, y;
                std::memcpy(&x, wa.data() + o, 4), std::memcpy(&y, ib->second.data() + o, 4);
                std::printf("  %s %s: %08x vs %08x\n", what, where(p + o).c_str(), x, y);
            }
        }
    }
    return n;
}

// The call under test. setup runs once after the images are mapped (import slots, the translation's TEB). The
// original is the function at rva, entered with every register of the held call; the translation runs the call on
// those registers, at the entry rsp r.rsp (lift.py --rsp-arg) for the stack below it to match. placed (optional)
// runs each time the pages are placed, before the first snapshot and every run; the words it changes are not
// compared, and --chain-out keeps the game's value for them. A call without a translation yet
// (lifted from its --trace) runs only --missing and --trace.
using Residue = std::vector<std::pair<uint64_t, const char*>>;

struct Call {
    const char* hook;
    std::vector<std::pair<uint64_t, uint64_t>> serial;  // job count (u32 = 0) / inline flag (u8 = 1) rvas
    std::function<void(const ts::Regs&)> setup;
    uint64_t rva;
    std::function<void(const ts::Regs&)> translation;
    std::function<void()> placed;  // after the pages are placed for each run (code of other modules in pre.bin)
    // optional: the hook in <dir>/run (recorded while the game ran the held call) whose returns are the call's
    // QueryPerformanceCounter reads, in order; held::counter() gives them to both runs
    const char* counter = nullptr;
    // optional: the words (live addresses of 4 bytes) computed from stack bytes the calls the translation replaces
    // (the locks, ntdll, ucrt) left, each with its source, found from the held call's registers in the original's
    // memory after its run (q reads a u64 of it): not game behaviour, so left out of both diffs (those outside the
    // call's pages too: the call never touched them); --poison shows that nothing reads them
    std::function<Residue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r)> residue = {};
    // optional: the words (mapped addresses) the game's other threads write between the call's return and post.bin
    // because the call handed them work (a job's commands): left out of the original vs game comparison
    std::function<bool(uint64_t)> handedOff = {};
    // optional: the hook in <dir>/run of the timer start 0x12d3c0, which reads QueryPerformanceCounter into [this]
    // itself; its post dump "timer" ([rax], 8 bytes) is a counter read too, in order with the counter hook's
    const char* timer = nullptr;
    // the hook records 'crt' (Wine ucrtbase's thread data, recorder term crt) at entry and return: the call's path
    // calls rand, which both runs then draw from the game thread's seed, and the seeds after it are compared
    bool crt = false;
    // false: the runs do more than the held call had done when post.bin was read (work the call hands to other
    // threads, which the frozen game has not run), so their writes are not compared with post.bin
    bool compareGame = true;
    // optional: the hook in <dir>/run whose returns (eax) are the call's timeGetTime reads, in order;
    // held::timeRead() gives them to both runs
    const char* time = nullptr;
};

inline int heldStepMain(int argc, char** argv, const Call& call) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <dir> [--missing out [--fetch ctl]] [--trace out] [--serial out] "
                     "[--poison seed] [--chain file:dir] [--chain-out file]\n", argv[0]);
        return 2;
    }
    setvbuf(stdout, nullptr, _IOLBF, 0);
    std::string dir = argv[1];
    const char *missingOut = nullptr, *traceOut = nullptr, *serialOut = nullptr, *poison = nullptr, *chainIn = nullptr,
               *chainOut = nullptr;
    for (int i = 2; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--missing")) missingOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--trace")) traceOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--serial")) serialOut = argv[i + 1];
        else if (!std::strcmp(argv[i], "--poison")) poison = argv[i + 1];
        else if (!std::strcmp(argv[i], "--fetch")) g_fetchCtl = argv[i + 1], g_preBin = dir + "/pre.bin";
        else if (!std::strcmp(argv[i], "--chain")) chainIn = argv[i + 1];
        else if (!std::strcmp(argv[i], "--chain-out")) chainOut = argv[i + 1];
        else {
            std::fprintf(stderr, "unknown option %s\n", argv[i]);
            return 2;
        }
    }
    if (serialOut) {
        FILE* f = std::fopen(serialOut, "w");
        for (auto [count, flag] : call.serial) std::fprintf(f, "%lx %lx\n", (unsigned long)count, (unsigned long)flag);
        std::fclose(f);
        return 0;
    }
    auto rec = ts::Recording::load(dir);
    // the held call: the hook's last entry record (the recording stops while the call is held at its entry)
    const ts::HookDef* hook = rec.hook_by_name(call.hook);
    const ts::CallRecord* entryRecord = nullptr;
    for (const auto& cr : rec.records)
        if (hook && cr.hook == hook->id && cr.phase == 0) entryRecord = &cr;
    if (!entryRecord) {
        std::fprintf(stderr, "%s: no %s call\n", dir.c_str(), call.hook);
        return 2;
    }
    const ts::Call heldCall{hook, entryRecord->seq, entryRecord->frame, entryRecord, nullptr};
    const ts::Regs r = heldCall.pre_regs();
    const auto tls = heldCall.pre_dump("tls_block");
    if (tls.size() != 8) {
        std::fprintf(stderr, "%s: the %s call has no 8-byte tls_block dump\n", dir.c_str(), call.hook);
        return 2;
    }
    std::memcpy(&g_tlsBlock, tls.data(), 8);
    if (call.crt) {
        const auto crt = heldCall.pre_dump("crt");
        if (crt.size() != 0x40) {
            std::fprintf(stderr, "%s: the %s call's crt dump is not 0x40 bytes\n", dir.c_str(), call.hook);
            return 2;
        }
        g_hasCrt = true;
        std::memcpy(&g_crtSeed, crt.data() + 0x1c, 4);
    }
    g_serial = call.serial;
    g_counterZero = missingOut != nullptr;
    if (call.counter && !missingOut) {
        const auto run = ts::Recording::load(dir + "/run");
        std::vector<std::pair<uint64_t, uint64_t>> reads;  // seq, value
        for (const auto& c : run.calls(call.counter))
            if (c.pre->tid == entryRecord->tid) reads.emplace_back(c.seq, c.post_regs().rax);
        if (call.timer)
            for (const auto& c : run.calls(call.timer))
                if (c.pre->tid == entryRecord->tid) {
                    const auto t = c.post_dump("timer");
                    if (t.size() != 8) {
                        std::fprintf(stderr, "%s: a %s call has no 8-byte timer dump\n", dir.c_str(), call.timer);
                        return 2;
                    }
                    uint64_t v;
                    std::memcpy(&v, t.data(), 8);
                    reads.emplace_back(c.seq, v);
                }
        std::sort(reads.begin(), reads.end());
        for (const auto& [seq, v] : reads) g_counter.push_back(v);
    }
    if (call.time && !missingOut) {
        const auto run = ts::Recording::load(dir + "/run");
        for (const auto& c : run.calls(call.time))
            if (c.pre->tid == entryRecord->tid) g_time.push_back(static_cast<uint32_t>(c.post_regs().rax));
    }
    // at the game's base: the dump's .data holds live pointers, and the stack keeps return addresses
    g_live = rec.image_base;
    load_images(TSE_GTA_DUMP, g_live);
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
    for (uint64_t& s : g_tls_slots) s = g_tlsBlock;
    call.setup(r);
    std::printf("%s: %zu pages\n", call.hook, pre.size());

    ts::Regs entry = r;
    for (uint64_t* q = &entry.rax; q <= &entry.r15; ++q) *q = (uint64_t)mapped(*q);
    g_entryRsp = r.rsp;
    // Each run starts from pre.bin with the stack below the entry rsp filled from seed (fillStack).
    auto run = [&](uint64_t seed, bool nan, const std::function<void()>& body) {
        place(pre);
        if (call.placed) call.placed();
        fillStack(seed, nan);
        g_counterNext = 0;
        g_timeNext = 0;
        if (g_hasCrt) {
            std::memcpy(gd::g_thread_data + 0x1c, &g_crtSeed, 4);
            crtRandSeed = g_crtSeed;
        }
        int code = sigsetjmp(g_callJmp, 1);
        if (code == 0) {
            alarm(traceOut || poison ? kTraceCallSeconds : !g_fetchCtl.empty() ? kFetchCallSeconds : kCallSeconds);
            body();
        }
        alarm(0);
        if (!code && !g_counterZero && g_counterNext != g_counter.size()) {
            std::printf("the run read the counter %zu times, the game %zu\n", g_counterNext, g_counter.size());
            std::exit(1);
        }
        if (!code && !g_counterZero && g_timeNext != g_time.size()) {
            std::printf("the run read timeGetTime %zu times, the game %zu\n", g_timeNext, g_time.size());
            std::exit(1);
        }
        return code;
    };
    auto original = [&] {
        if (traceOut) asm volatile("pushfq\n orq $0x100, (%%rsp)\n popfq" ::: "cc", "memory");
        heldEnter(&entry, g_exe.base + call.rva);
        if (traceOut) asm volatile("pushfq\n andq $-0x101, (%%rsp)\n popfq" ::: "cc", "memory");
    };
    g_placed = call.placed;
    place(pre);
    const Memory unplaced = takeDown(pre);
    if (call.placed) call.placed();
    const Memory before = takeDown(pre);
    for (auto& [p, w] : before)
        for (uint32_t o = 0; o < 0x1000; o += 4)
            if (std::memcmp(w.data() + o, unplaced.at(p).data() + o, 4) != 0) g_placedWords.insert(p + o);
    mapStack();
    if (traceOut) g_trace = (uint8_t*)calloc(g_exe.size / 8 + 1, 1);
    int code = run(2, false, original);
    if (code) std::printf("original: %s\n", stopReason(code).c_str());
    const Memory orig = takeDown(pre);
    uint32_t origSeed;
    std::memcpy(&origSeed, gd::g_thread_data + 0x1c, 4);
    if (missingOut) {
        FILE* f = std::fopen(missingOut, "w");
        for (uint64_t p : g_missing) std::fprintf(f, "%lx\n", (unsigned long)p);
        std::fclose(f);
        std::printf("original %s, %zu missing pages\n", code ? "stopped" : "returned", g_missing.size());
    }
    if (traceOut) {
        FILE* f = std::fopen(traceOut, "w");
        size_t k = 0;
        for (uint64_t a = 0; a < g_exe.size; a++)
            if (g_trace[a >> 3] & (1 << (a & 7))) std::fprintf(f, "%lx\n", (unsigned long)a), k++;
        std::fclose(f);
        f = std::fopen((std::string(traceOut) + ".icalls").c_str(), "w");
        for (auto [site, t] : g_icalls) std::fprintf(f, "%lx rva %lx\n", (unsigned long)site, (unsigned long)t);
        std::fclose(f);
        std::printf("trace: %zu instructions, %zu indirect call targets\n", k, g_icalls.size());
    }
    if (missingOut || traceOut) return code ? 1 : 0;
    if (!call.translation) {
        std::printf("%s: no translation yet; only --missing and --trace\n", call.hook);
        return 2;
    }
    if (code || !g_missing.empty()) {
        std::printf("the original needs %zu pages outside pre.bin\n", g_missing.size());
        return 1;
    }
    auto readOrig = [&](uint64_t live) {
        const uint64_t a = (uint64_t)mapped(live);
        auto io = orig.find(a & ~0xfffull);
        if (io == orig.end() || (a & 0xfff) > 0xff8) {
            std::fprintf(stderr, "%s: Call.residue reads %#lx, not in the call's pages\n", call.hook, (unsigned long)live);
            std::exit(2);
        }
        uint64_t v;
        std::memcpy(&v, io->second.data() + (a & 0xfff), 8);
        return v;
    };
    // the residue words in the call's pages: a word the call never touched cannot differ
    Residue residueWords;
    if (call.residue)
        for (const auto& w : call.residue(readOrig, r))
            if (orig.count((uint64_t)mapped(w.first) & ~0xfffull)) residueWords.push_back(w);
    // a residue word as the original left it, into m
    auto keepResidue = [&](Memory& m, uint64_t live, const char* what) {
        uint64_t a = (uint64_t)mapped(live);
        auto im = m.find(a & ~0xfffull);
        auto io = orig.find(a & ~0xfffull);
        if (im == m.end() || io == orig.end()) {
            std::fprintf(stderr, "residue word %#lx (%s) is not in the call's pages\n", (unsigned long)live, what);
            std::exit(2);
        }
        bool differs = std::memcmp(im->second.data() + (a & 0xfff), io->second.data() + (a & 0xfff), 4) != 0;
        std::memcpy(im->second.data() + (a & 0xfff), io->second.data() + (a & 0xfff), 4);
        return differs;
    };
    if (poison) {
        g_poisonState = std::strtoull(poison, nullptr, 0) << 1 | 1;
        code = run(2, false, [&] {
            for (auto [live, what] : residueWords) {
                g_poisonWords.push_back((uint32_t*)mapped(live));
                g_poisonLast.push_back(*g_poisonWords.back());
            }
            asm volatile("pushfq\n orq $0x100, (%%rsp)\n popfq" ::: "cc", "memory");
            heldEnter(&entry, g_exe.base + call.rva);
            asm volatile("pushfq\n andq $-0x101, (%%rsp)\n popfq" ::: "cc", "memory");
        });
        g_poisonWords.clear();
        g_poisonLast.clear();
        Memory poisoned = takeDown(pre);
        if (code) {
            std::printf("poisoned original: %s\n", stopReason(code).c_str());
            return 1;
        }
        size_t kept = 0;
        for (auto [a, what] : residueWords) kept += keepResidue(poisoned, a, what);
        size_t other = diff("poisoned vs original", poisoned, orig, nullptr, 20);
        std::printf("%s: poison %s: %zu writes of the %zu residue words replaced, %zu of the words end poisoned; the "
                    "original differs from the unpoisoned one in %zu other words\n",
                    call.hook, poison, g_poisoned, residueWords.size(), kept, other);
        return other ? 1 : 0;
    }

    code = run(1, true, original);
    const Memory otherStack = takeDown(pre);
    if (code) {
        std::printf("original on another stack fill: %s\n", stopReason(code).c_str());
        return 1;
    }
    auto loadMemory = [](const std::string& path) {
        Memory m;
        for (const Page& p : loadPages(path)) {
            if (p.unreadable) continue;
            auto& v = m[(uint64_t)mapped(p.live)];
            v.assign(p.data, p.data + 0x1000);
            rebase(v.data(), 0x1000, p.live);
        }
        return m;
    };
    // --chain: the words the previous translation wrote, where the game left them from that call's return to this call
    std::vector<std::pair<uint64_t, uint32_t>> chained;
    if (chainIn) {
        const std::string spec = chainIn;
        const size_t colon = spec.find(':');
        if (colon == std::string::npos) {
            std::fprintf(stderr, "--chain wants file:dir\n");
            return 2;
        }
        const Memory prevPre = loadMemory(spec.substr(colon + 1) + "/pre.bin");
        const Memory prevPost = loadMemory(spec.substr(colon + 1) + "/post.bin");
        for (const Page& p : loadPages(spec.substr(0, colon))) {
            auto ib = before.find(p.live);
            auto ia = prevPre.find(p.live);
            auto ip = prevPost.find(p.live);
            if (ib == before.end() || ia == prevPre.end() || ip == prevPost.end()) continue;
            for (uint32_t o = 0; o < 0x1000; o += 4) {
                uint32_t game, entry, prev, mine;
                std::memcpy(&game, ib->second.data() + o, 4);
                std::memcpy(&entry, ia->second.data() + o, 4);
                std::memcpy(&prev, ip->second.data() + o, 4);
                std::memcpy(&mine, p.data + o, 4);
                if (!unchecked(p.live + o) && mine != entry && game == prev && mine != game)
                    chained.push_back({p.live + o, mine});
            }
        }
    }
    code = run(2, false, [&] {
        for (auto [a, v] : chained) *(uint32_t*)a = v;
        call.translation(entry);
    });
    Memory lifted = takeDown(pre);
    const uint32_t liftSeed = crtRandSeed;
    if (code) {
        std::printf("translation: %s\n", stopReason(code).c_str());
        return 1;
    }

    const Memory post = loadMemory(dir + "/post.bin");
    if (chainOut) {
        // a word the original took from stack it had not written holds the game's stack bytes, so does a residue word,
        // and the stack below the entry rsp is dead: the game's value
        std::set<uint64_t> residueAt;
        for (auto [a, what] : residueWords) residueAt.insert((uint64_t)mapped(a));
        FILE* f = std::fopen(chainOut, "wb");
        for (auto& [p, bytes] : lifted) {
            Page page{p, 0, {}};
            std::memcpy(page.data, bytes.data(), 0x1000);
            auto io = orig.find(p), is = otherStack.find(p), ip = post.find(p);
            if (io != orig.end() && is != otherStack.end() && ip != post.end())
                for (uint32_t o = 0; o < 0x1000; o += 4)
                    if (unchecked(p + o) || residueAt.count(p + o) ||
                        std::memcmp(io->second.data() + o, is->second.data() + o, 4) != 0)
                        std::memcpy(page.data + o, ip->second.data() + o, 4);
            std::fwrite(&page, sizeof page, 1, f);
        }
        std::fclose(f);
    }
    size_t written = diff("written", orig, before, nullptr, 0);
    size_t fromStack = diff("from the stack", orig, otherStack, nullptr, 0);
    size_t residue = 0;
    for (auto [a, what] : residueWords) residue += keepResidue(lifted, a, what);
    size_t liftDiff = diff("translation vs original", lifted, orig, nullptr, 20);
    std::set<uint64_t> residueAt;
    for (auto [a, what] : residueWords) residueAt.insert((uint64_t)mapped(a));
    const std::function<bool(uint64_t)> notGame = [&](uint64_t a) {
        return residueAt.count(a) || (call.handedOff && call.handedOff(a));
    };
    size_t gameDiff = !call.compareGame ? 0
                                        : diff("original vs game, written", orig, post, &before, 20, &otherStack,
                                               &notGame);
    if (g_hasCrt) {
        // the held call's return: <dir>/run starts while the call is held, so it has the return record only
        const auto run = ts::Recording::load(dir + "/run");
        const ts::HookDef* runHook = run.hook_by_name(call.hook);
        const ts::CallRecord* ret = nullptr;
        for (const auto& cr : run.records)
            if (runHook && cr.hook == runHook->id && cr.phase == 1 && cr.tid == entryRecord->tid && !ret) ret = &cr;
        const std::span<const uint8_t> gameCrt =
            ret ? ts::Call{runHook, ret->seq, ret->frame, nullptr, ret}.post_dump("crt") : std::span<const uint8_t>{};
        if (gameCrt.size() != 0x40) {
            std::fprintf(stderr, "%s: <dir>/run has no %s return with a crt dump\n", dir.c_str(), call.hook);
            return 2;
        }
        uint32_t gameSeed;
        std::memcpy(&gameSeed, gameCrt.data() + 0x1c, 4);
        std::printf("rand seed %08x -> original %08x, translation %08x, game %08x\n", g_crtSeed, origSeed, liftSeed,
                    gameSeed);
        liftDiff += liftSeed != origSeed;
        gameDiff += origSeed != gameSeed;
    }
    size_t elsewhere = 0;
    for (auto& [p, wb] : before) {
        auto io = orig.find(p);
        auto is = otherStack.find(p);
        auto ip = post.find(p);
        if (io == orig.end() || is == otherStack.end() || ip == post.end()) continue;
        // neither original run wrote it (on the other stack fill it may come from stack bytes)
        for (uint32_t o = 0; o < 0x1000; o += 4)
            if (!unchecked(p + o) && std::memcmp(io->second.data() + o, wb.data() + o, 4) == 0 &&
                std::memcmp(is->second.data() + o, wb.data() + o, 4) == 0 &&
                std::memcmp(ip->second.data() + o, wb.data() + o, 4) != 0 && elsewhere++ < 20) {
                uint32_t x, y;
                std::memcpy(&x, wb.data() + o, 4), std::memcpy(&y, ip->second.data() + o, 4);
                std::printf("  game, not written by the original %s: %08x -> %08x\n", where(p + o).c_str(), x, y);
            }
    }
    if (chainIn) std::printf("%s: the translation started from %zu words of %s\n", call.hook, chained.size(), chainIn);
    std::printf("%s: original wrote %zu words, %zu of them from stack memory it had not written; translation differs "
                "from the original in %zu (and in %zu of the %zu residue words left out), the original from the "
                "game in %zu of its other writes%s; the game changed %zu words the original did not write\n",
                call.hook, written, fromStack, liftDiff, residue, residueWords.size(), gameDiff,
                call.compareGame ? "" : " (not compared)", elsewhere);
    return liftDiff || gameDiff ? 1 : 0;
}

}  // namespace held

uint64_t G(uint64_t rva) { return held::g_exe.base + rva; }
uint64_t liftCode(uint64_t p) { return p - held::g_exe.base; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    held::g_liftSite = site;
    held::g_liftTarget = target;
    siglongjmp(held::g_callJmp, 3);
}
[[noreturn]] void liftUnreached(uint64_t rva) {
    held::g_liftSite = rva;
    siglongjmp(held::g_callJmp, 2);
}
