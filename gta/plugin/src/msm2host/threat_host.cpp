// GTA's attacks as MSM2's attack warnings (threat_host.h).
#include "threat_host.h"

#include "actor_events.h"
#include "sense_focus.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <stdexcept>
#include <string>

#include "dodge.h"

namespace msm2host {

namespace st = msm2::state;

namespace {

[[noreturn]] void unreached(const char* what) {
    throw std::logic_error(std::string("threats: ") + what + " is not reached on the host");
}

template <class T>
T at(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
template <class T>
void put(uint8_t* b, size_t off, T v) {
    std::memcpy(b + off, &v, sizeof v);
}

// The hero's actor handle in the descriptions (+0x0c) and messages: no GTA ped has it.
constexpr uint32_t kHero = 0x7fff0001;
constexpr uint64_t kCamera = 1;
constexpr size_t kRecords = 0x58, kRecordSize = 0xa0;

}  // namespace

void loadThreatTuning(const std::string& path, ThreatTuning& t) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("threat tuning: cannot open " + path);
    char magic[8];
    uint32_t cfgSize = 0;
    bool ok = fread(magic, 1, 8, f) == 8 && std::memcmp(magic, "TSTH0001", 8) == 0;
    uint8_t flags[3]{};
    ok = ok && fread(&t.difficulty, 4, 1, f) == 1 && fread(&t.settings358, 4, 1, f) == 1 && fread(flags, 1, 3, f) == 3;
    t.rangedWarnings = flags[0], t.senseNeedsUnparryable = flags[1], t.senseDisabled = flags[2];
    for (auto& cls : t.classes)
        for (auto& m : cls) {
            uint8_t has = 0;
            ok = ok && fread(&m.base, 4, 1, f) == 1 && fread(&has, 1, 1, f) == 1 && fread(m.mult.data(), 4, 5, f) == 5;
            m.has = has != 0;
        }
    ok = ok && fread(&cfgSize, 4, 1, f) == 1 && cfgSize == 0x1410;
    if (ok) {
        t.config.resize(cfgSize);
        ok = fread(t.config.data(), 1, cfgSize, f) == cfgSize;
    }
    uint32_t n = 0;
    ok = ok && fread(&n, 4, 1, f) == 1;
    for (uint32_t i = 0; ok && i < n; ++i) {
        ThreatTuning::TimeScaleRef r;
        uint8_t ramped[4];
        ok = fread(&r.offset, 4, 1, f) == 1 && fread(&r.name, 4, 1, f) == 1 && fread(ramped, 1, 4, f) == 4 &&
             fread(r.prius.data(), 1, r.prius.size(), f) == r.prius.size();
        r.ramped = ramped[0];
        t.timeScales.push_back(r);
    }
    fclose(f);
    if (!ok) throw std::runtime_error("threat tuning: bad file " + path);
}

// HeroSpiderSenseManager's engine calls: the events and messages go to the output (the halo's state); no FX handle
// (+0x384 stays 0: the halo is drawn GTA-side from the output), no camera object and no audio focus (no MSM2 sounds).
struct HostThreats::SenseEnv final : st::SpiderSenseEnv {
    HostThreats& o;
    double clock = 0;
    Vec3 head{}, camera{};
    uint8_t event[0x148]{};
    std::deque<std::array<uint8_t, 0x200>> msgs;
    explicit SenseEnv(HostThreats& h) : o(h) {}
    uint32_t HeroId() override { return kHero; }
    uint32_t postHash = 0;  // the hash of the message Post last handed out (SpiderSenseWarningStopEvent)
    Event kind = Event::WarningStart;
    uint8_t* Post(uint32_t hash, uint32_t, uint32_t) override {
        postHash = hash;
        msgs.emplace_back();
        return msgs.back().data();
    }
    void PostAudio(uint32_t, uint32_t, uint32_t) override {}
    uint64_t FindEffect(uint32_t h) override {
        if (h) unreached("the halo FX handle (+0x384)");
        return 0;
    }
    void EffectParam(uint64_t, uint32_t, float) override { unreached("the halo FX parameter"); }
    uint8_t* NewEvent(Event k) override {
        kind = k;
        std::memset(event, 0, sizeof event);
        return event;
    }
    // The hero's Conduits answer the events (actor_events.h): SpiderSenseWarningStartEvent 0x40a54a31 with chr_playable_spidey_sense_activate, the stop message
    // SpiderSenseWarningStopEvent 0x199f7629 with chr_playable_spidey_sense_lp_STOP; the imminent-danger pair has Miles' VFX only.
    void Send(uint8_t* e, uint32_t) override {
        if (e != event) {  // the stop message
            if (postHash) sendActorEvent(postHash);
            return;
        }
        sendActorEvent(kind == Event::WarningStart ? 0x40a54a31u : kind == Event::ImminentStart ? 0x237f9c0au : 0xc5259434u);
    }
    void FreeEvent(uint8_t*, Event e) override {
        if (e == Event::WarningStart) ++o.out_.haloStarts;
        else if (e == Event::ImminentStart) ++o.out_.imminentStarts;
        else ++o.out_.imminentStops;
    }
    double Clock() override { return clock; }
    bool AlertSetting() override { return false; }
    uint64_t FindHandleObject(uint32_t h) override {
        if (h) unreached("the spider sense's hero component handle (+0x380)");
        return 0;
    }
    void ObjectCount(uint64_t, int) override { unreached("the spider sense's hero component"); }
    bool CameraPosition(Vec3* out) override {
        *out = camera;
        return true;
    }
    Vec3 HeadPosition() override { return head; }
    // The audio focus the warning starts and stops (spider_sense.cpp); HeroAudio ramps the focus parameters to it (hero_audio.cpp senseFocus). The component's
    // vf6 is read as enabled: the take dev/rbaudio-1 has the focus parameters ramp at every warning.
    bool AudioFocusOn() override { return g_senseFocusOn; }
    void SetAudioFocusOn(bool on) override { g_senseFocusOn = on; }
    bool AudioFocusEnabled() override { return true; }
    void AudioFocus() override {}  // 0x10f5d80 with a zero step: the ramps move in HeroAudio::frame
    // !0x34711b0(hero id) (the hero is the local player) or the ability lock 0x3a.
    bool Suppressed() override;
    int32_t DebugDraw() override { return 0; }
};


// 0x108a940's engine calls: the config's references resolve to the recorded TimeScaleBasePrius (ThreatTuning).
struct HostThreats::TimeScaleEnv final : st::ThreatTimeScaleEnv {
    HostThreats& o;
    explicit TimeScaleEnv(HostThreats& h) : o(h) {}
    const ThreatTuning::TimeScaleRef* ref(size_t off) const {
        for (const auto& r : o.tuning_.timeScales)
            if (r.offset == off) return &r;
        return nullptr;
    }
    void Enable() override {}
    const uint8_t* Config() override { return o.tuning_.config.data(); }
    const uint8_t* Prius(size_t off) override {
        if (const auto* r = ref(off)) return r->prius.data();
        if (at<uint64_t>(o.tuning_.config.data(), off) != 0) unreached("a time scale reference the tuning lacks");
        return nullptr;
    }
    uint32_t NameHash(size_t off) override {
        const auto* r = ref(off);
        return r ? r->name : 0;
    }
    void Apply(const uint8_t* prius, uint32_t) override {
        const ThreatTuning::TimeScaleRef* r = nullptr;
        for (const auto& x : o.tuning_.timeScales)
            if (x.prius.data() == prius) r = &x;
        o.slow_.on = true;
        o.slow_.t = 0;
        o.slow_.scale = at<float>(prius, 0x40);
        o.slow_.duration = at<float>(prius, 0x44);
        o.slow_.blendIn = r && r->ramped ? at<float>(prius, 0x58) : 0.0f;
        o.slow_.exponent = r && r->ramped ? at<float>(prius, 0x5c) : 1.0f;
        o.slow_.blendOut = r && r->ramped ? at<float>(prius, 0x60) : 0.0f;
        o.slow_.outExponent = r && r->ramped ? at<float>(prius, 0x64) : 1.0f;
    }
};


struct HostThreats::Env final : st::ThreatSenseEnv, st::ThreatFinalizeEnv, st::ThreatDodgeEnv {
    HostThreats& o;
    std::function<bool(uint32_t)> locked;
    double now = 0;
    float dt = 0;
    uint32_t frame = 0, zipFrame = 0, serial = 1, nextWarning = 1;
    Vec3 heroPos{};
    uint64_t lastActor = 0;
    std::deque<std::array<uint8_t, 0x200>> msgs;
    std::unordered_map<uint32_t, int> immune;      // the damage filter's handles (counted)
    std::unordered_map<uint32_t, int> warnings;    // ranged warning handle -> attacker
    float matrix[0x20]{};
    Env(HostThreats& h, std::function<bool(uint32_t)> l) : o(h), locked(std::move(l)) {}

