// HeroStateTraversalDodgeLocal driver overrides outside the air motion (docs/re/abilities/traversal-dodge.md).
#include <cstring>

#include "msm2/state_air_crest.h"
#include "msm2/state_dodge.h"
#include "msm2/state_ground_jump.h"

namespace msm2::state {

bool DodgeVf26(DodgeExitCalls& c) { return c.AnimDone() && c.JumpVf26(); }

bool DodgeVf29(JumpLocal& d, DodgeExitCalls& c) {
  d.f250 = c.JumpGravity();
  d.f373 = 1;
  return c.JumpVf29();
}

Vec3 DodgeVf50(const Vec3& jumpVelocity, const DodgeTail& t) {
  return {jumpVelocity.x - 0.5f * t.vel.x, jumpVelocity.y - 0.5f * t.vel.y, jumpVelocity.z - 0.5f * t.vel.z};
}

void DodgeOnEnter(uint8_t& f362, DodgeTail& t, const uint8_t* request, DodgeEnterCalls& c) {
  c.JumpOnEnter();
  std::memcpy(&t, request + 0xa4, 0x20);
  t.moved = 0;
  f362 = 1;
  t.twoStage = 1;
  t.vel = {};
  c.TrackerFallMode0();
  zip::ManagerDodge(c.ZipManager());
}

void DodgeOnExit(DodgeLeaveCalls& c) {
  c.JumpOnExit();
  c.CameraHintClear();
  c.HunterVelocityOverride();
}

namespace {

constexpr float kDeg = 57.2957763671875f;
constexpr uint32_t kDodgeAir = 0xbf687ec9;  // 0x307b620("Dodge_Air", 0xedb88320)

// (x, 0, z) scaled by max(max(|z|, 0), |x|), then by 1/sqrt(z^2 + x^2); unchanged when that max is not > 0.
Vec3 FlatUnit(sf x, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > 0.0f)) return {float(x), 0.0f, float(z)};
  const sf inv = sf(1.0f) / m;
  const sf zs = z * inv, xs = x * inv;
  const sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
  return {float(k * xs), 0.0f, float(k * zs)};
}

// Length of (x, z) scaled by max(|x|, |z|); 0 unless that max is > 0.
sf FlatLength(sf x, sf z) {
  const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf inv = sf(1.0f) / m;
  const sf zs = z * inv, xs = x * inv;
  const sf s = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? s : sf(0.0f);
}

}  // namespace

