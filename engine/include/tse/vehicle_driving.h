// GTA-layout driving tasks: typeaa/vtable26b05e0 and typead/vtable26b0210 from driving.spec.
#pragma once
#include <cstdint>

namespace tse::veh {
// Native16d5790 on the existing seated AD task: signed native state and stage, unchanged numeric values.
// State2/stage0 creates its AA child through the required native allocator/constructor/link services.
uint32_t drivingADState(uint64_t rsp, uint64_t task, int32_t state, int32_t stage);
// Native16d8e20 seated AA state callback; state0/stage1 requires its native startup creator16d9240.
// Three previously captured state callees retain their canonical guarded bodies; other callees require services.
uint32_t drivingAAState(uint64_t rsp, uint64_t task, int32_t state, int32_t stage);
// Native16d9240 state0/stage1 startup; consumes actual task owner/vehicle and may create its auxiliary.
// Requires live heap/reference/world/task/animation services, with the owning scheduler supplied separately.
uint32_t initializeDrivingAA(uint64_t rsp, uint64_t task);
// Caller-owned stack at entry rsp, as the vehicle physics translations. All task/vehicle bytes are native layouts.
uint32_t drivingAAPre(uint64_t rsp, uint64_t task);  // 16d7130, vf+a8: native task/TLS allocator and clocks
uint32_t drivingAAPost(uint64_t rsp, uint64_t task);  // 16df240, vf+b0: clear task+274 bit5
uint32_t drivingADPost(uint64_t rsp, uint64_t task);  // 16d5ba0, vf+b0: vehicle+ca0 seat membership
uint32_t drivingAAFrame(uint64_t rsp, uint64_t task);  // 16df820, vf+f0
uint32_t drivingADFrame(uint64_t rsp, uint64_t task);  // 16d5bf0, vf+f0; mode2 skips, other modes call existing MoVE1634bd0
uint32_t drivingADPre(uint64_t rsp, uint64_t task);  // 16d43c0, vf+a8: seat/ped setup and frame state
// vf+118 signal paths observed in driving-task-clock-1003; unobserved branches/targets fail explicitly.
uint8_t drivingAASignals(uint64_t rsp, uint64_t task);  // 16e0140
uint8_t drivingADSignals(uint64_t rsp, uint64_t task);  // 16d5c20
}  // namespace tse::veh
