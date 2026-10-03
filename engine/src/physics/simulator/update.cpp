#include "tse/physics_update.h"
#include "../../core/lifted/runtime.h"

namespace tse::physics {
SlicePlan physicsSlices(float gameStep, float rawFrameTime, uint8_t coarse, uint8_t setting,
                        uint8_t inhibitSingleSlice) {
    const auto step = simd::set_ss(gameStep);
    const auto limit = simd::set_ss(0x1.111112p-5f); // native float bits 3d088889 at 25f69d0
    const auto threshold = coarse || setting ? limit : simd::set_ss(0x1.111112p-6f); // 2655ffc
    const auto flags = simd::comi_ss(threshold, simd::set_ss(rawFrameTime));
    SlicePlan result{2, simd::cvtss_f32(simd::mul_ss(simd::set_ss(0.5f), step)), inhibitSingleSlice};
    if (!flags.cf && !flags.zf) {
        if (!inhibitSingleSlice) {
            result.count = 1;
            result.dt = simd::cvtss_f32(simd::min_ss(step, limit));
        }
        result.inhibitSingleSlice = 0;
    }
    return result;
}
namespace {
thread_local UpdateServices* updateHost = nullptr;
#include "update.inc"
}

void simulatorUpdate(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, UpdateServices& services) {
    struct Scope {
        UpdateServices* prior = updateHost;
        ~Scope() { updateHost = prior; }
    } scope;
    updateHost = &services;
    f1080dd0::liftedSimulatorUpdate(rsp, reinterpret_cast<const void*>(simulator), dt, lastSlice);
}
} // namespace tse::physics
