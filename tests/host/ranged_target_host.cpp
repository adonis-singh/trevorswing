// The hero's ranged target on the host without a game (gta/plugin/src/msm2host/rangedtarget.cpp, docs/log/claude-rangedtarget.md "sixth round"): MSM2's pipeline
// (port/rangedtarget) over a fake World with peds at known places, a camera and a stick, against picks derived by hand from the scorer's rules, and against the nearest-ped
// stand-in the web strike used (webstrike.cpp's rangedTarget()), over a table of random scenes.
//   ranged_target_host <MSM2 install>
// The hero stands at the origin facing +z; the camera is 4 m behind and 1.7 m up looking +z (so a ped straight ahead is at the screen centre). Each scene runs
// kFrames frames (a candidate needs the collider's one-frame lag: the slot opened in one frame is resolved in the next), then asks the aim manager for the web strike's
// targets: type 2 (the traversal strike) and type 1 (the web strike), as the line fire's check does.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <optional>
#include <string>
#include <vector>

#include "coords.h"
#include "mxcsr.h"
#include "rangedtarget.h"

using namespace msm2host;

namespace {
int g_fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fails += !ok;
}

// A world of boxes that block rays. Only ray() is used by the ranged target.
struct FakeWorld final : World {
    struct Box {
        Vec3 lo, hi;
    };
    std::vector<Box> walls;
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
        float best = 2.0f;
        for (const Box& w : walls) {
            float t0 = 0.0f, t1 = 1.0f;
            const float o[3] = {a.x, a.y, a.z}, d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, lo[3] = {w.lo.x, w.lo.y, w.lo.z}, hi[3] = {w.hi.x, w.hi.y, w.hi.z};
            bool miss = false;
            for (int i = 0; i < 3 && !miss; ++i) {
                if (std::fabs(d[i]) < 1e-9f) {
                    miss = o[i] < lo[i] || o[i] > hi[i];
                    continue;
                }
                float ta = (lo[i] - o[i]) / d[i], tb = (hi[i] - o[i]) / d[i];
                if (ta > tb) std::swap(ta, tb);
                t0 = std::max(t0, ta), t1 = std::min(t1, tb);
                miss = t0 > t1;
            }
            if (!miss && t0 < best) best = t0;
        }
        if (best > 1.0f) return false;
        hit = {};
        hit.dist = best;
        hit.pos = {a.x + (b.x - a.x) * best, a.y + (b.y - a.y) * best, a.z + (b.z - a.z) * best};
        return true;
    }
    bool sweep(Vec3 a, Vec3 b, float, RayHit& hit) override { return ray(a, b, hit); }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { return {}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
};

