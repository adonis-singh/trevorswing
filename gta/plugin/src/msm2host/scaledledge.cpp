#include "scaledledge.h"

#include <array>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>

#include "contour.h"
#include "ledgegrab.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/state_ground_jump.h"
#include "ported.h"

namespace msm2host {

namespace st = msm2::state;
namespace lg = msm2::ledge;
namespace ag = msm2::animgraph;
namespace L = msm2::launch;

namespace {

constexpr uint32_t kSyncBone = 0xbc899af4;
constexpr uint32_t kExitEvent = 0x3bff28c9;
// MotionWarp::Window clip events, looked up by 0x32d1340 (0x3256e90).
constexpr uint32_t kWarpWindow[4] = {0x3425fd39, 0xa2db0e32, 0x7452c742, 0x654cd1bc};

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("HostScaledLedge: unreachable on LS: ") + what);
}

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

uint64_t Handle(const uint8_t (&h)[8]) {
    uint64_t v;
    std::memcpy(&v, h, 8);
    return v;
}

std::array<uint8_t, 8> HandleBytes(uint64_t h) {
    std::array<uint8_t, 8> b;
    std::memcpy(b.data(), &h, 8);
    return b;
}

}  // namespace

struct HostScaledLedge::Impl {
    const LedgeGrabTuning& t;
    uint32_t overLedgeType;
    float heroGravity;
    tslp::LedgeWorld& ledges;
    HostContourWorld contour;
    SwingAnim& anim;
    ag::Graph& graph;

    alignas(16) st::ScaledLedgeProc p{};
    alignas(16) st::ScaledLedgeDriver d{};
    st::LedgeRef ref{};  // proc +0x100 and driver +0x140, both set from the request by 0xfaa0a0
    bool jump = false;
    const ScaledLedgeFrame* f = nullptr;
    ScaledLedgeCamera* cam = nullptr;
    const ag::Instance* clip = nullptr;  // the processor clip lookup, Clip() .. ClipDone()
    Motion out{};

    ScaledLedgeExit exit = ScaledLedgeExit::None;
    uint32_t beamAnim = 0;
    bool beamTimed = false;
    st::OverLedgeData overLedge{};
    ScaledLedgeTrackerBlend blend{};
    st::ScaledLedgeJumpData req{};
    lg::CurveObject camCurve;  // vf19's camera curve, 0x29e86d0
    uint32_t camCurveHandle = 0, camCurveSerial = 0;

    // Collision queries: handle (never 0 or 0xffff) -> result until read; results by id until the next frame.
    struct Line {
        bool hit;
        Vec3 pos;
        uint32_t frame;
    };
    std::unordered_map<uint32_t, Line> lines;
    std::unordered_map<uint64_t, Vec3> hits;
    uint32_t nextHandle = 1;
    uint64_t nextHit = 1;

    Impl(const LedgeGrabTuning& tuning, uint32_t type, float gravity, tslp::LedgeWorld& lw, float moverHeight,
         SwingAnim& a)
        : t(tuning), overLedgeType(type), heroGravity(gravity), ledges(lw), contour(lw, moverHeight), anim(a),
          graph(a.heroGraph()), proc(*this), drv(*this) {}

    Vec3 heroPos() const { return pos(f->hero); }
    uint64_t ledgeHandle() const { return Handle(ref.handle); }
    bool pathFlag(uint32_t bit) {
        uint64_t flags;
        std::memcpy(&flags, contour.ledgePath(ledgeHandle()) + 0x78, 8);
        return (flags >> bit) & 1;
    }
    // 0xfaa0a0(ref, handle, t, flag, extra).
    st::LedgeRef buildRef(uint64_t handle, float t, uint8_t flag, const Vec3* extra) {
        lg::Entry e{};
        lg::SetRef(e, handle, t, flag, extra, ledges);
        st::LedgeRef r;
        static_assert(sizeof e == sizeof r);
        std::memcpy(&r, &e, sizeof r);
        return r;
    }
    void setRef(const st::ScaledLedgeData& r) { ref = buildRef(Handle(r.handle), r.t, r.flag, &r.offset); }

