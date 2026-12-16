#include "world.h"

#include "anim_gta.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "coords.h"
#include "crossgame.h"
#include "engine_world.h"
#include "msm2/assets.h"
#include "mxcsr.h"
#include "natives.h"
#include "shv.h"

namespace msm2host {

float vehicleBoxGap(int veh, const float* p) {
    Vector3 mn{}, mx{};
    MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(veh), &mn, &mx);
    Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(veh, p[0], p[1], p[2]);
    float dx = std::fmax(0.0f, std::fmax(mn.x - l.x, l.x - mx.x));
    float dy = std::fmax(0.0f, std::fmax(mn.y - l.y, l.y - mx.y));
    float dz = std::fmax(0.0f, std::fmax(mn.z - l.z, l.z - mx.z));
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

namespace {

GVec g(const Vector3& v) { return {v.x, v.y, v.z}; }
Vec3 m(const Vector3& v) { return toMsm2(g(v)); }

// Shape-test options: none, as the map queries (engine_world.cpp): a vehicle's windows stop the probe.
constexpr int kRayOptions = 0;
constexpr int kVehicleFlag = 2;
constexpr int kEntityVehicle = 2;  // GET_ENTITY_TYPE
constexpr int kPedTypeCop = 6, kPedTypeSwat = 27, kPedTypeArmy = 29;  // GET_PED_TYPE: the police after a wanted player
constexpr float kNearLos = 32.0f;  // GtaWorld::peds: the peds within this get their line of sight tested every frame, the farther ones every kFarLosEvery-th
constexpr unsigned kFarLosEvery = 4;

struct LosHit {
    bool any;
    Vector3 end, normal;
    Entity entity;
};

LosHit los(GVec a, GVec b, int flags, int ignore) {
    int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(a.x, a.y, a.z, b.x, b.y, b.z, flags, ignore,
                                                                        kRayOptions);
    BOOL any = 0;
    LosHit r{};
    int status = SHAPETEST::GET_SHAPE_TEST_RESULT(h, &any, &r.end, &r.normal, &r.entity);
    if (status != 2) throw std::runtime_error("shape test status " + std::to_string(status));
    r.any = any;
    return r;
}

// Segment a->b against an oriented box record; returns the entry parameter t in [0,1] and the face normal.
bool segmentBox(const tsvol::Record& r, Vec3 a, Vec3 b, float grow, float& tOut, Vec3& nOut) {
    Vec3 c{r.center[0], r.center[1], r.center[2]};
    float t0 = 0, t1 = 1;
    Vec3 n{};
    for (int i = 0; i < 3; ++i) {
        Vec3 ax{r.transform[i][0], r.transform[i][1], r.transform[i][2]};
        float o = dot(a - c, ax), d = dot(b - a, ax), h = r.half_extents[i] + grow;
        if (std::fabs(d) < 1e-9f) {
            if (o < -h || o > h) return false;
            continue;
        }
        float ta = (-h - o) / d, tb = (h - o) / d;
        Vec3 na = ax * -1.0f;
        if (ta > tb) {
            std::swap(ta, tb);
            na = ax;
        }
        if (ta > t0) {
            t0 = ta;
            n = na;
        }
        t1 = std::fmin(t1, tb);
        if (t0 > t1) return false;
    }
    if (t0 <= 0) return false;  // segment starts inside the box
    tOut = t0;
    nOut = n;
    return true;
}

// Spacing (m) of the axis samples of a capsule cast against a box: between two samples' spheres the capsule's side
// is at most r - sqrt(r^2 - 0.025^2) deeper (1.6 mm for the hero's 0.2 m radius).
constexpr float kAxisStep = 0.05f;

// The capsule (axis a-b, radius) moved along `move` against an oriented box record: each axis sample's sphere as a
// segment against the box grown by the radius (segmentBox), the first entry. pos the box's point (the touching
// sphere's centre less the radius along the normal), nOut the face's normal toward the capsule. A sample starting
// inside does not hit, as World::capsuleCast's start overlap.
bool capsuleBox(const tsvol::Record& r, Vec3 a, Vec3 b, float radius, Vec3 move, float& tOut, Vec3& nOut, Vec3& pos) {
    const int n = std::max(1, static_cast<int>(std::ceil(length(b - a) / kAxisStep)));
    bool any = false;
    for (int i = 0; i <= n; ++i) {
        const Vec3 p = a + (b - a) * (static_cast<float>(i) / n);
        float t;
        Vec3 nn;
        if (segmentBox(r, p, p + move, radius, t, nn) && (!any || t < tOut)) {
            any = true;
            tOut = t;
            nOut = nn;
            pos = p + move * t - nn * radius;
        }
    }
    return any;
}

// The point of an oriented box record nearest to c and its distance; `normal` from that point toward c (c inside:
// the nearest face's).
float boxClosest(const tsvol::Record& r, Vec3 c, Vec3& pos, Vec3& normal) {
    const Vec3 ctr{r.center[0], r.center[1], r.center[2]};
    pos = ctr;
    float depth = INFINITY;
    Vec3 face{};
    for (int i = 0; i < 3; ++i) {
        const Vec3 ax{r.transform[i][0], r.transform[i][1], r.transform[i][2]};
        const float o = dot(c - ctr, ax), h = r.half_extents[i];
        pos = pos + ax * std::fmax(-h, std::fmin(h, o));
        if (h - std::fabs(o) < depth) {
            depth = h - std::fabs(o);
            face = o < 0 ? ax * -1.0f : ax;
        }
    }
    const float d = length(c - pos);
    normal = d > 0 ? (c - pos) * (1.0f / d) : face;
    return d;
}

}  // namespace

void GtaWorld::load(const std::string& path) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) throw std::runtime_error("cannot open " + path);
    fseek(f, 0, SEEK_END);
    file_.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    size_t got = fread(file_.data(), 1, file_.size(), f);
    fclose(f);
    if (got != file_.size() || file_.size() < sizeof(tsvol::Header)) throw std::runtime_error("short read " + path);
    hdr_ = reinterpret_cast<const tsvol::Header*>(file_.data());
    if (std::memcmp(hdr_->magic, tsvol::kMagic, 8) != 0 || hdr_->version != 1 ||
        hdr_->record_size != sizeof(tsvol::Record))
        throw std::runtime_error("bad tsvol header " + path);
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 4; ++j)
            if (hdr_->gta_to_msm2[i][j] != (j < 3 ? kR[i][j] : 0.0f))
                throw std::runtime_error("tsvol gta_to_msm2 differs from coords.h");
    recs_ = reinterpret_cast<const tsvol::Record*>(file_.data() + hdr_->records_offset);
    cellStart_ = reinterpret_cast<const uint32_t*>(file_.data() + hdr_->cell_start_offset);
    cellItems_ = reinterpret_cast<const uint32_t*>(file_.data() + hdr_->cell_items_offset);
    stamp_.assign(hdr_->volume_count, 0);
    for (uint32_t i = 0; i < hdr_->volume_count; ++i) maxRadius_ = std::max(maxRadius_, recs_[i].radius);
    path_ = path;
}

