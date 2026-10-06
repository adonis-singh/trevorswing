// Landing predictor (port/predict, PredictTrajectory 0x1455380) on the GTA host: its sweeps and rays over
// World::sweep / World::ray, evaluated when issued and read back by the next prediction through MSM2-layout handles
// (generation << 16 | slot, slot < 0x1000). Contract: docs/re/landing-predictor.md. MSM2 space; call inside
// GameMxcsr.
#pragma once
#include <cstdint>

#include "msm2/landing_predictor.h"
#include "msm2/state_fall_proc.h"
#include "traversal.h"

namespace msm2host {

class HostPredict final : public msm2::predict::PredictEnv {
public:
    // 0x1456130(block, full); HeroStateJump OnEnter resets with full = 1.
    void reset(bool full) { msm2::predict::ResetTrajectory(r_, full); }
    // One PredictTrajectory call. HeroStateJump batch A passes (hero pos + 0.05 up, proc +0x40c velocity without its
    // ground-normal part, -proc +0x3b8, remaining clip time or 1e30, radius 0.3, no up, offset 0, flags 1). `mover`
    // is the host's MoverStandard image (+0x380, +0x394, +0x45f, +0x460 are read).
    bool predict(World& world, const uint8_t* mover, const msm2::predict::PredictArgs& a);
    // The same on a caller's result block (HeroStateRoll's processor +0x110), which keeps its own pending handles.
    bool predict(World& world, const uint8_t* mover, msm2::predict::TrajectoryResult& r,
                 const msm2::predict::PredictArgs& a);
    const msm2::predict::TrajectoryResult& result() const { return r_; }
    // Processor vf15 0x12dc5e0 from the driver's displacement message 0xcb86ef8f: +0x40c = disp / dt, +0x3dc = disp.y /
    // dt - dt * +0x3b8 * 0.5, dt = (float)frameDt * +0x18.
    static void velocity(msm2::state::FallProc& proc, const Vec3& disp, double frameDt);
    // One air frame of a HeroStateJump processor image other than Fall's (fallproc.h runs that one's batch A whole):
    // velocity(), then batch A 0x12df410's prediction from the feet + 0.05 up with +0x40c (its part along mover +0x3f4
    // removed while mover +0x45d), accel -+0x3b8, radius 0.3, flags 1, copied to +0x108 (timeToLand +0x3a4 is what
    // vf28 0x12dce10 returns). STAND-IN: maxTime 1e30, as MSM2 without a layer-0 entity.
    void air(World& world, const uint8_t* mover, msm2::state::FallProc& proc, const Vec3& feet, const Vec3& disp,
             double frameDt);

    const msm2::predict::MoverClamp* Clamp() override { return &clamp_; }
    const msm2::predict::Hit* Result(uint32_t handle) override;
    const msm2::predict::Hit* RayNow(const Vec3& from, const Vec3& to, uint32_t profile) override;
    bool CastsAllowed() override { return true; }
    uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t profile) override;
    uint32_t Ray(const Vec3& from, const Vec3& to, uint32_t profile) override;

private:
    bool cast(const Vec3& a, const Vec3& b, float radius, bool now, uint32_t profile, msm2::predict::Hit& out);
    uint32_t store(bool hit, const msm2::predict::Hit& h);
    static constexpr uint32_t kSlots = 0x1000;
    World* world_ = nullptr;
    msm2::predict::TrajectoryResult r_{};
    msm2::predict::MoverClamp clamp_{};
    msm2::predict::Hit now_{};
    uint32_t next_ = 0;
    uint16_t gen_[kSlots] = {};
    bool hit_[kSlots] = {};
    msm2::predict::Hit hits_[kSlots] = {};
};

}  // namespace msm2host
