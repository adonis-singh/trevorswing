// GTA traffic AI translated instruction by instruction (lifted/*.inc, regenerate with
// engine/tools/traffic/lift_ai.sh). The translations run on GTA-layout objects (CVehicle, its intelligence and task
// tree, CPathFind) at their GTA addresses, read globals in the mapped image (G) and dispatch virtual calls on the GTA
// function in the slot (liftCode); G, liftCode, liftUnreached and liftBadTarget come from the program
// (core/lifted/runtime.h), rand and the math imports from the shared lifted CRT (core/lifted/crt.h), so the
// translations that call these share one rand seed and one TEB (core/lifted/teb.h).

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "tse/simd.h"
#include "tse/traffic.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::traffic {

AllocFn gAlloc = nullptr;

namespace {

#include "lifted/dd2140.inc"
#include "lifted/f7a350.inc"

}  // namespace

void VehicleAIStep(uint64_t rsp, uint64_t vehicle, uint64_t rdx, float dt) {
    fdd2140::liftedVehicleAI(rsp, reinterpret_cast<const void*>(vehicle), rdx, dt);
}

void DeferredDrain(uint64_t rsp) { ff7a350::liftedDeferredDrain(rsp); }

}  // namespace tse::traffic
