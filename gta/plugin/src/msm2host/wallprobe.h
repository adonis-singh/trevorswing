// WallContourProbe and WallHunter (port/wallprobe) on the GTA host: msm2::wallprobe::World over World::ray and
// World::sweep, and both components in MSM2's frame order. Contract: docs/re/wall-probe.md. Everything is MSM2
// space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <memory>

#include "msm2/wallhunter.h"
#include "msm2/wallprobe.h"
#include "msm2/wallprobe_contour.h"
#include "traversal.h"

namespace msm2host {

// Hit flags of GTA hits. MSM2 building walls report 0x6bf (bit 7 wall-runnable, bit 9 crawlable; most frequent
// value on walls in the recorded test set), vehicle boxes get 0x43f (neither).
constexpr uint32_t kMapHitFlags = 0x6bf, kVehicleHitFlags = 0x43f;
// HunterInput::shapeConfig: hero config record 6 +8 in every recorded frame (dev/wallprobe-3).
constexpr float kCrawlShapeRadius = 0.3f;

// The engine side of both components. Rays, sweeps and capsules are evaluated at issue time (nearest hit only),
// so every request is finished when collected. Handles follow MSM2's layout (generation << 16 | slot, slot <
// 0x1000); kNoProbe, handle 0 and handles of reused slots are not live. A result stays valid until its slot is
// reused. Hit entity handles are GTA entity handles with generation byte 1.
class WallProbeWorld final : public msm2::wallprobe::World {
public:
    msm2host::World* world = nullptr;
    Vec3 actor{};         // hero position this frame (Driver_ActorPosition)
    float radius = 0.4f;  // MoverStandard +0x78: 0.4 in the recordings (0.025 in a crouched state)
    // The wall run lane direction 0x1423c00(out, actor, &normal, angle, 0, 0) = msm2::wallrun::Lane(normal, angle,
    // 0, wall run world); only the active wall probe asks for it.
    std::function<Vec3(const Vec3& normal, float angle)> laneDir;

    Vec3 actorPosition() override { return actor; }
    const uint8_t* heroConfig() override;
    uint32_t ray(const Vec3& from, const Vec3& to, const msm2::wallprobe::Filter& f, uint8_t arg) override;
    uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const msm2::wallprobe::Filter& f) override;
    // Spheres at a, the middle and b, each swept by `move`; the nearest hit.
    uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move,
                     const msm2::wallprobe::Filter& f) override;
    msm2::wallprobe::HitList* result(uint32_t& h) override;
    uint32_t entity(uint32_t handle) override { return handle & 0xffffff; }
    Vec3 lane(const Vec3& normal, float angle) override { return laneDir(normal, angle); }
    bool live(uint32_t h) override;
    msm2::wallprobe::HitList* sweepNow(const Vec3& from, const Vec3& to, float radius,
                                       const msm2::wallprobe::Filter& f) override;
    float moverRadius() override { return radius; }
    // GTA has no MSM2 platforms: the hero's platform handle is 0 and never resolves.
    Vec3 platformPoint(uint32_t, const Vec3& p) override { return p; }
    uint32_t entityKey(uint32_t handle) override { return handle & 0xffffff; }
    // The contour searches find LS LedgePaths, whose platform handle (LedgePath +0x1c) is 0 and never resolves.
    bool contourPlatform(uint32_t handle) override {
        if (handle) std::abort();
        return false;
    }
    // One clearance shape (handle 0x01000001): a cylinder of radius scale.x about the placement's row 1, from its
    // position to scale.y along row 1. The cast is line probes inside it (axis, 4 rim lines along the axis, 2
    // diameters at mid height); any hit is a hit.
    uint32_t createShape(const Vec3& scale) override;
    bool shapeLive(uint32_t shape) override { return shape == kShape && hasShape_; }
    uint32_t shapeCast(uint32_t shape, const Mat4& xf, const msm2::wallprobe::Filter& f) override;
    // GTA has no ledge path crawl cylinders.
    void crawlCylinders(const Vec3&, std::vector<msm2::wallprobe::CrawlCylinder>&) override {}

