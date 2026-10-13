// HostEnemies offline: the bot host (gta/plugin/src/msm2host/enemy.cpp) over a world without a game, so a bot-side
// change is checked in seconds instead of a plugin reload.
//   enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// Scenarios (each prints its bot row when it changes; -v every frame):
//   wall   webWall (BotStateWallStuck's port, wallstuck.h) on a ped before a wall, facing off it and facing it: the Low classes' variants of that facing, the
//          frames of dev/webshot-5 (the web patch, the body at its place, the held class), the ped the bot's, on the wall, turned as MSM2 does, one final blow;
//          the variants MSM2's hit react tags pick for kind 5 and kind 6 with the ped's back to the wall, facing it and side on, from standing and from the web
//          impact's reaction, with the intro's length and the pivot.
//   throw  syncBegin .. syncEnd(thrown) with React_KickThrow: the ragdoll takes the ped at the release, launched with
//          the speed and pitch of the react graph's fly back of the throw, away from the hero.
//   carry  the web throw of an unarmed ped (carryBegin .. carryThrow): the ped the bot's, its pelvis where the hero's web holds it, the react graph's
//          BotReactAttachedToWebNodeDef picked, the classes it shows in order (its own classes of the hero's clips at the hero's phase when the bake
//          has them, else the held pose), the ragdoll at the release launched as the fly back of the node's OnThrowAway says; carryAbort gives it back
//          unhit. Both bakes pass; the output says which one the graph directory has.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "enemy.h"
#include "mxcsr.h"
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
            w.ped[id].plays.push_back({w.frame, clips[0]});
        }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&phases)[3]) override { w.ped[id].phase = phases[0]; }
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
    r.e.carryThrow(ped, {1.0f, 0.0f, 0.0f});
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
        Throw(argv, verbose);
        Carry(argv, verbose);
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("enemy_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
