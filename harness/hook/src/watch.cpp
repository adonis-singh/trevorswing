// Hardware write watchpoint (spec directive 'watch <expr> <len>' under a hook): the hook's first call evaluates
// the address; a watch thread then sets DR0 (break on write) on every thread of the game, and keeps arming new
// threads once a second. Each write raises a single-step exception after the writing instruction; the handler
// records that address (the instruction AFTER the write), its callers, the frame and the value now at the address.
#include <windows.h>
#include <tlhelp32.h>

#include <cstdio>
#include <set>

#include "common.h"

struct WatchSite {
    uint64_t rip, callers[4];
    uint64_t count, first_frame, last_frame, value;
};
struct WatchChange {
    uint64_t frame, rip, value;
};

static const Hook* volatile g_watch_hook;  // the one hook whose 'watch' line is used (DR0 only)
static volatile uint64_t g_watch_addr;      // 0 until the hook's first call evaluated it
static uint32_t g_watch_len;
static HANDLE g_watch_event;
static CRITICAL_SECTION g_watch_cs;
static WatchSite g_sites[64];
static int g_nsites;
static WatchChange g_changes[4096];
static int g_nchanges, g_nlogged;
static uint64_t g_last_value;
static uint64_t g_image_size;

static uint64_t read_value() {
    uint64_t v = 0;
    memcpy(&v, (void*)g_watch_addr, g_watch_len);
    return v;
}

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

// Wine does not always report Dr6, so every single-step while the watch is armed counts as a write.
static LONG CALLBACK watch_veh(EXCEPTION_POINTERS* ep) {
    if (ep->ExceptionRecord->ExceptionCode != EXCEPTION_SINGLE_STEP || !g_watch_addr) return EXCEPTION_CONTINUE_SEARCH;
    uint64_t rip = (uint64_t)ep->ExceptionRecord->ExceptionAddress, frame = (uint64_t)g_frame, v = read_value();
    EnterCriticalSection(&g_watch_cs);
    int i = 0;
    while (i < g_nsites && g_sites[i].rip != rip) i++;
    if (i == g_nsites && i < 64) {
        g_sites[i] = {rip, {}, 0, frame, 0, 0};
        unwind_callers(ep->ContextRecord, g_sites[i].callers);
        g_nsites++;
    }
    if (i < 64) {
        g_sites[i].count++;
        g_sites[i].last_frame = frame;
        g_sites[i].value = v;
    }
    if (v != g_last_value && g_nchanges < 4096) g_changes[g_nchanges++] = {frame, rip, v};
    g_last_value = v;
    LeaveCriticalSection(&g_watch_cs);
    ep->ContextRecord->Dr6 = 0;
    return EXCEPTION_CONTINUE_EXECUTION;
}

static void arm(DWORD tid, uint64_t dr7) {
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT, FALSE, tid);
    if (!t) return;
    SuspendThread(t);
    CONTEXT c{};
    c.ContextFlags = CONTEXT_DEBUG_REGISTERS;
    if (GetThreadContext(t, &c)) {
        c.Dr0 = g_watch_addr;
        c.Dr7 = dr7;
        c.Dr6 = 0;
        SetThreadContext(t, &c);
    }
    ResumeThread(t);
    CloseHandle(t);
}

static DWORD WINAPI watch_thread(LPVOID) {
    WaitForSingleObject(g_watch_event, INFINITE);
    uint64_t lenbits = g_watch_len == 1 ? 0 : g_watch_len == 2 ? 1 : g_watch_len == 8 ? 2 : 3;
    uint64_t dr7 = 1 | 1ull << 16 | lenbits << 18;
    g_last_value = read_value();
    log("watch %s: armed at %llx (len %u, value %llx, frame %lld)", g_watch_hook->name.c_str(),
        (unsigned long long)g_watch_addr, g_watch_len, (unsigned long long)g_last_value, (long long)g_frame);
    std::set<DWORD> armed;
    for (bool first = true;; first = false) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        THREADENTRY32 te{sizeof te};
        for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
            if (te.th32OwnerProcessID != GetCurrentProcessId() || te.th32ThreadID == GetCurrentThreadId()) continue;
            if (armed.insert(te.th32ThreadID).second) arm(te.th32ThreadID, dr7);
        }
        CloseHandle(snap);
        if (first) log("watch %s: %zu threads armed", g_watch_hook->name.c_str(), armed.size());
        Sleep(1000);
    }
}

