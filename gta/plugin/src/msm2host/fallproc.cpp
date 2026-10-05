#include "fallproc.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <deque>
#include <optional>
#include <stdexcept>
#include <string>

#include "air.h"
#include "swing_anim_graph.h"

namespace msm2host {
namespace {

namespace ag = msm2::animgraph;
namespace st = msm2::state;
using st::FallAnimInstance;

constexpr uint32_t kStateJumpDodge = 0xb2464b0, kStateSwim = 0xb24b330;
constexpr uint64_t kTrackerHandle = 0x74726b31;  // any value no persisted processor handle (+0x4a0) holds
constexpr uint64_t kHeroCache = 1;
constexpr float kSwimDragSpeed = 14.0f;  // HeroTraversalConfig +0x364 SwimConfig.MinSpeedForDragFirst
constexpr uint32_t kAnimGoesToGround = 0x3ab7d134, kBlendInTime = 0x69e34f4b;  // the DDL member name hashes

[[noreturn]] void unreached(const char* what) {
    throw std::logic_error(std::string("fall processor: ") + what + " is not reached on the host");
}

// RTTI bases (data/re/rtti.tsv) of the states in fallproc.h, for the bases FallOnExit tests.
bool isA(uint64_t cls, uint32_t base) {
    if (base != kStateJump && base != kStateFall && base != kStateJumpDodge && base != kStateSwim)
        throw std::logic_error("fall processor: IsA of an untabled base");
    if (cls == base) return true;
    return base == kStateJump && (cls == kStateFall || cls == kStateSwingJump || cls == kStateJumpOverLedge ||
                                  cls == kStateJumpDismount || cls == kStateAirTrick2 || cls == kStateMeleeAir ||
                                  cls == kStateTraversalDodge);
}

// 0xf3c960
bool typeF3c960(uint32_t t) {
    if (t - 0xd > 0x30) return true;
    return !(t <= 0xf || (t >= 0x11 && t <= 0x13) || (t >= 0x20 && t <= 0x27) || t == 0x2a || t == 0x2d || t == 0x3b ||
             t == 0x3d);
}

// 0xf3c920
bool typeF3c920(uint32_t t) { return t >= 0x20 && t <= 0x27 && t != 0x23; }

}  // namespace

class HostFallProc::Env final : public st::FallProcEnv {
public:
    Env(HostFallProc& o, st::FallProc& p, const AirFrame& f, const st::TransitionManager& tm,
        std::function<void()> vf37 = {}, st::FallProcEnv* services = nullptr)
        : o_(o), p_(p), f_(f), tm_(tm), mover_(*reinterpret_cast<st::FallMover*>(f.mover)),
          vf37_(std::move(vf37)), services_(services) {}

    const Mat4& Transform() override { return f_.xf; }
    // Bound Dodge reads the actual Actor scale; the existing host hero is unscaled.
    float TransformScale() override { return services_ ? services_->TransformScale() : 1.0f; }
    float TransformScaleZ() override { return services_ ? services_->TransformScaleZ() : 1.0f; }
    // The mover placement (HostMover) reads +0x77c bit 28, which batch A sets on a fall frame (0x12df76b).
    st::FallMover& Mover() override { return mover_; }
    float TimeInState() override { return static_cast<float>(f_.now - p_.enterTime); }
    float TimeInPhase() override { return g().LayerTime(0); }
    double FrameDt() override { return f_.dt; }
    double FrameNow() override { return f_.now; }
    uint32_t ActorHandle() override { return services_ ? services_->ActorHandle() : 1; }

