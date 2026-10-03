#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"
#include "tse/traffic.h"

namespace tse::pedphys {
namespace {

#include "1077ec0.inc"

}  // namespace

void colliderJob(uint64_t job) {
    tebOnce();
    f1077ec0::liftedColliderJob(reinterpret_cast<const void*>(job));
}

void colliderCall(LiftCpu& cpu) {f1077ec0::lift_1077ec0(cpu);}
}  // namespace tse::pedphys
