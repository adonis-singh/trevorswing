// Hang dump: a watchdog thread that, when the script fiber has not ticked for kHangMs, writes every thread's stack of
// the process (module+rva and the nearest export below it; gta/harness/fault_sym.py names the core's frames) to
// <control dir>\hang.txt, up to kDumps times kRepeatMs apart while the hang lasts. A hang of GTA's main thread freezes the
// game with no message, and GTA's own watchdog ends it after 60 s (wm-world4-20261006-030609, docs/re-gta/boot.md).
#include "hangwatch.h"

#include <winternl.h>

#include <atomic>
#include <cstdio>
#include <cstring>

namespace hangwatch {
namespace {

constexpr ULONGLONG kHangMs = 3000, kRepeatMs = 10000;
constexpr int kDumps = 3;
constexpr int kMaxThreads = 512, kMaxFrames = 48;

std::atomic<ULONGLONG> g_beat{0};
std::atomic<bool> g_stop{false};
HANDLE g_thread = nullptr, g_file = INVALID_HANDLE_VALUE;
DWORD g_scriptTid = 0;
// ntdll's, resolved at start (GetModuleHandle takes the loader lock, which a hung thread may hold).
using QueryThreadFn = NTSTATUS(NTAPI*)(HANDLE, int, PVOID, ULONG, PULONG);
using QuerySystemFn = NTSTATUS(NTAPI*)(int, PVOID, ULONG, PULONG);
QueryThreadFn g_queryThread = nullptr;
QuerySystemFn g_querySystem = nullptr;

// x64 LDR_DATA_TABLE_ENTRY up to BaseDllName (winternl.h hides SizeOfImage).
struct LdrEntry {
    LIST_ENTRY inLoadOrder, inMemoryOrder, inInitOrder;
    void* base;
    void* entry;
    ULONG size;
    UNICODE_STRING fullName, baseName;
};

void put(const char* s) {
    DWORD w;
    WriteFile(g_file, s, static_cast<DWORD>(strlen(s)), &w, nullptr);
}

// The loader's module list read without the loader lock (a hung thread may hold it).
const LdrEntry* moduleOf(DWORD64 a) {
    auto* peb = reinterpret_cast<PEB*>(NtCurrentTeb()->ProcessEnvironmentBlock);
    LIST_ENTRY* head = reinterpret_cast<LIST_ENTRY*>(reinterpret_cast<char*>(peb->Ldr) + 0x10);  // InLoadOrderModuleList
    for (LIST_ENTRY* e = head->Flink; e != head; e = e->Flink) {
        auto* m = reinterpret_cast<const LdrEntry*>(e);
        const DWORD64 b = reinterpret_cast<DWORD64>(m->base);
        if (a >= b && a < b + m->size) return m;
    }
    return nullptr;
}

}  // namespace

void name(DWORD64 a, char* out, size_t n) {
    const LdrEntry* m = moduleOf(a);
    if (!m) {
        snprintf(out, n, "0x%llx", static_cast<unsigned long long>(a));
        return;
    }
    char mod[64];
    int k = 0;
    for (USHORT i = 0; i < m->baseName.Length / 2 && k < 63; ++i) mod[k++] = static_cast<char>(m->baseName.Buffer[i]);
    mod[k] = 0;
    auto* base = static_cast<const char*>(m->base);
    const DWORD64 rva = a - reinterpret_cast<DWORD64>(base);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    const char* best = nullptr;
    DWORD bestRva = 0;
    if (dd.VirtualAddress && dd.Size) {
        auto* ed = reinterpret_cast<const IMAGE_EXPORT_DIRECTORY*>(base + dd.VirtualAddress);
        auto* funcs = reinterpret_cast<const DWORD*>(base + ed->AddressOfFunctions);
        auto* names = reinterpret_cast<const DWORD*>(base + ed->AddressOfNames);
        auto* ords = reinterpret_cast<const WORD*>(base + ed->AddressOfNameOrdinals);
        for (DWORD i = 0; i < ed->NumberOfNames; ++i) {
            const DWORD f = funcs[ords[i]];
            if (f <= rva && f >= bestRva) bestRva = f, best = base + names[i];
        }
    }
    if (best)
        snprintf(out, n, "%s+0x%llx %s+0x%llx", mod, static_cast<unsigned long long>(rva), best,
                 static_cast<unsigned long long>(rva - bestRva));
    else
        snprintf(out, n, "%s+0x%llx", mod, static_cast<unsigned long long>(rva));
}

namespace {

// The unwind entry of pc in its module's .pdata, found without ntdll (RtlLookupFunctionEntry may take a lock that the
// suspended thread holds, and that thread then stays suspended).
PRUNTIME_FUNCTION lookup(DWORD64 pc, DWORD64* imageBase) {
    const LdrEntry* m = moduleOf(pc);
    if (!m) return nullptr;
    auto* base = static_cast<const char*>(m->base);
    auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dd = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    auto* f = reinterpret_cast<RUNTIME_FUNCTION*>(const_cast<char*>(base) + dd.VirtualAddress);
    const DWORD rva = static_cast<DWORD>(pc - reinterpret_cast<DWORD64>(base));
    size_t lo = 0, hi = dd.VirtualAddress ? dd.Size / sizeof(RUNTIME_FUNCTION) : 0;
    while (lo < hi) {
        const size_t mid = (lo + hi) / 2;
        if (rva < f[mid].BeginAddress)
            hi = mid;
        else if (rva >= f[mid].EndAddress)
            lo = mid + 1;
        else {
            *imageBase = reinterpret_cast<DWORD64>(base);
            return &f[mid];
        }
    }
    return nullptr;
}

// The suspended thread's return addresses: RtlVirtualUnwind where the module has unwind data, else a leaf frame.
// The stack pointer stays inside the thread's stack (its TEB's, which SwitchToFiber keeps current).
int walk(HANDLE t, DWORD64* out) {
    CONTEXT ctx{};
    ctx.ContextFlags = CONTEXT_FULL;
    if (!GetThreadContext(t, &ctx)) return 0;
    struct {
        NTSTATUS exitStatus;
        PVOID teb;
        CLIENT_ID cid;
        KAFFINITY affinity;
        LONG priority, basePriority;
    } tbi{};  // THREAD_BASIC_INFORMATION
    if (g_queryThread(t, 0, &tbi, sizeof tbi, nullptr) != 0) return 0;
    auto* tib = static_cast<NT_TIB*>(tbi.teb);
    const DWORD64 lo = reinterpret_cast<DWORD64>(tib->StackLimit), hi = reinterpret_cast<DWORD64>(tib->StackBase);
    int n = 0;
    while (n < kMaxFrames && ctx.Rip) {
        out[n++] = ctx.Rip;
        if (ctx.Rsp < lo || ctx.Rsp + 8 > hi) break;
        DWORD64 imageBase;
        PRUNTIME_FUNCTION fe = lookup(ctx.Rip, &imageBase);
        if (fe) {
            PVOID handlerData;
            DWORD64 frame;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, ctx.Rip, fe, &ctx, &handlerData, &frame, nullptr);
        } else {
            ctx.Rip = *reinterpret_cast<DWORD64*>(ctx.Rsp);
            ctx.Rsp += 8;
        }
    }
    return n;
}

void dump(ULONGLONG stalledMs) {
    static DWORD tids[kMaxThreads];
    static DWORD64 frames[kMaxFrames];
    static char line[512], fn[160];
    static char procs[8 << 20];
    int count = 0;
    // SystemProcessInformation into a static buffer (no heap: a hung thread may hold its lock). x64 layout:
    // SYSTEM_PROCESS_INFORMATION is 0x100 bytes (UniqueProcessId at 0x50), then its SYSTEM_THREAD_INFORMATION
    // entries of 0x50 bytes (ClientId.UniqueThread at 0x30).
    if (g_querySystem(5, procs, sizeof procs, nullptr) != 0) {
        put("=== hang: NtQuerySystemInformation failed\n");
        return;
    }
    const DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    for (char* p = procs;; p += *reinterpret_cast<ULONG*>(p)) {
        if (*reinterpret_cast<ULONG_PTR*>(p + 0x50) == pid) {
            const ULONG nt = *reinterpret_cast<ULONG*>(p + 4);
            for (ULONG i = 0; i < nt && count < kMaxThreads; ++i) {
                const DWORD tid = static_cast<DWORD>(*reinterpret_cast<ULONG_PTR*>(p + 0x100 + i * 0x50 + 0x30));
                if (tid != self) tids[count++] = tid;
            }
        }
        if (!*reinterpret_cast<ULONG*>(p)) break;
    }
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(line, sizeof line, "=== hang %02d:%02d:%02d.%03d: no script tick for %llu ms; script thread %lu; %d threads\n",
             st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, stalledMs, g_scriptTid, count);
    put(line);
    for (int i = 0; i < count; ++i) {
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, tids[i]);
        if (!t) continue;
        int n = 0;
        if (SuspendThread(t) != static_cast<DWORD>(-1)) {
            n = walk(t, frames);
            ResumeThread(t);
        }
        CloseHandle(t);
        snprintf(line, sizeof line, "thread %lu%s\n", tids[i], tids[i] == g_scriptTid ? " (script)" : "");
        put(line);
        for (int k = 0; k < n; ++k) {
            name(frames[k], fn, sizeof fn);
            snprintf(line, sizeof line, "  %s\n", fn);
            put(line);
        }
    }
    FlushFileBuffers(g_file);
}

