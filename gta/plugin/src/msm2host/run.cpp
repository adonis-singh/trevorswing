#include "actor_events.h"
#include "run.h"

#include <algorithm>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <stdexcept>
#include <unordered_map>

#include "aim.h"
#include "graph_facing.h"
#include "mover.h"
#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"
#include "msm2/mover.h"
#include "msm2/state_air.h"
#include "msm2/stick.h"
#include "perks.h"
#include "ported.h"

namespace msm2host {
namespace {

namespace st = msm2::state;
namespace ag = msm2::animgraph;
using msm2::FloatFromBits;

// .data tunables RunLocal reads (their image values; nothing writes them).
constexpr float kStickMin = FloatFromBits(0x3ca3d70a);     // 0x99c1820, 0.02
constexpr float kDeadZone = FloatFromBits(0x3df5c28f);     // 0x99c1824, 0.12 (vf 0x120 without the raw stick)
constexpr float kInterval = FloatFromBits(0x3dcccccd);     // 0x99e8170, 0.1 (the Update's resend interval)
constexpr float kWalkBand = FloatFromBits(0x3d4ccccd);     // 0x99e8174, 0.05
constexpr st::RunAvoidTuning kAvoid{FloatFromBits(0x3ecccccd), FloatFromBits(0x3ecccccd), 2.0f, 5.0f, 4.0f, 2.0f};
constexpr float kAvoidSlow[2] = {0.75f, FloatFromBits(0x3f333333)};  // 0x99fd418, 0x99fd41c
constexpr uint32_t kGaitVar = 0x6341694;                   // the graph's speed enum variable
// HeroStateMeleeLandLocal's: .data 0x99e8018 (0.5, read only), kStickMin, and u32 0xb23b83c, which the static
// initializer 0x13fb10 sets to crc32_name("HeroStateMeleeLandIdle").
constexpr st::MeleeLandGlobals kMeleeLandGlobals{FloatFromBits(0x3f000000), kStickMin, 0xa0a6ac58};
constexpr uint32_t kAllowIdle = 0x372bbe14;                // AllowIdleTransitionEvent
constexpr uint32_t kDriverName = 0x7a8704f5;               // its DriverName (+0x138, hash +0x144)
// The field after DriverName in the class's name table (.rdata 0x5887f50): +0x148, 1 after the reset vf10 0x20f3ba0.
constexpr uint32_t kIdleFlag = 0xb095e675;

// tools/run_tuning.py's record sizes.
static_assert(sizeof(st::RunSpeedCfg) == 0x38 && sizeof(st::RunSteerCfg) == 0x48 && sizeof(st::RunSpeedTable) == 0x48 &&
              sizeof(st::RunMomentumCfg) == 0x10 && sizeof(st::RunVariant) == 0x10);

template <class T>
void readAll(std::ifstream& in, T* v, size_t n, const std::string& path) {
    in.read(reinterpret_cast<char*>(v), std::streamsize(sizeof(T) * n));
    if (!in) throw std::runtime_error("loadRunTuning: short file " + path);
}

}  // namespace

std::unique_ptr<RunTuning> loadRunTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("loadRunTuning: cannot open " + path);
    char magic[8];
    readAll(in, magic, 8, path);
    const bool landing = std::memcmp(magic, "TSRN0002", 8) == 0;
    if (!landing && std::memcmp(magic, "TSRN0001", 8))
        throw std::runtime_error("loadRunTuning: not TSRN0001/2: " + path);
    auto t = std::make_unique<RunTuning>();
    readAll(in, t->speed, 3, path);
    readAll(in, t->steer, 3, path);
    readAll(in, &t->table, 1, path);
    readAll(in, &t->momentum, 1, path);
    readAll(in, &t->slopeRate, 1, path);
    uint32_t n;
    readAll(in, &n, 1, path);
    t->gaitEnum.resize(n);
    readAll(in, t->gaitEnum.data(), n, path);
    readAll(in, &n, 1, path);
    t->variants.resize(n);
    readAll(in, t->variants.data(), n, path);
    if (landing) {
        RunTuning::LandLimits limits;
        readAll(in, &limits, 1, path);
        t->landLimits = limits;
    }
    if (in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("loadRunTuning: trailing bytes " + path);
    return t;
}

struct HostRun::Impl {
    std::unique_ptr<RunTuning> tun;
    SwingAnim& anim;
    ag::Graph& graph;
    HostMover& hm;
    uint32_t (&rng)[4];

    // MeleeLand's images extend JumpLand's, which extend Run's.
    st::MeleeLandDriver meleeD{};
    alignas(st::RunProc) st::MeleeLandProc meleeP{};
    st::JumpLandDriver& landD = meleeD.land;
    st::JumpLandProc& landP = meleeP.land;
    st::RunDriver& d = landD.run;
    st::RunProc& p = *reinterpret_cast<st::RunProc*>(&landP);
    bool landing = false;
    bool melee = false;  // HeroStateMeleeLand (landing too)
    bool stopTurn = false;  // the landing subscribed JumpLandStopTurnEvent 0x12e6e50 to AllowStopTurnEvent
    uint32_t flags = 0;  // HeroMacroState +0x4c, JumpLand sets/clears 0x40
    st::RunRestart restart{};
    bool active = false;
    double enterTime = 0, procEnterTime = 0;  // State +0xe0 of the driver and of the processor
    float msgTime = -1.0f;                    // StateDriver +0x108: clock of the last message, -1 before one
    uint8_t rootRec[0x78]{};                  // graph +0x5b0 as Run reads it (valid, rotation +4, translation +0x14)
    std::map<uint32_t, std::vector<uint8_t>> action;  // the Action message's members, by name hash
    // The processor's instance pointers: snapshots of host graph instances and their handles.
    std::deque<st::RunLayerInst> insts;
    std::unordered_map<const void*, uint32_t> instHandle;
    const ag::Instance* probe = nullptr;      // the driver's ClipAcquire instance
    // The exit a RunHost call took this frame (RunExit's next state).
    st::RunNext next = st::RunNext::kNone;

    const RunFrame* f = nullptr;
    RunHost* h = nullptr;

    Impl(const std::string& path, SwingAnim& a, HostMover& m, uint32_t (&r)[4])
        : tun(loadRunTuning(path)), anim(a), graph(a.heroGraph()), hm(m), rng(r) {}

    st::TransitionManager& tm() { return *f->tm; }
    msm2::mover::MoverStandard& mv() { return *hm.mover; }
    const st::MoverStandard& smv() const { return *reinterpret_cast<const st::MoverStandard*>(hm.mover); }
    const float* actorXf() const { return reinterpret_cast<const float*>(&hm.actor); }
    msm2::tracker::Tracker& tracker() { return *f->tracker; }
    uint8_t* trackerBytes() { return reinterpret_cast<uint8_t*>(f->tracker); }

