#include "coll_answer.h"
#include "beam.h"

#include <cstring>
#include <fstream>
#include <optional>
#include <stdexcept>

#include "aim.h"
#include "camera_shake.h"
#include "graph_facing.h"
#include "ledgesnap.h"
#include "ledgeworld.h"
#include "msm2/anim_facing.h"
#include "msm2/animgraph.h"
#include "msm2/launch_gather.h"
#include "msm2/launch_snap.h"
#include "msm2/ledge.h"
#include "msm2/state_beam_move_proc.h"
#include "msm2/stick.h"
#include "ported.h"
#include "wallprobe.h"

namespace msm2host {

namespace st = msm2::state;
namespace lg = msm2::ledge;
namespace ag = msm2::animgraph;
namespace mv = msm2::mover;

namespace {

// ClassInfos of the requested processors (TM [tm+0x50] vf+0x50).
constexpr uint32_t kPerchEnter = 0xb24d180, kBeamIdle = 0xb237840, kChargeJump = 0xb237940, kBeamMove = 0xb237d90;
constexpr uint32_t kDynamicSplineMove = 0xb2380e0;  // not hosted
// Event fields the BeamMove processor's iterators read: AllowIdleTransitionEvent 0x372bbe14 DriverName (+0x138
// string, its hash +0x144) and HeroSetBeamModeEvent 0x305e5717 BeamAction (+0x138).
constexpr uint32_t kStepEvent = 0x372bbe14, kDriverName = 0x7a8704f5, kBeamAction = 0xfcd883ee;
// .data 0x9e9c6c0 ([0x9e9ba70] +0x20): the speed enum's name hashes kSpeedWalk / kSpeedJog / kSpeedRun at 0x17..0x19.
constexpr uint32_t kGaitTags[3] = {0x588b006a, 0xfee3bf73, 0x25270fc4};
constexpr uint32_t kSprint = 0x83646ce7;
constexpr uint32_t kGraphSync = 0x67421fec;  // TransitionBeamIdle's graph float
constexpr uint32_t kJump = 0xd69724b0;
constexpr uint32_t kMoveLocal = 1;  // the BeamMove Local's component handle while BeamMove runs
constexpr float kQuarterPi = msm2::FloatFromBits(0x3f490fdb), kPi = msm2::FloatFromBits(0x40490fdb);

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }

}  // namespace

std::unique_ptr<BeamTuning> loadBeamTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("HostBeam: cannot open " + path);
    char magic[8];
    in.read(magic, 8);
    if (!in || std::memcmp(magic, "TSBM0003", 8) != 0) throw std::runtime_error("HostBeam: not a TSBM0003 file: " + path);
    auto t = std::make_unique<BeamTuning>();
    in.read(reinterpret_cast<char*>(&t->walk), sizeof t->walk);
    in.read(reinterpret_cast<char*>(&t->ids), sizeof t->ids);
    in.read(reinterpret_cast<char*>(&t->speeds), sizeof t->speeds);
    in.read(reinterpret_cast<char*>(&t->chargeJumpId), sizeof t->chargeJumpId);
    if (!in) throw std::runtime_error("HostBeam: truncated " + path);
    return t;
}

struct HostBeam::Impl {
    std::unique_ptr<BeamTuning> tun;
    tslp::LedgeWorld& ledges;
    LedgeSnapWorld snap;
    SwingAnim& anim;
    ag::Graph& graph;
    uint32_t (&rng)[4];

    const BeamFrame* f = nullptr;
    BeamHost* h = nullptr;
    State state = State::None;
    lg::Entry ref{};
    st::PerchEnterProc pp{};
    st::PerchEnterLocal pl{};
    st::BeamIdleProc ip{};
    st::BeamIdleLocal il{};
    st::BeamMoveProc mp{};
    st::BeamMoveLocal ml{};
    double updateTime = -1.0;            // BeamMove's update message stamp (0x3678e20), -1 until the first
    st::BeamBaseLocal* local = nullptr;  // the active Local's head
    double enterTime = 0.0;
    Mat4 pose{};
    Vec3 vel{};
    const ag::Instance* probe = nullptr;  // PerchEnter's ProbeClip instance (lives until the next Advance)
    uint32_t reqClass = 0;                // the processor the transition in progress requested, 0 none
    bool toPointLaunch = false;           // the transition in progress requested HeroStateZipToPointLaunch
    uint8_t req[std::max({sizeof(st::PerchEnterRequest), sizeof(st::BeamIdleRequest), sizeof(st::BeamMoveRequest)})] = {};
    // The jump history PerchEnter's 0x29deee0 reads. Its window (TimeInState - 0.05, at most 0.75) never reaches
    // back before the entry, so it starts with the state. STAND-IN: the source state word is 0 (bit 0 not located).
    std::optional<msm2::input::Track> jump;

    Impl(std::unique_ptr<BeamTuning> t, tslp::LedgeWorld& lw, SwingAnim& a, uint32_t (&r)[4])
        : tun(std::move(t)), ledges(lw), snap(lw), anim(a), graph(a.heroGraph()), rng(r), finderEnv(*this), path(*this),
          perchEnv(*this), perchCheck(*this), idleEnter(*this), idleMotion(*this), handPoses(*this), idleCheck(*this), chargeCheck(*this), moveReq(*this), procEnv(*this),
          facing(*this), moveLocal(*this), moveCheck(*this), collEnv(*this), walkoff(*this), localEnv(*this),
          transPerch(*this), transIdle(*this), sideExit(*this), ledgeExit(*this) {}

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
    mv::MoverStandard& mover() const { return *reinterpret_cast<mv::MoverStandard*>(f->moverImage); }
    mv::MoverWorld& moverWorld() const {
        if (!f->moverEnv || f->moverEnv->Mover() != &mover()) throw std::logic_error("HostBeam: missing shared mover");
        return *f->moverEnv;
    }
    // The queued pose is consumed by the outer mover job. The next begin() takes its actual placement.
    void queuedPose() {
        pose = moverWorld().ActorXform();
        if (mover().active) {
            const Vec3 p = mover().queued;
            pose.r[3] = {p.x, p.y, p.z, 1.0f};
        }
    }
    void move(const Vec3& disp, const msm2::Mat3& rot) {
        mv::MovePose(mover(), disp, rot, moverWorld());
        queuedPose();
    }
    void move(const Vec3& disp, const Vec3& facing, bool turn) {
        mv::Move(mover(), disp, facing, turn, false, moverWorld());
        queuedPose();
    }
    // mover +0x154 &= ~clear, |= set.
    void moverFlags(uint32_t clear, uint32_t set) {
        uint32_t v;
        std::memcpy(&v, f->moverImage + 0x154, 4);
        v = (v & ~clear) | set;
        std::memcpy(f->moverImage + 0x154, &v, 4);
    }
    // 0x134d2e0 / 0x134d5d0 on the PerchEnter processor.
    bool perchAtTarget() {
        Vec3 point{}, normal{};
        st::PerchPathPoint(pose, ref.handle, ref.t, &point, &normal, nullptr, false, path);
        const Vec3 dir = st::PerchEnterTargetDir(pose, point, normal, row(pp.start, 1), row(pp.start, 2));
        return st::PerchEnterAtTarget(pose, point, dir);
    }
    void refreshSides() { st::BeamRefreshSides(*local, ref, finder.sideAhead, finder.sideBehind, snap); }

