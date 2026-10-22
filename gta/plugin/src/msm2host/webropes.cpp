#include "actor_events.h"
#include "webropes.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <vector>

#include "coords.h"
#include "msm2/anim_initanim.h"
#include "msm2/ledge.h"
#include "msm2/web_look.h"
#include "msm2/webline_cone.h"

namespace msm2host {

namespace wl = msm2::webline;

namespace {

constexpr uint32_t kRopes = 16;
constexpr uint32_t kSwingConfig = 0x10a0;

[[noreturn]] void unreachable(const char* what) {
    throw std::logic_error(std::string("web ropes: ") + what + " is not reached on the host");
}

std::vector<uint8_t> readFile(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    std::vector<uint8_t> b;
    uint8_t chunk[4096];
    for (size_t n; (n = fread(chunk, 1, sizeof chunk, f)) > 0;) b.insert(b.end(), chunk, chunk + n);
    fclose(f);
    return b;
}

}  // namespace

struct WebRopes::Impl final : wl::RopeCalls, wl::ConeCalls {
    struct Sway {
        const wl::RopeConfig* config;
        uint32_t type;
        wl::SwayBlock block;
    };
    struct Asset {
        uint64_t id;
        wl::RopeConfig config;
    };

    const uint8_t* swing;
    msm2::ledge::RefLookup& entities;
    uint32_t (&rng)[4];
    const msm2::WebLook* look = nullptr;
    World* world = nullptr;
    // The cone instances (0x2ce6290), handle = index + 1; the cone queries' results by handle. MSM2's frame recycle
    // 0x2bf4010 frees every result one frame after it completes, taken or not: a result is kept for the update after
    // its issue only, a later read finds it gone (update() erases it).
    struct ConeInstance {
        bool live = false;
        Cone c;
    };
    ConeInstance cones[kRopes]{};
    struct Query {
        uint32_t frame;
        bool hit;
        RayHit h;
    };
    std::map<uint32_t, Query> queries;
    // Handles from 0x10000 up: never 0 (Create's) nor 0xffff (KillRope's and a consumed handle's), which MSM2's Live
    // 0x2beead0 reads as no query (generation 0).
    uint32_t nextQuery = 0xffff;
    bool swayOn = false;
    wl::SwayBlock swayDefault{};
    std::vector<Asset> assets;  // sized once: sways point into it
    std::vector<Sway> sways;
    wl::RopeManager m{};
    wl::Rope ropes[kRopes]{};
    wl::HeroRope records[kRopes]{};
    uint32_t frame = 0;
    Hand hands[2]{};
    Vec3 actor{}, move{};
    uint32_t macro = 0;

    Impl(const uint8_t* swingConfig, const std::string& path, msm2::ledge::RefLookup& ledges, uint32_t (&state)[4])
        : swing(swingConfig), entities(ledges), rng(state) {
        const std::vector<uint8_t> b = readFile(path);
        size_t o = 0;
        auto take = [&](void* dst, size_t n) {
            if (o + n > b.size()) throw std::runtime_error("short web rope tuning " + path);
            std::memcpy(dst, b.data() + o, n);
            o += n;
        };
        char magic[8];
        take(magic, 8);
        if (std::memcmp(magic, "TSWL0002", 8) != 0) throw std::runtime_error("bad web rope tuning magic " + path);
        uint8_t head[4];
        take(head, 4);
        swayOn = head[0] != 0;
        take(&swayDefault, sizeof swayDefault);
        auto takeSway = [&](const wl::RopeConfig* config) {
            Sway& s = sways.emplace_back(Sway{config, 0, {}});
            take(&s.type, 4);
            take(s.block.f, 8);  // type 0xc5c00b23: the rope update reads only these two
        };
        uint32_t n;
        take(&n, 4);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t offset;
            take(&offset, 4);
            takeSway(reinterpret_cast<const wl::RopeConfig*>(swing + offset));
        }
        uint32_t na;
        take(&na, 4);
        assets.resize(na);
        for (Asset& a : assets) {
            take(&a.id, 8);
            take(&a.config, sizeof a.config);
            takeSway(&a.config);
        }
        if (o != b.size()) throw std::runtime_error("trailing bytes in web rope tuning " + path);

