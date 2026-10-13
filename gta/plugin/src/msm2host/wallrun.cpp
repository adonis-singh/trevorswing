// HostWallRun (wallrun.h): the ported wall run over the host's hero, input, hunter and probe.
#include "actor_events.h"
#include "coll_answer.h"
#include "wallrun.h"

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "camera.h"
#include "contour.h"
#include "graph_facing.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "msm2/wallrun_assist.h"
#include "msm2/wallrun_idle.h"
#include "msm2/wallrun_innercorner.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "wallrun_animentry.h"
#include "wallrun_animto.h"
#include "wallrun_cornerhook.h"
#include "wallrun_cornersling.h"
#include "wallrun_rangedentry.h"
#include "wallrun_leap.h"
#include "wallrun_topmount.h"
#include "webropes.h"

namespace msm2host {

namespace ag = msm2::animgraph;
namespace wr = msm2::wallrun;
using msm2::sf;
using msm2::WallRunMove;

namespace {

constexpr uint32_t kJump = 0xd69724b0;
constexpr uint32_t kStartWebLine = 0xc2b52c3b, kStopWebLine = 0x430d2232;
constexpr uint32_t kRollButton = 0x5f911068;  // 0x1138710 / 0x1136bc0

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
    if (std::memcmp(magic, "TSWR0008", 8) != 0) throw std::runtime_error("bad wall run tuning magic " + path);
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
    take(&t->refreshPeriod, 4);
    take(&t->jumpTypeId, 4);
    take(&t->jumpDrv, sizeof t->jumpDrv);
    take(&t->jumpReq, sizeof t->jumpReq);
    take(&t->jumpProc, sizeof t->jumpProc);
    take(&t->reentryReq, sizeof t->reentryReq);
    take(&t->toLedgeDrv, sizeof t->toLedgeDrv);
    take(&t->toLedgeProc, sizeof t->toLedgeProc);
    take(&t->toLedgeTypeId, 4);
    take(&t->cornerSling, sizeof t->cornerSling);
    t->sync.resize(u32());
    take(&t->syncFps, 4);
    take(t->sync.data(), t->sync.size() * sizeof(Vec3));
    if (o != b.size()) throw std::runtime_error("trailing bytes in wall run tuning file " + path);
    return t;
}

struct HostWallRun::Impl final : wr::WallRunWorld,
                                 wr::WallRunExits,
                                 wr::WallRunExitCalls,
                                 wr::WallRunRemoteCalls,
                                 wr::WallRunAnimCalls,
                                 wr::WallRunToCrawlCalls,
                                 wr::WallRunEntryCalls,
                                 wr::WallJumpCalls,
                                 wr::WallRunJumpCalls,
                                 wr::WallRunJumpLocalCalls,
                                 wr::WallRunJumpRemoteCalls,
                                 WallRunAnimToHost,
                                 WallRunLeapHost,
                                 WallRunCornerHost,
                                 WallRunTopMountHost {
    std::unique_ptr<WallRunTuning> t;
    SwingAnim& anim;
    ag::Graph& graph;
    WallProbeWorld pw;
    HostWallHunter hunter;
    HostWallProbe probe;
    HostContourWorld contour;
    HostPredict predictor;
    alignas(16) WallRunMove d{};
    alignas(16) msm2::WallRunRemote remote{};
    msm2::WallRunMover mover{};
    // The mover image the predictor reads: MoverStandard up to +0x460 (platform clamp off).
    uint8_t predMover[0x470] = {};
    alignas(16) msm2::WallRunProbe wprobe{};
    alignas(16) wr::WallRunJumpLocal jd{};
    alignas(16) wr::WallRunJumpRemote jp{};
    bool on = false;
    bool jumping = false;
    bool jumpEvents = false, jumpEventsLive = false;
    double enterTime = 0;
    // This call's frame and host.
    const WallRunFrame* f = nullptr;
    WallRunHost* h = nullptr;
    HostCamera& cam() { return *f->heroCamera; }
    // HeroCameraManager +0x13c = back, u16 +0x148 = on.
    void cameraBack(const Vec3& back, uint16_t on) {
        std::memcpy(cam().managerBytes() + 0x13c, &back, sizeof back);
        std::memcpy(cam().managerBytes() + 0x148, &on, sizeof on);
    }
    void cameraBackClear() { std::memset(cam().managerBytes() + 0x13c, 0, 0xc); }
    void cameraEnterFlags() {
        cam().targetState().src.flags |= 0x80;
        cam().targetMode(1, 2);
    }
    // The entry's or re-entry's request, the jump's request, the receiver's move.
    bool requested = false;
    const WallRunStart* seed = nullptr;  // only while requestSeeded runs the transition
    msm2::WallRunEnterRequest req{};
    bool jumpRequested = false;
    wr::WallRunJumpEnterRequest jreq{};
    Motion moved{};
    bool hasMove = false;
    // requestFromCrawl's corner hunter and output while its TransitionWallRun runs.
    msm2::wallcorner::Hunter* corner = nullptr;
    CrawlToWallRun* crawl = nullptr;
    // The state the crawl's ToWallRun requested (crawlTopMount, crawlToLedge, crawlAnimToWallRun) for enterFromCrawl.
    enum class CrawlRequest { None, TopMount, ToLedge, AnimTo } crawlRequest = CrawlRequest::None;
    // probeBasis() for the next probeFrame().
    bool otherBasis = false;
    msm2::wallprobe::WallBasis basis{};
    HostWallRunAnimTo animTo;
    HostWallRunAnimEntry animEntry;
    HostWallRunLeap leap;
    HostWallRunCornerHook cornerHook;
    HostWallRunCornerSling cornerSling;
    HostWallRunTopMount topMount;
    HostWallRunRangedEntry rangedEntry;
    // Hero::WallRunSteeringAssistant (component 0xb1f4dc0): reset at mode entry; phase 0 in hunterFrame (before the
    // hero states), phase 3 in probeFrame (after them; testset wallrun_assist_replay: the reads in Motion see phase 0's
    // collect and the driver as the previous frame's batch left it). Its sweeps resolve at issue time over
    // World::sweep and are collected the next frame.
    alignas(16) msm2::WallRunSteeringAssistant assist{};
    bool assistPhase0 = true, assistPhase3 = true;  // in the phase batches (0x29ba130 / 0x29ba9f0)
    bool assistWall = false;                        // HeroMacroState bit 4 at the last phase 3
    struct AssistSweep {
        uint32_t handle;
        bool hit;
        Vec3 pos, normal;
    };
    std::vector<AssistSweep> assistSweeps;  // the last phase 3's
    uint32_t assistHandle = 0;
    struct AssistHost;
    struct InnerCornerHost;

    Impl(const std::string& path, World& world, tslp::LedgeWorld& ledges, SwingAnim& a)
        : t(loadWallRunTuning(path)), anim(a), graph(a.heroGraph()), contour(ledges, t->mover.f70), animTo(a, *t),
          animEntry(a, *t), leap(a, *t), cornerHook(a, *t), cornerSling(a, *t), topMount(a, ledges),
          rangedEntry(a, world, *t) {
        pw.world = &world;
        pw.laneDir = [this](const Vec3& n, float a) { return wr::Lane(n, a, 0, *this); };
    }

    void bind(const WallRunFrame& fr, WallRunHost& host) {
        f = &fr;
        h = &host;
        pw.actor = row(fr.hero, 3);
    }
    const msm2::state::TransitionManager& tm() const { return *f->tm; }
    // HeroStateWallRunMove's processor activation and OnEnter 0x141fbd0 (its base's mover flags), the driver's
    // activation and OnEnter. The host has no entity handle for the anim stage clock; EntityClock ignores it.
    void enterMove() {
        const ag::Instance* in = graph.Current(0);
        wr::ActivateRemote(remote, in ? in->cls->hash() : 0, uint32_t(graph.VarInt(0xbcb74ebf)));
        wallRunMoverFlags(*f, true);
        wr::Activate(d, 0, mover.flags154, *this);
        wr::OnEnter(d, req, *this);
    }
    void syncProbe() { std::memcpy(&wprobe, &probe.state(), sizeof(msm2::wallprobe::WallContourProbe)); }

    // WallRunWorld
    float TimeInState() override { return static_cast<float>(f->now - enterTime); }
    Vec3 Position() override { return row(f->hero, 3); }
    const Mat4* ActorMatrix() override { return &f->hero; }
    bool AssistLocked() override { return (tm().f7ff >> 5) & 1; }  // 0x1138980: TM +0x7ff bit 5
    std::vector<float> ResolverContacts() override { return {}; }
    const msm2::WallRunSteeringAssistant& SteeringAssistant() override { return assist; }
    float Clock34588b0() override { unreachable("StateValue clock 0x34588b0"); }
    double Now() override { return f->now; }
    double Now6f8() override { return f->input->now(); }
    bool EntityClock(const uint32_t*, double* now) override {
        *now = f->now;
        return true;
    }
    bool CurrentClip(wr::AnimClip* c) override {
        const ag::Instance* in = graph.Current(0);
        if (!in) return false;
        *c = {in->cls->hash(), in->duration, in->phase};
        return true;
    }
    // 0x1424b40's probe instance: its duration, the times of its first four events 0x3bff28c9 (0x3256bd0) and
    // the ranges (EntityConfig_Range 0x3257000: the first event of the key, -1 without one).
    bool RequestClip(uint32_t hash, wr::AnimClipInfo* c) override {
        const ag::Instance& in = graph.Probe(hash);
        c->length = in.duration;
        const std::vector<ag::Graph::Event> ev = graph.EventsOf(in, 0x3bff28c9);
        c->n_events = uint32_t(std::min<size_t>(ev.size(), 4));
        for (uint32_t i = 0; i < c->n_events; i++) c->events[i] = ev[i].time;
        const uint32_t keys[4] = {0x54638a5f, 0x3889fb34, 0x39f3330f, 0x4e54fa8f};
        for (int i = 0; i < 4; i++) {
            const auto e = graph.FirstEvent(in, keys[i]);
            c->range[i] = e ? e->time : -1.0f;
        }
        return true;
    }
    bool HasVolume() override { return false; }
    uint32_t VolumeAnim() override { unreachable("override volume"); }
    bool VolumeLimitsAngle() override { unreachable("override volume"); }
    float VolumeAngle() override { unreachable("override volume"); }
    uint8_t HeroA0() override { return 1; }
    uint8_t HeroA8() override { return 0; }
    float AnimTime() override { return graph.LayerTime(0); }
    bool RequestFacing(Vec3* facing, const wr::FacingRequest& r) override {
        GraphFacing w{anim, graph, f->hero, f->dt};
        return msm2::anim::RequestFacing(r, facing, w);
    }
    float StateDt() override { return f->dt; }
    // 0x425ee0([cache+0x50], buf) copies the graph's frame motion record +0x538 (0x68 bytes); buf +0x14 is its
    // translation +0x54c (graph_facing.h Layer0FrameRoot, as the top mount's RootStep and Run's graphSide).
    Vec3 RootMotion() override { return Layer0FrameRoot(anim, graph).t; }
    float TimeInPhase() override { return graph.LayerTime(0); }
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
    // 0x1138d30: game setting 0x59 == 1 (0xb6c9270); the host has no settings table and runs it off, as every
    // recorded session (wrx_assist_d30 0 on every call).
    bool AssistActive() override { return false; }
    bool AssistHeld() override { return tm().f802 >> 7; }  // 0x1138df0: TM +0x802 bit 7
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
    void WallInfo(const Vec3& n, const Vec3& v, const Vec3& dir) override { h->trackerWallInfo(n, v, &dir); }
    double GameDt() override { return f->dt; }
    bool ReadSideRecord(wr::SideRecord*) override { return false; }
    Vec3 SideAxis() override { unreachable("side-step record"); }
    bool VolumeUpSpeed(float*) override { unreachable("override volume"); }
    void MoverClearFlag() override { mover.flags154 &= ~1u; }
    void MoverFeet(const Vec3& v) override { wallRunFeet(*f, v); }
    void CameraPush(const Vec3& v) override { cameraBack(v, 0); }
    void CameraClearE64() override { cam().controller().swingcam.aim_off = 0; }
    void SendMotion(const wr::WallRunMessage& m) override { wr::Receive(remote, m, *this); }
    bool CacheActionHeld(uint32_t hash) override { return ActionHeld(hash); }
    void AbilityLock() override { h->lock(true); }
    void CameraEnterFlags() override { cameraEnterFlags(); }
    uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    void ProbeSetWall(const Vec3&, const Vec3& normal, const Vec3& disp) override { probe.setWall(normal, disp, false); }
    void Cache2d8Enter() override {}
    bool ManagerVelocity(Vec3* v) override {
        *v = wallRunManagerLift(*f);
        return true;
    }
    uint8_t AssistSelector() override { return (tm().f7ff >> 2) & 1; }  // 0x11389b0: TM +0x7ff bit 2
    Vec3 MoverVelocity() override { return f->moverVel; }
    float WallInfoF128() override { return h->trackerF128(); }
    void ImpactSound() override { sendActorEvent(0x70e48e0e); }  // HeroWallRunImpactEvent
    void Cache2d8Mode() override {}
    // 0x1060790's direction request (camera mover +0x240) is read only by the mover's activation vf12 0x999960, which
    // the host never runs (the hero camera stays active), and CameraExit clears it.
    Mat4 CameraEnter(const Vec3&) override { return f->camera; }
    void CameraSetE64() override { cam().controller().swingcam.aim_off = 1; }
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
    // 0x1422439: data {+0x18 1, +0x19 1} (0x1422418..0x1422421).
    bool TrySwim() override {
        uint8_t data[0x20] = {};
        data[0x18] = data[0x19] = 1;
        return h->swim(0x7855324c, false, data);
    }
    bool TryWallRunJump(const Vec3& normal, const Vec3& velDir, float speed) override {
        const msm2::state::TransitionManager& m = tm();
        const wr::WallRunJumpTm j{tmGet<uint8_t>(m, 0x7c3), m.f7ff,  tmGet<Vec3>(m, 0x76c), m.f7d4, tmGet<Vec3>(m, 0x710),
                                  tmGet<uint8_t>(m, 0xb1e)};
        return wr::TransitionWallRunJump(j, normal, velDir, speed, *this);
    }
    bool TryWallRunLeap() override { return leap.request(*this); }
    bool TryPointLaunch() override { return h->pointLaunch(0x4000); }
    bool TryVent(const Vec3&) override { return false; }
    bool TryJump(const Vec3& velDir, const Vec3& normal, bool a, bool b) override {
        const msm2::state::TransitionManager& m = tm();
        const wr::WallJumpTm j{tmGet<Vec3>(m, 0x700), tmGet<Vec3>(m, 0x740), tmGet<Vec3>(m, 0x760), tmGet<Vec3>(m, 0x79c),
                               static_cast<uint32_t>(m.f7c0), m.f7d0, m.f7d4, m.f7ff};
        return wr::TransitionJump(j, velDir, normal, a, b, t->jumpTypeId, *this);
    }
    bool TryAnimToVaultable(const Vec3&, const Vec3&, const uint32_t&, const Vec3&) override { return false; }
    bool TryCornerSling(const Vec3& velDir, const Vec3& dir, Vec3& sling) override {
        return cornerSling.request(velDir, dir, sling, (tm().f7c0 >> 25) & 1, tmGet<Vec3>(tm(), 0x760), *this);
    }
    // +0x70 TransitionRun(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0)
    bool TryRun() override {
        return h->run({1, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f});
    }
    // +0x68 TransitionIdle(0, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0)
    bool TryIdle() override {
        return h->idle({false, false, false, false, 0xffffffff, nullptr, 1.0f, false, false, false, false, 0.0f, false});
    }
    bool Try7a0(const Vec3&) override { return false; }
    bool TryTopMount(const Vec3&, const Vec3& velDir, float speed, bool low) override {
        return topMount.tryTopMount(velDir, speed, low, *this);
    }
    bool TryToLedge(const Vec3& normal, const Vec3& velDir) override {
        tl.requested = false;
        return wr::TransitionWallRunToLedge(normal, velDir, t->toLedgeTypeId, tl) && tl.requested;
    }
    bool TryAnimToWallRun(const Vec3& normal, const Vec3& velDir, uint32_t handle, float speed, float) override {
        return animTo.request(tmGet<Vec3>(tm(), 0x710), normal, velDir, handle, speed, *this);
    }
    bool TryFallReact(const Vec3&, const Vec3&) override { return false; }
    bool TryTunnel() override { return false; }
    bool TryYankCollectible() override { return false; }
    bool TryWallRunMove(const Vec3& normal, const Vec3& velDir, float runDist) override;
    uint32_t Tm7c0() override { return static_cast<uint32_t>(tm().f7c0); }
    uint32_t Tm7d0() override { return tm().f7d0; }
    bool JumpButton() override { return f->input->tapped(kRollButton, 0.2f, 0.33f); }
    void JumpButtonConsume() override { f->input->consume(kRollButton, 0.0f, 0, false); }
    void ProbeCollect() override {
        probe.collect(pw);
        syncProbe();
    }
    void MoverVelocityWithPlatform() override {}
    float MoverF6e0() override { return f->moverHeight; }
    bool LaneJump() override { return false; }
    bool LaneJumpDodge() override { return false; }
    bool LedgeCheck() override { return wr::TryWallCrawlTransition(d, *this); }
    bool RequestCornerHook(const wr::WallRunCornerHookRequest& q) override {
        cornerHook.request(q);
        return true;
    }
    bool PortalTarget(Vec3*, Vec3*) override { return false; }
    bool RequestPortal(const Vec3&, const Vec3&) override { unreachable("portal"); }

    // WallRunToCrawlCalls (ActorPosition is the jump's)
    bool LedgePoint(Vec3* p) override {
        const bool ok = probe.ledgePoint(pw, p);
        syncProbe();
        return ok;
    }
    void QueryBegin() override {}
    void QueryEnd() override {}
    bool SphereHit(const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit hit{};
        return coll::sweep(*pw.world, from, to, radius, coll::presetMask(3), hit);
    }
    bool TransitionWallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& velDir) override {
        return h->wallCrawl(point, normal, handle, velDir);
    }

