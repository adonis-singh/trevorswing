// The host functions of GTA's translated boot steps (boot.cpp): what lift_boot.sh's --call and --icall statements in
// boot.inc (lifted.cpp) call instead of GTA's imports and of the functions the engine replaces. Arguments are GTA's
// registers and stack (rsp: the address of the call's return slot).
#pragma once

#include <cstdint>
#include <string>

#include "tse/gta_timer.h"

namespace tse::boot::host {

[[noreturn]] void hostUnportedImport(const char* name, uint64_t rsp);

// gtaDir is GTA's working directory, cacheDir's files/ the user folders; QueryPerformanceCounter is timer.counter()
void init(const std::string& cacheDir, const std::string& gtaDir, timer::TimerHost& timer, uint64_t frequency);
uint64_t rdtsc();
void cpuid(uint64_t* g);
// GTA's threads. Windows runs them in parallel; here one runs at a time, each on a host thread of its own, and the
// running one switches only where GTA waits: it runs until it waits on an object that is not signaled, sleeps or
// spins (pause), then the next ready thread in creation order runs. A thread runs at once when it is created or
// resumed, before its creator goes on. The host thread that calls boot() runs the process's first thread (the static
// initializers and WinMain), then GTA's main thread.
struct ThreadStart {
    uint64_t routine, parameter, rsp;
    uint8_t* tls;
};
// defined by lifted.cpp: runs a thread from its start on the calling host thread (its TLS block, Windows' MXCSR)
void runThread(const ThreadStart& t);
// Called once at creation, never when a serialized guest resumes its turn.
void resetThreadState();
// Runs GTA's translated monitor callback 147740; the platform never executes an exe callback address.
uint32_t runMonitorCallback(uint64_t rsp, uint64_t monitor, uint64_t dc, uint64_t rect, uint64_t data);
uint8_t* processThreadTls();
// the calling host thread goes on as GTA's main thread (the one WinMain created and resumed)
ThreadStart enterMainThread();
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
uint64_t hostLocalAlloc(uint64_t flags, uint64_t size);
uint64_t hostLocalFree(uint64_t block);
uint64_t hostHandle();
uint64_t hostVirtualAlloc(uint64_t address, uint64_t size);
uint64_t hostVirtualFree(uint64_t address, uint64_t size, uint64_t type);
uint64_t hostGenRandom(uint64_t buffer, uint64_t count);
uint64_t hostGethostname(uint64_t name, uint64_t length);
uint64_t hostTime64(uint64_t out);
uint64_t hostCreateThread(uint64_t stackSize, uint64_t routine, uint64_t parameter, uint64_t rsp);
uint64_t hostResumeThread(uint64_t h);
uint64_t hostGetCurrentThreadId();
uint64_t hostGetCurrentThread();
uint32_t hostGetThreadContext(uint64_t handle, uint64_t context);
uint32_t hostNtQueryInformationProcess(uint64_t handle,uint64_t informationClass,
                                      uint64_t output,uint64_t size,uint64_t returnLength);
void hostCheckProcessQueryTarget(uint64_t target);
uint64_t hostWaitForSingleObject(uint64_t h, uint64_t milliseconds);
void hostSleep(uint64_t milliseconds);
void hostYield();
uint64_t hostInitOnceBeginInitialize(uint64_t once, uint64_t flags, uint64_t pending, uint64_t context);
uint64_t hostInitOnceComplete(uint64_t once, uint64_t flags, uint64_t context);
uint64_t hostCreateSemaphore(uint64_t initial, uint64_t maximum, uint64_t name);
uint64_t hostReleaseSemaphore(uint64_t h, uint64_t count, uint64_t previous);
uint64_t hostCreateMutex(uint64_t initialOwner, uint64_t name);
uint64_t hostCreateEvent(uint64_t manualReset, uint64_t initialState, uint64_t name);
uint64_t hostCreateEventExA(uint64_t security, uint64_t name, uint64_t flags, uint64_t access);
uint64_t hostSetEvent(uint64_t h, bool set);
uint64_t hostInitializeCriticalSection(uint64_t cs, uint64_t spinCount);
void hostDeleteCriticalSection(uint64_t cs);
void hostEnterCriticalSection(uint64_t cs);
uint64_t hostTryEnterCriticalSection(uint64_t cs);
void hostLeaveCriticalSection(uint64_t cs);
void hostSystemInfo(uint64_t p);
uint64_t hostGlobalMemoryStatusEx(uint64_t p);
uint64_t hostGetVersionEx(uint64_t p);
uint64_t hostVerSetConditionMask(uint64_t mask, uint64_t type, uint64_t condition);
uint64_t hostVerifyVersionInfoW(uint64_t info, uint64_t type, uint64_t mask);
uint32_t hostGetLastError();
void hostSetLastError(uint64_t error);
[[noreturn]] void hostMessageBox(uint64_t text, uint64_t caption);
[[noreturn]] void hostWassert(uint64_t message, uint64_t file, uint64_t line);
uint64_t hostLoadLibraryA(uint64_t name);
uint64_t hostGetModuleFileName(uint64_t module, uint64_t buffer, uint64_t size);
uint64_t hostGetModuleFileNameA(uint64_t module, uint64_t buffer, uint64_t size);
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
uint64_t hostSetProcessDpiAwarenessContext(uint64_t context);
uint64_t hostGetDpiAwarenessContextForProcess(uint64_t process);
uint64_t hostAreDpiAwarenessContextsEqual(uint64_t first,uint64_t second);
uint64_t hostSetThreadDpiHostingBehavior(uint64_t behavior);
uint64_t hostAdjustWindowRectExForDpi(uint64_t rect,uint64_t style,uint64_t menu,uint64_t extended,uint64_t rsp);
uint64_t hostGetSystemMetricsForDpi(uint64_t metric,uint64_t dpi);
uint64_t hostLoadIconA(uint64_t module,uint64_t resource);
uint64_t hostLoadCursorA(uint64_t module,uint64_t resource);
uint64_t hostGetStockObject(uint64_t index);
uint64_t hostRegisterClassW(uint64_t definition);
uint64_t hostGetKeyboardLayout(uint64_t thread);
uint64_t hostGetKeyboardLayoutList(uint64_t capacity,uint64_t output);
uint32_t hostXInputGetState(uint64_t user,uint64_t output);
uint32_t hostXInputSetState(uint64_t user,uint64_t input);
uint32_t hostWaitMessage();
uint32_t hostPeekMessage(uint64_t output,uint64_t window,uint64_t minimum,uint64_t maximum,uint64_t rsp);
uint32_t hostTranslateMessage(uint64_t input);
uint64_t hostDispatchMessage(uint64_t input);
uint64_t hostCreateWindowExW(uint64_t extended,uint64_t className,uint64_t title,uint64_t style,uint64_t rsp);
uint64_t hostGetClientRect(uint64_t handle,uint64_t output);
uint64_t hostGetWindowRect(uint64_t handle,uint64_t output);
uint32_t hostLogicalToPhysicalPoint(uint64_t handle,uint64_t point);
uint64_t hostGetWindowLongPtrA(uint64_t handle,uint64_t field);
uint64_t hostShowWindow(uint64_t handle,uint64_t command);
uint64_t hostSetWindowPos(uint64_t handle,uint64_t after,uint64_t x,uint64_t y,uint64_t rsp);
uint64_t hostUpdateWindow(uint64_t handle);
uint64_t hostSetFocus(uint64_t handle);
uint64_t hostGetWindowDpiAwarenessContext(uint64_t handle);
uint64_t hostGetWindowDpiHostingBehavior(uint64_t handle);
uint64_t hostDestroyWindow(uint64_t handle);
uint64_t hostEnableNonClientDpiScaling(uint64_t handle);
uint64_t hostDefWindowProcW(uint64_t handle,uint64_t message,uint64_t wparam,uint64_t lparam);
// Native D3D12 upload boundary: docs/re-gta/boot.md command/fence layouts.
uint64_t hostCreateCommandQueue(uint64_t device,uint64_t desc,uint64_t iid,uint64_t output);
uint64_t hostCreateCommandAllocator(uint64_t device,uint64_t type,uint64_t iid,uint64_t output);
uint64_t hostCreateCommandList(uint64_t device,uint64_t node,uint64_t type,uint64_t allocator,uint64_t rsp);
uint64_t hostCreateFence(uint64_t device,uint64_t initial,uint64_t flags,uint64_t iid,uint64_t rsp);
uint64_t hostCommandQueryInterface(uint64_t object,uint64_t iid,uint64_t output);
uint64_t hostCommandGetDevice(uint64_t object,uint64_t iid,uint64_t output);
uint64_t hostCommandAllocatorReset(uint64_t allocator);
uint64_t hostCommandListClose(uint64_t list);
uint64_t hostCommandListReset(uint64_t list,uint64_t allocator,uint64_t pipeline);
void hostCommandListBarrier(uint64_t list,uint64_t count,uint64_t barriers);
void hostCommandListCopy(uint64_t list,uint64_t destination,uint64_t offset,uint64_t source,uint64_t rsp);
void hostQueueExecute(uint64_t queue,uint64_t count,uint64_t lists);
uint64_t hostQueueSignal(uint64_t queue,uint64_t fence,uint64_t value);
uint64_t hostFenceCompleted(uint64_t fence);
uint64_t hostFenceEvent(uint64_t fence,uint64_t value,uint64_t event);
uint64_t hostGetModuleHandleA(uint64_t name);
uint64_t hostGetModuleHandleW(uint64_t name);
uint64_t hostCommode();
uint64_t hostLoadLibraryW(uint64_t name);
uint64_t hostLoadLibraryExW(uint64_t name, uint64_t file, uint64_t flags);
uint64_t hostNvQueryInterface(uint64_t target, uint64_t id);
uint64_t hostNvInitialize(uint64_t target);
uint64_t hostNvDriverVersion(uint64_t target, uint64_t version, uint64_t branch);
uint64_t hostNvEnumDisplay(uint64_t target, uint64_t index, uint64_t output);
uint64_t hostNvEnumPhysical(uint64_t target, uint64_t handles, uint64_t count);
uint64_t hostNvPhysicalFromDisplay(uint64_t target, uint64_t display, uint64_t handles, uint64_t count);
uint64_t hostNvFullName(uint64_t target, uint64_t gpu, uint64_t output);
uint64_t hostNvGpuScalar(uint64_t target, uint64_t gpu, uint64_t output, uint64_t rva);
uint64_t hostNvClocks(uint64_t target, uint64_t gpu, uint64_t output);
uint64_t hostCmInterfaceSize(uint64_t size, uint64_t guid, uint64_t device, uint64_t flags);
uint64_t hostCmInterfaceList(uint64_t guid, uint64_t device, uint64_t output, uint64_t capacity, uint64_t rsp);
uint64_t hostGdiOpenAdapter(uint64_t target, uint64_t desc);
uint64_t hostGdiQueryAdapter(uint64_t target, uint64_t desc);
uint64_t hostGdiCloseAdapter(uint64_t target, uint64_t desc);
uint64_t hostGdiStatistics(uint64_t target, uint64_t desc);
uint64_t hostGetProcAddress(uint64_t module, uint64_t name);
uint64_t hostUuidCreate(uint64_t target, uint64_t uuid);
uint64_t hostSetUnhandledExceptionFilter(uint64_t filter);
uint64_t hostSetInvalidParameterHandler(uint64_t handler);
uint64_t hostSetPurecallHandler(uint64_t handler);
uint64_t hostGetLogicalProcessorInformation(uint64_t target, uint64_t buffer, uint64_t length);
uint64_t hostFreeLibrary(uint64_t module);
uint64_t hostCreateDxgiFactory2(uint64_t target, uint64_t flags, uint64_t riid, uint64_t factory);
uint64_t hostRegisterAdaptersChangedEvent(uint64_t factory, uint64_t event, uint64_t cookie);
uint64_t hostFactoryCheckFeatureSupport(uint64_t factory, uint64_t feature, uint64_t output, uint64_t size);
uint64_t hostEnumAdapterByGpuPreference(uint64_t factory, uint64_t index, uint64_t preference, uint64_t riid,
                                        uint64_t rsp);
uint64_t hostGetDesc1(uint64_t adapter, uint64_t desc);
uint64_t hostGetAdapterDesc(uint64_t adapter, uint64_t desc);
uint64_t hostSlIsFeatureSupported(uint64_t target, uint64_t feature, uint64_t info);
uint64_t hostEnumOutputs(uint64_t adapter, uint64_t index, uint64_t output);
uint64_t hostGetOutputDesc(uint64_t output, uint64_t desc);
uint64_t hostOutputQueryInterface(uint64_t output, uint64_t riid, uint64_t result);
uint64_t hostGetOutputDesc1(uint64_t output, uint64_t desc);
uint64_t hostGetMonitorInfoA(uint64_t monitor, uint64_t info);
uint64_t hostEnumDisplayMonitors(uint64_t dc, uint64_t clip, uint64_t callback, uint64_t data, uint64_t rsp);
uint64_t hostMonitorFromPoint(uint64_t point, uint64_t flags);
uint64_t hostMonitorFromWindow(uint64_t window, uint64_t flags);
uint64_t hostGetDpiForMonitor(uint64_t monitor, uint64_t type, uint64_t x, uint64_t y);
uint64_t hostQueryDisplayConfig(uint64_t flags, uint64_t pathCount, uint64_t paths, uint64_t modeCount, uint64_t rsp);
uint64_t hostGetSystemMetrics(uint64_t metric);
uint64_t hostEnumDisplaySettingsW(uint64_t device, uint64_t mode, uint64_t settings);
uint64_t hostGetDisplayModeList1(uint64_t output, uint64_t format, uint64_t flags, uint64_t count, uint64_t rsp);
uint64_t hostGetDesc3(uint64_t adapter, uint64_t desc);
uint64_t hostAdapterCheckInterfaceSupport(uint64_t adapter, uint64_t riid, uint64_t version);
// Actual renderer-backed buffer resource ABI (native1e9f5e7 and ID3D12Resource vtable).
uint64_t hostCreateCommittedResource(uint64_t device, uint64_t heap, uint64_t flags, uint64_t desc,
                                     uint64_t state, uint64_t clear, uint64_t iid, uint64_t output);
uint64_t hostComAddRef(uint64_t object);
uint64_t hostResourceQueryInterface(uint64_t resource, uint64_t iid, uint64_t output);
uint64_t hostResourceGetDevice(uint64_t resource, uint64_t iid, uint64_t output);
uint64_t hostResourceMap(uint64_t resource, uint64_t subresource, uint64_t range, uint64_t output);
void hostResourceUnmap(uint64_t resource, uint64_t subresource, uint64_t range);
uint64_t hostResourceGpuAddress(uint64_t resource);
uint64_t hostResourceHeapProperties(uint64_t resource, uint64_t heap, uint64_t flags);
uint64_t hostD3d12CreateDevice(uint64_t target, uint64_t adapter, uint64_t level, uint64_t riid, uint64_t device);
uint64_t hostDeviceQueryInterface(uint64_t device, uint64_t riid, uint64_t output);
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
uint64_t hostWcscpy(uint64_t dst, uint64_t src);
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
