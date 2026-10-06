// MSM2 swing kick on the host: HeroStateMeleeTweakSync's motion (port/abilities/swing_kick.cpp, docs/re/abilities/
// swing-kick.md) for the no-target kick (target mode 2: hero position plus the heading, the stick direction at the
// start, or the hero's forward with the stick centred), the kick every recorded no-target kick plays. Frame order (dev/swingkick-3/4):
//   kick frame:   begin() [melee OnEnter fields, vf27 0x1257030 at clip time 0], then step()
//   later frames: exit() when the kick's CheckTransitions (HostKickCheck, kickcheck.h) took a transition, else step()
// step() advances the clip clock by dt * the playback rate the previous step set (MSM2's anim update runs between
// the states' steps), then runs vf30 0x1257310. exit() runs vf13 0x1256430.
// The clip is aggro_melee_swingkick_far_spiderman (2.0 s): clip time, root deltas between two clip times (linear
// between the root track's frames), the root pose (root delta over the last clock advance), the root motion (that
// delta in the hero's basis) and the kick locator (the clip's 'sync' joint at max(time, warp end)) come from its
// tracks in the snapshot (tools/swingkick_tuning.py), and so do the state template, the move's answers (flag 11,
// the anim tag, windup damp, rate lock) and the event times. The motion warp is port/launch/warp.cpp over that clip.
// Sweeps resolve at issue time over World::sweep and are read on the next frame, as in MSM2.
// Not MSM2 here (STAND-IN in swingkick.cpp): the root pose at vf27 (the previous anim's in MSM2, zero here), the
// root motion while the kick frame alignment is active (only the last phase-1 frame uses it), no vertical
// component offset (MSM2 answers 0 in every recorded frame) and no ceiling cushion (it never changed the
// displacement in the recordings), and the melee, hunter, damage and channel calls, which go to MSM2's combat
// systems. Target modes 0 and 1 (an enemy, a trajectory probe) throw. MSM2 space; call inside GameMxcsr. No GTA
// natives.
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "msm2/abilities_swing_kick.h"
#include "msm2/animgraph.h"
#include "msm2/launch.h"
#include "msm2/melee_transition.h"
#include "msm2/mover_history.h"
#include "traversal.h"
#include "wam.h"

