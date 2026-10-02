// HeroStateWallRunAnimToWallRun on the host: its processor, driver and entry calls over the wall run host and the
// hero graph.
#include "wallrun_animto.h"

#include <cstring>
#include <map>
#include <stdexcept>
#include <string>

#include "camera.h"
#include "coords.h"
#include "graph_facing.h"
#include "msm2/animgraph.h"
#include "ported.h"
#include "swing_anim_graph.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;

namespace {

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run anim to wall run: ") + what + " is not reached on the host");
}

constexpr uint32_t kSyncJoint = 0xbc899af4;
constexpr uint32_t kStartWebLine = 0xc2b52c3b, kStopWebLine = 0x430d2232;

}  // namespace

struct HostWallRunAnimTo::Impl final : wr::WallRunAnimToTransitionCalls,
                                       wr::WallRunAnimToCalls,
                                       wr::WallRunAnimToLocalCalls {
    SwingAnim& anim;
    ag::Graph& graph;
    const WallRunTuning& t;
    WallRunAnimToHost* h = nullptr;
    alignas(16) wr::WallRunAnimToLocal d{};
    alignas(16) wr::WallRunAnimTo p{};
    wr::WallRunAnimToRequest req{};
    bool requested = false;
    bool on = false;
    // The camera event (key [0xba5b4d0], a HeroCameraManager::Update callback each frame) registered by OnEnter.
    bool cameraEvent = false;
    // One camera curve at a time (the driver holds one handle); curveHandle is 0 with none, else its high byte is
    // nonzero.
    msm2::ledge::CurveObject curve;
    uint32_t curveHandle = 0, curveSerial = 0;
    // Rays of the last frame (read by this one) and of this one, by handle.
    struct Line {
        bool hit;
        msm2host::RayHit h;
    };
    std::map<uint32_t, Line> read, issued;
    uint32_t nextRay = 1;
    // The web line system [cache+0x2e8] (id 1): this state's lines, handle hand + 1.
    WebLine lines[2]{};
    // OnEnter's callback 0x142b8a0 for the two web line events. It sees the graph advances after OnEnter, so the
    // events of the entry frame's motion (the advance before) are not delivered.
    bool events = false, eventsLive = false;

    Impl(SwingAnim& a, const WallRunTuning& tuning) : anim(a), graph(a.heroGraph()), t(tuning) {}

    const WallRunFrame& f() { return h->Frame(); }
    HostCamera& cam() { return *f().heroCamera; }
    const ag::Instance& clip() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) throw std::logic_error("wall run anim to wall run: layer 0 is empty");
        return *c;
    }
    static const ag::Instance& instance(const void* c) { return *static_cast<const ag::Instance*>(c); }
    float event(const ag::Instance& in, uint32_t type) const {
        const auto e = graph.FirstEvent(in, type);
        return e ? e->time : -1.0f;
    }

    // WallRunAnimToTransitionCalls. EntityHandle_FromEntity of a wall is its handle.
    const msm2::wallprobe::JumpHunt& Hunt() override { return h->Hunt(); }
    uint64_t EntityRef(uint32_t key) override { return key; }
    Vec3 PointToEntity(const Vec3& v, uint32_t) override { return v; }
    Vec3 DirToEntity(const Vec3& v, uint32_t) override { return v; }
    Vec3 PointToRef(const Vec3& v, uint64_t) override { return v; }
    Vec3 DirToRef(const Vec3& v, uint64_t) override { return v; }
    bool Request(const wr::WallRunAnimToRequest& q) override {
        req = q;
        requested = true;
        return true;
    }

    // WallRunAnimToCalls (ResolveHandle, WallTransform, RefTransform and BaseExit are the driver's too)
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    bool RefTransform(uint64_t, Mat4*, Vec3*) override { return false; }
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void MoverFlagsSet() override { wallRunMoverFlags(f(), true); }
    void BaseExit() override {}
    void ExitA8() override {}
    void MoverWallDetach() override {}
    void MoverFlagsClear() override { wallRunMoverFlags(f(), false); }
    void MoverAnimDriven(bool on_) override { h->MoverAnimFlag(on_); }
    Vec3 ActorPosition() override { return row(f().hero, 3); }
    const Mat4* ActorMatrix() override { return &f().hero; }
    void WallInfo(const Vec3& n, const Vec3& v) override { h->Host().trackerWallInfo(n, v, nullptr); }
    void AnimRequest(uint32_t a) override { graph.Request(a, -1.0f); }
    void AnimRate(float rate) override { graph.SetRate(rate, 0); }
    // 0x28cb150(graph, 0) is Restart(0).
    void GraphVar(uint32_t hash, float v) override {
        graph.Restart(0);
        graph.SetVar(hash, v);
    }
    float AnimTime() override { return graph.LayerTime(0); }
    // 0x28cc700: layer 0's instance rate, 1 without one.
    float AnimSpeed() override {
        const ag::Instance* in = graph.Current(0);
        return in ? in->rate : 1.0f;
    }
    float AnimLength() override { return graph.LayerDuration(0); }
    wr::WallRunAnimToRoot RootMotion(float from, float to) override {
        const ag::Graph::RootPose r = anim.rootMotion(clip(), from, to);
        return {0, r.q, r.t};
    }
    Vec3 FrameDelta() override { return anim.frameRoot(clip()).t; }
    bool Facing(Vec3* fwd, const Vec3& dir) override {
        GraphFacing w{anim, graph, f().hero, f().dt};
        return msm2::anim::RequestFacing({dir, 100000.0f, 0.0f, 1e30f, 0, 1, 1}, fwd, w);
    }
    // The clip is the probe instance (it lives until the next Graph::Advance).
    const void* ClipFind(uint32_t a) override { return &graph.Probe(a); }
    float ClipLength(const void* c) override { return instance(c).duration; }
    float ConfigRange(const void* c, uint32_t hash) override { return event(instance(c), hash); }
    Vec3 ClipTranslation(const void* c, float time) override { return anim.rootMotion(instance(c), 0.0f, time).t; }
    void ClipRelease() override {}
    const void* PlayingClip() override { return graph.Current(0); }
    float ActorEvent(uint32_t hash) override { return event(clip(), hash); }
    // 0x28da300 of the 'sync' joint: a root joint with no rotation or scale, so its model-space matrix is its
    // translation, posed on a copy of the instance at time t.
    Mat4 BoneMatrix(const void* c, float time) override {
        ag::Instance in = instance(c);
        in.phase = in.prevPhase = time / in.duration;
        const Vec3 j = anim.jointPosition(in, kSyncJoint);
        Mat4 m = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        m.r[3] = {j.x, j.y, j.z, 1.0f};
        return m;
    }
    void RegisterEvents() override { events = true; }
    void deliverEvents() {
        for (const ag::Graph::Event& e : anim.events())
            if (e.ev->type == kStartWebLine || e.ev->type == kStopWebLine)
                wr::AnimToEvent(p, e.ev->type, WebLineHandOf(*e.ev));
    }
    const void* LineCache() override { return lines; }
    uint32_t LineComponentId(const void*) override { return 1; }
    void LinePrepare(const void*) override {}  // 0x10ebfb0 clears the system's +0x620..+0x628, not kept here
    const void* LineById(uint32_t id) override { return id == 1 ? lines : nullptr; }
    void LineStart(const void*, uint32_t* h, bool hand) override {
        *h = uint32_t(hand) + 1;
        lines[hand] = {};
    }
    void LineTarget(const void*, uint32_t h, const Vec3& at) override { lines[h - 1] = {true, at}; }
    void LineRelease(const void*, uint32_t* h) override {
        if (*h) lines[*h - 1] = {};
        *h = 0;
    }
    float JointHeight(uint32_t joint) override { return anim.jointPosition(clip(), joint).y; }
    bool RaysDone(const uint32_t* handles) override {
        for (int i = 0; i < 3; ++i)
            if (!read.count(handles[i])) return false;
        return true;
    }
    const void* RayResult(uint32_t* handle) override {
        const Line& l = read.at(*handle);
        *handle = 0xffff;
        return l.hit ? &l : nullptr;
    }
    Vec3 RayHit(const void* r) override { return static_cast<const Line*>(r)->h.pos; }
    void IssueRays(const Vec3& from, const Vec3 (&to)[3], uint32_t (&handles)[3]) override {
        for (int i = 0; i < 3; ++i) {
            Line l{};
            l.hit = h->RayWorld().ray(from, to[i], l.h);
            handles[i] = nextRay;
            nextRay = nextRay == 0xfffe ? 1 : nextRay + 1;
            issued[handles[i]] = l;
        }
    }
    const msm2::WallRunProbe& Probe() override { return h->WallProbe(); }
    void Move(const Vec3& disp, const Vec3& facing, bool) override { h->MoverMove(disp, facing); }

    // WallRunAnimToLocalCalls
    bool RequestWallRun(const wr::WallRunReentry& q) override { return h->RequestWallRun(q); }
    float TimeInState() override { return h->TimeInState(); }
    bool CacheActionHeld(uint32_t hash) override { return h->CacheActionHeld(hash); }
    Vec3 StickWorld(float* mag, float* angle) override { return h->StickWorld(mag, angle); }
    void AbilityLock() override { h->Host().lock(true); }
    void CameraEnterFlags() override {
        cam().targetState().src.flags |= 0x80;
        cam().targetMode(1, 2);
    }
    void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
        h->ProbeSetWall(point, normal, disp);
    }
    void Cache2d8Enter() override {}
    void AbilityUnlock() override { h->Host().lock(false); }
    void Cache2d8Exit() override {}
    uint32_t ProcessorId() override { return 1; }
    // 0xf74590 / 0xf745a0 / 0xf73960 on SwingCam (cm+0xc98): aim_height_on, air_dist_ovr = 40, -1.
    void CameraEnter() override {
        cam().targetState().src.flags |= 0xa0;
        cam().controller().swingcam.aim_height_on = 0;
        cam().controller().swingcam.air_dist_ovr = 40.0f;
    }
    Vec3 CameraPosition() override { return cam().targetLastPos(); }
    Vec3 CameraPivot() override {
        Vec3 p;
        std::memcpy(&p, cam().managerBytes() + 0x130, sizeof p);
        return p;
    }
    void CameraFollow(const Vec3& p) override {
        cam().targetMode(3, 2);
        f().cameraTarget->at(p, 0x18);
    }
    void CameraHold() override { cam().targetMode(1, 2); }
    void RegisterEvent() override { cameraEvent = true; }
    void CameraBack(const Vec3& back) override {
        const uint16_t on = 1;
        std::memcpy(cam().managerBytes() + 0x13c, &back, sizeof back);
        std::memcpy(cam().managerBytes() + 0x148, &on, sizeof on);
    }
    void CameraExit() override {
        cam().targetState().src.flags &= 0x5f;
        cam().controller().swingcam.aim_height_on = 1;
        cam().controller().swingcam.air_dist_ovr = -1.0f;
        std::memset(cam().managerBytes() + 0x13c, 0, 0xc);
    }
    bool AnimNearEnd(float time) override { return graph.NearEnd(time, 0); }
    const wr::WallRunAnimTo& Remote() override { return p; }
    const wr::WallRunAnimTo& ProcessorById(uint32_t) override { return p; }
    Vec3 Position() override { return row(f().hero, 3); }
    bool TryJump(const Vec3& velDir, const Vec3& normal, bool a, bool b) override {
        return h->TryJump(velDir, normal, a, b);
    }
    bool CameraCurveLive(uint32_t c) override { return curveHandle && c == curveHandle; }
    uint32_t CameraCurveNew(const Vec3* pts, uint32_t n) override {
        msm2::ledge::InitFromPoints(curve, pts, int(n), 0.0f);
        curveSerial = (curveSerial + 1) & 0xffffff;
        curveHandle = 0x01000000u | curveSerial;
        return curveHandle;
    }
    const msm2::ledge::CurveXform* CameraCurve(uint32_t c) override { return CameraCurveLive(c) ? &curve.x : nullptr; }
    bool ClipLayer(uint32_t cls, float* length, float* phase) override {
        const auto it = graph.data().classes.find(cls);
        if (it == graph.data().classes.end()) return false;
        const auto& list = graph.Layer(int(it->second.layer()));
        for (auto i = list.rbegin(); i != list.rend(); ++i)
            if ((*i)->cls->hash() == cls) {
                *length = (*i)->duration;
                *phase = (*i)->phase;
                return true;
            }
        return false;
    }
    void CameraMove(const Vec3& pos) override {
        f().cameraTarget->at(pos, 0);
        cam().reset(*f().cameraWorld);
    }
};

