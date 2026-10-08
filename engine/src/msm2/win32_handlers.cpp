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
#include <pthread.h>
#include <sys/uio.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fcntl.h>
#include <map>
#include <set>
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
// SYSTEMTIME from 100 ns ticks since 1601 (UTC or local).
void SystemTime(uint64_t out,uint64_t fileTime,bool local) {
    const time_t t=time_t((fileTime-116444736000000000ull)/10000000ull);
    tm parts;if(local)localtime_r(&t,&parts);else gmtime_r(&t,&parts);
    const uint16_t v[8]={uint16_t(parts.tm_year+1900),uint16_t(parts.tm_mon+1),uint16_t(parts.tm_wday),uint16_t(parts.tm_mday),
        uint16_t(parts.tm_hour),uint16_t(parts.tm_min),uint16_t(parts.tm_sec),uint16_t((fileTime/10000)%1000)};
    for(int i=0;i<8;++i)Wr<uint16_t>(out+2*i,v[i]);
}
// Module heap memory (HeapAlloc, LocalAlloc): the platform's (deterministic in oracle runs).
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
void Free(uint64_t p) {if(p)heapOwner->hostFree(Rd<uint64_t>(p-8));}
// Heaps from HeapCreate (Wine's RtlCreateHeap: a 64 KiB-aligned region whose address is the handle) and the blocks
// each holds (HeapDestroy frees them); the process heap's blocks are not tracked.
struct Heaps {
    std::mutex mutex;
    std::map<uint64_t,std::set<uint64_t>> blocks;
};
Heaps& TheHeaps() {static Heaps h;return h;}
void Track(uint64_t heap,uint64_t p,bool add) {
    if(heap==Msm2Process::kProcessHeap||!p)return;
    Heaps& h=TheHeaps();
    std::lock_guard<std::mutex> lock(h.mutex);
    auto it=h.blocks.find(heap);
    if(it==h.blocks.end())throw std::runtime_error("MSM2 program: a heap call on heap "+std::to_string(heap)+", not a heap");
    if(add)it->second.insert(p);else it->second.erase(p);
}
}  // namespace
uint64_t Win32HeapAlloc(uint64_t bytes) {return Alloc(bytes);}
void Win32HeapFree(uint64_t p) {Free(p);}
namespace {
void SetError(Call& c,uint32_t e) {c.win.setLastError(e);}
}  // namespace

