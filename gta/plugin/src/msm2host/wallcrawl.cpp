// HostWallCrawl (wallcrawl.h): the ported wall crawl states over the host's hero, input, hunter and hero graph.
#include "wallcrawl.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "msm2/anim_facing.h"
#include "msm2/animgraph.h"
#include "msm2/stick.h"
#include "msm2/wallcrawl_corner.h"
#include "msm2/wallcrawl_enterstate.h"
#include "msm2/wallcrawl_surfaceprobe.h"
#include "msm2/wallcrawl_exit.h"
#include "msm2/wallcrawl_fromwallrun.h"
#include "msm2/wallcrawl_surface.h"
#include "msm2/wallcrawl_tofall.h"
#include "msm2/wallcrawl_tojump.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallcrawl_transitions.h"
#include "ported.h"

namespace msm2host {

namespace wc = msm2::wallcrawl;
namespace ag = msm2::animgraph;
using msm2::Mat3;
using msm2::Quat;

namespace {

// ClassInfo RVAs of the drivers (Local) and the shared states.
constexpr uint32_t kBaseLocal = 0xb259fe0, kEnterLocal = 0xb25a4e0, kIdleLocal = 0xb25ab00, kMoveLocal = 0xb25ad40,
                   kToFallLocal = 0xb25bfa0, kToJumpLocal = 0xb25c1a0, kToStandLocal = 0xb25c3a0,
                   kToWallRunLocal = 0xb25cea0, kFromWallRunLocal = 0xb25c9a0, kCornerLocal = 0xb25a2d0;
constexpr uint32_t kCrawlBase = 0xb259ed0, kEnter = 0xb25a3d0, kIdle = 0xb25aa00, kMove = 0xb25ac30,
                   kToFall = 0xb25bea0, kToJump = 0xb25c0a0, kToStand = 0xb25c2a0, kToWallRun = 0xb25cda0,
                   kFromWallRun = 0xb25c8a0, kCorner = 0xb25a1d0;
// Next state of an exit the host takes over (air, ground): no crawl class is-a it.
constexpr uint32_t kOutside = 1;
constexpr uint32_t kClipVar = 0xddb2b88c;

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall crawl: ") + what + " is not reached on the host");
}

template <class T>
T tmGet(const msm2::state::TransitionManager& tm, uint32_t off) {
    T v;
    std::memcpy(&v, reinterpret_cast<const uint8_t*>(&tm) + off, sizeof v);
    return v;
}
template <class T>
void tmSet(msm2::state::TransitionManager& tm, uint32_t off, const T& v) {
    std::memcpy(reinterpret_cast<uint8_t*>(&tm) + off, &v, sizeof v);
}

Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 cross(const Vec3& a, const Vec3& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

const Mat4 kI4 = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// IsA over the crawl classes the host runs: Idle, Move, WallRunToWallCrawl and Corner derive from the crawl bases,
// the rest from nothing here.
bool isA(uint32_t next, uint64_t cls) {
    if (next == cls) return true;
    if (cls == kBaseLocal)
        return next == kIdleLocal || next == kMoveLocal || next == kFromWallRunLocal || next == kCornerLocal;
    if (cls == kCrawlBase) return next == kIdle || next == kMove || next == kFromWallRun || next == kCorner;
    return false;
}

wc::RootMotion toRoot(const ag::Graph::RootPose& p) {
    wc::RootMotion r{};
    r.valid = 1;
    r.q = p.q;
    r.t = p.t;
    return r;
}

// WallCrawlSurfaceProbe as the hero's component starts: enabled, time scale 1, off until a crawl state switches it on.
wc::SurfaceProbe newProbe() {
    wc::SurfaceProbe p{};
    p.flags = 1;
    p.timeScale = 1.0f;
    return p;
}

// GTA walls have no entity transform: entity space is world space, and only handle 0 occurs.
void noEntity(uint32_t h) {
    if (h) unreachable("a wall entity with a transform");
}

}  // namespace

std::unique_ptr<WallCrawlTuning> loadWallCrawlTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    auto t = std::make_unique<WallCrawlTuning>();
    constexpr size_t kSize = 8 + sizeof t->air + sizeof t->crawl + sizeof t->speed + 4 + 4 + 4 + 4 + sizeof t->speedEnum;
    if (b.size() != kSize || std::memcmp(b.data(), "TSWC0003", 8) != 0)
        throw std::runtime_error("bad wall crawl tuning file " + path + " (gta/plugin/tools/wallcrawl_tuning.py)");
    size_t o = 8;
    auto take = [&](void* dst, size_t n) {
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    take(&t->air, sizeof t->air);
    take(&t->crawl, sizeof t->crawl);
    take(&t->speed, sizeof t->speed);
    take(&t->steerMode, 4);
    take(&t->altClip, 1);
    o += 3;
    take(&t->speedCount, 4);
    take(&t->speedBefore, 4);
    take(t->speedEnum, sizeof t->speedEnum);
    return t;
}

namespace wcdetail {

using State = HostWallCrawl::State;

// State, the mover stand-in and the graph helpers every adapter reads.
struct Core {
    std::unique_ptr<WallCrawlTuning> t;
    World& world;
    SwingAnim& anim;
    ag::Graph& graph;
    HostWallHunter& hunter;
    WallProbeWorld& pw;

    // STAND-IN for MSM2's MoverStandard and MoveProcessorGroundStandard: position, up and facing of the hero.
    struct Mover {
        Vec3 pos{}, prev{};
        Vec3 up{0, 1, 0};
        Vec3 normal{0, 1, 0};  // +0x600, MoveProcessorGroundWallCrawl's surface normal
        Vec3 fwd{0, 0, 1};
        Vec3 facing{0, 0, 1};  // wanted facing (HeroMoverManager facing, the frame message's dir)
        Mat3 rot{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
        Vec3 disp{}, vel{};
        Vec3 rates{};  // +0x5c8, +0x5cc, +0x5d0: RotateToward c1, c2, max rate
        float angVel = 0.0f;
        float f6dc = 0.0f;
        float dt = 0.0f;
        uint32_t f154 = 0, f77c = 0;
    } mover;
    Mat4 pose = kI4;
    Vec3 exitVel{};  // velocity the crawl last handed the hero mover

    State st = State::None;
    double enterTime = 0.0;
    uint32_t entity = 0;                     // transition data +0x24 of the current state
    uint32_t nextLocal = 0, nextShared = 0;  // next state while exits run

    wc::EnterShared enterS{};
    wc::EnterLocal enterD{};
    wc::IdleShared idleS{};
    alignas(16) wc::IdleLocal idleD{};
    wc::MoveShared moveS{};
    alignas(16) wc::MoveLocal moveD{};
    wc::ToJumpShared jumpS{};
    wc::ToFallShared fallS{};
    wc::ExitLocal exitD{};
    wc::ToStandShared standS{};
    wc::ToStandLocal standD{};
    // The actor's ToWallRun components live as long as the hero: OnEnter's vf20 reads the last use's local vectors.
    wc::ToWallRunShared towS{};
    wc::ToWallRunLocal towD{};
    wc::FromWallRunShared fromS{};
    wc::BaseLocal fromD{};
    wc::CornerShared cornerS{};
    wc::CornerLocal cornerD{};
    wc::SurfaceProc surf{};
    bool surfaceOn = false;
    HostWallCorner corner;
    wc::SurfaceProbe probe = newProbe();
    uint32_t macro = 0;     // HeroMacroState bits: vf+0x50 sets, vf+0x58 clears
    bool hmmCrawl = false;  // HeroMoverManager crawl mode (0x10bb120 on, 0x10baf90 off)

    // The transition a request of this frame asked for.
    struct Pending {
        State to = State::None;
        bool host = false;  // an exit the host took (jump, fall, swing jump, ground)
        wc::EnterData enter{};
        wc::IdleTransRequest idle{};
        wc::MoveRequest move{};
        Vec3 standPoint{};  // ToStand request +0x2c, entity space
        wc::ToWallRunRequest toWallRun{};
        wc::FromWallRunData fromWallRun{};
        wc::CornerData corner{};
        uint32_t entity = 0;
    } pend;

    // Messages: the driver's fields until it sends, then the shared state's until it has read them.
    std::unordered_map<uint32_t, std::vector<uint8_t>> outbox, inbox;
    double phaseMsgTime = -1e30;
    int16_t fade = 0;

    // Clip of the Clip* calls (a Probe or the current layer 0 instance).
    const ag::Instance* clip = nullptr;
    uint32_t clipHash = 0;
    bool clipProbe = false;
    std::unordered_map<uint32_t, const ag::Instance*> probes;  // AnimHandle

    // Surface rays of the last issue (handle = index + 1).
    struct Ray {
        bool hit;
        wc::RayHit r;
    };
    std::vector<Ray> rays;
    uint32_t frameNo = 0, issueFrame = 0;
    uint32_t rng = 0x2545f491;

    const WallCrawlFrame* f = nullptr;
    WallCrawlHost* h = nullptr;

    Core(const std::string& path, World& w, SwingAnim& a, HostWallHunter& hu, WallProbeWorld& p)
        : t(loadWallCrawlTuning(path)), world(w), anim(a), graph(a.heroGraph()), hunter(hu), pw(p) {
        mover.rates = {t->crawl.f08, t->crawl.f0c, t->crawl.f10 * 0.0174532924f};
        wc::SurfaceReset(surf);
    }

    msm2::state::TransitionManager& tm() { return *f->tm; }
    float timeInState() const { return float(f->now - enterTime); }

    // MoverStandard +0x70 / +0x74, the heights of the hero capsule's sphere centres (dev/wallcorner-1: 0.86 / 1.3,
    // 0.3 / 0.775 while HeroMoverManager is in crawl mode). STAND-IN in the Enter state: MSM2 has one sphere there
    // (+0x74 = +0x70 + 0.001) at a height that rises from -0.04 to 0.885 as the hero turns onto the face.
    struct MoverShape {
        float f70, f74;
    };
    MoverShape moverShape() const { return hmmCrawl ? MoverShape{0.3f, 0.775f} : MoverShape{0.86f, 1.3f}; }

    // WallCornerHunter's inputs; actor is the hero matrix as phase 0 copies it.
    WallCornerFrame cornerFrame(const Mat4& actor) const {
        const MoverShape m = moverShape();
        return {(macro & 0x4000) != 0, f->frame, actor, m.f70, m.f74, surfaceOn ? &surf : nullptr};
    }

