// HeroStateZipToPointLaunch processor phases: play rate vf33 0x139c5c0, intro exit 0x13a1af0, arrival 0x139d2b0 / 0x139d570, StartFlying 0x13a12f0. docs/re/pointlaunch.md section 5.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

#include "msm2/anim_zip.h"
#include "msm2/launch.h"

namespace msm2::launch {

namespace {

// 0x8a2460 (also MulMat3 in the camera port): out[i][j] = (a[i].x*b[0][j] + a[i].y*b[1][j]) + a[i].z*b[2][j].
Mat3 MulM3(const Mat3& a, const Mat3& b) {
  Mat3 o;
  for (int i = 0; i < 3; i++) {
    o.r[i].x = (a.r[i].x * b.r[0].x + a.r[i].y * b.r[1].x) + a.r[i].z * b.r[2].x;
    o.r[i].y = (a.r[i].x * b.r[0].y + a.r[i].y * b.r[1].y) + a.r[i].z * b.r[2].y;
    o.r[i].z = (a.r[i].x * b.r[0].z + a.r[i].y * b.r[1].z) + a.r[i].z * b.r[2].z;
  }
  return o;
}

constexpr float kOne = 1.0f;

Vec3 TargetPos(const ZipToPointLaunch& p) { return {p.Target[3][0], p.Target[3][1], p.Target[3][2]}; }

}  // namespace

float LenXZ(float x, float z, float m) {
  const float s = kOne / m;
  const float zs = z * s, xs = x * s;
  const float r = std::sqrt(zs * zs + xs * xs) * m;
  return 0.0f < m ? r : 0.0f;
}

void PlayRate(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& e) {
  const float dur = g.LayerDuration(0);
  float phase;
  const float t = e.Layer0Phase(&phase) ? dur * phase : 0.0f;
  const float rem = fmax_sse(dur - t, 0.0f);
  const float tt = e.TimeToTarget();
  float rate = 1.0f;
  const uint32_t cur = p.Phase;
  if ((cur == p.PhaseApproach || cur == p.PhaseIntro2) && !p.F504 && !p.F505) {
    const bool late = cur == p.PhaseApproach && t > p.F49c;
    if (!p.F4e8 && !late) {
      rate = (p.F490 + p.F49c) / p.IntroTime;
    } else {
      e.ZipSpeedSetup();
      const float x = rem + FloatFromBits(0x3ea8f5c3);
      if (!(tt >= x) && !(tt < 0.001f)) rate = x / tt;
    }
  } else if (cur == p.PhaseIntro) {
    rate = 1.5f;
  } else if (cur == p.PhasePlanted) {
    rate = p.F50d ? FloatFromBits(0x3faccccd) : 1.0f;
  } else if (cur == p.PhaseFly) {
    if (p.Substate == 0) {
      if (!(t < p.FlyMinT) && !(tt < 0.001f)) rate = fmax_sse(rem / tt, FloatFromBits(0x3e19999a));
    } else if (p.Substate - 1 <= 1) {
      rate = p.FlyRate;
    }
  }
  g.SetRate(rate, 0);
}

void IntroNext(ZipToPointLaunch& p, const Mat4& H, anim::AnimGraph& g, ProcEngine& e) {
  const uint32_t cur = p.Phase;
  bool again;
  uint32_t next;
  if (cur == p.PhaseApproach || (cur == p.PhaseIntro2 && p.PhaseIntro2 != 0)) {
    again = true;
    next = p.PhaseApproach;
  } else {
    again = false;
    next = p.PhaseIntro2 != 0 ? p.PhaseIntro2 : p.PhaseApproach;
  }
  const uint32_t h = g.Request(next, -1.0f);
  if (g.HandleInstance(h) && p.F505 && !p.F506) g.SetInstanceFlag(0xb9381d66);
  p.Phase = next;
  if (again) return;
  if (p.F504 && p.F4ff) e.IntroAttach();
  if (p.F504 || p.F505) {
    p.IntroVel = {0.0f, 0.0f, 0.0f};
    p.EntryVel = {0.0f, 0.0f, 0.0f};
    p.IntroAccelXZ = -3.0f;
    p.IntroAccelY = -20.0f;
    return;
  }
  p.EntryVel = p.IntroVel = e.MoverVelocity();
  const Vec3 tp = TargetPos(p);
  const float dx = tp.x - H.r[3].x, dy = tp.y - H.r[3].y, dz = tp.z - H.r[3].z;
  const float mXZ = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), 0.0f));
  float dirX = dx, dirZ = dz;
  if (mXZ > 0.0f) {
    const float s = kOne / mXZ;
    const float zs = dz * s, xs = dx * s;
    const float k = kOne / std::sqrt(zs * zs + xs * xs);
    dirX = k * xs;
    dirZ = k * zs;
  }
  Vec3 tv;
  if (p.F502 && e.TrackerVelocity(&tv)) {
    p.EntryVel.x = tv.x * 4.0f + p.EntryVel.x;
    p.EntryVel.y = tv.y * 4.0f + p.EntryVel.y;
    p.EntryVel.z = tv.z * 4.0f + p.EntryVel.z;
    p.IntroVel = p.EntryVel;
  }
  const float vx = p.IntroVel.x, vz = p.IntroVel.z;
  const float distXZ = LenXZ(dx, dz, mXZ);
  const float speedXZ = LenXZ(vx, vz, fmax_sse(fabs_bits(vz), fabs_bits(vx)));
  const float mV = fmax_sse(fmax_sse(fabs_bits(vz), 0.0f), fabs_bits(vx));
  float vdx = vx, vdz = vz;
  if (mV > 0.0f) {
    const float s = kOne / mV;
    const float zs = s * vz, xs = s * vx;
    const float k = kOne / std::sqrt(zs * zs + xs * xs);
    vdx = k * xs;
    vdz = k * zs;
  }
  const float near = fmin_sse(speedXZ * p.IntroTime, distXZ * 0.75f) - 2.5f;
  const float A = near * fmax_sse(dirX * vdx + vdz * dirZ, 0.0f) + 2.5f;
  const float dist3 = Len({dx, dy, dz});
  bool setup = !(dist3 >= 1.5f);
  if (!setup && !(dist3 >= 8.0f)) {
    const Vec3 n = Norm({dx, dy, dz});
    const float dot = (vx * n.x + p.IntroVel.y * n.y) + p.IntroVel.z * n.z;
    const float tt = dot > 1.0f ? dist3 / dot : 1e30f;
    setup = !(tt >= 0.4f);
  }
  if (setup) e.ZipSpeedSetup();
  const float f = p.IntroTime;
  p.IntroAccelXZ = (speedXZ - f * 1.5f) * f >= A ? ((A - f * speedXZ) + (A - f * speedXZ)) / (f * f) : -3.0f;
  const float x = e.MoverHeight();
  float lo = 0.0f;
  if (x >= 4.0f) {
    const float L = Ramp(x, 8.0f, 30.0f);
    lo = -1.0f - (L + L);
  }
  const float f2 = p.IntroTime;
  const float vy = p.IntroVel.y;
  const float e5 = (vy - f2 * 10.0f) * f2;
  if (!(0.0f >= e.MoverF6dc())) {
    p.IntroAccelY = 0.0f;
  } else if (e5 > 3.0f) {
    const float a = 3.0f - vy * f2;
    p.IntroAccelY = (a + a) / (f2 * f2);
  } else if (!(e5 >= lo)) {
    const float a = lo - vy * f2;
    p.IntroAccelY = (a + a) / (f2 * f2);
  } else {
    p.IntroAccelY = -20.0f;
  }
}

