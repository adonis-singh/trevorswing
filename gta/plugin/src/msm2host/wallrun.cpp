// HostWallRun (wallrun.h): the ported wall run over the host's hero, input, hunter and probe.
#include "wallrun.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "contour.h"

namespace msm2host {

namespace wr = msm2::wallrun;
using msm2::WallRunMove;

namespace {

constexpr uint32_t kJump = 0xd69724b0;
constexpr uint32_t kLoopClip = 0x3397cc6a;

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("wall run: ") + what + " is not reached on the host");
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

}  // namespace

std::unique_ptr<WallRunTuning> loadWallRunTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short wall run tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    auto u32 = [&] {
        uint32_t v;
        take(&v, 4);
        return v;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSWR0002", 8) != 0) throw std::runtime_error("bad wall run tuning magic " + path);
    auto t = std::make_unique<WallRunTuning>();
    take(&t->drv, sizeof t->drv);
    take(&t->req, sizeof t->req);
    take(&t->remote, sizeof t->remote);
    take(&t->mover, sizeof t->mover);
    take(&t->run, sizeof t->run);
    for (uint32_t n = u32(); n--;) {
        uint8_t sel[4];
        take(sel, 4);
        WallRunTuning::Speed& s = t->speed[{sel[0], sel[1]}];
        take(&s.a, sizeof s.a);
        take(&s.b, sizeof s.b);
    }
    for (uint32_t n = u32(); n--;) {
        uint8_t sel[4];
        take(sel, 4);
        take(&t->angle[sel[0]], sizeof(msm2::WallRunAngleConfig));
    }
    for (uint32_t n = u32(); n--;) {
        uint8_t which[4];
        take(which, 4);
        take(&t->engage[which[0]], sizeof(wr::WallRunEngageConfig));
    }
    take(&t->jump, sizeof t->jump);
    take(&t->assistant, sizeof t->assistant);
    take(&t->refreshPeriod, 4);
    take(&t->jumpTypeId, 4);
    for (uint32_t n = u32(); n--;) {
        const uint32_t hash = u32();
        wr::AnimClipInfo& c = t->clips[hash];
        take(&c.length, 4);
        take(&c.n_events, 4);
        take(c.events, sizeof c.events);
        take(c.range, sizeof c.range);
    }
    if (o != b.size()) throw std::runtime_error("trailing bytes in wall run tuning file " + path);
    // STAND-IN: no steering assistant targets on the host; +0x364 0 makes 0xf656a0 report none.
    t->assistant.f364 = 0.0f;
    return t;
}

