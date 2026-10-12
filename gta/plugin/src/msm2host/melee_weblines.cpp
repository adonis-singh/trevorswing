#include "melee_weblines.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>

#include "msm2/assets.h"

namespace msm2host {

namespace wl = msm2::webline;
namespace as = msm2::assets;

namespace {

[[noreturn]] void unhosted(const char* what) {
    throw std::logic_error(std::string("HostMeleeWebLines: ") + what + " is not hosted");
}

constexpr uint32_t kHeroRopeManagerId = 1;
constexpr uint32_t kStartWebLineEvent = 0xc2b52c3b, kStopWebLineEvent = 0x430d2232, kAnimSpawnActorEvent = 0xe2ee0df5;
// HandType (enum 1d9b2bb0, data/re/enums.tsv): kDefault, kRightHand, kLeftHand, kBothHands, the iron arms' four.
constexpr const char* kHandNames[] = {"kDefault", "kRightHand", "kLeftHand", "kBothHands", "kIronArmsUL", "kIronArmsLL", "kIronArmsUR", "kIronArmsLR"};
// ParticipantType (enum 19aa8603): kHost, kGuest1, kGuest2; the default of WebLineLocationLocator / Default is 1 (vf10 0x20f5470 stores 1 at +0x28).
constexpr const char* kParticipantNames[] = {"kHost", "kGuest1", "kGuest2"};
constexpr int32_t kDefaultParticipant = 1;

// An enumerator's index by its name hash.
bool Index(const char* const* names, size_t n, uint32_t hash, uint32_t* out) {
    for (size_t i = 0; i < n; ++i)
        if (hash == as::NameHash(names[i])) return *out = uint32_t(i), true;
    return false;
}

// An enum field's enumerator as its name hash (the payload has the name, or its number); 0 when the payload does not have the field.
uint32_t EnumHash(const as::ConfigNode& obj, const char* field, const char* const* names, size_t n) {
    const as::ConfigNode* f = obj.find(field);
    if (!f) return 0;
    if (f->kind == as::ConfigNode::Kind::Number && f->number >= 0 && f->number < double(n)) return as::NameHash(names[size_t(f->number)]);
    if (f->kind != as::ConfigNode::Kind::String) throw std::runtime_error(std::string("melee web line: unknown ") + field);
    return as::NameHash(f->text);
}
uint32_t TextHash(const as::ConfigNode& obj, const char* field) {
    const as::ConfigNode* f = obj.find(field);
    return f && f->kind == as::ConfigNode::Kind::String ? as::NameHash(f->text) : 0;
}

// The fields of a clip event's payload object (assets::ClipEvents).
WebLinePayload PayloadOf(const as::ConfigNode& p) {
    WebLinePayload out;
    if (p.kind != as::ConfigNode::Kind::Object) return out;
    out.hand = EnumHash(p, "HandType", kHandNames, 8);
    out.ropeType = TextHash(p, "OverrideRopeType");
    const as::ConfigNode* loc = p.find("OverrideLocation");
    if (!loc || loc->kind != as::ConfigNode::Kind::Object) return out;
    out.location = TextHash(*loc, "Type");
    const as::ConfigNode* obj = loc->find("Obj");
    if (!obj || obj->kind != as::ConfigNode::Kind::Object) return out;
    out.participant = EnumHash(*obj, "ParticipantType", kParticipantNames, 3);
    out.locator = TextHash(*obj, "LocatorName");
    out.targetType = TextHash(*obj, "TargetType");
    if (const as::ConfigNode* o = obj->find("Offset"); o && o->kind == as::ConfigNode::Kind::Object) {
        const auto member = [&](const char* n) { const as::ConfigNode* v = o->find(n); return v ? v->f32() : 0.0f; };
        out.offset = {member("X"), member("Y"), member("Z")};
    }
    return out;
}

bool IsCineWeb(const as::ConfigNode& p, bool* second) {
    if (p.kind != as::ConfigNode::Kind::Object) return false;
    const as::ConfigNode* a = p.find("Actor");
    if (!a || a->kind != as::ConfigNode::Kind::String) return false;
    const std::string_view s = a->text;
    if (s.find("proj_web_cine/prop_web_") == std::string_view::npos) return false;
    *second = s.find("second_target") != std::string_view::npos;
    return true;
}

}  // namespace

bool WebLineEventOf(const WebLinePayload& p, bool start, wl::WebLineEvent* out) {
    wl::WebLineEvent e{};
    uint32_t hand = 0;
    if (p.hand && !Index(kHandNames, 8, p.hand, &hand)) throw std::runtime_error("web line event: unknown HandType");
    if (hand > 3) return false;  // the iron arms: no Peter clip
    e.hand = hand;
    *out = e;
    if (!start) return true;
    e.rope_type = p.ropeType == as::NameHash("kSwing") ? 2 : 0;
    uint32_t participant = uint32_t(kDefaultParticipant);
    if (p.participant && !Index(kParticipantNames, 3, p.participant, &participant)) throw std::runtime_error("web line event: unknown ParticipantType");
    e.index = int32_t(participant);
    e.location_type = p.location;
    if (e.location_type == wl::kLocationWebEndJoints) return false;  // the hero's own web-end joints: its pose
    if (e.location_type == wl::kLocationDefault || e.location_type == wl::kLocationLocator) {
        if (participant == 0) return false;  // a joint or the centre of the hero himself
        if (e.location_type == wl::kLocationLocator) {
            e.joint = p.locator;
            e.attached = p.targetType == as::NameHash("kTargetWeapon") ? 1 : 0;
        }
    } else if (e.location_type == wl::kLocationOffset) {
        e.offset = p.offset;
    }
    *out = e;
    return true;
}

Mat4 PedLocatorMatrix(const Mat4& ped, const Vec3& bone) {
    const Vec3 d{bone.x - ped.r[3].x, bone.y - ped.r[3].y, bone.z - ped.r[3].z};
    const auto local = [&](const msm2::Vec4& r) {
        const float n = r.x * r.x + r.y * r.y + r.z * r.z;
        return n > 0.0f ? (d.x * r.x + d.y * r.y + d.z * r.z) / n : 0.0f;
    };
    return Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {local(ped.r[0]), local(ped.r[1]), local(ped.r[2]), 1}}};
}

