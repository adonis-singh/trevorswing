// In-process helpers for static analysis: image dump, native handler resolution, code checksums, memory peeks.
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <fstream>
#include <set>

#include "common.h"

// File layout: "TSDUMP01", u64 image base, u64 image size, then image_size bytes of the mapped image (pages that
// are not committed or not readable are written as zeros; their ranges are listed in the returned summary).
std::string dump_image(const std::string& path) {
    FILE* f = fopen(path.c_str(), "wb");
    if (!f) return "err cannot create " + path;
    uint64_t base = g_image_base, size = g_image_size;
    fwrite("TSDUMP01", 1, 8, f);
    fwrite(&base, 8, 1, f);
    fwrite(&size, 8, 1, f);
    std::vector<uint8_t> zeros(1 << 16);
    std::string holes;
    uint64_t a = base, end = base + size, zero_bytes = 0;
    while (a < end) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)a, &mbi, sizeof mbi)) fatal("VirtualQuery failed at %llx", a);
        uint64_t rend = (uint64_t)mbi.BaseAddress + mbi.RegionSize;
        if (rend > end) rend = end;
        bool ok = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mbi.Protect != 0;
        if (ok) {
            fwrite((void*)a, 1, rend - a, f);
        } else {
            for (uint64_t z = a; z < rend; z += zeros.size())
                fwrite(zeros.data(), 1, std::min<uint64_t>(zeros.size(), rend - z), f);
            char buf[64];
            snprintf(buf, sizeof buf, " %llx-%llx", (unsigned long long)(a - base), (unsigned long long)(rend - base));
            holes += buf;
            zero_bytes += rend - a;
        }
        a = rend;
    }
    fclose(f);
    char buf[128];
    snprintf(buf, sizeof buf, "ok base=%llx size=%llx zero_bytes=%llx holes=", (unsigned long long)base,
             (unsigned long long)size, (unsigned long long)zero_bytes);
    log("dumped image to %s: %s%s", path.c_str(), buf, holes.c_str());
    return buf + holes;
}

// Every other thread of the process, suspended (GetThreadContext returns once a suspension has taken effect). Handles
// are collected before the first suspension: a suspended thread may hold the heap lock.
static std::vector<HANDLE> suspend_other_threads() {
    std::vector<HANDLE> threads;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te = {sizeof te};
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    for (BOOL more = Thread32First(snap, &te); more; more = Thread32Next(snap, &te))
        if (te.th32OwnerProcessID == pid && te.th32ThreadID != self)
            if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID))
                threads.push_back(h);
    CloseHandle(snap);
    for (HANDLE h : threads) SuspendThread(h);
    CONTEXT ctx;
    ctx.ContextFlags = CONTEXT_CONTROL;
    for (HANDLE h : threads) GetThreadContext(h, &ctx);
    return threads;
}