Mat4 Identity(Vec3 p) {
    Mat4 m{};
    m.r[0] = {1, 0, 0, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {0, 0, 1, 0}, m.r[3] = {p.x, p.y, p.z, 1};
    return m;
}
// A ped standing at (x, 0, z) facing the hero.
HostRangedTarget::Ped MakePed(int id, float x, float z) {
    HostRangedTarget::Ped p;
    p.entity = id;
    p.handle = (1u << 20) | uint32_t(100 + id);
    p.m = Identity({x, 0, z});
    p.m.r[0] = {-1, 0, 0, 0};
    p.m.r[2] = {0, 0, -1, 0};
    p.targetFlags = 0x43000;  // PedTargetFlags of a standing, aware ped: kOnGround | kNearGround | kActiveFinisherVulnerable
    return p;
}

constexpr int kFrames = 8;
constexpr float kDt = 1.0f / 60.0f;
alignas(16) uint8_t g_mover[0x780];

struct Scene {
    std::vector<HostRangedTarget::Ped> peds;
    Vec3 stick{0, 0, 0};        // a world direction
    float stickAmount = 0;
    Vec3 heroPos{0, 0, 0};
    float cameraYaw = 0;        // radians about +y
    std::vector<FakeWorld::Box> walls;
};
struct Pick {
    uint32_t t1 = 0, t2 = 0, web = 0;  // the ped handles (0 none): type 1, type 2, and the line fire's choice (type 2 first)
};

Mat4 CameraFor(const Scene& s) {
    const float c = std::cos(s.cameraYaw), sn = std::sin(s.cameraYaw);
    Mat4 m{};
    m.r[0] = {c, 0, -sn, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {sn, 0, c, 0};
    const Vec3 back = {-4.0f * sn, 1.7f, -4.0f * c};
    m.r[3] = {s.heroPos.x + back.x, s.heroPos.y + back.y, s.heroPos.z + back.z, 1};
    return m;
}

// Runs the scene for kFrames frames on a fresh target and returns the picks.
Pick Run(HostRangedTarget& rt, const Scene& s) {
    FakeWorld w;
    w.walls = s.walls;
    rt.reset();
    std::memset(g_mover, 0, sizeof g_mover);
    HostRangedTarget::Frame f;
    f.heroHandle = (1u << 20) | 1u;
    f.hero = Identity(s.heroPos);
    f.mover = g_mover;
    f.camera = CameraFor(s);
    f.cameraFov = 1.2f;
    f.stickDirection = s.stick;
    f.stickAmount = s.stickAmount;
    f.peds = s.peds;
    f.world = &w;
    f.dt = f.inputDt = kDt;
    for (int i = 0; i < kFrames; ++i) {
        f.now = f.inputNow = double(i) * kDt;
        rt.update(f);
    }
    Pick p;
    p.t1 = rt.aimTarget(1);
    p.t2 = rt.aimTarget(2);
    p.web = p.t2 ? p.t2 : p.t1;
    return p;
}
template <class T> T At(const uint8_t* b, size_t off) {
    T v;
    std::memcpy(&v, b + off, sizeof v);
    return v;
}
int IndexOf(const Scene& s, uint32_t handle) {
    for (size_t i = 0; i < s.peds.size(); ++i)
        if (s.peds[i].handle == handle) return int(i);
    return -1;
}

void Show(const HostRangedTarget& rt, const Scene& s, const Pick& p, const char* what) {
    std::printf("      %s: type 1 -> %d, type 2 -> %d; scores", what, IndexOf(s, p.t1), IndexOf(s, p.t2));
    for (const auto& sc : rt.scores(1)) std::printf(" [ped %d %.3f]", IndexOf(s, sc.handle), sc.score);
    std::printf("\n");
}

// The stand-in the web strike used before (webstrike.cpp rangedTarget() of the previous round): the nearest ped within 16 m and 60 degrees of the camera's forward
// (cos 0.5), at least 0.5 m away, alive, not riding.
uint32_t OldPick(const Scene& s) {
    const Mat4 cam = CameraFor(s);
    const Vec3 fwd = row(cam, 2), h = s.heroPos;
    uint32_t best = 0;
    float bestD = 16.0f;
    for (const auto& e : s.peds) {
        if (e.rider || e.dead) continue;
        const Vec3 pos = {e.m.r[3].x, e.m.r[3].y, e.m.r[3].z}, d = {pos.x - h.x, pos.y - h.y, pos.z - h.z};
        const float l = length(d);
        if (!(l < bestD) || l < 0.5f) continue;
        if (dot(d, fwd) < 0.5f * l) continue;
        best = e.handle, bestD = l;
    }
    return best;
}
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: ranged_target_host <MSM2 install>\n");
        return 2;
    }
    GameMxcsr mxcsr;
    msm2::assets::Archives archives(argv[1]);
    HostRangedTarget rt(archives);

    {
        Scene s;
        s.peds = {MakePed(1, 0, 6)};
        const Pick p = Run(rt, s);
        std::printf("      one ped 6 m ahead: type 1 -> %d, type 2 -> %d\n", IndexOf(s, p.t1), IndexOf(s, p.t2));
        {  // the numbers the other checks cite: the web strike pick's inner and outer angle and its range, from the install's config
            const uint8_t* rec = rt.processorImage() + 0xd898 + 0xe0;
            std::printf("      type 1 pick record: inner %.0f outer %.0f degrees, range %.0f m\n", At<float>(rec, 0x84), At<float>(rec, 0x88), At<float>(rec, 0x90));
            Check(At<float>(rec, 0x84) == 35.0f && At<float>(rec, 0x88) == 70.0f && At<float>(rec, 0x90) == 30.0f, "the web strike pick: 35 / 70 degrees, 30 m (the checks below are derived from these)");
        }
        Check(p.web == s.peds[0].handle, "a ped 6 m straight ahead is picked");
    }
    {
        Scene s;
        const Pick p = Run(rt, s);
        Check(p.t1 == 0 && p.t2 == 0, "no ped: no target");
    }
    {  // two peds about as far from the aim point (a point 0.35 m behind the hero on the camera line): the one on the aim line wins, the other is 55 degrees off it.
       // The score is the distance from the aim point plus an angle term that is zero inside the pick's inner angle (35 degrees) and grows beyond it, so with equal distances
       // the angle decides; the 0.15 m of distance the second has less is far below its 20 degrees of angle term.
        Scene s;
        s.peds = {MakePed(1, 0, 8), MakePed(2, 6.55f, 4.59f)};
        const Pick p = Run(rt, s);
        Show(rt, s, p, "centre 8 m vs 55 degrees off 8 m");
        Check(p.web == s.peds[0].handle, "of two peds at the same distance the one on the aim line wins");
    }
    {  // inside the cone MSM2 ranks by the distance from the aim point (a point on the camera line by the hero), not by the screen centre
        Scene s;
        s.peds = {MakePed(1, 0, 10), MakePed(2, 4, 3)};
        const Pick p = Run(rt, s);
        Show(rt, s, p, "centre 10 m vs 53 degrees off 5 m");
        Check(p.web == s.peds[1].handle, "inside the cone the ped nearer the aim point wins (MSM2's score is a distance from the aim point plus an angle term)");
    }
    {  // the stick toward a ped
        Scene s;
        s.peds = {MakePed(1, 0, 8), MakePed(2, 5, 8)};
        Pick neutral = Run(rt, s);
        Show(rt, s, neutral, "neutral stick: centre 8 m vs right 9.4 m");
        s.stick = {1, 0, 0};
        s.stickAmount = 1.0f;
        const Pick right = Run(rt, s);
        Show(rt, s, right, "stick right");
        Check(neutral.web == s.peds[0].handle, "no stick: the ped on the aim line");
        Check(right.web == s.peds[1].handle, "the stick toward a ped picks it");
        s.stick = {-1, 0, 0};
        const Pick left = Run(rt, s);
        Show(rt, s, left, "stick left");
        Check(left.web == 0, "the stick pointing away from every ped picks none (a stick pick keeps to the stick's cone: both are outside it)");
    }
    {  // a wall between the hero and a ped
        Scene s;
        s.peds = {MakePed(1, 0, 6), MakePed(2, 4, 6)};
        s.walls = {{{-1, 0, 3.0f}, {1, 4, 3.2f}}};
        const Pick p = Run(rt, s);
        Show(rt, s, p, "ped 1 behind a wall, ped 2 clear");
        Check(p.web == s.peds[1].handle, "a ped behind a wall is not picked, the clear one is");
        s.peds.pop_back();
        const Pick q = Run(rt, s);
        Check(q.web == 0, "the only ped behind a wall: no target");
    }
    {  // the range (30 m from the aim point, a point 0.35 m behind the hero here)
        Scene s;
        s.peds = {MakePed(1, 0, 28)};
        Check(Run(rt, s).web == s.peds[0].handle, "a ped 28 m ahead is in range");
        s.peds = {MakePed(1, 0, 32)};
        Check(Run(rt, s).web == 0, "a ped 32 m ahead is out of range");
    }
    {  // [ours] kWebStrikeReachScale: the same pick built with the plugin's scale takes the install's 30 m as 60 m (Ported passes it; the peds it is given are the host's list, 32 m)
        HostRangedTarget scaled(archives, kWebStrikeReachScale);
        const uint8_t* rec = scaled.processorImage() + 0xd898 + 0xe0;
        Scene s;
        s.peds = {MakePed(1, 0, 6)};
        (void)Run(scaled, s);
        Check(At<float>(rec, 0x84) == 35.0f && At<float>(rec, 0x88) == 70.0f && At<float>(rec, 0x90) == 30.0f * kWebStrikeReachScale, "scaled: the angles are MSM2's, the web strike's range is its 30 m times the scale");
        s.peds = {MakePed(1, 0, 28 * kWebStrikeReachScale)};
        Check(Run(scaled, s).web == s.peds[0].handle, "scaled: a ped at 56 m is in range");
        s.peds = {MakePed(1, 0, 32 * kWebStrikeReachScale)};
        Check(Run(scaled, s).web == 0, "scaled: a ped at 64 m is out of range");
    }
    {  // dead and riding peds are no candidates
        Scene s;
        s.peds = {MakePed(1, 0, 6), MakePed(2, 3, 9)};
        s.peds[0].dead = true;
        Check(Run(rt, s).web == s.peds[1].handle, "a dead ped is not picked");
        s.peds[0].dead = false, s.peds[0].rider = true;
        Check(Run(rt, s).web == s.peds[1].handle, "a ped in a vehicle is not picked");
    }

    // 200 random scenes: the pipeline's pick against the nearest-ped stand-in it replaced.
    {
        uint64_t seed = 0x9e3779b97f4a7c15ull;
        const auto next = [&seed] {
            seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
            return seed;
        };
        const auto uni = [&next](float a, float b) { return a + (b - a) * float(next() >> 40) * (1.0f / 16777216.0f); };
        int same = 0, bothNone = 0, newOnly = 0, oldOnly = 0, other = 0;
        struct Diff {
            Scene scene;
            Pick pick;
            uint32_t old;
            std::vector<HostRangedTarget::Score> scores;
        };
        std::vector<Diff> diffs;
        for (int k = 0; k < 200; ++k) {
            Scene s;
            s.cameraYaw = uni(0.0f, 6.2831853f);
            if (next() % 2) {
                const float a = uni(0.0f, 6.2831853f);
                s.stick = {std::sin(a), 0, std::cos(a)};
                s.stickAmount = uni(0.4f, 1.0f);
            }
            const int n = 1 + int(next() % 4);
            for (int i = 0; i < n; ++i) {
                const float r = uni(2.0f, 35.0f), a = uni(0.0f, 6.2831853f);
                auto ped = MakePed(i + 1, r * std::sin(a), r * std::cos(a));
                ped.dead = next() % 10 == 0;
                ped.rider = next() % 10 == 0;
                s.peds.push_back(ped);
            }
            if (next() % 5 == 0) {
                const float x = uni(-8.0f, 8.0f), z = uni(-8.0f, 8.0f);
                s.walls.push_back({{x - 3, 0, z - 0.2f}, {x + 3, 4, z + 0.2f}});
            }
            const Pick p = Run(rt, s);
            const uint32_t old = OldPick(s);
            auto scores = rt.scores(1);
            if (p.web == old) {
                ++(old ? same : bothNone);
            } else {
                ++(p.web && !old ? newOnly : !p.web && old ? oldOnly : other);
                diffs.push_back({s, p, old, std::move(scores)});
            }
        }
        std::printf("      200 random scenes: same pick %d (both none %d), differ %d: only the pipeline picked %d, only the stand-in picked %d, different peds %d\n", same, bothNone,
                    int(diffs.size()), newOnly, oldOnly, other);
        // three differing cases, preferring those where both picked a ped
        int shown = 0;
        for (int pass = 0; pass < 2 && shown < 3; ++pass)
            for (const Diff& d : diffs) {
                if (shown >= 3 || (pass == 0) != (d.pick.web && d.old)) continue;
                ++shown;
                std::printf("      differing case %d: camera yaw %.0f deg, stick %s", shown, d.scene.cameraYaw * 57.2957795f, d.scene.stickAmount > 0 ? "held" : "neutral");
                if (d.scene.stickAmount > 0) std::printf(" (heading %.0f deg, %.2f)", std::atan2(d.scene.stick.x, d.scene.stick.z) * 57.2957795f, d.scene.stickAmount);
                std::printf("%s\n", d.scene.walls.empty() ? "" : ", one wall");
                const Mat4 cam = CameraFor(d.scene);
                for (size_t i = 0; i < d.scene.peds.size(); ++i) {
                    const auto& e = d.scene.peds[i];
                    const Vec3 v = {e.m.r[3].x, e.m.r[3].y, e.m.r[3].z};
                    const Vec3 fwd = row(cam, 2);
                    const float dist = length(v), off = std::acos(std::clamp(dot(v, fwd) / dist, -1.0f, 1.0f)) * 57.2957795f;
                    float score = -1.0f;
                    for (const auto& sc : d.scores)
                        if (sc.handle == e.handle) score = sc.score;
                    std::printf("        ped %zu: %.1f m, %.0f deg from the hero's camera-forward aim line%s%s, type 1 score %s%.2f%s%s%s\n", i, dist, off, e.dead ? ", dead" : "", e.rider ? ", riding" : "",
                                score < 0 ? "(not rated) " : "", score, d.pick.web == e.handle ? "  <- pipeline" : "", d.old == e.handle ? "  <- stand-in" : "", "");
                }
            }
        Check(same + bothNone + int(diffs.size()) == 200, "200 scenes compared");
    }
    // The collider's bytes (MSM2's passes over the host's world, docs/log/claude-rangedtarget.md "eighth round"): one ped 6 m ahead on level ground and a wall across the
    // line at 3 m. The direct paths are sweeps from the hero to the target at 0.6 / 1.2 / 1.7 / 2.2 m plus the radius (0.3 = the install's BodyRadius 0.4 x 0.75): 0.9, 1.5,
    // 2.0 and 2.5 m above the ground at both ends; the web strike's types need the 1.2 m path (+0xb5) and the 1.7 m (+0xd5) or the 0.6 m one (+0x95), 0x10e6730.
    {
        const auto slotOf = [&](uint32_t handle) -> const uint8_t* {
            const uint8_t* c = rt.colliderImage();
            for (size_t k = 0; k < 0x80; ++k)
                if (At<uint32_t>(c, 0x58 + k * 0x568 + 0xc) == handle) return c + 0x58 + k * 0x568;
            return nullptr;
        };
        struct Case {
            float wall;       // the wall's height (0: none)
            bool paths[4];    // +0x95, +0xb5, +0xd5, +0xf5
            bool picked;
        };
        const Case cases[] = {{0.0f, {true, true, true, true}, true},
                              {1.0f, {false, true, true, true}, true},
                              {1.8f, {false, false, true, true}, false},
                              {2.3f, {false, false, false, true}, false},
                              {3.0f, {false, false, false, false}, false}};
        for (const Case& k : cases) {
            Scene s;
            s.peds = {MakePed(1, 0, 6)};
            if (k.wall > 0.0f) s.walls = {{{-2, 0, 3.0f}, {2, k.wall, 3.2f}}};
            const Pick p = Run(rt, s);
            const uint8_t* S = slotOf(s.peds[0].handle);
            char what[160];
            std::snprintf(what, sizeof what, "a %.1f m wall: the paths' bytes %d %d %d %d, the low path %d, the direct line %d, the camera's line %d, picked %d", k.wall, S ? S[0x95] : -1,
                          S ? S[0xb5] : -1, S ? S[0xd5] : -1, S ? S[0xf5] : -1, S ? S[0x115] : -1, S ? S[0x135] : -1, S ? S[0x75] : -1, p.t1 != 0);
            std::printf("      %s; slot requests %x (resolved) %x (new)\n", what, S ? At<uint32_t>(S, 8) : 0, S ? At<uint32_t>(S, 4) : 0);
            Check(S && bool(S[0x95]) == k.paths[0] && bool(S[0xb5]) == k.paths[1] && bool(S[0xd5]) == k.paths[2] && bool(S[0xf5]) == k.paths[3],
                  std::string("the four direct paths against a wall of ") + std::to_string(k.wall).substr(0, 3) + " m");
            Check((p.t1 != 0) == k.picked, std::string("the web strike's pick behind a wall of ") + std::to_string(k.wall).substr(0, 3) + " m");
            // the web shooter's pick (type 3, kGadget) needs the direct line (+0x135) or a joint group's bit (+0x250: the host's ray from the camera)
            Check((rt.aimTarget(3) != 0) == (k.wall < 1.1f), std::string("the gadget pick (the RB web shooter's) behind a wall of ") + std::to_string(k.wall).substr(0, 3) + " m");
            // the direct line (bit 0x20) runs 1.2 m up; the camera's line (bit 0x2000) from 1.7 m up 4 m behind the hero to the ped's bounds centre is 1.13 m up at the wall
            Check(S && bool(S[0x135]) == !(k.wall > 1.2f) && bool(S[0x75]) == !(k.wall > 1.13f), "the direct line and the camera's line");
            Check(S && (At<uint32_t>(S, 8) & 0x202f) == 0x202f && !(At<uint32_t>(S, 8) & 0x10), "the slot's resolved requests: the paths, the direct line, the camera's line (the low path is the thrown object pick's)");
        }
    }
    return g_fails ? 1 : 0;
}
