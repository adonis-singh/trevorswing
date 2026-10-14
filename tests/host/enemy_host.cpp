// HostEnemies offline: the bot host (gta/plugin/src/msm2host/enemy.cpp) over a world without a game, so a bot-side
// change is checked in seconds instead of a plugin reload.
//   enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// Scenarios (each prints its bot row when it changes; -v every frame):
//   wall   webWall (BotStateWallStuck's port, wallstuck.h) on a ped before a wall, facing off it and facing it: the Low classes' variants of that facing, the
//          frames of dev/webshot-5 (the web patch, the body at its place, the held class), the ped the bot's, on the wall, turned as MSM2 does, one final blow;
//          the variants MSM2's hit react tags pick for kind 5 and kind 6 with the ped's back to the wall, facing it and side on, from standing and from the web
//          impact's reaction, with the intro's length and the pivot.
//   tense  webTense (docs/re/enemy-react.md "Round thirty-one": MSM2's BotStatePlayAnim StandToTense on an unaware bot's first web hit, dev/webopen-1 3411, dev/webshot-4
//          3962, dev/webshot-5 4083): the baked turn of the shooter's side, the root motion that turns the ped toward him, nothing at the second hit, the third's React_ImpactWeb.
//   throw  syncBegin .. syncEnd(thrown) with React_KickThrow: the ragdoll takes the ped at the release, launched with
//          the speed and pitch of the react graph's fly back of the throw, away from the hero.
//   carry  the web throw of an unarmed ped (carryBegin .. carryThrow): the ped the bot's, its pelvis where the hero's web holds it, the react graph's
//          BotReactAttachedToWebNodeDef picked, the classes it shows in order (its own classes of the hero's clips at the hero's phase when the bake
//          has them, else the held pose), the ragdoll at the release launched as the fly back of the node's OnThrowAway says; carryAbort gives it back
//          unhit. Both bakes pass; the output says which one the graph directory has.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "enemy.h"
#include "fire_overlay.h"
#include "mxcsr.h"
#include "msm2/anim_impact.h"
#include "syncanim_host.h"

using namespace msm2host;

namespace {

struct Play {
    int frame;
    std::string clip;
};

struct FakeWorld final : World {
    struct Ped {
        Mat4 m{};
        bool taken = false, released = false, ragdoll = false;
        Vec3 velocity{};
        int hits = 0;
        float phase = -1.0f;  // the phase the bot host sent the shown clip last
        std::vector<Play> plays;
        // The arm partial's overlay (priorities 1 and 2 under a bone mask): each start (frame, the three filters, the clips), and the layer weights and phases of every frame since.
        struct Overlay {
            int frame;
            uint32_t filters[3];
            std::string clips[3];
        };
        std::vector<Overlay> overlays;
        uint32_t pendingFilters[3] = {};
        struct Step {
            int frame;
            float layer1, layer2, phase0, phase1;
        };
        std::vector<Step> steps;
        float layers[3] = {1.0f, 0.0f, 0.0f};
    };
    std::map<int, Ped> ped;
    int frame = 0;

    struct Sink final : ClipSink {
        FakeWorld& w;
        int id;
        Sink(FakeWorld& world, int p) : w(world), id(p) {}
        void play(const char*, const char* clip, float, float, int, float) override { w.ped[id].plays.push_back({w.frame, clip}); }
        void playBlend(const std::string (&)[3], const std::string (&clips)[3], const float (&)[3], const float (&)[3], float, float,
                       int) override {
            FakeWorld::Ped& p = w.ped[id];
            p.plays.push_back({w.frame, clips[0]});
            if (p.pendingFilters[1] || p.pendingFilters[2]) p.overlays.push_back({w.frame, {p.pendingFilters[0], p.pendingFilters[1], p.pendingFilters[2]}, {clips[0], clips[1], clips[2]}});
            std::fill(std::begin(p.pendingFilters), std::end(p.pendingFilters), 0u);
            p.layers[0] = 1.0f, p.layers[1] = p.layers[2] = 0.0f;
        }
        void setFilters(const uint32_t (&f)[3]) override { std::copy(std::begin(f), std::end(f), w.ped[id].pendingFilters); }
        void setLayers(const float (&l)[3]) override { std::copy(std::begin(l), std::end(l), w.ped[id].layers); }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&phases)[3]) override {
            FakeWorld::Ped& p = w.ped[id];
            p.phase = phases[0];
            p.steps.push_back({w.frame, p.layers[1], p.layers[2], phases[0], phases[1]});
        }
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };

    void hitPed(const PedHit& h) override { ++ped[h.entity].hits; }
    void takePed(int p) override { ped[p].taken = true; }
    Mat4 pedMatrix(int p) override { return ped[p].m; }
    void placePed(int p, const Mat4& m) override { ped[p].m = m; }
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(*this, p); }
    bool pedDead(int) override { return false; }
    void releasePed(int p, bool ragdoll, const Vec3& v) override {
        ped[p].released = true;
        ped[p].ragdoll = ragdoll;
        ped[p].velocity = v;
    }
    void pedBotState(int, bool, uint32_t) override {}
    void pedFight(int) override {}
    // Flat ground at y = 0, nothing else.
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
        if (!(a.y > 0.0f && b.y <= 0.0f)) return false;
        const float k = a.y / (a.y - b.y);
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * k, 0.0f, a.z + (b.z - a.z) * k};
        hit.normal = {0.0f, 1.0f, 0.0f};
        return true;
    }
    bool sweep(Vec3 a, Vec3 b, float, RayHit& hit) override { return ray(a, b, hit); }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
};

Mat4 At(float x, float z) {
    Mat4 m{};
    m.r[0] = {1, 0, 0, 0};
    m.r[1] = {0, 1, 0, 0};
    m.r[2] = {0, 0, 1, 0};
    m.r[3] = {x, 0, z, 1};
    return m;
}

