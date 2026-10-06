// MSM2 HeroStateLedgeVault on the host, all port code (port/state/ledge_vault.cpp, docs/re/swing-state-machine.md
// "LedgeVault"): ScaledAnimToLedge's exit up onto a low ledge. The processor plays the vault clip on the hero graph
// and bends its vertical root motion to the vault height; the driver leaves at the clip's exit event.
// Frame order as HostScaledLedge:
//   entry frame:  enter() = driver OnEnter 0x121a030, processor OnEnter 0x1219650; motion()
//   later frames: check() = CheckTransitions 0x121a080 (an exit runs both OnExits), else motion()
// motion() = driver batch A 0x121a270, processor batch 0x12198d0, driver batch B 0x121a360.
// LS ledges are static LedgePaths, so the LedgePath base updates keep the ledge ref. Not MSM2 here: no Hero::Attitude
// (the idle exit's 0xf09eb0 is not called) and no listener of the state's messages.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <memory>

#include "msm2/state_ledge_vault.h"
#include "scaledledge.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2host {

class SwingAnim;

// The driver's exits in CheckTransitions order; true when the host took it.
class LedgeVaultExits {
public:
    virtual ~LedgeVaultExits() = default;
    virtual bool groundJump() = 0;  // TM +0x2a8 TransitionGroundJump 0x110f620(0, 0, 0, 0, 0.2)
    virtual bool run() = 0;         // TM +0x70 HeroStateRun 0x1103340
    virtual bool idle() = 0;        // TM +0x68 HeroStateIdle 0x1103080
};

// The HeroCameraManager writes of the driver.
class LedgeVaultCamera {
public:
    virtual ~LedgeVaultCamera() = default;
    virtual void enter() = 0;  // cam +0xd0 |= 0xa0, +0x80 = 1, +0x84 = 2
    virtual void exit() = 0;   // cam +0xd0 &= 0x5f
};

class HostLedgeVault {
public:
    HostLedgeVault(tslp::LedgeWorld& ledges, SwingAnim& anim);
    ~HostLedgeVault();

    // tracker, now: the HeroTraversalTracker whose standing ledge the processor OnEnter sets, at game time now.
    void enter(const msm2::state::LedgeVaultData& d, LedgeVaultCamera& cam, msm2::tracker::Tracker& tracker, double now);
    bool check(LedgeVaultExits& exits, LedgeVaultCamera& cam);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(LedgeVaultExits& exits, LedgeVaultCamera& cam);
    // hero: the hero world matrix (feet origin) of this frame; mover: the MoverStandard image (+0x77c).
    HostScaledLedge::Motion motion(float dt, const Mat4& hero, uint8_t* mover);

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
