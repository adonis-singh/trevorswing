#include "actor_events.h"
#include "ground.h"

#include <cstring>
#include <map>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <variant>
#include <vector>

#include "aim.h"
#include "graph_facing.h"
#include "mover.h"
#include "msm2/anim_facing.h"
#include "msm2/anim_initanim.h"
#include "msm2/ground_motion.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/mover.h"
#include "msm2/state_aim_mode_idle.h"
#include "msm2/state_alerted_idle.h"
#include "msm2/state_idle_charge_jump.h"
#include "msm2/state_run_request.h"
#include "msm2/transition_window_air.h"
#include "ported.h"
#include "run.h"

namespace msm2host {
namespace {

namespace st = msm2::state;
namespace ag = msm2::animgraph;
using msm2::FloatFromBits;
using msm2::sf;

constexpr float kStickMin = FloatFromBits(0x3ca3d70a);  // 0x99c1820, 0.02
// HeroStateIdle's .data look limits, image values: 0x99c191c 30 deg, 0x99c1918 65 deg.
constexpr st::IdleGlobals kIdleGlobals{FloatFromBits(0x3f060a92), FloatFromBits(0x3f91361e)};
constexpr uint32_t kIdleTypeId = 0x8099d5a6;  // u32 global 0xb25044c, as falls_landings' idle_denter data has it
// u32 global 0xb24edbc (HeroStateAimModeIdle's data), as peter_slingshot's idle_denter data at its entry has it.
constexpr uint32_t kAimModeIdleTypeId = 0xc709d38d;
// HeroStateMeleeLandIdleLocal's .data 0x99e8018 (0.5) and byte 0x99e8014 (1), image values, read only.
constexpr st::MeleeLandIdleGlobals kMeleeLandIdleGlobals{FloatFromBits(0x3f000000), 1};
// .data 0x9f97430, the game time scale (MSM2's slow motion): 1 on the host, as camera_world's; with the state's own
// +0x18 scale 1 (no hosted writer) AimModeIdle's batch 0x13570e0 sets the graph rate 1.
constexpr float kGameTimeScale = 1.0f, kStateTimeScale = 1.0f;
constexpr uint32_t kAllowRun = 0x1f2f2bea;    // AllowRunTransitionEvent
constexpr uint32_t kEnableIntros = 0x8e660680;  // its EnableIntros (+0x138)
// HeroFlavorAnimFidgetData as vf29 reads it (+8 FidgetIntervalMin .. +0x14 LongFidgetIntervalMax): the class defaults
// (vf10 0x1f03050: 3, 5, 30, 60) under heroconfigshared.config's FlavorAnim.FidgetData (Max 8, LongMin 10, LongMax 18).
constexpr float kFidgetData[6] = {0.0f, 0.0f, 3.0f, 8.0f, 10.0f, 18.0f};
constexpr float kTmMinTime = FloatFromBits(0x3ecccccd);  // .data 0x99e7ab4 (0.4), JumpDodgeLand's batch A

[[noreturn]] void unhosted(const char* what) { throw std::logic_error(std::string("HostGround: ") + what); }
Vec3 xyz(const msm2::Vec4& v) { return {v.x, v.y, v.z}; }

}  // namespace

struct HostGround::Impl {
    SwingAnim& anim;
    ag::Graph& graph;
    HostMover& hm;
    HostRun& run;
    uint32_t (&rng)[4];

    State state = State::None;
    // JumpLandIdle's images extend Idle at +0x170/+0x180 and MeleeLandIdle's JumpLandIdle's; base callbacks read and
    // write the same bytes.
    alignas(st::IdleProc) st::MeleeLandIdleProc meleeP{};
    alignas(st::IdleDriver) st::MeleeLandIdleDriver meleeD{};
    st::JumpLandIdleProc& landP = meleeP.land;
    st::JumpLandIdleDriver& landD = meleeD.land;
    st::IdleProc& p = *reinterpret_cast<st::IdleProc*>(&landP);
    st::IdleDriver& d = *reinterpret_cast<st::IdleDriver*>(&landD);
    // The charged processor extends the same Idle image, within JumpLandIdle's larger storage.
    st::IdleChargeJumpProc& chargeP = *reinterpret_cast<st::IdleChargeJumpProc*>(&landP);
    static_assert(sizeof(st::IdleChargeJumpProc) <= sizeof(st::JumpLandIdleProc));
    // AimModeIdle's driver extends the Idle driver image (its processor is Idle's).
    st::AimModeIdleDriver& aimD = *reinterpret_cast<st::AimModeIdleDriver*>(&landD);
    static_assert(sizeof(st::AimModeIdleDriver) <= sizeof(st::JumpLandIdleDriver));
    // JumpDodgeLand's images extend Idle's (processor 0x180, driver 0x1d8 bytes) within MeleeLandIdle's storage.
    st::JumpDodgeLandProc& dodgeP = *reinterpret_cast<st::JumpDodgeLandProc*>(&meleeP);
    st::JumpDodgeLandDriver& dodgeD = *reinterpret_cast<st::JumpDodgeLandDriver*>(&meleeD);
    static_assert(sizeof(st::JumpDodgeLandProc) <= sizeof(st::MeleeLandIdleProc) &&
                  sizeof(st::JumpDodgeLandDriver) <= sizeof(st::MeleeLandIdleDriver));
    st::RollLandDriver rollD{};
    uint32_t procFlags = 0;
    uint8_t rollCamera[0x90]{}, rollCombat[0x750]{};
    struct RollClip {
        uint8_t image[0x408]{}; // opaque clip: hash +0, length +400; the graph retains its real instance
        const ag::Instance* in;
    };
    std::map<uint32_t, RollClip> rollClips;
    // HeroStateRoll's processor and driver; the clip its driver's config reads (EntityConfig_Begin).
    st::RollProc rollP{};
    st::RollDriver rollDr{};
    const ag::Instance* rollConfig = nullptr;
    // HeroStateHitReact's and HeroStateReactRecover's processors and drivers.
    st::HitReactProc hitP{};
    st::HitReactDriver hitD{};
    st::ReactRecoverProc recP{};
    st::ReactRecoverDriver recD{};
    bool msgAction = false;  // the message being delivered is the state's action message (HeroStateHitReactAction)
    bool falling = false;  // a TM +0xb0 TransitionFall of this frame was taken (HeroStateRoll's OnExit reads it)
    uint32_t flags = 0;  // [cache+0xa8]: landing sets/clears flag 0x40, queries 0x100
    int32_t combatMode = 3;  // inactive combat component +0x878; no hosted combat action reads it yet
    double drvEnter = 0, procEnter = 0;  // State +0xe0 of the driver and of the processor
    float msgTime = -1.0f;               // StateDriver +0x108: clock of the last message, -1 before one
    // The actor's HeroStateIdle component +0x110 (its mode) as its last run left it; MeleeLandIdle's check reads it.
    std::optional<int32_t> idleMode;
    uint8_t look = 0;                    // AimAngleGeneratorLocal +0x1b4 as Idle writes it (bit 5 goes to HostAim)
    std::map<uint32_t, std::vector<uint8_t>> msg;  // the message being built, by member name hash
    // 0x28ce180 handles the processor holds: its class and the probe instance standing for it.
    struct Clip {
        uint32_t cls;
        const ag::Instance* in;
    };
    std::unordered_map<uint32_t, Clip> probes;
    // The ground state a TM request of this frame chose, entered once the current state's OnExits ran.
    std::variant<std::monostate, st::IdleData, st::RunEnterData, st::JumpLandData, st::JumpLandIdleData,
                 st::AnimMotionData, st::MeleeLandData, st::MeleeLandIdleData, st::JumpDodgeLandRequest,
                 st::RollRequest, st::HitReactRequest, st::ReactRecoverRequest>
        next;
    uint32_t nextIdleClass = st::kIdleClass;
    // HeroStateAlertedIdle (State::Idle with its four overrides, msm2/state_alerted_idle.h): the Idle entered while the attitude was 1 or 2; its two words.
    bool alertedIdle = false;
    uint32_t alertedChecked = 0;
    uint8_t alertedPresent = 0;

    const GroundFrame* f = nullptr;
    GroundHost* h = nullptr;

    Impl(SwingAnim& a, HostMover& m, HostRun& r, uint32_t (&g)[4])
        : anim(a), graph(a.heroGraph()), hm(m), run(r), rng(g) {}

    msm2::mover::MoverStandard& mv() { return *hm.mover; }
    const st::MoverStandard& smv() const { return *reinterpret_cast<const st::MoverStandard*>(hm.mover); }
    st::TransitionManager& tm() { return *f->tm; }
    uint32_t gaitHash(int32_t index) const { return run.tuning().gaitHash(index); }
    float now() const { return float(f->now); }

    RunFrame runFrame() const {
        return {f->now, f->dt, f->frameDt, f->camera, f->tm, f->input, f->inputHost, f->aim, f->tracker, f->lock,
                f->aimType, f->macroTime, f->avoid, f->avoidCount};
    }
    const ag::Instance& probe(uint32_t h) const { return *probes.at(h).in; }
    // An opaque clip image standing for a graph instance (hash +0, length +0x400), kept in rollClips by its handle.
    const uint8_t* clipImage(const ag::Instance& in) {
        RollClip& c = rollClips[in.handle];
        const uint32_t hash = in.cls->hash();
        std::memcpy(c.image, &hash, 4);
        std::memcpy(c.image + 0x400, &in.duration, 4);
        c.in = &in;
        return c.image;
    }
    const ag::Instance& clipInstance(const uint8_t* clip) const {
        for (const auto& [h, value] : rollClips)
            if (clip == value.image) return *value.in;
        unhosted("clip not in registry");
    }
    // 0x3256ed0(actor, hash, 0): layer 0's first event of the type, -1 without.
    float actorValue(uint32_t hash) const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return -1.0f;
        const auto e = graph.FirstEvent(*c, hash);
        return e ? e->time : -1.0f;
    }
    bool fall(const Vec3& vel, bool force) { return falling = h->fall(vel, force, false); }
    bool landIdle() const { return state == State::JumpLandIdle || state == State::MeleeLandIdle; }

    struct Requests;
    struct ProcEnv;
    struct DriverEnv;
    struct RunExits;
    struct LandProcEnv;
    struct LandDriverEnv;
    struct LandTransitions;
    struct ChargeEnv;
    struct AlertedEnv;
    struct RollProcEnv;
    struct RollEnv;
    struct AimProcEnv;
    struct AimDriverEnv;
    struct MeleeProcEnv;
    struct MeleeDriverEnv;
    struct DodgeLandProcEnv;
    struct DodgeLandDriverEnv;
    struct DodgeLandFrameEnv;
    struct DodgeRollProcEnv;
    struct DodgeRollAir;
    struct DodgeRollEnv;
    struct HitProcEnv;
    struct HitDriverEnv;
    struct RecoverProcEnv;
    struct RecoverDriverEnv;

    void idleEnter(const st::IdleData& data, uint32_t cls);
    void idleExit();
    void idleUpdate();
    void landIdleEnter(const st::JumpLandIdleData& data);
    void meleeIdleEnter(const st::MeleeLandIdleData& data);
    void dodgeLandEnter(const st::JumpDodgeLandRequest& data);
    // The hero's HeroDodgeConfig (0x1086810's entries).
    const st::DodgeJumpEntry& dodgeEntry(uint8_t type) const {
        return static_cast<const st::DodgeJumpEntry&>(anim.heroDodgeConfig().entry(type));
    }
    void rollEnter(const st::AnimMotionData& data);
    void rollExit();
    void rollUpdate();
    void rollEvents();
    void dodgeRollEnter(const st::RollRequest& r);
    void dodgeRollUpdate();
    void dodgeRollExit();
    void hitEnter(const st::HitReactRequest& r);
    void hitUpdate();
    void hitExit();
    void recoverEnter(const st::ReactRecoverRequest& r);
    void recoverUpdate();
    void recoverExit();
    // 0x14563e0(actor, window, 0): the window from layer 0's clip events (JumpDodgeLand's FillWindow).
    void fillWindow(st::TransitionWindow& w);
    // The active state's OnExits for a transition its CheckTransitions did not take (TransitionHitReact).
    void leaveActive();
    bool enterNext();
};

// TransitionIdle, TransitionRun and PathBlockedStop on the host TM: a request for Idle or Run becomes `next`.
struct HostGround::Impl::Requests final : st::TransitionIdleEnv, st::TransitionRunEnv, st::PathBlockedEnv,
                                           st::TmAimIdleEnv {
    Impl& m;
    explicit Requests(Impl& i) : m(i) {}

    bool idle(const st::TransitionIdleArgs& a) { return st::TransitionIdle(a, uint32_t(m.tm().f7c0), kIdleTypeId, *this); }
    bool run(const st::TransitionRunArgs& a) { return st::TransitionRun(a, m.tm(), kStickMin, *this); }
    // vf+0x70 TransitionRun(mode, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
    bool runRequest(int32_t mode) {
        return run({mode, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f});
    }
    bool blockedStop(bool stick, const Vec3* dir) { return st::PathBlockedStop(m.tm(), stick, dir, kStickMin, *this); }
    // TM +0x298 0x110f3c0(anim, force): HeroStateAimModeIdle.
    bool aimIdle(uint32_t anim, bool force) {
        return st::TransitionAimModeIdle(m.tm(), m.f->aimType, anim, force, kStickMin, kAimModeIdleTypeId, *this);
    }
    // The state machine's request stamps the base data with the actor: +0x05 its position, +0x22 the packed yaw of
    // its forward (falls_landings idle_denter: 4 of 4 entries).
    void stamp(st::IdleData& d) const {
        const Mat4& a = m.hm.actor;
        const Vec3 pos{a.r[3].x, a.r[3].y, a.r[3].z};
        std::memcpy(d.base05, &pos, 12);
        d.base05[0x22 - 5] = msm2::YawToByte({a.r[2].x, a.r[2].y, a.r[2].z});
    }

    // TransitionIdleEnv
    bool TmA0(uint32_t) override { return false; }        // TM +0x2a0: no emote on the host
    bool Alerted() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool TmA298(uint32_t anim, bool force) override { return aimIdle(anim, force); }
    bool Gate() override { return sf(kStickMin) < sf(m.tm().f7d4) && StickGate({}); }  // 0x1138320: the stick pushed
    float TrackerCharge() override { return m.f->tracker->charge; }
    bool InChargeJump() override { return m.state == State::IdleChargeJump; }
    const int32_t* CombatStance() override { return &m.f->attitude; }  // Hero::Attitude [cache+0x2a8] +0x50
    bool HasGoto() override { return false; }
    uint8_t GotoStance() override { unhosted("goto stance without a goto driver"); }
    bool GotoDone() override { unhosted("goto without a goto driver"); }
    bool Request(uint32_t cls, const st::IdleData& data) override {
        st::IdleData d = data;
        stamp(d);
        m.next = d;
        m.nextIdleClass = cls;
        return true;
    }

    // TmAimIdleEnv
    bool CombatBlocks() override { return false; }  // [cache+0xd0] 0x115bac0: no combat action on the host
    bool InAimModeIdle() override { return m.state == State::AimModeIdle; }
    bool Request(const st::IdleData& data) override {
        st::IdleData d = data;
        stamp(d);
        m.next = d;
        m.nextIdleClass = st::kAimModeIdleClass;
        return true;
    }

    // TransitionRunEnv
    bool MoverHeld() override { return m.mv().pubMode == 1; }
    const int32_t* StopTarget() override { return nullptr; }  // no component 0xb1f8210 on the hero
    bool StickGate(const Vec3&) override { return true; }      // 0x144ec00: true without a look component target
    bool HasGraph() override { return true; }
    uint32_t GraphTag(uint32_t hash) override { return m.graph.Tag(hash); }
    // 0x13020c0(data, the actor's forward, 0x28a8970([cache+0x100] +0x88): no platform entity on the host), decoded as
    // Run's OnEnter does (0x1301e00; 0x35365e0 without an entity keeps it).
    Vec3 ForcedDir() override {
        const Mat4& a = m.hm.actor;
        return msm2::UnitVectorUnpack(msm2::UnitVectorPack({a.r[2].x, a.r[2].y, a.r[2].z}));
    }
    bool Request(const st::RunEnterData& data) override {
        m.next = data;
        return true;
    }

    // PathBlockedEnv
    bool PathProbe(Vec3*, Vec3*) override { return false; }  // STAND-IN: tracker path probe 0xf31740 not hosted
    bool Idle(const st::TransitionIdleArgs& a) override { return idle(a); }
};

