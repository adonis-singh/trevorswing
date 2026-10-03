#include "tse/vehicle_tasks.h"
#include "tse/gta_image.h"
#include "tse/traffic.h"
#include "../boot/boot.h"
#include "../core/lifted/runtime.h"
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
}  // namespace tse::veh