void GtaWorld::beginFrame(Vec3 center, float radius, int ignorePed) {
    ignorePed_ = ignorePed;
    pushes_.clear();
    vehRecs_.clear();
    vehEntities_.clear();
    vehVel_.clear();
    vehRayBox_.clear();
    int arr[1024];
    int cnt = shv::worldGetAllVehicles(arr, 1024);
    vehRecs_.reserve(cnt);
    for (int i = 0; i < cnt; ++i) {
        Entity e = arr[i];
        Vec3 pos = m(ENTITY::GET_ENTITY_COORDS(e, true));
        if (length(pos - center) > radius) continue;
        Vector3 mn, mx;
        MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(e), &mn, &mx);
        // Entity frame: x right, y forward, z up (GTA). MSM2 local axes: X = right, Y = up, Z = X x Y = back.
        Vec3 right = m(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, 1, 0, 0)) - pos;
        Vec3 up = m(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(e, 0, 0, 1)) - pos;
        Vec3 back = cross(right, up);
        Vec3 lc{(mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f};
        Vec3 c = pos + right * lc.x + up * lc.z + back * -lc.y;
        tsvol::Record r{};
        Vec3 axes[3] = {right, up, back};
        for (int k = 0; k < 3; ++k) {
            r.transform[k][0] = axes[k].x;
            r.transform[k][1] = axes[k].y;
            r.transform[k][2] = axes[k].z;
        }
        r.transform[3][0] = r.center[0] = c.x;
        r.transform[3][1] = r.center[1] = c.y;
        r.transform[3][2] = r.center[2] = c.z;
        r.transform[3][3] = 1;
        r.half_extents[0] = (mx.x - mn.x) * 0.5f;
        r.half_extents[1] = (mx.z - mn.z) * 0.5f;
        r.half_extents[2] = (mx.y - mn.y) * 0.5f;
        r.radius = std::sqrt(r.half_extents[0] * r.half_extents[0] + r.half_extents[1] * r.half_extents[1] +
                             r.half_extents[2] * r.half_extents[2]);
        r.u0 = 1;
        r.flags = tsvol::kSixFaces;
        vehRecs_.push_back(r);
        vehEntities_.push_back(e);
        vehVel_.push_back(m(ENTITY::GET_ENTITY_VELOCITY(e)));
        // A vehicle with collision is hit by a probe down its box's vertical axis; GTA's dummy traffic is not.
        GVec top = toGta(c + up * (r.half_extents[1] + 0.5f)), bottom = toGta(c - up * r.half_extents[1]);
        LosHit h = los(top, bottom, kVehicleFlag, ignorePed);
        vehRayBox_.push_back(!(h.any && h.entity == e));
    }
}

void GtaWorld::gather(Vec3 center, float radius, std::vector<Volume>& out) {
    out.clear();
    if (hdr_) {
        ++stampNow_;
        float cell = hdr_->grid_cell;
        int ix0 = static_cast<int>(std::floor((center.x - radius - hdr_->grid_origin_x) / cell));
        int ix1 = static_cast<int>(std::floor((center.x + radius - hdr_->grid_origin_x) / cell));
        int iz0 = static_cast<int>(std::floor((center.z - radius - hdr_->grid_origin_z) / cell));
        int iz1 = static_cast<int>(std::floor((center.z + radius - hdr_->grid_origin_z) / cell));
        ix0 = std::max(ix0, 0), iz0 = std::max(iz0, 0);
        ix1 = std::min(ix1, static_cast<int>(hdr_->grid_nx) - 1), iz1 = std::min(iz1, static_cast<int>(hdr_->grid_nz) - 1);
        for (int iz = iz0; iz <= iz1; ++iz)
            for (int ix = ix0; ix <= ix1; ++ix) {
                uint32_t k = iz * hdr_->grid_nx + ix;
                for (uint32_t j = cellStart_[k]; j < cellStart_[k + 1]; ++j) {
                    uint32_t v = cellItems_[j];
                    if (stamp_[v] == stampNow_) continue;
                    stamp_[v] = stampNow_;
                    const tsvol::Record& r = recs_[v];
                    float dx = r.center[0] - center.x, dz = r.center[2] - center.z;
                    float rxz = std::sqrt(r.half_extents[0] * r.half_extents[0] + r.half_extents[2] * r.half_extents[2]);
                    if (std::sqrt(dx * dx + dz * dz) <= radius + rxz) out.push_back({&r, 0});
                }
            }
    }
    for (size_t i = 0; i < vehRecs_.size(); ++i) {
        const tsvol::Record& r = vehRecs_[i];
        float dx = r.center[0] - center.x, dz = r.center[2] - center.z;
        if (std::sqrt(dx * dx + dz * dz) <= radius + r.radius) out.push_back({&r, vehEntities_[i]});
    }
}

void GtaWorld::spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) {
    out.clear();
    // A touching volume's center is within r + radius <= r + maxRadius_ in XZ, and every volume is listed in
    // the cell of its center, so visiting that square finds all of them.
    ++stampNow_;
    float cell = hdr_->grid_cell, reach = r + maxRadius_;
    int ix0 = std::max(static_cast<int>(std::floor((c.x - reach - hdr_->grid_origin_x) / cell)), 0);
    int ix1 = std::min(static_cast<int>(std::floor((c.x + reach - hdr_->grid_origin_x) / cell)), static_cast<int>(hdr_->grid_nx) - 1);
    int iz0 = std::max(static_cast<int>(std::floor((c.z - reach - hdr_->grid_origin_z) / cell)), 0);
    int iz1 = std::min(static_cast<int>(std::floor((c.z + reach - hdr_->grid_origin_z) / cell)), static_cast<int>(hdr_->grid_nz) - 1);
    auto touches = [&](const tsvol::Record& v) {
        Vec3 d{v.center[0] - c.x, v.center[1] - c.y, v.center[2] - c.z};
        return length(d) <= r + v.radius;
    };
    for (int iz = iz0; iz <= iz1; ++iz)
        for (int ix = ix0; ix <= ix1; ++ix) {
            uint32_t k = iz * hdr_->grid_nx + ix;
            for (uint32_t j = cellStart_[k]; j < cellStart_[k + 1]; ++j) {
                uint32_t v = cellItems_[j];
                if (stamp_[v] == stampNow_) continue;
                stamp_[v] = stampNow_;
                if (touches(recs_[v])) out.push_back(&recs_[v]);
            }
        }
    std::sort(out.begin(), out.end());
    for (const tsvol::Record& v : vehRecs_)
        if (touches(v)) out.push_back(&v);
}

