#include "kickweb.h"

#include <algorithm>
#include <cstring>
#include <stdexcept>
#include <string>
#include <unordered_map>


namespace msm2host {

namespace hu = msm2::hunter;
namespace wl = msm2::webline;

namespace {

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HostKickWeb: ") + what + " is not hosted");
}

// Ids the host gives the hero's records: the hero entity, its rope manager component and its synced-anim component.
constexpr uint64_t kHeroId = 1, kRopeManagerId = 2, kSyncedId = 3;
constexpr uint32_t kHeroHandle = 1, kRopeManagerHandle = 1;

// StartWebLineEvent payload fields (the clip's names, crc32_name): the OverrideLocation object's Type string and
// Offset, OverrideRopeType.
constexpr uint32_t kStartWebLine = 0xc2b52c3b, kStopWebLine = 0x430d2232;
constexpr uint32_t kFieldType = 0xbc4e9799, kFieldX = 0x5e33418d, kFieldY = 0x2934711b, kFieldZ = 0xb03d20a1;
constexpr uint32_t kFieldRopeType = 0xfcddb18a, kRopeSwing = 0x0cd07a28;  // "kSwing": event +0x150 = 2
constexpr uint32_t kHandType = 0xe20806ea;
constexpr uint32_t kHandNames[] = {0x5a5b5a9f, 0xcd169386, 0xeb643a7d, 0x3a04c160,
                                   0x1dc10b11, 0x86c1a209, 0xe7ce3672, 0x7cce9f6a};  // enum 0x1d9b2bb0

}  // namespace

struct HostKickWeb::Impl final : hu::HunterEngine, wl::LineEngine {
    KickWebWorld& world;
    hu::Hunter hunter{};
    // In the hunter's batches (0x29ba9f0 / 0x29ba130 bits 1 | 0x10). A clear in batch A takes the hunter out after the
    // frame's batch B (dev/swingkick-web2 3926: the reset aim's batch A clears, batch B still zeroes the ray count).
    bool hunterListed = false, hunterLeaving = false;
    wl::WebLineEventManager mgr{};
    std::vector<std::unique_ptr<wl::WebShooterLine>> lines;
    uint32_t nextLine = 1;
    Mat4 hero{};
    uint32_t clock = 0;
    // Ray answers by handle, read the frame after the issue.
    std::unordered_map<uint32_t, std::pair<bool, Vec3>> rays;
    uint32_t nextRay = 1;

    explicit Impl(KickWebWorld& w) : world(w) { reset(); }

    void reset() {
        // The last traversal's lines: the manager's reset (vf3 0x1031fd0, as at a melee exit) stops the held ones; the
        // stopped ones keep dying in the line batch (after a hand-back and in the new traversal).
        wl::Reset(mgr, *this);
        purge();
        for (const auto& l : lines)
            if (l->state == 1) throw std::logic_error("HostKickWeb: a held web line outside the manager's rings");
        rays.clear();
        // MeleeSwingPointHunter before its first aim (dev/swingkick-web2 3021): time scale 1, active, +0x64 and +0x8c 3,
        // every ray handle 0xffff, cone 30.
        hunter = {};
        hunter.timeScale = 1.0f;
        hunter.enable = 1;
        hunter.f64 = 3;
        hunter.f8c = 3;
        for (uint32_t& r : hunter.rays) r = 0xffff;
        for (uint32_t& r : hunter.iwRays) r = 0xffff;
        for (uint32_t& r : hunter.iwRays2) r = 0xffff;
        hunter.cone = 30.0f;
        hunterListed = hunterLeaving = false;
        freshManager();
    }
    // WebLineEventManager as each kick finds it before its first SetPoint (dev/swingkick-web2): +0x57 synced 1, the
    // location template cleared with +0x3d 0xff, no line in the rings, no spawn (+0xc4 0xffffffff), no point.
    void freshManager() {
        mgr = {};
        mgr.synced = 1;
        mgr.location.f3d = 0xff;
        mgr.first_spawn = 0xffffffff;
    }

