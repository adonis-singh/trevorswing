// MSM2's WAM combat components on the host (wam.h).
#include "wam.h"

#include "actor_events.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include "msm2/wam_collision_finder.h"
#include "msm2/state.h"

namespace msm2host {

namespace {
// An ImpactLevel field of a clip payload (the enum name's crc32: kImpact_None .. kImpact_Extreme, enum 0x3b1e2e8d) as its value; a name outside the enum is 0.
uint32_t ImpactLevelOf(uint32_t nameCrc) {
    constexpr uint32_t kNames[] = {0xf21c1713, 0x36f0a192, 0x29f4d510, 0x27db873a, 0x573fca28};
    for (uint32_t i = 0; i < 5; i++)
        if (kNames[i] == nameCrc) return i;
    return 0;
}
std::vector<std::string> g_wamStarts;
void noteStart(uint32_t move, std::vector<msm2::wam::Instance::Step>& trace, const std::string& pick) {
    std::string line = "move=" + std::to_string(move) + " path=";
    int32_t last = -2;
    std::vector<int32_t> nodes;
    for (const auto& s : trace)
        if (s.node != last) nodes.push_back(last = s.node);
    for (size_t k = nodes.size() > 32 ? nodes.size() - 32 : 0; k < nodes.size(); ++k)
        line += (line.back() == '=' ? "" : ",") + std::to_string(nodes[k]);
    trace.clear();
    line += pick;
    if (g_wamStarts.size() < 256) g_wamStarts.push_back(std::move(line));
}
}  // namespace

std::vector<std::string> takeWamStarts() { return std::exchange(g_wamStarts, {}); }


namespace st = msm2::state;
namespace wam = msm2::wam;
namespace wt = msm2::wamtarget;
namespace wu = msm2::wamuser;
namespace ml = msm2::melee;

namespace {

Vec3 xyz(const msm2::Vec4& v) { return {v.x, v.y, v.z}; }

template <class T> T Get(const uint8_t* p, size_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

[[noreturn]] void notHosted(const std::string& what) { throw std::logic_error("HostWam: " + what + " is not hosted"); }

std::vector<uint8_t> readFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("cannot read " + path);
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(f), {});
}

constexpr uint64_t kPeterGraph = 0x8e4a3f4bea4223ddull;  // spiderman_default.wam.nodegraph
// Actor handles ((generation & 0x7ff) << 20 | index): the hero 1 << 20 | 1, the peds from index 2.
constexpr uint32_t kHeroHandle = (1u << 20) | 1u;
constexpr uint32_t kCacheHandle = 0x10;  // HeroPointerCache's component handle (move +0x00)
// The picker's component handles (dev/wampick-2 / -tgt2: +0x50 WAMCollisionFinder, +0x54 MeleeSwingPointHunter,
// +0x58 WAMGraphInstanceManager resolve; +0x5c the lock-on component and +0x60 do not).
constexpr uint32_t kFinderHandle = 0x11, kHunterHandle = 0x12, kGraphsHandle = 0x13;
constexpr uint64_t kGraphManager = 0x13;  // the context's +0xf0: the manager (the port only tests it for 0)
constexpr uint32_t kGraphInstance = 0x500011;  // move +0xc: the graph instance's handle (dev/wampick-2)
// The body radius the WAMCollisionFinder adds to its range for a ped. OURS: MSM2 reads the bot's own mover config
// (component 0xc1e93c0's [+0x48] +0x70); the peds have none. 0.45 is what MSM2 adds for its hunters (dev/intocollision-1:
// all 786 issues) and webshooter.cpp's kBodyRadius.
constexpr float kFinderPedRadius = 0.45f;

// Globals the picker reads (dev/wampick-2, -tgt2: every update and query): 0x99c9b84 the press-and-hold limit
// 0.26667, 0x99c9b90 the lock-on facing dot limit -0.707, 0x9efc0e4 game mode -1, 0xba9d9b0 0, 0xba9ba1c 0 (no
// forced variety), 0xb216100 0 (AttackTiming graphs run), 0xc10e6a0 time rate 1.
constexpr float kHoldLimit = 0.26666999f;
constexpr float kFacingLimit = -0.707f;
constexpr int32_t kGameMode = -1;
// HeroWAMUser's WAMUserConfig (Peter's UniqueHeroConfig +0x228): CharacterComboTag 0x14, ParkourPersistDuration 0.1
// (docs/re/wam-user.md "Recorded host answers").
constexpr uint32_t kCharacterComboTag = 0x14;
constexpr float kParkourPersist = 0.1f;
// 0x1069280([cache+0x78]): Peter's character kind (dev/wampick-tgt2: 0 in all 25 calls).
constexpr int32_t kCharacterKind = 0;
// HeroSpiderAssaultManager in the peter_motorpool save: three bars of 100, the first at 10.38 (dev/wamuser-4/5).
constexpr float kFocusBar0 = 10.38f;

// The hunters MSM2's air punch and swing kick picked (dev/wamtgt-3 / -4, docs/re/wam-targets.md) are what a GTA ped
// answers as a target: a WAMTarget with DefaultNearGroundHeight -1, no sub-locations, no graph, no ground provider and
// a mover; TargetData kBot | kThrowable | kHeadTrackTarget (0x840002), targetable; Health; a MoverStandard and a
// MoverManager; a HitReactGame; no exclude, awareness, on-ground or knock-up component; combo tags bit 20 (+0x48).
// WAMTarget state flags: kOnGround | kNearGround 0x3000 standing, kInAir 0x800 off the ground, kFlung 0x80 thrown
// (ragdolled in the air), kHitReact 0x40 in a hit reaction (ragdolled on the ground), kProneOnGround 4 lying,
// kActiveFinisherVulnerable 0x40000 always, kAwareOfHero 0x200000 when the ped has noticed the hero (WorldPed::aware,
// GtaWorld::pedAwareOfHero: OURS, GTA peds have no MSM2 awareness). Every ped is still an enemy the hero can attack (the user's
// decision); an unaware one is stealthable (WAMIsTargetStealthableNode 0xfd8450), so X from behind within 3.1 m picks the ground
// stealth takedown StealthKill. Its action has no authored HeroStateType: MSM2's default-constructed Synced one (the stand-in loop
// in the constructor).
constexpr uint32_t kPedTargetTypes = 0x840002;
constexpr size_t kStateTypeSize = 0x100;  // a WAMHeroStateType_Synced object is 0xd8 bytes
constexpr float kPedBoundsStanding = 0.88f, kPedBoundsDown = 0.22f;  // bounds centre above the feet

// HeroMeleeRangeData at an image offset: the fields 0x1f47470 copies (+0x08..+0x20).
wt::Range rangeAt(const std::vector<uint8_t>& c, size_t off) {
    wt::Range r{};
    r.maxXZ = Get<float>(c.data(), off + 0x08);
    r.maxTop = Get<float>(c.data(), off + 0x0c);
    r.maxBottom = Get<float>(c.data(), off + 0x10);
    r.snapMin = Get<float>(c.data(), off + 0x14);
    r.snapMax = Get<float>(c.data(), off + 0x18);
    r.ignoreAngle = Get<float>(c.data(), off + 0x1c);
    r.ignoreSnapNoInput = c[off + 0x20];
    return r;
}

}  // namespace

uint32_t PedTargetFlags(const WorldPed& p) {
    uint32_t f = 0x40000 | p.botFlags;
    if (p.aware) f |= 0x200000;  // kAwareOfHero (MSM2's 0xfde4b0 writes it from the bot's awareness)
    if (p.inAir) {
        f |= 0x800;
        if (p.heightAbove <= 1.0f) f |= 0x1000;
        if (p.ragdoll) f |= 0x80;
    } else {
        f |= 0x3000;
        if (p.ragdoll) f |= 0x40 | 4;
    }
    return f;
}

// An actor: its first qword is its transform (MSM2's [actor]); the handle words at +8 / +0xc as MSM2 keeps them.
struct HostWam::Actor {
    wt::Transform* xf;              // +0x00
    uint16_t generation;            // +0x08
    uint16_t pad0a;
    uint32_t index;                 // +0x0c
    uint32_t handle;
    int ped;                        // 0: the hero
    WorldPed info;
    wt::Transform transform;
    alignas(16) uint8_t wamTarget[0x150];  // the ped's WAMTarget image (+0x108 / +0x10c state flags)
    alignas(16) uint8_t mover[0x780];      // the ped's MoverStandard image (+0x6dc, +0x6e0)
};

HostWam::Actor* HostWam::actor(uint32_t handle) const {
    if (!handle) return nullptr;
    for (const auto& a : actors_)
        if (a->handle == handle) return a.get();
    return nullptr;
}
uint32_t HostWam::heroHandle() const { return kHeroHandle; }
uint64_t HostWam::actorOf(uint32_t handle) const { return reinterpret_cast<uint64_t>(actor(handle)); }
int HostWam::pedOf(uint32_t handle) const {
    const Actor* a = actor(handle);
    return a ? a->ped : 0;
}
void HostWam::sendToTargets(const uint8_t* list, uint32_t hash) const {
    int32_t n = 0;
    std::memcpy(&n, list + 8, 4);
    for (int32_t i = 0; i < n; ++i) {
        uint32_t handle = 0;
        std::memcpy(&handle, list + 4 * size_t(i), 4);
        const int ped = pedOf(handle);
        if (!ped) continue;
        const uint8_t* t = reinterpret_cast<const uint8_t*>(transformOf(actorOf(handle)));
        float p[3] = {};
        if (t) std::memcpy(p, t + 0x30, 12);
        sendEnemyActorEvent(ped, p[0], p[1], p[2], hash);
    }
}
// An event to a finisher's target (the ped's Conduits answer it); b: the byte at +0x138 (0xa8b23d43's, the move's kills-target byte).
void HostWam::sendFinisherVictim(uint32_t handle, uint32_t hash, uint8_t b) const {
    const int ped = pedOf(handle);
    if (!ped) return;
    const uint8_t* t = reinterpret_cast<const uint8_t*>(transformOf(actorOf(handle)));
    float p[3] = {};
    if (t) std::memcpy(p, t + 0x30, 12);
    sendEnemyActorEvent(ped, p[0], p[1], p[2], hash)[0x138] = b;
}
const wt::Transform* HostWam::transformOf(uint64_t a) const { return reinterpret_cast<const Actor*>(a)->xf; }
float HostWam::boundsCenterHeight(uint64_t a) const {
    const Actor& x = *reinterpret_cast<const Actor*>(a);
    return x.ped && x.info.ragdoll && !x.info.inAir ? kPedBoundsDown : kPedBoundsStanding;
}
const uint8_t* HostWam::wamTargetOf(uint64_t a) const {
    const Actor& x = *reinterpret_cast<const Actor*>(a);
    return x.ped ? x.wamTarget : nullptr;
}

// 0xfbb590 on the hero graph.
void HostWam::userAttack(msm2::animgraph::Graph& g, uint64_t target, const uint8_t* dir, uint32_t move, bool stance) {
    struct Env final : wu::AttackTagsEnv {
        HostWam& o;
        msm2::animgraph::Graph& g;
        Env(HostWam& w, msm2::animgraph::Graph& gr) : o(w), g(gr) {}
        const uint8_t* Move(uint32_t m) override { return reinterpret_cast<const uint8_t*>(o.move(m)); }
        bool IsA(const void* obj, uint32_t h) override { return o.isA(obj, h); }
        Vec3 HeroPosition() override { return xyz(o.actors_[0]->transform.m.r[3]); }
        Vec3 TargetPosition(uint64_t a) override { return xyz(reinterpret_cast<const Actor*>(a)->transform.m.r[3]); }
        const uint8_t* TargetTransform(uint64_t a) override {
            return reinterpret_cast<const uint8_t*>(reinterpret_cast<const Actor*>(a)->xf);
        }
        // 0x3eef60 on the ped's 0xad6ec60 component: the hunters' kind tag, 0x19fdf677 in every call of
        // dev/enemyreact-12 (accept1.spec).
        bool TargetTag(uint64_t, uint32_t* t) override {
            *t = 0x19fdf677u;
            return true;
        }
        void SetTag(uint32_t key, uint32_t v) override { g.SetTag(key, v); }
        void SetFloat(uint32_t key, float v) override { g.SetVar(key, v); }
        bool Macro(uint32_t mask) override { return o.hero_.macro(mask); }
        const uint8_t* BeamIdle() override { return o.hero_.beamIdle(); }
        bool WallGrasp() override { return o.hero_.wallGrasp(); }
        float MoverContactTime() override { return Get<float>(o.hero_.mover(), 0x6dc); }
        void TrackerFallMode0() override { o.hero_.trackerFallMode0(); }
        void TrackerF146() override { o.hero_.trackerF146(); }
    } env(*this, g);
    float d[3];
    std::memcpy(d, dir, sizeof d);
    wu::AttackTags(user_, target, d, move, stance, env);
}
// ---- the AnimImpactEventManager's env ----------------------------------------------------------------------------

struct HostWam::Impact final : msm2::animimpact::Env {
    HostWam& o;
    explicit Impact(HostWam& w) : o(w) {}
    const wam::WamMove& mv(uint32_t h) {
        const wam::WamMove* m = wam::MoveOf(*o.sys_, h);
        if (!m) throw std::logic_error("HostWam: the impact's move is stale");
        if (reinterpret_cast<const uint8_t*>(m)[0x1b8] & 4) notHosted("a move with its own defs (+0x1b8 bit 2)");
        return *m;
    }
    bool HasMove(uint32_t h) override { return wam::MoveOf(*o.sys_, h) != nullptr; }
    // [def +0x268 +0x28]: the move's DamageApplicationType object.
    bool MoveStateIsA(uint32_t h, uint32_t typeHash) override {
        return o.isA(Get<const void*>(mv(h).def, 0x290), typeHash);
    }
    uint32_t MoveF2a4(uint32_t h) override { return Get<uint32_t>(mv(h).def, 0x2a4); }
    uint8_t MoveF2c2(uint32_t h) override { return mv(h).def[0x2c2]; }
    bool ClipPlaying(uint32_t clip) override { return o.hero_.currentOf(clip) != nullptr; }
    bool ClipTime(uint32_t clip, float dt, float* t) override {
        const msm2::animgraph::Instance* in = o.hero_.currentOf(clip);
        if (!in) return false;
        *t = ImpactFireLead(dt, in->rate) + in->duration * in->phase;
        return true;
    }
    std::vector<float> ImpactTimes(uint32_t clip) override {
        const uint32_t h = o.hero_.probeAnim(clip);
        std::vector<float> t = o.hero_.animEvents(h, msm2::animimpact::kImpactEvent);
        o.hero_.releaseAnim(h);
        return t;
    }
    float ConfigFloat(uint32_t clip, uint32_t hash) override {
        const uint32_t h = o.hero_.probeAnim(clip);
        const float v = o.hero_.animEvent(h, hash);
        o.hero_.releaseAnim(h);
        return v;
    }
    [[noreturn]] void Unhosted(const char* what) override { notHosted(what); }