    // WallRunExitCalls
    void BaseExit() override {}
    void AbilityUnlock() override { h->lock(false); }
    void Cache2d8Exit() override {}
    void ClearD8870() override {}
    void MoverSetFlag(uint32_t bit) override { mover.flags154 |= bit; }
    void MoverClearFlag(uint32_t bit) override { mover.flags154 &= ~bit; }
    void ManagerExit(float t) override { wallRunManagerExit(*f, t); }
    // 0x1060790(c, &zero): see CameraEnter.
    void CameraExit() override {
        cam().targetState().src.flags &= 0x5f;
        cameraBackClear();
    }
    void TrackerJumpBlend(float x) override { h->trackerJumpBlend(x); }
    void TrackerJumpExit() override { h->trackerJumpExit(); }
    void ExitSound() override { sendActorEvent(0x9d2744ef); }

    // WallRunRemoteCalls
    void SetF21c(uint8_t) override {}
    void Anim(msm2::WallRunRemote& r) override { wr::ReceiverAnim(r, *this); }

    // WallRunAnimCalls
    void Restart() override { graph.Restart(0); }
    void SetVar(uint32_t hash, float v) override { graph.SetVar(hash, v); }
    void SetVarInt(uint32_t hash, int32_t v) override { graph.SetVarInt(hash, v); }
    bool VolumeSpring(float*, float*, float*, float*, float*) override { return false; }
    bool Request(uint32_t anim) override { return graph.HandleInstance(graph.Request(anim, -1.0f)); }
    void SetInstanceFlag(uint32_t hash) override { graph.SetInstanceFlag(hash); }
    // STAND-IN: WallRunOnEvent 0xd6f66c29 (an EventBase) is not posted; its listeners are registered by data.
    void ClipMessage(uint8_t) override {}
    // 0x28cc530: |root translation of layer 0's instance over 0..duration - 1e-4| / duration (0x28d79e0); 0
    // without an instance or with a duration <= 1e-4.
    float RootSpeed() override {
        const ag::Instance* in = graph.Current(0);
        if (!in) return 0.0f;
        const sf d = in->duration;
        const Vec3 p = anim.rootMotion(*in, 0.0f, float(fmin_sse(d - sf(0.0001f), sf(1e6f)))).t;
        const sf x = p.x, y = p.y, z = p.z;
        const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
        const sf k = sf(1.0f) / m;
        const sf xs = x * k, ys = y * k, zs = z * k;
        const sf len = sf(0.0f) < m ? sqrt_ss((ys * ys + xs * xs) + zs * zs) * m : sf(0.0f);
        return d > sf(0.0001f) ? float(len / d) : 0.0f;
    }
    void SetRate(float rate) override { graph.SetRate(rate, 0); }
    bool VolumeFacesWall() override { unreachable("override volume"); }
    void MoverMove(const Vec3& disp, const Vec3& facing) override {
        moved = {disp, facing};
        hasMove = true;
    }

