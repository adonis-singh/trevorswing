#include "rangedtarget.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <cstring>
#include <deque>
#include <unordered_map>

#include "coords.h"
#include "msm2/ranged_target.h"
#include "msm2/ranged_target_config.h"

namespace msm2host {

namespace rt = msm2::rt;

namespace {
// ClassInfo RVAs of the components the pipeline looks up (port/rangedtarget/candidates.cpp, types.cpp).
constexpr uint32_t kTargetData = 0xc24ffc0, kWam = 0xb2173d0, kHealth = 0xc21e6b0, kMover = 0xc22b320, kHitReact = 0xadf08f0;
// The location kind of a TargetData body entry the host gives a ped (hash AimAssistAutoTargetLocationTargetLocation, 0x10e8cf0's second kind).
constexpr uint32_t kLocationKind = 0x1e50cd41;
// TargetData flags of a bot as HostWam gives its WAMTarget (docs/re/wam-targets.md): kBot | kThrowable | kHeadTrackTarget.
constexpr uint32_t kPedTargetData = 0x840002;
constexpr float kPedRadius = 0.35f;       // the mover's capsule radius (MoverStandard +0x78)
constexpr float kBoundsRadius = 0.5f;     // Entity_WorldBounds' radius factor (transform +0x4c)
constexpr size_t kColliderSize = 0x2bbf0, kAimSize = 0xcab0, kCacheSize = 0x300, kSlot = 0x568;
// The view volume of the rebuilt projection: any plausible near / far, the pipeline only tests 0 < depth < 1.
constexpr float kNear = 0.1f, kFar = 1000.0f;

template <class T> T get(const uint8_t* p, size_t off) { return rt::rd<T>(p, off); }
template <class T> void put(uint8_t* p, size_t off, T v) { rt::wr<T>(p, off, v); }
Vec3 pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }
Vec3 add(const Vec3& a, const Vec3& b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 scaled(const Vec3& a, float s) { return {a.x * s, a.y * s, a.z * s}; }

// The 4x4 inverse by cofactors (the camera object keeps the inverse projection for the unprojection of stage 4).
bool Invert(const float m[16], float out[16]) {
    float inv[16];
    inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
    const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
    if (det == 0.0f) return false;
    for (int i = 0; i < 16; ++i) out[i] = inv[i] / det;
    return true;
}
}  // namespace

// A GTA ped (or the hero) as the pipeline sees an actor: the actor record, its transform and the components it owns. A component is the address of its raw bytes (MSM2's
// layout at the offsets the ports read); the engine ids of actors and components are those addresses.
struct RtActor {
    alignas(16) uint8_t raw[0x100]{};   // +0 transform, +8 / +0xc the handle words
    alignas(16) uint8_t xf[0x100]{};    // rows (right, up, forward, position), +0x40 local bounds centre, +0x4c radius factor, +0x5f, +0x70 scale
    alignas(16) uint8_t td[0x400]{}, body[0x100]{}, loc[0x100]{}, joint[0x100]{}, wam[0x400]{}, health[0x400]{}, mover[0x800]{}, hitReact[0x400]{};
    uint32_t handle = 0;
    int entity = 0;      // the GTA ped (0: the hero)
    uint64_t seen = 0;   // the update that last listed it
    bool hero = false;
    std::unordered_map<uint32_t, uint8_t*> comps;
};

struct HostRangedTarget::Impl final : rt::Engine {
    explicit Impl(const msm2::assets::Archives& archives, float reachScale) : selection(rt::LoadSelection(archives)) {
        // SharedHeroConfig's HeroMoverConfig (0x107dbf0): the collider's default sweep radius is its DefaultBodySize.BodyRadius x 0.75.
        const msm2::assets::Config mover = msm2::assets::LoadConfig(archives, "configs/heromoverconfig_firsthero/heromoverconfig_firsthero.config");
        const msm2::assets::ConfigNode* size = mover.content.find("DefaultBodySize");
        const msm2::assets::ConfigNode* radius = size ? size->find("BodyRadius") : nullptr;
        if (!radius) throw std::runtime_error("ranged target: HeroMoverConfig without DefaultBodySize.BodyRadius");
        put<float>(moverConfig, 0x70, radius->f32());
        scaleReach(selection.bytes.data(), reachScale);
        userConfig.assign(0xd0 + selection.bytes.size(), 0);
        std::memcpy(userConfig.data() + 0xd0, selection.bytes.data(), selection.bytes.size());
        reset();
    }

    // [ours] `scale` (kWebStrikeReachScale) on the web strike's pick range (TargetSelection's DefaultRangesXZ +0x08 and DefaultRangesY +0x48: WebStrikeRange at +0xc of each,
    // docs/re/ranged-target.md). The pick of type 2 (the traversal strike) is bound by DefaultRange (GadgetRange is unauthored) and is left alone: webstrike_host shows the
    // unaware ped past 30 m taken by the traversal strike all the same (the line fire's type 1 target), and DefaultRange also bounds the shot's pick (type 0).
    static void scaleReach(uint8_t* sel, float scale) {
        for (const size_t ranges : {size_t(0x8), size_t(0x48)}) {
            float web;
            std::memcpy(&web, sel + ranges + 0xc, 4);
            if (web > 0.0f) web *= scale;
            std::memcpy(sel + ranges + 0xc, &web, 4);
        }
    }

