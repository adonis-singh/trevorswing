// X in the air through the whole traversal (msm2host::makePorted, as the plugin runs it) on the ped world rig (ped_world.h): the hero on a flat floor facing +z jumps
// (A, as gta/harness/combat_check.py --jump does) and X goes down 0.3 s after A is released. What the WAM picker gives the press, by what is around:
//   - nobody in reach: ComboAir1, HeroStateMeleeAir (state melee_air), class Combo_Air_1 (a plain clip, 1.3 s);
//   - a ped on the ground within the air-to-ground reach (1.6 .. 5 m here): AirToGround, HeroStateMeleeTweakSync (HostSwingKick, state swing_kick), class
//     Air_To_Ground_Attack (a plain clip);
//   - X held with a swing point above: the swing kick (SwingKick, the same state), class SwingKick, whose clip group is keyed by kRange.
// PENDING known defect 15 ("Combo air 1: Trevor turns to face the camera, holds one pose with no animation, then snaps forward into the swing kick") is the first and the
// third of these in a row. Checked here, per frame:
//   - the air combo keeps the heading the hero had when X went down, for a hero facing along, across and against the camera (the stick at rest);
//   - its clip's time advances every frame and the clip the GTA side plays is the class's baked one;
//   - the attack tags (0xfbb590, HeroWAMUser): without a target kMeleeTarget Missing; with one kMeleeTarget Present, kHitDirection Front and kRange by the target's distance
//     against the move's AnimFilterShortRangeMax / LongRangeMin (2.5 m) - HeroStateMeleeTweakSync's vf24 gives the target as HeroStateMeleeBase's does;
//   - the swing kick on a ped 6 m ahead keeps vf24's own kRange (Long: the 2.0 s clip); on a ped 3 m ahead vf24 asks the mover history's average velocity
//     (HeroMoverManager vf27) and takes Short: the 2.0667 s clip. No state throws.
//   airmelee_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

