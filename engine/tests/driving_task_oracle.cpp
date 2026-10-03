// Full native AA/AD post callbacks vs lift: return values and every task/vehicle byte, signed seat counts,
// absent/present/duplicate occupants, null vehicle and all flag patterns. Post callees are unchanged.
// AD frame additionally checks its complete wrapper with only the existing MoVE callee controlled.
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>
#include "../../tests/math/pe.h"
#include "tse/vehicle_driving.h"
#include "tse/vehicle_boot.h"
#include "../src/core/lifted/runtime.h"
#include "boot.h"

namespace {
uint64_t imageBase;
template<class T> void put(void* dst, T value) { std::memcpy(dst,&value,sizeof value); }
[[noreturn]] void unresolved(const char* what) { std::fprintf(stderr,"driving_task_oracle: %s\n",what); std::exit(2); }
struct MoveCall {
    uint64_t helper;
    uint32_t dt;
    bool operator==(const MoveCall&) const = default;
};
std::vector<MoveCall> moveCalls;
uint64_t frameRsp;
void move(uint64_t helper,uint32_t dt) {
    moveCalls.push_back({helper,dt});
    put(reinterpret_cast<void*>(helper+0x20),dt); // Controlled callee writes prove the actual object argument.
}
extern "C" void __attribute__((ms_abi)) nativeMove(void* helper,float dt) {
    uint32_t bits;std::memcpy(&bits,&dt,4);move(reinterpret_cast<uint64_t>(helper),bits);
}
}
// Linker wrapping is test-only; runtime uses the one existing entry_callbacks1634bd0 body.
extern "C" void __wrap_lift_1634bd0(LiftCpu& cpu) {
    if(cpu.g[4]!=frameRsp-0x30)unresolved("AD frame MoVE callee stack");
    uint32_t bits;std::memcpy(&bits,&cpu.x[1],4);move(cpu.g[1],bits);
}
uint64_t G(uint64_t rva) { return imageBase+rva; }
uint64_t liftCode(uint64_t address) { return address-imageBase; }
[[noreturn]] void liftBadTarget(uint64_t, uint64_t) { unresolved("untranslated call"); }
[[noreturn]] void liftUnreached(uint64_t) { unresolved("untranslated path"); }

