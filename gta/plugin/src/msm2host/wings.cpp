#include "actor_events.h"
#include "coll_answer.h"
#include "wings.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <tuple>
#include <utility>
#include <vector>

#include "msm2/state_air.h"
#include "perks.h"

namespace msm2host {

namespace ab = msm2::abilities;
namespace st = msm2::state;

// ---- tuning snapshot (tools/wings_tuning.py) ----------------------------------------------------------------

struct WingsTuning {
    ab::HeroWingsuitConfig H;
    ab::WingsuitSetupConfig S;
    ab::WingsSwingMomentumConfig swingMomentum;
    ab::WingsRewardConfig reward;
    ab::WingsuitGlideLocal drv;
    float setting5b;
    uint8_t pitchNormal, yawInverted, rampIn, rateLocked;
    bool toggleMode;  // game setting 0x5a == 1
    struct Clip {
        bool found;
        std::vector<ab::WingsFrameEnv::AnimClip> variants;
    };
    std::map<uint32_t, Clip> clips;
    std::map<std::tuple<uint32_t, uint32_t, uint32_t>, float> ranges;  // (clip, variant, hash)
};

namespace {

// HeroCameraConfig ShakeWingsuitDeploy / ShakeWingsuitGlide (+0x218 / +0x230; asset refs +0xc read at +0x224 /
// +0x23c): configs/camerashake/camerashake_wingsuitdeploy.config and camerashake_wingsuitglide.config.
constexpr uint64_t kShakeWingsuitDeploy = 0x99fb12f198c3d643, kShakeWingsuitGlide = 0xae1905bfd3553f97;

std::unique_ptr<WingsTuning> loadWingsTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short wings tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSWNG004", 8) != 0) throw std::runtime_error("bad wings tuning magic " + path);
    auto t = std::make_unique<WingsTuning>();
    take(t->H.b, sizeof t->H.b);
    take(t->S.b, sizeof t->S.b);
    take(t->swingMomentum.b, sizeof t->swingMomentum.b);
    take(t->reward.b, sizeof t->reward.b);
    take(t->drv.b, sizeof t->drv.b);
    take(&t->setting5b, 4);
    take(&t->pitchNormal, 1);
    take(&t->yawInverted, 1);
    take(&t->rampIn, 1);
    take(&t->rateLocked, 1);
    uint8_t s5a[4];
    take(s5a, 4);
    t->toggleMode = s5a[0] != 0;
    uint32_t n;
    take(&n, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t h;
        float v;
        take(&h, 4);
        take(&v, 4);  // anim params at the snapshot: the host reads its own graph (WingsHost::graphVarGet)
    }
    take(&n, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t h;
        uint8_t found[4];
        float length, exitPhase, r820, varsF;
        uint32_t varsId;
        take(&h, 4);
        take(found, 4);
        take(&length, 4);
        take(&exitPhase, 4);
        take(&r820, 4);
        take(&varsId, 4);
        take(&varsF, 4);
        WingsTuning::Clip& c = t->clips[h];
        c.found = found[0] != 0;
        if (c.found) c.variants.push_back({1.0f, length, exitPhase, r820, varsId != 0xbf800000u, varsId, varsF});
    }
    take(&n, 4);
    for (uint32_t i = 0; i < n; i++) {
        uint32_t c, vi, h;
        float v;
        take(&c, 4);
        take(&vi, 4);
        take(&h, 4);
        take(&v, 4);
        t->ranges[{c, vi, h}] = v;
    }
    if (o != b.size()) throw std::runtime_error("trailing bytes in wings tuning file " + path);
    return t;
}

float moverF(const uint8_t* m, uint32_t o) {
    float v;
    std::memcpy(&v, m + o, 4);
    return v;
}

Vec3 row(const Mat4& m, int r) { return {m.r[r].x, m.r[r].y, m.r[r].z}; }

[[noreturn]] void unhosted(const char* what) { throw std::runtime_error(std::string("web wings: ") + what); }

// Sweeps resolved at issue time. Handles are >= 0x10000, so the game's 0xffff (none) and the stale handles of the
// snapshot image read as no hit; a result is consumed by reading it.
class Queries {
public:
    World* world = nullptr;

