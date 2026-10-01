// GTA vehicle physics in the engine (docs/re-gta/vehicles.md). Objects are in GTA's in-memory layouts (CVehicle,
// CWheel, phCollider, CHandlingData from vehicles.tsc), so GTA's code translated by engine/tools/lift.py runs on them.
#pragma once
#include <cstdint>

namespace tse::veh {

constexpr uint64_t kGtaBase = 0x140000000;  // image addresses (vtables) are kept at GTA's preferred base

// GTA .data the integrator reads, named by RVA. Filled from vehicle.spec recordings.
extern uint8_t gd28cae00[0x40], gd2e97260[0x20], gd2e97500[0x20], gd4356800[0x20], gd43dfb20[0x20], gd44556b0[0x10],
    gd4469700[0x40], gd4714900[0x200], gd471d920[8], gd481dc00[0x400];

// Sub-handling vtable slot 2 (type: -1 base, 0 bike, 1/2 flying, 3 boat, 4 seaplane, 5 submarine, 7 trailer, 8 car,
// 9 weapon, 10 special flight), from the object's GTA vtable address.
int32_t subHandlingType(uint64_t obj);

// 0xf27cf0: the wheel/body integrator job built by 0xddbbd0 at vehicle+0x14c0
// {+0 collider, +8 CVehicle, +0x10 output (vehicle+0x14b0), +0x18 slice dt}. Returns 1.
uint64_t integrateJob(uint64_t job);

}  // namespace tse::veh
