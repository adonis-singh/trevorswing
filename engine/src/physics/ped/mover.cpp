#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../../core/lifted/runtime.h"
#include "pedphys.h"

namespace tse::pedphys {
namespace {

#include "1b49250.inc"

}  // namespace

void mover(uint64_t rsp, uint64_t ped, float dt) {
    tebOnce();
    f1b49250::liftedMover(rsp, reinterpret_cast<const void*>(ped), dt);
}

}  // namespace tse::pedphys