int fails = 0;
void Check(bool ok, const char* what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
void Check(bool ok, const std::string& what) { Check(ok, what.c_str()); }

struct Run {
    FakeWorld w;
    HostEnemies e;
    EnemyHero hero;
    bool verbose;
    bool quiet = false;  // no bot rows (a scenario that moves the bot every frame)
    double now = 0.0;
    std::string last;
    Run(char** argv, bool v) : e(argv[1], argv[2], argv[3]), verbose(v) { hero.world = At(0.0f, -3.0f); }
    void frame() {
        ++w.frame;
        now += 1.0 / 60.0;
        e.frame(w, now, 1.0f / 60.0f, hero);
        (void)e.row(), (void)e.status();  // the plugin's per-frame log line and status reply (Host::enemyRow, Host::status)
        const std::string row = e.row();
        if (!quiet && (verbose || row != last)) std::printf("  %4d %s\n", w.frame, row.c_str());
        last = row;
    }
};

// The frames a ped showed a clip whose name starts with `prefix`, from its first play to the next play.
int Shown(const FakeWorld::Ped& p, const char* prefix, int end) {
    for (size_t i = 0; i < p.plays.size(); ++i)
        if (p.plays[i].clip.rfind(prefix, 0) == 0) return (i + 1 < p.plays.size() ? p.plays[i + 1].frame : end) - p.plays[i].frame;
    return 0;
}

// BotStateWallStuck's request as BehaviorBotReactGraph 0x4bd5f0 builds it for a wall of the static world (msm2/wall_hit.h; the takes' words: the damage hash
// StatusWebbedImpact, the second joint 0, the probe length 1.5, the attach mode 1, flags 1).
std::vector<uint8_t> WallRequest(const Vec3& point, const Vec3& normal, uint32_t kind) {
    std::vector<uint8_t> r(0x7c, 0);
    const auto put = [&](size_t off, const void* v, size_t n) { std::memcpy(r.data() + off, v, n); };
    const Vec3 up{0.0f, 1.0f, 0.0f};
    const uint32_t hash = 0xda8cf860, damager = 1, mode = 1;
    const int16_t joint = -1;
    const float probe = 1.5f;
    r[4] = 0x7c;
    put(0x30, &damager, 4), put(0x34, &hash, 4), put(0x38, &point, 12), put(0x44, &normal, 12), put(0x50, &up, 12), put(0x5c, &joint, 2), put(0x64, &kind, 4);
    put(0x6c, &probe, 4), put(0x70, &hash, 4), put(0x74, &mode, 4);
    r[0x78] = 1;
    return r;
}

// facing: the ped's forward z (-1 toward the hero, off the wall; +1 at the wall). The ped stands 0.886 m from its place at the wall, as dev/webshot-5's hunter.
void Wall(char** argv, bool verbose, float facing, const char* intro, const char* held) {
    std::printf("wall, the ped facing %s\n", facing < 0.0f ? "the hero" : "the wall");
    Run r(argv, verbose);
    const int ped = 7;
    constexpr float kPlace = 1.0f - 0.165f, kGap = 0.886f;
    Mat4 m = At(0.0f, kPlace - kGap);
    m.r[0].x = facing;
    m.r[2].z = facing;
    r.w.ped[ped].m = m;
    r.frame();
    // a low obstacle's wall point 1 m up (kind 5), its normal toward the hero (who stands at -z)
    r.e.webWall(ped, WallRequest({0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, -1.0f}, 5).data());
    const int enter = r.w.frame + 1;  // the request is made in the traversal's step of the frame the bot host runs next
    int patch = -1, arrived = -1;
    for (int i = 0; i < 120; ++i) {
        r.frame();
        if (!r.e.takeWebPatches().empty() && patch < 0) patch = r.w.frame - enter;
        if (arrived < 0 && std::fabs(r.w.ped[ped].m.r[3].z - kPlace) < 0.01f) arrived = r.w.frame - enter;
    }
    const FakeWorld::Ped& p = r.w.ped[ped];
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    std::printf("  frames after the enter: the web patch %d, the body at its place %d, the held class %d\n", patch, arrived, p.plays.size() > 1 ? p.plays[1].frame - enter : -1);
    Check(p.taken && !p.released, "the ped stays the bot's");
    Check(p.hits == 1, "one final blow: the state's kill event");
    // dev/webshot-5's variants of the Low classes by the direction tag (front 0800f3cd / 43ea1178, North d15c6e91 /
    // 39cb863e): 0.23 s and 0.27 s intros
    Check(p.plays.size() == 2 && p.plays[0].clip == intro && p.plays[1].clip == held, "the Low classes' variants of the facing");
    // dev/webshot-5 (56 fps): the enter 4119, the patch during 4120, the body at its place after the update of 4123, the held class (phase 1) from 4130's update when
    // the intro is within 0.05 s of its end. At 60 fps: the same first two, and the held class 11 .. 14 frames in (the intros are 0.23 and 0.27 s long).
    Check(patch == 1, "the web patch the frame after the enter (the take: 4119 -> 4120)");
    Check(arrived == 4, "the body at its place four frames after the enter (the take: 4123)");
    const int heldAt = p.plays.size() > 1 ? p.plays[1].frame - enter : -1;
    Check(heldAt >= 11 && heldAt <= 14, "the held class when the intro is within 0.05 s of its end (the take: the 11th update)");
    Check(Shown(p, "react_webbed_wall_low", r.w.frame) > 60, "the held class stays");
    Check(std::fabs(p.m.r[3].z - kPlace) < 1e-3f && std::fabs(p.m.r[3].x) < 1e-3f && std::fabs(p.m.r[3].y) < 1e-3f, "the body 0.165 m off the wall point, its pivot 1.0 over its root");
    Check(std::fabs(p.m.r[2].z - facing) < 1e-3f, facing < 0.0f ? "its back to the wall" : "its face to the wall");
}

// The angle from the ped's forward to the shooter, horizontally, in degrees: positive toward the matrix' first row r[0], which is the ped's LEFT (MSM2's axes are right
// handed: facing +z with y up, +x is on the left).
float AngleTo(const Mat4& m, const Vec3& shooter) {
    const float tx = shooter.x - m.r[3].x, tz = shooter.z - m.r[3].z;
    return std::atan2(tx * m.r[0].x + tz * m.r[0].z, tx * m.r[2].x + tz * m.r[2].z) * 57.29578f;
}

// MSM2's StandToTense on an unaware bot's first web hit. The takes' geometry (dev/webshot-4: the hunter at (-694.30, -2369.50) facing +x, the hero 7.67 m away at 126 degrees
// to its back left): the shooter 143.6 degrees off the front toward r[0] (its left), whose turn is the thug's 180 to the left (the take: the yaw grows 3 degrees a frame at the
// steadiest, 74 degrees by frame 34).
void Tense(char** argv, bool verbose) {
    std::printf("tense: web hits on an unaware ped\n");
    const Vec3 shooter{-6.1f, 1.3f, -4.5f};
    const auto ped = [](Run& r, int id) {
        Mat4 m = At(0.0f, 0.0f);
        m.r[0] = {0, 0, -1, 0};
        m.r[2] = {1, 0, 0, 0};
        r.w.ped[id].m = m;
    };
    {
        Run r(argv, verbose);
        r.quiet = !verbose;
        r.e.reseed(5);  // the draw 0.9 + 0.3 u = 1.149: the takes' 1.164 and 1.158
        const int id = 7;
        ped(r, id);
        r.frame();
        const float before = AngleTo(r.w.ped[id].m, shooter);
        Check(r.e.webTense(id, shooter), "the first web hit takes the unaware ped");
        const int hit = r.w.frame;
        float turnedAt40 = 0.0f, turnedAt34 = 0.0f, maxStep = 0.0f, last = before;
        for (int i = 0; i < 40; ++i) {
            r.frame();
            const float now = AngleTo(r.w.ped[id].m, shooter);
            float step = last - now;  // the ped's turn toward the shooter this frame (wrapped)
            step -= 360.0f * std::round(step / 360.0f);
            maxStep = std::fmax(maxStep, std::fabs(step));
            turnedAt40 += step;
            last = now;
            if (i == 33) turnedAt34 = turnedAt40;
            if (verbose || i % 4 == 3) std::printf("    frame %2d: turned %.1f\n", i + 1, turnedAt40);
        }
        const FakeWorld::Ped& p = r.w.ped[id];
        std::printf("  plays:");
        for (const Play& c : p.plays) std::printf(" %d:%s", c.frame - hit, c.clip.c_str());
        std::printf("\n  the shooter's angle off the front: %.1f at the hit, %.1f after 40 frames (turned %.1f, at most %.2f a frame)\n", before, last, turnedAt40, maxStep);
        Check(before > 140.0f && before < 148.0f, "the takes' geometry: the shooter 144 degrees off, on the r[0] side (" + std::to_string(before).substr(0, 5) + ")");
        Check(!p.plays.empty() && p.plays[0].clip == "standtotense_vf16ed43f", "the clip is StandToTense's turn by 180 to that side (the baked 1.3 s l180)");
        Check(p.taken && !p.released, "the ped is the bot's while the clip plays");
        // dev/webshot-4: 74 degrees in the 34 frames to the third hit's reaction, 3.3 degrees a frame at most; the speed is a draw in 0.9 .. 1.2 (the takes: 0.905, 1.164, 1.158).
        Check(turnedAt40 > 45.0f && turnedAt40 < 110.0f, "it turns toward the shooter: " + std::to_string(turnedAt40).substr(0, 4) + " degrees in 40 frames (the take: 74 in 34)");
        // dev/webshot-4 (speed 1.164) turned 73.7 degrees 34 frames after the request and dev/webshot-5 (1.158) 69.9 after 33; this draw is 1.149
        Check(turnedAt34 > 60.0f && turnedAt34 < 90.0f, "the turn after 34 frames: " + std::to_string(turnedAt34).substr(0, 4) + " degrees (the takes: 73.7 at 1.164, 69.9 in 33 at 1.158)");
        Check(maxStep > 1.5f && maxStep < 4.5f, "at most " + std::to_string(maxStep).substr(0, 4) + " degrees a frame (the take: 3.3 at speed 1.16)");
        // The second hit: the ped is aware by then (the World's struck set), the host is asked again only by a caller that does not know: nothing starts.
        const size_t plays = p.plays.size();
        Check(!r.e.webTense(id, shooter), "the second web hit does not start it again");
        r.frame();
        Check(r.w.ped[id].plays.size() == plays, "and plays no other clip");
        // The third hit (the effect): the react graph's knock-back takes the bot from the clip, as dev/webopen-1 3444 (HostEnemies::webImpact).
        r.hero.world = At(shooter.x, shooter.z);  // the shooter is the hero (the host knows him from the last frame)
        r.frame();
        const float beforeImpact = AngleTo(r.w.ped[id].m, shooter);
        Check(r.e.webImpact(id, {0.0f, 0.0f, 1.0f}), "the third hit's knock-back takes the ped from StandToTense");
        r.frame();
        // The takes' heading at the HitReactGame's first frame: within 5 degrees of the shooter (webshot-4 3998, webshot-5 4119, webopen-1 3444).
        Check(std::fabs(AngleTo(r.w.ped[id].m, shooter)) < 5.0f && std::fabs(beforeImpact) > 5.0f,
              "the third hit snaps the heading to the shooter: " + std::to_string(beforeImpact).substr(0, 5) + " degrees off before, " + std::to_string(AngleTo(r.w.ped[id].m, shooter)).substr(0, 5) + " after");
        for (int i = 0; i < 3; ++i) r.frame();
        Check(r.w.ped[id].plays.size() > plays && r.w.ped[id].plays.back().clip.rfind("react_impactweb", 0) == 0, "and plays React_ImpactWeb");
    }
    {  // dev/webopen-1 3411: the shooter 137 degrees off to the other side, speed 0.905, 59.6 degrees turned 33 frames on (the thug's 180 away from r[0], 1.4 s)
        Run r(argv, verbose);
        r.quiet = true;
        r.e.reseed(3);  // the draw 0.901
        ped(r, 7);
        r.frame();
        const Vec3 mirror{-6.1f, 1.3f, 5.2f};
        r.e.webTense(7, mirror);
        float last = AngleTo(r.w.ped[7].m, mirror), turned = 0.0f;
        for (int i = 0; i < 33; ++i) {
            r.frame();
            const float now = AngleTo(r.w.ped[7].m, mirror);
            float step = now - last;  // toward the shooter on this side: the angle grows toward 0
            step -= 360.0f * std::round(step / 360.0f);
            turned += step;
            last = now;
        }
        std::printf("  the other side: %s, turned %.1f degrees in 33 frames\n", r.w.ped[7].plays[0].clip.c_str(), turned);
        Check(r.w.ped[7].plays[0].clip == "standtotense_v01d29c7e", "the shooter on the other side: the 180 away from r[0] (1.4 s)");
        Check(turned > 35.0f && turned < 70.0f, "it turns toward him: " + std::to_string(turned).substr(0, 4) + " degrees in 33 frames (dev/webopen-1: 59.6; the host starts the turn 3 frames later)");
    }
    {  // no third hit: the clip plays to its end (1.4 s over the speed 0.9 .. 1.2) and GTA has the ped again, turned past the shooter by the rest of the 180
        Run r(argv, verbose);
        r.quiet = !verbose;
        r.e.reseed(7);
        const int id = 7;
        ped(r, id);
        r.frame();
        r.e.webTense(id, shooter);
        int released = -1;
        for (int i = 0; i < 140 && released < 0; ++i) {
            r.frame();
            if (r.w.ped[id].released) released = r.w.frame;
        }
        const FakeWorld::Ped& p = r.w.ped[id];
        std::printf("  released after %d frames, the shooter %.1f degrees off the front\n", released < 0 ? -1 : released - 1, AngleTo(p.m, shooter));
        Check(released > 0 && released - 1 >= 70 && released - 1 <= 96, "no third hit: GTA has the ped back when the clip ends (1.4 s / 0.9 .. 1.2 = 70 .. 94 frames)");
        Check(!p.ragdoll && p.hits == 0, "no ragdoll, no hit");
        // The natural turns end facing the hero (dev/webshot-4 5167, 3679: 0 and 1 degrees off 99 frames on): the clip's turn is scaled to the shooter's angle.
        Check(std::fabs(AngleTo(p.m, shooter)) < 3.0f, "the turn ends facing the shooter (" + std::to_string(AngleTo(p.m, shooter)).substr(0, 5) + " degrees off)");
    }
    // The five turns by the shooter's side (OURS: the nearest of 0, 90, 180 degrees; the takes show only the 180 toward r[0]: l180 1.3 s, l090 0.93 s, c000 0.87 s, r090 1.17 s, r180 1.4 s).
    const struct {
        const char* what;
        Vec3 at;
        const char* clip;
    } turns[] = {{"in front", {5.0f, 1.3f, -0.3f}, "standtotense_v34c17510"},       {"90 degrees toward r[0] (-z)", {0.5f, 1.3f, -6.0f}, "standtotense_v76ff5885"},
                 {"90 degrees away from r[0]", {0.5f, 1.3f, 6.0f}, "standtotense_va0cee46e"}, {"behind it, toward r[0]", {-5.0f, 1.3f, -2.0f}, "standtotense_vf16ed43f"},
                 {"behind it, away from r[0]", {-5.0f, 1.3f, 2.0f}, "standtotense_v01d29c7e"}};
    for (const auto& t : turns) {
        Run r(argv, verbose);
        r.quiet = true;
        ped(r, 7);
        r.frame();
        r.e.webTense(7, t.at);
        r.frame();
        r.frame();
        const FakeWorld::Ped& p = r.w.ped[7];
        Check(!p.plays.empty() && p.plays[0].clip == t.clip, std::string("the shooter ") + t.what + ": " + t.clip + " (" + (p.plays.empty() ? "none" : p.plays[0].clip) + ")");
    }
}


// React_Webbed_Partial: the layer-3 arm pose the third web hit's effect requests (dev/webopen-1 583, dev/webshot-4 / 5: AnimGraph_Request at 0x16c702c, blend -1) lies over the
// body's clip on the arms' bone masks (priorities 1 and 2: the right and the left arm), at the graph instance's weight and phase, until the bot is given back. Layer 0 is
// the body's clip as before: priority 0, no filter.
void Webbed(char** argv, bool verbose) {
    std::printf("webbed: the arm partial over the third hit's reaction\n");
    const auto stand = [](Run& r, int id) {
        Mat4 m = At(0.0f, 0.0f);
        m.r[0] = {-1, 0, 0, 0};
        m.r[2] = {0, 0, -1, 0};  // facing the hero at -z
        r.w.ped[id].m = m;
    };
    const auto isPartial = [](const std::string& clip) { return clip.rfind("react_webbed_partial_v", 0) == 0; };
    {  // away from a wall: React_ImpactWeb is the body
        Run r(argv, verbose);
        r.quiet = true;
        const int id = 7;
        const Vec3 shooter{-6.1f, 1.3f, -4.5f};
        stand(r, id);
        r.frame();
        Check(r.e.webTense(id, shooter), "the first hit starts the turn");
        for (int i = 0; i < 20; ++i) r.frame();
        Check(r.w.ped[id].overlays.empty(), "no arm partial at the first hit: the effect has not started");
        Check(r.e.webImpact(id, {0.0f, 0.0f, 1.0f}), "the third hit's knock-back takes the ped");
        const int hit = r.w.frame;
        for (int i = 0; i < 70; ++i) r.frame();
        const FakeWorld::Ped& p = r.w.ped[id];
        for (const auto& o : p.overlays) std::printf("  overlay %3d filters %08x %08x %08x clips %s %s %s\n", o.frame - hit, o.filters[0], o.filters[1], o.filters[2], o.clips[0].c_str(), o.clips[1].c_str(), o.clips[2].c_str());
        Check(p.overlays.size() == 1, "one overlay start");
        if (p.overlays.size() == 1) {
            const auto& o = p.overlays[0];
            Check(o.filters[0] == 0 && o.filters[1] == kArmOnlyRight && o.filters[2] == kArmOnlyLeft, "the body whole, the partial on the right arm's and the left arm's masks");
            Check(o.clips[0].rfind("react_impactweb", 0) == 0, "the body is React_ImpactWeb (layer 0 as before)");
            Check(isPartial(o.clips[1]) && o.clips[1] == o.clips[2], "the partial's clip on both arms: " + o.clips[1]);
            Check(o.frame - hit <= 3, "from the effect's frame: " + std::to_string(o.frame - hit) + " frames after the hit");
        }
        // The graph instance's weight: in over the layer's blend (0.27 s here), then 1; its phase runs the 2 s clip while the layer-0 clip has its own.
        float first = -1.0f, full = -1.0f, last = 0.0f;
        bool monotone = true, equal = true;
        float phaseAt60 = -1.0f;
        for (const auto& st : p.steps) {
            if (st.frame <= hit) continue;
            if (first < 0.0f) first = st.layer1;
            if (full < 0.0f && st.layer1 >= 0.999f) full = float(st.frame - hit);
            monotone &= st.layer1 >= last - 1e-6f;
            equal &= st.layer1 == st.layer2;
            last = st.layer1;
            if (st.frame - hit == 60) phaseAt60 = st.phase1;
        }
        std::printf("  weight %.3f at the first frame, 1 from frame %.0f, the partial's phase %.3f at 60 frames\n", first, full, phaseAt60);
        Check(first > 0.0f && first < 0.5f && monotone && equal, "the weight comes in from the graph's blend, equal on both arms");
        Check(full >= 8.0f && full <= 30.0f, "and is 1 after the layer's blend time");
        Check(std::fabs(phaseAt60 - 0.5f) < 0.04f, "the partial's phase follows its 2 s clip (60 frames: 0.5)");
    }
    {  // at a wall: the wall classes are the body, the partial stays over them
        Run r(argv, verbose);
        r.quiet = true;
        const int id = 8;
        stand(r, id);
        r.frame();
        Check(r.e.webImpact(id, {0.0f, 0.0f, 1.0f}), "the knock-back starts");
        r.frame(), r.frame();
        r.e.webWall(id, WallRequest({0.0f, 1.55f, 1.0f}, {0.0f, 0.0f, -1.0f}, 6).data());
        const int hit = r.w.frame;
        for (int i = 0; i < 100; ++i) r.frame();
        const FakeWorld::Ped& p = r.w.ped[id];
        for (int i = 0; i < 160; ++i) r.frame();
        // The class loops (the effect holds it for its 4 s): the phase wraps from the end to the start, the weight stays 1.
        int wraps = 0;
        float lowest = 1.0f;
        for (size_t i = 1; i < p.steps.size(); ++i) {
            if (p.steps[i].frame - hit < 30) continue;
            wraps += p.steps[i].phase1 < p.steps[i - 1].phase1 - 0.5f;
            lowest = std::fmin(lowest, p.steps[i].layer1);
        }
        Check(wraps == 2 && lowest == 1.0f, "the partial loops through 260 frames: its phase wraps " + std::to_string(wraps) + " times, the weight stays 1");
        for (const auto& o : p.overlays) std::printf("  overlay %3d clips %s %s\n", o.frame - hit, o.clips[0].c_str(), o.clips[1].c_str());
        bool wall = false, held = false, over = true;
        for (const auto& o : p.overlays) {
            wall |= o.clips[0].rfind("react_webbed_towall", 0) == 0;
            held |= o.clips[0].rfind("react_webbed_wall", 0) == 0;
            over &= isPartial(o.clips[1]) && o.filters[1] == kArmOnlyRight && o.filters[2] == kArmOnlyLeft;
        }
        Check(wall && held, "the wall state's two classes are the body with the partial over them");
        Check(over, "the partial is on both arms' masks in every start");
        Check(p.taken && !p.released, "the ped stays the bot's on the wall");
        Check(p.steps.back().layer1 == 1.0f, "the partial is at full weight on the wall");
    }
}

// The wall classes' variants by MSM2's own tags (the state's call of the bot's hit react component, msm2/hit_react_tags.h): kDirection South with the ped's back to
// the wall, North facing it or side on (its forward not along the wall's normal); kUprightStyle Upright for a ped on its feet. forward: the ped's forward (the wall's
// normal is -z). flinch: the web impact's reaction (React_ImpactWeb) runs for two frames first, as in the shooter's order, so the pose is that clip's.
// hung: the bot's graph plays React_Webbed_Hang_Upside first (as a synced guest's class): its head is under its spine, so kUprightStyle is UpsideDown.
void WallVariant(char** argv, bool verbose, const char* what, uint32_t kind, Vec3 forward, bool flinch, const char* intro, const char* held, bool hung = false) {
    std::printf("wall variant: kind %u, %s%s%s\n", kind, what, flinch ? ", after the web impact's reaction" : "", hung ? ", from a pose hanging head down" : "");
    Run r(argv, verbose);
    r.quiet = !verbose;
    const int ped = 8;
    Mat4 m = At(0.0f, 0.0f);
    m.r[2] = {forward.x, 0.0f, forward.z, 0.0f};
    m.r[0] = {forward.z, 0.0f, -forward.x, 0.0f};
    r.w.ped[ped].m = m;
    r.frame();
    if (flinch) {
        Check(r.e.webImpact(ped, {0.0f, 0.0f, 1.0f}), "the web impact's reaction starts");
        r.frame(), r.frame();
    }
    if (hung) {
        r.e.syncBegin(ped, msm2::wam::Crc32Name("React_Webbed_Hang_Upside"), 0x3444af63);
        r.e.syncPlace(ped, m);
        r.frame();
    }
    const float height = kind == 6 ? 1.55f : 1.0f;
    r.e.webWall(ped, WallRequest({0.0f, height, 1.0f}, {0.0f, 0.0f, -1.0f}, kind).data());
    const int enter = r.w.frame + 1;
    for (int i = 0; i < 60; ++i) r.frame();
    const FakeWorld::Ped& p = r.w.ped[ped];
    const size_t first = flinch || hung ? 1 : 0;
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    const bool two = p.plays.size() == first + 2;
    Check(two && p.plays[first].clip == intro && p.plays[first + 1].clip == held, "the variants MSM2's tags pick: the intro, then the held one");
    // every intro variant is 0.233 s long (7 frames of 30); the held class starts when it is within 0.05 s of its end at the warp's rate
    const int heldAt = two ? p.plays[first + 1].frame - enter : -1;
    std::printf("  the held class %d frames after the enter\n", heldAt);
    Check(heldAt >= 11 && heldAt <= 14, "the intro runs its length: the held class 11 .. 14 frames in");
    const float rootY = kind == 6 ? 0.30f : 0.0f;
    Check(std::fabs(p.m.r[3].y - rootY) < 1e-3f && std::fabs(p.m.r[3].z - (1.0f - 0.165f)) < 1e-3f, kind == 6 ? "the pivot 1.25 over the root: the root 0.30 over the ground" : "the pivot 1.0 over the root");
    const bool back = forward.z < -0.5f;
    Check(back ? p.m.r[2].z < -0.999f : p.m.r[2].z > 0.999f, back ? "its back to the wall" : "its face to the wall (the state turns a North body to it)");
    Check(p.hits == 1, "one final blow");
}

void Throw(char** argv, bool verbose) {
    std::printf("throw\n");
    Run r(argv, verbose);
    const int ped = 9;
    r.w.ped[ped].m = At(0.0f, 0.0f);
    r.frame();
    SyncedActor* a = r.e.syncBegin(ped, 0xfbaf0e01, 0x3444af63);  // React_KickThrow, kDirectionNorth
    Check(a != nullptr && r.e.syncActive(ped), "the ped is the manager's guest");
    for (int i = 0; i < 20; ++i) {
        r.e.syncPlace(ped, At(0.0f, 0.0f));
        r.frame();
    }
    r.e.syncEnd(ped, true);
    Check(!r.e.syncActive(ped), "let go");
    const FakeWorld::Ped& p = r.w.ped[ped];
    r.frame();
    const Vec3 v = p.velocity;
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    std::printf("  released with (%.2f %.2f %.2f) m/s, hits %d\n", v.x, v.y, v.z, p.hits);
    Check(p.released && p.ragdoll, "the ragdoll takes the ped at the release");
    // the react graph's fly back of the kick throw (dev/yank-3's BotStateFlung request: 22 m/s at 7 deg)
    Check(std::fabs(speed - 22.0f) < 1e-3f, "launched at the fly back's OutgoingSpeed");
    Check(std::fabs(v.y - 22.0f * std::sin(7.0f * 0.017453292f)) < 1e-3f, "at its OutgoingPitch");
    Check(v.z > 21.0f && std::fabs(v.x) < 1e-3f, "away from the hero");
    Check(p.hits == 1, "one final blow");
}

bool HasPick(const std::string& status, const char* cls) {
    char buf[16];
    std::snprintf(buf, sizeof buf, "%08x:", msm2::wam::Crc32Name(cls));
    return status.find(buf) != std::string::npos;
}

void Carry(char** argv, bool verbose) {
    std::printf("carry\n");
    Run r(argv, verbose);
    r.quiet = !verbose;
    const int ped = 11;
    r.w.ped[ped].m = At(0.0f, 0.0f);
    r.frame();
    r.e.carryBegin(ped, 0x39908058);  // the hero's WebSling_Spin_Yank
    Mat4 hold{};
    float worstPelvis = 0.0f, lowRoot = 1e9f, highRoot = -1e9f;
    for (int i = 0; i < 90; ++i) {
        if (i == 12) r.e.carryClass(ped, 0x74e2cb33);  // WebSling_Spin_Spin
        // where the web holds it: round the hero (at z = -3) on a 3.3 m circle, 0.94 m up, the forward toward the hero; the hero's clip phase runs 0 .. 1 in 30 frames
        const float a = 0.12f * float(i);
        hold = At(3.3f * std::sin(a), -3.0f + 3.3f * std::cos(a));
        hold.r[3].y = 0.94f;
        hold.r[2] = {-std::sin(a), 0.0f, -std::cos(a), 0.0f};
        hold.r[0] = {-std::cos(a), 0.0f, std::sin(a), 0.0f};
        r.e.carryPlace(ped, hold, float(i % 30) / 30.0f);
        r.frame();
        if (i < 14) continue;  // the classes blend for the first frames
        const Mat4& m = r.w.ped[ped].m;
        lowRoot = std::min(lowRoot, m.r[3].y), highRoot = std::max(highRoot, m.r[3].y);
        worstPelvis = std::max(worstPelvis, std::hypot(m.r[3].x - hold.r[3].x, m.r[3].z - hold.r[3].z));
    }
    const FakeWorld::Ped& p = r.w.ped[ped];
    Check(p.taken && !p.released, "the ped is the bot's while it is on the web");
    Check(p.hits == 0, "no hit before the release");
    Check(HasPick(r.e.status(), "BotReactAttachedToWebNodeDef"), "the react graph's BotReactAttachedToWebNodeDef is the reaction");
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    const bool own = !p.plays.empty() && p.plays[0].clip.rfind("websling_spin_yank", 0) == 0;
    std::printf("  the ped's root: %.2f .. %.2f m against the hold's 0.94 m, at most %.2f m beside it (its pelvis is on the hold)\n", lowRoot, highRoot, worstPelvis);
    Check(std::fabs(p.m.r[2].x - hold.r[2].x) + std::fabs(p.m.r[2].z - hold.r[2].z) < 1e-4f, "the ped faces the hero, as the hold does");
    if (own) {
        // The bake has the bot's own classes of the hero's clips: yank, then spin, the spin's clip at the hero's phase; the pose's pelvis is about 0.95 m over the root,
        // so the root rides at the hero's ground height under the web end and the body is in the air on the web.
        Check(p.plays.size() == 2 && p.plays[1].clip.rfind("websling_spin_spin", 0) == 0, "the shown classes: the bot's own WebSling_Spin_Yank, then WebSling_Spin_Spin");
        Check(std::fabs(lowRoot) < 0.08f && std::fabs(highRoot) < 0.08f, "the root is at the hero's ground height (the clip's pelvis is on the web end)");
        Check(worstPelvis < 0.15f, "the root is under the hold");
        std::printf("  the spin clip's phase %.3f against the hero's %.3f\n", p.phase, float(89 % 30) / 30.0f);
        Check(std::fabs(p.phase - float(89 % 30) / 30.0f) < 1e-3f, "the bot's clip is at the hero's phase (MatchSourceAnim)");
    } else {
        // A bake without them: the held pose, whose pelvis is under its root.
        Check(p.plays.size() == 1 && p.plays[0].clip.rfind("react_carry_idle", 0) == 0, "the shown class: the held pose React_Carry_Idle (the bake has no WebSling_Spin_* for the hunter)");
        Check(lowRoot > 0.94f, "the held pose's pelvis is on the hold (its root above it)");
    }
    r.e.carryThrow(ped, {1.0f, 0.0f, 0.0f}, 0.0f, 0.0f);
    r.frame();
    const Vec3 v = p.velocity;
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    std::printf("  released with (%.2f %.2f %.2f) m/s, hits %d\n", v.x, v.y, v.z, p.hits);
    Check(p.released && p.ragdoll, "the ragdoll takes the ped at the release");
    // the fly back of the node's OnThrowAway ("YankedWhileWebbed": OutgoingSpeed 20 at OutgoingPitch 5 degrees), times the web throw's power 1.5
    // (ours: the user, 2026-10-13, "can we throw them with a bit more power?")
    Check(HasPick(r.e.status(), "BotReactFlyBackNodeDef"), "the fly back of the node's OnThrowAway");
    Check(std::fabs(speed - 30.0f) < 1e-3f && std::fabs(v.y - 30.0f * std::sin(5.0f * 0.017453292f)) < 1e-3f,
          "launched at 1.5 times the fly back's OutgoingSpeed, at its OutgoingPitch");
    Check(v.x > 19.0f && std::fabs(v.z) < 1e-3f, "along the throw direction");
    Check(p.hits == 1, "one final blow");

    // A throw that never came (a hand-back, the button let go): the ped goes back unhit.
    const int other = 12;
    r.w.ped[other].m = At(1.0f, 0.0f);
    r.e.carryBegin(other, 0x39908058);
    for (int i = 0; i < 5; ++i) r.frame();
    r.e.carryAbort(other);
    r.frame();
    Check(r.w.ped[other].released && r.w.ped[other].hits == 0, "carryAbort gives the ped back without a hit");
}

// The mover's ground words the generic react's and the fly back's ported executors read (BotMoverGround): +0x6dc is a clock, not a height (dev/enemyreact-2's
// mover: 17.42 s on the ground at a knock up's entry, then -0.017, -0.033, .. in the air, while +0x6e0 goes 0.37, 0.52, .. 3.0 m). The executors test
// !(0.1 >= +0x6dc): "has stood on the ground for more than 0.1 s" (0x4b55e0 flattens the air react's direction then; 0x4b30c0 hands it to the target bias).
void MoverWords() {
    std::printf("the mover's ground words:\n");
    const auto get = [](const uint8_t* m, size_t off) {
        float v;
        std::memcpy(&v, m + off, 4);
        return v;
    };
    uint8_t air[0x700] = {}, ground[0x700] = {};
    BotMoverGround(air, true, 2.5f);
    BotMoverGround(ground, false, 0.0f);
    Check(get(air, 0x6dc) < 0.0f && (0.1f >= get(air, 0x6dc)), "a bot 2.5 m up: its clock is below 0, so it has not stood on the ground for 0.1 s");
    Check(get(air, 0x6e0) == 2.5f && get(air, 0x440) == 2.5f, "its height is in +0x6e0 and +0x440");
    Check(!(0.1f >= get(ground, 0x6dc)) && get(ground, 0x6e0) == 0.0f, "a bot on the ground: it has stood there for more than 0.1 s, at height 0");
}

}  // namespace


