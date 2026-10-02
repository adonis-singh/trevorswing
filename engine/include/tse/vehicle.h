// GTA vehicle physics in the engine (docs/re-gta/vehicles.md). Objects are in GTA's in-memory layouts (CVehicle,
// CWheel, phCollider, CHandlingData from vehicles.tsc), so GTA's code translated by engine/tools/lift.py runs on them.
#pragma once
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "tse/cache.h"
#include "tse/ped.h"
#include "tse/world.h"

namespace tse::veh {

// vehmodels.tsc (engine/importer/VehicleModels.cs).
namespace fmt {
struct Model {
    uint32_t hash, name, body /* drawables.tsc */, partStart, partCount, boneCount, source, pad;
};
static_assert(sizeof(Model) == 32);
enum PartFlags : uint32_t { PartWheel = 1, PartRightWheel = 2 };
struct Part {
    uint32_t boneTag, drawable, flags, child;
    float xform[12];  // part-to-vehicle, row-major 3x4 (frag transform of the child + LOD position offset)
};
static_assert(sizeof(Part) == 64);
}  // namespace fmt

class VehicleModels {
public:
    VehicleModels(const Cache& cache, const std::string& path);
    int find(const std::string& name) const;  // aborts if the model was not imported
    const fmt::Model& model(int i) const { return models_[i]; }
    std::span<const fmt::Part> parts(int i) const { return parts_.subspan(models_[i].partStart, models_[i].partCount); }
    // High LOD of the body and every part in world space. delta[i] (one per part, may be empty = identity) moves part
    // i in its own frame before its rest rotation: part-to-world = world * T(rest position) * delta[i] * R(rest).
    void pose(int model, const Mat34& world, std::span<const Mat34> delta, std::vector<SkinnedMesh>& out) const;

private:
    const Cache& cache_;
    CacheFile file_;
    std::span<const fmt::Model> models_;
    std::span<const fmt::Part> parts_;
};

constexpr uint64_t kGtaBase = 0x140000000;  // image addresses (vtables) are kept at GTA's preferred base

// Sub-handling vtable slot 2 (type: -1 base, 0 bike, 1/2 flying, 3 boat, 4 seaplane, 5 submarine, 7 trailer, 8 car,
// 9 weapon, 10 special flight), from the object's GTA vtable address.
int32_t subHandlingType(uint64_t obj);

// The translations below run on a stack the caller owns: rsp is the entry stack pointer (the return address slot),
// with room below it for the call tree's frames (0x10000 bytes) and 0x30 above it (shadow space, stack arguments).
// GTA's code reads some stack slots it never writes (0xea58a0 builds a vector whose w lane is [rsp+0xec]), so the
// stack contents are an input like the heap.

// 0xf27cf0: the wheel/body integrator job built by 0xddbbd0 at vehicle+0x14c0
// {+0 collider, +8 CVehicle, +0x10 output (vehicle+0x14b0), +0x18 slice dt}. Returns 1.
uint64_t integrateJob(uint64_t rsp, uint64_t job);

// Suspension probe per wheel, from 0xddcb90 (vehicle ProcessPhysics side): 0xddd050(wheel, edx) prepares the probe;
// 0xddd700(wheel, async shape-test results, collider, copy of the vehicle matrix, 5 * dt) consumes the results
// (wheel +0x160 compression, +0x164 previous). Translated where the recordings executed (liftUnreached elsewhere).
void probePrep(uint64_t rsp, uint64_t wheel, uint64_t edx);
void probeConsume(uint64_t rsp, uint64_t wheel, uint64_t results, uint64_t collider, uint64_t matrix, float dt5);

// 0xdb8a00 CAutomobile::ProcessPhysics(vehicle, slice dt, canPostpone, timeslice): forces, steering, transmission and
// the suspension probes before the simulator update; appends the integrator jobs it submits (integrateJob) to jobs.
// Translated where the recordings executed (liftUnreached elsewhere).
void processPhysics(uint64_t rsp, uint64_t vehicle, float dt, uint64_t canPostpone, uint64_t timeslice, std::vector<uint64_t>& jobs);

// 0xdbbf90 CAutomobile::ProcessControl(vehicle, flag dl, xmm2), once per frame before the physics slices: the AI step
// 0xdd2140 (tse::traffic::VehicleAIStep(vehicle, flag, xmm2); the player's drive task sets the steer +0x9dc), then
// veh +0x8, +0x988, +0x9d4. xmm2 is also stored in the record 0xdd4b10 appends to the .data list 0x4445198 (+0x10).
// Translated where the recordings executed (liftUnreached elsewhere).
void processControl(uint64_t rsp, uint64_t vehicle, uint64_t flag, float xmm2, std::vector<uint64_t>& jobs);

// 0xea58a0 wheel contact(wheel, contact 0x40, shape-test results, matrix 0x60), per wheel from the simulator's
// collision step 0xdc2340: ground contact, material flags (+0x20a) and compression (+0x160).
void wheelContact(uint64_t rsp, uint64_t wheel, uint64_t contact, uint64_t results, uint64_t matrix);

// After the simulator update (0x1049b30): CAutomobile vf +0x370 0xe0ad80(vehicle, matrix) sets the vehicle's matrix
// (SetMatrix 0xc435e0) and its attachments'; vf +0x378 0xdf1920(vehicle, rdx), also called from ProcessPhysics,
// resets wheel state (+0x200 flags, +0x68, +0x170, +0x1ac).
void writeBackMatrix(uint64_t rsp, uint64_t vehicle, uint64_t matrix, uint64_t r8, uint64_t r9);
void automobileVf378(uint64_t rsp, uint64_t vehicle, uint64_t rdx, uint64_t r8, uint64_t r9);
// The collider job 0x1077ec0's velocity update 0x10768f0(collider, dt vector): the accumulated force and torque
// (collider +0x1e0/+0x1f0) into the velocities, then zeroed.
void colliderVelocity(uint64_t rsp, uint64_t collider, uint64_t dt);
// The simulator update's 0x10767e0(collider, flag dl): the instance matrix into collider +0x140 (last matrix) and,
// by flag and collider +0x265, +0x180.
void colliderLastMatrix(uint64_t rsp, uint64_t collider, uint64_t flag);
// The collider job 0x1077ec0(job record): by mode +0x88, the velocity (0) or position (1) step of the colliders in
// +0xa8 indexed by +0xa0, +0x98 of them, claimed through the counter at [+0x90] (docs/re-gta/vehicles.md).
void colliderJob(uint64_t rsp, uint64_t job);

}  // namespace tse::veh
