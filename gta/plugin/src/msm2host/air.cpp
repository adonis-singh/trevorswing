#include "actor_events.h"
#include "air.h"

#include <cfloat>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <stdexcept>
#include <vector>

#include "aim.h"
#include "air_combat_host.h"
#include "answers.h"
#include "camera.h"
#include "coords.h"
#include "graph_facing.h"
#include "hunter.h"
#include "msm2/anim_facing.h"
#include "msm2/mover.h"
#include "msm2/airdive_motion.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/camera_target.h"
#include "msm2/jump_camera.h"
#include "msm2/state_air_onexit.h"
#include "msm2/state_swim.h"
#include "msm2/state_melee_air_check.h"
#include "msm2/state_melee_air_enter.h"
#include "msm2/state_melee_synced.h"
#include "msm2/state_rate_scale.h"
#include "msm2/melee_manager.h"
#include "msm2/abilities_swing_kick.h"
#include "msm2/state_jump_exit.h"
#include "msm2/tm_update.h"
#include "msm2/tracker_timers.h"
#include "msm2/wallcrawl_grasp.h"
#include "msm2/zip_target.h"
#include "perks.h"
#include "ported.h"
#include "scaledledge_base.h"
#include "wam.h"
#include "zip.h"

namespace msm2host {

namespace {
// The hero's air combat helper and its components (air_combat_host.h); null where the frame has no hooks or the hooks hold none.
AirCombatHost* AirCombat(const AirFrame& f) { return f.hooks ? f.hooks->airCombat() : nullptr; }
// The helper's view of the hero at a call: his fall speed (HeroTraversalTracker +0x154) and mover.
AirCombatHost* AirCombatAt(const AirFrame& f) {
    AirCombatHost* a = AirCombat(f);
    if (a) a->view(f.terminal, f.mover);
    return a;
}
}  // namespace

using namespace msm2::state;
using msm2::Quat;

namespace {

// 0x99c1824, 0x99e7a94, 0x99e8150; the global swing request block is never live in the host (expiry -inf).
const msm2::state::AirGlobals kCheckGlobals{0.12f, 2.2f, 0.2f, {{}, {}, -DBL_MAX}};

[[noreturn]] void unhosted(const char* what) { throw std::runtime_error(std::string("air: not hosted: ") + what); }

constexpr float kDiveMinHeight = 16.0f;  // .data 0x99c1880

// Processor vf24, the landing rate floor: HeroStateJump 0x12dcd80, HeroStateJumpDismount 0x12e00c0 (0.1),
// HeroStateJumpOverLedge 0x12f3160 (0.25).
float LandMinRate(const FallProc& p, bool dismount, bool overLedge) {
    return dismount ? 0.1f : overLedge ? 0.25f : JumpProcessorRate(p);
}

// The processor's vf28, the time to land: HeroStateJumpDodge's 0x12e0c50 (mover +0x6e0 the height), else HeroStateJump's.
float ProcVf28(bool jumpDodge, const uint8_t* proc, const uint8_t* mover) {
    if (!jumpDodge) return JumpVf28(*reinterpret_cast<const FallProc*>(proc));
    float h;
    std::memcpy(&h, mover + 0x6e0, 4);
    return JumpDodgeProcVf28(*reinterpret_cast<const JumpDodgeProc*>(proc), h);
}

// Capture the live host records before the native rate/exit translations consume them.
void putJumpProbe(answers::Kind kind, const JumpLocal& driver, const FallProc& processor, const AirFrame& f,
                  const msm2::animgraph::Graph& graph, const HeroObj50* hero50 = nullptr) {
    if (!answers::enabled()) return;
    answers::JumpProbe a{};
    a.now = f.now;
    a.enteredTime = driver.enterTime;
    a.dt = f.dt;
    a.moverLandProbe = reinterpret_cast<const MoverStandard*>(f.mover)->landProbe;
    if (const auto* clip = graph.Current(0)) {
        a.clipPresent = 1;
        a.classId = clip->cls->hash();
        a.handle = clip->handle;
        a.clipFlags = clip->flags;
        a.phase = clip->phase;
        a.duration = clip->duration;
        a.rate = clip->rate;
        a.weight = clip->weight;
    }
    const auto masks = graph.Completion();
    a.endedLayers = masks.ended;
    a.settledLayers = masks.settled;
    if (hero50) {
        a.hero50Present = 1;
        a.hero50A0 = hero50->fa0;
        a.hero50A8 = hero50->fa8;
    }
    std::memcpy(a.driver, &driver, sizeof a.driver);
    std::memcpy(a.processor, &processor, sizeof a.processor);
    answers::put(kind, &a, sizeof a);
}

// HeroStateJump vf30 0x12dd030's calls: layer 0 and rate virtuals vf22-vf25/vf28.
class JumpRateCalls final : public JumpRateEnv {
public:
    JumpRateCalls(msm2::animgraph::Graph& g, const FallProc& p, float timeInState, bool dismount, bool overLedge,
                  bool jumpDodge, const uint8_t* mover)
        : g_(g), p_(p), timeInState_(timeInState), dismount_(dismount), overLedge_(overLedge), jumpDodge_(jumpDodge),
          mover_(mover) {
        const msm2::animgraph::Instance* in = g.Current(0);
        clock_ = {in != nullptr, in ? in->flags : 0, in ? in->phase : 0, in ? in->duration : 0, in ? in->rate : 0};
    }
    const ClipClock& Clip() override { return clock_; }
    float LayerTime() override { return g_.LayerTime(0); }
    float LayerDuration() override { return g_.LayerDuration(0); }
    float LayerRate() override { return clock_.present ? clock_.rate : 1.0f; }  // 0x28cc700: 1 without an instance
    float TimeInState() override { return timeInState_; }
    float TimeToLand() override { return ProcVf28(jumpDodge_, reinterpret_cast<const uint8_t*>(&p_), mover_); }
    // HeroStateJumpDodge's vf22..vf25 0.75, 2.0, 0.33, 2.0 (dodge.md).
    float LandMinRate() override {
        if (landMinRate) return landMinRate();
        return jumpDodge_ ? 0.33f : msm2host::LandMinRate(p_, dismount_, overLedge_);
    }
    float LandMaxRate() override { return jumpDodge_ ? 2.0f : 5.0f; }
    float MinRate() override {
        if (minRate) return minRate();
        return jumpDodge_ ? 0.75f : dismount_ ? 1.0f : 0.5f;
    }
    // HeroStateAirHitReact's vf22 0x12c0c00 (MinRate) and vf24 0x12c0c30 (LandMinRate).
    std::function<float()> minRate, landMinRate;
    float MaxRate() override { return jumpDodge_ ? 2.0f : 1.2f; }
    void SetRate(float r) override { g_.SetRate(r, 0); }

private:
    msm2::animgraph::Graph& g_;
    const FallProc& p_;
    ClipClock clock_;
    float timeInState_;
    bool dismount_, overLedge_, jumpDodge_;
    const uint8_t* mover_;
};

// ---- the landing vf28: FallLanding 0x12d3d70 with its landed step 0x12d4b40, JumpLanding 0x12ea100

// Every state request is accepted.
class LandingCalls final : public LandingEnv {
public:
    LandingCalls(const AirFrame& f, AirHooks& h, const TransitionManager& tm, const msm2::animgraph::Graph& g,
                 float timeInState, float diveImpactTime)
        : f_(f), h_(h), tm_(tm), g_(g), timeInState_(timeInState), diveImpactTime_(diveImpactTime) {
        xf_.m = f.xf;
        xf_.scale = {1, 1, 1};
    }

    std::optional<LandRequest> request;
    bool perch = false;

    // The local bounds sphere (+0x40) is read only by the dive impact.
    const ActorTransformBounds* Transform() override { return &xf_; }
    void Stick(Vec3* dir, float* mag) override {
        *dir = f_.stickMag > 0 ? f_.stickDir : row(f_.xf, 2);
        *mag = f_.stickMag;
    }
    int32_t TrackerMode() override { return msm2::tracker::JumpState(*f_.tracker); }
    float TimeInState() override { return timeInState_; }
    float DiveHardLandTime() override { return diveImpactTime_; }
    bool HasCache1c0() override { return false; }  // null on every recorded frame (perch-issue-1)
    float RunLandMaxFall() override { unhosted("0x144c000 run-landing limit (read with [cache+0x1c0])"); }
    const msm2::state::MoverStandard& Mover() override {
        return *reinterpret_cast<const msm2::state::MoverStandard*>(f_.mover);
    }
    uint32_t TmF7c0() override { return tm_.f7c0; }
    uint8_t TmF800() override { return tm_.f800 & 1; }
    bool Tm1138750() override { return false; }  // the WAM [tm+0x658] state machine: no combat in the host
    const int32_t* Lock128F68() override { return &f_.aimType; }  // [cache+0x128] +0x68
    bool RequestRollLand(const AnimMotionData& d) override { return request = LandRequest{d, transform_}, true; }
    bool RequestJumpLand(const JumpLandData& d) override { return request = LandRequest{d, transform_}, true; }
    bool RequestJumpLandIdle(const JumpLandIdleData& d) override {
        return request = LandRequest{d, transform_}, true;
    }
    void SetTransform(const Mat4& m) override { xf_.m = m, transform_ = m; }
    void LandAnimEvent() override {}
    bool PerchLanding() override { return perch = h_.perch(true); }
    bool ProcessorVf27() override { return false; }  // 0x1221080 in every jump processor but Fall's
    uint32_t ParkourClip(uint32_t field) override {
        const msm2::animgraph::Instance* in = g_.Current(0);
        SprintMountEvent e;
        if (!in || !TransitionEvent(g_, *in, &e)) return 0;
        return field == 0x144 ? e.clipExit : e.clipIdle;
    }
    bool HasTracker() override { return true; }
    // STAND-IN: the dive impact query 0x3409f30 knocks back MSM2 actors near the landing; GTA's peds do not react.
    void DiveImpact(const msm2::Vec4&) override {}
    bool TrackerPredicting() override { return false; }  // as the swing's LandingEnabled
    void TrackerPredictReset() override { unhosted("0xf2f010 tracker prediction reset (0xf30f70 is false)"); }
    void CameraLand() override { h_.cameraSettle(LandCameraSettle(f_.camera)); }
    void LandedEvent() override {}
    void FallDistanceStat(float) override {}

private:
    const AirFrame& f_;
    AirHooks& h_;
    const TransitionManager& tm_;
    const msm2::animgraph::Graph& g_;
    float timeInState_, diveImpactTime_;
    ActorTransformBounds xf_{};
    std::optional<Mat4> transform_;
};

// ---- CheckTransitions (AirExitEnv) and TransitionSwing (SwingStartEnv)

class CheckEnv final : public AirExitEnv, public SwingStartEnv {
public:
    // clip: the hero graph's layer-0 current instance (0x28b6720(0xba9da60, 0x28d2480([cache+0x50]+0x70, 0))).
    CheckEnv(JumpLocal& d, const AirFrame& f, AirHooks& h, const JumpProcessor& proc, const AirMover& mover,
             const msm2::animgraph::Graph& graph)
        : d_(d), f_(f), h_(h), proc_(proc), mover_(mover), graph_(graph), clip_(graph.Current(0)) {
        const auto* clip = clip_;
        if (!clip) return;
        ent_.id = clip->cls->hash();
        ent_.flags = static_cast<uint8_t>(clip->flags);
        ent_.f3f4 = clip->phase;
        ent_.f400 = clip->duration;
    }

    AirDriver::Result result = AirDriver::Result::None;
    std::function<AirDriver::Result()> land;  // AirDriver::land on this frame
    bool sling = false;  // result Zip is vf129's AutoLaunchSling
    TransitionManager* tm = nullptr;
    HostAirTrick* trick = nullptr;
    float heroGravity = 0;
    float stickMin = 0;
    bool trickRequested = false;
    bool meleeRequested = false;
    // HeroStateAirFire: TM +0x688 may request it (airFireOk: the plain Jump and Fall states and AirFire itself; the dodges, the
    // air reaction, the over-ledge and dismount jumps do not ask yet). In the AirFire state its overrides answer vf25, vf26, vf27
    // and vf29 (airFire, over the Local airLocal).
    bool airFireOk = false;
    bool airFireRequested = false;
    msm2::state::AirFireLocalEnv* airFire = nullptr;
    msm2::state::AirFireLocal* airLocal = nullptr;
    bool inTrick = false;
    bool fall = false;
    bool dismount = false;  // HeroStateJumpDismountLocal's vf38 and vf64
    bool overLedge = false;
    AirDriver::Dodge dodge = AirDriver::Dodge::None;
    const FrameClock* clk = nullptr;
    const AirTuning::Dive* dive = nullptr;
    std::optional<msm2::abilities::AirDiveRequest> diveRequest;
    std::optional<std::pair<Vec3, FallRequest>> fallRequest;
    // The requested swing starts after the current state's OnExit (the fall's clears mover +0x77c 0xa0, which
    // SwingProcOnEnter sets).
    std::optional<SwingStartData> swing;
    std::optional<DodgeStateRequest> dodgeRequest;
    // HeroStateAirHitReactLocal: its vf25 0x12c18b0, vf27 0x12c18f0 (vf28 is AirDriver::land's); diveTest: the
    // driver's vf19 0x12e9910.
    AirHitReactTail* hitReact = nullptr;
    std::function<bool()> diveTest;

    // ---- AirExitEnv
    void StickDirection(Vec3* dir, float* mag, float) override {
        *dir = f_.stickMag > 0 ? f_.stickDir : row(f_.xf, 2);
        *mag = f_.stickMag;
    }
    Vec3 Forward() override { return row(f_.xf, 2); }
    void StickTrack(const Vec3&, float) override {}
    const JumpProcessor& Processor() override { return proc_; }
    const AirEntity* Entity() override { return clip_ ? &ent_ : nullptr; }
    const HeroObj50* Hero50() override { return nullptr; }
    float Hero50Time() override { return 0; }
    float TimeInState() override { return static_cast<float>(f_.now - d_.enterTime); }
    bool SwingHeld() override { return f_.trigger > 0.12f; }
    bool AssistMode() override { return false; }
    Vec3 Position() override { return row(f_.xf, 3); }
    float StateMinTime(uint32_t) override { return 0.2f; }  // 0xf3c5c0: 0.2 except type 0x3d
    uint32_t Anim344(uint64_t) override { return 0; }
    const AirMover& Mover() override { return mover_; }
    uint8_t TrackerF76f() override { return 0; }
    bool FallGate() override { return false; }
    void LandedEvent() override {}
    void FallDistanceStat(float) override {}
    // HeroStateAirDodgeLocal vf25 0x12bfa90, HeroStateJumpDodgeLocal vf25 0x12e3410; JumpLocal's is false.
    bool Vf25() override {
        if (airFire) return AirFireVf25(*airLocal, *airFire);  // 0x1221c70
        if (hitReact) return AirHitReactVf25(*hitReact, TimeInState());
        if (dodge == AirDriver::Dodge::Air) {
            struct Calls final : AirDodgeEarlyCalls {
                CheckEnv& o;
                explicit Calls(CheckEnv& e) : o(e) {}
                float TimeInState() override { return o.TimeInState(); }
                float AnimDuration() override { return const_cast<msm2::animgraph::Graph&>(o.graph_).LayerDuration(0); }
                float AnimTime() override { return const_cast<msm2::animgraph::Graph&>(o.graph_).LayerTime(0); }
            } c(*this);
            return AirDodgeVf25(airTail(), reinterpret_cast<const JumpLocal&>(d_).f270, c);
        }
        if (dodge == AirDriver::Dodge::Jump) {
            JumpDodgeTimes c(*this);
            return JumpDodgeVf25(jumpTail(), c);
        }
        return false;
    }
    bool Vf26() override {
        if (airFire) return AirFireVf26(*airLocal, *airFire);  // 0x1221d10
        switch (dodge) {
            case AirDriver::Dodge::Traversal: {
                DodgeExitHost calls(*this);
                return DodgeVf26(calls);
            }
            case AirDriver::Dodge::Air: return AirDodgeVf26(hero50(), [&] { return jumpLanding(); });
            case AirDriver::Dodge::Jump: return JumpDodgeVf26(jumpTail(), hero50(), [&] { return jumpLanding(); });
            case AirDriver::Dodge::None: break;
        }
        return jumpLanding();
    }
    AirDodgeTail& airTail() { return *reinterpret_cast<AirDodgeTail*>(reinterpret_cast<uint8_t*>(&d_) + 0x3a0); }
    JumpDodgeTail& jumpTail() { return *reinterpret_cast<JumpDodgeTail*>(reinterpret_cast<uint8_t*>(&d_) + 0x3a0); }
    // Graph +0xa0 / +0xa8 bit 0 as ExitEnv answers them.
    HeroObj50 hero50() {
        ExitEnv env(*this);
        return env.Hero50();
    }
    // HeroStateJumpDodgeLocal vf25 / vf64 / vf67's reads.
    class JumpDodgeTimes final : public JumpDodgeTimeCalls {
    public:
        explicit JumpDodgeTimes(CheckEnv& o) : o_(o) {}
        bool Cache178Busy() override { return false; }  // 0x10b7f30([cache+0x178]): the combat hit window, idle
        float TimeInState() override { return o_.TimeInState(); }
        bool TypeTimed() override { return typeTimed(o_.d_.type); }
        // 0xf3c940: the jump-off-target dodge types 0x2d..0x30.
        static bool typeTimed(uint32_t t) { return t >= 0x2d && t <= 0x30; }

    private:
        CheckEnv& o_;
    };
    bool jumpLanding() {
        const auto& mover = *reinterpret_cast<const msm2::mover::MoverStandard*>(f_.mover);
        return JumpVf26(d_, Entity(), reinterpret_cast<const FallProc&>(proc_).flags474,
                        mover.surfaceNormal.y, mover.contactTime);
    }
    bool Vf27() override {
        if (airFire) return AirFireVf27(*airLocal, *airFire);  // 0x1221cc0
        if (hitReact) {
            struct Calls final : AirHitReactVf27Calls {
                CheckEnv& o;
                HeroObj50 g;
                explicit Calls(CheckEnv& e) : o(e), g(e.hero50()) {}
                bool LandingAnim() override { return (reinterpret_cast<const FallProc&>(o.proc_).flags474 >> 6) & 1; }
                bool Vf25() override { return o.Vf25(); }
                const HeroObj50& Graph() override { return g; }
                bool Dive() override { return o.diveTest(); }
                bool JumpVf27() override { return o.jumpVf27(); }
            } c(*this);
            return AirHitReactVf27(d_, *hitReact, c);
        }
        if (dodge == AirDriver::Dodge::Air) {
            const auto& mover = *reinterpret_cast<const msm2::mover::MoverStandard*>(f_.mover);
            return AirDodgeVf27(airTail(), mover.contactTime, hero50());
        }
        if (dodge == AirDriver::Dodge::Jump) return JumpDodgeVf27(hero50(), [&] { return jumpVf27(); });
        return jumpVf27();
    }
    bool jumpVf27() {
        ExitEnv env(*this);
        putJumpProbe(answers::Kind::JumpExit, d_, reinterpret_cast<const FallProc&>(proc_), f_,
                     graph_, &env.Hero50());
        return JumpVf27(d_, env);
    }
    bool Landing() override {
        result = land();
        return true;
    }
    bool Vf29() override {
        if (airFire) return AirFireVf29(*airLocal, *airFire);  // 0x1221d50
        if (dodge == AirDriver::Dodge::Traversal) {
            DodgeExitHost calls(*this);
            return DodgeVf29(d_, calls);
        }
        if (dodge == AirDriver::Dodge::Air) {
            FallEnv env(*this);
            return AirDodgeVf29(d_, mover_, env);
        }
        return jumpFall();
    }
    bool jumpFall() {
        FallEnv env(*this);
        return JumpVf29(d_, env);
    }
    void Vf31(SwingRequest&) override {}
    // HeroStateJumpLocal vf32 0x12ea7a0: the air trick slot.
    // HeroStateFallLocal vf32 0x12d3cc0 wraps 0x12ea7a0: with the dive flag +0x3a8 set it refuses unless the tracker
    // is in state 2 or 4, and passes fa0 = 1.
    bool Vf32(bool fa0) override {
        if (fall && reinterpret_cast<const uint8_t*>(&d_)[0x3a8]) {
            const int32_t state = msm2::tracker::JumpState(*f_.tracker);
            if (state != 4 && state != 2) return false;
            fa0 = true;
        }
        float height;
        std::memcpy(&height, f_.mover + 0x6e0, 4);
        if (!trick->slot(*tm, d_.type, d_.gravity,
                         ProcVf28(dodge == AirDriver::Dodge::Jump, reinterpret_cast<const uint8_t*>(&proc_), f_.mover),
                         TimeInState(),
                         height, fa0, heroGravity))
            return false;
        trickRequested = true;
        return true;
    }
    // HeroStateJumpLocal vf33 0x12ea880 (the fall drivers' too).
    bool Vf33() override {
        if (dodge == AirDriver::Dodge::Air) {
            struct Calls final : AirDodgeVf33Calls {
                CheckEnv& o;
                explicit Calls(CheckEnv& e) : o(e) {}
                float TimeInState() override { return o.TimeInState(); }
                float AnimTime() override { return const_cast<msm2::animgraph::Graph&>(o.graph_).LayerTime(0); }
                bool CacheB8Vf678() override { return o.dodgeGrasp(); }
            } c(*this);
            return AirDodgeVf33(airTail(), c);
        }
        if (dodge == AirDriver::Dodge::Jump)
            return JumpDodgeVf33(reinterpret_cast<const uint8_t*>(&d_)[0x36a], [&] { return dodgeGrasp(); });
        float a;
        if (!msm2::wallcrawl::JumpGraspArg(d_.type, reinterpret_cast<const uint8_t*>(&d_)[0x36a] != 0, TimeInState(), &a))
            return false;
        switch (h_.wallGrasp(a)) {
            case AirHooks::GraspResult::None: return false;
            case AirHooks::GraspResult::Grasp: result = AirDriver::Result::WallCrawl; return true;
            case AirHooks::GraspResult::WallRun: result = AirDriver::Result::WallRun; return true;
            case AirHooks::GraspResult::LedgeGrab: result = AirDriver::Result::LedgeGrab; return true;
        }
        throw std::logic_error("wall grasp result");
    }
    // HTM +0x678 0x112cac0, the dodges' wall grasp.
    bool dodgeGrasp() {
        switch (h_.dodgeWallGrasp()) {
            case AirHooks::GraspResult::None: return false;
            case AirHooks::GraspResult::Grasp: result = AirDriver::Result::WallCrawl; return true;
            case AirHooks::GraspResult::WallRun: result = AirDriver::Result::WallRun; return true;
            case AirHooks::GraspResult::LedgeGrab: break;
        }
        throw std::logic_error("dodge wall grasp result");
    }
    // HeroStateJumpLocal vf34 0x12ea910.
    bool Vf34() override {
        if (d_.swingHeld || reinterpret_cast<const uint8_t*>(&d_)[0x374]) return false;
        const int32_t state = msm2::tracker::JumpState(*f_.tracker);
        if (state == 2 || state == 4) return false;
        DiveEnv env(*this);
        return msm2::abilities::TransitionAirDive(*tm, f_.now, dive->cfg,
                                                  *reinterpret_cast<const msm2::abilities::AirDiveMover*>(f_.mover),
                                                  dive->requestType, env);
    }
    // HeroStateJumpLocal vf35 0x12ea990 (every air driver's): TransitionSwim with the to-water clip.
    bool Vf35() override {
        struct Calls final : msm2::state::JumpSwimEnv {
            CheckEnv& o;
            explicit Calls(CheckEnv& e) : o(e) {}
            const msm2::mover::MoverStandard& Mover() override {
                return *reinterpret_cast<const msm2::mover::MoverStandard*>(o.f_.mover);
            }
            int32_t TrackerJumpState() override { return int32_t(msm2::tracker::JumpState(*o.f_.tracker)); }
            bool NoSwimVolume() override { return false; }  // GTA has none
            // The probe lives until the next advance; 0x28cc150 drops the handle only.
            bool ClipRange(uint32_t cls, uint32_t key, float* range) override {
                auto& g = const_cast<msm2::animgraph::Graph&>(o.graph_);
                const auto ev = g.FirstEvent(g.Probe(cls), key);
                *range = ev ? ev->time : -1.0f;
                return true;
            }
            float Dt() override { return o.f_.dt; }
            bool Swim(uint32_t arg, bool forced, const uint8_t* data) override { return o.h_.swim(arg, forced, data); }
        } c(*this);
        return msm2::state::JumpSwimTransition(proc_, c);
    }
    // HeroStateAirTrick2Local vf36 0x12c43d0 passes flags 0 and the anim id pair driver +0x3b0/+0x3b4, which the
    // host zip does not take.
    bool Vf36() override {
        if (inTrick) return webZip(0, d_.type);
        const uint32_t flags = AirZipFlags(d_.type, f_.tmAe0);
        if (!webZip(flags, d_.type)) return false;
        if (flags & 0x8000) d_.f37a = 1;
        return true;
    }
    bool webZip(uint32_t flags, uint32_t type) {
        switch (h_.webZip(flags, type)) {
            case AirHooks::WebZipResult::None: return false;
            case AirHooks::WebZipResult::Zip: result = AirDriver::Result::Zip; return true;
            case AirHooks::WebZipResult::PointLaunch: result = AirDriver::Result::PointLaunch; return true;
        }
        throw std::logic_error("web zip result");
    }
    uint32_t Vf38() override { return dismount ? HostDismount::kVf38 : 4; }
    bool Vf64() override {
        if (dodge == AirDriver::Dodge::Jump) {
            JumpDodgeTimes c(*this);
            return JumpDodgeVf64(c);
        }
        return !dismount || HostDismount::vf64(TimeInState(), JumpVf28(reinterpret_cast<const FallProc&>(proc_)));
    }
    bool Vf66() override { return true; }
    // HeroStateJumpDodgeLocal vf67 0x12e3780 / vf68 0x12e37e0 with .data 0x99e7ab4 (0.4).
    bool Vf67() override { return dodge != AirDriver::Dodge::Jump || jumpDodgeVf67(); }
    bool Vf68() override { return dodge != AirDriver::Dodge::Jump || jumpDodgeVf67(); }
    bool jumpDodgeVf67() {
        JumpDodgeTimes c(*this);
        return JumpDodgeVf67(0.4f, c);
    }
    bool Pickup() override { return false; }
    bool Idle() override { return false; }
    bool Tm308(const Vec3& fwd, bool apex) override {
        if (!h_.freeRun(fwd, apex)) return false;
        result = AirDriver::Result::SprintMount;
        return true;
    }
    bool WallVault(bool) override { return false; }
    bool Tm2b0(uint32_t flags, uint32_t) override {
        if (!h_.ledgeGrab(flags)) return false;
        result = AirDriver::Result::LedgeGrab;
        return true;
    }
    bool Jump(const SwingJumpData& data) override { return jump(0.2f, 0, data); }
    // TM +0xe0 TransitionJump(window, null, 0, flags, &data, null, -1, -1).
    // The air driver's states are all HeroStateJumpBase children.
    bool jump(float window, uint32_t flags, const SwingJumpData& data) {
        const HostDodge::Frame df = dodgeFrame(f_, *tm, true, false, heroGravity, stickMin);
        dodgeRequest = f_.dodge->transitionJump(df, window, nullptr, 0, flags, &data, -1.0f, -1);
        return dodgeRequest.has_value();
    }
    bool Tm6d0() override {
        if (!h_.perch(false)) return false;
        result = AirDriver::Result::Perch;
        return true;
    }
    bool Tm1c0() override { return false; }
    bool TmF8() override { return false; }
    bool Tm1f8() override { return false; }
    bool Tm170() override {  // HTM +0x170 0x1108b50: the WAM attack query, then +0x168 on its move
        if (!h_.meleeAttack()) return false;
        meleeRequested = true;
        return true;
    }
    bool WebYank() override { return false; }
    bool Tm130() override { return false; }
    // TM +0x688 TransitionWeapon(2, 0, 0): the RB web shooter's air shot (HeroStateAirFire).
    bool Tm688() override {
        if (!airFireOk || !h_.weaponFire(2)) return false;
        airFireRequested = true;
        return true;
    }
    bool Tm140() override { return false; }
    bool Tm490() override { return false; }
    bool Tm128() override { return false; }
    bool WebLineFire() override {  // HTM +0x260 (0, 1)
        if (!h_.webLineFire()) return false;
        result = AirDriver::Result::WebStrike;
        return true;
    }
    bool WingsuitGlide(uint32_t flags, const float* arg, uint32_t anim) override {
        if (!h_.wingsuitGlide(flags, arg, anim)) return false;
        result = AirDriver::Result::Glide;
        return true;
    }
    bool SwingCorner() override { return false; }
    bool ChaseZip(const Vec3&, float) override { return false; }
    bool WallRun(uint32_t flags) override {
        if (!h_.wallRun(flags)) return false;
        result = AirDriver::Result::WallRun;
        return true;
    }
    bool Tm658(const Vec3& v) override {
        if (!h_.wallCrawl(v)) return false;
        result = AirDriver::Result::WallCrawl;
        return true;
    }
    bool LedgeCrest() override {
        switch (h_.ledgeCrest()) {
            case AirHooks::Crest::None: return false;
            case AirHooks::Crest::LedgeCrest: result = AirDriver::Result::LedgeCrest; return true;
            case AirHooks::Crest::PointLaunch: result = AirDriver::Result::PointLaunch; return true;
            case AirHooks::Crest::Sling:
                result = AirDriver::Result::Zip;
                sling = true;
                return true;
        }
        throw std::logic_error("vf129 result");
    }
    bool Slipstream() override { return false; }
    bool Swing(const SwingRequest& p) override { return TransitionSwing(*tm, *clk, &p, *this); }
    bool GroundJump(bool, const Vec3*) override { return false; }
    bool Tm98() override { return false; }
    bool PointLaunch() override {
        if (!h_.pointLaunch(0x100010)) return false;
        result = AirDriver::Result::PointLaunch;
        return true;
    }
    bool Tm448() override { return false; }

