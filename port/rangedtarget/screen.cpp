// Stage 7 (0x10e7760): the screen projection of the queries and the per-candidate visibility (docs/re/ranged-target.md). Every sum is in the order of the original's
// instructions; comparisons are its vcomiss branches (a NaN takes the `jbe` / `jb` side).
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::Abs;
using detail::C;

constexpr uint32_t kShotBase = 0xc241da0;

sf Clamp01(sf v) { return fmin_sse(fmax_sse(v, sf(0.0f)), C(0x3f800000)); }

// Screen position of a point as the query pass computes it: x, y, depth over w (the same matrix as Project, the sums grouped as this function groups them).
struct Screen {
  sf x, y, z;
};
Screen QueryScreen(const uint8_t* m, sf x, sf y, sf z) {
  const sf inv = sf(1.0f) / ((x * rdf(m, 0x10c) + y * rdf(m, 0x11c)) + (z * rdf(m, 0x12c) + rdf(m, 0x13c)));
  const sf px = (x * rdf(m, 0x100) + y * rdf(m, 0x110)) + (z * rdf(m, 0x120) + rdf(m, 0x130));
  const sf py = (x * rdf(m, 0x104) + y * rdf(m, 0x114)) + (z * rdf(m, 0x124) + rdf(m, 0x134));
  const sf pz = (y * rdf(m, 0x118) + x * rdf(m, 0x108)) + (z * rdf(m, 0x128) + rdf(m, 0x138));
  return {px * inv, py * inv, pz * inv};
}
// The same for a candidate's world point (other grouping of the first products).
Screen CandidateScreen(const uint8_t* m, sf x, sf y, sf z) {
  const sf inv = sf(1.0f) / ((y * rdf(m, 0x11c) + x * rdf(m, 0x10c)) + (z * rdf(m, 0x12c) + rdf(m, 0x13c)));
  const sf px = (y * rdf(m, 0x110) + x * rdf(m, 0x100)) + (z * rdf(m, 0x120) + rdf(m, 0x130));
  const sf py = (x * rdf(m, 0x104) + y * rdf(m, 0x114)) + (z * rdf(m, 0x124) + rdf(m, 0x134));
  const sf pz = (x * rdf(m, 0x108) + y * rdf(m, 0x118)) + (z * rdf(m, 0x128) + rdf(m, 0x138));
  return {px * inv, py * inv, pz * inv};
}
// Inside the view volume: depth in (0, 1), x and y in (-1, 1).
bool Inside(const Screen& s) {
  return s.z > sf(0.0f) && !(s.z >= C(0x3f800000)) && s.y > C(0xbf800000) && !(s.y >= C(0x3f800000)) && s.x > C(0xbf800000) && !(s.x >= C(0x3f800000));
}
// The (x, z) normalize of the hero-relative direction: m = max(max(|z|, 0), |x|); (k * x, k * z) with k = 1 / sqrt((s x)^2 + (s z)^2) when m > 0.
void Direction2(sf* x, sf* z, bool scaleFirst) {
  const sf m = fmax_sse(fmax_sse(Abs(*z), sf(0.0f)), Abs(*x));
  if (!(m > sf(0.0f))) return;
  const sf inv = sf(1.0f) / m;
  sf a, b;
  if (scaleFirst) {
    a = inv * *x, b = inv * *z;
    const sf k = sf(1.0f) / sqrt_ss(a * a + b * b);
    *x = k * a, *z = k * b;
  } else {
    b = *z * inv, a = *x * inv;
    const sf k = sf(1.0f) / sqrt_ss(b * b + a * a);
    *x = k * a, *z = k * b;
  }
}
}  // namespace