    // ---- HunterEngine
    Mat4 HeroMatrix() override { return hero; }
    bool EntityPos(uint32_t handle, Vec3* pos) override { return handle != 0 && world.EntityPos(handle, pos); }
    uint32_t IssueRay(const Vec3& from, const Vec3& to) override {
        Vec3 pos{};
        const bool hit = world.Ray(from, to, &pos);
        const uint32_t handle = nextRay;
        nextRay = nextRay == 0xfffe ? 1 : nextRay + 1;
        rays[handle] = {hit, pos};
        return handle;
    }
    bool RayHit(uint32_t handle, Vec3* pos) override {
        auto it = rays.find(handle);
        if (it == rays.end()) throw std::logic_error("HostKickWeb: a hunter ray result without its issue");
        const auto r = it->second;
        rays.erase(it);
        if (r.first) *pos = r.second;
        return r.first;
    }
    void SetBatchFlags(uint16_t bits) override {
        if (bits != 0x1 && bits != 0x10) throw std::logic_error("HostKickWeb: hunter batch flags other than 1 / 0x10");
        hunterListed = true;
        hunterLeaving = false;
    }
    void ClearBatchFlags(uint16_t bits) override {
        if (bits != 0x1 && bits != 0x10) throw std::logic_error("HostKickWeb: hunter batch flags other than 1 / 0x10");
        hunterLeaving = true;
    }

