#include "tse/vehicle_driving.h"
#include "tse/traffic.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"

namespace tse::veh {
namespace {
#include "driving.inc"
#include "driving_signals.inc"
#include "driving_frames.inc"
#include "driving_ad_frame.inc"
#include "driving_pre.inc"
}
uint32_t drivingADState(uint64_t rsp, uint64_t task, int32_t state, int32_t stage) {
    LiftCpu cpu{};
    cpu.g[4] = rsp;
    cpu.g[1] = task;
    cpu.g[2] = uint32_t(state);
    cpu.g[8] = uint32_t(stage);
    tse::traffic::VehicleTaskState(cpu);
    return uint32_t(cpu.g[0]);
}
uint32_t drivingAAState(uint64_t rsp, uint64_t task, int32_t state, int32_t stage) {
    LiftCpu cpu{};
    cpu.g[4] = rsp;
    cpu.g[1] = task;
    cpu.g[2] = uint32_t(state);
    cpu.g[8] = uint32_t(stage);
    tse::traffic::SeatedTaskState(cpu);
    return uint32_t(cpu.g[0]);
}
uint32_t initializeDrivingAA(uint64_t rsp, uint64_t task) {
    LiftCpu cpu{};
    cpu.g[4] = rsp;
    cpu.g[1] = task;
    tse::traffic::SeatedTaskStartup(cpu);
    return uint32_t(cpu.g[0]);
}
uint32_t drivingAAPre(uint64_t rsp, uint64_t task) {
    return f16d7130::drivingAAPre(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingAAFrame(uint64_t rsp, uint64_t task) {
    return f16df820::drivingAAFrame(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingADFrame(uint64_t rsp, uint64_t task) {
    return f16d5bf0::drivingADFrame(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingADPre(uint64_t rsp, uint64_t task) {
    return f16df820::drivingADPre(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingAAPost(uint64_t rsp, uint64_t task) {
    return f16df240::drivingAAPost(rsp, reinterpret_cast<const void*>(task));
}
uint32_t drivingADPost(uint64_t rsp, uint64_t task) {
    return f16df240::drivingADPost(rsp, reinterpret_cast<const void*>(task));
}
uint8_t drivingAASignals(uint64_t rsp, uint64_t task) {
    return f16e0140::drivingAASignals(rsp, reinterpret_cast<const void*>(task));
}
uint8_t drivingADSignals(uint64_t rsp, uint64_t task) {
    return f16e0140::drivingADSignals(rsp, reinterpret_cast<const void*>(task));
}
}  // namespace tse::veh
