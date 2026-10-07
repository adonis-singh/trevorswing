// HostWallCrawl (wallcrawl.h): the ported wall crawl states over the host's hero, input, hunter and hero graph.
#include "actor_events.h"
#include "coll_answer.h"
#include "wallcrawl.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <unordered_map>
#include <vector>

#include "aim.h"
#include "camera.h"
#include "camera_shake.h"
#include "camera_world.h"
#include "graph_facing.h"
#include "msm2/anim_facing.h"
#include "msm2/animgraph.h"
#include "msm2/assets.h"
#include "msm2/ik.h"
#include "msm2/mover_history.h"
#include "msm2/state_air.h"
#include "msm2/stick.h"
#include "msm2/wallcrawl_corner.h"
#include "msm2/wallcrawl_corner_camera.h"
#include "msm2/wallcrawl_enterstate.h"
#include "msm2/wallcrawl_surfaceprobe.h"
#include "msm2/wallcrawl_exit.h"
#include "msm2/wallcrawl_fromwallrun.h"
#include "msm2/wallcrawl_grasp.h"
#include "msm2/wallcrawl_ik.h"
#include "msm2/wallcrawl_perch.h"
#include "msm2/wallcrawl_surface.h"
#include "msm2/wallcrawl_tofall.h"
#include "msm2/wallcrawl_tojump.h"
#include "msm2/wallcrawl_tracker.h"
#include "msm2/wallrun_base.h"
#include "msm2/wallcrawl_transitions.h"
#include "ported.h"

namespace msm2host {

namespace wc = msm2::wallcrawl;
namespace ag = msm2::animgraph;
using msm2::Mat3;
using msm2::Quat;

namespace {

namespace st = msm2::state;
// The crawl's ground requests (msm2/wallcrawl.h, wallcrawl_tostand.h, wallcrawl_corner.h): TM +0x70
// TransitionRun(1, 0, 0, 0, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0, 0, 0, 0.0) and TM +0x68
// TransitionIdle(0, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0); Idle's check forces TransitionIdle (1, 0, 0, a, hash, ...).
constexpr st::TransitionRunArgs kCrawlRun{1, false, false, false, 0xccf0abb4, 0xbc424c14, 0x6c5e4010, 0.0f, false, 0, 0.0f};
constexpr st::TransitionIdleArgs kCrawlIdle{false, false, false, false, 0xffffffff, nullptr, 1.0f,
                                            false, false, false, false, 0.0f, false};
st::TransitionIdleArgs crawlIdleForced(bool animFlag, uint32_t anim) {
    return {true, false, false, animFlag, anim, nullptr, 1.0f, false, false, false, false, 0.0f, false};
}


// ClassInfo RVAs of the drivers (Local) and the shared states.
constexpr uint32_t kBaseLocal = 0xb259fe0, kEnterLocal = 0xb25a4e0, kIdleLocal = 0xb25ab00, kMoveLocal = 0xb25ad40,
                   kToFallLocal = 0xb25bfa0, kToJumpLocal = 0xb25c1a0, kToStandLocal = 0xb25c3a0,
                   kToWallRunLocal = 0xb25cea0, kFromWallRunLocal = 0xb25c9a0, kCornerLocal = 0xb25a2d0,
                   kPerchLocal = 0xb25b130;
constexpr uint32_t kCrawlBase = 0xb259ed0, kEnter = 0xb25a3d0, kIdle = 0xb25aa00, kMove = 0xb25ac30,
                   kToFall = 0xb25bea0, kToJump = 0xb25c0a0, kToStand = 0xb25c2a0, kToWallRun = 0xb25cda0,
                   kFromWallRun = 0xb25c8a0, kCorner = 0xb25a1d0, kPerch = 0xb25b030;
constexpr uint32_t kGrasp = 0xb24be40;  // HeroStateWallGrasp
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

const Mat4 kI4 = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
// WallGrasp's entity rows (0x13402c0, 0x13418b0) of a wall without an entity transform.
const wc::EntityRows kRowsI = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

// IsA over the crawl classes the host runs: Idle, Move, WallRunToWallCrawl, Corner and Perch derive from the crawl
// bases, the rest from nothing here.
bool isA(uint32_t next, uint64_t cls) {
    if (next == cls) return true;
    if (cls == kBaseLocal)
        return next == kIdleLocal || next == kMoveLocal || next == kFromWallRunLocal || next == kCornerLocal ||
               next == kPerchLocal;
    if (cls == kCrawlBase)
        return next == kIdle || next == kMove || next == kFromWallRun || next == kCorner || next == kPerch;
    return false;
}

wc::RootMotion toRoot(const ag::Graph::RootPose& p) {
    wc::RootMotion r{};
    r.valid = 1;
    r.q = p.q;
    r.t = p.t;
    return r;
}

wc::PerchShared newPerchShared() {
    wc::PerchShared s{};
    s.phase = {0xff, 0xff, 1, 0, 0.0f, 0};
    return s;
}
wc::PerchLocal newPerchLocal() {
    wc::PerchLocal d{};
    d.b.timeScale = 1.0f;
    d.b.f1e0 = 1.0f;
    return d;
}
// The checker as the component starts: no sweep issued, not clear.
wc::ClearanceChecker newChecker() {
    wc::ClearanceChecker c{};
    c.sweep = 0xffff;
    return c;
}

// WallCrawlSurfaceProbe as the hero's component starts: enabled, time scale 1, off until a crawl state switches it on.
wc::SurfaceProbe newProbe() {
    wc::SurfaceProbe p{};
    p.flags = 1;
    p.timeScale = 1.0f;
    return p;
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
    constexpr size_t kSize =
        8 + sizeof t->air + sizeof t->crawl + sizeof t->speed + 4 + 4 + 4 + 4 + sizeof t->speedEnum + sizeof t->grasp +
        sizeof t->ground;
    if (b.size() != kSize || std::memcmp(b.data(), "TSWC0005", 8) != 0)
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
    take(&t->grasp, sizeof t->grasp);
    take(&t->ground, sizeof t->ground);
    return t;
}

namespace wcdetail {

using State = HostWallCrawl::State;

// The hero's IK as the wall crawl drives it (docs/re/ik.md): the chain-target component [cache+0x318] with a record
// per chain of the hero's IK rig (model section 0x9a434b29), the IKManager with an entry per chain (also
// [cache+0x310]: IkOn's 0x3260310(.., 0) and IkOff's (.., 1) on the arms are one manager, dev/abilities-ik5 frames
// 3507 / 3620), WallCrawlCustomIKTargets while the crawl has added it, and the IK service's block of the hero. Both
// start as recorded on Peter: the component dev/abilities-ik2 ik_comp frame 3070 (mode 0, filter 13, rates 2 / 1, skip
// mask 0x100, records off with probes 0.45 / 0.45 and clamps 0.471 / 0.698 on the legs, 1e30 on the arms), the
// manager dev/abilities-ik5 ik_weights frame 3205 (entries of kind -1, weight 0, rate 1, flag 1).
//
// pass() runs once per crawl frame after the states' batches (order assumed: MSM2 runs the components, the manager
// and the solve in every frame of the hero): WallCrawlCustomIKTargets' batch 0x101fd00, the component batch 0x325e330,
// IKManager vf11 / vf12 into the service's block, the solve 0x28eada0 on the entity pose with the hero matrix as the
// body fit left it (body()), then vf11 0x101fc80 (the matrix back). The IK side reads the hero matrix the crawl left
// in hm.actor and leaves it unchanged; the body fit's tilt and lift live in body() for the pose.
struct CrawlIk {
    World& world;
    SwingAnim& anim;
    std::vector<uint8_t> rig;          // section 0x9a434b29 of the hero model
    std::vector<uint16_t> descendants;  // per rig joint: section 0x15DF9D3B entry +4
    std::vector<msm2::ik::TargetRecord> records;
    alignas(16) msm2::ik::TargetComponent comp{};
    std::vector<msm2::ik::Entry> entries;
    msm2::ik::Manager mgr{};
    std::optional<wc::IkTargets> targets;  // WallCrawlCustomIKTargets while the crawl has added it
    std::vector<msm2::ik::Slot> slots;
    std::vector<HostWallCrawl::IkChain> chains;  // per chain of the rig: the pass's joints (HostWallCrawl::ikChain)
    uint32_t mask = 0;  // the service block's chains stored this frame
    Mat4 actor{};       // [owner] during the pass
    Mat4 bodyMatrix{};  // the hero matrix the pose was solved on
    // Async rays (Coll_IssueRay 0x2c006d0): answered when issued, taken by Coll_GetResult the next frame.
    std::unordered_map<uint32_t, std::optional<msm2::coll::Hit>> rays;
    uint32_t nextRay = 0;
    msm2::coll::Hit taken[4];
    uint32_t takenNext = 0;
    // The layer-0 instance (Handle_Get 0x28d2480(graph +0x70, &h, 0)) and its poses at the times probed this pass.
    const ag::Instance* clip = nullptr;
    std::unordered_map<uint32_t, msm2::pose::Pose> clipPoses;
    Vec3 moverVel{}, surfaceNormal{};
    uint64_t clock = 0;

    CrawlIk(World& w, SwingAnim& a) : world(w), anim(a) {
        const msm2::assets::Dat1 d(a.heroRig().Asset());
        const auto s = d.Section(0x9a434b29);
        rig.assign(s.begin(), s.end());
        const auto joints = d.Section(0x15DF9D3B);
        descendants.resize(a.heroRig().Joints());
        for (size_t j = 0; j < descendants.size(); ++j) std::memcpy(&descendants[j], joints.data() + 16 * j + 4, 2);
        const auto& h = *reinterpret_cast<const msm2::ik::RigHeader*>(rig.data());
        const auto* chains = reinterpret_cast<const msm2::ik::IkChain*>(rig.data() + h.chains);
        records.resize(h.chainCount);
        entries.resize(h.chainCount);
        slots.resize(h.chainCount);
        this->chains.resize(h.chainCount);
        for (int c = 0; c < h.chainCount; ++c) {
            msm2::ik::TargetRecord& r = records[c];
            r = {};
            r.hash = chains[c].hash;
            r.probe[0] = r.probe[1] = r.probe[2] = r.probe[3] = 0xffff;
            r.probeUp = r.probeDown = 0.45f;
            const bool leg = c < 2;
            r.clamp[0] = leg ? std::bit_cast<float>(0x3ef14a9a) : 1e30f;  // 0.471239
            r.clamp[1] = leg ? std::bit_cast<float>(0x3f32b8c2) : 1e30f;  // 0.698132
            r.normal = {0, 1, 0};
            msm2::ik::Entry& e = entries[c];
            e = {};
            e.kind = -1;
            e.hash = chains[c].hash;
            e.rate = 1.0f;
            e.flag = 1;
        }
        comp.records = records.data();
        comp.count = uint32_t(records.size());
        comp.up = {0, 1, 0};
        comp.filter = 13;
        comp.offsetRate = 2.0f;
        comp.pelvisRate = 1.0f;
        comp.surfaceMask = 0x100;
        mgr.entries = entries.data();
        mgr.count = uint32_t(entries.size());
    }

    // 0x28a42c0(actor, WallCrawlCustomIKTargets, 0): the existing component, else a new one (constructor 0x101fde0,
    // the Component ctor's time scale 1, enabled, vf0 0x101f410).
    void addTargets(const Mat4& hero) {
        if (targets) return;
        actor = hero;
        targets.emplace();
        std::memset(&*targets, 0, sizeof(wc::IkTargets));
        wc::IkTargetsConstruct(*targets);
        targets->timeScale = 1.0f;
        targets->compFlags = 1;
        TargetsW w{*this};
        wc::IkTargetsActivate(*targets, w);
    }

    const msm2::pose::Pose& pose() const {
        const msm2::pose::Pose* p = anim.ikPose();
        if (!p) throw std::logic_error("wall crawl IK: no entity pose");
        return *p;
    }
    // Anim_JointMatrix 0x2b15fe0 on the entity pose: identity without the locator.
    Mat4 locator(uint32_t hash) const {
        return anim.heroRig().HasLocator(hash) ? pose().Locator(anim.heroRig(), hash) : kI4;
    }
    bool hasJoint(uint32_t hash) const {
        const auto& hs = pose().hashes;
        return std::find(hs.begin(), hs.end(), hash) != hs.end();
    }
    // 0x28da620 / 0x28da300: the locator / joint in the layer-0 instance at instance time t.
    Mat4 clipJoint(uint32_t hash, float t, bool loc) {
        const uint32_t key = std::bit_cast<uint32_t>(t);
        auto it = clipPoses.find(key);
        if (it == clipPoses.end()) it = clipPoses.emplace(key, anim.instancePose(*clip, t)).first;
        return loc ? it->second.Locator(anim.heroRig(), hash) : it->second.Joint(hash);
    }

