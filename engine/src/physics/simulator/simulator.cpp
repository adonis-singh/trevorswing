#include "tse/physics_simulator.h"
#include "tse/physics_update.h"
#include "tse/traffic.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

#include "../../core/lifted/crt.h"
#include "../../core/lifted/runtime.h"
#include "../../core/lifted/teb.h"

namespace tse::physics {

namespace {

timer::TimerHost* gTimer = nullptr;
uint64_t hostCounter() {
    if(!gTimer)throw std::logic_error("simulator: native counter host required");
    return gTimer->counter();
}

#include "1080ae0.inc"

void runCpu(LiftCpu& cpu, uint64_t target) {
    switch (liftCode(target)) {
    case 0x1080ae0: f1080ae0::f1080ae0(cpu); return;
    case 0x1ec8f30: f1080ae0::f1ec8f30(cpu); return;
    case 0x1b44430: f1080ae0::f1b44430(cpu); return;
    case 0x1b849c0: f1080ae0::f1b849c0(cpu); return;
    case 0x1077ec0: f1080ae0::lift_1077ec0(cpu); return;
    case 0x10768f0: f1080ae0::lift_10768f0(cpu); return;
    case 0x10767e0: f1080ae0::lift_10767e0(cpu); return;
    default: liftBadTarget(0, liftCode(target));
    }
}

}  // namespace

void runSimulatorPhysics(LiftCpu& cpu, uint64_t target, uint64_t actualTeb, timer::TimerHost* timer) {
    NativeTebScope thread(reinterpret_cast<const uint8_t*>(actualTeb));
    if(liftCode(target)==0x1080ae0&&!timer)throw std::invalid_argument("simulator step: native counter host required");
    struct Scope {
        timer::TimerHost* prior = gTimer;
        ~Scope() { gTimer = prior; }
    } scope;
    gTimer = timer;
    runCpu(cpu,target);
}

void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, timer::TimerHost& timer) {
    LiftCpu cpu{};
    cpu.g[4]=rsp;cpu.g[1]=simulator;cpu.g[8]=lastSlice;cpu.x[1]=simd::set_ss(dt);
    runSimulatorPhysics(cpu,G(0x1080ae0),reinterpret_cast<uint64_t>(nativeTeb()),&timer);
}

void flushLevel(uint64_t rsp, uint64_t level) {
    LiftCpu cpu{};
    cpu.g[4] = rsp;
    cpu.g[1] = level;
    runSimulatorPhysics(cpu,G(0x1ec8f30),reinterpret_cast<uint64_t>(nativeTeb()),nullptr);
}

void NativeUpdateServices::step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) {
    simulatorStep(rsp, simulator, dt, lastSlice, timer_);
}

void NativeUpdateServices::flushLevel(uint64_t rsp, uint64_t level) {
    physics::flushLevel(rsp, level);
}

}  // namespace tse::physics
