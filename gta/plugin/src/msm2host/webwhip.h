// MSM2's Web Whip on the host: HeroStateWebYankAndThrow (kind 0x13) and its Local (port/state/web_yank_and_throw*.cpp, web_yank_virtuals.cpp, web_yank_base_enter.cpp,
// web_yank_local_base.cpp; recon docs/re/web-yank.md), requested by the web line fire's yank on an armed ped, with the ped's weapon taken from its hand at the
// state's hit frame. Frame order (MSM2's hero update, docs/log/claude-yankport.md "Order MSM2 runs the whip's functions"):
//   request frame: request() [HTM +0x268, TransitionWebYank with kind 0x13], after the current state's OnExit enter() [the data constructor's data, the Local's OnEnter
//                  0x12a28c0, the processor's OnEnter 0x1298330 with the perk clips and the entry tail], then step()
//   later frames:  check() [the Local's CheckTransitions 0x12a2a90], exit() when it took a transition, else step()
//   step():        the Local's batch A 0x12a3920, update 0x12a3070, the processor batch 0x1299db0 (the button latch, the phase step and the yank base's virtuals, whose
//                  line event hit test 0x1299360 takes the weapon) and the Local's batch B 0x12a3ae0, after the graph advance.
//   exit():        the Local's OnExit 0x12a2c60 (the launch), the processor's OnExit 0x12987a0.
//
// Every Env answer is either the host's (the hero's and the ped's matrices from the frame and the World; the ported state machine's own bytes) or named STAND-IN in
// webwhip.cpp; the list (what MSM2 answers that the host does not, and what we do instead):
// - The anim graph: the clips WebSling_Spin_Yank_Whip / _Throw_Whip (and the unperked pair) are not baked (data/msm2/anim/peter/animset_classes.json), so the
//   state's graph is a clock: a request starts a clip of the class's length, and the length and the event times of the clip config are numbers fitted to the
//   takes dev/whip-2 .. whip-4 (phase 2 about 0.35 s, phase 4 about 3.9 s). The requests are made of the hero's real graph as well (WebWhipFrame::graph): nothing plays
//   until the clips are baked, and then the clip's own duration replaces the fitted length.
// - The target's side: MSM2's MeleeInteractable / WebAttachedMotion / BotStateWebYankAndThrow / BehaviorWebYankAttached on the ped (nothing records them) is a
//   plain record (MeleeRecord) the state's calls fill; the ped's weapon leaves its hand when the state's hit test succeeds (World::disarmPed), flying to the hero.
// - The reaction record (HitReactGame 0xadf08f0, the choice of kind 0x13): an armed ped answers kind 0x13 and the AndThrow descriptor.
// - The perk component (WebWhipPitchPerk), the combat camera, the ability / target locks, the WAM carry hand-over, the sound and the effects: not hosted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "msm2/transition_window.h"
#include "traversal.h"

namespace msm2::animgraph {
class Graph;
}

namespace msm2host {

// The host's calls the state makes outside its own words (Ported).
struct WebWhipHooks {
    virtual ~WebWhipHooks() = default;
    // The clip's ground transition window over the host's states (0x11a0de0 / 0x11a0420).
    virtual bool groundWindow(const msm2::state::TransitionWindow& w, uint32_t mask) = 0;
    virtual void moverOr(uint32_t bits) = 0;    // MoverStandard +0x77c |= bits
    virtual void moverAnd(uint32_t keep) = 0;   // MoverStandard +0x77c &= keep
    virtual void move(const Vec3& disp) = 0;    // 0xf0cb50(actor, &v): the state's motion of the hero this frame
    // The Web Whip's button (Y) is down.
    virtual bool whipButtonDown() = 0;
};

struct WebWhipFrame {
    double now = 0;
    float dt = 0;
    Mat4 hero{};  // the actor matrix (feet origin, scale 1)
    World* world = nullptr;
    WebWhipHooks* hooks = nullptr;
    // The hero's anim graph: the state's clip requests are made of it too, and play once the clips are baked (a class it lacks is skipped); null in the offline test.
    msm2::animgraph::Graph* graph = nullptr;
};

class HostWebWhip {
public:
    HostWebWhip();
    ~HostWebWhip();
    void reset();
    // The state's request on an armed ped (HTM +0x268 with kind 0x13): true when the data is built (entered by enter()).
    bool request(const WebWhipFrame& f, int ped);
    void enter(const WebWhipFrame& f);
    // CheckTransitions 0x12a2a90: true when it took a transition (through the hooks).
    bool check(const WebWhipFrame& f);
    void step(const WebWhipFrame& f);
    void exit(const WebWhipFrame& f);
    // A hand-back to GTA mid-state: the state is gone without its OnExit.
    void drop(const WebWhipFrame& f);
    bool active() const;

    // What the state did, for the offline test (tests/host/webwhip_host.cpp) and the log.
    struct Trace {
        int frames = 0;                    // frames in the state (enter .. exit)
        std::vector<uint8_t> phase;        // the phase byte (+0x2fc) after each frame's step
        std::vector<uint32_t> classes;     // the clip classes requested of the graph, in order
        int weaponFrame = -1;              // the frame (0 = the request frame) the weapon left the ped's hand, -1 none
    };
    const Trace& trace() const;
    // The clip classes the state asked the graph to play and has not been told were started (the owner plays them when the clips are baked).
    std::vector<uint32_t> takeRequestedClasses();

    struct Impl;  // the state's words and the stand-in objects (webwhip.cpp)

private:
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
