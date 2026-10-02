// MSM2 ledge grab on the host, all port code: TransitionLedgeGrab 0x1110150 (HTM +0x2b0, port/state/ledge_grab.cpp,
// docs/re/swing-state-machine.md "TransitionLedgeGrab") over the hero's LedgePathHunter list 1 on the LS LedgePaths
// (HostContourWorld: hits, ledge refs, walkers, path flags) and World::sweep for the clearance capsules. A grab that
// passes builds the HeroStateScaledAnimToLedge (or Jump variant) request with LedgeGrabRequestData.
// Configs come from a snapshot of MSM2 recordings (tools/ledgegrab_tuning.py).
// Not MSM2 here: LS has no NoTraversalVolume, the hero never stands on a LedgePath (0xfa9840 false), and there are
// no character volumes for the hang test 0x10ba5a0 (CVCGatherer cylinders of other characters; STAND-IN: GTA peds
// would be the honest answer).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/state.h"
#include "msm2/state_ledge_grab.h"
#include "msm2/state_wall_attach_jump.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class HostTmInput;

// tools/ledgegrab_tuning.py snapshot (.tslg).
struct LedgeGrabTuning {
    msm2::state::LedgeGrabConfig cfg;  // HeroTraversalConfig +0x38
    float g181c, g7a90;                // f32 .data 0x99c181c, 0x99e7a90
    bool f1c0;                         // [cache+0x1c0] != null
    uint32_t typeId;                   // u32 .data 0xb238e5c
    msm2::state::JumpMotionConfig ledgeJump;  // 0xf3c0d0(actor, 7), solved from the recorded 0xf3ba60 results
};
std::unique_ptr<LedgeGrabTuning> loadLedgeGrabTuning(const std::string& path);

// What TransitionLedgeGrab reads from the hero this frame.
struct LedgeGrabFrame {
    msm2::state::TransitionManager* tm;  // +0x6e0..+0x802 inputs, +0x7fe the NoTraversalVolume cache
    const uint8_t* mover;                // MoverStandard image: +0x70 height, +0x78 radius, +0x380 ground, +0x45f
    const msm2::ledge::Hunter* hunter;   // [cache+0x270], after this frame's hunter update
    HostTmInput* input;                  // HeroButtonCache [TM+0x60]
    World* world;
};

// The mount 0x1113130 (TM +0x300), which TransitionLedgeGrab calls for ledges at hand height.
class LedgeMount {
public:
    virtual ~LedgeMount() = default;
    virtual bool mount(const msm2::state::LedgeMountData& d) = 0;
};

// TransitionWallRunLedge (TM +0x610), which TransitionLedgeGrab calls for paths with flag 9.
class LedgeWallRun {
public:
    virtual ~LedgeWallRun() = default;
    virtual bool wallRunLedge(const msm2::ledge::Entry& e, float radius, float height, bool b4) = 0;
};

class HostLedgeGrab {
public:
    // moverHeight: MoverStandard +0x70 for the contour world (TransitionLedgeGrab reads the frame's mover).
    HostLedgeGrab(const LedgeGrabTuning& tuning, tslp::LedgeWorld& ledges, float moverHeight);
    ~HostLedgeGrab();
    // TransitionLedgeGrab(tm, flags, actor); true when it requested the scaled ledge state (request()), mounted or
    // requested the wall run.
    bool transition(uint32_t flags, const LedgeGrabFrame& f, LedgeMount& mount, LedgeWallRun& wallRun);
    // The last request: the Jump variant's 0x70 bytes, or the Local data's 0x6c.
    const msm2::state::ScaledLedgeJumpData& request() const;
    bool jump() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
