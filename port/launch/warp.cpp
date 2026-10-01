// Motion warp (engine code used by the point launch flight): docs/re/pointlaunch.md section 5.
#include <cmath>
#include <cstring>
#include <initializer_list>

#include "msm2/launch.h"

namespace msm2::launch {

namespace {

// rows: ((p.x*M0 + p.y*M1) + p.z*M2) + M3
Vec3 Xform(const Vec3& p, const Mat4& m) {
  return {((p.x * m.r[0].x + p.y * m.r[1].x) + p.z * m.r[2].x) + m.r[3].x,
          ((p.x * m.r[0].y + p.y * m.r[1].y) + p.z * m.r[2].y) + m.r[3].y,
          ((p.x * m.r[0].z + p.y * m.r[1].z) + p.z * m.r[2].z) + m.r[3].z};
}

// 0xf4c690
Quat QuatMul(const Quat& a, const Quat& b) {
  return {((a.x * b.w + b.x * a.w) - a.z * b.y) + a.y * b.z, ((a.y * b.w + a.z * b.x) + b.y * a.w) - b.z * a.x,
          ((a.z * b.w - a.y * b.x) + b.y * a.x) + b.z * a.w, ((b.w * a.w - a.x * b.x) - a.y * b.y) - b.z * a.z};
}

// 0x3127b50: angle from a to b about +Y.
float SignedAngle(const Vec3& a, const Vec3& b) {
  float d = fmin_sse(fmax_sse((a.y * b.y + b.x * a.x) + b.z * a.z, -1.0f), 1.0f);
  float cy = b.x * a.z - a.x * b.z;
  return Acos(d) * (0.0f <= cy ? 1.0f : -1.0f);
}

// 0x3129560
Vec3 RotateY(const Vec3& v, float ang) {
  float s, c;
  SinCos(&s, &c, ang);
  return {v.x * c + v.z * s, v.y, v.z * c - v.x * s};
}

// XZ direction scaled by the larger component first; fallback when both are zero.
Vec3 DirXZ(const Vec3& v, const Vec3& fallback) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.z), 0.0f), fabs_bits(v.x));
  if (!(m > 0.0f)) return fallback;
  float inv = 1.0f / m;
  float x = v.x * inv, z = v.z * inv;
  float r = 1.0f / std::sqrt(z * z + x * x);
  return {x * r, 0.0f, z * r};
}

// 0x32d1120
float AxisFactor(const MotionWarp& w, float a, float b, float rem, float dtc, float lim, float c) {
  float none = w.Complete ? 1.0f : 0.0f;
  if (!(lim < fabs_bits(c))) return rem > 0.0f ? fmin_sse(dtc / rem, 1.0f) : none;
  return fabs_bits(b) > 0.0f ? fmin_sse(fabs_bits(a / b), 1.0f) : none;
}

float Clamp(float v, float lim) { return fmin_sse(fmax_sse(-lim, v), lim); }

// ucomiss + je: equal or unordered.
bool Ueq(float a, float b) { return !(a < b) && !(a > b); }

// 0x32d0f90
void Window(WarpWindow& o, WarpEngine& e, float t0, float t1, const Quat& q0, const Vec3& sc) {
  RootDelta d = e.Root(t0, t1);
  float rem = o.Remaining;
  std::memset(&o, 0, sizeof o);
  o.Remaining = rem;
  o.Q = d.q;
  o.T = Rotate({d.t.x * sc.x, d.t.y * sc.y, d.t.z * sc.z}, q0);
  for (uint32_t off : {0x30u, 0x4cu, 0x68u}) {
    float one = 1.0f;
    std::memcpy(reinterpret_cast<uint8_t*>(&o) + off, &one, 4);
  }
}

}  // namespace

