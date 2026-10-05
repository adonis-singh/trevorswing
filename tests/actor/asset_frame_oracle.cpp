// The asset frame 295e980 and its callees against msm2::actor (asset_frame.h). Every case builds its state (fake
// managers with real AssetManagerBase storage, the loader/post rings, lists, catalogue, frame globals) in one arena
// plus the exe's own .data regions, runs the intact original, restores the same bytes, runs the port, and compares
// every arena/region byte, the boundary call log and the result. Manager virtuals, scratch, sections, QPC, the
// profile TLS, record creation, 29606f0/295e1e0/2a45990 and the display queries are recorded boundaries.
#include "msm2/asset_frame.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
using namespace msm2::actor;
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x6672616d65537472ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
uint64_t Below(uint64_t n){return n?Random()%n:0;}
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
std::vector<std::string> events;
void Log(std::string s){events.push_back(std::move(s));}
alignas(64) std::array<uint8_t,1<<26> arenaStorage;
uint8_t* arena=arenaStorage.data();uint64_t front=0;
void* Alloc(uint64_t bytes,uint64_t alignment=16){
    const uint64_t a=alignment<16?16:alignment;front=(front+a-1)/a*a;
    if(front+bytes>arenaStorage.size())throw std::runtime_error("arena");
    void* out=arena+front;front+=bytes;return out;
}
std::string Hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}
std::string Where(uint64_t x){
    if(!x)return "0";
    if(x>=uintptr_t(arena)&&x<uintptr_t(arena)+arenaStorage.size())return "a+"+Hex(x-uintptr_t(arena));
    if(x>=exe->base&&x<exe->base+exe->size)return "x+"+Hex(x-exe->base);
    return Hex(x);
}
std::string Where(const void* p){return Where(uint64_t(uintptr_t(p)));}
// Scripted answers per boundary, replayed identically for both runs.
std::map<int,std::vector<uint64_t>> answers;std::map<int,size_t> cursors;
uint64_t Answer(int key){auto& v=answers[key];if(v.empty())return 0;return v[cursors[key]++%v.size()];}
// Snapshot of the arena and the exe regions a case touches.
struct Region{uint8_t* p;size_t n;std::vector<uint8_t> saved;};
std::vector<Region> regions;std::vector<uint8_t> savedArena;uint64_t savedFront=0;int64_t clockNow=0;int64_t savedClock=0;
void AddRegion(uint64_t rva,size_t n){regions.push_back({exe->at(rva),n,{}});}
void Save(){savedFront=front;savedArena.assign(arena,arena+front);for(auto& r:regions)r.saved.assign(r.p,r.p+r.n);savedClock=clockNow;}
void Restore(){
    front=savedFront;std::memcpy(arena,savedArena.data(),savedArena.size());
    for(auto& r:regions)std::memcpy(r.p,r.saved.data(),r.n);
    cursors.clear();events.clear();clockNow=savedClock;
}
std::vector<uint8_t> State(){
    std::vector<uint8_t> s(arena,arena+front);
    for(auto& r:regions)s.insert(s.end(),r.p,r.p+r.n);
    s.insert(s.end(),reinterpret_cast<uint8_t*>(&front),reinterpret_cast<uint8_t*>(&front)+8);
    return s;
}
std::string FirstDifference(const std::vector<uint8_t>& a,const std::vector<uint8_t>& b){
    for(size_t i=0;i<a.size()&&i<b.size();++i)if(a[i]!=b[i]){
        if(i<savedFront||i<front)return "arena+"+Hex(i);
        size_t at=front;for(auto& r:regions){if(i<at+r.n)return Where(r.p+(i-at));at+=r.n;}
        return "tail";
    }
    return a.size()!=b.size()?"size":"none";
}
// Bytes the original leaves undefined (stack garbage it copies out) are cleared on both sides before comparing.
std::function<void()> normalize;
// Run native then port over the same saved state.
template<class N,class P> void Compare(const char* what,N native,P port){
    Save();
    Restore();const uint64_t r1=native();if(normalize)normalize();const auto s1=State();const auto e1=events;
    Restore();const uint64_t r2=port();if(normalize)normalize();const auto s2=State();const auto e2=events;
    if(e1!=e2){
        size_t i=0;while(i<e1.size()&&i<e2.size()&&e1[i]==e2[i])++i;
        throw std::runtime_error(std::string(what)+": call log differs at "+std::to_string(i)+": native '"+
            (i<e1.size()?e1[i]:"<end>")+"' port '"+(i<e2.size()?e2[i]:"<end>")+"'");
    }
    Require(r1==r2,std::string(what)+": result "+Hex(r1)+" vs "+Hex(r2));
    if(s1!=s2){
        size_t i=0;while(i<s1.size()&&i<s2.size()&&s1[i]==s2[i])++i;
        std::string d;for(size_t j=i&~size_t(15);j<(i&~size_t(15))+32&&j<s1.size()&&j<s2.size();++j)d+=Hex(s1[j])+"/"+Hex(s2[j])+" ";
        for(auto& e:e1)std::fprintf(stderr,"  %s\n",e.c_str());
        throw std::runtime_error(std::string(what)+": state differs at "+FirstDifference(s1,s2)+" native/port "+d);
    }
    ++checks;
}

// Manager virtual recorders: vfN logs its slot's arguments and answers from the script.
constexpr int kArity[40]={0,0,0,0,0,1,1,0,1,0,1,1,1,0,0,0,0,2,1,1,0,2,2,2,2,1,1,0,1,1,0,0,0,0,0,0,0,0,0,0};
template<int N> MSABI uint64_t Vf(void* m,uint64_t a,uint64_t b,uint64_t){
    std::string s="vf"+std::to_string(N)+" "+Where(m);
    if(kArity[N]>0)s+=" "+Where(a);
    if(kArity[N]>1)s+=" "+Where(N==23||N==24?b&0xff:N==17?b&0xffffffff:b);  // byte / dword arguments
    Log(s);return Answer(1000+N);
}
template<int... I> std::array<void*,40> Table(std::integer_sequence<int,I...>){return {reinterpret_cast<void*>(&Vf<I>)...};}
std::array<void*,40>* fakeVtable;
using VfFn=uint64_t(MSABI*)(void*,uint64_t,uint64_t,uint64_t);
uint64_t CallVf(void* callback,void* m,uint64_t a=0,uint64_t b=0){return reinterpret_cast<VfFn>(callback)(m,a,b,0);}
MSABI void LoadedNotify(void* record){Log("notify "+Where(record));}

// Native boundary recorders (also the port services' implementations).
MSABI int32_t NQpc(int64_t* out){clockNow+=int64_t(Answer(2000));*out=clockNow;Log("qpc");return 1;}
MSABI double NFreq(){Log("freq");return 1.0e7;}
MSABI void NLock(void* s){Log("lock "+Where(s));}
MSABI void NUnlock(void* s){Log("unlock "+Where(s));}
MSABI void NWake(void* c){Log("wake "+Where(c));}
MSABI void NWakeAll(void* c){Log("wakeall "+Where(c));}
MSABI int32_t NSleep(void* c,void* s,uint32_t){Log("sleep "+Where(c)+" "+Where(s));throw std::runtime_error("ring sleep");}
MSABI void* NBegin(void* scope){Log("begin");std::memset(scope,0x11,0x10);return scope;}
MSABI void NEnd(void*){Log("end");}
MSABI void* NAlloc500(uint64_t bytes,uint64_t a,uint64_t f){Log("alloc500 "+Hex(bytes)+" "+Hex(a)+" "+Hex(f));return Alloc(bytes?bytes:1,a);}
MSABI void* NAlloc490(uint64_t bytes,uint64_t a,uint64_t f){Log("alloc490 "+Hex(bytes)+" "+Hex(a)+" "+Hex(f));return Alloc(bytes,a);}
uint8_t* threadHeader;
MSABI void* NThread(){Log("thread");return threadHeader;}
MSABI void* NAllocFrom(void* h,uint64_t bytes,uint64_t a,uint64_t){Log("from "+Where(h)+" "+Hex(bytes)+" "+Hex(a));return Alloc(bytes,a);}
const char* profileName;const char* profilePurpose;
MSABI const char* NProfileName(){Log("pname");return profileName;}
MSABI const char* NProfilePurpose(){Log("ppurpose");return profilePurpose;}
MSABI void NSetProfile(const char* n,const char* p){Log(std::string("pset ")+(n?n:"null")+" "+(p?p:"null"));profileName=n;profilePurpose=p;}
MSABI void NDeleteName(void* p){Log("delete "+Where(p));}
MSABI void* NCreate(void* m,void* out,uint64_t id,void*,void*,void*,int32_t){
    Log("create "+Where(m)+" "+Hex(id));void* r=reinterpret_cast<void*>(Answer(2001));Write(out,0,r);Write<uint8_t>(out,8,1);return out;}
