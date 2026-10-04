// GTA on-foot ped physics (docs/re-gta/ped-physics.md), on GTA-layout ped images: the translated functions read
// and write the ped at GTA's offsets. Translations in this directory come from engine/tools/lift.py; the
// functions below them are what a translation calls, defined by its host (the engine's ports, or a replay test's
// recorded answers).
#pragma once

#include <cstdint>

#include "tse/simd.h"
struct LiftCpu;

namespace tse::pedphys {

// Each translation runs at entry rsp `rsp` (the return address slot) on a stack the caller owns, with 0x1000 bytes
// above it: GTA stores addresses of its stack objects into heap objects (the narrow phase's contacts, a heap word
// ProcessPhysics writes on run_stop), so a replay compares them only when both runs use the same stack.

// CPed vf +0x3b8 ProcessPhysics 0x1b67620(ped, dt, r8, r9) -> al, translated where the traces of the original
// (tse_ped_dump_trace) executed; elsewhere liftUnreached.
uint8_t processPhysics(uint64_t rsp, uint64_t ped, float dt, uint64_t r8, uint64_t r9);
// CPed vf +0x370 0x1b42d00: the write-back after the simulation (heading +0x560, SetMatrix 0xc435e0)
void postPhysics(uint64_t rsp, uint64_t ped, uint64_t rdx, uint64_t r8);
// CPed vf +0x378 0x1b50640(ped, arg), called by the post-simulation loop 0x1049b30 right after the write-back
// (0x104aa41) with arg = a copy of the ped matrix +0x60..+0x9f: ped +0x15bc (ground height, -1e6 without ground)
// and +0x340 (ground state the next step reads).
void groundUpdate(uint64_t rsp, uint64_t ped, uint64_t arg);
// CPed vf +0x3d8 0x1b53480(ped, contact iterator), from the simulator's pre-compute-impacts dispatch 0x103d1f0:
// the ground (ped +0x340, +0x390..+0x3ac, +0x15b4, +0x1090) from the contact manifolds 0x1b56f90 walks; removes the
// contacts it consumed (manifold +0xfc).
void impacts(uint64_t rsp, uint64_t ped, uint64_t iterator);
// rage narrow phase of one collision pair 0x106f530(pair) on the simulator's worker threads (rcx is not read): pair
// +0x00..+0xbf the two matrices, +0x100/+0x108 the bounds, +0x110..+0x11c type/include masks, +0x120 the manifold;
// BVH 0x10a4160, composite 0x1070030/0x1070380 and convex 0x1c50460/0x1c52250 paths add the contacts (0x105e7a0).
void narrowPair(uint64_t rsp, uint64_t pair);
// CPed vf +0x210 0x1b49250(ped, dt), tail of the per-entity frame update 0xc7f370 after the animation update: adds
// the mover delta [ped+0x50] +0x0..+0x8 to ped +0x320..+0x328 (ProcessPhysics' desired velocity), then 0x1b49430,
// 0x1b49ae0 and animAfterMover.
void mover(uint64_t rsp, uint64_t ped, float dt);

// Called by the translations (addresses are GTA-layout object addresses as the machine code sees them).
simd::f32x4 cameraHeading(uint64_t ped);  // 0x15f120: heading of the camera that follows the ped (xmm0)
simd::f32x4 cameraPitch(uint64_t ped);    // 0x15f480: pitch of that camera (asin of its forward z)
// 0xc15d50(ped, dt), vf +0x210's tail: the anim director's update after the mover delta was used (clears it at
// 0xc15de6, vf +0x20 of each director component); the engine's anim side.
void animAfterMover(uint64_t ped, float dt);

// Windows TEB stand-in for gs:[0x58] (TLS array): every slot's init epoch (+0x634) is INT32_MAX, so the
// function-local statics of the translations count as initialised and their values come from G().
extern uint8_t g_teb[0x60];
// Legacy replay fallback only; runPedPhysics binds the caller's real TEB per thread.
const uint8_t* pedTeb();
const uint8_t* setPedTeb(const uint8_t* teb);
void moverCall(LiftCpu& cpu);
void colliderCall(LiftCpu& cpu, uint64_t target);
void tebOnce();  // sets up g_teb on first use (it registers host ranges, so not at static init)
// The game thread's TLS block (the exe's .tls layout, 0x15ce8 bytes) for every TLS slot of g_teb; ProcessPhysics
// reads and writes it (+0x5c0..+0x638, +0x13098..+0x130a0, +0x15cd0).
void useTls(uint64_t block);

// rage collider integration job 0x1077ec0(job), the simulator's per-collider step: mode +0x88 (1: velocity update
// 0x10768f0, position += velocity * dt, angular velocity clamp, orientation 0x1075d30, matrix 0x1076ce0 into the
// instance at collider +0x18), work counter [+0x90], count +0x98, u16 index list +0xa0, collider array +0xa8,
// dt +0xb0.
void colliderJob(uint64_t job);

}  // namespace tse::pedphys
