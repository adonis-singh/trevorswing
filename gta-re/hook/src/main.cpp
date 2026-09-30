// TrevorSwingRE.asi: GTA V Enhanced oracle recorder, loaded by the Enhanced ASI loader (xinput1_4.dll proxy).
// Config: TrevorSwingRE.ini next to the .asi, 'key=value' lines: repo (Windows path of the repo), port.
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
    std::string dir = g_repo + "\\data\\gta-re";
    CreateDirectoryA((g_repo + "\\data").c_str(), nullptr);
    CreateDirectoryA(dir.c_str(), nullptr);
    InitializeCriticalSection(&g_log_cs);
    g_log = fopen((dir + "\\hook.log").c_str(), "w");
    if (!g_log) TerminateProcess(GetCurrentProcess(), 4);
    g_image_base = (uintptr_t)GetModuleHandleA(nullptr);
    auto* nt = (IMAGE_NT_HEADERS64*)(g_image_base + ((IMAGE_DOS_HEADER*)g_image_base)->e_lfanew);
    g_image_size = nt->OptionalHeader.SizeOfImage;
    log("TrevorSwingRE loaded into pid %lu, image base %p size %llx, preferred base %llx", GetCurrentProcessId(),
        (void*)g_image_base, (unsigned long long)g_image_size, (unsigned long long)nt->OptionalHeader.ImageBase);
    if (MH_Initialize() != MH_OK) fatal("MH_Initialize failed");
    pad_install();
    ctl_start(atoi(ini.at("port").c_str()));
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
