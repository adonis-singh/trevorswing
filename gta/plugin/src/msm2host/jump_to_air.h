// HeroStateJumpToAirTarget on the host (msm2/state_jump_to_air_target.h): the jump up to a launched ped that
// HeroStateMeleeSynced's CheckTransitions takes through TM +0x138 when jump is pressed after its clip's
// EnableJumpToAirTargetEvent and the target ped's WAMTarget has bit 3 (the ped's reaction is BotStateKnockUp:
// HostEnemies::BotTargetFlags). The ported driver and processor run on the hero graph's clip of the class; the exits
// are the driver's CheckTransitions over the host's states (KickHost): the clip's window (X: HeroStateMeleeAir with
// the ped as its target), the fall, the landing.
// The host's answers in MSM2's place ([ours]):
//  - BotStateKnockUpCommunicator (0xae3caf0) on the ped: MSM2's bot state keeps its point (+0x6c) and takes the
//    hero's arrival time (0x848f50) to hold the enemy up for him. The host's ped has none: the point is the ped's
//    position raised by 1 m less its bounds centre's height (the arc then ends level with the ped's feet, as the
//    hero's does in dev/jumptoair-1: 4.27 m against the bot's 4.21 m), active while the ped has bit 3; the arrival
//    time and the release (0x848ef0) go nowhere, so the ped falls on the host's knock up arc while MSM2's hangs.
//  - the combat camera's 0x103b120 / 0x103b1a0, HeroJumpToAirTargetEvent 0x6bfa3f0c, the event 0xdefc3ae9, the lock
//    [cache+0x1a8] (0xf272a0 / 0xf26f10), [cache+0x108] +0x80 / +0x84, 0xfb8ca0(actor, 4), 0x115cb90: not hosted.
//  - the target's 0xc22cdf0 component (the point carried by what the enemy stands on): a ped has none.
#pragma once
#include <memory>

#include "kickcheck.h"
#include "melee.h"
#include "msm2/state_jump_to_air_target.h"

namespace msm2host {

struct JumpAirFrame {
    double now;
    float dt;
    Mat4 hero;                               // the actor matrix (feet origin, scale 1)
    uint8_t* mover;                          // MoverStandard image
    HostWam* wam;
    SwingAnim* anim;                         // the hero graph
    MeleeHooks* hooks;                       // HeroState_Move
    msm2::state::JumpMotionConfig motion;    // 0xf3c0d0(actor, 3): the standing jump's (AirTuning::standMotion)
};

class HostJumpToAirTarget {
public:
    HostJumpToAirTarget();
    ~HostJumpToAirTarget();
    // The processor's and the driver's OnEnter. r.target holds the hero's WAM handle of the ped in its low word.
    void begin(const JumpAirFrame& f, const msm2::state::JumpToAirTargetRequest& r);
    // CheckTransitions 0x1241d10; true when a transition was requested through h.
    bool check(const JumpAirFrame& f, const KickCheckFrame& k, KickHost& h);
    // The driver's update 0x1242560 and the processor's message 0x1241650.
    void step(const JumpAirFrame& f);
    // The driver's and the processor's OnExit; nextMeleeAir: the next state is a HeroStateMeleeAir.
    void exit(const JumpAirFrame& f, bool nextMeleeAir);
    void drop();  // a hand-back to GTA mid-state: gone without its OnExit
    bool live() const;
    uint32_t target() const;  // the ped's WAM handle
    const msm2::state::JumpToAirTargetDriver& driver() const;
    float lastRate() const;   // the clip's rate of the last message

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