    // ---- SwingStartEnv
    bool HunterPoint(uint32_t* handle) override {
        *handle = 1;
        return h_.hunterPoint();
    }
    bool SwingTrigger(float* value) override {
        *value = f_.trigger;
        return true;
    }
    bool AssistSetting() override { return false; }
    bool SwingPress(float* value) override {
        *value = f_.trigger;
        return true;
    }
    bool DiveAssist() override { return false; }
    float Setting5b() override { return 0; }
    float MoverF440() override { return h_.groundHeight(); }
    uint32_t HunterF68() override { return uint32_t(f_.aimType); }  // [cache+0x128] +0x68
    bool HunterFbc9() override { return false; }
    void SwingFailEvent() override {}
    bool DivePerk() override { return Perks().has(Perk::SwingLoop); }
    uint8_t TrackerFcd0() override { return static_cast<uint8_t>(msm2::tracker::JumpState(*f_.tracker)); }
    uint8_t TrackerFcb0() override { return msm2::tracker::FallArg(*f_.tracker); }
    uint8_t TrackerFcc0() override { return msm2::tracker::FallFlip(*f_.tracker); }
    bool TrackerF310d0() override { return msm2::tracker::StickAssistOn(*f_.tracker, false); }
    bool RequestSwing(uint32_t, const SwingStartData& d) override {
        swing = d;
        result = AirDriver::Result::Swing;
        return true;
    }
    void CommitHistory() override {}

private:
    class DodgeExitHost final : public DodgeExitCalls {
    public:
        explicit DodgeExitHost(CheckEnv& o) : o_(o) {}
        // 0x3673dc0(this, 0): layer 0's clip ended, or no layer-0 request.
        bool AnimDone() override {
            const HeroObj50 h = o_.hero50();
            return !(h.fa0 & 1) || (h.fa8 & 1);
        }
        float JumpGravity() override { return o_.heroGravity; }  // 0xf2fcf0
        bool JumpVf26() override { return o_.jumpLanding(); }
        bool JumpVf29() override { return o_.jumpFall(); }
    private:
        CheckEnv& o_;
    };

    // TransitionAirDive 0x111c4e0. STAND-IN: the volume query 0x1453e60 and the [cache+0x258] gate 0x11491b0 are
    // answered as on every test-set call that reached them (false, true).
    class DiveEnv final : public msm2::abilities::AirDiveEnv {
    public:
        explicit DiveEnv(CheckEnv& o) : o_(o) {}
        bool AssistMode() override { return o_.AssistMode(); }
        bool BlockedByVolume() override { return false; }
        bool Ready258() override { return true; }
        bool Request(const msm2::abilities::AirDiveRequest& r) override {
            o_.diveRequest = r;
            return true;
        }

    private:
        CheckEnv& o_;
    };

    class ExitEnv final : public JumpExitEnv {
    public:
        explicit ExitEnv(CheckEnv& o)
            : o_(o),
              clock_{o.clip_ != nullptr, o.clip_ ? o.clip_->flags : 0, o.clip_ ? o.clip_->phase : 0,
                     o.clip_ ? o.clip_->duration : 0, o.clip_ ? o.clip_->rate : 0} {
            // Graph +0xa0 bit 0 is set by every layer-0 request, +0xa8 bit 0 once that clip reached its end
            // (docs/re/pointlaunch.md LayerDone); the host graph's layer-0 clip answers both.
            h50_.fa0 = 1;
            h50_.fa8 = msm2::state::ClipEndsWithin(clock_, 0.0f);
        }
        float TimeInState() override { return o_.TimeInState(); }
        const FallProc& Processor() override { return reinterpret_cast<const FallProc&>(o_.proc_); }
        float ClipTime() override { return msm2::state::ClipTime(clock_); }
        float ClipDuration() override { return msm2::state::ClipDuration(clock_); }
        float ProcessorRate() override { return LandMinRate(Processor(), o_.dismount, o_.overLedge); }
        bool ClipEndsWithin(float t) override { return msm2::state::ClipEndsWithin(clock_, t); }
        const HeroObj50& Hero50() override { return h50_; }
        float MoverVy() override { return reinterpret_cast<const MoverStandard*>(o_.f_.mover)->landProbe; }

    private:
        CheckEnv& o_;
        ClipClock clock_;
        HeroObj50 h50_{};
    };

    class FallEnv final : public JumpFallEnv {
    public:
        explicit FallEnv(CheckEnv& o) : o_(o) {}
        Vec3 Velocity() override {
            const Vec3 velocity = MoverVelocity(*reinterpret_cast<const MoverStandard*>(o_.f_.mover), true);
            if (o_.dodge != AirDriver::Dodge::Traversal) return velocity;  // vf50 0x1388550
            const auto& tail = *reinterpret_cast<const DodgeTail*>(reinterpret_cast<const uint8_t*>(&o_.d_) + 0x3a0);
            return DodgeVf50(velocity, tail);
        }
        uint32_t ClipEntityId() override { return o_.clip_ ? o_.ent_.id : 0; }
        bool Fall(const Vec3& vel, const FallRequest& r) override {
            o_.fallRequest.emplace(vel, r);
            return true;
        }

    private:
        CheckEnv& o_;
    };

    JumpLocal& d_;
    const AirFrame& f_;
    AirHooks& h_;
    const JumpProcessor& proc_;
    const AirMover& mover_;
    const msm2::animgraph::Graph& graph_;
    const msm2::animgraph::Instance* clip_;
    AirEntity ent_{};
};

// ---- OnEnter (JumpEnterEnv / FallEnterEnv). Answers as recorded on every test-set OnEnter (air_survey).

class EnterEnv final : public FallEnterEnv {
public:
    EnterEnv(msm2::state::TransitionManager& tm, const AirFrame& f, AirEnterObjects& g, JumpEnterGlobals& eg, float facingBlend)
        : tm_(tm), f_(f), g_(g), eg_(eg), facingBlend_(facingBlend) {}

    Vec3 Position() override { return row(f_.xf, 3); }
    Vec3 Forward() override { return row(f_.xf, 2); }
    void AnimRefStart(uint64_t) override {}  // STAND-IN: no anim objects behind the data's anim reference
    JumpEnterGlobals& Globals() override { return eg_; }
    float Global134() override { return facingBlend_; }
    uint32_t& WeaponFlags() override { return g_.weapon744; }
    void WeaponVf25() override {}
    WeaponD8Bytes& WeaponD8() override { return g_.d8; }
    uint32_t FrameValue() override { return f_.frame; }
    float TrackerF154() override { return f_.terminal; }
    Vec3 CameraVf36() override { return row(f_.camTarget->matrix(), 3); }
    uint32_t* CameraModes() override { return reinterpret_cast<uint32_t*>(&f_.camTarget->state().src.mode); }
    void Camera1061090(const Vec3& v) override { f_.camTarget->at(v, 0); }
    // cm+0x1258..+0x1267 is the FollowController's +0xeb0..+0xebf (latch timer +0xeb0, hold +0xebb).
    CameraEnterBytes& CameraBytes() override {
        return *reinterpret_cast<CameraEnterBytes*>(&f_.camTarget->controller().eb0);
    }
    // 0x14543b0: the host has no interiors (ported.cpp's free-run answer too).
    bool F3d150(uint32_t type, bool latched) override { return msm2::state::JumpCameraLatch(type, latched, false); }
    Vec3 MoverVelocity() override {
        return msm2::state::MoverVelocity(*reinterpret_cast<const MoverStandard*>(f_.mover), true);
    }
    void CombatCameraJump() override {}
    void StuckFallTracker() override {}
    void TrackerF33570() override {}
    void TrackerF33690() override {}
    void Event3c6ac348() override {}
    bool AimAssist() override { return msm2::tracker::StickAssistOn(*f_.tracker, false); }
    // The hero's AirCombatMotion component (null without one): the fall's enter keeps it for its end phase (FallOnEnter), its exit releases it.
    AirCombatMotionBytes* AirCombatMotion() override {
        AirCombatHost* a = AirCombat(f_);
        return a ? reinterpret_cast<AirCombatMotionBytes*>(a->heroImage()) : nullptr;
    }
    uint8_t& CameraShakerF7c() override { return g_.shakerF7c; }
    void Tm1136110() override { msm2::state::TmClearDiveState(tm_); }
    uint8_t TrackerFcd0() override { return static_cast<uint8_t>(msm2::tracker::JumpState(*f_.tracker)); }

private:
    msm2::state::TransitionManager& tm_;
    const AirFrame& f_;
    AirEnterObjects& g_;
    JumpEnterGlobals& eg_;
    float facingBlend_;
};

class FallStartEnv final : public TransitionFallEnv {
public:
    FallStartEnv(const AirTuning& t, float heroGravity, const msm2::tracker::Tracker& trk)
        : t_(t), heroGravity_(heroGravity), trk_(trk) {}
    FallData data{};

    float JumpConfigF10(uint32_t type) override { return type == kJumpFall ? t_.fallCfgF10 : t_.diveCfgF10; }
    float HeroGravity() override { return heroGravity_; }
    uint64_t ResolveRef(uint64_t) override { return 0; }
    uint8_t TrackerFcd0() override { return static_cast<uint8_t>(msm2::tracker::JumpState(trk_)); }
    uint8_t TrackerFcb0() override { return msm2::tracker::FallArg(trk_); }
    bool TrackerFcc0() override { return msm2::tracker::FallFlip(trk_) != 0; }
    bool RequestFall(const FallData& d) override {
        data = d;
        return true;
    }

private:
    const AirTuning& t_;
    float heroGravity_;
    const msm2::tracker::Tracker& trk_;
};

// ---- HeroStateAirTrick2Local: OnEnter tail, CheckTransitions 0x12c3cf0, vf29 0x12c4040, OnExit tail

// STAND-IN: the StateValue time source 0xc10e6f8 is the host clock.
TrickFrame trickFrame(const AirFrame& f) {
    return {f.now, f.dt, f.now, static_cast<uint32_t>(msm2::tracker::JumpState(*f.tracker))};
}

class TrickEnterEnv final : public msm2::abilities::AirTrickEnterEnv {
public:
    TrickEnterEnv(const AirFrame& f, AirEnterObjects& g) : f_(f), g_(g) {}
    const uint32_t* Entity() override { return nullptr; }  // STAND-IN: no anim entity on the hero graph
    uint8_t& Htm76e() override { return f_.tracker->flags76e; }
    msm2::camera::CameraTargetBlender* TargetBlender() override { return f_.blender; }
    uint8_t& CameraCd8() override { return g_.cameraCd8; }

private:
    const AirFrame& f_;
    AirEnterObjects& g_;
};

class TrickExitEnv final : public msm2::abilities::AirTrickExitEnv {
public:
    TrickExitEnv(const AirFrame& f, AirEnterObjects& g, TransitionManager& tm) : f_(f), g_(g), tm_(tm) {}
    bool HasTracker() override { return true; }
    uint8_t& Tracker76e() override { return f_.tracker->flags76e; }
    float* Tracker310() override { return reinterpret_cast<float*>(reinterpret_cast<uint8_t*>(f_.tracker) + 0x310); }
    const float* SwingConfig1098() override { return reinterpret_cast<const float*>(f_.swingCfg + 0x1098); }
    bool HasCamera() override { return true; }
    uint8_t& CameraCd8() override { return g_.cameraCd8; }
    msm2::camera::CameraTargetBlender* TargetBlender() override { return f_.blender; }
    int32_t TrickModeSetting() override { return f_.input->setting(0x5e); }
    uint8_t& TmB00() override { return reinterpret_cast<uint8_t*>(&tm_)[0xb00]; }
    uint32_t& TmAf8() override { return *reinterpret_cast<uint32_t*>(reinterpret_cast<uint8_t*>(&tm_) + 0xaf8); }

private:
    const AirFrame& f_;
    AirEnterObjects& g_;
    TransitionManager& tm_;
};

// ClassInfo RVAs of the states the air driver leaves into (data/re/classinfo.tsv).
constexpr uint32_t kClassFallLocal = 0xb244fa0, kClassAirTrick2Local = 0xb243000, kClassMeleeAirLocal = 0xb23aea0,
                   kClassJumpDismountLocal = 0xb2463b0, kClassJumpOverLedgeLocal = 0xb2476b0,
                   kClassSwingJumpLocal = 0xb2545a0, kClassAirDiveLocal = 0xb2428f0, kClassJumpLandLocal = 0xb246c10,
                   kClassJumpLandIdleLocal = 0xb250cc0, kClassRollLandLocal = 0xb248410,
                   kClassAutoLaunchSlingLocal = 0xb253aa0, kClassZipToPointLaunchLocal = 0xb255cb0,
                   kClassWallRunMoveLocal = 0xb25eed0, kClassWallCrawlEnterLocal = 0xb25a4e0,
                   kClassPerchEnterLocal = 0xb24d280, kClassMeleeTweakSyncLocal = 0xb23c4d0,
                   kClassSprintMountLocal = 0xb24a2e0, kClassScaledAnimToLedgeLocal = 0xb2390e0,
                   kClassLedgeCrestLocal = 0xb2384e0, kClassTraversalDodgeLocal = 0xb2548a0,
                   kClassAirDodgeLocal = 0xb242af0, kClassJumpDodgeLocal = 0xb2467b0,
                   kClassJumpDodgeLandLocal = 0xb2466b0, kClassDodgeToWallLocal = 0xb244d70,
                   kClassAirHitReactLocal = 0xb242d10, kClassReactRecoverLocal = 0xb231d00,
                   kClassWallFlopLocal = 0xb24bd40, kClassAirFireLocal = 0xb2393e0;

// IsA HeroStateJumpLocal 0xb247140 among those states: its C++ children in data/re/rtti.tsv (AirDive, LedgeCrest,
// JumpLand and the rest are not). The testset's recorded 0x29ba530 calls agree for Fall and JumpLand.
bool JumpChild(uint32_t cls) {
    switch (cls) {
        case kClassJumpLocal:
        case kClassFallLocal:
        case kClassAirTrick2Local:
        case kClassMeleeAirLocal:
        case kClassJumpDismountLocal:
        case kClassJumpOverLedgeLocal:
        case kClassSwingJumpLocal:
        case kClassTraversalDodgeLocal:
        case kClassAirDodgeLocal:
        case kClassJumpDodgeLocal:
        case kClassAirHitReactLocal:
        case kClassAirFireLocal: return true;
        default: return false;
    }
}

// The Jump/Fall driver OnExit's objects outside the tracker and TM: the host has none of the components it finds
// (move input lock, trick rewards, stuck-fall tracker, moving surface rider, wingsuit manager, camera shaker)
// nor live handles.
class DriverExitEnv final : public AirOnExitEnv {
public:
    DriverExitEnv(uint32_t next, const AirFrame& f) : next_(next), f_(f) {}
    bool NextIsA(uint32_t cls) override { return cls == next_ || (cls == kClassJumpLocal && JumpChild(next_)); }
    void DeactivateComponent(uint32_t) override {}
    void TrickRewardExit() override {}
    void Obj1b8Exit() override { unhosted("driver OnExit: [cache+0x1b8]"); }
    double Now() override { return f_.now; }
    // 0x350c8e0([cache+0xf0], 0.0f): the capsule lift's target to zero at once.
    void MoverManagerExit() override {
        msm2::mover::MoverLifts& l = *f_.lifts;
        msm2::mover::SetCapsuleLift(l, *reinterpret_cast<msm2::mover::MoverStandard*>(f_.mover), {0, 0, 0},
                                    l.capsuleWorld, 0.0f, l.capsuleB1, l.capsuleCeiling);
    }
    void DeactivateHandle(uint32_t) override {}
    bool MovingSurfaceRiderExit() override { return false; }
    void WingsuitManagerExit() override {}
    void CameraShakerExit(bool) override {}
    // STAND-IN as FrameEnv::CameraPitchLimits: the host camera takes no pitch limits from the Fall.
    void CameraPitchLimits(const uint8_t[0x38]) override {}
    bool AbilityLocked(uint32_t id) override { return msm2::abilitylock::Locked(*f_.lock, id, f_.now); }
    uint32_t Dodge1d30() override { return f_.dodge->active(); }
    void DodgeContinue() override { f_.dodge->cont(f_.now); }
    void LandingEvent(uint32_t, const Mat4&) override { unhosted("driver OnExit: moving surface landing event"); }
    SwingDiveExitConfig DiveExitConfig() override {
        const auto g = [&](uint32_t off) {
            float v;
            std::memcpy(&v, f_.swingCfg + off, 4);
            return v;
        };
        return {g(0x1028), g(0x1038), g(0x103c), g(0x1040), g(0x1044)};
    }
    void ReleaseHandle(uint32_t handle) override {  // 0x29bd730(&driver +0x3bc): the AirCombatMotion component the fall's enter kept
        if (AirCombatHost* a = AirCombat(f_)) a->release(handle);
    }

private:
    uint32_t next_;
    const AirFrame& f_;
};

class TrickFallEnv final : public msm2::abilities::AirTrickFallEnv {
public:
    TrickFallEnv(const AirFrame& f, float heroGravity) : f_(f), heroGravity_(heroGravity) {
        xf_.fwd = row(f.xf, 2);
        xf_.scale = 1.0f;
    }
    std::optional<std::pair<Vec3, FallRequest>> fall;

    Vec3 Velocity() override { return MoverVelocity(*reinterpret_cast<const MoverStandard*>(f_.mover), true); }
    float HeroGravity() override { return heroGravity_; }
    Vec3 LandNormal() override { return {0, 1, 0}; }  // STAND-IN: [cache+0xf0] vf 0xb0 ground normal probe
    const msm2::abilities::ActorXform* Xform() override { return &xf_; }
    bool Fall(const Vec3& vel, const FallRequest& r) override {
        fall.emplace(vel, r);
        return true;
    }
    void LandedEvent() override {}
    void AfterFall() override {}  // 0x12efcd0 on the trick driver, which the Fall replaces

private:
    const AirFrame& f_;
    float heroGravity_;
    msm2::abilities::ActorXform xf_{};
};

class TrickCheckEnv final : public msm2::abilities::AirTrickCheckEnv {
public:
    TrickCheckEnv(CheckEnv& jump, JumpLocal& d, const msm2::abilities::AirTrickLocal& trick, const uint8_t* proc,
                  const AirFrame& f, AirHooks& h, TransitionManager& tm, const FrameClock& clk, TrickFallEnv& fall)
        : jump_(jump), d_(d), trick_(trick), proc_(proc), f_(f), h_(h), tm_(tm), clk_(clk), fall_(fall) {}

    bool Vf35() override { return jump_.Vf35(); }
    bool Chainable() override { return proc_[0x4e0] != 0; }  // 0x12c2ae0
    bool JumpChecks() override { return AirCheckTransitions(d_, tm_, clk_, kCheckGlobals, jump_); }
    bool WebZip(uint32_t flags, uint32_t type) override { return jump_.webZip(flags, type); }
    bool Tm130() override { return jump_.Tm130(); }
    bool Tm128() override { return jump_.Tm128(); }
    bool SwingCorner() override { return jump_.SwingCorner(); }
    bool PointLaunch() override { return jump_.PointLaunch(); }
    bool HasMover() override { return true; }
    float ProcessorVf28() override { return JumpVf28(*reinterpret_cast<const FallProc*>(proc_)); }
    float Height() override {
        float h;
        std::memcpy(&h, f_.mover + 0x6e0, 4);
        return h;
    }
    float LandHeight() override { return Height(); }  // the host's probe is both 0x35139b0 and +0x6e0
    bool Vf29() override {
        int32_t dir;
        uint32_t anim;
        std::memcpy(&dir, proc_ + 0x4a8, 4);
        std::memcpy(&anim, proc_ + 0x4d8, 4);
        return msm2::abilities::AirTrickLeave(trick_, dir, anim, fall_);
    }

private:
    CheckEnv& jump_;
    JumpLocal& d_;
    const msm2::abilities::AirTrickLocal& trick_;
    const uint8_t* proc_;
    const AirFrame& f_;
    AirHooks& h_;
    TransitionManager& tm_;
    const FrameClock& clk_;
    TrickFallEnv& fall_;
};

Mat4 identity() {
    Mat4 m{};
    m.r[0].x = m.r[1].y = m.r[2].z = m.r[3].w = 1;
    return m;
}

// ---- Motion (JumpMotionEnv) and Fall batch A (FallFrameEnv)

class FrameEnv final : public JumpMotionEnv, public FallFrameEnv {
public:
    FrameEnv(msm2::state::AirDriver& d, bool fall, const AirFrame& f, TransitionManager& tm, uint8_t* proc,
             AirMotionGlobals& ag, HostAirMotionEnv& air, const FallMomentumConfig& momentum, const FallDiveConfig& dive,
             const msm2::animgraph::Graph& g)
        : d_(d), fall_(fall), f_(f), tm_(tm), proc_(proc), ag_(ag), air_(air), momentum_(momentum), dive_(dive), g_(g) {
        mover_.f70 = load<float>(0x70);
        mover_.f74 = load<float>(0x74);
        mover_.f78 = load<float>(0x78);
        mover_.f448 = load<float>(0x448);
        xf_.m = f.xf;
        xf_.hidden = 0;
    }

    // Set in HeroStateJumpOverLedgeLocal and HeroStateWallRunTopCrestLocal (their vf56 / vf57 overrides).
    msm2::state::AirCrestCalls* crest = nullptr;
    TraversalDodgeCalls* dodge = nullptr;
    // Set in HeroStateAirDodgeLocal and HeroStateJumpDodgeLocal: their vf39 and vf41 overrides.
    AirDodgeMotionCalls* airDodge = nullptr;
    JumpDodgeMotionCalls* jumpDodge = nullptr;
    // Set in HeroStateMeleeAirLocal: its vf39 0x1244e60 and vf41 overrides.
    msm2::state::MeleeAirMotionCalls* melee = nullptr;
    msm2::state::MeleeAirVf39Calls* meleeVf39 = nullptr;
    // Set in HeroStateAirHitReactLocal: its vf56 / vf57 / vf58 overrides.
    AirHitReactVf57Calls* hitReact = nullptr;
    // Set in HeroStateAirFireLocal: its vf60 override 0x1221a60 (globals: 0xc10e6a0 the world's time scale, 0xc10e6e8 the sim dt).
    msm2::state::AirFireVf60Env* airFire = nullptr;
    msm2::state::AirFireGlobals airFireGlobals{1.0, 0.0};

    float timeInState() const { return static_cast<float>(f_.now - d_.enterTime); }
    msm2::state::AirDriver& driver() { return d_; }
    // The layer-0 instance (Entity's), for the melee calls.
    const msm2::animgraph::Instance* clip() {
        Entity();
        return in_;
    }