MSABI uint8_t NHandle(void* m,void* job,uint8_t force,uint8_t reloading){
    Log("handle "+Where(m)+" "+Where(job)+" "+std::to_string(force)+" "+std::to_string(reloading));return uint8_t(Answer(2002));}
MSABI void NUpdate(){Log("update");}
MSABI void NSubmit(){Log("submit");}
uint8_t* displaySettings;
MSABI void* NDisplayVf(void*){Log("display");return displaySettings;}
std::array<void*,40> platformVtable;void* platformObject[2];
MSABI void* NPlatform(){Log("platform");return platformObject;}
MSABI uint32_t NRefresh(const uint8_t* s){
    std::string h;for(int i=0;i<0x40;++i)h+=Hex(s[i])+".";Log("refresh "+h);return uint32_t(Answer(2003));}
const char* localizationPath;
MSABI const char* NPath(){Log("path");return localizationPath;}
MSABI void* NAcquirePath(void* m,const char* path,void* consumer,void* parent,const char* origin,int32_t policy){
    Log("acquire "+Where(m)+" "+(path?path:"null")+" "+Where(consumer)+" "+Where(parent)+" "+(origin?origin:"null")+" "+std::to_string(policy));
    return reinterpret_cast<void*>(Answer(2004));}
MSABI void NDiagnostic(const char* f){Log(std::string("diag ")+f);}
MSABI void NFlush(void* q){Log("flush "+Where(q));}
MSABI float NWaitRender(uint32_t all){Log("waitrender "+std::to_string(all));return 0.0f;}
MSABI void NWaitIdle(uint32_t queue){Log("idle "+std::to_string(queue));}
MSABI void NModelLoaded(void* m,void* r){Log("2b21cd0 "+Where(m)+" "+Where(r));}
MSABI void NRenderModel(void* m,void* r){Log("2cf2290 "+Where(m)+" "+Where(r));}
MSABI void NModelAsset(void* m,uint64_t id){Log("2b645c0 "+Where(m)+" "+Hex(id));}
MSABI void NMaterialLoaded(void* m,void* r){Log("2aed8a0 "+Where(m)+" "+Where(r));}
MSABI void NRender9f0d110(void* m,void* r){Log("2cf2150 "+Where(m)+" "+Where(r));}

// The port's services: the same recorders, the ported subroutines where the original calls its own code.
struct Port final : AssetFrameServices,LocalizationServices {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
    // AssetJobServices / AssetCompletionServices
    uint8_t Status(void* cb,void* m,void* r) override {return uint8_t(CallVf(cb,m,uint64_t(uintptr_t(r))));}
    void FailRecord(void* cb,void* m,void* r,uint32_t i) override {CallVf(cb,m,uint64_t(uintptr_t(r)),i);}
    const char* ProfileName() override {return NProfileName();}
    const char* ProfilePurpose() override {return NProfilePurpose();}
    void SetProfile(const char* n,const char* p) override {NSetProfile(n,p);}
    void SpecialLoad(void* cb,void* m,void* j) override {CallVf(cb,m,uint64_t(uintptr_t(j)));}
    void ReleaseLoadJob(void* cb,void* m,void* j) override {CallVf(cb,m,uint64_t(uintptr_t(j)));}
    void RemoveForReload(void* cb,void* m,void* r,uint8_t f) override {CallVf(cb,m,uint64_t(uintptr_t(r)),f);}
    bool RetainReloadRecord(void* cb,void* m) override {return uint8_t(CallVf(cb,m));}
    void ReleaseLoadBacking(void* cb,void* m,uint64_t a) override {CallVf(cb,m,a);}
    uint8_t PlaceLoadJob(void* cb,void* m,void* r,void* j) override {return uint8_t(CallVf(cb,m,uint64_t(uintptr_t(r)),uint64_t(uintptr_t(j))));}
    void LoadedNotify(void* cb,void* r) override {reinterpret_cast<void(MSABI*)(void*)>(cb)(r);}
    void BeginFailure(void* cb,void* m,void* r,uint32_t i) override {CallVf(cb,m,uint64_t(uintptr_t(r)),i);}
    void BuildFailure(void* cb,void* m,void* r) override {CallVf(cb,m,uint64_t(uintptr_t(r)));}
    void LoadFailure(void* cb,void* m,void* r) override {CallVf(cb,m,uint64_t(uintptr_t(r)));}
    void ReportFailure(void*,void*,uint32_t,const char*,const char*,uint64_t) override {throw std::runtime_error("report");}
    void LogFailure(const char*,const char*,uint64_t) override {throw std::runtime_error("logfailure");}
    void LogOrigin(const char*,const char*) override {throw std::runtime_error("logorigin");}
    // AssetReleaseServices / AssetRecordLifecycleServices / AssetServices
    int64_t Counter() override {int64_t v;NQpc(&v);return v;}
    void FinishRelease(void* m,void* r) override {DeferAssetRelease(m,r,*static_cast<AssetFlushServices*>(this));}
    void CancelVirtual(void* cb,void* m,void* r) override {CallVf(cb,m,uint64_t(uintptr_t(r)));}
    void RemoveVirtual(void* cb,void* m,void* r,uint32_t f) override {CallVf(cb,m,uint64_t(uintptr_t(r)),f);}
    void FreeBaseVirtual(void* cb,void* m,uint64_t a) override {CallVf(cb,m,a);}
    void DeleteName(void* p) override {NDeleteName(p);}
    void LastOwner(void* m,void* r) override {CallVf(Read<void*>(Read<void*>(m),0xd0),m,uint64_t(uintptr_t(r)));}
    // AssetFlushServices / AssetPostServices / ring::Services
    uint8_t Accepts(void* cb,void* m,void* r) override {return uint8_t(CallVf(cb,m,uint64_t(uintptr_t(r))));}
    uint8_t Busy(void* cb,void* m,void* r) override {return uint8_t(CallVf(cb,m,uint64_t(uintptr_t(r))));}
    uint8_t Requeue(void* cb,void* m,void* r) override {return uint8_t(CallVf(cb,m,uint64_t(uintptr_t(r))));}
    double Frequency() override {return NFreq();}
    bool InitializeSection(void*,uint32_t) override {return true;}
    void InitializeCondition(void*) override {}
    void Lock(void* s) override {NLock(s);}
    void Unlock(void* s) override {NUnlock(s);}
    void Wake(void* c) override {NWake(c);}
    void WakeAll(void* c) override {NWakeAll(c);}
    void Sleep(void* c,void* s) override {NSleep(c,s,0xffffffff);}
    // AssetDependencyServices / AssetScratchServices
    void Activate(void* cb,void* m,void* r,uint8_t i) override {CallVf(cb,m,uint64_t(uintptr_t(r)),i);}
    void* Create(void* m,uint64_t id) override {uint8_t out[16];NCreate(m,out,id,nullptr,nullptr,nullptr,0);return Read<void*>(out);}
    void BeginScratch(msm2::scratch::Scope& s) override {NBegin(&s);}
    void EndScratch(msm2::scratch::Scope& s) override {NEnd(&s);}
    void* AllocateScratch(uint64_t b,uint64_t a,uint64_t f) override {return NAlloc500(b,a,f);}
    void* AllocateCurrent(uint64_t b,uint64_t a,uint64_t f) override {return NAlloc490(b,a,f);}
    msm2::scratch::Header* ThreadScratch() override {return static_cast<msm2::scratch::Header*>(NThread());}
    void* AllocateFrom(msm2::scratch::Header* h,uint64_t b,uint64_t a) override {return NAllocFrom(h,b,a,0);}
    // DisplayServices
    const uint8_t* DisplaySettings() override {
        void* p=NPlatform();return static_cast<const uint8_t*>(reinterpret_cast<void*(MSABI*)(void*)>(Read<void*>(Read<void*>(p),0x100))(p));}
    uint32_t RefreshRate(const uint8_t* s) override {return NRefresh(s);}
    // LocalizationUpdateServices / LocalizationServices
    uint8_t Pending(void* cb,void* m) override {return uint8_t(CallVf(cb,m));}
    LocalizationServices& Localization() override {return *this;}
    void* AllocatePermanent(uint64_t,uint64_t,const char*) override {throw std::runtime_error("permanent");}
    const char* LocalizationPath() override {return NPath();}
    void* Acquire(void* m,const char* p,void* c,void* pa,const char* o,int32_t pol) override {return NAcquirePath(m,p,c,pa,o,pol);}
    // AssetFrameServices
    void Begin(void* cb,void* m) override {CallVf(cb,m);}
    void End(void* cb,void* m) override {CallVf(cb,m);}
    uint8_t Reloadable(void* cb,void* m) override {return uint8_t(CallVf(cb,m));}
    void Settle(void* cb,void* m) override {CallVf(cb,m);}
    uint8_t HandleLoad(void* m,void* j,uint8_t f,uint8_t r) override {return NHandle(m,j,f,r);}
    void UpdateLoads() override {NUpdate();}
    void SubmitReads() override {NSubmit();}
    void FlushJobQueue() override {NFlush(exe->at(0xbec7150));}
    void WaitForRender() override {NWaitRender(0);}
    void WaitIdle() override {NWaitIdle(exe->ref<uint32_t>(0xbd24dd0));}
    void ModelLoaded(void* m,void* r) override {NModelLoaded(m,r);}
    void RenderModelLoaded(void* m,void* r) override {NRenderModel(m,r);}
    void ModelAssetLoaded(void* m,uint64_t id) override {NModelAsset(m,id);}
    void MaterialLoaded(void* m,void* r) override {NMaterialLoaded(m,r);}
    void RenderLoaded9f0d110(void* m,void* r) override {NRender9f0d110(m,r);}
};
Port port;
struct FailQueue final : AssetFailQueueServices {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
    void FailBuild(void* cb,void* m,void* r) override {CallVf(cb,m,uint64_t(uintptr_t(r)));}
} failQueue;
UidMapServices& Maps(){return static_cast<AssetFlushServices&>(port);}

