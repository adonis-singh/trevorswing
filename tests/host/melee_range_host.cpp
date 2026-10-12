// The clip a hosted melee move plays by its target's range and side: X on the real WAM picker (the press rig), the picked move started through
// HostMeleeSynced::begin (HeroStateMeleeBase vf24 0x1247b30: the attack tags 0xfbb590 with the move's target actor) on the hero's graph, the real melee
// manager and the bot host. MSM2 keys these classes' clip groups by tags the attack tags set from the target:
//   Combo_Ground_1  kDirection x kRange (Short: the *_spinleftkick clips, 64 frames; Long: aggro_melee_introlong_*, 47 or 52 frames)
//   Combo_Ground_2  kRange (Short aggro_melee_combo_02_v2, 37 frames; Long aggro_melee_combof2_roundhouse_long, 44 frames; no default entry)
//   DodgeUnder      kHitDirection (Front / Back, no default entry: without the tag no clip, 1/30 s)
//   BackAttack      kRange (Short 63 frames, Long 66 frames; no default entry)
// kRange is Short up to the action's AnimFilterShortRangeMax (2.5 m for these actions), Long from AnimFilterLongRangeMin (2.5 m).
// The geometries are MSM2's own (dev/thin-1, the SyncedAnimManager's first solve of each move: the guest in the hero's frame, MSM2 space: x left, z
// forward) with the impact time its manager held for the hero's clip (participant +0x44), which names the clip:
//   frame 3605  Combo_Ground_1, guest at (-0.629, -4.012): impact 0.6702 = aggro_melee_introlong_r180 (kDirectionSouthEast, kRangeLong)
//   frame 7165  Combo_Ground_1, guest at (+1.429, -2.873): impact 0.6000 = aggro_melee_introlong_l180 (kDirectionSouthWest, kRangeLong)
//   frame 8549  Combo_Ground_1, guest at (-0.035, +0.886): impact 0.3021 = a *_spinleftkick clip (kRangeShort)
//   frame 6917  Combo_Ground_2, guest at (+4.070, +4.472): impact 0.3333 = aggro_melee_combof2_roundhouse_long (kRangeLong)
//   frame 3652  Combo_Ground_2, guest at ( 0.000, +1.018): impact 0.3000 = aggro_melee_combo_02_v2 (kRangeShort)
// The Combo_Ground_1 rows run the whole start (the picker's move through HostMeleeSynced::begin). The picker's rig does not reach the second hit, a dodge
// or a back attack, so the Combo_Ground_2, DodgeUnder and BackAttack rows request the class under the tags HostWam::userAttack (the call vf24 makes) sets
// for the rig's real target, and under the tags of the call without the target (the host before). DodgeUnder and BackAttack are in no take with these hooks.
// Usage: melee_range_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "enemy.h"
#include "fake_ped_world.h"
#include "melee.h"
#include "swing_anim_graph.h"
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;
namespace ag = msm2::animgraph;

