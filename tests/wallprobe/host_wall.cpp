// GTA host adapter (gta/plugin/src/msm2host/wallprobe.cpp) on Linux over a box world: a building face at z = 0
// (normal -z, 30 m high) and the ground. The hero runs at the face at 6 m/s; checks that the wall run attach test
// finds the face once it is in range and not before, that the wall crawl tests accept the face, and that the
// wall probe on the face reports a valid wall point on it.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "recording.h"
#include "wallprobe.h"

using namespace msm2host;
namespace wp = msm2::wallprobe;

namespace {

struct Box {
  Vec3 lo, hi;
};

// Segment a->b against boxes grown by `r` (sphere sweep as a ray against the Minkowski box); nearest entry.
class BoxWorld final : public World {
public:
  std::vector<Box> boxes;
  void gather(Vec3, float, std::vector<Volume>&) override { std::abort(); }
  bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return cast(a, b, 0.0f, hit); }
  bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override { return cast(a, b, r, hit); }
  bool capsuleCast(msm2host::Vec3, msm2host::Vec3, float, msm2host::Vec3, msm2host::RayHit&) override { std::abort(); }
  void overlap(msm2host::Vec3, float, std::vector<msm2host::RayHit>&) override { std::abort(); }
  Mat4 entityTransform(int) override { std::abort(); }
  void spheres(Vec3, float, std::vector<const tsvol::Record*>&) override { std::abort(); }

private:
  bool cast(const Vec3& a, const Vec3& b, float r, RayHit& hit) const {
    const float d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, o[3] = {a.x, a.y, a.z};
    const float len = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    bool found = false;
    float best = 2.0f;
    for (const Box& x : boxes) {
      const float lo[3] = {x.lo.x - r, x.lo.y - r, x.lo.z - r}, hi[3] = {x.hi.x + r, x.hi.y + r, x.hi.z + r};
      float t0 = 0.0f, t1 = 1.0f;
      int axis = -1;
      float sign = 0.0f;
      bool miss = false;
      for (int k = 0; k < 3 && !miss; k++) {
        if (std::fabs(d[k]) < 1e-9f) {
          miss = o[k] < lo[k] || o[k] > hi[k];
          continue;
        }
        float ta = (lo[k] - o[k]) / d[k], tb = (hi[k] - o[k]) / d[k];
        float s = -1.0f;
        if (ta > tb) std::swap(ta, tb), s = 1.0f;
        if (ta > t0) t0 = ta, axis = k, sign = s;
        t1 = std::fmin(t1, tb);
        miss = t0 > t1;
      }
      if (miss || axis < 0 || t0 >= best) continue;
      found = true;
      best = t0;
      float nv[3] = {};
      nv[axis] = sign;
      const Vec3 n = {nv[0], nv[1], nv[2]};
      const Vec3 c = {o[0] + d[0] * t0, o[1] + d[1] * t0, o[2] + d[2] * t0};
      hit.normal = n;
      hit.pos = {c.x - n.x * r, c.y - n.y * r, c.z - n.z * r};
      hit.dist = t0 * len;
      hit.entity = 0;
      hit.vehicle = false;
    }
    return found;
  }
};

Mat4 frame_at(const Vec3& p) {
  Mat4 m{};
  m.r[0] = {1.0f, 0.0f, 0.0f, 0.0f};
  m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
  m.r[2] = {0.0f, 0.0f, 1.0f, 0.0f};
  m.r[3] = {p.x, p.y, p.z, 1.0f};
  return m;
}

}  // namespace