    // ---- graph -------------------------------------------------------------------------------------------
    // 0x28cc1a0(graph, anim): the newest instance of the class on its layer.
    const ag::Instance* findAnim(uint32_t cls) const {
        auto it = graph.data().classes.find(cls);
        if (it == graph.data().classes.end()) return nullptr;
        const auto& l = graph.Layer(int(it->second.layer()));
        for (auto i = l.rbegin(); i != l.rend(); ++i)
            if ((*i)->cls->hash() == cls) return *i;
        return nullptr;
    }
    // First instance of layers 0 and 0x17 (0x28d2480 + 0x28b6720).
    const ag::Instance* controller() const {
        const ag::Instance* c = graph.Current(0);
        return c ? c : graph.Current(0x17);
    }
    bool selectClip(uint32_t hash) {
        if (!graph.data().classes.count(hash)) return false;
        clip = &graph.Probe(hash);
        clipHash = hash;
        clipProbe = true;
        return true;
    }
    // 0x28db050(clip, v, 0xddb2b88c): the probe again with the clip variable set.
    void clipVar(float v) {
        if (!clipProbe) unreachable("the clip variable on the current clip");
        graph.SetVar(kClipVar, v);
        clip = &graph.Probe(clipHash);
    }
    // 0x3257000: the first event of the payload type, its time; -1 without one.
    float eventTime(const ag::Instance& in, uint32_t ev) const {
        const auto e = graph.FirstEvent(in, ev);
        return e ? e->time : -1.0f;
    }
    // Root motion of the current layer 0 instance over this frame's time step (graph +0x538 record: rotation
    // +0x53c, translation +0x54c), hero space. STAND-IN past a loop wrap: the two pieces' translations are summed
    // and the rotation is the second piece's.
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
        const float t0 = c->prevPhase * c->duration, t1 = c->Time();
        if (t1 >= t0) return anim.rootMotion(*c, t0, t1);
        const ag::Graph::RootPose a = anim.rootMotion(*c, t0, c->duration), b = anim.rootMotion(*c, 0.0f, t1);
        return {b.q, a.t + b.t};
    }
    // Graph +0x5b0: root motion of the current clip from its start to now.
    wc::RootMotion clipSoFar() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return {0, {}, {0, 0, 0, 1}, {0, 0, 0}};
        return toRoot(anim.rootMotion(*c, 0.0f, c->Time()));
    }
    bool graphA8() { return graph.NearEnd(0.0f, 0); }
    // 0x28cc530: layer 0's root speed, the length of its clip's root translation over [0, duration - 1e-4] divided
    // by the duration; 0 without a clip or with a duration of at most 1e-4.
    float layerRootSpeed() const {
        const ag::Instance* c = graph.Current(0);
        if (!c || !(c->duration > 1e-4f)) return 0.0f;
        return msm2::Len(anim.rootMotion(*c, 0.0f, std::fmin(c->duration - 1e-4f, 1e6f)).t) / c->duration;
    }

    // ---- inputs ------------------------------------------------------------------------------------------
    wc::TransInput transInput() {
        const auto& m = tm();
        return {f->now,
                tmGet<double>(m, 0xac8),
                tmGet<double>(m, 0xad0),
                m.f7d4,
                tmGet<float>(m, 0x7d8),
                tmGet<float>(m, 0x7e0),
                uint32_t(m.f7c0),
                m.f7d0,
                m.f7ff,
                m.f802,
                tmGet<Vec3>(m, 0x6f0),
                m.facing,
                tmGet<Vec3>(m, 0x710)};
    }
    wc::MoveEnv env() {
        const auto& m = tm();
        wc::MoveEnv e{};
        e.moverUp = mover.up;
        e.mover2f8 = mover.up;
        e.moverRates = mover.rates;
        e.moverPos = mover.pos;
        e.moverNormal = mover.normal;
        e.moverStep = {0, 0, 0};
        e.moverPrev = mover.prev;
        e.moverDt = mover.dt;
        e.cfg = t->speed;
        e.tm7c0 = uint32_t(m.f7c0);
        e.altClip = t->altClip != 0;
        e.xform = pose;
        e.gameTimeScale = 1.0;  // the host has no MSM2 slow motion
        e.mode = t->steerMode;
        e.hasObj = true;
        e.hasTracker = true;
        e.animA0 = true;
        e.animA8 = graphA8();
        e.tracker50 = 0.0f;
        e.tm7c8 = tmGet<uint32_t>(m, 0x7c8);
        e.tm7ff = m.f7ff;
        e.mover460 = false;
        e.mover394 = {0, 0, 0};
        e.actorId = 0;
        e.hasXform = true;
        e.idleGate = false;
        return e;
    }
    // 0x348a940(device, kMoveX, kMoveY, window, &mag, &ang).
    void stickPolar(float window, float* mag, float* ang) const {
        const float x = f->input->axis(msm2::stick::kMoveX, window);
        const float y = f->input->axis(msm2::stick::kMoveY, window);
        *ang = msm2::Atan2(x, y);
        *mag = std::fmin(std::sqrt(std::fmax(y * y + x * x, 0.0f)), 1.0f);
    }
    bool pressed(uint32_t hash, float window) const { return f->input->pressed(hash, window); }
    void consume(uint32_t hash) { f->input->consume(hash, 0.0f, 0, false); }

    // ---- mover STAND-IN ----------------------------------------------------------------------------------
    void setRot(const Vec3& up, const Vec3& fwd) {
        const Vec3 s = msm2::Norm(cross(up, fwd));
        mover.rot = {{s, up, cross(s, up)}};
        mover.fwd = mover.rot.r[2];
    }
    void updatePose() {
        const Mat3& r = mover.rot;
        pose = {{{r.r[0].x, r.r[0].y, r.r[0].z, 0},
                 {r.r[1].x, r.r[1].y, r.r[1].z, 0},
                 {r.r[2].x, r.r[2].y, r.r[2].z, 0},
                 {mover.pos.x, mover.pos.y, mover.pos.z, 1}}};
    }
    void moverPose(const Vec3& disp, const Mat3& rot) {
        mover.pos = mover.pos + disp;
        mover.rot = rot;
        mover.fwd = rot.r[2];
        updatePose();
    }

    // ---- messages ----------------------------------------------------------------------------------------
    void field(uint32_t hash, const void* v, uint32_t size) {
        const auto* p = static_cast<const uint8_t*>(v);
        outbox[hash].assign(p, p + size);
    }
    bool read(uint32_t hash, void* dst, uint32_t size) const {
        auto it = inbox.find(hash);
        if (it == inbox.end()) return false;
        if (it->second.size() != size) unreachable("a message field read at another size");
        std::memcpy(dst, it->second.data(), size);
        return true;
    }

