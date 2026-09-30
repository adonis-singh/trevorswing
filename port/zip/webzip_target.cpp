// Web-zip targeting: aim direction 0x1148b20 (docs/re/webzip.md section 3).
#include <immintrin.h>

#include "msm2/zip_target.h"

namespace msm2::zip {
namespace {

float F(uint32_t b) { return __builtin_bit_cast(float, b); }
float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
float neg(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) ^ 0x80000000u); }

}  // namespace

Vec3 Aim(const TargetingCtx& t, const Mat4& cam, const Mat4& hero, const StickQuery& stick, bool f1503f) {
  const Vec3 fwd{cam.r[2].x, cam.r[2].y, cam.r[2].z};
  Mat3 B = BasisFromDirY(Vec3{0.0f, 1.0f, 0.0f}, fwd);
  if (t.f246) {
    float e = fmin_sse(fmax_sse(NegElev(fwd) * F(0xbf747645), 0.0f), 1.0f);
    float pitch = F(0xbdd67750) - e * F(0x3f714639);
    float yaw = Atan2(fwd.x, fwd.z) * F(0x3f7fffff);
    return FromYawNegPitch(yaw, pitch, 1.0f);
  }
  if (!(stick.mag >= 0.05f) || t.f243 || t.f246) {
    float x = fwd.x, z = fwd.z;
    float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
    if (m > 0.0f) {
      float inv = 1.0f / m;
      z = inv * z;
      x = inv * x;
      float k = 1.0f / sqrt_ss(z * z + x * x);
      x = k * x;
      z = k * z;
    }
    return {x, 0.0f, z};
  }
  Vec3 sd = stick.dir;
  float ang = stick.ang;
  if (t.f235) {
    const Vec3& n = t.plane_n;
    float d = (n.x * sd.x + n.y * sd.y) + n.z * sd.z;
    if (!(d >= 0.0f)) {
      sd = Norm(Vec3{sd.x - n.x * d, sd.y - n.y * d, sd.z - n.z * d});
      float h = (hero.r[2].x * sd.x + hero.r[2].y * sd.y) + hero.r[2].z * sd.z;
      ang = 0.0f < h ? 0.0f : F(0x40490fdb);
    }
  }
  if (f1503f) __builtin_trap();
  float sign = 0.0f <= ang ? 1.0f : -1.0f;
  float deg = fabs_bits(ang) * F(0x42652ee0);
  float a = 0.0f;
  if (deg >= 6.0f) {
    if (!(deg >= 90.0f))
      a = crt_powf(Ramp(deg, 6.0f, 90.0f), F(0x3f866666)) * F(0x3fc90fdb);
    else if (!(deg >= 120.0f))
      a = F(0x3fc90fdb);
    else
      a = (crt_powf(Ramp(deg, 120.0f, 170.0f), F(0x3f4ccccd)) + 1.0f) * F(0x3fc90fdb);
  }
  a = a * sign;
  float c = Cos(a);
  float s = Sin(a);
  return {s * B.r[0].x + c * B.r[2].x, s * B.r[0].y + c * B.r[2].y, s * B.r[0].z + c * B.r[2].z};
}

