// Web-zip and air-dive animation drivers. HeroStateZipTo{PointLaunch,Ground,Wall,WallCrack,Vent}::vf35
// 0x139caf0(proc, phase) sets the aim and approach graph variables from the zip target. docs/re/anim.md.
#pragma once
#include <cstdint>

#include "msm2/anim.h"

namespace msm2::anim {

enum : uint32_t {
  kVarAimHorizontal = 0xb9381d66,
  kVarAimVertical = 0x9de5bef1,
  kVarZipArrival = 0x8f07d7bd,
};

// Processor fields read by ZipAnimVars (byte offsets in the zip processor).
struct ZipAnimProc {
  uint32_t f2e8;              // +0x2e8
  float speed;                // +0x424
  float intercept;            // +0x434
  uint32_t phase;             // +0x480 current phase record
  uint32_t phase48c;          // +0x48c
  uint32_t phase494;          // +0x494
  uint32_t phase4a0;          // +0x4a0
  uint32_t phase4b8;          // +0x4b8
  uint8_t mirrorYaw;          // +0x508 Aim_Horizontal = 1 - yaw
  uint8_t faceTargetForward;  // +0x510
};
ZipAnimProc ZipAnimProcAt(const uint8_t* proc);

// target: the processor's vf22 (0x1398fd0 copies +0x1f4; ZipToVent 0x1408150). actor: [[proc+0x10]]; the
// original uses the default matrix 0xa019980 for a null actor, which the hero never has. phase: the vf35
// argument (a phase record offset).
void ZipAnimVars(const ZipAnimProc& p, const Mat4& target, const Mat4& actor, uint32_t phase, AnimGraph& g);

// 0x12d2800: HeroStateAirDive's Direction_Pitch from the hero velocity (OnEnter 0x12bcf10 and 0x12bd0d0,
// 0x12bd1f0, 0x12bd250): Sat(Atan2(v.y, Len2(v)) * -0.818511) * 0.75 + 0.25.
float DivePitch(const Vec3& vel);

}  // namespace msm2::anim