void ArrivePlanted(ZipToPointLaunch& p, const Mat4& H, anim::AnimGraph& g, ProcEngine& e) {
  g.Request(p.PhasePlanted, -1.0f);
  p.Phase = p.PhasePlanted;
  Mat4 local;
  std::memcpy(&local, p.TargetInv, sizeof local);
  const Mat4 w = Mul(H, local);
  std::memcpy(p.PlantedWorld, &w, sizeof w);
  std::memcpy(&p.PlantHandle, &p.TargetHandle, 0x84);
  p.Planted = 1;
  e.PlantedMessages();
}

void ArriveWindow(ZipToPointLaunch& p, anim::AnimGraph& g, ProcEngine& e) {
  g.Request(p.PhaseWindow, -1.0f);
  p.Phase = p.PhaseWindow;
  e.WindowDetach();
  p.Planted = 0;
}

void StartFlying(ZipToPointLaunch& p, const Mat4& H, anim::AnimGraph& g, ProcEngine& e) {
  g.Restart(0);
  const uint8_t kind = e.TargetKind();
  if (kind == 8) e.SetGraphHash(0x4548da6, 0xc5de725a);
  else if (kind == 7) e.SetGraphHash(0x4548da6, 0xa3460509);
  if (p.F4fd || p.F4fe) e.BendableNotify();
  const uint32_t h = g.Request(p.PhaseFly, -1.0f);
  if (!g.HandleInstance(h)) return;
  p.Phase = p.PhaseFly;
  p.ZipTime = e.RequestedDuration();
  e.WarpInit();
  e.ZipSpeedSetup();
  if (!p.F50a && p.F50b) {
    e.TrackerLedge();
    p.F50a = 1;
  }
  p.F460 = 0.1f;
  e.GraphFlag();
  if (p.F4fe) e.HeroF32780();
  const Vec3 tp = TargetPos(p);
  if (p.Substate - 1 > 1) {
    if (p.UseTargetForward) {
      float dx = H.r[3].x - tp.x, dz = H.r[3].z - tp.z;
      const float m = fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx));
      const float s = kOne / m;
      const float zs = dz * s, xs = dx * s;
      const float r = std::sqrt(zs * zs + xs * xs) * m;
      const float len = 0.0f < m ? r : 0.0f;
      if (len > 1.0f) {
        dx = dx / len;
        dz = dz / len;
      }
      const float (&T)[4][4] = p.Target;
      p.LocalOffset = {T[0][0] * dx + T[0][2] * dz, T[1][2] * dz + T[1][0] * dx, dz * T[2][2] + T[2][0] * dx};
    }
  } else {
    const float L = Len({tp.x - H.r[3].x, tp.y - H.r[3].y, tp.z - H.r[3].z});
    const float k = L >= 1e-4f ? p.F4b4 / L : 2.0f;
    const float c = fmin_sse(fmax_sse(1.0f - (1.0f - k) * 0.5f, FloatFromBits(0x3f19999a)), 1.0f);
    p.FlyRate = c * p.FlyRateBase;
  }
  const bool side = p.F503 && kind && !(kind - 2u <= 1u);
  const bool ledge = p.F503 && kind && kind - 2u <= 1u;
  const struct {
    uint32_t bit;
    bool on;
  } bits[] = {{0x80000, side}, {0x100000, ledge}, {0x4000, p.F50c != 0}, {0x10000, false}};
  for (const auto& b : bits) {
    if (((p.ObjFlags & b.bit) != 0) == b.on) continue;
    e.ObjSetFlag(b.bit, b.on);
    p.ObjFlags = b.on ? p.ObjFlags | b.bit : p.ObjFlags & ~b.bit;
  }
}

