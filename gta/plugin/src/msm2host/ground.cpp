#include "ground.h"

#include <cstring>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <variant>
#include <vector>

#include "aim.h"
#include "graph_facing.h"
#include "mover.h"
#include "msm2/anim_facing.h"
#include "msm2/anim_initanim.h"
#include "msm2/animgraph.h"
#include "msm2/mover.h"
#include "msm2/state_run_request.h"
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
constexpr uint32_t kAllowRun = 0x1f2f2bea;    // AllowRunTransitionEvent
constexpr uint32_t kEnableIntros = 0x8e660680;  // its EnableIntros (+0x138)
// HeroFlavorAnimFidgetData as vf29 reads it (+8 FidgetIntervalMin .. +0x14 LongFidgetIntervalMax): the class defaults
// (vf10 0x1f03050: 3, 5, 30, 60) under heroconfigshared.config's FlavorAnim.FidgetData (Max 8, LongMin 10, LongMax 18).
constexpr float kFidgetData[6] = {0.0f, 0.0f, 3.0f, 8.0f, 10.0f, 18.0f};

[[noreturn]] void unhosted(const char* what) { throw std::logic_error(std::string("HostGround: ") + what); }

}  // namespace

struct HostGround::Impl {
    SwingAnim& anim;
    ag::Graph& graph;
    HostMover& hm;
    HostRun& run;
    uint32_t (&rng)[4];

    State state = State::None;
    st::IdleProc p{};
    st::IdleDriver d{};
    double drvEnter = 0, procEnter = 0;  // State +0xe0 of the driver and of the processor
    float msgTime = -1.0f;               // StateDriver +0x108: clock of the last message, -1 before one
    uint8_t look = 0;                    // AimAngleGeneratorLocal +0x1b4 as Idle writes it (bit 5 goes to HostAim)
    std::map<uint32_t, std::vector<uint8_t>> msg;  // the message being built, by member name hash
    // 0x28ce180 handles the processor holds: its class and the probe instance standing for it.
    struct Clip {
        uint32_t cls;
        const ag::Instance* in;
    };
    std::unordered_map<uint32_t, Clip> probes;
    // The ground state a TM request of this frame chose, entered once the current state's OnExits ran.
    std::variant<std::monostate, st::IdleData, st::RunEnterData> next;

    const GroundFrame* f = nullptr;
    GroundHost* h = nullptr;

    Impl(SwingAnim& a, HostMover& m, HostRun& r, uint32_t (&g)[4])
        : anim(a), graph(a.heroGraph()), hm(m), run(r), rng(g) {}

    msm2::mover::MoverStandard& mv() { return *hm.mover; }
    const st::MoverStandard& smv() const { return *reinterpret_cast<const st::MoverStandard*>(hm.mover); }
    st::TransitionManager& tm() { return *f->tm; }
    const std::vector<uint32_t>& gaitEnum() const { return run.tuning().gaitEnum; }
    float now() const { return float(f->now); }

    RunFrame runFrame() const {
        return {f->now, f->dt, f->frameDt, f->camera, f->tm, f->input, f->inputHost, f->aim, f->tracker, f->lock};
    }
    const ag::Instance& probe(uint32_t h) const { return *probes.at(h).in; }

    struct Requests;
    struct ProcEnv;
    struct DriverEnv;
    struct RunExits;

    void idleEnter(const st::IdleData& data);
    void idleExit();
    void idleUpdate();
    bool enterNext();
};

// TransitionIdle, TransitionRun and PathBlockedStop on the host TM: a request for Idle or Run becomes `next`.
struct HostGround::Impl::Requests final : st::TransitionIdleEnv, st::TransitionRunEnv, st::PathBlockedEnv {
    Impl& m;
    explicit Requests(Impl& i) : m(i) {}

    bool idle(const st::TransitionIdleArgs& a) { return st::TransitionIdle(a, uint32_t(m.tm().f7c0), kIdleTypeId, *this); }
    // vf+0x70 TransitionRun(mode, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
    bool runRequest(int32_t mode) {
        return st::TransitionRun({mode, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f},
                                 m.tm(), kStickMin, *this);
    }
    bool blockedStop(bool stick, const Vec3* dir) { return st::PathBlockedStop(m.tm(), stick, dir, kStickMin, *this); }