    // ---- BeamPathFinder (hero component 0xb1f87f0) --------------------------------------------------------------
    st::BeamPathFinder finder{};
    // Casts run at issue; a handle (from 0x10000, never 0xffff) reads its hit until its slot is reused, then clear
    // like the game's getter 0x2beea10.
    struct Cast {
        uint32_t handle;
        bool hit;
        Vec3 pos;
    };
    Cast casts[64] = {};
    uint32_t nextCast = 0x10000;
    uint32_t issueCast(bool hit, const Vec3& pos) {
        if ((nextCast & 0xffff) == 0xffff) nextCast++;
        const uint32_t h = nextCast++;
        casts[h & 63] = {h, hit, pos};
        return h;
    }
    bool takeCast(uint32_t& handle, Vec3* pos) {
        const Cast& c = casts[handle & 63];
        const bool hit = handle != 0xffff && c.handle == handle && c.hit;
        if (hit) *pos = c.pos;
        handle = 0xffff;
        return hit;
    }
    struct FinderQ final : st::BeamFinderEnv {
        Impl& m;
        explicit FinderQ(Impl& i) : m(i) {}
        Mat4 ActorMatrix() override { return m.pose; }
        Vec3 Stick(float* mag) override {
            const msm2::stick::Args a{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY,
                                      false, true, 0};
            return m.f->input->stickWorld(a, mag, nullptr, *m.f->inputHost);
        }
        void AvailableLength(const lg::Entry& ref, int dir, float* avail, float* first) override {
            const Vec3 T = ref.tangent, back{-T.x, -T.y, -T.z};
            msm2::launch::AvailableLength(ref, dir, 0x80, 5.0f, false, avail, dir == 0 ? &T : &back, kQuarterPi,
                                          first, true, m.snap);
        }
        const float* MoverRadius() override { return &m.f->moverRadius; }
        bool MoveLocalByHandle(uint32_t handle, uint8_t* f2ad) override {
            if (handle != kMoveLocal || m.state != State::BeamMove) return false;
            *f2ad = m.ml.f2ad;
            return true;
        }
        uint32_t ActorMoveLocal() override { return m.state == State::BeamMove ? kMoveLocal : 0; }
        // HeroMacroState's perch bit 0x100000, assumed to hold in every perch state (as issueSides).
        bool MacroState(bool* holds) override {
            *holds = true;
            return true;
        }
        void Assign(lg::Entry& dst, const lg::Entry& src) override { lg::AssignRef(dst, src, m.snap); }
        void Refresh(lg::Entry& e) override { lg::UpdateRef(e, m.snap); }
        void SetRef(lg::Entry& e, uint64_t handle, float t, bool flag) override {
            lg::SetRef(e, handle, t, flag, nullptr, m.snap);
        }
        void Clear(lg::Entry& e) override { e = lg::Entry{}; }
        void MoveRef(lg::Entry& e, float dist, const Vec3* dir, float maxAngle) override {
            msm2::launch::MoveRef(e, 0, dist, true, dir, maxAngle, m.snap);
        }
        bool NextLedge(const lg::Entry& ref, int dir, lg::Entry* out, int32_t* outDir, const Vec3* dirOverride) override {
            return msm2::launch::NextLedge(ref, dir, 0x80, out, outDir, dirOverride, true, kPi, m.snap);
        }
        bool Reaches(const lg::Entry& ref, uint64_t handle) override {
            return msm2::launch::ReachesWalking(ref, 0, handle, 8.0f, true, nullptr, m.snap);
        }
        const lg::CurveXform* Path(uint64_t handle) override { return m.curve(handle); }
        uint64_t EntityHandle(uint64_t handle) override { return handle; }
        bool SameEntity(uint64_t a, uint64_t b) override { return a == b; }
        bool PathFlags(uint64_t handle, uint64_t* flags) override {
            const msm2::launch::LedgeWalkComp* c = m.snap.Component(handle);
            if (c) *flags = c->Flags;
            return c != nullptr;
        }
        Vec3 ControlPoint(const lg::CurveXform& x, int32_t i) override { return msm2::launch::ControlPointWorld(x, i); }
        float SegmentParam(const lg::CurveXform& x, float s) override { return msm2::launch::SegmentParam(x.curve, s); }
        Vec3 PointWorld(const lg::CurveXform& x, float t) override { return lg::PointWorld(x, t); }
        Vec3 Closest(const lg::CurveXform& x, const Vec3& p, float* t) override {
            return lg::ClosestSplineWorld(x, p, t, nullptr, 8);
        }
        const lg::Entry* HunterList(uint32_t* n) override {
            *n = uint32_t(m.f->hunter->count[6]);
            return m.f->hunter->lists[6];
        }
        Vec3 ActorPosition() override { return pos(m.pose); }
        uint32_t Capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move) override {
            coll::Hit h{};
            const bool hit = coll::capsule(*m.f->world, a, b, radius, move, coll::presetMask(3), h);
            return m.issueCast(hit, h.pos);
        }
        uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
            coll::Hit h{};
            const bool hit = coll::sweep(*m.f->world, from, to, radius, coll::presetMask(3), h);
            return m.issueCast(hit, h.pos);
        }
        bool Take(uint32_t& handle, Vec3* hit) override { return m.takeCast(handle, hit); }
    } finderEnv;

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
        void MoverUp(const Vec3& u) override { mv::SetUp(m.mover(), u); }
        void MoverPose(const Vec3& up, const Vec3& disp, const msm2::Mat3& rot) override {
            // PerchEnter_Update 0x134e046..0x134e080, before MoverStandard_MovePose.
            m.mover().upMode = m.mover().actorMode = 4;
            m.mover().up = up;
            m.mover().flags2 |= 4;
            m.move(disp, rot);
        }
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
        bool Tm3e0() override { return m.webZip(8); }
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

    // ---- BeamIdle processor OnEnter, clip request and vf23, BeamIdleChargeJump vf23 ------------------------------
    struct IdleEnterQ final : st::BeamIdleUpdateEnv, st::BeamIdleExitEnv {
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
        void BaseExit() override {}              // STAND-IN: 0x1202e50 (mover flags, HeroMacroState 0x100000)
        void MoverClear(uint32_t bits) override { m.moverFlags(bits, 0); }
        void MacroClear(uint32_t) override {}    // STAND-IN: HeroMacroState not hosted
        void SetCrawlFlag() override {}          // STAND-IN: [cache+0x2a8] not hosted
        void Q115b440() override {}              // STAND-IN: combat [cache+0xd0] not hosted
        // 0x3676910 on the game clock (the tracker's clock bits 1..3 are clear).
        void SetPhase(uint8_t id) override {
            uint8_t* v = m.ip.phase;
            if (v[0] != id) v[1] = v[0];
            v[2] |= 1;
            const float now = float(m.f->now);
            std::memcpy(v + 4, &now, 4);
            v[0] = id;
        }
        void ActorF32780() override {}
        void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        float EventTime(uint64_t inst, uint32_t tag) override { return eventTime(m.graph, m.instance(inst), tag); }
        void FootIk() override {}  // STAND-IN: perch foot IK (flat ledges: no visible change, docs/re/ik.md)
        void MoverFlags(uint32_t bits) override { m.moverFlags(0, bits); }
        void Fbb0a0(uint32_t) override {}
        void Q115ca20(uint8_t) override {}
        void Q115cbb0(uint32_t) override {}
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        void CameraHint(uint32_t) override {}
        // [cache+0x278] +0x7c is the handle of the perch target's ref at +0x48, which BaseEnter just set from the
        // request (0x12182b0 SetRef on [proc+0x100], the same ref the Local's +0x140 points at, 0x1218fb0).
        bool PerchTargetMode(uint8_t* mode) override {
            const tslp::Path* p = m.pathOf(m.ref.handle);
            if (p) *mode = p->perch_type;
            return p != nullptr;
        }
        void ClearCrawlFlag() override {}
        void GraphReset() override { m.graph.Restart(0); }
        uint8_t ActorF2f7e0() override { return 0; }
        void SetGraphBool(uint32_t hash, uint8_t v) override { m.graph.SetVarInt(hash, v); }
        float GraphFloat(uint32_t hash) override { return m.graph.Var(hash); }
        bool HasCombat() override { return false; }
        bool Q115dd50() override { return false; }
        uint64_t RequestClip(uint32_t anim, float rate) override { return m.graph.Request(anim, rate); }
        bool PhaseDone() override { return m.graph.NearEnd(0.0f, 0); }  // as PerchCheckQ's
        float TimeInPhase() override { return m.graph.LayerTime(0); }  // 0x3673d20
        uint64_t GraphInstance(uint32_t) override { throw std::logic_error("HostBeam: combat stance"); }
        uint32_t InstanceWord(uint64_t) override { throw std::logic_error("HostBeam: combat stance"); }
        void GraphRequest(uint32_t) override { throw std::logic_error("HostBeam: combat stance"); }
        void SetAnimRate(float) override { throw std::logic_error("HostBeam: combat stance"); }
        float PhaseClock() override {
            float stamp;
            std::memcpy(&stamp, m.ip.phase + 4, 4);
            const float d = float(m.f->now) - stamp;
            return d > 0.0f ? d : 0.0f;
        }
        float Random(float lo, float hi) override {
            return lo + (hi - lo) * float(st::Xorshift128(m.rng) >> 8) * 0x1p-24f;
        }
        bool CameraBusy() override { return false; }  // STAND-IN: [cache+0x60] vf+0x70(0x2c), camera not hosted
        bool Q0a8e4d0() override { return false; }    // STAND-IN: 0xa8e4d0(0x9937b60) not located
        void Fidget(uint32_t) override {}             // STAND-IN: 0x119e380 (fidget bookkeeping) not hosted
    } idleEnter;

    struct IdleMotionQ final : st::BeamIdleMotionEnv {
        Impl& m;
        explicit IdleMotionQ(Impl& i) : m(i) {}
        Vec3 PlatformMotion(uint64_t, const Vec3&) override { return {0.0f, 0.0f, 0.0f}; }
        bool PlatformTurn(uint64_t, const Vec3&, msm2::Quat*) override { return false; }
        Mat4 Actor() override { return m.pose; }
        // HeroState_Move 0x119e880(proc, &disp, &facing, 0): MoverStandard_Move with turn 0.
        void HeroMove(const Vec3& disp, const Vec3& facing) override { m.move(disp, facing, false); }
    } idleMotion;

    // ---- the hand-pose ray of 0x1209580 ----------------------------------------------------------------------------
    struct HandQ final : st::BeamIdleHandEnv {
        Impl& m;
        explicit HandQ(Impl& i) : m(i) {}
        // HeroMacroState in a perch is 0x180002 / 0x100002 (Ported::macro, as the test sets record it): no 0x100.
        bool Macro100() override { return false; }
        // [[proc+0x10]]: the actor's transform; HeroState_Move only queued the motion's step.
        Mat4 Actor() override { return m.moverWorld().ActorXform(); }
        bool Ready(uint32_t h) override { return h != 0xffff && m.casts[h & 63].handle == h; }
        bool Hit(uint32_t h) override {
            Vec3 pos;
            return m.takeCast(h, &pos);
        }
        uint32_t Ray(const Vec3& from, const Vec3& to) override {
            coll::Hit h{};
            const bool hit = coll::ray(*m.f->world, from, to, coll::presetMask(3), h);
            return m.issueCast(hit, h.pos);
        }
    } handPoses;

    // ---- CheckTransitions -----------------------------------------------------------------------------------------
    template <class Env>
    struct CheckQ : Env {
        Impl& m;
        explicit CheckQ(Impl& i) : m(i) {}
        bool Ready() override { return true; }  // no combat component 0xb2639b0 on the host
        void Inputs(uint8_t block[0x40], Vec3* stickDir, float* stickMag) override {
            std::memcpy(block, &m.pose, 0x40);
            *stickDir = m.f->tm->stick;
            *stickMag = m.f->tm->f7d4;
        }
        void RefreshSides() override { m.refreshSides(); }
        bool Tm113b0d0() override { return false; }
        bool Tm688() override { return false; }
        bool Tm1c0() override { return false; }
        bool Tm1f8() override { return false; }
        bool Tm4c0() override { return false; }
        bool Tm170(float) override { return false; }
        bool Tm260() override { return false; }
        bool Tm278() override { return false; }
        bool Tm3e0(uint32_t flags) override { return m.webZip(flags); }
        bool JumpDir(Vec3* out) override { return st::BeamJumpDir(*m.local, m.ref, out); }
        bool PathJumpScale(float, float*) override { return false; }  // no 0xae9d900 component on LS
        bool GroundJump(uint8_t type, uint32_t flags, const Vec3* dir, const st::SwingJumpData& d,
                        float window) override {
            return m.h->groundJump(type, flags, dir, &d, window);
        }
        bool Jump(float window) override { return m.h->jump(window); }
        bool Tm728() override { return false; }
        bool Tm113b9a0(uint32_t, bool) override { return false; }
        bool Tm650() override { return false; }
        bool Q1219210() override { return false; }
        st::BeamWalkConfig Config() override { return m.tun->walk; }
        bool HasActorPerch() override { return true; }  // HeroBeamCollision, created at OnEnter
        bool SideInput(const Vec3& stick, float angle) override { return st::BeamSideInput(m.coll, stick, angle); }
        bool NoSideExit() override { return (m.pathOf(m.ref.handle)->flags >> 8) & 1; }
        bool Walkoff(const Vec3& stick, uint32_t type) override { return st::BeamWalkoff(stick, type, m.walkoff); }
        bool Q12045f0() override { return false; }  // BeamHop 0x12045f0 not ported
        bool Q1204be0() override { return st::BeamSideExit(*m.local, *m.f->tm, m.sideExit); }
    };
    template <class Env>
    struct IdleCheckBase : CheckQ<Env> {
        using CheckQ<Env>::CheckQ;
        using CheckQ<Env>::m;
        bool HasCombat() override { return false; }
        bool CombatMode12() override { return false; }
        float TimeInState() override { return m.timeInState(); }
        bool Q115dd50() override { return false; }
        uint8_t ActorF2f7e0() override { return 0; }
        const st::BeamIdleProc& Processor() override { return m.ip; }
        bool Proc1209050() override { return st::BeamIdleIntroDone(m.ip, m.idleEnter); }
        bool NextBeam(lg::Entry*, float, bool) override { return false; }  // 0x1203f70 not ported
        bool PlatformChanged() override { return false; }
        bool PerchTarget() override { return false; }  // perch-to-perch launch not hosted
        bool Pressed(uint32_t action, float window) override { return m.f->input->pressed(action, window); }
        bool Tm528() override { return false; }
        bool DropEligible() override {
            const lg::CurveXform* x = m.curve(m.ref.handle);
            return x && x->curve.samples && x->curve.samples[x->curve.nsamples - 1] > 1.01f;
        }
        bool Fall() override { return m.h->fall({0.0f, 0.0f, 0.0f}); }
        void LockActions() override {
            for (uint32_t index : {0xfu, 0x21u, 0x20u}) m.h->addLock(index, 2, 0.5f);
        }
        bool F93d70() override { return st::BeamFinderAhead(m.finder, 1.25f, true) != nullptr; }
        bool Move(float angle, uint32_t mode, const lg::Entry* ref, uint32_t hash) override {
            return st::BeamMove(m.il.b, m.f->tm->f7c4, m.f->tm->f7d4, angle, mode, ref, hash, m.tun->ids.beamMove,
                                m.moveReq);
        }
        bool OtherResolves() override { return m.snap.valid(m.ip.other.handle); }
        double Dt() override { return m.f->dt; }
        bool Tm340() override { return st::TransitionFreeRunLaunchHeld(*m.f->tm, m.f->stickMin, m.ledgeExit); }
        bool Tm318() override {
            return st::TransitionJumpDownStick(*m.f->tm, m.f->stickMin, m.f->tracker->charge, m.ledgeExit);
        }
    };
    // vfa0 0x120b040: the charge-jump request 0x1204780 (moveCheck answers its reads), then false.
    struct IdleCheckQ final : IdleCheckBase<st::BeamIdleCheckEnv> {
        using IdleCheckBase::IdleCheckBase;
        bool LocalVfa0() override {
            st::BeamChargeJump(m.ref, m.tun->chargeJumpId, m.moveCheck);
            return false;
        }
    } idleCheck;
    struct ChargeCheckQ final : IdleCheckBase<st::BeamChargeJumpCheckEnv> {
        using IdleCheckBase::IdleCheckBase;
        bool LocalVfa0() override { return false; }  // 0x120a0c0
        bool TrackerCharge(float* charge) override {
            *charge = m.f->tracker->charge;
            return true;
        }
        bool BeamIdle(uint64_t handle, float t, uint32_t anim, uint32_t flags, float f40) override {
            return m.transitionIdle(handle, t, anim, flags, f40);
        }
    } chargeCheck;
    struct MoveReqQ final : st::BeamMoveEnv {
        Impl& m;
        explicit MoveReqQ(Impl& i) : m(i) {}
        bool EnvironmentAllows() override { return true; }  // no HeroEnvironmentManagerLocal on the host
        bool DynamicSpline(uint64_t handle) override {
            const tslp::Path* p = m.pathOf(handle);
            return p && p->perch_type == 6;
        }
        bool Request(uint32_t cls, const st::LedgeRequestHead& d) override { return m.request(cls, d); }
    } moveReq;

    // ---- BeamMove processor -------------------------------------------------------------------------------------
    // The message being delivered to the processor (vf16 / 0x120c410): {hash, bytes} per variable.
    struct ProcMsg {
        struct Var {
            uint32_t hash, size;
            uint8_t bytes[12];
        } vars[10];
        int n = 0;
        template <class T>
        void put(uint32_t hash, const T& v) {
            static_assert(sizeof v <= sizeof vars[0].bytes);
            if (n == 10) throw std::logic_error("HostBeam: message full");
            vars[n].hash = hash;
            vars[n].size = sizeof v;
            std::memcpy(vars[n].bytes, &v, sizeof v);
            n++;
        }
    } msg;
    struct ProcQ final : st::BeamMoveProcEnv {
        Impl& m;
        explicit ProcQ(Impl& i) : m(i) {}
        void BaseInit() override {}
        void MoverBit2(bool on) override { m.moverFlags(on ? 0 : 4, on ? 4 : 0); }
        void Q115ca20(uint8_t) override {}
        void CameraHint(uint32_t) override {}
        void BaseEnter() override {}  // the ref is set by the Local's base OnEnter
        void FootIk() override {}     // STAND-IN: perch foot IK (flat ledges: no visible change, docs/re/ik.md)
        void AnimRemove(uint32_t hash) override { m.graph.Remove(hash); }
        void BaseExit() override {}
        bool Read(uint32_t hash, void* out, uint32_t size) override {
            for (int i = 0; i < m.msg.n; i++) {
                if (m.msg.vars[i].hash != hash) continue;
                if (m.msg.vars[i].size != size) throw std::logic_error("HostBeam: message variable size");
                std::memcpy(out, m.msg.vars[i].bytes, size);
                return true;
            }
            return false;
        }
        Vec3 MoverFacing() override { return m.mover().facing; }
        void MoverMove(const Vec3& move, const Vec3& facing, uint8_t turn) override {
            m.move(move, facing, turn != 0);
        }
        uint32_t LayerClass() override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? in->cls->hash() : 0;
        }
        int32_t GraphInt(uint32_t hash) override { return m.graph.VarInt(hash); }
        void GraphReset() override { m.graph.Restart(0); }
        double Clock() override { return m.f->now; }
        float TimeInState() override { return m.timeInState(); }
        uint32_t GraphVarU(uint32_t hash) override { return m.graph.Tag(hash); }
        uint32_t GaitState(int32_t gait) override {
            if (gait < 0x17 || gait > 0x19) throw std::logic_error("HostBeam: gait outside walk / jog / run");
            return kGaitTags[gait - 0x17];
        }
        void GraphPair(uint32_t hash, uint32_t to, uint32_t) override { m.graph.SetTag(hash, to); }
        float AnimTime() override { return m.graph.LayerTime(0); }
        void SetGraphVar(uint32_t hash, int32_t v) override { m.graph.SetVarInt(hash, v); }
        void SetGraphFloat(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        void SetAnimRate(float rate) override { m.graph.SetRate(rate, 0); }
        void ActorEvent() override {}   // STAND-IN: 0xf2f3e0
        void ActorF328e0() override {}  // STAND-IN: 0xf328e0
        uint64_t RequestClip(uint32_t clip) override { return m.graph.Request(clip, -1.0f); }
        int ClipEvents(uint64_t inst, uint32_t tag, uint32_t, st::BeamClipEvent* out, int max) override {
            const auto events = m.graph.EventsOf(m.instance(inst), tag);
            if (int(events.size()) > max) throw std::logic_error("HostBeam: more clip events than the processor keeps");
            const uint32_t field = tag == kStepEvent ? kDriverName : kBeamAction;
            for (size_t i = 0; i < events.size(); i++) {
                const uint32_t* kind = events[i].ev->Field(field);
                out[i] = {events[i].time, kind ? int32_t(*kind) : 0};
            }
            return int(events.size());
        }
        bool InstanceLooping(uint64_t inst) override { return m.instance(inst).flags & ag::kLoop; }
        void InstancePhase(uint64_t inst, uint16_t loops, float phase) override {
            m.graph.SetInstancePhase(uint32_t(inst), loops, phase);
        }
        float RootSpeed() override {
            const ag::Instance* in = m.graph.Current(0);
            if (!in || !(in->duration > 0.0001f)) return 0.0f;
            return msm2::Len(m.anim.rootMotion(*in, 0.0f, std::min(in->duration - 0.0001f, 1e6f)).t) / in->duration;
        }
        float Dt() override { return m.f->dt; }
        void BaseUpdate(float) override { m.baseUpdate(); }
        bool MoverF150() override { return m.mover().active != 0; }
        void MoverF3514aa0() override {
            mv::Hold(m.mover(), m.moverWorld());
            m.queuedPose();
        }
        float TimeInPhase() override { return m.timeInState(); }
        uint64_t Instance(uint32_t hash) override {
            const ag::Instance* in = m.graph.CurrentOf(hash);
            return in ? in->handle : 0;
        }
        // Only for Beam_Webline_Swipe, which the host never requests.
        float InstanceTime(uint64_t) override { throw std::logic_error("HostBeam: webline swipe instance"); }
        void InstanceRate(uint64_t, float) override { throw std::logic_error("HostBeam: webline swipe instance"); }
        uint64_t LayerInstance() override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? in->handle : 0;
        }
        void InstanceVar(uint64_t inst, uint32_t hash, bool on) override {
            if (!on) throw std::logic_error("HostBeam: instance flag clear");
            m.graph.HandleInstance(uint32_t(inst));
            m.graph.SetInstanceFlag(hash);
        }
        void InstanceFlag(uint64_t inst, uint32_t hash, bool on) override {
            m.graph.HandleInstance(uint32_t(inst));
            m.graph.PinTag(hash, on);
        }
    } procEnv;

    // ---- BeamMove Local -----------------------------------------------------------------------------------------
    struct FacingQ final : msm2::anim::FacingWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit FacingQ(Impl& i) : m(i) {}
        Mat4 ActorMatrix() override { return m.pose; }
        Mat4 ActorTransform() override { return m.pose; }
        float Dt() override { return m.f->dt; }
        const msm2::anim::ClipClock* Clip() override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return nullptr;
            clock = {c->prevPhase, c->phase, c->duration};
            return &clock;
        }
        bool RootHold() override { return (m.graph.flags48 & 2) != 0; }
        msm2::Quat ClipRoot(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            return c ? m.anim.rootMotion(*c, t0, t1).q : msm2::Quat{0, 0, 0, 1};
        }
        msm2::Quat RootToEnd() override { return Layer0RootToEnd(m.anim, m.graph).q; }
        msm2::Quat FrameRoot() override { return m.frameRoot().q; }
    } facing;
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
        const float t0 = c->prevPhase * c->duration, t1 = c->Time();
        if (t1 >= t0) return anim.rootMotion(*c, t0, t1);
        const ag::Graph::RootPose a = anim.rootMotion(*c, t0, c->duration), b = anim.rootMotion(*c, 0.0f, t1);
        return {b.q, a.t + b.t};
    }
    struct MoveLocalQ final : st::BeamMoveInputEnv, st::BeamMoveEventEnv, st::BeamMoveMotionEnv,
                              st::BeamMoveFacingEnv, st::BeamMovePhasesEnv, st::BeamMoveCameraEnv,
                              st::BeamMoveBatchAEnv, st::BeamMoveBatchBEnv, st::BeamMoveLifeEnv,
                              st::BeamMoveInitEnv {
        Impl& m;
        explicit MoveLocalQ(Impl& i) : m(i) {}
        // init
        void BaseInit() override {}  // b.ref is set by enterRequested
        uint32_t EntityClock() override { return 0; }  // no entity clocks on the host: the phase clock is f->now
        float TimeInPhase() override { return m.timeInState(); }
        float PhaseTime() override { return float(m.f->now) - m.ml.phase.time; }
        // inputs
        Vec3 Stick(float window) override {
            const msm2::stick::Args a{true, window, 0.12f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY,
                                      false, true, 0};
            return m.f->input->stickWorld(a, nullptr, nullptr, *m.f->inputHost);
        }
        float StickMagnitude() override {
            float angle;
            return m.f->input->stickPolar(&angle);
        }
        void ActorBlock(uint8_t out[0x40]) override { std::memcpy(out, &m.pose, 0x40); }
        int32_t MoverMode() override { return m.f->inputHost->moverMode(); }
        bool Sprint() override { return m.f->input->analogAbove(kSprint, 0.0f); }
        const lg::Entry* FinderAhead() override { return st::BeamFinderAhead(m.finder, 3.0f, true); }
        bool FinderEnd() override {
            lg::Entry hop{};
            return st::BeamFinderHopTarget(m.finder, hop, 2.0f, m.finderEnv);
        }
        float CameraYawDelta() override { return m.f->camTurnX; }
        bool EnvironmentAllows() override { return true; }
        // events
        bool StopRange(int32_t clip, float* out) override {
            *out = eventTime(m.graph, m.graph.Probe(uint32_t(clip)), 0x3bff28c9);
            return true;
        }
        float EventTime(uint32_t tag) override {
            const ag::Instance* in = m.graph.Current(0);
            return in ? eventTime(m.graph, *in, tag) : -1.0f;
        }
        // motion
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        Vec3 RootMotion() override { return m.frameRoot().t; }
        float ClipTime() override { return m.graph.LayerTime(0); }
        Vec3 PlatformMotion(uint64_t, const Vec3&) override { return {0.0f, 0.0f, 0.0f}; }
        void MoveRef(lg::Entry& ref, float dist, const Vec3& dir) override {
            msm2::launch::MoveRef(ref, 0x80, dist, true, &dir, 1.58824956f, m.snap);
        }
        // facing
        bool PlatformTurn(uint64_t, const Vec3&, msm2::Quat*) override { return false; }
        st::BeamMoveClip Clip() override {
            const ag::Instance* in = m.graph.Current(0);
            if (!in) return {false, false, 0.0f};
            return {true, (in->flags & ag::kBlendIn) != 0, in->weight};
        }
        void SetActorMatrix(const Mat4& mat) override {
            m.pose = mat;
            m.moverWorld().SetActorRotation({{row(mat, 0), row(mat, 1), row(mat, 2)}});
        }
        bool Facing(Vec3* dir, const msm2::wallrun::FacingRequest& r) override {
            return msm2::anim::RequestFacing(r, dir, m.facing);
        }
        // phases
        bool LayerClip(uint32_t* id) override {
            const ag::Instance* in = m.graph.Current(0);
            if (in) *id = in->cls->hash();
            return in != nullptr;
        }
        bool HasCombat() override { return false; }
        bool CombatMode12() override { return false; }
        float PhaseClock() override { return float(m.f->now); }
        bool NearEnd(float window) override { return m.graph.NearEnd(window, 0); }
        uint32_t StopClip() override { return uint32_t(st::BeamMoveProcStopClip(m.mp, m.procEnv)); }
        bool StanceFlag() override { return false; }
        bool Play(uint32_t hash, int32_t) override {  // STAND-IN: the variant variable 0xbcb74ebf is not set
            m.graph.Probe(hash);
            return true;
        }
        Mat4 ActorTransform() override { return m.pose; }
        void GraphMessage() override { st::BeamMoveProcMessage(m.ml, *this); }
        // camera
        bool HasCamera() override { return true; }
        void CameraAlign(const Vec3& side, const Vec3& tangent, const Vec3& dir) override {
            msm2::camera::FollowController& c = *m.f->camera;
            c.m6_set_target = side;
            c.m6_set_74 = tangent;
            c.m6_set_74_on = 1;
            c.m6_set_68 = dir;
            c.m6_set_68_on = 1;
            c.ebd = 1;
            c.m6_active = 0;
        }
        void CameraRelease() override {
            m.f->camera->m6_set_74_on = 0;
            m.f->camera->m6_set_68_on = 0;
        }
        // batch A
        void BaseBatchA(float dt) override { st::BeamBaseLocalBatchA(m.ml.b, dt, m.localEnv); }
        const lg::Entry* FinderNext() override { return st::BeamFinderAhead(m.finder, 0.66f, true); }
        bool NextBeam(lg::Entry*) override { return false; }        // 0x1203f70 not ported
        void MoverMode(int32_t) override {}
        void CameraFlag(bool) override {}
        void SendGraphVars(const st::BeamMoveGraphVars& v) override {
            m.msg = {};
            m.msg.put(0xcb86ef8f, v.move);
            m.msg.put(0xb37847ee, v.facing);
            m.msg.put(0x7a248ff0, v.graphTurn);
            m.msg.put(0x16753237, v.speed);
            m.msg.put(0x8011f4c8, v.gait);
            m.msg.put(0xfaf1bd0, v.clip);
            m.msg.put(0xbcb74ebf, v.variant);
            m.msg.put(0x419f8944, v.pitch);
            m.msg.put(0x860eb7a1, v.turnStart);
            st::BeamMoveProcGraphMessage(m.mp, m.procEnv);
        }
        // batch B
        void Look(float dt) override { st::BeamLook(m.ml.b, dt, m.localEnv); }
        float SinceUpdate() override { return m.updateTime < 0.0 ? 1e6f : float(m.f->now - m.updateTime); }
        float TimeInState() override { return m.timeInState(); }
        void SendUpdate(const st::BeamMoveUpdate&) override { m.updateTime = m.f->now; }  // receiver not located
        void DriverBatch(float) override {}  // STAND-IN: 0x29ba030 driver batch
        // life
        void LookupMessages() override {}
        void SendProcVars(const st::BeamMoveProcVars& v) override {
            m.msg = {};
            m.msg.put(0x16753237, v.speed);
            m.msg.put(0x8011f4c8, v.gait);
            m.msg.put(0xfaf1bd0, v.clip);
            m.msg.put(0xbcb74ebf, v.variant);
            m.msg.put(0x5263ab89, v.walking);
            m.msg.put(0x860eb7a1, v.turnStart);
            st::BeamMoveProcMessage(m.mp, m.procEnv);
        }
    } moveLocal;
    st::BeamMoveEnvs moveEnvs() {
        return {moveLocal, moveLocal, moveLocal, moveLocal, moveLocal, moveLocal, moveLocal};
    }
    st::BeamMoveLifeEnvs lifeEnvs() { return {localEnv, moveLocal, moveLocal, moveLocal, moveLocal}; }

    struct MoveCheckQ final : CheckQ<st::BeamMoveCheckEnv> {
        using CheckQ::CheckQ;
        bool TmF802Bit6() override { return (m.f->tm->f802 >> 6) & 1; }
        bool NearPoint(float, float) override { return false; }  // STAND-IN: [cache+0xe8] points not located
        bool MoverF45d() override { return false; }
        bool FinderPastEnd() override { return st::BeamFinderPastEnd(m.finder); }
        bool FinderForward() override { return st::BeamFinderForward(m.finder); }
        double FrameDt() override { return m.f->dt; }
        float TimeInPhase() override { return m.timeInState(); }
        bool ClipDone() override { return m.graph.NearEnd(0.0f, 0); }
        bool TrackerCharge(float* charge) override {
            *charge = m.f->tracker->charge;
            return true;
        }
        bool Macro100() override { return false; }
        bool ChargeJumpBlocked() override { return false; }
        bool Request(uint32_t cls, const st::LedgeRequestHead& d) override { return m.request(cls, d); }
    } moveCheck;
    st::BeamMoveTypeIds moveIds() const { return {tun->ids.beamIdle, tun->chargeJumpId}; }

    // ---- HeroBeamCollision and the walk-off ---------------------------------------------------------------------
    st::BeamCollision coll{};
    struct CollQ final : st::BeamCollisionEnv {
        Impl& m;
        bool hit[4] = {};
        st::BeamSideHit hits[4] = {};
        explicit CollQ(Impl& i) : m(i) {}
        void Sweep(int slot, const Vec3& from, const Vec3& to, float radius) override {
            coll::Hit h{};
            hit[slot] = coll::sweep(*m.f->world, from, to, radius, coll::presetMask(3), h);
            hits[slot] = {h.pos.y, h.flags};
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
        coll.charge = state == State::BeamIdle || state == State::ChargeJump ? (ip.flags >> 3) & 1 : 0;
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
        uint32_t RefHandle() override {
            st::BeamFinderActivate(m.finder, &m.ref, m.finderEnv);
            return 1;
        }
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
        void AimFlag(bool on) override { m.f->aim->flag(on); }
        float TimeInState() override { return m.timeInState(); }
        void AimUpdate() override {
            m.f->aim->update({m.f->dt, m.f->hero, m.f->cameraMatrix, m.f->input, m.f->inputHost});
        }
        float AimYaw() override { return m.f->aim->yaw(); }
        float AimPitch() override { return m.f->aim->pitch(); }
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
        // HeroCameraConfig +0x1a0 ShakeWebRushLandPerch (camerashake_webrush_land_perch.config).
        bool PlayImpact() override {
            m.f->shakes->spawn(0xb39ed90b49495a13, true, true);
            return true;
        }
    } localEnv;

    // ---- transitions --------------------------------------------------------------------------------------------
    bool request(uint32_t cls, const st::LedgeRequestHead& d) {
        if (cls == kDynamicSplineMove) return false;  // not hosted
        if (cls != kPerchEnter && cls != kBeamIdle && cls != kChargeJump && cls != kBeamMove) throw std::logic_error("HostBeam: request class");
        if (d.size > sizeof req) throw std::logic_error("HostBeam: request size");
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
    // The side exit 0x1204be0's calls and TM vf99 / vf104's.
    struct SideExitQ final : st::BeamSideExitEnv {
        Impl& m;
        explicit SideExitQ(Impl& i) : m(i) {}
        bool StickGate(const Vec3&) override { return true; }  // 0x144ec00: true without a look component target
        bool NoSideExit() override { return (m.pathOf(m.ref.handle)->flags >> 8) & 1; }
        bool GroundFreeRun() override { return m.h->groundFreeRun(); }
    } sideExit;
    struct LedgeExitQ final : st::LedgeExitEnv {
        Impl& m;
        explicit LedgeExitQ(Impl& i) : m(i) {}
        bool JumpDown(const st::JumpDownParams& p) override { return m.h->jumpDown(p); }
        bool FreeRunLaunch() override { return m.h->freeRunLaunch(); }
    } ledgeExit;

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
        } else if (cls == kBeamIdle || cls == kChargeJump) {
            const auto q = *reinterpret_cast<const st::BeamIdleRequest*>(req);
            state = cls == kBeamIdle ? State::BeamIdle : State::ChargeJump;
            ip = {};
            il = {};
            ip.ref = reinterpret_cast<uint64_t>(&ref);
            il.b.ref = reinterpret_cast<uint64_t>(&ref);
            local = &il.b;
            if (cls == kBeamIdle) st::BeamIdleOnEnter(ip, q, idleEnter);
            else st::BeamChargeJumpOnEnter(ip, q, idleEnter);
            st::BeamIdleLocalOnEnter(il, q, localEnv);
        } else if (cls == kBeamMove) {
            const auto q = *reinterpret_cast<const st::BeamMoveRequest*>(req);
            state = State::BeamMove;
            mp = {};
            ml = {};
            ml.b.ref = reinterpret_cast<uint64_t>(&ref);
            updateTime = -1.0;
            local = &ml.b;
            st::BeamMoveLocalInit(ml, moveLocal);
            st::BeamMoveProcInit(mp, procEnv);
            st::BeamMoveProcEnter(mp, q.f42, procEnv);
            st::BeamMoveOnEnter(ml, q, tun->walk.inputMotionAngle, f->tm->f7d4, tun->speeds, lifeEnvs());
        } else {
            throw std::logic_error("HostBeam: no perch request");
        }
    }
    // 0x1218f10, the start of the BeamIdle and BeamMove processor updates: the ref refresh 0xfaa060 (static LS ledges:
    // nothing), 0xf32d30 on the tracker, then 0x1218a00, which hands the hero's weight
    // (0xba40e0) to a perched entity's flexible-path component 0xae9d900 at the hands within 0.4 m (LS paths have none).
    void baseUpdate() { msm2::tracker::SetLedge(*f->tracker, ref, f->now); }
    void batches() {
        h->animAdvance();
        if (state == State::PerchEnter) {
            st::PerchEnterUpdate(pp, f->dt, perchEnv);
            st::PerchEnterLocalBatch(pl, localEnv);
        } else if (state == State::BeamIdle || state == State::ChargeJump) {
            st::BeamBaseLocalBatchA(il.b, f->dt, localEnv);
            baseUpdate();
            st::BeamIdleMotion(ip, ref, f->dt, idleMotion);
            st::BeamIdleHandPoses(ip, handPoses);
            if (state == State::ChargeJump) st::BeamChargeJumpUpdate(ip, idleEnter);
            else st::BeamIdleAnimUpdate(ip, f->dt, idleEnter);
            st::BeamIdleLocalBatchB(il, f->dt, localEnv);
        } else {
            st::BeamMoveBatchA(ml, f->dt, tun->walk.inputMotionAngle, f->tm->f7d4, tun->speeds, moveEnvs());
            st::BeamMoveProcUpdate(mp, f->dt, procEnv);
            st::BeamMoveBatchB(ml, f->dt, moveLocal);
        }
    }
    void exitState() {
        if (state == State::PerchEnter) {
            st::PerchEnterLocalOnExit(pl, localEnv);
        } else if (state == State::BeamIdle || state == State::ChargeJump) {
            st::BeamIdleLocalOnExit(il, localEnv);
            st::BeamIdleOnExit(ip, toPointLaunch, idleEnter);
        } else {
            st::BeamMoveOnExit(ml, lifeEnvs());
            st::BeamMoveProcExit(mp, procEnv);
        }
        state = State::None;
        local = nullptr;
        toPointLaunch = false;
    }
    bool webZip(uint32_t flags) {
        const BeamHost::Zip z = h->webZip(flags);
        toPointLaunch = z == BeamHost::Zip::PointLaunch;
        return z != BeamHost::Zip::None;
    }
    void begin(const BeamFrame& fr, BeamHost& host) {
        f = &fr;
        h = &host;
        pose = fr.hero;
        vel = fr.moverVel;
    }
};