    // WallRunAnimToHost (TimeInState, CacheActionHeld, StickWorld, ProbeSetWall, MoverMove, TryJump and
    // RequestWallRun are the wall states')
    const WallRunFrame& Frame() override { return *f; }
    WallRunHost& Host() override { return *h; }
    World& RayWorld() override { return *pw.world; }
    const msm2::wallprobe::JumpHunt& Hunt() override {
        probe.collect(pw);
        syncProbe();
        return probe.state().hunt;
    }
    const msm2::WallRunProbe& WallProbe() override { return wprobe; }
    void MoverAnimFlag(bool set) override {
        if (set)
            mover.flags154 |= 1u;
        else
            mover.flags154 &= ~1u;
    }

    // WallRunLeapHost (Frame, Host, LedgeContour and MoverMove are the AnimToWallRun host's and the jump's)
    wr::WallRunLeapTm LeapTm() override {
        return {static_cast<uint32_t>(tm().f7c0), tmGet<Vec3>(tm(), 0x760), tm().f7d4};
    }
    bool LeapPressed() override { return f->input->pressed(kJump, 0.2f); }
    void LeapConsume() override { f->input->consume(kJump, 0.0f, 0, false); }
    bool LeapTarget(Vec3* point, Vec3* normal, uint32_t* handle) override {
        const bool ok = probe.leapTarget(pw, point, normal, handle);
        syncProbe();
        return ok;
    }
    bool LeapWallRun() override;

    // WallRunCornerHost (Frame, Host, TimeInState and MoverMove are the hosts' above)
    bool WallRunFrom(uint32_t flags) override;
    HostWallHunter& Hunter() override { return hunter; }

    // WallRunTopMountHost (Frame, Host, RayWorld and MoverMove are the hosts' above)
    const msm2::wallprobe::ContourResult& TopContour() override {
        probe.collect(pw);
        syncProbe();
        return probe.state().contour[0].result;
    }
    uint64_t ResolveLedge(uint32_t id) override { return contour.resolve(id); }

