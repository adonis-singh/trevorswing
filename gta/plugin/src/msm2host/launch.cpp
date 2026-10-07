#include "actor_events.h"
#include "coll_answer.h"
#include "launch.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>

#include "camera_shake.h"
#include "graph_facing.h"
#include "ledgeworld.h"
#include "msm2/anim_facing.h"
#include "msm2/animgraph.h"
#include "msm2/launch_driver.h"
#include "msm2/launch_enter.h"
#include "msm2/launch_motion.h"
#include "msm2/launch_proc_enter.h"
#include "msm2/launch_select.h"
#include "msm2/ledge.h"
#include "msm2/math.h"
#include "perch.h"
#include "perks.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "webropes.h"

namespace msm2host {

namespace L = msm2::launch;
namespace lg = msm2::ledge;
namespace ag = msm2::animgraph;
namespace mv = msm2::mover;
using msm2::Mat3;
using msm2::Quat;

namespace {

// ---- tuning snapshot (tools/launch_tuning.py) --------------------------------------------------------------

struct ExitSet {
    bool present;
    L::PointLaunchExitDataSet set;
    L::PointLaunchMomentumExitBoostData momentum[8];
};
static_assert(sizeof(L::PointLaunchMomentumExitBoostData[8]) == 0x180);

struct LaunchTuning {
    L::HeroPointLaunchConfig cfg;
    uint32_t obstacle;
    ExitSet sets[5];  // by ApplyMode: kDefault, kIndoor, kOutdoor, kAutoVault, kPerchToPerch
    alignas(16) uint8_t driver[sizeof(L::ZipToPointLaunchLocal)];
    alignas(16) uint8_t proc[sizeof(L::ZipToPointLaunch)];
};

std::unique_ptr<LaunchTuning> loadLaunchTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short launch tuning file " + path);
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
    if (std::memcmp(magic, "TSPL0003", 8) != 0) throw std::runtime_error("bad launch tuning magic " + path);
    auto t = std::make_unique<LaunchTuning>();
    take(&t->cfg, sizeof t->cfg);
    t->obstacle = u32();
    for (ExitSet& s : t->sets) {
        s.present = u32() != 0;
        take(&s.set, sizeof s.set);
        take(s.momentum, sizeof s.momentum);
    }
    take(t->driver, sizeof t->driver);
    take(t->proc, sizeof t->proc);
    if (o != b.size()) throw std::runtime_error("trailing bytes in launch tuning file " + path);
    return t;
}

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("HostLaunch: LS has no ") + what);
}

// Payload types of the clip ranges and events the processor queries; the hero graph data must carry them.
constexpr uint32_t kLaunchEventTypes[] = {0x3bff28c9, 0x54638a5f, 0x430d2232, 0xafea2dde,
                                          0x4ca735f3, 0x3425fd39, 0xc2b52c3b, 0x9716c2cb};

Mat4 toMat4(const float (&m)[4][4]) {
    Mat4 r;
    std::memcpy(&r, m, sizeof r);
    return r;
}

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

Vec3 xformPoint(const Vec3& p, const Mat4& m) {
    return {p.x * m.r[0].x + p.y * m.r[1].x + p.z * m.r[2].x + m.r[3].x,
            p.x * m.r[0].y + p.y * m.r[1].y + p.z * m.r[2].y + m.r[3].y,
            p.x * m.r[0].z + p.y * m.r[1].z + p.z * m.r[2].z + m.r[3].z};
}

// With +0x500: hero component 0xc22b210's zero forms 0x350c8e0 / 0x350cab0 / 0x350c7e0 / 0x350cbb0 at rate 3 (the
// capsule, probe, +0xe0 and +0xbc channels' targets to zero).
void launchLiftsZero(const LaunchFrame& f) {
    mv::MoverLifts& l = *f.lifts;
    mv::MoverStandard& s = *reinterpret_cast<mv::MoverStandard*>(f.mover);
    mv::SetCapsuleLift(l, s, {0, 0, 0}, l.capsuleWorld, 3.0f, l.capsuleB1, l.capsuleCeiling);
    mv::SetLift(l.probe, s.offset, s.worldOffset, {0, 0, 0}, l.probe.world, 3.0f, l.probe.b1);
    mv::SetLift(l.lift4, s.offsetE0, s.worldE0, {0, 0, 0}, l.lift4.world, 3.0f, l.lift4.b1);
    mv::SetLift(l.lift3, s.offsetBC, s.worldBC, {0, 0, 0}, l.lift3.world, 3.0f, l.lift3.b1);
}

// The MoverStandard image's u32 at `off`: (v & keep) | set; returns the old value.
uint32_t moverBits(uint8_t* mover, uint32_t off, uint32_t keep, uint32_t set) {
    uint32_t v;
    std::memcpy(&v, mover + off, 4);
    const uint32_t r = (v & keep) | set;
    std::memcpy(mover + off, &r, 4);
    return v;
}

// 0x3509be0(mover + 0x5f4, &up): +0x5f4 = -up, surface normal +0x600 and reference up +0x60c = up.
void moverUp(uint8_t* mover, const Vec3& up) {
    const Vec3 neg = {-up.x, -up.y, -up.z};
    std::memcpy(mover + 0x5f4, &neg, 12);
    std::memcpy(mover + 0x600, &up, 12);
    std::memcpy(mover + 0x60c, &up, 12);
}

constexpr uint32_t kJump = 0xd69724b0;
constexpr uint64_t kBendableLine = 0xae9d900;  // ClassInfo the processor OnEnter asks for
constexpr float k1e30 = 1e30f;

}  // namespace

struct HostLaunch::Impl {
    std::unique_ptr<LaunchTuning> tun;
    SwingAnim& anim;
    tslp::LedgeWorld& ledges;
    HostPerch& perch;
    HostShakes& shakes;
    msm2::animgraph::Graph& graph;
    const PerkSet& perks;
    std::vector<L::LedgePathComponent> comps;  // per path (entity handle - 1)

    alignas(16) L::ZipToPointLaunchLocal d;
    alignas(16) L::ZipToPointLaunch p;
    bool live = false;
    bool pending = false;  // start() requested the launch; enter() has not run
    bool launched = false;  // d holds a launch's driver
    double enterTime = 0.0;
    L::PointLaunchTD td{};
    const LaunchFrame* f = nullptr;
    LaunchHost* host = nullptr;
    World* world = nullptr;
    float stepDt = 0.0f;     // dt of the processor step in progress (MoverMove integrates its velocity)
    Motion out{};            // processor motion of this frame
    uint32_t lastReq = 0;    // anim of the processor's last graph Request

    // Collision queries: handle (never 0 or 0xffff) -> result, kept until read or two frames old.
    struct Line {
        bool hit;
        Vec3 pos;
        float frac;
        uint32_t frame;
    };
    std::unordered_map<uint32_t, Line> lines;
    uint32_t nextHandle = 1;