std::vector<MeleeWebEvent> MeleeWebEventsOf(std::span<const uint8_t> clipAsset) {
    const as::Dat1 dat(clipAsset);
    const float duration = as::ClipDuration(dat);
    std::vector<MeleeWebEvent> out;
    uint32_t cines = 0;
    for (const as::AnimEvent& a : as::ClipEvents(dat)) {
        const float time = float(a.time) / 65535.0f * duration;
        if (a.type == kStartWebLineEvent || a.type == kStopWebLineEvent) {
            MeleeWebEvent e;
            e.start = a.type == kStartWebLineEvent;
            e.time = time;
            e.hosted = WebLineEventOf(PayloadOf(a.payload), e.start, &e.line);
            out.push_back(e);
            continue;
        }
        bool second = false;
        if (a.type != kAnimSpawnActorEvent || !IsCineWeb(a.payload, &second)) continue;
        // STAND-IN (header): a rope from a hand to the guest's chest, the spawns alternating right and left.
        MeleeWebEvent s;
        s.start = true;
        s.cine = true;
        s.time = time;
        s.line.hand = (cines++ & 1) ? 2 : 1;
        s.line.location_type = wl::kLocationLocator;
        s.line.index = second ? 2 : 1;
        s.line.joint = as::NameHash("igLoc_chest");
        MeleeWebEvent t = s;
        t.start = false;
        t.time = time + kCineWebSeconds;
        t.line = {};
        t.line.hand = s.line.hand;
        out.push_back(s);
        out.push_back(t);
    }
    std::stable_sort(out.begin(), out.end(), [](const MeleeWebEvent& a, const MeleeWebEvent& b) { return a.time < b.time; });
    return out;
}

std::vector<MeleeWebEvent> ClipMeleeWebEvents::ofHeroClips(const std::vector<uint64_t>& assets) {
    std::vector<MeleeWebEvent> out;
    for (const uint64_t id : assets) {
        auto it = cache_.find(id);
        if (it == cache_.end()) {
            std::vector<MeleeWebEvent> events;
            try {
                events = MeleeWebEventsOf(archives_->Extract(id));
            } catch (const std::exception& e) {
                std::fprintf(stderr, "melee web lines: clip %016llx: %s\n", (unsigned long long)id, e.what());
            }
            it = cache_.emplace(id, std::move(events)).first;
        }
        out.insert(out.end(), it->second.begin(), it->second.end());
    }
    std::stable_sort(out.begin(), out.end(), [](const MeleeWebEvent& a, const MeleeWebEvent& b) { return a.time < b.time; });
    return out;
}

struct HostMeleeWebLines::Impl final : wl::LineEngine {
    const MeleeWebFrame* f = nullptr;
    wl::WebLineEventManager mgr{};
    bool live = false;
    std::vector<std::unique_ptr<wl::WebShooterLine>> lines;
    uint32_t nextLine = 0x300;
    std::vector<MeleeWebEvent> events;
    std::vector<bool> fired;
    float last = 0.0f;
    uint32_t skipped = 0;