    struct TargetsW final : wc::IkTargetsWorld {
        CrawlIk& k;
        explicit TargetsW(CrawlIk& c) : k(c) {}
        const Mat4* Actor() override { return &k.actor; }
        bool ActorHidden() override { return false; }
        void SetActor(const Mat4& m) override { k.actor = m; }
        bool Restricted() override { return false; }  // 0x1454640: the VolumeHunter query, no MSM2 volumes in LS
        bool Mover(Vec3* vel, Vec3* up) override {
            *vel = k.moverVel;
            *up = k.surfaceNormal;
            return true;
        }
        bool HasLocator(uint32_t h) override { return k.anim.heroRig().HasLocator(h); }
        bool HasJoint(uint32_t h) override { return k.hasJoint(h); }
        Mat4 Locator(uint32_t h) override { return k.locator(h); }
        Mat4 Joint(uint32_t h) override { return k.pose().Joint(h); }
        bool Clip(float* phase, float* length, bool* loops) override {
            if (!k.clip) return false;
            *phase = k.clip->phase;
            *length = k.clip->duration;
            *loops = (k.clip->flags & 4) != 0;
            return true;
        }
        Mat4 ClipLocator(uint32_t h, float t) override { return k.clipJoint(h, t, true); }
        Mat4 ClipJoint(uint32_t h, float t) override { return k.clipJoint(h, t, false); }
        uint64_t Clock() override { return k.clock; }
        uint32_t Ray(const Vec3& from, const Vec3& to) override {
            if (++k.nextRay == 0xffff) k.nextRay = 1;
            msm2::coll::Hit hit;
            // The request 0x1020ce0 builds: 0x2bcdf60's mask 0xffff taken as 0, | 9 (kMove | kProjectile).
            k.rays[k.nextRay] = coll::ray(k.world, from, to, 9, hit) ? std::optional(hit) : std::nullopt;
            return k.nextRay;
        }
        const msm2::coll::Hit* Result(uint32_t* h) override {
            const auto it = k.rays.find(*h);
            *h = 0xffff;
            if (it == k.rays.end()) return nullptr;
            const std::optional<msm2::coll::Hit> hit = it->second;
            k.rays.erase(it);
            if (!hit) return nullptr;
            msm2::coll::Hit& t = k.taken[k.takenNext++ % 4];
            t = *hit;
            return &t;
        }
        bool HitMesh(const msm2::coll::Hit& hit, uint32_t*) override {
            if (hit.body) unreachable("a crawl IK ray on a vehicle (0x2bf19a0's entity mesh)");
            return false;
        }
        bool MeshPoint(const msm2::coll::Hit&, const Vec3&, const Vec3&, Vec3*, Vec3*) override {
            unreachable("the crawl IK mesh query 0x2afd370");
        }
        bool Platform() override { return false; }  // no MovingSurfaceRider: GTA walls do not move
        Vec3 PlatformPoint(const Vec3&) override { unreachable("the moving surface point"); }
        Vec3 PlatformDir(const Vec3&) override { unreachable("the moving surface direction"); }
    };

    struct ComponentW final : msm2::ik::TargetWorld {
        CrawlIk& k;
        explicit ComponentW(CrawlIk& c) : k(c) {}
        const Mat4* Actor() override { return &k.actor; }
        bool ActorHidden() override { return false; }
        Mat4 Locator(uint32_t h) override { return k.locator(h); }
        bool Provide(uint32_t h, Mat4* target, uint8_t*) override {
            if (!k.targets) return false;
            TargetsW w{k};
            return wc::IkTargetsProvide(*k.targets, h, target, w);
        }
        Vec3 Up() override { return k.surfaceNormal; }  // MoverStandard vf+0x88: +0x2f8
        float UpSourceF6dc() override { unreachable("the chain-target component's mode 1"); }
        float UpSourceF440() override { unreachable("the chain-target component's mode 1"); }
        float FitGround(msm2::ik::TargetRecord&, Mat4*, const Mat4&, float) override {
            unreachable("the ground fit 0x325f3f0 (no crawl chain uses a locator or a fitted target)");
        }
        uint32_t Ray(const msm2::ik::GroundRay&) override { unreachable("the ground probe 0x325eba0"); }
        bool RootPinned() override { return false; }
        Vec3 ActorPosition() override { return row(k.actor, 3); }
        void SetActorPosition(const Vec3& p) override { k.actor.r[3] = {p.x, p.y, p.z, 1.0f}; }
    };

    // The IK service's stores 0x28e90f0 / 0x28e92d0: chain index by hash in the rig (0x28e8f40), the end joint and
    // the locator named by the chain in world space.
    struct StoreW final : msm2::ik::StoreWorld {
        CrawlIk& k;
        explicit StoreW(CrawlIk& c) : k(c) {}
        int chain(uint32_t hash, Mat4* end, Mat4* loc) {
            const auto& h = *reinterpret_cast<const msm2::ik::RigHeader*>(k.rig.data());
            const auto* chains = reinterpret_cast<const msm2::ik::IkChain*>(k.rig.data() + h.chains);
            const auto* joints = reinterpret_cast<const msm2::ik::IkJoint*>(k.rig.data() + h.joints);
            const auto* list = reinterpret_cast<const uint16_t*>(k.rig.data() + h.jointList);
            for (int c = 0; c < h.chainCount; ++c) {
                if (chains[c].hash != hash) continue;
                const msm2::ik::IkJoint& last = joints[chains[c].joint0 + chains[c].jointCount - 1];
                Mat4 m;
                std::memcpy(&m, &k.pose().model.at(list[last.matrix]), sizeof m);
                *end = Mul(m, k.actor);
                *loc = Mul(k.locator(hash), k.actor);
                k.chains[c].end = *end;
                k.chains[c].locator = *loc;
                k.mask |= 1u << c;
                return c;
            }
            unreachable("a store for a chain the hero's rig lacks");
        }
        void StoreMatrix(uint32_t hash, const Mat4& target, float weight, uint8_t flag) override {
            Mat4 end, loc;
            const int c = chain(hash, &end, &loc);
            msm2::ik::StoreMatrix(k.slots[c], end, loc, target, weight, flag);
            k.chains[c].target = k.slots[c].target;
            k.chains[c].weight = weight;
        }
        void StorePoint(uint32_t hash, const Vec3& point, float weight, uint8_t flag) override {
            Mat4 end, loc;
            const int c = chain(hash, &end, &loc);
            msm2::ik::StorePoint(k.slots[c], end, loc, point, weight, flag);
            k.chains[c].target = k.slots[c].target;
            k.chains[c].weight = weight;
        }
        bool Entity(uint32_t, const Mat4**, bool*) override { unreachable("an IK target in an entity's frame"); }
        bool EntityJoint(uint32_t, uint32_t, Mat4*) override { unreachable("an IK target at an entity joint"); }
    };

    // One frame: hero = the hero matrix the crawl left this frame, vel = MoverStandard vf+0x80(&v, 1), normal = its
    // vf+0x88 (+0x2f8), now = the game clock 0xc10e6e0.
    // The pass needs the entity pose, which the host's graph has from its second advance after a reset on (MSM2's
    // hero is posed from spawn).
    void pass(const Mat4& hero, const Vec3& vel, const Vec3& normal, double now, float dt) {
        if (!anim.ikPose()) return;
        actor = hero;
        moverVel = vel;
        surfaceNormal = normal;
        clock = std::bit_cast<uint64_t>(now);
        clip = anim.heroGraph().Current(0);
        clipPoses.clear();
        if (targets) {
            TargetsW w{*this};
            wc::IkTargetsFrame(*targets, dt, w);
        }
        ComponentW cw{*this};
        msm2::ik::UpdateTargets(comp, &mgr, dt, cw);
        // The animation's outputs named by the chains (0x28cbff0): no clip has one (docs/re/ik.md "Host plan").
        static const msm2::ik::AnimOutputs kNone{};
        bool snap = mgr.snap != 0;
        msm2::ik::UpdateWeights(entries.data(), mgr.count, snap, dt, kNone);
        mgr.snap = snap;
        StoreW sw{*this};
        mask = 0;
        for (uint32_t i = 0; i < mgr.count; ++i) msm2::ik::PassTarget(mgr, &comp, int(i), sw);
        bodyMatrix = actor;
        if (mask) {
            msm2::pose::Pose& p = *anim.ikPose();
            const msm2::ik::Globals g{40, true};  // .data 0x9efc5d8 iterations, 0x9efc544 cone limits
            msm2::ik::SolveActor(rig.data(), mask, slots.data(), actor, reinterpret_cast<Mat4*>(p.model.data()),
                                 descendants.data(), g);
            const auto& h = *reinterpret_cast<const msm2::ik::RigHeader*>(rig.data());
            const auto* cs = reinterpret_cast<const msm2::ik::IkChain*>(rig.data() + h.chains);
            const auto* js = reinterpret_cast<const msm2::ik::IkJoint*>(rig.data() + h.joints);
            const auto* list = reinterpret_cast<const uint16_t*>(rig.data() + h.jointList);
            for (int c = 0; c < h.chainCount; ++c) {
                if (!(mask >> c & 1)) continue;
                Mat4 m;
                std::memcpy(&m, &p.model.at(list[js[cs[c].joint0 + cs[c].jointCount - 1].matrix]), sizeof m);
                chains[c].endSolved = Mul(m, actor);
                chains[c].locatorSolved = Mul(locator(cs[c].hash), actor);
            }
        }
        if (targets) {
            TargetsW w{*this};
            wc::IkTargetsRestore(*targets, w);
        }
    }
};

// State, the mover stand-in and the graph helpers every adapter reads.
struct Core {
    std::unique_ptr<WallCrawlTuning> t;
    World& world;
    SwingAnim& anim;
    ag::Graph& graph;
    HostWallHunter& hunter;
    WallProbeWorld& pw;

    // The hero's MoverStandard and actor: the states move the hero through the mover, and the mover job runs in the
    // crawl's frame.
    HostMover& hm;
    const msm2::mover::History& history;  // HeroMoverManager's (ported.cpp pushes it after each mover job)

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
    wc::GraspShared graspS{};
    wc::GraspLocal graspD{};
    // The actor's Perch components live as long as the hero (the driver's +0x1ec line entity is not reset by its
    // OnEnter): the shared ctor 0x13f0400 leaves the phase at 0xff, the driver ctor +0x18 and +0x1e0 at 1.
    wc::PerchShared perchS = newPerchShared();
    wc::PerchLocal perchD = newPerchLocal();
    // WallCrawlPerchClearanceChecker (component 0xb25af40 while HeroMoverManager is in crawl mode: 0x10bb120 adds
    // it, 0x10baf90 removes it) and its sweeps: id -> hit, issued by one UpdateFirst and read by the next.
    wc::ClearanceChecker checker = newChecker();
    std::unordered_map<uint32_t, bool> perchSweeps;
    uint32_t perchSweepNext = 0;
    // WallGrasp's contact tests: handle -> found something, issued by one batch and read by the next.
    std::unordered_map<uint32_t, bool> graspTests;
    uint32_t graspTestNext = 0;
    std::vector<RayHit> overlapHits;
    HostWallCorner corner;
    // The crawl body's and surface probes' view of the hunter: its records in the frame of the crawl states.
    struct Corners final : CrawlCorners {
        Core& m;
        explicit Corners(Core& c) : m(c) {}
        const msm2::wallcorner::Record& record(int i) override { return m.corner.record(i, m.f->frame); }
        float maxAngleDeg() override { return m.corner.maxAngleDeg(); }
    } corners{*this};
    wc::SurfaceProbe probe = newProbe();
    uint32_t macro = 0;  // HeroMacroState bits: vf+0x50 sets, vf+0x58 clears
    std::optional<wc::CrawlTracker> tracker;  // the actor's WallCrawlTracker component while it has one
    CrawlIk ik;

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
        wc::GraspRequest grasp{};
        wc::PerchRequest perch{};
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

    uint32_t (&rng)[4];

    const WallCrawlFrame* f = nullptr;
    WallCrawlHost* h = nullptr;

    // The StateUpdateCameraCallbackEvent subscription of the current state (0x29b9ef0, key [0xba5b4d0]); it ends with
    // the state.
    enum class CameraEvent { None, ToFall, ToJump, Corner, Perch } cameraEvent = CameraEvent::None;
    HostCamera& cam() const { return *f->heroCamera; }
    msm2::camera::CameraTargetBlender& blender() const { return f->heroCamera->blender(); }

    Core(const std::string& path, World& w, SwingAnim& a, HostWallHunter& hu, WallProbeWorld& p, HostMover& m,
         const msm2::mover::History& hi, uint32_t (&r)[4])
        : t(loadWallCrawlTuning(path)), world(w), anim(a), graph(a.heroGraph()), hunter(hu), pw(p), hm(m), history(hi),
          ik(w, a), rng(r) {}

    msm2::state::TransitionManager& tm() { return *f->tm; }
    float timeInState() const { return float(f->now - enterTime); }

    msm2::mover::MoverStandard& mv() { return *hm.mover; }
    // HeroMoverManager's offset channels the crawl states set (msm2/mover_lift.h): 0x350d190(HMM, &v, 1, 0.0, 1, 0)
    // snaps the capsule channel to v in world space; with `all` also 0x350d2f0 / 0x350d030 (probe, lift4) the same.
    // They hold the standing capsule off the crawled face (MSM2 take dev/claude-fixes-wall-crawl-crawl2).
    void liftFeet(const Vec3& v, bool all) {
        msm2::mover::MoverLifts& l = hm.lifts;
        msm2::mover::MoverStandard& s = mv();
        msm2::mover::SetCapsuleLift(l, s, v, 1, 0.0f, 1, 0);
        if (!all) return;
        msm2::mover::SetLift(l.probe, s.offset, s.worldOffset, v, 1, 0.0f, 1);
        msm2::mover::SetLift(l.lift4, s.offsetE0, s.worldE0, v, 1, 0.0f, 1);
    }
    // 0x350c8e0(HMM, rate) (the capsule channel toward 0 at `rate` per second, 0 snaps); with `all` also 0x350cab0 /
    // 0x350c7e0 (probe, lift4).
    void liftSpeed(float rate, bool all) {
        msm2::mover::MoverLifts& l = hm.lifts;
        msm2::mover::MoverStandard& s = mv();
        msm2::mover::SetCapsuleLift(l, s, {0, 0, 0}, l.capsuleWorld, rate, l.capsuleB1, l.capsuleCeiling);
        if (!all) return;
        msm2::mover::SetLift(l.probe, s.offset, s.worldOffset, {0, 0, 0}, l.probe.world, rate, l.probe.b1);
        msm2::mover::SetLift(l.lift4, s.offsetE0, s.worldE0, {0, 0, 0}, l.lift4.world, rate, l.lift4.b1);
    }
    // 0x28d8c00 on the controller clip (the instance ControllerClip / PhaseClip just reported): v kept when unbound.
    void instanceParam(uint32_t hash, float* v) const {
        if (const std::optional<uint32_t> bits = graph.InstanceParam(*controller(), hash))
            *v = std::bit_cast<float>(*bits);
    }
    Vec3 actorPos() const { return row(hm.actor, 3); }
    Vec3 moverVelocity(bool excludePlatform) const {
        return msm2::state::MoverVelocity(*reinterpret_cast<const msm2::state::MoverStandard*>(hm.mover),
                                          excludePlatform);
    }

