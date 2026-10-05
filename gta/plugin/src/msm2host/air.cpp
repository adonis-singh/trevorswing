#include "air.h"

#include <cfloat>
#include <cstdio>
#include <cstring>
#include <functional>
#include <optional>
#include <stdexcept>
#include <vector>

#include "aim.h"
#include "answers.h"
#include "camera.h"
#include "coords.h"
#include "msm2/airdive_motion.h"
#include "msm2/animgraph.h"
#include "msm2/camera_target.h"
#include "msm2/jump_camera.h"
#include "msm2/state_air_onexit.h"
#include "msm2/state_jump_exit.h"
#include "msm2/tm_update.h"
#include "msm2/tracker_timers.h"
#include "msm2/wallcrawl_grasp.h"
#include "msm2/zip_target.h"
#include "perks.h"
#include "ported.h"
#include "scaledledge_base.h"
#include "zip.h"

namespace msm2host {

using namespace msm2::state;
using msm2::Quat;

namespace {

// 0x99c1824, 0x99e7a94, 0x99e8150; the global swing request block is never live in the host (expiry -inf).
const msm2::state::AirGlobals kCheckGlobals{0.12f, 2.2f, 0.2f, {{}, {}, -DBL_MAX}};

[[noreturn]] void unhosted(const char* what) { throw std::runtime_error(std::string("air: not hosted: ") + what); }

//1105420 must own the input/eligibility route; only its vf33 dispatch enters TraversalDodge.
class DodgeTransitionHost final : public DodgeTransitionCalls {
public:
    DodgeTransitionHost(AirDodgeBinding& b, std::optional<DodgeRequest>& request) : b_(b), request_(request) {}
    Vec3 DodgeDirection(const Vec3& d) override { return DodgeManagerDirection(b_.manager, d, b_.managerEnv); }
    float JumpGravity() override { return b_.transitionEnv.JumpGravity(); }
    void TrackerSpeedLimit() override { b_.transitionEnv.TrackerSpeedLimit(); }
    uint64_t HeroHandle() override { return b_.transitionEnv.HeroHandle(); }
    const DodgeTuning& Tuning() override { return b_.tuning; }
    bool Request(const DodgeRequest& r) override {
        if (!b_.transitionEnv.Request(r)) return false;
        request_ = r;
        return true;
    }
    bool InputHeld() override { return b_.transitionEnv.InputHeld(); }
    void Consume() override { b_.transitionEnv.Consume(); }
private:
    AirDodgeBinding& b_;
    std::optional<DodgeRequest>& request_;
};

class DodgeJumpHost final : public TransitionJumpEnv {
public:
    DodgeJumpHost(AirDodgeBinding& b, msm2::zip::WebZipManager& zip, std::optional<DodgeRequest>& request,
                  const TransitionManager& tm)
        : b_(b), zip_(zip), request_(request), tm_(tm) {}
    JumpMotionConfig MotionConfig(uint32_t t) override { return b_.jumpEnv.MotionConfig(t); }
    float StickInput() override { return b_.jumpEnv.StickInput(); }
    uint32_t TraversalAnim(uint32_t o) override { return b_.jumpEnv.TraversalAnim(o); }
    bool OverrideAnim(uint32_t* a) override { return b_.jumpEnv.OverrideAnim(a); }
    float HeroGravity() override { return b_.jumpEnv.HeroGravity(); }
    int32_t DodgeType(uint8_t k, const SwingJumpData* d, float s, bool bit) override {
        return b_.jumpEnv.DodgeType(k, d, s, bit);
    }
    bool TrackerTarget() override { return b_.jumpEnv.TrackerTarget(); }
    int32_t TrackerMode() override { return b_.jumpEnv.TrackerMode(); }
    bool RequestTrackerJump(const TrackerJumpRequest&) override { unhosted("SplineDodge processor"); }
    bool PressedAlt(uint32_t b, float w) override { return b_.jumpEnv.PressedAlt(b, w); }
    bool Held(uint32_t b) override { return b_.jumpEnv.Held(b); }
    bool ActionDown(uint32_t a) override { return b_.jumpEnv.ActionDown(a); }
    bool Pressed(uint32_t b, float w) override { return b_.jumpEnv.Pressed(b, w); }
    bool InputQueued() override { return b_.jumpEnv.InputQueued(); }
    const DodgeEntry& Entry(int32_t t) override { entryType_ = t; return b_.config.entry(t); }
    Vec3 DirectionHint() override { return DodgeManagerDirectionHint(b_.manager); }
    uint64_t VolumeHandle() override { return b_.jumpEnv.VolumeHandle(); }
    const void* Resolve(uint64_t h) override { return b_.jumpEnv.Resolve(h); }
    Vec3 EntityPos(const void* e) override { return b_.jumpEnv.EntityPos(e); }
    int32_t TargetKind(const void* e, const Vec3& d) override { return b_.jumpEnv.TargetKind(e, d); }
    Vec3 DodgeDirection(const Vec3& d) override { return DodgeManagerDirection(b_.manager, d, b_.managerEnv); }
    uint32_t EntryClass(const DodgeEntry&) override { return DodgeConfig::entryClass(entryType_); }
    bool LedgeTangent(Vec3& t) override { return b_.jumpEnv.LedgeTangent(t); }
    bool AssistMode() override { return b_.jumpEnv.AssistMode(); }
    bool JumpOffTarget(uint32_t& f) override { return b_.jumpEnv.JumpOffTarget(f); }
    Vec3 MoverVelocity() override { return b_.jumpEnv.MoverVelocity(); }
    bool AirDodgeBlocked() override { return b_.jumpEnv.AirDodgeBlocked(); }
    bool TraversalDodge(const void*) override {
        DodgeTransitionHost calls(b_, request_);
        return TransitionTraversalDodge(tm_, zip_, b_.typeId, calls);
    }
    uint64_t EntityHandle(const void* e) override { return b_.jumpEnv.EntityHandle(e); }
    bool Request(uint32_t, const JumpDodgeRequest&) override { unhosted("JumpDodge/AirDodge processor"); }
    bool InputHeld() override { return b_.jumpEnv.InputHeld(); }
    void Consume() override { b_.jumpEnv.Consume(); }
private:
    AirDodgeBinding& b_;
    msm2::zip::WebZipManager& zip_;
    std::optional<DodgeRequest>& request_;
    const TransitionManager& tm_;
    int32_t entryType_ = 0;
};

// The base Jump lifecycle uses the host's owned records; terminal actor services retain their real provider.
class DodgeProcEnterHost final : public DodgeProcCalls {
public:
    DodgeProcEnterHost(AirDodgeBinding& b, FallProc& proc, std::function<void()> enter,
                       const Mat4& actor, msm2::animgraph::Graph& graph)
        : b_(b), proc_(proc), enter_(std::move(enter)), actor_(actor), graph_(graph) {}
    msm2::Mat3 ActorRows() override {
        return {{{actor_.r[0].x, actor_.r[0].y, actor_.r[0].z},
                {actor_.r[1].x, actor_.r[1].y, actor_.r[1].z},
                {actor_.r[2].x, actor_.r[2].y, actor_.r[2].z}}};
    }
    void SetTag(uint32_t v, uint32_t t) override { graph_.SetTag(v, t); }
    void JumpOnEnter() override { enter_(); }
    uint64_t DodgeDataOf(uint8_t type) override {
        //1086810 returns10862e0 only for actual HeroDodgeJump class; no replacement entry.
        if (DodgeConfig::entryClass(type) != 0xc5043bf2) unhosted("TraversalDodge's HeroDodgeJump data");
        return reinterpret_cast<uint64_t>(&b_.config.entry(type));
    }
    void MacroSet(uint32_t f) override { b_.actorEnter.MacroSet(f); }
    void ProcFlags(uint32_t f) override { proc_.procFlags |= f; }  //119e120
    uint32_t DamageModifier(float a, float b, float d) override { return b_.actorEnter.DamageModifier(a, b, d); }
    uint32_t HandleId(const uint8_t* h) override { return b_.actorEnter.HandleId(h); }
    bool EntityExists(uint32_t h) override { return b_.actorEnter.EntityExists(h); }
    bool CollisionObject() override { return b_.actorEnter.CollisionObject(); }
    void Ignore(uint32_t h) override { b_.actorEnter.Ignore(h); }
    bool HasGraph() override { return b_.actorEnter.HasGraph(); }
    void PinTag(uint32_t v) override {
        //1387fce resolves layer0's actual instance before28daca0; a graph with no instance does not pin.
        if (graph_.LayerInstance(0)) graph_.PinTag(v, true);
    }
    void Sound(uint32_t h) override { b_.actorEnter.Sound(h); }
private:
    AirDodgeBinding& b_;
    FallProc& proc_;
    std::function<void()> enter_;
    const Mat4& actor_;
    msm2::animgraph::Graph& graph_;
};

class DodgeProcExitHost final : public DodgeProcExitCalls {
public:
    DodgeProcExitHost(AirDodgeBinding& b, double now, std::function<void()> exit)
        : b_(b), now_(now), exit_(std::move(exit)) {}
    void JumpOnExit() override { exit_(); }
    void Release(uint32_t h) override { b_.actorExit.Release(h); }
    bool HasDodgeManager() override { return true; }  // mandatory borrowed component
    void DodgeContinue() override { DodgeManagerContinue(b_.manager, now_, b_.managerEnv); }
    bool HasMacro() override { return b_.actorExit.HasMacro(); }
    void MacroClear(uint32_t f) override { b_.actorExit.MacroClear(f); }
    bool CollisionObject() override { return b_.actorExit.CollisionObject(); }
    bool EntityExists(uint32_t h) override { return b_.actorExit.EntityExists(h); }
    void Unignore(uint32_t h) override { b_.actorExit.Unignore(h); }
    bool HasRope() override { return b_.actorExit.HasRope(); }
    void ExitChannel(uint32_t a, uint32_t b) override { b_.actorExit.ExitChannel(a, b); }
    void Sound(uint32_t h) override { b_.actorExit.Sound(h); }
private:
    AirDodgeBinding& b_;
    double now_;
    std::function<void()> exit_;
};

class DodgeStartHost final : public DodgeStartCalls {
public:
    DodgeStartHost(AirDodgeBinding& b, double now) : b_(b), now_(now) {}
    uint32_t DodgeManagerActive() override {
        uint32_t active; std::memcpy(&active, b_.manager.b + 0x1d30, 4); return active;
    }
    void DodgeStart(uint32_t type, const Vec3& dir) override {
        DodgeManagerStart(b_.manager, now_, type, 0, &dir, true, b_.startEnv);
    }
private:
    AirDodgeBinding& b_;
    double now_;
};

constexpr float kDiveMinHeight = 16.0f;  // .data 0x99c1880

// Processor vf24, the landing rate floor: HeroStateJump 0x12dcd80, HeroStateJumpDismount 0x12e00c0 (0.1),
// HeroStateJumpOverLedge 0x12f3160 (0.25).
float LandMinRate(const FallProc& p, bool dismount, bool overLedge) {
    return dismount ? 0.1f : overLedge ? 0.25f : JumpProcessorRate(p);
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
    JumpRateCalls(msm2::animgraph::Graph& g, const FallProc& p, float timeInState, bool dismount, bool overLedge)
        : g_(g), p_(p), timeInState_(timeInState), dismount_(dismount), overLedge_(overLedge) {
        const msm2::animgraph::Instance* in = g.Current(0);
        clock_ = {in != nullptr, in ? in->flags : 0, in ? in->phase : 0, in ? in->duration : 0, in ? in->rate : 0};
    }
    const ClipClock& Clip() override { return clock_; }
    float LayerTime() override { return g_.LayerTime(0); }
    float LayerDuration() override { return g_.LayerDuration(0); }
    float LayerRate() override { return clock_.present ? clock_.rate : 1.0f; }  // 0x28cc700: 1 without an instance
    float TimeInState() override { return timeInState_; }
    float TimeToLand() override { return JumpVf28(p_); }
    float LandMinRate() override { return msm2host::LandMinRate(p_, dismount_, overLedge_); }
    float LandMaxRate() override { return 5.0f; }
    float MinRate() override { return dismount_ ? 1.0f : 0.5f; }
    float MaxRate() override { return 1.2f; }
    void SetRate(float r) override { g_.SetRate(r, 0); }

private:
    msm2::animgraph::Graph& g_;
    const FallProc& p_;
    ClipClock clock_;
    float timeInState_;
    bool dismount_, overLedge_;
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
    std::function<bool()> melee;              // AirDriver::windupRequest on this frame
    bool sling = false;  // result Zip is vf129's AutoLaunchSling
    TransitionManager* tm = nullptr;
    HostAirTrick* trick = nullptr;
    float heroGravity = 0;
    bool trickRequested = false;
    bool meleeRequested = false;
    bool inTrick = false;
    bool fall = false;
    bool dismount = false;  // HeroStateJumpDismountLocal's vf38 and vf64
    bool overLedge = false;
    bool dodging = false;
    const FrameClock* clk = nullptr;
    const AirTuning::Dive* dive = nullptr;
    std::optional<msm2::abilities::AirDiveRequest> diveRequest;
    std::optional<std::pair<Vec3, FallRequest>> fallRequest;
    // The requested swing starts after the current state's OnExit (the fall's clears mover +0x77c 0xa0, which
    // SwingProcOnEnter sets).
    std::optional<SwingStartData> swing;
    std::optional<DodgeRequest> dodgeRequest;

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
    bool Vf25() override { return false; }
    bool Vf26() override {
        if (dodging) {
            DodgeExitHost calls(*this);
            return DodgeVf26(calls);
        }
        return jumpLanding();
    }
    bool jumpLanding() {
        const auto& mover = *reinterpret_cast<const msm2::mover::MoverStandard*>(f_.mover);
        return JumpVf26(d_, Entity(), reinterpret_cast<const FallProc&>(proc_).flags474,
                        mover.surfaceNormal.y, mover.contactTime);
    }
    bool Vf27() override {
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
        if (dodging) {
            DodgeExitHost calls(*this);
            return DodgeVf29(d_, calls);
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
        if (!trick->slot(*tm, d_.type, d_.gravity, JumpVf28(reinterpret_cast<const FallProc&>(proc_)), TimeInState(),
                         height, fa0, heroGravity))
            return false;
        trickRequested = true;
        return true;
    }
    // HeroStateJumpLocal vf33 0x12ea880 (the fall drivers' too).
    bool Vf33() override {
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
    bool Vf35() override { return false; }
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
    bool Vf64() override { return !dismount || HostDismount::vf64(TimeInState(), JumpVf28(reinterpret_cast<const FallProc&>(proc_))); }
    bool Vf66() override { return true; }
    bool Vf67() override { return true; }
    bool Vf68() override { return true; }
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
    bool jump(float window, uint32_t flags, const SwingJumpData& data) {
        // Without the dodge states (no Dodge actor/component binding on this host) the dodge button does nothing in
        // the air: TransitionJump declines, as it does in MSM2 while the button is up.
        if (!f_.dodge) return false;
        f_.dodge->validate();
        if (!f_.zipManager) unhosted("Dodge WebZipManager");
        TransitionJumpWorld world = f_.dodge->world(f_);
        //1105420 reads the actual live manager's predicates, not a copied/synthetic eligibility answer.
        world.managerFlags = f_.dodge->manager.b[0x1d96];
        std::memcpy(&world.managerF1cf4, f_.dodge->manager.b + 0x1cf4, 4);
        DodgeJumpHost calls(*f_.dodge, *f_.zipManager, dodgeRequest, *tm);
        return TransitionJump(*tm, window, nullptr, 0, flags, &data, nullptr, -1.0f, -1, world, calls);
    }
    bool Tm6d0() override {
        if (!h_.perch(false)) return false;
        result = AirDriver::Result::Perch;
        return true;
    }
    bool Tm1c0() override { return false; }
    bool TmF8() override { return false; }
    bool Tm1f8() override { return false; }
    bool Tm170() override {
        if (!h_.meleeWindup() || !melee()) return false;
        meleeRequested = true;
        return true;
    }
    bool WebYank() override { return false; }
    bool Tm130() override { return false; }
    bool Tm688() override { return false; }
    bool Tm140() override { return false; }
    bool Tm490() override { return false; }
    bool Tm128() override { return false; }
    bool WebLineFire() override { return false; }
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
        bool AnimDone() override { return o_.f_.dodge->animDone(); }
        float JumpGravity() override { return o_.f_.dodge->transitionEnv.JumpGravity(); }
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
            if (!o_.dodging) return velocity;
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
    AirCombatMotionBytes* AirCombatMotion() override { return nullptr; }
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
                   kClassLedgeCrestLocal = 0xb2384e0, kClassTraversalDodgeLocal = 0xb2548a0;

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
        case kClassTraversalDodgeLocal: return true;
        default: return false;
    }
}

// The Jump/Fall driver OnExit's objects outside the tracker and TM: the host has none of the components it finds
// (move input lock, trick rewards, stuck-fall tracker, moving surface rider, wingsuit manager, camera shaker)
// nor live handles. The optional native Dodge binding supplies that component when it exists.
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
    uint32_t Dodge1d30() override {
        uint32_t active = 0;
        if (f_.dodge) std::memcpy(&active, f_.dodge->manager.b + 0x1d30, 4);
        return active;
    }
    void DodgeContinue() override {
        if (!f_.dodge) unhosted("Dodge manager");
        DodgeManagerContinue(f_.dodge->manager, f_.now, f_.dodge->managerEnv);
    }
    void LandingEvent(uint32_t, const Mat4&) override { unhosted("driver OnExit: moving surface landing event"); }
    SwingDiveExitConfig DiveExitConfig() override {
        const auto g = [&](uint32_t off) {
            float v;
            std::memcpy(&v, f_.swingCfg + off, 4);
            return v;
        };
        return {g(0x1028), g(0x1038), g(0x103c), g(0x1040), g(0x1044)};
    }
    void ReleaseHandle(uint32_t) override {}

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
    // Set in HeroStateMeleeAirLocal: its vf39 0x1244e60 and vf41 overrides.
    msm2::state::MeleeAirMotionCalls* melee = nullptr;
    msm2::state::MeleeAirVf39Calls* meleeVf39 = nullptr;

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
        if (!meleeVf39) return JumpMotionEnv::Vf39(d);
        msm2::state::MeleeAirVf39(*reinterpret_cast<AirMotionDriver*>(&d),
                                  *reinterpret_cast<msm2::state::MeleeAirTail*>(reinterpret_cast<uint8_t*>(&d) + 0x3a0),
                                  d.cfgLoaded, d.f268, d.f294, *meleeVf39);
    }
    void Vf41(float dt) override {
        auto& d = *reinterpret_cast<AirMotionDriver*>(&d_);
        if (melee) AirMotionMeleeAir(d, dt, f_.xf, ag_, air_, *melee);
        else if (dodge) AirMotionDodge(d, dt, f_.xf, ag_, air_, *dodge);
        else if (crest) AirMotionOverLedge(d, dt, f_.xf, ag_, air_, *crest);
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
    uint32_t DodgeCount() override {
        uint32_t active = 0;
        if (f_.dodge) std::memcpy(&active, f_.dodge->manager.b + 0x1d30, 4);
        return active;
    }
    void DodgeContinue() override {
        if (!f_.dodge) unhosted("Dodge manager");
        DodgeManagerContinue(f_.dodge->manager, f_.now, f_.dodge->managerEnv);
    }
    bool ButtonPressed(uint32_t id, float window) override { return f_.input->pressed(id, window); }
    void ButtonConsume(uint32_t id) override { f_.input->consume(id, 0.0f, 0, false); }
    float Axis(uint32_t, float) override { unhosted("air dodge axis"); }
    msm2::Mat3 CameraBasis() override { unhosted("air dodge camera"); }
    void Dodge(const Vec3&) override { unhosted("air dodge"); }
    void SendFallAction(const Vec3&) override { unhosted("air dodge"); }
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
        case kJumpSprint: return sprintJump;
        case kJumpStand: return standJump;
        case kJumpPerch: return perchJump;
        case kJumpParkourLaunch: return parkourLaunch;
        case kJumpLedgeDown: return ledgeDown;
        case kJumpLedgeHandPlant: return ledgeHandPlant;
        case kJumpLedgeStepDown: return ledgeStepDown;
        case kJumpCrawlPerch: return crawlPerchJump;
        case kJumpHandspring: return handspringJump;
        default: throw std::runtime_error("air: no snapshot for jump type " + std::to_string(type));
    }
}

namespace {
void loadAirDive(const std::string& path, AirTuning::Dive& d) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    uint8_t b[8 + sizeof d + 1];
    size_t n = fread(b, 1, sizeof b, f);
    fclose(f);
    if (n != 8 + sizeof d || std::memcmp(b, "TSDIVE01", 8) != 0) throw std::runtime_error("bad air dive tuning " + path);
    std::memcpy(&d, b + 8, sizeof d);
}
}  // namespace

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
    if (std::memcmp(magic, "TSAIR017", 8) != 0) throw std::runtime_error("bad air tuning magic " + path);
    auto t = std::make_unique<AirTuning>();
    for (AirTuning::Kind* k :
         {&t->swingJump, &t->jump, &t->fall, &t->launchJump, &t->pointLaunchJump, &t->airTrick, &t->wallJump,
          &t->overLedge, &t->wallAttach, &t->meleeAir, &t->sprintJump, &t->standJump, &t->perchJump,
          &t->parkourLaunch, &t->ledgeDown, &t->ledgeHandPlant, &t->ledgeStepDown, &t->crawlPerchJump,
          &t->handspringJump}) {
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
    loadAirDive(path.substr(0, path.rfind('.')) + ".tad", t->airDive);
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
    JumpAction(p, calls);
}