    bool exit(st::RunNext n, bool took) {
        if (took) next = n;
        return took;
    }

    st::RunLayerInst* snapshot(const ag::Instance* in) {
        if (!in) return nullptr;
        st::RunLayerInst& s = insts.emplace_back();
        std::memset(&s, 0, sizeof s);
        s.clip = in->cls->hash();
        s.flags = in->flags;
        s.phase = in->phase;
        s.duration = in->duration;
        instHandle[&s] = in->handle;
        return &s;
    }
    uint32_t handleOf(const void* inst) const {
        const auto it = instHandle.find(inst);
        if (it == instHandle.end()) throw std::logic_error("HostRun: instance pointer not from this frame");
        return it->second;
    }

    // Graph +0x5b0: layer 0's root motion from its clip start to now.
    void rootRecord() {
        std::memset(rootRec, 0, sizeof rootRec);
        const ag::Instance* c = graph.Current(0);
        if (!c) return;
        const ag::Graph::RootPose r = anim.rootMotion(*c, 0.0f, c->Time());
        rootRec[0] = 1;
        std::memcpy(rootRec + 4, &r.q, 16);
        std::memcpy(rootRec + 0x14, &r.t, 12);
    }
    st::RunFrameIn frameIn() {
        rootRecord();
        st::RunFrameIn in{};
        in.actorXf = actorXf();
        in.cache1c0 = false;  // HeroPointerCache +0x1c0: no object on the host
        in.graphRoot = rootRec;
        in.graphSide = Layer0FrameRoot(anim, graph).t.x;  // graph +0x54c
        in.stickMin = kStickMin;
        in.walkBand = kWalkBand;
        in.frameDt = f->frameDt;
        in.avoid = {f->avoid, f->avoidCount, kAvoid, {kAvoidSlow[0], kAvoidSlow[1]}};
        in.tm800 = nullptr;  // null without [cache+0x2c8] (the goto object; none on the host)
        return in;
    }

    // Phase A (its Action message runs the processor's vf15 and the mover move at once), then phase B.
    void update(st::RunLifeEnv& life, st::RunPhaseBEnv& phaseB) {
        h->animAdvance();
        if (landing) landMotion();  // 0x12e6ee0 before Run's motion 0x1308910
        st::RunFrame(d, f->dt, mv(), frameIn(), life);
        st::RunPhaseB(d, {f->now, kInterval}, phaseB);
        insts.clear();
        instHandle.clear();
    }

    struct DriverEnv;
    struct ProcEnv;
    struct LandProcEnv;
    struct LandEnterEnv;
    struct LandCheckEnv;
    struct LandJumpEnv;
    struct MeleeEnv;
    struct LandMotionEnv;
    void landMotion();
};

// HeroStateJumpLandLocal's motion prologue calls on the hero graph, the actor, the perks and the input.
struct HostRun::Impl::LandMotionEnv final : st::JumpLandMotionEnv {
    Impl& m;
    explicit LandMotionEnv(Impl& i) : m(i) {}
    bool Clip(float* time) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return false;
        *time = float(msm2::sf(c->duration) * msm2::sf(c->phase));
        return true;
    }
    float ClipRange(uint32_t key) override {
        const auto e = m.graph.FirstEvent(*m.graph.Current(0), key);
        return e ? e->time : -1.0f;
    }
    Vec3 ActorForward() override { return {m.hm.actor.r[2].x, m.hm.actor.r[2].y, m.hm.actor.r[2].z}; }
    void SubscribeStopTurn() override { m.stopTurn = true; }
    bool QuickRecovery() override { return Perks().hasClass(kQuickRecoveryPerk); }
    bool LockedSix() override { return msm2::abilitylock::Locked(*m.f->lock, 6, m.f->now); }
    bool JumpPressed(float window) override { return m.f->input->pressed(0xd69724b0, window); }
};

void HostRun::Impl::landMotion() {
    LandMotionEnv env(*this);
    st::JumpLandMotionPrologue(landD, env);
}

