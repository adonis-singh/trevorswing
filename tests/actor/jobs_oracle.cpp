// Intact 31f35e0/2a6ded0 (CPU detection, thread topology), the JobScheduler 2a6c1e0..2a6f080 (static construction,
// 2a6cef0/2a6d030 startup, the worker loop 2a6d3f0/2a6d700, submission 2a6e750/2a6e490/2a6de80, scheduling
// 2a6db80, completion 2a6d800, dependency lists 2a6d8f0/2a6e3c0, waits and helping 2a6eb60/2a6ec40/2a6c950/
// 2a6caf0/2a6cc60/2a6c780, idle 2a6ea90, frame reset 2a6c4d0, shutdown 2a6e690, TLS queries), the bec7150 queue
// (2bfe080/2bfc880/2bfe980/2bfc6d0/2bfec70/2bfecb0) and 2c8dce0 against msm2::jobs over the same .bss memory.
// Every OS call and the scheduler's callees outside the module are controlled and logged identically for both
// sides; the original runs first from a snapshot, the port runs from the same snapshot, then every byte of the
// scheduler, its job/ready/list arrays, the queue, TLS, MXCSR and the call logs are compared.
// Single thread: a blocking call (condition sleep, event wait, spin, main-thread query) stands for the other
// threads acting, by a scripted step that both sides receive at the same call index.
#include "msm2/jobs.h"
#include "pe.h"
#include <array>
#include <atomic>
#include <asm/prctl.h>
#include <cpuid.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>
#include <xmmintrin.h>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x4a6f625363686564ull,opRng=1;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
uint64_t OpRandom(){opRng^=opRng<<13;opRng^=opRng>>7;opRng^=opRng<<17;return opRng;}
void Require(bool value,const std::string& reason){++checks;if(!value)throw std::runtime_error(reason);}
ts::PeImage* exe;uint64_t B;
std::vector<std::string> events;
void L(const std::string& e){events.push_back(e);}
std::string H(uint64_t v){char b[32];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}
std::string P(const void* p){return H(reinterpret_cast<uint64_t>(p));}
using namespace msm2::jobs;
Scheduler& S(){return *reinterpret_cast<Scheduler*>(exe->at(kSchedulerRva));}
CpuInfo& Cpu(){return *reinterpret_cast<CpuInfo*>(exe->at(kCpuInfoRva));}
Affinity& Aff(){return *reinterpret_cast<Affinity*>(exe->at(kAffinityRva));}
JobQueue& Jq(){return *reinterpret_cast<JobQueue*>(exe->at(kJobQueueRva));}
uint8_t* Q(uint32_t q){return S().b+kQueue[q];}

// ---- arena, TLS, counters ----
uint8_t* arena;uint64_t arenaUsed=0;constexpr uint64_t kArena=96ull<<20;
void* Bump(uint64_t bytes,uint64_t alignment){
    if(!alignment)alignment=1;
    uint64_t at=(reinterpret_cast<uint64_t>(arena)+arenaUsed+alignment-1)&~(alignment-1);
    arenaUsed=at+bytes-reinterpret_cast<uint64_t>(arena);
    if(arenaUsed>kArena)throw std::runtime_error("arena");
    return reinterpret_cast<void*>(at);
}
alignas(16) std::array<uint8_t,0x200> tls;alignas(16) std::array<uint64_t,8> tlsArray;alignas(16) std::array<uint8_t,0x100> teb;
uint64_t eventCounter=0x1000,threadCounter=100;int64_t qpc=0;
bool mainThread=true,scratchFail=false,pumpResult=false,portMode=false;
int sleepForResult=1,tryResult=1;
// The scripted "other threads" of the current operation.
struct Script {
    uint8_t* target=nullptr;  // job being waited for
    bool all=false;           // act on every used job instead
    int calls=0,flagAt=1000000,completeAt=1000000;
    int renderAt=1000000;volatile int32_t* render=nullptr;
} script;
void Complete(uint8_t* job){Write<int32_t>(job,0x9c,Read<int32_t>(job,0xa0));Write<int32_t>(job,0x20,0);}
void ForUsed(const std::function<void(uint8_t*)>& f);
void Step(){
    ++script.calls;
    if(script.target&&script.calls>=script.flagAt)Write(script.target,0x94,Read<uint32_t>(script.target,0x94)|4);
    if(script.target&&script.calls>=script.completeAt)Complete(script.target);
    if(script.all&&script.calls>=script.flagAt)ForUsed([](uint8_t* j){Write(j,0x94,Read<uint32_t>(j,0x94)|4);});
    if(script.all&&script.calls>=script.completeAt)ForUsed([](uint8_t* j){Complete(j);});
    if(script.render&&script.calls>=script.renderAt)*script.render=1;
}
void ForUsed(const std::function<void(uint8_t*)>& f){
    for(uint32_t q=0;q<2;++q){
        uint8_t* jobs=Read<uint8_t*>(Q(q),0x508);
        for(int32_t i=0;jobs&&i<Read<int32_t>(Q(q),0x514);++i)f(jobs+i*0xc0);
    }
}
uint8_t* JobOfEvent(uint64_t event){
    for(uint32_t q=0;q<2;++q){
        uint8_t* jobs=Read<uint8_t*>(Q(q),0x508);
        if(!jobs)continue;
        for(uint32_t i=0;i<Read<uint32_t>(Q(q),0x510);++i)if(Read<uint64_t>(jobs,i*0xc0+0x28)==event)return jobs+i*0xc0;
    }
    return nullptr;
}