HoldStep Hold(const ZipToPointLaunch& p, const Mat4& hero, ProcEngine& e) {
  HoldStep s{};
  Vec3 up = {hero.r[1].x, hero.r[1].y, hero.r[1].z};
  Vec3 fwd = {hero.r[2].x, hero.r[2].y, hero.r[2].z};
  Vec3 pos = {hero.r[3].x, hero.r[3].y, hero.r[3].z};
  if (p.Phase == p.PhaseApproach2) {
    float dx = p.Target[3][0] - pos.x, dy = p.Target[3][1] - pos.y, dz = p.Target[3][2] - pos.z;
    float dot = (dy * up.y + dx * up.x) + dz * up.z;
    Vec3 h = {dx - up.x * dot, dy - up.y * dot, dz - up.z * dot};
    float m = fmax_sse(fabs_bits(h.z), fabs_bits(h.x));
    float inv = 1.0f / m;
    float a = h.z * inv, b = h.x * inv;
    float lenXZ = 0.0f < m ? std::sqrt(a * a + b * b) * m : 0.0f;
    if (!(lenXZ >= 0.001f)) h = fwd;
    float mm = fmax_sse(fmax_sse(fabs_bits(h.z), fabs_bits(h.y)), fabs_bits(h.x));
    Vec3 dir = fwd;
    if (mm > 0.0f) {
      float k = 1.0f / mm;
      float y = k * h.y, x = k * h.x, z = k * h.z;
      float r = 1.0f / std::sqrt((y * y + x * x) + z * z);
      dir = {x * r, y * r, z * r};
    }
    FacingRequest r;
    r.Dir = dir;
    r.F18 = !(AngleBetween(dir, fwd) >= FloatFromBits(0x3f490fdb));
    e.RequestFacing(&fwd, r);
  }
  if (p.F4ff) {
    s.SetUp = true;
    s.Up = up;
  }
  s.Basis = BasisFromDir(fwd, up);
  Vec3 pt;
  if (p.F504 && (p.F4fd || p.F4fe) && e.TrackerPoint(&pt)) s.Vel = {pt.x - pos.x, pt.y - pos.y, pt.z - pos.z};
  return s;
}

static Mat3 Rot3(const Mat4& m) {
  return {{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}};
}

// The turn of 0x13a3e40 / 0x13a32d0: (QuatToMat(pq) * T3) * MatSlerp(I, Inverse(QuatToMat(lq) * T3) * basis, f),
// f = (t - a) / (b - a) saturated (|b - a| <= 1e-4: 0 before a, 0.5 at a, 1 after).
static Mat3 AlignTurn(const Quat& lq, const Quat& pq, const Mat4& T, const Mat3& basis, float t, float a, float b) {
  const Mat3 T3 = Rot3(T);
  const Mat3 c = MulM3(Inverse(MulM3(QuatToMat(lq), T3)), basis);
  const Mat3 d = MulM3(QuatToMat(pq), T3);
  float w = b - a, f;
  if (fabs_bits(w) > FloatFromBits(0x38d1b717))
    f = fmin_sse(fmax_sse((t - a) / w, 0.0f), 1.0f);
  else if (!(t >= a))
    f = 0.0f;
  else
    f = a < t ? 1.0f : 0.5f;
  const Mat3 id = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  return MulM3(d, MatSlerp(id, c, f));
}

