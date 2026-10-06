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
    uint8_t skip[sizeof(msm2::swingkick::TweakSync) + 4];  // the fresh mask, the move flags
    take(skip, sizeof skip);
    take(&t->tag, 4);
    take(&t->windupDamp, 4);
    uint8_t lock[4];
    take(lock, 4);
    t->rateLocked = lock[0] != 0;
    uint8_t bands[4 + 4 * sizeof(msm2::swingkick::RateBand)];  // count and 4 bands
    take(bands, sizeof bands);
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
// .data words the kick's OnEnter reads: Mover_SetF5c8's degrees 0x99e8000 / 0x99e8004 / 0x99e8008, vf24's prediction
// time, reach and close distance 0x99e8038 / 0x99e803c / 0x99e8040, the identity local frame 0xa019980.
const sk::EnterGlobals kEnterGlobals{{-10.0f, -10.0f, 720.0f}, 0.3f, 5.0f, 3.0f,
                                     {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}}};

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

struct HostSwingKick::Impl final : sk::EnterEngine {
    std::unique_ptr<KickTuning> tun;
    alignas(16) sk::TweakSync s{};
    bool live = false;
    float time = 0.0f, prevTime = 0.0f;  // clip clock; prevTime: before the last advance
    float playRate = 1.0f;
    bool requested = false;  // the kick class was requested (vf25)
    uint32_t moveFlags = 0;  // the kick move's +0xd0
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

    explicit Impl(std::unique_ptr<KickTuning> t) : tun(std::move(t)) {
        const sk::TweakSync& r = *reinterpret_cast<const sk::TweakSync*>(tun->state);
        warpStart = r.startTime;
        warpEnd = r.endTime;
    }
    // The kick clip's warp window (the root component's +0x94 / +0x98, which MSM2's SyncedAnimManagerGame gives the
    // kick): the snapshot's recorded start and end times.
    float warpStart = 0.0f, warpEnd = 0.0f;
    const msm2::state::MeleeData* data = nullptr;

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
    // 0x28ce590(anim, r, 0): the layer's current instance; before the kick's request (vf25, MeleeData +0x33 bit 0)
    // that is the state's previous anim, after it the kick clip (playRate).
    void SetAnimRate(float r) override {
        if (!requested) {
            f->graph->SetRate(r, 0);
            return;
        }
        playRate = r;
    }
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
    // STAND-IN for the root component's locator 0x36a0c80 (its entry +0x1e8, written by the synced anim root
    // component's update, not ported): the hero root placed so the kick joint (KickLocator's sync joint, local (x, y,
    // z) facing back) lands on the target, facing along the XZ direction from the hero to the target. In dev/wamtgt-3's
    // seven target kicks MSM2's locator matches this within 0.11 m (data/scratch/claude-wam/loc.py; MSM2 lags the
    // target one frame).
    Mat4 RootLocator() override {
        const Vec3 tp = TargetObjectPos(), hp = row(f->hero, 3);
        Vec3 fwd{tp.x - hp.x, 0.0f, tp.z - hp.z};
        const float l = std::sqrt(fwd.x * fwd.x + fwd.z * fwd.z);
        fwd = l > 0.0f ? Vec3{fwd.x / l, 0.0f, fwd.z / l} : row(f->hero, 2);
        const Vec3 right{fwd.z, 0.0f, -fwd.x}, j = syncAt(std::fmax(time, s.endTime));
        Mat4 m{};
        m.r[0] = {right.x, 0.0f, right.z, 0.0f};
        m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
        m.r[2] = {fwd.x, 0.0f, fwd.z, 0.0f};
        m.r[3] = {tp.x - right.x * j.x - fwd.x * j.z, tp.y - j.y, tp.z - right.z * j.x - fwd.z * j.z, 1.0f};
        return m;
    }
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
    Vec3 TargetObjectPos() override {  // 0x378800(0x28a8970(+0x13c)): the target actor's transform +0x30
        const uint64_t a = f->wam->actorOf(s.object);
        if (!a) throw std::logic_error("HostSwingKick: the kick's target does not resolve");
        const Vec4& p = f->wam->transformOf(a)->m.r[3];
        return {p.x, p.y, p.z};
    }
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
    bool TargetSpaceEntry() override { return false; }  // no TargetSpaceChecker (0xae97840) on the host hero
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
    bool MoveFlag11() override { return moveFlags >> 11 & 1; }
    // 0x3098730 on the move's HeroStateType +0xa8 (WAMHeroStateType_TweakSync's SpeedControls array, 0x40-byte
    // elements; MSM2 reads +0xa8 of a null object for another HeroStateType).
    const sk::RateBand* RateBands(uint32_t* count) override {
        const void* o = get<const void*>(wamMove().def, 0x258);
        if (!f->wam->isA(o, 0x9643ec51)) throw std::logic_error("HostSwingKick: rate bands of a move that is not TweakSync");
        *count = get<uint32_t>(o, 0xb0);
        return get<const sk::RateBand*>(o, 0xa8);
    }
    bool RateLocked() override { return tun->rateLocked; }
    Vec3 MoverVelocity() override { return f->moverVel; }
    void ReleaseRateWindow() override {}
    void DeliverDamage() override { f->deliverDamage(); }  // 0x10b7ff0([cache+0x178])
    // StateValue::Set 0x3676910. Flag bit 3 (set by the melee OnEnter): the clock of the actor +0x568, the hero,
    // whose clock is KickFrame::now.
    void SetPhase(sk::TweakSync& st, uint8_t v) override {
        if (st.timeFlags & 0x06) throw std::logic_error("HostSwingKick: phase clock flags 1-2");
        if (st.phase != v) st.prevPhase = st.phase;
        st.timeFlags |= 1;
        st.phaseTime = float(f->now);
        st.phase = v;
    }
    // HeroStateMeleeBase::vf27 0x1247e20's callees: the melee manager's move start (HostWam), the dodge start (kind 5
    // moves only), the target distance into the WAMUser, the combat target 0xf272a0.
    bool MeleeStart(uint32_t move, uint32_t flags) override { return f->wam->start(move, flags); }
    void DodgeStart(uint32_t, const Vec3&) override { unhosted("HeroDodgeManager_Start 0xd (a kind 5 kick)"); }
    // 0x2afa310: the location's entity transform applied to its local frame translation.
    Vec3 LocationPos(const sk::TargetLocation& l) override {
        const uint64_t a = f->wam->actorOf(l.handle);
        if (!a || !(l.flags & 1)) throw std::logic_error("HostSwingKick: a target location without its entity");
        const Mat4& m = f->wam->transformOf(a)->m;
        const Vec3 p = l.pos;
        return {m.r[3].x + m.r[0].x * p.x + m.r[1].x * p.y + m.r[2].x * p.z,
                m.r[3].y + m.r[0].y * p.x + m.r[1].y * p.y + m.r[2].y * p.z,
                m.r[3].z + m.r[0].z * p.x + m.r[1].z * p.y + m.r[2].z * p.z};
    }
    void SetTargetDistance(float d) override { f->wam->user().targetDistance = d; }
    void CombatTarget() override {}  // HeroSuggestedCombatTarget 0xf272a0: its suggestions only (SuggestedTarget false)