    rt::SelectionConfig selection;
    std::vector<uint8_t> userConfig;  // the user config object: the selection at +0xd0 (0x107df10's answer)
    std::vector<uint8_t> processor, collider, aim, cache;
    alignas(16) uint8_t opaque[0x100]{};  // ids of objects the pipeline only passes back (transition, buttons, queries, macro, movers, camera, finisher)
    alignas(16) uint8_t classified[0x100]{}, input[0x100]{}, aimSet[0x400]{}, aimCurrent[0x100]{}, camObject[0x500]{}, camMatrix[0x40]{}, identity[0x40]{};
    rt::PickGlobals globals;
    const Frame* f = nullptr;
    double now = 0, inputNow = 0;
    float dt = 0;
    uint64_t updates = 0, colliderFrame = 0;
    std::unordered_map<uint32_t, std::unique_ptr<RtActor>> actors;  // by actor handle
    std::unordered_map<uint32_t, uint8_t*> comps;                 // by component handle
    uint32_t nextComp = 0x1000;
    std::unordered_map<uint32_t, uint8_t> procMap, colMap;        // the handle maps at processor +0x80 and collider +0x2b590 (values are indices)
    std::bitset<0x80> slotUsed;
    std::vector<uint8_t> halo;                                    // the first halo query's results: 8-byte entries {TargetData handle, 0}
    int32_t haloCount = 0;

    // ---- construction
    void reset() {
        processor.assign(rt::kProcessorSize, 0);
        collider.assign(kColliderSize, 0);
        aim.assign(kAimSize, 0);
        cache.assign(kCacheSize, 0);
        actors.clear(), comps.clear(), procMap.clear(), colMap.clear(), slotUsed.reset(), halo.clear(), haloCount = 0;
        nextComp = 0x1000;
        std::memset(identity, 0, sizeof identity);
        for (int i = 0; i < 4; ++i) put<float>(identity, 0x14 * i, 1.0f);
        uint8_t* c = cache.data();
        put<uint64_t>(c, 0x48, uint64_t(opaque + 0x00));   // HeroTransitionManager
        put<uint64_t>(c, 0x68, uint64_t(opaque + 0x10));   // HeroButtonCache
        put<uint64_t>(c, 0x78, uint64_t(opaque + 0x20));   // the halo-query holder
        put<uint64_t>(c, 0xa8, uint64_t(opaque + 0x30));   // HeroMacroState
        put<uint64_t>(c, 0xb8, uint64_t(opaque + 0x00));
        put<uint64_t>(c, 0xf0, uint64_t(opaque + 0x40));   // HeroMoverManager
        put<uint64_t>(c, 0x108, uint64_t(opaque + 0x50));  // HeroCameraManager
        put<uint64_t>(c, 0x128, uint64_t(aim.data()));
        put<uint64_t>(c, 0x130, uint64_t(collider.data()));
        put<uint64_t>(c, 0x148, uint64_t(classified));
        put<uint64_t>(c, 0x1a0, uint64_t(opaque + 0x60));  // the finisher object
        put<uint64_t>(c, 0x1a8, uint64_t(input));
        put<uint64_t>(aim.data(), 0x48, uint64_t(c));
        put<uint64_t>(collider.data(), 0x48, uint64_t(c));
        jobs.clear(), groupClear.reset();
        nextJob = 1;
        uint8_t* p = processor.data();
        put<uint64_t>(p, 0x48, 0);
        rt::InitProcessor(p, c, *this);
        for (uint32_t k = 0; k < 8; ++k) put<uint32_t>(p, 0x58 + 4 * k, 0x100 + k);  // the eight halo query handles
        updates = 0;
    }