    // WallCornerHunter's inputs; actor is the hero matrix as phase 0 copies it. STAND-IN in the Enter state: MSM2's
    // capsule there is one sphere (+0x74 = +0x70 + 0.001) at a height that rises from -0.04 to 0.885 as the hero
    // turns onto the face (dev/wallcorner-1); the host keeps the mover's standing or crawl shape.
    WallCornerFrame cornerFrame(const Mat4& actor) {
        const auto& c = mv().capsule;
        return {(macro & 0x4000) != 0, f->frame, actor, c.lowHeight, c.highHeight, hm.crawling ? &hm.surface : nullptr};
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
    // Graph +0x538 record of the current layer 0 instance (SwingAnim::frameRoot).
    ag::Graph::RootPose frameRoot() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return {{0, 0, 0, 1}, {0, 0, 0}};
        return anim.frameRoot(*c);
    }
    // Graph +0x5b0: the latest native advance's marked-subtree root-from-start cache.
    wc::RootMotion clipSoFar() const {
        const ag::Instance* c = graph.Current(0);
        if (!c) return {0, {}, {0, 0, 0, 1}, {0, 0, 0}};
        return toRoot(anim.rootFromStart());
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
    // What the perch slots +0x570 / +0x590 read from the HTM.
    wc::PerchTransInput perchInput() {
        const auto& m = tm();
        return {tmGet<uint32_t>(m, 0x7c4), m.f7ff, tmGet<Vec3>(m, 0x6f0), tmGet<Vec3>(m, 0x700), tmGet<Vec3>(m, 0x710)};
    }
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
    // What the crawl entries 0x1122ad0, 0x112bed0 and 0x112b6c0 read from the HTM.
    wc::CrawlEntryInput entryInput() {
        const auto& m = tm();
        return {uint32_t(m.f7c0),
                tmGet<uint32_t>(m, 0x7c8),
                m.f7d4,
                tmGet<float>(m, 0x7f8),
                m.f7ff,
                m.f802,
                m.facing,
                tmGet<Vec3>(m, 0x710),
                tmGet<Vec3>(m, 0x76c),
                tmGet<Vec3>(m, 0x784),
                tmGet<Vec3>(m, 0x7a8),
                tmGet<float>(m, 0xa8c),
                tmGet<float>(m, 0xaa4),
                tmGet<float>(m, 0xaf0),
                reinterpret_cast<const wc::VelSample*>(reinterpret_cast<const uint8_t*>(&m) + 0xb0),
                tmGet<int32_t>(m, 0x650),
                f->input->now()};
    }
    wc::MoveEnv env() {
        const auto& m = tm();
        wc::MoveEnv e{};
        const msm2::mover::MoverStandard& v = mv();
        e.moverUp = v.refUp;
        e.mover2f8 = v.pubSurfaceNormal;
        e.moverRates = v.facingRates;
        e.moverPos = v.actorDelta;
        e.moverNormal = v.moveNormal;
        e.moverStep = v.velocity;
        e.moverPrev = v.pub178;
        e.moverDt = v.pubMoveTime;
        e.cfg = t->speed;
        e.tm7c0 = uint32_t(m.f7c0);
        e.altClip = t->altClip != 0;
        e.xform = hm.actor;
        e.gameTimeScale = 1.0;  // the host has no MSM2 slow motion
        e.mode = t->steerMode;
        e.hasObj = true;
        e.hasTracker = true;
        e.animA0 = true;
        e.animA8 = graphA8();
        // Read only by Move's OnEnter (when TrackerReset found one) and frame (after its shared OnEnter added one).
        if (tracker) e.tracker50 = tracker->held;
        e.tm7c8 = tmGet<uint32_t>(m, 0x7c8);
        e.tm7ff = m.f7ff;
        e.mover460 = v.pubValidB != 0;
        e.mover394 = v.pubPointB;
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

    // ---- mover -------------------------------------------------------------------------------------------
    // +0x77c |= 4 (the submit keeps up +0x104) when keepUp, then 0x3514690.
    void movePose(const Vec3& disp, const Mat3& rot, bool keepUp) {
        if (keepUp) mv().flags2 |= 4;
        msm2::mover::MovePose(mv(), disp, rot, hm);
    }
    // 0x3513310(mover, &to, 0.0): the teleport 0x35130e0 from the actor's matrix.
    void teleport(const Mat4& to) { hm.actor = msm2::mover::Teleport(mv(), to, hm.actor, 0.0f, f->dt); }
    // 0x2cf6a30(actor, &p).
    void setActorPos(const Vec3& p) { hm.actor.r[3] = {p.x, p.y, p.z, 1}; }
    // The exits' and Enter's +0x77c 0xa0 with +0x154 `bits`.
    void moverFlags(bool set, uint32_t bits) {
        if (set) {
            mv().flags2 |= 0xa0;
            mv().flags |= bits;
        } else {
            mv().flags2 &= ~0xa0u;
            mv().flags &= ~bits;
        }
    }
    // The mover job in the crawl's frame (between hunter phases 1 and 2): HostMover::step, the queued move of the
    // states (or the actor as it stands) through the body, ground and surface processors and vf24.
    void moverJob() { hm.step(f->dt); }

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
        *mm = m.hm.actor;
        *scale = {1, 1, 1};
        return true;
    }
    bool PerchVelocity(Vec3*) override { return false; }  // no WallCrawlPerchToWallCrawlCustomIKTargets
    uint32_t EntityHandle(uint32_t e) override { return e; }
    uint32_t CrawlEntity() override { return m.entity; }
    // GTA walls, map and props alike, have no entity transform (as the wall run's): every handle gets MSM2's answer
    // for an entity without one.
    bool EntityMatrix(uint32_t, Mat4*) override { return false; }
    uint32_t ResolveHandle(uint32_t h) override { return h; }
    bool Tracker(float* f50) override {
        if (!m.tracker) return false;
        *f50 = m.tracker->held;
        return true;
    }
    Vec3 PlatformUp() override { return {0, 1, 0}; }
    Vec3 MoverUp() override { return m.mv().refUp; }
    Vec3 Mover2f8() override { return m.mv().pubSurfaceNormal; }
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
    Mat4 ActorMatrix() override { return m.hm.actor; }
    bool Pressed(uint32_t hash, float window) override { return m.pressed(hash, window); }
    void Consume(uint32_t hash) override { m.consume(hash); }
    bool SsmE38() override { return false; }
    // Both processors exist while HeroMoverManager is in crawl mode (HostMover::crawlStart .. crawlEnd).
    bool BodyProc(float* f160) override {
        if (!m.hm.crawling) return false;
        *f160 = m.hm.body.crawl.timer;
        return true;
    }
    bool GroundProc() override { return m.hm.crawling; }
    float MoverF6dc() override { return m.mv().contactTime; }
    Vec3 MoverNormal() override { return m.mv().surfaceNormal; }
    bool NoCrawlVolume(const Vec3&, const Vec3&) override { return false; }  // no MSM2 volumes in Los Santos
    float HeroGravity() override { return m.h->heroGravity(); }
    bool SwingJump(float gravity) override { return m.hostExit(m.h->swingJump(gravity)); }
    bool PerchNormal(Vec3*) override { return false; }
    Vec3 EntityPoint(uint32_t, const Vec3& p) override { return p; }
    Vec3 EntityDir(uint32_t, const Vec3& d) override { return d; }
    const wc::CornerRecord& Corner(uint32_t id) override { return m.corner.record(int(id), m.f->frame); }
    Vec3 CornerUp() override { return m.corner.state().prevUp; }
    float CornerMaxDeg() override { return m.corner.maxAngleDeg(); }
    bool Tm568() override { return false; }                       // no MSM2 rails in Los Santos
    bool CornerVolume(const Vec3&) override { return false; }     // no MSM2 volumes in Los Santos
    bool PromptBusy() override { return false; }                  // no interaction prompts on the host
    uint32_t EdgeEntity(uint32_t, bool* moving) override {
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
    bool HandleMatrix(uint32_t, Mat4*) override { return false; }
    bool RequestFromWallRun(const wc::FromWallRunData& q) override {
        m.pend.fromWallRun = q;
        return m.request(State::FromWallRun, q.entity);
    }
};

// The air entry 0x112bed0 and the ground wall engage 0x112b6c0.
struct EntryW final : wc::CrawlEntryCalls {
    static constexpr float kWallRunHeld[3] = {0.0f, 0.4f, 0.0f};  // vf201's 0x29decf0 query
    Core& m;
    explicit EntryW(Core& c) : m(c) {}
    const wc::CrawlAirConfig& AirConfig() override { return m.t->air; }
    const wc::CrawlGroundConfig& GroundConfig() override { return m.t->ground; }
    bool HunterSurface(float radius, Vec3* point, Vec3* normal, uint32_t* entity) override {
        msm2::wallprobe::AttachHit hit{};
        if (!m.hunter.crawlSurface(row(m.hm.actor, 1), uint8_t(m.f->inputHost->moverMode()), true, radius, &hit,
                                   m.pw))
            return false;
        if (hit.entity) return false;  // STAND-IN: no crawling on vehicles (their transforms are not followed)
        *point = hit.point;
        *normal = hit.normal;
        *entity = 0;
        return true;
    }
    void SetAf4() override { tmSet<uint8_t>(m.tm(), 0xaf4, 1); }
    void SetAa8() override { tmSet<uint8_t>(m.tm(), 0xaa8, 1); }
    bool CrawlCylinder() override { return false; }  // no crawl cylinders in Los Santos
    Vec3 ActorPosition() override { return m.actorPos(); }
    bool Option59() override { return m.f->input->setting(0x59) == 1; }
    bool WallRunHeld() override { return m.f->input->wallRunHeld(kWallRunHeld); }
    bool AttachTest(const Vec3& dir, const Vec3& vel, Vec3* point, Vec3* normal, uint32_t* handle) override {
        msm2::wallprobe::AttachHit hit{*point, *normal, *handle};
        const bool ok = m.hunter.attach(dir, vel, 3.0f, false, &hit, m.pw);
        *point = hit.point;
        *normal = hit.normal;
        *handle = hit.entity;
        return ok;
    }
    bool RequestWallRun(const msm2::wallrun::WallRunEntryRequest& q) override { return m.h->groundWallRun(q); }
    Vec3 Mover2f8() override { return m.mv().pubSurfaceNormal; }
    bool NoCrawlVolume(const Vec3&, const Vec3&) override { return false; }
    bool HasState() override { return true; }
    // The host's air states are none of the special ones; WallGrasp's shared state is HeroStateWallGrasp.
    bool StateIsA(uint32_t cls) override {
        return (m.st == State::Grasp && cls == kGrasp) || (m.st == State::Perch && cls == kPerch);
    }
    bool Tm538() override { unreachable("the wall tunnel entry"); }
    bool Tm530() override { unreachable("the wall tunnel entry"); }
    bool HasPerchObj() override { return false; }  // [cache+0x310], the IK service: not hosted
    bool ActorRow2(Vec3*, float*) override { unreachable("the perch object speed"); }
    float PerchObjSpeed() override { unreachable("the perch object speed"); }
    bool Pressed(uint32_t hash, float window) override { return m.pressed(hash, window); }
    void Consume(uint32_t hash) override { m.consume(hash); }
    float MoverF6dc() override { return m.mv().contactTime; }
    Vec3 EntityPoint(uint32_t, const Vec3& p) override { return p; }
    Vec3 EntityDir(uint32_t, const Vec3& d) override { return d; }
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
    wc::ClipPhase phase{};
    EnterW(Core& c, TransW& t) : m(c), tr(t) {}
    void SharedBaseOnEnter() override {}
    void SharedBaseOnExit() override {}
    uint32_t HandleCopy(uint32_t h) override { return h; }
    Mat4 ActorTransform() override { return m.hm.actor; }
    Vec3 ActorPosition() override { return m.actorPos(); }
    Mat4 EntityMatrix(uint32_t) override { return kI4; }
    Mat4 EntityLocal(uint32_t, const Mat4& mm) override { return mm; }
    Vec3 EntityPoint(uint32_t, const Vec3& p) override { return p; }
    Vec3 EntityDir(uint32_t, const Vec3& d) override { return d; }
    Vec3 WorldPoint(uint32_t, const Vec3& p) override { return p; }
    Vec3 WorldDir(uint32_t, const Vec3& d) override { return d; }
    void MoverFlags(bool set) override { m.moverFlags(set, 5); }
    const wc::ClipPhase* CurrentClipPhase() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return nullptr;
        phase = {c->window.phase, c->window.lo, c->window.hi, c->window.frac};
        return &phase;
    }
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
    void HeroFacing(const Vec3& r2) override { m.hm.crawlForward = r2; }
    void SetPlatform(uint32_t) override {}
    void PerchVelocity(const Vec3&) override {}
    void PerchRelease() override {}
    void MoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void MoverModes(int32_t m628, int32_t m624) override {
        m.mv().actorMode = uint32_t(m628);
        m.mv().upMode = uint32_t(m624);
    }
    void MoverF104(const Vec3& v) override { m.mv().up = v; }
    void HeroMove(const Vec3& d) override { m.liftFeet(d, false); }
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.movePose(disp, rot, true); }
    void MoverFacing(const Vec3& r2) override { msm2::mover::SetFacing(m.mv(), r2); }
    bool HasMover() override { return true; }
    void Hunter2e8() override {}
    void State119e140() override {}
    bool HasNext() override { return m.nextShared != 0; }
    bool NextKeepsCrawl() override {
        return m.nextShared == kIdle || m.nextShared == kMove || m.nextShared == kEnter;
    }
    void ActorReset() override;
    void HeroTimeScale() override { m.liftSpeed(0.0f, false); }
    void DriverOnEnter() override {}
    void DriverOnExit() override {}
    uint32_t ResolveHandle(uint32_t h) override { return h; }
    void Look2f8(const Mat3&) override {}
    void Look2f8Off() override {}
    void Hero140(const Vec3&) override {}
    void Hero140Off() override {}
    void Tm113df90() override {
        msm2::state::TmSet(m.tm(), msm2::state::kTmB68, m.f->frame);
    }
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
    // +0x830 = up and +0x83c = point have no reader in the hosted camera.
    void CameraEnter(const Vec3& up, const Vec3& point, float time) override {
        m.cam().pivotUp(up, false);
        m.cam().targetMode(3, 2);
        m.f->cameraTarget->at(point, 0x24);
        m.cam().forceMode(2, 1);
        m.cam().cut(*m.f->cameraWorld);
        m.cam().cutPush(time);
    }
    void CameraCylinder() override { unreachable("the crawl cylinder transition"); }
    // +0x830..+0x847 and +0x308 (read by the unhosted 0x1063490) cleared.
    void CameraExit(bool owned) override {
        if (owned) m.cam().pivotRelease();
        m.cam().clearMode(1);
        m.cam().followerEnable(true, true, 0, m.f->now);
        m.cam().pitchLimits(HostCamera::kNoLimit, HostCamera::kNoLimit, *m.f->cameraWorld);
    }
    void LookUp() override {}
    void Cam120() override {}
    bool NextIsCrawl() override {
        return m.nextLocal == kIdleLocal || m.nextLocal == kMoveLocal || m.nextLocal == kEnterLocal;
    }
    // 0x13dc5a0: the base OnExit's camera exit (MoveW::CameraExit); look reset and tracker release are host no-ops.
    void CrawlExit() override { m.cam().pivotRelease(); }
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
    // Both switch only when HMM +0xe9d (standing mode) says the other mode is on.
    void HmmMode(bool crawl) override {
        if (crawl == m.hm.crawling) return;
        if (crawl) {
            m.hm.crawlStart(m.corners);
            m.checker = newChecker();  // 0x10bb120 adds WallCrawlPerchClearanceChecker
            m.perchSweeps.clear();
        } else {
            m.hm.crawlEnd();
        }
    }
    void HmmMover624(int32_t v) override { m.mv().upMode = uint32_t(v); }
    void LodLimit(bool) override {}
    void StateOnEnter() override {}
    void StateOnExit() override {}
    uint32_t HandleCopy(uint32_t h) override { return h; }
    Mat4 EntityMatrix(uint32_t) override { return kI4; }
    void Platform(uint32_t, bool) override {}
    void EnsureTracker() override {
        if (m.tracker) return;
        wc::TrackerReset(m.tracker.emplace());
    }
    bool NextIsA(uint64_t cls) override { return isA(m.nextShared, cls); }
    void PointerCacheClear4000() override { m.macro &= ~0x4000u; }
    bool HasHmm() override { return true; }
    // 0x36743d0([[cache+0xb8]+0x50], 0) == HeroStateWallCrawlPerch: the state being left.
    bool PrevWasPerch() override { return m.st == State::Perch; }
    Mat4 ActorTransform() override { return m.hm.actor; }
    void HmmFeet(const Vec3& v) override { m.liftFeet(v, true); }
    void HmmF38(float v) override { m.hm.liftResetRate = v; }
    void ExitEvent() override { sendActorEvent(0x6aeec73f); }
    void HmmMoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void CameraBlend() override {}
    void MoverReset() override {}
    bool IkGlobal() override { return true; }  // .data 0x99e6ed4 is 1
    void IkChain(uint32_t h, bool on) override {
        if (on)
            msm2::ik::EnableChain(m.ik.comp, h, 0, 1, 0, std::bit_cast<float>(0x3ee66666), std::bit_cast<float>(0x3ee66666),
                                  0);  // 0.45
        else
            msm2::ik::DisableChain(m.ik.comp, h, 0);
    }
    void IkManager(uint32_t h) override { msm2::ik::SetCallerFlag(m.ik.mgr, h, 0); }
    void Cache310(uint32_t h) override { msm2::ik::SetCallerFlag(m.ik.mgr, h, 1); }
    void AddCustomIk() override { m.ik.addTargets(m.hm.actor); }
    void CustomIkOff() override { m.ik.targets.reset(); }
    void CustomIkSnap(float v) override {
        if (m.ik.targets) wc::IkTargetsSnap(*m.ik.targets, v);
    }
    wc::CrawlConfig Config() override { return m.t->crawl; }
    void MoverF5c8(float a, float b, float c) override { m.mv().facingRates = {a, b, c}; }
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
    void SurfaceProbe(bool on) override { m.probe.on = on; }
    bool TuneMoverCheck() override { return false; }  // the hero's VolumeHunter: GTA has no MSM2 level volumes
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
    void Layer0PinTag(uint32_t hash) override {
        if (m.graph.LayerInstance(0)) m.graph.PinTag(hash, true);
    }
    void Layer0Reset(uint32_t hash) override {
        if (m.graph.LayerInstance(0)) m.graph.SetInstanceFlag(hash);
    }
    void GraphVarInt(uint32_t hash, uint32_t v) override { m.graph.SetTag(hash, v); }
    void GraphVarHash(uint32_t hash, uint32_t v) override { m.graph.SetVarInt(hash, int32_t(v)); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void RequestPinTag(uint32_t a, uint32_t hash) override {
        if (m.graph.HandleInstance(m.graph.Request(a, -1.0f))) m.graph.PinTag(hash, true);
    }
    Vec3 MoverVelocity() override { return m.moverVelocity(true); }
    Vec3 MoverFwd() override { return m.mv().facing; }
    float Dt() override { return m.f->dt; }
    void AnimRate(float r) override { m.graph.SetRate(r, 0); }
    float LayerRootSpeed() override { return m.layerRootSpeed(); }
    bool ControllerClip(uint32_t* a, Vec3* f3d0) override {
        const ag::Instance* c = m.controller();
        if (!c) return false;
        *a = c->cls->hash();
        *f3d0 = {c->window.phase, c->window.lo, c->window.hi};
        return true;
    }
    void ControllerParam(uint32_t hash, float* v) override { m.instanceParam(hash, v); }
    bool GraphRequest(uint32_t a, float blend) override {
        return m.graph.ByHandle(m.graph.Request(a, blend)) != nullptr;
    }
    bool AddConstraint(uint32_t*) override { return false; }  // no MoverConstraintPosition
    void MoverConstraint(uint32_t h) override { m.mv().constraint = h; }
    void ReleaseHandle(uint32_t* h) override { *h = 0; }
    void CustomIkHold(bool on) override {
        if (m.ik.targets) wc::IkTargetsHold(*m.ik.targets, on);
    }
    void TraversalTrackerClear() override {}
    bool AimBone(Vec3* p) override {
        const std::optional<Mat4> j = m.anim.posedJoint(0x78d9813a);
        if (j) *p = row(*j, 3);
        return j.has_value();
    }
    bool GraphAnimTime(uint32_t a, float* phase, float* len) override {
        const ag::Instance* c = m.findAnim(a);
        if (!c) return false;
        *phase = c->phase;
        *len = c->duration;
        return true;
    }
    bool GraphA0Bit() override { return true; }
    bool GraphA8Bit() override { return m.graphA8(); }
    void MoverPose(const Mat4& mm) override { m.teleport(mm); }
    Vec3 MoverUp() override { return m.mv().refUp; }
    void SetMoverUp(const Vec3& v) override { m.mv().refUp = v; }
    void HmmFacing(const Vec3& fw) override { m.hm.crawlForward = fw; }
    void MoverMove(const Vec3& v, const Vec3& fw) override { msm2::mover::Move(m.mv(), v, fw, true, false, m.hm); }
    Vec3 GraphRoot() override { return m.frameRoot().t; }
    bool ActorScaled(Mat4* mm, Vec3* scale) override {
        *mm = m.hm.actor;
        *scale = {1, 1, 1};
        return true;
    }
    Vec3 Mover2f8() override { return m.mv().pubSurfaceNormal; }
    bool TrackerQuery(Vec3*, Vec3*, Vec3*, Vec3*, const Vec3&) override { return false; }  // 0xf31e30 false 79/79
    Vec3 ActorPosition() override { return m.actorPos(); }
};

void EnterW::ActorReset() { wc::LeaveCrawl({false, 0, 0}, *sw); }

// The graph side of the facing request 0x28c8f30: the layer 0 instance, its clip root tracks and the hero pose.
struct FacingW final : msm2::anim::FacingWorld {
    Core& m;
    msm2::anim::ClipClock clock{};
    explicit FacingW(Core& c) : m(c) {}
    Mat4 ActorMatrix() override { return m.hm.actor; }
    Mat4 ActorTransform() override { return m.hm.actor; }
    float Dt() override { return m.f->dt; }
    const msm2::anim::ClipClock* Clip() override {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) return nullptr;
        clock = {c->prevPhase, c->phase, c->duration};
        return &clock;
    }
    bool RootHold() override { return (m.graph.flags48 & 2) != 0; }
    Quat ClipRoot(float t0, float t1) override {
        const ag::Instance* c = m.graph.Current(0);
        return c ? m.anim.rootMotion(*c, t0, t1).q : Quat{0, 0, 0, 1};
    }
    Quat RootToEnd() override { return Layer0RootToEnd(m.anim, m.graph).q; }
    Quat FrameRoot() override { return m.frameRoot().q; }
};

// The HTM perch slots +0x570 0x11257f0 and +0x590 0x1125d20 over the host. GTA has no MSM2 stealth, combat, tunnels,
// portal targets or volumes; HTM +0x7ff bit 6 is never set on the host (only bits 0 and 1 are written), so +0x570
// always asks +0x590 with `now` and the perch buttons are never read.
struct PerchTransW final : wc::PerchTransCalls {
    Core& m;
    explicit PerchTransW(Core& c) : m(c) {}
    bool TrackerReady() override { return false; }  // 0xf310a0 false 20/20 (dev/wallcrawl-4), as TransW
    bool HasStealth() override { return true; }     // [cache+0x120]: the hero's, out of every stealth mode
    int32_t StealthMode() override { return 0; }
    bool Combat() override { return false; }        // 0x115dd50([cache+0xd8]): no MSM2 combat target
    bool CurvePoint(uint32_t, const Vec3&, Vec3*, Vec3*, Mat3*) override { unreachable("a perch curve entity"); }
    bool Portal(bool*) override { unreachable("the stealth ceiling hang"); }
    void PortalClear() override { unreachable("the stealth ceiling hang"); }
    bool Tm578() override { unreachable("the stealth ceiling hang"); }
    bool Tm588(bool, const uint32_t*) override { unreachable("the stealth wall crawl aim"); }
    bool Tm590(bool now) override { return wc::TransitionPerch(m.perchInput(), now, false, 0, *this); }
    bool PerchBlocked() override { return false; }  // 0x14544b0: the VolumeHunter query, no MSM2 volumes
    bool Clearance(bool* clear) override {
        *clear = m.checker.clear != 0;
        return m.hm.crawling;
    }
    bool PerchButton(uint32_t, bool) override { unreachable("the perch buttons (HTM +0x7ff bit 6)"); }
    uint32_t ContactEntity() override { return m.mv().contactEntity; }  // 0x3513610(mover)
    float CustomIk() override { return wc::IkTargetsOffset(*m.ik.targets); }
    bool HasCustomIk() override { return m.ik.targets.has_value(); }
    bool EntityMatrix(uint32_t, Mat4*) override { return false; }  // GTA walls have no entity transform
    uint32_t ResolveHandle(uint32_t h) override { return h; }
    bool RequestPerch(const wc::PerchRequest& q) override {
        m.pend.perch = q;
        return m.request(State::Perch, q.b.entity);
    }
};

// WallCrawlPerchClearanceChecker UpdateFirst 0x13f1700 over World::sweep. The sweep is answered when issued and read
// by the next update, as Coll_GetResult reads the query.
struct ClearanceW final : wc::ClearanceWorld {
    Core& m;
    explicit ClearanceW(Core& c) : m(c) {}
    bool StateActive() override { return m.st == State::Perch; }  // the other four states are not hosted
    bool SweepHit(uint16_t id, uint16_t gen) override {
        auto it = m.perchSweeps.find(uint32_t(gen) << 16 | id);
        if (it == m.perchSweeps.end()) unreachable("a clearance sweep the checker did not issue");
        return it->second;
    }
    bool MoverUp(Vec3* up) override {
        *up = m.mv().refUp;
        return true;
    }
    Vec3 ActorPos() override { return m.actorPos(); }
    uint32_t IssueSweep(const Vec3& a, const Vec3& b, float r) override {
        coll::Hit hit{};
        const uint32_t h = (1u << 16) | (++m.perchSweepNext & 0xfffe);
        m.perchSweeps[h] = coll::sweep(m.world, a, b, r, coll::presetMask(3), hit);
        return h;
    }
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
    Mat4 Bone(uint32_t h) override { return m.anim.posedJoint(h).value(); }
    int16_t Fade() override { return m.fade; }
    void SetFade(int16_t v) override { m.fade = v; }
    void SetFacing(const Vec3& v) override { m.hm.crawlForward = v; }
    Vec3 MoverUp() override { return m.mv().refUp; }
    Vec3 Facing() override { return m.hm.crawlForward; }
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
    // 0x105c2e0, the camera system's reactivation of the hero camera (mover vf12), is not hosted.
    void CameraExit() override { m.cam().pivotRelease(); }
    void ResetLook() override {}
    void TrackerRelease() override { m.tracker.reset(); }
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
    uint32_t Random() override { return msm2::state::Xorshift128(m.rng); }
    bool AnimLayer(uint32_t hash) override { return m.findAnim(hash) != nullptr; }
    bool PhaseClip(uint32_t* hash, Vec3* f3d0) override {
        const ag::Instance* c = m.controller();
        if (!c) return false;
        *hash = c->cls->hash();
        *f3d0 = {c->window.phase, c->window.lo, c->window.hi};
        return true;
    }
    void ClipParam(uint32_t hash, float* v) override { m.instanceParam(hash, v); }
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
    Vec3 ActorPosition() override { return m.actorPos(); }
    bool TrackerQuery(Vec3*, Vec3*, Vec3*, Vec3*, const Vec3&) override { return false; }  // 0xf31e30 false 79/79
    void SendMessage() override {
        m.inbox = std::move(m.outbox);
        m.outbox.clear();
    }
    bool AnimNearEnd() override { return m.graph.NearEnd(0.05f, 0); }
    const uint8_t* Contacts(int32_t*) override { return nullptr; }  // CVCResolver: MSM2 characters, not in GTA
    bool ActorQuery(uint32_t) override { return false; }
    bool Tm1138880() override { unreachable("TM 0x1138880"); }
    void PostEvent(uint32_t) override { sendActorEvent(0x9d2744ef); }  // the argument is the actor id
    bool Tm68(bool a, uint32_t hash) override { return m.hostExit(m.h->idle(crawlIdleForced(a, hash))); }
    bool TmJump() override { return false; }
    bool Tm250() override { return false; }
    bool Tm260() override { return false; }
    bool Tm280() override { return false; }
    bool TmGroundJump() override { return false; }
    bool TmWebZip() override { return m.hostExit(m.h->webZip(0x802)); }
    bool Tm450() override { return false; }
    bool Tm4c8() override { return false; }
    bool Tm530(bool a) override {
        return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0x942cec71, a, false, tr);
    }
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm560(const Vec3& dir) override { return wc::TransitionCorner(m.transInput(), dir, tr); }
    // Idle's +0x570(TimeInState, 0, 1) and Move's +0x570(0, 0, 1).
    bool Tm570(float t) override {
        PerchTransW pt(m);
        return wc::TransitionPerchIdle(m.perchInput(), t, nullptr, true, pt);
    }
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
    bool TrackerReset() override {
        if (!m.tracker) return false;
        m.tracker->flags &= ~2;
        return true;
    }
    void ObjSetup(bool) override {}
    void TrackerStop() override {
        if (!m.tracker) return;
        m.tracker->flags |= 2;
        m.tracker->held = 0.0f;
    }
    void GraphHold(bool on) override { m.graph.flags48 = on ? m.graph.flags48 | 2 : m.graph.flags48 & ~2u; }
    void GraphUpdate() override {}  // STAND-IN: 0x28ce350 RequestZeroStepEval (dt-0 advance and pose)
    void AimUpdate() override { m.f->aim->update({m.f->dt, m.f->hero, m.f->camera, m.f->input, m.f->inputHost}); }
    float AimYaw() override { return m.f->aim->yaw(); }
    float AimPitch() override { return m.f->aim->pitch(); }
    int32_t ActionBusy() override { return 0; }
    bool Tm70() override { return m.hostExit(m.h->run(kCrawlRun)); }
    bool Tm660() override { return false; }
};

// WallCrawlSurfaceProbe's engine side: the hunter's records, the hero pose and the hero graph.
struct SurfaceProbeW final : wc::SurfaceProbeWorld {
    Core& m;
    explicit SurfaceProbeW(Core& c) : m(c) {}
    const msm2::wallcorner::Record& Record(int i) override { return m.corner.record(i, m.f->frame); }
    Vec3 HunterUp() override { return m.corner.state().prevUp; }
    const Mat4* ActorTransform() override { return &m.hm.actor; }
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
    Mat4 ActorTransform() override { return m.hm.actor; }
    Vec3 ActorPosition() override { return m.actorPos(); }
    bool PrevIsPerch() override { return false; }
    Mat4 EntityMatrix(uint32_t) override { return kI4; }
    void MoverJumpFlags() override { m.mv().flags2 |= 0xa0; }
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
    void Hero10ba850() override {}  // STAND-IN: HeroMoverManager lift (mover_lift.h, not hosted)
    // ToJump / ToFall's v (0x13dad90: half the wall normal, 1 m down) holds the standing capsule half a metre off the
    // crawled face (MSM2 take dev/claude-fixes-wall-crawl-crawl2: capsule offset (-0.5, -1, 0) off an east wall).
    void HeroVelocity(const Vec3& v) override { m.liftFeet(v, true); }
    // 0x350c8e0, 0x350cab0, 0x350c7e0(hero, rate): those channels back to 0 at `rate` per second.
    void HeroSpeed(float rate) override { m.liftSpeed(rate, true); }
    bool HasHero() override { return true; }
    void MoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void MoverModes(int32_t m628, int32_t m624) override {
        m.mv().actorMode = uint32_t(m628);
        m.mv().upMode = uint32_t(m624);
    }
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.movePose(disp, rot, false); }
    // 0x3533ce0(0x35139d0(mover), 1) is not hosted, as SharedWorld::MoverReset.
    void MoverRelease() override {
        m.moverFlags(false, 1);
        m.mv().up = {0, 1, 0};
        msm2::mover::SetUp(m.mv(), {0, 1, 0});
        MoverModes(2, 0);
    }
    void DriverOnEnter() override {}
    void DriverOnExit() override {}
    Vec3 CamOffset() override { return msm2::camera::FollowController_Pivot(m.cam().controller(), m.cam().target().mat); }
    Mat4 CamMatrix() override { return m.cam().target().mat; }
};

struct ToJumpW final : ExitW<wc::ToJumpWorld> {
    using ExitW::ExitW;
    void CameraEnter(const Vec3& point) override {
        m.cam().pivotPoint(point);
        m.cam().freeze(true);
        m.cam().targetMode(1, 2);
        msm2::camera::CameraTargetBlender_Snap(m.blender(), false);
        m.cameraEvent = Core::CameraEvent::ToJump;
    }
    // 0x1060f20(cam, 0.25) holds off the camera choice 0x1065590, which the host does not run.
    void CameraExit() override {
        m.cam().pivotFromWorld(true);
        m.cam().freeze(false);
        msm2::camera::CameraTargetBlender_Catchup(m.blender(), 0.05f, 0.45f);
    }
    bool Tm2d0(const Vec3& up) override { return m.hostExit(m.h->jump(up)); }
};

struct ToStandW final : ExitW<wc::ToStandWorld> {
    using ExitW::ExitW;
    uint32_t GraphId() override { return 1; }
    uint32_t MoverId() override { return 2; }
    void MoverHold() override { m.mv().flags |= 1; }
    void MoverPlatform(uint32_t) override {}  // the wall has no transform to follow
    bool RequestClip(uint32_t anim) override {
        m.clip = m.graph.ByHandle(m.graph.Request(anim, -1.0f));
        m.clipProbe = false;
        return m.clip != nullptr;
    }
    float ClipLength() override { return m.clip->duration; }
    bool GraphHasAnim(uint32_t anim) override { return m.findAnim(anim) != nullptr; }
    bool TmMove() override { return m.hostExit(m.h->run(kCrawlRun)); }
    bool TmIdle() override { return m.hostExit(m.h->idle(kCrawlIdle)); }
    void CameraExit() override {
        m.cam().clearMode(1);
        m.cam().pivotRelease();
    }
};

struct ToFallW final : ExitW<wc::ToFallWorld> {
    using ExitW::ExitW;
    void CameraEnter(const Vec3& point) override {
        m.cam().pivotPoint(point);
        m.cam().targetMode(1, 2);
        msm2::camera::CameraTargetBlender_Hold(m.blender(), 0.33f);
        m.cameraEvent = Core::CameraEvent::ToFall;
    }
    void CameraExit() override {
        m.cam().pivotRelease();
        msm2::camera::CameraTargetBlender_HoldRelease(m.blender());
        msm2::camera::CameraTargetBlender_Catchup(m.blender(), 0.1f, 1.0f);
    }
    // 0x2c00950 with radius 0.1 (wallcrawl_tofall.h).
    bool FloorProbe(const Vec3& from, const Vec3& to, float* y) override {
        coll::Hit hit{};
        if (!coll::sweep(m.world, from, to, 0.1f, coll::presetMask(6), hit)) return false;
        *y = hit.pos.y;
        return true;
    }
    Vec3 MoverAverageVelocity(float window) override { return msm2::mover::AverageVelocity(m.history, window, true); }
    bool TransitionFall(const Vec3& vel, const msm2::state::FallRequest& r) override {
        return m.hostExit(m.h->fall(vel, &r, true));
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
    bool WallTransform(uint32_t, Mat4*, Vec3*) override { return false; }
    void MoverWallAttach(uint32_t) override {}  // the wall has no transform to follow
    void MoverFlagsSet() override { m.mv().flags2 |= 0xa0; }  // 0x119e1c0
    void ExitA8() override {}
    void MoverWallDetach() override {}
    void MoverFlagsClear() override { m.mv().flags2 &= ~0xa0u; }  // 0x119e210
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
    void CameraEnterFlags() override {
        m.cam().targetState().src.flags |= 0x80;
        m.cam().targetMode(1, 2);
    }
    void ProbeSetWall(const Vec3&, const Vec3& normal, const Vec3& disp) override { m.h->probeWall(normal, disp, false); }
    void Cache2d8Enter() override {}
    void BaseExit() override {}
    void Cache2d8Exit() override {}
    // ---- shared state
    bool ActorTransform(Mat4* a, Vec3* scale) override {
        *a = m.hm.actor;
        *scale = {1, 1, 1};
        return true;
    }
    Vec3 ActorPosition() override { return m.actorPos(); }
    void SetActorPosition(const Vec3& p) override { m.setActorPos(p); }
    void WallInfo(const Vec3& normal, const Vec3& dir) override { m.h->trackerWallInfo(normal, dir); }
    void GraphRestart() override { m.graph.Restart(0); }
    void AnimRequest(uint32_t anim) override { m.graph.Request(anim, -1.0f); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    // 0x350cf90(HMM) is the mover: +0x154 bit 26 skips the next body Begin's capsule morph. 0x10ba850 clears HMM
    // +0xef8 and two bytes of its +0xdcc object, none of which the host has.
    void HmmCrawlExit() override { m.mv().flags |= 0x4000000; }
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
    // STAND-IN for HeroState_Move 0x119e880: MoverStandard_Move(disp, facing) turning at once.
    void HeroMove(const Vec3& disp, const Vec3& facing) override {
        msm2::mover::Move(m.mv(), disp, facing, true, false, m.hm);
    }
    bool HasMover() override { return true; }
    void MoverF104(const Vec3& v) override { m.mv().up = v; }
    void MoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void MoverMode(int32_t m628) override { m.mv().actorMode = uint32_t(m628); }
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.movePose(disp, rot, true); }
    bool HasHmm() override { return true; }
    void HmmSpeed(float v) override { m.liftSpeed(v, true); }
    void Feet(const Vec3& v) override { m.liftFeet(v, true); }
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    bool HeroConfigB0(float* v) override {
        *v = m.h->wallRunConfig().fb0;
        return true;
    }
    // ---- driver
    wc::ToWallRunShared& Remote() override { return m.towS; }
    void CameraFromCrawl() override { m.cam().pivotFromWorld(false); }
    // 0x11319b0: B with a partner of HeroCombatChoreoManager [cache+0x158]; no MSM2 combat on the host (as the wall run's).
    bool Try7a0(const Vec3&) override { return false; }
    bool TryTopMount(const Vec3& normal, const Vec3& dir, float speed, bool low) override {
        return m.hostExit(m.h->topMount(normal, dir, speed, low));
    }
    bool TryToLedge(const Vec3& normal, const Vec3& dir) override { return m.hostExit(m.h->toLedge(normal, dir)); }
    bool TryAnimToWallRun(const Vec3& normal, const Vec3& dir, uint32_t handle, float speed, float time) override {
        return m.hostExit(m.h->animToWallRun(normal, dir, handle, speed, time));
    }
    bool Fall() override { return m.hostExit(m.h->fall({0, 0, 0}, nullptr, true)); }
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
    Mat4 ActorTransform() override { return m.hm.actor; }
    Vec3 ActorPosition() override { return m.actorPos(); }
    Vec3 HmmCapsuleLift() override { return m.hm.lifts.capsule; }
    void MoverCrawlFlags() override { m.mv().flags2 |= 0xa0; }
    void MoverClearFlags() override { m.moverFlags(false, 0x4000); }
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
        coll::Hit h{};
        if (!coll::sweep(m.world, from, to, radius, coll::presetMask(3), h)) return false;
        *hit = h.pos;
        return true;
    }
    void BodySize(float, float, float) override {}  // STAND-IN: no capsule (MoverBodySize, HMM vf+0x80)
    void HmmCapsule(float) override {}  // STAND-IN: HeroMoverManager lift (mover_lift.h, not hosted)
    void HeroMove(const Vec3& v) override { m.liftFeet(v, false); }
    float AnimTime() override { return m.graph.LayerTime(0); }
    wc::RootMotion GraphRootMotion(float t0, float t1) override { return toRoot(m.anim.rootMotion(current(), t0, t1)); }
    void MoverF104(const Vec3& v) override { m.mv().up = v; }
    void MoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void MoverMode(int32_t m628) override { m.mv().actorMode = uint32_t(m628); }
    void MoverPose(const Vec3& disp, const Mat3& rot) override { m.movePose(disp, rot, true); }
    void MoverFacing(const Vec3& f) override { msm2::mover::SetFacing(m.mv(), f); }
    void HmmFacing(const Vec3& f) override { m.hm.crawlForward = f; }
    bool NextIsCrawl() override { return isA(m.nextShared, kCrawlBase); }
    void GroundProcClear() override {
        if (m.hm.crawling) m.hm.surface.off = 0;
    }
    void HmmExit() override {}  // STAND-IN: HeroMoverManager lift (mover_lift.h, not hosted)
    // ---- driver
    void DriverOnEnter() override { wc::BaseOnEnter(m.fromD, mw); }
    void CameraFromWallRun() override {
        m.cam().pivotFromWorld(false);
        m.cam().targetMode(1, 2);
    }
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm530() override { return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0, false, false, tr); }