// ---- controlled OS calls (both sides log the same text) ----
MSABI int NInitCs(void* cs,uint32_t spin){L("initcs "+P(cs)+" "+H(spin));return 1;}
MSABI void NEnter(void* cs){L("enter "+P(cs));}
MSABI void NLeave(void* cs){L("leave "+P(cs));}
MSABI int NTryEnter(void* cs){L("tryenter "+P(cs));Step();return tryResult;}
MSABI void NDeleteCs(void* cs){L("deletecs "+P(cs));}
MSABI void NInitCv(void* cv){L("initcv "+P(cv));}
MSABI void NWake(void* cv){L("wake "+P(cv));}
MSABI void NWakeAll(void* cv){L("wakeall "+P(cv));}
void SleepAction(void* cv){
    for(uint32_t q=0;q<2;++q){
        if(cv==Q(q)+0x518)Q(q)[0x5a0]=1;  // a worker's sleep: the scheduler shuts down
        if(cv==Q(q)+0x520)for(int32_t w=0;w<Read<int32_t>(Q(q),0x500);++w)Write(Q(q),w*0x50+0x48,Read<int32_t>(Q(q),0x534));
    }
    Step();
}
MSABI int NSleepCv(void* cv,void* cs,uint32_t ms){
    L("sleep "+P(cv)+" "+P(cs)+" "+H(ms));SleepAction(cv);
    return ms==0xffffffffu?1:sleepForResult;
}
MSABI void* NCreateEvent(void* attributes,int manual,int initial,const wchar_t* name){
    L("createevent "+P(attributes)+" "+std::to_string(manual)+" "+std::to_string(initial)+" "+std::to_string(name&&name[0]));
    return reinterpret_cast<void*>(++eventCounter);
}
MSABI int NSetEvent(void* e){L("setevent "+P(e));return 1;}
MSABI int NResetEvent(void* e){L("resetevent "+P(e));return 1;}
MSABI uint32_t NWaitSingle(void* e,uint32_t ms){
    L("wait "+P(e)+" "+H(ms));
    if(uint8_t* job=JobOfEvent(reinterpret_cast<uint64_t>(e)))Complete(job);
    Step();return 0;
}
MSABI void* NCurrentThread(){return reinterpret_cast<void*>(intptr_t(-2));}
MSABI int NPriority(void* h,int p){L("priority "+P(h)+" "+std::to_string(p));return 1;}
MSABI size_t NMbstowcs(size_t* converted,wchar_t* out,size_t size,const char* in,size_t count){
    (void)count;size_t n=0;for(;in[n]&&n+1<size;++n)out[n]=wchar_t(uint8_t(in[n]));out[n]=0;if(converted)*converted=n+1;return 0;
}
MSABI void* NVirtualAlloc(void* address,uint64_t bytes,uint32_t type,uint32_t protect){
    L("virtualalloc "+P(address)+" "+H(bytes)+" "+H(type)+" "+H(protect));return address?address:Bump(bytes,0x1000);
}
MSABI int NVirtualFree(void* address,uint64_t bytes,uint32_t type){L("virtualfree "+P(address)+" "+H(bytes)+" "+H(type));return 1;}
MSABI uint32_t NLastError(){L("lasterror");return 0;}
MSABI int NQpc(int64_t* out){*out=(qpc+=1000);L("qpc");return 1;}
// Patched internal callees.
MSABI void* NAlloc(uint64_t bytes,uint32_t alignment,const char* name){L("alloc "+H(bytes)+" "+H(alignment)+" "+P(name));return Bump(bytes,alignment);}
MSABI void NRecord(const char* name,uint64_t bytes){L("record "+P(name)+" "+H(bytes));}
MSABI uint64_t NCreateThread(uint64_t procedure,uint64_t argument,uint64_t stack,const char* name,int32_t priority,int32_t affinity){
    L("thread "+H(procedure-B)+" "+H(argument)+" "+H(stack)+" "+P(name)+" "+std::to_string(priority)+" "+std::to_string(affinity));
    return ++threadCounter;
}
MSABI uint64_t NExitThread(uint64_t value){L("exitthread "+H(value));return value;}
MSABI void NWaitThread(uint64_t id){L("waitthread "+H(id));}
MSABI uint8_t NIsMain(){L("ismain");Step();return mainThread;}
MSABI void NSpin(){L("spin");Step();}
MSABI void* NBeginScratch(void* scope){L("beginscratch");return scope;}
MSABI void* NScratchAlloc(uint64_t bytes,uint64_t alignment,uint64_t){L("scratchalloc "+H(bytes)+" "+H(alignment));return scratchFail?nullptr:Bump(64,alignment);}
MSABI void NEndScratch(void*){L("endscratch");}
MSABI void NEndFrameHook(void* object){L("endframehook "+P(object));}
MSABI void NReleaseItem(void* item){L("releaseitem "+P(item));}
MSABI uint8_t NPump(){L("pump");return pumpResult;}
MSABI double NFrequency(){return 1e7;}
// Logger c1c4938: vf9 (+0x48) is (logger, category, format, %d argument).
MSABI void NLog(void*,const char* category,const char* format,uint64_t value){
    const uint64_t f=reinterpret_cast<uint64_t>(format)-B;
    L("log "+H(reinterpret_cast<uint64_t>(category)-B)+" "+H(f)+((f==0x5d39d80||f==0x5d39db0)?" "+std::to_string(int32_t(value)):""));
}
void* loggerVtable[16];struct {void** vtable;} logger;
// GetLogicalProcessorInformationEx and _Thrd_hardware_concurrency.
std::map<uint32_t,std::vector<uint8_t>> relations;std::map<uint32_t,bool> failing;uint32_t concurrency=8;
MSABI int NGlpi(uint32_t relation,void* buffer,uint32_t* length){
    const auto& r=relations[relation];
    L("glpi "+std::to_string(relation)+" "+std::to_string(buffer!=nullptr)+" "+std::to_string(*length));
    if(!buffer||*length<r.size()){*length=uint32_t(r.size());return 0;}
    if(failing[relation])return 0;
    std::memcpy(buffer,r.data(),r.size());*length=uint32_t(r.size());return 1;
}
MSABI uint32_t NConcurrency(){L("concurrency");return concurrency;}

// ---- job functions ----
using NativeComplete=void(MSABI*)(uint8_t*);
using NativeSubmit=uint64_t(MSABI*)(Descriptor*);
struct PortSide;PortSide* portSide;
void PortComplete(uint8_t* job);uint64_t PortSubmit(Descriptor& d);
// job+0x30: behaviour (0 nothing, 1 one item, 2 all items, 3 submit a child), job+0x38 child flags.
MSABI uint64_t NJob(uint8_t* job,void* stack,uint64_t bytes,uint32_t worker){
    L("job "+H(Read<uint64_t>(job,0))+" "+P(stack)+" "+H(uint32_t(bytes))+" "+std::to_string(int32_t(worker)));
    const uint8_t behaviour=job[0x30];
    if(behaviour==3){
        Descriptor d;std::memset(d.b,0,sizeof d.b);
        Write<uint64_t>(d.b,0,reinterpret_cast<uint64_t>(&NJob));Write<int32_t>(d.b,0x10,1);d.b[0x18]=2;
        Write<uint32_t>(d.b,0x70,Read<uint32_t>(S().b,0x20));Write<uint32_t>(d.b,0x74,job[0x38]&1);
        Write<uint64_t>(d.b,0x80,Read<uint64_t>(job,0));
        const uint64_t child=portMode?PortSubmit(d):reinterpret_cast<NativeSubmit>(exe->at(0x2a6e740))(&d);
        L("child "+H(child));
    }
    if(!behaviour)return 0;
    const int32_t items=Read<int32_t>(job,0xa0);
    int32_t done=0;
    for(;;){
        const int32_t i=std::atomic_ref<int32_t>(*reinterpret_cast<int32_t*>(job+0x98)).fetch_add(1);
        if(i>=items)break;
        ++done;
        if(behaviour!=2)break;
    }
    if(!done)return 0;
    const int32_t before=std::atomic_ref<int32_t>(*reinterpret_cast<int32_t*>(job+0x9c)).fetch_add(done);
    if(before<items&&before+done>=items){
        if(portMode)PortComplete(job);else reinterpret_cast<NativeComplete>(exe->at(0x2a6d800))(job);
    }
    return 0;
}