    // ---- JumpMotionEnv, FallFrameEnv
    FallProcessor& Processor() override { return proc(); }
    float TimeInPhase() override { return timeInState(); }
    bool HasHero50() override { return true; }
    // The hero graph's layer-0 instance.
    const FallEntity* Entity() override {
        in_ = g_.Current(0);
        if (!in_) return nullptr;
        ent_.id = in_->cls->hash();
        ent_.f3f4 = in_->phase;
        ent_.f400 = in_->duration;
        ent_.f404 = in_->rate;
        return &ent_;
    }
    bool EntityFlag() override {
        const msm2::animgraph::Instance* in = g_.Current(0);
        return in && (in->flags >> 2 & 1);
    }
    void ConfigBegin(const FallEntity&) override {}
    float Config(uint32_t hash) override { return eventTime(hash); }
    bool ReswingConfig(float* f8) override {
        const auto ev = g_.FirstEvent(*in_, kReswingEvent);
        if (!ev) return false;
        *f8 = ev->time;
        // HeroReswingEvent from +0x140: the hashes of its 8 strings at +0x144 + 0x10 i, then 3 flags at +0x1b8.
        static constexpr uint32_t kStrings[] = {0x4dc7f565, 0x66eaa6a6, 0x9217dc86, 0xb93a8f45,
                                                0x1aaeefef, 0x1a5539a4, 0x91a6993c, 0xcc7beb91};
        static constexpr uint32_t kFlags[] = {0x2ff6412b, 0xbe20c88d, 0x24d01274};
        std::memset(event_, 0, sizeof event_);
        for (int i = 0; i < 8; i++) put(event_ + 4 + 0x10 * i, ev->ev->Field(kStrings[i]));
        for (int i = 0; i < 3; i++)
            if (const uint32_t* v = ev->ev->Field(kFlags[i])) event_[0x78 + i] = static_cast<uint8_t>(*v);
        return true;
    }
    const uint8_t* ReswingEvent() override { return event_; }
    bool WingConfig(uint32_t* w8) override {
        const auto ev = g_.FirstEvent(*in_, kWingsuitEvent);
        if (!ev) return false;
        *w8 = __builtin_bit_cast(uint32_t, ev->time);
        // JumpToWingsuitEvent from +0x130: TransitionType +0x138, the IntroDriver string's hash +0x14c.
        std::memset(event_, 0, sizeof event_);
        put(event_ + 8, ev->ev->Field(0x125f2c3b));
        put(event_ + 0x1c, ev->ev->Field(0x9b209c3d));
        return true;
    }
    const uint8_t* WingEvent() override { return event_; }
    void Vf39(msm2::state::AirDriver& d) override {
        uint8_t* b = reinterpret_cast<uint8_t*>(&d);
        if (airDodge || jumpDodge) {
            struct Calls final : AirDodgeVf39Calls, JumpDodgeVf39Calls {
                FrameEnv& o;
                msm2::state::AirDriver& d;
                Calls(FrameEnv& e, msm2::state::AirDriver& dr) : o(e), d(dr) {}
                void LoadEntityConfig() override { msm2::state::JumpLocalLoadEntityConfig(d, o); }
                float ActorValue(uint32_t hash) override {  // 0x3256ed0: layer 0's first event of the type, -1 without
                    const auto* c = o.g_.Current(0);
                    if (!c) return -1.0f;
                    const auto e = o.g_.FirstEvent(*c, hash);
                    return e ? e->time : -1.0f;
                }
            } c(*this, d);
            if (airDodge)
                return AirDodgeVf39(*reinterpret_cast<AirDodgeTail*>(b + 0x3a0), b[0x360],
                                    *reinterpret_cast<float*>(b + 0x278), c);
            return JumpDodgeVf39(*reinterpret_cast<JumpDodgeTail*>(b + 0x3a0), b[0x360], c);
        }
        if (!meleeVf39) return JumpMotionEnv::Vf39(d);
        msm2::state::MeleeAirVf39(*reinterpret_cast<AirMotionDriver*>(&d),
                                  *reinterpret_cast<msm2::state::MeleeAirTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0),
                                  d.cfgLoaded, d.f268, d.f294, *meleeVf39);
    }
    void Vf41(float dt) override {
        auto& d = *reinterpret_cast<AirMotionDriver*>(&d_);
        if (airFire) AirMotionAirFire(d, dt, f_.xf, ag_, air_, *airFire, airFireGlobals);
        else if (melee) AirMotionMeleeAir(d, dt, f_.xf, ag_, air_, *melee);
        else if (dodge) AirMotionDodge(d, dt, f_.xf, ag_, air_, *dodge);
        else if (airDodge) AirMotionAirDodge(d, dt, f_.xf, ag_, air_, *airDodge);
        else if (jumpDodge) AirMotionJumpDodge(d, dt, f_.xf, ag_, air_, *jumpDodge);
        else if (crest) AirMotionOverLedge(d, dt, f_.xf, ag_, air_, *crest);
        else if (hitReact) AirMotionHitReact(d, dt, f_.xf, ag_, air_, *hitReact);
        else AirMotion(d, fall_, dt, f_.xf, ag_, air_);
    }
    void FallingFlag(bool) override {}
    const MotionMover& Mover() override { return mover_; }
    const ActorTransform& Transform() override { return xf_; }
    Mat4 Joint(uint32_t) override { return identity(); }  // STAND-IN: no skeleton; feet at the origin
    // 0x350d190([cache+0xf0], &v, 1, 2.0f, 1, 0)
    void LiftFeet(const Vec3& v) override {
        msm2::mover::SetCapsuleLift(*f_.lifts, *reinterpret_cast<msm2::mover::MoverStandard*>(f_.mover), v, 1, 2.0f, 1,
                                    0);
    }
    // Fall 0x12d3750; Jump and SwingJump 0x12ed170 (vf19 0x12e9910).
    void Vf45(float dt) override {
        DiveEnv e(*this);
        const uint8_t trk76d = reinterpret_cast<const uint8_t*>(f_.tracker)[0x76d];
        const uint32_t tm7c0 = TmGet<uint32_t>(tm_, 0x7c0);
        if (fall_) {
            msm2::abilities::FallDiveUpdate(*reinterpret_cast<msm2::abilities::FallDiveLocal*>(&d_), dt, trk76d, tm7c0,
                                            kDiveMinHeight, e);
        } else {
            msm2::abilities::JumpDiveUpdate(reinterpret_cast<uint8_t*>(&d_)[0x374], d_.gravity, d_.vy, d_.f29c, trk76d,
                                            tm7c0, kDiveMinHeight, e);
        }
    }
    bool HasTracker() override { return true; }
    bool TrackerF310d0() override { return msm2::tracker::StickAssistOn(*f_.tracker, false); }
    float TimeInState() override { return timeInState(); }
    float TrackerF308e0() override {
        return msm2::tracker::ZipLockTime(reinterpret_cast<const uint8_t*>(f_.tracker), *f_.lock);
    }
    float EntityRange(const FallEntity&) override { return eventTime(0xc9305508); }
    bool StateMachineBusy() override { return false; }

    // ---- FallFrameEnv
    void Motion(float dt) override { JumpLocalMotion(d_, dt, tm_, frameValue(), ag_.airTime, *this); }
    int TrackerMode() override { return msm2::tracker::JumpState(*f_.tracker); }
    bool AbilityLocked(uint32_t id) override { return msm2::abilitylock::Locked(*f_.lock, id, f_.now); }
    uint32_t DodgeCount() override { return f_.dodge->active(); }
    void DodgeContinue() override { f_.dodge->cont(f_.now); }
    bool ButtonPressed(uint32_t id, float window) override { return f_.input->pressed(id, window); }
    void ButtonConsume(uint32_t id) override { f_.input->consume(id, 0.0f, 0, false); }
    float Axis(uint32_t id, float window) override { return f_.input->axis(id, window); }
    // [cache+0x108] vf15 0x1058fd0: the rotation of the camera matrix (vf16).
    msm2::Mat3 CameraBasis() override {
        const Mat4& m = f_.camera;
        return {{{m.r[0].x, m.r[0].y, m.r[0].z}, {m.r[1].x, m.r[1].y, m.r[1].z}, {m.r[2].x, m.r[2].y, m.r[2].z}}};
    }
    void Dodge(const Vec3& dir) override { f_.dodge->start(f_.now, 9, dir); }
    // 0x3678bf0 delivers 'HeroStateFallAction' to the Fall processor's vf15 0x12d1840: field 0xdb8be1ed (12 bytes)
    // into +0x4dc and +0x4d9 = 1, the push the air motion applies (AirMotionProc push / pushDir).
    void SendFallAction(const Vec3& dir) override {
        auto& p = reinterpret_cast<msm2::state::AirMotionProc&>(proc());
        p.pushDir = dir;
        p.push = 1;
    }
    const FallMomentumConfig& MomentumConfig() override { return momentum_; }
    void TrackerMomentum(float a, float b, float c) override {
        msm2::tracker::FallMomentum(*f_.tracker, *f_.trackerHost, *f_.momentum, a, b, c);
    }
    const FallDiveConfig& DiveConfig() override { return dive_; }
    bool HasFocus() override { return false; }
    void Focus(float) override {}
    bool HasSlotted() override { return false; }
    void Slotted(float) override {}
    void CameraPitchLimits(const uint8_t[0x38]) override {}
    float ProcessorVf28() override { return FallProcessorVf28(proc()); }

private:
    class DiveEnv final : public msm2::abilities::JumpDiveEnv {
    public:
        explicit DiveEnv(FrameEnv& o) : o_(o) {}
        float ProcessorF3a4() override { return o_.proc().f3a4; }
        void ProcessorSetDive() override { o_.proc_[0x4d1] = 1; }
        bool HasInput() override { return true; }
        bool Pressed(uint32_t action, float window) override {
            return msm2::input::ButtonPressed(in().cache(), action, window, false, false, in().now());
        }
        bool Held(uint32_t action, float minHold, float maxAge, bool evenConsumed) override {
            return msm2::input::ButtonHeld(in().cache(), action, minHold, maxAge, evenConsumed, false, in().now());
        }
        float HoldTime(uint32_t action) override { return msm2::input::ButtonHoldTime(in().cache(), action, in().now()); }
        float TimeInState() override { return o_.timeInState(); }
        float HeightAboveGround() override { return o_.load<float>(0x6e0); }
        // 0xf81160's +0x7c: Ported::shakerFrame follows the fall's +0x3a8.
        void DiveEnterEffects() override { TmClearDiveState(o_.tm_); }
        float TimeInPhase() override { return o_.timeInState(); }

    private:
        const HostTmInput& in() const { return *o_.f_.input; }
        FrameEnv& o_;
    };

    template <class T>
    T load(uint32_t off) const {
        T v;
        std::memcpy(&v, f_.mover + off, sizeof v);
        return v;
    }
    FallProcessor& proc() { return *reinterpret_cast<FallProcessor*>(proc_); }
    uint32_t frameValue() const { return f_.frame; }
    float eventTime(uint32_t type) const {
        const auto ev = g_.FirstEvent(*in_, type);
        return ev ? ev->time : -1.0f;
    }
    static void put(uint8_t* at, const uint32_t* v) {
        if (v) std::memcpy(at, v, 4);
    }
    static constexpr uint32_t kReswingEvent = 0xf1342eac, kWingsuitEvent = 0x793a8e68;

    msm2::state::AirDriver& d_;
    bool fall_;
    const AirFrame& f_;
    TransitionManager& tm_;
    uint8_t* proc_;
    AirMotionGlobals& ag_;
    HostAirMotionEnv& air_;
    const FallMomentumConfig& momentum_;
    const FallDiveConfig& dive_;
    MotionMover mover_{};
    ActorTransform xf_{};
    const msm2::animgraph::Graph& g_;
    const msm2::animgraph::Instance* in_ = nullptr;
    FallEntity ent_{};
    uint8_t event_[0x80];
};

class UpdateEnv final : public JumpUpdateEnv {
public:
    UpdateEnv(msm2::state::AirDriver& d, const AirFrame& f) : d_(d), f_(f) {}

    // 0x12ec610: vf51 0x12ed460 = 0xf68eb0(aim, 0) and the angle reads, then the HeroStateJumpAimAction message and
    // 0x28ce350(graph). STAND-IN: the message and the graph call are not run (the host sends no state messages).
    void Vf42(float) override { f_.aim->update({f_.dt, f_.xf, f_.camera, f_.input, f_.inputHost}); }
    Quat PlatformYaw() override { return f_.platform->yaw(); }
    Vec3 PlatformPoint(const Vec3& p) override { return f_.platform->point(p); }
    float TimeInState() override { return static_cast<float>(f_.now - d_.enterTime); }
    const Mat4& Transform() override { return f_.xf; }
    float AimYaw() override { return f_.aim->yaw(); }
    float AimPitch() override { return f_.aim->pitch(); }
    void MessageField(uint32_t, const void*, uint32_t) override {}
    // 0x3678e20 stores the game time.
    void SendMessage() override { d_.messageTime = static_cast<float>(f_.now); }

private:
    msm2::state::AirDriver& d_;
    const AirFrame& f_;
};

}  // namespace

FallRequest airDiveFallRequest(const msm2::abilities::AirDiveFall& x) {
    FallRequest r = DefaultFallRequest();
    r.anim = x.entity;
    r.f10 = x.entity;
    r.f58 = x.type;
    r.minStartY = x.startY;
    r.f60 = x.time;
    r.jumpGravity = x.f68;
    r.flags98 &= 0xb9;
    r.flags99 &= 0xfe;
    return r;
}

namespace {

// ---- The dodge states' engine calls (HeroStateTraversalDodge, HeroStateAirDodge, HeroStateJumpDodge) on the host.
// Their processors' components have no host counterpart and are answered empty, named here: the damage modifier /
// invulnerability components 0xbdd8d0 (no MSM2 damage; handle 0, released as nothing), the collision ignore of the
// request's entity (no MSM2 collision object), the WebFX fire event (visual), the sounds 0x2a3eea0 (no sound
// component), the CVC collision scale and move data 0x351fc80 / 0x351fd90 / 0x35206b0 / 0x3520520 (no MSM2
// characters), the TrackingSenseComponent 0x1013280 (AI), the rope channel 7 exit 0xab2650 (no dodge web line), the
// HeroMacroState writes (Ported::macro() derives the macro from the state), the vertical offset component
// [cache+0x228] (AirDodge's vf37 starts mode 6 and its OnExit stops it; no AirDodge function reads its offset; the
// JumpDodge off a wall never starts it: request +0x9c is 0, so 0x1053150 answers false), the CeilingCushioner
// 0xafa480 / 0xafa230 / 0xafa4a0 (STAND-IN: the JumpDodge's displacement is not cushioned under ceilings) and the
// target lock, tracking, notification and camera group calls (no targets). [cache+0x1e8] 0xfb7150 / 0xfb6360,
// [cache+0x208] 0xfc6630 / 0xfc5da0, [cache+0x138] +0x1000c, [cache+0x178], [cache+0x1a8] and the timescale request 9
// are combat components the host does not have.
[[noreturn]] void dodgeUnreached(const char* what) {
    throw std::logic_error(std::string("dodge processor: ") + what + " is not reached on the host");
}

// What the three dodge processors share.
struct DodgeProcCtx {
    const AirFrame& f;
    msm2::animgraph::Graph& g;
    FallProc& p;
    std::function<void()> enter, exit;  // HeroStateJump OnEnter 0x12db620 / OnExit 0x12dc930 on the host
    msm2::Mat3 rows() const {
        return {{{f.xf.r[0].x, f.xf.r[0].y, f.xf.r[0].z},
                 {f.xf.r[1].x, f.xf.r[1].y, f.xf.r[1].z},
                 {f.xf.r[2].x, f.xf.r[2].y, f.xf.r[2].z}}};
    }
    static uint32_t handleId(const uint8_t* h) {
        uint32_t id;
        std::memcpy(&id, h, 4);
        return id;
    }
    // 0x3256ed0(actor, hash, 0): layer 0's first event of the type, -1 without.
    float actorValue(uint32_t hash) const {
        const auto* c = g.Current(0);
        if (!c) return -1.0f;
        const auto e = g.FirstEvent(*c, hash);
        return e ? e->time : -1.0f;
    }
    // 0x1387fce resolves layer 0's current instance before 0x28daca0; a graph with no instance does not pin.
    void pinTag(uint32_t v) {
        if (g.LayerInstance(0)) g.PinTag(v, true);
    }
};

class TraversalProcHost final : public DodgeProcCalls, public DodgeProcExitCalls, public DodgeStartCalls {
public:
    explicit TraversalProcHost(DodgeProcCtx c) : c_(std::move(c)) {}
    msm2::Mat3 ActorRows() override { return c_.rows(); }
    void SetTag(uint32_t v, uint32_t t) override { c_.g.SetTag(v, t); }
    void JumpOnEnter() override { c_.enter(); }
    uint64_t DodgeDataOf(uint8_t type) override {
        // 0x1086810 answers the HeroDodgeJump entry of the type (the default entry for 0x2c).
        if (DodgeConfig::entryClass(type) != 0xc5043bf2) dodgeUnreached("0x1086810 of a HeroDodgeAir type");
        return reinterpret_cast<uint64_t>(&c_.f.dodge->config().entry(type));
    }
    void MacroSet(uint32_t) override {}
    void ProcFlags(uint32_t flags) override { c_.p.procFlags |= flags; }  // 0x119e120
    uint32_t DamageModifier(float, float, float) override { return 0; }
    uint32_t HandleId(const uint8_t* h) override { return DodgeProcCtx::handleId(h); }
    bool EntityExists(uint32_t) override { return false; }
    bool CollisionObject() override { return false; }
    void Ignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    bool HasGraph() override { return true; }
    void PinTag(uint32_t v) override { c_.pinTag(v); }
    void Sound(uint32_t hash) override { sendActorEvent(hash); }
    void JumpOnExit() override { c_.exit(); }
    void Release(uint32_t) override {}
    bool HasDodgeManager() override { return true; }
    void DodgeContinue() override { c_.f.dodge->cont(c_.f.now); }
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t) override {}
    void Unignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    bool HasRope() override { return true; }
    void ExitChannel(uint32_t, uint32_t) override {}
    uint32_t DodgeManagerActive() override { return c_.f.dodge->active(); }
    void DodgeStart(uint32_t type, const Vec3& dir) override { c_.f.dodge->start(c_.f.now, type, dir); }

private:
    DodgeProcCtx c_;
};

class AirProcHost final : public AirDodgeProcEnterCalls, public AirDodgeProcExitCalls, public AirDodgeStartCalls,
                          public AirDodgeEndCalls {
public:
    explicit AirProcHost(DodgeProcCtx c) : c_(std::move(c)) {}
    // AirDodgeRateCalls (through AirDodgeProcEnterCalls)
    float AnimTime() override { return c_.g.LayerTime(0); }
    float AnimDuration() override { return c_.g.LayerDuration(0); }
    void SetGraphSpeed(float s) override { c_.g.SetRate(s, 0); }
    // AirDodgeProcEnterCalls
    uint32_t HandleId(const uint8_t* h) override { return DodgeProcCtx::handleId(h); }
    const DodgeAirEntry* DataOf(uint32_t type) override {
        if (DodgeConfig::entryClass(int32_t(type)) != 0xd92af381) dodgeUnreached("0x10862b0 of a HeroDodgeJump type");
        return &static_cast<const DodgeAirEntry&>(c_.f.dodge->config().entry(int32_t(type)));
    }
    bool CounterRecord(uint32_t target) override { return c_.f.dodge->counterRecord(target); }
    uint64_t Entity(uint32_t) override { return 0; }
    msm2::Mat3 ActorRows() override { return c_.rows(); }
    Vec3 Position() override { return row(c_.f.xf, 3); }
    Vec3 EntityPos(uint64_t) override { dodgeUnreached("a dodge target"); }
    void SetTag(uint32_t v, uint32_t t) override { c_.g.SetTag(v, t); }
    void JumpOnEnter() override { c_.enter(); }
    void MacroSet(uint32_t) override {}
    void ProcFlags(uint32_t flags) override { c_.p.procFlags |= flags; }
    float ActorValue(uint32_t hash) override { return c_.actorValue(hash); }
    void FxStart() override {}
    uint32_t Invulnerability(float, float, float) override { return 0; }
    bool HasGraph() override { return true; }
    void PinTag(uint32_t v) override { c_.pinTag(v); }
    bool CollisionObject() override { return false; }
    void Ignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    bool IsLocal() override { return true; }
    void Lock(uint64_t) override { dodgeUnreached("a dodge target"); }
    void Notify(uint64_t) override { dodgeUnreached("a dodge target"); }
    void Track(uint64_t) override { dodgeUnreached("a dodge target"); }
    // 0x10395c0([cache+0x110]): the handle +0x5c of the hero's look component, which the host's hero does not have
    // (DodgeToWall's LookAway / Cache110Exit are no-ops too): no camera group to reset or leave.
    uint64_t Group() override { return 0; }
    uint32_t GraphTag(uint32_t) override { dodgeUnreached("the camera group of a dodge target"); }
    void GroupSet(uint64_t, uint32_t) override { dodgeUnreached("the camera group of a dodge target"); }
    void GroupTransition(uint64_t, uint32_t) override { dodgeUnreached("the camera group of a dodge target"); }
    void Sound(uint32_t hash) override { sendActorEvent(hash); }
    // AirDodgeProcExitCalls
    void JumpOnExit() override { c_.exit(); }
    void FxStop() override {}
    void CollisionScaleReset() override {}
    void Release(uint32_t) override {}
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t) override {}
    void Unignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    bool HasRope() override { return true; }
    void ExitChannel(uint32_t, uint32_t) override {}
    void GroupReset(uint64_t) override { dodgeUnreached("the camera group of a dodge target"); }
    void GroupLeave(uint64_t, uint32_t) override { dodgeUnreached("the camera group of a dodge target"); }
    bool HasCache228() override { return true; }
    void Cache228Exit() override {}
    // AirDodgeStartCalls
    uint32_t DodgeManagerActive() override { return c_.f.dodge->active(); }
    void DodgeStart(uint32_t type, uint32_t target, const Vec3& dir) override {
        if (target) dodgeUnreached("a dodge target");
        c_.f.dodge->start(c_.f.now, type, dir);
    }
    void DodgeChain() override { c_.f.dodge->chain(); }
    void ListenFx() override { dodgeUnreached("a dodge target's WebFX handler"); }
    void Cache228(uint32_t a, uint32_t, uint32_t) override {
        if (a != 6) dodgeUnreached("[cache+0x228] in another mode than the air dodge's");
    }
    // AirDodgeEndCalls
    void Cache300Vf11(uint32_t, float) override { dodgeUnreached("a dodge target"); }
    bool HasLock() override { dodgeUnreached("a dodge target"); }
    uint32_t LockedTarget() override { dodgeUnreached("a dodge target"); }
    float LockTime() override { dodgeUnreached("a dodge target"); }
    void LockSet(float) override { dodgeUnreached("a dodge target"); }
    bool HasTrack() override { dodgeUnreached("a dodge target"); }
    void TrackEnd() override { dodgeUnreached("a dodge target"); }
    bool HasDodgeManager() override { return true; }
    void DodgeContinue() override { c_.f.dodge->cont(c_.f.now); }

private:
    DodgeProcCtx c_;
};

class JumpProcHost final : public JumpDodgeProcCalls {
public:
    JumpProcHost(DodgeProcCtx c, std::function<void(float)> vf30, std::function<void()> vf15 = {})
        : c_(std::move(c)), vf30_(std::move(vf30)), vf15_(std::move(vf15)) {}
    const DodgeJumpEntry* DataOf(uint32_t type) override {
        if (DodgeConfig::entryClass(int32_t(type)) != 0xc5043bf2) dodgeUnreached("0x1086810 of a HeroDodgeAir type");
        return &static_cast<const DodgeJumpEntry&>(c_.f.dodge->config().entry(int32_t(type)));
    }
    void SetTag(uint32_t v, uint32_t t) override { c_.g.SetTag(v, t); }
    msm2::Mat3 ActorRows() override { return c_.rows(); }
    void JumpOnEnter() override { c_.enter(); }
    void MacroSet(uint32_t) override {}
    float ActorValue(uint32_t hash) override { return c_.actorValue(hash); }
    void ActorF35206b0() override {}
    bool MoveFlagOn() override { return false; }  // .data byte 0xb2465a1, 0 in the exe
    void MoveFlag(uint8_t) override {}
    uint32_t Invulnerability(float, float, float) override { return 0; }
    void AnimJump(float t) override { c_.g.SetLayerTime(0, t); }
    uint64_t Entity(uint32_t) override { return 0; }
    bool CollisionObject() override { return false; }
    void Ignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    void TrackingSense() override {}
    void Cache228(uint32_t, uint32_t, uint32_t) override { dodgeUnreached("[cache+0x228] from a JumpDodge request"); }
    void JumpOnExit() override { c_.exit(); }
    void ActorF351fc80() override {}
    void CollisionScaleReset() override {}
    void Release(uint32_t) override {}
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t) override {}
    void Unignore(uint32_t) override { dodgeUnreached("a collision ignore"); }
    bool HasCache228() override { return true; }
    void Cache228Exit() override {}
    // vf15 on the motion message: HeroStateJump vf15 0x12dc5e0; the message is HeroStateJumpAction.
    void JumpVf15() override {
        if (!vf15_) dodgeUnreached("JumpDodge vf15 outside the motion message");
        vf15_();
    }
    bool JumpAction() override { return vf15_ != nullptr; }
    float AnimTime() override { return c_.g.LayerTime(0); }
    void JumpVf30(float dt) override { vf30_(dt); }
    float AnimRate() override {  // 0x28cc700: 1 without an instance
        const auto* c = c_.g.Current(0);
        return c ? c->rate : 1.0f;
    }
    void SetGraphSpeed(float s) override { c_.g.SetRate(s, 0); }
    bool HasDodgeManager() override { return true; }
    void DodgeContinue() override { c_.f.dodge->cont(c_.f.now); }

private:
    DodgeProcCtx c_;
    std::function<void(float)> vf30_;
    std::function<void()> vf15_;
};

}  // namespace

// ---- tuning

const AirTuning::Kind& AirTuning::kind(uint32_t type) const {
    switch (type) {
        case kJumpSwing: return swingJump;
        case kJumpGround: return jump;
        case kJumpFall: return fall;
        case kJumpLaunch: return launchJump;
        case kJumpPointLaunch: return pointLaunchJump;
        case kJumpAirTrick: return airTrick;
        case kJumpWall: return wallJump;
        case kJumpOverLedge: return overLedge;
        case kJumpWallAttach: return wallAttach;
        case kJumpMeleeAir: return meleeAir;
        case kJumpAirFire: return airFire;
        case kJumpSprint: return sprintJump;
        case kJumpStand: return standJump;
        case kJumpPerch: return perchJump;
        case kJumpParkourLaunch: return parkourLaunch;
        case kJumpLedgeDown: return ledgeDown;
        case kJumpLedgeHandPlant: return ledgeHandPlant;
        case kJumpLedgeStepDown: return ledgeStepDown;
        case kJumpCrawlPerch: return crawlPerchJump;
        case kJumpHandspring: return handspringJump;
        case kJumpCornerHook: return cornerHookJump;
        case kJumpDodgeGround: return jumpDodgeGround;
        case kJumpAirDodge: return airDodge;
        case kJumpDodgePerch: return jumpDodge;
        case kJumpDodgeWall:
        case kJumpDodgeGrasp: return jumpDodgeWall;
        case kJumpHitReact: return hitReact;
        default: throw std::runtime_error("air: no snapshot for jump type " + std::to_string(type));
    }
}

void AirTuning::setDodgeConfig(const msm2::state::DodgeConfig& c) {
    jumpDodgeWall = jumpDodge;
    std::memcpy(&jumpDodgeWall.cfg, reinterpret_cast<const uint8_t*>(&c.entry(kJumpDodgeWall)) + 0x20,
                sizeof jumpDodgeWall.cfg);
}