    // ---- the target hit (round three; docs/log/claude-finisher.md "Round three"). STAND-INS, each named where it is given.
    using Obj = const uint8_t*;
    // The impact records' SyncedAnimImpactDataHero payloads (0xf8 bytes: +0x28 DamageDuration, +0x38 HitPauseDuration, +0x3c
    // NoSound, +0x40 ImpactJoint, +0xe8 DamageAmountWeight) built from the clip's impact events, the fields the event lacks at
    // the guessed class defaults (hit pause -1: the manager's +0x1174 then, weight 1). Cached per clip.
    uint32_t dataClip = 0;
    std::vector<std::array<uint8_t, 0xf8>> data;
    void loadData() {
        const uint32_t clip = Get<uint32_t>(o.impact_->data(), 0x1170);
        if (dataClip == clip && !data.empty()) return;
        dataClip = clip;
        data.clear();
        const uint32_t h = o.hero_.probeAnim(clip);
        const auto events = o.hero_.animEventData(h, msm2::animimpact::kImpactEvent);
        o.hero_.releaseAnim(h);
        for (const auto& ev : events) {
            std::array<uint8_t, 0xf8> d{};
            Put<float>(d.data(), 0x38, -1.0f);
            Put<float>(d.data(), 0xe8, 1.0f);
            for (const auto& [name, value] : ev) {
                switch (name) {
                    case 0xdd944989: Put<uint32_t>(d.data(), 0x28, value); break;  // DamageDuration
                    case 0x04e7e2a7: Put<uint32_t>(d.data(), 0x38, value); break;  // HitPauseDuration
                    case 0x41c02dec: Put<uint32_t>(d.data(), 0x3c, value); break;  // NoSound
                    case 0xb5c2190b: Put<uint32_t>(d.data(), 0x40, value); break;  // ImpactJoint
                    case 0x28ceb0a8: Put<uint32_t>(d.data(), 0xe8, value); break;  // DamageAmountWeight
                    case 0xb2dda91f: Put<uint32_t>(d.data(), 0x4c, ImpactLevelOf(value)); break;  // ImpactLevel (the name's crc32)
                    case 0xa03983c1: d[0xc8] = value != 0; break;                                  // OverrideVibration
                    case 0xf4c8b9a8: Put<uint32_t>(d.data(), 0xcc, ImpactLevelOf(value)); break;  // VibrationLevel
                }
            }
            data.push_back(d);
        }
    }
    Obj ImpactData(uint32_t i) override {
        loadData();
        return i < data.size() ? data[i].data() : nullptr;
    }
    // STAND-IN (guess): the record's +0x138 is the participant index in the synced manager; dev/finisher-5's impact had 1 (the
    // guest); every impact of the host's clip has it.
    uint32_t SyncIndex(uint32_t i) override {
        loadData();
        return i < data.size() ? 1u : 0u;
    }
    // [def +0x268 +0x28]: the move's DamageApplicationType object when it IsA the type (the real object of the asset).
    // STAND-IN: a special state type (0xb6f463c9, the kind 6 moves) is reported absent: MSM2's request for it goes through a
    // component of class 0xaea57d0 (0xaf55e0's special branch, not ported), so such a move sends no damage request here and plays
    // no impact sound (before round three the host played the sound for it); its hits are the start packets' as before.
    Obj MoveState(uint32_t move, uint32_t typeHash) override {
        if (typeHash == 0xb6f463c9u) return nullptr;
        const void* app = Get<const void*>(mv(move).def, 0x290);
        return app && o.isA(app, typeHash) ? static_cast<Obj>(app) : nullptr;
    }
    // STAND-IN: the SyncedAnimManagerGame (0xc24eb60) as a byte image with what 0xaf9be0 / 0xaf61f0 / 0xaf55e0 read: the
    // participants' handles (slot k at +0x344 * k + 0x4c: 0 the hero, 1 the move's first target), their flags (+0x38c) 0, and
    // +0xba4, +0xbbc 0. The host's synced melee (HostMeleeSynced, MeleeGuests) is not this component.
    std::array<uint8_t, 0x1000> sync{};
    Obj HeroComponent(uint32_t cls) override {
        if (cls != 0xc24eb60) return nullptr;  // 0xb223f20 and the melee damage component 0xb216130: absent (STAND-IN)
        sync.fill(0);
        Put<uint32_t>(sync.data(), 0x4c, kHeroHandle);
        Put<uint32_t>(sync.data(), 0x344 + 0x4c, Get<uint32_t>(o.impact_->data(), 0x1154));
        return sync.data();
    }
    Obj HeroActor() override { return reinterpret_cast<Obj>(o.actors_[0].get()); }
    uint32_t HeroHandle() override { return kHeroHandle; }
    const float* HeroPosition() override { return &o.actors_[0]->transform.m.r[3].x; }
    Obj Resolve(uint32_t handle) override { return reinterpret_cast<Obj>(o.actor(handle)); }
    const float* ActorPosition(Obj a) override { return &reinterpret_cast<const Actor*>(a)->transform.m.r[3].x; }
    float StateDt() override { return o.dt_; }
    bool ClipFields(uint32_t clip, float* rate, float* time) override {
        const msm2::animgraph::Instance* in = o.hero_.currentOf(clip);
        if (!in) return false;
        *rate = in->rate;
        *time = in->duration * in->phase;
        return true;
    }
    // STAND-IN: the hero graph's other object (mgr +0x50) is absent.
    bool GraphHandle(uint32_t) override { return false; }
    bool GraphTime(float* t) override {  // 0x28cc750(graph, 0): the clip's time (STAND-IN: the playing impact clip's)
        const msm2::animgraph::Instance* in = o.hero_.currentOf(Get<uint32_t>(o.impact_->data(), 0x1170));
        if (!in) return false;
        *t = in->duration * in->phase;
        return true;
    }
    // STAND-IN: the participants stand at their anchors: the gate's offset, the sync points and the weight are 0, so the
    // range gate 0xaf9be0 passes (the ped's place comes from MeleeGuests' anchor, not from this component).
    bool SyncedA(Obj) override { return false; }
    bool SyncedB(Obj, uint32_t, uint32_t) override { return false; }
    uint32_t SyncedParticipant(Obj sm, uint32_t index) override { return Get<uint32_t>(sm, 0x344 * size_t(index) + 0x4c); }
    void SyncedPoint(Obj, uint32_t, float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
    void SyncedOffset(Obj, uint32_t, const float*, const float[3], float out[3]) override { out[0] = out[1] = out[2] = 0.0f; }
    float SyncedWeight(Obj, uint32_t) override { return 0.0f; }
    void SendAttackFailed(const uint8_t* event, uint32_t, uint32_t) override {
        ++o.attackFailed_;
        // the hero's listener of the event: the just-frame tracker 0xfac0a0 (FailedType +0x138, ActionHandleData +0x13c)
        msm2::justframe::AttackFailed(o.justFrame_.data(), Get<uint32_t>(event, 0x13c), Get<int32_t>(event, 0x138));
    }
    // The damage request: STAND-IN. MSM2's DamageRequest (constructor 0x39ec8b0, the melee damage component's fields 0xfb8d00,
    // the hit effect 0x3409b40, the properties 0x3425e70) reaches the target's health and hit reaction; the host has the
    // request's bytes only as far as the port writes them (zeros elsewhere) and delivers the move's packet for that ped
    // (SendRequest). The properties, the hit effect (particles, camera), the target's nudges and the damage defaults are not run.
    void NewRequest(uint8_t* req) override { std::memset(req, 0, msm2::animimpact::kRequestSize); }
    void SetProperty(uint8_t*, uint32_t, const void*, uint32_t) override {}
    void MoveDamage(Obj, uint8_t*, uint32_t, int32_t) override {}
    void HitEffect(uint32_t, const float[3], const float[3], const float[3], uint8_t*) override {}
    void SendRequest(uint8_t* req, int32_t code, int32_t impact, Obj target) override { o.requestSent(req, code, impact, target); }
    uint32_t JointHash(int32_t) override { return 0; }
    bool JointPosition(uint32_t, float[3]) override { return false; }  // STAND-IN: the hero's joints (the hit effect's place only)
    void Special1157e70(Obj, uint32_t) override {}
    bool TargetVf20A(Obj) override { return false; }
    bool TargetVf20B(Obj) override { return false; }
    bool TargetBehavior(Obj) override { return false; }
    void TargetImpact(Obj) override {}
};

// The just-frame tracker's reads: the input clock and the hero's button cache (0x1056720 / 0x1056290 on kMelee, kRoll and kJump), the move, the impact
// component and HeroMeleeConfig.JustFrameWindowTime. The real frame time is HostWam's (0xc10e6e8 / 0xc10e6a0 as one number).
struct HostWam::JustFrameEnv final : msm2::justframe::Env {
    HostWam& o;
    explicit JustFrameEnv(HostWam& o) : o(o) {}
    static constexpr uint32_t kId[msm2::justframe::kButtons] = {0x2221b6d3, 0x5f911068, 0xd69724b0};
    double Now() override { return o.inputNow_; }
    double FrameDt() override { return o.realDt_; }
    double TimeScale() override { return 1.0; }
    bool Pressed(int b) override { return msm2::input::ButtonPressed(o.hero_.buttons(), kId[b], 0.0f, true, true, o.inputNow_); }
    float SinceConsumed(int b) override { return msm2::input::ButtonHoldTime(o.hero_.buttons(), kId[b], o.inputNow_); }
    const uint8_t* Move(uint32_t h) override { return reinterpret_cast<const uint8_t*>(wam::MoveOf(*o.sys_, h)); }
    const uint8_t* ImpactComponent() override { return o.impact_ ? o.impact_->data() : nullptr; }
    float WindowTime() override { return Get<float>(o.meleeCfg_.data(), 0x6f4); }
};

// The hit effects' start of a move (0x103a570 after the anim camera's request): nothing unless one of the move's targets resolves. What 0x9d36c0 reads of the
// hero's current clip is taken here: its MeleeCameraTrackJointEvent, else its SyncedAnimImpactEvent (time, level). UseNamedEntry's Name is taken as the
// payload's value (no clip of Peter's sets it: not checked). dev/hitfx-2: 7 of 98 starts find a track event (Air_To_Ground_Attack's, 0.433 s before its
// impact at 0.5, ImpactLevel Heavy); Combo_Ender_Railing_v1's clip has one at 0 s without a payload, which is why its lens kick starts with the move.
void HostWam::hitFxStart(uint32_t move, const wam::WamMove& m) {
    bool target = false;
    for (int32_t i = 0; i < m.targetCount && i < 2; i++) target = target || actor(m.targets[i]) != nullptr;
    if (!target) return;
    HitFxOp op{HitFxOp::Kind::Start};
    op.move = move, op.def = m.def, op.selector = m.selector;
    const uint32_t h = hero_.currentAnim();
    if (!h) return;  // no clip record: 0x9d36c0 returns before it writes
    op.clipClass = op.in.clipName = hero_.animClass(h);
    op.in.clipId = h;
    const auto field = [](const std::vector<std::pair<uint32_t, uint32_t>>& ev, uint32_t name, uint32_t* out) {
        for (const auto& [n, v] : ev)
            if (n == name) return *out = v, true;
        return false;
    };
    constexpr uint32_t kTrackJointEvent = 0x9ea2ec8c;  // MeleeCameraTrackJointEvent
    const std::vector<float> track = hero_.animEvents(h, kTrackJointEvent);
    const std::vector<float> hit = hero_.animEvents(h, msm2::animimpact::kImpactEvent);
    uint32_t v = 0;
    if (!track.empty()) {
        const auto data = hero_.animEventData(h, kTrackJointEvent);
        op.in.trackEvent = true, op.in.eventTime = track[0];
        op.in.trackLevel = 1;  // the event's own defaults (vf10 0x20f4fd0): UseNamedEntry 0, no Name, ImpactLevel kImpact_Light; a payload names what differs
        if (!data.empty()) {
            op.in.useNamedEntry = field(data[0], 0x032d7e07, &v) && v != 0;                  // UseNamedEntry
            if (field(data[0], 0x6eb3beb6, &v)) op.in.trackName = v;                         // Name
            if (field(data[0], 0xb2dda91f, &v)) op.in.trackLevel = int32_t(ImpactLevelOf(v));  // ImpactLevel
        }
    } else if (!hit.empty()) {
        const auto data = hero_.animEventData(h, msm2::animimpact::kImpactEvent);
        // 0x3256dd0 is 0x28d7820 over the whole instance with one output: the clip's first impact event, in instance time (dev/hitfx-1: 61 of 75 starts
        // are the install clip's first SyncedAnimImpactEvent to 0.1 ms, tests/host/hit_effects_replay.cpp; no clip of the take has two).
        op.in.impactEvent = true, op.in.eventTime = hit.front();
        op.in.impactPayload = !data.empty();
        if (!data.empty() && field(data.front(), 0xb2dda91f, &v)) op.in.impactLevel = int32_t(ImpactLevelOf(v));
    }
    hitFx_.push_back(op);
}

// The impact component's vibration event 0xaf6f70 and camera shake 0xaf6870 for impact i (MSM2's hit confirmation 0xaf67c0 runs them before the sounds). The
// owner is the local hero (mgr +0x1189 bit 2). The vibration's flag (mgr +0x1188 bit 5, the manager's Init argument +0x19) is not set by the host's Init and is
// taken as set: MSM2 posts the event at every recorded hit (dev/claude_audio_combat). A CameraShakeOverride of the payload is not read (the host's payload image
// has no asset ids): such a shake is not spawned.
void HostWam::impactFx(uint32_t i) {
    const uint8_t* c = impact_->data();
    const uint8_t* payload = impactEnv_->ImpactData(i);
    const wam::WamMove* m = move(Get<uint32_t>(c, 0x1160));
    msm2::hitfx::Gate g;
    g.ownerLocalHero = g.owner = true;
    g.enabled = true;
    const msm2::hitfx::Vibration v = msm2::hitfx::ImpactVibration(g, payload, m ? m->def : nullptr);
    if (v.to != msm2::hitfx::Receiver::None) {
        HitFxOp op{HitFxOp::Kind::Vibration};
        op.level = v.level;
        hitFx_.push_back(op);
    }
    g.enabled = (c[0x1188] & 0x10) != 0;
    const msm2::hitfx::Shake s = msm2::hitfx::ImpactShake(g, payload);
    if (s.spawn && s.level != 0) {
        HitFxOp op{HitFxOp::Kind::Shake};
        op.level = s.level;
        hitFx_.push_back(op);
    }
}

// AnimImpactEventManager::ApplySounds 0xaf6ac0(c, i, victim): the impact data (the clip's i-th SyncedAnimImpactEvent)
// with NoSound plays nothing; else on the victim's sound source the switch Enemy_Impact_Intensity and the impact event,
// and the first sound of the component (+0x1189 bit 3, cleared by Init) sets Hero_Combo_Depth (hero_audio.cpp). The
// victim is the move's first target (+0x1154): MSM2's synced manager names the guest (the event's Participant), which
// the host's peds do not have.
void HostWam::impactSound(uint32_t i) {
    uint8_t* c = impact_->data();
    const uint32_t clip = Get<uint32_t>(c, 0x1170);
    const uint32_t h = hero_.probeAnim(clip);
    const auto events = hero_.animEventData(h, msm2::animimpact::kImpactEvent);
    hero_.releaseAnim(h);
    if (i >= events.size()) throw std::logic_error("HostWam: an impact without its SyncedAnimImpactEvent");
    const auto& data = events[i];
    for (const auto& [name, value] : data)
        if (name == 0x41c02dec && value != 0) return;  // NoSound
    const WorldPed* ped = pedInfo(actorOf(Get<uint32_t>(c, 0x1154)));
    if (!ped) throw std::logic_error("HostWam: a synced impact on the hero");
    const wam::WamMove* m = move(Get<uint32_t>(c, 0x1160));
    // IsDead is the target's state after the impact's own damage (the request 0xaf55e0 comes before the sounds). The host's damage of the move is the state's
    // release of the start packets (World::hitPed), which the world's snapshot of the ped shows a frame later: when the release and the impact fall on one
    // frame the snapshot still says alive. The move's packet for this ped kills it by DamageIncoming's rule (every hit under the one-hit rule).
    bool dead = ped->dead;
    for (const WamHit& h : moveHits_) dead = dead || (h.ped == ped->entity && (g_oneHit || ped->health - h.packet.amount <= kPedDeadHealth));
    // A finisher with several impacts kills at its last (Kill_v11: kick, then the killing kick; in dev/finb-2, -7, -9, -11 the first impact's sounds are the
    // plain kick's, Dmg_Med + HAP_Hero_melee_impact_kick + CHR_HERO_melee_impact_kick, and the killing set comes 2.6 s later): the earlier ones sound as hits.
    if (m && (m->selector & msm2::melee::kActiveFinisher) && i + 1 < events.size()) dead = false;
    ImpactSound s{ped->entity, {ped->m.r[3].x, ped->m.r[3].y, ped->m.r[3].z}, dead, data, !(c[0x1189] & 8), 0, m && (m->selector & msm2::melee::kActiveFinisher)};
    if (s.comboDepthSet) {
        s.comboDepth = m && m->def[0x1d8] == 0 ? float(Get<int32_t>(m->def, 0x1dc)) : 0.0f;
        c[0x1189] |= 8;
    }
    sendImpactSound(std::move(s));
}

// The impact component's damage request (0xaf55e0's send): a request the port built (+0x150 = 3, an attacker and a synced state
// type) is the move's hit on the target. STAND-IN: the packet delivered is the one the move's start sent that ped (the kill of
// the finisher: kKill | kForceReact); the ped's reaction and its death are the existing path's (MeleeGuests / HostEnemies at the
// impact), so requestHits() is the record of what MSM2 would have damaged, taken by tests and the log. An impact (>= 0) plays
// its sound (ApplySounds 0xaf6ac0, MSM2's hit confirmation 0xaf67c0).
void HostWam::requestSent(const uint8_t* req, int32_t code, int32_t impact, const uint8_t* target) {
    if (Get<uint32_t>(req, 0x150) != 3 || !target) return;
    const Actor* a = reinterpret_cast<const Actor*>(target);
    if (!a->ped) return;
    for (const WamHit& h : moveHits_)
        if (h.ped == a->ped) requestHits_.push_back({h.ped, h.packet, code, impact});
    if (impact < 0) return;
    // A synced guest answers in the frame of the fire, after its anim solve (the hero's pause is staged for the next frame's tick); any other target at the
    // next frame's start, before its solve (docs/re/hit-pause.md section 4).
    if (std::find(guests_.begin(), guests_.end(), a->ped) != guests_.end()) answer(uint32_t(impact), *a);
    else lateAnswers_.push_back({uint32_t(impact), pedHandle(a->ped)});
}

// The target's answer to impact i (MSM2's hit confirmation 0xaf67c0): the effects, the sounds, the hit pause.
void HostWam::answer(uint32_t impact, const Actor& target) {
    impactFx(impact);
    impactSound(impact);
    hitPause(impact, target);
}

namespace {
// The actor side of 0x342a450 is not hosted (the countdown and the remaining time are what the host reads).
struct PauseEnv : msm2::hitpause::Env {
    bool Disabled() override { return false; }
    bool ApplyNow() override { return true; }
    void ActorActivate() override {}
    void ActorDeactivate() override {}
    bool ActorActive() override { return true; }
    void FlagAnimController() override {}
    bool Shake(const float[3]) override { return false; }
    void ResetShake() override {}
    void Destroy() override {}
    void PostUpdate() override {}
};
}  // namespace

// The hit pause of impact i (0xaf64e0, docs/re/hit-pause.md): the impact payload's HitPauseDuration, else the move's (def +0x2bc, mgr +0x1174); the move's
// SkipHitPauseOnNonBots / NonTargets (def +0x2c0 / +0x2c1; every GTA ped is a bot here, the move's own damage copy is not read) gate it; the hero gets
// Apply(dur, vec 0, freeze 0) and the ped goes on the pending list for its share (take()). The take (dev/hitpause-1): the pause is applied when the target answers the hit:
// a synced guest's answer comes after the animation solve of the impact's frame (Combo_Wall_1/2, Combo_Ground_3 with its React_ guests: staged to the next frame's start),
// any other target's before it (the Combo_Ground_1 punches; the second target of 4046).
void HostWam::hitPause(uint32_t impact, const Actor& target) {
    using namespace msm2::hitpause;
    const uint8_t* c = impact_->data();
    const wam::WamMove* m = wam::MoveOf(*sys_, Get<uint32_t>(c, 0x1160));
    const uint8_t* d = impactEnv_->ImpactData(impact);
    const float payload = d ? Get<float>(d, 0x38) : 0.0f;
    ImpactInput in;
    in.payload = d ? &payload : nullptr;
    in.managerDuration = Get<float>(c, 0x1174);
    in.hasTarget = true;
    in.hasDamageProps = m != nullptr;
    if (m) in.skipNonBots = m->def[0x2c0] != 0, in.skipNonTargets = m->def[0x2c1] != 0;
    in.targetIsBot = true;  // every GTA ped is a bot here
    in.targetInTargets = actorOf(Get<uint32_t>(c, 0x1154)) == reinterpret_cast<uint64_t>(&target);
    in.targetHandle = pedHandle(target.ped);
    in.stamp = pauseStamp_;
    PauseEnv env;
    const bool guest = std::find(guests_.begin(), guests_.end(), target.ped) != guests_.end();
    ImpactPause(in, pausePending_, guest ? stagedPause_ : heroPause_, env);
}

// 0xaf6010 for a hit ped whose reaction starts: the hero's remaining pause (a staged one counts as applied), once, for a ped on the pending list. STAND-IN: no
// HeroTargetHitPauseModifier (the component of the bot type's config is not hosted), so the share is the hero's remaining time.
float HostWam::Share::take(int ped) {
    using namespace msm2::hitpause;
    float remaining = o.heroPause_.alive ? o.heroPause_.remaining : 0.0f;
    if (o.stagedPause_.alive && o.stagedPause_.remaining > remaining) remaining = o.stagedPause_.remaining;
    Component target;
    PauseEnv env;
    return TargetShare(o.pausePending_, o.pedHandle(ped), remaining, nullptr, &target, env) ? target.remaining : 0.0f;
}

void HostWam::impactWindow() {
    if (impact_) impact_->Kind(true, *impactEnv_);
}
bool HostWam::impact(st::MeleeImpact* out) {
    if (!impact_) return false;
    const uint8_t* c = impact_->data();
    out->f1164 = Get<int32_t>(c, 0x1164);
    out->f1150 = Get<uint32_t>(c, 0x1150);
    out->f1078 = Get<float>(c, 0x1078);
    out->f1178 = Get<float>(c, 0x1178);
    return true;
}

bool HostWam::isA(const void* object, uint32_t typeHash) const {
    if (!object) throw std::logic_error("HostWam: IsA on no object (MSM2 calls vf+0x40 on it)");
    auto it = typeInfo_.find(object);
    if (it == typeInfo_.end()) throw std::logic_error("HostWam: IsA on an object outside the graph's defs");
    const uint8_t* info = it->second;
    if (Get<uint32_t>(info, 8) == typeHash) return true;
    const uint32_t n = Get<uint32_t>(info, 0xc);
    for (uint32_t i = 0; i < n; ++i)
        if (Get<uint32_t>(info, 0x10 + 4 * size_t(i)) == typeHash) return true;
    return false;
}

uint32_t HostWam::typeOf(const void* object) const {
    auto it = typeInfo_.find(object);
    if (it == typeInfo_.end()) throw std::logic_error("HostWam: the type of an object outside the graph's defs");
    return Get<uint32_t>(it->second, 8);
}

// ---- the picker's engine ---------------------------------------------------------------------------------------

struct HostWam::Engine final : wam::WamPickerEngine {
    HostWam& o;
    explicit Engine(HostWam& w) : o(w) {}
    uint32_t cfgHandle = 0;  // the instance AnimConfigBegin named

