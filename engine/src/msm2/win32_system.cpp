// System, synchronization extras, MSVC runtime and COM/shell imports of the MSM2 program platform.
#include "win32.h"
#include "../game/msm2_host_cpu.h"
#include <chrono>
#include <condition_variable>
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
// msvcp140 mutexes (_Mtx_t in place) by address
struct MtxTable {
    std::mutex mutex;
    std::map<uint64_t,std::unique_ptr<std::recursive_mutex>> mtx;
    std::recursive_mutex& at(uint64_t a) {
        std::lock_guard<std::mutex> l(mutex);
        auto& p=mtx[a];if(!p)p=std::make_unique<std::recursive_mutex>();
        return *p;
    }
};
MtxTable& Mtx() {static MtxTable t;return t;}
}  // namespace

void RegisterWin32System(std::map<std::string,Win32Handler>& h) {
    auto K=[&](const char* name,Win32Handler f) {h[std::string("kernel32.dll!")+name]=std::move(f);};
    auto D=[&](const char* dll,const char* name,Win32Handler f) {h[std::string(dll)+"!"+name]=std::move(f);};
    // ---- version and machine ----
    K("GetVersionExW",[](Win32Call& c){
        // the manifest declares Windows 10 support: Proton's win10, 10.0.19045
        const uint64_t p=c.arg(0);const uint32_t size=Rd<uint32_t>(p);
        Wr<uint32_t>(p+4,10);Wr<uint32_t>(p+8,0);Wr<uint32_t>(p+12,19045);Wr<uint32_t>(p+16,2);
        Wr<char16_t>(p+20,0);
        if(size>=0x11c) {Wr<uint16_t>(p+276,0);Wr<uint16_t>(p+278,0);Wr<uint16_t>(p+280,0x100);Wr<uint8_t>(p+282,1);Wr<uint8_t>(p+283,0);}
        c.ret(1);});
    K("GetLogicalProcessorInformationEx",[](Win32Call& c){
        uint32_t length=Rd<uint32_t>(c.arg(2));
        const bool ok=HostProcessorInformation(uint32_t(c.arg(0)),reinterpret_cast<void*>(c.arg(1)),length);
        Wr<uint32_t>(c.arg(2),length);
        if(!ok)c.win.setLastError(122);
        c.ret(ok);});
    K("GlobalMemoryStatusEx",[](Win32Call& c){
        const uint64_t p=c.arg(0);
        const uint64_t page=uint64_t(sysconf(_SC_PAGESIZE)),total=uint64_t(sysconf(_SC_PHYS_PAGES))*page,
                       avail=uint64_t(sysconf(_SC_AVPHYS_PAGES))*page;
        Wr<uint32_t>(p+4,uint32_t(total?100-avail*100/total:0));
        Wr<uint64_t>(p+8,total);Wr<uint64_t>(p+16,avail);Wr<uint64_t>(p+24,total);Wr<uint64_t>(p+32,avail);
        Wr<uint64_t>(p+40,0x7ffffffe0000ull);Wr<uint64_t>(p+48,0x7ffffffe0000ull);Wr<uint64_t>(p+56,0);
        c.ret(1);});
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

    // ---- msvcp140 ----
    const char* cpp="msvcp140.dll";
    D(cpp,"_Query_perf_counter",[](Win32Call& c){timespec ts;clock_gettime(CLOCK_MONOTONIC_RAW,&ts);c.ret(uint64_t(ts.tv_sec)*10000000ull+uint64_t(ts.tv_nsec)/100);});
    D(cpp,"_Query_perf_frequency",[](Win32Call& c){c.ret(10000000);});
    D(cpp,"_Thrd_hardware_concurrency",[](Win32Call& c){c.ret(HostProcessorCount());});
    D(cpp,"_Thrd_id",[](Win32Call& c){c.ret(c.win.threadId());});
    D(cpp,"_Thrd_yield",[](Win32Call&){std::this_thread::yield();});
    D(cpp,"_Mtx_init_in_situ",[](Win32Call& c){Mtx().at(c.arg(0));});
    D(cpp,"_Mtx_destroy_in_situ",[](Win32Call&){});
    D(cpp,"_Mtx_lock",[](Win32Call& c){Mtx().at(c.arg(0)).lock();c.ret(0);});
    D(cpp,"_Mtx_unlock",[](Win32Call& c){Mtx().at(c.arg(0)).unlock();c.ret(0);});
    D(cpp,"?_Xlength_error@std@@YAXPEBD@Z",[](Win32Call&){Stop("std::_Xlength_error");});
    D(cpp,"?_Throw_C_error@std@@YAXH@Z",[](Win32Call& c){Stop("std::_Throw_C_error "+std::to_string(int32_t(c.arg(0))));});
    D(cpp,"?_Throw_Cpp_error@std@@YAXH@Z",[](Win32Call& c){Stop("std::_Throw_Cpp_error "+std::to_string(int32_t(c.arg(0))));});

    // ---- Winsock (by ordinal as the module imports it) ----
    h["ws2_32.dll#115"]=[](Win32Call& c){  // WSAStartup(version, WSADATA*): Wine's WSADATA for 2.2
        const uint64_t p=c.arg(1);std::memset(reinterpret_cast<void*>(p),0,0x198);
        Wr<uint16_t>(p,uint16_t(c.arg(0)));Wr<uint16_t>(p+2,0x0202);Wr<uint16_t>(p+4,0xffff);Wr<uint16_t>(p+6,0);
        std::memcpy(reinterpret_cast<void*>(p+0x10),"WinSock 2.0",12);std::memcpy(reinterpret_cast<void*>(p+0x111),"Running",8);
        c.ret(0);};
    h["ws2_32.dll#116"]=[](Win32Call& c){c.ret(0);};  // WSACleanup
    // ---- COM ----
    D("ole32.dll","CoInitializeEx",[](Win32Call& c){
        thread_local int count=0;c.ret(count++?1:0);});  // S_OK the first time on a thread, S_FALSE after
    D("ole32.dll","CoUninitialize",[](Win32Call&){});
    D("ole32.dll","CoTaskMemFree",[](Win32Call& c){std::free(reinterpret_cast<void*>(c.arg(0)));});

    // ---- shell ----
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