    const ThreatActor* actor(uint64_t token) const {
        for (const ThreatActor& a : o.in_.actors)
            if (uint64_t(uint32_t(a.handle)) == token) return &a;
        return nullptr;
    }
    // ThreatEnv / ThreatTimeEnv / ThreatDodgeEnv
    uint64_t FindActor(uint32_t h) override {
        if (h == kHero) return kHero;
        return h != 0 && actor(h) ? h : 0;
    }
    uint32_t ActorHandle(uint64_t a) override { return uint32_t(a); }
    uint64_t FindComponent(uint64_t, uint32_t) override { return 0; }
    uint64_t FindComponentB(uint64_t, uint32_t) override { return 0; }
    uint32_t ComponentHandle(uint64_t) override { unreached("a bot component's handle"); }
    uint64_t HitReactReference(uint64_t) override { unreached("a bot's HitReact reference"); }
    uint64_t ShotReference(uint64_t) override { unreached("a DodgeableShot"); }
    void CreateAudioFocusTracker(uint64_t) override {}  // SFX ducking of the attacker (no MSM2 sounds)
    bool InState(uint64_t, bool) override { unreached("a bot state machine"); }
    float Settings358() override { return o.tuning_.settings358; }
    uint32_t HeroId() override { return kHero; }
    bool AttackImmune(uint32_t, float, uint32_t) override { return false; }  // 0x69d960: the attacker's HitReactGame
    uint8_t* Post(const st::ThreatMessage& m) override {
        ++o.out_.messages;
        // The attack windows' summary events (HeroPerfectDodgeWindowOpenEvent, HeroRangedPerfectDodgeWindowOpenEvent, the counterable window's close ...) are the
        // hero's: its Conduits answer them (actor_events.h).
        if (m.nullPayload && m.target == kHero) sendActorEvent(m.hash);
        msgs.emplace_back();
        uint8_t* b = msgs.back().data();
        std::memset(b, 0, 0x200);
        put<uint32_t>(b, 0, m.hash);
        return b;
    }
    bool HasSpiderSense() override { return true; }
    void SpiderSenseRelease(uint32_t h) override { st::SpiderSenseRelease(o.sense_, h, *o.senseEnv_); }
    void ReleaseHandle(uint32_t h) override {
        o.out_.rangedReleased.push_back(h);
        warnings.erase(h);
    }
    void ClearTargetBits(uint64_t, uint32_t) override {}  // the attacker's HeroRangedTargetBias (web strike aim)
    void DropDamageFilter(uint32_t h) override { DropFilter(h); }
    uint32_t NextSerial() override { return serial++; }
    double Now() override { return now; }
    bool ImpactBlocked() override { return false; }
    bool OnScreen(uint64_t a, uint64_t t) override {
        if (t != kHero) unreached("an attack on another target");
        const ThreatActor* x = actor(a);
        return x && x->onScreen;
    }
    bool NearScreenEdge(uint64_t, float, float) override { return false; }
    uint64_t FindHandleObject(uint32_t h) override {
        if (h) unreached("a handle object");
        return 0;
    }
    int32_t HandleObject58(uint64_t) override { unreached("a handle object"); }
    uint32_t DifficultyIndex() override { return o.tuning_.difficulty; }
    uint64_t AssetObject(uint64_t) override { unreached("an attack asset reference"); }
    Lookup Difficulty(float, uint32_t category, uint64_t attacker, uint32_t, const int32_t*, uint32_t index,
                      uint64_t) override {
        const ThreatActor* a = actor(attacker);
        if (!a || category < 0x11 || category > 0x16) unreached("a difficulty lookup outside the attack categories");
        const ThreatTuning::Mod& m = o.tuning_.classes[size_t(a->cls)][category - 0x11];
        return {m.base, m.mult[index], m.has};
    }
    const float* DefaultWindows() override { unreached("the HeroDodgeConfig DefaultWindows fallback"); }
    uint32_t Component120(uint64_t) override { unreached("the attacker data component"); }
    // ThreatWindowEnv
    uint32_t Frame() override { return frame; }
    uint64_t Tracker() override { return 0; }
    const uint8_t* Config() override { return o.tuning_.config.data(); }
    Vec3 HeroPosition() override { return heroPos; }
    float ActorTimeStep() override { return dt; }
    void PickReaction(uint32_t index) override {
        // 0x108c9c0 for an attacker without MSM2's HitReact reference (record +0x28 is 0).
        uint8_t* rec = o.dodge_.manager().b + kRecords + size_t(index) * kRecordSize;
        if (at<uint32_t>(rec, 0x84) == frame) return;
        put<uint32_t>(rec, 0x84, frame);
        put<uint64_t>(rec, 0x30, 0);
        if (((at<uint32_t>(rec, 0x8c) >> 3) & 1) && ((at<uint32_t>(rec, 0x88) >> 5) & 1) && at<int32_t>(rec, 4) < 2 &&
            at<int64_t>(rec, 0x28) < 0)
            unreached("0x108c9c0's random reaction pick");
    }
    uint32_t HandleGet(uint64_t) override { unreached("a bot anim handle"); }
    uint64_t EntityLookup(uint32_t) override { unreached("a bot anim entity"); }
    float ActorValue(uint64_t, uint64_t, uint32_t) override { unreached("a bot anim actor value"); }
    float LayerTime(uint64_t) override { unreached("a bot anim layer"); }
    Vec3 AttackerPosition(uint64_t a) override {
        const ThreatActor* x = actor(a);
        if (!x) unreached("a missing attacker's position");
        return x->pos;
    }
    int32_t DebugMode() override { return 0; }
    bool DebugNoPenalty() override { return false; }
    float ParryPenalty(const uint8_t*, uint32_t) override { unreached("the failed parry penalty table"); }
    void SlowMoHint(size_t) override {
        if (o.dodge_.manager().b[0x1d98] & 2) unreached("0x108ac60's slow motion hint");
    }
    void SetTargetBits(uint64_t, uint32_t) override {}  // the attacker's HeroRangedTargetBias (web strike aim)
    void TrackAttacker(uint64_t, uint64_t) override { unreached("the tracker"); }
    uint64_t SpiderSense() override { return reinterpret_cast<uint64_t>(&o.sense_); }
    void ImminentOn(uint64_t) override { st::SpiderSenseImminentOn(o.sense_, *o.senseEnv_); }
    void ImminentOff(uint64_t) override { st::SpiderSenseImminentOff(o.sense_, *o.senseEnv_); }
    void SenseWindow(uint64_t, uint8_t in, float lead) override {
        put<float>(o.sense_.b, 0x3a8, lead);
        o.sense_.b[0x3ac] = in;
    }
    // ThreatSenseEnv
    bool HeroIsLocal() override { return true; }
    uint64_t Camera() override { return kCamera; }
    bool HeroHasComponent() override { return false; }
    bool WebStateBusy() override { return locked(10); }
    uint32_t ZipFrame() override { return zipFrame; }
    uint32_t Frame708() override { return frame; }
    const float* ActorTransform(uint64_t a) override {
        lastActor = a;
        return actor(a) ? matrix : nullptr;
    }
    bool SphereVisible(uint64_t, const float*, float) override {
        const ThreatActor* x = actor(lastActor);
        return x && x->onScreen;
    }
    bool RangedWarnings() override { return o.tuning_.rangedWarnings; }
    bool SenseNeedsUnparryable() override { return o.tuning_.senseNeedsUnparryable; }
    bool SenseDisabled() override { return o.tuning_.senseDisabled; }
    void SenseAdd(uint64_t, uint32_t h) override { st::SpiderSenseAdd(o.sense_, h, *o.senseEnv_); }
    void SenseRelease(uint64_t, uint32_t h) override { st::SpiderSenseRelease(o.sense_, h, *o.senseEnv_); }
    uint32_t CreateRangedWarning(uint64_t a, uint32_t weapon, float lead, float perfect, uint32_t) override {
        if (weapon) unreached("a ranged warning on a weapon actor");
        const uint32_t h = nextWarning++;
        warnings[h] = int(a);
        o.out_.rangedNew.push_back({int(a), lead, perfect, h});
        return h;
    }
    void HitReactNotify(uint64_t) override { unreached("the attacker's HitReact notify"); }
    // 0x1085010 (the attacker's dodge prompt): its record bookkeeping; the prompt itself (0x1086c60's direction, the bot
    // anim events 0xdf59d0 / 0xdf7bf0) has no MSM2 bot graph on a GTA ped. STAND-IN: 0x1086c60 answers no direction.
    void AttackerReact(size_t rec) override {
        uint8_t* r = o.dodge_.manager().b + rec;
        const uint32_t f = at<uint32_t>(r, 0x8c);
        if (!((f >> 10) & 1)) {
            put<uint32_t>(r, 0x8c, f | 0x400);
            FindActor(at<uint32_t>(r, 8));
            r[0x9e] = uint8_t((r[0x9e] & 0xfe) | ((at<uint32_t>(r, 0x8c) >> 13) & 1));
            return;
        }
        if ((f >> 11) & 1) return;
        if ((((f >> 13) ^ r[0x9e]) & 1) == 0) return;
        r[0x9e] = uint8_t((r[0x9e] & 0xfe) | ((f >> 13) & 1));
        FindActor(at<uint32_t>(r, 8));
    }
    void TimeScaleClear() override {}
    void TimeScaleSet(float, float) override { unreached("an attack's RealDodgeTime slow motion"); }
    // ThreatImmunityEnv / ThreatDodgeEnv
    void AddFilter(uint32_t h) override { ++immune[h]; }
    void DropFilter(uint32_t h) override { immune.erase(h); }
    void FilterObject() override {}
    bool ModifierAllows(uint64_t, uint32_t) override { unreached("a DodgeableAttackModifier"); }
    const float* ActorMatrix(uint64_t a) override {
        const ThreatActor* x = actor(a);
        if (!x) unreached("a missing attacker's matrix");
        // The attacker's world matrix: GTA peds face the hero they attack (rows right, up, forward, position).
        const Vec3 d{heroPos.x - x->pos.x, 0.0f, heroPos.z - x->pos.z};
        const float l = std::sqrt(d.x * d.x + d.z * d.z);
        const Vec3 fw = l > 0 ? Vec3{d.x / l, 0.0f, d.z / l} : Vec3{0, 0, 1};
        const float m[16] = {fw.z, 0, -fw.x, 0, 0, 1, 0, 0, fw.x, 0, fw.z, 0, x->pos.x, x->pos.y, x->pos.z, 1};
        std::memcpy(matrix, m, sizeof m);
        return matrix;
    }
    bool HeroHasThreatSensor() override { return false; }
    void SendTo(st::DodgeReactionEvent&, uint32_t) override {}
    bool BeatToThePunch(uint32_t&, int32_t& move) override {
        move = 0;  // STAND-IN: the hero's melee move against GTA peds is not offered to beat to the punch
        return false;
    }
    void PacketBegin(int32_t) override { unreached("the beat-to-the-punch packet"); }
    bool Interrupts(uint64_t) override { unreached("the beat-to-the-punch packet"); }
    void PacketScope(int) override {}
};

bool HostThreats::SenseEnv::Suppressed() { return o.env_->locked(0x3a); }

HostThreats::HostThreats(HostDodge& dodge, const ThreatTuning& tuning, std::function<bool(uint32_t)> locked)
    : dodge_(dodge), tuning_(tuning), env_(std::make_unique<Env>(*this, std::move(locked))),
      senseEnv_(std::make_unique<SenseEnv>(*this)), timeScaleEnv_(std::make_unique<TimeScaleEnv>(*this)) {
    reset();
}
HostThreats::~HostThreats() = default;

st::ThreatDodgeEnv& HostThreats::dodgeEnv() { return *env_; }
st::ThreatTimeScaleEnv& HostThreats::timeScaleEnv() { return *timeScaleEnv_; }
void HostThreats::noteDodge(int attacker, uint32_t result) { out_.dodged.push_back({attacker, result}); }
void HostThreats::timeScaleOff() { slow_ = {}; }

void HostThreats::reset() {
    // HeroSpiderSenseManager initialize 0x10f4450: +0x38c / +0x390 0, +0x3a0 0, +0x3a1 1, +0x3a2 0, +0x3a4 0, +0x3ac 0,
    // +0x3a8 -1.
    sense_ = {};
    sense_.b[0x3a1] = 1;
    put<float>(sense_.b, 0x3a8, -1.0f);
    env_->immune.clear();
    env_->warnings.clear();
    in_ = {};
    slow_ = {};
    external_ = own_ = 1.0f;
    out_ = {};
}

void HostThreats::input(const ThreatInput& in) {
    in_.actors = in.actors;
    in_.ops.insert(in_.ops.end(), in.ops.begin(), in.ops.end());
}

void HostThreats::frame(double now, float dt, uint32_t frame, const Vec3& heroPos, const Vec3& cameraPos,
                        uint32_t zipFrame) {
    st::DodgeManager& m = dodge_.manager();
    Env& e = *env_;
    out_.haloStarts = out_.haloStops = out_.imminentStarts = out_.imminentStops = out_.messages = 0;
    out_.rangedNew.clear();
    out_.rangedReleased.clear();
    out_.dodged.clear();
    e.msgs.clear();
    senseEnv_->msgs.clear();
    e.now = now, e.dt = dt, e.frame = frame, e.zipFrame = zipFrame, e.heroPos = heroPos;
    senseEnv_->clock = now;
    senseEnv_->head = heroPos + Vec3{0.0f, 1.6f, 0.0f};
    senseEnv_->camera = cameraPos;
    // Batch A 0x1083e60: the drain of what the bots posted during the last frame.
    st::ThreatDrain(m, e, e);
    // The bots' calls (RegisterAttack 0x108fe30 builds the description as 0x108e640 / 0x108f6a0 /
    // 0x108e6e0 do from the attack's BotAttackDodgeData: see ThreatOp).
    for (const ThreatOp& op : in_.ops) {
        const uint32_t h = uint32_t(op.attacker);
        if (op.kind == ThreatOp::Kind::End) {
            st::ThreatQueueOp(m, h, 1);
            continue;
        }
        if (op.kind == ThreatOp::Kind::Hit) {
            st::ThreatQueueOp(m, h, 3);
            continue;
        }
        st::AttackDesc d;
        st::AttackDescDefault(d);
        // The flags of MSM2's recorded attacks (dev/spidersense-1): the hunters' rifle fire (Firing 0xa240a0) 0x7848b,
        // their punches (BotStateMeleeGame 0x850260) 0x1078487; the BotAttackDodgeData times all -1 (the difficulty
        // lookup's), ParryType 0.
        put<uint32_t>(d.b, 0, op.ranged ? 0x7848bu : 0x1078487u);
        put<uint32_t>(d.b, 4, h);
        put<uint32_t>(d.b, 8, 0);
        put<uint32_t>(d.b, 0xc, kHero);
        put<float>(d.b, 0x5c, op.timeToImpact);
        st::ThreatQueueAdd(m, h, d);
    }
    // The posts land in the queue after the drain: MSM2's bots update after the hero's batch A, so a post becomes a record at
    // the next frame's drain (dev/spidersense-1: registration at game frame 3832, the warning on at 3833).
    in_.ops.clear();
    // 0x108dde0's attack blocks, in its order.
    {
        const float t = at<float>(m.b, 0x1d00);
        put<float>(m.b, 0x1d00, (dt < t || dt < 0.0f) ? float(msm2::sf(t) - msm2::sf(dt)) : 0.0f);
    }
    st::ThreatImmunityTick(m, dt, e);
    st::ThreatWindows(m, true, e);
    st::ThreatBeatPass(m, e);
    if (0.0f < at<float>(m.b, 0x1ce8)) {
        dodge_.decide();
        const float t = at<float>(m.b, 0x1ce8);
        put<float>(m.b, 0x1ce8, (dt < t || dt < 0.0f) ? float(msm2::sf(t) - msm2::sf(dt)) : 0.0f);
    }
    dodge_.recovery();
    st::ThreatSense(m, e);
    // HeroSpiderSenseManager's update batch 0x10f4820.
    const bool wasOn = sense_.b[0x3a0];
    st::SpiderSenseUpdate(sense_, *senseEnv_);
    if (wasOn && !sense_.b[0x3a0]) ++out_.haloStops;
    out_.halo = sense_.b[0x3a0];
    out_.imminent = at<int32_t>(sense_.b, 0x390) > 0;
    if (slow_.on) {
        // the envelope runs on real time (the recorded ramp: 1 -> 0.47 in the 0.15 s after a perfect roll's start,
        // dev/spidersense-1 9188-9197, is 0.2 s of PerfectDodgeTimeScale's blend-in in real time); MSM2's dt is the
        // scaled one
        const float real = out_.timeScale > 0.0f ? dt / out_.timeScale : dt;
        slow_.t += real;
        const float t = slow_.t;
        float s;
        if (t < slow_.blendIn) s = 1.0f + (slow_.scale - 1.0f) * std::pow(t / slow_.blendIn, slow_.exponent);
        else if (t < slow_.blendIn + slow_.duration) s = slow_.scale;
        else if (t < slow_.blendIn + slow_.duration + slow_.blendOut)
            s = slow_.scale + (1.0f - slow_.scale) *
                                  std::pow((t - slow_.blendIn - slow_.duration) / slow_.blendOut, slow_.outExponent);
        else {
            s = 1.0f;
            slow_.on = false;
        }
        out_.timeScale = s;
    } else {
        out_.timeScale = 1.0f;
    }
    own_ = out_.timeScale;
    if (external_ < out_.timeScale) out_.timeScale = external_;
    out_.immune.clear();
    for (const auto& [h, n] : e.immune) out_.immune.push_back(int(h));
    out_.attacks.clear();
    out_.impacts.clear();
    for (uint32_t i = 0; i < at<uint32_t>(m.b, 0xa58); ++i) {
        const uint8_t* rec = m.b + kRecords + size_t(i) * kRecordSize;
        out_.attacks.push_back(int(at<uint32_t>(rec, 8)));
        const double impact = at<double>(rec, 0x50);
        if (impact > 0.0) out_.impacts.push_back({int(at<uint32_t>(rec, 8)), impact - now, bool(rec[0x8c] & 1)});
    }
}

}  // namespace msm2host
