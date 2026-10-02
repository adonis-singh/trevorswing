// HeroStateZipToPointLaunch processor OnEnter vf11 0x1399e70 and its parts. docs/re/pointlaunch.md section 6.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/anim_zip.h"
#include "msm2/launch_proc_enter.h"

namespace msm2::launch {

namespace {

constexpr uint64_t kPathComp = 0xae9d900;  // ClassInfo RVAs
constexpr float kNone = 1e30f;             // LedgeT without a ledge (0x7149f2ca)

Mat4 M(const float (&a)[4][4]) {
  Mat4 m;
  std::memcpy(&m, a, sizeof m);
  return m;
}

void Put(float (&a)[4][4], const Mat4& m) { std::memcpy(a, &m, sizeof m); }

Mat4 Identity() {
  Mat4 m{};
  m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1.0f;
  return m;
}

// ucomiss against 0 with jne: NaN counts as zero.
bool Nonzero(float v) { return v < 0.0f || v > 0.0f; }
bool Nonzero(const Vec3& v) { return Nonzero(v.x) || Nonzero(v.y) || Nonzero(v.z); }

// ucomiss against 1e30 with je: NaN counts as no ledge.
bool HasLedgeT(float t) { return t < kNone || t > kNone; }

// (v.x*a[0] + v.y*a[1]) + v.z*a[2] over the rotation rows of `a`.
Vec3 Rotate(const Vec3& v, const float (&a)[4][4]) {
  return {(v.x * a[0][0] + v.y * a[1][0]) + v.z * a[2][0], (v.x * a[0][1] + v.y * a[1][1]) + v.z * a[2][1],
          (v.x * a[0][2] + v.y * a[1][2]) + v.z * a[2][2]};
}

[[noreturn]] void NotPorted(const char* what) {
  std::fprintf(stderr, "launch OnEnter: %s not ported\n", what);
  std::abort();
}

// One entity reference: world matrix (identity without the entity) and its inverse.
const Entity* Ref(uint32_t handle, float (&world)[4][4], float (&inv)[4][4], EnterEngine& e) {
  const Entity* ent = e.Resolve(handle);
  const Mat4 w = ent ? e.EntityWorld(ent) : Identity();
  Put(world, w);
  Put(inv, Inverse(w));
  return ent;
}

}  // namespace

void EntityRefs(ZipToPointLaunch& p, EnterEngine& e) {
  const Entity* t = Ref(p.TargetHandle, p.TargetWorld, p.TargetInv, e);
  if (t && e.HasComponent(t, kPathComp)) {
    const ledge::CurveXform* x = e.Curve(t);
    if (!x) NotPorted("path component without a curve (0x394bc0 on null)");
    p.LocalPoint = Rotate(e.CurvePoint(*x, p.LedgeT), p.TargetInv);
    p.TargetLocal[3][0] = p.LocalPoint.x;
    p.TargetLocal[3][1] = p.LocalPoint.y;
    p.TargetLocal[3][2] = p.LocalPoint.z;
    p.TargetLocal[3][3] = 1.0f;
  }
  Ref(p.PlantHandle, p.PlantWorld, p.PlantInv, e);
}

void PlantTransform(ZipToPointLaunch& p) { Put(p.PlantedWorld, Mul(M(p.PlantedHero), M(p.PlantInv))); }

namespace {

// vf43 ledge branch 0x139d6e0: the ledge point pushed LedgeOffset along the facing, which is the hero forward
// across the entity up (or the hero row 1/2 XZ direction turned away when the ledge is just ahead), replaced by
// the hero-to-ledge direction or LedgeFacing when the ledge is more than 0.01 away across the up.
Mat4 LedgeTarget(const ZipToPointLaunch& p, const Mat4& W, const Mat4& H, const ledge::CurveXform& x, EnterEngine& e) {
  const Vec3 up = {W.r[1].x, W.r[1].y, W.r[1].z};
  const Vec3 pt = e.CurvePoint(x, p.LedgeT);
  const Vec3 d = {pt.x - H.r[3].x, pt.y - H.r[3].y, pt.z - H.r[3].z};
  const float k = (up.y * d.y + up.x * d.x) + up.z * d.z;
  Vec3 h = {d.x - up.x * k, d.y - up.y * k, d.z - up.z * k};
  const Vec4& f = H.r[2];
  const float kf = (f.x * up.x + f.y * up.y) + f.z * up.z;
  Vec3 dir = Norm({f.x - up.x * kf, f.y - up.y * kf, f.z - up.z * kf});
  if (p.F4ff || p.F500) {
    const Vec4& v = p.F4ff ? H.r[1] : H.r[2];
    if (!(fabs_bits(v.y) >= FloatFromBits(0x3f333333))) {
      const Vec3 n = Norm({v.x, 0.0f, v.z});
      const float a = (n.y * d.y + n.x * d.x) + n.z * d.z;
      if (a > 0.0f && !(a >= 0.5f)) {
        dir = -n;
        h = -h;
      }
    }
  }
  const float m = fmax_sse(fmax_sse(fabs_bits(h.z), fabs_bits(h.y)), fabs_bits(h.x));
  const float s = 1.0f / m, hx = h.x * s, hy = h.y * s, hz = h.z * s;
  const float len = std::sqrt((hx * hx + hy * hy) + hz * hz) * m;
  if ((0.0f < m ? len : 0.0f) > FloatFromBits(0x3c23d70a)) {
    const float eps = FloatFromBits(0x38d1b717);
    const Vec3& lf = p.LedgeFacing;
    const bool small = !(fabs_bits(lf.x) > eps) && !(fabs_bits(lf.y) > eps) && !(fabs_bits(lf.z) > eps);  // 0x13a5190
    dir = small ? Norm(h) : lf;
  }
  const float o = p.LedgeOffset;
  return BasisFromDirPos({o * dir.x + pt.x, o * dir.y + pt.y, dir.z * o + pt.z}, dir, up);
}

}  // namespace

void TargetTransform(ZipToPointLaunch& p, ProcEngine& pe, EnterEngine& e) {
  const Mat4 H = pe.HeroMatrix();
  const Entity* t = e.Resolve(p.TargetHandle);
  Mat4 T;
  if (!t) {
    T = BasisFromDirPos(p.LocalPoint, p.ForcedFacing, {0.0f, 1.0f, 0.0f});
  } else {
    T = e.EntityWorld(t);
    const ledge::CurveXform* x = e.Curve(t);
    if (x && HasLedgeT(p.LedgeT)) {
      T = LedgeTarget(p, T, H, *x, e);
    } else {
      if (p.Bone >= 0 && e.BoneLocator(t, uint8_t(p.Bone))) NotPorted("bone locator target 0x139dafd");
      const float(&W)[4][4] = p.TargetWorld;
      const Vec3 l = p.LocalPoint;
      T.r[3] = {(l.z * W[2][0] + l.x * W[0][0]) + (l.y * W[1][0] + W[3][0]),
                (l.z * W[2][1] + l.x * W[0][1]) + (l.y * W[1][1] + W[3][1]),
                (l.z * W[2][2] + l.x * W[0][2]) + (l.y * W[1][2] + W[3][2]), 1.0f};
    }
    const float(&W)[4][4] = p.TargetWorld;
    if (e.CustomLaunch(t)) NotPorted("CustomPointLaunch target 0x139dcb2");
    if (Nonzero(p.ForcedFacing)) {
      const Vec3 up = {T.r[1].x, T.r[1].y, T.r[1].z};
      Vec3 d = Rotate(p.ForcedFacing, W);
      const float dot = (d.x * up.x + d.y * up.y) + d.z * up.z;
      d = Norm({d.x - dot * up.x, d.y - dot * up.y, d.z - dot * up.z});
      T = BasisFromDirPos({T.r[3].x, T.r[3].y, T.r[3].z}, d, up);
    }
  }
  Put(p.Target, T);
  Put(p.TargetLocal, Mul(T, M(p.TargetInv)));
}

void WorldRefresh(ZipToPointLaunch& p) {
  const float(&W)[4][4] = p.TargetWorld;
  p.WorldPoint = Rotate({W[3][0] + p.LocalPoint.x, W[3][1] + p.LocalPoint.y, W[3][2] + p.LocalPoint.z}, W);
  p.WorldFacing = Rotate(p.ForcedFacing, W);
  Put(p.Target, Mul(M(p.TargetLocal), M(p.TargetWorld)));
  Put(p.PlantedHero, Mul(M(p.PlantedWorld), M(p.PlantWorld)));
  p.ExitDir = Rotate(p.ExitDirLocal, W);
}

void ClipEvents(ZipToPointLaunch& p, const ClipInst& c, EnterEngine& e) {
  if (p.EventClip == 0) {
    float t;
    if (e.ClipEvent(c, 0xc2b52c3b, &t)) {
      const ZipEventPayload pl = e.ZipPayload();
      p.EventTime = t;
      std::memcpy(p.EventData, pl.Data, sizeof p.EventData);
      p.EventClip = c.Id;
      p.EventMode = p.F515 ? 1 : pl.Mode;
    } else if (e.ClipEvent(c, 0x430d2232, &t)) {
      p.WebLinesOn = 0;
    }
  }
  if (p.RangeClip == 0) {
    const float r = e.ClipRange(c, 0x430d2232);
    p.RangeTime = r;
    p.RangeClip = 0.0f <= r ? c.Id : 0;
  }
}

void IntroStart(ZipToPointLaunch& p, anim::AnimGraph& g) {
  g.Request(p.PhaseIntro, -1.0f);
  p.Phase = p.PhaseIntro;
  const Mat4 m = Mul(M(p.PlantedWorld), M(p.PlantWorld));
  const Vec3 fwd = {m.r[2].x, m.r[2].y, m.r[2].z};
  const Mat3 B = BasisFromDir(DirXZ(m.r[1].x, m.r[1].z), {0.0f, 1.0f, 0.0f});
  const float dot = (fwd.x * B.r[0].x + fwd.y * B.r[0].y) + fwd.z * B.r[0].z;
  float a = AngleBetween({0.0f, -1.0f, 0.0f}, fwd);
  if (!(0.0f <= dot)) a = FloatFromBits(0x40c90fdb) - a;
  g.SetVar(0xddb2b88c, Sat(a * FloatFromBits(0x3e22f983)));
  if (p.F4ff) {
    const float len = LenXZ(m.r[1].x, m.r[1].z, fmax_sse(fabs_bits(m.r[1].z), fabs_bits(m.r[1].x)));
    const float v = Sat(Atan2(m.r[1].y, len) * FloatFromBits(0xbf22f983) - -1.0f);
    g.SetVar(0xc725ab73, (v + 1.0f) * 0.5f);  // crc32 "Surface_Angle" (0x307b620)
  }
}

void ClipSetup(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e) {
  p.IntroTime = p.PhaseIntro2 == 0 ? FloatFromBits(0x3e99999a) : FloatFromBits(0x3ecccccd);
  p.F49c = !p.F504 && !p.F505 ? FloatFromBits(0x3e23d70a) : kNone;
  p.F490 = 0.0f;
  p.FlyMaxT = kNone;
  p.F4b0 = -1.0f;
  p.FlyMinT = -1.0f;
  p.F4b4 = 1.0f;
  p.Approach2Time = 0.0f;
  p.AlignEnd = 0.0f;
  p.PlantMinT = kNone;
  p.WindowMinT = kNone;
  p.PlantedTime = 0.0f;
  p.EventTime = FloatFromBits(0x3dcccccd);
  p.EventClip = 0;
  p.RangeTime = FloatFromBits(0x3e19999a);
  p.RangeClip = 0;
  p.EventMode = p.F515 ? 1 : 3;
  std::memset(p.EventData, 0, sizeof p.EventData);
  g.Restart(0);
  e.GraphBool(0xe205dc76, p.F507 != 0);
  e.GraphBool(0x65df552d, p.Mirror != 0);
  if (p.PhaseIntro2) {
    const ClipInst c = e.Clip(p.PhaseIntro2);
    if (c.Live) {
      ClipEvents(p, c, e);
      p.F490 = c.Duration;
    }
  }
  if (const ClipInst c = e.Clip(p.PhaseApproach); c.Live) ClipEvents(p, c, e);
  if (p.PhaseIntro) {
    const ClipInst c = e.Clip(p.PhaseIntro);
    if (c.Live) {
      const float r = e.ClipRange(c, 0x3bff28c9);
      p.IntroMaxT = !(r >= 0.0f) ? c.Duration : r;
    }
  }
  if (p.PhaseApproach2) {
    const ClipInst c = e.Clip(p.PhaseApproach2);
    if (c.Live) {
      p.Approach2Time = c.Duration;
      const float r = e.ClipRange(c, 0x54638a5f);
      p.AlignEnd = !(r >= 0.0f) ? p.Approach2Time * FloatFromBits(0x3f666666) : r;
      ClipEvents(p, c, e);
    }
  }
  if (const ClipInst c = e.Clip(p.PhaseFly); c.Live) {
    p.ZipTime = c.Duration;
    const float rt = e.ClipRange(c, 0x430d2232);
    p.RangeTime = rt < 0.0f ? FloatFromBits(0x3dcccccd) : rt;
    const float r = e.ClipRange(c, 0xafea2dde);
    p.FlyMaxT = !(r >= 0.0f) ? c.Duration : r;
    p.F4b0 = e.ClipRange(c, 0x4ca735f3);
    p.FlyMinT = e.ClipRange(c, 0x3425fd39);
    const Vec3 o = e.ClipRoot(c);
    const float m = fmax_sse(fabs_bits(o.x), fmax_sse(fabs_bits(o.z), fabs_bits(o.y)));
    const float s = 1.0f / m, x = s * o.x, y = s * o.y, z = s * o.z;
    const float len = std::sqrt((x * x + y * y) + z * z) * m;
    p.F4b4 = 0.0f < m ? len : 0.0f;
    ClipEvents(p, c, e);
  }
  if (const ClipInst c = e.Clip(p.PhasePlanted); c.Live) {
    p.PlantedTime = c.Duration;
    p.F4d0 = fmax_sse(e.ClipRange(c, 0xafea2dde), 0.0f);
    const float r = e.ClipRange(c, 0x3bff28c9);
    p.F4d4 = !(r >= 0.0f) ? p.PlantedTime : r;
    p.PlantMinT = FloatFromBits(0x3c23d70a);
    float t;
    if (e.ClipEvent(c, 0x9716c2cb, &t)) {
      uint32_t w = e.PlantPayload();
      p.PlantMinT = t;
      if (w == 0) w = p.PhaseWindow;
      if (w == 0) w = 0xfbb8c77e;
      p.PhaseWindow = w;
    }
  }
  float wr;
  if (pe.WindowClipRange(p.PhaseWindow, &wr)) p.WindowMinT = fmax_sse(wr, 0.0f);
  if (p.PhaseApproach && !p.EventClip) {
    p.EventClip = p.PhaseApproach;
    p.EventTime = FloatFromBits(0x3dcccccd);
  }
  if (p.EventClip && !p.RangeClip) {
    p.RangeClip = p.PhaseFly;
    p.RangeTime = p.EventClip == p.PhaseFly ? FloatFromBits(0x3dcccccd) + p.EventTime : FloatFromBits(0x3dcccccd);
  }
  g.Restart(0);
  const Mat4 H = pe.HeroMatrix();
  anim::ZipAnimVars(anim::ZipAnimProcAt(reinterpret_cast<const uint8_t*>(&p)), M(p.Target), H,
                    p.PhaseApproach ? p.PhaseApproach : p.PhaseFly, g);
  if (p.PhaseIntro) {
    IntroStart(p, g);
  } else if (p.PhaseApproach) {
    IntroNext(p, H, g, pe);
  } else {
    StartFlying(p, H, g, pe);
    if (p.Phase != p.PhaseFly) ArrivePlanted(p, H, g, pe);
  }
  PlayRate(p, g, pe);
}

void FacingSetup(ZipToPointLaunch& p, ProcEngine& pe, EnterEngine& e) {
  const ledge::CurveXform* x = nullptr;
  if (!Nonzero(p.ForcedFacing) && (p.F500 || (p.F4ff && p.PhaseIntro))) {
    if (const Entity* t = e.Resolve(p.TargetHandle)) x = e.Curve(t);
  }
  if (x && HasLedgeT(p.LedgeT) && e.CurveLength(*x) > 1.0f) {
    const Mat4 H = pe.HeroMatrix();
    const Vec3 pt = e.CurvePoint(*x, p.LedgeT);
    const float dx = pt.x - H.r[3].x, dz = pt.z - H.r[3].z;
    const float dist = LenXZ(dx, dz, fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx)));
    if (!(dist >= 2.0f)) {
      const Vec3 tl = e.CurveTangent(*x, p.LedgeT);
      const Mat4& X = x->m;
      const float tx = (tl.y * X.r[1].x + tl.x * X.r[0].x) + tl.z * X.r[2].x;
      const float tz = (tl.y * X.r[1].z + tl.x * X.r[0].z) + tl.z * X.r[2].z;
      Vec3 n = Norm({tz, 0.0f, -tx});
      const Vec4& ref = p.F500 ? H.r[2] : H.r[1];
      if (!((ref.y * n.y + ref.x * n.x) + n.z * ref.z >= 0.0f)) n = -n;
      const Vec3 u = dist >= FloatFromBits(0x3b449ba6) ? Norm({dx, 0.0f, dz}) : n;
      const bool near = !(fabs_bits(dz * n.z + dx * n.x) >= 0.5f);
      const float along = fabs_bits(dz * tz + dx * tx);
      const bool turn = !(along >= 1.0f) || fabs_bits((n.x * u.x + n.y * u.y) + u.z * n.z) > FloatFromBits(0x3ecccccd);
      if (near && turn) {
        const float s = Sat((along - 0.5f) * FloatFromBits(0x3ecccccd));
        p.FaceTargetForward = 1;
        p.RootBackward = 1;
        p.UseTargetForward = 1;
        p.LedgeFacing = SlerpDir(-n, u, s);
        TargetTransform(p, pe, e);
      }
    }
  }
  if (!p.UseTargetForward) {
    const Vec3 a = e.ActorPosition();
    const Vec3 d = Norm({p.Target[3][0] - a.x, p.Target[3][1] - a.y, p.Target[3][2] - a.z});
    const float len = LenXZ(d.x, d.z, fmax_sse(fabs_bits(d.x), fabs_bits(d.z)));
    p.UseTargetForward = !(Atan2(d.y, len) * FloatFromBits(0xc2652ee0) >= -50.0f);
  }
}