    // WallRunEntryCalls
    const wr::WallRunEngageConfig& Config(int which) override {
        auto it = t->engage.find(which);
        if (it == t->engage.end()) throw std::runtime_error("wall run engage config " + std::to_string(which) + " not in the snapshot");
        return it->second;
    }
    bool ActorF31010() override { return h->trackerF3e4(); }
    bool AttachTest(const Vec3& dir, const Vec3& vel, bool b17, Vec3* point, Vec3* normal, uint32_t* handle) override {
        if (seed) {
            *point = seed->point;
            *normal = seed->normal;
            *handle = 0;
            return true;
        }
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
    bool Record(int i, Vec3* p) override {
        const msm2::wallcorner::Record& r = msm2::wallcorner::record(*corner, i, f->frame);
        if (!r.firstHit) return false;
        *p = r.hit0;
        return true;
    }
    bool LaneMarkup() override { return false; }
    // 0x1423c00's last argument (1 here, 0 in the wall run) is only read with a lane markup record, which the host
    // has none of (Markup()).
    Vec3 Lane(const Vec3& n, float angle, uint8_t sel) override { return wr::Lane(n, angle, sel, *this); }
    struct SwingWallCheck final : wr::SwingWallCheckCalls {
        Impl& m;
        explicit SwingWallCheck(Impl& i) : m(i) {}
        bool SwingAnchor(Vec3* anchor) override {
            if (!m.f->swinging) return false;
            *anchor = m.f->swingAnchor;
            return true;
        }
        bool HasHunter() override { return m.f->ledgeHunter != nullptr; }
        bool HunterQuery(const msm2::wallprobe::LedgeQuery& q, msm2::wallprobe::LedgeHit* hit) override {
            m.contour.setHunter(m.f->ledgeHunter);
            return msm2::wallprobe::query(q, 1, m.contour, nullptr, 0, hit);
        }
        void FromHit(msm2::ledge::Entry& e, const msm2::wallprobe::LedgeHit& h) override { m.contour.from_hit(e, h); }
        bool Sweep(const Vec3& from, const Vec3& to, float radius, Vec3* hit) override {
            coll::Hit r{};
            if (!coll::sweep(*m.pw.world, from, to, radius, coll::presetMask(15), r)) return false;
            *hit = r.pos;
            return true;
        }
    } swingWall{*this};
    bool ValidateForSwing(const Vec3& point, const Vec3& normal, const Vec3& vel) override {
        return wr::ValidateWallRunPositionForSwing(tmGet<Vec3>(*f->tm, 0x710), point, normal, vel, swingWall);
    }
    void StampA40() override { tmSet<uint32_t>(*f->tm, 0xa40, f->frame); }
    bool VolumeAllows() override { return false; }
    bool RequestCrawlToWallRun(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& up) override {
        *crawl = {point, normal, handle, up};
        return true;
    }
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

    // WallRunJumpCalls. The ledge contour is valid only with a LedgePathHunter (WallRunFrame::ledgeHunter).
    float JumpWindow() override { return h->trackerF128(); }
    bool Pressed(float window) override { return f->input->pressed(kJump, window, false, true); }
    const msm2::wallprobe::ContourResult& LedgeContour() override {
        probe.collect(pw);
        syncProbe();
        return probe.state().contour[1].result;
    }
    void StampA44() override { tmSet<uint32_t>(*f->tm, 0xa44, f->frame); }
    bool TopCrest(const msm2::wallprobe::ContourResult& c, float speed) override {
        float t;
        std::memcpy(&t, &c.x4, 4);
        return h->topCrest(uint32_t(contour.resolve(c.id)), t, c.x8 != 0, speed);
    }
    uint32_t WallEntityKey() override { return 0; }  // the host's walls are not entities
    // The constructor 0x141a320's bytes are the recorded request's; 0x14140a0 / 0x141a690 store entity space,
    // which is world space for the host's walls.
    bool RequestJump(const wr::WallRunJumpRequest& q) override {
        jreq = t->jumpReq;
        jreq.wall_ref = q.handle;
        jreq.point = q.point;
        jreq.normal = q.normal;
        jreq.vel = q.vel;
        jreq.anim = q.anim;
        jreq.grav = q.f58;
        jreq.grav_down = q.f58;
        jumpRequested = true;
        return true;
    }

    // WallRunJumpLocalCalls
    const wr::WallRunJumpRemote& Remote() override { return jp; }
    const wr::WallRunJumpRemote& RemoteComponent() override { return jp; }
    float FrameRate() override { return kMsm2FrameRate; }
    // 0x3673dc0(this, 0): the hero graph's +0xa0 bit 0 (set on the host) selects +0xa8 bit 0, layer 0's clip ended.
    bool InPhase() override { return graph.NearEnd(0.0f, 0); }
    bool Fall() override { return h->fall({0.0f, 0.0f, 0.0f}); }
    void CameraJumpEnter() override {
        cam().controller().swingcam.aim_height_on = 0;
        cameraBack(msm2::camera::HeroCameraTarget_Offset(cam().targetState(), f->cameraTarget->matrix()), 1);
    }
    uint64_t MessageDesc(const char*) override { return 0; }
    void CameraJumpExit() override {
        cam().controller().swingcam.aim_height_on = 1;
        cameraBackClear();
    }
    void SendJumpAction(const Vec3& disp, const Vec3& forward, float grav) override {
        wr::JumpProcReceive(jp, {disp, forward, grav}, *this);
    }
    // The constructor 0x14204d0's bytes are the recorded re-entry's.
    bool RequestWallRun(const wr::WallRunReentry& q) override {
        req = t->reentryReq;
        req.wall_ref = q.handle;
        req.point = q.point;
        req.normal = q.normal;
        req.vel_dir = q.vel_dir;
        req.speed = q.speed;
        req.min_speed = q.min_speed;
        req.anim_override = q.anim_override;
        req.timer238 = q.timer238;
        req.anim_start = q.anim_start;
        req.anim_keep_clip = q.anim_keep_clip;
        reinterpret_cast<uint8_t*>(&req)[0x6a] = q.f6a;
        reinterpret_cast<uint8_t*>(&req)[0x6c] = q.f6c;
        req.f2f2 = q.f2f2;
        req.flatten = q.flatten;
        req.f2f0 = q.f2f0;
        req.reverse = q.reverse;
        requested = true;
        return true;
    }

    // WallRunJumpRemoteCalls
    void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
    void MoverFlagsSet() override { wallRunMoverFlags(*f, true); }
    void MoverFlagsClear() override { wallRunMoverFlags(*f, false); }
    void MoverWallDetach() override {}
    void ExitA8() override {}
    void WallInfo(const Vec3& n, const Vec3& v) override { h->trackerWallInfo(n, v, nullptr); }
    // The clip is the probe instance (it lives until the next Graph::Advance).
    uint64_t ClipLookup(uint32_t anim) override { return reinterpret_cast<uint64_t>(&graph.Probe(anim)); }
    float ClipRange(uint64_t clip, uint32_t hash) override {
        const auto e = graph.FirstEvent(*reinterpret_cast<const ag::Instance*>(clip), hash);
        return e ? e->time : -1.0f;
    }
    float ClipLength(uint64_t clip) override { return reinterpret_cast<const ag::Instance*>(clip)->duration; }
    void AnimRequest(uint32_t anim) override { graph.Request(anim, -1.0f); }
    // 0x28cc700: layer 0's instance rate, 1 without one.
    float AnimRate() override {
        const ag::Instance* in = graph.Current(0);
        return in ? in->rate : 1.0f;
    }
    float AnimLength() override { return graph.LayerDuration(0); }
    void SetAnimRate(float rate) override { graph.SetRate(rate, 0); }
    void RegisterEvents() override { jumpEvents = true; }
    void deliverJumpEvents() {
        for (const ag::Graph::Event& e : anim.events())
            if (e.ev->type == kStartWebLine || e.ev->type == kStopWebLine)
                wr::JumpEvent(jp, e.ev->type, WebLineHandOf(*e.ev));
    }
    void Move(const Vec3& disp, const Vec3& forward) override { MoverMove(disp, forward); }
    float Dt() override { return f->dt; }
    float LandOffset() override {
        float v;
        std::memcpy(&v, reinterpret_cast<const uint8_t*>(&t->run) + 0xb0, 4);
        return v;
    }
    Vec3 ActorPosition() override { return row(f->hero, 3); }
    void Predict(msm2::predict::TrajectoryResult& r, const msm2::predict::PredictArgs& a) override {
        std::memcpy(predMover, &mover, sizeof mover);
        predictor.predict(*pw.world, predMover, a);
        r = predictor.result();
    }
    bool HasEffects() override { return true; }
    // The effects are web lines.
    void StopEffect(uint32_t* h) override { f->webs->release(h, false, false); }
    void StartEffect(uint32_t* h, uint8_t variant) override { f->webs->acquire(h, 3, variant, 0, 0, 0); }
    void PlaceEffect(uint32_t h, uint32_t entity, const Vec3& p) override { f->webs->farEntity(h, entity, p, false); }

    void enterJump() {
        jumping = true;
        jumpEvents = jumpEventsLive = false;
        enterTime = f->now;
        syncProbe();
        jd = t->jumpDrv;
        jp = t->jumpProc;
        wr::JumpOnEnter(jd, jreq, *this);
        wr::JumpProcEnter(jp, jreq, *this);
        predictor.reset(true);
    }
    void exitJump() {
        wr::JumpOnExit(*this);
        wr::JumpProcExit(jp, *this);
        jumping = false;
        jumpEvents = jumpEventsLive = false;
    }

    // HeroStateWallRunToLedge: the calls of its processor, driver and entry. Ledge entities are the LS LedgePaths
    // of `contour` (entity = handle = path index + 1); the clip is the hero graph's current layer 0 instance.
    struct ToLedge final : wr::WallRunToLedgeRemoteCalls, wr::WallRunToLedgeLocalCalls, wr::WallRunToLedgeEntryCalls {
        Impl& m;
        explicit ToLedge(Impl& i) : m(i) {}
        alignas(16) wr::WallRunToLedgeLocal d{};
        alignas(16) wr::WallRunToLedgeRemote p{};
        wr::WallRunToLedgeRequest req{};
        bool requested = false;
        // Rays of the last update (read by this one) and of this one, by handle.
        struct Line {
            bool hit;
            coll::Hit h;
        };
        std::map<uint32_t, Line> read, issued;
        uint32_t nextRay = 1;

        const ag::Instance& clip() const {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) throw std::logic_error("wall run to ledge: layer 0 is empty");
            return *c;
        }
        msm2::launch::RootDelta root(float t0, float t1) const {
            const ag::Graph::RootPose r = m.anim.rootMotion(clip(), t0, t1);
            return {r.q, r.t};
        }
        float event(uint32_t type) const {
            const auto e = m.graph.FirstEvent(clip(), type);
            return e ? e->time : -1.0f;
        }

        // WallRunToLedgeFrameCalls
        uint64_t LedgeEntity(uint32_t handle) override { return m.contour.resolve(handle); }
        bool LedgePathComponent(uint64_t) override { return true; }
        const msm2::ledge::CurveXform* EntityXform(uint64_t e) override { return m.contour.xform(e); }
        const Mat4* ActorMatrix() override { return &m.f->hero; }
        msm2::launch::RootDelta GraphRoot(float t0, float t1) override { return root(t0, t1); }

        // WallRunToLedgeRemoteCalls
        uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
        bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
        void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
        void MoverFlagsSet() override { wallRunMoverFlags(*m.f, true); }
        void MoverFlagsClear() override { wallRunMoverFlags(*m.f, false); }
        void MoverWallDetach() override {}
        void ExitA8() override {}
        void AnimRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
        void WallInfo(const Vec3& n, const Vec3& v) override { m.h->trackerWallInfo(n, v, nullptr); }
        void MoverAnimFlag(bool on) override {
            if (on)
                m.mover.flags154 |= 1u;
            else
                m.mover.flags154 &= ~1u;
        }
        uint64_t CurrentClip() override { return clip().handle; }
        float ClipRange(uint64_t c, uint32_t hash) override {
            if (c != clip().handle) unreachable("a clip range of another instance");
            return event(hash);
        }
        // 0x28da300 of the 'sync' joint: a root joint with no rotation or scale, so its model-space matrix is its
        // translation, sampled between the clip frames around t.
        Mat4 SampleBone(uint64_t c, float t) override {
            if (c != clip().handle) unreachable("a bone of another instance");
            const std::vector<Vec3>& s = m.t->sync;
            const float x = std::fmin(std::fmax(t * m.t->syncFps, 0.0f), float(s.size() - 1));
            const size_t f0 = std::min(size_t(x), s.size() - 2);
            const float w = x - float(f0);
            const Vec3 a = s[f0], b = s[f0 + 1];
            Mat4 r = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
            r.r[3] = {a.x + (b.x - a.x) * w, a.y + (b.y - a.y) * w, a.z + (b.z - a.z) * w, 1.0f};
            return r;
        }
        msm2::launch::RootDelta Root(uint64_t c, float t0, float t1) override {
            if (c != clip().handle) unreachable("root motion of another instance");
            return root(t0, t1);
        }
        Vec3 ActorPosition() override { return row(m.f->hero, 3); }
        void SetAnimRate(float rate) override { m.graph.SetRate(rate, 0); }

        // WallRunToLedgeLocalCalls
        wr::WallRunToLedgeRemote& Remote() override { return p; }
        wr::WallRunToLedgeRemote& RemoteComponent() override { return p; }
        Vec3 Position() override { return row(m.f->hero, 3); }
        float TimeInState() override { return m.TimeInState(); }
        bool CacheActionHeld(uint32_t hash) override { return m.CacheActionHeld(hash); }
        Vec3 StickWorld(float* mag, float* angle) override { return m.StickWorld(mag, angle); }
        void AbilityLock() override { m.h->lock(true); }
        void CameraEnterFlags() override { m.cameraEnterFlags(); }
        void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
            m.ProbeSetWall(point, normal, disp);
        }
        void Cache2d8Enter() override {}
        void BaseExit() override {}
        void AbilityUnlock() override { m.h->lock(false); }
        void Cache2d8Exit() override {}
        Vec3 CameraPoint() override { return row(m.f->cameraTarget->matrix(), 3); }
        float Clearance() override { return m.wprobe.clearance; }
        void Feet(const Vec3& v) override { wallRunFeet(*m.f, v); }
        void RegisterEvent() override {}    // HostWallRun::batch runs the camera update callback each frame
        bool ClipPlaying() override { return !m.graph.NearEnd(0.0f, 0); }  // graph +0xa0 bit 0 is set on the host
        float AnimTime() override { return m.graph.LayerTime(0); }
        float AnimLength() override { return m.graph.LayerDuration(0); }
        bool TryAnimToVaultable(const Vec3&, const Vec3&, const uint32_t&, const Vec3&) override { return false; }
        bool RequestAnimEntry(const Vec3& point, const Vec3& normal, uint32_t handle) override {
            return m.animEntry.request(point, normal, handle);
        }
        bool TryJumpOverLedge(float speed, uint32_t handle, float t, uint8_t flag, uint32_t anim) override {
            return m.h->jumpOverLedge(speed, handle, t, flag != 0, anim);
        }
        bool Fall() override { return m.h->fall({0.0f, 0.0f, 0.0f}); }
        void CameraHint(const Vec3& target, const Vec3& back) override {
            m.f->cameraTarget->at(target, 0);
            m.cameraBack(back, 0);
        }
        void CameraHintClear() override { m.cameraBackClear(); }
        void ManagerExit(float t) override { wallRunManagerExit(*m.f, t); }
        float ActorEvent(uint32_t hash) override { return event(hash); }
        const void* CollResult(const uint32_t* handle) override {
            auto it = read.find(*handle);
            return it == read.end() ? nullptr : &it->second;
        }
        bool CollHit(const void* res) override { return static_cast<const Line*>(res)->hit; }
        Vec3 CollPosition(const void* res) override { return static_cast<const Line*>(res)->h.pos; }
        Vec3 CollNormal(const void* res) override { return static_cast<const Line*>(res)->h.normal; }
        uint32_t CollEntity(const void* res) override { return coll::entityId(static_cast<const Line*>(res)->h.body); }
        uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
            Line l{};
            l.hit = coll::ray(*m.pw.world, from, to, coll::presetMask(3), l.h);
            const uint32_t handle = nextRay;
            nextRay = nextRay == 0xfffe ? 1 : nextRay + 1;
            issued[handle] = l;
            return handle;
        }
        bool HasHunter() override { return m.f->ledgeHunter != nullptr; }
        bool LedgeQuery(const msm2::wallprobe::LedgeQuery& q, msm2::wallprobe::LedgeHit* out) override {
            m.contour.setHunter(m.f->ledgeHunter);
            return msm2::wallprobe::query(q, 6, m.contour, nullptr, 0, out);
        }
        uint32_t EntityHandle(uint64_t e) override { return static_cast<uint32_t>(e); }

        // WallRunToLedgeEntryCalls
        const msm2::wallprobe::ContourResult& ProbeLedge() override {
            m.probe.collect(m.pw);
            m.syncProbe();
            return m.probe.state().contour[2].result;
        }
        uint64_t LedgeRef(uint32_t id) override { return m.contour.resolve(id); }
        bool Request(const wr::WallRunToLedgeRequest& q) override {
            req = q;
            requested = true;
            return true;
        }
    } tl{*this};
    bool toLedge = false;

    void enterToLedge() {
        toLedge = true;
        enterTime = f->now;
        syncProbe();
        tl.d = t->toLedgeDrv;
        tl.p = t->toLedgeProc;
        tl.read.clear();
        tl.issued.clear();
        wr::ToLedgeOnEnter(tl.d, tl.req, tl);
        wr::ToLedgeProcEnter(tl.p, tl.req, tl);
    }
    void exitToLedge() {
        wr::ToLedgeOnExit(tl);
        wr::ToLedgeProcExit(tl);
        toLedge = false;
    }

    // HeroStateWallRunIdle: the calls of its driver and processor. Its anims play on the hero graph.
    struct Idle final : wr::WallRunIdleLocalCalls, wr::WallRunIdleRemoteCalls {
        Impl& m;
        explicit Idle(Impl& i) : m(i) {}
        alignas(16) wr::WallRunIdleLocal d{};
        alignas(16) wr::WallRunIdleRemote p{};
        wr::WallRunIdleRequest req{};
        bool requested = false;

        // WallRunReentryCalls
        bool RequestWallRun(const wr::WallRunReentry& q) override { return m.RequestWallRun(q); }

        // WallRunIdleLocalCalls
        float TimeInState() override { return m.TimeInState(); }
        bool CacheActionHeld(uint32_t hash) override { return m.CacheActionHeld(hash); }
        Vec3 StickWorld(float* mag, float* angle) override { return m.StickWorld(mag, angle); }
        void AbilityLock() override { m.h->lock(true); }
        void CameraEnterFlags() override { m.cameraEnterFlags(); }
        uint32_t ResolveHandle(uint64_t ref) override { return static_cast<uint32_t>(ref); }
        bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
        void ProbeSetWall(const Vec3& point, const Vec3& normal, const Vec3& disp) override {
            m.ProbeSetWall(point, normal, disp);
        }
        void Cache2d8Enter() override {}
        bool ManagerFeet(Vec3* v) override {
            *v = wallRunManagerLift(*m.f);
            return true;
        }
        void WallInfo(const Vec3& n, const Vec3& v) override { m.h->trackerWallInfo(n, v, nullptr); }
        uint64_t MessageDesc(const char*) override { return 0; }
        bool AssistLocked() override { return m.AssistLocked(); }
        uint32_t Tm7d0() override { return m.Tm7d0(); }
        bool JumpButton() override { return m.JumpButton(); }
        void JumpButtonConsume() override { m.JumpButtonConsume(); }
        bool JumpPressed(float window) override { return m.f->input->pressed(kJump, window); }
        bool TryFallReact(const Vec3&, const Vec3&) override { return false; }
        bool TryJump(const Vec3& velDir, const Vec3& normal, bool a, bool b) override {
            return m.TryJump(velDir, normal, a, b);
        }
        bool Try7a0(const Vec3&) override { return false; }
        bool LedgePoint(Vec3* p) override {
            const bool ok = m.probe.ledgePoint(m.pw, p);
            m.syncProbe();
            return ok;
        }
        // Letting go of the wall run at the top of a low wall climbs onto it (HTM +0x520 from 0.75 above the point).
        bool TransitionWallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& velDir) override {
            return m.h->wallCrawl(point, normal, handle, velDir);
        }
        bool Fall(const Vec3& vel) override { return m.h->fall(vel); }
        bool TryPointLaunch() override { return m.h->pointLaunch(0x4000); }
        bool TryYankCollectible() override { return false; }
        void BaseExit() override {}
        void AbilityUnlock() override { m.h->lock(false); }
        void Cache2d8Exit() override {}
        void TimedLock(float t) override { m.h->timedLock(t); }
        void ExitSound() override { sendActorEvent(0x9d2744ef); }
        bool MoverOnGround() override { return m.f->mover->pub1a8 != 0; }
        uint32_t MoverGroundEntity() override { return m.f->mover->pubEntity[0]; }
        float MoverGroundDist() override { unreachable("idle ground platform"); }
        int32_t ContactCount() override { return 0; }
        const void* Platform(uint32_t) override { return nullptr; }
        Vec3 PlatformVelocity(const void*) override { unreachable("idle ground platform"); }
        float Clearance() override { return m.wprobe.clearance; }
        void Feet(const Vec3& v) override { wallRunFeet(*m.f, v); }
        bool HeroConfigB0(float* v) override {
            std::memcpy(v, reinterpret_cast<const uint8_t*>(&m.t->run) + 0xb0, 4);
            return true;
        }
        const msm2::WallRunProbe* ProbeComponent() override { return &m.wprobe; }
        const Mat4* ActorMatrix() override { return &m.f->hero; }
        void SendAction(const wr::WallRunIdleMessage& msg) override { wr::IdleProcReceive(msg, *this); }
        double Now() override { return m.f->now; }
        void SendUpdate(float) override {}  // the receiver moves only with both action fields

        // WallRunIdleRemoteCalls
        void MoverWallAttach(uint32_t) override {}  // STAND-IN: no MSM2 mover attach on the host
        void MoverFlagsSet() override { wallRunMoverFlags(*m.f, true); }
        void MoverFlagsClear() override { wallRunMoverFlags(*m.f, false); }
        void MoverWallDetach() override {}
        void ExitA8() override {}
        void AnimRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
        bool AnimNearEnd(float t) override { return m.graph.NearEnd(t, 0); }
        void Move(const Vec3& disp, const Vec3& facing) override { m.MoverMove(disp, facing); }
    } idl{*this};
    bool idle = false;

    // The ctor 0x1417d70 and the setters 0x14140a0 / 0x1417eb0 (entity space, which is world space for the host's
    // walls); the type id 0xb25df7c is not read on the host.
    bool RequestIdle(uint32_t handle, const Vec3& point, const Vec3& normal, const Vec3& velDir) override {
        idl.req = wr::NewIdleRequest(0);
        idl.req.wall_ref = handle;
        idl.req.point = point;
        idl.req.normal = normal;
        idl.req.vel_dir = velDir;
        idl.requested = true;
        return true;
    }
    void enterIdle() {
        idle = true;
        enterTime = f->now;
        syncProbe();
        wr::IdleOnEnter(idl.d, idl.req, idl);
        wr::IdleProcEnter(idl.p, idl.req, idl);
    }
    void exitIdle() {
        wr::IdleOnExit(idl.d, idl);
        wr::IdleProcExit(idl);
        idle = false;
    }
};

