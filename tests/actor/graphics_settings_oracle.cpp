// Nixxes graphics settings (msm2::platform::graphics) against the intact originals: monitor record functions
// 31e7ce0/31e8760/31e8600/31e83b0/31e7ae0/31e7990, defaults 31fbc20/31fb780/31fba30, schema load 31fabb0 (with the
// installed schema built by 31f8fd0), sanitize 317f9b0 and 31faa30. The platform singletons (logger, display
// manager, NxSteamImpl, the game's provider, upscaler, latency, frame generation, NxSettings) are recording fakes in
// the exe's own c1c49xx slots, each slot sometimes empty where the original tests it (the graphics object's constructor
// runs 31fba30 before NxSteamImpl and the display manager exist, and before c1c4910 is assigned); monitor records are native-layout twins of the port's records; EnumDisplaySettingsW,
// GetSystemMetrics and IntersectRect are recorded imports.
#include "msm2/graphics_settings.h"
#include "pe.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#define MSABI __attribute__((ms_abi))
using namespace msm2::platform::graphics;
namespace {
template<class T> T Read(const void* p,size_t n=0){T v;std::memcpy(&v,static_cast<const uint8_t*>(p)+n,sizeof v);return v;}
template<class T> void Write(void* p,size_t n,T v){std::memcpy(static_cast<uint8_t*>(p)+n,&v,sizeof v);}
uint64_t checks=0,rng=0x4e6978786573477aull;
uint64_t Random(){rng^=rng<<13;rng^=rng>>7;rng^=rng<<17;return rng;}
uint64_t Below(uint64_t n){return n?Random()%n:0;}
void Require(bool v,const std::string& r){++checks;if(!v)throw std::runtime_error(r);}
ts::PeImage* exe;
std::vector<std::string> events;
void Log(std::string s){events.push_back(std::move(s));}
std::string Hex(uint64_t v){char b[24];std::snprintf(b,sizeof b,"%llx",(unsigned long long)v);return b;}
std::map<int,std::vector<uint64_t>> answers;std::map<int,size_t> cursors;
uint64_t Answer(int key){auto& v=answers[key];if(v.empty())return 0;return v[cursors[key]++%v.size()];}
alignas(64) std::array<uint8_t,1<<24> arena;uint64_t front=0;
void* Alloc(uint64_t bytes){front=(front+15)&~uint64_t(15);void* p=arena.data()+front;front+=bytes;return p;}
MSABI void* NNew(uint64_t bytes){return Alloc(bytes);}
MSABI void NDelete(void*){}
uint64_t Rva(const void* p){return uintptr_t(p)-exe->base;}

// Fake platform objects: a vtable pointer and an id; vfN records and answers from the script (id*100+N).
struct Fake {void** vtable;int id;};
template<int N> MSABI uint64_t Vf(Fake* self,uint64_t a,uint64_t,uint64_t){
    const bool arg=(self->id==5&&N==2)||(self->id==6&&N==2)||(self->id==10&&N==1);  //provider/upscaler index, frame-gen byte
    Log("o"+std::to_string(self->id)+" vf"+std::to_string(N)+(arg?" "+Hex(a&0xff):""));return Answer(self->id*100+N);}
template<int... I> std::array<void*,120> Table(std::integer_sequence<int,I...>){return {reinterpret_cast<void*>(&Vf<I>)...};}
std::array<void*,120> recorders;
struct Object {std::array<void*,120> vtable;Fake fake;uint8_t fields[0xe00];};
Object* NewObject(int id){
    auto* o=new Object{};o->vtable=recorders;o->fake={o->vtable.data(),id};return o;
}
// Logger vf9: (category, format, ...)
MSABI void NLog(Fake*,const char* category,const char* format){Log("log "+Hex(Rva(category))+" "+Hex(Rva(format)));}
// Provider vf9: six outputs.
MSABI void NPreset(Fake*,int32_t* tier,int32_t* preset,uint8_t* native,uint8_t* reflex,int32_t* fps,int32_t* pacing){
    Log("preset");
    if(Answer(700))*tier=int32_t(Answer(701));
    if(Answer(702))*preset=int32_t(Answer(703));
    if(Answer(704)){*native=uint8_t(Answer(705));*reflex=uint8_t(Answer(706));*fps=int32_t(Answer(707));*pacing=int32_t(Answer(708));}
}
Fake* providerFake;
MSABI uint64_t NProvider(Fake*){Log("provider");return Answer(709)?uintptr_t(providerFake):0;}
// DXGI output vf7 GetDesc and EnumDisplaySettingsW.
MSABI int32_t NGetDesc(Fake*,uint8_t* desc){Log("getdesc");std::memset(desc,0,0x60);desc[0]='D';return int32_t(Answer(800));}
MSABI int32_t NEnumDisplay(const wchar_t*,uint32_t mode,uint8_t* devmode){
    Log("enumdisplay "+Hex(mode)+" "+Hex(Read<uint16_t>(devmode,0x44)));
    if(!Answer(801))return 0;Write<uint32_t>(devmode,0xb8,uint32_t(Answer(802)));return 1;}
MSABI int32_t NMetric(int32_t i){Log("metric "+std::to_string(i));return int32_t(Answer(810+i));}
MSABI int32_t NIntersect(int32_t* out,const int32_t* a,const int32_t* b){
    Log("intersect "+std::to_string(a[0])+","+std::to_string(a[1])+","+std::to_string(a[2])+","+std::to_string(a[3])+" "+
        std::to_string(b[0])+","+std::to_string(b[1])+","+std::to_string(b[2])+","+std::to_string(b[3]));
    out[0]=std::max(a[0],b[0]);out[1]=std::max(a[1],b[1]);out[2]=std::min(a[2],b[2]);out[3]=std::min(a[3],b[3]);
    const bool any=out[0]<out[2]&&out[1]<out[3];
    if(!any)std::memset(out,0,16);
    return any;
}
// NxSettings vf11 (31fad20): TryGetDword(name, section, out).
std::map<std::string,int32_t> registry;
MSABI uint8_t NTryDword(Fake*,const char* name,int32_t section,int32_t* out){
    Log(std::string("dword ")+name+" "+std::to_string(section));
    auto it=registry.find(name);if(it==registry.end())return 0;*out=it->second;return 1;}

std::vector<Monitor> monitors;
// Native twins of the port's monitor records.
std::vector<uint8_t*> nativeMonitors;std::vector<void*> monitorSlots;
Object* displayManager;Object* logger;Object* steam;Object* graphics;Object* provider;Object* upscaler;Object* latency;
Object* frameGen;Object* nx;Object* output;
// Which platform singletons exist; the original null-tests these slots where the port asks *Present().
struct Presence {bool logger=true,steam=true,graphics=true,displayManager=true;} presence;
void Place(){
    exe->ref<void*>(0xc1c4938)=presence.logger?&logger->fake:nullptr;
    exe->ref<void*>(0xc1c4998)=presence.steam?&steam->fake:nullptr;
    exe->ref<void*>(0xc1c4910)=presence.graphics?&graphics->fake:nullptr;
    exe->ref<void*>(0xc1c4950)=presence.displayManager?&displayManager->fake:nullptr;
}
uint8_t* NativeMonitor(const Monitor& m){
    auto* r=static_cast<uint8_t*>(Alloc(0x100));std::memset(r,0,0x100);
    Write<void*>(r,0,m.output?&output->fake:nullptr);
    auto* modes=static_cast<uint8_t*>(Alloc(m.modes.size()*0x3c+1));
    for(size_t i=0;i<m.modes.size();++i)std::memcpy(modes+i*0x3c,m.modes[i].b,0x3c);
    Write<uint8_t*>(r,0x70,modes);Write<uint8_t*>(r,0x78,modes+m.modes.size()*0x3c);Write<uint8_t*>(r,0x80,modes+m.modes.size()*0x3c);
    std::memcpy(r+0x88,m.desktop.data(),16);std::memcpy(r+0x98,m.rect.data(),16);
    r[0xbc]=m.variableRefresh;r[0xbd]=m.hdr;std::memcpy(r+0xc0,m.luminance.data(),0x30);Write<uint32_t>(r,0xf0,m.refresh);
    return r;
}
void Install(){
    nativeMonitors.clear();monitorSlots.clear();
    for(auto& m:monitors)nativeMonitors.push_back(NativeMonitor(m));
    auto* slots=static_cast<void**>(Alloc(nativeMonitors.size()*8+8));
    for(size_t i=0;i<nativeMonitors.size();++i)slots[i]=nativeMonitors[i];
    Write<void**>(displayManager->fields,0x18,slots);Write<void**>(displayManager->fields,0x20,slots+nativeMonitors.size());
}
std::vector<Monitor> savedMonitors;std::vector<std::vector<uint8_t>> savedNative;uint64_t savedFront;
void Save(){savedMonitors=monitors;savedFront=front;savedNative.clear();for(auto* r:nativeMonitors)savedNative.emplace_back(r,r+0x100);}
void Restore(){monitors=savedMonitors;front=savedFront;for(size_t i=0;i<nativeMonitors.size();++i)std::memcpy(nativeMonitors[i],savedNative[i].data(),0x100);
    events.clear();cursors.clear();std::memset(graphics->fields+0xa64-0x10,0,0x24);}

struct Port final : InitServices,SettingsReader {
    void Log(uint32_t category,uint32_t format) override {::Log("log "+Hex(category)+" "+Hex(format));}
    bool PlatformReady() override {return presence.logger;}
    std::vector<Monitor>& Monitors() override {return monitors;}
    bool DisplayManagerPresent() override {return presence.displayManager;}
    bool CurrentFrequency(void*,uint32_t& f) override {
        uint8_t desc[0x60];if(NGetDesc(&output->fake,desc))return false;
        uint8_t devmode[0xdc]{};Write<uint16_t>(devmode,0x44,0xdc);
        if(!NEnumDisplay(nullptr,0xffffffff,devmode))return false;
        f=Read<uint32_t>(devmode,0xb8);return true;
    }
    int32_t SystemMetric(int32_t i) override {return NMetric(i);}
    bool IntersectRect(std::array<int32_t,4>& o,const std::array<int32_t,4>& a,const std::array<int32_t,4>& b) override {
        return NIntersect(o.data(),a.data(),b.data());}
    bool SteamPresent() override {return presence.steam;}
    bool BigPicture() override {return uint8_t(Call(steam,0xc0));}
    bool SteamDeck() override {return uint8_t(Call(steam,0xc8));}
    bool ProviderPresent() override {return presence.graphics&&NProvider(&graphics->fake)!=0;}
    void ProviderPreset(int32_t& t,int32_t& p,uint8_t& n,uint8_t& r,int32_t& f,int32_t& pa) override {
        NProvider(&graphics->fake);NPreset(&provider->fake,&t,&p,&n,&r,&f,&pa);}
    bool ProviderFeature(uint32_t i) override {NProvider(&graphics->fake);return uint8_t(Vf<2>(&provider->fake,i,0,0));}
    bool GraphicsQuery(uint32_t slot) override {return uint8_t(Call(graphics,slot));}
    int32_t RayTracingTier() override {return int32_t(Call(graphics,0x1a0));}
    bool UpscalerSupports(int32_t type) override {return uint8_t(Vf<2>(&upscaler->fake,uint64_t(type),0,0));}
    bool UpscalerQuery() override {return uint8_t(Vf<3>(&upscaler->fake,0,0,0));}
    bool LatencyQuery(uint32_t slot) override {return uint8_t(Call(latency,slot));}
    bool FrameGenerationQuery() override {return uint8_t(Vf<16>(&frameGen->fake,0,0,0));}
    uint8_t ObjectByte(uint32_t offset) override {return graphics->fields[offset-0x10];}
    void SetMatchedMode(const std::array<uint8_t,0x24>& m) override {std::memcpy(graphics->fields+0xa64-0x10,m.data(),0x24);}
    uint8_t SettingsBool(uint32_t,int32_t,uint8_t) override {throw std::runtime_error("unused");}
    bool ProviderOverride() override {throw std::runtime_error("unused");}
    void ProviderFill(Display&) override {throw std::runtime_error("unused");}
    void SaveSchema(const Display&) override {throw std::runtime_error("unused");}
    void FrameGenerationInit(uint8_t) override {throw std::runtime_error("unused");}
    void UpscalerInit() override {throw std::runtime_error("unused");}
    int32_t ObjectInt(uint32_t) override {throw std::runtime_error("unused");}
    int32_t LauncherSwitch(Display&,uint8_t&) override {throw std::runtime_error("unused");}
    void SetLauncher(uint8_t) override {throw std::runtime_error("unused");}
    SettingsReader& Registry() override {return *this;}
    bool TryGetDword(const char* name,int32_t section,int32_t& value) override {return NTryDword(&nx->fake,name,section,&value);}
    static uint64_t Call(Object* o,uint32_t slot){
        return reinterpret_cast<uint64_t(MSABI*)(Fake*,uint64_t,uint64_t,uint64_t)>(o->vtable[slot/8])(&o->fake,0,0,0);}
} port;

Mode RandomMode(){
    static const int32_t sizes[][2]{{800,600},{1024,768},{1280,720},{1280,1024},{1600,900},{1920,1080},{1920,1200},{2560,1440},{2560,1600},
        {3440,1440},{3840,2160},{1366,768},{640,480}};
    Mode m;for(auto& b:m.b)b=uint8_t(Random());
    const auto& s=sizes[Below(std::size(sizes))];
    Write<int32_t>(m.b,0,s[0]);Write<int32_t>(m.b,4,s[1]);
    static const int32_t rates[]{60,59,120,144,165,240,75,30,0};
    Write<int32_t>(m.b,8,rates[Below(std::size(rates))]);
    Write<int32_t>(m.b,0xc,Below(4)==0?1:0);Write<int32_t>(m.b,0x30,int32_t(Below(6)));Write<int32_t>(m.b,0x34,int32_t(Below(3)));
    m.b[0x38]=uint8_t(Below(2));
    return m;
}
void RandomMonitors(){
    monitors.clear();
    const int n=1+int(Below(3));
    for(int i=0;i<n;++i){
        Monitor m;m.output=Below(5)?reinterpret_cast<void*>(1):nullptr;
        const int k=int(Below(10));for(int j=0;j<k;++j)m.modes.push_back(RandomMode());
        if(Below(3)==0&&!m.modes.empty())m.modes.push_back(m.modes[Below(m.modes.size())]);
        const int32_t w=Below(2)?1920:3840,h=w==1920?1080:2160;
        m.desktop={0,0,w,h};m.rect={int32_t(Below(2))*w,0,int32_t(Below(2))*w+w,h};
        m.variableRefresh=uint8_t(Below(2));m.hdr=uint8_t(Below(2));
        for(auto& f:m.luminance)f=float(Below(2000));
        m.refresh=Below(3)==0?uint32_t(Below(200)):0;
        monitors.push_back(m);
    }
}
void ScriptPlatform(){
    answers.clear();
    for(int s:{7,24,25})answers[300+s]={Below(2)};   // NxSteamImpl
    answers[709]={Below(5)?1u:0u};
    answers[700]={Below(2)};answers[701]={Below(8)};answers[702]={Below(2)};answers[703]={Below(5)};
    answers[704]={Below(2)};answers[705]={Below(2)};answers[706]={Below(2)};answers[707]={30+Below(150)};answers[708]={Below(4)};
    answers[502]={Below(2),Below(2)};                // provider features 0/1
    for(int s:{51,52,94,98})answers[400+s]={Below(2)};
    answers[452]={Below(16)};                        // RT tier
    answers[602]={Below(2),Below(2),Below(2)};answers[603]={Below(2)};   // upscaler
    answers[911]={Below(2)};answers[915]={Below(2)}; // latency
    answers[1016]={Below(2)};                        // frame generation
    answers[800]={Below(4)==0?1u:0u};answers[801]={Below(4)?1u:0u};answers[802]={40+Below(200)};
    answers[810]={Below(2)?1920u:3840u};answers[811]={Below(2)?1080u:2160u};
}
template<class N,class P> void Compare(const char* what,N native,P portRun,std::vector<uint8_t>(*state)()){
    Save();
    Restore();const auto r1=native();const auto s1=state();const auto e1=events;
    std::vector<uint32_t> refresh1;for(auto* r:nativeMonitors)refresh1.push_back(Read<uint32_t>(r,0xf0));
    const std::vector<uint8_t> m1(graphics->fields+0xa64-0x10,graphics->fields+0xa64-0x10+0x24);
    Restore();const auto r2=portRun();const auto s2=state();const auto e2=events;
    std::vector<uint32_t> refresh2;for(auto& m:monitors)refresh2.push_back(m.refresh);
    const std::vector<uint8_t> m2(graphics->fields+0xa64-0x10,graphics->fields+0xa64-0x10+0x24);
    if(e1!=e2){size_t i=0;while(i<e1.size()&&i<e2.size()&&e1[i]==e2[i])++i;
        throw std::runtime_error(std::string(what)+": log differs at "+std::to_string(i)+": native '"+(i<e1.size()?e1[i]:"<end>")+
            "' port '"+(i<e2.size()?e2[i]:"<end>")+"'");}
    Require(r1==r2,std::string(what)+": result "+Hex(uint64_t(r1))+" vs "+Hex(uint64_t(r2)));
    if(s1!=s2){size_t i=0;while(s1[i]==s2[i])++i;throw std::runtime_error(std::string(what)+": state differs at byte "+Hex(i)+
        " native "+Hex(s1[i])+" port "+Hex(s2[i]));}
    Require(refresh1==refresh2,std::string(what)+": monitor refresh caches");
    Require(m1==m2,std::string(what)+": matched mode");
}
std::vector<uint8_t> outBytes;
std::vector<uint8_t> OutState(){return outBytes;}
std::vector<uint8_t> Modes(const uint8_t* vec){
    const auto* b=Read<const uint8_t*>(vec,0);const auto* e=Read<const uint8_t*>(vec,8);return {b,e};}
std::vector<uint8_t> Modes(const std::vector<Mode>& v){std::vector<uint8_t> o;for(auto& m:v)o.insert(o.end(),m.b,m.b+0x3c);return o;}
}  // namespace