void Fan(TargetingCtx& t, ZipEntry& e, TargetingFlags& fl, const Vec3& o, FanWorld& w) {
  e.has_l = 0;
  e.has_r = 0;
  e.valid = 0;
  e.type = 0;
  if (((t.f23c || t.f23b || t.f23a) && !t.f246) || t.f237 || t.f235 || t.f238 || t.f23e) {
    fl.zip_comp = t.f23c && w.HasZipComponent();
    return;
  }
  const float len = t.f246 ? 128.0f : 150.0f;
  const Vec3& aim = t.aim;
  t.probe_ray = w.Ray(o, {len * aim.x + o.x, len * aim.y + o.y, len * aim.z + o.z});
  const Vec3 side = Norm({aim.z, 0.0f, neg(aim.x)});
  Vec3 cone;
  if (w.ConeTarget(o, aim, len, 35.0f, cone)) t.probe_sweep = w.Sweep(o, cone, 0.5f);
  float pitch[6] = {0.0f, 11.0f, 22.0f, 0.0f, 0.0f, 0.0f};
  float radius[6] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
  float yaw_l, yaw_r;
  if (t.f246) {
    fl.perch_handle = 0;
    PerchTarget p{};
    if (w.Perch(p) && (p.has_r || p.has_l)) {
      if (p.has_r) {
        e.has_r = 1;
        e.right = p.right;
        e.id_r = p.id_r;
      }
      if (p.has_l) {
        e.has_l = 1;
        e.left = p.left;
        e.id_l = p.id_l;
      }
      const Vec4& pos = t.hero.r[3];
      e.valid = 1;
      e.target = {100.0f * p.fwd.x + pos.x, 100.0f * p.fwd.y + pos.y, 100.0f * p.fwd.z + pos.z};
      e.normal = {neg(p.fwd.x), neg(p.fwd.y), neg(p.fwd.z)};
      e.u9c = p.h14acc;
      e.type = 0x12;
      fl.perch_handle = p.perch_handle;
      fl.zip_comp = 1;
      return;
    }
    float el = NegElev(aim) * F(0x42652ee0);
    pitch[1] = -11.0f;
    pitch[2] = 11.0f;
    pitch[3] = 5.0f - el;
    pitch[4] = 15.0f - el;
    pitch[5] = 25.0f - el;
    radius[3] = radius[4] = radius[5] = 0.25f;
    yaw_l = F(0x3e26ce93);
    yaw_r = F(0xbe26ce93);
  } else {
    fl.zip_comp = w.HasZipComponent();
    fl.perch_handle = 0;
    yaw_l = F(0x3e508238);
    yaw_r = F(0xbe508238);
  }
  const int rows = t.f246 ? 6 : 3;
  for (int r = 0; r < rows; r++) {
    Vec3 v = Rotate(aim, AxisAngle(side, F(0x3c8efa35) * pitch[r]));
    Quat ql = AxisAngle({0.0f, 1.0f, 0.0f}, yaw_l);
    Quat qr = AxisAngle({0.0f, 1.0f, 0.0f}, yaw_r);
    const float rad = radius[r];
    Vec3 a = v, b = v;
    for (int c = 0; c < 5; c += 2) {
      a = Rotate(a, ql);
      b = Rotate(b, qr);
      Vec3 ta{len * a.x + o.x, len * a.y + o.y, len * a.z + o.z};
      Vec3 tb{len * b.x + o.x, len * b.y + o.y, b.z * len + o.z};
      if (rad >= F(0x38d1b717)) {
        t.fan[r][c] = w.Sweep(o, ta, rad);
        t.fan[r][c + 1] = w.Sweep(o, tb, rad);
      } else {
        t.fan[r][c] = w.Ray(o, ta);
        t.fan[r][c + 1] = w.Ray(o, tb);
      }
    }
  }
  fl.fan_mode = t.f246;
  fl.fan_pending = 1;
}

uint32_t Rand(uint32_t s[4]) {
  uint32_t w = s[3];
  uint32_t t = (s[0] << 11) ^ s[0];
  uint32_t r = ((((w >> 11) ^ t) >> 8) ^ w) ^ t;
  s[0] = s[1];
  s[1] = s[2];
  s[2] = w;
  s[3] = r;
  return r;
}

namespace {

uint8_t RandBitClear(uint32_t rng[4]) { return (~(Rand(rng) >> 15)) & 1; }

// 0x114d3c0: a forward probe hit becomes one attach point (a random side; the right one in +0x246 mode).
bool Probe(const TargetingCtx& t, ZipEntry& e, FanQueries& q, uint32_t rng[4], int handle) {
  const HitRecord* h = q.Result(handle);
  if (!h) return false;
  if (h->flags & 0x100) return false;
  if (h->flags == 0) return false;
  uint8_t r = t.f246 ? 1 : RandBitClear(rng);
  uint8_t l = t.f246 ? 0 : r ^ 1;
  Vec3 pos = h->pos;
  if (r) {
    e.right = pos;
    e.id_r = q.HitId(*h);
    e.has_r = 1;
  }
  if (l) {
    e.left = pos;
    e.id_l = q.HitId(*h);
    e.has_l = 1;
  }
  return true;
}

}  // namespace