HostBeam::HostBeam(const std::string& tuningPath, tslp::LedgeWorld& ledges, SwingAnim& anim, uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(loadBeamTuning(tuningPath), ledges, anim, rng)) {}

HostBeam::~HostBeam() = default;

void HostBeam::reset() {
    m_->state = State::None;
    m_->coll = {};
    m_->finder = {};
    m_->local = nullptr;
    m_->reqClass = 0;
}

bool HostBeam::perchRequest(const BeamFrame& f, const msm2::launch::PerchRecord* rec, bool force, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    const st::TransitionManager& tm = *f.tm;
    const st::PerchTmInput in{tm.pos, f.moverVel, tm.f7c4, tm.f7d4};  // TM +0x7b4: the mover velocity (as HostZip)
    m.transPerch.rec = rec;
    return st::TransitionPerch(force, in, m.tun->ids, m.transPerch);
}

bool HostBeam::idleEntry(const BeamFrame& f, uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40,
                         BeamHost& h) {
    if (!idleRequest(f, entity, t, anim, flags, f40, h)) return false;
    requestedEntry(f, h);
    return true;
}

bool HostBeam::idleRequest(const BeamFrame& f, uint64_t entity, float t, uint32_t anim, uint32_t flags, float f40,
                           BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    return m.transitionIdle(entity, t, anim, flags, f40);
}