    const ag::Instance& current() const {
        const ag::Instance* c = m.graph.Current(0);
        if (!c) unreachable("WallRunToWallCrawl without a layer 0 clip");
        return *c;
    }
};

// HeroStateWallCrawlPerch and its driver: the base calls as in MoveW / SharedW. Not MSM2 here (STAND-IN no-ops or
// answers, as in the other crawl states): HeroMoverManager feet and speed, the IK (custom targets, chains, perch IK),
// the z bias, [cache+0xd0] input flags and the input mode 0x26, the look-at and platform components, and of the
// HeroCameraManager 0x105ea80 / 0x105eb10 (the target's no_yaw cm+0x1304, the WallPerch camera inputs cm+0x7c0..+0x7d8,
// component 0xc202080 +0x4c), the blend spring 0xf7def0 of the jump exit and cm+0x1230, read as 0. The
// actor's bounding sphere only feeds the HeroMoverManager feet.
struct PerchW final : wc::PerchWorld {
    Core& m;
    MoveW& mw;
    SharedW& sw;
    PerchW(Core& c, MoveW& w, SharedW& s) : m(c), mw(w), sw(s) {}
    // ---- shared state
    void SharedBaseOnEnter() override { wc::SharedOnEnter(m.perchS.base, m.entity, sw); }
    void SharedBaseOnExit() override { wc::SharedOnExit({true, 0, 0}, sw); }
    void SharedRefresh() override { wc::SharedRefresh(m.perchS.base, sw); }
    uint32_t ActorHandle() override { return 0; }  // the host's actor id, as MoveEnv::actorId
    float PhaseClock() override { return float(m.f->now); }  // the hero's entity clock is the game clock
    wc::PerchActor Actor() override { return {true, m.hm.actor, {0, 0, 0}, 0.0f, {1, 1, 1}}; }
    Mat3 EntityRot(const Mat3& r) override { return r; }  // GTA walls have no entity transform
    bool SelectClip(uint32_t anim) override { return m.selectClip(anim); }
    // 0x3256bd0(actor, clip, 0x3bff28c9, ends, 2, 0): the times of the first two such events.
    void ClipEnds(float* ends) override {
        const std::vector<ag::Graph::Event> e = m.graph.EventsOf(*m.clip, 0x3bff28c9);
        if (e.size() > 2) unreachable("more than two end events on the perch intro (0x3256bd0 stops at two)");
        for (size_t i = 0; i < e.size(); i++) ends[i] = e[i].time;
    }
    float ClipRange() override { return m.eventTime(*m.clip, 0x54638a5f); }
    float ClipLength() override { return m.clip->duration; }
    void ClipVar(float v) override { m.clipVar(v); }
    wc::RootMotion ClipRootMotion() override { return toRoot(m.anim.rootMotion(*m.clip, 0.0f, m.clip->duration)); }
    void ClipRelease() override { m.clip = nullptr; }
    void MacroSet() override { m.macro |= 0x10000; }
    void MacroClear() override { m.macro &= ~0x10000u; }
    bool HasHmm() override { return true; }
    void HmmFeet(const Vec3& v) override { m.liftFeet(v, true); }
    void HmmSpeed(float v) override { m.liftSpeed(v, true); }
    void ZBias3() override {}                   // STAND-IN: the crawl z bias, as SharedW::ZBias
    void MoverEnter() override {
        m.moverFlags(true, 1);
        m.mv().actorMode = 4;
    }
    void MoverExit() override {
        m.moverFlags(false, 1);
        m.mv().actorMode = 2;
    }
    void Hmm115ca30() override {}               // STAND-IN: [cache+0xd0] input flags, as MoveW::ActivateFlags
    void PerchToCrawlIk(const Vec3&) override {}  // STAND-IN: IK custom targets
    void SubscribePreUpdate() override {}       // frame() runs PerchPreUpdate while the state is active
    bool PerchToCrawlIkTarget(Vec3*) override { return false; }  // the component PerchToCrawlIk would add
    void PerchToCrawlIkOff() override {}
    void PerchIkOn() override {}                // STAND-IN: IK chains and the perch IK component
    void PerchIkOff() override {}
    bool PerchIkPresent() override { return false; }
    void PerchIkWeight(float) override { unreachable("the perch IK weight"); }
    float AnimTime() override { return m.graph.LayerTime(0); }
    float TimeInPhase() override { return m.graph.LayerTime(0); }
    void GraphVar(uint32_t hash, float v) override { m.graph.SetVar(hash, v); }
    void MessageBase() override {}
    bool MessageRead(uint32_t hash, void* dst, uint32_t size) override { return m.read(hash, dst, size); }
    void GraphRequest(uint32_t anim, float blend) override { m.graph.Request(anim, blend); }
    wc::RootMotion GraphRoot() override { return m.clipSoFar(); }
    float SlowMotion() override { return 1.0f; }  // the host has no MSM2 slow motion
    void GraphRate(float r) override { m.graph.SetRate(r, 0); }
    bool GraphA0Bit() override { return true; }
    bool GraphA8Bit() override { return m.graphA8(); }
    bool Layer0Plain() override {
        const ag::Instance* c = m.graph.Current(0);
        return c && !(c->flags & 0x300000);
    }
    float GameTimeScale() override { return 1.0f; }
    Vec3 MoverF104() override { return m.mv().up; }
    void SetMoverF104(const Vec3& v) override { m.mv().up = v; }
    void MoverUpTo(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    // 0x3514a30(mover, &p, &b): MovePose 0x3514690 with p minus the actor position (0x378800).
    void MoverPose(const Vec3& p, const Mat3& b) override {
        const Vec3 a = m.actorPos();
        m.movePose({float(msm2::sf(p.x) - a.x), float(msm2::sf(p.y) - a.y), float(msm2::sf(p.z) - a.z)}, b, false);
    }
    void HmmFacing(const Vec3& f) override { m.hm.crawlForward = f; }
    // ---- driver
    uint32_t HandleCopy(uint32_t h) override { return h; }
    void Input744() override {}
    void SubscribeLine() override {}  // WebLineConnectedEvent: no web line connects while perched on the host
    void LookAt(const Vec3&, const Vec3&, uint32_t) override {}
    Mat4 CamMatrix() override { return m.cam().target().mat; }
    Vec3 DirToWorld(const Vec3& v, uint32_t) override { return v; }
    void CamMode(uint32_t m80, uint32_t m84) override { m.cam().targetMode(int32_t(m80), int32_t(m84)); }
    void CamTarget(const Vec3& p, uint8_t mode) override { m.f->cameraTarget->at(p, mode); }
    Vec3 CamOffset() override { return msm2::camera::FollowController_Pivot(m.cam().controller(), m.cam().target().mat); }
    void CamPerch(const Vec3&, const Vec3&, uint32_t) override {}
    Vec3 DirToEntity(const Vec3& v, uint32_t) override { return v; }
    Vec3 PointToEntity(const Vec3& p, uint32_t) override { return p; }
    Vec3 PointToWorld(const Vec3& p, uint32_t) override { return p; }
    void CamLook(const Vec3& p) override { m.cam().pivotPoint(p); }
    void PlatformBasis(const Mat3&) override {}
    void InputModeOn() override { unreachable("the perch input mode (request bit 1)"); }
    void InputModeOff() override { unreachable("the perch input mode (request bit 1)"); }
    void SubscribeCamera() override { m.cameraEvent = Core::CameraEvent::Perch; }
    bool HasCam() override { return true; }
    void CamRelease() override {}
    void CamReset() override { m.cam().pivotRelease(); }
    void CamBlendOut() override {}
    void LookReset() override {}
    void PlatformReset() override {}
    void SendMessage() override {
        m.inbox = std::move(m.outbox);
        m.outbox.clear();
    }
    float CamBlend() override { return 0.0f; }
    void CamCommit() override { msm2::camera::CameraTargetBlender_Snap(m.blender(), false); }
    void TmStamp() override { msm2::state::TmSet(m.tm(), msm2::state::kTmB68, m.f->frame); }
    Vec3 ActorPos() override { return m.actorPos(); }
    bool Tm4d0(const Vec3&) override { unreachable("the stealth perch slot +0x4d0 (input mode)"); }
    bool TmZip() override { return (m.tm().f7ff >> 6) & 1; }
    bool Tm260() override { return false; }  // as MoveW
    bool Tm450() override { return false; }  // TransitionWebTunnel: no WebTunnel actors in Los Santos
    bool Tm1138810() override { return (m.tm().f7ff >> 7) & 1; }
    bool TmWebZip() override { return m.hostExit(m.h->webZip(0x1008)); }
    bool Tm5b0(const Vec3&) override { return false; }  // HeroStateWallCrawlFire: no MSM2 combat
    bool Tm4c8() override { return false; }             // no interaction prompts on the host
    bool Tm728() override { return false; }             // as MoveW
    bool Tm290(const Vec3&) override { return false; }  // the web yank wall perches are mission props
    bool LineCurve(uint32_t line, Vec3*, Vec3*, uint64_t*) override {
        if (line) unreachable("a web line entity on the perch");
        return false;
    }
    bool Tm6c0(uint64_t, float, const Vec3&, bool) override { unreachable("the beam from the perch's web line"); }
    bool TmLocked() override { return (m.tm().f7ff >> 5) & 1; }
    bool Tm2d8(const Vec3& fwd, float window) override { return m.hostExit(m.h->perchJump(fwd, window)); }
    bool Tm2e0(const Vec3& fwd, float window) override { return m.hostExit(m.h->perchDrop(fwd, window)); }
    int32_t StealthMode() override { return 0; }
    Vec3 StickDir(const Vec3& up) override {
        const msm2::stick::Args a{true, 0.02f, 0.0f, &up, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
        return m.f->input->stickWorld(a, nullptr, nullptr, *m.f->inputHost);
    }
    // TM +0x500 TransitionWallCrawlEnter 0x1122ad0: back onto the wall through HeroStateWallCrawlEnter.
    bool Tm500(const Vec3& point, const Vec3& normal, uint32_t entity, const Vec3& up) override {
        EntryW e(m);
        return wc::TransitionEnter(m.entryInput(), point, normal, entity, up, 0, -1.0f, e);
    }
    // ---- BaseWorld (the driver's, as MoveW)
    void StateCallback(float dt) override { mw.StateCallback(dt); }
    bool WallMatrix(Mat4* w) override { return mw.WallMatrix(w); }
    float TimeSinceMessage() override { return mw.TimeSinceMessage(); }
    float TimeInState() override { return mw.TimeInState(); }
    void MessageField(uint32_t hash, const void* v, uint32_t size) override { mw.MessageField(hash, v, size); }
    void SendPhaseMessage() override { mw.SendPhaseMessage(); }
    void SetLook(const Vec3& d) override { mw.SetLook(d); }
    Mat4 ViewXform() override { return mw.ViewXform(); }
    Mat4 Bone(uint32_t h) override { return mw.Bone(h); }
    int16_t Fade() override { return mw.Fade(); }
    void SetFade(int16_t v) override { mw.SetFade(v); }
    void SetFacing(const Vec3& v) override { mw.SetFacing(v); }
    Vec3 MoverUp() override { return mw.MoverUp(); }
    Vec3 Facing() override { return mw.Facing(); }
    bool StickPolar(float* mag, float* ang) override { return mw.StickPolar(mag, ang); }
    void DriverActivate() override { mw.DriverActivate(); }
    void ActivateFlags(bool zip) override { mw.ActivateFlags(zip); }
    void DriverOnEnter() override { mw.DriverOnEnter(); }
    uint32_t EnterHandle() override { return mw.EnterHandle(); }
    void StateOnExit() override { mw.StateOnExit(); }
    bool NextIsA(uint32_t cls) override { return mw.NextIsA(cls); }
    void CameraExit() override { mw.CameraExit(); }
    void ResetLook() override { mw.ResetLook(); }
    void TrackerRelease() override { mw.TrackerRelease(); }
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
    Mat4 ActorTransform() override { return m.hm.actor; }
    Vec3 ActorPosition() override { return m.actorPos(); }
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
    void MoverFlags(bool set) override { m.moverFlags(set, 1); }
    void GroundProcOn() override { m.hm.surface.off = 1; }
    void GroundProcOff() override { m.hm.surface.off = 0; }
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
    void BodyProcExit() override {
        if (m.hm.crawling) m.hm.body.crawl.timer = 0.5f;  // 0x1531660
    }
    void AudioOff() override {}
    void MoverRelease() override {}
    void MoverUp(const Vec3& up) override { msm2::mover::SetUp(m.mv(), up); }
    void MoverModes(int32_t m628, int32_t m624) override {
        m.mv().actorMode = uint32_t(m628);
        m.mv().upMode = uint32_t(m624);
    }
    void MoverF104(const Vec3& v) override { m.mv().up = v; }
    void MoverFacing(const Vec3& f) override { msm2::mover::SetFacing(m.mv(), f); }
    void MoverMove(const Vec3& d, const Mat3& rot) override { m.movePose(d, rot, false); }
    void HmmFacing(const Vec3& f) override { m.hm.crawlForward = f; }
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
    bool CrawlBit() override { return (m.macro & 0x4000) != 0; }
    void LandAudio() override {}
    void MoverStop() override { msm2::mover::Hold(m.mv(), m.hm); }
    void LeaveCrawl() override { wc::LeaveCrawl({false, 0, 0}, sw); }
    // ---- driver
    void DriverOnEnter() override { wc::BaseOnEnter(m.cornerD.b, mw); }
    void Tracker58(bool set) override {
        if (!m.tracker) return;
        m.tracker->flags = set ? m.tracker->flags | 2 : m.tracker->flags & ~2;
    }
    void CameraCallback() override { m.cameraEvent = Core::CameraEvent::Corner; }
    void CameraExit(bool inside) override {
        m.cam().pivotRelease(-1.0f, -30.0f, 1.5f);
        m.cam().clearMode(1);
        if (inside) m.cam().targetState().src.duration_req = 0.1f;
    }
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
    bool Tm2a8() override { return m.hostExit(m.h->groundJump()); }
    bool TmC8() override { return m.hostExit(m.h->roll()); }
    bool Tm70() override { return m.hostExit(m.h->run(kCrawlRun)); }
    bool Tm68() override { return m.hostExit(m.h->idle(kCrawlIdle)); }
    bool Tm538() override { return wc::TransitionMove(m.transInput(), false, tr); }
    bool Tm530() override { return wc::TransitionIdle(m.transInput(), -1.0f, 0, nullptr, 0, false, false, tr); }
};

struct CornerCameraW final : wc::CornerCameraWorld {
    Core& m;
    explicit CornerCameraW(Core& c) : m(c) {}
    bool CameraCurrent() override { return true; }  // the hero camera is the host's only camera
    Vec3 CameraUp() override { return m.cam().mover().basis.r[1]; }
    void VolumeUp(const Mat4&, Vec3*) override {}  // GTA levels have no MSM2 camera-up volumes
    Vec3 CameraForward() override { return row(m.f->camera, 2); }
    float CameraStick() override { return m.f->input->cameraStick(); }
    float AnimTime() override { return m.graph.LayerTime(0); }
    float AnimLength() override { return m.graph.LayerDuration(0); }
    Vec3 RiderDir(const Vec3&, const Vec3& d) override { return m.hm.surfaces->dir(d); }
    void InsideMode() override {
        m.cam().targetState().src.duration_req = 0.05f;
        m.cam().targetMode(3, 2);
    }
    void RoofMode() override { m.cam().forceMode(1, 1); }
    void CameraAt(const Vec3& p) override { m.f->cameraTarget->at(p, 0); }
    void PivotUp(const Vec3& up) override { m.cam().pivotUp(up, false); }
    void Recenter(const Vec3& d) override { m.cam().mover().recenter = d; }
};

}  // namespace wcdetail

using namespace wcdetail;

// TransitionWallGrasp 0x112c300 from the air checks and 0x112c7e0 from the swing's.
struct GraspTransW final : wc::GraspTransitionCalls {
    Core& m;
    explicit GraspTransW(Core& c) : m(c) {}
    void TrackerArm() override {}
    bool WallRun(const Vec3& dir) override { return m.hostExit(m.h->wallRun(0x101, &dir)); }
    bool LedgeGrab() override { return m.hostExit(m.h->ledgeGrab(6)); }
    // A grasp contact without kWallRun / kWallCrawl (GTA props 0x43f, fences, foliage: world-queries.md "GTA
    // surfaces"): TransitionFall(&0, 0, null), not forced.
    bool Fall() override { return m.hostExit(m.h->fall({0, 0, 0}, nullptr, false)); }
    bool NoWallStick(uint32_t) override { return false; }  // no ModifyWallStick components in Los Santos
    Vec3 EntityPoint(uint32_t, const Vec3& p) override { return p; }
    Vec3 EntityDir(uint32_t, const Vec3& d) override { return d; }
    bool Request(const wc::GraspRequest& q) override {
        m.pend.grasp = q;
        return m.request(State::Grasp, q.entity);
    }
};

// HeroStateWallGrasp's batch and HeroStateWallGraspLocal's CheckTransitions with HTM vf161 0x1122a00.
struct GraspW final : wc::GraspHunterCalls, wc::GraspBatchCalls, wc::GraspCheckCalls {
    Core& m;
    EntryW& entry;
    GraspW(Core& c, EntryW& e) : m(c), entry(e) {}
    // ---- HTM vf161
    bool HunterSurface(Vec3* point, Vec3* normal, uint32_t* entity) override {
        return entry.HunterSurface(2.0f, point, normal, entity);
    }
    bool Enter(const Vec3& point, const Vec3& normal, uint32_t e, const Vec3& up, uint32_t u5c, float f58) override {
        return wc::TransitionEnter(m.entryInput(), point, normal, e, up, u5c, f58, entry);
    }
    // ---- batch
    bool TestHit(uint32_t handle) override {
        if (!handle) return false;
        auto it = m.graspTests.find(handle);
        if (it == m.graspTests.end()) unreachable("a contact test read twice");
        const bool hit = it->second;
        m.graspTests.erase(it);
        return hit;
    }
    uint32_t IssueTest(const Vec3& at) override {
        m.world.overlap(at, 0.4f, m.overlapHits);
        const uint32_t h = ++m.graspTestNext;
        m.graspTests[h] = !m.overlapHits.empty();
        return h;
    }
    void GraphRequest(uint32_t id) override { m.graph.Request(id, -1.0f); }
    bool ClipNearEnd() override { return m.graph.NearEnd(0.05f, 0); }
    void Move(const Vec3& disp, const Vec3& facing, float) override {
        msm2::mover::Move(m.mv(), disp, facing, false, false, m.hm);  // 0x119e880 passes turn 0, snap 0
    }
    float FeetReach() override { return m.hm.lifts.radiusTarget; }
    void Feet(const Vec3& v) override { m.liftFeet(v, true); }
    void Push(const Vec3&) override {}
    // ---- CheckTransitions
    const wc::GraspConfig& Config() override { return m.t->grasp; }
    wc::EntityRows Entity() override { return kRowsI; }
    float TimeInState() override { return m.timeInState(); }
    bool Hands() override { return m.graspS.hands != 0; }
    float Stick(Vec3* dir) override {  // 0x1136cb0: TM +0x7d4, 0x1136c70: TM +0x760
        *dir = tmGet<Vec3>(m.tm(), 0x760);
        return m.tm().f7d4;
    }
    bool LedgeGrab() override { return m.hostExit(m.h->ledgeGrab(0)); }
    bool WallRun() override { return m.hostExit(m.h->wallRun(0x80, nullptr)); }
    bool Tm1c0() override { return false; }
    bool Tm1f8() override { return false; }
    bool Tm170(float) override { return false; }
    bool Tm260() override { return false; }
    bool CrawlEnter() override { return wc::HunterCrawlEnter(0xad8ebbfe, 0.24f, *this); }
    bool Tm2c8(const Vec3&) override { return false; }
    bool Tm158(const Vec3& n, float t) override { return m.hostExit(m.h->jumpDodge(n, t)); }
    bool HasButtons() override { return true; }
    bool Pressed(uint32_t hash) override { return m.pressed(hash, 0.2f); }
    void Consume(uint32_t hash) override { m.consume(hash); }
    bool Fall(const Vec3& vel, const msm2::state::FallRequest& r) override {
        return m.hostExit(m.h->fall(vel, &r, true));
    }
};

struct HostWallCrawl::Impl : Core {
    TransW trans{*this};
    EntryW entry{*this};
    EnterW enterW{*this, trans};
    SharedW sharedW{*this};
    MoveW moveW{*this, trans};
    SurfaceProbeW probeW{*this};
    ToJumpW jumpW{*this};
    ToFallW fallW{*this};
    ToStandW standW{*this};
    ToWallRunW towW{*this};
    FromWallRunW fromW{*this, trans, moveW, sharedW};
    CornerW cornerW{*this, trans, moveW, sharedW};
    GraspTransW graspTrans{*this};
    GraspW graspW{*this, entry};
    PerchW perchW{*this, moveW, sharedW};
    ClearanceW clearanceW{*this};
    using Core::Core;

