// Native164b4b0 construction with actual33f90 reference registration and1e700f0 pool allocation.
// The controlled pool uses native layouts; the game constructor and all its callees remain unmodified.
#include "tse/vehicle_tasks.h"
#include "tse/vehicle_driving.h"
#include "tse/vehicle_boot.h"
#include "tse/traffic_boot.h"
#include "tse/native_teb.h"
#include "boot.h"
#include "../../tests/math/pe.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <optional>
#include <vector>
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

template<class T> void put(void* destination, T value) { std::memcpy(destination, &value, sizeof value); }
namespace { uint64_t imageBase,imageEnd; }
uint64_t G(uint64_t rva) { return imageBase + rva; }
uint64_t liftCode(uint64_t address) { return address - imageBase; }
[[noreturn]] void liftBadTarget(uint64_t site, uint64_t target) {
    std::fprintf(stderr, "entry untranslated target %llx at %llx\n",
                 (unsigned long long)target, (unsigned long long)site);
    std::exit(2);
}
[[noreturn]] void liftUnreached(uint64_t site) { liftBadTarget(site, site); }
#include "../src/core/lifted/runtime.h"

struct ReferenceState {
    alignas(16) std::array<uint8_t, 0x40> pool{};
    alignas(16) std::array<uint8_t, 0x200> nodes{};
    alignas(16) std::array<uint8_t, 0x30> vehicle{}, reference{};
    alignas(16) std::array<uint8_t, 0x220> resource{};
    alignas(16) std::array<uint8_t, 0x60> clip{};
    alignas(16) std::array<uint8_t, 0x30> clipParent{};
    alignas(16) std::array<uint8_t, 0x90> clipManager{};
    alignas(16) std::array<uint8_t, 0x80> auxiliary{};
    // The allocator is a required service: observe the actual pointer/references/vtable at its CALL.
    std::array<uint64_t, 5> heapObservation{};
    bool operator==(const ReferenceState&) const = default;
};
namespace { ReferenceState* auxiliaryHeapState; }
uint64_t __attribute__((ms_abi)) auxiliaryHeapFree(void* allocation) {
    auto* bytes = static_cast<uint8_t*>(allocation);
    auto& observation = auxiliaryHeapState->heapObservation;
    ++observation[0];
    observation[1] = reinterpret_cast<uint64_t>(allocation);
    std::memcpy(&observation[2], bytes + 0x20, 8);
    std::memcpy(&observation[3], bytes + 0x28, 8);
    std::memcpy(&observation[4], bytes + 0x10, 8);
    return observation[0];
}
void initializeReferencePool(pe::Image& image, ReferenceState& references, uint64_t key, uint64_t caseIndex) {
    const uint64_t nodes = reinterpret_cast<uint64_t>(references.nodes.data());
    // Native1e700f0 pops pool+28 and decrements+18; node stride is pool+20.
    put(references.pool.data() + 8, nodes);
    put(references.pool.data() + 0x18, uint64_t(28));
    put(references.pool.data() + 0x20, uint64_t(16));
    put(references.pool.data() + 0x28, nodes + 4 * 16);
    for (unsigned n = 4; n < 32; ++n)
        put(references.nodes.data() + n * 16, n == 31 ? uint64_t(0) : nodes + (n + 1) * 16);
    // Existing lists cover both insertion and removal. Their unrelated reference slots remain valid.
    put(references.nodes.data(), reinterpret_cast<uint64_t>(references.vehicle.data() + 0x20));
    put(references.nodes.data() + 8, uint16_t(0xffff));
    put(references.nodes.data() + 10, uint16_t(0xffff));
    put(references.nodes.data() + 16, reinterpret_cast<uint64_t>(references.reference.data() + 0x20));
    put(references.nodes.data() + 24, uint16_t(0xffff));
    put(references.nodes.data() + 26, uint16_t(0xffff));
    put(references.vehicle.data() + 8, caseIndex % 5 ? uint16_t(0xffff) : uint16_t(0));
    put(references.reference.data() + 8, caseIndex % 7 ? uint16_t(0xffff) : uint16_t(1));
    const uint64_t rotatedKey = std::rotl(key, 29);
    const uint64_t pool = reinterpret_cast<uint64_t>(references.pool.data());
    // Native33f90 decoding: complement(rotl(rotl(encoded^rotl(key,29),keyLow5+1),32)).
    const uint64_t encoded = std::rotr(std::rotr(~pool, 32), int(rotatedKey & 31) + 1) ^ rotatedKey;
    put(reinterpret_cast<void*>(image.va(0x2e97468)), key);
    put(reinterpret_cast<void*>(image.va(0x2e97460)), encoded);
    put(reinterpret_cast<void*>(image.va(0x2e97458)), uint8_t(1));
}

struct EntryServices final : tse::traffic::TrafficServices {
    tse::traffic::BootTrafficServices boot;
    void call(LiftCpu& cpu, uint64_t target, bool imported) final {
        if (!imported && liftCode(target) == 0x18d0) {
            cpu.g[0] = auxiliaryHeapFree(reinterpret_cast<void*>(cpu.g[1]));
            return;
        }
        boot.call(cpu, target, imported);
    }
};
struct ExitConfigState {
    alignas(16) std::array<uint8_t, 0x40> table{};
    std::array<uint64_t, 4> buckets{};
    std::array<std::array<uint8_t, 0x30>, 3> entries{};
    bool operator==(const ExitConfigState&) const = default;
};

struct FactoryFixture final : tse::traffic::TrafficServices {
    struct Event {
        uint64_t target, a, b, c, d, returnSlot;
        bool operator==(const Event&) const = default;
    };
    struct State {
        alignas(16) std::array<uint8_t, 0x350> task{};
        alignas(16) std::array<uint8_t, 0x1700> ped{};
        alignas(16) std::array<uint8_t, 0x1600> vehicle{};
        alignas(16) std::array<uint8_t, 0x200> model{};
        alignas(16) std::array<uint8_t, 0x40> query{};
        alignas(16) std::array<uint8_t, 0x330> allocated{};
        uint64_t callbackWrites{};
        bool queryPresent{};
        bool operator==(const State&) const = default;
    } state;
    std::vector<Event> events;
    uint64_t task() { return reinterpret_cast<uint64_t>(state.task.data() + 16); }
    uint64_t invoke(uint64_t target, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t rsp) {
        Event event{target, a, b, 0, 0, *reinterpret_cast<const uint64_t*>(rsp)};
        switch (target) {
        case 0x1392b0: case 0x16d6950: case 0x1934e10: event.c = c; break;
        case 0x16d6ba0: event.c = c; event.d = d; break;
        case 0xe0b060: event.b &= 255; event.c = c & 255; event.d = uint32_t(d); break;
        default: break;
        }
        events.push_back(event);
        ++state.callbackWrites;
        switch (target) {
        case 0x1392b0: return reinterpret_cast<uint64_t>(state.allocated.data());
        case 0xe8de40: return state.queryPresent ? reinterpret_cast<uint64_t>(state.query.data()) : 0;
        case 0x33e90: put(reinterpret_cast<void*>(a), b); break;
        case 0xcd4070: put(reinterpret_cast<void*>(a + 0x38), uint32_t(b)); break;
        case 0xcd45e0: put(reinterpret_cast<void*>(a + 0x20), b); break;
        case 0x16d6950: case 0x16d6ba0: case 0x1934e10:
            put(reinterpret_cast<void*>(a + 0x80), uint64_t(target)); break;
        case 0xe0b060: break;
        default: liftBadTarget(0x16d5790, target);
        }
        return state.callbackWrites & 1;
    }
    void call(LiftCpu& cpu, uint64_t target, bool imported) final {
        if (imported) liftBadTarget(0x16d5790, target);
        cpu.g[0] = invoke(liftCode(target), cpu.g[1], cpu.g[2], cpu.g[8], cpu.g[9], cpu.g[4]);
    }
};

extern "C" {
uint64_t factoryLeafTarget{}, factoryLeafRsp{};
FactoryFixture* factoryFixture{};
void factoryNativeLeaf();
uint64_t __attribute__((ms_abi)) factoryNativeBody(uint64_t a, uint64_t b, uint64_t c, uint64_t d) {
    return factoryFixture->invoke(factoryLeafTarget, a, b, c, d, factoryLeafRsp);
}
}
asm(".text\n.global factoryNativeLeaf\nfactoryNativeLeaf:\n"
    "mov %r11,factoryLeafTarget(%rip)\nmov %rsp,factoryLeafRsp(%rip)\njmp factoryNativeBody\n");

int factoryChecks(pe::Image& image, uint64_t cases) {
    // Only the previously unexecuted external CALL boundaries are controlled identically in both runs.
    constexpr std::array<std::pair<uint32_t, uint32_t>, 17> calls{{
        {0x16d57df,0x33e90},{0x16d582d,0xe8de40},{0x16d5886,0x1392b0},{0x16d58a5,0x16d6950},
        {0x16d58dc,0xe0b060},{0x16d590b,0x1392b0},{0x16d5931,0x16d6ba0},{0x16d5959,0x1392b0},
        {0x16d5978,0x1934e10},{0x16d5983,0xcd45e0},{0x16d59dd,0xcd4070},{0x16d59f6,0xcd4070},
        {0x16d5a62,0xcd4070},{0x16d5ab9,0xe0b060},{0x16d5adc,0xcd4070},
        {0x16d5b7c,0xcd4070},{0x16d5b8f,0xcd4070}}};
    auto* thunks = static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(image.base + image.size + 0x100000),
        4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
    if (thunks == MAP_FAILED) return 2;
    for (size_t i = 0; i < calls.size(); ++i) {
        const auto [site, target] = calls[i];
        uint8_t code[]{0x49,0xbb,0,0,0,0,0,0,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
        put(code + 2, uint64_t(target));
        put(code + 12, reinterpret_cast<uint64_t>(&factoryNativeLeaf));
        std::memcpy(thunks + 32 * i, code, sizeof code);
        auto* instruction = reinterpret_cast<uint8_t*>(image.va(site));
        if (*instruction != 0xe8 || int64_t(uint64_t(thunks + 32 * i)) - int64_t(uint64_t(instruction + 5)) > INT32_MAX)
            return 2;
        put(instruction + 1, int32_t(uint64_t(thunks + 32 * i) - uint64_t(instruction + 5)));
    }
    FactoryFixture fixture;
    factoryFixture = &fixture;
    tse::traffic::TrafficServiceScope scope(fixture);
    tse::veh::BootVehicleBindings bindings(fixture);
    using NativeState = uint32_t(__attribute__((ms_abi)) *)(void*, int32_t, int32_t);
    const auto original = reinterpret_cast<NativeState>(image.va(0x16d5790));
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x100 + 8);
    std::mt19937_64 random(0x16d5790);
    uint64_t checks = 0, nativeCalls = 0, externalCalls = 0, carCreates = 0, helperCases = 0;
    uint64_t helperState0 = 0, helperState6 = 0;
    constexpr std::array<uint32_t,12> helperHeights{
        0,0x80000000,0x3f800000,0xbf800000,1,0x80000001,
        0x7f800000,0xff800000,0x7fc00001,0xffc00001,0x7f800001,0xff800001};
    constexpr std::array<uint32_t,5> helperPacked{0,0x7ff,0x800,0x1000,0x2000};
    for (uint64_t i = 0; i < cases; ++i) {
        const int32_t state = int32_t(i % 11) - 2, stage = int32_t((i / 11) % 5) - 1;
        fixture.state = {};
        for (auto& byte : fixture.state.task) byte = uint8_t(random());
        for (auto& byte : fixture.state.ped) byte = uint8_t(random());
        for (auto& byte : fixture.state.vehicle) byte = uint8_t(random());
        for (auto& byte : fixture.state.model) byte = uint8_t(random());
        const uint64_t task = fixture.task(), ped = reinterpret_cast<uint64_t>(fixture.state.ped.data());
        put(reinterpret_cast<void*>(task + 0x10), ped);
        put(reinterpret_cast<void*>(task + 0x120), i & 1 ? reinterpret_cast<uint64_t>(fixture.state.vehicle.data()) : 0);
        put(fixture.state.vehicle.data() + 0x960, reinterpret_cast<uint64_t>(fixture.state.model.data()));
        put(fixture.state.query.data() + 0x38, uint32_t(random() % 6));
        fixture.state.queryPresent = i % 3;
        if (state == 2 && stage == 1) {
            ++helperCases;
            // Actual query-false input gate168ccab; no query return or recorded answer is patched.
            fixture.state.ped[0x144b] &= ~uint8_t(0x40);
            fixture.state.ped[0x1465] = uint8_t((helperCases % 4) ? 2 : 0);
            put(fixture.state.ped.data()+0x1098, helperPacked[helperCases % helperPacked.size()]);
            put(fixture.state.ped.data()+0x280, helperHeights[helperCases % helperHeights.size()]);
            const auto vehicle = reinterpret_cast<uint64_t>(fixture.state.vehicle.data());
            put(fixture.state.ped.data()+0x30, helperCases % 3 ? vehicle : 0);
            put(fixture.state.ped.data()+0x1430, helperCases % 2 ? vehicle : 0);
        }
        const auto before = fixture.state;
        fixture.events.clear();
        const auto result = original(reinterpret_cast<void*>(task), state, stage);
        const auto after = fixture.state;
        const auto events = fixture.events;
        ++nativeCalls;
        externalCalls += events.size();
        carCreates += state == 2 && stage == 0;
        for (const auto& event : events) {
            helperState0 += event.returnSlot == G(0x16d5b81);
            helperState6 += event.returnSlot == G(0x16d5b94);
        }
        for (bool boot : {false, true}) {
            fixture.state = before;
            fixture.events.clear();
            uint32_t got;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = task; registers.gpr[2] = uint32_t(state); registers.gpr[8] = uint32_t(stage);
                tse::boot::runCallback(rsp, image.va(0x16d5790), registers);
                got = uint32_t(registers.gpr[0]);
            } else got = tse::veh::drivingADState(rsp, task, state, stage);
            checks += 3;
            if (result != got || fixture.state != after || fixture.events != events) {
                std::fprintf(stderr,"vehicle state case%llu state%d stage%d %s return/state/calls differs\n",
                    (unsigned long long)i, state, stage, boot ? "boot" : "direct");
                std::fprintf(stderr,"return %u/%u stateEqual%d events%zu/%zu\n", result, got,
                    fixture.state == after, events.size(), fixture.events.size());
                for (size_t n = 0; n < events.size() && n < fixture.events.size(); ++n)
                    if (events[n] != fixture.events[n]) {
                        const auto& a = events[n]; const auto& b = fixture.events[n];
                        std::fprintf(stderr,"event%zu target%llx/%llx args %llx,%llx,%llx,%llx / "
                            "%llx,%llx,%llx,%llx returnSlot%llx/%llx\n", n,
                            (unsigned long long)a.target,(unsigned long long)b.target,
                            (unsigned long long)a.a,(unsigned long long)a.b,(unsigned long long)a.c,(unsigned long long)a.d,
                            (unsigned long long)b.a,(unsigned long long)b.b,(unsigned long long)b.c,(unsigned long long)b.d,
                            (unsigned long long)a.returnSlot,(unsigned long long)b.returnSlot);
                        break;
                    }
                return 1;
            }
        }
    }
    std::printf("vehicle task state: %llu native calls/%llu direct+boot return+whole-state+call-order checks/0; "
                "%llu controlled external calls/%llu AA-create callers; %llu helper callers/state0 %llu/state6 %llu\n",
                (unsigned long long)nativeCalls,(unsigned long long)checks,(unsigned long long)externalCalls,
                (unsigned long long)carCreates,(unsigned long long)helperCases,
                (unsigned long long)helperState0,(unsigned long long)helperState6);
    return carCreates && externalCalls && helperState0 && helperState6 ? 0 : 1;
}


struct SeatedStateFixture final : tse::traffic::TrafficServices {
    using Event = FactoryFixture::Event;
    alignas(16) std::array<uint8_t,0x350> task{};
    uint64_t calls{};
    std::vector<Event> events;
    uint64_t address() { return reinterpret_cast<uint64_t>(task.data()+16); }
    uint64_t invoke(uint64_t target,uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t rsp) {
        Event event{target,a,0,0,0,*reinterpret_cast<const uint64_t*>(rsp)};
        if(target==0x1615250) {
            event.b=b;event.c=c;event.d=d;
            if(*reinterpret_cast<const uint8_t*>(rsp+0x30)!=0)liftBadTarget(0x16d8e20,target);
        }
        events.push_back(event);
        put(reinterpret_cast<void*>((target==0x1615250?d:a)+0x1e8),++calls);
        return calls;
    }
    void call(LiftCpu& cpu,uint64_t target,bool imported) final {
        if(imported)liftBadTarget(0x16d8e20,target);
        cpu.g[0]=invoke(liftCode(target),cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],cpu.g[4]);
    }
};
extern "C" {
uint64_t seatedLeafTarget{},seatedLeafRsp{};
SeatedStateFixture* seatedStateFixture{};
void seatedNativeLeaf();
uint64_t __attribute__((ms_abi)) seatedNativeBody(uint64_t a,uint64_t b,uint64_t c,uint64_t d) {
    return seatedStateFixture->invoke(seatedLeafTarget,a,b,c,d,seatedLeafRsp);
}
}
asm(".text\n.global seatedNativeLeaf\nseatedNativeLeaf:\n"
    "mov %r11,seatedLeafTarget(%rip)\nmov %rsp,seatedLeafRsp(%rip)\njmp seatedNativeBody\n");
int seatedStateChecks(pe::Image& image,uint64_t cases) {
    // The actual switch/flags/stack run unchanged; required state-specific callees are controlled equally.
    constexpr std::array<std::pair<uint32_t,uint32_t>,35> callees{{
        {0x16d8e5d,0x16d9240},
        {0x16d8e7d,0x16d9960},
        {0x16d8ec1,0x1615250},
        {0x16d8ee8,0x16da0c0},
        {0x16d8f12,0x16da940},
        {0x16d8f32,0x16db300},
        {0x16d8f5c,0x16dba90},
        {0x16d8fa8,0x16dc490},
        {0x16d8fd2,0x16dc590},
        {0x16d8ff2,0x16dcf60},
        {0x16d9012,0x16dd6b0},
        {0x16d9032,0x16dddc0},
        {0x16d9052,0x16ddfa0},
        {0x16d9072,0x16de290},
        {0x16d90ba,0x16de530},
        {0x16d90f4,0x1615250},
        {0x16d9110,0x16d9b20},
        {0x16d911d,0x16da2c0},
        {0x16d912a,0x16db600},
        {0x16d9137,0x16dc2d0},
        {0x16d9144,0x16dd420},
        {0x16d9151,0x16ddce0},
        {0x16d915e,0x16dde10},
        {0x16d9168,0x16de000},
        {0x16d9172,0x16de3c0},
        {0x16d917c,0x16de480},
        {0x16d9186,0x16de700},
        {0x16d9190,0x16df080},
        {0x16d919a,0x16da080},
        {0x16d91a4,0x16d9d70},
        {0x16d91ae,0x16db1f0},
        {0x16d91b8,0x16dabc0},
        {0x16d91cb,0x16dbca0},
        {0x16d91d5,0x16dcd40},
        {0x16d91df,0x16dc850},
    }};
    auto* thunks=static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(image.base+image.size+0x100000),
        4096,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0));
    if(thunks==MAP_FAILED)return 2;
    for(size_t n=0;n<callees.size();++n) {
        const auto [site,target]=callees[n];
        uint8_t code[]{0x49,0xbb,0,0,0,0,0,0,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
        put(code+2,uint64_t(target));put(code+12,reinterpret_cast<uint64_t>(&seatedNativeLeaf));
        std::memcpy(thunks+32*n,code,sizeof code);
        auto* instruction=reinterpret_cast<uint8_t*>(image.va(site));
        if(*instruction!=0xe8)return 2;
        put(instruction+1,int32_t(uint64_t(thunks+32*n)-uint64_t(instruction+5)));
    }
    SeatedStateFixture fixture;seatedStateFixture=&fixture;
    tse::traffic::TrafficServiceScope serviceScope(fixture);
    tse::veh::BootVehicleBindings vehicleBindings(fixture);
    using NativeState=uint32_t(__attribute__((ms_abi)) *)(void*,int32_t,int32_t);
    const auto native=reinterpret_cast<NativeState>(image.va(0x16d8e20));
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x100+8);
    std::mt19937_64 random(0x16d8e20);
    uint64_t checks=0,services=0,creatorRequests=0;
    std::array<uint64_t,19> reached{};
    std::array<uint64_t,35> reachedCalls{};
    for(uint64_t i=0;i<cases;++i) {
        const int32_t state=int32_t(i%23)-2,stage=int32_t(i/23%5)-1;
        for(auto& byte:fixture.task)byte=uint8_t(random());
        fixture.calls=0;fixture.events.clear();
        const auto before=fixture.task;
        const auto nativeResult=native(reinterpret_cast<void*>(fixture.address()),state,stage);
        const auto after=fixture.task;const auto events=fixture.events;const auto calls=fixture.calls;
        services+=events.size();creatorRequests+=state==0&&stage==1;
        for(const auto& event:events) {
            auto call=std::find_if(callees.begin(),callees.end(),[&](const auto& entry) {
                return event.returnSlot==G(entry.first+5) && event.target==entry.second;
            });
            if(call==callees.end())return 1;
            ++reachedCalls[size_t(call-callees.begin())];
        }
        if(state>=0&&state<19)++reached[state];
        for(bool boot:{false,true}) {
            fixture.task=before;fixture.calls=0;fixture.events.clear();
            uint32_t result;
            if(boot) {
                tse::boot::CallbackRegisters regs{};regs.gpr[1]=fixture.address();
                regs.gpr[2]=uint32_t(state);regs.gpr[8]=uint32_t(stage);
                tse::boot::runCallback(rsp,G(0x16d8e20),regs);
                if(regs.gpr[4]!=rsp)return 1;
                result=uint32_t(regs.gpr[0]);
            } else result=tse::veh::drivingAAState(rsp,fixture.address(),state,stage);
            checks+=4;
            if(result!=nativeResult || fixture.task!=after || fixture.events!=events || fixture.calls!=calls) {
                std::fprintf(stderr,"AA state case%llu state%d stage%d %s return/task/calls differs\n",
                    (unsigned long long)i,state,stage,boot?"boot":"direct");return 1;
            }
        }
    }
    if(std::any_of(reached.begin(),reached.end(),[](auto count){return !count;}) ||
       std::any_of(reachedCalls.begin(),reachedCalls.end(),[](auto count){return !count;}))return 1;
    std::printf("seated AA state:%llu native calls/%llu direct+boot return+guarded-task+service-order checks/0; "
        "all19 states/35 CALL sites/%llu controlled state callees/%llu creator requests (callee remains required)\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)services,
        (unsigned long long)creatorRequests);
    return 0;
}

