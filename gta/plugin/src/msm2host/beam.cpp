#include "beam.h"

#include <cstring>
#include <fstream>
#include <optional>
#include <stdexcept>

#include "ledgesnap.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "msm2/ledge.h"
#include "ported.h"
#include "wallprobe.h"

namespace msm2host {

namespace st = msm2::state;
namespace lg = msm2::ledge;
namespace ag = msm2::animgraph;

namespace {

// ClassInfos of the requested processors (TM [tm+0x50] vf+0x50).
constexpr uint32_t kPerchEnter = 0xb24d180, kBeamIdle = 0xb237840, kBeamMove = 0xb237d90;
constexpr uint32_t kGraphSync = 0x67421fec;  // TransitionBeamIdle's graph float
constexpr uint32_t kJump = 0xd69724b0;

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

std::unique_ptr<BeamTuning> loadBeamTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("HostBeam: cannot open " + path);
    char magic[8];
    in.read(magic, 8);
    if (!in || std::memcmp(magic, "TSBM0002", 8) != 0) throw std::runtime_error("HostBeam: not a TSBM0002 file: " + path);
    auto t = std::make_unique<BeamTuning>();
    in.read(reinterpret_cast<char*>(&t->walk), sizeof t->walk);
    in.read(reinterpret_cast<char*>(&t->ids), sizeof t->ids);
    in.read(reinterpret_cast<char*>(&t->jumpMotion), sizeof t->jumpMotion);
    in.read(reinterpret_cast<char*>(&t->jumpSpeed), sizeof t->jumpSpeed);
    if (!in) throw std::runtime_error("HostBeam: truncated " + path);
    if (in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("HostBeam: trailing bytes in " + path);
    return t;
}

struct HostBeam::Impl {
    std::unique_ptr<BeamTuning> tun;
    tslp::LedgeWorld& ledges;
    LedgeSnapWorld snap;
    SwingAnim& anim;
    ag::Graph& graph;

    const BeamFrame* f = nullptr;
    BeamHost* h = nullptr;
    State state = State::None;
    lg::Entry ref{};
    st::PerchEnterProc pp{};
    st::PerchEnterLocal pl{};
    st::BeamIdleProc ip{};
    st::BeamIdleLocal il{};
    st::BeamBaseLocal* local = nullptr;  // the active Local's head
    double enterTime = 0.0;
    Mat4 pose{};
    Vec3 vel{};
    const ag::Instance* probe = nullptr;  // PerchEnter's ProbeClip instance (lives until the next Advance)
    uint32_t reqClass = 0;                // the processor the transition in progress requested, 0 none
    uint8_t req[sizeof(st::PerchEnterRequest)] = {};
    // The jump history PerchEnter's 0x29deee0 reads. Its window (TimeInState - 0.05, at most 0.75) never reaches
    // back before the entry, so it starts with the state. STAND-IN: the source state word is 0 (bit 0 not located).
    std::optional<msm2::input::Track> jump;

    Impl(std::unique_ptr<BeamTuning> t, tslp::LedgeWorld& lw, SwingAnim& a)
        : tun(std::move(t)), ledges(lw), snap(lw), anim(a), graph(a.heroGraph()), path(*this), perchEnv(*this),
          perchCheck(*this), idleEnter(*this), idleMotion(*this), idleCheck(*this), collEnv(*this), walkoff(*this),
          localEnv(*this), transPerch(*this), transIdle(*this) {}

