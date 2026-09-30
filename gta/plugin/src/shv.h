#pragma once
// ScriptHookV runtime API resolved by MSVC-decorated export name (mingw cannot link MSVC C++ imports).
#include <windows.h>
#include <cstdint>

namespace shv {
extern void (*scriptWait)(DWORD ms);
extern void (*scriptRegister)(HMODULE module, void (*fn)());
extern void (*scriptUnregister)(HMODULE module);
extern void (*nativeInit)(uint64_t hash);
extern void (*nativePush64)(uint64_t value);
extern uint64_t* (*nativeCall)();
extern int (*worldGetAllVehicles)(int* arr, int size);
extern int (*worldGetAllPeds)(int* arr, int size);
extern int (*worldGetAllObjects)(int* arr, int size);
extern BYTE* (*getScriptHandleBaseAddress)(int handle);
extern int (*getGameVersion)();

void load();
}  // namespace shv

inline void WAIT(DWORD ms) { shv::scriptWait(ms); }
