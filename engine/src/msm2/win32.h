// The platform under Spider-Man2.exe's translated code (msm2/lifted.h): what Windows (with the Wine/Proton behaviour
// the shipped game runs on) provides to the module — threads and their TEB/TLS, the PEB, imports by name, foreign
// calls into platform objects — implemented on this host. Every import the program reaches has a handler here or
// stops the program naming it.
#pragma once
#include "msm2/lifted.h"
#include <cstdint>
#include <functional>
#include <map>
#include <unordered_map>
#include <memory>
#include <string>
#include <vector>

namespace tse {
class PlatformSync;
class Msm2ModuleImage;
class Msm2Process;
class Msm2Win32;
struct NativeXInputServices;
class Win32Objects;
// One call of an import: its arguments (Microsoft x64), its results.
struct Win32Call {
    msm2::lifted::Cpu& c;
    uint64_t entryRsp;  // the import's entry stack: the return address slot
    Msm2Win32& win;
    uint64_t arg(int i) const;
    template<class T> T* ptr(int i) const {return reinterpret_cast<T*>(arg(i));}
    double argDouble(int i) const;
    float argFloat(int i) const;
    void ret(uint64_t v) {c.g[0]=v;}
    void retFloat(float v);
    void retDouble(double v);
};
using Win32Handler=std::function<void(Win32Call&)>;

// The registry keys and values the platform settings file holds (Msm2Platform): paths "HKCU\\..." / "HKLM\\...",
// strings as REG_SZ UTF-16 with their NUL. The game's key persists there: keys created and values written under it.
struct Win32Registry {
    virtual ~Win32Registry()=default;
    virtual void Load(const std::function<void(const std::string& path)>& key,
                      const std::function<void(const std::string& path,const std::string& name,uint32_t type,
                                               const std::vector<uint8_t>& data)>& value)=0;
    virtual void CreateKey(const std::string& path)=0;
    virtual void SetValue(const std::string& path,const std::string& name,uint32_t type,const std::vector<uint8_t>& data)=0;
};
class Msm2Win32 final : public msm2::lifted::Platform {
public:
    struct Options {
        bool native=false;         // run the exe's own machine code (the image at its preferred base) instead of
                                   // the translation: the oracle's reference
        bool record=false;         // log every platform call (name and register arguments)
        bool recordD3D12=false;    // d3d12.dll/dxgi.dll are tse::d3d12::Recorder (the oracles' log of every D3D12/DXGI
                                   // call) instead of the passthrough (tse/d3d12_msabi.h)
        std::vector<uint32_t> rdtscSites;  // native deterministic runs: the module's rdtsc instructions
    };
    // commandLine: the process's command line (GetCommandLineW), its first word the module path.
    // The process (its deterministic option makes clocks and ids fixed too) and its critical sections.
    Msm2Win32(Msm2Process&,PlatformSync&,std::string modulePath,std::u16string commandLine,Options);
    ~Msm2Win32();
    Msm2Win32(const Msm2Win32&)=delete;
    Msm2Win32& operator=(const Msm2Win32&)=delete;
    // Runs the program from its entry point on the calling thread (the main thread); its exit code.
    uint32_t run();
    // Oracles of one DLL function: run()'s start (the DLLs' process attach on the first thread), then the export
    // `symbol` of the loaded module `dll` called with args instead of the exe's entry point; its rax.
    uint64_t runExport(const std::string& dll,const std::string& symbol,std::initializer_list<uint64_t> args);
    // The calling host thread joins the process to run module code (not needed for the process's first thread).
    void attachThread();
    Msm2Process& process();
    // Calls module code at `address` (a module address) from inside an import: a new register file whose entry stack is
    // below the import's frame on the same thread, rcx/rdx/r8/r9 = args; returns rax.
    uint64_t callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args);
    // The same with floating-point arguments: xmm[i] is the low 64 bits of xmm0..xmm3 (Microsoft x64 passes argument i
    // in xmm i when it is a float or double); *xmm0 receives the callee's xmm0 low 64 bits (float/double results).
    uint64_t callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args,const uint64_t (&xmm)[4],
                      uint64_t* xmm0);
    // A host address the program may call (GetProcAddress results): calls of it run `handler`.
    uint64_t thunk(const std::string& name);
    Msm2ModuleImage& image() {return image_;}
    std::string callChain(uint64_t rsp);
    uint64_t moduleBase() const;
    // Win32 last error of the calling thread (TEB+0x68).
    void setLastError(uint32_t);
    uint32_t lastError();
    const std::u16string& commandLine() const {return commandLine_;}
    Win32Objects& objects();
    void setRegistry(Win32Registry&);
    Win32Registry& registry();
    // The gamepads behind xinput1_4.dll (the platform's gamepad boundary; tse/native_xinput.h).
    void setGamepads(NativeXInputServices&);
    NativeXInputServices& gamepads();
    PlatformSync& sync();
    // A Windows path of the program as a host path: the module's directory is the install; every other drive path
    // is under the program's drive root (driveRoot/drive_c/...).
    std::string hostPath(const std::u16string& windowsPath) const;
    void setDriveRoot(std::string root,std::string installDir);
    bool isInstallPath(const std::string& hostPath) const;  // inside the install directory
    // The module's own directory as Windows names it (the directory part of modulePath()).
    std::u16string moduleDirectory() const;
    // The calling thread's id (as GetCurrentThreadId).
    uint32_t threadId();
    // Process heap and allocations (HeapAlloc on GetProcessHeap, LocalAlloc, CRT malloc): host malloc.
    uint64_t processHeap() const;
    const std::string& modulePath() const {return modulePath_;}
    // Thread start for CreateThread/_beginthreadex: a host thread with its own TEB, TLS and stack runs `address(param)`.
    uint32_t startThread(uint64_t address,uint64_t param,uint64_t stackBytes,bool suspended,uint64_t& handle);
    const Options& options() const;
    uint32_t processId() const;
    // Memory the module receives from the platform (heaps, CRT objects, strings it keeps pointers to).
    uint64_t hostAlloc(uint64_t bytes,uint64_t alignment=16);
    void hostFree(uint64_t);
    // Clocks: QueryPerformanceCounter (10 MHz) and the system time (FILETIME).
    uint64_t performanceCounter();
    uint64_t systemFileTime();
    // Oracles: at the first call of `import` ("dll!name"), atStop runs (it does not return: natively run code has no
    // host unwind information); callLog: the platform calls made so far.
    void stopAt(std::string import,std::function<void()> atStop);
    std::vector<std::string> callLog();
    // Deterministic runs: the platform memory handed out so far (start, bytes).
    std::pair<const uint8_t*,uint64_t> arenaUsed();
    bool isRdtscSite(uint64_t address) const;
    // A thunk called by natively run code (native_entry.S).
    void callThunk(uint32_t index,msm2::lifted::Cpu&,uint64_t entryRsp);
    // Platform
    void Import(msm2::lifted::Cpu&,uint32_t slot,uint64_t entryRsp) override;
    void Hook(msm2::lifted::Cpu&,uint32_t rva,uint64_t entryRsp) override;
    // The module function at rva (listed in port/lifted/hooks.txt) runs `handler` instead: a hand port, or a
    // documented skip. Natively run code reaches it through a jump patched over the function's entry.
    void setHook(uint32_t rva,Win32Handler handler);
    uint8_t* Teb() override;
    bool Foreign(msm2::lifted::Cpu&,uint64_t site,uint64_t address) override;
    void Cpuid(uint64_t* g) override;
    uint64_t Rdtsc() override;
    [[noreturn]] void BadTarget(uint64_t site,uint64_t address) override;
    // A DLL loaded as Windows code (win32_dll.cpp): its image in the process, its exports and imports, its translation.
    struct PeModule {
        std::string name;                                  // lower case, e.g. "msvcp140.dll"
        uint64_t base=0,bytes=0;
        uint32_t entry=0;                                  // DllMain
        std::map<std::string,uint32_t> exports;            // name -> rva
        std::map<std::string,std::string> forwards;        // name -> "dll!name"
        std::unordered_map<uint32_t,std::string> imports;  // import slot rva -> "dll!name"
        std::unique_ptr<msm2::lifted::Library> library;
        std::unique_ptr<msm2::lifted::Platform> platform;
        bool threadCalls=true;                             // DLL_THREAD_ATTACH/DETACH (DisableThreadLibraryCalls)
        uint64_t exportAddress(const std::string& symbol) const;  // 0 when it does not export it
    };
    PeModule& loadPeModule(const std::string& name,const std::string& pePath,const std::string& libPath);
    uint64_t bindImport(const std::string& name);  // the address the loader puts in an import slot
    PeModule* peModule(const std::string& lowerName);
    PeModule* peModuleAt(uint64_t address);
    // The handler for "dll!name" on an import's register file (entryRsp: its return address slot); stops without one.
    void callHandler(const std::string& name,msm2::lifted::Cpu&,uint64_t entryRsp);
    struct Impl;