size_t GtaWorld::spheresBrute(Vec3 c, float r) const {
    size_t n = 0;
    for (uint32_t i = 0; i < hdr_->volume_count; ++i) {
        const tsvol::Record& v = recs_[i];
        n += length(Vec3{v.center[0] - c.x, v.center[1] - c.y, v.center[2] - c.z}) <= r + v.radius;
    }
    for (const tsvol::Record& v : vehRecs_)
        n += length(Vec3{v.center[0] - c.x, v.center[1] - c.y, v.center[2] - c.z}) <= r + v.radius;
    return n;
}

bool GtaWorld::ray(Vec3 a, Vec3 b, RayHit& hit) { return probe(a, b, 0, hit); }

bool GtaWorld::sweep(Vec3 a, Vec3 b, float radius, RayHit& hit) { return probe(a, b, radius, hit); }

namespace {
// Side of the streamed square (m): 1.5 km builds in 0.5-0.65 s natively (3-3.7 M primitives downtown, Paleto Bay,
// Sandy Shores), about 0.4 GB.
constexpr float kTile = 1500.0f;
// Distance (m, per axis) from the square's centre that starts the next build: the ped still has
// kTile / 2 - kCoverMargin - kRestream = 390 m of square, 8 s at a fast swing's 50 m/s.
constexpr float kRestream = 300.0f;
// The hero stays this far inside the collision the host has: farther than a step's map queries reach around him (the
// longest, the swing line and the camera boom, stay under it).
constexpr float kCoverMargin = 60.0f;
}  // namespace

void GtaWorld::loadCollision(const std::string& cacheDir) {
    cache_ = std::make_unique<tse::Cache>(cacheDir, tse::Cache::CollisionOnly);
    // The names the engine's views ask for (tse::WorldView, tse::CollisionWorld): the map-data group of a ymap or a
    // static bound, the name of a scripted root ymap; lower case.
    auto lower = [](std::string s) {
        for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
        return s;
    };
    std::unordered_set<std::string> gated;
    const auto ymaps = cache_->world.get<tse::fmt::Ymap>("ymaps");
    for (const tse::fmt::Ymap& m : ymaps) {
        const bool parentScripted = m.parent != tse::fmt::kNone && (ymaps[m.parent].flags & tse::fmt::YmapScripted);
        if (m.flags & tse::fmt::YmapMapGroup) gated.insert(lower(cache_->world.str(m.group)));
        else if ((m.flags & tse::fmt::YmapScripted) && !parentScripted) gated.insert(lower(cache_->world.str(m.name)));
    }
    for (const tse::fmt::Bound& b : cache_->collision.get<tse::fmt::Bound>("bounds"))
        if (b.flags & tse::fmt::BoundMapGroup) gated.insert(lower(cache_->collision.str(b.group)));
    groups_.clear();
    for (const std::string& name : gated)
        if (STREAMING::IS_IPL_ACTIVE(name.c_str())) groups_.insert(name);
    view_ = std::make_unique<tse::WorldView>(*cache_, groups_);
    // The import region is the xy box of the loaded entities imported for their position (fmt::EntInRegion; the others
    // are LOD ancestors from outside it; a whole-map import also holds the IPL-gated islands, which are not loaded
    // here). Props and their collision end at its edge.
    float mn[2] = {FLT_MAX, FLT_MAX}, mx[2] = {-FLT_MAX, -FLT_MAX};
    for (const tse::fmt::Entity& e : view_->entities) {
        if (!(e.flags2 & tse::fmt::EntInRegion) || !view_->loaded(e)) continue;
        for (int i = 0; i < 2; ++i) mn[i] = std::min(mn[i], e.pos[i]), mx[i] = std::max(mx[i], e.pos[i]);
    }
    map_[0] = mn[0] + kCoverMargin, map_[1] = mn[1] + kCoverMargin;
    map_[2] = mx[0] - kCoverMargin, map_[3] = mx[1] - kCoverMargin;
    if (!(map_[0] < map_[2] && map_[1] < map_[3]))
        throw std::runtime_error("engine cache " + cacheDir + ": no in-region entities to take the covered area from");
}

std::vector<std::string> GtaWorld::iplActive() const {
    std::vector<std::string> v(groups_.begin(), groups_.end());
    std::sort(v.begin(), v.end());
    return v;
}

void GtaWorld::stream(float x, float y) {
    using namespace std::chrono_literals;
    const auto t0 = std::chrono::steady_clock::now();
    if (next_.valid() && next_.wait_for(0s) == std::future_status::ready) {
        // Freeing the replaced square takes 18-30 ms (measured natively on 2.4-3.3 M primitive squares): a worker
        // does it, not the script thread.
        freeing_ = std::async(std::launch::async, [old = std::move(collision_)]() mutable { old.reset(); });
        collision_ = next_.get();
        buildMs_ = std::chrono::duration<float, std::milli>(t0 - buildStart_).count();
        ++swaps_;
        square_ = nextSquare_;
        cover_[0] = std::max(map_[0], square_[0] + kCoverMargin), cover_[1] = std::max(map_[1], square_[1] + kCoverMargin);
        cover_[2] = std::min(map_[2], square_[2] - kCoverMargin), cover_[3] = std::min(map_[3], square_[3] - kCoverMargin);
    }
    const float cx = (square_[0] + square_[2]) * 0.5f, cy = (square_[1] + square_[3]) * 0.5f;
    if (!next_.valid() && (!collision_ || std::max(std::fabs(x - cx), std::fabs(y - cy)) > kRestream)) {
        nextSquare_ = {x - kTile * 0.5f, y - kTile * 0.5f, x + kTile * 0.5f, y + kTile * 0.5f};
        buildStart_ = t0;
        next_ = std::async(std::launch::async, [this, sq = nextSquare_] {
            simd::setcsr(g_hostMxcsr);  // as on the script thread
            return std::make_unique<tse::CollisionWorld>(*cache_, *view_, groups_, sq);
        });
    }
    streamUs_ = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count();
}

