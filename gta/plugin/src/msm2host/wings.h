// MSM2 web wings on the host, all port code (port/abilities/web_wings.cpp, docs/re/abilities/web-wings.md): the
// glide start from the air and swing states (HTM vf +0x468 TransitionWingsuitGlide 0x1120960 with its input test
// 0x1138ee0 and deploy velocity 0x1135b90, then HeroStateWingsuitGlideLocal OnEnter 0x14370c0), the glide frame
// (CheckTransitions 0x14378d0 with the landing 0x143d9d0; config reload 0x143f7d0 and Update 0x143fbe0, which reads
// last frame's look-ahead sweeps in the collider 0x146d3b0; then the sweep issue 0x146ca60 for the next frame) and
// OnExit 0x1437f10. Measured frame order (dev/port-abilities-wings6):
//   air/swing frame: CheckTransitions -> HTM +0x468 start() -> old state's OnExit -> enter() -> update() -> move
//                    -> issue()
//   glide frame:     check() (true: OnExit ran, the new state takes the frame) -> update() -> move -> issue()
// Sweeps resolve at issue time over World::sweep (MSM2 reads them a frame later).
// Configs, perk data, clip data and the driver image come from a snapshot of MSM2 recordings (tools/wings_tuning.py).
// The snapshot also carries game setting 0x5a (1, toggle mode, in the Peter save: every recorded glide start leaves
// HTM +0xae6 = 1, +0xaec = 0.7).
//
// Not MSM2 here (each marked STAND-IN in wings.cpp): audio and render parameters, rewards and the glide meter,
// events. The anim graph calls go to
// WingsHost (the hero graph); the requested clip's data (length, ranges, wingsuit vars) come from the snapshot. Paths that need MSM2 content Los Santos lacks trap:
// updraft, push and view volumes, wind, slipstreams.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <string>

#include "msm2/abilities_web_wings.h"
#include "msm2/state.h"
#include "traversal.h"