    // ---- requests ----------------------------------------------------------------------------------------
    bool request(State to, uint32_t ent) {
        if (pend.to != State::None || pend.host) unreachable("a second transition in one check");
        pend.to = to;
        pend.entity = ent;
        return true;
    }
    bool hostExit(bool taken) {
        if (!taken) return false;
        if (pend.to != State::None || pend.host) unreachable("a second transition in one check");
        pend.host = true;
        return true;
    }
};

// HeroTransitionManager calls of the transitions (0x1123360, 0x1123510, 0x1125ff0, 0x1126250).
struct TransW final : wc::TransCalls {
    Core& m;
    explicit TransW(Core& c) : m(c) {}
    bool ActorXform(Mat4* mm, Vec3* scale) override {
        *mm = m.pose;
        *scale = {1, 1, 1};
        return true;
    }
    bool PerchVelocity(Vec3*) override { return false; }  // no WallCrawlPerchToWallCrawlCustomIKTargets
    uint32_t EntityHandle(uint32_t e) override { return e; }
    uint32_t CrawlEntity() override { return m.entity; }
    bool EntityMatrix(uint32_t h, Mat4*) override {
        noEntity(h);
        return false;
    }
    uint32_t ResolveHandle(uint32_t h) override { return h; }
    bool Tracker(float* f50) override {
        *f50 = 0.0f;  // STAND-IN: WallCrawlTracker +0x50
        return true;
    }
    Vec3 PlatformUp() override { return {0, 1, 0}; }
    Vec3 MoverUp() override { return m.mover.up; }
    Vec3 Mover2f8() override { return m.mover.up; }
    bool CameraRow2(Vec3* r2) override {
        *r2 = row(m.f->camera, 2);
        return true;
    }
    Vec3 Stick(const Vec3& up) override {
        const msm2::stick::Args a{true, 0.02f, 0.0f, &up, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        return m.f->input->stickWorld(a, nullptr, nullptr, *m.f->inputHost);
    }
    Vec3 CameraSteer(const Mat3& frame, float ang) override {
        return wc::CameraSteer(m.f->camera, frame, ang, m.t->steerMode);
    }
    bool TrackerReady() override { return false; }  // 0xf310a0 false 20/20 (dev/wallcrawl-4)
    bool TrackerSteer(const Vec3&, Vec3*, float*, const Vec3&, float*) override { unreachable("TrackerSteer 0xf31190"); }
    Mat4 ActorMatrix() override { return m.pose; }
    bool Pressed(uint32_t hash, float window) override { return m.pressed(hash, window); }
    void Consume(uint32_t hash) override { m.consume(hash); }
    bool SsmE38() override { return false; }
    bool BodyProc(float* f160) override {
        *f160 = 0.0f;  // STAND-IN: MoveProcessorBodyWallCrawl +0x160
        return true;
    }
    bool GroundProc() override { return true; }
    float MoverF6dc() override { return m.mover.f6dc; }
    Vec3 MoverNormal() override { return m.mover.normal; }
    bool NoCrawlVolume(const Vec3&, const Vec3&) override { return false; }  // no MSM2 volumes in Los Santos
    float HeroGravity() override { return m.h->heroGravity(); }
    bool SwingJump(float gravity) override { return m.hostExit(m.h->swingJump(gravity)); }
    bool PerchNormal(Vec3*) override { return false; }
    Vec3 EntityPoint(uint32_t h, const Vec3& p) override {
        noEntity(h);
        return p;
    }
    Vec3 EntityDir(uint32_t h, const Vec3& d) override {
        noEntity(h);
        return d;
    }
    const wc::CornerRecord& Corner(uint32_t id) override { return m.corner.record(int(id), m.f->frame); }
    Vec3 CornerUp() override { return m.corner.state().prevUp; }
    float CornerMaxDeg() override { return m.corner.maxAngleDeg(); }
    bool Tm568() override { return false; }                       // no MSM2 rails in Los Santos
    bool CornerVolume(const Vec3&) override { return false; }     // no MSM2 volumes in Los Santos
    bool PromptBusy() override { return false; }                  // no interaction prompts on the host
    uint32_t EdgeEntity(uint32_t e, bool* moving) override {
        noEntity(e);
        *moving = false;
        return 0;
    }
    Vec3 MovingPoint(const Vec3&) override { unreachable("a moving platform"); }
    Vec3 MovingDir(const Vec3&, const Vec3&) override { unreachable("a moving platform"); }
    bool RequestCorner(const wc::CornerData& q) override {
        m.pend.corner = q;
        return m.request(State::Corner, q.entity);
    }
    bool RequestIdle(const wc::IdleTransRequest& q) override {
        m.pend.idle = q;
        return m.request(State::Idle, q.entity);
    }
    bool RequestMove(const wc::MoveRequest& q) override {
        m.pend.move = q;
        return m.request(State::Move, q.b.entity);
    }
    bool RequestToJump(uint32_t e) override { return m.request(State::ToJump, e); }
    bool RequestToFall(uint32_t e) override { return m.request(State::ToFall, e); }
    bool RequestToStand(uint32_t e, const Vec3& point) override {
        m.pend.standPoint = point;
        return m.request(State::ToStand, e);
    }
    bool RequestEnter(const wc::CrawlEnterRequest&) override { unreachable("a crawl entry from the crawl"); }
    bool NoCrawlVolumeAt(const Vec3&) override { return false; }
    bool ShaftLane(const Vec3&) override { return false; }  // no WallRunShaftLane volumes in Los Santos
    bool HandleMatrix(uint32_t h, Mat4*) override {
        noEntity(h);
        return false;
    }
    bool RequestFromWallRun(const wc::FromWallRunData& q) override {
        m.pend.fromWallRun = q;
        return m.request(State::FromWallRun, q.entity);
    }
};

// The air entry 0x112bed0.
struct EntryW final : wc::CrawlEntryCalls {
    Core& m;
    explicit EntryW(Core& c) : m(c) {}
    const wc::CrawlAirConfig& AirConfig() override { return m.t->air; }
    bool HunterSurface(Vec3* point, Vec3* normal, uint32_t* entity) override {
        msm2::wallprobe::AttachHit hit{};
        if (!m.hunter.crawlSurface(row(m.pose, 1), uint8_t(m.f->inputHost->moverMode()), true, 2.0f, &hit, m.pw))
            return false;
        if (hit.entity) return false;  // STAND-IN: no crawling on vehicles (their transforms are not followed)
        *point = hit.point;
        *normal = hit.normal;
        *entity = 0;
        return true;
    }
    void SetAf4() override { tmSet<uint8_t>(m.tm(), 0xaf4, 1); }
    Vec3 Mover88() override { return row(m.pose, 1); }  // STAND-IN: mover vf+0x88 as the hero's up
    bool NoCrawlVolume(const Vec3&, const Vec3&) override { return false; }
    bool HasState() override { return true; }
    bool StateIsA(uint32_t) override { return false; }  // the host's air states are none of the special ones
    bool Tm538() override { unreachable("the wall tunnel entry"); }
    bool Tm530() override { unreachable("the wall tunnel entry"); }
    bool HasPerchObj() override { unreachable("the perch entry"); }
    bool ActorRow2(Vec3*, float*) override { unreachable("the perch entry"); }
    float PerchObjSpeed() override { unreachable("the perch entry"); }
    bool Pressed(uint32_t hash) override { return m.pressed(hash, 0.2f); }
    void Consume(uint32_t hash) override { m.consume(hash); }
    float MoverF6dc() override { return m.mover.f6dc; }
    Vec3 EntityPoint(uint32_t e, const Vec3& p) override {
        noEntity(e);
        return p;
    }
    Vec3 EntityDir(uint32_t e, const Vec3& d) override {
        noEntity(e);
        return d;
    }
    bool Cylinder(const Vec3&, Vec3*, Vec3*) override { return false; }  // no crawl cylinders in Los Santos
    bool RequestEnter(const wc::CrawlEnterRequest& q) override {
        if (q.cylinder) unreachable("a crawl cylinder");
        m.pend.enter = {q.point, q.normal, q.entity, 0, q.up, q.f58, q.u5c, q.type, q.jump, q.zip, 0, q.perch,
                        q.perchVel};
        return m.request(State::Enter, q.entity);
    }
};

// HeroStateWallCrawlEnter and its driver.
struct EnterW final : wc::EnterWorld {
    Core& m;
    TransW& tr;
    EnterW(Core& c, TransW& t) : m(c), tr(t) {}
    void SharedBaseOnEnter() override {}
    void SharedBaseOnExit() override {}
    uint32_t HandleCopy(uint32_t h) override { return h; }
    Mat4 ActorTransform() override { return m.pose; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    Mat4 EntityMatrix(uint32_t h) override {
        noEntity(h);
        return kI4;
    }
    Mat4 EntityLocal(uint32_t h, const Mat4& mm) override {
        noEntity(h);
        return mm;
    }
    Vec3 EntityPoint(uint32_t h, const Vec3& p) override {
        noEntity(h);
        return p;
    }
    Vec3 EntityDir(uint32_t h, const Vec3& d) override {
        noEntity(h);
        return d;
    }
    Vec3 WorldPoint(uint32_t h, const Vec3& p) override {
        noEntity(h);
        return p;
    }
    Vec3 WorldDir(uint32_t h, const Vec3& d) override {
        noEntity(h);
        return d;
    }
    void MoverFlags(bool set) override {
        if (set) {
            m.mover.f77c |= 0xa0;
            m.mover.f154 |= 5;
        } else {
            m.mover.f77c &= ~0xa0u;
            m.mover.f154 &= ~5u;
        }
    }
    const wc::ClipPhase* CurrentClipPhase() override { return nullptr; }  // STAND-IN: instance +0x3d0
    bool SelectCurrentClip() override {
        m.clip = m.graph.Current(0);
        m.clipProbe = false;
        return m.clip != nullptr;
    }
    bool SelectClip(uint32_t hash) override { return m.selectClip(hash); }
    void ClipVar(float v) override { m.clipVar(v); }
    float ClipEvent(uint32_t ev) override { return m.eventTime(*m.clip, ev); }
    float ClipLength() override { return m.clip->duration; }
    wc::RootMotion ClipRootMotion(float t0, float t1) override { return toRoot(m.anim.rootMotion(*m.clip, t0, t1)); }
    wc::RootMotion CurrentRootMotion(float t1) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unreachable("root motion without a current clip");
        return toRoot(m.anim.rootMotion(*c, 0.0f, t1));
    }
    void ClipRelease() override { m.clip = nullptr; }
    bool HasGraph() override { return true; }
    float AnimTime() override { return m.graph.LayerTime(0); }
    float TimeInState() override { return m.timeInState(); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void GraphRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
    void GraphFlag(uint32_t hash) override { m.graph.SetVarInt(hash, 0); }
    void GraphRate(float r) override { m.graph.SetRate(r, 0); }
    void InputMode(bool on) override { m.h->lock(on); }
    void PostEnter() override {}
    void Hero1a0(bool) override {}
    void HeroFacing(const Vec3& r2) override { m.mover.facing = r2; }
    void SetPlatform(uint32_t) override {}
    void PerchVelocity(const Vec3&) override {}
    void PerchRelease() override {}
    void MoverUp(const Vec3& up) override { m.mover.up = up; }
    void MoverModes(int32_t, int32_t) override {}
    void MoverF104(const Vec3&) override {}
    void HeroMove(const Vec3&) override {}  // STAND-IN: HeroMoverManager
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.moverPose(disp, rot); }
    void MoverFacing(const Vec3& r2) override { m.mover.facing = r2; }
    bool HasMover() override { return true; }
    void Hunter2e8() override {}
    void State119e140() override {}
    bool HasNext() override { return m.nextShared != 0; }
    bool NextKeepsCrawl() override {
        return m.nextShared == kIdle || m.nextShared == kMove || m.nextShared == kEnter;
    }
    void ActorReset() override;
    void HeroTimeScale() override {}
    void DriverOnEnter() override {}
    void DriverOnExit() override {}
    uint32_t ResolveHandle(uint32_t h) override { return h; }
    void Look2f8(const Mat3&) override {}
    void Look2f8Off() override {}
    void Hero140(const Vec3&) override {}
    void Hero140Off() override {}
    void Tm113df90() override {}
    bool GraphA0() override { return true; }
    bool GraphA8() override { return m.graphA8(); }
    bool CylinderValid() override { return false; }
    bool Tm550(uint32_t) override { unreachable("the crawl cylinder transition"); }
    bool Tm538(bool a) override { return wc::TransitionMove(m.transInput(), a, tr); }
    bool Tm4c8() override { return false; }
    bool Tm1138800() override { return (m.tm().f7ff >> 6) & 1; }
    bool Tm7a0(const Vec3&) override { return false; }
    bool Tm5a0(bool zip) override { return wc::TransitionToFall(m.transInput(), zip, false, false, tr); }
    bool Tm598(bool jump) override { return wc::TransitionToJump(m.transInput(), jump, false, tr); }
    bool Tm570() override { return false; }
    bool Tm540(uint32_t) override { unreachable("the crawl cylinder transition"); }
    bool Tm530(float f58, uint32_t ent) override {
        return wc::TransitionIdle(m.transInput(), f58, ent, nullptr, 0, false, false, tr);
    }
    bool Pressed(uint32_t hash) override { return m.pressed(hash, 0.2f); }
    void CameraEnter(const Vec3&, const Vec3&, float) override {}
    void CameraCylinder() override {}
    void CameraExit(bool) override {}
    void LookUp() override {}
    void Cam120() override {}
    bool NextIsCrawl() override {
        return m.nextLocal == kIdleLocal || m.nextLocal == kMoveLocal || m.nextLocal == kEnterLocal;
    }
    void CrawlExit() override {}  // 0x13dc5a0: camera exit, look reset, tracker release (host no-ops)
    struct SharedW* sw = nullptr;
};

// HeroStateWallCrawlBase / Move / Idle shared states.
struct SharedW final : wc::SharedWorld {
    Core& m;
    explicit SharedW(Core& c) : m(c) {}
    void InitProcessor() override {}
    bool CacheB8() override { return true; }
    bool CacheB8Bit() override { return (m.tm().f7ff >> 6) & 1; }
    bool ZBiasDisabled() override { return false; }
    void ZBias(int16_t) override {}
    void MacroFlag(uint32_t f) override { m.macro |= f; }
    void HmmMode(bool crawl) override { m.hmmCrawl = crawl; }
    void HmmMover624(int32_t) override {}
    void LodLimit(bool) override {}
    void StateOnEnter() override {}
    void StateOnExit() override {}
    uint32_t HandleCopy(uint32_t h) override { return h; }
    Mat4 EntityMatrix(uint32_t h) override {
        noEntity(h);
        return kI4;
    }
    void Platform(uint32_t, bool) override {}
    void EnsureTracker() override {}
    bool NextIsA(uint64_t cls) override { return isA(m.nextShared, cls); }
    void PointerCacheClear4000() override { m.macro &= ~0x4000u; }
    bool HasHmm() override { return true; }
    bool PrevWasPerch() override { return false; }
    Mat4 ActorTransform() override { return m.pose; }
    void HmmVelocity(const Vec3& v) override { m.exitVel = v; }
    void HmmF38(float) override {}
    void ExitEvent() override {}
    void HmmMoverUp(const Vec3& up) override { m.mover.up = up; }
    void CameraBlend() override {}
    void MoverReset() override {}
    bool IkGlobal() override { return false; }
    void IkChain(uint32_t, bool) override {}
    void IkManager(uint32_t) override {}
    void Cache310(uint32_t) override {}
    void AddCustomIk() override {}
    void CustomIkOff() override {}
    void CustomIkSnap() override {}
    wc::CrawlConfig Config() override { return m.t->crawl; }
    void MoverF5c8(float a, float b, float c) override { m.mover.rates = {a, b, c}; }
    void CrawlTags() override {}
    bool Layer0(uint32_t* a, bool* flag4) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return false;
        *a = c->cls->hash();
        *flag4 = (c->flags & 4) != 0;
        return true;
    }
    uint32_t Layer0Var(uint32_t hash) override { return uint32_t(m.graph.VarInt(hash)); }
    bool AltIdle() override { return m.t->altClip != 0; }
    bool GraphHasAnim(uint32_t a) override { return m.findAnim(a) != nullptr; }
    void SurfaceProbe(bool on) override {
        m.surfaceOn = on;
        m.probe.on = on;
    }
    bool TuneMoverCheck() override { return false; }  // STAND-IN: the mover tuning constants are not modelled
    void TuneMover() override { unreachable("the mover tuning"); }
    void UntuneMover() override { unreachable("the mover tuning"); }
    void MessageBase() override {}
    bool MessageField(uint32_t hash, void* dst, uint32_t size) override { return m.read(hash, dst, size); }
    uint32_t GraphVarU(uint32_t hash) override { return m.graph.Tag(hash); }
    // The snapshot holds the enum's first 32 entries; the only caller compares the index with a speed mode below 32,
    // so a value past them (or outside the enum) gives the same answer as -1. Move's shared OnEnter asks for mode -1
    // (0x13e9d90 before the driver's first message) whenever the tag holds an enum value: the word before the array.
    int32_t SpeedIndex(uint32_t v) override {
        for (int32_t i = 0, n = std::min(m.t->speedCount, 32); i < n; i++)
            if (m.t->speedEnum[i] == v) return i;
        return -1;
    }
    uint32_t SpeedValue(int32_t i) override {
        if (i == -1) return m.t->speedBefore;
        if (i < 0 || i >= std::min(m.t->speedCount, 32)) unreachable("a speed mode outside the snapshot");
        return m.t->speedEnum[i];
    }
    void Layer0Restart(uint32_t) override {}  // STAND-IN: per-instance tag pins (0x28daca0) are not in the graph port
    void Layer0Reset(uint32_t hash) override {
        if (m.graph.LayerInstance(0)) m.graph.SetInstanceFlag(hash);
    }
    void GraphVarInt(uint32_t hash, uint32_t v) override { m.graph.SetTag(hash, v); }
    void GraphVarHash(uint32_t hash, uint32_t v) override { m.graph.SetVarInt(hash, int32_t(v)); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void RequestRestart(uint32_t a, uint32_t) override { m.graph.Request(a, -1.0f); }  // tag pin: as Layer0Restart
    Vec3 MoverVelocity() override { return m.mover.vel; }
    Vec3 MoverFwd() override { return m.mover.fwd; }
    float Dt() override { return m.f->dt; }
    void AnimRate(float r) override { m.graph.SetRate(r, 0); }
    float LayerRootSpeed() override { return m.layerRootSpeed(); }
    bool ControllerClip(uint32_t* a, Vec3* f3d0) override {
        const ag::Instance* c = m.controller();
        if (!c) return false;
        *a = c->cls->hash();
        *f3d0 = {0, 0, 0};  // STAND-IN: instance +0x3d0
        return true;
    }
    void ControllerParam(uint32_t, float*) override {}  // STAND-IN: instance parameters 0x28d8c00 (absent)
    bool GraphRequest(uint32_t a, float blend) override {
        return m.graph.ByHandle(m.graph.Request(a, blend)) != nullptr;
    }
    bool AddConstraint(uint32_t*) override { return false; }  // no MoverConstraintPosition
    void MoverConstraint(uint32_t) override {}
    void ReleaseHandle(uint32_t* h) override { *h = 0; }
    void CustomIkHold(bool) override {}
    void TraversalTrackerClear() override {}
    bool AimBone(Vec3*) override { return false; }  // STAND-IN: no skeleton
    bool GraphAnimTime(uint32_t a, float* phase, float* len) override {
        const ag::Instance* c = m.findAnim(a);
        if (!c) return false;
        *phase = c->phase;
        *len = c->duration;
        return true;
    }
    bool GraphA0Bit() override { return true; }
    bool GraphA8Bit() override { return m.graphA8(); }
    void MoverPose(const Mat4& mm) override {
        m.mover.pos = row(mm, 3);
        m.mover.rot = {{row(mm, 0), row(mm, 1), row(mm, 2)}};
        m.mover.fwd = row(mm, 2);
        m.updatePose();
    }
    Vec3 MoverUp() override { return m.mover.up; }
    void SetMoverUp(const Vec3& v) override { m.mover.up = v; }
    void HmmFacing(const Vec3& fw) override { m.mover.facing = fw; }
    void MoverMove(const Vec3& v, const Vec3& fw) override {
        m.mover.disp = v;
        m.mover.facing = fw;
    }
    Vec3 GraphRoot() override { return m.frameRoot().t; }
    bool ActorScaled(Mat4* mm, Vec3* scale) override {
        *mm = m.pose;
        *scale = {1, 1, 1};
        return true;
    }
    Vec3 Mover2f8() override { return m.mover.up; }
    bool TrackerQuery(Vec3*, Vec3*, Vec3*, Vec3*, const Vec3&) override { return false; }  // 0xf31e30 false 79/79
    Vec3 ActorPosition() override { return m.mover.pos; }
};

void EnterW::ActorReset() { wc::LeaveCrawl({false, 0, 0}, *sw); }

// The graph side of the facing request 0x28c8f30: the layer 0 instance, its clip root tracks and the hero pose.
struct FacingW final : msm2::anim::FacingWorld {
    Core& m;
    msm2::anim::ClipClock clock{};
    explicit FacingW(Core& c) : m(c) {}
    Mat4 ActorMatrix() override { return m.pose; }
    Mat4 ActorTransform() override { return m.pose; }
    float Dt() override { return m.f->dt; }
    const msm2::anim::ClipClock* Clip() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return nullptr;
        clock = {c->prevPhase, c->phase, c->duration};
        return &clock;
    }
    bool RootHold() override { return false; }  // STAND-IN: graph +0x48 bit 1 is not in the graph port
    Quat ClipRoot(float t0, float t1) override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? m.anim.rootMotion(*c, t0, t1).q : Quat{0, 0, 0, 1};
    }
    Quat RootToEnd() override { unreachable("0x28ccbe0 without the graph +0x48 hold"); }
    Quat FrameRoot() override { return m.frameRoot().q; }
};