    float timeInState() const { return float(f->now - enterTime); }
    const tslp::Path* pathOf(uint64_t handle) const {
        return snap.valid(handle) ? &ledges.view().paths[handle - 1] : nullptr;
    }
    const lg::CurveXform* curve(uint64_t handle) const {
        return snap.valid(handle) && uint8_t(ledges.xform(uint32_t(handle - 1)).f5c >> 24) == 4
                   ? &ledges.xform(uint32_t(handle - 1))
                   : nullptr;
    }
    const ag::Instance& instance(uint64_t handle) const {
        const ag::Instance* in = graph.ByHandle(uint32_t(handle));
        if (!in) throw std::logic_error("HostBeam: graph instance gone");
        return *in;
    }
    static float eventTime(const ag::Graph& g, const ag::Instance& in, uint32_t tag) {
        const auto e = g.FirstEvent(in, tag);
        return e ? e->time : -1.0f;
    }
    // STAND-IN for the mover: the hero moves by disp and takes rot at once.
    void move(const Vec3& disp, const msm2::Mat3& rot) {
        const Vec3 p = pos(pose) + disp;
        for (int i = 0; i < 3; i++) pose.r[i] = {rot.r[i].x, rot.r[i].y, rot.r[i].z, 0.0f};
        pose.r[3] = {p.x, p.y, p.z, 1.0f};
        vel = f->dt > 0.0f ? disp * (1.0f / f->dt) : Vec3{0.0f, 0.0f, 0.0f};
    }
    // 0x134d2e0 / 0x134d5d0 on the PerchEnter processor.
    bool perchAtTarget() {
        Vec3 point{}, normal{};
        st::PerchPathPoint(pose, ref.handle, ref.t, &point, &normal, nullptr, false, path);
        const Vec3 dir = st::PerchEnterTargetDir(pose, point, normal, row(pp.start, 1), row(pp.start, 2));
        return st::PerchEnterAtTarget(pose, point, dir);
    }
    void refreshSides() {
        float ahead, behind;
        st::BeamFinderSides(ref, snap, &ahead, &behind);
        st::BeamRefreshSides(*local, ref, ahead, behind, snap);
    }

    // ---- 0x1203420 / 0x1203340 ----------------------------------------------------------------------------------
    struct PathQ final : st::PerchPathEnv {
        Impl& m;
        explicit PathQ(Impl& i) : m(i) {}
        const lg::CurveXform* Path(uint64_t handle, uint8_t* mode) override {
            const lg::CurveXform* x = m.curve(handle);
            if (x) *mode = m.pathOf(handle)->perch_type;
            return x;
        }
        bool Custom(uint64_t) override { return false; }  // LedgePath 0xf98f20
        void Adjust(uint64_t, Vec3*, Vec3*) override { throw std::logic_error("HostBeam: custom perch path"); }
        Vec3 PlatformMotion(uint64_t, const Vec3&) override { return {0.0f, 0.0f, 0.0f}; }
    } path;

    // ---- PerchEnter processor -----------------------------------------------------------------------------------
    struct PerchQ final : st::PerchEnterEnv {
        Impl& m;
        explicit PerchQ(Impl& i) : m(i) {}
        Mat4 Actor() override { return m.pose; }
        void PathPoint(Vec3* point, Vec3* normal) override {
            st::PerchPathPoint(m.pose, m.ref.handle, m.ref.t, point, normal, nullptr, false, m.path);
        }
        void BaseEnter() override {
            const auto& q = *reinterpret_cast<const st::PerchEnterRequest*>(m.req);
            lg::SetRef(m.ref, q.head.handle, q.head.t, q.head.flag, &q.head.extra, m.ledges);
        }
        bool ProbeClip(uint32_t anim, float* length) override {
            m.probe = &m.graph.Probe(anim);
            *length = m.probe->duration;
            return true;
        }
        float EventTime(uint32_t tag) override { return eventTime(m.graph, *m.probe, tag); }
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        void ReleaseClip() override {}  // the probe lives until the next Advance
        void RequestClip(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
        void ActorEnter() override {}  // STAND-IN: actor z bias
        float ClipTime() override { return layer0().Time(); }
        msm2::launch::RootDelta Root(float t0, float t1) override {
            const ag::Graph::RootPose r = m.anim.rootMotion(layer0(), t0, t1);
            return {r.q, r.t};
        }
        Vec3 up{0.0f, 1.0f, 0.0f};
        void MoverUp(const Vec3& u) override { up = u; }
        void MoverPose(const Vec3&, const Vec3& disp, const msm2::Mat3& rot) override { m.move(disp, rot); }
        float AnimTime() override { return m.graph.LayerTime(0); }
        void SetAnimRate(float rate) override { m.graph.SetRate(rate, 0); }
        const ag::Instance& layer0() {
            const ag::Instance* in = m.graph.Current(0);
            if (!in) throw std::logic_error("HostBeam: PerchEnter clip time with layer 0 empty");
            return *in;
        }
    } perchEnv;