    Impl(std::unique_ptr<LaunchTuning> tuning, tslp::LedgeWorld& lw, HostPerch& pc, HostShakes& sh, SwingAnim& a,
         const PerkSet& pk)
        : tun(std::move(tuning)), anim(a), ledges(lw), perch(pc), shakes(sh), graph(a.heroGraph()), perks(pk) {
        for (uint32_t type : kLaunchEventTypes) {
            bool any = false;
            for (const auto& [key, c] : graph.data().clips)
                for (const ag::ClipEvent& e : c.events) any |= e.type == type;
            if (!any) {
                char m[128];
                std::snprintf(m, sizeof m, "HostLaunch: hero graph data has no events of payload type %#x "
                              "(anim/graph_data.py EVENT_TYPES)", type);
                throw std::runtime_error(m);
            }
        }
        const tslp::View& v = ledges.view();
        comps.resize(v.header->path_count);
        for (uint32_t i = 0; i < v.header->path_count; i++) {
            const tslp::Path& path = v.paths[i];
            L::LedgePathComponent& c = comps[i];
            std::memset(&c, 0, sizeof c);
            c.Flags = uint32_t(path.flags);
            c.Flags2 = uint32_t(path.flags >> 32);
            uint8_t* raw = reinterpret_cast<uint8_t*>(&c);
            std::memcpy(raw + 0x82, &path.material, 2);
            raw[0x86] = path.flags2 | 0x80;
            c.Kind = path.perch_type;
        }
    }

    bool valid(uint64_t e) const { return e != 0 && e <= comps.size(); }
    const lg::CurveXform& xform(uint64_t e) const { return ledges.xform(uint32_t(e - 1)); }
    const lg::CurveXform* curve(uint64_t e) const {
        return valid(e) && uint8_t(xform(e).f5c >> 24) == 4 ? &xform(e) : nullptr;
    }
    static uint32_t entityOf(const L::EntHandle& h) {
        if (h.w[1] != 0) throw std::logic_error("HostLaunch: entity handle with a high word");
        return h.w[0];
    }
    Vec3 heroPos() const { return pos(f->hero); }
    float timeInState() const { return float(f->now - enterTime); }

