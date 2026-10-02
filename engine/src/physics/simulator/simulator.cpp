#include "simulator.h"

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
    gTimer = &timer;
    f1080ae0::liftedSimulatorStep(rsp, reinterpret_cast<const void*>(simulator), dt, lastSlice);
    gTimer = nullptr;
}

void ragdollSwitch(uint64_t rsp, uint64_t ped) {
    f1080ae0::liftedRagdollSwitch(rsp, reinterpret_cast<const void*>(ped));
}

}  // namespace tse::physics