    // ---- PerchEnter CheckTransitions ----------------------------------------------------------------------------
    struct PerchCheckQ final : st::PerchEnterCheckEnv {
        Impl& m;
        explicit PerchCheckQ(Impl& i) : m(i) {}
        uint64_t Processor() override { return reinterpret_cast<uint64_t>(&m.pp); }
        // 0x3673dc0(this, 0): !(anim component +0xa0 bit 0) || +0xa8 bit 0, layer 0's clip reached its end (as
        // HostLaunch's LayerDone).
        bool PhaseDone() override { return m.graph.NearEnd(0.0f, 0); }
        bool AtTarget(uint64_t) override { return m.perchAtTarget(); }
        float TimeInPhase() override { return m.timeInState(); }
        bool Tm4c0() override { return false; }
        bool Tm3e0() override { return m.h->webZip(8); }
        bool Tm2f0() override { return false; }
        float TimeInState() override { return m.timeInState(); }
        Vec3 StickDir() override { return m.f->tm->stick; }
        bool JumpGate(float hold) override {
            const float p[3] = {0.0f, hold, 0.0f};
            return m.jump->pressedIn(p);
        }
        bool GroundJump(uint8_t type, uint32_t flags, const st::SwingJumpData* d, float window) override {
            return m.h->groundJump(type, flags, nullptr, d, window);
        }
        bool Jump(float window) override { return m.h->jump(window); }
        bool Tm1c0() override { return false; }
        bool Tm1f8() override { return false; }
        bool Tm170(float) override { return false; }
        bool Tm260() override { return false; }
        uint64_t Resolve(uint64_t handle) override { return m.snap.valid(handle) ? handle : 0; }
        bool BeamIdle(uint64_t entity, float t, uint32_t flags, float f40) override {
            return m.transitionIdle(entity, t, 0, flags, f40);
        }
    } perchCheck;

    // ---- BeamIdle processor OnEnter and clip request ------------------------------------------------------------
    struct IdleEnterQ final : st::BeamIdleEnterEnv {
        Impl& m;
        explicit IdleEnterQ(Impl& i) : m(i) {}
        void BaseEnter() override {
            const auto& q = *reinterpret_cast<const st::BeamIdleRequest*>(m.req);
            lg::SetRef(m.ref, q.head.handle, q.head.t, q.head.flag, &q.head.extra, m.ledges);
        }
        void ProcFlags(uint32_t) override {}
        void HeroPerch() override {}  // STAND-IN: HeroMacroState perch entity
        uint64_t LayerInstance() override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? in->handle : 0;
        }
        uint32_t InstanceClass(uint64_t inst) override { return m.instance(inst).cls->hash(); }
        void InstanceFlag(uint64_t inst, uint32_t hash, bool on) override {
            m.graph.HandleInstance(uint32_t(inst));
            m.graph.PinTag(hash, on);
        }
        void InstanceVar(uint64_t inst, uint32_t hash, bool on) override {
            if (!on) throw std::logic_error("HostBeam: instance flag clear");
            m.graph.HandleInstance(uint32_t(inst));
            m.graph.SetInstanceFlag(hash);
        }
        void GraphPair(uint32_t a, uint32_t b) override { m.graph.SetTag(a, b); }
        void SetPhase(uint8_t id) override { m.ip.phase[0] = id; }
        void ActorF32780() override {}
        void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        float EventTime(uint64_t inst, uint32_t tag) override { return eventTime(m.graph, m.instance(inst), tag); }
        void HandIk() override {}  // STAND-IN: hand IK
        void MoverFlags(uint32_t) override {}
        void Fbb0a0(uint32_t) override {}
        void Q115ca20(uint8_t) override {}
        void Q115cbb0(uint32_t) override {}
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        void CameraHint(uint32_t) override {}
        bool PerchTargetMode(uint8_t*) override { return false; }  // STAND-IN: [cache+0x278] perch target
        void ClearCrawlFlag() override {}
        void GraphReset() override { m.graph.Restart(0); }
        uint8_t ActorF2f7e0() override { return 0; }
        void SetGraphBool(uint32_t hash, uint8_t v) override { m.graph.SetVarInt(hash, v); }
        float GraphFloat(uint32_t hash) override { return m.graph.Var(hash); }
        bool HasCombat() override { return false; }
        bool Q115dd50() override { return false; }
        uint64_t RequestClip(uint32_t anim, float rate) override { return m.graph.Request(anim, rate); }
    } idleEnter;

