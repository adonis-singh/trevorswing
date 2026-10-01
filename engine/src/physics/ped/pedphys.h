// GTA on-foot ped physics (docs/re-gta/ped-physics.md), on GTA-layout ped images: the translated functions read
// and write the ped at GTA's offsets. Translations in this directory come from engine/tools/lift.py; the
// functions below them are what a translation calls, defined by its host (the engine's ports, or a replay test's
// recorded answers).
#pragma once
#include <immintrin.h>

#include <cstdint>

namespace tse::pedphys {

// MXCSR of GTA's threads (flush-to-zero on, denormals-are-zero off; plugin portcheck read 0x9FBF with
// sticky flags). Everything below must run under it: tiny angular velocities give denormal products.
constexpr unsigned kGtaMxcsr = 0x9f80;

// CPed::ProcessPhysics pre-step 0x1b62070: ped matrix from heading +0x560 / pitch +0x56c, motion task desired
// angular velocity -> ped +0x310 (with a moving platform: + ped +0x4f0, heading integrated), desired velocity ->
// ped +0x300. Skipped when g_3e31acc == 2 or g_3e31b2e != 0.
void preStep(uint8_t* ped, float dt, bool calcVel, bool calcAngVel);

extern uint32_t g_3e31acc;  // .data 0x3e31acc, game mode word (2 skips ped physics; lighting reads it too)
extern uint8_t g_3e31b2e;   // .data 0x3e31b2e

// CTaskMotionPed CalcDesiredVelocity 0x18eff30 (task vf +0x248): out = desired velocity (16 bytes) from the
// mover velocity at [ped +0x50], the ped matrix (0x40 bytes, as built by the pre-step), stick, camera and ground.
void desiredVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt);
// CTaskMotionPed CalcDesiredAngularVelocity 0x18f2590 (task vf +0x2c0): out = desired angular velocity (z = yaw
// rate) from the mover's angular velocity [ped +0x50] +0x60, the ped's heading/pitch targets and the stick.
void desiredAngularVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt);
// Motion-tree root task (type 0x108, vtable 0x26da780; the primary motion task while climbing or reacting)
// CalcDesiredVelocity 0x1910bc0 (vf +0x248): by its state +0x36, CTaskMotionPed's 0x18eff30 on itself, the mover
// velocity through the matrix (state 9), or the ped's animated velocity (CPed vf +0x388, 0x1b826c0); w = 0.
void rootDesiredVelocity(uint64_t task, uint64_t out, uint64_t matrix, float dt);
constexpr uint64_t kRootMotionTaskVtable = 0x26da780;  // image RVA

// 0x1b610b0(ped, dt, collider), after the pre-step: the ped's velocity -> collider through CEntity::SetVelocity
// (CPed vf +0x390, 0xc421e0), plus the gravity term from the archetype at [[ped +0x30] +0x10]. Not ported (abort):
// the in-water branch (ped +0x1298 type 4, 0x1b60c90 and the 30-frame task 0x1713c20) and activating an
// inactive physics object (0x107d180).
void applyVelocity(uint64_t ped, float dt, uint64_t collider);

// CPed vf +0x3b8 ProcessPhysics 0x1b67620(ped, dt, r8, r9) -> al, translated where the traces of the original
// (tse_ped_dump_trace) executed; elsewhere liftUnreached. Calls preStep and applyVelocity.
uint8_t processPhysics(uint64_t ped, float dt, uint64_t r8, uint64_t r9);
// CPed vf +0x370 0x1b42d00: the write-back after the simulation (heading +0x560, SetMatrix 0xc435e0)
void postPhysics(uint64_t ped, uint64_t rdx, uint64_t r8);
// CPed vf +0x378 0x1b50640(ped, arg), called by the post-simulation loop 0x1049b30 right after the write-back
// (0x104aa41): ped +0x15bc (ground height, -1e6 without ground) and +0x340 (ground state the next step reads).
void groundUpdate(uint64_t ped, uint64_t arg);

// Called by the translations (addresses are GTA-layout object addresses as the machine code sees them).
uint64_t motionTask(uint64_t ped);                                        // 0x1b38e00(ped, 1): ped +0x1898
void angVel(uint64_t task, uint64_t out, uint64_t matrix, float dt);      // task vf +0x2c0, 0x18f2590
void desVel(uint64_t task, uint64_t out, uint64_t matrix, float dt);      // task vf +0x248, 0x18eff30 / 0x1910bc0
uint64_t platformVf398(uint64_t platform);                                // moving platform vf +0x398
__m128 cameraHeading(uint64_t ped);  // 0x15f120: heading of the camera that follows the ped (xmm0)
__m128 cameraPitch(uint64_t ped);    // 0x15f480: pitch of that camera (asin of its forward z)
// 0x1b5f3d0(ped, a, b, c, d, e) -> al: the player's camera mode test (first person / aim camera classes)
uint64_t cameraModeQuery(uint64_t ped, uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e);
uint64_t playerControl(uint64_t ped);  // 0x1b806f0: the CControl that drives the player (ioValues +0xa850/+0xa898)

// Windows TEB stand-in for gs:[0x58] (TLS array): every slot's init epoch (+0x634) is INT32_MAX, so the
// function-local statics of the translations count as initialised and their values come from G().
extern uint8_t g_teb[0x60];
void tebOnce();  // sets up g_teb on first use (it registers host ranges, so not at static init)

// rage collider integration job 0x1077ec0(job), the simulator's per-collider step: mode +0x88 (1: velocity update
// 0x10768f0, position += velocity * dt, angular velocity clamp, orientation 0x1075d30, matrix 0x1076ce0 into the
// instance at collider +0x18), work counter [+0x90], count +0x98, u16 index list +0xa0, collider array +0xa8,
// dt +0xb0.
void colliderJob(uint64_t job);

}  // namespace tse::pedphys
