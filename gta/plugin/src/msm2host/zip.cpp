#include "actor_events.h"
#include "coll_answer.h"
#include "zip.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <vector>

#include "answers.h"
#include "ledgeworld.h"
#include "msm2/animgraph.h"
#include "msm2/dodge_to_wall.h"
#include "msm2/zip.h"
#include "msm2/zip_crest.h"
#include "msm2/zip_manager.h"
#include "msm2/zip_probes.h"
#include "msm2/zip_td.h"
#include "perks.h"
#include "ported.h"
#include "swing_anim_graph.h"

namespace msm2host {

namespace z = msm2::zip;
namespace st = msm2::state;

// ---- tuning snapshot (tools/zip_tuning.py) -----------------------------------------------------------------

struct ZipTuning {
    z::WebZipSetupConfig air, ground;
    z::HeroSlingData sling;
    std::vector<z::HeroSlingFallData> fall;
    alignas(16) uint8_t slingshot[0x200];
    alignas(16) uint8_t drv[0x318];
    alignas(16) uint8_t proc[0x1c0];
    uint32_t m744;
    uint32_t tdType;
    uint32_t cfg9d8, cfg9dc;  // context config words 0x107df10 +0x9d8/+0x9dc
};

namespace {

std::unique_ptr<ZipTuning> loadZipTuning(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    size_t o = 0;
    auto take = [&](void* dst, size_t n) {
        if (o + n > b.size()) throw std::runtime_error("short zip tuning file " + path);
        std::memcpy(dst, b.data() + o, n);
        o += n;
    };
    char magic[8];
    take(magic, 8);
    if (std::memcmp(magic, "TSZIP004", 8) != 0) throw std::runtime_error("bad zip tuning magic " + path);
    auto t = std::make_unique<ZipTuning>();
    take(&t->air, sizeof t->air);
    take(&t->ground, sizeof t->ground);
    take(&t->sling, sizeof t->sling);
    uint32_t n;
    take(&n, 4);
    if (n != t->sling.FallDataReZipCount) throw std::runtime_error("re-zip fall data count differs " + path);
    t->fall.resize(n);
    take(t->fall.data(), n * sizeof(z::HeroSlingFallData));
    t->sling.FallDataReZip = t->fall.data();
    take(t->slingshot, sizeof t->slingshot);
    take(t->drv, sizeof t->drv);
    take(t->proc, sizeof t->proc);
    take(&t->m744, 4);
    take(&t->tdType, 4);
    take(&t->cfg9d8, 4);
    take(&t->cfg9dc, 4);
    if (o != b.size()) throw std::runtime_error("trailing bytes in zip tuning file " + path);
    return t;
}

Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

// Collision queries resolved at issue time. Handles are >= 0x10000, so the game's 0xffff (none) and the stale
// handles of the snapshot images read as no hit; a result is consumed by reading it.
class Queries {
public:
    World* world = nullptr;

    uint32_t issue(const Vec3& from, const Vec3& to, float radius, bool sweep) {
        coll::Hit h{};
        // The fan and target requests of 0x11512e0: preset 3.
        const uint16_t mask = coll::presetMask(3);
        const bool any = sweep ? coll::sweep(*world, from, to, radius, mask, h) : coll::ray(*world, from, to, mask, h);
        const uint32_t slot = next_++ & (kSlots - 1);
        if (slot == 0) gen_ = gen_ == 0xffff ? 0x40 : gen_ + 1;
        Slot& s = slots_[slot];
        s.handle = gen_ << 10 | slot;
        s.any = any;
        s.hit = {};
        if (any) std::memcpy(&s.hit, &h, sizeof s.hit);
        return s.handle;
    }
    const z::HitRecord* result(uint32_t& handle) {
        Slot& s = slots_[handle & (kSlots - 1)];
        const bool mine = s.handle == handle;
        handle = 0xffff;
        if (!mine) return nullptr;
        s.handle = 0;
        return s.any ? &s.hit : nullptr;
    }

private:
    static constexpr uint32_t kSlots = 1024;
    struct Slot {
        uint32_t handle = 0;
        bool any = false;
        z::HitRecord hit{};
    };
    uint32_t next_ = 0, gen_ = 0x40;
    Slot slots_[kSlots];
};

// The dodge-to-wall probes' queries (dodge_to_wall.h) resolved at issue time over World, read once: coll_answer.h's
// records (no entity or actor on GTA's map and props).
class DodgeWallQueries final : public st::DodgeWallEnv {
public:
    World* world = nullptr;