        m.ropes = reinterpret_cast<uint64_t>(ropes);
        m.rope_count = kRopes;
        m.records = reinterpret_cast<uint64_t>(records);
        m.flags = 0xfe;  // dev/webline-3: bit 1 refreshes the slots every frame, bit 0 (the suit flag) clear
        m.up = {0, 1, 0};
        m.up_turn = {0, 0, 0, 1};
        m.delay_timer = -1;
    }

    const Sway& sway(const wl::RopeConfig& c) const {
        for (const Sway& s : sways)
            if (s.config == &c) return s;
        char buf[96];
        snprintf(buf, sizeof buf, "HeroSwingConfig +0x%tx is not a rope config in webline.tswl2",
                 reinterpret_cast<const uint8_t*>(&c) - swing);
        throw std::runtime_error(buf);
    }

    const wl::RopeConfig& Config(uint64_t cfg) override { return *reinterpret_cast<const wl::RopeConfig*>(cfg); }

    // ---- the end cone (0xab39a0's model, joint and collision services)
    ConeInstance& inst(uint32_t splat) {
        if (splat == 0 || splat > kRopes || !cones[splat - 1].live) unreachable("a cone handle without an instance");
        return cones[splat - 1];
    }
    size_t joint(uint32_t hash) const {
        for (size_t i = 0; i < look->cone.joints.size(); i++)
            if (look->cone.joints[i].hash == hash) return i;
        char buf[64];
        snprintf(buf, sizeof buf, "web ropes: the cone model has no joint %08x", hash);
        throw std::runtime_error(buf);
    }
    Vec3 FarEnd(const wl::Rope& r) override { return wl::FarEnd(r, *this); }
    bool Model(uint32_t splat) override { return splat != 0 && splat <= kRopes && cones[splat - 1].live; }
    const Mat4& ModelFrame(uint32_t splat) override { return inst(splat).c.frame; }
    // Instance +0x5c: none of the 0x1e0 bits on the host's cone; they only pick Freeze (0x2cf5b80, render) and,
    // with config +0x175 (kind 5's config only), state 6 over 5 for a detached rope.
    uint32_t ModelFlags(uint32_t) override { return 0; }
    Mat4 Joint(uint32_t splat, uint32_t hash) override { return inst(splat).c.joints[joint(hash)]; }
    void JointFrame(uint32_t splat, uint32_t hash, const Mat4& w) override {
        ConeInstance& c = inst(splat);
        const size_t i = joint(hash);
        wl::EndConeJointFrame(&c.c.joints[i], look->cone.joints[i].descendants, c.c.frame, w);
    }
    // 0x2cf66b0 keeps the instance's scales; the host's cone has scale 1.
    void Place(uint32_t splat, const Mat4& w) override { inst(splat).c.frame = w; }
    void Move(uint32_t splat, const Vec3& p) override { inst(splat).c.frame.r[3] = {p.x, p.y, p.z, 1}; }
    void Freeze(uint32_t) override {}
    void Submit(uint32_t) override {}
    uint32_t Owner(const wl::RopeManager&) override { return 0; }  // the hero is not among the queries' entities
    bool Entity(uint32_t handle) override {
        wl::EntityRef e;
        return Entity(handle, &e);
    }
    Mat4 EntityFrame(uint32_t handle) override {
        wl::EntityRef e;
        if (!Entity(handle, &e)) return {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
        return e.world;
    }
    Vec3 EntityForward(uint32_t handle) override {
        wl::EntityRef e;
        if (!Entity(handle, &e)) return {0, 0, 1};
        const Vec3 f{e.world.r[2].x, e.world.r[2].y, e.world.r[2].z};
        return f * (1.0f / msm2::Len(f));
    }
    bool EntityJoint(uint32_t, int32_t, Mat4*) override { return false; }  // LedgePaths have no joints
    void Retain(wl::RopeManager&, uint32_t) override {}
    // The host's World answers at once (MSM2's queries complete a frame later or more). Live 0x2beead0: the handle's
    // result still exists (a rope that skipped the update after the issue, e.g. its delay ran out, reads a freed one).
    bool Ready(uint32_t query) override { return queries.contains(query); }
    // Coll_GetResult 0x2beea10 -> 0x2bf3110: the handle becomes 0xffff; the result only when it still exists and has a
    // hit (count +0x3a > 0), else null.
    uint64_t Result(uint32_t* query) override {
        const uint32_t q = *query;
        *query = 0xffff;
        const auto it = queries.find(q);
        return it != queries.end() && it->second.hit ? q : 0;
    }
    int32_t HitCount(uint64_t result) override { return queries.at(uint32_t(result)).hit ? 1 : 0; }
    wl::ConeHit Hit(uint64_t result, int32_t index) override {
        const Query& q = queries.at(uint32_t(result));
        wl::ConeHit h;
        if (index < 0 || !q.hit) return h;
        h.point = q.h.pos;
        h.normal = q.h.normal;
        if (q.h.entity && q.h.vehicle) h.entity = gtaHandle(q.h.entity);
        return h;
    }
    // A ray's hit on a GTA vehicle as a rope entity (handle = kGtaEntity | its slot): MSM2's hit carries its actor and the rope's end is kept
    // in that actor's frame (0xab2800 after the end cone's hit, port/webline/manager.cpp), so the web goes and turns with what it hit. With no
    // entity in the hit a web stayed in the air where it had met a car (the user, 2026-10-13: "the webs must go with the car"). Peds keep
    // their own handles (the lines' targets and joints); props are not given one yet.
    static constexpr uint32_t kGtaEntity = 0x7e000000;
    std::vector<int> gtaEntities;
    std::function<int()> grabbed;  // WebRopes::grabbedVehicle
    uint32_t gtaHandle(int entity) {
        for (size_t i = 0; i < gtaEntities.size(); ++i)
            if (gtaEntities[i] == entity) return kGtaEntity | uint32_t(i);
        if (gtaEntities.size() >= 0x10000) gtaEntities.clear();
        gtaEntities.push_back(entity);
        return kGtaEntity | uint32_t(gtaEntities.size() - 1);
    }
    static bool isGta(uint32_t handle) { return (handle & 0xff000000) == kGtaEntity; }
    // The vehicle's frame as this frame's picture has it (World::entityMatrix and entityLead).
    bool gtaFrame(uint32_t handle, Mat4* m) {
        const uint32_t i = handle & 0xffffff;
        if (i >= gtaEntities.size() || !world || !world->entityMatrix(gtaEntities[i], m)) return false;
        const Vec3 lead = world->entityLead(gtaEntities[i]);
        m->r[3].x += lead.x, m->r[3].y += lead.y, m->r[3].z += lead.z;
        return true;
    }
    uint32_t query(const wl::ConeQuery& q, bool hit, const RayHit& h) {
        queries[++nextQuery] = {frame, q.enabled && hit, h};
        return nextQuery;
    }
    // [ours] A line to an entity (a web line fire's or throw's, a melee move's: f984 1, the far entity resolves) asks MSM2's collision for hits on that entity ALONE (the
    // query's entity list with flag1, port/webline/cone.cpp EndConeQuery), so the ground and the walls behind the target cannot take the end. The host's World has the map and
    // the vehicle boxes and no geometry of a ped, so such a query answers the vehicle the throw holds (grabbedVehicle), else no hit: MSM2's miss, "keep the target point"
    // (docs/re/webline.md, the end cone's state 3), which leaves the end on the line's own point on the entity (a ped's bounds centre or joint, the vehicle's origin) and following
    // it. Before, the sweep through the ped's centre (2 m past it) met the ground whenever the line pointed steeply down (a ped within about 2 m, or a hero above it: the grab from the
    // air), captured the end there with no entity, and the end stayed on the ground while the ped was swung round (the user, 2026-10-15).
    bool onTarget(const wl::ConeQuery& q, bool hit, const RayHit& h) const {
        if (!hit || !q.flag1) return hit;
        const uint32_t target = q.entities[0];
        if (!h.vehicle || !h.entity) return false;
        if (isGta(target)) return (target & 0xffffff) < gtaEntities.size() && gtaEntities[target & 0xffffff] == h.entity;
        return grabbed && h.entity == grabbed();
    }
    uint32_t Sweep(const wl::ConeQuery& q, const Vec3& a, const Vec3& b, float radius) override {
        RayHit h{};
        if (!world) unreachable("a rope's collision query before assets() gave the World");
        const bool hit = onTarget(q, world->sweep(a, b, radius, h), h);
        return query(q, hit, h);
    }
    uint32_t Ray(const wl::ConeQuery& q, const Vec3& a, const Vec3& b) override {
        RayHit h{};
        if (!world) unreachable("a rope's collision query before assets() gave the World");
        const bool hit = onTarget(q, world->ray(a, b, h), h);
        return query(q, hit, h);
    }
    uint32_t Random() override { return msm2::anim::Xorshift128(rng); }
    void Impact(const wl::RopeManager&, const wl::Rope&, const Mat4&) override {}
    wl::HeroRope& Record(const wl::RopeManager&, uint16_t index) override {
        if (index >= kRopes) unreachable("a rope index past the pool");
        return records[index];
    }
    uint32_t FrameClock() override { return frame; }
    void RefreshSlots(wl::RopeManager& mgr) override {
        mgr.stamp = frame;
        for (int i = 0; i < 2; i++) {
            mgr.web_start[i] = hands[i].webStart;
            mgr.gun_attach[i] = hands[i].gunAttach;
            mgr.web_attach[i] = hands[i].webAttach;
            mgr.web_end[i] = hands[i].webEnd;
        }
    }
    uint8_t OwnerKind() override { return 0; }  // dev/webline-3: [[mgr+0x10]]+0x5f is 0 on every rope update
    // The host's entities are the LedgePaths (handle = index + 1); the entity's transform is its curve xform
    // (0x34d2d20), so pos (entity +0x30) is its row 3 and the kind byte (+0x5f) the top byte of +0x5c.
    bool Entity(uint32_t handle, wl::EntityRef* e) override {
        if (isGta(handle)) {
            Mat4 m;
            if (!gtaFrame(handle, &m)) return false;
            e->present = true;
            e->kind = 0;
            e->world = m;
            e->pos = {m.r[3].x, m.r[3].y, m.r[3].z};
            return true;
        }
        Vec3 jointOffset;
        const msm2::ledge::CurveXform* x = entities.resolve(handle, &jointOffset);
        if (!x) return false;
        e->present = true;
        e->kind = uint8_t(x->f5c >> 24);
        e->world = x->m;
        e->pos = {x->m.r[3].x, x->m.r[3].y, x->m.r[3].z};
        return true;
    }
    bool EntityJoint(uint32_t handle, uint32_t joint, Mat4* model, Mat4* object) override { return !isGta(handle) && entities.joint(handle, joint, model, object); }  // LedgePaths have none; a ped does
    void Splat(wl::RopeManager& mgr, wl::Rope& r, float) override { wl::UpdateEndCone(mgr, r, *this); }
    void EventRope(wl::RopeManager& mgr, wl::Rope& r) override { wl::TrackEventRope(mgr, r, *this, *this); }
    Mat4 HitJoint(uint32_t, int32_t) override { unreachable("a hit entity's joint (the World's hits have no entity)"); }
    bool Instance(uint32_t) override { return false; }
    void PlaceEffect(wl::Rope&) override { unreachable("the +0x10 effect"); }
    bool Velocity(Vec3* v) override {
        *v = move;
        return true;
    }
    Vec3 ActorPosition() override { return actor; }
    bool SwayOn() override { return swayOn; }
    const wl::SwayBlock* SwayGlobal() override { return nullptr; }
    const wl::SwayBlock& SwayDefault() override { return swayDefault; }
    bool SwayAssetType(const wl::RopeConfig& c, uint32_t* type) override {
        *type = sway(c).type;
        return true;
    }
    const wl::SwayBlock& SwayAsset(const wl::RopeConfig& c) override { return sway(c).block; }
    bool SuitFlag() override { return false; }
    bool ForceStrands() override { return false; }
    uint64_t KindConfig(int32_t kind) override {
        switch (kind) {
            case 2: return reinterpret_cast<uint64_t>(swing + 0x280);
            case 3:
            case 4: return reinterpret_cast<uint64_t>(swing + 0x448);
            case 5: return reinterpret_cast<uint64_t>(swing + 0x610);
            case 6: return reinterpret_cast<uint64_t>(swing + 0x9a0);
            // HeroMacroState [hero+0xa8] vf+0x60(0x200), then (0x400).
            default:
                if (macro & 0x200) return reinterpret_cast<uint64_t>(swing + 0x610);
                if (macro & 0x400) return reinterpret_cast<uint64_t>(swing + 0x448);
                return reinterpret_cast<uint64_t>(swing + 0x280);
        }
    }
    uint32_t TubeInstance(const wl::RopeManager&) override { return 0; }
    uint32_t CapInstance(const wl::RopeManager&) override { unreachable("the cap asset"); }
    // 0x2ce6290 at the create: the cone model in its bind pose (Empty(0)) at the hero.
    uint32_t SplatInstance(const wl::RopeManager&, int64_t) override {
        for (uint32_t i = 0; i < kRopes; i++) {
            if (cones[i].live) continue;
            cones[i].live = true;
            cones[i].c.frame = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {actor.x, actor.y, actor.z, 1}}};
            cones[i].c.joints.resize(look->cone.joints.size());
            for (size_t j = 0; j < look->cone.joints.size(); j++)
                cones[i].c.joints[j] = look->coneBind.Joint(look->cone.joints[j].hash);
            return i + 1;
        }
        unreachable("a cone instance past the pool");
    }
    uint32_t SoundEntity(const wl::RopeManager&) override { return 0; }
    uint32_t StrandInstance(const wl::RopeManager&) override { unreachable("the strands"); }
    bool SplatJoint(uint32_t splat, Vec3* t) override {
        const Mat4 j = Joint(splat, wl::ConeBaseJoint);
        *t = {j.r[3].x, j.r[3].y, j.r[3].z};
        return true;
    }
    void Fade(uint32_t, float) override { unreachable("an effect instance"); }
    uint64_t DissolveSound(const wl::RopeConfig&) override { return 0; }
    bool UpSource(Vec3* up) override {
        *up = {0, 1, 0};
        return true;
    }
    void Callback(wl::RopeManager&, wl::Rope&) override { unreachable("a rope callback"); }
    void Submit(wl::RopeManager&) override {}
    void FreeInstances(wl::Rope& r, wl::HeroRope&) override {
        if (r.splat) inst(r.splat).live = false;
    }
    // HeroRopeImpactEvent at the far end (0x2a3eea0; the impact's material and actor are not hosted: 0).
    void Arrived(const wl::Rope& r) override { sendActorEventAt(0xae47a594, r.far_world.x, r.far_world.y, r.far_world.z)[0x144] = 1; }
    // The rope update's effects (0xab1abd): a rope just shot (flags 0x40, not flags2 bit 1) sends the rope manager's
    // actor (the hero) HeroRopeFiredEvent 0xef6e3c2a; the splat and transforms are the drawer's.
    void Effects(wl::Rope& r) override {
        if ((r.flags & 0x40) && !(r.flags2 & 2)) sendActorEvent(0xef6e3c2a);
    }
};

