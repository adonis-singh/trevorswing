#include "webshot.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace msm2host {

namespace {

constexpr const char* kBallModel = "objects/fx/webs/gadget_impactweb/ig_impactweb_projectile_01.model";

// OURS (webshot.h): the ball at the hand is a quarter of its length and grows to the whole over its first 0.42 m of flight.
constexpr float kBallStart = 0.25f;
constexpr float kBallAlpha = 240.0f;
// The trail: its half width, its alpha in flight (the footage's line is a pixel or two across at 9 m and faint against the floor).
constexpr float kTrailHalf = 0.006f, kTrailAlpha = 170.0f;
// The shreds and the mist (OURS).
constexpr uint32_t kShredsSmall = 6, kShredsBig = 30, kPuffs = 7;
constexpr float kLifeSmall = 0.3f, kLifeBig = 0.5f, kPuffLife = 0.4f;

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
Vec3 unit(Vec3 a, Vec3 otherwise) {
    const float l = length(a);
    return l > 1e-6f ? mul(a, 1.0f / l) : otherwise;
}

// A deterministic stream of 0 .. 1 floats from a shot's number (xorshift).
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 0x9e3779b9u) { next(); }
    uint32_t next() {
        s ^= s << 13, s ^= s >> 17, s ^= s << 5;
        return s;
    }
    float one() { return float(next() & 0xffffffu) / 16777216.0f; }
    Vec3 sphere() {
        const float z = 2.0f * one() - 1.0f, a = 6.2831853f * one(), r = std::sqrt(std::fmax(0.0f, 1.0f - z * z));
        return {r * std::cos(a), z, r * std::sin(a)};
    }
};

}  // namespace

WebShotFx::WebShotFx(const msm2::assets::Archives& archives) {
    const msm2::assets::Model model = msm2::assets::LoadModel(archives, kBallModel);
    if (model.meshes.empty()) throw std::runtime_error("web shot: the projectile model has no mesh");
    for (const msm2::assets::ModelMesh& me : model.meshes) {
        const auto at = [&](uint16_t i) {
            int16_t q[3];
            std::memcpy(q, me.verts.data() + 16 * size_t(i), 6);
            return Vec3{q[0] * me.positionScale, q[1] * me.positionScale, q[2] * me.positionScale};
        };
        for (size_t i = 0; i + 2 < me.idx.size(); i += 3) {
            Tri t{at(me.idx[i]), at(me.idx[i + 1]), at(me.idx[i + 2])};
            // Wound outward from the model's axis (the z line): the body is closed.
            const Vec3 c = mul(add(add(t.a, t.b), t.c), 1.0f / 3.0f);
            if (dot(cross(sub(t.b, t.a), sub(t.c, t.a)), {c.x, c.y, 0.0f}) < 0.0f) std::swap(t.b, t.c);
            ball_.push_back(t);
        }
    }
}

void WebShotFx::reset() {
    flying_.clear();
    bursts_.clear();
    hits_.clear();
    tris_.clear();
    rows_.clear();
    flights_.clear();
}