namespace {
// HeroStateAirFire's Kind: the plain jump's driver and processor images with the configs of JumpConfigs.AirFireConfig (HeroTraversalConfig
// +0x1608, vf20 0xf3c0d0 case 0x31) and AirFireSpeed (+0x1b30, vf21 0xf3c610 case 0x31). Neither is authored in the install
// (configs/core/traversal: only HeroGadgetConfig.AirFireData is), so both are the class defaults of HeroJumpMotionData and
// HeroJumpSpeedData, the values of dev/ground_jump's dump of the whole HeroTraversalConfig (the 0x70 bytes a kind dumped from vf20
// would have: checked against the melee air kind, 0x17d0, and the plain jump's, 0x7c8; the speed config by the same offset rule,
// not checked). STAND-IN: the drag profile config 0xf3c540 is the jump's (the AirFireConfig's DragProfileName, +0x58, was not read).
AirTuning::Kind airFireKind(const AirTuning::Kind& jump) {
    AirTuning::Kind k = jump;
    std::memset(&k.cfg, 0, sizeof k.cfg);
    // JumpHeight, TimeToPeak, TimeToFall, ButtonThrustAccel, ButtonThrustAccelGrav, ButtonThrustTimeMax, VelocityAccelAccelMin / Max,
    // VelocityAccelTimeMin / Max, BrakingAcceleration, FacingToInputTimeMin / Max (+0x20 .. +0x50); NoInputTime (+0x68) is 0.
    const float motion[] = {0.0f, 0.35f, -1.0f, 0.0f, 0.0f, 0.0f, 5.0f, 10.0f, 0.0f, 1.0f, 8.0f, 0.0f, 0.05f};
    std::memcpy(reinterpret_cast<uint8_t*>(&k.cfg) + 0x20, motion, sizeof motion);
    std::memset(&k.cfg2, 0, sizeof k.cfg2);
    // WalkSpeedMax, RunSpeedMaxMin / Max, WalkRunThreshold, RunSpeedAltMin, MaxAccelSpeed, MaxAccelDelay, MaxAccelAccel (+0x08 .. +0x24)
    const float speed[] = {0.5f, 1.0f, 1.0f, 0.7f, 1.0f, 6.0f, 0.25f, 20.0f};
    std::memcpy(reinterpret_cast<uint8_t*>(&k.cfg2) + 0x08, speed, sizeof speed);
    k.combatCfg = nullptr;
    k.combatCfg2 = nullptr;
    return k;
}

void loadAirDive(const std::string& path, AirTuning::Dive& d) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    uint8_t b[8 + sizeof d + 1];
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != 8 + sizeof d || std::memcmp(b, "TSDIVE01", 8) != 0) throw std::runtime_error("bad air dive tuning " + path);
    std::memcpy(&d, b + 8, sizeof d);
}

// tools/airhitreact_tuning.py: "TSAHR001" and one Kind in loadAirTuning's order.
void loadHitReactKind(const std::string& path, AirTuning::Kind& k) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    constexpr size_t kSize = sizeof k.drv + sizeof k.data + sizeof k.cfg39 + 4 + sizeof k.cfg + sizeof k.cfg2 +
                             sizeof k.cfg3 + sizeof k.proc;
    std::vector<uint8_t> b(8 + kSize + 1);
    const size_t n = fread(b.data(), 1, b.size(), f);
    fclose(f);
    if (n != 8 + kSize || std::memcmp(b.data(), "TSAHR001", 8) != 0)
        throw std::runtime_error("bad air hit react tuning " + path);
    size_t o = 8;
    const auto take = [&](void* dst, size_t sz) {
        std::memcpy(dst, b.data() + o, sz);
        o += sz;
    };
    take(k.drv, sizeof k.drv);
    take(k.data, sizeof k.data);
    take(k.cfg39, sizeof k.cfg39);
    take(&k.entityId, 4);
    take(&k.cfg, sizeof k.cfg);
    take(&k.cfg2, sizeof k.cfg2);
    take(&k.cfg3, sizeof k.cfg3);
    take(k.proc, sizeof k.proc);
}
}  // namespace

namespace {
void putF(void* p, size_t off, float v) { std::memcpy(static_cast<uint8_t*>(p) + off, &v, 4); }
float getF(const void* p, size_t off) {
    float v;
    std::memcpy(&v, static_cast<const uint8_t*>(p) + off, 4);
    return v;
}
// A recorded standard word against the dumped HeroTraversalConfig's.
void expectF(const void* p, size_t off, float want, const char* what) {
    if (getF(p, off) != want)
        throw std::runtime_error(std::string("air tuning: ") + what + " is not the dumped standard data's");
}
}  // namespace

// The override entries' words that differ from their set's standard data (dev/combat-1 jo_cfg, HeroJumpMotionData /
// HeroJumpSpeedData offsets): SingleJumpConfig's entry equals its standard data; SprintJumpConfig and
// ParkourLaunchConfig JumpHeight 2 and VelocityAccelAccelMin 5; WebZipJumpConfig VelocityAccelAccel 12 / 20,
// VelocityAccelTime 0.25 / 0.55, FacingToInputTime 0.25 / 0.65; SprintJumpSpeed / ParkourLaunchJumpSpeed launch speeds
// 12 / 20 and 10 / 20; SwingJumpSpeed WalkSpeedMax 2, RunSpeedMax 8 / 12. The kinds by 0xf3c0d0's and 0xf3c610's type
// switches: sprintJump (type 1, Sprint), parkourLaunch (2, ParkourLaunch), launchJump (0x12, WebZip motion and Swing
// speed), swingJump (0x11) and pointLaunchJump (0x2c) Swing speed.
void AirTuning::setCombatOverrides() {
    expectF(&sprintJump.cfg, 0x20, 2.5f, "sprint jump JumpHeight");
    expectF(&sprintJump.cfg, 0x38, 6.0f, "sprint jump VelocityAccelAccelMin");
    sprintJump.combatCfgData = sprintJump.cfg;
    putF(&sprintJump.combatCfgData, 0x20, 2.0f);
    putF(&sprintJump.combatCfgData, 0x38, 5.0f);
    sprintJump.combatCfg = &sprintJump.combatCfgData;
    expectF(&parkourLaunch.cfg, 0x20, 2.25f, "parkour launch JumpHeight");
    expectF(&parkourLaunch.cfg, 0x38, 6.0f, "parkour launch VelocityAccelAccelMin");
    parkourLaunch.combatCfgData = parkourLaunch.cfg;
    putF(&parkourLaunch.combatCfgData, 0x20, 2.0f);
    putF(&parkourLaunch.combatCfgData, 0x38, 5.0f);
    parkourLaunch.combatCfg = &parkourLaunch.combatCfgData;
    expectF(&launchJump.cfg, 0x38, 5.0f, "web zip jump VelocityAccelAccelMin");
    expectF(&launchJump.cfg, 0x50, 1.25f, "web zip jump FacingToInputTimeMax");
    launchJump.combatCfgData = launchJump.cfg;
    putF(&launchJump.combatCfgData, 0x38, 12.0f);
    putF(&launchJump.combatCfgData, 0x3c, 20.0f);
    putF(&launchJump.combatCfgData, 0x40, 0.25f);
    putF(&launchJump.combatCfgData, 0x44, 0.55f);
    putF(&launchJump.combatCfgData, 0x4c, 0.25f);
    putF(&launchJump.combatCfgData, 0x50, 0.65f);
    launchJump.combatCfg = &launchJump.combatCfgData;
    for (Kind* k : {&swingJump, &launchJump, &pointLaunchJump}) {
        expectF(&k->cfg2, 0x08, 3.0f, "SwingJumpSpeed WalkSpeedMax");
        expectF(&k->cfg2, 0x0c, 14.0f, "SwingJumpSpeed RunSpeedMaxMin");
        expectF(&k->cfg2, 0x10, 16.0f, "SwingJumpSpeed RunSpeedMaxMax");
        k->combatCfg2Data = k->cfg2;
        putF(&k->combatCfg2Data, 0x08, 2.0f);
        putF(&k->combatCfg2Data, 0x0c, 8.0f);
        putF(&k->combatCfg2Data, 0x10, 12.0f);
        k->combatCfg2 = &k->combatCfg2Data;
    }
    if (sprintMotion.jumpHeight != 2.5f || parkourMotion.jumpHeight != 2.25f)
        throw std::runtime_error("air tuning: the ground jumps' JumpHeight is not the dumped standard data's");
    sprintMotionCombat = {2.0f, sprintMotion.timeToPeak, sprintMotion.timeToFall};
    parkourMotionCombat = {2.0f, parkourMotion.timeToPeak, parkourMotion.timeToFall};
    if (sprintSpeed.minSpeed != 20.0f || sprintSpeed.maxSpeed != 30.0f || parkourSpeed.minSpeed != 14.0f ||
        parkourSpeed.maxSpeed != 30.0f)
        throw std::runtime_error("air tuning: the ground jumps' launch speeds are not the dumped standard data's");
    sprintSpeedCombat = {sprintSpeed.fullSpeed, 12.0f, 20.0f};
    parkourSpeedCombat = {parkourSpeed.fullSpeed, 10.0f, 20.0f};
}

std::unique_ptr<AirTuning> loadAirTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short air tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSAIR020", 8) != 0) throw std::runtime_error("bad air tuning magic " + path);
    auto t = std::make_unique<AirTuning>();
    for (AirTuning::Kind* k :
         {&t->swingJump, &t->jump, &t->fall, &t->launchJump, &t->pointLaunchJump, &t->airTrick, &t->wallJump,
          &t->overLedge, &t->wallAttach, &t->meleeAir, &t->sprintJump, &t->standJump, &t->perchJump,
          &t->parkourLaunch, &t->ledgeDown, &t->ledgeHandPlant, &t->ledgeStepDown, &t->crawlPerchJump,
          &t->handspringJump, &t->traversalDodge, &t->airDodge, &t->jumpDodge, &t->cornerHookJump,
          &t->jumpDodgeGround}) {
        take(k->drv, sizeof k->drv);
        take(k->data, sizeof k->data);
        take(k->cfg39, sizeof k->cfg39);
        take(&k->entityId, 4);
        take(&k->cfg, sizeof k->cfg);
        take(&k->cfg2, sizeof k->cfg2);
        take(&k->cfg3, sizeof k->cfg3);
        take(k->proc, sizeof k->proc);
    }
    take(&t->stickMin, 4);
    take(&t->stickDeadzone, 4);
    take(&t->ceilMargin, 4);
    take(&t->cfg1fe0, 4);
    take(&t->dive, 12);
    take(&t->divePad, 4);
    take(&t->fallCfgF10, 4);
    take(&t->diveCfgF10, 4);
    take(&t->fallSpeed, sizeof t->fallSpeed);
    take(&t->wallAttachMotion, sizeof t->wallAttachMotion);
    take(&t->wallAttachSpeed, sizeof t->wallAttachSpeed);
    take(&t->standMotion, sizeof t->standMotion);
    take(&t->sprintMotion, sizeof t->sprintMotion);
    take(&t->parkourMotion, sizeof t->parkourMotion);
    take(&t->perchMotion, sizeof t->perchMotion);
    take(t->ledgeDownMotion, sizeof t->ledgeDownMotion);
    take(&t->standSpeed, sizeof t->standSpeed);
    take(&t->sprintSpeed, sizeof t->sprintSpeed);
    take(&t->parkourSpeed, sizeof t->parkourSpeed);
    take(&t->perchSpeed, sizeof t->perchSpeed);
    take(&t->sprintMomentum, sizeof t->sprintMomentum);
    take(&t->sprintAngleMax, 4);
    take(&t->sprintMoveStart, 4);
    take(&t->diveImpactTime, 4);
    take(&t->handspringMotion, sizeof t->handspringMotion);
    take(&t->handspringSpeed, sizeof t->handspringSpeed);
    take(t->mover, sizeof t->mover);
    if (o != b.size()) throw std::runtime_error("trailing bytes in air tuning file " + path);
    t->airFire = airFireKind(t->jump);
    loadAirDive(path.substr(0, path.rfind('.')) + ".tad", t->airDive);
    loadHitReactKind(path.substr(0, path.find_last_of("/\\") + 1) + "airhitreact.tsahr", t->hitReact);
    return t;
}

// ---- HostAirMotionEnv

const AirMotionMover& HostAirMotionEnv::Mover() { return *reinterpret_cast<const AirMotionMover*>(f_.mover); }

RootMotion HostAirMotionEnv::Root() { unhosted("0x425ee0 root motion (driver +0x274 >= 0)"); }

// [cache+0x50] is the hero graph: 0x28cc330 / 0x28cc750 are layer 0's duration and time, 0x28cbd60 runs RootDelta
// 0x28cbdd0 on layer 0's current instance (out +4 is the rotation).
float HostAirMotionEnv::AnimDuration() { return anim_.heroGraph().LayerDuration(0); }
float HostAirMotionEnv::AnimTime() { return anim_.heroGraph().LayerTime(0); }
msm2::Quat HostAirMotionEnv::AnimRot(float t0, float t1) {
    const msm2::animgraph::Instance* in = anim_.heroGraph().Current(0);
    if (!in) throw std::logic_error("air motion: root rotation with layer 0 empty");
    return anim_.rootMotion(*in, t0, t1).q;
}

Vec3 HostAirMotionEnv::StickTurn(const Vec3& dir, const Mat4& cam) { return msm2::zip::StickCone(dir, cam, 0.7853982f); }

void HostAirMotionEnv::StickOverride(Vec3* dir) { f_.stickLock->read(*dir); }

// 0xf30e80 and 0xf2fce0: tracker +0x76d bit 2 and the gravity +0x158, both from its fall-speed update.
bool HostAirMotionEnv::TrackerGravityOn() { return (reinterpret_cast<const uint8_t*>(f_.tracker)[0x76d] >> 2) & 1; }
float HostAirMotionEnv::TrackerGravity() {
    float g;
    std::memcpy(&g, reinterpret_cast<const uint8_t*>(f_.tracker) + 0x158, 4);
    return g;
}

// 0x1138620: the air trick button's hold time HTM +0xaf8 above 0.0001 (true when unordered), or trick mode +0xb00.
bool HostAirMotionEnv::TmAssist() { return !(0.0001f >= TmGet<float>(tm_, 0xaf8)) || TmGet<uint8_t>(tm_, 0xb00) != 0; }

void HostAirMotionEnv::MsgSet(uint32_t key, const void* v, uint32_t size) {
    auto field = [&](void* out, uint32_t expected, uint8_t bit) {
        if (size != expected) throw std::logic_error("air: wrong JumpAction field size");
        std::memcpy(out, v, size);
        messageFields_ |= bit;
    };
    if (key == 0xcb86ef8f) field(&res, 12, 1);
    if (key == 0xb37847ee) field(&facing, 12, 2);
    if (key == 0x7a248ff0) field(&turn, 1, 4);
    if (key == 0x71e819a6) field(&rateScale, 4, 8);
    if (key == 0x5bf7469f) field(&messageGravity_, 4, 16);
}

void HostAirMotionEnv::MsgSend() {
    if (!proc_) throw std::logic_error("air: JumpAction without processor");
    auto& p = *reinterpret_cast<FallProc*>(proc_);
    // Motion's real emitted fields are consumed synchronously. Ported::step applies the resulting mover
    // displacement once after driver/processor updates; no second physical mover step is introduced here.
    struct Calls final : JumpActionEnv {
        HostAirMotionEnv& host;
        FallProc& p;
        uint8_t* mover;
        Calls(HostAirMotionEnv& h, FallProc& p, uint8_t* m) : host(h), p(p), mover(m) {}
        bool ReadField(uint32_t key, void* out, uint32_t size) override {
            const void* source = nullptr;
            uint8_t bit = 0;
            uint32_t expected = 0;
            switch (key) {
                case 0xcb86ef8f: source = &host.res; bit = 1; expected = 12; break;
                case 0xb37847ee: source = &host.facing; bit = 2; expected = 12; break;
                case 0x7a248ff0: source = &host.turn; bit = 4; expected = 1; break;
                case 0x71e819a6: source = &host.rateScale; bit = 8; expected = 4; break;
                case 0x5bf7469f: source = &host.messageGravity_; bit = 16; expected = 4; break;
                default: return false;  // no direction/tilt field in this actual motion message
            }
            if (!(host.messageFields_ & bit)) return false;
            if (size != expected) throw std::logic_error("air: wrong JumpAction read size");
            std::memcpy(out, source, size);
            return true;
        }
        void FacingRates(float scale, const Vec3&) override {
            const Vec3 rates = host.processor_ == Processor::MeleeAir ? MeleeAirFacingRates() :
                host.processor_ == Processor::Fall ? FallFacingRates(p, scale) : JumpFacingRates(p);
            std::memcpy(mover + 0x5c8, &rates, sizeof rates);
        }
        float StateDt() override { return float(msm2::sf(float(host.f_.dt)) * p.dtScale); }
        void Move(const Vec3& disp, const Vec3& facing, uint8_t turn, bool flag) override {
            if (flag) throw std::logic_error("air: unexpected JumpAction mover flag");
            host.res = disp;
            host.facing = facing;
            host.turn = turn;
        }
    } calls(*this, p, const_cast<uint8_t*>(f_.mover));
    // The processor's vf15 on the message: HeroStateAirDodge 0x12be530 / HeroStateJumpDodge 0x12e0bb0 around
    // HeroStateJump's 0x12dc5e0.
    msm2::animgraph::Graph& g = anim_.heroGraph();
    if (processor_ == Processor::AirDodge) {
        struct Vf15 final : AirDodgeVf15Calls {
            std::function<void()> base;
            msm2::animgraph::Graph& g;
            Vf15(std::function<void()> b, msm2::animgraph::Graph& gr) : base(std::move(b)), g(gr) {}
            void JumpVf15() override { base(); }
            bool JumpAction() override { return true; }
            float AnimTime() override { return g.LayerTime(0); }
        } vf15([&] { JumpAction(p, calls); }, g);
        return AirDodgeProcVf15(*reinterpret_cast<AirDodgeProc*>(proc_), vf15);
    }
    if (processor_ == Processor::JumpDodge) {
        JumpProcHost vf15({f_, g, p, {}, {}}, {}, [&] { JumpAction(p, calls); });
        return JumpDodgeProcVf15(*reinterpret_cast<JumpDodgeProc*>(proc_), vf15);
    }
    JumpAction(p, calls);
}

Vec3 HostAirMotionEnv::MoverDisp() {
    return msm2::state::MoverPlanarVelocity(*reinterpret_cast<const msm2::state::MoverStandard*>(f_.mover));
}

Vec3 HostAirMotionEnv::TrackerFacing() { unhosted("0xf30380 tracker facing"); }

// HeroStateFallLocal vf60 0x12d34a0: the hero's AirCombatMotion component (the handle the fall's enter kept, driver +0x3bc) while it lives; 0xfaa7b0 is its end phase: the
// component's own step during the hold, then blended toward the fall's ballistic step (air_combat_host.h endStep).
bool HostAirMotionEnv::HasVertical(uint32_t handle) {
    AirCombatHost* a = AirCombat(f_);
    vertical_ = a && a->image(handle) ? handle : 0;
    return vertical_ != 0;
}

bool HostAirMotionEnv::Vertical(float gravity, float vy, float dt, float* h) {
    AirCombatHost* a = AirCombatAt(f_);
    return a && a->endStep(vertical_, gravity, vy, dt, h);
}

float HostAirMotionEnv::TmTurnScale() { return TmGet<float>(tm_, 0xaf8); }


HostDodge::Frame dodgeFrame(const AirFrame& f, TransitionManager& tm, bool jumpBase, bool dodgeToWall,
                            float heroGravity, float stickMin) {
    return {&tm, f.input, f.mover, f.tracker, f.zipManager, heroGravity, f.swingCfgEc8, stickMin, f.frame, jumpBase,
            dodgeToWall};
}

// ---- AirDriver

AirDriver::AirDriver(const AirTuning& t, float heroGravity, const msm2::state::FallMomentumConfig& momentum,
                     const TrickTuning& trick, TrickAnim& trickAnim, SwingAnim& anim, const uint32_t* animVars)
    : t_(t), heroGravity_(heroGravity), momentum_(momentum), trick_(trick), trickAnim_(trickAnim), anim_(anim),
      fallProc_(anim.heroGraph(), predict_, animVars) {
    std::memcpy(fallImage_, t.fall.proc, sizeof fallImage_);
}

void AirDriver::reset() {
    if (dismountLock_) exitDismount();
    tm_ = {};
    diving_ = false;
    overLedge_ = false;
    windup_ = false;
    meleeMgr_.end(nullptr);  // a hand-back mid-move: the guests' previews go with their next move
    airFire_ = false;
    inFall_ = false;
    inJump_ = false;
    driverLive_ = false;
    dodge_ = Dodge::None;
    hitReact_ = false;
}

void AirDriver::leaveFor(uint32_t driverClass, const AirFrame& f) {
    exitDriver(driverClass, f);
    leaveFall(kStateOther, nullptr, f);
    diving_ = false;  // HeroStateAirDive runs outside the driver; nothing of it to exit (as its fall entry)
    windup_ = false;
    airFire_ = false;
}

void AirDriver::stateChanged(double now) {
    if (driverLive_) throw std::logic_error("air: a state entered with the jump driver not left");
    tm_.stateTime = now;
}

namespace {

void putJumpEnter(const FallData& d, const AirFrame& f) {
    answers::JumpEnter a;
    std::memcpy(a.data, &d, sizeof a.data);
    a.hero = f.xf;
    answers::put(answers::Kind::JumpEnter, &a, sizeof a);
}

// The state class of the driver's jump types.
uint32_t jumpClass(uint32_t type) {
    switch (type) {
        case kJumpSwing:
        case kJumpLaunch: return kStateSwingJump;
        case kJumpOverLedge: return kStateJumpOverLedge;
        case kJumpLedgeDown:
        case kJumpLedgeStepDown:
        case kJumpLedgeHandPlant: return kStateJumpDismount;
        case kJumpAirTrick: return kStateAirTrick2;
        case kJumpMeleeAir: return kStateMeleeAir;
        case kJumpAirFire: return kStateAirFire;
        default: return kStateJump;
    }
}

// The driver ClassInfo of the jump types.
uint32_t jumpLocalClass(uint32_t type) {
    switch (jumpClass(type)) {
        case kStateSwingJump: return kClassSwingJumpLocal;
        case kStateJumpOverLedge: return kClassJumpOverLedgeLocal;
        case kStateJumpDismount: return kClassJumpDismountLocal;
        case kStateAirTrick2: return kClassAirTrick2Local;
        case kStateMeleeAir: return kClassMeleeAirLocal;
        case kStateAirFire: return kClassAirFireLocal;
        default: return kClassJumpLocal;
    }
}

const msm2::state::JumpClass& jumpProcClass(uint32_t type) {
    switch (jumpClass(type)) {
        case kStateAirTrick2: return msm2::state::kHeroStateAirTrick2;
        case kStateMeleeAir: return msm2::state::kHeroStateMeleeAir;
        default: return msm2::state::kHeroStateJump;
    }
}
}  // namespace

// HeroStateAirFire's and its Local's engine calls on the host (msm2/state_air_fire.h): the weapon manager's are AirFireWeapon's, the
// Jump base's the driver's own; what the host has no object for is named at its method.
class AirDriver::AirFireCalls final : public msm2::state::AirFireLocalEnv,
                                      public msm2::state::AirFireProcEnterEnv,
                                      public msm2::state::AirFireProcExitEnv {
public:
    AirFireCalls(AirDriver& d, const AirFrame& f, AirFireWeapon& w) : d_(d), f_(f), w_(w) {}
    const FallData* data = nullptr;           // OnEnter: the request's jump data
    CheckEnv* check = nullptr;                // CheckTransitions: the Jump check's environment
    std::function<bool()> jumpChecks;         // HeroStateJumpLocal's CheckTransitions 0x12e8950
    std::function<void()> jumpExit;           // HeroStateJumpLocal's OnExit
    std::function<void()> jumpProcExit;       // HeroStateJump_OnExit
    std::function<void(float)> driverUpdate;  // batch A: the driver's own update (the Jump motion)

    // ---- AirFireProcEnterEnv
    void OwnerSetMode3() override { w_.ownerState(3); }
    void OwnerSetMode1() override { w_.ownerOverride(1); }
    void SetTag(uint32_t var, uint32_t tag) override { d_.anim_.heroGraph().SetTag(var, tag); }  // 0x28ce990([cache+0x50], ..)
    // 0xfbb0a0([cache+0x1f0], s): the graph tag kCombatLocation and the WAM user's +0x124.
    void SetStance(uint32_t s) override {
        d_.anim_.heroGraph().SetTag(0x3b8958d4, s);
        std::memcpy(reinterpret_cast<uint8_t*>(&f_.hooks->wam().user()) + 0x124, &s, 4);
    }
    void JumpProcOnEnter() override { d_.jumpProcEnter(*data, f_); }
    void SetGraphSpeed(float s) override { d_.anim_.heroGraph().SetRate(s, 0); }  // 0x28ce590([cache+0x50], s, 0)
    // ---- AirFireProcExitEnv
    void JumpProcOnExit() override { jumpProcExit(); }
    bool HasOwner() override { return true; }
    void OwnerClear() override { w_.ownerClear(); }
    // ---- AirFireLocalEnv
    uint32_t Charges() override { return w_.charges(); }
    uint32_t StepCount() override { return uint32_t(d_.anim_.airFireSteps().size()); }  // HeroGadgetConfig; no HeroAirFireDataOverrideArray on the host
    msm2::state::AirFireStep Step(uint32_t i) override { return d_.anim_.airFireSteps()[i]; }
    void JumpInit() override {}  // the kind's image is the state after its base init
    uint32_t HandleId(const uint8_t* h) override {
        uint32_t id;
        std::memcpy(&id, h, 4);
        return id;
    }
    Vec3 ActorForward() override { return row(f_.xf, 2); }
    void JumpOnEnter() override { d_.driverEnter(*data, f_); }
    void PickerSet() override {}      // [cache+0x208] 0xfc6630: the lock-on picker (not hosted)
    void Cache110Range() override {}  // no camera group [cache+0x110] on the host's hero
    void Listen() override {}         // the WeaponFiredEvent listener: the weapon's fire calls AirDriver::airFireEvent
    void JumpOnExit() override { jumpExit(); }
    bool HasManager() override { return true; }
    void ManagerExit() override { w_.managerExit(); }
    bool HasCache208() override { return false; }
    void Cache208Exit() override {}
    bool HasCache178() override { return true; }  // [cache+0x178]: its air assist is the weapon side's (AirFireWeapon)
    void Cache178Exit() override { w_.slowMotionEnd(); }
    void Cache110Exit() override {}
    bool HasCamera() override { return false; }  // the camera's focus entities (+0x1a8 / +0x1ac): none on the host
    uint32_t CameraHandle(int) override { return 0; }
    uint64_t Entity(uint32_t) override { return 0; }  // TM +0x698 requests a null entity handle: the state never has a target
    uint64_t FocusComponent(uint64_t) override { return 0; }
    void FocusRelease(uint64_t) override {}
    void FocusSet(uint64_t) override {}
    void Cache178Set() override { w_.slowMotion(); }
    bool ManagerFiringOver() override { return w_.firingOver(); }
    float TimeInState() override { return static_cast<float>(f_.now - d_.drv().enterTime); }
    bool Tm688() override { return check->Tm688(); }
    bool JumpChecks() override { return jumpChecks(); }
    bool JumpVf26() override { return check->jumpLanding(); }
    bool JumpVf29() override { return check->jumpFall(); }
    float MoverF6dc() override {
        float v;
        std::memcpy(&v, f_.mover + 0x6dc, 4);
        return v;
    }
    float JumpGravity() override { return d_.heroGravity_; }
    // The shot's slow motion: record `a` of the hero's time scale manager [cache+0xb0] (vf60 asks 4, the air assist's) and the hero's own scale.
    bool Cache0xb0(uint32_t a) override {
        if (a != 4) throw std::logic_error("air fire: a time scale record other than the air assist's");
        return w_.slowMotionRunning();
    }
    float ActorTimeScale() override { return w_.actorTimeScale(); }
    void BaseGravity(Vec3*, float) override { throw std::logic_error("air fire: the base gravity is the air motion's vf60 slot"); }
    bool EntityPosition(uint64_t, Vec3*) override { return false; }
    Vec3 ActorPosition() override { return row(f_.xf, 3); }
    bool OwnerFlag() override { return w_.firingActive(); }
    void DriverUpdate(float dt) override { driverUpdate(dt); }

private:
    AirDriver& d_;
    const AirFrame& f_;
    AirFireWeapon& w_;
};