// File layout: "TSMEM001", u64 image base, u64 image size, then per chunk {u64 address, u64 size, size bytes}: every committed readable private
// region and the game image (no other DLLs, no file mappings, no write-combined GPU memory), read with
// ReadProcessMemory in 1 MB chunks so a region freed during the dump is left out, not a fault. Every other thread
// is suspended from the start to the end of the dump, so the memory is one moment of the whole process; between
// the first suspension and the resume nothing here touches the heap.
std::string dump_memory(const std::string& path) {
    HANDLE f = CreateFileA(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return "err cannot create " + path;
    auto put = [&](const void* p, DWORD n) {
        DWORD w;
        if (!WriteFile(f, p, n, &w, nullptr) || w != n) fatal("dump_memory: write to %s failed", path.c_str());
    };
    put("TSMEM001", 8);
    const uint64_t image[2] = {g_image_base, g_image_size};
    put(image, 16);
    constexpr uint64_t kChunk = 1 << 20;
    std::vector<uint8_t> buf(kChunk);
    uint64_t regions = 0, bytes = 0, skipped = 0;
    const DWORD t0 = GetTickCount();
    const std::vector<HANDLE> threads = suspend_other_threads();
    for (uint64_t a = 0x10000; a < 0x800000000000ull;) {
        MEMORY_BASIC_INFORMATION mbi;
        if (!VirtualQuery((void*)a, &mbi, sizeof mbi)) break;
        const uint64_t lo = (uint64_t)mbi.BaseAddress, hi = lo + mbi.RegionSize;
        const bool game = lo >= g_image_base && lo < g_image_base + g_image_size;
        const bool ok = mbi.State == MEM_COMMIT && (mbi.Type == MEM_PRIVATE || (mbi.Type == MEM_IMAGE && game)) &&
                        !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD | PAGE_WRITECOMBINE | PAGE_NOCACHE)) &&
                        mbi.Protect != 0;
        for (uint64_t c = lo; ok && c < hi; c += kChunk) {
            const uint64_t n = std::min(kChunk, hi - c);
            SIZE_T got = 0;
            if (!ReadProcessMemory(GetCurrentProcess(), (void*)c, buf.data(), n, &got) || got != n) {
                skipped += n;
                continue;
            }
            const uint64_t head[2] = {c, n};
            put(head, 16);
            put(buf.data(), (DWORD)n);
            regions++;
            bytes += n;
        }
        a = hi;
    }
    for (HANDLE h : threads) {
        ResumeThread(h);
        CloseHandle(h);
    }
    CloseHandle(f);
    char r[128];
    snprintf(r, sizeof r, "ok %llu %llu %llu %lu %zu", (unsigned long long)regions, (unsigned long long)bytes,
             (unsigned long long)skipped, (unsigned long)(GetTickCount() - t0), threads.size());
    log("dumped memory to %s: chunks bytes skipped ms suspended-threads = %s", path.c_str(), r + 3);
    return r;
}

// rage::scrProgram fields used by InitNativeTables (YimMenuV2 src/types/script/scrProgram.hpp):
// +0x2C u32 native count, +0x40 u64* native entry points (hashes in, handler pointers out).
std::string init_natives(uint64_t rva, const std::string& in, const std::string& out) {
    std::ifstream f(in);
    if (!f) return "err cannot open " + in;
    std::vector<uint64_t> hashes;
    for (std::string line; std::getline(f, line);)
        if (!line.empty()) hashes.push_back(strtoull(line.c_str(), nullptr, 16));
    std::vector<uint64_t> table = hashes;
    alignas(16) uint8_t program[0x100] = {};
    *(uint32_t*)(program + 0x2C) = (uint32_t)table.size();
    *(uint64_t**)(program + 0x40) = table.data();
    auto fn = (void (*)(void*))(g_image_base + rva);
    log("InitNativeTables at rva %llx with %zu hashes", (unsigned long long)rva, hashes.size());
    fn(program);
    FILE* o = fopen(out.c_str(), "w");
    if (!o) return "err cannot create " + out;
    size_t in_image = 0;
    for (size_t i = 0; i < hashes.size(); i++) {
        uint64_t h = table[i];
        bool img = h >= g_image_base && h < g_image_base + g_image_size;
        in_image += img;
        fprintf(o, "%016llx %llx %d\n", (unsigned long long)hashes[i],
                (unsigned long long)(img ? h - g_image_base : h), img);
    }
    fclose(o);
    log("natives resolved: %zu of %zu inside the image", in_image, hashes.size());
    return "ok " + std::to_string(in_image) + "/" + std::to_string(hashes.size());
}

// ---- data watchpoint: debug register 0 on every thread of the process, VEH counts the trapping instructions.
// A data breakpoint traps after the access; ExceptionAddress is the instruction following the access.
struct WatchHit {
    uint64_t rip;
    uint64_t count;
    DWORD tid;
    uint64_t value;      // 8 bytes at the watched address after the last hit
    uint64_t callers[4];  // return addresses of the first hit, unwound from the exception context
};
static WatchHit g_hits[64];
static LONG g_nhits;  // guarded by g_watch_cs
static volatile uint64_t g_watch_addr;
static volatile LONG g_armed;
static volatile LONG g_watch_reads;  // read watches must not touch the watched address from the handler