// Native15d1e30/15c96a0/15d0ae0 layouts. These typed registry inputs exist only in this oracle.
struct AnimationGroupState {
    struct Entry {
        uint32_t key{},padding{};uint64_t value{};
        bool operator==(const Entry&) const=default;
    };
    struct Node {
        uint32_t key{},padding{};uint64_t value{},next{};
        bool operator==(const Node&) const=default;
    };
    struct Index {
        uint32_t key{};int32_t slot{},next{};
        bool operator==(const Index&) const=default;
    };
    struct Resident {
        uint32_t value{},flags{};
        bool operator==(const Resident&) const=default;
    };
    std::array<Entry,6> entries{};
    alignas(16) std::array<std::array<uint8_t,0x60>,4> groups{};
    alignas(16) std::array<std::array<uint8_t,0x40>,4> dictionaries{};
    std::array<std::array<Entry,6>,4> filters{};
    std::array<std::array<Node,6>,4> nodes{};
    std::array<std::array<uint64_t,7>,4> clipBuckets{};
    std::array<Index,8> indices{};
    std::array<int32_t,7> resourceBuckets{};
    std::array<uint64_t,4> pool{};
    std::array<uint8_t,4> available{};
    std::array<Resident,8> resident{};
    alignas(16) std::array<std::array<uint8_t,0x20>,4> values{};
    uint32_t groupQuery{},clipQuery{},flags{},residentCount{},residentOffset{};
    uint16_t count{};
    bool operator==(const AnimationGroupState&) const=default;
    void initialize(uint64_t i,bool seatRole=false) {
        *this={};resourceBuckets.fill(-1);residentOffset=uint32_t(i%3);
        residentCount=i%23?uint32_t(resident.size()):0;
        std::array<uint32_t,6> groupKeys{0x10,0x637a9ca8,0x82519374,0x82519374,0xf1234567,0xffffffff};
        std::array<uint32_t,6> clipKeys{1,0x193d658b,0x7a3158c2,0x8429c731,0xfedcba98,0xffffffff};
        if(seatRole) {groupKeys[4]=0x193d658b;groupKeys[5]=0x8429c731;clipKeys[4]=0xf2a994e0;clipKeys[5]=0x82519374;}
        for(size_t g=0;g<groups.size();++g) {
            auto* group=groups[g].data();const auto resourceHash=uint32_t(0x38192000+g*7);
            put(group+8,g+1<groups.size()?reinterpret_cast<uint64_t>(groups[g+1].data()):uint64_t(0));
            put(group+0x14,resourceHash);
            put(group+0x20,reinterpret_cast<uint64_t>(filters[g].data()));
            put(group+0x28,uint16_t((i+g)%5?filters[g].size():0));
            put(group+0x50,(i+g)%17==0?int32_t(-2):(i+g)%4==0?int32_t(-1):int32_t(g));
            available[g]=(i+g)%7?uint8_t((i+g)&0x7f):uint8_t(0x80);
            pool[g]=(i+g)%19?reinterpret_cast<uint64_t>(dictionaries[g].data()):uint64_t(0);
            resident[residentOffset+g]={uint32_t((i+g)%3?1:0),uint32_t((i+g)%6)|uint32_t(((i+g)%5==0)<<25)};
            for(size_t n=0;n<2;++n) {
                auto& index=indices[2*g+n];
                index.key=resourceHash+(n==0?1u:(i+g)%29==0?0x100u:0u);
                index.slot=n==0 || (i+g)%31==0?int32_t(-1):int32_t(g);
                auto& bucket=resourceBuckets[index.key%resourceBuckets.size()];
                index.next=bucket;bucket=int32_t(2*g+n);
            }
            put(dictionaries[g].data()+0x28,reinterpret_cast<uint64_t>(clipBuckets[g].data()));
            put(dictionaries[g].data()+0x30,uint16_t((i+g)%7?clipBuckets[g].size():0));
            for(size_t n=0;n<nodes[g].size();++n) {
                auto& node=nodes[g][n];node.key=clipKeys[n];
                if(n==2&&(i+g)%19==0)node.key=clipKeys[1];
                node.value=(i+n+g)%11?reinterpret_cast<uint64_t>(values[g].data()+8*(n%4)):uint64_t(0);
                auto& bucket=clipBuckets[g][node.key%clipBuckets[g].size()];
                node.next=bucket;bucket=reinterpret_cast<uint64_t>(&node);
                filters[g][n].key=node.key;
            }
            std::sort(filters[g].begin(),filters[g].end(),[](const auto& a,const auto& b){return a.key<b.key;});
        }
        for(size_t n=0;n<entries.size();++n) {
            entries[n].key=groupKeys[n];
            entries[n].value=(i+n)%13?reinterpret_cast<uint64_t>(groups[n%groups.size()].data()):uint64_t(0);
        }
        count=i%11?uint16_t(entries.size()):uint16_t(0);
        groupQuery=i%9<groupKeys.size()?groupKeys[i%9]:i%9==6?uint32_t(0x11111111):
            i%9==7?*reinterpret_cast<const uint32_t*>(G(0x47a0698)):uint32_t(0x80000000);
        clipQuery=(i/9)%8<clipKeys.size()?clipKeys[(i/9)%8]:(i/9)%8==6?
            *reinterpret_cast<const uint32_t*>(G(0x47a0694)):uint32_t(0x71528493);
        constexpr std::array<uint32_t,6> flagValues{0,1,2,0x100,0xffffffff,0x80000000};
        flags=flagValues[(i/11)%flagValues.size()];
    }
    void bind() {
        put(reinterpret_cast<void*>(G(0x47a24d0)),reinterpret_cast<uint64_t>(entries.data()));
        put(reinterpret_cast<void*>(G(0x47a24d8)),count);
        put(reinterpret_cast<void*>(G(0x3ed8b00)),reinterpret_cast<uint64_t>(resourceBuckets.data()));
        put(reinterpret_cast<void*>(G(0x3ed8b08)),uint32_t(resourceBuckets.size()));
        put(reinterpret_cast<void*>(G(0x3ed8af8)),reinterpret_cast<uint64_t>(indices.data()));
        put(reinterpret_cast<void*>(G(0x3ed8ac0)),reinterpret_cast<uint64_t>(pool.data()));
        put(reinterpret_cast<void*>(G(0x3ed8ac8)),reinterpret_cast<uint64_t>(available.data()));
        put(reinterpret_cast<void*>(G(0x3ed8ad4)),uint32_t(sizeof(pool[0])));
        put(reinterpret_cast<void*>(G(0x3ed8a88)),residentOffset);
        put(reinterpret_cast<void*>(G(0x42f9e48)),reinterpret_cast<uint64_t>(resident.data()));
        put(reinterpret_cast<void*>(G(0x42f9e50)),residentCount);
    }
};

// Native164e20 inputs; virtual type/activity outputs are explicit test services, never runtime camera instances.
struct CinematicQueryState {
    alignas(16) std::array<uint8_t,0x390> director{};
    alignas(16) std::array<std::array<uint8_t,0x400>,4> objects{};
    std::array<std::array<uint64_t,8>,4> vtables{};
    std::array<uint64_t,3> selected{},kindKeys{};
    std::array<uint64_t,4> kindValues{},typeCalls{};
    uint32_t activity{};
    bool changeIndex{},changeActivity{};
    bool operator==(const CinematicQueryState&) const=default;
    void initialize(uint64_t i,uint64_t type,uint64_t active,uint64_t isA) {
        *this={};
        // Actual immutable class self-identities in the installed image,not fixture-created class globals.
        kindKeys={*reinterpret_cast<const uint64_t*>(G(0x286bc68)),
            *reinterpret_cast<const uint64_t*>(G(0x286bc78)),*reinterpret_cast<const uint64_t*>(G(0x286bae8))};
        for(size_t n=0;n<objects.size();++n) {
            vtables[n][1]=type;vtables[n][5]=isA;vtables[n][7]=active;
            put(objects[n].data(),reinterpret_cast<uint64_t>(vtables[n].data()));
            if(n<selected.size()) {
                selected[n]=reinterpret_cast<uint64_t>(objects[n].data());
                kindValues[n]=kindKeys[(i/7+n)%kindKeys.size()];
            }
        }
        kindValues[3]=(i/29)%3?kindKeys[2]:kindKeys[0]; // Independent of the existing i%3 cold-guard input.
        put(objects[3].data()+0x230,reinterpret_cast<uint64_t>(objects[3].data()));
        objects[3][0x3a0]=uint8_t((i/5)%2);
        put(director.data()+0x2f0,reinterpret_cast<uint64_t>(selected.data()));
        put(director.data()+0x2f8,uint16_t(i%11?selected.size():0));
        constexpr std::array<int32_t,7> indices{-2,-1,0,1,2,3,0x7fffffff};
        put(director.data()+0x384,indices[i%indices.size()]);
        constexpr std::array<uint32_t,6> answers{0,1,2,0x100,0xffffffff,0x80000000};
        activity=answers[(i/13)%answers.size()];changeIndex=i%17==0;changeActivity=i%19==0;
    }
    uint64_t type(uint64_t object) {
        for(size_t n=0;n<objects.size();++n)if(object==reinterpret_cast<uint64_t>(objects[n].data())) {
            ++typeCalls[n];
            if(n<selected.size() && changeIndex)put(director.data()+0x384,int32_t((n+1)%selected.size()));
            return reinterpret_cast<uint64_t>(&kindValues[n]);
        }
        liftBadTarget(0x164e20,object);
    }
    uint64_t active(uint64_t object) {
        if(std::find(selected.begin(),selected.end(),object)==selected.end())liftBadTarget(0x164ea7,object);
        if(changeActivity)objects[3][0x3a0]^=1;
        return activity;
    }
};

// Native16e64a0 current-vehicle input and explicit required callbacks; fixture data is not a runtime producer.
struct SeatRoleState {
    alignas(16) std::array<uint8_t,0x1c00> vehicle{};
    std::array<uint64_t,145> vtable{};
    uint32_t guard{},cachedGroup{},firstQuery{},secondQuery{},virtualQuery{},damaged{},blocked{};
    bool operator==(const SeatRoleState&) const=default;
    void initialize(uint64_t i,uint64_t ped,uint64_t probe) {
        *this={};vtable[0x480/8]=probe;
        put(vehicle.data(),reinterpret_cast<uint64_t>(vtable.data()));
        constexpr std::array<uint32_t,12> kinds{0,1,2,3,8,9,10,11,31,32,0x80000000,0xffffffff};
        put(vehicle.data()+0xc28,kinds[(i/17)%kinds.size()]);
        vehicle[0xca0]=uint8_t((i/11)%3);vehicle[0xca1]=uint8_t(int((i/13)%3)-1);
        for(size_t n=0;n<2;++n)put(vehicle.data()+0xca8+8*n,(i+n)%4?ped:uint64_t(0));
        constexpr std::array<uint32_t,9> scalars{0,0x80000000,1,0x80000001,0x3f800000,0xbf800000,0x7f800000,0x7fc12345,0x7f812345};
        put(vehicle.data()+0x1a24,scalars[(i/23)%scalars.size()]);
        put(vehicle.data()+0x1a28,scalars[(i/29)%scalars.size()]);
        vehicle[0x1a9d]=uint8_t(i%31==0);
        constexpr std::array<uint32_t,6> answers{0,1,2,0x100,0xffffffff,0x80000000};
        firstQuery=answers[(i/19)%answers.size()];secondQuery=answers[(i/37)%answers.size()];
        virtualQuery=answers[(i/41)%answers.size()];damaged=answers[(i/43)%answers.size()];
        blocked=answers[(i/47)%answers.size()];
        guard=i%5?2:0;cachedGroup=0x82519374;
    }
};

struct StartupFixture final : tse::traffic::TrafficServices {
    using Event=FactoryFixture::Event;
    struct State {
        alignas(16) std::array<uint8_t,0x350> task{};
        alignas(16) std::array<uint8_t,0x1700> ped{};
        alignas(16) std::array<uint8_t,0x1600> vehicle{};
        alignas(16) std::array<uint8_t,0x80> physics{},auxiliary{};
        alignas(16) std::array<uint8_t,0x40> descriptor{},control{},role{},move{},parameters{},roleManager{},playerManager{};
        alignas(16) std::array<uint8_t,0x180> pedModel{},playerModel{};
        std::array<std::array<uint8_t,0xb8>,8> personalities{};
        alignas(16) std::array<uint8_t,0x300> graph{},oldGraph{};
        alignas(16) std::array<uint8_t,0x200> commands{};
        alignas(16) std::array<uint8_t,0x120> graphOwner{};
        alignas(16) std::array<uint8_t,0x40> cachedRole{};
        alignas(16) std::array<uint8_t,0x1700> player{};
        alignas(16) std::array<uint8_t,0x600> vehicleModel{};
        ReferenceState references;
        std::array<uint64_t,62> calls{};
        alignas(16) std::array<uint8_t,0x60> teb{};
        std::array<uint64_t,8> tlsSlots{},cameraVtable{};
        alignas(16) std::array<uint8_t,0x700> tls{};
        uint32_t guard{},cachedGroup{};
        AnimationGroupState animationGroups;
        CinematicQueryState cinematic;
        SeatRoleState seatRole;
        std::array<uint32_t,8> tagValues{};
        uint64_t playerPointer{};
        uint32_t random{};
        bool contactAllowed{},controlAllowed{},profileAllowed{},roleAvailable{},roleActive{},roleStart{},roleHelper{};
        bool roleValid{},roleReset{},rolePed{},descriptorPresent{};
        bool graphReload{};
        bool gateCamera{},gateCinematic{},gatePed{},gateSeat{},gateLookup{};
        bool operator==(const State&) const=default;
    } state;
    tse::traffic::BootTrafficServices boot;
    std::vector<Event> events;
    bool actualHelpers{},actualCommands{},actualRoles{},actualInitialize{},actualGate{},actualGroups{},actualDirector{},actualCamera{},actualSeatRole{},actualPersonality{};
    uint64_t gateProbe{},cameraTypeProbe{},cameraActiveProbe{},seatRoleProbe{};
    void restoreGateGlobals() {
        if(!actualGate)return;
        if(actualPersonality)put(reinterpret_cast<void*>(G(0x471d3d8)),reinterpret_cast<uint64_t>(state.personalities.data()));
        put(reinterpret_cast<void*>(G(0x47b5b84)),state.guard);
        put(reinterpret_cast<void*>(G(0x47b5b7c)),state.cachedGroup);
        if(actualSeatRole) {
            put(reinterpret_cast<void*>(G(0x47b5b8c)),state.seatRole.guard);
            put(reinterpret_cast<void*>(G(0x47b5b88)),state.seatRole.cachedGroup);
        }
        if(actualGroups) {
            state.animationGroups.bind();
            const auto camera=actualCamera?reinterpret_cast<uint64_t>(state.cinematic.objects[3].data()):
                reinterpret_cast<uint64_t>(state.roleManager.data());
            put(reinterpret_cast<void*>(G(0x2e9e730)),state.gateCamera?camera:uint64_t(0));
            if(actualDirector)put(reinterpret_cast<void*>(G(0x2e97760)),actualCamera?
                reinterpret_cast<uint64_t>(state.cinematic.director.data()):reinterpret_cast<uint64_t>(state.control.data()));
        }
    }
    void captureGateGlobals() {
        if(!actualGate)return;
        state.guard=*reinterpret_cast<const uint32_t*>(G(0x47b5b84));
        state.cachedGroup=*reinterpret_cast<const uint32_t*>(G(0x47b5b7c));
        if(actualSeatRole) {
            state.seatRole.guard=*reinterpret_cast<const uint32_t*>(G(0x47b5b8c));
            state.seatRole.cachedGroup=*reinterpret_cast<const uint32_t*>(G(0x47b5b88));
        }
    }
    uint64_t task() {return reinterpret_cast<uint64_t>(state.task.data()+16);}
    uint64_t auxiliary() {return reinterpret_cast<uint64_t>(state.auxiliary.data()+16);}
    uint64_t invoke(uint64_t target,uint64_t a,uint64_t b,uint64_t c,uint64_t d,uint64_t rsp,uint32_t xmm0,uint32_t xmm2,uint32_t xmm1=0) {
        Event event{target,a,0,0,0,*reinterpret_cast<const uint64_t*>(rsp)};
        if(event.returnSlot<imageBase || event.returnSlot>=imageEnd)event.returnSlot=0;
        unsigned slot;
        switch(target) {
        case 0xe939c0:slot=0;event.b=b;break;
        case 0x18a0:slot=1;break;
        case 0xe0b060:slot=2;event.b=b&255;event.c=c&255;event.d=uint32_t(d);break;
        case 0x165a480:slot=3;event.b=b;break;
        case 0xd62460:slot=4;break;
        case 0xdec150:slot=5;event.b=uint32_t(b);break;
        case 0x1b38870:slot=6;break;
        case 0xcd4070:slot=7;event.b=uint32_t(b);break;
        case 0x512292c:slot=8;event.a=0;break;
        case 0xd61d80:slot=9;event.b=uint32_t(b);event.c=c&255;break;
        case 0xd61cb0:slot=10;event.b=uint32_t(b);event.c=c&255;break;
        case 0xd618f0:slot=11;break;
        case 0x1b60c10:slot=12;event.b=b&255;event.c=c&255;break;
        case 0x1b5f3d0:slot=13;event.b=uint32_t(b);event.c=c&255;event.d=d&255;
            if(*reinterpret_cast<const uint8_t*>(rsp+0x28)!=1 ||
               *reinterpret_cast<const uint8_t*>(rsp+0x30)!=1)liftBadTarget(0x16d959a,target);
            break;
        case 0x1a7060:slot=14;event.a=uint32_t(a);break;
        case 0xd616b0:slot=15;event.b=uint32_t(b);event.c=c&255;break;
        case 0x4d7570:slot=16;event.b=uint32_t(b);event.c=*reinterpret_cast<const uint32_t*>(c);event.d=uint32_t(d);
            if(*reinterpret_cast<const uint32_t*>(rsp+0x28)!=0xbf800000 ||
               *reinterpret_cast<const uint8_t*>(rsp+0x30)!=1)liftBadTarget(0x16d9749,target);
            break;
        case 0x4d6cf0:slot=17;event.b=uint32_t(b);event.c=*reinterpret_cast<const uint32_t*>(c);break;
        case 0xe8de40:slot=18;event.b=b;break;
        case 0x16e3310:slot=19;event.b=b;break;
        case 0x15c95c0:slot=20;event.c=*reinterpret_cast<const uint32_t*>(c);break;
        case 0x15d7850:slot=21;event.b=*reinterpret_cast<const uint32_t*>(b);event.c=*reinterpret_cast<const uint32_t*>(c);break;
        case 0xdfbec0:slot=22;break;
        case 0x16e3610:slot=23;event.b=uint32_t(b);break;
        case 0x16e36a0:slot=24;break;
        case 0x16e39e0:slot=25;event.b=b;event.c=c;break;
        case 0x16d26b0:slot=26;event.a=0;event.b=b;event.c=c;event.d=xmm0;
            if(xmm0!=*reinterpret_cast<const uint32_t*>(G(0x42f3950)) ||
               *reinterpret_cast<const uint32_t*>(*reinterpret_cast<const uint64_t*>(rsp+0x28))!=0xbf800000 ||
               *reinterpret_cast<const uint8_t*>(rsp+0x30)!=0 || *reinterpret_cast<const uint8_t*>(rsp+0x38)!=0 ||
               *reinterpret_cast<const uint32_t*>(rsp+0x40)!=0xbf800000)liftBadTarget(0x16d9920,target);
            break;
        case 0x16e3120:slot=27;event.b=b;event.c=c;break;
        case 0x160120:slot=28;event.a=0;break;
        case 0x16e7d50:slot=29;break;
        case 0x4d7000:slot=30;event.b=*reinterpret_cast<const uint32_t*>(b);break;
        case 0x15f0c0:slot=31;event.a=0;break;
        case 0x16e40e0:slot=32;event.b=b&255;break;
        case 0x162d380:slot=33;event.b=*reinterpret_cast<const uint32_t*>(b);event.c=xmm2;
            if(xmm2!=0)liftBadTarget(0x16e37f2,target);
            break;
        case 0x162d430:slot=34;event.b=uint32_t(b);event.c=*reinterpret_cast<const uint32_t*>(c);break;
        case 0x16d8a40:slot=35;break;
        case 0x1fc2c70:slot=36;break;
        case 0x15c9630:slot=37;event.a=*reinterpret_cast<const uint32_t*>(a);break;
        case 0x15d7d70:slot=38;event.b=xmm1;break;
        case 0x1630990:slot=39;event.b=b;event.c=*reinterpret_cast<const uint32_t*>(c);break;
        case 0xe89bb0:slot=40;event.b=b;break;
        case 0x1b46a50:slot=41;break;
        case 0xf2eb60:slot=42;event.a=uint32_t(a);break;
        case 0xf332e0:slot=43;event.b=b;break;
        case 0x15ca050:slot=44;event.a=*reinterpret_cast<const uint32_t*>(a);break;
        case 0x15caff0:slot=44;event.b=b;break;
        case 0x16e0140:slot=45;break;
        case 0x15ed40:slot=46;event.a=0;break;
        case 0x15f0a0:slot=47;event.a=0;break;
        case 0x164e20:slot=48;event.b=b&255;break;
        case 0x1b4adc0:slot=49;break;
        case 0x16e64a0:slot=50;event.b=b&255;break;
        case 0x15d1e30:slot=51;event.a=*reinterpret_cast<const uint32_t*>(a);
            event.b=*reinterpret_cast<const uint32_t*>(b);event.c=c&255;break;
        case 0x241a5bc:slot=52;break;
        case 0x241a624:slot=53;break;
        case 0xfffffff0:slot=54;event.b=b;break;
        case 0xffffffe0:slot=55;break;
        case 0xffffffe1:slot=56;event.b=b&255;event.c=c&255;
            if(event.b!=1 || event.c!=1)liftBadTarget(0x164ea7,target);break;
        case 0x16d3980:slot=57;event.b=b;break;
        case 0x16d3750:slot=58;event.b=b;break;
        case 0xffffffd0:slot=59;break;
        case 0xde87f0:slot=60;break;
        case 0xdf5670:slot=61;break;
        case 0xe08af0:slot=23;
            if(actualGate && event.returnSlot==G(0x16e4283))event.a=0;
            else event.b=b;
            break;
        default:liftBadTarget(0x16d9240,target);
        }
        ++state.calls[slot];events.push_back(event);
        switch(target) {
        case 0xe939c0:return state.contactAllowed;
        case 0x18a0:if(a!=0x60)liftBadTarget(0x16d936e,a);return auxiliary();
        case 0xe0b060:
            put(reinterpret_cast<void*>(a+0xc28),uint32_t(state.random&1?0:3));break;
        case 0x165a480:return state.controlAllowed &&
            *reinterpret_cast<const uint64_t*>(b+0x10d8)!=0; // Explicit controller-query inputs.
        case 0xd62460:put(reinterpret_cast<void*>(a+0x28),state.calls[slot]);break;
        case 0xdec150:return reinterpret_cast<uint64_t>(state.descriptor.data());
        case 0x1b38870:return state.rolePed;
        case 0xcd4070:
            if(uint32_t(b)!=1 && uint32_t(b)!=2 && uint32_t(b)!=5 && uint32_t(b)!=10 && uint32_t(b)!=16)
                liftBadTarget(0x16d96e4,b);
            put(reinterpret_cast<void*>(a+0x38),uint32_t(b));break;
        case 0x512292c:return state.random;
        case 0xd61d80:put(reinterpret_cast<void*>(a+0x18),uint32_t(b));break;
        case 0xd61cb0:put(reinterpret_cast<void*>(a+0x30),uint32_t(b));break;
        case 0xd618f0:return state.profileAllowed;
        case 0x1b60c10:return state.random&1;
        case 0x1b5f3d0:return (state.random>>1)&1;
        case 0x1a7060:return state.profileAllowed?4:0;
        case 0xd616b0:put(reinterpret_cast<void*>(a+0x18),uint32_t(b));break;
        case 0x4d7570:return state.roleAvailable;
        case 0x4d6cf0:return state.roleActive;
        case 0xe8de40:return (actualRoles?state.descriptorPresent:state.random%13!=0)?
            reinterpret_cast<uint64_t>(state.descriptor.data()):0;
        case 0x16e3310:return state.roleStart;
        case 0x15c95c0:put(reinterpret_cast<void*>(b),*reinterpret_cast<const uint32_t*>(state.graph.data()+0x18));break;
        case 0x15d7850:put(state.graph.data()+0x18,uint32_t(event.b));break;
        case 0xdfbec0:return reinterpret_cast<uint64_t>(state.parameters.data());
        case 0x16e3610:put(state.graph.data()+0x28,uint32_t(b));break;
        case 0x16e36a0: // Controlled required callee output, not an implementation of the helper.
            put(reinterpret_cast<void*>(a+0x276),uint8_t((*reinterpret_cast<const uint8_t*>(a+0x276)&~2u)|(state.roleHelper?2:0)));break;
        case 0x16e39e0:return (state.random>>2)&1;
        case 0x16d26b0:return (state.random>>3)&1;
        case 0x16e3120:put(reinterpret_cast<void*>(a+0x1f4),state.random);break;
        case 0x160120:return state.playerPointer;
        case 0x16e7d50:put(reinterpret_cast<void*>(b),*reinterpret_cast<const uint32_t*>(state.descriptor.data()+0x24));break;
        case 0x4d7000:return state.roleAvailable;
        case 0x15f0c0:return state.roleStart;
        case 0x16e40e0:return state.roleHelper;
        case 0x162d380:state.tagValues[0]=xmm2;break;
        case 0x162d430:state.tagValues[(event.c%7)+1]=uint32_t(b);break;
        case 0x16d8a40:return (state.random>>4)&1;
        case 0x1fc2c70:
            put(reinterpret_cast<void*>(a+0x52),uint16_t(*reinterpret_cast<const uint16_t*>(a+0x52)+1));break;
        case 0x15c9630:
            if(state.roleReset)put(reinterpret_cast<void*>(a),*reinterpret_cast<const uint32_t*>(G(0x47a0698)));
            return state.roleValid?reinterpret_cast<uint64_t>(state.cachedRole.data()):0;
        case 0x15d7d70:put(reinterpret_cast<void*>(a+0x218),xmm1);break;
        case 0x1630990:put(reinterpret_cast<void*>(b+0x21c),uint32_t(event.c));break;
        case 0xe89bb0:return state.random&255;
        case 0x1b46a50:return state.profileAllowed?reinterpret_cast<uint64_t>(state.graphOwner.data()):0;
        case 0xf2eb60:return state.roleActive?reinterpret_cast<uint64_t>(state.roleManager.data()):0;
        case 0xf332e0:return state.roleStart?reinterpret_cast<uint64_t>(state.cachedRole.data()+0x18):0;
        case 0x15ca050:
            if(state.graphReload)put(state.move.data()+0x10,reinterpret_cast<uint64_t>(state.oldGraph.data()));
            return reinterpret_cast<uint64_t>(state.parameters.data());
        case 0x15caff0:return reinterpret_cast<uint64_t>(state.graph.data());
        case 0x16e0140:
            put(state.graph.data()+0x214,uint8_t(state.roleHelper?0x10:0));break;
        case 0x15ed40:return state.gateCamera?reinterpret_cast<uint64_t>(state.roleManager.data()):0;
        case 0x15f0a0:return reinterpret_cast<uint64_t>(state.control.data());
        case 0x164e20:return state.gateCinematic;
        case 0x1b4adc0:return state.gatePed;
        case 0x16e64a0:return state.gateSeat;
        case 0x15d1e30:return state.gateLookup?reinterpret_cast<uint64_t>(state.cachedRole.data()):0;
        case 0x241a5bc:
            if(*reinterpret_cast<const uint32_t*>(a)==0)put(reinterpret_cast<void*>(a),uint32_t(0xffffffff));
            break;
        case 0x241a624:
            put(reinterpret_cast<void*>(a),uint32_t(2));put(state.tls.data()+0x634,uint32_t(2));break;
        case 0xfffffff0:return state.gateLookup;
        case 0xffffffe0:return state.cinematic.type(a);
        case 0xffffffe1:return state.cinematic.active(a);
        case 0x16d3980:return state.seatRole.firstQuery;
        case 0x16d3750:return state.seatRole.secondQuery;
        case 0xffffffd0:return state.seatRole.virtualQuery;
        case 0xde87f0:return state.seatRole.damaged;
        case 0xdf5670:return state.seatRole.blocked;
        case 0xe08af0:return state.random&1;
        }
        return state.calls[slot];
    }
    void call(LiftCpu& cpu,uint64_t target,bool imported) final {
        if(actualGate && target==gateProbe) {
            cpu.g[0]=invoke(0xfffffff0,cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],cpu.g[4],0,0);return;
        }
        if(actualCamera && (target==cameraTypeProbe || target==cameraActiveProbe)) {
            cpu.g[0]=invoke(target==cameraTypeProbe?0xffffffe0:0xffffffe1,
                cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],cpu.g[4],0,0);return;
        }
        if(actualSeatRole && target==seatRoleProbe) {
            cpu.g[0]=invoke(0xffffffd0,cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],cpu.g[4],0,0);return;
        }
        const auto rva=liftCode(target);
        if(actualHelpers && (rva==0x16e3610 || rva==0x16e36a0)) {
            boot.call(cpu,target,imported);return;
        }
        if(actualCommands && (rva==0x162d430 || rva==0x162d380)) {
            boot.call(cpu,target,imported);return;
        }
        if(actualRoles && rva==0x16e7d50) {boot.call(cpu,target,imported);return;}
        if(actualInitialize && rva==0x16e3310) {boot.call(cpu,target,imported);return;}
        if(actualGate && rva==0x16e40e0) {boot.call(cpu,target,imported);return;}
        if(actualGroups && (rva==0x15ed40 || rva==0x15d1e30)) {boot.call(cpu,target,imported);return;}
        if(actualDirector && rva==0x15f0a0) {boot.call(cpu,target,imported);return;}
        if(actualCamera && rva==0x164e20) {boot.call(cpu,target,imported);return;}
        if(actualSeatRole && rva==0x16e64a0) {boot.call(cpu,target,imported);return;}
        if(actualPersonality && rva==0x1b38870) {boot.call(cpu,target,imported);return;}
        switch(rva) {
        case 0xe939c0:case 0x18a0:case 0xe0b060:case 0x165a480:case 0xd62460:
        case 0xdec150:case 0x1b38870:case 0xcd4070:case 0x512292c:
        case 0xd61d80:case 0xd61cb0:case 0xd618f0:case 0x1b60c10:case 0x1b5f3d0:
        case 0x1a7060:case 0xd616b0:
        case 0x4d7570:case 0x4d6cf0:case 0xe8de40:case 0x16e3310:case 0x15c95c0:case 0x15d7850:
        case 0xdfbec0:case 0x16e3610:case 0x16e36a0:case 0x16e39e0:case 0x16d26b0:case 0x16e3120:
        case 0x160120:case 0x16e7d50:case 0x4d7000:case 0x15f0c0:case 0x16e40e0:
        case 0x162d380:case 0x162d430:case 0x16d8a40:case 0x1fc2c70:case 0xe08af0:case 0x15c9630:
        case 0x15d7d70:case 0x1630990:case 0xe89bb0:case 0x1b46a50:case 0xf2eb60:
        case 0xf332e0:case 0x15ca050:case 0x15caff0:case 0x16e0140:
        case 0x15ed40:case 0x15f0a0:case 0x164e20:case 0x1b4adc0:case 0x16e64a0:
        case 0x15d1e30:case 0x241a5bc:case 0x241a624:
        case 0x16d3980:case 0x16d3750:case 0xde87f0:case 0xdf5670:
            if(imported!=(rva==0x512292c))liftBadTarget(0x16d9240,rva);
            cpu.g[0]=invoke(rva,cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],cpu.g[4],
                std::bit_cast<uint32_t>(simd::cvtss_f32(cpu.x[0])),std::bit_cast<uint32_t>(simd::cvtss_f32(cpu.x[2])),
                std::bit_cast<uint32_t>(simd::cvtss_f32(cpu.x[1])));return;
        default:boot.call(cpu,target,imported);
        }
    }
};
extern "C" {
uint64_t startupLeafTarget{},startupLeafRsp{};
uint32_t startupLeafXmm0{},startupLeafXmm1{},startupLeafXmm2{};
StartupFixture* startupFixture{};
void startupNativeLeaf();
uint64_t __attribute__((ms_abi)) startupNativeBody(uint64_t a,uint64_t b,uint64_t c,uint64_t d) {
    return startupFixture->invoke(startupLeafTarget,a,b,c,d,startupLeafRsp,startupLeafXmm0,startupLeafXmm2,startupLeafXmm1);
}
}
asm(".text\n.global startupNativeLeaf\nstartupNativeLeaf:\n"
    "mov %r11,startupLeafTarget(%rip)\nmov %rsp,startupLeafRsp(%rip)\nmovd %xmm0,startupLeafXmm0(%rip)\n"
    "movd %xmm1,startupLeafXmm1(%rip)\nmovd %xmm2,startupLeafXmm2(%rip)\njmp startupNativeBody\n");