    uint32_t LayerHandle() override {
        const ag::Instance* in = g().Current(0);
        return in ? in->handle : 0;
    }
    const FallAnimInstance* Instance(uint32_t h) override {
        const ag::Instance* in = find(h);
        return in ? view(*in) : nullptr;
    }
    uint32_t AnimRequest(uint32_t hash, float t) override { return g().Request(hash, t); }
    float AnimLocalTime() override { return g().LayerTime(0); }
    float AnimLocalDuration() override { return g().LayerDuration(0); }
    bool AnimNearEnd(float t) override { return g().NearEnd(t, 0); }
    void AnimSetVar(uint32_t hash, float v) override { g().SetVar(hash, v); }
    float AnimGetVar(uint32_t hash) override { return g().Var(hash); }
    void AnimSetRate(float r) override { g().SetRate(r, 0); }
    void AnimRestart(uint8_t slot) override { g().Restart(slot); }
    void AnimIflag2(const FallAnimInstance* e, uint32_t hash) override {
        select(e);
        g().PinTag(hash, true);
    }
    void Anim28ce660(float t) override { g().SetLayerTime(0, t); }
    uint32_t Anim28ce180(uint32_t hash, bool) override {
        const ag::Instance& in = g().Probe(hash);
        o_.probes_[in.handle] = &in;
        return in.handle;
    }
    void Anim28cc150(uint32_t h) override { o_.probes_.erase(h); }
    float Anim3257000(const FallAnimInstance* e, uint32_t hash) override {
        const auto ev = g().FirstEvent(of(e), hash);
        return ev ? ev->time : -1.0f;
    }
    uint32_t Anim3256bd0(const FallAnimInstance* e, uint32_t hash, uint32_t out[3]) override {
        const auto evs = g().EventsOf(of(e), hash);
        const uint32_t n = static_cast<uint32_t>(std::min<size_t>(evs.size(), 3));
        for (uint32_t i = 0; i < n; i++) out[i] = __builtin_bit_cast(uint32_t, evs[i].time);
        return n;
    }
    void AnimSetState(const FallAnimInstance* e, bool, uint32_t hash, uint32_t v) override {
        g().SetInstanceTag(of(e), hash, v);
    }

    uint64_t Lookup(uint32_t handle) override { return handle == kTrackerHandle ? CacheTracker() : 0; }
    uint64_t CacheTracker() override { return reinterpret_cast<uint64_t>(f_.tracker); }
    uint32_t TrackerState(uint64_t trk) override { return static_cast<uint32_t>(msm2::tracker::JumpState(tracker(trk))); }
    uint8_t TrackerFlag(uint64_t trk) override { return msm2::tracker::FallArg(tracker(trk)); }
    uint8_t TrackerByte76c(uint64_t trk) override { return tracker(trk).flags76c; }
    bool TrackerFcc0(uint64_t trk) override { return msm2::tracker::FallFlip(tracker(trk)) != 0; }
    bool TrackerF70(uint64_t) override { return false; }  // as the swing's LandingEnabled
    bool TrackerB80(uint64_t) override { unreached("0xf37b80"); }
    // 0xf2fda0: the FallMode tag of a fall mode.
    uint32_t TrackerFda0(uint64_t, uint32_t state) override {
        static constexpr uint32_t kModes[] = {0xc2b934e1, 0x0e53ce1d, 0x46a67755, 0x2236b6d6, 0xcc0ac10d, 0xc09e8794};
        return state < 6 ? kModes[state] : kModes[0];
    }
    void TrackerSetState(uint64_t trk, int32_t state, int32_t arg, bool flag) override {
        tracker(trk);
        msm2::tracker::SetFallMode(*f_.tracker, *f_.trackerHost, state, arg, flag);
    }