void ProcOnEnter(ZipToPointLaunch& p, const PointLaunchTD& td, anim::AnimGraph& g, ProcEngine& pe, EnterEngine& e) {
  e.StateEnter();
  p.PlantHandle = e.HandleId(td.Handle48);
  p.TargetHandle = e.HandleId(td.Entity);
  p.LocalPoint = td.Local;
  p.ForcedFacing = td.F38;
  p.Bone = td.F44;
  p.LedgeT = td.F58;
  p.LedgeOffset = td.F5c;
  p.PhaseIntro = td.Anim60;
  p.PhaseIntro2 = td.F64;
  p.PhaseApproach = td.Anim68;
  p.PhaseApproach2 = td.Anim6c;
  p.PhaseFly = td.Anim70;
  p.PhasePlanted = td.Anim74;
  p.PhaseWindow = td.Anim78;
  p.F4e4 = td.Anim7c;
  const uint8_t f2 = td.F82, f3 = td.F83, f4 = td.F84;
  p.AltSetup = f2 & 1;
  p.F507 = f3 >> 3 & 1;
  p.Mirror = f3 >> 4 & 1;
  p.F505 = f3 >> 5 & 1;
  p.F506 = f3 >> 6 & 1;
  p.F515 = f4 >> 5 & 1;
  p.F504 = !p.F505 && ((f2 & 0xfe) != 0 || (f3 & 1) != 0);
  p.F4fd = f2 >> 2 & 1;
  p.F4fe = f2 >> 1 & 1;
  p.F4ff = f2 >> 5 & 1;
  p.F500 = f2 >> 6 & 1;
  p.F501 = f2 >> 7;
  p.F502 = f4 >> 2 & 1;
  p.F503 = f3 >> 1 & 1;
  p.F50d = f4 & 1;
  p.Substate = td.F81;
  p.HeroComp1c = e.HeroComp1c();
  p.F513 = f4 >> 4 & 1;
  p.WindowSwap = f4 >> 7;
  p.Planted = 0;
  EntityRefs(p, e);
  PlantTransform(p);
  TargetTransform(p, pe, e);
  WorldRefresh(p);
  e.PlatformAttach(p.PlantHandle);
  const Entity* plant = e.Resolve(p.PlantHandle);
  const Entity* target = e.Resolve(p.TargetHandle);
  const uint64_t mp = e.Mover(plant), mt = e.Mover(target);
  p.F514 = mp != 0 && mp == mt;
  uint32_t fl = p.ObjFlags;
  if (f2 & 4) fl |= 0x80000;
  if (f2 & 2) fl |= 0x100000;
  if (f2 & 0x20) fl |= 0x4000;
  if (f2 & 0x40) fl |= 0x14000;
  if (f2 & 0x80) fl |= 0x80000;
  p.ObjFlags = fl;
  e.SetObjFlags(fl);
  e.HeroSignal();
  e.MoverFlags();
  p.F50f = e.TakeMoverBit18();
  e.TrackerFlag();
  ClipSetup(p, g, pe, e);
  uint32_t actor;
  if (target && e.CustomActor(target, &actor)) p.CustomActor = actor;
  e.Effect230();
  e.EnterMessages(target);
  if (p.F500) e.LiftFeet();
  FacingSetup(p, pe, e);
  if (p.F501) e.ClearTracker8();
  if (target) e.PathNotify(target);
  e.HeroCompA0();
}

void ProcBatchB(ZipToPointLaunch& p, float dt, ProcEngine& pe, EnterEngine& e) {
  if ((p.base1c[0x25 - 0x1c] & 3) != 1) return;
  if (p.IntroMoved && !p.F511) AirSlingValidation(p, pe.HeroMatrix(), dt * p.TimeScale, pe);
  if (p.Planted) {
    pe.WindowDetach();
    p.Planted = 0;
  }
  EntityRefs(p, e);
  WorldRefresh(p);
  pe.WebLines();
}

}  // namespace msm2::launch