    uint32_t hero() { return f->fight->heroHandle(); }
    void purge() {
        std::erase_if(lines, [](const auto& p) { return (p->flags & 2) != 0; });
    }
    // 0x1031e60: the location template is the first target's entity with attach index 0; the targets, the count (at most 2) and the flag bytes
    // {single 0, keep 0, attach points 0, synced 1}.
    void fresh(const uint32_t (&targets)[2], int32_t count) {
        mgr = {};
        mgr.location.f3d = 0xff;
        mgr.first_spawn = 0xffffffff;
        mgr.entity_count = std::min(count, 2);
        for (int32_t i = 0; i < mgr.entity_count; ++i) mgr.entities[i] = targets[i];
        mgr.synced = 1;
        wl::LocationSetEntity(mgr.location, count > 0 ? targets[0] : 0, *this);
        mgr.location.attach = 0;
        live = true;
    }
    void stopAll() {
        if (!live) return;
        wl::Reset(mgr, *this);
        live = false;
        purge();
    }
    void deliver(const MeleeWebEvent& e) {
        if (!live) return;
        if (!e.hosted) return void(++skipped);
        if (e.start) wl::StartWebLine(mgr, e.line, *this);
        else wl::StopWebLine(mgr, e.line, *this);
        purge();
    }

    // ---- LineEngine (entity ids are HostWam's handles; the rope manager the hero's, the host's WebRopes)
    bool EventEnabled(const wl::WebLineEvent&) override { return true; }
    uint32_t FrameClock() override { return f->frame; }
    wl::WebShooterLine* CreateLine() override {
        auto l = std::make_unique<wl::WebShooterLine>();
        std::memset(l.get(), 0, sizeof *l);
        l->actor = ActorId();
        l->time_scale = 1.0f;
        l->handle = nextLine++;
        l->flags = 1;
        wl::InitShooterLine(*l, kHeroRopeManagerId);
        lines.push_back(std::move(l));
        return lines.back().get();
    }
    void DestroyLine(wl::WebShooterLine& l) override {
        wl::OnDestroy(l, *this);
        l.flags = uint8_t((l.flags & ~1) | 2);
    }
    void ComponentReset(void*) override {}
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
    uint64_t ActorId() override { return hero(); }
    uint32_t ActorHandle() override { return hero(); }
    Vec3 ActorPosition() override { return {f->hero.r[3].x, f->hero.r[3].y, f->hero.r[3].z}; }
    bool ActorObject(Mat4* m, float* f78) override {
        *m = f->hero;
        *f78 = 1.0f;
        return true;
    }
    bool Entity(uint32_t handle, wl::LineEntity* out) override {
        float center;
        Mat4 m;
        if (handle == 0 || !f->fight->actor(handle, &m, &center)) return false;
        out->id = handle;
        out->handle = handle;
        out->object = true;
        out->kind = 0;
        out->matrix = m;
        out->center = {0.0f, center, 0.0f};
        return true;
    }
    uint64_t Component(uint64_t entity, uint32_t cls) override {
        // The hero's rope manager; the synced anim manager is the manager's targets here (header); no other component of the hero or a ped is read.
        return entity == hero() && cls == wl::kRopeManagerClass ? kHeroRopeManagerId : 0;
    }
    uint64_t EntityRef(uint32_t handle) override { return handle; }
    bool RefLive(uint64_t ref) override {
        Mat4 m;
        float c;
        return ref != 0 && f->fight->actor(uint32_t(ref), &m, &c);
    }
    uint32_t RefHandle(uint64_t ref) override { return uint32_t(ref); }
    bool Reattach() override { return false; }
    uint32_t SyncedEntity(uint64_t, int32_t) override { return 0; }
    uint8_t AttachPointCount(uint64_t) override { unhosted("TargetData attach points"); }
    bool AttachPointAt(uint64_t, uint8_t, wl::AttachPoint*) override { unhosted("TargetData attach points"); }
    uint32_t HitReactEntities(uint64_t, uint32_t (&)[2]) override { unhosted("HitReactGame grabbers"); }
    bool BotWeaponReady(uint64_t) override { unhosted("BotWeapon"); }
    uint32_t Random() override { unhosted("the attach point draw"); }
    bool HasJoint(uint64_t, uint32_t) override { return false; }
    bool HasLocator(uint64_t entity, uint32_t joint) override {
        Vec3 p;
        return entity != hero() && f->fight->bone(uint32_t(entity), joint, &p);
    }
    Mat4 JointMatrix(uint64_t, uint32_t) override { unhosted("entity joints"); }
    Mat4 LocatorMatrix(uint64_t entity, uint32_t joint) override {
        Vec3 b;
        Mat4 m;
        float c;
        if (!f->fight->bone(uint32_t(entity), joint, &b) || !f->fight->actor(uint32_t(entity), &m, &c)) unhosted("a joint the ped lacks");
        return PedLocatorMatrix(m, b);
    }
    void FireEvent(uint32_t, uint32_t, bool, bool, const char*) override {}  // HeroWebFireEvent: sound and effects (header)
    uint32_t IronArmsEntity(uint64_t) override { unhosted("HeroIronArmsManager"); }
    const char* IronArmLocator(uint64_t, int32_t) override { unhosted("HeroIronArmsManager"); }
    bool RageActive(uint64_t) override { unhosted("HeroRageModeManager"); }
    uint64_t RopeManagerAt(uint32_t handle) override {
        if (handle != kHeroRopeManagerId) throw std::logic_error("HostMeleeWebLines: a rope manager handle not the hero's");
        return kHeroRopeManagerId;
    }
    int32_t RopeManagerMode(uint64_t) override { return 0; }
    bool Acquire(uint64_t, uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) override {
        return f->ropes->Acquire(handle, kind, slot, cfg, user, f984);
    }
    wl::Rope* RopeAt(uint64_t, uint32_t handle) override { return f->ropes->Lookup(handle); }
    void FarPoint(uint64_t, uint32_t handle, const Vec3& p) override { f->ropes->FarPoint(handle, p); }
    void FarEntity(uint64_t, uint32_t handle, uint32_t entity, const Vec3& p, bool local) override { f->ropes->FarEntity(handle, entity, p, local); }
    void FarJoint(uint64_t, uint32_t handle, uint32_t entity, uint32_t joint) override { f->ropes->FarJoint(handle, entity, joint); }
    void ReleaseHandle(uint64_t, uint32_t* handle, bool now, bool keep) override { f->ropes->Release(handle, now, keep); }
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
};