void HostBeam::requestedEntry(const BeamFrame& f, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    m.pose = f.hero;
    m.enterRequested();
    m.batches();
    m.issueSides();
    st::BeamFinderUpdate(m.finder, m.finderEnv);
}

bool HostBeam::frame(const BeamFrame& f, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    if (m.state == State::PerchEnter) m.jump->frame(f.input->analogAbove(kJump, 0.0f) ? 1.0f : 0.0f, f.inputDt);
    st::BeamCollisionResults(m.coll, m.tun->walk, m.collEnv);
    st::BeamFinderResultsPass(m.finder, m.finderEnv);
    bool left;
    if (m.state == State::PerchEnter)
        left = st::PerchEnterCheckTransitions(m.pl, m.ref, m.perchCheck);
    else if (m.state == State::BeamIdle)
        left = st::BeamIdleCheckTransitions(m.il, m.ref, m.idleCheck);
    else if (m.state == State::ChargeJump)
        left = st::BeamChargeJumpCheckTransitions(m.il, m.ref, m.chargeCheck);
    else
        left = st::BeamMoveCheckTransitions(m.ml, m.ref, m.moveIds(), m.moveCheck);
    // A request (0x119fac0) switches the state even when CheckTransitions returns false, as the BeamIdle Local's vf20
    // 0x120b040 (0x1204780) does.
    if (left || m.reqClass) {
        m.exitState();
        if (!m.reqClass) {
            m.coll.pending = m.coll.valid = 0;  // the next batch A consumes the sweeps, batch B clears valid
            return false;
        }
        m.enterRequested();
    }
    m.batches();
    m.issueSides();
    st::BeamFinderUpdate(m.finder, m.finderEnv);
    return true;
}

