#include "msm2_platform.h"
#include "msm2_file_system.h"
#include "msm2_settings.h"
#include "msm2_settings_host.h"
#include "msm2/installed_image.h"
#include <climits>
#include <time.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <list>
#include <vector>

namespace tse {
namespace {
[[noreturn]] void Required(const std::string& what) {throw std::logic_error("MSM2 platform settings require "+what);}
std::string Trim(const std::string& s) {
    const auto b=s.find_first_not_of(" \t\r"),e=s.find_last_not_of(" \t\r");
    return b==std::string::npos?std::string():s.substr(b,e-b+1);
}
}  // namespace
struct Msm2Platform::Impl {
    std::string path;
    std::vector<std::string> lines;  // the file as read, comments kept for write-back
    std::map<std::string,std::pair<size_t,std::string>> values;  // "Section.Key" -> line, value
    std::string steamLanguage;
    bool steamInitialized=false;
    std::string& value(const std::string& section,const std::string& key) {
        auto it=values.find(section+"."+key);
        if(it==values.end())Required("["+section+"] "+key+" in "+path);
        return it->second.second;
    }
    void save() {
        std::ofstream out(path,std::ios::trunc);
        if(!out)Required("a writable "+path);
        for(const auto& line:lines)out<<line<<'\n';
    }
};
Msm2Platform::Msm2Platform(std::string path):impl_(std::make_unique<Impl>()) {
    Impl& i=*impl_;
    i.path=std::move(path);
    std::ifstream in(i.path);
    if(!in)Required("the file "+i.path+" (seed it from engine/config/msm2-platform.ini)");
    std::string line,section;
    while(std::getline(in,line)) {
        i.lines.push_back(line);
        const std::string t=Trim(line);
        if(t.empty()||t[0]=='#'||t[0]==';')continue;
        if(t.front()=='[') {
            if(t.back()!=']')Required("a closed section header: "+t);
            section=t.substr(1,t.size()-2);continue;
        }
        const auto eq=t.find('=');
        if(eq==std::string::npos||section.empty())Required("key=value lines inside a section: "+t);
        std::string value=Trim(t.substr(eq+1));
        if(const auto comment=value.find(" #");comment!=std::string::npos)value=Trim(value.substr(0,comment));
        i.values[section+"."+Trim(t.substr(0,eq))]={i.lines.size()-1,value};
    }
    const std::string& initialized=i.value("Steam","Initialized");
    if(initialized!="0"&&initialized!="1")Required("[Steam] Initialized 0 or 1");
    i.steamInitialized=initialized=="1";
    i.steamLanguage=i.value("Steam","GameLanguage");
}
Msm2Platform::~Msm2Platform()=default;
std::string Msm2Platform::defaultPath() {
    const char* xdg=std::getenv("XDG_CONFIG_HOME");
    if(xdg&&*xdg)return std::string(xdg)+"/trevorswing/msm2-platform.ini";
    const char* home=std::getenv("HOME");
    if(!home||!*home)Required("HOME or XDG_CONFIG_HOME for the engine's config directory");
    return std::string(home)+"/.config/trevorswing/msm2-platform.ini";
}
const std::string& Msm2Platform::path() const {return impl_->path;}
bool Msm2Platform::steamInitialized() const {return impl_->steamInitialized;}
const std::string& Msm2Platform::steamLanguage() const {return impl_->steamLanguage;}
// The registry key HKCU\Software\Insomniac Games\Marvel's Spider-Man 2 is [Settings]; section 0 adds no subkey (a0276f0[0] is "").
bool Msm2Platform::TryGetInt(const char* key,int32_t section,int32_t& value) {
    if(section)Required("settings section 0");
    const std::string& text=impl_->value("Settings",key);
    size_t used=0;long long parsed;
    try {parsed=std::stoll(text,&used,0);}
    catch(const std::exception&) {Required(std::string("an integer [Settings] ")+key);}
    if(used!=text.size()||parsed<INT32_MIN||parsed>UINT32_MAX)Required(std::string("a 32-bit [Settings] ")+key);
    value=int32_t(uint32_t(parsed));
    return true;
}
bool Msm2Platform::SetInt(const char* key,int32_t section,int32_t value) {
    if(section)Required("settings section 0");
    Impl& i=*impl_;
    const std::string name=std::string("Settings.")+key;
    auto it=i.values.find(name);
    const std::string text=std::to_string(value);
    if(it==i.values.end()) {
        size_t at=i.lines.size();
        for(size_t l=0;l<i.lines.size();++l)if(Trim(i.lines[l])=="[Settings]")at=l+1;
        if(at==i.lines.size()&&(i.lines.empty()||Trim(i.lines.back())!="[Settings]"))Required("a [Settings] section to write "+std::string(key));
        i.lines.insert(i.lines.begin()+long(at),std::string(key)+"="+text);
        for(auto& [n,v]:i.values)if(v.first>=at)++v.first;
        i.values[name]={at,text};
    } else {
        it->second.second=text;
        i.lines[it->second.first]=std::string(key)+"="+text;
    }
    i.save();
    return true;
}
int64_t PerformanceCounter() {
    timespec now;
    clock_gettime(CLOCK_MONOTONIC_RAW,&now);
    return int64_t(now.tv_sec)*10000000+now.tv_nsec/100;
}
double PerformanceFrequency() {return 10000000.0;}
void SelectLanguages(Msm2SettingsHost& host,Msm2FileSystem& fileSystem,Msm2Platform& platform) {
    msm2::assets::InstalledImage& image=host.image();
    auto installed=[&](uint32_t rva) {int32_t v;std::memcpy(&v,image.bytes(rva,4).data(),4);return v;};
    // The engine passes MSM2 no command line, so WinMain's parser 33df380 writes none of these: -sku would set
    // the region a0160dc and the c1de857/a028284 language override. 3074b00 caches a0160e0 on first use.
    int32_t system=installed(0xa0160e0);
    const uint8_t useOverride=image.bytes(0xc1de857,1)[0];
    const int32_t overrideLanguage=installed(0xa028284),region=installed(0xa0160dc);
    auto& assets=host.settings().assetManager();
    int32_t audio,text;
    std::memcpy(&audio,assets.b+0x128,4);std::memcpy(&text,assets.b+0x12c,4);
    struct Services final : msm2::platform::SelectionServices {
        Msm2FileSystem& files;Msm2Platform& answers;
        Services(Msm2FileSystem& f,Msm2Platform& p):files(f),answers(p) {}
        bool AudioAvailable(uint32_t language) override {return files.openLanguageArchive(language);}
        const char* SteamGameLanguage() override {return answers.steamInitialized()?answers.steamLanguage().c_str():nullptr;}
        bool PlatformPresent() override {return true;}  // 3175880 always creates NxSteamImpl (31ff5e0) on PC
        bool PlatformAvailable() override {return answers.steamInitialized();}  // NxSteamImpl+0x114 after its Steam init
        msm2::platform::SettingsStore& Settings() override {return answers;}
    } services(fileSystem,platform);
    msm2::platform::LanguageState state{system,useOverride,overrideLanguage,region,audio,text};
    msm2::platform::SelectLanguages(state,services);
    std::memcpy(assets.b+0x128,&audio,4);std::memcpy(assets.b+0x12c,&text,4);
}
struct Msm2Cryptors::Impl final : msm2::platform::CryptoServices {
    msm2::platform::Cryptors cryptors;
    struct Provider {std::u16string algorithm,chaining;};
    struct Key {Provider* provider;std::vector<uint8_t> secret;};
    std::list<Provider> providers;
    std::list<Key> keys;
    int32_t OpenAlgorithm(void** handle,const char16_t* algorithm) override {
        const std::u16string name(algorithm);
        if(name!=u"AES"&&name!=u"RNG")Required("a BCrypt provider the engine implements (AES, RNG)");
        *handle=&providers.emplace_back(Provider{name,{}});
        return 0;
    }
    // BCRYPT_OBJECT_LENGTH for AES: 654 on Windows and Wine (GE-Proton 11-3 probe, data/scratch/claude-standalone/bcrypt).
    int32_t ObjectLength(void* algorithm,uint32_t* length) override {
        if(static_cast<Provider*>(algorithm)->algorithm!=u"AES")Required("ObjectLength of the AES provider");
        *length=654;
        return 0;
    }
    int32_t SetChainingMode(void* algorithm,const char16_t* mode,uint32_t bytes) override {
        const std::u16string value(mode);
        if(value!=u"ChainingModeGCM"||bytes!=(value.size()+1)*2)Required("the GCM chaining mode 29e63e0 sets");
        static_cast<Provider*>(algorithm)->chaining=value;
        return 0;
    }
    // The key object buffer is the OS's own; the platform keeps the key and leaves the buffer as the game passed it.
    int32_t GenerateKey(void* algorithm,void** key,void*,uint32_t objectBytes,const void* secret,uint32_t bytes) override {
        if(objectBytes!=654)Required("the AES key object length");
        const auto* s=static_cast<const uint8_t*>(secret);
        *key=&keys.emplace_back(Key{static_cast<Provider*>(algorithm),{s,s+bytes}});
        return 0;
    }
};
Msm2Cryptors::Msm2Cryptors(uint64_t imageBase):impl_(std::make_unique<Impl>()) {
    msm2::platform::ConstructCryptors(impl_->cryptors,imageBase);
}
Msm2Cryptors::~Msm2Cryptors()=default;
bool Msm2Cryptors::initialize() {return msm2::platform::InitializeCryptors(impl_->cryptors,*impl_);}
}  // namespace tse
