// GTA-layout driving tasks: typeaa/vtable26b05e0 and typead/vtable26b0210 from driving.spec.
#pragma once
#include <cstdint>

namespace tse::veh {
// Caller-owned stack at entry rsp, as the vehicle physics translations. All task/vehicle bytes are native layouts.
uint32_t drivingAAPost(uint64_t rsp, uint64_t task);  // 16df240, vf+b0: clear task+274 bit5
uint32_t drivingADPost(uint64_t rsp, uint64_t task);  // 16d5ba0, vf+b0: vehicle+ca0 seat membership
}  // namespace tse::veh