    const st::DodgeWallHit* Result(uint32_t* handle) override {
        const uint32_t h = *handle;
        *handle = 0;
        if (h <= first_ || h > first_ + hits_.size()) return nullptr;
        Slot& s = hits_[h - first_ - 1];
        if (!s.any || s.read) return nullptr;
        s.read = true;
        return &s.hit;
    }
    // The fan sweeps (type 1, 0x114a9b0) run on 0x1151b60's preset-3 request, the verification probes (type 2,
    // 0x114add0) on 0x11520c0's preset-1 request.
    uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint8_t type) override {
        return issue(from, to, radius, mask(type));
    }
    uint32_t Ray(const Vec3& from, const Vec3& to, uint8_t type) override { return issue(from, to, 0.0f, mask(type)); }
    uint64_t HitActor(const st::DodgeWallHit&) override { return 0; }
    bool ActorHasC225640(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    int32_t ActorBe27550Type(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    bool ActorHasAe918a0(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    bool Ae918a0B0e430(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    bool Ae918a0B0e410(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    uint32_t ActorId(uint64_t) override { throw std::logic_error("dodge wall: hit actor on the host"); }
    // A result lives through the frame after its issue (MSM2 reads every probe there or sooner).
    void frame() {
        const size_t drop = keep_;
        hits_.erase(hits_.begin(), hits_.begin() + long(drop));
        first_ += uint32_t(drop);
        keep_ = hits_.size();
    }

private:
    struct Slot {
        bool any, read;
        st::DodgeWallHit hit;
    };
    static uint16_t mask(uint8_t type) {
        if (type == 1) return coll::presetMask(3);
        if (type == 2) return coll::presetMask(1);
        throw std::logic_error("dodge wall: query type " + std::to_string(type));
    }
    uint32_t issue(const Vec3& from, const Vec3& to, float radius, uint16_t mask) {
        coll::Hit h{};
        const bool any = radius > 0.0f ? coll::sweep(*world, from, to, radius, mask, h) : coll::ray(*world, from, to, mask, h);
        Slot s{any, false, {}};
        if (any) std::memcpy(&s.hit, &h, sizeof s.hit);
        hits_.push_back(s);
        return first_ + uint32_t(hits_.size());
    }
    std::vector<Slot> hits_;
    uint32_t first_ = 0;  // the handle before hits_[0]
    size_t keep_ = 0;     // hits_ issued before the current frame
};

[[noreturn]] void noCustomLaunch() { throw std::logic_error("HostZip perch sweeps: LS has no CustomPointLaunch"); }

// The perch sweeps 0x1149db0 resolved at issue time over World, read back by 0x1148210 until the next issue.
// Handles gen << 16 | slot (never 0 or 0xffff), result token slot + 1. Hits carry no entity (id 0 matches no
// record) and kind 0.
class PerchLines final : public msm2::launch::IssueQueries, public msm2::launch::SweepQueries {
public:
    World* world = nullptr;

    void next() {
        lines_.clear();
        gen_ = gen_ == 0xffff ? 1 : gen_ + 1;
    }

    uint64_t Entity(uint32_t id) override { return id; }
    uint64_t Component(uint64_t, uint32_t) override { return 0; }
    uint64_t CustomLaunchIgnore(uint64_t) override { noCustomLaunch(); }
    bool CustomLaunchActive(uint64_t) override { noCustomLaunch(); }
    uint64_t CustomLaunchEntity(uint64_t) override { noCustomLaunch(); }
    const msm2::launch::LaunchShape* Shape(uint64_t) override { noCustomLaunch(); }
    void Ignore(uint64_t) override { noCustomLaunch(); }
    void Unignore(uint64_t) override { noCustomLaunch(); }
    uint32_t Sweep(const Vec3& a, const Vec3& b, float radius) override {
        coll::Hit h{};
        const bool hit = coll::sweep(*world, a, b, radius, coll::presetMask(3), h);
        return issue(hit, h);
    }
    uint32_t Ray(const Vec3& a, const Vec3& b) override {
        coll::Hit h{};
        const bool hit = coll::ray(*world, a, b, coll::presetMask(3), h);
        return issue(hit, h);
    }

    bool Ready(uint32_t h) override { return line(h) != nullptr; }
    uint64_t Result(uint32_t h) override {
        const Line* l = line(h);
        return l && l->hit ? (h & 0xffff) + 1 : 0;
    }
    uint32_t HitKind(uint64_t) override { return 0; }
    const msm2::launch::CollHitInfo* Hit(uint64_t) override { return &noEntity_; }
    Vec3 HitPos(uint64_t res) override { return lines_[res - 1].pos; }

private:
    struct Line {
        bool hit;
        Vec3 pos;
    };
    uint32_t issue(bool hit, const coll::Hit& h) {
        lines_.push_back({hit, h.pos});
        return gen_ << 16 | uint32_t(lines_.size() - 1);
    }
    const Line* line(uint32_t h) const {
        const uint32_t slot = h & 0xffff;
        if (h >> 16 != gen_ || slot >= lines_.size()) return nullptr;
        return &lines_[slot];
    }
    std::vector<Line> lines_;
    uint32_t gen_ = 1;
    msm2::launch::CollHitInfo noEntity_{};
};

void putEnter(const uint8_t* td, const ZipFrame& f) {
    answers::ZipEnter a;
    std::memcpy(a.td, td, sizeof a.td);
    a.hero = f.hero;
    a.moverVel = f.moverVel;
    answers::put(answers::Kind::ZipEnter, &a, sizeof a);
}

// The host's zip targets carry no point component 0xb261850, so +0x100 is the event's RopeConfig.
z::ZipLineEvent lineEvent(const msm2::animgraph::Graph& g) {
    z::ZipLineEvent e{};
    const msm2::animgraph::Instance* in = g.Current(0);
    if (!in) return e;
    if (const auto s = g.FirstEvent(*in, 0xc2b52c3b)) {
        e.start = true;
        e.time = s->time;
        e.rope = WebLineRopeOf(*s->ev);
        e.hands = WebLineHandOf(*s->ev);
    } else {
        e.stop = g.FirstEvent(*in, 0x430d2232).has_value();
    }
    return e;
}

}  // namespace

// ---- ZipLedgeWorld ---------------------------------------------------------------------------------------------

ZipLedgeWorld::ZipLedgeWorld(tslp::LedgeWorld& paths, const msm2::launch::LedgePathComponent* comps)
    : paths_(paths), comps_(comps) {
    const uint32_t n = paths.view().header->path_count;
    if (n >= 0x100000) throw std::runtime_error("more LedgePaths than a perch record id holds");
    ents_.resize(n);
    for (uint32_t i = 0; i < n; i++) ents_[i] = {&paths.xform(i), 0, {}, i + 1};
}

const z::PerchEntity* ZipLedgeWorld::Standing() { return nullptr; }

const z::PerchEntity* ZipLedgeWorld::Entity(uint64_t h, const msm2::launch::LedgePathComponent** comp) {
    if (h == 0 || h > ents_.size()) return nullptr;
    *comp = &comps_[h - 1];
    return &ents_[h - 1];
}

const msm2::ledge::CurveXform* ZipLedgeWorld::resolve(uint64_t h, Vec3* joint) { return paths_.resolve(h, joint); }

uint64_t ZipLedgeWorld::Handle(const z::PerchEntity& e) { return e.serial; }

uint64_t ZipLedgeWorld::PathHandle(const msm2::ledge::CurveXform& x) { return x.entity; }

const msm2::ledge::CurveXform* ZipLedgeWorld::Path(uint64_t h, const msm2::launch::LedgePathComponent** comp) {
    if (h == 0 || h > ents_.size() || uint8_t(ents_[h - 1].xform->f5c >> 24) != 4) return nullptr;
    *comp = &comps_[h - 1];
    return ents_[h - 1].xform;
}

// ---- HostZip ---------------------------------------------------------------------------------------------------

struct HostZip::Impl final : z::FanWorld,
                             z::FanQueries,
                             z::ZipTDWorld,
                             z::EffectsWorld,
                             z::ProbeWorld,
                             z::SlingCheckWorld,
                             z::ExitWorld,
                             z::CrestWorld,
                             z::StateClass {
    std::unique_ptr<ZipTuning> tun;
    Queries q;
    z::TargetingCtx ctx{};
    z::ZipEntry entry{};
    z::TargetingFlags fl{};
    alignas(16) z::PerchPool pool;
    z::PerchPick pick{};
    z::NearLedges near{};
    z::LedgeSlot slots[2]{};
    z::PerchPick nearPick{};
    PerchLines perchLines;
    // Targeting block +0x14d10 with its config +0x14ec0 and flag +0x1503e; the frame counts frameStart() calls (the
    // evaluation's once-per-frame stamp, .data 0xc10e708 in MSM2).
    st::DodgeWallBlock dodgeWall{};
    st::DodgeWallBlock dodgeButton{};  // block +0x14b60, armed by the dodge button
    st::DodgeWallConfig dodgeWallCfg{};
    bool dodgeWallArmed = false;
    uint32_t frame = 0;
    DodgeWallQueries dodgeWallQ;
    z::WebZipManager mgr{};
    ZipCameraHost* cam;
    SwingAnim* anim;
    HostStickLock stickLock;
    bool exitTweak = false;  // vf21 reached its SwingCam Z override (ZipCamera::exit does it with the mode clear)
    uint32_t* rng;  // the host's engine RNG state (.data 0xc149df8)
    Vec3 rates{};       // FacingRates of the last entry
    msm2::tracker::Tracker* trk;
    msm2::tracker::TrackerHost* trackerHost;
    const msm2::tracker::MomentumConfig* momentum;
    z::WebZipProc p{};
    msm2::webline::AimState aim;
    z::AutoLaunchSlingDrv sd{};
    z::WebZipDrv& d = sd.z;
    bool sling = false;  // the zip is HeroStateAutoLaunchSling
    struct Request {
        uint8_t data[0xb4]{};
        bool sling = false;
    };
    std::optional<Request> requested;
    double enter = 0;
    const ZipFrame* f = nullptr;
    ZipHost* host = nullptr;
    ZipPoints* points = nullptr;
    CrestHost* crest = nullptr;

    void reset() {
        ctx = {};
        for (auto& row : ctx.fan)
            for (auto& h : row) h = 0xffff;
        ctx.probe_ray = ctx.probe_sweep = 0xffff;
        ctx.skip_time = -1.0f;  // 0x1140280
        entry = {};
        fl = {};
        std::memset(&pool, 0, sizeof pool);
        pick = {};
        near = {};
        std::memset(slots, 0, sizeof slots);
        nearPick = {};
        perchLines.next();
        mgr = {};
        mgr.reset = mgr.reset_b = -1.0f;
        mgr.b60 = 1;
        std::memcpy(&d, tun->drv, sizeof d);
        std::memcpy(&p, tun->proc, sizeof p);
        aim = {};
        stickLock = {};
        requested.reset();
        dodgeWall = {};
        dodgeButton = {};
        dodgeWallCfg = {};
        dodgeWallArmed = false;
    }

    // ---- FanWorld (0x114c900)
    uint32_t Ray(const Vec3& from, const Vec3& to) override { return q.issue(from, to, 0, false); }
    uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override { return q.issue(from, to, radius, true); }
    // 0x146c570, the registered zip points (list .data 0xb262fa0).
    bool ConeTarget(const Vec3& o, const Vec3& dir, float len, float deg, Vec3& out) override {
        return points->cone(o, dir, len, deg, out);
    }
    bool HasZipComponent() override { return false; }
    bool Perch(z::PerchTarget&) override { return false; }  // no entity carries the zip point component 0xb2188d0

    // ---- FanQueries (0x114e8b0)
    const z::HitRecord* Result(int i) override {
        uint32_t& h = i < 36 ? ctx.fan[i / 6][i % 6] : i == 36 ? ctx.probe_ray : ctx.probe_sweep;
        return q.result(h);
    }
    // 0x2bf17e0: hits carry no entity, so the td attach points are world points (handle 0).
    uint32_t HitId(const z::HitRecord&) override { return 0; }
    // The hand draws: 0x307ec20 on the host's generator. MSM2's global generator (.data 0xc149df8) is drawn by every
    // game system between two zips, so its state at a zip is not computable from an earlier one.
    uint32_t SideRandom() override { return z::Rand(rng); }
    uint32_t PairRandom() override { return z::Rand(rng); }

    // ---- ZipTDWorld (0x111b670)
    // 0x1148ac0: the fallback builder, then the zip-point list (empty: no zip points on the host) or the entry.
    const z::ZipEntry* Target() override {
        z::FallbackTarget(ctx, entry, fl, *this);
        return entry.valid ? &entry : nullptr;
    }
    bool ZipPointEntity(const uint32_t[2]) override { return false; }
    // Reached only from the perch record of vf129 (ZipPointEntity is false for the fallback entry).
    bool ZipPointFrame(const uint32_t h[2], float t, Mat4& m, Vec3& local) override {
        return crest->PerchZipPoint(h, t, m, local);
    }
    uint64_t AttachHandle(uint32_t id) override {
        if (id) throw std::runtime_error("attach entity id on the host");
        return 0;
    }
    msm2::abilities::EntityTransform AttachEntity(uint32_t) override {
        throw std::runtime_error("attach entity transform on the host");
    }
    // Only the two-sided hand pick draws here.
    uint32_t Random() override { return z::Rand(rng); }

    // ---- EffectsWorld (0x1394c10) over the ZipCameraHost.
    void CameraForcedMode() override { cam->entry(); }
    void CameraHold() override { throw std::runtime_error("web zip +0x304 camera call 0x105f970 is not hosted"); }
    uint32_t CameraModeD4() override { return f->camD4; }
    uint32_t CameraMode() override { return f->camMode; }
    void CameraZipMode() override { cam->zipMode(); }
    uint32_t EntityModifier(const z::WebZipDrv&) override {
        throw std::runtime_error("web zip entity camera modifier (+0x309) on the host");
    }
    bool CameraActive() override { return cam->active(); }
    Reaim CameraReaim(const z::WebZipDrv& d) override { return cam->reaim(d.dir, d.f2fc || d.f2fd, d.f305); }

    // ---- ProbeWorld (0x1396a30)
    const z::HitRecord* Result(uint32_t& handle) override { return q.result(handle); }
    Mat4 CameraMatrix() override { return f->camera; }
    // 0x1007ee0: no height-limit volumes on the host.
    bool VolumeHeight(const Vec3&, float&) override { return false; }

    // ---- CheckWorld (0x1394750)
    bool TransitionSwim() override { return host->swim(0x7855324c, false, nullptr); }
    bool EntityExit() override { throw std::runtime_error("web zip entity exit (+0x2fc) on the host"); }
    uint32_t ForceReturnTypeId() override { throw std::runtime_error("HeroStateForceReturnWebDodge is not hosted"); }
    bool RequestForceReturn(const uint8_t (&)[0x33]) override {
        throw std::runtime_error("HeroStateForceReturnWebDodge is not hosted");
    }
    z::ExitResult ExitVelocity(const z::ExitParams& e) override {
        const uint32_t g = z::SetupConfigGetter(0, false, false, e.ground_cfg != 0);
        const z::WebZipSetupConfig& c = g == 0x107d390 ? tun->ground : tun->air;
        Vec3 hv = f->moverVel;
        hv.y = hv.y - hv.y;
        return z::ExitVelocity(c, e, *e.dir, pos(f->hero), hv);
    }
    // 0x1396590 with w 1; the boosted setup with TraversalChargeBoostPerk (0xb6b8510).
    z::ExitResult LaunchVelocity(const z::ExitParams& e) override {
        z::SlingshotData zero, full;
        std::memcpy(&zero, tun->slingshot + 0x40, sizeof zero);
        std::memcpy(&full, tun->slingshot + (Perks().has(Perk::TraversalChargeBoost) ? 0x90 : 0x68), sizeof full);
        return z::LaunchVelocity(zero, full, 1.0f, *e.dir);
    }
    uint32_t TrackerJumpState() override { return (uint32_t)msm2::tracker::JumpState(*trk); }
    void TrackerF329f0() override { msm2::tracker::SetFallMode(*trk, *trackerHost, 0, 0, false); }
    void MomentumReward(const Vec3& vin, Vec3& vel) override {
        msm2::tracker::MomentumReward(*trk, *trackerHost, *momentum, vin, vel);
    }
    void SetZipLockout(float lockout) override { z::ManagerSetLockout(mgr, lockout, true); }
    void ZipLockoutF1162120() override { z::ManagerReZip4(mgr); }
    bool SwingJump(const Vec3& vel, const st::SwingJumpData& td, uint32_t flags) override {
        const answers::ZipExit a{vel, td, flags};
        answers::put(answers::Kind::ZipExit, &a, sizeof a);
        return host->SwingJump(vel, td, flags);
    }
    void ReleaseBlend(float a, float b) override { msm2::tracker::SetReleaseBlend(*trk, *trackerHost, a, b); }

    // ---- ExitWorld (0x1394af0, 0x1380400). vf21's forced mode clear and Z override go to the ZipCameraHost as one
    // exit(tweak) after the exit. STAND-IN: no base state flags (+0x138) on the host; the sling's SwingCam 0xf73920
    // and the exit event 0x2a3eea0 not hosted. The host turns on neither cache component.
    void BaseExit() override {}
    bool CameraPresent() override { return true; }
    void ClearForcedMode() override { exitTweak = false; }
    void ReleaseTarget() override { throw std::logic_error("web zip camera target release (+0x309) on the host"); }
    bool HtmF7ffBit2() override { return f->htm389b0; }
    uint32_t FollowMode() override { return cam->followMode(); }
    void SwingCamZOverride() override { exitTweak = true; }
    void ExitShake() override { cam->shake(0x8b5c2011e9ed6036); }  // CameraConfig.ShakeWebZipTrigger
    bool Component88Off() override { throw std::logic_error("web zip +0x311 component on the host"); }
    bool Component1b0Off() override { throw std::logic_error("web zip +0x30c component on the host"); }
    void ExitEvent() override { sendActorEvent(0x568f249b); }
    void StickClamp(const Vec3& dir) override {
        float mag, angle;
        host->StickLockPolar(&mag, &angle);
        stickLock.set(dir, 1.0f, mag, angle, false);
    }
    void SwingCamExit() override {}

    // ---- SlingCheckWorld (0x1380170)
    uint64_t TargetEntityHandle(uint64_t h) override { return crest->EntityHandle(h); }
    HostZip::Crest taken = HostZip::Crest::None;  // the transition of the last vf129 call
    bool RequestLedgeCrest(const uint8_t (&td)[0x54]) override {
        const bool ok = crest->LedgeCrest(td);
        if (ok) taken = HostZip::Crest::LedgeCrest;
        return ok;
    }

    // ---- CrestWorld (0x111d9d0)
    bool SwingHeld() override { return crest->SwingHeld(); }
    const uint8_t* PerchTarget() override { return crest->PerchTarget(); }
    bool PointLaunch() override {
        const bool ok = crest->PointLaunch();
        if (ok) taken = HostZip::Crest::PointLaunch;
        return ok;
    }
    bool RequestSling(const uint8_t (&td)[0xb4]) override;
    z::ZipTDInputs inputs(uint32_t flags, const ZipFrame& zf) const;
    void enterSlingTD(const uint8_t (&td)[0xb4]);

    // ---- StateClass (0x1162000)
    uint32_t base = 0;
    bool IsA(uint32_t b) override {
        if (b == z::kCiHeroStateJump) return base == z::kCiHeroStateJump;
        if (b == z::kCiHeroStateWebZip) return rva == z::kCiHeroStateWebZip || rva == z::kCiHeroStateAutoLaunchSling;
        throw std::runtime_error("IsA base not modelled");
    }

    z::ContextInputs contextInputs(const ZipFrame& fr) const {
        // Not in the hosted states (0 on every port-zip-13 frame): the camera +0x68 flag and the mover plane (macro
        // 0x4000, wall crawl).
        z::ContextInputs in{};
        in.macro = fr.macro;
        in.mover_716 = fr.moverMode;
        in.htm = true;
        in.htm_387d0 = fr.htm387d0;
        in.htm_389b0 = fr.htm389b0;
        in.htm_38620 = fr.htm38620;
        in.rt_down = fr.rtDown;
        in.lt_down = fr.ltDown;
        in.tracker_76f = fr.tracker76f;
        in.aim_assist = fr.aimAssist;
        in.cam_68 = fr.slingshotAim;
        std::memcpy(in.tracker_104, fr.trackerWall, sizeof in.tracker_104);
        in.mover_plane = fr.moverPlane;
        in.comp_b24b850 = fr.swingState;
        in.comp_b247140 = fr.jumpState;
        in.comp_b242f10 = fr.airTrickState;
        in.tracker_state = (uint32_t)msm2::tracker::JumpState(*trk);
        in.swing_attach = fr.swingAttach;
        in.swing_floor = fr.swingFloor;
        in.swing_tan = fr.swingTan;
        in.jump_gravity = fr.jumpGravity;
        in.jump_gravity_target = fr.jumpGravityTarget;
        return in;
    }
};

void HostStickLock::set(const Vec3& dir, float weight, float mag, float angle, bool remove) {
    if (!lock_) lock_ = z::StickLock{};
    z::StickLockSet(*lock_, dir, weight, mag, angle);
    if (remove && removal_ == Removal::None) removal_ = Removal::Scheduled;
}

void HostStickLock::update(float dt, float mag, float angle) {
    if (removal_ == Removal::Scheduled) removal_ = Removal::Due;
    if (lock_ && !z::StickLockUpdate(*lock_, dt, mag, angle)) lock_.reset(), removal_ = Removal::None;
}

void HostStickLock::stateChanged() {
    if (removal_ == Removal::Due) lock_.reset(), removal_ = Removal::None;
}

HostZip::HostZip(const std::string& tuningPath, uint32_t (&rng)[4], msm2::tracker::Tracker& trk,
                 msm2::tracker::TrackerHost& trackerHost, const msm2::tracker::MomentumConfig& momentum,
                 ZipCameraHost& camera, SwingAnim& anim)
    : m_(std::make_unique<Impl>()) {
    m_->tun = loadZipTuning(tuningPath);
    m_->cam = &camera;
    m_->anim = &anim;
    m_->rng = rng;
    m_->trk = &trk;
    m_->trackerHost = &trackerHost;
    m_->momentum = &momentum;
    m_->reset();
}

HostZip::~HostZip() = default;

void HostZip::reset() { m_->reset(); }

HostStickLock& HostZip::stickLock() { return m_->stickLock; }

void HostZip::frameStart(float dt) {
    z::ManagerUpdate(m_->mgr, 1, 1.0f, dt);
    ++m_->frame;
}

void HostZip::dodgeWallArm(const st::DodgeWallConfig& c) {
    m_->dodgeWallCfg = c;
    m_->dodgeWallArmed = true;
}

void HostZip::dodgeWallClear() { m_->dodgeWallArmed = false; }

namespace {
st::DodgeWallHero dodgeWallHero(const z::TargetingCtx& c) {
    return {{c.hero.r[1].x, c.hero.r[1].y, c.hero.r[1].z}, {c.hero.r[3].x, c.hero.r[3].y, c.hero.r[3].z}, c.vel, c.speed};
}
}  // namespace

const st::DodgeWallBlock* HostZip::dodgeButtonTarget(World& w) {
    Impl& m = *m_;
    m.dodgeWallQ.world = &w;
    return st::DodgeWallTarget(m.dodgeButton, dodgeWallHero(m.ctx), m.frame, m.dodgeWallQ);
}

const st::DodgeWallBlock* HostZip::dodgeWallTarget(World& w) {
    Impl& m = *m_;
    m.dodgeWallQ.world = &w;
    return st::DodgeWallTarget(m.dodgeWall, dodgeWallHero(m.ctx), m.frame, m.dodgeWallQ);
}

void HostZip::lockout(float t, bool inc) { z::ManagerSetLockout(m_->mgr, t, inc); }

void HostZip::stateChanged(ZipState s) {
    Impl& m = *m_;
    m.stickLock.stateChanged();
    switch (s) {
        case ZipState::Jump: m.rva = z::kCiHeroStateJump, m.base = z::kCiHeroStateJump; break;
        case ZipState::TraversalDodge: m.rva = 0xb2547a0, m.base = z::kCiHeroStateJump; break;
        case ZipState::AirDodge: m.rva = 0xb2429f0, m.base = z::kCiHeroStateJump; break;
        case ZipState::JumpDodge: m.rva = 0xb2464b0, m.base = z::kCiHeroStateJump; break;
        case ZipState::JumpDodgeLand: m.rva = 0xb2465b0, m.base = 0; break;  // Idle-derived, no Jump
        case ZipState::Roll: m.rva = 0xb248220, m.base = 0; break;  // HeroStateRoll
        case ZipState::HitReact: m.rva = 0xb231600, m.base = 0; break;  // HeroStateHitReact
        case ZipState::ReactRecover: m.rva = 0xb231c00, m.base = 0; break;  // HeroStateReactRecover
        case ZipState::AirHitReact: m.rva = 0xb242c00, m.base = z::kCiHeroStateJump; break;  // HeroStateAirHitReact
        case ZipState::WallFlop: m.rva = 0xb24bc50, m.base = 0; break;  // HeroStateWallFlop
        case ZipState::Fall: m.rva = 0xb244ea0, m.base = z::kCiHeroStateJump; break;
        case ZipState::SwingJump: m.rva = 0xb2544a0, m.base = z::kCiHeroStateJump; break;
        case ZipState::Swing: m.rva = z::kCiHeroStateSwing, m.base = 0; break;
        case ZipState::WebZip: m.rva = z::kCiHeroStateWebZip, m.base = 0; break;
        case ZipState::Sling: m.rva = z::kCiHeroStateAutoLaunchSling, m.base = 0; break;
        case ZipState::Ground: m.rva = 0xb246af0, m.base = 0; break;  // HeroStateJumpLand
        case ZipState::Idle: m.rva = 0xb2503d0, m.base = 0; break;  // HeroStateIdle
        case ZipState::Run: m.rva = 0xb248790, m.base = 0; break;   // HeroStateRun
        case ZipState::JumpLandIdle: m.rva = 0xb250bc0, m.base = 0xb2503d0; break;  // Idle-derived landing
        case ZipState::IdleChargeJump: m.rva = 0xb2504c0, m.base = 0xb2503d0; break;  // charged Idle
        case ZipState::AimModeIdle: m.rva = 0xb24ed40, m.base = 0xb2503d0; break;  // HeroStateAimModeIdle (Idle's)
        case ZipState::MeleeLand: m.rva = 0xb23b6c0, m.base = 0; break;  // HeroStateMeleeLand (JumpLand's)
        case ZipState::MeleeLandIdle: m.rva = 0xb23b7c0, m.base = 0xb2503d0; break;  // HeroStateMeleeLandIdle (JumpLandIdle's)
        case ZipState::RollLand: m.rva = 0xb248310, m.base = 0xb243160; break; // HeroStateAnimMotion landing
        case ZipState::Glide: m.rva = 0xb25ffc0, m.base = 0; break;  // HeroStateWingsuitGlide
        case ZipState::AirDive: m.rva = 0xb2427f0, m.base = 0; break;  // HeroStateAirDive
        case ZipState::PointLaunch: m.rva = 0xb255bb0, m.base = 0; break;  // HeroStateZipToPointLaunch
        case ZipState::LedgeCrest: m.rva = 0xb2383e0, m.base = 0; break;   // HeroStateLedgeCrest (HeroStateJumpBase)
        case ZipState::WallRun: m.rva = 0xb25edc0, m.base = 0; break;      // HeroStateWallRunMove
        case ZipState::WallRunJump: m.rva = 0xb25e260, m.base = 0; break;  // HeroStateWallRunJump
        case ZipState::WallCrawlEnter: m.rva = 0xb25a3d0, m.base = 0; break;
        case ZipState::WallCrawlIdle: m.rva = 0xb25aa00, m.base = 0; break;
        case ZipState::WallCrawlMove: m.rva = 0xb25ac30, m.base = 0; break;
        case ZipState::WallCrawlToJump: m.rva = 0xb25c0a0, m.base = 0; break;
        case ZipState::WallCrawlToFall: m.rva = 0xb25bea0, m.base = 0; break;
        case ZipState::WallCrawlToStand: m.rva = 0xb25c2a0, m.base = 0; break;
        case ZipState::WallCrawlToWallRun: m.rva = 0xb25cda0, m.base = 0; break;
        case ZipState::WallRunToWallCrawl: m.rva = 0xb25c8a0, m.base = 0; break;
        case ZipState::WallCrawlCorner: m.rva = 0xb25a1d0, m.base = 0; break;
        case ZipState::JumpOverLedge: m.rva = 0xb2475b0, m.base = z::kCiHeroStateJump; break;  // HeroStateJumpOverLedge
        case ZipState::TopCrest: m.rva = 0xb25f8c0, m.base = z::kCiHeroStateJump; break;  // HeroStateWallRunTopCrest
        case ZipState::SprintMount: m.rva = 0xb24a1f0, m.base = 0; break;  // HeroStateSprintMount
        case ZipState::PerchEnter: m.rva = 0xb24d180, m.base = 0; break;  // HeroStatePerchEnter
        case ZipState::BeamIdle: m.rva = 0xb237840, m.base = 0; break;    // HeroStateBeamIdle
        case ZipState::BeamIdleChargeJump: m.rva = 0xb237940, m.base = 0; break;  // HeroStateBeamIdleChargeJump
        case ZipState::BeamMove: m.rva = 0xb237d90, m.base = 0; break;    // HeroStateBeamMove
        case ZipState::ScaledLedge: m.rva = 0xb238de0, m.base = 0; break;  // HeroStateScaledAnimToLedge
        case ZipState::ScaledLedgeJump: m.rva = 0xb238ee0, m.base = 0; break;  // its Jump variant
        case ZipState::LedgeVault: m.rva = 0xb2388e0, m.base = 0; break;   // HeroStateLedgeVault
        case ZipState::Slingshot: m.rva = 0xb2492b0, m.base = 0; break;    // HeroStateSlingshotPlant
        case ZipState::VaultDismount: m.rva = 0xb24ba40, m.base = 0; break;  // HeroStateVaultDismount
        case ZipState::SprintMountToVault: m.rva = 0xb24a4e0, m.base = 0; break;  // HeroStateSprintMountToVault
        case ZipState::WallGrasp: m.rva = 0xb24be40, m.base = 0; break;   // HeroStateWallGrasp
        case ZipState::WallCrawlPerch: m.rva = 0xb25b030, m.base = 0; break;  // HeroStateWallCrawlPerch
        case ZipState::DodgeToWall: m.rva = 0xb244c70, m.base = 0; break;     // HeroStateDodgeToWall
    }
    z::ManagerStateChange(m.mgr, m);
}

bool HostZip::stateIsJump() const { return m_->IsA(z::kCiHeroStateJump); }
uint32_t HostZip::stateClass() const { return m_->rva; }

void HostZip::target(const ZipFrame& f, World& w, ZipPoints& points, const ZipLedges& ledges) {
    Impl& m = *m_;
    m.q.world = &w;
    m.points = &points;
    m.f = &f;
    z::FallbackTarget(m.ctx, m.entry, m.fl, m);
    z::ContextNumericInputs num{};
    num.hero = f.hero;
    num.cam = f.cameraFinal;
    num.fov_rad = f.fovRad;
    num.dt = f.dt;
    num.cfg_9d8 = m.tun->cfg9d8;
    num.cfg_9dc = m.tun->cfg9dc;
    num.lock = true;  // the HeroAbilityLock exists and holds no lock
    num.floor = -1e30f;  // no actor with component class 0xb2622b0
    num.vel = f.moverVelPlatform;
    num.stick_dir = f.stickCtx.dir;
    num.stick_mag = f.stickCtx.mag;
    z::ContextHead(m.ctx, num);
    z::ContextMotion(m.ctx, num);
    const z::ContextInputs in = m.contextInputs(f);
    z::ContextFlagsPreAim(m.ctx, m.fl, in);
    m.ctx.aim = z::Aim(m.ctx, f.camera, f.hero, f.stick, m.fl.f1503f != 0);
    z::ContextFlagsPostAim(m.ctx, in);
    z::ContextTail(m.ctx, num);
    std::memset(&m.pool, 0, sizeof m.pool);  // 0x114d500, with the near-ledge counts and slots
    m.near.nPerch = m.near.nCrawl = 0;
    for (auto& slot : m.slots) std::memset(&slot.rec, 0, sizeof slot.rec);

    const Vec3 o = z::FanOrigin(m.ctx, -1.0f);
    z::PerchCtx pc;
    std::memcpy(&pc, &m.ctx, sizeof pc);
    m.perchLines.world = &w;
    m.perchLines.next();
    z::GatherNearLedges(pc, m.pool, m.near, m.slots, ledges.nearList, ledges.nearCount, *ledges.world);
    z::IssueNearPerchSweeps(m.near, m.nearPick, o, m.perchLines);
    z::GatherPerches(pc, m.pool, ledges.list, ledges.count, *ledges.world);
    z::IssueAltSweeps(m.pool, m.pick, o, m.perchLines);
    m.perchLines.world = nullptr;
    z::Fan(m.ctx, m.entry, m.fl, o, m);
    // 0x1151b60's blocks +0x14b60 (the dodge button's) and +0x14d10 (0x114d8f0, the button arming, 0x1142eb0 with
    // State_Dt 0x29ba820 at time scale 1, 0x114a9b0), then 0x11520c0's 0x114add0 for both.
    m.dodgeWallQ.world = &w;
    m.dodgeWallQ.frame();
    const st::DodgeWallHero hero = dodgeWallHero(m.ctx);
    st::DodgeWallEvaluate(m.dodgeButton, hero, m.frame, m.dodgeWallQ);
    st::DodgeWallEvaluate(m.dodgeWall, hero, m.frame, m.dodgeWallQ);
    st::DodgeWallButtonArm(m.dodgeButton, f.dodgePressed, m.ctx.stick_mag > 0.05f ? m.ctx.stick_dir : f.dodgeHint,
                           f.dodgeWallRange);
    st::DodgeWallArm(m.dodgeWall, m.dodgeWallCfg, m.dodgeWallArmed, hero, f.dt);
    st::DodgeWallIssue(m.dodgeButton, hero, m.dodgeWallQ);
    st::DodgeWallIssue(m.dodgeWall, hero, m.dodgeWallQ);
    st::DodgeWallCandidates(m.dodgeButton, m.dodgeWallQ);
    st::DodgeWallCandidates(m.dodgeWall, m.dodgeWallQ);
}

const msm2::launch::PerchRecord* HostZip::perchTarget() {
    Impl& m = *m_;
    return z::SelectPerch(m.pool, m.pick, m.perchLines);
}

const msm2::launch::PerchRecord* HostZip::nearPerchTarget() {
    Impl& m = *m_;
    return z::SelectNearPerch(m.near, m.nearPick, m.perchLines);
}

void HostZip::skipTarget(uint32_t id, float time) { z::SkipTarget(m_->ctx, id, time); }

z::ZipTDInputs HostZip::Impl::inputs(uint32_t flags, const ZipFrame& zf) const {
    z::ZipTDInputs in{};
    in.flags = flags;
    in.tm_7d0 = zf.tm7d0;
    in.tm_801 = zf.tm801;
    in.tm_7b4 = zf.moverVel.x;
    in.tm_7bc = zf.moverVel.z;
    in.tm_a7c = zf.tmA7c;
    in.tm_a8c = zf.tmA8c;
    in.cache_d24 = zf.cacheD24;
    in.cache_1c0 = false;
    in.tracker_76f = zf.tracker76f;
    in.rezip = reinterpret_cast<const uint8_t*>(&mgr);
    in.anim = nullptr;
    in.td_type = tun->tdType;
    return in;
}

void HostZip::zipTarget(uint32_t flags, const ZipFrame& f, uint8_t (&zt)[0x64]) const {
    z::ZipTargetBuild(m_->inputs(flags, f), zt);
}

z::ZipTDWorld& HostZip::tdWorld(const ZipFrame& f, World& w) {
    m_->q.world = &w;
    m_->f = &f;
    return *m_;
}

const msm2::abilities::SlingshotConfig& HostZip::slingshotConfig() const {
    return *reinterpret_cast<const msm2::abilities::SlingshotConfig*>(m_->tun->slingshot);
}

bool HostZip::request(uint32_t flags, uint32_t type, const ZipFrame& f, ZipHost& host, World& w) {
    Impl& m = *m_;
    if (m.requested) throw std::logic_error("zip: a request is already pending");
    m.q.world = &w;
    m.f = &f;
    if (f.tm7d0 >> 24 & 1) return false;  // HTM +0x7d3 bit 0
    const bool input = z::ZipInputGate(flags, type, host);
    if (f.tm7c0 >> 28 & 1) return false;
    if (!input) return false;
    z::ZipTD td;
    if (!z::BuildWebZipTD(m.inputs(flags, f), m, td)) return false;
    host.Consume(0xd69724b0);  // unless SyncStateMachine +0xe38 (the host has no synced state machine)
    m.requested = Impl::Request{};
    std::memcpy(m.requested->data, td.b, sizeof td.b);
    return true;
}

bool HostZip::requested() const { return m_->requested.has_value(); }

bool HostZip::requestedSling() const {
    if (!m_->requested) throw std::logic_error("zip: no pending request");
    return m_->requested->sling;
}

uint32_t HostZip::requestedKind() const {
    if (!m_->requested) throw std::logic_error("zip: no pending request");
    uint32_t kind;
    std::memcpy(&kind, m_->requested->data + 0x93, 4);
    return kind;
}

void HostZip::enterRequested(const ZipFrame& f) {
    Impl& m = *m_;
    if (!m.requested) throw std::logic_error("zip: entry without a request");
    const Impl::Request request = *m.requested;
    m.requested.reset();
    m.f = &f;
    if (request.sling) {
        m.enterSlingTD(request.data);
        return;
    }
    uint8_t data[0x100] = {};
    std::memcpy(data, request.data, sizeof request.data);
    const Vec3 hp = pos(f.hero);
    m.cam->stateChange();
    z::DriverConstruct(m.d);
    z::DriverEnter(m.d, data, hp, f.moverVel, static_cast<uint8_t>(m.tun->m744));
    z::EntryEffects(m.d, m);
    z::ProcInit(m.p, false);
    putEnter(data, f);
    z::ProcEnter(m.p, data, f.hero, f.moverUp, f.moverVel);
    z::RequestAnim(m.p, data, f.hero, m.aim, m.anim->heroGraph());
    z::LineEvent(m.p, lineEvent(m.anim->heroGraph()));
    z::SetDuration(m.p, m.tun->sling);
    z::SetupMotion(m.p, m.tun->sling, hp);
    m.rates = z::FacingRates(m.p, z::AnimRate(m.p, data, m.tun->sling, m.anim->heroGraph()));
    m.enter = f.now;
    m.sling = false;
}

bool HostZip::Impl::RequestSling(const uint8_t (&td)[0xb4]) {
    if (requested) throw std::logic_error("zip: a request is already pending");
    requested = Request{};
    std::memcpy(requested->data, td, sizeof td);
    requested->sling = true;
    taken = HostZip::Crest::Sling;
    return true;
}

void HostZip::Impl::enterSlingTD(const uint8_t (&td)[0xb4]) {
    uint8_t data[0x100] = {};
    std::memcpy(data, td, sizeof td);
    const Vec3 hp = pos(f->hero);
    cam->stateChange();
    z::DriverConstruct(d);
    z::AutoLaunchSlingEnter(sd, data);
    z::DriverEnter(d, data, hp, f->moverVel, static_cast<uint8_t>(tun->m744));
    z::EntryEffects(d, *this);
    z::ProcInit(p, true);
    putEnter(data, *f);
    z::ProcEnter(p, data, f->hero, f->moverUp, f->moverVel);
    z::RequestAnim(p, data, f->hero, aim, anim->heroGraph());
    z::LineEvent(p, lineEvent(anim->heroGraph()));
    z::SetDurationAutoLaunchSling(p);
    z::SetupMotion(p, tun->sling, hp);
    rates = z::FacingRates(p, z::AnimRate(p, data, tun->sling, anim->heroGraph()));
    enter = f->now;
    sling = true;
}

HostZip::Crest HostZip::crest(const CrestFrame& c, const ZipFrame& f, CrestHost& ch, World& w) {
    Impl& m = *m_;
    m.q.world = &w;
    m.f = &f;
    m.crest = &ch;
    z::CrestInputs in{};
    in.arg = c.arg;
    in.tm_7ff = c.tm7ff;
    in.tm_7c0 = f.tm7c0;
    in.tm_7c4 = c.tm7c4;
    in.tm_7d0 = f.tm7d0;
    in.tm_a90 = c.tmA90;
    in.now = c.gameTime;
    in.hero_pos = pos(f.hero);
    in.vel_x = c.velX;
    in.vel_z = c.velZ;
    in.tm_a7c = f.tmA7c;
    m.taken = Crest::None;
    z::CrestTransition(in, m, m);
    return m.taken;
}

void HostZip::enterSling(const uint8_t (&td)[0xb4], const ZipFrame& f, CrestHost& ch) {
    Impl& m = *m_;
    m.f = &f;
    m.crest = &ch;
    m.enterSlingTD(td);
}

bool HostZip::check(const ZipFrame& f, ZipHost& host) {
    Impl& m = *m_;
    m.f = &f;
    m.host = &host;
    const float tis = static_cast<float>(f.now - m.enter);
    if (m.sling) {
        if (!z::SlingCheckTransitions(m.sd, tis, m.p.T, pos(f.hero), m)) return false;
        z::SlingExit(m.d, m);
    } else {
        if (!z::CheckTransitions(m.d, tis, m.p.T, m)) return false;
        z::DriverExit(m.d, m);
    }
    m.cam->exit(m.exitTweak);
    return true;
}

void HostZip::leave(const ZipFrame& f, ZipHost& host) {
    Impl& m = *m_;
    m.f = &f;
    m.host = &host;
    if (m.sling) z::SlingExit(m.d, m);
    else z::DriverExit(m.d, m);
    m.cam->exit(m.exitTweak);
}

void HostZip::platformMoved(z::ZipPlatform& w) {
    z::DriverPlatformMoved(m_->d, w);
    z::ProcPlatformMoved(m_->p, w);
}

Vec3 HostZip::motion(const ZipFrame& f, World& w) {
    Impl& m = *m_;
    m.q.world = &w;
    m.f = &f;
    z::ProbeInputs in{f.hero, static_cast<float>(f.now - m.enter), f.contactSet, f.contactHeight};
    z::UpdateProbes(m.d, in, m);
    const z::GroundClamp g{f.groundActive, f.groundHeight, f.hero.r[3].y};
    // No root displacement: nothing in MSM2 sets +0x1bd (docs/re/webzip.md 2.1).
    return z::Motion(m.p, f.dt, &g, Vec3{0, 0, 0}, f.hero);
}

Vec3 HostZip::moverUp(const ZipFrame& f) const { return z::BatchUp(m_->p, static_cast<float>(f.now - m_->enter)); }

void HostZip::updateAim(float dt, const Mat4& actor) {
    z::UpdateAim(m_->p, actor, dt, m_->aim, m_->anim->heroGraph());
}

const msm2::webline::AimState& HostZip::aimState() const { return m_->aim; }

void HostZip::lines(double now, msm2::webline::StateLineCalls& c) {
    z::ZipLines(m_->p, static_cast<float>(now - m_->enter), c);
}

void HostZip::exitLines(uint32_t nextAnim, msm2::webline::StateLineCalls& c) {
    msm2::animgraph::Graph& g = m_->anim->heroGraph();
    bool stopLater = false;
    if (nextAnim != 0) {
        const auto e = g.FirstEvent(g.Probe(nextAnim), 0x430d2232);
        stopLater = e && e->time > 0.0f;
    }
    z::ExitLines(m_->p, stopLater, c);
}

const z::TargetingCtx& HostZip::targeting() const { return m_->ctx; }
const z::TargetingFlags& HostZip::targetingFlags() const { return m_->fl; }
const z::WebZipDrv& HostZip::driver() const { return m_->d; }
const z::WebZipProc& HostZip::processor() const { return m_->p; }
Vec3 HostZip::facingRates() const { return m_->rates; }
const z::ZipEntry* HostZip::entry() const { return m_->entry.valid ? &m_->entry : nullptr; }
uint32_t HostZip::speedStacks() const { return m_->mgr.c50 + m_->mgr.c4c + m_->mgr.c48; }
z::WebZipManager& HostZip::manager() { return m_->mgr; }

msm2::animgraph::Graph& HostZip::heroGraph() { return m_->anim->heroGraph(); }

void HostLedgeCrest::enter(const uint8_t (&td)[0x54], const Mat4& hero, LedgeCrestHost& h) {
    p_ = {};
    d_ = {};
    z::LedgeCrestProcEnter(p_, td, hero, h);
    z::LedgeCrestDrvEnter(d_, td);
}

bool HostLedgeCrest::check(const Vec3& heroPos, LedgeCrestHost& h) { return z::LedgeCrestCheck(d_, p_, heroPos, h, h); }

Vec3 HostLedgeCrest::motion(float dt, const Mat4& hero, float mover74, float radius, LedgeCrestHost& h) {
    return z::LedgeCrestMotion(p_, dt, hero, mover74, radius, h);
}

void HostLedgeCrest::lines(LedgeCrestHost& h, msm2::webline::StateLineCalls& c) { z::LedgeCrestLines(p_, h, c); }

void HostLedgeCrest::lineEvent(uint32_t type, uint8_t hands) { z::LedgeCrestLineEvent(p_, type, hands); }

void HostLedgeCrest::exit(bool toJump, msm2::tracker::Tracker& trk, msm2::tracker::TrackerHost& th,
                          msm2::webline::StateLineCalls& c) {
    z::LedgeCrestExitLines(p_, toJump, c);
    msm2::tracker::SetReleaseBlend(trk, th, z::LedgeCrestExitBlend(d_), d_.blend);
}

// ---- ZipCrestLedges --------------------------------------------------------------------------------------------

ZipCrestLedges::ZipCrestLedges(HostZip& zip, ZipLedgeWorld& ledges) : zip_(zip), ledges_(ledges) {}

const uint8_t* ZipCrestLedges::PerchTarget() { return reinterpret_cast<const uint8_t*>(zip_.perchTarget()); }

bool ZipCrestLedges::PerchZipPoint(const uint32_t handle[2], float t, Mat4& m, Vec3& local) {
    uint64_t h;
    std::memcpy(&h, handle, 8);
    Vec3 joint;
    const msm2::ledge::CurveXform* x = ledges_.resolve(h, &joint);
    if (!x || uint8_t(x->f5c >> 24) != 4) return false;
    m = x->m;
    local = msm2::ledge::Eval(x->curve, t);
    return true;
}

uint64_t ZipCrestLedges::EntityHandle(uint64_t h) { return h; }

z::LedgeRef ZipCrestLedges::Ledge(const uint32_t handle[2], float t, bool flag) {
    uint64_t h;
    std::memcpy(&h, handle, 8);
    Vec3 joint;
    if (!ledges_.resolve(h, &joint)) throw std::runtime_error("ledge crest on a handle that is no LS LedgePath");
    msm2::ledge::Entry e{};
    msm2::ledge::SetRef(e, h, t, flag, nullptr, ledges_);
    return {e.point, e.side};
}

bool ZipCrestLedges::Clip(uint32_t anim) {
    probe_ = &zip_.heroGraph().Probe(anim);
    return true;
}

float ZipCrestLedges::ClipRange(uint32_t hash) {
    const auto e = zip_.heroGraph().FirstEvent(*probe_, hash);
    return e ? e->time : -1.0f;
}

float ZipCrestLedges::ClipDuration() { return probe_->duration; }

void ZipCrestLedges::Request(uint32_t anim) { zip_.heroGraph().Request(anim, -1.0f); }

void ZipCrestLedges::ClipRate(float rate) { zip_.heroGraph().SetRate(rate, 0); }

}  // namespace msm2host