DWORD WINAPI watch(LPVOID) {
    ULONGLONG lastDump = 0;
    int dumps = 0;
    while (!g_stop.load()) {
        Sleep(250);
        const ULONGLONG now = GetTickCount64(), beat = g_beat.load();
        if (now - beat <= kHangMs) {
            dumps = 0;
        } else if (dumps < kDumps && (!dumps || now - lastDump > kRepeatMs)) {
            dump(now - beat);
            lastDump = now;
            ++dumps;
        }
    }
    return 0;
}

}  // namespace

void start(const std::string& path) {
    g_file = CreateFileA(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_file == INVALID_HANDLE_VALUE) throw std::runtime_error("cannot open " + path);
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    g_queryThread = reinterpret_cast<QueryThreadFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQueryInformationThread")));
    g_querySystem = reinterpret_cast<QuerySystemFn>(reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQuerySystemInformation")));
    g_scriptTid = GetCurrentThreadId();
    g_beat = GetTickCount64();
    g_stop = false;
    g_thread = CreateThread(nullptr, 0, watch, nullptr, 0, nullptr);
}

void beat() { g_beat.store(GetTickCount64()); }

void stop() {
    g_stop = true;
    WaitForSingleObject(g_thread, INFINITE);
    CloseHandle(g_thread);
    CloseHandle(g_file);
}

}  // namespace hangwatch
