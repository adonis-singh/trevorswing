// HeroStateWallCrawlEnter (shared, 0x13e0cd0 / 0x13e15e0 / 0x13e2380 / 0x13e28b0 / 0x13e1110) and
// HeroStateWallCrawlEnterLocal (0x13e2960 / 0x13e2ac0 / 0x13e38e0 / 0x13e2f70 / 0x13e2db0).
#include "msm2/wallcrawl_enterstate.h"

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

const Mat3 kI3 = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};

Mat3 M3(const Mat4& m) { return {{V(m.r[0]), V(m.r[1]), V(m.r[2])}}; }

Mat3 MulMat3S(const Mat3& A, const Mat3& B) {
  const Vec3 &b0 = B.r[0], &b1 = B.r[1], &b2 = B.r[2];
  Mat3 o;
  for (int i = 0; i < 3; i++) {
    sf x = A.r[i].x, y = A.r[i].y, z = A.r[i].z;
    o.r[i].x = i == 1 ? float((sf(b1.x) * y + sf(b0.x) * x) + z * b2.x) : float((sf(b0.x) * x + sf(b1.x) * y) + z * b2.x);
    o.r[i].y = float((sf(b0.y) * x + sf(b1.y) * y) + sf(b2.y) * z);
    o.r[i].z = i == 1 ? float((sf(b1.z) * y + x * b0.z) + z * b2.z)
                      : float((sf(b0.z) * x + sf(b1.z) * y) + (i == 0 ? sf(b2.z) * z : z * b2.z));
  }
  return o;
}
#define MulMat3 MulMat3S

// 0x311dec0 (out, pos, dir, up): BasisFromDirY(dir, up) rows (w = 0), translation row (pos, 1).
Mat4 BasisYPos(const Vec3& pos, const Vec3& d, const Vec3& u) {
  Mat3 b = BasisFromDirY(d, u);
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return m;
}

// a - r*(r.a) with the dot in the given order, then Norm (inline at 0x13e1943, 0x13e19d9).
Vec3 OffAxis(const Vec3& a, const Vec3& r, float k) {
  return Norm({float(sf(a.x) - sf(r.x) * k), float(sf(a.y) - sf(r.y) * k), float(sf(a.z) - sf(r.z) * k)});
}

