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

// CPed vf +0x3b8 ProcessPhysics 0x1b67620(ped, dt, r8, r9) -> al, translated where the traces of the original
// (tse_ped_dump_trace) executed; elsewhere liftUnreached.
uint8_t processPhysics(uint64_t ped, float dt, uint64_t r8, uint64_t r9);
// CPed vf +0x370 0x1b42d00: the write-back after the simulation (heading +0x560, SetMatrix 0xc435e0)
void postPhysics(uint64_t ped, uint64_t rdx, uint64_t r8);
// CPed vf +0x378 0x1b50640(ped, arg), called by the post-simulation loop 0x1049b30 right after the write-back
// (0x104aa41) with arg = a copy of the ped matrix +0x60..+0x9f: ped +0x15bc (ground height, -1e6 without ground)
// and +0x340 (ground state the next step reads).
void groundUpdate(uint64_t ped, uint64_t arg);

// Called by the translations (addresses are GTA-layout object addresses as the machine code sees them).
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