    // 0x1454230: false in every recorded call.
    bool Landing() override { return false; }
    // 0x1135ff0 over TM +0x7a8 (the hero velocity) and +0x7d0.
    bool TmLandCheck() override {
        const Vec3& v = tm_.heroVel;
        if ((tm_.f7d0 & 0x100) || !(kSwimDragSpeed < std::sqrt(v.x * v.x + v.z * v.z))) return false;
        float t3f4;
        std::memcpy(&t3f4, reinterpret_cast<const uint8_t*>(f_.tracker) + 0x3f4, 4);
        return !(t3f4 > 0.0001f);
    }
    float Faa920(uint64_t) override { unreached("component 0xb215ce0"); }
    bool AbilityLocked(uint32_t id) override { return msm2::abilitylock::Locked(*f_.lock, id, f_.now); }
    // Existing unbound host events have no listener; bound Dodge must supply the actual event sender.
    uint8_t* Event(const st::FallEvent& e, uint32_t handle) override {
        if (services_) return services_->Event(e, handle);
        std::memset(event_, 0, sizeof event_);
        return event_;
    }
    void PredictLanding(st::FallProc& p, const Vec3& pos, const Vec3& vel, float negF3b8, float remaining) override {
        o_.predict_.predict(*f_.world, f_.mover, {pos, vel, negF3b8, remaining, 0.3f, nullptr, 0.0f, 1});
        std::memcpy(reinterpret_cast<uint8_t*>(&p) + 0x108, &o_.predict_.result(), sizeof(msm2::predict::TrajectoryResult));
    }
    // STAND-IN: no sound component, landing-type sink (cache +0x320), moving platform or web line on the host.
    uint64_t SoundSource() override { return services_ ? services_->SoundSource() : 0; }
    void SoundParam(uint64_t c, uint32_t h, float v) override { if (services_) return services_->SoundParam(c, h, v); unreached("the sound component"); }
    const float* Cfg478() override { if (services_) return services_->Cfg478(); unreached("the fall-distance event config"); }
    uint64_t Cache320() override { return services_ ? services_->Cache320() : 0; }
    void LandType(uint64_t o, uint32_t t, uint32_t s) override { if (services_) return services_->LandType(o, t, s); unreached("the landing-type sink"); }
    uint64_t Platform() override { return services_ ? services_->Platform() : 0; }
    void PlatformRelease(uint64_t p) override { if (services_) services_->PlatformRelease(p); }
    Vec3 PlatformDir(uint64_t p, const Vec3& pos, const Vec3& dir) override { return services_ ? services_->PlatformDir(p, pos, dir) : dir; }
    msm2::webline::StateLineCalls& Lines() override { return *f_.lines; }
    // HeroStateFall's vf36 0x12ddf90.
    void FarEnd(Vec3* at, uint32_t* entity) override {
        *at = st::JumpFarEndPoint(f_.xf);
        *entity = 0;
    }

