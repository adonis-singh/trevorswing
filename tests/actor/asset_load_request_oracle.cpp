// Intact2a42210, language leaves, cached frequency and CRT jump; only declared external services controlled.
#include "msm2/asset_load_request.h"
#include "pe.h"
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#define MSABI __attribute__((ms_abi))
using namespace msm2::assets;
namespace {
template<class T> T Read(const void* p,size_t o=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+o,sizeof v);return v;}
template<class T> void Write(void* p,size_t o,T v){std::memcpy(static_cast<uint8_t*>(p)+o,&v,sizeof v);}
void Require(bool v,const char* why){if(!v)throw std::runtime_error(why);}
uint64_t rng=0x5265717565737441,checks=0,bytes=0;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
template<size_t N> void Dirty(std::array<uint8_t,N>& p){static_assert(N%8==0);for(size_t i=0;i<N;i+=8)Write(p.data(),i,Random());}
uint64_t Hash(const uint8_t* p,size_t n){uint64_t h=0xcbf29ce484222325;while(n--)h=(h^*p++)*0x100000001b3;return h;}
struct State {
    alignas(16)std::array<uint8_t,0x1800> request;
    alignas(16)std::array<uint8_t,0x800> input;
    alignas(16)std::array<uint8_t,0x1800> transient;
    alignas(16)std::array<uint8_t,0x1800> output;
    std::array<uint8_t,0x68> commit;
    std::array<uint8_t,0x40> worker,otherWorker;
    int32_t primary,secondary;uint32_t sequence;uint8_t bucket;
    uint64_t localization,frequencyBits;void* activeWorker;
    bool operator==(const State&)const=default;
}state;
struct Event {
    unsigned kind;std::array<uint64_t,4> args{};std::array<uint8_t,16> scope{};State observed;
    bool operator==(const Event&)const=default;
};
using CopyFn=void*(MSABI*)(void*,const void*,uint64_t);
using FrequencyFn=double(MSABI*)();
struct Services final:AssetLoadRequestServices {
    uint8_t* bucket;int32_t* primary;int32_t* secondary;uint32_t* sequence;uint64_t* localization;
    uint64_t* frequency;void** activeWorker;void* commitBuffer;
    CopyFn realCopy;FrequencyFn frequencyGetter;
    unsigned trial=0,allocations=0,copies=0;size_t cursor=0;
    std::vector<Event> events;
    uint64_t beginCalls=0,endCalls=0,allocated=0,submitted=0,notified=0,zeroCopies=0,frequencies=0,aliases=0,mutations=0;
    void Sync(){state.bucket=*bucket;state.primary=*primary;state.secondary=*secondary;state.sequence=*sequence;state.localization=*localization;state.frequencyBits=*frequency;state.activeWorker=*activeWorker;}
    void Start(unsigned n){trial=n;allocations=copies=0;cursor=0;events.clear();*bucket=state.bucket;*primary=state.primary;*secondary=state.secondary;*sequence=state.sequence;*localization=state.localization;*frequency=state.frequencyBits;*activeWorker=state.activeWorker;}
    void Record(unsigned kind,std::array<uint64_t,4> args={},const void* scope=nullptr){
        Sync();Event e{kind,args,{},state};if(scope)std::memcpy(e.scope.data(),scope,16);events.push_back(e);
    }
    void BeginScratch(msm2::scratch::Scope& s)override {
        ++beginCalls;Record(1);Write(s.b,0,state.transient.data());Write<uint32_t>(s.b,8,trial);Write<uint32_t>(s.b,12,trial^0xaadd5533);
        if(trial%7==0){*primary^=0x511;*secondary^=0x312;Write<uint8_t>(state.request.data(),0x34,uint8_t(trial));++mutations;}
    }
    void EndScratch(msm2::scratch::Scope& s)override {++endCalls;Record(2,{},s.b);state.commit[0x40]^=0x31;}
    void* AllocateTransient(uint64_t n,uint64_t alignment,uint64_t flags)override {
        ++allocated;++allocations;Record(3,{n,alignment,flags});Require(n>0&&cursor+n<state.transient.size(),"transient extent");
        void* result=state.transient.data()+cursor;cursor+=(n+15)&~size_t(15);
        if(trial%31==0&&allocations==1){result=state.input.data()+0x400;++aliases;}
        if(trial%37==0&&allocations==2){result=trial%31==0?state.input.data()+0x400:state.transient.data();++aliases;}
        if(trial%11==0&&allocations==2){auto count=Read<uint16_t>(state.request.data(),0x28);Write<uint16_t>(state.request.data(),0x28,uint16_t(count/2));++mutations;}
        if(trial%13==0&&allocations==1){Write(state.request.data(),0,state.input.data()+0x400);++mutations;}
        if(trial%17==0&&allocations==2){Write<uint16_t>(state.request.data(),0x2a,0);++mutations;}
        return result;
    }
    void* Reserve(void* b,uint32_t n,uint32_t flags,uint8_t wait)override {
        Record(4,{uintptr_t(b),n,flags,wait});Require(b==commitBuffer&&n<state.output.size(),"commit reservation");
        Write<uint32_t>(state.commit.data(),8,n);
        if(trial%19==0){Write<uint16_t>(state.request.data(),0x2c,uint16_t(trial%9));Write<uint32_t>(state.request.data(),0x30,1);*sequence=0xffffffff;++mutations;}
        if(trial%23==0){++aliases;return state.request.data();}return state.output.data();
    }
    void Copy(void* dst,const void* src,uint64_t n)override {
        ++copies;zeroCopies+=n==0;Record(5,{uintptr_t(dst),uintptr_t(src),n});realCopy(dst,src,n);
        if(copies==1&&trial%29==0){*sequence+=0x81100001;Write<uint32_t>(state.request.data(),0x30,trial%3);++mutations;}
    }
    void QueryPerformanceCounter(int64_t& output)override {
        const int64_t value=trial%7==0?INT64_MIN:trial%11==0?INT64_MAX:std::bit_cast<int64_t>(uint64_t(trial)*0x4141001307);
        Record(6,{uint64_t(value)});output=value;
        if(trial%5==0){Write<uint16_t>(state.request.data(),0x2c,uint16_t(1+trial%13));Write<uint8_t>(state.request.data(),0x34,uint8_t(trial^0xa5));++mutations;}
        if(trial%3==0)*frequency=0;
    }
    double PerformanceFrequency()override {return frequencyGetter();} //Same intact original provider, not part of the port.
    int QueryFrequency(int64_t& output){
        ++frequencies;const int64_t value=trial%11==0?-7:trial%13==0?0:trial%17==0?INT64_MAX:10000000+trial;
        Record(7,{uint64_t(value)});output=value;
        if(trial%7==0){Write<uint16_t>(state.request.data(),0x2c,uint16_t(trial%17));Write<uint8_t>(state.request.data(),0x34,uint8_t(trial));++mutations;}
        return trial%5==0?0:1; //Parent ignores the status, consumes the supplied signed output.
    }
    void Commit(void* b,uint32_t n)override {
        ++submitted;Record(8,{uintptr_t(b),n});state.commit[0x20]^=0x53;
        if(trial%3==0){*activeWorker=state.otherWorker.data();++mutations;}
        *sequence^=0x80000001;
    }
    void Notified(void* callback,void* worker) {++notified;Record(9,{uintptr_t(callback),uintptr_t(worker)});static_cast<uint8_t*>(worker)[8]^=0xb6;}
    void NotifyWorker(const void* vtable,void* worker)override {Notified(Read<void*>(vtable,0x98),worker);}
}services;
void MSABI Begin(void* p){services.BeginScratch(*static_cast<msm2::scratch::Scope*>(p));}
void MSABI End(void* p){services.EndScratch(*static_cast<msm2::scratch::Scope*>(p));}
void* MSABI Allocate(uint64_t n,uint64_t a,uint64_t f){return services.AllocateTransient(n,a,f);}
void* MSABI Reserve(void* b,uint32_t n,uint32_t f,uint8_t w){return services.Reserve(b,n,f,w);}
void* MSABI Copy(void* d,const void* s,uint64_t n){services.Copy(d,s,n);return d;}
int MSABI Counter(int64_t* p){services.QueryPerformanceCounter(*p);return services.trial%3?1:0;}
int MSABI Frequency(int64_t* p){return services.QueryFrequency(*p);}
void MSABI Commit(void* b,uint32_t n){services.Commit(b,n);}
void MSABI Notify(void* p){services.Notified(reinterpret_cast<void*>(&Notify),p);}
void MSABI OtherNotify(void* p){services.Notified(reinterpret_cast<void*>(&OtherNotify),p);}
const std::array<void*,20> table=[] {std::array<void*,20> a{};a[19]=reinterpret_cast<void*>(&Notify);return a;}();
const std::array<void*,20> otherTable=[] {std::array<void*,20> a{};a[19]=reinterpret_cast<void*>(&OtherNotify);return a;}();
}
int main(){
    try {
        auto exe=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/MSM2/Spider-Man2.exe");
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        constexpr std::array<std::pair<uint32_t,uint32_t>,5> roots{{{0x2a42210,0x4b9},{0x3074690,7},{0x3074cb0,7},{0x315b160,0x39},{0x506fbf9,6}}};
        constexpr std::array<uint64_t,5> hashes{0x4deee63bab728736,0x42e1a960defcf86a,0x6ddad31f7f223664,0x48d478cf5ebe79a5,0xa56bcf82b77b3d6f};
        for(size_t i=0;i<roots.size();++i)Require(Hash(exe.at(roots[i].first),roots[i].second)==hashes[i],"installed original request/provider source changed");
        std::vector<std::vector<uint8_t>> source;for(auto [r,n]:roots)source.emplace_back(exe.at(r),exe.at(r)+n);
        services.bucket=exe.at(0x9f0d860);services.primary=&exe.ref<int32_t>(0xa0160d8);services.secondary=&exe.ref<int32_t>(0xa0160d4);
        services.sequence=&exe.ref<uint32_t>(0xbb8ef5c);services.localization=&exe.ref<uint64_t>(0xbb8ef60);
        services.frequency=&exe.ref<uint64_t>(0xc1c40d0);services.activeWorker=&exe.ref<void*>(0xbb8ef50);services.commitBuffer=exe.at(0xbb8ee98);
        services.realCopy=reinterpret_cast<CopyFn>(crt.export_va("memcpy"));services.frequencyGetter=reinterpret_cast<FrequencyFn>(exe.at(0x315b160));
        exe.patch_jump(0x2af35f0,reinterpret_cast<void*>(&Begin));exe.patch_jump(0x2af3660,reinterpret_cast<void*>(&End));
        exe.patch_jump(0x2af4500,reinterpret_cast<void*>(&Allocate));exe.patch_jump(0x3134810,reinterpret_cast<void*>(&Reserve));exe.patch_jump(0x3134510,reinterpret_cast<void*>(&Commit));
        exe.set_import("vcruntime140.dll!memcpy",reinterpret_cast<void*>(&Copy));exe.ref<void*>(0x529a7a0)=reinterpret_cast<void*>(&Counter);exe.ref<void*>(0x529a8b0)=reinterpret_cast<void*>(&Frequency);
        using Original=uint8_t(MSABI*)(const void*);const auto original=reinterpret_cast<Original>(exe.at(0x2a42210));
        uint64_t calls=0,empty=0,oddLanguages=0;
        for(unsigned trial=0;trial<24000;++trial) {
            Dirty(state.request);Dirty(state.input);Dirty(state.transient);Dirty(state.output);Dirty(state.commit);Dirty(state.worker);Dirty(state.otherWorker);
            const uint16_t count=trial%33;
            const uint16_t consumerCount=trial%3==0?count:uint16_t(count/2);
            Write(state.request.data(),0,count?state.input.data():nullptr);Write(state.request.data(),8,count?state.input.data()+0x100:nullptr);
            Write(state.request.data(),0x10,consumerCount?state.input.data()+0x200:nullptr);Write(state.request.data(),0x18,consumerCount?state.input.data()+0x280:nullptr);
            Write(state.request.data(),0x20,trial%7?state.input.data()+0x600:nullptr);
            Write(state.request.data(),0x28,count);Write(state.request.data(),0x2a,consumerCount);Write<uint16_t>(state.request.data(),0x2c,trial%7?uint16_t(trial%9):0);
            Write<uint32_t>(state.request.data(),0x30,trial%4);Write<uint8_t>(state.request.data(),0x34,uint8_t(Random()));
            state.primary=std::bit_cast<int32_t>(uint32_t(Random()));state.secondary=std::bit_cast<int32_t>(uint32_t(Random()));state.bucket=0;
            state.sequence=trial%9==0?0xffffffff:uint32_t(Random());state.localization=Random();state.activeWorker=state.worker.data();
            state.frequencyBits=std::bit_cast<uint64_t>(trial%5==0?0.0:double(int64_t(1000000+trial)));
            if(trial%41==0)state.frequencyBits=0x7ff8000055112233;
            for(unsigned i=0;i<32;++i){Write(state.input.data(),i*8,i%3?Random():state.localization);Write<uint16_t>(state.input.data(),0x200+i*2,uint16_t(trial%3==0?i:2*i));}
            if(trial%43==0&&consumerCount){Write<uint16_t>(state.input.data(),0x200,0xffff);++services.aliases;} //Unsorted/nonmatching entries stay untouched.
            Write(state.worker.data(),0,table.data());Write(state.otherWorker.data(),0,otherTable.data());
            const State saved=state;services.Start(trial);const uint8_t expectedResult=original(state.request.data());services.Sync();
            const State expected=state;const auto expectedEvents=services.events;
            state=saved;services.Start(trial);
            const uint64_t archiveLocalized=Random();const ArchiveLanguageState language{*services.primary,*services.secondary,archiveLocalized};
            const AssetLoadRequestState inputs{*services.bucket,language,*services.localization,*services.sequence,services.commitBuffer,services.activeWorker};
            const uint8_t actualResult=RequestAssetLoads(state.request.data(),inputs,services);services.Sync();
            if(state!=expected||expectedEvents!=services.events||expectedResult!=actualResult) {
                std::fprintf(stderr,"request trial%u state%d events%d/%zu/%zu result%u/%u request%d input%d transient%d output%d flags%d time%d\n",trial,state!=expected,expectedEvents!=services.events,expectedEvents.size(),services.events.size(),expectedResult,actualResult,state.request!=expected.request,state.input!=expected.input,state.transient!=expected.transient,state.output!=expected.output,state.sequence!=expected.sequence,state.frequencyBits!=expected.frequencyBits);
                for(size_t i=0;i<expectedEvents.size()&&i<services.events.size();++i)if(expectedEvents[i]!=services.events[i]){std::fprintf(stderr,"firstevent%zu kind%u/%u args%llu,%llu,%llu,%llu vs%llu,%llu,%llu,%llu\n",i,expectedEvents[i].kind,services.events[i].kind,(unsigned long long)expectedEvents[i].args[0],(unsigned long long)expectedEvents[i].args[1],(unsigned long long)expectedEvents[i].args[2],(unsigned long long)expectedEvents[i].args[3],(unsigned long long)services.events[i].args[0],(unsigned long long)services.events[i].args[1],(unsigned long long)services.events[i].args[2],(unsigned long long)services.events[i].args[3]);break;}
                return 1;
            }
            ++calls;checks+=9;bytes+=sizeof state;empty+=count==0;oddLanguages+=uint32_t(saved.primary)&1;
        }
        for(size_t i=0;i<roots.size();++i)Require(std::memcmp(exe.at(roots[i].first),source[i].data(),source[i].size())==0,"original request/language/frequency/CRT body changed");
        //Nonzero buckets have uninitialized original stack storage, so cannot gain an invented fallback.
        Write<uint16_t>(state.request.data(),0x28,1);state.bucket=1;services.Start(24001);
        const ArchiveLanguageState language{*services.primary,*services.secondary,state.localization};
        bool stopped=false;try{RequestAssetLoads(state.request.data(),{*services.bucket,language,*services.localization,*services.sequence,services.commitBuffer,services.activeWorker},services);}catch(const std::runtime_error& e){stopped=std::string(e.what()).find("uninitialized native")!=std::string::npos;}
        Require(stopped,"nonzero worker bucket silently substituted");
        Require(empty&&oddLanguages&&services.submitted&&services.notified&&services.zeroCopies&&services.frequencies&&services.aliases&&services.mutations,"request coverage gap");
        std::printf("Asset request:%llu intact roots/%llu state-payload-order-result checks0/%llu bytes; empty%llu oddlanguage%llu submitted%llu notified%llu NULL/zero-copy%llu frequency%llu aliases%llu mutations%llu;5 original bodies intact, actual Wine memcpy/cached frequency, Scratch/QPC/commit/worker boundaries controlled, nonzero bucket explicit stop; no loadedActor claim\n",(unsigned long long)calls,(unsigned long long)checks,(unsigned long long)bytes,(unsigned long long)empty,(unsigned long long)oddLanguages,(unsigned long long)services.submitted,(unsigned long long)services.notified,(unsigned long long)services.zeroCopies,(unsigned long long)services.frequencies,(unsigned long long)services.aliases,(unsigned long long)services.mutations);
    }catch(const std::exception& e){std::fprintf(stderr,"request oracle:%s\n",e.what());return 1;}
}