namespace msm2host {

// tools/swingkick_tuning.py snapshot (.tssk).
struct KickTuning {
    // The snapshot's state at vf27 entry: its warp window (+0x578 / +0x57c); the file's fresh mask, move flags and rate
    // bands are skipped (the kick's OnEnter, flags and bands come from its WAM move).
    alignas(16) uint8_t state[sizeof(msm2::swingkick::TweakSync)];
    uint32_t tag;         // AnimTag(0x7e41973b)
    float windupDamp;     // .data 0x99e8044
    bool rateLocked;      // .data 0xb216100
    float fps, duration;
    float allowTransition;      // last AllowHeroTransitionEvent (the state's window +0x100 holds the events)
    float damageStart, damageEnd;  // AnimDamageEvent, AnimDamageClearEvent
    std::vector<msm2::Vec3> root;  // per clip frame, clip space relative to the start
    std::vector<msm2::Quat> rootRot;
    std::vector<msm2::Vec3> sync;  // 'sync' joint, clip space
};
std::unique_ptr<KickTuning> loadKickTuning(const std::string& path);

// The TweakSync clip's data the state reads: the hero graph's instance of the move's class in the host (Ported), the
// tuning snapshot's tracks in tests/swingkick/host_test.cpp.
struct KickClip {
    virtual ~KickClip() = default;
    virtual float duration() = 0;
    // 0x28cbdd0: the root motion between two clip times, the rotation from t0 to t1 and the translation in the clip's
    // own frame (unrotated, as the recorded answers are).
    virtual msm2::launch::RootDelta delta(float t0, float t1) = 0;
    virtual Vec3 rootTotal() = 0;            // 0x28cbcf0: the whole clip's root translation
    virtual Vec3 sync(float t) = 0;          // the clip's 'sync' joint (0xbc899af4) at t, model space
    // The root component's warp window (its +0x94 / +0x98), which MSM2's SyncedAnimManagerGame gives the move.
    virtual void window(float* start, float* end) = 0;
    virtual uint32_t tag(uint32_t name) = 0;  // the hero graph's tag (AnimTag 0x7e41973b)
    virtual float windupDamp() = 0;           // .data 0x99e8044
    virtual bool rateLocked() = 0;            // .data 0xb216100
};

// The kick's calls into the hero's MeleeSwingPointHunter and WebLineEventManager (HostKickWeb, kickweb.h).
struct KickWebCalls {
    virtual void AimPoint(const Vec3& p, float cone, float time) = 0;  // 0xf3d860
    virtual void AimTarget(uint32_t handle, float cone, float time) = 0;  // 0xf3d8f0
    virtual void HuntReset() = 0;                                      // 0xf3d7a0
    virtual bool HuntResult(Vec3* p) = 0;                              // 0xf3d9b0(h, 0), *p = 0xf3d960(h, 0)
    virtual void SetPoint(const Vec3& p, int32_t slot) = 0;            // WebLineEventManager 0x10330e0
    // The melee move's WebLineEventManager starts fresh: before each kick's first SetPoint its rings, spawn count and
    // point mask are cleared (dev/swingkick-web2 3901 / 4192; 0x1031e60's init, not hooked).
    virtual void MeleeEnter() = 0;
    // HeroStateMeleeBase vf13 0x12474f0 -> melee component 0x10b85xx -> WebLineEventManager vf3 0x1031fd0 (the
    // manager's lines stop; dev/swingkick-web2 stack dumps of 0x1034720).
    virtual void MeleeExit() = 0;
};

// What the kick reads from the hero and its mover this frame.
struct KickFrame {
    double now;    // the hero actor's clock (StateValue times; the game clock 0xc10e6e0 in every recording)
    float dt;      // step dt
    Mat4 hero;     // hero world matrix (feet origin)
    msm2::swingkick::MoverMotion mover;  // MoverStandard +0x2bc move, +0x450 dt, +0x2ec normal, +0x6dc height
    Vec3 moverVel;  // MoverStandard vf16(out, 1)
    Vec3 stick;     // HTM +0x760 (world stick direction) after the input update 0x113d250
    float stickMag;  // HTM +0x7d4
    KickWebCalls* web;  // the hero's hunter and web line manager
    HostWam* wam;       // the hero's WAM components (the move, the melee manager, the WAMUser)
    msm2::animgraph::Graph* graph;  // the hero graph (the kick class, its tags and the clip's events)
    KickClip* clip;                 // the move's clip
    uint8_t* moverBytes;            // MoverStandard image (+0x5c8 rates, +0x77c flags the OnEnter writes)
    const msm2::mover::History* history;  // HeroMoverManager's mover history (ported.cpp pushes it after each mover job)
    std::function<void()> armDodgeToWall;  // [cache+0x258] targeting +0x14ec0.. defaults, +0x1503e = 1 (vf21)
    std::function<void()> deliverDamage;   // the melee manager's hit 0x10b7ff0 (HostWam::deliverDamage)
    std::function<void()> endMove;         // the melee manager's move end 0x10b81f0 (HostWam::endMove)
};

struct KickMotion {
    Vec3 disp;           // hero displacement this frame
    Vec3 dir;            // hero facing
    bool flag;
    uint32_t moverKeep;  // AND mask for MoverStandard +0x77c (0xffffffff: unchanged)
    bool vyLimitSet;
    float vyLimit;       // MoverStandard +0x718
};

class HostSwingKick {
public:
    HostSwingKick();
    ~HostSwingKick();
    void begin(const KickFrame& f, World& w, const msm2::state::MeleeData& d);
    // The kick's start with the OnEnter's result given (a recorded TweakSync image after vf27): the closed-loop host
    // test of the steps (the OnEnter itself is the port's, checked by swingkick_replay).
    void beginRecorded(const KickFrame& f, World& w, std::span<const uint8_t> state, uint32_t moveFlags);
    KickMotion step(const KickFrame& f, World& w);
    void exit(const KickFrame& f, World& w);
    // The TweakSync batch's 0x125af80 after the step: the web line's far end (the hunter's result) into the manager.
    void webPoint(const KickFrame& f, World& w);

    bool active() const;
    float clipTime() const;
    // The kick's hero graph class: TweakSync +0x150 of the snapshot (SwingKick 0x932e8f5d), which the melee base OnEnter
    // 0x1247170 requests on the hero graph (testset.1005-0709/swing_kick 509 and 622: request returns to 0x1247c4d).
    uint32_t animClass() const;
    float rate() const;
    const msm2::swingkick::TweakSync& state() const;
    // For writes MSM2 makes outside the motion: vf35's moving-platform follow (target, start, dir; the hero in the
    // air has no platform in LS) and the hunter's anchor (+0x530, +0x570 = 2).
    msm2::swingkick::TweakSync& state();
    float duration() const;  // the clip's (KickClip::duration at the start)

private:
    void start(const KickFrame& f, World& w);
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