// HeroStateWallCrawlIdleLocal / MoveLocal (and the BaseLocal code they share).
struct MoveW final : wc::MoveWorld {
    Core& m;
    TransW& tr;
    FacingW facingW{m};
    MoveW(Core& c, TransW& t) : m(c), tr(t) {}
    // BaseWorld
    void StateCallback(float) override {}
    bool WallMatrix(Mat4*) override { return false; }
    float TimeSinceMessage() override { return float(m.f->now - m.phaseMsgTime); }
    float TimeInState() override { return m.timeInState(); }
    void MessageField(uint32_t hash, const void* v, uint32_t size) override { m.field(hash, v, size); }
    void SendPhaseMessage() override {
        m.outbox.clear();  // the look message: no host reader
        m.phaseMsgTime = m.f->now;
    }
    void SetLook(const Vec3&) override {}
    Mat4 ViewXform() override { return m.f->camera; }
    Mat4 Bone(uint32_t) override { return m.pose; }  // STAND-IN: no skeleton, every bone at the hero origin
    int16_t Fade() override { return m.fade; }
    void SetFade(int16_t v) override { m.fade = v; }
    void SetFacing(const Vec3& v) override { m.mover.facing = v; }
    Vec3 MoverUp() override { return m.mover.up; }
    Vec3 Facing() override { return m.mover.fwd; }
    bool StickPolar(float* mag, float* ang) override {
        m.stickPolar(0.02f, mag, ang);
        return true;
    }
    void DriverActivate() override {}
    void ActivateFlags(bool) override {}
    void DriverOnEnter() override {}
    uint32_t EnterHandle() override { return m.entity; }
    void StateOnExit() override {}
    bool NextIsA(uint32_t cls) override { return isA(m.nextLocal, cls); }
    void CameraExit() override {}
    void ResetLook() override {}
    void TrackerRelease() override {}
    // MoveWorld
    Vec3 PlatformUp() override { return {0, 1, 0}; }
    Vec3 Stick(const msm2::stick::Args& a, float* mag, float* ang) override {
        return m.f->input->stickWorld(a, mag, ang, *m.f->inputHost);
    }
    // 0x144e4f0(actor, 1, ang, 1, &up, 1): StickDirection of CameraBasis(camera, up, realign) at the snapped angle.
    Vec3 StickAt(float ang, const Vec3& up) override {
        const Mat3 b = msm2::stick::CameraBasis(m.f->inputHost->camera(), up, true);
        return msm2::stick::StickDirection(b, up, msm2::stick::SnapAngle(ang, 1.05f, 4, 0.0f));
    }
    // Driver +0x118 is the HeroCameraManager: its matrix is the host camera; its mode and target requests are for
    // MSM2's camera, which the host does not run (STAND-IN no-ops). Its vf+0xb0 0x1059910 returned 0 in 47/47
    // recorded calls (dev/wallcrawl-3..5).
    float ObjHold() override { return 0.0f; }
    Mat4 ObjXform() override { return m.f->camera; }
    float AnimTime() override { return m.graph.LayerTime(0); }
    void RequestFacing(Vec3* facing, const msm2::wallrun::FacingRequest& r) override {
        msm2::anim::RequestFacing(r, facing, facingW);
    }
    bool TrackerReady() override { return false; }  // 0xf310a0 false 20/20 (dev/wallcrawl-4)
    void TrackerSteer(Vec3*, float*, float, const Vec3&, float) override {}  // 0xf31670 unchanged 5537/5537
    Mat4 CameraXform() override { return m.f->camera; }
    uint32_t Random() override {  // STAND-IN: 0x307ec20, here a xorshift32
        m.rng ^= m.rng << 13;
        m.rng ^= m.rng >> 17;
        m.rng ^= m.rng << 5;
        return m.rng;
    }
    bool AnimLayer(uint32_t hash) override { return m.findAnim(hash) != nullptr; }
    bool PhaseClip(uint32_t* hash, Vec3* f3d0) override {
        const ag::Instance* c = m.controller();
        if (!c) return false;
        *hash = c->cls->hash();
        *f3d0 = {0, 0, 0};  // STAND-IN: instance +0x3d0
        return true;
    }
    void ClipParam(uint32_t, float*) override {}  // STAND-IN: instance parameters 0x28d8c00 (absent)
    bool Layer0(float* phase, float* len) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return false;
        *phase = c->phase;
        *len = c->duration;
        return true;
    }
    void Root(float t0, float t1, Quat* q, Vec3* tr2) override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unreachable("root motion without a layer 0 instance");
        const ag::Graph::RootPose p = m.anim.rootMotion(*c, t0, t1);
        *q = p.q;
        *tr2 = p.t;
    }
    Vec3 ObjPos() override { return row(m.f->camera, 3); }
    void ObjMode(uint32_t) override {}
    void ObjTarget(const Vec3&) override {}
    uint32_t FaceMode() override { return uint32_t(m.f->inputHost->moverMode()); }
    bool TmBit802_6() override { return (m.tm().f802 >> 6) & 1; }
    Vec3 RootMotion() override { return m.frameRoot().t; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    bool TrackerQuery(Vec3*, Vec3*, Vec3*, Vec3*, const Vec3&) override { return false; }  // 0xf31e30 false 79/79
    void SendMessage() override {
        m.inbox = std::move(m.outbox);
        m.outbox.clear();
    }
    bool AnimNearEnd() override { return m.graph.NearEnd(0.05f, 0); }
    const uint8_t* Contacts(int32_t*) override { return nullptr; }  // STAND-IN: no contact component
    bool ActorQuery(uint32_t) override { return false; }
    bool Tm1138880() override { unreachable("TM 0x1138880"); }
    void PostEvent(uint32_t) override {}
    bool Tm68(bool, uint32_t) override { return m.hostExit(m.h->ground()); }
    bool TmJump() override { return false; }
    bool Tm250() override { return false; }
    bool Tm260() override { return false; }
    bool Tm280() override { return false; }
    bool TmGroundJump() override { return false; }
    bool TmWebZip() override { return false; }
    bool Tm450() override { return false; }
    bool Tm4c8() override { return false; }
    bool Tm530(bool a) override {
        return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0x942cec71, a, false, tr);
    }
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm560(const Vec3& dir) override { return wc::TransitionCorner(m.transInput(), dir, tr); }
    bool Tm570(float) override { return false; }
    bool Tm598() override { return wc::TransitionToJump(m.transInput(), false, false, tr); }
    bool Tm5a0(bool a, bool b) override { return wc::TransitionToFall(m.transInput(), a, b, false, tr); }
    bool Tm5a8(const Vec3& dir) override { return wc::TransitionToStand(m.transInput(), dir, tr); }
    bool TmWallRun(const Vec3& dir) override {
        wc::ToWallRunRequest q{};
        q.size = 0x50;
        q.up = {0, 1, 0};
        if (!m.h->wallRunFromCrawl(dir, m.corner.hunter(), &q)) return false;
        m.pend.toWallRun = q;
        return m.request(State::ToWallRun, uint32_t(q.wall_ref));
    }
    bool Tm6c0() override { return false; }
    bool Tm728() override { return false; }
    bool Tm7a0(const Vec3&) override { return false; }
    bool Tm113bab0(uint32_t) override { return false; }
    bool TargetTransition() override { return false; }
    bool EdgeRecord(Vec3* p, Vec3* n, bool* flip) override {
        const wc::CornerRecord& r = m.corner.record(0, m.f->frame);
        if (!r.valid) return false;
        *p = r.point, *n = r.normal, *flip = r.sameSide;
        return true;
    }
    uint32_t AnimHandle(uint32_t hash) override {
        const ag::Instance& in = m.graph.Probe(hash);
        m.probes[in.handle] = &in;
        return in.handle;
    }
    uint32_t Layer0Handle() override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? c->handle : 0;
    }
    const void* Entity(uint32_t h) override {
        auto it = m.probes.find(h);
        if (it != m.probes.end()) return it->second;
        return m.graph.ByHandle(h);
    }
    uint8_t EntityFlags(const void* ent) override { return uint8_t(static_cast<const ag::Instance*>(ent)->flags); }
    float EntityLength(const void* ent) override { return static_cast<const ag::Instance*>(ent)->duration; }
    float EntityRange(const void* ent, uint32_t hash) override {
        return m.eventTime(*static_cast<const ag::Instance*>(ent), hash);
    }
    void AnimActivate(uint32_t) override {}
    void ActionMessage(int32_t) override {}
    bool TrackerReset() override { return true; }
    void ObjSetup(bool) override {}
    void TrackerStop() override {}
    void GraphHold(bool) override {}
    void GraphUpdate() override {}
    void AimUpdate() override {}
    float AimYaw() override { return 0.0f; }    // STAND-IN: AimAngleGeneratorLocal
    float AimPitch() override { return 0.0f; }  // STAND-IN: AimAngleGeneratorLocal
    int32_t ActionBusy() override { return 0; }
    bool Tm70() override { return m.hostExit(m.h->ground()); }
    bool Tm660() override { return false; }
};