// ---- the port's services: the same controlled calls ----
struct Topo final : TopologyServices {
    bool ProcessorInformation(uint32_t relation,void* buffer,uint32_t& length) override {return NGlpi(relation,buffer,&length);}
    void Cpuid(uint32_t leaf,uint32_t subleaf,uint32_t r[4]) override {__cpuid_count(leaf,subleaf,r[0],r[1],r[2],r[3]);}
    uint32_t HardwareConcurrency() override {return NConcurrency();}
    void Log(uint32_t format,int32_t value) override {NLog(nullptr,reinterpret_cast<const char*>(B+0x5d39da0),reinterpret_cast<const char*>(B+format),uint32_t(value));}
    void MissingCpuFeature(uint32_t key,bool terminate) override {L("missing "+H(key)+" "+std::to_string(terminate));}
};
struct NativeEnv final : msm2::scratch::Env {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("scratch division fault");}
    void* AllocateVirtual(void* a,uint64_t n,uint32_t t,uint32_t p) override {return NVirtualAlloc(a,n,t,p);}
    int32_t FreeVirtual(void* a,uint64_t n,uint32_t t) override {return NVirtualFree(a,n,t);}
    uint32_t LastError() override {return NLastError();}
    void ReserveFailure(uint32_t,const char*,uint32_t) override {throw std::runtime_error("unused");}
    void DecommitFailure(void*,uint32_t,uint32_t) override {throw std::runtime_error("unused");}
    void ReleaseFailure(void*,uint32_t) override {throw std::runtime_error("unused");}
};
struct PortSide final : SchedulerServices,JobQueueServices,RenderWaitServices {
    void* AllocatePermanent(uint64_t bytes,uint64_t alignment,const char* name) override {return NAlloc(bytes,uint32_t(alignment),name);}
    // 31341e0/3133f50 run as their ports over the same controlled VirtualAlloc (the originals stay intact).
    void* ReservePages(uint64_t page,uint64_t pages,uint32_t flags,const char* name) override {NativeEnv env;return msm2::settings::ReserveMemoryPages(page,pages,flags,name,env);}
    bool CommitPages(void* a,uint64_t page,uint64_t pages,uint32_t flags,const char*) override {NativeEnv env;return msm2::settings::CommitMemoryPages(a,page,pages,flags,env);}
    void RecordAllocation(const char* name,uint64_t bytes) override {NRecord(name,bytes);}
    void SetMainThreadPriority(uint32_t index) override {NPriority(NCurrentThread(),Read<int32_t>(exe->at(0xa018ca0),index*4));}
    uint64_t CreateThread(uint32_t procedure,uint64_t argument,uint64_t stack,const char* name,int32_t priority,int32_t affinity) override {
        return NCreateThread(B+procedure,argument,stack,name,priority,affinity);
    }
    void ExitThread() override {NExitThread(0xffffffffull);}
    void WaitThread(uint64_t id) override {NWaitThread(id);}
    void InitializeSection(void* s,uint32_t spin) override {NInitCs(s,spin);}
    void DeleteSection(void* s) override {NDeleteCs(s);}
    void Enter(void* s) override {NEnter(s);}
    void Leave(void* s) override {NLeave(s);}
    bool TryEnter(void* s) override {return NTryEnter(s);}
    void InitializeCondition(void* c) override {NInitCv(c);}
    void Wake(void* c) override {NWake(c);}
    void WakeAll(void* c) override {NWakeAll(c);}
    void Sleep(void* c,void* s) override {NSleepCv(c,s,0xffffffffu);}
    bool SleepFor(void* c,void* s,uint32_t ms) override {return NSleepCv(c,s,ms);}
    bool CreateEvent(void** e) override {*e=NCreateEvent(nullptr,1,0,L"");return *e!=nullptr;}
    void SetEvent(void* e) override {NSetEvent(e);}
    void ResetEvent(void* e) override {NResetEvent(e);}
    void WaitEvent(void* e) override {NWaitSingle(e,0xffffffffu);}
    void Spin() override {NSpin();}
    bool IsMainThread() override {return NIsMain();}
    uint8_t* ModuleTls() override {return tls.data();}
    void RunJob(uint64_t function,uint8_t* job,void* stack,uint32_t bytes,uint32_t worker) override {
        if(function==B+0x2bfc880){FlushJob(job,*exe->at(0xc143be5),S(),*this,*this);return;}
        reinterpret_cast<uint64_t(MSABI*)(uint8_t*,void*,uint64_t,uint32_t)>(function)(job,stack,bytes,worker);
    }
    msm2::scratch::Scope* BeginScratch(msm2::scratch::Scope& s) override {return static_cast<msm2::scratch::Scope*>(NBeginScratch(&s));}
    void* AllocateScratch(uint64_t bytes,uint64_t alignment) override {return NScratchAlloc(bytes,alignment,0);}
    void EndScratch(msm2::scratch::Scope& s) override {NEndScratch(&s);}
    void EndFrameHook() override {NEndFrameHook(exe->at(0xbb51c20));}
    void ReleaseItem(void* item) override {NReleaseItem(item);}
    int64_t Counter() override {int64_t v;NQpc(&v);return v;}
    double Frequency() override {return NFrequency();}
    bool PumpQuit() override {return NPump();}
};
void PortComplete(uint8_t* job){Complete(S(),job,*portSide);}
uint64_t PortSubmit(Descriptor& d){return Submit(S(),d,1,*portSide);}

// ---- snapshots ----
struct Region {uint8_t* at;uint64_t bytes;};
Region extra{nullptr,0};  // an operation's own record outside the scheduler
bool bare=false;         // the scheduler image holds no arrays (random bytes)
std::vector<Region> Regions(){
    std::vector<Region> r{{exe->at(kSchedulerRva),sizeof(Scheduler)},{exe->at(kCpuInfoRva),sizeof(CpuInfo)},
        {exe->at(kAffinityRva),sizeof(Affinity)},{exe->at(kJobQueueRva),sizeof(JobQueue)},{tls.data(),tls.size()},
        {exe->at(0xc0b3c60),0x30},{exe->at(0xc0b4c14),4},{exe->at(0xbd53ce0),8}};
    if(extra.at)r.push_back(extra);
    if(bare)return r;
    if(uint8_t* app=Read<uint8_t*>(exe->at(0xbd53ce0),0);app&&app>=arena&&app<arena+kArena)r.push_back({app+0x8a8,8});
    for(uint32_t q=0;q<2;++q){
        const uint32_t cap=Read<uint32_t>(Q(q),0x510);
        if(uint8_t* jobs=Read<uint8_t*>(Q(q),0x508))r.push_back({jobs,uint64_t(cap)*0xc0});
        if(uint8_t* ready=Read<uint8_t*>(Q(q),0x528))r.push_back({ready,(uint64_t(cap)*8+0x7f)&~0x7full});
    }
    for(uint32_t k=0;k<4;++k)if(uint8_t* a=Read<uint8_t*>(S().b,0xb90+(k<2?k*8:0x18+(k-2)*8)))
        r.push_back({a,uint64_t(Read<uint32_t>(S().b,0xb90+(k<2?0x14:0x2c)))*8});
    return r;
}
struct State {std::vector<Region> regions;std::vector<std::vector<uint8_t>> bytes;uint64_t arenaUsed,events,threads;int64_t qpc;uint32_t mxcsr;};
State Capture(){
    State s{Regions(),{},arenaUsed,eventCounter,threadCounter,qpc,_mm_getcsr()};
    for(auto& r:s.regions)s.bytes.emplace_back(r.at,r.at+r.bytes);
    return s;
}
void Apply(const State& s){
    for(size_t i=0;i<s.regions.size();++i)std::memcpy(s.regions[i].at,s.bytes[i].data(),s.bytes[i].size());
    arenaUsed=s.arenaUsed;eventCounter=s.events;threadCounter=s.threads;qpc=s.qpc;_mm_setcsr(s.mxcsr);
}
// Native stack garbage reaching job bytes is cleared on both sides before comparing (the port writes zero).
std::vector<std::pair<uint8_t*,uint64_t>> ignored;
void Mask(State& s){
    for(auto [at,n]:ignored)for(size_t i=0;i<s.regions.size();++i){
        auto& r=s.regions[i];
        if(at>=r.at&&at+n<=r.at+r.bytes)std::memset(s.bytes[i].data()+(at-r.at),0,n);
    }
}
uint64_t ops=0;
std::map<std::string,uint64_t> eventKinds;
std::map<std::string,uint64_t> opCounts;
// Runs `native` then `port` from the same state and compares; keeps the native result.
template<class N,class Pt> void Compare(const char* name,N native,Pt port,const std::function<void()>& setup={}){
    if(std::getenv("JOBS_TRACE"))std::fprintf(stderr,"op %s\n",name);
    const State before=Capture();
    const uint64_t seed=Random();
    auto run=[&](bool isPort,auto&& f){
        events.clear();opRng=seed;portMode=isPort;script=Script{};if(setup)setup();
        const uint64_t result=f();
        return std::pair{result,events};
    };
    auto [nr,ne]=run(false,native);
    for(const auto& e:ne){
        std::string k=e.substr(0,e.find(' '));
        if(k=="log")k=e.substr(0,e.find(' ',e.find(' ',4)+1));
        ++eventKinds[k];
    }
    const State nRaw=Capture();
    Apply(before);
    auto [pr,pe]=run(true,port);
    State n=nRaw,p=Capture();
    Mask(n);Mask(p);ignored.clear();
    ++ops;++opCounts[name];
    if(ne!=pe){
        size_t i=0;while(i<ne.size()&&i<pe.size()&&ne[i]==pe[i])++i;
        std::fprintf(stderr,"%s: logs differ at %zu: native '%s' port '%s' (%zu/%zu)\n",name,i,i<ne.size()?ne[i].c_str():"-",i<pe.size()?pe[i].c_str():"-",ne.size(),pe.size());
    }
    Require(ne==pe,std::string(name)+" call log");
    if(nr!=pr)std::fprintf(stderr,"%s: result native %llx port %llx\n",name,(unsigned long long)nr,(unsigned long long)pr);
    Require(nr==pr,std::string(name)+" result");
    Require(n.arenaUsed==p.arenaUsed&&n.events==p.events&&n.threads==p.threads&&n.qpc==p.qpc,std::string(name)+" counters");
    Require(n.mxcsr==p.mxcsr,std::string(name)+" mxcsr");
    Require(n.regions.size()==p.regions.size(),std::string(name)+" regions");
    for(size_t i=0;i<n.regions.size();++i){
        if(n.bytes[i]!=p.bytes[i]){
            size_t k=0;while(n.bytes[i][k]==p.bytes[i][k])++k;
            std::fprintf(stderr,"%s: region %zu (%p) differs at +%zx: native %02x port %02x\n",name,i,(void*)n.regions[i].at,k,n.bytes[i][k],p.bytes[i][k]);
        }
        Require(n.bytes[i]==p.bytes[i],std::string(name)+" memory");
    }
    Apply(nRaw);
}
}  // namespace

