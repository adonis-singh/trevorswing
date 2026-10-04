// Controlled services used only by traffic/vehicle recording oracles, identically patched into native code.
#pragma once
#include "tse/traffic.h"
#include "tse/world_process.h"
#include "../src/core/lifted/runtime.h"

struct TrafficFixture final : tse::traffic::TrafficServices {
    using VehicleCall=void (*)(LiftCpu&,uint64_t);
    explicit TrafficFixture(uint64_t (*allocate)(uint64_t),VehicleCall vehicle=nullptr) : allocate(allocate),vehicle(vehicle) {}
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        auto* g=cpu.g;
        const auto rva=liftCode(target);
        if(import) {
            switch(rva) {
            case 0x5121374:case 0x51215ac:case 0x5081008: return; // serialized fixture only
            case 0x5121784: g[0]=0;return; // captured simulator poll/ragdoll switch, patched identically in native
            case 0x512292c: g[0]=crtRand(); return;
            case 0x512162c: wr<uint64_t>(g[1],0);g[0]=1;return;
            default: liftBadTarget(0,rva);
            }
        }
        switch(rva) {
        // Native AA state callees retain their canonical bodies and entry CPU/stack/TLS.
        case 0x16d9b20:case 0x16db300:case 0x16db600:
        case 0xe8de40:case 0xe89bb0:case 0x16d3980:case 0x16d3750:case 0xde87f0:case 0xdf5670:
        case 0x1b60c10:case 0x1bb0:case 0x15d1e30:case 0xbaa430:case 0x1b806f0:case 0x6d80e0:
            tse::traffic::SeatedTaskCall(cpu,target);return;
        case 0x13662f0:case 0x133ced0:case 0xcd50c0:
            if(!vehicle)liftBadTarget(0,rva);
            vehicle(cpu,target);return;
        // Canonical GameObject lifetime helpers run on the recorded native manager/pool state.
        case 0xa84250:case 0xa9c120:
            tse::traffic::WorldEntityHelper(cpu,target);return;
        case 0x1392b0: g[0]=allocate(g[2]);return;
        case 0x139650:case 0x33580:case 0x33f90: return;
        case 0x1388f0:case 0x138920:case 0x138150:case 0x1381b0: return; // single-thread physics fixture only
        case 0x701cb0: g[0]=0;return;
        case 0x138250:case 0x1382a0: g[0]=g[1]!=0;return;
        case 0x33e90: wr<uint64_t>(g[1],g[2]);return;
        case 0x8ba40:
            wr<uint16_t>(g[1],rd<uint16_t>(g[2]));wr<uint64_t>(g[1]+8,rd<uint64_t>(g[2]+8));g[0]=g[1];return;
        case 0x141f70: {
            // Recorded oracles serialize workers. A real runtime instead runs the native queue service.
            LiftCpu job{};job.g[4]=g[4];job.g[1]=g[1];
            tse::traffic::PopulationJob(job,rd<uint64_t>(g[1]+0x60));g[0]=job.g[0];return;
        }
        default: liftBadTarget(0,rva);
        }
    }
    uint64_t (*allocate)(uint64_t);
    VehicleCall vehicle;
};
