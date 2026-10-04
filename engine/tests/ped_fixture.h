// Native ped replay boundaries: same serial lock/animation patches, camera output from installed original.
#pragma once
#include "traffic_fixture.h"
#include "../src/physics/ped/pedphys.h"
struct PedFixture final:tse::traffic::TrafficServices {
    using Camera=simd::f32x4(*)(uint64_t);
    explicit PedFixture(Camera heading=nullptr,Camera pitch=nullptr):heading(heading),pitch(pitch){}
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        if(!import)switch(liftCode(target)) {
        case 0x241aa30:case 0xc15d50:return;
        case 0xff1b00:tse::traffic::FragmentChildEnabled(cpu);return;
        case 0x15f120:if(!heading)liftBadTarget(0,0x15f120);cpu.x[0]=heading(cpu.g[1]);return;
        case 0x15f480:if(!pitch)liftBadTarget(0,0x15f480);cpu.x[0]=pitch(cpu.g[1]);return;
        }
        common.call(cpu,target,import);
    }
    Camera heading,pitch;
    TrafficFixture common{[](uint64_t)->uint64_t{liftBadTarget(0,0x1392b0);}};
};