    // ---- the world
    RtActor* newActor(uint32_t handle, float boundsY) {
        auto a = std::make_unique<RtActor>();
        a->handle = handle;
        put<uint64_t>(a->raw, 0, uint64_t(a->xf));
        put<uint16_t>(a->raw, 8, uint16_t(handle >> 20));
        put<uint32_t>(a->raw, 0xc, handle & 0xfffff);
        put<float>(a->xf, 0x44, boundsY);
        put<float>(a->xf, 0x4c, kBoundsRadius);
        for (size_t k : {0x70, 0x74, 0x78}) put<float>(a->xf, k, 1.0f);
        a->xf[0x5f] = 1;
        return actors.emplace(handle, std::move(a)).first->second.get();
    }
    uint32_t newComp(RtActor& a, uint32_t cls, uint8_t* raw) {
        const uint32_t h = nextComp++;
        put<uint32_t>(raw, 0x1c, h);
        put<uint64_t>(raw, 0x10, uint64_t(a.raw));
        comps[h] = raw;
        a.comps[cls] = raw;
        return h;
    }
    static void placeTransform(RtActor& a, const Mat4& m) {
        for (int r = 0; r < 4; ++r) put<Vec3>(a.xf, 0x10 * r, {m.r[r].x, m.r[r].y, m.r[r].z});
        put<float>(a.xf, 0x30 + 12, 1.0f);
    }
    RtActor* hero() {
        for (auto& [h, a] : actors)
            if (a->hero) return a.get();
        return nullptr;
    }
    // The peds of the frame become actors with their components; the hero is one too.
    void syncActors() {
        ++updates;
        RtActor* h = hero();
        if (!h) {
            h = newActor(f->heroHandle, 0.88f);
            h->hero = true;
            put<uint64_t>(processor.data(), 0x10, uint64_t(h->raw));
            put<uint64_t>(collider.data(), 0x10, uint64_t(h->raw));
        }
        h->seen = updates;
        placeTransform(*h, f->hero);
        halo.clear();
        haloCount = 0;
        for (const Ped& p : f->peds) {
            if (!p.handle) continue;
            RtActor* a;
            const auto it = actors.find(p.handle);
            if (it == actors.end()) {
                a = newActor(p.handle, p.boundsY);
                a->body[0x58] = 1;  // one location (the u32 at +0x58)
                put<uint64_t>(a->td, 0x178, uint64_t(a->body));
                put<uint32_t>(a->td, 0x4c, kPedTargetData);
                newComp(*a, kTargetData, a->td);
                const uint32_t healthH = newComp(*a, kHealth, a->health);
                newComp(*a, kWam, a->wam);
                put<uint32_t>(a->wam, 0x54, healthH);
                newComp(*a, kMover, a->mover);
                put<float>(a->mover, 0x78, kPedRadius);
                newComp(*a, kHitReact, a->hitReact);
                // the one TargetLocation: a usable-from-any-angle point (half angle 180), no reach limit, weight 1, joint 0
                put<float>(a->loc, 0xc, 180.0f);
                put<float>(a->loc, 0x10, 0.0f);
                put<float>(a->loc, 0x14, 1.0f);
                a->loc[0x20] = 0;
            } else {
                a = it->second.get();
            }
            a->seen = updates;
            a->entity = p.entity;
            placeTransform(*a, p.m);
            put<float>(a->xf, 0x44, p.boundsY);
            a->health[0x50] = p.dead;
            put<uint32_t>(a->wam, 0x108, p.targetFlags);
            const Vec3 center = add(pos(p.m), scaled({p.m.r[1].x, p.m.r[1].y, p.m.r[1].z}, p.boundsY));
            put<float>(a->joint, 0xc + 0x00, 1.0f), put<float>(a->joint, 0xc + 0x14, 1.0f), put<float>(a->joint, 0xc + 0x28, 1.0f), put<float>(a->joint, 0xc + 0x3c, 1.0f);
            put<Vec3>(a->joint, 0xc + 0x30, center);
            if (!p.rider) {
                const uint32_t entry[2] = {get<uint32_t>(a->td, 0x1c), 0};
                const auto* b = reinterpret_cast<const uint8_t*>(entry);
                halo.insert(halo.end(), b, b + 8);
                ++haloCount;
            }
        }
        // actors of peds that left the list stay two updates (their handles may still be asked for), then go
        for (auto it = actors.begin(); it != actors.end();) {
            if (it->second->seen + 2 < updates) {
                for (const auto& [cls, raw] : it->second->comps) comps.erase(get<uint32_t>(raw, 0x1c));
                it = actors.erase(it);
            } else {
                ++it;
            }
        }
    }

    // The camera object (0x2c97530): the view-projection at +0x100 (row i: the coefficients of input i for px, py, pz, w), its inverse at +0x200, the aspect at +0x41c.
    void buildCamera() {
        const Mat4& c = f->camera;
        const Vec3 R = row(c, 0), U = row(c, 1), F = row(c, 2), C = pos(c);
        const float xs = 1.0f / std::tan(f->cameraFov * 0.5f), ys = xs * (16.0f / 9.0f);
        const float a = kFar / (kFar - kNear), b = -kFar * kNear / (kFar - kNear);
        float m[16];
        const float r[3] = {R.x, R.y, R.z}, u[3] = {U.x, U.y, U.z}, fw[3] = {F.x, F.y, F.z};
        for (int i = 0; i < 3; ++i) {  // input row i (x, y, z); columns px, py, pz, w
            m[4 * i + 0] = xs * r[i];
            m[4 * i + 1] = ys * u[i];
            m[4 * i + 2] = a * fw[i];
            m[4 * i + 3] = fw[i];
        }
        m[12] = -xs * dot(R, C);
        m[13] = -ys * dot(U, C);
        m[14] = -a * dot(F, C) + b;
        m[15] = -dot(F, C);
        std::memcpy(camObject + 0x100, m, sizeof m);
        float inv[16] = {};
        if (Invert(m, inv)) std::memcpy(camObject + 0x200, inv, sizeof inv);
        put<float>(camObject, 0x41c, 16.0f / 9.0f);
        for (int r = 0; r < 4; ++r) {
            const Vec3 v = r == 0 ? R : r == 1 ? U : r == 2 ? F : C;
            put<Vec3>(camMatrix, 0x10 * r, v);
            put<float>(camMatrix, 0x10 * r + 12, r == 3 ? 1.0f : 0.0f);
        }
    }