struct HostRun::Impl::ProcEnv final : st::RunProcEnv {
    Impl& m;
    explicit ProcEnv(Impl& i) : m(i) {}
    uint32_t IdleAnim(const st::RunProc& p) override;
    bool StopRate(st::RunProc& p, float* rate) override;
    bool HasGraph() override { return true; }
    uint32_t GraphU(uint32_t hash) override { return m.graph.Tag(hash); }
    void GraphTag(uint32_t hash, uint32_t v) override { m.graph.SetTag(hash, v); }
    void GraphInt(uint32_t hash, int32_t v) override { m.graph.SetVarInt(hash, v); }
    void GraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    uint32_t EnumHash(int32_t i) override { return m.tun->gaitHash(i); }
    bool Ride(float*, Vec3*, float*, float*) override { return false; }  // no ride component 0xc2356e0 on the hero
    float RideBank() override { throw std::logic_error("HostRun: ride bank without a ride"); }
    const st::RunSteerCfg& SteerCfg(int32_t gait) override {
        return m.tun->steer[gait == st::kGaitSprint ? 2 : gait == st::kGaitWalk ? 0 : 1];
    }
    Mat4 ActorXform() override { return m.hm.actor; }
    st::RunLayerInst* LayerInstance() override { return m.snapshot(m.graph.Current(0)); }
    float Dt() override { return m.f->dt; }
    float GraphVarF(uint32_t hash) override { return m.graph.Var(hash); }  // 0x28d2a10 on a float variable
    float SlopeRate() override { return m.tun->slopeRate; }
    float LayerDuration() override { return m.graph.LayerDuration(0); }
    float LayerTime() override { return m.graph.LayerTime(0); }
    bool LayerLooping() override {
        const ag::Instance* c = m.graph.Current(0);
        return c && (c->flags >> 2 & 1);
    }
    float LayerPhase() override { return m.graph.LayerPhase(0); }
    // 0x28cc530: the length of the clip's root translation over [0, duration - 1e-4] divided by the duration; 0
    // without a clip or with a duration of at most 1e-4.
    float LayerRootSpeed() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c || !(c->duration > 1e-4f)) return 0.0f;
        return msm2::Len(m.anim.rootMotion(*c, 0.0f, c->duration - 1e-4f).t) / c->duration;
    }
    float TimeInState() override { return float(m.f->now - m.procEnterTime); }
    uint32_t VariantCount() override { return uint32_t(m.tun->variants.size()); }
    const st::RunVariant& Variant(uint32_t i) override { return m.tun->variants.at(i); }
    uint32_t Random() override { return msm2::anim::Xorshift128(m.rng); }
    uint32_t AvoidFlags() override { return 0; }  // [cache+0x2c0] +0x174: 0 on MSM2's flat take
    bool WeaponActive() override { return false; }  // STAND-IN: combat [cache+0xd0] not hosted
    void* LinkedGraph() override { return nullptr; }  // no component 0xbae4b00 on the hero
    void* Instance(void* graph, uint32_t cls) override {
        if (graph) throw std::logic_error("HostRun: instance on a linked graph");
        return m.snapshot(m.graph.CurrentOf(cls));
    }
    void* Request(uint32_t clip, float blend) override { return m.snapshot(m.graph.ByHandle(m.graph.Request(clip, blend))); }
    void PinTag(void* inst, uint32_t hash) override {
        m.graph.HandleInstance(m.handleOf(inst));
        m.graph.PinTag(hash, true);
    }
    void PinValue(void* inst, uint32_t hash) override {
        m.graph.HandleInstance(m.handleOf(inst));
        m.graph.SetInstanceFlag(hash);
    }
    bool Looping(void* inst) override { return static_cast<const st::RunLayerInst*>(inst)->flags >> 2 & 1; }
    void SetClock(void* inst, uint16_t loops, float phase) override {
        m.graph.SetInstancePhase(m.handleOf(inst), loops, phase);
    }
    void Release(void* inst) override { m.graph.Release(m.handleOf(inst)); }
    void ClipFx(uint32_t) override {}  // STAND-IN: foot effects component 0xb1f1820 not hosted
    float ActorScale() override { return 1.0f; }
    bool HasStopTarget() override { return false; }  // no component 0xb1f8210 on the hero
    float StopDistance() override { throw std::logic_error("HostRun: stop distance without a stop target"); }
    void SetRate(float rate, int layer) override { m.graph.SetRate(rate, layer); }
    bool MessageField(uint32_t key, void* dst, uint32_t size) override {
        const auto it = m.action.find(key);
        if (it == m.action.end()) return false;
        if (it->second.size() < size) throw std::logic_error("HostRun: message member smaller than its read");
        std::memcpy(dst, it->second.data(), size);
        return true;
    }
    void MoverMove(const Vec3& disp, const Vec3& facing, bool turn) override {
        msm2::mover::Move(m.mv(), disp, facing, turn, false, m.hm);
    }
    bool LocalActor() override { return true; }
    void HeadLook(float, float, float, float, float* yawOut, float* pitchOut) override {
        *yawOut = 0.0f;  // STAND-IN: the processor's head look layer is not hosted
        *pitchOut = 0.0f;
    }
    bool HasFootFx() override { return false; }  // STAND-IN: foot effects [cache+0x318] not hosted
    void FootFxParam(uint32_t, uint32_t) override { throw std::logic_error("HostRun: foot effects"); }
    void FootFxParamOff(uint32_t) override { throw std::logic_error("HostRun: foot effects"); }
    void FootFxBegin() override { throw std::logic_error("HostRun: foot effects"); }
    void FootFxEnd() override { throw std::logic_error("HostRun: foot effects"); }
    bool FootFxKeep() override { throw std::logic_error("HostRun: foot effects"); }
    void Sound(uint32_t event, float, float) override { sendActorEvent(event); }  // a, b: the send's own arguments
    void InitProcessor() override {}
    void SetProcFlags(uint32_t) override {}
    const st::RunSpeedTable& BaseSpeedTable() override { return m.tun->table; }
    void AbilityUnlock() override { msm2::abilitylock::Release(*m.f->lock, 1, 3); }  // 0x33cf200 vf11(1, 3)
    void CameraHint(uint32_t) override {}  // STAND-IN: MSM2's camera hint [cache+0x98] +0x6c
    void StateTag(int32_t) override {}     // no [cache+0x2d8] on the host
    void Subscribe() override {}           // the host runs the handlers directly
    void BaseOnEnter() override { m.procEnterTime = m.f->now; }
    void WeaponModes() override {}  // STAND-IN: combat [cache+0xd0] not hosted
    void HeroGraphRequest(uint32_t) override {}  // STAND-IN: [cache+0x1f0] graph not hosted
    void BaseOnExit() override {}
    void FootFxStop() override {}
    void ReleaseClass(uint32_t cls) override { m.graph.Remove(cls); }
    void RestartLayer(uint32_t layer) override { m.graph.Restart(int(layer)); }
};

struct HostRun::Impl::DriverEnv final : st::RunLifeEnv, st::RunTransitionsEnv, st::RunPhaseBEnv {
    Impl& m;
    ProcEnv& proc;
    DriverEnv(Impl& i, ProcEnv& p) : m(i), proc(p) {}