    void begin(const WallCrawlFrame& fr, WallCrawlHost& host) {
        f = &fr;
        h = &host;
        pend = Pending{};
        pw.actor = actorPos();
        probes.clear();
        clip = nullptr;
        hm.frameDt(fr.dt);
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
            case State::Grasp: return wc::GraspCheckTransitions(graspD, graspW);
            case State::Perch: return wc::PerchLocalCheckTransitions(perchD, perchS, perchW);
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
            case State::Perch: nextLocal = kPerchLocal, nextShared = kPerch; break;
            case State::None: nextLocal = nextShared = kOutside; break;
            case State::Enter:
                if (st != State::Grasp && st != State::Perch) unreachable("a crawl entry from the crawl");
                nextLocal = kEnterLocal, nextShared = kEnter;
                break;
            case State::FromWallRun: unreachable("a wall run entry from the crawl");
            case State::Grasp: unreachable("a wall grasp from the crawl");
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
            case State::Perch:
                wc::PerchLocalOnExit(perchD, x, perchW);
                wc::PerchOnExit(perchS, {nextShared, 0}, perchW);
                break;
            case State::Grasp:
                // HeroStateWallGraspLocal OnExit 0x1341740: the wall hunter's wanted direction cleared (0xf5dfe0).
                hunter.setWanted({0, 0, 0});
                // HeroStateWallGrasp OnExit 0x1340030: HeroMacroState 0x20000 off, mover +0x77c 0xa0 off (0x119e210).
                macro &= ~0x20000u;
                mv().flags2 &= ~0xa0u;
                break;
            case State::None: unreachable("an exit without a crawl state");
        }
        nextLocal = nextShared = 0;
        inbox.clear();
        outbox.clear();
        cameraEvent = CameraEvent::None;
    }

