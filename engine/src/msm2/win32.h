// The platform under Spider-Man2.exe's translated code (msm2/lifted.h): what Windows (with the Wine/Proton behaviour
// the shipped game runs on) provides to the module — threads and their TEB/TLS, the PEB, imports by name, foreign
// calls into platform objects — implemented on this host. Every import the program reaches has a handler here or
// stops the program naming it.
#pragma once
#include "msm2/lifted.h"
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace tse {
class PlatformSync;
class Msm2ModuleImage;
class Msm2Process;
class Msm2Win32;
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

class Msm2Win32 final : public msm2::lifted::Platform {
public:
    struct Options {
        bool native=false;         // run the exe's own machine code (the image at its preferred base) instead of
                                   // the translation: the oracle's reference
        bool record=false;         // log every platform call (name and register arguments)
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
    // The calling host thread joins the process to run module code (not needed for the process's first thread).
    void attachThread();
    Msm2Process& process();
    // Calls module code at `address` (a module address) from inside an import: a new register file whose entry stack is
    // below the import's frame on the same thread, rcx/rdx/r8/r9 = args; returns rax.
    uint64_t callback(uint64_t importEntryRsp,uint64_t address,std::initializer_list<uint64_t> args);
    // A host address the program may call (GetProcAddress results): calls of it run `handler`.
    uint64_t thunk(const std::string& name);
    Msm2ModuleImage& image() {return image_;}
    uint64_t moduleBase() const;
    // Win32 last error of the calling thread (TEB+0x68).
    void setLastError(uint32_t);
    uint32_t lastError();
    const std::u16string& commandLine() const {return commandLine_;}
    Win32Objects& objects();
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
    uint64_t processHeap() const {return 0x50000;}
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
    uint8_t* Teb() override;
    bool Foreign(msm2::lifted::Cpu&,uint64_t site,uint64_t address) override;
    void Cpuid(uint64_t* g) override;
    uint64_t Rdtsc() override;
    [[noreturn]] void BadTarget(uint64_t site,uint64_t address) override;
    struct Impl;
private:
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
    std::shared_ptr<Object> get(uint64_t handle);       // null when the handle is not open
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
void RegisterWin32Handlers(std::map<std::string,Win32Handler>&);
void BindWin32Heap(Msm2Win32&);
void RegisterWin32Files(std::map<std::string,Win32Handler>&);
void RegisterWin32Modules(std::map<std::string,Win32Handler>&);
void RegisterWin32System(std::map<std::string,Win32Handler>&);
void RegisterWin32User(std::map<std::string,Win32Handler>&);
void RegisterWin32CrtInline(std::map<std::string,Win32Handler>&);
bool Win32InlineCrt(const std::string& name);
}  // namespace tse
