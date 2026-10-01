// MSM2 wall run (Hero::HeroStateWallRunMoveLocal) per-frame motion 0x1428000 and its helpers.
// RE notes: docs/re/wallrun.md. Layout: msm2/wallrun_layout.h.
#pragma once
#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

// 0x1426cc0: wall frame -> world for the paired vectors (directions by rows +0x144/+0x154/+0x164, points also
// + translation +0x174), then normal = the (x, 0, z) normalize of itself.
void ToWorld(WallRunMove& d);
// 0x1426590: world -> wall frame (rows +0x184/+0x194/+0x1a4, points minus translation +0x174 first).
void ToLocal(WallRunMove& d);
// 0x14237c0(out, a, b, t): out[i] = (b[i] - a[i])*t + a[i] for the 14 floats at byte +0x08..+0x40 of each block.
void Lerp14(float* out, const float* a, const float* b, float t);
// 0x1414020(cache): W ? W[+0x1c84] : max(cfg[+0xb4] - (cfg[+0xb0] - mover[+0x78]), 0), cfg = 0x107dd60(cache+0x80).
float Clearance(float cfg_b0, float cfg_b4, float mover_78, const float* w_1c84);
// 0x1413b90(out, a, b): side = b's horizontal perpendicular facing a, t = |angle of a about up = b| / 90 deg
// (saturated), returns SlerpDir(-b, side, t).
Vec3 TurnAway(const Vec3& a, const Vec3& b);

}  // namespace msm2::wallrun