// The steering assistant's engine calls on the host.
struct HostWallRun::Impl::AssistHost final : wr::AssistCalls {
    Impl& m;
    const WallRunFrame* f;
    bool wall;
    AssistHost(Impl& i, const WallRunFrame* fr, bool w) : m(i), f(fr), wall(w) {}
    bool WallState() override { return wall; }
    void Unschedule(uint16_t mask) override {
        if (mask & 1) m.assistPhase0 = false;
        if (mask & 8) m.assistPhase3 = false;
    }
    void Schedule(uint16_t mask) override {
        if (mask & 1) m.assistPhase0 = true;
        if (mask & 8) m.assistPhase3 = true;
    }
    // The actor's HeroStateWallRunMoveLocal: the wall run without a sub-state. Its lookup's +0x24c / +0x35c are the
    // driver's l_vel_dir / l_normal (testset wallrun_assist_replay).
    bool MoveState(Vec3* v, Vec3* n) override {
        if (!m.on || m.jumping || m.toLedge || m.idle || m.animTo.active() || m.animEntry.active() || m.leap.active() ||
            m.cornerHook.active() || m.cornerSling.active() || m.topMount.active() || m.rangedEntry.active())
            return false;
        *v = m.d.l_vel_dir;
        *n = m.d.l_normal;
        return true;
    }
    const Mat4* ActorMatrix() override { return &f->hero; }
    Vec3 ActorPosition() override { return row(f->hero, 3); }
    // The sphere database 0x99e9e78 holds level boxes Los Santos has none of; no recorded read had a candidate.
    int Boxes(const Vec3&, float, const wr::AssistBox**) override { return 0; }
    bool TmAssistLocked() override { return (f->tm->f7ff >> 5) & 1; }
    float MoverHeight() override { return f->mover->heightAbove; }
    float MoverHeightB() override { return f->mover->validB ? f->mover->heightB : msm2::FloatFromBits(0x7149f2ca); }
    // HeroMoverManager's capsule lift +0xd24 and radius target +0xd98 (HostMover::lifts; the radius target is its
    // STAND-IN, see HostMover::liftReset).
    Vec3 ManagerCapsuleLift() override { return f->lifts->capsule; }
    float ManagerRadius() override { return f->lifts->radiusTarget; }
    uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) override {
        coll::Hit h{};
        AssistSweep q{};
        q.hit = coll::sweep(*m.pw.world, from, to, radius, coll::presetMask(3), h);
        q.pos = h.pos;
        q.normal = h.normal;
        if (++m.assistHandle == 0) ++m.assistHandle;
        q.handle = m.assistHandle;
        m.assistSweeps.push_back(q);
        return q.handle;
    }
    bool SweepResult(uint32_t handle, Vec3* pos, Vec3* normal) override {
        for (const AssistSweep& q : m.assistSweeps)
            if (q.handle == handle) {
                if (!q.hit) return false;
                *pos = q.pos;
                *normal = q.normal;
                return true;
            }
        throw std::logic_error("wall run assistant: collect of a sweep that was not issued");
    }
};