void BindWin32Heap(Msm2Win32& w) {heapOwner=&w;}
void RegisterWin32Handlers(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};

    // a DLL loaded as Windows code no longer gets thread attach/detach calls
    K("DisableThreadLibraryCalls",[](Call& c){
        Msm2Win32::PeModule* dll=c.win.peModuleAt(c.arg(0));
        if(!dll||dll->base!=c.arg(0)) {c.win.setLastError(6);c.ret(0);return;}
        dll->threadCalls=false;c.ret(1);});
    // ---- time ----
    // ntdll's _setjmp/_setjmpex(buffer, frame), which Wine's ucrtbase forwards setjmp to: MSVC's _JUMP_BUFFER (x64)
    // as Wine writes it: Frame, Rbx, Rsp (the caller's, after the return), Rbp, Rsi, Rdi, R12..R15, Rip (the return
    // address), MxCsr, FpCsr (Spare untouched), Xmm6..Xmm15; FpCsr is a Windows x64 thread's x87 control word 0x27f
    // (nothing translated changes it). Returns 0. longjmp (back into a translated setjmp) is not implemented: it stops.
    auto setjmp=[](Call& c){
        const uint64_t b=c.arg(0);
        Wr<uint64_t>(b,c.arg(1));Wr<uint64_t>(b+0x08,c.c.g[3]);Wr<uint64_t>(b+0x10,c.entryRsp+8);Wr<uint64_t>(b+0x18,c.c.g[5]);
        Wr<uint64_t>(b+0x20,c.c.g[6]);Wr<uint64_t>(b+0x28,c.c.g[7]);
        for(int r=12;r<16;++r)Wr<uint64_t>(b+0x30+8*uint64_t(r-12),c.c.g[r]);
        Wr<uint64_t>(b+0x50,Rd<uint64_t>(c.entryRsp));Wr<uint32_t>(b+0x58,simd::getcsr());Wr<uint16_t>(b+0x5c,0x27f);
        for(int r=6;r<16;++r)simd::storeu_ps(reinterpret_cast<float*>(b+0x60+16*uint64_t(r-6)),c.c.x[r]);
        c.ret(0);
    };
    h["ntdll.dll!_setjmp"]=setjmp;
    h["ntdll.dll!_setjmpex"]=setjmp;
    h["ntdll.dll!longjmp"]=[](Call& c){
        char b[128];std::snprintf(b,sizeof b,"longjmp(%#llx, %lld) from %llx",(unsigned long long)c.arg(0),(long long)c.arg(1),
                                  (unsigned long long)Rd<uint64_t>(c.entryRsp));
        Stop(b);};
    // RtlTimeToSecondsSince1970(time, seconds) as ntdll's: the unsigned seconds after 1970, FALSE past 32 bits (or before
    // 1970, which wraps)
    h["ntdll.dll!RtlTimeToSecondsSince1970"]=[](Call& c){
        const uint64_t t=Rd<uint64_t>(c.arg(0))/10000000ull-11644473600ull;
        if(t>0xffffffffull) {c.ret(0);return;}
        Wr<uint32_t>(c.arg(1),uint32_t(t));c.ret(1);};
    h["ntdll.dll!NtQuerySystemTime"]=[](Call& c){Wr<uint64_t>(c.arg(0),c.win.systemFileTime());c.ret(0);};
    K("GetSystemTimeAsFileTime",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.systemFileTime());});
    K("GetSystemTimePreciseAsFileTime",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.systemFileTime());});
    K("QueryPerformanceCounter",[](Call& c){Wr<uint64_t>(c.arg(0),c.win.performanceCounter());c.ret(1);});
    K("QueryPerformanceFrequency",[](Call& c){Wr<uint64_t>(c.arg(0),10000000);c.ret(1);});
    K("GetTickCount",[](Call& c){c.ret(uint32_t(c.win.performanceCounter()/10000));});
    K("GetTickCount64",[](Call& c){c.ret(c.win.performanceCounter()/10000);});
    K("GetSystemTime",[](Call& c){SystemTime(c.arg(0),c.win.systemFileTime(),false);});
    K("GetLocalTime",[](Call& c){SystemTime(c.arg(0),c.win.systemFileTime(),!c.win.process().deterministic());});
    // FileTimeToSystemTime(ft, st): kernelbase over ntdll RtlTimeToTimeFields (proleptic Gregorian from 1601-01-01, a
    // Monday); a negative time fails with ERROR_INVALID_PARAMETER
    K("FileTimeToSystemTime",[](Call& c){
        const int64_t t=Rd<int64_t>(c.arg(0));
        if(t<0) {SetError(c,87);c.ret(0);return;}
        const int64_t days=t/864000000000ll,rest=t%864000000000ll;
        // civil date from days since 1601-01-01 (Hinnant's civil_from_days, shifted to its 0000-03-01 era base)
        const int64_t z=days+584694;  // days from 0000-03-01
        const int64_t era=z/146097,doe=z-era*146097,yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
        const int64_t doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153,day=doy-(153*mp+2)/5+1,month=mp<10?mp+3:mp-9;
        const int64_t year=yoe+era*400+(month<=2);
        const uint16_t v[8]={uint16_t(year),uint16_t(month),uint16_t((days+1)%7),uint16_t(day),uint16_t(rest/36000000000ll),
                             uint16_t(rest/600000000ll%60),uint16_t(rest/10000000ll%60),uint16_t(rest/10000ll%1000)};
        for(int i=0;i<8;++i)Wr<uint16_t>(c.arg(1)+2*i,v[i]);
        c.ret(1);});
    K("SystemTimeToFileTime",[](Call& c){
        const uint64_t s=c.arg(0);
        tm parts{};parts.tm_year=Rd<uint16_t>(s)-1900;parts.tm_mon=Rd<uint16_t>(s+2)-1;parts.tm_mday=Rd<uint16_t>(s+6);
        parts.tm_hour=Rd<uint16_t>(s+8);parts.tm_min=Rd<uint16_t>(s+10);parts.tm_sec=Rd<uint16_t>(s+12);
        const int64_t t=int64_t(timegm(&parts));
        Wr<uint64_t>(c.arg(1),uint64_t(t)*10000000ull+Rd<uint16_t>(s+14)*10000ull+116444736000000000ull);c.ret(1);});
    // FileTimeToDosDateTime(ft, fatdate, fattime) as kernel32's: RtlTimeToTimeFields, before 1980
    // ERROR_INVALID_PARAMETER, either output null ERROR_INVALID_PARAMETER.
    K("FileTimeToDosDateTime",[](Call& c){
        if(!c.arg(1)||!c.arg(2)) {SetError(c,87);c.ret(0);return;}
        const int64_t t=Rd<int64_t>(c.arg(0));
        if(t<0)throw std::runtime_error("MSM2 program: FileTimeToDosDateTime of a negative time");
        const int64_t days=t/864000000000ll,rest=t%864000000000ll;
        const int64_t z=days+584694;
        const int64_t era=z/146097,doe=z-era*146097,yoe=(doe-doe/1460+doe/36524-doe/146096)/365;
        const int64_t doy=doe-(365*yoe+yoe/4-yoe/100),mp=(5*doy+2)/153,day=doy-(153*mp+2)/5+1,month=mp<10?mp+3:mp-9;
        const int64_t year=yoe+era*400+(month<=2);
        if(year<1980) {SetError(c,87);c.ret(0);return;}
        const int64_t hour=rest/36000000000ll,minute=rest/600000000ll%60,second=rest/10000000ll%60;
        Wr<uint16_t>(c.arg(2),uint16_t((hour<<11)+(minute<<5)+second/2));
        Wr<uint16_t>(c.arg(1),uint16_t(((year-1980)<<9)+(month<<5)+day));
        c.ret(1);});
    K("Sleep",[](Call& c){const uint32_t ms=uint32_t(c.arg(0));if(ms)std::this_thread::sleep_for(std::chrono::milliseconds(ms));else std::this_thread::yield();});
    K("SleepEx",[](Call& c){const uint32_t ms=uint32_t(c.arg(0));if(ms)std::this_thread::sleep_for(std::chrono::milliseconds(ms));else std::this_thread::yield();c.ret(0);});

    // ---- process and threads ----
    // RaiseException(code, flags, count, args). Wine's dispatch for MS_VC_EXCEPTION 0x406D1388 with info[0] 0x1000
    // names the thread (info[2]: -1 or this thread; the host thread's name, 15 bytes), then runs the handlers:
    // none vectored (the crash reporter's are not installed), then the caller's frame. Only that frame is handled: a
    // __C_specific_handler scope covering the call whose filter is a constant, either the scope's own value or an
    // MSVC filter funclet that only returns a constant (40 55 48 83 ec 20 48 8b ea b8 imm32 48 83 c4 20 5d c3).
    // EXCEPTION_EXECUTE_HANDLER (1) with the target where the call returns to (directly or past a "jmp +0"): the
    // unwind to it is the call's return. EXCEPTION_CONTINUE_EXECUTION (-1): Wine continues the context captured in
    // RtlRaiseException, i.e. RaiseException returns. Any other exception, filter or frame stops.
    K("RaiseException",[](Call& c){
        const uint32_t code=uint32_t(c.arg(0)),count=uint32_t(c.arg(2));
        const uint64_t info=c.arg(3);
        char what[96];
        if(code!=0x406D1388u) {std::snprintf(what,sizeof what,"RaiseException %#x (SEH dispatch)",code);throw std::runtime_error(std::string("MSM2 program: ")+what);}
        if(count>=3&&Rd<uint64_t>(info)==0x1000) {
            // set_native_thread_name(tid, name): the host thread's comm (a thread id is its host tid; an unknown
            // one is skipped, as NtOpenThread fails)
            const uint32_t tid=uint32_t(Rd<uint64_t>(info+16));
            std::string name;for(uint64_t p=Rd<uint64_t>(info+8);Rd<char>(p)&&name.size()<15;++p)name+=Rd<char>(p);
            if(tid==0xffffffffu||tid==c.win.threadId())pthread_setname_np(pthread_self(),name.c_str());
            else if(FILE* f=std::fopen(("/proc/self/task/"+std::to_string(tid)+"/comm").c_str(),"w")) {
                std::fputs(name.c_str(),f);std::fclose(f);
            }
        }
        const uint8_t* m=c.win.image().base();
        const uint64_t base=uint64_t(uintptr_t(m));
        const uint32_t ret=uint32_t(Rd<uint64_t>(c.entryRsp)-c.win.moduleBase());
        const uint32_t nt=Rd<uint32_t>(base+0x3c),pdata=Rd<uint32_t>(base+nt+24+112+24),psize=Rd<uint32_t>(base+nt+24+112+28);
        for(uint32_t f=pdata;f<pdata+psize;f+=12) {
            if(ret<Rd<uint32_t>(base+f)||ret>=Rd<uint32_t>(base+f+4))continue;
            const uint32_t unwind=Rd<uint32_t>(base+f+8);
            const uint8_t flags=uint8_t(Rd<uint8_t>(base+unwind)>>3),codes=Rd<uint8_t>(base+unwind+2);
            const uint32_t handler=unwind+4+2*((codes+1u)&~1u);
            if(!(flags&1)||Rd<uint32_t>(base+handler)!=0x506fc3bu)break;  // __C_specific_handler's import thunk
            const uint32_t scopes=Rd<uint32_t>(base+handler+4);
            for(uint32_t i=0;i<scopes;++i) {
                const uint64_t sc=base+handler+8+16*i;
                if(ret<Rd<uint32_t>(sc)||ret>=Rd<uint32_t>(sc+4))continue;
                const uint32_t target=Rd<uint32_t>(sc+12);
                const bool resumes=target==ret||(Rd<uint16_t>(base+ret)==0x00eb&&target==ret+2);
                uint32_t filter=Rd<uint32_t>(sc+8);
                if(filter>1) {
                    static const uint8_t kHead[]={0x40,0x55,0x48,0x83,0xec,0x20,0x48,0x8b,0xea,0xb8},
                                         kTail[]={0x48,0x83,0xc4,0x20,0x5d,0xc3};
                    const uint8_t* fn=m+filter;
                    if(std::memcmp(fn,kHead,sizeof kHead)||std::memcmp(fn+14,kTail,sizeof kTail))break;
                    filter=Rd<uint32_t>(base+filter+10);
                }
                if(filter==1&&resumes)return;
                if(filter==0xffffffffu)return;
                break;
            }
            break;
        }
        std::snprintf(what,sizeof what,"RaiseException %#x from %#x outside a resuming __except",code,ret);
        throw std::runtime_error(std::string("MSM2 program: ")+what);});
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
    // the exe's path, or a DLL loaded as Windows code in the system directory (Wine's builtins live there)
    auto pathOf=[](Call& c,uint64_t module)->std::string {
        if(!module||module==c.win.moduleBase())return c.win.modulePath();
        Msm2Win32::PeModule* dll=c.win.peModuleAt(module);
        if(!dll||dll->base!=module)Stop("the file name of a module the program has not loaded");
        return "C:\\windows\\system32\\"+dll->name;
    };
    auto modulePath=[pathOf](Call& c)->std::string {return pathOf(c,c.arg(0));};
    K("GetModuleFileNameW",[modulePath](Call& c){
        const std::string name=modulePath(c);const std::u16string path(name.begin(),name.end());
        const uint32_t size=uint32_t(c.arg(2));
        const uint32_t n=uint32_t(std::min<size_t>(path.size(),size?size-1:0));
        for(uint32_t i=0;i<n;++i)Wr<char16_t>(c.arg(1)+2*i,path[i]);
        if(size)Wr<char16_t>(c.arg(1)+2*n,0);
        if(path.size()>=size)SetError(c,122);
        c.ret(n);});
    K("GetModuleFileNameA",[modulePath](Call& c){
        const std::string path=modulePath(c);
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
    // K32GetModuleBaseNameA/W(process, module, buffer, size): the module's file name (Wine: the loader's BaseDllName,
    // truncated to the buffer with its NUL), the number of characters copied
    auto baseName=[pathOf](Call& c)->std::string {
        if(c.arg(0)!=~0ull)Stop("K32GetModuleBaseName of another process");
        const std::string path=pathOf(c,c.arg(1));
        return path.substr(path.find_last_of('\\')+1);
    };
    K("K32GetModuleBaseNameA",[baseName](Call& c){
        const std::string name=baseName(c);const uint32_t size=uint32_t(c.arg(3));
        if(!size) {SetError(c,122);c.ret(0);return;}
        const uint32_t n=uint32_t(std::min<size_t>(name.size(),size-1));
        for(uint32_t i=0;i<n;++i)Wr<char>(c.arg(2)+i,name[i]);
        Wr<char>(c.arg(2)+n,0);c.ret(n);});
    K("K32GetModuleBaseNameW",[baseName](Call& c){
        const std::string name=baseName(c);const uint32_t size=uint32_t(c.arg(3));
        if(!size) {SetError(c,122);c.ret(0);return;}
        const uint32_t n=uint32_t(std::min<size_t>(name.size(),size-1));
        for(uint32_t i=0;i<n;++i)Wr<char16_t>(c.arg(2)+2*i,char16_t(uint8_t(name[i])));
        Wr<char16_t>(c.arg(2)+2*n,0);c.ret(n);});
    K("GetCommandLineA",[](Call& c){  // the command line in the ANSI code page (ASCII here)
        static uint64_t line=0;static std::once_flag once;
        std::call_once(once,[&]{const auto& s=c.win.commandLine();line=c.win.hostAlloc(s.size()+1);
            for(size_t i=0;i<s.size();++i) {if(s[i]>=0x80)Stop("a non-ASCII command line");Wr<char>(line+i,char(s[i]));}
            Wr<char>(line+s.size(),0);});
        c.ret(line);});
    // FILE_TYPE_DISK for the platform's files; anything else (the absent standard handles) is not a handle
    K("GetFileType",[](Call& c){
        auto o=c.win.objects().get(c.arg(0));
        if(!o) {SetError(c,6);c.ret(0);return;}
        if(o->kind!=Kind::File)Stop("GetFileType of a handle that is no file");
        SetError(c,0);c.ret(1);});
    // IsBadStringPtrA/W(string, max): whether reading the string (to its NUL, at most max characters) faults; a
    // read of this process's own memory that reports EFAULT where Windows' would fault
    auto badString=[](uint64_t p,uint64_t max,uint64_t unit)->bool {
        if(!p)return max!=0;
        for(uint64_t i=0;i<max;++i) {
            uint16_t ch=0;
            iovec local{&ch,unit},remote{reinterpret_cast<void*>(p+i*unit),unit};
            if(process_vm_readv(getpid(),&local,1,&remote,1,0)!=ssize_t(unit))return true;
            if(!ch)return false;
        }
        return false;
    };
    K("IsBadStringPtrA",[badString](Call& c){c.ret(badString(c.arg(0),c.arg(1),1));});
    K("IsBadStringPtrW",[badString](Call& c){c.ret(badString(c.arg(0),c.arg(1),2));});
    // DuplicateHandle(source process, handle, target process, out*, access, inherit, options): within this process
    // (the pseudo handle -1), a new handle to the same object; DUPLICATE_CLOSE_SOURCE (1) closes the source
    K("DuplicateHandle",[](Call& c){
        if(c.arg(0)!=~0ull||c.arg(2)!=~0ull)Stop("DuplicateHandle across processes");
        if(c.arg(1)>=~3ull)Stop("DuplicateHandle of a pseudo handle");
        const uint64_t d=c.win.objects().duplicate(c.arg(1));
        if(!d) {SetError(c,6);c.ret(0);return;}
        if(c.arg(3))Wr<uint64_t>(c.arg(3),d);
        if(Rd<uint32_t>(c.entryRsp+8+8*6)&1)c.win.objects().close(c.arg(1));
        c.ret(1);});
    K("GetStartupInfoW",[](Call& c){
        const uint64_t p=c.arg(0);std::memset(reinterpret_cast<void*>(p),0,0x68);Wr<uint32_t>(p,0x68);});
    // console control handlers: the process has no console; the handler list is kept and never called (no Ctrl+C)
    K("SetConsoleCtrlHandler",[](Call& c){c.ret(1);});
    K("GetStartupInfoA",[](Call& c){
        const uint64_t p=c.arg(0);std::memset(reinterpret_cast<void*>(p),0,0x68);Wr<uint32_t>(p,0x68);});
    K("CreateThread",[](Call& c){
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
    // GetExitCodeProcess as Wine's (NtQueryInformationProcess ProcessBasicInformation): the current process (-1) is
    // STILL_ACTIVE; the program opens no other process, so any other handle is invalid (ERROR_INVALID_HANDLE), as for
    // 2af7800's unset helper-process handle bd54308.
    K("GetExitCodeProcess",[](Call& c){
        if(c.arg(0)==~0ull) {Wr<uint32_t>(c.arg(1),0x103);c.ret(1);return;}
        if(c.win.objects().get(c.arg(0)))Stop("GetExitCodeProcess of a handle that is not a process");
        SetError(c,6);c.ret(0);});
    K("GetThreadId",[](Call& c){
        if(c.arg(0)==~1ull) {c.ret(c.win.threadId());return;}
        auto o=c.win.objects().get(c.arg(0));c.ret(o?o->threadId:0);});
    K("SetThreadDescription",[](Call& c){c.ret(0);});
    // SetThreadPriority / GetThreadPriority: the server's thread priority (THREAD_PRIORITY_NORMAL 0 at start;
    // -2..2, IDLE -15 and TIME_CRITICAL 15 accepted for the normal priority class, else ERROR_INVALID_PARAMETER).
    // The host's scheduling is not changed.
    static std::mutex priorityMutex;static std::map<uint32_t,int32_t> priorities;
    auto threadOf=[](Call& c,uint64_t h)->uint32_t {
        if(h==~1ull)return c.win.threadId();
        auto o=c.win.objects().get(h);
        if(!o||o->kind!=Win32Objects::Object::Kind::Thread)return 0;
        return o->threadId;
    };
    K("SetThreadPriority",[threadOf](Call& c){
        const int32_t p=int32_t(c.arg(1));
        const uint32_t tid=threadOf(c,c.arg(0));
        if(!tid) {c.win.setLastError(6);c.ret(0);return;}
        if((p<-2||p>2)&&p!=-15&&p!=15) {c.win.setLastError(87);c.ret(0);return;}
        std::lock_guard<std::mutex> l(priorityMutex);priorities[tid]=p;c.ret(1);});
    K("GetThreadPriority",[threadOf](Call& c){
        const uint32_t tid=threadOf(c,c.arg(0));
        if(!tid) {c.win.setLastError(6);c.ret(0x7fffffffu);return;}  // THREAD_PRIORITY_ERROR_RETURN
        std::lock_guard<std::mutex> l(priorityMutex);auto it=priorities.find(tid);c.ret(uint32_t(it==priorities.end()?0:it->second));});
    K("SetThreadAffinityMask",[](Call& c){c.ret(~0ull>>(64-std::thread::hardware_concurrency()));});
    K("SetThreadIdealProcessor",[](Call& c){c.ret(0);});

    // ---- synchronization ----
    // Critical sections as Wine's ntdll keeps them (RTL_CRITICAL_SECTION {DebugInfo, LockCount, RecursionCount,
    // OwningThread, LockSemaphore, SpinCount}; RTL_CRITICAL_SECTION_DEBUG {Type, CreatorBackTraceIndex,
    // CriticalSection, ProcessLocksList, EntryCount, ContentionCount, Spare[1]}), the waiting itself the platform's
    // lock for that address (PlatformSync). RtlInitializeCriticalSectionEx makes debug info only with
    // RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO, else DebugInfo is the marker -1; InitializeCriticalSection(AndSpinCount)
    // pass crit_sect_default_flags(), 0 for the Windows 10 the prefix reports. A section is usable without
    // InitializeCriticalSection when its memory holds the initial state (Wine's builtin DLLs define static ones
    // {&debug, -1, 0, 0, 0, 0}): its first use makes the platform's lock.
    auto initialize=[](Call& c,uint64_t cs,uint32_t spin,uint32_t flags) {
        if(!(flags&0x10000000))Wr<uint64_t>(cs,~0ull);  // no RTL_CRITICAL_SECTION_FLAG_FORCE_DEBUG_INFO: the marker
        else {
            const uint64_t debug=Alloc(48);
            Wr<uint16_t>(debug,0);Wr<uint16_t>(debug+2,0);Wr<uint64_t>(debug+8,cs);
            Wr<uint64_t>(debug+16,debug+16);Wr<uint64_t>(debug+24,debug+16);
            Wr<uint32_t>(debug+32,0);Wr<uint32_t>(debug+36,0);Wr<uint64_t>(debug+40,0);
            Wr<uint64_t>(cs,debug);
        }
        Wr<int32_t>(cs+8,-1);Wr<int32_t>(cs+12,0);Wr<uint64_t>(cs+16,0);Wr<uint64_t>(cs+24,0);
        Wr<uint64_t>(cs+32,HostProcessorCount()<=1?0:(spin&~0x80000000u));
        // Wine's RtlInitializeCriticalSectionEx overwrites a section whatever it held (memory reused without
        // DeleteCriticalSection, e.g. an object freed and another made at its address): a fresh lock replaces ours
        if(c.win.sync().initialized(reinterpret_cast<void*>(cs)))c.win.sync().destroy(reinterpret_cast<void*>(cs));
        if(c.win.sync().initialize(reinterpret_cast<void*>(cs),spin))Stop("a critical section's lock");
    };
    K("InitializeCriticalSection",[initialize](Call& c){initialize(c,c.arg(0),0,0);});
    K("InitializeCriticalSectionAndSpinCount",[initialize](Call& c){initialize(c,c.arg(0),uint32_t(c.arg(1)),0);c.ret(1);});
    K("InitializeCriticalSectionEx",[initialize](Call& c){initialize(c,c.arg(0),uint32_t(c.arg(1)),uint32_t(c.arg(2)));c.ret(1);});
    K("DeleteCriticalSection",[](Call& c){
        const uint64_t cs=c.arg(0);
        Wr<int32_t>(cs+8,-1);Wr<int32_t>(cs+12,0);Wr<uint64_t>(cs+16,0);
        const uint64_t debug=Rd<uint64_t>(cs);
        if(!debug||debug==~0ull)Wr<uint64_t>(cs,0);
        else if(!Rd<uint64_t>(debug+40)) {Free(debug);Wr<uint64_t>(cs,0);}  // only its own debug info
        Wr<uint64_t>(cs+24,0);
        c.win.sync().destroy(reinterpret_cast<void*>(cs));});
    auto section=[](Call& c)->uint64_t {
        const uint64_t cs=c.arg(0);
        if(!c.win.sync().initialized(reinterpret_cast<void*>(cs))) {
            if(Rd<int32_t>(cs+8)!=-1||Rd<int32_t>(cs+12)!=0||Rd<uint64_t>(cs+16)!=0)Stop("a critical section used before its initialization");
            if(c.win.sync().initialize(reinterpret_cast<void*>(cs),uint32_t(Rd<uint64_t>(cs+32))))Stop("a static critical section's lock");
        }
        return cs;
    };
    auto lockCount=[](uint64_t cs){return reinterpret_cast<int32_t*>(cs+8);};
    K("EnterCriticalSection",[section,lockCount](Call& c){
        const uint64_t cs=section(c);const uint64_t self=c.win.threadId();
        if(__atomic_add_fetch(lockCount(cs),1,__ATOMIC_SEQ_CST)&&Rd<uint64_t>(cs+16)==self) {
            c.win.sync().lock(reinterpret_cast<void*>(cs));
            Wr<int32_t>(cs+12,Rd<int32_t>(cs+12)+1);return;
        }
        c.win.sync().lock(reinterpret_cast<void*>(cs));
        Wr<uint64_t>(cs+16,self);Wr<int32_t>(cs+12,1);});
    K("LeaveCriticalSection",[section,lockCount](Call& c){
        const uint64_t cs=section(c);
        const int32_t recursion=Rd<int32_t>(cs+12)-1;
        Wr<int32_t>(cs+12,recursion);
        if(recursion>0)__atomic_sub_fetch(lockCount(cs),1,__ATOMIC_SEQ_CST);
        else {Wr<uint64_t>(cs+16,0);__atomic_sub_fetch(lockCount(cs),1,__ATOMIC_SEQ_CST);}
        c.win.sync().unlock(reinterpret_cast<void*>(cs));});
    K("TryEnterCriticalSection",[section,lockCount](Call& c){
        const uint64_t cs=section(c);const uint64_t self=c.win.threadId();
        int32_t expected=-1;
        if(Rd<uint64_t>(cs+16)==self) {
            c.win.sync().lock(reinterpret_cast<void*>(cs));
            __atomic_add_fetch(lockCount(cs),1,__ATOMIC_SEQ_CST);Wr<int32_t>(cs+12,Rd<int32_t>(cs+12)+1);c.ret(1);return;
        }
        // Wine's RtlTryEnterCriticalSection: free only when LockCount goes from -1 to 0. The host lock follows the
        // count: a previous owner has already counted itself out (LeaveCriticalSection) and is about to release it,
        // and an EnterCriticalSection that counts itself in after this waits for it.
        if(!__atomic_compare_exchange_n(lockCount(cs),&expected,0,false,__ATOMIC_SEQ_CST,__ATOMIC_SEQ_CST)) {c.ret(0);return;}
        c.win.sync().lock(reinterpret_cast<void*>(cs));
        Wr<uint64_t>(cs+16,self);Wr<int32_t>(cs+12,1);c.ret(1);});
    K("InitializeConditionVariable",[](Call& c){Wr<uint64_t>(c.arg(0),0);});
    // A condition variable's sleepers wait with a critical section (the platform sync) or an SRW lock
    // (SleepConditionVariableSRW): a wake reaches both kinds.
    K("WakeConditionVariable",[](Call& c){
        c.win.sync().wake(reinterpret_cast<void*>(c.arg(0)));Win32WakeSrwCondition(c.arg(0),false);});
    K("WakeAllConditionVariable",[](Call& c){
        c.win.sync().wakeAll(reinterpret_cast<void*>(c.arg(0)));Win32WakeSrwCondition(c.arg(0),true);});
    // Wine's RtlSleepConditionVariableCS: leave the section (one level), wait, enter it again (its memory with it)
    K("SleepConditionVariableCS",[](Call& c){
        const uint64_t cs=c.arg(1);const uint64_t self=c.win.threadId();
        auto* lockCount=reinterpret_cast<int32_t*>(cs+8);
        const int32_t recursion=Rd<int32_t>(cs+12)-1;
        Wr<int32_t>(cs+12,recursion);
        if(!recursion)Wr<uint64_t>(cs+16,0);
        __atomic_sub_fetch(lockCount,1,__ATOMIC_SEQ_CST);
        const bool ok=c.win.sync().sleep(reinterpret_cast<void*>(c.arg(0)),reinterpret_cast<void*>(cs),uint32_t(c.arg(2)));
        __atomic_add_fetch(lockCount,1,__ATOMIC_SEQ_CST);
        Wr<uint64_t>(cs+16,self);Wr<int32_t>(cs+12,recursion+1);
        if(!ok)SetError(c,1460);c.ret(ok);});
    // Named objects live in the process (one MSM2 process per host process): a second create of a name opens the
    // first object, last error ERROR_ALREADY_EXISTS (183); a new object sets last error 0 (Wine's CreateMutexExW
    // and the others set RtlNtStatusToDosError(STATUS_SUCCESS)).
    auto create=[](Call& c,Win32Objects::Object o,const std::u16string& name) {
        if(name.empty()) {c.ret(c.win.objects().add(std::move(o)));return;}
        bool existed=false;
        c.ret(c.win.objects().addNamed(name,std::move(o),existed));
        SetError(c,existed?183:0);
    };
    auto ansi=[](uint64_t p){std::u16string s;if(!p)return s;for(char ch;(ch=Rd<char>(p))!=0;++p)s+=char16_t(uint8_t(ch));return s;};
    K("CreateEventW",[create](Call& c){
        Win32Objects::Object o{Kind::Event};o.manual=c.arg(1)!=0;o.signaled=c.arg(2)!=0;create(c,o,WideAt(c.arg(3)));});
    K("CreateEventA",[create,ansi](Call& c){
        Win32Objects::Object o{Kind::Event};o.manual=c.arg(1)!=0;o.signaled=c.arg(2)!=0;create(c,o,ansi(c.arg(3)));});
    K("CreateSemaphoreW",[create](Call& c){
        Win32Objects::Object o{Kind::Semaphore};o.count=int32_t(c.arg(1));o.maximum=int32_t(c.arg(2));
        create(c,o,WideAt(c.arg(3)));});
    K("CreateMutexW",[create](Call& c){
        Win32Objects::Object o{Kind::Mutex};
        if(c.arg(1)) {o.owner=c.win.threadId();o.recursion=1;}
        create(c,o,WideAt(c.arg(2)));});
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
    // alertable: no APC is ever queued on this platform (QueueUserAPC and the completion-routine I/O calls have no
    // handler), so an alertable wait ends as the plain wait does (never WAIT_IO_COMPLETION)
    K("WaitForMultipleObjectsEx",[](Call& c){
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
        const uint64_t p=Alloc(c.arg(2));if(p&&(c.arg(1)&8))std::memset(reinterpret_cast<void*>(p),0,c.arg(2));
        Track(c.arg(0),p,true);c.ret(p);});
    // HeapCreate(options, initial, maximum): a growable heap (maximum 0) of the platform's blocks
    K("HeapCreate",[](Call& c){
        if(c.arg(2))Stop("HeapCreate with a maximum size");
        const uint64_t heap=c.win.hostAlloc(0x10000,0x10000);
        {Heaps& h=TheHeaps();std::lock_guard<std::mutex> lock(h.mutex);h.blocks[heap];}
        c.ret(heap);});
    K("HeapDestroy",[](Call& c){
        const uint64_t heap=c.arg(0);
        std::set<uint64_t> blocks;
        {
            Heaps& h=TheHeaps();std::lock_guard<std::mutex> lock(h.mutex);
            auto it=h.blocks.find(heap);
            if(it==h.blocks.end()) {SetError(c,6);c.ret(0);return;}
            blocks=std::move(it->second);h.blocks.erase(it);
        }
        for(uint64_t p:blocks)Free(p);
        c.win.hostFree(heap);c.ret(1);});
    // HeapSize / HeapReAlloc on the platform's blocks (size at -16): a new block, the old bytes copied, the old freed
    // (HEAP_ZERO_MEMORY 8 zeroes what grows; HEAP_REALLOC_IN_PLACE_ONLY 0x10 cannot move: fails unless it shrinks)
    K("HeapSize",[](Call& c){c.ret(c.arg(2)?Rd<uint64_t>(c.arg(2)-16):~0ull);});
    K("HeapReAlloc",[](Call& c){
        const uint32_t flags=uint32_t(c.arg(1));const uint64_t old=c.arg(2),bytes=c.arg(3);
        if(!old) {SetError(c,87);c.ret(0);return;}
        const uint64_t had=Rd<uint64_t>(old-16);
        if(flags&0x10) {
            if(bytes>had) {SetError(c,8);c.ret(0);return;}
            Wr<uint64_t>(old-16,bytes);c.ret(old);return;
        }
        const uint64_t p=Alloc(bytes);
        if(!p) {SetError(c,8);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(p),reinterpret_cast<const void*>(old),std::min(had,bytes));
        if((flags&8)&&bytes>had)std::memset(reinterpret_cast<void*>(p+had),0,bytes-had);
        Track(c.arg(0),old,false);Track(c.arg(0),p,true);
        Free(old);c.ret(p);});
    K("HeapFree",[](Call& c){Track(c.arg(0),c.arg(2),false);Free(c.arg(2));c.ret(1);});
    K("LocalAlloc",[](Call& c){const uint64_t p=Alloc(c.arg(1));if(p&&(c.arg(0)&0x40))std::memset(reinterpret_cast<void*>(p),0,c.arg(1));c.ret(p);});
    K("LocalFree",[](Call& c){Free(c.arg(0));c.ret(0);});

    K("SetUnhandledExceptionFilter",[](Call& c){c.ret(0);});
    K("SetErrorMode",[](Call& c){c.ret(0);});
    K("GetErrorMode",[](Call& c){c.ret(0);});

    // ---- environment ----
    K("OutputDebugStringA",[](Call& c){std::fprintf(stderr,"[debug] %s",NarrowAt(c.arg(0)).c_str());});
    K("OutputDebugStringW",[](Call& c){std::fprintf(stderr,"[debug] %s",Utf8(WideAt(c.arg(0))).c_str());});
}
}  // namespace tse
