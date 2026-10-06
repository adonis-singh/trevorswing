#include "coll_answer.h"
#include "swingkick.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <unordered_map>

#include "msm2/launch.h"
#include "msm2/anim_facing.h"

namespace msm2host {

namespace sk = msm2::swingkick;
namespace L = msm2::launch;
using msm2::Quat;
using msm2::Vec4;

std::unique_ptr<KickTuning> loadKickTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short swing kick tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSSK0001", 8) != 0) throw std::runtime_error("bad swing kick tuning magic " + path);
    auto t = std::make_unique<KickTuning>();
    take(t->state, sizeof t->state);
    take(t->fresh, sizeof t->fresh);
    take(&t->move, 4);
    take(&t->tag, 4);
    take(&t->windupDamp, 4);
    uint8_t lock[4];
    take(lock, 4);
    t->rateLocked = lock[0] != 0;
    take(&t->bandCount, 4);
    take(t->bands, sizeof t->bands);
    if (t->bandCount > 4) throw std::runtime_error("swing kick tuning: more than 4 rate bands in " + path);
    uint32_t n;
    take(&n, 4);
    take(&t->fps, 4);
    take(&t->duration, 4);
    take(&t->allowTransition, 4);
    take(&t->damageStart, 4);
    take(&t->damageEnd, 4);
    if (n < 2) throw std::runtime_error("swing kick tuning: clip with fewer than 2 frames in " + path);
    t->root.resize(n);
    t->rootRot.resize(n);
    t->sync.resize(n);
    take(t->root.data(), n * sizeof(Vec3));
    take(t->rootRot.data(), n * sizeof(Quat));
    take(t->sync.data(), n * sizeof(Vec3));
    if (o != b.size()) throw std::runtime_error("trailing bytes in swing kick tuning file " + path);
    return t;
}