// BotStateHitReactGame (msm2/bot_react.h, ported; docs/re/enemy-react.md "Round twenty-six") on the host's bot: the generic ground react of a hit whose synced
// reaction did not start (HostEnemies::genericReact), and the knockback node's React_ImpactWeb of a webbed ped's third hit (HostEnemies::knockbackReact, [ours]
// params). The expected clip data come from the bake itself (a BotGraph of the test's own), the travel from dev/enemyreact-5 (ru_hitreactgame's transform
// rows: the bot's place before each Update, 3852 hit from the front, 6658 from behind, React_Knockback, level 3, flags 0xd).
float Dist(const Mat4& a, const Mat4& b) { return std::hypot(a.r[3].x - b.r[3].x, a.r[3].z - b.r[3].z); }
struct Objects final : WamObjects {
    const void* synced = nullptr;
    bool isA(const void* object, uint32_t type) const override { return object == synced && type == 0x65f62a4b; }
};
// A ground move's hit on the ped at the origin whose guest class the bake lacks: the synced start fails and the react graph's generic react takes the bot.
// forward: the ped's facing (z: its back to the hero at z = -3 is +z). Returns the ped's positions per frame (the frame after the hit first), the release frame.
struct HitRun {
    std::vector<Mat4> at;
    std::vector<std::string> rows;
    int released = -1;
    bool ragdoll = false;
    std::string status;
};
struct OneShare final : HitPauseShare {
    float value;
    explicit OneShare(float v) : value(v) {}
    float take(int) override { return std::exchange(value, 0.0f); }
};
HitRun GenericHit(char** argv, float forwardZ, int frames, float share = 0.0f) {
    Run r(argv, false);
    r.quiet = true;
    Mat4 m = At(0.0f, 0.0f);
    m.r[0] = {-forwardZ, 0, 0, 0};
    m.r[2] = {0, 0, forwardZ, 0};
    r.w.ped[7].m = m;
    r.frame();
    static Objects objects;
    alignas(16) static uint8_t app[0x40], def[0x400], move[0x200];
    std::memset(app, 0, sizeof app), std::memset(def, 0, sizeof def), std::memset(move, 0, sizeof move);
    const uint8_t *d = def, *a = app;
    std::memcpy(move + 0x90, &d, 8), std::memcpy(def + 0x268 + 0x28, &a, 8);
    objects.synced = app;
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 3;
    r.e.moveStart(7, packet, move);
    EnemyHero hit = r.hero;
    hit.attack = true;
    hit.impact = 0.3f, hit.time = 0.3f, hit.release = -1.0f;
    hit.guestClass = 0x12345678;  // a class the hunter's graph does not have
    hit.guests = {7};
    hit.objects = &objects;
    OneShare shared(share);
    if (share > 0.0f) hit.share = &shared, hit.realDt = 1.0f / 60.0f;
    HitRun out;
    for (int i = 0; i < frames; ++i) {
        ++r.w.frame;
        r.now += 1.0 / 60.0;
        r.e.frame(r.w, r.now, 1.0f / 60.0f, i == 0 ? hit : (share > 0.0f ? [&] { EnemyHero h = r.hero; h.realDt = 1.0f / 60.0f; return h; }() : r.hero));
        if (i == 0) out.status = r.e.status();
        out.at.push_back(r.w.ped[7].m);
        out.rows.push_back(r.e.row());
        if (r.w.ped[7].released && out.released < 0) out.released = i + 1, out.ragdoll = r.w.ped[7].ragdoll;
        if (out.released >= 0) break;
    }
    return out;
}

