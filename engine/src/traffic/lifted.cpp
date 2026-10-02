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

uint64_t runJob(uint64_t rsp, uint64_t job);

#include "lifted/f02a30.inc"
#include "lifted/94ec30.inc"

// 0x141f70(job), the job enqueue: the job runs on the calling thread, entered as the job worker 0x1427f0 calls it
// ([job+0x60](job)) with the enqueue's entry rsp (lift_ai.sh binds the tail jump 0xf07988 of 0xf07670).
uint64_t runJob(uint64_t rsp, uint64_t job) {
    const uint64_t fn = liftCode(rd<uint64_t>(job + 0x60));
    if (fn == 0xf02a30) return ff02a30::liftedPopulationJob(rsp, reinterpret_cast<const void*>(job));
    if (fn == 0x94ec30) return f94ec30::liftedPedJob(rsp, reinterpret_cast<const void*>(job));
    liftBadTarget(0x141f70, fn);
}

#include "lifted/dd2140.inc"
#include "lifted/f7a350.inc"
#include "lifted/f03890.inc"
#include "lifted/d6a9d0.inc"
#include "lifted/1b64bf0.inc"

}  // namespace

void VehicleAIStep(uint64_t rsp, uint64_t vehicle, uint64_t rdx, float dt) {
    fdd2140::liftedVehicleAI(rsp, reinterpret_cast<const void*>(vehicle), rdx, dt);
}

void DeferredDrain(uint64_t rsp) { ff7a350::liftedDeferredDrain(rsp); }
void VehicleControls(uint64_t rsp, uint64_t task, uint64_t item) {
  ff7a350::liftedVehicleControls(rsp, reinterpret_cast<const void*>(task), reinterpret_cast<const void*>(item));
}

void VehiclePopulation(uint64_t rsp) { ff03890::liftedVehiclePopulation(rsp); }

void PedPopulation(uint64_t rsp) { fd6a9d0::liftedPedPopulation(rsp); }
void PedAIStep(uint64_t rsp, uint64_t ped, uint64_t rdx, float dt) {
  f1b64bf0::liftedPedAI(rsp, reinterpret_cast<const void*>(ped), rdx, dt);
}
uint64_t VehicleCreate(uint64_t rsp, uint64_t factory, uint64_t model, uint64_t r8, uint64_t r9) {
  return ff03890::liftedVehicleCreate(rsp, reinterpret_cast<const void*>(factory), reinterpret_cast<const void*>(model),
                                      r8, r9);
}

}  // namespace tse::traffic
