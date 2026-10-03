#include "tse/vehicle_fragment.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {
#include "4dac40.inc"
}

uint64_t placeFragment(uint64_t rsp, uint64_t map) {
    return f4dac40::liftedPlaceFragment(rsp, nullptr, reinterpret_cast<const void*>(map), 0, 0);
}

}  // namespace tse::veh