    struct IdleMotionQ final : st::BeamIdleMotionEnv {
        Impl& m;
        explicit IdleMotionQ(Impl& i) : m(i) {}
        Vec3 PlatformMotion(uint64_t, const Vec3&) override { return {0.0f, 0.0f, 0.0f}; }
        bool PlatformTurn(uint64_t, const Vec3&, msm2::Quat*) override { return false; }
        Mat4 Actor() override { return m.pose; }
        // STAND-IN for HeroState_Move 0x119e880: the displacement and the facing at once.
        void HeroMove(const Vec3& disp, const Vec3& facing) override {
            m.move(disp, msm2::BasisFromDir(facing, {0.0f, 1.0f, 0.0f}));
        }
    } idleMotion;

    // ---- BeamIdle CheckTransitions ------------------------------------------------------------------------------
    struct IdleCheckQ final : st::BeamIdleCheckEnv {
        Impl& m;
        explicit IdleCheckQ(Impl& i) : m(i) {}
        bool Ready() override { return true; }  // no combat component 0xb2639b0 on the host
        void Inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) override {
            std::memcpy(block, &m.pose, 0x40);
            *stickDir = m.f->tm->stick;
            *stickMag = m.f->tm->f7d4;
        }
        void RefreshSides() override { m.refreshSides(); }
        bool HasCombat() override { return false; }
        bool CombatMode12() override { return false; }
        float TimeInState() override { return m.timeInState(); }
        bool Tm113b0d0() override { return false; }
        bool Tm688() override { return false; }
        bool Q115dd50() override { return false; }
        bool Tm1c0() override { return false; }
        bool Tm1f8() override { return false; }
        bool Tm4c0() override { return false; }
        bool Tm170(float) override { return false; }
        bool Tm260() override { return false; }
        bool Tm278() override { return false; }
        uint8_t ActorF2f7e0() override { return 0; }
        const st::BeamIdleProc& Processor() override { return m.ip; }
        bool Proc1209050() override { return false; }
        bool Tm3e0(uint32_t flags) override { return m.h->webZip(flags); }
        bool NextBeam(lg::Entry*, float, bool) override { return false; }  // 0x1203f70 not ported
        bool JumpDir(Vec3* out) override { return st::BeamJumpDir(m.il.b, m.ref, out); }
        bool PlatformChanged() override { return false; }
        bool PathJumpScale(float, float*) override { return false; }  // no 0xae9d900 component on LS
        bool GroundJump(uint8_t type, uint32_t flags, const Vec3* dir, const st::SwingJumpData& d,
                        float window) override {
            return m.h->groundJump(type, flags, dir, &d, window);
        }
        bool Jump(float window) override { return m.h->jump(window); }
        bool Tm728() override { return false; }
        bool Tm113b9a0(bool) override { return false; }
        bool Tm650() override { return false; }
        bool PerchTarget() override { return false; }  // perch-to-perch launch not hosted
        bool Pressed(uint32_t action, float window) override { return m.f->input->pressed(action, window); }
        bool Tm528() override { return false; }
        bool Q1219210() override { return false; }
        bool DropEligible() override {
            const lg::CurveXform* x = m.curve(m.ref.handle);
            return x && x->curve.samples && x->curve.samples[x->curve.nsamples - 1] > 1.01f;
        }
        bool Fall() override { return m.h->fall({0.0f, 0.0f, 0.0f}); }
        void LockActions() override {
            for (uint32_t index : {0xfu, 0x21u, 0x20u}) m.h->addLock(index, 2, 0.5f);
        }
        st::BeamWalkConfig Config() override { return m.tun->walk; }
        bool F93d70() override { return false; }  // BeamPathFinder query 0xf93d70 not ported
        bool HasActorPerch() override { return true; }  // HeroBeamCollision, created at OnEnter
        bool SideInput(const Vec3& stick, float angle) override { return st::BeamSideInput(m.coll, stick, angle); }
        bool Move(float, uint32_t, const lg::Entry*, uint32_t) override { return false; }  // BeamMove not hosted
        bool OtherResolves() override { return m.snap.valid(m.ip.other.handle); }
        double Dt() override { return m.f->dt; }
        bool NoSideExit() override { return (m.pathOf(m.ref.handle)->flags >> 8) & 1; }
        bool Walkoff(const Vec3& stick, uint32_t type) override { return st::BeamWalkoff(stick, type, m.walkoff); }
        bool Q12045f0() override { return false; }
        bool Tm340() override { return false; }
        bool Tm318() override { return false; }
        bool Q1204be0() override { return false; }
        bool LocalVfa0() override { return false; }
    } idleCheck;