    // 0x28cbd40 out +0x14: RootDelta (fn_28cbe50) over [0, 1e6], the instance's whole root translation.
    Vec3 clipRoot(const ag::Instance& in) const { return anim.rootMotion(in, 0.0f, 1e6f).t; }
    L::RootDelta rootDelta(const ag::Instance& in, float t0, float t1) const {
        const ag::Graph::RootPose r = anim.rootMotion(in, t0, t1);
        return {r.q, r.t};
    }
    // Layer 0's graph +0x538 record; the identity with layer 0 empty.
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance* c = graph.Current(0);
        return c ? anim.frameRoot(*c) : ag::Graph::RootPose{{0, 0, 0, 1}, {0, 0, 0}};
    }

    // 0x28c8f30's graph reads on the host graph's layer 0.
    struct FacingQ final : msm2::anim::FacingWorld {
        Impl& m;
        msm2::anim::ClipClock clock{};
        explicit FacingQ(Impl& i) : m(i) {}
        Mat4 ActorMatrix() override { return m.f->hero; }
        Mat4 ActorTransform() override { return m.f->hero; }
        float Dt() override { return m.stepDt; }
        const msm2::anim::ClipClock* Clip() override {
            const ag::Instance* c = m.graph.Current(0);
            if (!c) return nullptr;
            clock = {c->prevPhase, c->phase, c->duration};
            return &clock;
        }
        bool RootHold() override { return m.graph.flags48 >> 1 & 1; }
        Quat ClipRoot(float t0, float t1) override {
            const ag::Instance* c = m.graph.Current(0);
            return c ? m.anim.rootMotion(*c, t0, t1).q : Quat{0, 0, 0, 1};
        }
        Quat RootToEnd() override { return Layer0RootToEnd(m.anim, m.graph).q; }
        Quat FrameRoot() override { return m.frameRoot().q; }
    };

    uint32_t issue(bool hit, const coll::Hit& h) {
        const uint32_t handle = nextHandle;
        nextHandle = nextHandle == 0xfffe ? 1 : nextHandle + 1;
        lines[handle] = {hit, h.pos, h.fraction, f->frame};
        return handle;
    }
    // Coll_GetResult: a result only for a query that hit; the caller's handle is released.
    const Line* result(uint32_t handle) const {
        auto it = lines.find(handle);
        return it != lines.end() && it->second.hit ? &it->second : nullptr;
    }
    uint32_t sweep(const Vec3& a, const Vec3& b, float r, uint16_t mask) {
        coll::Hit h{};
        const bool hit = coll::sweep(*world, a, b, r, mask, h);
        return issue(hit, h);
    }

    // ---- hero graph ---------------------------------------------------------------------------------------
    struct GraphQ final : msm2::anim::AnimGraph {
        Impl& m;
        explicit GraphQ(Impl& i) : m(i) {}
        void SetVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
        float LayerTime(int layer) override { return m.graph.LayerTime(layer); }
        float LayerDuration(int layer) override { return m.graph.LayerDuration(layer); }
        float LayerPhase(int layer) override { return m.graph.LayerPhase(layer); }
        bool NearEnd(float thr, int layer) override { return m.graph.NearEnd(thr, layer); }
        void Restart(int layer) override { m.graph.Restart(layer); }
        void SetRate(float rate, int layer) override { m.graph.SetRate(rate, layer); }
        uint32_t Request(uint32_t anim, float blend) override {
            m.lastReq = anim;
            return m.graph.Request(anim, blend);
        }
        bool LayerInstance(int layer) override { return m.graph.LayerInstance(layer); }
        bool HandleInstance(uint32_t handle) override { return m.graph.HandleInstance(handle); }
        void SetInstanceFlag(uint32_t hash) override { m.graph.SetInstanceFlag(hash); }
        void TrackerReset() override { m.graph.TrackerReset(); }
    };

    // ---- transition ---------------------------------------------------------------------------------------
    struct TmQ final : L::TmQueries {
        Impl& m;
        bool requested = false;
        explicit TmQ(Impl& i) : m(i) {}
        const L::PerchRecord* Target() override { return m.perch.resolvedTarget(m.f->frame); }
        const L::PerchRecord* TargetAlt() override { return m.host->TargetAlt(); }
        bool TransitionPerch(bool same) override { return m.host->TransitionPerch(same); }
        bool Entity(const L::EntHandle& handle, uint32_t* id, const L::LedgePathComponent** ledge, bool* customLaunch,
                    L::EntHandle* entity) override {
            const uint32_t e = entityOf(handle);
            if (!m.valid(e)) return false;
            *id = e;
            *ledge = &m.comps[e - 1];
            *customLaunch = false;
            *entity = handle;
            return true;
        }
        bool Trigger(uint32_t hash) override { return m.host->Pressed(hash, 0.2f); }
        bool Gate() override { return m.host->Gate(); }
        Vec3 ToLocal(const L::EntHandle& entity, const Vec3& w) override {
            return xformPoint(w, msm2::Inverse(m.xform(entityOf(entity)).m));
        }
        Vec3 ToWorld(const L::EntHandle& entity, const Vec3& l) override {
            return xformPoint(l, m.xform(entityOf(entity)).m);
        }
        L::EntHandle Handle48(bool) override { return L::EntHandle{}; }  // STAND-IN: no plant entity on the host
        float PerchDist() override { unreachable("TM+0x658 +0x1c0 object"); }
        uint32_t CustomAnim() override { unreachable("CustomPointLaunch"); }
        bool CustomModeA() override { unreachable("CustomPointLaunch"); }
        bool CustomPickA(L::EntHandle*, const Vec3&, const Vec3&) override { unreachable("CustomPointLaunch"); }
        bool CustomModeB(L::EntHandle*, const Vec3&) override { unreachable("CustomPointLaunch"); }
        bool CustomModeB2() override { unreachable("CustomPointLaunch"); }
        bool CustomEntityDist(const L::EntHandle&, const Vec3&, float*) override { unreachable("CustomPointLaunch"); }
        bool Request(uint32_t cls, const L::PointLaunchTD& t) override {
            if (cls != L::kClassPointLaunch) return false;  // HeroStateZipToWallCrack (LedgePath kind 9) is not hosted
            m.td = t;
            requested = true;
            return true;
        }
        // The TM's ledge branch needs TM +0x7ff bit 2 (indoors, 0x11389b0) or LedgePath +0x78 bit 15; the host is
        // never indoors and no LS ledge path kind sets bit 15.
        bool RequestLedge(uint32_t, const L::PerchRecord&) override { unreachable("ScaledAnimToLedge"); }
        void ClearTarget() override { L::LockTarget(m.perch.targeting()); }
        void SetTarget(uint32_t id) override { L::SetForcedId(m.perch.targeting(), id); }
        void SetTargetOwner() override { unreachable("ScaledAnimToLedge"); }
        void Sound(uint32_t hash) override { sendActorEvent(hash); }
    };

    // ---- driver OnEnter -----------------------------------------------------------------------------------
    struct EnterQ final : L::EnterQueries {
        Impl& m;
        explicit EnterQ(Impl& i) : m(i) {}
        void BaseEnter(L::ZipToPointLaunchLocal& d) override {
            // StateDriverBase::OnEnter 0x3678b70 -> State::OnEnter 0x3673ab0.
            const uint8_t f21 = reinterpret_cast<const uint8_t*>(&m.td)[0x21];
            d.base[0xe8] |= 4;
            d.base[0xe9] = f21;
            d.base[0x100] = f21;
        }
        uint32_t HandleId(const L::EntHandle& h) override { return entityOf(h); }
        bool EntityWorld(uint32_t id, Mat4* out) override {
            if (!m.valid(id)) return false;
            *out = m.xform(id).m;
            return true;
        }
        uint64_t Entity(uint32_t id) override { return m.valid(id) ? id : 0; }
        uint64_t Root(uint64_t) override { return 0; }  // LedgePaths have no mover
        const L::LedgePathComponent* Ledge(uint64_t e) override { return &m.comps[e - 1]; }
        Vec3 HeroPos() override { return m.heroPos(); }
        const L::HeroPointLaunchConfig& Config() override { return m.tun->cfg; }
        const L::CustomPointLaunchComponent* CustomLaunch(uint64_t) override { return nullptr; }
        bool CustomLaunchSet(const L::CustomPointLaunchComponent&) override { unreachable("CustomPointLaunch"); }
        void TrackerHint() override { m.host->TrackerHint(); }
        void Sound(uint32_t hash) override { sendActorEvent(hash); }
        void HeroSignal() override {}     // STAND-IN: no listener
        bool MoverSample(float* v) override {
            *v = m.f->moverSpeed;
            return true;
        }
        void Hint(L::ZipToPointLaunchLocal&) override { m.host->AbilityLock(true); }
    };

    // ---- driver CheckTransitions -------------------------------------------------------------------------
    struct ExitQ final : L::ExitQueries {
        Impl& m;
        L::QueryEngine& qe;
        bool left = false;  // a host transition was taken (CheckTransitions may still return 0)
        bool fell = false;  // that transition went to HeroStateFall
        ExitQ(Impl& i, L::QueryEngine& e) : m(i), qe(e) {}
        bool took(bool t) {
            left |= t;
            return t;
        }
        bool ProcDone() override { return L::ProcDone(m.p); }
        bool ProcE890() override { return L::ApproachDone(m.p, qe); }
        uint8_t ProcFfe0() override { return L::ProcF509(m.p); }
        bool TmToTarget(uint8_t arg) override { return took(m.host->ToTarget(arg)); }
        bool TmFall(const Vec3& v) override {
            fell = m.host->Fall(v);
            return took(fell);
        }
        bool DodgeResult() override { return m.result(m.d.DodgeHandle) != nullptr; }
        bool PathResult(int i) override { return m.result(m.d.PathHandle[i]) != nullptr; }
        float PathFrac0() override { return m.result(m.d.PathHandle[0])->frac; }
        bool ProcFlying() override { return L::IntroGroup(m.p); }
        float ProcA0() override { return L::TimeToTarget(m.p, qe); }
        bool Window(int k) override { return L::Window(m.p, k != 0, qe); }
        bool Tm86e0() override { return m.host->Tm86e0(); }
        bool PlantedAnim() override { unreachable("TM+0x658 +0x1c0 object (planted anim, +0x3a7 bit 6)"); }
        bool Proc0fd0() override { return L::WindowEnd(m.p, qe); }
        bool Tm170(float t) override { return took(m.host->Tm170(t)); }
        bool TmJump(uint32_t flag) override { return took(m.host->TmJump(flag)); }
        uint8_t ProcFfc0() override { return L::ProcWindowAlt(m.p); }
        bool TmLedgePerch(uint32_t mode, float dist) override { return took(m.host->LedgePerch(mode, dist)); }
        bool TargetActive() override { return m.valid(m.d.TargetId); }
        void TrackerFallMode0() override { m.host->TrackerFallMode0(); }
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        bool Proc0500() override { return L::CanLaunch(m.p, qe); }
        bool CustomLive() override {
            if (m.d.ObstacleHandle != 0) unreachable("CustomPointLaunch");
            return false;
        }
        bool CustomActive() override { unreachable("CustomPointLaunch"); }
        bool CustomHandspring() override { unreachable("CustomPointLaunch"); }
        bool LandingLive() override {
            if (m.d.Handle2e0.w[0] != 0 || m.d.Handle2e0.w[1] != 0) unreachable("CustomPointLaunch landing");
            return false;
        }
        bool LandingLedgePath() override { unreachable("CustomPointLaunch landing"); }
        bool ToLedge(uint32_t) override { unreachable("CustomPointLaunch landing"); }
        bool ToGround() override { unreachable("CustomPointLaunch handspring"); }
        bool ToVault() override { unreachable("CustomPointLaunch handspring"); }
    };

    // ---- driver OnExit ------------------------------------------------------------------------------------
    struct ExitFxQ final : L::ExitFx {
        Impl& m;
        explicit ExitFxQ(Impl& i) : m(i) {}
        void BaseExit() override {}
        void EndDepthOfField() override {}  // STAND-IN: no depth of field on the host
        bool CameraManager() override { return true; }
        void ResetCameraManager(uint32_t shake) override {
            m.host->CameraExitReset();
            m.shakes.stop(shake, 0.25f);
        }
        uint32_t CameraMode() override { return uint32_t(m.host->CameraForcedMode1()); }
        void TrackerPerch() override { m.host->TrackerPerch(); }
        void CameraF7bfc0() override { m.host->CameraClearMode1(); }
        void CameraF7e040() override { m.host->Camera().PivotRelease(); }
        void CameraSet80() override { m.host->CameraTargetMode(); }
        // +0x1bc is the re-aim's slot 0 settle (vf23). cm +0x238 + 4 * slot (0x105c260) are the slots of the
        // camera at cm+0x1ac, which the host does not have.
        uint32_t CameraTarget(int i) override { return i == 0 ? m.host->CameraSlot0() : 0; }
        void ReleaseCameraTarget(int i) override {
            if (i != 0) throw std::logic_error("launch OnExit: 0x105c260 release of the cm+0x1ac camera's slot");
            m.host->CameraSlot0Release();
        }
        // A settle no longer in slot 0 has left the host camera already.
        void DestroyEntity(uint32_t) override {}
        void HeroF144c5b0() override { m.host->AbilityLock(false); }
        void Obj60() override {}         // STAND-IN: no listener
        void ObjA0() override {}
        void ResetTracker() override { m.host->TrackerReset(); }
        void Sound(uint32_t hash) override { sendActorEvent(hash); }
        void TrackerLaunch(float stick, float power) override { m.host->TrackerLaunch(stick, power); }
        void PerchLockDelay(float v) override { L::SetLockDelay(m.perch.targeting(), v); }
        void ConsumeJump() override { m.host->Consume(kJump); }
        // HeroPointLaunchEvent, LaunchPower +0x138; the target entity's fields and its LedgePath query are not hosted
        // (false: no LedgePath component).
        bool LaunchSound(uint32_t boostFx) override {
            std::memcpy(sendActorEvent(0x66e6ec03) + 0x138, &boostFx, 4);
            return false;
        }
        void Focus(float) override {}
        const uint8_t* TraversalConfig() override { return nullptr; }  // no [cache+0x188] rumble on the host
        void RumbleA(float) override {}
        void RumbleB(float) override {}
        const uint8_t* PointLaunchConfig() override { return reinterpret_cast<const uint8_t*>(&m.tun->cfg); }
        void CameraShake(uint64_t shake) override { m.shakes.spawn(shake, false, false); }
    };

    // ---- processor OnExit ----------------------------------------------------------------------------------
    // WebLines on the hero's WebRopes. The far end is the target's LedgePath entity (or its point when the
    // entity is 0 or not a LedgePath).
    struct WebQ final : L::WebLineEngine {
        Impl& m;
        explicit WebQ(Impl& i) : m(i) {}
        float TimeInPhase() override { return m.graph.LayerTime(0); }
        void ReserveSpace(uint32_t handle, const Vec3&) override {
            if (handle != 0) unreachable("ManualSpaceReservation 0xb262970");
        }
        bool Ropes() override { return true; }
        uint64_t RopeAsset(uint64_t ref) override { return m.f->webs->asset(ref); }
        void Acquire(uint32_t* h, int32_t kind, int32_t slot, uint64_t cfg) override {
            m.f->webs->acquire(h, kind, slot, cfg, 0, 0);
        }
        void SetFarEntity(uint32_t h, uint32_t entity, const Vec3& p) override { m.f->webs->farEntity(h, entity, p, false); }
        void ReleaseHandle(uint32_t* h) override { m.f->webs->release(h, false, false); }
        void ReleaseDelayed() override { m.f->webs->releaseDelayed(); }
    };

    struct ProcExitQ final : L::ProcExitEngine {
        Impl& m;
        explicit ProcExitQ(Impl& i) : m(i) {}
        void BaseExit() override {}
        uint8_t* Mover() override { return m.f->mover; }
        void MoverFlagsClear() override { moverBits(m.f->mover, 0x77c, ~0xa0u, 0); }
        void MoverTimeScales() override { launchLiftsZero(*m.f); }
        void MoverUp(const Vec3& up) override { moverUp(m.f->mover, up); }
        void RiderRelease() override { m.host->RiderRelease(); }
        void TargetExit() override {}        // STAND-IN: no target path component 0xae9d900
        void MoverManagerExit() override {}  // STAND-IN: HeroMoverManager velocity offsets not hosted
        void TrackerExit() override { m.host->TrackerExit(); }
        void GraphRestart() override { m.graph.Restart(0); }
        void Signal(uint32_t) override {}  // STAND-IN: no listener
        void WebLines(bool stop) override { L::WebLines(m.p, stop, m.webQ); }
        bool ReservationRelease() override {
            if (m.p.HeroComp1c != 0) unreachable("ManualSpaceReservation 0xb262970");
            return false;
        }
        void CustomActorExit() override {
            if (m.p.CustomActor != 0) unreachable("CustomPointLaunch actor");
        }
        void ObjClear(uint32_t) override {}  // STAND-IN: [cache+0xa8] object not on the host
        void Flag2a8() override {}           // STAND-IN: [cache+0x2a8] object not on the host
        void GraphHash(uint32_t var, uint32_t value) override { m.graph.SetVarInt(var, int32_t(value)); }
        void ExitMessage(uint32_t) override {}  // STAND-IN: no message list 0xbb51c20
    };

    // ---- driver batch B, exit probe, sounds, fade ------------------------------------------------------
    struct BatchQ final : L::BatchQueries {
        Impl& m;
        L::EnterQueries& enter;
        BatchQ(Impl& i, L::EnterQueries& e) : m(i), enter(e) {}
        Mat4 Hero() override { return m.f->hero; }
        uint32_t DodgeSphere(const Vec3& at, float radius) override {
            return m.sweep(at, at, radius, coll::presetMask(3));
        }
        bool ProcFlying() override { return L::IntroGroup(m.p); }
        bool Window0() override { return L::WindowPhase(m.p); }
        Mat4 ProcTarget() override { return toMat4(m.p.Target); }
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        const lg::CurveXform* TargetPath() override { return m.curve(m.d.TargetId); }
        float PathClosestT(const lg::CurveXform& x, const Vec3& pt) override {
            float t;
            lg::ClosestSplineWorld(x, pt, &t, nullptr, 8);
            return t;
        }
        Vec3 PathTangent(const lg::CurveXform& x, float t) override { return lg::Tangent(x.curve, t); }
        uint32_t Sweep(const Vec3& a, const Vec3& b, float r) override { return m.sweep(a, b, r, coll::presetMask(5)); }
        void EntityMatrices(L::ZipToPointLaunchLocal& d) override { L::UpdateEntityMatrices(d, enter); }
        void DepthOfField(bool, float) override {}  // STAND-IN: no depth of field on the host
    };

    struct MotionQ final : L::MotionWorld {
        Impl& m;
        explicit MotionQ(Impl& i) : m(i) {}
        Mat4 ProcTarget() override { return toMat4(m.p.Target); }
        bool HitPos(uint32_t h, Vec3* out) override {
            const Line* l = m.result(h);
            if (l) *out = l->pos;
            m.lines.erase(h);
            return l != nullptr;
        }
        uint32_t Sweep(const Vec3& a, const Vec3& b, float r) override { return m.sweep(a, b, r, coll::presetMask(3)); }
        bool ProcFlying() override { return L::IntroGroup(m.p); }
        void Sound(uint32_t hash) override { sendActorEvent(hash); }
        void SoundParam(uint32_t hash, uint32_t value) override { std::memcpy(sendActorEvent(hash) + 0x138, &value, 4); }
        // The fade object is the flight shake: amplitude +0x270 and time rate +0x274.
        void Fade(uint32_t handle, float v) override {
            if (msm2::camerashake::Instance* s = m.shakes.resolve(handle)) s->Amplitude = s->TimeRate = v;
        }
        // HeroCameraConfig ShakePointLaunchFlight (configs/camerashake/camerashake_PointLaunch_Flight.config).
        uint32_t FlightShake() override { return m.shakes.spawn(0x832e6c2508e29f03, false, true); }
        void ReleaseShake(uint32_t id) override { m.shakes.stop(id, 0.25f); }  // 0x1062330(cm, id, 0.25)
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        float TimeInState() override { return m.timeInState(); }
    };

    // ---- driver camera vf20..vf27 --------------------------------------------------------------------------
    struct CameraQ final : L::LaunchCameraQueries {
        Impl& m;
        explicit CameraQ(Impl& i) : m(i) {}
        bool Flying() override { return L::IntroGroup(m.p); }
        bool Window0() override { return L::WindowPhase(m.p); }
        float TimeToTarget() override { return L::TimeToTarget(m.p, m.procQ); }
        float TimeToFinish() override { return L::TimeToFinish(m.p, L::TimeToTarget(m.p, m.procQ), m.procQ); }
        Mat4 ProcTarget() override { return toMat4(m.p.Target); }
        Vec3 ActorPosition() override { return m.heroPos(); }
        Mat4 Hero() override { return m.f->hero; }
        Vec3 MoverVelocity() override { return m.f->moverVelPlatform; }
        Vec3 MoverSurfaceNormal() override {
            Vec3 n;
            std::memcpy(&n, m.f->mover + 0x600, sizeof n);
            return n;
        }
        float TimeInState() override { return m.timeInState(); }
        bool TargetMover() override { return false; }  // LedgePaths have no mover
        void HeroLocal12c(float) override {}  // STAND-IN: no HeroLocal ([cache+0xa0]) on the host
        bool FloorHit(uint32_t h, Vec3* pos) override {
            const Line* l = m.result(h);
            if (l) *pos = l->pos;
            m.lines.erase(h);
            return l != nullptr;
        }
        uint32_t FloorSweep(const Vec3& from, const Vec3& to) override {
            return m.sweep(from, to, 0.2f, coll::presetMask(5));
        }
    };

    // ---- processor ----------------------------------------------------------------------------------------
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
            const msm2::animgraph::Instance* in = m.graph.Current(0);
            if (!in) return false;
            *phase = in->phase;
            *duration = in->duration;
            *rate = in->rate;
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
        L::RootDelta Root(float t0, float t1) override {
            const ag::Instance* in = m.graph.Current(0);
            if (!in || in->cls->hash() != m.p.PhaseFly)
                throw std::logic_error("HostLaunch: root delta while layer 0 does not play the fly class");
            return m.rootDelta(*in, t0, t1);
        }
    };

    struct ProcQ final : L::ProcEngine {
        Impl& m;
        WarpQ warp;
        FacingQ facing;
        explicit ProcQ(Impl& i) : m(i), warp(i), facing(i) {}
        Mat4 HeroMatrix() override { return m.f->hero; }
        float TimeInPhase() override { return m.graph.LayerTime(0); }
        // !(graph +0xa0 bit 0) || graph +0xa8 bit 0: +0xa0 bit 0 was set on every phase change of dev/launch-19/-20
        // and +0xa8 bit 0 on the last call of each phase, i.e. the layer 0 clip reached its end.
        bool LayerDone() override { return m.graph.NearEnd(0.0f, 0); }
        bool NearEnd(float thr) override { return m.graph.NearEnd(thr, 0); }
        bool TargetVelocity(Vec3*) override { return false; }  // LedgePaths have no mover
        float TimeToTarget() override { return L::TimeToTarget(m.p, *this); }
        bool Layer0Phase(float* phase) override {
            const msm2::animgraph::Instance* in = m.graph.Current(0);
            if (!in) return false;
            *phase = in->prevPhase;
            return true;
        }
        float RequestedDuration() override {
            const int layer = int(m.graph.data().Class(m.lastReq).layer());
            const auto& list = m.graph.Layer(layer);
            if (list.empty()) throw std::logic_error("HostLaunch: RequestedDuration without a requested instance");
            return list.back()->duration;
        }
        void ZipSpeedSetup() override {
            if (m.p.AltSetup)
                L::ZipSpeedSetupAlt(m.p, m.heroPos(), m.f->moverVelPlatform);
            else
                L::ZipSpeedSetup(m.p, m.tun->cfg, m.heroPos(), 0.0f);  // intercept 0x139e910 is 0 without a mover
        }
        void IntroAttach() override { moverBits(m.f->mover, 0x154, ~0u, 1); }
        Vec3 MoverVelocity() override { return m.f->moverVel; }
        bool TrackerVelocity(Vec3* v) override {
            *v = m.f->trackerWallNormal;
            return true;
        }
        float MoverHeight() override { return m.f->moverHeight; }
        float MoverF6dc() override { return m.f->moverF6dc; }
        void PlantedMessages() override {}  // STAND-IN: no listener
        void WindowDetach() override {}
        uint8_t TargetKind() override { return m.valid(m.p.TargetHandle) ? m.comps[m.p.TargetHandle - 1].Kind : 0; }
        void SetGraphHash(uint32_t var, uint32_t value) override { m.graph.SetVarInt(var, int32_t(value)); }
        void BendableNotify() override {}  // the tracker ledge's entity has no BendableLine (0xae9d900) on LS
        void WarpInit() override {
            // Every launch warp init of dev/launch-17..-20 (14) looked up -1 for all four config hashes.
            L::WarpInitArgs a{};
            a.Hero = 1;
            a.Comp = 1;
            a.Clip = m.p.PhaseFly;
            for (float& c : a.Config) c = -1.0f;
            a.Duration = RequestedDuration();
            a.HasComp = true;
            a.Complete = false;
            L::WarpInit(m.p.Warp, a, warp);
        }
        void TrackerLedge() override {
            lg::Entry e{};
            lg::SetRef(e, m.p.TargetHandle, m.p.LedgeT, 0, nullptr, m.ledges);
            m.host->TrackerLedge(e);
        }
        void GraphFlag() override { m.graph.SetVarInt(0x65df552d, 0); }  // 0x28ceaf0 bool variable
        void HeroF32780() override { m.host->TrackerF32780(); }
        void ObjSetFlag(uint32_t, bool) override {}  // STAND-IN: no listener
        // 0x13a4630: the tracker ledge ref, its entity live, refreshed (0xfaa060); the BendableLine notify after it
        // has no component on LS.
        bool TrackerPoint(Vec3* pt) override {
            lg::Entry e = m.f->trackerLedge;
            if (!m.valid(e.handle)) return false;
            lg::UpdateRef(e, m.ledges);
            *pt = e.point;
            return true;
        }
        // 0x28ccad0: the graph +0x628 cache of 0x28cbe50 over [0, 1e6] for layer 0's current instance.
        Quat LayerRootQuat() override { return ClipRootDelta().q; }
        // Graph +0x5b0: the latest native advance's marked-subtree root-from-start cache.
        void GraphRootPose(Quat* q, Vec3* t) override {
            (void)layer0();  // retain the required layer-0 instance guard
            const ag::Graph::RootPose r = m.anim.rootFromStart();
            *q = r.q;
            *t = r.t;
        }
        // 0x2beead0(Probe[0]) (false for 0xffff), then Coll_GetResult of both, each releasing its handle.
        bool IntroProbeHit(L::ZipToPointLaunch& p) override {
            uint32_t h[2];
            std::memcpy(h, p.Probe, sizeof h);
            if (h[0] == 0xffff) return false;
            const bool hit = (m.result(h[0]) != nullptr) | (m.result(h[1]) != nullptr);
            const uint32_t none[2] = {0xffff, 0xffff};
            std::memcpy(p.Probe, none, sizeof none);
            return hit;
        }
        float TimeInState() override { return m.timeInState(); }
        // Graph +0x54c: this frame's root translation in the root's frame at the step's start (frameRoot).
        Vec3 GraphRootVelocity() override { return m.frameRoot().t; }
        Vec3 ClipRootMotion() override {
            const ag::Instance* in = m.graph.Current(0);
            if (!in) throw std::logic_error("HostLaunch: clip root motion with layer 0 empty");
            return m.clipRoot(*in);
        }
        bool RequestFacing(Vec3* fwd, const L::FacingRequest& r) override {
            const msm2::wallrun::FacingRequest req{r.Dir, r.MaxRate, r.F10, r.F14, r.F18, r.F19, r.F1a};
            return msm2::anim::RequestFacing(req, fwd, facing);
        }
        void ApplyHold(const L::HoldStep& s) override {
            if (s.SetUp) {
                std::memcpy(m.f->mover + 0x104, &s.Up, 12);
                moverUp(m.f->mover, s.Up);
            }
            m.out.disp = s.Vel;
            m.out.facing = s.Basis.r[2];
            m.out.setUp = s.SetUp;
            m.out.up = s.Up;
        }
        void HeroMove(const L::FlightStep& s) override {
            m.out.disp = s.Disp;
            m.out.facing = s.Facing;
        }
        void MoverMove(const L::RootStep& s) override {
            m.out.disp = {s.Vel.x * m.stepDt, s.Vel.y * m.stepDt, s.Vel.z * m.stepDt};
            m.out.facing = s.Facing;
        }
        // 0x28cc260 reads an int variable; nothing on the host sets 0x5398d53b, and Graph::Var reads an unset
        // variable as 0 (it aborts on a set int variable until Graph has an int getter).
        uint32_t GraphHash(uint32_t var) override { return __builtin_bit_cast(uint32_t, m.graph.Var(var)); }
        bool WindowClipRange(uint32_t clipHash, float* range) override {
            if (clipHash == 0) return false;
            const auto e = m.graph.FirstEvent(m.graph.Probe(clipHash), 0x3bff28c9);
            *range = e ? e->time : -1.0f;
            return true;
        }
        void FlightDoneMessage(uint32_t) override {}  // STAND-IN: no listener
        L::WarpEngine& Warp() override { return warp; }
        void TargetNotify() override {}     // no BendableLine component on LS LedgePaths
        void MoverTimeScales() override { launchLiftsZero(*m.f); }
        const ag::Instance& layer0() {
            const ag::Instance* in = m.graph.Current(0);
            if (!in) throw std::logic_error("HostLaunch: root motion with layer 0 empty");
            return *in;
        }
        L::Layer0Inst Layer0Instance() override {
            const ag::Instance& in = layer0();
            return {in.phase, in.duration, in.rate};
        }
        // 0x28cbcf0 and 0x28cbd60 both run 0x28cbdd0 on layer 0's current instance, 0x28cbcf0 over [0, 1e6].
        L::RootDelta ClipRootDelta() override { return m.rootDelta(layer0(), 0.0f, 1e6f); }
        L::RootDelta Layer0Root(float t0, float t1) override { return m.rootDelta(layer0(), t0, t1); }
        L::RootDelta GraphRoot(float t0, float t1) override { return m.rootDelta(layer0(), t0, t1); }
        Vec3 ActorPosition() override { return m.heroPos(); }
        void WallNormalSet(const Vec3&) override {}  // STAND-IN: hero component +0xea0 not on the host
        uint32_t SlingSweep(const Vec3& a, const Vec3& b, float r) override {
            return m.sweep(a, b, r, coll::presetMask(5));
        }
        void WebLines() override { L::WebLines(m.p, false, m.webQ); }
    };

    struct PEnterQ final : L::EnterEngine {
        Impl& m;
        explicit PEnterQ(Impl& i) : m(i) {}
        static uint64_t id(const L::Entity* e) { return reinterpret_cast<uint64_t>(e); }
        void StateEnter() override { m.p.base1c[0xe8 - 0x1c] |= 4; }  // State::OnEnter 0x3673ab0
        uint32_t HandleId(const L::EntHandle& h) override { return entityOf(h); }
        uint32_t HeroComp1c() override { return 0; }  // no hero component 0xb262970 on the host
        const L::Entity* Resolve(uint32_t handle) override {
            return m.valid(handle) ? reinterpret_cast<const L::Entity*>(uint64_t(handle)) : nullptr;
        }
        Mat4 EntityWorld(const L::Entity* e) override { return m.xform(id(e)).m; }
        bool HasComponent(const L::Entity*, uint64_t classInfo) override {
            if (classInfo != kBendableLine) throw std::logic_error("HostLaunch: unexpected component query");
            return false;
        }
        const lg::CurveXform* Curve(const L::Entity* e) override { return m.curve(id(e)); }
        Vec3 CurvePoint(const lg::CurveXform& x, float t) override { return lg::PointWorld(x, t); }
        float CurveLength(const lg::CurveXform& x) override {  // 0x310ec80
            return x.curve.samples ? x.curve.samples[x.curve.nsamples - 1] : 0.0f;
        }
        Vec3 CurveTangent(const lg::CurveXform& x, float t) override { return lg::Tangent(x.curve, t); }
        Vec3 ActorPosition() override { return m.heroPos(); }
        bool BoneLocator(const L::Entity*, uint8_t) override { unreachable("bone locator component"); }
        bool CustomLaunch(const L::Entity*) override { return false; }
        void PlatformAttach(uint32_t) override {}
        uint64_t Mover(const L::Entity*) override { return 0; }
        void SetObjFlags(uint32_t) override {}  // STAND-IN: no listener
        void HeroSignal() override {}
        void MoverFlags() override { moverBits(m.f->mover, 0x77c, ~0u, 0xa0); }
        bool TakeMoverBit18() override { return moverBits(m.f->mover, 0x154, ~0x40000u, 0) & 0x40000; }
        void TrackerFlag() override {}  // STAND-IN: both writes are read only by HeroMoverManager 0x10bb420, not on the host
        bool CustomActor(const L::Entity*, uint32_t*) override { return false; }
        void Effect230() override {}
        void EnterMessages(const L::Entity*) override {}  // STAND-IN: no listener
        // 0x1399e70 with +0x500: 0x350d190(&v, 1, 0, 1, 0), 0x350d2f0, 0x350d030, 0x350d4b0(&v, 1, 0, 1), v = +0xd24.
        void LiftFeet() override {
            mv::MoverLifts& l = *m.f->lifts;
            mv::MoverStandard& s = *reinterpret_cast<mv::MoverStandard*>(m.f->mover);
            const Vec3 v = l.capsule;
            mv::SetCapsuleLift(l, s, v, 1, 0.0f, 1, 0);
            mv::SetLift(l.probe, s.offset, s.worldOffset, v, 1, 0.0f, 1);
            mv::SetLift(l.lift4, s.offsetE0, s.worldE0, v, 1, 0.0f, 1);
            mv::SetLift(l.lift3, s.offsetBC, s.worldBC, v, 1, 0.0f, 1);
        }
        void ClearTracker8() override {}
        void PathNotify(const L::Entity*) override {}  // no BendableLine component on LS LedgePaths
        void HeroCompA0() override {}
        // 0x28ce180 + 0x28b6720: a fresh instance of the class bound to the graph's variables (Graph::Probe,
        // which lives until the next Advance). Handle 0 requests nothing.
        std::unordered_map<uint32_t, const ag::Instance*> probes;
        const ag::Instance& inst(const L::ClipInst& c) const { return *probes.at(c.Handle); }
        L::ClipInst Clip(uint32_t hash) override {
            if (hash == 0) return {0, false, 0, 0.0f};
            const ag::Instance& in = m.graph.Probe(hash);
            probes[in.handle] = &in;
            return {in.handle, true, hash, in.duration};
        }
        // 0x3257000 = 0x28d7820: the first event of the payload type, its time; -1 without one.
        float ClipRange(const L::ClipInst& c, uint32_t tag) override {
            const auto e = m.graph.FirstEvent(inst(c), tag);
            return e ? e->time : -1.0f;
        }
        const ag::ClipEvent* last = nullptr;  // event of the last ClipEvent
        bool ClipEvent(const L::ClipInst& c, uint32_t tag, float* time) override {
            const auto e = m.graph.FirstEvent(inst(c), tag);
            if (!e) return false;
            last = e->ev;
            *time = e->time;
            return true;
        }
        // StartWebLineEvent (ctor 0x20defa0, defaults vf10 0x20f51e0): +0x138 HandType (WebLineHandOf); +0x164 the
        // RopeConfig asset id (WebLineRopeOf, zeroed by default).
        L::ZipEventPayload ZipPayload() override {
            L::ZipEventPayload r{};
            const uint64_t rope = WebLineRopeOf(*last);
            std::memcpy(r.Data, &rope, sizeof r.Data);
            r.Mode = WebLineHandOf(*last);
            return r;
        }
        // Payload 0x23cb450 zeroes +0x138..+0x14f; no 0x9716c2cb event in the hero's data sets a member.
        uint32_t PlantPayload() override {
            if (!last->fields.empty()) throw std::logic_error("HostLaunch: planted event 0x9716c2cb with members");
            return 0;
        }
        Vec3 ClipRoot(const L::ClipInst& c) override { return m.clipRoot(inst(c)); }
        void GraphBool(uint32_t hash, bool v) override { m.graph.SetVarInt(hash, v); }  // 0x28ceaf0 bool variable
    };

    GraphQ graphQ{*this};
    EnterQ enterQ{*this};
    ExitFxQ exitFx{*this};
    WebQ webQ{*this};
    ProcExitQ pexitQ{*this};
    BatchQ batchQ{*this, enterQ};
    MotionQ motionQ{*this};
    CameraQ cameraQ{*this};
    ProcQ procQ{*this};
    PEnterQ penterQ{*this};

    void begin(const LaunchFrame& fr, LaunchHost* h, World* w) {
        f = &fr;
        host = h;
        world = w;
    }
    void end() {
        f = nullptr;
        host = nullptr;
        world = nullptr;
    }
    void prune() {
        for (auto it = lines.begin(); it != lines.end();)
            it = it->second.frame + 2 <= f->frame ? lines.erase(it) : std::next(it);
    }
    // The getters 0x107ddf0 (kPerchToPerch), 0x107d6a0 (kAutoVault) and 0x107c920 (kIndoor when 0x11389b0, else
    // kOutdoor, else kDefault) search the hero config's array by ApplyMode, after MSM2's point launch setup
    // volumes (0x1452810: indoor, open water), which GTA does not have.
    const ExitSet& exitSet() const {
        auto mode = [&](int k) -> const ExitSet& {
            if (!tun->sets[k].present)
                throw std::runtime_error("HostLaunch: exit data set ApplyMode " + std::to_string(k) + " not in the snapshot");
            return tun->sets[k];
        };
        if (d.Flags3a5 & 8) return mode(4);
        if (d.Flags3a9 & 1) return mode(3);
        const int k = (f->tm->F7ff & 4) ? 1 : 2;
        return tun->sets[k].present ? tun->sets[k] : mode(0);
    }
};

