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
}  // namespace tse::veh
