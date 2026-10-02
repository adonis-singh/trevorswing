// The camera system's blend between two camera nodes (CameraSystem node update 0x2987f60), as pushed by a
// camera cut 0x105bf70 -> 0x2986790.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::camera {

// Camera system node, 0x170 bytes: a camera (kind 1) or a blend of two nodes (kind 2).
struct CameraNode {
  const void* vtable;     // +0x0
  int32_t kind;           // +0x8
  Mat4 m;                 // +0xc  the node's camera matrix
  Mat4 pose;              // +0x4c the push measures a type 1 from node's local pose from it
  Mat4 local;             // +0x8c a type 1 blend's from pose relative to its to node
  float lens[4];          // +0xcc
  Vec3 vel;               // +0xdc
  float nearZ;            // +0xe8
  float farZ;             // +0xec
  float fov;              // +0xf0 radians
  float dt;               // +0xf4
  uint8_t f8;             // +0xf8
  uint8_t pad_f9[3];
  uint8_t focus[0x44];    // +0xfc blended by 0x2d40a60 (not ported: no reader in the host)
  int32_t slot;           // +0x140
  uint32_t pad_144;
  CameraNode* from;       // +0x148 a camera node keeps its camera handle in +0x148..+0x150
  CameraNode* to;         // +0x150
  float elapsed;          // +0x158
  float duration;         // +0x15c
  int32_t type;           // +0x160 0 world, 1 the from pose follows the to node
  uint32_t flags;         // +0x164
  float easeIn;           // +0x168
  float easeOut;          // +0x16c
};
static_assert(sizeof(CameraNode) == 0x170);

// 0x2987f60 on a blend node whose camera object (node vf 0x10) is null, so the flag 4 and 0x20 steps that need
// it do not run; the +0xfc focus blend is left out. Advances elapsed by dt, moves `from` (flag 0x10000
// velocity, type 1 local pose) and writes the blended matrix and lens. True when the weight is 1 (or NaN): the
// caller then puts `to` in the blend's place.
bool CameraBlend_Update(CameraNode& n);

// 0x311b520 (A, B, t): QuatToMat4(QuatSlerp(MatToQuat(A), MatToQuat(B), Sat(t))), translation (B.r3 - A.r3) * t + A.r3 with t
// unsaturated, all four lanes.
Mat4 MatBlend4(const Mat4& a, const Mat4& b, float t);

}  // namespace msm2::camera