void WarpInit(MotionWarp& w, const WarpInitArgs& a, WarpEngine& e) {
  w.Hero = a.Hero;
  w.Comp = a.Comp;
  w.Clip = a.Clip;
  for (float& m : w.AxisMin) m = FloatFromBits(0x3dcccccd);
  w.TurnMin = FloatFromBits(0x3db2b8c2);
  for (int i = 0; i < 4; i++) w.Window[i] = a.Config[i];
  float c0 = a.Config[0], c2 = a.Config[2], c3 = a.Config[3];
  float x0 = c0, x2 = c2, x3 = c3;
  if (Ueq(w.Window[0], -1.0f) && Ueq(-1.0f, w.Window[1]) && !(Ueq(c2, -1.0f) && Ueq(c3, -1.0f))) {
    w.Window[1] = c3;
    x0 = c2;
  } else if (Ueq(c2, -1.0f) && Ueq(c3, -1.0f) && !(Ueq(c0, -1.0f) && Ueq(-1.0f, w.Window[1]))) {
    w.Window[3] = w.Window[1];
    w.Window[2] = c0;
    x2 = c0;
    x3 = w.Window[1];
  }
  w.Window[0] = x0 == -1.0f ? 0.0f : x0;
  w.Window[1] = w.Window[1] == -1.0f ? a.Duration : w.Window[1];
  w.Window[2] = x2 == -1.0f ? 0.0f : x2;
  w.Window[3] = x3 == -1.0f ? a.Duration : x3;
  for (float& m : w.MaxRate) m = -1.0f;
  for (float& m : w.MaxPoseFrac) m = -1.0f;
  w.MaxTurnRate = -1.0f;
  w.MaxTurnFrac = -1.0f;
  w.Complete = a.Complete;
  w.HasFrame = 0;
  w.KeepSign = 1;
  w.Heading = 0;
  if (!a.HasComp) {
    w.ClipTrans = {0.0f, 0.0f, 0.0f};
    w.ClipTurn = 0.0f;
    return;
  }
  RootDelta d = e.Root(0.0f, a.Duration);
  Mat4 m;
  Vec3 sc;
  e.HeroMatrix(&m, &sc);
  w.ClipTrans = {d.t.x * sc.x, d.t.y * sc.y, d.t.z * sc.z};
  w.ClipTurn = SignedAngle({0.0f, 0.0f, 1.0f}, Rotate({0.0f, 0.0f, 1.0f}, d.q));
}

bool WarpSampleState(const MotionWarp& w, WarpSample& s, float t, WarpEngine& e) {
  std::memset(&s, 0, sizeof s);
  if (!e.HeroAlive()) return false;
  Mat4 hm;
  Vec3 sc;
  bool has = e.HeroMatrix(&hm, &sc);
  if (w.HasFrame) {
    s.M = w.Frame;
  } else if (has) {
    float k[3];
    const float* scl = &sc.x;
    for (int i = 0; i < 3; i++) k[i] = scl[i] > 0.0f ? 1.0f / scl[i] : 0.0f;
    s.M = hm;
    for (int i = 0; i < 3; i++) {
      s.M.r[i].x = k[i] * hm.r[i].x;
      s.M.r[i].y = k[i] * hm.r[i].y;
      s.M.r[i].z = k[i] * hm.r[i].z;
    }
  } else {
    s.M = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  }
  s.Inv = InverseRigid(s.M);
  float phase, dur, rate;
  if (!e.Instance(&phase, &dur, &rate)) return false;
  float now = phase * dur;
  s.Now = now;
  s.Rate = rate;
  s.A.Remaining = fmax_sse(fmin_sse(t - now, w.Window[1] - now), 0.0f);
  s.B.Remaining = fmax_sse(fmin_sse(t - now, w.Window[3] - now), 0.0f);
  s.Whole.Remaining = fmax_sse(t - now, 0.0f);
  float a0 = fmax_sse(w.Window[0], now), b0 = fmax_sse(w.Window[2], now);
  float end = fmax_sse(now, t);
  float a1 = fmax_sse(fmin_sse(w.Window[1], end), a0);
  float b1 = fmax_sse(fmin_sse(end, w.Window[3]), b0);
  const uint8_t* pose = e.RootPose();
  s.PoseFlag = pose[0];
  std::memcpy(&s.PoseQ, pose + 4, 0x78 - 4);
  s.PoseT = {s.PoseT.x * sc.x, sc.y * s.PoseT.y, sc.z * s.PoseT.z};
  Quat q0 = {0.0f, 0.0f, 0.0f, 1.0f};
  if (now > 0.0f) {
    RootDelta d = e.Root(0.0f, now);
    float x = -d.q.x, y = -d.q.y, z = -d.q.z, qw = d.q.w;
    float inv = 1.0f / ((y * y + x * x) + (qw * qw + z * z));
    q0 = QuatMul(s.PoseQ, {inv * x, inv * y, inv * z, qw * inv});
  }
  Window(s.Whole, e, now, end, q0, sc);
  Window(s.A, e, a0, a1, q0, sc);
  Window(s.B, e, b0, b1, q0, sc);
  return true;
}