    // ---- HeroBeamCollision and the walk-off ---------------------------------------------------------------------
    st::BeamCollision coll{};
    struct CollQ final : st::BeamCollisionEnv {
        Impl& m;
        bool hit[4] = {};
        st::BeamSideHit hits[4] = {};
        explicit CollQ(Impl& i) : m(i) {}
        void Sweep(int slot, const Vec3& from, const Vec3& to, float radius) override {
            RayHit h{};
            hit[slot] = m.f->world->sweep(from, to, radius, h);
            hits[slot] = {h.pos.y, h.vehicle ? kVehicleHitFlags : kMapHitFlags};
        }
        bool Result(int slot, st::BeamSideHit* out) override {
            *out = hits[slot];
            return hit[slot];
        }
    } collEnv;
    struct WalkoffQ final : st::BeamWalkoffEnv {
        Impl& m;
        explicit WalkoffQ(Impl& i) : m(i) {}
        uint32_t TmF7c0() override { return uint32_t(m.f->tm->f7c0); }
        bool PlatformRotation(msm2::Mat3*) override { return false; }
        bool RequestRun(const st::BeamRunRequest& r) override { return m.h->run(r); }
        void SkipPerched(float time) override { m.h->skipPerched(m.ref.handle, time); }
        void AddLock(uint32_t index, uint32_t set, float time) override { m.h->addLock(index, set, time); }
    } walkoff;

    // 0xf11350 while a perch Local is active (HeroMacroState vf+0x60(0x100000) assumed to hold in every perch state).
    void issueSides() {
        coll.point = ref.point;
        coll.side = ref.side;
        coll.charge = state == State::BeamIdle ? (ip.flags >> 3) & 1 : 0;
        st::BeamCollisionIssue(coll, tun->walk, collEnv);
    }

