#include "simulator.h"
#include "tse/physics_update.h"
#include "tse/traffic.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/crt.h"
#include "../../core/lifted/runtime.h"
#include "../../core/lifted/teb.h"

namespace tse::physics {

namespace {

timer::TimerHost* gTimer = nullptr;
uint64_t hostCounter() { return gTimer->counter(); }

#include "1080ae0.inc"

}  // namespace

void simulatorStep(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, timer::TimerHost& timer) {
    struct Scope {
        timer::TimerHost* prior = gTimer;
        ~Scope() { gTimer = prior; }
    } scope;
    gTimer = &timer;
    f1080ae0::liftedSimulatorStep(rsp, reinterpret_cast<const void*>(simulator), dt, lastSlice);
}

void flushLevel(uint64_t rsp, uint64_t level) {
    LiftCpu cpu{};
    cpu.g[4] = rsp;
    cpu.g[1] = level;
    f1080ae0::f1ec8f30(cpu);
}

void NativeUpdateServices::step(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice) {
    simulatorStep(rsp, simulator, dt, lastSlice, timer_);
}

void NativeUpdateServices::flushLevel(uint64_t rsp, uint64_t level) {
    physics::flushLevel(rsp, level);
}

void ragdollSwitch(uint64_t rsp, uint64_t ped) {
    f1080ae0::liftedRagdollSwitch(rsp, reinterpret_cast<const void*>(ped));
}

}  // namespace tse::physics