HoldStep Align(const Mat4& hero, const Mat4& T, const Mat3& basis, float a, float b, anim::AnimGraph& g,
               ProcEngine& e) {
  float t = g.LayerTime(0);
  Quat lq = e.LayerRootQuat();
  Quat pq;
  Vec3 pv;
  e.GraphRootPose(&pq, &pv);
  HoldStep s{};
  s.Basis = AlignTurn(lq, pq, T, basis, t, a, b);
  s.SetUp = true;
  s.Up = s.Basis.r[1];
  Vec3 pos = {(pv.z * T.r[2].x + T.r[0].x * pv.x) + (T.r[3].x + pv.y * T.r[1].x),
              (pv.y * T.r[1].y + T.r[3].y) + (pv.x * T.r[0].y + pv.z * T.r[2].y),
              (pv.x * T.r[0].z + pv.z * T.r[2].z) + (pv.y * T.r[1].z + T.r[3].z)};
  s.Vel = {pos.x - hero.r[3].x, pos.y - hero.r[3].y, pos.z - hero.r[3].z};
  return s;
}

HoldStep LateRoot(const ZipToPointLaunch& p, const Mat4* frame, anim::AnimGraph& g, ProcEngine& e) {
  const float t = g.LayerTime(0);
  const RootDelta r = e.GraphRoot(p.Phase == p.PhasePlanted ? p.F4d0 : p.FlyMaxT, t);
  Mat4 M;
  if (frame)
    M = *frame;
  else
    std::memcpy(&M, p.Target, sizeof M);
  const Vec3 a = e.ActorPosition();
  const Vec3& v = r.t;
  HoldStep s{};
  s.Vel = {((((M.r[0].x * v.x + M.r[1].x * v.y) + M.r[2].x * v.z) + M.r[3].x) + p.LateOffset.x) - a.x,
           ((((M.r[0].y * v.x + M.r[1].y * v.y) + M.r[2].y * v.z) + M.r[3].y) + p.LateOffset.y) - a.y,
           ((((M.r[0].z * v.x + M.r[1].z * v.y) + M.r[2].z * v.z) + M.r[3].z) + p.LateOffset.z) - a.z};
  const Mat3 F = MulM3(QuatToMat(r.q), Rot3(M));
  s.Up = F.r[1].y > 0.995f ? Vec3{0.0f, 1.0f, 0.0f} : F.r[1];
  s.Basis = BasisFromDirY(s.Up, F.r[2]);
  s.SetUp = true;
  return s;
}

HoldStep WarpToFrame(const ZipToPointLaunch& p, const Mat4& hero, float dt, const Mat4& frame, float end,
                     anim::AnimGraph& g, ProcEngine& e) {
  const Layer0Inst in = e.Layer0Instance();
  const float t = g.LayerTime(0);
  const float now = in.Duration * in.Phase, dtr = dt * in.Rate, te = fmin_sse(in.Duration, end);
  if (t >= te) return LateRoot(p, &frame, g, e);
  const Vec3 v = e.GraphRootVelocity();
  Quat pq;
  Vec3 pv;
  e.GraphRootPose(&pq, &pv);
  const RootDelta whole = e.ClipRootDelta();
  const RootDelta rest = e.Layer0Root(now, te);
  const float lenRest = Len(rest.t), lenWhole = Len(whole.t);
  float k;
  if (lenRest >= 0.001f)
    k = Len(v) / lenRest;
  else
    k = 0.001f < lenWhole ? 1.0f : dtr / (te - t);
  k = Sat(k);
  HoldStep s{};
  s.Vel = {k * (frame.r[3].x - hero.r[3].x), k * (frame.r[3].y - hero.r[3].y), k * (frame.r[3].z - hero.r[3].z)};
  s.Basis = AlignTurn(whole.q, pq, PlantedTarget(p), Rot3(frame), t, 0.0f, te);
  s.SetUp = true;
  s.Up = s.Basis.r[1];
  return s;
}

// (dx, 0, dz) normalized over XZ; unnormalized when both are 0.
Vec3 DirXZ(float dx, float dz) {
  const float dm = fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx));
  if (dm > 0.0f) {
    const float dk = kOne / dm, z = dk * dz, x = dk * dx;
    const float r = kOne / std::sqrt(z * z + x * x);
    dx = r * x;
    dz = r * z;
  }
  return {dx, 0.0f, dz};
}

// Hero-to-target XZ direction.
Vec3 TargetDirXZ(const ZipToPointLaunch& p, const Mat4& hero) {
  return DirXZ(p.Target[3][0] - hero.r[3].x, p.Target[3][2] - hero.r[3].z);
}