// TransitionWallRunInnerCorner's engine calls on the host.
struct HostWallRun::Impl::InnerCornerHost final : wr::InnerCornerCalls {
    Impl& m;
    explicit InnerCornerHost(Impl& i) : m(i) {}
    // 0xf508f0: the probe's collect-all, then its lane fan B.
    bool LaneFan(Vec3* point, Vec3* normal, uint32_t* handle) override {
        m.probe.collect(m.pw);
        m.syncProbe();
        const msm2::wallprobe::Fan& b = m.probe.state().fanB;
        if (!b.okA) return false;
        *point = b.point;
        *normal = b.normal;
        *handle = b.entity;
        return true;
    }
    double Now() override { return m.f->now; }
    // World::ray leaves the hero's ped out, as the query leaves out the hero's actor.
    void RayBegin() override {}
    bool Ray(const Vec3& from, const Vec3& to, Vec3* pos) override {
        coll::Hit h{};
        if (!coll::rayNow(*m.pw.world, from, to, coll::presetMask(3), h)) return false;
        if (pos) *pos = h.pos;
        return true;
    }
    void RayEnd() override {}
    float WallRunAngle() override { return m.graph.Var(0x4c4ff823); }
    void CameraCornerReset() override { wr::SwingCamCornerReset(m.cam().controller().swingcam); }
    void SetLast(const Vec3& normal, double until) override {
        tmSet(*m.f->tm, 0xab4, normal);
        tmSet(*m.f->tm, 0xac0, until);
    }
    // The constructor 0x14204d0's fields are the recorded request's, except those TransitionWallRun writes: their
    // constructor values (0, and the anim start flag +0x68 the corner sets).
    bool Request(const wr::InnerCornerRequest& q) override {
        m.req = m.t->req;
        m.req.wall_ref = q.handle;
        m.req.point = q.point;
        m.req.normal = q.normal;
        m.req.vel_dir = q.up;
        m.req.anim_override = q.anim;
        m.req.f1f8 = q.angle;
        m.req.timer238 = 0.0f;
        m.req.anim_start = 1;
        m.req.anim_keep_clip = 0;
        m.req.cfg_sel1 = 0;
        reinterpret_cast<uint8_t*>(&m.req)[0x6c] = 0;
        m.req.f2f0 = 0;
        m.req.reverse = 0;
        m.requested = true;
        return true;
    }
};

bool HostWallRun::Impl::TryWallRunMove(const Vec3& normal, const Vec3& velDir, float runDist) {
    InnerCornerHost c(*this);
    const msm2::state::TransitionManager& t = *f->tm;
    const wr::InnerCornerInput in{t.pos, t.f76c, tmGet<Vec3>(t, 0xab4), tmGet<double>(t, 0xac0)};
    return wr::TransitionWallRunInnerCorner(in, normal, velDir, runDist, c);
}

HostWallRun::HostWallRun(const std::string& tuningPath, World& world, tslp::LedgeWorld& ledges, SwingAnim& anim)
    : m_(std::make_unique<Impl>(tuningPath, world, ledges, anim)) {
    reset();
}
HostWallRun::~HostWallRun() = default;

void HostWallRun::reset() {
    Impl& m = *m_;
    m.d = m.t->drv;
    m.remote = m.t->remote;
    m.mover = m.t->mover;
    m.on = false;
    m.jumping = false;
    m.jumpEvents = m.jumpEventsLive = false;
    m.toLedge = false;
    // No recording enters HeroStateWallRunIdle: its driver and processor bases (to +0x1d8 / +0x184) are the jump's,
    // which share the layout, and its own fields start at zero (the driver keeps stick_time across entries; its
    // ctor is not located).
    m.idl.d = {};
    std::memcpy(&m.idl.d, &m.t->jumpDrv, offsetof(wr::WallRunIdleLocal, point));
    m.idl.p = {};
    std::memcpy(&m.idl.p, &m.t->jumpProc, offsetof(wr::WallRunIdleRemote, to_local) + sizeof(Mat4));
    m.idle = false;
    m.animTo.reset();
    m.animEntry.reset();
    m.leap.reset();
    m.cornerHook.reset();
    m.cornerSling.reset();
    m.topMount.reset();
    m.rangedEntry.reset();
    m.hunter.reset();
    m.probe.reset();
    // A new component: zeroed, then vf0 (which keeps +0x368, so nothing is pending).
    m.assist = {};
    wr::AssistInit(m.assist);
    m.assistPhase0 = m.assistPhase3 = true;
    m.assistWall = false;
    m.assistSweeps.clear();
}

void HostWallRun::hunterFrame(const msm2::wallprobe::HunterInput& in, const msm2::wallprobe::HunterPose& pose) {
    Impl& m = *m_;
    m.pw.actor = row(in.actor, 3);
    m.hunter.frame(in, pose, m.pw);
    if (m.assistPhase0) {
        Impl::AssistHost c(m, nullptr, m.assistWall);
        wr::AssistCollect(m.assist, c);
    }
}