Vec3 HostAirMotionEnv::MoverDisp() {
    return msm2::state::MoverPlanarVelocity(*reinterpret_cast<const msm2::state::MoverStandard*>(f_.mover));
}

Vec3 HostAirMotionEnv::TrackerFacing() { unhosted("0xf30380 tracker facing"); }

bool HostAirMotionEnv::Vertical(float, float, float, float*) { unhosted("0xfaa7b0 vertical override"); }

float HostAirMotionEnv::TmTurnScale() { return TmGet<float>(tm_, 0xaf8); }

// ---- AirDriver

void AirDodgeBinding::validate() const {
    if (!world || !animDone) throw std::logic_error("air: incomplete native Dodge binding");
}

AirDriver::AirDriver(const AirTuning& t, float heroGravity, const msm2::state::FallMomentumConfig& momentum,
                     const TrickTuning& trick, TrickAnim& trickAnim, SwingAnim& anim, const uint32_t* animVars)
    : t_(t), heroGravity_(heroGravity), momentum_(momentum), trick_(trick), trickAnim_(trickAnim), anim_(anim),
      fallProc_(anim.heroGraph(), predict_, animVars) {
    std::memcpy(fallImage_, t.fall.proc, sizeof fallImage_);
}

void AirDriver::reset() {
    if (dodge_) throw std::logic_error("air: active Dodge requires its native exit before reset");
    if (dismountLock_) exitDismount();
    tm_ = {};
    diving_ = false;
    overLedge_ = false;
    windup_ = false;
    inFall_ = false;
    inJump_ = false;
    driverLive_ = false;
    dodge_ = nullptr;
}