namespace {
template<class F> F* Fn(uint32_t rva){return reinterpret_cast<F*>(exe->at(rva));}
using V0=MSABI void();using U8_0=MSABI uint8_t();
std::vector<uint8_t> Record(uint32_t relation,uint32_t size){std::vector<uint8_t> r(size,0);Write(r.data(),0,relation);Write(r.data(),4,size);return r;}
void Append(std::vector<uint8_t>& to,const std::vector<uint8_t>& r){to.insert(to.end(),r.begin(),r.end());}
uint64_t RandomMask(){uint64_t m=0;const int bits=1+int(Random()%3);for(int i=0;i<bits;++i)m|=1ull<<(Random()%64);return m;}
void RandomTopology(){
    relations.clear();failing.clear();
    auto g=Record(4,0x50);Write<uint16_t>(g.data(),8,1);Write<uint16_t>(g.data(),0xa,1);
    const uint8_t active=uint8_t(1+Random()%64);g[0x20]=active;g[0x21]=active;Write(g.data(),0x48,Random());
    relations[4]=g;
    std::vector<uint8_t> cores,caches;
    const bool smtAll=Random()%2,hybrid=Random()%3==0;
    for(uint32_t i=0,n=uint32_t(1+Random()%40);i<n;++i){
        auto c=Record(0,0x30);
        c[8]=uint8_t(smtAll?1:Random()%3);c[9]=uint8_t(hybrid?Random()%2:0);
        Write<uint16_t>(c.data(),0x1e,1);Write(c.data(),0x20,RandomMask());
        Write<uint16_t>(c.data(),0x28,uint16_t(Random()%8==0?Random()%8:0));
        Append(cores,c);
    }
    for(uint32_t i=0,n=uint32_t(Random()%24);i<n;++i){
        auto c=Record(2,0x38);
        c[8]=uint8_t(1+Random()%3);c[9]=8;Write<uint16_t>(c.data(),0xa,64);Write<uint32_t>(c.data(),0xc,uint32_t(Random()));
        Write<uint32_t>(c.data(),0x10,uint32_t(Random()%4));Write(c.data(),0x28,RandomMask());
        Append(caches,c);
    }
    relations[0]=cores;relations[2]=caches;
    for(uint32_t r:{4u,0u,2u})failing[r]=Random()%25==0;
}
void RandomCpuImage(){
    for(auto& b:Cpu().b)b=uint8_t(Random());
    // Plausible counters so the topology modes are reached.
    Write<uint32_t>(Cpu().b,8,uint32_t(Random()%40));Write<uint32_t>(Cpu().b,0x10,uint32_t(Random()%20));
    Cpu().b[0x18]=uint8_t(Random()%2);Cpu().b[0x19]=uint8_t(Random()%2);Write<uint32_t>(Cpu().b,0x1c,uint32_t(Random()%5));
    Cpu().b[0x2a]=uint8_t(Random()%3==0?0:1);
}
std::vector<uint64_t> handles;
uint64_t PickHandle(){
    const uint64_t r=Random()%10;
    if(r<6&&!handles.empty())return handles[Random()%handles.size()];
    if(r<8)return 0;
    return Random();
}
uint8_t* PickJob(){
    for(int k=0;k<8&&!handles.empty();++k)if(uint8_t* j=Resolve(S(),handles[Random()%handles.size()]))return j;
    return nullptr;
}
uint32_t PickMask(){
    const uint8_t* g=S().b;
    switch(Random()%6){case 0:return Read<uint32_t>(g,0x20);case 1:return Read<uint32_t>(g,0x18);case 2:return Read<uint32_t>(g,0x1c);
        case 3:return Read<uint32_t>(g,0x14);case 4:return Read<uint32_t>(g,0x28);default:return uint32_t(Random());}
}
Descriptor RandomDescriptor(){
    Descriptor d;for(auto& b:d.b)b=uint8_t(Random());
    Write<uint64_t>(d.b,0,reinterpret_cast<uint64_t>(&NJob));
    Write<int32_t>(d.b,0x10,int32_t(Random()%4));
    d.b[0x18]=uint8_t(Random()%8==0?3:Random()%3);d.b[0x20]=uint8_t(Random()%2);
    Write(d.b,0x70,PickMask());Write<uint32_t>(d.b,0x74,uint32_t(Random()%4));
    Write(d.b,0x78,PickHandle());Write(d.b,0x80,PickHandle());
    return d;
}
}  // namespace