HostWallRunAnimTo::HostWallRunAnimTo(SwingAnim& anim, const WallRunTuning& tuning)
    : m_(std::make_unique<Impl>(anim, tuning)) {
    reset();
}
HostWallRunAnimTo::~HostWallRunAnimTo() = default;

void HostWallRunAnimTo::reset() {
    Impl& m = *m_;
    // No recording enters the state: its driver and processor bases are the wall run jump's, which share the
    // layout, and its own fields start at zero.
    m.d = {};
    std::memcpy(&m.d, &m.t.jumpDrv, offsetof(wr::WallRunAnimToLocal, proc_id));
    m.p = {};
    std::memcpy(&m.p, &m.t.jumpProc, offsetof(wr::WallRunAnimTo, to_local) + sizeof(Mat4));
    m.requested = false;
    m.on = false;
    m.cameraEvent = false;
    m.curveHandle = 0;
    m.lines[0] = m.lines[1] = {};
    m.events = m.eventsLive = false;
    m.read.clear();
    m.issued.clear();
}

bool HostWallRunAnimTo::request(const Vec3& tmPos, const Vec3& normal, const Vec3& velDir, uint32_t handle,
                                float speed, WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run anim to wall run: request while in the state");
    m.h = &h;
    m.requested = false;
    return wr::TransitionAnimToWallRun(tmPos, normal, velDir, handle, speed, 0, m) && m.requested;
}

