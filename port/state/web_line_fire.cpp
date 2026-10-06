// HeroStateWebLineFire's processor (msm2/state_web_line_fire.h), from the disassembly.
#include <cstring>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_web_line_fire.h"

namespace msm2::state {

namespace {

using F = sf;
float f(F x) { return x.v; }
F Abs(F x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
F MaxSS(F a, F b) { return a > b ? a : b; }  // vmaxss a, b (NaN -> b)
F MinSS(F a, F b) { return a < b ? a : b; }  // vminss a, b (NaN -> b)
F Sqrt(F x) { return __builtin_sqrtf(x.v); }

constexpr uint32_t kLineEvent = 0xc2b52c3b, kAttachEvent = 0xc34cc0cc;
constexpr uint32_t kYankBaseClass = 0xb2404b0, kYankStruggleClass = 0xb241cf0, kPullReactClass = 0xb24c970,
                   kStrikeFlightClass = 0xb258580;

template <class T> T At(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

uint32_t StanceKind(uint32_t s) {  // 0x12886f0
  switch (s) {
    case 0x2500434: return 3;
    case 0x28320e0e: return 1;
    case 0xa037459e:
    case 0xcebd9429: return 2;
    default: return 0;
  }
}

void SetPhase(WebLineFireProc& p, uint8_t v, WebLineFireEngine& e) {  // 0x3676910
  const float t = e.PhaseClock();
  if (p.phase.value != v) p.phase.prev = p.phase.value;
  p.phase.flags |= 1;
  p.phase.time = t;
  p.phase.value = v;
}

// 0x1288610(this, actor, which): HeroMeleeConfig +0x840 (+0x9a0 for which), +0x20; with the aim variant the last of
// its variants whose +0x20 is 0, +0x28. Fields of the result: +0x20 maxDy, +0x60 variant count, +0x68 duration.
const uint8_t* MotionRecord(uint32_t which, WebLineFireEngine& e) {
  const uint8_t* rec = e.MeleeConfig() + (which ? 0x9a0 : 0x840);
  const uint8_t* out = rec + 0x20;
  if (!e.AimVariant()) return out;
  const uint32_t n = At<uint32_t>(rec, 0xa0);
  for (uint32_t i = 0; i < n; ++i) {
    if (At<uint32_t>(e.MotionVariant(rec, i), 0x20) == 0) out = e.MotionVariant(rec, i) + 0x28;
  }
  return out;
}

// vf22 0x1287210: the target's position and the XZ heading to it.
void TargetPos(WebLineFireProc& p, WebLineFireEngine& e) {
  if (const uint64_t a = e.Resolve(p.target)) {
    p.targetPos = e.ActorPosition(a);
    const Vec3 h = e.HeroPosition();
    p.toTarget = Norm({f(F(p.targetPos.x) - F(h.x)), 0.0f, f(F(p.targetPos.z) - F(h.z))});
    return;
  }
  auto zero = [](float v) { return !(v > 0.0f || v < 0.0f); };  // vucomiss 0, v; jne: equal or unordered
  if (zero(p.targetPos.x) && zero(p.targetPos.y) && zero(p.targetPos.z)) {
    const Vec3 d = p.dataDir;
    const Vec3 h = e.HeroPosition();
    p.targetPos = {f(F(30.0f) * F(d.x) + F(h.x)), f(F(30.0f) * F(d.y) + F(h.y)), f(F(30.0f) * F(d.z) + F(h.z))};
    p.toTarget = p.dataDir;
    return;
  }
  if (e.Platform()) {
    p.targetPos = e.PlatformPoint(p.targetPos);
    p.toTarget = e.PlatformDir(e.HeroPosition(), p.toTarget);
  }
}

// 0x1289270: the facing component toward the target; after 0.1 s the combat location again.
void Face(WebLineFireProc& p, float dt, WebLineFireEngine& e) {
  e.FaceToward(dt, p.targetPos);
  if (e.TimeInState() > 0.1f) {
    const uint32_t s = e.Stance();
    e.StanceSet(s);
    p.stanceKind = StanceKind(s);
  }
}

// vf21 0x1286fd0: the fire clip and its rate.
void StartClip(WebLineFireProc& p, WebLineFireEngine& e) {
  const uint8_t* cfg = e.MeleeConfig();
  e.GraphRestart();
  if (p.stance) e.StanceSet(p.stance);
  e.GraphTag(0xd86b4289, e.Resolve(p.target) ? 0xfd719b99 : 0xf06d4e57);
  e.FaceReset();
  Face(p, 0.0f, e);
  e.GraphRequest(p.anim[0], -1.0f);
  float t = e.ClipEvent(kLineEvent);
  t = t < 0.0f ? 0.25f : t;  // vcmpltss t, 0; blend
  p.lineTime = t;
  float rate;
  if ((p.flags1 & 4) && At<float>(cfg, 0xa68) > 0.0f) {
    rate = f(F(t) / F(At<float>(cfg, 0xa68)));
  } else if (!(0.0f >= p.duration)) {  // vcomiss 0, duration; jae
    rate = f(F(e.GraphDuration()) / F(p.duration));
  } else {
    rate = 1.0f;
  }
  e.GraphRate(rate);
  float d[5];
  e.GraphRootDelta(d);
  if (f(Abs(d[1])) > 1e-4f || f(Abs(d[2])) > 1e-4f || f(Abs(d[3])) > 1e-4f || f(Abs(d[4])) > 1.0001f) p.flags0 |= 8;
  e.CurrentClipFlags();
}

// vf23 0x1287470: the vertical plan.
void Plan(WebLineFireProc& p, const WlfGlobals& g, WebLineFireEngine& e) {
  e.Resolve(p.target);
  const uint8_t* rec = MotionRecord(1, e);
  p.maxDy = 0.1f;
  p.minDy = -0.1f;
  p.flags0 = uint8_t((p.target == 0 ? 0x80 : 0) | (p.flags0 & 0x7f));
  const uint32_t kind = p.stanceKind;
  const F T = At<float>(rec, 0x68);
  const F vx = p.vel.x, vz = p.vel.z;
  const F m = MaxSS(Abs(vx), Abs(vz));
  const F inv = F(1.0f) / m;
  const F a = vx * inv, b = vz * inv;
  const F s = Sqrt(b * b + a * a) * m;
  const F h = F(0.0f) < m ? s : F(0.0f);
  if (kind != 0) {
    p.accelY = 0.0f;
    p.decelXZ = f(-(h / MinSS(T * F(g.f8078), F(g.f807c))));
    if (kind == 1) return;
    p.maxDy = At<float>(rec, 0x20);
    if (kind == 3) p.minDy = -2.0f;
    return;
  }
  const F T2 = T * T;
  if ((h - T * F(2.5f)) * T >= F(3.0f)) {
    const F c = F(3.0f) - h * T;
    p.decelXZ = f((c + c) / T2);
  } else {
    p.decelXZ = -5.0f;
  }
  uint32_t lines = 0;
  if (const uint8_t* tr = e.LineFireTracker()) lines = At<uint32_t>(tr, 0x48);
  const bool chase = e.Cache260();
  if (e.UserState8()) {
    const uint8_t* mv = e.Mover();
    const F f6e0 = At<float>(mv, 0x6e0), f61c = At<float>(mv, 0x61c);
    p.flags1 |= 1;
    F x = (-f6e0 - F(0.2f)) - T * F(p.vel.y);
    x = (x + x) / T2;
    p.accelY = f(MinSS(MinSS(MaxSS(x, f61c + f61c), f61c), F(p.accelY)));
    p.minDy = -1000.0f;
    p.maxDy = 0.0f;
    return;
  }
  uint32_t n = lines;
  if (chase && !e.Resolve(p.target)) {
    const uint32_t c = e.Cache260Count();
    if (c) n = lines > c ? lines : c;
  }
  const uint8_t* var = rec + 0x28;
  if (n && At<uint32_t>(rec, 0x60)) {
    const uint32_t last = At<uint32_t>(rec, 0x60) - 1;
    var = e.MotionVariant1941180(rec, last < n - 1 ? last : n - 1);
  }
  const F acc = p.accelY;
  const F vy = p.vel.y;
  const F v0y = p.vel0.y;
  const F maxv = At<float>(rec, 0x20);
  const F a10 = acc == F(0.0f) ? F(10.0f) : acc;
  const F x11 = (vy - a10 * F(0.5f) * T) * T;
  p.maxDy = f(maxv);
  F frac;
  if (v0y > F(0.0f)) {
    frac = 0.0f;
  } else {
    const F lo = At<float>(var, 0x20);
    const F d = F(At<float>(var, 0x24)) - lo;
    const F as = Abs(v0y);
    if (Abs(d) > F(1e-4f)) {
      frac = MinSS(MaxSS((as - lo) / d, F(0.0f)), F(1.0f));
    } else if (as >= lo) {
      frac = lo < as ? F(1.0f) : F(0.5f);
    } else {
      frac = 0.0f;
    }
  }
  const F minDy = -((F(At<float>(var, 0x2c)) - F(At<float>(var, 0x28))) * frac + F(At<float>(var, 0x28)));
  p.minDy = f(minDy);
  F accel;
  if (x11 > maxv) {
    const F t = MaxSS(maxv, F(0.0f));
    const F c = t - vy * T;
    accel = (c + c) / T2;
  } else if (!(x11 >= minDy)) {
    const F t = MinSS(minDy, F(0.0f));
    const F c = t - vy * T;
    accel = (c + c) / T2;
  } else {
    accel = -a10;
  }
  p.accelY = f(accel);
  if (vy > F(0.0f)) return;
  p.maxDy = 0.0f;
}

// vf24 0x12878f0: the frame's displacement (the planned velocity plus the clip's root motion).
Vec3 Motion(WebLineFireProc& p, float dt, WebLineFireEngine& e) {
  Vec3 out{0.0f, 0.0f, 0.0f};
  if (p.flags0 & 0x20) {
    p.vel = {0.0f, 0.0f, 0.0f};
    p.dy = f(F(0.0f) + F(p.dy));
    return out;
  }
  const F t = dt;
  const F vx = p.vel.x, vz = p.vel.z, vy = p.vel.y;
  const F m = MaxSS(MaxSS(Abs(vz), F(0.0f)), Abs(vx));
  const F inv = F(1.0f) / m;
  const F a = inv * vz, b = inv * vx;
  const F s = Sqrt(a * a + b * b) * m;
  const F h = F(0.0f) < m ? s : F(0.0f);
  const F h2 = MaxSS(h + t * F(p.decelXZ), F(0.0f));
  const F q = vz * vz + vx * vx;
  const bool small = q < F(1e-15f);
  const F k = h2 / Sqrt(q);
  const F nvx = small ? h2 : vx * k;
  const F nvz = small ? F(0.0f) : vz * k;
  const F nvy = t * F(p.accelY) + vy;
  p.vel = {f(nvx), f(nvy), f(nvz)};
  F ox = (vx + nvx) * F(0.5f) * t;
  F oy = (vy + nvy) * F(0.5f) * t;
  F oz = (vz + nvz) * F(0.5f) * t;
  float mo[8];
  e.GraphMotion(mo);
  const F ra = mo[5], rb = mo[6], rc = mo[7];
  const Mat4 M = e.HeroMatrix();
  ox = (rc * F(M.r[2].x) + ra * F(M.r[0].x)) + (rb * F(M.r[1].x) + ox);
  F y = (rc * F(M.r[2].y) + ra * F(M.r[0].y)) + (rb * F(M.r[1].y) + oy);
  oz = (rc * F(M.r[2].z) + ra * F(M.r[0].z)) + (rb * F(M.r[1].z) + oz);
  const F d = p.dy;
  if (y > F(0.0f)) {
    const F lim = F(p.maxDy) - d;
    if (!(lim > F(0.0f)) && !(F(0.0f) >= F(p.accelY))) p.vel.y = f(vy);
    y = MinSS(y, lim);
  } else {
    const F lim = F(p.minDy) - d;
    if (lim >= F(0.0f)) p.vel.y = f(vy);
    y = MaxSS(y, lim);
  }
  out = {f(ox), f(y), f(oz)};
  p.dy = f(y + d);
  return out;
}

// vf25 0x1287c00: the facing (the heading to the target; with flags0 bit 3 through the graph's facing request).
Vec3 Facing(WebLineFireProc& p, WebLineFireEngine& e) {
  Vec3 out = p.toTarget;
  if (p.flags0 & 8) {
    float mo[8];
    e.GraphMotion(mo);
    uint8_t req[0x1b] = {};
    std::memcpy(req, &p.toTarget, 12);
    const float far = 100000.0f, zero = 0.0f;
    std::memcpy(req + 0xc, &far, 4);
    std::memcpy(req + 0x10, &zero, 4);
    const Mat4 M = e.HeroMatrix();
    const F dot = (F(p.toTarget.y) * F(M.r[2].y) + F(p.toTarget.x) * F(M.r[2].x)) + F(p.toTarget.z) * F(M.r[2].z);
    req[0x18] = dot > F(0.0f);
    req[0x19] = 0;
    req[0x1a] = 1;
    float t = p.lineTime;
    if (!(t > 0.0f)) t = e.GraphDuration();
    std::memcpy(req + 0x14, &t, 4);
    e.GraphFace(&out, req);
  }
  return out;
}

// 0x1288cd0: stops the motion at a blocked target and the sweeps' obstacles.
void Obstacles(WebLineFireProc& p, const WlfGlobals& g, WebLineFireEngine& e) {
  if (p.flags0 & 0x20) return;
  if ((p.flags1 & 0x40) && !(e.TimeInState() >= 0.25f)) return;
  if (e.Resolve(p.target) && e.TargetValid(p.target) && e.HasCollider()) {
    if (const uint8_t* ent = e.CollEntry(p.target)) {
      const bool up = ent[0xd5] && ent[0xf5] && !(0.0f >= p.vel.y) && p.maxDy > p.dy;
      bool skip = false;
      if (ent[0x95] && 0.0f > p.vel.y && !(p.minDy >= p.dy)) skip = true;
      if (!skip && !ent[0xb5] && !up) p.flags0 |= 0x20;
    }
    e.CollTouch(p.target, g.f190c);
  }
  bool stop = false;
  Vec3 n;
  if (e.SweepNormal(p.sweep[0], &n)) {
    const bool ahead = F(p.sweepSide.z) * F(p.vel.z) + F(p.sweepSide.x) * F(p.vel.x) > F(0.0f);
    if (ahead && !((F(n.y) * F(p.vel.y) + F(n.x) * F(p.vel.x)) + F(n.z) * F(p.vel.z) >= F(0.0f))) stop = true;
  }
  bool zero = stop;
  if (e.SweepNormal(p.sweep[1], &n)) {
    const bool behind = !(F(p.sweepSide.z) * F(p.vel.z) + F(p.sweepSide.x) * F(p.vel.x) >= F(0.0f));
    if (behind && !((F(n.y) * F(p.vel.y) + F(p.vel.x) * F(n.x)) + F(n.z) * F(p.vel.z) >= F(0.0f))) zero = true;
  }
  if (zero) {
    p.vel.x = 0.0f;
    p.vel.z = 0.0f;
  }
}

// 0x1289d40: the manager stops when no line came out by the line event.
void DetachCheck(WebLineFireProc& p, WebLineFireEngine& e) {
  if ((p.flags1 & 2) && (p.flags0 & 0x40) && (p.flags1 & 4)) {
    const uint8_t* m = e.Manager(p.manager);
    if (m && At<uint32_t>(m, 0xc0) == 0 && p.lineTime <= e.TimeInPhase()) e.ManagerStop(p.manager);
  }
}

// 0x1289350: the fire clip's line event (kind 0xf) and the pull clip's (0x20): the hero's and target's messages and
// the target's reaction packet.
void LineEvents(WebLineFireProc& p, WebLineFireEngine& e) {
  if (!(p.flags0 & 0x40)) return;
  uint32_t kind = 0;
  if (!(p.flags0 & 2) && p.phase.value == 0) {
    if (e.GraphTime() >= p.lineTime) {
      p.flags0 |= 2;
      kind = 0xf;
      p.lineFrame = e.Frame();
    }
    if (!kind) return;
  } else {
    if (p.flags0 & 4) return;
    if (p.phase.value != 1) return;
    float thr = At<float>(e.MeleeConfig(), 0xa70);
    if (!(thr >= 0.0f)) thr = p.lineTime;
    if (!(e.GraphTime() >= thr)) return;
    p.flags0 |= 4;
    kind = 0x20;
  }
  if (!(p.flags1 & 2)) return;
  e.HeroLineMessage();
  const uint64_t a = e.Resolve(p.target);
  if (!a) return;
  bool both = false, farOk = false;
  Vec3 farEnd{};
  Vec3 nearEnd{};
  if (e.Manager(p.manager)) {
    const bool nearOk = e.LineNear(p.manager, &nearEnd);
    farOk = e.LineFar(p.manager, &farEnd);
    both = nearOk && farOk;
  }
  e.TargetLineMessage(a, p.stance, farOk ? &farEnd : nullptr);
  if (e.TargetHitReact(a)) e.TargetHitPacket(a, kind, both ? &farEnd : nullptr, nearEnd, !(p.flags0 & 0x10));
}

// 0x1288f40: the attach clip once the line reached the target in strike mode, and the clip rates.
void Attach(WebLineFireProc& p, WebLineFireEngine& e) {
  if (p.phase.value == 0) {
    const uint8_t* cfg = e.MeleeConfig();
    const uint8_t* m = e.Manager(p.manager);
    if (p.mode == 1 && (p.flags0 & 2) && m && At<uint32_t>(m, 0xc0) != 0 && e.Frame() > At<uint32_t>(m, 0xc4)) {
      const float thr = At<float>(cfg, 0xa74);
      if (!(thr >= 0.0f) || e.TimeInState() >= thr) {
        if (const uint64_t a = e.Resolve(p.target); a && e.TargetDataFlag(a)) p.pullTag = 0x1d2e1462;
        SetPhase(p, 1, e);
        e.Resolve(p.target);
        p.duration = At<float>(MotionRecord(1, e), 0x68);
        e.GraphRate(0.0f);
        e.GraphRequest(p.anim[1], -1.0f);
        e.GraphTag(0xc082b23, p.pullTag);
        p.flags0 &= 0xf6;
        p.lineTime = -1.0f;
        float t = e.ClipEvent(kLineEvent);
        t = t < 0.0f ? 0.133f : t;
        p.lineTime = t;
        const float u = e.ClipEvent(kAttachEvent);
        p.attachTime = u >= 0.0f ? u : p.lineTime;
        const float r = At<float>(cfg, 0xa6c);
        if (r > 0.0f) e.GraphRate(f(F(p.lineTime) / F(r)));
      }
    }
  }
  if (p.mode == 2) return;
  if (!(p.flags0 & 1) && e.GraphTime() >= p.lineTime) e.GraphRate(1.0f);
  float end = p.attachTime;
  if (!(end > 0.0f)) end = p.lineTime;
  if (e.GraphTime() >= end && !(p.flags0 & 1)) {
    const F rem = MaxSS(F(p.duration) - F(e.TimeInState()), F(0.0f));
    const F d = e.GraphDuration();
    const F t = e.GraphTime();
    const F diff = d - t;
    e.GraphRate(rem > F(0.0f) ? f(diff / rem) : 1.0f);
    p.flags0 |= 1;
  }
}

// 0x12888b0: two sweeps from beside the hero (0.4 m either side of the heading, 1.5 m up) to the target.
void Sweeps(WebLineFireProc& p, WebLineFireEngine& e) {
  if (p.flags0 & 0x20) return;
  const uint64_t a = e.Resolve(p.target);
  if (!a) return;
  p.sweep[0] = p.sweep[1] = 0xffff;
  const uint8_t* mv = e.Mover();
  F ox, oy, oz;
  if (!mv[0x89]) {
    const Mat4 M = e.HeroMatrix();
    const F x = At<float>(mv, 0x4c), y = At<float>(mv, 0x50), z = At<float>(mv, 0x54);
    ox = (y * F(M.r[1].x) + x * F(M.r[0].x)) + z * F(M.r[2].x);
    oy = (x * F(M.r[0].y) + y * F(M.r[1].y)) + z * F(M.r[2].y);
    oz = (x * F(M.r[0].z) + y * F(M.r[1].z)) + z * F(M.r[2].z);
  } else {
    ox = At<float>(mv, 0x4c), oy = At<float>(mv, 0x50), oz = At<float>(mv, 0x54);
  }
  const Vec3 h = e.HeroPosition();
  const F bz = oz + F(h.z), by = oy + F(h.y), bx = ox + F(h.x);
  const F tx = p.targetPos.x, ty = p.targetPos.y, tz = p.targetPos.z;
  F dz = tz - bz, dy = ty - by, dx = tx - bx;
  const F m = MaxSS(Abs(dx), MaxSS(Abs(dz), Abs(dy)));
  if (m > F(0.0f)) {
    const F inv = F(1.0f) / m;
    const F nz = inv * dz, ny = inv * dy, nx = inv * dx;
    const F r = F(1.0f) / Sqrt((nx * nx + ny * ny) + nz * nz);
    dz = r * nz;
    dx = r * nx;
  }
  F u = -dx, w = dz;
  const F m2 = MaxSS(Abs(w), MaxSS(Abs(u), F(0.0f)));
  if (m2 > F(0.0f)) {
    const F inv = F(1.0f) / m2;
    const F uu = u * inv, ww = w * inv;
    const F r = F(1.0f) / Sqrt(ww * ww + uu * uu);
    u = uu * r;
    w = ww * r;
  }
  const F sa = u * F(0.4f), sb = w * F(0.4f);
  const Vec3 l{f(bx + sb), f(by + F(1.5f)), f(bz + sa)};
  const Vec3 r{f(bx - sb), f(by + F(1.5f)), f(bz - sa)};
  const Vec3 to{f(tx), f(ty + F(1.5f)), f(tz)};
  p.sweep[0] = e.Sweep(l, to, a);
  p.sweep[1] = e.Sweep(r, to, a);
  p.sweepSide = {f(w), 0.0f, f(u)};
}

// 0x1288350 (TargetAction 0x95a9dad3): the WebLineEventManager on the target.
// 0x1289db0: the manager's location for the yank reaction.
void ManagerYank(WebLineFireProc& p, WebLineFireEngine& e) {
  const uint8_t* m = e.Manager(p.manager);
  if (!m) return;
  const bool attach = p.yankType - 0x11u < 3 || p.yankType == 0xd;
  const uint64_t ent = e.Resolve(e.LocEntity(p.manager));
  bool reacted = false;
  if (ent) reacted = e.TargetYankHit(ent, p.yankHit);
  const bool held = e.LocAttached(p.manager) && !reacted;
  if (!(p.flags1 & 0x80) && !e.ManagerSide(p.manager, 0)) {
    if (attach || held) {
      e.LocSetAttached(p.manager, 0);
    } else if (p.subLocation == 0) {
      e.LocSetEntityJoint(p.manager);
    } else {
      e.LocSetJoint(p.manager, p.subLocation);
    }
  }
  if (!e.ManagerSide(p.manager, 1)) e.LocSetAttached(p.manager, 1);
}

void ManagerAttach(WebLineFireProc& p, WebLineFireEngine& e) {
  if (p.flags0 & 0x40) return;
  p.flags0 |= 0x40;
  const uint64_t a = e.Resolve(p.target);
  if (!a) return;
  e.GraphTag(0xd86b4289, 0xfd719b99);
  if (!(p.flags1 & 2)) return;
  e.LocNew(p.target);
  if (e.WamTargetActive(a)) {
    uint32_t move = p.move;
    if (move == 0) e.WebStrikeQuery(a, &move);
    if (e.MoveIsStrike(move)) move = e.FollowMove(move);
    uint32_t sub;
    if (e.SubLocation(a, move, &sub)) p.subLocation = sub;
  }
  p.manager = e.ManagerAdd();
  if (p.flags1 & 0x80) e.LocCopyPoint();
  e.ManagerSetLocation(p.manager);
  ManagerYank(p, e);
  DetachCheck(p, e);
}

// 0x1287ff0 (TargetAction mode 2): the pull clip from the fire clip's line event; the manager is released.
void Pull(WebLineFireProc& p, WebLineFireEngine& e) {
  F t = e.GraphTime();
  float blend = -1.0f;
  bool keep = false;
  F extra = 0.0f;
  if (p.pullClass == 0 && 0.0f > p.pullStart) {
    if (p.phase.value == 0 && !(t >= F(p.lineTime) - F(0.1f))) {
      p.pullEnd = f(t);
      goto request;
    }
    keep = p.flags2 & 1;
    extra = 0.5f;
    p.pullClass = p.anim[2];
    if (e.CurrentClipEntry()) {
      const F d = e.ClassStartTime(p.pullClass);
      if (d > F(0.0f)) blend = f(F(0.25f) / d);
    }
  }
request:
  if (p.pullClass && e.GraphReady() && !e.GraphHas(p.pullClass)) e.GraphRequest(p.pullClass, blend);
  if (!(0.0f > p.pullStart)) {
    t = MaxSS(e.GraphTime(), p.pullStart);
    e.GraphSetTime(f(t));
    e.GraphRate(1.0f);
  }
  const F r = e.ClipRange(0x3bff28c9);
  if (keep && r >= F(0.0f)) {
    t = MaxSS(e.GraphTime(), r);
    e.GraphSetTime(f(t));
    e.GraphRate(1.0f);
  }
  if (0.0f > p.pullEnd) p.pullEnd = r >= F(0.0f) ? f(MaxSS(extra + t, r)) : f(F(e.GraphTime()) + extra);
  e.ReleaseManager(&p.manager);
}



}  // namespace

void WlfInitProcessor(WebLineFireProc& p, WebLineFireEngine& e) {
  e.InitProcessor();
  p.flags0 &= 0x10;
  p.flags1 = uint8_t((p.flags1 & 0xce) | 6);
  p.lineTime = -1.0f;
  p.attachTime = -1.0f;
  p.mode = 0;
  p.lineFrame = 0;
  p.pullTag = 0xb9161f1f;
  p.yankType = 0;
  p.yankHit = 0;
  p.dy = 0.0f;
  p.accelY = 0.0f;
  p.anim[0] = 0x33d6c2ab;
  p.anim[1] = 0x47a89bf8;
  p.anim[2] = 0xcf7556d3;
  p.pullClass = 0;
  p.pullStart = -1.0f;
  p.pullEnd = -1.0f;
  p.subLocation = 0;
  p.sweepSide = {0.0f, 0.0f, 0.0f};
  SetPhase(p, 0, e);
  p.targetPos = {0.0f, 0.0f, 0.0f};
}

void WlfOnEnter(WebLineFireProc& p, const WebLineFireData& d, const WlfGlobals& g, WebLineFireEngine& e) {
  e.StateOnEnter();
  p.target = e.IdOfHandle(d.target);
  p.f134 = d.f2b;
  p.stance = d.stance;
  p.flags0 = uint8_t((((d.flags67 << 2) ^ p.flags0) & 0x10) ^ p.flags0);
  p.dataDir = d.dir;
  p.move = d.f2f;
  uint8_t f1 = uint8_t((((d.flags67 << 3) ^ p.flags1) & 8) ^ p.flags1);
  f1 = uint8_t((((d.flags68 << 5) ^ f1) & 0x20) ^ f1);
  f1 = uint8_t((((d.flags68 << 1) ^ f1) & 4) ^ f1);
  f1 = uint8_t((((d.flags68 << 3) ^ f1) & 0x40) ^ f1);
  p.flags1 = uint8_t(((d.flags68 & 0xf0) << 3) | (f1 & 0x7f));
  p.flags2 = uint8_t((((d.flags68 >> 5) ^ p.flags2) & 1) ^ p.flags2);
  for (int i = 0; i < 3; ++i) p.anim[i] = d.anim[i] ? d.anim[i] : p.anim[i];
  p.stanceKind = StanceKind(d.stance);
  e.MeleeConfig();
  if (e.MoveExists(p.move)) {
    if (const uint32_t v = e.MoveVariety(p.move)) p.anim[0] = v;
    uint8_t f2c;
    if (e.MoveLineFire(p.move, &f2c)) p.flags1 = uint8_t((((f2c << 1) ^ p.flags1) & 2) ^ p.flags1);
  }
  TargetPos(p, e);
  e.ActorFlag80(true);
  if (p.stanceKind != 1) {
    uint8_t* mv = e.Mover();
    uint32_t w;
    std::memcpy(&w, mv + 0x77c, 4);
    w |= 0x100000a0;
    std::memcpy(mv + 0x77c, &w, 4);
    std::memcpy(&w, mv + 0x154, 4);
    w |= 0x10;
    std::memcpy(mv + 0x154, &w, 4);
    e.ActorFocus(true);
  } else {
    e.Cache310();
  }
  if (p.stanceKind == 2) e.Cache140(true);
  std::memcpy(&p.up, e.Mover() + 0x600, 12);
  auto zero = [](float v) { return !(v > 0.0f || v < 0.0f); };
  const Vec3 v0 = zero(d.vel.x) && zero(d.vel.y) && zero(d.vel.z) ? e.MoverVelocity() : d.vel;
  p.vel0 = v0;
  p.vel = p.vel0;
  e.MoverSetF5c8(-2.0f, -30.0f, __builtin_bit_cast(float, 0x41490fdbu));  // 4 pi (.rdata 0x53655e0)
  e.Resolve(p.target);
  const float dur = At<float>(MotionRecord(0, e), 0x68);
  p.duration = d.f63 > 0.0f ? d.f63 : dur;
  if (d.flags68 & 4) {
    const float c = e.ClassDuration(p.anim[0]);
    p.duration = c > 0.0f ? c : p.duration;
  }
  if (const uint64_t a = e.Resolve(p.target)) {
    if (!(p.flags0 & 0x10)) {
      uint32_t h;
      if (e.AwarenessOn(a, &h)) p.awareness = h;
    }
    e.StrikeTarget(a, true);
  }
  StartClip(p, e);
  Plan(p, g, e);
  if (e.MoveExists(p.move)) e.MeleeMoveStart(p.move);
  e.AddEventHandler();
}

void WlfOnExit(WebLineFireProc& p, uint64_t next, WebLineFireEngine& e) {
  e.ProcessorBaseOnExit();
  e.AwarenessOff(p.awareness);
  if (p.move && e.MeleeManager()) e.MeleeMoveEnd();
  e.ActorFlag80(false);
  if (uint8_t* mv = e.Mover()) {
    uint32_t w;
    std::memcpy(&w, mv + 0x77c, 4);
    w &= 0xefffff5f;
    std::memcpy(mv + 0x77c, &w, 4);
    std::memcpy(&w, mv + 0x154, 4);
    w &= 0xffffffef;
    std::memcpy(mv + 0x154, &w, 4);
    e.MoverFacing({0.0f, 1.0f, 0.0f});
  }
  bool yank = !next;
  if (next && !e.NextIs(next, kYankBaseClass) && !e.NextIs(next, kYankStruggleClass) &&
      !e.NextIs(next, kPullReactClass)) {
    e.ReleaseManager(&p.manager);
  } else {
    yank = true;
  }
  if (yank) {
    if (p.phase.value == 0 && e.HasGraph()) e.GraphRate(0.0f);
  }
  if (next && !e.NextIs(next, kStrikeFlightClass)) {
    if (const uint64_t a = e.Resolve(p.target)) e.StrikeTarget(a, false);
  }
  e.Cache140(false);
  e.ActorFocus(false);
  p.sweep[0] = p.sweep[1] = 0xffff;
}

void WlfUpdate(WebLineFireProc& p, float dt, const WlfGlobals& g, WebLineFireEngine& e) {
  Obstacles(p, g, e);
  TargetPos(p, e);
  DetachCheck(p, e);
  LineEvents(p, e);
  Attach(p, e);
  if (p.stanceKind == 1 && e.SlopeHold()) {
    p.flags1 |= 0x10;
  } else {
    p.flags1 &= 0xef;
  }
  Vec3 disp = Motion(p, dt, e);
  Sweeps(p, e);
  e.SlopeSet(disp);
  const Vec3 face = Facing(p, e);
  const F s = F(0.75f) * F(p.duration);
  const F t = e.TimeInState();
  F frac;
  if (Abs(s) > F(1e-4f)) {
    frac = MinSS(MaxSS(t / s, F(0.0f)), F(1.0f));
  } else if (!(t >= F(0.0f))) {
    frac = 0.0f;
  } else if (t > F(0.0f)) {
    frac = 1.0f;
  } else {
    frac = 0.5f;
  }
  const Vec3 up = SlerpDir(p.up, {0.0f, 1.0f, 0.0f}, f(frac));
  if (e.Platform()) p.up = e.PlatformDir(e.HeroPosition(), p.up);
  e.MoverFacing(up);
  Face(p, dt, e);
  if (!(p.flags1 & 0x40)) disp = e.GroundAdjust(up, disp);
  e.Cushion(up, dt, &disp);
  if (p.flags1 & 0x10) disp = {0.0f, 0.0f, 0.0f};
  e.MoverMove(disp, face, (p.flags0 >> 3) & 1);
}

void WlfTargetAction(WebLineFireProc& p, const WlfTargetMsg& m, WebLineFireEngine& e) {
  if (p.mode != 2) {
    if (m.hasTarget) {
      p.target = e.IdOfHandle(m.target);
      if (m.hasF134) p.f134 = m.f134;
      if (m.hasAttach) ManagerAttach(p, e);
    }
    if (m.hasMode) p.mode = m.mode;
    if (p.mode == 2) Pull(p, e);
  }
  e.BaseEvent();
}

void WlfYankReaction(WebLineFireProc& p, const uint32_t* yankHit, const uint32_t* yankType, WebLineFireEngine& e) {
  if (yankHit) p.yankHit = *yankHit;
  if (yankType) p.yankType = *yankType;
  if (yankHit || yankType) ManagerYank(p, e);
  e.BaseEvent();
}

}  // namespace msm2::state
