#include <cstdarg>
#include <cstdio>

#include "MinHook.h"
#include "common.h"

uintptr_t g_image_base;
std::string g_repo;
static FILE* g_log;
static CRITICAL_SECTION g_log_cs;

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

std::string env(const char* name) {
    char buf[1024];
    DWORD n = GetEnvironmentVariableA(name, buf, sizeof buf);
    if (n == 0 || n >= sizeof buf) fatal("environment variable %s not set", name);
    return std::string(buf, n);
}

extern "C" DWORD WINAPI ts_VerInstallFileA(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT) {
    fatal("VerInstallFileA called");
}
extern "C" DWORD WINAPI ts_VerInstallFileW(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT) {
    fatal("VerInstallFileW called");
}

static void init() {
    g_repo = env("TS_REPO");
    std::string dir = g_repo + "\\data\\hook";
    CreateDirectoryA((g_repo + "\\data").c_str(), nullptr);
    CreateDirectoryA(dir.c_str(), nullptr);
    InitializeCriticalSection(&g_log_cs);
    g_log = fopen((dir + "\\hook.log").c_str(), "w");
    if (!g_log) TerminateProcess(GetCurrentProcess(), 4);
    g_image_base = (uintptr_t)GetModuleHandleA(nullptr);
    log("trevorswing hook loaded into pid %lu, image base %p", GetCurrentProcessId(), (void*)g_image_base);
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    auto* nt = (IMAGE_NT_HEADERS64*)(g_image_base + ((IMAGE_DOS_HEADER*)g_image_base)->e_lfanew);
    log("exe %s, preferred base %llx", exe, (unsigned long long)nt->OptionalHeader.ImageBase);
    if (MH_Initialize() != MH_OK) fatal("MH_Initialize failed");
    pad_install();
    int n = load_spec(env("TS_SPEC"));
    log("boot spec: %d hooks installed", n);
    ctl_start(atoi(env("TS_CTL_PORT").c_str()));
}

static bool host_is_game() {
    char path[MAX_PATH];
    DWORD n = GetModuleFileNameA(nullptr, path, MAX_PATH);
    const char* exe = "\\Spider-Man2.exe";
    size_t k = strlen(exe);
    return n >= k && _stricmp(path + n - k, exe) == 0;
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    if (host_is_game()) init();
    return TRUE;
}
