// Intact thread records (30833c0/2949d0/3083de0/3083860/30835e0) and the FileSystem IO threads' bodies (2a429e0,
// 2a43ef0, 2a44730 with 2a45220/2a454d0/2a426e0/2a44840/2a42140 and the RingAllocator) against msm2::threads/fs.
// OS calls are controlled; a condition sleep stands for another thread acting (here: the ring is torn down), and
// the request handler, read dispatch and loose reads are recorded boundaries.
#include "msm2/file_system.h"
#include "msm2/threads.h"
#include "msm2/scratch.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <asm/prctl.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x494f546872656164ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool value,const char* reason){++checks;if(!value)throw std::runtime_error(reason);}
ts::PeImage* exe;
std::vector<std::string> events;
const uint8_t* regionBase=nullptr;uint64_t regionBytes=0;  // the side's own copy of the region under test
uint8_t* altBase=nullptr;
std::string Where(const void* p){
    const auto a=uintptr_t(p);
    if(regionBase&&a>=uintptr_t(regionBase)&&a<uintptr_t(regionBase)+regionBytes)return "r+"+std::to_string(a-uintptr_t(regionBase));
    if(altBase&&a>=uintptr_t(altBase)&&a<uintptr_t(altBase)+regionBytes)return "r+"+std::to_string(a-uintptr_t(altBase));
    return std::to_string(a);
}
void Log(std::string s){events.push_back(std::move(s));}

