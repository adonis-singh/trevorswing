// Live world/frame services backed by translated boot state, native traffic workers and physics.
#pragma once
#include <functional>
#include "tse/traffic_boot.h"
#include "tse/world_frame.h"
#include "tse/physics_runtime.h"
#include "tse/vehicle_boot.h"

namespace tse::traffic {

class BootPhysicsServices final : public physics::PhysicsServices {
public:
    explicit BootPhysicsServices(timer::TimerHost& timer) : timer_(timer) {}
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t rcx=0,uint64_t rdx=0,
                  uint64_t r8=0,uint64_t r9=0,std::array<uint32_t,3> xmm={}) final;
private:
    timer::TimerHost& timer_;
};

class BootWorldServices final : public ControlServices {
public:
    BootWorldServices(timer::TimerHost& timer,uint64_t teb) : boot_(timer),physics_(teb,boot_) {}
    uint64_t call(uint64_t rsp,uint64_t target,uint64_t rcx=0,uint64_t rdx=0,
                  uint64_t r8=0,uint64_t r9=0,uint32_t xmm0=0) final;
private:
    BootPhysicsServices boot_;
    physics::NativePhysicsServices physics_;
};

// Population guards read cached SystemTime.LowPart/physical RDTSC; zone also reads GS:60 and guest FLAGS.
// Providers retain those actual clock domains and must outlive all guest jobs.
struct PopulationProtectionClocks {
    std::function<uint32_t()> systemTimeLow;
    std::function<uint64_t()> timestampCounter;
    std::function<uint64_t()> processEnvironmentBlock;
    std::function<uint64_t()> processorFlags;
};

// Construct before boot starts workers and retain through every frame/job. Caller supplies the actual
// retained GTA TEB and timer, and joins guest workers before destruction. Update is gated by successful
// boot::frameStack(), and reads the live skeleton; no captured state or pool initialization is provided.
class BootWorldFrame {
public:
    BootWorldFrame(timer::TimerHost& timer,uint64_t teb,PopulationProtectionClocks clocks={});
    ~BootWorldFrame();
    void update(uint64_t skeleton,uint32_t mode=2);
private:
    uint64_t teb_;
    PopulationProtectionClocks protection_;
    BootTrafficServices traffic_;
    BootPopulationBindings jobs_;
    veh::BootVehicleBindings vehicles_;
    BootWorldServices remaining_;
    NativeWorldServices world_;
};

} // namespace tse::traffic
