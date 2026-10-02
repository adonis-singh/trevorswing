// MSM2 free-run mount on the host, all port code (port/state/mount.cpp, docs/re/abilities/free-run.md):
// TransitionFreeRun 0x1112f90 (HTM +0x308), the mount 0x1113130 (HTM +0x300, which TransitionLedgeGrab also
// calls: HostLedgeGrab's LedgeMount) and the free-run launch 0x1114e70 (HTM +0x348) over HostFreeRun's getters,
// the jump button on HostTmInput, a kSprint history for the sprint test 0x29decf0 and the hero's DropoffHunter.
// The SprintMount / SprintMountToVault requests go to the caller's state machine through MountHost.
// Not MSM2 here: LS has no markup components (0xb1f0c00), so the markup paths (anims, shapes, facing) are not
// reached and their world calls throw; the host has no synced state machine, so the button is always consumed
// (SSM +0xe38 clear).
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>

#include "freerun.h"
#include "ledgegrab.h"
#include "msm2/animgraph.h"
#include "msm2/dropoff.h"
#include "msm2/input.h"
#include "msm2/state_mount.h"

namespace msm2host {

class HostTmInput;

// The caller's side: the state requests and the hero graph's vault variant lists.
class MountHost {
public:
    virtual ~MountHost() = default;
    virtual bool requestVault(const msm2::state::VaultRequest& r) = 0;              // [tm+0x50] vf+0x50(0xb24a4e0)
    virtual bool requestSprintMount(const msm2::state::SprintMountRequest& r) = 0;  // [tm+0x50] vf+0x50(0xb24a1f0)
    // 0x32574a0(actor, anim, out, 0x14): out[i] set when the anim has a variant tagged kIndex 0x6db5aa73 =
    // [[0xa885c28]+0x20][0x22 + i]; returns the number set.
    virtual int vaultVariants(uint32_t anim, uint8_t out[0x14]) = 0;
};

// 0x32574a0 on the hero graph: out[i] = the anim has tag 0x6db5aa73 = animVars[i] (TSTUNE animVars, the table
// [[0xa885c28]+0x20] from index 0x22); returns the number set.
int VaultVariants(const msm2::animgraph::Graph& g, const uint32_t (&animVars)[64], uint32_t anim, uint8_t out[0x14]);

// What the mount reads from the hero this frame.
struct MountFrame {
    msm2::state::MountInput in;  // TM +0x700 / +0x710 / +0x7c0 / +0x7c4 / +0x7d4 / +0x7e8 / +0x7ff / +0x802 / +0xa0,
                                 // clock (cfg28: HostMount)
    HostTmInput* input;          // HeroButtonCache [TM+0x60]
    uint32_t* rng;               // the game-wide xorshift128 state (.data 0xc149df8)
    msm2::Mat4 hero;             // [[tm+0x10]]: hero world matrix (feet origin)
    // The model locators 0x6c8e2082 (on LF_foot) and 0x96811de1 (on RT_foot) of the hero's pose, model space.
    msm2::Vec3 footL, footR;
    const msm2::dropoff::DropoffHunter* dropoff;  // the hero's DropoffHunter after this frame's collect
    float* a98;                  // TM +0xa98
};

class HostMount final : public LedgeMount {
public:
    HostMount(HostFreeRun& freeRun, MountHost& host);
    // Once per frame after HostTmInput::frame and HostFreeRun::frame, before the transitions; inputDt as
    // HostTmInput::frame's.
    void frame(const MountFrame& f, double inputDt);
    // 0x1112f90(tm, a, dir, maxAngle, b, apex).
    bool transitionFreeRun(bool a, const msm2::Vec3* dir, float maxAngle, bool b, bool apex);
    // 0x1113130(tm, &d, a, b, alt).
    bool mount(const msm2::state::MountTarget& d, bool a, bool b, bool alt);
    // TransitionLedgeGrab's call (tm, &data, 0, 0, 0).
    bool mount(const msm2::state::LedgeMountData& d) override;
    // The free-run launch 0x1114e70(tm, forced, trackerForced, needFlagB, timed, ledge, withFlag42); LS ledges have
    // no markup component, so the ledge's markup is always null.
    bool freeRunLaunch(bool forced, bool trackerForced, bool needFlagB, bool timed, bool withFlag42);

private:
    struct World;
    HostFreeRun& freeRun_;
    MountHost& host_;
    MountFrame f_{};
    msm2::state::MountState state_;
    msm2::input::Track sprint_;
};

}  // namespace msm2host
