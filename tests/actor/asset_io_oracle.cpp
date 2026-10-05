// The Asset IO thread's request handler 2a42eb0 and its callees (2a44230 TOC rows + 3080580/2a427e0 sort, load
// jobs 295cc50/295cdf0/295d170/295d310 on the Ready Queue ring 3134cc0/31344b0, 2a45890/295d6e0 type check,
// 2a45e70/2a45990 read batches) against the intact originals over the same exe .data regions (FileSystem bb8ee98,
// request table bb8ef80, StreamingFileSystem bd0ef80, labels c149d60, loader baa0c78, languages a0160d4/d8) and a
// random archive TOC. Sections, conditions, the thread id, archive opens, the load callback bd0efe8 and the IO system
// 32265a0/32265d0/3226710 are recorders; a sleep on the Ready Queue's "space freed" stands for the frame consuming
// every published job.
#include "msm2/asset_io.h"
#include "msm2/file_system.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x4173736574496f21ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
uint64_t Below(uint64_t n){return n?Random()%n:0;}
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
alignas(64) std::array<uint8_t,1<<20> arena;
std::vector<std::string> events;
std::string Where(const void* p){
    const auto a=uintptr_t(p);
    if(a>=uintptr_t(arena.data())&&a<uintptr_t(arena.data())+arena.size())return "a+"+std::to_string(a-uintptr_t(arena.data()));
    if(exe&&a>=exe->base&&a<exe->base+exe->size)return "x+"+std::to_string(a-exe->base);
    return std::to_string(a);
}
void Log(std::string s){events.push_back(std::move(s));}
constexpr uint32_t kRing=0x70,kRingBase=0x80000;
uint8_t* Loader(){return exe->at(0xbaa0c78);}
// Answers, by call order.
std::vector<uint64_t> answers;size_t cursor=0;
uint64_t Answer(){return cursor<answers.size()?answers[cursor++]:0;}
uint32_t bufferCursor=0;
MSABI void NLock(void* s){Log("lock "+Where(s));}
MSABI void NUnlock(void* s){Log("unlock "+Where(s));}
MSABI uint8_t NTryLock(void* s){Log("trylock "+Where(s));return uint8_t(Answer()&1);}
MSABI void NWake(void* c){Log("wake "+Where(c));}
MSABI void NWakeAll(void* c){Log("wakeall "+Where(c));}
// The frame consumed everything published: the read cursor reaches the write cursor.
MSABI uint32_t NSleep(void* c,void* s){
    Log("sleep "+Where(c)+" "+Where(s));
    uint8_t* ring=Loader()+kRing;
    if(c==ring+0x58){Write<uint32_t>(ring,8,uint32_t(Read<uint64_t>(ring,0)));Write<uint32_t>(ring,0xc,0);}
    else throw std::runtime_error("sleep on an unexpected condition");
    return 1;
}
MSABI uint32_t NThread(){Log("thread");return 0x2a;}
MSABI uint8_t NOpen(void* worker,int32_t index){
    Log("open "+std::to_string(index));
    Write<uint32_t>(Read<uint8_t*>(worker,0x78),uint64_t(int64_t(index))*4,1);
    return uint8_t(Answer()&1);
}
MSABI uint8_t NLoad(void* job,const void* header,void* context){
    Log("load "+Where(job)+" "+Where(header)+" "+Where(context)+" "+std::to_string(Read<uint8_t>(job,0x22)));
    const uint64_t a=Answer();
    if(!(a&7))return 0;
    const uint32_t n=uint32_t((a>>3)%4);
    Write<uint32_t>(job,0x24,n);
    for(uint32_t b=0;b<n;++b){
        uint8_t* row=Read<uint8_t*>(job,0x28)+b*0x18;
        Write<uint64_t>(row,0,uint64_t(0x5000000)+(bufferCursor++)*0x100);
        const uint64_t pick=Answer();
        const uint32_t bytes=pick%5==0?0u:pick%7==0?uint32_t(0x1800000+pick%0x900000):uint32_t(1+pick%0x40000);
        Write<uint32_t>(row,8,bytes);row[0x10]=uint8_t((pick>>20)&1);
    }
    return 1;
}
MSABI uint64_t NReadMemory(void* q,void* d,uint32_t f,uint32_t o,uint32_t b,uint32_t* s,uint8_t c){
    Log("read "+Where(q)+" "+std::to_string(uintptr_t(d))+" "+std::to_string(f)+" "+std::to_string(o)+" "+std::to_string(b)+" "+Where(s)+" "+std::to_string(c));
    return 0;
}
MSABI uint64_t NSignal(void* q,void* e,void* d,uint64_t v){Log("signal "+Where(q)+" "+Where(e)+" "+Where(d)+" "+std::to_string(v));return 0;}
MSABI void NSubmit(void* q){Log("submit "+Where(q));}
[[noreturn]] void Unused(){throw std::runtime_error("unused service");}
struct Port final : msm2::fs::FileSystemServices {
    bool InitializeSection(void*,uint32_t) override {Unused();}
    void InitializeCondition(void*) override {Unused();}
    void Lock(void* s) override {NLock(s);}
    void Unlock(void* s) override {NUnlock(s);}
    void Wake(void* c) override {NWake(c);}
    void WakeAll(void* c) override {NWakeAll(c);}
    void Sleep(void* c,void* s) override {NSleep(c,s);}
    int64_t Counter() override {Unused();}
    void* CreateSystem() override {Unused();}
    void SetErrorCallback(uint64_t,uint8_t,void*) override {Unused();}
    void* CreateQueue(void*,const Queue&) override {Unused();}
    uint32_t OpenIoFile(void*,const char*) override {Unused();}
    uint64_t IoFileBytes(void*,uint32_t) override {Unused();}
    uint64_t ReadMemory(void* q,void* d,uint32_t f,uint32_t o,uint32_t b,uint32_t* s,uint8_t c) override {return NReadMemory(q,d,f,o,b,s,c);}
    uint64_t ReadObject(void*,void*,uint32_t,const void*,uint32_t,uint32_t,uint32_t,uint32_t*) override {Unused();}
    uint64_t Signal(void* q,void* e,void* d,uint64_t v) override {return NSignal(q,e,d,v);}
    void Submit(void* q) override {NSubmit(q);}
    uint32_t WaitAny(void* const*,uint32_t) override {Unused();}
    void* AllocatePermanent(uint64_t,uint32_t,const char*) override {Unused();}
    void* AllocateObject(uint64_t) override {Unused();}
    void LabelFailure() override {Unused();}
    const char* ModuleDirectory() override {Unused();}
    int64_t OpenFile(const char*) override {Unused();}
    int64_t FileSize(int64_t) override {Unused();}
    void ReadFile(int64_t,void*,uint32_t) override {Unused();}
    void SeekFile(int64_t,int64_t) override {Unused();}
    void CloseFile(int64_t) override {Unused();}
    bool FileExists(const char*) override {Unused();}
    void InitializeHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,uint64_t,uint64_t,const char*,uint8_t) override {Unused();}
    void* AllocateHeap(msm2::settings::LinearHeap&,uint64_t,uint64_t,const char*) override {Unused();}
    void* AllocateMain(uint64_t,const char*) override {Unused();}
    uint64_t Budget(const char*) override {Unused();}
    void RingSize(uint32_t) override {Unused();}
    uint32_t CreateThread(uint32_t,void*,uint32_t,const char*) override {Unused();}
    void* CreateEvent() override {Unused();}
    void HandleAssetRequest(void*,uint8_t*) override {Unused();}
    bool DispatchReads(void*,uint8_t,const void*,uint32_t) override {Unused();}
    uint8_t LooseRead(void*,void*,uint32_t,uint64_t,uint32_t) override {Unused();}
    void ExitThread() override {Unused();}
    uint32_t CurrentThreadId() override {return NThread();}
    bool ArchiveOpen(void* worker,int32_t index) override {return NOpen(worker,index);}
    uint8_t LoadCallback(uint64_t callback,void* job,const void* header,void* context) override {
        if(callback!=uint64_t(uintptr_t(&NLoad)))throw std::runtime_error("load callback identity");
        return NLoad(job,header,context);
    }
    bool TryLock(void* s) override {return NTryLock(s);}
    [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
} port;
struct Region {uint64_t rva,bytes;};
constexpr Region kRegions[]{{0xbb8ee98,0xe8},{0xbb8ef80,0x18*256},{0xbd0ef80,0x120},{0xc149d60,0x88},{0xbaa0c78,0x148},{0xa0160d4,8}};
std::vector<uint8_t> Snapshot(){
    std::vector<uint8_t> s;
    for(auto r:kRegions)s.insert(s.end(),exe->at(r.rva),exe->at(r.rva)+r.bytes);
    s.insert(s.end(),arena.begin(),arena.end());
    return s;
}
void Restore(const std::vector<uint8_t>& s){
    size_t at=0;
    for(auto r:kRegions){std::memcpy(exe->at(r.rva),s.data()+at,r.bytes);at+=r.bytes;}
    std::memcpy(arena.data(),s.data()+at,arena.size());
}
struct Built {uint8_t* worker;uint8_t* message;uint64_t* ids;uint8_t* entries;int32_t count;};
// A random TOC (4 languages, flags 0), asset headers, archives and the request message.
Built Build(){
    std::memset(arena.data(),0,arena.size());
    for(auto r:kRegions)for(uint64_t i=0;i<r.bytes;++i)exe->at(r.rva)[i]=uint8_t(Random());
    uint64_t front=0;auto alloc=[&](uint64_t n){front=(front+15)&~uint64_t(15);uint8_t* p=arena.data()+front;front+=n;return p;};
    uint8_t* worker=alloc(0x400);
    const uint32_t archives=1+uint32_t(Below(6));
    auto* open=alloc(archives*4);for(uint32_t i=0;i<archives;++i)Write<uint32_t>(open,i*4,uint32_t(Below(3)?1:0));
    const uint32_t headerCount=1+uint32_t(Below(12));
    auto* headers=alloc(headerCount*0x40);
    const uint32_t* kindTypes=reinterpret_cast<const uint32_t*>(exe->at(0x5d28f20));
    for(uint32_t h=0;h<headerCount;++h){
        uint8_t* hd=headers+h*0x40;for(int i=0;i<0x40;++i)hd[i]=uint8_t(Random());
        static const int kinds[]{0,1,2,3,0xe};
        Write<uint32_t>(hd,0,Below(6)?kindTypes[kinds[Below(5)]]:uint32_t(Random()));
        hd[5]=uint8_t(Below(4));
    }
    auto* spans=alloc(4*8*8);
    std::vector<uint64_t> pool;for(int i=0;i<200;++i)pool.push_back(Random());
    std::vector<uint64_t> allIds;std::vector<std::array<uint32_t,4>> allEntries;
    for(uint32_t lang=0;lang<4;++lang){
        std::vector<uint64_t> ids;for(auto id:pool)if(Below(2))ids.push_back(id);
        std::sort(ids.begin(),ids.end());
        Write<uint32_t>(spans,(lang*8)*8,uint32_t(allIds.size()));Write<uint32_t>(spans,(lang*8)*8+4,uint32_t(ids.size()));
        for(auto id:ids){
            allIds.push_back(id);
            allEntries.push_back({uint32_t(Random()),uint32_t(Below(archives)),uint32_t(Below(0x10000000)),
                                  Below(6)?uint32_t(Below(headerCount)*0x40):0xffffffffu});
        }
    }
    auto* tocIds=alloc(allIds.size()*8+8);for(size_t i=0;i<allIds.size();++i)Write(tocIds,i*8,allIds[i]);
    auto* tocEntries=alloc(allEntries.size()*16+16);
    for(size_t i=0;i<allEntries.size();++i)for(int k=0;k<4;++k)Write(tocEntries,i*16+k*4,allEntries[i][size_t(k)]);
    Write(worker,0x18,spans);Write(worker,0x20,tocIds);Write(worker,0x38,tocEntries);Write(worker,0x50,headers);Write(worker,0x78,open);
    // StreamingFileSystem: dx id, load callback, queue 3, version label 3, file ids.
    uint8_t* stream=exe->at(0xbd0ef80);
    Write<uint64_t>(stream,0,Below(3)?pool[Below(pool.size())]:Random());
    Write<uint64_t>(stream,0x68,uintptr_t(&NLoad));Write<void*>(stream,0x70,alloc(8));
    for(int q=0;q<4;++q)Write<void*>(stream,0xd0+q*8,Below(4)||q==3?alloc(8):nullptr);
    auto* labelObject=alloc(8);Write<uint64_t>(labelObject,0,uint64_t(1+Below(10))<<60);Write<void*>(stream,0xf0+3*8,labelObject);
    Write<uint64_t>(stream,0xb0+3*8,Random());
    auto* fileIds=alloc(archives*4+4);for(uint32_t i=0;i<archives;++i)Write<uint32_t>(fileIds,i*4,uint32_t(1+Below(1000)));
    Write<void*>(stream,0x110,fileIds);Write<uint32_t>(stream,0x118,archives);
    for(int l=0;l<12;++l)Write<void*>(exe->at(0xc149d60),l*8,alloc(8));
    // Loader: the Ready Queue ring with room for a few jobs.
    uint8_t* loader=Loader();
    uint8_t* ring=loader+kRing;
    const uint32_t size=0xb0*uint32_t(4+Below(24))*2;
    Write<uint64_t>(ring,0,uint64_t(size)<<32);Write<uint32_t>(ring,8,0);Write<uint32_t>(ring,0xc,0);
    Write<void*>(ring,0x10,arena.data()+kRingBase);Write<uint32_t>(ring,0x18,size);Write<uint32_t>(ring,0x1c,0);Write<uint32_t>(ring,0x20,0);
    if(Below(2)){const uint32_t at=uint32_t(Below(size/0xb0))*0xb0;Write<uint64_t>(ring,0,(uint64_t(size)<<32)|at);Write<uint32_t>(ring,8,at);}
    Write<uint32_t>(loader,0x10c,Below(5)?0u:uint32_t(Below(3)));Write<uint64_t>(loader,0x128,Below(4)?0u:0x2a);
    Write<int32_t>(exe->at(0xa0160d4),0,int32_t(Below(4)));Write<int32_t>(exe->at(0xa0160d8),0,int32_t(Below(4)));
    // The message: ids and 8-byte request entries.
    const int32_t count=int32_t(Below(5)?1+Below(40):1+Below(200));
    auto* ids=reinterpret_cast<uint64_t*>(alloc(uint64_t(count)*8));auto* entries=alloc(uint64_t(count)*8);
    for(int32_t i=0;i<count;++i){
        ids[i]=Below(5)?pool[Below(pool.size())]:Random();
        if(i&&Below(8)==0)ids[i]=ids[i-1];
        for(int k=0;k<8;++k)entries[i*8+k]=uint8_t(Random());
        entries[i*8]=uint8_t(Below(3)==0?0xe:Below(8)==0?Below(25):Below(4));
    }
    auto* message=alloc(0x68);
    Write<uint16_t>(message,0xc,uint16_t(count));Write(message,0x10,ids);Write(message,0x18,entries);
    std::memset(exe->at(0xbb8ef80),0,0x18*256);
    return {worker,message,ids,entries,count};
}
}  // namespace

