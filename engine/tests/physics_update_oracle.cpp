// Native 1080dd0 vs runtime boundary. Solver/flush/deferred/completion are controlled services on both
// sides; this checks orchestration and persistent writes, not those services' physics algorithms.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/physics_update.h"
#include "tse/simd.h"

namespace {
uint64_t imageBase;
template<class T> T read(uint64_t p) { T v; std::memcpy(&v, reinterpret_cast<void*>(p), sizeof v); return v; }
template<class T> void write(uint64_t p, T v) { std::memcpy(reinterpret_cast<void*>(p), &v, sizeof v); }
constexpr std::array<uint32_t,6> jobs{0x4ef09b8,0x4ef09c8,0x4ef09d4,0x4ef09dc,0x4ef09e4,0x4ef09f0};
constexpr uint32_t bodyCount=0x481fac8, peak=0x44733e4;
struct State {
    std::array<uint8_t,0x968> sim;
    std::array<uint8_t,0x1d0> level;
    std::array<uint64_t,6> jobs;
    uint32_t bodies, high;
    bool operator==(const State&) const = default;
} state;
struct Event {
    uint64_t kind, object, target;
    uint32_t dt, last, bodies, high;
    uint8_t busy, level;
    bool operator==(const Event&) const = default;
};
std::vector<Event> events;
uint64_t sim() { return reinterpret_cast<uint64_t>(state.sim.data()); }
uint64_t level() { return reinterpret_cast<uint64_t>(state.level.data()); }
void observe(uint64_t kind,uint64_t object,uint64_t target=0,float dt=0,uint32_t last=0) {
    uint32_t bits;std::memcpy(&bits,&dt,4);
    events.push_back({kind,object,target,bits,last,read<uint32_t>(imageBase+bodyCount),
                      read<uint32_t>(imageBase+peak),state.sim[0x85d],state.level[0x110]});
    // Deliberate service writes test that later operations see the same live state. They are not a solver.
    ++state.sim[0x900+kind]; ++state.level[0x120+kind];
    write(imageBase+bodyCount,static_cast<uint32_t>(kind+71));
}
void __attribute__((ms_abi)) step(uint64_t s,float dt,uint32_t last) { observe(0,s,0,dt,last); }
void __attribute__((ms_abi)) flush(uint64_t l) { observe(1,l); }
void __attribute__((ms_abi)) drain(uint64_t s) { observe(2,s); }
void __attribute__((ms_abi)) completed(uint64_t context) { observe(3,context,reinterpret_cast<uint64_t>(&completed)); }
void patch(uint32_t rva,uint64_t target) {
    auto p=reinterpret_cast<uint8_t*>(imageBase+rva);
    p[0]=0x48;p[1]=0xb8;std::memcpy(p+2,&target,8);p[10]=0xff;p[11]=0xe0;
}
void jump(uint32_t from,uint32_t to) {
    write(imageBase+from,uint8_t(0xe9));write(imageBase+from+1,int32_t(to-from-5));
}
std::array<uint8_t,0x188> setting;
uint64_t __attribute__((ms_abi)) querySetting(uint64_t) { return reinterpret_cast<uint64_t>(setting.data()); }
uint32_t __attribute__((ms_abi)) frameQuery() { return 0; }
bool slicePolicy() {
    // Run the original selection instructions with the setting query as an input boundary.
    // Bypass only that query's TLS static-initialization guard, and return through the native
    // epilogue immediately after the selection. No slice-policy instruction is replaced.
    patch(0x7c70e0,reinterpret_cast<uint64_t>(&frameQuery));
    patch(0x4b9000,reinterpret_cast<uint64_t>(&querySetting));
    jump(0x1049773,0x1049798);
    jump(0x10497ef,0x1049a08);
    using Fn=void(__attribute__((ms_abi)) *)();
    auto original=reinterpret_cast<Fn>(imageBase+0x1049720);
    std::mt19937_64 rng(0x1049720);
    constexpr std::array<uint32_t,18> edge{0,0x80000000,1,0x807fffff,0x800000,0x3c888888,0x3c888889,
        0x3c88888a,0x3d088888,0x3d088889,0x3d08888a,0x7f800000,0xff800000,0x7fc00001,0xffc00001,
        0x7f800001,0xff800001,0x3f800000};
    unsigned prior=simd::getcsr();uint64_t checks=0,single=0;
    for(unsigned mode:{0x1f80u,0x9f80u})for(unsigned i=0;i<200000;++i) {
        const uint32_t stepBits=i%2?uint32_t(rng()):edge[(i/2)%edge.size()];
        const uint32_t rawBits=i%2?uint32_t(rng()):edge[(i/(2*edge.size()))%edge.size()];
        float stepDt,rawDt;std::memcpy(&stepDt,&stepBits,4);std::memcpy(&rawDt,&rawBits,4);
        const uint8_t coarse=i%3?0:uint8_t(i%255+1),config=i%5?0:uint8_t(i%255+1),inhibit=i%7?0:uint8_t(i%255+1);
        setting[0x184]=config;
        write(imageBase+0x2e97274,stepBits);write(imageBase+0x2e97234,rawBits);
        write(imageBase+0x44696b7,coarse);write(imageBase+0x44696b6,inhibit);
        simd::setcsr(mode);original();
        const uint32_t expectedCount=read<uint32_t>(imageBase+0x28d4b60),expectedDt=read<uint32_t>(imageBase+0x2e97420);
        const uint8_t expectedInhibit=read<uint8_t>(imageBase+0x44696b6);
        simd::setcsr(mode);
        auto plan=tse::physics::physicsSlices(stepDt,rawDt,coarse,config,inhibit);
        uint32_t actualDt;std::memcpy(&actualDt,&plan.dt,4);
        if(plan.count!=expectedCount||actualDt!=expectedDt||plan.inhibitSingleSlice!=expectedInhibit) {
            std::printf("slice policy mode%x case%u step%x raw%x count%u/%u dt%x/%x inhibit%u/%u FAIL\n",
                mode,i,stepBits,rawBits,plan.count,expectedCount,actualDt,expectedDt,plan.inhibitSingleSlice,expectedInhibit);
            simd::setcsr(prior);return false;
        }
        checks+=3;single+=plan.count==1;
    }
    simd::setcsr(prior);
    std::printf("slice policy:400000 cases/%llu checks/%llu single slices/0 mismatches PASS (native query/init boundary controlled)\n",
                (unsigned long long)checks,(unsigned long long)single);
    return true;
}
void install(const State& s) {
    state=s;
    for(size_t i=0;i<jobs.size();++i)write(imageBase+jobs[i],s.jobs[i]);
    write(imageBase+bodyCount,s.bodies);write(imageBase+peak,s.high);
    events.clear();
}
State snapshot() {
    for(size_t i=0;i<jobs.size();++i)state.jobs[i]=read<uint64_t>(imageBase+jobs[i]);
    state.bodies=read<uint32_t>(imageBase+bodyCount);state.high=read<uint32_t>(imageBase+peak);
    return state;
}
struct Services : tse::physics::UpdateServices {
    uint64_t entryRsp;unsigned stackChecks=0;
    void stack(uint64_t rsp,uint32_t ret) {
        if(rsp!=entryRsp-0x50 || read<uint64_t>(rsp)!=imageBase+ret)std::abort();
        ++stackChecks;
    }
    void step(uint64_t rsp,uint64_t s,float dt,uint32_t last) override {
        stack(rsp,0x1080ea3);::step(s,dt,last);
    }
    void flushLevel(uint64_t rsp,uint64_t l) override { stack(rsp,0x1080eac);flush(l); }
    void postStepPass(uint64_t rsp,uint64_t s) override { stack(rsp,0x1080f00);drain(s); }
    void completed(uint64_t rsp,uint64_t context,uint64_t target) override {
        stack(rsp,0x1080f14);observe(3,context,target);
    }
};
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t p) { return p-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t,uint64_t) { std::abort(); }
[[noreturn]] void liftUnreached(uint64_t) { std::abort(); }

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    auto image=pe::map(argv[1]);imageBase=image.base;
    patch(0x1080ae0,reinterpret_cast<uint64_t>(&step));
    patch(0x1ec8f30,reinterpret_cast<uint64_t>(&flush));
    patch(0x107d630,reinterpret_cast<uint64_t>(&drain));
    using Fn=void(__attribute__((ms_abi)) *)(uint64_t,float,uint32_t);
    auto original=reinterpret_cast<Fn>(image.va(0x1080dd0));
    alignas(16) std::array<uint8_t,0x10000> stack{};
    Services services;services.entryRsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x1000+8);
    std::mt19937_64 rng(0x1080dd0);
    std::array<uint32_t,32> counts;
    std::array<uint64_t,32> pointers;
    uint64_t checks=0,frames=0;
    for(unsigned i=0;i<50000;++i) {
        for(auto& b:state.sim)b=uint8_t(rng());
        for(auto& b:state.level)b=uint8_t(rng());
        write(sim()+8,level());write(sim()+0x8b0,reinterpret_cast<uint64_t>(&completed));
        write(imageBase+0x4ef0468,level());
        // Empty, negative, odd/even lists, null entries, unsigned maxima.
        int32_t n=int32_t(i%35)-2;
        for(size_t j=0;j<counts.size();++j) {
            counts[j]=uint32_t(rng());pointers[j]=(i+j)%3?reinterpret_cast<uint64_t>(&counts[j]):0;
        }
        write(imageBase+0x44733e0,n);
        write(imageBase+0x4469f58,reinterpret_cast<uint64_t>(pointers.data()));
        write(imageBase+0x4469f32,uint8_t(i%3?i%255+1:0));
        for(auto& j:state.jobs) {
            j=rng();
            if(rng()%2)j&=0xffffffff00000000ull;
            if(rng()%2)j&=0xffffff00ffffffffull;
        }
        state.bodies=uint32_t(rng());state.high=uint32_t(rng());
        State retained=state;
        // Each next frame starts with this port's output, including service writes.
        for(unsigned f=0;f<4;++f) {
            const uint32_t bits=uint32_t(rng()),last=uint32_t(rng());float dt;std::memcpy(&dt,&bits,4);
            install(retained);original(sim(),dt,last);
            const State expected=snapshot();const auto expectedEvents=events;
            install(retained);tse::physics::simulatorUpdate(services.entryRsp,sim(),dt,last,services);
            const State actual=snapshot();
            if(actual!=expected || events!=expectedEvents) {
                std::printf("physics update case%u frame%u state=%d events=%d FAIL\n",i,f,actual==expected,events==expectedEvents);
                return 1;
            }
            checks+=2;++frames;retained=actual;
        }
    }
    std::printf("physics update: 50000 retained chains/%llu frames/%llu state+order checks/%u stack checks/0 mismatches PASS (controlled services)\n",
                (unsigned long long)frames,(unsigned long long)checks,services.stackChecks);
    return slicePolicy()?0:1;
}