    // ---- EnterEngine (vf10 0x1256200, vf11 0x1256340 and the vf22..vf29 it runs)
    void InitProcessor() override {}  // HeroState_InitProcessor: the kick runs no separate processor on the host
    bool HeroEntity(Vec3* row2, float* scale) override {
        *row2 = row(f->hero, 2);
        *scale = 1.0f;
        return true;
    }
    uint32_t ClockId() override { return f->wam->heroHandle(); }
    Vec3 ActorPosition() override { return row(f->hero, 3); }
    const msm2::state::WamMove& Move() override {
        const auto* m = f->wam->move(data ? data->move : s.move);
        if (!m) throw std::logic_error("HostSwingKick: the kick's move does not resolve");
        return *reinterpret_cast<const msm2::state::WamMove*>(m);
    }
    const msm2::wam::WamMove& wamMove() { return reinterpret_cast<const msm2::wam::WamMove&>(Move()); }
    const sk::MoveAnim& Anim() override {
        anim = {get<uint32_t>(wamMove().variety, 0x14), get<uint32_t>(wamMove().variety, 0x24)};
        return anim;
    }
    const sk::MoveAction& Action() override {
        const uint8_t* d = wamMove().def;
        action = {get<uint32_t>(d, 0x34), get<float>(d, 0x198), d[0x1f2]};
        return action;
    }
    const sk::MeleeStateType* StateType() override {
        const void* o = get<const void*>(wamMove().def, 0x258);
        if (!f->wam->isA(o, 0x86a46881)) return nullptr;
        const uint8_t* b = static_cast<const uint8_t*>(o);
        stateType = {};
        std::memcpy(&stateType, b + 0x28, sizeof stateType);
        return &stateType;
    }
    const sk::TweakSyncType* TweakType() override {
        const void* o = get<const void*>(wamMove().def, 0x258);
        if (!f->wam->isA(o, 0x9643ec51)) return nullptr;
        const uint8_t* b = static_cast<const uint8_t*>(o);
        tweakType = {get<float>(b, 0xa0), b[0xa4]};
        return &tweakType;
    }
    bool TargetEntity(uint32_t* id) override {  // the target actor's entity and its handle (+0x64)
        if (!f->wam->actorOf(s.object)) return false;
        *id = s.object;
        return true;
    }
    void LocationJoint(sk::TargetLocation&, uint32_t) override { unhosted("a target sub-location"); }
    // 0x29b9ef0: the state's anim event handlers; the host delivers the kick clip's events itself (Ported).
    void AddEventHandler(uint32_t, uint32_t, uint32_t) override {}
    void CushionerEnsure() override {}  // the CeilingCushioner (not hosted: CeilingCushion answers no change)
    bool PrevStateIs() override { return false; }  // the host has no HeroStateWebRushToMelee
    uint32_t TargetKey() override { return s.object; }  // (+0x8 & 0x7ff) << 20 | (+0xc & 0xfffff): the actor's handle
    // 0xbe0df0 / 0xfc2650: messages to the target's bot AI (its hit reaction states); a GTA ped's reaction is GTA's
    // (World::hitPed from the melee manager's hits).
    void TargetNotify(uint32_t, uint32_t, uint32_t) override {}
    void TargetMeleeStart(uint32_t, uint32_t) override {}
    void ArmDodgeToWall() override { f->armDodgeToWall(); }
    void VerticalAcquire(uint32_t, uint32_t) override {}  // [cache+0x228]: not hosted (VerticalOffset answers 0)
    void EnterNotify(uint32_t) override {}                 // [cache+0xa8] vf10: the hero's state-flag listener
    void MoverSetF5c8(float a, float b, float c) override {  // Mover_SetF5c8 0x3514e50: radians
        constexpr float kDegToRad = 0.017453292f;
        const float r[3] = {a * kDegToRad, b * kDegToRad, c * kDegToRad};
        std::memcpy(f->moverBytes + 0x5c8, r, sizeof r);
    }
    void SetMoverFlags(uint32_t bits) override {
        uint32_t v;
        std::memcpy(&v, f->moverBytes + 0x77c, 4);
        v |= bits;
        std::memcpy(f->moverBytes + 0x77c, &v, 4);
    }
    // 0x10bb290([cache+0xf0], config 4): HeroMoverManager +0xe50..+0xe64 and +0xe9f; their reader is not hosted.
    void MeleeConfig() override {}
    void MeleeActive() override {}  // HeroMoverManager +0xf30 = 1 (no reader hosted)
    void TargetLock(uint32_t, bool) override {}  // the character controller's target lock (no character collision)
    void ActorFlags(uint32_t) override {}        // CVCMoveData +0xa0 (no character controller on the host)
    void ActorRange(float) override {}           // CVCCollData +0x1bc
    void AnimEnter() override { f->graph->Restart(0); }  // anim +0x74 bits (no word on the host graph), 0x28cb150
    void UserRequest(uint32_t hash) override {  // 0xfbb0a0: kCombatLocation and user +0x124
        f->graph->SetTag(0x3b8958d4, hash);
        std::memcpy(reinterpret_cast<uint8_t*>(&f->wam->user()) + 0x124, &hash, 4);
    }
    void UserTarget(const Vec3& heading, uint32_t move, bool noStance) override {
        f->wam->userAttack(*f->graph, 0, reinterpret_cast<const uint8_t*>(&heading), move, noStance);
    }
    float MeleePredict(float, Vec3*) override { unhosted("the melee component's prediction (vf27)"); }
    void SetAnimTag(uint32_t name, uint32_t v) override { f->graph->SetTag(name, v); }
    void SetAnimFloat(uint32_t name, float v) override { f->graph->SetVar(name, v); }
    int32_t AnimRequest(uint32_t cls, float blend) override {
        requested = true;
        return int32_t(f->graph->Request(cls, blend));
    }
    void AnimRequestFailed(int32_t res) override {
        throw std::runtime_error("HostSwingKick: the hero graph refused the kick class (" + std::to_string(res) + ")");
    }
    void AnimRateCap(float v) override { f->graph->SetLayerTime(0, v); }  // 0x28ce660(anim, v, 0)
    Vec3 ClipRootTotal() override { return tun->root.back(); }        // 0x28cbcf0: the clip's whole root delta
    void RootCompRemove() override {}
    // The root component (0xb87e080): the host answers its motion from the clip (RootMotion, RootPoseT).
    uint32_t RootCompAdd(const sk::RootCompDesc&) override {
        return kCompHandle;
    }
    void RootCompAction(uint32_t) override {}
    void UserRootComp() override {}
    void RootCompClock(uint32_t) override {}
    void ConfigBegin() override {}
    void FillWindow(msm2::state::TransitionWindow& w) override {
        const msm2::animgraph::Instance* c = f->graph->Current(0);
        if (!c || c->cls->hash() != s.animClass) throw std::logic_error("HostSwingKick: the kick class is not playing");
        msm2::state::TransitionWindowClip clip{clipRange(0x3bff28c9), clipRange(0x74afcc3f), clipRange(0xcfa2c928),
                                               clipRange(0x07eff416), c->duration, {}};
        for (const auto& e : f->graph->EventsOf(*c, 0xad5d536a)) {  // AllowHeroTransitionEvent
            const auto* mask = e.ev->Field(0x6b90827d);
            if (!mask) throw std::logic_error("HostSwingKick: AllowHeroTransitionEvent without AllowedTransitions");
            clip.events.push_back({*mask, e.time});
        }
        msm2::state::TransitionWindowFill(w, &clip, false);
    }
    float clipRange(uint32_t key) {
        const msm2::animgraph::Instance* c = f->graph->Current(0);
        const auto e = f->graph->FirstEvent(*c, key);
        return e ? e->time : -1.0f;
    }
    float ConfigFloat(uint32_t key) override { return clipRange(key); }
    void RootCompWindow(float* start, float* end) override {
        *start = warpStart;
        *end = warpEnd;
    }
    bool ClipOffset(float t, Vec3* p) override {  // 0x28da300's 'sync' joint at t (+0x30): the clip's sync track
        *p = syncAt(t);
        return true;
    }
    void TargetHold(float) override { unhosted("0x1248fc0 (a target hold)"); }
    sk::MoveAnim anim{};
    sk::MoveAction action{};
    sk::MeleeStateType stateType{};
    sk::TweakSyncType tweakType{};
    template <class T> static T get(const void* p, size_t off) {
        T v;
        std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof v);
        return v;
    }
    uint32_t AnimTag(uint32_t name) override {
        if (name != 0x7e41973b) throw std::logic_error("HostSwingKick: unexpected anim tag");
        return tun->tag;
    }
    float WindupDamp() override { return tun->windupDamp; }
    void HuntTarget(uint32_t h) override { f->web->AimTarget(h, -1.0f, -1.0f); }  // 0xf3d8f0(h, handle, -1, -1)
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
    // HeroStateMeleeBase::vf13 0x12474f0: clears +0x454 bit 7 (the only state byte it changed in the recordings) and
    // ends the move ([cache+0x178] 0x10b81f0).
    void BaseExit() override {
        s.f454 &= 0x7f;
        f->web->MeleeExit();
        f->endMove();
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
    // STAND-IN for 0x36a0c00(root, clock, 0), the root component entry's joint 0 (KickLocator's +0x30): MSM2 answers
    // the kick joint in the root's frame facing back (dev/wamtgt-3: rows (-1, 0, 0), (0, 1, 0), (0, 0, -1)); its
    // position is the clip's sync joint as KickLocator answers it.
    Mat4 RootJoint() override {
        const Vec3 j = syncAt(std::fmax(time, s.endTime));
        Mat4 m{};
        m.r[0] = {-1.0f, 0.0f, 0.0f, 0.0f};
        m.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
        m.r[2] = {0.0f, 0.0f, -1.0f, 0.0f};
        m.r[3] = {j.x, j.y, j.z, 1.0f};
        return m;
    }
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

// The kick's start: TweakSyncLocal's reset vf10 0x1256200 and OnEnter vf11 0x1256340 on the request (with vf22..vf29,
// Begin vf27 among them) at clip time 0.
void HostSwingKick::start(const KickFrame& f, World& w) {
    Impl& m = *m_;
    if (m.live) throw std::logic_error("HostSwingKick::begin while a kick is active");
    m.frame(f, w);
    m.time = m.prevTime = 0.0f;
    m.playRate = 1.0f;
    m.requested = false;
    m.live = true;
    f.web->MeleeEnter();
}

void HostSwingKick::begin(const KickFrame& f, World& w, const msm2::state::MeleeData& d) {
    Impl& m = *m_;
    start(f, w);
    m.data = &d;
    m.moveFlags = m.wamMove().selector;
    sk::Reset(m.s, m);
    sk::Enter(m.s, d, kEnterGlobals, m);
    m.data = nullptr;
}

void HostSwingKick::beginRecorded(const KickFrame& f, World& w, std::span<const uint8_t> state, uint32_t moveFlags) {
    if (state.size() < sizeof(sk::TweakSync)) throw std::logic_error("HostSwingKick::beginRecorded: short state");
    start(f, w);
    m_->moveFlags = moveFlags;
    m_->requested = true;
    std::memcpy(&m_->s, state.data(), sizeof(sk::TweakSync));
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
uint32_t HostSwingKick::animClass() const { return m_->s.animClass; }
const sk::TweakSync& HostSwingKick::state() const { return m_->s; }
sk::TweakSync& HostSwingKick::state() { return m_->s; }
const KickTuning& HostSwingKick::tuning() const { return *m_->tun; }

}  // namespace msm2host