void AirDriver::enterAirFire(const AirFrame& f, AirHooks& hooks) {
    const msm2::state::AirFireData& req = hooks.airFireRequest();
    FallData d{};
    static_assert(sizeof d == sizeof req.raw);
    std::memcpy(&d, req.raw, sizeof d);
    AirFireWeapon& w = hooks.airFireWeapon();
    // The requesting state's OnExits (the driver's, then the processor's), then the new state.
    begin(kJumpAirFire, false, f, 0, 0, &d);
    std::memset(drv_ + 0x3a0, 0, sizeof drv_ - 0x3a0);  // the tail past the HeroStateJumpLocal record is AirFire's
    std::memset(proc_ + 0x498, 0, sizeof proc_ - 0x498);
    airFire_ = true;
    weapon_ = &w;
    AirFireCalls calls(*this, f, w);
    calls.data = &d;
    auto& l = as<msm2::state::AirFireLocal>();
    msm2::state::AirFireLocalInit(l, calls);                          // vf10 0x1221660
    msm2::state::AirFireLocalOnEnter(l, req.raw, calls);              // vf11 0x1221690 (around HeroStateJumpLocal_OnEnter)
    msm2::state::AirFireProcOnEnter(reinterpret_cast<FallProc*>(proc_)->flags474, calls);  // processor vf11 0x1221130
    w.entered();
}

void AirDriver::airFireEvent(AirFireWeapon& weapon) {
    if (!airFire_) return;
    // The camera's focus entities have no objects on the host; the air assist of [cache+0x178] is the weapon side's.
    struct Calls final : msm2::state::AirFireEventEnv {
        AirFireWeapon& w;
        explicit Calls(AirFireWeapon& weapon) : w(weapon) {}
        uint32_t CameraHandle(int) override { return 0; }
        uint64_t Entity(uint32_t) override { return 0; }
        uint64_t FocusComponent(uint64_t) override { return 0; }
        void Cache178Set() override { w.slowMotion(); }
        void FocusSet(uint64_t) override {}
    } calls(weapon);
    msm2::state::AirFireLocalEvent(as<msm2::state::AirFireLocal>(), calls);
}

// HeroStateMeleeAir's processor OnExit 0x12439e0, its loop over the targets (+0x49c, count +0x4a4): a target's BotStateKnockUpCommunicator is let go
// (0x848ef0; found, not added). The host's lines (the function is not ported).
static void MeleeAirReleaseTargets(const uint8_t* proc, AirHooks& hooks) {
    MeleeGuests* gs = hooks.meleeGuests();
    if (!gs) return;
    int32_t n;
    std::memcpy(&n, proc + 0x4a4, 4);
    for (int32_t i = 0; i < n; ++i) {
        uint32_t target;
        std::memcpy(&target, proc + 0x49c + 4 * size_t(i), 4);
        if (hooks.wam().actorOf(target)) gs->knockUpHero(hooks.wam().pedOf(target), MeleeGuests::KnockUpCall::Release, 0.0f);
    }
}

void AirDriver::leaveFall(uint32_t next, const FallData* nextData, const AirFrame& f) {
    if (inJump_) {
        auto& p = *reinterpret_cast<FallProc*>(proc_);
        const bool toDodgeToWall = next == kStateDodgeToWall;
        std::function<void()> vf38;
        if (dodge_ == Dodge::Air) {
            vf38 = [&] {  // vf38 0x12be850 (JumpOnExit calls it unless the next state is HeroStateDodgeToWall)
                AirProcHost calls({f, anim_.heroGraph(), p, {}, {}});
                AirDodgeProcEnd(*reinterpret_cast<const AirDodgeProc*>(proc_), toDodgeToWall, calls);
            };
        } else if (dodge_ == Dodge::Jump) {
            vf38 = [&] {  // vf38 0x12e0e70
                JumpProcHost calls({f, anim_.heroGraph(), p, {}, {}}, {});
                JumpDodgeProcVf38(next != 0, next == kStateJumpDodgeLand, calls);
            };
        }
        const auto baseExit = [&] {
            fallProc_.jumpExit(p, next, nextData, f, tm_, vf38);
            inJump_ = false;
        };
        if (hitReact_) {  // OnExit 0x12c09e0
            struct Calls final : AirHitReactProcExitCalls {
                const std::function<void()>& exit;
                const msm2::animgraph::Graph& g;
                bool recover;
                AirHooks& h;
                Calls(const std::function<void()>& x, const msm2::animgraph::Graph& gr, bool r, AirHooks& hk)
                    : exit(x), g(gr), recover(r), h(hk) {}
                void JumpOnExit() override { exit(); }
                void ActorFlag11Clear() override {}  // the damage component's flag 0x11 (ActorFlag11): no reader hosted
                bool NextIsRecover() override { return recover; }
                bool CurrentClip(uint32_t* id) override {
                    const msm2::animgraph::Instance* c = g.Current(0);
                    if (!c) return false;
                    *id = c->cls->hash();
                    return true;
                }
                void CameraGroupLeave() override {}  // no camera group [cache+0x110] on the host's hero
                void Targeting2c8(bool) override {}  // no [cache+0x2c8] component on the host's hero
                void Actor9d8840() override {}       // the actor's damage component: GTA's on the host
                void MacroClear(uint32_t) override {}  // Ported::macro() answers the state's macro bits
                void BodySizeClear() override { h.bodySizeClear(); }  // 0x10ba890([cache+0xf0])
            };
            const std::function<void()> exit = baseExit;
            const bool recover = next == kStateReactRecover;
            Calls calls(exit, anim_.heroGraph(), recover, *f.hooks);
            const uint8_t* nextRequest =
                recover ? reinterpret_cast<const uint8_t*>(&std::get<ReactRecoverRequest>(landing_.data)) : nullptr;
            AirHitReactProcOnExit(nextRequest, calls);
            hitReact_ = false;
        } else switch (dodge_) {
            case Dodge::Traversal: {
                TraversalProcHost calls({f, anim_.heroGraph(), p, {}, baseExit});
                DodgeProcOnExit(*reinterpret_cast<const DodgeProcTail*>(proc_ + 0x498), calls);
                break;
            }
            case Dodge::Air: {
                AirProcHost calls({f, anim_.heroGraph(), p, {}, baseExit});
                AirDodgeProcOnExit(*reinterpret_cast<const AirDodgeProc*>(proc_), calls);
                break;
            }
            case Dodge::Jump: {
                JumpProcHost calls({f, anim_.heroGraph(), p, {}, baseExit}, {});
                JumpDodgeProcOnExit(*reinterpret_cast<const JumpDodgeProc*>(proc_), calls);
                break;
            }
            case Dodge::None:
                if (airFire_) {  // HeroStateAirFire's processor OnExit 0x12211e0 around HeroStateJump_OnExit
                    AirFireCalls calls(*this, f, *weapon_);
                    calls.jumpProcExit = baseExit;
                    msm2::state::AirFireProcOnExit(calls);
                    break;
                }
                baseExit();
                // HeroStateMeleeAir's processor OnExit 0x12439e0 (not ported: the host's lines) after HeroStateJump_OnExit: its manager
                // removed (0x29bd730 on +0x498), the melee manager's move end 0x10b81f0, each target's BotStateKnockUpCommunicator let go
                // (0x848ef0 on the targets of +0x49c that have one; the driver's OnExit 0x1244da0 does the same for its first target +0x3ac).
                // Not hosted: 0x1244230 (the character controller's ignores), the event 0x791ccfa8, the anim's reset 0x28cb150.
                // [cache+0x228]'s 0x10537b0 is the air combat helper's exit (air_combat_host.h).
                if (windup_) {
                    if (AirCombatHost* a = AirCombatAt(f)) a->exit();
                    const MeleeManager::Frame mf{f.xf, f.dt, &anim_, f.hooks->meleeGuests()};
                    meleeMgr_.end(&mf);
                    f.hooks->wam().endMove();
                    MeleeAirReleaseTargets(proc_, *f.hooks);
                }
                break;
        }
        dodge_ = Dodge::None;
    }
    if (!inFall_) return;
    auto& p = *reinterpret_cast<FallProc*>(proc_);
    fallProc_.exit(p, next, nextData, f, tm_);
    std::memcpy(fallImage_, proc_, sizeof fallImage_);
    inFall_ = false;
}

void AirDriver::exitDriver(uint32_t next, const AirFrame& f) {
    if (!driverLive_) return;
    driverLive_ = false;
    DriverExitEnv env(next, f);
    // STAND-IN: [cache+0xd0] +0x744, [cache+0xd8] +0x870 and HeroCameraManager +0x1302 are not modelled by the host
    // (nothing it runs reads them); the moving-surface landing event has no listener.
    const AirExitObjects o{nullptr, nullptr, &anim_.heroGraph().flags48, nullptr,
                           reinterpret_cast<TraversalTrackerExit*>(f.tracker),
                           reinterpret_cast<uint8_t*>(&tm_) + 0xae0, false, f.lifts != nullptr, nullptr, &f.xf};
    const std::function<void()> jumpExit = [&] { JumpDriverOnExit(as<FallDriver>(), next, o, env); };
    if (fall_) {
        FallDriverOnExit(as<FallDriver>(), next, o, env);
    } else if (hitReact_) {  // OnExit 0x12c13f0
        struct Calls final : AirHitReactExitCalls {
            const std::function<void()>& exit;
            AirHooks& h;
            Calls(const std::function<void()>& x, AirHooks& hk) : exit(x), h(hk) {}
            void JumpOnExit() override { exit(); }
            void TargetingClear() override { h.dodgeWallClear(); }
            void CameraGroupLeave() override {}  // no camera group [cache+0x110] on the host's hero
        } calls(jumpExit, *f.hooks);
        AirHitReactOnExit(calls);
    } else if (dodge_ == Dodge::Traversal) {
        struct Calls final : DodgeLeaveCalls {
            const std::function<void()>& exit;
            const AirFrame& f;
            Calls(const std::function<void()>& x, const AirFrame& fr) : exit(x), f(fr) {}
            void JumpOnExit() override { exit(); }
            void CameraHintClear() override { std::memset(f.camMgr + 0x14c, 0, 0x10); }
            void HunterVelocityOverride() override { f.hunter->velocityOverrideOn(); }
        } calls(jumpExit, f);
        DodgeOnExit(calls);
    } else if (dodge_ == Dodge::Air) {
        struct Calls final : AirDodgeExitCalls {
            const std::function<void()>& exit;
            AirHooks& h;
            Calls(const std::function<void()>& x, AirHooks& hk) : exit(x), h(hk) {}
            void Cache1e8Exit() override {}
            void Cache258Clear() override { h.dodgeWallClear(); }  // targeting +0x1503e = 0
            void Cache208Exit() override {}
            void Cache178Exit() override {}
            void JumpOnExit() override { exit(); }
        } calls(jumpExit, *f.hooks);
        AirDodgeOnExit(*reinterpret_cast<const AirDodgeTail*>(drv_ + 0x3a0), calls);
    } else if (dodge_ == Dodge::Jump) {
        struct Calls final : JumpDodgeExitCalls {
            const std::function<void()>& exit;
            Calls(const std::function<void()>& x) : exit(x) {}
            void Cache1e8Exit() override {}
            void Cache208Exit() override {}
            void Cache138Unmark() override {}
            void Cache1a8Release() override {}
            uint64_t Entity(uint32_t) override { return 0; }
            void TargetRelease(uint64_t) override { throw std::logic_error("JumpDodge OnExit: a target"); }
            void TimescaleEnd() override {}
            void Cache178Exit() override {}
            void RemoveCushion() override {}
            void JumpOnExit() override { exit(); }
        } calls(jumpExit);
        JumpDodgeOnExit(*reinterpret_cast<const JumpDodgeTail*>(drv_ + 0x3a0), next == kClassJumpDodgeLandLocal, calls);
    } else if (airFire_) {  // HeroStateAirFireLocal OnExit 0x1221800 around the Jump driver's
        AirFireCalls calls(*this, f, *weapon_);
        calls.jumpExit = jumpExit;
        msm2::state::AirFireLocalOnExit(as<msm2::state::AirFireLocal>(), next, calls);
    } else {
        jumpExit();
    }
    if (tricking_) exitTrick(f);
    if (overLedge_) exitOverLedge();
    if (dismountLock_) exitDismount();
}

uint32_t AirDriver::resultClass(Result r, bool sling) const {
    switch (r) {
        case Result::Swing: return kClassSwingLocal;
        case Result::Land:
            switch (landing_.data.index()) {
                case 0: return kClassRollLandLocal;  // AnimMotionData
                case 1: return kClassJumpLandLocal;
                case 2: return kClassJumpLandIdleLocal;
                case 3: return kClassJumpDodgeLandLocal;
                default: return kClassReactRecoverLocal;
            }
        case Result::DodgeToWall: return kClassDodgeToWallLocal;
        case Result::Zip: return sling ? kClassAutoLaunchSlingLocal : kClassWebZipLocal;
        case Result::Glide: return kClassWingsuitGlideLocal;
        case Result::PointLaunch: return kClassZipToPointLaunchLocal;
        case Result::LedgeCrest: return kClassLedgeCrestLocal;
        case Result::WallRun: return kClassWallRunMoveLocal;
        case Result::WallCrawl: return kClassWallCrawlEnterLocal;
        case Result::Perch: return kClassPerchEnterLocal;
        case Result::SwingKick: return kClassMeleeTweakSyncLocal;
        case Result::MeleeSynced: return msm2::state::kMeleeSyncedLocalClass;
        case Result::SprintMount: return kClassSprintMountLocal;
        case Result::LedgeGrab: return kClassScaledAnimToLedgeLocal;
        case Result::WallFlop: return kClassWallFlopLocal;
        case Result::WebStrike: return 0xb23f3a0;  // HeroStateWebLineFireLocal
        case Result::None: break;
    }
    throw std::logic_error("air: no state for result None");
}

void AirDriver::begin(uint32_t type, bool fall, const AirFrame& f, uint32_t nextDriver, uint32_t nextProc,
                      const FallData* nextData) {
    exitDriver(nextDriver ? nextDriver : fall ? kClassFallLocal : jumpLocalClass(type), f);
    f.camTarget->stateChange();
    if (!fall) leaveFall(nextProc ? nextProc : jumpClass(type), nextData, f);
    kind_ = &t_.kind(type);
    std::memcpy(drv_, kind_->drv, sizeof kind_->drv);
    std::memset(drv_ + sizeof kind_->drv, 0, sizeof drv_ - sizeof kind_->drv);
    std::memcpy(proc_, fall ? fallImage_ : kind_->proc, sizeof kind_->proc);
    std::memset(proc_ + sizeof kind_->proc, 0, sizeof proc_ - sizeof kind_->proc);
    as<msm2::state::AirDriver>().enterTime = f.now;
    reinterpret_cast<JumpProcessor*>(proc_)->start = row(f.xf, 3);
    fall_ = fall;
    diving_ = false;
    tricking_ = false;
    overLedge_ = false;
    windup_ = false;
    airFire_ = false;
    dodge_ = Dodge::None;
    hitReact_ = false;
    driverLive_ = true;
    tm_.stateTime = f.now;
}

void AirDriver::driverEnter(const FallData& d, const AirFrame& f) {
    putJumpEnter(d, f);
    JumpEnterGlobals eg{obj_.carry, ag_.airTime};
    EnterEnv env(tm_, f, obj_, eg, ag_.facingBlend);
    if (fall_) {
        FallOnEnter(as<FallDriver>(), d, env);
        fallProc_.enter(*reinterpret_cast<FallProc*>(proc_), d, f, tm_);
        inFall_ = true;
    } else {
        JumpOnEnter(as<FallDriver>(), d, env);
    }
    obj_.carry = eg.carry;
    ag_.airTime = eg.lead;
}

void AirDriver::onEnter(const FallData& d, const AirFrame& f) {
    driverEnter(d, f);
    if (!fall_) jumpProcEnter(d, f);
}

void AirDriver::enterDodge(const DodgeStateRequest& request, const AirFrame& f) {
    FallData data{};
    std::memcpy(&data, request.bytes, sizeof data);
    const uint8_t* bytes = request.bytes;
    switch (request.kind) {
        case DodgeStateRequest::Kind::Traversal:
            begin(data.type, false, f, kClassTraversalDodgeLocal, kStateTraversalDodge, &data);
            kind_ = &t_.traversalDodge;
            break;
        case DodgeStateRequest::Kind::Air:
            begin(data.type, false, f, kClassAirDodgeLocal, kStateAirDodge, &data);
            kind_ = &t_.airDodge;
            break;
        case DodgeStateRequest::Kind::Jump:
            begin(data.type, false, f, kClassJumpDodgeLocal, kStateJumpDodge, &data);
            kind_ = &t_.kind(data.type);  // jumpDodge (0x22), jumpDodgeWall (0x21, 0x23)
            break;
    }
    // begin() took the images of the jump type's kind; the dodge's own state objects replace them.
    std::memcpy(drv_, kind_->drv, sizeof kind_->drv);
    std::memset(drv_ + sizeof kind_->drv, 0, sizeof drv_ - sizeof kind_->drv);
    std::memcpy(proc_, kind_->proc, 0x498);
    std::memset(proc_ + 0x498, 0, sizeof proc_ - 0x498);
    as<msm2::state::AirDriver>().enterTime = f.now;
    reinterpret_cast<JumpProcessor*>(proc_)->start = row(f.xf, 3);
    dodge_ = request.kind == DodgeStateRequest::Kind::Traversal ? Dodge::Traversal
             : request.kind == DodgeStateRequest::Kind::Air     ? Dodge::Air
                                                                : Dodge::Jump;
    std::memcpy(dodgeRequest_, request.bytes, sizeof dodgeRequest_);
    const std::function<void()> driverJump = [&] { driverEnter(data, f); };
    auto& proc = *reinterpret_cast<FallProc*>(proc_);
    const DodgeProcCtx ctx{f, anim_.heroGraph(), proc, [&] { jumpProcEnter(data, f); }, {}};
    switch (dodge_) {
        case Dodge::Traversal: {
            struct Calls final : DodgeEnterCalls {
                const std::function<void()>& enter;
                const AirFrame& frame;
                Calls(const std::function<void()>& e, const AirFrame& fr) : enter(e), frame(fr) {}
                void JumpOnEnter() override { enter(); }
                void TrackerFallMode0() override { msm2::tracker::SetFallMode(*frame.tracker, *frame.trackerHost, 0, 0, false); }
                msm2::zip::WebZipManager& ZipManager() override { return *frame.zipManager; }
            } calls(driverJump, f);
            DodgeOnEnter(drv_[0x362], *reinterpret_cast<DodgeTail*>(drv_ + 0x3a0), bytes, calls);
            TraversalProcHost proc(ctx);
            DodgeProcOnEnter(reinterpret_cast<FallProc&>(proc_).leanAnim, *reinterpret_cast<DodgeProcTail*>(proc_ + 0x498),
                             bytes, proc);
            break;
        }
        case Dodge::Air: {
            struct Calls final : AirDodgeEnterCalls {
                const std::function<void()>& enter;
                const AirFrame& frame;
                Calls(const std::function<void()>& e, const AirFrame& fr) : enter(e), frame(fr) {}
                uint32_t HandleId(const uint8_t* h) override { return DodgeProcCtx::handleId(h); }
                void JumpOnEnter() override { enter(); }
                const DodgeAirEntry* DataOf(uint32_t type) override {
                    return &static_cast<const DodgeAirEntry&>(frame.dodge->config().entry(int32_t(type)));
                }
                uint64_t Entity(uint32_t) override { return 0; }
                Vec3 Forward() override { return row(frame.xf, 2); }
                Vec3 Position() override { return row(frame.xf, 3); }
                Vec3 EntityPos(uint64_t) override { throw std::logic_error("AirDodge OnEnter: a target"); }
                void Cache1e8Enter() override {}
                void TrackerFallMode0() override { msm2::tracker::SetFallMode(*frame.tracker, *frame.trackerHost, 0, 0, false); }
                void Cache208Enter() override {}
            } calls(driverJump, f);
            AirDodgeOnEnter(as<AirMotionDriver>(), *reinterpret_cast<AirDodgeTail*>(drv_ + 0x3a0), bytes, calls);
            AirProcHost proc(ctx);
            AirDodgeProcOnEnter(*reinterpret_cast<AirDodgeProc*>(proc_), bytes, proc);
            break;
        }
        case Dodge::Jump: {
            struct Calls final : JumpDodgeEnterCalls {
                const std::function<void()>& enter;
                const AirFrame& frame;
                Calls(const std::function<void()>& e, const AirFrame& fr) : enter(e), frame(fr) {}
                const DodgeJumpEntry* DataOf(uint8_t type) override {
                    return &static_cast<const DodgeJumpEntry&>(frame.dodge->config().entry(type));
                }
                void JumpOnEnter() override { enter(); }
                void AddCushion() override {}
                Vec3 Params128() override { return frame.dodge->config().jumpOffYank; }
                Vec3 Forward() override { return row(frame.xf, 2); }
                void Cache1e8Enter() override {}
                void Cache208Enter() override {}
                void Cache138Mark() override {}
            } calls(driverJump, f);
            JumpDodgeOnEnter(as<AirMotionDriver>(), *reinterpret_cast<JumpDodgeTail*>(drv_ + 0x3a0), bytes, calls);
            JumpProcHost proc(ctx, {});
            JumpDodgeProcOnEnter(*reinterpret_cast<JumpDodgeProc*>(proc_), bytes, proc);
            break;
        }
        case Dodge::None: throw std::logic_error("air: a dodge request without a dodge");
    }
}

void AirDriver::jumpProcEnter(const FallData& d, const AirFrame& f) {
    inJump_ = true;
    std::function<void()> vf37;
    auto& p = *reinterpret_cast<FallProc*>(proc_);
    if (dodge_ == Dodge::Traversal)
        vf37 = [&] {  // vf37 0x1388160 (vf39 9)
            TraversalProcHost calls({f, anim_.heroGraph(), p, {}, {}});
            DodgeProcStart(*reinterpret_cast<const DodgeProcTail*>(proc_ + 0x498), calls);
        };
    else if (dodge_ == Dodge::Air)
        vf37 = [&] {  // vf37 0x12be590
            AirProcHost calls({f, anim_.heroGraph(), p, {}, {}});
            AirDodgeProcStart(*reinterpret_cast<const AirDodgeProc*>(proc_), calls);
        };
    else if (dodge_ == Dodge::Jump)  // HeroStateJump vf37 0x12de090 with vf39 0x12e0e50
        vf37 = [&] { f.dodge->jumpStart(f.now, JumpDodgeProcVf39(*reinterpret_cast<const JumpDodgeProc*>(proc_)), p.dir); };
    fallProc_.jumpEnter(p, d, f, tm_, jumpProcClass(d.type), std::move(vf37));
}

void AirDriver::enterHitReact(const AirHitReactBytes& request, const AirFrame& f) {
    FallData data{};
    std::memcpy(&data, request, sizeof data);
    if (data.type != kJumpHitReact) throw std::logic_error("air: an air hit react request of jump type " +
                                                           std::to_string(data.type));
    begin(data.type, false, f, kClassAirHitReactLocal, kStateAirHitReact, &data);
    // The tails past the HeroStateJumpLocal record (+0x3a0) and the HeroStateJump processor (+0x498) are the
    // OnEnters'.
    std::memset(drv_ + 0x3a0, 0, sizeof drv_ - 0x3a0);
    std::memset(proc_ + 0x498, 0, sizeof proc_ - 0x498);
    hitReact_ = true;
    struct Calls final : AirHitReactEnterCalls {
        AirDriver& o;
        const FallData& d;
        const AirFrame& f;
        Calls(AirDriver& a, const FallData& dd, const AirFrame& fr) : o(a), d(dd), f(fr) {}
        void JumpOnEnter() override { o.driverEnter(d, f); }
        const Mat4& Transform() override { return f.xf; }
        uint32_t ConfigId() override { return 0; }  // only ConfigLookup reads it, whose results are unused
        uint32_t HandleId(const uint8_t* handle) override {
            uint32_t id;
            std::memcpy(&id, handle, 4);
            return id;
        }
        void TargetingArm(const uint8_t* bytes) override {
            DodgeWallConfig c;
            std::memcpy(&c, bytes, 0x20);
            c.lookAhead = -1.0f;
            std::memcpy(&c.flag0, bytes + 0x24, 4);
            f.hooks->dodgeWallArm(c);
        }
        void CameraGroup() override {}  // no camera group [cache+0x110] on the host's hero
        const HeroReactConfig& ReactConfig() override { return f.hooks->reactConfig(); }
        void DodgeReset() override { f.dodge->hitReset(); }
        // The landing damage 0x12c2100 listener: LandingDamage (vf28) sends nothing without a custom value (c6).
        void ListenDamage() override {}
    } calls(*this, data, f);
    AirHitReactOnEnter(as<AirMotionDriver>(), hitTail(), request, calls);
    struct ProcCalls final : AirHitReactProcEnterCalls {
        AirDriver& o;
        const FallData& d;
        const AirFrame& f;
        msm2::animgraph::Graph& g;
        ProcCalls(AirDriver& a, const FallData& dd, const AirFrame& fr, msm2::animgraph::Graph& gr)
            : o(a), d(dd), f(fr), g(gr) {}
        void GraphRestart() override { g.Restart(0); }
        void ActorFlag11() override {}  // 0xf12750(actor, 0x11, ...): the damage component's flag, no reader hosted
        void KnockdownComponent() override {}  // the actor's component 0xb1f1400: none on the host's hero
        void SetGraphInt(uint32_t name, int32_t value) override { g.SetVarInt(name, value); }
        void SetGraphVar(uint32_t name, uint32_t value) override { g.SetTag(name, value); }
        // 0xfbb0a0([cache+0x1f0], value): the graph tag kCombatLocation 0x3b8958d4 and the WAM user's +0x124.
        void CombatLocation(uint32_t value) override {
            g.SetTag(0x3b8958d4, value);
            std::memcpy(reinterpret_cast<uint8_t*>(&f.hooks->wam().user()) + 0x124, &value, 4);
        }
        void MacroSet(uint32_t) override {}  // Ported::macro() answers the state's macro bits
        void JumpOnEnter() override { o.jumpProcEnter(d, f); }
        void CameraGroupEnter(const uint8_t*) override {}  // no camera group [cache+0x110] on the host's hero
        void Targeting2c8(bool) override {}  // no [cache+0x2c8] component on the host's hero
        void StartedEvent(int32_t) override {}  // event 0xe7481ee0: no hosted receiver
        void BodySize() override { f.hooks->bodySize(7); }  // 0x107c610 mode 7: kAirHitReact
        void Listen() override {}  // 0x12c0f50 is an empty handler
    } proc(*this, data, f, anim_.heroGraph());
    AirHitReactProcOnEnter(hitProcTail(), request, msm2::assets::NameHash("Direction"), proc);
}