    // Activation and OnEnter of the shared state, then of the driver, after HTM 0x11396f0's HeroCameraManager vf34.
    void enter() {
        f->cameraTarget->stateChange();
        st = pend.to;
        entity = pend.entity;
        enterTime = f->now;
        // Drivers start as the engine Component ctor leaves them: time scale (+0x18) 1, the rest 0.
        switch (st) {
            case State::Enter:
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
            case State::Perch:
                wc::BaseActivate(perchD.b, false, moveW);  // vf10 0x13dbb10
                wc::PerchLocalOnEnter(perchD, pend.perch, perchW);
                wc::SharedActivate(perchS.base, sharedW);
                wc::PerchOnEnter(perchS, pend.perch, perchW);
                break;
            case State::Grasp: {
                const wc::GraspRequest& q = pend.grasp;
                // HeroStateWallGraspLocal OnEnter 0x1340f70: the request's normal, flags and bytes, the camera shake
                // cm vf+0xc0(HeroCameraConfig +0x1b8 ShakeWebRushLandWall, "Wall Grasp Impact", 1, 1), the wall
                // hunter's wanted direction 0xf640c0(-normal), TM +0x9c = max(0.2, .data 0x99e7ab4 = 0.4) (0x113a470).
                graspD = {q.normal, q.flags, q.b45, q.b46};
                f->shakes->spawn(0xa37eda1d1357005d, true, true);  // camerashake_webrush_land_wallcrawl.config
                hunter.setWanted(-q.normal);
                tmSet<float>(tm(), 0x9c, 0.4f);
                // HeroStateWallGrasp OnEnter 0x133fb70: the request, HeroMacroState 0x20000, clip 0x2eb2f752 with
                // the clip variable 0.5, mover +0x77c 0xa0 (0x119e1c0) and facing rates, the actor's forward and the
                // approach speed.
                graspS = {};
                graspS.entity = kRowsI;
                graspS.localPoint = graspS.point = q.point;
                graspS.localNormal = graspS.normal = q.normal;
                graspS.useNormal = q.b44;
                graspS.keepClip = q.b45;
                macro |= 0x20000;
                graph.Request(0x2eb2f752, -1.0f);
                graph.SetVar(kClipVar, 0.5f);
                mv().flags2 |= 0xa0;
                mv().facingRates = {-8.0f, -15.0f, 12.566371f};
                graspS.fwd = graspS.localFwd = row(hm.actor, 2);
                graspS.speed = wc::GraspSpeed(moverVelocity(false));
                graspTests.clear();
                break;
            }
            case State::None: unreachable("entering no state");
        }
    }