    // TransitionIdleEnv
    bool TmA0(uint32_t) override { return false; }        // TM +0x2a0: no emote on the host
    bool Alerted() override { return false; }              // no [cache+0x128] alert object on the host
    bool TmA298(uint32_t, bool) override { return false; }  // TM +0x298 likewise
    bool Gate() override { return sf(kStickMin) < sf(m.tm().f7d4) && StickGate({}); }  // 0x1138320: the stick pushed
    float TrackerCharge() override { return m.f->tracker->charge; }
    bool InChargeJump() override { return false; }         // no HeroStateIdleChargeJump on the host
    const int32_t* CombatStance() override { return nullptr; }  // no combat component [cache+0x2a8]
    bool HasGoto() override { return false; }
    uint8_t GotoStance() override { unhosted("goto stance without a goto driver"); }
    bool GotoDone() override { unhosted("goto without a goto driver"); }
    // The state machine's request stamps the base data with the actor: +0x05 its position, +0x22 the packed yaw of
    // its forward (falls_landings idle_denter: 4 of 4 entries).
    bool Request(uint32_t cls, const st::IdleData& data) override {
        if (cls != st::kIdleClass) return false;  // STAND-IN: AlertedIdle / IdleChargeJump not hosted
        st::IdleData d = data;
        const Mat4& a = m.hm.actor;
        const Vec3 pos{a.r[3].x, a.r[3].y, a.r[3].z};
        std::memcpy(d.base05, &pos, 12);
        d.base05[0x22 - 5] = msm2::YawToByte({a.r[2].x, a.r[2].y, a.r[2].z});
        m.next = d;
        return true;
    }

    // TransitionRunEnv
    bool MoverHeld() override { return m.mv().pubMode == 1; }
    const int32_t* StopTarget() override { return nullptr; }  // no component 0xb1f8210 on the hero
    bool StickGate(const Vec3&) override { return true; }      // 0x144ec00: true without a look component target
    bool HasGraph() override { return true; }
    uint32_t GraphTag(uint32_t hash) override { return m.graph.Tag(hash); }
    Vec3 ForcedDir() override { unhosted("TransitionRun's packed direction (timer > 0)"); }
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
    uint32_t GlobalTag(int32_t i) override { return m.gaitEnum().at(size_t(i)); }
    void TraversalEvent(uint32_t) override {}  // STAND-IN: [cache+0x1f0] hero graph not hosted
    uint32_t CombatHandle() override { return 0; }  // no combat component [cache+0xd0]
    void Lock60Set() override {}  // STAND-IN: HeroAbilityLock writes not hosted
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
    bool Combat115b5a0() override { unhosted("combat mode"); }
    int32_t TraversalF50() override { unhosted("combat mode"); }
    void CombatMode(int32_t) override { unhosted("combat mode"); }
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
    uint32_t Vf25(int32_t mode) override { return st::IdleProcAnim(m.p, mode, *this); }
    float Vf26(int32_t) override { return st::IdleProcBlend(m.p); }
    void Vf27(float start) override { st::IdleProcPlay(m.p, start, *this); }
    void Vf28() override { st::IdleProcLook(m.p, *this); }
    void Vf29(float* a, float* b, float* c, float* d) override { st::IdleProcTimes(a, b, c, d, *this); }
    void Vf30() override {}  // 0x1361910 writes the combat component only
    void Vf32() override {}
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
    void GraphHold(bool) override {}     // STAND-IN: graph +0x48 bit 1 not in the graph port
    uint8_t* LookFlags() override { return &m.look; }
    void LookRefreshTarget() override {}  // STAND-IN: 0xf69f40 look target
    uint32_t GlobalTag(int32_t i) override { return m.gaitEnum().at(size_t(i)); }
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
    void Vf19(float dt) override { st::IdleDriverMotion(m.d, m.p, dt, *this); }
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
            case 0x3e0: return m.h->webZip(2);
            case 0x6b0: return m.h->perch();
            case 0x2a8: return m.h->groundJump(3, 0x22, 0.2f);
            case 0xc8: return m.h->roll(0.2f);
            case 0x6b8: return m.h->beamMove(0);
            case 0x640: return m.h->wallEngage();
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
    bool Alerted() override { return false; }
    int32_t CombatStance() override { return 0; }   // no combat component [cache+0x2a8]
    bool HoldButton() override { return false; }    // no avoid list [cache+0x2c0]
    float ProcTimeInPhase() override { return m.graph.LayerTime(0); }
    bool Vf20() override { return st::IdleDriverTransitions(*this); }
    bool Vf21() override { return st::IdleDriverRunExit(m.d, m.p, *this); }
    bool Vf22() override { return st::IdleDriverStance(m.d, m.p, *this); }
    bool Vf23() override { return st::IdleDriverStrafeStand(*this); }
};