    // RunStateEnv
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), true); }
    float TimeInState() override { return float(m.f->now - m.enterTime); }
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    Mat4 ActorXform() override { return m.hm.actor; }
    // 0x3676890 on the game clock (the phase flags' clock bits are clear on the host).
    float PhaseTimerAge() override { return std::max(float(m.f->now) - m.d.phaseStart, 0.0f); }

    // RunPhaseEventsEnv
    uint32_t EventTimes(uint32_t hash, float* out, uint32_t max) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return 0;
        const std::vector<ag::Graph::Event> ev = m.graph.EventsOf(*c, hash);
        const uint32_t n = std::min(uint32_t(ev.size()), max);
        for (uint32_t i = 0; i < n; ++i) out[i] = ev[i].time;
        return n;
    }
    float EventTime(uint32_t hash) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return -1.0f;
        const auto e = m.graph.FirstEvent(*c, hash);
        return e ? e->time : -1.0f;
    }
    st::RunIdleEvents AllowIdleEvents() override {
        st::RunIdleEvents r{};
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return r;
        const auto field = [](const ag::Graph::Event& e) {
            const uint32_t* v = e.ev->Field(kDriverName);
            const uint32_t* flag = e.ev->Field(kIdleFlag);
            return st::RunIdleEvent{v ? int32_t(*v) : 0, uint8_t(flag ? *flag : 1)};
        };
        const float now = c->Time();
        for (const ag::Graph::Event& e : m.graph.EventsOf(*c, kAllowIdle))
            if (e.time <= now) {
                r.track = true;
                r.trackEv = field(e);
            }
        if (const auto e = m.graph.FirstEvent(*c, kAllowIdle)) {
            r.cfg = true;
            r.cfgTime = e->time;
            r.cfgEv = field(*e);
        }
        return r;
    }

    // RunPhaseEnv
    float PhaseClock() override { return float(m.f->now); }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool GraphNearEnd() override { return m.graph.NearEnd(0.05f, 0); }
    bool LayerLooping() override { return proc.LayerLooping(); }
    bool GraphRunning() override {
        // 0x1305251: graph +0xa0 layer presence and +0xa8 ended mask. Release retains fading instances.
        return !m.graph.Layer(0).empty() && !(m.graph.Completion().ended & 1);
    }
    bool AvoidHoldsGait() override { return false; }
    bool HasCombat() override { return false; }  // STAND-IN: combat component 0xb2639b0 not hosted
    int32_t CrowdMode() override { return 0; }
    void ClearMoverFacingSpeed() override { m.mv().facingSpeed = 0.0f; }
    // 0x32580f0(entity, hash, 1): a registered class must also resolve a clip through 0x28d7b40.
    bool ClipAvailable(uint32_t hash) override {
        return m.graph.data().classes.count(hash) != 0 && m.graph.Ready(m.graph.Probe(hash)) != 0;
    }
    int32_t GaitIndex() override {
        const uint32_t v = proc.GraphU(kGaitVar);
        const std::vector<uint32_t>& e = m.tun->gaitEnum;
        for (size_t i = 0; i < e.size(); ++i)
            if (e[i] == v) return int32_t(i);
        return -1;
    }
    int32_t CurrentClipId() override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? int32_t(c->cls->hash()) : 0;
    }
    bool ClipAcquire(uint32_t hash) override {
        if (!m.graph.data().classes.count(hash)) {
            m.probe = nullptr;
            return false;
        }
        m.probe = &m.graph.Probe(hash);
        return true;
    }
    void ClipVar(uint32_t var, int32_t index) override {
        m.graph.SetInstanceTag(*m.probe, var, m.tun->gaitHash(index));
    }
    void ClipEnum(uint32_t var, int32_t value) override { m.graph.SetInstanceVar(*m.probe, var, uint32_t(value)); }
    bool ClipReady() override { return m.probe && m.graph.Ready(*m.probe) != 0; }  // 0x28d7b40
    void ClipRelease() override { m.probe = nullptr; }

    // RunFacingEnv
    bool CameraFacing(Vec3*) override { return false; }  // HeroMacroState is never in a camera-facing mode here
    bool RequestFacing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
        GraphFacing w{m.anim, m.graph, m.hm.actor, m.f->dt};
        return msm2::anim::RequestFacing(r, facing, w);
    }

    // RunMotionEnv
    void MotionClipLookup() override { (void)m.graph.Current(0); }  // 0x13031ed: actual current lookup, result unused
    const st::RunSpeedCfg& SpeedCfg(int32_t gait) override {
        return m.tun->speed[gait == st::kGaitWalk ? 0 : gait == st::kGaitSprint ? 2 : 1];
    }
    const st::RunSteerCfg& SteerCfg(int32_t gait, bool sprint) override {
        return m.tun->steer[sprint ? 2 : gait == st::kGaitWalk ? 0 : 1];
    }

    // RunInputEnv
    const st::RunSpeedTable& SpeedTable() override { return m.tun->table; }
    // 0x10badb0: HeroMacroState vf 0x60(0x3000000), HeroAbilityLock vf14(0x14), or HeroMoverManager +0xecc == 2 or
    // (+0xecc == 0 and +0xec8 or +0xec4 == 2); +0xec8 is 0x1453880(actor)'s component mode each mover batch, 2 when
    // 0x11387b0 and 0x11385e0([cache+0xb8], 1). InputMode 0x10bac40 returns 2 exactly on this same full-stick
    // predicate. Repaired post0005 takes: modes (1, 0, 0), rn_full false on all 2,433 calls.
    bool WalkStickFull() override {
        return (m.f->inputHost->macroFlags() & 0x3000000) != 0 ||
               msm2::abilitylock::Locked(*m.f->lock, 0x14, m.f->now) || m.f->inputHost->moverMode() == 2;
    }
    float TrackerSprintBonus() override {
        float v;
        std::memcpy(&v, m.trackerBytes() + 0x32c, 4);
        return v;
    }
    // 0x10a7a00, the melee drag: 0 while the hero health's melee hit count ([cache+0x98] +0x4c) is under
    // SharedHeroHealthConfig (SharedHeroConfig +0x880) MeleeMoveDragHitsMin, else MeleeMoveDragAmountMin..Max by where
    // it lies in HitsMin..Max; Run subtracts it from the run maximum. The host hero takes no melee hits. Repaired
    // post0005 takes: hits 0 and return 0 on all 2,433 calls; rn_shared drag's HitsMin = 1.95, HitsMax = 4.
    float RunSpeedCut() override { return 0.0f; }

    // RunStickEnv
    bool HasRawStickComponent() override { return false; }  // no component 0xb1f8110 on the hero
    Vec3 StickDir(float t) override {  // vf 0x120 0x1305460
        const bool raw = m.d.rawStick != 0;
        const msm2::stick::Args a{true, t, raw ? 0.0f : kDeadZone, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY,
                                  raw, !raw, 0};
        return m.f->input->stickWorld(a, nullptr, nullptr, *m.f->inputHost);
    }
    float StickMagnitude() override { return m.tm().f7d4; }  // 0x1136cb0: TM +0x7d4
    bool HalfStickZone() override { return false; }
    void StickModify(Vec3*, float*) override {}  // 0xf31670 leaves both (no tracker stick assist on the ground)
    int32_t InputMode() override { return m.f->inputHost->moverMode(); }
    // vf 0x150 0x1305810: +0x23c is 1 or 5 and not 0x11385e0(tm, 1) ([cache+0x128] +0x68, no alert object here).
    bool Vf150() override { return ((m.d.inputMode - 1) & ~4) == 0; }
    bool RunButton() override { return (m.tm().f802 >> 6) & 1; }  // TM_Bit802_6 0x1138aa0
    // 0xf33050(trk, sprint): +0x770 bit 1 = sprint (+0x3fc = clock when it clears); then the charge +0x2fc.
    float TrackerStep() override {
        uint8_t& b = m.trackerBytes()[0x770];
        if ((b & 2) && !m.d.sprint) {
            const float now = float(m.f->now);
            std::memcpy(m.trackerBytes() + 0x3fc, &now, 4);
        }
        b = uint8_t((b & 0xfd) | (m.d.sprint ? 2 : 0));
        return m.tracker().charge;
    }

    // RunAvoidEnv, RunWallEnv
    void AvoidBump() override {}  // no [cache+0x2b0] on the host
    bool WallComponent(Vec3*) override { return false; }  // no component 0xc22b880 on the hero
    void WallContactEnded(uint8_t) override {}  // STAND-IN: [cache+0x2b8] not hosted

    // RunFrameEnv
    void PhaseEvents(st::RunDriver& d) override {
        st::RunPhaseEvents(d, *this);
        if (m.landing) st::RunAllowIdleTransitions(d, *this);  // JumpLand vf40 0x12e68f0
    }
    void SprintEffects(st::RunDriver& d, const st::RunFrameIn& in) override {
        if (m.landing) st::JumpLandVf51(m.landD);
        else st::RunFrameEnv::SprintEffects(d, in);
    }
    void ComponentTick(float) override {}  // STAND-IN: 0x29ba030 driver batch
    void LiftFeet(const Vec3& v) override { msm2::mover::SetCapsuleLift(m.hm.lifts, m.mv(), v, 0, 2.0f, 1, 0); }
    bool IsMaryJane() override { return false; }
    bool GotoActive() override { return false; }
    bool StickGate(const Vec3&) override { return true; }  // 0x144ec00: true without a look component target
    bool GotoEntity(const float**) override { throw std::logic_error("HostRun: goto entity"); }
    float GotoAngleMin() override { throw std::logic_error("HostRun: goto angle"); }
    float GotoAngleMax() override { throw std::logic_error("HostRun: goto angle"); }
    bool SprintFxBlocked() override { return false; }
    Vec3 Drift() override { return {0, 0, 0}; }  // no drift component 0xb1f2010 on the host
    bool ObstaclePush(Vec3*, Vec3*, Vec3*, Vec3*) override { return false; }  // 0xf31e30 false in free roam
    void SendAction(const st::RunAction& a) override {
        m.action.clear();
        const auto put = [&](uint32_t key, const auto& v) {
            const uint8_t* b = reinterpret_cast<const uint8_t*>(&v);
            m.action[key].assign(b, b + sizeof v);
        };
        put(0xcb86ef8f, a.motion), put(0xb37847ee, a.facing), put(0x71e819a6, a.stick), put(0xc9a08f92, a.f1e8);
        put(0xc6d5613e, a.animRateScale), put(0xbcb74ebf, a.direction), put(0x8011f4c8, a.gait);
        put(0x7a248ff0, a.snapFacing), put(0x5263ab89, a.f154), put(0xf877c628, a.sprinting);
        put(0x955047ae, a.f34fBit2), put(0x31b78a49, a.twist), put(0xcb342342, a.cb342342);
        m.msgTime = float(m.f->now);
        st::RunProcMessage(m.p, m.mv(), m.f->now, proc);
    }
    const st::RunMomentumCfg& MomentumCfg() override { return m.tun->momentum; }
    void ForcedGaitEnded() override {}  // no [cache+0xa8] forced gait object on the host
    void TimersEnded() override {}      // STAND-IN: timers 0x11a12d0 / 0x11a12a0
    void SetSprinting(uint8_t) override {}  // STAND-IN: MSM2's camera manager sprint flag 0x1060780
    bool HasEffect() override { return false; }  // STAND-IN: [cache+0x1a0] effect not hosted
    bool EffectWanted() override { throw std::logic_error("HostRun: effect"); }
    void Effect(bool) override { throw std::logic_error("HostRun: effect"); }

    // RunLifeEnv
    void InitDriver() override {}
    const void* MessageType(const char* name) override { return name; }
    uint32_t ClockHandle() override { return 0; }
    void SetRunActive(uint32_t) override {}  // STAND-IN: [cache+0xd8] +0x870
    uint32_t DriftHandle() override { return 0; }
    float ForcedObj78() override { return m.f->macroTime; }
    void GraphJumpFlag(bool on) override { m.graph.flags48 = on ? m.graph.flags48 | 2 : m.graph.flags48 & ~2u; }
    bool MoverPinned() override { return false; }
    void SubscribeUpdate() override {}
    void BaseEnter() override { m.enterTime = m.f->now; }
    void ForcedGaitStarted() override {}
    void TimersStarted() override {}  // STAND-IN: timers 0x119f570 / 0x119f540
    void TimerTag() override {}
    void AimEnter(bool) override {}  // STAND-IN: aim +0x194 / +0x1b4 bit 7 (HostAim has no setters)
    void SubscribeEnter() override {}
    void BaseExit() override {}
    void ReleaseDrift() override {}
    void AimExit() override {}  // STAND-IN: as AimEnter
    void SprintToJump() override {}  // STAND-IN: HTT release / jump blends
    void SprintEnded() override {
        uint8_t& b = m.trackerBytes()[0x770];
        if (b & 2) {
            const float now = float(m.f->now);
            std::memcpy(m.trackerBytes() + 0x3fc, &now, 4);
        }
        b &= 0xfd;
    }
    void MoverManagerExit() override {
        msm2::mover::MoverLifts& l = m.hm.lifts;
        msm2::mover::SetCapsuleLift(l, m.mv(), {0, 0, 0}, l.capsuleWorld, 0.0f, l.capsuleB1, l.capsuleCeiling);
    }
    void ExitEffect() override {}

    // RunTransitionEnv
    bool FreeRunLaunch() override { return m.exit(st::RunNext::kOther, m.h->freeRun()); }
    bool TmTimePassed() override { return m.f->now >= st::TmGet<double>(m.tm(), 0xa80); }
    bool WallRun() override { return m.exit(st::RunNext::kOther, m.h->wallRun()); }
    bool Strafe() override { return false; }
    bool StrafeStand(bool) override { return false; }
    bool AimPreFire(uint32_t) override { return false; }
    bool Tm113b4e0() override { return false; }
    bool PathBlockedStop() override { return m.exit(st::RunNext::kOther, m.h->blockedStop()); }
    bool TransitionIdle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) override {
        return m.exit(st::RunNext::kOther, m.h->idle(flag, anim, dir, blend));
    }
    bool Alerted() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool CombatStance() override { return false; }
    Vec3 MoverFacing() override { return m.mv().facing; }
    float LookYaw() override { return m.f->aim->yaw(); }
    float LookPitch() override { return m.f->aim->pitch(); }
    void LookRefresh(bool) override {
        m.f->aim->update({m.f->dt, m.hm.actor, m.f->camera, m.f->input, m.f->inputHost});
    }
    void SendUpdate(const st::RunUpdate&) override { m.msgTime = float(m.f->now); }  // network replication only

    // RunGroundEnv
    // 0x113b030: the TM transition to state 0xb256be0 while [cache+0xc0] +0x60 == 2 and +0x116; no such component here.
    bool TmBusy() override { return false; }
    bool Death() override { return false; }
    bool Swim() override { return m.h->swim(0, false, nullptr); }
    bool Drag() override { return false; }
    Vec3 FallVelocity() override { return st::MoverPlanarVelocity(m.smv()); }
    bool Fall(const Vec3& vel, bool force, bool sprint) override {
        return m.exit(st::RunNext::kOther, m.h->fall(vel, force, sprint));
    }
    bool Captured(bool, uint32_t, float) override { return false; }
    bool Run() override { return false; }
    bool ProximityPickup() override { return false; }
    bool Tm113b8b0(uint32_t) override { return false; }
    bool PlaceCarryable() override { return false; }
    bool PerchEnter() override { return m.exit(st::RunNext::kOther, m.h->perch()); }
    bool Tm1c0() override { return false; }
    bool Parry() override { return false; }
    bool Tm1f8() override { return false; }
    bool BotStruggle() override { return false; }
    bool Tm170(float) override { return m.exit(st::RunNext::kOther, m.h->melee()); }
    bool Tm688() override { return m.exit(st::RunNext::kOther, m.h->weaponFire()); }
    bool WebYank() override { return false; }
    bool WebZip(uint32_t mode) override { return m.exit(st::RunNext::kOther, m.h->webZip(mode)); }
    bool WebLineFire() override { return m.exit(st::RunNext::kOther, m.h->webLineFire()); }
    bool RunJump() override { return m.exit(st::RunNext::kJump, m.h->jump()); }
    bool Roll(float t) override { return m.exit(st::RunNext::kOther, m.h->roll(t)); }
    bool Tm98() override { return false; }
    bool Tm720() override { return false; }
    bool BeamMove() override { return m.exit(st::RunNext::kOther, m.h->beamMove()); }
    bool GroundWallEngage() override { return m.exit(st::RunNext::kOther, m.h->wallEngage()); }
    bool YankCollectible() override { return false; }

    // RunTransitionsEnv, RunPhaseBEnv
    bool Ready() override { return true; }  // 0x115e000: true without the combat component 0xb2639b0
    void SendLook(float, float) override { m.msgTime = float(m.f->now); }
    void GraphUpdate() override {}  // STAND-IN: 0x28ce350 forced graph evaluation
    void SetCombatMode(uint8_t) override {}
    void SetTurning(bool) override {}  // no [cache+0x128] alert object on the host
    // StateDriver_TimeSinceMessage 0x3678de0.
    float TimeSinceMessage() override {
        return m.msgTime == -1.0f ? 1e6f : float(m.f->now - double(m.msgTime));
    }
};

