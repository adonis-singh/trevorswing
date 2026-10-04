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

void colliderCall(LiftCpu& cpu,uint64_t target) {
    switch(liftCode(target)) {
    case 0x1077ec0:f1077ec0::f1077ec0(cpu);return;
    case 0x1cadf30:f1077ec0::f1cadf30(cpu);return;
    case 0x1cae5b0:f1077ec0::f1cae5b0(cpu);return;
    case 0x1caebb0:f1077ec0::f1caebb0(cpu);return;
    default:liftBadTarget(0,liftCode(target));
    }
}
}  // namespace tse::pedphys