void FallbackTarget(const TargetingCtx& t, ZipEntry& e, TargetingFlags& fl, FanQueries& q, uint32_t rng[4]) {
  if (!fl.fan_pending) return;
  e.type = 0;
  fl.fan_pending = 0;
  e.has_l = 0;
  e.has_r = 0;
  e.valid = 0;
  bool hit = Probe(t, e, q, rng, 36);
  if (!hit) hit = Probe(t, e, q, rng, 37);
  const float step = fl.fan_mode == 0 ? F(0x413aaaab) : F(0x41155556);
  bool done = hit && !t.f246;
  Vec3 L = e.left, R = e.right;
  uint32_t idL = e.id_l, idR = e.id_r;
  uint8_t haveL = e.has_l, haveR = e.has_r;
  float aL = 0.0f, aR = 0.0f, rowL = 0.0f, rowR = 0.0f;
  for (int row = 0; row < 6 && !done; row++) {
    const float frow = (float)row;
    float ang = step;
    for (int col = 0; col < 5 && !done; col += 2, ang = ang + step) {
      Vec3 A{0.0f, 0.0f, 0.0f}, B{0.0f, 0.0f, 0.0f};
      uint32_t idA = 0, idB = 0;
      bool hitA = false, hitB = false;
      if (const HitRecord* h = q.Result(row * 6 + col)) {
        hitA = true;
        A = h->pos;
        idA = q.HitId(*h);
      }
      if (const HitRecord* h = q.Result(row * 6 + col + 1)) {
        hitB = true;
        B = h->pos;
        idB = q.HitId(*h);
      }
      if (!t.f246) {
        if (ang >= 25.0f) {
          if (!(haveL || hitA) || !(haveR || hitB)) continue;
          if (hitA && hitB) {
            L = A;
            idL = idA;
            haveL = 1;
          } else if (!haveL) {
            L = A;
            idL = idA;
            haveL = 1;
            done = true;
            continue;
          }
          haveR = 1;
          R = B;
          idR = idB;
          done = true;
          continue;
        }
        if (!hitB && !hitA) continue;
        uint8_t useB;
        if (ang > 15.0f && hitB && hitA) {
          if (RandBitClear(rng)) {
            R = B;
            idR = idB;
            L = A;
            idL = idA;
            haveR = 1;
            haveL = 1;
            done = true;
            continue;
          }
          useB = RandBitClear(rng);
        } else if (hitA && hitB) {
          useB = RandBitClear(rng);
        } else {
          useB = hitB;
        }
        haveL = useB ^ 1;
        if (useB) R = B;
        if (haveL) L = A;
        if (useB) idR = idB;
        if (haveL) idL = idA;
        haveR = useB;
        done = true;
        continue;
      }
      if (row >= 4) {
        hitA = hitA && !haveL;
        hitB = hitB && !haveR;
      }
      if (hitA) {
        if (hitB) {
          L = A;
          idL = idA;
          R = B;
          idR = idB;
          haveL = 1;
          haveR = 1;
          done = true;
          break;
        }
        if (haveL) {
          if (!haveR) continue;
          float d1 = fabs_bits(aL - aR), d0 = fabs_bits(ang - aR);
          bool gt = d1 > d0;
          float x = fabs_bits(d0 - d1);
          bool closer = !(x >= F(0x38d1b717)) && !(fabs_bits(frow - rowR) >= fabs_bits(rowL - rowR));
          if (!gt && !closer) continue;
        }
        haveL = 1;
        idL = idA;
        aL = ang;
        L = A;
        rowL = frow;
      } else {
        if (!hitB) continue;
        if (haveR) {
          if (!haveL) continue;
          float d1 = fabs_bits(aR - aL), d0 = fabs_bits(ang - aL);
          bool gt = d1 > d0;
          float x = fabs_bits(d0 - d1);
          bool closer = !(x >= F(0x38d1b717)) && !(fabs_bits(frow - rowL) >= fabs_bits(rowR - rowL));
          if (!gt && !closer) continue;
        }
        haveR = 1;
        R = B;
        idR = idB;
        aR = ang;
        rowR = frow;
      }
    }
  }
  for (int i = 0; i < 36; i++) q.Result(i);
  const Vec4& pos = t.hero.r[3];
  if (t.f246 && !(haveR && haveL)) {
    float z = t.aim.z, x = t.aim.x;
    float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
    if (m > 0.0f) {
      float inv = 1.0f / m;
      float xs = inv * x, zs = inv * z;
      float k = 1.0f / sqrt_ss(zs * zs + xs * xs);
      x = k * xs;
      z = k * zs;
    }
    float z20 = z * 20.0f, xm20 = x * -20.0f, x60 = x * 60.0f;
    if (!haveL) {
      L = {(x60 + pos.x) + z20, pos.y - 16.0f, (z * 60.0f + pos.z) + xm20};
      haveL = 1;
      idL = 0;
    }
    if (!haveR) {
      R = {(x60 + pos.x) - z20, pos.y - 16.0f, (z * 60.0f + pos.z) - xm20};
      haveR = 1;
      idR = 0;
    }
  }
  if (t.f247 && haveL) {
    if (!haveR) {
      R = L;
      idR = idL;
    }
    haveR = 1;
    haveL = 0;
  }
  if (haveR) {
    e.right = R;
    e.has_r = 1;
    e.id_r = idR;
  }
  if (haveL) {
    e.left = L;
    e.has_l = 1;
    e.id_l = idL;
  }
  if (!haveL && !haveR) return;
  e.valid = 1;
  e.target = {t.aim.x * 100.0f + pos.x, 100.0f * t.aim.y + pos.y, 100.0f * t.aim.z + pos.z};
  e.normal = {neg(t.aim.x), neg(t.aim.y), neg(t.aim.z)};
}

}  // namespace msm2::zip