GtaWorld::StreamLog GtaWorld::streamLog() const {
    using namespace std::chrono_literals;
    return {next_.valid() && next_.wait_for(0s) != std::future_status::ready,
            freeing_.valid() && freeing_.wait_for(0s) != std::future_status::ready, streamUs_, swaps_, buildMs_, square_};
}

void GtaWorld::streamNow(float x, float y) {
    stream(x, y);
    while (next_.valid()) {
        next_.wait();
        stream(x, y);
    }
}

const tse::CollisionWorld& GtaWorld::map() const {
    if (!collision_) throw std::runtime_error("map query before the first collision square is built");
    return *collision_;
}

bool GtaWorld::capsuleCast(Vec3 a, Vec3 b, float radius, Vec3 move, RayHit& hit) {
    capsuleCasts(a, b, radius, move, 1, 0, hits_);
    if (hits_.empty()) return false;
    hit = hits_[0];
    return true;
}

// The map's contacts (the engine collision), then each vehicle box within `radius`.
void GtaWorld::overlap(Vec3 c, float radius, std::vector<RayHit>& out) {
    tse::hostOverlap(map(), c, radius, contacts_, out, stairs);
    HostMxcsr host;
    const tse::Msm2Surface car = tse::msm2Surface(map(), "CAR_METAL", true, tse::typeflag::Object);
    for (size_t i = 0; i < vehRecs_.size(); ++i) {
        RayHit h{};
        h.dist = boxClosest(vehRecs_[i], c, h.pos, h.normal);
        if (!(h.dist < radius)) continue;
        h.entity = vehEntities_[i];
        h.vehicle = true;
        h.flags = car.flags, h.material = car.material, h.key = car.key;
        out.push_back(h);
    }
}

void GtaWorld::keep(std::vector<RayHit>& out, std::vector<float>& t, uint16_t maxHits, float tt, const RayHit& h) {
    if (out.size() < maxHits) {
        out.push_back(h);
        t.push_back(tt);
        return;
    }
    size_t f = 0;
    for (size_t i = 1; i < t.size(); ++i)
        if (t[i] > t[f]) f = i;
    if (tt < t[f]) out[f] = h, t[f] = tt;
}

bool GtaWorld::probe(Vec3 a, Vec3 b, float grow, RayHit& hit) {
    probes(a, b, grow, 1, 0, hits_);
    if (hits_.empty()) return false;
    hit = hits_[0];
    return true;
}

// The map's `maxHits` nearest hits (the engine collision), then the vehicles: GTA's shape test hit and the boxes the
// shape test does not see, each kept when there is room or when strictly nearer than the farthest kept (in its place).
// Distances are the kept fractions times the segment length.
void GtaWorld::probes(Vec3 a, Vec3 b, float grow, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) {
    HostMxcsr host;
    const float segLen = length(b - a);
    if (grow > 0.0f)
        tse::hostCapsuleCasts(map(), a, a, grow, b - a, maxHits, mask, contacts_, out, stairs);
    else
        tse::hostRays(map(), a, b, maxHits, mask, contacts_, out, stairs);
    // Vehicles are props of car metal (msm2Surface).
    const tse::Msm2Surface car = tse::msm2Surface(map(), "CAR_METAL", true, tse::typeflag::Object);
    const bool cars = !(mask & 0x7ff) || (car.flags & mask);
    std::vector<float> t;
    for (const RayHit& h : out) t.push_back(h.dist / segLen);
    LosHit l = los(toGta(a), toGta(b), kVehicleFlag, ignorePed_);
    if (cars && l.any && l.entity && ENTITY::GET_ENTITY_TYPE(l.entity) == kEntityVehicle) {
        RayHit h{};
        h.pos = m(l.end);
        h.normal = m(l.normal);
        h.entity = l.entity;
        h.vehicle = true;
        h.flags = car.flags, h.material = car.material, h.key = car.key;
        keep(out, t, maxHits, length(h.pos - a) / segLen, h);
    }
    for (size_t i = 0; i < vehRecs_.size(); ++i) {
        float tb;
        Vec3 n;
        if (cars && vehRayBox_[i] && segmentBox(vehRecs_[i], a, b, grow, tb, n)) {
            RayHit h{};
            h.pos = a + (b - a) * tb;
            h.normal = n;
            h.entity = vehEntities_[i];
            h.vehicle = true;
            h.flags = car.flags, h.material = car.material, h.key = car.key;
            keep(out, t, maxHits, tb, h);
        }
    }
    for (size_t i = 0; i < out.size(); ++i) out[i].dist = t[i] * segLen;
}

void GtaWorld::rays(Vec3 a, Vec3 b, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) {
    probes(a, b, 0, maxHits, mask, out);
}

void GtaWorld::sweeps(Vec3 a, Vec3 b, float radius, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) {
    probes(a, b, radius, maxHits, mask, out);
}

// The map's `maxHits` first contacts (the engine collision), then the vehicle boxes (capsuleBox), kept as probes()
// keeps them.
void GtaWorld::capsuleCasts(Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                            std::vector<RayHit>& out) {
    tse::hostCapsuleCasts(map(), a, b, radius, move, maxHits, mask, contacts_, out, stairs);
    HostMxcsr host;
    const tse::Msm2Surface car = tse::msm2Surface(map(), "CAR_METAL", true, tse::typeflag::Object);
    if ((mask & 0x7ff) && !(car.flags & mask)) return;
    const float len = length(move);
    std::vector<float> t;
    bool any = false;
    for (size_t i = 0; i < vehRecs_.size(); ++i) {
        float tb;
        RayHit h{};
        if (!capsuleBox(vehRecs_[i], a, b, radius, move, tb, h.normal, h.pos)) continue;
        if (!any) {
            for (const RayHit& m : out) t.push_back(m.dist / len);
            any = true;
        }
        h.entity = vehEntities_[i];
        h.vehicle = true;
        h.flags = car.flags, h.material = car.material, h.key = car.key;
        keep(out, t, maxHits, tb, h);
    }
    if (any)
        for (size_t i = 0; i < out.size(); ++i) out[i].dist = t[i] * len;
}

void GtaWorld::pushEntity(uint32_t entity, Vec3 pos, Vec3 normal) {
    const int v = static_cast<int>(entity & 0xfffff);  // coll::entityId: generation 1, index the GTA handle
    if (std::find(vehEntities_.begin(), vehEntities_.end(), v) == vehEntities_.end())
        throw std::logic_error("pushed entity " + std::to_string(entity) + " is not a vehicle of this frame");
    pushes_.push_back({v, toGta(pos), toGta(normal)});
}

