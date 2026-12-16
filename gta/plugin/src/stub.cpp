// TrevorSwing.asi: ScriptHookV script that hosts TrevorSwingCore.dll.
// Normal install: loads <asi_dir>\TrevorSwing\TrevorSwingCore.dll directly, with no env vars.
// Dev/harness mode ($TREVORSWING_CORE set): copies the core to a fresh temp file so the build output is never locked
// and reloads it when core_tick() returns 1.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "shv.h"

namespace {

using InitFn = void (*)();
using TickFn = int (*)();
using ShutdownFn = void (*)();

HMODULE g_self = nullptr;
HMODULE g_core = nullptr;
TickFn g_tick = nullptr;
ShutdownFn g_shutdown = nullptr;
int g_generation = 0;

std::string toWinPath(const char* raw) {
    std::string p(raw);
    if (!p.empty() && p[0] == '/') p = "Z:" + p;
    for (char& c : p)
        if (c == '/') c = '\\';
    return p;
}

std::string selfDir() {
    char buf[MAX_PATH];
    DWORD n = GetModuleFileNameA(g_self, buf, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return ".";
    std::string p(buf, n);
    size_t sep = p.find_last_of("\\/");
    return sep == std::string::npos ? "." : p.substr(0, sep);
}

void fail(const std::string& msg) {
    FILE* e = fopen("TrevorSwing.error.txt", "wb");
    if (e) {
        fprintf(e, "%s\n", msg.c_str());
        fclose(e);
    }
    std::abort();
}

void loadCore() {
    std::string loadPath;
    if (const char* src = getenv("TREVORSWING_CORE"); src && src[0]) {
        const std::string srcWin = toWinPath(src);
        char tmp[MAX_PATH];
        GetTempPathA(MAX_PATH, tmp);
        loadPath = std::string(tmp) + "TrevorSwingCore." + std::to_string(GetCurrentProcessId()) + "." +
                   std::to_string(++g_generation) + ".dll";
        if (!CopyFileA(srcWin.c_str(), loadPath.c_str(), FALSE)) fail("cannot copy core from " + srcWin);
    } else {
        loadPath = selfDir() + "\\TrevorSwing\\TrevorSwingCore.dll";
    }
    g_core = LoadLibraryA(loadPath.c_str());
    if (!g_core) fail("cannot load " + loadPath);
    auto init = reinterpret_cast<InitFn>(GetProcAddress(g_core, "core_init"));
    g_tick = reinterpret_cast<TickFn>(GetProcAddress(g_core, "core_tick"));
    g_shutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(g_core, "core_shutdown"));
    if (!init || !g_tick || !g_shutdown) fail("core exports missing");
    init();
}

void unloadCore() {
    g_shutdown();
    FreeLibrary(g_core);
    g_core = nullptr;
}

void scriptMain() {
    loadCore();
    for (;;) {
        if (g_tick()) {
            unloadCore();
            loadCore();
        }
        WAIT(0);
    }
}

}  // namespace

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = module;
        shv::load();
        shv::scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH && !reserved) {
        // (not at the game's exit, reserved != nullptr: ScriptHookV's threads are gone by then, see the core's DllMain)
        shv::scriptUnregister(module);
    }
    return TRUE;
}