    uint32_t issue(const Vec3& from, const Vec3& to, float radius) {
        coll::Hit h{};
        const bool any = coll::sweep(*world, from, to, radius, coll::presetMask(5), h);
        const uint32_t slot = next_++ & (kSlots - 1);
        if (slot == 0) gen_ = gen_ == 0xffff ? 0x40 : gen_ + 1;
        Slot& s = slots_[slot];
        s.handle = gen_ << 10 | slot;
        s.any = any;
        s.hit = h;
        return s.handle;
    }
    const coll::Hit* result(uint32_t handle) {
        Slot& s = slots_[handle & (kSlots - 1)];
        if (s.handle != handle) return nullptr;
        s.handle = 0;
        return s.any ? &s.hit : nullptr;
    }

private:
    static constexpr uint32_t kSlots = 1024;
    struct Slot {
        uint32_t handle = 0;
        bool any = false;
        coll::Hit hit{};
    };
    uint32_t next_ = 0, gen_ = 0x40;
    Slot slots_[kSlots];
};

// No abilities in the host lock the glide (0x1048c50 entries all idle).
const uint8_t kNoAbilities[0x14 * 0x34] = {};

}  // namespace

// ---- HostWings ------------------------------------------------------------------------------------------------

struct HostWings::Impl {
    std::unique_ptr<WingsTuning> tun;
    ab::WingsuitGlideLocal d{};
    Queries q;
    uint32_t lastClip = 0;
    size_t lastVariant = 0;
    uint32_t lastHandle = 0;  // the hero graph handle of the last request
    ab::WingsEnterData request{};
    Motion motion{};
    st::TransitionManager* tm = nullptr;
    const WingsFrame* f = nullptr;
    WingsHost* host = nullptr;

    // 0x143dec0(driver, leveling): HeroCameraConfig ShakeWingsuitDeploy with the amplitude from the carried vertical
    // speed.
    void deployShake(bool leveling) {
        float a;
        if (!ab::WingsDeployShake(d, leveling, &a)) return;
        host->shakeScale(host->shakeSpawn(kShakeWingsuitDeploy), a, 1.0f);
    }

    struct FrameEnv;
    struct EnterEnv;
    struct ExitEnv;
    struct CheckEnv;
    struct TransitionEnv;
    struct ProbeEnv;
};

struct HostWings::Impl::FrameEnv final : ab::WingsFrameEnv {
    Impl& o;
    explicit FrameEnv(Impl& o) : o(o) {}
    const WingsFrame& f() const { return *o.f; }

    bool HasPerk(uint32_t perk) override { return Perks().hasClass(perk); }
    const ab::WingsPerkData& PerkData(uint32_t perk) override { return Perks().wingsData(perk); }
    float TimeInState() override { return static_cast<float>(f().now - o.d.get<double>(0xe0)); }
    // MSM2 resolves the stale updraft handle of the snapshot to no volume; Los Santos has no updrafts.
    bool UpdraftHandleLive(uint32_t) override { return false; }
    bool UpdraftVolumeAt(const Vec3&) override { return false; }
    void ClearTrackerUpdraftBit() override {}
    Vec3 CameraForward() override { return row(f().camera, 2); }

    bool ProbeResult(int, uint32_t handle, Vec3* hit, Vec3* normal) override {
        const coll::Hit* h = o.q.result(handle);
        if (!h) return false;
        *hit = h->pos;
        *normal = h->normal;
        return true;
    }
    void DeployLeveling() override {
        o.host->cameraLeveling(ab::WingsLevelingSettle(f().camera));
        o.deployShake(true);
    }
    void CameraEffectTimerDone(float dt) override { o.host->blenderHoldEnd(dt); }
    // 0x34c9f50: kind 4 or 5 of the current entry of the table [0x34c8e20()+0x10]+0x68 (index
    // [0x345d160()+0x6278]); 1 on every recorded glide frame (wings7, testset web_wings and peter_zip_wings).
    bool HighAltitude() override { return true; }
    void TransitionTimerDone() override {  // 0x113a530
        st::TmSet<float>(*o.tm, 0xaec, 0.5f);
        if (!st::TmGet<uint8_t>(*o.tm, 0xae6) && o.tun->toggleMode) st::TmSet<uint8_t>(*o.tm, 0xae6, 1);
    }
    uint32_t CreateGlideShake() override { return o.host->shakeSpawn(kShakeWingsuitGlide); }
    void GlideShake(uint32_t handle, float k) override { o.host->shakeScale(handle, k, k); }
    void AudioParams(float a, float b) override { setSoundParameter(0x652cd104, a), setSoundParameter(0xd28c9b42, b); }
    void CameraHeading(const Vec3& v) override { o.host->cameraHeading(v); }
    bool MoverContact(Vec3* n) override {
        std::memcpy(n, f().mover + 0x16c, sizeof *n);
        return f().mover[0x1a8] != 0;
    }

