// HeroTransitionManager vf102 0x1114d00, vf98 0x1113b30 and TransitionJumpDownFromLedge vf100 0x1113f00.
#include <cstring>

#include "msm2/abilities_swing_corner.h"
#include "msm2/state_jump_down.h"

namespace msm2::state {

namespace {

constexpr float F(uint32_t b) { return FloatFromBits(b); }

bool Finite(float x) { return (__builtin_bit_cast(uint32_t, x) & 0x7f800000u) != 0x7f800000u; }

// The probe point k of the way along dir at reach, 1 m above the hero.
Vec3 ProbeFrom(const TransitionManager& tm, const Vec3& d, float reach, float k) {
  const sf r = reach;
  return {float((r * k) * d.x + tm.pos.x), float((sf(1.0f) + tm.pos.y) + (r * d.y) * k),
          float((r * d.z) * k + tm.pos.z)};
}

// Height of the hero over the ground the 0.2 m sphere finds 10 m down from p, 10 without a hit.
float DropBelow(const TransitionManager& tm, const Vec3& p, JumpDownEnv& env) {
  float y;
  if (!env.DownSweep(p, {p.x, float(sf(p.y) - 10.0f), p.z}, &y)) return 10.0f;
  return float(sf(tm.pos.y) - y);
}

// The dive-off data: anim 0xaa01ad45 when the drop-off's highest point is over 20 m below the hero and reachable.
SwingJumpData DiveOff(const TransitionManager& tm, bool deep) {
  SwingJumpData d;
  d.f04 = 0x25270fc4;
  d.anim = deep && !((tm.f7d0 >> 8) & 1) ? 0xaa01ad45 : 0;
  return d;
}

}  // namespace

bool TransitionJumpDownFromLedge(TransitionManager& tm, const JumpDownParams& p, const JumpDownWorld& w,
                                 JumpDownEnv& env) {
  if ((tm.f7c4 >> 8) & 1) return false;
  bool lowCombat = false;
  bool combat5 = false;
  if (w.cache78) {
    const int32_t m = env.CombatMode();
    if (m == 0 || m == 1) {
      lowCombat = true;
    } else if (m == 5) {
      combat5 = true;
    }
  }
  float reach = float(sf(fmax_sse(p.dist, 0.0f)) + F(0x3ecccccd));
  if (w.cache288) {
    const float c = env.Clearance(p.dir);
    if (!(c >= F(0x3f400000)) && !p.force) return false;
    reach = fmax_sse(fmin_sse(float(sf(c) - F(0x3dcccccd)), reach), 0.0f);
  }

  float h = 10.0f;
  float y;
  const Vec3 from = ProbeFrom(tm, p.dir, reach, 1.0f);
  if (env.DownSweep(from, {from.x, float(sf(from.y) - 10.0f), from.z}, &y)) {
    h = float(sf(tm.pos.y) - y);
    if (h < 5.0f && h > 1.0f && env.NearDropoff()) h = 6.0f;
  }
  h = fmax_sse(h, 0.0f);
  const bool ledgeBits = (tm.f7d0 & 0x180000) != 0;
  bool ledge = ledgeBits;
  float drop = h;
  if (h > F(0x3ee66666) && !p.force) {
    const float h1 = DropBelow(tm, ProbeFrom(tm, p.dir, reach, F(0x3ea8f5c3)), env);
    const float h2 = DropBelow(tm, ProbeFrom(tm, p.dir, reach, F(0x3f28f5c3)), env);
    const float step = float(fmax_sse(fmax_sse(sf(h2) - h1, sf(h1)), sf(h) - h2));
    drop = step < F(0x3ee66666) ? step : h;
    ledge = ledgeBits && h1 > 1.0f;
  }

  const float turn = SignedAngle(tm.facing, p.dir);
  bool run = env.ActionPressed();
  if (env.Setting59()) run = (tm.f802 >> 6) & 1;
  run = run || p.run;
  uint8_t type = run ? 8 : 9;
  bool keep = false;
  bool pivot = combat5 ? false : fabs_bits(turn) > F(0x3f860a92);
  float dist = p.dist;
  if (ledge) {
    run = false;
    type = 9;
    dist = -1.0f;
  }
  const uint32_t state = env.LocomotionState();
  const bool low = !run && !(h >= 4.0f) && !(dist >= F(0x3e99999a));
  uint32_t animA = low ? 0x48b247a0 : 0x0cc72261;
  uint32_t animB = low ? 0x66fc451c : 0x228920dd;
  bool variant = false;
  if (h > 0.5f && h < 4.0f && run && !((tm.f7d0 >> 8) & 1) && lowCombat) {
    const bool b = !((env.Random() >> 15) & 1);
    animA = b ? 0x10001ae7 : 0x6cbf2f55;
    animB = b ? 0x3e4e185b : 0x42f12de9;
    variant = true;
  }

  uint32_t anim = animA;
  switch (state) {
    case 0x47ff383c: case 0x14ab83b5: case 0x1ef98d21:
      if (pivot) anim = 0x7d4e8578;
      break;
    case 0x157809e7:
      anim = 0x420e70ab;
      pivot = false;
      type = 10;
      break;
    case 0x3b360b5b:
      anim = 0xb8014dc8;
      pivot = false;
      type = 10;
      break;
    case 0x8741b81b:
      anim = animB;
      pivot = false;
      keep = true;
      break;
    case 0x7d4e8578:
      pivot = false;
      keep = true;
      break;
    case 0xbdf0055f: case 0xeea4bed6: case 0xe4f6b042:
      anim = pivot ? 0x8741b81b : animB;
      break;
    case 0xadc63069: case 0xdb318ed2:
      anim = pivot ? 0x7d4e8578 : 0x47ff383c;
      pivot = true;
      break;
    case 0xa6e83529: case 0xd01f8b92:
      anim = pivot ? 0x7d4e8578 : 0x1ef98d21;
      pivot = true;
      break;
    case 0x88a63795: case 0xbc41fbf5: case 0xfe51892e:
      anim = pivot ? 0x8741b81b : 0xe4f6b042;
      pivot = true;
      break;
    case 0x838832d5: case 0xf57f8c6e:
      anim = pivot ? 0x8741b81b : 0xbdf0055f;
      pivot = true;
      break;
    default: {
      const bool second = !((tm.f7ff & 1) && 0.0f > tm.f7e8);
      if (pivot) {
        anim = second ? 0x8741b81b : 0x7d4e8578;
      } else if (second) {
        anim = animB;
      }
      break;
    }
  }
  if (p.anim) {
    variant = false;
    pivot = false;
    anim = p.anim;
  }
  if (!keep && !(drop >= F(0x3ee66666)) && !p.force) return false;

  // TM vf+0x178 0x11097d0, asked when p.anim is 0, returns false.
  if (!pivot) {
    if (!p.anim) {
      if (p.mount && env.Mount(false, true)) return true;
      if (env.WallRunEntry(p.dir, state)) return true;
    }
    if (h > 5.0f) {
      const Vec3 pt = env.DropoffHighest();
      const float along = ((pt.x - tm.pos.x) * tm.up.x + (pt.y - tm.pos.y) * tm.up.y) + (pt.z - tm.pos.z) * tm.up.z;
      if (env.GroundJump(DiveOff(tm, !(along >= -20.0f) && w.dropoffReach > 20.0f))) return true;
    }
  }

  SwingJumpData s = SwingJumpFill(type, 0.0f, env);
  s.anim = anim;
  const JumpMotionConfig mc = env.MotionConfig(type);
  const sf up = sf(1.0f) + mc.jumpHeight;
  s.jumpGravity = float((up + up) / (sf(mc.timeToFall) * mc.timeToFall));
  const Vec3 v = env.MoverVelocity();
  const sf hs = LenXZ_MaxXZ_SumXZ(v.x, v.z);
  const sf d = dist;
  const sf near = fmin_sse(fmax_sse(((d - F(0x3e4ccccd)) + d) - F(0x3e4ccccd), sf(0.0f)), sf(1.0f));
  const sf speed = fmax_sse(run ? sf(9.0f) : (near + 1.0f) * 4.0f, hs);
  const sf t = (low ? sf(F(0x3dcccccd)) : sf(reach)) / speed;
  const sf g = fmin_sse(sf(s.gravity), t >= F(0x3c23d70a) ? sf(s.f14) / t : sf(s.gravity));
  const sf rise = sf(s.f14) / g;
  const sf a = (sf(s.f14) * 0.5f) * rise;
  sf fall = sqrt_ss(((a + a) + (sf(h) + h)) / s.jumpGravity);
  if (!Finite(float(fall))) fall = F(0x3d4ccccd);
  const float travel = float((fall + rise) * speed);

  if (pivot) {
    const float k = Ramp(turn, F(0xc0490fdb), F(0x40490fdb));
    PivotDismountRequest r;
    std::memset(&r, 0, sizeof r);
    r.typeId = w.pivotTypeId;
    r.size = 0x40;
    r.dir = p.dir;
    r.pivot = float((sf(k) + k) - 1.0f);
    r.dist = dist;
    r.anim = s.anim;
    r.run = p.run;
    r.variant = variant;
    r.mount = p.mount;
    return env.RequestPivot(r);
  }

  FallData j = JumpDataBase(w.dismountTypeId);
  j.size = 0xa4;
  j.dir = abilities::JumpDataDirection(p.dir, {0.0f, 1.0f, 0.0f});
  j.hspeed = float(speed);
  j.type = type;
  j.vy = s.f14;
  j.gravity = float(g);
  j.jumpGravity = s.jumpGravity;
  j.anim = s.anim;
  j.f74 = 1.0f;
  j.flags |= 0x20;
  std::memcpy(&j.f9c, &h, sizeof h);
  std::memcpy(&j.fa0, &travel, sizeof travel);
  if (!env.RequestDismount(j)) return false;
  if (!env.InputHeld()) tm.fa98 = fmax_sse(tm.fa98, F(0x3dcccccd));
  return true;
}

bool TransitionFreeRunLaunch(TransitionManager& tm, bool b, bool reach, const Vec3* dir, const JumpDownWorld& w,
                             FreeRunLaunchEnv& env) {
  if ((uint32_t(tm.f7c0) >> 18) & 1) return false;
  if ((tm.f7c4 >> 4) & 1) return false;
  if (w.stickMin > tm.f7d4) return false;
  if (!w.cache240) return false;
  const freerun::FitTarget* t = env.LaunchTarget();
  if (!((tm.f802 >> 6) & 1)) return t && env.Mount(false, true);
  float d = 1.0f;
  if (t) {
    if (env.Mount(b, false)) return true;
    if (!((tm.f7c4 >> 8) & 1) && t->nearDropoff) {
      const Vec3 pt = env.DropoffHighest();
      const float along = ((pt.y - tm.pos.y) * tm.up.y + (pt.x - tm.pos.x) * tm.up.x) + (pt.z - tm.pos.z) * tm.up.z;
      if (env.GroundJump(DiveOff(tm, !(along >= -20.0f) && !(20.0f >= w.dropoffReach)))) return true;
    }
    d = float(LenXZ_MaxZX(tm.pos.x - t->point.x, tm.pos.z - t->point.z));
  }
  if (reach) d = fmax_sse(float(sf(env.TargetReach()) + 0.25f), d);
  JumpDownParams p;
  std::memset(&p, 0, sizeof p);
  p.dir = dir ? *dir : tm.stick;
  p.dist = d;
  p.mount = 1;
  return TransitionJumpDownFromLedge(tm, p, w, env);
}

bool TransitionGroundFreeRun(TransitionManager& tm, bool a, const JumpDownWorld& w, FreeRunLaunchEnv& env) {
  if (w.lock128) return false;
  // TM vf+0x360 0x1115bb0 returns false.
  if (TransitionFreeRunLaunch(tm, a, false, nullptr, w, env)) {
    tm.fad8 = w.now + 2.0;
    return true;
  }
  return env.FreeRun(a);
}

namespace {

// vf99's and vf104's gate.
bool LedgeExitGate(const TransitionManager& tm, float stickMin) {
  if (stickMin > tm.f7d4) return false;
  const uint8_t* b = reinterpret_cast<const uint8_t*>(&tm);
  float held;
  std::memcpy(&held, b + 0xaa0, 4);
  const float need = b[0xa9d] == 0 ? F(0x3e800000) : F(0x3ecccccd);
  return !(need > held);
}

}  // namespace

bool TransitionJumpDownStick(const TransitionManager& tm, float stickMin, float charge, LedgeExitEnv& env) {
  if (!LedgeExitGate(tm, stickMin)) return false;
  if ((tm.f7c4 >> 4) & 1 || (tm.f7c4 >> 8) & 1) return false;
  if (!(F(0x3d4ccccd) >= charge)) return false;
  JumpDownParams p{};
  p.dir = tm.stick;
  p.dist = F(0x3f28f5c3);
  return env.JumpDown(p);
}

bool TransitionFreeRunLaunchHeld(const TransitionManager& tm, float stickMin, LedgeExitEnv& env) {
  return LedgeExitGate(tm, stickMin) && env.FreeRunLaunch();
}

}  // namespace msm2::state
