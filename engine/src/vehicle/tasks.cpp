#include "tse/vehicle_tasks.h"
#include "tse/gta_image.h"
#include "tse/traffic.h"
#include "../boot/boot.h"
#include "../core/lifted/runtime.h"
#include "../core/lifted/teb.h"
#include <cstring>

namespace tse::veh {
namespace {
void callTaskRelease(LiftCpu& cpu, uint64_t routine, uint64_t entryRsp) {
    const auto callerRsp = cpu.g[4];
    cpu.g[4] = entryRsp;
    tse::traffic::TaskReleaseCall(cpu, routine);
    if (cpu.g[4] != entryRsp) {
        std::fprintf(stderr, "vehicle: native task release changed its entry stack pointer\n");
        std::abort();
    }
    cpu.g[4] = callerRsp;
}
#include "task_cleanup.inc"
#include "task_construction.inc"
#include "entry_callbacks.inc"
#include "exit_decision.inc"
}
uint64_t constructEnterTask(uint64_t rsp, uint64_t task, const EnterTaskInput& input) {
    const uint64_t parameters = reinterpret_cast<uint64_t>(input.parameters.data());
    const uint64_t animationSet = reinterpret_cast<uint64_t>(&input.animationSet);
    // Native164b4c6..4e8 reads arguments5..9 at entryRSP+28..48; the existing boot dispatcher owns callees.
    std::memcpy(reinterpret_cast<void*>(rsp + 0x28), &parameters, sizeof parameters);
    std::memcpy(reinterpret_cast<void*>(rsp + 0x30), &input.scalar6, sizeof input.scalar6);
    std::memcpy(reinterpret_cast<void*>(rsp + 0x38), &input.scalar7, sizeof input.scalar7);
    std::memcpy(reinterpret_cast<void*>(rsp + 0x40), &input.reference, sizeof input.reference);
    std::memcpy(reinterpret_cast<void*>(rsp + 0x48), &animationSet, sizeof animationSet);
    return boot::runCallback(rsp, gtaAddr(0x164b4b0), task, input.vehicle,
                             uint32_t(input.mode), uint32_t(input.seat));
}
void destroyEnterTask(uint64_t rsp, uint64_t task) {
    f165c0a0::destroyEnterTask(rsp, reinterpret_cast<const void*>(task));
}
uint64_t constructExitTask(uint64_t rsp, uint64_t task, const ExitTaskInput& input) {
    // Native1647019/21 consume argument5 reference and argument6 integer at entryRSP+28/+30.
    std::memcpy(reinterpret_cast<void*>(rsp + 0x28), &input.reference, sizeof input.reference);
    std::memcpy(reinterpret_cast<void*>(rsp + 0x30), &input.index6, sizeof input.index6);
    return f1647000::constructExitTask(rsp, reinterpret_cast<const void*>(task),
                                     reinterpret_cast<const void*>(input.vehicle),
                                     input.parameters.data(), input.scalar4);
}
uint64_t destroyExitTask(uint64_t rsp, uint64_t task) {
    return f165c0a0::destroyExitTask(rsp, reinterpret_cast<const void*>(task), 0);
}
uint64_t constructDrivingAATask(uint64_t rsp, uint64_t task, uint64_t vehicle, uint64_t moveHelper) {
    return f1647000::constructDrivingAATask(rsp, reinterpret_cast<const void*>(task),
        reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(moveHelper));
}
uint64_t constructDrivingADTask(uint64_t rsp, uint64_t task) {
    return f1647000::constructDrivingADTask(rsp, reinterpret_cast<const void*>(task));
}
uint64_t constructDrivingAuxiliary(uint64_t rsp, uint64_t subobject, uint64_t vehicle, uint64_t ped) {
    return f1647000::constructDrivingAuxiliary(rsp, reinterpret_cast<const void*>(subobject),
        reinterpret_cast<const void*>(vehicle), reinterpret_cast<const void*>(ped));
}
void destroyDrivingAATask(uint64_t rsp, uint64_t task) {
    f165c0a0::destroyDrivingAATask(rsp, reinterpret_cast<const void*>(task));
}
void destroyDrivingADTask(uint64_t rsp, uint64_t task) {
    f165c0a0::destroyDrivingADTask(rsp, reinterpret_cast<const void*>(task));
}
uint32_t enterPre(uint64_t rsp, uint64_t task) {
    return f165d590::enterPre(rsp, reinterpret_cast<const void*>(task));
}
uint32_t enterPost(uint64_t rsp, uint64_t task) {
    return f165d590::enterPost(rsp, reinterpret_cast<const void*>(task));
}
uint32_t enterFrame(uint64_t rsp, uint64_t task) {
    return f165d590::enterFrame(rsp, reinterpret_cast<const void*>(task));
}
uint32_t enterSignals(uint64_t rsp, uint64_t task) {
    return f165d590::enterSignals(rsp, reinterpret_cast<const void*>(task));
}
uint32_t exitPre(uint64_t rsp, uint64_t task) {
    return f165d590::exitPre(rsp, reinterpret_cast<const void*>(task));
}
uint32_t exitPost(uint64_t rsp, uint64_t task) {
    return f165d590::exitPost(rsp, reinterpret_cast<const void*>(task));
}
uint32_t exitSignals(uint64_t rsp, uint64_t task) {
    return f165d590::exitSignals(rsp, reinterpret_cast<const void*>(task));
}
uint32_t exitDecision(uint64_t rsp, uint64_t task, uint64_t ped) {
    return f164fa10::exitDecision(rsp, reinterpret_cast<const void*>(task),
                                 reinterpret_cast<const void*>(ped));
}
}  // namespace tse::veh