// Storage services for building managers (setup only, not compared).
struct Storage final : AssetStorageServices,UidInsertServices {
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
    void* AllocateAssetStorage(uint64_t b,uint32_t a,const char*) override {return Alloc(b,a);}
    void* AllocateUid(void*,uint64_t b,const char*,uint32_t a) override {return Alloc(b,a);}
    void FreeUid(void*,void*) override {}
} storage;
std::vector<const char*> names;
struct Fake {uint8_t* m;int32_t capacity;uint64_t stride;uint8_t* records;std::vector<uint64_t> ids;};
uint64_t NextId(){uint64_t id;do id=Random()&0x7fffffffffffffffull;while(!id);if(Below(3)==0)id|=0x8000000000000000ull;return id;}
Fake BuildManager(uint8_t* m,bool jobs){
    Fake f;f.m=m;
    std::memset(m,0,0x140);
    for(int i=0x108;i<0x140;++i)m[i]=uint8_t(Random());
    Write(m,0,fakeVtable->data());
    f.capacity=int32_t(2+Below(30));f.stride=0x48+8*Below(8);
    f.records=static_cast<uint8_t*>(Alloc(uint64_t(f.capacity)*f.stride,16));
    m[0x7a]=uint8_t(Below(25));
    ConstructUidMap(m+8);
    if(!InitializeAssetStorage(m,f.records,f.stride,f.capacity,jobs?0x80:0,storage))throw std::runtime_error("storage");
    Write<int32_t>(m,0x68,f.capacity);Write<int32_t>(m,0x6c,int32_t(Below(uint64_t(f.capacity)+1)));
    Write<int32_t>(m,0x70,int32_t(Below(uint64_t(f.capacity)))-(Below(9)==0?1:0));
    Write<uint16_t>(m,0x78,uint16_t(Random()&0xa4)|(jobs?0x80:0));
    for(int32_t i=0;i<f.capacity;++i){
        uint8_t* r=f.records+uint64_t(i)*f.stride;
        for(uint64_t b=0;b<f.stride;++b)r[b]=uint8_t(Random());
        r[0]=uint8_t(Below(10)<3?0:Below(7));r[2]=uint8_t(Below(4)==0?(Below(2)?0x8e:0x8b):(m[0x7a]|0x80));
        r[3]=uint8_t(Random()&(Below(3)?0x0f:0xff));
        Write<int32_t>(r,4,int32_t(Below(5))-1);
        uint64_t id=Below(8)==0?0:NextId();Write(r,8,id);
        Write(r,0x10,Below(4)==0?nullptr:names[Below(names.size())]);
        Write<uint64_t>(r,0x18,Random()&0x3f);
        f.ids.push_back(id);
        if(id&&r[0]&&Below(6)){auto* slot=static_cast<uint32_t*>(InsertUidMap(m+8,id,storage));*slot=uint32_t(i);}
    }
    auto Fill=[&](size_t list,size_t count,size_t countBytes,uint32_t n){
        if(countBytes==2)Write<uint16_t>(m,count,uint16_t(n));else Write<uint32_t>(m,count,n);
        for(uint32_t i=0;i<n;++i)Write<uint16_t>(Read<uint8_t*>(m,list),i*2,uint16_t(Below(uint64_t(f.capacity))));
    };
    // +c8/+d0 (295f4f0's state-1 list) is not part of 2960ce0's storage; give it its own capacity-sized list.
    Write(m,0xc8,Alloc(uint64_t(f.capacity)*2+16));
    Fill(0xc8,0xd0,2,uint32_t(Below(uint64_t(f.capacity))));
    Fill(0xb8,0xc0,2,uint32_t(Below(uint64_t(std::min(f.capacity,10))+1)));
    Fill(0xe8,0xf0,2,uint32_t(Below(uint64_t(f.capacity))));
    Write<uint16_t>(m,0xa8,uint16_t(Below(4)));
    Write<uint16_t>(m,0xe0,uint16_t(Below(uint64_t(f.capacity))));
    const uint32_t releases=uint32_t(Below(uint64_t(std::min(f.capacity,6))+1));
    Write<uint16_t>(m,0xe2,uint16_t(releases));
    for(uint32_t i=0;i<uint32_t(f.capacity);++i)Write<uint16_t>(Read<uint8_t*>(m,0xd8),i*2,uint16_t(Below(uint64_t(f.capacity))));
    for(int32_t i=0;i<f.capacity;++i){
        Write<uint32_t>(Read<uint8_t*>(m,0x88),size_t(i)*4,Below(3)?0xffffffff:uint32_t(Below(50)));
        Write<uint32_t>(Read<uint8_t*>(m,0x90),size_t(i)*4,Below(3)?0xffffffff:uint32_t(Below(50)));
    }
    Write<uint32_t>(m,0x104,uint32_t(Random()));
    Write(m,0xb0,Below(2)?reinterpret_cast<void*>(&LoadedNotify):nullptr);
    if(jobs){
        const uint32_t n=uint32_t(Below(4));Write<uint16_t>(m,0x100,uint16_t(n));
        for(uint32_t j=0;j<n;++j){
            uint8_t* job=Read<uint8_t*>(m,0xf8)+uint64_t(j)*0xe8;
            for(int b=0;b<0xe8;++b)job[b]=uint8_t(Random());
            Write<uint16_t>(job,0xe2,uint16_t(Below(uint64_t(f.capacity))));
            if(!Read<void*>(m,0xb0))job[0xe4]&=0xfe;  // queued notify implies the +b0 callback (29606f0)
        }
    }
    return f;
}
void ScriptVf(int slot,std::vector<uint64_t> values){answers[1000+slot]=std::move(values);}
std::vector<uint64_t> Bytes(int n,int mod){std::vector<uint64_t> v;for(int i=0;i<n;++i)v.push_back(Below(uint64_t(mod)));return v;}
uint8_t* RecordOf(const Fake& f){return f.records+Below(uint64_t(f.capacity))*f.stride;}
// Records just outside the storage too (Index -1 paths), and null where the original allows it.
uint8_t* AnyRecord(const Fake& f){
    if(Below(12)==0)return f.records+uint64_t(f.capacity)*f.stride;
    return RecordOf(f);
}
}  // namespace

