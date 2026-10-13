// The hero's dodge on the host (dodge.h).
#include "actor_events.h"
#include "dodge.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "air.h"
#include "msm2/buttons.h"
#include "msm2/threat.h"
#include "threat_host.h"
#include "tminput.h"

namespace msm2host {

namespace st = msm2::state;

namespace {

[[noreturn]] void unreached(const char* what) {
    throw std::logic_error(std::string("dodge: ") + what + " is not reached on the host");
}

template <class T>
T at(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}

constexpr uint32_t kDodgeButton = 0x5f911068, kJumpButton = 0xd69724b0;
constexpr uint64_t kHeroHandle = 1;  // the hero's entity handle in the requests (+0x9c); no MSM2 entity reads it

}  // namespace

// Start's decision 0x1088a70 over the attack records: each record's reaction 0x1088650 (ThreatReact) with the hero's
// HeroDodgeConfig; the reaction event (HeroDodgeAttackerEvent) has no listener on the host.
struct ReactionEnv final : st::DodgeReactionEnv {
    HostDodge& d;
    HostThreats& t;
    ReactionEnv(HostDodge& dd, HostThreats& tt) : d(dd), t(tt) {}
    void ConstructEvent(st::DodgeReactionEvent& e) override { e = {}; }
    void ResetEvent(st::DodgeReactionEvent&) override {}
    const void* Settings() override { return t.config(); }
    uint32_t React(uint32_t index, const void* settings, st::DodgeReactionEvent& e, st::DodgeStartDecision* out) override {
        const uint32_t attacker = at<uint32_t>(d.manager().b, 0x58 + size_t(index) * 0xa0 + 8);
        const uint32_t r = st::ThreatReact(d.manager(), static_cast<const uint8_t*>(settings), e, index, out, t.dodgeEnv());
        if (r) t.noteDodge(int(attacker), r);
        return r;
    }
    bool CounterBlocked() override { return false; }  // cache +0x220: no counter component
    uint32_t ActorId() override { return 0; }
    void SendEvent(const st::DodgeReactionEvent&, uint32_t) override {}
    void ClearEventFields(st::DodgeReactionEvent&) override {}
    void DestroyEvent(st::DodgeReactionEvent&) override {}
};

struct HostDodge::Env final : st::DodgeStartEnv {
    HostDodge& o;
    explicit Env(HostDodge& d) : o(d) {}
    // 0x2db0240(0x9f97420, 10, 0): time scale key 10 (the dodge's, 0x108a940) off.
    void ClearDebugValue() override { o.threats_->timeScaleOff(); }
    float RecoveryCap() override { return o.config_.manager.recoveryCap; }
    bool HasFx() override { return false; }
    void StopFx(uint32_t) override { unreached("the hit FX component"); }
    uint32_t ActorId() override { return 0; }
    void SendEvent(uint32_t hash, uint32_t) override { sendActorEvent(hash); }
    Vec3 TargetDirection(std::span<const uint8_t>, const Vec3&, float) override { unreached("a counter target"); }
    const st::DodgeStartConfig& StartConfig() override { return o.config_.manager.start; }
    void ClearWamFlags(uint32_t) override {}
    void SetWamFlags(uint32_t) override {}
    st::DodgeStartDecision Decision(uint32_t target) override {
        st::DodgeStartDecision out{};
        ReactionEnv env(o, *o.threats_);
        st::DodgeManagerDecision(o.m_, target, &out, env);
        return out;
    }
    Vec3 ActorForward() override { unreached("a start without a direction"); }
    void NotifyDirection(uint32_t, const Vec3&, uint32_t, uint32_t) override {}
    void DamageImmunity(uint32_t target, uint32_t flags, float duration) override {
        st::ThreatDamageImmunity(o.m_, target, flags, duration, o.threats_->dodgeEnv());
    }
    float ActorRecoveryTime() override { return o.recoveryTime_(); }
    void SetRecoveryMode(uint8_t chase) override { st::ThreatRecoveryTimeScale(o.m_, chase != 0, o.threats_->timeScaleEnv()); }
    const void* ResolveTarget(uint32_t target) override {
        if (target) unreached("a counter target");
        return nullptr;
    }
    // 0x145a610(hero, 0x25 / 0x26, target): the accurate / perfect dodge message to the hero (no listener on the host).
    void NotifyTarget(uint32_t, const void* target) override {
        if (target) unreached("a counter target");
    }
    bool HasSelector() override { return true; }
    int32_t SelectorMode() override { return 0; }
    bool FindCooldown() override { unreached("the takedown cooldown"); }
    bool HasCooldown(uint32_t) override { unreached("the takedown cooldown"); }
    void RemoveCooldown(uint32_t) override { unreached("the takedown cooldown"); }
    void SetCooldown(const char*, uint32_t, float) override { unreached("the takedown cooldown"); }
};

HostDodge::HostDodge(const st::DodgeConfig& config, const AirTuning& air)
    : config_(config), air_(air), env_(std::make_unique<Env>(*this)) {
    reset();
}
HostDodge::~HostDodge() = default;

void HostDodge::reset() {
    m_ = {};
    // 0x10839d0's values for the fields the ported manager functions read; the rest stay zero.
    const uint32_t f1d94 = 0x20000;
    std::memcpy(m_.b + 0x1d94, &f1d94, 4);
    const double f1d08 = -100.0;
    std::memcpy(m_.b + 0x1d08, &f1d08, 8);
    const float f1cfc = -1.0f;
    std::memcpy(m_.b + 0x1cfc, &f1cfc, 4);
    const double minusOne = -1.0;
    for (size_t off : {0x1d68u, 0x1d70u, 0x1d78u}) std::memcpy(m_.b + off, &minusOne, 8);
    m_.b[0x1d98] = 0x10;
}

st::DodgeStartEnv& HostDodge::env() { return *env_; }
uint32_t HostDodge::active() const { return at<uint32_t>(m_.b, 0x1d30); }
bool HostDodge::counterRecord(uint32_t target) const {
    const size_t r = st::ThreatRecordOf(m_, target);
    return r && ((at<uint32_t>(m_.b, r + 0x88) >> 3) & 1);
}
void HostDodge::attachThreats(HostThreats& threats, std::function<float()> recoveryTime, std::function<float()> graphTime) {
    threats_ = &threats;
    recoveryTime_ = std::move(recoveryTime);
    graphTime_ = std::move(graphTime);
}
void HostDodge::recovery() {
    struct Env final : st::DodgeRecoveryEnv {
        HostDodge& o;
        explicit Env(HostDodge& d) : o(d) {}
        float GraphTime() override { return o.graphTime_(); }
        void SetRecoveryMode(uint8_t chase) override { st::ThreatRecoveryTimeScale(o.m_, chase != 0, o.threats_->timeScaleEnv()); }
    } env(*this);
    st::DodgeManagerRecovery(m_, env);
}
void HostDodge::decide() {
    ReactionEnv env(*this, *threats_);
    st::DodgeManagerDecision(m_, 0, nullptr, env);
}
void HostDodge::start(double now, uint32_t type, const Vec3& dir) { st::DodgeManagerStart(m_, now, type, 0, &dir, true, *env_); }
void HostDodge::jumpStart(double now, uint32_t type, const Vec3& dir) { st::JumpProcDodgeStart(m_, now, type, dir, *env_); }
void HostDodge::chain() { st::DodgeManagerChain(m_, *env_); }
void HostDodge::cont(double now) { st::DodgeManagerContinue(m_, now, *env_); }
void HostDodge::update(float dt, const st::DodgeCooldownState& s) { st::DodgeManagerCooldown(m_, dt, s); }
Vec3 HostDodge::hint() const { return st::DodgeManagerDirectionHint(m_); }
void HostDodge::setHint(const Vec3& n) { std::memcpy(m_.b + 0x1d3c, &n, 12); }
void HostDodge::clearHint() { std::memset(m_.b + 0x1d3c, 0, 12); }
void HostDodge::clearCooldown() { std::memset(m_.b + 0x1cf4, 0, 4); }
void HostDodge::hitReset() { st::ThreatHitReset(m_); }  // 0x108a5f0
Vec3 HostDodge::direction(const Vec3& d) { return st::DodgeManagerDirection(m_, d, *env_); }

uint32_t HostDodge::typeId(DodgeStateRequest::Kind k) const {
    const AirTuning::Kind& kind = k == DodgeStateRequest::Kind::Traversal ? air_.traversalDodge
                                  : k == DodgeStateRequest::Kind::Air     ? air_.airDodge
                                                                          : air_.jumpDodge;
    return at<uint32_t>(kind.data, 0);
}

namespace {

// 0xf3c0d0 / 0xf3ba60 for the dodge types: the entry's JumpConfig (+0x20) and the entries' anim names (0x107db10's
// HeroDodgeConfig at the type's entry).
struct Fill {
    HostDodge& d;
    const HostDodge::Frame& f;
    st::JumpMotionConfig motion(uint32_t type) const {
        if (type < 0x20 || type > 0x30 || (type >= 0x28 && type <= 0x2c)) unreached("0xf3c0d0 of a non-dodge type");
        // 0xf3c0d0 takes the DodgeJumpFromWall entry (+0x798) for 0x23 as for 0x21; the other dodge types its
        // entries as 0x10862e0 does.
        const st::DodgeEntry& e = d.config().entry(type == 0x23 ? 0x21 : int32_t(type));
        return {e.jumpHeight, e.timeToPeak, e.timeToFall};
    }
    // [0x107db10(...) + offset]: an entry's anim name hash (+0xc of its name record).
    uint32_t anim(uint32_t offset) const {
        for (int32_t type : {0x20, 0x24, 0x25, 0x26, 0x2d, 0x2e, 0x2f, 0x30}) {
            const uint32_t name = st::DodgeConfig::entryClass(type) == 0xc5043bf2 ? 0xe0 : 0xb0;
            if (offset == st::DodgeEntryOffset(type) + name + 0xc)
                return at<uint32_t>(reinterpret_cast<const uint8_t*>(&d.config().entry(type)), name + 0xc);
        }
        unreached("a traversal config anim outside the dodge entries");
    }
};

struct TraversalCalls final : st::DodgeTransitionCalls {
    HostDodge& d;
    const HostDodge::Frame& f;
    std::optional<DodgeStateRequest>& out;
    TraversalCalls(HostDodge& h, const HostDodge::Frame& fr, std::optional<DodgeStateRequest>& o) : d(h), f(fr), out(o) {}
    Vec3 DodgeDirection(const Vec3& v) override { return d.direction(v); }
    float JumpGravity() override { return f.heroGravity; }
    void TrackerSpeedLimit() override { msm2::tracker::MomentumPenalty(*f.tracker, 0.0f, f.swingCfgEc8, 1.0f); }
    uint64_t HeroHandle() override { return kHeroHandle; }
    const st::DodgeTuning& Tuning() override { return d.config().traversal; }
    bool Request(const st::DodgeRequest& r) override {
        DodgeStateRequest q{DodgeStateRequest::Kind::Traversal, {}};
        std::memcpy(q.bytes, &r, sizeof r);
        out = q;
        return true;
    }
    bool InputHeld() override { return false; }  // [tm+0x50] +0xe38
    void Consume() override { f.input->consume(kDodgeButton, 0.0f, 0, false); }
};

// 0x1087060 over the host's state classes and mover; no tracker target.
int32_t dodgeType(const HostDodge::Frame& f, uint8_t kind, float stick, bool bit10) {
    struct TypeEnv final : st::DodgeTypeEnv {
        const HostDodge::Frame& f;
        explicit TypeEnv(const HostDodge::Frame& fr) : f(fr) {}
        bool StateIsA(st::DodgeTypeState s) override { return s == st::DodgeTypeState::JumpBase ? f.jumpBase : f.dodgeToWall; }
        bool TrackerTarget() override { return false; }
        int32_t TrackerMode() override { unreached("the tracker mode without a target"); }
    } env(f);
    const st::DodgeTypeInput in{at<float>(f.mover, 0x6dc), at<float>(f.mover, 0x6e0), stick, kind, true, true, bit10};
    return st::DodgeType(in, env);
}

// 0x11382a0: game setting 0x6a and B held (consumed or not) 0.35 s or longer.
bool inputQueued(HostTmInput& in) {
    if (!in.setting(0x6a)) return false;
    if (!msm2::input::ButtonHeld(in.cache(), kDodgeButton, 0.0f, -1.0f, true, false, in.now())) return false;
    return msm2::input::ButtonHoldTime(in.cache(), kDodgeButton, in.now()) >= 0.35f;
}

class JumpEnv final : public st::TransitionJumpEnv {
public:
    JumpEnv(HostDodge& d, const HostDodge::Frame& f, std::optional<DodgeStateRequest>& out)
        : d_(d), f_(f), fill_{d, f}, out_(out) {}
    // SwingJumpFillEnv
    st::JumpMotionConfig MotionConfig(uint32_t t) override { return fill_.motion(t); }
    float StickInput() override { unreached("0xf3ba60's type 0x1c stick"); }
    uint32_t TraversalAnim(uint32_t o) override { return fill_.anim(o); }
    bool OverrideAnim(uint32_t*) override { unreached("the type 0x2a override anim"); }
    float HeroGravity() override { return f_.heroGravity; }
    // SplineDodgeEnv
    int32_t DodgeType(uint8_t kind, const st::SwingJumpData*, float stick, bool bit10) override {
        return dodgeType(f_, kind, stick, bit10);
    }
    bool TrackerTarget() override { return false; }
    int32_t TrackerMode() override { unreached("the tracker mode without a target"); }
    bool RequestTrackerJump(const st::TrackerJumpRequest&) override { unreached("the spline dodge"); }
    // TransitionJumpEnv
    bool PressedAlt(uint32_t b, float w) override { return f_.input->tapped(b, w, 0.35f); }
    bool Held(uint32_t b) override {
        return msm2::input::ButtonHeld(f_.input->cache(), b, 0.1f, -1.0f, false, false, f_.input->now());
    }
    bool ActionDown(uint32_t a) override { return f_.input->down(a, true); }
    bool Pressed(uint32_t b, float w) override { return f_.input->pressed(b, w); }
    bool InputQueued() override { return inputQueued(*f_.input); }
    const st::DodgeEntry& Entry(int32_t t) override {
        type_ = t;
        return d_.config().entry(t);
    }
    Vec3 DirectionHint() override { return d_.hint(); }
    uint64_t VolumeHandle() override { return 0; }
    const void* Resolve(uint64_t) override { unreached("a volume target"); }
    Vec3 EntityPos(const void*) override { unreached("a volume target"); }
    int32_t TargetKind(const void*, const Vec3&) override { unreached("a volume target"); }
    Vec3 DodgeDirection(const Vec3& v) override { return d_.direction(v); }
    uint32_t EntryClass(const st::DodgeEntry&) override { return st::DodgeConfig::entryClass(type_); }
    bool LedgeTangent(Vec3&) override { unreached("the tracker's ledge path"); }
    bool AssistMode() override { return f_.input->setting(0x59) == 1; }  // 0x1138d30
    bool JumpOffTarget(uint32_t&) override { return false; }  // the state machine's top is no HeroStateJumpOffTarget
    Vec3 MoverVelocity() override {
        return st::MoverVelocity(*reinterpret_cast<const st::MoverStandard*>(f_.mover), true);
    }
    bool AirDodgeBlocked() override { return false; }  // TM vf244 0x11319b0: combat choreography
    bool TraversalDodge(const void* entity) override {
        if (entity) unreached("a traversal dodge with an entity");
        TraversalCalls c(d_, f_, out_);
        return st::TransitionTraversalDodge(*f_.tm, *f_.zip, d_.typeId(DodgeStateRequest::Kind::Traversal), c);
    }
    uint64_t EntityHandle(const void*) override { unreached("an entity handle"); }
    bool Request(uint32_t cls, const st::JumpDodgeRequest& r) override {
        if (cls != 0xb2464b0 && cls != 0xb2429f0) unreached("a dodge request of another class");
        DodgeStateRequest q{cls == 0xb2464b0 ? DodgeStateRequest::Kind::Jump : DodgeStateRequest::Kind::Air, {}};
        std::memcpy(q.bytes, &r, sizeof r);
        out_ = q;
        return true;
    }
    bool InputHeld() override { return false; }
    void Consume() override { f_.input->consume(kDodgeButton, 0.0f, 0, false); }

private:
    HostDodge& d_;
    const HostDodge::Frame& f_;
    Fill fill_;
    std::optional<DodgeStateRequest>& out_;
    int32_t type_ = 0;
};

class OffWallEnv final : public st::JumpDodgeOffWallEnv {
public:
    OffWallEnv(HostDodge& d, const HostDodge::Frame& f, std::optional<DodgeStateRequest>& out)
        : d_(d), f_(f), fill_{d, f}, out_(out) {}
    st::JumpMotionConfig MotionConfig(uint32_t t) override { return fill_.motion(t); }
    float StickInput() override { unreached("0xf3ba60's type 0x1c stick"); }
    uint32_t TraversalAnim(uint32_t o) override { return fill_.anim(o); }
    bool OverrideAnim(uint32_t*) override { unreached("the type 0x2a override anim"); }
    float HeroGravity() override { return f_.heroGravity; }
    bool Pressed(float w) override { return f_.input->pressed(kJumpButton, w); }
    const st::DodgeJumpEntry* DataOf(uint32_t type) override {
        return &static_cast<const st::DodgeJumpEntry&>(d_.config().entry(int32_t(type)));
    }
    bool Request(const st::JumpDodgeRequest& r) override {
        DodgeStateRequest q{DodgeStateRequest::Kind::Jump, {}};
        std::memcpy(q.bytes, &r, sizeof r);
        out_ = q;
        return true;
    }
    bool InputHeld() override { return false; }
    void Consume() override { f_.input->consume(kJumpButton, 0.0f, 0, false); }

private:
    HostDodge& d_;
    const HostDodge::Frame& f_;
    Fill fill_;
    std::optional<DodgeStateRequest>& out_;
};

st::TransitionJumpWorld world(const HostDodge& d, const st::DodgeManager& m, const HostDodge::Frame& f) {
    st::TransitionJumpWorld w{};
    w.managerFlags = m.b[0x1d96];
    w.managerF1cf4 = at<float>(m.b, 0x1cf4);
    w.moverPos = at<Vec3>(f.mover, 0x2d4);
    w.moverPlatform = at<Vec3>(f.mover, 0x304);
    w.moverPrev = at<Vec3>(f.mover, 0x3c4);
    w.moverDt = at<float>(f.mover, 0x44c);
    w.moverF6e0 = at<float>(f.mover, 0x6e0);
    w.charge = at<float>(reinterpret_cast<const uint8_t*>(f.tracker), 0x2fc);
    w.stickMin = f.stickMin;
    w.assist = 1;  // .data 0x99e7a04, 1 in every recording (tminput.cpp kRollHoldAlways)
    w.frameTime = f.frame;
    w.jumpDodgeTypeId = d.typeId(DodgeStateRequest::Kind::Jump);
    w.airDodgeTypeId = d.typeId(DodgeStateRequest::Kind::Air);
    w.hasTracker = true;
    w.trackerJumpTypeId = 0;  // read by the spline dodge only
    return w;
}

}  // namespace

std::optional<DodgeStateRequest> HostDodge::transitionJump(const Frame& f, float window, const Vec3* dir, uint8_t kind,
                                                           uint32_t flags, const st::SwingJumpData* data,
                                                           float minTime, int32_t type) {
    std::optional<DodgeStateRequest> out;
    JumpEnv env(*this, f, out);
    const bool taken = st::TransitionJump(*f.tm, window, dir, kind, flags, data, nullptr, minTime, type, world(*this, m_, f), env);
    if (taken != out.has_value()) unreached("TransitionJump taken without a dodge request");
    return out;
}

bool dodgeButtonWallPress(HostTmInput& in) { return in.pressed(kDodgeButton, 1.0f, false, true) || inputQueued(in); }

HostDodge::RollResult HostDodge::roll(const Frame& f, float window, const Vec3* dir, uint32_t flags, RollHost& host) {
    struct RollEnv final : st::TransitionRollEnv {
        HostDodge& d;
        const Frame& f;
        RollHost& host;
        RollResult out;
        RollEnv(HostDodge& h, const Frame& fr, RollHost& rh) : d(h), f(fr), host(rh) {}
        bool Parry() override { return false; }
        bool Pressed(float w) override { return f.input->pressed(kDodgeButton, w); }
        bool InputQueued() override { return inputQueued(*f.input); }
        bool Tm7a0() override { return false; }
        bool Tm110() override { return false; }
        uint64_t VolumeTarget(bool) override { return 0; }   // 0xfaede0: no enemies
        uint64_t VolumeTarget2(bool) override { return 0; }  // 0xfaf1c0: no enemies
        const void* Resolve(uint64_t h) override {
            if (h) unreached("a volume target handle");
            return nullptr;
        }
        int32_t DodgeType(float stick) override { return dodgeType(f, 0, stick, false); }
        bool JumpOver(const void*, bool, uint32_t) override { unreached("the jump over a target"); }
        bool SplineDodge() override { unreached("the spline dodge without a tracker target"); }
        bool TransitionJump(float w, const Vec3* dir, uint32_t flags) override {
            out.dodge = d.transitionJump(f, w, dir, 0, flags, nullptr, -1.0f, -1);
            return out.dodge.has_value();
        }
        bool DodgeToWall(uint32_t flags) override { return out.wall = host.dodgeWallButton(uint8_t(flags)); }
        // RollType 0x10865b0: the combat selector answers neither HeroVenom nor HeroMJ (mode 0, as recorded), no
        // rage mode, no targets.
        bool HasHeroMode() override { return false; }
        uint32_t HeroModeId() override { unreached("the combat selector's hero mode"); }
        int32_t HeroModeKind() override { unreached("the combat selector's hero mode"); }
        bool RageMode() override { return false; }
        Vec3 ActorPosition() override { unreached("a roll target"); }
        Vec3 EntityPos(const void*) override { unreached("a roll target"); }
        const st::DodgeCounterAway& CounterAway() override { return d.config().counterAway; }
        const st::DodgeGroundEntry& GroundEntry(int32_t type) override { return d.config().groundEntry(type); }
        Vec3 DirectionHint() override { return d.hint(); }
        Vec3 DodgeDirection(const Vec3& v) override { return d.direction(v); }
        Vec3 PlatformDir(const Vec3& v) override { return v; }  // no moving platform under the hero
        bool Request(const st::RollRequest& r) override {
            out.roll = r;
            return true;
        }
        bool InputHeld() override { return false; }  // [tm+0x50] +0xe38
        void Consume() override { f.input->consume(kDodgeButton, 0.0f, 0, false); }
    } env(*this, f, host);
    // The request's +0x00 (global 0xb22e03c, a runtime type id): the host selects HeroStateRoll by the request's type.
    const bool taken = st::TransitionRoll(*f.tm, window, dir, flags, {f.frame, f.stickMin, 0}, env);
    if (taken != (env.out.dodge.has_value() || env.out.wall || env.out.roll.has_value()))
        unreached("0x11048d0 taken without a request");
    return env.out;
}

std::optional<DodgeStateRequest> HostDodge::jumpOffWall(const Frame& f, const Vec3& normal, uint32_t type,
                                                        float window, bool force) {
    std::optional<DodgeStateRequest> out;
    OffWallEnv env(*this, f, out);
    const bool taken = st::TransitionJumpDodgeOffWall(*f.tm, normal, type, window, force,
                                                      typeId(DodgeStateRequest::Kind::Jump), env);
    if (taken != out.has_value()) unreached("0x1108580 taken without a request");
    return out;
}

}  // namespace msm2host