namespace {

constexpr uint32_t kRange = 0x7e41973b, kRangeShort = 0xbe49abbe, kRangeLong = 0x3b482ae0;
constexpr uint32_t kHitDirection = 0xd2af81f0, kHitFront = 0x85e3862c, kHitBack = 0xcb6bc5db;
constexpr uint32_t kMeleeTarget = 0xd86b4289, kTargetPresent = 0xfd719b99, kTargetMissing = 0xf06d4e57;
constexpr uint32_t kDirection = 0x04548da6, kNorth = 0x3444af63, kEast = 0xeef2044b, kWest = 0x13eb3383, kSouthEast = 0x609b31a4, kSouthWest = 0x9d82066c;
constexpr uint32_t kCombatLocationGround = 0x28320e0e;
constexpr uint32_t kImpactEvent = 0x5c8c0ec0;  // SyncedAnimImpactEvent
constexpr uint32_t kComboGround1 = 0x017bc414, kComboGround2 = 0x987295ae, kDodgeUnder = 0xe3b6b276, kBackAttack = 0x80cd410c;

struct NoHooks final : MeleeHooks {
    void move(const Vec3&, const Vec3&, bool) override {}
    bool predict(msm2::predict::TrajectoryResult&, const msm2::predict::PredictArgs&) override { return false; }
    void dodgeContinue() override {}
    void dropoffDirection(const Vec3&) override {}
    void hits(const std::vector<WamHit>&) override {}
};

// A ped at (x, z) in the hero's frame (MSM2 space: x left, z forward), facing the hero or with its back to him.
WorldPed PedAt(float x, float z, bool backToHero) {
    WorldPed p = Rig::FacingPed();
    const float len = std::sqrt(x * x + z * z), s = backToHero ? 1.0f : -1.0f;
    const Vec3 f{s * x / len, 0.0f, s * z / len};  // the ped's forward
    p.m.r[2] = {f.x, 0, f.z, 0};
    p.m.r[0] = {f.z, 0, -f.x, 0};
    p.m.r[3] = {x, 0, z, 1};
    return p;
}

// What the hero's graph holds after a class started under the tags.
struct Played {
    uint32_t cls = 0, clip = 0, frames = 0;
    float seconds = 0, impact = -1;
    uint32_t range = 0, hit = 0, target = 0, direction = 0;
};
Played Read(GraphSwingAnim& swing) {
    Played o;
    ag::Graph& g = swing.heroGraph();
    o.range = g.Tag(kRange), o.hit = g.Tag(kHitDirection), o.target = g.Tag(kMeleeTarget), o.direction = g.Tag(kDirection);
    const ag::Instance* in = g.Current(0);
    if (!in) return o;
    o.cls = in->cls->hash();
    o.seconds = in->duration;
    if (const ag::ClipDef* c = in->clipOf[in->cls->root() / 4]) o.clip = c->key, o.frames = c->frames;
    if (const auto e = g.FirstEvent(*in, kImpactEvent)) o.impact = e->time;
    return o;
}
const char* RangeName(uint32_t v) { return v == kRangeShort ? "Short" : v == kRangeLong ? "Long" : v ? "other" : "unset"; }
const char* HitName(uint32_t v) { return v == kHitFront ? "Front" : v == kHitBack ? "Back" : v ? "other" : "unset"; }
const char* DirectionName(uint32_t v) {
    return v == kNorth ? "North" : v == kEast ? "East" : v == kWest ? "West" : v == kSouthEast ? "SouthEast" : v == kSouthWest ? "SouthWest" : v ? "other" : "unset";
}
const char* TargetName(uint32_t v) { return v == kTargetPresent ? "Present" : v == kTargetMissing ? "Missing" : v ? "other" : "unset"; }
void Print(const char* what, const Played& p) {
    std::printf("      %s: class %08x clip %08x, %u frames, %.4f s, impact %.4f; kDirection %s, kRange %s, kHitDirection %s, kMeleeTarget %s\n", what, p.cls,
                p.clip, p.frames, double(p.seconds), double(p.impact), DirectionName(p.direction), RangeName(p.range), HitName(p.hit), TargetName(p.target));
}

// The rig with the hero's graph, a world holding the rig's ped, the bot host and the hosted state: X toward the ped gives the picker's move, begin() starts
// it (vf24's tags, vf25's class request and manager).
struct Scene {
    Rig r;
    GraphSwingAnim swing;
    FakeWorld world;
    HostEnemies enemies;
    HostMeleeSynced synced;
    NoHooks hooks;
    msm2::dropoff::DropoffHunter dropoff{};
    msm2::state::MeleeData data{};
    Mat4 hero{};
    Scene(const char* const* argv, const WorldPed& ped) : r(argv, ped), swing(argv[5], argv[1], "peter"), enemies(argv[5], argv[1], argv[6]) {
        hero = r.hero.matrix();
        world.ped[ped.entity].m = ped.m;
        EnemyHero eh;
        eh.world = hero;
        enemies.frame(world, r.now, kDt, eh);
        swing.frameStart(0.0f);
    }
    MeleeFrame frame() { return {r.now, kDt, hero, r.hero.moverImage, nullptr, &dropoff, 0.0f, &r.wam, &swing, &hooks, &enemies}; }
    // The picked move's start; the heading is the direction to the ped (the transition's, 0x1108c30).
    Played begin(const Pick& p, const WorldPed& ped) {
        const float x = ped.m.r[3].x, z = ped.m.r[3].z, len = std::sqrt(x * x + z * z);
        data = {};
        data.dir = {x / len, 0.0f, z / len};
        data.move = p.move;
        data.stance = kCombatLocationGround;
        const MeleeFrame f = frame();
        synced.begin(f, data);
        return Read(swing);
    }
};

void Combo1(const char* const* argv, float x, float z, uint32_t wantDirection, uint32_t wantRange, uint32_t wantFrames, float takeImpact, const char* take) {
    const WorldPed ped = PedAt(x, z, false);
    Scene s(argv, ped);
    const Pick p = Press(s.r, kX, 12);
    char what[160];
    std::snprintf(what, sizeof what, "Combo_Ground_1, ped at (%+.3f, %+.3f), %.2f m [%s]", double(x), double(z), double(std::sqrt(x * x + z * z)), take);
    if (!p.found || p.name != "ComboGround1") {
        Check(false, std::string(what) + ": the picker gave " + p.name);
        return;
    }
    const Played a = s.begin(p, ped);
    Print(what, a);
    Check(a.cls == kComboGround1 && a.direction == wantDirection && a.range == wantRange && a.target == kTargetPresent && a.hit == kHitFront,
          std::string(what) + ": kDirection " + DirectionName(wantDirection) + ", kRange " + RangeName(wantRange) +
              ", kMeleeTarget Present, kHitDirection Front (the ped faces the hero)");
    Check(a.frames == wantFrames && std::fabs(a.impact - takeImpact) < 2e-4f,
          std::string(what) + ": the clip MSM2's manager held (impact " + std::to_string(takeImpact) + " s)");
}

// A class under the attack tags of the rig's real target (HostWam::userAttack, the call vf24 makes; without a move the thresholds are 2.5 m, which
// are these actions' own), and under the tags of the call without the target (the host before). takeImpact: the impact time MSM2's manager held (-1 none).
void ClassByTags(const char* const* argv, const char* name, uint32_t cls, float x, float z, bool backToHero, uint32_t wantRange, uint32_t wantHit, uint32_t wantFrames,
                 uint32_t framesWithoutTarget, float takeImpact = -1.0f, const char* take = "") {
    const WorldPed ped = PedAt(x, z, backToHero);
    char what[200];
    std::snprintf(what, sizeof what, "%s, ped at (%+.3f, %+.3f), %.2f m%s%s%s", name, double(x), double(z), double(std::sqrt(x * x + z * z)),
                  backToHero ? ", its back to the hero" : ", facing the hero", *take ? " " : "", take);
    for (const bool withTarget : {false, true}) {
        Scene s(argv, ped);
        const float len = std::sqrt(x * x + z * z);
        const Vec3 heading{x / len, 0.0f, z / len};
        ag::Graph& g = s.swing.heroGraph();
        s.r.wam.userAttack(g, withTarget ? s.r.wam.actorOf(s.r.wam.pedHandle(ped.entity)) : 0, reinterpret_cast<const uint8_t*>(&heading), 0, false);
        g.Request(cls, -1.0f);
        const Played a = Read(s.swing);
        Print((std::string(what) + (withTarget ? " (the target)" : " (no target, the host before)")).c_str(), a);
        if (withTarget) {
            Check(a.range == wantRange && a.hit == wantHit && a.target == kTargetPresent && a.frames == wantFrames,
                  std::string(what) + ": kRange " + RangeName(wantRange) + ", kHitDirection " + HitName(wantHit) + ", " + std::to_string(wantFrames) + " frames");
            if (takeImpact >= 0.0f)
                Check(std::fabs(a.impact - takeImpact) < 2e-4f, std::string(what) + ": the clip MSM2's manager held (impact " + std::to_string(takeImpact) + " s)");
        } else {
            Check(a.range == kRangeShort && a.hit == 0 && a.target == kTargetMissing && a.frames == framesWithoutTarget,
                  std::string(what) + ": without the target kRange Short, no kHitDirection, kMeleeTarget Missing: " +
                      (framesWithoutTarget ? std::to_string(framesWithoutTarget) + " frames" : std::string("no clip, 1/30 s")));
        }
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 7) {
        std::fprintf(stderr, "usage: melee_range_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    try {
        Combo1(argv, -0.035f, 0.886f, kNorth, kRangeShort, 64, 0.3021f, "thin-1 8549");
        Combo1(argv, -0.629f, -4.012f, kSouthEast, kRangeLong, 52, 0.6702f, "thin-1 3605");
        Combo1(argv, 1.429f, -2.873f, kSouthWest, kRangeLong, 52, 0.6000f, "thin-1 7165");
        ClassByTags(argv, "Combo_Ground_2", kComboGround2, 0.0f, 1.018f, false, kRangeShort, kHitFront, 37, 37, 0.3000f, "[thin-1 3652]");
        ClassByTags(argv, "Combo_Ground_2", kComboGround2, 4.070f, 4.472f, false, kRangeLong, kHitFront, 44, 37, 0.3333f, "[thin-1 6917]");
        ClassByTags(argv, "DodgeUnder", kDodgeUnder, 0.0f, 1.5f, false, kRangeShort, kHitFront, 48, 0);
        ClassByTags(argv, "DodgeUnder", kDodgeUnder, 0.0f, 1.5f, true, kRangeShort, kHitBack, 48, 0);
        ClassByTags(argv, "BackAttack", kBackAttack, 0.0f, 2.0f, true, kRangeShort, kHitBack, 63, 63);
        ClassByTags(argv, "BackAttack", kBackAttack, 0.0f, 3.5f, true, kRangeLong, kHitBack, 66, 63);
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        ++fails;
    }
    std::printf("melee_range_host: %s\n", fails ? "FAIL" : "PASS");
    return fails != 0;
}