    // World (the graph's nodes and the picker).
    uint64_t ActorOf(uint32_t h) override { return o.actorOf(h); }
    uint32_t HandleOf(uint64_t a) override {
        if (!a) throw std::logic_error("HostWam: the handle of no actor");
        return reinterpret_cast<const Actor*>(a)->handle;
    }
    bool ActorPosition(uint64_t a, float out[3]) override {  // 0x378800: the transform's +0x30
        const Vec3 p = xyz(reinterpret_cast<const Actor*>(a)->transform.m.r[3]);
        out[0] = p.x;
        out[1] = p.y;
        out[2] = p.z;
        return true;
    }
    const uint8_t* Move(uint32_t h) override { return reinterpret_cast<const uint8_t*>(wam::MoveOf(*o.sys_, h)); }
    bool TargetNearGround(uint64_t a, float x) override;
    int32_t CharacterKind() override { return kCharacterKind; }
    // The hero's inventory: Peter's peter_tower save (msm2/wam_user.h kPeterTowerSkills: the graph's four upgrades).
    bool HasItem(int64_t item) override {
        for (uint64_t s : wu::kPeterTowerSkills)
            if (uint64_t(item) == s) return true;
        return false;
    }

    // A ped has no MSM2 anim graph (no driver); the hero's graph drivers are not hosted yet.
    bool DriverExists(uint64_t a, uint32_t) override {
        if (!reinterpret_cast<const Actor*>(a)->ped) throw std::logic_error("HostWam: the hero's anim graph drivers (0x3258070)");
        return false;
    }
    msm2::finisher::TrackerEnv* FinisherEnv() override { return o.fin_.get(); }
    wam::WamSystem& System() override { return *o.sys_; }
    msm2::input::ButtonCache& Buttons() override { return o.hero_.buttons(); }
    float StickAmount() override { return o.hero_.stickAmount(); }
    Vec3 StickDirection() override { return o.hero_.stickDirection(); }
    // 0xf31670(actor, dir, amount, 1, 0.7, 0, 0): HeroTraversalTracker left both in every call of dev/wampick-2 and
    // -tgt2 (its assist needs traversal targets; the host's tracker has none).
    void StickAdjust(Vec3*, float*) override {}
    float InputWindow() override { return o.hero_.inputWindow(); }
    float AnimTime() override { return o.hero_.animTime(); }
    // 0x381260(0x14ac3d400, input): the debug inputs 9 / 10 of slots 7 / 8 are unbound (0 in every call).
    uint32_t InputAction(uint32_t) override { return 0; }
    bool AbilityLocked(uint32_t lock) override { return o.hero_.abilityLocked(lock); }
    const uint8_t* HeroMatrix() override { return reinterpret_cast<const uint8_t*>(o.actors_[0]->xf); }
    uint32_t HeroHandle() override { return kHeroHandle; }
    Vec3 HeroPosition() override { return xyz(o.actors_[0]->transform.m.r[3]); }
    uint8_t TraversalMode() override { return o.hero_.combatState(); }
    // 0x10a1170([cache+0x240]): no component answered in dev/wampick-2 / -tgt2.
    const Vec3* HeroMotion() override { return nullptr; }
    // HeroStateZipToPointLaunch: absent in every lookup of dev/wampick-2 / -tgt2.
    bool HeroZipLaunching() override { return false; }
    uint32_t HeroCacheHandle() override { return kCacheHandle; }
    const uint8_t* HeroComponentAe905c0() override { return o.impactComponent(); }
    double ActorClock() override { return o.now_; }  // 0x28a5340: the hero's clock (the host clock)
    float ComboResetTime() override { return Get<float>(o.meleeCfg_.data(), 0x710); }
    uint32_t Random() override { return st::Xorshift128(o.hero_.rng()); }
    uint8_t* LockComponent() override { return nullptr; }  // picker +0x5c: does not resolve
    void LockComponentUpdate(uint8_t*) override { throw std::logic_error("HostWam: 0xfab2f0 without its component"); }
    msm2::hunter::Hunter* SwingHunter() override { return &o.hero_.hunter(); }
    msm2::hunter::HunterEngine& HunterEngine() override { return o.hero_.hunterEngine(); }
    bool SwingAttachPoint(const Vec3& from) override { return o.hero_.swingAttachPoint(from); }

    // Target side.
    void TargetPickerUpdate() override {  // 0xfb7c80
        wt::UpdateStick(*o.tpick_, o.hero_.stickAmount(), o.hero_.stickDirection());
    }
    // 0xfada70: its HeroFreeRunTargeting answer (0x10a42c0 / 0x10a42a0) feeds the host's vaults nothing.
    void TargetPickerPost() override;
    uint8_t* TargetPickerComponent() override { return o.finder_.data(); }
    uint32_t* TargetPick(st::WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5, uint8_t* o6,
                         uint64_t* o7, uint64_t a8) override;
    void TargetContext(st::WamPicker* p, uint8_t* tctx, const uint8_t* block) override;
    void TargetList1(uint8_t* list, uint32_t id) override { targetList(list, id, wt::TargetList1); }
    void TargetList2(uint8_t* list, uint32_t id) override { targetList(list, id, wt::TargetList2); }
    void TargetList3(uint8_t* list, uint32_t id) override { targetList(list, id, wt::TargetList3); }
    void targetList(uint8_t* list, uint32_t id, bool (*f)(const wt::Picker&, uint32_t, wt::TargetList&, wt::World&));
    uint64_t TargetGraph(const uint8_t*) override { return 0; }  // 0xfddd50: a hunter's prius +0x14 is 0
    bool HasTargetRecords() override { return true; }            // [cache+0x210]: present at every query
    // STAND-IN for the target record's two floats (+0x190: the anim variety's time since this target last saw its variety
    // class; dev/wamtgt takes show (5.377, 5.825) and (1e30, 5.374)): the host keeps no variety history per target, so
    // every target answers "never", 1e30, which no variety's limit excludes (0xfdb4d0's cooldown test).
    const float* TargetRecord190(uint32_t) override {
        static const float kNever[2] = {1e30f, 1e30f};
        return kNever;
    }
    // 0xfb8d00's packet to the target's HitReactGame 0x69a3d0: the hunters accepted it in every call of
    // dev/enemyreact-12 (accept1.spec: 7 of 7, their reaction behavior's vf26).
    bool TargetReachable(uint32_t, uint64_t) override { return true; }
    bool MoveTargetCallback(const wam::WamMove&, uint8_t*) override { notHosted("a move's target callback"); }

