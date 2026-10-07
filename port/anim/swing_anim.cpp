// HeroStateSwing processor animation drivers (0x132daf0 and its parts). docs/re/anim.md section 2.
#include <cstdio>
#include <cstdlib>

#include "../math/sse.h"
#include "../swing/arc.h"
#include "msm2/anim.h"

namespace msm2::anim {
namespace {

using namespace detail;

float MoveTowards(sf a, sf b, float rate, float dt) { return msm2::MoveTowards(a.v, b.v, rate, dt); }
sf Atan2(sf y, sf x) { return msm2::Atan2(y.v, x.v); }
float Ramp(sf x, float a, sf b) { return msm2::Ramp(x.v, a, b.v); }
sf SpringStep(sf cur, sf tgt, float* vel, float c1, float c2, float maxRate, float dt) {
  return msm2::SpringStep(cur.v, tgt.v, vel, c1, c2, maxRate, dt);
}

constexpr Mat4 kIdentity4 = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
constexpr Quat kIdentityQuat = {0, 0, 0, 1};  // 0xa0199c0

// Attach-space point to world, x = (x*r0 + y*r1) + (z*r2 + t), y and z = (x*r0 + z*r2) + (y*r1 + t).
Vec3 XfA(const Mat4& m, const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf ox = (x * m.r[0].x + y * m.r[1].x) + (z * m.r[2].x + m.r[3].x);
  sf oy = (x * m.r[0].y + z * m.r[2].y) + (y * m.r[1].y + m.r[3].y);
  sf oz = (x * m.r[0].z + z * m.r[2].z) + (y * m.r[1].z + m.r[3].z);
  return V3(ox, oy, oz);
}

// Attach-space point to world, every component (x*r0 + z*r2) + (y*r1 + t).
Vec3 XfB(const Mat4& m, const Vec3& v) {
  sf x = v.x, y = v.y, z = v.z;
  sf ox = (x * m.r[0].x + z * m.r[2].x) + (y * m.r[1].x + m.r[3].x);
  sf oy = (x * m.r[0].y + z * m.r[2].y) + (y * m.r[1].y + m.r[3].y);
  sf oz = (x * m.r[0].z + z * m.r[2].z) + (y * m.r[1].z + m.r[3].z);
  return V3(ox, oy, oz);
}

Mat3 Rot(const Mat4& m) {
  return {{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}};
}

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

const Mat4& ActorXf(const SwingAnimIn& in) { return in.actorXf ? *in.actorXf : kIdentity4; }

// (x, z) normalize by 1/max(max(|z|, 0), |x|); unchanged when that is not positive.
void NormXZ(sf& x, sf& z) {
  sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return;
  sf s = sf(1.0f) / m;
  sf zs = s * z, xs = s * x;
  sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
  x = k * xs;
  z = k * zs;
}

}  // namespace

// Time source: flag 4 gameTime2, flag 8 the clock of the actor whose handle follows the state (the hero),
// else gameTime.
void SetPhase(PhaseState& s, int8_t mode, const SwingAnimIn& in) {
  if (s.flags & 2) {
    std::fprintf(stderr, "SetPhase: time source flag 2 (0x34588b0) not ported\n");
    std::abort();
  }
  float t;
  if (s.flags & 4) t = (float)in.gameTime2;
  else if ((s.flags & 8) && in.phaseActor) t = (float)state::ActorTime(in.clock, in.gameTime);
  else t = (float)in.gameTime;
  if (s.cur != mode) s.prev = (uint8_t)s.cur;
  s.flags |= 1;
  s.time = t;
  s.cur = mode;
}

namespace {

float TimeInState(const SwingAnimProc& p, const SwingAnimIn& in) {
  return state::TimeInState(in.clock, in.gameTime, p.enterTime);
}

}  // namespace

float ClosestOnSegment(Vec3* out, const Vec3& a, const Vec3& b, const Vec3& p) {
  sf dx = sf(b.x) - a.x, dy = sf(b.y) - a.y, dz = sf(b.z) - a.z;
  sf num = ((sf(p.y) - a.y) * dy + (sf(p.x) - a.x) * dx) + (sf(p.z) - a.z) * dz;
  sf den = fmax_sse((dy * dy + dx * dx) + dz * dz, sf(F(0x24e69595)));  // 1e-16
  sf t = Sat(num / den);
  *out = V3(dx * t + a.x, dy * t + a.y, dz * t + a.z);
  return t.v;
}

float SwingSpeedRatio(const SwingAnimProc& p, const SwingAnimIn& in) {
  sf ne = NegElev(p.arcVel);
  Vec3 w = XfB(p.attachXf, p.handLocal);
  Vec3 pos = Pos(ActorXf(in));
  sf dist = Len(pos - w);
  sf spd = Len(p.vel);
  return float((dist * ne) / ((sf(p.speedRef) - spd) * 0.75f + spd));
}

void SwingHand(SwingAnimProc& p, const SwingAnimIn& in, SwingAnimEngine& e) {
  if (p.loop) return;
  Vec3 a = XfA(p.attachXf, p.pointA);
  Vec3 b = XfB(p.attachXf, p.pointB);
  sf dx = sf(a.x) - b.x, dz = sf(a.z) - b.z, dy = sf(a.y) - b.y;
  NormXZ(dx, dz);
  Vec3 s0 = {a.x, b.y, a.z};
  Vec3 s1 = V3(sf(b.x) + dx, b.y, sf(b.z) + dz);
  Vec3 closest;
  sf t = ClosestOnSegment(&closest, s0, s1, Pos(p.xf));
  sf blend = fmax_sse(fmax_sse(Sat((sf(TimeInState(p, in)) - 2.0f) * F(0x3f2aaaab)), t), sf(p.handBlend));
  Vec3 w = V3((sf(s1.x) - s0.x) * blend + s0.x, ((sf(s1.y) - s0.y) * blend + s0.y) + dy,
              (sf(s1.z) - s0.z) * blend + s0.z);
  p.handBlend = blend.v;
  p.handLocal = e.ToLocal(p.attach, w);
}

void SwingPhase(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g) {
  Vec3 w = XfA(p.attachXf, p.handLocal);
  SwingArc arc = Swing_ArcAngles(w, Pos(p.xf), p.arcVel, false);
  p.tilt = arc.tilt;
  sf ratio = SwingSpeedRatio(p, in);
  sf cur = p.arc;
  if (!(cur < sf(F(0x7149f2ca))) && !(cur > sf(F(0x7149f2ca))))  // 1e30
    p.arc = arc.arc;
  else if (!(fabs_bits(cur - arc.arc) > sf(90.0f)))
    p.arc = MoveTowards(cur, arc.arc, 270.0f, dt);
  else
    p.arc = arc.arc;
  sf lt = g.LayerTime(0);
  bool ready = (in.graphA0 & 1) ? (in.graphA8 & 1) : true;
  int8_t next;
  switch (p.phase.cur) {
    case 1: {
      if (p.anim == 0) return;
      if (p.animRelease != 0) {
        bool late = lt >= sf(p.riseTime) && (p.noRise || !(ratio >= sf(p.releaseDist)));
        bool close = !(sf(80.0f) >= sf(p.arc)) || !(ratio > (sf(dt) * p.releaseDist) * F(0x3f28f5c3));  // 0.66
        bool early = p.earlyRelease && lt >= sf(p.riseEnd);
        if (late || close || early) {
          next = 4;
          break;
        }
      }
      bool far = lt >= sf(p.riseEnd) && ratio > sf(p.releaseDist) + 0.25f;
      if (p.animRise != 0 && !p.noRise && far) {
        next = 2;
        break;
      }
      if (!g.NearEnd(0.05f, 0)) return;
      next = p.noRise ? 4 : 3;
      break;
    }
    case 2:
      if (p.animLand != 0) {
        next = 8;
        break;
      }
      if (p.animRelease != 0 && lt >= sf(p.releaseStart) && !(ratio >= sf(p.releaseDist))) {
        next = 4;
        break;
      }
      if (!(lt > sf(p.swingStart))) return;
      next = 3;
      break;
    case 3:
      if (p.animLand != 0) {
        next = 8;
        break;
      }
      if (p.animRelease != 0) {
        if (sf(85.0f) >= sf(p.arc) && ratio > sf(dt) + p.releaseDist) return;
        SetPhase(p.phase, 4, in);
        if (p.animSwing == 0x44332782) p.animSwing = 0x6eb97095;  // Web_Scramble -> Web_Swing_RH_A
        return;
      }
      if (p.released) {
        next = 7;
        break;
      }
      if (sf(0.0f) >= sf(p.vel.y)) return;
      next = 5;
      break;
    case 4:
      p.animRise = 0;
      if (p.animLand != 0) {
        next = 8;
        break;
      }
      if (p.animLoop != 0 && p.loop && !p.loopEnd) {
        if (!ready && !(lt >= sf(p.loopTime))) return;
        next = 6;
        break;
      }
      if (p.animRelease == 0 && p.released) {
        next = 7;
        break;
      }
      if (!ready) return;
      next = 5;
      break;
    case 5:
      if (p.animLand != 0) {
        next = 8;
        break;
      }
      if (p.released) {
        next = 7;
        break;
      }
      if (!p.rising) return;
      if (!(sf(0.0f) > sf(p.vel.y))) return;
      next = 3;
      break;
    case 6:
      if (!p.released) return;
      next = 7;
      break;
    case 7:
      if (p.animLand == 0) return;
      next = 8;
      break;
    case 8:
      if (p.animLand != 0) return;
      p.restartBase = 1;
      next = p.released ? 7 : 3;
      break;
    default:
      return;
  }
  SetPhase(p.phase, next, in);
}

void SwingRopeHand(SwingAnimProc& p, const SwingAnimIn& in, SwingAnimEngine& e) {
  uint32_t hand = p.loopHand == 0;
  if (in.webObj && p.webLine != 0) {
    e.WebSetHand(p.webLine, hand);
    e.WebHandChanged(p.webLine);
    p.twoHand = 0;
    p.hand = hand;
    p.handSwap = 0;
    return;
  }
  p.hand = hand;
  p.handSwap = 0;
}

void SwingRequest(SwingAnimProc& p, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e) {
  uint32_t want = p.animSwing;
  switch (p.phase.cur) {
    case 1: want = p.animStart; break;
    case 2: want = p.animRise; break;
    case 4: want = p.animRelease; break;
    case 6: want = p.animLoop; break;
    case 8: want = p.animLand; break;
  }
  if (want != p.anim) {
    if (g.LayerInstance(0)) {
      if (p.restartBase)
        g.Restart(0);
      else if (p.leanInstance)
        g.SetInstanceFlag(kVarLean);
    }
    uint32_t h = g.Request(want, -1.0f);
    if (g.HandleInstance(h)) {
      g.SetInstanceFlag(kVarLeanInverted);
      if (p.flag2e6) g.SetInstanceFlag(kVarSwingAngle2);
      if (want == p.animLoop) SwingRopeHand(p, in, e);
    }
    p.anim = want;
  }
  uint32_t grip = p.hand == 1 ? (p.twoHand ? 0x734348c3 : 0x07c1d212) : (p.twoHand ? 0xa702771c : 0xd380edcd);
  bool due = p.anim != p.animStart || g.NearEnd(0.15f, 0);
  if (p.grip == 0 ? (due || p.gripForce) : p.grip != grip) {
    g.Request(grip, -1.0f);
    p.grip = grip;
    p.gripForce = 0;
  }
  p.restartBase = 0;
  p.flag2e6 = 0;
  p.leanInstance = 0;
}

void SwingVars(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e) {
  const Mat4& m = ActorXf(in);
  Mat3 inv = Inverse(Rot(m));
  Vec3 b = XfB(p.attachXf, p.pointB);
  sf dx = sf(b.x) - m.r[3].x, dy = sf(b.y) - (sf(m.r[3].y) + 1.25f), dz = sf(b.z) - m.r[3].z;
  sf lx = (dy * inv.r[1].x + dx * inv.r[0].x) + dz * inv.r[2].x;
  sf ly = (dy * inv.r[1].y + dx * inv.r[0].y) + dz * inv.r[2].y;
  sf lz = (dy * inv.r[1].z + dx * inv.r[0].z) + dz * inv.r[2].z;
  Vec3 n = Norm(V3(lx, ly, lz));
  sf nx = lx, ny = ly;
  sf mxy = fmax_sse(fmax_sse(fabs_bits(ly), sf(0.0f)), fabs_bits(lx));
  if (mxy > sf(0.0f)) {
    sf s = sf(1.0f) / mxy;
    sf ys = ly * s, xs = lx * s;
    sf k = sf(1.0f) / sqrt_ss(ys * ys + xs * xs);
    nx = k * xs;
    ny = k * ys;
  }
  sf m1 = fmax_sse(fabs_bits(nx), sf(0.0f));
  sf q = nx / m1;
  sf lenx = sf(0.0f) < m1 ? sqrt_ss(q * q) * m1 : sf(0.0f);
  sf yaw = -Atan2(ny, lenx);
  sf pitch0 = Atan2(n.y, LenXZ_MaxZX(n.x, n.z));

  sf dt4 = sf(dt) * 4.0f;
  bool ramped = false;
  if (p.animRise != 0) {
    sf lt = g.LayerTime(0);
    sf hi = sf(p.riseEnd) + p.riseBlend;
    if (p.phase.cur == 1) {
      p.leanWeight = Ramp(lt, in.leanRampA, hi);
      ramped = true;
    } else if (p.phase.cur == 2) {
      p.leanWeight = Ramp(lt + p.riseEnd, in.leanRampA, hi);
      if (p.riseInstance && lt > sf(p.riseBlend) && g.LayerInstance(0)) p.riseInstance = 0;
      ramped = true;
    }
  }
  if (!ramped) p.leanWeight = fmin_sse(dt4 + p.leanWeight, sf(1.0f)).v;

  constexpr uint32_t kChest = 0x23d65072;  // hash("chest")
  constexpr uint32_t kJoint = 0xe3a5e47f;
  sf chestY = e.JointA(kChest).r[3].y;
  Vec3 jp = Pos(e.JointB(kJoint));
  if (p.phase.cur == 1) {
    g.LayerInstance(0);
    jp = Pos(e.JointAnim(kJoint));
  }

  Mat3 chestRot;
  if (p.loop) {
    p.slerpT = fmin_sse(dt4 + p.slerpT, sf(1.0f)).v;
    Quat qt = QuatFromTo(Norm(jp), n);
    chestRot = QuatToMat(QuatSlerp(kIdentityQuat, qt, p.slerpT));
    g.SetVar(kVarLean, 0.5f);
    g.SetVar(kVarLeanInverted, 0.5f);
    g.SetVar(kVarPitchOffset, 0.5f);
  } else {
    sf k = sf(1.0f) - Sat(fabs_bits(yaw) * F(0x3f22f983));  // 0.63661975
    bool right = lx > sf(0.0f);
    sf pw = crt_powf(p.leanWeight, in.leanPow);
    sf h = (sf(0.0f) < yaw ? -k : k) * 0.5f;
    sf hp = h * pw;
    sf tgt;
    if (right) {
      tgt = sf(0.5f) - hp;
      p.leanBase = (sf(0.5f) - h).v;
    } else {
      tgt = hp + 0.5f;
      p.leanBase = (h + 0.5f).v;
    }
    sf lean = SpringStep(p.lean, tgt, &p.leanVel, -1.5f, -30.0f, 1.75f, dt);
    if (in.leanDirect && p.animRise != 0 && (uint8_t)(p.phase.cur - 1) <= 1) {
      p.leanVel = (sf(dt) >= sf(0.001f) ? (tgt - p.lean) / dt : sf(0.0f)).v;
      lean = tgt;
    }
    p.lean = lean.v;
    Mat3 rl = AxisAngleToMat({0, 0, 1}, (lean * F(0x40490fdb) - F(0x3fc90fdb)).v);  // pi, pi/2
    g.SetVar(kVarLean, p.lean);
    g.SetVar(kVarLeanInverted, float(sf(1.0f) - p.lean));

    sf px = jp.x, py = jp.y, pz = jp.z;
    sf qx = (sf(rl.r[0].x) * px + py * rl.r[1].x) + pz * rl.r[2].x;
    sf qy = (sf(rl.r[0].y) * px + py * rl.r[1].y) + pz * rl.r[2].y;
    sf qz = (sf(rl.r[0].z) * px + py * rl.r[1].z) + pz * rl.r[2].z;
    sf ux = rl.r[0].x, uy = rl.r[0].y, uz = rl.r[0].z;
    sf qy1 = qy - chestY;
    sf d1 = (qy1 * uy + ux * qx) + uz * qz;
    Vec3 n1 = Norm(V3(qx - d1 * ux, qy1 - d1 * uy, qz - d1 * uz));
    sf d2 = (uy * qy + ux * qx) + uz * qz;
    Vec3 n2 = Norm(V3(qx - d2 * ux, qy - d2 * uy, qz - d2 * uz));
    sf ang = sf(AngleBetween(n1, n2)) * F(0x42652ee0);  // 57.295776
    if (ang > sf(F(0x38d1b717))) {                       // 0.0001
      sf s = ((sf(n1.y) * n2.z - sf(n1.z) * n2.y) * ux + (sf(n1.z) * n2.x - sf(n1.x) * n2.z) * uy) +
             (sf(n1.x) * n2.y - sf(n1.y) * n2.x) * uz;
      ang = ang * (sf(0.0f) <= s ? sf(1.0f) : sf(-1.0f));
    }
    sf ptgt = Sat((ang - -90.0f) * F(0x3bb60b61));  // 0.0055555557
    if (!(sf(Len(n1)) >= sf(F(0x3dcccccd))) || p.phase.cur == 1) ptgt = 0.5f;
    p.pitch = MoveTowards(p.pitch, ptgt, 3.0f, dt);
    g.SetVar(kVarPitchOffset, p.pitch);
  }

  sf a = Sat(sf(p.arc) * F(0x3c360b61));  // 0.011111111
  sf sa = p.swingAngle;
  p.swingAngle = ((!(sa < sf(F(0x7149f2ca))) && !(sa > sf(F(0x7149f2ca)))) ? a : fmax_sse(sf(dt) * 0.05f + sa, a)).v;
  g.SetVar(kVarSwingAngle, p.swingAngle);
  if (p.phase.cur == 1) {
    sf yv = Sat((sf(Atan2(n.x, n.z)) - F(0xbfc90fdb)) * F(0x3ea2f983));  // -pi/2, 1/pi
    sf pv = Sat(pitch0 * F(0xbea2f983) - -0.5f);
    g.SetVar(kVarDirectionPitch, float(pv));
    g.SetVar(kVarDirectionYaw, float(yv));
  }
  sf a2 = Sat(sf(p.arc) * F(0x3bb60b61));
  sf st = a2;
  if (p.phase.cur == 3)
    st = fmin_sse(fmax_sse(a2, sf(0.0f)), sf(F(0x3efae148)));  // 0.49
  else if (p.phase.cur == 5)
    st = fmin_sse(fmax_sse(a2, sf(F(0x3f028f5c))), sf(1.0f));  // 0.51
  if (p.loop) {
    sf arcv = p.arc;
    sf w = arcv < sf(0.0f) ? arcv + 360.0f : arcv;
    sf v = (p.loopEnd && arcv > sf(0.0f)) ? a2 * F(0x3eaa7efa) + F(0x3f2ac083)  // 0.333, 0.667
                                          : Sat(w * F(0x3b360b61)) * F(0x3f2ac083);  // 1/360
    st = Sat(v);
    if (!(fabs_bits(sf(F(0x3f2ac083)) - p.swingTime) >= sf(0.05f)))
      st = fmax_sse(sf(p.swingTime) + F(0x3b03126f), st);  // 0.002
  }
  p.swingTime = st.v;
  g.SetVar(kVarSwingAngle2, float(st));
  g.SetVar(kVarSwingTime, p.swingTime);
  g.SetVar(kVarTurnAngle, 0.5f);
  if (p.loop) {
    const Mat3& r = chestRot;
    sf c = chestY;
    Mat4 co = {{{r.r[0].x, r.r[0].y, r.r[0].z, 0},
                {r.r[1].x, r.r[1].y, r.r[1].z, 0},
                {r.r[2].x, r.r[2].y, r.r[2].z, 0},
                {float(-(c * r.r[1].x)), float(c - c * r.r[1].y), float(-(c * r.r[1].z)), 1}}};
    e.ChestOffset(co);
  }
}

void SwingFlop(SwingAnimProc& p, float dt, AnimGraph& g) {
  if (p.animRise == 0) return;
  if (p.phase.cur == 1) {
    sf k = Sat((sf(p.attachVelY) - -12.0f) * F(0x3e124925));                      // 1/7
    sf u = Sat((fabs_bits(sf(0.5f) - p.leanBase) - F(0x3ccccccd)) * F(0x419fffff));  // 0.025, 19.999998
    sf x = (u * (sf(1.0f) - k)) * F(0x3ee66666) + F(0x3f0ccccd);                     // 0.45, 0.55
    sf v = p.leanBase >= 0.5f ? (x + 1.0f) * 0.5f : sf(0.5f) - x * 0.5f;
    p.flop250 = 0;
    p.flopSign = v < sf(0.5f);
    p.flopTarget = v.v;
    p.flop = v.v;
  } else if ((uint8_t)(sf(p.yaw) > sf(0.0f)) == p.flopSign) {
    sf w = Sat((fabs_bits(sf(p.yaw)) - 10.0f) * F(0x3cea0ea1)) * F(0x3ee66666) + F(0x3f0ccccd);  // 1/35
    sf tgt = p.flopSign ? fmin_sse(sf(p.flop), sf(0.5f) - w * 0.5f) : fmax_sse(sf(p.flop), (w + 1.0f) * 0.5f);
    p.flopTarget = tgt.v;
    p.flop = MoveTowards(p.flop, tgt, F(0x3f19999a), dt);  // 0.6
    p.flop250 = 0;
  }
  g.SetVar(kVarFlop, p.flop);
}

void SwingBend(SwingAnimProc& p, float dt, AnimGraph& g) {
  sf u = sf(1.0f) - Sat((fabs_bits(sf(p.tilt)) - 20.0f) * 0.05f);
  sf k = fmin_sse(fmax_sse((sf(p.arc) - 100.0f) * F(0x3cb60b61), sf(0.0f)), sf(1.0f));  // 1/45
  Vec3 b = XfB(p.attachXf, p.pointB);
  sf dx = sf(b.x) - p.xf.r[3].x, dz = sf(b.z) - p.xf.r[3].z;
  NormXZ(dx, dz);
  Mat3 inv = Inverse(Rot(p.xf));
  sf lx = dx * inv.r[0].x + dz * inv.r[2].x;
  sf lz = dx * inv.r[0].z + dz * inv.r[2].z;
  sf deg = sf(Atan2(lx, lz)) * F(0x42652ee0);
  sf q = sf(1.0f) - fmin_sse(fmax_sse(fabs_bits(sf(90.0f) - fabs_bits(deg)) * F(0x3c360b61), sf(0.0f)), sf(1.0f));
  sf sq = sf(0.0f) <= deg ? q : -q;
  sf tgt = Sat(((sq * (k * u)) - -1.0f) * 0.5f);
  p.bend = SpringStep(p.bend, tgt, &p.bendVel, F(0xbf866666), -20.0f, 2.25f, dt).v;  // -1.05
  g.SetVar(kVarBend, p.bend);
}

void SwingRate(SwingAnimProc& p, float dt, AnimGraph& g) {
  if (p.anim != p.animRelease) {
    g.SetVar(kVarSwingRate, 0.0f);
    p.rate = 0.0f;
    p.rateOn = 0;
    return;
  }
  if (sf(0.0f) > sf(p.rateArc) || sf(0.0f) > sf(p.rateTime)) {
    p.rate = 0.0f;
    p.rateOn = 0;
    return;
  }
  sf lt = g.LayerTime(0);
  sf dur = g.LayerDuration(0);
  sf ph = g.LayerPhase(0);
  sf rt = p.rateTime;
  sf inv = sf(1.0f) / dur;
  sf fr = fmin_sse(inv * rt, sf(1.0f));
  if (p.loop && !p.loopEnd && p.phase.cur == 4 && !(lt >= rt)) {
    Vec3 h = XfB(p.attachXf, p.handLocal);
    sf dx = sf(h.x) - p.xf.r[3].x, dy = sf(h.y) - p.xf.r[3].y, dz = sf(h.z) - p.xf.r[3].z;
    sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    sf s = sf(1.0f) / m;
    sf sz = dz * s, sx = dx * s, sy = dy * s;
    sf spd = Len(p.vel);
    sf per = 1000.0f;
    if (spd >= sf(0.01f)) {
      sf d = sqrt_ss((sy * sy + sx * sx) + sz * sz);
      sf dist = sf(0.0f) < m ? d * m : sf(0.0f);
      per = (dist * F(0x40c90fdb)) / spd;  // 2*pi
    }
    sf rem = (rt - lt) + 0.25f;
    if (rem > (fmax_sse(sf(180.0f) - p.arc, sf(0.0f)) * F(0x3b360b61)) * per) {
      fr = fmin_sse(inv * lt, sf(1.0f));
      p.rateTime = lt.v;
    }
  }
  sf r;
  if (fr > sf(p.rate)) {
    r = fmin_sse((lt + dt) * inv, sf(1.0f));
    p.rateBase = r.v;
    p.rateBaseArc = p.arc;
  } else {
    sf base = p.rateBase;
    r = sf(Ramp(p.arc, p.rateBaseArc, p.rateArc)) * (sf(1.0f) - base) + base;
  }
  p.rate = r.v;
  sf rate = 1.0f;
  if (!(sf(dt) < sf(F(0x38d1b717)))) rate = fmax_sse(((r - ph) * dur) / dt, sf(0.01f));
  g.SetRate(rate.v, 0);
  p.rateOn = 1;
}

void SwingWeb(SwingAnimProc& p, float dt, const SwingAnimIn& in, SwingAnimEngine& e) {
  sf t = p.webTimer;
  if (t >= sf(0.0f)) {
    if (!(t > sf(dt)) && sf(dt) >= sf(0.0f)) {
      p.webTimer = 0.0f;
      if (in.webObj && e.WebAttach(p.webLine, p.hand)) e.WebSetEnd(p.webLine, p.attach, XfB(p.attachXf, p.pointB));
      e.WebFired();
      p.webTimer = -1.0f;
      return;
    }
    p.webTimer = (t - dt).v;
  }
  if (!in.webObj) return;
  if (p.hand == 0 && p.phase.cur != 1 && p.webLine != 0 && !p.noHandSwap && p.handSwap) {
    e.WebSetHand(p.webLine, 1);
    p.hand = 1;
    p.handReset = 0;
  }
  if (p.grip != 0) e.WebGrip(p.webLine, F(0x3e19999a));  // 0.15
  if (p.anim != p.animStart && p.gripSwap && p.handSwap && !p.twoHand) {
    e.WebTwoHand(p.webLine);
    p.twoHand = 1;
  }
}

void SwingAnimUpdate(SwingAnimProc& p, float dt, const SwingAnimIn& in, AnimGraph& g, SwingAnimEngine& e) {
  p.xf = ActorXf(in);
  SwingHand(p, in, e);
  if (p.anim == 0) {
    g.Restart(0);
    g.Restart(1);
    g.TrackerReset();
  }
  SwingPhase(p, dt, in, g);
  SwingRequest(p, in, g, e);
  SwingVars(p, dt, in, g, e);
  SwingFlop(p, dt, g);
  sf t = Sat((sf(TimeInState(p, in)) - 0.1f) * F(0x40d55555));    // 6.6666665
  sf a = Sat((fabs_bits(sf(p.yaw)) - 5.0f) * F(0x3c94f209));      // 1/55
  sf x = a * t;
  sf y = p.yaw >= 0.0f ? sf(1.0f) - x : x + 1.0f;
  p.twist = SpringStep(p.twist, y * 0.5f, &p.twistVel, F(0xbf19999a), -20.0f, F(0x3f99999a), dt).v;  // -0.6, 1.2
  g.SetVar(kVarTwist, p.twist);
  SwingBend(p, dt, g);
  SwingRate(p, dt, g);
  SwingWeb(p, dt, in, e);
  if (p.stats) e.SwingTimeParameter(SwingSpeedRatio(p, in));
  if (p.active && sf(0.0f) > sf(p.vel.y)) p.active = 0;
  p.stats = 0;
  p.yawPrev = p.yaw;
}

}  // namespace msm2::anim