WebRopes::WebRopes(const uint8_t* swingConfig, const std::string& tuningPath, msm2::ledge::RefLookup& ledges,
                   uint32_t (&rng)[4])
    : m_(std::make_unique<Impl>(swingConfig, tuningPath, ledges, rng)) {}

void WebRopes::assets(const msm2::WebLook& look, World& world) {
    m_->look = &look;
    m_->world = &world;
    const uint32_t knots = uint32_t(look.knotModels.size());
    std::memcpy(m_->m.render_block[0] + 0xa0, &knots, 4);
    m_->m.splat_asset[0] = int64_t(look.coneAssetId | (1ull << 63));  // negative: loaded
}

void WebRopes::grabbedVehicle(std::function<int()> vehicle) { m_->grabbed = std::move(vehicle); }

const WebRopes::Cone* WebRopes::cone(uint32_t splat) const {
    if (splat == 0 || splat > kRopes || !m_->cones[splat - 1].live) return nullptr;
    return &m_->cones[splat - 1].c;
}

WebRopes::~WebRopes() = default;

uint64_t WebRopes::config(uint32_t offset) const {
    if (offset + sizeof(wl::RopeConfig) > kSwingConfig) unreachable("a rope config outside HeroSwingConfig");
    return reinterpret_cast<uint64_t>(m_->swing + offset);
}