struct HostGround::Impl::ProcEnv final : st::IdleProcEnv {
    Impl& m;
    explicit ProcEnv(Impl& i) : m(i) {}

    void InitProcessor() override {}
    void SetProcFlags(uint32_t) override {}
    void SubscribeEvent() override {}  // the host delivers IdleEvent after the graph advance
    void BaseOnEnter() override { m.procEnter = m.f->now; }
    void BaseOnExit() override {}
    void IsClass() override {}
    void Hook320(bool) override {}  // no [cache+0x320] on the host
    // 0x3674d60 without an entity at +0x11: the packed yaw +0x22.
    Vec3 DataFacing(const st::IdleData& d) override { return msm2::ByteToYawDir(d.base05[0x22 - 5]); }
    // 0x3258070(actor, anim, 1): the actor's anim set has the class; the host's set is the hero graph's.
    bool IsFidgetClip(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }
    uint32_t Random() override { return msm2::anim::Xorshift128(m.rng); }
    uint32_t GlobalTag(int32_t i) override { return m.gaitHash(i); }
    void TraversalEvent(uint32_t) override {}  // STAND-IN: [cache+0x1f0] hero graph not hosted
    uint32_t CombatHandle() override { return 0; }  // no combat component [cache+0xd0]
    void Lock60Set() override { msm2::abilitylock::Release(*m.f->lock, 1, 3); }  // Idle1360320: lock vf11
    bool Lock60Has(uint32_t bit) override { return msm2::abilitylock::Locked(*m.f->lock, bit, m.f->now); }
    void CameraTag(uint32_t) override {}  // STAND-IN: MSM2's camera hint [cache+0x98] +0x6c
    void Clear2d8() override {}           // no [cache+0x2d8] on the host
    void MoverLimits(float a, float b, float c) override { m.mv().facingRates = {a, b, c}; }  // 0x3514e50
    void MoverFlags(bool set) override {
        uint32_t& f = m.mv().flags2;
        f = set ? f | 0xa0 : f & ~0xa0u;
    }
    void MoverHold() override {
        if (!m.mv().active) msm2::mover::Hold(m.mv(), m.hm);
    }
    bool Busy2b8() override { return false; }  // no wall contact component [cache+0x2b8]
    bool Global9937b60() override { return true; }  // STAND-IN until the dev take's idle_global: no fidgets
    bool CombatBusy() override { unhosted("combat fidget"); }
    bool CombatCombo() override { unhosted("combat fidget"); }
    void CombatPlayed() override { unhosted("combat fidget"); }
    bool CombatAltFidget(uint32_t*) override { unhosted("combat fidget"); }
    bool Combat115b5a0() override { return false; }  // 0x115b5a0: no active combat action
    int32_t TraversalF50() override { unhosted("combat mode"); }
    void CombatMode(int32_t mode) override { m.combatMode = mode; }
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    int32_t FidgetIndex(uint32_t, int32_t) override { unhosted("fidget pick"); }
    int32_t FidgetVariants(uint32_t, uint8_t*) override { unhosted("fidget pick"); }
    void SetPlaying(uint32_t) override {}  // 0x119e380: the processor base's clip bookkeeping, read by nothing hosted
    bool AnimOverride() override { return false; }  // no [cache+0xa8] forced anim object on the host
    const uint8_t* IdleTimesBlock() override { return reinterpret_cast<const uint8_t*>(kFidgetData); }

    bool HasGraph() override { return true; }
    uint32_t GraphTag(uint32_t hash) override { return m.graph.Tag(hash); }
    void SetGraphVar(uint32_t hash, uint32_t v) override { m.graph.SetTag(hash, v); }
    void SetGraphInt(uint32_t hash, uint32_t v) override { m.graph.SetVarInt(hash, int32_t(v)); }
    void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    void SetGraphTime(float) override { unhosted("0x28ce770 layer phase (random start)"); }
    void GraphRestart() override { m.graph.Restart(0); }
    bool GraphA0() override { return true; }  // graph +0xa0 bit 0: the graph runs
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    bool GraphNearEnd() override { return m.graph.NearEnd(0.1f, 0); }
    int32_t GraphVar158(uint32_t hash) override { return int32_t(m.graph.Tag(hash)); }  // the actor tag set +0x158
    void Graph74(uint32_t, uint32_t) override {}  // STAND-IN: graph +0x74 request flags not in the graph port
    uint32_t Layer0Class() override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? c->cls->hash() : 0;
    }
    bool Layer0Range(float r[4]) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return false;
        r[0] = c->window.phase, r[1] = c->window.lo, r[2] = c->window.hi, r[3] = c->window.frac;
        return true;
    }
    uint32_t Request(uint32_t anim, float blend) override { return m.graph.Request(anim, blend); }
    bool Instance(uint32_t h) override { return m.graph.ByHandle(h) != nullptr; }
    void InstFlag(uint32_t h, uint32_t hash) override {
        m.graph.HandleInstance(h);
        m.graph.SetInstanceFlag(hash);
    }
    uint32_t GraphClip(uint32_t anim) override {
        if (!m.graph.data().classes.count(anim)) return 0;
        const ag::Instance& in = m.graph.Probe(anim);
        m.probes[in.handle] = {anim, &in};
        return in.handle;
    }
    bool ClipValid(uint32_t h) override { return h && m.probes.count(h); }  // 0x28d7b40: the host's groups resolve
    // 0x28db050(instance, deg, 0xb26c1350): the handle's class probed again with the variable set. The host graph
    // has one variable set; the turn's request reads the same value from vf23.
    void ClipAngle(uint32_t h, float deg) override {
        Impl::Clip& c = m.probes.at(h);
        m.graph.SetVar(0xb26c1350, deg);
        c.in = &m.graph.Probe(c.cls);
    }
    float ClipRange(uint32_t h, uint32_t key) override {
        const auto e = m.graph.FirstEvent(m.probe(h), key);
        return e ? e->time : -1.0f;
    }
    bool ClipEvent(uint32_t h, uint32_t key, uint32_t* start, uint8_t* e138) override {
        if (key != kAllowRun) unhosted("ClipEvent of another payload");
        const auto e = m.graph.FirstEvent(m.probe(h), key);
        if (!e) return false;
        std::memcpy(start, &e->time, 4);
        const uint32_t* v = e->ev->Field(kEnableIntros);
        *e138 = uint8_t(v ? *v : 0);
        return true;
    }
    void ReleaseClip(uint32_t h) override { m.probes.erase(h); }
    bool NoBlend() override { return false; }  // 0x14cea00(0xb26b150): no blend override set

    bool HasIk() override { return false; }  // STAND-IN: leg IK [cache+0x318] not hosted
    bool IkChainOn(uint32_t) override { unhosted("leg IK"); }
    void IkChainOff(uint32_t) override { unhosted("leg IK"); }
    void IkChainSet(uint32_t, uint32_t) override { unhosted("leg IK"); }
    void IkPelvis(bool) override { unhosted("leg IK"); }
    const st::MoverStandard& Mover() override { return m.smv(); }

    bool MessageField(uint32_t hash, void* dst, uint32_t size) override {
        const auto it = m.msg.find(hash);
        if (it == m.msg.end()) return false;
        if (it->second.size() != size) unhosted("message member read at another size");
        std::memcpy(dst, it->second.data(), size);
        return true;
    }
    // 0x3674ba0: Motion and Facing move the mover (MoverStandard_Move with turn = snap), Facing alone turns it
    // (0x35144f0), neither holds it (0x3514aa0).
    void MessageBase(uint8_t snap) override {
        Vec3 disp, facing;
        const bool motion = MessageField(0xcb86ef8f, &disp, 12), face = MessageField(0xb37847ee, &facing, 12);
        if (face && motion)
            msm2::mover::Move(m.mv(), disp, facing, snap != 0, false, m.hm);
        else if (face)
            msm2::mover::Face(m.mv(), facing, snap != 0, m.hm);
        else
            msm2::mover::Hold(m.mv(), m.hm);
    }
    void LookClamp(float, float, float, float, float* yaw, float* pitch) override {
        *yaw = *pitch = 0.0f;  // STAND-IN: 0x1459690 needs the hero's aim bones (AimSplit), not hosted
    }
    const Mat4* ActorMatrix() override { return &m.hm.actor; }

    float Vf24(const Vec3& dir) override { return st::IdleProcFacingAngle(dir, *this); }
    uint32_t Vf25(int32_t mode) override;
    float Vf26(int32_t mode) override {
        return m.state == State::AimModeIdle ? st::AimModeIdleProcBlend(mode, kGameTimeScale) : st::IdleProcBlend(m.p);
    }
    void Vf27(float start) override { st::IdleProcPlay(m.p, start, *this); }
    void Vf28() override;
    void Vf29(float* a, float* b, float* c, float* d) override;
    void Vf30() override {}  // 0x1361910 writes the combat component only
    void Vf32() override;
    void Vf22(float dt) override { st::IdleProcVf22(m.p, dt, *this); }
    void Vf23(const Vec3& dir) override { st::IdleProcVf23(dir, *this); }
};

struct HostGround::Impl::DriverEnv final : st::IdleDriverEnv {
    Impl& m;
    ProcEnv& proc;
    Requests& req;
    uint64_t building = 0;  // the type of the message being built
    DriverEnv(Impl& i, ProcEnv& p, Requests& r) : m(i), proc(p), req(r) {}

    void InitDriver() override {}
    uint64_t MessageType(uint32_t desc) override { return desc; }
    void Subscribe(uint32_t, uint32_t) override {}  // the stance events come from combat, not hosted
    void BaseOnEnter() override {
        m.drvEnter = m.f->now;
        m.msgTime = -1.0f;
    }
    void BaseOnExit() override {}
    void Combat870(int32_t) override {}  // STAND-IN: [cache+0xd8] +0x870
    void GraphHold(bool held) override { m.graph.flags48 = held ? m.graph.flags48 | 2 : m.graph.flags48 & ~2u; }
    uint8_t* LookFlags() override { return &m.look; }
    void LookRefreshTarget() override {}  // STAND-IN: 0xf69f40 look target
    uint32_t GlobalTag(int32_t i) override { return m.gaitHash(i); }
    void Component54Release() override { unhosted("the 0xb223640 component (the [cache+0x1a0] effect)"); }

    Vec3 GraphRoot() override { return Layer0FrameRoot(m.anim, m.graph).t; }  // graph +0x54c
    Vec3 ActorScale() override { return {1.0f, 1.0f, 1.0f}; }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    uint32_t GraphTag(uint32_t hash) override { return m.graph.Tag(hash); }
    // 0xf0c660(actor, &dist, &h, 1.0, 0.5): drop_edge on the hero's DropoffHunter.
    bool DropEdge() override {
        const msm2::Vec4 p = m.hm.actor.r[3];
        float dist, height;
        return msm2::dropoff::drop_edge(*m.f->dropoff, {p.x, p.y, p.z}, 1.0f, 0.5f, &dist, &height);
    }
    bool GraphFacing(const Vec3& facing, Vec3* dir) override {
        msm2host::GraphFacing w{m.anim, m.graph, m.hm.actor, m.f->dt};
        return msm2::anim::RequestFacing(msm2::wallrun::FacingRequest{facing, 100000.0f, 0.0f, 1e30f, 0, 1, 1}, dir, w);
    }
    void MessageSet(uint32_t hash, const void* v, uint32_t size) override {
        const uint8_t* b = static_cast<const uint8_t*>(v);
        m.msg[hash].assign(b, b + size);
    }

    void MessageBegin(uint64_t type) override {
        m.msg.clear();
        building = type;
    }
    void SendMessageA() override {
        m.msgTime = m.now();
        if (building == m.d.moveType) st::IdleProcMessage(m.p, proc);
    }
    void Vf19(float dt) override;
    bool Has1a0() override { return false; }  // STAND-IN: [cache+0x1a0] effect not hosted
    bool TmCharging() override { unhosted("TM vf+0x6a8 without the [cache+0x1a0] effect"); }
    void Toggle1a0(bool) override { unhosted("the [cache+0x1a0] effect"); }
    bool HasTracker() override { return true; }
    float TrackerCharge() override { return m.f->tracker->charge; }
    float CameraStickX() override { return m.f->camTurnX; }
    float CameraStickY() override { return m.f->camTurnY; }
    void LookUpdate() override {
        if (m.look & 0x10) unhosted("look +0x1b4 bit 4 (HostAim has bit 5 only)");
        m.f->aim->flag((m.look & 0x20) != 0);
        m.f->aim->update({m.f->dt, m.hm.actor, m.f->camera, m.f->input, m.f->inputHost});
    }
    float LookYaw() override { return m.f->aim->yaw(); }
    float LookPitch() override { return m.f->aim->pitch(); }
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    void GraphUpdate() override {}  // STAND-IN: 0x28ce350 forced graph evaluation
    msm2::Quat MoverTurn() override { return msm2::mover::RiderRotation(m.mv(), m.hm); }
    float TimeSinceMessage() override { return m.msgTime == -1.0f ? 1e6f : float(m.f->now - double(m.msgTime)); }
    Vec3 MoverFacing() override { return m.mv().facing; }
    const Mat4* ActorMatrix() override { return &m.hm.actor; }
    void UpdateDirection(const Vec3&) override {}  // network replication only
    void UpdateTime() override {}
    void SendUpdate() override { m.msgTime = m.now(); }

    // The TM slots vf20 tries, in its order; the ones the host does not run decline.
    bool Tm(uint32_t vf) override {
        switch (vf) {
            case 0xb0: return m.h->fall({0.0f, 0.0f, 0.0f}, false, false);
            case 0x3e0: return m.h->webZip(2, 0);
            case 0x6b0: return m.h->perch();
            case 0x2a8: return m.h->groundJump(3, 0x22, 0.2f);
            case 0xc8: return m.h->roll(0.2f, 0);
            case 0x6b8: return m.h->beamMove(0);
            case 0x640: return m.h->wallEngage();
            case 0x298: return req.aimIdle(0x1622dd14, false);
            case 0x170: return m.h->melee();
            case 0x260: return m.h->webLineFire();
            case 0x688: return m.h->weaponFire();
            default: return false;
        }
    }
    bool Tm113b030() override { return false; }  // no [cache+0xc0] state 0xb256be0 on the host
    bool Tm113b8b0() override { return false; }
    bool Tm113b4e0() override { return false; }
    bool TmRun(uint32_t mode) override { return req.runRequest(int32_t(mode)); }
    bool TmRunFacing(const Vec3* facing) override { return req.blockedStop(false, facing); }  // vf+0x88(0, facing)
    // vf+0x68 TransitionIdle(1, 0, 0, 1, anim, 0, 1.0, 0, 1, 0, 0, 0.0, 0)
    bool TmIdle(uint32_t anim) override {
        return req.idle({true, false, false, true, anim, nullptr, 1.0f, false, true, false, false, 0.0f, false});
    }
    bool TmStrafeStand(bool) override { return false; }
    bool Alerted() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    int32_t CombatStance() override { return m.f->attitude; }  // Hero::Attitude [cache+0x2a8] +0x50
    bool HoldButton() override { return false; }    // [cache+0x2c0] +0x174: 0 on MSM2's flat take
    float ProcTimeInPhase() override { return m.graph.LayerTime(0); }
    bool Vf20() override;
    bool Vf21() override;
    bool Vf22() override;
    bool Vf23() override;
};