// --- threads ---
uint32_t currentId=0,nextId=0;uint64_t debugger=0;
MSABI uint32_t NThreadId(){return currentId;}
MSABI void* NCurrentThread(){return reinterpret_cast<void*>(intptr_t(-2));}
MSABI void NStack(uint64_t bytes){Log("stack "+std::to_string(bytes));}
MSABI void* NCreate(void* attributes,uint64_t stack,uint64_t start,void* record,uint32_t flags,uint32_t* id){
    Log("create "+Where(attributes)+" "+std::to_string(stack)+" "+std::to_string(start-0x140000000)+" "+Where(record)+" "+std::to_string(flags));
    *id=++nextId;return nextId%9?reinterpret_cast<void*>(uintptr_t(0x7700+nextId)):nullptr;
}
MSABI int32_t NDebugger(){return int32_t(debugger);}
MSABI void NName(void* record,const char* name){Log("name "+Where(record)+" "+(name?name:"null"));}
MSABI uint32_t NResume(void* handle){Log("resume "+std::to_string(uintptr_t(handle)));return 1;}
MSABI int32_t NPriority(void* handle,int32_t priority){Log("priority "+std::to_string(uintptr_t(handle))+" "+std::to_string(priority));return 1;}
MSABI uint64_t NAffinity(void* handle,uint64_t mask){Log("affinity "+std::to_string(uintptr_t(handle))+" "+std::to_string(mask));return 1;}
MSABI void NProcedure(void* argument){Log("run "+Where(argument));}
alignas(16) std::array<uint8_t,0x100> tlsBlock;
alignas(16) std::array<uint64_t,8> tlsArray;
alignas(16) std::array<uint8_t,0x100> teb;
struct ThreadPort final : msm2::threads::Services {
    uint32_t CurrentThreadId() override {return NThreadId();}
    void* CurrentThread() override {return NCurrentThread();}
    void RecordStack(uint64_t b) override {NStack(b);}
    void* CreateSuspended(uint64_t stack,void* record,uint32_t& id) override {return NCreate(nullptr,stack,0x143083860,record,4,&id);}
    bool DebuggerPresent() override {return NDebugger();}
    void Name(void* record,const char* name) override {NName(record,name);}
    void Resume(void* handle) override {NResume(handle);}
    void SetThreadSlot(uint32_t slot) override {Write(tlsBlock.data(),0xb4,slot);}
    void SetPriority(void* handle,int32_t priority) override {NPriority(handle,priority);}
    void SetAffinity(void* handle,uint64_t mask) override {NAffinity(handle,mask);}
    void Run(uint64_t procedure,void* argument) override {
        if(procedure!=uintptr_t(&NProcedure))throw std::runtime_error("procedure identity");
        NProcedure(argument);
    }
};
void Threads(){
    exe->patch_jump(0x30f75f0,reinterpret_cast<void*>(NStack));
    exe->patch_jump(0x3083c90,reinterpret_cast<void*>(NName));
    exe->set_import("kernel32.dll!GetCurrentThreadId",reinterpret_cast<void*>(NThreadId));
    exe->set_import("kernel32.dll!GetCurrentThread",reinterpret_cast<void*>(NCurrentThread));
    exe->set_import("kernel32.dll!CreateThread",reinterpret_cast<void*>(NCreate));
    exe->set_import("kernel32.dll!IsDebuggerPresent",reinterpret_cast<void*>(NDebugger));
    exe->set_import("kernel32.dll!ResumeThread",reinterpret_cast<void*>(NResume));
    exe->set_import("kernel32.dll!SetThreadPriority",reinterpret_cast<void*>(NPriority));
    exe->set_import("kernel32.dll!SetThreadAffinityMask",reinterpret_cast<void*>(NAffinity));
    // The original reads module TLS through gs:[0x58][_tls_index]; give this thread a TEB that reaches tlsBlock.
    tlsArray[Read<uint32_t>(exe->at(0xc349cf0))]=uintptr_t(tlsBlock.data());
    Write(teb.data(),0x58,tlsArray.data());
    if(syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))throw std::runtime_error("arch_prctl gs");
    const auto record=reinterpret_cast<uint8_t*(MSABI*)(const char*,uint64_t)>(exe->at(0x30833c0));
    const auto registerMain=reinterpret_cast<void(MSABI*)()>(exe->at(0x2949d0));
    const auto create=reinterpret_cast<uint64_t(MSABI*)(uint64_t,void*,uint64_t,int32_t,const char*,int32_t)>(exe->at(0x3083de0));
    const auto start=reinterpret_cast<void(MSABI*)(uint8_t*)>(exe->at(0x3083860));
    const auto exitThread=reinterpret_cast<uint64_t(MSABI*)(uint64_t)>(exe->at(0x30835e0));
    uint8_t* table=exe->at(msm2::threads::kTableRva);
    const auto* priorities=reinterpret_cast<const int32_t*>(exe->at(0xa018ca0));
    ThreadPort port;
    std::array<uint64_t,5> kinds{};
    msm2::threads::ThreadTable portTable;
    for(unsigned trial=0;trial<20000;++trial){
        // A table with some busy slots, some free, ids across them.
        for(size_t i=0;i<sizeof portTable.b;++i)table[i]=uint8_t(Random());
        for(uint32_t slot=0;slot<0xff;++slot){
            Write<uint32_t>(table,slot*0x40+0x38,Random()%(trial%3?2:200)?1:0);
            Write<uint64_t>(table,slot*0x40,Random()%3?Random()%64:0);
            Write<uint32_t>(table,slot*0x40+0x2c,uint32_t(Random()%8));
        }
        if(trial%50==0)for(uint32_t slot=0;slot<0xff;++slot)Write<uint32_t>(table,slot*0x40+0x38,1);
        const uint64_t granularity=uint64_t(1)<<(12+Random()%5);Write(table,0x3fc0,granularity);
        currentId=uint32_t(Random()%(trial%5?64:1));debugger=Random()%7==0;
        const unsigned kind=trial%5;
        const uint64_t stack=Random()%4?Random()%0x400000:0;
        const int32_t priority=int32_t(Random()%8),affinity=int32_t(Random()%3?0:Random());
        for(auto& b:tlsBlock)b=uint8_t(Random());
        if(Random()%2)Write<uint32_t>(tlsBlock.data(),0xb0,0);
        uint32_t& nextIndex=exe->ref<uint32_t>(0xa018c94);uint32_t& mainIndex=exe->ref<uint32_t>(0xa018c98);
        nextIndex=uint32_t(Random()%100);mainIndex=uint32_t(Random());
        const uint32_t nextBefore=nextIndex,mainBefore=mainIndex;
        std::array<uint8_t,0x100> before=tlsBlock;
        std::vector<uint8_t> initial(table,table+sizeof portTable.b);
        const uint32_t idBefore=nextId;
        regionBase=table;regionBytes=sizeof portTable.b;altBase=portTable.b;
        events.clear();
        uint64_t r1=0,r2=0;
        uint8_t* target=nullptr;
        if(kind==3){  // Start a record that Create would have filled
            target=table+(Random()%0xff)*0x40;
            Write(target,0x10,"Archive Loose IO");
            Write<uint64_t>(target,0x18,uintptr_t(&NProcedure));Write<uint64_t>(target,0x20,uintptr_t(target));
            Write<uint32_t>(target,0x2c,uint32_t(Random()%8));Write<int64_t>(target,0x30,Random()%2?0:int64_t(Random()));
            initial.assign(table,table+sizeof portTable.b);
        }
        switch(kind){
        case 0:{uint8_t* p=record("Worker",stack);r1=p?uint64_t(p-table):~0ull;break;}
        case 1:registerMain();break;
        case 2:r1=create(uintptr_t(&NProcedure),table+8,stack,priority,"IO",affinity);break;
        case 3:start(target);break;
        default:r1=exitThread(uint64_t(Random()));break;
        }
        const auto nativeEvents=events;const std::vector<uint8_t> nativeTable(table,table+sizeof portTable.b);
        const auto nativeTls=tlsBlock;
        std::memcpy(portTable.b,initial.data(),sizeof portTable.b);tlsBlock=before;nextId=idBefore;
        events.clear();
        // kind 4 consumed one Random() for its value inside the switch; replay identically.
        switch(kind){
        case 0:{uint8_t* p=msm2::threads::CreateRecord(portTable,"Worker",stack,port);r2=p?uint64_t(p-portTable.b):~0ull;break;}
        case 1:{
            // 2949d0's TLS half is 3083b80's RegisterMainThread.
            msm2::threads::RegisterMain(portTable,Read<uint64_t>(exe->at(0xc149e68)),port);
            uint32_t next=nextBefore,main=mainBefore,current=Read<uint32_t>(tlsBlock.data(),0xb0);
            msm2::scratch::MainThreadState state{next,main,current};
            msm2::scratch::RegisterMainThread(state);
            Write(tlsBlock.data(),0xb0,current);
            Require(next==nextIndex&&main==mainIndex,"2949d0 a018c94/a018c98");
            break;}
        case 2:r2=msm2::threads::Create(portTable,uintptr_t(&NProcedure),portTable.b+8,stack,priority,"IO",affinity,port);break;
        case 3:msm2::threads::Start(portTable.b+(target-table),priorities,port);break;
        default:break;
        }
        if(kind==4){  // value is a pass-through; compare the table effect with the same value
            const uint64_t value=0x1234;std::memcpy(table,initial.data(),sizeof portTable.b);events.clear();
            r1=exitThread(value);const std::vector<uint8_t> nt(table,table+sizeof portTable.b);
            r2=msm2::threads::Exit(portTable,value,port);
            Require(r1==r2&&!std::memcmp(nt.data(),portTable.b,sizeof portTable.b),"30835e0 exit");
            ++kinds[kind];continue;
        }
        // Thread names are literals: the record's name field is compared by text.
        for(uint32_t slot=0;slot<0xff;++slot){
            const uint64_t n=Read<uint64_t>(nativeTable.data(),slot*0x40+0x10),p=Read<uint64_t>(portTable.b,slot*0x40+0x10);
            if(n!=p&&n>0x140000000&&n<0x150000000){
                Require(!std::strcmp(reinterpret_cast<const char*>(n),reinterpret_cast<const char*>(p)),"thread name text");
                Write(portTable.b,slot*0x40+0x10,n);
            }
        }
        if(kind==2)for(uint32_t slot=0;slot<0xff;++slot)  // the argument points into each side's own table
            if(Read<uint64_t>(nativeTable.data(),slot*0x40+0x20)==uintptr_t(table+8))Write<uint64_t>(portTable.b,slot*0x40+0x20,uintptr_t(table+8));
        Require(r1==r2,"thread result");
        Require(events==nativeEvents,"OS calls, order and arguments");
        Require(!std::memcmp(nativeTable.data(),portTable.b,sizeof portTable.b),"c149e70 thread table");
        Require(nativeTls==tlsBlock,"module TLS+0xb4");
        ++kinds[kind];
    }
    std::printf("threads: 20000 roots (records %llu main %llu create %llu start %llu exit %llu)\n",
        (unsigned long long)kinds[0],(unsigned long long)kinds[1],(unsigned long long)kinds[2],(unsigned long long)kinds[3],(unsigned long long)kinds[4]);
}

