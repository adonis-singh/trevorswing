// HeroStateWallCrawlBase (0x13da0d0 / 0x13da200 / 0x13da480 / 0x13da330, helpers 0x13dae60, 0x13dc9e0,
// 0x13da720, 0x13db050, 0x13daa60) and HeroStateWallCrawlMove (0x13e8cd0 / 0x13e8d60 / 0x13e9110 / 0x13e8ff0 /
// 0x13e92b0, 0x13e9d90, 0x13e9760, vf27 0x13e9200) and HeroStateWallCrawlIdle (0x13e69e0 / 0x13e6ab0 /
// 0x13e70a0 / 0x13e7210 / 0x13e73f0 / 0x13e74d0, 0x1459690).
#include "msm2/wallcrawl_shared.h"

#include <climits>

#include "util.h"

namespace msm2::wallcrawl {

using namespace util;

namespace {

constexpr uint64_t kCrawlBase = 0xb259ed0, kCrawlEnter = 0xb25a3d0, kYankEnviroCrawl = 0xb240ea0,
                   kInteractWallCrawl = 0xb233750, kProximityPickup = 0xb234a10, kPlayScriptedAnim = 0xb24e350,
                   kObserve = 0xb251990, kChargeDrain = 0xb232ec0, kWebLineFire = 0xb23f190,
                   kCrawlMove = 0xb25ac30, kCrawlIdle = 0xb25aa00, kProwlerWallCrawl = 0xb234810;

const Mat4 kI4 = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// vcvttss2si, then clamped to int16.
int16_t Fixed16(float x) {
  int32_t v = std::fabs(x) < 2147483648.0f ? int32_t(x) : INT32_MIN;
  if (v < -32768) v = -32768;
  return int16_t(v < 0x7fff ? v : 0x7fff);
}

// 0x13dae60(actor, crawl, mode).
void ZBiasTail(bool crawl, uint8_t mode, SharedWorld& w) {
  if (w.ZBiasDisabled()) mode = 0;
  if (mode == 0)
    w.ZBias(0);
  else
    w.ZBias(Fixed16(float(sf(mode == 2 ? F(0xb8d1b717) : F(0xbba3d70a)) * F(0x46800000))));
  w.MacroFlag(0x4000);
  w.HmmMode(crawl);
  w.HmmMover624(1);
  w.LodLimit(false);
}

// 0x13da720: leaving the crawl for a state that is not crawl related.
void LeaveCrawl(const SharedExit& x, SharedWorld& w) {
  w.ZBias(0);
  w.PointerCacheClear4000();
  if (w.HasHmm()) {
    bool perch = w.PrevWasPerch();
    Mat4 A = w.ActorTransform();
    const Vec4& r = perch ? A.r[2] : A.r[1];
    sf y = r.y;
    sf h = (sf(1.0f) - Sat(y - F(0xbf800000))) * F(0x3f000000) + F(0x3f800000);
    w.HmmVelocity({float(sf(F(0x3f000000)) * r.x), float(y * F(0x3f000000) - h), float(sf(F(0x3f000000)) * r.z)});
    w.HmmF38(2.0f);
    w.HmmMode(false);
    w.ExitEvent();
    if (!(x.next && w.NextIsA(kWebLineFire))) w.HmmMoverUp({0, 1, 0});
    w.HmmMover624(0);
  }
  w.LodLimit(true);
}

const uint32_t kIkChains[4] = {0x6c8e2082, 0x96811de1, 0xbb15a07f, 0xa8a6e397};

// Horizontal speed in the inline Norm form: m = max(|z|, |y|, |x|), Len(v/m)*m, 0 when m is not > 0.
float Speed(const Vec3& v, bool abOrder) {
  sf m = fmax_sse(fmax_sse(Abs(v.z), Abs(v.y)), Abs(v.x));
  sf inv = sf(1.0f) / m;
  sf a = inv * v.x, b = inv * v.y, c = inv * v.z;
  sf len = abOrder ? sqrt_ss((a * a + b * b) + c * c) : sqrt_ss((b * b + a * a) + c * c);
  return sf(0.0f) < m ? float(len * m) : 0.0f;
}

}  // namespace

void SharedActivate(CrawlShared& s, SharedWorld& w) {
  w.InitProcessor();
  s.entity = 0;
  s.ent = kI4;
  s.inv = kI4;
  uint8_t mode = 1;
  if (w.CacheB8()) mode = w.CacheB8Bit() ? 2 : 1;
  ZBiasTail(true, mode, w);
}

void SharedRefresh(CrawlShared& s, SharedWorld& w) {
  s.ent = w.EntityMatrix(s.entity);
  s.inv = Inverse(s.ent);
}

void SharedOnEnter(CrawlShared& s, uint32_t entity, SharedWorld& w) {
  w.StateOnEnter();
  s.entity = w.HandleCopy(entity);
  SharedRefresh(s, w);
  w.Platform(s.entity, true);
  w.EnsureTracker();
}

void SharedOnExit(const SharedExit& x, SharedWorld& w) {
  w.StateOnExit();
  if (x.next && !w.NextIsA(kCrawlBase) && !w.NextIsA(kCrawlEnter) && !w.NextIsA(kYankEnviroCrawl) &&
      !w.NextIsA(kInteractWallCrawl) && !w.NextIsA(kProximityPickup) && !w.NextIsA(kPlayScriptedAnim) &&
      !(w.NextIsA(kObserve) && x.data24 == 3) && !(w.NextIsA(kChargeDrain) && x.data30 != 0))
    LeaveCrawl(x, w);
  w.CameraBlend();
  w.MoverReset();
}

void IkOn(SharedWorld& w) {
  if (!w.IkGlobal()) return;
  for (uint32_t h : kIkChains) w.IkChain(h, true);
  w.IkManager(kIkChains[2]);
  w.IkManager(kIkChains[3]);
  w.AddCustomIk();
}

void IkOff(SharedWorld& w) {
  for (uint32_t h : kIkChains) w.IkChain(h, false);
  w.Cache310(kIkChains[2]);
  w.Cache310(kIkChains[3]);
  w.CustomIkOff();
}

void MoveSharedActivate(MoveShared& s, SharedWorld& w) {
  SharedActivate(s.b, w);
  s.fwd = V(w.ActorTransform().r[2]);
  s.lean = 0.0f, s.leanVel = 0.0f;
  s.clipHash = 0, s.kind = 0;
  s.anim2 = 0;
  s.moverTuned = 0;
  s.speedMode = -1;
  s.clipPhase = F(0x7149f2ca);
  s.rate = F(0x7149f2ca), s.rateVel = 0.0f;
  s.curAnim2 = 0xffffffffu;
  s.maxRate = F(0x7149f2ca);
}

void MoveSharedOnEnter(MoveShared& s, uint32_t entity, uint8_t flags, float f50, SharedWorld& w) {
  SharedOnEnter(s.b, entity, w);
  CrawlConfig c = w.Config();
  w.MoverF5c8(c.f08, c.f0c, float(sf(c.f10) * F(0x3c8efa35)));
  for (int i = 0; i < 4; i++) s.leanK[i] = c.leanK[i];
  s.leanLo = c.leanLo, s.leanHi = c.leanHi;
  w.CrawlTags();
  s.curClip = 0;
  uint32_t anim;
  bool f4;
  if (w.Layer0(&anim, &f4) && !f4 && (flags & 0x10)) {
    s.curClip = s.clipHash = anim;
    s.curAnim2 = w.Layer0Var(0xbcb74ebf);
  } else if (flags & 1) {
    s.clipHash = 0x3cea963b;
  } else if (flags & 2) {
    s.clipHash = 0x94ec17a6;
  } else if (flags & 4) {
    s.clipHash = 0x80086153;
  } else if (flags & 8) {
    s.clipHash = 0xd7391c3b;
  } else if (s.clipHash == 0) {
    uint32_t idle = w.AltIdle() ? 0xd767df82 : 0x428afc8e;
    if (!w.GraphHasAnim(idle)) s.clipHash = idle;
  }
  MoveSharedClips(s, w);
  w.SurfaceProbe(true);
  IkOn(w);
  if (Abs(f50) > F(0x38d1b717)) w.CustomIkSnap();
  if (w.TuneMoverCheck()) {
    w.TuneMover();
    s.moverTuned = 1;
  }
}

void MoveSharedOnExit(MoveShared& s, const SharedExit& x, SharedWorld& w) {
  w.SurfaceProbe(false);
  if (s.moverTuned) w.UntuneMover();
  bool toMove = x.next && w.NextIsA(kCrawlMove);
  bool toIdle = x.next && w.NextIsA(kCrawlIdle);
  if (!toMove && !toIdle) IkOff(w);
  SharedOnExit(x, w);
}

void MoveSharedMessage(MoveShared& s, SharedWorld& w) {
  w.MessageBase();
  w.MessageField(0x8011f4c8, &s.speedMode, 4);
  w.MessageField(0xaed29f20, &s.clipHash, 4);
  w.MessageField(0xa8ee1a0a, &s.clipPhase, 4);
  w.MessageField(0xbcb74ebf, &s.anim2, 4);
  w.MessageField(0xc6d5613e, &s.kind, 4);
  MoveSharedClips(s, w);
  MoveSharedRate(s, w);
}

void MoveSharedBatch(MoveShared& s, SharedWorld& w) {
  SharedRefresh(s.b, w);
  s.fwd = V(w.ActorTransform().r[2]);
}

void MoveSharedClips(MoveShared& s, SharedWorld& w) {
  int32_t e = w.SpeedIndex(w.GraphVarU(0xe2e03384));
  bool changed = s.curClip != s.clipHash && s.clipHash != 0;
  if (e != s.speedMode) {
    if (changed) w.Layer0Restart(0xe2e03384);
    w.GraphVarInt(0xe2e03384, w.SpeedValue(s.speedMode));
  }
  if (s.curAnim2 != s.anim2)
    w.Layer0Reset(0xbcb74ebf);
  else if (!changed)
    return;
  if (std::islessgreater(s.clipPhase, F(0x7149f2ca))) w.GraphVar(0xa8ee1a0a, s.clipPhase);
  w.GraphVarHash(0xbcb74ebf, s.anim2);
  w.RequestRestart(s.clipHash, 0xe2e03384);
  s.curClip = s.clipHash;
  s.curAnim2 = s.anim2;
}

void MoveSharedRate(MoveShared& s, SharedWorld& w) {
  uint32_t cur = s.curClip;
  bool strafe = cur == 0x3cea963b || cur == 0x94ec17a6 || cur == 0x80086153 || cur == 0xd7391c3b;
  uint32_t idle = w.AltIdle() ? 0xd767df82 : 0x428afc8e;
  if ((cur == idle && s.kind == 0) || s.kind == 2) {
    float speed = Speed(w.MoverVelocity(), false);
    sf r;
    if (!(speed >= F(0x3f400000)))
      r = 0.0f;
    else if (!(speed >= F(0x3fe00000)))
      r = Sat(((sf(speed) - F(0x3f400000)) + speed) - F(0x3f400000));
    else
      r = Sat((sf(speed) - F(0x3fe00000)) * F(0x3f4ccccd)) + F(0x3f800000);
    s.rate = float(r);
    float dt = w.Dt();
    s.rate = SpringStep(s.rate, float(r), &s.rateVel, F(0xc0800000), F(0xc1800000), F(0x41000000), dt);
    sf d = s.rate >= 1.0f ? sf(s.rate) + s.rate : sf(s.rate) + F(0x3f800000);
    w.AnimRate(float(fmin_sse(fmax_sse(sf(speed) / d, sf(F(0x3dcccccd))), sf(F(0x3fc00000)))));
    w.GraphVar(0x16753237, s.rate);
  } else if (s.kind == 3) {
    Vec3 v = w.MoverVelocity();
    sf len = fmax_sse(sf(w.LayerLength()), sf(F(0x3dcccccd)));
    float speed = Speed(v, true);
    w.AnimRate(float(fmin_sse(fmax_sse(sf(speed) / len, sf(0.0f)), sf(s.maxRate))));
  }

  sf t = 0.0f;
  if (!strafe) {
    const Vec3& f = s.fwd;
    Vec4 R = w.ActorTransform().r[1];
    sf d = (sf(R.x) * f.x + sf(R.y) * f.y) + sf(R.z) * f.z;
    Vec3 p{float(sf(f.x) - sf(R.x) * d), float(sf(f.y) - sf(R.y) * d), float(sf(f.z) - sf(R.z) * d)};
    Vec3 g = w.MoverFwd();
    sf d2 = (sf(g.x) * R.x + sf(R.y) * g.y) + sf(g.z) * R.z;
    Vec3 q{float(sf(g.x) - sf(R.x) * d2), float(sf(g.y) - sf(R.y) * d2), float(sf(g.z) - sf(R.z) * d2)};
    sf ang = sf(AngleBetweenUnnorm(p, q)) * F(0x42652ee0);
    sf side = ((sf(q.z) * p.y - sf(q.y) * p.z) * R.x + (sf(q.x) * p.z - sf(q.z) * p.x) * R.y) +
              (sf(q.y) * p.x - sf(q.x) * p.y) * R.z;
    t = sf(0.0f) < side ? ang : -ang;
  }
  bool grow = Abs(float(t)) >= Abs(s.lean);
  float k1 = grow ? s.leanK[2] : s.leanK[0], k2 = grow ? s.leanK[3] : s.leanK[1];
  float dt = w.Dt();
  s.lean = SpringStep(s.lean, float(t), &s.leanVel, k1, k2, F(0x44ff0000), dt);
  float k = Ramp(Abs(s.lean), s.leanLo, s.leanHi);
  sf c = Cos(float(sf(k) * F(0x40490fdb)));
  sf wgt = fmin_sse(fmax_sse((sf(1.0f) - c) * F(0x3f000000), sf(F(0x38d1b717))), sf(F(0x3f7ff972)));
  w.GraphVar(0xf8d44865, float(sf(0.0f) <= s.lean ? wgt : -wgt));
}

void IdleSharedActivate(IdleShared& s, SharedWorld& w) {
  SharedActivate(s.b, w);
  s.pitchLim = F(0x3fc90fdb);
  s.yawLim = F(0x40490fdb);
  s.headPitchLim = F(0x3f060a92);
  s.headYawLim = F(0x3f91361e);
  s.pitch = s.yaw = 0.0f;
  s.f1f4 = -1.0f;
  s.idleClip = 0x71907ee3;
  s.pendingClip = 0;
  s.pendingEnd = 1000.0f;
  s.snapFrames = 0;
  s.start = kI4;
  s.constraint = 0;
}

void IdleSharedOnEnter(IdleShared& s, uint32_t entity, const IdleRequest& r, SharedWorld& w) {
  SharedOnEnter(s.b, entity, w);
  float rate = r.rate;
  if (!(rate >= 0.0f)) {
    rate = 0.0f;
    uint32_t anim;
    Vec3 f;
    if (w.ControllerClip(&anim, &f)) {
      float v1 = 0.0f, v2 = 0.5f;
      if (anim == 0x428afc8e) {
        w.ControllerParam(0xf8d44865, &v1);
        w.ControllerParam(0xa1eeb2b6, &v2);
      }
      if (!(Abs(v1) > 1.0f) && !(Abs(float(sf(0.5f) - v2)) > F(0x3dcccccd)) && !(0.0f > f.x) && !(f.z >= 0.5f))
        rate = !(f.z > -0.5f) ? 0.5f : f.y <= f.z ? 0.75f : 0.25f;
    }
  }
  s.pendingClip = r.clip;
  float blend = (r.flags & 2) ? 0.0f : 1.0f;
  w.GraphVar(0xa8ee1a0a, rate);
  bool requested = false;
  if (s.pendingClip == 0) {
    w.GraphRequest(s.idleClip, blend);
  } else {
    uint32_t anim;
    bool f4;
    if (!w.Layer0(&anim, &f4) || anim != s.pendingClip) {
      requested = true;
      if (!w.GraphRequest(s.pendingClip, blend)) w.GraphRequest(s.idleClip, blend);
    }
  }
  w.CrawlTags();
  w.SurfaceProbe(true);
  s.snapFrames = (r.flags & 1) ? 3 : 0;
  s.start = Mul(r.pose, Inverse(s.b.ent));
  IkOn(w);
  if (!requested) w.CustomIkHold(false);
  if (Abs(r.f50) > F(0x38d1b717)) w.CustomIkSnap();
  uint32_t h;
  if ((r.flags & 4) && w.AddConstraint(&h)) {
    s.constraint = h;
    w.MoverConstraint(h);
  }
  w.TraversalTrackerClear();
}

void IdleSharedOnExit(IdleShared& s, const SharedExit& x, SharedWorld& w) {
  w.MoverConstraint(0);
  w.ReleaseHandle(&s.constraint);
  w.SurfaceProbe(false);
  bool toMove = x.next && w.NextIsA(kCrawlMove);
  bool toIdle = x.next && w.NextIsA(kCrawlIdle);
  bool toProwler = x.next && w.NextIsA(kProwlerWallCrawl);
  if (!toIdle) w.CustomIkHold(false);
  if (!toMove && !toIdle && !toProwler) IkOff(w);
  SharedOnExit(x, w);
}

void AimSplit(float yaw, float pitch, float yawLim, float pitchLim, float* oYaw, float* oPitch, SharedWorld& w) {
  *oYaw = 0.0f;
  *oPitch = 0.0f;
  float lo1 = yawLim < yaw ? 0.0f : -yawLim;
  float m1 = fmin_sse(yaw, yawLim);
  float hi1 = m1 < lo1 ? 0.0f : yawLim;
  float lo2 = pitchLim < pitch ? 0.0f : -pitchLim;
  float c1 = fmax_sse(m1, lo1);
  float m2 = fmin_sse(pitch, pitchLim);
  float hi2 = m2 < lo2 ? 0.0f : pitchLim;
  float c2 = fmax_sse(m2, lo2);
  Vec3 p;
  if (!w.AimBone(&p)) return;
  const float k = F(0x3c23d70a);
  if (!(Abs(p.x) > k) && !(Abs(p.y) > k) && !(Abs(p.z) > k)) return;
  float a = Atan2(p.x, p.z);
  float e = NegElev(p);
  *oYaw = fmin_sse(fmax_sse(float(sf(c1) - a), lo1), hi1);
  *oPitch = fmin_sse(fmax_sse(float(sf(c2) - e), lo2), hi2);
}

void IdleSharedMessage(IdleShared& s, SharedWorld& w) {
  if (!w.MessageField(0x3cb31d7d, &s.yaw, 4)) return;
  if (!w.MessageField(0x3ecc7218, &s.pitch, 4)) return;
  float pw = Ramp(s.pitch, -s.pitchLim, s.pitchLim);
  float yw = Ramp(s.yaw, -s.yawLim, s.yawLim);
  w.GraphVar(0xb9381d66, yw);
  w.GraphVar(0x9de5bef1, pw);
  float oYaw, oPitch;
  AimSplit(s.yaw, s.pitch, s.headYawLim, s.headPitchLim, &oYaw, &oPitch, w);
  float a = Ramp(oPitch, -s.headPitchLim, s.headPitchLim);
  float b = Ramp(oYaw, -s.headYawLim, s.headYawLim);
  w.GraphVar(0x18f48f09, b);
  w.GraphVar(0x2be47be1, a);
}

void IdleSharedPending(IdleShared& s, SharedWorld& w) {
  if (s.pendingClip == 0) return;
  float phase, len;
  if (!w.GraphAnimTime(s.pendingClip, &phase, &len)) return;
  if (!(sf(len) * phase > s.pendingEnd) && w.GraphA0Bit() && !w.GraphA8Bit()) return;
  w.GraphRequest(s.idleClip, -1.0f);
  s.pendingClip = 0;
  w.CustomIkHold(true);
}

void IdleSharedMotion(IdleShared& s, float dt, SharedWorld& w) {
  if (s.snapFrames > 0) {
    Mat4 M = Mul(s.start, s.b.ent);
    w.MoverPose(M);
    w.SetMoverUp(V(M.r[1]));
    s.snapFrames--;
    w.HmmFacing(V(M.r[2]));
    w.MoverMove({0, 0, 0}, V(M.r[2]));
    return;
  }
  Vec3 up = w.MoverUp();
  Vec3 f = w.MoverFwd();
  if (Abs(up.y) > F(0x3f7d70a4)) {
    Vec4 r2 = w.ActorTransform().r[2];
    sf d = (sf(up.y) * r2.y + sf(r2.x) * up.x) + sf(up.z) * r2.z;
    sf px = sf(r2.x) - d * up.x, pz = sf(r2.z) - sf(up.z) * d, py = sf(r2.y) - d * up.y;
    sf m = fmax_sse(fmax_sse(Abs(float(pz)), Abs(float(py))), Abs(float(px)));
    if (m > sf(0.0f)) {
      sf inv = sf(1.0f) / m;
      sf a = inv * py, c = inv * pz, b = inv * px;
      sf il = sf(1.0f) / sqrt_ss((a * a + b * b) + c * c);
      f = {float(il * b), float(il * a), float(il * c)};
    } else {
      f = {float(px), float(py), float(pz)};
    }
  }
  Vec3 R = w.GraphRoot();
  Mat4 A;
  Vec3 sc;
  Vec3 r0{1, 0, 0}, r1{0, 1, 0}, r2{0, 0, 1};
  if (w.ActorScaled(&A, &sc)) {
    sf i2 = sc.z > 0.0f ? sf(1.0f) / sc.z : sf(0.0f);
    sf i1 = sc.y > 0.0f ? sf(1.0f) / sc.y : sf(0.0f);
    sf i0 = sc.x > 0.0f ? sf(1.0f) / sc.x : sf(0.0f);
    r0 = {float(i0 * A.r[0].x), float(i0 * A.r[0].y), float(i0 * A.r[0].z)};
    r1 = {float(i1 * A.r[1].x), float(i1 * A.r[1].y), float(i1 * A.r[1].z)};
    r2 = {float(i2 * A.r[2].x), float(i2 * A.r[2].y), float(i2 * A.r[2].z)};
  }
  Vec3 D{float((sf(r1.x) * R.y + sf(R.x) * r0.x) + sf(r2.x) * R.z),
         float((sf(r1.y) * R.y + sf(r0.y) * R.x) + sf(r2.y) * R.z),
         float((sf(r1.z) * R.y + sf(r0.z) * R.x) + sf(r2.z) * R.z)};
  if (s.pendingClip != 0) {
    Vec3 disp = D, dir = f, target{0, 0, 0}, offset{0, 0, 0};
    if (w.TrackerQuery(&disp, &dir, &target, &offset, w.Mover2f8())) {
      const Vec3 p = w.ActorPosition();
      const Vec3 a{float(sf(offset.x) + p.x), float(sf(offset.y) + p.y), float(sf(offset.z) + p.z)};
      const Vec3 t = MoveTowardsV(a, target, F(0x3e800000), dt);
      const Vec3 p2 = w.ActorPosition();
      D = {float(sf(t.x) - p2.x), float(sf(t.y) - p2.y), float(sf(t.z) - p2.z)};
    }
  }
  w.MoverMove(D, f);
}

}  // namespace msm2::wallcrawl