namespace {

constexpr uint32_t kHeroHandle = 1, kCompHandle = 2, kClipHandle = 3;  // the warp's handles (not resolved here)

Vec3 sub(const Vec3& a, const Vec3& b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 lerp(const Vec3& a, const Vec3& b, float k) { return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k}; }
Quat lerp(const Quat& a, const Quat& b, float k) {
    return {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k, a.w + (b.w - a.w) * k};
}
Quat mul(const Quat& a, const Quat& b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
Quat conj(const Quat& q) { return {-q.x, -q.y, -q.z, q.w}; }
Vec3 row(const Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float len(const Vec3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

}  // namespace

struct HostSwingKick::Impl final : sk::Engine {
    std::unique_ptr<KickTuning> tun;
    alignas(16) sk::TweakSync s{};
    bool live = false;
    float time = 0.0f, prevTime = 0.0f;  // clip clock; prevTime: before the last advance
    float playRate = 1.0f;
    const KickFrame* f = nullptr;
    World* world = nullptr;
    KickMotion out{};

    // Sweep results by handle (never 0), kept until two frames old.
    struct Line {
        bool hit;
        Vec3 pos;
        uint64_t frame;
    };
    std::unordered_map<uint32_t, Line> lines;
    uint32_t nextHandle = 1;
    uint64_t frames = 0;

    explicit Impl(std::unique_ptr<KickTuning> t) : tun(std::move(t)) { std::memcpy(&s, tun->state, sizeof s); }

    // ---- clip tracks ------------------------------------------------------------------------------------------
    float frameAt(float t, size_t* i) const {
        const size_t n = tun->root.size();
        const float x = std::fmin(std::fmax(t * tun->fps, 0.0f), float(n - 1));
        *i = std::min(size_t(x), n - 2);
        return x - float(*i);
    }
    Vec3 rootAt(float t) const {
        size_t i;
        const float k = frameAt(t, &i);
        return lerp(tun->root[i], tun->root[i + 1], k);
    }
    Quat rotAt(float t) const {
        size_t i;
        const float k = frameAt(t, &i);
        return lerp(tun->rootRot[i], tun->rootRot[i + 1], k);
    }
    Vec3 syncAt(float t) const {
        size_t i;
        const float k = frameAt(t, &i);
        return lerp(tun->sync[i], tun->sync[i + 1], k);
    }
    // 0x28cbdd0: root motion between two clip times, translation unrotated (as the recorded answers are).
    L::RootDelta delta(float t0, float t1) const { return {mul(conj(rotAt(t0)), rotAt(t1)), sub(rootAt(t1), rootAt(t0))}; }

    // ---- Engine -------------------------------------------------------------------------------------------------
    float AnimTime() override { return time; }
    void SetAnimRate(float r) override { playRate = r; }
    // StateValue 0x3676890 on +0x560.
    float PhaseElapsed() override { return float(f->now) - s.phaseTime; }
    // Root component motion over the last clock advance in the hero's basis. STAND-IN: MSM2's root component also
    // follows the kick frame alignment (SetRootFrame) until the phase 3 root reset; only the last phase-1 frame
    // (anim time past the warp end) uses this answer then.
    void RootMotion(Vec3* disp, Vec3* dir) override {
        const Vec3 d = sub(rootAt(time), rootAt(prevTime));
        const Vec3 r = row(f->hero, 0), u = row(f->hero, 1), z = row(f->hero, 2);
        *disp = {r.x * d.x + u.x * d.y + z.x * d.z, r.y * d.x + u.y * d.y + z.y * d.z, r.z * d.x + u.z * d.y + z.z * d.z};
        *dir = z;
    }
    Vec3 HeroPos() override { return row(f->hero, 3); }
    struct Warp final : L::WarpEngine {
        Impl& m;
        explicit Warp(Impl& m) : m(m) {}
        uint8_t pose[0x78] = {};
        bool HeroAlive() override { return true; }
        bool HeroMatrix(Mat4* out, Vec3* scale) override {
            *out = m.f->hero;
            *scale = {len(row(m.f->hero, 0)), len(row(m.f->hero, 1)), len(row(m.f->hero, 2))};
            return true;
        }
        bool Instance(float* phase, float* duration, float* rate) override {
            *phase = m.time / m.tun->duration;
            *duration = m.tun->duration;
            *rate = m.playRate;
            return true;
        }
        // Hero component +0x538: flag, then the root delta of the last advance (rotation +4, translation +0x14).
        const uint8_t* RootPose() override {
            std::memset(pose, 0, sizeof pose);
            const L::RootDelta d = m.delta(m.prevTime, m.time);
            std::memcpy(pose + 4, &d.q, sizeof d.q);
            std::memcpy(pose + 0x14, &d.t, sizeof d.t);
            return pose;
        }
        L::RootDelta Root(float t0, float t1) override { return m.delta(t0, t1); }
    } warp{*this};
    bool WarpSample(const L::MotionWarp& w, L::WarpSample* smp, float t) override {
        return L::WarpSampleState(w, *smp, t, warp);
    }
    sk::MoverMotion Mover() override { return f->mover; }
    bool SweepHit(uint32_t handle, Vec3* pos) override {
        auto it = lines.find(handle);
        if (it == lines.end() || !it->second.hit) return false;
        *pos = it->second.pos;
        return true;
    }
    uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit h{};
        const bool hit = coll::sweep(*world, from, to, radius, coll::presetMask(1), h);
        const uint32_t handle = nextHandle;
        nextHandle = nextHandle == 0xfffe ? 1 : nextHandle + 1;
        lines[handle] = {hit, h.pos, frames};
        return handle;
    }
    Vec3 AnimRootDelta(float t0, float t1) override { return delta(t0, t1).t; }
    // Anim +0x54c. STAND-IN at vf27, before the kick clip's first advance: MSM2 still holds the previous anim's pose
    // there; zero here (vf27 only uses it for the target the first step recomputes).
    Vec3 RootPoseT() override { return sub(rootAt(time), rootAt(prevTime)); }
    [[noreturn]] static void unhosted(const char* what) {
        throw std::logic_error(std::string("HostSwingKick: ") + what + " (target modes 0 and 1 are not hosted)");
    }
    Mat4 RootLocator() override { unhosted("root locator"); }
    void Trajectory(sk::TweakSync&, const Vec3&, const Vec3&) override { unhosted("trajectory probe"); }
    bool MoverTarget(Vec3*) override { unhosted("mover target"); }
    bool HasTargetObject() override { return s.object != 0; }
    Vec3 HeroForward() override { return row(f->hero, 2); }
    struct Facing final : msm2::anim::FacingWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit Facing(Impl& host) : m(host) {}
        Mat4 ActorMatrix() override { return m.f->hero; }
        Mat4 ActorTransform() override { return m.f->hero; }
        float Dt() override { return m.f->dt; }
        const msm2::anim::ClipClock* Clip() override {
            clock = {m.prevTime / m.tun->duration, m.time / m.tun->duration, m.tun->duration};
            return &clock;
        }
        bool RootHold() override {
            // Phase0 asks only up to the warp start, before this clip's end; no graph+48 read on that path.
            throw std::logic_error("HostSwingKick: facing request needs graph root-hold input");
        }
        Quat ClipRoot(float t0, float t1) override { return m.delta(t0, t1).q; }
        Quat RootToEnd() override {
            throw std::logic_error("HostSwingKick: facing root-to-end without graph root-hold input");
        }
        Quat FrameRoot() override { return m.delta(m.prevTime, m.time).q; }
    } facing{*this};
    // 0x28c8f30: returning false still writes the target direction when f19 bypasses interpolation.
    bool AnimTurn(const sk::TurnRequest& r, Vec3* dir) override {
        return msm2::anim::RequestFacing(
            {r.dir, r.f0c, r.f10, r.time, r.ahead, r.f19, r.f1a}, dir, facing);
    }
    float AnimRate() override { return playRate; }
    Vec3 TargetObjectPos() override { unhosted("target object"); }
    // No AnimRateWindowController on the hero (as in every recording).
    bool RateWindowHeld() override { return false; }
    void HoldRateWindow() override {}
    // STAND-IN: the vertical component [cache+0x228] answered 0 in every recorded frame.
    bool VerticalOffset(float* dy) override {
        *dy = 0.0f;
        return true;
    }
    // STAND-IN: no CeilingCushioner (it never changed the displacement in the recordings).
    bool CeilingCushion(float, const Vec3&, Vec3*) override { return false; }
    bool KickLocator(Vec3* pos) override {
        *pos = syncAt(std::fmax(time, s.endTime));
        return true;
    }
    bool TargetSpaceEntry() override { unhosted("target space"); }
    bool TargetSpace(float, float, Vec3*) override { unhosted("target space"); }
    void SetRootFrame(const Mat4&) override {}
    // 0x32d1340(+0x45c, actor, anim entity, 0, 0): the kick clip has none of the window ranges.
    void InitWarp(L::MotionWarp& w) override {
        L::WarpInitArgs a{};
        a.Hero = kHeroHandle;
        a.Comp = kCompHandle;
        a.Clip = kClipHandle;
        for (float& c : a.Config) c = -1.0f;
        a.Duration = tun->duration;
        a.HasComp = true;
        a.Complete = false;
        L::WarpInit(w, a, warp);
    }
    bool MoveFlag11() override { return tun->move >> 11 & 1; }
    const sk::RateBand* RateBands(uint32_t* count) override {
        if (!tun->bandCount) throw std::logic_error("HostSwingKick: rate bands requested, the snapshot has none");
        *count = tun->bandCount;
        return tun->bands;
    }
    bool RateLocked() override { return tun->rateLocked; }
    Vec3 MoverVelocity() override { return f->moverVel; }
    void ReleaseRateWindow() override {}
    void DeliverDamage() override {}  // STAND-IN: MSM2's melee attack 0x10b7ff0
    // StateValue::Set 0x3676910. Flag bit 3 (set by the melee OnEnter): the clock of the actor +0x568, the hero,
    // whose clock is KickFrame::now.
    void SetPhase(sk::TweakSync& st, uint8_t v) override {
        if (st.timeFlags & 0x06) throw std::logic_error("HostSwingKick: phase clock flags 1-2");
        if (st.phase != v) st.prevPhase = st.phase;
        st.timeFlags |= 1;
        st.phaseTime = float(f->now);
        st.phase = v;
    }
    void BaseBegin() override {}  // HeroStateMeleeBase::vf27 changed no state byte in any recording
    uint32_t AnimTag(uint32_t name) override {
        if (name != 0x7e41973b) throw std::logic_error("HostSwingKick: unexpected anim tag");
        return tun->tag;
    }
    float WindupDamp() override { return tun->windupDamp; }
    void HuntTarget(uint32_t) override { unhosted("hunt target"); }
    void HuntPoint(const Vec3& p) override { f->web->AimPoint(p, -1.0f, -1.0f); }  // 0xf3d860(h, &p, -1, -1)
    void MeleeEnd() override {}      // STAND-IN: melee component
    void MeleeFlagEnd() override {}  // STAND-IN: melee component
    void StateExit() override {}     // vf36: never ran in the recordings
    Vec3 MeleeVelocity(float) override { throw std::logic_error("HostSwingKick: melee velocity (f56c 2 warp end)"); }
    void ClearMoverFlags(uint32_t keep) override { out.moverKeep &= keep; }
    void SetMoverVyLimit(float vy) override {
        out.vyLimitSet = true;
        out.vyLimit = vy;
    }
    void ResetRootState(bool) override {}
    void VerticalRelease() override {}
    void AirClip() override { throw std::logic_error("HostSwingKick: air clip (f56c 4 warp end)"); }
    void LandClip() override { throw std::logic_error("HostSwingKick: land clip (f56c 4 warp end)"); }
    // HeroStateMeleeBase::vf13 0x12474f0: clears +0x454 bit 7 (the only state byte it changed in the recordings).
    void BaseExit() override {
        s.f454 &= 0x7f;
        f->web->MeleeExit();
    }
    void ExitAnim() override { playRate = 1.0f; }
    void ReleaseCushion() override {}
    void ExitChannel(uint32_t, uint32_t) override {}  // STAND-IN: channel 7 (0xab2650)
    void AttackEnd() override {}                      // STAND-IN: melee attack
    void HuntReset() override { f->web->HuntReset(); }
    void ExitNotify(uint32_t) override {}
    void ClearTargetingFlag() override {}  // HostZip::dodgeWallClear after exit() (Ported::kickFrame)
    void VerticalReset() override {}
    void ReleaseRootComp(uint32_t) override {}
    bool WebLineManager() override { return true; }  // the hero's WebLineEventManager (HostKickWeb)
    void WebLineSetPoint(const Vec3& p, int32_t slot) override { f->web->SetPoint(p, slot); }
    Mat4 RootJoint() override { unhosted("root joint (target mode 0)"); }
    bool HuntResult(Vec3* p) override { return f->web->HuntResult(p); }

    void frame(const KickFrame& fr, World& w) {
        f = &fr;
        world = &w;
        ++frames;
        std::erase_if(lines, [this](const auto& l) { return l.second.frame + 2 < frames; });
    }
};

HostSwingKick::HostSwingKick(const std::string& tuningPath) : m_(std::make_unique<Impl>(loadKickTuning(tuningPath))) {}
HostSwingKick::~HostSwingKick() = default;

void HostSwingKick::begin(const KickFrame& f, World& w) {
    Impl& m = *m_;
    if (m.live) throw std::logic_error("HostSwingKick::begin while a kick is active");
    m.frame(f, w);
    uint8_t* st = reinterpret_cast<uint8_t*>(&m.s);
    for (size_t i = 0; i < sizeof m.s; ++i)
        if (m.tun->fresh[i]) st[i] = m.tun->state[i];
    if (m.s.mode != 2 || m.s.object != 0) throw std::logic_error("HostSwingKick: snapshot is not a no-target kick");
    // HTM vf45 0x1108c30 requests TweakSync with the move's direction (+0x14), else the stick when HTM +0x7d4 > 0.01,
    // else the facing (HTM +0x700, the hero's forward); the melee base OnEnter 0x1247170 stores it as the heading.
    // STAND-IN: the move's direction is 0 (the stick-or-facing pick gives every recorded kick's heading).
    m.s.heading = f.stickMag > 0.01f ? f.stick : row(f.hero, 2);
    m.time = m.prevTime = 0.0f;
    m.playRate = 1.0f;
    m.live = true;
    f.web->MeleeEnter();
    sk::Begin(m.s, m);
}

KickMotion HostSwingKick::step(const KickFrame& f, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostSwingKick::step without a kick");
    m.frame(f, w);
    m.prevTime = m.time;
    m.time = m.time + f.dt * m.playRate;
    m.out = {};
    m.out.moverKeep = 0xffffffffu;
    sk::Step(m.s, &m.out.disp, &m.out.dir, &m.out.flag, f.dt, m);
    return m.out;
}

void HostSwingKick::exit(const KickFrame& f, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostSwingKick::exit without a kick");
    m.frame(f, w);
    sk::Exit(m.s, m);
    m.live = false;
}

void HostSwingKick::webPoint(const KickFrame& f, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostSwingKick::webPoint without a kick");
    m.f = &f;  // the frame's inputs; the step's frame() already aged the sweeps
    m.world = &w;
    sk::WebPoint(m.s, m);
}

bool HostSwingKick::active() const { return m_->live; }
bool HostSwingKick::damageWindow() const { return m_->time >= m_->tun->damageStart && m_->time < m_->tun->damageEnd; }
float HostSwingKick::clipTime() const { return m_->time; }
float HostSwingKick::rate() const { return m_->playRate; }
uint32_t HostSwingKick::animClass() const {
    uint32_t c;
    std::memcpy(&c, m_->tun->state + 0x150, 4);
    return c;
}
const sk::TweakSync& HostSwingKick::state() const { return m_->s; }
sk::TweakSync& HostSwingKick::state() { return m_->s; }
const KickTuning& HostSwingKick::tuning() const { return *m_->tun; }

}  // namespace msm2host