// MoveProcessorGroundWallCrawl's surface probes over World::ray.
struct SurfaceW final : wc::SurfaceWorld {
    Core& m;
    explicit SurfaceW(Core& c) : m(c) {}
    bool MoverActive() override { return m.surfaceOn; }
    uint32_t MoverFlags() override { return m.mover.f154; }
    Vec3 MoverPos() override { return m.mover.pos; }
    Vec3 MoverUp() override { return m.mover.up; }
    Vec3 MoverNormal() override { return m.mover.normal; }
    void SetMoverNormal(const Vec3& n) override { m.mover.normal = n; }
    void RayBegin() override {}
    uint32_t Ray(const Vec3& from, const Vec3& to) override {
        RayHit hit{};
        Core::Ray r{m.world.ray(from, to, hit), {}};
        if (r.hit) r.r = {hit.pos, hit.normal, hit.entity ? kVehicleHitFlags : kMapHitFlags};
        m.rays.push_back(r);
        return uint32_t(m.rays.size());
    }
    void RayEnd() override {}
    const wc::RayHit* Result(uint32_t handle) override {
        if (m.issueFrame + 1 != m.frameNo || handle == 0 || handle > m.rays.size()) return nullptr;
        const Core::Ray& r = m.rays[handle - 1];
        return r.hit ? &r.r : nullptr;
    }
    Vec3 MoverForward() override { return m.mover.fwd; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    float MaxAngleDeg() override { return m.corner.maxAngleDeg(); }
    const void* Cylinder(uint32_t h) override {
        noEntity(h);
        return nullptr;
    }
    Vec3 CurveClosest(const void*, const Vec3&, float*) override { unreachable("a crawl cylinder"); }
    float CurveAdvance(const void*, float, float) override { unreachable("a crawl cylinder"); }
    Vec3 CurvePoint(const void*, float) override { unreachable("a crawl cylinder"); }
    Mat4 CurveMatrix(const void*) override { unreachable("a crawl cylinder"); }
};

// WallCrawlSurfaceProbe's engine side: the hunter's records, the hero pose and the hero graph.
struct SurfaceProbeW final : wc::SurfaceProbeWorld {
    Core& m;
    explicit SurfaceProbeW(Core& c) : m(c) {}
    const msm2::wallcorner::Record& Record(int i) override { return m.corner.record(i, m.f->frame); }
    Vec3 HunterUp() override { return m.corner.state().prevUp; }
    const Mat4* ActorTransform() override { return &m.pose; }
    void SetBend(float v) override { m.graph.SetVar(0xa1eeb2b6, v); }
};

// The engine side ToJump and ToFall share.
template <class Base>
struct ExitW : Base {
    Core& m;
    explicit ExitW(Core& c) : m(c) {}
    void SharedBaseOnEnter() override {}
    void SharedBaseOnExit() override {}
    uint32_t HandleCopy(uint32_t h) override { return h; }
    Mat4 ActorTransform() override { return m.pose; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    bool PrevIsPerch() override { return false; }
    Mat4 EntityMatrix(uint32_t h) override {
        noEntity(h);
        return kI4;
    }
    void MoverJumpFlags() override { m.mover.f77c |= 0xa0; }
    void SetPlatform(uint32_t) override {}
    bool SelectClip(uint32_t hash) override { return m.selectClip(hash); }
    void ClipVar(float v) override { m.clipVar(v); }
    wc::RootMotion ClipRootMotion() override { return toRoot(m.anim.rootMotion(*m.clip, 0.0f, m.clip->duration)); }
    float ClipEvent(uint32_t ev) override { return m.eventTime(*m.clip, ev); }
    void ClipRelease() override { m.clip = nullptr; }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void GraphRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
    float AnimTime() override { return m.graph.LayerTime(0); }
    float AnimLength() override { return m.graph.LayerDuration(0); }
    wc::RootMotion GraphRootMotion() override { return m.clipSoFar(); }
    bool GraphA0() override { return true; }
    bool GraphA8() override { return m.graphA8(); }
    void Hero10ba850() override {}
    void HeroVelocity(const Vec3& v) override { m.exitVel = v; }
    void HeroSpeed(float) override {}
    bool HasHero() override { return true; }
    void MoverUp(const Vec3& up) override { m.mover.up = up; }
    void MoverModes(int32_t, int32_t) override {}
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.moverPose(disp, rot); }
    void MoverRelease() override {
        m.mover.f77c &= ~0xa0u;
        m.mover.f154 &= ~1u;
        m.mover.up = {0, 1, 0};
    }
    void DriverOnEnter() override {}
    void DriverOnExit() override {}
    Vec3 CamOffset() override { return {0, 0, 0}; }
    Mat4 CamMatrix() override { return m.f->camera; }
    void CameraExit() override {}
};

struct ToJumpW final : ExitW<wc::ToJumpWorld> {
    using ExitW::ExitW;
    void CameraEnter(const Vec3&) override {}
    bool Tm2d0(const Vec3& up) override { return m.hostExit(m.h->jump(up, m.exitVel)); }
};

struct ToStandW final : ExitW<wc::ToStandWorld> {
    using ExitW::ExitW;
    uint32_t GraphId() override { return 1; }
    uint32_t MoverId() override { return 2; }
    void MoverHold() override { m.mover.f154 |= 1; }
    void MoverPlatform(uint32_t h) override { noEntity(h); }
    bool RequestClip(uint32_t anim) override {
        m.clip = m.graph.ByHandle(m.graph.Request(anim, -1.0f));
        m.clipProbe = false;
        return m.clip != nullptr;
    }
    float ClipLength() override { return m.clip->duration; }
    bool GraphHasAnim(uint32_t anim) override { return m.findAnim(anim) != nullptr; }
    bool TmMove() override { return m.hostExit(m.h->ground()); }
    bool TmIdle() override { return m.hostExit(m.h->ground()); }
};

struct ToFallW final : ExitW<wc::ToFallWorld> {
    using ExitW::ExitW;
    void CameraEnter(const Vec3&) override {}
    bool FloorProbe(const Vec3& from, const Vec3& to, float* y) override {
        RayHit hit{};
        if (!m.world.ray(from, to, hit)) return false;
        *y = hit.pos.y;
        return true;
    }
    Vec3 HeroVfB0(float) override { return m.mover.vel; }  // STAND-IN: hero vf+0xb0 as the last frame's velocity
    bool TransitionFall(const Vec3& vel, const msm2::state::FallRequest& r) override {
        return m.hostExit(m.h->fall(vel, &r));
    }
};

// HeroStateWallCrawlToWallRun's engine side, both halves. Its states are wall run states: the crawl's mover
// STAND-IN moves the hero, the wall run side (probe, tracker, config, the exits) is the host's.
struct ToWallRunW final : wc::ToWallRunCalls {
    Core& m;
    msm2::wallrun::WallRunReentryTm reentry{};
    explicit ToWallRunW(Core& c) : m(c) {}
    // ---- wall run base
    uint32_t ResolveHandle(uint64_t ref) override { return uint32_t(ref); }
    bool WallTransform(uint32_t h, Mat4*, Vec3*) override {
        noEntity(h);
        return false;
    }
    void MoverWallAttach(uint32_t h) override { noEntity(h); }
    void MoverFlagsSet() override {}  // STAND-IN: no MSM2 mover attach or flags on the host
    void ExitA8() override {}
    void MoverWallDetach() override {}
    void MoverFlagsClear() override {}
    float TimeInState() override { return m.timeInState(); }
    bool CacheActionHeld(uint32_t hash) override { return m.f->input->analogAbove(hash, 0.0f); }
    // 0x144e060 with the wall run's arguments.
    Vec3 StickWorld(float* mag, float* angle) override {
        const msm2::stick::Args a{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0xcf8dea56};
        float ang = angle ? *angle : 0.0f;
        const Vec3 v = m.f->input->stickWorld(a, mag, &ang, *m.f->inputHost);
        if (angle) *angle = ang;
        return v;
    }
    void AbilityLock() override { m.h->lock(true); }
    void AbilityUnlock() override { m.h->lock(false); }
    void CameraEnterFlags() override {}
    void ProbeSetWall(const Vec3&, const Vec3& normal, const Vec3& disp) override { m.h->probeWall(normal, disp, false); }
    void Cache2d8Enter() override {}
    void BaseExit() override {}
    void Cache2d8Exit() override {}
    // ---- shared state
    bool ActorTransform(Mat4* a, Vec3* scale) override {
        *a = m.pose;
        *scale = {1, 1, 1};
        return true;
    }
    Vec3 ActorPosition() override { return m.mover.pos; }
    void SetActorPosition(const Vec3& p) override {
        m.mover.pos = p;
        m.updatePose();
    }
    void WallInfo(const Vec3& normal, const Vec3& dir) override { m.h->trackerWallInfo(normal, dir); }
    void GraphRestart() override { m.graph.Restart(0); }
    void AnimRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void HmmCrawlExit() override {}
    const msm2::WallRunProbe* ProbeComponent() override { return &m.h->wallRunProbe(); }
    void ProbeSetWallTimed(const Vec3&, const Vec3& normal, const Vec3& disp) override {
        m.h->probeWall(normal, disp, true);
    }
    uint64_t CurrentClip() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unreachable("ToWallRun without a layer 0 clip");
        return reinterpret_cast<uint64_t>(c);
    }
    static const ag::Instance& inst(uint64_t clip) { return *reinterpret_cast<const ag::Instance*>(clip); }
    float ClipRange(uint64_t clip, uint32_t hash) override { return m.eventTime(inst(clip), hash); }
    float ClipDuration(uint64_t clip) override { return inst(clip).duration; }
    float ClipPhase(uint64_t clip) override { return inst(clip).prevPhase; }
    float AnimTime() override { return m.graph.LayerTime(0); }
    msm2::launch::RootDelta ClipRootDelta() override { return Root(CurrentClip(), 0.0f, 1e6f); }
    msm2::launch::RootDelta Root(uint64_t clip, float t0, float t1) override {
        const ag::Graph::RootPose r = m.anim.rootMotion(inst(clip), t0, t1);
        return {r.q, r.t};
    }
    Vec3 GraphVelocity() override { return m.frameRoot().t; }
    Quat GraphRotation() override { return m.clipSoFar().q; }
    // STAND-IN for HeroState_Move: the hero moves by disp and faces `facing` about its up at once.
    void HeroMove(const Vec3& disp, const Vec3& facing) override {
        m.mover.pos = m.mover.pos + disp;
        m.setRot(m.mover.up, facing);
        m.updatePose();
    }
    bool HasMover() override { return true; }
    void MoverF104(const Vec3&) override {}
    void MoverUp(const Vec3& up) override { m.mover.up = up; }
    void MoverMode(int32_t) override {}
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.moverPose(disp, rot); }
    bool HasHmm() override { return true; }
    void HmmSpeed(float) override {}
    void Feet(const Vec3&) override {}  // STAND-IN: HeroMoverManager feet
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    bool HeroConfigB0(float* v) override {
        *v = m.h->wallRunConfig().fb0;
        return true;
    }
    // ---- driver
    wc::ToWallRunShared& Remote() override { return m.towS; }
    void CameraFromCrawl() override {}
    bool Try7a0(const Vec3&) override { return false; }  // STAND-IN: the four TM slots decline
    bool TryTopMount(const Vec3&, const Vec3&, float, bool) override { return false; }
    bool TryToLedge(const Vec3&, const Vec3&) override { return false; }
    bool TryAnimToWallRun(const Vec3&, const Vec3&, uint32_t, float, float) override { return false; }
    bool Fall() override { return m.hostExit(m.h->fall({0, 0, 0}, nullptr)); }
    const msm2::wallrun::WallRunReentryTm& ReentryTm() override {
        reentry = {tmGet<Vec3>(m.tm(), 0xb04), tmGet<float>(m.tm(), 0xb10)};
        return reentry;
    }
    bool RequestWallRun(const msm2::wallrun::WallRunReentry& q) override { return m.hostExit(m.h->reenterWallRun(q)); }
};

