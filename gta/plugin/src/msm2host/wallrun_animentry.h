// MSM2 HeroStateWallRunAnimEntry on the host (msm2/wallrun_animentry.h, port/wallrun/animentry.cpp): the climb from
// the top of a ToLedge onto the wall its rays found above the overhang, back into the wall run. HostWallRun runs it
// as one of its wall states:
//   entry:  check() [ToLedge CheckTransitions 0x1432800 -> request() (ctor 0x140ee00, 0x14140a0, clip 0x2b2ad57),
//           ToLedge's OnExits, enter(): driver OnEnter 0x140f740, processor OnEnter 0x140e870] -> motion() -> batch()
//   state:  check() [driver CheckTransitions 0x140f960; true: back into the wall run (vf22 0x1414610) or Fall, both
//           OnExits ran] -> motion() [processor batch 1 0x140ed20: the step to the wall point]
//           -> batch() [driver batch 1 0x140fd90, processor batch 2 0x140ed90, driver batch 2 0x1410030, the event
//           0x1410100; their order is not measured]
// The clip, its events, times and root motion are the hero graph's (SwingAnim). The host's walls are not entities,
// so entity space is world space and the wall frames are the identity. Not MSM2 here (each marked STAND-IN in
// wallrun_animentry.cpp): the HeroMoverManager feet and the MSM2 mover attach. MSM2 space; call inside
// GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallrun_animentry.h"
#include "msm2/wallrun_reentry.h"
#include "wallrun.h"
#include "wallrun_animto.h"

namespace msm2host {

class SwingAnim;

class HostWallRunAnimEntry {
public:
    HostWallRunAnimEntry(SwingAnim& anim, const WallRunTuning& tuning);
    ~HostWallRunAnimEntry();
    void reset();
    // ToLedge's request (point and normal in the wall entity's frame, world here). true: the state was requested;
    // enter() runs its OnEnters after ToLedge's OnExits.
    bool request(const Vec3& point, const Vec3& normal, uint32_t handle);
    bool requested() const;
    void enter(WallRunAnimToHost& h);
    // CheckTransitions 0x140f960. true: left (both OnExits ran); the re-entry went through h.RequestWallRun.
    bool check(const msm2::wallrun::WallRunReentryTm& tm, WallRunAnimToHost& h);
    // The state's OnExits (a hit reaction taken before its CheckTransitions).
    void leave(WallRunAnimToHost& h);
    // Processor batch 1: the step (MoverMove).
    void motion(WallRunAnimToHost& h);
    // The driver's batch 1, both frames batches and the camera event.
    void batch(WallRunAnimToHost& h);
    // 0xf56fe0's read: vf20, then the processor's normal (+0x1bc).
    Vec3 probeNormal(WallRunAnimToHost& h);
    bool active() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