namespace {
st::RunEnterData landRunData(const st::JumpLandData& data) {
    // Fields retain their recorded bytes; the packed direction +0x43 (0x13020c0, set by the wings landing) decoded as
    // TransitionRun's when the timer +0x3f runs.
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&data);
    st::RunEnterData d{};
    const auto read = [&](auto& out, size_t off) { std::memcpy(&out, b + off, sizeof out); };
    read(d.startClip, 0x23); read(d.clip2a8, 0x27); read(d.turnClip, 0x2b); read(d.idleAnim, 0x2f);
    read(d.forcedTime, 0x33); read(d.forcedGait, 0x37); read(d.forcedSprint, 0x3b); read(d.timer, 0x3f);
    read(d.gaitIndex, 0x45); read(d.flags, 0x46);
    uint16_t packed;
    read(packed, 0x43);
    if (d.timer > 0.0f) d.dir = msm2::UnitVectorUnpack(packed);
    return d;
}
}  // namespace

struct HostRun::Impl::LandProcEnv final : st::JumpLandProcEnv {
    Impl& m;
    ProcEnv& base;
    LandProcEnv(Impl& i, ProcEnv& b) : m(i), base(b) {}
    void RunOnEnter(const st::JumpLandData& data) override {
        st::RunProcEnter(m.p, m.mv(), m.f->now, landRunData(data), base);
    }
    void RunReset() override { st::RunProcInit(m.p, base); }
    void RunOnExit() override { st::RunProcExit(m.p, base); }
    uint32_t RunAnim() override { return st::RunProcIdleAnim(m.p, base.AvoidFlags()); }
    bool RunVf25(float* rate) override { return st::RunProcStopRate(m.p, rate, base); }
    int32_t Mode2a8() override { return 0; }  // no combat stance component
    bool Flag(uint32_t bit) override { return (m.flags & bit) != 0; }
    void SetFlag(uint32_t bit) override { m.flags |= bit; }
    void ClearFlag(uint32_t bit) override { m.flags &= ~bit; }
    bool Combat() override { return false; }
    void RunLandLimits(float* fall, float* speed) override {
        if (!m.tun->landLimits) throw std::logic_error("HostRun: landing requires TSRN0002");
        *fall = m.tun->landLimits->fall;
        *speed = m.tun->landLimits->speed;
    }
    void SetGraphVar(uint32_t name, uint32_t value) override { m.graph.SetTag(name, value); }
    bool GraphHas(uint32_t anim) override { return m.graph.data().classes.count(anim) != 0; }
    void Clear2d8() override {}  // no landing-effect component
};