// 0x13e15e0: target pose, clip and the parts of the move the clip's root motion leaves out.
void Setup(EnterShared& s, const EnterData& d, EnterWorld& w) {
  Mat4 A = w.ActorTransform();
  s.start = w.EntityLocal(s.entity, A);
  Vec3 P = w.WorldPoint(d.entity, d.point);
  Vec3 N = w.WorldDir(d.entity, d.normal);
  const Vec3& up = d.up;
  Mat4 T;
  if (Eq0(up.x) && Eq0(up.y) && Eq0(up.z)) {
    Vec3 a1 = V(A.r[1]);
    T = BasisYPos(P, N, Abs(D(a1.y, N.y, a1.x, N.x, a1.z, N.z)) > 0.25f ? V(A.r[2]) : a1);
  } else {
    float k = D(up.y, N.y, up.x, N.x, up.z, N.z);
    Vec3 v{float(sf(up.x) - sf(k) * N.x), float(sf(up.y) - sf(k) * N.y), float(sf(up.z) - sf(k) * N.z)};
    T = BasisFromDirPos(P, Norm(v), N);
  }
  s.target = w.EntityLocal(s.entity, T);

  s.anim = d.anim;
  float r1y = T.r[1].y;
  if (d.anim == 0) {
    switch (int8_t(d.type)) {
      case 0:
        s.anim = !(widen(Abs(r1y)) > sd(__builtin_bit_cast(double, 0x3fe6a09e667e556eull))) ? 0xe3c0e76b
                                                                                            : 0xf1369354;
        break;
      case 1: s.anim = 0xf5458816; break;
      case 2: {
        const ClipPhase* ph = w.CurrentClipPhase();
        float x = ph && !(0.0f > ph->f0) ? float((sf(ph->b) - ph->a) * ph->t + ph->a) : 0.0f;
        if (Abs(r1y) >= 0.25f)
          s.anim = x >= 0.0f ? 0xdd0f20d9 : 0x27001dba;
        else
          s.anim = x >= 0.0f ? 0x1eb8ba64 : 0x0d8eb820;
        break;
      }
      case 3: s.anim = 0x214e6b58; break;
      case 4: s.anim = 0x75dc9033; break;
      default: break;
    }
  }

  s.param = 0.0f;
  if (d.type == 3) {
    Vec3 r1 = V(T.r[1]), r2 = V(T.r[2]), a0 = V(A.r[0]), a1 = V(A.r[1]);
    Vec3 pa = OffAxis(a0, r1, D(r1.x, a0.x, r1.y, a0.y, r1.z, a0.z));
    Vec3 pb = OffAxis(a1, r1, D(r1.y, a1.y, r1.x, a1.x, r1.z, a1.z));
    float side = D(pa.y, r2.y, pa.x, r2.x, pa.z, r2.z);
    float ang = AngleBetween(r2, pb);
    float sign = 0.0f <= side ? 1.0f : -1.0f;
    if (!(sign >= 0.0f)) ang = float(sf(F(0x40c90fdb)) - ang);
    s.param = Sat(float(sf(ang) * F(0x3e22f983)));
  }

  if (!w.SelectClip(s.anim)) {
    s.targetPos = w.EntityPoint(s.entity, V(T.r[3]));
    s.length = F(0x3e4ccccd);
    return;
  }
  w.ClipVar(s.param);
  float r = w.ClipEvent(0x3bff28c9);
  s.length = r >= 0.0f ? r : w.ClipLength();
  r = w.ClipEvent(0xafea2dde);
  s.end = r >= 0.0f ? r : s.length;
  r = w.ClipEvent(0x3425fd39);
  s.t0 = fmin_sse(float(sf(s.end) - F(0x3d4ccccd)), fmax_sse(r, 0.0f));
  r = w.ClipEvent(0xa2db0e32);
  if (!(r >= 0.0f)) r = fmin_sse(float(sf(s.end) - F(0x3dcccccd)), 1.0f);
  s.t1 = fmin_sse(float(sf(s.end) - F(0x3d4ccccd)), r);
  s.rm = w.ClipRootMotion(0.0f, s.end);

  Vec3 pos = V(T.r[3]);
  if (!(s.end >= s.length)) {
    Vec3 t = w.ClipRootMotion(s.end, s.length).t;
    pos.x = float(((sf(t.y) * A.r[1].x + sf(t.x) * A.r[0].x) + sf(t.z) * A.r[2].x) + T.r[3].x);
    pos.y = float(((sf(t.y) * A.r[1].y + sf(t.x) * A.r[0].y) + sf(t.z) * A.r[2].y) + T.r[3].y);
    pos.z = float(((sf(t.y) * A.r[1].z + sf(t.x) * A.r[0].z) + sf(t.z) * A.r[2].z) + T.r[3].z);
  }
  s.targetPos = w.EntityPoint(s.entity, pos);

  s.rotOff = MulMat3(M3(T), Inverse(MulMat3(QuatToMat(s.rm.q), M3(A))));
  Vec3 t = s.rm.t, off;
  off.x = float(sf(T.r[3].x) - ((sf(t.x) * A.r[0].x + sf(t.y) * A.r[1].x) + (sf(t.z) * A.r[2].x + A.r[3].x)));
  off.y = float(sf(T.r[3].y) - ((sf(t.x) * A.r[0].y + sf(t.y) * A.r[1].y) + (sf(t.z) * A.r[2].y + A.r[3].y)));
  off.z = float(sf(T.r[3].z) - ((sf(t.x) * A.r[0].z + sf(t.y) * A.r[1].z) + (sf(t.z) * A.r[2].z + A.r[3].z)));
  s.posOff = w.EntityDir(s.entity, off);
  w.ClipRelease();
}

}  // namespace

Mat4 TargetWorld(const EnterShared& s) { return Mul(s.target, s.ent); }