FlightStep IntroFly(ZipToPointLaunch& p, const Mat4& hero, float dt, ProcEngine& e) {
  if (e.IntroProbeHit(p)) {
    p.EntryVel = {0.0f, 0.0f, 0.0f};
    p.IntroAccelXZ = 0.0f;
    p.IntroAccelY = 0.0f;
  }
  p.IntroMoved = 1;
  const Vec3 v = p.EntryVel;
  const float m = fmax_sse(fmax_sse(fabs_bits(v.z), 0.0f), fabs_bits(v.x));
  const float k = kOne / m, zs = k * v.z, xs = k * v.x;
  const float hs = 0.0f < m ? std::sqrt(zs * zs + xs * xs) * m : 0.0f;
  float vy = dt * p.IntroAccelY + v.y;
  if (!(v.y >= FloatFromBits(0x38d1b717))) vy = fmin_sse(vy, 0.0f);
  const float h = fmax_sse(dt * p.IntroAccelXZ + hs, 0.0f);
  float nx = 0.0f, nz = 0.0f;
  if (h >= FloatFromBits(0x38d1b717)) {
    const float l2 = v.z * v.z + v.x * v.x;
    const float r = h / std::sqrt(l2);
    const bool tiny = l2 < FloatFromBits(0x26901d7d);
    nx = tiny ? h : r * v.x;
    nz = tiny ? 0.0f : r * v.z;
  }
  const float ny = 0.0f + vy;
  p.EntryVel = {nx, ny, nz};
  FlightStep s;
  s.Disp = {((v.x + nx) * 0.5f) * dt, ((ny + v.y) * 0.5f) * dt, ((v.z + nz) * 0.5f) * dt};
  s.Facing = p.FaceTargetForward ? Vec3{p.Target[2][0], p.Target[2][1], p.Target[2][2]} : TargetDirXZ(p, hero);
  if (!(e.TimeInState() >= 0.1f)) s.Facing = {hero.r[2].x, hero.r[2].y, hero.r[2].z};
  return s;
}

RootStep FollowRoot(const ZipToPointLaunch& p, const Mat4& hero, bool flag, ProcEngine& e) {
  RootStep s;
  s.Facing = TargetDirXZ(p, hero);
  const Vec3 v = e.GraphRootVelocity();
  const Vec4 &r0 = hero.r[0], &r1 = hero.r[1], &r2 = hero.r[2];
  s.Vel = {(r1.x * v.y + r0.x * v.x) + r2.x * v.z, (r1.y * v.y + r0.y * v.x) + r2.y * v.z,
           (r1.z * v.y + r0.z * v.x) + r2.z * v.z};
  FacingRequest r;
  r.Dir = s.Facing;
  r.F18 = flag;
  s.Faced = e.RequestFacing(&s.Facing, r);
  if (p.RootBackward && p.Phase == p.PhaseApproach2) {
    const float m = fmax_sse(fmax_sse(fabs_bits(v.z), fabs_bits(v.y)), fabs_bits(v.x));
    const float k = kOne / m, ys = v.y * k, xs = v.x * k, zs = v.z * k;
    const float len = 0.0f < m ? std::sqrt((ys * ys + xs * xs) + zs * zs) * m : 0.0f;
    s.Vel = {-(len * p.Target[2][0]), -(len * p.Target[2][1]), -(len * p.Target[2][2])};
  }
  return s;
}

FlightStep FlyRootPaced(ZipToPointLaunch& p, const Mat4& hero, const Vec3& vel, const Vec3& root, float layerTime) {
  const float hx = hero.r[3].x, hy = hero.r[3].y, hz = hero.r[3].z;
  const float tx = p.Target[3][0], ty = p.Target[3][1], tz = p.Target[3][2];
  const float a = hy - p.RootLift;
  const float dx = tx - hx, dy = ty - a, dz = tz - hz;
  float dist;
  {
    const float x = hx - tx, y = a - ty, z = hz - tz;
    const float m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
    const float k = kOne / m, xs = x * k, ys = y * k, zs = z * k;
    const float len = std::sqrt((ys * ys + xs * xs) + zs * zs) * m;
    dist = 0.0f < m ? len : 0.0f;
  }
  const float rootXZ = LenXZ(root.x, root.z, fmax_sse(fabs_bits(root.x), fabs_bits(root.z)));
  const float s = rootXZ >= 0.001f ? LenXZ(vel.x, vel.z, fmax_sse(fabs_bits(vel.x), fabs_bits(vel.z))) / rootXZ : kOne;
  const float ny = s * dy + a, nx = dx * s + hx, nz = dz * s + hz;
  float lift;
  if (!(layerTime >= p.F4b0)) {
    lift = vel.y + p.RootLift;
  } else {
    const float rd = fabs_bits(fmin_sse(root.y, 0.0f));
    const float r = rd >= 0.001f ? fabs_bits(fmin_sse(vel.y, 0.0f)) / rd : kOne;
    lift = fmax_sse(p.RootLift - p.RootLift * r, 0.0f);
  }
  p.RootLift = lift;
  FlightStep st;
  st.Disp = {nx - hx, (ny + lift) - hy, nz - hz};
  if (p.FaceTargetForward)
    st.Facing = {p.Target[2][0], p.Target[2][1], p.Target[2][2]};
  else if (dist >= 0.5f)
    st.Facing = DirXZ(dx, dz);
  else
    st.Facing = {hero.r[2].x, hero.r[2].y, hero.r[2].z};
  return st;
}