bool HostWallRunAnimTo::requested() const { return m_->requested; }

void HostWallRunAnimTo::enter(WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run anim to wall run: enter without a request");
    m.h = &h;
    m.requested = false;
    m.on = true;
    m.read.clear();
    m.issued.clear();
    wr::AnimToDriverOnEnter(m.d, m.req, m);
    wr::AnimToOnEnter(m.p, m.req, m);
}

bool HostWallRunAnimTo::check(const wr::WallRunReentryTm& tm, WallRunAnimToHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run anim to wall run: check outside the state");
    m.h = &h;
    if (!wr::AnimToDriverCheckTransitions(m.d, h.WallProbe(), tm, m)) return false;
    wr::AnimToDriverOnExit(m);
    wr::AnimToOnExit(m.p, m);
    m.on = false;
    m.cameraEvent = false;
    m.events = m.eventsLive = false;
    return true;
}

void HostWallRunAnimTo::motion(WallRunAnimToHost& h) {
    Impl& m = *m_;
    m.h = &h;
    m.read = std::move(m.issued);
    m.issued.clear();
    if (m.eventsLive) m.deliverEvents();
    m.eventsLive = m.events;
    wr::AnimToUpdate(m.p, h.Frame().dt, m);
}

void HostWallRunAnimTo::batch(WallRunAnimToHost& h) {
    Impl& m = *m_;
    m.h = &h;
    wr::AnimToRefresh(m.p, m);
    wr::AnimToDriverUpdate(m.d, m);
    if (m.cameraEvent) wr::AnimToDriverCamera(m.d, m);
}

bool HostWallRunAnimTo::active() const { return m_->on; }

WebLine HostWallRunAnimTo::line(int hand) const { return m_->lines[hand]; }

}  // namespace msm2host
