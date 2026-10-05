// Intact 372340/374140/3742b0/3507b20 and NxSettingsImpl vf4/vf5/vf10 against msm2::platform; the Steam
// interface, settings store gets/sets and the archive audio check 2a41c80 are controlled.
#include "msm2/platform.h"
#include "pe.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
namespace {
uint64_t checks=0,rng=0x506c6174666f726dull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
void Require(bool v,const char* r){++checks;if(!v)throw std::runtime_error(r);}
std::vector<std::string> events;
// The Steam API is the platform: how often the game asks it is not program state, only its answers are.
std::vector<std::string> State(const std::vector<std::string>& e){std::vector<std::string> o;for(auto& x:e)if(!x.starts_with("steam"))o.push_back(x);return o;}
uint32_t availableMask=0;
MSABI uint8_t NAvailable(uint32_t language){events.push_back("avail "+std::to_string(language));return (availableMask>>(language%32))&1;}
// Steam: SteamInternal_ContextInit(ctx) returns a context whose first word is ISteamApps*; its vf4 is the language.
const char* steamLanguage=nullptr;
struct FakeApps{void** vtable;} apps;
MSABI const char* NGetLanguage(void*){events.push_back("steam language");return steamLanguage;}
void* appsVtable[8];
void* context[2];
MSABI void** NContext(void*){events.push_back("steam context");context[0]=steamLanguage?&apps:nullptr;return context;}
MSABI int NStricmp(const char* a,const char* b){for(;;++a,++b){int x=std::tolower(uint8_t(*a)),y=std::tolower(uint8_t(*b));if(x!=y||!x)return x-y;}}
// Settings store object with the original vf4/vf5/vf10 and controlled vf11/vf14/vf17.
std::map<std::string,int32_t> store;bool setResult=true;
struct Store final : msm2::platform::SettingsStore {
    bool TryGetInt(const char* k,int32_t s,int32_t& v) override {
        events.push_back(std::string("get ")+k+" "+std::to_string(s));
        auto it=store.find(k);if(it==store.end())return false;v=it->second;return true;
    }
    bool SetInt(const char* k,int32_t s,int32_t v) override {
        events.push_back(std::string("set ")+k+" "+std::to_string(s)+" "+std::to_string(v));
        store[k]=v;return setResult;
    }
} portStore;
MSABI uint8_t NTryGetInt(void*,const char* k,int32_t s,int32_t* v){int32_t x=0;bool r=portStore.TryGetInt(k,s,x);if(r)*v=x;return r;}
MSABI uint8_t NSetInt(void*,const char* k,int32_t s,int32_t v){return portStore.SetInt(k,s,v);}
MSABI uint8_t NSetBool(void* t,const char* k,int32_t s,uint8_t v){return NSetInt(t,k,s,v);}
void* storeVtable[24];
struct {void** vtable;} storeObject;
// NxSteamImpl stand-in object: vf5 reads +0x114 as the original's does.
struct alignas(16) {void** vtable;uint8_t pad[0x200];} steamObject;
void* steamVtable[8];
struct {void** vtable;} app;void* appVtable[0x40];
}  // namespace
int main(){
    try{
        const std::string dir=std::string(std::getenv("HOME"))+"/Games/MSM2";
        auto exe=ts::PeImage::load(dir+"/Spider-Man2.exe");
        exe.set_import("api-ms-win-crt-string-l1-1-0.dll!_stricmp",reinterpret_cast<void*>(NStricmp));
        exe.set_import("steam_api64.dll!SteamInternal_ContextInit",reinterpret_cast<void*>(NContext));
        exe.patch_jump(0x2a41c80,reinterpret_cast<void*>(NAvailable));
        appsVtable[4]=reinterpret_cast<void*>(NGetLanguage);apps.vtable=appsVtable;
        const auto steam=reinterpret_cast<uint32_t(MSABI*)(void*)>(exe.at(0x372340));
        const auto text=reinterpret_cast<uint32_t(MSABI*)(void*,int32_t,uint32_t)>(exe.at(0x374140));
        const auto audio=reinterpret_cast<uint32_t(MSABI*)(void*,int32_t,uint32_t)>(exe.at(0x3742b0));
        struct Port final : msm2::platform::SelectionServices {
            bool AudioAvailable(uint32_t l) override {return NAvailable(l);}
            const char* SteamGameLanguage() override {NContext(nullptr);if(!steamLanguage)return nullptr;return NGetLanguage(nullptr);}
            bool present=true,available=true;
            bool PlatformPresent() override {return present;}
            bool PlatformAvailable() override {return available;}
            msm2::platform::SettingsStore& Settings() override {return portStore;}
        } port;
        // Exhaustive language mapping.
        uint64_t mapped=0;
        for(int32_t region=-3;region<=20;++region)for(uint32_t language=0;language<=40;++language)for(uint32_t mask:{0u,0xffffffffu,0x5a5a5a5au,0x24924924u}){
            availableMask=mask;
            events.clear();const uint32_t n1=text(nullptr,region,language);const auto e1=events;
            events.clear();const uint32_t p1=msm2::platform::TextLanguage(region,language);
            Require(n1==p1&&events==e1,"374140 text language");
            events.clear();const uint32_t n2=audio(nullptr,region,language);const auto e2=events;
            events.clear();const uint32_t p2=msm2::platform::AudioLanguage(region,language,port);
            if(n2!=p2||events!=e2)std::fprintf(stderr,"audio region %d language %u mask %x native %u port %u\n",region,language,mask,n2,p2);
            Require(n2==p2&&events==e2,"3742b0 audio language");
            mapped+=2;
        }
        // Steam language names, case variants and unknowns.
        const char* names[]={"english","German","JAPANESE","french","italian","koreana","spanish","portuguese","tchinese","russian",
            "polish","dutch","finnish","norwegian","swedish","hungarian","czech","arabic","brazilian","greek","latam","danish",
            "schinese","turkish","thai","","englis","englishx",nullptr};
        for(const char* n:names){
            steamLanguage=n;events.clear();const uint32_t a=steam(nullptr);const auto e=events;
            events.clear();NContext(nullptr);const uint32_t b=msm2::platform::SteamLanguage(n?(NGetLanguage(nullptr)):nullptr);
            Require(a==b&&State(e)==State(events),"372340 Steam language");
        }
        // Store wrappers and the whole selection over the original GameModeControl::vf32.
        storeVtable[4]=exe.at(0x31fb5a0);storeVtable[5]=exe.at(0x31fb560);storeVtable[10]=exe.at(0x31fafe0);
        storeVtable[11]=reinterpret_cast<void*>(NTryGetInt);storeVtable[14]=reinterpret_cast<void*>(NSetBool);
        storeVtable[17]=reinterpret_cast<void*>(NSetInt);storeObject.vtable=storeVtable;
        steamVtable[5]=exe.at(0x3200a60);steamObject.vtable=steamVtable;
        appVtable[0xc8/8]=exe.at(0x374140);appVtable[0xd0/8]=exe.at(0x3742b0);app.vtable=appVtable;
        exe.ref<void*>(0xc1c4940)=&storeObject;
        int32_t& system=exe.ref<int32_t>(0xa0160e0);uint8_t& useOverride=exe.ref<uint8_t>(0xc1de857);
        int32_t& overrideLanguage=exe.ref<int32_t>(0xa028284);int32_t& region=exe.ref<int32_t>(0xa0160dc);
        int32_t& audioOut=exe.ref<int32_t>(0xc1431b8);int32_t& textOut=exe.ref<int32_t>(0xc1431bc);
        const auto select=reinterpret_cast<void(MSABI*)(void*)>(exe.at(0x3507b20));
        static const char* steamPick[]={"english","french","german","japanese","polish","danish",nullptr};
        uint64_t selections=0;
        for(unsigned trial=0;trial<100000;++trial){
            steamLanguage=steamPick[Random()%7];
            const bool present=Random()%5,available=Random()%3;
            exe.ref<void*>(0xc1c4998)=present?&steamObject:nullptr;
            steamObject.pad[0x114-8]=uint8_t(available?1+Random()%3:0);
            port.present=present;port.available=steamObject.pad[0x114-8];
            const int32_t sys0=Random()%3?-1:int32_t(Random()%30);
            const uint8_t ov=uint8_t(Random()%4==0);const int32_t ovl=int32_t(Random()%30);const int32_t reg=int32_t(Random()%14)-1;
            const int32_t a0=int32_t(Random()),t0=int32_t(Random());
            std::map<std::string,int32_t> initial;
            if(Random()%2)initial["englishVO"]=int32_t(Random()%3);
            if(Random()%2)initial["AudioLanguage"]=int32_t(Random()%30);
            if(Random()%2)initial["TextLanguage"]=int32_t(Random()%30);
            setResult=Random()%5;availableMask=uint32_t(Random());
            system=sys0;useOverride=ov;overrideLanguage=ovl;region=reg;audioOut=a0;textOut=t0;store=initial;
            events.clear();select(&app);
            const auto ne=events;const auto ns=store;const int32_t na=audioOut,nt=textOut,nsys=system;
            int32_t ps=sys0,pa=a0,pt=t0;store=initial;events.clear();
            msm2::platform::LanguageState state{ps,ov,ovl,reg,pa,pt};
            msm2::platform::SelectLanguages(state,port);
            Require(State(events)==State(ne),"3507b20 store and archive calls");
            Require(store==ns&&pa==na&&pt==nt&&ps==nsys,"3507b20 languages, store and cached system language");
            ++selections;
        }
        // BCryptor objects (static initializer + 29e6c40) over controlled bcrypt.
        {
            static std::vector<std::string>* log=&events;
            static int32_t failAt=-1,calls=0;
            struct Bcrypt {
                static int32_t Status(){return calls++==failAt?int32_t(0xc0000001):0;}
                static std::string W(const char16_t* s){std::string o;for(;s&&*s;++s)o+=char(*s);return o;}
                MSABI static int32_t Open(void** h,const char16_t* alg,const void* impl,uint32_t flags){
                    log->push_back("open "+W(alg)+" "+std::to_string(uintptr_t(impl))+" "+std::to_string(flags));
                    *h=reinterpret_cast<void*>(uintptr_t(0x100+calls));return Status();}
                MSABI static int32_t Get(void* h,const char16_t* p,uint32_t* out,uint32_t n,uint32_t* got,uint32_t f){
                    log->push_back("get "+std::to_string(uintptr_t(h))+" "+W(p)+" "+std::to_string(n)+" "+std::to_string(f));
                    *out=654;*got=4;return Status();}
                MSABI static int32_t Set(void* h,const char16_t* p,const char16_t* v,uint32_t n,uint32_t f){
                    log->push_back("set "+std::to_string(uintptr_t(h))+" "+W(p)+" "+W(v)+" "+std::to_string(n)+" "+std::to_string(f));
                    return Status();}
                MSABI static int32_t Key(void* h,void** k,uint8_t* object,uint32_t n,const uint8_t* secret,uint32_t m,uint32_t f){
                    std::string key;for(uint32_t i=0;i<m;++i){char b[3];std::snprintf(b,3,"%02x",secret[i]);key+=b;}
                    log->push_back("key "+std::to_string(uintptr_t(h))+" "+std::to_string(n)+" "+key+" "+std::to_string(f));
                    *k=reinterpret_cast<void*>(uintptr_t(0x200+calls));return Status();}
            };
            exe.set_import("bcrypt.dll!BCryptOpenAlgorithmProvider",reinterpret_cast<void*>(Bcrypt::Open));
            exe.set_import("bcrypt.dll!BCryptGetProperty",reinterpret_cast<void*>(Bcrypt::Get));
            exe.set_import("bcrypt.dll!BCryptSetProperty",reinterpret_cast<void*>(Bcrypt::Set));
            exe.set_import("bcrypt.dll!BCryptGenerateSymmetricKey",reinterpret_cast<void*>(Bcrypt::Key));
            struct PortCrypto final : msm2::platform::CryptoServices {
                int32_t OpenAlgorithm(void** h,const char16_t* a) override {return Bcrypt::Open(h,a,nullptr,0);}
                int32_t ObjectLength(void* h,uint32_t* l) override {uint32_t got;return Bcrypt::Get(h,u"ObjectLength",l,4,&got,0);}
                int32_t SetChainingMode(void* h,const char16_t* m,uint32_t n) override {return Bcrypt::Set(h,u"ChainingMode",m,n,0);}
                int32_t GenerateKey(void* h,void** k,void* o,uint32_t n,const void* s,uint32_t m) override {
                    return Bcrypt::Key(h,k,static_cast<uint8_t*>(o),n,static_cast<const uint8_t*>(s),m,0);}
            } crypto;
            const auto ctor=reinterpret_cast<void*(MSABI*)(void*)>(exe.at(0x29e5dd0));
            const auto init=reinterpret_cast<uint8_t(MSABI*)()>(exe.at(0x29e6c40));
            uint8_t* region=exe.at(msm2::platform::kCryptorsRva);
            for(unsigned trial=0;trial<2000;++trial){
                for(size_t i=0;i<sizeof(msm2::platform::Cryptors);++i)region[i]=uint8_t(Random());
                std::vector<uint8_t> before(region,region+sizeof(msm2::platform::Cryptors));
                failAt=trial%3?int32_t(Random()%12):-1;
                events.clear();calls=0;
                ctor(region);ctor(region+0x328);
                const uint8_t r1=init();
                const auto ne=events;std::vector<uint8_t> after(region,region+sizeof(msm2::platform::Cryptors));
                msm2::platform::Cryptors port;std::memcpy(port.b,before.data(),sizeof port.b);
                events.clear();calls=0;
                msm2::platform::ConstructCryptors(port,0x140000000);
                const bool r2=msm2::platform::InitializeCryptors(port,crypto);
                // bae9690/bae9698 hold each side's own element addresses.
                for(uint64_t o:{0x660,0x668}){
                    uint64_t v;std::memcpy(&v,port.b+o,8);
                    if(v>=uintptr_t(port.b)&&v<uintptr_t(port.b)+sizeof port.b){v=v-uintptr_t(port.b)+uintptr_t(region);std::memcpy(port.b+o,&v,8);}
                }
                Require(bool(r1)==r2&&events==ne,"29e6c40 result and BCrypt calls");
                Require(!std::memcmp(port.b,after.data(),sizeof port.b),"bae9030 cryptors");
            }
        }
        std::printf("Platform: %llu exhaustive mappings, %zu Steam names, %llu selections, %llu checks0\n",
            (unsigned long long)mapped,sizeof names/sizeof*names,(unsigned long long)selections,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"platform: %s\n",e.what());return 1;}
}