void WebShotFx::frame(const std::vector<WebShot>& shots, float dt, const Vec3& eye, const std::array<Vec3, 2>* hands) {
    tris_.clear();
    rows_.clear();
    ++frame_;
    for (auto& [ped, h] : hits_) h.since += dt;
    for (Fly& f : flying_)
        if (f.ended) f.since += dt;
    for (Burst& b : bursts_) b.age += dt;
    if (hands)
        for (Fly& f : flying_) f.start = (*hands)[f.right ? 1 : 0];
    for (const WebShot& s : shots) {
        auto it = std::find_if(flying_.begin(), flying_.end(), [&](const Fly& f) { return f.id == s.id; });
        if (it == flying_.end()) {
            flying_.push_back({s.id, s.origin, s.pos, s.dir});
            it = flying_.end() - 1;
            it->right = s.right;
            it->start = hands ? (*hands)[s.right ? 1 : 0] : s.origin;
            it->lead = sub(it->start, s.origin);
            WebShotFlight fl;
            fl.id = s.id, fl.origin = s.origin, fl.start = it->start, fl.firstFrame = frame_;
            flights_.push_back(fl);
            if (flights_.size() > 256) flights_.erase(flights_.begin());
        }
        Fly& f = *it;
        f.nose = s.pos;
        f.dir = unit(s.dir, f.dir);
        f.travelled = length(sub(s.pos, f.origin));
        for (WebShotFlight& fl : flights_)
            if (fl.id == s.id) {
                fl.lastFrame = frame_, fl.end = s.pos;
                if (s.ended) fl.ended = true, fl.hitPed = s.hitPed;
            }
        if (s.ended && !f.ended) {
            f.ended = true, f.since = 0.0f;
            uint32_t number = 1;
            if (s.hitPed) {
                Hits& h = hits_[s.hitPed];
                if (h.count == 0 || h.since > kHitWindow) h.count = 0;
                number = ++h.count;
                h.since = 0.0f;
            }
            for (WebShotFlight& fl : flights_)
                if (fl.id == s.id) fl.hitNumber = number;
            bursts_.push_back({s.id, s.pos, f.dir, 0.0f, number});
        }
    }
    const Vec3 sun = unit({0.3f, 0.9f, 0.3f}, {0, 1, 0});  // MSM2's up
    const auto facing = [&](Vec3 a, Vec3 b, Vec3 c) { return dot(cross(sub(b, a), sub(c, a)), sub(eye, a)) > 0.0f; };
    const auto push = [&](Vec3 a, Vec3 b, Vec3 c, uint8_t r, uint8_t g, uint8_t bl, uint8_t alpha) {
        if (!facing(a, b, c)) std::swap(b, c);
        tris_.push_back({toGta(a), toGta(b), toGta(c), r, g, bl, alpha});
    };
    // The balls and their trails.
    for (const Fly& f : flying_) {
        // The ball's drawn nose: the flight's, with the gap to the drawn hand at the creation fading over the first kLeadDistance metres (no gap once it hit).
        const Vec3 nose = f.ended ? f.nose : add(f.nose, mul(f.lead, std::fmax(0.0f, 1.0f - f.travelled / kLeadDistance)));
        if (!f.ended) {
            const float stretch = std::clamp(kBallStart + (1.0f - kBallStart) * f.travelled / kBallLength, kBallStart, 1.0f);
            const Vec3 up = std::fabs(f.dir.y) > 0.98f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            const Vec3 r = unit(cross(up, f.dir), {1, 0, 0}), u = cross(f.dir, r);
            const auto place = [&](Vec3 p) {
                return add(nose, add(add(mul(r, p.x), mul(u, p.y)), mul(f.dir, p.z * stretch)));
            };
            uint32_t n = 0;
            for (const Tri& t : ball_) {
                const Vec3 a = place(t.a), b = place(t.b), c = place(t.c);
                if (!facing(a, b, c)) continue;
                const Vec3 nrm = unit(cross(sub(b, a), sub(c, a)), {0, 1, 0});
                const float lit = 0.5f + 0.5f * std::fmax(0.0f, dot(nrm, sun));
                const uint8_t v = uint8_t(std::min(255.0f, 150.0f + 105.0f * lit * lit));
                tris_.push_back({toGta(a), toGta(b), toGta(c), v, v, uint8_t(std::min(255, v + 6)), uint8_t(kBallAlpha)});
                ++n;
            }
            rows_.push_back({f.id, kBallKind, toGta(f.start), toGta(nose), kBallLength * stretch, n});
        }
        // The trail from the hand to the ball's nose, or to where it hit.
        const Vec3 d = sub(nose, f.start);
        const float len = length(d);
        const float fade = f.ended ? std::fmax(0.0f, 1.0f - f.since / kTrailFade) : 1.0f;
        if (len > 0.05f && fade > 0.0f) {
            const Vec3 mid = add(f.start, mul(d, 0.5f));
            const Vec3 side = mul(unit(cross(d, sub(eye, mid)), {0, 1, 0}), kTrailHalf);
            const Vec3 a = sub(f.start, side), b = add(f.start, side), c = add(nose, side), e = sub(nose, side);
            const uint8_t alpha = uint8_t(kTrailAlpha * fade);
            push(a, b, c, 232, 234, 238, alpha);
            push(a, c, e, 232, 234, 238, alpha);
            rows_.push_back({f.id, kTrailKind, toGta(f.start), toGta(nose), kTrailAlpha * fade, 2});
        }
    }
    // The bursts: shreds thrown back and round from where the shot landed, and for the hit that sticks him a mist.
    for (const Burst& b : bursts_) {
        const bool big = b.number >= kBigBurstHit;
        const float life = big ? kLifeBig : kLifeSmall;
        if (b.age > life) continue;
        uint32_t n = 0;
        Rng rng(b.id);
        const uint32_t shreds = big ? kShredsBig : kShredsSmall;
        for (uint32_t k = 0; k < shreds; ++k) {
            const Vec3 v = unit(add(mul(b.dir, -0.4f), rng.sphere()), {0, 1, 0});
            const float speed = (big ? 2.0f : 1.2f) + (big ? 4.0f : 2.5f) * rng.one(), len = 0.12f + 0.2f * rng.one();
            const float t = b.age;
            const Vec3 p = add(add(b.at, mul(v, speed * t)), {0.0f, -2.0f * t * t, 0.0f});
            const Vec3 side = mul(unit(cross(v, sub(eye, p)), {1, 0, 0}), 0.009f);
            const uint8_t alpha = uint8_t(230.0f * (1.0f - t / life));
            push(add(p, side), sub(p, side), sub(p, mul(v, len)), 242, 242, 246, alpha);
            ++n;
        }
        if (big && b.age < kPuffLife) {
            const Vec3 w = unit(sub(eye, b.at), {0, 0, 1});
            const Vec3 up = std::fabs(w.y) > 0.98f ? Vec3{1, 0, 0} : Vec3{0, 1, 0};
            const Vec3 r = unit(cross(up, w), {1, 0, 0}), u = cross(w, r);
            for (uint32_t k = 0; k < kPuffs; ++k) {
                const Vec3 o = mul(rng.sphere(), 0.12f * rng.one());
                const Vec3 c = add(b.at, add(o, mul(r, 0.5f * (rng.one() - 0.5f) * b.age)));
                const float R = 0.1f + 0.45f * b.age / kPuffLife * (0.7f + 0.6f * rng.one());
                const uint8_t alpha = uint8_t(60.0f * (1.0f - b.age / kPuffLife));
                // A round puff: an octagon fanned from its centre.
                constexpr int kSides = 8;
                for (int i = 0; i < kSides; ++i) {
                    const float a0 = 6.2831853f * float(i) / kSides, a1 = 6.2831853f * float(i + 1) / kSides;
                    const Vec3 e0 = add(c, add(mul(r, R * std::cos(a0)), mul(u, R * std::sin(a0)))), e1 = add(c, add(mul(r, R * std::cos(a1)), mul(u, R * std::sin(a1))));
                    push(c, e0, e1, 238, 238, 240, alpha);
                }
                n += kSides;
            }
        }
        rows_.push_back({b.id, kBurstKind, toGta(b.at), toGta(b.at), b.age, n});
    }
    std::erase_if(flying_, [](const Fly& f) { return f.ended && f.since > kTrailFade; });
    std::erase_if(bursts_, [](const Burst& b) { return b.age > kLifeBig; });
}

}  // namespace msm2host