FlightStep FlyToTarget(ZipToPointLaunch& p, const Mat4& hero, const Vec3& vel) {
  const float hx = hero.r[3].x, hy = hero.r[3].y, hz = hero.r[3].z;
  const float a = hy - p.RootLift;
  const float dx = p.Target[3][0] - hx, dy = p.Target[3][1] - a, dz = p.Target[3][2] - hz;
  const float m = fmax_sse(fmax_sse(fabs_bits(dy), fabs_bits(dz)), fabs_bits(dx));
  const float k = kOne / m, xs = k * dx, ys = k * dy, zs = k * dz;
  const float speed = LenXZ(vel.x, vel.z, fmax_sse(fabs_bits(vel.x), fabs_bits(vel.z)));
  const float d2 = (dy * dy + dx * dx) + dz * dz;
  const float r = speed / std::sqrt(d2);
  const bool tiny = d2 < FloatFromBits(0x26901d7d);
  const float lift = p.RootLift + vel.y;
  FlightStep s;
  s.Disp = {((tiny ? speed : r * dx) + hx) - hx, (((tiny ? 0.0f : r * dy) + a) + lift) - hy,
            ((tiny ? 0.0f : r * dz) + hz) - hz};
  p.RootLift = lift;
  const float dist = 0.0f < m ? std::sqrt((ys * ys + xs * xs) + zs * zs) * m : 0.0f;
  if (p.FaceTargetForward)
    s.Facing = {p.Target[2][0], p.Target[2][1], p.Target[2][2]};
  else if (dist >= 0.5f)
    s.Facing = DirXZ(dx, dz);
  else
    s.Facing = {hero.r[2].x, hero.r[2].y, hero.r[2].z};
  return s;
}

// vf+0xc0 0x139b230: PlantedWorld * (snapshot +4, the copy of +0x104).
Mat4 PlantedTarget(const ZipToPointLaunch& p) {
  Mat4 a, b;
  std::memcpy(&a, p.PlantedWorld, sizeof a);
  std::memcpy(&b, p.PlantWorld, sizeof b);
  return Mul(a, b);
}

void PhaseMotion(ZipToPointLaunch& p, const Mat4& hero, float dt, anim::AnimGraph& g, ProcEngine& e) {
  p.IntroMoved = 0;
  if (p.F460 > 0.0f) {
    p.F460 = p.F460 - dt;
    if (!(p.F460 > 0.0f) && p.F500) e.MoverTimeScales();
  }
  const Vec3 up = {0.0f, 1.0f, 0.0f};
  const uint32_t ph = p.Phase;
  if (ph == p.PhaseIntro) {
    if (p.F4ff) {
      const Mat4 T = PlantedTarget(p);
      e.ApplyHold(Align(hero, T, BasisFromDir(DirXZ(T.r[1].x, T.r[1].z), up), 0.0f, p.AlignEnd, g, e));
    } else {
      e.ApplyHold(Hold(p, hero, e));
    }
  } else if (ph == p.PhaseApproach || ph == p.PhaseIntro2) {
    if (p.F504)
      e.ApplyHold(Hold(p, hero, e));
    else if (p.F505)
      e.MoverMove(FollowRoot(p, hero, false, e));
    else
      e.HeroMove(IntroFly(p, hero, dt, e));
  } else if (ph == p.PhaseApproach2) {
    if (p.F500)
      e.MoverMove(FollowRoot(p, hero, true, e));
    else if (!p.F4ff)
      e.ApplyHold(Hold(p, hero, e));
    else if (p.PhaseIntro != 0)
      e.MoverMove(FollowRoot(p, hero, true, e));
    else
      e.ApplyHold(Align(hero, PlantedTarget(p), BasisFromDir(TargetDirXZ(p, hero), up), 0.0f, p.AlignEnd, g, e));
  } else {
    const float tip = ph == p.PhaseFly ? e.TimeInPhase() : 0.0f;
    if (ph == p.PhaseFly && p.Substate != 0) {
      if (tip > p.FlyMaxT) {
        e.ApplyHold(LateRoot(p, nullptr, g, e));
        return;
      }
      if (!(tip >= p.FlyMinT)) {
        e.HeroMove(FlyToTarget(p, hero, e.GraphRootVelocity()));
        return;
      }
      if (!(0.0f >= p.F4b0) || p.Substate == 2) {
        e.HeroMove(FlyRootPaced(p, hero, e.GraphRootVelocity(), e.ClipRootMotion(), g.LayerTime(0)));
        return;
      }
      const Vec3 hp = {hero.r[3].x, hero.r[3].y, hero.r[3].z}, hu = {hero.r[1].x, hero.r[1].y, hero.r[1].z};
      const Vec3 tf = {p.Target[2][0], p.Target[2][1], p.Target[2][2]};
      const Vec3 tp = {p.Target[3][0], p.Target[3][1], p.Target[3][2]};
      p.Warp.Frame = BasisFromDirPos(hp, tf, hu);
      p.Warp.HasFrame = 1;
      Vec3 pos = {0.0f, 0.0f, 0.0f}, dir = tf;
      WarpUpdate(p.Warp, &pos, &dir, tp, tf, p.FlyMaxT, dt, e.Warp());
      e.HeroMove({{pos.x - hp.x, pos.y - hp.y, pos.z - hp.z}, dir});
      return;
    }
    float H[4][4];
    std::memcpy(H, &hero, sizeof H);
    e.HeroMove(FlightUpdate(p, H, dt));
  }
}