HostLaunch::HostLaunch(const std::string& tuningPath, tslp::LedgeWorld& ledges, HostPerch& perch, HostShakes& shakes,
                       SwingAnim& anim, const PerkSet& perks)
    : m_(std::make_unique<Impl>(loadLaunchTuning(tuningPath), ledges, perch, shakes, anim, perks)) {
    reset();
}

HostLaunch::~HostLaunch() = default;

void HostLaunch::reset() {
    m_->live = false;
    m_->pending = false;
    m_->lines.clear();
    m_->nextHandle = 1;
}

HostLaunch::Start HostLaunch::start(uint32_t flags, uint32_t arg3, const LaunchFrame& f, LaunchHost& h) {
    Impl& m = *m_;
    if (m.live || m.pending) throw std::logic_error("HostLaunch: start while a launch is requested or active");
    m.begin(f, &h, nullptr);
    const L::PerchTargeting& t = m.perch.targeting();
    const L::TmInputs in{f.trackerSpeed, t.Lock, t.LockReady, t.ForcedId, f.input, false, f.frame};
    Impl::TmQ q(m);
    const L::TmOut o = L::TransitionPointLaunch(*f.tm, flags, arg3, in, q);
    m.end();
    if (!q.requested) return o.Ret ? Start::Other : Start::None;
    m.pending = true;
    return Start::Launch;
}

