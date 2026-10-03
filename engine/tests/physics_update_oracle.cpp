// Native 1080dd0 vs runtime boundary. Solver/flush/deferred/completion are controlled services on both
// sides; this checks orchestration and persistent writes, not those services' physics algorithms.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/physics_update.h"
#include "tse/physics_runtime.h"
#include "tse/native_teb.h"
#include "tse/simd.h"

namespace {
uint64_t imageBase;
std::array<uint8_t,0x60> callerTeb{},guestTeb{};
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
struct SliceEvent {
    uint64_t kind, object, target;
    uint32_t dt;
    uint8_t final, active;
    bool operator==(const SliceEvent&) const = default;
};
std::vector<SliceEvent> sliceEvents;
uint8_t optionalMutation;
void sliceObserve(uint64_t kind,uint64_t object=0,uint64_t target=0,float dt=0,uint8_t final=0) {
    uint32_t bits;std::memcpy(&bits,&dt,4);
    sliceEvents.push_back({kind,object,target,bits,final,read<uint8_t>(imageBase+0x446971f)});
    ++state.sim[0x910+kind];
    if(kind==3)write(imageBase+0x28efec8,optionalMutation); // test gate after actual callbacks
}
void __attribute__((ms_abi)) sliceUpdate(uint64_t s,float dt,uint32_t final) {
    sliceObserve(0,s,reinterpret_cast<uint64_t>(&sliceUpdate),dt,uint8_t(final));
}
void __attribute__((ms_abi)) sliceAfter() { sliceObserve(1); }
void __attribute__((ms_abi)) sliceFragments(uint64_t manager,float dt) { sliceObserve(2,manager,0,dt); }
void __attribute__((ms_abi)) sliceFinish(uint64_t s,float dt) { sliceObserve(3,s,0,dt); }
void __attribute__((ms_abi)) sliceOptional() { sliceObserve(4); }
struct SliceHost : tse::physics::SliceServices, tse::physics::PhysicsServices {
    uint64_t entryRsp;uint64_t checks=0;
    void stack(uint64_t rsp,uint32_t ret) {
        if(rsp!=entryRsp-0x40||read<uint64_t>(rsp)!=imageBase+ret)std::abort();
        ++checks;
    }
    void update(uint64_t rsp,uint64_t target,uint64_t s,float dt,uint8_t final) override {
        stack(rsp,0x1049ad4);sliceObserve(0,s,target,dt,final);
    }
    void afterUpdate(uint64_t rsp) override { stack(rsp,0x1049ae0);sliceAfter(); }
    void fragments(uint64_t rsp,uint64_t manager,float dt) override {
        stack(rsp,0x1049aef);sliceFragments(manager,dt);
    }
    void finishSimulator(uint64_t rsp,uint64_t s,float dt) override {
        stack(rsp,0x1049afe);sliceFinish(s,dt);
    }
    void optionalPass(uint64_t rsp) override {
        if(rsp!=entryRsp)std::abort();++checks;sliceOptional();
    }
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t,uint64_t c,uint64_t,
                  std::array<uint32_t,3> x) override {
        if(tse::nativeTeb()!=guestTeb.data())std::abort();
        if(target==reinterpret_cast<uint64_t>(&sliceUpdate))update(rsp,target,a,std::bit_cast<float>(x[1]),uint8_t(c));
        else switch(target-imageBase) {
        case 0x104acd0:afterUpdate(rsp);break;
        case 0x1003f60:fragments(rsp,a,std::bit_cast<float>(x[1]));break;
        case 0x1079b90:finishSimulator(rsp,a,std::bit_cast<float>(x[1]));break;
        case 0x13bf4f0:optionalPass(rsp);break;
        default:std::abort();
        }
        return 0;
    }
};
bool sliceBoundary(uint64_t rsp) {
    patch(0x104acd0,reinterpret_cast<uint64_t>(&sliceAfter));
    patch(0x1003f60,reinterpret_cast<uint64_t>(&sliceFragments));
    patch(0x1079b90,reinterpret_cast<uint64_t>(&sliceFinish));
    patch(0x13bf4f0,reinterpret_cast<uint64_t>(&sliceOptional));
    std::array<uint64_t,2> vtable{0,reinterpret_cast<uint64_t>(&sliceUpdate)};
    write(sim(),reinterpret_cast<uint64_t>(vtable.data()));
    write(imageBase+0x44696c0,sim());write(imageBase+0x4454660,level());
    using Fn=void(__attribute__((ms_abi)) *)(float,uint32_t);
    auto original=reinterpret_cast<Fn>(imageBase+0x1049a80);
    SliceHost services;services.entryRsp=rsp;
    tse::physics::NativePhysicsServices runtime(reinterpret_cast<uint64_t>(guestTeb.data()),services);
    std::mt19937_64 rng(0x1049a80);uint64_t checks=0,optional=0;
    for(unsigned i=0;i<200000;++i) {
        uint32_t count=uint32_t(rng()),slice=i%3?uint32_t(rng()):count-1,bits=uint32_t(rng());
        write(imageBase+0x28d4b60,count);
        for(unsigned k=0;k<3;++k) {
            uint32_t addr=std::array<uint32_t,3>{0x446971e,0x28d4b64,0x44556b4}[k];
            write(imageBase+addr,uint8_t(i&(1<<k)?rng()%255+1:0));
        }
        const uint8_t flag=uint8_t(rng()),beforeGate=uint8_t(rng());
        write(imageBase+0x4728790,uint8_t(i&8?rng()%255+1:0));
        optionalMutation=uint8_t(i&16?rng()%255+1:0);
        float dt;std::memcpy(&dt,&bits,4);
        const State before=state;
        write(imageBase+0x446971f,flag);write(imageBase+0x28efec8,beforeGate);sliceEvents.clear();
        original(dt,slice);
        const State expected=state;const auto expectedEvents=sliceEvents;
        const uint8_t expectedFlag=read<uint8_t>(imageBase+0x446971f);
        state=before;write(imageBase+0x446971f,flag);write(imageBase+0x28efec8,beforeGate);sliceEvents.clear();
        if(i&1)runtime.call(rsp,imageBase+0x1049a80,0,slice,0,0,{bits,0,0});
        else tse::physics::simulationSlice(rsp,dt,slice,services);
        if(tse::nativeTeb()!=callerTeb.data())std::abort();
        if(state!=expected||sliceEvents!=expectedEvents||read<uint8_t>(imageBase+0x446971f)!=expectedFlag) {
            std::printf("simulation slice case%u FAIL\n",i);return false;
        }
        checks+=3;optional+=sliceEvents.size()==5;
    }
    std::printf("simulation slice:200000 cases/%llu checks/%llu stack checks/%llu optional tails/0 mismatches PASS (controlled services)\n",
        (unsigned long long)checks,(unsigned long long)services.checks,(unsigned long long)optional);
    return true;
}
// Original completion1828060 keeps pruning, sort and grouping intact. Only the downstream
// explosion response, submission and release bodies are controlled on both sides.
struct CompletionEvent {
    uint64_t kind,object,offset;
    uint32_t count,used;
    uint16_t capacity;
    uint8_t owned,active;
    std::array<uint8_t,1024> entries;
    bool operator==(const CompletionEvent&) const = default;
};
std::vector<CompletionEvent> completionEvents;
unsigned completionMode;
void completionObserve(uint64_t kind,uint64_t object,uint64_t records,uint32_t count,uint64_t batch) {
    CompletionEvent e{};
    e.kind=kind;e.object=object;e.offset=records?records-(imageBase+0x47ca660):0;e.count=count;
    e.capacity=read<uint16_t>(batch);e.owned=read<uint8_t>(batch+2);e.used=read<uint32_t>(batch+4);
    e.active=read<uint8_t>(imageBase+0x47cbd14);
    std::memcpy(e.entries.data(),reinterpret_cast<void*>(read<uint64_t>(batch+8)),e.entries.size());
    completionEvents.push_back(e);
    if(kind==0) {
        // A controlled reaction mutates the same native batch for later groups and submission.
        write(batch+4,uint32_t((e.used+1)%5));write(batch+2,uint8_t(completionMode&1));
        auto storage=read<uint64_t>(batch+8);
        write(storage+(object%16)*64,uint64_t(object^count));
        write(imageBase+0x47cbd64,read<uint32_t>(imageBase+0x47cbd64)+count);
    }
}
void __attribute__((ms_abi)) processGroup(uint64_t object,uint64_t records,uint32_t count,uint64_t batch) {
    completionObserve(0,object,records,count,batch);
}
void __attribute__((ms_abi)) submitBatch(uint64_t manager,uint64_t batch) {
    completionObserve(1,manager,0,0,batch);
}
void __attribute__((ms_abi)) releaseBatch(uint64_t batch) { completionObserve(2,0,0,0,batch); }
struct CompletionHost : tse::physics::CompletionServices, tse::physics::PhysicsServices {
    uint64_t entryRsp,checks=0;
    void stack(uint64_t rsp,uint32_t a,uint32_t b=0) {
        const uint64_t ret=read<uint64_t>(rsp);
        if(rsp!=entryRsp-0x460||(ret!=imageBase+a&&(!b||ret!=imageBase+b)))std::abort();
        ++checks;
    }
    void processGroup(uint64_t rsp,uint64_t object,uint64_t records,uint32_t count,uint64_t batch) override {
        stack(rsp,0x18283f1,0x1828483);::processGroup(object,records,count,batch);
    }
    void submit(uint64_t rsp,uint64_t manager,uint64_t batch) override {
        stack(rsp,0x182840a);submitBatch(manager,batch);
    }
    void release(uint64_t rsp,uint64_t batch) override { stack(rsp,0x182841b);releaseBatch(batch); }
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t b,uint64_t c,uint64_t d,
                  std::array<uint32_t,3>) override {
        if(tse::nativeTeb()!=guestTeb.data())std::abort();
        switch(target-imageBase) {
        case 0x1828490:processGroup(rsp,a,b,uint32_t(c),d);break;
        case 0x1053e30:submit(rsp,a,b);break;
        case 0xe8710:release(rsp,a);break;
        default:std::abort();
        }
        return 0;
    }
};
bool completionBoundary(uint64_t rsp) {
    patch(0x1828490,reinterpret_cast<uint64_t>(&processGroup));
    patch(0x1053e30,reinterpret_cast<uint64_t>(&submitBatch));
    patch(0xe8710,reinterpret_cast<uint64_t>(&releaseBatch));
    using Fn=void(__attribute__((ms_abi)) *)();
    auto original=reinterpret_cast<Fn>(imageBase+0x1828060);
    constexpr uint32_t start=0x47ca660,size=0x1710;
    using Bytes=std::array<uint8_t,size>;
    auto snapshot=[] {Bytes b;std::memcpy(b.data(),reinterpret_cast<void*>(imageBase+start),size);return b;};
    auto restore=[](const Bytes& b) {std::memcpy(reinterpret_cast<void*>(imageBase+start),b.data(),size);};
    std::array<uint16_t,256> generations;
    std::array<uint8_t,256*48> entries;
    write(imageBase+0x4ef0468,level());
    write(level()+0x58,reinterpret_cast<uint64_t>(generations.data()));
    write(level()+0x50,reinterpret_cast<uint64_t>(entries.data()));
    CompletionHost services;services.entryRsp=rsp;
    tse::physics::NativePhysicsServices runtime(reinterpret_cast<uint64_t>(guestTeb.data()),services);
    const uint64_t callback=imageBase+0x1828060;
    std::mt19937_64 rng(0x1828060);uint64_t checks=0,groups=0,submits=0,releases=0;
    for(unsigned i=0;i<25000;++i) {
        Bytes seed;for(auto& b:seed)b=uint8_t(rng());restore(seed);
        for(auto& g:generations)g=uint16_t(rng());
        for(auto& b:entries)b=uint8_t(rng());
        const int n=int(i%259)-2;
        write(imageBase+0x47cb660,n);write(imageBase+0x47cbd60,int32_t(i%21)-2);
        write(imageBase+0x28d4b5c,uint32_t(i%2));completionMode=i;
        for(unsigned j=0;j<18;++j) {
            uint32_t index=rng()%256;
            uint16_t generation=j%3?generations[index]:uint16_t(rng());
            write(imageBase+0x47cbd18+j*4,index|(uint32_t(generation)<<16));
        }
        for(int j=0;j<n;++j) {
            // Duplicates, sorted/reversed keys, high-bit keys, insertion and partition sort paths.
            uint64_t key=i%4==0?uint64_t(j):i%4==1?uint64_t(n-j):rng()%(i%4==2?7:256);
            if(i&8)key|=0x8000000000000000ull;
            write(imageBase+start+j*16,key);write(imageBase+start+j*16+8,rng());
        }
        for(unsigned frame=0;frame<2;++frame) {
            // The second call uses the first call's retained globals, including its emptied list.
            const Bytes before=snapshot();completionEvents.clear();original();
            const Bytes expected=snapshot();const auto expectedEvents=completionEvents;
            restore(before);completionEvents.clear();
            if(i&1)runtime.call(rsp,imageBase+0x33e80,reinterpret_cast<uint64_t>(&callback));
            else tse::physics::collisionCompletion(rsp,services);
            if(tse::nativeTeb()!=callerTeb.data())std::abort();
            if(snapshot()!=expected||completionEvents!=expectedEvents) {
                std::printf("completion case%u frame%u state%d events%d FAIL\n",i,frame,snapshot()==expected,completionEvents==expectedEvents);
                return false;
            }
            for(const auto& e:completionEvents) {groups+=e.kind==0;submits+=e.kind==1;releases+=e.kind==2;}
            checks+=2;
        }
    }
    std::printf("explosion completion:50000 calls/%llu checks/%llu stack checks/%llu groups/%llu submits/%llu releases/0 mismatches PASS (reaction services controlled)\n",
        (unsigned long long)checks,(unsigned long long)services.checks,(unsigned long long)groups,
        (unsigned long long)submits,(unsigned long long)releases);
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
struct Services : tse::physics::UpdateServices, tse::physics::PhysicsServices {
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
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t a,uint64_t,uint64_t c,uint64_t,
                  std::array<uint32_t,3> x) override {
        if(tse::nativeTeb()!=guestTeb.data())std::abort();
        if(target==reinterpret_cast<uint64_t>(&::completed))completed(rsp,a,target);
        else switch(target-imageBase) {
        case 0x1080ae0:step(rsp,a,std::bit_cast<float>(x[1]),uint32_t(c));break;
        case 0x1ec8f30:flushLevel(rsp,a);break;
        case 0x107d630:postStepPass(rsp,a);break;
        default:std::abort();
        }
        return 0;
    }
};
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t p) { return p-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t,uint64_t) { std::abort(); }
[[noreturn]] void liftUnreached(uint64_t) { std::abort(); }