// HeroStateWallRunToWallCrawl and its driver: the shared state's base is HeroStateWallCrawlBase (SharedW), the
// driver's HeroStateWallCrawlBaseLocal (MoveW's base calls).
struct FromWallRunW final : wc::FromWallRunWorld {
    Core& m;
    TransW& tr;
    MoveW& mw;
    SharedW& sw;
    FromWallRunW(Core& c, TransW& t, MoveW& w, SharedW& s) : m(c), tr(t), mw(w), sw(s) {}
    // ---- shared state
    void BaseOnEnter() override { wc::SharedOnEnter(m.fromS.base, m.entity, sw); }
    void BaseOnExit() override { wc::SharedOnExit({true, 0, 0}, sw); }
    void BaseRefresh() override { wc::SharedRefresh(m.fromS.base, sw); }
    Mat4 ActorTransform() override { return m.pose; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    Vec3 HmmVelocity() override { return m.mover.vel; }
    void MoverCrawlFlags() override { m.mover.f77c |= 0xa0; }
    void MoverClearFlags() override {
        m.mover.f77c &= ~0xa0u;
        m.mover.f154 &= ~0x4000u;
    }
    bool HasMover() override { return true; }
    void InputMode(bool on) override { m.h->lock(on); }
    void GraphRestart() override { m.graph.Restart(0); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void GraphRequest(uint32_t anim) override {
        m.clip = m.graph.ByHandle(m.graph.Request(anim, -1.0f));
        m.clipProbe = false;
        if (!m.clip) unreachable("WallRunToWallCrawl without its clip");
    }
    float ClipLength() override { return m.clip->duration; }
    float ActorEvent(uint32_t ev) override { return m.eventTime(current(), ev); }
    void PostEnter() override {}
    float TimeInState() override { return m.timeInState(); }
    bool StateDone() override { return false; }  // STAND-IN: 0x3673dc0(state, 0), the anim component's +0xa0/+0xa8 bits
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    bool Sweep(const Vec3& from, const Vec3& to, float radius, Vec3* hit) override {
        RayHit h{};
        if (!m.world.sweep(from, to, radius, h)) return false;
        *hit = h.pos;
        return true;
    }
    void BodySize(float, float, float) override {}  // STAND-IN: no capsule (MoverBodySize, HMM vf+0x80)
    void HmmCapsule(float) override {}
    void HeroMove(const Vec3&) override {}  // STAND-IN: HeroMoverManager
    float AnimTime() override { return m.graph.LayerTime(0); }
    wc::RootMotion GraphRootMotion(float t0, float t1) override { return toRoot(m.anim.rootMotion(current(), t0, t1)); }
    void MoverF104(const Vec3&) override {}
    void MoverUp(const Vec3& up) override { m.mover.up = up; }
    void MoverMode(int32_t) override {}
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.moverPose(disp, rot); }
    void MoverFacing(const Vec3& f) override { m.mover.facing = f; }
    void HmmFacing(const Vec3& f) override { m.mover.facing = f; }
    bool NextIsCrawl() override { return isA(m.nextShared, kCrawlBase); }
    void GroundProcClear() override {}
    void HmmExit() override {}
    // ---- driver
    void DriverOnEnter() override { wc::BaseOnEnter(m.fromD, mw); }
    void CameraFromWallRun() override {}
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm530() override { return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0, false, false, tr); }

    const ag::Instance& current() const {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unreachable("WallRunToWallCrawl without a layer 0 clip");
        return *c;
    }
};

