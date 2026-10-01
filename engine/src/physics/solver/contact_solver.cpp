#include "contact_solver.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"

namespace tse::physics {

const uint8_t* gTeb = nullptr;

namespace {

#include "1f164c0.inc"

}  // namespace

void contactSolve(uint64_t solver, uint64_t manifolds, float dt) {
    f1f164c0::liftedContactSolve(reinterpret_cast<const void*>(solver), reinterpret_cast<const void*>(manifolds), dt);
}

}  // namespace tse::physics
