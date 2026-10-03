// TrevorSwingRE.asi: GTA V Enhanced oracle recorder, loaded by the Enhanced ASI loader (xinput1_4.dll proxy).
// Config: TrevorSwingRE.ini next to the .asi, 'key=value' lines: repo (Windows path of the repo) and dir (Windows
// path of the game instance's directory for hook.log and ctl\, which exists).
// At load it only hooks XInputGetState (pass-through until 'pad on') and starts the control server; code hooks
// are installed later with 'load <spec>' because GTA5_Enhanced.exe's code is still encrypted at load time.
#include <cstdarg>
#include <cstdio>
#include <fstream>
#include <map>

#include "MinHook.h"
#include "common.h"

uintptr_t g_image_base;
uint64_t g_image_size;
std::string g_repo;
std::string g_dir;
static FILE* g_log;
static CRITICAL_SECTION g_log_cs;
static HANDLE g_fault_log = INVALID_HANDLE_VALUE;
static volatile LONG g_fault_count;

// Preserve critical faults while recording; GTA may exit without routing them through the script plugin.
// First-chance diagnostics do not replace the game's exception handling (some native faults are handled).
static LONG CALLBACK record_fault(EXCEPTION_POINTERS* ep) {
    const DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (!rec_active() || (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_STACK_OVERFLOW &&
                         code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_PRIV_INSTRUCTION &&
                         code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != 0xc0000409))
        return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedIncrement(&g_fault_count) > 32) return EXCEPTION_CONTINUE_SEARCH;
    const CONTEXT& c = *ep->ContextRecord;
    char buf[768];
    const int n = snprintf(buf, sizeof buf,
        "tid=%lu code=%08lx rip=%llx image_rva=%llx addr=%llx rsp=%llx rax=%llx rcx=%llx "
        "rdx=%llx rbx=%llx rbp=%llx rsi=%llx rdi=%llx r8=%llx r9=%llx r10=%llx r11=%llx "
        "r12=%llx r13=%llx r14=%llx r15=%llx\n",
        GetCurrentThreadId(), code, c.Rip, c.Rip - g_image_base,
        ep->ExceptionRecord->NumberParameters > 1 ? ep->ExceptionRecord->ExceptionInformation[1] : 0ull,
        c.Rsp, c.Rax, c.Rcx, c.Rdx, c.Rbx, c.Rbp, c.Rsi, c.Rdi, c.R8, c.R9, c.R10, c.R11,
        c.R12, c.R13, c.R14, c.R15);
    DWORD written;
    WriteFile(g_fault_log, buf, static_cast<DWORD>(n), &written, nullptr);
    FlushFileBuffers(g_fault_log);
    return EXCEPTION_CONTINUE_SEARCH;
}

void log(const char* fmt, ...) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    EnterCriticalSection(&g_log_cs);
    fprintf(g_log, "%02d:%02d:%02d.%03d [%lu] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds,
            GetCurrentThreadId());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(g_log, fmt, ap);
    va_end(ap);
    fputc('\n', g_log);
    fflush(g_log);
    LeaveCriticalSection(&g_log_cs);
}

void fatal(const char* fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    log("FATAL: %s", buf);
    TerminateProcess(GetCurrentProcess(), 3);
    for (;;) {}
}

static std::map<std::string, std::string> read_ini(HMODULE self) {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(self, path, MAX_PATH);
    std::string ini(path, n);
    ini.replace(ini.rfind('.'), std::string::npos, ".ini");
    std::ifstream f(ini);
    if (!f) TerminateProcess(GetCurrentProcess(), 4);
    std::map<std::string, std::string> kv;
    for (std::string line; std::getline(f, line);) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto k = line.find('=');
        if (k != std::string::npos) kv[line.substr(0, k)] = line.substr(k + 1);
    }
    return kv;
}

static void init(HMODULE self) {
    auto ini = read_ini(self);
    g_repo = ini.at("repo");
    g_dir = ini.at("dir");
    InitializeCriticalSection(&g_log_cs);
    g_log = fopen((g_dir + "\\hook.log").c_str(), "w");
    if (!g_log) TerminateProcess(GetCurrentProcess(), 4);
    g_image_base = (uintptr_t)GetModuleHandleA(nullptr);
    auto* nt = (IMAGE_NT_HEADERS64*)(g_image_base + ((IMAGE_DOS_HEADER*)g_image_base)->e_lfanew);
    g_image_size = nt->OptionalHeader.SizeOfImage;
    g_fault_log = CreateFileA((g_dir + "\\fault.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (g_fault_log == INVALID_HANDLE_VALUE) fatal("cannot create fault.log");
    AddVectoredExceptionHandler(1, record_fault);
    log("TrevorSwingRE loaded into pid %lu, image base %p size %llx, preferred base %llx", GetCurrentProcessId(),
        (void*)g_image_base, (unsigned long long)g_image_size, (unsigned long long)nt->OptionalHeader.ImageBase);
    if (MH_Initialize() != MH_OK) fatal("MH_Initialize failed");
    hooks_init();
    pad_install();
    ctl_start();
}

static bool host_is_game() {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const char* exe = "\\GTA5_Enhanced.exe";
    size_t k = strlen(exe);
    return n >= k && _stricmp(path + n - k, exe) == 0;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    if (host_is_game()) init(self);
    return TRUE;
}