static void unwind_callers(const CONTEXT* c, uint64_t out[4]) {
    CONTEXT ctx = *c;
    for (int i = 0; i < 4; i++) {
        uint64_t base;
        RUNTIME_FUNCTION* f = RtlLookupFunctionEntry(ctx.Rip, &base, nullptr);
        if (!f) {
            ctx.Rip = *(uint64_t*)ctx.Rsp;
            ctx.Rsp += 8;
        } else {
            void* handler_data;
            uint64_t frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, ctx.Rip, f, &ctx, &handler_data, &frame, nullptr);
        }
        out[i] = ctx.Rip;
    }
}
static CRITICAL_SECTION g_watch_cs;

static LONG CALLBACK watch_veh(EXCEPTION_POINTERS* ep) {
    // Wine does not always report Dr6, so every single-step while a watch is armed counts as a hit.
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !g_armed) return EXCEPTION_CONTINUE_SEARCH;
    uint64_t rip = (uint64_t)ep->ExceptionRecord->ExceptionAddress;
    EnterCriticalSection(&g_watch_cs);
    int i = 0;
    while (i < g_nhits && g_hits[i].rip != rip) i++;
    if (i == g_nhits && i < 64) {
        g_hits[i] = {rip, 0, GetCurrentThreadId(), 0, {}};
        unwind_callers(ep->ContextRecord, g_hits[i].callers);
        g_nhits++;
    }
    if (i < 64) {
        g_hits[i].count++;
        if (!g_watch_reads) g_hits[i].value = *(volatile uint64_t*)g_watch_addr;
    }
    LeaveCriticalSection(&g_watch_cs);
    ep->ContextRecord->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

// Sets (dr7 != 0) or clears (dr7 == 0) DR0 on every other thread; returns the number of threads changed.
static int set_dr0_all(uint64_t addr, uint64_t dr7) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te{sizeof te};
    int n = 0;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, te.th32ThreadID);
        if (!t) continue;
        SuspendThread(t);
        CONTEXT c{};
        c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
        if (GetThreadContext(t, &c)) {
            c.Dr0 = addr;
            c.Dr7 = dr7;
            c.Dr6 = 0;
            n += SetThreadContext(t, &c) != 0;
        }
        ResumeThread(t);
        CloseHandle(t);
    }
    CloseHandle(snap);
    return n;
}

std::string watch_writes(const std::string& expr, uint32_t len, uint32_t ms, bool reads) {
    static bool inited = false;
    if (!inited) {
        InitializeCriticalSection(&g_watch_cs);
        AddVectoredExceptionHandler(1, watch_veh);
        inited = true;
    }
    static const Ctx zero{};
    uint64_t a;
    if (!eval_expr(*parse_expr(expr), zero, zero, &a)) return "err unreadable expression";
    uint64_t lenbits = len == 1 ? 0 : len == 2 ? 1 : len == 8 ? 2 : len == 4 ? 3 : 4;
    if (lenbits == 4 || a % len) return "err len must be 1/2/4/8 and the address aligned to it";
    g_nhits = 0;
    g_watch_addr = a;
    g_watch_reads = reads;
    uint64_t dr7 = 1 | (uint64_t)(reads ? 3 : 1) << 16 | lenbits << 18;
    g_armed = 1;
    int n = set_dr0_all(a, dr7);
    Sleep(ms);
    set_dr0_all(0, 0);
    Sleep(100);  // traps already raised on other threads are still dispatched to watch_veh
    g_armed = 0;
    std::string r = "ok addr=" + std::to_string(a) + " threads=" + std::to_string(n) + " hits=";
    char buf[96];
    auto fmt = [&](uint64_t a) {
        bool img = a >= g_image_base && a < g_image_base + g_image_size;
        snprintf(buf, sizeof buf, "%s%llx", img ? "" : "abs:", (unsigned long long)(img ? a - g_image_base : a));
        return std::string(buf);
    };
    for (int i = 0; i < g_nhits; i++) {
        const WatchHit& h = g_hits[i];
        r += (i ? "," : "") + fmt(h.rip) + ":" + std::to_string(h.count) + ":t" + std::to_string(h.tid) + ":";
        snprintf(buf, sizeof buf, "%016llx", (unsigned long long)h.value);
        r += buf;
        r += ":<" + fmt(h.callers[0]) + "<" + fmt(h.callers[1]) + "<" + fmt(h.callers[2]) + "<" + fmt(h.callers[3]);
    }
    log("watch %s len %u %u ms: %s", expr.c_str(), len, ms, r.c_str());
    return r;
}

