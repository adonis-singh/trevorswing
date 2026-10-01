#include "msm2/dropoff.h"

#include <cstring>

#include "../attach/internal.h"

namespace msm2::dropoff {

using attach::detail::zero3;
using msm2::detail::F;
using msm2::detail::fneg_bits;
using msm2::detail::sqrt_ss;

namespace {

constexpr uint32_t k1e30 = 0x7149f2ca;

bool zero(const Vec3& v) {
  const float a[3] = {v.x, v.y, v.z};
  return zero3(a);
}

// Flat direction from (x, z): m = max(|x|, max(|z|, 0)); normalized after dividing by m, unchanged unless m > 0.
Vec3 flat_dir(float x0, float z0) {
  sf x = x0, z = z0;
  const float m = fmax_sse(fabs_bits(x0), fmax_sse(fabs_bits(z0), 0.0f));
  if (m > 0.0f) {
    const sf s = sf(1.0f) / sf(m);
    z = z * s, x = x * s;
    const sf k = sf(1.0f) / sf(sqrt_ss(float(x * x + z * z)));
    z = k * z, x = k * x;
  }
  return {float(x), 0.0f, float(z)};
}

float pick(float over, float def) { return over != F(k1e30) ? over : def; }

// The xz length of 0xf0bdd0: m = vmaxss(|dz|, |dx|), then sqrt((dz/m)^2 + (dx/m)^2) * m, 0 unless m > 0.
float flat_len(float dx, float dz) {
  const sf m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
  const sf r = sf(1.0f) / m;
  const sf z = sf(dz) * r, x = sf(dx) * r;
  const sf l = sf(sqrt_ss(float(z * z + x * x))) * m;
  return float(sf(0.0f) < m ? l : sf(0.0f));
}

}  // namespace

void init_dropoff(DropoffHunter& d) {
  std::memset(&d, 0, sizeof d);
  for (uint32_t& h : d.handle) h = kNoProbe;
  d.aheadHandle = kNoProbe;
  for (int i = 0; i < 4; i++) {
    d.paramOverride[i] = F(k1e30);
    d.param[i] = F(k1e30);
    d.issuedParam[i] = F(k1e30);
  }
}

void activate_dropoff(DropoffHunter& d, const float m[4][4]) {
  d.dir = {m[2][0], m[2][1], m[2][2]};
  d.aheadHandle = kNoProbe;
  for (uint32_t& h : d.handle) h = kNoProbe;
  std::memset(d.point, 0, sizeof d.point);
  d.dropDist = -1.0f;
  d.dropHeight = -1.0f;
  d.dirOverrideOn = 0;
  d.dirRequestOn = 0;
}

void issue_probes(DropoffHunter& d, DropoffHost& host, ProbeService& probes) {
  if (host.suspended()) {
    d.aheadHandle = kNoProbe;
    for (uint32_t& h : d.handle) h = kNoProbe;
    return;
  }
  float m[4][4];
  host.transform(m);
  const Vec3 v = host.velocity();
  if (v.z * v.z + v.x * v.x > F(0x3c23d70a)) {
    d.dir = flat_dir(v.x, v.z);
  } else if (d.dirRequestOn != 0 &&
             d.dirRequest.x * d.dirRequest.x + d.dirRequest.z * d.dirRequest.z > F(0x38d1b717)) {
    d.dir = flat_dir(d.dirRequest.x, d.dirRequest.z);
    d.dirRequestOn = 0;
  }
  if (d.dirOverrideOn) d.dir = d.dirOverride;

  const bool swing = host.swinging();
  const float len = pick(d.paramOverride[0], 18.0f);
  const float up = pick(d.paramOverride[1], swing ? 3.0f : 1.0f);
  const float depth = pick(d.paramOverride[2], swing ? 40.0f : 15.0f);
  const float radius = pick(d.paramOverride[3], F(0x3d4ccccd));
  const int32_t count = d.countOverride != 0 ? d.countOverride : 10;
  d.param[0] = len, d.param[1] = up, d.param[2] = depth, d.param[3] = radius;
  d.count = count;

  const sf Ux = m[1][0], Uy = m[1][1], Uz = m[1][2];
  const sf L = len, H = up;
  sf sx = Ux * H + sf(m[3][0]), sy = sf(m[3][1]) + Uy * H, sz = sf(m[3][2]) + Uz * H;
  float s[3] = {float(sx), float(sy), float(sz)};
  const float e[3] = {float(L * sf(d.dir.x) + sx), float(L * sf(d.dir.y) + sy), float(L * sf(d.dir.z) + sz)};
  d.aheadHandle = probes.sweep(s, e, radius);

  const sf step = (L - sf(2.25f)) / sf(float(count > 1 ? count : 1));
  const sf down = fneg_bits(depth);
  for (int32_t i = 0; i < count; i++) {
    const sf k = i < 3 ? sf(0.75f) : step;
    sx = k * sf(d.dir.x) + sx;
    sy = k * sf(d.dir.y) + sy;
    sz = k * sf(d.dir.z) + sz;
    s[0] = float(sx), s[1] = float(sy), s[2] = float(sz);
    const float to[3] = {float(Ux * down + sx), float(Uy * down + sy), float(Uz * down + sz)};
    d.handle[i] = i < 3 ? probes.sweep(s, to, radius) : probes.ray(s, to);
    d.start[i] = {s[0], s[1], s[2]};
  }
}

void snapshot_starts(DropoffHunter& d) { std::memcpy(d.issuedStart, d.start, sizeof d.start); }

void collect_probes(DropoffHunter& d, const float m[4][4], const ProbeService& probes) {
  const float* U = m[1];
  const Vec3 T = {m[3][0], m[3][1], m[3][2]};
  d.ref = T;
  d.dropHeight = -1.0f;
  d.dropDist = -1.0f;
  if (!probes.ready(d.aheadHandle)) return;
  float ahead = 100.0f;
  float pos[3];
  const bool hitAhead = probes.hit(d.aheadHandle, pos);
  d.aheadHandle = kNoProbe;
  if (hitAhead)
    ahead = fmax_sse(((pos[1] - T.y) * d.dir.y + (pos[0] - T.x) * d.dir.x) + (pos[2] - T.z) * d.dir.z, 0.0f);

  const int32_t n = d.count;
  std::memcpy(d.issuedParam, d.param, sizeof d.param);
  d.issuedCount = n;
  const float spacing = d.param[0] / float(n);
  d.aheadDist = ahead;
  Vec3 prev = T;
  for (int32_t i = 0; i < n; i++) {
    bool found = false;
    if (probes.ready(d.handle[i])) {
      found = probes.hit(d.handle[i], pos);
      d.handle[i] = kNoProbe;
    }
    const float dist = float(i) * spacing;
    d.point[i] = {0.0f, 0.0f, 0.0f};
    if (!(ahead > dist)) continue;
    if (found) d.point[i] = {pos[0], pos[1], pos[2]};
    if (!(0.0f > d.dropDist)) continue;
    d.ref = i > 0 ? d.issuedStart[i - 1] : T;
    if (!found) {
      d.dropDist = dist;
      d.dropHeight = 1000000.0f;
      d.dropStart = d.issuedStart[i];
      continue;
    }
    const Vec3& p = d.point[i];
    const float drop = fneg_bits(((p.x - prev.x) * U[0] + (p.y - prev.y) * U[1]) + (p.z - prev.z) * U[2]);
    if (drop > F(0x3ee66666)) {
      d.dropDist = dist;
      d.dropHeight = drop;
      d.dropStart = d.issuedStart[i];
    }
    prev = p;
  }
}

Vec3 highest_point(const DropoffHunter& d, const Vec3& hero, float maxDist, float minDistSq) {
  Vec3 out = {0.0f, 0.0f, 0.0f};
  const float maxSq = maxDist * maxDist;
  const uint32_t n = uint32_t(d.issuedCount);
  for (uint32_t i = 0; i < n; i++) {
    const Vec3& p = d.point[i];
    if (zero(p)) continue;
    const float dx = hero.x - p.x, dz = hero.z - p.z;
    const float d2 = dz * dz + dx * dx;
    if (!(d2 >= minDistSq)) continue;
    if (d2 > maxSq) break;
    if (!(out.y >= p.y)) out = p;
  }
  return out;
}

bool nearest_point(const DropoffHunter& d, const Vec3& a, Vec3* out) {
  const int32_t n = d.issuedCount;
  const float spacing = d.issuedParam[0] / float(n);
  float best = F(k1e30);
  bool found = false;
  for (int32_t i = 0; i < n; i++) {
    const Vec3& p = d.point[i];
    if (zero(p)) continue;
    if (float(i) * spacing > d.aheadDist - 2.0f) continue;
    const float dx = a.x - p.x, dy = a.y - p.y, dz = a.z - p.z;
    const float d2 = (dy * dy + dx * dx) + dz * dz;
    if (d2 >= best) continue;
    *out = p;
    found = true;
    best = d2;
  }
  return found;
}

bool drop_edge(const DropoffHunter& d, const Vec3& pos, float maxDist, float minHeight, float* dist, float* height) {
  if (flat_len(d.dropStart.x - pos.x, d.dropStart.z - pos.z) >= d.aheadDist) return false;
  const float e = flat_len(d.ref.x - pos.x, d.ref.z - pos.z);
  if (minHeight >= d.dropHeight || e > maxDist) return false;
  *dist = e;
  *height = d.dropHeight;
  return true;
}

}  // namespace msm2::dropoff