// --- IO thread bodies ---
// Both sides run over the same worker/ring memory images (restored between sides); the FileSystem data region is
// the exe's bb8ee98 natively and an owned image on the port side.
alignas(64) std::array<uint8_t,0x600> worker;
alignas(64) std::array<uint8_t,0x4000> pool;   // ring memory and messages
alignas(16) std::array<uint8_t,0x400> statuses;
uint64_t ioSleeps=0,teardowns=0;
uint8_t* activeRing=nullptr;
std::string Mem(const void* p){
    const auto a=uintptr_t(p);
    if(a>=uintptr_t(worker.data())&&a<uintptr_t(worker.data()+worker.size()))return "w+"+std::to_string(a-uintptr_t(worker.data()));
    if(a>=uintptr_t(pool.data())&&a<uintptr_t(pool.data()+pool.size()))return "p+"+std::to_string(a-uintptr_t(pool.data()));
    if(a>=uintptr_t(statuses.data())&&a<uintptr_t(statuses.data()+statuses.size()))return "s+"+std::to_string(a-uintptr_t(statuses.data()));
    return Where(p);
}
MSABI void ILock(void* s){Log("lock "+Mem(s));}
MSABI void IUnlock(void* s){Log("unlock "+Mem(s));}
MSABI void IWake(void* c){Log("wake "+Mem(c));}
MSABI void IWakeAll(void* c){Log("wakeall "+Mem(c));}
// The thread that would wake this sleeper tears the ring down instead (size 0), ending its wait.
MSABI uint32_t ISleep(void* c,void* s){
    Log("sleep "+Mem(c)+" "+Mem(s));++ioSleeps;
    auto* ring=static_cast<uint8_t*>(c)-(Read<uint8_t>(c,0)==0?0:0);
    (void)ring;
    uint8_t* owner=static_cast<uint8_t*>(s)-0x28;Write<uint32_t>(owner,0x18,0);++teardowns;
    return 1;
}
MSABI int32_t ICounter(int64_t* out){*out=7;Log("qpc");return 1;}
MSABI void IHandle(void* w,uint8_t* message){
    Log("handle "+Mem(w)+" type "+std::to_string(Read<uint32_t>(message,0x58))+" "+Mem(Read<void*>(message,0))+" "+
        std::to_string(Read<uint64_t>(message,8))+" "+Mem(Read<void*>(message,0x10))+" "+Mem(Read<void*>(message,0x18))+" "+
        Mem(Read<void*>(message,0x20))+" "+Mem(Read<void*>(message,0x28))+" "+Mem(Read<void*>(message,0x30))+" "+
        std::to_string(Read<uint32_t>(message,0x38))+" "+Mem(Read<void*>(message,0x40))+" "+std::to_string(Read<uint32_t>(message,0x48))+" "+
        std::to_string(message[0x4c])+" "+std::to_string(Read<uint64_t>(message,0x50))+" "+std::to_string(Read<uint32_t>(message,0x5c)));
}
uint32_t dispatchPattern=0;
MSABI uint8_t IDispatch(void* w,uint8_t bucket,const void* commands,uint32_t count){
    Log("dispatch "+Mem(w)+" "+std::to_string(bucket)+" "+Mem(commands)+" "+std::to_string(count));
    return uint8_t((dispatchPattern>>bucket)&1);
}
MSABI uint8_t ILoose(void* queue,void* destination,uint32_t file,uint64_t offset,uint32_t bytes,uint32_t* status){
    Log("loose "+std::to_string(uintptr_t(queue))+" "+Mem(destination)+" "+std::to_string(file)+" "+std::to_string(offset)+" "+
        std::to_string(bytes)+" "+Mem(status));
    return uint8_t(file%3!=0);
}
MSABI uint64_t IExit(uint64_t v){Log("exit "+std::to_string(v));return v;}
std::vector<uint32_t> waitScript;size_t waitStep=0;
MSABI uint32_t IWait(uint32_t count,void* const* events,int32_t all,uint32_t ms){
    Log("wait "+std::to_string(count)+" "+Mem(events)+" "+std::to_string(all)+" "+std::to_string(ms));
    const uint32_t r=waitStep<waitScript.size()?waitScript[waitStep++]:0xffffffff;
    if(r<4)Write<uint64_t>(worker.data(),0x328+r*8,Read<uint64_t>(worker.data(),0x328+r*8)+waitStep%3);
    return r;
}
struct IoPort final : msm2::fs::FileSystemServices {
    // ring::Services
    bool InitializeSection(void*,uint32_t) override {throw std::runtime_error("unused");}
    void InitializeCondition(void*) override {throw std::runtime_error("unused");}
    void Lock(void* s) override {ILock(s);}
    void Unlock(void* s) override {IUnlock(s);}
    void Wake(void* c) override {IWake(c);}
    void WakeAll(void* c) override {IWakeAll(c);}
    void Sleep(void* c,void* s) override {ISleep(c,s);}
    int64_t Counter() override {int64_t v;ICounter(&v);return v;}
    // streaming
    void* CreateSystem() override {throw std::runtime_error("unused");}
    void SetErrorCallback(uint64_t,uint8_t,void*) override {throw std::runtime_error("unused");}
    void* CreateQueue(void*,const Queue&) override {throw std::runtime_error("unused");}
    uint32_t OpenIoFile(void*,const char*) override {throw std::runtime_error("unused");}
    uint64_t IoFileBytes(void*,uint32_t) override {throw std::runtime_error("unused");}
    uint64_t ReadMemory(void*,void*,uint32_t,uint32_t,uint32_t,uint32_t*,uint8_t) override {throw std::runtime_error("unused");}
    uint64_t ReadObject(void*,void*,uint32_t,const void*,uint32_t,uint32_t,uint32_t,uint32_t*) override {throw std::runtime_error("unused");}
    uint64_t Signal(void*,void*,void*,uint64_t) override {throw std::runtime_error("unused");}
    void Submit(void*) override {throw std::runtime_error("unused");}
    uint32_t WaitAny(void* const* e,uint32_t ms) override {return IWait(4,e,0,ms);}
    void* AllocatePermanent(uint64_t,uint32_t,const char*) override {throw std::runtime_error("unused");}
    void* AllocateObject(uint64_t) override {throw std::runtime_error("unused");}
    void LabelFailure() override {throw std::runtime_error("unused");}
    // file system
    const char* ModuleDirectory() override {throw std::runtime_error("unused");}
    int64_t OpenFile(const char*) override {throw std::runtime_error("unused");}
    int64_t FileSize(int64_t) override {throw std::runtime_error("unused");}
    void ReadFile(int64_t,void*,uint32_t) override {throw std::runtime_error("unused");}
    void SeekFile(int64_t,int64_t) override {throw std::runtime_error("unused");}
    void CloseFile(int64_t) override {throw std::runtime_error("unused");}
    bool FileExists(const char*) override {throw std::runtime_error("unused");}
    void InitializeHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,uint64_t,uint64_t,const char*,uint8_t) override {throw std::runtime_error("unused");}
    void* AllocateHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,const char*) override {throw std::runtime_error("unused");}
    void* AllocateMain(uint64_t,const char*) override {throw std::runtime_error("unused");}
    uint64_t Budget(const char*) override {throw std::runtime_error("unused");}
    void RingSize(uint32_t) override {throw std::runtime_error("unused");}
    uint32_t CreateThread(uint32_t,void*,uint32_t,const char*) override {throw std::runtime_error("unused");}
    void* CreateEvent() override {throw std::runtime_error("unused");}
    void HandleAssetRequest(void* w,uint8_t* m) override {IHandle(w,m);}
    bool DispatchReads(void* w,uint8_t b,const void* c,uint32_t n) override {return IDispatch(w,b,c,n);}
    uint8_t LooseRead(void* q,void* d,uint32_t f,uint64_t o,uint32_t b) override {return ILoose(q,d,f,o,b,nullptr);}
    void ExitThread() override {IExit(0);}
    // 2a42eb0's boundaries, not reached here.
    uint32_t CurrentThreadId() override {throw std::runtime_error("unused");}
    bool ArchiveOpen(void*,int32_t) override {throw std::runtime_error("unused");}
    uint8_t LoadCallback(uint64_t,void*,const void*,void*) override {throw std::runtime_error("unused");}
    bool TryLock(void*) override {throw std::runtime_error("unused");}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unused");}
};
// A ring over pool memory holding `messages` asset messages and a stop message.
void FillCommandRing(uint8_t* ring,uint8_t* memory,uint32_t size,unsigned messages,bool stop){
    Write<uint32_t>(ring,0x18,size);Write(ring,0x10,memory);Write<uint32_t>(ring,8,0);Write<uint32_t>(ring,0x1c,0);Write<uint32_t>(ring,0x20,0);
    uint32_t write=0;
    auto put=[&](const void* bytes,uint32_t n){std::memcpy(memory+write,bytes,n);write+=n;};
    for(unsigned m=0;m<messages;++m){
        const uint32_t type=uint32_t(Random()%5?1:2+Random()%3);
        const uint16_t count=uint16_t(Random()%4),strings=uint16_t(Random()%3);
        const bool extended=Random()%2;
        uint32_t body=8+count*16+strings*10+(extended?count*12:0);
        if(Random()%7==0)body=uint32_t(Random()%body);  // a short request fails 2a426e0's extent check
        uint8_t header[0x18];for(auto& b:header)b=uint8_t(Random());
        Write(header,0,type);Write<uint32_t>(header,0x10,body);Write(header,0x14,count);
        put(header,0x18);
        if(type==1){
            for(uint32_t i=0;i<count*8u;++i){uint8_t b=uint8_t(Random());put(&b,1);}
            std::vector<uint8_t> request(body);for(auto& b:request)b=uint8_t(Random());
            if(body>=8){request[3]=uint8_t(extended);Write(request.data(),4,count);Write(request.data(),6,strings);}
            put(request.data(),body);
        }
    }
    if(stop){uint8_t header[0x18]{};put(header,0x18);}
    Write<uint64_t>(ring,0,(uint64_t(size)<<32)|write);
    Write<uint32_t>(ring,0xc,write);
}
void Io(){
    exe->patch_jump(0x3083150,reinterpret_cast<void*>(ILock));
    exe->patch_jump(0x3083340,reinterpret_cast<void*>(IUnlock));
    exe->patch_jump(0x3083360,reinterpret_cast<void*>(IWake));
    exe->patch_jump(0x30830e0,reinterpret_cast<void*>(IWakeAll));
    exe->patch_jump(0x3083390,reinterpret_cast<void*>(ISleep));
    exe->patch_jump(0x2a42eb0,reinterpret_cast<void*>(IHandle));
    exe->patch_jump(0x2a44e30,reinterpret_cast<void*>(IDispatch));
    exe->patch_jump(0x3226650,reinterpret_cast<void*>(ILoose));
    exe->patch_jump(0x30835e0,reinterpret_cast<void*>(IExit));
    exe->set_import("kernel32.dll!QueryPerformanceCounter",reinterpret_cast<void*>(ICounter));
    exe->set_import("kernel32.dll!WaitForMultipleObjects",reinterpret_cast<void*>(IWait));
    const auto assetIo=reinterpret_cast<uint64_t(MSABI*)(void*)>(exe->at(0x2a429e0));
    const auto looseIo=reinterpret_cast<uint64_t(MSABI*)(void*)>(exe->at(0x2a43ef0));
    const auto resolveIo=reinterpret_cast<uint64_t(MSABI*)(void*)>(exe->at(0x2a44730));
    const auto resolve=reinterpret_cast<uint8_t(MSABI*)(void*,uint8_t,uint8_t)>(exe->at(0x2a44840));
    uint8_t* data=exe->at(0xbb8ee98);uint8_t* engine=exe->at(0xc142b40);
    IoPort port;
    msm2::fs::FileSystemData portData;msm2::fs::FileSystemHeaps heaps;msm2::fs::StreamingData stream;msm2::fs::VersionLabels labels;
    msm2::fs::FileSystemState state{portData,heaps,stream,labels};
    const msm2::fs::FileSystemInputs inputs{nullptr,*reinterpret_cast<msm2::settings::AssetManagerSettings*>(exe->at(0xc143090)),
        *reinterpret_cast<msm2::settings::EngineSettings*>(engine),0,0x140000000};
    std::array<uint64_t,4> kinds{};uint64_t handled=0;
    for(unsigned trial=0;trial<60000;++trial){
        for(auto& b:worker)b=uint8_t(Random());
        for(auto& b:pool)b=uint8_t(Random());
        for(auto& b:statuses)b=uint8_t(Random());
        for(uint32_t i=0;i<0xe8;++i)data[i]=uint8_t(Random());
        const unsigned kind=trial%4;
        waitScript.clear();waitStep=0;dispatchPattern=uint32_t(Random()%16);
        if(kind==0){  // asset IO over the command ring the worker names
            uint8_t* ring=pool.data();
            FillCommandRing(ring,pool.data()+0x100,0x1e00,unsigned(Random()%5),Random()%4!=0);
            Write(worker.data(),0x268,ring);
        } else if(kind==1){  // loose IO: file commands of 0x28 bytes
            engine[0x79]=uint8_t(Random()%3?1:0);
            uint8_t* ring=worker.data()+0x2a0;
            const unsigned commands=unsigned(Random()%5);
            Write<uint32_t>(ring,0x18,0x400);Write(ring,0x10,pool.data()+0x200);Write<uint32_t>(ring,8,0);
            Write<uint64_t>(ring,0,(uint64_t(0x400)<<32)|(commands*0x28));Write<uint32_t>(ring,0xc,commands*0x28);Write<uint32_t>(ring,0x1c,0);
            Write(worker.data(),0x78,statuses.data()+0x200);  // file handles
            for(unsigned c=0;c<commands;++c){
                uint8_t* command=pool.data()+0x200+c*0x28;
                uint8_t* read=statuses.data()+(c*0x20);
                Write(command,0,read);Write(command,8,pool.data()+0x1000+c*0x40);
                Write<uint64_t>(read,8,(uint64_t(Random()%8)<<32)|uint32_t(Random()));
            }
        } else {  // resolve: four dispatched-read rings of 0x10-byte records
            for(uint32_t b=0;b<4;++b){
                uint8_t* ring=worker.data()+0x88+b*0x68;
                const unsigned records=unsigned(Random()%6);
                uint8_t* memory=pool.data()+0x800+b*0x200;
                Write<uint32_t>(ring,0x18,Random()%9?0x200:0);Write(ring,0x10,Random()%13?memory:nullptr);Write<uint32_t>(ring,8,0);
                Write<uint64_t>(ring,0,(uint64_t(0x200)<<32)|(records*0x10));Write<uint32_t>(ring,0xc,records*0x10);Write<uint32_t>(ring,0x1c,0);
                const uint64_t base=Random()%4==0?0x0ffffffffffffff0ull:Random()%64;
                for(unsigned r=0;r<records;++r){
                    uint8_t* record=memory+r*0x10;
                    if(Random()%3==0){Write<uint64_t>(record,0,(uint64_t(b+3)<<60)|(base+Random()%6));record[8]=0xcc;}
                    else{Write(record,0,statuses.data()+((b*8+r)%32)*0x20);record[8]=Random()%5?0xbb:uint8_t(Random());}
                }
                Write<uint64_t>(worker.data(),0x228+b*8,(uint64_t(b+3)<<60)|(base+Random()%6));
                Write<uint64_t>(worker.data(),0x248+b*8,(uint64_t(b+3)<<60)|(base+Random()%6));
                Write<uint64_t>(worker.data(),0x328+b*8,(uint64_t(b+3)<<60)|(base+Random()%6));
            }
            if(kind==2){for(unsigned i=0;i<6;++i)waitScript.push_back(std::array<uint32_t,4>{0,1,2,0x102}[Random()%4]);waitScript.push_back(0xffffffff);}
        }
        const auto workerBefore=worker;const auto poolBefore=pool;const auto statusBefore=statuses;
        std::vector<uint8_t> dataBefore(data,data+0xe8);
        regionBase=data;regionBytes=0xe8;altBase=portData.b;
        events.clear();const uint64_t sleepsBefore=ioSleeps;
        const uint8_t bucket=uint8_t(Random()%4),completed=uint8_t(Random()%2);
        uint64_t r1=0,r2=0;
        switch(kind){
        case 0:r1=assetIo(worker.data());break;
        case 1:r1=looseIo(worker.data());break;
        case 2:r1=resolveIo(worker.data());break;
        default:r1=resolve(worker.data(),bucket,completed);break;
        }
        const auto nativeEvents=events;const auto nativeWorker=worker;const auto nativePool=pool;const auto nativeStatus=statuses;
        const std::vector<uint8_t> nativeData(data,data+0xe8);
        worker=workerBefore;pool=poolBefore;statuses=statusBefore;std::memcpy(portData.b,dataBefore.data(),0xe8);
        std::memcpy(data,dataBefore.data(),0xe8);
        events.clear();ioSleeps=sleepsBefore;waitStep=0;
        switch(kind){
        case 0:msm2::fs::AssetIoThread(worker.data(),state,port);r2=0;break;
        case 1:msm2::fs::LooseIoThread(worker.data(),state,inputs,port);r2=0;break;
        case 2:msm2::fs::ResolveIoThread(worker.data(),state,port);r2=0;break;
        default:r2=msm2::fs::ResolveReads(worker.data(),bucket,completed,state,port);break;
        }
        if(kind<3)r1=0;  // thread procedures return 30835e0's pass-through, recorded as an exit event
        Require(r1==r2,"result");
        Require(events==nativeEvents,"ring/condition/handler/dispatch/exit calls");
        Require(worker==nativeWorker&&pool==nativePool&&statuses==nativeStatus,"worker, rings, messages and read statuses");
        Require(!std::memcmp(portData.b,nativeData.data(),0xe8),"bb8ee98 untouched alike");
        handled+=std::count_if(nativeEvents.begin(),nativeEvents.end(),[](const std::string& e){return e.starts_with("handle")||e.starts_with("dispatch")||e.starts_with("loose");});
        ++kinds[kind];
    }
    std::printf("io: 60000 roots (asset %llu loose %llu resolve-thread %llu resolve %llu), %llu handler/dispatch/loose calls, %llu sleeps\n",
        (unsigned long long)kinds[0],(unsigned long long)kinds[1],(unsigned long long)kinds[2],(unsigned long long)kinds[3],
        (unsigned long long)handled,(unsigned long long)ioSleeps);
}