void PhaseChange(ZipToPointLaunch& p, const Mat4& hero, anim::AnimGraph& g, ProcEngine& e) {
  const float t = g.LayerTime(0);
  const bool done = e.LayerDone();
  if (p.WindowSwap && p.Phase != p.PhaseWindow) {
    const uint8_t s = e.GraphHash(0x5398d53b) == 0xb5f3b93b;
    if (s != p.WindowAlt) {
      const bool alt = p.PhaseWindow == 0xa3d840c8 || p.PhaseWindow == 0x248b8f92;
      const uint32_t clip = s ? (alt ? 0x248b8f92 : 0xedc42226) : (alt ? 0xa3d840c8 : 0xfbb8c77e);
      if (clip != p.PhaseWindow) {
        p.PhaseWindow = clip;
        float r;
        if (e.WindowClipRange(clip, &r)) p.WindowMinT = fmax_sse(r, 0.0f);
      }
      p.WindowAlt = s;
    }
  }
  const uint32_t ph = p.Phase;
  if (ph == p.PhaseIntro) {
    if (done || t > p.IntroMaxT) IntroNext(p, hero, g, e);
    return;
  }
  if (ph == p.PhaseIntro2) {
    if (done) IntroNext(p, hero, g, e);
    return;
  }
  if (ph == p.PhaseApproach) {
    if (!((p.F4e8 && !p.F504 && !p.F505) || done)) return;
    if (p.PhaseApproach2 == 0) {
      StartFlying(p, hero, g, e);
      return;
    }
    if (g.HandleInstance(g.Request(p.PhaseApproach2, -1.0f))) {
      g.SetInstanceFlag(0xb9381d66);
      g.SetInstanceFlag(0x9de5bef1);
    }
    p.Phase = p.PhaseApproach2;
    return;
  }
  if (ph == p.PhaseApproach2 && done) {
    StartFlying(p, hero, g, e);
    return;
  }
  if (ph == p.PhaseFly && done) {
    e.FlightDoneMessage(p.TargetHandle);
    if (p.F50b && ((0.05f > p.PlantMinT && !p.F509) || (p.PhasePlanted == 0 && p.PhaseWindow != 0)))
      ArriveWindow(p, g, e);
    else
      ArrivePlanted(p, hero, g, e);
    return;
  }
  if (ph == p.PhasePlanted && !p.F509 && p.F50b && t >= p.PlantMinT) ArriveWindow(p, g, e);
}

void BatchStep(ZipToPointLaunch& p, float dt, anim::AnimGraph& g, ProcEngine& e) {
  PhaseMotion(p, e.HeroMatrix(), dt * p.TimeScale, g, e);
  Mat4 target;
  std::memcpy(&target, p.Target, sizeof target);
  anim::ZipAnimVars(anim::ZipAnimProcAt(reinterpret_cast<const uint8_t*>(&p)), target, e.HeroMatrix(), p.Phase, g);
  const uint32_t ph = p.Phase;
  PhaseChange(p, e.HeroMatrix(), g, e);
  if (p.Phase != ph) {
    std::memcpy(&target, p.Target, sizeof target);
    anim::ZipAnimVars(anim::ZipAnimProcAt(reinterpret_cast<const uint8_t*>(&p)), target, e.HeroMatrix(), p.Phase, g);
  }
  PlayRate(p, g, e);
  e.TargetNotify();
}

