// The relative anim camera mover's functions (msm2/anim_mover.h), from the disassembly.
#include "msm2/anim_mover.h"

#include <cstring>

namespace msm2::animcam {

namespace {
constexpr float kOne = FloatFromBits(0x3f800000);
constexpr float kQuarter = FloatFromBits(0x3e800000);      // .rdata 0x52f8510
constexpr float kTiny = FloatFromBits(0x38d1b717);         // 0.0001, .rdata 0x52f7dd4
constexpr float kCos45 = FloatFromBits(0x3f34fdf4);        // 0.707, .rdata 0x5311d7c

// vucomiss a, b ; je / jne: equal or unordered.
bool EqOrUnordered(float a, float b) { return a == b || !(a == a) || !(b == b); }

// The inlined normalise of the camera code (0x9a02f0, 0x99d0a0 ...): m = vmaxss(vmaxss(|z|, |y|), |x|); 0 < m ? v * (1/sqrt(((y s)^2 + (x s)^2) + (z s)^2)) with s = 1/m.
// Returns the length (r * m, or 0); the vector stays as it was when !(m > 0).
struct Unit {
  sf x, y, z, len;
};
// kFirst: the components are multiplied by k as `v * k` (0x9a0542), else `k * v` (0x9a0780).
template <bool kFirst> Unit UnitZYX(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {x, y, z, sf(0.0f)};
  const sf s = sf(kOne) / m;
  const sf ty = y * s, tz = z * s, tx = x * s;
  const sf q = (ty * ty + tx * tx) + tz * tz;
  const sf r = sqrt_ss(q);
  const sf k = sf(kOne) / r;
  if constexpr (kFirst) return {tx * k, ty * k, tz * k, r * m};
  else return {k * tx, k * ty, k * tz, r * m};
}
}  // namespace

// 0x9a02f0 (vtable-less: called by 0x99b7a0 last). The camera's distance A along the hero-to-camera direction n (horizontal part), a speed D from the def's
// LinearStep over A, the speed's rate and the smoothed look velocity at +0x280.
void LookDirection(Mover& m, const uint8_t* def, LookDirEnv& e) {
  auto df = [&](size_t off) { float v; std::memcpy(&v, def + off, 4); return sf(v); };
  if (!e.HeroExists() || !e.Enabled() || def == nullptr) {
    m.at<uint64_t>(0x280) = 0;
    m.at<uint32_t>(0x288) = 0;
    return;
  }
  const Vec3 up = e.HeroUp();
  const bool hasAnim = e.HasAnim();
  const bool hasSync = e.HasSync();
  const Vec3 p = e.DriverPosition();
  const sf cx = m.at<float>(0x198), cy = m.at<float>(0x19c), cz = m.at<float>(0x1a0);
  const sf d0 = cx - sf(p.x), d1 = cy - sf(p.y), d2 = cz - sf(p.z);
  const sf dot = (sf(up.x) * d0 + sf(up.y) * d1) + sf(up.z) * d2;
  const sf v0 = d0 - sf(up.x) * dot, v2 = d2 - sf(up.z) * dot, v1 = d1 - sf(up.y) * dot;
  const Unit n = UnitZYX<true>(v0, v1, v2);  // n.len: the horizontal distance L
  // The collided position's distance along n, clamped at 0 (A) and what is left of L (B).
  const sf proj = ((sf(m.at<float>(0x26c)) - sf(p.y)) * n.y + (sf(m.at<float>(0x268)) - sf(p.x)) * n.x) +
                  (sf(m.at<float>(0x270)) - sf(p.z)) * n.z;
  const sf a = fmax_sse(proj, sf(0.0f));
  sf b = fmax_sse(n.len - a, sf(0.0f));
  const sf vx = m.at<float>(0x274), vy = m.at<float>(0x278), vz = m.at<float>(0x27c);
  sf wx, wy, wz;
  bool zero = EqOrUnordered(vx.v, 0.0f) && EqOrUnordered(vy.v, 0.0f) && EqOrUnordered(vz.v, 0.0f);
  if (!zero) {
    const sf vdot = (vy * sf(up.y) + vx * sf(up.x)) + vz * sf(up.z);
    if (fabs_bits(vdot) > sf(kCos45)) zero = true;
  }
  if (zero) {
    wx = wy = wz = sf(0.0f);
    b = sf(0.0f);
  } else {
    wx = -n.x;
    wy = -n.y;
    wz = -n.z;
    const sf d = (-n.x * vx + vy * -n.y) + vz * -n.z;
    // keep -n when the camera moves against it, or when the def's weight is not positive
    if (d >= sf(0.0f) && df(0x50) > sf(0.0f)) {
      if (df(0x50) >= sf(kOne)) {
        wx = vx;
        wy = vy;
        wz = vz;
      } else {
        const Vec3 s = SlerpDir({float(wx), float(wy), float(wz)}, {float(vx), float(vy), float(vz)}, float(df(0x50)));
        wx = s.x;
        wy = s.y;
        wz = s.z;
      }
    }
  }
  // w without its up component, normalised
  const sf wd = (wx * sf(up.x) + wy * sf(up.y)) + wz * sf(up.z);
  const Unit w = UnitZYX<false>(wx - wd * sf(up.x), wy - wd * sf(up.y), wz - sf(up.z) * wd);
  const float scale = e.GlobalScale();
  const sf dtScaled = scale > 0.0f ? narrow(sd(e.SimDt())) / sf(scale) : sf(0.0f);
  sf c1 = fmin_sse(fmax_sse(df(0x38) - a, sf(0.0f)), b);
  if (hasAnim) {
    if (!hasSync || e.SyncOk()) {
      float ax, az;
      e.AnimVelocity(&ax, &az);
      const sf q = sf(ax) * sf(ax) + sf(az) * sf(az);
      if (q < sf(kQuarter)) c1 = sf(0.0f);
    }
  }
  const sf ls = sf(Ramp(float(a), float(df(0x38)), float(df(0x3c))));
  const sf span = df(0x44) - df(0x40);
  const bool moving = c1 > sf(kTiny);
  sf target = fmin_sse(ls * span + df(0x40), c1 / dtScaled);
  sf ox = w.x, oy = w.y, oz = w.z;
  if (!moving) {
    target = sf(0.0f);
    const Vec3 old = Norm({m.at<float>(0x280), m.at<float>(0x284), m.at<float>(0x288)});
    ox = old.x;
    oy = old.y;
    oz = old.z;
  }
  const sf cur = m.at<float>(0x28c);
  const sf rate = fabs_bits(cur > target ? df(0x4c) : df(0x48));
  const sf nv = MoveTowards(float(cur), float(target), float(rate), float(dtScaled));
  const sf sp = nv * dtScaled;
  m.at<float>(0x28c) = float(nv);
  m.at<float>(0x280) = float(sp * ox);
  m.at<float>(0x284) = float(sp * oy);
  m.at<float>(0x288) = float(oz * sp);
}

// ---- the pose functions ------------------------------------------------------------------------------------------------------

namespace {
constexpr float kInvalidPos = FloatFromBits(0xc9800000);   // -1048576.0, .rdata 0x52f5aac: the default node position (.data 0xac3cc60)
constexpr float kWeightStart = FloatFromBits(0x3f4ccccd);  // 0.8, .rdata 0x530ba68
constexpr float kWeightGain = FloatFromBits(0xbfd55555);   // -1.6666666, .rdata 0x53808cc
constexpr float kLensMin = FloatFromBits(0x3fdf66f3);      // 1.7453293 (100 deg), .rdata 0x53808bc
constexpr float kPullEnd = FloatFromBits(0x3f666666);      // 0.9, .rdata 0x53059a8
constexpr float kHalfPi = FloatFromBits(0x3fc90fdb);       // 1.5707964, .rdata 0x52f8518 (and its negative at 0x52f8520)
constexpr float kRollLimit = FloatFromBits(0x3fa78d36);    // 1.3089969 (75 deg), .rdata 0x53808b0 (negative at 0x53808c0)
constexpr float kSpringC1 = -2.0f;                         // .rdata 0x530d7d0
constexpr float kSpringC2 = -80.0f;                        // .rdata 0x543eb94
constexpr float kSpringMax = 500.0f;                       // .rdata 0x53bb4dc
constexpr float kNoHit = 100.0f;                           // 0x42c80000

template <class T> T Load(const Mover& m, size_t off) { return m.at<T>(off); }
Mat4 LoadMat(const Mover& m, size_t off) {
  Mat4 r;
  std::memcpy(&r, m.b + off, sizeof r);
  return r;
}
void StoreMat(Mover& m, size_t off, const Mat4& r) { std::memcpy(m.b + off, &r, sizeof r); }
Vec3 LoadVec(const Mover& m, size_t off) { return {m.at<float>(off), m.at<float>(off + 4), m.at<float>(off + 8)}; }

// 0x3967b0(node): the node's matrix with its axes divided back to unit length (axis lengths at floats 0x1c .. 0x1e; <= 0 gives 0), the identity without a node.
Mat4 NodeUnscaled(const float* n) {
  Mat4 r;
  if (!n) {
    constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    return kIdentity;
  }
  auto inv = [](float l) { return l <= 0.0f ? sf(0.0f) : sf(kOne) / sf(l); };
  const sf kz = inv(n[0x1e]), ky = inv(n[0x1d]), kx = inv(n[0x1c]);
  float* o = reinterpret_cast<float*>(&r);
  o[0] = float(kx * sf(n[0])); o[1] = float(kx * sf(n[1])); o[2] = float(kx * sf(n[2])); o[3] = n[3];
  o[4] = float(ky * sf(n[4])); o[5] = float(ky * sf(n[5])); o[6] = float(ky * sf(n[6])); o[7] = n[7];
  o[8] = float(kz * sf(n[8])); o[9] = float(kz * sf(n[9])); o[10] = float(kz * sf(n[10])); o[11] = n[11];
  o[12] = n[12]; o[13] = n[13]; o[14] = n[14]; o[15] = n[15];
  return r;
}
}  // namespace

Vec3 DriverPosition(Mover& m, PoseEnv& e) {
  const float* n = e.CameraNodeMatrix();
  if (!n) return e.BaseDriverPosition();
  const sf x = m.at<float>(0x2a8), y = m.at<float>(0x2ac), z = m.at<float>(0x2b0);
  // (a + b) + (c + translation), 0x99bb62 ..: the translation joins the last product first
  return {float((y * sf(n[4]) + x * sf(n[0])) + (z * sf(n[8]) + sf(n[0xc]))), float((x * sf(n[1]) + y * sf(n[5])) + (z * sf(n[9]) + sf(n[0xd]))),
          float((x * sf(n[2]) + y * sf(n[6])) + (z * sf(n[10]) + sf(n[0xe])))};
}

float RayDistance(Mover& m, const Vec3& from, const Vec3& to, PoseEnv& e) {
  m.at<float>(0x268) = to.x;
  m.at<float>(0x26c) = to.y;
  m.at<float>(0x270) = to.z;
  m.at<uint64_t>(0x274) = 0;
  m.at<uint32_t>(0x27c) = 0;
  if (!e.HeroExists()) return kNoHit;
  float frac;
  Vec3 normal;
  if (!e.Ray(from, to, m.at<float>(0xbc), &frac, &normal)) return kNoHit;
  const sf f = frac;
  m.at<float>(0x268) = float((sf(to.x) - sf(from.x)) * f + sf(from.x));
  m.at<float>(0x26c) = float((sf(to.y) - sf(from.y)) * f + sf(from.y));
  m.at<float>(0x270) = float((sf(to.z) - sf(from.z)) * f + sf(from.z));
  m.at<float>(0x274) = normal.x;
  m.at<float>(0x278) = normal.y;
  m.at<float>(0x27c) = normal.z;
  const sf dz = sf(m.at<float>(0x270)) - sf(from.z), dy = sf(m.at<float>(0x26c)) - sf(from.y), dx = sf(m.at<float>(0x268)) - sf(from.x);
  const sf mx = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  const sf s = sf(kOne) / mx;
  const sf tz = s * dz, ty = s * dy, tx = s * dx;
  const sf r = sqrt_ss((tx * tx + ty * ty) + tz * tz);
  return mx > sf(0.0f) ? float(r * mx) : 0.0f;
}

void BaseVf14(Mover& m, PoseEnv& e) {
  const Vec3 p = DriverPosition(m, e);
  const float* node = e.Node();
  const Vec3 q = node ? Vec3{node[12], node[13], node[14]} : Vec3{kInvalidPos, kInvalidPos, kInvalidPos};
  const sf dx = sf(q.x) - sf(p.x), dy = sf(q.y) - sf(p.y), dz = sf(q.z) - sf(p.z);
  const sf mx = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf s = sf(kOne) / mx;
  const sf tx = s * dx, ty = s * dy, tz = s * dz;
  const float ray = RayDistance(m, p, q, e);
  const sf weight = m.at<float>(0xac);
  const sf r = sqrt_ss((tx * tx + ty * ty) + tz * tz);
  const sf len = (sf(0.0f) < mx) ? r * mx : sf(0.0f);
  const sf target = fmin_sse(fmax_sse(sf(ray) / len, sf(0.0f)), sf(kOne));
  sf w = target;
  if (weight > target) {
    m.at<float>(0xb0) = 0.0f;
  } else {
    const float scale = e.GlobalScale();
    const sf dt = scale > 0.0f ? narrow(sd(e.SimDt())) / sf(scale) : sf(0.0f);
    w = SpringStep(float(weight), float(target), &m.at<float>(0xb0), kSpringC1, kSpringC2, kSpringMax, float(dt));
  }
  m.at<float>(0xac) = float(w);
  if (e.Node()) e.SetNodePosition({float(w * dx + sf(p.x)), float(w * dy + sf(p.y)), float(w * dz + sf(p.z))});
}

void Vf14(Mover& m, PoseEnv& e) {
  BaseVf14(m, e);
  StoreMat(m, 0x1a8, NodeUnscaled(e.Node()));
  if (e.Node()) e.SetNodeMatrix(LoadMat(m, 0x1a8));
  e.SetLens(m.at<float>(0x294));
  const sf weight = m.at<float>(0xac);
  if (e.Cfg(1) && !(weight >= sf(kOne))) {
    const sf lens = m.at<float>(0x294);
    const sf w = fmin_sse(fmax_sse((weight - sf(kWeightStart)) * sf(kWeightGain), sf(0.0f)), sf(kOne));
    const sf l2 = fmax_sse(lens, sf(kLensMin));
    e.SetLens(float((l2 - lens) * w + lens));
  }
  const uint8_t flags = m.at<uint8_t>(0x2b8);
  if (!e.Cfg(0) || (flags & 0x40) || !(sf(kOne) > weight) || !(flags & 4)) return;

  // 0x99e150: the hero-relative matrix at +0x228 (from +0x1e8 and the hero's transform)
  if (e.HeroExists()) {
    const float* hm = e.HeroMatrix();
    constexpr Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    Mat4 h;
    if (hm) std::memcpy(&h, hm, sizeof h);
    else h = kIdentity;
    StoreMat(m, 0x228, Mul(LoadMat(m, 0x1e8), h));
  }
  const Mat4 hm = LoadMat(m, 0x228);
  const sf ddx = sf(hm.r[3].x) - sf(m.at<float>(0x198)), ddy = sf(hm.r[3].y) - sf(m.at<float>(0x19c)), ddz = sf(hm.r[3].z) - sf(m.at<float>(0x1a0));
  const sf mx = fmax_sse(fmax_sse(fabs_bits(ddz), fabs_bits(ddy)), fabs_bits(ddx));
  Vec3 dir;
  sf len;
  if (mx > sf(0.0f)) {
    const sf s = sf(kOne) / mx;
    const sf tx = s * ddx, ty = s * ddy, tz = s * ddz;
    const sf r = sqrt_ss((ty * ty + tx * tx) + tz * tz);
    const sf k = sf(kOne) / r;
    len = r * mx;
    dir = {float(k * tx), float(k * ty), float(k * tz)};
  } else {
    len = sf(0.0f);
    dir = {float(ddx), float(ddy), float(ddz)};
  }
  const Vec3 fwd = LoadVec(m, 0x188);
  Vec3 axis;
  float angle;
  QuatToAxisAngle(QuatFromTo(fwd, dir), &axis, &angle);
  const sf f = sf(Ramp(float(weight), kOne, kPullEnd));
  angle = float(f * fmin_sse(fmax_sse(sf(angle), sf(-kHalfPi)), sf(kHalfPi)));
  const Vec3 r1 = Rotate(fwd, AxisAngle(axis, angle));
  const sf rx = r1.x, ry = r1.y, rz = r1.z;
  const sf ox = len * rx, oy = len * ry, oz = len * rz;
  const Vec3 cpos = LoadVec(m, 0x198);
  const Mat4 inv = InverseRigid(LoadMat(m, 0x168));
  const Vec3 local = {float((ry * sf(inv.r[1].x) + rx * sf(inv.r[0].x)) + rz * sf(inv.r[2].x)), float((rx * sf(inv.r[0].y) + ry * sf(inv.r[1].y)) + rz * sf(inv.r[2].y)),
                      float((rx * sf(inv.r[0].z) + ry * sf(inv.r[1].z)) + rz * sf(inv.r[2].z))};
  const Quat q3 = QuatFromTo(local, {0.0f, 0.0f, 1.0f});
  const Vec3 pos3 = LoadVec(m, 0x1d8);
  const Vec3 t = {float((ox + sf(cpos.x)) - sf(pos3.x)), float((oy + sf(cpos.y)) - sf(pos3.y)), float((oz + sf(cpos.z)) - sf(pos3.z))};
  const Mat4 basis = BasisFromDirPos(pos3, Norm(t), LoadVec(m, 0x1b8));
  const Vec3 rv = Rotate({0.0f, 0.0f, 1.0f}, q3);
  const sf vx = rv.x, vy = rv.y, vz = rv.z;
  const Vec3 g = {float((vy * sf(basis.r[1].x) + vx * sf(basis.r[0].x)) + vz * sf(basis.r[2].x)), float((vy * sf(basis.r[1].y) + vx * sf(basis.r[0].y)) + vz * sf(basis.r[2].y)),
                  float((vy * sf(basis.r[1].z) + vx * sf(basis.r[0].z)) + vz * sf(basis.r[2].z))};
  Vec3 axis2;
  float angle2;
  QuatToAxisAngle(QuatFromTo(LoadVec(m, 0x1c8), g), &axis2, &angle2);
  angle2 = float(fmin_sse(fmax_sse(sf(angle2), sf(-kRollLimit)), sf(kRollLimit)));
  Mat4 out = Mul(LoadMat(m, 0x1a8), QuatToMat4(AxisAngle(axis2, angle2)));
  out.r[3] = {pos3.x, pos3.y, pos3.z, kOne};
  if (e.Node()) e.SetNodeMatrix(out);
}

// ---- base vf13 and vf13 -------------------------------------------------------------------------------------------------------

namespace {
constexpr float kMirror = -1.0f;                          // .rdata 0x532da00: rows 0 and 2 of the clip's pose are negated
constexpr uint32_t kVarLens = 0x3ea1c1a6;
constexpr uint32_t kVarDof[4] = {0xa0757aad, 0x60dfabf9, 0x8c958e11, 0x59b59c47};  // a, b, c, d of 3392e40
constexpr float kLensGain = 6.0f;                         // 0x40c00000, in 0x99be40's distance blend
constexpr float kLensCap = FloatFromBits(0x3fdf66f3);     // 1.7453293
constexpr float kHalf = 0.5f;

// 0x3348c50 / 0x3348cf0: the cached component handle (+0x48 anim comp, +0x4c camera comp): resolved, else re-read from the component and resolved again.
bool CachedHandle(Mover& m, size_t off, bool anim, Vf13Env& e) {
  if (e.HandleValid(m.at<uint32_t>(off))) return true;
  m.at<uint32_t>(off) = anim ? e.AnimCompHandle() : e.CamCompHandle();
  return e.HandleValid(m.at<uint32_t>(off));
}

// QuatToMatrix4 with the translation row (p, 1) (0x3348d90).
Mat4 StateMatrix(const float* s, size_t quat, size_t pos) {
  Mat4 r = QuatToMat4({s[quat], s[quat + 1], s[quat + 2], s[quat + 3]});
  r.r[3] = {s[pos], s[pos + 1], s[pos + 2], kOne};
  return r;
}
}  // namespace

void BaseVf13(Mover& m, float dt, Vf13Env& e) {
  (void)dt;
  if (m.at<uint8_t>(0xc3)) {
    e.Unsupported("root-motion step (+0xc3)");
    return;
  }
  if (!CachedHandle(m, 0x48, true, e)) return;  // no anim component: the function ends here
  float s[16];
  e.AnimState(s);
  // 0x3348d90: (M1 * M2) * X, X = 0x3348e90 = the anchor (+0x54) moved by the offset (+0x94), without the hero-joint attachment
  if (e.HeroAttached()) {
    e.Unsupported("hero-joint attachment (+0x50)");
    return;
  }
  Mat4 x = LoadMat(m, 0x54);
  x.r[3].x = float(sf(m.at<float>(0x94)) + sf(x.r[3].x));
  x.r[3].y = float(sf(m.at<float>(0x98)) + sf(x.r[3].y));
  x.r[3].z = float(sf(m.at<float>(0x9c)) + sf(x.r[3].z));
  x.r[3].w = kOne;
  Mat4 pose = Mul(Mul(StateMatrix(s, 1, 5), StateMatrix(s, 9, 13)), x);
  // 0x3348cf0 then the clip's lens variable
  CachedHandle(m, 0x4c, false, e);
  float v[4];
  if (e.AnimVar(kVarLens, v)) e.SetCamLens(v[0]);
  for (int r = 0; r < 3; r += 2) {  // the mirror: rows 0 and 2 times -1 (vmulps)
    float* row = &pose.r[r].x;
    for (int c = 0; c < 4; c++) row[c] = float(sf(kMirror) * sf(row[c]));
  }
  const bool active = e.CamActive();
  float dof[4][4];
  bool found[4];
  for (int i = 0; i < 4; i++) found[i] = e.AnimVar(kVarDof[i], dof[i]);
  if (active && found[0] && found[1] && found[2] && found[3]) {
    if (e.SetDof(dof[0][0], dof[1][0], dof[2][0], dof[3][0])) m.at<uint8_t>(0xa9) = 1;
  }
  if (m.at<uint8_t>(0x110) && m.at<uint8_t>(0xc4)) {
    e.Unsupported("smoothing against the previous matrix (+0xc4)");
    return;
  }
  StoreMat(m, 0xd0, pose);
  m.at<uint8_t>(0x110) = 1;
  if (e.ClipFound(m.at<uint32_t>(0x114)) && (m.at<uint8_t>(0x124) || sf(0.0f) < sf(m.at<float>(0x120)))) {
    e.Unsupported("explicit clip block (+0x114)");
    return;
  }
  if (e.Node()) e.SetNodeWorld(pose);
}

void Vf13(Mover& m, float dt, Vf13Env& e) {
  BaseVf13(m, dt, e);
  const bool hero = e.HeroExists();
  const bool target = e.TargetExists();
  if (m.at<uint8_t>(0x2b9) == 0) {
    if (e.ClipListConfig()) e.ReadClipList(m.b + 0x2c8);
    m.at<uint8_t>(0x2b9) = 1;
    if (m.at<uint8_t>(0x2f0) && hero) {
      e.Unsupported("aim at the target (+0x2f0)");
      return;
    }
  }
  if (m.at<uint8_t>(0x2f0) && hero) {
    e.Unsupported("aim at the target (+0x2f0)");
    return;
  }
  if (m.at<uint8_t>(0x300) && hero && target) {
    e.Unsupported("clamp (+0x300)");
    return;
  }
  Vec3 drift;
  if (hero && e.HeroDrift(&drift)) {  // the camera node moves by half the hero component's vector
    const float* node = e.Node();
    const Vec3 p = node ? Vec3{node[12], node[13], node[14]} : Vec3{FloatFromBits(0xc9800000), FloatFromBits(0xc9800000), FloatFromBits(0xc9800000)};
    if (e.Node()) e.SetNodePosition({float(sf(drift.x) * sf(kHalf) + sf(p.x)), float(sf(drift.y) * sf(kHalf) + sf(p.y)), float(sf(drift.z) * sf(kHalf) + sf(p.z))});
  }
  float lens[4];
  if (e.AnimVar(kVarLens, lens)) {
    if (m.at<uint8_t>(0xa8) && e.OtherAnimComp()) {
      float x = 0.0f, y = 0.0f;
      e.GraphVar(0, &x);
      e.GraphVar(1, &y);
      const sf lo = lens[0];
      if (lo < sf(m.at<float>(0x298))) {
        const sf d = fabs_bits(sf(x) - sf(y));
        lens[0] = float(fmin_sse(d * sf(kLensGain) * (sf(m.at<float>(0x298)) - lo) + lo, sf(kLensCap)));
      }
    }
    m.at<float>(0x294) = lens[0];
  }
  if (e.Cfg2() && m.at<uint8_t>(0x3a0)) {
    e.Unsupported("lens tweak (+0x3a0)");
    return;
  }
  StoreMat(m, 0x168, NodeUnscaled(e.Node()));
  if (e.DebugCfg()) e.Unsupported("debug matrix (.data 0xae73865)");
}

bool Update(Mover& m, float dt, UpdateEnv& e) {
  if (e.CamActive() || e.NoCameraFlag() == 0) {
    if (e.AnimFlagA() && !e.AnimFlagB()) {
      if (!(m.at<uint8_t>(0x2b8) & 0x30) && e.SyncMgr()) {
        const uint32_t stamp = m.at<uint32_t>(0x1c);
        const int n = e.SyncCount();
        for (int i = 0; i < n; i++) {
          uint32_t h;
          if (e.SyncMember(i, stamp, &h)) m.at<uint32_t>(0x3b0 + 4 * i) = h;
        }
        m.at<uint8_t>(0x2b8) |= 0x10;
      }
      e.Anchor(m);
      e.Offset(m, dt);
      e.Step(m, dt);
      e.Look(m, dt);
      m.at<uint8_t>(0x2b8) &= 0xfd;
      return false;
    }
    m.at<uint32_t>(0x164) += 1;
    if (m.at<uint32_t>(0x164) > 10 && e.HeroExists()) e.StopCombatCamera();
    m.at<uint64_t>(0x280) = 0;
    m.at<uint32_t>(0x288) = 0;
    for (int i = 0; i < 3; i++) e.ReleaseHandle(&m.at<uint32_t>(0x3b0 + 4 * i));
    return false;
  }
  const bool node = e.CamNodeComp();
  const uint32_t h = e.OwnHandle();
  if (node) e.ReleaseCamera(h);
  else e.ReleaseCameraNoComp(h);
  e.DestroyActor();
  return true;
}

}  // namespace msm2::animcam
