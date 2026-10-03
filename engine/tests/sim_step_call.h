// The rage simulator step 0x1080ae0 (tse::physics::simulatorStep, src/physics/simulator) as a held call (held_step.h,
// simulator.spec sim_step): for tse_simulator_replay, and for tse_nm_replay on the steps between a pedestrian's NM calls.
// Both runs read the game's QueryPerformanceCounter values of the step (simulator.spec step_counter and step_timer,
// <dir>/run).
#pragma once

#include "physics_fixture.h"
#include "body_residue.h"
#include "../src/core/lifted/teb.h"
#include "../src/physics/simulator/simulator.h"
#include "tse/physics_update.h"

namespace sim_step {

constexpr uint64_t kQpcSlot = 0x512162c;

MSABI inline int qpc(uint64_t* counter) {
    *counter = held::counter();
    return 1;
}

struct RecordedTimer : tse::timer::TimerHost {
    uint64_t counter() override { return held::counter(); }
};

// This capture starts at the inner slice. Exercise the runtime's actual solver binding; reaching
// an outer-update service from this entry is an error, not a recorded-answer fallback.
struct RecordedServices : tse::physics::NativeUpdateServices {
    using NativeUpdateServices::NativeUpdateServices;
    void postStepPass(uint64_t, uint64_t) override { std::abort(); }
    void completed(uint64_t, uint64_t, uint64_t) override { std::abort(); }
};

inline float dtOf(const ts::Regs& r) {
    float dt;
    std::memcpy(&dt, r.xmm[1], 4);
    return dt;
}

// the bodies of the active articulated colliders (the collider job 0x1077ec0): level [simulator +8], u16 count
// +0x14, collider k = [level+0x70][u16 [level+0x78][k]]; type +0x10 1 or 2 is articulated, its body +0x278
inline held::Residue residue(const std::function<uint64_t(uint64_t)>& q, const ts::Regs& r) {
    const uint64_t level = q(r.rcx + 8);
    held::Residue words;
    for (uint64_t k = 0; k < (q(level + 0x14) & 0xffff); k++) {
        const uint64_t collider = q(q(level + 0x70) + 8 * (q(q(level + 0x78) + 2 * k) & 0xffff));
        if ((uint32_t)q(collider + 0x10) - 1 > 1) continue;
        const held::Residue body = bodyResidue(q, q(collider + 0x278));
        words.insert(words.end(), body.begin(), body.end());
    }
    return words;
}

// job count / inline flag pairs: the solver's prepare job 0x1072020 and iteration 0x1f18430, the collider jobs of
// 0x1080290 and 0x1080640, 0x1080800 and the collision iterations 0x107c670
inline held::Call call() {
    return {"sim_step",
            {{0x4ef09b8, 0x4ef09bc}, {0x4ef09c8, 0x4ef09cc}, {0x4ef09d4, 0x4ef09d8},
             {0x4ef09dc, 0x4ef09e0}, {0x4ef09e4, 0x4ef09e8}, {0x4ef09f0, 0x4ef09f4}},
            [](const ts::Regs& r) {
                *(uint64_t*)(gd::g_exe.base + kQpcSlot) = (uint64_t)&qpc;
                useTls(held::g_tlsBlock);
                std::printf("step: simulator %#lx dt %g last slice %u\n", (unsigned long)r.rcx, dtOf(r), (uint32_t)r.r8);
            },
            0x1080ae0,
            [](const ts::Regs& r) {
                RecordedTimer timer;
                RecordedServices services(timer);
                services.step(r.rsp, r.rcx, dtOf(r), (uint32_t)r.r8);
            },
            held::placeWakeNobody,
            "step_counter",
            residue,
            {},
            "step_timer"};
}

}  // namespace sim_step