void GtaWorld::convexCasts(const std::vector<Vec3>& pts, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                           std::vector<RayHit>& out) {
    tse::hostConvexCasts(map(), pts, radius, move, maxHits, mask, contacts_, out, stairs);
}

Mat4 GtaWorld::entityTransform(int entity) {
    for (size_t i = 0; i < vehEntities_.size(); ++i)
        if (vehEntities_[i] == entity) {
            Mat4 x;
            std::memcpy(&x, vehRecs_[i].transform, sizeof x);
            return x;
        }
    throw std::runtime_error("entity " + std::to_string(entity) + " has no volume this frame");
}

Vec3 GtaWorld::entityVelocity(int entity) {
    for (size_t i = 0; i < vehEntities_.size(); ++i)
        if (vehEntities_[i] == entity) return vehVel_[i];
    throw std::runtime_error("entity " + std::to_string(entity) + " has no volume this frame");
}

// OURS (docs/re/takedown.md section 4): MSM2 reads a bot's awareness (the awareness component's per-player mask or the bot's state byte
// 3 / 4, WAMTarget::update 0xfde4b0) into WAMTarget's kAwareOfHero, which closes the stealth takedown (0xfd8450). GTA peds have neither,
// so a ped is AWARE of the hero when GTA says it has noticed him: it is in combat with the player or fleeing, the hero hit it (or MSM2's
// reactions drive it), or it has a clear line of sight to him inside its own view (GTA's native, no cone of ours). Otherwise it is
// unaware, and a tap from behind within 3.1 m is the stealth kill. This function is the only place the rule lives.
bool GtaWorld::pedAwareOfHero(int ped, int player) const {
    if (PED::IS_PED_IN_COMBAT(ped, player) || PED::IS_PED_FLEEING(ped)) return true;
    if (struck_.count(ped) || taken_.count(ped) || doomed_.count(ped)) return true;
    return ENTITY::HAS_ENTITY_CLEAR_LOS_TO_ENTITY_IN_FRONT(ped, player);
}

void GtaWorld::peds(Vec3 center, float radius, std::vector<WorldPed>& out) {
    out.clear();
    const Ped player = PLAYER::PLAYER_PED_ID();
    const float dt = MISC::GET_FRAME_TIME();
    int arr[1024];
    const int cnt = shv::worldGetAllPeds(arr, 1024);
    std::unordered_map<int, float> ground;
    std::unordered_map<int, bool> losFarNow;
    ++losTick_;
    for (int i = 0; i < cnt; ++i) {
        const Ped e = arr[i];
        if (e == player) continue;
        // Animals are no MSM2 enemies; a ped in or on a vehicle is a rider (WorldEnemy::rider), no melee target.
        if (!PED::IS_PED_HUMAN(e) || PED::IS_PED_IN_ANY_VEHICLE(e, false) || PED::IS_PED_ON_MOUNT(e)) continue;
        const GVec gp = g(ENTITY::GET_ENTITY_COORDS(e, true));
        Vec3 pos = toMsm2(gp);
        pos.y -= kPedOrigin;  // the feet
        if (length(pos - center) > radius) continue;
        WorldPed p;
        p.entity = e;
        const Vec3 fwd = normalized(Vec3{m(ENTITY::GET_ENTITY_FORWARD_VECTOR(e)).x, 0.0f, m(ENTITY::GET_ENTITY_FORWARD_VECTOR(e)).z});
        const Vec3 up{0.0f, 1.0f, 0.0f};
        const Vec3 right = cross(up, fwd);
        p.m.r[0] = {right.x, right.y, right.z, 0};
        p.m.r[1] = {0, 1, 0, 0};
        p.m.r[2] = {fwd.x, fwd.y, fwd.z, 0};
        p.m.r[3] = {pos.x, pos.y, pos.z, 1};
        p.velocity = m(ENTITY::GET_ENTITY_VELOCITY(e));
        // A ped the hero's hit killed is dead to MSM2 from the hit on (its health is gone), while its reaction plays.
        p.dead = PED::IS_PED_DEAD_OR_DYING(e, true) || doomed_.count(e) > 0;
        p.health = float(ENTITY::GET_ENTITY_HEALTH(e));
        p.ragdoll = PED::IS_PED_RAGDOLL(e);
        p.inAir = ENTITY::IS_ENTITY_IN_AIR(e);
        if (const auto bot = botPeds_.find(e); bot != botPeds_.end()) {
            p.inAir = bot->second.airborne;
            p.botFlags = bot->second.flags;
        }
        p.heightAbove = std::fmax(0.0f, ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(e) - kPedOrigin);
        auto it = pedGround_.find(e);
        float t = it == pedGround_.end() ? 0.0f : it->second;
        if (p.inAir) t = t < 0.0f ? t - dt : -dt;
        else t = t > 0.0f ? t + dt : dt;
        p.groundTime = t;
        ground[e] = t;
        // A clear line from the hero's chest to the ped's (the halo's line of sight test), the player and the ped
        // themselves ignored.
        // [ours] Past kNearLos the test runs on every fourth frame of the ped's own phase and the answer is kept in between: the host lists peds out to 64 m for the web grab's pick
        // (rangedtarget.h kWebPedListRadius) and a synchronous shape test a ped a frame is the cost of listing them.
        const bool inner = length(pos - center) <= kNearLos;
        const auto cached = losFar_.find(e);
        if (inner || cached == losFar_.end() || (losTick_ + unsigned(e)) % kFarLosEvery == 0) {
            const GVec a = toGta(center + Vec3{0.0f, 1.2f, 0.0f}), b = toGta(pos + Vec3{0.0f, 1.2f, 0.0f});
            const LosHit h = los(a, b, 1 | 16, player);
            p.visible = !h.any || h.entity == e;
            if (!inner) losFarNow[e] = p.visible;
        } else {
            p.visible = cached->second;
            losFarNow[e] = p.visible;
        }
        p.aware = pedAwareOfHero(e, player);
        out.push_back(p);
    }
    pedGround_ = std::move(ground);
    losFar_ = std::move(losFarNow);
    std::sort(out.begin(), out.end(), [&](const WorldPed& x, const WorldPed& y) {
        const Vec3 a{x.m.r[3].x, x.m.r[3].y, x.m.r[3].z}, b{y.m.r[3].x, y.m.r[3].y, y.m.r[3].z};
        return length(a - center) < length(b - center);
    });
}

