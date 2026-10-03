// Native ped replay boundaries: same serial lock/animation patches, camera output from installed original.
#pragma once
#include "traffic_fixture.h"
#include "../src/physics/ped/pedphys.h"
struct PedFixture final:tse::traffic::TrafficServices {
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        if(!import)switch(liftCode(target)) {
        case 0x241aa30:case 0xc15d50:return;
        case 0x15f120:cpu.x[0]=tse::pedphys::cameraHeading(cpu.g[1]);return;
        case 0x15f480:cpu.x[0]=tse::pedphys::cameraPitch(cpu.g[1]);return;
        }
        common.call(cpu,target,import);
    }
    TrafficFixture common{[](uint64_t)->uint64_t{liftBadTarget(0,0x1392b0);}};
};
