// Import handlers of the MSM2 program platform (win32.h), by "dll!name": Windows' behaviour as the shipped game sees it
// under Wine/Proton, on this host. An import the program reaches without a handler stops it, naming the import.
#include "win32.h"
#include "../game/msm2_process.h"
#include "../game/msm2_module_image.h"
#include "tse/platform_sync.h"
#include "../game/msm2_host_cpu.h"
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <mutex>
#include <stdexcept>
#include <string>
#include <sys/mman.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
using Call=Win32Call;
using Kind=Win32Objects::Object::Kind;

std::u16string WideAt(uint64_t p) {std::u16string s;if(!p)return s;for(char16_t ch;(ch=Rd<char16_t>(p))!=0;p+=2)s+=ch;return s;}
std::string NarrowAt(uint64_t p) {std::string s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p)s+=ch;return s;}
std::string Utf8(const std::u16string& w) {
    std::string out;
    for(size_t i=0;i<w.size();++i) {
        uint32_t c=w[i];
        if(c>=0xd800&&c<0xdc00&&i+1<w.size()&&w[i+1]>=0xdc00&&w[i+1]<0xe000) {c=0x10000+((c-0xd800)<<10)+(w[i+1]-0xdc00);++i;}
        if(c<0x80)out+=char(c);
        else if(c<0x800) {out+=char(0xc0|c>>6);out+=char(0x80|(c&0x3f));}
        else if(c<0x10000) {out+=char(0xe0|c>>12);out+=char(0x80|((c>>6)&0x3f));out+=char(0x80|(c&0x3f));}
        else {out+=char(0xf0|c>>18);out+=char(0x80|((c>>12)&0x3f));out+=char(0x80|((c>>6)&0x3f));out+=char(0x80|(c&0x3f));}
    }
    return out;
}
// 100 ns ticks since 1601-01-01 (FILETIME).
uint64_t FileTimeNow() {
    timespec ts;clock_gettime(CLOCK_REALTIME,&ts);
    return uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100+116444736000000000ull;
}
// Wine's QueryPerformanceCounter: 100 ns units of the monotonic clock (frequency 10 MHz).
uint64_t Performance() {
    timespec ts;clock_gettime(CLOCK_MONOTONIC_RAW,&ts);
    return uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100;
}
uint64_t TickMs() {timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);return uint64_t(ts.tv_sec)*1000+uint64_t(ts.tv_nsec)/1000000;}
// SYSTEMTIME from 100 ns ticks since 1601 (UTC or local).
void SystemTime(uint64_t out,uint64_t fileTime,bool local) {
    const time_t t=time_t((fileTime-116444736000000000ull)/10000000ull);
    tm parts;if(local)localtime_r(&t,&parts);else gmtime_r(&t,&parts);
    const uint16_t v[8]={uint16_t(parts.tm_year+1900),uint16_t(parts.tm_mon+1),uint16_t(parts.tm_wday),uint16_t(parts.tm_mday),
        uint16_t(parts.tm_hour),uint16_t(parts.tm_min),uint16_t(parts.tm_sec),uint16_t((fileTime/10000)%1000)};
    for(int i=0;i<8;++i)Wr<uint16_t>(out+2*i,v[i]);
}
// The CRT's own state: onexit/atexit lists, argv, the stdio streams.
struct Crt {
    std::mutex mutex;
    std::vector<uint64_t> atexit;
    int32_t argc=0;
    std::vector<std::string> args;
    std::vector<uint64_t> argv;
    std::vector<std::u16string> wargs;
    std::vector<uint64_t> wargv;
    uint64_t argcCell=0,argvCell=0,wargvCell=0,wargvArray=0;
    uint64_t winmainCell=0;
};
Crt& TheCrt() {static Crt crt;return crt;}
// Module heap memory (CRT heap, HeapAlloc, LocalAlloc): the platform's (deterministic in oracle runs).
// A block: its size at -16 and the platform allocation it lies in at -8.
Msm2Win32* heapOwner=nullptr;
uint64_t Alloc(uint64_t bytes,uint64_t alignment=16) {
    if(alignment<16)alignment=16;
    const uint64_t raw=heapOwner->hostAlloc(bytes+alignment+16,16);
    if(!raw)return 0;
    const uint64_t p=(raw+16+alignment-1)&~(alignment-1);
    Wr<uint64_t>(p-16,bytes);Wr<uint64_t>(p-8,raw);
    return p;
}
uint64_t BlockBytes(uint64_t p) {return Rd<uint64_t>(p-16);}
void Free(uint64_t p) {if(p)heapOwner->hostFree(Rd<uint64_t>(p-8));}
void SetError(Call& c,uint32_t e) {c.win.setLastError(e);}
}  // namespace