    // ---- Locals -------------------------------------------------------------------------------------------------
    struct LocalQ final : st::BeamLocalEnv {
        Impl& m;
        explicit LocalQ(Impl& i) : m(i) {}
        void BaseEnter() override {}
        void SetRef(uint64_t handle, const Vec3& extra, float t, bool flag) override {
            lg::SetRef(m.ref, handle, t, flag, &extra, m.ledges);
        }
        uint32_t RefHandle() override { return 1; }  // the hero's BeamPathFinder; its sides are BeamFinderSides
        const Mat4* ActorMatrix() override { return &m.pose; }
        Vec3 StickDir() override { return m.f->tm->stick; }
        float StickMag() override { return m.f->tm->f7d4; }
        void RefreshSides() override { m.refreshSides(); }
        void EnsureBeamCollision() override {}
        void ClearCache2d8() override {}
        void RegisterLookReset() override {}
        float GraphFloat(uint32_t hash) override { return m.graph.Var(hash); }
        void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        void GraphReset() override { m.graph.Restart(0); }
        void BaseBatchA(float) override { lg::UpdateRef(m.ref, m.ledges); }
        void BaseBatchB(float) override {}
        bool HasCombat() override { return false; }
        bool Q115dd50() override { return false; }
        uint32_t Cache128F68() override { return 0; }
        bool ProcPhase5() override { return m.ip.phase[0] == 5; }
        void ProcHold(bool on) override { m.ip.flags = uint8_t((m.ip.flags & ~2) | (on ? 2 : 0)); }
        float CameraTurnX() override { return m.f->camTurnX; }
        float CameraTurnY() override { return m.f->camTurnY; }
        void AimFlag(bool) override {}
        float TimeInState() override { return m.timeInState(); }
        void AimUpdate() override {}
        float AimYaw() override { return m.f->aimYaw; }
        float AimPitch() override { return m.f->aimPitch; }
        int32_t GraphInt(uint32_t hash) override { return m.graph.VarInt(hash); }
        uint64_t LayerInstance() override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? in->handle : 0;
        }
        uint32_t InstanceClass(uint64_t inst) override { return m.instance(inst).cls->hash(); }
        void InstanceFloat(uint64_t, uint32_t, float) override {}  // STAND-IN: no per-instance graph variables
        void InstanceDone(uint64_t) override {}
        void BaseExit() override {}
        void CameraJumpBlend() override {}  // STAND-IN: HeroCameraManager jump blend
        Vec3 ActorPosition() override { return pos(m.pose); }
        float EventTime(uint32_t tag) override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? eventTime(m.graph, *in, tag) : -1.0f;
        }
        float TimeInPhase() override { return m.timeInState(); }
        bool AtTarget() override { return m.perchAtTarget(); }
        bool PlayImpact() override { return true; }  // STAND-IN: the "Perch Entry Impact" camera effect
    } localEnv;

    // ---- transitions --------------------------------------------------------------------------------------------
    bool request(uint32_t cls, const st::LedgeRequestHead& d) {
        if (cls == kBeamMove) return false;  // BeamMove not hosted
        reqClass = cls;
        std::memcpy(req, &d, d.size);
        return true;
    }
    struct TransPerchQ final : st::TransitionPerchEnv {
        Impl& m;
        const msm2::launch::PerchRecord* rec = nullptr;
        explicit TransPerchQ(Impl& i) : m(i) {}
        const msm2::launch::PerchRecord* Selected() override { return rec; }
        bool Pressed() override { return m.f->input->pressed(0x10e38fe, 0.2f); }
        bool HasPathComponent(uint64_t) override { return false; }  // no 0xae9d900 component on LS
        bool PathT(uint64_t, float, float*) override { return false; }
        bool Request(uint32_t cls, const st::LedgeRequestHead& d) override { return m.request(cls, d); }
    } transPerch;
    struct TransIdleQ final : st::TransitionBeamIdleEnv {
        Impl& m;
        explicit TransIdleQ(Impl& i) : m(i) {}
        bool PerchMode(uint64_t entity, uint8_t* mode) override {
            const tslp::Path* p = m.pathOf(entity);
            if (p) *mode = p->perch_type;
            return p != nullptr;
        }
        uint64_t EntityHandle(uint64_t entity) override { return entity; }
        float GraphFloat() override { return m.graph.Var(kGraphSync); }
        bool Request(uint32_t cls, const st::LedgeRequestHead& d) override { return m.request(cls, d); }
    } transIdle;

    bool transitionIdle(uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40) {
        return st::TransitionBeamIdle(entity, t, anim, flags, f40, tun->ids.beamIdle, transIdle);
    }

    // ---- states -------------------------------------------------------------------------------------------------
    void enterRequested() {
        const uint32_t cls = reqClass;
        reqClass = 0;
        enterTime = f->now;
        vel = f->moverVel;
        if (cls == kPerchEnter) {
            const auto q = *reinterpret_cast<const st::PerchEnterRequest*>(req);
            state = State::PerchEnter;
            pp = {};
            pl = {};
            jump.emplace();
            local = &pl.b;
            st::PerchEnterOnEnter(pp, q, perchEnv);
            st::PerchEnterLocalOnEnter(pl, q, ref, localEnv);
        } else if (cls == kBeamIdle) {
            const auto q = *reinterpret_cast<const st::BeamIdleRequest*>(req);
            state = State::BeamIdle;
            ip = {};
            il = {};
            ip.ref = reinterpret_cast<uint64_t>(&ref);
            local = &il.b;
            st::BeamIdleOnEnter(ip, q, idleEnter);
            st::BeamIdleLocalOnEnter(il, q, localEnv);
        } else {
            throw std::logic_error("HostBeam: no perch request");
        }
    }
    void batches() {
        if (state == State::PerchEnter) {
            st::PerchEnterUpdate(pp, f->dt, perchEnv);
            st::PerchEnterLocalBatch(pl, localEnv);
        } else {
            st::BeamIdleLocalBatchA(il, f->dt, localEnv);
            st::BeamIdleMotion(ip, ref, f->dt, idleMotion);
            st::BeamIdleLocalBatchB(il, f->dt, localEnv);
        }
    }
    void exitState() {
        if (state == State::PerchEnter)
            st::PerchEnterLocalOnExit(pl, localEnv);
        else
            st::BeamIdleLocalOnExit(il, localEnv);
        state = State::None;
        local = nullptr;
    }
    void begin(const BeamFrame& fr, BeamHost& host) {
        f = &fr;
        h = &host;
    }
};

