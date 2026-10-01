// HeroStateWallCrawlCorner (shared: OnEnter 0x13dd150 / setup 0x13dd8e0, OnExit 0x13dd320, batches 0x13dd4f0 /
// 0x13dd710, motion 0x13deea0, mover restore 0x13de9f0, done 0x13dd820) and HeroStateWallCrawlCornerLocal
// (OnEnter 0x13df780, CheckTransitions 0x13df990, batch A 0x13dfba0, OnExit 0x13df890, speed 0x13e9420).
#include "msm2/wallcrawl_corner.h"

#include <cmath>

#include "msm2/wallcrawl_transitions.h"
#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kUnset = F(0x7149f2ca);         // 1e30
const float kDeg = F(0x42652ee0);           // 57.29578
const float kAngInside = F(0x41f00000);     // .data 0x99c1868 (30)
const float kAngOutside = F(0x42700000);    // .data 0x99c186c (60)
const float kAngMax = F(0x42b40000);        // .data 0x99c1870 (90)
const float kEdgeMargin = F(0x3f400000);    // .data 0x99c187c (0.75)
const float kStickMin = F(0x3d23d70a);      // .data 0x99c181c (0.04)
const Vec3 kUp = {0.0f, 1.0f, 0.0f};
constexpr uint32_t kSpeedVar = 0x16753237, kJump = 0xd69724b0, kZip = 0x5f911068;

float TimeScale(const CornerShared& s) { return *reinterpret_cast<const float*>(s.base.base + 0x18); }

// The inline LinearStep: |b-a| > 1e-4 ? Sat((x-a)/(b-a)) : (a <= x ? (a < x ? 1 : 0.5) : 0).
float Step(float x, float a, float b) {
  const sf d = sf(b) - a;
  if (Abs(float(d)) <= F(0x38d1b717)) return a <= x ? (a < x ? 1.0f : 0.5f) : 0.0f;
  return Sat(float((sf(x) - a) / d));
}

// D(v.x, r0, v.y, r1, v.z, r2) over the rows of m's 3x3.
Vec3 Rot(const Vec3& v, const Mat4& m) {
  return {D(v.x, m.r[0].x, v.y, m.r[1].x, v.z, m.r[2].x), D(v.x, m.r[0].y, v.y, m.r[1].y, v.z, m.r[2].y),
          D(v.x, m.r[0].z, v.y, m.r[1].z, v.z, m.r[2].z)};
}