    // ---- the collider: MSM2's passes over the host's world (port/rangedtarget/collider.cpp). At the end of an update the collider's batch 0x10d1ce0 (the cached frame
    // 0x10d7950, the first issue pass 0x10d2f80) and its job 0x10d76e0 (the second pass 0x10d3d60) issue the checks of the slots requested this frame; the resolver's batch
    // 0x10d26e0 at the start of the next update turns them into the bytes the processor reads (request bits 1 / 2 / 4 / 8 -> +0x95 / +0xb5 / +0xd5 / +0xf5, 0x10 -> +0x115,
    // 0x20 -> +0x135, 0x2000 -> +0x75). The host's own, each a STAND-IN:
    //   - a job is a World sweep or ray run when it is issued (MSM2's run after the frame); the CollRequest presets (3, 1, 10) and the collider's filter are the World's
    //     (map collision and vehicle boxes), so no job hits an actor (CollHitActor 0: a hit counts as clear only beyond the target, 0x10d6a70);
    //   - the swing collider's frame (0xf2ad20) is the hero's transform (its three shifted modes need the macro state, which is not hosted: MacroBits false);
    //   - the head joint of the camera's line is GTA's head bone (World::pedBone igLoc_head), the bounds centre without one;
    //   - the joint groups (request bits 0x40 / 0x80: 0x10d46a0 and its sweeps per joint are not ported): the masks +0x140 / +0x250 get bit 0 (the one location) when a
    //     ray from the camera to the target's bounds centre is clear;
    //   - the visible fraction +0x55c (bit 0x8000) stays 0: the peds' transforms are of kind 1 (+0x5f, the ports' "no joints" path), which MSM2 does not ask the camera for;
    //   - the slot allocator and the handle map are the host's; a slot not requested for three updates is freed.
    struct Job {
        bool hit = false;
        Vec3 pos{};
    };
    std::unordered_map<uint32_t, Job> jobs;  // by job handle, from their issue to the next resolve
    uint32_t nextJob = 1;
    uint64_t usedBits[2]{};                  // the allocator's bitmap as 0x10d26e0 reads it (bit 63 of a word its first slot)
    std::bitset<0x80> groupClear;            // the joint groups' answer of each slot, from its issue
    alignas(16) uint8_t moverConfig[0x80]{}; // HeroMoverConfig: DefaultBodySize.BodyRadius at +0x70 (the install's)

    bool clear(const Vec3& a, const Vec3& b) const {
        if (!f->world) return true;
        RayHit hit{};
        return !f->world->ray(a, b, hit);
    }
    Vec3 boundsCentre(const RtActor& a) const { return get<Vec3>(a.joint, 0xc + 0x30); }
    uint32_t issue(bool hit, const Vec3& at) {
        const uint32_t handle = nextJob;
        nextJob = nextJob == 0xffffffffu ? 1 : nextJob + 1;
        jobs[handle] = {hit, at};
        return handle;
    }
    void resolveCollider() {
        uint8_t* c = collider.data();
        usedBits[0] = usedBits[1] = 0;
        for (size_t k = 0; k < 0x80; ++k)
            if (slotUsed[k]) usedBits[k >> 6] |= 0x8000000000000000ull >> (k & 63);
        put<uint64_t>(c, 0x2bad0, uint64_t(usedBits));
        put<int32_t>(c, 0x2bae0, 0x7f);
        rt::ResolveColliderSlots(c, *this);
        jobs.clear();
        for (size_t k = 0; k < 0x80; ++k) {
            if (!slotUsed[k]) continue;
            uint8_t* S = c + 0x58 + k * kSlot;
            const uint32_t flags = get<uint32_t>(S, 8);
            if (flags & 0x40) put<uint64_t>(S, 0x140, groupClear[k] ? 1u : 0u);
            if (flags & 0x80) put<uint64_t>(S, 0x250, groupClear[k] ? 1u : 0u);
            if (uint32_t(colliderFrame) - get<uint32_t>(S, 0) > 3) {  // stale: freed
                colMap.erase(get<uint32_t>(S, 0xc));
                slotUsed.reset(k);
                std::memset(S, 0, kSlot);
            }
        }
    }
    void issueCollider() {
        uint8_t* c = collider.data();
        c[0x2bbe8] ^= 1;  // 0x10d1ce0
        rt::UpdateColliderFrame(c, *this);
        // the joint groups' bits stay with the host (above)
        const Vec3 cam = pos(f->camera);
        uint32_t groups[0x80] = {};
        for (size_t k = 0; k < 0x80; ++k) {
            uint8_t* S = c + 0x58 + k * kSlot;
            if (!slotUsed[k] || get<uint32_t>(S, 0) != uint32_t(colliderFrame)) continue;
            groups[k] = get<uint32_t>(S, 4) & 0xc0;
            if (!groups[k]) continue;
            put<uint32_t>(S, 4, get<uint32_t>(S, 4) & ~0xc0u);
            const auto it = actors.find(get<uint32_t>(S, 0xc));
            groupClear[k] = it != actors.end() && clear(cam, boundsCentre(*it->second));
        }
        rt::IssueDirectPaths(c, *this);
        rt::IssueCameraChecks(c, *this);
        for (size_t k = 0; k < 0x80; ++k)
            if (groups[k]) put<uint32_t>(c, 0x58 + k * kSlot + 4, get<uint32_t>(c, 0x58 + k * kSlot + 4) | groups[k]);
    }

