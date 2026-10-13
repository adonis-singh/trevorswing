// The swing kick's CheckTransitions on the host: HeroStateMeleeTweakSyncLocal vf12, the melee driver's 0x1249e80
// (port/state/melee_land.cpp), with TweakSyncLocal vf27 0x125c110 (TM +0xd0 TransitionDodgeToWall, TM +0x668
// TransitionWallGrasp) and the anim transition window it ends in: 0x11a0420 on the ground, 0x119fb80 in the air
// (docs/re/abilities/swing-kick.md "Landing"). MSM2 runs it every kick frame before the processor's step vf30.
// The driver's words are the no-target swing kick's: TweakSyncLocal's reset vf10 0x125c0b0 and OnEnter vf11 0x125c0c0
// with vf19 0x124a6f0 / vf22 0x125c250 over the SwingKick move (spiderman_default.wam.nodegraph: HeroStateType
// WAMHeroStateType_TweakSync with SpeedControls only, so UseLandingState and the base flags +0x2b / +0x2f unset; move
// +0xd0 0x20800, so no web handle +0x184 (bit 10) and +0x188 0 (bit 8); no outro driver). The WAM attack picker is the
// hero's (HostWam), whose move +0x68 is the kick's; the windows run the combat query 0xfc7740 and TM +0x168 on its
// buffer (MeleeGroundWindow / MeleeAirWindow, shared with HeroStateMeleeAirLocal's CheckTransitions in the air driver)
// and TM +0xc8 after a combat hit (KickHost::airRoll). The AnimImpactEventManager is HostWam's.
// Not hosted, named: HitPause (+0x60 0: nothing hit), the slow-motion controller [cache+0xb0] channel 4 (0x10b7f30:
// none started without a hit), CustomJumpAnim 0xb1f3fb0 (absent: jump type 0, HeroStateBaseLocal vf16 0x119f390; flags
// 0xa0, vf17 0x119f3a0). The graph tag kCombatLocation (0x3b8958d4, which the air window's fall tests against
// kCombatLocationGround) is not recorded during kicks: the check throws where the fall's outcome depends on it
// (TransitionFall forced or not within 0.07 m of the ground).
#pragma once
#include <cstdint>

#include "msm2/abilities_swing_kick.h"
#include "msm2/animgraph.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_melee_land.h"
#include "msm2/state_run.h"
#include "msm2/wam_picker.h"
#include "traversal.h"
#include "wam.h"