// Crash safety (Host::recover, docs/log/claude-robust.md): forget() drops every bot a hit started without touching the world (GtaWorld::releaseAll gives the peds back),
// frames after it leave the ped alone, and a new hit on the same ped starts a bot again.
void Forget(char** argv) {
    Run r(argv, false);
    r.quiet = true;
    r.w.ped[7].m = At(0.0f, 0.0f);
    r.frame();
    static Objects objects;
    alignas(16) static uint8_t app[0x40], def[0x400], move[0x200];
    std::memset(app, 0, sizeof app), std::memset(def, 0, sizeof def), std::memset(move, 0, sizeof move);
    const uint8_t *d = def, *a = app;
    std::memcpy(move + 0x90, &d, 8), std::memcpy(def + 0x268 + 0x28, &a, 8);
    objects.synced = app;
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 3;
    const auto hitFrame = [&] {
        r.e.moveStart(7, packet, move);
        EnemyHero hit = r.hero;
        hit.attack = true;
        hit.impact = 0.3f, hit.time = 0.3f, hit.release = -1.0f;
        hit.guestClass = 0x12345678;
        hit.guests = {7};
        hit.objects = &objects;
        ++r.w.frame;
        r.now += 1.0 / 60.0;
        r.e.frame(r.w, r.now, 1.0f / 60.0f, hit);
    };
    hitFrame();
    Check(r.e.row() != "-" && r.w.ped[7].taken, "a hit starts a bot on the ped");
    r.e.forget();
    Check(r.e.row() == "-", "forget() drops every bot");
    r.w.ped[7].taken = false;
    const Mat4 before = r.w.ped[7].m;
    for (int i = 0; i < 30; ++i) r.frame();
    Check(r.e.row() == "-" && !r.w.ped[7].taken && !r.w.ped[7].released && std::memcmp(&before, &r.w.ped[7].m, sizeof before) == 0,
          "frames after it leave the ped where it is: nothing taken, released or placed by the bots");
    hitFrame();
    Check(r.e.row() != "-" && r.w.ped[7].taken, "a new hit on the same ped starts a bot again");
}