// Run's exits: Idle and the blocked stop stay on the ground, the rest go to the host.
struct HostGround::Impl::RunExits final : RunHost {
    Impl& m;
    Requests& req;
    RunExits(Impl& i, Requests& r) : m(i), req(r) {}
    bool fall(const Vec3& vel, bool force, bool sprint) override { return m.h->fall(vel, force, sprint); }
    bool jump() override { return m.h->jump(); }
    // TM +0x68 TransitionIdle(0, 0, 0, flag, anim, dir, blend, 0, 0, 0, 0, 0.0, 0)
    bool idle(uint8_t flag, uint32_t anim, const Vec3* dir, float blend) override {
        return req.idle({false, false, false, flag != 0, anim, dir, blend, false, false, false, false, 0.0f, false});
    }
    bool blockedStop() override { return req.blockedStop(true, nullptr); }  // vf+0x88(1, 0)
    bool wallEngage() override { return m.h->wallEngage(); }
    bool wallRun() override { return m.h->wallRun(); }
    bool webZip(uint32_t mode) override { return m.h->webZip(mode); }
    bool perch() override { return m.h->perch(); }
    bool beamMove() override { return m.h->beamMove(1); }
    bool freeRun() override { return m.h->freeRun(); }
    bool roll(float t) override { return m.h->roll(t); }
    void animAdvance() override { m.h->animAdvance(); }
};

void HostGround::Impl::idleEnter(const st::IdleData& data) {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    d = {};
    p = {};
    probes.clear();
    st::IdleDriverReset(d, de);
    st::IdleProcReset(p, kIdleGlobals, pe);
    st::IdleDriverOnEnter(d, data, de);
    st::IdleProcOnEnter(p, data, pe);
    state = State::Idle;
    h->animAdvance();
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

void HostGround::Impl::idleExit() {
    ProcEnv pe(*this);
    Requests rq(*this);
    DriverEnv de(*this, pe, rq);
    st::IdleDriverOnExit(d, de);
    st::IdleProcOnExit(pe);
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
    st::IdleProcUpdate(p, f->dt, pe);  // STAND-IN place in the frame until the dev take's idle_pupdate
    st::IdleDriverPhaseA(d, f->dt, de);
    st::IdleDriverPhaseB(d, p, f->dt, de);
}

// The state a request of this frame chose, after the current one's OnExits.
bool HostGround::Impl::enterNext() {
    if (std::holds_alternative<std::monostate>(next)) return false;
    const auto n = next;
    next = {};
    if (const auto* idle = std::get_if<st::IdleData>(&n)) {
        idleEnter(*idle);
        return true;
    }
    Requests rq(*this);
    RunExits rx(*this, rq);
    const RunFrame rf = runFrame();
    run.enter(rf, std::get<st::RunEnterData>(n), rx);
    state = State::Run;
    return true;
}

HostGround::HostGround(SwingAnim& anim, HostMover& mover, HostRun& run, uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(anim, mover, run, rng)) {}
HostGround::~HostGround() = default;

void HostGround::reset() {
    m_->state = State::None;
    m_->next = {};
    m_->run.reset();
}

bool HostGround::enterIdle(const GroundFrame& f, const st::TransitionIdleArgs& a, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    Impl::Requests rq(m);
    if (!rq.idle(a)) return false;
    return m.enterNext();
}

bool HostGround::frame(const GroundFrame& f, GroundHost& h) {
    Impl& m = *m_;
    m.f = &f;
    m.h = &h;
    m.next = {};
    switch (m.state) {
        case State::Idle: {
            Impl::ProcEnv pe(m);
            Impl::Requests rq(m);
            Impl::DriverEnv de(m, pe, rq);
            if (st::IdleDriverCheck(de)) {
                m.idleExit();
                return m.enterNext();
            }
            m.idleUpdate();
            return true;
        }
        case State::Run: {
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
const st::IdleProc& HostGround::idleProc() const { return m_->p; }
const st::IdleDriver& HostGround::idleDriver() const { return m_->d; }

}  // namespace msm2host