// 0x13dd8e0: the clip by the corner kind and angle, the target pose on the next surface, and the parts of the
// move the clip's root motion leaves out.
void Setup(CornerShared& s, const CornerData& d, CornerWorld& w) {
  const Mat4 A = w.ActorTransform();
  s.rotOff = s.rotOff2 = kI3;
  s.roof = 0;
  const Mat4& E = s.base.ent;
  const Vec3 &p = d.point, &q = d.walkPoint;
  const Vec3 P0 = {float(((sf(p.x) * E.r[0].x + sf(p.y) * E.r[1].x) + sf(p.z) * E.r[2].x) + E.r[3].x),
                   float(((sf(E.r[2].y) * p.z + sf(E.r[0].y) * p.x) + sf(p.y) * E.r[1].y) + E.r[3].y),
                   float(((sf(E.r[2].z) * p.z + sf(E.r[0].z) * p.x) + sf(E.r[1].z) * p.y) + E.r[3].z)};
  const Vec3 P1 = {float(((sf(q.z) * E.r[2].x + sf(q.x) * E.r[0].x) + sf(q.y) * E.r[1].x) + E.r[3].x),
                   float(((sf(q.z) * E.r[2].y + sf(q.x) * E.r[0].y) + sf(q.y) * E.r[1].y) + E.r[3].y),
                   float(((sf(q.z) * E.r[2].z + sf(q.x) * E.r[0].z) + sf(q.y) * E.r[1].z) + E.r[3].z)};
  Vec3 N0 = Rot(d.normal, E), N1 = Rot(d.walkNormal, E);
  const Vec3 up = V(A.r[1]);
  const float deg = float(sf(AngleBetween(up, N0)) * kDeg);
  const float v33 = w.GraphGet(0x33655333, 0);
  const float v0d = w.GraphGet(0x0deb9e3f, 1);
  bool right = v33 != 0.0f;
  if (Abs(v0d) > F(0x3f000000)) right = 0.0f <= v0d;

  bool roof = false;
  if (!d.inside && d.turn && !Across(N0, kUp) && 0.0f < N0.y) {
    N0 = N1 = kUp;
    s.anim = w.PeerRoof() ? 0x154b6e95 : 0xb7c4bc22;
    s.param = Ramp(float(sf(AngleBetween(up, N0)) * kDeg), kAngInside, kAngMax);
    s.roof = 1;
    roof = true;
  }
  if (!roof) {
    if (d.inside) {
      s.anim = right ? 0xe4f76b4f : 0x30b65490;
      s.param = Step(deg, kAngInside, kAngMax);
    } else {
      s.anim = right ? 0x8fca2511 : 0x5b8b1ace;
      s.param = Step(deg, kAngOutside, kAngMax);
    }
  }

  const Vec3& l = d.last;
  Vec3 e = {float((((sf(l.x) * E.r[0].x + sf(l.z) * E.r[2].x) + sf(l.y) * E.r[1].x) + E.r[3].x) - P0.x),
            float((((sf(l.z) * E.r[2].y + sf(l.x) * E.r[0].y) + sf(l.y) * E.r[1].y) + E.r[3].y) - P0.y),
            float((((sf(l.z) * E.r[2].z + sf(l.x) * E.r[0].z) + sf(l.y) * E.r[1].z) + E.r[3].z) - P0.z)};
  sf k = sf(D(e.x, N0.x, e.y, N0.y, e.z, N0.z));
  e = {float(sf(e.x) - k * N0.x), float(sf(e.y) - k * N0.y), float(sf(e.z) - k * N0.z)};
  const sf m = fmax_sse(fmax_sse(sf(Abs(e.z)), sf(Abs(e.y))), sf(Abs(e.x)));
  const sf inv = sf(1.0f) / m;
  const sf ey = sf(e.y) * inv, ez = sf(e.z) * inv, ex = sf(e.x) * inv;
  const float reach = sf(0.0f) < m ? float(SqrtSS((ey * ey + ex * ex) + ez * ez) * m) : 0.0f;

  const Vec3 u = d.inside ? up : Vec3{-up.x, -up.y, -up.z};
  k = sf(D(u.x, N0.x, u.y, N0.y, u.z, N0.z));
  const Vec3 fwd = Norm({float(sf(u.x) - k * N0.x), float(sf(u.y) - k * N0.y), float(sf(u.z) - k * N0.z)});
  const Mat4 B = BasisFromDirPos(P0, fwd, N0);

  if (!w.SelectClip(s.anim)) return;
  w.ClipVar(s.param);
  float end = w.ClipEvent(0x3bff28c9);
  if (end < 0.0f) end = w.ClipLength();
  const RootMotion rm = w.ClipRootMotion(0.0f, end);
  const Vec3 bt = V(w.ClipBone().r[3]);

  k = sf(D(fwd.y, N1.y, fwd.x, N1.x, fwd.z, N1.z));
  sf fx = sf(fwd.x) - k * N1.x, fz = sf(fwd.z) - k * N1.z, fy = sf(fwd.y) - k * N1.y;
  const sf fm = fmax_sse(fmax_sse(sf(Abs(float(fz))), sf(Abs(float(fy)))), sf(Abs(float(fx))));
  if (fm > sf(0.0f)) {
    const sf r = sf(1.0f) / fm;
    fy = fy * r, fx = fx * r, fz = fz * r;
    const sf il = sf(1.0f) / SqrtSS((fy * fy + fx * fx) + fz * fz);
    fx = il * fx, fz = il * fz, fy = il * fy;
  }
  const Vec3 fp = {float(fx), float(fy), float(fz)};

  const Mat3 Rb = BasisFromDir(fwd, N0);
  const Mat3 X = MulMat3(Inverse(QuatToMat(rm.q)), Rb);
  const Vec3 &x0 = X.r[0], &x1 = X.r[1], &x2 = X.r[2];
  const Vec3 P = V(B.r[3]);
  const Vec3 off = {float(sf(P.x) - D(bt.y, x1.x, bt.x, x0.x, bt.z, x2.x)),
                    float(sf(P.y) - D(bt.y, x1.y, bt.x, x0.y, bt.z, x2.y)),
                    float(sf(P.z) - D(bt.y, x1.z, bt.x, x0.z, bt.z, x2.z))};
  const Vec3 g = {float(sf(P.x) - A.r[3].x), float(sf(P.y) - A.r[3].y), float(sf(P.z) - A.r[3].z)};
  s.posOff = {float(sf(D(g.y, x0.y, g.x, x0.x, g.z, x0.z)) - bt.x),
              float(sf(D(g.y, x1.y, g.x, x1.x, g.z, x1.z)) - bt.y),
              float(sf(D(g.y, x2.y, g.x, x2.x, g.z, x2.z)) - bt.z)};
  const float be = w.ClipEvent(0xbbdfd32d);
  s.blendEnd = be < 0.0f ? fmin_sse(w.ClipLength(), F(0x3e800000)) : be;

  const Vec3& t = rm.t;
  const Vec3 re = {float(sf(D(t.y, x1.x, t.x, x0.x, t.z, x2.x)) + off.x),
                   float(sf(D(t.y, x1.y, t.x, x0.y, t.z, x2.y)) + off.y),
                   float(sf(D(x1.z, t.y, t.x, x0.z, t.z, x2.z)) + off.z)};
  const sf e1x = sf(P1.x) - P0.x, e1z = sf(P1.z) - P0.z, e1y = sf(P1.y) - P0.y;
  const sf rx = sf(re.x) - P0.x, ry = sf(re.y) - P0.y, rz = sf(re.z) - P0.z;
  const float lim = fmin_sse(float(SqrtSS((ry * ry + rx * rx) + rz * rz)), float(sf(reach) - kEdgeMargin));
  const sf l2 = (e1y * e1y + e1x * e1x) + e1z * e1z;
  const sf kk = sf(lim) / SqrtSS(l2);
  const bool tiny = l2 < sf(F(0x26901d7d));
  const Vec3 edge = {float(sf(tiny ? lim : float(kk * e1x)) + P0.x), float(sf(tiny ? 0.0f : float(kk * e1y)) + P0.y),
                     float(sf(tiny ? 0.0f : float(kk * e1z)) + P0.z)};
  const Vec3 dd = {float(sf(edge.x) - re.x), float(sf(edge.y) - re.y), float(sf(edge.z) - re.z)};
  s.posOff2 = s.roof ? Vec3{0.0f, 0.0f, 0.0f}
                     : Vec3{D(dd.y, x0.y, dd.x, x0.x, dd.z, x0.z), D(dd.x, x1.x, dd.y, x1.y, dd.z, x1.z),
                            D(dd.y, x2.y, x2.x, dd.x, x2.z, dd.z)};

  const Mat3 Rn = BasisFromDir(fp, N1);
  s.rotOff = MulMat3(X, Inverse(M3(A)));
  s.rotOff2 = MulMat3(Rn, Inverse(Rb));
  s.targetLocal = Mul(Rows(Rn, s.roof ? re : edge), s.base.inv);
  s.startLocal = Mul(A, s.base.inv);
  w.ClipRelease();
}

