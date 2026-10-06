// HeroStateTraversalStrikeFlight and its Local (msm2/state_traversal_strike.h), from the disassembly.
#include <cstring>
#include <stdexcept>

#include "msm2/math.h"
#include "msm2/state_traversal_strike.h"

namespace msm2::state {

namespace {

using F = sf;
using E = TraversalStrikeEngine;
float f(F x) { return x.v; }
F Abs(F x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) & 0x7fffffffu); }
F Neg(F x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) ^ 0x80000000u); }
F MaxSS(F a, F b) { return a > b ? a : b; }
F MinSS(F a, F b) { return a < b ? a : b; }
F Sqrt(F x) { return __builtin_sqrtf(x.v); }
F Bits(uint32_t b) { return __builtin_bit_cast(float, b); }

template <class T> T At(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
void Or64(uint8_t* b, size_t off, uint64_t v) { Put<uint64_t>(b, off, At<uint64_t>(b, off) | v); }
void Or32(uint8_t* b, size_t off, uint32_t v) { Put<uint32_t>(b, off, At<uint32_t>(b, off) | v); }
void And32(uint8_t* b, size_t off, uint32_t v) { Put<uint32_t>(b, off, At<uint32_t>(b, off) & v); }

constexpr uint32_t kStartEvent = 0xcd2de58c;       // HeroWebStrikeStartEvent
constexpr uint32_t kTargetEvent = 0xecdb2570;      // HeroWebStrikeTargetEvent
constexpr uint32_t kEndEvent = 0xac7bdab9;         // HeroWebStrikeEndEvent
constexpr uint32_t kWhooshEvent = 0xbbc63759;      // HeroWebStrikeAudioWhooshEvent
constexpr uint32_t kTraversalStart = 0xf0926548;   // HeroTraversalStrikeStartEvent
constexpr uint32_t kStopWebLine = 0x430d2232;      // StopWebLineEvent
constexpr uint32_t kStrikeIntro = 0xc6aa87cb;      // WAMHeroStateType_WebStrikeIntro
constexpr uint32_t kPitchLevel = 0xb10c9f04;
constexpr uint32_t kPitchUp = 0x133657d0, kPitchDiagonalUp = 0x56d6ad9, kPitchFlat = 0x8295fd8,
                   kPitchDiagonalDown = 0xc83684a4, kPitchDown = 0x419c65a7;
constexpr uint32_t kCompPlatform = 0xc22cdf0, kCompStrikePoint = 0xad99bb0, kCompAnchor = 0xb2173d0,
                   kCompReact = 0xadf08f0, kCompMover = 0xc22b320, kCompPush = 0xb6ba0f0,
                   kCompHero1013 = 0xb21c650, kCompHero254 = 0xb215ee0;
constexpr uint32_t kTypeAir = 0xa8b625e1, kTypeSynced = 0x4e24ef8e;  // WAMHeroStateType_Air / _Synced
constexpr uint32_t kJump = 0xd69724b0;
constexpr uint32_t kCompSpace = 0xae97840;  // TargetSpaceChecker
constexpr float kRushVf21 = 2.0f;  // HeroStateWebRushToMelee vf21 0x128fe40 (TSF keeps it)
// vf22 0x128fe50 returns (0, 0, 0): the steer's lead offset.

constexpr Mat4 kIdentity{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

Mat4 XformOr(const uint8_t* x) {
  if (!x) return kIdentity;
  Mat4 m;
  std::memcpy(&m, x, sizeof m);
  return m;
}

void Event(uint8_t* m, uint64_t payload) {
  Put<uint64_t>(m, 0x138, payload);
  Or64(m, 8, 0x200);
  Or64(m, 0x18, 0x200);
}
void Event32(uint8_t* m, uint32_t payload) {
  Put<uint32_t>(m, 0x138, payload);
  Or64(m, 8, 0x200);
  Or64(m, 0x18, 0x200);
}

// 0x1290440: the strike config in HeroMeleeConfig (+0xb70 alt, +0xb08 the move's flag 12, else +0xaa0).
const uint8_t* Config(const WebRushProc& p, E& e) {
  const uint8_t* cfg = e.MeleeConfig();
  if (p.flags0 & 0x20) return cfg + 0xb70;
  const bool ok = e.MoveExists(p.move);
  return cfg + ((ok && ((e.MoveFlags(p.move) >> 12) & 1)) ? 0xb08 : 0xaa0);
}

// 0x12904c0: the lift factor of an offset (how level it is, scaled up with distance).
F Lift(F x, F y, F z) {
  const F ax = Abs(x);
  const F m6 = MaxSS(Abs(z), Abs(y));
  const F m = MaxSS(ax, m6);
  const F X = x / m, Y = y / m, Z = z / m;
  const F s = Sqrt((Y * Y + X * X) + Z * Z);
  const F len = F(0.0f) < m ? s * m : F(0.0f);
  const F t = MinSS(MaxSS((len - F(5.0f)) * F(0.04f), F(0.0f)), F(1.0f)) * F(1.8f) + F(0.2f);
  const F m2 = MaxSS(ax, m6);
  const F ny = m2 > F(0.0f) ? Y / s : F(0.0f);
  const F a = Abs(ny);
  if (!(a >= F(1.0f))) return Sqrt(MaxSS(F(1.0f) - a * a, F(0.0f))) * t;
  return F(0.0f) * t;
}

// 0x12956f0 on a mover's +0x2bc block: its velocity (+0) divided by the period (+0x194) projected on +0x30.
Vec3 Lead(const uint8_t* s) {
  const F w = At<float>(s, 0x194);
  const F inv = w > F(0.0f) ? F(1.0f) / w : F(0.0f);
  const F ny = At<float>(s, 0x34), nz = At<float>(s, 0x38), nx = At<float>(s, 0x30);
  const F q = (nx * nx + ny * ny) + nz * nz;
  const F d = ((F(At<float>(s, 0)) * inv) * nx + (F(At<float>(s, 4)) * inv) * ny) + (inv * F(At<float>(s, 8))) * nz;
  const F k = F(1e-15f) < Abs(q) ? d / q : F(0.0f);
  return {f(nx * k), f(ny * k), f(nz * k)};
}

// 0x12905e0: the strike point now (the TimedTraversalStrikeTarget's, else the target's position plus the offset).
Vec3 TargetPoint(const WebRushProc& p, E& e) {
  Vec3 r = p.aim;
  const uint64_t t = e.ResolveHandle(p.target);
  if (!t) return r;
  if (const uint8_t* c = e.ActorComp(t, kCompStrikePoint)) return e.StrikePoint(c);
  const Vec3 tp = e.ActorPosition(t);
  const F ox = p.offset.x, oz = p.offset.z, oy = p.offset.y;
  const Mat4 M = XformOr(e.ActorXform(t));
  r.x = f((oz * F(M.r[2].x) + ox * F(M.r[0].x)) + (oy * F(M.r[1].x) + F(tp.x)));
  r.y = f((oz * F(M.r[2].y) + ox * F(M.r[0].y)) + (oy * F(M.r[1].y) + F(tp.y)));
  r.z = f((oz * F(M.r[2].z) + ox * F(M.r[0].z)) + (oy * F(M.r[1].z) + F(tp.z)));
  return r;
}

// 0x1290730: the strike clip, by the pitch to the target (or the hero's forward), and the line stop time.
void StartClip(WebRushProc& p, E& e) {
  const uint64_t t = e.ResolveHandle(p.target);
  F dx, dy, dz;
  if (t) {
    const Vec3 tp = e.ActorPosition(t);
    F x = F(tp.x) - F(p.heroStart.x), z = F(tp.z) - F(p.heroStart.z), y = F(tp.y) - F(p.heroStart.y);
    const F m = MaxSS(MaxSS(Abs(z), Abs(y)), Abs(x));
    if (m > F(0.0f)) {
      const F k = F(1.0f) / m;
      y = k * y, z = k * z, x = k * x;
      const F s = Sqrt((y * y + x * x) + z * z);
      const F r = F(1.0f) / s;
      dx = r * x, dz = r * z, dy = r * y;
    } else {
      dx = x, dy = y, dz = z;
    }
  } else if (const uint8_t* xf = e.HeroXform()) {
    const F s = At<float>(xf, 0x78);
    const F k = s > F(0.0f) ? F(1.0f) / s : F(0.0f);
    dx = k * F(At<float>(xf, 0x20)), dy = k * F(At<float>(xf, 0x24)), dz = k * F(At<float>(xf, 0x28));
  } else {
    dx = 0.0f, dy = 0.0f, dz = 1.0f;
  }
  Vec3 d{f(dx), f(dy), f(dz)};
  e.AdjustDir(e.ResolveHandle(p.target), &d, p.move);
  const F m = MaxSS(Abs(F(d.z)), Abs(F(d.x)));
  const F k = F(1.0f) / m;
  const F a = k * F(d.x), b = k * F(d.z);
  const F s = Sqrt(b * b + a * a);
  const F hl = F(0.0f) < m ? s * m : F(0.0f);
  const F ang = F(Atan2(d.y, f(hl))) * F(-57.295776f);
  uint32_t tag;
  if (!(ang >= F(-75.0f))) tag = kPitchUp;
  else if (!(ang >= F(-25.0f))) tag = kPitchDiagonalUp;
  else if (!(ang >= F(25.0f))) tag = kPitchFlat;
  else if (!(ang >= F(75.0f))) tag = kPitchDiagonalDown;
  else tag = kPitchDown;
  e.GraphTag(kPitchLevel, tag);
  if (!e.MoveExists(p.move)) throw std::logic_error("HeroStateWebRushToMelee: the strike move is gone (MSM2 reads +0x98 of null)");
  e.GraphRequest(e.MoveVariety(p.move), -1.0f);
  const F ev = e.ClipEvent(kStopWebLine);
  p.lineStop = f(ev < F(0.0f) ? F(0.2f) : ev);
}

// 0x1290a70: the WebStrikeIntro ranges, or the follow move's sync offset when they are negative.
void Ranges(WebRushProc& p, E& e) {
  if (!e.MoveExists(p.move)) throw std::logic_error("HeroStateWebRushToMelee: the strike move is gone (MSM2 reads +0x90 of null)");
  const uint8_t* w = e.MoveWamData(p.move, kStrikeIntro);
  const uint32_t follow = e.FollowMove(p.move);
  const bool fe = e.MoveExists(follow);
  if (!w) throw std::logic_error("HeroStateWebRushToMelee: the move is no WebStrikeIntro (MSM2 reads +0x30 of null)");
  p.range = At<float>(w, 0x30);
  p.rangeY = At<float>(w, 0x34);
  if (!fe) return;
  Vec3 o;
  if (e.FollowSync(e.MoveVariety(follow), &o) != 2) return;
  const F m = MaxSS(Abs(F(o.x)), Abs(F(o.z)));
  const F k = F(1.0f) / m;
  const F a = k * F(o.z), b = k * F(o.x);
  const F s = Sqrt(a * a + b * b);
  const F hd = F(0.0f) < m ? s * m : F(0.0f);
  const bool neg = F(0.0f) > F(p.range);
  p.syncDist = f(hd);
  if (neg) p.range = f(MinSS(hd, F(2.5f)));
  if (F(0.0f) > F(p.rangeY)) p.rangeY = f(MinSS(Abs(F(o.y)) + F(1.0f), F(1.25f)));
}

// 0x1293f30: the target's platform, strike point / anchor (dt 0: the anchor bone) and its platform flag.
void Track(WebRushProc& p, F dt, E& e) {
  if (p.flags0 & 1) return;
  const uint64_t t = e.ResolveHandle(p.target);
  if (!t) return;
  if (const uint8_t* c = e.ActorComp(t, kCompPlatform)) p.platform = e.PlatformId(c);
  if (const uint8_t* c = e.ActorComp(t, kCompStrikePoint)) {
    p.aim = e.StrikePoint(c);
  } else {
    if (!(dt < F(0.0f) || dt > F(0.0f))) {  // vucomiss; jne
      if (const uint8_t* c = e.ActorComp(t, kCompAnchor)) {
        const uint32_t follow = e.FollowMove(p.move);
        Vec3 o;
        if (e.AnchorBone(c, t, follow, &o)) {
          if (e.AnchorAdds(c)) {
            const Vec3 a = e.AnchorOffset(c);
            o.x = f(F(o.x) + F(a.x));
            o.y = f(MaxSS(F(o.y) + F(a.y), F(0.0f)));
            o.z = f(F(o.z) + F(a.z));
          }
          p.offset = o;
          p.anchor = e.ActorPosition(t);
          const F ox = p.offset.x, oy = p.offset.y, oz = p.offset.z;
          const Mat4 M = XformOr(e.ActorXform(t));
          p.anchor.x = f((oy * F(M.r[1].x) + ox * F(M.r[0].x)) + (oz * F(M.r[2].x) + F(p.anchor.x)));
          p.anchor.y = f((ox * F(M.r[0].y) + oz * F(M.r[2].y)) + (oy * F(M.r[1].y) + F(p.anchor.y)));
          p.anchor.z = f((ox * F(M.r[0].z) + oz * F(M.r[2].z)) + (oy * F(M.r[1].z) + F(p.anchor.z)));
        }
      }
    }
    p.aim = e.ActorPosition(t);
    const F ox = p.offset.x, oz = p.offset.z, oy = p.offset.y;
    const Mat4 M = XformOr(e.ActorXform(t));
    p.aim.x = f((oz * F(M.r[2].x) + ox * F(M.r[0].x)) + (oy * F(M.r[1].x) + F(p.aim.x)));
    p.aim.y = f((ox * F(M.r[0].y) + oz * F(M.r[2].y)) + (oy * F(M.r[1].y) + F(p.aim.y)));
    p.aim.z = f((oz * F(M.r[2].z) + ox * F(M.r[0].z)) + (oy * F(M.r[1].z) + F(p.aim.z)));
  }
  if (e.OnPlatform(t)) p.flags0 |= 1;
}

// 0x1292260: keeps the destination's climb and turns it toward the strike point at a limited rate (dt 0: snaps).
void Steer(WebRushProc& p, F dt, E& e) {
  const bool zero = !(dt < F(0.0f) || dt > F(0.0f));  // vucomiss; jne
  const uint64_t t = e.ResolveHandle(p.target);
  const Vec3 h = e.HeroPosition();
  const F px = p.heroPrev.x, py = p.heroPrev.y, pz = p.heroPrev.z;
  const F mx = F(h.x) - px, mz = F(h.z) - pz;
  const F dx = F(p.dest.x) - px, dyv = F(p.dest.y) - py, dz = F(p.dest.z) - pz;
  const F m11 = MaxSS(Abs(mz), Abs(mx));
  const F k11 = F(1.0f) / m11;
  const F mz1 = k11 * mz, mx1 = k11 * mx;
  const F m4 = MaxSS(Abs(dz), Abs(dx));
  const F k4 = F(1.0f) / m4;
  const F a4 = k4 * dz, b4 = k4 * dx;
  const F s4 = Sqrt(a4 * a4 + b4 * b4);
  const F hd = F(0.0f) < m4 ? s4 * m4 : F(0.0f);
  F dy;
  if (hd > F(0.01f)) {
    const F s = Sqrt(mz1 * mz1 + mx1 * mx1);
    const F mh = F(0.0f) < m11 ? s * m11 : F(0.0f);
    dy = (mh * dyv) / hd;
  } else {
    dy = 0.0f;
  }
  p.heroPrev = h;
  p.heroPrev.y = f(py + dy);
  if (t) {
    const Vec3 h2 = e.HeroPosition();
    F ax = F(p.aim.x) - F(h2.x), ay = F(p.aim.y) - F(h2.y), az = F(p.aim.z) - F(h2.z);
    const F m13 = MaxSS(MaxSS(Abs(az), Abs(ay)), Abs(ax));
    F tl;
    if (m13 > F(0.0f)) {
      const F k = F(1.0f) / m13;
      const F Y = k * ay, Z = k * az, X = k * ax;
      const F s = Sqrt((Y * Y + X * X) + Z * Z);
      const F r = F(1.0f) / s;
      ax = r * X, ay = r * Y, az = r * Z;
      tl = s * m13;
    } else {
      tl = 0.0f;
    }
    const F w = MinSS(MaxSS((tl - F(5.0f)) * Bits(0x3d888889), F(0.0f)), F(1.0f));
    const Vec3 vn = Norm(p.vel);
    const F a3 = w * Bits(0x3f060a92);
    const F dot = (ay * F(vn.y) + ax * F(vn.x)) + az * F(vn.z);
    const F cs = Cos(f(F(1.5707964f) - a3));
    const F ey = F(p.aim.y) - F(p.anchor.y);
    const F ex = F(p.aim.x) - F(p.anchor.x);
    const F ez = F(p.aim.z) - F(p.anchor.z);
    const bool behind = cs > dot;
    bool steer = true;
    if (!zero) {
      if (behind) steer = false;
      else if ((ex * ex + ey * ey) + ez * ez > F(100.0f)) steer = false;
    }
    if (!steer) {
      p.flags0 |= 2;
    } else {
      const F az2 = p.aim.z, ax2 = p.aim.x, ay2 = p.aim.y;
      F qz = az2 - F(h2.z), qx = ax2 - F(h2.x);
      const F m5 = MaxSS(MaxSS(Abs(qz), F(0.0f)), Abs(qx));
      F ql;
      if (m5 > F(0.0f)) {
        const F k = F(1.0f) / m5;
        const F Z = k * qz, X = k * qx;
        const F s = Sqrt(Z * Z + X * X);
        const F r = F(1.0f) / s;
        qx = r * X, qz = r * Z;
        ql = s * m5;
      } else {
        ql = 0.0f;
      }
      const F lim = MinSS(F(0.0f), ql);  // vf22's z
      const F ny = ay2 + F(0.0f);         // vf22's y
      const F nx = ax2 - qx * lim, nz = az2 - qz * lim;
      if (zero) p.dest = {f(nx), f(ny), f(nz)};
      const F qpx = p.heroPrev.x, qpy = p.heroPrev.y, qpz = p.heroPrev.z;
      const F cx = F(p.dest.x) - qpx, cy = F(p.dest.y) - qpy, cz = F(p.dest.z) - qpz;
      const F m0 = MaxSS(MaxSS(Abs(cz), Abs(cy)), Abs(cx));
      Vec3 from;
      if (m0 > F(0.0f)) {
        const F k = F(1.0f) / m0;
        const F Y = k * cy, X = k * cx, Z = k * cz;
        const F s = Sqrt((Y * Y + X * X) + Z * Z);
        const F r = F(1.0f) / s;
        from = {f(r * X), f(r * Y), f(r * Z)};
      } else {
        from = {f(cx), f(cy), f(cz)};
      }
      const F tz = nz - F(p.heroPrev.z), ty = ny - qpy, tx = nx - qpx;
      const F m6 = MaxSS(MaxSS(Abs(tz), Abs(ty)), Abs(tx));
      Vec3 to;
      F tlen;
      if (m6 > F(0.0f)) {
        const F k = F(1.0f) / m6;
        const F Y = k * ty, Z = k * tz, X = k * tx;
        const F s = Sqrt((Y * Y + X * X) + Z * Z);
        const F r = F(1.0f) / s;
        tlen = s * m6;
        to = {f(r * X), f(r * Y), f(r * Z)};
      } else {
        to = {f(tx), f(ty), f(tz)};
        tlen = 0.0f;
      }
      const Quat q = QuatFromTo(from, to);
      const F maxA = F(3.1415927f) - w * F(2.7925267f);
      Vec3 axis;
      float ang;
      QuatToAxisAngle(q, &axis, &ang);
      const F rate = dt > F(0.0f) ? F(ang) / dt : F(0.0f);
      const F lr = MinSS(MaxSS(Neg(maxA), rate), maxA);
      const Quat q2 = AxisAngle(axis, f(lr * dt));
      const Vec3 o = Rotate(from, q2);
      p.dest.x = f(tlen * F(o.x) + F(p.heroPrev.x));
      p.dest.y = f(tlen * F(o.y) + F(p.heroPrev.y));
      p.dest.z = f(tlen * F(o.z) + F(p.heroPrev.z));
    }
  }
  const F vx = F(p.dest.x) - F(p.heroPrev.x), vy = F(p.dest.y) - F(p.heroPrev.y), vz = F(p.dest.z) - F(p.heroPrev.z);
  if (Abs(vx) > F(0.1f) || Abs(vy) > F(0.1f) || Abs(vz) > F(0.1f)) {
    const F wx = p.vel.x, wy = p.vel.y, wz = p.vel.z;
    const F m = MaxSS(MaxSS(Abs(wz), Abs(wy)), Abs(wx));
    const F k = F(1.0f) / m;
    const F X = wx * k, Y = wy * k, Z = wz * k;
    const F s = Sqrt((Y * Y + X * X) + Z * Z);
    const F sp = F(0.0f) < m ? s * m : F(0.0f);
    const F q = (vy * vy + vx * vx) + vz * vz;
    const F r = sp / Sqrt(q);
    const bool small = q < F(1e-15f);
    p.vel = {f(small ? sp : r * vx), f(small ? F(0.0f) : r * vy), f(small ? F(0.0f) : r * vz)};
  }
}

// 0x1290ca0: the flight plan (speeds by distance from the config, duration, the vertical arc) and the
// HeroWebStrikeTargetEvent to the target.
void Plan(WebRushProc& p, E& e) {
  const uint8_t* c = Config(p, e);
  const Vec3 h = e.HeroPosition();
  const F dx = F(p.dest.x) - F(h.x), dy = F(p.dest.y) - F(h.y), dz = F(p.dest.z) - F(h.z);
  const F m = MaxSS(MaxSS(Abs(dz), Abs(dy)), Abs(dx));
  const F k = F(1.0f) / m;
  const F a = k * dy, b = k * dz, cc = k * dx;
  const F s = Sqrt((a * a + cc * cc) + b * b);
  const F dist = F(0.0f) < m ? s * m : F(0.0f);
  const F lo = At<float>(c, 8);
  const F span = F(At<float>(c, 0xc)) - lo;
  F t;
  if (Abs(span) > F(1e-4f)) t = MinSS(MaxSS((dist - lo) / span, F(0.0f)), F(1.0f));
  else if (!(dist >= lo)) t = 0.0f;
  else t = lo < dist ? F(1.0f) : F(0.5f);
  const F s1 = (F(At<float>(c, 0x1c)) - F(At<float>(c, 0x18))) * t + F(At<float>(c, 0x18));
  const F s1c = MaxSS(s1, F(0.1f));
  const F s0 = (F(At<float>(c, 0x14)) - F(At<float>(c, 0x10))) * t + F(At<float>(c, 0x10));
  const F v = MaxSS((dist + dist) / s0 - s1, s1);
  const F avg = (v + s1) * F(0.5f);
  const F q = (dy * dy + dx * dx) + dz * dz;
  const F sq = Sqrt(q);
  const F r = s1c / sq;
  const bool small = q < F(1e-15f);
  const F vy = small ? F(0.0f) : r * dy;
  const F vz = small ? F(0.0f) : r * dz;
  p.vel.x = f(small ? s1c : r * dx);
  p.vel.y = f(vy);
  p.vel.z = f(vz);
  F dur, rise;
  if (avg > F(0.0f)) {
    dur = dist / avg;
    p.duration = f(dur);
    rise = dur > F(0.0f) ? (v - s1) / dur : F(0.0f);
  } else {
    dur = 0.0f;
    p.duration = 0.0f;
    rise = 0.0f;
  }
  const F q4 = dur * F(0.4f);
  p.f170 = f(q4);
  p.f174 = f(q4);
  p.rise = f(rise);
  p.speed = f(dur);
  const F two = kRushVf21;
  const F f170 = p.f170;
  const F sq170 = f170 * f170;
  const F inv = F(1.0f) / sq170;
  const F lift = Lift(dx, dy, dz);
  const F a5 = MinSS(lift, two) * F(-2.0f);
  const F b4 = (F(1e-10f) < Abs(sq170) ? inv : F(0.0f)) * a5;
  const F d0 = (dur * dur) * F(0.36f);
  const F id0 = F(1.0f) / d0;
  const F c1 = (F(1e-10f) < Abs(d0) ? id0 : F(0.0f)) * a5;
  p.f178 = f(Neg(f170 * b4));
  p.f17c = f(b4);
  p.f180 = f(c1);
  const uint32_t id = e.IdOfHandle(p.target);
  uint8_t* msg = e.TargetEvent(kTargetEvent, id);
  Event32(msg, __builtin_bit_cast(uint32_t, p.duration));
  e.EventVec(msg + 0x140, {f(dx), f(dy), f(dz)});
}

// HeroStateWebRushToMelee vf20 0x128fd80: the clip rate that lands its end on the arrival time.
void Rate(WebRushProc& p, F dt, E& e) {
  F arr = p.arrive;
  if (!(arr > F(0.0f))) arr = MaxSS(F(p.duration) - F(0.2f), F(0.0f));
  const F tis = e.TimeInState();
  const F rem = arr - (tis + dt);
  const F dur = e.GraphDuration();
  const F gt = e.GraphTime();
  e.GraphRate(f(MinSS(MaxSS((dur - gt) / MaxSS(MaxSS(rem, F(0.0f)), F(0.01f)), F(0.01f)), F(3.0f))));
}

// HeroStateTraversalStrikeFlight vf20 0x13c3960.
void Vf20(WebRushProc& p, F dt, E& e) {
  if (F(e.TimeInState()) >= F(0.3f)) Rate(p, dt, e);
}

// 0x12943b0: the time the hero reaches the strike range (a quadratic over the speed and the arc), then vf20.
void Arrive(WebRushProc& p, F dtArg, E& e, bool rush) {
  const Vec3 h = e.HeroPosition();
  const F dx = F(p.dest.x) - F(h.x), dy = F(p.dest.y) - F(h.y), dz = F(p.dest.z) - F(h.z);
  const F az = Abs(dz), ax = Abs(dx);
  const F m = MaxSS(MaxSS(Abs(dy), az), ax);
  F dist, nx, ny, nz;
  if (m > F(0.0f)) {
    const F k = F(1.0f) / m;
    const F Y = k * dy, Z = k * dz, X = k * dx;
    const F s = Sqrt((Y * Y + X * X) + Z * Z);
    const F r = F(1.0f) / s;
    dist = s * m;
    nx = X * r, ny = Y * r, nz = Z * r;
  } else {
    dist = 0.0f;
    nx = dx, ny = dy, nz = dz;
  }
  const F tY = (ny < F(0.0f) || ny > F(0.0f)) ? F(p.rangeY) / Abs(ny) : F(1e30f);  // vucomiss; je
  const F m2 = MaxSS(MaxSS(az, F(0.0f)), ax);
  F hx = dx, hz = dz;
  if (m2 > F(0.0f)) {
    const F k = F(1.0f) / m2;
    const F Z = dz * k, X = dx * k;
    const F s = Sqrt(Z * Z + X * X);
    const F r = F(1.0f) / s;
    hx = r * X, hz = r * Z;
  }
  const F dot = ((F(0.0f) * ny) + hx * nx) + hz * nz;
  const F tH = (dot < F(0.0f) || dot > F(0.0f)) ? F(p.range) / Abs(dot) : F(1e30f);
  const F a = F(0.5f) * F(p.rise);
  const F wx = p.vel.x, wy = p.vel.y, wz = p.vel.z;
  const F m3 = MaxSS(MaxSS(Abs(wz), Abs(wy)), Abs(wx));
  const F k3 = F(1.0f) / m3;
  const F X3 = wx * k3, Y3 = wy * k3, Z3 = wz * k3;
  const F s3 = Sqrt((Y3 * Y3 + X3 * X3) + Z3 * Z3);
  const F b = F(0.0f) < m3 ? s3 * m3 : F(0.0f);
  const F c = Neg(MaxSS(dist - MinSS(tH, tY), F(0.0f)));
  const F kMax = Bits(0x7f7fffff);
  F t;
  F r1, r2;
  bool roots = true;
  if (!(a < F(0.0f) || a > F(0.0f))) {  // vucomiss; jne
    if (!(b < F(0.0f) || b > F(0.0f))) {
      t = kMax, roots = false;
    } else {
      r2 = (F(-1.0f) / b) * c;
      r1 = r2;
    }
  } else {
    const F disc = b * b - (a * F(4.0f)) * c;
    if (!(disc >= F(0.0f))) {
      t = kMax, roots = false;
    } else if (!(disc < F(0.0f) || disc > F(0.0f))) {
      r2 = (b * F(-0.5f)) / a;
      r1 = r2;
    } else {
      const F sq = Sqrt(MaxSS(disc, F(0.0f)));
      const F qq = !(b >= F(0.0f)) ? (b - sq) * F(-0.5f) : b * F(-0.5f) - sq * F(0.5f);
      r1 = qq / a;
      r2 = c / qq;
    }
  }
  if (roots) t = (!(r1 >= F(0.0f)) || !(r2 >= F(0.0f))) ? MaxSS(r2, r1) : MinSS(r2, r1);
  if (t >= F(0.0f) && !(t >= F(5.0f))) {
    const F dur = p.duration;
    const F tis = e.TimeInState();
    p.arrive = f(MinSS(MaxSS(tis + t, F(0.0f)), dur));
  }
  if (rush) Rate(p, dtArg, e);  // HeroStateWebRushToMelee vf20 0x128fd80
  else Vf20(p, dtArg, e);
}

// 0x12912e0: the 12 initial side sweeps along the flight, once.
void Sweeps(WebRushProc& p, E& e) {
  if (p.flags0 & 0x40) return;
  p.flags0 |= 0x40;
  e.SweepFilterHero();
  if (const uint64_t t = e.ResolveHandle(p.target)) e.SweepFilterTarget(t);
  const Vec3 h = e.HeroPosition();
  F dz = F(p.dest.z) - F(h.z), dx = F(p.dest.x) - F(h.x);
  const F m = MaxSS(Abs(dx), MaxSS(Abs(dz), F(0.0f)));
  if (m > F(0.0f)) {
    const F k = F(1.0f) / m;
    const F Z = k * dz, X = k * dx;
    const F s = Sqrt(X * X + Z * Z);
    const F r = F(1.0f) / s;
    dz = Z * r, dx = X * r;
  }
  const F oz = dz * F(0.3f), ox = dx * F(0.3f);
  const Vec3 from{f(F(h.x) + ox), f(F(0.4f) + F(h.y)), f(F(h.z) + oz)};
  const Vec3 to{f(F(p.dest.x) - ox), f(F(0.4f) + F(p.dest.y)), f(F(p.dest.z) - oz)};
  const F step = (F(kRushVf21) + F(1.5f)) * F(0.083333336f);
  for (uint32_t i = 0; i < 12; ++i) {
    WebRushSweep& s = p.sweeps[i];
    s.done = 0;
    s.from = from;
    const F d = F(float(i)) * step;
    s.from.y = f(d + F(s.from.y));
    s.to = to;
    s.to.y = f(d + F(s.to.y));
    s.fwd = e.IssueSweep(s.from, s.to, 0.3f, 0);
    s.back = e.IssueSweep(s.to, s.from, 0.3f, 0);
  }
  e.SweepFilterEnd();
}

// HeroStateWebRushToMelee vf11 0x128f2f0.
void RushOnEnter(WebRushProc& p, const WebRushData& d, E& e, bool rush) {
  e.StateOnEnter();
  p.move = At<uint32_t>(d.bytes, 0x2b);
  p.target = At<uint64_t>(d.bytes, 0x23);
  p.flags0 = uint8_t(((uint8_t(d.bytes[0x30] << 5) ^ p.flags0) & 0x20) ^ p.flags0);
  const uint64_t t = e.ResolveHandle(p.target);
  const uint8_t f0 = p.flags0 & 0x3f;
  p.flags0 = f0;
  p.f184[0] = p.f184[1] = p.f184[2] = 0.0f;
  p.stuck = 0.0f;
  p.speed = 0.0f;
  p.range = p.rangeY = p.syncDist = p.arrive = -1.0f;
  p.h1ac = 0;
  p.lineStop = 0.0f;
  p.h1a8 = 0;
  p.flags0 = f0 & 0xe0;
  p.flags1 &= 0xc0;
  p.heroStart = e.HeroPosition();
  p.heroPrev = e.HeroPosition();
  p.aim = t ? e.ActorPosition(t) : e.HeroPosition();
  p.dest = t ? e.ActorPosition(t) : e.HeroPosition();
  p.anchor = t ? e.ActorPosition(t) : e.HeroPosition();
  p.offset = {0, 0, 0};
  e.Combat228Start(e.IdOfHandle(p.target), e.Base1c());
  const bool mv = e.MoveExists(p.move);
  if (mv && ((e.MoveFlags(p.move) >> 13) & 1)) {
    Event(e.HeroEvent(kStartEvent), p.target);
    if (t) {
      Event(e.TargetEvent(kStartEvent, e.ActorId(t)), p.target);
      if (const uint8_t* comp = e.ActorComp(t, kCompReact)) {
        e.StrikeDamage(comp, p.move, e.ActorId(t));
        const Vec3 h1 = e.HeroPosition();
        const Vec3 tp1 = e.ActorPosition(t);
        const F dz = F(tp1.z) - F(h1.z), dx = F(tp1.x) - F(h1.x);
        const Vec3 h2 = e.HeroPosition();
        const Vec3 tp2 = e.ActorPosition(t);
        const Vec3 n = Norm({f(F(tp2.x) - F(h2.x)), f(F(tp2.y) - F(h2.y)), f(F(tp2.z) - F(h2.z))});
        const Vec3 nn{f(Neg(n.x)), f(Neg(n.y)), f(Neg(n.z))};
        if (uint8_t* imp = e.StrikeImpulse(e.ActorId(t), nn)) {
          const F m = MaxSS(Abs(dx), Abs(dz));
          const F k = F(1.0f) / m;
          const F a = dz * k, b = dx * k;
          const F s = Sqrt(b * b + a * a);
          const F hd = F(0.0f) < m ? m * s : F(0.0f);
          Put<float>(imp, 0x158, Ramp(f(hd), 1.0f, 30.0f));
          Or32(imp, 0x160, 0x40000000);
          Or64(imp, 8, 0xa0000);
          Or64(imp, 0x18, 0xa0000);
        }
        e.StrikeDamageEnd();
      }
    }
  }
  e.Cache1f0Flag(0x20);
  e.Cache2e8Begin(&p.h1ac, &p.h1a8);
  e.Cache230(4);
  Or32(e.Mover(), 0x77c, 0xa0);
  e.ActorSet3520520(2.01f);
  if (const uint8_t* c = e.HeroComp(kCompHero1013)) e.Comp1013280(c);
  e.Cache160(1);
  p.lockHandle = e.CacheA8Lock(0x2000);
  e.SetProcFlags(0x10);
  StartClip(p, e);
  Ranges(p, e);
  Track(p, 0.0f, e);
  Steer(p, 0.0f, e);
  Plan(p, e);
  Arrive(p, 0.0f, e, rush);
  if (mv) e.MeleeMoveStart(p.move);
}

// HeroStateWebRushToMelee vf13 0x128fa30.
void RushOnExit(WebRushProc& p, E& e) {
  e.ProcessorBaseOnExit();
  const uint64_t t = e.ResolveHandle(p.target);
  Event(e.HeroEvent(kEndEvent), p.target);
  if (t) {
    Event(e.TargetEvent(kEndEvent, e.ActorId(t)), p.target);
    if (const uint8_t* comp = e.ActorComp(t, kCompReact)) e.StrikeEnd(comp, p.move);
  }
  e.CacheF0End();
  if (uint8_t* mv = e.Mover()) {
    And32(mv, 0x77c, 0xefffff5f);
    e.Actor351fd90();
  }
  e.ActorFbb030(0x20);
  if (e.Cache160Exists()) e.Cache160(0);
  if (e.Cache2e8()) {
    e.Cache2e8End(&p.h1ac);
    e.Cache2e8End(&p.h1a8);
  }
  if (p.lockHandle && e.CacheA8()) e.CacheA8Unlock(p.lockHandle);
  if (p.move && e.MeleeManager()) e.MeleeMoveEnd();
  if (e.Cache1f0()) {
    const Vec3 h = e.HeroPosition();
    const F dx = F(h.x) - F(p.heroStart.x), dy = F(h.y) - F(p.heroStart.y), dz = F(h.z) - F(p.heroStart.z);
    e.Cache1f0Dist(f(Sqrt((dy * dy + dx * dx) + dz * dz)));
  }
  e.Combat228End();
}

// HeroStateWebRushToMelee 0x1292ae0 (batch B per instance).
void RushBatchB(WebRushProc& p, F dt, E& e) {
  if (const uint64_t t = e.ResolveHandle(p.target)) {
    if (!(p.flags0 & 1)) {
      if (const uint8_t* c = e.ActorComp(t, kCompPlatform)) {
        p.anchor = e.PlatformPoint(c, p.anchor);
        p.aim = e.PlatformPoint(c, p.aim);
        p.dest = e.PlatformPoint(c, p.dest);
      }
    } else if (uint8_t* o = e.Handle(p.platform)) {
      p.anchor = e.HandlePoint(o, p.anchor);
      p.aim = e.HandlePoint(o, p.aim);
      p.dest = e.HandlePoint(o, p.dest);
    }
  }
  if (const uint8_t* pl = e.HeroPlatform()) {
    p.heroStart = e.PlatformPoint(pl, p.heroStart);
    p.vel = e.PlatformVector(pl, e.HeroPosition(), p.vel);
    p.heroPrev = e.PlatformPoint(pl, p.heroPrev);
  }
  Track(p, dt, e);
  const uint8_t* mv = e.Mover();
  if (mv[0x1a8] == 0) {
    p.stuck = 0.0f;
    p.flags0 &= 0xf7;
  } else {
    const F vx = At<float>(mv, 0x2bc), vy = At<float>(mv, 0x2c0), vz = At<float>(mv, 0x2c4);
    const F m = MaxSS(Abs(vx), MaxSS(Abs(vz), Abs(vy)));
    F len, nx, ny, nz;
    if (m > F(0.0f)) {
      const F k = F(1.0f) / m;
      const F Z = vz * k, Y = vy * k, X = k * vx;
      const F s = Sqrt((X * X + Y * Y) + Z * Z);
      len = s * m;
      const F r = F(1.0f) / s;
      nz = Z * r, ny = Y * r, nx = X * r;
    } else {
      len = 0.0f;
      nx = vx, ny = vy, nz = vz;
    }
    const F ex = (F(At<float>(mv, 0x2d4)) - F(At<float>(mv, 0x3c4))) - F(At<float>(mv, 0x304));
    const F ey = (F(At<float>(mv, 0x2d8)) - F(At<float>(mv, 0x3c8))) - F(At<float>(mv, 0x308));
    const F ez = (F(At<float>(mv, 0x2dc)) - F(At<float>(mv, 0x3cc))) - F(At<float>(mv, 0x30c));
    const F dot = (ny * ey + nx * ex) + nz * ez;
    if (len > F(1e-4f) && !(dot / len > F(0.25f))) p.stuck = f(dt + F(p.stuck));
    if (!(F(0.06f) >= F(p.stuck))) p.flags0 |= 8;
  }
  Sweeps(p, e);
  if (p.flags0 & 0x80) {
    p.flags1 |= 1;
    e.SweepFilterHero();
    if (const uint64_t t = e.ResolveHandle(p.target)) e.SweepFilterTarget(t);
    const Vec3 h = e.HeroPosition();
    const Vec3 a{h.x, f(F(0.7f) + F(h.y)), h.z};
    const Vec3 b{p.dest.x, f(F(0.7f) + F(p.dest.y)), p.dest.z};
    const Vec3 h2 = e.HeroPosition();
    const Vec3 c{h2.x, f(F(h2.y) + F(0.8f)), h2.z};
    p.descentA = e.IssueSweep(a, b, 0.2f, 1);
    p.descentB = e.IssueSweep(b, c, 0.2f, 1);
    e.SweepFilterEnd();
  }
  if (F(e.TimeInPhase()) > F(p.lineStop)) {
    e.Cache2e8End(&p.h1ac);
    e.Cache2e8End(&p.h1a8);
    p.lineStop = 1e30f;
  }
  if (!(p.flags1 & 0x20)) {
    if (const uint8_t* c = Config(p, e)) {
      const F tis = e.TimeInState();
      if (!(F(p.duration) - tis > F(At<float>(c, 0x60)))) {
        Event32(e.HeroEvent(kWhooshEvent), __builtin_bit_cast(uint32_t, p.speed));
        p.flags1 |= 0x20;
      }
    }
  }
}

// The flight-time quadratic the rush code inlines: the time t >= 0 at which (a t^2 + b t + c) reaches 0, the smaller
// root when both are not negative, else the larger; FLT_MAX without a root. NaN coefficients take the zero branches
// (vucomiss; jne).
F Solve(F a, F b, F c) {
  const F kMax = Bits(0x7f7fffff);
  F rA, rB;
  if (!(a < F(0.0f) || a > F(0.0f))) {
    if (!(b < F(0.0f) || b > F(0.0f))) return kMax;
    rB = (F(-1.0f) / b) * c;
    rA = rB;
  } else {
    const F disc = b * b - (a * F(4.0f)) * c;
    if (!(disc >= F(0.0f))) return kMax;
    if (!(disc < F(0.0f) || disc > F(0.0f))) {
      rB = (b * F(-0.5f)) / a;
      rA = rB;
    } else {
      const F sq = Sqrt(MaxSS(disc, F(0.0f)));
      const F q = !(b >= F(0.0f)) ? (b - sq) * F(-0.5f) : b * F(-0.5f) - sq * F(0.5f);
      rA = q / a;
      rB = c / q;
    }
  }
  return (rA >= F(0.0f) && rB >= F(0.0f)) ? MinSS(rB, rA) : MaxSS(rB, rA);
}

// 0x1291670: once the 12 side sweeps are back, the widest free band of them sets the vault: the lift the hero
// climbs (+0x170 the climb's end, +0x174 the descent's start, +0x17c / +0x180 the two accelerations, +0x178 the
// climb speed).
void SideResults(WebRushProc& p, E& e) {
  if (!(p.flags0 & 0x40) || (p.flags0 & 0x80)) return;
  p.flags0 |= 0x80;
  int32_t gapStart = 0, gapEnd = 12, bestStart = -1, bestEnd = -1;
  bool prevHit = true;
  for (int32_t i = 0; i < 12; ++i) {
    WebRushSweep& w = p.sweeps[i];
    uint8_t* sb = reinterpret_cast<uint8_t*>(&w);
    if (const uint8_t* r = e.CollResult(&w.fwd); r && At<uint16_t>(r, 0xa) > 0) {
      sb[0x30] = 1;
      Put<Vec3>(sb, 0x18, e.CollHitPosition(r));
    }
    if (const uint8_t* r = e.CollResult(&w.back); r && At<uint16_t>(r, 0xa) > 0) {
      sb[0x31] = 1;
      Put<Vec3>(sb, 0x24, e.CollHitPosition(r));
    }
    bool check;
    if (!sb[0x30] && !sb[0x31]) {
      if (prevHit) gapStart = i;
      gapEnd = i;
      prevHit = false;
      check = true;
    } else {
      prevHit = true;
      check = i == 11;
    }
    if (check && !(bestStart >= 0 && gapEnd - gapStart < bestEnd - bestStart)) {
      bestStart = gapStart;
      bestEnd = gapEnd;
    }
  }
  const Vec3 h = e.HeroPosition();
  const F dx = F(p.dest.x) - F(h.x), dy = F(p.dest.y) - F(h.y), dz = F(p.dest.z) - F(h.z);
  const F ax = Abs(dx), az = Abs(dz);
  const F m4 = MaxSS(ax, az);
  const F k4 = F(1.0f) / m4;
  const F Z4 = k4 * dz, X4 = k4 * dx;
  const F hs = Sqrt(Z4 * Z4 + X4 * X4);
  const F hd = F(0.0f) < m4 ? hs * m4 : F(0.0f);
  const F m3 = MaxSS(MaxSS(Abs(dy), az), ax);
  const F k3 = F(1.0f) / m3;
  const F X3 = k3 * dx, Y3 = k3 * dy, Z3 = k3 * dz;
  const F s3 = Sqrt((Y3 * Y3 + X3 * X3) + Z3 * Z3);
  const F dist = F(0.0f) < m3 ? s3 * m3 : F(0.0f);
  const F v = kRushVf21;
  const F h13 = v + F(1.5f);
  const F lift = Lift(dx, dy, dz);
  const F k12 = Bits(0x3daaaaab);  // 1/12
  const F lowH = (F(float(bestStart)) * h13) * k12;
  const F lo5 = MinSS(lift, v);
  const F highH = bestEnd == 12 ? F(1e30f) : (F(float(bestEnd)) * h13) * k12;
  const F lift14 = MaxSS(MinSS(MaxSS(highH - F(1.5f), lowH), lo5), MinSS(lowH + F(0.2f), highH));
  F lo = 0.4f, hi = 0.4f;
  for (int32_t k = 0; k < bestStart; ++k) {
    const uint8_t* sb = reinterpret_cast<const uint8_t*>(&p.sweeps[k]);
    const F n = F(float(k + 1));
    if (sb[0x30]) {
      const F qx = F(At<float>(sb, 0x18)) - F(h.x), qz = F(At<float>(sb, 0x20)) - F(h.z);
      const F m = MaxSS(Abs(qz), Abs(qx));
      const F kk = F(1.0f) / m;
      const F Z = qz * kk, X = qx * kk;
      const F s = Sqrt(Z * Z + X * X);
      const F d = F(0.0f) < m ? s * m : F(0.0f);
      const F fr = MinSS(MaxSS(d / hd, F(0.0f)), F(1.0f));
      if (!(fr >= F(0.4f))) lo = MinSS(MaxSS((fr * lift14) / ((n * k12) * h13), F(0.0f)), lo);
    }
    if (sb[0x31]) {
      const F qx = F(At<float>(sb, 0x24)) - F(h.x), qz = F(At<float>(sb, 0x2c)) - F(h.z);
      const F m = MaxSS(Abs(qx), Abs(qz));
      const F kk = F(1.0f) / m;
      const F Z = qz * kk, X = qx * kk;
      const F s = Sqrt(Z * Z + X * X);
      const F d = F(0.0f) < m ? s * m : F(0.0f);
      const F fr = MinSS(MaxSS(d / hd, F(0.0f)), F(1.0f));
      if (fr > F(0.4f)) hi = MaxSS(MinSS(MaxSS(F(1.0f) - ((F(1.0f) - fr) * lift14) / ((n * k12) * h13), hi), F(1.0f)), hi);
    }
  }
  const F vx = p.vel.x, vy = p.vel.y, vz = p.vel.z;
  const F a = F(0.5f) * F(p.rise);
  const F mv = MaxSS(MaxSS(Abs(vz), Abs(vy)), Abs(vx));
  const F kv = F(1.0f) / mv;
  const F X = vx * kv, Y = vy * kv, Z = vz * kv;
  const F sv = Sqrt((Y * Y + X * X) + Z * Z);
  const F b = F(0.0f) < mv ? sv * mv : F(0.0f);
  const F t1 = Solve(a, b, Neg(lo * dist));
  const F t2 = Solve(a, b, Neg(hi * dist));
  const F f170 = MaxSS(t1, F(0.1f));
  p.f174 = f(MaxSS(f170, t2));
  p.f170 = f(f170);
  const F tis = e.TimeInState();
  const F f188 = p.f184[1];
  const F rem = MaxSS(f170 - tis, F(0.0f));
  const F rem2 = F(p.duration) - F(p.f174);
  const F up = MaxSS(lift14 - f188, F(0.0f));
  const F top = f188 + up;
  const F a1 = rem > F(1e-4f) ? (up * F(-2.0f)) / (rem * rem) : F(0.0f);
  p.f17c = f(a1);
  p.f180 = f(rem2 > F(1e-4f) ? (top * F(-2.0f)) / (rem2 * rem2) : F(0.0f));
  p.f178 = f(Neg(a1 * rem));
}

// 0x1291e60: the remaining flight time from the speed, the acceleration and the distance left; a new arrival
// (duration, descent, vertical acceleration capped at 400) when it changed, then the arrival time 0x12943b0.
void Replan(WebRushProc& p, F dt, E& e, bool rush) {
  const Vec3 h = e.HeroPosition();
  const F vx = p.vel.x, vy = p.vel.y, vz = p.vel.z;
  const F a = F(p.rise) * F(0.5f);
  const F mv = MaxSS(MaxSS(Abs(vz), Abs(vy)), Abs(vx));
  const F kv = F(1.0f) / mv;
  const F X = vx * kv, Y = vy * kv, Z = vz * kv;
  const F sv = Sqrt((Y * Y + X * X) + Z * Z);
  const F b = F(0.0f) < mv ? sv * mv : F(0.0f);
  const F dy = F(p.dest.y) - F(p.heroPrev.y), dx = F(p.dest.x) - F(p.heroPrev.x), dz = F(p.dest.z) - F(p.heroPrev.z);
  const F m = MaxSS(MaxSS(Abs(dz), Abs(dy)), Abs(dx));
  const F k = F(1.0f) / m;
  const F Y2 = k * dy, Z2 = k * dz, X2 = k * dx;
  const F s2 = Sqrt((Y2 * Y2 + X2 * X2) + Z2 * Z2);
  const F dist = F(0.0f) < m ? s2 * m : F(0.0f);
  const F t = Solve(a, b, Neg(dist));
  const F tis = e.TimeInState();
  const F q4 = p.f174;
  const F left = q4 - tis;
  bool plan = false;
  if (left > F(0.0f)) {
    if (t > F(0.0f)) {
      const F x3 = left - F(e.G99e8088());
      const F x2 = t - (F(p.duration) - q4);
      if (x3 >= x2) plan = true;
    }
    if (!plan) {
      if (!(tis >= F(p.f170))) return;
      if (!(p.flags1 & 2)) return;
    }
  }
  if (!plan && t > F(0.0f)) plan = true;
  if (plan && !(t >= F(5.0f))) {
    const F tis2 = e.TimeInState();
    F dyh = F(p.heroPrev.y) - F(h.y);
    p.duration = f(tis2 + t);
    const F g = e.FrameRate();
    const F lim = e.G99e808c();
    const F step = MaxSS(MaxSS(F(1.0f) / g, dt), t);
    if (Abs(dyh / step) > lim) dyh = (F(0.0f) <= dyh ? step : Neg(step)) * lim;
    F q = MinSS(F(p.f174), tis);
    p.f174 = f(q);
    if (!(p.flags1 & 2) || (p.flags1 & 8)) {
      q = MaxSS(F(p.duration) - F(0.033f), q);
      p.f174 = f(q);
    }
    p.f170 = f(MinSS(F(p.f170), q));
    const F e1 = dyh - step * F(p.f178);
    p.f180 = f(MinSS(MaxSS((e1 + e1) / (step * step), F(-400.0f)), F(400.0f)));
    Arrive(p, dt, e, rush);
    return;
  }
  if (Abs(t) > F(1e-4f)) return;
  p.duration = f(MinSS(F(p.duration), e.TimeInState()));
  Arrive(p, dt, e, rush);
}

// 0x1293170: the rush's motion: the speed ramp, the vault's vertical speed, the step clipped to the destination,
// the landing, the target platform's drift, MoverStandard_Move.
void Move(WebRushProc& p, F dt, E& e) {
  uint8_t* mv = e.Mover();
  const F tis = e.TimeInState();
  if (tis >= F(p.f174)) Or32(mv, 0x77c, 0x10000000);
  if (tis > F(p.speed)) p.rise = 0.0f;
  if (tis > F(p.duration) && (p.flags0 & 0x10)) p.f17c = 0.0f, p.f180 = 0.0f;
  const F vy = p.vel.y, vz = p.vel.z, vx = p.vel.x;
  const F up0 = vy + F(p.f178);
  const F m = MaxSS(MaxSS(Abs(vz), Abs(vy)), Abs(vx));
  const F k = F(1.0f) / m;
  const F Y = vy * k, Z = vz * k, X = vx * k;
  const F s = Sqrt((Y * Y + X * X) + Z * Z);
  const F sp = F(0.0f) < m ? s * m : F(0.0f);
  const F ns = sp + dt * F(p.rise);
  const F q = (vy * vy + vx * vx) + vz * vz;
  const F r = ns / Sqrt(q);
  const bool small = q < F(1e-15f);
  const F nvy = small ? F(0.0f) : vy * r, nvz = small ? F(0.0f) : vz * r, nvx = small ? ns : vx * r;
  p.vel = {f(nvx), f(nvy), f(nvz)};
  F up;
  if (!(tis >= F(p.f170))) {
    up = dt * F(p.f17c) + F(p.f178);
    p.f178 = f(up);
  } else if (tis >= F(p.f174)) {
    up = dt * F(p.f180) + F(p.f178);
    p.flags0 |= 0x10;
    p.f178 = f(up);
  } else {
    p.f178 = 0.0f;
    up = 0.0f;
  }
  const F hx = (vx + nvx) * F(0.5f), hz = (vz + nvz) * F(0.5f);
  const F hy = ((up + nvy) + up0) * F(0.5f);
  Vec3 d{f(hx * dt), f(hy * dt), f(hz * dt)};
  Vec3 face{0.0f, 0.0f, 0.0f};
  const F mf = MaxSS(MaxSS(Abs(hz), F(0.0f)), Abs(hx));
  if (mf > F(0.0f)) {
    const F kf = F(1.0f) / mf;
    const F Zf = kf * hz, Xf = kf * hx;
    const F sf2 = Sqrt(Zf * Zf + Xf * Xf);
    const F rf = F(1.0f) / sf2;
    face.x = f(rf * Xf), face.z = f(rf * Zf);
  } else {
    face.x = f(hx), face.z = f(hz);
  }
  bool clipped = false;
  const Vec3 h = e.HeroPosition();
  const F rz = F(p.dest.z) - F(h.z), rx = F(p.dest.x) - F(h.x);
  const F mr = MaxSS(MaxSS(Abs(rz), F(0.0f)), Abs(rx));
  F rem = 0.0f;
  if (mr > F(0.0f)) {
    const F kr = F(1.0f) / mr;
    const F Xr = kr * rx, Zr = kr * rz;
    rem = Sqrt(Zr * Zr + Xr * Xr) * mr;
  }
  const F sx = d.x, sz = d.z;
  const F ms = MaxSS(Abs(sz), Abs(sx));
  const F ks = F(1.0f) / ms;
  const F Xs = ks * sx, Zs = sz * ks;
  const F ss = Sqrt(Zs * Zs + Xs * Xs);
  const F step = F(0.0f) < ms ? ss * ms : F(0.0f);
  if (step >= rem) {
    if (!(rx < F(0.0f) || rx > F(0.0f)) && !(rz < F(0.0f) || rz > F(0.0f))) {
      d.x = 0.0f, d.z = 0.0f;
    } else {
      const F qq = rz * rz + rx * rx;
      const F rr = rem / Sqrt(qq);
      const bool sm = qq < F(1e-15f);
      d.x = f(sm ? rem : rr * rx);
      d.z = f(sm ? F(0.0f) : rr * rz);
    }
    clipped = true;
  }
  if (tis >= F(p.f174)) {
    const Vec3 h2 = e.HeroPosition();
    F dyv = d.y;
    const F rise = F(p.dest.y) - F(h2.y);
    bool hit = false, low = false;
    if (!(rise >= F(0.0f))) low = true;
    else if (dyv >= rise) dyv = MinSS(rise, F(0.0f)), hit = true;
    else if (!(rise > F(0.0f))) low = true;
    if (low && !(dyv > rise)) dyv = MaxSS(rise, F(0.0f)), hit = true;
    if (hit) {
      d.y = f(dyv);
      p.f178 = 0.0f;
      if (clipped) p.flags0 |= 4;
    }
  }
  p.f184[0] = f(F(d.x) + F(p.f184[0]));
  p.f184[1] = f(F(d.y) + F(p.f184[1]));
  p.f184[2] = f(F(d.z) + F(p.f184[2]));
  uint8_t* plat = e.Handle(p.platform);
  if (e.MoverPlatform() != plat) {
    const Vec3 o = e.MoverVf78();
    const Vec3 rp = plat ? e.PlatformPointVf68(plat, p.dest) : Vec3{0.0f, 0.0f, 0.0f};
    const F ex = F(rp.x) - F(o.x), ey = F(rp.y) - F(o.y), ez = F(rp.z) - F(o.z);
    const F w = MinSS(MaxSS(F(e.TimeInState()) * F(4.0f), F(0.0f)), F(1.0f));
    d.x = f((w * ex) * dt + F(d.x));
    d.y = f((w * ey) * dt + F(d.y));
    d.z = f((ez * w) * dt + F(d.z));
  }
  e.MoverMove(d, face);
}

// 0x12939e0: the hit's warning to the target (the hero's TargetSpaceChecker and [cache+0xf0]): flags1 bit 4 the
// target is out of the follow move's sync reach, bit 3 out of its far reach (not for an air follow move).
void Telegraph(WebRushProc& p, E& e) {
  const uint64_t t = e.ResolveHandle(p.target);
  const uint8_t* anc = t ? e.ActorComp(t, kCompAnchor) : nullptr;
  p.flags1 &= 0xe7;
  bool far8 = true, soon = false;
  const uint32_t follow = e.FollowMove(p.move);
  if (e.MoveExists(follow)) {
    if (e.MoveWamData(follow, kTypeAir)) far8 = false;
    else if (const uint8_t* w = e.MoveWamData(follow, kTypeSynced)) far8 = w[0x28] == 0;
  }
  const uint8_t* hc = e.HeroComp(kCompSpace);
  if (!hc || !anc || !(((At<uint32_t>(anc, 0x10c) >> 13) | (At<uint32_t>(anc, 0x108) >> 13)) & 1)) {
    e.F0Clear();
    return;
  }
  if (const uint8_t* en = e.SpaceEntry(hc, e.IdOfHandle(p.target))) {
    const F lim = (e.MoveExists(p.move) && ((e.MoveFlags(p.move) >> 12) & 1)) ? F(0.2f) : F(1.0f);
    const F tis = e.TimeInState();
    const F left = F(p.duration) - tis;
    const F sd = F(p.syncDist) - F(0.5f);
    const uint8_t b4 = sd > F(At<float>(en, 0)) ? 1 : 0;
    const uint8_t b3 = (far8 && sd > F(At<float>(en, 0x20))) ? 8 : 0;
    p.flags1 = uint8_t((((p.flags1 & 0xf7) | b3) & 0xef) | (b4 << 4));
    soon = lim >= left;
  }
  e.SpaceMark(hc, e.IdOfHandle(p.target));
  if (!soon || !(p.flags1 & 0x18)) {
    e.F0Clear();
    return;
  }
  e.F0Begin();
  if (!e.ResolveHandle(p.target)) return;
  const Vec3 h = e.HeroPosition();
  const F ax = p.aim.x, az = p.aim.z;
  F dz = az - F(h.z), dx = ax - F(h.x);
  const F m = MaxSS(MaxSS(Abs(dz), F(0.0f)), Abs(dx));
  if (m > F(0.0f)) {
    const F k = F(1.0f) / m;
    const F Z = dz * k, X = dx * k;
    const F s = Sqrt(Z * Z + X * X);
    const F r = F(1.0f) / s;
    dx = r * X, dz = r * Z;
  }
  e.F0Point({f(ax - dx * F(0.1f)), f(F(p.aim.y) - F(0.0f) * F(0.1f)), f(az - dz * F(0.1f))});
}

// HeroStateWebRushToMelee batch A 0x128fee0 per instance (rush: the instance's vf20 is the rush's 0x128fd80, else
// TSF's 0x13c3960, which reaches it through its DriverUpdate).
void RushBatchA(WebRushProc& p, F dt, E& e, bool rush) {
  SideResults(p, e);
  if (p.flags1 & 1) {
    const uint8_t* a = e.CollResult(&p.descentA);
    const uint8_t* b = e.CollResult(&p.descentB);
    p.flags1 = uint8_t((p.flags1 & 0xf9) | (a ? 0 : 2) | (b ? 0 : 4));
  }
  Steer(p, dt, e);
  Replan(p, dt, e, rush);
  Move(p, dt, e);
  Telegraph(p, e);
}

// HeroStateWebRushToMeleeLocal vf19 0x1295220 (the batch's first run): the rush camera, the rumble, the focus.
void RushLocalVf19(WebRushLocal& l, E& e) {
  e.RushCamera();
  if (e.ResolveHandle(l.target) && e.MoveExists(l.move)) {
    const uint32_t a = e.MoveDef34(l.move);
    e.Rumble300Start(a, e.IdOfHandle(l.target));
  }
  if (!e.G99e8080()) return;
  if (e.Cache110Obj()) e.Cache110ObjTarget(e.IdOfHandle(l.target));
  const uint8_t* c = Config(*e.Processor(), e);
  if (c[0x30]) e.Cache250Start(c + 0x38);
}

// HeroStateTraversalStrikeFlightLocal vf19 0x13c3c90: the rush's vf19, then the strike camera: camera mode 0xb on
// the target, the "Traversal Strike" shake and the camera timer over the arrival time.
void TsflVf19(WebRushLocal& l, E& e) {
  RushLocalVf19(l, e);
  const WebRushProc* p = e.TsfProcessor();
  e.StrikeCameraMode();
  e.StrikeCameraTarget(e.IdOfHandle(l.target));
  e.StrikeShake();
  if (!p) throw std::logic_error("TSF Local vf19: the state machine's processor is not a TSF (MSM2 reads null +0x19c)");
  e.StrikeTimer(p->arrive);
}

// HeroStateWebRushToMeleeLocal vf21 0x1295420: the camera's field of view over the flight.
void RushLocalVf21(WebRushLocal&, E& e) {
  if (!e.G99e8080() || !e.CameraFovActive()) return;
  const WebRushProc& p = *e.Processor();
  const uint8_t* c = Config(p, e);
  F span = At<float>(c, 0x2c);
  const F a0 = At<float>(c, 0x20), a1 = At<float>(c, 0x24), a2 = At<float>(c, 0x28);
  if (!(span > F(0.0f))) span = p.duration;
  const F tis = e.TimeInState();
  const F den = span + F(1e-4f);
  F w = 0.0f;
  if (Abs(den) > F(1e-4f)) w = MinSS(MaxSS(tis / den, F(0.0f)), F(1.0f));
  else if (tis >= F(0.0f)) w = F(0.0f) < tis ? F(1.0f) : F(0.5f);
  e.CameraFov(f((((a2 - a1) * w + a1) - a0) * w + a0));
}

// HeroStateWebRushToMeleeLocal vf20 0x1295390 (CheckTransitions' first call): kJump pressed or held -> +0x14c.
void RushLocalVf20(WebRushLocal& l, E& e) {
  e.Processor();
  e.TimeInState();
  const bool pr = e.ButtonPressed(kJump, 0.2f);
  const bool hd = e.ButtonHeld(kJump, 0.0f, -1.0f, false, false);
  if (pr || hd) l.f14c |= 1;
}

bool Runs(E& e) {
  const uint8_t b = e.BaseFlags25();
  return !(b & 2) && (b & 1);
}

}  // namespace

void TsfOnEnter(WebRushProc& p, const WebRushData& d, E& e) {
  RushOnEnter(p, d, e, false);
  uint8_t* m = e.HeroEvent(kTraversalStart);
  Event(m, p.target);
  if (e.Cache1a0()) {
    e.Cache1a0Target(e.ResolveHandle(p.target));
    m[0x140] = e.Cache1a0Byte();
    Or64(m, 8, 0x400);
    Or64(m, 0x18, 0x400);
  }
}

void TsfOnExit(WebRushProc& p, E& e) {
  RushOnExit(p, e);
  if (!e.HasNext()) return;
  if (e.NextIs(0xb23b0c0) || e.NextIs(0xb23ada0) || e.NextIs(0xb23c3e0)) return;
  if (e.Cache1a0()) e.Cache1a0End();
}

void TsfBatchA(WebRushProc& p, float dt, E& e) {
  if (!Runs(e)) return;
  const F sdt = F(dt) * F(e.TimeScale());
  e.DriverUpdate(kTraversalStrikeFlight, f(sdt));
  if (F(e.TimeInState()) > F(0.3f)) Vf20(p, sdt, e);
}

void TsfBatchB(WebRushProc& p, float dt, E& e) {
  if (!Runs(e)) return;
  RushBatchB(p, F(dt) * F(e.TimeScale()), e);
}

void TsflOnEnter(WebRushLocal& l, const WebRushData& d, E& e) {
  e.LocalOnEnter();
  l.move = At<uint32_t>(d.bytes, 0x2b);
  l.target = At<uint64_t>(d.bytes, 0x23);
  l.pushOff = d.bytes[0x2f];
  l.f14c = 0;
  l.entered = 0;
  if (const uint64_t t = e.ResolveHandle(l.target)) e.LockTarget(t);
}

namespace {
bool LocalCheck(WebRushLocal& l, E& e, bool rush) {
  if (rush) RushLocalVf20(l, e);  // TSF's vf20 0x13c3d80 is empty
  const WebRushProc& p = *e.Processor();
  if (e.TmVf6f8(0x85a6f299, 0)) return true;
  if (e.TmVf700()) return true;
  if (F(e.TimeInState()) > F(0.15f) && e.TmVf668()) return true;
  const Vec3 tp = p.aim;
  const uint32_t move = l.move;
  const F dur = p.duration, q4 = p.f174, arr = p.arrive;
  const F tis = e.TimeInState();
  const bool late = ((p.flags0 & 2) && !(p.flags0 & 1)) || tis > dur + F(0.1f);
  if (!(tis > arr - F(0.0666f)) && e.TmVfC8()) return true;
  const bool push = l.f14c && !e.InputAllows(0x39);
  if (push) {
    if (e.TmVf140(e.ResolveHandle(l.target))) return true;
  } else if (move != 0 && tis >= q4) {
    const uint8_t* mover = e.Mover();
    const uint64_t t = e.ResolveHandle(l.target);
    bool far = false;
    if (p.flags0 & 3) {
      const Vec3 pt = TargetPoint(p, e);
      const F dx = F(pt.x) - F(tp.x), dy = F(pt.y) - F(tp.y), dz = F(pt.z) - F(tp.z);
      far = (dy * dy + dx * dx) + dz * dz > F(2.25f);
    }
    F sdt;
    Vec3 ta{0, 0, 0}, tb{0, 0, 0};
    if (t && !far) {
      const uint8_t* c = e.ActorComp(t, kCompMover);
      sdt = e.StateDt();
      if (c) {
        ta = e.MoverVelocity(c);
        tb = Lead(c + 0x2bc);
      }
    } else {
      sdt = e.StateDt();
    }
    const Vec3 ha = e.MoverVelocity(mover);
    const Vec3 hb = Lead(mover + 0x2bc);
    const F Ax = F(ha.x) - F(ta.x), Az = F(ha.z) - F(ta.z), By = F(hb.y) - F(tb.y);
    const Vec3 h = e.HeroPosition();
    const F Dx = F(tp.x) - F(h.x), Dy = F(tp.y) - F(h.y), Dz = F(tp.z) - F(h.z);
    const F vz = p.vel.z, vx = p.vel.x;
    const Vec3 h2 = e.HeroPosition();
    F qz = F(tp.z) - F(h2.z), qx = F(tp.x) - F(h2.x);
    const F mq = MaxSS(MaxSS(Abs(qz), F(0.0f)), Abs(qx));
    if (mq > F(0.0f)) {
      const F k = F(1.0f) / mq;
      const F X = k * qx, Z = k * qz;
      const F s = Sqrt(Z * Z + X * X);
      const F r = F(1.0f) / s;
      qx = r * X, qz = r * Z;
    }
    const F dot = vz * qz + qx * vx;
    const F de = F(0.0f) < dot ? sdt : F(0.0f);
    const F m4 = MaxSS(Abs(Az), Abs(Ax));
    const F k4 = F(1.0f) / m4;
    const F a4 = k4 * Az, b4 = k4 * Ax;
    const F s4 = Sqrt(a4 * a4 + b4 * b4);
    const F lA = F(0.0f) < m4 ? s4 * m4 : F(0.0f);
    const F yb = de * By;
    const F grow = lA * de;
    const F m12 = MaxSS(Abs(Dx), Abs(Dz));
    const F k12 = F(1.0f) / m12;
    const F ayb = Abs(yb), aDy = Abs(Dy);
    const F rg = p.range, ry = p.rangeY;
    const F X2 = k12 * Dx, Z2 = k12 * Dz;
    const F reach = rg + grow;
    bool out = false;
    if (rg >= F(0.0f)) {
      const F s = Sqrt(Z2 * Z2 + X2 * X2);
      const F hd = F(0.0f) < m12 ? s * m12 : F(0.0f);
      out = hd > reach;
    }
    const F reachY = ry + ayb;
    if (!out && ry >= F(0.0f)) out = aDy > reachY;
    if (!out) {
      F range = -1.0f;
      if (rg > F(0.0f) && ry > F(0.0f)) range = Sqrt(MaxSS(reachY * reachY + reach * reach, F(0.0f))) + F(0.1f);
      if (e.Cache1c0() && !e.Global99e7880() && e.Global99e7881()) {
        if (e.TmVf788(e.ResolveHandle(l.target))) return true;
      }
      if (!e.Fn108ac00() && e.TmVfF8()) return true;
      const uint64_t t2 = e.ResolveHandle(l.target);
      const uint32_t follow = e.FollowMove(l.move);
      if (far && e.MoveExists(follow)) e.MoveFbd600(follow);
      if (e.TmVf4f8(follow, tp, f(range))) {
        if (!l.pushOff) return true;
        const uint8_t* comp = e.HeroComp(kCompPush);
        if (!comp) return true;
        Vec3 pos = tp;
        uint64_t who = t2;
        if (far) {
          F x, y, z;
          if (const uint8_t* xf = e.HeroXform()) {
            const F s = At<float>(xf, 0x78);
            const F k = s > F(0.0f) ? F(1.0f) / s : F(0.0f);
            y = k * F(At<float>(xf, 0x24)), z = k * F(At<float>(xf, 0x28)), x = k * F(At<float>(xf, 0x20));
          } else {
            x = 0.0f, y = 0.0f, z = 1.0f;
          }
          const Vec3 hp = e.HeroPosition();
          pos = {f(x + F(hp.x)), f(y + F(hp.y)), f(z + F(hp.z))};
          who = 0;
        }
        e.HeroPush(comp, who, pos);
        return true;
      }
    }
  }
  if (!(p.flags0 & 4) && !(p.flags0 & 8) && !late && (move != 0 || !(tis > dur))) return false;
  const F f6dc = At<float>(e.Mover(), 0x6dc);
  const bool up = !(F(0.0f) >= f6dc);  // vcomiss 0, f; setb
  e.FallRequestCtor();
  if (!up && e.TmVfB0()) return true;
  return e.TmVf68();
}
}  // namespace

bool TsflCheckTransitions(WebRushLocal& l, E& e) { return LocalCheck(l, e, false); }

void TsflOnExit(WebRushLocal& l, E& e) {
  e.DilationEnd();
  e.CameraExit();
  RushLocalOnExit(l, e);
}

void RushLocalOnExit(WebRushLocal&, E& e) {
  e.LocalOnExit();
  e.Unlock();
  if (uint8_t* c = e.HeroCompMut(kCompHero254)) c[0x254] = 1;
  e.CameraRelease();
  e.Focus9d8();
  e.Cache110End();
  e.Cache250End();
  e.Rumble300();
}

void TsflBatch(WebRushLocal&, float dt, E& e) {
  if (!Runs(e)) return;
  e.DriverUpdate(kTraversalStrikeFlightLocal, f(F(dt) * F(e.TimeScale())));
}

void RushEnter(WebRushProc& p, const WebRushData& d, E& e) { RushOnEnter(p, d, e, true); }
void RushExit(WebRushProc& p, E& e) { RushOnExit(p, e); }
void RushBatchAOne(WebRushProc& p, float dt, E& e, bool tsf) {
  if (!Runs(e)) return;
  RushBatchA(p, F(dt) * F(e.TimeScale()), e, !tsf);
}
void RushBatchBOne(WebRushProc& p, float dt, E& e) {
  if (!Runs(e)) return;
  RushBatchB(p, F(dt) * F(e.TimeScale()), e);
}
bool RushLocalCheckTransitions(WebRushLocal& l, E& e) { return LocalCheck(l, e, true); }
void RushLocalBatch(WebRushLocal& l, float dt, E& e, bool tsf) {
  if (!Runs(e)) return;
  const F sdt = F(dt) * F(e.TimeScale());
  if (!l.entered) {
    if (tsf) TsflVf19(l, e);
    else RushLocalVf19(l, e);
    l.entered = 1;
  }
  RushLocalVf21(l, e);
  e.DriverUpdate(kWebRushToMeleeLocal, f(sdt));
}

}  // namespace msm2::state
