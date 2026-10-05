// HeroStateWallCrawlPerch (shared: OnEnter 0x13ef880 with setup 0x13f04c0 and feet 0x13f00a0, batch A 0x13efd50 ->
// 0x13f10c0, batch B 0x13efe30 -> 0x13dbab0, OnExit 0x13efbc0, HeroPreUpdateEvent 0x13f0f30, done 0x13f0030, matrix
// 0x13f0e90), HeroStateWallCrawlPerchLocal (OnEnter 0x13f19f0, CheckTransitions 0x13f2080, OnExit 0x13f2670, batch A
// 0x13f27d0 with the aim 0x13f2de0, batch B 0x13f28c0, camera callback 0x13f2bd0, input mode off 0x13f2b00), the
// HeroTransitionManager perch slots +0x570 0x11257f0 (surface test 0x1137db0) and +0x590 0x1125d20, and
// WallCrawlPerchClearanceChecker UpdateFirst 0x13f1700.
#include "msm2/wallcrawl_perch.h"

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const float kUnset = F(0x7149f2ca);  // 1e30
const Vec3 kUp = {0.0f, 1.0f, 0.0f};
const Mat4 kIdentity4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

constexpr uint32_t kIntro = 0xe94e5e66, kIdle = 0x50cf2567, kParamVar = 0xddb2b88c;
constexpr uint32_t kCrawlBase = 0xb259ed0, kEnterShared = 0xb25a3d0;

float TimeScale(const uint8_t* base) { return *reinterpret_cast<const float*>(base + 0x18); }

Mat3 E3(const PerchShared& s) { return M3(s.base.ent); }
Mat4 ActorMatrix(const PerchActor& a) { return a.has ? a.m : kIdentity4; }

// 0x13dad60(state): 1 / (g * timeScale) for 0 < g * timeScale < 1, else 1.
float RateFor(float timeScale, PerchWorld& w) {
  const sf s = sf(w.GameTimeScale()) * timeScale;
  float r = 1.0f;
  if (s > sf(0.0f) && !(s >= sf(1.0f))) r = float(sf(1.0f) / s);
  return r;
}

// Inline robust normalize at 0x13f05f2: m = vmaxss(vmaxss(|z|,|y|),|x|), (x*s, y*s, z*s), sum (y^2 + x^2) + z^2,
// outputs (k*x, y*k, z*k).
Vec3 NormZYX(const Vec3& v) {
  const sf m = fmax_sse(fmax_sse(sf(Abs(v.z)), sf(Abs(v.y))), sf(Abs(v.x)));
  if (!(m > sf(0.0f))) return v;
  const sf s = sf(1.0f) / m;
  const sf x = sf(v.x) * s, y = sf(v.y) * s, z = sf(v.z) * s;
  const sf k = sf(1.0f) / SqrtSS((y * y + x * x) + z * z);
  return {float(k * x), float(y * k), float(z * k)};
}