struct HostGround::Impl::LandProcEnv final : st::JumpLandIdleProcEnv {
    Impl& m;
    ProcEnv& base;
    LandProcEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void IdleOnEnter(const st::JumpLandIdleData& data) override { st::IdleProcOnEnter(m.p, data.idle, base); }
    void IdleReset() override { st::IdleProcReset(m.p, kIdleGlobals, base); }
    void IdleOnExit() override { st::IdleProcOnExit(base); }
    uint32_t IdleAnim(uint32_t arg) override { return st::IdleProcAnim(m.p, int32_t(arg), base); }
    void IdleEvent() override { st::IdleProcLook(m.p, base); }
    bool Flag(uint32_t bit) override { return (m.flags & bit) != 0; }
    void SetFlag(uint32_t bit) override { m.flags |= bit; }
    void ClearFlag(uint32_t bit) override { m.flags &= ~bit; }
    float RunLandMaxFall() override {
        const auto& limits = m.run.tuning().landLimits;
        if (!limits) unhosted("landing requires a TSRN0002 snapshot");
        return limits->fall;
    }
    void SetGraphVar(uint32_t key, uint32_t value) override { m.graph.SetTag(key, value); }
    bool GraphHas(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    void ClipFlag() override {
        if (m.graph.LayerInstance(0)) m.graph.SetInstanceFlag(0x5398d53b);
    }
    int32_t Mode2a8() override { return 0; }  // no combat stance component on the host
    void Blend2a8() override { unhosted("landing combat stance blend"); }
    void MoverStop() override { msm2::mover::Hold(m.mv(), m.hm); }
    bool StickMag(float* mag) override {
        float height;
        const auto& p = m.hm.actor.r[3];
        return msm2::dropoff::drop_edge(*m.f->dropoff, {p.x, p.y, p.z}, 2.0f, 11.5f, mag, &height);
    }
    const Mat4& Transform() override { return m.hm.actor; }
    void GraphRoot(msm2::Quat* q, Vec3* t) override {
        const auto root = Layer0FrameRoot(m.anim, m.graph);
        *q = root.q;
        *t = root.t;
    }
    void Move(const Vec3& disp, const Vec3& facing) override { msm2::mover::Move(m.mv(), disp, facing, false, false, m.hm); }
};

// HeroStateMeleeLandIdle's processor calls (vf10 0x124f690, vf11 0x124f6c0, vf25 0x124f760, vf32 0x124f730; its vf13
// jumps to JumpLandIdle's).
struct HostGround::Impl::MeleeProcEnv final : st::MeleeLandIdleProcEnv {
    Impl& m;
    ProcEnv& base;
    MeleeProcEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void LandReset() override {
        LandProcEnv env(m, base);
        st::JumpLandIdleProcReset(m.landP, env);
    }
    void LandOnEnter(const st::MeleeLandIdleData& data) override {
        LandProcEnv env(m, base);
        st::JumpLandIdleProcOnEnter(m.landP, data.land, env);
    }
    uint32_t GraphTag(uint32_t hash) override { return m.graph.Tag(hash); }  // 0x28f3ac0(graph +0x158), 0x28cc260's
    uint32_t IdleAnim(int32_t mode) override { return st::IdleProcAnim(m.p, mode, base); }
    uint32_t LandAnim(int32_t mode) override {
        LandProcEnv env(m, base);
        return st::JumpLandIdleProcAnim(m.landP, uint32_t(mode), env);
    }
    void SetGraphVar(uint32_t hash, uint32_t v) override { m.graph.SetTag(hash, v); }
};

struct HostGround::Impl::ChargeEnv final : st::IdleChargeJumpEnv {
    Impl& m;
    ProcEnv& base;
    ChargeEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void IdleReset() override { st::IdleProcReset(m.p, kIdleGlobals, base); }
    void IdleOnEnter(const st::IdleData& data) override { st::IdleProcOnEnter(m.p, data, base); }
    void SetGraphVar(uint32_t key, uint32_t value) override { m.graph.SetTag(key, value); }
    bool HasCombat() override { return false; }  // no combat component on the host
    void CombatFlag() override { unhosted("charged Idle combat flag without a combat component"); }
    uint8_t GraphHas(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }
    uint32_t IdleAnim(int32_t mode) override { return st::IdleProcAnim(m.p, mode, base); }
    void PhaseBegin(float) override {}  // 0x29ba030: host invokes this batch once at its frame dt
    void Update(float dt) override { st::IdleProcUpdate(m.p, dt, base); }
    void CombatMode() override { st::IdleProcCombatMode(m.p, base); }
    uint32_t CombatHandle() override { return base.CombatHandle(); }
    void Times(float* from, float* to) override { base.Vf29(nullptr, nullptr, from, to); }
    uint32_t Random() override { return base.Random(); }
    void LegIk() override { st::IdleProcLegIk(m.p, base); }
    bool IdleExit(uint32_t anim) override {
        Requests req(m);
        return req.idle({true, false, false, true, anim, nullptr, 1.0f, false, true, false, false, 0.0f, false});
    }
};

// HeroStateAlertedIdle's processor overrides over Idle's.
struct HostGround::Impl::AlertedEnv final : st::AlertedIdleEnv {
    Impl& m;
    ProcEnv& base;
    AlertedEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void IdleReset() override { st::IdleProcReset(m.p, kIdleGlobals, base); }
    void IdleOnEnter(const st::IdleData& data) override { st::IdleProcOnEnter(m.p, data, base); }
    void SetGraphVar(uint32_t key, uint32_t value) override { m.graph.SetTag(key, value); }
    bool HasCombat() override { return false; }  // no [cache+0xd0] component on the host (as the charged Idle's)
    void CombatFlag() override { unhosted("AlertedIdle's flag on [cache+0xd0]"); }
    uint8_t GraphHas(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }
    uint32_t IdleAnim(int32_t mode) override { return st::IdleProcAnim(m.p, mode, base); }
    void IdleTimes(float* a, float* b, float* c, float* d) override { st::IdleProcTimes(a, b, c, d, base); }
};

void HostGround::Impl::ProcEnv::Vf29(float* a, float* b, float* c, float* d) {
    if (m.state == State::Idle && m.alertedIdle) {
        AlertedEnv env(m, *this);
        st::AlertedIdleTimes(a, b, c, d, env);
        return;
    }
    st::IdleProcTimes(a, b, c, d, *this);
}

bool HostGround::Impl::DriverEnv::Vf22() {
    if (m.state != State::IdleChargeJump) return st::IdleDriverStance(m.d, m.p, *this);
    ChargeEnv env(m, proc);
    return st::IdleChargeJumpStance(m.d, env);
}

// HeroStateAimModeIdle's processor overrides over Idle's.
struct HostGround::Impl::AimProcEnv final : st::AimModeIdleProcEnv {
    Impl& m;
    ProcEnv& base;
    AimProcEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void IdleOnEnter(const st::IdleData& d) override { st::IdleProcOnEnter(m.p, d, base); }
    void IdleOnExit() override { st::IdleProcOnExit(base); }
    // HeroWeaponManager [cache+0xd0] +0x87c / +0x880 / +0x884 / +0x888: no hosted reader (camera mode select's weapon
    // queries answer none).
    void CombatSet888(uint8_t) override {}
    void CombatAim(int32_t) override {}
    void CombatAimEnd() override {}
    bool HasGraph() override { return true; }
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    bool Layer0Instance() override { return m.graph.LayerInstance(0); }
    void InstFlag(uint32_t hash) override { m.graph.SetInstanceFlag(hash); }
    bool HasCombat() override { return true; }
    bool WeaponFiring() override { return false; }  // 0x115c720: no HeroWeaponStateFiring on the host hero
    bool IsClip(uint32_t anim) override { return base.IsFidgetClip(anim); }  // 0x3258070(actor, anim, 1)
};

// HeroStateAimModeIdleLocal's overrides over Idle's driver.
struct HostGround::Impl::AimDriverEnv final : st::AimModeIdleDriverEnv {
    Impl& m;
    DriverEnv& base;
    Requests& req;
    AimDriverEnv(Impl& i, DriverEnv& b, Requests& r) : m(i), base(b), req(r) {}
    void IdleOnEnter(const st::IdleData& d) override { st::IdleDriverOnEnter(m.d, d, base); }
    // [[cache+0xd0]+0x1c], the weapon manager's handle: only vf19 resolves it, and AimModeIdle's batches run no vf19.
    uint32_t CombatHandle() override { return 0; }
    void TargetTick() override {}  // 0xfc6450: nothing without the lock-on's [cache+0x208] +0x320
    void IdleMotion(float) override { unhosted("AimModeIdle vf19 (its batches run no phase A)"); }
    bool CombatResolve(uint32_t) override { unhosted("AimModeIdle vf19"); }
    bool CombatAction() override { unhosted("AimModeIdle vf19"); }
    bool ActionAims() override { unhosted("AimModeIdle vf19"); }
    Vec3 Vf24() override { unhosted("AimModeIdle vf24 (vf19 only)"); }
    void MessageSet(uint32_t hash, const void* v, uint32_t size) override { base.MessageSet(hash, v, size); }
    bool WeaponReady() override { return true; }  // 0x115e000: no HeroWeaponStateFiring on the host hero
    bool IdleTransitions() override { return st::IdleDriverTransitions(base); }
    bool TmRun() override { return req.runRequest(2); }
    int32_t AimType() override { return m.f->aimType; }
    float TimeInState() override { return base.TimeInState(); }
    int32_t CombatStance() override { return base.CombatStance(); }
    bool GraphHas(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }  // 0x28cd810
    // vf+0x68 TransitionIdle(1, 0, 0, anim != 0, anim, null, 1.0, 0, 0, 0, 0, 0.0, 0)
    bool TmIdle(uint32_t anim) override {
        return req.idle({true, false, false, anim != 0, anim, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
};

bool HostGround::Impl::DriverEnv::Vf20() {
    if (m.state != State::AimModeIdle) return st::IdleDriverTransitions(*this);
    AimDriverEnv env(m, *this, req);
    return st::AimModeIdleDriverTransitions(env);
}

bool HostGround::Impl::DriverEnv::Vf21() {
    if (m.state != State::AimModeIdle) return st::IdleDriverRunExit(m.d, m.p, *this);
    AimDriverEnv env(m, *this, req);
    return st::AimModeIdleDriverExit(env);
}

// HeroStateJumpDodgeLand (processor 0x5456250, driver 0x5456378): Idle with the overrides of state_jump_dodge_land.h.
// No targets on the host (request +0x40 is 0): the target start / focus / end and the aim lock stay idle.
struct HostGround::Impl::DodgeLandProcEnv final : st::JumpDodgeLandProcEnv {
    Impl& m;
    ProcEnv& base;
    DodgeLandProcEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    // 0x1360320 on the request's first 0x40 bytes, an IdleData (0x12e15a0 builds it on Idle's 0x1361be0).
    void IdleOnEnter(const st::JumpDodgeLandRequest& d) override {
        st::IdleProcOnEnter(m.p, reinterpret_cast<const st::IdleData&>(d), base);
    }
    void IdleOnExit() override { st::IdleProcOnExit(base); }
    uint32_t HandleValue(const uint8_t* h) override {
        uint32_t v;
        std::memcpy(&v, h, 4);
        return v;
    }
    uint8_t* Traversal2d8() override { return nullptr; }  // no [cache+0x2d8] on the host
    uint32_t Anim(int32_t mode) override { return base.Vf25(mode); }
    // STAND-IN: 0x3b5ec0's actor component 0xad68900 (the landing clip's pose info) is not hosted.
    void ActorAnim(uint32_t) override {}
    void SetMacro(uint32_t flag) override { m.flags |= flag; }
    void ClearMacro(uint32_t flag) override { m.flags &= ~flag; }
    void MoverLimits(float a, float b, float c) override { m.mv().facingRates = {a, b, c}; }  // 0x3514e50
    uint32_t Layer0Class() override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? c->cls->hash() : 0;
    }
    uint32_t ComponentHandle() override { return 0; }
    uint64_t Entity(uint32_t h) override {
        if (h) unhosted("JumpDodgeLand: a dodge target");
        return 0;
    }
    bool TargetStart(uint64_t, uint32_t, uint32_t) override { unhosted("JumpDodgeLand: a dodge target"); }
    void TargetFocus(uint32_t) override { unhosted("JumpDodgeLand: a dodge target"); }
    void DodgeContinue() override { m.h->dodgeContinue(); }
    uint8_t* TargetComponent(uint64_t) override { unhosted("JumpDodgeLand: a dodge target"); }
    void TargetMode(uint8_t*, uint32_t) override { unhosted("JumpDodgeLand: a dodge target"); }
    bool HasTargetControl() override { return false; }
    void TargetUnfocus() override { unhosted("JumpDodgeLand: a dodge target"); }
    void TargetEnd() override { unhosted("JumpDodgeLand: a dodge target"); }
    const st::DodgeJumpEntry& Entry(uint8_t type) override { return m.dodgeEntry(type); }
};

uint32_t HostGround::Impl::ProcEnv::Vf25(int32_t mode) {
    if (m.state == State::JumpDodgeLand) {  // vf25 0x12e14a0
        DodgeLandProcEnv env(m, *this);
        return st::JumpDodgeLandProcAnim(m.dodgeP, env);
    }
    if (m.state == State::AimModeIdle) {
        AimProcEnv env(m, *this);
        return st::AimModeIdleProcAnim(m.p, mode, env);
    }
    if (m.state == State::IdleChargeJump) {
        ChargeEnv env(m, *this);
        return st::IdleChargeJumpAnim(m.chargeP, mode, env);
    }
    if (m.state == State::Idle && m.alertedIdle) {
        AlertedEnv env(m, *this);
        return st::AlertedIdleAnim(&m.alertedChecked, &m.alertedPresent, mode, env);
    }
    if (m.state == State::MeleeLandIdle) {
        MeleeProcEnv env(m, *this);
        return st::MeleeLandIdleProcAnim(m.meleeP, mode, env);
    }
    if (m.state != State::JumpLandIdle) return st::IdleProcAnim(m.p, mode, *this);
    LandProcEnv env(m, *this);
    return st::JumpLandIdleProcAnim(m.landP, uint32_t(mode), env);
}

void HostGround::Impl::ProcEnv::Vf32() {
    if (m.state != State::MeleeLandIdle) return;  // 0x11e9750 (empty) for the others
    MeleeProcEnv env(m, *this);
    st::MeleeLandIdleProcVf32(m.meleeP, env);
}

void HostGround::Impl::ProcEnv::Vf28() {
    if (!m.landIdle()) {
        st::IdleProcLook(m.p, *this);
        return;
    }
    LandProcEnv env(m, *this);
    st::JumpLandIdleProcEvent(m.landP, env);
}

struct HostGround::Impl::LandTransitions final : st::AnimTransitionEnv {
    Impl& m;
    Requests& req;
    LandTransitions(Impl& i, Requests& r) : m(i), req(r) {}
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    bool LayerEnded() override { return !m.graph.Current(0) || m.graph.NearEnd(0.0f, 0); }
    bool ModeB() override { return false; }  // mode 3 at 0xb220430 is outside the host's Peter/Miles modes
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    bool Combat208(bool*, float*, int32_t*) override { return false; }  // no combat target component
    bool IsMelee() override { return false; }
    // HeroStateBaseLocal vf16/vf17 0x119f390/0x119f3a0, inherited by JumpLandIdleLocal.
    uint8_t JumpType() override { return 0; }
    uint32_t JumpFlags() override { return 0xa0; }
    bool Alerted() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool ActionHeld(uint32_t action) override { return m.f->input->analogAbove(action, 0.0f); }
    void TmStamp() override { st::TmSet<float>(m.tm(), 0xb60, m.now()); }
    bool Death() override { return false; }
    bool Swim() override { return m.h->swim(0, false, nullptr); }
    bool Fall(const Vec3& vel, bool force) override { return m.fall(vel, force); }
    bool Parry(bool) override { return false; }
    bool Tm1c0() override { return false; }
    bool Tm688() override { return false; }
    bool Roll(float window, uint32_t flags) override { return m.h->roll(window, flags); }
    bool Melee() override { return false; }
    bool Tm1f8() override { return false; }
    bool Tm170(float) override { return m.h->melee(); }
    bool Tm260() override { return false; }
    bool Tm4b0() override { return false; }
    bool Idle(bool a4) override {
        return req.idle({true, false, a4, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool GroundJump(uint8_t type, uint32_t flags, float window) override {
        return m.h->groundJump(type, flags, window);
    }
    bool WebYank() override { return false; }
    bool WebZip() override { return m.h->webZip(0x22, 0); }
    bool AimPreFire(uint32_t) override { return false; }
    bool Perch() override { return m.h->perch(); }
    bool AimIdle(uint32_t anim) override { return req.aimIdle(anim, false); }
    bool Strafe() override { return false; }
    bool Run(int32_t mode, bool a4) override {
        return st::TransitionRun({mode, false, a4, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f},
                                 m.tm(), kStickMin, req);
    }
    bool StrafeStand(bool) override { return false; }
};

struct HostGround::Impl::LandDriverEnv final : st::JumpLandIdleEnv {
    Impl& m;
    DriverEnv& base;
    Requests& req;
    LandDriverEnv(Impl& i, DriverEnv& b, Requests& r) : m(i), base(b), req(r) {}
    void IdleOnEnter(const st::JumpLandIdleData& data) override { st::IdleDriverOnEnter(m.d, data.idle, base); }
    void IdleOnExit() override { st::IdleDriverOnExit(m.d, base); }
    bool IdleVf23() override { return st::IdleDriverStrafeStand(base); }
    void WindowInit() override { st::TransitionWindowInit(m.landD.window, -1.0f); }
    void Lock60Hold() override { msm2::abilitylock::Add(*m.f->lock, 0, 2, 0.0f, m.f->now); }
    void Lock60Release() override { msm2::abilitylock::Release(*m.f->lock, 0, 2); }
    bool Begin2d8() override { return false; }  // no landing-effect component on the host
    bool HasGraph() override { return true; }
    bool CurrentClip(uint32_t* id) override {
        const auto* c = m.graph.Current(0);
        if (!c) return false;
        *id = c->cls->hash();
        return true;
    }
    float ClipRange(uint32_t key) override {
        const auto* c = m.graph.Current(0);
        if (!c) return -1.0f;
        const auto e = m.graph.FirstEvent(*c, key);
        return e ? e->time : -1.0f;
    }
    void WindowReset() override {
        const auto* c = m.graph.Current(0);
        if (!c) {
            st::TransitionWindowFill(m.landD.window, nullptr, false);
            return;
        }
        st::TransitionWindowClip clip{ClipRange(0x3bff28c9), ClipRange(0x74afcc3f), ClipRange(0xcfa2c928),
                                     ClipRange(0x07eff416), c->duration, {}};
        for (const auto& e : m.graph.EventsOf(*c, 0xad5d536a)) {  // data/re/reflect.tsv: AllowHeroTransitionEvent
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) unhosted("AllowHeroTransitionEvent without AllowedTransitions");
            clip.events.push_back({*mask, e.time});
        }
        st::TransitionWindowFill(m.landD.window, &clip, false);
    }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool GraphA0() override { return m.graph.Current(0) != nullptr; }
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    bool GraphEvent() override {
        const auto* c = m.graph.Current(0);
        return c && (c->flags & 4);  // 0x28cb8c0 reads instance +4 bit 2
    }
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    bool Actor3471260() override { return false; }  // no combat hit-reaction component
    bool End2d8() override { return false; }
    int32_t TrackerMode() override { return msm2::tracker::JumpState(*m.f->tracker); }
    bool AnimTransition(const st::AnimTransitionRequest& q) override {
        LandTransitions env(m, req);
        return st::AnimTransition(m.landD.window, 0xffffffff, &q, 0.2f, m.tm().f7c4, env);
    }
    bool DriverVf20() override { return st::IdleDriverTransitions(base); }
    bool Tm398() override { return false; }
    bool Tm728() override { return false; }
    bool Tm2a8() override { return m.h->groundJump(3, 0x22, 0.2f); }
    bool Tm6f8() override { return false; }
    bool Tm700() override { return m.h->swim(0, false, nullptr); }
    bool TmB0(const Vec3& vel) override { return m.h->fall(vel, false, false); }
    bool Tm7c0() override { return false; }  // slope slide state not hosted
    bool Tm68(uint8_t a, uint8_t b, uint32_t anim) override {
        return req.idle({a != 0, false, false, b != 0, anim, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool Tm70(uint32_t mode) override { return req.runRequest(int32_t(mode)); }
};

struct HostGround::Impl::DodgeLandDriverEnv final : st::JumpDodgeLandDriverEnv {
    Impl& m;
    DriverEnv& base;
    Requests& req;
    DodgeLandDriverEnv(Impl& i, DriverEnv& b, Requests& r) : m(i), base(b), req(r) {}
    void IdleOnEnter(const st::JumpDodgeLandRequest& d) override {
        st::IdleDriverOnEnter(m.d, reinterpret_cast<const st::IdleData&>(d), base);
    }
    void IdleOnExit() override { st::IdleDriverOnExit(m.d, base); }
    const st::DodgeJumpEntry& Entry(uint8_t type) override { return m.dodgeEntry(type); }
    uint64_t ResolveEntity(const uint8_t* h) override {
        uint32_t v;
        std::memcpy(&v, h, 4);
        if (v) unhosted("JumpDodgeLand: a dodge target");
        return 0;
    }
    void AimTarget(uint64_t) override { unhosted("JumpDodgeLand: a dodge target"); }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool BeamMove() override { return m.h->perchForce(); }
    // 0x11a0420(driver, window, mask, null): the landing's transition window, as JumpLandIdle's.
    bool AnimTransition(const st::TransitionWindow& w, uint32_t mask) override {
        LandTransitions env(m, req);
        return st::AnimTransition(w, mask, nullptr, 0.2f, m.tm().f7c4, env);
    }
    void EndCache208() override {}
    void ReleaseAim() override {}
    uint8_t* Mark138() override { return nullptr; }
    const Mat4* ActorMatrix() override { return &m.hm.actor; }
    st::RootMotion FrameRoot() override {
        const auto r = Layer0FrameRoot(m.anim, m.graph);
        st::RootMotion out{};
        out.rot = r.q;
        out.disp = r.t;
        return out;
    }
    // 0xf0cb30: the DropoffHunter's requested direction (+0x438) and its time (+0x444).
    void RequestDirection(const Vec3& v) override { m.h->dropoffDirection(v); }
    // 0x1458ce0(actor, -1, -1): no SyncedAnimManagerGame on the host hero.
    bool MotionBlocked() override {
        struct Env final : st::GroundMotionEnv {
            Impl& m;
            explicit Env(Impl& i) : m(i) {}
            uint64_t SyncedAnim() override { return 0; }
            const msm2::mover::MoverStandard* Mover() override { return &m.mv(); }
            const msm2::dropoff::DropoffHunter* Hunter() override { return m.f->dropoff; }
            bool OwnsHeight(uint64_t) override { unhosted("a synced anim's height"); }
            uint32_t HeightQuery(uint64_t, float) override { unhosted("a synced anim's height"); }
            float HeightResult(uint64_t, uint32_t) override { unhosted("a synced anim's height"); }
            bool DropEdge(float distance, float height) override {
                const msm2::Vec4 p = m.hm.actor.r[3];
                float d, h;
                return msm2::dropoff::drop_edge(*m.f->dropoff, {p.x, p.y, p.z}, distance, height, &d, &h);
            }
        } env(m);
        return st::GroundMotionBlocked(true, -1.0f, -1.0f, env);
    }
    // 0x3093b20 / 0x3505730 on the Idle motion message being built: the field index stands for its name hash.
    int32_t MessageField(uint32_t hash) override { return int32_t(hash); }
    void MessageSet(int32_t index, const Vec3& v) override { base.MessageSet(uint32_t(index), &v, 12); }
};

// JumpDodgeLand's batch bodies 0x12e1f00 (A) and Idle's phase B, over the Idle driver's.
struct HostGround::Impl::DodgeLandFrameEnv final : st::JumpDodgeLandFrameEnv {
    Impl& m;
    DriverEnv& base;
    DodgeLandFrameEnv(Impl& i, DriverEnv& b) : m(i), base(b) {}
    void SetMinTime(float t) override { st::TmSet<float>(m.tm(), 0x9c, 0.2f > t ? 0.2f : t); }  // 0x113a470
    // 0x14563e0(actor, window, 0): the window from the landing clip's events, as JumpLandIdle's WindowReset.
    void FillWindow(st::TransitionWindow& w) override {
        const auto* c = m.graph.Current(0);
        if (!c) {
            st::TransitionWindowFill(w, nullptr, false);
            return;
        }
        const auto range = [&](uint32_t key) {
            const auto e = m.graph.FirstEvent(*c, key);
            return e ? e->time : -1.0f;
        };
        st::TransitionWindowClip clip{range(0x3bff28c9), range(0x74afcc3f), range(0xcfa2c928), range(0x07eff416),
                                      c->duration, {}};
        for (const auto& e : m.graph.EventsOf(*c, 0xad5d536a)) {
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) unhosted("AllowHeroTransitionEvent without AllowedTransitions");
            clip.events.push_back({*mask, e.time});
        }
        st::TransitionWindowFill(w, &clip, false);
    }
    float ActorValue(uint32_t hash) override {
        const auto* c = m.graph.Current(0);
        if (!c) return -1.0f;
        const auto e = m.graph.FirstEvent(*c, hash);
        return e ? e->time : -1.0f;
    }
    float LayerLength() override { return m.graph.LayerDuration(0); }
    void IdlePhaseA(float dt) override { st::IdleDriverPhaseA(m.d, dt, base); }
    void IdlePhaseB(float dt) override { st::IdleDriverPhaseB(m.d, m.p, dt, base); }
};

void HostGround::Impl::DriverEnv::Vf19(float dt) {
    if (m.state != State::JumpDodgeLand) return st::IdleDriverMotion(m.d, m.p, dt, *this);
    DodgeLandDriverEnv env(m, *this, req);
    st::JumpDodgeLandDriverMotion(m.dodgeD, env);  // vf19 0x12e1870
}

bool HostGround::Impl::DriverEnv::Vf23() {
    if (!m.landIdle()) return st::IdleDriverStrafeStand(*this);
    LandDriverEnv env(m, *this, req);
    return st::JumpLandIdleDriverVf23(env);
}

// HeroStateMeleeLandIdleLocal's calls (vf11 0x124f930, vf12 0x124fa90, vf13 0x124fc40). The host runs no melee move:
// MeleeLandIdle is entered with the empty move handle, so the targets and the lock-on target stay 0.
struct HostGround::Impl::MeleeDriverEnv final : st::MeleeLandIdleEnv {
    Impl& m;
    DriverEnv& base;
    Requests& req;
    MeleeDriverEnv(Impl& i, DriverEnv& b, Requests& r) : m(i), base(b), req(r) {}
    void LandOnEnter(const st::MeleeLandIdleData& data) override {
        LandDriverEnv env(m, base, req);
        st::JumpLandIdleDriverOnEnter(m.landD, data.land, env);
    }
    bool LandCheck() override {
        LandDriverEnv env(m, base, req);
        return st::JumpLandIdleCheckTransitions(m.landD, env);
    }
    void LandOnExit() override {
        LandDriverEnv env(m, base, req);
        st::JumpLandIdleDriverOnExit(m.landD, env);
    }
    const st::MeleeMove* Move(uint32_t move) override {
        if (move) unhosted("melee move handle (no melee moves on the host)");
        return nullptr;  // 0xfbe2c0 of the empty handle
    }
    // [cache+0x208], the lock-on, is not hosted: with target 0 and no lock targets 0xfc6630 writes only its
    // +0x2f8..+0x308 and +0xf0 bit 1, which OnExit's 0xfc5da0 clears; no hosted code reads them (run.cpp MeleeEnv).
    void LockOnSet(uint32_t target, float) override {
        if (target) unhosted("melee lock-on target");
    }
    bool TargetActor(uint32_t target) override {
        if (target) unhosted("melee target actor");
        return false;  // 0x28a8970 of the empty handle
    }
    void EffectsTime(float) override { unhosted("melee effects without a target actor"); }
    bool HasLockOn() override { return true; }
    void LockOnClear() override {}
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool JumpPressed() override { return m.f->input->pressed(0xd69724b0, 0.2f); }
    bool Tm148(const st::TransitionWindow&) override { unhosted("melee TM +0x148 without a move target"); }
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    // Actor_FindComponent(HeroStateIdle 0xb2503d0), an exact-class lookup without a null test: the Idle component,
    // not this state's processor.
    int32_t IdleMode() override {
        if (!m.idleMode) unhosted("HeroStateIdle +0x110 before Idle ran (its constructor 0x1361d80 leaves it)");
        return *m.idleMode;
    }
    bool TmIdle() override {
        return req.idle({false, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
};

struct HostGround::Impl::RollProcEnv final : st::AnimMotionProcEnv {
    Impl& m;
    explicit RollProcEnv(Impl& i) : m(i) {}
    void BaseOnEnter() override { m.procEnter = m.f->now; }
    void BaseOnExit() override {}
    void SetGraphVar(uint32_t key, uint32_t value) override { m.graph.SetTag(key, value); }
    void SetGraphFloat(uint32_t key, float value) override { m.graph.SetVar(key, value); }
    void GraphRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); } // 12c4823: default graph blend
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    uint8_t* Mover() override { return reinterpret_cast<uint8_t*>(m.hm.mover); }
    void InitProcessor() override { m.procFlags = 0; }
    void SetFlag(uint32_t bit) override { m.flags |= bit; }
    void ClearFlag(uint32_t bit) override { m.flags &= ~bit; }
    void SetProcFlags(uint32_t bits) override { m.procFlags |= bits; }
    void LandEffect() override { sendActorEvent(0xaf820ebb); }
    void GraphRestart() override { m.graph.Restart(0); }
    void CacheB8() override {} // no combat component at cache+b8
    bool NextIsA(uint32_t) override { return false; } // requested Idle/Run/air states, never Strafe/StrafeStand
    bool HasGraph() override { return true; }
    float GraphTime7a0() override { return m.graph.LayerTime(0); }
    void SetGraphTime(float) override { unhosted("RollLand exit into Strafe"); }
    void Event(uint32_t hash) override { sendActorEvent(hash); }
};

// AnimMotion's opaque clip pointers adapt the selected graph instances; its phases send real mover messages.
struct HostGround::Impl::RollEnv final : st::AnimMotionEnv, st::AnimMotionFrameEnv {
    Impl& m;
    Requests& req;
    RollEnv(Impl& i, Requests& r) : m(i), req(r) {}
    st::Clip clip(const ag::Instance* in) { return in ? m.clipImage(*in) : nullptr; }
    const ag::Instance& instance(st::Clip c) const { return m.clipInstance(c); }
    void BaseOnEnter() override { m.drvEnter = m.f->now; m.msgTime = -1.0f; }
    uint64_t Tag(const char* name) override {
        // 3505f00 returns a descriptor; only message identity is read by this host.
        if (!std::strcmp(name, "HeroStateAnimMotionUpdate")) return 0xe61f7b8b;
        if (!std::strcmp(name, "HeroStateAnimMotionAction")) return 0x39f6c261;
        unhosted("AnimMotion message type");
    }
    uint32_t GraphClip(uint32_t anim) override { const auto& in = m.graph.Probe(anim); clip(&in); return in.handle; }
    uint32_t GraphCurrent() override { const auto* in = m.graph.Current(0); clip(in); return in ? in->handle : 0; }
    st::Clip Lookup(uint32_t h) override { auto it = m.rollClips.find(h); return it == m.rollClips.end() ? nullptr : it->second.image; }
    void ClipSetVar(st::Clip, uint32_t, uint32_t) override { unhosted("AnimMotion probe tag override"); }
    void ReleaseClip(uint32_t h) override { m.rollClips.erase(h); }
    uint8_t* Camera() override { return m.rollCamera; }
    uint8_t* CacheD8() override { return m.rollCombat; } // +744 flags retained across driver entries
    void Subscribe() override {} // delivered from native graph events below
    float ClipRange(st::Clip c, uint32_t key) override {
        const auto e = m.graph.FirstEvent(instance(c), key); return e ? e->time : -1.0f;
    }
    bool ClipEvent(st::Clip c, uint32_t key, float* start, st::ClipEventFields* out) override {
        const auto e = m.graph.FirstEvent(instance(c), key);
        if (!e) return false;
        const auto field = [&](uint32_t name, uint32_t fallback) { const auto* v = e->ev->Field(name); return v ? *v : fallback; };
        *start = e->time;
        *out = {field(0x7a8704f5, 0), uint8_t(field(0xb095e675, 1)), uint8_t(field(0xb9b1c794, 0))};
        return true;
    }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool GraphA0() override { return m.graph.Current(0) != nullptr; }
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    const st::MoverStandard& Mover() override { return m.smv(); }
    Vec3 ActorPosition() override { const auto& p = m.hm.actor.r[3]; return {p.x, p.y, p.z}; }
    bool RequestJumpLand(const st::JumpLandData& d) override { m.next = d; return true; }
    bool TmB0Fall(const Vec3& v, const st::FallRequest& d) override { return m.h->landingFall(v, d); }
    bool Tm810() override { return false; } // no combat stance
    bool Lock128() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool Tm6f0(const st::StrafeStandData&) override { return false; }
    bool Tm270() override { return false; } // no WebYank target
    bool Indoors() override { return false; } // no indoor traversal volume in the host
    bool Tm2a8(uint8_t type, uint32_t flags, const st::SwingJumpData* d) override {
        return d ? m.h->landingJump(type, flags, *d, .2f) : m.h->groundJump(type, flags, .2f);
    }
    void DriverVf19(st::Clip c) override { st::RollLandVf19(m.rollD, c, *this); }
    bool DriverVf20(bool ended, float t) override { return st::RollLandVf20(m.rollD, ended, t); }
    bool DriverVf21() override { return st::RollLandVf21(*this); }
    bool DriverVf22() override { return st::RollLandVf22(m.rollD, *this); }
    bool DriverVf23(bool a) override { return st::RollLandVf23(a, *this); }
    void InitDriver() override {}
    void BaseLocalOnExit() override {
        const uint8_t flags = reinterpret_cast<const uint8_t*>(&m.rollD)[0x138]; // 119f330
        uint32_t f; std::memcpy(&f, m.rollCombat + 0x744, 4);
        if (flags & 1) f &= ~1u;
        if (flags & 2) f &= ~0x10000u;
        std::memcpy(m.rollCombat + 0x744, &f, 4);
    }
    void CameraTag(const char*) override {} // diagnostic camera state label, not read by camera math
    void SubscribeRollLand() override {} // graph Handspring events below
    bool Tm6f8() override { return false; }
    bool Tm700() override { return m.h->swim(0, false, nullptr); }
    bool TmB0(const Vec3& v) override { return m.h->fall(v, false, false); }
    bool Tm7c0() override { return false; } // no SlopeSlide state
    bool Tm68(uint8_t a, uint8_t b, uint32_t anim) override {
        return req.idle({a != 0, false, false, b != 0, anim, nullptr, 1, false, false, false, false, 0, false});
    }
    bool Tm70(uint32_t mode) override { return req.runRequest(int32_t(mode)); }
    bool DropEdge(float* distance) override {
        float height; return msm2::dropoff::drop_edge(*m.f->dropoff, ActorPosition(), 2, 11.5f, distance, &height);
    }
    const Mat4* ActorMatrix() override { return &m.hm.actor; }
    st::AnimMotionRoot FrameRoot() override { const auto root = Layer0FrameRoot(m.anim, m.graph); return {root.q, root.t}; }
    st::AnimMotionRoot RootFromStart() override {
        const auto* in = m.graph.Current(0);
        if (!in) unhosted("AnimMotion root without a clip");
        const auto root = m.anim.rootMotion(*in, 0, in->Time()); return {root.q, root.t};
    }
    void ClipClock(float* previous, float* phase, float* length) override {
        const auto* in = m.graph.Current(0); if (!in) unhosted("AnimMotion ended clip missing");
        *previous = in->prevPhase; *phase = in->phase; *length = in->duration;
    }
    void MessageBegin(uint64_t) override { m.msg.clear(); }
    void MessageSet(uint32_t hash, const void* value, uint32_t size) override {
        const auto* b = static_cast<const uint8_t*>(value); m.msg[hash].assign(b, b + size);
    }
    void SendMessageA() override {
        // HeroStateBase vf15 119dfd0 reads optional Snap byte, then StateProcessorBase 3674ba0's mover action.
        ProcEnv p(m); uint8_t snap = 0; p.MessageField(0x7a248ff0, &snap, 1); p.MessageBase(snap);
        m.msgTime = m.now();
    }
    void PhaseBegin(float) override {} // batch bookkeeping only; this host already owns the simulation dt
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    float TimeSinceMessage() override { return m.msgTime == -1 ? 1e6f : float(m.f->now - double(m.msgTime)); }
    void UpdateDirection() override {} // replication, no remote player
    void UpdateTime() override {} // replication message has no local processor inputs
    void SendUpdate() override { m.msgTime = m.now(); }
};

// HeroStateRoll (processor 0xb248220, driver 0xb248520; msm2/state_roll.h), requested by TM +0xc8 TransitionRoll.
// The host has no targets (request +0x24 is 0), no moving platforms (+0x11 / +0x19 are 0), no combat, weapon, lock-on,
// look or camera-group components, no invulnerability component and no hero IK: MSM2 answers without them; a target
// or platform fails fast.
namespace {
// The request's platform handle (+0x11, 8 bytes): 0x34d2c40 is false on the empty handle.
bool PlatformLive(const uint8_t* h) {
    for (int i = 0; i < 8; i++)
        if (h[i]) unhosted("roll: a platform handle");
    return false;
}
}  // namespace

struct HostGround::Impl::DodgeRollProcEnv final : st::RollProcCalls {
    Impl& m;
    explicit DodgeRollProcEnv(Impl& i) : m(i) {}
    // vf10
    void InitProcessor() override { m.procFlags = 0; }
    void MacroSet(uint32_t bits) override { m.flags |= bits; }
    void ProcFlags(uint32_t bits) override { m.procFlags |= bits; }
    void ActorFlagSet() override {}  // 0xf19fa0(actor, 1): the damage component's flag, no damage on the host
    void MoverRollSet() override { m.mv().flags2 |= 0x80000; }
    void FxStart() override {}       // HeroAnimWebFXFireEvent +0x3b8: its listener is a target's hit reaction
    // OnEnter
    void StateOnEnter() override { m.procEnter = m.f->now; }
    const st::DodgeGroundEntry& GroundEntry(int32_t type) override { return m.anim.heroDodgeConfig().groundEntry(type); }
    void GraphRestart() override { m.graph.Restart(0); }
    void SetGraphVar(uint32_t name, uint32_t value) override { m.graph.SetTag(name, value); }
    const msm2::mover::MoverStandard& Mover() override { return m.mv(); }
    bool HandleLive(const uint8_t* h) override { return PlatformLive(h); }
    uint32_t HandleId(const uint8_t*) override { unhosted("roll: a platform handle"); }
    Vec3 DirToWorld(const Vec3& dir, uint32_t entity) override {
        if (entity) unhosted("roll: a platform's frame");
        return dir;  // 0x35365e0 without an entity
    }
    void RollEffect(const msm2::Mat3&) override {}  // 0x2a3eea0 event 0xaf820ebb: no hosted receiver
    bool HasCacheB8() override { return false; }     // no combat component [cache+0xb8]
    void CacheB8() override { unhosted("roll: [cache+0xb8]"); }
    const void* Entity(uint32_t id) override {
        if (id) unhosted("roll: a target");
        return nullptr;  // 0x28a8970 of the empty id
    }
    Vec3 Forward() override { return xyz(m.hm.actor.r[2]); }
    Vec3 Position() override { return xyz(m.hm.actor.r[3]); }
    Vec3 EntityPos(const void*) override { unhosted("roll: a target"); }
    uint32_t GraphRequest(uint32_t anim) override { return m.graph.Request(anim, -1.0f); }
    float ActorValue(uint32_t hash) override { return m.actorValue(hash); }
    void SetRate(float rate) override { m.graph.SetRate(rate, 0); }
    void ClipStarted(uint32_t) override {}  // 0x3b5fd0: the actor's 0xad68900 pose info, not hosted (JumpDodgeLand's)
    void SetClipTime(float t) override { m.graph.SetLayerTime(0, t); }
    uint64_t Group() override { return 0; }  // no look component [cache+0x110] (the AirDodge's Group)
    uint32_t GraphTag(uint32_t) override { unhosted("roll: the camera group"); }
    void GroupSet(uint64_t, uint32_t) override { unhosted("roll: the camera group"); }
    void GroupTransition(uint64_t, uint32_t) override { unhosted("roll: the camera group"); }
    bool CounterRecord(uint32_t target) override { return m.h->dodgeCounterRecord(target); }
    void DodgeStart(int32_t type, uint32_t target, const Vec3& dir) override {
        if (target) unhosted("roll: a target");
        m.h->dodgeStart(type, dir);
    }
    void BlockComponent() override {}  // the actor's 0xb21c650 component: not on the host's hero
    void MoverLimits(float a, float b, float c) override { m.mv().facingRates = {a, b, c}; }  // 0x3514e50
    uint32_t Invulnerability(float, float, float) override { return 0; }  // 0xbdd8d0: no damage component
    bool ClipFx(uint8_t*) override { unhosted("roll: a target's WebFX"); }
    void MoverManagerF30() override {}  // HeroMoverManager [cache+0xf0] +0xf30: no hosted reader
    bool HasCacheD0() override { return false; }  // no weapon component [cache+0xd0]
    void CacheD0() override { unhosted("roll: [cache+0xd0]"); }
    void ListenFx() override {}  // RollProcFxEvent: the WebFX event comes from a target's hit only
    // OnExit
    void BaseOnExit() override {}
    void FxStop() override {}
    bool HasGraph() override { return true; }
    void ActorFlagClear() override {}
    bool HasMacro() override { return true; }
    void MacroClear(uint32_t bits) override { m.flags &= ~bits; }
    bool HasMover() override { return true; }
    void MoverRollClear() override { m.mv().flags2 &= ~0x80000u; }
    void CollisionScaleClear() override {}  // 0x351fc80 / 0x351fd90: the CVC collision scale, not hosted
    void CollisionScaleReset() override {}
    void Release(uint32_t h) override {
        if (h) unhosted("roll: an invulnerability handle");
    }
    bool HasDodgeManager() override { return true; }
    void DodgeContinue() override { m.h->dodgeContinue(); }
    bool HasIk() override { return false; }  // STAND-IN: leg IK [cache+0x318] not hosted (Idle's)
    void IkPelvis(bool) override { unhosted("leg IK"); }
    void IkChainOff(uint32_t) override { unhosted("leg IK"); }
    void IkChainSet(uint32_t) override { unhosted("leg IK"); }
    void GroupReset(uint64_t) override { unhosted("roll: the camera group"); }
    void GroupLeave(uint64_t, uint32_t) override { unhosted("roll: the camera group"); }
    void Event(uint32_t hash) override { sendActorEvent(hash); }
    bool MessageField(uint32_t hash, void* dst, uint32_t size) override {
        const auto it = m.msg.find(hash);
        if (it == m.msg.end()) return false;
        if (it->second.size() != size) unhosted("message member read at another size");
        std::memcpy(dst, it->second.data(), size);
        return true;
    }
    void MessageBase(bool turn) override {
        ProcEnv p(m);
        p.MessageBase(turn ? 1 : 0);
    }
    void HeroMessage() override {}  // 0x119e3d0: HeroStateBase's message fields, none in the roll's messages
    // recovery
    bool NearEnd(float window) override { return m.graph.NearEnd(window, 0); }
    // motion
    float GraphTime() override { return m.graph.LayerTime(0); }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    void Predict(msm2::predict::TrajectoryResult& r, const Vec3& pos, const Vec3& vel, float accel) override {
        m.h->predict(r, {pos, vel, accel, FloatFromBits(0x7149f2ca), 0.3f, nullptr, 0.0f, 1});
    }
    uint32_t GraphVar(uint32_t name) override { return m.graph.Tag(name); }
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    // hit reaction (a target's)
    const void* CounterOwner(const void*) override { unhosted("roll: a target"); }
    bool CounterHit(const void*) override { unhosted("roll: a target"); }
    bool Staggered(const void*) override { unhosted("roll: a target"); }
    void* Melee() override { unhosted("roll: a target"); }
    void MeleeHit(void*, const void*, uint8_t) override { unhosted("roll: a target"); }
    void MeleeReact(void*, uint8_t, const void*, uint32_t, uint32_t) override { unhosted("roll: a target"); }
};

// 0x119fb80, the roll's exits off the ground (mover +0x6dc < 0).
struct HostGround::Impl::DodgeRollAir final : st::AirTransitionEnv {
    Impl& m;
    Requests& req;
    DodgeRollAir(Impl& i, Requests& r) : m(i), req(r) {}
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    bool LayerEnded() override { return !m.graph.Current(0) || m.graph.NearEnd(0.0f, 0); }
    bool ModeB() override { return false; }
    bool CombatActive() override { return false; }  // no lock-on [cache+0x208]
    bool CombatQuery(float*) override { unhosted("roll: the combat query"); }
    void AttackStart() override { unhosted("roll: the combat query"); }
    int32_t CombatKind() override { unhosted("roll: the combat query"); }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    float MoverF6dc() override { return m.mv().contactTime; }
    uint32_t AnimTag(uint32_t key) override { return m.graph.Tag(key); }
    bool ActorForward(Vec3* row2, float* scale) override {
        *row2 = xyz(m.hm.actor.r[2]);
        *scale = 1.0f;
        return true;
    }
    const uint32_t* AnimOverrideKey() override { unhosted("roll: an anim override key (q +0x25 bit 0)"); }
    void TmStamp() override { st::TmSet<float>(m.tm(), 0xb60, m.now()); }
    bool Swim() override { return m.h->swim(0x7855324c, false, nullptr); }
    bool Tm1c0() override { return false; }
    bool Parry(bool) override { return false; }
    bool Roll(float window, uint32_t flags) override { return m.h->roll(window, flags); }
    bool Melee() override { unhosted("roll: TM +0x168 after a combat hit"); }
    bool Tm1f8() override { return false; }
    bool Tm688() override { return false; }
    bool Tm98() override { return false; }
    bool Tm170(float) override { return m.h->melee(); }
    bool WebLineFire() override { return m.h->webLineFire(); }
    bool Tm4b0() override { return false; }
    bool Tm140() override { return false; }
    bool WebYank() override { return false; }
    bool WebZip(uint32_t f04) override { return m.h->webZip(0x20, f04); }
    bool Jump(float window, const st::SwingJumpData& d) override { return m.h->dodgeJump(window, nullptr, 0x800, &d); }
    bool Perch() override { return m.h->perchForce(); }
    bool Swing(const st::SwingRequest&) override { return false; }  // STAND-IN: TransitionSwing from a ground state
    bool Fall(const Vec3& vel, bool force, const st::FallRequest* q) override {
        if (q) unhosted("roll: a fall request with an anim key");
        return m.fall(vel, force);
    }
    bool Idle() override {
        return req.idle({true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
};

struct HostGround::Impl::DodgeRollEnv final : st::RollDriverCalls {
    Impl& m;
    Requests& req;
    DodgeRollEnv(Impl& i, Requests& r) : m(i), req(r) {}
    // OnEnter
    void BaseOnEnter() override {
        m.drvEnter = m.f->now;
        m.msgTime = -1.0f;
    }
    bool HandleLive(const uint8_t* h) override { return PlatformLive(h); }
    uint32_t HandleId(const uint8_t*) override { unhosted("roll: a platform handle"); }
    Vec3 DirToWorld(const Vec3& dir, uint32_t entity) override {
        if (entity) unhosted("roll: a platform's frame");
        return dir;
    }
    bool ModeB() override { return false; }  // mode 3 at 0xb220430 is outside the host's Peter/Miles modes
    const st::DodgeGroundEntry& GroundEntry(int32_t type) override { return m.anim.heroDodgeConfig().groundEntry(type); }
    const void* Entity(uint32_t id) override {
        if (id) unhosted("roll: a target");
        return nullptr;
    }
    Vec3 Forward() override { return xyz(m.hm.actor.r[2]); }
    Vec3 Position() override { return xyz(m.hm.actor.r[3]); }
    Vec3 EntityPos(const void*) override { unhosted("roll: a target"); }
    // 0x3505f00 returns a descriptor; only the message identity is read on the host.
    uint64_t Tag(const char* name) override {
        if (!std::strcmp(name, "HeroStateRollUpdate")) return 1;
        if (!std::strcmp(name, "HeroStateRollAction")) return 2;
        unhosted("roll: message type");
    }
    void CameraModes() override { m.h->cameraTargetMode(1, 2); }
    bool HasInterpolator() override { return true; }
    void InterpolatorDir(const Vec3& dir) override { m.h->dropoffOverride(dir); }
    void Cache1e8Enter() override {}  // [cache+0x1e8] the combat targeting: not on the host's hero
    Vec3 ActorPosition() override { return xyz(m.hm.actor.r[3]); }
    void Cache1e8Position(const Vec3&) override {}
    void Cache208Enter() override {}  // [cache+0x208] lock-on with target 0 (MeleeLandIdle's LockOnSet)
    const void* CounterOwner(const void*) override { unhosted("roll: a target"); }
    void Lock(const void*) override { unhosted("roll: a target"); }
    void Track(uint32_t) override { unhosted("roll: a target"); }
    void Notify(uint32_t) override { unhosted("roll: a target"); }
    void DodgeHint(const Vec3& dir) override { m.h->dodgeHint(dir); }
    // CheckTransitions
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool GraphA0() override { return m.graph.Current(0) != nullptr; }
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    const msm2::mover::MoverStandard& Mover() override { return m.mv(); }
    const st::RollProc& Proc() override { return m.rollP; }
    float GraphRate() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unhosted("roll: the graph rate without a clip");
        return c->rate;
    }
    bool Tm660() override { return false; }  // 0x1138830: no TM +0x660 component on the host
    bool TmVf15() override { unhosted("roll: TM vf+0x78"); }
    bool Parry() override { return false; }
    bool Roll(uint32_t flags) override { return m.h->roll(0.2f, flags); }
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    bool JumpPressed(float window) override { return m.f->input->pressed(0xd69724b0, window); }
    bool Jump(const Vec3& dir) override { return m.h->dodgeJump(0.2f, &dir, 1, nullptr); }
    void JumpConsume() override { m.f->input->consume(0xd69724b0, 0.0f, 0, false); }
    bool GroundJump() override { return m.h->groundJump(0, 0x22, 0.2f); }
    bool HasGraph() override { return true; }
    bool HasCombat() override { return false; }  // no combat component [cache+0xd8]
    bool Q115dfb0() override { unhosted("roll: [cache+0xd8]"); }
    bool Q115c720() override { unhosted("roll: [cache+0xd8]"); }
    bool Q115dd50() override { unhosted("roll: [cache+0xd8]"); }
    bool Alerted() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool StrafeStand(bool) override { unhosted("roll: TM +0x6f0 without combat"); }
    bool AnimTransition(const st::TransitionWindow& w, uint32_t allow, const st::AnimTransitionRequest& q) override {
        if (m.mv().contactTime < 0.0f) {
            DodgeRollAir env(m, req);
            return st::AirTransition(w, allow, &q, 0.2f, env);
        }
        LandTransitions env(m, req);
        return st::AnimTransition(w, allow, &q, 0.2f, m.tm().f7c4, env);
    }
    // OnExit
    void BaseLocalOnExit() override {}  // 0x119f330: the driver's +0x138 bits, never set by the roll
    bool HasCamera() override { return true; }
    void CameraRelease() override { m.h->cameraTargetMode(0, 0); }  // 0x1060870(cam, 1, 0, 0)
    bool HasCache1e8() override { return false; }
    void Cache1e8Exit() override { unhosted("roll: [cache+0x1e8]"); }
    bool HasCache208() override { return false; }
    void Cache208Exit() override { unhosted("roll: [cache+0x208]"); }
    bool HasTrack() override { return false; }  // [cache+0x118] AimAngleGenerator: its target tracking is idle
    void TrackEnd() override { unhosted("roll: [cache+0x118] target tracking"); }
    bool HasDodgeManager() override { return true; }
    void DodgeHintClear() override { m.h->dodgeHintClear(); }
    bool HasLock() override { return false; }  // no lock component [cache+0x1a8]
    uint32_t LockedTarget() override { unhosted("roll: [cache+0x1a8]"); }
    float LockTime() override { unhosted("roll: [cache+0x1a8]"); }
    void LockSet(float) override { unhosted("roll: [cache+0x1a8]"); }
    void LockClear(uint32_t) override { unhosted("roll: [cache+0x1a8]"); }
    void GraphStop() override { m.graph.SetRate(0.0f, 0); }
    void Cache300(uint32_t, float) override {}  // [cache+0x300] the combat notifier: no hosted receiver
    // motion
    void TmMinTime(float t) override { st::TmSet<float>(m.tm(), 0x9c, 0.2f > t ? 0.2f : t); }  // 0x113a470
    uint32_t ClipHandle() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return 0;
        m.clipImage(*c);
        return c->handle;
    }
    const uint8_t* Lookup(uint32_t h) override {
        const auto it = m.rollClips.find(h);
        return it == m.rollClips.end() ? nullptr : it->second.image;
    }
    void ConfigBegin(const uint8_t* clip) override { m.rollConfig = &m.clipInstance(clip); }
    float ConfigFloat(uint32_t key) override {
        const auto e = m.graph.FirstEvent(*m.rollConfig, key);
        return e ? e->time : -1.0f;
    }
    Vec3 RootDelta(float t0, float t1) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unhosted("roll: root motion without a clip");
        return m.anim.rootMotion(*c, t0, t1).t;
    }
    Vec3 RootTotal() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unhosted("roll: root motion without a clip");
        return m.anim.rootMotion(*c, 0.0f, c->duration).t;
    }
    float ActorValue(uint32_t hash) override { return m.actorValue(hash); }
    float ClipRange(const uint8_t* clip, uint32_t key) override {
        const auto e = m.graph.FirstEvent(m.clipInstance(clip), key);
        return e ? e->time : -1.0f;
    }
    void DodgeContinue() override { m.h->dodgeContinue(); }
    // 0x2daf300(.data 0x9f97420, 10): read only to gate Cache300, which has no receiver on the host.
    float DebugValue(uint32_t) override { return 0.0f; }
    msm2::Quat MoverTurn() override { return msm2::mover::RiderRotation(m.mv(), m.hm); }
    void TrackFacing(Vec3*, Vec3*) override {}  // 0xf31e30: false in free roam (run.cpp's), the vectors unchanged
    Vec3 FrameRootMove() override { return Layer0FrameRoot(m.anim, m.graph).t; }  // graph +0x54c
    const Mat4* ActorMatrix() override { return &m.hm.actor; }
    void RequestFacing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
        msm2host::GraphFacing w{m.anim, m.graph, m.hm.actor, m.f->dt};
        msm2::anim::RequestFacing(r, facing, w);
    }
    void DropoffDirection(const Vec3& disp) override { m.h->dropoffDirection(disp); }  // 0xf0cb50 is 0xf0cb30
    bool DropEdge() override {
        float dist, height;
        return msm2::dropoff::drop_edge(*m.f->dropoff, xyz(m.hm.actor.r[3]), 1.0f, 4.0f, &dist, &height);
    }
    void MessageBegin(uint64_t) override { m.msg.clear(); }
    void MessageSet(uint32_t hash, const void* v, uint32_t size) override {
        const uint8_t* b = static_cast<const uint8_t*>(v);
        m.msg[hash].assign(b, b + size);
    }
    void SendMessageA() override {
        m.msgTime = m.now();
        DodgeRollProcEnv p(m);
        st::RollProcMessage(p);  // processor vf15 0x12fac50
    }
    void UpdateDirection() override {}  // network replication only
    float TimeSinceMessage() override { return m.msgTime == -1.0f ? 1e6f : float(m.f->now - double(m.msgTime)); }
    void SendUpdate() override { m.msgTime = m.now(); }
    // action batch
    void AimUpdate() override { m.f->aim->update({m.f->dt, m.hm.actor, m.f->camera, m.f->input, m.f->inputHost}); }
    float AimYaw() override { return m.f->aim->yaw(); }
    float AimPitch() override { return m.f->aim->pitch(); }
    bool HasCache348() override { return false; }  // no [cache+0x348] on the host
    bool TransitionLocked() override { unhosted("roll: [cache+0x348]"); }
    bool WeaponActive() override { unhosted("roll: [cache+0x348]"); }
    void Cache348(bool, bool, bool) override { unhosted("roll: [cache+0x348]"); }
    bool AlertedUnchecked() override { return m.f->aimType != 0; }
};

void HostGround::Impl::dodgeRollEnter(const st::RollRequest& r) {
    state = State::Roll;
    rollP = {};
    rollDr = {};
    rollClips.clear();
    rollConfig = nullptr;
    Requests rq(*this);
    DodgeRollEnv env(*this, rq);
    DodgeRollProcEnv proc(*this);
    st::RollProcReset(rollP, proc);
    st::RollOnEnter(rollDr, r, env);  // the driver's OnEnter, then the processor's (Idle's order)
    st::RollProcOnEnter(rollP, r, proc);
    dodgeRollUpdate();
}

// The graph advance, the processor's batches (ClassInfo +0x00 the recovery clip, +0x18 the motion), the driver's
// (+0x00 the motion and its message, +0x18 the action message).
void HostGround::Impl::dodgeRollUpdate() {
    Requests rq(*this);
    DodgeRollEnv env(*this, rq);
    DodgeRollProcEnv proc(*this);
    h->animAdvance();
    st::RollProcRecovery(rollP, proc);
    st::RollProcMotion(rollP, proc);
    st::RollMotion(rollDr, f->dt, env);
    st::RollAction(rollDr, env);
}

void HostGround::Impl::dodgeRollExit() {
    Requests rq(*this);
    DodgeRollEnv env(*this, rq);
    DodgeRollProcEnv proc(*this);
    st::RollOnExit(rollDr, falling, env);
    st::RollProcOnExit(rollP, proc);
    state = State::None;
}

// HeroStateHitReact (processor 0xb231600, driver 0xb231a00; msm2/state_hit_react_state.h) and HeroStateReactRecover
// (processor 0xb231c00, driver 0xb231d00; msm2/state_react_recover.h). The host's attacker is a GTA entity: no
// EnviroInteract lock, no Condition component, no camera group or combat component, no death phase (GTA owns death:
// a lethal hit hands the ped to GTA before the traversal steps), no moving platforms; MSM2 answers without them.
void HostGround::Impl::fillWindow(st::TransitionWindow& w) {
    const auto* c = graph.Current(0);
    if (!c) {
        st::TransitionWindowFill(w, nullptr, false);
        return;
    }
    const auto range = [&](uint32_t key) {
        const auto e = graph.FirstEvent(*c, key);
        return e ? e->time : -1.0f;
    };
    st::TransitionWindowClip clip{range(0x3bff28c9), range(0x74afcc3f), range(0xcfa2c928), range(0x07eff416),
                                  c->duration, {}};
    for (const auto& e : graph.EventsOf(*c, 0xad5d536a)) {  // AllowHeroTransitionEvent
        const auto* mask = e.ev->Field(0x6b90827d);
        if (!mask) unhosted("AllowHeroTransitionEvent without AllowedTransitions");
        clip.events.push_back({*mask, e.time});
    }
    st::TransitionWindowFill(w, &clip, false);
}

struct HostGround::Impl::HitProcEnv final : st::HitReactProcEnv {
    Impl& m;
    explicit HitProcEnv(Impl& i) : m(i) {}
    void InitProcessor() override { m.procFlags = 0; }
    void ProcFlags(uint32_t bits) override { m.procFlags |= bits; }
    uint32_t StateId() override { return 0xb231600; }  // *0x29ba730(this): the state value's owner, read by nothing hosted
    void StateOnEnter() override { m.procEnter = m.f->now; }
    void GraphRestart() override { m.graph.Restart(0); }
    uint32_t ElevationValue(int8_t index) override { return m.gaitHash(index); }  // [[0x9e9ba70] +0x20][index]
    void SetGraphVar(uint32_t name, uint32_t value) override { m.graph.SetTag(name, value); }
    void ActorFlag11() override {}  // 0xf12750(actor, 0x11, 1.0, -1.0): the damage component's flag, read by nothing hosted
    bool HasCondition() override { return false; }
    void ConditionApply(int8_t) override { unhosted("hit react: a Condition"); }
    void Lock60Hold() override { msm2::abilitylock::Release(*m.f->lock, 1, 3); }  // [cache+0x60] vf11 (Idle's Lock60Set)
    void CombatKnockdown() override {}  // [cache+0xd0] vf+0xc8: no weapon component on the host's hero
    uint32_t HandleId(const uint8_t* handle) override {
        uint32_t id;
        std::memcpy(&id, handle, 4);
        return id;
    }
    bool EnviroLock(uint32_t) override { return false; }  // a GTA attacker has no EnviroInteract component
    void MoverFlag20() override { m.mv().flags2 |= 0x20; }
    void MacroSet(uint32_t bits) override { m.flags |= bits; }
    void CameraGroupEnter(const uint8_t*) override {}  // no camera group [cache+0x110] on the host's hero
    void StartedEvent(int32_t) override {}  // event 0xe7481ee0: no hosted receiver
    void BaseOnExit() override {}
    void ConditionRemove(int8_t) override { unhosted("hit react: a Condition"); }
    void EnviroUnlock(uint32_t) override { unhosted("hit react: an EnviroInteract lock"); }
    void ActorFlag11Clear() override {}
    void Actor347b610() override {}  // 0x347b610(actor): the Health component's, GTA's health on the host
    void MacroClear(uint32_t bits) override { m.flags &= ~bits; }
    void CameraGroupLeave() override {}
    void ReleaseClip(uint32_t) override { unhosted("hit react: the death clip"); }
    void ReleaseHeadClip(uint32_t) override { unhosted("hit react: the death head clip"); }
    bool MessageIsAction() override { return m.msgAction; }
    bool MessageField(uint32_t hash, void* dst, uint32_t size) override { return ProcEnv(m).MessageField(hash, dst, size); }
    bool MessageDirty(uint32_t hash) override { return m.msg.count(hash) != 0; }
    void MessageBase(uint8_t turn) override { ProcEnv(m).MessageBase(turn); }
    void HeroMessage() override {}  // 0x119e3d0: HeroStateBase's message fields, none in these messages
    const st::HeroReactConfig* ReactConfig() override { return &m.h->reactConfig(); }
    bool ReactTagWaits() override { return false; }  // no ReactTag component on the host's hero
    float TimeInState() override { return float(m.f->now - m.procEnter); }
    float StateClockNow() override { return float(m.f->now); }
    uint32_t DirectionVar() override { return msm2::assets::NameHash("Direction"); }
    void SetGraphInt(uint32_t name, int32_t value) override { m.graph.SetVarInt(name, value); }
    uint32_t GraphRequest(uint32_t anim) override { return m.graph.Request(anim, -1.0f); }
    bool ClipLive(uint32_t handle) override { return m.graph.ByHandle(handle) != nullptr; }
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    float ActorValue(uint32_t hash) override { return m.actorValue(hash); }
    float GraphTime() override { return m.graph.LayerTime(0); }
    void Clock(float) override {}
    bool MoverF150() override { return m.mv().active != 0; }
    void MoverStop() override { msm2::mover::Hold(m.mv(), m.hm); }
};

struct HostGround::Impl::HitDriverEnv final : st::HitReactDriverEnv {
    Impl& m;
    Requests& req;
    HitDriverEnv(Impl& i, Requests& r) : m(i), req(r) {}
    void InitDriver() override {}
    void BaseOnEnter() override {
        m.drvEnter = m.f->now;
        m.msgTime = -1.0f;
    }
    const Mat4& Transform() override { return m.hm.actor; }
    float MoverGroundGap() override { return m.mv().contactTime; }
    void Combat744() override {}  // [cache+0xd8]: no combat component on the host's hero
    void Consume(uint32_t action) override { m.f->input->consume(action, 0.0f, 0, false); }
    void DodgeReset() override { m.h->dodgeReset(); }
    const st::HitReactProc& Proc() override { return m.hitP; }
    bool GraphA0() override { return true; }  // graph +0xa0 bit 0: the graph runs
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    bool Death() override { return false; }  // TM +0x6f8: GTA owns death
    bool Swim() override { return m.h->swim(0x7855324c, false, nullptr); }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    bool Fall(const Vec3& vel) override { return m.fall(vel, false); }
    bool TmB8() override { return m.h->dodgeQueued() && m.h->roll(0.2f, 0); }
    float DefaultWindow() override { return kTmMinTime; }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool Alerted() override { return m.f->aimType != 0; }
    bool StrafeStand(bool) override { return false; }  // TM +0x6f0: no strafe without combat
    bool AnimTransition(const st::TransitionWindow& w, uint32_t allow, const st::AnimTransitionRequest& q) override {
        if (m.mv().contactTime < 0.0f) {
            DodgeRollAir env(m, req);
            return st::AirTransition(w, allow, &q, 0.2f, env);
        }
        LandTransitions env(m, req);
        return st::AnimTransition(w, allow, &q, 0.2f, m.tm().f7c4, env);
    }
    const st::HeroReactLevelData* ProcLevelData() override {
        HitProcEnv p(m);
        return st::HitReactProcLevelData(m.hitP, p);
    }
    bool RequestRecover(uint32_t anim) override {
        st::ReactRecoverRequest r = st::ReactRecoverRequestBase(0);  // type ids only stamp an in-process request
        r.anim = anim;
        m.next = r;
        return true;
    }
    bool Idle() override {
        return req.idle({true, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool HasHealth() override { return true; }
    void Immunity(uint32_t bit, bool on) override { m.h->immunity(bit, on); }
    void BaseLocalOnExit() override {}  // 0x119f330: the driver's +0x138 bits, never set here
    float ActorValue(uint32_t hash) override { return m.actorValue(hash); }
    st::GraphRootMotion RootMotion() override {
        const ag::Graph::RootPose r = Layer0FrameRoot(m.anim, m.graph);
        return {r.q, r.t};
    }
    // 0x28ccad0: the +0x538 record's rotation (+4) and translation (+0x14), as the air states' LayerRootTranslation.
    st::GraphFacing ClipFacing() override {
        const ag::Graph::RootPose r = Layer0FrameRoot(m.anim, m.graph);
        return {r.q, r.t};
    }
    float FacingTurnLimit() override { return 20.0f; }  // .data 0x99e7e08
    Vec3 FacingRequest(const st::GraphFacingRequest& q) override {
        Vec3 out = q.dir;
        msm2host::GraphFacing w{m.anim, m.graph, m.hm.actor, m.f->dt};
        msm2::anim::RequestFacing(msm2::wallrun::FacingRequest{q.dir, q.rate, q.f10, q.f14, uint8_t(q.f18),
                                                               uint8_t(q.f18 >> 8), q.f1a},
                                  &out, w);
        return out;
    }
    void TrackFacing(Vec3*, Vec3*) override {}  // 0xf31e30: false in free roam (run.cpp's), the vectors unchanged
    void DropoffDirection(const Vec3& v) override { m.h->dropoffDirection(v); }
    bool DropEdge() override {
        float dist, height;
        return msm2::dropoff::drop_edge(*m.f->dropoff, xyz(m.hm.actor.r[3]), 1.0f, 1.25f, &dist, &height);  // .data 0x99e7e04, 0x99e7e00
    }
    void Clock(int32_t, float) override {}
    Vec3 RiderDir(const Vec3& v) override { return v; }  // no moving platform under the hero
    void DropoffOverride(const Vec3& dir) override { m.h->dropoffOverride(dir); }
    void WindowReset() override { m.fillWindow(m.hitD.window); }
    void SendAction(const Vec3& vel, const Vec3& facing, uint8_t turn) override {
        m.msg.clear();
        m.msg[0xcb86ef8f].assign(reinterpret_cast<const uint8_t*>(&vel), reinterpret_cast<const uint8_t*>(&vel) + 12);
        m.msg[0xb37847ee].assign(reinterpret_cast<const uint8_t*>(&facing),
                                 reinterpret_cast<const uint8_t*>(&facing) + 12);
        m.msg[0x7a248ff0].assign(&turn, &turn + 1);
        m.msgTime = m.now();
        m.msgAction = true;
        HitProcEnv p(m);
        st::HitReactProcMessage(m.hitP, p);  // processor vf15 0x11c7db0
        m.msgAction = false;
    }
    void Combat348() override {}  // no [cache+0x348] on the host
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    float TimeSinceMessage() override { return m.msgTime == -1.0f ? 1e6f : float(m.f->now - double(m.msgTime)); }
    void SendUpdate() override { m.msgTime = m.now(); }
};

void HostGround::Impl::hitEnter(const st::HitReactRequest& r) {
    state = State::HitReact;
    hitP = {};
    hitD = {};
    Requests rq(*this);
    HitDriverEnv env(*this, rq);
    HitProcEnv proc(*this);
    st::HitReactProcReset(hitP, proc);
    st::HitReactDriverReset(hitD, env);
    st::HitReactDriverOnEnter(hitD, r, env);  // the driver's OnEnter, then the processor's (Idle's order)
    st::HitReactProcOnEnter(hitP, r, proc);
    hitUpdate();
}

// The graph advance, the processor's batch (ClassInfo +0x00 0x11c8780: the phase), the driver's (+0x00 0x11ca560: the
// action message, +0x18 0x11ca5d0: the update message).
void HostGround::Impl::hitUpdate() {
    Requests rq(*this);
    HitDriverEnv env(*this, rq);
    HitProcEnv proc(*this);
    h->animAdvance();
    st::HitReactProcBatch(hitP, f->dt, proc);
    st::HitReactDriverAction(hitD, f->dt, env);
    st::HitReactDriverUpdate(hitD, f->dt, env);
}

void HostGround::Impl::hitExit() {
    Requests rq(*this);
    HitDriverEnv env(*this, rq);
    HitProcEnv proc(*this);
    st::HitReactDriverOnExit(hitD, env);
    st::HitReactProcOnExit(hitP, proc);
    state = State::None;
}

struct HostGround::Impl::RecoverProcEnv final : st::ReactRecoverProcEnv {
    Impl& m;
    explicit RecoverProcEnv(Impl& i) : m(i) {}
    void InitProcessor() override { m.procFlags = 0; }
    void ProcFlags(uint32_t bits) override { m.procFlags |= bits; }
    void StateOnEnter() override { m.procEnter = m.f->now; }
    void SetGraphRate(float rate) override { m.graph.SetRate(rate, 0); }
    bool GraphPlaying(uint32_t anim) override { return m.graph.CurrentOf(anim) != nullptr; }
    void MacroSet(uint32_t bits) override { m.flags |= bits; }
    void BaseOnExit() override {}
    void MacroClear(uint32_t bits) override { m.flags &= ~bits; }
    void CameraGroupLeave() override {}  // no camera group [cache+0x110] on the host's hero
    uint32_t GraphRequest(uint32_t anim) override { return m.graph.Request(anim, -1.0f); }
    // 0x28daca0(clip, kDirection, 1) on the requested clip: its kDirection tag pinned, as the graph's request keeps it.
    void ClipDirection(uint32_t handle) override {
        if (!m.graph.ByHandle(handle)) unhosted("react recover: the requested clip did not resolve");
    }
    void CameraGroupEnter(uint32_t) override {}
    void Clock(float) override {}
    bool NearEnd(float window) override { return m.graph.NearEnd(window, 0); }
    bool MoverF150() override { return m.mv().active != 0; }
    void MoverStop() override { msm2::mover::Hold(m.mv(), m.hm); }
    bool MessageDirty(uint32_t hash) override { return m.msg.count(hash) != 0; }
    bool MessageField(uint32_t hash, void* dst, uint32_t size) override { return ProcEnv(m).MessageField(hash, dst, size); }
    void MessageBase(uint8_t turn) override { ProcEnv(m).MessageBase(turn); }
};

struct HostGround::Impl::RecoverDriverEnv final : st::ReactRecoverDriverEnv {
    Impl& m;
    Requests& req;
    RecoverDriverEnv(Impl& i, Requests& r) : m(i), req(r) {}
    void InitDriver() override {}
    void Combat744() override {}  // [cache+0xd8]: no combat component on the host's hero
    void BaseOnEnter() override {
        m.drvEnter = m.f->now;
        m.msgTime = -1.0f;
    }
    const Mat4& Transform() override { return m.hm.actor; }
    bool Fall() override { return m.fall({0.0f, 0.0f, 0.0f}, false); }
    bool AnimTransition(const st::TransitionWindow& w, uint32_t allow) override {
        if (m.mv().contactTime < 0.0f) {
            DodgeRollAir env(m, req);
            return st::AirTransition(w, allow, nullptr, 0.2f, env);
        }
        LandTransitions env(m, req);
        return st::AnimTransition(w, allow, nullptr, 0.2f, m.tm().f7c4, env);
    }
    void Clock(int32_t, float) override {}
    const st::ReactRecoverProc& Proc() override { return m.recP; }
    void WindowReset() override { m.fillWindow(m.recD.window); }
    uint32_t CurrentClip() override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? c->handle : 0;
    }
    // STAND-IN: [cache+0x50] +0x4c0 is the graph's other frame root record; the host has the +0x538 one (frameRoot),
    // the same motion while layer 0 holds the recovery clip alone.
    st::GraphRootMotion RootMotion() override {
        const ag::Graph::RootPose r = Layer0FrameRoot(m.anim, m.graph);
        return {r.q, r.t};
    }
    float GraphTime() override { return m.graph.LayerTime(0); }
    float ActorValue(uint32_t hash) override { return m.actorValue(hash); }
    float ClipLength() override { return m.graph.LayerDuration(0); }
    const uint8_t* Mover() override { return reinterpret_cast<const uint8_t*>(&m.mv()); }
    float TimeInState() override { return float(m.f->now - m.drvEnter); }
    bool HasTracker() override { return false; }  // TrackFacing 0xf31e30 is false in free roam (run.cpp's)
    void TrackFacing(Vec3*, Vec3*) override { unhosted("react recover: the tracker's facing"); }
    void DropoffDirection(const Vec3& v) override { m.h->dropoffDirection(v); }
    bool DropEdge() override {
        float dist, height;
        return msm2::dropoff::drop_edge(*m.f->dropoff, xyz(m.hm.actor.r[3]), 1.0f, 1.25f, &dist, &height);  // .data 0x99e7e04, 0x99e7e00
    }
    void SendAction(const Vec3& move, const Vec3& facing) override {
        m.msg.clear();
        m.msg[0xcb86ef8f].assign(reinterpret_cast<const uint8_t*>(&move), reinterpret_cast<const uint8_t*>(&move) + 12);
        m.msg[0xb37847ee].assign(reinterpret_cast<const uint8_t*>(&facing),
                                 reinterpret_cast<const uint8_t*>(&facing) + 12);
        m.msgTime = m.now();
        RecoverProcEnv p(m);
        st::ReactRecoverProcMessage(p);  // processor vf15 0x119dfd0
    }
    float TimeSinceMessage() override { return m.msgTime == -1.0f ? 1e6f : float(m.f->now - double(m.msgTime)); }
    void SendUpdate() override { m.msgTime = m.now(); }
};

void HostGround::Impl::recoverEnter(const st::ReactRecoverRequest& r) {
    state = State::ReactRecover;
    recP = {};
    recD = {};
    Requests rq(*this);
    RecoverDriverEnv env(*this, rq);
    RecoverProcEnv proc(*this);
    st::ReactRecoverProcReset(proc);
    st::ReactRecoverDriverReset(recD, env);
    st::ReactRecoverDriverOnEnter(recD, r, env);
    st::ReactRecoverProcOnEnter(recP, r, proc);
    recoverUpdate();
}

// The graph advance, the processor's batch (+0x00 0x11caff0: the clip start), the driver's (+0x00 0x11cb5c0: the
// motion and its action message, +0x18 0x11cb6b0: the update message).
void HostGround::Impl::recoverUpdate() {
    Requests rq(*this);
    RecoverDriverEnv env(*this, rq);
    RecoverProcEnv proc(*this);
    h->animAdvance();
    st::ReactRecoverProcBatch(recP, f->dt, proc);
    st::ReactRecoverDriverAction(recD, f->dt, env);
    st::ReactRecoverDriverUpdate(env, f->dt);
}

void HostGround::Impl::recoverExit() {
    RecoverProcEnv proc(*this);
    st::ReactRecoverProcOnExit(proc);  // the driver's OnExit is HeroStateBaseLocal 0x119f330: nothing set to clear
    state = State::None;
}

// Run's exits: Idle and the blocked stop stay on the ground, the rest go to the host.
struct HostGround::Impl::RunExits final : RunHost {
    Impl& m;
    Requests& req;
    RunExits(Impl& i, Requests& r) : m(i), req(r) {}
    bool swim(uint32_t arg, bool forced, const uint8_t* data) override { return m.h->swim(arg, forced, data); }
    bool fall(const Vec3& vel, bool force, bool sprint) override { return m.h->fall(vel, force, sprint); }
    bool jump() override { return m.h->jump(); }
    // TM +0x68 TransitionIdle(0, 0, 0, flag, anim, dir, blend, 0, 0, 0, 0, 0.0, 0)
    bool idle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) override {
        return req.idle({false, false, false, flag != 0, anim, dir, blend, false, false, false, false, 0.0f, false});
    }
    bool landingIdle(bool force, bool flag, uint32_t anim) override {
        return req.idle({force, false, false, flag, anim, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool meleeLandIdle(const st::MeleeLandIdleData& data) override {
        m.next = data;
        return true;
    }
    bool run(int32_t mode) override { return req.runRequest(mode); }
    bool landingJump(uint8_t type, uint32_t flags, const st::SwingJumpData& data, float window) override {
        return m.h->landingJump(type, flags, data, window);
    }
    int32_t cameraMode() override { return m.h->cameraMode(); }
    void cameraLandBlend() override { m.h->cameraLandBlend(); }
    bool blockedStop() override { return req.blockedStop(true, nullptr); }  // vf+0x88(1, 0)
    bool wallEngage() override { return m.h->wallEngage(); }
    bool wallRun() override { return m.h->wallRun(); }
    bool webZip(uint32_t mode) override { return m.h->webZip(mode, 0); }
    bool perch() override { return m.h->perch(); }
    bool beamMove() override { return m.h->beamMove(1); }
    bool freeRun() override { return m.h->freeRun(); }
    bool roll(float t) override { return m.h->roll(t, 0); }
    void animAdvance() override { m.h->animAdvance(); }
    bool melee() override { return m.h->melee(); }
    bool webLineFire() override { return m.h->webLineFire(); }
    bool weaponFire() override { return m.h->weaponFire(); }
};

void HostGround::Impl::idleEnter(const st::IdleData& data, uint32_t cls) {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    meleeD = {};
    meleeP = {};
    probes.clear();
    if (cls == st::kAimModeIdleClass) {
        AimProcEnv ap(*this, pe);
        AimDriverEnv ad(*this, de, rq);
        state = State::AimModeIdle;
        st::IdleDriverReset(d, de);  // vf10 is Idle's for both
        st::IdleProcReset(p, kIdleGlobals, pe);
        st::AimModeIdleDriverOnEnter(aimD, data, ad);
        st::AimModeIdleProcOnEnter(data, ap);
        h->animAdvance();
        pe.SetGraphRate(st::AimModeIdleProcRate(kGameTimeScale, kStateTimeScale));  // processor batch 0x13570e0
        st::IdleDriverPhaseB(d, p, f->dt, de);                                        // driver batch 0x1357880
        return;
    }
    state = cls == st::kIdleChargeJumpClass ? State::IdleChargeJump : State::Idle;
    alertedIdle = cls == st::kAlertedIdleClass;
    st::IdleDriverReset(d, de);
    ChargeEnv ce(*this, pe);
    AlertedEnv ae(*this, pe);
    if (state == State::IdleChargeJump) st::IdleChargeJumpReset(chargeP, ce);
    else if (alertedIdle) st::AlertedIdleReset(p, &alertedChecked, &alertedPresent, ae);
    else st::IdleProcReset(p, kIdleGlobals, pe);
    st::IdleDriverOnEnter(d, data, de);
    if (state == State::IdleChargeJump) st::IdleChargeJumpOnEnter(chargeP, data, ce);
    else if (alertedIdle) st::AlertedIdleOnEnter(p, data, ae);
    else st::IdleProcOnEnter(p, data, pe);
    h->animAdvance();
    if (state == State::IdleChargeJump) st::IdleChargeJumpPhaseA(chargeP, f->dt, ce);
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

void HostGround::Impl::landIdleEnter(const st::JumpLandIdleData& data) {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    LandProcEnv lp(*this, pe);
    LandDriverEnv ld(*this, de, rq);
    meleeD = {};
    meleeP = {};
    probes.clear();
    state = State::JumpLandIdle;
    st::IdleDriverReset(d, de);
    st::JumpLandIdleProcReset(landP, lp);
    st::JumpLandIdleDriverOnEnter(landD, data, ld);
    st::JumpLandIdleProcOnEnter(landP, data, lp);
    h->animAdvance();
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

void HostGround::Impl::meleeIdleEnter(const st::MeleeLandIdleData& data) {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    MeleeProcEnv mp(*this, pe);
    MeleeDriverEnv md(*this, de, rq);
    meleeD = {};
    meleeP = {};
    probes.clear();
    state = State::MeleeLandIdle;
    st::IdleDriverReset(d, de);  // driver vf10 is JumpLandIdle's (Idle's)
    st::MeleeLandIdleProcReset(meleeP, mp);
    st::MeleeLandIdleDriverOnEnter(meleeD, data, kMeleeLandIdleGlobals, md);
    st::MeleeLandIdleProcOnEnter(meleeP, data, mp);
    h->animAdvance();
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

void HostGround::Impl::dodgeLandEnter(const st::JumpDodgeLandRequest& data) {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    DodgeLandProcEnv dp(*this, pe);
    DodgeLandDriverEnv dd(*this, de, rq);
    DodgeLandFrameEnv df(*this, de);
    meleeD = {};
    meleeP = {};
    probes.clear();
    state = State::JumpDodgeLand;
    st::JumpDodgeLandInitWindow(dodgeD);  // constructor 0x12e1e30 (a fresh state object)
    st::IdleDriverReset(d, de);           // vf10 Idle's
    st::IdleProcReset(p, kIdleGlobals, pe);
    st::JumpDodgeLandDriverOnEnter(dodgeD, data, dd);
    st::JumpDodgeLandProcOnEnter(dodgeP, data, dp);
    h->animAdvance();
    st::JumpDodgeLandPhaseA(dodgeD, f->dt, kTmMinTime, df);  // batch A 0x12e1c90
    df.IdlePhaseB(f->dt);                                    // batch B 0x12e1dc0
}

void HostGround::Impl::idleExit() {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    if (state == State::JumpDodgeLand) {
        DodgeLandDriverEnv dd(*this, de, rq);
        DodgeLandProcEnv dp(*this, pe);
        st::JumpDodgeLandDriverOnExit(dd);
        st::JumpDodgeLandProcOnExit(dodgeP, dp);
    } else if (landIdle()) {
        LandDriverEnv ld(*this, de, rq);
        LandProcEnv lp(*this, pe);
        if (state == State::MeleeLandIdle) {
            MeleeDriverEnv md(*this, de, rq);
            st::MeleeLandIdleDriverOnExit(md);
        } else {
            st::JumpLandIdleDriverOnExit(landD, ld);
        }
        st::JumpLandIdleProcOnExit(lp);  // MeleeLandIdle's vf13 0x124f720 jumps to it
    } else if (state == State::AimModeIdle) {
        AimProcEnv ap(*this, pe);
        st::IdleDriverOnExit(d, de);  // vf13 0x1357330 jumps to Idle's
        st::AimModeIdleProcOnExit(ap);
    } else {
        st::IdleDriverOnExit(d, de);
        st::IdleProcOnExit(pe);
    }
    if (state == State::Idle) idleMode = p.mode;
    if (look & 0x10) unhosted("look +0x1b4 bit 4 (HostAim has bit 5 only)");
    f->aim->flag((look & 0x20) != 0);
    state = State::None;
}

void HostGround::Impl::idleUpdate() {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    h->animAdvance();
    for (const ag::Graph::Event& e : graph.Events())
        if (e.ev->type == kAllowRun) {
            const uint32_t* v = e.ev->Field(kEnableIntros);
            st::IdleEvent(p, uint8_t(v ? *v : 0));
        }
    if (state == State::AimModeIdle) {
        // Its processor batch 0x13570e0 sets the graph rate only; its first driver batch 0x1357800 builds no message.
        pe.SetGraphRate(st::AimModeIdleProcRate(kGameTimeScale, kStateTimeScale));
        st::IdleDriverPhaseB(d, p, f->dt, de);
        return;
    }
    if (state == State::JumpDodgeLand) {
        st::IdleProcUpdate(p, f->dt, pe);  // its processor batch is Idle's
        DodgeLandFrameEnv df(*this, de);
        st::JumpDodgeLandPhaseA(dodgeD, f->dt, kTmMinTime, df);
        df.IdlePhaseB(f->dt);
        return;
    }
    if (landIdle()) {
        LandProcEnv lp(*this, pe);
        st::JumpLandIdleProcMove(landP, lp);
    } else if (state == State::IdleChargeJump) {
        ChargeEnv ce(*this, pe);
        st::IdleChargeJumpPhaseA(chargeP, f->dt, ce);
    } else {
        st::IdleProcUpdate(p, f->dt, pe);  // STAND-IN place in the frame until the dev take's idle_pupdate
    }
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

void HostGround::Impl::rollEnter(const st::AnimMotionData& data) {
    state = State::RollLand;
    rollD = {};
    rollClips.clear();
    Requests rq(*this); RollEnv env(*this, rq); RollProcEnv proc(*this);
    st::RollLandDriverReset(rollD, env);
    st::RollLandProcReset(proc);
    st::RollLandDriverOnEnter(rollD, data, env);
    st::AnimMotionProcOnEnter(data, proc);
    int mode, blend;
    std::memcpy(&mode, rollCamera + 0x80, 4); std::memcpy(&blend, rollCamera + 0x84, 4);
    h->cameraTargetMode(mode, blend);
    rollUpdate();
}

void HostGround::Impl::rollUpdate() {
    Requests rq(*this); RollEnv env(*this, rq);
    h->animAdvance();
    st::AnimMotionPhaseA(rollD.am, f->dt, env);
    st::AnimMotionPhaseB(rollD.am, f->dt, env);
}

void HostGround::Impl::rollEvents() {
    for (const auto& e : graph.Events()) {
        const auto field = [&](uint32_t key, uint32_t fallback = 0) { const auto* p = e.ev->Field(key); return p ? *p : fallback; };
        if (e.ev->type == 0x1f2f2bea)
            st::AnimMotionRunEvent(rollD.am, uint8_t(field(kEnableIntros)), uint8_t(field(0x768256de))); // AnimAsRunIntro
        if (e.ev->type == 0x372bbe14)
            st::AnimMotionIdleEvent(rollD.am, field(0x7a8704f5), uint8_t(field(0xb095e675, 1)), uint8_t(field(0xb9b1c794)));
        if (e.ev->type == 0x4e54fa8f) st::RollLandJumpEvent(rollD, field(0x7a8704f5));
        if (e.ev->type == 0x2d62526c || e.ev->type == 0xb9c3ece6)
            st::RollLandEvent(rollD, e.ev->type, field(0x3f6b1c39), uint8_t(field(0xb6db6492)));
    }
}

void HostGround::Impl::rollExit() {
    Requests rq(*this); RollEnv env(*this, rq); RollProcEnv proc(*this);
    st::RollLandDriverOnExit(env);
    st::RollLandProcOnExit(!std::holds_alternative<std::monostate>(next), proc);
    state = State::None;
}

// The state a request of this frame chose, after the current one's OnExits.
bool HostGround::Impl::enterNext() {
    if (std::holds_alternative<std::monostate>(next)) return false;
    const auto n = next;
    next = {};
    h->stateChange();
    if (const auto* idle = std::get_if<st::IdleData>(&n)) {
        idleEnter(*idle, nextIdleClass);
        return true;
    }
    if (const auto* landIdle = std::get_if<st::JumpLandIdleData>(&n)) {
        landIdleEnter(*landIdle);
        return true;
    }
    if (const auto* meleeIdle = std::get_if<st::MeleeLandIdleData>(&n)) {
        meleeIdleEnter(*meleeIdle);
        return true;
    }
    if (const auto* roll = std::get_if<st::AnimMotionData>(&n)) {
        rollEnter(*roll);
        return true;
    }
    if (const auto* dodgeLand = std::get_if<st::JumpDodgeLandRequest>(&n)) {
        dodgeLandEnter(*dodgeLand);
        return true;
    }
    if (const auto* roll = std::get_if<st::RollRequest>(&n)) {
        dodgeRollEnter(*roll);
        return true;
    }
    if (const auto* hit = std::get_if<st::HitReactRequest>(&n)) {
        hitEnter(*hit);
        return true;
    }
    if (const auto* recover = std::get_if<st::ReactRecoverRequest>(&n)) {
        recoverEnter(*recover);
        return true;
    }
    Requests rq(*this);
    RunExits rx(*this, rq);
    const RunFrame rf = runFrame();
    if (const auto* land = std::get_if<st::JumpLandData>(&n)) {
        run.enterLanding(rf, *land, rx); state = State::JumpLand;
    } else if (const auto* melee = std::get_if<st::MeleeLandData>(&n)) {
        run.enterMeleeLanding(rf, *melee, rx);
        state = State::MeleeLand;
    } else {
        run.enter(rf, std::get<st::RunEnterData>(n), rx); state = State::Run;
    }
    return true;
}

void HostGround::Impl::leaveActive() {
    switch (state) {
        case State::Roll: dodgeRollExit(); return;
        case State::RollLand: rollExit(); return;
        case State::HitReact: hitExit(); return;
        case State::ReactRecover: recoverExit(); return;
        case State::Idle:
        case State::IdleChargeJump:
        case State::JumpLandIdle:
        case State::MeleeLandIdle:
        case State::JumpDodgeLand:
        case State::AimModeIdle: idleExit(); return;
        case State::Run:
        case State::JumpLand:
        case State::MeleeLand: {
            Requests rq(*this);
            RunExits rx(*this, rq);
            run.leave(runFrame(), rx);
            state = State::None;
            return;
        }
        case State::None: break;
    }
    throw std::logic_error("HostGround: leave without a ground state");
}

HostGround::HostGround(SwingAnim& anim, HostMover& mover, HostRun& run, uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(anim, mover, run, rng)) {}
HostGround::~HostGround() = default;

void HostGround::reset() {
    m_->state = State::None;
    m_->flags = 0;
    m_->next = {};
    m_->run.reset();
}

uint32_t HostGround::macro() const {
    return m_->state == State::JumpLand || m_->state == State::MeleeLand ? m_->run.macro() : m_->flags;
}

bool HostGround::requestIdle(const GroundFrame& f, const st::TransitionIdleArgs& a, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    return Impl::Requests(m).idle(a);
}

bool HostGround::requestRun(const GroundFrame& f, const st::TransitionRunArgs& a, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    return Impl::Requests(m).run(a);
}

bool HostGround::requestAimIdle(const GroundFrame& f, uint32_t anim, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    return Impl::Requests(m).aimIdle(anim, false);
}

void HostGround::request(const st::RunEnterData& data) { m_->next = data; }
void HostGround::request(const st::JumpLandIdleData& data) { m_->next = data; }
void HostGround::request(const st::JumpLandData& data) { m_->next = data; }
void HostGround::request(const st::AnimMotionData& data) { m_->next = data; }
void HostGround::request(const st::MeleeLandData& data) { m_->next = data; }
void HostGround::request(const st::MeleeLandIdleData& data) { m_->next = data; }
void HostGround::request(const st::JumpDodgeLandRequest& data) { m_->next = data; }
void HostGround::request(const st::RollRequest& data) { m_->next = data; }
void HostGround::request(const st::HitReactRequest& data) { m_->next = data; }
void HostGround::request(const st::ReactRecoverRequest& data) { m_->next = data; }

void HostGround::hitReact(const GroundFrame& f, GroundHost& h, const st::HitReactRequest& data) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.falling = false;
    m.next = data;
    if (m.state != State::None) m.leaveActive();  // the mode's first frame has no ground state yet
    if (!m.enterNext()) throw std::logic_error("HostGround: hit react without its request");
}

void HostGround::leave(const GroundFrame& f, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.falling = false;
    m.next = {};
    if (m.state != State::None) m.leaveActive();  // the mode's first frame has no ground state yet
}

void HostGround::enterRequested(const GroundFrame& f, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    if (!m.enterNext()) throw std::logic_error("HostGround: enter without a request");
}

bool HostGround::frame(const GroundFrame& f, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    m.falling = false;
    switch (m.state) {
        case State::HitReact: {
            Impl::Requests rq(m);
            Impl::HitDriverEnv env(m, rq);
            if (st::HitReactCheckTransitions(m.hitD, env)) {  // vf12 0x11c9910
                m.hitExit();
                return m.enterNext();
            }
            m.hitUpdate();
            return true;
        }
        case State::ReactRecover: {
            Impl::Requests rq(m);
            Impl::RecoverDriverEnv env(m, rq);
            if (st::ReactRecoverCheckTransitions(m.recD, env)) {  // vf12 0x11cb4f0
                m.recoverExit();
                return m.enterNext();
            }
            m.recoverUpdate();
            return true;
        }
        case State::Roll: {
            Impl::Requests rq(m);
            Impl::DodgeRollEnv env(m, rq);
            if (st::RollCheckTransitions(m.rollDr, env)) {  // vf12 0x12fcf70
                m.dodgeRollExit();
                return m.enterNext();
            }
            m.dodgeRollUpdate();
            return true;
        }
        case State::RollLand: {
            m.rollEvents();
            Impl::Requests rq(m); Impl::RollEnv env(m, rq);
            // Type ids only stamp an in-process request; states are selected by the data variant, not serialization.
            if (st::AnimMotionCheckTransitions(m.rollD.am, {0, 0, 0, .04f}, env)) {
                m.rollExit(); return m.enterNext();
            }
            m.rollUpdate(); return true;
        }
        case State::Idle:
        case State::IdleChargeJump:
        case State::JumpLandIdle:
        case State::MeleeLandIdle:
        case State::JumpDodgeLand:
        case State::AimModeIdle: {
            Impl::ProcEnv pe(m);
            Impl::Requests rq(m);
            Impl::DriverEnv de(m, pe, rq);
            bool leave;
            if (m.state == State::JumpDodgeLand) {
                Impl::DodgeLandDriverEnv dd(m, de, rq);
                leave = st::JumpDodgeLandDriverCheck(m.dodgeD, dd);  // vf12 0x12e1750
            } else if (m.state == State::MeleeLandIdle) {
                Impl::MeleeDriverEnv md(m, de, rq);
                leave = st::MeleeLandIdleCheckTransitions(m.meleeD, kMeleeLandIdleGlobals, md);
            } else if (m.state == State::JumpLandIdle) {
                Impl::LandDriverEnv ld(m, de, rq);
                leave = st::JumpLandIdleCheckTransitions(m.landD, ld);
            } else {
                leave = st::IdleDriverCheck(de);
            }
            if (leave) {
                m.idleExit();
                return m.enterNext();
            }
            m.idleUpdate();
            return true;
        }
        case State::Run:
        case State::JumpLand:
        case State::MeleeLand: {
            Impl::Requests rq(m);
            Impl::RunExits rx(m, rq);
            const RunFrame rf = m.runFrame();
            if (m.run.frame(rf, rx)) return true;
            m.state = State::None;
            return m.enterNext();
        }
        case State::None: break;
    }
    throw std::logic_error("HostGround::frame without a ground state");
}

HostGround::State HostGround::state() const { return m_->state; }
bool HostGround::alertedIdle() const { return m_->state == State::Idle && m_->alertedIdle; }
const st::IdleProc& HostGround::idleProc() const { return m_->p; }
const st::IdleDriver& HostGround::idleDriver() const { return m_->d; }

}  // namespace msm2host
