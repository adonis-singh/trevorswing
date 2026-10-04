// The rage simulator step 0x1080ae0 against GTA on a held step (sim_step_call.h): engine/tools/gta_ragdoll_session.py
// holds the step (simulator.spec sim_step) at its entry and its return.
//   tse_simulator_replay <dir> [--missing out] [--trace out] [--serial out] [--poison seed]
#include "sim_step_call.h"
#include "tse/vehicle_boot.h"

uint32_t liftTimeGetTime() { return 0; }

int main(int argc, char** argv) {
    PhysicsFixture fixture(tse::veh::runVehicleTask);
    tse::traffic::TrafficServiceScope services(fixture);
    return held::heldStepMain(argc, argv, sim_step::call());
}
