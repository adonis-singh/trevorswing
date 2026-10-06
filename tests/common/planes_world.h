// Half-space worlds for the host tests (msm2host::World fakes): the floor y < 0 and the planes given; each query
// answers the nearest plane hit.
#pragma once
#include <cmath>
#include <cstdlib>
#include <vector>

#include "traversal.h"

namespace planes {

using msm2host::Mat4;
using msm2host::RayHit;
using msm2host::Vec3;
using msm2host::Volume;

struct Plane {
  Vec3 n;
  float d;  // solid where n . p < d
};

float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 add(const Vec3& a, const Vec3& b, float s) { return {a.x + b.x * s, a.y + b.y * s, a.z + b.z * s}; }
float len(const Vec3& v) { return std::sqrt(dot(v, v)); }

// Half spaces: the floor y < 0 and the planes given.
class Planes final : public msm2host::World {
public:
  std::vector<Plane> planes{{{0, 1, 0}, 0}};

  void gather(Vec3, float, std::vector<Volume>&) override {}
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
    bool any = false;
    float best = 2.0f;
    for (const Plane& p : planes) {
      const float da = dot(p.n, a) - p.d - r, db = dot(p.n, b) - p.d - r;
      if (!(da >= 0.0f) || !(db <= 0.0f) || da == db) continue;
      const float t = da / (da - db);
      if (t >= best) continue;
      best = t;
      any = true;
      hit = {};
      hit.pos = add(add(a, {b.x - a.x, b.y - a.y, b.z - a.z}, t), p.n, -r);
      hit.normal = p.n;
      hit.dist = t * len({b.x - a.x, b.y - a.y, b.z - a.z});
    }
    return any;
  }
  bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
    bool any = false;
    float best = 2.0f;
    for (const Plane& p : planes) {
      const Vec3 low = dot(p.n, a) < dot(p.n, b) ? a : b;
      const float gap = dot(p.n, low) - p.d - r, nm = dot(p.n, move);
      if (gap < -1e-5f || (gap > 0.0f ? !(nm < -gap) : !(nm < 0.0f))) continue;
      const float s = gap > 0.0f ? gap / -nm : 0.0f;
      if (s >= best) continue;
      best = s;
      any = true;
      hit = {};
      hit.pos = add(add(low, move, s), p.n, -r);
      hit.normal = p.n;
      hit.dist = s * len(move);
    }
    return any;
  }
  void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
    out.clear();
    for (const Plane& p : planes) {
      const float dist = dot(p.n, c) - p.d;
      if (!(dist < r)) continue;
      RayHit h{};
      h.pos = add(c, p.n, -dist);
      h.normal = p.n;
      h.dist = std::fmax(dist, 0.0f);
      out.push_back(h);
    }
  }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override {}
};

}  // namespace planes