    // ---- LineEngine
    // 0x3258280: the event's clip entry is live; the host delivers the events of the clip it advanced.
    bool EventEnabled(const wl::WebLineEvent&) override { return true; }
    uint32_t FrameClock() override { return clock; }
    wl::WebShooterLine* CreateLine() override {
        auto l = std::make_unique<wl::WebShooterLine>();
        std::memset(l.get(), 0, sizeof *l);
        l->actor = kHeroId;
        l->time_scale = 1.0f;
        l->handle = nextLine++;
        l->flags = 1;
        wl::InitShooterLine(*l, kRopeManagerHandle);
        lines.push_back(std::move(l));
        return lines.back().get();
    }
    // 0x29ba570(line, 0): the engine frees a destroyed component after the batches; so does the host (purge).
    void DestroyLine(wl::WebShooterLine& l) override {
        wl::OnDestroy(l, *this);
        l.flags = uint8_t((l.flags & ~1) | 2);
    }
    void purge() {
        std::erase_if(lines, [](const auto& p) { return (p->flags & 2) != 0; });
    }
    void ComponentReset(void*) override {}  // the component base's vf3 0x29b9e30: the engine's books
    wl::WebShooterLine* Line(uint32_t handle) override {
        if (handle == 0) return nullptr;
        for (auto& l : lines)
            if (l->handle == handle && !(l->flags & 2)) return l.get();
        return nullptr;
    }
    std::vector<wl::WebShooterLine*> Lines() override {
        std::vector<wl::WebShooterLine*> v;
        for (auto& l : lines)
            if (!(l->flags & 2)) v.push_back(l.get());
        return v;
    }
    uint64_t ActorId() override { return kHeroId; }
    uint32_t ActorHandle() override { return kHeroHandle; }
    Vec3 ActorPosition() override { return {hero.r[3].x, hero.r[3].y, hero.r[3].z}; }
    bool ActorObject(Mat4* m, float* f78) override {
        *m = hero;
        *f78 = 1.0f;
        return true;
    }
    bool Entity(uint32_t handle, wl::LineEntity*) override {
        if (handle == 0) return false;
        unhosted("a web line entity other than none");
    }
    uint64_t Component(uint64_t entity, uint32_t cls) override {
        if (entity != kHeroId) unhosted("a component of an entity other than the hero");
        switch (cls) {
            case wl::kRopeManagerClass: return kRopeManagerId;
            case wl::kSyncedAnimClass: return kSyncedId;
            case wl::kIronArmsClass:
            case wl::kPlayableVenomClass:
            case wl::kRageModeClass:
            case wl::kWebYankClass:
            case wl::kWebRushToMeleeClass: return 0;  // Peter's suits and states the host does not run
        }
        unhosted("a hero component lookup");
    }
    uint64_t EntityRef(uint32_t handle) override {
        if (handle == 0) return 0;  // 0x34d2ae0 of no entity
        unhosted("an entity reference");
    }
    bool RefLive(uint64_t) override { unhosted("an entity reference"); }
    uint32_t RefHandle(uint64_t) override { unhosted("an entity reference"); }
    bool Reattach() override { return false; }
    // 0x36a0940: the hero plays no synced anim on the host, so no synced entity.
    uint32_t SyncedEntity(uint64_t, int32_t) override { return 0; }
    uint8_t AttachPointCount(uint64_t) override { unhosted("TargetData attach points"); }
    bool AttachPointAt(uint64_t, uint8_t, wl::AttachPoint*) override { unhosted("TargetData attach points"); }
    uint32_t HitReactEntities(uint64_t, uint32_t (&)[2]) override { unhosted("HitReactGame grabbers"); }
    bool BotWeaponReady(uint64_t) override { unhosted("BotWeapon"); }
    uint32_t Random() override { unhosted("the attach point draw"); }
    bool HasJoint(uint64_t, uint32_t) override { unhosted("entity joints"); }
    bool HasLocator(uint64_t, uint32_t) override { unhosted("entity locators"); }
    Mat4 JointMatrix(uint64_t, uint32_t) override { unhosted("entity joints"); }
    Mat4 LocatorMatrix(uint64_t, uint32_t) override { unhosted("entity locators"); }
    // HeroWebFireEvent 0x7507304a: the shot's sound and effects listen for it; neither is hosted.
    void FireEvent(uint32_t, uint32_t, bool, bool, const char*) override {}
    uint32_t IronArmsEntity(uint64_t) override { unhosted("HeroIronArmsManager"); }
    const char* IronArmLocator(uint64_t, int32_t) override { unhosted("HeroIronArmsManager"); }
    bool RageActive(uint64_t) override { unhosted("HeroRageModeManager"); }
    uint64_t RopeManagerAt(uint32_t handle) override {
        if (handle != kRopeManagerHandle) throw std::logic_error("HostKickWeb: a rope manager handle not the hero's");
        return kRopeManagerId;
    }
    int32_t RopeManagerMode(uint64_t) override { return 0; }  // +0x500, 0 in every dev/swingkick-web frame
    bool Acquire(uint64_t, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
                 uint32_t f984) override {
        return world.Acquire(handle, kind, slot, cfg, user, f984);
    }
    wl::Rope* RopeAt(uint64_t, uint32_t handle) override { return world.Lookup(handle); }
    void FarPoint(uint64_t, uint32_t handle, const Vec3& p) override { world.FarPoint(handle, p); }
    void FarEntity(uint64_t, uint32_t handle, uint32_t entity, const Vec3& p, bool local) override {
        world.FarEntity(handle, entity, p, local);
    }
    void FarJoint(uint64_t, uint32_t handle, uint32_t entity, uint32_t joint) override {
        world.FarJoint(handle, entity, joint);
    }
    void ReleaseHandle(uint64_t, uint32_t* handle, bool now, bool keep) override { world.Release(handle, now, keep); }
    bool SpawnTentacle(uint64_t, int32_t, uint32_t*) override { unhosted("HeroTentacle"); }
    uint64_t TentacleAt(uint32_t handle) override {
        if (handle == 0) return 0;
        unhosted("HeroTentacle");
    }
    bool TentacleTarget(uint64_t, Vec3*) override { unhosted("HeroTentacle"); }
    void TentacleShoot(uint64_t, float) override { unhosted("HeroTentacle"); }
    void TentacleRetract(uint64_t, float) override { unhosted("HeroTentacle"); }
    void TentacleAimPoint(uint64_t, const Vec3&) override { unhosted("HeroTentacle"); }
    void TentacleAimEntity(uint64_t, uint64_t, const Vec3&) override { unhosted("HeroTentacle"); }
    void TentacleAimJoint(uint64_t, uint64_t, uint32_t) override { unhosted("HeroTentacle"); }