uint32_t HostRun::Impl::ProcEnv::IdleAnim(const st::RunProc& p) {
    if (!m.landing) return st::RunProcGraphEnv::IdleAnim(p);
    LandProcEnv env(m, *this);
    return st::JumpLandProcAnim(m.landP, env);
}
bool HostRun::Impl::ProcEnv::StopRate(st::RunProc& p, float* rate) {
    if (!m.landing) return st::RunProcGraphEnv::StopRate(p, rate);
    LandProcEnv env(m, *this);
    return st::JumpLandProcVf25(rate, env);
}

struct HostRun::Impl::LandEnterEnv final : st::JumpLandEnterEnv {
    Impl& m;
    DriverEnv& base;
    LandEnterEnv(Impl& i, DriverEnv& b) : m(i), base(b) {}
    void RunOnEnter(const st::JumpLandData& data) override {
        st::RunEnter(m.d, m.p, m.mv(), landRunData(data), m.frameIn(), base);
    }
    void RunReset() override { st::RunActivate(m.d, m.restart, m.mv(), base); }
    int32_t CameraMode() override { return m.h->cameraMode(); }
    void CameraLandBlend() override { m.h->cameraLandBlend(); }
    void SubscribeEvents() override {}  // graph event dispatch in the hosted frame below
};

struct HostRun::Impl::LandJumpEnv final : st::JumpLandJumpEnv {
    Impl& m;
    LandJumpEnv(Impl& i) : m(i) {}
    void TmSetA58(uint8_t events) override { st::TmSet<uint8_t>(m.tm(), 0xa58, events); }
    bool Indoors() override { return false; }  // no indoor traversal restriction component
    bool Tm2a8(uint8_t type, uint32_t flags, const st::SwingJumpData& data) override {
        return m.exit(st::RunNext::kJump, m.h->landingJump(type, flags, data, 0.2f));
    }
    void TrackerJumped() override {
        m.tracker().pad_76f |= 0x20;  // 0xf32200; event 568f249b has no hosted receiver yet
    }
    bool RunJump() override { return m.exit(st::RunNext::kJump, m.h->jump()); }
};

