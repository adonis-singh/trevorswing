// TrevorSwing.asi: ScriptHookV script that hosts the hot-reloadable core (TrevorSwingCore.dll).
// Each load copies the core from $TREVORSWING_CORE to a fresh temp file so the build output is never locked.
// The core's tick returns 1 when it received the "reload" command.
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <string>

#include "shv.h"

namespace {

using InitFn = void (*)();
using TickFn = int (*)();
using ShutdownFn = void (*)();

HMODULE g_core = nullptr;
TickFn g_tick = nullptr;
ShutdownFn g_shutdown = nullptr;
int g_generation = 0;

std::string winPath(const char* unixPath) {
    std::string p = std::string("Z:") + unixPath;
    for (char& c : p)
        if (c == '/') c = '\\';
    return p;
}

void fail(const std::string& msg) {
    FILE* e = fopen("TrevorSwing.error.txt", "wb");
    fprintf(e, "%s\n", msg.c_str());
    fclose(e);
    std::abort();
}

void loadCore() {
    const char* src = getenv("TREVORSWING_CORE");
    if (!src) fail("TREVORSWING_CORE not set");
    char tmp[MAX_PATH];
    GetTempPathA(MAX_PATH, tmp);
    std::string dst = std::string(tmp) + "TrevorSwingCore." + std::to_string(GetCurrentProcessId()) + "." +
                      std::to_string(++g_generation) + ".dll";
    if (!CopyFileA(winPath(src).c_str(), dst.c_str(), FALSE)) fail("cannot copy core from " + winPath(src));
    g_core = LoadLibraryA(dst.c_str());
    if (!g_core) fail("cannot load " + dst);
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
        shv::load();
        shv::scriptRegister(module, scriptMain);
    } else if (reason == DLL_PROCESS_DETACH && !reserved) {
        // (not at the game's exit, reserved != nullptr: ScriptHookV's threads are gone by then, see the core's DllMain)
        shv::scriptUnregister(module);
    }
    return TRUE;
}