Vec3 TargetPointWorld(const EnterShared& s) {
  const Vec3& p = s.targetPos;
  const Mat4& E = s.ent;
  return {float((sf(p.z) * E.r[2].x + sf(p.x) * E.r[0].x) + (sf(p.y) * E.r[1].x + E.r[3].x)),
          float((sf(p.z) * E.r[2].y + sf(p.x) * E.r[0].y) + (sf(p.y) * E.r[1].y + E.r[3].y)),
          float((sf(p.z) * E.r[2].z + sf(p.x) * E.r[0].z) + (sf(p.y) * E.r[1].z + E.r[3].z))};
}

void SharedOnEnter(EnterShared& s, const EnterData& d, EnterWorld& w) {
  w.SharedBaseOnEnter();
  s.rm.valid = 0;
  s.rm.q = {0, 0, 0, 1};
  s.rm.t = {0, 0, 0};
  s.u120 = 0;
  s.q124 = s.q140 = s.q15c = {0, 0, 0, 1};
  s.v134 = s.v150 = s.v16c = {0, 0, 0};
  s.targetPos = {0, 0, 0};
  s.start = s.target = w.ActorTransform();
  s.entity = w.HandleCopy(d.entity);
  s.rotOff = kI3;
  s.posOff = {0, 0, 0};
  s.length = F(0x7149f2ca);
  s.t0 = 0.0f;
  s.t1 = 1.0f;
  s.anim = 0;
  s.type = d.type;
  s.perch = d.perch;
  s.perchVel = d.perchVel;
  s.ent = w.EntityMatrix(s.entity);
  w.MoverFlags(true);
  Setup(s, d, w);
  w.GraphVar(0xddb2b88c, s.param);
  w.GraphRequest(s.anim);
  w.GraphFlag(0xbcb74ebf);
  if (d.zip || d.jump) w.GraphRate(2.0f);
  w.InputMode(true);
  w.PostEnter();
  w.Hero1a0(true);
  w.HeroFacing(V(TargetWorld(s).r[2]));
  w.SetPlatform(s.entity);
  if (s.perch) w.PerchVelocity(s.perchVel);
}

void SharedMotion(EnterShared& s, EnterWorld& w) {
  float t = w.AnimTime();
  RootMotion rm = w.CurrentRootMotion(t);
  float t1 = s.t1, t0 = s.t0;
  float tis = w.TimeInState();
  sf span = sf(t1) - t0;
  float k = 0.0f;
  if (Abs(float(span)) > F(0x38d1b717))
    k = float(Sat((sf(tis) - t0) / span));
  else if (tis >= t0)
    k = t0 < tis ? 1.0f : 0.5f;
  if (s.t1 <= s.t0) k = 1.0f;

  const Mat4& E = s.ent;
  Mat4 S = Mul(s.start, E), Tw = Mul(s.target, E);
  Mat3 rot = MulMat3(MatSlerp(kI3, s.rotOff, k), MulMat3(QuatToMat(rm.q), M3(S)));
  const Vec3 &o = s.posOff, &m = rm.t;
  Vec3 P;
  P.x = float(((sf(D(o.x, E.r[0].x, o.y, E.r[1].x, o.z, E.r[2].x)) * k + S.r[3].x) + sf(m.z) * S.r[2].x) +
              (sf(m.y) * S.r[1].x + sf(m.x) * S.r[0].x));
  P.y = float(((sf(D(o.x, E.r[0].y, o.y, E.r[1].y, o.z, E.r[2].y)) * k + S.r[3].y) + sf(m.z) * S.r[2].y) +
              (sf(m.y) * S.r[1].y + sf(m.x) * S.r[0].y));
  P.z = float(((sf(D(o.x, E.r[0].z, o.y, E.r[1].z, o.z, E.r[2].z)) * k + S.r[3].z) + sf(m.z) * S.r[2].z) +
              (sf(m.y) * S.r[1].z + sf(m.x) * S.r[0].z));

  w.MoverUp(V(Tw.r[1]));
  w.MoverModes(4, 4);
  Vec3 a = w.ActorPosition();
  Vec3 disp = P - a;
  w.HeroMove(V(Tw.r[3]) - P);
  w.MoverF104(V(Tw.r[1]));
  w.MoverPose(disp, rot);
}

void SharedRefresh(EnterShared& s, EnterWorld& w) { s.ent = w.EntityMatrix(s.entity); }

