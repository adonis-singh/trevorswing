// Native vehicle-task construction on the boot-created GTA image and reference registry.
#pragma once
#include <array>
#include <cstdint>

namespace tse::veh {
// Constructor164b4b0 arguments; scalar6/7 retain native slots until their task meanings are resolved.
struct EnterTaskInput {
    uint64_t vehicle{};
    int32_t mode{}, seat{};
    std::array<uint32_t, 3> parameters{};
    float scalar6{}, scalar7{};
    uint64_t reference{};
    uint32_t animationSet{};
};
// task is an aligned, caller-owned0x280-byte allocation. rsp is an aligned native entry stack with
// shadow space and five argument slots above it. Non-null references require the live native registry.
// Does not allocate, schedule or assign the owning ped; native construction preserves those boundaries.
uint64_t constructEnterTask(uint64_t rsp, uint64_t task, const EnterTaskInput& input);
// Native165c0a0 releases references and clip/resource owners. The task allocation remains caller-owned;
// release requires bound native services and must follow removal from the owning ped/task scheduler.
void destroyEnterTask(uint64_t rsp, uint64_t task);
struct ExitTaskInput {
    uint64_t vehicle{};
    std::array<uint32_t, 3> parameters{};
    float scalar4{};
    uint64_t reference{};
    int32_t index6{-1};
};
// Native1647000 on a caller-owned aligned0x1f0-byte allocation and entry stack. Requires the live
// boot config table and bound native services; owning ped, scheduling and vehicle exit remain separate.
uint64_t constructExitTask(uint64_t rsp, uint64_t task, const ExitTaskInput& input);
// Native16f7b50 with flags0: releases exit-task references/owners, retains the caller-owned allocation.
uint64_t destroyExitTask(uint64_t rsp, uint64_t task);
// Native seated-driving constructors16d6950/16d4100. Caller owns aligned0x330/0x1c0
// allocations; AA takes the actual vehicle and existing MoVE helper. Boot-created task bases,
// handle defaults and reference registration remain required services. No owning ped/scheduler is supplied.
uint64_t constructDrivingAATask(uint64_t rsp, uint64_t task, uint64_t vehicle, uint64_t moveHelper);
uint64_t constructDrivingADTask(uint64_t rsp, uint64_t task);
// Native16f2a10 constructs the0x40-byte reference/control subobject at auxiliary allocation+10.
// The owning AA state16d9240 separately allocates0x60 bytes and initializes its surrounding fields.
// Caller supplies actual vehicle/ped references and the live reference registry; allocation stays separate.
uint64_t constructDrivingAuxiliary(uint64_t rsp, uint64_t subobject, uint64_t vehicle, uint64_t ped);
// Native16d6ea0/16d4200 release actual references, resources and pending physics owners.
// Caller retains the task allocation; remove the task from its scheduler before release.
// Live allocator/physics and last-owner virtual deletion remain required native services.
void destroyDrivingAATask(uint64_t rsp, uint64_t task);
void destroyDrivingADTask(uint64_t rsp, uint64_t task);
// Enter-task callbacks with the actual owning ped at+10 and native world/task/TLS inputs.
// Only captured branches are translated; missing services, targets and branches fail explicitly.
uint32_t enterPre(uint64_t rsp, uint64_t task);      // 165d590, vf+a8
uint32_t enterPost(uint64_t rsp, uint64_t task);     // 166e2f0, vf+b0
uint32_t enterFrame(uint64_t rsp, uint64_t task);    // 1670b10, vf+f0
uint32_t enterSignals(uint64_t rsp, uint64_t task);  // 1670bd0, vf+118
// Exit-task callbacks with the actual owning ped, seat/vehicle, current TLS and world state.
uint32_t exitPre(uint64_t rsp, uint64_t task);       // 168e950, vf+a8
uint32_t exitPost(uint64_t rsp, uint64_t task);      // 16952f0, vf+b0
uint32_t exitSignals(uint64_t rsp, uint64_t task);   // 1695d20, vf+118
// Native164fa10 in-vehicle decision: returns the native integer code and may update task+144/+14c.
// task is the actual current in-vehicle task, ped its owning ped; consumes native control/history/world state.
// Captured exit-history branches only; an unobserved request path fails explicitly rather than forcing exit.
uint32_t exitDecision(uint64_t rsp, uint64_t task, uint64_t ped);
// Native CControl channel update6d58b0: channel is caller-owned0x48 bytes, history is its native
// optional64*0x14-byte ring at+40. phase/sampleTime are actual caller inputs; no device values are invented.
void updateControlHistory(uint64_t rsp, uint64_t channel, uint8_t phase, uint32_t sampleTime);
struct ControlQueryOptions { float deadZone{}; uint32_t flags{}; };
// Native6d6340 checks every retained sample in duration against threshold, applying supplied native options.
uint8_t heldControl(uint64_t rsp, uint64_t channel, uint32_t duration,
                    float threshold, const ControlQueryOptions& options);
}  // namespace tse::veh
