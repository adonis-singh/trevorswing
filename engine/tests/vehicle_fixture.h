// Serialized vehicle-recording services, identically controlled in the native recording oracle.
#pragma once
#include "traffic_fixture.h"
#include "tse/vehicle_boot.h"
#include <vector>

struct VehicleFixture final : tse::traffic::TrafficServices {
    VehicleFixture(uint64_t (*allocate)(uint64_t),std::vector<uint64_t>& jobs)
        : common(allocate,tse::veh::runVehicleTask),jobs(jobs) {}
    void call(LiftCpu& cpu,uint64_t target,bool import) final {
        auto* g=cpu.g;
        const auto rva=liftCode(target);
        if(import)switch(rva) {
        case 0x512291c: {
            // Native ae8f00 comparator: unsigned u32 hash. Wine bsearch_s probe order.
            const auto key=rd<uint32_t>(g[1]);
            int64_t lo=0,hi=static_cast<int64_t>(g[8])-1;
            g[0]=0;
            while(lo<=hi) {
                const auto mid=lo+(hi-lo)/2;
                const auto address=g[2]+mid*g[9];
                const auto value=rd<uint32_t>(address);
                if(key==value) {g[0]=address;break;}
                if(key<value)hi=mid-1;else lo=mid+1;
            }
            return;
        }
        case 0x5121564: {
            // Single-thread INIT_ONCE fixture; runtime uses its required native import.
            const auto once=rd<uint64_t>(g[1]);
            if((once&3)==2) {
                wr<uint32_t>(g[8],0);
                if(g[9])wr<uint64_t>(g[9],once&~3ull);
                g[0]=1;
            } else if(g[2]&1)g[0]=0;
            else {wr<uint64_t>(g[1],1);wr<uint32_t>(g[8],1);g[0]=1;}
            return;
        }
        case 0x512156c: wr<uint64_t>(g[1],g[8]|2);g[0]=1;return;
        }
        if(!import)switch(rva) {
        case 0x141f70: jobs.push_back(g[1]);g[0]=0;return;
        case 0xdd2140: tse::traffic::VehicleAIStep(cpu);return;
        }
        common.call(cpu,target,import);
    }
    TrafficFixture common;
    std::vector<uint64_t>& jobs;
};