namespace msm2host {

struct WingsTuning;

// What the glide reads from the hero, the camera and the mover this frame.
struct WingsFrame {
    double now;            // actor time 0x28a5340, seconds (TimeInState 0x3673d70)
    double gameTime;       // g_now 0xc10e6e0 (StateValue clock 0x3676910, as float)
    double dt;             // frame dt 0xc10e6e8 (the update gets it as float)
    double inputDt;        // input hold timer dt 0xc10e700 (CheckTransitions)
    Mat4 xf;               // actor transform, origin at the feet
    Mat4 camera;           // HeroCameraManager vf16 matrix
    const uint8_t* mover;  // MoverStandard image: +0x16c contact normal, +0x1a8 contact, +0x278 ground valid,
                           // +0x440, +0x444 ground distance, +0x6dc, +0x6e0, +0x716 mode
    Vec3 moverVel;         // MoverStandard vf16 0x350f0e0 (platform excluded)
    float aero;            // HeroTraversalTracker +0x398
    float tracker3f8;      // HeroTraversalTracker +0x3f8 (TransitionWingsuitGlide flag 4)
    uint32_t trackerState; // HeroTraversalTracker +0x130 (0xf2fcd0)
    float heroGravity;     // 0xf2fcf0(actor)
};

// The host side the glide calls back into: input, the anim graph, the swing tracker and the states it leaves to.
class WingsHost {
public:
    virtual ~WingsHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    // HeroButtonCache: Input_Axis 0x348aad0, Pressed 0x1056720, ActionDown 0x1056910, Consume 0x1056b90.
    virtual float axis(uint32_t action, float deadzone) = 0;
    virtual bool pressed(uint32_t action, float buffer) = 0;
    virtual bool down(uint32_t action, bool downOnly) = 0;
    virtual void consume(uint32_t action) = 0;
    virtual bool divePressed() = 0;  // 0x12d4a10(actor): kFallDive
    // Dropoff_NearestPointForActor 0xf0baa0(&from, hit, 1, actor); 0xf0c150(a, b, actor) on the same hunter
    // (msm2::abilities::WingsDropoffNear over HostDropoff's state).
    virtual bool floorPoint(const Vec3& from, Vec3* hit) = 0;
    virtual bool dropoffNear(float a, float b) = 0;
    // The hero's air state component (Actor_FindComponent type 0xb245e90) for the glide input test: 0 none,
    // 1 HeroStateAirDodge, 2 another (Jump, Fall); its State_TimeInState 0x3673d70 and vf +0xe0 air time
    // (0x12dce10: JumpLocal +0x3a8 > 0 ? min(+0x3a8, +0x3a4) : +0x3a4).
    virtual int airState() = 0;
    virtual float airStateTime() = 0;
    virtual float airStateAirTime() = 0;
    // Anim graph [cache+0x50]: phase 0x28cc750(graph, 0), +0xa0 bit 0, +0xa8 bit 0, 0x28cb900(graph, window, 0).
    virtual float graphPhase() = 0;
    virtual bool graphPending() = 0;
    virtual bool graphBlending() = 0;
    virtual bool graphNearEnd(float window) = 0;
    // AnimGraph_Request 0x28c7080 resolves a requested clip to one of its variants (the snapshot's, in first-seen
    // order); the index of the one it picked.
    virtual size_t clipVariant(uint32_t clip, std::span<const msm2::abilities::WingsFrameEnv::AnimClip> variants) = 0;
    // The glide's own hero graph calls: 0x143d2a0's AnimGraph_Request 0x28c7080 (the handle), SetGraphSpeed
    // 0x28ce590(graph, s, 0), the pose's float params 0x28cebc0, and OnEnter 0x14370c0's reads and writes: the param
    // 0x28d2a10(anim+0x70, &v = 0, hash, 1), the current layer-0 class is Wingsuit_Fly 0x8cf29450, 0x28cb150(anim, 0)
    // and 0x28daca0 on the request just made.
    virtual uint32_t graphRequest(uint32_t cls, float blend) = 0;
    virtual void graphSpeed(float s) = 0;
    virtual void graphVar(uint32_t hash, float v) = 0;
    virtual float graphVarGet(uint32_t hash) = 0;
    virtual bool graphInGlide() = 0;
    virtual void graphReset() = 0;
    virtual void graphPinTag(uint32_t handle, uint32_t key, bool pin) = 0;
    // Swing component [actor comp +0x250]: 0xf329f0(1, 0, 0) and 0xf32690, then 0xf30120 (+0x338, +0x334, rate) at
    // OnEnter; at OnExit +0x771 = (x & ~8) | 0x10, 0xf33500(carry), then 0xf33090(0.5, 1.25) when flag20 else
    // 0xf330b0.
    virtual void swingEnd() = 0;
    // The glide's swing exit 0x1441160 on the same component: FallMomentum 0xf2d8d0, AeroReward 0xf2d830.
    virtual void fallMomentum(float rate, float limit, float min) = 0;
    virtual void aeroReward(float add, float max, float delay) = 0;
    virtual void swingCarry(float* a, float* b, float* rate) = 0;
    virtual void swingHandoff(float carry, bool flag20) = 0;
    // Swing tracker landing prediction: 0xf30f70, 0xf37b80(t, x), 0xf2f010(t, x).
    virtual bool landingEnabled() = 0;
    virtual bool landingIdle(float t, float x) = 0;
    virtual void landingPredict(float t, float x) = 0;
    // Deploy leveling 0x143fbe0: 0x105fce0(cm, &handle, 0, d), then 0x1061950(cm) (the Follower's input time 0).
    virtual void cameraLeveling(const msm2::camera::CameraSettleDesc& d) = 0;
    // HeroCameraManager vf 0xc0 0x1059ff0(cm, &id, asset, name, stopPrev 0, flag 1) on the camera shake manager:
    // the handle, 0 when none was free; 0x2986730(handle) +0x270 / +0x274 (amplitude, time rate) when it is live;
    // 0x1062330(cm, handle, fade).
    virtual uint32_t shakeSpawn(uint64_t asset) = 0;
    virtual void shakeScale(uint32_t handle, float amplitude, float timeRate) = 0;
    virtual void shakeStop(uint32_t handle, float fade) = 0;
    // The glide's camera heading (0x143f4b0): cm +0x14c = v, +0x158 = 1 (the camera target's velocity override),
    // then 0xf74520(cm+0xc98, v) (SwingCam +0x220 = v, +0x22c = 1). Cleared by OnExit (both zeroed, 0xf73920).
    virtual void cameraHeading(const Vec3& v) = 0;
    virtual void cameraHeadingClear() = 0;
    // The CameraTargetBlender of the camera actor cm+0x1a8 (component 0xc1fe940): the fast entry's hold 0x33341a0(b,
    // time); 0x143f3b0 when +0x81c runs out: 0x33336a0(b), then 0x3333fe0(b, 0, 0.25) when its dt is under 1.
    virtual void blenderHold(float time) = 0;
    virtual void blenderHoldEnd(float dt) = 0;
    // Exits the host has (HTM slots and the landing requests). true: the state accepted; the host enters it after
    // check() returns true (MSM2 runs the glide's OnExit first).
    virtual bool swing() = 0;                  // +0x3b8 TransitionSwing(0)
    virtual bool jump() = 0;                   // +0xe0 TransitionJump(0.2, 0, 0, 0, 0, 0, -1, -1): the dodge button
    virtual bool webZip(uint32_t flags) = 0;   // +0x3e0 TransitionWebZip(flags, 0, 0)
    virtual bool fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) = 0;  // +0xb0 TransitionFall
    virtual bool landIdle(const msm2::abilities::WingsLandIdle& r) = 0;  // HeroStateJumpLandIdle
    virtual bool land(const msm2::abilities::WingsLand& r) = 0;          // HeroStateJumpLand
};