int main(int argc,char** argv) {
    if(argc<2||argc>3)return 2;
    auto image=pe::map(argv[1]); imageBase=image.base;
    using Fn=uint32_t(__attribute__((ms_abi)) *)(void*);
    auto aa=reinterpret_cast<Fn>(image.va(0x16df240));
    auto ad=reinterpret_cast<Fn>(image.va(0x16d5ba0));
    uint64_t cases=argc==3?std::strtoull(argv[2],nullptr,10):200000;
    if(!cases)return 2;
    alignas(16) std::array<uint8_t,0x330> task,port,original;
    alignas(16) std::array<uint8_t,0x2000> vehicle,vehicleBefore;
    alignas(16) std::array<uint8_t,0x10000> stack{};
    const uint64_t rsp=reinterpret_cast<uint64_t>(stack.data()+stack.size()-0x1000+8);
    std::mt19937_64 rng(0x16df24016d5ba0ull);
    uint64_t checks=0,bad=0,nulls=0,negative=0,present=0,absent=0;
    auto check=[&](bool okay,uint64_t i,const char* what) {
        ++checks;
        if(!okay && bad++<10) std::printf("case%llu %s differs\n",(unsigned long long)i,what);
    };
    for(uint64_t i=0;i<cases;++i) {
        for(auto& b:task)b=uint8_t(rng());
        // Cycling through every flag byte covers both removed-bit states with all neighboring bits.
        task[0x274]=uint8_t(i); port=task;
        auto er=aa(task.data()); auto pr=tse::veh::drivingAAPost(rsp,(uint64_t)port.data());
        check(er==pr,i,"AA return"); check(task==port,i,"AA task");
        for(auto& b:vehicle)b=uint8_t(rng());
        int8_t count=int8_t(i);
        vehicle[0xca0]=uint8_t(count);
        uint64_t ped=(rng()%16)*0x10;
        for(unsigned j=0;j<127;++j) put(vehicle.data()+0xca8+8*j,(rng()%16)*0x10);
        if(count>0 && i%3==0) put(vehicle.data()+0xca8+(rng()%unsigned(count))*8,ped);
        if(count>0 && i%3==1) ped=0x400;  // absent from all slots
        put(task.data()+0x10,ped);
        uint64_t veh=i%5==0?0:(uint64_t)vehicle.data(); put(task.data()+0x120,veh);
        if(!veh)++nulls;
        else if(count<=0)++negative;
        else {
            bool found=false;
            for(unsigned j=0;j<unsigned(count);++j) {
                uint64_t occupant;std::memcpy(&occupant,vehicle.data()+0xca8+8*j,8);
                found|=occupant==ped;
            }
            if(found)++present; else ++absent;
        }
        port=task; vehicleBefore=vehicle;
        er=ad(task.data()); original=task;
        check(vehicle==vehicleBefore,i,"AD native vehicle");
        pr=tse::veh::drivingADPost(rsp,(uint64_t)port.data());
        check(er==pr,i,"AD return"); check(original==port,i,"AD task");
        check(vehicle==vehicleBefore,i,"AD port vehicle");
    }
    const auto postChecks=checks,postBad=bad;
    // Only the MoVE callee is replaced, on both original and translated sides. This is a wrapper
    // contract, not native clip evaluation/IK proof; actual playback retains the existing body.
    const uint8_t jump[]{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};
    std::memcpy(reinterpret_cast<void*>(image.va(0x1634bd0)),jump,sizeof jump);
    put(reinterpret_cast<void*>(image.va(0x1634bd0)+2),reinterpret_cast<uint64_t>(&nativeMove));
    const auto frame=reinterpret_cast<Fn>(image.va(0x16d5bf0));
    struct Services final : tse::traffic::TrafficServices {
        void call(LiftCpu&,uint64_t,bool) final { unresolved("AD wrapper unexpected external service"); }
    } services;
    tse::veh::BootVehicleBindings binding(services);
    frameRsp=rsp;
    alignas(16) std::array<uint8_t,0x1100> ped{};
    for(auto& byte:ped)byte=uint8_t(rng());
    const uint64_t taskAddress=reinterpret_cast<uint64_t>(task.data());
    const uint64_t helper=taskAddress+0x158;
    uint64_t frameChecks=0,frameCalls=0,skipped=0;
    for(uint64_t i=0;i<cases;++i) {
        for(auto& byte:task)byte=uint8_t(rng());
        put(task.data()+0x10,reinterpret_cast<uint64_t>(ped.data()));
        ped[0x1090]=uint8_t(i); // Every neighboring flag bit plus all four native ped modes.
        const uint32_t dt=uint32_t(rng());put(reinterpret_cast<void*>(G(0x2e97274)),dt);
        const auto initial=task;
        const auto beforePed=ped;
        moveCalls.clear();const auto er=frame(task.data());const auto expectedTask=task;
        const auto expectedCalls=moveCalls;
        const bool calls=(ped[0x1090]&3)!=2;
        if(calls)++frameCalls;else ++skipped;
        if(expectedCalls.size()!=unsigned(calls) ||
           (calls && expectedCalls[0]!=MoveCall{helper,dt}))unresolved("native AD frame call arguments");
        for(bool boot:{false,true}) {
            task=initial;moveCalls.clear();uint64_t pr;
            if(boot) {
                tse::boot::CallbackRegisters registers{};
                registers.gpr[0]=rng();registers.gpr[1]=taskAddress;
                tse::boot::runCallback(rsp,G(0x16d5bf0),registers);
                pr=registers.gpr[0];++frameChecks;
                check(registers.gpr[4]==rsp,i,"AD boot entry stack");
            } else pr=tse::veh::drivingADFrame(rsp,taskAddress);
            frameChecks+=4;
            check(pr==er,i,"AD frame return");check(task==expectedTask,i,"AD frame whole task");
            check(ped==beforePed,i,"AD frame whole ped");check(moveCalls==expectedCalls,i,"AD frame call arguments");
        }
    }
    std::printf("AA/AD post %llu cases/%llu checks/%llu mismatches; null%llu nonpositive%llu present%llu absent%llu: %s\n",
        (unsigned long long)cases,(unsigned long long)postChecks,(unsigned long long)postBad,
        (unsigned long long)nulls,(unsigned long long)negative,(unsigned long long)present,(unsigned long long)absent,postBad?"FAIL":"PASS");
    std::printf("AD frame direct+boot:%llu cases/%llu checks;MoVEcalls%llu mode2skips%llu;controlledcallee only: %s\n",
        (unsigned long long)cases,(unsigned long long)frameChecks,(unsigned long long)frameCalls,
        (unsigned long long)skipped,bad!=postBad?"FAIL":"PASS");
    return bad?1:0;
}