// 0x13de9f0: the mover back from the corner; on to a crawl state with the target's up and forward.
void MoverRestore(const CornerShared& s, bool keep, CornerWorld& w) {
  if (!w.HasMover()) return;
  w.MoverFlags(false);
  w.MoverRelease();
  if (!keep) {
    w.MoverModes(2, 0);
    w.MoverUp(kUp);
    return;
  }
  const Mat4 W = Mul(s.targetLocal, s.base.ent);
  w.MoverF104(V(W.r[1]));
  w.MoverUp(V(W.r[1]));
  w.MoverModes(2, 0);
  w.MoverFacing(V(W.r[2]));
}

// 0x13deea0: the start pose carried by the clip's root motion, with the left-out rotation and translation
// blended in by the clip time over [0, blendEnd] and then over [lo, hi] toward the next surface.
void Motion(CornerShared& s, CornerWorld& w) {
  const RootMotion fr = w.GraphFrameRoot();
  const float t = w.AnimTime();
  const float len = w.AnimLength();
  const float eps = F(0x38d1b717);
  float k1;
  if (Abs(s.blendEnd) <= eps)
    k1 = 0.0f <= t ? (0.0f < t ? 1.0f : 0.5f) : 0.0f;
  else
    k1 = Sat(float(sf(t) / s.blendEnd));
  const Mat3 R1 = MatSlerp(kI3, s.rotOff, k1);
  const sf ax = sf(k1) * s.posOff.x, ay = sf(k1) * s.posOff.y;
  const float lo = fmax_sse(fmin_sse(s.blendEnd, float(sf(len) - F(0x3e19999a))), 0.0f);
  const float hi = fmax_sse(
      fmin_sse(float(sf(len) - fmax_sse(float(sf(len) - s.end), F(0x3e19999a))), s.groundTime), lo);
  float k2 = 1.0f;
  if (lo < hi) {
    const sf span = sf(hi) - lo;
    if (Abs(float(span)) <= eps)
      k2 = lo <= t ? (lo < t ? 1.0f : 0.5f) : 0.0f;
    else
      k2 = Sat(float((sf(t) - lo) / span));
  }
  const Mat4 S = Mul(s.startLocal, s.base.ent);
  const Mat3 S3 = M3(S);
  const Mat3 M1 = MulMat3(R1, S3);
  const Vec3 &p2 = s.posOff2, &rt = fr.t;
  const float ox = float((sf(k2) * p2.x + ax) + rt.x), oy = float((sf(k2) * p2.y + ay) + rt.y),
              oz = float((sf(k2) * p2.z + sf(k1) * s.posOff.z) + rt.z);
  const Vec3 P = {float(sf(D(oy, M1.r[1].x, ox, M1.r[0].x, oz, M1.r[2].x)) + S.r[3].x),
                  float(sf(D(oy, M1.r[1].y, ox, M1.r[0].y, oz, M1.r[2].y)) + S.r[3].y),
                  float(sf(D(oy, M1.r[1].z, ox, M1.r[0].z, oz, M1.r[2].z)) + S.r[3].z)};
  const Mat3 R2 = MatSlerp(kI3, s.rotOff2, k2);
  const Mat3 rot = MulMat3(QuatToMat(fr.q), MulMat3(MulMat3(R1, R2), S3));
  const Vec3 A = w.ActorPosition();
  Vec3 d = {float(sf(P.x) - A.x), float(sf(P.y) - A.y), float(sf(P.z) - A.z)};
  const Vec3& f = rot.r[2];
  const sf uu = (sf(f.x) * f.x + sf(f.y) * f.y) + sf(f.z) * f.z;
  const sf num = sf(D(d.y, f.y, d.x, f.x, d.z, f.z)) / uu;
  const sf kb = sf(F(0x26901d7d)) < sf(Abs(float(uu))) ? num : sf(0.0f);
  if ((sf(f.y) * f.y * kb + sf(f.x) * f.x * kb) + sf(f.z) * f.z * kb < sf(0.0f))
    d = {float(sf(d.x) - sf(f.x) * kb), float(sf(d.y) - sf(f.y) * kb), float(sf(d.z) - sf(f.z) * kb)};
  s.resid = {float((sf(d.x) + A.x) - P.x), float((sf(d.y) + A.y) - P.y), float((sf(d.z) + A.z) - P.z)};
  w.MoverUp(rot.r[1]);
  w.MoverModes(4, 4);
  w.MoverMove(d, rot);
  w.HmmFacing(rot.r[2]);
}

}  // namespace

