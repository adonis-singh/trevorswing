#include "jump_to_air.h"

#include <cstring>
#include <stdexcept>
#include <string>

#include "graph_facing.h"

namespace msm2host {

namespace st = msm2::state;
using msm2::Vec3;

namespace {
[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HostJumpToAirTarget: ") + what + " is not hosted");
}
template <class T>
T get(const uint8_t* p, size_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
constexpr float kF7a94 = 2.2f;  // .data 0x99e7a94, HeroStateJumpLocal's too (air.cpp)
}  // namespace

struct HostJumpToAirTarget::Impl final : st::JumpToAirTargetDriverEnv, st::JumpToAirTargetProcEnv {
    st::JumpToAirTargetDriver d{};
    st::JumpToAirTargetProc p{};
    const JumpAirFrame* f = nullptr;
    const KickCheckFrame* k = nullptr;
    KickHost* h = nullptr;
    bool live = false, nextMeleeAir = false;
    st::JumpToAirTargetAction msg{};
    float rate = 1.0f;

    msm2::animgraph::Graph& g() { return f->anim->heroGraph(); }
    const msm2::animgraph::Instance* clip() {
        const msm2::animgraph::Instance* c = g().Current(0);
        return c && c->cls->hash() == cls ? c : nullptr;
    }
    uint32_t cls = 0;
    uint64_t actor() { return f->wam->actorOf(uint32_t(d.target)); }