void GtaWorld::crowd(Vec3 center, float radius, std::vector<CrowdPed>& out) {
    out.clear();
    const Ped player = PLAYER::PLAYER_PED_ID();
    int arr[1024];
    const int cnt = shv::worldGetAllPeds(arr, 1024);
    for (int i = 0; i < cnt; ++i) {
        const Ped e = arr[i];
        if (e == player || PED::IS_PED_DEAD_OR_DYING(e, true) || PED::IS_PED_IN_ANY_VEHICLE(e, false)) continue;
        Vec3 pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(e, true)));
        pos.y -= kPedOrigin;  // the feet
        if (length(pos - center) > radius) continue;
        out.push_back({e, pos, m(ENTITY::GET_ENTITY_VELOCITY(e))});
    }
}

// The fight (WorldEnemy::fighting), MSM2's actors targeting the hero as GTA's attitude gives them: MSM2's bots join
// the hero's combat when their AI attacks him (alerted, hostile) and leave it when they flee or die; civilians flee and
// never count. GTA's equivalents: its combat AI on the player (IS_PED_IN_COMBAT: a ped attacking or shooting Trevor,
// police after him), a ped Trevor hit until it flees (its AI has not switched to combat or flight yet; a ragdolled ped
// counts), the police peds while Trevor is wanted. CombatTracker then leaves combat by MSM2's rule (CombatEndedQuietTime
// with no attacker).
void GtaWorld::enemies(Vec3 center, float radius, std::vector<WorldEnemy>& out) {
    out.clear();
    // STAND-IN (webbed): a webbed ped's hold ends.
    for (auto it = webbedUntil_.begin(); it != webbedUntil_.end();) {
        const int ped = it->first;
        if (ENTITY::DOES_ENTITY_EXIST(ped) && MISC::GET_GAME_TIMER() < it->second) {
            ++it;
            continue;
        }
        if (ENTITY::DOES_ENTITY_EXIST(ped) && !taken_.count(ped)) {
            ENTITY::FREEZE_ENTITY_POSITION(ped, false);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, false);
        }
        it = webbedUntil_.erase(it);
    }
    const Ped player = PLAYER::PLAYER_PED_ID();
    const bool wanted = PLAYER::GET_PLAYER_WANTED_LEVEL(PLAYER::PLAYER_ID()) > 0;
    int arr[1024];
    const int cnt = shv::worldGetAllPeds(arr, 1024);
    std::unordered_set<int> struck;
    for (int i = 0; i < cnt; ++i) {
        const Ped e = arr[i];
        // A ped the hero's hit killed stays in the fight while its reaction plays (GTA's death comes at its end).
        if (e == player || !PED::IS_PED_HUMAN(e) || PED::IS_PED_DEAD_OR_DYING(e, true)) continue;
        Vec3 pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(e, true)));
        pos.y -= kPedOrigin;
        if (length(pos - center) > radius) continue;
        bool fighting = PED::IS_PED_IN_COMBAT(e, player);
        if (struck_.count(e) && !PED::IS_PED_FLEEING(e)) {
            struck.insert(e);
            fighting = true;
        }
        if (wanted) {
            const int type = PED::GET_PED_TYPE(e);
            fighting |= type == kPedTypeCop || type == kPedTypeSwat || type == kPedTypeArmy;
        }
        out.push_back({e, pos, PED::IS_PED_IN_ANY_VEHICLE(e, false) || PED::IS_PED_ON_MOUNT(e), fighting});
    }
    struck_ = std::move(struck);
    std::sort(out.begin(), out.end(),
              [&](const WorldEnemy& x, const WorldEnemy& y) { return length(x.pos - center) < length(y.pos - center); });
}

// The hit (MSM2's DamagePacket). Every hit of the hero's is a final blow (AGENTS.md "Phase 1 finishing scope": one hit
// per enemy): a ped MSM2 drives (HostEnemies) plays MSM2's reaction first and dies when the reaction hands it back
// (releasePed); any other ped dies now. No GTA reaction (the ped's reaction is MSM2's).
void GtaWorld::hitPed(const PedHit& h) {
    pedHits_.push_back(h);
    struck_.insert(h.entity);
    if (!g_oneHit) PED::APPLY_DAMAGE_TO_PED(h.entity, int(std::lround(h.amount)), false, 0, 0);
    else if (taken_.count(h.entity)) doomed_.insert(h.entity);
    else PED::APPLY_DAMAGE_TO_PED(h.entity, kLethalDamage, false, 0, 0);
}

// STAND-IN for what a web hit shows on a ped the bot host has not taken (the wall stick and the knock-back of a webbed ped are HostWebShooter's and the bot host's:
// MeleeGuests::webWall / webImpact). The web status itself is MSM2's tracker (HostWebShooter). A hit below the limit shows nothing (it puts the ped in the
// fight); a webbed ped lies wrapped (GTA's ragdoll) for the effect's time.

void GtaWorld::webImpact(int ped, const Vec3&) {
    if (!ENTITY::DOES_ENTITY_EXIST(ped) || PED::IS_PED_DEAD_OR_DYING(ped, true) || taken_.count(ped)) return;
    struck_.insert(ped);
}

void GtaWorld::webbed(int ped, const Vec3& dir, float seconds) {
    if (!ENTITY::DOES_ENTITY_EXIST(ped) || PED::IS_PED_DEAD_OR_DYING(ped, true) || taken_.count(ped)) return;
    struck_.insert(ped);
    const int ms = int(std::lround(seconds * 1000.0f));
    const bool again = webbedUntil_.count(ped) != 0;
    webbedUntil_[ped] = MISC::GET_GAME_TIMER() + ms;
    if (again) return;
    PED::SET_PED_TO_RAGDOLL(ped, ms, ms, 0, false, false, false);
    const GVec v = toGta(dir * 4.0f);
    ENTITY::SET_ENTITY_VELOCITY(ped, v.x, v.y, v.z);
}

// MSM2 drives the ped: GTA's tasks cleared, its events blocked, no ragdoll, its position frozen and its collision off
// (the bot's motion is MSM2's, placePed sets it every frame).
void GtaWorld::takePed(int ped) {
    taken_.insert(ped);
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(ped);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, true);
    PED::SET_PED_CAN_RAGDOLL(ped, false);
    ENTITY::FREEZE_ENTITY_POSITION(ped, true);
    ENTITY::SET_ENTITY_COLLISION(ped, false, false);
}