void HostLaunch::enter(const LaunchFrame& f, LaunchHost& h) {
    Impl& m = *m_;
    if (!m.pending) throw std::logic_error("HostLaunch: enter without a requested launch");
    m.pending = false;
    m.begin(f, &h, nullptr);
    // The driver outlives its launches: the constructor 0x1399ae0 and OnEnter leave the camera's +0x344..+0x36b
    // (offset, velocities, weight) as the last launch left them.
    const L::ZipToPointLaunchLocal last = m.d;
    std::memcpy(&m.d, m.tun->driver, sizeof m.d);
    if (m.launched) {
        m.d.CamOffset = last.CamOffset;
        m.d.CamVel[0] = last.CamVel[0];
        m.d.CamVel[1] = last.CamVel[1];
        m.d.CamWeight = last.CamWeight;
    }
    m.launched = true;
    std::memcpy(&m.p, m.tun->proc, sizeof m.p);
    // +0x384 is the hero matrix when OnEnter starts (6 of 6 recorded launches, testset.1001-1957, one off a wall).
    std::memcpy(m.p.PlantedHero, &f.hero, sizeof m.p.PlantedHero);
    m.enterTime = f.now;
    m.penterQ.probes.clear();
    L::OnEnter(m.d, m.td, *f.tm, m.enterQ);
    L::ProcOnEnter(m.p, m.td, m.graphQ, m.procQ, m.penterQ);
    L::LaunchCamera_Enter(m.d, m.cameraQ, h.Camera());
    m.live = true;
    m.end();
}