// HeroStateWallCrawlCorner and its driver: bases as in FromWallRunW; the roof landing's ground states are the host's.
struct CornerW final : wc::CornerWorld {
    Core& m;
    TransW& tr;
    MoveW& mw;
    SharedW& sw;
    CornerW(Core& c, TransW& t, MoveW& w, SharedW& s) : m(c), tr(t), mw(w), sw(s) {}
    // ---- shared state
    void BaseOnEnter() override { wc::SharedOnEnter(m.cornerS.base, m.entity, sw); }
    void BaseOnExit() override { wc::SharedOnExit({true, 0, 0}, sw); }
    void BaseRefresh() override { wc::SharedRefresh(m.cornerS.base, sw); }
    Mat4 ActorTransform() override { return m.pose; }
    Vec3 ActorPosition() override { return m.mover.pos; }
    float GraphGet(uint32_t hash, uint8_t) override { return m.graph.Var(hash); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    bool AttitudeAlert() override { return false; }  // the host has no MSM2 combat, so Hero::Attitude stays relaxed
    bool SelectClip(uint32_t hash) override { return m.selectClip(hash); }
    // 0x28db050(clip, v, 0x9ddabf5c): the probe again with the corner variable set.
    void ClipVar(float v) override {
        if (!m.clipProbe) unreachable("the corner variable on the current clip");
        m.graph.SetVar(0x9ddabf5c, v);
        m.clip = &m.graph.Probe(m.clipHash);
    }
    float ClipEvent(uint32_t ev) override { return m.eventTime(*m.clip, ev); }
    float ClipLength() override { return m.clip->duration; }
    wc::RootMotion ClipRootMotion(float t0, float t1) override { return toRoot(m.anim.rootMotion(*m.clip, t0, t1)); }
    // 0x28da300(clip, 0.0, 0xbc899af4): the probe instance is fresh, so its time is the clip start.
    Mat4 ClipBone() override {
        Mat4 b = kI4;
        const Vec3 p = m.anim.jointPosition(*m.clip, 0xbc899af4);
        b.r[3] = {p.x, p.y, p.z, 1.0f};
        return b;
    }
    void ClipRelease() override { m.clip = nullptr; }
    void MoverFlags(bool set) override {
        if (set) {
            m.mover.f77c |= 0xa0;
            m.mover.f154 |= 1;
        } else {
            m.mover.f77c &= ~0xa0u;
            m.mover.f154 &= ~1u;
        }
    }
    void GroundProcOn() override { m.surf.off = 1; }
    void GroundProcOff() override { m.surf.off = 0; }
    void GraphMode(bool) override {}
    bool GraphRequest(uint32_t anim) override {
        m.clip = m.graph.ByHandle(m.graph.Request(anim, -1.0f));
        m.clipProbe = false;
        return m.clip != nullptr;
    }
    float ActorEvent(uint32_t ev) override { return m.eventTime(*m.clip, ev); }
    bool HasGraph() override { return true; }
    void GraphRestart() override { m.graph.Restart(0); }
    bool NextIsCrawl() override { return isA(m.nextShared, kCrawlBase); }
    void BodyProcExit() override {}
    void AudioOff() override {}
    void MoverRelease() override {}
    void MoverUp(const Vec3& up) override { m.mover.up = up; }
    void MoverModes(int32_t, int32_t) override {}
    void MoverF104(const Vec3&) override {}
    void MoverFacing(const Vec3& f) override { m.mover.facing = f; }
    void MoverMove(const Vec3& d, const Mat3& rot) override { m.moverPose(d, rot); }
    void HmmFacing(const Vec3& f) override { m.mover.facing = f; }
    bool HasMover() override { return true; }
    bool ClipEnded() override {
        const ag::Instance* c = m.findAnim(m.cornerS.anim);
        return !c || (c->flags >> 24) & 1;
    }
    bool ClipInstance(float* len, float* phase) override {
        const ag::Instance* c = m.findAnim(m.cornerS.anim);
        if (!c) return false;
        *len = c->duration;
        *phase = c->phase;
        return true;
    }
    float AnimTime() override { return m.graph.LayerTime(0); }
    float AnimLength() override { return m.graph.LayerDuration(0); }
    wc::RootMotion GraphFrameRoot() override { return m.clipSoFar(); }
    // STAND-IN for the ground processor's landed bit: a ray 0.5 m either side of the feet along world up.
    bool Landed() override {
        RayHit hit{};
        return m.world.ray(m.mover.pos + Vec3{0, 0.5f, 0}, m.mover.pos - Vec3{0, 0.5f, 0}, hit);
    }
    void LandAudio() override {}
    void MoverStop() override {}
    void LeaveCrawl() override { wc::LeaveCrawl({false, 0, 0}, sw); }
    // ---- driver
    void DriverOnEnter() override { wc::BaseOnEnter(m.cornerD.b, mw); }
    void Tracker58(bool) override {}
    void CameraCallback() override {}
    void CameraExit(bool) override {}
    // 0x113a490(TM, 1.0, 0.2): TM +0xac8 = now - 1.0, +0xad0 = now + 0.2.
    void TmWindow() override {
        tmSet<double>(m.tm(), 0xac8, m.f->now - double(1.0f));
        tmSet<double>(m.tm(), 0xad0, double(0.2f) + m.f->now);
    }
    void DriverOnExit() override { wc::BaseOnExit({m.nextLocal, 0}, mw); }
    bool Pressed(uint32_t hash) override { return m.pressed(hash, 0.2f); }
    float StickMag() override { return m.tm().f7d4; }
    float StickFull() override { return m.t->speed.slowMag; }
    void GraphRate(float r) override { m.graph.SetRate(r, 0); }
    bool Tm2a8() override { return m.hostExit(m.h->ground()); }
    bool TmC8() override { return m.hostExit(m.h->ground()); }
    bool Tm70() override { return m.hostExit(m.h->ground()); }
    bool Tm68() override { return m.hostExit(m.h->ground()); }
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm530() override { return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0, false, false, tr); }
};

}  // namespace wcdetail

using namespace wcdetail;

struct HostWallCrawl::Impl : Core {
    TransW trans{*this};
    EntryW entry{*this};
    EnterW enterW{*this, trans};
    SharedW sharedW{*this};
    MoveW moveW{*this, trans};
    SurfaceW surfaceW{*this};
    SurfaceProbeW probeW{*this};
    ToJumpW jumpW{*this};
    ToFallW fallW{*this};
    ToStandW standW{*this};
    ToWallRunW towW{*this};
    FromWallRunW fromW{*this, trans, moveW, sharedW};
    CornerW cornerW{*this, trans, moveW, sharedW};
    Vec3 framePrev{};

    using Core::Core;

    void begin(const WallCrawlFrame& fr, WallCrawlHost& host) {
        f = &fr;
        h = &host;
        frameNo++;
        pend = Pending{};
        framePrev = mover.pos;
        pw.actor = mover.pos;
        probes.clear();
        clip = nullptr;
    }
    void finish() {
        mover.prev = framePrev;
        mover.dt = f->dt;
        if (f->dt > 0.0f) mover.vel = (mover.pos - framePrev) * (1.0f / f->dt);
        updatePose();
    }

    // Crawl states: the frame's displacement, the up turned toward the surface normal (MSM2's RotateToward with
    // the crawl config's constants), the feet put on the surface by a ray along -up, the facing projected on the
    // surface plane, then the surface probes of the next frame.
    // STAND-IN: mover +0x6dc as a signed contact time (seconds on the surface, negative seconds off it), from a ray
    // 0.5 m either side of the surface along up.
    bool contact(const Vec3& p, const Vec3& up, RayHit* hit) {
        const bool on = world.ray(p + up * 0.5f, p - up * 0.5f, *hit);
        mover.f6dc = on ? std::fmax(mover.f6dc, 0.0f) + f->dt : std::fmin(mover.f6dc, 0.0f) - f->dt;
        return on;
    }

    void crawlMove() {
        wc::SurfaceCollect(surf, surfaceW);
        mover.pos = mover.pos + mover.disp;
        mover.disp = {0, 0, 0};
        mover.up = msm2::RotToward(mover.up, mover.normal, &mover.angVel, mover.rates.x, mover.rates.y,
                                   mover.rates.z, f->dt);
        RayHit hit{};
        const bool on = contact(mover.pos, mover.up, &hit);
        if (on) mover.pos = hit.pos;
        Vec3 fw = mover.facing - mover.up * dot(mover.facing, mover.up);
        if (msm2::Len(fw) < 1e-4f) fw = mover.fwd - mover.up * dot(mover.fwd, mover.up);
        setRot(mover.up, msm2::Norm(fw));
        updatePose();
        rays.clear();
        issueFrame = frameNo;
        wc::SurfaceIssue(surf, mover.pos, surfaceW);
    }

    bool check() {
        switch (st) {
            case State::Enter: return wc::LocalCheckTransitions(enterD, enterS, enterW);
            case State::Idle: return wc::IdleCheckTransitions(idleD, env(), moveW);
            case State::Move: return wc::CheckTransitions(moveD, env(), moveW);
            case State::ToJump: return wc::ToJumpLocalCheckTransitions(jumpS, jumpW);
            case State::ToFall: return wc::ToFallLocalCheckTransitions(fallS, fallW);
            case State::ToStand: return wc::ToStandLocalCheckTransitions(standS, standW);
            case State::ToWallRun: return wc::ToWallRunLocalCheckTransitions(towD, towW);
            case State::FromWallRun: return wc::FromWallRunLocalCheckTransitions(fromS, fromW);
            case State::Corner: return wc::CornerLocalCheckTransitions(cornerS, cornerW);
            case State::None: break;
        }
        unreachable("a check without a crawl state");
    }

    // OnExit of the driver, then of the shared state, toward the pending state.
    void leave() {
        switch (pend.to) {
            case State::Idle: nextLocal = kIdleLocal, nextShared = kIdle; break;
            case State::Move: nextLocal = kMoveLocal, nextShared = kMove; break;
            case State::ToJump: nextLocal = kToJumpLocal, nextShared = kToJump; break;
            case State::ToFall: nextLocal = kToFallLocal, nextShared = kToFall; break;
            case State::ToStand: nextLocal = kToStandLocal, nextShared = kToStand; break;
            case State::ToWallRun: nextLocal = kToWallRunLocal, nextShared = kToWallRun; break;
            case State::Corner: nextLocal = kCornerLocal, nextShared = kCorner; break;
            case State::None: nextLocal = nextShared = kOutside; break;
            case State::Enter: unreachable("a crawl entry from the crawl");
            case State::FromWallRun: unreachable("a wall run entry from the crawl");
        }
        const wc::ExitArgs x{nextLocal, 0};
        const wc::SharedExit sx{true, 0, 0};
        switch (st) {
            case State::Enter:
                wc::LocalOnExit(enterD, enterW);
                wc::SharedOnExit(enterS, enterW);
                break;
            case State::Idle:
                wc::IdleOnExit(x, moveW);
                wc::IdleSharedOnExit(idleS, sx, sharedW);
                break;
            case State::Move:
                wc::OnExit(x, moveW);
                wc::MoveSharedOnExit(moveS, sx, sharedW);
                break;
            case State::ToJump:
                wc::ToJumpLocalOnExit(jumpW);
                wc::ToJumpOnExit(jumpS, jumpW);
                break;
            case State::ToFall:
                wc::ToFallLocalOnExit(fallW);
                wc::ToFallOnExit(fallS, fallW);
                break;
            case State::ToStand:
                wc::ToStandLocalOnExit(standW);
                wc::ToStandOnExit(standS, standW);
                break;
            case State::ToWallRun:
                wc::ToWallRunLocalOnExit(towW);
                wc::ToWallRunOnExit(towS, towW);
                break;
            case State::FromWallRun:
                wc::BaseOnExit(x, moveW);
                wc::FromWallRunOnExit(fromS, fromW);
                break;
            case State::Corner:
                wc::CornerLocalOnExit(cornerD, cornerW);
                wc::CornerOnExit(cornerS, cornerW);
                break;
            case State::None: unreachable("an exit without a crawl state");
        }
        nextLocal = nextShared = 0;
        inbox.clear();
        outbox.clear();
    }

