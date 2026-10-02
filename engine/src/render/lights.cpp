#include "lights.h"

#include <algorithm>
#include <cmath>

namespace tse {

namespace {

constexpr uint8_t kPoint = 1, kSpot = 2, kCapsule = 4;

namespace LF {  // CLightSource flags (light +0x64)
constexpr uint32_t Exterior = 2, NoLocationFlags = 0x2004018, KeepDim = 0x40001000, CullPlane = 0x40000, NoOcclusion = 0x80000000;
}

// The scan lists an entity up to 5 m past its range, at alpha 0 (visscan persp_mazebank_close 2300: every alpha-0
// entry, light entities included, is 0.2..4.9 m past lodDist x lodScale + 20, the nearest unlisted light 8 m).
constexpr float kLightEntityListMargin = 5.0f;
constexpr uint32_t kLodOrphanHd = 5;  // rage::eLodType of light entities

// lights.cutoff.{distance, shadow.distance, specular.distance, volumetric.distance} (fn_3fc450; the keys are absent from
// visualsettings.dat, the values are those of the process dump at 0x143d3ef70)
constexpr float kCutoff[4] = {1000.0f, 1001.0f, 1002.0f, 1003.0f};
// fn_3f4600's light cutoff for a light with an owner (+0xe8), outside interiors, without a light fade distance and
// without flags 0x6000018 (0x14288866c, 50 in the dump; lights_peek persp_street_level 2300: GTA's 6 lights are within 43 m)
constexpr float kOwnedCutoff = 50.0f;
constexpr uint32_t kOwnedCutoffExempt = 0x6000018;
constexpr float kFadeRange = 10.0f;  // 0x1425e9fe0
// LOD light distance scale of fn_404210: max(1, 0.5 x [0x143d39ec0] + 0x1008); +0x1008 read 1.0 at every oracle camera
constexpr float kLodDistScale = 1.0f;
constexpr float kLodSmallRange = 250.0f;  // lodlight.small.range (0x1428886d8)

// Corona fade-out of small LOD lights and of the coronas of interior entity lights (fn_2c15c0, fn_400100): 0 within
// range - 250, 1 at range (d2: squared distance, range: the small category's scaled range).
float lodSmallFade(float d2, float range) {
    constexpr float r2 = kLodSmallRange * kLodSmallRange;
    return std::clamp((d2 - (range * range - r2)) / r2, 0.0f, 1.0f);
}

Vec3 sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
float dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 scale(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 normOrZero(Vec3 v) {
    float l2 = dot(v, v);
    return l2 == 0.0f ? Vec3{0, 0, 0} : scale(v, 1.0f / std::sqrt(l2));
}
uint32_t rotl(uint32_t v, int k) { return (v << k) | (v >> (32 - k)); }

// fn_787480: Bob Jenkins' lookup3 hashword
uint32_t hashword(const uint32_t* k, uint32_t n, uint32_t seed) {
    uint32_t a, b, c;
    a = b = c = 0xdeadbeefu + (n << 2) + seed;
    for (; n > 3; n -= 3, k += 3) {
        a += k[0], b += k[1], c += k[2];
        a -= c, a ^= rotl(c, 4), c += b;
        b -= a, b ^= rotl(a, 6), a += c;
        c -= b, c ^= rotl(b, 8), b += a;
        a -= c, a ^= rotl(c, 16), c += b;
        b -= a, b ^= rotl(a, 19), a += c;
        c -= b, c ^= rotl(b, 4), b += a;
    }
    if (n == 0) return c;
    if (n == 3) c += k[2];
    if (n >= 2) b += k[1];
    a += k[0];
    c ^= b, c -= rotl(b, 14);
    a ^= c, a -= rotl(c, 11);
    b ^= a, b -= rotl(a, 25);
    c ^= b, c -= rotl(b, 16);
    a ^= c, a -= rotl(c, 4);
    b ^= a, b -= rotl(a, 14);
    c ^= b, c -= rotl(b, 24);
    return c;
}

Vec3 rotate(const Mat34& m, Vec3 v) {
    return {m.m[0] * v.x + m.m[1] * v.y + m.m[2] * v.z, m.m[4] * v.x + m.m[5] * v.y + m.m[6] * v.z, m.m[8] * v.x + m.m[9] * v.y + m.m[10] * v.z};
}

// An entity's world box: the archetype box under the entity matrix, in fn_b63b20's operation order
void worldBox(const Mat34& em, const fmt::Archetype& a, Vec3& mn, Vec3& mx) {
    float h[3], c[3], lo[3], hi[3];
    for (int i = 0; i < 3; i++) c[i] = (a.bbMin[i] + a.bbMax[i]) * 0.5f, h[i] = (a.bbMax[i] - a.bbMin[i]) * 0.5f;
    for (int r = 0; r < 3; r++) {
        const float* m = &em.m[4 * r];
        float centre = ((c[0] * m[0] + m[3]) + c[1] * m[1]) + c[2] * m[2];
        float extent = (h[1] * std::fabs(m[1]) + h[0] * std::fabs(m[0])) + h[2] * std::fabs(m[2]);
        lo[r] = centre - extent, hi[r] = centre + extent;
    }
    mn = {lo[0], lo[1], lo[2]}, mx = {hi[0], hi[1], hi[2]};
}

// fn_b63b20: the hash a light source stores for the LOD light job (fn_3fa7b0), equal to its LOD light's hash: the
// owning entity's world box x 10, truncated, and the light's index among the archetype's 2d effects
uint32_t ownerLightHash(Vec3 mn, Vec3 mx, uint32_t index) {
    auto q = [](float v) { return static_cast<uint32_t>(static_cast<int>(v * 10.0f)); };
    uint32_t k[7] = {q(mn.x), q(mn.y), q(mn.z), q(mx.x), q(mx.y), q(mx.z), index};
    return hashword(k, 7, 0);
}

// fn_3ef990: world box of a light (radius padded by 0.029 x radius, 0.058 for points). Spot: the cone of the outer
// angle around dir, apex moved back by the pad, per axis cos(clamp(acos(d) -+ angle)) (std::acos / std::cos for the
// game's polynomial approximations). Capsule: the segment grown by the padded radius.
void lightBox(uint8_t type, Vec3 p, Vec3 d, float radius, float outerDeg, float extent, Vec3& mn, Vec3& mx) {
    float pad = (type == kPoint ? 0.058f : 0.029f) * radius, r = radius + pad;
    if (type == kSpot) {
        float th = outerDeg * 0.017453292f, R = r + pad;
        const float dv[3] = {d.x, d.y, d.z}, pv[3] = {p.x - pad * d.x, p.y - pad * d.y, p.z - pad * d.z};
        float lo[3], hi[3];
        for (int i = 0; i < 3; i++) {
            float a = std::acos(std::clamp(dv[i], -1.0f, 1.0f));
            lo[i] = std::cos(std::clamp(a + th, 1.5707964f, 3.1415927f)) * R + pv[i];
            hi[i] = std::cos(std::clamp(a - th, 0.0f, 1.5707964f)) * R + pv[i];
        }
        mn = {lo[0], lo[1], lo[2]}, mx = {hi[0], hi[1], hi[2]};
        return;
    }
    if (type == kCapsule && extent > 0.0f) {
        Vec3 a = {p.x + d.x * extent * 0.5f, p.y + d.y * extent * 0.5f, p.z + d.z * extent * 0.5f};
        Vec3 b = {p.x - d.x * extent * 0.5f, p.y - d.y * extent * 0.5f, p.z - d.z * extent * 0.5f};
        mn = {std::min(a.x, b.x) - r, std::min(a.y, b.y) - r, std::min(a.z, b.z) - r};
        mx = {std::max(a.x, b.x) + r, std::max(a.y, b.y) + r, std::max(a.z, b.z) + r};
        return;
    }
    mn = {p.x - r, p.y - r, p.z - r}, mx = {p.x + r, p.y + r, p.z + r};
}

// fn_3fff40: on/off by the hour bits of timeFlags, cross-fading over the last minute of the hour before a change.
float timeFade(uint32_t timeFlags, const Conditions& c) {
    int h = c.hour, next = (h + 1) % 24;
    bool on = (timeFlags >> h) & 1, onNext = (timeFlags >> next) & 1;
    float t = c.second / 60.0f + c.minute - 59.0f;
    if (!onNext) return on ? (t < 0.0f ? 1.0f : 1.0f - std::min(t, 1.0f)) : 0.0f;
    return on ? 1.0f : (t < 0.0f ? 0.0f : std::min(t, 1.0f));
}

// fn_3f4060: 0 before a and from d on, 1 from b to c, linear between (hours, wrapped from a over 24).
float hourWindow(float a, float b, float c, float d, const Conditions& cond) {
    float t = static_cast<float>(cond.hour) + (static_cast<float>(cond.minute) / 60.0f + static_cast<float>(cond.second) / 3600.0f);
    float x = std::fmod(t - a + 24.0f, 24.0f), bb = std::fmod(b - a + 24.0f, 24.0f), cc = std::fmod(c - a + 24.0f, 24.0f),
          dd = std::fmod(d - a + 24.0f, 24.0f);
    if (0.0f >= x || x >= dd) return 0.0f;
    if (x >= bb && cc >= x) return 1.0f;
    return bb >= x ? x / bb : (x - dd) / (cc - dd);
}

// fn_3ff4a0: flashiness pattern; scales fade, returns whether the light is in its on phase. x, y: light position.
// Not reproduced: flashiness 14 follows the radio beat when music plays (the no-music branch is taken), 18 and 19
// draw from the CRT rand() (a fixed LCG here) and are forced on during the weather state of fn_2e41b0.
bool flashiness(uint8_t pattern, float x, float y, uint32_t timer, float& fade) {
    static uint32_t randState = 1;
    auto crtRand = [] {
        randState = randState * 214013u + 2531011u;
        return static_cast<int>((randState >> 16) & 0x7fff);
    };
    switch (pattern) {
        case 0: return true;
        case 7:
        case 8: return false;
        case 9: return (timer & 0x1fc) <= 0x3b;
        case 10: return false;  // fRam1447125b4 (lightning flash) is 0 outside storms
        case 11:
        case 12:
        case 13: {
            int v = (static_cast<int>(y * 10.0f) + static_cast<int>(x * 20.0f) + pattern * 0xd05 + static_cast<int>(timer) - 0x8f37) % 10000;
            int k = v * 9 / 10000;
            if (static_cast<unsigned>(k - 1) < 2) return true;
            float f = static_cast<float>(v - k * 1111) / 1111.0f;
            if (k == 3) return fade *= 1.0f - f, true;
            if (k != 0) return false;
            fade *= f;
            return true;
        }
        default: break;
    }
    uint32_t q = timer / 33, q1 = q + (timer < 33);
    uint32_t mixed = ((q << 16) | (q >> 16)) ^ q;
    auto hashed = [&] { return static_cast<float>(static_cast<uint32_t>(mixed + uint64_t(q1) * 0x5cdcfaa7u) & 0x7fffff) * 1.1920929e-07f; };
    switch (pattern) {
        case 1:
        case 2:
        case 6: return !((timer & 0x1800) == 0 && (q & 0x60) == 0);
        case 3:
        case 14: return (timer & 0x200) != 0;
        case 4: return (timer & 0x400) != 0;
        case 5: return (timer & 0x800) != 0;
        case 15: fade *= hashed() * 0.14999998f + 0.85f; return true;
        case 16:
            if ((q & 0x3f) == 1) fade *= 0.5f;
            else if ((q & 0x3f) != 0) fade = 0.0f;
            return false;
        case 17: fade *= hashed() * 0.5f + 0.5f; return true;
        case 18: {
            int r = crtRand();
            float f = (static_cast<float>(r) / 32767.0f + static_cast<float>(r) / 32767.0f - 1.0f) * ((q & 1) ? -8.0f : 8.0f);
            fade *= std::clamp(f, -1.0f, 1.0f) * 0.5f + 0.5f;
            return true;
        }
        case 19: fade *= static_cast<float>(crtRand() & 0x1f) * -0.012f + 1.0f; return true;
        case 20:
            if (q & 3) return fade = 0.0f, false;
            return true;
        default: return false;
    }
}

}  // namespace

bool Frustum::sphere(Vec3 c, float r) const {
    for (const auto& n : planes)
        if (n[0] * c.x + n[1] * c.y + n[2] * c.z + n[3] < -r) return false;
    return true;
}

bool Frustum::box(Vec3 mn, Vec3 mx) const {
    for (const auto& n : planes)
        if ((n[0] < 0.0f ? mn.x : mx.x) * n[0] + (n[1] < 0.0f ? mn.y : mx.y) * n[1] + (n[2] < 0.0f ? mn.z : mx.z) * n[2] + n[3] < 0.0f) return false;
    return true;
}

SceneLights::SceneLights(const Cache& c)
    : lights_(c.drawables.get<fmt::Light>("lights")),
      archetypeEffects_(c.world.get<uint32_t>("archetypeeffects")),
      lod_(c.world.get<fmt::LodLight>("lodlights")),
      grid_(c.heightmap.get<fmt::HeightmapGrid>("grid")[0]),
      minHeights_(c.heightmap.bytes("minheights")) {
    size_t nd = c.drawables.get<fmt::Drawable>("drawables").size();
    start_.assign(nd + 1, 0);
    for (const auto& l : lights_) {
        if (l.drawable >= nd) fatal("light of drawable " + std::to_string(l.drawable) + " out of range");
        start_[l.drawable + 1]++;
    }
    for (size_t i = 0; i < nd; i++) start_[i + 1] += start_[i];
    for (size_t i = 1; i < lights_.size(); i++)
        if (lights_[i].drawable < lights_[i - 1].drawable) fatal("lights section not ordered by drawable");

    entityLights_ = c.world.get<fmt::Light>("entitylights");
    size_t ne = c.world.get<fmt::Entity>("entities").size();
    entityStart_.assign(ne + 1, 0);
    for (const auto& l : entityLights_) {
        if (l.drawable >= ne) fatal("entity light of entity " + std::to_string(l.drawable) + " out of range");
        entityStart_[l.drawable + 1]++;
    }
    for (size_t i = 0; i < ne; i++) entityStart_[i + 1] += entityStart_[i];
    for (size_t i = 1; i < entityLights_.size(); i++)
        if (entityLights_[i].drawable < entityLights_[i - 1].drawable) fatal("entitylights section not ordered by entity");
}

const fmt::Light& SceneLights::entityLight(uint32_t entity, const fmt::Light& archetypeLight) const {
    if (archetypeLight.lightHash == 0) return archetypeLight;
    for (uint32_t i = entityStart_[entity]; i < entityStart_[entity + 1]; i++) {
        const fmt::Light& l = entityLights_[i];
        if (l.lightHash != archetypeLight.lightHash) continue;
        if (l.boneId != archetypeLight.boneId) fatal("entity light effect on another bone than its archetype light");
        return l;
    }
    return archetypeLight;
}

LightList SceneLights::build(const WorldView& world, std::span<const VisibleEntity> entities, const std::array<float, 7>& lodScale,
                             Vec3 eye, const Conditions& cond, const LightTc& tc, const Frustum& frustum, const Occlusion& occlusion,
                             const CoronaSettings& cs) const {
    struct Kept {
        float key;
        DeferredLight light;
        uint32_t hash;
    };
    std::vector<Kept> list;
    std::vector<std::pair<float, CubeLight>> cube;
    LightList out;
    float lodSmall = kLodDistScale * kLodSmallRange * lodRangeScale(eye);
    for (const VisibleEntity& v : entities) {
        const auto& e = world.entities[v.entity];
        const auto& a = world.archetypes[e.archetype];
        if (a.drawable == fmt::kNone || start_[a.drawable] == start_[a.drawable + 1]) continue;
        Mat34 em = entityMatrix(e, false);
        // the scan makes light entities only for entities it lists (visscan gta_raycast_car 2300: every Legion light
        // prop off screen has none); the main view's frustum test on the world box. Not ported: entities listed for
        // another view only (view mask bit 0, 2 of GTA's 20 Legion lights).
        Vec3 boxMin, boxMax;
        worldBox(em, a, boxMin, boxMax);
        if (!frustum.box(boxMin, boxMax)) continue;
        float lightRange = world.lodDist(v.entity) * lodScale[kLodOrphanHd] + 20.0f + kLightEntityListMargin;
        for (uint32_t li = start_[a.drawable]; li < start_[a.drawable + 1]; li++) {
            const fmt::Light& at = entityLight(v.entity, lights_[li]);
            // fn_3ffa50: time of day, then flashiness (an off phase leaves 0.0001)
            float fade = timeFade(at.timeFlags, cond);
            if (fade <= 0.0f) continue;
            // fn_401790: bone lights use the bone's object matrix, others the entity matrix; the position is not
            // scaled, direction and tangent of entity lights are (world x, y by scaleXY, z by scaleZ)
            bool bone = at.boneId != 0xffff;
            Mat34 lm = bone ? em * Mat34::from(lights_[li].bone) : em;
            Vec3 pos = lm.apply({at.pos[0], at.pos[1], at.pos[2]});
            if (!flashiness(at.flashiness, pos.x, pos.y, cond.timerMs, fade)) fade = 0.0001f;
            if (!(fade > 0.0f)) continue;
            auto toWorldDir = [&](const float* d) {
                Vec3 w = rotate(lm, {d[0], d[1], d[2]});
                if (!bone) w = {w.x * e.scaleXY, w.y * e.scaleXY, w.z * e.scaleZ};
                return normOrZero(w);
            };

            // fn_400560: CLightAttr -> CLightSource (exterior, entity colour override and the flag-0x200 tint unused)
            if (at.flags & 0x200) fatal("light flag 0x200 (global light tint 0x14481c3a0) not ported");
            uint8_t type = at.type;
            if (type != kPoint && type != kSpot && type != kCapsule) fatal("light type " + std::to_string(type));
            uint32_t flags = at.flags;
            flags = (flags & LF::NoLocationFlags) ? (flags & ~3u) : ((flags & ~3u) | LF::Exterior);
            Vec3 colour{at.colour[0] / 255.0f, at.colour[1] / 255.0f, at.colour[2] / 255.0f};
            float intensity = at.intensity * fade;
            float radius = at.falloff;
            float falloffExp = at.falloffExponent == 0.0f ? 1e-6f : at.falloffExponent;
            Vec3 dir{0, 0, 1}, tan{0, 1, 0};
            float cosInner = 0, cosOuter = 0, extent = 0, outerDeg = 0;
            if (type == kSpot) {
                outerDeg = at.coneOuterAngle < 1.0f ? 1.0f : std::min(at.coneOuterAngle, 89.0f);
                float inner = at.coneInnerAngle < 1.0f ? 1.0f : std::min(at.coneInnerAngle, outerDeg - 1.0f);
                cosInner = std::cos(inner * 0.017453292f);
                cosOuter = std::cos(outerDeg * 0.017453292f);
            }
            if (type == kCapsule) extent = at.extent[0];
            if (type == kSpot || type == kCapsule) dir = toWorldDir(at.direction), tan = toWorldDir(at.tangent);
            Vec4f plane{0, 0, 0, 0};
            if (flags & LF::CullPlane) {
                Vec3 n = rotate(lm, {at.cullingPlane[0], at.cullingPlane[1], at.cullingPlane[2]});
                if (!bone) n = {n.x * e.scaleXY, n.y * e.scaleXY, n.z * e.scaleZ};
                float off = at.cullingPlane[3];
                plane = {n.x, n.y, n.z, -dot(sub(pos, scale(n, off)), n)};
            }

            // the light entity's centre: a spot's box centre, half its falloff along the direction (visscan
            // persp_mazebank_close 2300: the listed distances of the dt1_21 roof spots, falloff 100 and 15, to 0.1 m)
            Vec3 centre = type == kSpot ? Vec3{pos.x + dir.x * radius * 0.5f, pos.y + dir.y * radius * 0.5f, pos.z + dir.z * radius * 0.5f} : pos;
            if (dot(sub(centre, eye), sub(centre, eye)) > lightRange * lightRange) continue;

            float dist = std::sqrt(dot(sub(pos, eye), sub(pos, eye)));
            const uint8_t fadeBytes[4] = {at.lightFadeDistance, at.shadowFadeDistance, at.specularFadeDistance, at.volumetricFadeDistance};
            float cutoff[4] = {kCutoff[0], kCutoff[1], kCutoff[2], kCutoff[3]};
            if (!(flags & kOwnedCutoffExempt)) cutoff[0] = kOwnedCutoff;
            float fades[4];
            for (int i = 0; i < 4; i++) fades[i] = std::clamp(((fadeBytes[i] > 0 ? fadeBytes[i] : cutoff[i]) - dist) / kFadeRange, 0.0f, 1.0f);
            // fn_3fa6b0 (light entity +0xc0 bit 7 clear on every light entity of the visscan): the owning entity's alpha
            // (0x1428b1370 = i/255) fades lights with a light fade distance and lights in an interior (CLightSource flag
            // 1, not ported); it returns 1 for the others
            bool ownFade = at.lightFadeDistance != 0;
            float fade0 = ownFade ? std::min(fades[0], v.alpha / 255.0f) : 1.0f;

            // fn_400100, after fn_3ef140 faded the source's intensity in place
            float srcIntensity = intensity * fade0;
            if (at.coronaSize > 0.0f && srcIntensity > 0.0f && at.coronaIntensity > 0.0f && out.coronas.size() < kMaxCoronas) {
                float reach = type == kCapsule ? radius + radius + extent : radius;
                uint8_t big = (at.flags & 0x400000) ? 2 : (at.flags & 0x10000000) ? 1 : (srcIntensity >= 1.0f && reach >= 10.0f);
                uint32_t cf = (type == kSpot ? 2u | (big ? 0x20u : 0u) : 0u) | ((at.flags >> 14) & 8) | ((at.flags >> 16) & 1);
                // the size ramp of the unfaded branch, (coronaSize - lod size) x clamp((fn_3fa6b0 - 0.75) x 4) + lod size,
                // gives coronaSize since fn_3fa6b0 returns 1 there
                float ci = srcIntensity * cs.spriteBrightness;
                if (ownFade) ci *= fade0;
                else if (big == 0) ci *= 1.0f - lodSmallFade(dot(sub(pos, eye), sub(pos, eye)), lodSmall);
                ci *= at.coronaIntensity;
                float size = 2.5f * cs.spriteSize * at.coronaSize;
                uint32_t argb = 0xff000000u | uint32_t(at.colour[0]) << 16 | uint32_t(at.colour[1]) << 8 | at.colour[2];
                if (size != 0.0f && ci > 0.0f) {
                    auto deg = [](float a) { return static_cast<uint32_t>(static_cast<int>(a < 0.0f ? 0.0f : std::min(a, 90.0f))); };
                    Vec3 n = normOrZero(dir);
                    out.coronas.push_back({{pos.x, pos.y, pos.z}, cf | deg(at.coneInnerAngle) << 24 | (deg(at.coneOuterAngle) & 0xff) << 16,
                                           {n.x, n.y, n.z, 1.0f}, size, argb, ci, cs.zBiasFromFinalSizeMultiplier * size});
                }
            }

            // fn_3ef140: drop empty lights, distance fades (fn_3f4600), fade-out of the intensity (fn_3fa6b0), cull
            if (radius <= 0.001f) continue;
            if (intensity < 0.001f && !(flags & LF::KeepDim)) continue;
            if (fades[0] == 0.0f) continue;
            intensity *= fade0;
            float bound = radius + (type == kCapsule ? extent * 0.5f : 0.0f);
            bound = bound * (type == kPoint ? 0.058f : 0.029f) * (type == kSpot ? 2.0f : 1.0f) + bound;
            if (type == kPoint) {
                if (!frustum.sphere(pos, bound)) continue;
            } else {
                Vec3 mn, mx;
                lightBox(type, pos, dir, radius, outerDeg, extent, mn, mx);
                if (!frustum.box(mn, mx)) continue;
            }
            if (!(flags & LF::NoOcclusion) && !occlusion.light(type, pos, dir, radius, cosOuter, extent)) continue;

            // fn_3ef140 @0x3ef603: the reflection phase's list 0 takes the lights within 100 m of the camera of
            // entities it draws (the cube draws the main view's), fn_3face0 packs them (up to 768, not flags 0x12000)
            if (!(flags & 0x12000) && dot(sub(pos, eye), sub(pos, eye)) < 10000.0f && cube.size() < 768) {
                CubeLight cl{};
                float len = type == kCapsule ? extent : 0.0f;
                cl.pos[0] = pos.x - 0.5f * len * dir.x, cl.pos[1] = pos.y - 0.5f * len * dir.y, cl.pos[2] = pos.z - 0.5f * len * dir.z;
                cl.invFalloff2 = radius > 0.0f ? 1.0f / (radius * radius) : 0.0f;
                cl.dir[0] = dir.x, cl.dir[1] = dir.y, cl.dir[2] = dir.z;
                cl.falloffExp = falloffExp;
                cl.colour[0] = colour.x * intensity, cl.colour[1] = colour.y * intensity, cl.colour[2] = colour.z * intensity;
                cl.extent = len;
                cl.spotScale = 0.0f, cl.spotOffset = 1.0f;
                if (type == kSpot && cosOuter > 0.01f) {
                    cl.spotScale = 1.0f / std::max(cosInner - cosOuter, 1e-6f);
                    cl.spotOffset = -cosOuter * cl.spotScale;
                }
                uint32_t m = (flags & 1) ? 1u : 3u;
                if (flags & LF::Exterior) m &= ~1u;
                cl.mask = ((flags >> 4) & 4) | m;
                cube.push_back({radius, cl});
            }

            // fn_3820e0 + fn_3dca50: deferredLightParams
            DeferredLight dl{};
            auto& p = dl.params;
            float half = type == kCapsule ? extent * 0.5f : 0.0f;
            p[0] = {pos.x - half * dir.x, pos.y - half * dir.y, pos.z - half * dir.z, 0.0f};
            p[1] = {dir.x, dir.y, dir.z, 0.0f};
            p[2] = {tan.x, tan.y, tan.z, 0.0f};
            p[3] = {colour.x, colour.y, colour.z, intensity};
            p[4] = {static_cast<float>(type), radius, 1.0f / (radius * radius), (type == kPoint ? 0.058f : 0.029f) * radius};
            if (type == kPoint) p[5] = {0, 0, 1, 0};
            else if (type == kSpot) {
                float den = std::max(cosInner - cosOuter, 1e-6f);
                p[5] = {cosOuter, std::sqrt(std::max(0.0f, 1.0f - cosOuter * cosOuter)), -cosOuter / den, 1.0f / den};
            } else p[5] = {extent, 1, 1, 0};  // y: 1, with flag 8 the global 0x142888688 (1.0 in the dump)
            p[6] = plane;
            p[7] = {falloffExp, 0, 0, 0};
            p[8] = {0.0f, fades[1], fades[2], 0.057f};  // 0x142888670 (screen-space shadow steps, 0), 0x142888674
            p[9] = {0.073f, 100.0f, 0.49f, 0.035f};     // 0x143d3ef90, w 0x142888684
            p[10] = {0.0f, 0.0f, 0.033333335f, 0.95f};  // 0x143d3efa0, w 1 - 0x142888678
            p[11] = {0.0f, 1.0f, 0.6f, 1.0f};           // light +0xe0, 0x14288867c, 0x142888668
            float r = radius;
            Vec3 a0{p[0][0], p[0][1], p[0][2]}, a1 = type == kCapsule ? Vec3{a0.x + extent * dir.x, a0.y + extent * dir.y, a0.z + extent * dir.z} : a0;
            dl.boxMin = {std::min(a0.x, a1.x) - r, std::min(a0.y, a1.y) - r, std::min(a0.z, a1.z) - r, 0.0f};
            dl.boxMax = {std::max(a0.x, a1.x) + r, std::max(a0.y, a1.y) + r, std::max(a0.z, a1.z) + r, 0.0f};
            list.push_back({std::max(0.0f, dist - bound), dl, ownerLightHash(boxMin, boxMax, archetypeEffects_[e.archetype] + (li - start_[a.drawable]))});
        }
    }
    // fn_3fa7b0 keeps the kMaxLights nearest
    if (list.size() > kMaxLights) {
        std::nth_element(list.begin(), list.begin() + kMaxLights, list.end(), [](const Kept& x, const Kept& y) { return x.key < y.key; });
        list.resize(kMaxLights);
    }
    out.lights.reserve(list.size());
    std::vector<uint32_t> hd;
    hd.reserve(list.size());
    for (const Kept& k : list) out.lights.push_back(k.light), hd.push_back(k.hash);
    std::sort(hd.begin(), hd.end());
    // fn_310220: above 128 the list keeps the largest falloff / distance from the camera (fn_4add90 sorts descending)
    if (cube.size() > 128) {
        for (auto& [k, l] : cube) {
            float d = std::sqrt(dot(sub({l.pos[0], l.pos[1], l.pos[2]}, eye), sub({l.pos[0], l.pos[1], l.pos[2]}, eye)));
            k = d > 0.0f ? k / d : 3.4028235e38f;
        }
        std::stable_sort(cube.begin(), cube.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
        cube.resize(128);
    }
    for (auto& [k, l] : cube) out.cube.push_back(l);
    out.entity = static_cast<uint32_t>(out.lights.size());
    lodLights(world, eye, cond, tc, frustum, occlusion, hd, out);
    out.entityCoronas = static_cast<uint32_t>(out.coronas.size());
    lodCoronas(world, eye, cond, frustum, cs, hd, out);
    return out;
}

std::vector<DistantSprite> SceneLights::distantSprites(const WorldView& world, Vec3 eye, const Conditions& cond,
                                                       const DistantHours& hours) const {
    // sprite distance per category (0x1428886f0), times max(1, 0.5 x [0x143d39ec0] + 0x1008) as for the LOD lights
    constexpr float kSpriteDist[3] = {150.0f, 180.0f, 1250.0f};
    auto byte = [](float f) { return static_cast<uint32_t>(f * 255.0f + 0.5f) & 0xff; };
    uint32_t general = byte(hourWindow(hours.start - 1.0f, hours.start, hours.end - 1.0f, hours.end, cond));
    uint32_t street = byte(hourWindow(hours.streetStart - 1.0f, hours.streetStart, hours.streetEnd - 1.0f, hours.streetEnd, cond));
    std::vector<DistantSprite> out;
    if (general == 0 && street == 0) return out;
    // per ymap and category: 0 untested, 1 drawn, 2 not drawn
    std::vector<uint8_t> drawn(world.ymaps.size() * 3, 0);
    for (const fmt::LodLight& l : lod_) {
        uint32_t cat = l.category;
        if (cat == 0 || !world.ymapLoaded[l.ymap]) continue;
        float range = kLodDistScale * kSpriteDist[cat];
        uint8_t& d = drawn[l.ymap * 3 + cat];
        if (d == 0) {
            // squared distance to the box corner farthest from the eye
            const fmt::Ymap& y = world.ymaps[l.ymap];
            const float e[3] = {eye.x, eye.y, eye.z};
            float far2 = 0.0f;
            for (int i = 0; i < 3; i++) {
                float a = (y.entMax[i] - y.entMin[i]) * 0.5f + std::abs(e[i] - (y.entMin[i] + y.entMax[i]) * 0.5f);
                far2 += a * a;
            }
            d = range * range < far2 ? 1 : 2;
        }
        if (d != 1) continue;
        uint32_t fade = l.street ? street : general;
        if (fade == 0) continue;
        uint32_t u = l.rgbi;
        uint32_t rgba = ((u >> 16) & 0xff) | (u & 0xff00) | ((u & 0xff) << 16) | ((((u >> 24) * fade) >> 8) << 24);
        out.push_back({{l.pos[0], l.pos[1], l.pos[2]}, range, rgba, {}});
    }
    return out;
}

float SceneLights::minGround(float x, float y) const {
    constexpr float kCell = 50.0f;
    float fx = (x - kCell * 0.5f - grid_.bbMin[0]) * (1.0f / kCell), fy = (y - kCell * 0.5f - grid_.bbMin[1]) * (1.0f / kCell);
    int ix = static_cast<int>(std::floor(fx)), iy = static_cast<int>(std::floor(fy));
    fx -= static_cast<float>(ix), fy -= static_cast<float>(iy);
    float zRange = grid_.bbMax[2] - grid_.bbMin[2];
    auto cell = [&](int cx, int cy) {
        bool in = cx >= 0 && cy >= 0 && cx < static_cast<int>(grid_.width) && cy < static_cast<int>(grid_.height);
        float b = in ? static_cast<float>(minHeights_[static_cast<size_t>(cy) * grid_.width + cx]) : 0.0f;
        return b / 255.0f * zRange + grid_.bbMin[2];
    };
    float c[2][2];
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            float m = 3.40282e+38f;
            for (int r = 0; r < 3; r++)
                for (int q = 0; q < 3; q++) m = std::min(m, cell(ix - 1 + i + q, iy - 1 + j + r));
            c[j][i] = m;
        }
    float a0 = (c[1][0] - c[0][0]) * fy + c[0][0], a1 = (c[1][1] - c[0][1]) * fy + c[0][1];
    return (a1 - a0) * fx + a0;
}

float SceneLights::lodRangeScale(Vec3 eye) const {
    float h = std::max(0.0f, eye.z - minGround(eye.x, eye.y));
    float t = (h - 50.0f) / (500.0f - 50.0f);
    return (t < 0.0f ? 0.0f : std::min(1.0f, t)) * (2.0f - 1.0f) + 1.0f;
}

void SceneLights::lodLights(const WorldView& world, Vec3 eye, const Conditions& cond, const LightTc& tc, const Frustum& frustum,
                            const Occlusion& occlusion, std::span<const uint32_t> hd, LightList& out) const {
    // per category (CDistantLODLight.category: small, medium, large): distance 0x1428886d8, fade length 0x1428886e4
    constexpr float kDist[3] = {250.0f, 750.0f, 2500.0f}, kFadeLen[3] = {50.0f, 100.0f, 50.0f};
    float rangeScale = lodRangeScale(eye);
    for (const fmt::LodLight& l : lod_) {
        // fn_2c15c0 makes no light for flag bit 25 (nor for bit 31 under a setting bit 0x143d58070 & 2, not traced), and
        // neither light nor corona when an entity light of the list has its hash (the lists are ascending per
        // street / other segment of a ymap, so its forward search finds what a binary search finds)
        if (!world.ymapLoaded[l.ymap] || (l.timeAndStateFlags & (1u << 25)) || std::binary_search(hd.begin(), hd.end(), l.hash)) continue;
        uint32_t type = (l.timeAndStateFlags >> 26) & 0x1f;
        float fade = timeFade(l.timeAndStateFlags & 0xffffff, cond) * (static_cast<float>(l.rgbi >> 24) * 48.0f / 255.0f);
        if (!(fade > 0.0f)) continue;
        Vec3 pos{l.pos[0], l.pos[1], l.pos[2]};
        float radius = l.falloff * tc.lightFalloffMult;
        uint32_t cat = l.category;
        float dist = std::sqrt(dot(sub(pos, eye), sub(pos, eye)));
        float range = rangeScale * (cat == 1 ? tc.lodlightRangeMult : 1.0f) * kLodDistScale * kDist[cat];
        float df = 1.0f - std::sqrt(std::clamp((dist - (range - kFadeLen[cat])) / kFadeLen[cat], 0.0f, 1.0f));
        if (cat == 2) {
            float t = std::clamp((dist - (kDist[1] - kFadeLen[1])) / kFadeLen[1], 0.0f, 1.0f);
            df *= t * t;
        }
        // the job's visible list: in the frustum, faded in, the cube of the falloff (CLODLight +0x18) not occluded
        if (!(df > 0.0f) || !frustum.sphere(pos, radius)) continue;
        Vec3 half{l.falloff, l.falloff, l.falloff};
        if (!occlusion.aabb(sub(pos, half), {pos.x + l.falloff, pos.y + l.falloff, pos.z + l.falloff}, 0.0f)) continue;
        int slot = type == kPoint ? 0 : type == kSpot ? 1 : type == kCapsule ? 2 : -1;
        if (slot < 0) fatal("LOD light type " + std::to_string(type));
        if (out.lod[slot] == kMaxLodLights[slot]) continue;
        out.lod[slot]++;

        Vec3 dir = normOrZero({l.dir[0], l.dir[1], l.dir[2]});
        float falloffExp = l.falloffExponent == 0.0f ? 1e-6f : l.falloffExponent;
        float extent = type == kCapsule ? static_cast<float>(l.coneOuter) * 0.54901963f : 0.0f;
        DeferredLight dl{};
        auto& p = dl.params;
        Vec3 a0 = type == kCapsule ? sub(pos, scale(dir, extent * 0.5f)) : pos;
        p[0] = {a0.x, a0.y, a0.z, 0.0f};
        p[1] = {dir.x, dir.y, dir.z, 0.0f};
        p[3] = {static_cast<float>((l.rgbi >> 16) & 0xff) / 255.0f, static_cast<float>((l.rgbi >> 8) & 0xff) / 255.0f,
                static_cast<float>(l.rgbi & 0xff) / 255.0f, fade * df};
        p[4] = {static_cast<float>(type), radius, 1.0f / (radius * radius), 0.0f};
        if (type == kSpot) {
            float outer = static_cast<float>(l.coneOuter) * 0.7058824f, inner = static_cast<float>(l.coneInner) * 0.7058824f;
            outer = outer < 1.0f ? 1.0f : std::min(outer, 89.0f);
            inner = inner < 1.0f ? 1.0f : std::min(inner, outer - 1.0f);
            float cosInner = std::cos(inner * 0.017453292f), cosOuter = std::cos(outer * 0.017453292f);
            float den = std::max(cosInner - cosOuter, 1e-6f);
            p[5] = {cosOuter, std::sqrt(1.0f - cosOuter * cosOuter), -cosOuter / den, 1.0f / den};
        } else p[5] = {extent, 1, 1, 0};
        p[7] = {falloffExp, 0, 0, 0};  // p[6] = 0: no culling plane; p[8].z = 0: the instanced programs have no specular
        Vec3 a1 = type == kCapsule ? Vec3{a0.x + extent * dir.x, a0.y + extent * dir.y, a0.z + extent * dir.z} : a0;
        dl.boxMin = {std::min(a0.x, a1.x) - radius, std::min(a0.y, a1.y) - radius, std::min(a0.z, a1.z) - radius, 0.0f};
        dl.boxMax = {std::max(a0.x, a1.x) + radius, std::max(a0.y, a1.y) + radius, std::max(a0.z, a1.z) + radius, 0.0f};
        out.lights.push_back(dl);
    }
}

void SceneLights::lodCoronas(const WorldView& world, Vec3 eye, const Conditions& cond, const Frustum& frustum, const CoronaSettings& cs,
                             std::span<const uint32_t> hd, LightList& out) const {
    constexpr float kIntensityMult = 1.0f;  // 0x142888700 (no settings key)
    float lodSmall = kLodDistScale * kLodSmallRange * lodRangeScale(eye);
    float size = 2.5f * cs.spriteSize * cs.lodCoronaSize;
    float zb = size * cs.zBiasFromFinalSizeMultiplier;
    zb = zb < cs.zBiasMin ? cs.zBiasMin : std::min(zb, cs.zBiasMax);
    if (!(size > 0.0f)) return;
    uint32_t n = 0;
    for (const fmt::LodLight& l : lod_) {
        if (n == kMaxCoronas) break;
        if (!world.ymapLoaded[l.ymap] || std::binary_search(hd.begin(), hd.end(), l.hash)) continue;
        Vec3 pos{l.pos[0], l.pos[1], l.pos[2]};
        float d2 = dot(sub(pos, eye), sub(pos, eye)), range = kLodDistScale * cs.lodCoronaRange[l.category];
        if (d2 > range * range || !frustum.sphere(pos, l.falloff)) continue;
        float ci = static_cast<float>(l.rgbi >> 24) * 0.1882353f * timeFade(l.timeAndStateFlags & 0xffffff, cond);
        if (l.category == 0) ci *= 1.0f - lodSmallFade(d2, lodSmall);
        if (!(ci > 0.0f)) continue;
        ci = ci * cs.spriteBrightness * static_cast<float>(l.coronaIntensity) * 0.1254902f * kIntensityMult;
        uint32_t flags = 0x1c5;  // as the job writes it: no rotation, no size ramp-up
        CoronaRecord r{{pos.x, pos.y, pos.z}, flags | 0x5au << 16, {0, 0, 0, 1}, size, l.rgbi | 0xff000000u, ci, zb};
        if (((l.timeAndStateFlags >> 26) & 0x1f) == kSpot) {
            Vec3 dir{l.dir[0], l.dir[1], l.dir[2]};
            float dist = std::sqrt(d2);
            Vec3 toCam = scale(sub(eye, pos), 1.0f / dist);
            float t = std::clamp((dist - cs.dirFadeoffStart) / cs.dirFadeoffDist, 0.0f, 1.0f);
            Vec3 v{toCam.x + (dir.x - toCam.x) * t, toCam.y + (dir.y - toCam.y) * t, toCam.z + (dir.z - toCam.z) * t};
            if (!(dot(v, dir) * ci > 0.0f)) continue;
            uint32_t outer = static_cast<uint32_t>(static_cast<int>(std::min(static_cast<float>(l.coneOuter) * 0.7058824f, 90.0f)));
            r.flags = flags | 2 | (l.category != 0 ? 0x20u : 0u) | outer << 16;
            r.dir[0] = dir.x, r.dir[1] = dir.y, r.dir[2] = dir.z;
        }
        out.coronas.push_back(r);
        n++;
    }
}

}  // namespace tse