struct HostWallRun::Impl final : wr::WallRunWorld,
                                 wr::WallRunExits,
                                 wr::WallRunExitCalls,
                                 wr::WallRunRemoteCalls,
                                 wr::WallRunEntryCalls,
                                 wr::WallJumpCalls,
                                 wr::WallRunJumpCalls {
    std::unique_ptr<WallRunTuning> t;
    WallProbeWorld pw;
    HostWallHunter hunter;
    HostWallProbe probe;
    HostContourWorld contour;
    alignas(16) WallRunMove d{};
    alignas(16) msm2::WallRunRemote remote{};
    msm2::WallRunMover mover{};
    alignas(16) msm2::WallRunProbe wprobe{};
    bool on = false;
    double enterTime = 0;
    // Clip player (STAND-IN for the anim graph): the clip last started and when.
    uint32_t clipHash = 0;
    float clipLength = 1.0f;
    double clipStart = 0;
    // This call's frame and host.
    const WallRunFrame* f = nullptr;
    WallRunHost* h = nullptr;
    // The entry's request, the receiver's move.
    bool requested = false;
    msm2::WallRunEnterRequest req{};
    Motion moved{};
    bool hasMove = false;

    Impl(const std::string& path, World& world, tslp::LedgeWorld& ledges)
        : t(loadWallRunTuning(path)), contour(ledges, t->mover.f70) {
        pw.world = &world;
        pw.laneDir = [this](const Vec3& n, float a) { return wr::Lane(n, a, 0, *this); };
    }

    void bind(const WallRunFrame& fr, WallRunHost& host) {
        f = &fr;
        h = &host;
        pw.actor = row(fr.hero, 3);
    }
    const msm2::state::TransitionManager& tm() const { return *f->tm; }
    void startClip(uint32_t hash, float length) {
        clipHash = hash;
        clipLength = length;
        clipStart = f->now;
    }
    void syncProbe() { std::memcpy(&wprobe, &probe.state(), sizeof(msm2::wallprobe::WallContourProbe)); }

    // WallRunWorld
    float TimeInState() override { return static_cast<float>(f->now - enterTime); }
    Vec3 Position() override { return row(f->hero, 3); }
    const Mat4* ActorMatrix() override { return &f->hero; }
    bool AssistLocked() override { return false; }
    std::vector<float> ResolverContacts() override { return {}; }
    const msm2::WallRunSteeringAssistant& SteeringAssistant() override { return t->assistant; }
    float Clock34588b0() override { unreachable("StateValue clock 0x34588b0"); }
    double Now() override { return f->now; }
    double Now6f8() override { return f->input->now(); }
    bool EntityClock(const uint32_t*, double* now) override {
        *now = f->now;
        return true;
    }
    bool CurrentClip(wr::AnimClip* c) override {
        if (!clipHash) return false;
        const float e = static_cast<float>(f->now - clipStart);
        c->hash = clipHash;
        c->length = clipLength;
        c->phase = clipHash == kLoopClip ? std::fmod(e, clipLength) / clipLength : std::fmin(e / clipLength, 1.0f);
        return true;
    }
    bool RequestClip(uint32_t hash, wr::AnimClipInfo* c) override {
        auto it = t->clips.find(hash);
        if (it == t->clips.end()) throw std::runtime_error("wall run clip " + std::to_string(hash) + " not in the snapshot");
        *c = it->second;
        startClip(hash, c->length);
        return true;
    }
    bool HasVolume() override { return false; }
    uint32_t VolumeAnim() override { unreachable("override volume"); }
    bool VolumeLimitsAngle() override { unreachable("override volume"); }
    float VolumeAngle() override { unreachable("override volume"); }
    uint8_t HeroA0() override { return 1; }
    uint8_t HeroA8() override { return 0; }
    float AnimTime() override {
        const float e = static_cast<float>(f->now - clipStart);
        return clipHash == kLoopClip ? std::fmod(e, clipLength) : std::fmin(e, clipLength);
    }
    // STAND-IN: the facing request is declined (the slerp toward the target runs instead).
    bool RequestFacing(Vec3*, const wr::FacingRequest&) override { return false; }
    float StateDt() override { return f->dt; }
    Vec3 RootMotion() override { unreachable("root motion 0x425ee0"); }
    float TimeInPhase() override { return AnimTime(); }  // STAND-IN: 0x3673d20 is the animation time here
    const msm2::WallRunAngleConfig& AngleConfig(uint8_t sel) override { return angle(sel); }
    const msm2::WallRunAngleConfig& LaneAngleConfig(uint8_t sel) override { return angle(sel); }
    const msm2::WallRunAngleConfig& angle(uint8_t sel) const {
        auto it = t->angle.find(sel);
        if (it == t->angle.end()) throw std::runtime_error("wall run angle config " + std::to_string(sel) + " not in the snapshot");
        return it->second;
    }
    Mat4 LaneCamera() override { return f->camera; }
    wr::LaneMarkup Markup() override { return {false, false, 0.0f}; }
    Vec3 ActorForward() override { return row(f->hero, 2); }
    bool ActionHeld(uint32_t hash) override { return f->input->analogAbove(hash, 0.0f); }
    bool AssistActive() override { return false; }
    bool AssistHeld() override { return false; }
    Vec3 StickWorld(float* mag, float* angle) override {
        const msm2::stick::Args a{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0xcf8dea56};
        float ang = angle ? *angle : 0.0f;
        const Vec3 v = f->input->stickWorld(a, mag, &ang, *f->inputHost);
        if (angle) *angle = ang;
        return v;
    }
    float InputQuery() override {
        const float x = f->input->axis(msm2::stick::kMoveX, 0.1f), y = f->input->axis(msm2::stick::kMoveY, 0.1f);
        return std::fmin(std::sqrt(y * y + x * x), 1.0f);
    }
    float VolumeStickFloor() override { unreachable("override volume"); }
    Mat4 CameraMatrix() override { return f->camera; }
    wr::CacheMarkup BackOffMarkup() override { return {false, 0}; }
    void WallInfo(const Vec3& n, const Vec3& v, const Vec3& dir) override { h->trackerWallInfo(n, v, dir); }
    double GameDt() override { return f->dt; }
    bool ReadSideRecord(wr::SideRecord*) override { return false; }
    Vec3 SideAxis() override { unreachable("side-step record"); }
    bool VolumeUpSpeed(float*) override { unreachable("override volume"); }
    void MoverClearFlag() override { mover.flags154 &= ~1u; }
    void MoverFeet(const Vec3&) override {}       // STAND-IN: HeroMoverManager feet
    void CameraPush(const Vec3&) override {}      // STAND-IN: no HeroCameraManager
    void CameraClearE64() override {}
    void SendMotion(const wr::WallRunMessage& m) override { wr::Receive(remote, m, *this); }
    bool CacheActionHeld(uint32_t hash) override { return ActionHeld(hash); }
    void AbilityLock() override { h->lock(true); }
    void CameraEnterFlags() override {}
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    void ProbeSetWall(const Vec3&, const Vec3& normal, const Vec3& disp) override { probe.setWall(normal, disp, false); }
    void Cache2d8Enter() override {}
    bool ManagerVelocity(Vec3* v) override {  // STAND-IN: near zero on every recorded call
        *v = {0.0f, 0.0f, 0.0f};
        return true;
    }
    uint8_t AssistSelector() override { return 0; }
    Vec3 MoverVelocity() override { return f->moverVel; }
    float WallInfoF128() override { return h->trackerF128(); }
    void ImpactSound() override {}
    void Cache2d8Mode() override {}
    Mat4 CameraEnter(const Vec3&) override { return f->camera; }
    void CameraSetE64() override {}
    float EnterWallInfo(const Vec3& n, const Vec3& v) override { return h->trackerEnterWallInfo(n, v); }
    wr::SpeedConfigs Configs(uint8_t sel0, uint8_t sel1) override {
        auto it = t->speed.find({sel0, sel1});
        if (it == t->speed.end())
            throw std::runtime_error("wall run speed configs " + std::to_string(sel0) + "/" + std::to_string(sel1) +
                                     " not in the snapshot");
        return {&it->second.a, &it->second.b, &t->run, &angle(sel0)};
    }
    float RefreshPeriod() override { return t->refreshPeriod; }
    void SendRefresh(float, uint8_t) override {}  // the receiver returns at once without a displacement

    // WallRunExits: the states the host runs are the wall jump's HeroStateJump; the others decline.
    bool TrySwim() override { return false; }
    bool TryWallRunJump(const Vec3& normal, const Vec3& velDir, float speed) override {
        const msm2::state::TransitionManager& m = tm();
        const wr::WallRunJumpTm j{tmGet<uint8_t>(m, 0x7c3), m.f7ff,  tmGet<Vec3>(m, 0x76c), m.f7d4, tmGet<Vec3>(m, 0x710),
                                  tmGet<uint8_t>(m, 0xb1e)};
        return wr::TransitionWallRunJump(j, normal, velDir, speed, *this);
    }
    bool TryWallRunLeap() override { return false; }
    bool TryPointLaunch() override { return false; }
    bool TryVent(const Vec3&) override { return false; }
    bool TryJump(const Vec3& velDir, const Vec3& normal, bool a, bool b) override {
        const msm2::state::TransitionManager& m = tm();
        const wr::WallJumpTm j{tmGet<Vec3>(m, 0x700), tmGet<Vec3>(m, 0x740), tmGet<Vec3>(m, 0x760), tmGet<Vec3>(m, 0x79c),
                               static_cast<uint32_t>(m.f7c0), m.f7d0, m.f7d4, m.f7ff};
        return wr::TransitionJump(j, velDir, normal, a, b, t->jumpTypeId, *this);
    }
    bool TryAnimToVaultable(const Vec3&, const Vec3&, const uint32_t&, const Vec3&) override { return false; }
    bool TryCornerSling(const Vec3&, const Vec3&, Vec3&) override { return false; }
    bool TryRun() override { return false; }
    bool TryIdle() override { return false; }
    bool Try7a0(const Vec3&) override { return false; }
    bool TryTopMount(const Vec3&, const Vec3&, float, bool) override { return false; }
    bool TryToLedge(const Vec3&, const Vec3&) override { return false; }
    bool TryAnimToWallRun(const Vec3&, const Vec3&, uint32_t, float, float) override { return false; }
    bool TryFallReact(const Vec3&, const Vec3&) override { return false; }
    bool TryTunnel() override { return false; }
    bool TryYankCollectible() override { return false; }
    bool TryWallRunMove(const Vec3&, const Vec3&, float) override { return false; }
    uint32_t Tm7c0() override { return static_cast<uint32_t>(tm().f7c0); }
    uint32_t Tm7d0() override { return tm().f7d0; }
    bool JumpButton() override { return false; }  // STAND-IN: 0x10569d0 (false on every recorded call)
    void JumpButtonConsume() override { unreachable("roll button consume"); }
    void ProbeCollect() override {
        probe.collect(pw);
        syncProbe();
    }
    void MoverVelocityWithPlatform() override {}
    float MoverF6e0() override { return f->moverHeight; }
    bool LaneJump() override { return false; }
    bool LaneJumpDodge() override { return false; }
    bool LedgeCheck() override { return false; }
    bool RequestCornerHook(const wr::WallRunCornerHookRequest&) override { return false; }
    bool RequestIdle(uint32_t, const Vec3&, const Vec3&, const Vec3&) override { return false; }
    bool PortalTarget(Vec3*, Vec3*) override { return false; }
    bool RequestPortal(const Vec3&, const Vec3&) override { unreachable("portal"); }

    // WallRunExitCalls
    void BaseExit() override {}
    void AbilityUnlock() override { h->lock(false); }
    void Cache2d8Exit() override {}
    void ClearD8870() override {}
    void MoverSetFlag(uint32_t bit) override { mover.flags154 |= bit; }
    void MoverClearFlag(uint32_t bit) override { mover.flags154 &= ~bit; }
    void ManagerExit(float) override {}
    void CameraExit() override {}
    void TrackerJumpBlend(float x) override { h->trackerJumpBlend(x); }
    void TrackerJumpExit() override { h->trackerJumpExit(); }
    void ExitSound() override {}

    // WallRunRemoteCalls
    void SetF21c(uint8_t) override {}
    // STAND-IN for 0x1420730: the clip switch only (the graph parameters, clip rate and sound are not run).
    void Anim(msm2::WallRunRemote& r) override {
        if (r.anim_hash && r.anim_hash != r.anim_cur) {
            r.anim_cur = r.anim_hash;
            if (r.anim_hash != clipHash) {
                auto it = t->clips.find(r.anim_hash);
                startClip(r.anim_hash, it == t->clips.end() ? 1.0f : it->second.length);
            }
        }
        if (!r.anim_first) r.anim_first = r.anim_cur;
        r.anim_started = 1;
        r.f1e3 = 0;
    }
    bool VolumeFacesWall() override { unreachable("override volume"); }
    void MoverMove(const Vec3& disp, const Vec3& facing) override {
        moved = {disp, facing};
        hasMove = true;
    }

    // WallRunEntryCalls
    const wr::WallRunEngageConfig& Config(int which) override {
        auto it = t->engage.find(which);
        if (it == t->engage.end()) throw std::runtime_error("wall run engage config " + std::to_string(which) + " not in the snapshot");
        return it->second;
    }
    bool ActorF31010() override { return h->trackerF3e4(); }
    bool AttachTest(const Vec3& dir, const Vec3& vel, bool b17, Vec3* point, Vec3* normal, uint32_t* handle) override {
        msm2::wallprobe::AttachHit hit{*point, *normal, *handle};
        const bool ok = hunter.attach(dir, vel, 3.0f, b17, &hit, pw);
        *point = hit.point;
        *normal = hit.normal;
        *handle = hit.entity;
        return ok;
    }
    void HunterDir2(Vec3* v) override { hunter.dir2(v); }
    void HunterDir(Vec3* v) override { hunter.dir(v); }
    const Mat4& ActorTransform() override { return f->hero; }
    bool Record(int, Vec3*) override { unreachable("wall crawl records"); }
    bool LaneMarkup() override { return false; }
    Vec3 Lane(const Vec3&, float, uint8_t) override { unreachable("lane markup"); }
    bool ValidateForSwing(const Vec3&, const Vec3&, const Vec3&) override { return true; }  // STAND-IN: 0x113e080
    void StampA40() override { tmSet<uint32_t>(*f->tm, 0xa40, f->frame); }
    bool VolumeAllows() override { return false; }
    bool RequestCrawlToWallRun(const Vec3&, const Vec3&, uint32_t, const Vec3&) override { unreachable("crawl to wall run"); }
    // The constructor 0x14204d0 and the base fields are the recorded request's; the setters 0x14140a0 /
    // 0x14206e0 store entity space, which is world space for the host's walls.
    bool RequestWallRun(const wr::WallRunEntryRequest& q) override {
        req = t->req;
        req.wall_ref = q.handle;
        req.point = q.point;
        req.normal = q.normal;
        req.vel_dir = q.up;
        req.anim_override = q.anim;
        req.timer238 = q.min_speed;
        req.anim_start = q.no_b4;
        req.anim_keep_clip = q.b5;
        req.cfg_sel1 = q.b11;
        reinterpret_cast<uint8_t*>(&req)[0x6c] = q.crawl;
        req.f2f0 = q.swing;
        req.reverse = q.wingsuit;
        requested = true;
        return true;
    }
    uint8_t RequesterE38() override { return 0; }
    void ConsumeJump() override { f->input->consume(kJump, 0.0f, 0, false); }

    // WallJumpCalls
    bool Pressed() override { return f->input->pressed(kJump, 0.2f); }
    const wr::WallJumpConfig& Config() override { return t->jump; }
    float HeroGravity() override { return h->heroGravity(); }
    bool PlatformVelocity(Vec3*) override { return false; }
    bool RequestJump(const msm2::state::FallData& j) override { return h->jump(j); }
    bool InputHeld() override { return false; }
    void Consume() override { f->input->consume(kJump, 0.0f, 0, false); }
    void ClearB48() override { f->tm->fb48 = 0; }

    // WallRunJumpCalls. The ledge contour is valid only with a LedgePathHunter (WallRunFrame::ledgeHunter);
    // the two requests are not hosted yet.
    float JumpWindow() override { return h->trackerF128(); }
    bool Pressed(float window) override { return f->input->pressed(kJump, window, false, true); }
    const msm2::wallprobe::ContourResult& LedgeContour() override {
        probe.collect(pw);
        syncProbe();
        return probe.state().contour[1].result;
    }
    void StampA44() override { tmSet<uint32_t>(*f->tm, 0xa44, f->frame); }
    bool TopCrest(const msm2::wallprobe::ContourResult&, float) override { unreachable("wall run top crest"); }
    uint32_t WallEntityKey() override { unreachable("wall run jump entity"); }
    bool RequestJump(const wr::WallRunJumpRequest&) override { unreachable("HeroStateWallRunJump"); }
};

