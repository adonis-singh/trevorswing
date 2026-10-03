#include "tse/vehicle_driving.h"
#include "../core/lifted/runtime.h"

namespace tse::veh {
namespace {
#include "driving.inc"
}
uint32_t drivingAAPost(uint64_t rsp, uint64_t task) {
    return f16df240::drivingAAPost(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingADPost(uint64_t rsp, uint64_t task) {
    return f16df240::drivingADPost(rsp, reinterpret_cast<const void*>(task));
}
}  // namespace tse::veh