    void update() {
        now = f->now, inputNow = f->inputNow, dt = f->dt;
        ++colliderFrame;
        put<uint64_t>(cache.data(), 0xf8, uint64_t(f->mover));
        syncActors();
        buildCamera();
        resolveCollider();  // the resolver's batch A: the last update's checks, and the frame counter
        if (processor[0x9fda] & 8) rt::Occlusion(processor.data(), *this);  // the processor's batch A 0x10d83b0, gated on the pipeline's bit: the previous frame's query list
        rt::AimUpdate(aim.data(), dt, *this);
        issueCollider();
    }

    // ---- rt::Engine: actors and components
    uint64_t ActorFromHandle(uint32_t h) override {
        const auto it = h ? actors.find(h) : actors.end();
        return it == actors.end() ? 0 : uint64_t(it->second->raw);
    }
    uint64_t ComponentFromHandle(uint32_t h) override {
        const auto it = h ? comps.find(h) : comps.end();
        return it == comps.end() ? 0 : uint64_t(it->second);
    }
    bool ComponentFlags(uint64_t c, uint32_t mask) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c), 0x98) & mask; }
    Vec3 ActorPosition(uint64_t a) override { return get<Vec3>(get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0), 0x30); }
    float ComponentRadius(uint64_t c) override { return get<float>(reinterpret_cast<const uint8_t*>(c), 0x78); }
    uint64_t FindComponent(uint64_t a, uint32_t cls) override {
        const uint8_t* raw = reinterpret_cast<const uint8_t*>(a);
        const auto ac = actors.find(handleOf(raw));
        if (ac == actors.end()) return 0;
        const auto it = ac->second->comps.find(cls);
        return it == ac->second->comps.end() ? 0 : uint64_t(it->second);
    }
    static uint32_t handleOf(const uint8_t* raw) { return uint32_t(get<uint16_t>(raw, 8) & 0x7ffu) << 20 | (get<uint32_t>(raw, 0xc) & 0xfffffu); }
    bool InvestigateGate(uint64_t) override { return false; }
    bool RangedModifierEnabled(uint64_t) override { return false; }
    bool HitReactAccepts(uint64_t) override { return true; }  // a ped has a HitReactGame (25/25 true, docs/re/wam-targets.md)
    uint64_t ActorAttached(uint64_t) override { return 0; }
    uint32_t ActorHandle(uint64_t a) override { return handleOf(reinterpret_cast<const uint8_t*>(a)); }
    uint32_t ComponentWord1c(uint64_t c) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c), 0x1c); }
    uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c), off); }
    uint64_t ComponentQword(uint64_t c, uint32_t off) override { return get<uint64_t>(reinterpret_cast<const uint8_t*>(c), off); }
    const uint8_t* ComponentData(uint64_t c, uint32_t off) override { return reinterpret_cast<const uint8_t*>(c) + off; }
    uint32_t ComponentFlagWords(uint64_t c) override {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(c);
        return get<uint32_t>(b, 0x10c) | get<uint32_t>(b, 0x108);
    }
    rt::TargetDataView TargetDataOf(uint64_t c) override {
        const uint8_t* t = reinterpret_cast<const uint8_t*>(c);
        return {get<uint64_t>(t, 0x10), get<uint32_t>(t, 0x4c), get<uint32_t>(t, 0x1c), get<uint64_t>(t, 0x178) != 0, true};
    }
    bool AwarenessVisible(uint64_t, uint64_t) override { return true; }
    rt::ActorFront ActorFrontOf(uint64_t a) override {
        const uint8_t* x = get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0);
        if (!x) return {false, 0, 0, 0, 0};
        return {true, get<float>(x, 0x20), get<float>(x, 0x24), get<float>(x, 0x28), get<float>(x, 0x78)};
    }
    const uint8_t* ActorTransform(uint64_t a) override { return get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0); }
    bool ActorCarried(uint64_t) override { return false; }
    // 0x28a6d00: the actor's id is in a camera view's visibility set (the table at 0x14c0b50e0: the actors the view draws). STAND-IN: the bounds centre inside the view volume
    // of the rebuilt projection (frustum only, no occlusion).
    bool ActorFlagged(uint64_t a) override {
        const uint8_t* x = get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0);
        const Vec3 c = ActorBonePosition(a, 0);
        (void)x;
        const msm2::Vec4 s = rt::Project(camObject, c);
        return s.w > 0.0f && s.z > 0.0f && s.z < 1.0f && std::fabs(s.x) < 1.0f && std::fabs(s.y) < 1.0f;
    }
    bool SkinFlagged(uint64_t) override { return false; }
    bool HealthVf50(uint64_t h) override { return reinterpret_cast<const uint8_t*>(h)[0x50] != 0; }  // the Health component's dead test
    rt::MeleeBits MeleeBitsOf(uint64_t) override { return {false, false}; }
    Vec3 ActorBonePosition(uint64_t a, int32_t) override {  // a bone of a ped: its bounds centre
        const uint8_t* x = get<const uint8_t*>(reinterpret_cast<const uint8_t*>(a), 0);
        const Vec3 up = get<Vec3>(x, 0x10);
        return add(get<Vec3>(x, 0x30), scaled(up, get<float>(x, 0x44)));
    }

    // ---- the handle maps and the slot allocator (containers of the engine; the host keeps them in C++)
    std::unordered_map<uint32_t, uint8_t>& mapFor(const uint8_t* map) {
        if (map == processor.data() + 0x80) return procMap;
        if (map == collider.data() + 0x2b590) return colMap;
        std::abort();
    }
    int32_t SlotAllocate(uint8_t*) override {
        for (size_t k = 0; k < 0x80; ++k)
            if (!slotUsed[k]) return slotUsed.set(k), int32_t(k);
        return -1;
    }
    uint8_t* HandleMapInsert(uint8_t* map, uint32_t key) override { return &mapFor(map)[key]; }
    const uint8_t* HandleMapFind(const uint8_t* map, uint32_t key) override {
        auto& m = mapFor(map);
        const auto it = m.find(key);
        return it == m.end() ? nullptr : &it->second;
    }
    void HandleMapRemove(uint8_t* map, uint32_t key) override { mapFor(map).erase(key); }
    void HandleMapSetValue(uint8_t* map, uint32_t key, uint8_t value) override {
        auto& m = mapFor(map);
        const auto it = m.find(key);
        if (it != m.end()) it->second = value;
    }

    // ---- candidate sources
    const uint8_t* HaloQueryResults(uint32_t handle, int32_t* count) override {
        *count = handle == 0x100 ? haloCount : 0;
        return halo.data();
    }
    uint32_t AimTargetHandle() override { return 0; }
    const uint8_t* AimTargetList(int64_t* count) override {
        *count = 0;
        return halo.data();
    }
    const rt::PickGlobals& Globals() override { return globals; }

    // ---- the hero and the camera
    const uint8_t* UserConfigOf(uint64_t) override { return nullptr; }
    const uint8_t* DefaultUserConfig() override { return userConfig.data(); }
    uint64_t CurrentState(uint64_t) override { return 0; }  // no state object: the class tests are never asked
    uint64_t AimSet(uint64_t) override { return uint64_t(aimSet); }
    uint64_t AimCurrent(uint64_t) override { return uint64_t(aimCurrent); }
    uint64_t AimActor(uint64_t) override { return 0; }
    uint64_t AbilityLockOf(uint64_t) override { return uint64_t(opaque + 0x10); }
    uint32_t HeroQueryCount(uint64_t) override { return 1; }
    // The hero's HeroAbilityLock (kTraversalStrike 0x30 locked takes the traversal strike's pick away, kWebYankEnviro 0x33 / kWebThrowObject 0x34 theirs): the host's.
    bool AbilityLocked(uint64_t, uint32_t id) override { return f && f->abilityLocked && f->abilityLocked(id); }
    bool MacroBits(uint64_t, uint32_t) override { return false; }   // STAND-IN: the hero's macro modes (wall, perch, ...) are not set
    bool CameraFlag(uint64_t) override { return false; }
    float CameraFloat(uint64_t) override { return 0.0f; }
    const uint8_t* CameraMatrix(uint64_t) override { return camMatrix; }
    uint32_t CameraId(uint64_t) override { return 1; }
    const uint8_t* CameraObject(uint32_t) override { return camObject; }
    bool StateIsA(uint64_t, uint32_t) override { return false; }
    float StateTime(uint64_t) override { return 0.0f; }
    double GameClock() override { return now; }
    const uint8_t* DefaultTransform() override { return identity; }
    // ---- rt::Engine: the collider's passes (the STAND-INs are listed at resolveCollider)
    uint32_t FrameCounter() override { return uint32_t(colliderFrame); }
    const uint8_t* MoverConfigOf(uint64_t) override { return moverConfig; }
    const uint8_t* SwingFrame(uint64_t) override { return hero()->xf; }
    uint32_t IssueSweep(uint64_t, const Vec3& a, const Vec3& b, float radius) override {
        RayHit hit{};
        const bool h = f->world && f->world->sweep(a, b, radius, hit);
        return issue(h, hit.pos);
    }
    uint32_t IssueRay(uint64_t, const Vec3& a, const Vec3& b) override {
        RayHit hit{};
        const bool h = f->world && f->world->ray(a, b, hit);
        return issue(h, hit.pos);
    }
    uint64_t CollResult(const uint8_t* at) override {
        const auto it = jobs.find(get<uint32_t>(at, 0));
        return it != jobs.end() && it->second.hit ? uint64_t(&it->second) : 0;
    }
    int32_t CollHitCount(uint64_t) override { return 1; }
    uint64_t CollHitActor(uint64_t, uint32_t) override { return 0; }
    Vec3 CollHitPosition(uint64_t result, uint32_t) override { return reinterpret_cast<const Job*>(result)->pos; }
    bool RequestIgnores(uint64_t, uint32_t) override { return false; }
    void RequestIgnore(uint64_t, uint32_t) override {}
    void RequestUnignore(uint64_t, uint32_t) override {}
    uint32_t ActorEntityId(uint64_t) override { return 0; }
    int32_t JointOfKind(uint64_t, int32_t) override { return 0; }  // the ped's one joint record
    Vec3 JointPosition(const uint8_t* record) override {
        for (auto& [h, a] : actors) {
            if (a->joint != record) continue;
            Vec3 head;
            static const uint32_t kHead = msm2::assets::NameHash("igLoc_head");
            if (f->world && a->entity && f->world->pedBone(a->entity, kHead, &head)) return head;
        }
        return get<Vec3>(record, 0xc + 0x30);
    }
    bool JointLive(uint64_t, uint32_t) override { return true; }
    bool QueueVisibility(const uint8_t*, const uint8_t*) override { return true; }
    bool VisibleSamples(const uint8_t*, const uint8_t* xf, uint32_t* visible, uint32_t* total) override {
        *visible = 0, *total = 1;
        for (auto& [h, a] : actors)
            if (a->xf == xf) *visible = clear(pos(f->camera), boundsCentre(*a));
        return true;
    }
    uint32_t InputProbe(uint64_t, bool) override { return 0; }  // no locked target
    float MoverVelocity(uint64_t, Vec3* out) override {
        const Vec3 v = f ? f->moverVelocity : Vec3{};
        const float s = length(v);
        *out = s > 0.0f ? scaled(v, 1.0f / s) : Vec3{};
        return s;
    }
    bool TransitionFlag(uint64_t) override { return false; }
    bool IgnoreViewCollision() override { return false; }
    // 0x3362cb0 -> 0x28a53b0: the actor's flag word (+0x10) has a disabled / paused bit (0x600000): a free hero has none. (Stage 1 sets +0x9fd9 bit 0 from it; stage 1b turns the
    // traversal strike off by it.)
    bool ActorActive(uint64_t) override { return false; }
    bool GameManagerFlag() override { return false; }
    // STAND-IN for 0x144e060: the HTM's world stick (+0x760 / +0x7d4), its angle the heading of that direction.
    Vec3 StickWorldDirection(uint64_t, float* magnitude, float* angle, bool) override {
        const Vec3 d = f ? f->stickDirection : Vec3{};
        *magnitude = f ? f->stickAmount : 0.0f;
        *angle = std::atan2(d.x, d.z);
        return d;
    }
    double ButtonHoldTime(uint64_t, uint32_t hash) override { return f && f->buttonHold ? f->buttonHold(hash) : 0.0; }
    float UnscaledClock() override { return float(inputNow); }
    double ClockB() override { return now; }
    double ActorClock(uint64_t) override { return now; }
    float NamedFloat(uint64_t, uint32_t) override { return 0.0f; }  // STAND-IN: the config pair of stage 4 (zero turns the up-tilt off)
    Vec3 StickAtAngle(uint64_t, float base, float angle) override { return {std::sin(base + angle), 0.0f, std::cos(base + angle)}; }

    // ---- stage 5: the target's body
    void TargetingTick(uint64_t) override {}
    bool ComponentReadyA(uint64_t, uint32_t) override { return true; }  // STAND-IN: the enviro / melee interactables' gates (a ped has no EnviroInteractBase)
    bool ComponentActive(uint64_t, bool) override { return false; }
    bool ComponentReadyB(uint64_t, uint32_t) override { return true; }
    bool ComponentReach(uint64_t, const Vec3&, float) override { return true; }
    bool JointValid(uint64_t, uint32_t) override { return true; }
    uint64_t LocationOf(uint64_t body, uint32_t index) override {
        const uint8_t* b = reinterpret_cast<const uint8_t*>(body);
        for (auto& [h, a] : actors)
            if (a->body == b) return index == 0 ? uint64_t(a->loc) : 0;
        return 0;
    }
    uint32_t LocationKind(uint64_t) override { return kLocationKind; }
    int32_t JointOfSlot(uint64_t, int32_t slot) override { return slot; }
    const uint8_t* JointRecord(uint64_t td, uint8_t index) override {
        const uint8_t* t = reinterpret_cast<const uint8_t*>(td);
        for (auto& [h, a] : actors)
            if (a->td == t) return index == 0 ? a->joint : nullptr;
        return nullptr;
    }
    const uint8_t* JointMatrix(const uint8_t*, uint32_t) override { return identity; }

    // ---- the driver and the aim manager
    void ReleaseTarget(uint64_t) override {}
    uint32_t AimSlotHandle(uint64_t, int32_t) override { return 0; }
    rt::PoseEntry TableEntry40() override { return {0, 0}; }
    bool EnviroListsActor(uint64_t, uint64_t) override { return false; }
    void FinisherUpdate(uint64_t) override {}
    void AimSlotsUpdate(uint8_t*, float) override {}  // STAND-IN: 0x104eaa0, the aim manager's own targets, is not run
    bool AimSlowStartAllowed(uint8_t*) override { return true; }
    void AimSlowEnd(uint8_t*) override {}
    void AimSlowBegin(uint8_t*, bool) override {}
    void AimTailA(uint8_t*) override {}
    void AimTailB(uint8_t*) override {}
    void AimTailC(uint8_t*, float) override {}
    float AimTimeScale() override { return 1.0f; }
    double RealFrameDt() override { return f ? f->inputDt : 0.0; }
};

