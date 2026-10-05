// Intact 295dae0 (with 2965950/295d0b0/2a42130 and the registration/KeepLoaded steps), the Localization static
// constructor 264c80, its vf0 2adbf50 and 2960f80 against msm2::actor. Manager vf0s, sections, allocations,
// archive-language setters, the scratch probe and 2961000 are controlled.
#include "msm2/asset_startup.h"
#include "msm2/asset_queue_identity.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x4173736574537472ull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool v,const char* r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
std::vector<std::string> events;
void Log(std::string s){events.push_back(std::move(s));}
struct Span{const uint8_t* a;const uint8_t* b;uint64_t bytes;const char* name;};
std::vector<Span> spans;  // native/port twins of each region, so pointers print alike
std::string Where(const void* p){
    const auto x=uintptr_t(p);
    for(auto& s:spans)for(const uint8_t* base:{s.a,s.b})
        if(base&&x>=uintptr_t(base)&&x<uintptr_t(base)+s.bytes)return std::string(s.name)+"+"+std::to_string(x-uintptr_t(base));
    return p?"other":"null";
}
alignas(64) std::array<uint8_t,1<<26> arena;uint64_t front=0;std::string failName;  // the Ready Queue alone is 22 MBuint64_t front=0;std::string failName;
void* Allocate(uint64_t bytes,uint64_t alignment,const char* name){
    Log("alloc "+std::to_string(bytes)+" "+std::to_string(alignment)+" "+name);
    if(failName==name){failName.clear();return nullptr;}
    const uint64_t a=alignment<16?16:alignment;front=(front+a-1)/a*a;
    if(front+bytes>arena.size())throw std::runtime_error("arena");
    void* out=arena.data()+front;front+=bytes;if(bytes<0x100000)std::memset(out,0x5a,bytes);return out;
}
MSABI void* NHeap(void* heap,uint64_t bytes,uint64_t alignment,const char* name){Log("heap "+Where(heap));return Allocate(bytes,alignment,name);}
MSABI void* NPermanent(uint64_t bytes,uint64_t alignment,const char* name){return Allocate(bytes,alignment,name);}
MSABI uint8_t NSection(void* s,uint32_t spin){Log("cs "+Where(s)+" "+std::to_string(spin));return 1;}
MSABI int32_t NSectionImport(void* s,uint32_t spin,uint32_t){return NSection(s,spin);}
MSABI uint8_t NCondition(void* c){Log("cv "+Where(c));return 1;}
MSABI int NRingName(char* o,const char*,const char*){o[0]=0;return 0;}
MSABI void NLanguageAudio(int32_t v){Log("audio "+std::to_string(v));}
MSABI void NLanguageText(int32_t v){Log("text "+std::to_string(v));}
MSABI uint32_t NThreadId(){return 0x4242;}
uint8_t* scratchNative=nullptr;
void* trialAcquire=nullptr;
MSABI void* NThreadAllocator(){return scratchNative;}
MSABI uint32_t NScratchFront(){Log("front");return 0x77;}
void* probeResult=nullptr;
MSABI void* NProbe(void* scratch){Log("probe "+Where(scratch));return probeResult;}
MSABI void NDiagnostic(const char* f,int32_t v){Log(std::string("log ")+f+std::to_string(v));}
// Controlled manager vf0: each static manager's vtable is a fake whose vf0 records and answers.
std::vector<bool> vf0Results;size_t vf0Step=0;
MSABI uint8_t NVf0(void* manager,int32_t capacity){
    Log("vf0 "+Where(manager)+" "+std::to_string(capacity));
    return vf0Step<vf0Results.size()?vf0Results[vf0Step++]:1;
}
void* fakeVtable[32];
struct Port final : msm2::actor::AssetStartupServices {
    bool Initialize(void* callback,void* manager,int32_t capacity) override {
        if(callback!=reinterpret_cast<void*>(NVf0))throw std::runtime_error("vf0 identity");
        return NVf0(manager,capacity);
    }
    bool InitializeSection(void* s,uint32_t spin) override {return NSection(s,spin);}
    void InitializeCondition(void* c) override {NCondition(c);}
    void Lock(void*) override {throw std::runtime_error("unused");}
    void Unlock(void*) override {throw std::runtime_error("unused");}
    void Wake(void*) override {throw std::runtime_error("unused");}
    void WakeAll(void*) override {throw std::runtime_error("unused");}
    void Sleep(void*,void*) override {throw std::runtime_error("unused");}
    int64_t Counter() override {throw std::runtime_error("unused");}
    void ApplyLanguages(const uint8_t* m) override {NLanguageAudio(Read<int32_t>(m,0x128));NLanguageText(Read<int32_t>(m,0x12c));}
    void RegistrationFailed(int32_t kind) override {NDiagnostic("Asset manager %d failed to init\n",kind);}
    void* AllocatePermanent(uint64_t b,uint64_t a,const char* n) override {return NHeap(exe->at(0x9f162e0),b,a,n);}
    uint64_t CurrentThreadId() override {return NThreadId();}
    void SetLoadCallback(uint64_t c,void* x) override {
        // 2a42130 writes bd0efe8/bd0eff0; record them as the original's store would leave them.
        Write<uint64_t>(exe->at(0xbd0efe8),0,c);Write<void*>(exe->at(0xbd0eff0),0,x);
    }
    uint64_t PageSize() override {return Read<uint64_t>(exe->at(0x837c948));}
    void* WorkerScratchProbe(msm2::scratch::Header& h) override {NScratchFront();return NProbe(&h);}
};
}  // namespace
int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto image=ts::PeImage::load(dir+"/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(std::string(std::getenv("HOME"))+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.set_import("kernel32.dll!InitializeCriticalSectionAndSpinCount",reinterpret_cast<void*>(NSectionImport));
        image.set_import("kernel32.dll!GetCurrentThreadId",reinterpret_cast<void*>(NThreadId));
        image.patch_jump(0x3083310,reinterpret_cast<void*>(NSection));
        image.patch_jump(0x30832f0,reinterpret_cast<void*>(NCondition));
        image.patch_jump(0x3aa410,reinterpret_cast<void*>(NRingName));
        image.patch_jump(0x3131670,reinterpret_cast<void*>(NHeap));
        image.patch_jump(0x30750c0,reinterpret_cast<void*>(NLanguageAudio));
        image.patch_jump(0x3075110,reinterpret_cast<void*>(NLanguageText));
        image.patch_jump(0x2af4760,reinterpret_cast<void*>(NThreadAllocator));
        image.patch_jump(0x2af4680,reinterpret_cast<void*>(NScratchFront));
        image.patch_jump(0x2a41f30,reinterpret_cast<void*>(NProbe));
        image.patch_jump(0x307e3b0,reinterpret_cast<void*>(NDiagnostic));
        for(auto& v:fakeVtable)v=reinterpret_cast<void*>(NVf0);
        const auto start=reinterpret_cast<uint8_t(MSABI*)(uint32_t)>(image.at(0x295dae0));
        uint8_t* entries=image.at(0x9efd0a0);uint8_t* registered=image.at(0xbaa0dd0);uint8_t* loader=image.at(msm2::actor::kAssetLoaderRva);
        uint8_t* completions=image.at(msm2::actor::kAssetCompletionsRva);uint8_t* settings=image.at(0xc143090);
        uint8_t& render=image.ref<uint8_t>(0xc144400);uint32_t& started=image.ref<uint32_t>(0xbaa0ea0);uint64_t& config=image.ref<uint64_t>(0xbaa0ea8);
        uint8_t* stream=image.at(0xbd0efe8);
        // Every descriptor's manager gets the fake vtable; capacities point at live settings words.
        std::vector<uint8_t> installedEntries(entries,entries+25*32);
        Port port;
        alignas(16) std::array<uint8_t,0x40> scratchA,scratchB;
        auto portLoader=std::make_unique<msm2::actor::AssetLoaderData>();
        auto portCompletions=std::make_unique<msm2::actor::AssetCompletions>();
        std::array<uint8_t,25*32> portEntries;std::array<uint8_t,25*8> portRegistered;
        std::array<uint8_t,0x170> settingsBefore;
        uint64_t successes=0,failures=0,firsts=0;
        static constexpr uint32_t masks[]={0x8000,0x8000,0x8000|0x4,0x1,0x40|0x8000,0x2|0x8000,0x100004,0x8000|0x80000};
        for(unsigned trial=0;trial<3000;++trial){
            const uint32_t mask=masks[trial%8];
            std::memcpy(entries,installedEntries.data(),25*32);
            for(int i=0;i<25;++i){
                uint8_t* m=reinterpret_cast<uint8_t*>(Read<uint64_t>(entries,i*32+8));
                Write(m,0,fakeVtable);entries[i*32+0x18]=0;
                Write(entries,i*32+0x10,settings+8*(Random()%40));  // a live settings word as capacity
                Write<uint8_t>(Read<uint8_t*>(entries,i*32+0x10),4,uint8_t(Random()%2));  // KeepLoaded byte
            }
            for(int i=0;i<25*8;++i)registered[i]=0;
            for(int i=0;i<0x148;++i)loader[i]=uint8_t(Random());
            loader[0x13c]=trial%5==0?1:0;
            std::memset(completions,0x33,0x3c030);
            for(auto& b:settingsBefore)b=uint8_t(Random());
            settingsBefore[0x145]=0;  // the Config bootstrap 29d92f0 is not part of this oracle
            std::memcpy(settings,settingsBefore.data(),0x170);
            Write<uint32_t>(settings,0x114,uint32_t(0x1000+Random()%0x10000));
            render=0;started=uint32_t(Random());config=Random();
            for(auto& b:scratchA)b=uint8_t(Random());scratchB=scratchA;
            Write<uint32_t>(scratchA.data(),0x18,uint32_t(Random()%4));scratchB=scratchA;
            vf0Results.clear();for(int i=0;i<4;++i)vf0Results.push_back(Random()%9!=0);
            probeResult=nullptr;failName="";
            std::memset(stream,0x11,0x10);
            // Snapshot inputs.
            const std::vector<uint8_t> e0(entries,entries+25*32),r0(registered,registered+200),l0(loader,loader+0x148),s0(settings,settings+0x170),st0(stream,stream+0x10);
            const uint32_t started0=started;const uint64_t config0=config;
            std::vector<std::vector<uint8_t>> m0;
            for(int i=0;i<25;++i){auto* m=reinterpret_cast<uint8_t*>(Read<uint64_t>(e0.data(),i*32+8));m0.emplace_back(m,m+0x100);}
            front=0;events.clear();vf0Step=0;scratchNative=scratchA.data();
            spans={{loader,portLoader->b,0x148,"loader"},{completions,portCompletions->b,0x3c030,"completions"},
                   {registered,portRegistered.data(),200,"registered"},{scratchA.data(),scratchB.data(),0x40,"scratch"},
                   {image.at(0x9f162e0),nullptr,0x48,"permanent"}};
            for(int i=0;i<25;++i)spans.push_back({reinterpret_cast<uint8_t*>(Read<uint64_t>(e0.data(),i*32+8)),nullptr,0x200,"manager"});
            const uint8_t r1=start(mask);
            const auto nativeEvents=events;
            const std::vector<uint8_t> e1(entries,entries+25*32),reg1(registered,registered+200),l1(loader,loader+0x148),s1(settings,settings+0x170),st1(stream,stream+0x10);
            const std::vector<uint8_t> c1(completions,completions+0x3c030);const std::vector<uint8_t> arena1(arena.begin(),arena.begin()+std::min<uint64_t>(front,0x100000));const uint64_t front1=front;
            const uint32_t started1=started;const uint64_t config1=config;const auto scratch1=scratchA;
            std::vector<std::vector<uint8_t>> m1;
            for(int i=0;i<25;++i){auto* m=reinterpret_cast<uint8_t*>(Read<uint64_t>(e0.data(),i*32+8));m1.emplace_back(m,m+0x100);std::memcpy(m,m0[i].data(),0x100);}
            // Port from the same inputs.
            std::memcpy(entries,e0.data(),25*32);std::memcpy(portEntries.data(),e0.data(),25*32);
            std::memcpy(portRegistered.data(),r0.data(),200);std::memcpy(portLoader->b,l0.data(),0x148);
            std::memset(portCompletions->b,0x33,0x3c030);std::memcpy(settings,s0.data(),0x170);std::memcpy(stream,st0.data(),0x10);
            started=started0;config=config0;
            front=0;events.clear();vf0Step=0;
            msm2::actor::AssetStartupState state{portEntries.data(),portRegistered.data(),image.at(0x5d28df0),*portLoader,*portCompletions,
                started,config,settings,render,*reinterpret_cast<msm2::scratch::Header*>(scratchB.data())};
            bool r2;
            try{r2=msm2::actor::StartAssetManagers(mask,state,port,0x140000000);}
            catch(const std::logic_error& e){throw std::runtime_error(std::string("port stopped: ")+e.what());}
            Require(bool(r1)==r2,"295dae0 result");
            if(events!=nativeEvents){for(size_t i=0;i<std::max(events.size(),nativeEvents.size());++i)std::fprintf(stderr,"%s | %s\n",i<nativeEvents.size()?nativeEvents[i].c_str():"-",i<events.size()?events[i].c_str():"-");}
            Require(events==nativeEvents,"295dae0 calls, order and arguments");
            Require(!std::memcmp(portEntries.data(),e1.data(),25*32),"9efd0a0 descriptors");
            Require(!std::memcmp(portRegistered.data(),reg1.data(),200),"baa0dd0 registered");
            Require(!std::memcmp(portLoader->b,l1.data(),0x148),"baa0c78 loader");
            Require(!std::memcmp(portCompletions->b,c1.data(),0x3c030),"baa0f00 completions");
            Require(!std::memcmp(settings,s1.data(),0x170)&&started==started1&&config==config1,"settings and baa0ea0/ea8");
            Require(!std::memcmp(stream,st1.data(),0x10),"bd0efe8 load callback");
            Require(scratchB==scratch1,"thread scratch extent");
            for(int i=0;i<25;++i){auto* m=reinterpret_cast<uint8_t*>(Read<uint64_t>(e0.data(),i*32+8));Require(!std::memcmp(m,m1[i].data(),0x100),"manager kind/description/KeepLoaded bytes");}
            Require(front==front1&&std::vector<uint8_t>(arena.begin(),arena.begin()+std::min<uint64_t>(front,0x100000))==arena1,"permanent allocations");
            if(r1)++successes;else ++failures;
            firsts+=r1&&!l0[0x13c];
        }
        Require(successes>1500&&failures>100&&firsts>800,"coverage");
        // Localization: static constructor 264c80, vf0 2adbf50 and 2960f80.
        {
            struct Hooks {
                MSABI static int32_t AtExit(void* f){Log("atexit "+std::to_string(uintptr_t(f)-uintptr_t(exe->at(0))));return 0;}
                MSABI static const char* Path(){Log("path");return "localization\\text_us.localization";}
                MSABI static void* AcquirePath(void* m,const char* path,void* consumer,void* parent,const char* origin,int32_t policy){
                    Log(std::string("acquire ")+Where(m)+" "+path+" "+Where(consumer)+" "+Where(parent)+" "+origin+" "+std::to_string(policy));
                    return trialAcquire;}
                MSABI static void DeleteName(void* a){Log("delete "+Where(a));}
            };
            spans={{image.at(0x9f15810),nullptr,msm2::actor::kLocalizationBytes,"localization"}};
            // 2960f80 over a controlled 2961000.
            struct Acq {MSABI static void* Acquire(void* m,uint64_t id,void* c,const char* d,void* p,void* o,int32_t pol){
                Log("2961000 "+Where(m)+" "+std::to_string(id)+" "+Where(c)+" "+(d?d:"null")+" "+Where(p)+" "+std::to_string(uintptr_t(o))+" "+std::to_string(pol));
                return reinterpret_cast<void*>(uintptr_t(id&0xffff));}};
            image.patch_jump(0x2961000,reinterpret_cast<void*>(Acq::Acquire));
            // The port's 2960f80 reaches the real AcquireAssetRecord port; compare only its identity mapping here.
            const auto byPath=reinterpret_cast<void*(MSABI*)(void*,const char*,void*,void*,void*,int32_t)>(image.at(0x2960f80));
            for(const char* path:{"localization\\text_us.localization","LOCALIZATION/Text_US.localization","",(const char*)nullptr,"a"}){
                events.clear();void* r=byPath(image.at(0x9f15810),path,nullptr,nullptr,reinterpret_cast<void*>(0x55),3);
                uint64_t id=0;if(path&&*path)msm2::assets::PathIdentity(&id,path);
                const std::string expect=path&&*path?"2961000 localization+0 "+std::to_string(id)+" null "+path+" null 85 3":"";
                Require(path&&*path?(events.size()==1&&events[0]==expect&&r==reinterpret_cast<void*>(uintptr_t(id&0xffff))):(events.empty()&&!r),"2960f80 identity and arguments");
            }
            image.patch_jump(0x50678b8,reinterpret_cast<void*>(Hooks::AtExit));
            image.patch_jump(0x2adc210,reinterpret_cast<void*>(Hooks::Path));
            image.patch_jump(0x2960f80,reinterpret_cast<void*>(Hooks::AcquirePath));
            image.patch_jump(0x2af3ee0,reinterpret_cast<void*>(Hooks::DeleteName));
            image.patch_jump(0x2af4460,reinterpret_cast<void*>(NPermanent));
            struct LocalPort final : msm2::actor::LocalizationServices,msm2::actor::AssetStorageServices,msm2::actor::AssetNameServices,
                                     msm2::actor::ActorAssetManagerStaticServices {
                void* AllocatePermanent(uint64_t b,uint64_t a,const char* n) override {return NPermanent(b,a,n);}
                const char* LocalizationPath() override {return Hooks::Path();}
                void* Acquire(void* m,const char* p,void* c,void* pa,const char* o,int32_t pol) override {return Hooks::AcquirePath(m,p,c,pa,o,pol);}
                [[noreturn]] void DivisionFault() override {throw std::runtime_error("division");}
                void* AllocateAssetStorage(uint64_t b,uint32_t a,const char* n) override {return NPermanent(b,a,n);}
                void DeleteName(void* a) override {Hooks::DeleteName(a);}
                int32_t RegisterDestructor(void* f,void*) override {return Hooks::AtExit(f);}
            } local;
            uint8_t* manager=image.at(0x9f15810);
            const auto ctor=reinterpret_cast<int32_t(MSABI*)()>(image.at(0x264c80));
            const auto vf0=reinterpret_cast<uint8_t(MSABI*)(void*,int32_t)>(image.at(0x2adbf50));
            alignas(16) std::array<uint8_t,msm2::actor::kLocalizationBytes> port;
            uint64_t loaded=0;
            for(unsigned trial=0;trial<4000;++trial){
                for(uint64_t i=0;i<msm2::actor::kLocalizationBytes;++i)manager[i]=uint8_t(Random());
                Write<uint64_t>(manager,0x130+0x10,0);  // the default record's name is borrowed or absent
                std::vector<uint8_t> before(manager,manager+msm2::actor::kLocalizationBytes);
                const int32_t capacity=int32_t(Random()%9);
                trialAcquire=Random()%3?reinterpret_cast<void*>(uintptr_t(0x9000+trial)):nullptr;
                failName=trial%11==0?"LocalizationAssetManager":"";
                spans={{manager,port.data(),msm2::actor::kLocalizationBytes,"localization"}};
                front=0;events.clear();
                ctor();Write<uint64_t>(manager,0x110,0);  // 264c80 stores its caller's stack slot: not program state
                const uint8_t r1=vf0(manager,capacity);
                const auto ne=events;const std::vector<uint8_t> after(manager,manager+msm2::actor::kLocalizationBytes);
                const std::vector<uint8_t> arenaAfter(arena.begin(),arena.begin()+front);
                std::memcpy(port.data(),before.data(),port.size());front=0;events.clear();
                failName=trial%11==0?"LocalizationAssetManager":"";
                uint64_t slot=0;
                const msm2::actor::ActorAssetManagerStatic source{image.at(0x5d42ef0),image.at(0x28a74a0),image.at(0x52901b0),&slot};
                msm2::actor::ConstructLocalizationManager(port.data(),source,local);Write<uint64_t>(port.data(),0x110,0);
                const bool r2=msm2::actor::InitializeLocalizationManager(port.data(),capacity,local,local,local);
                // Self-references: +0x118 may name the default record +0x130; names are literal text.
                for(uint64_t o:{0x118ull,0x130ull+0x10}){
                    uint64_t v=Read<uint64_t>(port.data(),o);
                    if(v>=uintptr_t(port.data())&&v<uintptr_t(port.data())+port.size())Write<uint64_t>(port.data(),o,v-uintptr_t(port.data())+uintptr_t(manager));
                }
                if(Read<uint64_t>(after.data(),0x140)&&Read<uint64_t>(port.data(),0x140)){
                    Require(!std::strcmp(Read<const char*>(after.data(),0x140),Read<const char*>(port.data(),0x140)),"default record name text");
                    Write(port.data(),0x140,Read<uint64_t>(after.data(),0x140));
                }
                std::vector<uint8_t> arenaPort(arena.begin(),arena.begin()+front);
                Require(bool(r1)==r2&&events==ne,"2adbf50 result and calls");
                Require(arenaPort.size()==arenaAfter.size(),"records extent");
                // Record names are the same literal: compare record bytes with name words normalized.
                const uint64_t records=Read<uint64_t>(after.data(),0x120);
                if(records>=uintptr_t(arena.data())&&records<uintptr_t(arena.data())+arena.size()){
                    const uint64_t off=records-uintptr_t(arena.data());
                    for(int32_t i=0;i<capacity&&off+uint64_t(i+1)*0x78<=arenaPort.size();++i){
                        const uint64_t n=Read<uint64_t>(arenaAfter.data(),off+i*0x78+0x10),p2=Read<uint64_t>(arenaPort.data(),off+i*0x78+0x10);
                        if(n&&p2){Require(!std::strcmp(reinterpret_cast<const char*>(n),reinterpret_cast<const char*>(p2)),"record name text");
                                  Write(arenaPort.data(),off+i*0x78+0x10,n);}
                    }
                }
                Require(arenaPort==arenaAfter,"records and UID storage");
                Require(!std::memcmp(port.data(),after.data(),port.size()),"9f15810 Localization manager");
                loaded+=r1&&trialAcquire;
            }
            std::printf("Localization: 4000 constructor+vf0 roots (%llu acquired), 2960f80 paths\n",(unsigned long long)loaded);
        }
        std::printf("AssetManager startup: 3000 roots %llu successes %llu failures %llu first loader starts, %llu checks, 0 differences\n",
            (unsigned long long)successes,(unsigned long long)failures,(unsigned long long)firsts,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"asset startup: %s\n",e.what());return 1;}
}