private:
    PeModule& addPeModule(std::unique_ptr<PeModule>);
    void dllMain(PeModule&,uint32_t reason,uint64_t reserved,uint64_t entryRsp);
    Msm2ModuleImage& image_;
    std::string modulePath_;
    std::u16string commandLine_;
    std::unique_ptr<Impl> impl_;
};
// Kernel objects behind handles (events, semaphores, mutexes, threads, files), with Windows' wait semantics.
class Win32Objects {
public:
    struct Object {
        enum class Kind {Event,Semaphore,Mutex,Thread,File,Other} kind;
        bool manual=false,signaled=false;                 // events; threads (signaled when exited)
        int64_t count=0,maximum=0;                       // semaphores
        uint32_t owner=0,recursion=0;                    // mutexes
        uint32_t exitCode=259;                           // threads (STILL_ACTIVE)
        uint32_t threadId=0;
        int fd=-1;                                       // files
        std::string path;
        bool suspended=false;
        uint32_t refs=1;
    };
    Win32Objects();
    ~Win32Objects();
    uint64_t add(Object);
    // A named object: a new handle to the live object of that name when one exists (existed = true; the given
    // object is not used), else a new object of that name.
    uint64_t addNamed(const std::u16string& name,Object,bool& existed);
    std::shared_ptr<Object> get(uint64_t handle);       // null when the handle is not open
    uint64_t duplicate(uint64_t handle);                // a new handle to the same object; 0 when it is not open
    bool close(uint64_t handle);
    // Signals and waits under the objects' one lock. wait: 0 WAIT_OBJECT_0, 0x102 WAIT_TIMEOUT, 0xffffffff failed.
    void set(uint64_t handle);
    void reset(uint64_t handle);
    bool release(uint64_t handle,int64_t count,int64_t* previous);  // semaphore
    bool releaseMutex(uint64_t handle,uint32_t thread);
    uint32_t wait(const uint64_t* handles,uint32_t count,bool all,uint32_t milliseconds,uint32_t thread);
    void threadExited(uint64_t handle,uint32_t code);
    void resume(uint64_t handle);                       // a suspended thread starts
    void waitResumed(uint64_t handle);                  // a suspended thread waits to start
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Handlers by "DLL!name" (DLL lower case, e.g. "kernel32.dll!CreateEventW"), registered by the handler files.
// The platform registry (win32_registry.cpp) for handlers whose Windows state lives in it (Wine's win32u system
// parameters): a value under a predefined root (0x80000001 HKCU, ...) and a path; set creates the key.
bool Win32RegQuery(Win32Call&,uint64_t root,const std::u16string& path,const std::u16string& name,uint32_t& type,
                   std::vector<uint8_t>& data);
// CreateFileW of a device path (\\?\..., \\.\...): the platform's devices (win32_input.cpp); false with a
// Win32 error when there is none.
bool Win32OpenDevice(Win32Call&,const std::u16string& path,uint64_t& handle,uint32_t& error);
// The process heap's blocks (HeapAlloc / HeapFree on GetProcessHeap(); CoTaskMemAlloc uses them as Wine's IMalloc).
uint64_t Win32HeapAlloc(uint64_t bytes);
void Win32HeapFree(uint64_t);
std::vector<std::u16string> Win32RegEnumKeys(Win32Call&,uint64_t root,const std::u16string& path);  // in Wine's order
void Win32RegSet(Win32Call&,uint64_t root,const std::u16string& path,const std::u16string& name,uint32_t type,
                 const std::vector<uint8_t>& data);
void RegisterWin32Handlers(std::map<std::string,Win32Handler>&);
void BindWin32Heap(Msm2Win32&);
void RegisterWin32Files(std::map<std::string,Win32Handler>&);
void RegisterWin32Modules(std::map<std::string,Win32Handler>&);
void RegisterWin32System(std::map<std::string,Win32Handler>&);
void RegisterWin32User(std::map<std::string,Win32Handler>&);
void RegisterWin32Window(std::map<std::string,Win32Handler>&);
void RegisterWin32Input(std::map<std::string,Win32Handler>&);
void RegisterWin32WinRT(std::map<std::string,Win32Handler>&);
void RegisterWin32Audio(std::map<std::string,Win32Handler>&);
void RegisterWin32Network(std::map<std::string,Win32Handler>&);
void RegisterWin32Timezone(std::map<std::string,Win32Handler>&);
// CoInitializeEx on the calling thread: S_OK the first time, S_FALSE after (RoInitialize is one).
// Wake(All)ConditionVariable for sleepers of SleepConditionVariableSRW (win32_system.cpp; SleepConditionVariableCS
// sleepers are the platform sync's).
void Win32WakeSrwCondition(uint64_t condition,bool all);
uint32_t Win32CoInitializeEx();
void RegisterWin32Locale(std::map<std::string,Win32Handler>&);
void RegisterWin32Registry(std::map<std::string,Win32Handler>&);
void RegisterWin32BCrypt(std::map<std::string,Win32Handler>&);
void RegisterWin32Steam(std::map<std::string,Win32Handler>&);
void RegisterWin32Environment(std::map<std::string,Win32Handler>&);
void RegisterWin32Version(std::map<std::string,Win32Handler>&);
class Msm2IoSystem;
void RegisterNxStorage(Msm2Win32&,Msm2IoSystem&);  // hooks of Nixxes' DirectStorage layer (win32_storage.cpp)
}  // namespace tse
