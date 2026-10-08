// System, synchronization extras, MSVC runtime and COM/shell imports of the MSM2 program platform.
#include "win32.h"
#include "../game/msm2_host_cpu.h"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <shared_mutex>
#include <stdexcept>
#include <thread>
#include <sys/stat.h>
#include <unistd.h>

namespace tse {
namespace {
void Write32(uint8_t* p,uint32_t v) {std::memcpy(p,&v,4);}
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
template<class T> void Wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
[[noreturn]] void Stop(const std::string& what) {throw std::runtime_error("MSM2 program: "+what);}
void WriteWide(uint64_t p,const std::u16string& s) {for(size_t i=0;i<s.size();++i)Wr<char16_t>(p+2*i,s[i]);Wr<char16_t>(p+2*s.size(),0);}
// SRW locks by address; their condition variables by address.
struct SrwTable {
    std::mutex mutex;
    std::map<uint64_t,std::unique_ptr<std::shared_mutex>> locks;
    std::shared_mutex& at(uint64_t a) {
        std::lock_guard<std::mutex> l(mutex);
        auto& p=locks[a];if(!p)p=std::make_unique<std::shared_mutex>();
        return *p;
    }
};
SrwTable& Srw() {static SrwTable t;return t;}
struct CondTable {
    std::mutex mutex;
    std::map<uint64_t,std::unique_ptr<std::condition_variable_any>> conds;
    std::condition_variable_any& at(uint64_t a) {
        std::lock_guard<std::mutex> l(mutex);
        auto& p=conds[a];if(!p)p=std::make_unique<std::condition_variable_any>();
        return *p;
    }
};
CondTable& SrwConds() {static CondTable t;return t;}
// WaitOnAddress / WakeByAddress: one condition for every address
std::mutex addressMutex;
std::condition_variable addressChanged;
// InitOnce by address: 0 not started, 1 in progress, 2 done
std::mutex onceMutex;
std::condition_variable onceChanged;
std::map<uint64_t,int> onceState;
// FLS: indexes and per-thread values
std::mutex flsMutex;
uint32_t flsNext=0;
thread_local std::map<uint32_t,uint64_t> flsValues;
}  // namespace

void Win32WakeSrwCondition(uint64_t condition,bool all) {
    auto& cond=SrwConds().at(condition);
    if(all)cond.notify_all();else cond.notify_one();
}
uint32_t Win32CoInitializeEx() {thread_local int count=0;return count++?1:0;}

void RegisterWin32System(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    // K32GetProcessMemoryInfo(GetCurrentProcess(), counters, cb): kernelbase GetProcessMemoryInfo over ntdll's
    // ProcessVmCounters for this process, fill_vm_counters on /proc/self/status (VmHWM, VmRSS, RssAnon + VmSwap as the
    // page file usage and its peak); the fault count and pool quotas stay 0.
    K("K32GetProcessMemoryInfo",[](Win32Call& c){
        if(c.arg(0)!=~0ull)Stop("K32GetProcessMemoryInfo of another process");
        if(uint32_t(c.arg(2))<72) {c.win.setLastError(122);c.ret(0);return;}
        uint64_t peak=0,rss=0,pagefile=0;
        FILE* f=std::fopen("/proc/self/status","r");
        if(!f)Stop("/proc/self/status");
        char line[256];unsigned long v;
        while(std::fgets(line,sizeof line,f)) {
            if(std::sscanf(line,"VmHWM: %lu",&v)==1)peak=v*1024ull;
            else if(std::sscanf(line,"VmRSS: %lu",&v)==1)rss=v*1024ull;
            else if(std::sscanf(line,"RssAnon: %lu",&v)==1)pagefile+=v*1024ull;
            else if(std::sscanf(line,"VmSwap: %lu",&v)==1)pagefile+=v*1024ull;
        }
        std::fclose(f);
        const uint64_t pmc=c.arg(1);
        std::memset(reinterpret_cast<void*>(pmc),0,72);
        Wr<uint32_t>(pmc,72);Wr<uint64_t>(pmc+8,peak);Wr<uint64_t>(pmc+16,rss);Wr<uint64_t>(pmc+56,pagefile);Wr<uint64_t>(pmc+64,pagefile);
        c.ret(1);});
    // SetThreadExecutionState: ntdll's NtSetThreadExecutionState stub: the previous state (process-wide, starting
    // ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED | ES_USER_PRESENT); the new one is kept unless the current one is
    // continuous and the new one is not.
    K("SetThreadExecutionState",[](Win32Call& c){
        static std::atomic<uint32_t> current{0x7};
        const uint32_t next=uint32_t(c.arg(0));
        uint32_t old=current.load();
        while((!(old&0x80000000u)||(next&0x80000000u))&&!current.compare_exchange_weak(old,next)) {}
        c.ret(old);});
    auto D=[&](const char* dll,const char* name,Win32Handler f) {h[std::string(dll)+"!"+name]=std::move(f);};
    // ---- version and machine ----
    K("GetVersionExW",[](Win32Call& c){
        // the manifest declares Windows 10 support: Proton's win10, 10.0.19045
        const uint64_t p=c.arg(0);const uint32_t size=Rd<uint32_t>(p);
        Wr<uint32_t>(p+4,10);Wr<uint32_t>(p+8,0);Wr<uint32_t>(p+12,19045);Wr<uint32_t>(p+16,2);
        Wr<char16_t>(p+20,0);
        if(size>=0x11c) {Wr<uint16_t>(p+276,0);Wr<uint16_t>(p+278,0);Wr<uint16_t>(p+280,0x100);Wr<uint8_t>(p+282,1);Wr<uint8_t>(p+283,0);}
        c.ret(1);});
    // VerSetConditionMask / VerifyVersionInfoW as Wine's ntdll (RtlVerifyVersionInfo) over the version above:
    // 10.0.19045, platform 2, service pack 0.0, suite 0x100, product type 1.
    // timeBeginPeriod/timeEndPeriod(period) as Wine's winmm: 0, or TIMERR_NOCANDO (97) outside 1..65535.
    D("winmm.dll","timeBeginPeriod",[](Win32Call& c){const uint32_t p=uint32_t(c.arg(0));c.ret(p<1||p>65535?97:0);});
    D("winmm.dll","timeEndPeriod",[](Win32Call& c){const uint32_t p=uint32_t(c.arg(0));c.ret(p<1||p>65535?97:0);});
    // timeGetDevCaps(TIMECAPS*, size): periods 1..65535, or TIMERR_NOCANDO for a short or null buffer.
    D("winmm.dll","timeGetDevCaps",[](Win32Call& c){
        if(uint32_t(c.arg(1))<8||!c.arg(0)) {c.ret(97);return;}
        Wr<uint32_t>(c.arg(0),1);Wr<uint32_t>(c.arg(0)+4,65535);c.ret(0);});
    // Event tracing (advapi32 forwards to ntdll's Etw*): Wine's stubs. EventRegister gives the handle 0xdeadbeef.
    auto A=[&](const char* name,Win32Handler f) {h[std::string("advapi32.dll!")+name]=std::move(f);};
    A("EventRegister",[](Win32Call& c){
        if(!c.arg(3)) {c.ret(87);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(3)),"\xef\xbe\xad\xde\0\0\0\0",8);c.ret(0);});
    A("EventUnregister",[](Win32Call& c){c.ret(0);});
    A("EventSetInformation",[](Win32Call& c){c.ret(0);});
    A("EventWriteTransfer",[](Win32Call& c){c.ret(0);});
    // MulDiv(a, b, c) as Wine's kernelbase: a*b/c rounded half away from zero, -1 for c 0 or a result past INT_MAX.
    K("MulDiv",[](Win32Call& c){
        int32_t a=int32_t(c.arg(0)),b=int32_t(c.arg(1)),d=int32_t(c.arg(2));
        if(!d) {c.ret(uint32_t(-1));return;}
        if(d<0) {a=int32_t(0u-uint32_t(a));d=int32_t(0u-uint32_t(d));}
        const int64_t r=((a<0&&b<0)||(a>=0&&b>=0))?(int64_t(a)*b+d/2)/d:(int64_t(a)*b-d/2)/d;
        c.ret(uint32_t(r>2147483647||r<-2147483647?-1:int32_t(r)));});
    K("VerSetConditionMask",[](Win32Call& c){
        uint64_t mask=c.arg(0);const uint32_t type=uint32_t(c.arg(1));const uint64_t condition=c.arg(2)&7;
        if(!type||!condition) {c.ret(mask);return;}
        int shift=-1;
        if(type&0x80)shift=7;else if(type&0x40)shift=6;else if(type&0x20)shift=5;else if(type&0x10)shift=4;
        else if(type&0x08)shift=3;else if(type&0x04)shift=2;else if(type&0x02)shift=1;else if(type&0x01)shift=0;
        if(shift>=0)mask|=condition<<(3*shift);
        c.ret(mask);});
    K("VerifyVersionInfoW",[](Win32Call& c){
        const uint64_t info=c.arg(0);const uint32_t type=uint32_t(c.arg(1));const uint64_t mask=c.arg(2);
        constexpr uint32_t kMajor=10,kMinor=0,kBuild=19045,kPlatform=2;constexpr uint16_t kSpMajor=0,kSpMinor=0,kSuite=0x100;
        constexpr uint8_t kProduct=1;
        enum {Ok,Mismatch,Invalid};
        auto compare=[](uint32_t left,uint32_t right,uint32_t condition)->int {
            switch(condition) {
            case 1: return left!=right?Mismatch:Ok;
            case 2: return left<=right?Mismatch:Ok;
            case 3: return left<right?Mismatch:Ok;
            case 4: return left>=right?Mismatch:Ok;
            case 5: return left>right?Mismatch:Ok;
            default: return Invalid;
            }
        };
        auto verify=[&]()->int {
            if(!type||!mask)return Invalid;
            int st;
            if(type&0x80&&(st=compare(kProduct,Rd<uint8_t>(info+282),uint32_t(mask>>21&7))))return st;
            if(type&0x40) {
                const uint16_t want=Rd<uint16_t>(info+280);
                switch(mask>>18&7) {
                case 6: if((want&kSuite)!=want)return Mismatch;break;
                case 7: if(!(want&kSuite)&&want)return Mismatch;break;
                default: return Invalid;
                }
            }
            if(type&0x08&&(st=compare(kPlatform,Rd<uint32_t>(info+16),uint32_t(mask>>9&7))))return st;
            if(type&0x04&&(st=compare(kBuild,Rd<uint32_t>(info+12),uint32_t(mask>>6&7))))return st;
            if(type&(0x02|0x01|0x20|0x10)) {
                st=Ok;bool next=true;
                auto step=[&](uint32_t have,uint32_t want,uint32_t condition) {
                    st=compare(have,want,condition);next=have==want&&condition>=1&&condition<=5;
                };
                if(type&0x02)step(kMajor,Rd<uint32_t>(info+4),uint32_t(mask>>3&7));
                if(type&0x01&&next)step(kMinor,Rd<uint32_t>(info+8),uint32_t(mask&7));
                if(type&0x20&&next)step(kSpMajor,Rd<uint16_t>(info+276),uint32_t(mask>>15&7));
                if(type&0x10&&next)st=compare(kSpMinor,Rd<uint16_t>(info+278),uint32_t(mask>>12&7));
                if(st)return st;
            }
            return Ok;
        };
        const int r=verify();
        if(r==Invalid) {c.win.setLastError(160);c.ret(0);return;}
        if(r==Mismatch) {c.win.setLastError(1150);c.ret(0);return;}
        c.ret(1);});
    K("GetLogicalProcessorInformationEx",[](Win32Call& c){
        uint32_t length=Rd<uint32_t>(c.arg(2));
        const bool ok=HostProcessorInformation(uint32_t(c.arg(0)),reinterpret_cast<void*>(c.arg(1)),length);
        Wr<uint32_t>(c.arg(2),length);
        if(!ok)c.win.setLastError(122);
        c.ret(ok);});
    K("GetLogicalProcessorInformation",[](Win32Call& c){
        // The legacy array Wine builds next to the Ex records, in the same order: per Ex record of relation core (0),
        // NUMA node (1), cache (2) or package (3) a 32-byte entry {ProcessorMask, Relationship, 16-byte union};
        // group records (4) have no legacy form.
        const std::vector<uint8_t>& ex=HostProcessorRecords();
        std::vector<uint8_t> out;
        for(size_t at=0;at<ex.size();) {
            const uint32_t relation=Rd<uint32_t>(uint64_t(uintptr_t(ex.data()+at))),size=Rd<uint32_t>(uint64_t(uintptr_t(ex.data()+at+4)));
            const uint8_t* r=ex.data()+at+8;
            uint8_t e[32]={};
            uint64_t mask=0;
            switch(relation) {
            case 0: case 3:  // PROCESSOR_RELATIONSHIP {Flags, EfficiencyClass, Reserved[20], GroupCount, GroupMask[]}
                mask=Rd<uint64_t>(uint64_t(uintptr_t(r+24)));e[16]=r[0];break;
            case 1:          // NUMA_NODE_RELATIONSHIP {NodeNumber, Reserved[18], GroupCount, GroupMask}
                mask=Rd<uint64_t>(uint64_t(uintptr_t(r+24)));std::memcpy(e+16,r,4);break;
            case 2:          // CACHE_RELATIONSHIP {Level, Associativity, LineSize, CacheSize, Type, Reserved[18], GroupCount, GroupMask}
                mask=Rd<uint64_t>(uint64_t(uintptr_t(r+32)));
                e[16]=r[0];e[17]=r[1];std::memcpy(e+18,r+2,2);std::memcpy(e+20,r+4,4);std::memcpy(e+24,r+8,4);break;
            default: at+=size;continue;
            }
            std::memcpy(e,&mask,8);Write32(e+8,relation);
            out.insert(out.end(),e,e+32);
            at+=size;
        }
        const uint32_t cap=Rd<uint32_t>(c.arg(1));
        Wr<uint32_t>(c.arg(1),uint32_t(out.size()));
        if(!c.arg(0)||cap<out.size()) {c.win.setLastError(122);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),out.data(),out.size());c.ret(1);});
    // GlobalMemoryStatusEx as Wine's kernelbase over ntdll's Linux performance information: physical memory from
    // /proc/meminfo (MemAvailable, else MemFree + Buffers + Cached), page file = RAM + swap, the 64-bit user address
    // range 0x10000..0x7ffffffeffff, available virtual = that minus the process's working set (VmRSS); answers
    // computed less than a second (tick count) after the last are that last answer.
    auto memoryStatusEx=[](Win32Call& c,uint64_t p) {
        static std::mutex cacheMutex;static uint8_t cached[64];static uint64_t lastCheck=0;static bool have=false;
        if(Rd<uint32_t>(p)!=64) {c.win.setLastError(87);return false;}
        const uint64_t tick=c.win.performanceCounter()/10000;
        std::lock_guard<std::mutex> l(cacheMutex);
        if(have&&uint32_t(tick-lastCheck)<1000) {std::memcpy(reinterpret_cast<void*>(p),cached,64);return true;}
        lastCheck=tick;
        uint64_t totalram=0,freeram=0,totalswap=0,freeswap=0,available=0;
        if(FILE* f=std::fopen("/proc/meminfo","r")) {
            char line[64];unsigned long long v;
            while(std::fgets(line,sizeof line,f)) {
                if(std::sscanf(line,"MemTotal: %llu kB",&v)==1)totalram+=v*1024;
                else if(std::sscanf(line,"MemFree: %llu kB",&v)==1)freeram+=v*1024;
                else if(std::sscanf(line,"SwapTotal: %llu kB",&v)==1)totalswap+=v*1024;
                else if(std::sscanf(line,"SwapFree: %llu kB",&v)==1)freeswap+=v*1024;
                else if(std::sscanf(line,"Buffers: %llu",&v))freeram+=v*1024;
                else if(std::sscanf(line,"Cached: %llu",&v))freeram+=v*1024;
                else if(std::sscanf(line,"MemAvailable: %llu",&v))available=v*1024;
            }
            std::fclose(f);
        }
        if(available)freeram=available;
        uint64_t rss=0;
        if(FILE* f=std::fopen("/proc/self/status","r")) {
            char line[128];unsigned long long v;
            while(std::fgets(line,sizeof line,f))if(std::sscanf(line,"VmRSS: %llu kB",&v)==1)rss=v*1024;
            std::fclose(f);
        }
        const uint64_t page=4096;
        const uint64_t totalPhys=totalram/page*page,availPhys=freeram/page*page;
        const uint64_t limit=(totalram+totalswap)/page*page,committed=(totalram+totalswap-freeram-freeswap)/page*page;
        const uint64_t totalVirtual=0x7ffffffeffffull-0x10000+1;
        Wr<uint32_t>(p+4,uint32_t(totalPhys?(totalPhys-availPhys)/(totalPhys/100):0));
        Wr<uint64_t>(p+8,totalPhys);Wr<uint64_t>(p+16,availPhys);Wr<uint64_t>(p+24,limit);Wr<uint64_t>(p+32,limit-committed);
        Wr<uint64_t>(p+40,totalVirtual);Wr<uint64_t>(p+48,totalVirtual-rss);Wr<uint64_t>(p+56,0);
        std::memcpy(cached,reinterpret_cast<const void*>(p),64);have=true;
        return true;};
    K("GlobalMemoryStatusEx",[memoryStatusEx](Win32Call& c){c.ret(memoryStatusEx(c,c.arg(0)));});
    // GetPhysicallyInstalledSystemMemory as Wine's kernelbase: GlobalMemoryStatusEx's ullTotalPhys in KiB.
    K("GetPhysicallyInstalledSystemMemory",[memoryStatusEx](Win32Call& c){
        if(!c.arg(0)) {c.win.setLastError(87);c.ret(0);return;}
        uint8_t ex[64]={};const uint32_t len=64;std::memcpy(ex,&len,4);
        memoryStatusEx(c,uint64_t(uintptr_t(ex)));
        uint64_t total;std::memcpy(&total,ex+8,8);
        Wr<uint64_t>(c.arg(0),total/1024);c.ret(1);});
    // GlobalMemoryStatus as Wine's kernel32 for a 64-bit process: GlobalMemoryStatusEx's values copied unclamped
    // into MEMORYSTATUS (SIZE_T fields), dwLength 56.
    K("GlobalMemoryStatus",[memoryStatusEx](Win32Call& c){
        uint8_t ex[64]={};const uint32_t len=64;std::memcpy(ex,&len,4);
        memoryStatusEx(c,uint64_t(uintptr_t(ex)));
        const uint64_t p=c.arg(0);
        Wr<uint32_t>(p,56);std::memcpy(reinterpret_cast<void*>(p+4),ex+4,4);
        std::memcpy(reinterpret_cast<void*>(p+8),ex+8,48);});
    K("GetComputerNameA",[](Win32Call& c){
        char name[256]={};gethostname(name,sizeof name-1);std::string n(name);
        for(char& ch:n)if(ch>='a'&&ch<='z')ch=char(ch-'a'+'A');
        if(n.size()>15)n.resize(15);
        const uint32_t cap=Rd<uint32_t>(c.arg(1));
        if(n.size()+1>cap) {Wr<uint32_t>(c.arg(1),uint32_t(n.size()+1));c.win.setLastError(111);c.ret(0);return;}
        std::memcpy(reinterpret_cast<void*>(c.arg(0)),n.c_str(),n.size()+1);Wr<uint32_t>(c.arg(1),uint32_t(n.size()));c.ret(1);});
    D("advapi32.dll","GetUserNameW",[](Win32Call& c){
        const std::u16string n=u"steamuser";const uint32_t cap=Rd<uint32_t>(c.arg(1));
        if(n.size()+1>cap) {Wr<uint32_t>(c.arg(1),uint32_t(n.size()+1));c.win.setLastError(122);c.ret(0);return;}
        WriteWide(c.arg(0),n);Wr<uint32_t>(c.arg(1),uint32_t(n.size()+1));c.ret(1);});

    // ---- TLS / FLS ----
    K("TlsAlloc",[](Win32Call& c){
        uint8_t* teb=c.win.Teb();
        static std::mutex m;static uint64_t used=0;std::lock_guard<std::mutex> l(m);
        for(uint32_t i=0;i<64;++i)if(!(used&(1ull<<i))) {used|=1ull<<i;(void)teb;c.ret(i);return;}
        Stop("more than 64 TLS slots");});
    K("TlsGetValue",[](Win32Call& c){c.win.setLastError(0);c.ret(Rd<uint64_t>(uint64_t(uintptr_t(c.win.Teb()))+0x1480+8*c.arg(0)));});
    K("TlsSetValue",[](Win32Call& c){Wr<uint64_t>(uint64_t(uintptr_t(c.win.Teb()))+0x1480+8*c.arg(0),c.arg(1));c.ret(1);});
    K("FlsAlloc",[](Win32Call& c){std::lock_guard<std::mutex> l(flsMutex);c.ret(flsNext++);});
    K("FlsGetValue",[](Win32Call& c){auto it=flsValues.find(uint32_t(c.arg(0)));c.ret(it==flsValues.end()?0:it->second);});
    K("FlsSetValue",[](Win32Call& c){flsValues[uint32_t(c.arg(0))]=c.arg(1);c.ret(1);});
    K("FlsFree",[](Win32Call& c){c.ret(1);});

    // ---- interlocked singly linked lists (SLIST_HEADER: here first entry +0, depth +8; only the API reads it) ----
    static std::mutex slistMutex;
    K("InitializeSListHead",[](Win32Call& c){std::memset(reinterpret_cast<void*>(c.arg(0)),0,16);});
    K("InterlockedPushEntrySList",[](Win32Call& c){
        std::lock_guard<std::mutex> l(slistMutex);const uint64_t head=c.arg(0),entry=c.arg(1),first=Rd<uint64_t>(head);
        Wr<uint64_t>(entry,first);Wr<uint64_t>(head,entry);Wr<uint16_t>(head+8,uint16_t(Rd<uint16_t>(head+8)+1));c.ret(first);});
    K("InterlockedPopEntrySList",[](Win32Call& c){
        std::lock_guard<std::mutex> l(slistMutex);const uint64_t head=c.arg(0),first=Rd<uint64_t>(head);
        if(first) {Wr<uint64_t>(head,Rd<uint64_t>(first));Wr<uint16_t>(head+8,uint16_t(Rd<uint16_t>(head+8)-1));}
        c.ret(first);});
    K("InterlockedFlushSList",[](Win32Call& c){
        std::lock_guard<std::mutex> l(slistMutex);const uint64_t head=c.arg(0),first=Rd<uint64_t>(head);
        Wr<uint64_t>(head,0);Wr<uint16_t>(head+8,0);c.ret(first);});
    K("QueryDepthSList",[](Win32Call& c){std::lock_guard<std::mutex> l(slistMutex);c.ret(Rd<uint16_t>(c.arg(0)+8));});
    // ---- SRW locks, address waits, init-once ----
    K("InitializeSRWLock",[](Win32Call& c){Wr<uint64_t>(c.arg(0),0);});
    K("AcquireSRWLockExclusive",[](Win32Call& c){Srw().at(c.arg(0)).lock();});
    K("ReleaseSRWLockExclusive",[](Win32Call& c){Srw().at(c.arg(0)).unlock();});
    K("AcquireSRWLockShared",[](Win32Call& c){Srw().at(c.arg(0)).lock_shared();});
    K("ReleaseSRWLockShared",[](Win32Call& c){Srw().at(c.arg(0)).unlock_shared();});
    K("TryAcquireSRWLockExclusive",[](Win32Call& c){c.ret(Srw().at(c.arg(0)).try_lock());});
    K("SleepConditionVariableSRW",[](Win32Call& c){
        if(c.arg(3)&1)Stop("SleepConditionVariableSRW in shared mode");
        auto& lock=Srw().at(c.arg(1));auto& cond=SrwConds().at(c.arg(0));
        const uint32_t ms=uint32_t(c.arg(2));
        if(ms==0xffffffff) {cond.wait(lock);c.ret(1);return;}
        const bool ok=cond.wait_for(lock,std::chrono::milliseconds(ms))==std::cv_status::no_timeout;
        if(!ok)c.win.setLastError(1460);c.ret(ok);});
    D("api-ms-win-core-synch-l1-2-0.dll","WaitOnAddress",[](Win32Call& c){
        const uint64_t a=c.arg(0),cmp=c.arg(1),size=c.arg(2);const uint32_t ms=uint32_t(c.arg(3));
        auto same=[&]{return std::memcmp(reinterpret_cast<const void*>(a),reinterpret_cast<const void*>(cmp),size)==0;};
        std::unique_lock<std::mutex> l(addressMutex);
        if(ms==0xffffffff) {addressChanged.wait(l,[&]{return !same();});c.ret(1);return;}
        const bool ok=addressChanged.wait_for(l,std::chrono::milliseconds(ms),[&]{return !same();});
        if(!ok)c.win.setLastError(1460);c.ret(ok);});
    D("api-ms-win-core-synch-l1-2-0.dll","WakeByAddressAll",[](Win32Call&){std::lock_guard<std::mutex> l(addressMutex);addressChanged.notify_all();});
    D("api-ms-win-core-synch-l1-2-0.dll","WakeByAddressSingle",[](Win32Call&){std::lock_guard<std::mutex> l(addressMutex);addressChanged.notify_all();});
    K("InitOnceBeginInitialize",[](Win32Call& c){
        if(c.arg(1))Stop("InitOnceBeginInitialize with flags");
        std::unique_lock<std::mutex> l(onceMutex);int& s=onceState[c.arg(0)];
        onceChanged.wait(l,[&]{return s!=1;});
        if(s==2) {Wr<int32_t>(c.arg(2),0);if(c.arg(3))Wr<uint64_t>(c.arg(3),Rd<uint64_t>(c.arg(0))&~3ull);c.ret(1);return;}
        s=1;Wr<int32_t>(c.arg(2),1);c.ret(1);});
    K("InitOnceComplete",[](Win32Call& c){
        std::lock_guard<std::mutex> l(onceMutex);int& s=onceState[c.arg(0)];
        if(c.arg(1)&4) {s=0;} else {s=2;Wr<uint64_t>(c.arg(0),(c.arg(2)&~3ull)|2);}
        onceChanged.notify_all();c.ret(1);});


    // ---- Winsock (by ordinal as the module imports it) ----
    h["ws2_32.dll#115"]=[](Win32Call& c){  // WSAStartup(version, WSADATA*): Wine's WSADATA for 2.2
        const uint64_t p=c.arg(1);std::memset(reinterpret_cast<void*>(p),0,0x198);
        Wr<uint16_t>(p,uint16_t(c.arg(0)));Wr<uint16_t>(p+2,0x0202);Wr<uint16_t>(p+4,0xffff);Wr<uint16_t>(p+6,0);
        std::memcpy(reinterpret_cast<void*>(p+0x10),"WinSock 2.0",12);std::memcpy(reinterpret_cast<void*>(p+0x111),"Running",8);
        c.ret(0);};
    h["ws2_32.dll#116"]=[](Win32Call& c){c.ret(0);};  // WSACleanup
    // The process's standard handles (Wine's PEB ProcessParameters StdInput/StdOutput/StdError): a Proton process
    // started without a console has none (0) until SetStdHandle sets one.
    static std::mutex stdMutex;static uint64_t stdHandles[3]={0,0,0};
    K("SetStdHandle",[](Win32Call& c){
        const uint32_t which=uint32_t(c.arg(0));
        if(which<0xfffffff4u||which>0xfffffff6u) {c.win.setLastError(6);c.ret(0);return;}
        std::lock_guard<std::mutex> l(stdMutex);stdHandles[0xfffffff6u-which]=c.arg(1);c.ret(1);});
    K("GetStdHandle",[](Win32Call& c){
        const uint32_t which=uint32_t(c.arg(0));
        if(which<0xfffffff4u||which>0xfffffff6u) {c.win.setLastError(6);c.ret(~0ull);return;}
        std::lock_guard<std::mutex> l(stdMutex);c.ret(stdHandles[0xfffffff6u-which]);});
    // Wine's debug channels, which Wine's builtin DLLs (msvcp140) resolve from ntdll: the user's launch logs Proton
    // (PROTON_LOG=1: WINEDEBUG=+timestamp,+pid,+tid,+seh,+debugstr,+loaddll,+mscoree), so every channel keeps
    // Wine's default classes fixme and err (flags 1 << 0 | 1 << 1). Messages go to stderr; results are lengths.
    static const char* const kClass[]={"fixme","err","warn","trace"};
    // ntdll's answer is cached in a channel still marked for initialization (flags bit 7)
    D("ntdll.dll","__wine_dbg_get_channel_flags",[](Win32Call& c){
        if(Rd<uint8_t>(c.arg(0))&0x80)Wr<uint8_t>(c.arg(0),3);
        c.ret(3);});
    D("ntdll.dll","__wine_dbg_header",[](Win32Call& c){  // (class, channel {flags, name[15]}, function)
        const uint32_t cls=uint32_t(c.arg(0));
        if(cls>3||!((3u>>cls)&1)) {c.ret(uint32_t(-1));return;}
        char line[256];
        const int n=std::snprintf(line,sizeof line,"%04x:%s:%s:%s ",c.win.threadId(),kClass[cls],
                                  reinterpret_cast<const char*>(c.arg(1)+1),reinterpret_cast<const char*>(c.arg(2)));
        std::fputs(line,stderr);c.ret(uint32_t(n));});
    // a copy in the thread's string ring (Wine's debug_info strings: 1024 bytes, reused from the start when full)
    D("ntdll.dll","__wine_dbg_strdup",[](Win32Call& c){
        thread_local uint64_t ring=0;thread_local uint64_t used=0;
        if(!ring)ring=c.win.hostAlloc(1024,16);
        const char* text=reinterpret_cast<const char*>(c.arg(0));
        const uint64_t n=std::strlen(text)+1;
        if(n>1024)Stop("a Wine debug string longer than the ring");
        if(used+n>1024)used=0;
        std::memcpy(reinterpret_cast<void*>(ring+used),text,n);
        c.ret(ring+used);used+=n;});
    D("ntdll.dll","__wine_dbg_output",[](Win32Call& c){
        const char* text=reinterpret_cast<const char*>(c.arg(0));
        std::fputs(text,stderr);c.ret(uint32_t(std::strlen(text)));});
    // rpcrt4 UuidFromStringW as Wine: "XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX" (36 characters, hex digits), a null
    // string the nil UUID; anything else RPC_S_INVALID_STRING_UUID (1705)
    D("rpcrt4.dll","UuidFromStringW",[](Win32Call& c){
        const uint64_t s=c.arg(0),out=c.arg(1);
        if(!s) {std::memset(reinterpret_cast<void*>(out),0,16);c.ret(0);return;}
        std::u16string t;for(uint64_t p=s;Rd<char16_t>(p);p+=2)t+=Rd<char16_t>(p);
        auto hex=[](char16_t ch)->int {if(ch>=u'0'&&ch<=u'9')return ch-u'0';if(ch>=u'a'&&ch<=u'f')return ch-u'a'+10;if(ch>=u'A'&&ch<=u'F')return ch-u'A'+10;return -1;};
        if(t.size()!=36||t[8]!=u'-'||t[13]!=u'-'||t[18]!=u'-'||t[23]!=u'-') {c.ret(1705);return;}
        for(int i=0;i<36;++i)if(i!=8&&i!=13&&i!=18&&i!=23&&hex(t[size_t(i)])<0) {c.ret(1705);return;}
        auto num=[&](int at,int n){uint64_t v=0;for(int i=0;i<n;++i)v=v*16+uint64_t(hex(t[size_t(at+i)]));return v;};
        Wr<uint32_t>(out,uint32_t(num(0,8)));Wr<uint16_t>(out+4,uint16_t(num(9,4)));Wr<uint16_t>(out+6,uint16_t(num(14,4)));
        Wr<uint8_t>(out+8,uint8_t(num(19,2)));Wr<uint8_t>(out+9,uint8_t(num(21,2)));
        for(int k=0;k<6;++k)Wr<uint8_t>(out+10+uint64_t(k),uint8_t(num(24+2*k,2)));
        c.ret(0);});
    // WinHTTP (the analytics client 9f0d4c0's thread 30ced50, synchronous session): the program has no network, so it
    // answers as Wine's winhttp on a host without one: session, connection and request handles are objects (Wine makes
    // no network call for them; last error 0), header and option setting succeed, and WinHttpSendRequest fails with
    // ERROR_WINHTTP_NAME_NOT_RESOLVED (12007), the host name's lookup failing. Receiving a response has no handler.
    auto handle=[](Win32Call& c){
        Win32Objects::Object o{Win32Objects::Object::Kind::Other};
        c.ret(c.win.objects().add(o));c.win.setLastError(0);};
    D("winhttp.dll","WinHttpOpen",handle);
    D("winhttp.dll","WinHttpConnect",[handle](Win32Call& c){
        if(!c.win.objects().get(c.arg(0))||!c.arg(1)) {c.win.setLastError(6);c.ret(0);return;}
        handle(c);});
    D("winhttp.dll","WinHttpOpenRequest",[handle](Win32Call& c){
        if(!c.win.objects().get(c.arg(0))) {c.win.setLastError(6);c.ret(0);return;}
        handle(c);});
    D("winhttp.dll","WinHttpAddRequestHeaders",[](Win32Call& c){c.win.setLastError(0);c.ret(1);});
    D("winhttp.dll","WinHttpSetOption",[](Win32Call& c){c.win.setLastError(0);c.ret(1);});
    D("winhttp.dll","WinHttpSendRequest",[](Win32Call& c){c.win.setLastError(12007);c.ret(0);});
    D("winhttp.dll","WinHttpCloseHandle",[](Win32Call& c){
        const bool ok=c.win.objects().close(c.arg(0));c.win.setLastError(ok?0:6);c.ret(ok);});
    // AreFileApisANSI: kernelbase's !oem_file_apis (no SetFileApisToOEM on this platform)
    D("kernel32.dll","AreFileApisANSI",[](Win32Call& c){c.ret(1);});
    // ---- COM ----
    D("ole32.dll","CoInitializeEx",[](Win32Call& c){c.ret(Win32CoInitializeEx());});
    D("ole32.dll","CoUninitialize",[](Win32Call&){});
    // CoTaskMemAlloc / CoTaskMemFree: Wine's IMalloc over the process heap.
    D("ole32.dll","CoTaskMemAlloc",[](Win32Call& c){c.ret(Win32HeapAlloc(c.arg(0)));});
    D("ole32.dll","CoTaskMemFree",[](Win32Call& c){Win32HeapFree(c.arg(0));});

    // ---- shell ----
    // SHGetKnownFolderPath(id, flags, token, path*): the folder's CSIDL path through SHGetFolderPathAndSubDirW
    // (verified to exist unless KF_FLAG_DONT_VERIFY), in CoTaskMemAlloc'd memory. FOLDERID_ProgramData is
    // CSIDL_COMMON_APPDATA, C:\ProgramData.
    D("shell32.dll","SHGetKnownFolderPath",[](Win32Call& c){
        static const uint8_t programData[16]={0x82,0x5d,0xab,0x62,0xc1,0xfd,0xc3,0x4d,0xa9,0xdd,0x07,0x0d,0x1d,0x49,0x5d,0x97};
        Wr<uint64_t>(c.arg(3),0);
        if(std::memcmp(reinterpret_cast<const void*>(c.arg(0)),programData,16))Stop("SHGetKnownFolderPath of another folder");
        const uint32_t flags=uint32_t(c.arg(1));
        if(flags)Stop("SHGetKnownFolderPath flags "+std::to_string(flags));
        if(c.arg(2))Stop("SHGetKnownFolderPath with a token");
        const std::u16string path=u"C:\\ProgramData";
        struct stat st;
        if(stat(c.win.hostPath(path).c_str(),&st)||!S_ISDIR(st.st_mode)) {c.ret(0x80070003u);return;}  // ERROR_PATH_NOT_FOUND
        const uint64_t out=Win32HeapAlloc(2*(path.size()+1));
        WriteWide(out,path);Wr<uint64_t>(c.arg(3),out);c.ret(0);});
    D("shell32.dll","SHGetFolderPathW",[](Win32Call& c){
        const uint32_t csidl=uint32_t(c.arg(1))&0xff;
        std::u16string path;
        switch(csidl) {
        case 0x05: path=u"C:\\users\\steamuser\\Documents";break;            // CSIDL_PERSONAL
        case 0x1a: path=u"C:\\users\\steamuser\\AppData\\Roaming";break;      // CSIDL_APPDATA
        case 0x1c: path=u"C:\\users\\steamuser\\AppData\\Local";break;        // CSIDL_LOCAL_APPDATA
        default: Stop("SHGetFolderPathW CSIDL "+std::to_string(csidl));
        }
        if(c.arg(1)&0x8000) {  // CSIDL_FLAG_CREATE
            std::string host=c.win.hostPath(path);
            std::string at;for(size_t i=0;i<host.size();++i) {at+=host[i];if(host[i]=='/'&&i)mkdir(at.c_str(),0755);}
            mkdir(host.c_str(),0755);
        }
        WriteWide(c.arg(4),path);c.ret(0);});
}
}  // namespace tse
