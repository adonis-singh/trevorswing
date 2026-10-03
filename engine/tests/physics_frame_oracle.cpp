// Full native CPhysics1049720 frame with controlled external services; no policy/ordering patches.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include "../../tests/math/pe.h"
#include "tse/physics_update.h"
#include "tse/simd.h"
namespace {
uint64_t base;
template<class T> T rd(uint64_t p) { T v;std::memcpy(&v,reinterpret_cast<void*>(p),sizeof v);return v; }
template<class T> void wr(uint64_t p,T v) {std::memcpy(reinterpret_cast<void*>(p),&v,sizeof v);}
template<class T> uint64_t ptr(T& v) {return reinterpret_cast<uint64_t>(&v);}
uint32_t bits(float f) {return std::bit_cast<uint32_t>(f);}
constexpr std::array<uint32_t,12> globals{0x28d4b60,0x28d4b5c,0x4469718,0x446971e,0x44696b6,
    0x29caf38,0x2e97420,0x2e97274,0x3e31b2e,0x44696b7,0x3e80ec6,0x2e97234};
struct State {
    alignas(16) std::array<uint8_t,0x100> level;
    alignas(16) std::array<uint8_t,0x120> packet;
    alignas(16) std::array<uint8_t,0x40> view;
    std::array<uint32_t,globals.size()> words;
    uint32_t epoch;
    bool operator==(const State&) const = default;
} state;
alignas(16) std::array<uint8_t,0x60> teb;
alignas(16) std::array<uint8_t,0x640> tls;
std::array<uint64_t,4> slots;
std::array<uint8_t,0x188> config;
std::array<uint8_t,0x968> simulator;
std::array<uint64_t,2> player;
unsigned mode;
struct Event {
    uint32_t target;
    uint64_t a,b,c;
    uint32_t x0,x1,x2,current,count,iteration;
    uint8_t level,active;
    bool operator==(const Event&) const = default;
};
std::vector<Event> events;
State snapshot() {
    for(unsigned i=0;i<globals.size();++i)state.words[i]=rd<uint32_t>(base+globals[i]);
    state.epoch=rd<uint32_t>(ptr(tls)+0x634);return state;
}
void restore(const State& s) {
    state=s;
    for(unsigned i=0;i<globals.size();++i)wr(base+globals[i],s.words[i]);
    wr(ptr(tls)+0x634,s.epoch);events.clear();
}
uint64_t call(uint32_t r,uint64_t a=0,uint64_t b=0,uint64_t c=0,uint32_t x0=0,uint32_t x1=0,uint32_t x2=0) {
    events.push_back({r,a,b,c,x0,x1,x2,rd<uint32_t>(base+0x28d4b5c),rd<uint32_t>(base+0x28d4b60),
        rd<uint32_t>(base+0x4469718),state.level[0xc0],rd<uint8_t>(base+0x446971e)});
    // Deliberate service mutations exercise native rereads, not a substitute physics algorithm.
    if(r==0x140e660 && mode%4==0)wr(base+0x28d4b60,uint32_t(mode%8?3:0));
    if(r==0x1049a80)wr(base+0x446971e,uint8_t(17));
    if(r==0xfed690 && a==0x2000)wr(base+0x3e31b2e,uint8_t(mode&16));
    if(r==0x1049b30)wr(base+0x2e97274,rd<uint32_t>(base+0x2e97274)^0x80000000u);
    if(r==0x241a5bc)wr(a,int32_t(mode&32?7:-1));
    if(r==0x241a624) {wr(a,uint32_t(7));wr(ptr(tls)+0x634,uint32_t(7));}
    if(r==0x7c70e0)return mode%5;
    if(r==0x4b9000)return ptr(config);
    if(r==0x275c00)return mode&64?ptr(state.packet):0;
    return 0;
}
#define F0(N) uint64_t __attribute__((ms_abi)) f##N() {return call(0x##N);}
#define F1(N) uint64_t __attribute__((ms_abi)) f##N(uint64_t a) {return call(0x##N,a);}
#define F2(N) uint64_t __attribute__((ms_abi)) f##N(uint64_t a,uint64_t b) {return call(0x##N,a,b);}
#define F3(N) uint64_t __attribute__((ms_abi)) f##N(uint64_t a,uint64_t b,uint64_t c) {return call(0x##N,a,b,c);}
F0(7c70e0) F1(4b9000) F2(fed690) F2(140e660) F1(275c00) F3(1003730) F1(1ef6480)
F1(1c57930) F1(787720) F2(14075c0) F2(140e760) F1(241a5bc) F1(507630) F1(241a7cc) F1(241a624)
uint64_t __attribute__((ms_abi)) f1047ef0(float dt,uint32_t slice) {return call(0x1047ef0,0,slice,0,bits(dt));}
uint64_t __attribute__((ms_abi)) f1049a80(float dt,uint32_t slice) {return call(0x1049a80,0,slice,0,bits(dt));}
uint64_t __attribute__((ms_abi)) f1049b30(uint32_t slice,float dt) {return call(0x1049b30,slice,0,0,0,bits(dt));}
uint64_t __attribute__((ms_abi)) f140e5d0(uint64_t a,float dt,uint32_t c) {return call(0x140e5d0,a,0,c,0,bits(dt));}
uint64_t __attribute__((ms_abi)) f1003fd0(uint64_t a,float dt,uint32_t c) {return call(0x1003fd0,a,0,c,0,bits(dt));}
uint64_t __attribute__((ms_abi)) f14070c0(uint64_t a,uint64_t b,float dt) {return call(0x14070c0,a,b,0,0,0,bits(dt));}
void patch(uint32_t r,uint64_t target) {
    auto p=reinterpret_cast<uint8_t*>(base+r);p[0]=0x48;p[1]=0xb8;std::memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;
}
struct Host : tse::physics::FrameServices {
    uint64_t rsp,stackChecks=0;
    uint64_t call(uint64_t sp,uint64_t target,uint64_t a,uint64_t b,uint64_t c,uint32_t x0,uint32_t x1,uint32_t x2) override {
        uint32_t r=uint32_t(target-base);
        if(r==0x140e760) {if(sp!=rsp)std::abort();}
        else {
            const auto ret=rd<uint64_t>(sp)-base;
            // These are the original call sites' return slots, including the initializer branch.
            constexpr std::array<uint32_t,24> returns{0x1049737,0x10497a4,0x1049809,0x1049828,0x1049837,
                0x1049855,0x104985d,0x1049898,0x10498b0,0x10498c8,0x104990a,0x1049933,0x104994d,
                0x1049971,0x10499a3,0x10499b3,0x10499c4,0x10499e8,0x1049a41,0x1049a5a,0x1049a66,
                0x1049a72,0,0};
            bool found=false;for(auto v:returns)found|=v==ret;
            if(sp!=rsp-0x70||!found)std::abort();
        }
        ++stackChecks;return ::call(r,a,b,c,x0,x1,x2);
    }
};
}
uint64_t G(uint64_t r) {return base+r;}
uint64_t liftCode(uint64_t p) {return p-base;}
[[noreturn]] void liftBadTarget(uint64_t,uint64_t) {std::abort();}
[[noreturn]] void liftUnreached(uint64_t) {std::abort();}
int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto image=pe::map(argv[1]);base=image.base;
#define PATCH(N) patch(0x##N,reinterpret_cast<uint64_t>(&f##N));
    PATCH(7c70e0) PATCH(4b9000) PATCH(fed690) PATCH(140e660) PATCH(275c00) PATCH(1003730)
    PATCH(1ef6480) PATCH(1047ef0) PATCH(1049a80) PATCH(1049b30) PATCH(140e5d0) PATCH(1c57930)
    PATCH(1003fd0) PATCH(14070c0) PATCH(787720) PATCH(14075c0) PATCH(140e760)
    PATCH(241a5bc) PATCH(507630) PATCH(241a7cc) PATCH(241a624)
    slots.fill(ptr(tls));wr(ptr(teb)+0x58,ptr(slots));wr(base+0x2e97518,uint32_t(2));
    uint64_t oldGs=0;if(syscall(SYS_arch_prctl,ARCH_GET_GS,&oldGs)||syscall(SYS_arch_prctl,ARCH_SET_GS,ptr(teb)))return 2;
    struct RestoreGs {uint64_t gs;~RestoreGs(){syscall(SYS_arch_prctl,ARCH_SET_GS,gs);}} restoreGs{oldGs};
    wr(base+0x4ef0468,ptr(state.level));wr(base+0x4469f18,ptr(simulator));wr(ptr(simulator)+0x960,uint64_t(0x777));
    wr(base+0x44696f0,uint64_t(0x111));wr(base+0x44696c8,uint64_t(0x222));wr(base+0x4454660,uint64_t(0x333));
    wr(base+0x44696e8,ptr(state.view));wr(base+0x434a958,ptr(player));player[1]=0x444;
    // Index2e9829c overlaps the first slot of the containing object's storage header.
    // Use actual non-header slots for the controlled camera-buffer input.
    for(unsigned i=2;i<5;++i)wr(base+0x2e977e0+0xab8+i*8,ptr(state.packet));
    alignas(16) std::array<uint8_t,0x20000> stack{};Host host;host.rsp=ptr(stack)+stack.size()-0x1000+8;
    using Fn=void(__attribute__((ms_abi)) *)();auto original=reinterpret_cast<Fn>(base+0x1049720);
    std::mt19937_64 rng(0x1049720);uint64_t checks=0,frames=0,inits=0,slices=0,tails=0;
    for(unsigned i=0;i<30000;++i) {
        mode=i;for(auto& b:state.level)b=uint8_t(rng());for(auto& b:state.packet)b=uint8_t(rng());
        for(auto& b:state.view)b=uint8_t(rng());for(auto& w:state.words)w=uint32_t(rng());
        state.epoch=1;restore(state);
        wr(base+0x29caf38,int32_t(i%3==0?2:i%3==1?0:-1));
        wr(base+0x44696b7,uint8_t(i&1));wr(base+0x44696b6,uint8_t(i&2));wr(base+0x3e80ec6,uint8_t(i&4));
        wr(base+0x2e9829c,uint32_t(i%3+2));config[0x184]=uint8_t(i&8);
        wr(base+0x2e97274,i%2?uint32_t(rng()):bits(1.0f/30));
        wr(base+0x2e97234,i%2?uint32_t(rng()):bits(1.0f/120));
        for(unsigned frame=0;frame<3;++frame) {
            const State before=snapshot();events.clear();simd::setcsr(i&1?0x9f80:0x1f80);original();
            const State expected=snapshot();const auto expectedEvents=events;
            restore(before);simd::setcsr(i&1?0x9f80:0x1f80);tse::physics::physicsFrame(host.rsp,ptr(teb),host);
            if(snapshot()!=expected||events!=expectedEvents) {
                std::printf("frame case%u retained%u state%d events%d sizes%zu/%zu FAIL\n",i,frame,snapshot()==expected,events==expectedEvents,events.size(),expectedEvents.size());
                for(unsigned k=0;k<events.size()&&k<expectedEvents.size();++k)if(events[k]!=expectedEvents[k])std::printf(" event%u rva%x/%x a%llx/%llx b%llx/%llx c%llx/%llx x%x,%x,%x/%x,%x,%x\n",k,events[k].target,expectedEvents[k].target,(unsigned long long)events[k].a,(unsigned long long)expectedEvents[k].a,(unsigned long long)events[k].b,(unsigned long long)expectedEvents[k].b,(unsigned long long)events[k].c,(unsigned long long)expectedEvents[k].c,events[k].x0,events[k].x1,events[k].x2,expectedEvents[k].x0,expectedEvents[k].x1,expectedEvents[k].x2);
                return 1;
            }
            for(const auto& e:events){inits+=e.target==0x507630;slices+=e.target==0x1049a80;tails+=e.target==0x140e760;}
            ++frames;checks+=2;
        }
    }
    std::printf("physics frame:%llu retained frames/%llu checks/%llu stack checks/%llu config inits/%llu slices/%llu tails/0 differences PASS (external services controlled)\n",
        (unsigned long long)frames,(unsigned long long)checks,(unsigned long long)host.stackChecks,
        (unsigned long long)inits,(unsigned long long)slices,(unsigned long long)tails);
}