namespace {

constexpr uint32_t kComboAir1 = 0xa8703c07, kAirToGround = 0xd37b0c4e, kSwingKickClass = 0x932e8f5d;
// The attack tags and their values (port/wamuser/attack.cpp).
constexpr uint32_t kRange = 0x7e41973b, kRangeShort = 0xbe49abbe, kRangeLong = 0x3b482ae0;
constexpr uint32_t kMeleeTarget = 0xd86b4289, kPresent = 0xfd719b99, kMissing = 0xf06d4e57;
constexpr uint32_t kHitDirection = 0xd2af81f0, kFront = 0x85e3862c;

struct Shot {
    float pedZ = -1;       // a ped at (0, 0, pedZ); < 0: none
    int xFrames = 5;       // X held this long (combat_check's 0.08 s; 40: the swing kick's hold)
    Vec3 forward{0, 0, 1};
    float ceiling = 0;     // a slab at this height: the swing kick's attach point
};

// One hero state's run of frames after X went down.
struct Span {
    std::string state;
    uint32_t cls = 0;            // the hero graph's layer 0 class on its first frame
    float duration = 0;          // and that instance's duration
    std::string clip, dict;      // what the GTA side plays on its first frame
    int frames = 0;
    int stalls = 0;              // frames after the first on which the class's time did not grow (a hit's pause holds it)
    float turn = 0;              // the largest heading change from the frame X went down, degrees
    uint32_t range = 0, target = 0, hit = 0;  // the tags on its first frame
    float last = 0;
};

struct Shots {
    std::vector<Span> spans;  // from the frame X went down (the press reaches its state three frames later)
    bool threw = false;
    std::string what;
    int pedHits = 0;
    // The state the press started: the first melee state after X went down.
    const Span* first() const {
        for (const Span& s : spans)
            if (s.state == "melee_air" || s.state == "swing_kick") return &s;
        return nullptr;
    }
    const Span* find(const std::string& state, uint32_t cls) const {
        for (const Span& s : spans)
            if (s.state == state && s.cls == cls) return &s;
        return nullptr;
    }
    std::string sequence() const {
        std::string s;
        char b[96];
        for (const Span& p : spans) {
            std::snprintf(b, sizeof b, "%s%s %08x %d", s.empty() ? "" : ", ", p.state.c_str(), p.cls, p.frames);
            s += b;
        }
        return s;
    }
};

Shots Play(const char* const* argv, const Shot& s) {
    Shots r;
    PedWorld world;
    if (s.pedZ >= 0) world.ped[7].m = PedAt(0, s.pedZ);
    if (s.ceiling > 0) world.walls.push_back({{-200, s.ceiling, -200}, {200, s.ceiling + 1, 200}});
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    g_oneHit = true;
    Seed seed{{0, kPedOrigin, 0}, {}, s.forward, kCamera, 0.0f, 0.0f};
    seed.ground = true;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    const int aFrom = 60, aFrames = 7, xFrom = aFrom + aFrames + 18;  // A 0.12 s, X 0.3 s later
    float heading0 = 0;
    for (int f = 0; f < 300; ++f) {
        Pad pad;
        if (f >= aFrom && f < aFrom + aFrames) pad.buttons = Pad::A;
        if (f >= xFrom && f < xFrom + s.xFrames) pad.buttons = Pad::X;
        Output out{};
        try {
            out = traversal->step(kDt, kDt, pad, observed, world);
            enemies.frame(world, 0.0, kDt, out.enemy);
        } catch (const std::exception& e) {
            r.threw = true;
            r.what = e.what();
            break;
        }
        observed = {out.pos, out.vel};
        const float heading = std::atan2(out.forward.x, out.forward.z) * 57.29578f;
        if (f < xFrom) {
            heading0 = heading;
            continue;
        }
        const msm2::animgraph::Graph& g = anim.hero();
        const msm2::animgraph::Instance* in = g.Current(0);
        const uint32_t cls = in ? in->cls->hash() : 0;
        if (r.spans.empty() || r.spans.back().state != out.state || r.spans.back().cls != cls) {
            Span p;
            const ClipPlay c = anim.current();
            p.state = out.state, p.cls = cls, p.duration = in ? in->duration : 0.0f, p.clip = c.clips[0], p.dict = c.dict;
            p.range = g.Tag(kRange), p.target = g.Tag(kMeleeTarget), p.hit = g.Tag(kHitDirection);
            r.spans.push_back(p);
        } else if (in && !(in->Time() > r.spans.back().last)) {
            ++r.spans.back().stalls;
        }
        Span& p = r.spans.back();
        ++p.frames;
        p.last = in ? in->Time() : 0.0f;
        float d = std::fabs(heading - heading0);
        if (d > 180.0f) d = 360.0f - d;
        p.turn = std::fmax(p.turn, d);
    }
    if (s.pedZ >= 0) r.pedHits = world.ped[7].hits;
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: airmelee_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    const auto show = [](const std::string& what, const Shots& r) { std::printf("      %s: %s%s\n", what.c_str(), r.sequence().c_str(), r.threw ? (" THREW " + r.what).c_str() : ""); };
    // 1. Nobody in reach: the air combo, for three facings against the camera (which looks along +z).
    const std::pair<const char*, Vec3> facings[] = {{"along the camera", {0, 0, 1}}, {"across it", {1, 0, 0}}, {"against it", {0, 0, -1}}};
    for (const auto& [name, forward] : facings) {
        Shot s;
        s.forward = forward;
        const Shots r = Play(argv, s);
        const std::string n = std::string("X tapped in the air, nobody near, the hero facing ") + name;
        show(n, r);
        Check(!r.threw, n + ": no exception");
        const Span* air = r.find("melee_air", kComboAir1);
        Check(air && air == r.first(), n + ": the press is ComboAir1 (HeroStateMeleeAir, class Combo_Air_1)");
        if (!air) continue;
        Check(air->frames > 40 && air->stalls == 0, n + ": the combo's clip advances on each of its " + std::to_string(air->frames) + " frames");
        Check(air->clip == "combo_air_1" && !air->dict.empty(), n + ": the GTA side plays the class's baked clip (" + air->dict + " " + air->clip + ")");
        Check(air->turn < 0.01f, n + ": the heading stays the one X went down with (largest change " + std::to_string(air->turn) + " deg)");
        Check(air->target == kMissing && air->hit == 0, n + ": kMeleeTarget Missing, no kHitDirection");
        Check(r.spans.back().state == "jump_land_idle" || r.spans.back().state == "idle", n + ": the fall under the combo lands (" + r.spans.back().state + ")");
    }
    {  // The same with a ped 6 m ahead: beyond the air-to-ground reach.
        Shot s;
        s.pedZ = 6;
        const Shots r = Play(argv, s);
        show("X tapped in the air, a ped 6 m ahead", r);
        Check(!r.threw && r.first() && r.find("melee_air", kComboAir1) == r.first() && r.pedHits == 0, "a ped 6 m ahead: still ComboAir1, the ped is not hit");
    }
    // 2. A ped in reach: the air-to-ground attack, its tags with the target.
    for (const float z : {1.6f, 4.0f}) {
        Shot s;
        s.pedZ = z;
        const Shots r = Play(argv, s);
        char n[64];
        std::snprintf(n, sizeof n, "X tapped in the air, a ped %.1f m ahead", z);
        show(n, r);
        Check(!r.threw, std::string(n) + ": no exception");
        const Span* a = r.find("swing_kick", kAirToGround);
        Check(a && a == r.first(), std::string(n) + ": the press is AirToGround (HeroStateMeleeTweakSync, class Air_To_Ground_Attack)");
        if (!a) continue;
        Check(a->stalls < 12 && a->last > 1.2f && a->clip == "air_to_ground_attack",
              std::string(n) + ": its clip plays to its end (held " + std::to_string(a->stalls) + " frames at the hit) and the GTA side plays it");
        Check(a->target == kPresent && a->hit == kFront, std::string(n) + ": kMeleeTarget Present and kHitDirection Front (the target reaches the attack tags)");
        Check(a->range == (z < 2.5f ? kRangeShort : kRangeLong), std::string(n) + ": kRange " + (z < 2.5f ? "Short" : "Long") + " (the move's 2.5 m bounds)");
        Check(a->turn < 1.0f, std::string(n) + ": the heading stays on the ped (largest change " + std::to_string(a->turn) + " deg)");
        Check(r.pedHits == 1 && r.spans.back().state == "idle", std::string(n) + ": the ped is hit once and the hero ends in the ground idle");
    }
    // 3. X held under a swing point: the swing kick.
    const struct {
        float pedZ;
        const char* name;
        uint32_t target, range;
        float duration;
        int hits;
    } kicks[] = {{-1, "nobody near", kMissing, kRangeLong, 2.0f, 0}, {6, "a ped 6 m ahead", kPresent, kRangeLong, 2.0f, 1}, {3, "a ped 3 m ahead", kPresent, kRangeShort, 62.0f / 30.0f, 1}};
    for (const auto& k : kicks) {
        Shot s;
        s.pedZ = k.pedZ, s.xFrames = 40, s.ceiling = 30;
        const Shots r = Play(argv, s);
        const std::string n = std::string("X held in the air under a swing point, ") + k.name;
        show(n, r);
        Check(!r.threw, n + ": no exception" + (r.threw ? " (" + r.what + ")" : ""));
        const Span* kick = r.find("swing_kick", kSwingKickClass);
        Check(kick != nullptr, n + ": the hold takes the swing kick (class SwingKick)");
        if (!kick) continue;
        Check(r.first() && r.first()->cls == (k.pedZ == 3 ? kAirToGround : kComboAir1), n + ": after the press's " + (k.pedZ == 3 ? "air-to-ground attack" : "air combo"));
        Check(kick->target == k.target, n + ": kMeleeTarget " + (k.target == kPresent ? "Present" : "Missing"));
        Check(kick->range == k.range && std::fabs(kick->duration - k.duration) < 1e-4f,
              n + ": kRange " + (k.range == kRangeShort ? "Short, the close clip (2.0667 s)" : "Long, the far clip (2.0 s)") + ": " + std::to_string(kick->duration) + " s");
        Check(kick->stalls < 12 && kick->last > 1.4f, n + ": the kick's clip plays on (held " + std::to_string(kick->stalls) + " frames, reached " + std::to_string(kick->last) + " s)");
        Check(r.pedHits == k.hits, n + ": the ped is hit " + std::to_string(k.hits) + " time(s): " + std::to_string(r.pedHits));
    }
    std::printf("airmelee_host: %s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