struct NativeGateThread {
    uint64_t prior{};
    bool active{};
    explicit NativeGateThread(uint8_t* teb):active(teb!=nullptr) {
        if(active && (syscall(SYS_arch_prctl,ARCH_GET_GS,&prior)!=0 ||
                      syscall(SYS_arch_prctl,ARCH_SET_GS,teb)!=0))std::abort();
    }
    ~NativeGateThread() {if(active && syscall(SYS_arch_prctl,ARCH_SET_GS,prior)!=0)std::abort();}
};
int startupChecks(pe::Image& image,uint64_t cases,bool roles=false,bool helpers=false,bool packets=false,bool selection=false,bool initialize=false,bool gate=false,bool groups=false,bool director=false,bool camera=false,bool seatRole=false,bool personality=false) {
    // Controller query and transition inputs are explicit. Actual ctor, seat lookup and registry are unmodified.
    constexpr std::array<std::pair<uint32_t,uint32_t>,34> callees{{
        {0x16d92e3,0xe939c0},{0x16d931c,0xdec150},{0x16d936e,0x18a0},{0x16d93d3,0xe0b060},
        {0x16d9413,0x165a480},{0x16d94a0,0x165a480},{0x16d9607,0xd62460},
        {0x16d969c,0xdec150},{0x16d96b0,0x1b38870},{0x16d96e4,0xcd4070},{0,0x512292c},
        {0x16d947d,0xd61d80},{0x16d94f6,0xd61d80},{0x16d954c,0xd61d80},{0x16d955d,0xd61cb0},
        {0x16d9565,0xd618f0},{0x16d957a,0x1b60c10},{0x16d959a,0x1b5f3d0},
        {0x16d95c4,0x1a7060},{0x16d95f6,0xd616b0},
        {0x16d9339,0x16e3120},{0x16d9749,0x4d7570},{0x16d9772,0x4d6cf0},{0x16d9789,0xe8de40},
        {0x16d9797,0x16e3310},{0x16d97e0,0x15c95c0},{0x16d980d,0x15d7850},{0x16d9819,0xdfbec0},
        {0x16d982a,0x16e3610},{0x16d9837,0x1b60c10},{0x16d9859,0x1b5f3d0},{0x16d9876,0x16e36a0},
        {0x16d98ab,0x16e39e0},{0x16d9920,0x16d26b0}}};
    std::vector<std::pair<uint32_t,uint32_t>> patches;
    for(auto item:callees)
        if((!helpers || (item.second!=0x16e3610 && item.second!=0x16e36a0)) &&
           (!initialize || item.second!=0x16e3310) && (!personality || item.second!=0x1b38870))patches.push_back(item);
    if(helpers) {
        constexpr std::array<std::pair<uint32_t,uint32_t>,20> helperCallees{{
            {0x16e3655,0xe08af0},{0x16e3691,0x162d430},{0x16e36b3,0x160120},{0x16e37ba,0x160120},
            {0x16e3705,0x1b60c10},{0x16e3726,0x1b5f3d0},{0x16e3735,0x16e7d50},{0x16e3767,0x4d7000},
            {0x16e3774,0x15f0c0},{0x16e3790,0x16e40e0},{0x16e37f2,0x162d380},
            {0x16e3854,0x15c95c0},{0x16e3886,0x15d7850},{0x16e3893,0x1b60c10},{0x16e38b0,0x1b5f3d0},
            {0x16e38c8,0x162d430},{0x16e38e0,0x162d430},{0x16e38ef,0x16d8a40},{0x16e3900,0x162d430},
            {0x16e3947,0x1fc2c70}}};
        for(auto item:helperCallees)
            if((!packets || (item.second!=0x162d430 && item.second!=0x162d380)) &&
               (!selection || item.second!=0x16e7d50) && (!gate || item.second!=0x16e40e0))patches.push_back(item);
        if(packets) {
            constexpr std::array<std::pair<uint32_t,uint32_t>,3> packetCallees{{
                {0x162d46d,0x1fc2c70},{0x162d4b6,0x1fc2c70},{0x162d3bc,0x1fc2c70}}};
            patches.insert(patches.end(),packetCallees.begin(),packetCallees.end());
        }
    }
    if(selection) {
        constexpr std::array<std::pair<uint32_t,uint32_t>,4> roleCallees{{
            {0x16e7d72,0xe8de40},{0x16e7da4,0x1b38870},{0x16e7de1,0x15c9630},{0x16e7e26,0x4d7570}}};
        for(auto item:roleCallees)if(!personality || item.second!=0x1b38870)patches.push_back(item);
    }
    if(initialize) {
        constexpr std::array<std::pair<uint32_t,uint32_t>,8> initializeCallees{{
            {0x16e3373,0x15d7d70},{0x16e3383,0x1630990},{0x16e339d,0xe89bb0},
            {0x16e346f,0x1b46a50},{0x16e3483,0xf2eb60},{0x16e3493,0xf332e0},
            {0x16e34ac,0x15ca050},{0x16e34ed,0x15caff0}}};
        patches.insert(patches.end(),initializeCallees.begin(),initializeCallees.end());
        for(auto item:std::array<std::pair<uint32_t,uint32_t>,2>{{{0x16e33fb,0x1fc2c70},{0x16e35ae,0xdfbec0}}})
            patches.push_back(item);
        // Actual AA vf118 is16e0140; its native-frame service is controlled, not the different vfa8 body16d7130.
        patches.emplace_back(0xffffffff,0x16e0140);
    }
    if(gate) {
        constexpr std::array<std::pair<uint32_t,uint32_t>,13> gateCallees{{
            {0x16e40ee,0x15ed40},{0x16e40f6,0x15f0a0},{0x16e4100,0x164e20},
            {0x16e4126,0x1b5f3d0},{0x16e4172,0x1b4adc0},{0x16e41a7,0x1b38870},
            {0x16e41b0,0x160120},{0x16e41f2,0x160120},{0x16e41bf,0x16e64a0},
            {0x16e427e,0xe08af0},{0x16e42df,0x15d1e30},{0x16e42f9,0x241a5bc},{0x16e4318,0x241a624}}};
        for(auto item:gateCallees)
            if((!groups || (item.second!=0x15ed40 && item.second!=0x15d1e30)) &&
               (!director || item.second!=0x15f0a0) && (!camera || item.second!=0x164e20) &&
               (!seatRole || item.second!=0x16e64a0) && (!personality || item.second!=0x1b38870))patches.push_back(item);
        patches.emplace_back(0xfffffffe,0xfffffff0); // Controlled virtual camera service, not a runtime class.
    }
    if(camera) {
        patches.emplace_back(0xfffffffd,0xffffffe0);patches.emplace_back(0xfffffffc,0xffffffe1);
    }
    if(seatRole) {
        constexpr std::array<std::pair<uint32_t,uint32_t>,9> required{{
            {0x16e65b8,0xe8de40},{0x16e65d8,0x1b60c10},{0x16e65eb,0xe89bb0},
            {0x16e663a,0x16d3980},{0x16e6649,0x16d3750},{0x16e6718,0xde87f0},
            {0x16e6728,0xdf5670},{0x16e6741,0x241a5bc},{0x16e6764,0x241a624}}};
        patches.insert(patches.end(),required.begin(),required.end());
        patches.emplace_back(0xfffffffb,0xffffffd0);
    }
    auto* thunks=static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(image.base+image.size+0x100000),
        4096,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0));
    if(thunks==MAP_FAILED)return 2;
    uint64_t cameraProbe{},typeProbe{},activeProbe{},seatProbe{};
    for(size_t n=0;n<patches.size();++n) {
        const auto [site,target]=patches[n];
        uint8_t code[]{0x49,0xbb,0,0,0,0,0,0,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
        put(code+2,uint64_t(target));put(code+12,reinterpret_cast<uint64_t>(&startupNativeLeaf));
        std::memcpy(thunks+32*n,code,sizeof code);
        if(site==0xfffffffe)cameraProbe=uint64_t(thunks+32*n);
        else if(site==0xfffffffd)typeProbe=uint64_t(thunks+32*n);
        else if(site==0xfffffffc)activeProbe=uint64_t(thunks+32*n);
        else if(site==0xfffffffb)seatProbe=uint64_t(thunks+32*n);
        else if(site==0xffffffff)std::memcpy(reinterpret_cast<void*>(image.va(target)),code,sizeof code);
        else if(!site)put(reinterpret_cast<void*>(image.va(target)),uint64_t(thunks+32*n));
        else {
            auto* instruction=reinterpret_cast<uint8_t*>(image.va(site));
            if(*instruction!=(site==0x16e3691?0xe9:0xe8))return 2;
            put(instruction+1,int32_t(uint64_t(thunks+32*n)-uint64_t(instruction+5)));
        }
    }
    // Original startup's actual transition input flag, not a code patch or inferred runtime value.
    put(reinterpret_cast<void*>(image.va(0x47b5970)),uint8_t(1));
    put(reinterpret_cast<void*>(image.va(0x2e97430)),uint64_t(0));
    StartupFixture fixture;startupFixture=&fixture;fixture.actualHelpers=helpers;fixture.actualCommands=packets;
    fixture.actualRoles=selection;
    fixture.actualInitialize=initialize;
    fixture.actualGate=gate;fixture.gateProbe=cameraProbe;fixture.actualGroups=groups;fixture.actualDirector=director;fixture.actualCamera=camera;
    fixture.cameraTypeProbe=typeProbe;fixture.cameraActiveProbe=activeProbe;
    fixture.actualSeatRole=seatRole;fixture.seatRoleProbe=seatProbe;fixture.actualPersonality=personality;
    NativeGateThread nativeThread(gate?fixture.state.teb.data():nullptr);
    std::optional<tse::NativeTebScope> borrowedThread;
    if(gate)borrowedThread.emplace(fixture.state.teb.data());
    tse::traffic::TrafficServiceScope serviceScope(fixture);
    tse::veh::BootVehicleBindings vehicleBindings(fixture);
    using NativeCtor=void*(__attribute__((ms_abi)) *)(void*,void*,void*);
    using NativeStart=uint32_t(__attribute__((ms_abi)) *)(void*);
    const auto nativeAA=reinterpret_cast<NativeCtor>(image.va(0x16d6950));
    const auto nativeAux=reinterpret_cast<NativeCtor>(image.va(0x16f2a10));
    const auto nativeStart=reinterpret_cast<NativeStart>(image.va(0x16d9240));
    using NativeControl=void(__attribute__((ms_abi)) *)(void*,uint32_t);
    using NativeSync=void(__attribute__((ms_abi)) *)(void*);
    const auto nativeControl=reinterpret_cast<NativeControl>(image.va(0x16e3610));
    const auto nativeSync=reinterpret_cast<NativeSync>(image.va(0x16e36a0));
    using NativeBool=void(__attribute__((ms_abi)) *)(void*,uint32_t,const uint32_t*);
    using NativeFloat=void(__attribute__((ms_abi)) *)(void*,const uint32_t*,float);
    const auto nativeBool=reinterpret_cast<NativeBool>(image.va(0x162d430));
    const auto nativeFloat=reinterpret_cast<NativeFloat>(image.va(0x162d380));
    using NativeRole=uint32_t*(__attribute__((ms_abi)) *)(void*,uint32_t*);
    const auto nativeRole=reinterpret_cast<NativeRole>(image.va(0x16e7d50));
    using NativeInitialize=uint32_t(__attribute__((ms_abi)) *)(void*,void*);
    const auto nativeInitialize=reinterpret_cast<NativeInitialize>(image.va(0x16e3310));
    using NativeGate=uint32_t(__attribute__((ms_abi)) *)(void*,uint32_t);
    const auto nativeGate=reinterpret_cast<NativeGate>(image.va(0x16e40e0));
    const auto nativeSeatRole=reinterpret_cast<NativeGate>(image.va(0x16e64a0));
    using NativePersonality=uint64_t(__attribute__((ms_abi)) *)(void*);
    const auto nativePersonality=reinterpret_cast<NativePersonality>(image.va(0x1b38870));
    using NativeGroup=uint64_t(__attribute__((ms_abi)) *)(const uint32_t*,const uint32_t*,uint32_t);
    const auto nativeGroup=reinterpret_cast<NativeGroup>(image.va(0x15d1e30));
    using NativeCamera=uint64_t(__attribute__((ms_abi)) *)(void*,uint32_t);
    const auto nativeCamera=reinterpret_cast<NativeCamera>(image.va(0x164e20));
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x100+8);
    std::mt19937_64 random(0x16d9240);
    uint64_t checks=0,allocations=0,prior=0,early=0,drivers=0,timers=0,baseTransitions=0;
    std::array<uint64_t,7> controllerCalls{};
    std::array<uint64_t,12> roleCalls{};
    std::array<uint64_t,9> helperCalls{};
    uint64_t helperChecks=0,commands=0,packetChecks=0,packetAppends=0,packetGrowth=0;
    uint64_t selectionChecks=0,validations=0,cached=0,fallback=0;
    std::array<uint64_t,6> outputAliases{};
    uint64_t initializeChecks=0,initialized=0,initializationAppends=0,initializationFrames=0;
    std::array<uint64_t,7> initializeCalls{};
    uint64_t gateChecks=0,gatePositive=0;
    std::array<uint64_t,9> gateCalls{};
    uint64_t groupChecks=0,groupHits=0,groupMissing=0,groupCachedWrites=0,groupAliases=0,groupParentHits=0;
    uint64_t cameraChecks=0,cameraPositive=0,cameraTypes=0,cameraActivities=0,cameraIndexChanges=0;
    uint64_t seatChecks=0,seatPositive=0,seatEarly=0,seatCold=0,seatGroupWrites=0;
    std::array<uint64_t,5> seatCalls{};
    uint64_t personalityChecks=0,personalityMocks=0;
    std::array<uint64_t,256> personalityValues{};
    for(uint64_t i=0;i<cases;++i) {
        fixture.state={};
        for(auto& byte:fixture.state.task)byte=uint8_t(random());
        for(auto& byte:fixture.state.ped)byte=uint8_t(random());
        for(auto& byte:fixture.state.vehicle)byte=uint8_t(random());
        for(auto& byte:fixture.state.auxiliary)byte=uint8_t(random());
        initializeReferencePool(image,fixture.state.references,random(),i);
        const auto task=fixture.task(),ped=reinterpret_cast<uint64_t>(fixture.state.ped.data());
        const auto vehicle=reinterpret_cast<uint64_t>(fixture.state.vehicle.data());
        put(fixture.state.ped.data()+8,uint16_t(0xffff));put(fixture.state.vehicle.data()+8,uint16_t(0xffff));
        nativeAA(reinterpret_cast<void*>(task),reinterpret_cast<void*>(vehicle),nullptr);
        put(reinterpret_cast<void*>(task+0x10),ped);
        put(fixture.state.ped.data()+0xd0,i&1?reinterpret_cast<uint64_t>(fixture.state.physics.data()):uint64_t(0));
        put(fixture.state.vehicle.data()+0xd0,i&2?reinterpret_cast<uint64_t>(fixture.state.physics.data()):uint64_t(0));
        fixture.state.physics[0x4b]=uint8_t((i/4)&1);
        put(fixture.state.vehicle.data()+0xc28,uint32_t(i%17));
        fixture.state.vehicle[0xca0]=uint8_t(i%3);
        fixture.state.vehicle[0xca1]=uint8_t(int(i/3%3)-1);
        for(unsigned n=0;n<2;++n)put(fixture.state.vehicle.data()+0xca8+8*n,(i+n)%4?ped:uint64_t(0));
        const auto control=reinterpret_cast<uint64_t>(fixture.state.control.data());
        put(fixture.state.ped.data()+0x10d8,i%3?control:uint64_t(0));
        put(fixture.state.ped.data()+0x20,reinterpret_cast<uint64_t>(fixture.state.pedModel.data()));
        put(fixture.state.vehicle.data()+0x20,reinterpret_cast<uint64_t>(fixture.state.vehicleModel.data()));
        const std::array<uint32_t,4> modelHashes{0x12345678,0x23456789,0x3456789a,0xabcdef01};
        put(reinterpret_cast<void*>(image.va(0x4714e70)),modelHashes[0]);
        put(reinterpret_cast<void*>(image.va(0x4714e60)),modelHashes[1]);
        put(reinterpret_cast<void*>(image.va(0x4714e50)),modelHashes[2]);
        put(fixture.state.pedModel.data()+0x18,modelHashes[(i/17)%4]);
        fixture.state.vehicleModel[0x586]=i%5?0x20:0;
        constexpr std::array<int32_t,4> actions{-1,11,23,16};
        put(fixture.state.control.data()+0x18,actions[(i/23)%4]);
        fixture.state.controlAllowed=(i/31)%2;
        fixture.state.profileAllowed=(i/37)%2;
        put(fixture.state.descriptor.data()+0x24,uint32_t(random()));
        fixture.state.random=uint32_t(random()&0x7fff);fixture.state.contactAllowed=i%7;
        if(roles) {
            // Explicit role/resource/graph inputs; these are not runtime defaults or recorded snapshots.
            put(reinterpret_cast<void*>(image.va(0x47b5970)),uint8_t(i%11==0));
            put(reinterpret_cast<void*>(image.va(0x47b4fe9)),uint8_t(i%29==0));
            put(reinterpret_cast<void*>(image.va(0x29cb211)),uint8_t(i%31==0));
            put(reinterpret_cast<void*>(image.va(0x3d7a2e8)),reinterpret_cast<uint64_t>(fixture.state.roleManager.data()));
            const auto defaultRole=*reinterpret_cast<const uint32_t*>(image.va(0x47a0698));
            put(fixture.state.descriptor.data()+0x24,i%17?uint32_t(0x7a3158c2):defaultRole);
            fixture.state.descriptor[0x3d]=uint8_t(i%5?2:0);
            fixture.state.descriptor[0x3f]=uint8_t(i%7?0:2);
            put(fixture.state.descriptor.data()+0x10,i%3?reinterpret_cast<uint64_t>(fixture.state.role.data()):uint64_t(0));
            put(fixture.state.role.data()+8,reinterpret_cast<uint64_t>(fixture.state.descriptor.data()+0x24));
            put(reinterpret_cast<void*>(task+0x1a0),reinterpret_cast<uint64_t>(fixture.state.move.data()));
            put(fixture.state.move.data()+0x10,i%7?reinterpret_cast<uint64_t>(fixture.state.graph.data()):uint64_t(0));
            put(fixture.state.graph.data()+0x18,i%3?defaultRole:uint32_t(0x617298bf));
            put(fixture.state.parameters.data()+0x28,uint32_t((i%2)<<13));
            fixture.state.ped[0x1090]=uint8_t(i%4);
            constexpr std::array<uint32_t,5> heights{0,0x3f800000,0xbf800000,0x7fc00001,0x7f800000};
            put(fixture.state.ped.data()+0x280,heights[(i/13)%heights.size()]);
            fixture.state.roleAvailable=(i/41)%2;
            fixture.state.roleActive=(i/43)%2;
            fixture.state.roleStart=(i/47)%2;
            fixture.state.roleHelper=(i/53)%2;
        }
        if(helpers) {
            const auto player=reinterpret_cast<uint64_t>(fixture.state.player.data());
            fixture.state.playerPointer=i%7?i%5?ped:player:uint64_t(0);
            auto* activePlayer=reinterpret_cast<uint8_t*>(fixture.state.playerPointer?fixture.state.playerPointer:ped);
            activePlayer[0x144b]=uint8_t(i%3?0x40:0);
            put(activePlayer+0x1530,i%11?vehicle:uint64_t(0));
            put(activePlayer+0x14d4,uint32_t((i%2)<<19));
            put(reinterpret_cast<void*>(image.va(0x434a958)),reinterpret_cast<uint64_t>(fixture.state.playerManager.data()));
            put(fixture.state.playerManager.data()+8,i%13?player:ped);
            put(fixture.state.graph.data()+8,uint32_t(i%2));
            auto* segment=fixture.state.graph.data()+0x10+0x80*(i%2);
            put(segment,reinterpret_cast<uint64_t>(fixture.state.commands.data()));
            put(segment+0x40,int32_t(1));
            put(segment+0x50,uint16_t(i%3));
            put(segment+0x52,uint16_t(i%3+(i%5?1:0)));
            put(fixture.state.commands.data(),uint16_t(i%4));
        }
        if(selection) {
            const auto defaultRole=*reinterpret_cast<const uint32_t*>(image.va(0x47a0698));
            put(reinterpret_cast<void*>(task+0x248),i%3?reinterpret_cast<uint64_t>(fixture.state.cachedRole.data()):uint64_t(0));
            put(fixture.state.cachedRole.data()+4,i%5?uint32_t(0x193d658b):defaultRole);
            put(fixture.state.role.data()+0x18,i%7?uint32_t(0x8429c731):defaultRole);
            put(fixture.state.role.data()+8,reinterpret_cast<uint64_t>(fixture.state.role.data()+0x18));
            fixture.state.roleValid=(i/11)%2;fixture.state.roleReset=i%19==0;
            fixture.state.rolePed=i%23==0;fixture.state.descriptorPresent=i%13!=0;
        }
        if(initialize) {
            // Explicit profile/owner inputs; AA vf118 frame output is a required controlled service.
            put(fixture.state.ped.data()+0x1530,uint64_t(0));put(fixture.state.ped.data()+0x10a8,uint64_t(0));
            put(fixture.state.ped.data()+0x50,reinterpret_cast<uint64_t>(fixture.state.graphOwner.data()));
            put(fixture.state.graphOwner.data()+0x40,reinterpret_cast<uint64_t>(fixture.state.roleManager.data()));
            put(fixture.state.graphOwner.data()+0x100,uint32_t(i%4?0x19726384:0));
            put(fixture.state.move.data(),reinterpret_cast<uint64_t>(fixture.state.graphOwner.data()));
            put(fixture.state.move.data()+8,uint32_t(i%7));
            constexpr std::array<uint32_t,6> rates{0,0x80000000,0x3f800000,0xbf800000,0x7fc12345,0x7f800000};
            put(fixture.state.move.data()+0xc,rates[(i/13)%rates.size()]);
            if(i%3==0)put(fixture.state.move.data()+0x10,uint64_t(0));
            fixture.state.graph[0x214]=i%11?0:0x10;
            put(fixture.state.graph.data()+0x210,uint32_t(1));
            put(fixture.state.oldGraph.data()+0x210,uint32_t(2)); // Nonlast owner; virtual graph destruction remains external.
            fixture.state.graphReload=i%5==0;
            put(fixture.state.cachedRole.data()+0x20,uint32_t((i%3)<<1));
            constexpr std::array<uint32_t,6> flags{0,1<<8,1<<9,(1<<10)|(1<<14),1<<19,0xffffffff};
            put(fixture.state.descriptor.data()+0x3c,flags[(i/17)%flags.size()]);
            put(fixture.state.parameters.data()+0x28,uint32_t((i%2)<<22));
        }
        if(gate) {
            put(fixture.state.teb.data()+0x58,reinterpret_cast<uint64_t>(fixture.state.tlsSlots.data()));
            fixture.state.tlsSlots.fill(reinterpret_cast<uint64_t>(fixture.state.tls.data()));
            put(reinterpret_cast<void*>(image.va(0x2e97518)),uint32_t(2+i%4));
            fixture.state.guard=i%3?2:0;
            put(fixture.state.tls.data()+0x634,i%3?uint32_t(3):uint32_t(0xffffffff));
            fixture.state.cachedGroup=uint32_t(0x82519374);
            fixture.state.cameraVtable[5]=cameraProbe;
            put(fixture.state.roleManager.data(),reinterpret_cast<uint64_t>(fixture.state.cameraVtable.data()));
            fixture.state.gateCamera=i%5!=0;fixture.state.gateCinematic=(i/5)%2;
            fixture.state.gatePed=i%7!=0;fixture.state.gateSeat=(i/7)%2;fixture.state.gateLookup=(i/11)%2;
            fixture.state.ped[0x14d6]=i%3?8:0;fixture.state.ped[0x1476]=i%4?0:0x60;
            fixture.state.ped[0x1470]=i%7?0:0x80;fixture.state.ped[0x14b9]=i%5?0:0x80;
            constexpr std::array<uint32_t,6> durations{0,0x80000000,0x3f800000,0xbf800000,0x7fc12345,0x7f800000};
            put(reinterpret_cast<void*>(task+0x1fc),durations[(i/13)%durations.size()]);
            if(groups)fixture.state.animationGroups.initialize(i);
            if(camera)fixture.state.cinematic.initialize(i,typeProbe,activeProbe,cameraProbe);
            if(seatRole)fixture.state.seatRole.initialize(i,ped,seatProbe);
            if(personality) {
                // Native personality index is authored model metadata; only this test supplies a bounded table.
                constexpr std::array<uint8_t,8> bytes{0,1,2,0x7f,0x80,0xfe,0xff,0x42};
                for(size_t n=0;n<fixture.state.personalities.size();++n)
                    fixture.state.personalities[n][0x7c]=bytes[(i/8+n)%bytes.size()];
                put(fixture.state.pedModel.data()+0x14a,uint16_t(i%fixture.state.personalities.size()));
                put(fixture.state.playerModel.data()+0x14a,uint16_t((i/7)%fixture.state.personalities.size()));
                put(fixture.state.player.data()+0x20,reinterpret_cast<uint64_t>(fixture.state.playerModel.data()));
            }
            fixture.restoreGateGlobals();
        }
        put(reinterpret_cast<void*>(image.va(0x2e97268)),uint32_t(random()));
        if(i%4==0) {
            ++prior;
            nativeAux(reinterpret_cast<void*>(fixture.auxiliary()+0x10),reinterpret_cast<void*>(vehicle),
                      reinterpret_cast<void*>(ped));
            put(reinterpret_cast<void*>(task+0x250),fixture.auxiliary());
        }
        const auto before=fixture.state;fixture.events.clear();
        const auto result=nativeStart(reinterpret_cast<void*>(task));fixture.captureGateGlobals();
        const auto after=fixture.state;const auto events=fixture.events;
        if(personality)personalityMocks+=after.calls[6];
        allocations+=after.calls[1];early+=!after.calls[7];baseTransitions+=after.calls[7];
        timers+=after.calls[8];drivers+=after.vehicle[0xae8]!=before.vehicle[0xae8];
        for(size_t n=0;n<controllerCalls.size();++n)controllerCalls[n]+=after.calls[n+9];
        for(size_t n=0;n<roleCalls.size();++n)roleCalls[n]+=after.calls[n+16];
        for(unsigned route=0;route<3;++route) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();uint32_t got;
            if(route==0)got=tse::veh::initializeDrivingAA(rsp,task);
            else {
                tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;
                const auto target=route==1?0x16d9240:0x16d8e20;
                if(route==2)regs.gpr[8]=1; // Actual outer state0/stage1 calls the new startup body.
                tse::boot::runCallback(rsp,G(target),regs);if(regs.gpr[4]!=rsp)return 1;
                got=uint32_t(regs.gpr[0]);
            }
            fixture.captureGateGlobals();checks+=3;
            if(got!=result || fixture.state!=after || fixture.events!=events) {
                std::fprintf(stderr,"AA startup case%llu route%u return/state/registry/services differs\n",
                    (unsigned long long)i,route);return 1;
            }
        }
        if(selection) {
            fixture.state=before;fixture.events.clear();
            if(i%7==0)put(reinterpret_cast<void*>(task+0x1a8),uint64_t(0));
            std::array<uint32_t*,6> outputs{
                reinterpret_cast<uint32_t*>(fixture.state.role.data()+0x38),
                reinterpret_cast<uint32_t*>(fixture.state.cachedRole.data()+4),
                reinterpret_cast<uint32_t*>(fixture.state.descriptor.data()+0x24),
                reinterpret_cast<uint32_t*>(fixture.state.graph.data()+0x18),
                reinterpret_cast<uint32_t*>(task+0x238),reinterpret_cast<uint32_t*>(task+0x248)};
            auto* output=outputs[i%outputs.size()];++outputAliases[i%outputs.size()];
            const auto selectionBefore=fixture.state;
            if(nativeRole(reinterpret_cast<void*>(task),output)!=output)return 1;
            const auto selectionAfter=fixture.state;const auto selectionEvents=fixture.events;
            validations+=selectionAfter.calls[37];
            if(*output==uint32_t(0x193d658b))++cached;else ++fallback;
            for(unsigned route=0;route<2;++route) {
                fixture.state=selectionBefore;fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=task;cpu.g[2]=reinterpret_cast<uint64_t>(output);
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x16e7d50));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;regs.gpr[2]=cpu.g[2];
                    tse::boot::runCallback(rsp,G(0x16e7d50),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                selectionChecks+=4;
                if(cpu.g[0]!=reinterpret_cast<uint64_t>(output) || cpu.g[4]!=rsp ||
                   fixture.state!=selectionAfter || fixture.events!=selectionEvents) {
                    std::fprintf(stderr,"AA role selection case%llu route%u return/stack/state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(initialize) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            const auto descriptor=i%7?reinterpret_cast<uint64_t>(fixture.state.descriptor.data()):uint64_t(0);
            const auto initializedResult=nativeInitialize(reinterpret_cast<void*>(task),reinterpret_cast<void*>(descriptor));
            fixture.captureGateGlobals();const auto initializedAfter=fixture.state;const auto initializedEvents=fixture.events;
            initialized+=initializedResult!=0;
            initializationFrames+=initializedAfter.calls[45];
            initializationAppends+=*reinterpret_cast<const uint16_t*>(initializedAfter.commands.data())-
                *reinterpret_cast<const uint16_t*>(before.commands.data());
            for(size_t n=0;n<initializeCalls.size();++n)initializeCalls[n]+=initializedAfter.calls[n+38];
            for(unsigned route=0;route<2;++route) {
                fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=task;cpu.g[2]=descriptor;
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x16e3310));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;regs.gpr[2]=descriptor;
                    tse::boot::runCallback(rsp,G(0x16e3310),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                fixture.captureGateGlobals();initializeChecks+=3;
                if(uint32_t(cpu.g[0])!=initializedResult || cpu.g[4]!=rsp ||
                   fixture.state!=initializedAfter || fixture.events!=initializedEvents) {
                    std::fprintf(stderr,"AA graph initialization case%llu route%u result/stack/state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(helpers)for(auto target:{0x16e3610u,0x16e36a0u}) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            constexpr std::array<uint32_t,6> values{0,1,2,3,0xffffffff,0x80000000};
            const auto value=values[(i/17)%values.size()];
            if(target==0x16e3610)nativeControl(reinterpret_cast<void*>(task),value);
            else nativeSync(reinterpret_cast<void*>(task));
            fixture.captureGateGlobals();const auto helperAfter=fixture.state;const auto helperEvents=fixture.events;
            commands+=*reinterpret_cast<const uint16_t*>(helperAfter.commands.data())-
                *reinterpret_cast<const uint16_t*>(before.commands.data());
            for(size_t n=0;n<helperCalls.size();++n)helperCalls[n]+=helperAfter.calls[n+28];
            for(unsigned route=0;route<2;++route) {
                fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();put(reinterpret_cast<void*>(rsp),uint64_t(0));
                if(route==0) {
                    LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=task;cpu.g[2]=value;
                    tse::traffic::SeatedTaskCall(cpu,G(target));if(cpu.g[4]!=rsp)return 1;
                } else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;regs.gpr[2]=value;
                    tse::boot::runCallback(rsp,G(target),regs);if(regs.gpr[4]!=rsp)return 1;
                }
                fixture.captureGateGlobals();helperChecks+=3;
                if(fixture.state!=helperAfter || fixture.events!=helperEvents) {
                    std::fprintf(stderr,"AA animation helper%llx case%llu route%u whole-state/order differs\n",
                        (unsigned long long)target,(unsigned long long)i,route);return 1;
                }
            }
        }
        if(gate) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            if(i%13==0)put(reinterpret_cast<void*>(task+0x1a8),uint64_t(0));
            const auto gateBefore=fixture.state;
            constexpr std::array<uint32_t,6> values{0,1,2,0x100,0xffffffff,0x80000000};
            const auto value=values[(i/17)%values.size()];
            const auto expected=nativeGate(reinterpret_cast<void*>(task),value);
            fixture.captureGateGlobals();const auto gateAfter=fixture.state;const auto gateEvents=fixture.events;
            gatePositive+=(expected&255)!=0;
            for(size_t n=0;n<gateCalls.size();++n)gateCalls[n]+=gateAfter.calls[n+46];
            for(unsigned route=0;route<2;++route) {
                fixture.state=gateBefore;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=task;cpu.g[2]=value;
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x16e40e0));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;regs.gpr[2]=value;
                    tse::boot::runCallback(rsp,G(0x16e40e0),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                fixture.captureGateGlobals();gateChecks+=4;
                if(uint32_t(cpu.g[0])!=expected || cpu.g[4]!=rsp || fixture.state!=gateAfter || fixture.events!=gateEvents) {
                    std::fprintf(stderr,"AA gate case%llu route%u return/stack/TLS-state/globals/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(camera) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            constexpr std::array<uint32_t,6> flags{0,1,2,0x100,0xffffffff,0x80000000};
            const auto flag=flags[(i/17)%flags.size()];
            const auto expected=nativeCamera(fixture.state.cinematic.director.data(),flag);
            const auto cameraAfter=fixture.state;const auto cameraEvents=fixture.events;
            cameraPositive+=(expected&255)!=0;cameraTypes+=cameraAfter.calls[55];cameraActivities+=cameraAfter.calls[56];
            cameraIndexChanges+=*reinterpret_cast<const int32_t*>(before.cinematic.director.data()+0x384)!=
                *reinterpret_cast<const int32_t*>(cameraAfter.cinematic.director.data()+0x384);
            for(unsigned route=0;route<2;++route) {
                fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=reinterpret_cast<uint64_t>(fixture.state.cinematic.director.data());
                cpu.g[2]=flag;
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x164e20));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=cpu.g[1];regs.gpr[2]=flag;
                    tse::boot::runCallback(rsp,G(0x164e20),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                cameraChecks+=4;
                if(cpu.g[0]!=expected || cpu.g[4]!=rsp || fixture.state!=cameraAfter || fixture.events!=cameraEvents) {
                    std::fprintf(stderr,"cinematic query case%llu route%u raw-return/stack/state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(seatRole) {
            fixture.state=before;fixture.events.clear();
            auto& input=fixture.state.seatRole;
            fixture.state.animationGroups.initialize(i,true);
            // Each entry starts from its own explicit timer/seat/mode inputs; native ctor and body stay intact.
            constexpr std::array<uint32_t,8> elapsed{0,1,499,500,501,0x7fffffff,0xfffffffe,0xffffffff};
            const auto now=*reinterpret_cast<const uint32_t*>(image.va(0x2e97268));
            put(reinterpret_cast<void*>(task+0x23c),uint32_t(now-elapsed[i%elapsed.size()]));
            constexpr std::array<int8_t,7> modes{-1,0,1,10,13,127,-128};
            put(reinterpret_cast<void*>(task+0x36),modes[(i/7)%modes.size()]);
            put(reinterpret_cast<void*>(task+0x276),uint8_t((i/13)%2?2:0));
            if(i%17==0)put(reinterpret_cast<void*>(task+0x1a8),uint64_t(0));
            fixture.state.ped[0x144b]=uint8_t(i%7?0x40:0);
            put(fixture.state.ped.data()+0x1530,i%11?reinterpret_cast<uint64_t>(input.vehicle.data()):uint64_t(0));
            const auto defaultRole=*reinterpret_cast<const uint32_t*>(image.va(0x47a0698));
            put(fixture.state.descriptor.data()+0x20,i%19?uint32_t(0x193d658b):defaultRole);
            constexpr std::array<uint32_t,9> rates{0,0x80000000,1,0x3eaaaaab,0x3f800000,0xbf800000,0x7f800000,0x7fc12345,0x7f812345};
            put(reinterpret_cast<void*>(task+0x3c),rates[(i/31)%rates.size()]);
            put(fixture.state.tls.data()+0x634,i%5?uint32_t(3):uint32_t(0xffffffff));
            fixture.restoreGateGlobals();const auto seatBefore=fixture.state;
            constexpr std::array<uint32_t,6> flags{0,1,2,0x100,0xffffffff,0x80000000};
            const auto flag=flags[(i/17)%flags.size()];
            const auto expected=nativeSeatRole(reinterpret_cast<void*>(task),flag);
            fixture.captureGateGlobals();const auto seatAfter=fixture.state;const auto seatEvents=fixture.events;
            seatPositive+=(expected&255)!=0;seatEarly+=elapsed[i%elapsed.size()]<500;
            seatCold+=seatAfter.calls[52];seatGroupWrites+=seatBefore.seatRole.cachedGroup!=seatAfter.seatRole.cachedGroup;
            for(size_t n=0;n<seatCalls.size();++n)seatCalls[n]+=seatAfter.calls[n+57];
            for(unsigned route=0;route<2;++route) {
                fixture.state=seatBefore;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=task;cpu.g[2]=flag;
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x16e64a0));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=task;regs.gpr[2]=flag;
                    tse::boot::runCallback(rsp,G(0x16e64a0),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                fixture.captureGateGlobals();seatChecks+=4;
                if(uint32_t(cpu.g[0])!=expected || cpu.g[4]!=rsp || fixture.state!=seatAfter || fixture.events!=seatEvents) {
                    std::fprintf(stderr,"seat-role query case%llu route%u raw-return/stack/TLS/state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(personality) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            const auto input=i%2?ped:reinterpret_cast<uint64_t>(fixture.state.player.data());
            const auto expected=nativePersonality(reinterpret_cast<void*>(input));
            const auto personalityAfter=fixture.state;const auto personalityEvents=fixture.events;
            if(expected>255)return 1;++personalityValues[expected];
            for(unsigned route=0;route<2;++route) {
                fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[1]=input;cpu.g[4]=rsp;
                if(route==0)fixture.boot.call(cpu,G(0x1b38870),false);
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=input;
                    tse::boot::runCallback(rsp,G(0x1b38870),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                personalityChecks+=4;personalityMocks+=fixture.state.calls[6];
                if(cpu.g[0]!=expected || cpu.g[4]!=rsp || fixture.state!=personalityAfter || fixture.events!=personalityEvents) {
                    std::fprintf(stderr,"native personality case%llu route%u raw-byte/stack/state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(groups) {
            fixture.state=before;fixture.restoreGateGlobals();fixture.events.clear();
            auto& lookup=fixture.state.animationGroups;
            const uint32_t* group=&lookup.groupQuery;const uint32_t* clip=&lookup.clipQuery;
            if(i%17==0){group=&lookup.entries[(i/17)%lookup.entries.size()].key;++groupAliases;}
            if(i%19==0){clip=&lookup.nodes[(i/19)%lookup.nodes.size()][1].key;++groupAliases;}
            const auto groupBefore=fixture.state;
            const auto expected=nativeGroup(group,clip,lookup.flags);
            const auto groupAfter=fixture.state;const auto groupEvents=fixture.events;
            if(expected) {
                ++groupHits;
                auto entry=std::find_if(groupBefore.animationGroups.entries.begin(),
                    groupBefore.animationGroups.entries.begin()+groupBefore.animationGroups.count,
                    [&](const auto& row){return row.key==*group;});
                if(entry==groupBefore.animationGroups.entries.begin()+groupBefore.animationGroups.count)return 1;
                for(size_t n=0;n<lookup.values.size();++n) {
                    const auto begin=reinterpret_cast<uint64_t>(lookup.values[n].data());
                    if(expected>=begin && expected<begin+lookup.values[n].size() &&
                       entry->value!=reinterpret_cast<uint64_t>(lookup.groups[n].data()))++groupParentHits;
                }
            }else ++groupMissing;
            for(size_t n=0;n<lookup.groups.size();++n)
                groupCachedWrites+=*reinterpret_cast<const uint32_t*>(groupBefore.animationGroups.groups[n].data()+0x50)!=
                    *reinterpret_cast<const uint32_t*>(groupAfter.animationGroups.groups[n].data()+0x50);
            for(unsigned route=0;route<2;++route) {
                fixture.state=groupBefore;fixture.restoreGateGlobals();fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=reinterpret_cast<uint64_t>(group);
                cpu.g[2]=reinterpret_cast<uint64_t>(clip);cpu.g[8]=lookup.flags;
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(0x15d1e30));
                else {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=cpu.g[1];regs.gpr[2]=cpu.g[2];regs.gpr[8]=cpu.g[8];
                    tse::boot::runCallback(rsp,G(0x15d1e30),regs);cpu.g[0]=regs.gpr[0];cpu.g[4]=regs.gpr[4];
                }
                groupChecks+=3;
                if(cpu.g[0]!=expected || cpu.g[4]!=rsp || fixture.state!=groupAfter || fixture.events!=groupEvents) {
                    std::fprintf(stderr,"AA group case%llu route%u return/stack/registry-state/order differs\n",
                        (unsigned long long)i,route);return 1;
                }
            }
        }
        if(packets)for(auto target:{0x162d430u,0x162d380u}) {
            fixture.state=before;fixture.events.clear();
            constexpr std::array<uint32_t,6> tags{0,1,31,32,63,0xffffffff};
            constexpr std::array<uint32_t,6> values{0,1,2,0x100,0xffffffff,0x80000000};
            constexpr std::array<uint32_t,10> scalars{0,0x80000000,1,0x80000001,0x3e800000,
                0xbf800000,0x7f800000,0xff800000,0x7fc12345,0x7f812345};
            const auto tag=reinterpret_cast<uint32_t*>(fixture.state.role.data()+0x30);
            put(tag,tags[(i/19)%tags.size()]);
            const auto packetBefore=fixture.state;
            const auto value=values[(i/17)%values.size()],bits=scalars[(i/13)%scalars.size()];
            const auto move=reinterpret_cast<uint64_t>(fixture.state.move.data());
            if(target==0x162d430)nativeBool(reinterpret_cast<void*>(move),value,tag);
            else nativeFloat(reinterpret_cast<void*>(move),tag,std::bit_cast<float>(bits));
            const auto packetAfter=fixture.state;const auto packetEvents=fixture.events;
            packetAppends+=*reinterpret_cast<const uint16_t*>(packetAfter.commands.data())-
                *reinterpret_cast<const uint16_t*>(packetBefore.commands.data());
            packetGrowth+=packetAfter.calls[36];
            for(unsigned route=0;route<2;++route) {
                fixture.state=packetBefore;fixture.events.clear();
                LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=move;
                cpu.g[2]=target==0x162d430?uint64_t(value):reinterpret_cast<uint64_t>(tag);
                cpu.g[8]=reinterpret_cast<uint64_t>(tag);
                cpu.x[2]=simd::castsi128_ps(simd::set_epi32(0,0,0,int32_t(bits)));
                if(route==0)tse::traffic::SeatedTaskCall(cpu,G(target));
                else {
                    tse::boot::CallbackRegisters regs{};
                    std::copy(std::begin(cpu.g),std::end(cpu.g),regs.gpr.begin());regs.xmm[2][0]=bits;
                    tse::boot::runCallback(rsp,G(target),regs);cpu.g[4]=regs.gpr[4];
                }
                packetChecks+=3;
                if(cpu.g[4]!=rsp || fixture.state!=packetAfter || fixture.events!=packetEvents) {
                    std::fprintf(stderr,"MoVE packet%llx case%llu route%u whole-state/order/stack differs\n",
                        (unsigned long long)target,(unsigned long long)i,route);return 1;
                }
            }
        }
    }
    std::printf("seated AA startup:%llu native calls/%llu direct+boot+outer whole-state/registry/return/order checks/0; "
        "%llu actualaux constructors/%llu prioraux/%llu early exits/%llu driver resets/%llu timers/%llu base transitions\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)allocations,
        (unsigned long long)prior,(unsigned long long)early,(unsigned long long)drivers,(unsigned long long)timers,
        (unsigned long long)baseTransitions);
    std::printf("startup controller calls:%llu/%llu/%llu/%llu/%llu/%llu/%llu (required services controlled)\n",
        (unsigned long long)controllerCalls[0],(unsigned long long)controllerCalls[1],
        (unsigned long long)controllerCalls[2],(unsigned long long)controllerCalls[3],
        (unsigned long long)controllerCalls[4],(unsigned long long)controllerCalls[5],
        (unsigned long long)controllerCalls[6]);
    if(roles) {
        std::printf("startup role calls:");
        for(auto count:roleCalls)std::printf("%llu/",(unsigned long long)count);
        std::printf(" (required services controlled)\n");
    }
    if(helpers) {
        std::printf("seated animation helpers:%llu original callers/%llu direct+boot state/order/stack checks/0; %llu command appends; services:",
            (unsigned long long)(2*cases),(unsigned long long)helperChecks,(unsigned long long)commands);
        for(auto count:helperCalls)std::printf("%llu/",(unsigned long long)count);
        std::printf(" (required services controlled)\n");
    }
    if(packets)std::printf("MoVE packet writers:%llu original callers/%llu direct+boot state/order/stack checks/0; "
        "%llu command appends/%llu controlled growth calls\n",(unsigned long long)(2*cases),
        (unsigned long long)packetChecks,(unsigned long long)packetAppends,(unsigned long long)packetGrowth);
    if(selection)std::printf("seated role selection:%llu original callers/%llu direct+boot return/stack/state/order checks/0; "
        "%llu validations/%llu cached/%llu fallbacks; six output aliases\n",(unsigned long long)cases,
        (unsigned long long)selectionChecks,(unsigned long long)validations,(unsigned long long)cached,(unsigned long long)fallback);
    if(initialize) {
        std::printf("seated graph initialization:%llu original callers/%llu direct+boot state/order/stack checks/0; "
            "%llu successes/%llu command appends; services:",(unsigned long long)cases,
            (unsigned long long)initializeChecks,(unsigned long long)initialized,(unsigned long long)initializationAppends);
        for(auto count:initializeCalls)std::printf("%llu/",(unsigned long long)count);
        std::printf(" %llu frame callbacks (required profile/resource/frame services controlled; nonlast graph release only)\n",
            (unsigned long long)initializationFrames);
    }
    if(gate) {
        std::printf("seated vehicle gate:%llu original callers/%llu direct+boot return/stack/TLS/globals/order checks/0; "
            "%llu positive; services:",(unsigned long long)cases,(unsigned long long)gateChecks,(unsigned long long)gatePositive);
        for(auto count:gateCalls)std::printf("%llu/",(unsigned long long)count);
        std::printf(camera?" (actual cinematic query/getters+group/clip/pool lookup; required camera virtual/player/guard services controlled)\n":
            director?" (actual cinematic getter+group/clip/pool lookup; required player/camera/guard services controlled)\n":
            groups?" (actual group/clip/pool lookup; required player/camera/guard services controlled)\n":
            " (required player/camera/guard/lookup services controlled)\n");
    }
    if(groups)std::printf("native animation groups:%llu original chains/%llu direct+boot return/stack/registry-state checks/0; "
        "%llu hits/%llu missing/%llu cache writes/%llu input aliases/%llu parent hits; three existing boot callees unchanged\n",
        (unsigned long long)cases,(unsigned long long)groupChecks,(unsigned long long)groupHits,
        (unsigned long long)groupMissing,(unsigned long long)groupCachedWrites,(unsigned long long)groupAliases,
        (unsigned long long)groupParentHits);
    if(camera)std::printf("cinematic camera query:%llu original callers/%llu direct+boot raw-return/stack/state/order checks/0; "
        "%llu positive/%llu type calls/%llu activity calls/%llu index changes (required virtual outputs controlled)\n",
        (unsigned long long)cases,(unsigned long long)cameraChecks,(unsigned long long)cameraPositive,
        (unsigned long long)cameraTypes,(unsigned long long)cameraActivities,(unsigned long long)cameraIndexChanges);
    if(seatRole) {
        std::printf("vehicle seat-role query:%llu original callers/%llu direct+boot raw-return/stack/TLS/state/order checks/0; "
            "%llu positive/%llu early timers/%llu guard calls/%llu group writes; services:",(unsigned long long)cases,
            (unsigned long long)seatChecks,(unsigned long long)seatPositive,(unsigned long long)seatEarly,
            (unsigned long long)seatCold,(unsigned long long)seatGroupWrites);
        for(auto count:seatCalls)std::printf("%llu/",(unsigned long long)count);
        std::printf(" (actual role/group callees; required vehicle callbacks controlled)\n");
    }
    if(personality)std::printf("native ped personality:%llu original getters/%llu direct+boot raw-byte/stack/state/order checks/0; "
        "%llu controlled answers; raw0/1/2/7f/80/fe/ff/42:%llu/%llu/%llu/%llu/%llu/%llu/%llu/%llu\n",
        (unsigned long long)cases,(unsigned long long)personalityChecks,(unsigned long long)personalityMocks,
        (unsigned long long)personalityValues[0],(unsigned long long)personalityValues[1],
        (unsigned long long)personalityValues[2],(unsigned long long)personalityValues[0x7f],
        (unsigned long long)personalityValues[0x80],(unsigned long long)personalityValues[0xfe],
        (unsigned long long)personalityValues[0xff],(unsigned long long)personalityValues[0x42]);
    bool gateCoverage=true;
    if(gate)for(size_t n=0;n<gateCalls.size();++n)if((!groups || (n!=0 && n!=5)) && (!director || n!=1) && (!camera || n!=2) && (!seatRole || n!=4) && !gateCalls[n])gateCoverage=false;
    bool roleCoverage=true;
    if(roles)for(size_t n=0;n<roleCalls.size();++n)
        if((!helpers || (n!=7 && n!=8)) && (!initialize || n!=3) && !roleCalls[n])roleCoverage=false;
    bool helperCoverage=true;
    if(helpers)for(size_t n=0;n<helperCalls.size();++n)
        if((!packets || (n!=5 && n!=6)) && (!selection || n!=1) && (!gate || n!=4) && !helperCalls[n])helperCoverage=false;
    return allocations&&prior&&early&&timers&&baseTransitions &&
        std::all_of(controllerCalls.begin(),controllerCalls.end(),[](auto count){return count!=0;}) &&
        roleCoverage && (!helpers || (commands && helperCoverage)) && (!packets || (packetAppends && packetGrowth)) &&
        (!selection || (validations && cached && fallback &&
            std::all_of(outputAliases.begin(),outputAliases.end(),[](auto count){return count!=0;}))) &&
        (!initialize || (initialized && initializationAppends && initializationFrames &&
            std::all_of(initializeCalls.begin(),initializeCalls.end(),[](auto count){return count!=0;}))) &&
        (!gate || (gatePositive && gateCoverage)) && (!groups || (groupHits && groupMissing && groupCachedWrites && groupAliases && groupParentHits)) &&
        (!camera || (cameraPositive && cameraTypes && cameraActivities && cameraIndexChanges)) &&
        (!seatRole || (seatPositive && seatEarly && seatCold && seatGroupWrites &&
            std::all_of(seatCalls.begin(),seatCalls.end(),[](auto count){return count!=0;}))) &&
        (!personality || (!personalityMocks && personalityValues[0] && personalityValues[1] &&
            personalityValues[2] && personalityValues[0x7f] && personalityValues[0x80] &&
            personalityValues[0xfe] && personalityValues[0xff] && personalityValues[0x42]))?0:1;
}

int animationTagChecks(pe::Image& image,uint64_t cases) {
    // Existing complete boot15c95c0, not another getter: native graph hash buckets+1e0/capacity+1e8.
    struct Row {
        uint32_t key{},value{};
        uint64_t next{};
        bool operator==(const Row&) const=default;
    };
    struct State {
        alignas(16) std::array<uint8_t,0x200> graph{};
        std::array<uint64_t,13> buckets{};
        std::array<Row,6> rows{};
        std::array<uint32_t,8> output{};
        uint32_t query{};
        bool operator==(const State&) const=default;
    } state;
    using Native=uint32_t*(__attribute__((ms_abi)) *)(void*,uint32_t*,const uint32_t*);
    const auto native=reinterpret_cast<Native>(image.va(0x15c95c0));
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x100+8);
    std::mt19937_64 random(0x15c95c0);
    uint64_t checks=0,hits=0,missing=0,empty=0,aliases=0,duplicates=0;
    for(uint64_t i=0;i<cases;++i) {
        state={};
        for(auto& word:state.output)word=uint32_t(random());
        constexpr std::array<uint16_t,5> capacities{0,1,5,11,13};
        const auto capacity=capacities[(i/7)%capacities.size()];
        put(state.graph.data()+0x1e0,reinterpret_cast<uint64_t>(state.buckets.data()));
        put(state.graph.data()+0x1e8,capacity);put(state.graph.data()+0x1ea,uint16_t(state.rows.size()));
        const std::array<uint32_t,6> keys{*reinterpret_cast<const uint32_t*>(image.va(0x47a06a0)),
            1,31,32,0xfeedffff,0xffffffff};
        for(size_t n=0;n<state.rows.size();++n) {
            auto& row=state.rows[n];row.key=keys[n];row.value=uint32_t(random());
            if(n==1 && i%13==0){row.key=keys[0];++duplicates;}
            if(capacity) {
                auto& bucket=state.buckets[row.key%capacity];row.next=bucket;bucket=reinterpret_cast<uint64_t>(&row);
            }
        }
        state.query=i%8<keys.size()?keys[i%8]:uint32_t(0x7a843102+i);
        auto* output=state.output.data()+2;
        if(i%19==0){output=&state.query;++aliases;}
        else if(i%17==0){output=&state.rows[2].value;++aliases;}
        else if(i%23==0){output=reinterpret_cast<uint32_t*>(state.graph.data()+0x1e8);++aliases;}
        const auto before=state;
        const auto result=native(state.graph.data(),output,&state.query);
        const auto after=state;
        const auto defaultValue=*reinterpret_cast<const uint32_t*>(image.va(0x47a0698));
        hits+=*output!=defaultValue;missing+=*output==defaultValue;empty+=capacity==0;
        state=before;
        tse::boot::CallbackRegisters registers{};
        registers.gpr[1]=reinterpret_cast<uint64_t>(state.graph.data());
        registers.gpr[2]=reinterpret_cast<uint64_t>(output);registers.gpr[8]=reinterpret_cast<uint64_t>(&state.query);
        tse::boot::runCallback(rsp,G(0x15c95c0),registers);checks+=3;
        if(state!=after || registers.gpr[0]!=reinterpret_cast<uint64_t>(result) || registers.gpr[4]!=rsp) {
            std::fprintf(stderr,"native MoVE tag case%llu state/return/stack differs\n",(unsigned long long)i);return 1;
        }
    }
    std::printf("MoVE tag lookup:%llu original calls/%llu actualboot whole-state/return/stack checks/0; "
        "%llu hits/%llu missing/%llu empty/%llu aliases/%llu duplicates\n",(unsigned long long)cases,
        (unsigned long long)checks,(unsigned long long)hits,(unsigned long long)missing,
        (unsigned long long)empty,(unsigned long long)aliases,(unsigned long long)duplicates);
    return hits&&missing&&empty&&aliases&&duplicates?0:1;
}

struct ChildFixture final : tse::traffic::TrafficServices {
    struct State {
        alignas(16) std::array<uint8_t, 0x1e0> parent{}, old{};
        alignas(16) std::array<uint8_t, 0x350> child{};
        alignas(16) std::array<uint8_t, 0x30> vehicle{};
        ReferenceState references;
        std::array<uint64_t, 5> allocation{}, release{};
        bool operator==(const State&) const = default;
    } state;
    tse::traffic::BootTrafficServices boot;
    uint64_t parent() { return reinterpret_cast<uint64_t>(state.parent.data()+16); }
    uint64_t child() { return reinterpret_cast<uint64_t>(state.child.data()+16); }
    uint64_t old() { return reinterpret_cast<uint64_t>(state.old.data()+16); }
    uint64_t allocate(uint64_t a, uint64_t b, uint64_t c, uint64_t ret) {
        auto& event=state.allocation;
        ++event[0]; event[1]=a;event[2]=b;event[3]=c;event[4]=ret;
        return child();
    }
    uint64_t release(uint64_t task, uint64_t flags, uint64_t ret) {
        auto& event=state.release;
        ++event[0];event[1]=task;event[2]=uint32_t(flags);event[3]=ret;
        event[4]=*reinterpret_cast<const uint64_t*>(task+0x28);
        // Required virtual-destructor effects are controlled equally, without claiming a live heap owner.
        put(reinterpret_cast<void*>(task+0x58), event[0]);
        return event[0];
    }
    void call(LiftCpu& cpu,uint64_t target,bool imported) final;
};
namespace { ChildFixture* childFixture; }
uint64_t __attribute__((ms_abi,noinline)) childAllocation(uint64_t a,uint64_t b,uint64_t c) {
    return childFixture->allocate(a,b,c,reinterpret_cast<uint64_t>(__builtin_return_address(0)));
}
uint64_t __attribute__((ms_abi,noinline)) childRelease(void* task,uint32_t flags) {
    return childFixture->release(reinterpret_cast<uint64_t>(task),flags,
                                 reinterpret_cast<uint64_t>(__builtin_return_address(0)));
}
void ChildFixture::call(LiftCpu& cpu,uint64_t target,bool imported) {
    if(!imported && target==G(0x1392b0)) {
        cpu.g[0]=allocate(cpu.g[1],cpu.g[2],cpu.g[8],*reinterpret_cast<const uint64_t*>(cpu.g[4]));
        return;
    }
    if(!imported && target==reinterpret_cast<uint64_t>(&childRelease)) {
        cpu.g[0]=release(cpu.g[1],cpu.g[2],*reinterpret_cast<const uint64_t*>(cpu.g[4]));
        return;
    }
    boot.call(cpu,target,imported);
}
int childChecks(pe::Image& image,uint64_t cases,bool carFactory) {
    ChildFixture fixture;childFixture=&fixture;
    tse::traffic::TrafficServiceScope serviceScope(fixture);
    tse::veh::BootVehicleBindings vehicleBindings(fixture);
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x100+8);
    alignas(16) std::array<uint64_t,7> oldVtable{};
    oldVtable[6]=reinterpret_cast<uint64_t>(&childRelease);
    using NativeAD=void*(__attribute__((ms_abi)) *)(void*);
    using NativeInstall=void(__attribute__((ms_abi)) *)(void*,void*);
    using NativeState=uint32_t(__attribute__((ms_abi)) *)(void*,int32_t,int32_t);
    using NativeRegister=void(__attribute__((ms_abi)) *)(void*,void*);
    const auto nativeAD=reinterpret_cast<NativeAD>(image.va(0x16d4100));
    const auto nativeInstall=reinterpret_cast<NativeInstall>(image.va(0xcd45e0));
    const auto nativeState=reinterpret_cast<NativeState>(image.va(0x16d5790));
    const auto nativeRegister=reinterpret_cast<NativeRegister>(image.va(0x33f90));
    put(reinterpret_cast<void*>(image.va(0x2e97430)),uint64_t(0));
    if(carFactory) {
        // Only the actual allocation CALL is controlled. Constructor, child link and registry remain original.
        auto* thunk=static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(image.base+image.size+0x300000),
            4096,PROT_READ|PROT_WRITE|PROT_EXEC,MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE,-1,0));
        if(thunk==MAP_FAILED)return 2;
        thunk[0]=0x48;thunk[1]=0xb8;put(thunk+2,reinterpret_cast<uint64_t>(&childAllocation));
        thunk[10]=0xff;thunk[11]=0xe0;
        const auto after=image.va(0x16d588b);
        put(reinterpret_cast<void*>(after-4),int32_t(reinterpret_cast<uint64_t>(thunk)-after));
    }
    std::mt19937_64 random(carFactory?0x16d58a5:0xcd45e0);
    uint64_t checks=0,releases=0,allocations=0,clears=0;
    for(uint64_t i=0;i<cases;++i) {
        fixture.state={};
        for(auto* storage:{&fixture.state.parent,&fixture.state.old})for(auto& byte:*storage)byte=uint8_t(random());
        for(auto& byte:fixture.state.child)byte=uint8_t(random());
        for(auto& byte:fixture.state.vehicle)byte=uint8_t(random());
        for(auto& byte:fixture.state.references.nodes)byte=uint8_t(random());
        initializeReferencePool(image,fixture.state.references,random(),i);
        put(fixture.state.vehicle.data()+8,uint16_t(0xffff));
        nativeAD(reinterpret_cast<void*>(fixture.parent()));
        nativeAD(reinterpret_cast<void*>(fixture.old()));
        nativeAD(reinterpret_cast<void*>(fixture.child()));
        const auto child=carFactory?fixture.child():(i&2?fixture.child():uint64_t(0));
        clears+=!child;
        if(!carFactory && (i&1)) {
            put(reinterpret_cast<void*>(fixture.old()),reinterpret_cast<uint64_t>(oldVtable.data()));
            put(reinterpret_cast<void*>(fixture.parent()+0x28),fixture.old());
            nativeRegister(reinterpret_cast<void*>(fixture.old()),reinterpret_cast<void*>(fixture.parent()+0x28));
        }
        if(carFactory)put(reinterpret_cast<void*>(fixture.parent()+0x120),i&1
            ?reinterpret_cast<uint64_t>(fixture.state.vehicle.data()):uint64_t(0));
        const auto before=fixture.state;
        uint32_t nativeResult=0;
        if(carFactory)nativeResult=nativeState(reinterpret_cast<void*>(fixture.parent()),2,0);
        else nativeInstall(reinterpret_cast<void*>(fixture.parent()),reinterpret_cast<void*>(child));
        const auto after=fixture.state;
        releases+=after.release[0];allocations+=after.allocation[0];
        for(bool boot:{false,true}) {
            fixture.state=before;
            uint32_t result=0;
            if(carFactory) {
                if(boot) {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=fixture.parent();regs.gpr[2]=2;regs.gpr[8]=0;
                    tse::boot::runCallback(rsp,G(0x16d5790),regs);result=uint32_t(regs.gpr[0]);
                    if(regs.gpr[4]!=rsp)return 1;
                } else result=tse::veh::drivingADState(rsp,fixture.parent(),2,0);
            } else {
                if(boot) {
                    tse::boot::CallbackRegisters regs{};regs.gpr[1]=fixture.parent();regs.gpr[2]=child;
                    tse::boot::runCallback(rsp,G(0xcd45e0),regs);if(regs.gpr[4]!=rsp)return 1;
                } else {
                    LiftCpu cpu{};cpu.g[4]=rsp;cpu.g[1]=fixture.parent();cpu.g[2]=child;
                    tse::traffic::InstallTaskChild(cpu);if(cpu.g[4]!=rsp)return 1;
                }
            }
            checks+=3;
            if(fixture.state!=after || (carFactory && result!=nativeResult) ||
               *reinterpret_cast<const uint64_t*>(fixture.parent()+0x28)!=child) {
                std::fprintf(stderr,"%s case%llu %s state/registry/service/child/return differs\n",
                    carFactory?"car factory":"child link",(unsigned long long)i,boot?"boot":"direct");return 1;
            }
        }
    }
    std::printf("%s:%llu native cases/%llu direct+boot whole-state+registry+service+stack checks/0; "
                "%llu controlled allocations/%llu controlled old-owner releases/%llu clears\n",
                carFactory?"car factory actual AA construction":"task child install",(unsigned long long)cases,
                (unsigned long long)checks,(unsigned long long)allocations,(unsigned long long)releases,
                (unsigned long long)clears);
    return 0;
}

// Native-only oracle trampoline: unchanged model/seat query roots on every register lane.
extern "C" {
LiftCpu vehicleLookupInput{},vehicleLookupOutput{};
uint64_t vehicleLookupHostRsp{},vehicleLookupTarget{};
void vehicleLookupInvoke();
}
static_assert(sizeof(LiftCpu)==384 && offsetof(LiftCpu,g)==256);
asm(R"ASM(
.text
.global vehicleLookupInvoke
vehicleLookupInvoke:
push %rbx
push %rbp
push %r12
push %r13
push %r14
push %r15
mov %rsp,vehicleLookupHostRsp(%rip)
movdqu vehicleLookupInput+0(%rip),%xmm0
movdqu vehicleLookupInput+16(%rip),%xmm1
movdqu vehicleLookupInput+32(%rip),%xmm2
movdqu vehicleLookupInput+48(%rip),%xmm3
movdqu vehicleLookupInput+64(%rip),%xmm4
movdqu vehicleLookupInput+80(%rip),%xmm5
movdqu vehicleLookupInput+96(%rip),%xmm6
movdqu vehicleLookupInput+112(%rip),%xmm7
movdqu vehicleLookupInput+128(%rip),%xmm8
movdqu vehicleLookupInput+144(%rip),%xmm9
movdqu vehicleLookupInput+160(%rip),%xmm10
movdqu vehicleLookupInput+176(%rip),%xmm11
movdqu vehicleLookupInput+192(%rip),%xmm12
movdqu vehicleLookupInput+208(%rip),%xmm13
movdqu vehicleLookupInput+224(%rip),%xmm14
movdqu vehicleLookupInput+240(%rip),%xmm15
mov vehicleLookupInput+256(%rip),%rax
mov vehicleLookupInput+264(%rip),%rcx
mov vehicleLookupInput+272(%rip),%rdx
mov vehicleLookupInput+280(%rip),%rbx
mov vehicleLookupInput+288(%rip),%rsp
mov vehicleLookupInput+296(%rip),%rbp
mov vehicleLookupInput+304(%rip),%rsi
mov vehicleLookupInput+312(%rip),%rdi
mov vehicleLookupInput+320(%rip),%r8
mov vehicleLookupInput+328(%rip),%r9
mov vehicleLookupInput+336(%rip),%r10
mov vehicleLookupInput+344(%rip),%r11
mov vehicleLookupInput+352(%rip),%r12
mov vehicleLookupInput+360(%rip),%r13
mov vehicleLookupInput+368(%rip),%r14
mov vehicleLookupInput+376(%rip),%r15
add $8,%rsp
call *vehicleLookupTarget(%rip)
mov %rax,vehicleLookupOutput+256(%rip)
mov %rcx,vehicleLookupOutput+264(%rip)
mov %rdx,vehicleLookupOutput+272(%rip)
mov %rbx,vehicleLookupOutput+280(%rip)
mov %rsp,vehicleLookupOutput+288(%rip)
mov %rbp,vehicleLookupOutput+296(%rip)
mov %rsi,vehicleLookupOutput+304(%rip)
mov %rdi,vehicleLookupOutput+312(%rip)
mov %r8,vehicleLookupOutput+320(%rip)
mov %r9,vehicleLookupOutput+328(%rip)
mov %r10,vehicleLookupOutput+336(%rip)
mov %r11,vehicleLookupOutput+344(%rip)
mov %r12,vehicleLookupOutput+352(%rip)
mov %r13,vehicleLookupOutput+360(%rip)
mov %r14,vehicleLookupOutput+368(%rip)
mov %r15,vehicleLookupOutput+376(%rip)
movdqu %xmm0,vehicleLookupOutput+0(%rip)
movdqu %xmm1,vehicleLookupOutput+16(%rip)
movdqu %xmm2,vehicleLookupOutput+32(%rip)
movdqu %xmm3,vehicleLookupOutput+48(%rip)
movdqu %xmm4,vehicleLookupOutput+64(%rip)
movdqu %xmm5,vehicleLookupOutput+80(%rip)
movdqu %xmm6,vehicleLookupOutput+96(%rip)
movdqu %xmm7,vehicleLookupOutput+112(%rip)
movdqu %xmm8,vehicleLookupOutput+128(%rip)
movdqu %xmm9,vehicleLookupOutput+144(%rip)
movdqu %xmm10,vehicleLookupOutput+160(%rip)
movdqu %xmm11,vehicleLookupOutput+176(%rip)
movdqu %xmm12,vehicleLookupOutput+192(%rip)
movdqu %xmm13,vehicleLookupOutput+208(%rip)
movdqu %xmm14,vehicleLookupOutput+224(%rip)
movdqu %xmm15,vehicleLookupOutput+240(%rip)
mov vehicleLookupHostRsp(%rip),%rsp
pop %r15
pop %r14
pop %r13
pop %r12
pop %rbp
pop %rbx
ret
)ASM");

struct VehicleModelState {
    alignas(16) std::array<uint8_t,0xc40> vehicle{};
    alignas(16) std::array<uint8_t,0x620> model{};
    alignas(16) std::array<uint8_t,0x610> parts{};
    alignas(16) std::array<uint8_t,0x150> metadata{};
    std::array<std::array<uint8_t,0x70>,2> descriptors{};
    std::array<std::array<uint8_t,0x38>,256> config{};
    std::array<std::array<uint8_t,0x68>,256> general{};
    std::array<std::array<uint8_t,0x14>,256> small{};
    std::array<uint8_t,32> output{};
    bool operator==(const VehicleModelState&) const=default;
};
int vehicleModelChecks(pe::Image& image,uint64_t cases) {
    struct Services final:tse::traffic::TrafficServices {
        void call(LiftCpu& cpu,uint64_t target,bool imported) final {
            if(imported || liftCode(target)!=0x13662f0)liftBadTarget(0,target);
            tse::veh::runVehicleTask(cpu,target);
        }
    } services;
    tse::veh::BootVehicleBindings vehicleBindings(services);
    VehicleModelState state{},before{},expected{};
    alignas(16) std::array<uint8_t,0x1000> stack{},stackBefore{},stackExpected{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+0x808);
    const auto vehicle=reinterpret_cast<uint64_t>(state.vehicle.data());
    const auto model=reinterpret_cast<uint64_t>(state.model.data());
    const auto parts=reinterpret_cast<uint64_t>(state.parts.data());
    const auto metadata=reinterpret_cast<uint64_t>(state.metadata.data());
    constexpr std::array<int32_t,16> indices{-1,0,4,0x1b,0x23,0x24,0x29,0x2a,0x2f,0x30,0x31,0x32,0x3f,0x7f,0x80,0xff};
    constexpr std::array<uint8_t,14> selected{0xff,0,1,2,6,7,8,9,14,15,16,127,253,254};
    constexpr std::array<uint8_t,8> configIndices{0,1,11,12,13,127,128,255};
    constexpr std::array<uint32_t,6> hashes{0x9472cd24,0x9804f4c7,0x3c26bd0c,0xa31cb573,0,0xa31cb572};
    std::mt19937_64 random(0x13662f0de87f0ull);
    uint64_t checks=0,aliases=0,missing=0,positive=0,vectorGeneral=0,vectorSmall=0,configPaths=0;
    std::array<uint64_t,3> roots{};
    auto fill=[&](auto& value) {
        static_assert(sizeof(value)%8==0);
        for(size_t offset=0;offset<sizeof(value);offset+=8)put(reinterpret_cast<uint8_t*>(&value)+offset,random());
    };
    tse::simd::setcsr(0x9f80);
    for(uint64_t i=0;i<cases;++i) {
        fill(state);fill(stack);fill(vehicleLookupInput);
        put(state.vehicle.data()+0x20,model);put(state.vehicle.data()+0x48,parts);
        state.vehicle[0x888]=uint8_t(i%3);state.model[0x58b]=uint8_t(i/3);
        state.model[0x58e]=uint8_t(i/17);state.model[0x591]=uint8_t(i/29);
        put(state.model.data()+0x18,hashes[(i/13)%hashes.size()]);
        put(state.model.data()+0x34c,uint32_t((i/37)%14));
        put(state.vehicle.data()+0xc28,uint32_t((i/41)%17));
        auto* lookup=state.parts.data()+0x180;
        const auto index=indices[i%indices.size()];
        const auto chosen=selected[(i/indices.size())%selected.size()];
        lookup[0x372+index]=chosen;lookup[0x372+4]=selected[(i/5)%selected.size()];
        lookup[0x372+0x1b]=selected[(i/7)%selected.size()];
        lookup[0x3c0]=configIndices[(i/11)%configIndices.size()];
        put(lookup+0x3b4,i%19?uint16_t(i%2):uint16_t(0xffff));
        // The original table root has both config rows (+68/+70) and the descriptor pointer (+58).
        put(state.metadata.data()+0x58,i%23?reinterpret_cast<uint64_t>(state.descriptors.data()):uint64_t(0));
        for(unsigned row=0;row<14;++row) {
            put(state.metadata.data()+0x68+row*16,reinterpret_cast<uint64_t>(state.config.data()));
            put(state.metadata.data()+0x70+row*16,uint16_t((i+row)%257));
        }
        for(auto& row:state.descriptors) {
            put(row.data()+0x10,reinterpret_cast<uint64_t>(state.general.data()));
            put(row.data()+0x30,reinterpret_cast<uint64_t>(state.small.data()));
        }
        for(unsigned n=0;n<256;++n) {
            state.config[n][0x34]=uint8_t((i+n)%3==0?0:1);
            put(state.general[n].data()+0x30,(i+n)%5?uint32_t(index):uint32_t(index+1));
            put(state.small[n].data()+4,(i+n)%7?uint32_t(index):uint32_t(index-1));
        }
        const uint32_t root=i%3==0?0x13662f0:i%3==1?0xde87f0:0xdf5670;
        ++roots[i%3];vehicleLookupTarget=image.va(root);
        vehicleLookupInput.g[4]=rsp;
        vehicleLookupInput.g[1]=root==0x13662f0?parts+0x180:vehicle;
        vehicleLookupInput.g[2]=uint32_t(index);vehicleLookupInput.g[8]=vehicle;
        std::array<uint64_t,4> outputs{reinterpret_cast<uint64_t>(state.output.data()+16),parts+0x180+0x370,
            parts+0x180+0x372+uint64_t(int64_t(index)),model+0x58b};
        vehicleLookupInput.g[9]=outputs[(i/43)%outputs.size()];
        aliases+=root==0x13662f0 && vehicleLookupInput.g[9]!=outputs[0];
        if(root==0x13662f0 && i%59==0 && lookup[0x3c0]<=12)
            put(state.vehicle.data()+0x20,uint64_t(0)); // Native nullable model; config fallback still requires it.
        put(reinterpret_cast<void*>(image.va(0x471d920)),metadata);
        const auto input=vehicleLookupInput;before=state;stackBefore=stack;
        vehicleLookupInvoke();vehicleLookupOutput.g[4]-=8;expected=state;stackExpected=stack;
        if(root==0x13662f0) {
            const bool vector=std::memcmp(input.x,vehicleLookupOutput.x,sizeof input.x)!=0;
            vectorGeneral+=vector && index<=0x23;vectorSmall+=vector && index>0x23;
            configPaths+=vehicleLookupOutput.g[2]!=input.g[2]; // Native config branch adds d0 to DL.
        }
        missing+=(vehicleLookupOutput.g[0]&255)==255;positive+=(vehicleLookupOutput.g[0]&255)!=0 && (vehicleLookupOutput.g[0]&255)!=255;
        for(bool boot:{false,true}) {
            state=before;stack=stackBefore;
            // Native CALL owns this top return word; all below-entry writes must still match.
            std::memcpy(reinterpret_cast<void*>(rsp),stackExpected.data()+0x808,8);
            LiftCpu cpu=input;
            if(boot) {
                tse::boot::CallbackRegisters regs;
                std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(rsp,image.va(root),regs);
                std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
            }else tse::veh::runVehicleTask(cpu,image.va(root));
            checks+=34;
            if(state!=expected || stack!=stackExpected || std::memcmp(&cpu,&vehicleLookupOutput,sizeof cpu)) {
                std::fprintf(stderr,"vehicle model case%llu root%x %s index%d raw-CPU/stack/metadata/output differs\n",
                    (unsigned long long)i,root,boot?"boot":"direct",index);
                for(unsigned n=0;n<16;++n)if(cpu.g[n]!=vehicleLookupOutput.g[n])
                    std::fprintf(stderr,"g%u:%llx/%llx\n",n,(unsigned long long)cpu.g[n],(unsigned long long)vehicleLookupOutput.g[n]);
                return 1;
            }
        }
    }
    if(!aliases || !missing || !positive || !vectorGeneral || !vectorSmall || !configPaths ||
       std::any_of(roots.begin(),roots.end(),[](auto n){return !n;}))return 1;
    std::printf("vehicle model:%llu original roots/%llu direct+boot whole-CPU/stack/metadata/output checks/0; "
        "roots%llu/%llu/%llu aliases%llu missing%llu positive%llu generalSIMD%llu smallSIMD%llu config%llu; actual tables required\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)roots[0],(unsigned long long)roots[1],(unsigned long long)roots[2],
        (unsigned long long)aliases,(unsigned long long)missing,(unsigned long long)positive,(unsigned long long)vectorGeneral,
        (unsigned long long)vectorSmall,(unsigned long long)configPaths);
    return 0;
}


// Native e8de40+135c1a0/e7b0b0 descriptor and e89bb0/16d3980 seat predicates.
struct VehicleSeatState {
    alignas(16) std::array<uint8_t,0x2100> vehicle{};
    alignas(16) std::array<uint8_t,0x1700> ped{};
    alignas(16) std::array<uint8_t,0x620> model{};
    alignas(16) std::array<uint8_t,0x400> config{};
    alignas(16) std::array<uint8_t,0x20> table{};
    std::array<std::array<uint64_t,2>,128> descriptors{};
    bool operator==(const VehicleSeatState&) const=default;
};
int vehicleSeatChecks(pe::Image& image,uint64_t cases) {
    struct Services final:tse::traffic::TrafficServices {
        void call(LiftCpu& cpu,uint64_t target,bool imported) final {
            if(imported || liftCode(target)!=0x133ced0)liftBadTarget(0,target);
            tse::veh::runVehicleTask(cpu,target);
        }
    } services;
    tse::veh::BootVehicleBindings vehicleBindings(services);
    VehicleSeatState state{},before{},expected{};
    alignas(16) std::array<uint8_t,0x1000> stack{},stackBefore{},stackExpected{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+0x808);
    const auto vehicle=reinterpret_cast<uint64_t>(state.vehicle.data());
    const auto ped=reinterpret_cast<uint64_t>(state.ped.data());
    constexpr std::array<uint8_t,9> counts{0,1,2,3,7,127,128,254,255};
    constexpr std::array<int8_t,6> seats{-128,-1,0,1,2,127};
    constexpr std::array<uint32_t,4> pedFlags{0,0x1000000,0x40000000,0x41000000};
    std::mt19937_64 random(0xe8de4016d3980ull);
    uint64_t checks=0,nulls=0,found=0,mapped=0;
    std::array<uint64_t,3> positives{},roots{};
    auto fill=[&](auto& value) {
        static_assert(sizeof(value)%8==0);
        for(size_t offset=0;offset<sizeof(value);offset+=8)put(reinterpret_cast<uint8_t*>(&value)+offset,random());
    };
    for(uint64_t i=0;i<cases;++i) {
        fill(state);fill(stack);fill(vehicleLookupInput);
        put(state.vehicle.data()+0x20,reinterpret_cast<uint64_t>(state.model.data()));
        put(state.model.data()+0xb0,reinterpret_cast<uint64_t>(state.config.data()));
        put(state.model.data()+0x500,i%13?reinterpret_cast<uint64_t>(state.table.data()):uint64_t(0));
        put(state.table.data()+8,reinterpret_cast<uint64_t>(state.descriptors.data()));
        put(state.table.data()+0x10,uint16_t((i/17)%129));
        for(unsigned n=0;n<128;++n) {
            state.config[0x319+n]=uint8_t((i+n)%131);
            state.descriptors[n][1]=(i+n)%11?reinterpret_cast<uint64_t>(state.ped.data()+16+(n%64)*16):uint64_t(0);
        }
        state.config[0x34a]=uint8_t((i/19)%129);
        state.vehicle[0xca0]=counts[(i/3)%counts.size()];state.vehicle[0xca1]=uint8_t(seats[(i/7)%seats.size()]);
        state.ped[0x14c6]=uint8_t((i/11)%2?0x20:0);put(state.ped.data()+0x1450,pedFlags[(i/23)%pedFlags.size()]);
        state.vehicle[0x972]=uint8_t((i/29)%2?0x10:0);state.vehicle[0x974]=uint8_t((i/31)%2?4:0);
        state.vehicle[0x969]=uint8_t((i/37)%2?0x10:0);put(state.vehicle.data()+0xc28,uint32_t((i/41)%3));
        const uint32_t root=i%3==0?0xe8de40:i%3==1?0xe89bb0:0x16d3980;
        const auto query=root!=0x16d3980 && i%17==0?uint64_t(0):ped;
        nulls+=query==0;++roots[i%3];
        for(unsigned n=0;n<127;++n)put(state.vehicle.data()+0xca8+n*8,(i+n)%5?ped+8:uint64_t(0));
        if(i%5==0) {
            const auto seat=int8_t(state.vehicle[0xca1]);
            put(state.vehicle.data()+0xca8+int(seat)*8,query);++found;
        }
        if(i%7==0) {
            state.vehicle[0xca0]=2;state.vehicle[0xca1]=0;put(state.vehicle.data()+0xca8,query);
            state.ped[0x14c6]=0;put(state.ped.data()+0x1450,uint32_t(i%2?0:0x40000000));
            state.vehicle[0x972]=0;state.vehicle[0x974]=4;state.vehicle[0x969]=uint8_t(i%2?0:0x10);
            put(state.vehicle.data()+0xc28,uint32_t(0));state.config[0x34a]=2;state.config[0x319]=0;
            put(state.table.data()+0x10,uint16_t(2));state.descriptors[0][1]=ped;
            put(state.model.data()+0x500,reinterpret_cast<uint64_t>(state.table.data()));++mapped;
        }
        vehicleLookupTarget=image.va(root);vehicleLookupInput.g[4]=rsp;
        vehicleLookupInput.g[1]=vehicle;vehicleLookupInput.g[2]=query;
        const auto input=vehicleLookupInput;before=state;stackBefore=stack;
        vehicleLookupInvoke();vehicleLookupOutput.g[4]-=8;expected=state;stackExpected=stack;
        positives[i%3]+=root==0xe8de40?vehicleLookupOutput.g[0]!=0:(vehicleLookupOutput.g[0]&255)!=0;
        for(bool boot:{false,true}) {
            state=before;stack=stackBefore;std::memcpy(reinterpret_cast<void*>(rsp),stackExpected.data()+0x808,8);
            LiftCpu cpu=input;
            if(boot) {
                tse::boot::CallbackRegisters regs;
                std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(rsp,image.va(root),regs);
                std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
            }else tse::veh::runVehicleTask(cpu,image.va(root));
            checks+=34;
            if(state!=expected || stack!=stackExpected || std::memcmp(&cpu,&vehicleLookupOutput,sizeof cpu)) {
                std::fprintf(stderr,"vehicle seat case%llu root%x %s raw-CPU/stack/metadata differs\n",
                    (unsigned long long)i,root,boot?"boot":"direct");
                for(unsigned n=0;n<16;++n)if(cpu.g[n]!=vehicleLookupOutput.g[n])
                    std::fprintf(stderr,"g%u:%llx/%llx\n",n,(unsigned long long)cpu.g[n],(unsigned long long)vehicleLookupOutput.g[n]);
                return 1;
            }
        }
    }
    if(!nulls || !mapped || !found || std::any_of(positives.begin(),positives.end(),[](auto n){return !n;}))return 1;
    std::printf("vehicle seats:%llu original roots/%llu direct+boot whole-CPU/stack/metadata checks/0; "
        "roots%llu/%llu/%llu positive%llu/%llu/%llu null%llu membership%llu mapped%llu; original133ced0/tails intact\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)roots[0],(unsigned long long)roots[1],(unsigned long long)roots[2],
        (unsigned long long)positives[0],(unsigned long long)positives[1],(unsigned long long)positives[2],
        (unsigned long long)nulls,(unsigned long long)found,(unsigned long long)mapped);
    return 0;
}

// Native16d3750+e2c940; player/profile services remain explicit, cd50c0 reuses canonical boot.
struct VehicleModeEvent {
    uint64_t target{},a{},b{},c{},d{},returnSlot{};
    uint32_t xmm1{},xmm0{},xmm2{},padding{};
    bool operator==(const VehicleModeEvent&) const=default;
};
static_assert(sizeof(VehicleModeEvent)==64);
extern "C" {
uint64_t vehicleModeEventCount{},vehicleModeTarget{},vehicleModeCommonReturn{},vehicleModePlayerReturn{};
VehicleModeEvent vehicleModeEvents[16]{};
uint64_t vehicleModeEventsPointer=reinterpret_cast<uint64_t>(vehicleModeEvents);
alignas(16) std::array<uint32_t,4> vehicleModeSpeed{},vehicleModeControl{};
void vehicleModeNativeLeaf();
}
asm(R"ASM(
.text
.global vehicleModeNativeLeaf
vehicleModeNativeLeaf:
mov %r11,vehicleModeTarget(%rip)
mov vehicleModeEventCount(%rip),%rax
incq vehicleModeEventCount(%rip)
shl $6,%rax
add vehicleModeEventsPointer(%rip),%rax
mov %r11,0(%rax)
mov %rcx,8(%rax)
mov %rdx,16(%rax)
mov %r8,24(%rax)
mov %r9,32(%rax)
mov (%rsp),%r11
mov %r11,40(%rax)
movd %xmm1,48(%rax)
movd %xmm0,52(%rax)
movd %xmm2,56(%rax)
mov vehicleModeTarget(%rip),%r11
cmp $0x1b806f0,%r11
je vehicleModePlayerLeaf
cmp $0x6d80e0,%r11
je vehicleModeControlLeaf
movdqu vehicleModeSpeed(%rip),%xmm0
mov vehicleModeCommonReturn(%rip),%rax
ret
vehicleModePlayerLeaf:
mov vehicleModePlayerReturn(%rip),%rax
ret
vehicleModeControlLeaf:
movdqu vehicleModeControl(%rip),%xmm0
mov vehicleModeCommonReturn(%rip),%rax
ret
)ASM");
struct VehicleModeState {
    alignas(16) std::array<uint8_t,0x2100> vehicle{};
    alignas(16) std::array<uint8_t,0x1500> ped{};
    alignas(16) std::array<uint8_t,0x80> model{};
    alignas(16) std::array<uint8_t,0x400> intelligence{};
    alignas(16) std::array<uint8_t,0x280> pending{};
    alignas(16) std::array<uint8_t,0x80> manager{};
    std::array<std::array<uint8_t,0x60>,3> tasks{};
    alignas(16) std::array<uint8_t,0xb500> player{};
    std::array<std::array<uint32_t,8>,4> areas{};
    bool operator==(const VehicleModeState&) const=default;
};
int vehicleModeChecks(pe::Image& image,uint64_t cases) {
    struct Services final:tse::traffic::TrafficServices {
        std::vector<VehicleModeEvent> events;
        std::array<uint64_t,4> calls{};
        void call(LiftCpu& cpu,uint64_t target,bool imported) final {
            const auto rva=liftCode(target);
            if(imported)liftBadTarget(0,target);
            if(rva==0xcd50c0) {
                ++calls[3];tse::veh::runVehicleTask(cpu,target);return;
            }
            unsigned slot=rva==0xbaa430?0:rva==0x1b806f0?1:rva==0x6d80e0?2:4;
            if(slot==4)liftBadTarget(0,target);
            ++calls[slot];VehicleModeEvent event{rva,cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],
                *reinterpret_cast<const uint64_t*>(cpu.g[4])};
            std::memcpy(&event.xmm0,&cpu.x[0],4);std::memcpy(&event.xmm1,&cpu.x[1],4);std::memcpy(&event.xmm2,&cpu.x[2],4);
            events.push_back(event);cpu.g[11]=rva;
            if(slot==1)cpu.g[0]=vehicleModePlayerReturn;
            else {cpu.g[0]=vehicleModeCommonReturn;std::memcpy(&cpu.x[0],slot==0?vehicleModeSpeed.data():vehicleModeControl.data(),16);}
        }
    } services;
    tse::veh::BootVehicleBindings bindings(services);
    // Only required callee entries are controlled; original parent, E2 helper and cd50c0 remain intact.
    for(uint32_t target:{0xbaa430,0x1b806f0,0x6d80e0}) {
        uint8_t thunk[]{0x49,0xbb,0,0,0,0,0,0,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
        put(thunk+2,uint64_t(target));put(thunk+12,reinterpret_cast<uint64_t>(&vehicleModeNativeLeaf));
        std::memcpy(reinterpret_cast<void*>(image.va(target)),thunk,sizeof thunk);
    }
    VehicleModeState state{},before{},expected{};
    alignas(16) std::array<uint8_t,0x1000> stack{},stackBefore{},stackExpected{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+0x808);
    const auto vehicle=reinterpret_cast<uint64_t>(state.vehicle.data());
    const auto ped=reinterpret_cast<uint64_t>(state.ped.data());
    const auto model=reinterpret_cast<uint64_t>(state.model.data());
    const auto player=reinterpret_cast<uint64_t>(state.player.data());
    constexpr std::array<uint32_t,14> values{0,0x80000000,1,0x80000001,0x3f000000,0x3f800000,0xbf800000,
        0x40000000,0x40800000,0x7f800000,0xff800000,0x7fc12345,0x7f812345,0x3eaaaaab};
    constexpr std::array<uint32_t,8> kinds{0,1,2,3,8,9,10,0xffffffff};
    constexpr std::array<int8_t,6> seats{-128,-1,0,1,2,127};
    std::mt19937_64 random(0x16d3750e2c940ull);
    uint64_t checks=0,positive=0,helperChanged=0,eventsChecked=0;
    auto fill=[&](auto& value) {
        static_assert(sizeof(value)%8==0);
        for(size_t offset=0;offset<sizeof(value);offset+=8)put(reinterpret_cast<uint8_t*>(&value)+offset,random());
    };
    tse::simd::setcsr(0x9f80);
    for(uint64_t i=0;i<cases;++i) {
        fill(state);fill(stack);fill(vehicleLookupInput);
        put(state.vehicle.data()+0x20,model);put(state.model.data()+0x6c,uint16_t(7));
        state.ped[0x1453]=uint8_t(i%11==0?1:0);state.ped[0x1479]=uint8_t(i%13==0?0x20:0);
        put(state.vehicle.data()+0xc28,kinds[(i/17)%kinds.size()]);state.vehicle[0x14a0]=uint8_t(i%19==0);
        put(state.vehicle.data()+0xd8,uint16_t((i/23)%8));state.vehicle[0xca0]=uint8_t((i/29)%4);
        const auto seat=seats[(i/31)%seats.size()];state.vehicle[0xca1]=uint8_t(seat);
        put(state.vehicle.data()+0xca8+int(seat)*8,i%3?ped:ped+8);
        state.vehicle[0x978]=uint8_t(i%37==0);state.ped[0x1090]=uint8_t((i/41)%4);
        state.vehicle[0x1fd4]=uint8_t((i/43)%32);state.vehicle[0x972]=uint8_t((i/47)%64);
        state.vehicle[0xaf6]=uint8_t(i%5!=0);state.vehicle[0x98a]=uint8_t(i%7==0?0x40:0);
        put(state.vehicle.data()+0x90,uint32_t(std::bit_cast<uint32_t>(float(int(i%31)-15))));
        put(state.vehicle.data()+0x94,uint32_t(std::bit_cast<uint32_t>(float(int((i/3)%31)-15))));
        put(state.vehicle.data()+0x98,values[(i/7)%values.size()]);put(state.vehicle.data()+0x834,values[(i/11)%values.size()]);
        put(state.vehicle.data()+0x1abc,values[(i/13)%values.size()]);put(state.vehicle.data()+0x1f84,values[(i/19)%values.size()]);
        put(state.ped.data()+0x10a0,reinterpret_cast<uint64_t>(state.intelligence.data()));
        put(state.intelligence.data()+0x370,reinterpret_cast<uint64_t>(state.manager.data()));
        put(state.ped.data()+0x10a8,i%5?reinterpret_cast<uint64_t>(state.pending.data()):uint64_t(0));
        if(i%5==0)state.ped[0x1090]&=uint8_t(~2); // Native flag2 requires its pending task, including the speed<=0 branch.
        put(state.pending.data()+0x274,uint32_t(i%3));put(state.manager.data()+0x10,i%7?uint32_t(i%3):uint32_t(0xffffffff));
        for(unsigned n=0;n<3;++n) {
            put(state.manager.data()+0x20+n*8,i%11?reinterpret_cast<uint64_t>(state.tasks[n].data()):uint64_t(0));
            put(state.tasks[n].data()+0x20,n<2?reinterpret_cast<uint64_t>(state.tasks[n+1].data()):uint64_t(0));
            put(state.tasks[n].data()+0x34,int16_t((i+n)%7-2));
        }
        for(unsigned n=0;n<4;++n) {
            state.areas[n]={std::bit_cast<uint32_t>(float(-10+n)),std::bit_cast<uint32_t>(float(-10+n)),0,0,
                std::bit_cast<uint32_t>(float(10+n)),std::bit_cast<uint32_t>(float(10+n)),values[(i+n)%values.size()],0};
        }
        put(reinterpret_cast<void*>(image.va(0x43df660)),uint16_t((i/53)%5));
        put(reinterpret_cast<void*>(image.va(0x43df658)),reinterpret_cast<uint64_t>(state.areas.data()));
        put(reinterpret_cast<void*>(image.va(0x4714024)),uint32_t(i%3==0?7:0xffff));
        put(reinterpret_cast<void*>(image.va(0x4714654)),uint32_t(i%5==0?7:0xffff));
        put(reinterpret_cast<void*>(image.va(0x4714c24)),uint32_t(i%17==0?7:0xffff));
        vehicleModeCommonReturn=random();vehicleModePlayerReturn=i%7?player:uint64_t(0);
        for(auto& x:vehicleModeSpeed)x=uint32_t(random());for(auto& x:vehicleModeControl)x=uint32_t(random());
        vehicleModeSpeed[0]=values[(i/59)%values.size()];vehicleModeControl[0]=values[(i/61)%values.size()];
        if(i%8==0) {
            state.ped[0x1453]=state.ped[0x1479]=0;put(state.vehicle.data()+0xc28,uint32_t(1));
            state.vehicle[0x14a0]=0;put(state.vehicle.data()+0xd8,uint16_t(0));state.vehicle[0xca0]=2;state.vehicle[0xca1]=0;
            put(state.vehicle.data()+0xca8,ped);state.vehicle[0x978]=0;put(state.vehicle.data()+0x834,uint32_t(0x3f800000));
            state.vehicle[0x1fd4]=state.vehicle[0x972]=0;put(state.vehicle.data()+0x1f84,uint32_t(0x3f800000));
            put(state.pending.data()+0x274,uint32_t(0));put(state.manager.data()+0x10,uint32_t(0xffffffff));
            put(reinterpret_cast<void*>(image.va(0x4714654)),uint32_t(0xffff));put(reinterpret_cast<void*>(image.va(0x4714c24)),uint32_t(0xffff));
        }
        if(i%16==2) {
            // Native mode0 with a live pending task+player reaches the authored control profile call.
            state.ped[0x1453]=state.ped[0x1479]=0;put(state.vehicle.data()+0xc28,uint32_t(0));
            state.vehicle[0x14a0]=0;put(state.vehicle.data()+0xd8,uint16_t(0));state.vehicle[0xca0]=2;state.vehicle[0xca1]=0;
            put(state.vehicle.data()+0xca8,ped);state.vehicle[0x978]=state.vehicle[0x972]=0;
            put(state.vehicle.data()+0x834,uint32_t(0x3f800000));state.vehicle[0xaf6]=1;
            put(state.ped.data()+0x10a8,reinterpret_cast<uint64_t>(state.pending.data()));put(state.pending.data()+0x274,uint32_t(0));
            vehicleModePlayerReturn=player;put(state.manager.data()+0x10,uint32_t(0xffffffff));
            put(reinterpret_cast<void*>(image.va(0x4714654)),uint32_t(0xffff));put(reinterpret_cast<void*>(image.va(0x4714c24)),uint32_t(0xffff));
        }
        const uint32_t root=i%2==0?0x16d3750:0xe2c940;vehicleLookupTarget=image.va(root);
        vehicleLookupInput.g[4]=rsp;vehicleLookupInput.g[1]=vehicle;vehicleLookupInput.g[2]=ped;
        std::memcpy(&vehicleLookupInput.x[1],&values[(i/3)%values.size()],4);
        const auto input=vehicleLookupInput;before=state;stackBefore=stack;
        vehicleModeEventCount=0;std::fill(std::begin(vehicleModeEvents),std::end(vehicleModeEvents),VehicleModeEvent{});
        vehicleLookupInvoke();vehicleLookupOutput.g[4]-=8;expected=state;stackExpected=stack;
        if(vehicleModeEventCount>16)return 1;
        std::vector<VehicleModeEvent> nativeEvents(vehicleModeEvents,vehicleModeEvents+vehicleModeEventCount);
        positive+=root==0x16d3750 && (vehicleLookupOutput.g[0]&255)!=0;
        helperChanged+=root==0xe2c940 && std::memcmp(input.x,vehicleLookupOutput.x,sizeof input.x)!=0;
        for(bool boot:{false,true}) {
            state=before;stack=stackBefore;std::memcpy(reinterpret_cast<void*>(rsp),stackExpected.data()+0x808,8);
            services.events.clear();LiftCpu cpu=input;
            if(boot) {
                tse::boot::CallbackRegisters regs;std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(rsp,image.va(root),regs);std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
            }else tse::veh::runVehicleTask(cpu,image.va(root));
            checks+=35;eventsChecked+=services.events.size();
            if(state!=expected || stack!=stackExpected || services.events!=nativeEvents || std::memcmp(&cpu,&vehicleLookupOutput,sizeof cpu)) {
                std::fprintf(stderr,"vehicle mode case%llu root%x %s CPU/stack/state/order differs events%zu/%zu\n",(unsigned long long)i,root,boot?"boot":"direct",services.events.size(),nativeEvents.size());
                for(unsigned n=0;n<16;++n)if(cpu.g[n]!=vehicleLookupOutput.g[n])std::fprintf(stderr,"g%u:%llx/%llx\n",n,(unsigned long long)cpu.g[n],(unsigned long long)vehicleLookupOutput.g[n]);
                return 1;
            }
        }
    }
    const bool covered=positive && helperChanged && std::all_of(services.calls.begin(),services.calls.end(),[](auto n){return n!=0;});
    std::printf("vehicle mode:%llu original roots/%llu direct+boot CPU/stack/state/order checks/0;positive%llu helperChanged%llu events%llu services%llu/%llu/%llu/%llu; original parent/E2/cd50c0 intact\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)positive,(unsigned long long)helperChanged,(unsigned long long)eventsChecked,
        (unsigned long long)services.calls[0],(unsigned long long)services.calls[1],(unsigned long long)services.calls[2],(unsigned long long)services.calls[3]);
    if(!covered)std::fprintf(stderr,"vehicle mode required service coverage missing\n");
    return covered?0:1;
}

// Native baa430/e1eae0, 1b806f0/4f0c30 and6d80e0; explicit native fixture state, no Game provider.
struct VehicleProfileState {
    alignas(16) std::array<uint8_t,0xa00> vehicle{};
    alignas(16) std::array<uint8_t,0x180> fragment{};
    std::array<std::array<uint8_t,0x80>,4> parts{};
    std::array<uint64_t,4> partPointers{};
    std::array<std::array<uint64_t,4>,2> types{};
    alignas(16) std::array<uint8_t,0x40> profile{};
    std::array<uint32_t,2> packet{};
    std::array<uint64_t,2> playerManager{};
    alignas(16) std::array<uint8_t,0x1100> ped{};
    alignas(16) std::array<uint8_t,0x280> pending{};
    bool operator==(const VehicleProfileState&) const=default;
};
int vehicleProfileChecks(pe::Image& image,uint64_t cases) {
    struct Services final:tse::traffic::TrafficServices {
        void call(LiftCpu&,uint64_t target,bool) final {liftBadTarget(0,target);}
    } services;
    tse::veh::BootVehicleBindings bindings(services);
    VehicleProfileState state{},before{},expected{};
    alignas(16) std::array<uint8_t,0x1000> stack{},stackBefore{},stackExpected{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+0x808);
    constexpr std::array<uint32_t,16> values{0,0x80000000,1,0x80000001,0x3e800000,0x3f000000,0x3f800000,0xbf800000,
        0x40000000,0xc0000000,0x40800000,0x7f800000,0xff800000,0x7fc12345,0x7f812345,0x3eaaaaab};
    constexpr std::array<uint32_t,8> kinds{0,1,2,6,7,24,25,0xffffffff};
    std::mt19937_64 random(0xbaa4306d80e0ull);
    uint64_t checks=0,changedSpeed=0,playerHits=0,profileChanges=0,finitePositive=0;
    std::array<uint64_t,3> roots{};
    auto fill=[&](auto& value) {
        static_assert(sizeof(value)%8==0);
        for(size_t offset=0;offset<sizeof(value);offset+=8)put(reinterpret_cast<uint8_t*>(&value)+offset,random());
    };
    tse::simd::setcsr(0x9f80);
    for(uint64_t i=0;i<cases;++i) {
        fill(state);fill(stack);fill(vehicleLookupInput);
        put(state.vehicle.data()+0x960,reinterpret_cast<uint64_t>(state.fragment.data()));
        put(state.vehicle.data()+0x9e4,values[(i/7)%values.size()]);put(state.vehicle.data()+0x9dc,values[(i/11)%values.size()]);
        state.types[0][2]=image.va(0x323d0);state.types[1][2]=image.va(0x33060);
        for(unsigned n=0;n<4;++n) {
            state.partPointers[n]=(i+n)%7?reinterpret_cast<uint64_t>(state.parts[n].data()):uint64_t(0);
            put(state.parts[n].data(),reinterpret_cast<uint64_t>(state.types[(i+n)%3==0?0:1].data()));
            state.parts[n][0x3e]=uint8_t((i+n)%2?0x80:0);
        }
        put(state.fragment.data()+0x158,reinterpret_cast<uint64_t>(state.partPointers.data()));
        put(state.fragment.data()+0x160,uint16_t((i/13)%5));
        put(state.profile.data(),values[(i/17)%values.size()]);put(state.profile.data()+4,values[(i/19)%values.size()]);
        put(state.profile.data()+0x10,kinds[(i/23)%kinds.size()]);state.profile[0x3a]=uint8_t((i/29)%4);state.profile[0x3c]=uint8_t((i/31)%4);
        state.packet={values[(i/37)%values.size()],uint32_t((i/41)%32)};
        state.ped[0x1090]=uint8_t((i/43)%256);state.playerManager[1]=reinterpret_cast<uint64_t>(state.ped.data());
        put(state.ped.data()+0x10a8,reinterpret_cast<uint64_t>(state.pending.data()));
        // Original4f0c30's warm mode uses its live manager/ped/pending and authored global profile address.
        // Cold world/input producers are outside this leaf fixture and remain required, not controlled answers.
        put(reinterpret_cast<void*>(image.va(0x434a958)),reinterpret_cast<uint64_t>(state.playerManager.data()));
        put(reinterpret_cast<void*>(image.va(0x3dfea1f)),uint8_t(1));put(reinterpret_cast<void*>(image.va(0x3dfea22)),uint8_t(0));
        const auto slot=unsigned(i%3);const uint32_t root=slot==0?0xbaa430:slot==1?0x1b806f0:0x6d80e0;
        ++roots[slot];vehicleLookupTarget=image.va(root);vehicleLookupInput.g[4]=rsp;
        vehicleLookupInput.g[1]=reinterpret_cast<uint64_t>(slot==0?state.vehicle.data():slot==1?state.ped.data():state.profile.data());
        vehicleLookupInput.g[2]=reinterpret_cast<uint64_t>(state.packet.data());
        const auto input=vehicleLookupInput;before=state;stackBefore=stack;
        vehicleLookupInvoke();vehicleLookupOutput.g[4]-=8;expected=state;stackExpected=stack;
        uint32_t outputBits{};std::memcpy(&outputBits,&vehicleLookupOutput.x[0],4);
        uint32_t sourceSpeed{};std::memcpy(&sourceSpeed,state.vehicle.data()+0x9e4,4);
        changedSpeed+=slot==0 && outputBits!=sourceSpeed;
        playerHits+=slot==1 && vehicleLookupOutput.g[0]!=0;
        profileChanges+=slot==2 && std::memcmp(input.x,vehicleLookupOutput.x,sizeof input.x)!=0;
        const float scalar=std::bit_cast<float>(outputBits);finitePositive+=slot!=1 && std::isfinite(scalar) && scalar>0;
        for(bool boot:{false,true}) {
            state=before;stack=stackBefore;std::memcpy(reinterpret_cast<void*>(rsp),stackExpected.data()+0x808,8);
            LiftCpu cpu=input;
            if(boot) {
                tse::boot::CallbackRegisters regs;std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(rsp,image.va(root),regs);std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
            }else tse::veh::runVehicleTask(cpu,image.va(root));
            checks+=35;
            if(state!=expected || stack!=stackExpected || std::memcmp(&cpu,&vehicleLookupOutput,sizeof cpu)) {
                std::fprintf(stderr,"vehicle profile case%llu root%x %s CPU/stack/state differs\n",(unsigned long long)i,root,boot?"boot":"direct");
                for(unsigned n=0;n<16;++n)if(cpu.g[n]!=vehicleLookupOutput.g[n])std::fprintf(stderr,"g%u:%llx/%llx\n",n,(unsigned long long)cpu.g[n],(unsigned long long)vehicleLookupOutput.g[n]);
                return 1;
            }
        }
    }
    std::printf("vehicle profile:%llu original roots/%llu direct+boot CPU/stack/state checks/0;roots%llu/%llu/%llu changedSpeed%llu playerHits%llu profileChanges%llu finitePositive%llu; original parents/e1eae0/4f0c30/type helpers intact; explicit warm native fixture inputs\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)roots[0],(unsigned long long)roots[1],(unsigned long long)roots[2],
        (unsigned long long)changedSpeed,(unsigned long long)playerHits,(unsigned long long)profileChanges,(unsigned long long)finitePositive);
    return changedSpeed && playerHits && profileChanges && finitePositive?0:1;
}

// Native4f0c30+5b7a60 and1b806f0 caller, on actual-layout fixture globals;701cb0 remains a required service.
struct VehiclePlayerModeState {
    std::array<uint64_t,2> manager{};
    alignas(16) std::array<uint8_t,0x1100> ped{};
    alignas(16) std::array<uint8_t,0x280> pending{};
    alignas(16) std::array<uint8_t,0x1100> owner{};
    alignas(16) std::array<uint8_t,50*0x1e0> metadata{};
    bool operator==(const VehiclePlayerModeState&) const=default;
};
int vehiclePlayerModeChecks(pe::Image& image,uint64_t cases) {
    struct Services final:tse::traffic::TrafficServices {
        std::vector<VehicleModeEvent> events;
        uint64_t calls{};
        void call(LiftCpu& cpu,uint64_t target,bool imported) final {
            const auto rva=liftCode(target);if(imported || rva!=0x701cb0)liftBadTarget(0,target);
            ++calls;VehicleModeEvent event{rva,cpu.g[1],cpu.g[2],cpu.g[8],cpu.g[9],*reinterpret_cast<const uint64_t*>(cpu.g[4])};
            std::memcpy(&event.xmm0,&cpu.x[0],4);std::memcpy(&event.xmm1,&cpu.x[1],4);std::memcpy(&event.xmm2,&cpu.x[2],4);
            events.push_back(event);cpu.g[11]=rva;cpu.g[0]=vehicleModeCommonReturn;std::memcpy(&cpu.x[0],vehicleModeSpeed.data(),16);
        }
    } services;
    tse::veh::BootVehicleBindings bindings(services);
    // Original parents, map and9ab20 remain intact; only the mandatory property terminal is controlled.
    uint8_t thunk[]{0x49,0xbb,0,0,0,0,0,0,0,0,0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    put(thunk+2,uint64_t(0x701cb0));put(thunk+12,reinterpret_cast<uint64_t>(&vehicleModeNativeLeaf));
    std::memcpy(reinterpret_cast<void*>(image.va(0x701cb0)),thunk,sizeof thunk);
    VehiclePlayerModeState state{},before{},expected{};
    alignas(16) std::array<uint8_t,0x1000> stack{},stackBefore{},stackExpected{};
    const auto rsp=reinterpret_cast<uint64_t>(stack.data()+0x808);
    constexpr std::array<int32_t,8> indices{-2,-1,0,1,2,49,50,0x7fffffff};
    constexpr std::array<uint16_t,6> counts{0,1,2,49,50,65535};
    constexpr std::array<uint32_t,5> ownerFlags{0,0x100,0x200,0x300,0x700};
    std::mt19937_64 random(0x4f0c305b7a60ull);
    uint64_t checks=0,defaultHits=0,alternateHits=0,nullManagers=0,nullPeds=0,mapHits=0,eventsChecked=0;
    std::array<uint64_t,3> roots{};
    auto fill=[&](auto& value) {
        static_assert(sizeof(value)%8==0);
        for(size_t offset=0;offset<sizeof(value);offset+=8)put(reinterpret_cast<uint8_t*>(&value)+offset,random());
    };
    tse::simd::setcsr(0x9f80);
    for(uint64_t i=0;i<cases;++i) {
        fill(state);fill(stack);fill(vehicleLookupInput);
        state.manager[1]=i%7?reinterpret_cast<uint64_t>(state.ped.data()):uint64_t(0);
        put(state.ped.data()+0x10a8,i%11?reinterpret_cast<uint64_t>(state.pending.data()):uint64_t(0));
        state.ped[0x1090]=uint8_t((i/13)%4);put(state.pending.data()+0x274,uint32_t((i/17)%3));
        put(state.pending.data()+0x240,i%19?reinterpret_cast<uint64_t>(state.owner.data()):uint64_t(0));
        put(state.owner.data()+0x1098,ownerFlags[(i/23)%ownerFlags.size()]);
        for(unsigned n=0;n<50;++n)put(state.metadata.data()+n*0x1e0+0x1b8,int32_t((i+n)%5==0?3:(i+n)%4));
        const uint64_t manager=i%5?reinterpret_cast<uint64_t>(state.manager.data()):uint64_t(0);
        put(reinterpret_cast<void*>(image.va(0x434a958)),manager);
        put(reinterpret_cast<void*>(image.va(0x3dfea1f)),uint8_t(i%31==0));put(reinterpret_cast<void*>(image.va(0x3dfea22)),uint8_t(i%37==0));
        put(reinterpret_cast<void*>(image.va(0x3dfea10)),indices[(i/29)%indices.size()]);
        put(reinterpret_cast<void*>(image.va(0x3e05d88)),counts[(i/41)%counts.size()]);
        put(reinterpret_cast<void*>(image.va(0x3e05d80)),reinterpret_cast<uint64_t>(state.metadata.data()));
        vehicleModeCommonReturn=(random()&~uint64_t(255))|uint64_t((i/43)%2);for(auto& x:vehicleModeSpeed)x=uint32_t(random());
        const auto slot=unsigned(i%3);const uint32_t root=slot==0?0x4f0c30:slot==1?0x1b806f0:0x5b7a60;
        ++roots[slot];vehicleLookupTarget=image.va(root);vehicleLookupInput.g[4]=rsp;
        vehicleLookupInput.g[1]=slot==0?uint64_t((i/47)%256):slot==1?reinterpret_cast<uint64_t>(state.ped.data()):image.va(0x3dfea10);
        nullManagers+=slot==0 && !manager;nullPeds+=slot==0 && manager && !state.manager[1];
        const auto input=vehicleLookupInput;before=state;stackBefore=stack;
        vehicleModeEventCount=0;std::fill(std::begin(vehicleModeEvents),std::end(vehicleModeEvents),VehicleModeEvent{});
        vehicleLookupInvoke();vehicleLookupOutput.g[4]-=8;expected=state;stackExpected=stack;
        if(vehicleModeEventCount>16)return 1;
        std::vector<VehicleModeEvent> nativeEvents(vehicleModeEvents,vehicleModeEvents+vehicleModeEventCount);
        defaultHits+=slot!=2 && vehicleLookupOutput.g[0]==image.va(0x3da71f8);
        alternateHits+=slot!=2 && vehicleLookupOutput.g[0]==image.va(0x3d7ec30);
        mapHits+=slot==2 && (vehicleLookupOutput.g[0]&255)!=0;
        for(bool boot:{false,true}) {
            state=before;stack=stackBefore;std::memcpy(reinterpret_cast<void*>(rsp),stackExpected.data()+0x808,8);
            services.events.clear();LiftCpu cpu=input;
            if(boot) {
                tse::boot::CallbackRegisters regs;std::memcpy(regs.xmm.data(),cpu.x,sizeof cpu.x);std::memcpy(regs.gpr.data(),cpu.g,sizeof cpu.g);
                tse::boot::runCallback(rsp,image.va(root),regs);std::memcpy(cpu.x,regs.xmm.data(),sizeof cpu.x);std::memcpy(cpu.g,regs.gpr.data(),sizeof cpu.g);
            }else tse::veh::runVehicleTask(cpu,image.va(root));
            checks+=35;eventsChecked+=services.events.size();
            if(state!=expected || stack!=stackExpected || services.events!=nativeEvents || std::memcmp(&cpu,&vehicleLookupOutput,sizeof cpu)) {
                std::fprintf(stderr,"vehicle player mode case%llu root%x %s CPU/stack/state/order differs events%zu/%zu\n",(unsigned long long)i,root,boot?"boot":"direct",services.events.size(),nativeEvents.size());
                for(unsigned n=0;n<16;++n)if(cpu.g[n]!=vehicleLookupOutput.g[n])std::fprintf(stderr,"g%u:%llx/%llx\n",n,(unsigned long long)cpu.g[n],(unsigned long long)vehicleLookupOutput.g[n]);
                return 1;
            }
        }
    }
    std::printf("vehicle player mode:%llu original roots/%llu direct+boot CPU/stack/state/order checks/0;roots%llu/%llu/%llu default%llu alternate%llu nullManagers%llu nullPeds%llu mapHits%llu events%llu property%llu; original parents/map/9ab20 intact; required701cb0 controlled\n",
        (unsigned long long)cases,(unsigned long long)checks,(unsigned long long)roots[0],(unsigned long long)roots[1],(unsigned long long)roots[2],
        (unsigned long long)defaultHits,(unsigned long long)alternateHits,(unsigned long long)nullManagers,(unsigned long long)nullPeds,(unsigned long long)mapHits,
        (unsigned long long)eventsChecked,(unsigned long long)services.calls);
    return defaultHits && alternateHits && nullManagers && nullPeds && mapHits && eventsChecked && services.calls?0:1;
}

int main(int argc, char** argv) {
    const bool vehicleSeatsOnly = argc == 4 && std::strcmp(argv[3], "--vehicle-seats") == 0;
    const bool vehiclePlayerModeOnly = argc == 4 && std::strcmp(argv[3], "--vehicle-player-mode") == 0;
    const bool vehicleProfileOnly = argc == 4 && std::strcmp(argv[3], "--vehicle-profile") == 0;
    const bool vehicleModeOnly = argc == 4 && std::strcmp(argv[3], "--vehicle-mode") == 0;
    const bool vehicleModelOnly = argc == 4 && std::strcmp(argv[3], "--vehicle-model") == 0;
    const bool factoryOnly = argc == 4 && std::strcmp(argv[3], "--state") == 0;
    const bool childOnly = argc == 4 && std::strcmp(argv[3], "--child") == 0;
    const bool carOnly = argc == 4 && std::strcmp(argv[3], "--car") == 0;
    const bool seatedOnly = argc == 4 && std::strcmp(argv[3], "--aa-state") == 0;
    const bool startupOnly = argc == 4 && std::strcmp(argv[3], "--aa-startup") == 0;
    const bool rolesOnly = argc == 4 && std::strcmp(argv[3], "--aa-roles") == 0;
    const bool helpersOnly = argc == 4 && std::strcmp(argv[3], "--aa-helpers") == 0;
    const bool packetsOnly = argc == 4 && std::strcmp(argv[3], "--aa-commands") == 0;
    const bool selectionOnly = argc == 4 && std::strcmp(argv[3], "--aa-selection") == 0;
    const bool initializeOnly = argc == 4 && std::strcmp(argv[3], "--aa-initialize") == 0;
    const bool personalityOnly = argc == 4 && std::strcmp(argv[3], "--aa-personality") == 0;
    const bool seatRoleOnly = argc == 4 && std::strcmp(argv[3], "--aa-seat-role") == 0;
    const bool cameraOnly = argc == 4 && std::strcmp(argv[3], "--aa-camera") == 0;
    const bool directorOnly = argc == 4 && std::strcmp(argv[3], "--aa-director") == 0;
    const bool groupsOnly = argc == 4 && std::strcmp(argv[3], "--aa-groups") == 0;
    const bool gateOnly = argc == 4 && std::strcmp(argv[3], "--aa-gate") == 0;
    const bool tagsOnly = argc == 4 && std::strcmp(argv[3], "--move-tags") == 0;
    if (argc != 2 && argc != 3 && !factoryOnly && !childOnly && !carOnly && !seatedOnly && !startupOnly && !rolesOnly && !helpersOnly && !packetsOnly && !selectionOnly && !initializeOnly && !gateOnly && !groupsOnly && !directorOnly && !cameraOnly && !seatRoleOnly && !personalityOnly && !vehicleModelOnly && !vehicleSeatsOnly && !vehicleModeOnly && !vehicleProfileOnly && !vehiclePlayerModeOnly && !tagsOnly) return 2;
    const uint64_t cases = argc >= 3 ? std::strtoull(argv[2], nullptr, 10) : 100000;
    if (!cases) return 2;
    auto image = pe::map(argv[1]);
    imageBase = image.base;
    imageEnd = image.base+image.size;
    if(vehicleSeatsOnly)return vehicleSeatChecks(image,cases);
    if(vehicleModeOnly)return vehicleModeChecks(image,cases);
    if(vehicleProfileOnly)return vehicleProfileChecks(image,cases);
    if(vehiclePlayerModeOnly)return vehiclePlayerModeChecks(image,cases);
    if(vehicleModelOnly)return vehicleModelChecks(image,cases);
    if(tagsOnly)return animationTagChecks(image,cases);
    if (factoryOnly) return factoryChecks(image, cases);
    if (seatedOnly) return seatedStateChecks(image, cases);
    if (startupOnly || rolesOnly || helpersOnly || packetsOnly || selectionOnly || initializeOnly || gateOnly || groupsOnly || directorOnly || cameraOnly || seatRoleOnly || personalityOnly)
        return startupChecks(image,cases,rolesOnly||helpersOnly||packetsOnly||selectionOnly||initializeOnly||gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,
            helpersOnly||packetsOnly||selectionOnly||initializeOnly||gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,packetsOnly||selectionOnly||initializeOnly||gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,
            selectionOnly||initializeOnly||gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,initializeOnly||gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,gateOnly||groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,groupsOnly||directorOnly||cameraOnly||seatRoleOnly||personalityOnly,directorOnly||cameraOnly||seatRoleOnly||personalityOnly,cameraOnly||seatRoleOnly||personalityOnly,seatRoleOnly||personalityOnly,personalityOnly);
    if (childOnly || carOnly) return childChecks(image,cases,carOnly);
    using Native = void*(__attribute__((ms_abi)) *)(void*, void*, int32_t, int32_t,
                                                   const void*, float, float, void*, const void*);
    const auto native = reinterpret_cast<Native>(image.va(0x164b4b0));
    using NativeDestroy = void(__attribute__((ms_abi)) *)(void*);
    using NativeRegister = void(__attribute__((ms_abi)) *)(void*, void*);
    const auto nativeDestroy = reinterpret_cast<NativeDestroy>(image.va(0x165c0a0));
    const auto nativeRegister = reinterpret_cast<NativeRegister>(image.va(0x33f90));
    using NativeExit = void*(__attribute__((ms_abi)) *)(void*, void*, const void*, float, void*, int32_t);
    const auto nativeExit = reinterpret_cast<NativeExit>(image.va(0x1647000));
    using NativeDestroyExit = void*(__attribute__((ms_abi)) *)(void*, uint32_t);
    const auto nativeDestroyExit = reinterpret_cast<NativeDestroyExit>(image.va(0x16f7b50));
    using NativeAA = void*(__attribute__((ms_abi)) *)(void*, void*, void*);
    using NativeAD = void*(__attribute__((ms_abi)) *)(void*);
    const auto nativeAA = reinterpret_cast<NativeAA>(image.va(0x16d6950));
    const auto nativeAD = reinterpret_cast<NativeAD>(image.va(0x16d4100));
    const auto nativeDestroyAA = reinterpret_cast<NativeDestroy>(image.va(0x16d6ea0));
    const auto nativeDestroyAD = reinterpret_cast<NativeDestroy>(image.va(0x16d4200));
    EntryServices services;
    tse::traffic::TrafficServiceScope serviceScope(services);
    tse::veh::BootVehicleBindings vehicleBindings(services);
    alignas(16) std::array<uint8_t, 0x2a0> allocation{}, initial{}, expected{};
    alignas(16) std::array<uint8_t, 0x10000> stack{};
    const uint64_t rsp = reinterpret_cast<uint64_t>(stack.data() + stack.size() - 0x100 + 8);
    const uint64_t task = reinterpret_cast<uint64_t>(allocation.data() + 16);
    ReferenceState references{}, beforeReferences{}, expectedReferences{};
    auxiliaryHeapState = &references;
    // Control only the existing native heap-free CALL16d6ef9; constructor/reference code is unmodified.
    auto* freeThunk = static_cast<uint8_t*>(mmap(reinterpret_cast<void*>(image.base + image.size + 0x200000),
        4096, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0));
    if (freeThunk == MAP_FAILED) return 2;
    freeThunk[0] = 0x48; freeThunk[1] = 0xb8;
    put(freeThunk + 2, reinterpret_cast<uint64_t>(&auxiliaryHeapFree));
    freeThunk[10] = 0xff; freeThunk[11] = 0xe0;
    const auto freeAfter = image.va(0x16d6efe);
    put(reinterpret_cast<void*>(freeAfter - 4), int32_t(reinterpret_cast<uint64_t>(freeThunk) - freeAfter));
    const auto nativeAuxiliary = reinterpret_cast<NativeAA>(image.va(0x16f2a10));
    ExitConfigState config{}, beforeConfig{};
    alignas(16) std::array<uint8_t, 0x210> exitAllocation{}, initialExit{}, expectedExit{};
    const uint64_t exitTask = reinterpret_cast<uint64_t>(exitAllocation.data() + 16);
    alignas(16) std::array<uint8_t, 0x350> aaAllocation{}, initialAA{}, expectedAA{};
    alignas(16) std::array<uint8_t, 0x1e0> adAllocation{}, initialAD{}, expectedAD{};
    const auto aaTask = reinterpret_cast<uint64_t>(aaAllocation.data() + 16);
    const auto adTask = reinterpret_cast<uint64_t>(adAllocation.data() + 16);
    // Native1388f0/138920 skip the OS critical section when its header is zero.
    put(reinterpret_cast<void*>(image.va(0x2e97430)), uint64_t(0));
    std::mt19937_64 rng(0x164b4b0);
    uint64_t checks = 0;
    uint64_t drivingChecks = 0;
    uint64_t drivingReleaseChecks = 0;
    uint64_t activeClipCases = 0, parentClipCases = 0, releasedClips = 0;
    uint64_t auxiliaryCases = 0, auxiliaryChecks = 0, auxiliaryAliases = 0;
    auto attachRetainedClip = [&](uint64_t taskAddress, uint64_t caseIndex) {
        put(references.clip.data() + 0x48, uint32_t(10 + rng() % 100));
        put(references.clip.data() + 0x28, caseIndex & 1
            ? reinterpret_cast<uint64_t>(references.clipParent.data()) : uint64_t(0));
        put(references.clipParent.data() + 0x10, uint32_t(10 + rng() % 100));
        put(reinterpret_cast<void*>(taskAddress + 0x40), caseIndex & 2
            ? reinterpret_cast<uint64_t>(references.clip.data()) : uint64_t(0));
        put(reinterpret_cast<void*>(taskAddress + 0x60), uint32_t(caseIndex % 5));
        put(reinterpret_cast<void*>(taskAddress + 0x64), uint32_t(caseIndex & 4
            ? *reinterpret_cast<const uint32_t*>(image.va(0x2e97268)) + 1
            : *reinterpret_cast<const uint32_t*>(image.va(0x2e97268))));
        put(reinterpret_cast<void*>(taskAddress + 0x70), reinterpret_cast<uint64_t>(references.clipManager.data()));
        put(reinterpret_cast<void*>(taskAddress + 0x7a), uint8_t(0x40));
        for (unsigned slot : {0x20u, 0x28u, 0x30u}) put(references.clipManager.data() + slot, uint64_t(0));
        put(references.clipManager.data() + 0x20 + (caseIndex % 3) * 8, taskAddress + 0x40);
    };
    auto releaseDriving = [&](auto& storage, uint64_t address, NativeDestroy original,
                              auto portRelease, uint64_t routine, uint64_t caseIndex) {
        const auto before = storage;
        const auto referencesBefore = references;
        const bool active = *reinterpret_cast<const uint64_t*>(storage.data() + 16 + 0x40) != 0;
        if (active) {
            ++activeClipCases;
            parentClipCases += *reinterpret_cast<const uint64_t*>(references.clip.data() + 0x28) != 0;
        }
        original(reinterpret_cast<void*>(address));
        const auto after = storage;
        const auto referencesAfter = references;
        if (active && *reinterpret_cast<const uint32_t*>(referencesAfter.clip.data() + 0x48)
                      < *reinterpret_cast<const uint32_t*>(referencesBefore.clip.data() + 0x48)) ++releasedClips;
        for (bool boot : {false, true}) {
            storage = before;
            references = referencesBefore;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = address;
                tse::boot::runCallback(rsp, G(routine), registers);
                ++drivingReleaseChecks;
                if (registers.gpr[4] != rsp) return false;
            } else portRelease(rsp, address);
            drivingReleaseChecks += 3;
            if (storage != after || references != referencesAfter ||
                std::memcmp(storage.data(), before.data(), 16) ||
                std::memcmp(storage.data() + storage.size() - 16, before.data() + before.size() - 16, 16)) {
                std::fprintf(stderr, "driving release%llx case%llu %s task/guards/registry differs\n",
                             (unsigned long long)routine, (unsigned long long)caseIndex, boot ? "boot" : "direct");
                return false;
            }
        }
        return true;
    };
    for (uint64_t i = 0; i < cases; ++i) {
        for (auto& byte : allocation) byte = uint8_t(rng());
        initial = allocation;
        tse::veh::EnterTaskInput input{};
        input.mode = std::bit_cast<int32_t>(uint32_t(rng()));
        input.seat = std::bit_cast<int32_t>(uint32_t(rng()));
        for (auto& word : input.parameters) word = uint32_t(rng());
        input.scalar6 = std::bit_cast<float>(uint32_t(rng()));
        input.scalar7 = std::bit_cast<float>(uint32_t(rng()));
        input.animationSet = uint32_t(rng());
        for (auto& byte : references.pool) byte = uint8_t(rng());
        for (auto& byte : references.nodes) byte = uint8_t(rng());
        for (auto& byte : references.vehicle) byte = uint8_t(rng());
        for (auto& byte : references.reference) byte = uint8_t(rng());
        initializeReferencePool(image, references, rng(), i);
        input.vehicle = (i & 1) ? reinterpret_cast<uint64_t>(references.vehicle.data()) : 0;
        input.reference = (i & 2) ? reinterpret_cast<uint64_t>(references.reference.data()) : 0;
        if (i % 11 == 0 && input.vehicle && input.reference) input.reference = input.vehicle;
        beforeReferences = references;
        std::array<uint8_t, sizeof input> beforeInput{};
        std::memcpy(beforeInput.data(), &input, sizeof input);
        const uint64_t er = reinterpret_cast<uint64_t>(native(reinterpret_cast<void*>(task),
            reinterpret_cast<void*>(input.vehicle),
            input.mode, input.seat, input.parameters.data(), input.scalar6, input.scalar7,
            reinterpret_cast<void*>(input.reference), &input.animationSet));
        expected = allocation;
        expectedReferences = references;
        allocation = initial;
        references = beforeReferences;
        const uint64_t pr = tse::veh::constructEnterTask(rsp, task, input);
        checks += 4;
        if (er != task || pr != er || allocation != expected ||
            std::memcmp(allocation.data(), initial.data(), 16) ||
            std::memcmp(allocation.data() + 0x290, initial.data() + 0x290, 16) ||
            std::memcmp(&input, beforeInput.data(), sizeof input) || references != expectedReferences) {
            std::fprintf(stderr, "entry case%llu return/task/input differs\n", (unsigned long long)i);
            return 1;
        }
        // Lifecycle state acquired after construction: actual registration for each additional entity slot.
        for (unsigned slot : {0x170u, 0x1b8u, 0x1e0u}) {
            if (rng() & 1) {
                const auto entity = reinterpret_cast<uint64_t>((rng() & 1) ? references.vehicle.data()
                                                                                  : references.reference.data());
                put(reinterpret_cast<void*>(task + slot), entity);
                nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(task + slot));
            }
        }
        for (auto& byte : references.resource) byte = uint8_t(rng());
        const bool resourcePresent = (i & 4) != 0;
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(task + 0x160), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        for (auto& byte : references.clip) byte = uint8_t(rng());
        for (auto& byte : references.clipParent) byte = uint8_t(rng());
        for (auto& byte : references.clipManager) byte = uint8_t(rng());
        put(references.clip.data() + 0x48, uint32_t(2 + rng() % 100));
        put(references.clip.data() + 0x28, (i & 8)
            ? reinterpret_cast<uint64_t>(references.clipParent.data()) : uint64_t(0));
        put(references.clipParent.data() + 0x10, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(task + 0x40), (i & 16)
            ? reinterpret_cast<uint64_t>(references.clip.data()) : uint64_t(0));
        put(reinterpret_cast<void*>(task + 0x60), uint32_t(i % 5));
        const uint32_t time = uint32_t(rng());
        put(reinterpret_cast<void*>(task + 0x64), time);
        put(reinterpret_cast<void*>(image.va(0x2e97268)), i & 32 ? time + 1 : time);
        put(reinterpret_cast<void*>(task + 0x70), reinterpret_cast<uint64_t>(references.clipManager.data()));
        put(references.clipManager.data() + 0x20, uint64_t(0));
        put(references.clipManager.data() + 0x28, uint64_t(0));
        put(references.clipManager.data() + 0x30, uint64_t(0));
        put(references.clipManager.data() + 0x20 + (i % 3) * 8, task + 0x40);
        // Native deferred-release flag keeps the manager's remaining slots live; no replacement manager call.
        put(reinterpret_cast<void*>(task + 0x7a), uint8_t(0x40));
        initial = allocation;
        beforeReferences = references;
        nativeDestroy(reinterpret_cast<void*>(task));
        expected = allocation;
        expectedReferences = references;
        allocation = initial;
        references = beforeReferences;
        tse::veh::destroyEnterTask(rsp, task);
        checks += 3;
        if (allocation != expected || references != expectedReferences ||
            std::memcmp(&input, beforeInput.data(), sizeof input)) {
            std::fprintf(stderr, "entry lifecycle case%llu task/input/registry differs\n", (unsigned long long)i);
            return 1;
        }
        for (auto& byte : config.table) byte = uint8_t(rng());
        for (auto& entry : config.entries) for (auto& byte : entry) byte = uint8_t(rng());
        const uint16_t bucketCount = uint16_t(i % 5);
        config.buckets.fill(0);
        put(config.table.data() + 0x30, reinterpret_cast<uint64_t>(config.buckets.data()));
        put(config.table.data() + 0x38, bucketCount);
        constexpr uint32_t configKey = 0xb8db31cf;
        for (unsigned n = 0; n < config.entries.size(); ++n) {
            put(config.entries[n].data(), n == 2 && i % 3 ? configKey : configKey ^ (n + 1));
            put(config.entries[n].data() + 0x28, n == 2 ? uint64_t(0)
                : reinterpret_cast<uint64_t>(config.entries[n + 1].data()));
        }
        put(config.entries[2].data() + 0x20, uint8_t(i & 1 ? 2 : 0));
        put(config.entries[2].data() + 0x24, uint32_t(i & 2 ? 2 : 3));
        put(config.entries[2].data() + 0x18, uint8_t(i & 4 ? 0 : 127));
        if (bucketCount) config.buckets[configKey % bucketCount] = reinterpret_cast<uint64_t>(config.entries.data());
        put(reinterpret_cast<void*>(image.va(0x29c76f0)), reinterpret_cast<uint64_t>(config.table.data()));
        beforeConfig = config;
        for (auto& byte : exitAllocation) byte = uint8_t(rng());
        initialExit = exitAllocation;
        tse::veh::ExitTaskInput exitInput{};
        exitInput.vehicle = input.vehicle;
        exitInput.reference = input.reference;
        exitInput.parameters = input.parameters;
        exitInput.scalar4 = std::bit_cast<float>(uint32_t(rng()));
        exitInput.index6 = std::bit_cast<int32_t>(uint32_t(rng()));
        std::array<uint8_t, sizeof exitInput> beforeExitInput{};
        std::memcpy(beforeExitInput.data(), &exitInput, sizeof exitInput);
        beforeReferences = references;
        const auto exitResult = reinterpret_cast<uint64_t>(nativeExit(reinterpret_cast<void*>(exitTask),
            reinterpret_cast<void*>(exitInput.vehicle), exitInput.parameters.data(), exitInput.scalar4,
            reinterpret_cast<void*>(exitInput.reference), exitInput.index6));
        expectedExit = exitAllocation;
        expectedReferences = references;
        exitAllocation = initialExit;
        references = beforeReferences;
        const auto portExitResult = tse::veh::constructExitTask(rsp, exitTask, exitInput);
        checks += 5;
        if (exitResult != exitTask || portExitResult != exitResult || exitAllocation != expectedExit ||
            std::memcmp(exitAllocation.data(), initialExit.data(), 16) ||
            std::memcmp(exitAllocation.data() + 0x200, initialExit.data() + 0x200, 16) ||
            std::memcmp(&exitInput, beforeExitInput.data(), sizeof exitInput) ||
            references != expectedReferences || config != beforeConfig) {
            std::fprintf(stderr, "exit constructor case%llu return/task/input/registry/config differs\n",
                         (unsigned long long)i);
            return 1;
        }
        if (i & 64) {
            const auto entity = reinterpret_cast<uint64_t>(references.reference.data());
            put(reinterpret_cast<void*>(exitTask + 0x160), entity);
            nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(exitTask + 0x160));
        }
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(exitTask + 0x140), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        initialExit = exitAllocation;
        beforeReferences = references;
        const auto destroyExitResult = reinterpret_cast<uint64_t>(nativeDestroyExit(reinterpret_cast<void*>(exitTask), 0));
        expectedExit = exitAllocation;
        expectedReferences = references;
        exitAllocation = initialExit;
        references = beforeReferences;
        const auto portDestroyExitResult = tse::veh::destroyExitTask(rsp, exitTask);
        checks += 4;
        if (destroyExitResult != exitTask || portDestroyExitResult != destroyExitResult ||
            exitAllocation != expectedExit || references != expectedReferences ||
            std::memcmp(&exitInput, beforeExitInput.data(), sizeof exitInput) || config != beforeConfig) {
            std::fprintf(stderr, "exit release case%llu return/task/input/registry/config differs\n",
                         (unsigned long long)i);
            return 1;
        }
        // Native seated task storage: AA330 bytes, AD1c0 bytes. Preserve constructor-unwritten
        // bytes and both guards; reuse the same real reference registry as the enter/exit roots.
        for (auto& byte : aaAllocation) byte = uint8_t(rng());
        for (auto& byte : adAllocation) byte = uint8_t(rng());
        initialAA = aaAllocation;
        initialAD = adAllocation;
        const auto helper = i & 2 ? reinterpret_cast<uint64_t>(references.clipManager.data()) : uint64_t(0);
        beforeReferences = references;
        const auto aaResult = reinterpret_cast<uint64_t>(nativeAA(reinterpret_cast<void*>(aaTask),
            reinterpret_cast<void*>(input.vehicle), reinterpret_cast<void*>(helper)));
        expectedAA = aaAllocation;
        expectedReferences = references;
        for (bool boot : {false, true}) {
            aaAllocation = initialAA;
            references = beforeReferences;
            uint64_t result;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = aaTask;
                registers.gpr[2] = input.vehicle;
                registers.gpr[8] = helper;
                tse::boot::runCallback(rsp, G(0x16d6950), registers);
                result = registers.gpr[0];
                ++drivingChecks;
                if (registers.gpr[4] != rsp) return 1;
            } else result = tse::veh::constructDrivingAATask(rsp, aaTask, input.vehicle, helper);
            drivingChecks += 4;
            if (aaResult != aaTask || result != aaResult || aaAllocation != expectedAA ||
                std::memcmp(aaAllocation.data(), initialAA.data(), 16) ||
                std::memcmp(aaAllocation.data() + 0x340, initialAA.data() + 0x340, 16) ||
                references != expectedReferences) {
                std::fprintf(stderr, "AA constructor case%llu %s return/task/guards/registry differs\n",
                             (unsigned long long)i, boot ? "boot" : "direct");
                return 1;
            }
        }
        if (i & 8) {
            ++auxiliaryCases;
            const uint64_t auxiliary = reinterpret_cast<uint64_t>(references.auxiliary.data() + 16);
            const uint64_t subobject = auxiliary + 0x10;
            const uint64_t ped = i % 11 == 0 ? input.vehicle : input.reference;
            auxiliaryAliases += ped && ped == input.vehicle;
            for (auto& byte : references.auxiliary) byte = uint8_t(rng());
            const auto auxiliaryBefore = references;
            const auto expectedReturn = reinterpret_cast<uint64_t>(nativeAuxiliary(
                reinterpret_cast<void*>(subobject), reinterpret_cast<void*>(input.vehicle), reinterpret_cast<void*>(ped)));
            const auto auxiliaryAfter = references;
            for (bool boot : {false, true}) {
                references = auxiliaryBefore;
                uint64_t result;
                if (boot) {
                    tse::boot::CallbackRegisters registers{};
                    registers.gpr[1] = subobject;
                    registers.gpr[2] = input.vehicle;
                    registers.gpr[8] = ped;
                    tse::boot::runCallback(rsp, G(0x16f2a10), registers);
                    result = registers.gpr[0];
                    ++auxiliaryChecks;
                    if (registers.gpr[4] != rsp) return 1;
                } else result = tse::veh::constructDrivingAuxiliary(rsp, subobject, input.vehicle, ped);
                auxiliaryChecks += 4;
                if (result != expectedReturn || result != subobject || references != auxiliaryAfter ||
                    std::memcmp(references.auxiliary.data(), auxiliaryBefore.auxiliary.data(), 16) ||
                    std::memcmp(references.auxiliary.data()+0x70, auxiliaryBefore.auxiliary.data()+0x70, 16)) {
                    std::fprintf(stderr, "auxiliary constructor case%llu %s return/state/registry/guards differs\n",
                        (unsigned long long)i, boot ? "boot" : "direct");
                    return 1;
                }
            }
            // Existing AA destructor owns this acquired allocation at+250, independently of the creator callback.
            put(reinterpret_cast<void*>(aaTask + 0x250), auxiliary);
        }
        attachRetainedClip(aaTask, i);
        if (!releaseDriving(aaAllocation, aaTask, nativeDestroyAA, tse::veh::destroyDrivingAATask, 0x16d6ea0, i))
            return 1;
        beforeReferences = references;
        const auto adResult = reinterpret_cast<uint64_t>(nativeAD(reinterpret_cast<void*>(adTask)));
        expectedAD = adAllocation;
        expectedReferences = references;
        for (bool boot : {false, true}) {
            adAllocation = initialAD;
            references = beforeReferences;
            uint64_t result;
            if (boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[1] = adTask;
                tse::boot::runCallback(rsp, G(0x16d4100), registers);
                result = registers.gpr[0];
                ++drivingChecks;
                if (registers.gpr[4] != rsp) return 1;
            } else result = tse::veh::constructDrivingADTask(rsp, adTask);
            drivingChecks += 4;
            if (adResult != adTask || result != adResult || adAllocation != expectedAD ||
                std::memcmp(adAllocation.data(), initialAD.data(), 16) ||
                std::memcmp(adAllocation.data() + 0x1d0, initialAD.data() + 0x1d0, 16) ||
                references != expectedReferences) {
                std::fprintf(stderr, "AD constructor case%llu %s return/task/guards/registry differs\n",
                             (unsigned long long)i, boot ? "boot" : "direct");
                return 1;
            }
        }
        // Acquired seated-task references are registered by the native function before teardown.
        // Retained resource counts deliberately keep last-owner allocation/deletion outside this oracle.
        for (unsigned slot : {0x120u, 0x128u, 0x158u, 0x1a0u}) {
            if (rng() & 1) {
                const auto entity = reinterpret_cast<uint64_t>((rng() & 1) ? references.vehicle.data()
                                                                         : references.reference.data());
                put(reinterpret_cast<void*>(adTask + slot), entity);
                nativeRegister(reinterpret_cast<void*>(entity), reinterpret_cast<void*>(adTask + slot));
            }
        }
        put(references.resource.data() + 0x210, uint32_t(2 + rng() % 100));
        put(reinterpret_cast<void*>(adTask + 0x148), resourcePresent
            ? reinterpret_cast<uint64_t>(references.resource.data()) : uint64_t(0));
        attachRetainedClip(adTask, i);
        if (!releaseDriving(adAllocation, adTask, nativeDestroyAD, tse::veh::destroyDrivingADTask, 0x16d4200, i))
            return 1;
    }
    std::printf("vehicle_entry_oracle:%llu native-reference enter/release/exit/release cases/%llu return+guarded-task+input+registry+config checks/0\n",
                (unsigned long long)cases, (unsigned long long)checks);
    std::printf("seated AA/AD construction:%llu cases/%llu direct+boot return+guarded-task+registry+stack checks/0\n",
                (unsigned long long)cases, (unsigned long long)drivingChecks);
    std::printf("seated AA/AD release:%llu cases/%llu direct+boot guarded-task+registry+stack checks/0; last-owner/physics services required\n",
                (unsigned long long)cases, (unsigned long long)drivingReleaseChecks);
    std::printf("seated auxiliary:%llu native construction/%llu direct+boot return+whole-state+registry+guard checks/0; "
                "%llu aliased references/%llu heap-release boundaries; allocator required\n",
                (unsigned long long)auxiliaryCases, (unsigned long long)auxiliaryChecks,
                (unsigned long long)auxiliaryAliases, (unsigned long long)references.heapObservation[0]);
    std::printf("seated clip release:%llu active/%llu parents/%llu native count decreases; residual base+40 branch not reached\n",
                (unsigned long long)activeClipCases, (unsigned long long)parentClipCases, (unsigned long long)releasedClips);
    if (cases >= 16 && (!auxiliaryCases || !auxiliaryAliases || references.heapObservation[0] != auxiliaryCases)) return 1;
    if (cases >= 4 && (!activeClipCases || !parentClipCases || releasedClips != activeClipCases)) return 1;
}
