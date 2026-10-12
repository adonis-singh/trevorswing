// HostEnemies offline: the bot host (gta/plugin/src/msm2host/enemy.cpp) over a world without a game, so a bot-side
// change is checked in seconds instead of a plugin reload.
//   enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// Scenarios (each prints its bot row when it changes; -v every frame):
//   wall   webWall on a ped 1 m off a wall, facing off it and facing it: the Low classes' variants of that facing, the
//          intro before the held class, the ped the bot's, on the wall, turned as MSM2 does, one final blow.
//   throw  syncBegin .. syncEnd(thrown) with React_KickThrow: the ragdoll takes the ped at the release, launched with
//          the speed and pitch of the react graph's fly back of the throw, away from the hero.
//   carry  the web throw of an unarmed ped (carryBegin .. carryThrow): the ped the bot's and where the hero's state puts it, the react graph's
//          BotReactAttachedToWebNodeDef picked, the classes it shows in order (its own class of the hero's clip where the bake has one, else the held
//          pose), the ragdoll at the release launched as the fly back of the node's OnThrowAway says; carryAbort gives it back unhit.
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
        void setTimes(const float (&)[3]) override {}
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
    double now = 0.0;
    std::string last;
    Run(char** argv, bool v) : e(argv[1], argv[2], argv[3]), verbose(v) { hero.world = At(0.0f, -3.0f); }
    void frame() {
        ++w.frame;
        now += 1.0 / 60.0;
        e.frame(w, now, 1.0f / 60.0f, hero);
        const std::string row = e.row();
        if (verbose || row != last) std::printf("  %4d %s\n", w.frame, row.c_str());
        last = row;
    }
};

// The frames a ped showed a clip whose name starts with `prefix`, from its first play to the next play.
int Shown(const FakeWorld::Ped& p, const char* prefix, int end) {
    for (size_t i = 0; i < p.plays.size(); ++i)
        if (p.plays[i].clip.rfind(prefix, 0) == 0) return (i + 1 < p.plays.size() ? p.plays[i + 1].frame : end) - p.plays[i].frame;
    return 0;
}

// facing: the ped's forward z (-1 toward the hero, off the wall; +1 at the wall).
void Wall(char** argv, bool verbose, float facing, const char* intro, const char* held) {
    std::printf("wall, the ped facing %s\n", facing < 0.0f ? "the hero" : "the wall");
    Run r(argv, verbose);
    const int ped = 7;
    Mat4 m = At(0.0f, 0.0f);
    m.r[0].x = facing;
    m.r[2].z = facing;
    r.w.ped[ped].m = m;
    r.frame();
    // a wall 1 m behind the ped (the hero stands at -z), its normal toward the hero
    r.e.webWall(ped, {0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, -1.0f});
    for (int i = 0; i < 120; ++i) r.frame();
    const FakeWorld::Ped& p = r.w.ped[ped];
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    Check(p.taken && !p.released, "the ped stays the bot's");
    Check(p.hits == 1, "one final blow");
    // dev/webshot-5's variants of the Low classes by the direction tag (front 0800f3cd / 43ea1178, North d15c6e91 /
    // 39cb863e): 0.23 s and 0.27 s intros
    Check(p.plays.size() == 2 && p.plays[0].clip == intro && p.plays[1].clip == held, "the Low classes' variants of the facing");
    Check(Shown(p, "react_webbed_towall_low", r.w.frame) >= 13, "the intro plays its clip before the held class");
    Check(Shown(p, "react_webbed_wall_low", r.w.frame) > 60, "the held class stays");
    Check(std::fabs(p.m.r[3].z - (1.0f - 0.165f)) < 1e-3f && std::fabs(p.m.r[3].x) < 1e-3f, "the body 0.165 m off the wall point");
    Check(std::fabs(p.m.r[2].z - facing) < 1e-3f, facing < 0.0f ? "its back to the wall" : "its face to the wall");
}

void Throw(char** argv, bool verbose) {
    std::printf("throw\n");
    Run r(argv, verbose);
    const int ped = 9;
    r.w.ped[ped].m = At(0.0f, 0.0f);
    r.frame();
    SyncedActor* a = r.e.syncBegin(ped, 0xfbaf0e01);  // React_KickThrow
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
    const int ped = 11;
    r.w.ped[ped].m = At(0.0f, 0.0f);
    r.frame();
    r.e.carryBegin(ped, 0x39908058);  // the hero's WebSling_Spin_Yank
    Mat4 last{};
    for (int i = 0; i < 90; ++i) {
        if (i == 12) r.e.carryClass(ped, 0x74e2cb33);  // WebSling_Spin_Spin
        // round the hero (at z = -3) on a 2 m circle, 1.2 m up
        const float a = 0.12f * float(i);
        last = At(2.0f * std::sin(a), -3.0f + 2.0f * std::cos(a));
        last.r[3].y = 1.2f;
        r.e.carryPlace(ped, last);
        r.frame();
    }
    const FakeWorld::Ped& p = r.w.ped[ped];
    Check(p.taken && !p.released, "the ped is the bot's while it is on the web");
    Check(std::fabs(p.m.r[3].x - last.r[3].x) + std::fabs(p.m.r[3].y - last.r[3].y) + std::fabs(p.m.r[3].z - last.r[3].z) < 1e-4f, "placed where the web throw puts it");
    Check(p.hits == 0, "no hit before the release");
    Check(HasPick(r.e.status(), "BotReactAttachedToWebNodeDef"), "the react graph's BotReactAttachedToWebNodeDef is the reaction");
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    // The classes in order: the bot's own WebSling_Spin_Yank then WebSling_Spin_Spin when the bake has them; else the held pose, once.
    bool order = !p.plays.empty();
    size_t stage = 0;
    static const char* const kOrder[] = {"websling_spin_yank", "websling_spin_spin"};
    for (const Play& c : p.plays) {
        if (c.clip.rfind("react_carry_idle", 0) == 0) continue;
        while (stage < 2 && c.clip.rfind(kOrder[stage], 0) != 0) ++stage;
        order = order && stage < 2;
    }
    Check(order, "the shown classes: the hero's yank class, then his spin class (the bot's own), or the held pose React_Carry_Idle where the bake lacks them");
    r.e.carryThrow(ped, {1.0f, 0.0f, 0.0f});
    r.frame();
    const Vec3 v = p.velocity;
    const float speed = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    std::printf("  released with (%.2f %.2f %.2f) m/s, hits %d\n", v.x, v.y, v.z, p.hits);
    Check(p.released && p.ragdoll, "the ragdoll takes the ped at the release");
    // the fly back of the node's OnThrowAway ("YankedWhileWebbed": OutgoingSpeed 20 at OutgoingPitch 5 degrees)
    Check(HasPick(r.e.status(), "BotReactFlyBackNodeDef"), "the fly back of the node's OnThrowAway");
    Check(std::fabs(speed - 20.0f) < 1e-3f && std::fabs(v.y - 20.0f * std::sin(5.0f * 0.017453292f)) < 1e-3f, "launched at the fly back's OutgoingSpeed and OutgoingPitch");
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

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    const bool verbose = argc > 4 && std::strcmp(argv[4], "-v") == 0;
    GameMxcsr game;
    try {
        Wall(argv, verbose, -1.0f, "react_webbed_towall_low_v0800f3cd", "react_webbed_wall_low_v43ea1178");
        Wall(argv, verbose, 1.0f, "react_webbed_towall_low_vd15c6e91", "react_webbed_wall_low_v39cb863e");
        Throw(argv, verbose);
        Carry(argv, verbose);
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("enemy_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