bool TransitionTraversalDodge(const TransitionManager& tm, const zip::WebZipManager& zm, uint32_t typeId,
                              DodgeTransitionCalls& c) {
  if (!(tm.f802 & 4) || (tm.f7c0 >> 14 & 1) || (tm.f7c0 >> 10 & 1) || (tm.f7d0 >> 9 & 1)) return false;
  const Vec3 v = tm.heroVel;
  sf vx = v.x, vz = v.z;
  sf vy = fmin_sse(fmax_sse(sf(v.y), sf(-6.0f)), sf(10.0f));
  const Vec3 cam = FlatUnit(tm.cam.r[2].x, tm.cam.r[2].z);
  if (!(sf(AngleBetween(FlatUnit(v.x, v.z), cam)) * kDeg >= 50.0f)) {
    const sf s = FlatLength(v.x, v.z);
    vx = s * cam.x;
    vy = s * cam.y + vy;
    vz = sf(cam.z) * s;
  }

  Vec3 dir = cam;
  const sf turn = sf(AngleBetween(tm.dodgeInput, cam)) * kDeg;
  if (turn > 150.0f) {
    dir = -cam;
  } else if (turn > 20.0f) {
    const Vec3 n = {tm.cam.r[0].x, tm.cam.r[0].y, tm.cam.r[0].z};
    const Vec3& in = tm.dodgeInput;
    const Vec3 w = (sf(n.y) * in.y + sf(n.x) * in.x) + sf(n.z) * in.z > 0.0f ? n : -n;
    dir = Norm({w.x, 0.0f, w.z});
  }
  dir = c.DodgeDirection(dir);

  const uint32_t stacks = zm.c50 + zm.c4c + zm.c48;  // 0x1161fd0
  sf jumpGravity = 8.0f;
  bool chained = false;
  if (zm.c4c != 0 || stacks > 1 || (!(turn >= 20.0f) && stacks != 0)) {
    vy = fmin_sse(sf(v.y), sf(10.0f));
    jumpGravity = c.JumpGravity();
    chained = true;
  }
  sf gravity = jumpGravity;
  if (vy > 0.0f) {
    gravity = vy * 2.857143f;
    if (chained) gravity = fmax_sse(gravity, jumpGravity);
  }

  const sf speed = FlatLength(v.x, v.z);
  if (!(speed >= 4.0f)) return false;
  const Vec3 move = Norm({v.x, 0.0f, v.z});
  if (!((sf(move.x) * dir.x + sf(move.y) * dir.y) + sf(move.z) * dir.z >= -0.7f)) {
    c.TrackerSpeedLimit();
    return false;
  }

  FallData j = JumpDataBase(typeId);
  j.size = 0xc4;
  j.dir = PlaneDirUp(Norm({float(vx), 0.0f, float(vz)}));
  j.f74 = 1.0f;
  j.type = 0x2c;  // 0x12df2d0
  j.hspeed = float(FlatLength(vx, vz));
  j.vy = float(vy);
  j.gravity = float(gravity);
  j.jumpGravity = float(jumpGravity);
  j.anim = kDodgeAir;
  DodgeRequest r;
  std::memcpy(r.jump, &j, sizeof r.jump);
  const uint64_t hero = c.HeroHandle();
  std::memcpy(r.entity, &hero, sizeof r.entity);
  r.dir = dir;
  const DodgeTuning& t = c.Tuning();
  // The original compares the angle in radians with 30, so the 0.35 cap applies to every chained dodge.
  const sf ang = AngleBetween(move, dir);
  sf k = fabs_bits(sf(crt_sinf(float(ang)))) * 0.95f + 0.05f;
  k = k + (sf(1.0f) - Ramp(float(speed), 8.0f, 15.0f)) * (sf(1.0f) - k);
  if (chained && !(ang >= 30.0f)) k = fmin_sse(k, sf(0.35f));
  r.speed = float(k * t.speed);
  r.target = float(k * t.target);
  r.target2 = float(k * t.target2);
  r.rate = float(k * t.rate);
  r.rate2 = float(k * t.rate2);
  const bool ok = c.Request(r);
  if (!c.InputHeld()) c.Consume();
  return ok;
}

void DodgeProcOnEnter(uint32_t& f458, DodgeProcTail& t, const uint8_t* request, DodgeProcCalls& c) {
  std::memcpy(&t.dir, request + 0xa4, sizeof t.dir);
  c.SetTag(kDirection, DirectionTag(DirectionLocal(t.dir, c.ActorRows()), false, false, FloatFromBits(0x3f34fdf4u)));
  c.JumpOnEnter();
  t.data = c.DodgeDataOf(request[0x91]);
  c.MacroSet(0x400);
  c.ProcFlags(1);
  const DodgeData& d = *reinterpret_cast<const DodgeData*>(t.data);
  t.modifier = c.DamageModifier(d.modA, d.modB, -1.0f);
  t.entity = c.HandleId(request + 0x9c);
  if (c.EntityExists(t.entity) && c.CollisionObject()) c.Ignore(t.entity);
  if (c.HasGraph()) c.PinTag(kDirection);
  f458 = 0;
  c.Sound(0xb92f03ed);
}

void DodgeProcOnExit(const DodgeProcTail& t, DodgeProcExitCalls& c) {
  c.JumpOnExit();
  c.Release(t.modifier);
  if (c.HasDodgeManager()) c.DodgeContinue();
  if (c.HasMacro()) c.MacroClear(0x400);
  const bool collision = c.CollisionObject();
  if (c.EntityExists(t.entity) && collision) c.Unignore(t.entity);
  if (c.HasRope()) {
    c.ExitChannel(7, 0);
    c.ExitChannel(7, 1);
  }
  c.Sound(0xfefa7741);
}

void DodgeProcStart(const DodgeProcTail& t, DodgeStartCalls& c) {
  if (c.DodgeManagerActive() == 0) c.DodgeStart(kDodgeType, t.dir);
}

void DodgeProcRate(DodgeRateCalls& c) { c.SetGraphSpeed(1.0f); }

}  // namespace msm2::state
