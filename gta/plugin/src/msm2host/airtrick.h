// MSM2 air tricks on the host, all port code (port/abilities/air_tricks.cpp, docs/re/abilities/air-tricks.md).
// HeroStateAirTrick2 is a HeroStateJump: its driver (HeroStateAirTrick2Local, 0x3c0) and processor (0x4e8) have the
// sizes of AirDriver's images, and the jump part of each frame (OnEnter, CheckTransitions, Motion, batch A) is
// AirDriver's. This file is the trick part:
//   Jump/Fall CheckTransitions vf32 slot: slot()            JumpTrickSlot 0x12ea7a0 -> TransitionAirTrick 0x1133780
//   driver OnEnter 0x12c3ba0:             JumpLocal OnEnter (AirDriver) with request(), then AirTrickEnterTail
//   processor OnEnter 0x12c2680:          enterProcessor() after HeroStateJump OnEnter (AirDriver)
//   batch 0x12c2840 per frame:            batch A 0x12df410 (AirDriver), then frame()
//   trick clip anim events:               event() when the anim side fires them
//   CheckTransitions 0x12c3cf0 / vf29 0x12c4040 / OnExit 0x12c3ee0: AirTrickCheckTransitions, AirTrickLeave,
//                                         AirTrickExitTail over AirDriver's answers
// The trick clips are the anim side's (TrickAnim). Rewards (0x1163d30, 0x1164280) and events (0x2a3eea0) are not
// hosted. MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <string>

#include "msm2/abilities_air_tricks.h"
#include "msm2/state.h"

namespace msm2host {

// tools/airtrick_tuning.py snapshot (.tstrick).
struct TrickTuning {
    msm2::abilities::HeroTrickConfig cfg;  // processor +0x4c0 (0x107dd40)
    uint32_t typeId;                       // HeroStateAirTrick2 transition data type, global 0xb242f8c
};
std::unique_ptr<TrickTuning> loadTrickTuning(const std::string& path,
                                         const msm2::abilities::HeroTrickConfig* hero = nullptr);

// The hero anim graph [cache+0x50] as the trick clips use it (layer 0).
class TrickAnim {
public:
    virtual ~TrickAnim() = default;
    // Native graphs supply their selected hero's config from the user's install; recording-only adapters use the snapshot.
    virtual const msm2::abilities::HeroTrickConfig* heroTrickConfig() const { return nullptr; }
    virtual bool hasGraph() = 0;
    virtual uint32_t request(uint32_t clip) = 0;          // AnimGraph_Request 0x28c7080: entity handle of the clip
    virtual uint64_t entity(uint32_t handle) = 0;         // EntityRegistry_Lookup 0x28b6720, 0 none
    virtual float range(uint64_t entity, uint32_t key) = 0;  // EntityConfig_Range 0x3257000
    virtual bool clipDone() = 0;                          // 0x3673dc0(p, 0): the requested clip finished
    virtual bool clipValid(uint32_t clip) = 0;            // 0x28cd810
    virtual uint32_t overrideClip(int32_t trick) = 0;     // 0x12c2d80 AirTrickTransitionOverride, 0 none
    virtual void setClipVar(uint32_t value) = 0;          // 0x28ce990(graph, 0xfb7ab66d, value)
    virtual void setRate(float rate) = 0;                 // 0x28ce590(graph, rate, 0)
};

// The clocks and tracker state the trick reads this frame.
struct TrickFrame {
    double now;        // g_now 0xc10e6e0 (StateValue clock 0x3676910)
    double frameDt;    // 0xc10e6e8 (the batch gets it as float)
    double now6f8;     // 0xc10e6f8 (StateValue time source flag 4)
    uint32_t jumpState;  // Tracker_JumpState 0xf2fcd0: HeroTraversalTracker +0x130
};

// Anim events on the trick clips, by the handler the processor's Activate 0x12c23f0 subscribes.
enum class TrickEventKind {
    TransitionOn,   // AirTrickTransitionOnEvent 0x12c3060
    TransitionOff,  // AirTrickTransitionOffEvent 0x12c3020
    SetToFall,      // AirTrickSetToFallDriverEvent 0x12c2ff0
    Revolution,     // AirTrickRevolutionEvent 0x12c2fa0: reward only, not hosted
};

class HostAirTrick {
public:
    explicit HostAirTrick(const TrickTuning& t) : t_(t) {}

    // HeroStateJumpLocal vf32 0x12ea7a0 (driver, fa0) with TM +0x808 TransitionAirTrick: true when HeroStateAirTrick2
    // was requested (request() holds its transition data). jumpType / gravity: driver +0x354 / +0x24c; procVf28:
    // processor vf28 0x12dce10; moverHeight: mover +0x6e0; heroGravity: 0xf2fcf0(actor).
    bool slot(const msm2::state::TransitionManager& tm, uint32_t jumpType, float gravity, float procVf28,
              float timeInState, float moverHeight, uint8_t fa0, float heroGravity);
    const msm2::abilities::AirTrickData& request() const { return req_; }

    // Processor OnEnter 0x12c2680 after its HeroStateJump OnEnter. Each entry is a new HeroStateAirTrick2, so the trick
    // fields first get their constructor values (recorded at every OnEnter: phase 0 set at f.now with previous 0xff,
    // directions and tricks 10, the rest 0); then +0x4e2 = data +0xa0, +0x4c0 = the config, trick direction with
    // dt 0 and the clips.
    void enterProcessor(uint8_t* proc, const msm2::abilities::AirTrickData& t, const msm2::state::TransitionManager& tm,
                        const TrickFrame& f, TrickAnim& anim);
    // Batch 0x12c2840 after batch A: trick direction (dt = frame dt * +0x18), clips, pose rate.
    void frame(uint8_t* proc, const msm2::state::TransitionManager& tm, const TrickFrame& f, TrickAnim& anim);
    // An anim event of the playing trick clip.
    void event(uint8_t* proc, TrickEventKind k, const msm2::abilities::TrickEvent& e, const TrickFrame& f);

private:
    const TrickTuning& t_;
    msm2::abilities::AirTrickData req_{};
};

}  // namespace msm2host
