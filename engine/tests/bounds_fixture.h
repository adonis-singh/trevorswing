// Existing static-bounds recording oracles serialize locks and omit placement profiling callbacks.
#pragma once
#include "traffic_fixture.h"

struct BoundsFixture final : tse::traffic::TrafficServices {
    void call(LiftCpu& cpu, uint64_t target, bool import) final {
        if (!import) switch (liftCode(target)) {
        case 0x241aa30: return; // Native stack probe; caller owns the reserved stack pages.
        case 0x1e9f1b0: case 0x1e9f1d0: return; // Controlled placement bracket only.
        }
        common.call(cpu, target, import);
    }
    TrafficFixture common{[](uint64_t)->uint64_t { liftBadTarget(0,0x1392b0); }};
};