int main() {
  ts::set_game_mxcsr();
  ts::Checker k{"wallprobe host"};
  BoxWorld boxes;
  boxes.boxes = {{{-20.0f, 0.0f, 0.0f}, {20.0f, 30.0f, 4.0f}}, {{-50.0f, -1.0f, -50.0f}, {50.0f, 0.0f, 50.0f}}};
  WallProbeWorld w;
  w.world = &boxes;
  w.laneDir = [](const Vec3& n, float) { return Vec3{-n.z, 0.0f, n.x}; };

  HostWallHunter hunter;
  const Vec3 vel = {0.0f, 0.0f, 6.0f}, fwd = {0.0f, 0.0f, 1.0f};
  float firstAttach = NAN, lastMiss = NAN;
  uint64_t attached = 0, frames = 0;
  for (int f = 0; f <= 60; f++) {
    const Vec3 pos = {0.0f, 0.0f, -8.0f + 0.2f * float(f)};
    if (pos.z > -0.45f) break;
    wp::HunterInput in{};
    in.actor = frame_at(pos);
    in.stick = fwd;
    in.stickMag = 1.0f;
    in.vel = in.vel1 = vel;
    in.moveMode = 0;
    in.groundValid = 1;
    in.groundHeight = 0.0f;
    in.tracker76f = 0x20;
    in.hasShapeConfig = true;
    in.shapeConfig = msm2host::kCrawlShapeRadius;
    w.actor = pos;
    hunter.frame(in, {}, w);
    wp::AttachHit hit{};
    const bool ok = hunter.attach(fwd, vel, 3.0f, false, &hit, w);
    frames++;
    if (!ok) {
      lastMiss = pos.z;
      continue;
    }
    attached++;
    if (std::isnan(firstAttach)) firstAttach = pos.z;
    k.eq_u32(std::fabs(hit.point.z) < 1e-3f, 1, "attach point on the face", f);
    k.eq_u32(std::fabs(hit.normal.z + 1.0f) < 1e-3f && std::fabs(hit.normal.x) < 1e-3f, 1, "attach normal -z", f);
  }
  std::printf("hunter: %llu frames, %llu attached; first attach at z %.2f, last miss at z %.2f\n",
              (unsigned long long)frames, (unsigned long long)attached, firstAttach, lastMiss);
  k.eq_u32(attached > 0, 1, "attaches near the face", 0);
  k.eq_u32(firstAttach >= -3.01f, 1, "no attach beyond range 3", 0);

  {
    const Vec3 origin = {0.0f, 2.0f, -1.0f};
    Vec3 point{};
    uint32_t entity = 7;
    k.eq_u32(hunter.crawlAttach(origin, fwd, 2.0f, &point, &entity, w), 1, "crawl attach on the face", 0);
    k.eq_u32(std::fabs(point.z) < 1e-3f && entity == 0, 1, "crawl attach point and entity", 0);
    k.eq_u32(hunter.crawlAttach(origin, {0.0f, 0.0f, -1.0f}, 2.0f, &point, &entity, w), 0, "crawl attach away", 0);
    k.eq_u32(hunter.validCrawlPoint({0.0f, 2.0f, 0.0f}, {0.0f, 0.0f, -0.5f}, w), 1, "crawl point on the face", 0);
    k.eq_u32(hunter.validCrawlPoint({0.0f, 2.0f, -3.0f}, {0.0f, 0.0f, -0.5f}, w), 0, "crawl point off the face", 0);
  }

  HostWallProbe probe;
  wp::WallBasis b{};
  b.active = true;
  b.up = {0.0f, 1.0f, 0.0f};
  b.rawNormal = {0.0f, 0.0f, -1.0f};
  probe.setWall(b.rawNormal, {}, true);
  uint64_t valid = 0;
  for (int f = 0; f < 10; f++) {
    w.actor = {0.0f, 3.0f + 0.3f * float(f), -0.45f};
    probe.frame(b, 1.0f / 30, w);
    const wp::WallContourProbe& s = probe.state();
    if (!s.valid) continue;
    valid++;
    k.eq_u32(std::fabs(s.point.z) < 1e-3f, 1, "probe wall point on the face", f);
  }
  Vec3 ledge{};
  const bool ledgeOk = probe.ledgePoint(w, &ledge);
  std::printf("probe: %llu of 10 frames valid; ledge point %d at (%.2f, %.2f, %.2f)\n", (unsigned long long)valid,
              ledgeOk, ledge.x, ledge.y, ledge.z);
  k.eq_u32(valid >= 8, 1, "probe valid on the face", 0);
  k.eq_u32(ledgeOk && std::fabs(ledge.z) < 1e-3f, 1, "ledge point on the face", 0);
  return k.report();
}