    // Activation and OnEnter of the shared state, then of the driver.
    void enter() {
        st = pend.to;
        entity = pend.entity;
        enterTime = f->now;
        // Drivers start as the engine Component ctor leaves them: time scale (+0x18) 1, the rest 0.
        switch (st) {
            case State::Enter:
                // The bit is on from the entry frame (dev/wallcorner-1: WallCornerHunter phase 0 turns on in the frame of
                // the air entry); the call that sets it there is not located.
                macro |= 0x4000;
                enterS = {};
                enterD = {};
                wc::LocalOnEnter(enterD, pend.enter, enterW);
                wc::SharedOnEnter(enterS, pend.enter, enterW);
                break;
            case State::Idle:
                idleS = {};
                idleD = {};
                idleD.b.timeScale = 1.0f;
                wc::IdleActivate(idleD, env(), moveW);
                wc::IdleOnEnter(idleD, moveW);
                wc::IdleSharedActivate(idleS, sharedW);
                wc::IdleSharedOnEnter(idleS, pend.idle.entity, pend.idle.r, sharedW);
                break;
            case State::Move:
                moveS = {};
                moveD = {};
                moveD.b.timeScale = 1.0f;
                wc::BaseActivate(moveD.b, false, moveW);
                wc::OnEnter(moveD, pend.move.flags, env(), moveW);
                wc::MoveSharedActivate(moveS, sharedW);
                wc::MoveSharedOnEnter(moveS, pend.move.b.entity, pend.move.flags, pend.move.b.f50, sharedW);
                break;
            case State::ToJump:
                jumpS = {};
                exitD = {};
                wc::ToJumpLocalOnEnter(exitD, jumpW);
                wc::ToJumpOnEnter(jumpS, entity, jumpW);
                break;
            case State::ToFall:
                fallS = {};
                exitD = {};
                wc::ToFallLocalOnEnter(exitD, fallW);
                wc::ToFallOnEnter(fallS, entity, fallW);
                break;
            case State::ToStand:
                standS = {};
                standD = {};
                wc::ToStandLocalOnEnter(standD, entity, standW);
                wc::ToStandOnEnter(standS, entity, pend.standPoint, standW);
                break;
            case State::ToWallRun:
                towD.batch_flags = towS.batch_flags = 1;
                wc::ToWallRunLocalOnEnter(towD, pend.toWallRun, towW);
                wc::ToWallRunOnEnter(towS, pend.toWallRun, towW);
                break;
            case State::FromWallRun:
                fromS = {};
                fromD = {};
                fromD.timeScale = 1.0f;
                wc::BaseActivate(fromD, false, moveW);  // vf10 0x13dbb10 (its vf22 0x11e6190 is false)
                wc::FromWallRunLocalOnEnter(fromW);
                wc::SharedActivate(fromS.base, sharedW);
                wc::FromWallRunOnEnter(fromS, pend.fromWallRun, fromW);
                break;
            case State::Corner:
                cornerS = {};
                cornerD = {};
                cornerD.b.timeScale = 1.0f;
                wc::BaseActivate(cornerD.b, false, moveW);  // vf10 0x13dbb10
                wc::CornerLocalOnEnter(cornerD, pend.corner, cornerW);
                wc::SharedActivate(cornerS.base, sharedW);
                wc::CornerOnEnter(cornerS, pend.corner, cornerW);
                break;
            case State::None: unreachable("entering no state");
        }
    }

    // Driver batch A, the message into the shared state, shared batch A, WallCornerHunter phases 0 and 1, the mover,
    // hunter phase 2 and its batches, driver batch B, shared batch B, hunter phase 3.
    void batches() {
        switch (st) {
            case State::Enter:
                wc::LocalFrame(enterD, enterS, enterW);
                wc::SharedMotion(enterS, enterW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::LocalFrameB(enterS, enterW);
                wc::SharedRefresh(enterS, enterW);
                {
                    RayHit hit{};
                    contact(row(pose, 3), row(pose, 1), &hit);
                }
                break;
            case State::Idle:
                wc::BaseMotion(idleD.b, moveW);
                wc::IdleSharedPending(idleS, sharedW);
                wc::IdleSharedMotion(idleS, f->dt, sharedW);
                corner.begin(cornerFrame(pose), pw);
                crawlMove();
                corner.issue(pw);
                wc::IdleFrame(idleD, pose, moveW);
                if (!inbox.empty()) wc::IdleSharedMessage(idleS, sharedW);
                inbox.clear();
                wc::SharedRefresh(idleS.b, sharedW);
                break;
            case State::Move:
                wc::Frame(moveD, f->dt, env(), moveW);
                wc::MoveSharedMessage(moveS, sharedW);
                inbox.clear();
                mover.disp = moveD.disp;
                mover.facing = moveD.dir;
                corner.begin(cornerFrame(pose), pw);
                crawlMove();
                corner.issue(pw);
                wc::PhaseB(moveD.b, f->dt, pose, moveW);
                wc::MoveSharedBatch(moveS, sharedW);
                break;
            case State::ToJump:
                wc::ToJumpMotion(jumpS, jumpW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::ToJumpRefresh(jumpS, jumpW);
                break;
            case State::ToFall:
                wc::ToFallMotion(fallS, fallW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::ToFallRefresh(fallS, fallW);
                break;
            case State::ToStand:
                wc::ToStandMotion(standS, standW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::ToStandRefresh(standS, standW);
                break;
            case State::ToWallRun:
                wc::ToWallRunLocalFrame(towD, towW);
                wc::ToWallRunFrame(towS, towW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::ToWallRunLocalFrameB(towD, towW);
                wc::ToWallRunFrameB(towS, towW);
                break;
            case State::FromWallRun:  // ClassInfo 0xb25c9a0: no driver batch A, batch B 0x1407910 = PhaseB
                wc::FromWallRunFrame(fromS, fromW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::PhaseB(fromD, f->dt, pose, moveW);
                wc::FromWallRunFrameB(fromS, fromW);
                {
                    RayHit hit{};
                    contact(row(pose, 3), row(pose, 1), &hit);
                }
                break;
            case State::Corner:  // ClassInfo 0xb25a2d0: batch B 0x13dfd10 = PhaseB
                wc::CornerLocalFrame(cornerD, cornerS, cornerW);
                wc::CornerFrame(cornerS, f->dt, cornerW);
                corner.begin(cornerFrame(pose), pw);
                corner.issue(pw);
                wc::PhaseB(cornerD.b, f->dt, pose, moveW);
                wc::CornerFrameB(cornerS, cornerW);
                {
                    RayHit hit{};
                    contact(row(pose, 3), row(pose, 1), &hit);
                }
                break;
            case State::None: unreachable("a frame without a crawl state");
        }
        corner.end(pw);
        wc::SurfaceProbeFrame(probe, f->dt, probeW);
    }

    // The mover STAND-IN takes over the hero as it is.
    void takeHero(const WallCrawlFrame& fr) {
        mover.pos = row(fr.hero, 3);
        mover.up = row(fr.hero, 1);
        mover.normal = mover.up;
        mover.facing = row(fr.hero, 2);
        mover.rot = {{row(fr.hero, 0), row(fr.hero, 1), row(fr.hero, 2)}};
        mover.fwd = mover.facing;
        mover.vel = fr.moverVel;
        mover.angVel = 0.0f;
        pose = fr.hero;
    }

    bool airEntry(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (st != State::None) unreachable("the air entry while crawling");
        takeHero(fr);
        mover.f6dc = -1.0f;  // STAND-IN: off a surface for a second
        begin(fr, host);
        const auto& m = tm();
        const wc::CrawlEntryInput in{uint32_t(m.f7c0),
                                     tmGet<uint32_t>(m, 0x7c8),
                                     m.f7d4,
                                     m.f7ff,
                                     m.f802,
                                     m.facing,
                                     tmGet<Vec3>(m, 0x710),
                                     tmGet<Vec3>(m, 0x76c),
                                     tmGet<float>(m, 0xa8c),
                                     tmGet<float>(m, 0xaf0),
                                     reinterpret_cast<const wc::VelSample*>(reinterpret_cast<const uint8_t*>(&m) + 0xb0),
                                     tmGet<int32_t>(m, 0x650),
                                     fr.input->now()};
        if (!wc::AirEntry(in, fr.moverVel, entry)) return false;
        if (pend.to != State::Enter) unreachable("an air entry without the enter request");
        mover.normal = pend.enter.normal;
        wc::SurfaceReset(surf);
        surfaceOn = false;
        enter();
        batches();
        finish();
        return true;
    }

    bool requestFromWallRun(const WallCrawlFrame& fr, WallCrawlHost& host, const Vec3& point, const Vec3& normal,
                            uint32_t entity, const Vec3& dir) {
        if (st != State::None) unreachable("the wall run entry while crawling");
        f = &fr;
        h = &host;
        pend = Pending{};
        if (!wc::TransitionFromWallRun(transInput(), point, normal, entity, dir, trans)) return false;
        if (pend.to != State::FromWallRun) unreachable("a wall run entry without its request");
        return true;
    }

    void enterFromWallRun(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (pend.to != State::FromWallRun || st != State::None) unreachable("a wall run entry without its request");
        const Pending p = pend;
        takeHero(fr);
        mover.normal = p.fromWallRun.normal;
        mover.f6dc = 0.0f;  // STAND-IN: on the wall
        begin(fr, host);
        pend = p;
        wc::SurfaceReset(surf);
        surfaceOn = false;
        enter();
        batches();
        finish();
    }

    bool frame(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (st == State::None) unreachable("a crawl frame without a crawl state");
        begin(fr, host);
        if (check()) {
            if (pend.to == State::None && !pend.host) unreachable("a transition without a request");
            leave();
            if (pend.host) {
                st = State::None;
                surfaceOn = false;
                finish();
                return false;
            }
            enter();
        }
        batches();
        finish();
        return true;
    }
};

HostWallCrawl::HostWallCrawl(const std::string& tuningPath, World& world, SwingAnim& anim, HostWallHunter& hunter,
                             WallProbeWorld& probeWorld)
    : m_(std::make_unique<Impl>(tuningPath, world, anim, hunter, probeWorld)) {
    m_->enterW.sw = &m_->sharedW;
}
HostWallCrawl::~HostWallCrawl() = default;

void HostWallCrawl::reset() {
    m_->st = State::None;
    m_->surfaceOn = false;
    wc::SurfaceReset(m_->surf);
    m_->inbox.clear();
    m_->outbox.clear();
    m_->corner.reset();
    m_->probe = newProbe();
    m_->macro = 0;
    m_->hmmCrawl = false;
}
void HostWallCrawl::hunterFrame(const WallCrawlFrame& f) {
    m_->f = &f;
    m_->corner.frame(m_->cornerFrame(f.hero), m_->pw);
    wc::SurfaceProbeFrame(m_->probe, f.dt, m_->probeW);
}
const HostWallCorner& HostWallCrawl::corner() const { return m_->corner; }
bool HostWallCrawl::wallBasis(const WallCrawlFrame& f, WallCrawlHost& h, msm2::wallprobe::WallBasis* b) {
    if (m_->st != State::ToWallRun) return false;
    m_->f = &f;
    m_->h = &h;
    *b = {};
    b->active = true;
    wc::ToWallRunLocalVf19(m_->towD, m_->towW);
    b->up = m_->towD.up;
    b->rawNormal = m_->towD.normal;
    wc::ToWallRunVf20(m_->towS, m_->towW);
    b->offset = wc::ToWallRunOffset(m_->towS, m_->towW);
    b->timed = true;
    return true;
}
bool HostWallCrawl::airEntry(const WallCrawlFrame& f, WallCrawlHost& h) { return m_->airEntry(f, h); }
bool HostWallCrawl::requestFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h, const Vec3& point, const Vec3& normal,
                                       uint32_t entity, const Vec3& dir) {
    return m_->requestFromWallRun(f, h, point, normal, entity, dir);
}
void HostWallCrawl::enterFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h) { m_->enterFromWallRun(f, h); }
bool HostWallCrawl::frame(const WallCrawlFrame& f, WallCrawlHost& h) { return m_->frame(f, h); }
bool HostWallCrawl::active() const { return m_->st != State::None; }
HostWallCrawl::State HostWallCrawl::state() const { return m_->st; }
const Mat4& HostWallCrawl::pose() const { return m_->pose; }
Vec3 HostWallCrawl::velocity() const { return m_->mover.vel; }
const msm2::wallcrawl::MoveLocal& HostWallCrawl::move() const { return m_->moveD; }

}  // namespace msm2host
