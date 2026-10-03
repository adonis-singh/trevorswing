// Native GTA NPC ped physics on caller-owned persistent objects/stack/TLS; docs/re-gta/ped-physics.md.
#pragma once
#include <cstdint>
struct LiftCpu;
namespace tse::pedphys {
// Image VA selects existing ProcessPhysics1b67620,post1b42d00,ground1b50640,
// impacts1b53480,mover1b49250,narrow106f530 or collider1077ec0. Preserve fullEAX
// status values and virtual-call effects. Actual TEB and TrafficServiceScope are mandatory;
// no TLS seeding or initialized-epoch stand-in. Keep services alive through all native jobs.
void runPedPhysics(LiftCpu& cpu, uint64_t target, uint64_t teb);
} // namespace tse::pedphys