void SharedOnExit(EnterShared& s, EnterWorld& w) {
  w.Hunter2e8();
  if (w.HasMover()) {
    w.MoverFlags(false);
    w.State119e140();
    if (w.HasNext()) {
      if (w.NextKeepsCrawl()) {
        Mat4 m = TargetWorld(s);
        w.MoverF104(V(m.r[1]));
        w.MoverUp(V(m.r[1]));
        w.MoverModes(2, 1);
        w.MoverFacing(V(m.r[2]));
      } else {
        w.MoverModes(2, 0);
        w.MoverUp({0, 1, 0});
        w.ActorReset();
      }
    }
  }
  w.InputMode(false);
  w.HeroTimeScale();
  w.Hero1a0(false);
  if (s.perch) w.PerchRelease();
  w.SharedBaseOnExit();
}

void LocalOnEnter(EnterLocal& d, const EnterData& q, EnterWorld& w) {
  w.DriverOnEnter();
  d.f58 = q.f58;
  d.cylinder = w.HandleCopy(q.cylinder);
  d.type = q.type;
  d.jump = q.jump != 0;
  d.zip = q.zip != 0;
  d.camSet = 0;
  d.u158 = 0;
  d.evB = F(0x7149f2ca);
  d.u63 = q.u63 != 0;
  d.evA = F(0x7149f2ca);
  Vec3 n = w.WorldDir(w.ResolveHandle(q.entity), q.normal);
  w.Look2f8(BasisFromDirY(n, {0, 1, 0}));
  w.Hero140(n);
}

bool LocalCheckTransitions(EnterLocal& d, const EnterShared& s, EnterWorld& w) {
  w.Tm113df90();
  float t = w.AnimTime();
  bool done = true, late = true, ended = true, atEnd = false;
  if (w.GraphA0() && !w.GraphA8()) {
    ended = false;
    if (!(t >= s.length)) {
      done = false;
      late = t >= d.evB;
      atEnd = t >= s.end;
    }
  }
  bool cyl = w.CylinderValid();
  if (atEnd && !d.u63 && (cyl ? w.Tm550(d.cylinder) : w.Tm538(true))) return true;
  if (done && d.u63) {
    if (w.Tm4c8()) return true;
    d.u63 = 0;
  }
  if (late && !w.Tm1138800() && (w.Tm7a0(V(TargetWorld(s).r[1])) || w.Tm5a0(d.zip) || w.Tm598(d.jump)))
    return true;
  if (done) {
    if (d.type != 4 && w.Tm570()) return true;
    if (cyl ? w.Tm550(d.cylinder) : w.Tm538(false)) return true;
  }
  if (ended) return cyl ? w.Tm540(d.cylinder) : w.Tm530(d.f58, s.entity);
  return false;
}

void LocalFrame(EnterLocal& d, const EnterShared& s, EnterWorld& w) {
  if (!d.camSet) {
    w.CameraEnter(V(TargetWorld(s).r[1]), TargetPointWorld(s), s.length);
    d.camSet = 1;
    d.camOwned = 1;
    if (w.CylinderValid()) w.CameraCylinder();
  }
  bool graph = w.HasGraph();
  float t = graph ? w.AnimTime() : 0.0f;
  if (!std::islessgreater(d.evA, F(0x7149f2ca)) && graph && w.SelectCurrentClip()) {
    float r = w.ClipEvent(0x2ae5c33);
    d.evA = r < 0.0f ? F(0x461c4000) : r;
    r = w.ClipEvent(0x4e54fa8f);
    d.evB = r < 0.0f ? F(0x461c4000) : r;
  }
  if (t >= d.evA) {
    d.jump = d.jump ? 1 : w.Pressed(0xd69724b0);
    d.zip = d.zip ? 1 : w.Pressed(0x5f911068);
  }
}

void LocalFrameB(EnterShared& s, EnterWorld& w) {
  w.LookUp();
  w.Cam120();
  SharedRefresh(s, w);
}

void LocalOnExit(EnterLocal& d, EnterWorld& w) {
  w.CameraExit(d.camOwned);
  w.Look2f8Off();
  w.Hero140Off();
  if (!w.NextIsCrawl()) w.CrawlExit();
  w.DriverOnExit();
}

}  // namespace msm2::wallcrawl