int main(int argc,char** argv) {
    if(argc!=2)return 2;
    tse::NativeTebScope thread(callerTeb.data());
    auto image=pe::map(argv[1]);imageBase=image.base;
    patch(0x1080ae0,reinterpret_cast<uint64_t>(&step));
    patch(0x1ec8f30,reinterpret_cast<uint64_t>(&flush));
    patch(0x107d630,reinterpret_cast<uint64_t>(&drain));
    using Fn=void(__attribute__((ms_abi)) *)(uint64_t,float,uint32_t);
    auto original=reinterpret_cast<Fn>(image.va(0x1080dd0));
    alignas(16) std::array<uint8_t,0x10000> stack{};
    Services services;services.entryRsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x1000+8);
    tse::physics::NativePhysicsServices runtime(reinterpret_cast<uint64_t>(guestTeb.data()),services);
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
            install(retained);
            if(i&1)runtime.call(services.entryRsp,imageBase+0x1080dd0,sim(),0,last,0,{0,bits,0});
            else tse::physics::simulatorUpdate(services.entryRsp,sim(),dt,last,services);
            if(tse::nativeTeb()!=callerTeb.data())std::abort();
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
    return slicePolicy()&&sliceBoundary(services.entryRsp)&&completionBoundary(services.entryRsp)?0:1;
}