    float Axis(uint32_t action, float deadzone) override { return o.host->axis(action, deadzone); }
    bool InputRampIn() override { return o.tun->rampIn != 0; }
    Vec3 TmStickDir() override { return st::TmGet<Vec3>(*o.tm, 0x760); }
    float TmStickIdle() override { return st::TmGet<float>(*o.tm, 0x7d4); }
    bool TmBit802_5() override { return (o.tm->f802 >> 5) & 1; }
    Mat4 ActorMatrix() override { return f().xf; }
    float TimeInPhase() override { return o.host->graphPhase(); }  // 0x3673d20 -> anim graph 0x28cc750
    bool PitchInputNormal() override { return o.tun->pitchNormal != 0; }
    bool YawInputInverted() override { return o.tun->yawInverted != 0; }
    bool FloorPoint(const Vec3& from, Vec3* hit) override { return o.host->floorPoint(from, hit); }
    bool DiveLocked() override { return false; }  // no HeroAbilityLock in the host
    bool DivePressed() override { return o.host->divePressed(); }
    bool ViewVolume() override { return false; }  // no glide constraint volumes in Los Santos
    bool PushVolume() override { return false; }  // no push volumes in Los Santos
    void PostEvent(uint32_t hash) override { sendActorEvent(hash); }
    Vec3 Slipstream(const Vec3& v) override { return v; }  // 0x102c870 with no slipstream (identity on every call)
    bool MoverDescends() override { return f().mover[0x716] != 0; }
    Vec3 MoverVelocity() override { return f().moverVel; }
    void Move(const Vec3& disp, const Vec3& facing) override { o.motion = {disp, facing}; }

    const ab::WingsSwingMomentumConfig& SwingMomentumConfig() override { return o.tun->swingMomentum; }
    void FallMomentum(float a, float b, float c) override { o.host->fallMomentum(a, b, c); }
    void FallMomentumBoost(float a, float b, float c) override { o.host->aeroReward(a, b, c); }
    const ab::WingsRewardConfig& RewardConfig() override { return o.tun->reward; }
    void GlideReward(float) override {}  // STAND-IN: rewards
    void GlideMeter(float) override {}   // STAND-IN

    const AnimClip* AnimRequest(uint32_t hash, float blend) override {
        o.lastHandle = o.host->graphRequest(hash, blend);
        auto it = o.tun->clips.find(hash);
        if (it == o.tun->clips.end()) {
            char b[64];
            std::snprintf(b, sizeof b, "clip %08x not in the snapshot", hash);
            unhosted(b);
        }
        if (!it->second.found) return nullptr;
        const auto& vs = it->second.variants;
        const size_t v = o.host->clipVariant(hash, vs);
        if (v >= vs.size()) unhosted("clip variant not in the snapshot");
        o.lastClip = hash;
        o.lastVariant = v;
        return &vs[v];
    }
    float ClipRange(uint32_t hash) override {
        auto it = o.tun->ranges.find({o.lastClip, uint32_t(o.lastVariant), hash});
        if (it == o.tun->ranges.end()) unhosted("clip range not in the snapshot");
        return it->second;
    }
    bool GraphPending() override { return o.host->graphPending(); }
    bool GraphBlending() override { return o.host->graphBlending(); }
    bool GraphNearEnd(float window) override { return o.host->graphNearEnd(window); }
    void SetGraphSpeed(float s) override { o.host->graphSpeed(s); }
    bool AnimRateLocked() override { return o.tun->rateLocked != 0; }
    float StateClockNow() override { return static_cast<float>(f().gameTime); }
    bool TmCanDodge() override {  // 0x1139290(tm, 0)
        return st::TmGet<uint8_t>(*o.tm, 0xae6) || st::TmGet<uint8_t>(*o.tm, 0xae5) || o.host->down(0xcd07a28, false);
    }
    bool ButtonPressed(uint32_t action, float buffer) override { return o.host->pressed(action, buffer); }
    bool DodgeManagerFree() override { return true; }  // no HeroDodgeManager in the host
    void DodgeStart(const Vec3&) override {}           // STAND-IN: dodge not hosted
    void DodgeContinue() override {}                   // STAND-IN
    float AnimGraphPhase() override { return o.host->graphPhase(); }
    void SetAnimParam(uint32_t hash, float v) override { o.host->graphVar(hash, v); }
    void IntensityParams(float, float, float, float) override {}  // STAND-IN: render parameters
    bool WindActive() override { return false; }  // no wind sources in Los Santos
};

