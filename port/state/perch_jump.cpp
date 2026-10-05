// HeroTransitionManager vf91 0x1112620 and vf92 0x1112830: the jumps off a wall crawl perch.
#include "msm2/state_perch_jump.h"

#include "msm2/abilities_swing_corner.h"

namespace msm2::state {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }
constexpr uint32_t kType = 0x19;
constexpr Vec3 kUp{0.0f, 1.0f, 0.0f};

// JumpData_Ctor 0x12dec80, flag bit 0, SetDirection 0x12ded50(&dir, &(0, 1, 0)), +0x74 = 1, SetType 0x12df2d0(0x19).
FallData PerchJumpData(const Vec3& dir, uint32_t typeId) {
  FallData d = JumpDataBase(typeId);
  d.flags |= 1;
  d.dir = abilities::JumpDataDirection(dir, kUp);
  d.f74 = 1.0f;
  SetJumpType(d, kType);
  return d;
}

bool Request(const FallData& d, uint32_t action, PerchJumpEnv& env) {
  if (!env.RequestJump(d)) return false;
  if (!env.InputHeld()) env.Consume(action);
  return true;
}

}  // namespace

bool TransitionPerchJump(const TransitionManager& tm, const Vec3& dir, float window, uint32_t typeId,
                         PerchJumpEnv& env) {
  if ((uint32_t(tm.f7c0) >> 5) & 1) return false;
  if (!env.Pressed(kPerchJumpButton, window)) return false;
  const SwingJumpData sj = SwingJumpFill(kType, 0.0f, env);
  const sf c = env.RunSpeedMaxMin(kType);
  const sf dot = (sf(tm.stick.y) * dir.y + sf(tm.stick.x) * dir.x) + sf(tm.stick.z) * dir.z;
  const sf base = fmax_sse(c, sf(4.0f));
  const sf t = fmax_sse(dot, sf(0.0f)) * tm.f7d4;
  const sf speed = t * (fmax_sse(base + sf(1.0f), c) - base) + base;
  FallData d = PerchJumpData(dir, typeId);
  d.vy = sj.f14;
  d.hspeed = float(speed);
  d.gravity = sj.gravity;
  d.jumpGravity = sj.jumpGravity;
  d.anim = sj.anim;
  return Request(d, kPerchJumpButton, env);
}

bool TransitionPerchDrop(const TransitionManager& tm, const Vec3& dir, float window, uint32_t typeId,
                         PerchJumpEnv& env) {
  if ((uint32_t(tm.f7c0) >> 5) & 1) return false;
  if (!env.Pressed(kPerchDropButton, window)) return false;
  const float g = env.HeroGravity();
  FallData d = PerchJumpData(dir, typeId);
  d.hspeed = 2.0f;
  d.gravity = F(0x400e38e3);
  d.vy = F(0x3f2aaaaa);
  d.jumpGravity = g;
  d.anim = 0xeceab7e2;
  return Request(d, kPerchDropButton, env);
}

}  // namespace msm2::state