void AirDriver::stateChanged(double now) {
    if (driverLive_) throw std::logic_error("air: a state entered with the jump driver not left");
    tm_.stateTime = now;
}

namespace {
// MoverStandard +0x77c, which HeroStateJumpBase's OnEnter and vf13 write.
void moverFlags(uint8_t* mover, uint32_t keep, uint32_t set) {
    uint32_t v;
    std::memcpy(&v, mover + 0x77c, 4);
    v = (v & keep) | set;
    std::memcpy(mover + 0x77c, &v, 4);
}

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

void AirDriver::leaveFall(uint32_t next, const FallData* nextData, const AirFrame& f) {
    if (inJump_) {
        const auto baseExit = [&] {
            if (dodge_)
                fallProc_.jumpExit(*reinterpret_cast<FallProc*>(proc_), next, nextData, f, tm_, dodge_->processorServices);
            else {
                moverFlags(f.mover, 0xefffff5f, 0);  // Existing unbound Jump vf13 adapter.
                f.lines->ReleaseDelayed();
            }
            inJump_ = false;
        };
        if (dodge_) {
            DodgeProcExitHost calls(*dodge_, f.now, baseExit);
            DodgeProcOnExit(*reinterpret_cast<const DodgeProcTail*>(proc_ + 0x498), calls);
            dodge_ = nullptr;
        } else baseExit();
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
    if (fall_)
        FallDriverOnExit(as<FallDriver>(), next, o, env);
    else if (dodge_) {
        struct Calls final : DodgeLeaveCalls {
            std::function<void()> exit;
            DodgeLeaveCalls& services;
            Calls(std::function<void()> x, DodgeLeaveCalls& s) : exit(std::move(x)), services(s) {}
            void JumpOnExit() override { exit(); }
            void CameraHintClear() override { services.CameraHintClear(); }
            void HunterVelocityOverride() override { services.HunterVelocityOverride(); }
        } calls([&] { JumpDriverOnExit(as<FallDriver>(), next, o, env); }, dodge_->leaveEnv);
        DodgeOnExit(calls);
    } else
        JumpDriverOnExit(as<FallDriver>(), next, o, env);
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
                default: return kClassJumpLandIdleLocal;
            }
        case Result::Zip: return sling ? kClassAutoLaunchSlingLocal : kClassWebZipLocal;
        case Result::Glide: return kClassWingsuitGlideLocal;
        case Result::PointLaunch: return kClassZipToPointLaunchLocal;
        case Result::LedgeCrest: return kClassLedgeCrestLocal;
        case Result::WallRun: return kClassWallRunMoveLocal;
        case Result::WallCrawl: return kClassWallCrawlEnterLocal;
        case Result::Perch: return kClassPerchEnterLocal;
        case Result::SwingKick: return kClassMeleeTweakSyncLocal;
        case Result::SprintMount: return kClassSprintMountLocal;
        case Result::LedgeGrab: return kClassScaledAnimToLedgeLocal;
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
    std::memcpy(proc_, fall ? fallImage_ : kind_->proc, sizeof proc_);
    as<msm2::state::AirDriver>().enterTime = f.now;
    reinterpret_cast<JumpProcessor*>(proc_)->start = row(f.xf, 3);
    fall_ = fall;
    diving_ = false;
    tricking_ = false;
    overLedge_ = false;
    windup_ = false;
    dodge_ = nullptr;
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

void AirDriver::enterDodge(const DodgeRequest& request, const AirFrame& f) {
    if (!f.dodge || !f.zipManager) unhosted("Dodge actor/component binding");
    f.dodge->validate();
    FallData data;
    std::memcpy(&data, &request, sizeof data);
    // Preserve the actual request memory for base readers; both Dodge tails consume the complete c4 request.
    begin(data.type, false, f, kClassTraversalDodgeLocal, kStateTraversalDodge, &data);
    kind_ = &f.dodge->air;
    std::memcpy(drv_, kind_->drv, sizeof kind_->drv);
    std::memcpy(proc_, kind_->proc, 0x498);
    as<msm2::state::AirDriver>().enterTime = f.now;
    reinterpret_cast<JumpProcessor*>(proc_)->start = row(f.xf, 3);
    dodge_ = f.dodge;
    struct Calls final : DodgeEnterCalls {
        std::function<void()> enter;
        const AirFrame& frame;
        Calls(std::function<void()> e, const AirFrame& f) : enter(std::move(e)), frame(f) {}
        void JumpOnEnter() override { enter(); }
        void TrackerFallMode0() override { msm2::tracker::SetFallMode(*frame.tracker, *frame.trackerHost, 0, 0, false); }
        msm2::zip::WebZipManager& ZipManager() override { return *frame.zipManager; }
    } calls([&] { driverEnter(data, f); }, f);
    const auto* bytes = reinterpret_cast<const uint8_t*>(&request);
    DodgeOnEnter(drv_[0x362], *reinterpret_cast<DodgeTail*>(drv_ + 0x3a0), bytes, calls);
    auto& proc = *reinterpret_cast<FallProc*>(proc_);
    DodgeProcEnterHost enter(*dodge_, proc, [&] { jumpProcEnter(data, f); }, f.xf, anim_.heroGraph());
    DodgeProcOnEnter(proc.leanAnim, *reinterpret_cast<DodgeProcTail*>(proc_ + 0x498), bytes, enter);
}

void AirDriver::jumpProcEnter(const FallData& d, const AirFrame& f) {
    inJump_ = true;
    std::function<void()> vf37;
    if (dodge_) vf37 = [&] {
        DodgeStartHost start(*dodge_, f.now);
        DodgeProcStart(*reinterpret_cast<const DodgeProcTail*>(proc_ + 0x498), start);
    };
    fallProc_.jumpEnter(*reinterpret_cast<FallProc*>(proc_), d, f, tm_, jumpProcClass(d.type), std::move(vf37),
                        dodge_ ? &dodge_->processorServices : nullptr);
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
    if (dodge_) exitDriver(kClassFallLocal, f);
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
// The air melee move TM +0x170's attack query picks without a target: spiderman_default.wam.nodegraph's ComboAir1
// (Combo_Air_1), as dev/airmelee-sk recorded it at 0x1108c30 (move +0xd0 4, +0x1b8 0, no targets, its
// WAMHeroStateType_Air the vf11 0x1961430 defaults with MaxResidualSpeedAtImpact 2, its damage application
// WAMDamageApplicationType_Synced) and the config 0x107ddc0([cache+0x80]) +0x780 (20, 2, 1).
msm2::state::MeleeAirStateType comboAir1Type() {
    msm2::state::MeleeAirStateType t{};
    t.maxSnapXZ = 7.0f;
    t.maxSnapY = 3.5f;
    t.keepMomentum = 1;
    t.maxInitialSpeed = -1.0f;
    t.maxResidualSpeed = 2.0f;
    t.maxResidualDistance = -1.0f;
    return t;
}
const msm2::state::MeleeAirStateType kComboAir1Type = comboAir1Type();
constexpr bool kComboAir1Synced = true;
constexpr float kMeleeAirConfig[3] = {20.0f, 2.0f, 1.0f};
constexpr uint32_t kComboAir1Move = 0x200;   // the move handle 0x1108c30 passes on (query +0x00)
constexpr uint32_t kMeleeAirTypeId = 0xfbd02607;  // global 0xb23ae1c (HeroStateMeleeAir's transition data type)
constexpr uint32_t kCombatStance = 0x17ea5606;    // 0xfb9650([cache+0x1f0]) in dev/airmelee-sk

struct MeleeRequestCalls final : msm2::state::MeleeAirRequestCalls {
    std::optional<msm2::state::MeleeAirData> data;
    bool Busy() override { return false; }  // 0xf1f570([cache+0x2d8]): no such component on the host hero
    uint32_t Stance() override { return kCombatStance; }
    const float* KeepConfig() override { return kMeleeAirConfig; }
    bool Request(const msm2::state::MeleeAirData& d) override {
        data = d;
        return true;
    }
};
}  // namespace

bool AirDriver::windupRequest(const AirFrame& f) {
    msm2::state::MeleeAirMove m{{0.0f, 0.0f, 0.0f}, 4, 0};
    uint32_t query[0x24] = {};
    query[0] = kComboAir1Move;
    const msm2::state::MeleeAirTm tm{TmGet<uint32_t>(tm_, 0x7c0), TmGet<uint32_t>(tm_, 0x7c4), TmGet<uint32_t>(tm_, 0x7c8),
                                     TmGet<Vec3>(tm_, 0x700),     TmGet<Vec3>(tm_, 0x760),     TmGet<float>(tm_, 0x7d4)};
    uint32_t b60 = 0, f128 = 0;
    MeleeRequestCalls calls;
    if (!msm2::state::MeleeAirRequest(m, kComboAir1Type, query, tm,
                                      *reinterpret_cast<const msm2::state::AirMotionMover*>(f.mover), f.frame,
                                      kMeleeAirTypeId, &b60, &f128, calls))
        return false;
    TmSet<uint32_t>(tm_, 0xb60, b60);
    windupData_ = calls.data;
    return true;
}

// HeroStateMeleeAirLocal OnEnter 0x12444a0: MeleeAirEnterPre, HeroStateJumpLocal_OnEnter on the request, then
// MeleeAirEnterPost. The processor OnEnter 0x1242f30 is HeroStateJump_OnEnter on the snapshot's processor image (the
// move's fields +0x4ac..+0x4e4 as dev/swingkick-1 recorded them for the same move), then 0x1243181..0x124319b.
void AirDriver::enterWindup(const AirFrame& f) {
    if (!windupData_) throw std::logic_error("air: enterWindup without a windupRequest");
    const msm2::state::MeleeAirData md = *windupData_;
    windupData_.reset();
    FallData d{};
    std::memcpy(&d, &md, 0x9c);
    begin(kJumpMeleeAir, false, f, 0, 0, &d);
    std::memset(drv_ + sizeof kind_->drv, 0, sizeof drv_ - sizeof kind_->drv);
    auto& tail = *reinterpret_cast<msm2::state::MeleeAirTail*>(drv_ + 0x3a0);
    msm2::state::MeleeAirEnterPre(tail, md, &kComboAir1Type, row(f.xf, 2));
    driverEnter(d, f);
    msm2::state::MeleeAirEnterPost(tail, kComboAir1Synced, md);
    jumpProcEnter(d, f);
    // After HeroStateJump_OnEnter (whose rising entry leaves the clip at rate 0.001), 0x1243181..0x124319b: +0x474
    // bit 6 cleared and the hero graph's layer 0 at rate 1 (0x28ce590). The processor's vf30 / vf31 are empty
    // (0x1243be0 / 0x1243bf0).
    reinterpret_cast<FallProc*>(proc_)->flags474 &= ~0x40;
    anim_.heroGraph().SetRate(1.0f, 0);
    windup_ = true;
}

// STAND-IN for HeroStateMeleeAirLocal CheckTransitions 0x1244950, whose next move comes from the WAM combo step
// (0x119fb80 / 0x11a0420 over the move window): the kick once the windup is kWindupTime old with melee still held
// (the 14 recorded no-target kicks start 0.200..0.252 s in), Fall when melee is no longer held; the landing check
// is the driver's vf26 / vf28 (0x1244cd4), JumpLanding here: the vf28 0x1245e80 first tries TM +0x68 TransitionIdle
// once the driver's +0x278 time has passed.
AirDriver::Result AirDriver::checkWindup(const AirFrame& f, AirHooks& hooks) {
    static constexpr double kWindupTime = 0.2;
    if (hooks.grounded()) {
        windup_ = false;
        const Result r = land(f, hooks);
        exitDriver(resultClass(r, false), f);
        leaveFall(kStateOther, nullptr, f);
        return r;
    }
    if (f.now - as<msm2::state::AirDriver>().enterTime < kWindupTime) return Result::None;
    windup_ = false;
    if (hooks.meleeHeld()) {
        exitDriver(resultClass(Result::SwingKick, false), f);
        leaveFall(kStateOther, nullptr, f);
        return Result::SwingKick;
    }
    enterFall(f, nullptr);
    return Result::None;
}

void AirDriver::exitTrick(const AirFrame& f) {
    TrickExitEnv env(f, obj_, tm_);
    msm2::abilities::AirTrickExitTail(as<msm2::abilities::AirTrickLocal>(), env);
    tricking_ = false;
}

const AirTuning::Kind& AirDriver::cfgKind() const {
    const uint32_t sub = reinterpret_cast<const FallDriver*>(drv_)->f358;
    return !fall_ || sub == 0x3e || sub == kJumpFall ? *kind_ : t_.kind(sub);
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
    if (windup_) return checkWindup(f, hooks);
    const FrameClock clk = frameClock(f);
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    env.tm = &tm_;
    env.clk = &clk;
    env.land = [&] { return land(f, hooks); };
    env.melee = [&] { return windupRequest(f); };
    env.dive = &t_.airDive;
    env.trick = &trick_;
    env.heroGravity = heroGravity_;
    env.fall = fall_;
    env.dismount = dismountLock_ != nullptr;
    env.overLedge = overLedge_;
    env.dodging = dodging();
    bool taken;
    if (overLedge_)
        taken = HostOverLedge::check(as<FallDriver>().vy, overLedgeTail(), [&] {
            return AirCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env);
        });
    else
        taken = fall_ ? FallCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env)
                      : AirCheckTransitions(as<JumpLocal>(), tm_, clk, kCheckGlobals, env);
    if (env.dodgeRequest) {
        enterDodge(*env.dodgeRequest, f);
        return Result::None;
    }
    if (env.trickRequested) {
        enterTrick(f);
        return Result::None;
    }
    if (env.meleeRequested) {
        enterWindup(f);
        return Result::None;
    }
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
        leaveFall(r == Result::LedgeCrest ? kStateJumpOverLedge : kStateOther, nullptr, f);
    }
    if (env.swing) hooks.startSwing(*env.swing);
    return r;
}