void ScreenStage(uint8_t* p, float dtArg, Engine& e) {
  const uint8_t* cam = rd<const uint8_t*>(p, 0x9eb8);
  if (!cam) return;
  const uint8_t* sel = rd<const uint8_t*>(p, off::kSelection);
  const sf dt(dtArg);
  const sf heroX = rdf(p, 0x9ef0), heroY = rdf(p, 0x9ef4), heroZ = rdf(p, 0x9ef8);
  const sf deg = C(0x3c8efa35);  // 0.017453292
  const sf cosNear = sf(Cos(float(rdf(sel, 0x130) * deg)));
  const sf farAngle = rdf(sel, 0x134);
  const sf cosFar = sf(Cos(float(farAngle * deg)));
  const sf aspect = sf(1.0f) / rdf(cam, 0x41c);
  const sf blend = (p[0x9fd9] & 2) ? sf(Ramp(rd<float>(p, 0x9f94), rd<float>(sel, 0x138), rd<float>(sel, 0x13c))) : sf(0.0f);
  const sf radius = ((rdf(sel, 0x144) - rdf(sel, 0x140)) * blend) + rdf(sel, 0x140);
  const sf radiusFar = ((rdf(sel, 0x14c) - rdf(sel, 0x148)) * blend) + rdf(sel, 0x148);
  std::memset(p + 0xffc0, 0, 0x34);
  bool anyVisible = false;
  for (int j = 0; j < p[off::kQueryCount]; ++j) {
    const size_t q = off::kQueries + size_t(j) * kQueryStride;
    const size_t cand = off::kCandidates + size_t(p[q + 1]) * kCandidateStride;
    const int nextCandidate = j < int(p[off::kQueryCount]) - 1 ? int(p[q + kQueryStride + 1]) : -2;
    const sf x = rdf(p, q + 0x14), y = rdf(p, q + 0x18), z = rdf(p, q + 0x1c);
    const Screen s = QueryScreen(cam, x, y, z);
    wrf(p, q + 0x20, s.x), wrf(p, q + 0x24, s.y), wrf(p, q + 0x28, s.z);
    // the same point moved a quarter along the hero's axis: its screen height difference is the query's vertical extent
    const sf x2 = (sf(0.25f) * rdf(p, 0x9f10)) + x, y2 = (sf(0.25f) * rdf(p, 0x9f14)) + y, z2 = (sf(0.25f) * rdf(p, 0x9f18)) + z;
    const sf ratio = ((x2 * rdf(cam, 0x104) + y2 * rdf(cam, 0x114)) + (z2 * rdf(cam, 0x124) + rdf(cam, 0x134))) /
                     ((y2 * rdf(cam, 0x11c) + x2 * rdf(cam, 0x10c)) + (z2 * rdf(cam, 0x12c) + rdf(cam, 0x13c)));
    const sf extent = Abs(ratio - s.y), extentX = extent * aspect;
    wrf(p, q + 0x30, extentX), wrf(p, q + 0x2c, extent);
    bool visible;
    if (Inside(s)) {
      visible = true;
    } else {
      const uint32_t target = rd<uint32_t>(p, cand + 0x30);
      const bool body = (rd<uint16_t>(p, cand + 0x2e) >> 5) & 1;
      if (target & 0x20000000) {
        visible = body;
      } else if (!(target & 2)) {
        visible = body;
      } else if (!body) {
        visible = false;
      } else {
        visible = s.z > sf(0.0f) && !(s.z >= C(0x3f800000)) && (extentX + s.x) >= C(0xbf800000) && !((s.x - extentX) > C(0x3f800000)) &&
                  (s.y + extent) >= C(0xbf800000) && !((s.y - extent) > C(0x3f800000));
      }
    }
    anyVisible |= visible;
    if (int(p[q + 1]) == nextCandidate) continue;  // the candidate's last query decides

    // ---- the candidate: its world point and visibility
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(p, cand + 0x24));
    const uint8_t* t = e.ActorTransform(actor);
    sf X = sf(0.0f), Y = C(0xc9800000), Z = sf(0.0f);
    if (t) {
      const sf a = rdf(t, 0x40), b = rdf(t, 0x44), c = rdf(t, 0x48);
      X = ((b * rdf(t, 0x10) + a * rdf(t, 0)) + c * rdf(t, 0x20)) + rdf(t, 0x30);
      Y = ((b * rdf(t, 0x14) + a * rdf(t, 4)) + c * rdf(t, 0x24)) + rdf(t, 0x34);
      Z = ((b * rdf(t, 0x18) + a * rdf(t, 8)) + c * rdf(t, 0x28)) + rdf(t, 0x38);
    }
    e.ComponentFromHandle(rd<uint32_t>(p, cand));
    const Screen cs = CandidateScreen(cam, X, Y, Z);
    auto flags = [&]() { return rd<uint16_t>(p, cand + 0x2e); };
    auto setFlags = [&](uint16_t f) { wr<uint16_t>(p, cand + 0x2e, f); };
    setFlags(Inside(cs) ? uint16_t(flags() | 4) : uint16_t(flags() & 0xfffb));
    const size_t idx = p[q + 1], screenData = 0x8ab0 + 0x20 * idx;
    if (anyVisible) {
      wr<uint32_t>(p, 0xffc0, rd<uint32_t>(p, 0xffc0) + 1);
      for (uint32_t i = 1; i < 13; ++i) wr<uint32_t>(p, 0xffc0 + 4 * i, rd<uint32_t>(p, 0xffc0 + 4 * i) + ((rd<uint16_t>(p, cand + 0x2c) >> i) & 1));
      wrf(p, screenData, X), wrf(p, screenData + 4, Y), wrf(p, screenData + 8, Z);
      wr<uint32_t>(p, screenData + 0x10, 0);
      setFlags(uint16_t(flags() & 0xf777));
      setFlags(uint16_t(flags() | 0x10));
    } else {
      setFlags(uint16_t(flags() & 0xf7ef));
      if (!((flags() >> 3) & 1)) {
        sf dx = rdf(p, screenData) - heroX, dz = rdf(p, screenData + 8) - heroZ;
        Direction2(&dx, &dz, true);
        sf ex = X - heroX;
        const sf ey = Y - heroY;
        sf ez = Z - heroZ;
        const sf distSq = (ey * ey + ex * ex) + ez * ez;
        Direction2(&ex, &ez, false);
        const sf dot = (ez * dz) + (ex * dx);
        sf add;
        if (rd<double>(p, screenData + 0x18) > rd<double>(p, 0x9fb8)) {
          setFlags(uint16_t(flags() | 0x800));
          add = sf(0.0f);
        } else if (detail::Same(farAngle, sf(0.0f)) || !(dot >= cosFar)) {
          add = dt + rdf(p, screenData + 0xc);
        } else if (distSq > radius * radius) {
          const sf dist = sqrt_ss(fmax_sse(distSq, sf(0.0f)));
          const sf span = radiusFar - radius;
          sf r;
          if (Abs(span) > C(0x38d1b717))
            r = Clamp01((dist - radius) / span);
          else if (!(dist >= radius))
            r = sf(0.0f);
          else
            r = radius < dist ? C(0x3f800000) : C(0x3f000000);
          add = (((rdf(sel, 0x150) - C(0x3f800000)) * r) + C(0x3f800000)) * dt;
        } else {
          add = dot > cosNear ? sf(0.0f) : dt;
        }
        wrf(p, screenData + 0x10, add + rdf(p, screenData + 0x10));
        if (!(rdf(p, screenData + 0xc) >= rdf(p, screenData + 0x10)))
          setFlags(uint16_t(flags() | 8));
        else if (e.FindComponent(actor, kShotBase))
          setFlags(uint16_t(flags() | 0x80));
      }
    }
    anyVisible = false;
  }
}

}  // namespace msm2::rt