    uint64_t ClassInfo(uint32_t rva) override { return rva; }
    uint32_t TrackerHandle(uint64_t trk) override {
        tracker(trk);
        return kTrackerHandle;
    }
    // Existing host components are absent. Bound Dodge forwards native component/cache calls to its owner.
    uint64_t FindComponent(uint32_t c) override { return services_ ? services_->FindComponent(c) : 0; }
    uint32_t ComponentHandle(uint64_t c) override { if (services_) return services_->ComponentHandle(c); unreached("a component handle"); }
    float ComponentF60(uint64_t c) override { if (services_) return services_->ComponentF60(c); unreached("a component"); }
    void CreateStatsComponent(uint8_t t) override { if (services_) services_->CreateStatsComponent(t); }
    bool TypeF3c960(uint32_t type) override { return typeF3c960(type); }
    bool TypeF3c920(uint32_t type) override { return typeF3c920(type); }
    uint64_t Cache1d8() override { return services_ ? services_->Cache1d8() : 0; }
    bool Obj10b5220(uint64_t o) override { if (services_) return services_->Obj10b5220(o); unreached("cache +0x1d8"); }
    void Obj10b46e0(uint64_t o) override { if (services_) return services_->Obj10b46e0(o); unreached("cache +0x1d8"); }
    void Obj10b4640(uint64_t o) override { if (services_) return services_->Obj10b4640(o); unreached("cache +0x1d8"); }
    void Subscribe(st::FallProc& p, uint32_t key, uint32_t flags) override { if (services_) services_->Subscribe(p, key, flags); }
    void TmF828() override { if (services_) services_->TmF828(); }
    bool TmF810() override { return services_ ? services_->TmF810() : false; }
    void WeaponC8() override { if (services_) services_->WeaponC8(); }
    void WeaponD8() override { if (services_) return services_->WeaponD8(); unreached("the weapon manager"); }
    void AnimIflag(const FallAnimInstance* e, uint32_t hash) override {
        select(e);
        g().SetInstanceFlag(hash);
    }
    void AnimSetVarI(uint32_t hash, uint32_t v) override { g().SetTag(hash, v); }
    void AnimSetBool(uint32_t hash, bool v) override { g().SetVarInt(hash, v); }
    uint32_t AnimVarTable(int8_t i) override {
        if (i < 0 || i >= 64) throw std::out_of_range("fall processor: anim variable table index");
        return o_.animVars_[i];
    }
    // STAND-IN: the ported graph has no +0x74 flags.
    uint32_t* GraphFlags() override { return services_ ? services_->GraphFlags() : &graphFlags_; }
    uint32_t* Cache2d8() override { return services_ ? services_->Cache2d8() : nullptr; }
    void CfgBegin(const FallAnimInstance* e) override { cfg_ = e ? find(handleOf(e)) : nullptr; }
    float CfgFloat(uint32_t hash) override {
        const auto ev = cfg_ ? g().FirstEvent(*cfg_, hash) : std::nullopt;
        return ev ? ev->time : -1.0f;
    }
    const float* CfgEvent(uint32_t hash) override {
        cfgEvent_ = cfg_ ? g().FirstEvent(*cfg_, hash) : std::nullopt;
        if (!cfgEvent_) return nullptr;
        record_[2] = cfgEvent_->time;
        return record_;
    }
    float CfgActor(uint32_t hash) override {
        if (services_) return services_->CfgActor(hash);
        const ag::Instance* in = g().Current(0);
        const auto ev = in ? g().FirstEvent(*in, hash) : std::nullopt;
        return ev ? ev->time : -1.0f;
    }
    uint64_t StartWebLineCfg() override { return WebLineRopeOf(*cfgEvent_->ev); }
    bool JumpPeakFlag() override {
        const uint32_t* v = cfgEvent_->ev->Field(kAnimGoesToGround);
        return v && *v;
    }
    float StartLeansTime() override {
        const uint32_t* v = cfgEvent_->ev->Field(kBlendInTime);
        return v ? __builtin_bit_cast(float, *v) : 0.0f;
    }
    void JumpVf37() override { if (vf37_) vf37_(); }
    void JumpVf42(st::FallProc& p) override { if (services_) services_->JumpVf42(p); }
    void ResetPredictor(st::FallProc& p) override {
        o_.predict_.reset(true);
        std::memcpy(reinterpret_cast<uint8_t*>(&p) + 0x108, &o_.predict_.result(), sizeof(msm2::predict::TrajectoryResult));
    }
    uint64_t TraversalConfig() override { return services_ ? services_->TraversalConfig() : 0; }
    uint64_t ConfigHandle(uint64_t c) override { return services_ ? services_->ConfigHandle(c) : 0; }
    uint64_t ConfigLookup(uint64_t h) override { if (services_) return services_->ConfigLookup(h); unreached("the config lookup"); }
    uint64_t CacheA8() override { return services_ ? services_->CacheA8() : 0; }
    void MacroClear() override { if (services_) return services_->MacroClear(); unreached("the macro state"); }
    bool IsA(uint64_t cls, uint32_t base) override { return isA(cls, base); }
    const FallAnimInstance* AnimFindLayer(uint32_t hash) override {
        const ag::Instance* in = g().CurrentOf(hash);
        return in ? view(*in) : nullptr;
    }
    void AnimRemove(uint32_t hash) override { g().Remove(hash); }
    void SoundDeinit(uint64_t c, uint32_t h) override { if (services_) return services_->SoundDeinit(c, h); unreached("the sound component"); }
    void Component29ba570(uint64_t c) override { if (services_) return services_->Component29ba570(c); unreached("components 0xb1f3dd0 / 0xb1f3ec0"); }
    uint64_t Cache2e8() override { return services_ ? services_->Cache2e8() : 0; }
    uint64_t Cache108() override { return services_ ? services_->Cache108() : 0; }
    void Camera105c6b0(uint64_t c, uint32_t h) override { if (services_) return services_->Camera105c6b0(c, h); unreached("the camera target"); }
    uint64_t Cache168() override { return services_ ? services_->Cache168() : 0; }
    void DodgeEnd() override { if (services_) return services_->DodgeEnd(); unreached("the dodge manager"); }
    uint64_t HeroPointerCache() override { return services_ ? services_->HeroPointerCache() : kHeroCache; }
    void MacroSet(uint32_t bits) override { if (services_) services_->MacroSet(bits); }

private:
    ag::Graph& g() { return o_.graph_; }
    const msm2::tracker::Tracker& tracker(uint64_t trk) {
        if (trk != CacheTracker()) throw std::logic_error("fall processor: a tracker other than the hero's");
        return *f_.tracker;
    }
    const ag::Instance* find(uint32_t h) {
        if (const ag::Instance* in = g().ByHandle(h)) return in;
        const auto it = o_.probes_.find(h);
        return it == o_.probes_.end() ? nullptr : it->second;
    }
    // Instances are named by handle: a request may free the instance behind an earlier view.
    const FallAnimInstance* view(const ag::Instance& in) {
        auto& [v, h] = views_.emplace_back();
        v.hash = in.cls->hash();
        v.flags = in.flags;
        v.slot = static_cast<uint8_t>(in.layer);
        v.f36c = in.pinCount;
        v.f3f4 = in.phase;
        v.f400 = in.duration;
        h = in.handle;
        return &v;
    }
    uint32_t handleOf(const FallAnimInstance* e) const {
        for (const auto& [v, h] : views_)
            if (&v == e) return h;
        throw std::logic_error("fall processor: an anim instance the env did not hand out");
    }
    const ag::Instance& of(const FallAnimInstance* e) {
        const ag::Instance* in = find(handleOf(e));
        if (!in) throw std::logic_error("fall processor: a removed anim instance");
        return *in;
    }
    void select(const FallAnimInstance* e) {
        if (!g().HandleInstance(handleOf(e))) throw std::logic_error("fall processor: flags on a removed anim instance");
    }