    // WallCornerHunter phases 0 and 1, the mover job, hunter phase 2 and its batches.
    void moverPhase() {
        corner.begin(cornerFrame(hm.actor), pw);
        moverJob();
        corner.issue(pw);
    }

    // Driver batch A, the message into the shared state, shared batch A, moverPhase(), driver batch B, shared batch
    // B, hunter phase 3.
    void batches() {
        h->animAdvance();
        switch (st) {
            case State::Enter:
                wc::LocalFrame(enterD, enterS, enterW);
                wc::SharedMotion(enterS, enterW);
                moverPhase();
                wc::LocalFrameB(enterS, enterW);
                wc::SharedRefresh(enterS, enterW);
                break;
            case State::Idle:
                wc::BaseMotion(idleD.b, moveW);
                wc::IdleSharedPending(idleS, sharedW);
                wc::IdleSharedMotion(idleS, f->dt, sharedW);
                moverPhase();
                wc::IdleFrame(idleD, hm.actor, moveW);
                if (!inbox.empty()) wc::IdleSharedMessage(idleS, sharedW);
                inbox.clear();
                wc::SharedRefresh(idleS.b, sharedW);
                break;
            case State::Move:
                wc::Frame(moveD, f->dt, env(), moveW);
                wc::MoveSharedMessage(moveS, sharedW);
                inbox.clear();
                // The frame message's handler (assumed): MoverStandard_Move(disp, dir, 1, 0), as Idle's vf29.
                sharedW.MoverMove(moveD.disp, moveD.dir);
                moverPhase();
                wc::PhaseB(moveD.b, f->dt, hm.actor, moveW);
                wc::MoveSharedBatch(moveS, sharedW);
                break;
            case State::ToJump:
                wc::ToJumpMotion(jumpS, jumpW);
                moverPhase();
                wc::ToJumpRefresh(jumpS, jumpW);
                break;
            case State::ToFall:
                wc::ToFallMotion(fallS, fallW);
                moverPhase();
                wc::ToFallRefresh(fallS, fallW);
                break;
            case State::ToStand:
                wc::ToStandMotion(standS, standW);
                moverPhase();
                wc::ToStandRefresh(standS, standW);
                break;
            case State::ToWallRun:
                wc::ToWallRunLocalFrame(towD, towW);
                wc::ToWallRunFrame(towS, towW);
                moverPhase();
                wc::ToWallRunLocalFrameB(towD, towW);
                wc::ToWallRunFrameB(towS, towW);
                break;
            case State::FromWallRun:  // ClassInfo 0xb25c9a0: no driver batch A, batch B 0x1407910 = PhaseB
                wc::FromWallRunFrame(fromS, fromW);
                moverPhase();
                wc::PhaseB(fromD, f->dt, hm.actor, moveW);
                wc::FromWallRunFrameB(fromS, fromW);
                break;
            case State::Corner:  // ClassInfo 0xb25a2d0: batch B 0x13dfd10 = PhaseB
                wc::CornerLocalFrame(cornerD, cornerS, cornerW);
                wc::CornerFrame(cornerS, f->dt, cornerW);
                moverPhase();
                wc::PhaseB(cornerD.b, f->dt, hm.actor, moveW);
                wc::CornerFrameB(cornerS, cornerW);
                break;
            case State::Perch:  // driver batches 0x13f27d0 / 0x13f28c0, shared 0x13efd50 / 0x13efe30
                wc::PerchLocalFrame(perchD, f->dt, perchW);
                wc::PerchSharedMessage(perchW);
                inbox.clear();
                wc::PerchFrame(perchS, perchW);
                moverPhase();
                wc::PerchLocalFrameB(perchD, perchW);
                wc::PerchFrameB(perchS, perchW);
                break;
            case State::Grasp:  // batch 0x1340c30 from 0x13400d0 (dt times the processor's time scale, 1)
                wc::GraspBatch(graspS, hm.actor, f->dt, graspW);
                moverPhase();
                break;
            case State::None: unreachable("a frame without a crawl state");
        }
        corner.end(pw);
        wc::SurfaceProbeFrame(probe, f->dt, probeW);
        ik.pass(hm.actor, moverVelocity(true), mv().pubSurfaceNormal, f->now, f->dt);
    }