    // The event as MSM2 builds it from the kick clip's payload (dev/swingkick-web wk_start / wk_stopev images).
    static wl::WebLineEvent event(const msm2::animgraph::ClipEvent& ev) {
        wl::WebLineEvent e{};
        if (const uint32_t* h = ev.Field(kHandType)) {
            const auto it = std::find(std::begin(kHandNames), std::end(kHandNames), *h);
            if (it == std::end(kHandNames)) throw std::runtime_error("HostKickWeb: HandType not in enum 0x1d9b2bb0");
            e.hand = uint32_t(it - std::begin(kHandNames));
        }
        if (ev.type == kStopWebLine) return e;
        const uint32_t* type = ev.Field(kFieldType);
        e.location_type = type ? *type : 0;
        if (e.location_type != wl::kLocationOffset) unhosted("a StartWebLineEvent location other than WebLineLocationOffset");
        // loc +0x50: the local offset (rotated by the facing to the far end in the port); an absent member is 0.
        const auto member = [&](uint32_t f) {
            const uint32_t* v = ev.Field(f);
            return v ? __builtin_bit_cast(float, *v) : 0.0f;
        };
        e.offset = {member(kFieldX), member(kFieldY), member(kFieldZ)};
        // OverrideRopeType: kSwing is 2 (rope kind 2); the port takes any other value as rope kind 5 (events.cpp).
        const uint32_t* rope = ev.Field(kFieldRopeType);
        e.rope_type = rope && *rope == kRopeSwing ? 2 : 0;
        // loc +0x28: the WebLineLocationOffset's entity index; 1 in the recorded event (no clip sets it).
        e.index = 1;
        return e;
    }
};

HostKickWeb::HostKickWeb(KickWebWorld& world) : m_(std::make_unique<Impl>(world)) {}
HostKickWeb::~HostKickWeb() = default;

void HostKickWeb::reset() { m_->reset(); }

void HostKickWeb::frame(const Mat4& hero, uint32_t clock) {
    m_->hero = hero;
    m_->clock = clock;
}

msm2::hunter::Hunter& HostKickWeb::hunterRef() { return m_->hunter; }
msm2::hunter::HunterEngine& HostKickWeb::hunterEngine() { return *m_; }
void HostKickWeb::AimPoint(const Vec3& p, float cone, float time) { hu::AimPoint(m_->hunter, p, cone, time, *m_); }
void HostKickWeb::AimTarget(uint32_t handle, float cone, float time) { hu::AimTarget(m_->hunter, handle, cone, time, *m_); }
void HostKickWeb::HuntReset() { hu::Reset(m_->hunter); }
bool HostKickWeb::HuntResult(Vec3* p) {
    if (!hu::HasResult(m_->hunter, 0)) return false;
    *p = hu::Result(m_->hunter, 0);
    return true;
}
void HostKickWeb::MeleeEnter() { m_->freshManager(); }
void HostKickWeb::SetPoint(const Vec3& p, int32_t slot) { wl::SetPoint(m_->mgr, p, slot); }
void HostKickWeb::MeleeExit() {
    wl::Reset(m_->mgr, *m_);
    m_->purge();
}

void HostKickWeb::clipEvent(const msm2::animgraph::ClipEvent& ev) {
    const wl::WebLineEvent e = Impl::event(ev);
    if (ev.type == kStartWebLine) wl::StartWebLine(m_->mgr, e, *m_);
    else if (ev.type == kStopWebLine) wl::StopWebLine(m_->mgr, e, *m_);
    else throw std::logic_error("HostKickWeb: not a web line event");
    m_->purge();
}

void HostKickWeb::batchA(float dt) {
    Impl& m = *m_;
    if (m.hunterListed && (m.hunter.enable & 3) == 1) hu::BatchUpdate(m.hunter, dt, m);
}
void HostKickWeb::batchB() {
    Impl& m = *m_;
    // A ray's answer lives until the next batch A reads it (Coll_GetResult consumes the handle); the ones it did not
    // read (the aim was reset in between) are dropped with the new issue.
    m.rays.clear();
    if (m.hunterListed && (m.hunter.enable & 3) == 1) hu::BatchIssue(m.hunter, m);
    if (m.hunterLeaving) m.hunterListed = m.hunterLeaving = false;
}
void HostKickWeb::lineBatch(float dt) {
    std::vector<wl::WebShooterLine*> v = m_->Lines();
    wl::UpdateBatch(v.data(), int32_t(v.size()), dt, *m_);
    m_->purge();
}

bool HostKickWeb::dying() const {
    return std::any_of(m_->lines.begin(), m_->lines.end(), [](const auto& l) { return !(l->flags & 2) && l->state == 2; });
}

const hu::Hunter& HostKickWeb::hunter() const { return m_->hunter; }
const wl::WebLineEventManager& HostKickWeb::manager() const { return m_->mgr; }
std::vector<const wl::WebShooterLine*> HostKickWeb::lineList() const {
    std::vector<const wl::WebShooterLine*> v;
    for (const auto& l : m_->lines)
        if (!(l->flags & 2)) v.push_back(l.get());
    return v;
}

}  // namespace msm2host