void AirSlingValidation(ZipToPointLaunch& p, const Mat4& hero, float dt, ProcEngine& e) {
  const Vec4& h = hero.r[3];
  const Vec3 v = p.EntryVel;
  const float y1 = h.y + kOne;
  const float k2 = dt + dt, k4 = dt * 4.0f;
  const Vec3 a = {v.x * k2 + h.x, v.y * k2 + y1, h.z + v.z * k2};
  const Vec3 b = {v.x * k4 + h.x, v.y * k4 + y1, h.z + v.z * k4};
  const Vec3 t = TargetPos(p);
  const float dx = t.x - a.x, dy = t.y - a.y, dz = t.z - a.z;
  float ox = 0.0f, oz = 0.0f;
  if (dy > 0.2f) {
    float ny = dy;
    const float m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
    if (m > 0.0f) {
      const float k = kOne / m;
      const float sz = k * dz, sy = k * dy, sx = k * dx;
      ny = sy / std::sqrt((sx * sx + sy * sy) + sz * sz);
    }
    const float c = -fmax_sse(ny, 0.5f);
    const float l2 = dx * dx + dz * dz;
    const float s = c / std::sqrt(l2);
    const bool flat = l2 < 1e-15f;
    ox = flat ? c : s * dx;
    oz = flat ? 0.0f : s * dz;
  }
  const Vec3 end = {ox + t.x, t.y + 1.1f, t.z + oz};
  const uint32_t ha = e.SlingSweep(a, end, 0.4f);
  std::memcpy(p.Probe[0], &ha, 4);
  const uint32_t hb = e.SlingSweep(b, end, 0.4f);
  std::memcpy(p.Probe[1], &hb, 4);
}

void ProcOnExit(ZipToPointLaunch& p, ExitTo next, const Vec3& up, ProcExitEngine& e) {
  e.BaseExit();
  if (uint8_t* m = e.Mover()) {
    uint32_t f154, f77c;
    std::memcpy(&f154, m + 0x154, 4);
    std::memcpy(&f77c, m + 0x77c, 4);
    f154 &= ~1u;
    f77c &= ~0x200u;
    std::memcpy(m + 0x154, &f154, 4);
    std::memcpy(m + 0x77c, &f77c, 4);
    e.MoverFlagsClear();
    if (p.F50f) {
      std::memcpy(&f154, m + 0x154, 4);
      f154 |= 0x40000u;
      std::memcpy(m + 0x154, &f154, 4);
    }
    if (p.F500) e.MoverTimeScales();
    std::memcpy(m + 0x104, &up, 12);
    e.MoverUp(up);
    e.RiderRelease();
  }
  e.TargetExit();
  e.MoverManagerExit();
  if (p.F507) e.TrackerExit();
  if (next == ExitTo::Fall) e.GraphRestart();
  if (p.F517) e.Signal(1);
  e.Signal(0x27);
  e.WebLines(true);
  if (e.ReservationRelease()) p.HeroComp1c = 0;
  e.CustomActorExit();
  e.ObjClear(p.ObjFlags);
  e.Flag2a8();
  e.GraphHash(0x4548da6, 0xfe3ea8d6);
  if (next != ExitTo::None) e.ExitMessage(p.TargetHandle);
}

void WebLines(ZipToPointLaunch& p, bool stop, WebLineEngine& e) {
  if (!p.WebLinesOn) return;
  const float t = e.TimeInPhase();
  const Vec3 at{p.Target[3][0], p.Target[3][1], p.Target[3][2]};
  e.ReserveSpace(p.HeroComp1c, at);
  if (t > p.EventTime && p.Phase == p.EventClip && e.Ropes()) {
    if (p.Lines[0] == 0) {
      int64_t ref;
      std::memcpy(&ref, p.EventData, sizeof ref);
      const uint64_t cfg = ref < 0 ? e.RopeAsset(uint64_t(ref)) : 0;
      int next = 0;
      if (p.EventMode == 0 || p.EventMode == 1 || p.EventMode == 3) {
        e.Acquire(&p.Lines[0], 3, 1, cfg);
        next = 1;
      }
      if (p.EventMode == 2 || p.EventMode == 3) e.Acquire(&p.Lines[next], 3, 0, cfg);
    }
    for (const uint32_t h : p.Lines)
      if (h) e.SetFarEntity(h, p.TargetHandle, at);
  }
  if (stop || (t > p.RangeTime && p.Phase == p.RangeClip)) {
    if (e.Ropes()) {
      if (p.Lines[0] == 0) {
        e.ReleaseDelayed();
      } else {
        e.ReleaseHandle(&p.Lines[0]);
        e.ReleaseHandle(&p.Lines[1]);
      }
    }
    p.EventTime = p.RangeTime = FloatFromBits(0x7149f2ca);
  }
}

}  // namespace msm2::launch