    bool airEntry(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (st != State::None) unreachable("the air entry while crawling");
        hm.actor = fr.hero;
        begin(fr, host);
        if (!wc::AirEntry(entryInput(), fr.moverVel, entry)) return false;
        if (pend.to != State::Enter) unreachable("an air entry without the enter request");
        return true;
    }

    bool groundEngage(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (st != State::None) unreachable("the ground engage while crawling");
        hm.actor = fr.hero;
        begin(fr, host);
        return wc::GroundEngage(entryInput(), entry);
    }

    void enterRequested(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (pend.to != State::Enter && pend.to != State::Grasp) unreachable("a crawl entry without a request");
        const Pending q = pend;
        hm.actor = fr.hero;
        begin(fr, host);
        pend = q;
        enter();
        batches();
    }

    bool airGrasp(const WallCrawlFrame& fr, WallCrawlHost& host, float a, bool p3, float p4, uint8_t p5) {
        if (st != State::None) unreachable("the wall grasp while crawling");
        hm.actor = fr.hero;
        begin(fr, host);
        const auto& m = tm();
        const msm2::mover::MoverStandard& v = mv();
        // The hero mover's body contact of the last job. STAND-IN: vehicles are not grasped.
        const wc::GraspContact k{v.f1a8 != 0 && v.contactEntity == 0, v.contactEntity, v.contact160, v.contact16c,
                                 v.contactFlags, v.move, v.moveTime};
        // [cache+0x1c0] is null on every recorded frame (perch-issue-1).
        const wc::GraspInput in{uint32_t(m.f7c0), m.f7d4, tmGet<Vec3>(m, 0x760), m.f802, tmGet<float>(m, 0x714),
                                false, k};
        if (!wc::TransitionWallGrasp(in, a, p3, p4, p5, graspTrans)) return false;
        return true;
    }

    bool swingGrasp(const WallCrawlFrame& fr, WallCrawlHost& host, const Vec3& vel, const Vec3& normal) {
        if (st != State::None) unreachable("the wall grasp while crawling");
        hm.actor = fr.hero;
        begin(fr, host);
        const msm2::state::TransitionManager& m = tm();
        const msm2::mover::MoverStandard& v = mv();
        // As airGrasp's contact (STAND-IN: vehicles are not grasped); [cache+0x1c0] null.
        const wc::GraspContact k{v.f1a8 != 0 && v.contactEntity == 0, v.contactEntity, v.contact160, v.contact16c,
                                 v.contactFlags, v.move, v.moveTime};
        const wc::GraspInput in{uint32_t(m.f7c0), m.f7d4, tmGet<Vec3>(m, 0x760), m.f802, tmGet<float>(m, 0x714),
                                false, k};
        return wc::TransitionSwingWallGrasp(in, vel, normal, graspTrans);
    }

    bool dodgeGrasp(const WallCrawlFrame& fr, WallCrawlHost& host, float maxAngle) {
        if (st != State::None) unreachable("the wall grasp while crawling");
        hm.actor = fr.hero;
        begin(fr, host);
        const msm2::state::TransitionManager& m = tm();
        const msm2::mover::MoverStandard& v = mv();
        // As airGrasp's contact (STAND-IN: vehicles are not grasped); [cache+0x1c0] null.
        const wc::GraspContact k{v.f1a8 != 0 && v.contactEntity == 0, v.contactEntity, v.contact160, v.contact16c,
                                 v.contactFlags, v.move, v.moveTime};
        const wc::GraspInput in{uint32_t(m.f7c0), m.f7d4, tmGet<Vec3>(m, 0x760), m.f802, tmGet<float>(m, 0x714),
                                false, k};
        return wc::TransitionDodgeWallGrasp(in, maxAngle, graspTrans);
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
        hm.actor = fr.hero;
        begin(fr, host);
        pend = p;
        enter();
        batches();
    }

    bool frame(const WallCrawlFrame& fr, WallCrawlHost& host) {
        if (st == State::None) unreachable("a crawl frame without a crawl state");
        begin(fr, host);
        // WallCrawlPerchClearanceChecker UpdateFirst (assumed before the state machine), and the perch's
        // HeroPreUpdateEvent handler 0x13f0f30.
        if (hm.crawling) wc::ClearanceUpdate(checker, clearanceW);
        if (st == State::Perch) wc::PerchPreUpdate(perchS, perchW);
        if (check()) {
            if (pend.to == State::None && !pend.host) unreachable("a transition without a request");
            leave();
            if (pend.host) {
                st = State::None;
                return false;
            }
            enter();
        }
        batches();
        return true;
    }
};

bool HostWallCrawl::hitRelease(const WallCrawlFrame& f, WallCrawlHost& h) {
    Impl& m = *m_;
    if (m.st == State::None) unreachable("a hit release without a crawl state");
    m.begin(f, h);
    return wc::TransitionToFall(m.transInput(), true, false, false, m.trans);
}
void HostWallCrawl::hitReleaseEnter(const WallCrawlFrame& f, WallCrawlHost& h) {
    Impl& m = *m_;
    if (m.pend.to != State::ToFall) unreachable("a hit release entry without its ToFall request");
    m.f = &f;  // hitRelease's frame is gone: rebind without begin(), which drops the request
    m.h = &h;
    m.leave();
    m.enter();
    m.batches();
}
void HostWallCrawl::leave(const WallCrawlFrame& f, WallCrawlHost& h) {
    Impl& m = *m_;
    if (m.st == State::None) unreachable("a hit reaction's crawl exit without a crawl state");
    m.begin(f, h);
    m.pend.host = true;
    m.leave();
    m.st = State::None;
}

HostWallCrawl::HostWallCrawl(const std::string& tuningPath, World& world, SwingAnim& anim, HostWallHunter& hunter,
                             WallProbeWorld& probeWorld, HostMover& mover, const msm2::mover::History& history,
                             uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(tuningPath, world, anim, hunter, probeWorld, mover, history, rng)) {
    m_->enterW.sw = &m_->sharedW;
}
HostWallCrawl::~HostWallCrawl() = default;

void HostWallCrawl::reset() {
    if (m_->hm.crawling) m_->hm.crawlEnd();
    m_->st = State::None;
    m_->cameraEvent = Core::CameraEvent::None;
    m_->inbox.clear();
    m_->outbox.clear();
    m_->corner.reset();
    m_->probe = newProbe();
    m_->macro = 0;
    m_->tracker.reset();
}
void HostWallCrawl::trackerFrame(HostTmInput& input, TmInputHost& host, float dt) {
    if (!m_->tracker) return;
    wc::CrawlTracker& t = *m_->tracker;
    const msm2::stick::Args a{true, 0.02f, 0.0f, nullptr, msm2::stick::kMoveX, msm2::stick::kMoveY, false, true, 0};
    input.stickWorld(a, &t.mag, &t.ang, host);
    wc::TrackerFrame(t, dt);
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
bool HostWallCrawl::groundEngage(const WallCrawlFrame& f, WallCrawlHost& h) { return m_->groundEngage(f, h); }
void HostWallCrawl::enterRequested(const WallCrawlFrame& f, WallCrawlHost& h) { m_->enterRequested(f, h); }
bool HostWallCrawl::airGrasp(const WallCrawlFrame& f, WallCrawlHost& h, float a, bool p3, float p4, uint8_t p5) {
    return m_->airGrasp(f, h, a, p3, p4, p5);
}
bool HostWallCrawl::swingGrasp(const WallCrawlFrame& f, WallCrawlHost& h, const Vec3& vel, const Vec3& normal) {
    return m_->swingGrasp(f, h, vel, normal);
}
bool HostWallCrawl::dodgeGrasp(const WallCrawlFrame& f, WallCrawlHost& h, float maxAngle) {
    return m_->dodgeGrasp(f, h, maxAngle);
}
bool HostWallCrawl::requestFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h, const Vec3& point, const Vec3& normal,
                                       uint32_t entity, const Vec3& dir) {
    return m_->requestFromWallRun(f, h, point, normal, entity, dir);
}
void HostWallCrawl::enterFromWallRun(const WallCrawlFrame& f, WallCrawlHost& h) { m_->enterFromWallRun(f, h); }
bool HostWallCrawl::frame(const WallCrawlFrame& f, WallCrawlHost& h) { return m_->frame(f, h); }

void HostWallCrawl::cameraCallback(const WallCrawlFrame& f) {
    Core& m = *m_;
    m.f = &f;
    switch (m.cameraEvent) {
        case Core::CameraEvent::None: return;
        // 0x1400480: the blender snapped, the camera point no higher than the hero plus the controller config's
        // height (+0x34), then the pivot on it.
        case Core::CameraEvent::ToFall: {
            msm2::camera::CameraTargetBlender_Snap(m.blender(), false);
            HostCamera& c = m.cam();
            Vec3& p = m.exitD.camPoint;
            p.y = msm2::fmin_sse(m.hm.actor.r[3].y + f.cameraWorld->config(c.controller().cfg).height, p.y);
            c.pivotPoint(p);
            return;
        }
        case Core::CameraEvent::ToJump: msm2::camera::CameraTargetBlender_Snap(m.blender(), false); return;
        case Core::CameraEvent::Corner: {
            CornerCameraW w(m);
            wc::CornerCamera(m.cornerD, m.cornerS, w);
            return;
        }
        case Core::CameraEvent::Perch: wc::PerchCamera(m.perchD, static_cast<HostWallCrawl::Impl&>(m).perchW); return;
    }
}
bool HostWallCrawl::active() const { return m_->st != State::None; }
uint32_t HostWallCrawl::ikMask() const { return m_->ik.mask; }
const HostWallCrawl::IkChain& HostWallCrawl::ikChain(int chain) const { return m_->ik.chains.at(chain); }
const Mat4& HostWallCrawl::ikBody() const { return m_->ik.bodyMatrix; }
const msm2::wallcrawl::IkTargets* HostWallCrawl::ikTargets() const {
    return m_->ik.targets ? &*m_->ik.targets : nullptr;
}
HostWallCrawl::State HostWallCrawl::state() const { return m_->st; }
const Mat4& HostWallCrawl::pose() const { return m_->hm.actor; }
uint32_t HostWallCrawl::macro() const { return m_->macro; }
const msm2::wallcrawl::MoveLocal& HostWallCrawl::move() const { return m_->moveD; }

}  // namespace msm2host
