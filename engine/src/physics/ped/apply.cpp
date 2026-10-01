#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {
namespace {

#include "1b610b0.inc"

}  // namespace

void applyVelocity(uint64_t ped, float dt, uint64_t collider) {
    f1b610b0::liftedApply(reinterpret_cast<const void*>(ped), dt, reinterpret_cast<const void*>(collider));
}

}  // namespace tse::pedphys