void BindWin32Heap(Msm2Win32& w) {heapOwner=&w;}
void RegisterWin32Handlers(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    auto CRT=[&](const char* dll,const char* name,Win32Handler f) {h[std::string(dll)+"!"+name]=std::move(f);};
    const char* runtime="api-ms-win-crt-runtime-l1-1-0.dll";
    const char* heap="api-ms-win-crt-heap-l1-1-0.dll";
    const char* str="api-ms-win-crt-string-l1-1-0.dll";
    const char* stdio="api-ms-win-crt-stdio-l1-1-0.dll";
    const char* conv="api-ms-win-crt-convert-l1-1-0.dll";
    const char* math="api-ms-win-crt-math-l1-1-0.dll";
    const char* vcr="vcruntime140.dll";

    // ---- time ----
    K("GetSystemTimeAsFileTime",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.systemFileTime());});
    K("GetSystemTimePreciseAsFileTime",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.systemFileTime());});
    K("QueryPerformanceCounter",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.performanceCounter());c.ret(1);});
    K("QueryPerformanceFrequency",[](Call& c){Wr<uint64_t>(c.arg(0),10000000);c.ret(1);});
    K("GetTickCount",[](Call& c){c.ret(uint32_t(c.win.performanceCounter()/10000));});
    K("GetTickCount64",[](Call& c){c.ret(c.win.performanceCounter()/10000);});
    K("GetSystemTime",[](Call& c){SystemTime(c.arg(0),c.win.systemFileTime(),false);});
    K("GetLocalTime",[](Call& c){SystemTime(c.arg(0),c.win.systemFileTime(),!c.win.process().deterministic());});
    K("SystemTimeToFileTime",[](Call& c){
        const uint64_t s=c.arg(0);
        tm parts{};parts.tm_year=Rd<uint16_t>(s)-1900;parts.tm_mon=Rd<uint16_t>(s+2)-1;parts.tm_mday=Rd<uint16_t>(s+6);
        parts.tm_hour=Rd<uint16_t>(s+8);parts.tm_min=Rd<uint16_t>(s+10);parts.tm_sec=Rd<uint16_t>(s+12);
        const int64_t t=int64_t(timegm(&parts));
        Wr<uint64_t>(c.arg(1),uint64_t(t)*10000000ull+Rd<uint16_t>(s+14)*10000ull+116444736000000000ull);c.ret(1);});
    K("Sleep",[](Call& c){const uint32_t ms=uint32_t(c.arg(0));if(ms)std::this_thread::sleep_for(std::chrono::milliseconds(ms));else std::this_thread::yield();});
    K("SleepEx",[](Call& c){const uint32_t ms=uint32_t(c.arg(0));if(ms)std::this_thread::sleep_for(std::chrono::milliseconds(ms));else std::this_thread::yield();c.ret(0);});
    CRT("api-ms-win-crt-time-l1-1-0.dll","_time64",[](Call& c){
        const uint64_t t=(c.win.systemFileTime()-116444736000000000ull)/10000000ull;if(c.arg(0))Wr<uint64_t>(c.arg(0),t);c.ret(t);});

    // ---- process and threads ----
    K("GetCurrentProcessId",[](Call& c){c.ret(c.win.processId());});
    K("GetCurrentThreadId",[](Call& c){c.ret(c.win.threadId());});
    K("GetCurrentProcess",[](Call& c){c.ret(~0ull);});
    K("GetCurrentThread",[](Call& c){c.ret(~1ull);});
    K("GetLastError",[](Call& c){c.ret(c.win.lastError());});
    K("SetLastError",[](Call& c){c.win.setLastError(uint32_t(c.arg(0)));});
    K("IsDebuggerPresent",[](Call& c){c.ret(0);});
    K("IsProcessorFeaturePresent",[](Call& c){
        // PF_* answers of Wine on an x86-64 processor with SSE..AVX2 (the host's)
        const uint32_t f=uint32_t(c.arg(0));
        static const uint32_t present[]={2,3,6,7,8,9,10,12,13,17,20,23,36,37,38,39,40};
        bool yes=false;for(uint32_t p:present)yes=yes||p==f;
        c.ret(yes);});
    K("GetModuleHandleW",[](Call& c){
        if(c.arg(0))Stop("GetModuleHandleW("+Utf8(WideAt(c.arg(0)))+")");
        c.ret(c.win.moduleBase());});
    K("GetModuleHandleA",[](Call& c){
        if(c.arg(0))Stop("GetModuleHandleA("+NarrowAt(c.arg(0))+")");
        c.ret(c.win.moduleBase());});
    K("GetModuleFileNameW",[](Call& c){
        if(c.arg(0)&&c.arg(0)!=c.win.moduleBase())Stop("GetModuleFileNameW of another module");
        const std::u16string path(c.win.modulePath().begin(),c.win.modulePath().end());
        const uint32_t size=uint32_t(c.arg(2));
        const uint32_t n=uint32_t(std::min<size_t>(path.size(),size?size-1:0));
        for(uint32_t i=0;i<n;++i)Wr<char16_t>(c.arg(1)+2*i,path[i]);
        if(size)Wr<char16_t>(c.arg(1)+2*n,0);
        if(path.size()>=size)SetError(c,122);
        c.ret(n);});
    K("GetModuleFileNameA",[](Call& c){
        if(c.arg(0)&&c.arg(0)!=c.win.moduleBase())Stop("GetModuleFileNameA of another module");
        const std::string& path=c.win.modulePath();
        const uint32_t size=uint32_t(c.arg(2));
        const uint32_t n=uint32_t(std::min<size_t>(path.size(),size?size-1:0));
        for(uint32_t i=0;i<n;++i)Wr<char>(c.arg(1)+i,path[i]);
        if(size)Wr<char>(c.arg(1)+n,0);
        if(path.size()>=size)SetError(c,122);
        c.ret(n);});
    K("GetCommandLineW",[](Call& c){
        static uint64_t line=0;static std::once_flag once;
        std::call_once(once,[&]{const auto& s=c.win.commandLine();line=c.win.hostAlloc(2*(s.size()+1));
            for(size_t i=0;i<s.size();++i)Wr<char16_t>(line+2*i,s[i]);Wr<char16_t>(line+2*s.size(),0);});
        c.ret(line);});
    K("GetStartupInfoW",[](Call& c){
        const uint64_t p=c.arg(0);std::memset(reinterpret_cast<void*>(p),0,0x68);Wr<uint32_t>(p,0x68);});
    K("CreateThread",[](Call& c){
        uint64_t handle;
        const uint32_t id=c.win.startThread(c.arg(2),c.arg(3),c.arg(1),(c.arg(4)&4)!=0,handle);
        if(c.arg(5))Wr<uint32_t>(c.arg(5),id);
        c.ret(handle);});
    CRT(runtime,"_beginthreadex",[](Call& c){
        uint64_t handle;
        const uint32_t id=c.win.startThread(c.arg(2),c.arg(3),c.arg(1),(c.arg(4)&4)!=0,handle);
        if(c.arg(5))Wr<uint32_t>(c.arg(5),id);
        c.ret(handle);});
    K("ResumeThread",[](Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::Thread) {SetError(c,6);c.ret(0xffffffff);return;}
        const uint32_t was=o->suspended?1:0;c.win.objects().resume(c.arg(0));c.ret(was);});
    K("GetExitCodeThread",[](Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o||o->kind!=Kind::Thread) {SetError(c,6);c.ret(0);return;}
        Wr<uint32_t>(c.arg(1),o->exitCode);c.ret(1);});
    K("GetThreadId",[](Call& c){
        if(c.arg(0)==~1ull) {c.ret(c.win.threadId());return;}
        auto o=c.win.objects().get(c.arg(0));c.ret(o?o->threadId:0);});
    K("SetThreadDescription",[](Call& c){c.ret(0);});
    K("SetThreadPriority",[](Call& c){c.ret(1);});
    K("SetThreadAffinityMask",[](Call& c){c.ret(~0ull>>(64-std::thread::hardware_concurrency()));});
    K("SetThreadIdealProcessor",[](Call& c){c.ret(0);});

    // ---- synchronization ----
    K("InitializeCriticalSection",[](Call& c){(void)c.win.sync().initialize(reinterpret_cast<void*>(c.arg(0)),0);});
    K("InitializeCriticalSectionAndSpinCount",[](Call& c){c.ret(!c.win.sync().initialize(reinterpret_cast<void*>(c.arg(0)),uint32_t(c.arg(1))));});
    K("InitializeCriticalSectionEx",[](Call& c){c.ret(!c.win.sync().initialize(reinterpret_cast<void*>(c.arg(0)),uint32_t(c.arg(1))));});
    K("DeleteCriticalSection",[](Call& c){c.win.sync().destroy(reinterpret_cast<void*>(c.arg(0)));});
    K("EnterCriticalSection",[](Call& c){c.win.sync().lock(reinterpret_cast<void*>(c.arg(0)));});
    K("LeaveCriticalSection",[](Call& c){c.win.sync().unlock(reinterpret_cast<void*>(c.arg(0)));});
    K("TryEnterCriticalSection",[](Call& c){c.ret(c.win.sync().tryLock(reinterpret_cast<void*>(c.arg(0))));});
    K("InitializeConditionVariable",[](Call& c){Wr<uint64_t>(c.arg(0),0);});
    K("WakeConditionVariable",[](Call& c){c.win.sync().wake(reinterpret_cast<void*>(c.arg(0)));});
    K("WakeAllConditionVariable",[](Call& c){c.win.sync().wakeAll(reinterpret_cast<void*>(c.arg(0)));});
    K("SleepConditionVariableCS",[](Call& c){
        const bool ok=c.win.sync().sleep(reinterpret_cast<void*>(c.arg(0)),reinterpret_cast<void*>(c.arg(1)),uint32_t(c.arg(2)));
        if(!ok)SetError(c,1460);c.ret(ok);});
    K("CreateEventW",[](Call& c){
        Win32Objects::Object o{Kind::Event};o.manual=c.arg(1)!=0;o.signaled=c.arg(2)!=0;
        if(c.arg(3))Stop("a named event");c.ret(c.win.objects().add(o));});
    K("CreateEventA",[](Call& c){
        Win32Objects::Object o{Kind::Event};o.manual=c.arg(1)!=0;o.signaled=c.arg(2)!=0;
        if(c.arg(3))Stop("a named event");c.ret(c.win.objects().add(o));});
    K("CreateSemaphoreW",[](Call& c){
        Win32Objects::Object o{Kind::Semaphore};o.count=int32_t(c.arg(1));o.maximum=int32_t(c.arg(2));
        if(c.arg(3))Stop("a named semaphore");c.ret(c.win.objects().add(o));});
    K("CreateMutexW",[](Call& c){
        Win32Objects::Object o{Kind::Mutex};
        if(c.arg(1)) {o.owner=c.win.threadId();o.recursion=1;}
        if(c.arg(2))Stop("a named mutex");c.ret(c.win.objects().add(o));});
    K("SetEvent",[](Call& c){c.win.objects().set(c.arg(0));c.ret(1);});
    K("ResetEvent",[](Call& c){c.win.objects().reset(c.arg(0));c.ret(1);});
    K("ReleaseSemaphore",[](Call& c){
        int64_t previous=0;const bool ok=c.win.objects().release(c.arg(0),int32_t(c.arg(1)),&previous);
        if(ok&&c.arg(2))Wr<int32_t>(c.arg(2),int32_t(previous));if(!ok)SetError(c,298);c.ret(ok);});
    K("ReleaseMutex",[](Call& c){const bool ok=c.win.objects().releaseMutex(c.arg(0),c.win.threadId());if(!ok)SetError(c,288);c.ret(ok);});
    K("WaitForSingleObject",[](Call& c){const uint64_t h=c.arg(0);c.ret(c.win.objects().wait(&h,1,false,uint32_t(c.arg(1)),c.win.threadId()));});
    K("WaitForSingleObjectEx",[](Call& c){const uint64_t h=c.arg(0);c.ret(c.win.objects().wait(&h,1,false,uint32_t(c.arg(1)),c.win.threadId()));});
    K("WaitForMultipleObjects",[](Call& c){
        std::vector<uint64_t> hs(uint32_t(c.arg(0)));for(size_t i=0;i<hs.size();++i)hs[i]=Rd<uint64_t>(c.arg(1)+8*i);
        c.ret(c.win.objects().wait(hs.data(),uint32_t(hs.size()),c.arg(2)!=0,uint32_t(c.arg(3)),c.win.threadId()));});
    K("CloseHandle",[](Call& c){const bool ok=c.win.objects().close(c.arg(0));if(!ok)SetError(c,6);c.ret(ok);});

    // ---- memory ----
    K("VirtualAlloc",[](Call& c){
        const uint64_t address=c.arg(0),bytes=c.arg(1);const uint32_t type=uint32_t(c.arg(2));
        if(address) {
            // commit inside a reservation: the pages are already readable and writable (MAP_NORESERVE reservation)
            if(type&0x2000)Stop("VirtualAlloc reserve at a fixed address");
            c.ret(address);return;
        }
        void* m=mmap(nullptr,bytes,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS|MAP_NORESERVE,-1,0);
        if(m==MAP_FAILED) {SetError(c,8);c.ret(0);return;}
        c.ret(uint64_t(uintptr_t(m)));});
    K("VirtualFree",[](Call& c){
        const uint32_t type=uint32_t(c.arg(2));
        if(type&0x8000) {
            // MEM_RELEASE: the whole reservation (size 0); the mapping length is not known here, the pages are
            // returned to the kernel as discarded memory.
            c.ret(1);return;
        }
        if(type&0x4000) {madvise(reinterpret_cast<void*>(c.arg(0)),c.arg(1),MADV_DONTNEED);c.ret(1);return;}
        c.ret(0);});
    K("GetSystemInfo",[](Call& c){
        const uint64_t p=c.arg(0);std::memset(reinterpret_cast<void*>(p),0,48);
        Wr<uint16_t>(p,9);Wr<uint32_t>(p+4,0x1000);Wr<uint64_t>(p+8,0x10000);Wr<uint64_t>(p+16,0x7ffffffeffffull);
        const uint32_t n=HostProcessorCount();
        Wr<uint64_t>(p+24,n>=64?~0ull:(1ull<<n)-1);Wr<uint32_t>(p+32,n);Wr<uint32_t>(p+36,8664);Wr<uint32_t>(p+40,0x10000);
        Wr<uint16_t>(p+44,6);Wr<uint16_t>(p+46,0);});
    K("GetProcessHeap",[](Call& c){c.ret(c.win.processHeap());});
    K("HeapAlloc",[](Call& c){
        const uint64_t p=Alloc(c.arg(2));if(p&&(c.arg(1)&8))std::memset(reinterpret_cast<void*>(p),0,c.arg(2));c.ret(p);});
    K("HeapFree",[](Call& c){Free(c.arg(2));c.ret(1);});
    K("LocalAlloc",[](Call& c){const uint64_t p=Alloc(c.arg(1));if(p&&(c.arg(0)&0x40))std::memset(reinterpret_cast<void*>(p),0,c.arg(1));c.ret(p);});
    K("LocalFree",[](Call& c){Free(c.arg(0));c.ret(0);});
    CRT(heap,"malloc",[](Call& c){c.ret(Alloc(c.arg(0)));});
    CRT(heap,"calloc",[](Call& c){const uint64_t n=c.arg(0)*c.arg(1);const uint64_t p=Alloc(n);if(p)std::memset(reinterpret_cast<void*>(p),0,n);c.ret(p);});
    CRT(heap,"free",[](Call& c){Free(c.arg(0));});
    CRT(heap,"realloc",[](Call& c){
        // the platform allocator keeps no sizes: the module's realloc copies the old block's bytes up to the new size
        // (blocks only grow in place in this allocator's arena when they are the newest)
        const uint64_t old=c.arg(0),bytes=c.arg(1);
        if(!old) {c.ret(Alloc(bytes));return;}
        if(!bytes) {Free(old);c.ret(0);return;}
        const uint64_t p=Alloc(bytes);
        std::memcpy(reinterpret_cast<void*>(p),reinterpret_cast<const void*>(old),std::min<uint64_t>(bytes,BlockBytes(old)));
        Free(old);c.ret(p);});
    CRT(heap,"_aligned_malloc",[](Call& c){c.ret(Alloc(c.arg(0),c.arg(1)));});
    CRT(heap,"_aligned_free",[](Call& c){Free(c.arg(0));});
    CRT(heap,"_callnewh",[](Call& c){c.ret(0);});
    CRT(heap,"_set_new_mode",[](Call& c){c.ret(0);});

    // ---- CRT startup and exit ----
    CRT(runtime,"_initterm",[](Call& c){
        for(uint64_t p=c.arg(0);p<c.arg(1);p+=8) {const uint64_t f=Rd<uint64_t>(p);if(f)c.win.callback(c.entryRsp,f,{});}});
    CRT(runtime,"_initterm_e",[](Call& c){
        for(uint64_t p=c.arg(0);p<c.arg(1);p+=8) {
            const uint64_t f=Rd<uint64_t>(p);if(!f)continue;
            const uint32_t r=uint32_t(c.win.callback(c.entryRsp,f,{}));
            if(r) {c.ret(r);return;}
        }
        c.ret(0);});
    CRT(runtime,"_initialize_onexit_table",[](Call& c){
        const uint64_t t=c.arg(0);Wr<uint64_t>(t,0);Wr<uint64_t>(t+8,0);Wr<uint64_t>(t+16,0);c.ret(0);});
    CRT(runtime,"_register_onexit_function",[](Call& c){
        // the table {first, last, end} of the module: grown in host memory
        const uint64_t t=c.arg(0);uint64_t first=Rd<uint64_t>(t),last=Rd<uint64_t>(t+8),end=Rd<uint64_t>(t+16);
        if(last==end) {
            const uint64_t n=first?(end-first)/8:0,grown=n?n*2:32;
            const uint64_t p=Alloc(grown*8);
            if(first) {std::memcpy(reinterpret_cast<void*>(p),reinterpret_cast<const void*>(first),last-first);Free(first);}
            last=p+(last-first);first=p;end=p+grown*8;
        }
        Wr<uint64_t>(last,c.arg(1));Wr<uint64_t>(t,first);Wr<uint64_t>(t+8,last+8);Wr<uint64_t>(t+16,end);c.ret(0);});
    CRT(runtime,"_execute_onexit_table",[](Call& c){
        const uint64_t t=c.arg(0);const uint64_t first=Rd<uint64_t>(t),last=Rd<uint64_t>(t+8);
        Wr<uint64_t>(t,0);Wr<uint64_t>(t+8,0);Wr<uint64_t>(t+16,0);
        for(uint64_t p=last;p>first;) {p-=8;const uint64_t f=Rd<uint64_t>(p);if(f)c.win.callback(c.entryRsp,f,{});}
        Free(first);c.ret(0);});
    CRT(runtime,"_crt_atexit",[](Call& c){std::lock_guard<std::mutex> l(TheCrt().mutex);TheCrt().atexit.push_back(c.arg(0));c.ret(0);});
    CRT(runtime,"_register_thread_local_exe_atexit_callback",[](Call& c){(void)c;});
    CRT(runtime,"_set_app_type",[](Call& c){(void)c;});
    CRT(runtime,"__setusermatherr",[](Call& c){(void)c;});
    CRT(runtime,"_configthreadlocale",[](Call& c){c.ret(2);});
    CRT(runtime,"_seh_filter_exe",[](Call& c){c.ret(0);});
    CRT(runtime,"_set_invalid_parameter_handler",[](Call& c){c.ret(0);});
    CRT(runtime,"__p___argc",[](Call& c){
        Crt& crt=TheCrt();std::lock_guard<std::mutex> l(crt.mutex);
        if(!crt.argcCell) {crt.argcCell=Alloc(8);Wr<int32_t>(crt.argcCell,crt.argc);}
        c.ret(crt.argcCell);});
    CRT(runtime,"_get_wide_winmain_command_line",[](Call& c){
        // the command line after the program name (CRT rules: the first word, quoted or not, and the blanks after)
        Crt& crt=TheCrt();std::lock_guard<std::mutex> l(crt.mutex);
        if(!crt.winmainCell) {
            const std::u16string& line=c.win.commandLine();size_t i=0;bool quoted=false;
            for(;i<line.size();++i) {if(line[i]==u'"')quoted=!quoted;else if(!quoted&&(line[i]==u' '||line[i]==u'\t'))break;}
            while(i<line.size()&&(line[i]==u' '||line[i]==u'\t'))++i;
            const std::u16string rest=line.substr(i);
            crt.winmainCell=Alloc(2*(rest.size()+1));
            for(size_t k=0;k<rest.size();++k)Wr<char16_t>(crt.winmainCell+2*k,rest[k]);Wr<char16_t>(crt.winmainCell+2*rest.size(),0);
        }
        c.ret(crt.winmainCell);});
    CRT(runtime,"_cexit",[](Call& c){
        std::vector<uint64_t> fs;{std::lock_guard<std::mutex> l(TheCrt().mutex);fs.swap(TheCrt().atexit);}
        for(auto it=fs.rbegin();it!=fs.rend();++it)c.win.callback(c.entryRsp,*it,{});});
    CRT(runtime,"exit",[](Call& c){Stop("exit("+std::to_string(int32_t(c.arg(0)))+")");});
    CRT(runtime,"_exit",[](Call& c){Stop("_exit("+std::to_string(int32_t(c.arg(0)))+")");});
    CRT(runtime,"terminate",[](Call&){Stop("terminate()");});
    CRT(runtime,"abort",[](Call&){Stop("abort()");});
    CRT(runtime,"_invalid_parameter_noinfo_noreturn",[](Call&){Stop("_invalid_parameter_noinfo_noreturn()");});
    CRT(runtime,"__fpe_flt_rounds",[](Call& c){c.ret(1);});
    K("SetUnhandledExceptionFilter",[](Call& c){c.ret(0);});
    K("SetErrorMode",[](Call& c){c.ret(0);});
    K("GetErrorMode",[](Call& c){c.ret(0);});

    // ---- strings ----
    K("MultiByteToWideChar",[](Call& c){
        const uint32_t page=uint32_t(c.arg(0));
        if(page!=65001&&page!=0&&page!=3)Stop("MultiByteToWideChar code page "+std::to_string(page));
        const uint64_t src=c.arg(2);int32_t n=int32_t(c.arg(3));
        std::string in=n<0?NarrowAt(src)+std::string(1,'\0'):std::string(reinterpret_cast<const char*>(src),size_t(n));
        std::u16string out;
        for(size_t i=0;i<in.size();) {
            uint8_t b=uint8_t(in[i]);uint32_t cp;int len;
            if(b<0x80) {cp=b;len=1;}else if((b>>5)==6) {cp=b&0x1f;len=2;}else if((b>>4)==14) {cp=b&0xf;len=3;}else {cp=b&7;len=4;}
            for(int k=1;k<len&&i+k<in.size();++k)cp=(cp<<6)|(uint8_t(in[i+k])&0x3f);
            i+=size_t(len);
            if(cp>=0x10000) {cp-=0x10000;out+=char16_t(0xd800+(cp>>10));out+=char16_t(0xdc00+(cp&0x3ff));}else out+=char16_t(cp);
        }
        const int32_t cap=int32_t(c.arg(5));
        if(cap==0) {c.ret(uint32_t(out.size()));return;}
        if(int32_t(out.size())>cap) {SetError(c,122);c.ret(0);return;}
        for(size_t i=0;i<out.size();++i)Wr<char16_t>(c.arg(4)+2*i,out[i]);
        c.ret(uint32_t(out.size()));});
    K("WideCharToMultiByte",[](Call& c){
        const uint32_t page=uint32_t(c.arg(0));
        if(page!=65001&&page!=0&&page!=3)Stop("WideCharToMultiByte code page "+std::to_string(page));
        const uint64_t src=c.arg(2);int32_t n=int32_t(c.arg(3));
        std::u16string in;
        if(n<0) {in=WideAt(src);in.push_back(0);} else for(int32_t i=0;i<n;++i)in+=Rd<char16_t>(src+2*uint64_t(i));
        std::string out=Utf8(in);
        if(n<0&&!in.empty()&&out.empty())out.push_back(0);
        const int32_t cap=int32_t(c.arg(5));
        if(cap==0) {c.ret(uint32_t(out.size()));return;}
        if(int32_t(out.size())>cap) {SetError(c,122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(4)),out.data(),out.size());
        if(c.arg(7))Wr<int32_t>(c.arg(7),0);
        c.ret(uint32_t(out.size()));});
    CRT(str,"strnlen",[](Call& c){c.ret(strnlen(reinterpret_cast<const char*>(c.arg(0)),c.arg(1)));});
    CRT(str,"wcsnlen",[](Call& c){uint64_t n=0;while(n<c.arg(1)&&Rd<char16_t>(c.arg(0)+2*n))++n;c.ret(n);});
    CRT(str,"strncmp",[](Call& c){c.ret(uint32_t(std::strncmp(reinterpret_cast<const char*>(c.arg(0)),reinterpret_cast<const char*>(c.arg(1)),c.arg(2))));});
    CRT(str,"isdigit",[](Call& c){const int v=int(c.arg(0));c.ret(v>='0'&&v<='9'?4:0);});
    CRT(str,"isspace",[](Call& c){const int v=int(c.arg(0));c.ret((v==' '||(v>=9&&v<=13))?8:0);});
    CRT(str,"strncpy_s",[](Call& c){
        // (dest, size, src, count): copy min(count, strlen) bytes; _TRUNCATE (-1) truncates; errors return EINVAL/ERANGE
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2),count=c.arg(3);
        if(!d||!size) {c.ret(22);return;}
        if(!s) {Wr<char>(d,0);c.ret(22);return;}
        const uint64_t len=strnlen(reinterpret_cast<const char*>(s),count==~0ull?size:count);
        if(count==~0ull&&len>=size) {std::memcpy(reinterpret_cast<void*>(d),reinterpret_cast<const void*>(s),size-1);Wr<char>(d+size-1,0);c.ret(80);return;}
        if(len>=size) {Wr<char>(d,0);c.ret(34);return;}
        std::memcpy(reinterpret_cast<void*>(d),reinterpret_cast<const void*>(s),len);Wr<char>(d+len,0);c.ret(0);});
    CRT(str,"wcsncpy_s",[](Call& c){
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2),count=c.arg(3);
        if(!d||!size) {c.ret(22);return;}
        if(!s) {Wr<char16_t>(d,0);c.ret(22);return;}
        const uint64_t limit=count==~0ull?size:count;uint64_t len=0;while(len<limit&&Rd<char16_t>(s+2*len))++len;
        if(count==~0ull&&len>=size) {std::memcpy(reinterpret_cast<void*>(d),reinterpret_cast<const void*>(s),2*(size-1));Wr<char16_t>(d+2*(size-1),0);c.ret(80);return;}
        if(len>=size) {Wr<char16_t>(d,0);c.ret(34);return;}
        std::memcpy(reinterpret_cast<void*>(d),reinterpret_cast<const void*>(s),2*len);Wr<char16_t>(d+2*len,0);c.ret(0);});
    CRT(str,"wcsncpy",[](Call& c){
        const uint64_t d=c.arg(0),s=c.arg(1),n=c.arg(2);uint64_t i=0;
        for(;i<n&&Rd<char16_t>(s+2*i);++i)Wr<char16_t>(d+2*i,Rd<char16_t>(s+2*i));
        for(;i<n;++i)Wr<char16_t>(d+2*i,0);c.ret(d);});
    CRT(str,"strcat_s",[](Call& c){
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2);
        const uint64_t at=strnlen(reinterpret_cast<const char*>(d),size),len=std::strlen(reinterpret_cast<const char*>(s));
        if(at==size||at+len>=size) {if(d&&size)Wr<char>(d,0);c.ret(34);return;}
        std::memcpy(reinterpret_cast<void*>(d+at),reinterpret_cast<const void*>(s),len+1);c.ret(0);});
    CRT(str,"strncat_s",[](Call& c){
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2),count=c.arg(3);
        const uint64_t at=strnlen(reinterpret_cast<const char*>(d),size);
        uint64_t len=strnlen(reinterpret_cast<const char*>(s),count==~0ull?~0ull:count);
        if(at==size) {Wr<char>(d,0);c.ret(22);return;}
        if(at+len>=size) {
            if(count==~0ull) {len=size-1-at;std::memcpy(reinterpret_cast<void*>(d+at),reinterpret_cast<const void*>(s),len);Wr<char>(d+at+len,0);c.ret(80);return;}
            Wr<char>(d,0);c.ret(34);return;
        }
        std::memcpy(reinterpret_cast<void*>(d+at),reinterpret_cast<const void*>(s),len);Wr<char>(d+at+len,0);c.ret(0);});
    auto wlen=[](uint64_t p,uint64_t max){uint64_t n=0;while(n<max&&Rd<char16_t>(p+2*n))++n;return n;};
    CRT(str,"wcscat_s",[wlen](Call& c){
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2);
        const uint64_t at=wlen(d,size),len=wlen(s,~0ull);
        if(at==size||at+len>=size) {if(d&&size)Wr<char16_t>(d,0);c.ret(34);return;}
        std::memcpy(reinterpret_cast<void*>(d+2*at),reinterpret_cast<const void*>(s),2*(len+1));c.ret(0);});
    CRT(str,"wcsncat_s",[wlen](Call& c){
        const uint64_t d=c.arg(0),size=c.arg(1),s=c.arg(2),count=c.arg(3);
        const uint64_t at=wlen(d,size);uint64_t len=wlen(s,count==~0ull?~0ull:count);
        if(at==size) {Wr<char16_t>(d,0);c.ret(22);return;}
        if(at+len>=size) {
            if(count==~0ull) {len=size-1-at;std::memcpy(reinterpret_cast<void*>(d+2*at),reinterpret_cast<const void*>(s),2*len);Wr<char16_t>(d+2*(at+len),0);c.ret(80);return;}
            Wr<char16_t>(d,0);c.ret(34);return;
        }
        std::memcpy(reinterpret_cast<void*>(d+2*at),reinterpret_cast<const void*>(s),2*len);Wr<char16_t>(d+2*(at+len),0);c.ret(0);});
    CRT(vcr,"memchr",[](Call& c){c.ret(uint64_t(uintptr_t(std::memchr(reinterpret_cast<const void*>(c.arg(0)),int(c.arg(1)&0xff),c.arg(2)))));});
    CRT(vcr,"memcmp",[](Call& c){const int r=std::memcmp(reinterpret_cast<const void*>(c.arg(0)),reinterpret_cast<const void*>(c.arg(1)),c.arg(2));c.ret(uint32_t(r<0?-1:r>0?1:0));});
    CRT(vcr,"strchr",[](Call& c){c.ret(uint64_t(uintptr_t(std::strchr(reinterpret_cast<const char*>(c.arg(0)),int(c.arg(1)&0xff)))));});
    CRT(vcr,"strrchr",[](Call& c){c.ret(uint64_t(uintptr_t(std::strrchr(reinterpret_cast<const char*>(c.arg(0)),int(c.arg(1)&0xff)))));});
    CRT(vcr,"wcsstr",[](Call& c){
        const std::u16string h=WideAt(c.arg(0)),n=WideAt(c.arg(1));const size_t at=h.find(n);
        c.ret(at==std::u16string::npos?0:c.arg(0)+2*at);});
    CRT(conv,"atoi",[](Call& c){c.ret(uint32_t(std::atoi(reinterpret_cast<const char*>(c.arg(0)))));});
    CRT(conv,"atof",[](Call& c){c.retDouble(std::atof(reinterpret_cast<const char*>(c.arg(0))));});
    CRT(conv,"strtod",[](Call& c){char* e;const double v=std::strtod(reinterpret_cast<const char*>(c.arg(0)),&e);if(c.arg(1))Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(e)));c.retDouble(v);});
    CRT(conv,"strtoul",[](Call& c){char* e;const unsigned long v=std::strtoul(reinterpret_cast<const char*>(c.arg(0)),&e,int(c.arg(2)));if(c.arg(1))Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(e)));c.ret(uint32_t(v>0xffffffffull?0xffffffffull:v));});
    CRT(conv,"_strtoi64",[](Call& c){char* e;const long long v=std::strtoll(reinterpret_cast<const char*>(c.arg(0)),&e,int(c.arg(2)));if(c.arg(1))Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(e)));c.ret(uint64_t(v));});
    CRT(conv,"_strtoui64",[](Call& c){char* e;const unsigned long long v=std::strtoull(reinterpret_cast<const char*>(c.arg(0)),&e,int(c.arg(2)));if(c.arg(1))Wr<uint64_t>(c.arg(1),uint64_t(uintptr_t(e)));c.ret(v);});
    CRT(math,"roundf",[](Call& c){c.retFloat(std::round(c.argFloat(0)));});
    CRT(math,"round",[](Call& c){c.retDouble(std::round(c.argDouble(0)));});
    CRT(math,"sqrt",[](Call& c){c.retDouble(std::sqrt(c.argDouble(0)));});
    CRT(math,"fmaxf",[](Call& c){c.retFloat(std::fmax(c.argFloat(0),c.argFloat(1)));});

    CRT(stdio,"_set_fmode",[](Call& c){c.ret(0);});
    CRT(stdio,"__p__commode",[](Call& c){static uint64_t commode=0;static std::once_flag once;std::call_once(once,[]{commode=Alloc(4);});c.ret(commode);});
    CRT(runtime,"_configure_wide_argv",[](Call& c){
        // argv as the CRT parses the command line (Windows rules: quotes, backslashes before quotes)
        Crt& crt=TheCrt();std::lock_guard<std::mutex> l(crt.mutex);
        if(!crt.wargv.empty()) {c.ret(0);return;}
        const std::u16string& line=c.win.commandLine();
        std::u16string cur;bool quoted=false,any=false;size_t slashes=0;
        auto flush=[&]{crt.wargs.push_back(cur);cur.clear();any=false;};
        for(size_t i=0;i<line.size();++i) {
            const char16_t ch=line[i];
            if(ch==u'\\') {++slashes;continue;}
            if(ch==u'"') {
                cur.append(slashes/2,u'\\');
                if(slashes%2)cur+=u'"';else quoted=!quoted;
                slashes=0;any=true;continue;
            }
            cur.append(slashes,u'\\');slashes=0;
            if(!quoted&&(ch==u' '||ch==u'\t')) {if(any||!cur.empty())flush();continue;}
            cur+=ch;any=true;
        }
        cur.append(slashes,u'\\');
        if(any||!cur.empty())flush();
        for(auto& a:crt.wargs) {
            const uint64_t p=Alloc(2*(a.size()+1));
            for(size_t i=0;i<a.size();++i)Wr<char16_t>(p+2*i,a[i]);Wr<char16_t>(p+2*a.size(),0);
            crt.wargv.push_back(p);
        }
        crt.wargv.push_back(0);crt.argc=int32_t(crt.wargs.size());
        crt.wargvArray=Alloc(8*crt.wargv.size());
        for(size_t i=0;i<crt.wargv.size();++i)Wr<uint64_t>(crt.wargvArray+8*i,crt.wargv[i]);
        c.ret(0);});
    CRT(runtime,"__p___wargv",[](Call& c){
        Crt& crt=TheCrt();std::lock_guard<std::mutex> l(crt.mutex);
        if(!crt.wargvCell) {crt.wargvCell=Alloc(8);Wr<uint64_t>(crt.wargvCell,crt.wargvArray);}
        c.ret(crt.wargvCell);});
    CRT(runtime,"_initialize_wide_environment",[](Call& c){c.ret(0);});
    CRT(runtime,"_get_initial_wide_environment",[](Call& c){static uint64_t empty=0;static std::once_flag once;std::call_once(once,[]{empty=Alloc(8);});c.ret(empty);});
    CRT(runtime,"_errno",[](Call& c){thread_local uint64_t cell=0;if(!cell)cell=Alloc(4);c.ret(cell);});
    CRT(runtime,"_set_purecall_handler",[](Call& c){c.ret(0);});
    h["vcruntime140.dll!_set_purecall_handler"]=[](Call& c){c.ret(0);};
    CRT(runtime,"set_terminate",[](Call& c){c.ret(0);});
    CRT("api-ms-win-crt-locale-l1-1-0.dll","_configthreadlocale",[](Call& c){c.ret(2);});
    CRT("api-ms-win-crt-math-l1-1-0.dll","__setusermatherr",[](Call& c){(void)c;});
    // ---- stdio ----
    CRT(stdio,"__acrt_iob_func",[](Call& c){
        static uint64_t iob=0;static std::once_flag once;std::call_once(once,[]{iob=Alloc(3*0x58);});
        c.ret(iob+0x58*(c.arg(0)%3));});
    CRT(stdio,"setvbuf",[](Call& c){c.ret(0);});
    CRT(stdio,"fflush",[](Call& c){c.ret(0);});

    // ---- environment ----
    K("GetEnvironmentVariableW",[](Call& c){SetError(c,203);c.ret(0);});
    CRT("api-ms-win-crt-environment-l1-1-0.dll","getenv",[](Call& c){c.ret(0);});
    K("OutputDebugStringA",[](Call& c){std::fprintf(stderr,"[debug] %s",NarrowAt(c.arg(0)).c_str());});
    K("OutputDebugStringW",[](Call& c){std::fprintf(stderr,"[debug] %s",Utf8(WideAt(c.arg(0))).c_str());});
}
}  // namespace tse