HostMeleeWebLines::HostMeleeWebLines() : m_(std::make_unique<Impl>()) {}
HostMeleeWebLines::~HostMeleeWebLines() = default;

void HostMeleeWebLines::reset(const MeleeWebFrame& f) {
    m_->f = &f;
    m_->stopAll();
    m_->events.clear();
    m_->fired.clear();
    m_->last = 0.0f;
    m_->f = nullptr;
}

void HostMeleeWebLines::start(const MeleeWebFrame& f, const uint32_t (&targets)[2], int32_t count) {
    m_->f = &f;
    m_->stopAll();
    m_->fresh(targets, count);
    m_->f = nullptr;
}

void HostMeleeWebLines::end(const MeleeWebFrame& f) {
    m_->f = &f;
    m_->stopAll();
    m_->f = nullptr;
}

bool HostMeleeWebLines::live() const { return m_->live; }

void HostMeleeWebLines::setEvents(std::vector<MeleeWebEvent> events) {
    m_->events = std::move(events);
    m_->fired.assign(m_->events.size(), false);
    m_->last = 0.0f;
}

void HostMeleeWebLines::frame(const MeleeWebFrame& f, bool playing, float clipTime) {
    Impl& m = *m_;
    if (!playing) {
        m.fired.assign(m.events.size(), false);
        m.last = 0.0f;
        return;
    }
    if (clipTime < m.last) m.fired.assign(m.events.size(), false);  // the clip restarted
    m.last = clipTime;
    m.f = &f;
    for (size_t i = 0; i < m.events.size(); ++i) {
        if (m.fired[i] || clipTime < m.events[i].time) continue;
        m.fired[i] = true;
        m.deliver(m.events[i]);
    }
    m.f = nullptr;
}

void HostMeleeWebLines::lineBatch(const MeleeWebFrame& f, float dt) {
    Impl& m = *m_;
    if (m.lines.empty()) return;
    m.f = &f;
    std::vector<wl::WebShooterLine*> v = m.Lines();
    wl::UpdateBatch(v.data(), int32_t(v.size()), dt, m);
    m.purge();
    m.f = nullptr;
}

bool HostMeleeWebLines::dying() const {
    return std::any_of(m_->lines.begin(), m_->lines.end(), [](const auto& l) { return !(l->flags & 2) && l->state == 2; });
}

std::vector<const wl::WebShooterLine*> HostMeleeWebLines::lineList() const {
    std::vector<const wl::WebShooterLine*> v;
    for (const auto& l : m_->lines)
        if (!(l->flags & 2)) v.push_back(l.get());
    return v;
}

uint32_t HostMeleeWebLines::skipped() const { return m_->skipped; }

}  // namespace msm2host
