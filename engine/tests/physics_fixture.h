// Recorded NM queue fixture only: native replay patches141f70 to run the same existing worker inline.
#pragma once
#include "../src/core/lifted/crt.h"
#include "traffic_fixture.h"
#include "tse/euphoria.h"

struct PhysicsFixture final : tse::traffic::TrafficServices {
    explicit PhysicsFixture(TrafficFixture::VehicleCall vehicle=nullptr)
        : common([](uint64_t)->uint64_t {liftBadTarget(0,0x1392b0);},vehicle) {}
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        if(import && liftCode(target)==0x5121f0c) { cpu.g[0]=liftTimeGetTime();return; }
        if(!import && liftCode(target)==0x141f70) {
            tse::euphoria::runTask(cpu);
            return;
        }
        common.call(cpu,target,import);
    }
    // These captures require no traffic pool allocations. A new allocation path remains an explicit stop.
    TrafficFixture common;
};