void AirDriver::enterSwingJump(const SwingJumpRequest& r, const AirFrame& f) {
    FallData d;
    std::memcpy(&d, t_.kind(r.type).data, sizeof d);
    d.anim = r.anim;
    d.f30 = r.hash30;
    d.dir = r.dir;
    d.vy = r.vy;
    d.hspeed = r.hspeed;
    d.gravity = r.gravity;
    d.jumpGravity = r.jumpGravity;
    d.f74 = r.f74;
    d.f78 = r.blend;
    d.f7c = r.f7c;
    d.f80 = r.f80;
    d.f84 = r.f84;
    d.type = r.type;
    d.flags = r.flags;
    d.trk97 = r.trk97;
    d.fa0 = r.fa0;
    begin(r.type, false, f, 0, 0, &d);
    onEnter(d, f);
}

FallData AirDriver::jumpTemplate(uint32_t type) const {
    FallData d;
    std::memcpy(&d, t_.kind(type).data, sizeof d);
    return d;
}

void AirDriver::enterJumpData(uint32_t type, const FallData& d, const AirFrame& f) {
    begin(type, false, f, 0, 0, &d);
    onEnter(d, f);
}

void AirDriver::enterOverLedge(const HostOverLedge& ol, const AirFrame& f, msm2::ledge::RefLookup& ledges,
                               HostCamera& camera, uint8_t* camMgr) {
    const msm2::state::OverLedgeData& req = ol.request();
    FallData d;
    std::memcpy(&d, &req, sizeof d);
    begin(d.type, false, f, 0, 0, &d);
    onEnter(d, f);
    OverLedgeEnter calls(ledges, camera, *f.camTarget, camMgr, f.now);
    msm2::state::OverLedgeEnterTail(as<FallDriver>(), overLedgeTail(), req, calls);
    const uint32_t entity = calls.ResolveHandle(req.handle);
    overLedgeLine() = msm2::state::OverLedgeLineEnter(calls.BuildLedgeRef(req.handle, req.t, req.flag != 0), entity,
                                                      calls.PlatformTransform(entity));
    ledges_ = &ledges;
    if (ol.kind() == HostOverLedge::Kind::TopCrest)
        msm2::state::TopCrestEnterTail(overLedgeTail(), *reinterpret_cast<msm2::state::TopCrestTail*>(drv_ + 0x498));
    overLedge_ = true;
    camMgr_ = camMgr;
}

void AirDriver::jumpLines(const AirFrame& f) {
    struct Far final : msm2::state::JumpFarEnd {
        AirDriver& d;
        const AirFrame& f;
        Far(AirDriver& d, const AirFrame& f) : d(d), f(f) {}
        void FarEnd(Vec3* at, uint32_t* entity) override {
            if (!d.overLedge_) {
                *at = msm2::state::JumpFarEndPoint(f.xf);
                *entity = 0;
                return;
            }
            const msm2::state::OverLedgeLine& l = d.overLedgeLine();
            msm2::state::EntityTransform t;
            *at = msm2::state::OverLedgeFarEndPoint(l, LedgeEntityTransform(*d.ledges_, l.entity, t));
            *entity = l.entity;
        }
    } far(*this, f);
    msm2::state::JumpVf35(*reinterpret_cast<FallProc*>(proc_), anim_.heroGraph().LayerTime(0), *f.lines, far);
}

void AirDriver::enterDismount(const FallData& req, const AirFrame& f, msm2::abilitylock::Lock& lock) {
    begin(req.type, false, f, 0, 0, &req);
    putJumpEnter(req, f);
    JumpEnterGlobals eg{obj_.carry, ag_.airTime};
    EnterEnv env(tm_, f, obj_, eg, ag_.facingBlend);
    HostDismount::enter(
        req, dismountTail(), tm_, anim_.heroGraph(), lock, f.now, f.dt,
        [&] { JumpOnEnter(as<FallDriver>(), req, env); }, [&] { jumpProcEnter(req, f); });
    obj_.carry = eg.carry;
    ag_.airTime = eg.lead;
    dismountLock_ = &lock;
}

void AirDriver::exitDismount() {
    HostDismount::exit(dismountTail(), *dismountLock_);
    dismountLock_ = nullptr;
}

void AirDriver::exitOverLedge() {
    HostOverLedge::exit(overLedgeTail(), camMgr_, [] {});
    overLedge_ = false;
}

void AirDriver::enterFall(const AirFrame& f, const FallRequest* req) {
    FallStartEnv env(t_, heroGravity_, *f.tracker);
    FallData tmpl;
    std::memcpy(&tmpl, t_.fall.data, sizeof tmpl);
    TransitionFall(tm_, f.vel, true, req, *reinterpret_cast<const TransitionFallMover*>(f.mover), tmpl.typeId, env);
    if (dodging()) exitDriver(kClassFallLocal, f);
    leaveFall(kStateFall, &env.data, f);
    begin(kJumpFall, true, f);
    onEnter(env.data, f);
}

bool AirDriver::fallTaken(const AirFrame& f, const FallRequest* req, bool force) {
    FallStartEnv env(t_, heroGravity_, *f.tracker);
    FallData tmpl;
    std::memcpy(&tmpl, t_.fall.data, sizeof tmpl);
    return TransitionFall(tm_, f.vel, force, req, *reinterpret_cast<const TransitionFallMover*>(f.mover), tmpl.typeId,
                          env);
}

void AirDriver::enterTrick(const AirFrame& f) {
    const msm2::abilities::AirTrickData req = trick_.request();
    FallData d{};
    std::memcpy(&d, &req, offsetof(msm2::abilities::AirTrickData, fa0));
    begin(kJumpAirTrick, false, f, 0, 0, &d);
    onEnter(d, f);
    TrickEnterEnv env(f, obj_);
    msm2::abilities::AirTrickEnterTail(as<msm2::abilities::AirTrickLocal>(), req, env);
    trick_.enterProcessor(proc_, req, tm_, trickFrame(f), trickAnim_);
    tricking_ = true;
}

namespace {
FrameClock frameClock(const AirFrame& f);
constexpr uint32_t kMeleeJump = 0xd69724b0;  // the jump action (HeroButtonCache)
// HeroStateMeleeAir processor OnEnter 0x1242f30's callees (msm2/state_melee_air_enter.h) on the host.
class MeleeAirEnterHost final : public msm2::state::MeleeAirEnterEnv {
public:
    MeleeAirEnterHost(const AirFrame& f, AirHooks& h, msm2::animgraph::Graph& g, uint32_t& animFlags,
                      std::function<void()> jumpOnEnter, MeleeManager& mgr, SwingAnim& anim)
        : f_(f), h_(h), g_(g), animFlags_(animFlags), jump_(std::move(jumpOnEnter)), mgr_(mgr), anim_(anim) {}
    const uint8_t* MoveOf(uint32_t handle) override { return reinterpret_cast<const uint8_t*>(h_.wam().move(handle)); }
    uint64_t Actor(uint32_t handle) override { return h_.wam().actorOf(handle); }
    const uint8_t* Transform(uint64_t a) override { return reinterpret_cast<const uint8_t*>(h_.wam().transformOf(a)); }
    uint64_t HeroActor() override { return h_.wam().actorOf(h_.wam().heroHandle()); }
    uint32_t HeroHandle() override { return h_.wam().heroHandle(); }
    Vec3 HeroPosition() override { return row(f_.xf, 3); }
    bool IsA(const void* o, uint32_t hash) override { return h_.wam().isA(o, hash); }
    // 0x2afae80(proc+0x4b0, transform, identity 0xa019980, 0): the location on the target with no local offset.
    void TargetSpace(uint8_t* space, const uint8_t* transform) override {
        if (!transform) throw std::logic_error("MeleeAir enter: a target without a transform");
        msm2::swingkick::LocationInit(*reinterpret_cast<msm2::swingkick::TargetLocation*>(space), true, target_,
                                      identity());
    }
    void TargetSpaceSub(uint8_t*, const uint8_t*, uint32_t) override {
        throw std::logic_error("MeleeAir enter: a target sub-location (the peds have none)");
    }
    void AnimReset(uint32_t layer) override { g_.Restart(int(layer)); }  // 0x28cb150
    // anim +0x74: the host graph has no such word; the enter's bits (& ~0x100 | 4) are kept here, nothing reads them.
    uint32_t& AnimFlags() override { return animFlags_; }
    void AnimRate(float rate, uint32_t layer) override { g_.SetRate(rate, int(layer)); }
    uint32_t AnimHandle() override {
        const msm2::animgraph::Instance* in = g_.Current(0);
        return in ? in->handle : 0;
    }
    uint64_t AnimAsset(uint32_t handle) override { return handle; }  // the instance stands for its clip entry
    void ConfigBegin(uint64_t asset) override {
        cfg_ = nullptr;
        const msm2::animgraph::Instance* in = g_.Current(0);
        if (in && in->handle == uint32_t(asset)) cfg_ = in;
    }
    float ConfigFloat(uint32_t hash) override {  // EntityConfig_Float: the clip's first event of the type, -1 none
        if (!cfg_) return -1.0f;
        const auto ev = g_.FirstEvent(*cfg_, hash);
        return ev ? ev->time : -1.0f;
    }
    float AnimLength() override { return g_.LayerDuration(0); }  // 0x28cc330(anim, 0)
    msm2::wamuser::HeroWAMUser& User() override { return h_.wam().user(); }
    // 0xfbb0a0(user, stance): the graph tag kCombatLocation 0x3b8958d4 and user +0x124.
    void UserStance(uint32_t stance) override {
        g_.SetTag(0x3b8958d4, stance);
        std::memcpy(reinterpret_cast<uint8_t*>(&h_.wam().user()) + 0x124, &stance, 4);
    }
    void UserAttack(uint64_t target, const uint8_t* dir, uint32_t move, bool noStance) override {
        h_.wam().userAttack(g_, target, dir, move, noStance);
    }
    void JumpOnEnter() override { jump_(); }
    bool FromWebRush() override { return false; }  // the host has no HeroStateWebRushToMelee
    // 0x1248fc0(hero, target, time, space) (msm2/state_rate_scale.h): the hero's AnimRateWindowController is HostWam's; no SyncedAnimManager on the
    // host hero in a MeleeAir enter.
    bool RateScale(uint64_t target, float time, const uint8_t* space) override {
        struct Env final : msm2::state::RateScaleEnv {
            MeleeAirEnterHost& m;
            uint64_t target;
            const uint8_t* space;
            Env(MeleeAirEnterHost& h, uint64_t t, const uint8_t* s) : m(h), target(t), space(s) {}
            bool RateWindow() override { return m.h_.wam().rateWindowUnhold(); }
            Vec3 MoverVelocity() override {
                return msm2::state::MoverVelocity(*reinterpret_cast<const msm2::state::MoverStandard*>(m.f_.mover), true);
            }
            Vec3 TargetPosition() override { return row(m.h_.wam().transformOf(target)->m, 3); }
            Vec3 LocationPos() override {  // 0x2afa310: the location's entity transform applied to its local frame
                const auto& l = *reinterpret_cast<const msm2::swingkick::TargetLocation*>(space);
                const uint64_t a = m.h_.wam().actorOf(l.handle);
                if (!a || !(l.flags & 1)) throw std::logic_error("MeleeAir enter: a target location without its entity");
                const Mat4& x = m.h_.wam().transformOf(a)->m;
                return {x.r[3].x + x.r[0].x * l.pos.x + x.r[1].x * l.pos.y + x.r[2].x * l.pos.z,
                        x.r[3].y + x.r[0].y * l.pos.x + x.r[1].y * l.pos.y + x.r[2].y * l.pos.z,
                        x.r[3].z + x.r[0].z * l.pos.x + x.r[1].z * l.pos.y + x.r[2].z * l.pos.z};
            }
            Vec3 HeroPosition() override { return row(m.f_.xf, 3); }
            bool Manager(uint32_t*) override { return false; }
            float AnimTime() override { throw std::logic_error("MeleeAir enter: rate scale without a manager"); }
            Vec3 AnimRootDelta(float, float) override {
                throw std::logic_error("MeleeAir enter: rate scale without a manager");
            }
            Mat4 HeroMatrix() override { return m.f_.xf; }
        } env(*this, target, space);
        float rate;
        if (!msm2::state::RateScaleToMatchIncomingSpeed(target != 0, time, space != nullptr, &rate, env)) return false;
        g_.SetRate(rate, 0);
        return true;
    }
    // The hero's character controller (CVCMoveData / CVCCollData, 0x35206b0 / 0x3520520 / 0x351f9a0 / 0x351fa10):
    // the host's traversal has no collision with characters (crossgame.h), so the attack's settings have no effect.
    void MoveDataFlag(uint32_t) override {}
    void CollisionScale(float) override {}
    void IgnoreTarget(uint64_t) override {}
    void IgnoreTargetAll(uint64_t) override {}
    // BotStateKnockUpCommunicator on the target (found or added, 0x848f20): the bot host's (MeleeGuests::knockUpHero).
    void TargetKnockUp(uint64_t) override {
        if (MeleeGuests* gs = h_.meleeGuests()) gs->knockUpHero(h_.wam().pedOf(target_), MeleeGuests::KnockUpCall::Reached, 0.0f);
    }
    void PostJumpToAir() override {}  // 0xdefc3ae9 event: camera and AI listeners only
    // [cache+0x228], the hero's air combat helper (air_combat_host.h): enter B picks the entry and adds the move's count, enter A builds the component.
    void Cache228Move(uint32_t move, uint32_t) override {
        if (AirCombatHost* a = AirCombatAt(f_)) a->enterMove(move);
    }
    void Cache228NoTarget(uint32_t self, bool notTargetless) override {
        if (AirCombatHost* a = AirCombatAt(f_)) a->enterNoTarget(self, notTargetless);
    }
    bool TargetWamFlag(uint64_t a) override {
        const uint8_t* wt = h_.wam().wamTargetOf(a);
        if (!wt) return false;
        uint32_t f108, f10c;
        std::memcpy(&f108, wt + 0x108, 4);
        std::memcpy(&f10c, wt + 0x10c, 4);
        return ((f108 | f10c) >> 26) & 1;
    }
    // The processor's SyncedAnimManagerGame (0x28a42c0 with the Prius): MSM2's own manager with the targets' peds as its guests
    // (MeleeManager::create: the component, the weapon user's tag link 0xfb9900, the hero's Start 0x369cc80, the action name
    // 0x16ed1a0, in one call; the name +0xc98 is only stored, so its place after the Start does not show). The Prius' +0x28 is 1
    // unless the enter clears it, +0x38 stays 1 (the class defaults, SyncedDescriptor).
    uint32_t SyncedAnimCreate(const msm2::state::SyncedAnimInit& init) override {
        if (init.targets.empty() || init.targets.size() > 2) throw std::logic_error("MeleeAir enter: a manager without one or two targets");
        msm2::state::MeleeSyncedEngine::ManagerDesc d{};
        d.animClass = init.animClass;
        d.f20 = init.f20, d.f24 = init.f24, d.f28 = init.clear28 ? 0 : 1;
        d.mode = uint32_t(init.mode);
        d.f30 = init.f30;
        d.f48 = uint32_t(init.f48);
        d.f38Clear = false;
        d.guestCount = int32_t(init.targets.size());
        for (size_t i = 0; i < init.targets.size(); ++i) d.guests[i] = init.targets[i].target;
        d.guestAnim = init.targets[0].anim;
        d.subLocation = init.targets[0].subLocation;
        d.actionF34 = actionName_;
        mgr_.create({f_.xf, f_.dt, &anim_, h_.meleeGuests()}, d, [this](uint32_t t) { return uint32_t(h_.wam().pedOf(t)); }, tagSkips_);
        guestClass = d.guestAnim;
        return 1;
    }
    void SyncedAnimUser(const uint8_t*, uint32_t) override {}  // in the create (the HeroStateType's +0x60 tags left off: tagSkips_)
    void SyncedAnimHero(uint32_t) override {}                   // in the create
    void SyncedAnimAction(uint32_t) override {}                 // in the create (actionName_)
    void SyncedAnimAirCombo(uint32_t) override { mgr_.sync().markGuestDone(MeleeManager::kHeroId); }  // 0x369e3f0(component, hero)
    // The melee manager's move start; its start packets go to the target peds (their MSM2 reactions), as HostMeleeSynced's vf27.
    void MeleeStart(uint32_t move, uint32_t flags) override {
        h_.wam().start(move, flags);
        for (const WamHit& h : h_.wam().takeStartHits()) {
            uint32_t mh = 0;
            if (!h.packet.ReadCustom(msm2::melee::kCdMove, &mh, 4)) throw std::logic_error("MeleeAir enter: a start packet without its move");
            if (MeleeGuests* gs = h_.meleeGuests()) gs->moveStart(h.ped, h.packet, reinterpret_cast<const uint8_t*>(h_.wam().move(mh)));
            guestPeds.push_back(h.ped);
            pending.push_back(h);
        }
    }
    void DodgeStart(uint32_t, const Vec3&) override {
        throw std::logic_error("MeleeAir enter: HeroDodgeManager_Start 0xe (a kind 5 move) is not hosted");
    }
    void ImpactWindow() override { h_.wam().impactWindow(); }
    // 0x29b9ef0(processor, {0x1244140}): the post callback acts only for finisher moves (MeleeAirCallback).
    void RegisterCallback() override { registered = true; }
    void SyncedAnimFinisher(uint32_t, uint32_t) override {
        throw std::logic_error("MeleeAir: 0x369e170 (a finisher's synced anim) is not hosted");
    }
    uint32_t target_ = 0;  // the processor's first target (+0x4a8) for TargetSpace
    bool registered = false;
    uint32_t actionName_ = 0;  // the move's action +0x34
    uint32_t tagSkips_ = 0;    // HeroStateType +0x60: the tags 0xfb9900 leaves off the link (MeleeManager hosts none left off)
    std::vector<int> guestPeds;
    std::vector<WamHit> pending;
    uint32_t guestClass = 0;

private:
    static Mat4 identity() {
        Mat4 m{};
        m.r[0] = {1, 0, 0, 0};
        m.r[1] = {0, 1, 0, 0};
        m.r[2] = {0, 0, 1, 0};
        m.r[3] = {0, 0, 0, 1};
        return m;
    }
    const AirFrame& f_;
    AirHooks& h_;
    msm2::animgraph::Graph& g_;
    uint32_t& animFlags_;
    std::function<void()> jump_;
    const msm2::animgraph::Instance* cfg_ = nullptr;
    MeleeManager& mgr_;
    SwingAnim& anim_;
};
}  // namespace

// HeroStateMeleeAirLocal OnEnter 0x12444a0: MeleeAirEnterPre, HeroStateJumpLocal_OnEnter on the request, then
// MeleeAirEnterPost; the processor's OnEnter 0x1242f30 (MeleeAirEnter, with HeroStateJump_OnEnter inside) on the
// processor image of the meleeAir kind (its HeroStateJump part; MeleeAirEnter writes the MeleeAir fields from the
// move).
void AirDriver::enterWindup(const AirFrame& f, AirHooks& hooks) {
    const MeleeRequest& r = hooks.meleeRequest();
    if (!r.air) throw std::logic_error("air: enterWindup without a HeroStateMeleeAir request");
    const MeleeAirData md = r.airData;
    const MeleeAirStateType* hst = hooks.wam().airStateType(md.move);
    if (!hst) throw std::logic_error("air: a HeroStateMeleeAir request whose move's HeroStateType is not Air");
    meleeType_ = *hst;
    const msm2::wam::WamMove* m = hooks.wam().move(md.move);
    if (!m) throw std::logic_error("air: the HeroStateMeleeAir request's move does not resolve");
    // A MeleeAir move entered from another (the air combo's next hit): the old processor's OnExit removed its manager and ran the air combat helper's exit.
    if (windup_)
        if (AirCombatHost* a = AirCombatAt(f)) a->exit();
    if (meleeMgr_.live()) {
        const MeleeManager::Frame mf{f.xf, f.dt, &anim_, hooks.meleeGuests()};
        meleeMgr_.end(&mf);
    }
    meleeGuestPeds_.clear();
    meleePending_.clear();
    meleeGuestClass_ = 0;
    FallData d{};
    std::memcpy(&d, &md, 0x9c);
    begin(kJumpMeleeAir, false, f, 0, 0, &d);
    std::memset(drv_ + sizeof kind_->drv, 0, sizeof drv_ - sizeof kind_->drv);
    auto& tail = *reinterpret_cast<MeleeAirTail*>(drv_ + 0x3a0);
    // The target's location (0x2afae80 on its transform with the identity frame); the peds have no sub-locations.
    struct PreCalls final : msm2::state::MeleeAirEnterPreCalls {
        HostWam& wam;
        explicit PreCalls(HostWam& w) : wam(w) {}
        void TargetSpace(uint8_t* space, uint32_t target, uint32_t subLocation) override {
            if (!wam.actorOf(target)) return;
            if (subLocation) throw std::logic_error("MeleeAir enter: a target sub-location (the peds have none)");
            Mat4 id{};
            id.r[0] = {1, 0, 0, 0}, id.r[1] = {0, 1, 0, 0}, id.r[2] = {0, 0, 1, 0}, id.r[3] = {0, 0, 0, 1};
            msm2::swingkick::LocationInit(*reinterpret_cast<msm2::swingkick::TargetLocation*>(space), true, target, id);
        }
    } pre(hooks.wam());
    MeleeAirEnterPre(tail, md, &meleeType_, row(f.xf, 2), reinterpret_cast<const int32_t*>(m->targets), m->targetCount, pre);
    driverEnter(d, f);
    const uint8_t* damage = msm2::melee::Move{reinterpret_cast<const uint8_t*>(m)}.damage();
    const void* app;
    std::memcpy(&app, damage + msm2::melee::kDpApplication, 8);
    MeleeAirEnterPost(tail, hooks.wam().isA(app, 0x65f62a4b), md);
    MeleeAirEnterHost env(f, hooks, anim_.heroGraph(), meleeAnimFlags_, [&] { jumpProcEnter(d, f); }, meleeMgr_, anim_);
    env.target_ = m->targetCount > 0 ? m->targets[0] : 0;
    std::memcpy(&env.actionName_, m->def + 0x34, 4);
    std::memcpy(&env.tagSkips_, reinterpret_cast<const uint8_t*>(hst) + 0x60, 4);
    MeleeAirEnter(proc_, reinterpret_cast<const uint8_t*>(&md), env);
    if (env.registered && (m->selector & 1))
        throw std::logic_error("air: a finisher's MeleeAir post callback 0x1244140 is not hosted");
    windup_ = true;
    meleeGuestPeds_ = std::move(env.guestPeds);
    meleePending_ = std::move(env.pending);
    meleeGuestClass_ = env.guestClass;
    // The guests' reactions start at the move's first hit, as HostMeleeSynced's: the clip's first impact, or the impact
    // manager's NoTargetTime (+0x1178) when it keeps one.
    meleeHitTime_ = 0.0f;
    msm2::animgraph::Graph& g = anim_.heroGraph();
    if (const msm2::animgraph::Instance* c = g.Current(0))
        if (const auto ev = g.FirstEvent(*c, msm2::animimpact::kImpactEvent)) meleeHitTime_ = std::fmax(ev->time, 0.0f);
    meleeJoinTime_ = meleeHitTime_;
    if (const uint8_t* ic = hooks.wam().impactComponent()) {
        float nt;
        std::memcpy(&nt, ic + 0x1178, 4);
        if (nt >= 0.0f) meleeJoinTime_ = nt;
    }
    // OnEnter's tail jump 0x1246ca0 (forced): the heading toward the target. (Not hosted of the OnEnter with a target: the combat
    // camera's 0x103b1a0 and HeroJumpToAirTargetEvent of an IsJumpToAir type, the tracker [cache+0x118]'s 0xf69950.)
    meleeFace(f, true);
}

AirDriver::Result AirDriver::meleeTaken(const AirFrame& f, AirHooks& hooks) {
    if (hooks.meleeRequest().air) {
        enterWindup(f, hooks);
        return Result::None;
    }
    const Result r = hooks.meleeRequest().synced ? Result::MeleeSynced : Result::SwingKick;
    exitDriver(resultClass(r, false), f);
    leaveFall(kStateOther, nullptr, f);
    return r;
}