void watch_set(const Hook* h, uint32_t len) {
    if (len != 1 && len != 2 && len != 4 && len != 8) fatal("watch in %s: len must be 1, 2, 4 or 8", h->name.c_str());
    if (g_watch_hook) fatal("watch in %s: %s already has the watch (DR0 only)", h->name.c_str(), g_watch_hook->name.c_str());
    auto* nt = (IMAGE_NT_HEADERS*)(g_image_base + ((IMAGE_DOS_HEADER*)g_image_base)->e_lfanew);
    g_image_size = nt->OptionalHeader.SizeOfImage;
    g_watch_len = len;
    InitializeCriticalSection(&g_watch_cs);
    g_watch_event = CreateEventA(nullptr, TRUE, FALSE, nullptr);
    AddVectoredExceptionHandler(1, watch_veh);
    CreateThread(nullptr, 0, watch_thread, nullptr, 0, nullptr);
    g_watch_hook = h;
}

void watch_on_call(const Hook* h, const Ctx& c) {
    if (h != g_watch_hook || g_watch_addr) return;
    uint64_t a;
    if (!eval_expr(*h->watch_expr, c, c, &a) || !readable(a, g_watch_len)) return;
    if (a % g_watch_len) fatal("watch in %s: address %llx not aligned to %u", h->name.c_str(), a, g_watch_len);
    if (InterlockedCompareExchange64((volatile LONG64*)&g_watch_addr, (LONG64)a, 0) == 0) SetEvent(g_watch_event);
}

static std::string fmt_addr(uint64_t a) {
    char buf[32];
    bool img = a >= g_image_base && a < g_image_base + g_image_size;
    snprintf(buf, sizeof buf, "%s%llx", img ? "" : "@", (unsigned long long)(img ? a - g_image_base : a));
    return buf;
}

// ok none | ok addr=<abs> sites=<rva>:<count>:<first frame>-<last frame>:<value>:<caller<caller<caller<caller,...
// (rva and callers are image offsets, or @<absolute address> outside the image)
// changes=<n>; value changes (frame, rva, new value) not yet logged are written to hook.log.
std::string watch_report() {
    if (!g_watch_hook || !g_watch_addr) return "ok none";
    EnterCriticalSection(&g_watch_cs);
    char buf[160];
    snprintf(buf, sizeof buf, "ok addr=%llx sites=", (unsigned long long)g_watch_addr);
    std::string r = buf;
    for (int i = 0; i < g_nsites; i++) {
        const WatchSite& s = g_sites[i];
        snprintf(buf, sizeof buf, "%s%s:%llu:%llu-%llu:%llx:", i ? "," : "", fmt_addr(s.rip).c_str(),
                 (unsigned long long)s.count, (unsigned long long)s.first_frame, (unsigned long long)s.last_frame,
                 (unsigned long long)s.value);
        r += buf;
        for (int k = 0; k < 4; k++) r += (k ? "<" : "") + fmt_addr(s.callers[k]);
    }
    r += " changes=" + std::to_string(g_nchanges);
    for (; g_nlogged < g_nchanges; g_nlogged++)
        log("watch change: frame %llu rva %s value %llx", (unsigned long long)g_changes[g_nlogged].frame,
            fmt_addr(g_changes[g_nlogged].rip).c_str(), (unsigned long long)g_changes[g_nlogged].value);
    LeaveCriticalSection(&g_watch_cs);
    return r;
}