    const ag::Instance& layer0() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("HostScaledLedge: no clip on layer 0");
        return *c;
    }
    float event(const ag::Instance& in, uint32_t type) const {
        const auto e = graph.FirstEvent(in, type);
        return e ? e->time : -1.0f;
    }
    L::RootDelta rootDelta(const ag::Instance& in, float t0, float t1) const {
        const ag::Graph::RootPose r = anim.rootMotion(in, t0, t1);
        return {r.q, r.t};
    }
    // Graph +0x538 record: layer 0's root motion over this frame's step. STAND-IN past a loop wrap: the two pieces'
    // translations are summed and the rotation is the second piece's.
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance& c = layer0();
        const float t0 = c.prevPhase * c.duration, t1 = c.Time();
        if (t1 >= t0) return anim.rootMotion(c, t0, t1);
        const ag::Graph::RootPose a = anim.rootMotion(c, t0, c.duration), b = anim.rootMotion(c, 0.0f, t1);
        return {b.q, a.t + b.t};
    }
    // 0x28cc1a0: the newest instance of class `cls` on its layer.
    const ag::Instance* findAnim(uint32_t cls) const {
        const auto it = graph.data().classes.find(cls);
        if (it == graph.data().classes.end()) return nullptr;
        const auto& list = graph.Layer(int(it->second.layer()));
        for (auto i = list.rbegin(); i != list.rend(); ++i)
            if ((*i)->cls->hash() == cls) return *i;
        return nullptr;
    }

    uint32_t sweep(float radius, const Vec3& a, const Vec3& b) {
        RayHit h{};
        const bool hit = f->world->sweep(a, b, radius, h);
        const uint32_t handle = nextHandle;
        nextHandle = nextHandle == 0xfffe ? 1 : nextHandle + 1;
        lines[handle] = {hit, h.pos, f->frame};
        return handle;
    }
    // 0x2beead0: both queries resolved; here, issued on an earlier frame.
    bool ready(const uint32_t (&h)[2]) const {
        for (uint32_t x : h) {
            const auto it = lines.find(x);
            if (it == lines.end() || it->second.frame == f->frame) return false;
        }
        return true;
    }
    // Coll_GetResult: a result only for a query that hit; the caller's handle is released.
    uint64_t result(uint32_t* handle) {
        const auto it = lines.find(*handle);
        *handle = 0xffff;
        if (it == lines.end()) return 0;
        const Line l = it->second;
        lines.erase(it);
        if (!l.hit) return 0;
        hits[nextHit] = l.pos;
        return nextHit++;
    }

    struct WarpQ final : L::WarpEngine {
        Impl& m;
        explicit WarpQ(Impl& i) : m(i) {}
        bool HeroAlive() override { return true; }
        bool HeroMatrix(Mat4* out, Vec3* scale) override {
            *out = m.f->hero;
            *scale = {1.0f, 1.0f, 1.0f};
            return true;
        }
        bool Instance(float* phase, float* duration, float* rate) override {
            const ag::Instance& c = m.layer0();
            *phase = c.phase;
            *duration = c.duration;
            *rate = c.rate;
            return true;
        }
        // The hero component's +0x538 record; the warp reads its rotation +4 and translation +0x14.
        uint8_t pose[0x78] = {};
        const uint8_t* RootPose() override {
            const ag::Graph::RootPose r = m.frameRoot();
            std::memcpy(pose + 4, &r.q, sizeof r.q);
            std::memcpy(pose + 0x14, &r.t, sizeof r.t);
            return pose;
        }
        L::RootDelta Root(float t0, float t1) override { return m.rootDelta(m.layer0(), t0, t1); }
    };

    struct ProcQ final : st::ScaledLedgeFrameWorld {
        Impl& m;
        WarpQ warp;
        explicit ProcQ(Impl& i) : m(i), warp(i) {}
        Mat4 ActorMatrix() override { return m.f->hero; }
        Vec3 ActorPosition() override { return m.heroPos(); }
        bool PathAdjust(Vec3&, Vec3&) override { unreachable("LedgePath vf+0x60 (vf+0x58 is false)"); }
        // LedgePath vf+0x58 0xf98f20 returns false.
        void PathFlags(bool* flag9, bool* adjust) override {
            *flag9 = m.pathFlag(9);
            *adjust = false;
        }
        void LedgePathOnEnter(const st::ScaledLedgeData& d) override { m.setRef(d); }
        bool Clip(uint32_t anim) override {
            if (!m.graph.data().classes.count(anim)) return false;
            m.clip = &m.graph.Probe(anim);
            return true;
        }
        float ClipLength() override { return m.clip->duration; }
        bool Reswing(float*, uint32_t*, uint64_t*) override { return false; }  // STAND-IN: no web line effect
        float Config(uint32_t hash) override { return m.event(*m.clip, hash); }
        Mat4 SampleBone(float t) override {
            ag::Instance in = *m.clip;
            in.phase = in.prevPhase = t / in.duration;
            const Vec3 j = m.anim.jointPosition(in, kSyncBone);
            return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {j.x, j.y, j.z, 1}}};
        }
        // 0x28cbd40 out +0x14: the clip's whole root translation.
        Vec3 RootMotion() override { return m.anim.rootMotion(*m.clip, 0.0f, 1e6f).t; }
        void ClipDone() override { m.clip = nullptr; }
        void Activate() override {}  // LS paths have no activation
        void GraphReset() override { m.graph.Restart(0); }
        void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        void StartClip(uint32_t anim, float rate) override {
            const ag::Instance* in = m.graph.ByHandle(m.graph.Request(anim, -1.0f));
            L::WarpInitArgs a{};
            a.Hero = 1;
            a.Comp = 1;
            a.Clip = anim;
            for (int i = 0; i < 4; i++) a.Config[i] = m.event(*in, kWarpWindow[i]);
            a.Duration = in->duration;
            a.HasComp = true;
            a.Complete = false;
            L::WarpInit(m.p.warp, a, warp);
            m.graph.SetRate(rate, 0);
        }
        void Enter() override {}
        void Callbacks() override {}
        void Advance(float) override {}
        float TimeInPhase() override { return m.graph.LayerTime(0); }  // State_TimeInPhase is 0x28cc750(graph, 0)
        void LedgeTick(const Vec3&) override {}  // STAND-IN: FreeRunTargeting is not hosted with this state
        bool SweepReady() override { return m.ready(m.p.sweep); }
        uint64_t SweepResult(uint32_t* h) override { return m.result(h); }
        Vec3 SweepHitPosition(uint64_t r) override { return m.hits.at(r); }
        uint32_t Sweep(float radius, const Vec3& from, const Vec3& to) override { return m.sweep(radius, from, to); }
        Mat4 MoverMatrix() override { return m.f->hero; }
        void Move(const Vec3& step, const Vec3& dir) override { m.out = {step, dir}; }
        Vec3 RootStep() override { return m.frameRoot().t; }
        // 0x28ccbe0: Inverse(graph +0x5b0 record, clip start to now) times the clip start to end record: the root
        // motion from now to the end in the frame of now.
        Vec3 RootRemaining() override {
            const ag::Instance& c = m.layer0();
            const float now = c.Time();
            const msm2::Quat q = m.anim.rootMotion(c, 0.0f, now).q;
            return msm2::Rotate(m.anim.rootMotion(c, now, 1e6f).t, {-q.x, -q.y, -q.z, q.w});
        }
        L::RootDelta Root(float t0, float t1) override { return m.rootDelta(m.layer0(), t0, t1); }
        float LayerTime() override { return m.graph.LayerTime(0); }
        bool LayerDone() override { return m.graph.NearEnd(0.0f, 0); }
        void ClipPhase(float* phase, float* prev, float* duration) override {
            const ag::Instance& c = m.layer0();
            *phase = c.phase;
            *prev = c.prevPhase;
            *duration = c.duration;
        }
        void WarpUpdate(L::MotionWarp& wp, Vec3* p, Vec3* dir, const Vec3& inPos, const Vec3& inDir, float t,
                        float dt) override {
            L::WarpUpdate(wp, p, dir, inPos, inDir, t, dt, warp);
        }
        // STAND-IN: no effects system; the reswing effect is never spawned.
        void FxSpawn(uint32_t*, bool, uint64_t) override {}
        void FxMove(uint32_t, const Vec3&) override {}
        void FxStop(uint32_t*) override {}
        void FxClear(uint32_t*) override {}
        bool HasFx() override { return false; }
        void LedgePathOnExit() override {}
        void MoverExit() override {}  // mover +0x154 / +0x77c flags: the host keeps no mover image
        void Deactivate() override {}
        void ExitEvents() override {}
    } proc;

    struct JumpFill final : st::SwingJumpFillEnv {
        Impl& m;
        explicit JumpFill(Impl& i) : m(i) {}
        st::JumpMotionConfig MotionConfig(uint32_t type) override {
            if (type != 7) unreachable("0xf3c0d0 jump type");
            return m.t.ledgeJump;
        }
        float StickInput() override { unreachable("0x144da50 (type 0x1c)"); }
        uint32_t TraversalAnim(uint32_t) override { unreachable("0x107db10 traversal anim"); }
        bool OverrideAnim(uint32_t*) override { unreachable("component 0xb1f3fb0 (type 0x2a)"); }
        float HeroGravity() override { return m.heroGravity; }
    };

    struct DrvQ final : st::ScaledLedgeDriverWorld {
        Impl& m;
        explicit DrvQ(Impl& i) : m(i) {}
        st::ScaledLedgeProc& Processor() override { return m.p; }
        st::ScaledLedgeWorld& ProcessorWorld() override { return m.proc; }
        Mat4 ActorMatrix() override { return m.f->hero; }
        Vec3 ActorPosition() override { return m.heroPos(); }
        bool PathComponent() override { return m.contour.resolve(m.ledgeHandle()) != 0; }
        bool PathFlag(uint32_t bit) override { return m.pathFlag(bit); }
        bool PathFlag78() override { return m.pathFlag(7); }
        void BaseOnEnter(const st::ScaledLedgeData& r) override { m.setRef(r); }
        uint32_t EntityId(const uint8_t* handle) override {
            uint64_t h;
            std::memcpy(&h, handle, 8);
            return m.contour.entity_id(h);
        }
        void CameraEnter(bool motion, Vec3* start) override {
            const Vec3 s = m.cam->enter(motion);
            if (motion) *start = s;
        }
        void CameraMotionCallback() override {}  // motion() runs vf19 while camMotion is set
        void BaseUpdateA(float) override {}      // static LS ledge: the ref refresh 0xfaa060 keeps it
        void BaseUpdateB(float) override {}
        float ExitEventTime() override { return m.event(m.layer0(), kExitEvent); }
        bool LandSweepReady() override { return m.ready(m.d.landSweep); }
        uint64_t LandResult(uint32_t* h) override { return m.result(h); }
        Vec3 LandHitPosition(uint64_t r) override { return m.hits.at(r); }
        bool ClipRoot(uint32_t anim, float t, Vec3* root) override {
            if (!m.graph.data().classes.count(anim)) return false;
            const ag::Instance& in = m.graph.Probe(anim);
            *root = m.anim.rootMotion(in, t, in.duration).t;
            return true;
        }
        uint32_t LandSweep(float radius, const Vec3& from, const Vec3& to) override {
            return m.sweep(radius, from, to);
        }
        float LayerDuration() override { return m.graph.LayerDuration(0); }
        float LayerTime() override { return m.graph.LayerTime(0); }
        bool LayerDone() override { return m.graph.NearEnd(0.0f, 0); }
        void CameraBlend(float rate) override { m.cam->blend(rate); }
        void BaseOnExit() override {}
        void CameraExit() override { m.cam->exit(); }
        // One camera curve at a time (the driver holds one handle); camCurveHandle is 0 with none, else its high
        // byte is nonzero.
        bool live(uint32_t h) const { return m.camCurveHandle && h == m.camCurveHandle; }
        void ReleaseCameraCurve(uint32_t h) override {
            if (live(h)) m.camCurveHandle = 0;
        }
        bool CameraCurveLive(uint32_t h) override { return live(h); }
        uint32_t CameraCurveNew(const Vec3* pts, uint32_t n) override {
            // The transform's +0x6c (the engine clock) is not read by vf19.
            lg::InitFromPoints(m.camCurve, pts, int(n), 0.0f);
            m.camCurveSerial = (m.camCurveSerial + 1) & 0xffffff;
            m.camCurveHandle = 0x01000000u | m.camCurveSerial;
            return m.camCurveHandle;
        }
        const lg::CurveXform* CameraCurve(uint32_t h) override {
            return live(h) ? &m.camCurve.x : nullptr;
        }
        bool ClipPhase(uint32_t anim, float* phase) override {
            const ag::Instance* in = m.findAnim(anim);
            if (!in) return false;
            *phase = in->phase;
            return true;
        }
        float MoverRadius() override { return m.f->moverRadius; }
        void CameraMove(const Vec3& p) override { m.cam->move(p); }
        bool SprintHeld() override { return m.f->sprint; }
        bool Indoor() override { return false; }  // STAND-IN: 0x14543b0 interior test
        bool RequestBeamIdle(uint32_t anim, bool timed) override {
            m.beamAnim = anim;
            m.beamTimed = timed;
            m.exit = ScaledLedgeExit::BeamIdle;
            return true;
        }
        bool WallRun() override { return false; }      // STAND-IN: TransitionWallRun from a ledge is not hosted
        bool SprintMount() override { return false; }  // STAND-IN: HeroStateSprintMount is not hosted
        bool JumpDown(const Vec3&) override { return false; }  // STAND-IN: TransitionJumpDown is not hosted
        st::SwingJumpData LedgeJump(float height) override {
            JumpFill env(m);
            return st::SwingJumpFill(7, height, env);
        }
        std::array<uint8_t, 8> PathEntityHandle() override { return HandleBytes(m.contour.resolve(m.ledgeHandle())); }
        bool RequestOverLedge(const st::OverLedgeData& d) override {
            m.overLedge = d;
            m.exit = ScaledLedgeExit::OverLedge;
            return true;
        }
        void ReleaseBlend(float a, float b) override { m.blend.release[0] = a, m.blend.release[1] = b; }
        void JumpBlend(float a, float b) override { m.blend.jump[0] = a, m.blend.jump[1] = b; }
        void SetF3d0(float x) override { m.blend.f3d0 = x; }
        void SetF3d8(float x) override { m.blend.f3d8 = x; }
        void TmA88() override {
            const uint32_t two = 2;
            std::memcpy(reinterpret_cast<uint8_t*>(m.f->tm) + 0xa88, &two, 4);
        }
        // Data 0x121c460 on the driver's ledge; the facing goes into the ledge frame 0x121cb40 (on an LS path
        // BasisFromDirPos(ref point, ref normal, up)) by 0x121d180, the zero point by 0x121d260 stays zero.
        bool RequestScaledLedge(uint32_t anim, const Vec3& facing) override {
            st::LedgeGrabRequest r{};
            r.anim = anim;
            r.t = m.ref.t;
            r.flag = m.ref.flag;
            m.req = st::LedgeGrabRequestData(r, m.t.typeId, m.ref.handle);
            st::ScaledLedgeData& q = m.req.d;
            q.f67 = q.f68 = 1;
            const st::LedgeRef l = m.buildRef(m.ledgeHandle(), m.ref.t, m.ref.flag != 0, nullptr);
            const Mat4 b = msm2::BasisFromDirPos(l.point, l.normal, {0.0f, 1.0f, 0.0f});
            const auto dot = [&](const msm2::Vec4& row) {
                return facing.x * row.x + facing.y * row.y + facing.z * row.z;
            };
            q.localDir = {dot(b.r[0]), dot(b.r[1]), dot(b.r[2])};
            q.localPos = {0.0f, 0.0f, 0.0f};
            m.jump = false;
            m.exit = ScaledLedgeExit::ScaledLedge;
            return true;
        }
        bool RequestLedgeVault(const Vec3&) override {
            m.exit = ScaledLedgeExit::LedgeVault;
            return true;
        }
        bool Fall() override {
            m.exit = ScaledLedgeExit::Fall;
            return true;
        }
        bool AnimNearEnd(float t) override { return m.graph.NearEnd(t, 0); }
        std::array<uint8_t, 8> EntityPathHandle() override { return HandleBytes(m.d.entity); }
        std::array<uint8_t, 8> EntityHandle() override { return HandleBytes(m.d.entity); }
    } drv;
};