uint64_t WebRopes::asset(uint64_t id) const {
    for (const Impl::Asset& a : m_->assets)
        if (a.id == id) return reinterpret_cast<uint64_t>(&a.config);
    char buf[96];
    snprintf(buf, sizeof buf, "web ropes: RopeConfig asset %016llx not in webline.tswl2", (unsigned long long)id);
    throw std::runtime_error(buf);
}

bool WebRopes::entity(uint32_t handle) const {
    if (Impl::isGta(handle)) {
        Mat4 m;
        return m_->gtaFrame(handle, &m);
    }
    Vec3 jointOffset;
    return m_->entities.resolve(handle, &jointOffset) != nullptr;
}

bool WebRopes::acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t config, uint32_t user, uint32_t f984) {
    return wl::Acquire(m_->m, handle, kind, slot, config, user, f984, *m_);
}
void WebRopes::farEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local) {
    wl::SetFarEntity(m_->m, handle, entity, p, local, *m_);
}
void WebRopes::farPoint(uint32_t handle, const Vec3& p) { wl::SetFarPoint(m_->m, handle, p); }
void WebRopes::farJoint(uint32_t handle, uint32_t entity, uint32_t joint) {
    wl::SetFarJoint(m_->m, handle, entity, joint);
}
void WebRopes::slot(uint32_t handle, int32_t slot) { wl::SetSlot(m_->m, handle, slot, *m_); }
void WebRopes::release(uint32_t* handle, bool now, bool keep) { wl::ReleaseHandle(m_->m, handle, now, keep, *m_); }
wl::Rope* WebRopes::lookup(uint32_t handle) { return wl::Lookup(m_->m, handle); }
void WebRopes::releaseAfter(const uint32_t* handle, float t) { wl::ReleaseAfter(m_->m, handle, t); }
void WebRopes::singleHand(uint32_t handle) { wl::SingleHand(m_->m, handle, *m_); }
void WebRopes::twoHands(uint32_t handle) { wl::TwoHands(m_->m, handle, *m_); }
void WebRopes::grabTime(uint32_t handle, float t) { wl::SetGrabTime(m_->m, handle, t, *m_); }
void WebRopes::delayRelease(uint32_t h0, uint32_t h1, float t) { wl::DelayRelease(m_->m, h0, h1, t, *m_); }
void WebRopes::releaseDelayed() { wl::ReleaseDelayed(m_->m, *m_); }
void WebRopes::takeDelayed(uint32_t* h0, uint32_t* h1) { wl::TakeDelayed(m_->m, h0, h1); }

