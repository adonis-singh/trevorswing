#include "msm2/platform.h"
#include <cctype>
#include <cstring>

namespace msm2::platform {
namespace {
// CRT _stricmp in the C locale.
int CompareIgnoringCase(const char* a,const char* b) {
    for(;;++a,++b) {
        const int x=std::tolower(uint8_t(*a)),y=std::tolower(uint8_t(*b));
        if(x!=y||!x)return x-y;
    }
}
bool InMask(uint32_t language) {return language<0x15&&((0x120040u>>language)&1);}
}  // namespace
bool TryGetBool(SettingsStore& store,const char* key,int32_t section,uint8_t& value) {
    int32_t stored=0;
    if(!store.TryGetInt(key,section,stored))return false;
    value=stored!=0;
    return true;
}
bool GetBoolOrDefault(SettingsStore& store,const char* key,int32_t section,uint8_t& value,const uint8_t& fallback) {
    if(TryGetBool(store,key,section,value))return true;
    value=fallback;
    return store.SetInt(key,section,fallback);
}
bool GetIntOrDefault(SettingsStore& store,const char* key,int32_t section,int32_t& value,const int32_t& fallback) {
    if(store.TryGetInt(key,section,value))return true;
    value=fallback;
    return store.SetInt(key,section,fallback);
}
uint32_t SteamLanguage(const char* language) {
    if(!language)return 1;
    static constexpr struct {const char* name;uint32_t index;} kNames[]={
        {"german",7},{"japanese",9},{"french",6},{"italian",8},{"koreana",10},{"spanish",15},{"portuguese",13},
        {"tchinese",0x16},{"russian",14},{"polish",12},{"dutch",4},{"finnish",5},{"norwegian",11},{"swedish",16},
        {"hungarian",0x19},{"czech",0x18},{"arabic",0x12},{"brazilian",0x11},{"greek",0x1a},{"latam",0x14}};
    if(!CompareIgnoringCase(language,"english"))return 1;
    for(const auto& n:kNames)if(!CompareIgnoringCase(language,n.name))return n.index;
    return CompareIgnoringCase(language,"danish")?1:3;
}
uint32_t TextLanguage(int32_t region,uint32_t language) {
    switch(region) {
    case 1:
        if(InMask(language))return language;
        if(language==0x17)return 6;
        return 1;
    case 3:case 4:case 5:case 6:case 10:
        switch(language) {
        case 3:case 4:case 5:case 6:case 7:case 8:case 0xb:case 0xc:case 0xd:case 0xe:case 0xf:case 0x10:
        case 0x12:case 0x18:case 0x19:case 0x1a:return language;
        case 0x17:return 6;
        default:return 2;
        }
    case 7:
        if(language!=1&&language!=2)return 9;
        return 1;
    case 8:
        switch(language) {
        case 10:case 0x15:case 0x16:case 0x1c:case 0x1d:case 0x1e:return language;
        default:return 1;
        }
    case 9:return 0x15;
    case 0xb:
        switch(language) {
        case 2:case 3:case 4:case 5:case 6:case 7:case 8:case 9:case 10:case 0xb:case 0xc:case 0xd:case 0xe:
        case 0xf:case 0x10:case 0x11:case 0x12:case 0x14:case 0x15:case 0x16:case 0x18:case 0x19:case 0x1a:
        case 0x1c:case 0x1d:case 0x1e:return language;
        case 0x17:return 6;
        default:return 1;
        }
    default:return language;
    }
}
uint32_t AudioLanguage(int32_t region,uint32_t language,LanguageServices& services) {
    auto checked=[&](uint32_t candidate)->uint32_t {return services.AudioAvailable(candidate)?candidate:1;};
    switch(region) {
    case 1:
        if(InMask(language))return checked(language);
        if(language==0x17)return checked(6);
        return 1;
    case 3:case 4:case 5:case 6:case 10:
        switch(language) {
        case 6:case 7:case 8:case 0xc:case 0xd:case 0xe:case 0xf:case 0x12:return checked(language);
        case 0x17:return checked(6);
        default:return 1;
        }
    case 7:
        if(language==1||language==2)return 1;
        return checked(9);
    case 8:case 9:return 1;
    case 0xb:
        switch(language) {
        case 1:return 1;
        case 6:case 7:case 8:case 9:case 0xc:case 0xd:case 0xe:case 0xf:case 0x11:case 0x12:case 0x14:
            return checked(language);
        case 0x17:return checked(6);
        default:return 1;
        }
    default:
        if(language==1)return 1;
        return checked(language);
    }
}
void SelectLanguages(LanguageState& state,SelectionServices& services) {
    if(state.systemLanguage==-1)state.systemLanguage=int32_t(SteamLanguage(services.SteamGameLanguage()));
    const uint32_t system=state.useOverride?uint32_t(state.overrideLanguage):uint32_t(state.systemLanguage);
    const int32_t text=int32_t(TextLanguage(state.region,system));
    int32_t audio=int32_t(AudioLanguage(state.region,system,services));
    if(services.PlatformPresent()&&services.PlatformAvailable()) {
        uint8_t english=audio==1,fallback=audio==1;
        GetBoolOrDefault(services.Settings(),"englishVO",0,english,fallback);
        if(english)audio=1;
    } else {
        int32_t stored=-1,fallback=audio;
        if(GetIntOrDefault(services.Settings(),"AudioLanguage",0,stored,fallback))
            audio=int32_t(AudioLanguage(state.region,uint32_t(stored),services));
    }
    int32_t stored=-1,fallback=text;
    if(GetIntOrDefault(services.Settings(),"TextLanguage",0,stored,fallback)) {
        state.text=int32_t(TextLanguage(state.region,uint32_t(stored)));
        state.audio=audio;
        return;
    }
    state.text=text;
    state.audio=audio;
}
namespace {
template<class T> T Get(const void* p,uint64_t o) {T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+o,sizeof v);return v;}
template<class T> void Put(void* p,uint64_t o,T v) {std::memcpy(static_cast<uint8_t*>(p)+o,&v,sizeof v);}
}  // namespace
void ConstructCryptors(Cryptors& cryptors,uint64_t imageBase) {
    for(uint64_t i=0;i<2;++i) {
        uint8_t* c=cryptors.b+i*0x328;
        Put<uint64_t>(c,0,imageBase+0x5d30158);
        Put<uint64_t>(c,8,0);Put<uint64_t>(c,0x18,0);Put<uint32_t>(c,0x320,0);
    }
}
uint32_t CryptorObjectLength(uint8_t* cryptor,CryptoServices& services) {
    uint32_t* length=reinterpret_cast<uint32_t*>(cryptor+0x320);
    if(services.ObjectLength(Get<void*>(cryptor,8),length)<0)*length=0;
    return *length;
}
bool InitializeCryptor(uint8_t* cryptor,CryptoServices& services) {
    Put<uint32_t>(cryptor,0x320,0);
    if(services.OpenAlgorithm(reinterpret_cast<void**>(cryptor+8),u"AES")<0)return false;
    if(services.OpenAlgorithm(reinterpret_cast<void**>(cryptor+0x10),u"RNG")<0)return false;
    CryptorObjectLength(cryptor,services);
    return services.SetChainingMode(Get<void*>(cryptor,8),u"ChainingModeGCM",0x20)>=0;
}
bool SetCryptorKey(uint8_t* cryptor,const void* secret,uint32_t bytes,CryptoServices& services) {
    const uint32_t length=Get<uint32_t>(cryptor,0x320);
    if(length>0x300)return false;
    return services.GenerateKey(Get<void*>(cryptor,8),reinterpret_cast<void**>(cryptor+0x18),cryptor+0x20,length,secret,bytes)>=0;
}
bool InitializeCryptors(Cryptors& cryptors,CryptoServices& services) {
    uint8_t* first=cryptors.b;uint8_t* second=cryptors.b+0x328;
    Put(cryptors.b,0x668,second);Put(cryptors.b,0x660,first);
    if(!InitializeCryptor(first,services))return false;
    if(!InitializeCryptor(Get<uint8_t*>(cryptors.b,0x668),services))return false;
    static constexpr uint32_t kKey[4]={0xd352ae76,0x73a4fe16,0x567aac88,0x78a5d8d6};
    for(uint64_t i=0;i<2;++i)if(!SetCryptorKey(Get<uint8_t*>(cryptors.b,0x660+i*8),kKey,0x10,services))return false;
    return true;
}
}  // namespace msm2::platform
