#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"
#include "tse/traffic.h"

namespace tse::pedphys {
namespace {

#include "1b49250.inc"

}  // namespace

void mover(uint64_t rsp, uint64_t ped, float dt) {
    tebOnce();
    f1b49250::liftedMover(rsp, reinterpret_cast<const void*>(ped), dt);
}

void moverCall(LiftCpu& cpu) {f1b49250::lift_1b49250(cpu);}
}  // namespace tse::pedphys