Mat4 GtaWorld::pedMatrix(int ped) {
    Vec3 pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(ped, true)));
    pos.y -= kPedOrigin;
    const Vec3 f = toMsm2(forwardOfHeading(ENTITY::GET_ENTITY_HEADING(ped)));
    return {{{f.z, 0.0f, -f.x, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {f.x, 0.0f, f.z, 0.0f}, {pos.x, pos.y, pos.z, 1.0f}}};
}

// The script runs before the frame's physics step: the entity is drawn one step of its velocity on.
Vec3 GtaWorld::entityLead(int entity) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity)) return {};
    const Vec3 v = toMsm2(g(ENTITY::GET_ENTITY_VELOCITY(entity)));
    return v * MISC::GET_FRAME_TIME();
}

bool GtaWorld::entityMatrix(int entity, Mat4* m) {
    if (!ENTITY::DOES_ENTITY_EXIST(entity)) return false;
    // Entity frame: x right, y forward, z up (GTA). MSM2's rows: right, up, back = right x up.
    const Vec3 pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(entity, true)));
    const Vec3 right = toMsm2(g(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(entity, 1, 0, 0))) - pos;
    const Vec3 up = toMsm2(g(ENTITY::GET_OFFSET_FROM_ENTITY_IN_WORLD_COORDS(entity, 0, 0, 1))) - pos;
    const Vec3 back = cross(right, up);
    *m = {{{right.x, right.y, right.z, 0.0f}, {up.x, up.y, up.z, 0.0f}, {back.x, back.y, back.z, 0.0f}, {pos.x, pos.y, pos.z, 1.0f}}};
    return true;
}

// MSM2's igLoc_* locators the clips' web lines name (docs/re/melee-weblines.md) as GTA's skeleton bones (OURS: the nearest bone of the ped's rig).
bool GtaWorld::pedBone(int ped, uint32_t locator, Vec3* pos) {
    static const std::unordered_map<uint32_t, int> bones = [] {
        const std::pair<const char*, int> names[] = {
            {"igLoc_head", 31086}, {"igLoc_Head", 31086}, {"head", 31086}, {"igLoc_noseOffset", 31086},
            {"igLoc_neck", 39317}, {"igLoc_Neck", 39317},
            {"igLoc_chest", 24818}, {"igLoc_Chest", 24818}, {"igLoc_spine", 24817}, {"igLoc_spine_B", 24816},
            {"igLoc_shoulder_l", 45509}, {"igLoc_LF_uparm", 45509}, {"LF_clavicle", 64729},
            {"igLoc_shoulder_r", 40269}, {"igLoc_RT_uparm", 40269}, {"RT_clavicle", 10706},
            {"igLoc_LF_Hand_Center", 18905}, {"igLoc_RT_Hand_Center", 57005},
            // Kill_v16's line (StartWebLineEvent to the guest's igLoc_attach_a, 0.28 .. 0.79 s): the locator of the thug's shield, which he holds on his left arm; a GTA ped has no
            // shield, so the line ends on his left hand.
            {"igLoc_attach_a", 18905},
            {"igLoc_LF_foot", 14201}, {"igLoc_ankle_l", 14201}, {"LF_foot", 14201}, {"LF_heel", 14201},
            {"igLoc_RT_foot", 52301}, {"igLoc_ankle_r", 52301}, {"igLoc_RT_loleg", 36864}, {"igLoc_LF_loleg", 63931},
            // The web shell's limbs (webblanket.h): the elbows and the hips.
            {"igLoc_LF_loarm", 61163}, {"igLoc_RT_loarm", 28252}, {"igLoc_LF_upleg", 58271}, {"igLoc_RT_upleg", 51826},
            // The web blanket's JointHints that the names above lack.
            {"spine", 24817}, {"igLoc_foot_l", 14201}, {"igLoc_foot_r", 52301}};
        std::unordered_map<uint32_t, int> m;
        for (const auto& n : names) m[msm2::assets::NameHash(n.first)] = n.second;
        return m;
    }();
    const auto it = bones.find(locator);
    if (it == bones.end()) return false;
    *pos = toMsm2(g(PED::GET_PED_BONE_COORDS(ped, it->second, 0.0f, 0.0f, 0.0f)));
    return true;
}

void GtaWorld::placePed(int ped, const Mat4& m) {
    const Vec3 up{m.r[1].x, m.r[1].y, m.r[1].z}, front{m.r[2].x, m.r[2].y, m.r[2].z};
    const GVec at = toGta(Vec3{m.r[3].x + up.x * kPedOrigin, m.r[3].y + up.y * kPedOrigin, m.r[3].z + up.z * kPedOrigin});
    // keepTasks: the clip task stays (0 flushes it, host.cpp's ped set).
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(ped, at.x, at.y, at.z, true, true, false);
    const GQuat q = entityQuaternion(toGta(front), toGta(up));
    ENTITY::SET_ENTITY_QUATERNION(ped, q.x, q.y, q.z, q.w);
}

std::unique_ptr<ClipSink> GtaWorld::pedClips(int ped) {
    auto s = std::make_unique<GtaClipSink>();
    s->ped = ped;
    return s;
}

bool GtaWorld::pedDead(int ped) { return PED::IS_PED_DEAD_OR_DYING(ped, true); }
bool GtaWorld::pedDoomed(int ped) { return doomed_.count(ped) > 0; }

void GtaWorld::pedBotState(int ped, bool airborne, uint32_t flags) { botPeds_[ped] = {airborne, flags}; }

void GtaWorld::pedFight(int ped) { TASK::TASK_COMBAT_PED(ped, PLAYER::PLAYER_PED_ID(), 0, 16); }

constexpr Hash kWeaponUnarmed = 0xA2719263;  // WEAPON_UNARMED

uint32_t GtaWorld::pedWeapon(int ped) {
    Hash w = 0;
    if (!WEAPON::GET_CURRENT_PED_WEAPON(ped, &w, true)) return 0;
    return w == kWeaponUnarmed ? 0 : w;
}