HostWallRun::HostWallRun(const std::string& tuningPath, World& world, tslp::LedgeWorld& ledges)
    : m_(std::make_unique<Impl>(tuningPath, world, ledges)) {
    reset();
}
HostWallRun::~HostWallRun() = default;

void HostWallRun::reset() {
    Impl& m = *m_;
    m.d = m.t->drv;
    m.remote = m.t->remote;
    m.mover = m.t->mover;
    m.on = false;
    m.clipHash = 0;
    m.hunter.reset();
    m.probe.reset();
}

void HostWallRun::hunterFrame(const msm2::wallprobe::HunterInput& in, const msm2::wallprobe::HunterPose& pose) {
    Impl& m = *m_;
    m.pw.actor = row(in.actor, 3);
    m.hunter.frame(in, pose, m.pw);
}

bool HostWallRun::start(uint32_t flags, const Vec3* dir, uint32_t anim, float minSpeed, const WallRunFrame& f,
                        WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: start while in the wall run");
    m.bind(f, h);
    const msm2::state::TransitionManager& t = *f.tm;
    wr::WallRunEntryInput in{};
    in.f7c0 = static_cast<uint32_t>(t.f7c0);
    in.f7d4 = t.f7d4;
    in.dir = tmGet<Vec3>(t, 0x784);
    in.vel = t.heroVel;
    in.wall_dir = tmGet<Vec3>(t, 0x700);
    in.pos = tmGet<Vec3>(t, 0x710);
    in.cam_x = tmGet<float>(t, 0x740);
    in.cam_z = tmGet<float>(t, 0x748);
    in.lane_angle = tmGet<float>(t, 0x7e0);
    in.f7ff = t.f7ff;
    in.f802 = t.f802;
    in.up_override = tmGet<Vec3>(t, 0xb04);
    in.min_speed = tmGet<float>(t, 0xb10);
    in.g181c = 0.04f;
    in.g1820 = 0.02f;
    m.requested = false;
    if (!wr::TransitionWallRun(in, flags, dir, anim, minSpeed, m) || !m.requested) return false;
    m.on = true;
    m.enterTime = f.now;
    m.syncProbe();
    wr::OnEnter(m.d, m.req, m);
    return true;
}