void CornerOnEnter(CornerShared& s, const CornerData& d, CornerWorld& w) {
  w.BaseOnEnter();
  Setup(s, d, w);
  w.MoverFlags(true);
  w.GroundProcOn();
  w.GraphVar(0x9ddabf5c, s.param);
  w.GraphMode(false);
  s.speed = s.speedTarget = w.GraphGet(kSpeedVar, 1);
  s.leave = 0;
  if (!w.GraphRequest(s.anim)) {
    s.groundTime = s.end = kUnset;
  } else {
    float r = w.ActorEvent(0x7dcdc7db);
    s.groundTime = r < 0.0f ? kUnset : r;
    r = w.ActorEvent(0x3bff28c9);
    s.end = r < 0.0f ? kUnset : r;
  }
  s.blendEnd = fmin_sse(s.groundTime, s.blendEnd);
}

void CornerOnExit(CornerShared& s, CornerWorld& w) {
  if (w.HasGraph()) {
    w.GraphMode(true);
    w.GraphRestart();
    w.GraphVar(kSpeedVar, 0.0f);
  }
  MoverRestore(s, w.NextIsCrawl(), w);
  w.GroundProcOff();
  w.BodyProcExit();
  w.AudioOff();
  w.BaseOnExit();
}

void CornerFrame(CornerShared& s, float dt, CornerWorld& w) {
  const float dts = float(sf(dt) * TimeScale(s));
  if (!s.roof || w.AnimTime() <= s.groundTime) {
    Motion(s, w);
  } else {
    if (w.Landed()) {
      s.leave = 1;
      w.LandAudio();
    }
    if (w.HasMover()) w.MoverStop();
  }
  s.speed = MoveTowards(s.speed, s.speedTarget, F(0x40c00000), dts);
  w.GraphVar(kSpeedVar, s.speed);
}