    // User side.
    void UserContext(st::WamPicker* p, uint8_t* ctx, const uint8_t* block) override;
    bool UserState(uint32_t mask) override { return wu::HasFlags(o.user_, mask); }
    bool UserFba430() override;
    bool UserFba480() override;
    uint64_t UserGraph() override { return 0; }  // 0xfb9cb0: 0 in every call (no user graph)
    bool UserKillingBlow(uint32_t move, uint64_t target) override;
    void ComboTagsAdd(const uint64_t* tags) override { addTags(o.tags_, *tags); }
    void ComboTagsRemove(const uint64_t* tags) override { removeTags(o.tags_, *tags); }
    void TargetComboTagsAdd(uint64_t a, const uint64_t* tags) override { addTags(pedTags(a), *tags); }
    void TargetComboTagsRemove(uint64_t a, const uint64_t* tags) override { removeTags(pedTags(a), *tags); }
    // 0xfc30f0 / 0xfc37c0: each set bit through 0xfc2f60 / 0xfc36d0.
    static void addTags(wu::ComboTagTracker& t, uint64_t m) {
        for (uint32_t i = 0; i < 64; ++i)
            if (m >> i & 1) wu::AddTag(t, i);
    }
    static void removeTags(wu::ComboTagTracker& t, uint64_t m) {
        for (uint32_t i = 0; i < 64; ++i)
            if (m >> i & 1) wu::RemoveTag(t, i);
    }
    wu::ComboTagTracker& pedTags(uint64_t a) {
        const Actor& x = *reinterpret_cast<const Actor*>(a);
        if (!x.ped) throw std::logic_error("HostWam: target combo tags on the hero");
        return o.pedTags_.at(x.ped);
    }

    uint64_t GraphManager() override { return kGraphManager; }
    uint32_t GraphInstanceHandle(const wam::Instance&) override { return kGraphInstance; }
    wam::Instance* GraphInstance(uint64_t id) override {
        if (id != kPeterGraph) throw std::logic_error("HostWam: a graph other than Peter's");
        return o.inst_.get();
    }
    bool Comp60HasGraph(uint32_t) override { return false; }  // picker +0x60: does not resolve
    uint64_t Comp60Graph() override { throw std::logic_error("HostWam: picker +0x60 does not resolve"); }

    const uint8_t* WamTargetOf(uint64_t a) override {
        const Actor& x = *reinterpret_cast<const Actor*>(a);
        return x.ped ? x.wamTarget : nullptr;
    }
    const uint8_t* MoverOf(uint64_t a) override {
        const Actor& x = *reinterpret_cast<const Actor*>(a);
        return x.ped ? x.mover : o.hero_.mover();
    }
    const uint8_t* MatrixOf(uint64_t a) override {
        return reinterpret_cast<const uint8_t*>(reinterpret_cast<const Actor*>(a)->xf);
    }
    // 0x3258070(target, react class, 1): the target's anim component has a driver for the class. OURS: the bot host can play the class (HostWam::setGuestPlayable); without
    // one (the tests that run no bot host) every class does.
    bool DriverCheck(uint64_t, uint32_t cls) override { return !o.guestPlayable_ || o.guestPlayable_(cls); }
    // The anim variety filters (WamPickerEngine's hero checks; moves.cpp 0xfdb4d0): STAND-INS, no take reached them (the X
    // combos' varieties name none): the option byte of 0x1613060 off, Peter's HeroCharacterManager present and its
    // character type 1 (UserHost::CharacterType), no web-character flag (0x10699a0), no equipped gadget (0x10ede10: Phase 1
    // has no gadget kit) and none of the [cache+0x70] component's abilities.
    bool Setting6c2978() override { return false; }
    int32_t Web1069210() override { return 1; }
    bool Web10699a0() override { return false; }
    bool HasWeb78() override { return true; }
    bool Web10ede10(uint32_t) override { return false; }
    bool HasEf70() override { return false; }
    bool Ef6830() override { return false; }
    bool Ef6860() override { return false; }

    uint32_t CurrentAnim() override { return o.hero_.currentAnim(); }
    uint32_t AcquireAnim(uint32_t cls) override { return o.hero_.probeAnim(cls); }
    void ReleaseAnim(uint32_t h) override { o.hero_.releaseAnim(h); }
    // 0x28b6720: the instance's registry entry; the host gives the instance handle as the entry (0 none).
    uint64_t AnimAsset(uint32_t h) override { return h; }
    float AnimLength(uint64_t asset) override { return o.hero_.animDuration(uint32_t(asset)); }
    void AnimConfigBegin(uint64_t asset) override { cfgHandle = uint32_t(asset); }
    float AnimConfigFloat(uint32_t hash) override { return o.hero_.animEvent(cfgHandle, hash); }
    float AnimConfigRange(uint64_t asset, uint32_t hash) override { return o.hero_.animEvent(uint32_t(asset), hash); }
    // 0x3b5da0 / 0x3b5ec0 go to the actor's AnimRateWindowController 0xad68900 (rateWindowStep takes the request); 0x3b5ec0's sections come from the clip's
    // DebugAnimRateWindow events, which no combat clip of the hero has: a request without sections.
    void AnimRequest(const uint8_t* request) override {
        std::memcpy(o.rateRequest_.data(), request, o.rateRequest_.size());
        o.rateRequested_ = true;
    }
    void AnimPlay(uint32_t anim) override {
        o.rateRequest_.fill(0);
        std::memcpy(o.rateRequest_.data(), &anim, 4);
        o.rateRequested_ = true;
    }
    float AnimParam(uint64_t, uint32_t hash) override { return o.hero_.animParam(hash); }
};

// ---- the target picker's world: the hero and the peds ---------------------------------------------------------

struct HostWam::TargetWorld final : wt::World, wt::ContextWorld {
    HostWam& o;
    explicit TargetWorld(HostWam& w) : o(w) {}
    static const Actor& actor(wt::Actor a) { return *reinterpret_cast<const Actor*>(a); }

    wt::Actor Hero() override { return reinterpret_cast<wt::Actor>(o.actors_[0].get()); }
    const wt::Transform* TransformOf(wt::Actor a) override { return actor(a).xf; }
    uint32_t HandleOf(wt::Actor a) override { return actor(a).handle; }
    wt::Actor ActorOf(uint32_t h) override { return o.actorOf(h); }
    // HeroEnemyHalo 0x347f8b0: halo A (heroes and bots with the line of sight test, needC) holds the peds the world
    // gave with a clear line from the hero, nearest first; halo B (melee and throw targets) none.
    uint32_t Halo(int halo, float radius, bool, bool, wt::HaloHit* out, uint32_t max) override {
        if (halo != 0) return 0;
        uint32_t n = 0;
        const Vec3 h = xyz(o.actors_[0]->transform.m.r[3]);
        for (size_t i = 1; i < o.actors_.size() && n < max; ++i) {
            const Actor& a = *o.actors_[i];
            if (!a.info.visible) continue;
            const Vec3 p = xyz(a.transform.m.r[3]);
            const float d = std::sqrt((p.x - h.x) * (p.x - h.x) + (p.y - h.y) * (p.y - h.y) + (p.z - h.z) * (p.z - h.z));
            if (!(d <= radius)) continue;
            out[n++] = {reinterpret_cast<wt::Actor>(&a), d, 1, 0};
        }
        return n;
    }
    void Info(wt::Actor a, wt::TargetInfo* t) override {
        const Actor& x = actor(a);
        *t = {};
        if (!x.ped) throw std::logic_error("HostWam: target info of the hero");
        t->hasWamTarget = true;
        t->wamTarget = reinterpret_cast<uint64_t>(x.wamTarget);
        t->wamFlags = Get<uint32_t>(x.wamTarget, 0x108) | Get<uint32_t>(x.wamTarget, 0x10c);
        t->nearGroundHeight = -1.0f;
        t->subLocations = 0;
        t->graph = 0;
        t->hasGroundProvider = false;
        t->hasWtMover = true;
        t->wtMoverHeight = Get<float>(x.mover, 0x6e0);
        t->hasTargetData = true;
        t->targetTypes = kPedTargetTypes;
        t->targetable = 1;
        t->hasHealth = true;
        t->dead = x.info.dead;
        t->healthFlags = 0;
        t->hasMover = true;
        t->moverGround = Get<float>(x.mover, 0x6dc);
        t->moverHeight = Get<float>(x.mover, 0x6e0);
        t->hasMoverManager = true;
        // The ped's WAMFinisherStateTracker is HostFinisher's. No BotStateKnockUpCommunicator or hover on a ped (MSM2's
        // bot states); the WAMTarget image's bias blocks are zero.
        t->hasFinisherTracker = true;
    }
    bool Visible(wt::Actor) override { throw std::logic_error("HostWam: the awareness test without the hero's awareness"); }
    bool HeroAwareness() override { return false; }  // picker +0x58's AwarenessTargetability never resolved (289/289)
    bool GroundProvider(wt::Actor, float) override { throw std::logic_error("HostWam: a ped has no ground provider"); }
    Vec3 SubLocation(wt::Actor, uint32_t) override { throw std::logic_error("HostWam: a ped has no sub-locations"); }
    float Velocity(wt::Actor a, Vec3* dir) override {
        const Vec3 v = actor(a).info.velocity;
        const float s = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        *dir = s > 0.0f ? Vec3{v.x / s, v.y / s, v.z / s} : xyz(actor(a).transform.m.r[2]);
        return s;
    }
    float BoundsCenterY(wt::Actor a) override {
        const Actor& x = actor(a);
        return x.transform.m.r[3].y + (x.info.ragdoll && !x.info.inAir ? kPedBoundsDown : kPedBoundsStanding);
    }
    bool SuggestedTarget(uint32_t*) override { return false; }  // 0xf271a0: false in every call (78/78)
    uint32_t MeleeTarget() override { return o.mgr_.comboTarget; }  // HeroMeleeManager +0x138
    Vec3 MoveDirection() override { notHosted("HeroMoverManager vf 0xb8"); }
    void TraversalAdjust(Vec3*) override {}  // 0xf31670: unchanged (as the picker's StickAdjust)
    // HeroFreeRunTargeting's target (0x10a1170): none (the picker's HeroMotion answered none in every recorded call).
    bool FreeRunTarget(uint32_t*) override { return false; }
    bool HasUser() override { return true; }
    uint32_t FinisherLevel() override;  // after UserHost
    bool UserFba4d0() override {
        const uint8_t* u = reinterpret_cast<const uint8_t*>(&o.user_);
        return (u[0x16d] & 1) && u[0xb8];
    }
    bool FinisherAllowed(wt::Actor a, uint32_t level) override { return o.fin_->canFinish(a, level); }
    // HeroRangedTargetProcessor 0x10ddb10: the occlusion amount of the target (HostRangedTarget); 0 for a handle it does not track, and without a ranged target.
    float RangedValue(uint32_t h) override { return o.ranged_ ? o.ranged_->value(h) : 0.0f; }
    uint32_t AttackPickerTarget() override { return Get<uint32_t>(reinterpret_cast<const uint8_t*>(o.picker_.get()), 0x64); }
    bool MeleeManagerHas(uint32_t h) override {
        const uint8_t* m = reinterpret_cast<const uint8_t*>(&o.mgr_);
        const int32_t n = Get<int32_t>(m, 0xfc);
        for (int32_t i = 0; i < n; ++i)
            if (Get<uint32_t>(m, 0x7c + 4 * size_t(i)) == h) return true;
        return false;
    }
    // STAND-IN for HeroNavPositionTracker [cache+0x2f0]: MSM2 keeps the hero's last positions on its navmesh; GTA's
    // world has no MSM2 navmesh, so the host's tracker has no valid point and the ground reach test 0xfb7f70 fails
    // (it only matters for a target outside the range's height band).
    bool NavPointAt(uint32_t, wt::NavPoint*) override { return false; }
    bool NavPosition(uint32_t, Vec3*) override { throw std::logic_error("HostWam: a nav point position"); }
    bool NavRay(const wt::NavPoint&, const Vec3&, const Vec3&, Vec3*) override {
        throw std::logic_error("HostWam: a navmesh ray");
    }
    // HeroRangedTargetProcessor's targets: the aim manager's pick of the type (0x10481a0) and the candidates with a clear line (0x10dd760); without a ranged target none /
    // the peds the halo sees.
    wt::Actor CollTarget(uint32_t type) override {
        const uint32_t h = o.ranged_ ? o.ranged_->collTarget(type) : 0;
        return h ? o.actorOf(h) : 0;
    }
    uint32_t RangedTargets(uint32_t* out, uint32_t max) override {
        if (o.ranged_) return o.ranged_->visibleTargets(out, max);
        uint32_t n = 0;
        for (size_t i = 1; i < o.actors_.size() && n < max; ++i)
            if (o.actors_[i]->info.visible) out[n++] = o.actors_[i]->handle;
        return n;
    }

    // ContextWorld.
    Vec3 HeroPosition() override { return xyz(o.actors_[0]->transform.m.r[3]); }
    // WAMCollisionFinder 0xfbe970(finder, handle): the record's location type (+0xa0). The finder's own update (the
    // collision search that sets it) is not ported: a record keeps the 0 the picker's 0xfbec00 gives it.
    bool Location(uint32_t handle, int32_t* type) override {
        for (uint32_t i = 0; i < 8; ++i) {
            const uint8_t* r = o.finder_.data() + 0x50 + 0x1b0 * i;
            if (Get<uint32_t>(r, 0) == handle) {
                *type = Get<int32_t>(r, 0xa0);
                return true;
            }
        }
        return false;
    }
    uint32_t OwnHandle() override { return kHeroHandle; }
    bool UseOwnLocation() override { return o.picker_->flags & 0x20; }
    bool HitReact(wt::Actor a) override { return actor(a).ped != 0; }  // a ped has a HitReactGame (25/25 true)
    bool ComboTags(wt::Actor a, uint64_t* tags) override {
        const Actor& x = actor(a);
        if (!x.ped) return false;
        *tags = wu::Tags(o.pedTags_.at(x.ped));
        return true;
    }
    // 0xfc9d90(picker) and the current move (0xfbe2c0(picker +0x6c)): the handle among its targets, its +0xc0 tags.
    bool MoveTags(uint32_t handle, uint64_t* tags) override {
        if (!wam::ComboWindow(*o.picker_, *o.engine_)) return false;
        const wam::WamMove* m = wam::MoveOf(*o.sys_, o.picker_->lastMove);
        if (!m) return false;
        for (int32_t i = 0; i < m->targetCount && i < 2; ++i)
            if (m->targets[i] == handle) {
                *tags = m->targetCombo;
                return true;
            }
        return false;
    }
    // The collider slot of the handle (0x10d2f20(collider, handle, -1)): its clear-line bytes; no slot (or no ranged target): the context's ranged state stays 0.
    bool Ranged(uint32_t h, uint8_t b[4]) override { return o.ranged_ && o.ranged_->record(h, b); }
    int Stairs(wt::Actor) override { return -1; }  // no VolumeHunter on the peds
};

bool HostWam::Engine::TargetNearGround(uint64_t a, float x) {
    wt::TargetInfo t{};
    o.targets_->Info(a, &t);
    return wt::NearGround(a, t, x, *o.targets_);
}

uint32_t* HostWam::Engine::TargetPick(st::WamPicker* p, uint32_t* out, const uint8_t* dir, uint32_t* o4, uint8_t* o5,
                                      uint8_t* o6, uint64_t* o7, uint64_t a8) {
    // 0xfc8320(amp, &handle, &dir, &id, &flags, q, &point, override): dir is q +0x04.
    if (dir != o6 + 4) throw std::logic_error("HostWam: 0xfc8320's direction is not its query's +0x04");
    wt::AttackPickerView v{};
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(p);
    v.lockHandle = Get<uint32_t>(pb, 0x64);
    v.locks = reinterpret_cast<const wt::LockEntry*>(pb + 0x78c);
    v.lockCount = Get<int32_t>(pb, 0x798);
    v.userFlags = o.user_.flags;
    v.userLocks = o.user_.lock;
    v.userLockCount = o.user_.lockCount;
    v.userLockId = o.user_.lockHandle;
    wt::Query q{};
    q.dir = Get<Vec3>(o6, 0x04);
    q.kind = Get<int32_t>(o6, 0x14);
    q.type = Get<int32_t>(o6, 0x20);
    q.flags = Get<uint32_t>(o6, 0x2c);
    const wt::PickResult r = wt::TargetPick(v, *o.tpick_, q, a8, o.meleeConfig_, *o.targets_);
    *out = r.handle;
    {
        wt::HaloHit hits[32];
        o.pickLog_.halo = o.targets_->Halo(0, 16.0f, false, false, hits, 32);
    }
    ++o.pickLog_.calls;
    o.pickLog_.type = q.type;
    o.pickLog_.kind = q.kind;
    o.pickLog_.handle = r.handle;
    std::memcpy(o6 + 4, &r.dir, sizeof r.dir);
    if (o4) *o4 = r.resultId;
    if (o5) *o5 = r.flags;
    if (o7 && r.hasPoint) std::memcpy(o7, &r.point, sizeof r.point);
    return out;
}

// ---- the HeroWAMUser's host (docs/re/wam-user.md "Recorded host answers") ---------------------------------------

struct HostWam::UserHost final : wu::WamUserHost {
    HostWam& o;
    explicit UserHost(HostWam& w) : o(w) {}
    const uint8_t* mv() { return o.hero_.mover(); }

