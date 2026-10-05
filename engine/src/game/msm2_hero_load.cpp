#include "msm2_hero_load.h"
#include "msm2_program.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
constexpr uint32_t kActorManager=0x9efbfa0;  // ActorAssetManager (descriptor 9efd0a0 kind 2)
constexpr uint32_t kAdmission=0xbaa0ee4;     // 2961410's admission byte, set by WwiseLookup vf22 2d54650 -> 2961d80
// The record's state byte (+0): 4 loaded (2960330); the failure path 295f260 leaves 5.
constexpr uint8_t kLoaded=4,kFailed=5;
constexpr auto kTimeLimit=std::chrono::seconds(180);  // the loads run on the IO and job threads in real time
// The installed BODY Actor assets (msm2::assets suit catalogue: the default suit's body of each hero).
const char* const kBody[]={"actors/HRM_BDY_firstHero/Hero_SpiderMan.actor","actors/HRM_BDY_firstHero/Hero_MilesMorales.actor"};
// Origin label kept by the record for diagnostics (2961000's origin argument).
const char kOrigin[]="tse_game hero";
// The asset managers by kind (descriptor table 9efd0a0; 11 c108d70 and 17 bd4d3b0 are .bss objects).
constexpr uint32_t kManagers[25]={0x9f103f0,0x9f9ace0,0x9efbfa0,0x9f0c3a0,0x9f0c520,0x9eff460,0x9f16630,0x9efc1f0,0x9efc5e0,
    0x9f15f40,0x9f16170,0xc108d70,0x9efd5a0,0x9f99430,0x9f6adc0,0x9f15810,0x9f9abb0,0xbd4d3b0,0x9f46fe0,0x9efdb60,
    0x9f73fd0,0x9f97dd0,0x9f7e6b0,0x9f0d110,0x9f10250};
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
// The BODY's references (DAT1 at record+0x30, section 3ab204b9: 16-byte entries led by the AssetId): each one's record
// found by 28a7760 (LookupAssetRecord over the manager's UID map) in the manager that holds it; the states counted.
// SoundBank references (manager kind 14) load through the Wwise sound engine (the manager's frame step vf3 2d2e910 ->
// 2d421b0), which Msm2EngineInit leaves out (Sound::Initialize): they stay requested (state 1) and are counted apart.
constexpr int kSoundBank=14;
struct ReferenceStates {int total=0,loaded=0,pending=0,missing=0,soundBanks=0;std::string detail;};
ReferenceStates References(Msm2Program& program,uint64_t record) {
    const uint64_t base=program.moduleBase(),dat1=Rd<uint64_t>(record+0x30);
    if(Rd<uint32_t>(dat1)!=0x44415431)throw std::runtime_error("MSM2 hero load: the loaded BODY record has no DAT1 at +30");
    const uint32_t sections=Rd<uint16_t>(dat1+12);
    ReferenceStates r;
    for(uint32_t i=0;i<sections;++i) {
        const uint64_t h=dat1+16+12*uint64_t(i);
        if(Rd<uint32_t>(h)!=0x3ab204b9)continue;
        const uint64_t refs=dat1+Rd<uint32_t>(h+4),bytes=Rd<uint32_t>(h+8);
        for(uint64_t at=0;at+16<=bytes;at+=16) {
            const uint64_t id=Rd<uint64_t>(refs+at);
            uint64_t found=0;
            int kind=0;
            for(;kind<25;++kind)if((found=program.call(0x28a7760,{base+kManagers[kind],id})))break;
            ++r.total;
            if(!found) {++r.missing;continue;}
            if(Rd<uint8_t>(found)==kLoaded) {++r.loaded;continue;}
            if(kind==kSoundBank) {++r.soundBanks;continue;}
            ++r.pending;
            char d[96];
            std::snprintf(d,sizeof d," [%016llx kind %d state %u flags %04x]",(unsigned long long)id,kind,Rd<uint8_t>(found),
                          Rd<uint16_t>(found+2));
            r.detail+=d;
        }
    }
    return r;
}
}  // namespace

uint64_t Msm2LoadHeroBody(Msm2Program& program,Msm2Hero hero) {
    const uint64_t base=program.moduleBase();
    const char* path=kBody[hero==Msm2Hero::Peter?0:1];
    // 2960f80(manager, path, consumer, parent, origin, policy) -> 3075160 path identity, 2961000
    const uint64_t record=program.call(0x2960f80,{base+kActorManager,uint64_t(uintptr_t(path)),0,0,uint64_t(uintptr_t(kOrigin)),0});
    if(!record)throw std::runtime_error(std::string("MSM2 hero load: no Actor record for ")+path);
    // the engine frame's asset steps (2af6620: 295ea30(0) at 2af6884, 295f010 at 2af6c43)
    std::string last;
    const auto start=std::chrono::steady_clock::now();
    for(int frame=0;std::chrono::steady_clock::now()-start<kTimeLimit;++frame) {
        uint8_t state;std::memcpy(&state,reinterpret_cast<const void*>(record),1);
        if(state==kLoaded) {
            const ReferenceStates r=References(program,record);
            char line[256];
            std::snprintf(line,sizeof line,"references %d, loaded %d, pending %d, without a record %d, sound banks waiting "
                          "for the sound engine %d",r.total,r.loaded,r.pending,r.missing,r.soundBanks);
            if(line+r.detail!=last)
                std::fprintf(stderr,"MSM2 hero BODY %s loaded, frame %d, %.1f s (admission %u): %s%s\n",path,frame,
                             std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count(),
                             Rd<uint8_t>(base+kAdmission),line,r.detail.c_str());
            last=line+r.detail;
            if(r.loaded+r.soundBanks==r.total)return record;
        }
        if(state==kFailed)throw std::runtime_error(std::string("MSM2 hero load: ")+path+" failed");
        program.call(0x295ea30,{0});
        program.call(0x295f010);
    }
    throw std::runtime_error(std::string("MSM2 hero load: ")+path+" not loaded after "+
                             std::to_string(std::chrono::seconds(kTimeLimit).count())+" s of asset frames");
}
}  // namespace tse