void CornerFrameB(CornerShared& s, CornerWorld& w) {
  w.BaseRefresh();
  if (!s.leave) return;
  w.LeaveCrawl();
  MoverRestore(s, false, w);
  s.leave = 0;
}

bool CornerDone(const CornerShared& s, CornerWorld& w) {
  const bool ended = w.ClipEnded();
  float len, phase;
  const bool inst = w.ClipInstance(&len, &phase);
  return ended || (inst && !(float(sf(len) * phase) <= s.end));
}

void CornerLocalOnEnter(CornerLocal& d, const CornerData& q, CornerWorld& w) {
  w.DriverOnEnter();
  d.flags = uint8_t((q.inside != 0) | (d.flags & 0x90) | 0x10);
  d.speed = w.GraphGet(kSpeedVar, 1);
  w.Tracker58(true);
  w.CameraCallback();
}

bool CornerLocalCheckTransitions(const CornerShared& s, CornerWorld& w) {
  const bool done = CornerDone(s, w);
  const bool ended = w.ClipEnded();
  if (!s.roof) {
    if (done && w.Tm538()) return true;
    return ended && w.Tm530();
  }
  if (done && (w.Tm2a8() || w.TmC8() || w.Tm70())) return true;
  return ended && w.Tm68();
}

void CornerLocalFrame(CornerLocal& d, CornerShared& s, CornerWorld& w) {
  const bool button = (d.flags & 0x20) || w.Pressed(kZip) || w.Pressed(kJump);
  d.flags = uint8_t((d.flags & ~0x20) | (button ? 0x20 : 0));
  const float full = w.StickFull();
  const float mag = w.StickMag();
  const float r = button ? 2.0f : CornerSpeed(mag, full);
  d.speed = fmax_sse(d.speed, r);
  s.speedTarget = d.speed;
  if (button) w.GraphRate(F(0x3fa66666));
}

void CornerLocalOnExit(const CornerLocal& d, CornerWorld& w) {
  w.Tracker58(false);
  w.CameraExit(d.flags & 1);
  w.TmWindow();
  w.DriverOnExit();
}

float CornerSpeed(float mag, float full) {
  if (!(mag <= full)) {
    const sf span = sf(1.0f) - full;
    if (Abs(float(span)) <= F(0x38d1b717)) return 2.0f;
    return float(sf(Sat(float((sf(mag) - full) / span))) + 1.0f);
  }
  // 0x3504750 over the keys 0x13e9420 builds, in order: the first key not below mag and the one before it.
  const float kx[5] = {kStickMin, F(0x3e800000), F(0x3ed55556), F(0x3f155556), full};
  const float ky[5] = {0.0f, 0.0f, 1.0f, 1.0f, 2.0f};
  for (int i = 1; i < 5; ++i) {
    if (mag > kx[i]) continue;
    const float a = kx[i - 1];
    const sf dx = sf(kx[i]) - a;
    float r;
    if (Abs(float(dx)) > F(0x38d1b717))
      r = fmin_sse(fmax_sse(float((sf(mag) - a) / dx), 0.0f), 1.0f);
    else
      r = mag >= a ? (a < mag ? 1.0f : 0.5f) : 0.0f;
    return float((sf(ky[i]) - ky[i - 1]) * r + ky[i - 1]);
  }
  return ky[4];
}

}  // namespace msm2::wallcrawl