void WebRopes::hero(const Vec3& actor, const Vec3& move, uint32_t macro) {
    m_->actor = actor;
    m_->move = move;
    m_->macro = macro;
}

void WebRopes::ropeAttach(int32_t hand, float autoRelease, uint64_t config) {
    wl::RopeAttachEvent(m_->m, hand, autoRelease, config, *m_);
}
void WebRopes::ropeRelease(int32_t hand) { wl::RopeReleaseEvent(m_->m, hand, *m_); }

const WebRopes::Hand& WebRopes::lastHand(int i) const { return m_->hands[i & 1]; }

void WebRopes::update(const Hand (&hands)[2], float dt) {
    m_->hands[0] = hands[0];
    m_->hands[1] = hands[1];
    ++m_->frame;
    std::erase_if(m_->queries, [&](const auto& q) { return q.second.frame + 2 <= m_->frame; });
    wl::UpdateManager(m_->m, dt, *m_);
}

bool WebRopes::releasing() const {
    if (m_->m.release_handle != 0 || m_->m.delay_timer > 0.0f) return true;
    for (const wl::Rope& r : m_->ropes)
        if ((r.flags & 1) && r.kind != 0 && (r.flags & 2)) return true;
    return false;
}

WebRopes::Span WebRopes::ropes() const { return {m_->ropes, m_->ropes + kRopes}; }

}  // namespace msm2host
