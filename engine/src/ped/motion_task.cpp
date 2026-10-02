#include "motion_task.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>

#include "../core/lifted/runtime.h"
#include "../physics/ped/pedphys.h"

namespace tse::pedtask {
namespace {

using pedphys::cameraHeading;
using pedphys::cameraPitch;
using pedphys::g_teb;

#include "190ca90.inc"

const void* ptr(uint64_t a) { return reinterpret_cast<const void*>(a); }

}  // namespace

uint32_t locoPost(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    return f190ca90::liftedLocoPost(rsp, ptr(task));
}

uint8_t locoSignals(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    return f190ca90::liftedLocoSignals(rsp, ptr(task));
}

uint32_t motionPre(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    return f190ca90::liftedMotionPre(rsp, ptr(task));
}

uint32_t motionPost(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    return f190ca90::liftedMotionPost(rsp, ptr(task));
}

void motionF0(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    f190ca90::liftedMotionF0(rsp, ptr(task));
}

uint8_t motionSignals(uint64_t rsp, uint64_t task) {
    pedphys::tebOnce();
    return f190ca90::liftedMotionSignals(rsp, ptr(task));
}

}  // namespace tse::pedtask