int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto image=ts::PeImage::load(dir+"/Spider-Man2.exe");exe=&image;B=image.base;
        arena=static_cast<uint8_t*>(std::aligned_alloc(0x200000,kArena));
        exe->set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount",reinterpret_cast<void*>(NInitCs));
        exe->set_import("kernel32.dll!EnterCriticalSection",reinterpret_cast<void*>(NEnter));
        exe->set_import("kernel32.dll!LeaveCriticalSection",reinterpret_cast<void*>(NLeave));
        exe->set_import("kernel32.dll!TryEnterCriticalSection",reinterpret_cast<void*>(NTryEnter));
        exe->set_import("kernel32.dll!DeleteCriticalSection",reinterpret_cast<void*>(NDeleteCs));
        exe->set_import("kernel32.dll!InitializeConditionVariable",reinterpret_cast<void*>(NInitCv));
        exe->set_import("kernel32.dll!WakeConditionVariable",reinterpret_cast<void*>(NWake));
        exe->set_import("kernel32.dll!WakeAllConditionVariable",reinterpret_cast<void*>(NWakeAll));
        exe->set_import("kernel32.dll!SleepConditionVariableCS",reinterpret_cast<void*>(NSleepCv));
        exe->set_import("kernel32.dll!CreateEventW",reinterpret_cast<void*>(NCreateEvent));
        exe->set_import("kernel32.dll!SetEvent",reinterpret_cast<void*>(NSetEvent));
        exe->set_import("kernel32.dll!ResetEvent",reinterpret_cast<void*>(NResetEvent));
        exe->set_import("kernel32.dll!WaitForSingleObject",reinterpret_cast<void*>(NWaitSingle));
        exe->set_import("kernel32.dll!GetCurrentThread",reinterpret_cast<void*>(NCurrentThread));
        exe->set_import("kernel32.dll!SetThreadPriority",reinterpret_cast<void*>(NPriority));
        exe->set_import("kernel32.dll!QueryPerformanceCounter",reinterpret_cast<void*>(NQpc));
        exe->set_import("kernel32.dll!VirtualAlloc",reinterpret_cast<void*>(NVirtualAlloc));
        exe->set_import("kernel32.dll!VirtualFree",reinterpret_cast<void*>(NVirtualFree));
        exe->set_import("kernel32.dll!GetLastError",reinterpret_cast<void*>(NLastError));
        exe->set_import("kernel32.dll!GetLogicalProcessorInformationEx",reinterpret_cast<void*>(NGlpi));
        exe->set_import("api-ms-win-crt-convert-l1-1-0.dll!mbstowcs_s",reinterpret_cast<void*>(NMbstowcs));
        exe->set_import("msvcp140.dll!_Thrd_hardware_concurrency",reinterpret_cast<void*>(NConcurrency));
        exe->patch_jump(0x2af4460,reinterpret_cast<void*>(NAlloc));
        exe->patch_jump(0x30f7a90,reinterpret_cast<void*>(NRecord));
        exe->patch_jump(0x3083530,reinterpret_cast<void*>(NCreateThread));
        exe->patch_jump(0x30835e0,reinterpret_cast<void*>(NExitThread));
        exe->patch_jump(0x3083ec0,reinterpret_cast<void*>(NWaitThread));
        exe->patch_jump(0x30838d0,reinterpret_cast<void*>(NIsMain));
        exe->patch_jump(0x3083450,reinterpret_cast<void*>(NSpin));
        exe->patch_jump(0x2af35f0,reinterpret_cast<void*>(NBeginScratch));
        exe->patch_jump(0x2af4490,reinterpret_cast<void*>(NScratchAlloc));
        exe->patch_jump(0x2af3660,reinterpret_cast<void*>(NEndScratch));
        exe->patch_jump(0x2a3fc30,reinterpret_cast<void*>(NEndFrameHook));
        exe->patch_jump(0x2afcc80,reinterpret_cast<void*>(NReleaseItem));
        exe->patch_jump(0x2e26f10,reinterpret_cast<void*>(NPump));
        exe->patch_jump(0x315b160,reinterpret_cast<void*>(NFrequency));
        loggerVtable[9]=reinterpret_cast<void*>(NLog);logger.vtable=loggerVtable;
        exe->ref<void*>(0xc1c4938)=&logger;
        for(auto& b:tls)b=0;Write<int32_t>(tls.data(),0x20,-1);Write<int32_t>(tls.data(),0x24,-1);
        tlsArray[Read<uint32_t>(exe->at(0xc349cf0))]=uintptr_t(tls.data());
        Write(teb.data(),0x58,tlsArray.data());
        if(syscall(SYS_arch_prctl,ARCH_SET_GS,teb.data()))throw std::runtime_error("arch_prctl gs");
        Topo topo;PortSide port;portSide=&port;
        const uint32_t mxcsr=_mm_getcsr();

        // 31f35e0 alone.
        for(uint32_t trial=0;trial<20000;++trial){
            RandomTopology();for(auto& b:Cpu().b)b=uint8_t(Random());Cpu().b[0x2a]=uint8_t(Random()%10==0);
            Write<uint32_t>(Cpu().b,0x1c,uint32_t(Random()%8));
            concurrency=uint32_t(1+Random()%64);
            Compare("31f35e0",[&]{Fn<V0>(0x31f35e0)();return uint64_t(0);},[&]{DetectCpu(Cpu(),topo);return uint64_t(0);});
        }
        const SchedulerInputs inputs{Aff(),*exe->at(0xc143c98),*exe->at(0xc1c4882),exe->ref<uint64_t>(0x837c948),
            reinterpret_cast<const char* const*>(exe->at(0x9f10110)),reinterpret_cast<const char*>(B+0x5d39cd8),
            reinterpret_cast<const char*>(B+0x5d39d28),reinterpret_cast<const char*>(B+0x5d39d48),
            reinterpret_cast<const char*>(B+0x5d39d58),{reinterpret_cast<const char*>(B+0x5d39f18),
            reinterpret_cast<const char*>(B+0x5d39f30),reinterpret_cast<const char*>(B+0x5d39f50),reinterpret_cast<const char*>(B+0x5d39f68)}};
        TopologyState topology{Cpu(),Aff(),S(),exe->ref<uint32_t>(kWorkerOverrideRva)};
        const uint32_t sessions=std::getenv("JOBS_SESSIONS")?uint32_t(std::atoi(std::getenv("JOBS_SESSIONS"))):3000;
        for(uint32_t session=0;session<sessions;++session){
            _mm_setcsr(mxcsr);
            for(auto& b:S().b)b=uint8_t(Random());
            bare=true;
            Compare("static",[&]{
                Fn<MSABI void(void*)>(0x2a6c1e0)(Q(0));Fn<MSABI void(void*)>(0x2a6c1e0)(Q(1));
                Fn<MSABI void(void*)>(0x30830c0)(S().b+0xbc0);Fn<MSABI void(void*)>(0x30830c0)(S().b+0xbf0);return uint64_t(0);
            },[&]{ConstructScheduler(S());return uint64_t(0);});
            bare=false;
            std::memset(S().b,0,sizeof S().b);
            std::memset(Jq().b,0,sizeof Jq().b);
            arenaUsed=0;handles.clear();
            RandomTopology();RandomCpuImage();concurrency=uint32_t(1+Random()%64);
            for(auto& b:Aff().b)b=uint8_t(Random());
            Write<int32_t>(S().b,0x2c,int32_t(Random()%8)-1);
            exe->ref<uint32_t>(kWorkerOverrideRva)=Random()%4==0?uint32_t(Random()%40):0;
            Compare("2a6ded0",[&]{return uint64_t(Fn<U8_0>(0x2a6ded0)());},[&]{return uint64_t(InitializeTopology(topology,topo));});
            *exe->at(0xc143c98)=uint8_t(Random()%2);*exe->at(0xc1c4882)=uint8_t(Random()%2);
            const uint32_t capacity=uint32_t(2+Random()%48);
            Compare("2a6cef0",[&]{return uint64_t(Fn<MSABI uint8_t(uint32_t)>(0x2a6cef0)(capacity));},
                    [&]{return uint64_t(InitializeScheduler(S(),capacity,inputs,port));});
            for(uint32_t step=0,steps=uint32_t(50+Random()%250);step<steps;++step){
                const uint32_t op=uint32_t(Random()%40);
                mainThread=Random()%4!=0;scratchFail=Random()%10==0;tryResult=Random()%5!=0;sleepForResult=Random()%2;pumpResult=Random()%2;
                *exe->at(0xc143be4)=uint8_t(Random()%2);*exe->at(0xc143be5)=uint8_t(Random()%2);
                auto scripted=[&](uint8_t* target){return [target]{script.target=target;script.flagAt=1+int(OpRandom()%4);script.completeAt=script.flagAt+1+int(OpRandom()%4);};};
                auto all=[&]{script.all=true;script.flagAt=1+int(OpRandom()%4);script.completeAt=script.flagAt+1+int(OpRandom()%4);};
                if(op<8){
                    Descriptor d=RandomDescriptor();
                    const int32_t refs=Random()%6==0?2:1;
                    uint64_t h=0;
                    Compare("2a6e750",[&]{Descriptor c=d;return h=Fn<MSABI uint64_t(Descriptor*,int32_t)>(0x2a6e750)(&c,refs);},
                            [&]{Descriptor c=d;return Submit(S(),c,refs,port);});
                    if(h)handles.push_back(h);
                } else if(op==8){
                    Descriptor d=RandomDescriptor();uint64_t h=0;
                    Compare("2a6e490",[&]{return h=Fn<MSABI uint64_t(uint64_t,uint64_t,int32_t,const void*,uint32_t,uint32_t,uint64_t)>(0x2a6e490)(
                                Read<uint64_t>(d.b,0),Read<uint64_t>(d.b,8),Read<int32_t>(d.b,0x10),d.b+0x18,Read<uint32_t>(d.b,0x70),Read<uint32_t>(d.b,0x74),Read<uint64_t>(d.b,0x78));},
                            [&]{return SubmitJob(S(),Read<uint64_t>(d.b,0),Read<uint64_t>(d.b,8),Read<int32_t>(d.b,0x10),d.b+0x18,Read<uint32_t>(d.b,0x70),Read<uint32_t>(d.b,0x74),Read<uint64_t>(d.b,0x78),port);});
                    if(h)handles.push_back(h);
                } else if(op==9){
                    const uint64_t dep=PickHandle(),parent=PickHandle();uint64_t h=0;
                    auto mask=[&](uint64_t r){if(uint8_t* j=Resolve(S(),r))ignored.push_back({j+0x30,0x58});return r;};
                    Compare("2a6de80",[&]{return h=mask(Fn<MSABI uint64_t(uint64_t,uint64_t)>(0x2a6de80)(dep,parent));},
                            [&]{return mask(SubmitBarrier(S(),dep,parent,port));});
                    if(h)handles.push_back(h);
                } else if(op==10){
                    const uint64_t h=PickHandle();
                    Compare("2a6c3f0",[&]{Fn<MSABI void(uint64_t)>(0x2a6c3f0)(h);return uint64_t(0);},[&]{CompleteHandle(S(),h,port);return uint64_t(0);});
                } else if(op==11){
                    if(uint8_t* j=PickJob())Compare("2a6da90",[&]{Fn<MSABI void(uint8_t*)>(0x2a6da90)(j);return uint64_t(0);},[&]{AddReference(j,port);return uint64_t(0);});
                } else if(op==12){
                    const uint64_t h=PickHandle();
                    Compare("queries",[&]{return uint64_t(Fn<MSABI uint8_t(uint64_t)>(0x2a6d310)(h))|uint64_t(Fn<MSABI uint8_t(uint64_t)>(0x2a6d3e0)(h))<<8|
                                uint64_t(Fn<MSABI uint8_t(uint64_t)>(0x2a6d380)(h))<<16^reinterpret_cast<uint64_t>(Fn<MSABI uint8_t*(uint64_t)>(0x2a6c690)(h));},
                            [&]{return uint64_t(IsComplete(S(),h))|uint64_t(IsPending(S(),h))<<8|uint64_t(IsScheduled(S(),h))<<16^reinterpret_cast<uint64_t>(Resolve(S(),h));});
                    const uint32_t w=uint32_t(Random()%20);const bool q1=Random()%2;
                    Compare("counts",[&]{return uint64_t(Fn<U8_0>(0x2a6c3d0)())|uint64_t(uint32_t(Fn<MSABI int32_t(uint8_t)>(0x2a6c670)(q1)))<<8|uint64_t(Fn<MSABI uint8_t(uint32_t)>(0x2a6e680)(w))<<40;},
                            [&]{return uint64_t(AnyActive(S()))|uint64_t(uint32_t(Remaining(S(),q1)))<<8|uint64_t(IsGatedWorker(S(),w))<<40;});
                } else if(op<16){
                    // Worker loop: runs until its condition sleep (the scripted shutdown).
                    const uint32_t q=uint32_t(Random()%2);const int32_t workers=Read<int32_t>(Q(q),0x500);
                    if(workers<=0)continue;
                    const uint64_t arg=uint64_t(Random()%uint32_t(workers))|uint64_t(q)<<32;
                    const bool havok=Random()%2;
                    Compare(havok?"2a6d700":"2a6d3f0",[&]{Fn<MSABI void(uint64_t)>(havok?0x2a6d700:0x2a6d3f0)(arg);return uint64_t(0);},
                            [&]{if(havok)HavokWorkerThread(S(),arg,port);else WorkerThread(S(),arg,port);return uint64_t(0);});
                    Q(q)[0x5a0]=0;_mm_setcsr(mxcsr);
                } else if(op<18){
                    Compare("2a6ea90",[&]{Fn<MSABI void(uint32_t)>(0x2a6ea90)(0);return uint64_t(0);},[&]{WaitIdle(S(),port);return uint64_t(0);});
                } else if(op==18){
                    Compare("2a6c4d0",[&]{Fn<V0>(0x2a6c4d0)();return uint64_t(0);},[&]{EndFrame(S(),port);return uint64_t(0);});
                } else if(op==19){
                    const uint64_t h=PickHandle();
                    Compare("2a6eb60",[&]{Fn<MSABI void(uint64_t)>(0x2a6eb60)(h);return uint64_t(0);},[&]{Wait(S(),h,port);return uint64_t(0);},scripted(Resolve(S(),h)));
                } else if(op==20){
                    if(uint8_t* j=PickJob()){
                        const bool help=Random()%2;
                        Compare("2a6ec40",[&]{Fn<MSABI void(uint8_t*,uint8_t)>(0x2a6ec40)(j,help);return uint64_t(0);},[&]{WaitHelping(S(),j,help,port);return uint64_t(0);},scripted(j));
                    }
                } else if(op==21){
                    const uint64_t h=PickHandle();
                    Compare("2a6ef20",[&]{Fn<MSABI void(uint64_t)>(0x2a6ef20)(h);return uint64_t(0);},[&]{WaitHandleBlocking(S(),h,port);return uint64_t(0);});
                } else if(op==22){
                    if(uint8_t* j=PickJob())Compare("2a6c950",[&]{return uint64_t(Fn<MSABI uint8_t(uint8_t*)>(0x2a6c950)(j));},[&]{return uint64_t(RunChildren(S(),j,port));});
                } else if(op==23){
                    Compare("2a6caf0",[&]{return uint64_t(Fn<U8_0>(0x2a6caf0)());},[&]{return uint64_t(RunOne(S(),port));});
                } else if(op==24){
                    uint8_t* j=Random()%4?PickJob():nullptr;
                    Compare("2a6cc60",[&]{return uint64_t(Fn<MSABI uint8_t(uint8_t*)>(0x2a6cc60)(j));},[&]{return uint64_t(RunUntil(S(),j,port));});
                } else if(op==25){
                    if(Random()%2)Compare("2a6c480",[&]{Fn<V0>(0x2a6c480)();return uint64_t(0);},[&]{OpenGate(S(),port);return uint64_t(0);});
                    else Compare("2a6c450",[&]{Fn<V0>(0x2a6c450)();return uint64_t(0);},[&]{CloseGate(S(),port);return uint64_t(0);});
                } else if(op==26){
                    void* stack=Bump(16,16);const uint64_t bytes=Random()%3?0x100000:Random()%0x200000;
                    Compare("2a6c780",[&]{return uint64_t(Fn<MSABI uint8_t(void*,uint64_t)>(0x2a6c780)(stack,bytes));},[&]{return uint64_t(RunGated(S(),stack,bytes,port));});
                } else if(op==27){
                    const uint64_t h=PickHandle();
                    if(IsComplete(S(),h)){
                        exe->ref<void*>(0xc0b1118)=Bump(16,16);exe->ref<uint32_t>(0xc0b1120)=0x100000;
                        Compare("2a6efd0",[&]{Fn<MSABI void(uint64_t)>(0x2a6efd0)(h);return uint64_t(0);},
                                [&]{WaitGated(S(),h,exe->ref<void*>(0xc0b1118),exe->ref<uint32_t>(0xc0b1120),port);return uint64_t(0);});
                    }
                } else if(op==28){
                    uint64_t snap=0;Fn<MSABI uint64_t*(uint64_t*)>(0x2a6e660)(&snap);
                    Require(snap==Snapshot(S()),"2a6e660 snapshot");
                    if(Random()%3==0){const int32_t q0=Read<int32_t>(Q(0),0x534),q1=Read<int32_t>(Q(1),0x534);
                        snap=uint64_t(uint32_t(q0?Random()%uint32_t(q0+1):0))|uint64_t(uint32_t(q1?Random()%uint32_t(q1+1):0))<<32;}
                    Compare("2a6e940",[&]{Fn<MSABI void(uint64_t)>(0x2a6e940)(snap);return uint64_t(0);},[&]{WaitSince(S(),snap,port);return uint64_t(0);},all);
                } else if(op==29){
                    // Worker TLS queries over random worker identities.
                    const int32_t q=Random()%3==0?-1:int32_t(Random()%2),w=Random()%5==0?-1:int32_t(Random()%16);
                    auto setup=[q,w]{Write(tls.data(),0x20,q);Write(tls.data(),0x24,w);};
                    if(q>=0&&w>=0&&w<16){
                        uint8_t* header=S().b+0x48+q*0x5a8+w*0x50;
                        Write<uint32_t>(header,0x18,uint32_t(Random()%4));Write<uint32_t>(header,0xc,uint32_t(Random()));
                    }
                    Compare("tls",[&]{uint32_t out=0;Fn<MSABI uint32_t*(uint32_t*)>(0x2a6c280)(&out);
                                return reinterpret_cast<uint64_t>(Fn<MSABI void*()>(0x2a6c730)())^uint64_t(uint32_t(Fn<MSABI int32_t()>(0x2a6c650)()))<<1^
                                       uint64_t(uint32_t(Fn<MSABI int32_t()>(0x2a6c6f0)()))<<20^uint64_t(Fn<MSABI uint32_t()>(0x2a6e590)())<<30^uint64_t(out)<<33;},
                            [&]{uint32_t out=0;WorkerScratchFront(S(),&out,port);
                                return reinterpret_cast<uint64_t>(CurrentWorkerScratch(S(),port))^uint64_t(uint32_t(CurrentWorkerIndex(port)))<<1^
                                       uint64_t(uint32_t(CurrentGlobalWorker(S(),port)))<<20^uint64_t(WorkerScratchFront(S(),port))<<30^uint64_t(out)<<33;},setup);
                    if(q>=0&&w>=0&&w<16&&Read<uint64_t>(S().b,0x48+q*0x5a8+w*0x50+0x40-8)){
                        const uint64_t front=Random()%0x2000;const uint32_t front32=uint32_t(Random()%0x2000);
                        Compare("2a6e5e0",[&]{Fn<MSABI void(uint64_t)>(0x2a6e5e0)(front);return uint64_t(0);},[&]{SetWorkerScratchFront(S(),front,exe->ref<uint64_t>(0x837c948),port);return uint64_t(0);},setup);
                        Compare("2a6c350",[&]{Fn<MSABI void(const uint32_t*)>(0x2a6c350)(&front32);return uint64_t(0);},[&]{SetWorkerScratchFront(S(),&front32,exe->ref<uint64_t>(0x837c948),port);return uint64_t(0);},setup);
                        NativeEnv env;const uint32_t bytes=uint32_t(Random()%0x400);const int64_t align=int64_t(Random()%3==0?-1:1<<(Random()%8));
                        Compare("2a6e520",[&]{return reinterpret_cast<uint64_t>(Fn<MSABI void*(uint32_t,int64_t)>(0x2a6e520)(bytes,align));},
                                [&]{return reinterpret_cast<uint64_t>(AllocateWorkerScratch(S(),bytes,align,exe->ref<uint64_t>(0x837c948),env,port));},setup);
                    }
                    Write<int32_t>(tls.data(),0x20,-1);Write<int32_t>(tls.data(),0x24,-1);
                } else if(op==30){
                    // Dependency lists with current-frame values; keys of any kind.
                    uint8_t* lists=S().b+0xb90;
                    if(handles.empty())continue;
                    const uint64_t value=handles[Random()%handles.size()];
                    if(!Resolve(S(),value))continue;
                    const uint64_t key=PickHandle();
                    if(Random()%2)Compare("2a6d7d0",[&]{Fn<MSABI void(void*,uint64_t,uint64_t)>(0x2a6d7d0)(lists,value,key);return uint64_t(0);},[&]{AddWaiter(lists,value,key);return uint64_t(0);});
                    else Compare("2a6d7a0",[&]{Fn<MSABI void(void*,uint64_t,uint64_t)>(0x2a6d7a0)(lists,value,key);return uint64_t(0);},[&]{AddChild(lists,value,key);return uint64_t(0);});
                } else if(op==31){
                    uint8_t* lists=S().b+0xb90;const uint64_t key=PickHandle();
                    if(Random()%2)Compare("2a6d770",[&]{Fn<MSABI void(void*,uint64_t)>(0x2a6d770)(lists,key);return uint64_t(0);},[&]{ReleaseWaiters(S(),lists,key,port);return uint64_t(0);});
                    else Compare("2a6d740",[&]{Fn<MSABI void(void*,uint64_t)>(0x2a6d740)(lists,key);return uint64_t(0);},[&]{ReleaseChildren(S(),lists,key,port);return uint64_t(0);});
                } else if(op==32){
                    // 2a6e3c0 / 308e350 on scratch arrays.
                    const uint32_t n=uint32_t(Random()%40);std::vector<uint64_t> keys(n+1),values(n+1),out(n+1);
                    for(uint32_t i=0;i<n;++i){keys[i]=Random()%5;values[i]=Random();}
                    const uint64_t key=Random()%5;
                    auto k2=keys,v2=values,o2=out;
                    const uint64_t a=Fn<MSABI uint64_t(uint64_t,uint64_t*,uint64_t*,uint32_t,uint64_t*)>(0x2a6e3c0)(key,keys.data(),values.data(),n,out.data());
                    const uint64_t b=RemoveAll(key,k2.data(),v2.data(),n,o2.data());
                    Require(a==b&&keys==k2&&values==v2&&out==o2,"2a6e3c0");
                    const int64_t f1=Fn<MSABI int64_t(uint64_t,const uint64_t*,uint64_t,uint64_t)>(0x308e350)(key,k2.data(),8,n),f2=FindValue(key,k2.data(),8,n);
                    Require(f1==f2,"308e350");
                } else if(op==33){
                    // bec7150 flush 2bfe080 (its data block past +24 is native stack garbage).
                    const int32_t count=Random()%3?0:int32_t(1+Random()%6);
                    for(int32_t i=0;i<count;++i)Write(Jq().b,0x4008+i*8,Random());
                    Write(Jq().b,0x8008,count);
                    uint64_t h=0;
                    auto mask=[&]{const uint64_t r=Read<uint64_t>(Jq().b,0x8010);if(uint8_t* j=Resolve(S(),r))ignored.push_back({j+0x3c,0x4c});return r;};
                    Compare("2bfe080",[&]{Fn<MSABI void(void*)>(0x2bfe080)(Jq().b);return h=mask();},[&]{FlushQueue(S(),Jq(),B,port);return mask();});
                    if(h&&Read<int32_t>(Jq().b,0x8008))handles.push_back(h);
                } else if(op==34){
                    Descriptor d=RandomDescriptor();uint64_t h=0;
                    Compare("2bfe980",[&]{Fn<MSABI void(void*,uint64_t,const void*)>(0x2bfe980)(Jq().b,Read<uint64_t>(d.b,0),d.b+0x18);
                                const int32_t n=Read<int32_t>(Jq().b,0x4000);return h=n?Read<uint64_t>(Jq().b,(n-1)*8):0;},
                            [&]{QueueJob(S(),Jq(),Read<uint64_t>(d.b,0),d.b+0x18,*exe->at(0xc143be4),B,port);
                                const int32_t n=Read<int32_t>(Jq().b,0x4000);return n?Read<uint64_t>(Jq().b,(n-1)*8):uint64_t(0);});
                    if(h)handles.push_back(h);
                } else if(op==35){
                    if(Random()%2)Compare("2bfec70",[&]{Fn<MSABI void(void*)>(0x2bfec70)(Jq().b);return uint64_t(0);},[&]{WaitFlush(S(),Jq(),port);return uint64_t(0);},all);
                    else Compare("2bfecb0",[&]{Fn<MSABI void(void*)>(0x2bfecb0)(Jq().b);return uint64_t(0);},[&]{WaitQueued(S(),Jq(),port);return uint64_t(0);},all);
                } else if(op==36){
                    void* item=reinterpret_cast<void*>(Random());
                    Compare("2bfc6d0",[&]{return reinterpret_cast<uint64_t>(Fn<MSABI void**(void*,void* const*)>(0x2bfc6d0)(Jq().b+0x4008,&item));},[&]{return reinterpret_cast<uint64_t>(AddRelease(Jq(),&item));});
                } else if(op==37){
                    // 2bfc880 directly on a flush job.
                    uint8_t* j=Resolve(S(),Read<uint64_t>(Jq().b,0x8010));
                    if(j&&Read<uint64_t>(j,0x88)==B+0x2bfc880)
                        Compare("2bfc880",[&]{return Fn<MSABI uint64_t(uint8_t*,void*,uint64_t,uint32_t)>(0x2bfc880)(j,nullptr,0x100000,0);},
                                [&]{FlushJob(j,*exe->at(0xc143be5),S(),port,port);return uint64_t(0);});
                } else if(op==38){
                    // 2c8dce0.
                    *exe->at(0xc144400)=uint8_t(Random()%4!=0);
                    exe->ref<int32_t>(0xc0b3c60)=int32_t(Random()%4);
                    exe->ref<void*>(0xbd53ce0)=Random()%2?Bump(0x900,16):nullptr;
                    const bool allJobs=Random()%2;
                    RenderWaitState r{*exe->at(0xc144400),exe->ref<int32_t>(0xc0b3c60),*exe->at(0xc0b3c64),*exe->at(0xc0b3c65),
                        exe->at(0xc0b3c78),exe->at(0xc0b3c80),exe->ref<float>(0xc0b4c14),exe->ref<uint8_t*>(0xbd53ce0)};
                    auto setup=[&]{script.render=&exe->ref<int32_t>(0xc0b3c60);script.renderAt=1+int(OpRandom()%6);};
                    Compare("2c8dce0",[&]{const float f=Fn<MSABI float(uint8_t)>(0x2c8dce0)(allJobs);uint32_t u;std::memcpy(&u,&f,4);return uint64_t(u);},
                            [&]{const float f=WaitForRender(S(),r,allJobs,port,port);uint32_t u;std::memcpy(&u,&f,4);return uint64_t(u);},setup);
                } else {
                    // 2a6ce30 over a scratch job record.
                    uint8_t* job=static_cast<uint8_t*>(Bump(0xc0,0x80));
                    for(uint32_t i=0;i<0xc0;++i)job[i]=uint8_t(Random());
                    if(Random()%2)Write<uint64_t>(job,0x28,0);
                    Descriptor d=RandomDescriptor();
                    const uint32_t items=uint32_t(Random()%5),mask=PickMask(),flags=uint32_t(Random()%8);
                    extra={job,0xc0};
                    Compare("2a6ce30",[&]{Fn<MSABI void(uint8_t*,uint64_t,uint64_t,const void*,uint32_t,uint32_t,uint32_t)>(0x2a6ce30)(job,Read<uint64_t>(d.b,0),Read<uint64_t>(d.b,8),d.b+0x18,items,mask,flags);return uint64_t(0);},
                            [&]{InitializeJob(job,Read<uint64_t>(d.b,0),Read<uint64_t>(d.b,8),d.b+0x18,items,mask,flags,port);return uint64_t(0);});
                    extra={nullptr,0};
                }
            }
            Compare("2a6e690",[&]{Fn<V0>(0x2a6e690)();return uint64_t(0);},[&]{Shutdown(S(),port);return uint64_t(0);});
        }
        _mm_setcsr(mxcsr);
        for(auto& [name,count]:opCounts)std::printf("%-10s %llu\n",name.c_str(),(unsigned long long)count);
        for(auto& [name,count]:eventKinds)std::printf("  %-22s %llu\n",name.c_str(),(unsigned long long)count);
        std::printf("jobs_oracle: %llu operations, %llu checks, 0 differences\n",(unsigned long long)ops,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"jobs_oracle: %s (after %llu checks)\n",e.what(),(unsigned long long)checks);return 1;}
}