HostRangedTarget::HostRangedTarget(const msm2::assets::Archives& archives, float reachScale) : m_(std::make_unique<Impl>(archives, reachScale)) {}
HostRangedTarget::~HostRangedTarget() = default;
void HostRangedTarget::reset() { m_->reset(); }
void HostRangedTarget::update(const Frame& f) {
    m_->f = &f;
    m_->update();
    m_->f = nullptr;
}
uint32_t HostRangedTarget::pick(uint32_t type) const { return rt::ResultHandle(m_->processor.data(), type); }
uint32_t HostRangedTarget::aimTarget(uint32_t type) const {
    const uint64_t actor = rt::AimTarget(m_->aim.data(), type, true, *m_);
    return actor ? m_->ActorHandle(actor) : 0;
}
std::vector<HostRangedTarget::Score> HostRangedTarget::scores(uint32_t type) const {
    std::vector<uint8_t> proc = m_->processor;  // the callbacks may write the image and the record: a copy
    uint8_t* p = proc.data();
    uint8_t record[0xe0];
    std::memcpy(record, p + 0xd898 + 0xe0 * size_t(type), sizeof record);
    std::vector<Score> out;
    const uint16_t bit = uint16_t(1u << (type & 31));
    for (uint8_t i = 0; i < p[0xa1f0]; ++i) {
        uint8_t* q = p + 0xa1f4 + 0x38 * size_t(i);
        const size_t cand = 0x5b0 + 0x38 * size_t(q[1]);
        const uint32_t handle = get<uint32_t>(p, cand + 0x24);
        rt::ScoreOut s{-1.0f, 0};
        if ((get<uint16_t>(q, 4) & bit) && (get<uint32_t>(p, cand + 0x30) & get<uint32_t>(p, 0xa198))) m_->Score(get<uint64_t>(record, 0), p, &s, q, record);
        out.push_back({handle, int32_t(get<int16_t>(q, 2)), s.score});
    }
    return out;
}
const uint8_t* HostRangedTarget::processorImage() const { return m_->processor.data(); }
const uint8_t* HostRangedTarget::colliderImage() const { return m_->collider.data(); }
void HostRangedTarget::stickRecord(float out[6]) const { rt::ProcessorRecord(m_->processor.data(), out, 1); }
uint32_t HostRangedTarget::visibleTargets(uint32_t* out, uint32_t max) { return rt::VisibleCandidates(m_->processor.data(), out, max, *m_); }
float HostRangedTarget::value(uint32_t handle) { return rt::RatedValue(m_->processor.data(), handle, *m_); }
bool HostRangedTarget::record(uint32_t handle, uint8_t b[4]) {
    const uint8_t* slot = rt::ColliderSlot(m_->collider.data(), handle, -1, *m_);
    if (!slot) return false;
    b[0] = slot[0x95], b[1] = slot[0xb5], b[2] = slot[0xd5], b[3] = slot[0xf5];
    return true;
}

}  // namespace msm2host
