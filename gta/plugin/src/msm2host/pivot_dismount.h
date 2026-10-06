// MSM2 HeroStateParkourPivotToDismountJump (processor 0xb247bb0 + Local driver 0xb247cb0) on the host, all port code
// (port/state/pivot_dismount.cpp, docs/re/swing-state-machine.md): the turn on the spot before a ledge drop that
// TransitionJumpDownFromLedge 0x1113f00 requests (11 times in 7 sessions of the test set). Frame order as in
// MSM2's state machine:
//   request frame: enter() = driver OnEnter 0x12f6730, processor OnEnter 0x12f63a0, then the driver batch and the
//                  processor batch 0x12f65c0
//   later frames:  frame() = CheckTransitions 0x12f6830 (an exit runs the processor OnExit 0x12f6520), else the
//                  driver batch and the processor batch
// The driver batch 0x12f69a0 runs the motion step 0x12f6b30: the move that puts the hero at the clip's root position
// in the start frame, and the facing request 0x28c8f30 toward the request's direction.
// The clip is the request's on the host's hero graph (layer 0). MSM2 space; call inside GameMxcsr. No GTA natives.
#pragma once
#include <cstdint>

#include "msm2/state_pivot_dismount.h"
#include "ported.h"

namespace msm2host {

struct PivotDismountFrame {
    Mat4 hero;           // hero world matrix (feet origin)
    Vec3 platformDelta;  // 0x35136a0([cache+0xf8]): the mover platform's move this frame
    double frameDt;      // .data f64 0xc10e6e8
    float dt;            // State_Dt 0x29ba820
    uint8_t* mover;      // MoverStandard image: the processor sets and clears +0x154 bit 0 and +0x77c 0xa0
};

// The calls out of the state.
class PivotDismountHost {
public:
    virtual ~PivotDismountHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    virtual void cameraModes() = 0;   // [cache+0x108] +0x80 = 1, +0x84 = 2
    virtual void freeRunEnter() = 0;  // 0x10a3140([cache+0x240])
    // TM +0x320 TransitionJumpDownFromLedge 0x1113f00 (force set): true when it requested a state.
    virtual bool jumpDown(const msm2::state::JumpDownParams& p) = 0;
    // 0x28d4560, the graph advance: after the state's CheckTransitions and OnEnter, before its motion.
    virtual void animAdvance() = 0;
};

class HostPivotDismount {
public:
    // 'HeroSimpleMotionAction' 0x3505730: 0xcb86ef8f disp, 0xb37847ee facing, 0x7a248ff0 turned.
    struct Motion {
        Vec3 disp;
        Vec3 facing;
        bool turned;
    };

    explicit HostPivotDismount(SwingAnim& anim) : anim_(anim) {}
    Motion enter(const msm2::state::PivotDismountRequest& r, const PivotDismountFrame& f, PivotDismountHost& h);
    // false: left through h.jumpDown, the processor OnExit ran and nothing else of the state ran; else *m is this
    // frame's motion.
    bool frame(const PivotDismountFrame& f, PivotDismountHost& h, Motion* m);
    // The processor OnExit when the host leaves the state another way.
    void exit(const PivotDismountFrame& f);
    bool active() const { return active_; }

private:
    Motion motion(const PivotDismountFrame& f);

    SwingAnim& anim_;
    msm2::state::PivotDismountProcTail proc_{};
    msm2::state::PivotDismountTail drv_{};
    bool active_ = false;
};

}  // namespace msm2host