class HostWings {
public:
    struct Motion {
        Vec3 disp;    // move message 0x119f930: displacement this frame (0xcb86ef8f)
        Vec3 facing;  // and facing (0xb37847ee)
    };

    explicit HostWings(const std::string& tuningPath);
    ~HostWings();
    // Mode entry: the driver from the snapshot image (MSM2's driver is a persistent component).
    void reset();
    // HTM vf +0x468 TransitionWingsuitGlide(flags, 0, arg, anim) where the air CheckTransitions (air_exit.cpp:
    // WingsuitGlide) and the swing CheckTransitions (swing_exit.cpp) call it. true: the glide was requested; the
    // host runs the old state's OnExit, then enter().
    bool start(msm2::state::TransitionManager& tm, uint32_t flags, const float* arg, uint32_t anim, const WingsFrame& f,
               WingsHost& host);
    // 0x1138ee0(tm, 0), the button/height/air-time test of start(): the HTM input update 0x113d250 asks it while
    // +0xb1d is set.
    bool inputTest(const msm2::state::TransitionManager& tm, const WingsFrame& f, WingsHost& host);
    // OnEnter 0x14370c0 with the request start() made (same frame).
    void enter(const WingsFrame& f, WingsHost& host);
    // Glide frame: CheckTransitions 0x14378d0. true: the glide ended (OnExit ran); start the state the WingsHost
    // exit call accepted.
    bool check(const WingsFrame& f, WingsHost& host);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const WingsFrame& f, WingsHost& host);
    // Glide frame when check() stayed, and the frame start() succeeded: config reload, Update (collider read of
    // last frame's sweeps).
    Motion update(const WingsFrame& f, WingsHost& host);
    // After the host applied the motion: the look-ahead sweeps 0x146ca60 from the moved actor transform.
    void issue(const Mat4& xf, World& w);

    const msm2::abilities::WingsuitGlideLocal& driver() const;
    const msm2::abilities::WingsEnterData& request() const;  // the last glide request start() made
    // Replaces the driver object (the tuning snapshot is MSM2's object before its first OnEnter).
    void setDriver(const msm2::abilities::WingsuitGlideLocal& d);

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
