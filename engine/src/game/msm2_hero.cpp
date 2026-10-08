#include "msm2_hero.h"
#include "msm2_program.h"
#include "msm2_engine_init.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>

namespace tse {
namespace {
template<class T> T Rd(uint64_t p) {T v;std::memcpy(&v,reinterpret_cast<const void*>(p),sizeof v);return v;}
constexpr uint32_t kActors=0xc0bec50,kActorCount=0xc0bec6c,kHeroPointerCache=0xb1f26d0;
constexpr uint32_t kLoading=3,kGameplay=4;  // ModeLoading, ModeGameplay
}  // namespace

uint64_t Msm2HeroActor(Msm2Program& program) {
    const uint64_t base=program.moduleBase(),actors=Rd<uint64_t>(base+kActors);
    const uint32_t count=Rd<uint32_t>(base+kActorCount);
    uint64_t hero=0;
    for(uint32_t i=0;i<count;++i) {
        const uint64_t actor=actors+uint64_t(i)*0xc0;
        if(!Rd<uint16_t>(actor+8))continue;
        // 0xf230a0's lookup: the component table +0x80 when the actor has a component index (+0x88), else +0x58
        const uint64_t cache=Rd<uint16_t>(actor+0x88)?program.call(0x29bd860,{actor+0x80,base+kHeroPointerCache})
                                                      :program.call(0x29bea20,{actor+0x58,base+kHeroPointerCache});
        if(!cache)continue;
        if(hero)throw std::runtime_error("MSM2 hero: two Actors with a HeroPointerCache");
        hero=actor;
    }
    return hero;
}

uint64_t Msm2FramesToHero(Msm2Program& program,const std::function<void(long)>& beforeFrame,long& frame) {
    // the loads run on the IO and job threads in real time: the title's lobby world and then the save's world
    constexpr auto kTimeLimit=std::chrono::minutes(10);
    Msm2SkipMovies(program);
    const auto start=std::chrono::steady_clock::now();
    bool continued=false,reloading=false;  // Continue issued; the save's Loading mode seen after it
    int32_t mode=-2;
    while(std::chrono::steady_clock::now()-start<kTimeLimit) {
        beforeFrame(frame);
        if(!Msm2EngineFrame(program))throw std::runtime_error("MSM2 hero: the application quit at frame "+std::to_string(frame));
        if(Msm2GameMode(program)!=mode) {mode=Msm2GameMode(program);std::fprintf(stderr,"MSM2 game mode %d at frame %ld\n",mode,frame);}
        {static std::string prev;std::string cur;char h[3];  /*DEBUG*/
         for(int k=0;k<64;++k) {std::snprintf(h,3,"%02x",Rd<uint8_t>(program.moduleBase()+0xb69b778+k));cur+=h;}
         if(continued&&frame%300==0) {
             const uint64_t b=program.moduleBase();const uint64_t flow=Rd<uint64_t>(b+0xc21d330);
             const uint64_t actor=program.call(0x345d160,{});
             std::fprintf(stderr,"[dbg2] frame %ld flow %d actor %llx 62f0 %u want %u 6278 %d 430630 %d 6338 %u vf30-or %u\n",frame,
                 flow?Rd<int32_t>(flow+0x10):-1,(unsigned long long)actor,actor?Rd<uint16_t>(actor+0x62f0):0,Rd<uint16_t>(b+0xb26b150+0x43063c),
                 actor?Rd<int32_t>(actor+0x6278):0,Rd<int32_t>(b+0xb26b150+0x430630),actor?Rd<uint8_t>(actor+0x6338):0,actor?uint32_t(program.call(0x345d700,{actor})&0xff):0);
         }
         if(cur!=prev) {std::fprintf(stderr,"[dbg] frame %ld state %s pending %d\n",frame,cur.c_str(),Rd<int32_t>(program.moduleBase()+0xb6c2a08+0x32d8));prev=cur;}}
        if(continued&&mode==int32_t(kLoading))reloading=true;
        // Gameplay of the save's world (the title screen's lobby world is Gameplay too, with its own hero Actors)
        if(reloading&&mode==int32_t(kGameplay))
            if(const uint64_t hero=Msm2HeroActor(program)) {++frame;return hero;}
        if(!continued&&Msm2Continue(program)) {continued=true;std::fprintf(stderr,"MSM2 Continue at frame %ld\n",frame);}
        ++frame;
    }
    throw std::runtime_error("MSM2 hero: no gameplay of the save after Continue within 10 minutes ("+std::to_string(frame)+" frames)");
}

void Msm2ReportHero(Msm2Program& program,uint64_t actor,long frame) {
    const uint64_t m=Rd<uint64_t>(actor);
    std::fprintf(stderr,"[hero] frame %ld game frame %d position %.3f %.3f %.3f\n",frame,Rd<int32_t>(program.moduleBase()+0xc10e708),
                 Rd<float>(m+0x30),Rd<float>(m+0x34),Rd<float>(m+0x38));
}
}  // namespace tse
