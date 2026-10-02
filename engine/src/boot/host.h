// The host functions of GTA's translated boot steps (boot.cpp): what lift_boot.sh's --call and --icall statements in
// boot.inc (lifted.cpp) call instead of GTA's imports and of the functions the engine replaces. Arguments are GTA's
// registers and stack (rsp: the address of the call's return slot).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "tse/gta_timer.h"

namespace tse::boot::host {

// gtaDir is GTA's working directory, cacheDir's files/ the user folders; QueryPerformanceCounter is timer.counter()
void init(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency);
void finish();
uint64_t rdtsc();
void cpuid(uint64_t* g);
// the threads GTA created, in order (CreateThread runs none)
struct Thread {
    uint64_t start, parameter;
};
const std::vector<Thread>& threads();
// GTA's main thread entering its game loop, which the engine runs: thrown with the thread's rsp at the call of the
// app's frame (lift_boot.sh)
struct GameLoop {
    uint64_t rsp;
};
[[noreturn]] void hostGameLoop(uint64_t rsp);

uint64_t hostCounter();
uint64_t hostFrequency();
uint32_t hostTimeGetTime();
uint32_t hostPoolSize(uint64_t config, uint32_t hash, int32_t fallback);
uint64_t hostAlloc(uint64_t size, uint64_t align);
void hostFree(uint64_t p);
uint64_t hostHandle();
uint64_t hostVirtualAlloc(uint64_t address, uint64_t size);
uint64_t hostVirtualFree(uint64_t address, uint64_t size, uint64_t type);
uint64_t hostGenRandom(uint64_t buffer, uint64_t count);
uint64_t hostGethostname(uint64_t name, uint64_t length);
uint64_t hostTime64(uint64_t out);
uint64_t hostCreateThread(uint64_t start, uint64_t parameter, uint64_t rsp);
void hostSystemInfo(uint64_t p);
uint64_t hostGlobalMemoryStatusEx(uint64_t p);
uint64_t hostGetVersionEx(uint64_t p);
uint32_t hostGetLastError();
[[noreturn]] void hostMessageBox(uint64_t text, uint64_t caption);
[[noreturn]] void hostWassert(uint64_t message, uint64_t file, uint64_t line);
uint64_t hostLoadLibraryA(uint64_t name);
uint64_t hostGetModuleFileName(uint64_t module, uint64_t buffer, uint64_t size);
uint64_t hostSetCurrentDirectory(uint64_t path);
uint64_t hostArgc();
uint64_t hostArgv();
uint64_t hostWargv();
uint64_t hostConfigureWideArgv(uint64_t mode);
uint64_t hostGetFileVersionInfoSize(uint64_t name, uint64_t handle);
uint64_t hostGetFileVersionInfo(uint64_t name, uint64_t length, uint64_t data);
uint64_t hostVerQueryValue(uint64_t block, uint64_t subBlock, uint64_t buffer, uint64_t length);
uint64_t hostWsaStartup(uint64_t version, uint64_t data);
uint64_t hostWsaCleanup();
uint64_t hostRegOpenKeyExA(uint64_t root, uint64_t name, uint64_t rsp);
uint64_t hostRegOpenKeyExW(uint64_t root, uint64_t name, uint64_t rsp);
uint64_t hostRegQueryValueExA(uint64_t key, uint64_t name, uint64_t type, uint64_t rsp);
uint64_t hostRegCloseKey(uint64_t key);
uint64_t hostOpenProcessToken(uint64_t token);
uint64_t hostCreateWellKnownSid(uint64_t type, uint64_t domain, uint64_t sid, uint64_t size);
uint64_t hostCheckTokenMembership(uint64_t member);
uint64_t hostGetProcessGroupAffinity();
uint64_t hostGetProcessAffinityMask(uint64_t processMask, uint64_t systemMask);
uint64_t hostGetModuleHandleA(uint64_t name);
uint64_t hostLoadLibraryW(uint64_t name);
uint64_t hostGetProcAddress(uint64_t module, uint64_t name);
uint64_t hostUuidCreate(uint64_t target, uint64_t uuid);
uint64_t hostSetUnhandledExceptionFilter(uint64_t filter);
uint64_t hostSetInvalidParameterHandler(uint64_t handler);
uint64_t hostSetPurecallHandler(uint64_t handler);
uint64_t hostGetLogicalProcessorInformation(uint64_t target, uint64_t buffer, uint64_t length);
uint64_t hostFreeLibrary(uint64_t module);
uint64_t hostCreateDxgiFactory2(uint64_t target, uint64_t flags, uint64_t riid, uint64_t factory);
uint64_t hostEnumAdapterByGpuPreference(uint64_t factory, uint64_t index, uint64_t preference, uint64_t riid,
                                        uint64_t rsp);
uint64_t hostGetDesc3(uint64_t adapter, uint64_t desc);
uint64_t hostD3d12CreateDevice(uint64_t target, uint64_t adapter, uint64_t level, uint64_t riid, uint64_t device);
uint64_t hostGetNodeCount(uint64_t device);
uint64_t hostCheckFeatureSupport(uint64_t device, uint64_t feature, uint64_t data, uint64_t size);
uint64_t hostComRelease(uint64_t object);
uint64_t hostShGetKnownFolderPath(uint64_t id, uint64_t flags, uint64_t path);
uint64_t hostGetenv(uint64_t name);

uint32_t hostShGetFolderPath(uint64_t csidl, uint64_t rsp);
uint32_t hostGetFullPathName(uint64_t name, uint32_t size, uint64_t buffer, uint64_t filePart);
uint64_t hostCreateFile(uint64_t name, uint64_t access, uint64_t rsp);
uint64_t hostCloseHandle(uint64_t h);
uint64_t hostReadFile(uint64_t h, uint64_t buffer, uint64_t count, uint64_t read, uint64_t rsp);
uint64_t hostSetFilePointerEx(uint64_t h, uint64_t distance, uint64_t position, uint64_t method);
uint64_t hostGetFileSizeEx(uint64_t h, uint64_t size);
uint64_t hostGetFileAttributes(uint64_t name);
uint64_t hostGetFileAttributesEx(uint64_t name, uint64_t level, uint64_t data);
uint64_t hostGetFinalPathNameByHandle(uint64_t h, uint64_t buffer, uint64_t size, uint64_t flags);
uint64_t hostDeviceIoControl(uint64_t h, uint64_t code);
uint64_t hostGetVolumeNameForVolumeMountPoint(uint64_t name);
uint64_t hostCreateDirectory(uint64_t name);

uint64_t hostStrcmp(uint64_t a, uint64_t b);
uint64_t hostStrncmp(uint64_t a, uint64_t b, uint64_t n);
uint64_t hostStrnicmp(uint64_t a, uint64_t b, uint64_t n);
uint64_t hostStricmp(uint64_t a, uint64_t b);
uint64_t hostStrchr(uint64_t s, uint64_t c);
uint64_t hostStrrchr(uint64_t s, uint64_t c);
uint64_t hostStrstr(uint64_t s, uint64_t t);
uint64_t hostWcscmp(uint64_t a, uint64_t b);
uint64_t hostWcsrchr(uint64_t s, uint64_t c);
uint64_t hostWcschr(uint64_t s, uint64_t c);
uint64_t hostWcsnicmp(uint64_t a, uint64_t b, uint64_t n);
uint64_t hostTowupper(uint64_t c);
uint64_t hostStrcspn(uint64_t s, uint64_t reject);
uint64_t hostMemchr(uint64_t p, uint64_t c, uint64_t n);
uint64_t hostMemcmp(uint64_t a, uint64_t b, uint64_t n);
uint64_t hostStrtok(uint64_t s, uint64_t delimiters);
uint64_t hostWcstokS(uint64_t s, uint64_t delimiters, uint64_t context);
uint64_t hostWcstombs(uint64_t dst, uint64_t src, uint64_t count);
uint64_t hostWfopen(uint64_t name, uint64_t mode);
uint64_t hostFgetws(uint64_t buffer, uint64_t count, uint64_t stream);
uint64_t hostFclose(uint64_t stream);
uint64_t hostIsspace(uint64_t c);
uint64_t hostAtoi(uint64_t s);
uint64_t hostSetErrno(uint64_t value);
uint64_t hostGetErrno(uint64_t value);
uint64_t hostStrtoul(uint64_t s, uint64_t end, uint64_t base);
uint64_t hostStrtoui64(uint64_t s, uint64_t end, uint64_t base);
double hostStrtod(uint64_t s, uint64_t end);
uint64_t hostStrtol(uint64_t s, uint64_t end, uint64_t base);
uint64_t hostWcslen(uint64_t s);
uint64_t hostStrcpyS(uint64_t dst, uint64_t size, uint64_t src);
uint64_t hostStrncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count);
uint64_t hostWcsncpyS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count);
uint64_t hostWcscpyS(uint64_t dst, uint64_t size, uint64_t src);
uint64_t hostWcsncatS(uint64_t dst, uint64_t size, uint64_t src, uint64_t count);
uint64_t hostItowS(uint64_t value, uint64_t buf, uint64_t size, uint64_t radix);
uint64_t hostMultiByteToWideChar(uint64_t, uint64_t, uint64_t s, uint64_t bytes, uint64_t rsp);
uint64_t hostWideCharToMultiByte(uint64_t s, uint64_t chars, uint64_t rsp);
uint64_t hostVsprintf(uint64_t, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp);
uint64_t hostVswprintf(uint64_t options, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp);
uint64_t hostVsscanf(uint64_t options, uint64_t buffer, uint64_t count, uint64_t format, uint64_t rsp);
uint64_t hostStrcat(uint64_t d, uint64_t s);
uint64_t hostStrspn(uint64_t s, uint64_t accept);
uint64_t hostStrncat(uint64_t d, uint64_t s, uint64_t n);

}  // namespace tse::boot::host