namespace {

bool transitionWallRun(uint32_t flags, const Vec3* dir, uint32_t anim, float minSpeed, const WallRunFrame& f,
                       wr::WallRunEntryCalls& c) {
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
    return wr::TransitionWallRun(in, flags, dir, anim, minSpeed, c);
}

}  // namespace

bool HostWallRun::Impl::LeapWallRun() {
    requested = false;
    return transitionWallRun(0x4043, nullptr, 0xf0be60c6, 0.0f, *f, *this) && requested;
}

bool HostWallRun::Impl::WallRunFrom(uint32_t flags) {
    requested = false;
    return transitionWallRun(flags, nullptr, 0, 0.0f, *f, *this) && requested;
}

bool HostWallRun::topCrest(Vec3* pos) {
    Impl& m = *m_;
    m.probe.collect(m.pw);
    m.syncProbe();
    const msm2::wallprobe::ContourResult& r = m.probe.state().contour[1].result;
    *pos = r.pos;
    return r.ok != 0;
}

bool HostWallRun::request(uint32_t flags, const Vec3* dir, uint32_t anim, float minSpeed, const WallRunFrame& f,
                          WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: request while in the wall run");
    m.bind(f, h);
    m.requested = false;
    return transitionWallRun(flags, dir, anim, minSpeed, f, m) && m.requested;
}

bool HostWallRun::requestSeeded(const WallRunStart& seed, const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: seeded request while in the wall run");
    if (seed.flags & 0x200) throw std::logic_error("wall run: seeded crawl transition is not a wall run entry");
    m.bind(f, h);
    m.requested = false;
    m.seed = &seed;
    struct ClearSeed {
        Impl& m;
        ~ClearSeed() { m.seed = nullptr; }
    } clear{m};
    return wr::TransitionWallRun(seed.input, seed.flags, seed.hasDir ? &seed.dir : nullptr, seed.anim,
                                seed.minSpeed, m) && m.requested;
}

bool HostWallRun::requestFromCrawl(const Vec3& dir, msm2::wallcorner::Hunter& corner, const WallRunFrame& f,
                                   WallRunHost& h, CrawlToWallRun* out) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: crawl request while in the wall run");
    m.bind(f, h);
    m.corner = &corner;
    m.crawl = out;
    const bool ok = transitionWallRun(0x200, &dir, 0, 0.0f, f, m);
    m.corner = nullptr;
    m.crawl = nullptr;
    return ok;
}

bool HostWallRun::crawlTopMount(const Vec3& normal, const Vec3& dir, float speed, bool low, const WallRunFrame& f,
                                WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: crawl top mount while in a wall run state");
    m.bind(f, h);
    m.syncProbe();
    if (!m.TryTopMount(normal, dir, speed, low)) return false;
    m.crawlRequest = m.topMount.requested() ? Impl::CrawlRequest::TopMount : Impl::CrawlRequest::None;
    return true;
}

bool HostWallRun::crawlToLedge(const Vec3& normal, const Vec3& dir, const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: crawl to ledge while in a wall run state");
    m.bind(f, h);
    m.syncProbe();
    if (!m.TryToLedge(normal, dir)) return false;
    m.crawlRequest = Impl::CrawlRequest::ToLedge;
    return true;
}

bool HostWallRun::crawlAnimToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed,
                                     const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: crawl anim to wall run while in a wall run state");
    m.bind(f, h);
    m.syncProbe();
    if (!m.TryAnimToWallRun(normal, dir, handle, speed, 5.0f)) return false;
    m.crawlRequest = Impl::CrawlRequest::AnimTo;
    return true;
}

bool HostWallRun::enterFromCrawl(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    const Impl::CrawlRequest q = m.crawlRequest;
    m.crawlRequest = Impl::CrawlRequest::None;
    if (q == Impl::CrawlRequest::None) return false;
    m.bind(f, h);
    m.on = true;
    m.enterTime = f.now;
    m.syncProbe();
    switch (q) {
        case Impl::CrawlRequest::ToLedge: m.enterToLedge(); break;
        case Impl::CrawlRequest::AnimTo: m.animTo.enter(m); break;
        case Impl::CrawlRequest::TopMount: m.topMount.enter(m); break;
        case Impl::CrawlRequest::None: break;
    }
    return true;
}

void HostWallRun::reenter(const wr::WallRunReentry& q, const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: re-entry while in the wall run");
    m.RequestWallRun(q);
    enter(f, h);
}

void HostWallRun::requestGround(const wr::WallRunEntryRequest& q, const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: ground request while in the wall run");
    m.bind(f, h);
    m.RequestWallRun(q);
}

bool HostWallRun::requestLedge(const msm2::ledge::Entry& e, float radius, float height, bool b4, const WallRunFrame& f,
                               WallRunHost& h) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: ledge request while in a wall run state");
    m.bind(f, h);
    return m.rangedEntry.request(e, radius, height, b4, m);
}

void HostWallRun::enterLedge(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (const wr::WallRunReentry* q = m.rangedEntry.reentry()) {
        reenter(*q, f, h);
        return;
    }
    m.bind(f, h);
    m.on = true;
    m.enterTime = f.now;
    m.rangedEntry.enter(m);
}

void HostWallRun::enter(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("wall run: enter without a request");
    m.bind(f, h);
    m.on = true;
    m.enterTime = f.now;
    m.probe.macroEnter();
    m.syncProbe();
    m.enterMove();
}

void HostWallRun::leave(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run: leave outside the wall run");
    m.bind(f, h);
    if (m.jumping) m.exitJump();
    else if (m.toLedge) m.exitToLedge();
    else if (m.animEntry.active()) m.animEntry.leave(m);
    else if (m.idle) m.exitIdle();
    else if (m.animTo.active()) m.animTo.leave(m);
    else if (m.leap.active()) m.leap.leave(m);
    else if (m.topMount.active()) m.topMount.leave(m);
    else if (m.cornerHook.active()) m.cornerHook.leave(m);
    else if (m.cornerSling.active()) m.cornerSling.leave(m);
    else if (m.rangedEntry.active()) m.rangedEntry.leave(m);
    else {
        wr::OnExit(m.d, true, m);
        wallRunMoverFlags(*m.f, false);
    }
    m.on = false;
}