struct HostWings::Impl::EnterEnv final : ab::WingsEnterEnv {
    Impl& o;
    explicit EnterEnv(Impl& o) : o(o) {}
    void BaseEnterNotify() override {}
    float GameSetting(uint32_t id) override {
        if (id != 0x5b) unhosted("OnEnter game setting");
        return o.tun->setting5b;
    }
    bool GraphInGlide() override { return o.host->graphInGlide(); }
    bool ForceEnterAnim() override { return true; }  // byte 0x99e838c: 1 in the executable and in every recording
    void GraphReset() override { o.host->graphReset(); }
    void AnimRequestBool(uint32_t key, bool v) override { o.host->graphPinTag(o.lastHandle, key, v); }
    float AnimParam(uint32_t hash) override { return o.host->graphVarGet(hash); }
    uint32_t SwingMode() override { return o.f->trackerState; }
    void SwingEnd() override { o.host->swingEnd(); }
    void SwingCarry(float* a, float* b, float* rate) override { o.host->swingCarry(a, b, rate); }
    void DeployCameraShake() override { o.deployShake(false); }
    void FastEntryEffect(float time) override { o.host->blenderHold(time); }
    void EnterNotify(bool) override {}         // STAND-IN: traversal component and message subscriptions
};

struct HostWings::Impl::ExitEnv final : ab::WingsExitEnv {
    Impl& o;
    explicit ExitEnv(Impl& o) : o(o) {}
    void BaseExit() override {}
    void StopGlideShake(uint32_t handle, float fade) override {
        o.host->shakeStop(handle, fade);
        o.host->cameraHeadingClear();
    }
    void ExitNotify() override {}                     // STAND-IN
    void SwingHandoff(float carry, bool flag20) override { o.host->swingHandoff(carry, flag20); }
    void ConsumeButton(uint32_t action) override { o.host->consume(action); }
};

struct HostWings::Impl::CheckEnv final : ab::WingsCheckEnv {
    Impl& o;
    explicit CheckEnv(Impl& o) : o(o) {}
    double FrameDt() override { return o.f->inputDt; }
    bool TmF7c4Bit30() override { return (st::TmGet<uint32_t>(*o.tm, 0x7c4) >> 30) & 1; }
    bool AssistMode() override { return o.tun->toggleMode; }
    float StateClockSince() override {
        return msm2::fmax_sse(static_cast<float>(o.f->gameTime) - o.d.f(0x704), 0.0f);
    }
    float HeroGravity() override { return o.f->heroGravity; }
    float MoverF6dc() override { return moverF(o.f->mover, 0x6dc); }
    float MoverF6e0() override { return moverF(o.f->mover, 0x6e0); }
    bool LandingEnabled() override { return o.host->landingEnabled(); }
    bool LandingIdle(float t, float x) override { return o.host->landingIdle(t, x); }
    void LandingPredict(float t, float x) override { o.host->landingPredict(t, x); }
    uint8_t Tm1138820() override { return o.tm->f800 & 1; }
    bool RequestLandIdle(const ab::WingsLandIdle& r) override { return o.host->landIdle(r); }
    bool RequestLand(const ab::WingsLand& r) override { return o.host->land(r); }

    // HTM slots of states the host does not have decline, as MSM2's do when their conditions fail.
    bool Tm7a0() override { return false; }
    bool Swing() override { return o.host->swing(); }
    bool WingsuitStop() override { return false; }
    bool WebZipEarly(uint32_t a) override { return o.host->webZip(a); }
    void Tm113a610() override {  // 0x113a610(tm, 0)
        st::TmSet<uint32_t>(*o.tm, 0xae0, 3);
        st::TmSet<uint8_t>(*o.tm, 0xae4, 0);
    }
    bool WebLineFire() override { return false; }
    bool SwingCorner(uint32_t) override { return false; }
    bool AirTrick(float) override { return false; }
    bool Jump() override { return o.host->jump(); }
    bool Drag() override { return false; }
    bool LedgeGrab() override { return false; }
    bool WallRun(uint32_t, float) override { return false; }
    bool Swim() override { return o.host->swim(0x7855324c, false, nullptr); }
    bool Pickup() override { return false; }
    bool WebYank() override { return false; }
    bool Tm668() override { return false; }
    bool PowerJump() override { return false; }
    bool VenomDash() override { return false; }
    bool Fall(const Vec3& vel, uint32_t hash, uint32_t hashC, bool flag) override {
        return o.host->fall(vel, hash, hashC, flag);
    }
    void Tm113a520() override { st::TmSet<uint8_t>(*o.tm, 0xb1d, 1); }
};

