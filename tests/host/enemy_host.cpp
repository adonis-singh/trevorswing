// HostEnemies offline: the bot host (gta/plugin/src/msm2host/enemy.cpp) over a world without a game, so a bot-side
// change is checked in seconds instead of a plugin reload.
//   enemy_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
// Scenarios (each prints its bot row when it changes; -v every frame):
//   wall   webWall on a ped 1 m off a wall: the intro class plays before the held class (its length is its variant's),
//          the ped stays the bot's, on the wall, with the final blow sent once.
//   throw  syncBegin .. syncEnd(thrown) with React_KickThrow: the clip goes on with its root motion after the release,
//          then the ped is released to the ragdoll, moving, away from where it was let go.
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

void Wall(char** argv, bool verbose) {
    std::printf("wall\n");
    Run r(argv, verbose);
    const int ped = 7;
    r.w.ped[ped].m = At(0.0f, 0.0f);
    r.frame();
    // a wall 1 m behind the ped (the hero stands at -z), its normal toward the hero
    r.e.webWall(ped, {0.0f, 1.0f, 1.0f}, {0.0f, 0.0f, -1.0f});
    for (int i = 0; i < 120; ++i) r.frame();
    const FakeWorld::Ped& p = r.w.ped[ped];
    for (const Play& c : p.plays) std::printf("  play %4d %s\n", c.frame, c.clip.c_str());
    const int intro = Shown(p, "react_webbed_towall", r.w.frame);
    std::printf("  intro shown %d frames\n", intro);
    Check(p.taken && !p.released, "the ped stays the bot's");
    Check(p.hits == 1, "one final blow");
    Check(intro >= 2, "the intro class plays before the held class");
    Check(Shown(p, "react_webbed_wall", r.w.frame) > 60, "the held class stays");
    Check(std::fabs(p.m.r[3].z - (1.0f - 0.165f)) < 1e-3f && std::fabs(p.m.r[3].x) < 1e-3f, "the body 0.165 m off the wall point");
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
    int n = 0, turned = 0;
    float far = 0.0f;
    while (!p.released && n < 600) {
        r.frame();
        ++n;
        const float at = std::sqrt(p.m.r[3].x * p.m.r[3].x + p.m.r[3].z * p.m.r[3].z);
        turned += at < far - 0.05f;
        far = std::fmax(far, at);
    }
    const float d = std::sqrt(p.m.r[3].x * p.m.r[3].x + p.m.r[3].z * p.m.r[3].z);
    const float v = std::sqrt(p.velocity.x * p.velocity.x + p.velocity.y * p.velocity.y + p.velocity.z * p.velocity.z);
    std::printf("  released after %d frames, %.2f m away, %.2f m/s, hits %d\n", n, d, v, p.hits);
    Check(p.released && p.ragdoll, "the ragdoll takes the ped at the clip's end");
    Check(n > 5, "the clip goes on after the release");
    Check(d > 1.0f, "the clip's root motion carried the ped");
    Check(turned == 0, "the flight does not turn back on itself");
    Check(p.hits == 1, "one final blow");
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
        Wall(argv, verbose);
        Throw(argv, verbose);
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("enemy_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