bool HostLaunch::check(const LaunchFrame& f, LaunchHost& h) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostLaunch: check without a launch");
    m.begin(f, &h, nullptr);
    m.prune();
    Impl::ExitQ q(m, m.procQ);
    const L::Exit e = L::CheckExits(m.d, q);
    bool left = q.left || e == L::Exit::Taken;
    if (e == L::Exit::Launch) {
        const ExitSet& s = m.exitSet();
        const L::LaunchInputs in{&m.tun->cfg,
                                 &s.set,
                                 s.momentum,
                                 nullptr,
                                 m.perks.exitSpeed(),
                                 m.perks.has(Perk::PointLaunchBoost),
                                 f.trackerMomentum,
                                 m.tun->obstacle != 0,
                                 false};
        const L::LaunchOut j = L::LaunchVelocity(m.d, in);
        if (h.Jump(j)) {
            h.Consume(kJump);
            m.d.Flags3a5 |= 2;
            left = true;
        }
    }
    if (left) {
        L::OnExit(m.d, 0, m.exitFx);
        L::ProcOnExit(m.p, q.fell ? L::ExitTo::Fall : L::ExitTo::Other, {0.0f, 1.0f, 0.0f}, m.pexitQ);
        m.live = false;
    }
    m.end();
    return left;
}