bool HostWallRun::check(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run: check outside the wall run");
    m.bind(f, h);
    m.syncProbe();
    if (!wr::CheckTransitions(m.d, m.wprobe, m, m)) return false;
    wr::OnExit(m.d, true, m);
    m.on = false;
    return true;
}

HostWallRun::Motion HostWallRun::motion(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run: motion outside the wall run");
    m.bind(f, h);
    m.syncProbe();
    m.hasMove = false;
    wr::Motion(m.d, m.wprobe, m.mover, m.Configs(m.d.cfg_sel0, m.d.cfg_sel1), f.dt, m);
    if (!m.hasMove) throw std::logic_error("wall run: Motion sent no displacement");
    return m.moved;
}

void HostWallRun::batch(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    m.bind(f, h);
    wr::Batch(m.d, m);
}

void HostWallRun::probeFrame(const WallRunFrame& f) {
    Impl& m = *m_;
    m.pw.actor = row(f.hero, 3);
    msm2::wallprobe::WallBasis b{};
    b.active = m.on;
    b.up = m.on ? m.d.vel_dir : Vec3{0.0f, 1.0f, 0.0f};
    b.rawNormal = m.d.normal;
    b.offset = m.on ? m.d.disp : Vec3{0.0f, 0.0f, 0.0f};
    m.probe.frame(b, f.dt, m.pw);
    m.contour.setHunter(f.ledgeHunter);
    m.probe.contours(m.pw, m.contour);
}

bool HostWallRun::active() const { return m_->on; }
const WallRunMove& HostWallRun::driver() const { return m_->d; }
const HostWallHunter& HostWallRun::hunter() const { return m_->hunter; }
HostWallHunter& HostWallRun::hunter() { return m_->hunter; }
WallProbeWorld& HostWallRun::probeWorld() { return m_->pw; }
const HostWallProbe& HostWallRun::probe() const { return m_->probe; }

}  // namespace msm2host