namespace msm2host {

// What the check reads of the kick and the hero this frame.
struct KickCheckFrame {
    float clipTime, clipRate, clipDuration;  // the kick clip on layer 0 (HostSwingKick)
    float moverF6dc;                         // MoverStandard +0x6dc
    Vec3 moverVel;                           // MoverStandard vf16(out, 1)
    Mat4 hero;                               // the actor transform (scale +0x78 1)
    uint32_t tm7c4;                          // TM +0x7c4
    // The hero graph, whose kCombatLocation tag the air window's fall reads (HostMeleeSynced's OnEnter sets it); null
    // for the kick, whose frames never recorded it.
    const msm2::animgraph::Graph* graph = nullptr;
};

// The TM transitions the check takes; each records its request for after the kick's OnExit (Ported).
class KickHost {
public:
    virtual ~KickHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    virtual bool jumpPressed(float window) = 0;  // HeroButtonCache_Pressed([cache+0x68], 0xd69724b0, window, 0, 0)
    virtual bool actionHeld(uint32_t action) = 0;  // [[tm+0x48]+0x50] 0x29e1050 / 0x29de910
    virtual uint8_t aimType() = 0;                 // [cache+0x128] +0x68 (0x11a0420's Alerted)
    virtual void tmStamp() = 0;                    // 0x113df70: tm +0xb60
    virtual bool dodgeToWall() = 0;                // TM +0xd0 TransitionDodgeToWall 0x11050c0
    virtual bool wallGrasp(float a, bool p3, float p4, uint8_t p5) = 0;  // TM +0x668 TransitionWallGrasp 0x112c300
    // TM +0xb0 TransitionFall(&vel, force, req): requested when forced or the mover more than 0.07 s above ground.
    virtual bool fall(const Vec3& vel, bool force, const msm2::state::FallRequest* req) = 0;
    virtual bool idle(const msm2::state::TransitionIdleArgs& a) = 0;  // TM +0x68
    virtual bool run(int32_t mode, bool a4) = 0;                      // TM +0x70 TransitionRun(mode, 0, a4, ...)
    virtual bool groundJump(uint8_t type, uint32_t flags, float window) = 0;  // TM +0x2a8
    virtual bool groundWebZip() = 0;                                   // TM +0x3e0(0x22, 0, 0)
    virtual bool weaponFire() = 0;                                     // TM +0x688(0, 0, 0) 0x112d0b0
    virtual bool groundPerch() = 0;                                    // TM +0x6d0(0)
    virtual bool aimIdle(uint32_t anim) = 0;                           // TM +0x298(anim, 0)
    virtual bool airMelee() = 0;                                       // TM +0x170(0.2) 0x1108b50
    // TM +0xc8 0x11048d0(window, 0, flags) from a melee window after a combat hit (the dodge button): in the air an air
    // dodge, on the ground the roll or the dodge to a wall.
    virtual bool airRoll(float window, uint32_t flags) = 0;
    virtual bool groundRoll(float window, uint32_t flags) = 0;
    // TM +0x168 0x1108c30 on the combat query's buffer (the windows' 0xfc7740 hit).
    virtual bool melee(const msm2::state::WamAttack& q) = 0;
    virtual HostWam& wam() = 0;                                        // the hero's WAM components
    // UseLandingState (HeroStateType +0x2c, HostMeleeSynced): the landing's reads and requests.
    virtual float stickMag() = 0;                                      // 0x1136cb0: TM +0x7d4
    virtual uint8_t tmStance() = 0;                                    // 0x1138820: TM +0x800 bit 0
    virtual bool meleeLand(const msm2::state::MeleeLandData& d) = 0;   // HeroStateMeleeLand 0xb23b6c0
    virtual bool meleeLandIdle(const msm2::state::MeleeLandIdleData& d) = 0;  // HeroStateMeleeLandIdle 0xb23b7c0
    virtual bool airWebZip(uint32_t f04) = 0;                          // TM +0x3e0(0x20, f04, 0)
    virtual bool airPerch() = 0;                                       // TM +0x6d0(0)
    virtual bool airJump(float window, const msm2::state::SwingJumpData& d) = 0;  // TM +0xe0(window, .., 0x800, &d)
    virtual bool airSwing(const msm2::state::SwingRequest& r) = 0;     // TM +0x3b8 TransitionSwing(&r)
    // TM +0x138 0x1107fd0(target, 1, anim): HeroStateJumpToAirTarget on the melee driver's target (its WAM handle).
    virtual bool jumpToAirTarget(uint32_t target, uint32_t anim) = 0;
};

// The anim transition windows of a melee driver over the host's states: 0x11a0420 (ground) and 0x119fb80 (air). The
// kick's TweakSyncLocal and HeroStateMeleeAirLocal answer the same: vf16 0x119f390 jump type 0, vf17 0x119f3a0 flags
// 0xa0, 0x124bba0 a melee driver. f's clip is the driver's layer-0 clip.
bool MeleeGroundWindow(const KickCheckFrame& f, KickHost& h, const msm2::state::TransitionWindow& w, uint32_t mask,
                       const msm2::state::AnimTransitionRequest* q);
// 0x11a0420 for a driver that is no melee driver (0x124bba0 false: HeroStateStationaryFireLocal), same vf16 / vf17.
bool DriverGroundWindow(const KickCheckFrame& f, KickHost& h, const msm2::state::TransitionWindow& w, uint32_t mask,
                        const msm2::state::AnimTransitionRequest* q);
bool MeleeAirWindow(const KickCheckFrame& f, KickHost& h, const msm2::state::TransitionWindow& w, uint32_t mask,
                    const msm2::state::AnimTransitionRequest* q);

class HostKickCheck {
public:
    // The driver's words at the kick's entry: vf10's f170 (the actor transform +0x34) and vf11 0x1249bb0's move (data
    // +0x2f) with its first min(count, 2) targets (move +0x60 / +0x68).
    void enter(const Mat4& hero, uint32_t move, const uint32_t* targets, int32_t count);
    // 0x1249e80 on the kick state's window and words: true when a transition was requested.
    bool check(const KickCheckFrame& f, msm2::swingkick::TweakSync& s, uint32_t moveFlags, KickHost& h);

private:
    msm2::state::MeleeDriver d_{};
};

}  // namespace msm2host