struct HostWings::Impl::TransitionEnv final : ab::WingsTransitionEnv {
    Impl& o;
    explicit TransitionEnv(Impl& o) : o(o) {}
    int GameSetting(uint32_t id) override {
        if (id != 0x5a) unhosted("transition game setting");
        return o.tun->toggleMode ? 1 : 0;
    }
    int InputMode() override { return 0; }
    bool ButtonTap(uint32_t, float) override { unhosted("input mode 1"); }
    bool ButtonPressed(uint32_t action, float window) override { return o.host->pressed(action, window); }
    bool ButtonHeld(uint32_t action) override { return o.host->down(action, true); }
    void ConsumeButton(uint32_t action) override { o.host->consume(action); }
    int AirState() override { return o.host->airState(); }
    float AirStateTime() override { return o.host->airStateTime(); }
    float AirStateAirTime() override { return o.host->airStateAirTime(); }
    bool NearGround(float a, float b) override { return o.host->dropoffNear(a, b); }
    bool PushVolume() override { return false; }
    bool UpdraftVolume() override { return false; }
    const uint8_t* Mover() override { return o.f->mover; }
    const uint8_t* Abilities() override { return kNoAbilities; }
    float SwingTracker3f8() override { return o.f->tracker3f8; }
    Vec3 MoverVelocity() override { return o.f->moverVel; }
    bool RequestGlide(const ab::WingsEnterData& a) override {
        o.request = a;
        return true;
    }
};

struct HostWings::Impl::ProbeEnv final : ab::WingsProbeEnv {
    Impl& o;
    const Mat4& xf;
    ProbeEnv(Impl& o, const Mat4& xf) : o(o), xf(xf) {}
    Vec3 ActorPosition() override { return row(xf, 3); }
    uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override { return o.q.issue(from, to, radius); }
};

HostWings::HostWings(const std::string& tuningPath) : m_(std::make_unique<Impl>()) {
    m_->tun = loadWingsTuning(tuningPath);
    reset();
}

HostWings::~HostWings() = default;

void HostWings::reset() { m_->d = m_->tun->drv; }

bool HostWings::start(st::TransitionManager& tm, uint32_t flags, const float* arg, uint32_t anim, const WingsFrame& f,
                      WingsHost& host) {
    Impl& o = *m_;
    o.tm = &tm;
    o.f = &f;
    o.host = &host;
    Impl::TransitionEnv te(o);
    return ab::WingsTransition(tm, flags, nullptr, arg, anim, te);
}

bool HostWings::inputTest(const st::TransitionManager& tm, const WingsFrame& f, WingsHost& host) {
    Impl& o = *m_;
    o.f = &f;
    o.host = &host;
    Impl::TransitionEnv te(o);
    return ab::WingsInputTest(tm, false, te);
}

void HostWings::enter(const WingsFrame& f, WingsHost& host) {
    Impl& o = *m_;
    o.f = &f;
    o.host = &host;
    o.d.set(0xe0, f.now);  // State base OnEnter: enter time (actor clock)
    Impl::FrameEnv fe(o);
    Impl::EnterEnv ee(o);
    ab::WingsEnter(o.d, o.request, o.tun->S, f.aero, fe, ee);
}

bool HostWings::check(const WingsFrame& f, WingsHost& host) {
    Impl& o = *m_;
    o.f = &f;
    o.host = &host;
    Impl::FrameEnv fe(o);
    Impl::CheckEnv ce(o);
    if (!ab::WingsCheckTransitions(o.d, fe, ce)) return false;
    Impl::ExitEnv xe(o);
    ab::WingsExit(o.d, fe, xe);
    return true;
}

void HostWings::leave(const WingsFrame& f, WingsHost& host) {
    Impl& o = *m_;
    o.f = &f;
    o.host = &host;
    Impl::FrameEnv fe(o);
    Impl::ExitEnv xe(o);
    ab::WingsExit(o.d, fe, xe);
}

HostWings::Motion HostWings::update(const WingsFrame& f, WingsHost& host) {
    Impl& o = *m_;
    o.f = &f;
    o.host = &host;
    o.motion = {};
    Impl::FrameEnv fe(o);
    ab::WingsUpdate(o.d, o.tun->H, o.tun->S, f.aero, static_cast<float>(f.dt), fe);
    return o.motion;
}

void HostWings::issue(const Mat4& xf, World& w) {
    Impl& o = *m_;
    o.q.world = &w;
    Impl::ProbeEnv pe(o, xf);
    ab::WingsIssueLookAhead(o.d, pe);
}

const ab::WingsuitGlideLocal& HostWings::driver() const { return m_->d; }
const ab::WingsEnterData& HostWings::request() const { return m_->request; }
void HostWings::setDriver(const ab::WingsuitGlideLocal& d) { m_->d = d; }

}  // namespace msm2host