private:
    static constexpr uint32_t kShape = 0x01000001;
    bool hasShape_ = false;
    Vec3 shapeScale_{};
    struct Test {
        bool hit;
        msm2::wallprobe::Hit h;
        msm2::wallprobe::HitList l;
    };
    void cast(Test& t, const Vec3& from, const Vec3& to, float radius);
    uint32_t store(const Test& t);
    static constexpr uint32_t kSlots = 0x1000, kNow = 8;
    uint32_t next_ = 0, nextNow_ = 0;
    uint16_t gen_[kSlots] = {};
    Test test_[kSlots] = {};
    Test now_[kNow] = {};
};

// WallContourProbe at [cache+0x290]: what the wall run states read (point, records, ranges, clearance).
class HostWallProbe {
public:
    HostWallProbe();
    // vf0 0xf4f3f0: call when the hero enters the host.
    void reset();
    // 0xf53560 on the hero's entry into a wall state from outside them (HeroMacroState bit 2).
    void macroEnter();
    // One MSM2 frame: clearance + collect while active, then the wall state and the issue.
    void frame(const msm2::wallprobe::WallBasis& b, float dt, WallProbeWorld& w);
    // Phase 5 0xf4f4f0 after frame(): the three ledge contour searches (0xf55ff0) while active.
    void contours(WallProbeWorld& w, msm2::wallprobe::ContourWorld& c);
    // Wall run OnEnter 0xf55f30.
    void setWall(const Vec3& normal, const Vec3& offset, bool timed);
    // Wall run CheckTransitions 0xf4fd90.
    void collect(WallProbeWorld& w);
    // TryWallCrawlTransition 0xf509c0.
    bool ledgePoint(WallProbeWorld& w, Vec3* out);
    // TransitionWallRunLeap's target 0xf50c70.
    bool leapTarget(WallProbeWorld& w, Vec3* point, Vec3* normal, uint32_t* entity);
    const msm2::wallprobe::WallContourProbe& state() const { return *p_; }

private:
    std::unique_ptr<msm2::wallprobe::WallContourProbe> p_;
};

// WallHunter at [cache+0x288]: the wall run and wall crawl entry tests.
class HostWallHunter {
public:
    HostWallHunter();
    // Constructor 0xf5d640 and vf0 0xf5d140: call when the hero enters the host.
    void reset();
    // Batch A 0xf64410 (collects what the last issue asked, input update), then batch B 0xf5d3c0 (issue), as
    // MSM2 runs them each frame.
    void frame(const msm2::wallprobe::HunterInput& in, const msm2::wallprobe::HunterPose& pose, WallProbeWorld& w);
    // ImmediateWallRunAttachTest 0xf60490.
    bool attach(const Vec3& dir, const Vec3& vel, float range, bool force, msm2::wallprobe::AttachHit* out,
                WallProbeWorld& w);
    // 0xf5f140 / 0xf5f170.
    bool dir(Vec3* out) const { return msm2::wallprobe::hunter_dir(*h_, *out); }
    bool dir2(Vec3* out) const { return msm2::wallprobe::hunter_dir2(*h_, *out); }
    // 0xf5f1a0.
    float clearance(const Vec3& dir) const { return msm2::wallprobe::hunter_clearance(*h_, dir); }
    // ImmediateWallCrawlAttachTest 0xf60c40 / ValidatePointForWallCrawl 0xf64b70.
    bool crawlAttach(const Vec3& origin, const Vec3& dir, float range, Vec3* point, uint32_t* entity,
                     WallProbeWorld& w);
    bool validCrawlPoint(const Vec3& pos, const Vec3& off, WallProbeWorld& w);
    // Wall crawl surface test 0xf5fd80 (the crawl air entry 0x112bed0 calls it with needShape 1, range 2).
    bool crawlSurface(const Vec3& actorUp, uint8_t moveMode, bool needShape, float range,
                      msm2::wallprobe::AttachHit* out, WallProbeWorld& w) {
        return msm2::wallprobe::crawl_surface_test(*h_, w, *out, actorUp, moveMode, needShape, range);
    }
    void setWanted(const Vec3& v) { h_->wantedOverride = v; }  // 0xf640c0; 0xf5dfe0 stores zero
    const msm2::wallprobe::WallHunter& state() const { return *h_; }

private:
    std::unique_ptr<msm2::wallprobe::WallHunter> h_;
};

}  // namespace msm2host