bool HostWallRun::check(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run: check outside the wall run");
    m.bind(f, h);
    m.syncProbe();
    if (m.jumping) {
        m.requested = false;
        const wr::WallRunReentryTm rt{tmGet<Vec3>(*f.tm, 0xb04), tmGet<float>(*f.tm, 0xb10)};
        if (!wr::JumpCheckTransitions(m.jd, m.wprobe, rt, m)) return false;
        m.exitJump();
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.toLedge) {
        if (!wr::ToLedgeCheckTransitions(m.tl.d, m.tl)) return false;
        m.exitToLedge();
        if (m.animEntry.requested()) {
            m.enterTime = f.now;
            m.syncProbe();
            m.animEntry.enter(m);
            return false;
        }
        m.on = false;
        return true;
    }
    if (m.animEntry.active()) {
        m.requested = false;
        const wr::WallRunReentryTm rt{tmGet<Vec3>(*f.tm, 0xb04), tmGet<float>(*f.tm, 0xb10)};
        if (!m.animEntry.check(rt, m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.idle) {
        m.requested = false;
        const wr::WallRunReentryTm rt{tmGet<Vec3>(*f.tm, 0xb04), tmGet<float>(*f.tm, 0xb10)};
        if (!wr::IdleCheckTransitions(m.idl.d, m.wprobe, rt, m.idl)) return false;
        m.exitIdle();
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.animTo.active()) {
        m.requested = false;
        const wr::WallRunReentryTm rt{tmGet<Vec3>(*f.tm, 0xb04), tmGet<float>(*f.tm, 0xb10)};
        if (!m.animTo.check(rt, m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.leap.active()) {
        m.requested = false;
        if (!m.leap.check(m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.topMount.active()) {
        if (!m.topMount.check(m)) return false;
        m.on = false;
        return true;
    }
    if (m.cornerHook.active()) {
        m.requested = false;
        if (!m.cornerHook.check(m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.cornerSling.active()) {
        m.requested = false;
        if (!m.cornerSling.check(m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.rangedEntry.active()) {
        m.requested = false;
        if (!m.rangedEntry.check(m)) return false;
        if (!m.requested) {
            m.on = false;
            return true;
        }
        m.enterTime = f.now;
        m.probe.macroEnter();
        m.syncProbe();
        m.enterMove();
        return false;
    }
    m.requested = false;
    m.jumpRequested = false;
    m.tl.requested = false;
    m.idl.requested = false;
    if (!wr::CheckTransitions(m.d, m.wprobe, m, m)) return false;
    wr::OnExit(m.d, true, m);
    wallRunMoverFlags(*m.f, false);
    if (m.requested) {  // the inner corner: HeroStateWallRunMove again, on the corner's wall
        m.enterTime = f.now;
        m.syncProbe();
        m.enterMove();
        return false;
    }
    if (m.jumpRequested) {
        m.enterJump();
        return false;
    }
    if (m.tl.requested) {
        m.enterToLedge();
        return false;
    }
    if (m.idl.requested) {
        m.enterIdle();
        return false;
    }
    if (m.animTo.requested()) {
        m.enterTime = f.now;
        m.syncProbe();
        m.animTo.enter(m);
        return false;
    }
    if (m.leap.requested()) {
        m.leap.enter(m);
        return false;
    }
    if (m.cornerHook.requested()) {
        m.enterTime = f.now;
        m.cornerHook.enter(m);
        return false;
    }
    if (m.cornerSling.requested()) {
        m.enterTime = f.now;
        m.cornerSling.enter(m);
        return false;
    }
    if (m.topMount.requested()) {
        m.enterTime = f.now;
        m.topMount.enter(m);
        return false;
    }
    m.on = false;
    return true;
}

HostWallRun::Motion HostWallRun::motion(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    if (!m.on) throw std::logic_error("wall run: motion outside the wall run");
    m.bind(f, h);
    m.syncProbe();
    m.hasMove = false;
    if (m.toLedge) {
        // The mover in anim mode (+0x154 bit 0): the hero moves by the graph's +0x538 record through the hero's
        // rows, and turns by its rotation.
        const ag::Graph::RootPose r = m.anim.frameRoot(m.tl.clip());
        const Vec3 x = row(f.hero, 0), y = row(f.hero, 1), z = row(f.hero, 2);
        return {{(r.t.x * x.x + r.t.y * y.x) + r.t.z * z.x, (r.t.x * x.y + r.t.y * y.y) + r.t.z * z.y,
                 (r.t.x * x.z + r.t.y * y.z) + r.t.z * z.z},
                msm2::Rotate(z, r.q)};
    }
    if (m.animTo.active())
        m.animTo.motion(m);
    else if (m.animEntry.active())
        m.animEntry.motion(m);
    else if (m.leap.active())
        m.leap.motion(m);
    else if (m.cornerHook.active())
        m.cornerHook.motion(m);
    else if (m.cornerSling.active())
        m.cornerSling.motion(m);
    else if (m.rangedEntry.active())
        m.rangedEntry.motion(m);
    else if (m.topMount.active())
        m.topMount.motion(m);
    else if (m.idle)
        wr::IdleUpdate(m.idl.d, f.dt, m.idl);
    else if (m.jumping) {
        if (m.jumpEventsLive) m.deliverJumpEvents();
        m.jumpEventsLive = m.jumpEvents;
        wr::JumpUpdate(m.jd, f.dt, m);
    }
    else
        wr::Motion(m.d, m.wprobe, m.mover, m.Configs(m.d.cfg_sel0, m.d.cfg_sel1), f.dt, m);
    // No message (Motion with the exit flag +0x228 set, the jump with batch flag 2 or without 1): MoverStandard_Move
    // does not run this frame.
    return m.hasMove ? m.moved : Motion{{}, row(f.hero, 2)};
}

void HostWallRun::batch(const WallRunFrame& f, WallRunHost& h) {
    Impl& m = *m_;
    m.bind(f, h);
    if (m.toLedge) {
        m.tl.read = std::move(m.tl.issued);
        m.tl.issued.clear();
        wr::ToLedgeUpdate(m.tl.d, m.tl);
        wr::ToLedgeEvent(m.tl.d, f.dt, m.tl);
        return;
    }
    if (m.animTo.active()) {
        m.animTo.batch(m);
        return;
    }
    if (m.animEntry.active()) {
        m.animEntry.batch(m);
        return;
    }
    if (m.leap.active()) {
        m.leap.batch(m);
        return;
    }
    if (m.cornerHook.active()) {
        m.cornerHook.batch(m);
        return;
    }
    if (m.cornerSling.active()) {
        m.cornerSling.batch(m);
        return;
    }
    if (m.rangedEntry.active()) {
        m.rangedEntry.batch(m);
        return;
    }
    if (m.topMount.active()) {
        m.topMount.batch(m);
        return;
    }
    if (m.idle) {
        // The order of Idle's batches is not measured (no recording enters it).
        wr::IdleRefresh(m.idl.d, m.idl);
        wr::IdleProcAnim(m.idl.p, m.idl);
        wr::IdleProcFrame(m.idl.p, m.idl);
        return;
    }
    if (!m.jumping) {
        wr::Batch(m.d, m);
        return;
    }
    wr::JumpProcPredict(m.jp, m);
    wr::JumpProcFrame(m.jp, m);
    wr::JumpRefresh(m.jd, m);
    wr::JumpProcFrame(m.jp, m);
}

void HostWallRun::probeFrame(const WallRunFrame& f) {
    Impl& m = *m_;
    // The probe's lane fan reads the camera through Impl (Lane's LaneCamera: f->camera); the frame of the last bind
    // is a caller's temporary that is gone by now.
    m.f = &f;
    m.pw.actor = row(f.hero, 3);
    msm2::wallprobe::WallBasis b{};
    // HeroMacroState bit 2, which every wall run state's vf10 0x1413780 holds; RangedEntry's vf10 is HeroState's
    // 0x119deb0.
    b.active = m.on && !m.rangedEntry.active();
    if (m.otherBasis) {
        b = m.basis;
        m.otherBasis = false;
    } else if (m.jumping) {
        b.up = wr::JumpProbeUp(m.jp);
        b.rawNormal = -m.jp.grav_dir;
    } else if (m.animEntry.active()) {
        // 0xf56fe0's WallRunAnimEntry component: its normal, up from the actor's forward, no offset.
        b.rawNormal = m.animEntry.probeNormal(m);
        b.up = msm2::wallprobe::state_up(row(f.hero, 2), b.rawNormal);
    } else if (m.toLedge || m.idle || m.animTo.active() || m.cornerHook.active() || m.cornerSling.active() ||
               m.topMount.active()) {
        // Not among 0xf56fe0's basis components: up (0, 1, 0), no offset, the normal kept.
        b.up = {0.0f, 1.0f, 0.0f};
        b.rawNormal = m.probe.state().rawNormal;
    } else if (m.leap.active()) {
        // 0xf56fe0's WallRunLeap component: up (0, 1, 0), no offset, the target wall normal.
        b.up = {0.0f, 1.0f, 0.0f};
        b.rawNormal = m.leap.probeNormal(m);
    } else {
        b.up = m.on ? m.d.vel_dir : Vec3{0.0f, 1.0f, 0.0f};
        b.rawNormal = m.d.normal;
        b.offset = m.on ? m.d.disp : Vec3{0.0f, 0.0f, 0.0f};
    }
    // 0xf56fe0 first reads the move stick (0x144db50: 0x348a6b0 on kMoveX / kMoveY): its angle into +0x80 (the lane
    // fan's direction), its magnitude into +0x84.
    float stickAngle;
    const float stickMag = f.input->stickPolar(&stickAngle);
    b.laneAngle = stickAngle;
    b.x84 = std::bit_cast<uint32_t>(stickMag);
    m.probe.frame(b, f.dt, m.pw);
    m.contour.setHunter(f.ledgeHunter);
    m.probe.contours(m.pw, m.contour);
    // HeroMacroState vf10 0xf1b350 wakes the assistant (0xf65ad0) when it sets bit 4 anew, during the states.
    Impl::AssistHost c(m, &f, b.active);
    if (b.active && !m.assistWall) wr::AssistWake(m.assist, c);
    m.assistWall = b.active;
    if (m.assistPhase3) {
        m.assistSweeps.clear();
        wr::AssistIssue(m.assist, c);
    }
}

void HostWallRun::probeBasis(const msm2::wallprobe::WallBasis& b) {
    Impl& m = *m_;
    if (m.on) throw std::logic_error("wall run: outside basis while in the wall run");
    m.basis = b;
    m.otherBasis = true;
}

void HostWallRun::probeWall(const Vec3& normal, const Vec3& offset, bool timed) { m_->probe.setWall(normal, offset, timed); }

const msm2::WallRunProbe& HostWallRun::wallRunProbe() {
    m_->syncProbe();
    return m_->wprobe;
}

bool HostWallRun::active() const { return m_->on; }
bool HostWallRun::jumping() const { return m_->jumping; }
bool HostWallRun::toLedge() const { return m_->toLedge; }
bool HostWallRun::animEntry() const { return m_->animEntry.active(); }
bool HostWallRun::idle() const { return m_->idle; }
bool HostWallRun::animToWallRun() const { return m_->animTo.active(); }
bool HostWallRun::leaping() const { return m_->leap.active(); }
bool HostWallRun::cornerHook() const { return m_->cornerHook.active(); }
bool HostWallRun::cornerSling() const { return m_->cornerSling.active(); }
bool HostWallRun::rangedEntry() const { return m_->rangedEntry.active(); }
bool HostWallRun::topMount() const { return m_->topMount.active(); }
const WallRunMove& HostWallRun::driver() const { return m_->d; }
const wr::WallRunJumpLocal& HostWallRun::jumpDriver() const { return m_->jd; }
const HostWallHunter& HostWallRun::hunter() const { return m_->hunter; }
HostWallHunter& HostWallRun::hunter() { return m_->hunter; }
WallProbeWorld& HostWallRun::probeWorld() { return m_->pw; }
const HostWallProbe& HostWallRun::probe() const { return m_->probe; }
const msm2::WallRunSteeringAssistant& HostWallRun::assistant() const { return m_->assist; }
const WallRunTuning& HostWallRun::tuning() const { return *m_->t; }

}  // namespace msm2host