    HostFallProc& o_;
    st::FallProc& p_;
    const AirFrame& f_;
    const st::TransitionManager& tm_;
    st::FallMover& mover_;
    // HeroStateJump_OnEnter12db620 dispatches the derived vf37 before its caller's damage/sound tail.
    std::function<void()> vf37_;
    st::FallProcEnv* services_;
    std::deque<std::pair<FallAnimInstance, uint32_t>> views_;
    const ag::Instance* cfg_ = nullptr;
    std::optional<ag::Graph::Event> cfgEvent_;
    float record_[3] = {};
    uint32_t graphFlags_ = 0;
    alignas(8) uint8_t event_[0x180];
};

void HostFallProc::enter(st::FallProc& p, const st::FallData& d, const AirFrame& f, const st::TransitionManager& tm) {
    Env env(*this, p, f, tm);
    p.enterTime = f.now;
    st::FallActivate(p, env);
    st::FallOnEnter(p, reinterpret_cast<const st::FallEnterData&>(d), g_, env);
}

void HostFallProc::jumpEnter(st::FallProc& p, const st::FallData& d, const AirFrame& f,
                             const st::TransitionManager& tm, const st::JumpClass& c, std::function<void()> vf37,
                             JumpServices* services) {
    Env env(*this, p, f, tm, std::move(vf37), services ? &services->calls : nullptr);
    p.enterTime = f.now;
    // TraversalDodge inherits HeroStateJump vf10 12dc8b0; its actual cache/macro/subscription are mandatory.
    if (services) st::FallActivate(p, env);
    st::JumpOnEnter(p, reinterpret_cast<const st::FallEnterData&>(d), services ? services->globals : g_, env, c);
}

void HostFallProc::update(st::FallProc& p, const AirFrame& f, const st::TransitionManager& tm) {
    Env env(*this, p, f, tm);
    st::FallUpdateA(p, f.dt * p.dtScale, g_, env);
    st::FallUpdateB(p, env);
}

void HostFallProc::jumpLean(st::FallProc& p, const AirFrame& f, const st::TransitionManager& tm,
                            JumpServices* services) {
    Env env(*this, p, f, tm, {}, services ? &services->calls : nullptr);
    st::JumpVf31(p, f.dt * p.dtScale, services ? services->globals : g_, env);
}

void HostFallProc::jumpExit(st::FallProc& p, uint32_t next, const st::FallData* nextData,
                          const AirFrame& f, const st::TransitionManager& tm, JumpServices& services) {
    // Existing port reads nextData+2c/+94 on these branches. No transition-data substitute is supplied.
    if (next && !nextData && ((p.flags475 & 8) || ((p.flags475 & 0x20) && isA(next, kStateFall))))
        unreached("Jump exit next transition data");
    Env env(*this, p, f, tm, {}, &services.calls);
    st::JumpOnExit(p, next, reinterpret_cast<const uint8_t*>(nextData), services.globals, env);
}

void HostFallProc::exit(st::FallProc& p, uint32_t next, const st::FallData* nextData, const AirFrame& f,
                        const st::TransitionManager& tm) {
    Env env(*this, p, f, tm);
    st::FallOnExit(p, next, reinterpret_cast<const uint8_t*>(nextData), g_, env);
}

}  // namespace msm2host
