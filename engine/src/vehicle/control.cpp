#include "tse/vehicle_tasks.h"
#include "../core/lifted/runtime.h"

namespace tse::veh {
namespace {
#include "control_history.inc"
}
void updateControlHistory(uint64_t rsp, uint64_t channel, uint8_t phase, uint32_t sampleTime) {
    f6d58b0::updateControlHistory(rsp, reinterpret_cast<const void*>(channel), phase, sampleTime);
}
uint8_t heldControl(uint64_t rsp, uint64_t channel, uint32_t duration,
                    float threshold, const ControlQueryOptions& options) {
    return f6d58b0::heldControl(rsp, reinterpret_cast<const void*>(channel), duration, threshold, &options);
}
} // namespace tse::veh
