#include "tse/physics_update.h"
#include <bit>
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
thread_local SliceServices* sliceHost = nullptr;
thread_local CompletionServices* completionHost = nullptr;
thread_local FrameServices* frameHost = nullptr;
thread_local const uint8_t* frameTeb = nullptr;
uint32_t bits(simd::f32x4 value) { return std::bit_cast<uint32_t>(simd::cvtss_f32(value)); }
#include "update.inc"
#include "slice.inc"
#include "completion.inc"
#include "frame.inc"
}

void simulatorUpdate(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, UpdateServices& services) {
    struct Scope {
        UpdateServices* prior = updateHost;
        ~Scope() { updateHost = prior; }
    } scope;
    updateHost = &services;
    f1080dd0::liftedSimulatorUpdate(rsp, reinterpret_cast<const void*>(simulator), dt, lastSlice);
}

void simulationSlice(uint64_t rsp, float dt, uint32_t slice, SliceServices& services) {
    struct Scope {
        SliceServices* prior = sliceHost;
        ~Scope() { sliceHost = prior; }
    } scope;
    sliceHost = &services;
    f1049a80::liftedSimulationSlice(rsp, dt, slice);
}
void collisionCompletion(uint64_t rsp, CompletionServices& services) {
    struct Scope {
        CompletionServices* prior = completionHost;
        ~Scope() { completionHost = prior; }
    } scope;
    completionHost = &services;
    f1828060::liftedComplete(rsp);
}
void physicsFrame(uint64_t rsp, uint64_t teb, FrameServices& services) {
    struct Scope {
        FrameServices* prior = frameHost;
        const uint8_t* priorTeb = frameTeb;
        ~Scope() { frameHost = prior; frameTeb = priorTeb; }
    } scope;
    frameHost = &services;
    frameTeb = reinterpret_cast<const uint8_t*>(teb);
    f1049720::liftedPhysicsFrame(rsp);
}
} // namespace tse::physics