// The same at 0x1137f9a with (s*x, s*y, s*z) and outputs (k*x, k*y, k*z).
Vec3 NormZYXk(const Vec3& v) {
  const sf m = fmax_sse(fmax_sse(sf(Abs(v.z)), sf(Abs(v.y))), sf(Abs(v.x)));
  if (!(m > sf(0.0f))) return v;
  const sf s = sf(1.0f) / m;
  const sf x = s * v.x, y = s * v.y, z = s * v.z;
  const sf k = sf(1.0f) / SqrtSS((y * y + x * x) + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

}  // namespace

void SetPhase(PhaseValue& v, uint8_t value, float clock) {
  if (v.value != value) v.prev = v.value;
  v.flags |= 1;
  v.time = clock;
  v.value = value;
}

Mat3 PerchMatrix(const PerchShared& s) { return MulMat3(s.targetRot, E3(s)); }

void PerchSharedMessage(PerchWorld& w) {
  w.MessageBase();
  float yaw, pitch;
  if (!w.MessageRead(0x3cb31d7d, &yaw, 4)) return;
  if (!w.MessageRead(0x3ecc7218, &pitch, 4)) return;
  w.GraphVar(0xb9381d66, yaw);
  w.GraphVar(0x9de5bef1, pitch);
}

Vec3 PerchFeet(const PerchActor& a, const Vec3& P, const Mat3& M) {
  sf cx = 0.0f, cy = F(0xc9800000), cz = 0.0f, r = 0.0f;
  if (a.has) {
    const Mat4& X = a.m;
    const Vec3& c = a.center;
    cx = ((sf(c.y) * X.r[1].x + sf(c.x) * X.r[0].x) + sf(c.z) * X.r[2].x) + X.r[3].x;
    cy = ((sf(c.y) * X.r[1].y + sf(c.x) * X.r[0].y) + sf(c.z) * X.r[2].y) + X.r[3].y;
    cz = ((sf(c.y) * X.r[1].z + sf(c.x) * X.r[0].z) + sf(c.z) * X.r[2].z) + X.r[3].z;
    r = fmax_sse(fmax_sse(sf(Abs(a.scale.z)), sf(Abs(a.scale.y))), sf(Abs(a.scale.x))) * a.radius;
  }
  const Vec3& u = M.r[1];
  const sf nx = -(r * u.x), nz = -(r * u.z), ny = -(r * u.y);
  const sf q = (sf(u.x) * u.x + sf(u.y) * u.y) + sf(u.z) * u.z;
  const sf dd = ((sf(P.y) - cy) * u.y + (sf(P.x) - cx) * u.x) + (sf(P.z) - cz) * u.z;
  const sf k = sf(F(0x26901d7d)) < sf(Abs(float(q))) ? dd / q : sf(0.0f);
  const sf px = sf(u.x) * k, py = sf(u.y) * k, pz = sf(u.z) * k;
  const sf m1 = fmax_sse(fmax_sse(sf(Abs(float(ny))), sf(Abs(float(nz)))), sf(Abs(float(nx))));
  const sf i1 = sf(1.0f) / m1;
  const sf a3 = i1 * ny, a8 = i1 * nz, a7 = i1 * nx;
  const sf m2 = fmax_sse(fmax_sse(sf(Abs(float(pz))), sf(Abs(float(py)))), sf(Abs(float(px))));
  const sf i2 = sf(1.0f) / m2;
  const sf b4 = i2 * py, b5 = i2 * px, b6 = i2 * pz;
  const sf l1 = sf(0.0f) < m1 ? SqrtSS((a3 * a3 + a7 * a7) + a8 * a8) * m1 : sf(0.0f);
  const sf l2 = sf(0.0f) < m2 ? SqrtSS((b4 * b4 + b5 * b5) + b6 * b6) * m2 : sf(0.0f);
  const sf dot = (ny * py + px * nx) + pz * nz;
  const sf sgn = sf(0.0f) <= dot ? sf(1.0f) : sf(-1.0f);
  const sf h = l1 - l2 * sgn;
  const Vec3& f = M.r[2];
  return {float(sf(f.x) - h * u.x), float(sf(f.y) - h * u.y), float(sf(f.z) - h * u.z)};
}

void PerchSetup(PerchShared& s, int32_t type, PerchWorld& w) {
  const Mat4 A = ActorMatrix(w.Actor());
  const Vec3 r1 = V(A.r[1]);
  const Vec3 n = Norm({r1.z, 0.0f, float(-sf(r1.x))});
  const Vec3 c = {float(sf(r1.y) * n.z - sf(r1.z) * n.y), float(sf(r1.z) * n.x - sf(r1.x) * n.z),
                  float(sf(r1.x) * n.y - sf(r1.y) * n.x)};
  const Vec3 d = NormZYX(c);
  const Mat3 B = BasisFromDirY(d, r1);
  const Mat3 A3 = M3(A);
  s.startRot = w.EntityRot(A3);
  s.targetRot = w.EntityRot(B);
  s.intro = kIntro;
  s.idle = kIdle;
  s.ends[0] = s.ends[1] = kUnset;
  if (type != 0) {
    s.targetRot = s.startRot;
    s.clipOff = kI3;
    s.param = 0.0f;
    return;
  }
  if (!w.SelectClip(kIntro)) {
    s.clipOff = MulMat3(B, Inverse(A3));
    return;
  }
  w.ClipEnds(s.ends);
  const float range = w.ClipRange();
  s.introEnd = range;
  if (!(range >= 0.0f)) s.introEnd = w.ClipLength();
  const Vec3 a2 = V(A.r[2]), &b2 = B.r[2];
  const sf k = (sf(a2.y) * b2.y + sf(a2.x) * b2.x) + sf(a2.z) * b2.z;
  const Vec3 p = Norm({float(sf(a2.x) - k * b2.x), float(sf(a2.y) - k * b2.y), float(sf(a2.z) - k * b2.z)});
  const Vec3& b0 = B.r[0];
  const sf side = (sf(p.x) * b0.x + sf(p.y) * b0.y) + sf(p.z) * b0.z;
  float ang = AngleBetween({float(-sf(B.r[1].x)), float(-sf(B.r[1].y)), float(-sf(B.r[1].z))}, p);
  if (!(sf(0.0f) <= side)) ang = float(sf(F(0x40c90fdb)) - ang);
  const float t = float(Sat(sf(ang) * F(0x3e22f983)));
  s.param = t;
  w.ClipVar(t);
  const RootMotion rm = w.ClipRootMotion();
  s.clipOff = MulMat3(MulMat3(Inverse(QuatToMat(rm.q)), B), Inverse(A3));
  const float* m = &s.clipOff.r[0].x;
  const float lim = F(0x3d4ccccd);
  bool near = true;
  for (int i = 0; i < 9 && near; ++i) near = !(Abs(i % 4 == 0 ? float(sf(m[i]) - 1.0f) : m[i]) > lim);
  if (near) s.clipOff = kI3;
  w.ClipRelease();
}

void PerchOnEnter(PerchShared& s, const PerchRequest& q, PerchWorld& w) {
  w.SharedBaseOnEnter();
  const uint32_t h = w.ActorHandle();
  s.phase.flags = uint8_t((s.phase.flags & 0xf9) | 8);
  s.phase.handle = h;
  s.point = q.b.point;
  s.dir = q.b.dir;
  SetPhase(s.phase, q.type != 0, w.PhaseClock());
  s.flags = uint8_t((s.flags & 0xf8) | (q.type == 4));
  PerchSetup(s, int8_t(q.type), w);
  w.MacroSet();
  if (w.HasHmm()) w.HmmFeet(PerchFeet(w.Actor(), w.ActorPos(), PerchMatrix(s)));
  w.ZBias3();
  w.MoverEnter();
  w.Hmm115ca30();
  const float f50 = q.b.f50;
  if (Abs(f50) > F(0x38d1b717)) {
    const Mat4& E = s.base.ent;
    const Vec3& d = s.dir;
    w.PerchToCrawlIk({float(((sf(d.y) * E.r[1].x + sf(d.x) * E.r[0].x) + sf(d.z) * E.r[2].x) * f50),
                      float(((sf(d.y) * E.r[1].y + sf(d.x) * E.r[0].y) + sf(d.z) * E.r[2].y) * f50),
                      float(((sf(d.y) * E.r[1].z + sf(d.x) * E.r[0].z) + sf(d.z) * E.r[2].z) * f50)});
  }
  w.SubscribePreUpdate();
}

void PerchFrame(PerchShared& s, PerchWorld& w) {
  const Mat3 E = E3(s);
  const Mat4 A = ActorMatrix(w.Actor());
  Vec3 up = w.MoverF104(), fwd = V(A.r[2]);
  const Mat3 M1 = MulMat3(s.startRot, E);
  Mat3 M2 = MulMat3(s.targetRot, E);
  if (s.phase.value == 0) {
    const uint8_t f = s.phase.flags;
    s.phase.flags = uint8_t(f & 0xfe);
    if (f & 1) {
      w.GraphVar(kParamVar, s.param);
      w.GraphRequest(s.intro, -1.0f);
    }
    const RootMotion rm = w.GraphRoot();
    const float len = s.introEnd;
    const float t = w.AnimTime();
    sf k;
    if (Abs(len) > F(0x38d1b717)) {
      k = fmin_sse(fmax_sse(sf(t) / len, sf(0.0f)), sf(1.0f));
    } else {
      k = 0.0f;
      if (t >= 0.0f) k = sf(0.0f) < sf(t) ? sf(1.0f) : sf(0.5f);
    }
    const Mat3 R = MatSlerp(kI3, s.clipOff, float(k));
    M2 = MulMat3(QuatToMat(rm.q), MulMat3(R, M1));
    w.GraphRate(float(sf(1.0f) / fmin_sse(sf(w.SlowMotion()), sf(1.0f))));
    if (!(s.flags & 4) && w.AnimTime() > s.introEnd) s.flags |= 2;
    if (!w.GraphA0Bit() || w.GraphA8Bit()) SetPhase(s.phase, 1, w.PhaseClock());
    up = M2.r[1];
    fwd = M2.r[2];
  } else if (s.phase.value == 1) {
    const uint8_t f = s.phase.flags;
    s.phase.flags = uint8_t(f & 0xfe);
    if (f & 1) {
      const float blend = (s.flags & 1) ? 0.0f : float(sf(1.0f) / RateFor(TimeScale(s.base.base), w));
      w.GraphRequest(s.idle, blend);
      if (!(s.flags & 4)) s.flags |= 2;
    }
    up = M2.r[1];
    fwd = M2.r[2];
  }
  w.SetMoverF104(up);
  w.MoverUpTo(up);
  const Mat4& Ent = s.base.ent;
  const Vec3& p = s.point;
  const Vec3 P = {float((sf(p.z) * Ent.r[2].x + sf(p.x) * Ent.r[0].x) + (sf(p.y) * Ent.r[1].x + Ent.r[3].x)),
                  float((sf(p.x) * Ent.r[0].y + sf(p.z) * Ent.r[2].y) + (sf(p.y) * Ent.r[1].y + Ent.r[3].y)),
                  float((sf(p.z) * Ent.r[2].z + sf(p.x) * Ent.r[0].z) + (sf(p.y) * Ent.r[1].z + Ent.r[3].z))};
  w.MoverPose(P, BasisFromDir(fwd, up));
  w.HmmFacing(fwd);
  if (w.Layer0Plain()) w.GraphRate(RateFor(TimeScale(s.base.base), w));
}

void PerchFrameB(PerchShared&, PerchWorld& w) { w.SharedRefresh(); }

void PerchOnExit(PerchShared& s, const ExitArgs& x, PerchWorld& w) {
  if (s.flags & 4) {
    w.PerchIkOff();
    s.flags &= 0xfb;
  } else {
    w.PerchToCrawlIkOff();
  }
  w.MoverExit();
  if (w.HasHmm() && x.next) {
    const bool crawl = w.NextIsA(kCrawlBase) || x.next == kEnterShared;
    w.HmmSpeed(crawl ? 0.0f : 2.0f);
  }
  w.MacroClear();
  w.SharedBaseOnExit();
}

void PerchPreUpdate(PerchShared& s, PerchWorld& w) {
  if (!(s.flags & 2)) return;
  sf v = 0.0f;
  Vec3 t;
  if (w.PerchToCrawlIkTarget(&t)) {
    const Mat4& E = s.base.ent;
    const Vec3& d = s.dir;
    const sf dy = (sf(d.x) * E.r[0].y + sf(d.y) * E.r[1].y) + sf(d.z) * E.r[2].y;
    const sf dx = (sf(d.x) * E.r[0].x + sf(d.y) * E.r[1].x) + sf(d.z) * E.r[2].x;
    const sf dz = (sf(d.x) * E.r[0].z + sf(d.y) * E.r[1].z) + sf(d.z) * E.r[2].z;
    v = (dy * t.y + dx * t.x) + dz * t.z;
  }
  w.PerchToCrawlIkOff();
  w.PerchIkOn();
  if (w.PerchIkPresent() && Abs(float(v)) > F(0x38d1b717)) w.PerchIkWeight(float(v));
  s.flags = uint8_t((s.flags & 0xfd) | 4);
}

bool PerchDone(const PerchShared& s, int32_t n, PerchWorld& w) {
  if (s.phase.value != 0) return true;
  const float t = w.TimeInPhase();
  float e = kUnset;
  for (int32_t i = 0; i < 2; ++i) {
    const float v = s.ends[i];
    if (!std::islessgreater(v, kUnset) || i > n) break;
    e = v;
  }
  return t > e;
}

// ---- driver

void PerchInputOff(PerchLocal& d, PerchWorld& w) {
  if (!(d.flags & 4)) return;
  d.flags &= 0xfb;
  w.InputModeOff();
}

void PerchLocalLine(PerchLocal& d, uint32_t entity) { d.line = entity; }

void PerchLocalOnEnter(PerchLocal& d, const PerchRequest& q, PerchWorld& w) {
  BaseOnEnter(d.b, w);
  d.yaw = 0.5f, d.yawVel = 0.0f;
  d.pitch = 0.5f, d.pitchVel = 0.0f;
  uint8_t f = uint8_t((d.flags & 0xd6) | 2);
  d.hold = 0.0f;
  f = uint8_t(((q.bits << 1) ^ f) & 4 ^ f);
  f = uint8_t(((q.bits << 4) ^ f) & 0x10 ^ f);
  d.flags = f;
  d.entity = w.HandleCopy(q.b.entity);
  w.Input744();
  w.SubscribeLine();
  w.LookAt(q.b.point, q.b.dir, d.entity);
  const Mat4 cam = w.CamMatrix();
  Vec3 from = V(cam.r[3]), to = from;
  const Vec3 W = w.DirToWorld(q.b.dir, d.entity);
  const Mat4 A = ActorMatrix(w.Actor());
  w.CamMode(3, 2);
  w.CamTarget(from, 0);
  const Vec3 o = w.CamOffset();
  Vec3 C = {float((sf(cam.r[1].x) * o.y + sf(o.x) * cam.r[0].x) + sf(o.z) * cam.r[2].x),
            float((sf(cam.r[1].y) * o.y + sf(o.x) * cam.r[0].y) + sf(o.z) * cam.r[2].y),
            float((sf(cam.r[1].z) * o.y + sf(o.x) * cam.r[0].z) + sf(o.z) * cam.r[2].z)};
  const sf k = F(0x3f000000);  // .data 0x99c1900
  const uint8_t type = q.type;
  if (uint8_t(type - 4) < 2) {
    w.CamPerch(q.b.point, q.b.dir, d.entity);
    from = to = {float(k * W.x + A.r[3].x), float(k * W.y + A.r[3].y), float(k * W.z + A.r[3].z)};
    const Mat4& B = d.b.wall;
    const Vec3& v = q.b.dir;
    C = {float(((sf(v.y) * B.r[1].x + sf(v.x) * B.r[0].x) + sf(v.z) * B.r[2].x) * F(0x3e800000)),
         float(((sf(v.x) * B.r[0].y + sf(v.y) * B.r[1].y) + sf(v.z) * B.r[2].y) * F(0x3e800000)),
         float(((sf(v.x) * B.r[0].z + sf(v.y) * B.r[1].z) + sf(v.z) * B.r[2].z) * F(0x3e800000))};
  } else if (type == 0) {
    w.CamPerch(q.b.point, q.b.dir, d.entity);
    to = {float(k * W.x + from.x), float(k * W.y + from.y), float(k * W.z + from.z)};
  } else if (type == 6) {
    w.CamPerch(q.b.point, q.b.dir, d.entity);
    to = {float(k * W.x + A.r[3].x), float(k * W.y + (sf(A.r[3].y) + F(0x3f59999a))), float(k * W.z + A.r[3].z)};
  } else {
    w.CamPerch(q.b.point, w.DirToEntity(V(A.r[2]), d.entity), d.entity);
  }
  d.camFrom = w.PointToEntity(from, d.entity);
  d.camTo = w.PointToEntity(to, d.entity);
  if (type == 3) d.flags &= 0xfd;
  w.CamLook({float(sf(C.x) + from.x), float(sf(C.y) + from.y), float(sf(C.z) + from.z)});
  w.PlatformBasis(BasisFromDirY(W, kUp));
  if (d.flags & 4) w.InputModeOn();
  w.SubscribeCamera();
}

void PerchAim(PerchLocal& d, float dt, PerchWorld& w) {
  const Mat4 cam = w.ViewXform();
  const Mat3 I = Inverse(M3(ActorMatrix(w.Actor())));
  const Vec3 v = V(cam.r[2]);
  const sf a = (sf(v.x) * I.r[0].x + sf(v.y) * I.r[1].x) + sf(v.z) * I.r[2].x;
  const sf b = (sf(v.x) * I.r[0].y + sf(v.y) * I.r[1].y) + sf(v.z) * I.r[2].y;
  const sf c = (sf(v.x) * I.r[0].z + sf(v.y) * I.r[1].z) + sf(v.z) * I.r[2].z;
  float yaw = Atan2(float(a), float(c));
  const sf m = fmax_sse(sf(Abs(float(a))), sf(Abs(float(c))));
  const sf s = sf(1.0f) / m;
  const sf cs = s * c, as = a * s;
  const sf h = sf(0.0f) < m ? SqrtSS(cs * cs + as * as) * m : sf(0.0f);
  const float pitch = Atan2(float(b), float(h));
  const bool big = Abs(yaw) > F(0x4016cbe4);
  sf p;
  if (big) {
    d.flags &= 0xfe;
    yaw = 0.0f;
    p = 0.0f;
  } else {
    p = sf(pitch) * F(0xbea2f983);
  }
  const sf ty = fmin_sse(fmax_sse((sf(yaw) - F(0xbfc90fdb)) * F(0x3ea2f983), sf(0.0f)), sf(1.0f));
  const sf tp = fmin_sse(fmax_sse(p - F(0xbf000000), sf(0.0f)), sf(1.0f));
  if (d.flags & 2) {
    d.flags &= 0xfd;
    d.yaw = float(ty);
    d.pitch = float(tp);
  } else {
    const bool settled = d.flags & 1;
    const float c1 = settled ? F(0xc1000000) : F(0xbf99999a);
    const float c2 = settled ? F(0xc0a00000) : F(0xc1200000);
    const float mx = settled ? F(0x42480000) : F(0x41700000);
    d.yaw = SpringStep(d.yaw, float(ty), &d.yawVel, c1, c2, mx, dt);
    d.pitch = SpringStep(d.pitch, float(tp), &d.pitchVel, c1, c2, mx, dt);
  }
  if (!big && !(Abs(float(sf(d.yaw) - ty)) >= F(0x3ca3d70a)) && !(Abs(float(sf(d.pitch) - tp)) >= F(0x3ca3d70a)))
    d.flags |= 1;
  w.MessageField(0x3cb31d7d, &d.yaw, 4);
  w.MessageField(0x3ecc7218, &d.pitch, 4);
  w.SendMessage();
}

void PerchLocalFrame(PerchLocal& d, float dt, PerchWorld& w) {
  const float ts = d.b.timeScale;
  const float t = float((sf(dt) * ts) / (sf(w.GameTimeScale()) * ts));
  PerchAim(d, t, w);
  BaseMotion(d.b, w);
  if (F(0x3d23d70a) >= d.b.stickMag)
    d.hold = 0.0f;
  else
    d.hold = float(sf(t) + d.hold);
}

void PerchLocalFrameB(PerchLocal& d, PerchWorld& w) {
  if (w.TimeSinceMessage() > F(0x3dcccccd) || Eq0(w.TimeInState())) {
    w.MessageField(0x5b5233fd, &d.b.look, 12);
    w.MessageField(0x71e819a6, &d.b.stickMag, 4);
    w.MessageField(0x3cb31d7d, &d.yaw, 4);
    w.MessageField(0x3ecc7218, &d.pitch, 4);
    w.SendPhaseMessage();
  }
  CameraFade(d.b, ActorMatrix(w.Actor()), w);
}

void PerchCamera(PerchLocal& d, PerchWorld& w) {
  const float b = w.CamBlend();
  sf k = w.TimeInState() < F(0x38d1b717) ? sf(0.0f) : sf(b);
  if (k > sf(0.0f) && !(d.flags & 0x20)) {
    const bool c = 1.0f > w.CamBlend();
    d.flags = uint8_t((d.flags & 0xdf) | (c << 5));
    if (!c) {
      const sf r = Ramp(w.TimeInState(), 0.0f, 1.0f);
      k = (((r * F(0x40c00000) - F(0x41700000)) * r + F(0x41200000)) * r) * (r * r);
    }
  }
  const Vec3 a = w.PointToWorld(d.camFrom, d.entity), e = w.PointToWorld(d.camTo, d.entity);
  w.CamTarget({float((sf(e.x) - a.x) * k + a.x), float((sf(e.y) - a.y) * k + a.y), float((sf(e.z) - a.z) * k + a.z)},
              1);
  w.CamCommit();
}

bool PerchLocalCheckTransitions(PerchLocal& d, const PerchShared& s, PerchWorld& w) {
  w.TmStamp();
  if (!PerchDone(s, 0, w)) return false;
  if (d.flags & 4) {
    if (w.Tm4d0(w.ActorPos())) return true;
    PerchInputOff(d, w);
  }
  bool webZip;
  if (!w.TmZip()) {
    if (w.Tm260()) return true;
    webZip = true;
  } else {
    if (w.Tm450()) return true;
    webZip = w.Tm1138810();
  }
  if (webZip && w.TmWebZip()) return true;
  if (w.Tm5b0(w.ActorPos())) return true;
  if (w.Tm4c8()) return true;
  if (w.Tm728()) return true;
  if (w.Tm290(w.ActorPos())) return true;
  const Vec3 fwd = PerchMatrix(s).r[2];
  Vec3 a, b;
  uint64_t resolved;
  if (w.LineCurve(d.line, &a, &b, &resolved)) {
    const sf dx = sf(b.x) - a.x, dy = sf(b.y) - a.y, dz = sf(b.z) - a.z;
    const sf len = SqrtSS((dy * dy + dx * dx) + dz * dz);
    const sf along = fmax_sse((dy * fwd.y + dx * fwd.x) + dz * fwd.z, sf(F(0x3ecccccd)));
    const sf t = sf(1.0f) - sf(d.b.f1e0) / (len * along);
    const PerchActor act = w.Actor();
    sf ux = 0.0f, uy = 1.0f, uz = 0.0f;
    if (act.has) {
      const sf inv = act.scale.y > 0.0f ? sf(1.0f) / act.scale.y : sf(0.0f);
      uy = inv * act.m.r[1].y, uz = inv * act.m.r[1].z, ux = inv * act.m.r[1].x;
    }
    const sf dot = (ux * fwd.x + uy * fwd.y) + uz * fwd.z;
    if (w.Tm6c0(resolved, float(fmax_sse(t, sf(0.5f))), fwd, !(dot > sf(F(0x3f666666))))) return true;
  }
  const bool locked = w.TmLocked();
  const float e0 = s.ends[0];
  float blend = F(0x3e4ccccd);
  if (std::islessgreater(e0, kUnset) && !(e0 < 0.0f))
    blend = float(sf(Ramp(float(sf(w.TimeInState()) - e0), 0.0f, 0.5f)) * (sf(F(0x3e4ccccd)) - e0) + e0);
  if (!locked) {
    if (w.Tm2d8(fwd, blend) || w.Tm2e0(fwd, blend)) {
      d.flags |= 8;
      return true;
    }
  }
  bool stick = false;
  if (!(F(0x3e4ccccd) >= d.hold) && w.StealthMode() == 0) {
    stick = true;
  } else if (!(d.flags & 0x10)) {
    return false;
  }
  const Mat4 A = ActorMatrix(w.Actor());
  const Vec3 dir = stick ? w.StickDir(fwd) : Vec3{0.0f, 0.0f, 0.0f};
  return w.Tm500(V(A.r[3]), V(A.r[2]), d.entity, dir);
}

void PerchLocalOnExit(PerchLocal& d, const ExitArgs& x, PerchWorld& w) {
  if (w.HasCam()) {
    if (x.next && w.NextIsA(kProximityPickupLocal)) {
      w.CamMode(3, 1);
    } else {
      w.CamRelease();
      if (x.next && x.next != kFireLocal) w.CamReset();
      if (d.flags & 8) w.CamBlendOut();
    }
  }
  w.LookReset();
  w.PlatformReset();
  if (d.flags & 4) PerchInputOff(d, w);
  BaseOnExit(x, w);
}

// ---- transitions

void PerchSurface(const PerchTransInput& in, const uint32_t* entity, bool* wall, bool* floor, PerchTransCalls& c) {
  *wall = false;
  *floor = false;
  Vec3 p, t;
  Mat3 R;
  if (!entity || !c.CurvePoint(*entity, in.pos, &p, &t, &R)) {
    *wall = Across(in.normal, kUp);
    *floor = Opposed(in.normal, kUp);
    return;
  }
  const Vec3 e = {float((sf(t.x) * R.r[0].x + sf(t.y) * R.r[1].x) + sf(t.z) * R.r[2].x),
                  float((sf(t.y) * R.r[1].y + sf(t.x) * R.r[0].y) + sf(t.z) * R.r[2].y),
                  float((sf(t.y) * R.r[1].z + sf(t.x) * R.r[0].z) + sf(t.z) * R.r[2].z)};
  if (Abs(e.y) >= F(0x3f59999a)) return;
  const Mat3 B = BasisFromDir(e, kUp);
  const sf qx = sf(in.pos.x) - p.x, qy = sf(in.pos.y) - p.y, qz = sf(in.pos.z) - p.z;
  const sf k = (qx * e.x + qy * e.y) + qz * e.z;
  const Vec3 q = NormZYXk({float(qx - k * e.x), float(qy - k * e.y), float(qz - k * e.z)});
  *floor = !((sf(q.y) * B.r[1].y + sf(q.x) * B.r[1].x) + sf(q.z) * B.r[1].z >= sf(F(0xbf333333)));
}

bool TransitionPerchIdle(const PerchTransInput& in, float t, const uint32_t* entity, bool aim, PerchTransCalls& c) {
  if (in.f7c4 & 0x40) return false;
  const bool ready = c.TrackerReady();
  const int32_t mode = c.StealthMode();
  const bool free = !entity && !ready;
  const bool combat = c.Combat();
  const bool late = t > F(0x41000000);  // .data 0x99e8374 set, 0x99e8370
  if (!(mode == 1 || combat || (late && free))) return false;
  bool wall, floor;
  PerchSurface(in, entity, &wall, &floor, c);
  if (wall && free) return c.Tm590(late && !(in.f7ff & 0x40));
  if (!(mode == 1 || combat)) return false;
  if (aim && floor) {
    bool flag4 = false;
    const bool portal = c.Portal(&flag4);
    if (portal && flag4) {
      if (c.Tm578()) return true;
      c.PortalClear();
    } else {
      c.PortalClear();
      if (!portal) return false;
    }
  }
  return c.Tm588(combat, entity);
}

bool TransitionPerch(const PerchTransInput& in, bool now, bool alt, uint32_t flags, PerchTransCalls& c) {
  if (c.PerchBlocked()) return false;
  bool clear;
  if (c.Clearance(&clear) && !clear) return false;
  if (!now) {
    const bool pressed = c.PerchButton(0x9930af8, false);
    const bool held = c.PerchButton(0x8eed688b, true);
    const bool stealth = c.HasStealth() && c.StealthMode() == 1 && !(flags & 1);
    if (!pressed && !(held || stealth)) return false;
  }
  const Vec3 n = alt ? in.normal2 : in.normal;
  if (!Across(n, kUp)) return false;
  const uint32_t ent = c.ContactEntity();
  PerchRequest q{};
  q.type = alt;
  Fill(q.b, in.pos, n, ent, c);
  if (c.HasCustomIk()) q.b.f50 = c.CustomIk();
  return c.RequestPerch(q);
}

void ClearanceUpdate(ClearanceChecker& k, ClearanceWorld& w) {
  k.clear = 0;
  if (w.StateActive()) {
    k.clear = 1;
    return;
  }
  if (k.sweep != 0xffff && k.gen != 0 && !w.SweepHit(k.sweep, k.gen)) k.clear = 1;
  Vec3 up;
  if (!w.MoverUp(&up)) return;
  const Vec3 P = w.ActorPos();
  const float r = F(0x3ecccccd);  // .data 0x99c182c
  const sf base = sf(up.y) + (sf(P.y) - F(0x3f666666));
  const Vec3 a = {float(sf(up.x) + P.x), float(base + r), float(sf(up.z) + P.z)};
  const Vec3 b = {a.x, float(base + (sf(F(0x3fe66666)) - r)), a.z};
  const uint32_t h = w.IssueSweep(a, b, r);
  k.sweep = uint16_t(h);
  k.gen = uint16_t(h >> 16);
}

}  // namespace msm2::wallcrawl