struct HostRun::Impl::LandCheckEnv final : st::JumpLandCheckEnv {
    Impl& m;
    ProcEnv& proc;
    DriverEnv& base;
    LandCheckEnv(Impl& i, ProcEnv& p, DriverEnv& b) : m(i), proc(p), base(b) {}
    uint32_t ProcAnim() override { return proc.IdleAnim(m.p); }
    bool ClipRanges(uint32_t anim, float* end, float* fall, float* length) override {
        if (!m.graph.data().classes.count(anim)) return false;
        const auto& clip = m.graph.Probe(anim);
        const auto range = [&](uint32_t key) {
            const auto e = m.graph.FirstEvent(clip, key);
            return e ? e->time : -1.0f;
        };
        *end = range(0x3bff28c9);
        *fall = range(0x4b4fc056);
        *length = clip.duration;
        return true;
    }
    uint32_t CurrentAnim() override { return uint32_t(base.CurrentClipId()); }
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool GraphA0() override { return m.graph.Current(0) != nullptr; }
    bool GraphA8() override { return m.graph.NearEnd(0.0f, 0); }
    bool GraphEvent() override { return base.LayerLooping(); }
    bool Ready() override { return base.Ready(); }
    float TimeInState() override { return base.TimeInState(); }
    Vec3 MoverVelocity() override { return st::MoverVelocity(m.smv(), false); }
    bool Lock128() override { return m.f->aimType != 0; }  // [cache+0x128] +0x68
    bool DriverVf37() override { return st::RunPastStopEnd(m.d, base); }
    bool Jump() override {
        LandJumpEnv env(m);
        return st::JumpLandJump(m.landD, env);
    }
    bool Tm6f8() override { return false; }
    bool Tm700() override { return m.h->swim(0, false, nullptr); }
    bool TmB0(const Vec3& vel) override { return base.Fall(vel, false, false); }
    bool Tm7c0() override { return false; }
    bool Tm68(uint8_t force, uint8_t flag, uint32_t anim) override {
        return m.exit(st::RunNext::kOther, m.h->landingIdle(force != 0, flag != 0, anim));
    }
    bool Tm70(uint32_t mode) override { return m.exit(st::RunNext::kRun, m.h->run(int32_t(mode))); }
    bool Tm1c0() override { return base.Tm1c0(); }
    bool TmF8() override { return base.Parry(); }
    bool Tm1f8() override { return base.Tm1f8(); }
    bool Tm170() override { return base.Tm170(0.2f); }
    bool TmC8() override { return base.Roll(0.2f); }
    bool Tm330() override { return base.FreeRunLaunch(); }
    bool Tm78() override { return false; }  // 0x11035c0 only restarts Run with a stop-target component
    bool Tm260() override { return false; }
    bool Tm270() override { return base.WebYank(); }
    bool Tm3e0() override { return base.WebZip(2); }
    bool Tm490() override { return false; }
    bool Tm688() override { return base.Tm688(); }
    bool Tm640() override { return base.GroundWallEngage(); }
    bool Tm6b8() override { return base.BeamMove(); }
    bool Tm6f0(const st::StrafeStandData&) override { return false; }
    bool Tm6e8() override { return false; }
    bool Tm250() override { return base.YankCollectible(); }
    bool Vf52(const st::JumpLandDriver& d, bool a, uint32_t anim) override;
};

// HeroStateMeleeLandLocal's calls. The host runs no melee move: MeleeLand is entered with the empty move handle, so
// the targets, the lock-on target and the target actor stay 0 (the driver's arrays are only filled from a move).
struct HostRun::Impl::MeleeEnv final : st::MeleeLandEnv {
    Impl& m;
    ProcEnv& proc;
    DriverEnv& base;
    MeleeEnv(Impl& i, ProcEnv& p, DriverEnv& b) : m(i), proc(p), base(b) {}
    void LandReset() override {
        LandEnterEnv env(m, base);
        st::JumpLandDriverReset(m.landD, env);
    }
    void LandOnEnter(const st::MeleeLandData& data) override {
        LandEnterEnv env(m, base);
        st::JumpLandDriverOnEnter(m.landD, data.land, env);
    }
    bool LandCheck() override {
        LandCheckEnv env(m, proc, base);
        return st::JumpLandCheckTransitions(m.landD, env);
    }
    void RunOnExit() override { st::RunExit(m.d, m.next, m.restart, base); }
    bool LandIdle(bool a, uint32_t anim) override {
        LandCheckEnv env(m, proc, base);
        return st::JumpLandIdle(m.landD, a, anim, env);
    }
    const st::MeleeMove* Move(uint32_t move) override {
        if (move) throw std::logic_error("HostRun: melee move handle (no melee moves on the host)");
        return nullptr;  // 0xfbe2c0 of the empty handle
    }
    // [cache+0x208], the lock-on (always there: 0x124fed0 calls 0xfc6630 without a test), is not hosted. With target 0
    // and no lock targets (no entities) 0xfc6630 writes only its +0x2f8..+0x308 and +0xf0 bit 1, which OnExit's
    // 0xfc5da0 clears; no hosted code reads them.
    void LockOnSet(uint32_t target, float) override {
        if (target) throw std::logic_error("HostRun: melee lock-on target");
    }
    bool TargetActor(uint32_t target) override {
        if (target) throw std::logic_error("HostRun: melee target actor");
        return false;  // 0x28a8970 of the empty handle
    }
    void EffectsTime(float) override { throw std::logic_error("HostRun: melee effects without a target actor"); }
    bool HasLockOn() override { return true; }
    void LockOnClear() override {}  // 0xfc5da0: the lock-on's words above
    float GraphTime() override { return m.graph.LayerTime(0); }
    bool JumpPressed() override { return m.f->input->pressed(0xd69724b0, 0.2f); }
    bool Tm148(const st::TransitionWindow&) override {
        throw std::logic_error("HostRun: melee TM +0x148 without a move target");
    }
    float TimeInState() override { return base.TimeInState(); }
    float StickMag() override { return m.tm().f7d4; }  // 0x1136cb0: TM +0x7d4
    bool HasGoto() override { return false; }           // no [cache+0x2c8] on the host
    uint8_t GotoStance() override { throw std::logic_error("HostRun: goto stance without a goto"); }
    bool RequestLandIdle(const st::MeleeLandIdleData& data) override {
        return m.exit(st::RunNext::kOther, m.h->meleeLandIdle(data));
    }
};

bool HostRun::Impl::LandCheckEnv::Vf52(const st::JumpLandDriver& d, bool a, uint32_t anim) {
    if (!m.melee) return st::JumpLandIdle(d, a, anim, *this);
    MeleeEnv env(m, proc, base);
    return st::MeleeLandIdleRequest(m.meleeD, a, anim, kMeleeLandGlobals, env);
}

HostRun::HostRun(const std::string& tuningPath, SwingAnim& anim, HostMover& mover, uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(tuningPath, anim, mover, rng)) {}
HostRun::~HostRun() = default;

