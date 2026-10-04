// Original complete1599B policy and237B directory parent; providers controlled only here.
#include "input_client.h"
#include "native_elf.h"
#include <cstdio>
#include <random>

namespace {
using namespace tse::boot;
alignas(8) std::array<uint8_t,0x1000> arena;
alignas(8) std::array<uint8_t,0x80> teb;
alignas(8) std::array<uint8_t,0x300> peb;
alignas(8) std::array<uint8_t,0xe0> rawParameters;
InputClientLaunchParameters parameters;
unsigned trial;
uint64_t assigned=0;bool alive=false;
struct Event {std::string kind;std::vector<uint64_t> arguments;std::vector<uint16_t> text;bool operator==(const Event&)const=default;};
std::vector<Event> events;
template<class T>T read(uint64_t p,unsigned off=0){T v;std::memcpy(&v,reinterpret_cast<void*>(p+off),sizeof v);return v;}
template<class T>void write(uint64_t p,unsigned off,T v){std::memcpy(reinterpret_cast<void*>(p+off),&v,sizeof v);}
std::vector<uint16_t> text(uint64_t p){std::vector<uint16_t> r;for(auto c=read<uint16_t>(p);c;c=read<uint16_t>(p+=2))r.push_back(c);return r;}
void event(std::string name,std::vector<uint64_t> args={},std::vector<uint16_t> words={}){events.push_back({std::move(name),std::move(args),std::move(words)});}
uint64_t currentTeb(){event("context",{read<uint32_t>(reinterpret_cast<uint64_t>(teb.data()),0x48)});return reinterpret_cast<uint64_t>(teb.data());}
uint64_t allocate(uint64_t bytes){
    if(bytes>arena.size()||alive)throw std::runtime_error("client fixture allocation range");event("allocate",{bytes});alive=true;
    if(trial%23==0&&parameters.desktopBytes>2){parameters.desktopBytes-=2;write(reinterpret_cast<uint64_t>(rawParameters.data()),0xc0,parameters.desktopBytes);}
    return reinterpret_cast<uint64_t>(arena.data());
}
void freeMemory(uint64_t p){event("free",{p?1u:0u});if(p){if(p!=reinterpret_cast<uint64_t>(arena.data())||!alive)throw std::runtime_error("client fixture free ownership");alive=false;}}
uint64_t processStation(){event("processStation");return trial%4==0?0x1100u:0u;}
uint64_t threadDesktop(uint32_t id){event("threadDesktop",{id});return trial%5==0?0x2200u:0u;}
InputDirectoryAttributes nativeAttributes(uint64_t a){const auto n=read<uint64_t>(a,0x10);
    return {{read<uint64_t>(n,8),read<uint16_t>(n)},read<uint16_t>(n,2),read<uint32_t>(a),read<uint32_t>(a,0x18),
        read<uint64_t>(a,8),read<uint64_t>(a,0x20),read<uint64_t>(a,0x28)};}
void attributeEvent(const char* kind,const InputDirectoryAttributes& a,uint32_t access){
    std::vector<uint16_t> words;for(unsigned i=0;i<a.name.bytes/2;++i)words.push_back(read<uint16_t>(a.name.data,i*2));
    event(kind,{a.length,a.root,a.attributes,a.securityDescriptor,a.securityQualityOfService,a.name.bytes,a.maximumBytes,access},std::move(words));
}
InputDirectoryResult directory(uint32_t access,const InputDirectoryAttributes& a){
    attributeEvent("directory",a,access);
    if(alive&&trial%17==0)write(reinterpret_cast<uint64_t>(arena.data()),0,uint16_t(0));
    return {trial%7==0?0xc0000034u:0u,0x4400u};
}
uint32_t nativeDirectory(uint64_t output,uint32_t access,uint64_t a){const auto r=directory(access,nativeAttributes(a));write(output,0,r.handle);return r.status;}
uint64_t createStation(const InputDirectoryAttributes& a,uint32_t access){attributeEvent("createStation",a,access);return trial%3==0?0u:0x3300u;}
uint64_t nativeCreateStation(uint64_t a,uint32_t access,uint64_t c,uint64_t d,uint64_t e,uint64_t f,uint64_t g,uint64_t h){
    if(c||d||e||f||g||h)throw std::runtime_error("native station nonzero option");return createStation(nativeAttributes(a),access);
}
uint64_t createDesktop(const InputDirectoryAttributes& a,uint32_t access){attributeEvent("createDesktop",a,access);return trial%6==0?0u:0x7700u;}
uint64_t nativeCreateDesktop(uint64_t a,uint64_t device,uint64_t mode,uint32_t flags,uint32_t access,uint64_t layout){
    if(device||mode||flags||layout)throw std::runtime_error("native Desktop nonzero option");return createDesktop(nativeAttributes(a),access);
}
uint32_t setStation(uint64_t p){event("setStation",{p});return uint32_t(trial);}
uint32_t setDesktop(uint64_t p){event("setDesktop",{p});assigned=p;return uint32_t(trial);}
uint32_t close(uint64_t p){event("close",{p});return uint32_t(trial);}
uint32_t objectInfo(uint64_t p,uint32_t index,uint64_t data,uint32_t size){
    if(size!=12)throw std::runtime_error("native information extent");event("objectInfo",{p,index,size,read<uint64_t>(data),read<uint32_t>(data,8)});return uint32_t(trial);
}
int32_t compare(uint64_t a,uint64_t b){auto left=text(a);left.push_back(0xffff);const auto right=text(b);left.insert(left.end(),right.begin(),right.end());event("compare",{},left);return trial%5==0?0:1;}
uint64_t openUser(const char* name){const std::string key(name);event(key);return key=="Software\\Wine\\AppDefaults"?(trial%3==0?0x5500u:0u):(trial%4==0?0x6600u:0u);}
uint64_t openKey(uint64_t root,uint64_t name,uint32_t bytes){
    std::vector<uint16_t> words;for(unsigned i=0;i<bytes/2;++i)words.push_back(read<uint16_t>(name,i*2));event("openKey",{root,bytes},words);return trial%2==0?0x8800u:0u;
}
int32_t query(uint64_t root,const char* name,uint64_t output,uint32_t bytes){
    if(std::strcmp(name,"Desktop")||bytes!=4096)throw std::runtime_error("native registry query source");event("query",{root,bytes});
    const std::array<uint16_t,11> value{'R','e','g','D','e','s','k','t','o','p',0};
    write(output,0,std::array<uint32_t,3>{0,1,uint32_t(value.size()*2)});write(output,12,value);return trial%5==0?0:1;
}
}
int main(int argc,char** argv)try{
    if(argc!=2)throw std::runtime_error("installed win32u required");NativeElf image(argv[1]);
    if(image.symbol("winstation_init")!=0x16a500||image.symbol("get_winstations_dir_handle")!=0x1683a0)
        throw std::runtime_error("client policy source changed");
    const std::array<std::pair<unsigned,unsigned>,2> sources{{{0x16a500,1599},{0x1683a0,237}}};std::array<std::vector<uint8_t>,2> originals;
    for(unsigned i=0;i<sources.size();++i)originals[i]={image.memory+sources[i].first,image.memory+sources[i].first+sources[i].second};
    auto patch=[&](const char* name,auto function){const uint8_t jump[]{0xff,0x25,0,0,0,0};const auto p=reinterpret_cast<uint64_t>(function);
        auto* body=image.memory+image.symbol(name);std::memcpy(body,jump,6);std::memcpy(body+6,&p,8);};
    patch("NtUserGetProcessWindowStation",&processStation);patch("NtUserGetThreadDesktop",&threadDesktop);
    patch("NtUserCreateWindowStation",&nativeCreateStation);patch("NtUserCreateDesktopEx",&nativeCreateDesktop);
    patch("NtUserSetProcessWindowStation",&setStation);patch("NtUserSetThreadDesktop",&setDesktop);patch("NtUserSetObjectInformation",&objectInfo);
    patch("reg_open_hkcu_key",&openUser);patch("reg_open_key",&openKey);patch("query_reg_ascii_value",&query);
    image.bind("NtCurrentTeb",&currentTeb);image.bind("snprintf",&std::snprintf);image.bind("NtOpenDirectoryObject",&nativeDirectory);
    image.bind("malloc",&allocate);image.bind("memcpy",&std::memcpy);
    // Installed free@plt.got2f950 uses R_X86_64_GLOB_DAT1ddfc8, not JUMP_SLOT.
    const auto freeAddress=reinterpret_cast<uint64_t>(&freeMemory);const auto freePlt=image.memory+0x2f950;
    if(freePlt[0]!=0xff||freePlt[1]!=0x25||uint64_t(0x2f956+read<int32_t>(reinterpret_cast<uint64_t>(freePlt),2))!=0x1ddfc8)
        throw std::runtime_error("native free relocation changed");
    std::memcpy(image.memory+0x1ddfc8,&freeAddress,8);
    image.bind("NtClose",&close);image.bind("ntdll_wcsicmp",&compare);
    InputNamespaceServices ns{[]{currentTeb();return read<uint32_t>(reinterpret_cast<uint64_t>(peb.data()),0x2c0);},directory};
    InputClientWindowServices s;
    s.context=[]{currentTeb();return InputClientContext{&parameters,read<uint32_t>(reinterpret_cast<uint64_t>(teb.data()),0x48)};};
    s.allocate=allocate;s.free=freeMemory;s.processWindowStation=processStation;s.windowStationDirectory=[&]{return openInputWindowStationDirectory(ns);};
    s.threadDesktop=threadDesktop;s.createWindowStation=createStation;s.createDesktop=createDesktop;s.setProcessWindowStation=setStation;s.setThreadDesktop=setDesktop;
    s.close=close;s.setObjectInformation=objectInfo;s.compareInsensitive=compare;s.openCurrentUserKey=openUser;
    s.openRegistryKey=[](uint64_t root,const InputUnicodeString& n){return openKey(root,n.data,n.bytes);};s.queryRegistryAscii=query;
    const auto native=reinterpret_cast<void(*)()>(image.memory+0x16a500);std::mt19937_64 rng(0x16a5001683a0ULL);uint64_t checks=0,stations=0,desktops=0,queries=0,existing=0;
    const std::array<std::u16string,9> launchDesktops{u"",u"WinSta0\\Desk",u"Other\\",u"\\Desk",u"Desk",u"wInStA0\\Other",u"A\\B\\C",u"",u"Odd"};
    const std::array<std::u16string,7> images{u"C:\\Games\\GTA\\app.exe",u"/x/y/app.exe",u"/",u"",u"folder//sub\\app.exe",std::u16string(261,u'x'),std::u16string(260,u'y')};
    for(trial=0;trial<12000;++trial){
        for(auto& b:arena)b=uint8_t(rng());for(auto& b:rawParameters)b=uint8_t(rng());teb.fill(0);peb.fill(0);
        const auto& launch=launchDesktops[trial%launchDesktops.size()];const auto& path=images[trial%images.size()];
        parameters={uint16_t(trial%9==0?0:trial%9==7?2:launch.size()*2+(trial%9==8)),reinterpret_cast<const uint16_t*>(launch.c_str()),reinterpret_cast<const uint16_t*>(path.c_str())};
        write(reinterpret_cast<uint64_t>(teb.data()),0x60,reinterpret_cast<uint64_t>(peb.data()));write(reinterpret_cast<uint64_t>(teb.data()),0x48,uint32_t(rng()));
        write(reinterpret_cast<uint64_t>(peb.data()),0x20,reinterpret_cast<uint64_t>(rawParameters.data()));write(reinterpret_cast<uint64_t>(peb.data()),0x2c0,uint32_t(rng()));
        write(reinterpret_cast<uint64_t>(rawParameters.data()),0xc0,parameters.desktopBytes);write(reinterpret_cast<uint64_t>(rawParameters.data()),0xc8,reinterpret_cast<uint64_t>(parameters.desktop));
        write(reinterpret_cast<uint64_t>(rawParameters.data()),0x68,reinterpret_cast<uint64_t>(parameters.imagePath));
        const auto beforeArena=arena;const auto beforeRaw=rawParameters;const auto beforeParameters=parameters;events.clear();assigned=0;alive=false;
        native();const auto expectedEvents=events;const auto expectedArena=arena;const auto expectedRaw=rawParameters;const auto expectedAssigned=assigned;const auto expectedBytes=parameters.desktopBytes;
        for(const auto& e:events){stations+=e.kind=="createStation";desktops+=e.kind=="createDesktop";queries+=e.kind=="query";existing+=e.kind=="threadDesktop";}
        arena=beforeArena;rawParameters=beforeRaw;parameters=beforeParameters;events.clear();assigned=0;alive=false;
        initializeInputWindowStation(s);
        auto check=[&](bool value,const char* label){++checks;if(!value){std::fprintf(stderr,"trial%u %s\n",trial,label);for(const auto& e:events)std::fprintf(stderr,"port %s\n",e.kind.c_str());for(const auto& e:expectedEvents)std::fprintf(stderr,"exe %s\n",e.kind.c_str());throw std::runtime_error("native client policy mismatch");}};
        check(events==expectedEvents,"provider data/order");check(arena==expectedArena&&rawParameters==expectedRaw&&parameters.desktopBytes==expectedBytes,"whole heap/parameters");
        check(assigned==expectedAssigned,"assigned Desktop");check(!alive,"all owned client buffers released");
    }
    for(unsigned i=0;i<sources.size();++i){++checks;if(std::memcmp(image.memory+sources[i].first,originals[i].data(),originals[i].size()))throw std::runtime_error("original client parent modified");}
    if(!stations||!desktops||!queries||!existing)throw std::runtime_error("client branch coverage absent");
    std::printf("input_client:12000 full policy roots/%llu state/order/launch/ownership checks0;stations%llu/desktops%llu/queries%llu/threadlookups%llu; original1599+237B intact, actual registry/window/launch providers controlled\n",
        (unsigned long long)checks,(unsigned long long)stations,(unsigned long long)desktops,(unsigned long long)queries,(unsigned long long)existing);
    return 0;
}catch(const std::exception& e){std::fprintf(stderr,"input_client:%s\n",e.what());return 2;}
