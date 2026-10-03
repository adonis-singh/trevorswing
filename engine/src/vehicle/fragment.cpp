#include "tse/vehicle_fragment.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {
thread_local const FragmentBuffers* fragmentBuffers = nullptr;
#include "4dac40.inc"
}

uint64_t placeFragment(uint64_t rsp, uint64_t map, const FragmentBuffers& buffers) {
    const auto* previous = fragmentBuffers;
    fragmentBuffers = &buffers;
    const uint64_t result = f4dac40::liftedPlaceFragment(rsp, nullptr, reinterpret_cast<const void*>(map), 0, 0);
    fragmentBuffers = previous;
    return result;
}

}  // namespace tse::veh