void HostRun::reset() {
    m_->active = false;
    m_->landing = false;
    m_->melee = false;
    m_->flags = 0;
    m_->restart = {};
}


void HostRun::enter(const RunFrame& f, const st::RunEnterData& data, RunHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    Impl::ProcEnv pe(m);
    Impl::DriverEnv de(m, pe);
    m.landing = false;
    m.melee = false;
    m.meleeD = {};
    m.meleeP = {};
    m.msgTime = -1.0f;
    st::RunActivate(m.d, m.restart, m.mv(), de);
    st::RunProcInit(m.p, pe);
    st::RunEnter(m.d, m.p, m.mv(), data, m.frameIn(), de);
    st::RunProcEnter(m.p, m.mv(), f.now, data, pe);
    m.active = true;
    m.update(de, de);
}

void HostRun::enterLanding(const RunFrame& f, const st::JumpLandData& data, RunHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    Impl::ProcEnv pe(m);
    Impl::DriverEnv de(m, pe);
    Impl::LandProcEnv lp(m, pe);
    Impl::LandEnterEnv ld(m, de);
    m.meleeD = {};
    m.meleeP = {};
    m.landing = true;
    m.melee = false;
    m.stopTurn = false;
    m.msgTime = -1.0f;
    st::JumpLandDriverReset(m.landD, ld);
    st::JumpLandProcReset(m.landP, lp);
    st::JumpLandDriverOnEnter(m.landD, data, ld);
    st::JumpLandProcOnEnter(m.landP, data, lp);
    m.active = true;
    m.update(de, de);
}

void HostRun::enterMeleeLanding(const RunFrame& f, const st::MeleeLandData& data, RunHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    Impl::ProcEnv pe(m);
    Impl::DriverEnv de(m, pe);
    Impl::LandProcEnv lp(m, pe);
    Impl::MeleeEnv me(m, pe, de);
    m.meleeD = {};
    m.meleeP = {};
    m.landing = true;
    m.melee = true;
    m.stopTurn = false;
    m.msgTime = -1.0f;
    st::MeleeLandDriverReset(m.meleeD, kMeleeLandGlobals, me);  // vf10 0x124fe90
    st::JumpLandProcReset(m.landP, lp);                         // processor vf10 is JumpLand's
    st::MeleeLandDriverOnEnter(m.meleeD, data, me);             // vf11 0x124fed0
    st::MeleeLandProcOnEnter(m.meleeP, data, lp);               // processor vf11 0x124f500
    m.active = true;
    m.update(de, de);
}

bool HostRun::frame(const RunFrame& f, RunHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    Impl::ProcEnv pe(m);
    Impl::DriverEnv de(m, pe);
    m.next = st::RunNext::kNone;
    // Run's update subscription 0x1307b90 (vf10 0x130275f, key AllowIdleTransitionEvent 0xba46060): every clip
    // AllowIdleTransitionEvent sets +0x210 to its DriverName (+0x144) and +0x34f bit 3 to its flag (+0x148), so
    // Move_Intro's second event (DriverName none) clears Move_Intro_ToOutro ~0.3 s into the start
    // (dev/claude_ground_watch_allowidle2: writes at 0x1307b9c of 0x99e7ea4c, then 0).
    for (const auto& e : m.graph.Events()) {
        if (e.ev->type != kAllowIdle) continue;
        const uint32_t* v = e.ev->Field(kDriverName);
        const uint32_t* flag = e.ev->Field(kIdleFlag);
        m.d.allowIdleValue = v ? int32_t(*v) : 0;
        m.d.f34f = uint8_t((m.d.f34f & 0xf7) | ((flag ? *flag : 1) & 1) << 3);
    }
    if (m.landing) {
        for (const auto& e : m.graph.Events()) {
            if (e.ev->type == 0x36671470 && m.stopTurn) st::JumpLandStopTurnEvent(m.landD);  // AllowStopTurnEvent
            if (e.ev->type != 0x2d62526c && e.ev->type != 0xb9c3ece6) continue;
            const auto* anim = e.ev->Field(0x3f6b1c39);  // HandspringExitOnEvent.JumpDriverName, parsed hash +0x144
            const auto* resume = e.ev->Field(0xb6db6492);  // HandspringExitOffEvent.ResumeStandardJumps (+0x138)
            st::JumpLandEvent(m.landD, e.ev->type, anim ? *anim : 0, uint8_t(resume ? *resume : 0));
        }
    }
    bool leave;
    if (m.melee) {
        Impl::MeleeEnv env(m, pe, de);
        leave = st::MeleeLandCheckTransitions(m.meleeD, env);  // vf12 0x1250000
    } else if (m.landing) {
        Impl::LandCheckEnv env(m, pe, de);
        leave = st::JumpLandCheckTransitions(m.landD, env);
    } else {
        leave = st::RunTransitions(m.d, de);
    }
    if (leave) {
        if (m.next == st::RunNext::kNone) throw std::logic_error("HostRun: a transition without a RunHost exit");
        if (m.melee) {
            Impl::MeleeEnv env(m, pe, de);
            st::MeleeLandDriverOnExit(m.meleeD, env);  // vf13 0x12500e0: Run's, then the lock-on's clear
        } else {
            st::RunExit(m.d, m.next, m.restart, de);
        }
        if (m.landing) {
            Impl::LandProcEnv env(m, pe);
            st::JumpLandProcOnExit(env);  // MeleeLand's vf13 0x124f510 jumps to it
        } else st::RunProcExit(m.p, pe);
        m.landing = false;
        m.melee = false;
        m.stopTurn = false;
        m.active = false;
        return false;
    }
    m.update(de, de);
    return true;
}

void HostRun::leave(const RunFrame& f, RunHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    Impl::ProcEnv pe(m);
    Impl::DriverEnv de(m, pe);
    m.next = st::RunNext::kOther;
    if (m.melee) {
        Impl::MeleeEnv env(m, pe, de);
        st::MeleeLandDriverOnExit(m.meleeD, env);
    } else {
        st::RunExit(m.d, m.next, m.restart, de);
    }
    if (m.landing) {
        Impl::LandProcEnv env(m, pe);
        st::JumpLandProcOnExit(env);
    } else st::RunProcExit(m.p, pe);
    m.landing = false;
    m.melee = false;
    m.stopTurn = false;
    m.active = false;
}

bool HostRun::active() const { return m_->active; }
uint32_t HostRun::macro() const { return m_->flags; }
const RunTuning& HostRun::tuning() const { return *m_->tun; }
const st::RunDriver& HostRun::driver() const { return m_->d; }
const st::RunProc& HostRun::proc() const { return m_->p; }

}  // namespace msm2host