    // ---- the target
    bool Target() override { return actor() != 0; }
    Vec3 TargetPosition() override {
        const msm2::Vec4& r = f->wam->transformOf(actor())->m.r[3];
        return {r.x, r.y, r.z};
    }
    bool TargetFlag8() override {
        const uint8_t* wt = f->wam->wamTargetOf(actor());
        return wt && ((get<uint32_t>(wt, 0x108) | get<uint32_t>(wt, 0x10c)) & 8) != 0;
    }
    // The target's BotStateKnockUpCommunicator: the bot host's (jump_to_air.h).
    int ped() { return f->wam->pedOf(uint32_t(d.target)); }
    bool Communicator(uint8_t* active, Vec3* point) override { return f->guests && f->guests->knockUpPoint(ped(), active, point); }
    // HostWam's transform block has the bounds centre's height at +0x44 (+0x40 and +0x48 are 0).
    const float* TargetTransform() override { return reinterpret_cast<const float*>(f->wam->transformOf(actor())); }
    bool TargetPlatform(const Vec3&, const Vec3&, Vec3*) override { return false; }  // a ped has no 0xc22cdf0 component
    // ---- the hero
    Vec3 Position() override { return {f->hero.r[3].x, f->hero.r[3].y, f->hero.r[3].z}; }
    const msm2::Mat4& Transform() override { return f->hero; }
    float GraphTime() override { return g().LayerTime(0); }
    Vec3 GraphRoot() override { return Layer0FrameRoot(*f->anim, g()).t; }
    void SendAction(const st::JumpToAirTargetAction& a) override {
        msg = a;
        st::JumpToAirTargetProcMessage(*this);
    }
    // ---- the driver's OnEnter
    void BaseOnEnter() override {}
    uint64_t ActionTag() override { return 0; }  // the message is handed over in SendAction
    uint32_t Cache178F1c() override { return 0; }  // [[cache+0x178] +0x1c]: read by nothing hosted
    // The class's clip: the one the processor's request started on layer 0 (MSM2 looks the class up, 0x28ce180).
    bool Clip(uint32_t anim) override {
        cls = anim;
        return clip() != nullptr;
    }
    float ClipRange(uint32_t key) override {
        const auto e = g().FirstEvent(*clip(), key);
        return e ? e->time : -1.0f;
    }
    float ClipLength() override { return clip()->duration; }
    bool ClipWindow(st::TransitionWindow& w) override {
        const msm2::animgraph::Instance& c = *clip();
        st::TransitionWindowClip wc{ClipRange(0x3bff28c9), ClipRange(0x74afcc3f), ClipRange(0xcfa2c928), ClipRange(0x07eff416),
                                    c.duration, {}};
        for (const auto& e : g().EventsOf(c, 0xad5d536a)) {  // AllowHeroTransitionEvent
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) unhosted("an AllowHeroTransitionEvent without AllowedTransitions");
            wc.events.push_back({*mask, e.time});
        }
        st::TransitionWindowFill(w, &wc, false);
        return true;
    }
    void ClipRelease() override {}
    void Cache108() override {}
    void CameraTargetId() override {}
    st::JumpMotionConfig MotionConfig() override { return f->motion; }
    void ActorFb8ca0() override {}
    void CameraTarget() override {}
    void JumpEvent() override {}
    void CombatD8() override {}
    void TargetLock() override {}
    // ---- CheckTransitions
    bool GraphA0() override { return true; }
    bool GraphA8() override { return float(msm2::sf(k->clipDuration) - msm2::sf(k->clipTime)) <= 0.0f; }
    const uint8_t* Mover() override { return f->mover; }
    bool Window(const st::TransitionWindow& w, uint32_t mask) override { return MeleeAirWindow(*k, *h, w, mask, nullptr); }
    bool Fall(const Vec3& vel) override { return h->fall(vel, false, nullptr); }
    bool Land() override {
        return h->idle({true, false, true, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    // ---- the driver's OnExit
    void BaseOnExit() override {}
    void TargetUnlock() override {}
    // ---- the processor
    void StateOnEnter() override {}
    void GraphRequest(uint32_t anim) override { g().Request(anim, -1.0f); }
    void MacroSet(uint32_t) override {}    // Ported's macro word answers 0x20 for this state
    void MacroClear(uint32_t) override {}
    void EnterEvent() override {}
    void JumpBaseDeactivate() override {}  // HeroStateJumpBase 0x12dfb20: the jump's camera group, not hosted here
    bool NextIsMeleeAir() override { return nextMeleeAir; }
    bool CommunicatorRelease() override {
        uint8_t active;
        Vec3 point;
        if (!actor() || !Communicator(&active, &point)) return false;
        f->guests->knockUpHero(ped(), MeleeGuests::KnockUpCall::Release, 0.0f);
        return true;
    }
    bool MessageFloat(uint32_t hash, float* v) override {
        *v = hash == 0xef7cff89 ? msg.rate : msg.time;
        return true;
    }
    void SetGraphRate(float r) override { rate = r, g().SetRate(r, 0); }
    void CommunicatorArrival(float time) override {
        if (actor() && f->guests) f->guests->knockUpHero(ped(), MeleeGuests::KnockUpCall::Arrival, time);
    }
    // HeroStateBase vf15 0x119dfd0: the message's move and facing, no turn field.
    void BaseMessage() override { f->hooks->move(msg.move, msg.facing, false); }

    uint8_t* ProcMover() override { return f->mover; }
};

HostJumpToAirTarget::HostJumpToAirTarget() : m_(std::make_unique<Impl>()) {}
HostJumpToAirTarget::~HostJumpToAirTarget() = default;
bool HostJumpToAirTarget::live() const { return m_->live; }
uint32_t HostJumpToAirTarget::target() const { return uint32_t(m_->d.target); }
const st::JumpToAirTargetDriver& HostJumpToAirTarget::driver() const { return m_->d; }
float HostJumpToAirTarget::lastRate() const { return m_->rate; }
void HostJumpToAirTarget::drop() { m_->live = false; }

void HostJumpToAirTarget::begin(const JumpAirFrame& f, const st::JumpToAirTargetRequest& r) {
    Impl& m = *m_;
    if (m.live) throw std::logic_error("HostJumpToAirTarget::begin while the state is active");
    m.f = &f;
    m.d = {};
    m.p = {};
    m.rate = 1.0f;
    m.nextMeleeAir = false;
    if (!f.wam->actorOf(uint32_t(r.target))) throw std::logic_error("HostJumpToAirTarget: the target does not resolve");
    // The processor first: its request starts the class whose clip the driver's OnEnter reads.
    st::JumpToAirTargetProcOnEnter(m.p, r, m);
    st::JumpToAirTargetDriverOnEnter(m.d, r, m);
    m.live = true;
}

bool HostJumpToAirTarget::check(const JumpAirFrame& f, const KickCheckFrame& k, KickHost& h) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostJumpToAirTarget::check without the state");
    m.f = &f, m.k = &k, m.h = &h;
    return st::JumpToAirTargetCheckTransitions(m.d, kF7a94, m);
}

void HostJumpToAirTarget::step(const JumpAirFrame& f) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostJumpToAirTarget::step without the state");
    m.f = &f;
    st::JumpToAirTargetUpdate(m.d, f.dt, m);
}

void HostJumpToAirTarget::exit(const JumpAirFrame& f, bool nextMeleeAir) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostJumpToAirTarget::exit without the state");
    m.f = &f;
    m.nextMeleeAir = nextMeleeAir;
    st::JumpToAirTargetDriverOnExit(m);
    st::JumpToAirTargetProcOnExit(m);
    m.live = false;
}

}  // namespace msm2host