std::string crc_range(uint64_t rva, uint64_t size) {
    uint64_t a = g_image_base + rva;
    if (!readable(a, size)) return "err unreadable";
    uint64_t h = 0xcbf29ce484222325ull;
    for (uint64_t i = 0; i < size; i++) h = (h ^ ((const uint8_t*)a)[i]) * 0x100000001b3ull;
    char buf[64];
    snprintf(buf, sizeof buf, "ok %016llx", (unsigned long long)h);
    return buf;
}

static bool page_readable(uint64_t page) {
    MEMORY_BASIC_INFORMATION mbi;
    return VirtualQuery((void*)page, &mbi, sizeof mbi) && mbi.State == MEM_COMMIT &&
           !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) && mbi.Protect != 0;
}

std::string peek_pages(const std::string& in, const std::string& out, int depth, uint32_t max_pages) {
    std::ifstream f(in);
    if (!f) return "err cannot read " + in;
    std::set<uint64_t> seen;
    std::vector<uint64_t> level;
    std::string kind, hex;
    while (f >> kind >> hex) {
        uint64_t p = strtoull(hex.c_str(), nullptr, 16) & ~0xfffull;
        if (kind == "h") seen.insert(p);
        else if (kind == "w") level.push_back(p);
        else return "err bad line " + kind + " " + hex + " in " + in;
    }
    FILE* o = fopen(out.c_str(), "wb");
    if (!o) return "err cannot write " + out;
    uint64_t pages = 0, unreadable = 0;
    for (int d = 0; !level.empty(); d++) {
        std::vector<uint64_t> next;
        for (uint64_t p : level) {
            if (!seen.insert(p).second || pages == max_pages) continue;
            const bool ok = page_readable(p);
            const uint64_t head[2] = {p, ok ? 0ull : 1ull};
            static const uint8_t zero[4096] = {};
            fwrite(head, 8, 2, o);
            fwrite(ok ? (const void*)p : zero, 1, 4096, o);
            pages++;
            if (!ok) {
                unreadable++;
                continue;
            }
            if (d == depth) continue;
            for (const uint64_t* v = (const uint64_t*)p; v < (const uint64_t*)(p + 4096); v++)
                if (*v % 8 == 0 && *v >= 0x10000 && *v < 0x800000000000ull &&
                    !(*v >= g_image_base && *v < g_image_base + g_image_size) && !seen.count(*v & ~0xfffull))
                    next.push_back(*v & ~0xfffull);
        }
        level.swap(next);
    }
    fclose(o);
    char buf[64];
    snprintf(buf, sizeof buf, "ok %llu %llu", (unsigned long long)pages, (unsigned long long)unreadable);
    return buf;
}

std::string peek(const std::string& expr, uint32_t size) {
    static const Ctx zero{};
    uint64_t a;
    std::vector<Term>* e = parse_expr(expr);
    bool ok = eval_expr(*e, zero, zero, &a);
    if (!ok || !readable(a, size)) return "err unreadable";
    std::string r = "ok ";
    char buf[32];
    snprintf(buf, sizeof buf, "%llx ", (unsigned long long)a);
    r += buf;
    for (uint32_t i = 0; i < size; i++) {
        snprintf(buf, sizeof buf, "%02x", ((const uint8_t*)a)[i]);
        r += buf;
    }
    return r;
}

std::string poke(const std::string& expr, const std::string& hex) {
    static const Ctx zero{};
    uint64_t a;
    std::vector<Term>* e = parse_expr(expr);
    if (hex.empty() || hex.size() % 2) return "err usage: poke <expr> <hex bytes>";
    std::vector<uint8_t> v(hex.size() / 2);
    for (size_t i = 0; i < v.size(); i++) v[i] = (uint8_t)strtoul(hex.substr(2 * i, 2).c_str(), nullptr, 16);
    if (!eval_expr(*e, zero, zero, &a) || !readable(a, (uint32_t)v.size())) return "err unreadable";
    std::string r = peek(expr, (uint32_t)v.size());
    memcpy((void*)a, v.data(), v.size());
    return r;
}