HostBeam::HostBeam(const std::string& tuningPath, tslp::LedgeWorld& ledges, SwingAnim& anim)
    : m_(std::make_unique<Impl>(loadBeamTuning(tuningPath), ledges, anim)) {}

HostBeam::~HostBeam() = default;

void HostBeam::reset() {
    m_->state = State::None;
    m_->coll = {};
    m_->local = nullptr;
    m_->reqClass = 0;
}

bool HostBeam::perchEntry(const BeamFrame& f, const msm2::launch::PerchRecord* rec, bool force, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    const st::TransitionManager& tm = *f.tm;
    const st::PerchTmInput in{tm.pos, f.moverVel, tm.f7c4, tm.f7d4};  // TM +0x7b4: the mover velocity (as HostZip)
    m.transPerch.rec = rec;
    if (!st::TransitionPerch(force, in, m.tun->ids, m.transPerch)) return false;
    m.pose = f.hero;
    m.enterRequested();
    m.batches();
    m.issueSides();
    return true;
}

bool HostBeam::idleEntry(const BeamFrame& f, uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40,
                         BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    if (!m.transitionIdle(entity, t, anim, flags, f40)) return false;
    m.pose = f.hero;
    m.enterRequested();
    m.batches();
    m.issueSides();
    return true;
}

bool HostBeam::frame(const BeamFrame& f, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    if (m.state == State::PerchEnter) m.jump->frame(f.input->analogAbove(kJump, 0.0f) ? 1.0f : 0.0f, f.inputDt);
    st::BeamCollisionResults(m.coll, m.tun->walk, m.collEnv);
    const bool left = m.state == State::PerchEnter ? st::PerchEnterCheckTransitions(m.pl, m.ref, m.perchCheck)
                                                   : st::BeamIdleCheckTransitions(m.il, m.ref, m.idleCheck);
    if (left) {
        m.exitState();
        if (!m.reqClass) {
            m.coll.pending = m.coll.valid = 0;  // the next batch A consumes the sweeps, batch B clears valid
            return false;
        }
        m.enterRequested();
    }
    m.batches();
    m.issueSides();
    return true;
}

bool HostBeam::active() const { return m_->state != State::None; }
HostBeam::State HostBeam::state() const { return m_->state; }
const Mat4& HostBeam::pose() const { return m_->pose; }
Vec3 HostBeam::velocity() const { return m_->vel; }
const msm2::ledge::Entry& HostBeam::ref() const { return m_->ref; }

const BeamTuning& HostBeam::tuning() const { return *m_->tun; }

}  // namespace msm2host
