// The hero camera ([cache+0x108]) that host traversal states write, for the Linux host tests: at the tuning's start,
// over a world without hits and a zero mover.
#pragma once

#include <vector>

#include "camera.h"
#include "camera_world.h"
#include "msm2/tracker_update.h"

namespace msm2host {

struct NoCameraHits final : CameraQueries {
  bool sweep(const msm2::Vec3&, const msm2::Vec3&, float, msm2::camera::SweepSet,
             std::vector<msm2::camera::CollisionHit>&) override {
    return false;
  }
  bool ray(const msm2::Vec3&, const msm2::Vec3&, msm2::Vec3&) override { return false; }
};

// `hero` is the frame's hero matrix.
struct HeroCamera final : CameraTargetCalls {
  NoCameraHits hits;
  GtaCameraWorld world;
  HostCamera cam;
  msm2::mover::MoverStandard mover{};
  msm2::Mat4 hero{};
  // A hero without traversal tracker state, read by a camera cut's controller update.
  uint8_t tracker[msm2::tracker::kTrackerSize]{};
  const CameraTuning& tuning;
  explicit HeroCamera(const CameraTuning& t)
      : world(t, 0x140000000, hits), cam(GtaCameraWorld::start(t)), tuning(t) {
    CameraHero h;
    h.dt = 1.0 / 60.0;
    h.tracker = tracker;
    world.frame(h, cam);
  }
  msm2::camera::HeroCameraTarget& state() override { return cam.targetState(); }
  void stateChange() override { cam.targetStateChange(mover); }
  void at(const msm2::Vec3& p, uint32_t flags) override {
    world.heroNow(cam, hero, &mover, 0);
    cam.targetAt(0, p, flags, world);
  }
  msm2::Mat4 matrix() override { return cam.target().mat; }
  float height() override { return cam.controller().blend.v[1]; }
  msm2::Vec3 last() override { return cam.targetLastPos(); }
  // A run's start: the hand-over from the camera `gta` (60 deg) onto the hero `actor`, as Ported::placeCamera.
  void place(const msm2::Mat4& gta, const msm2::Mat4& actor, double now) {
    cam = GtaCameraWorld::place(tuning, gta, 60.0f, actor, float(now));
  }
};

}  // namespace msm2host
