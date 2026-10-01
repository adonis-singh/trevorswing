// MSM2 HeroStateWallRunJump, the hop from a wall run toward the ledge above (requested by TransitionWallRunJump
// 0x1129240): the driver Hero::HeroStateWallRunJumpLocal (0x218 bytes, vtable 0x546c7f8) flies a ballistic arc
// whose gravity points into the wall (minus the request normal), in the wall entity's frame; the processor
// Hero::HeroStateWallRunJump (0xb25e260, 0x480 bytes, vtable 0x546c6f0) moves the mover and predicts the landing.
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"
#include "msm2/wallrun_reentry.h"

namespace msm2::wallrun {

struct WallRunJumpLocal {  // 0x218 bytes
  uint8_t pad_0[0x10];
  uint64_t actor;  // +0x10 component actor (transform at [+0])
  float time_scale;  // +0x18 batch 0x141b790: the motion gets dt * time_scale
  uint8_t pad_1c[0x9];
  uint8_t batch_flags;  // +0x25 batch 0x141b790 updates the driver when bit 0 is set and bit 1 clear
  uint8_t pad_26[0xd2];
  uint64_t msgdesc;  // +0xf8 message descriptor (OnEnter: 0x3505f00(0x14546c7b0))
  uint8_t pad_100[0x10];
  uint64_t tm;  // +0x110 HeroTransitionManager
  uint8_t pad_118[0x10];
  uint64_t cache;  // +0x128 HeroPointerCache
  uint8_t pad_130[0x10];
  uint32_t wall_handle;  // +0x140 base OnEnter 0x1414180: the request's wall entity
  Mat4 to_world;  // +0x144 wall frame -> world (0x14142d0)
  Mat4 to_local;  // +0x184 world -> wall frame rotation rows (+0x184/+0x194/+0x1a4)
  uint8_t pad_1c4[0x14];
  uint32_t f1d8;  // +0x1d8 request +0x48
  Vec3 vel;  // +0x1dc world velocity
  Vec3 l_vel;  // +0x1e8 velocity in the wall frame (request +0x4c)
  Vec3 grav_dir;  // +0x1f4 world gravity direction
  Vec3 l_grav_dir;  // +0x200 gravity direction in the wall frame (minus the request normal)
  float grav;  // +0x20c gravity (request +0x58)
  float grav_down;  // +0x210 gravity once the velocity points along grav_dir (request +0x5c)
  float fall_time;  // +0x214 batch 0x141b790: time with 0x3673dc0(this, 0) true, else 0
};

struct WallRunJumpRemote {  // 0x480 bytes
  uint8_t pad_0[0x3d4];
  Vec3 land_point;  // +0x3d4 landing prediction 0x1455380 (+0x188) +0x24c
  uint8_t pad_3e0[0x44];
  float land_time;  // +0x424 prediction +0x29c, 1000 without a landing
  uint8_t pad_428[0x4];
  uint8_t landed;  // +0x42c prediction +0x2a4: the trajectory hits
  uint8_t pad_42d[0x53];
};

struct WallRunJumpLocalCalls : WallRunReentryCalls {
  virtual const WallRunJumpRemote& Remote() = 0;  // 0x119f3f0(this) = 0x3674340([this+0x48])
  // Component 0xb25e260 of actor a = [this+0x10]: u16 a+0x88 ? Actor_FindComponent(a+0x80) : 0x29bea20(a+0x58).
  virtual const WallRunJumpRemote& RemoteComponent() = 0;
  virtual Vec3 Position() = 0;  // Driver_ActorPosition 0x29ba760(this)
  // 0x28a8970(&handle) -> entity -> [entity]: matrix at +0, scale at +0x70. False without entity or transform.
  virtual bool WallTransform(uint32_t handle, Mat4* m, Vec3* scale) = 0;
  virtual const Mat4* ActorMatrix() = 0;  // **(this+0x10); null: the identity 0x14a019980
  virtual Vec3 MoverVelocity() = 0;  // [cache+0xf8] vf+0x80(m, &v, 0)
  virtual float TimeScale() = 0;  // 0x2c82a80(0x14c0b28b0)
  virtual bool InPhase() = 0;  // 0x3673dc0(this, 0)
  virtual bool Fall() = 0;  // [this+0x110] vf+0xb0 (TransitionFall 0x1103dc0)(tm, &zero3, 1, 0)
};

// 0x141ba30(this, &out, dt): one step of the arc; returns the displacement. Past the apex (velocity along
// grav_dir) gravity becomes grav_down; when the remote predicts a landing, the displacement along grav_dir stops
// at the landing plane. Also calls 0x107dd60([cache+0x80]) and drops the result.
Vec3 JumpMotion(WallRunJumpLocal& d, float dt, WallRunJumpLocalCalls& c);
// 0x141b0d0 (vf12): landed (0x141bf00) on a valid probe wall: back to the wall run (vf22 0x1414610) at the
// actor's foot on the wall plane plus the mover velocity along the wall (at least 8, divided by the time scale);
// landed without a wall, or 0.12 s of InPhase: Fall. W = [cache+0x290], tm = [this+0x110].
bool JumpCheckTransitions(WallRunJumpLocal& d, const WallRunProbe& W, const WallRunReentryTm& tm,
                          WallRunJumpLocalCalls& c);
// 0x141b5f0 (vf19): the wall frame 0x14142d0, then vel and grav_dir from the wall frame values.
void JumpFrame(WallRunJumpLocal& d, WallRunJumpLocalCalls& c);

static_assert(offsetof(WallRunJumpLocal, actor) == 0x10);
static_assert(offsetof(WallRunJumpLocal, time_scale) == 0x18);
static_assert(offsetof(WallRunJumpLocal, batch_flags) == 0x25);
static_assert(offsetof(WallRunJumpLocal, msgdesc) == 0xf8);
static_assert(offsetof(WallRunJumpLocal, tm) == 0x110);
static_assert(offsetof(WallRunJumpLocal, cache) == 0x128);
static_assert(offsetof(WallRunJumpLocal, wall_handle) == 0x140);
static_assert(offsetof(WallRunJumpLocal, to_world) == 0x144);
static_assert(offsetof(WallRunJumpLocal, to_local) == 0x184);
static_assert(offsetof(WallRunJumpLocal, f1d8) == 0x1d8);
static_assert(offsetof(WallRunJumpLocal, vel) == 0x1dc);
static_assert(offsetof(WallRunJumpLocal, l_vel) == 0x1e8);
static_assert(offsetof(WallRunJumpLocal, grav_dir) == 0x1f4);
static_assert(offsetof(WallRunJumpLocal, l_grav_dir) == 0x200);
static_assert(offsetof(WallRunJumpLocal, grav) == 0x20c);
static_assert(offsetof(WallRunJumpLocal, grav_down) == 0x210);
static_assert(offsetof(WallRunJumpLocal, fall_time) == 0x214);
static_assert(sizeof(WallRunJumpLocal) == 0x218);
static_assert(offsetof(WallRunJumpRemote, land_point) == 0x3d4);
static_assert(offsetof(WallRunJumpRemote, land_time) == 0x424);
static_assert(offsetof(WallRunJumpRemote, landed) == 0x42c);
static_assert(sizeof(WallRunJumpRemote) == 0x480);

}  // namespace msm2::wallrun