    float MoverHeight() override { return Get<float>(mv(), 0x6e0); }
    float MoverContactTime() override { return Get<float>(mv(), 0x6dc); }
    Vec3 MoverVelocity() override { return o.hero_.moverVelocity(); }
    float MoverDt() override { return Get<float>(mv(), 0x450); }
    Vec3 MoverMove() override { return Get<Vec3>(mv(), 0x2bc); }
    Vec3 MoverUp() override { return Get<Vec3>(mv(), 0x2ec); }
    bool TrackerSprint() override { return o.hero_.trackerSprint(); }
    // HeroHealth: present; vf0 false and 0xee6050 0 in every frame of the fights, Peter hit or not.
    bool HasHealth() override { return true; }
    bool HealthVf0() override { return false; }
    float HealthEe6050() override { return 0.0f; }
    bool HasTransform() override { return true; }
    Vec3 TransformForward() override { return xyz(o.actors_[0]->transform.m.r[2]); }
    float TransformScale() override { return 1.0f; }
    uint32_t WamVolume() override { return 0; }  // 0xfda370: 0 everywhere (tower and motorpool)
    int CombatState() override { return o.hero_.combatState(); }
    uint32_t ComboMode() override { return 1; }  // global 0x99c9b50
    int FinisherStorageBase() override { throw std::logic_error("HostWam: 0x106d3f0 (combo mode 0 only)"); }
    bool HasExtraFinisherStoragePerk() override { return false; }  // no config grants it
    wu::SpiderAssault& Assault() override { return reinterpret_cast<wu::SpiderAssault&>(o.fin_->focus()); }  // the manager's image
    bool HasItem(uint64_t id) override {
        for (uint64_t s : wu::kPeterTowerSkills)
            if (s == id) return true;
        return false;
    }
    int CharacterType() override { return 1; }
    uint8_t CharacterFlags15d() override { return 0x08; }
    int GameMode() override { return 0; }
    bool SuitPowerBit() override { return false; }
    bool CharacterCheck10688b0() override { return false; }
    bool AbilityLocked(uint32_t index) override { return o.hero_.abilityLocked(index); }
    // The finisher side of a move start (0xfba4f0 runs for kActiveFinisher moves) and the lock-on update.
    bool TargetExists(uint32_t t) override { return o.actorOf(t) != 0; }
    bool TargetFinisherLevel(uint32_t t, uint32_t* level) override { return o.fin_->level(o.actorOf(t), level); }
    bool TargetFinisherLocked(uint32_t t) override { return o.fin_->locked(o.actorOf(t)); }
    // STAND-IN: the WAMTarget's marker height (0xfdd7f0, the prompt's effect): the value MSM2 gives an actor without one.
    float TargetMarkerHeight(uint32_t) override { return 2.0f; }
    // The messages a finisher posts (0xfba4f0 / 0xfba930 / 0xfbbe70, wamuser::MoveStarted / FinisherHit / LockUpdate): MSM2's audio answers them through
    // Conduits, which the host runs (HeroAudio): 0xa8b23d43 / 0xe1f35ae4 to the target (enm_aud_shared: CHR_ENM_IsFinisherTarget_On / _Off on the ped's
    // object, the byte b at +0x138), 0x259ccc86 / 0xfbcbf4a2 to the hero with the target's handle at +0x138 (hero_aud_shared: Finisher_Start with the
    // FINISHER_STATE state FINISHER_ON / Finisher_Stop with RETURN), 0xf1d2f487 / 0x2f70cc77 (the lock-on: HAP_UI_FinisherAvailibility). Their other
    // listeners (the target's finisher reaction: the ped's is GTA's; HUD; stats) are not on the host.
    void PostTargetFinisher(uint32_t t, uint8_t b) override { o.sendFinisherVictim(t, 0xa8b23d43, b); }
    void PostSelfTarget(uint32_t t) override { std::memcpy(sendActorEvent(0x259ccc86) + 0x138, &t, 4); }
    void PostSelf(uint32_t hash) override { sendActorEvent(hash); }
    void PostFinisherHitSelf(uint32_t t) override { std::memcpy(sendActorEvent(0xfbcbf4a2) + 0x138, &t, 4); }
    void PostFinisherHitTarget(uint32_t t) override { o.sendFinisherVictim(t, 0xe1f35ae4, 0); }
    // STAND-IN: the actor event 0x338b410(hero, 0xab, 0) (a combat stat / audio event): no consumer on the host.
    void ActorEvent(uint32_t) override {}
    bool FirstAttackHook() override { return true; }  // [cache+0x150] present: 0xf10c30 runs and answers true
    void ComboEffect(int) override {}  // 0xa96b90: the combo's screen effect (no consumer on the host)
    void SpendFocus(float amount) override { o.fin_->spend(amount); }  // 0x10f1ed0(manager, amount, 10, "Used Finisher")
    void HudLock(bool) override {}     // the lock-on HUD (no HUD on the host)
    bool HasChainFinisherPerk() override { return false; }
    bool CombatCameraHold() override { notHosted("CombatCameraManager 0x103a550"); }
    float ComboDecayScale() override { return 1.0f; }  // global 0x9f97430: the time scale (no slow motion hosted)
    bool HasLockGate() override { return true; }
    // 0x1049190([cache+0x128], id): the state driver's record id bit 1 (dev/wamuser takes: 3 true on 248 fight
    // frames, 10 never). The host has no MSM2 driver records: false, so out of combo the gate passes and a lock query
    // (LockQuery, not hosted) throws.
    bool LockGate(int) override { return false; }
    uint32_t TmFrame() override { return o.hero_.tmFrame(); }
    void PickerMoveEnd() override { wam::PickerMoveEnd(*o.picker_, *o.engine_); }
    // 0xfbda90: the hero (the damage type +0x38 1, [cache+0x1d8] IronArms, is not hosted); the hero's
    // AnimDamageHandlerGame 0xad684b0 is not hosted (the host delivers the hit from the states' damage events).
    void MoveDamageSourceEnd(uint32_t move) override {
        const wam::WamMove* m = wam::MoveOf(*o.sys_, move);
        if (!m) return;
        if (reinterpret_cast<const uint8_t*>(m)[0x1b8] & 4) notHosted("a move with its own defs (+0x1b8 bit 2)");
        if (Get<int32_t>(m->def, 0x268 + 0x38) == 1) notHosted("an IronArms damage source (0xfbda90)");
    }
    bool FirstAttackHookEnd() override { return true; }  // 0xf10b70([cache+0x150], 0.0, 0): the hook's consumer is not hosted
    // 0xfc5590(&q) and 0xfc7740([cache+0x208], &q, 0, 0, 0, 0x2c4, 0): the finisher prompt's target list.
    bool LockQuery(LockResult* r) override {
        st::WamAttack q;
        std::memset(&q, 0, sizeof q);
        q.start = -1.0f;
        q.f08 = 0xe819c15e;
        auto& wq = reinterpret_cast<wam::WamQuery&>(q);
        const bool ok = wam::PickerQuery(*o.picker_, wq, 0, 0, 0, 0x2c4, nullptr, *o.engine_);
        r->targets[0] = wq.targets[0];
        r->targets[1] = wq.targets[1];
        r->count = wq.targetCount;
        r->handle = wq.aim;
        const wam::WamMove* m = wam::MoveOf(*o.sys_, wq.move);
        const uint8_t* mb = reinterpret_cast<const uint8_t*>(m);
        r->special = m && ((mb[0x1b8] & 4) ? mb[0x194] != 0 : m->def[0x2c4] != 0);
        return ok;
    }
    bool MarkerRule() override { return true; }  // byte 0x99c9b74
    // STAND-IN: the lock markers (0xdf59d0 / 0xdf7820: a prompt effect on the target); no effect on the host.
    uint32_t SpawnMarker(uint32_t, float) override { return ++o.markerSerial_; }
    void StopEffect(uint32_t) override {}
};

uint32_t HostWam::TargetWorld::FinisherLevel() { return wu::ComboCount(o.user_, *o.userHost_); }

void HostWam::Engine::targetList(uint8_t* list, uint32_t id,
                                 bool (*f)(const wt::Picker&, uint32_t, wt::TargetList&, wt::World&)) {
    wt::TargetList l;
    std::memcpy(&l, list, sizeof l);
    f(*o.tpick_, id, l, *o.targets_);
    std::memcpy(list, &l, sizeof l);
}

// 0xfc9460(picker, ctx, block): the user part of the WAM context.
void HostWam::Engine::UserContext(st::WamPicker* p, uint8_t* ctx, const uint8_t* block) {
    const uint8_t* pb = reinterpret_cast<const uint8_t*>(p);
    Put<uint64_t>(ctx, 0x00, reinterpret_cast<uint64_t>(o.actors_[0].get()));
    Put<uint64_t>(ctx, 0x08, kCacheHandle);
    Put<const uint8_t*>(ctx, 0x10, reinterpret_cast<const uint8_t*>(&o.user_));
    Put<const uint8_t*>(ctx, 0x18, o.meleeCfg_.data());
    Put<uint32_t>(ctx, 0x20, 0);
    Put<uint32_t>(ctx, 0x24, Get<uint32_t>(block, 0x14));
    Put<uint32_t>(ctx, 0x30, Get<uint32_t>(block, 0x2c));
    Put<uint32_t>(ctx, 0x34, Get<uint32_t>(block, 0x18));
    Put<uint32_t>(ctx, 0x38, Get<uint32_t>(block, 0x20));
    const wu::UserContext u = wu::ReadUserContext(o.user_, o.tags_, *o.userHost_);
    Put<uint32_t>(ctx, 0x54, u.flags);
    Put<float>(ctx, 0x4c, u.focus);
    Put<uint32_t>(ctx, 0x50, u.comboDepth);
    Put<float>(ctx, 0x58, u.height);
    std::memcpy(ctx + 0x5c, block + 4, 12);
    Put<float>(ctx, 0x68, Get<float>(block, 0x10));
    ctx[0x6c] = uint8_t((ctx[0x6c] & 0xfc) | (u.combatBits & 3));
    Put<uint64_t>(ctx, 0x40, 0);  // 0x29bd7b0(picker +0x60): does not resolve
    Put<uint64_t>(ctx, 0x28, u.tags);
    Put<uint32_t>(ctx, 0x3c, block[0x48] ? Get<uint32_t>(pb, 0x6c) : 0u);
    if (wam::ComboWindow(*p, *this))
        if (const wam::WamMove* m = wam::MoveOf(*o.sys_, Get<uint32_t>(pb, 0x6c)))
            Put<uint64_t>(ctx, 0x28, Get<uint64_t>(ctx, 0x28) | m->heroCombo);
}

void HostWam::Engine::TargetContext(st::WamPicker*, uint8_t* tctx, const uint8_t* block) {
    wt::ContextQuery q{};
    q.handle = Get<uint32_t>(block, 0x00);
    q.resultId = Get<uint32_t>(block, 0x24);
    q.entryFlags = block[0x28];
    q.point = Get<Vec3>(block, 0x30);
    wt::TargetContext t{};
    std::memcpy(&t, tctx, sizeof t);
    wt::FillContext(t, q, *o.targets_);
    std::memcpy(tctx, &t, sizeof t);
}

void HostWam::Engine::TargetPickerPost() { wt::VaultPick(*o.tpick_, o.meleeConfig_, *o.targets_); }

bool HostWam::Engine::UserFba430() { return wu::FreeToFight(o.user_, *o.userHost_); }
bool HostWam::Engine::UserFba480() { return wu::InCombo(o.user_, *o.userHost_); }
bool HostWam::Engine::UserKillingBlow(uint32_t move, uint64_t target) {
    return ml::WouldKill(o.user_, move, target, o.meleeEnv());
}

// ---- the HeroMeleeManager's env ----------------------------------------------------------------------------------

struct HostWam::Melee final : ml::MeleeEnv {
    HostWam& o;
    explicit Melee(HostWam& w) : o(w) {}
    const uint8_t* MoveOf(uint32_t h) override { return reinterpret_cast<const uint8_t*>(wam::MoveOf(*o.sys_, h)); }
    uint64_t Actor(uint32_t h) override { return o.actorOf(h); }
    const uint8_t* Transform(uint64_t a) override { return reinterpret_cast<const uint8_t*>(o.transformOf(a)); }
    uint64_t HeroActor() override { return reinterpret_cast<uint64_t>(o.actors_[0].get()); }
    uint32_t HeroHandle() override { return kHeroHandle; }
    uint32_t ActorHandle(uint64_t a) override { return reinterpret_cast<const HostWam::Actor*>(a)->handle; }
    double GameTime() override { return o.now_; }
    double Now() override { return o.inputNow_; }
    bool IsA(const void* obj, uint32_t h) override { return o.isA(obj, h); }

    // The packet: no boss, finisher tracker, combat camera, web character, perks, storm bringer or damage modifier
    // on Peter in these saves (the hit's packet answers of dev/wamtgt-3: none of them asked).
    bool TargetIsBoss(uint64_t) override { return false; }
    bool FinisherDamage(uint64_t a, float* amount) override { return o.fin_->damageScale(a, amount); }  // 0xfc4440
    bool FinisherReady(uint64_t a) override { return o.fin_->flatDamage(a); }                             // 0xfc4570
    bool CombatCameraOn(uint32_t) override { return false; }
    bool HasWeb78() override { return true; }  // [cache+0x78] HeroCharacterManager
    bool Web1069900() override { notHosted("0x1069900"); }
    const float* AirDamagePerk() override { return nullptr; }
    bool StormBringer(uint32_t*) override { return false; }
    const float* EfficientPerk() override { return nullptr; }
    const uint8_t* DamageModifier(uint32_t) override { return nullptr; }
    uint32_t DamageModifierName() override { notHosted("global 0xb1f0f7c (a damage modifier)"); }
    // The kill check (WouldKill, the picker's killing-blow test): 0x36a5f00(hero) the hero's damage context word
    // (component +0x48; Trevor has none of those components: 0); 0x3424ce0 the hero's outgoing damage processors (perks,
    // none on Trevor); 0x3424a70 the target's incoming ones, whose health processor answers the speculative packet.
    // The user's rule (AGENTS.md "Phase 1 finishing scope"): every hit of the hero's kills a GTA ped, so the answer is
    // MSM2's for a target the packet kills: kCdSpeculative 1; ResponseFlags bit 1 (the packet accepted).
    uint8_t Hero36a5f00() override { return 0; }
    void DamageOutgoing(ml::DamagePacket&, uint8_t, uint64_t) override {}
    void DamageIncoming(ml::DamagePacket& p, uint64_t target) override {
        const WorldPed* ped = o.pedInfo(target);
        if (!ped) throw std::logic_error("HostWam: the kill check on an actor that is no ped");
        const uint32_t kill = g_oneHit || ped->health - p.amount <= kPedDeadHealth ? 1u : 0u;
        p.SetCustom(ml::kCdSpeculative, &kill, 4);
        p.responseFlags |= 2;
    }