void HostBeam::leave(const BeamFrame& f, BeamHost& h) {
    Impl& m = *m_;
    m.begin(f, h);
    m.exitState();
    m.coll.pending = m.coll.valid = 0;
}

bool HostBeam::active() const { return m_->state != State::None; }
HostBeam::State HostBeam::state() const { return m_->state; }
const Mat4& HostBeam::pose() const { return m_->pose; }
Vec3 HostBeam::velocity() const { return m_->vel; }
const msm2::ledge::Entry& HostBeam::ref() const { return m_->ref; }

lg::Entry HostBeam::nearestPointPerch(Vec3 p) const {
    const tslp::View& v = m_->ledges.view();
    float best = 5.0f, bestT = 0.0f;
    uint32_t bestPath = UINT32_MAX;
    for (uint32_t i = 0; i < v.header->path_count; i++) {
        if (v.paths[i].perch_type != 4 || v.paths[i].point_count < 2) continue;
        const lg::CurveXform& x = m_->ledges.xform(i);
        float t, d;
        if (x.curve.ctype == 2)
            lg::ClosestPolylineWorld(x, p, &t, &d);
        else
            lg::ClosestSplineWorld(x, p, &t, &d, 1);
        if (d < best) best = d, bestT = t, bestPath = i;
    }
    if (bestPath == UINT32_MAX) throw std::runtime_error("HostBeam: no LS point perch within 5 m of the start");
    lg::Entry e{};
    lg::SetRef(e, bestPath + 1, bestT, 0, nullptr, m_->ledges);
    return e;
}
const st::BeamPathFinder& HostBeam::finder() const { return m_->finder; }
const st::BeamMoveLocal& HostBeam::moveLocal() const { return m_->ml; }
const st::BeamIdleProc& HostBeam::idleProc() const { return m_->ip; }
const st::BeamIdleLocal& HostBeam::idleLocal() const { return m_->il; }

}  // namespace msm2host