// --- 2a43c80 language archives and 3082af0 ---
MSABI int CrtLower(int c){return c>='A'&&c<='Z'?c+32:c;}
MSABI uint8_t NOpenArchive(void* w,int32_t index){
    const char* name=reinterpret_cast<const char*>(Read<const uint8_t*>(w,0x58)+int64_t(index)*0x42);
    std::string n(name);const auto slash=n.rfind('\\');Log("lib "+(slash==std::string::npos?n:n.substr(slash+1)));return 0;
}
struct LanguagePort final : msm2::fs::FileSystemServices {
    bool InitializeSection(void*,uint32_t) override {throw std::runtime_error("unused");}
    void InitializeCondition(void*) override {throw std::runtime_error("unused");}
    void Lock(void*) override {throw std::runtime_error("unused");}
    void Unlock(void*) override {throw std::runtime_error("unused");}
    void Wake(void*) override {throw std::runtime_error("unused");}
    void WakeAll(void*) override {throw std::runtime_error("unused");}
    void Sleep(void*,void*) override {throw std::runtime_error("unused");}
    int64_t Counter() override {throw std::runtime_error("unused");}
    void* CreateSystem() override {throw std::runtime_error("unused");}
    void SetErrorCallback(uint64_t,uint8_t,void*) override {throw std::runtime_error("unused");}
    void* CreateQueue(void*,const Queue&) override {throw std::runtime_error("unused");}
    // OpenArchive's first IO-system open names the archive; its result decides vf16's.
    uint32_t OpenIoFile(void*,const char* path) override {
        std::string p(path);const auto slash=p.rfind('\\');Log("lib "+p.substr(slash+1));return 0;
    }
    uint64_t IoFileBytes(void*,uint32_t) override {throw std::runtime_error("unused");}
    uint64_t ReadMemory(void*,void*,uint32_t,uint32_t,uint32_t,uint32_t*,uint8_t) override {throw std::runtime_error("unused");}
    uint64_t ReadObject(void*,void*,uint32_t,const void*,uint32_t,uint32_t,uint32_t,uint32_t*) override {throw std::runtime_error("unused");}
    uint64_t Signal(void*,void*,void*,uint64_t) override {throw std::runtime_error("unused");}
    void Submit(void*) override {throw std::runtime_error("unused");}
    uint32_t WaitAny(void* const*,uint32_t) override {throw std::runtime_error("unused");}
    void* AllocatePermanent(uint64_t,uint32_t,const char*) override {throw std::runtime_error("unused");}
    void* AllocateObject(uint64_t) override {throw std::runtime_error("unused");}
    void LabelFailure() override {throw std::runtime_error("unused");}
    const char* ModuleDirectory() override {throw std::runtime_error("unused");}
    int64_t OpenFile(const char*) override {throw std::runtime_error("unused");}
    int64_t FileSize(int64_t) override {throw std::runtime_error("unused");}
    void ReadFile(int64_t,void*,uint32_t) override {throw std::runtime_error("unused");}
    void SeekFile(int64_t,int64_t) override {throw std::runtime_error("unused");}
    void CloseFile(int64_t) override {throw std::runtime_error("unused");}
    bool FileExists(const char*) override {throw std::runtime_error("unused");}
    void InitializeHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,uint64_t,uint64_t,const char*,uint8_t) override {throw std::runtime_error("unused");}
    void* AllocateHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,const char*) override {throw std::runtime_error("unused");}
    void* AllocateMain(uint64_t,const char*) override {throw std::runtime_error("unused");}
    uint64_t Budget(const char*) override {throw std::runtime_error("unused");}
    void RingSize(uint32_t) override {throw std::runtime_error("unused");}
    uint32_t CreateThread(uint32_t,void*,uint32_t,const char*) override {throw std::runtime_error("unused");}
    void* CreateEvent() override {throw std::runtime_error("unused");}
    void HandleAssetRequest(void*,uint8_t*) override {throw std::runtime_error("unused");}
    bool DispatchReads(void*,uint8_t,const void*,uint32_t) override {throw std::runtime_error("unused");}
    uint8_t LooseRead(void*,void*,uint32_t,uint64_t,uint32_t) override {throw std::runtime_error("unused");}
    void ExitThread() override {throw std::runtime_error("unused");}
    // 2a42eb0's boundaries, not reached here.
    uint32_t CurrentThreadId() override {throw std::runtime_error("unused");}
    bool ArchiveOpen(void*,int32_t) override {throw std::runtime_error("unused");}
    uint8_t LoadCallback(uint64_t,void*,const void*,void*) override {throw std::runtime_error("unused");}
    bool TryLock(void*) override {throw std::runtime_error("unused");}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("unused");}
};
void Languages(){
    exe->set_import("api-ms-win-crt-string-l1-1-0.dll!tolower",reinterpret_cast<void*>(CrtLower));
    const auto find=reinterpret_cast<const char*(MSABI*)(const char*,const char*)>(exe->at(0x3082af0));
    for(unsigned trial=0;trial<300000;++trial){
        static constexpr char a[]="abAB screnRadSCREEN";
        std::string t,p;for(unsigned i=Random()%24;i;--i)t+=a[Random()%(sizeof a-1)];
        for(unsigned i=Random()%6;i;--i)p+=a[Random()%(sizeof a-1)];
        if(trial%5==0)p="screenreader";
        if(trial%7==0)t.insert(Random()%(t.size()+1),"ScreenReader");
        const char* n=find(t.c_str(),p.c_str());const char* q=msm2::fs::FindIgnoringCase(t.c_str(),p.c_str());
        Require((n?n-t.c_str():-1)==(q?q-t.c_str():-1),"3082af0 position");
    }
    exe->patch_jump(0x2a44050,reinterpret_cast<void*>(NOpenArchive));
    const auto language=reinterpret_cast<uint8_t(MSABI*)(void*,uint32_t)>(exe->at(0x2a43c80));
    LanguagePort port;
    msm2::fs::FileSystemData data;msm2::fs::FileSystemHeaps heaps;msm2::fs::StreamingData stream;msm2::fs::VersionLabels labels;
    msm2::fs::FileSystemState state{data,heaps,stream,labels};
    std::vector<uint8_t> archives(0x42*40);std::array<uint32_t,40> handles{};std::array<uint64_t,40> bases{};
    uint64_t opened=0;
    for(unsigned trial=0;trial<50000;++trial){
        const uint32_t count=uint32_t(Random()%40);
        for(uint32_t i=0;i<count;++i){
            uint8_t* r=archives.data()+i*0x42;std::memset(r,0,0x42);
            static const char* names[]={"","d\\a1","d\\ScreenReader_fr","d\\lang_fr","d\\SCREENREADER","d\\b"};
            std::strcpy(reinterpret_cast<char*>(r),names[Random()%6]);
            r[0x40]=uint8_t(Random()%4==0);r[0x41]=uint8_t(Random()%5);
        }
        Write(worker.data(),0x58,archives.data());Write<uint32_t>(worker.data(),0x60,count);
        Write(worker.data(),0x78,handles.data());Write(worker.data(),0x80,bases.data());
        std::strcpy(reinterpret_cast<char*>(worker.data()+0x348),"base");
        const uint32_t lang=uint32_t(Random()%5);
        events.clear();const uint8_t r1=language(worker.data(),lang);
        const auto native=events;
        events.clear();const bool r2=msm2::fs::OpenLanguageArchive(worker.data(),lang,state,port);
        // vf16's own opens are covered by file_system_oracle; here the archive chosen and the result decide.
        Require(native==events,"2a43c80 archive choice");
        Require(bool(r1)==r2,"2a43c80 result");
        opened+=!native.empty();
    }
    std::printf("languages: 300000 3082af0 roots, 50000 2a43c80 roots (%llu chose an archive)\n",(unsigned long long)opened);
}
}  // namespace
int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto image=ts::PeImage::load(dir+"/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* name:{"memcpy","memmove","memset"})
            if(image.iat.contains(std::string("vcruntime140.dll!")+name))image.set_import(std::string("vcruntime140.dll!")+name,reinterpret_cast<void*>(crt.export_va(name)));
        Threads();Io();Languages();
        std::printf("FileSystem IO: %llu checks0\n",(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"file system io: %s\n",e.what());return 1;}
}