AirDriver::Result AirDriver::checkMeleeAir(const AirFrame& f, AirHooks& hooks) {
    const FrameClock clk = frameClock(f);
    msm2::animgraph::Graph& g = anim_.heroGraph();
    CheckEnv jump(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                  *reinterpret_cast<const AirMover*>(f.mover), g);
    jump.tm = &tm_;
    jump.clk = &clk;
    jump.land = [&] { return land(f, hooks); };
    jump.dive = &t_.airDive;
    jump.trick = &trick_;
    jump.heroGravity = heroGravity_;
    jump.stickMin = t_.stickMin;
    const auto& mover = *reinterpret_cast<const MoverStandard*>(f.mover);
    float contact;
    std::memcpy(&contact, f.mover + 0x6dc, 4);
    KickCheckFrame kf{g.LayerTime(0), 1.0f, g.LayerDuration(0), contact, MoverVelocity(mover, true), f.xf,
                      TmGet<uint32_t>(tm_, 0x7c4)};
    struct Env final : MeleeAirCheckEnv, MeleeAirVf26Env, MeleeAirVf28Env, MeleeAirVf29Env, MeleeTargetEnv {
        AirDriver& o;
        const AirFrame& f;
        AirHooks& h;
        CheckEnv& j;
        msm2::animgraph::Graph& g;
        const KickCheckFrame& kf;
        bool window = false;  // a transition through the windows, the idle or the ground jump (Ported's KickHost)
        Env(AirDriver& d, const AirFrame& fr, AirHooks& hk, CheckEnv& je, msm2::animgraph::Graph& gr,
            const KickCheckFrame& k)
            : o(d), f(fr), h(hk), j(je), g(gr), kf(k) {}
        float TimeInPhase() override { return g.LayerTime(0); }       // 0x3673d20 -> 0x28cc750
        bool LayerEnded() override { return !(g.LayerDuration(0) - g.LayerTime(0) > 0.0f); }
        bool Paused() override { return h.wam().heroHitPaused(); }  // 0x342a180: the hero's HitPause component (0xc219b00) has time left
        bool TargetActor(uint32_t t) override { return h.wam().actorOf(t) != 0; }
        const MeleeAirProc* Processor() override { return reinterpret_cast<const MeleeAirProc*>(o.proc_); }
        bool ModeB() override { return false; }
        bool JumpPressed() override { return f.input->pressed(kMeleeJump, 0.0f); }
        bool JumpHeld() override {
            return msm2::input::ButtonHeld(f.input->cache(), kMeleeJump, 0.0f, -1.0f, false, false, f.input->now());
        }
        void Notify178A() override { h.wam().hitWindowStart(); }  // 0x10b85f0([cache+0x178])
        void Notify178B() override { h.wam().hitWindowEnd(); }    // 0x10b8180([cache+0x178])
        bool Impact(MeleeImpact* out) override { return h.wam().impact(out); }
        bool Tm148(bool target, const TransitionWindow& w, float time, bool impact, uint8_t* out) override {
            return TmMeleeTarget(target, w, time, impact, out, *this);
        }
        float MoverF6dc() override { return kf.moverF6dc; }
        bool AnimTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
            return window = h.meleeWindow(true, kf, w, mask, q);
        }
        bool AirTransition(const TransitionWindow& w, uint32_t mask, const AnimTransitionRequest& q) override {
            return window = h.meleeWindow(false, kf, w, mask, q);
        }
        bool GroundJump() override { return window = h.meleeGroundJump(); }
        bool Vf26() override { return MeleeAirVf26(*this); }
        bool Vf28() override { return MeleeAirVf28(o.as<JumpLocal>(), *this); }
        bool Swim() override { return h.swim(0x7855324c, false, nullptr); }  // TM +0x700(0x7855324c)
        bool Notify178C() override { return false; }  // 0x10b7f30: slow-motion channel 4 (no slow motion hosted)
        bool Vf27() override { return j.jumpVf27(); }
        bool Vf29() override { return MeleeAirVf29(o.as<JumpLocal>(), *this); }
        // vf26.
        bool TargetResolve(uint32_t t) override { return h.wam().actorOf(t) != 0; }
        bool TargetSynced() override { return o.meleeMgr_.live() && o.meleeMgr_.aligned(); }  // 0x36a1040(the manager, the hero)
        // vf28.
        bool Idle() override { return window = h.meleeIdle(); }
        bool JumpLanding() override { return j.Landing(); }
        // vf29.
        float ActorValue(uint32_t hash) override {  // 0x3256ed0(actor, hash, 0): the current clip's event range
            const msm2::animgraph::Instance* in = g.Current(0);
            const auto ev = in ? g.FirstEvent(*in, hash) : std::nullopt;
            return ev ? ev->time : -1.0f;
        }
        bool JumpFall() override { return j.jumpFall(); }
        // TM +0x148's.
        bool LockOn(float* f08) override {
            const msm2::state::WamPicker& p = h.wam().picker();
            if (!p.lock.move) return false;
            *f08 = p.lock.to;
            return true;
        }
        float GraphTime() override { return g.LayerTime(0); }
        // TM +0x140 0x1108130(target, 1, 0): the jump off the target once the move's combo window is past (HeroStateJumpOffTarget's
        // request: the target's 0xadf08f0 component, a DamagePacket test 0x69a3d0). NOT PORTED; [ours] no jump off: the move plays
        // on to its own windows. With the one-hit rule the target is dead by then and the question is not asked.
        bool Attack() override { return false; }
    } env(*this, f, hooks, jump, g, kf);
    auto& tail = *reinterpret_cast<MeleeAirTail*>(drv_ + 0x3a0);
    const bool taken = MeleeAirCheckTransitions(as<JumpLocal>(), tail, env);
    if (!taken) return Result::None;
    if (env.window) {
        exitDriver(hooks.meleeExitClass(), f);
        leaveFall(kStateOther, nullptr, f);
        windup_ = false;
        return Result::MeleeExit;
    }
    if (jump.dodgeRequest) {
        enterDodge(*jump.dodgeRequest, f);
        return Result::None;
    }
    if (jump.fallRequest) {
        // The fall keeps the host's processor image (begin's fall entry runs no processor exit): of HeroStateMeleeAir's processor OnExit only the
        // targets' release is run here (the manager's and the move's end stay with the next move or the landing, as before).
        MeleeAirReleaseTargets(proc_, hooks);
        if (AirCombatHost* a = AirCombatAt(f)) a->exit();  // [cache+0x228]'s 0x10537b0: the hero's component keeps its end phase for the fall
        windup_ = false;
        AirFrame fa = f;
        fa.vel = jump.fallRequest->first;
        enterFall(fa, &jump.fallRequest->second);
        return Result::None;
    }
    const Result r = jump.result;
    if (r == Result::None) throw std::logic_error("air: MeleeAir CheckTransitions took a transition the host did not record");
    exitDriver(resultClass(r, jump.sling), f);
    leaveFall(r == Result::Land && landing_.data.index() == 3 ? kStateJumpDodgeLand : kStateOther, nullptr, f);
    windup_ = false;
    if (jump.swing) hooks.startSwing(*jump.swing);
    return r;
}
void AirDriver::exitTrick(const AirFrame& f) {
    TrickExitEnv env(f, obj_, tm_);
    msm2::abilities::AirTrickExitTail(as<msm2::abilities::AirTrickLocal>(), env);
    tricking_ = false;
}

// A fall's configs are those of the jump type at driver +0x358. 0x3e (TransitionFall's default), 0xb and 0x2a (the
// roll's AnimMotion fall, FallRequest +0x58) are the default cases of both 0xf3c0d0 (HeroTraversalConfig +0x7c8) and
// 0xf3c610 (data/re/decomp): the Fall's own configs.
const AirTuning::Kind& AirDriver::cfgKind() const {
    const uint32_t sub = reinterpret_cast<const FallDriver*>(drv_)->f358;
    return !fall_ || sub == 0x3e || sub == kJumpFall || sub == 0x2a ? *kind_ : t_.kind(sub);
}

namespace {
FrameClock frameClock(const AirFrame& f) {
    FrameClock clk{};
    clk.now = f.now;
    clk.frameDt = f.dt;
    clk.inputDt = f.inputDt;
    clk.frameValue = __builtin_bit_cast(float, f.frame);
    return clk;
}

// HeroStateAirDiveLocal CheckTransitions 0x12bd530. STAND-IN: the Air_ToDive anim is not played; its local time is
// the time in state.
class DiveCheckEnv final : public msm2::abilities::AirDiveCheckEnv {
public:
    DiveCheckEnv(const AirFrame& f, double enterTime, uint32_t anim, float gravity)
        : f_(f), enterTime_(enterTime), anim_(anim), gravity_(gravity) {
        h50_.fa0 = 1;
    }
    std::optional<msm2::abilities::AirDiveFall> fall;

    const HeroObj50& Hero50() override { return h50_; }
    float Hero50Time() override { return TimeInState(); }
    uint32_t EntityId() override { return anim_; }
    float StartY() override { return row(f_.xf, 3).y; }
    float TimeInState() override { return static_cast<float>(f_.now - enterTime_); }
    float F2fcf0() override { return gravity_; }
    bool Fall(const msm2::abilities::AirDiveFall& x) override {
        fall = x;
        return true;
    }

private:
    const AirFrame& f_;
    double enterTime_;
    uint32_t anim_;
    float gravity_;
    HeroObj50 h50_{};
};

class TmUpdateHost final : public TmUpdateEnv {
public:
    TmUpdateHost(uint32_t cls, bool jump) : cls_(cls), jump_(jump) {}
    uint32_t StateClass() override { return cls_; }
    bool StateIsJump() override { return jump_; }

private:
    uint32_t cls_;
    bool jump_;
};

}  // namespace

AirDriver::Result AirDriver::check(const AirFrame& f, AirHooks& hooks) {
    const Result r = checkState(f, hooks);
    // A state left through the driver's exits is gone: HeroStateAirFire's flag goes with its Local's and processor's OnExit.
    if (airFire_ && !driverLive_ && !inJump_) {
        airFire_ = false;
        weapon_ = nullptr;
    }
    return r;
}

AirDriver::Result AirDriver::checkState(const AirFrame& f, AirHooks& hooks) {
    if (diving_) {
        DiveCheckEnv env(f, diveEnter_, dive_.anim, heroGravity_);
        if (!msm2::abilities::AirDiveCheckTransitions(dive_, env)) return Result::None;
        const FallRequest req = airDiveFallRequest(*env.fall);
        AirFrame g = f;
        g.vel = env.fall->vel;
        enterFall(g, &req);
        return Result::None;
    }
    if (tricking_) return checkTrick(f, hooks);
    if (windup_) return checkMeleeAir(f, hooks);
    const FrameClock clk = frameClock(f);
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    env.tm = &tm_;
    env.clk = &clk;
    env.land = [&] { return land(f, hooks); };
    env.dive = &t_.airDive;
    env.trick = &trick_;
    env.heroGravity = heroGravity_;
    env.fall = fall_;
    env.dismount = dismountLock_ != nullptr;
    env.overLedge = overLedge_;
    env.dodge = dodge_;
    env.stickMin = t_.stickMin;
    env.airFireOk = dodge_ == Dodge::None && !hitReact_ && !overLedge_ && !dismountLock_;
    // HeroStateAirFireLocal vf12 0x1221990: its vf25 / vf26 / vf27 / vf29 answer the Jump check's calls (CheckEnv::airFire).
    std::unique_ptr<AirFireCalls> airFireCalls;
    if (airFire_) {
        airFireCalls = std::make_unique<AirFireCalls>(*this, f, *weapon_);
        airFireCalls->check = &env;
        env.airFire = airFireCalls.get();
        env.airLocal = &as<msm2::state::AirFireLocal>();
    }
    if (hitReact_) {
        Result hr = Result::None;
        if (checkHitReact(f, hooks, hr)) return hr;
        env.hitReact = &hitTail();
        env.diveTest = [&] { return diveTest(f.now, f.mover); };
    }
    bool taken = false;
    // HeroStateAirDodgeLocal vf12 0x12bf100 / HeroStateJumpDodgeLocal vf12 0x12e2300: TM vf26 +0xd0
    // TransitionDodgeToWall before the base CheckTransitions.
    struct Vf12Calls final : AirDodgeCheckCalls, JumpDodgeCheckCalls {
        msm2::animgraph::Graph& g;
        AirHooks& h;
        Vf12Calls(msm2::animgraph::Graph& gr, AirHooks& hk) : g(gr), h(hk) {}
        float AnimTime() override { return g.LayerTime(0); }
        bool TmVf26() override { return h.dodgeToWall(); }
    } vf12(anim_.heroGraph(), hooks);
    if (dodge_ == Dodge::Air && AirDodgeVf12(*reinterpret_cast<const AirDodgeTail*>(drv_ + 0x3a0), as<JumpLocal>().f268, vf12))
        env.result = Result::DodgeToWall, taken = true;
    else if (dodge_ == Dodge::Jump && JumpDodgeVf12(*reinterpret_cast<const JumpDodgeTail*>(drv_ + 0x3a0), vf12))
        env.result = Result::DodgeToWall, taken = true;
    else if (overLedge_)
        taken = HostOverLedge::check(as<FallDriver>().vy, overLedgeTail(), [&] {
            return AirCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env);
        });
    else if (airFire_) {
        airFireCalls->jumpChecks = [&] { return AirCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env); };
        taken = msm2::state::AirFireLocalCheck(as<msm2::state::AirFireLocal>(), *airFireCalls);
    } else
        taken = fall_ ? FallCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env)
                      : AirCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env);
    if (env.airFireRequested) {  // TM +0x688 took HeroStateAirFire (from the Jump / Fall check, or again from the state's own)
        enterAirFire(f, hooks);
        return Result::None;
    }
    if (env.dodgeRequest) {
        enterDodge(*env.dodgeRequest, f);
        return Result::None;
    }
    if (env.trickRequested) {
        enterTrick(f);
        return Result::None;
    }
    if (env.meleeRequested) return meleeTaken(f, hooks);
    if (env.diveRequest) {
        exitDriver(kClassAirDiveLocal, f);
        leaveFall(kStateAirDive, nullptr, f);
        f.camTarget->stateChange();
        msm2::abilities::AirDiveEnter(dive_, env.diveRequest->vel, env.diveRequest->anim, t_.airDive.exitTime);
        diving_ = true;
        diveEnter_ = f.now;
        tm_.stateTime = f.now;
    }
    if (env.fallRequest) {
        AirFrame g = f;
        g.vel = env.fallRequest->first;
        enterFall(g, &env.fallRequest->second);
        return Result::None;
    }
    const Result r = taken ? env.result : Result::None;
    if (r != Result::None) {
        exitDriver(resultClass(r, env.sling), f);
        leaveFall(r == Result::LedgeCrest    ? kStateJumpOverLedge
                  : r == Result::DodgeToWall ? kStateDodgeToWall
                  : r == Result::Land && landing_.data.index() == 3 ? kStateJumpDodgeLand
                  : r == Result::Land && landing_.data.index() == 4 ? kStateReactRecover
                                                                    : kStateOther,
                  nullptr, f);
    }
    if (env.swing) hooks.startSwing(*env.swing);
    return r;
}

bool AirDriver::checkHitReact(const AirFrame& f, AirHooks& hooks, Result& r) {
    struct Calls final : AirHitReactCheckCalls {
        const AirFrame& f;
        AirHooks& h;
        double enterTime;
        std::optional<DodgeStateRequest> dodge;
        bool wall = false, flop = false;
        Calls(const AirFrame& fr, AirHooks& hk, double t) : f(fr), h(hk), enterTime(t) {}
        // 0x1104390: the dodge manager's queued roll (+0x1d98 & 0xc) as TM +0xc8(0.2, 0, 0).
        bool TmB8() override { return (f.dodge->manager().b[0x1d98] & 0xc) != 0 && Roll(0.2f, 0); }
        bool DodgePressed() override { return f.input->pressed(0x5f911068, 0.0f); }
        bool TmVf26() override { return wall = h.dodgeToWall(); }
        float InputDt() override { return static_cast<float>(f.inputDt); }
        bool WallFlop(uint32_t handle, float c6) override { return flop = h.wallFlop(handle, c6); }
        void ConfigLookup(uint32_t) override {}
        float TimeInState() override { return static_cast<float>(f.now - enterTime); }
        bool Roll(float window, uint32_t flags) override {
            dodge = h.airRoll(window, flags);
            return dodge.has_value();
        }
    } calls(f, hooks, drv().enterTime);
    if (!AirHitReactCheck(hitTail(), calls)) return false;
    if (calls.dodge) {
        enterDodge(*calls.dodge, f);
        r = Result::None;
        return true;
    }
    r = calls.wall ? Result::DodgeToWall : calls.flop ? Result::WallFlop : Result::None;
    if (r == Result::None) throw std::logic_error("air hit react: left without a request");
    exitDriver(resultClass(r, false), f);
    leaveFall(r == Result::DodgeToWall ? kStateDodgeToWall : kStateWallFlop, nullptr, f);
    return true;
}

float AirDriver::timeToLand(const uint8_t* mover) const { return ProcVf28(dodge_ == Dodge::Jump, proc_, mover); }

AirDriver::Result AirDriver::land(const AirFrame& f, AirHooks& hooks) {
    if (dodge_ == Dodge::Jump) {  // vf28 0x12e34a0: TM +0x6d0(1), else HeroStateJumpDodgeLand
        struct Calls final : JumpDodgeVf28Calls {
            AirHooks& h;
            const msm2::animgraph::Graph& g;
            std::optional<JumpDodgeLandRequest> req;
            bool perch = false;
            Calls(AirHooks& hk, const msm2::animgraph::Graph& gr) : h(hk), g(gr) {}
            bool TmVf6d0() override { return perch = h.perch(true); }
            uint32_t ParkourIdleClip() override {
                const msm2::animgraph::Instance* in = g.Current(0);
                SprintMountEvent e;
                if (!in || !TransitionEvent(g, *in, &e)) return 0;
                return e.clipIdle;
            }
            bool RequestLand(const JumpDodgeLandRequest& r) override {
                req = r;
                return true;
            }
        } calls(hooks, anim_.heroGraph());
        if (!JumpDodgeVf28(as<AirMotionDriver>(), *reinterpret_cast<const JumpDodgeTail*>(drv_ + 0x3a0),
                           0, calls))  // the type id global 0xb24662c is unread by JumpDodgeLand OnEnter
            throw std::logic_error("air: the JumpDodge landing refused with every request accepted");
        if (calls.perch) return Result::Perch;
        landing_ = LandRequest{*calls.req, std::nullopt};
        return Result::Land;
    }
    LandingCalls env(f, hooks, tm_, anim_.heroGraph(), static_cast<float>(f.now - as<JumpLocal>().enterTime),
                     t_.diveImpactTime);
    // The transition data type ids are unread by the landing states' OnEnters.
    const LandGlobals g{0, 0, 0, t_.stickMin};
    const auto base = [&] {
        const bool landed = fall_ ? FallLanding(as<JumpLocal>(), *reinterpret_cast<FallLocalTail*>(drv_ + 0x3a0),
                                                *reinterpret_cast<const FallProc*>(proc_), g, env)
                                  : JumpLanding(as<JumpLocal>(), g, env);
        if (!landed) throw std::logic_error("air: the landing vf28 refused with every request accepted");
        if (!env.perch) landing_ = *env.request;
        return true;
    };
    if (hitReact_) {  // vf28 0x12c1990
        struct Calls final : AirHitReactVf28Calls {
            const AirFrame& f;
            LandRequest& landing;
            const std::function<bool()>& base;
            Calls(const AirFrame& fr, LandRequest& l, const std::function<bool()>& b) : f(fr), landing(l), base(b) {}
            const MoverStandard& Mover() override { return *reinterpret_cast<const MoverStandard*>(f.mover); }
            const Mat4* Transform() override { return &f.xf; }
            uint32_t JumpLandIdleTypeId() override { return 0; }
            bool RequestJumpLandIdle(const JumpLandIdleData& d) override {
                landing = LandRequest{d, std::nullopt};
                return true;
            }
            uint32_t ReactRecoverTypeId() override { return 0; }
            bool RequestReactRecover(const ReactRecoverRequest& r) override {
                landing = LandRequest{r, std::nullopt};
                return true;
            }
            void LandingDamage(const Vec3&, const Vec3&) override {
                throw std::logic_error("air hit react: the landing damage 0x12c2020 (a custom value c6 > 0)");
            }
            bool JumpLanding() override { return base(); }
        };
        const std::function<bool()> b = base;
        Calls calls(f, landing_, b);
        if (!AirHitReactVf28(as<JumpLocal>(), hitTail(), calls))
            throw std::logic_error("air hit react: the landing vf28 refused with every request accepted");
    } else {
        base();
    }
    if (env.perch) return Result::Perch;
    return Result::Land;
}

void AirDriver::tmUpdate(float dt, uint32_t frame, uint8_t mover716, bool airborne) {
    TmUpdateHost env(!airborne ? kStateOther
                     : diving_  ? kStateAirDive
                     : tricking_ ? kStateAirTrick2
                     : dodge_ == Dodge::Traversal ? kStateTraversalDodge
                     : dodge_ == Dodge::Air ? kStateAirDodge
                     : dodge_ == Dodge::Jump ? kStateJumpDodge
                     : hitReact_ ? kStateAirHitReact
                                 : kStateJump,
                     airborne && !diving_);
    TmUpdate(tm_, dt, __builtin_bit_cast(float, frame), mover716, env);
}

namespace {

// JumpOnEnter sets driver +0x368 and nothing clears it, so the callback never takes the branch that reads the
// actor bounds and the camera's view.
class JumpCameraHost final : public JumpCameraEnv {
public:
    JumpCameraHost(const Vec3& hero, CameraTargetCalls& target, Vec3& carry)
        : hero_(hero), target_(target), carry_(carry), mat_(target.matrix()) {}

    Mat4 CameraTarget() override { return mat_; }
    Vec3 CameraTargetOffset() override { return msm2::camera::HeroCameraTarget_Offset(target_.state(), mat_); }
    float CameraHeight() override { return target_.height(); }
    void CameraAt(const Vec3& p) override { target_.at(p, 0x19); }
    Vec3 Position() override { return hero_; }
    const ActorBounds* Bounds() override { unhosted("jump camera: actor bounds (driver +0x368 clear)"); }
    const ViewPlanes* View() override { unhosted("jump camera: camera view (driver +0x368 clear)"); }
    Vec3& Carry() override { return carry_; }

private:
    Vec3 hero_;
    CameraTargetCalls& target_;
    Vec3& carry_;
    Mat4 mat_;
};

}  // namespace

void AirDriver::cameraCallback(float dt, const Vec3& hero, const uint8_t* mover, CameraTargetCalls& target) {
    JumpCameraHost env(hero, target, obj_.carry);
    JumpCamera_Callback(as<FallDriver>(), *reinterpret_cast<const msm2::predict::TrajectoryResult*>(proc_ + 0x108),
                        *reinterpret_cast<const msm2::mover::MoverStandard*>(mover), dt, env);
}

