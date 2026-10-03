#include "tse/physics_update.h"
#include "../../core/lifted/runtime.h"

namespace tse::physics {
namespace {
thread_local UpdateServices* updateHost = nullptr;
#include "update.inc"
}

void simulatorUpdate(uint64_t rsp, uint64_t simulator, float dt, uint32_t lastSlice, UpdateServices& services) {
    struct Scope {
        UpdateServices* prior = updateHost;
        ~Scope() { updateHost = prior; }
    } scope;
    updateHost = &services;
    f1080dd0::liftedSimulatorUpdate(rsp, reinterpret_cast<const void*>(simulator), dt, lastSlice);
}
} // namespace tse::physics
