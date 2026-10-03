#include "tse/vehicle_handling.h"
#include "tse/vehicle.h"
#include "../core/lifted/runtime.h"
namespace tse::veh {
namespace {
#include "handling.inc"
}
void setupModelHandling(uint64_t rsp, uint64_t model) {
    f1337d50::setupModelHandling(rsp, reinterpret_cast<const void*>(model));
}
void handlingTopSpeed(uint64_t rsp, uint64_t model, uint64_t handling) {
    f1337d50::handlingTopSpeed(rsp, reinterpret_cast<const void*>(model), reinterpret_cast<const void*>(handling));
}
}