AirDriver::Result AirDriver::checkTrick(const AirFrame& f, AirHooks& hooks) {
    const FrameClock clk = frameClock(f);
    CheckEnv jump(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                  *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    jump.tm = &tm_;
    jump.clk = &clk;
    jump.land = [&] { return land(f, hooks); };
    jump.dive = &t_.airDive;
    jump.trick = &trick_;
    jump.heroGravity = heroGravity_;
    jump.inTrick = true;
    TrickFallEnv fall(f, heroGravity_);
    TrickCheckEnv env(jump, as<JumpLocal>(), as<msm2::abilities::AirTrickLocal>(), proc_, f, hooks, tm_, clk, fall);
    if (!msm2::abilities::AirTrickCheckTransitions(as<msm2::abilities::AirTrickLocal>(), env)) return Result::None;
    if (jump.dodgeRequest) {
        enterDodge(*jump.dodgeRequest, f);
        return Result::None;
    }
    if (jump.trickRequested) {
        enterTrick(f);
        return Result::None;
    }
    if (jump.meleeRequested) return meleeTaken(f, hooks);
    if (jump.diveRequest) {
        exitDriver(kClassAirDiveLocal, f);
        leaveFall(kStateAirDive, nullptr, f);
        f.camTarget->stateChange();
        msm2::abilities::AirDiveEnter(dive_, jump.diveRequest->vel, jump.diveRequest->anim, t_.airDive.exitTime);
        diving_ = true;
        diveEnter_ = f.now;
        tm_.stateTime = f.now;
        return Result::None;
    }
    if (fall.fall) {
        AirFrame g = f;
        g.vel = fall.fall->first;
        enterFall(g, &fall.fall->second);
        return Result::None;
    }
    if (jump.result == Result::None) {
        exitTrick(f);
        return Result::None;
    }
    exitDriver(resultClass(jump.result, jump.sling), f);
    leaveFall(kStateOther, nullptr, f);
    if (jump.swing) hooks.startSwing(*jump.swing);
    return jump.result;
}

// TransitionSwing's environment reads nothing of the driver record.
std::optional<DodgeStateRequest> AirDriver::transitionJump(const AirFrame& f, AirHooks& hooks, float window,
                                                           uint32_t flags, const SwingJumpData& d) {
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    env.tm = &tm_;
    env.heroGravity = heroGravity_;
    env.stickMin = t_.stickMin;
    if (!env.jump(window, flags, d)) return std::nullopt;
    if (!env.dodgeRequest) throw std::logic_error("air: TransitionJump took no dodge request");
    return env.dodgeRequest;
}

std::optional<SwingStartData> AirDriver::transitionSwing(const AirFrame& f, AirHooks& hooks, const SwingRequest& r) {
    const FrameClock clk = frameClock(f);
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    if (!TransitionSwing(tm_, clk, &r, env)) return std::nullopt;
    if (!env.swing) throw std::logic_error("air: TransitionSwing took no swing request");
    return env.swing;
}

bool AirDriver::transitionSwing(const AirFrame& f, AirHooks& hooks) {
    const FrameClock clk = frameClock(f);
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    const bool taken = TransitionSwing(tm_, clk, nullptr, env);
    if (env.swing) hooks.startSwing(*env.swing);
    return taken;
}

namespace {
// The dive tests read the time in state, the height above ground and the processor's +0x3a4; no input.
class DiveTestEnv final : public msm2::abilities::JumpDiveEnv {
public:
    DiveTestEnv(float timeInState, float height, float f3a4) : t_(timeInState), height_(height), f3a4_(f3a4) {}
    float ProcessorF3a4() override { return f3a4_; }
    void ProcessorSetDive() override { unhosted("dive test: processor +0x4d1"); }
    bool HasInput() override { unhosted("dive test: input"); }
    bool Pressed(uint32_t, float) override { unhosted("dive test: input"); }
    bool Held(uint32_t, float, float, bool) override { unhosted("dive test: input"); }
    float HoldTime(uint32_t) override { unhosted("dive test: input"); }
    float TimeInState() override { return t_; }
    float HeightAboveGround() override { return height_; }
    void DiveEnterEffects() override { unhosted("dive test: entry effects"); }
    float TimeInPhase() override { return t_; }

private:
    float t_, height_, f3a4_;
};
}  // namespace

bool AirDriver::diveTest(double now, const uint8_t* mover) const {
    float height;
    std::memcpy(&height, mover + 0x6e0, 4);
    DiveTestEnv env(static_cast<float>(now - drv().enterTime), height,
                    reinterpret_cast<const FallProcessor*>(proc_)->f3a4);
    const uint32_t tm7c0 = TmGet<uint32_t>(tm_, 0x7c0);
    if (fall_)
        return msm2::abilities::FallCanAutoDive(*reinterpret_cast<const msm2::abilities::FallDiveLocal*>(drv_), tm7c0,
                                                kDiveMinHeight, env);
    return msm2::abilities::JumpCanDive(drv().f29c, tm7c0, kDiveMinHeight, env);
}

void AirDriver::jumpRate(const FallProc& p, const AirFrame& f) {
    msm2::animgraph::Graph& g = anim_.heroGraph();
    if (dodge_ == Dodge::Traversal) {
        struct Calls final : DodgeRateCalls {
            msm2::animgraph::Graph& graph;
            explicit Calls(msm2::animgraph::Graph& g) : graph(g) {}
            void SetGraphSpeed(float s) override { graph.SetRate(s, 0); }
        } calls(g);
        return DodgeProcRate(calls);
    }
    if (dodge_ == Dodge::Air) {  // vf30 0x12be6f0
        AirProcHost calls({f, g, const_cast<FallProc&>(p), {}, {}});
        return AirDodgeProcRate(*reinterpret_cast<AirDodgeProc*>(proc_), calls);
    }
    if (dodge_ == Dodge::Jump) {  // vf30 0x12e0da0 around HeroStateJump vf30 with JumpDodge's vf22..vf25
        const float t = static_cast<float>(f.now - as<msm2::state::AirDriver>().enterTime);
        JumpProcHost calls({f, g, const_cast<FallProc&>(p), {}, {}}, [&](float) {
            JumpRateCalls env(g, p, t, false, false, true, f.mover);
            JumpVf30(p, env);
        });
        return JumpDodgeProcVf30(*reinterpret_cast<const JumpDodgeProc*>(proc_), f.dt * p.dtScale, calls);
    }
    if (tricking_) return g.SetRate(1.0f, 0);
    if (windup_) return;
    putJumpProbe(answers::Kind::JumpRate, as<JumpLocal>(), p, f, g);
    const float t = static_cast<float>(f.now - as<msm2::state::AirDriver>().enterTime);
    JumpRateCalls env(g, p, t, dismount(), overLedge_, false, f.mover);
    struct HitRate final : AirHitReactProcVf24Calls {
        msm2::animgraph::Graph& g;
        float t;
        HitRate(msm2::animgraph::Graph& gr, float tt) : g(gr), t(tt) {}
        float TimeInState() override { return t; }
        float GraphPhase() override { return g.LayerPhase(0); }       // 0x28cc7a0
        float GraphDuration() override { return g.LayerDuration(0); }  // 0x28cc330
    } hitRate(g, t);
    if (hitReact_) {
        env.minRate = [&] { return AirHitReactProcVf22(hitProcTail()); };
        env.landMinRate = [&] { return AirHitReactProcVf24(hitProcTail(), hitRate); };
    }
    JumpVf30(p, env);
}

namespace {
// What HeroStateMeleeAirLocal asks of its processor's manager and its target (msm2::state::MeleeAirManagerCalls) on the host.
template <class Base>
class MeleeAirManagerAnswers : public Base {
public:
    MeleeAirManagerAnswers(const AirFrame& f, msm2::animgraph::Graph& g, MeleeManager& mgr, SwingAnim& anim,
                           const msm2::state::MeleeAirTail& tail, const msm2::state::MeleeAirStateType& type)
        : mf_(f), mg_(g), mgr_(mgr), manim_(anim), mtail_(tail), mtype_(type) {}
    bool Manager() override { return mgr_.live(); }
    bool MoveSpaced() override {
        const msm2::wam::WamMove* m = mf_.hooks->wam().move(mtail_.move);
        return m && !m->def[0x1f2];
    }
    bool Aligned() override { return mgr_.aligned(); }
    bool Target(Vec3* pos) override {
        const uint64_t a = mf_.hooks->wam().actorOf(mtail_.target);
        if (!a) return false;
        *pos = row(mf_.hooks->wam().transformOf(a)->m, 3);
        return true;
    }
    // The location +0x3b0 is the target's own frame without a local offset (LocationInit with the identity), so 0x2afa310's place
    // is the target's.
    bool TargetLocation(Vec3* pos) override { return Target(pos); }
    bool Checker() override { return false; }  // no TargetSpaceChecker (0xae97840) on the host hero, as the swing kick's
    const uint8_t* SpaceEntry() override { throw std::logic_error("MeleeAir: a TargetSpaceChecker entry"); }
    bool ManagerF10() override { throw std::logic_error("MeleeAir: 0x36a0f10 (not ported: reached only with a TargetSpaceChecker)"); }
    int32_t ManagerMode() override { return int32_t(mgr_.sync().manager().mode); }
    Vec3 Locator() override { throw std::logic_error("MeleeAir: the sync locator of a TargetSpaceChecker push"); }
    Vec3 HeroPosition() override { return row(mf_.xf, 3); }
    void SpaceMark() override {}
    Vec3 ManagerMotion(Vec3* face) override {
        Vec3 disp{0.0f, 0.0f, 0.0f}, fc = row(mf_.xf, 2);
        mgr_.motion({mf_.xf, mf_.dt, &manim_, mf_.hooks->meleeGuests()}, &disp, &fc);
        if (face) *face = fc;
        if (!face) disp.y += AirStep();  // [ours] the hero's AirCombatMotion step is in the manager's motion of the take (jump_to_air_host)
        return disp;
    }
    // [ours] The hero's AirCombatMotion step of this frame (0 without the component): in dev/aircombat-1 and dev/jumptoair-1 the manager's motion for the hero is
    // the clip's travel plus this step (the hero sinks 0.055 m a frame after a hit where the clip alone gives 0.033); what in the exe adds it is not found.
    float AirStep() const {
        AirCombatHost* a = AirCombatAt(mf_);
        return a ? a->step() : 0.0f;
    }
    float ManagerRate() override { return msm2::syncanim::Rate(mgr_.sync().manager(), int(MeleeManager::kHeroId), 0); }
    bool ParticipantTime(float* t) override {
        const msm2::syncanim::Participant* p = msm2::syncanim::FindParticipant(mgr_.sync().manager(), int(MeleeManager::kHeroId));
        if (!p || !(p->flags2 & 0x10)) return false;
        *t = p->times[1];
        return true;
    }
    float LayerTime() override { return mg_.LayerTime(0); }
    // 0x3b68e0(actor, from, to): (to - from) / the layer-0 rate, 1e30 at rate <= 0 (as TimeTo below, which is its from = -1 form).
    float TimeBetween(float from, float to) override {
        const auto* c = mg_.Current(0);
        if (!c) return 1.0f;
        const msm2::sf rate = c->rate;
        if (!(rate > msm2::sf(0.0f))) return 1e30f;
        return float((msm2::sf(to) - msm2::sf(from)) / rate);
    }
    const msm2::state::MeleeAirStateType* SnapType() override { return &mtype_; }

protected:
    const AirFrame& mf_;
    msm2::animgraph::Graph& mg_;
    MeleeManager& mgr_;
    SwingAnim& manim_;
    const msm2::state::MeleeAirTail& mtail_;
    const msm2::state::MeleeAirStateType& mtype_;
};

// HeroStateMeleeAirLocal's motion calls on the host (no time stop, no CeilingCushioner or vertical-offset component port).
class MeleeAirCalls final : public MeleeAirManagerAnswers<msm2::state::MeleeAirMotionCalls>, public msm2::state::MeleeAirVf39Calls {
public:
    MeleeAirCalls(FrameEnv& env, const AirFrame& f, msm2::animgraph::Graph& g, const uint8_t* proc, double enterTime,
                  const msm2::state::MeleeAirStateType& type, MeleeManager& mgr, SwingAnim& anim, const msm2::state::MeleeAirTail& tail)
        : MeleeAirManagerAnswers(f, g, mgr, anim, tail, type), env_(env), f_(f), g_(g), proc_(proc), enterTime_(enterTime), type_(type) {}

    // vf39
    void LoadEntityConfig() override { msm2::state::JumpLocalLoadEntityConfig(env_.driver(), env_); }
    float ClipRange(uint32_t key) override {
        const auto* c = env_.clip();
        if (!c) return -1.0f;
        const auto e = g_.FirstEvent(*c, key);
        return e ? e->time : -1.0f;
    }
    void FillWindow(msm2::state::TransitionWindow& w) override {
        const auto* c = env_.clip();
        if (!c) {
            msm2::state::TransitionWindowFill(w, nullptr, false);
            return;
        }
        msm2::state::TransitionWindowClip clip{ClipRange(0x3bff28c9), ClipRange(0x74afcc3f), ClipRange(0xcfa2c928),
                                               ClipRange(0x07eff416), c->duration, {}};
        for (const auto& e : g_.EventsOf(*c, 0xad5d536a)) {  // AllowHeroTransitionEvent
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) unhosted("AllowHeroTransitionEvent without AllowedTransitions");
            clip.events.push_back({*mask, e.time});
        }
        msm2::state::TransitionWindowFill(w, &clip, false);
    }
    // [cache+0x228] +0x7c: the helper's counter of moves with no target (the processor OnEnter's 0x10536a0 counts it).
    int32_t VerticalMode() override {
        const AirCombatHost* a = AirCombat(f_);
        return a ? a->mode() : 0;
    }
    void PickerWindow(const msm2::state::TransitionWindow&) override {}  // the WAM picker's lock-on (no targets)
    // 0x3b68e0(actor, -1, t): (t - the layer-0 time) / its rate, 1e30 at rate <= 0.
    float TimeTo(float t) override {
        const auto* c = g_.Current(0);
        if (!c) return 1.0f;
        const msm2::sf rate = c->rate;
        if (!(rate > msm2::sf(0.0f))) return 1e30f;
        return float((msm2::sf(t) - msm2::sf(g_.LayerTime(0))) / rate);
    }
    const msm2::state::MeleeAirStateType* StateType() override { return &type_; }
    float Height() override {
        float h;
        std::memcpy(&h, f_.mover + 0x6e0, 4);
        return h;
    }
    // vf41
    float TimeInPhase() override { return static_cast<float>(f_.now - enterTime_); }
    bool Paused() override { return f_.hooks->wam().heroHitPaused(); }  // 0x342a180: the hero's HitPause component (0xc219b00) has time left
    bool ProcessorStop() override { return proc_[0x4e4] & 0x40; }
    // 0x1053150([cache+0x228], dy): the hero's AirCombatMotion component's height step this frame (0 without one; true as in all 161 dev/airmelee-sk calls).
    bool VerticalOffset(float* dy) override {
        AirCombatHost* a = AirCombatAt(f_);
        *dy = a ? a->step() : 0.0f;
        return true;
    }
    // STAND-IN: the CeilingCushioner 0xafa230 is not ported; it passed the displacement through in 157 of the 161
    // dev/airmelee-sk calls.
    bool Cushion(float, Vec3*) override { return false; }

private:
    FrameEnv& env_;
    const AirFrame& f_;
    msm2::animgraph::Graph& g_;
    const uint8_t* proc_;
    double enterTime_;
    const msm2::state::MeleeAirStateType& type_;
};
}  // namespace

// 0x1246ca0 on the host: the heading, the facing and the stick direction toward the target.
void AirDriver::meleeFace(const AirFrame& f, bool force) {
    auto& tail = *reinterpret_cast<msm2::state::MeleeAirTail*>(drv_ + 0x3a0);
    auto& d = as<msm2::state::AirDriver>();
    MeleeAirManagerAnswers<msm2::state::MeleeAirManagerCalls> calls(f, anim_.heroGraph(), meleeMgr_, anim_, tail, meleeType_);
    msm2::state::MeleeAirFaceTarget(*reinterpret_cast<msm2::state::AirMotionDriver*>(&d), tail, force, static_cast<float>(f.now - d.enterTime), calls);
}

// The melee manager delivered the move's hit to a ped: the driver's answer handler 0x1246980 (its two subscriptions' filters hold: the
// hit is this move's). The first hit sets +0x480 bit 0 (the hero stops flying at the target: vf56 takes the manager's motion as it is);
// the speed records stop unless the action keeps them.
void AirDriver::meleeHit(const AirFrame& f, int ped) {
    if (!windup_) return;
    struct Calls final : msm2::state::MeleeAirHitCalls {
        const AirFrame& f;
        msm2::animgraph::Graph& g;
        uint32_t move;
        Calls(const AirFrame& fr, msm2::animgraph::Graph& gr, uint32_t m) : f(fr), g(gr), move(m) {}
        void VerticalHit(uint32_t move, uint32_t target, uint32_t owner) override {  // 0x10533b0([cache+0x228], move, target, drv +0x1c, 0)
            if (AirCombatHost* a = AirCombatAt(f)) a->hit(move, target, owner);
        }
        float ClipValue(uint32_t key) override {
            const msm2::animgraph::Instance* in = g.Current(0);
            const auto ev = in ? g.FirstEvent(*in, key) : std::nullopt;
            return ev ? ev->time : -1.0f;
        }
        void SlowMotion(float) override {}  // 0x10b9400 channel 2 (HeroAirAssistTimeScale): no slow motion channel is hosted
        uint64_t Resolve(uint32_t handle) override { return f.hooks->wam().actorOf(handle); }
        bool MoveKeepsSpeed() override {
            const msm2::wam::WamMove* m = f.hooks->wam().move(move);
            return m && m->def[0x451];
        }
        void LockBot(uint64_t) override {}  // 0xf272a0 on [cache+0x1a8]: not hosted (the peds are no Bots)
    };
    auto& tail = *reinterpret_cast<msm2::state::MeleeAirTail*>(drv_ + 0x3a0);
    // The hit's target as the driver knows it: the move's target of that ped.
    uint32_t target = 0;
    for (int32_t i = 0; i < tail.targetCount && i < 2; ++i)
        if (f.hooks->wam().pedOf(uint32_t(tail.targets[i])) == ped) target = uint32_t(tail.targets[i]);
    if (!target) return;
    Calls calls(f, anim_.heroGraph(), tail.move);
    uint32_t f1c;
    std::memcpy(&f1c, drv_ + 0x1c, 4);
    msm2::state::MeleeAirOnHit(*reinterpret_cast<msm2::state::AirMotionDriver*>(drv_), tail, f1c, target, calls);
}

void AirDriver::meleePreAdvance(HostWam& wam, float dt) {
    if (!windup_) return;
    wam.rateWindowStep(anim_.heroGraph(), dt);
    meleeMgr_.preAdvance(dt);
}

std::vector<WamHit> AirDriver::meleeHitsDue(float dt) {
    const msm2::animgraph::Instance* c = anim_.heroGraph().Current(0);
    if (!windup_ || meleePending_.empty() || !c || !(meleeHitTime_ <= c->Time() + ImpactFireLead(dt, c->rate))) return {};
    return std::exchange(meleePending_, {});
}

// The synced attack the guests follow while the move's clip plays (as HostMeleeSynced::enemy).
EnemyHero AirDriver::meleeEnemy(const AirFrame& f) const {
    EnemyHero e;
    e.world = f.xf;
    if (!windup_ || !meleeMgr_.live() || meleeGuestPeds_.empty() || !meleeGuestClass_) return e;
    const msm2::animgraph::Instance* c = anim_.heroGraph().Current(0);
    if (!c) return e;
    e.attack = true;
    e.time = c->Time();
    e.impact = meleeJoinTime_;
    e.lead = ImpactFireLead(f.dt, c->rate);
    const auto rel = anim_.heroGraph().FirstEvent(*c, 0xf31c709e);  // SyncedAnimReleaseEvent
    e.release = rel ? rel->time : -1.0f;
    e.guestClass = meleeGuestClass_;
    e.guests = meleeGuestPeds_;
    e.wamFlags = f.hooks->wam().user().flags;
    return e;
}

AirDriver::Motion AirDriver::motion(const AirFrame& f, AirHooks& hooks) {
    if (diving_) {
        // STAND-IN: the batch's anim time 0x28cc750 is the time in state; driver +0x18 is 1.
        const Vec3 disp = msm2::airdive::Motion(dive_, f.dt, 1.0f, static_cast<float>(f.now - diveEnter_));
        const Vec3 fwd = row(f.xf, 2);
        Vec3 rates;
        std::memcpy(&rates, f.mover + 0x5c8, sizeof rates);
        return {disp, normalized(Vec3{fwd.x, 0, fwd.z}), true, rates};
    }
    ag_.stickMin = t_.stickMin;
    ag_.stickDeadzone = t_.stickDeadzone;
    ag_.ceilMargin = t_.ceilMargin;
    ag_.frameDt = f.dt;
    auto& d = as<msm2::state::AirDriver>();
    float dt = BatchDt(d, f.dt);
    const HostAirMotionEnv::Processor kind = windup_ ? HostAirMotionEnv::Processor::MeleeAir
                                             : fall_ ? HostAirMotionEnv::Processor::Fall
                                             : dodge_ == Dodge::Air ? HostAirMotionEnv::Processor::AirDodge
                                             : dodge_ == Dodge::Jump ? HostAirMotionEnv::Processor::JumpDodge
                                                                     : HostAirMotionEnv::Processor::Jump;
    HostAirMotionEnv air(t_, cfgKind(), f, tm_, proc_, d.enterTime, anim_, kind);
    msm2::animgraph::Graph& g = anim_.heroGraph();
    FrameEnv env(d, fall_, f, tm_, proc_, ag_, air, momentum_, t_.dive, g);
    OverLedgeMotionCalls crest(row(f.xf, 3), camMgr_);
    if (overLedge_) env.crest = &crest;
    MeleeAirCalls melee(env, f, g, proc_, d.enterTime, meleeType_, meleeMgr_, anim_, *reinterpret_cast<const MeleeAirTail*>(drv_ + 0x3a0));
    if (windup_) {
        env.melee = &melee;
        env.meleeVf39 = &melee;
        // The manager component's tick comes before the state's batches (as HostMeleeSynced::step): the guests whose reaction
        // started join, the manager updates, each guest it drives is placed.
        meleeMgr_.frame({f.xf, f.dt, &anim_, hooks.meleeGuests(), AirCombatAt(f) ? AirCombatAt(f)->step() : 0.0f});
    }
    // The dodges' motion calls: the floor clamp 0x145a970 on the hero mover, the camera hint, the hunter's velocity
    // override, the hero graph's root block and facing request.
    struct DodgeMotion final : TraversalDodgeCalls, AirDodgeMotionCalls, JumpDodgeMotionCalls {
        const AirFrame& f;
        const SwingAnim& anim;
        msm2::animgraph::Graph& g;
        HostAirMotionEnv& air;
        float dt, ceilMargin;
        DodgeMotion(const AirFrame& fr, const SwingAnim& a, msm2::animgraph::Graph& gr, HostAirMotionEnv& e, float d,
                    float c)
            : f(fr), anim(a), g(gr), air(e), dt(d), ceilMargin(c) {}
        Vec3 FloorClamp(const Vec3& r) override {
            return msm2::mover::FloorClamp(*reinterpret_cast<msm2::mover::MoverStandard*>(f.mover), f.xf.r[3].y, r, true,
                                           ceilMargin);
        }
        void CameraVelHint(const Vec3& v) override {
            std::memcpy(f.camMgr + 0x14c, &v, 12);
            f.camMgr[0x158] = 1;
        }
        void Push(const Vec3& p) override { f.hunter->velocityOverride(p); }
        Vec3 LayerRootTranslation() override { return Layer0FrameRoot(anim, g).t; }  // 0x28ccad0 out +0x14
        RootMotion GraphRoot() override {
            const auto r = Layer0FrameRoot(anim, g);
            RootMotion m{};
            m.rot = r.q;
            m.disp = r.t;
            return m;
        }
        float AnimTime() override { return g.LayerTime(0); }
        float TimeInPhase() override { return g.LayerTime(0); }  // 0x3673d20 -> 0x28cc750
        void RequestFacing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
            GraphFacing w(anim, g, f.xf, dt);
            msm2::anim::RequestFacing(r, facing, w);
        }
        void SendRootMotion(const Vec3& disp, const Vec3& facing) override {
            const uint8_t one = 1;
            air.MsgSet(0xcb86ef8f, &disp, 12);
            air.MsgSet(0xb37847ee, &facing, 12);
            air.MsgSet(0x7a248ff0, &one, 1);
            air.MsgSend();
        }
        float StateDt() override { return dt; }
        // 0x1053150: the vertical offset component has no entity (the JumpDodge off a wall does not start it).
        bool Lift(float* lift) override {
            *lift = 0.0f;
            return false;
        }
        Vec3 Cushion(const Vec3& disp, float) override { return disp; }  // STAND-IN: CeilingCushioner 0xafa230
    } dodgeCalls(f, anim_, g, air, dt, t_.ceilMargin);
    // HeroStateAirHitReactLocal vf57 0x12c14a0's calls.
    struct HitFacing final : AirHitReactVf57Calls {
        const AirFrame& f;
        const SwingAnim& anim;
        const msm2::animgraph::Graph& g;
        double enterTime;
        HitFacing(const AirFrame& fr, const SwingAnim& a, const msm2::animgraph::Graph& gr, double t)
            : f(fr), anim(a), g(gr), enterTime(t) {}
        float TimeInState() override { return static_cast<float>(f.now - enterTime); }
        GraphRootMotion ClipFacing() override {  // 0x28ccad0: the +0x538 record's rotation and translation
            const auto r = Layer0FrameRoot(anim, g);
            return {r.q, r.t};
        }
        const Mat4& Transform() override { return f.xf; }
        Quat FrameRoot() override { return Layer0FrameRoot(anim, g).q; }  // graph +0x53c
    } hitFacing(f, anim_, g, d.enterTime);
    if (hitReact_) env.hitReact = &hitFacing;
    if (dodge_ == Dodge::Traversal) env.dodge = &dodgeCalls;
    if (dodge_ == Dodge::Air) env.airDodge = &dodgeCalls;
    if (dodge_ == Dodge::Jump) env.jumpDodge = &dodgeCalls;
    if (fall_) {
        FallFrameA(d, dt, ag_.airTime, camFlag_, env);
    } else if (dodge_ == Dodge::Air) {  // batch A 0x12bfe10
        struct Calls final : AirDodgeBatchCalls {
            FrameEnv& env;
            const AirFrame& f;
            float dt;
            Calls(FrameEnv& e, const AirFrame& fr, float d) : env(e), f(fr), dt(d) {}
            void Cache178Exit() override {}
            float TargetDelay() override { throw std::logic_error("AirDodge batch: a target's hold"); }
            float TimeInState() override { return env.TimeInState(); }
            void Cache178Start() override { throw std::logic_error("AirDodge batch: a target's hold"); }
            void Motion() override { env.Motion(dt); }
        } calls(env, f, dt);
        AirDodgeBatchA(as<AirMotionDriver>(), *reinterpret_cast<AirDodgeTail*>(drv_ + 0x3a0), calls);
    } else if (dodge_ == Dodge::Jump) {  // batch A 0x12e3ab0
        struct Calls final : JumpDodgeBatchCalls {
            FrameEnv& env;
            const AirFrame& f;
            TransitionManager& tm;
            msm2::animgraph::Graph& g;
            float dt;
            Calls(FrameEnv& e, const AirFrame& fr, TransitionManager& t, msm2::animgraph::Graph& gr, float d)
                : env(e), f(fr), tm(t), g(gr), dt(d) {}
            void Motion() override { env.Motion(dt); }
            uint64_t Cache178Lock() override { throw std::logic_error("JumpDodge batch: a target's lock"); }
            float ActorValue(uint32_t) override { throw std::logic_error("JumpDodge batch: a target's lock"); }
            float Lock7e0(uint64_t) override { throw std::logic_error("JumpDodge batch: a target's lock"); }
            void Cache178Set(float) override { throw std::logic_error("JumpDodge batch: a target's lock"); }
            float AnimTime() override { return g.LayerTime(0); }
            uint64_t Entity(uint32_t) override { return 0; }
            void TargetFlag(uint64_t, bool) override { throw std::logic_error("JumpDodge batch: a target"); }
            void Cache1a8Clear() override { throw std::logic_error("JumpDodge batch: a target"); }
            float TimeInState() override { return env.TimeInState(); }
            void Consume(uint32_t b) override { f.input->consume(b, 0.0f, 0, false); }
            void TmMinTime(float t) override { TmSet<float>(tm, 0x9c, 0.2f > t ? 0.2f : t); }  // 0x113a470
        } calls(env, f, tm_, g, dt);
        uint8_t* b = drv_;
        JumpDodgeBatchA(as<AirMotionDriver>(), b[0x360], b[0x36a], as<JumpLocal>().f268,
                        *reinterpret_cast<JumpDodgeTail*>(drv_ + 0x3a0), calls);
    } else if (airFire_) {  // batch A 0x1221dc0 for this instance: the target aim, the fire timer, the step row, DriverUpdate
        AirFireCalls calls(*this, f, *weapon_);
        calls.driverUpdate = [&](float step) { env.Motion(step); };
        env.airFire = &calls;
        // STAND-IN: no world time scale is hosted (MSM2 ramps it to 0.5 for the shot): 0xc10e6a0 is 1 and 0xc10e6e8 the frame's dt.
        env.airFireGlobals = {1.0, double(f.dt)};
        msm2::state::AirFireLocalBatchStep(as<msm2::state::AirFireLocal>(), dt, calls);
        env.airFire = nullptr;
    } else {
        env.Motion(dt);
    }
    // The dodge drivers' +0x10 batches 0x12c0000 / 0x12e3d70: the targeting's dodge-to-wall probes. AirDodge's last
    // step 0x3533ae0 turns its intro velocity +0x3c4 by [cache+0x100]'s platform entity, which the host does not have.
    if (dodge_ == Dodge::Air || dodge_ == Dodge::Jump) {
        const float f270 = as<JumpLocal>().f270;
        const float end = f270 > 0.0f ? f270 : g.LayerDuration(0);
        const float progress = DodgeWallProgress(end, g.LayerTime(0));
        const DodgeConfig& c = f.dodge->config();
        hooks.dodgeWallArm(dodge_ == Dodge::Air
                               ? AirDodgeWallProbe(progress, c.airToWall)
                               : JumpDodgeWallProbe(progress, as<AirMotionDriver>().hvel, as<AirMotionDriver>().vy,
                                                    c.jumpToWall));
    }
    UpdateEnv uenv(d, f);
    JumpLocalUpdate(d, dt, f.now, uenv);
    if (windup_) meleeFace(f, false);  // HeroStateMeleeAirLocal's update 0x1246c80: 0x1246ca0 after HeroStateJumpLocal_Update
    auto& p = *reinterpret_cast<FallProc*>(proc_);
    if (fall_) {
        HostPredict::velocity(p, air.res, f.dt);
        fallProc_.update(p, f, tm_);
    } else {
        predict_.air(*f.world, f.mover, p, row(f.xf, 3), air.res, f.dt);
        // Batch A 0x12df410 in order: vf29, vf31 (the air lean; HeroStateMeleeAir's 0x1243bf0 and
        // HeroStateAirHitReact's 0x12c0d00 are empty), vf30.
        if (!windup_ && !hitReact_) fallProc_.jumpLean(p, f, tm_);
        jumpRate(p, f);
        if (jumpClass(p.type) != kStateMeleeAir) jumpLines(f);
    }
    if (tricking_) trick_.frame(proc_, tm_, trickFrame(f), trickAnim_);
    const Vec3 rates = windup_ ? MeleeAirFacingRates() : fall_ ? FallFacingRates(p, air.rateScale) : JumpFacingRates(p);
    return {air.res, air.facing, air.turn != 0, rates};
}

}  // namespace msm2host