HostScaledLedge::HostScaledLedge(const LedgeGrabTuning& tuning, uint32_t overLedgeType, float heroGravity,
                                 tslp::LedgeWorld& ledges, float moverHeight, SwingAnim& anim)
    : m_(std::make_unique<Impl>(tuning, overLedgeType, heroGravity, ledges, moverHeight, anim)) {}

HostScaledLedge::~HostScaledLedge() = default;

void HostScaledLedge::enter(const st::ScaledLedgeJumpData& r, bool jump, const ScaledLedgeFrame& f,
                            ScaledLedgeCamera& cam) {
    Impl& m = *m_;
    m.f = &f;
    m.cam = &cam;
    m.jump = jump;
    m.lines.clear();
    m.hits.clear();
    std::memset(&m.p, 0, sizeof m.p);
    std::memset(&m.d, 0, sizeof m.d);
    const float one = 1.0f;
    for (uint8_t* base : {m.p.base, m.d.base}) {
        std::memcpy(base + 0x18, &one, 4);
        base[0x25] = 1;
    }
    m.p.ledge = &m.ref;
    m.d.ledge = &m.ref;
    if (jump)
        st::ScaledLedgeJumpOnEnter(m.d, r, m.drv);
    else
        st::ScaledLedgeDriverOnEnter(m.d, r.d, m.drv);
    st::ScaledLedgeOnEnter(m.p, st::kScaledAnimToLedgeClass, r.d, m.proc);
}