int main(){
    try{
        setvbuf(stdout,nullptr,_IONBF,0);
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.set_import("kernel32.dll!QueryPerformanceCounter",reinterpret_cast<void*>(NQpc));
        image.patch_jump(0x315b160,reinterpret_cast<void*>(NFreq));
        image.patch_jump(0x3083150,reinterpret_cast<void*>(NLock));
        image.patch_jump(0x3083340,reinterpret_cast<void*>(NUnlock));
        image.patch_jump(0x3083360,reinterpret_cast<void*>(NWake));
        image.patch_jump(0x30830e0,reinterpret_cast<void*>(NWakeAll));
        image.patch_jump(0x3083390,reinterpret_cast<void*>(NSleep));
        image.patch_jump(0x2af35f0,reinterpret_cast<void*>(NBegin));
        image.patch_jump(0x2af3660,reinterpret_cast<void*>(NEnd));
        image.patch_jump(0x2af4500,reinterpret_cast<void*>(NAlloc500));
        image.patch_jump(0x2af4490,reinterpret_cast<void*>(NAlloc490));
        image.patch_jump(0x2af4760,reinterpret_cast<void*>(NThread));
        image.patch_jump(0x3132ba0,reinterpret_cast<void*>(NAllocFrom));
        image.patch_jump(0x3134290,reinterpret_cast<void*>(NProfileName));
        image.patch_jump(0x31342b0,reinterpret_cast<void*>(NProfilePurpose));
        image.patch_jump(0x31342d0,reinterpret_cast<void*>(NSetProfile));
        image.patch_jump(0x2af3ee0,reinterpret_cast<void*>(NDeleteName));
        image.patch_jump(0x295f800,reinterpret_cast<void*>(NCreate));
        image.patch_jump(0x29606f0,reinterpret_cast<void*>(NHandle));
        image.patch_jump(0x295e1e0,reinterpret_cast<void*>(NUpdate));
        image.patch_jump(0x2a45990,reinterpret_cast<void*>(NSubmit));
        image.patch_jump(0x3175ee0,reinterpret_cast<void*>(NPlatform));
        image.patch_jump(0x31faa30,reinterpret_cast<void*>(NRefresh));
        image.patch_jump(0x2adc210,reinterpret_cast<void*>(NPath));
        image.patch_jump(0x2960f80,reinterpret_cast<void*>(NAcquirePath));
        image.patch_jump(0x307e3b0,reinterpret_cast<void*>(NDiagnostic));
        image.patch_jump(0x2bfe080,reinterpret_cast<void*>(NFlush));
        image.patch_jump(0x2c8dce0,reinterpret_cast<void*>(NWaitRender));
        image.patch_jump(0x2a6ea90,reinterpret_cast<void*>(NWaitIdle));
        image.patch_jump(0x2b21cd0,reinterpret_cast<void*>(NModelLoaded));
        image.patch_jump(0x2cf2290,reinterpret_cast<void*>(NRenderModel));
        image.patch_jump(0x2b645c0,reinterpret_cast<void*>(NModelAsset));
        image.patch_jump(0x2aed8a0,reinterpret_cast<void*>(NMaterialLoaded));
        image.patch_jump(0x2cf2150,reinterpret_cast<void*>(NRender9f0d110));
        static auto table=Table(std::make_integer_sequence<int,40>());fakeVtable=&table;
        platformVtable.fill(nullptr);platformVtable[32]=reinterpret_cast<void*>(NDisplayVf);platformObject[0]=platformVtable.data();
        // Constant inputs live in the arena below every case's base.
        for(const char* s:{"a\\b.loc","dir/file","x.y/z","name.ext","noext","..","a/b\\c.d"}){
            char* p=static_cast<char*>(Alloc(std::strlen(s)+1));std::strcpy(p,s);names.push_back(p);
        }
        threadHeader=static_cast<uint8_t*>(Alloc(0x40));
        displaySettings=static_cast<uint8_t*>(Alloc(0x110));
        {char* p=static_cast<char*>(Alloc(32));std::strcpy(p,"localization/text.loc");localizationPath=p;}
        {char* p=static_cast<char*>(Alloc(16));std::strcpy(p,"outer");profileName=p;p=static_cast<char*>(Alloc(16));std::strcpy(p,"why");profilePurpose=p;}
        const uint64_t base=front;
        auto Native=[&](uint64_t rva){return image.at(rva);};
        using F1=uint64_t(MSABI*)(void*);using F2=uint64_t(MSABI*)(void*,void*);using F3=uint64_t(MSABI*)(void*,void*,uint64_t);

        // 1. Manager-local leaves.
        uint64_t leaf=0;
        for(int trial=0;trial<6000;++trial){
            front=base;regions.clear();answers.clear();
            auto* m=static_cast<uint8_t*>(Alloc(0x140));
            Fake f=BuildManager(m,Below(2));
            ScriptVf(18,Bytes(8,5));ScriptVf(29,{0});ScriptVf(26,{0});ScriptVf(23,{0});
            void* record=AnyRecord(f);
            switch(trial%13){
            case 0:Compare("2960f60",[&]{return uint64_t(F1(Native(0x2960f60))(m)&0xff);},[&]{return uint64_t(AssetManagerPending(m));});break;
            case 1:Compare("28a7420",[&]{return uint64_t(F1(Native(0x28a7420))(m)&0xff);},[&]{return uint64_t(AssetManagerReloadable(m));});break;
            case 2:Compare("2962270",[&]{F1(Native(0x2962270))(m);return uint64_t(0);},[&]{SettleAssetManager(m);return uint64_t(0);});break;
            case 3:{record=RecordOf(f);
                Compare("2961970",[&]{return uint64_t(F2(Native(0x2961970))(m,record)&0xff);},[&]{return uint64_t(RequeueAssetRecord(m,record,Maps()));});break;}
            case 4:{const uint32_t index=uint32_t(Below(uint64_t(f.capacity)));
                Compare("2960290",[&]{F3(Native(0x2960290))(m,record,index);return uint64_t(0);},
                        [&]{FailQueuedAssetRecord(m,record,index,failQueue);return uint64_t(0);});break;}
            case 5:Compare("295f610",[&]{F2(Native(0x295f610))(m,record);return uint64_t(0);},[&]{DeferAssetRelease(m,record,Maps());return uint64_t(0);});break;
            case 6:{if(Below(3)==0)Write<uint16_t>(Read<uint8_t*>(m,0xb8),0,uint16_t((uintptr_t(record)-uintptr_t(f.records))/f.stride));
                Compare("295f6a0",[&]{F2(Native(0x295f6a0))(m,record);return uint64_t(0);},[&]{DropPendingAssetRecord(m,record,Maps());return uint64_t(0);});break;}
            case 7:Compare("295f780",[&]{F1(Native(0x295f780))(m);return uint64_t(0);},[&]{CompactPendingAssetRecords(m);return uint64_t(0);});break;
            case 8:{auto* out=static_cast<uint8_t*>(Alloc(0x18));
                Compare("29601b0",[&]{return uint64_t(uintptr_t(reinterpret_cast<void*(MSABI*)(void*,void*,void*)>(Native(0x29601b0))(m,out,threadHeader)));},
                    [&]{PendingAssetRecords p;GatherPendingAssetRecords(m,p,reinterpret_cast<msm2::scratch::Header*>(threadHeader),port);
                        Write(out,0,p.records);Write(out,8,p.ids);Write(out,0x10,p.count);return uint64_t(uintptr_t(out));});break;}
            case 9:{const uint32_t limit=uint32_t(Below(60));const uint32_t debug=uint32_t(Below(2));
                image.ref<uint32_t>(0xc1b108c)=debug;
                Compare("2961be0",[&]{reinterpret_cast<void(MSABI*)(void*,uint32_t)>(Native(0x2961be0))(m,limit);return uint64_t(0);},
                        [&]{ReleaseUnreferencedAssetRecords(m,limit,image.ref<uint32_t>(0xc1b108c),port);return uint64_t(0);});break;}
            case 10:{if(!(Read<uint16_t>(m,0x78)&0x80))break;
                ScriptVf(18,Bytes(8,6));ScriptVf(5,{0});ScriptVf(17,{0});
                Compare("2961700",[&]{F1(Native(0x2961700))(m);return uint64_t(0);},[&]{RetireAssetLoadJobs(m,port);return uint64_t(0);});break;}
            case 11:{auto* timer=static_cast<int64_t*>(Alloc(16));timer[0]=int64_t(Below(1000));Write(timer,8,1.0e7);
                const float budget=float(Below(400))*1.0e-6f;answers[2000]=Bytes(6,300);
                ScriptVf(24,{0});ScriptVf(25,{0});ScriptVf(6,{0});
                Compare("295fcf0",[&]{return uint64_t(reinterpret_cast<uint8_t(MSABI*)(void*,void*,float)>(Native(0x295fcf0))(m,timer,budget));},
                        [&]{return uint64_t(ProcessDeferredAssetReleases(m,{timer[0],1.0e7},budget,port));});break;}
            case 12:{char* s=static_cast<char*>(Alloc(16));for(int i=0;i<15;++i)s[i]="ab./\\."[Below(6)];s[15]=0;s[Below(16)]=0;
                Compare("30cfd10",[&]{return uint64_t(uintptr_t(reinterpret_cast<const char*(MSABI*)(const char*)>(Native(0x30cfd10))(s)));},
                        [&]{return uint64_t(uintptr_t(PathExtension(s)));});break;}
            }
            ++leaf;
        }
        std::printf("leaves: %llu cases\n",(unsigned long long)leaf);

        // 2. Catalogue dependencies 2966760 / 2967c40.
        uint64_t dependencyCases=0,dependencyFound=0;
        for(int trial=0;trial<3000;++trial){
            front=base;regions.clear();answers.clear();
            const uint32_t n=Below(5)==0?0:uint32_t(1+Below(150));
            auto* keys=static_cast<uint64_t*>(Alloc(uint64_t(n)*8+8));
            uint64_t k=Random()%1000;for(uint32_t i=0;i<n;++i){k+=1+Below(1000);keys[i]=Below(3)==0?(k|0x8000000000000000ull):k;}
            std::sort(keys,keys+n);
            auto* kinds=static_cast<int8_t*>(Alloc(n+1));for(uint32_t i=0;i<n;++i)kinds[i]=int8_t(Below(30))-2;
            const uint32_t chainCount=8+uint32_t(Below(16));
            auto* edges=static_cast<int32_t*>(Alloc(uint64_t(n)*16+64));
            auto* first=static_cast<int32_t*>(Alloc(uint64_t(n)*4+4));
            auto* chains=static_cast<int32_t*>(Alloc(uint64_t(chainCount+8)*4));
            uint32_t at=0;
            for(uint32_t i=0;i<n;++i){
                if(Below(3)==0){first[i]=-1;continue;}
                first[i]=int32_t(at);
                const uint32_t m=uint32_t(Below(4));
                for(uint32_t j=0;j<m;++j)edges[at++]=int32_t(Below(n));
                edges[at++]=Below(4)==0?int32_t(0x80000000u|uint32_t(Below(chainCount))):-1;
            }
            // Chain targets are tail lists without further chains (the shipped tables terminate; random cycles would not).
            std::vector<int32_t> tails;
            for(int t=0;t<3;++t){tails.push_back(int32_t(at));const uint32_t m=uint32_t(Below(3));for(uint32_t j=0;j<m;++j)edges[at++]=int32_t(Below(n?n:1));edges[at++]=-1;}
            for(uint32_t i=0;i<chainCount+8;++i)chains[i]=Below(3)?tails[Below(3)]:int32_t(Below(2))-1;
            auto* catalogue=static_cast<uint8_t*>(Alloc(0x30));
            Write(catalogue,0,n);Write(catalogue,8,keys);Write(catalogue,0x10,kinds);Write(catalogue,0x18,first);
            Write(catalogue,0x20,edges);Write(catalogue,0x28,chains);
            const int32_t count=int32_t(Below(8));
            auto* ids=static_cast<uint64_t*>(Alloc(uint64_t(count)*8+8));
            for(int32_t i=0;i<count;++i)ids[i]=n&&Below(4)?keys[Below(n)]:Random();
            const int32_t chainBase=int32_t(Below(10));const uint8_t all=uint8_t(Below(2));
            auto* out=static_cast<uint8_t*>(Alloc(0x18));std::memset(out,0x5a,0x18);
            Compare("2966760",[&]{reinterpret_cast<void*(MSABI*)(void*,const void*,const uint64_t*,int32_t,int32_t,void*,uint8_t,uint8_t)>
                    (Native(0x2966760))(out,catalogue,ids,count,chainBase,threadHeader,0,all);return uint64_t(0);},
                [&]{QueryAssetDependencies(*reinterpret_cast<AssetDependencies*>(out),catalogue,ids,count,chainBase,
                    reinterpret_cast<msm2::scratch::Header*>(threadHeader),all,port,Maps());return uint64_t(0);});
            dependencyFound+=Read<uint32_t>(out,0);++dependencyCases;
        }
        std::printf("dependencies: %llu queries, %llu dependencies\n",(unsigned long long)dependencyCases,(unsigned long long)dependencyFound);

        // 3. 2961f70: dependency acquire.
        for(int trial=0;trial<3000;++trial){
            front=base;regions.clear();answers.clear();
            auto* m=static_cast<uint8_t*>(Alloc(0x140));Fake f=BuildManager(m,false);
            uint64_t id=Below(4)==0?0:Below(2)?f.ids[Below(f.ids.size())]:NextId();
            answers[2001]={Below(3)==0?0:uint64_t(uintptr_t(AnyRecord(f)))};ScriptVf(23,{0});
            image.ref<uint32_t>(0xbaa0ed0)=uint32_t(Random());
            Compare("2961f70",[&]{reinterpret_cast<void(MSABI*)(void*,uint64_t)>(Native(0x2961f70))(m,id);return uint64_t(0);},
                    [&]{AcquireAssetDependency(m,id,image.ref<uint32_t>(0xbaa0ed0),port);return uint64_t(0);});
        }
        std::printf("2961f70: 3000 acquires\n");

        // 4. Completion list 2965bc0 with 29622d0 / 2a41fe0 on the FileSystem commit ring.
        AddRegion(0x9f0d860,8);AddRegion(0xbb8ee98,0xe8);
        image.ref<uint64_t>(0xc1b1790)=0;
        uint64_t posted=0;
        for(int trial=0;trial<3000;++trial){
            front=base;answers.clear();
            std::array<void*,25>* registered=static_cast<std::array<void*,25>*>(Alloc(sizeof(std::array<void*,25>)));registered->fill(nullptr);
            std::vector<Fake> fakes;
            const int managers=1+int(Below(3));std::vector<int> slots;
            for(int i=0;i<managers;++i){int s;do s=int(Below(25));while(std::find(slots.begin(),slots.end(),s)!=slots.end());slots.push_back(s);
                auto* m=static_cast<uint8_t*>(Alloc(0x140));fakes.push_back(BuildManager(m,false));(*registered)[s]=m;}
            const bool allRegistered=Below(4)==0;
            if(allRegistered)for(auto& p:*registered)if(!p){p=fakes[0].m;}
            auto* list=static_cast<uint8_t*>(Alloc(0x3c030));std::memset(list,0,0x3c030);
            const int32_t n=int32_t(Below(7));Write(list,0x3c000,n);
            for(int32_t e=0;e<n;++e){
                uint8_t* entry=list+e*0x18;
                const int which=int(Below(fakes.size()));
                Write(entry,0,Below(3)?names[Below(names.size())]:nullptr);
                Write(entry,8,Below(5)?fakes[which].ids[Below(fakes[which].ids.size())]:(Below(2)?0:NextId()));
                Write<uint32_t>(entry,0x10,uint32_t(Random()));
                Write<int32_t>(entry,0x14,allRegistered&&Below(3)==0?-1:slots[which]);
                if(!allRegistered&&Read<uint64_t>(entry,8)==0&&Below(2))Write<int32_t>(entry,0x14,-1);
            }
            image.ref<uint8_t>(0x9f0d860)=0;
            auto* ringMemory=Alloc(0x10000,64);std::memset(image.at(0xbb8ee98),0,0xe8);
            msm2::ring::Initialize(image.at(0xbb8ee98),ringMemory,0x10000,port);
            ScriptVf(11,Bytes(6,2));ScriptVf(10,{0,0,Below(2),0,1});ScriptVf(12,{1});
            answers[2000]=Bytes(4,500);
            const AssetPostState post{image.ref<uint8_t>(0x9f0d860),image.at(0xbb8ee98)};
            // 29622d0's packed word byte 3 is an uninitialized stack byte ([rsp+33]); the port writes 0.
            normalize=[&]{
                uint8_t* r=image.at(0xbb8ee98);auto* memory=Read<uint8_t*>(r,0x10);
                for(uint32_t at=0;at+0x38<=Read<uint32_t>(r,0);at+=0x38)memory[at+0x2f]=0;
            };
            Compare("2965bc0",[&]{reinterpret_cast<void(MSABI*)(void*,void*,int32_t)>(Native(0x2965bc0))(list,registered->data(),25);return uint64_t(0);},
                [&]{FlushAssetCompletions(*reinterpret_cast<AssetCompletions*>(list),registered->data(),25,image.ref<uint64_t>(0xc1b1790),post,port);return uint64_t(0);});
            posted+=Read<uint32_t>(image.at(0xbb8ee98),0)?1:0;
        }
        regions.clear();normalize=nullptr;
        std::printf("2965bc0: 3000 lists (%llu posted)\n",(unsigned long long)posted);

        // 5. Ready Queue 295cfc0 with version labels 307e5a0.
        AddRegion(0xbaa0c78,0x148);AddRegion(0xc149d60,0x88);
        uint64_t popped=0;
        for(int trial=0;trial<3000;++trial){
            front=base;answers.clear();
            auto* values=static_cast<uint64_t*>(Alloc(16*8));
            for(int t=0;t<17;++t){values[t%16]=Random()&0x0fffffffffffffffull;Write<void*>(image.at(0xc149d60),size_t(t)*8,&values[t%16]);}
            std::memset(image.at(0xbaa0c78),0,0x148);
            void* ring=image.at(0xbaa0c78+0x70);
            msm2::ring::Initialize(ring,Alloc(0x800,64),0x800,port);
            const int jobs=int(Below(6));
            for(int j=0;j<jobs;++j){
                auto* job=static_cast<uint8_t*>(msm2::ring::Reserve(ring,0xb0,nullptr,0,port));
                for(int b=0;b<0xb0;++b)job[b]=uint8_t(Random());
                const uint64_t tag=Below(16);const uint64_t current=values[tag];
                const uint64_t delta=Below(3)==0?Random():Below(5);
                Write<uint64_t>(job,8,tag<<60|((Below(2)?current+delta:current-delta)&0x0fffffffffffffffull));
                msm2::ring::Commit(ring,0xb0,port);
            }
            if(Below(2)){Write<uint64_t>(image.at(0xbaa0c78),0x118,1);if(jobs)msm2::ring::Peek(ring,0xb0,0,port);else Write<uint64_t>(image.at(0xbaa0c78),0x118,0);}
            auto* out=static_cast<void**>(Alloc(64));
            const int pops=1+int(Below(3));
            Compare("295cfc0",[&]{uint64_t r=0;for(int i=0;i<pops;++i)r=r*2+(reinterpret_cast<uint8_t(MSABI*)(void**)>(Native(0x295cfc0))(out+i)&1);return r;},
                [&]{uint64_t r=0;for(int i=0;i<pops;++i)r=r*2+PopReadyAssetJob(out[i],*reinterpret_cast<AssetLoaderData*>(image.at(0xbaa0c78)),
                        reinterpret_cast<const void* const*>(image.at(0xc149d60)),port);return r;});
            ++popped;
            auto* label=static_cast<uint64_t*>(Alloc(8));const uint64_t tag=Below(16);
            *label=tag<<60|((values[tag]+(Below(2)?Random():Below(9)-4))&0x0fffffffffffffffull);
            Compare("307e5a0",[&]{return uint64_t(reinterpret_cast<uint8_t(MSABI*)(const uint64_t*)>(Native(0x307e5a0))(label)&1);},
                [&]{return uint64_t(VersionLabelCurrent(*label,reinterpret_cast<const void* const*>(image.at(0xc149d60))));});
        }
        regions.clear();
        std::printf("295cfc0: %llu queues\n",(unsigned long long)popped);

        // 6. Localization upkeep 2adc320 / 2adc280.
        for(int trial=0;trial<3000;++trial){
            front=base;regions.clear();answers.clear();
            auto* m=static_cast<uint8_t*>(Alloc(0x1b0));Fake f=BuildManager(m,false);
            for(int i=0x140;i<0x1b0;++i)m[i]=uint8_t(Random());
            Write<int32_t>(m,0x12c,int32_t(Below(6)));Write(m,0x118,Below(2)?nullptr:static_cast<void*>(RecordOf(f)));
            ScriptVf(15,Bytes(1,2));answers[2004]={Below(2)?0:uint64_t(uintptr_t(RecordOf(f)))};
            Compare("2adc320",[&]{F1(Native(0x2adc320))(m);return uint64_t(0);},[&]{UpdateLocalizationManager(m,port);return uint64_t(0);});
        }
        std::printf("2adc320: 3000 states\n");

        // 7. Pointer-keyed map erase 3095f30 and the stale file-handle purge 2a46b80.
        auto Hash=[](uint64_t k){const uint64_t h=k*0x9e3779b1ull;return uint32_t(h>>32)^uint32_t(h);};
        for(int trial=0;trial<3000;++trial){
            front=base;regions.clear();answers.clear();
            const uint32_t capacity=uint32_t(4+Below(40));
            auto* map=static_cast<uint8_t*>(Alloc(0x40));std::memset(map,0,0x40);
            auto* keys=static_cast<uint64_t*>(Alloc(capacity*8));std::memset(keys,0,capacity*8);
            auto* values=static_cast<uint8_t*>(Alloc(capacity*0x24));for(uint32_t i=0;i<capacity*0x24;++i)values[i]=uint8_t(Random());
            Write(map,0,keys);Write(map,8,values);Write<uint32_t>(map,0x14,capacity);Write<uint32_t>(map,0x20,0x24);
            const uint32_t frame=uint32_t(10+Below(20));
            const uint32_t n=uint32_t(Below(capacity));std::vector<uint64_t> inserted;
            for(uint32_t i=0;i<n;++i){
                const uint64_t key=Below(6)?(Random()|1):(inserted.empty()?1:inserted[0]+capacity*0);  // collisions via shared buckets
                if(std::find(inserted.begin(),inserted.end(),key)!=inserted.end())continue;
                uint32_t s=Hash(key)%capacity;while(keys[s])s=(s+1)%capacity;
                keys[s]=key;Write<uint32_t>(values,size_t(s)*0x24,frame-3+uint32_t(Below(7)));inserted.push_back(key);
            }
            Write<int32_t>(map,0x10,int32_t(inserted.size()));
            if(Below(2)){
                const uint64_t key=Below(5)&&!inserted.empty()?inserted[Below(inserted.size())]:Random();
                Compare("3095f30",[&]{return uint64_t(reinterpret_cast<uint8_t(MSABI*)(void*,uint64_t)>(Native(0x3095f30))(map,key)&1);},
                        [&]{return uint64_t(ErasePointerKey(map,key));});
            } else {
                image.ref<uint32_t>(0xc10e6f4)=frame;
                Compare("2a46b80",[&]{F1(Native(0x2a46b80))(map);return uint64_t(0);},
                        [&]{PurgeStaleFileHandles(map,image.ref<uint32_t>(0xc10e6f4),port);return uint64_t(0);});
            }
        }
        std::printf("3095f30/2a46b80: 3000 maps\n");

        // 8. Frame timing 2c8c1b0, 2c83700, 295da80.
        AddRegion(0xc0b2a68,4);AddRegion(0xc0b46f0,0x24);
        const FrameTimingConstants frameK{image.ref<float>(0x53b8f54),image.ref<float>(0x52fb460)};
        const LoadingScaleConstants scaleK{image.ref<float>(0x52f5cb8),image.ref<float>(0x5d29b8c),image.ref<float>(0x52f9954)};
        for(int trial=0;trial<3000;++trial){
            front=base;answers.clear();
            for(int i=0;i<8;++i)image.ref<float>(0xc0b46f0+4*i)=Below(4)==0?0.0f:float(Below(1000))*1.0e-4f;
            image.ref<int32_t>(0xc0b4710)=int32_t(Below(8));
            image.ref<float>(0xc0b2a68)=Below(3)==0?float(Below(100))*1.0e-3f-0.02f:0.0f;
            for(int i=0;i<0x110;++i)displaySettings[i]=uint8_t(Random());
            Write<uint32_t>(displaySettings,0x38,Below(3)==0?0:uint32_t(Below(240)));
            displaySettings[0]=uint8_t(Below(2));displaySettings[1]=uint8_t(Below(2));
            answers[2003]={Below(4)==0?0:uint64_t(30+Below(200))};
            const FrameTimingState timing{reinterpret_cast<const float*>(image.at(0xc0b46f0)),image.ref<int32_t>(0xc0b4710),image.ref<float>(0xc0b2a68)};
            const int32_t count=int32_t(Below(12))-1,size=int32_t(1+Below(8)),cursor=int32_t(Below(uint64_t(size)));
            Compare("2c8c1b0",[&]{const float v=reinterpret_cast<float(MSABI*)(const float*,int32_t,int32_t,int32_t)>(Native(0x2c8c1b0))(timing.history,count,cursor,size);return uint64_t(std::bit_cast<uint32_t>(v));},
                [&]{return uint64_t(std::bit_cast<uint32_t>(FrameTimeAverage(timing.history,count,cursor,size)));});
            Compare("2c83700",[&]{const float v=reinterpret_cast<float(MSABI*)(void*)>(Native(0x2c83700))(image.at(0xc0b28b0));return uint64_t(std::bit_cast<uint32_t>(v));},
                [&]{return uint64_t(std::bit_cast<uint32_t>(TargetFrameTime(timing,frameK,port)));});
            const float x=float(Below(1000))*1.0e-3f;
            Compare("295da80",[&]{const float v=reinterpret_cast<float(MSABI*)(float)>(Native(0x295da80))(x);return uint64_t(std::bit_cast<uint32_t>(v));},
                [&]{return uint64_t(std::bit_cast<uint32_t>(LoadingFrameScale(x,timing,frameK,scaleK,port)));});
        }
        regions.clear();
        std::printf("frame timing: 3000 x 3\n");

        // 9. The whole frame 295e980(1) over registered fake managers.
        regions.clear();
        for(auto [rva,n]:std::initializer_list<std::pair<uint64_t,size_t>>{{0xbaa0c78,0x270},{0xbaa0f00,0x3c030},{0x9efcfc8,0xd8},
            {0x9f15810,0x1b0},{0x9f9ace0,0x3d0},{0xbd0f0a0,0x40},{0xc142958,0x20},{0xc142b40,0x118},{0xbd53ce0,8},{0xc0b2a68,4},
            {0xc0b46f0,0x24},{0xc10e6f4,4},{0xc1b108c,4},{0xc1b1790,8},{0xbadd160,0x40},{0xc0bd738,4},{0xc149d60,0x88},
            {0x9f0d860,8},{0xbb8ee98,0xe8},{0xbec7150+0x8008,8},{0xbd24dd0,4},{0x9f16630,0x50},{0x9f16170,0x50},
            {0x9f0d110,0x50}})AddRegion(rva,n);
        const AssetFrameConstants frameConstants{image.ref<float>(0x5367be0),image.ref<float>(0x5308774),image.ref<float>(0x52f5cb8),
            image.ref<float>(0x5d29b8c),image.ref<float>(0x52f9954),image.ref<float>(0x54278ec),image.ref<float>(0x530cc60),frameK};
        const std::vector<uint8_t> installedZone(image.at(0x9f9ace0),image.at(0x9f9ace0)+0x3d0);
        uint64_t frames=0,frameJobs=0,frameHandled=0,frameUpdates=0,frameReleases=0,framePosts=0,frameCreates=0,frameEvents=0,frameDeferred=0,frameKinds=0;
        for(int trial=0;trial<4000;++trial){
            front=base;answers.clear();
            for(auto& r:regions)std::memset(r.p,0,r.n);
            std::memcpy(image.at(0x9f9ace0),installedZone.data(),installedZone.size());
            Write<int32_t>(image.at(0x9f9ace0),0x2a8,-int32_t(Below(2)));Write<uint32_t>(image.at(0x9f9ace0),0x298,uint32_t(Below(80)));
            // Registered managers.
            auto* registered=reinterpret_cast<void**>(image.at(0xbaa0dd0));
            std::vector<Fake> fakes;std::vector<int> slots;
            uint8_t* localization=image.at(0x9f15810);
            {Fake f=BuildManager(localization,false);for(int i=0x140;i<0x1b0;++i)localization[i]=uint8_t(Random());
             Write<int32_t>(localization,0x12c,int32_t(Below(5)));Write(localization,0x118,Below(2)?nullptr:static_cast<void*>(RecordOf(f)));
             if(Below(2)){registered[15]=localization;fakes.push_back(f);slots.push_back(15);}}
            const int managers=1+int(Below(3));
            for(int i=0;i<managers;++i){int s;do s=int(Below(25));while(std::find(slots.begin(),slots.end(),s)!=slots.end());
                auto* m=static_cast<uint8_t*>(Alloc(0x140));fakes.push_back(BuildManager(m,Below(2)));slots.push_back(s);registered[s]=m;}
            // Priority table: installed kinds 0..24 in a shuffled order.
            std::array<int,25> order;for(int i=0;i<25;++i)order[i]=i;
            for(int i=24;i>0;--i)std::swap(order[i],order[Below(uint64_t(i)+1)]);
            for(int e=0;e<25;++e){uint8_t* entry=image.at(0x9efcfd0)+e*8;Write<int32_t>(entry,0,int32_t(Random()));entry[4]=uint8_t(order[e]);entry[5]=uint8_t(Random());}
            image.ref<float>(0xbaa0ea4)=float(Below(1001))*1.0e-3f;
            image.ref<uint32_t>(0xbaa0ea0)=uint32_t(Below(2));
            image.ref<uint32_t>(0xbaa0ed0)=uint32_t(Below(60));
            // Engine/EngineAmortization budgets, application phase, frame timing.
            for(int i=0;i<8;++i)Write<float>(image.at(0xc142958),0xc+4*i/2*2,0.0f);
            Write<float>(image.at(0xc142958),0xc,float(Below(20))*1.0e-4f);Write<float>(image.at(0xc142958),0x10,float(Below(40))*1.0e-4f);
            image.at(0xc142958)[0x14]=uint8_t(Below(2));
            Write<float>(image.at(0xc142958),0x18,float(Below(20))*1.0e-4f);Write<float>(image.at(0xc142958),0x1c,float(Below(40))*1.0e-4f);
            image.ref<float>(0xc142c4c)=float(Below(40))*1.0e-4f;
            auto* app=static_cast<uint8_t*>(Alloc(0x8c0));Write<int32_t>(app,0x8b8,int32_t(Below(7)));image.ref<void*>(0xbd53ce0)=app;
            for(int i=0;i<8;++i)image.ref<float>(0xc0b46f0+4*i)=float(Below(400))*1.0e-4f;
            image.ref<int32_t>(0xc0b4710)=int32_t(Below(8));
            image.ref<float>(0xc0b2a68)=Below(4)==0?0.03f:0.0f;
            for(int i=0;i<0x110;++i)displaySettings[i]=uint8_t(Random());
            Write<uint32_t>(displaySettings,0x38,Below(2)?0:uint32_t(Below(240)));
            answers[2003]={uint64_t(Below(3)?60:0)};
            // File handles, frame, catalogue, labels.
            {auto* map=image.at(0xbd0f0a0);const uint32_t cap=8;auto* keys=static_cast<uint64_t*>(Alloc(cap*8));std::memset(keys,0,cap*8);
             auto* values=static_cast<uint8_t*>(Alloc(cap*0x24));std::memset(values,0,cap*0x24);
             Write(map,0,keys);Write(map,8,values);Write<uint32_t>(map,0x14,cap);Write<uint32_t>(map,0x20,0x24);
             const uint32_t frame=20;image.ref<uint32_t>(0xc10e6f4)=frame;int32_t count=0;
             for(uint32_t i=0;i<Below(5);++i){const uint64_t key=Random()|1;uint32_t s=Hash(key)%cap;while(keys[s])s=(s+1)%cap;keys[s]=key;
                 Write<uint32_t>(values,size_t(s)*0x24,frame-3+uint32_t(Below(7)));++count;}
             Write<int32_t>(map,0x10,count);}
            {const uint32_t n=uint32_t(Below(3)?0:1+Below(20));
             auto* keys=static_cast<uint64_t*>(Alloc(uint64_t(n)*8+8));
             std::vector<uint64_t> pool;for(auto& f:fakes)for(auto id:f.ids)if(id)pool.push_back(id);
             for(uint32_t i=0;i<n;++i)keys[i]=!pool.empty()&&Below(2)?pool[Below(pool.size())]:NextId();
             std::sort(keys,keys+n);n&&(void(std::unique(keys,keys+n)),0);
             auto* kinds=static_cast<int8_t*>(Alloc(n+1));for(uint32_t i=0;i<n;++i)kinds[i]=int8_t(slots[Below(slots.size())]);
             auto* first=static_cast<int32_t*>(Alloc(uint64_t(n)*4+4));auto* edges=static_cast<int32_t*>(Alloc(uint64_t(n)*12+16));
             auto* chains=static_cast<int32_t*>(Alloc(64));for(int i=0;i<16;++i)chains[i]=-1;
             uint32_t at=0;for(uint32_t i=0;i<n;++i){first[i]=Below(2)?-1:int32_t(at);if(first[i]>=0){if(Below(2))edges[at++]=int32_t(Below(n));edges[at++]=-1;}}
             uint8_t* catalogue=image.at(0xbadd160);
             Write(catalogue,0,n);Write(catalogue,8,keys);Write(catalogue,0x10,kinds);Write(catalogue,0x18,first);Write(catalogue,0x20,edges);Write(catalogue,0x28,chains);
             image.ref<int32_t>(0xc0bd738)=int32_t(Below(9));}
            auto* values=static_cast<uint64_t*>(Alloc(16*8));
            for(int t=0;t<17;++t){values[t%16]=Random()&0x0fffffffffffffffull;Write<void*>(image.at(0xc149d60),size_t(t)*8,&values[t%16]);}
            // Rings: the loader's Ready Queue with jobs, the FileSystem commit ring.
            msm2::ring::Initialize(image.at(0xbaa0c78+0x70),Alloc(0x2000,64),0x2000,port);
            const int jobs=int(Below(5));
            for(int j=0;j<jobs;++j){
                auto* job=static_cast<uint8_t*>(msm2::ring::Reserve(image.at(0xbaa0c78+0x70),0xb0,nullptr,0,port));
                for(int b=0;b<0xb0;++b)job[b]=uint8_t(Random());
                const uint64_t tag=Below(4)==0?Below(16):0;
                Write<uint64_t>(job,8,tag<<60|(values[tag]&0x0fffffffffffffffull));
                Write<uint32_t>(job,0x10,Below(3)?1:uint32_t(Below(3)));
                const int which=int(Below(fakes.size()));
                Write<uint64_t>(job,0x14,Below(4)?fakes[which].ids[Below(fakes[which].ids.size())]:0);
                job[0x20]=uint8_t(slots[which]);
                msm2::ring::Commit(image.at(0xbaa0c78+0x70),0xb0,port);
            }
            image.ref<uint8_t>(0x9f0d860)=0;msm2::ring::Initialize(image.at(0xbb8ee98),Alloc(0x10000,64),0x10000,port);
            image.ref<int32_t>(0xbb8ee98+0xe0)=int32_t(Below(2));
            image.ref<uint32_t>(0xbd24dd0)=uint32_t(Below(3));
            for(uint64_t m:{0x9f16630,0x9f16170,0x9f0d110}){image.ref<uint64_t>(m+0x40)=Random();image.ref<uint64_t>(m+0x48)=Below(0x400);}
            // Completion list entries for registered managers.
            {uint8_t* list=image.at(0xbaa0f00);const int32_t n=int32_t(Below(4));Write(list,0x3c000,n);
             for(int32_t e=0;e<n;++e){uint8_t* entry=list+e*0x18;const int which=int(Below(fakes.size()));
                 Write(entry,0,Below(3)?names[Below(names.size())]:nullptr);
                 Write(entry,8,fakes[which].ids[Below(fakes[which].ids.size())]);
                 Write<uint32_t>(entry,0x10,uint32_t(Random()));Write<int32_t>(entry,0x14,slots[which]);}}
            normalize=[&]{
                uint8_t* r=image.at(0xbb8ee98);auto* memory=Read<uint8_t*>(r,0x10);
                for(uint32_t at=0;at+0x38<=Read<uint32_t>(r,0);at+=0x38)memory[at+0x2f]=0;
            };
            // Script.
            for(int slot:{2,3,9})ScriptVf(slot,{0});
            ScriptVf(14,Bytes(3,2));ScriptVf(15,Bytes(2,2));ScriptVf(18,Bytes(6,5));ScriptVf(5,{0});ScriptVf(17,{0});
            ScriptVf(11,{1,0,1});ScriptVf(10,{0,0,1});ScriptVf(12,{1});ScriptVf(23,{0});ScriptVf(24,{0});ScriptVf(25,{0});ScriptVf(6,{0});ScriptVf(26,{0});
            answers[2000]=Below(3)?Bytes(12,40):Bytes(12,4000);
            answers[2001]={0};
            answers[2002]={1,Below(2),Below(2),1,Below(2)};
            answers[2004]={0};
            AssetFrameState state{registered,image.at(0x9efcfc8),image.ref<float>(0xbaa0ea4),image.ref<float>(0xbaa0ec0),
                image.ref<int64_t>(0xbaa0dc0),image.ref<double>(0xbaa0dc8),image.ref<void*>(0xbaa0e98),image.ref<uint32_t>(0xbaa0ea0),
                image.ref<uint64_t>(0xbaa0ea8),image.ref<uint32_t>(0xbaa0ed0),*reinterpret_cast<AssetLoaderData*>(image.at(0xbaa0c78)),
                *reinterpret_cast<AssetCompletions*>(image.at(0xbaa0f00)),image.at(0xc142958),image.ref<float>(0xc142c4c),
                *reinterpret_cast<const int32_t*>(app+0x8b8),
                {reinterpret_cast<const float*>(image.at(0xc0b46f0)),image.ref<int32_t>(0xc0b4710),image.ref<float>(0xc0b2a68)},
                localization,image.at(0x9f9ace0),image.at(0xbd0f0a0),image.ref<uint32_t>(0xc10e6f4),image.ref<uint32_t>(0xc1b108c),
                image.ref<uint64_t>(0xc1b1790),image.at(0xbadd160),image.ref<int32_t>(0xc0bd738),
                reinterpret_cast<const void* const*>(image.at(0xc149d60)),{image.ref<uint8_t>(0x9f0d860),image.at(0xbb8ee98)},
                image.ref<int32_t>(0xbb8ee98+0xe0),image.at(0x9f16630),image.at(0x9f16170),image.at(0x9f0d110),image.at(0xc0bd340),
                image.at(0x9f16c90)};
            Compare("295e980",[&]{reinterpret_cast<void(MSABI*)(uint8_t)>(Native(0x295e980))(1);return uint64_t(0);},
                [&]{UpdateAssetFrame(1,state,frameConstants,port);return uint64_t(0);});
            normalize=nullptr;
            ++frames;frameJobs+=uint64_t(jobs);
            for(auto& e:events){frameHandled+=e.rfind("handle",0)==0;frameUpdates+=e=="update";frameReleases+=e.rfind("vf24",0)==0||e.rfind("vf25",0)==0;
                framePosts+=e.rfind("wake x+bb8",0)==0;frameDeferred+=e.rfind("idle",0)==0;frameKinds+=e.rfind("2b21cd0",0)==0||e.rfind("2aed8a0",0)==0||e.rfind("2cf2150",0)==0;frameCreates+=e.rfind("create",0)==0;frameEvents+=1;}
        }
        std::printf("frame: %llu frames, %llu ready jobs, %llu handled, %llu submits, %llu releases, %llu posts, %llu dependency creates, %llu boundary calls\n",
            (unsigned long long)frames,(unsigned long long)frameJobs,(unsigned long long)frameHandled,(unsigned long long)frameUpdates,
            (unsigned long long)frameReleases,(unsigned long long)framePosts,(unsigned long long)frameCreates,(unsigned long long)frameEvents);
        std::printf("frame: %llu deferred retries, %llu kind completions\n",(unsigned long long)frameDeferred,(unsigned long long)frameKinds);
        std::printf("asset frame: %llu checks, 0 differences\n",(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"asset frame: %s\n",e.what());return 1;}
}