int main(){
    try{
        setvbuf(stdout,nullptr,_IONBF,0);
        const std::string home=std::getenv("HOME");
        auto image=ts::PeImage::load(home+"/Games/MSM2/Spider-Man2.exe");exe=&image;
        auto crt=ts::PeImage::load(home+"/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll");
        for(const char* n:{"memcpy","memmove","memset"})if(image.iat.contains(std::string("vcruntime140.dll!")+n))
            image.set_import(std::string("vcruntime140.dll!")+n,reinterpret_cast<void*>(crt.export_va(n)));
        image.patch_jump(0x30f7460,reinterpret_cast<void*>(NNew));
        image.patch_jump(0x30f74e0,reinterpret_cast<void*>(NDelete));
        image.set_import("user32.dll!EnumDisplaySettingsW",reinterpret_cast<void*>(NEnumDisplay));
        image.set_import("user32.dll!GetSystemMetrics",reinterpret_cast<void*>(NMetric));
        image.set_import("user32.dll!IntersectRect",reinterpret_cast<void*>(NIntersect));
        recorders=Table(std::make_integer_sequence<int,120>());
        logger=NewObject(1);logger->vtable[9]=reinterpret_cast<void*>(NLog);
        displayManager=NewObject(2);displayManager->vtable[5]=image.at(0x31e92e0);displayManager->vtable[6]=image.at(0x31e8ba0);
        steam=NewObject(3);graphics=NewObject(4);provider=NewObject(5);upscaler=NewObject(6);latency=NewObject(9);frameGen=NewObject(10);
        nx=NewObject(11);output=NewObject(8);output->vtable[7]=reinterpret_cast<void*>(NGetDesc);
        provider->vtable[9]=reinterpret_cast<void*>(NPreset);
        graphics->vtable[20]=reinterpret_cast<void*>(NProvider);providerFake=&provider->fake;
        // The fake's fields start at Object+0x3d0; native code reads the graphics object through its Fake (+0x3c0..).
        static_assert(offsetof(Object,fake)+sizeof(Fake)==offsetof(Object,fields));
        nx->vtable[11]=reinterpret_cast<void*>(NTryDword);nx->vtable[5]=image.at(0x31fb560);nx->vtable[7]=image.at(0x31fb070);
        nx->vtable[9]=image.at(0x31fb050);
        for(auto [rva,o]:std::initializer_list<std::pair<uint64_t,Object*>>{{0xc1c4938,logger},{0xc1c4950,displayManager},
            {0xc1c4998,steam},{0xc1c4910,graphics},{0xc1c49f0,upscaler},{0xc1c49f8,latency},{0xc1c4a10,frameGen},{0xc1c4940,nx}})
            image.ref<void*>(rva)=&o->fake;
        // The installed schema, built by the original 31f8fd0 into the fake NxSettings (+20 vector).
        reinterpret_cast<uint8_t(MSABI*)(void*)>(image.at(0x31f8fd0))(&nx->fake);
        {
            const auto* b=Read<const uint8_t*>(&nx->fake,0x20);const auto* e=Read<const uint8_t*>(&nx->fake,0x28);
            Require(size_t(e-b)==kSchema.size()*0x20,"schema size");
            for(size_t i=0;i<kSchema.size();++i){
                const uint8_t* entry=b+i*0x20;
                Require(Read<int32_t>(entry,0)==kSchema[i].kind&&!std::strcmp(Read<const char*>(entry,8),kSchema[i].name)&&
                        Read<uint64_t>(entry,0x10)==std::strlen(kSchema[i].name)&&Read<uint32_t>(entry,0x18)==kSchema[i].offset&&
                        entry[0x1c]==kSchema[i].flag,"schema entry "+std::string(kSchema[i].name));
            }
        }
        const SanitizeConstants k{image.ref<float>(0x5d47d40),image.ref<float>(0x5307e3c),image.ref<float>(0x52fa530),
            image.ref<float>(0x52f9bec),image.ref<float>(0x52f7de8),image.ref<float>(0x52f5cb8),image.ref<float>(0x5326b10),
            image.ref<float>(0x52f91cc),image.ref<float>(0x52f7dec),image.ref<float>(0x530c29c)};
        const float floatScale=image.ref<float>(0x52fcc00);
        const uint64_t base=front;
        using Fn=uint64_t(MSABI*)(void*,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t,uint64_t);
        auto N=[&](uint64_t rva){return reinterpret_cast<Fn>(image.at(rva));};
        uint64_t cases=0;
        for(int trial=0;trial<40000;++trial){
            const int op=trial%11;
            front=base;RandomMonitors();
            // 31fba30 and 31faa30 also run before the display manager has enumerated outputs (count 0).
            if((op==6||op==10)&&Below(3)==0)monitors.clear();
            Install();ScriptPlatform();
            presence={};
            if(op==6&&Below(2))presence={Below(4)!=0,Below(2)!=0,Below(2)!=0,Below(2)!=0};
            Place();
            registry.clear();
            for(const auto& e:kSchema)if(Below(3))registry[e.name]=int32_t(Below(5)==0?Random():Below(e.kind==3?2000:8));
            for(auto* f:{graphics->fields})for(int i=0;i<0xe00;++i)f[i]=uint8_t(Below(2));
            auto* vec=static_cast<uint8_t*>(Alloc(0x18));
            const int mi=int(Below(monitors.size()));
            void* slot=Read<void**>(displayManager->fields,0x18)+mi;
            const Mode probe=!monitors.empty()&&!monitors[size_t(mi)].modes.empty()&&Below(2)?monitors[size_t(mi)].modes[Below(monitors[size_t(mi)].modes.size())]:RandomMode();
            const int32_t w=Read<int32_t>(probe.b,0),h=Read<int32_t>(probe.b,4),r=Read<int32_t>(probe.b,8);
            const uint8_t a=uint8_t(Below(2)),b=uint8_t(Below(2)),c=uint8_t(Below(2));const int32_t orient=int32_t(Below(3));
            switch(op){
            case 0:Compare("31e7ce0",[&]{return N(0x31e7ce0)(slot,0,0,0,0,0,0,0,0)&0xffffffff;},
                [&]{return uint64_t(MonitorRefresh(monitors[size_t(mi)],port));},[]{return std::vector<uint8_t>{};});break;
            case 1:Compare("31e8760",[&]{N(0x31e8760)(slot,uintptr_t(vec),a,b,c,uint64_t(orient),0,0,0);outBytes=Modes(vec);return uint64_t(0);},
                [&]{outBytes=Modes(ListModes(monitors[size_t(mi)],a,b,c,orient));return uint64_t(0);},OutState);break;
            case 2:Compare("31e8600",[&]{N(0x31e8600)(slot,uintptr_t(vec),uint64_t(uint32_t(w)),uint64_t(uint32_t(h)),a,b,uint64_t(orient),c,0);outBytes=Modes(vec);return uint64_t(0);},
                [&]{outBytes=Modes(MatchingModes(monitors[size_t(mi)],w,h,a,b,orient,c));return uint64_t(0);},OutState);break;
            case 3:{uint8_t found=0;Compare("31e83b0",[&]{uint8_t m[0x3c]{};N(0x31e83b0)(slot,uintptr_t(m),uintptr_t(&found),uint64_t(uint32_t(w)),uint64_t(uint32_t(h)),uint64_t(uint32_t(r)),a,b,c);
                    outBytes.assign(m,m+0x3c);if(!found)outBytes.assign(0x3c,0);outBytes.push_back(found);return uint64_t(0);},
                [&]{bool f;Mode m=FindMode(monitors[size_t(mi)],f,w,h,r,a,b,c);outBytes.assign(m.b,m.b+0x3c);outBytes.push_back(f);return uint64_t(0);},OutState);break;}
            case 4:{auto list=ListModes(monitors[size_t(mi)],0,0,1,0);
                auto* v=static_cast<uint8_t*>(Alloc(list.size()*0x3c+1));for(size_t i=0;i<list.size();++i)std::memcpy(v+i*0x3c,list[i].b,0x3c);
                Write<uint8_t*>(vec,0,v);Write<uint8_t*>(vec,8,v+list.size()*0x3c);
                Compare("31e7ae0",[&]{return N(0x31e7ae0)(vec,uint64_t(uint32_t(w)),uint64_t(uint32_t(h)),0,0,0,0,0,0)&0xffffffff;},
                    [&]{return uint64_t(uint32_t(BestModeIndex(list,w,h)));},[]{return std::vector<uint8_t>{};});break;}
            case 5:{const uint32_t value=uint32_t(Below(250)),refresh=Below(2)?0:uint32_t(Below(300));
                Compare("31e7990",[&]{return N(0x31e7990)(slot,value,refresh,a,0,0,0,0,0)&0xffffffff;},
                    [&]{return uint64_t(ClosestRefresh(monitors[size_t(mi)],value,refresh,a,port));},[]{return std::vector<uint8_t>{};});break;}
            case 6:{Display d1,d2;Compare("31fba30",[&]{N(0x31fba30)(d1.b,0,0,0,0,0,0,0,0);outBytes.assign(d1.b,d1.b+kDisplayBytes);return uint64_t(0);},
                    [&]{DefaultDisplay(d2,port);outBytes.assign(d2.b,d2.b+kDisplayBytes);return uint64_t(0);},OutState);break;}
            case 7:{Display d1,d2;for(int i=0;i<int(kDisplayBytes);++i)d1.b[i]=d2.b[i]=uint8_t(Random());
                Compare("31fabb0",[&]{const uint64_t ok=N(0x31fabb0)(&nx->fake,uintptr_t(d1.b),a,0,0,0,0,0,0)&0xff;outBytes.assign(d1.b,d1.b+kDisplayBytes);return ok;},
                    [&]{const uint64_t ok=LoadSchema(d2,a,floatScale,port);outBytes.assign(d2.b,d2.b+kDisplayBytes);return ok;},OutState);break;}
            case 8:case 9:{Display in,o1,o2;answers[709]={1};
                if(op==8) {for(int i=0;i<int(kDisplayBytes);++i)in.b[i]=uint8_t(Random());
                    // RefreshRate/DRS fps feed 31e7db0's descending set; a 32-bit random value would build ~10^7 nodes.
                    Write<uint32_t>(in.b,0x34,uint32_t(Below(400)));Write<uint32_t>(in.b,0x4c,uint32_t(Below(400)));}
                else {const auto keep=monitors;ScriptPlatform();Save();Restore();DefaultDisplay(in,port);monitors=keep;cursors.clear();events.clear();for(int t=0;t<4;++t)in.b[Below(kDisplayBytes)]^=uint8_t(1<<Below(8));
                      Write<uint32_t>(in.b,4,uint32_t(Below(monitors.size()+1)));
                      Write<uint32_t>(in.b,0x34,Read<uint32_t>(in.b,0x34)&0x1ff);Write<uint32_t>(in.b,0x4c,Read<uint32_t>(in.b,0x4c)&0x1ff);}
                answers[709]={1};  //317f9b0 calls the provider without a null test
                Compare("317f9b0",[&]{reinterpret_cast<void*(MSABI*)(void*,void*,const void*)>(image.at(0x317f9b0))(&graphics->fake,o1.b,in.b);
                        outBytes.assign(o1.b,o1.b+kDisplayBytes);return uint64_t(0);},
                    [&]{Sanitize(o2,in,k,port);outBytes.assign(o2.b,o2.b+kDisplayBytes);return uint64_t(0);},OutState);break;}
            case 10:{Display in;for(int i=0;i<int(kDisplayBytes);++i)in.b[i]=uint8_t(Random());in.b[0]=uint8_t(Below(2));in.b[1]=uint8_t(Below(2));
                Write<uint32_t>(in.b,4,uint32_t(Below(monitors.size())));
                Compare("31faa30",[&]{return N(0x31faa30)(in.b,0,0,0,0,0,0,0,0)&0xffffffff;},[&]{return uint64_t(RefreshRate(in,port));},
                    []{return std::vector<uint8_t>{};});break;}
            }
            ++cases;
        }
        std::printf("graphics settings: %llu cases, %llu checks, 0 differences\n",(unsigned long long)cases,(unsigned long long)checks);
        return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"graphics settings: %s\n",e.what());return 1;}
}