    bool HasTrackingSense() override { return false; }
    wu::HeroWAMUser& User() override { return o.user_; }
    float MoverContactTime() override { return Get<float>(o.hero_.mover(), 0x6dc); }
    void PickerStart(uint32_t move) override {
        // The picker's move handles before the start (+0x68 current, +0x6c last started, +0x74 previous, +0x78 the
        // combo-tag move) and each one's combo depth (-1: no such move), then the new move's.
        std::string pick = " picker=";
        const uint8_t* pb = reinterpret_cast<const uint8_t*>(o.picker_.get());
        for (size_t off : {0x68, 0x6c, 0x74, 0x78}) {
            const uint32_t h = Get<uint32_t>(pb, off);
            const wam::WamMove* m = wam::MoveOf(*o.sys_, h);
            pick += std::to_string(h) + ":" + std::to_string(m ? m->comboDepth : -1) + ",";
        }
        if (const wam::WamMove* m = wam::MoveOf(*o.sys_, move)) pick += " depth=" + std::to_string(m->comboDepth);
        noteStart(move, o.trace_, pick);
        wam::PickerStart(*o.picker_, move, *o.engine_);
    }
    bool SlottedAbility(uint32_t, uint32_t*) override { return false; }
    void SlottedAbilityStart(uint32_t) override { throw std::logic_error("HostWam: a slotted ability start"); }
    bool HasIronArms() override { return false; }
    void IronArmsStart() override { throw std::logic_error("HostWam: IronArms"); }
    bool HasMegaVenomBlast() override { return false; }
    void MegaVenomBlastStart(uint32_t) override { throw std::logic_error("HostWam: MegaVenomBlast"); }
    bool HasRage() override { return false; }
    void RageKillingBlowStart() override { throw std::logic_error("HostWam: rage"); }
    // The melee manager's +0x54 component, Hero::HeroJustFrameTracker (vtable 0x541f5b0): its start 0xfac120.
    void Comp54Start(uint32_t move) override {
        JustFrameEnv env(o);
        msm2::justframe::Start(o.justFrame_.data(), move, env);
    }
    // [cache+0xa8] vf+0x50(0x200): the hero's state-flag component; nothing on the host reads it.
    void CacheA8Vf50(uint32_t) override {}
    void TrackingSenseAttack() override { throw std::logic_error("HostWam: TrackingSense without the component"); }
    // HeroCombatActionEvent / takedown events: listeners are MSM2's HUD, audio and stats (none on the host).
    void PostCombatAction(const ml::CombatActionEvent&) override {}
    void PostStealthTakedown(uint32_t) override {}
    // HeroTraversalStrikeTakedownEvent (the air web strike's takedown): its listeners are the HUD, audio and stats too;
    // the ped gets the move's hits.
    void PostTraversalStrikeTakedown(uint32_t, const Vec3&) override {}
    void UserMoveStarted(uint32_t move) override {
        const wam::WamMove* m = wam::MoveOf(*o.sys_, move);
        if (!m) throw std::logic_error("HostWam: 0xfba4f0 of a stale move");
        wu::MoveStart s{};
        s.targetCount = m->targetCount;
        for (int i = 0; i < 2 && i < m->targetCount; ++i) s.targets[i] = m->targets[i];
        s.flags = m->selector;
        s.fac = m->kind;
        s.finisherByte = ml::Move{reinterpret_cast<const uint8_t*>(m)}.damage()[ml::kDpKillsTarget];
        wu::MoveStarted(o.user_, s, *o.userHost_);
    }
    // 0x10f87d0([cache+0x1a0]): the takedown component's start (decompiled data/re/decomp/10f87d0.c). Returns at once when it already began
    // (+0x15a0 bit 0). What it does and what the host does with it:
    //  - the HeroWAMUser flag kStealthTakedown 0x40000 (0xfb8c80): MSM2's, set here;
    //  - the hero is invulnerable ([cache+0x160]+0x94 = 1; 0x34717c0 on HeroHitReact [cache+0x90]; [cache+0x188]+0xd8 bit 0): takedownActive()
    //    says so and the host refunds GTA's damage to the hero and starts no MSM2 hit reaction (host.cpp, OURS: the damage is GTA's);
    //  - the target's two events (0xeba99188, then 0x4d3b426b StealthTakedownStartedVictimSideEvent: the victim's Conduits answer it, hosted) and the StealthMarker component
    //    (0xae986a0) on the victim, the hero ability lock [cache+0x60] vf+0x50(1, 3, 0), the camera and AI components ([cache+0x150],
    //    [cache+0x128], [cache+0x230]), the spider-assault manager's +0xd8 bit 0, the random word +0x1588: not hosted (their listeners are
    //    the HUD, the audio and the bots' AI; the ped is the bot host's from the move's start packet, where its GTA tasks are cleared).
    void StealthTakedownStart(const uint8_t* targets, uint32_t, bool) override {
        if (o.takedown_) return;
        o.takedown_ = true;
        wu::SetFlags(o.user_, wu::kStealthTakedown);
        o.sendToTargets(targets, 0x4d3b426b);  // StealthTakedownStartedVictimSideEvent: the victim's Conduits (CHR_ENM_StealthTakedownTarget_On)
    }
    // 0x10b96b0(mgr): the involved attack's start sets +0x140 bit 0; the rest (the hero's AI and camera flags, the
    // targets' involved-attack components in +0x11c.., 0x10baf60 on [cache+0xf0], [cache+0x220] +0x7c) the host has not.
    void InvolvedAttackStart() override { o.mgr_.flags |= 1; }
    bool HasCombatTargets() override { return false; }
    bool CombatTargets105dcd0(uint64_t) override { throw std::logic_error("HostWam: [cache+0x108] is absent"); }
    bool SkirmishCrowded(uint64_t) override { return false; }  // the peds have no SkirmishJobHost
    // 0x8b5090(hero): the BehaviorHost (0xc1e3820) +0x14c of the attack picker's target (the player hero's) or of the
    // hero; the host's hero and peds have no BehaviorHost.
    bool Hero8b5090() override { return false; }
    // 0x103a570: MSM2's combat camera. The host records the move's camera driver key for its finisher camera (anim_camera.h); the key is the move def's
    // +0x394, else the variety's +0x14 (0x103bb90's arguments; the variety fallback is read from the decompile, not seen in a take).
    void CombatCameraStart(uint32_t move, bool force) override {
        const wam::WamMove* m = o.move(move);
        if (!m || !m->def) return;
        uint32_t key = Get<uint32_t>(m->def, 0x394);
        if (!key && m->variety) key = Get<uint32_t>(m->variety, 0x14);
        o.cameraStart_ = CameraStart{key, force};
        o.hitFxStart(move, *m);
    }
    bool ManagerVf30() override { return false; }
    void HudAttack(uint32_t, uint32_t) override {}      // the HUD's attack notice (no HUD on the host)
    bool HasHitReact(uint64_t a) override { return reinterpret_cast<const HostWam::Actor*>(a)->ped != 0; }
    // 0x69bdc0 to the target's HitReactGame. The move start's packet (0x10b87a0) starts a bot's synced reaction (kept
    // for HostMeleeSynced, takeStartHits); a GTA ped reacts (World::hitPed) to the damage event's (0x10b7ff0), when
    // the attack connects.
    void SendHit(uint64_t a, uint32_t, ml::DamagePacket& p) override {
        const WamHit h{reinterpret_cast<const HostWam::Actor*>(a)->ped, p};
        if (o.delivering_) o.hits_.push_back(h);
        else o.startHits_.push_back(h);
    }
    uint32_t CurrentAnim() override { return o.hero_.currentAnim(); }
    bool AnimAsset(uint32_t anim, uint32_t* id) override {
        if (!anim) return false;
        *id = o.hero_.animClass(anim);
        return true;
    }
    // 0x10b6d60: the hero's AnimImpactEventManager removed (0x29ba570) and added again for the move's anim.
    uint32_t AnimDamageStart(uint32_t clip) override {
        o.impact_.reset();
        o.pausePending_ = {};
        namespace ai = msm2::animimpact;
        ai::MoveFacts f;
        const wam::WamMove* m = wam::MoveOf(*o.sys_, o.mgr_.move);
        if (m) {
            if (reinterpret_cast<const uint8_t*>(m)[0x1b8] & 4) notHosted("a move with its own defs (+0x1b8 bit 2)");
            f.present = true;
            f.targets = m->targets;
            f.targetCount = m->targetCount;
            f.hitPause = Get<float>(m->def, 0x2bc);
            f.defF3c4 = m->def[0x3c4];
            const void* app = Get<const void*>(m->def, 0x290);
            f.applicationType = o.typeOf(app);
            f.synced = o.isA(app, 0x65f62a4b) && app;
            f.syncedOff = m->def[0x2c5];
        } else {
            static const uint32_t kNone[2] = {};
            f.targets = kNone;
        }
        o.impact_ = std::make_unique<ai::Component>();
        o.impact_->Init(ai::AnimDamageInit(clip, o.mgr_.move, f), *o.impactEnv_);
        o.pausePending_ = {};  // Init 0xaf44e0 clears the pending list (mgr +0x118c): each move has its own component
        return o.impactHandle_ = 0x600000u | (++o.impactSerial_ & 0xfffffu);
    }
    // 0x28a42c0(hero, WebLineEventManager): the component's handle; the owner's HostMeleeWebLines runs it (takeWebLineOps).
    uint32_t WebLineEvents(const uint32_t* targets, int32_t count) override {
        WebLineOp op{true, {targets[0], targets[1]}, count};
        o.webLineOps_.push_back(op);
        return o.webLineHandle_ = 0x700000u | (++o.webLineSerial_ & 0xfffffu);
    }
    void TimeScaleClear(uint32_t channel) override { o.timeScaleClears_.push_back(channel); }  // 0x2daf240: the owner's FinisherFeel cancels it
    void TimeScaleReset(uint32_t) override {}
    bool HasTimedStrikeTarget(uint64_t) override { return false; }
    void FinisherStat() override {}
    void ReactTank(uint32_t) override {}
    void ReactTwitch(uint32_t) override {}
    void DisableReacts() override {}
    void ReactInvulnerable() override {}
    void ReactAbility(uint32_t) override {}
    // The hit window (0x10b85f0 / 0x10b8180).
    // 0x10b6b60(mgr): clears +0x140 bit 0 (the rest undoes what the host's start did not do).
    void InvolvedAttackEnd() override { o.mgr_.flags &= 0xfe; }
    // 0x10f83c0([cache+0x1a0], targets, kept): the takedown component's end, from the hit window's start (data/re/decomp/10f83c0.c). Does
    // nothing unless it began. Undoes the start: kStealthTakedown cleared (0xfbb010), the hero vulnerable again; the rest is not hosted
    // (see StealthTakedownStart): the events 0x1cbdecf8 / 0xd4a37b61 per target, the victim's StealthMarker and component reset.
    void StealthTakedownEnd(const uint8_t* targets, bool) override {
        if (!o.takedown_) return;
        o.takedown_ = false;
        wu::ClearFlags(o.user_, wu::kStealthTakedown);
        o.sendToTargets(targets, 0xd4a37b61);  // StealthTakedownFinishedVictimSideEvent (CHR_ENM_IsStealthTakedownTarget_Off)
    }
    bool HasUser() override { return true; }
    void PickerHitStamp() override {}  // 0xfca1d0: the picker's lock-on component (+0x5c) does not resolve
    void Comp54End() override {}  // 0xfac250: the web strike's condition 18 comes off the hero and the target (not hosted)
    void UserFinisherHit() override { wu::FinisherHit(o.user_, *o.userHost_); }
    bool RageHit() override { return false; }  // [cache+0x220]: no rage component
    void HudHitWindow() override {}            // the HUD (no HUD on the host)
    // The hero's hit react settings (HeroHitReact [cache+0x90], ability lock [cache+0x60]): their start is a no-op
    // too (ReactTank and the rest above): the host runs no hit reaction on the hero.
    void ReactTankEnd(uint32_t) override {}
    void EnableReacts() override {}
    void ReactVulnerable() override {}
    void ReactAbilityEnd() override {}
    void SlottedAbilityHitEnd() override {}  // mgr +0x58: no slotted ability
    // The move's end 0x10b81f0.
    void CombatCameraHoldEnd() override {}  // MSM2's combat camera (the host camera is its own)
    void UserMoveEnd() override { wu::MoveEnded(o.user_, *o.userHost_); }
    void Comp54MoveEnd() override { Put<uint32_t>(o.justFrame_.data(), msm2::justframe::kMove, 0); }  // 0xfac0f0: 0xfac250, then its move is 0
    void CacheA8Vf58(uint32_t) override {}  // the hero's state-flag component (see CacheA8Vf50)
    // 0x69bd40(the target's HitReactGame, hero, move): the ped's reaction is GTA's (World::hitPed from the hits).
    void TargetAttackEnd(uint64_t, uint32_t) override {}
    // 0x10f8770([cache+0x1a0]): the traversal strike's tracker the flight starts (0x10f8ca0, HostWebStrike) and the move's
    // end resets; the host has no such component (neither side sets it).
    void TraversalStrikeEnd() override {}
    void UserFinisherEnd() override { wu::FinisherEnd(o.user_, *o.userHost_); }
    void IronArmsEnd() override { throw std::logic_error("HostWam: IronArms"); }
    void MegaVenomBlastEnd() override { throw std::logic_error("HostWam: MegaVenomBlast"); }
    bool TimeScaleActive(uint32_t) override { return true; }  // the time scale channels (no slow motion on the host)
    void TimeScaleSet(uint32_t) override {}
    void CombatCameraMoveEnd() override { o.hitFx_.push_back({HitFxOp::Kind::End}); }  // 0x103b000: 0x9d3fe0 on both cameras
    void Comp68End() override {}  // mgr +0x68: 0xf1c880 on a component the host does not have (named)
    void RemoveComponent(uint32_t h) override {
        if (h == 0) return;
        if (h == o.webLineHandle_) {
            o.webLineOps_.push_back({false, {0, 0}, 0});
            o.webLineHandle_ = 0;
            return;
        }
        if (h != o.impactHandle_) throw std::logic_error("HostWam: 0x29bd730 of a component the host did not add");
        o.impact_.reset();
        o.pausePending_ = {};
        o.impactHandle_ = 0;
    }
};

ml::MeleeEnv& HostWam::meleeEnv() { return *melee_; }
void HostWam::hitWindowStart() { ml::HitWindowStart(mgr_, *melee_); }
void HostWam::hitWindowEnd() { ml::HitWindowEnd(mgr_, *melee_); }


// ---- HostWam ------------------------------------------------------------------------------------------------------

HostWam::HostWam(const std::string& twam, const std::string& meleeCfg, WamHero& hero, const FinisherInstall& finisher)
    : hero_(hero), graph_(readFile(twam), kPeterGraph), meleeCfg_(readFile(meleeCfg)), fin_(std::make_unique<HostFinisher>(finisher)) {
    if (meleeCfg_.size() != 0xf88) throw std::runtime_error("HostWam: " + meleeCfg + " is not a 0xf88-byte HeroMeleeConfig");
    meleeConfig_.defaultMelee = rangeAt(meleeCfg_, 0x30);
    meleeConfig_.groundToAir = rangeAt(meleeCfg_, 0xa8);
    meleeConfig_.rageBonus = Get<Vec3>(meleeCfg_.data(), 0x6a8);
    meleeConfig_.venomBonus = Get<Vec3>(meleeCfg_.data(), 0x6c0);
    meleeConfig_.airMelee = rangeAt(meleeCfg_, 0x58);
    meleeConfig_.airToGround = rangeAt(meleeCfg_, 0x80);
    meleeConfig_.swingKick = rangeAt(meleeCfg_, 0xf8);
    meleeConfig_.vault = rangeAt(meleeCfg_, 0x120);
    meleeConfig_.perch = rangeAt(meleeCfg_, 0x1c0);
    meleeConfig_.finisher = rangeAt(meleeCfg_, 0x1e8);
    meleeConfig_.finisherAir = rangeAt(meleeCfg_, 0x210);
    meleeConfig_.finisherAirToGround = rangeAt(meleeCfg_, 0x238);
    meleeConfig_.finisherVenom = rangeAt(meleeCfg_, 0x260);
    meleeConfig_.jumpToAir = rangeAt(meleeCfg_, 0x288);
    meleeConfig_.distNear = Get<float>(meleeCfg_.data(), 0x720);
    meleeConfig_.distFar = Get<float>(meleeCfg_.data(), 0x724);
    meleeConfig_.innerNear = Get<float>(meleeCfg_.data(), 0x728);
    meleeConfig_.outerNear = Get<float>(meleeCfg_.data(), 0x72c);
    meleeConfig_.innerFar = Get<float>(meleeCfg_.data(), 0x730);
    meleeConfig_.outerFar = Get<float>(meleeCfg_.data(), 0x734);
    // The action defs' polymorphic objects: the HeroStateType (+0x258, info +0x260) and the damage application
    // (damage properties +0x268: +0x28, info +0x30).
    for (const wam::GraphNode& n : graph_.nodes) {
        if (n.cls != wam::Crc32Name("WAMActionNodeDef")) continue;
        for (size_t off : {size_t(0x258), size_t(0x268 + 0x28)}) {
            const void* obj = Get<const void*>(n.def, off);
            const uint8_t* info = Get<const uint8_t*>(n.def, off + 8);
            if (obj) typeInfo_[obj] = info;
        }
    }
    // MSM2's default HeroStateType (docs/re/takedown.md section 2; read in the exe): an action node whose asset authors no HeroStateType
    // (19 of Peter's 82: Finisher* x8, StealthKill x3, StealthKillFront, ParryAttack x4, BackAttack, WebYankAttack, BlockBreaker) holds a
    // default-constructed WAMHeroStateType_Synced in def +0x258 (its type in +0x260). The static initialiser 0x24e070 registers the member's
    // default type (registry 0x14c14e4b1: 0x4e24ef8e WAMHeroStateType_Synced, base 0xd063379a HeroStateType, owner 0x561ec3a3
    // WAMActionNodeDef) and the member's default initialiser 0x288c420 (from 0x2882d80 / 0x287ea10) looks it up (0x30bc3c0), constructs it
    // (0x30bd460) and stores it there. So TM vf45 0x1108c30's unguarded [def+0x258] vf+8 (1108e52) reads Synced for these moves and every
    // hash that is no special state sends them to HeroStateMeleeSynced, as dev/finisher-4 shows. The graph file keeps the key absent, so
    // the host builds the same object: a copy of the first authored Synced object's header over the class's default image, which is zero
    // except AnchorPosType +0xa0 = 1 (kGuest), AnchorRotType +0xa4 = 2 (kHostToGuest2D) and SnapOnImpactFrames +0xad = 1 (the exe's own
    // constructor and SetDefaults, tests/wam/type_defaults on WAMHeroStateType_Synced; the two finishers of dev/finisher-feel-4 build their
    // managers with kind 1, mode 2 and the manager's flags bit 0, all from these). Zeroed, kind and mode were 0 and 0: the anchor followed
    // the hero and the target stood ahead of him.
    const uint8_t* syncedObj = nullptr;
    const uint8_t* syncedInfo = nullptr;
    for (const wam::GraphNode& n : graph_.nodes) {
        if (n.cls != wam::Crc32Name("WAMActionNodeDef")) continue;
        const uint8_t* obj = Get<const uint8_t*>(n.def, 0x258);
        const uint8_t* info = Get<const uint8_t*>(n.def, 0x260);
        if (obj && info && Get<uint32_t>(info, 8) == st::kWamStateSynced) {
            syncedObj = obj;
            syncedInfo = info;
            break;
        }
    }
    for (const wam::GraphNode& n : graph_.nodes) {
        if (n.cls != wam::Crc32Name("WAMActionNodeDef") || Get<const void*>(n.def, 0x258)) continue;
        if (!syncedObj) throw std::runtime_error("HostWam: " + twam + " has no authored WAMHeroStateType_Synced to copy the default object's header from");
        auto obj = std::make_unique<uint8_t[]>(kStateTypeSize);
        std::memset(obj.get(), 0, kStateTypeSize);
        std::memcpy(obj.get(), syncedObj, 0x10);
        Put<uint32_t>(obj.get(), 0xa0, 1);  // AnchorPosType and AnchorRotType: the class's defaults
        Put<uint32_t>(obj.get(), 0xa4, 2);
        Put<uint8_t>(obj.get(), 0xad, 1);   // SnapOnImpactFrames
        Put<const uint8_t*>(n.def, 0x258, obj.get());
        Put<const uint8_t*>(n.def, 0x260, syncedInfo);
        typeInfo_[obj.get()] = syncedInfo;
        defaultStateTypes_.push_back(std::move(obj));
    }
    // [ours] RequireReactAnimExists (the anim variety plug's +0x30, "if TRUE and the React Anim doesn't exist on the target, we will not perform the move at all"; the picker asks
    // DriverCheck 0x3258070 for the plug's react class on the target) is set on the anims of every action that has more than one to choose from, so that a variety whose react
    // class the bot host cannot play is not picked while another is (Engine::DriverCheck answers it from HostWam::setGuestPlayable). An action with one anim has no other to pick: its
    // plug stays as the asset has it (a pick with none left would be a move without a variety). MSM2's enemies all have their classes; the host's ped has the hunter's.
    {
        std::unordered_map<uint64_t, size_t> nodeOfPlug;
        for (size_t i = 0; i < graph_.nodes.size(); ++i)
            for (uint32_t k = 0; k < graph_.nodes[i].plugCount; ++k) nodeOfPlug[graph_.plugs[graph_.nodes[i].firstPlug + k].id] = i;
        std::unordered_map<uint64_t, uint64_t> sourceOf;
        for (const auto& [src, dst] : graph_.conns) sourceOf[dst] = src;
        for (const wam::GraphNode& n : graph_.nodes) {
            if (n.cls != wam::Crc32Name("WAMActionNodeDef")) continue;
            std::vector<uint8_t*> plugs;  // the anim plugs of the action's candidates: the flag byte of each
            if (Get<uint32_t>(n.def, 0x124) != 0 && Get<uint32_t>(n.def, 0x134) != 0) plugs.push_back(n.def + 0x110 + 0x30);
            for (uint32_t k = 0; k < n.plugCount; ++k) {
                const wam::GraphPlug& pl = graph_.plugs[n.firstPlug + k];
                if (pl.output || pl.field != wam::Crc32Name("AnimVariety")) continue;
                const auto src = sourceOf.find(pl.id);
                if (src == sourceOf.end()) continue;
                const wam::GraphNode& v = graph_.nodes[nodeOfPlug.at(src->second)];
                if (v.cls == wam::Crc32Name("WAMAnimVarietyOutputNodeDef") && Get<uint32_t>(v.def, 0x40 + 0x24) != 0) plugs.push_back(v.def + 0x40 + 0x30);
            }
            if (plugs.size() > 1)
                for (uint8_t* flag : plugs) *flag = 1;
        }
    }
    engine_ = std::make_unique<Engine>(*this);
    targets_ = std::make_unique<TargetWorld>(*this);
    userHost_ = std::make_unique<UserHost>(*this);
    melee_ = std::make_unique<Melee>(*this);
    impactEnv_ = std::make_unique<Impact>(*this);
    fin_->resetFocus(kFocusBar0);  // the bars as the save leaves them (dev/wamuser-4: the first at 10.38)
    sys_ = std::make_unique<wam::WamSystem>();
    picker_ = std::make_unique<st::WamPicker>();
    tpick_ = std::make_unique<wt::Picker>();
}

HostWam::~HostWam() = default;

std::vector<std::pair<uint32_t, uint32_t>> HostWam::animPairs() const {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    for (const wam::GraphNode& n : graph_.nodes) {
        const size_t plug = n.cls == wam::Crc32Name("WAMActionNodeDef") ? 0x110 : n.cls == wam::Crc32Name("WAMAnimVarietyOutputNodeDef") ? 0x40 : 0;
        if (plug && Get<uint32_t>(n.def, plug + 0x14) != 0 && Get<uint32_t>(n.def, plug + 0x24) != 0)
            out.emplace_back(Get<uint32_t>(n.def, plug + 0x14), Get<uint32_t>(n.def, plug + 0x24));
    }
    return out;
}

// AnimRateWindowController's frame. A request waits until the graph plays its class (MSM2's move start requests with the class playing: dev/clipclock-1 4477,
// the request's update sets a rate), then 0x3b5da0's writes and its update with dt 0; that frame has no other update (MSM2's system update of the frame ran
// before the move's start). OURS: the wait; the component's +0x48 bit 12 (not read: what sets it) is taken as clear; the actor's dt is the frame's.
void HostWam::rateWindowStep(msm2::animgraph::Graph& graph, float dt) {
    struct Env final : msm2::anim::RateWindowEnv {
        HostWam& o;
        msm2::animgraph::Graph& graph;
        float dt;
        Env(HostWam& w, msm2::animgraph::Graph& g, float d) : o(w), graph(g), dt(d) {}
        bool Instance(uint32_t* anim) override {
            const msm2::animgraph::Instance* c = graph.Current(0);
            if (!c) return false;
            *anim = c->cls->hash();
            return true;
        }
        bool Frozen() override { return false; }
        float AnimTime() override { return graph.LayerTime(0); }
        float AnimRate() override {
            const msm2::animgraph::Instance* c = graph.Current(0);
            return c ? c->rate : 1.0f;
        }
        float ActorDt() override { return dt; }
        void SetRate(float rate) override { graph.SetRate(rate, 0); }
        void Remove() override {  // 0x29ba570: the component leaves the actor (its vf8 0x3b59d0 drops the sections)
            o.rateOn_ = false;
            o.rateWin_.count = 0;
        }
    } env(*this, graph, dt);
    if (rateRequested_) {
        uint32_t anim, playing;
        std::memcpy(&anim, rateRequest_.data(), 4);
        if (env.Instance(&playing) && playing == anim) {
            // A made component starts with its vf0 0x3b59a0: no section, the rate 1, hold.
            if (!rateOn_) {
                rateWin_.count = 0;
                rateWin_.rate = 1.0f;
                rateWin_.hold = 1;
            }
            rateOn_ = true;
            msm2::anim::RateWindowSet(rateWin_, rateRequest_.data(), env);
            rateRequested_ = false;
            return;
        }
    }
    if (rateOn_) msm2::anim::RateWindowUpdate(rateWin_, dt, env);
}

float HostWam::rateWindowHold() {
    if (!rateOn_) return 1.0f;
    rateWin_.hold = 1;
    return rateWin_.rate;
}

bool HostWam::rateWindowUnhold() {
    if (rateOn_) rateWin_.hold = 0;
    return rateOn_;
}

void HostWam::reset(double now) {
    now_ = now;
    rateOn_ = rateRequested_ = false;
    msm2::justframe::Init(justFrame_.data());
    timedImpacts_ = 0;
    takedown_ = false;
    lateAnswers_.clear();
    actors_.clear();
    pedHandles_.clear();
    pedTags_.clear();
    hits_.clear();
    impact_.reset();
    impactHandle_ = 0;
    nextHandle_ = 2;
    auto hero = std::make_unique<Actor>();
    *hero = {};
    hero->generation = 1;
    hero->index = 1;
    hero->handle = kHeroHandle;
    hero->transform.m = hero_.matrix();
    hero->transform.scale = {1.0f, 1.0f, 1.0f};
    hero->xf = &hero->transform;
    actors_.push_back(std::move(hero));

    // WAMGraphSystem 0xfd93e0: the pool and the two random words it draws.
    const uint32_t r0 = st::Xorshift128(hero_.rng());
    const uint32_t r1 = st::Xorshift128(hero_.rng());
    sys_->Init(r0, r1);
    // The graph instance (0xfcd320's, made at the activation).
    inst_ = std::make_unique<wam::Instance>(graph_, *engine_);
    inst_->trace = &trace_;

    // WAMGraphAttackPicker as dev/wampick-1 recorded it idle (frame 2913): the slots' input action hashes, slot 3
    // linked to slot 1 and a hold slot, slots 7 / 8 on the debug inputs 9 / 10, every slot's taken time the
    // activation's, +0xf0 bit 0, the record aims +0xf4 / +0xf8 -1, the melee window -1.
    st::WamPicker& p = *picker_;
    std::memset(&p, 0, sizeof p);
    uint8_t* pb = reinterpret_cast<uint8_t*>(&p);
    p.targetPickerC = kFinderHandle;
    p.hunterC = kHunterHandle;
    p.graphsC = kGraphsHandle;
    p.flags = 1;
    p.aimF4 = -1.0f;
    p.aimF8 = -1.0f;
    static constexpr uint32_t kActions[9] = {0, 0x2221b6d3, 0x3ad73fef, 0x2221b6d3, 0x775e96e1, 0x5f911068, 0x80012eae, 0, 0};
    for (int i = 0; i < 9; ++i) {
        p.slot[i].action = kActions[i];
        p.slot[i].taken = now;
    }
    p.slot[3].linked = 1;
    p.slot[3].flags = 1;
    p.slot[7].input = 9;
    p.slot[8].input = 10;
    for (int i = 0; i < 11; ++i) Put<float>(pb, 0xb8 + 4 * size_t(i), -1.0f);

    // HeroWAMUser 0xfb8380 (flags kNone, +0x13c -1, 2 markers, time scale 1), its activation 0xfb8700 (+0xe0 the facing starts as the actor's
    // forward: the update 0xfbc640 only turns it, a zero vector stays zero and the attack tags' kDirection is then always West) and its config 0xfbaf00.
    user_ = {};
    user_.flags = wu::kNone;
    user_.timeScale = 1.0f;
    user_.comboTime = -1.0f;
    user_.markerCount = 2;
    user_.facing = xyz(actors_[0]->transform.m.r[2]);
    tags_ = {};
    wu::WAMUserConfig cfg{};
    cfg.characterComboTag = kCharacterComboTag;
    std::memcpy(cfg.f3c, &kPeterGraph, 8);  // the WAMNodeGraph reference: Peter's graph (user +0xc0 / +0xc8)
    cfg.parkourPersist = kParkourPersist;
    wu::ApplyConfig(user_, &tags_, &cfg);
    fin_->reset();  // the peds' trackers; the focus bars persist across traversals
    markerSerial_ = 0;

    std::memset(tpick_.get(), 0, sizeof *tpick_);
    wt::PickerActivate(*tpick_);  // its component's activation vf0 0xfacb00
    finder_.assign(wam::kFinderSize, 0);
    finder_[0x25] = 1;  // the component is active
    finderJobs_.clear();
    mgr_ = {};
}

void HostWam::frame(double inputNow, double now, float dt, std::vector<WorldPed> peds) {
    pickLog_ = {};
    now_ = now;
    inputNow_ = inputNow;
    dt_ = dt;
    Actor& h = *actors_[0];
    h.transform.m = hero_.matrix();
    actors_.resize(1);
    std::unordered_map<int, uint32_t> kept;
    for (const WorldPed& p : peds) {
        auto it = pedHandles_.find(p.entity);
        uint32_t handle;
        if (it != pedHandles_.end()) {
            handle = it->second;
        } else {
            handle = (1u << 20) | (nextHandle_++ & 0xfffffu);
            wu::ComboTagTracker t{};
            wu::AddTag(t, 20);  // the hunters' tracker holds bit 20 (+0x48 0x100000)
            pedTags_[p.entity] = t;
        }
        kept[p.entity] = handle;
        auto a = std::make_unique<Actor>();
        *a = {};
        a->generation = 1;
        a->index = handle & 0xfffff;
        a->handle = handle;
        a->ped = p.entity;
        a->info = p;
        a->transform.m = p.m;
        a->transform.scale = {1.0f, 1.0f, 1.0f};
        // The transform's +0x44: the bounds centre's height above the feet (the hit position of the impact component, 0xaf55e0).
        Put<float>(reinterpret_cast<uint8_t*>(&a->transform), 0x44, p.ragdoll && !p.inAir ? kPedBoundsDown : kPedBoundsStanding);
        a->xf = &a->transform;
        const uint32_t f = PedTargetFlags(p);
        Put<uint32_t>(a->wamTarget, 0x108, f);
        Put<float>(a->mover, 0x6dc, p.groundTime);
        Put<float>(a->mover, 0x6e0, p.heightAbove);
        Put<Vec3>(a->mover, 0x1cc, {0.0f, 1.0f, 0.0f});  // OURS: the ground under a ped is level (the WAMCollisionFinder's up)
        actors_.push_back(std::move(a));
    }
    for (auto it = pedTags_.begin(); it != pedTags_.end();)
        it = kept.count(it->first) ? std::next(it) : pedTags_.erase(it);
    pedHandles_ = std::move(kept);
    Engine& e = *engine_;
    e.now = inputNow;
    e.gameTime = now;
    e.rate = 1.0;
    e.dt = dt;
    e.holdLimit = kHoldLimit;
    e.facingLimit = kFacingLimit;
    e.forcedVariety = int32_t(g_forcedVariety);
    e.noAttackTiming = 0;
    e.gameMode = kGameMode;
    e.recordsOff = 0;
    // The peds' WAMFinisherStateTrackers: the batch update 0xfc3c10 (the hero's HeroWAMUser: user +0x10 its actor).
    Put<uint64_t>(reinterpret_cast<uint8_t*>(&user_), 0x10, reinterpret_cast<uint64_t>(actors_[0].get()));
    std::vector<HostFinisher::Ped> fp;
    for (size_t i = 1; i < actors_.size(); ++i) {
        Actor& a = *actors_[i];
        fp.push_back({a.ped, reinterpret_cast<uint64_t>(&a), a.wamTarget, a.info.health, a.info.dead});
    }
    fin_->frame(fp, now, dt, user_, hero_.combatState() == 3);
    if (g_focusFull) fin_->refill();
}

void HostWam::update() {
    // The AnimImpactEventManager batch 0xaf4b70 (dt * +0x18, 1), then HeroWAMUser's update hooks (dt * +0x18), its
    // update 0xfbade0 (the actor's dt), then the picker's 0xfcb280.
    {  // HitPauseSystem 0x342a8a0 before the batch and the animation: the pause a synced impact's confirmation applied after the last solve, then the countdown on the
       // real frame time (dev/hitpause-1: a tick comes before the frame's anim solve, an apply of the impact manager's update after it).
        PauseEnv env;
        if (stagedPause_.alive) {
            const float z[3] = {0, 0, 0};
            msm2::hitpause::Apply(heroPause_, stagedPause_.remaining, z, false, env);
            stagedPause_ = msm2::hitpause::Component{};
        }
        if (heroPause_.alive) msm2::hitpause::Tick(heroPause_, realDt_, env);
        ++pauseStamp_;
    }
    {  // Hero::HeroJustFrameTracker's update 0xfac310 before the impact manager's batch: it sees an impact the frame after it fired (dev/hitfx-2: 78 of 83
       // impacts' 0xaf6f70 run after the frame's update; just_frame_replay prints the order).
        JustFrameEnv env(*this);
        msm2::justframe::Update(justFrame_.data(), env);
    }
    // The answers of the targets that are no synced guest to the last frame's fire (no state ran since: the component is the fire's).
    for (const auto& [impact, handle] : std::exchange(lateAnswers_, {}))
        if (const Actor* a = reinterpret_cast<const Actor*>(actorOf(handle)); a && impact_) answer(impact, *a);
    wu::PreUpdate(user_, *userHost_, dt_ * user_.timeScale);
    wu::LocationUpdate(user_, *userHost_, dt_ * user_.timeScale);
    wu::Update(user_, *userHost_, dt_);
    finderRead();
    wam::PickerUpdate(*picker_, *engine_);
    finderIssue();
}

void HostWam::impactBatch() {
    if (impact_) impact_->Update(dt_, *impactEnv_);
    justFrameTick();
}

// The WAMCollisionFinder's engine (port/wam/collision_finder.cpp). The host's own answers:
// - OURS: a sweep is answered when it is issued, by World::sweep (the map and what else the World's sweeps hit; no ped), and read
//   by the next frame's read as MSM2 reads its jobs; a hit's body has no MSM2 handle (the record's +0xa8 is 0); its fraction is the
//   hit's distance over the sweep's length.
// - OURS: a ped stands on nothing that moves (0x35135e0 answers none: the result is in world space, +0xa4 0), its ground is level
//   (HostWam::frame) and its body radius is kFinderPedRadius. The hero's are his mover's.
// - ClearSpaceAroundTarget (the pass of bit 1, 0xfc0410 / 0xfbf8a0) is not ported: its fields keep the -1 the read gives them.
struct HostWam::FinderEngine : wam::CollisionFinderEngine {
    HostWam& o;
    explicit FinderEngine(HostWam& host) : o(host) {}
    static const HostWam::Actor& A(uint64_t a) { return *reinterpret_cast<const HostWam::Actor*>(a); }
    uint64_t Actor(uint32_t handle) override { return uint64_t(o.actor(handle)); }
    uint64_t HeroActor() override { return uint64_t(o.actors_[0].get()); }
    Vec3 HeroPosition() override { return xyz(o.actors_[0]->transform.m.r[3]); }
    const uint8_t* ActorTransform(uint64_t a) override { return reinterpret_cast<const uint8_t*>(A(a).xf); }
    Vec3 ActorPosition(uint64_t a) override { return xyz(A(a).transform.m.r[3]); }
    const uint8_t* Mover(uint64_t a) override { return A(a).ped ? A(a).mover : o.hero_.mover(); }
    bool BodyRadius(uint64_t a, float* radius) override {
        if (!A(a).ped) return false;  // the hero's own record is asked with a range of its own (the picker's aim)
        *radius = kFinderPedRadius;
        return true;
    }
    const uint8_t* MoverGround(const uint8_t*) override { return nullptr; }
    uint64_t Request(uint64_t) override { return 1; }
    void ReleaseRequest(uint64_t) override {}
    uint32_t IssueSweep(uint64_t, const Vec3& from, const Vec3& to, float radius) override {
        FinderJob job{};
        job.hit = o.finderWorld_->sweep(from, to, radius, job.at);
        const float dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        const float length = std::sqrt(dx * dx + dy * dy + dz * dz);
        job.fraction = job.hit && length > 0.0f ? std::min(job.at.dist / length, 1.0f) : 0.0f;
        const uint32_t handle = nextHandle();
        o.finderJobs_[handle] = job;
        return handle;
    }
    uint32_t nextHandle() {
        if (!o.nextFinderJob_) ++o.nextFinderJob_;
        return o.nextFinderJob_++;
    }
    uint64_t CollResult(uint8_t* handle) override {
        const auto it = o.finderJobs_.find(Get<uint32_t>(handle, 0));
        Put<uint32_t>(handle, 0, 0xffff);  // taken, as Coll_GetResult leaves the handle
        return it != o.finderJobs_.end() && it->second.hit ? uint64_t(&it->second) : 0;
    }
    static const FinderJob& J(uint64_t r) { return *reinterpret_cast<const FinderJob*>(r); }
    uint16_t CollHitCount(uint64_t) override { return 1; }
    float CollHitFraction(uint64_t r) override { return J(r).fraction; }
    Vec3 CollHitPosition(uint64_t r) override { return J(r).at.pos; }
    Vec3 CollHitNormal(uint64_t r) override { return J(r).at.normal; }
    const uint8_t* CollHitBody(uint64_t) override { return nullptr; }
    uint32_t CollHitMaterial(uint64_t r) override { return uint32_t(J(r).at.material); }
    const uint8_t* MeleeConfig() override { return o.meleeCfg_.data(); }
    void ClearSpaceIssue(uint8_t*) override {}
    void ClearSpaceRead(uint8_t*) override {}
};

// 0xfbeac0, in MSM2 from the hero's early update 0xf07e30 (after the TM's input, before the frame's transitions ask the picker).
void HostWam::finderRead() {
    if (!finderWorld_) return;
    FinderEngine e(*this);
    wam::CollisionFinderRead(finder_.data(), e);
    finderJobs_.clear();
}

// The finder's batch update 0xfbe400. Its place among the frame's component updates is not known from a take: here it follows the
// picker's update that asks for the records (0xfbec00), so a record asked this frame is read the next.
void HostWam::finderIssue() {
    if (!finderWorld_) return;
    FinderEngine e(*this);
    wam::CollisionFinderIssue(finder_.data(), e);
}

int32_t HostWam::finderLocation(int ped) const {
    for (const auto& a : actors_) {
        if (a->ped != ped) continue;
        for (uint32_t i = 0; i < wam::kFinderRecordCount; ++i) {
            const uint8_t* r = finder_.data() + wam::kFinderRecords + wam::kFinderRecord * i;
            if (Get<uint32_t>(r, 0) == a->handle) return Get<int32_t>(r, 0xa0);
        }
    }
    return 4;
}

// Hero::HeroJustFrameTracker's tick 0xfac790 (the batch 0xfabf40), after the frame's update and the impact batch (dev/hitfx-2: the last of the frame's
// hooked calls; the sweetener's post follows it by one frame on all 36 timed impacts).
void HostWam::justFrameTick() {
    JustFrameEnv env(*this);
    const msm2::justframe::Timed t = msm2::justframe::Tick(justFrame_.data(), env);
    if (!t.timed) return;
    ++timedImpacts_;
    sendActorEvent(msm2::justframe::kTimedImpactEvent);
    const wam::WamMove* m = move(Get<uint32_t>(justFrame_.data(), msm2::justframe::kMove));
    // 0xaf8410: the impact's mark (the extra meter of a timed hit: its reader is not hosted, the bars are always full by the user's choice)
    if (t.oneTarget && m && actor(m->targets[0]) && impact_ && uint32_t(t.impact) < Get<uint32_t>(impact_->data(), 0x1150)) impact_->data()[0x1144 + t.impact] = 1;
}

bool HostWam::query(st::WamAttack& q) {
    // 0xfc5590: +0 move 0, +4 -1, +8 0xe819c15e, +0xc..+0x17 0, 0xfbe600 on +0x18 (+0x18, +0x20, +0x7c 0), +0x80 0.
    std::memset(&q, 0, sizeof q);
    q.start = -1.0f;
    q.f08 = 0xe819c15e;
    static_assert(sizeof(st::WamAttack) == sizeof(wam::WamQuery));
    return wam::PickerQuery(*picker_, reinterpret_cast<wam::WamQuery&>(q), 0, 0, 0, 0, nullptr, *engine_);
}

wam::WamMove* HostWam::move(uint32_t handle) { return wam::MoveOf(*sys_, handle); }

bool HostWam::queryTarget(st::WamAttack& q, int32_t kind, int32_t button, uint64_t actor, uint32_t flags) {
    std::memset(&q, 0, sizeof q);  // 0xfc5590 as query()
    q.start = -1.0f;
    q.f08 = 0xe819c15e;
    return wam::PickerQuery(*picker_, reinterpret_cast<wam::WamQuery&>(q), kind, button, actor, flags, nullptr, *engine_);
}

uint32_t HostWam::nextMove(uint32_t move) { return wam::NextMove(*picker_, move, *engine_); }

void HostWam::clearBuffered() { wam::ClearBuffered(*picker_, 0.0f, inputNow_); }

uint32_t HostWam::pedHandle(int ped) const {
    const auto it = pedHandles_.find(ped);
    return it == pedHandles_.end() ? 0 : it->second;
}

const WorldPed* HostWam::pedInfo(uint64_t a) const {
    const Actor& x = *reinterpret_cast<const Actor*>(a);
    return x.ped ? &x.info : nullptr;
}

bool HostWam::start(uint32_t move, uint32_t flags) {
    startHits_.clear();
    const bool r = ml::StartMove(mgr_, move, flags, *melee_);
    moveHits_ = startHits_;
    requestHits_.clear();
    return r;
}

void HostWam::deliverDamage() {
    delivering_ = true;
    ml::DeliverDamage(mgr_, *melee_);
    delivering_ = false;
}

void HostWam::endMove() { ml::EndMove(mgr_, *melee_); }

bool HostWam::moveKills() const {
    const wam::WamMove* m = wam::MoveOf(*sys_, mgr_.move);
    return m && ml::Move{reinterpret_cast<const uint8_t*>(m)}.damage()[ml::kDpKillsTarget] != 0;
}

uint32_t HostWam::stateType(uint32_t handle) {
    const wam::WamMove* m = move(handle);
    if (!m) throw std::logic_error("HostWam: the state type of a stale move");
    const uint8_t* info = Get<const uint8_t*>(m->def, 0x260);
    if (!info)
        throw std::logic_error("HostWam: a move without a HeroStateType (action " +
                               std::string(Get<const char*>(m->def, 0x28), Get<uint32_t>(m->def, 0x30)) + ")");
    return Get<uint32_t>(info, 8);
}

const st::MeleeAirStateType* HostWam::airStateType(uint32_t handle) {
    const wam::WamMove* m = move(handle);
    const void* obj = Get<const void*>(m->def, 0x258);
    if (!isA(obj, st::kWamStateAir)) return nullptr;
    return static_cast<const st::MeleeAirStateType*>(obj);
}

}  // namespace msm2host
