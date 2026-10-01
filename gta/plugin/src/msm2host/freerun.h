// MSM2 HeroFreeRunTargeting on the host (all port code in port/freerun, docs/re/abilities/free-run.md): one frame
// runs the four batch phases inputs 0x109c800, search 0x109c4f0, sweeps 0x109c570 and results 0x109c640 over the
// LS LedgePaths (LedgePathHunter list 8, the paths through FreeRunPaths) and World::sweep / World::ray. Its getters
// answer TransitionFreeRun 0x1112f90, the mount 0x1113130 and the free-run launch +0x348.
// Collision queries resolve at issue time over World; the results phase reads them in the same frame.
// Configs come from a snapshot of MSM2 recordings (tools/freerun_tuning.py).
// Not MSM2 here: LS has no markup components (0xb1f0c00), FreeRunConfigOverrideVolumes or animated LedgePath joints,
// the hero never stands on a LedgePath (perched stays 0) and nothing sets a directed target (+0x6308 / +0x630c);
// the world calls only those would reach throw.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "msm2/freerun.h"
#include "msm2/launch_tm.h"
#include "msm2/ledge.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

// tools/freerun_tuning.py snapshot (.tsfr): 0x10a06c0's blocks of HeroTraversalConfig.
struct FreeRunTuning {
    msm2::freerun::FreeRunConfig out;  // +0x30
    msm2::freerun::FreeRunConfig in;   // +0x158, while indoor
};
std::unique_ptr<FreeRunTuning> loadFreeRunTuning(const std::string& path);

// The LedgePaths as the free run sees them. A path's entity handle is also the handle of its LedgePath component
// and its link id; the entity is its own transform owner.
class FreeRunPaths : public msm2::ledge::RefLookup {
public:
    virtual ~FreeRunPaths() = default;
    // The curve transform and LedgePath component of the path the handle names; null when it names none.
    virtual const msm2::ledge::CurveXform* path(uint64_t handle, const msm2::launch::LedgePathComponent** comp) = 0;
};

// The LS LedgePaths: tslp::LedgeWorld (entity handle = path index + 1) and HostPerch's components.
class TslpFreeRunPaths final : public FreeRunPaths {
public:
    TslpFreeRunPaths(tslp::LedgeWorld& paths, const msm2::launch::LedgePathComponent* comps);
    const msm2::ledge::CurveXform* path(uint64_t handle, const msm2::launch::LedgePathComponent** comp) override;
    const msm2::ledge::CurveXform* resolve(uint64_t handle, Vec3* jointOffset) override;

private:
    tslp::LedgeWorld& paths_;
    const msm2::launch::LedgePathComponent* comps_;
};

// What the inputs and results phases read from the hero this frame.
struct FreeRunFrame {
    Mat4 hero;                                  // [[c+0x10]]: the actor transform
    msm2::Mat3 camera;                          // [cache+0x108] vf+0x78: camera basis rows
    Vec3 vel;                                   // [cache+0xf8] vf+0x80(1): mover velocity
    uint32_t tm7c4;                             // [cache+0xb8] +0x7c4
    Vec3 stick;                                 // StickWorldDirection 0x144e060 with freerun::kStickArgs
    float stickMag;
    std::span<const msm2::ledge::Entry> paths;  // LedgePathHunter list 8 after this frame's hunter update
    bool nearDropoff;                           // 0xf0c150(actor, 7, 5): abilities::WingsDropoffNear
    bool indoor;                                // 0x14543b0(actor)
    uint32_t frame;                             // frame counter 0xc10e6f4
};

class HostFreeRun {
public:
    explicit HostFreeRun(const std::string& tuningPath);
    ~HostFreeRun();
    // A fresh component: zero, enabled (compFlags 1), every collision handle 0xffff.
    void reset();
    void frame(const FreeRunFrame& f, FreeRunPaths& paths, World& w);
    // The getters (each runs Results 0x109ff00 first, which after frame() reads nothing): 0x10a0920, 0x10a1260,
    // 0x10a0730, 0x10a11c0.
    msm2::freerun::FitTarget* firstTarget(bool withFlag42, bool checkDismount);
    msm2::freerun::FitTarget* firstStepTarget(bool withFlag42);
    msm2::freerun::FitTarget* stepUpTarget();
    msm2::freerun::FitTarget* runLaunchTarget();
    msm2::freerun::FreeRunTargeting& state();
    const FreeRunTuning& tuning() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