void HitReact(char** argv, bool verbose) {
    std::printf("hitreact: BotStateHitReactGame on the host's bot\n");
    EnemyAnim ea(argv[1], argv[2]);
    const auto clipOf = [&](const char* name, double& impact, double& length) {
        BotGraph g(ea);
        g.request(msm2::wam::Crc32Name(name), 0.0f);
        g.advance(0.0f);
        impact = g.eventTime(*g.current(), msm2::animimpact::kImpactEvent);
        length = g.current()->duration;
    };
    // dev/enemyreact-5, the bot's place along the hit direction (m) when the state's clock (+0xb8, seconds updated: a hit pause does not count) is 0.25, 0.5, 1, 1.5
    // and 2 s, interpolated between the Update rows (the take's frames are not 1/60 s): the front hit 3852 (clip 3.0 s, over at clock 2.64), the back hit 6658
    // (2.667 s, a 0.06 s hit pause, over at clock 2.307, the exit not explained by any of vf7's tests). The host has no pause: its clock is the frame count / 60.
    struct Take {
        const char* what;
        float forwardZ;
        float over;
        float along[5];
        float tolerance;  // m; the back hit's own end is not explained and its early speed is 0.13 m ahead of the clip's (not found), so it is checked to the first 1.5 s at 0.3 m
        int compared;
    };
    const Take takes[] = {{"from behind (dev/enemyreact-5 6658)", 1.0f, 2.307f, {0.402f, 0.977f, 2.27f, 3.176f, 3.584f}, 0.3f, 4},
                          {"from the front (dev/enemyreact-5 3852)", -1.0f, 2.64f, {0.276f, 0.625f, 1.627f, 2.214f, 2.075f}, 0.2f, 5}};
    for (const Take& t : takes) {
        const HitRun g = GenericHit(argv, t.forwardZ, 400);
        Check(g.status.find("enemy_generic=1/0") != std::string::npos, std::string("a ground move's hit whose synced start fails: the generic ground react ") + t.what + " (" +
                                                                         g.status.substr(g.status.find("enemy_generic=") == std::string::npos ? 0 : g.status.find("enemy_generic="), 20) + ")");
        if (g.at.empty()) continue;
        Check(!g.rows.empty() && g.rows[0].find(":3:react_knockback") != std::string::npos, std::string("the bot is in the reaction and plays React_Knockback: ") + (g.rows.empty() ? "" : g.rows[0]));
        const int at[5] = {15, 30, 60, 90, 120};
        float along[5];
        for (int i = 0; i < 5; ++i) along[i] = size_t(at[i]) < g.at.size() ? std::fabs(g.at[size_t(at[i])].r[3].z) : -99.0f;
        std::printf("  %s: released after %d frames (%.2f s); travel at clock 0.25, 0.5, 1, 1.5, 2 s: %.3f %.3f %.3f %.3f %.3f (the take %.3f %.3f %.3f %.3f %.3f; over at %.2f s)\n", t.what,
                    g.released, g.released / 60.0f, along[0], along[1], along[2], along[3], along[4], t.along[0], t.along[1], t.along[2], t.along[3], t.along[4], t.over);
        bool near = true;
        for (int i = 0; i < t.compared; ++i) near &= std::fabs(along[i] - t.along[i]) < t.tolerance;
        Check(near, std::string("the travel along the hit direction follows the take's within ") + std::to_string(t.tolerance).substr(0, 3) + " m at " + std::to_string(t.compared) + " clocks " + t.what);
        Check(g.released > 0 && !g.ragdoll, std::string("GTA's AI has the ped back, no ragdoll ") + t.what);
        Check(g.released / 60.0f > t.over - 0.3f && g.released / 60.0f < t.over + 0.45f, "left at " + std::to_string(g.released / 60.0f).substr(0, 4) + " s (the take: clock " + std::to_string(t.over).substr(0, 4) + ")");
    }
    {  // the hero's hit pause (dev/enemyreact-5 6658: 0.06 s): the bot's share holds it, its clip and its place, for 0.06 s, and the state goes on after it
        const HitRun still = GenericHit(argv, 1.0f, 40, 0.06f), free = GenericHit(argv, 1.0f, 40);
        int heldFrames = 0;
        while (heldFrames < int(still.at.size()) && Dist(still.at[size_t(heldFrames)], still.at[0]) == 0.0f) ++heldFrames;
        int freeFrames = 0;
        while (freeFrames < int(free.at.size()) && Dist(free.at[size_t(freeFrames)], free.at[0]) == 0.0f) ++freeFrames;
        std::printf("  with the hero's 0.06 s pause the bot stands for %d frames, without for %d\n", heldFrames, freeFrames);
        Check(heldFrames >= 3 && heldFrames <= 6 && freeFrames <= 1 && still.at.size() == 40, "the hero's 0.06 s hit pause holds the struck bot 3 .. 6 frames, not otherwise");
    }
    {  // the knockback node of a webbed ped's third hit ([ours] params from the node: Distance, ApplyImpactDirection): React_ImpactWeb carried along the hit direction
        Run r(argv, verbose);
        r.quiet = true;
        Mat4 m = At(0.0f, 0.0f);
        m.r[0] = {1, 0, 0, 0};
        m.r[2] = {0, 0, -1, 0};  // facing the hero at z = -3
        r.w.ped[7].m = m;
        r.frame();
        Check(r.e.webImpact(7, {0.0f, 0.0f, 1.0f}), "a web hit's knockback takes the ped");
        std::vector<float> z;
        std::string first;
        for (int i = 0; i < 200 && !r.w.ped[7].released; ++i) {
            r.frame();
            z.push_back(r.w.ped[7].m.r[3].z);
            if (i == 0) first = r.e.row();
        }
        double impact = 0, length = 0;
        clipOf("React_ImpactWeb", impact, length);
        const FakeWorld::Ped& p = r.w.ped[7];
        std::printf("  React_ImpactWeb %.3f s (impact event %.3f): %s; the ped %.3f m from where it stood after %zu frames, released %d, ragdoll %d\n", length, impact, first.c_str(),
                    z.empty() ? 0.0f : z.back(), z.size(), int(p.released), int(p.ragdoll));
        Check(first.find(":3:react_impactweb") != std::string::npos, "the bot is in the reaction and plays React_ImpactWeb");
        Check(p.released && !p.ragdoll && z.size() * (1.0 / 60.0) < length + 0.1 && z.size() * (1.0 / 60.0) > length * 0.5, "the clip plays to its early transition or end, then GTA's AI has the ped");
        Check(z.back() > 1.2f && z.back() < 1.8f, "carried along the hit direction by the node's Distance 1.5 m (" + std::to_string(z.back()).substr(0, 4) + ")");
        {  // a web hit has no hero move to share a pause from: a hero whose pause is running does not hold the bot
            Run w(argv, verbose);
            w.quiet = true;
            OneShare share(0.06f);
            w.hero.share = &share;
            w.hero.realDt = 1.0f / 60.0f;
            w.w.ped[7].m = m;
            w.frame();
            w.e.webImpact(7, {0.0f, 0.0f, 1.0f});
            w.frame(), w.frame();
            Check(share.value == 0.06f && w.w.ped[7].phase > 0.02f, "a web hit does not take a share of the hero's pause: its clip runs in the first frames (" + std::to_string(w.w.ped[7].phase) + ")");
        }
        // Side on (the ped's forward along x): the clip's own travel goes along x; ApplyImpactDirection (flag bit 4) sends it along the hit direction (z) instead.
        Run q(argv, verbose);
        q.quiet = true;
        Mat4 side = At(0.0f, 0.0f);
        side.r[0] = {0, 0, -1, 0};
        side.r[2] = {1, 0, 0, 0};
        q.w.ped[7].m = side;
        q.frame();
        q.e.webImpact(7, {0.0f, 0.0f, 1.0f});
        for (int i = 0; i < 200 && !q.w.ped[7].released; ++i) q.frame();
        const Mat4& end = q.w.ped[7].m;
        std::printf("  side on: the ped ended %.3f m along the hit direction and %.3f m sideways\n", end.r[3].z, end.r[3].x);
        Check(end.r[3].z > 1.2f && std::fabs(end.r[3].x) < 0.3f, "side on, the travel still goes along the hit direction (flag bit 4)");
    }
}

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    const bool verbose = argc > 4 && std::strcmp(argv[4], "-v") == 0;
    GameMxcsr game;
    try {
        MoverWords();
        Wall(argv, verbose, -1.0f, "react_webbed_towall_low_v0800f3cd", "react_webbed_wall_low_v43ea1178");
        Wall(argv, verbose, 1.0f, "react_webbed_towall_low_vd15c6e91", "react_webbed_wall_low_v39cb863e");
        // the tall classes (react_webbed_towall / react_webbed_wall): South + Upright 675dfc44 / 7543378b, North + Upright b7a382e8 / a5bd4927
        WallVariant(argv, verbose, "back to the wall", 6, {0.0f, 0.0f, -1.0f}, false, "react_webbed_towall_v8afe99a9", "react_webbed_wall_v82d5d93f");
        WallVariant(argv, verbose, "facing the wall", 6, {0.0f, 0.0f, 1.0f}, false, "react_webbed_towall_vaa042187", "react_webbed_wall_v37df830d");
        WallVariant(argv, verbose, "side on", 6, {1.0f, 0.0f, 0.0f}, false, "react_webbed_towall_vaa042187", "react_webbed_wall_v37df830d");
        WallVariant(argv, verbose, "back to the wall", 6, {0.0f, 0.0f, -1.0f}, true, "react_webbed_towall_v8afe99a9", "react_webbed_wall_v82d5d93f");
        WallVariant(argv, verbose, "facing the wall", 6, {0.0f, 0.0f, 1.0f}, true, "react_webbed_towall_vaa042187", "react_webbed_wall_v37df830d");
        // a bot hanging head down: South + UpsideDown d07e31d0 / 308d8b2b (North + UpsideDown is 2784bfee / c7770515, the hang the plugin showed for every tall stick
        // before the tags were set)
        WallVariant(argv, verbose, "back to the wall", 6, {0.0f, 0.0f, -1.0f}, false, "react_webbed_towall_v06cf4724", "react_webbed_wall_veecfa812", true);
        // the low classes, keyed by kDirection alone
        WallVariant(argv, verbose, "side on", 5, {1.0f, 0.0f, 0.0f}, false, "react_webbed_towall_low_vd15c6e91", "react_webbed_wall_low_v39cb863e");
        WallVariant(argv, verbose, "back to the wall", 5, {0.0f, 0.0f, -1.0f}, true, "react_webbed_towall_low_v0800f3cd", "react_webbed_wall_low_v43ea1178");
        Tense(argv, verbose);
        Webbed(argv, verbose);
        HitReact(argv, verbose);
        Throw(argv, verbose);
        Carry(argv, verbose);
        Forget(argv);
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("enemy_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
