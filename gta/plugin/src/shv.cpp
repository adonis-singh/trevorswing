#include "shv.h"

#include <cstdio>
#include <cstdlib>

namespace shv {
void (*scriptWait)(DWORD);
void (*scriptRegister)(HMODULE, void (*)());
void (*scriptUnregister)(HMODULE);
void (*nativeInit)(uint64_t);
void (*nativePush64)(uint64_t);
uint64_t* (*nativeCall)();
int (*worldGetAllVehicles)(int*, int);
int (*worldGetAllPeds)(int*, int);
int (*worldGetAllObjects)(int*, int);
BYTE* (*getScriptHandleBaseAddress)(int);
int (*getGameVersion)();

template <typename F>
static void resolve(HMODULE dll, F*& fn, const char* name) {
    fn = reinterpret_cast<F*>(GetProcAddress(dll, name));
    if (!fn) {
        MessageBoxA(nullptr, name, "TrevorSwing: missing ScriptHookV export", MB_OK);
        std::abort();
    }
}

void load() {
    HMODULE dll = LoadLibraryA("ScriptHookV.dll");
    if (!dll) {
        MessageBoxA(nullptr, "ScriptHookV.dll", "TrevorSwing: cannot load", MB_OK);
        std::abort();
    }
    resolve(dll, scriptWait, "?scriptWait@@YAXK@Z");
    resolve(dll, scriptRegister, "?scriptRegister@@YAXPEAUHINSTANCE__@@P6AXXZ@Z");
    resolve(dll, scriptUnregister, "?scriptUnregister@@YAXPEAUHINSTANCE__@@@Z");
    resolve(dll, nativeInit, "?nativeInit@@YAX_K@Z");
    resolve(dll, nativePush64, "?nativePush64@@YAX_K@Z");
    resolve(dll, nativeCall, "?nativeCall@@YAPEA_KXZ");
    resolve(dll, worldGetAllVehicles, "?worldGetAllVehicles@@YAHPEAHH@Z");
    resolve(dll, worldGetAllPeds, "?worldGetAllPeds@@YAHPEAHH@Z");
    resolve(dll, worldGetAllObjects, "?worldGetAllObjects@@YAHPEAHH@Z");
    resolve(dll, getScriptHandleBaseAddress, "?getScriptHandleBaseAddress@@YAPEAEH@Z");
    resolve(dll, getGameVersion, "?getGameVersion@@YA?AW4eGameVersion@@XZ");
}
}  // namespace shv