Vec3 WarpTranslate(const MotionWarp& w, const WarpSample& s, const Vec3& p, float dtc) {
  Mat4 m = s.M;
  Vec3 l = Xform(p, s.Inv);
  const Vec3& pose = s.PoseT;
  const Vec3& win = s.A.T;
  if (w.Heading) {
    bool zero = Ueq(win.x, 0.0f) && Ueq(win.y, 0.0f) && Ueq(win.z, 0.0f);
    Vec3 from = DirXZ(zero ? pose : win, {0.0f, 0.0f, 1.0f});
    Vec3 to = DirXZ(l, {0.0f, 0.0f, 1.0f});
    m = Mul(QuatToMat4(QuatFromTo(from, to)), s.M);
    l = Xform(p, InverseRigid(m));
  }
  const float* P = &pose.x;
  const float* Wn = &win.x;
  const float* L = &l.x;
  const float* T = &s.Whole.T.x;
  const float* C = &w.ClipTrans.x;
  float k[3] = {0.0f, 0.0f, 0.0f};
  if (s.Now >= w.Window[0] && !(s.Now - dtc >= w.Window[1]))
    for (int i = 0; i < 3; i++) k[i] = AxisFactor(w, P[i], P[i] + Wn[i], s.A.Remaining, dtc, w.AxisMin[i], C[i]);
  float x[3];
  for (int i = 0; i < 3; i++) {
    float d = k[i] * (L[i] - (P[i] + T[i]));
    if (w.MaxPoseFrac[i] >= 0.0f) d = Clamp(d, fabs_bits(P[i]) * w.MaxPoseFrac[i]);
    float rl = dtc * w.MaxRate[i];
    if (rl >= 0.0f) d = Clamp(d, rl);
    float r = P[i] + d;
    if (w.KeepSign) {
      if (P[i] > 0.0f)
        r = fmax_sse(r, 0.0f);
      else if (!(P[i] >= 0.0f))
        r = fmin_sse(r, 0.0f);
    }
    float rest = L[i] - T[i];
    x[i] = L[i] >= 0.0f ? fmin_sse(fmax_sse(L[i], rest), r) : fmax_sse(fmin_sse(L[i], rest), r);
  }
  return Xform({x[0], x[1], x[2]}, m);
}

Vec3 WarpTurn(const MotionWarp& w, const WarpSample& s, const Vec3& dir, float dtc) {
  Vec3 fwd = {s.M.r[2].x, s.M.r[2].y, s.M.r[2].z};
  float cur = SignedAngle(dir, fwd);
  float end = SignedAngle(Rotate(fwd, QuatMul(s.PoseQ, s.Whole.Q)), fwd);
  float da = end - cur;
  float wrap = da - std::floor(da * FloatFromBits(0x3e22f983) + 0.5f) * FloatFromBits(0x40c90fdb);
  Vec3 axis;
  float pose, win;
  QuatToAxisAngle(s.PoseQ, &axis, &pose);
  QuatToAxisAngle(s.B.Q, &axis, &win);
  float k = 0.0f;
  if (s.Now >= w.Window[2] && !(s.Now - dtc >= w.Window[3]))
    k = AxisFactor(w, pose, pose + win, s.B.Remaining, dtc, w.TurnMin, w.ClipTurn);
  float r = k * wrap;
  float rl = dtc * w.MaxTurnRate;
  if (w.MaxTurnFrac >= 0.0f) r = Clamp(r, fabs_bits(pose) * w.MaxTurnFrac);
  if (rl >= 0.0f) r = Clamp(r, rl);
  Vec3 o = RotateY(Rotate(fwd, s.PoseQ), r);
  o.y = 0.0f;
  return DirXZ(o, o);
}

void WarpUpdate(const MotionWarp& w, Vec3* pos, Vec3* dir, const Vec3& inPos, const Vec3& inDir, float t, float dt,
                WarpEngine& e) {
  WarpSample s;
  if (!WarpSampleState(w, s, t, e)) {
    *pos = inPos;
    *dir = inDir;
    return;
  }
  float dtc = s.Rate * dt;
  *pos = WarpTranslate(w, s, inPos, dtc);
  *dir = WarpTurn(w, s, inDir, dtc);
}

}  // namespace msm2::launch