// STAND-IN for MSM2's weapon grab (whipweapon.h): the weapon in the ped's hand is replaced by a free prop of its model that the host places each frame, collision
// off, frozen (the real thing is a DroppedWeapon actor with a MeleeInteractable and a WebAttachedMotion, docs/re/web-yank.md "Round ten"). Without the model in
// memory the weapon is gone from the hand and nothing is shown (handle 0).
World::WeaponTaken GtaWorld::takeWeapon(int ped) {
    const Hash w = pedWeapon(ped);
    if (!w) return {};
    const Hash model = WEAPON::GET_WEAPONTYPE_MODEL(w);
    const Entity inHand = WEAPON::GET_CURRENT_PED_WEAPON_ENTITY_INDEX(ped, true);
    // The hand's position: the weapon object's when GTA has one, else the ped's right hand height.
    const GVec at = inHand ? g(ENTITY::GET_ENTITY_COORDS(inHand, true)) : g(ENTITY::GET_ENTITY_COORDS(ped, true));
    WEAPON::REMOVE_ALL_PED_WEAPONS(ped, true);  // the ped has nothing else to draw
    WeaponTaken out;
    out.taken = true;
    out.hand = toMsm2(at);
    if (!model || !STREAMING::HAS_MODEL_LOADED(model)) return out;
    Object prop = OBJECT::CREATE_OBJECT_NO_OFFSET(model, at.x, at.y, at.z, false, false, true, false);
    if (!prop) return out;
    ENTITY::SET_ENTITY_COLLISION(prop, false, false);
    ENTITY::FREEZE_ENTITY_POSITION(prop, true);
    out.handle = uint32_t(prop);
    return out;
}

void GtaWorld::placeWeapon(uint32_t handle, const Mat4& m) {
    const Object prop = Object(handle);
    if (!handle || !ENTITY::DOES_ENTITY_EXIST(prop)) return;
    const GVec at = toGta(Vec3{m.r[3].x, m.r[3].y, m.r[3].z});
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(prop, at.x, at.y, at.z, true, true, false);
    const GQuat q = entityQuaternion(toGta(Vec3{m.r[2].x, m.r[2].y, m.r[2].z}), toGta(Vec3{m.r[1].x, m.r[1].y, m.r[1].z}));
    ENTITY::SET_ENTITY_QUATERNION(prop, q.x, q.y, q.z, q.w);
}

void GtaWorld::dropWeapon(uint32_t handle, const Vec3& velocity) {
    Object prop = Object(handle);
    if (!handle || !ENTITY::DOES_ENTITY_EXIST(prop)) return;
    ENTITY::FREEZE_ENTITY_POSITION(prop, false);
    ENTITY::SET_ENTITY_DYNAMIC(prop, true);
    ENTITY::SET_ENTITY_COLLISION(prop, true, true);
    const GVec v = toGta(velocity);
    ENTITY::SET_ENTITY_VELOCITY(prop, v.x, v.y, v.z);
    ENTITY::SET_OBJECT_AS_NO_LONGER_NEEDED(&prop);
}

// ---- the web throw's vehicle and ped (webwhip.h): CrossGame's calls, ours
int GtaWorld::aimedVehicle(const Mat4& camera, bool airborne) {
    const GVec eye = toGta(Vec3{camera.r[3].x, camera.r[3].y, camera.r[3].z}), dir = toGta(Vec3{camera.r[2].x, camera.r[2].y, camera.r[2].z});
    return CrossGame::aimedVehicle(PLAYER::PLAYER_PED_ID(), eye, dir, airborne);
}

World::Carryable GtaWorld::carryable(int entity) {
    constexpr float kPedHalf = 0.4f, kPedHalfHeight = 0.9f;  // a standing ped's body
    if (!ENTITY::DOES_ENTITY_EXIST(entity)) return {};
    Carryable c;
    if (ENTITY::IS_ENTITY_A_PED(entity)) {
        // An armed ped is carried too (he was left to MSM2's Web Whip of his weapon; the user, 2026-10-14: "screw weapon grab, just person grab imo").
        if (PED::IS_PED_DEAD_OR_DYING(entity, true) || PED::IS_PED_IN_ANY_VEHICLE(entity, false)) return {};
        c.kind = Carryable::Kind::Ped, c.half = kPedHalf, c.halfHeight = kPedHalfHeight;
    } else if (CrossGame::vehicleBox(entity, &c.half, &c.halfHeight)) {
        c.kind = Carryable::Kind::Vehicle;
    } else {
        return {};
    }
    c.pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(entity, true)));
    if (c.kind == Carryable::Kind::Vehicle) {
        const Hash model = ENTITY::GET_ENTITY_MODEL(entity);
        c.aircraft = VEHICLE::IS_THIS_MODEL_A_HELI(model) || VEHICLE::IS_THIS_MODEL_A_PLANE(model);
    }
    return c;
}

void GtaWorld::carryTake(int entity) {
    if (cross_) cross_->carryTake(entity);
}

void GtaWorld::carryMove(int entity, const Vec3& to, float dt, float turn) {
    // `turn` is the speed of atan2(x, z) in MSM2's axes: from GTA's south toward its east, a positive turn about GTA's z (coords.h).
    if (cross_) cross_->carryMove(entity, toGta(to), dt, turn);
}

void GtaWorld::carryLean(int entity, const Vec3& toward, float rate) {
    if (cross_) cross_->carryLean(entity, toGta(toward), rate);
}
void GtaWorld::carryThrow(int entity, const Vec3& velocity) {
    if (cross_) cross_->carryThrow(entity, toGta(velocity));
}

void GtaWorld::carryDrop(int entity) {
    if (cross_) cross_->carryDrop(entity);
}

void GtaWorld::releasePed(int ped, bool ragdoll, const Vec3& velocity) {
    botPeds_.erase(ped);
    taken_.erase(ped);
    const bool doomed = doomed_.erase(ped) > 0;  // the hero hit it (hitPed): the hand-back is its death
    ENTITY::FREEZE_ENTITY_POSITION(ped, false);
    ENTITY::SET_ENTITY_COLLISION(ped, true, true);
    PED::SET_PED_CAN_RAGDOLL(ped, true);
    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(ped, false);
    TASK::CLEAR_PED_TASKS(ped);
    if (!ragdoll && !doomed) return;
    // Euphoria's balance task (type 0 relaxes, 1 holds the pose stiff); 1-4 s on the ground before GTA's get-up.
    PED::SET_PED_TO_RAGDOLL(ped, 1000, 4000, 0, false, false, false);
    const GVec v = toGta(velocity);
    ENTITY::SET_ENTITY_VELOCITY(ped, v.x, v.y, v.z);
    if (doomed) PED::APPLY_DAMAGE_TO_PED(ped, kLethalDamage, false, 0, 0);
}

void GtaWorld::releaseAll() {
    const std::vector<int> peds(taken_.begin(), taken_.end());
    for (int ped : peds) {
        if (ENTITY::DOES_ENTITY_EXIST(ped)) releasePed(ped, false, {});
        taken_.erase(ped);
    }
    taken_.clear();
    doomed_.clear();
    botPeds_.clear();
    webbedUntil_.clear();
}

}  // namespace msm2host
