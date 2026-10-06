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
constexpr uint32_t kGameplay=4;  // ModeGameplay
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
    constexpr auto kTimeLimit=std::chrono::minutes(3);  // the loads run on the IO and job threads in real time
    Msm2SkipMovies(program);
    const auto start=std::chrono::steady_clock::now();
    bool continued=false;
    int32_t mode=-2;
    while(std::chrono::steady_clock::now()-start<kTimeLimit) {
        beforeFrame(frame);
        if(!Msm2EngineFrame(program))throw std::runtime_error("MSM2 hero: the application quit at frame "+std::to_string(frame));
        if(Msm2GameMode(program)!=mode) {mode=Msm2GameMode(program);std::fprintf(stderr,"MSM2 game mode %d at frame %ld\n",mode,frame);}
        if(continued&&mode==int32_t(kGameplay))
            if(const uint64_t hero=Msm2HeroActor(program)) {++frame;return hero;}
        if(!continued&&Msm2Continue(program)) {continued=true;std::fprintf(stderr,"MSM2 Continue at frame %ld\n",frame);}
        ++frame;
    }
    throw std::runtime_error("MSM2 hero: no gameplay after Continue within 3 minutes ("+std::to_string(frame)+" frames)");
}

void Msm2ReportHero(Msm2Program& program,uint64_t actor,long frame) {
    const uint64_t m=Rd<uint64_t>(actor);
    std::fprintf(stderr,"[hero] frame %ld game frame %d position %.3f %.3f %.3f\n",frame,Rd<int32_t>(program.moduleBase()+0xc10e708),
                 Rd<float>(m+0x30),Rd<float>(m+0x34),Rd<float>(m+0x38));
}
}  // namespace tse