void HostLaunch::leave(const LaunchFrame& f, LaunchHost& h) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostLaunch: leave without a launch");
    m.begin(f, &h, nullptr);
    L::OnExit(m.d, 0, m.exitFx);
    L::ProcOnExit(m.p, L::ExitTo::Other, {0.0f, 1.0f, 0.0f}, m.pexitQ);
    m.live = false;
    m.end();
}

HostLaunch::Motion HostLaunch::motion(const LaunchFrame& f, LaunchHost& h, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostLaunch: motion without a launch");
    m.begin(f, &h, &w);
    m.out = Motion{};
    m.out.facing = {f.hero.r[2].x, f.hero.r[2].y, f.hero.r[2].z};
    L::MotionInputs in{};
    in.HeroPos = m.heroPos();
    in.Dt = f.dt;
    in.StickDir = f.stickDir;
    in.StickMag = f.stickMag;
    in.Pressed = __builtin_bit_cast(uint32_t, m.d.PressTimer) == __builtin_bit_cast(uint32_t, k1e30) &&
                 h.Pressed(kJump, 0.1f);
    const L::MotionTm tm = L::UpdateMotion(m.d, m.p, in, m.motionQ);
    if ((m.p.base1c[0x25 - 0x1c] & 3) == 1) {
        m.stepDt = f.dt * m.p.TimeScale;
        L::BatchStep(m.p, f.dt, m.graphQ, m.procQ);
    }
    m.out.tmA56 = tm.A56;
    m.out.tm9c = tm.F9c;
    m.end();
    return m.out;
}

void HostLaunch::batchB(const LaunchFrame& f, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostLaunch: batchB without a launch");
    m.begin(f, nullptr, &w);
    L::BatchB(m.d, f.dt, m.batchQ);
    L::ProcBatchB(m.p, f.dt, m.procQ, m.penterQ);
    m.end();
}

void HostLaunch::camera(const LaunchFrame& f, LaunchHost& h, World& w) {
    Impl& m = *m_;
    if (!m.live) throw std::logic_error("HostLaunch: camera without a launch");
    m.begin(f, &h, &w);
    L::UpdateEntityMatrices(m.d, m.enterQ);
    L::LaunchCamera_Update(m.d, f.dt, m.cameraQ, h.Camera());
    m.end();
}

bool HostLaunch::active() const { return m_->live; }
const L::ZipToPointLaunchLocal& HostLaunch::driver() const { return m_->d; }
const L::ZipToPointLaunch& HostLaunch::processor() const { return m_->p; }

}  // namespace msm2host