int main(){
    try{
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        *image.at(0x50672d0)=0xc3;  // __chkstk reads the Windows TEB; the Linux stack below 2a42eb0's frame is committed on use
        image.patch_jump(0x3083150,reinterpret_cast<void*>(NLock));
        image.patch_jump(0x3083340,reinterpret_cast<void*>(NUnlock));
        image.patch_jump(0x3083370,reinterpret_cast<void*>(NTryLock));
        image.patch_jump(0x3083360,reinterpret_cast<void*>(NWake));
        image.patch_jump(0x30830e0,reinterpret_cast<void*>(NWakeAll));
        image.patch_jump(0x3083390,reinterpret_cast<void*>(NSleep));
        image.patch_jump(0x30836f0,reinterpret_cast<void*>(NThread));
        image.patch_jump(0x2a44050,reinterpret_cast<void*>(NOpen));
        image.patch_jump(0x32265a0,reinterpret_cast<void*>(NReadMemory));
        image.patch_jump(0x32265d0,reinterpret_cast<void*>(NSignal));
        image.patch_jump(0x3226710,reinterpret_cast<void*>(NSubmit));
        auto& data=*reinterpret_cast<msm2::fs::FileSystemData*>(image.at(msm2::fs::kFileSystemDataRva));
        auto& heaps=*reinterpret_cast<msm2::fs::FileSystemHeaps*>(image.at(msm2::fs::kFileSystemHeapsRva));
        auto& streaming=*reinterpret_cast<msm2::fs::StreamingData*>(image.at(msm2::fs::kStreamingRva));
        auto& labels=*reinterpret_cast<msm2::fs::VersionLabels*>(image.at(msm2::fs::kLabelsRva));
        msm2::fs::FileSystemState state{data,heaps,streaming,labels};
        const msm2::assets::ArchiveLanguageState languages{image.ref<int32_t>(0xa0160d8),image.ref<int32_t>(0xa0160d4),image.ref<uint64_t>(0xbd0ef80)};
        const msm2::fs::AssetIoState io{*reinterpret_cast<msm2::actor::AssetLoaderData*>(image.at(0xbaa0c78)),image.at(0xbb8ef80),languages,
            reinterpret_cast<const uint32_t*>(image.at(0x5d28f20)),reinterpret_cast<const uint64_t*>(image.at(0x5d35168))};
        const auto handle=reinterpret_cast<void(MSABI*)(void*,const void*)>(image.at(0x2a42eb0));
        const auto resolve=reinterpret_cast<int32_t(MSABI*)(void*,const void*,const void*,int32_t)>(image.at(0x2a44230));
        uint64_t handled=0,rowsTotal=0,reads=0,sleeps=0,loads=0,signals=0;
        for(int trial=0;trial<20000;++trial){
            const Built b=Build();
            answers.clear();for(int i=0;i<4000;++i)answers.push_back(Random());
            const int op=trial%4==0?1:0;
            const auto start=Snapshot();
            cursor=0;bufferCursor=0;events.clear();
            int64_t r1=0,r2=0;
            if(op==0)handle(b.worker,b.message);else r1=resolve(b.worker,b.ids,b.entries,b.count);
            const auto nativeEvents=events;const auto nativeState=Snapshot();const size_t nativeCursor=cursor;
            Restore(start);cursor=0;bufferCursor=0;events.clear();
            if(op==0)msm2::fs::HandleAssetRequest(b.worker,b.message,state,io,port);
            else r2=msm2::fs::ResolveAssetRequests(b.worker,b.ids,b.entries,b.count,state,io,port);
            if(events!=nativeEvents){size_t i=0;while(i<events.size()&&i<nativeEvents.size()&&events[i]==nativeEvents[i])++i;
                throw std::runtime_error("trial "+std::to_string(trial)+" op "+std::to_string(op)+": event "+std::to_string(i)+" native '"+
                    (i<nativeEvents.size()?nativeEvents[i]:"<end>")+"' port '"+(i<events.size()?events[i]:"<end>")+"'");}
            Require(r1==r2,"result");
            Require(cursor==nativeCursor,"answers consumed");
            const auto portState=Snapshot();
            if(portState!=nativeState){size_t i=0;while(portState[i]==nativeState[i])++i;
                throw std::runtime_error("trial "+std::to_string(trial)+" op "+std::to_string(op)+": state byte "+std::to_string(i)+" native "+
                    std::to_string(nativeState[i])+" port "+std::to_string(portState[i]));}
            ++checks;
            if(op==0)++handled;else rowsTotal+=uint64_t(r1);
            for(auto& e:nativeEvents){if(e.rfind("read ",0)==0)++reads;else if(e.rfind("sleep ",0)==0)++sleeps;else if(e.rfind("load ",0)==0)++loads;else if(e.rfind("signal ",0)==0)++signals;}
        }
        std::printf("asset io: 20000 roots (%llu requests handled, %llu resolved rows, %llu loads, %llu reads in %llu batches, %llu ring waits), %llu checks, 0 differences\n",
            (unsigned long long)handled,(unsigned long long)rowsTotal,(unsigned long long)loads,(unsigned long long)reads,(unsigned long long)signals,(unsigned long long)sleeps,
            (unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"asset io: %s\n",e.what());return 1;}
}
