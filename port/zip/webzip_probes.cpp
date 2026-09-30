// Web-zip driver probes 0x1396a30 / 0x1397510 / 0x1396d00 (docs/re/webzip.md section 2.3).
#include "msm2/zip_probes.h"

namespace msm2::zip {
namespace {

constexpr float kNoHit = 1e30f;  // 0x7149f2ca

float F(uint32_t b) { return __builtin_bit_cast(float, b); }
float Sqrt(float x) { return float(sqrt_ss(sf(x))); }

Vec3 Pos(const ProbeInputs& in) { return {in.hero.r[3].x, in.hero.r[3].y, in.hero.r[3].z}; }

// 0x1396a30 body: two forward sweeps (from 1 m and 1.75 m above the hero, 30 m along +0x2bc).
void CollProbes(WebZipDrv& d, const ProbeInputs& in, ProbeWorld& w) {
  const Vec3 p = Pos(in);
  const Vec3 f1{p.x, p.y + 1.0f, p.z};
  const Vec3 f2{p.x, p.y + 1.75f, p.z};
  const float dz = 30.0f * d.dir.z, dy = 30.0f * d.dir.y, dx = 30.0f * d.dir.x;
  const Vec3 t1{dx + f1.x, dy + f1.y, dz + f1.z};
  const Vec3 t2{dx + p.x, (dy + p.y) + 1.75f, dz + p.z};
  const HitRecord* r1 = w.Result(d.h140);
  const HitRecord* r2 = w.Result(d.h144);
  auto along = [&](const HitRecord* r, const Vec3& f) {
    if (!r) return kNoHit;
    return ((r->pos.x - f.x) * d.dir.x + (r->pos.y - f.y) * d.dir.y) + (r->pos.z - f.z) * d.dir.z;
  };
  d.probe_low = along(r1, f1);
  d.wall_dist = along(r2, f2);
  d.h140 = w.Sweep(f1, t1, 0.25f);
  d.h144 = w.Sweep(f2, t2, 0.25f);
}

// 0x1397510: eight upward sweeps at 2 m steps along +0x2bc; the lowest hit below the reach so far caps the
// ceiling (+0x170 min; +0x174 = +0x170 - 2.5, also capped by the mover limit and the volume height).
void VertProbes(WebZipDrv& d, const ProbeInputs& in, ProbeWorld& w) {
  const float tv = in.time_in_state * 4.0f;
  for (uint32_t i = 0; i < 8; ++i) {
    const HitRecord* r = w.Result(d.vert_h[i]);
    const float lim = fmin_sse(d.wall_dist, d.probe_low) - 2.0f;
    const float fi = float(i);
    if (!((fi + fi) + tv > lim) && r) d.probe_170 = fmin_sse(d.probe_170, r->pos.y);
  }
  if (in.mover_2a8) d.probe_170 = fmin_sse(d.probe_170, in.mover_288);
  d.ceiling = (d.probe_170 < kNoHit || d.probe_170 > kNoHit) ? d.probe_170 - 2.5f : kNoHit;
  float h;
  if (w.VolumeHeight(Pos(in), h)) d.ceiling = fmin_sse(d.ceiling, h);
  for (uint32_t i = 0; i < 8; ++i) {
    const float fi = float(i);
    const float f = fi + fi;
    const float fz = f * d.dir.z, fy = f * d.dir.y;
    const Vec3 p = Pos(in);
    const Vec3 from{f * d.dir.x + p.x, fy + (1.0f + p.y), fz + p.z};
    const Vec3 to{from.x, (11.0f + p.y) + fy, from.z};
    d.vert_h[i] = w.Sweep(from, to, 0.25f);
  }
}

// 0x1396d00: decides once per zip whether the camera looks along the zip (+0x289); if so, steers +0x2bc to
// the farthest clear direction of last frame's 17-sweep fan (outward from the centre when the centre is
// blocked 4..20 m away) and issues the next fan (+-20 deg around +0x2c8, 0.6 m sweeps, 30 m).
void FanProbes(WebZipDrv& d, const ProbeInputs& in, ProbeWorld& w) {
  if (!d.fan_checked) {
    const Mat4 cam = w.CameraMatrix();
    float x = cam.r[2].x, z = cam.r[2].z;
    const float m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), 0.0f));
    if (m > 0.0f) {
      const float inv = 1.0f / m;
      z = z * inv;
      x = x * inv;
      const float k = 1.0f / Sqrt(x * x + z * z);
      z = z * k;
      x = x * k;
    }
    d.fan_on = !(z * d.dir0.z + x * d.dir0.x >= 0.5f);
    d.fan_checked = 1;
  }
  if (!d.fan_on) return;
  const float pz = in.hero.r[3].z, px = in.hero.r[3].x;
  float dist[17];
  for (int i = 0; i < 17; ++i) {
    const HitRecord* r = w.Result(d.fan_h[i]);
    if (!r) {
      dist[i] = kNoHit;
      continue;
    }
    const float dz = r->pos.z - pz, dx = r->pos.x - px;
    const float m = fmax_sse(fabs_bits(dx), fabs_bits(dz));
    const float inv = 1.0f / m;
    const float zs = inv * dz, xs = inv * dx;
    const float len = Sqrt(xs * xs + zs * zs) * m;
    dist[i] = 0.0f < m ? len : 0.0f;
  }
  d.dir = d.dir0;
  float best = dist[8], add = 4.0f;
  if (best > 4.0f && best < 20.0f) {
    for (int k = 1; k <= 8; ++k) {
      const int idx = dist[8 + k] > dist[8 - k] ? 8 + k : 8 - k;
      if (!(best + add >= dist[idx])) {
        d.dir = d.fan_dir[idx];
        best = dist[idx];
        add = 1.0f;
      }
    }
  }
  const Quat q0 = AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, F(0x3eb2b8c2));
  Vec3 v = Rotate(d.dir0, q0);
  const Quat q = AxisAngle(Vec3{0.0f, 1.0f, 0.0f}, F(0xbd1edd1f));
  for (int i = 0; i < 17; ++i) {
    const Vec3 p = Pos(in);
    const Vec3 from{p.x, 1.0f + p.y, p.z};
    const Vec3 to{30.0f * v.x + p.x, (30.0f * v.y + p.y) + 1.0f, 30.0f * v.z + p.z};
    d.fan_h[i] = w.Sweep(from, to, 0.6f);
    d.fan_dir[i] = v;
    v = Rotate(v, q);
  }
}

}  // namespace

void UpdateProbes(WebZipDrv& d, const ProbeInputs& in, ProbeWorld& w) {
  if (d.f2fc || d.f2fd) return;
  CollProbes(d, in, w);
  VertProbes(d, in, w);
  FanProbes(d, in, w);
}

}  // namespace msm2::zip
