// Native vehicle physics/task and model-handling callbacks registered in the existing standalone boot dispatcher.
#pragma once
#include "tse/traffic.h"

namespace tse::veh {
// Existing translated roots on the caller's complete native register file and entry stack.
// Consumes boot's current retained gTeb/TLS, actual task/world/pool state and mandatory native services.
// Unknown targets and unobserved branches fail explicitly. Does not construct player/vehicle state.
bool hasVehicleTask(uint64_t routine);
void runVehicleTask(LiftCpu& cpu, uint64_t routine);
// Bind before startup creates guest workers, retain through all task/frame calls and join before removal.
// The supplied native traffic services must outlive this scope; no fixture, seed or scheduler is provided.
class BootVehicleBindings {
public:
    explicit BootVehicleBindings(traffic::TrafficServices& services);
    ~BootVehicleBindings();
    BootVehicleBindings(const BootVehicleBindings&) = delete;
    BootVehicleBindings& operator=(const BootVehicleBindings&) = delete;
private:
    traffic::TrafficServiceScope services_;
};
} // namespace tse::veh