AirDriver::Result AirDriver::land(const AirFrame& f, AirHooks& hooks) {
    LandingCalls env(f, hooks, tm_, anim_.heroGraph(), static_cast<float>(f.now - as<JumpLocal>().enterTime),
                     t_.diveImpactTime);
    // The transition data type ids are unread by the landing states' OnEnters.
    const LandGlobals g{0, 0, 0, t_.stickMin};
    const bool landed = fall_ ? FallLanding(as<JumpLocal>(), *reinterpret_cast<FallLocalTail*>(drv_ + 0x3a0),
                                            *reinterpret_cast<const FallProc*>(proc_), g, env)
                              : JumpLanding(as<JumpLocal>(), g, env);
    if (!landed) throw std::logic_error("air: the landing vf28 refused with every request accepted");
    if (env.perch) return Result::Perch;
    landing_ = *env.request;
    return Result::Land;
}

void AirDriver::tmUpdate(float dt, uint32_t frame, uint8_t mover716, bool airborne) {
    TmUpdateHost env(!airborne ? kStateOther
                     : diving_  ? kStateAirDive
                     : tricking_ ? kStateAirTrick2
                     : dodge_ ? 0xb2547a0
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
    jump.melee = [&] { return windupRequest(f); };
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
    if (jump.meleeRequested) {
        enterWindup(f);
        return Result::None;
    }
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
std::optional<DodgeRequest> AirDriver::transitionJump(const AirFrame& f, AirHooks& hooks, float window, uint32_t flags,
                                                       const SwingJumpData& d) {
    CheckEnv env(as<JumpLocal>(), f, hooks, *reinterpret_cast<const JumpProcessor*>(proc_),
                 *reinterpret_cast<const AirMover*>(f.mover), anim_.heroGraph());
    env.tm = &tm_;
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
    if (dodge_) {
        struct Calls final : DodgeRateCalls {
            msm2::animgraph::Graph& graph;
            explicit Calls(msm2::animgraph::Graph& g) : graph(g) {}
            void SetGraphSpeed(float s) override { graph.SetRate(s, 0); }
        } calls(g);
        return DodgeProcRate(calls);
    }
    if (tricking_) return g.SetRate(1.0f, 0);
    if (windup_) return;
    putJumpProbe(answers::Kind::JumpRate, as<JumpLocal>(), p, f, g);
    JumpRateCalls env(g, p, static_cast<float>(f.now - as<msm2::state::AirDriver>().enterTime), dismount(), overLedge_);
    JumpVf30(p, env);
}

namespace {
// HeroStateMeleeAirLocal's motion calls on the host (no target, no time stop, no CeilingCushioner or vertical-offset
// component port).
class MeleeAirCalls final : public msm2::state::MeleeAirMotionCalls, public msm2::state::MeleeAirVf39Calls {
public:
    MeleeAirCalls(FrameEnv& env, const AirFrame& f, msm2::animgraph::Graph& g, const uint8_t* proc, double enterTime,
                  const msm2::state::MeleeAirStateType& type)
        : env_(env), f_(f), g_(g), proc_(proc), enterTime_(enterTime), type_(type) {}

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
    // [cache+0x228] +0x7c: the vertical-offset component's mode, which the processor OnEnter's 0x10536a0 / 0x1053560
    // start; not ported (dev/airmelee-sk: +0x478 = window start[3] on every entry, mode <= 1 or no range).
    int32_t VerticalMode() override { return 0; }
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
    bool Paused() override { return false; }  // 0x342a180: the actor's time-stop component (0xc219b00) is absent
    bool ProcessorStop() override { return proc_[0x4e4] & 0x40; }
    // STAND-IN: 0x1053150 answered true with dy 0, as in all 161 dev/airmelee-sk calls (the component is not ported).
    bool VerticalOffset(float* dy) override {
        *dy = 0.0f;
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

AirDriver::Motion AirDriver::motion(const AirFrame& f) {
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
    HostAirMotionEnv air(t_, cfgKind(), f, tm_, proc_, d.enterTime, anim_, windup_ ? HostAirMotionEnv::Processor::MeleeAir :
                         fall_ ? HostAirMotionEnv::Processor::Fall : HostAirMotionEnv::Processor::Jump);
    FrameEnv env(d, fall_, f, tm_, proc_, ag_, air, momentum_, t_.dive, anim_.heroGraph());
    OverLedgeMotionCalls crest(row(f.xf, 3), camMgr_);
    if (overLedge_) env.crest = &crest;
    MeleeAirCalls melee(env, f, anim_.heroGraph(), proc_, d.enterTime, kComboAir1Type);
    if (windup_) {
        env.melee = &melee;
        env.meleeVf39 = &melee;
    }
    if (dodge_) env.dodge = &dodge_->motionEnv;
    if (fall_) FallFrameA(d, dt, ag_.airTime, camFlag_, env);
    else env.Motion(dt);
    UpdateEnv uenv(d, f);
    JumpLocalUpdate(d, dt, f.now, uenv);
    auto& p = *reinterpret_cast<FallProc*>(proc_);
    if (fall_) {
        HostPredict::velocity(p, air.res, f.dt);
        fallProc_.update(p, f, tm_);
    } else {
        predict_.air(*f.world, f.mover, p, row(f.xf, 3), air.res, f.dt);
        // Batch A 0x12df410 in order: vf29, vf31 (the air lean; HeroStateMeleeAir's 0x1243bf0 is empty), vf30.
        if (!windup_) fallProc_.jumpLean(p, f, tm_, dodge_ ? &dodge_->processorServices : nullptr);
        jumpRate(p, f);
        if (jumpClass(p.type) != kStateMeleeAir) jumpLines(f);
    }
    if (tricking_) trick_.frame(proc_, tm_, trickFrame(f), trickAnim_);
    const Vec3 rates = windup_ ? MeleeAirFacingRates() : fall_ ? FallFacingRates(p, air.rateScale) : JumpFacingRates(p);
    return {air.res, air.facing, air.turn != 0, rates};
}

}  // namespace msm2host