ScaledLedgeExit HostScaledLedge::check(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam) {
    Impl& m = *m_;
    m.f = &f;
    m.cam = &cam;
    m.exit = ScaledLedgeExit::None;
    const bool left = m.jump ? st::ScaledLedgeJumpCheckTransitions(m.d, m.overLedgeType, m.drv)
                             : st::ScaledLedgeCheckTransitions(m.d, m.overLedgeType, m.drv);
    if (!left) return ScaledLedgeExit::None;
    st::ScaledLedgeDriverOnExit(m.d, m.drv);
    st::ScaledLedgeOnExit(m.p, m.proc);
    return m.exit;
}

HostScaledLedge::Motion HostScaledLedge::motion(const ScaledLedgeFrame& f, ScaledLedgeCamera& cam) {
    Impl& m = *m_;
    m.f = &f;
    m.cam = &cam;
    m.hits.clear();
    m.out = {{0.0f, 0.0f, 0.0f}, {f.hero.r[2].x, f.hero.r[2].y, f.hero.r[2].z}};
    st::ScaledLedgeDriverUpdateA(m.d, f.dt, m.drv);
    st::ScaledLedgeUpdate(m.p, f.dt, m.proc);
    st::ScaledLedgeDriverUpdateB(m.d, f.dt, m.drv);
    if (m.d.camMotion) st::ScaledLedgeCameraMotion(m.d, m.drv);
    return m.out;
}

uint32_t HostScaledLedge::beamAnim() const { return m_->beamAnim; }
bool HostScaledLedge::beamTimed() const { return m_->beamTimed; }
Vec3 HostScaledLedge::vault() const { return m_->d.vault; }
const st::OverLedgeData& HostScaledLedge::overLedge() const { return m_->overLedge; }
const ScaledLedgeTrackerBlend& HostScaledLedge::trackerBlend() const { return m_->blend; }
const st::ScaledLedgeJumpData& HostScaledLedge::request() const { return m_->req; }

}  // namespace msm2host
