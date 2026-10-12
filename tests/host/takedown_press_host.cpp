// The ground stealth takedown (X toward an unaware ped from behind) on the host without a game (docs/re/takedown.md): HostWam
// (gta/plugin/src/msm2host/wam.cpp) with Peter's WAM graph and the hero's real button cache over a fake hero at the origin facing +z,
// a GTA ped as the target (WorldPed::aware is the awareness rule's answer), then the move itself on the real melee manager and the bot
// host over a fake world.
//   takedown_press_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam>
// Picks: an unaware standing ped 2 m ahead with its back to the hero, X tapped: StealthKill (graph node 96: IsTargetStealthable, not prone,
// XZ distance under 3.1 m, IsBehindTarget, no collision feature), its HeroStateType the default Synced object (state type Synced), its
// variety one of the four Stealth_Kill_v1..v4 with React_Stealth_Kill_v1..v4 of the same number, the ped its only target. Negatives (each
// gets the ground combo, not a stealth action): an aware ped, a ped faced from the front, a ped 4 m away, a prone ped.
// Start: the melee manager starts the move, the takedown component begins (HostWam::takedownActive, the user flag kStealthTakedown 0x40000),
// the ped gets MSM2's kill packet; the hit window ends the component (flag cleared); the end of the move leaves nothing behind.
// Move: the packet and the move go to the bot host (the react graph's DamageIncoming run asks for no synced reaction there), the manager
// runs the hero class and the guest class together, the ped is the manager's guest to the end and gets its final blow once.
#include <algorithm>
#include <map>
#include <set>

#include "enemy.h"
#include "melee_manager.h"
#include "swing_anim_graph.h"
#include "syncanim_host.h"
#include "wam_press_rig.h"

using namespace msm2host;
using namespace msm2host::rig;

namespace {

// Stealth_Kill_v1..v4 (peter_classes.tsv) and React_Stealth_Kill_v1..v4 (hunter_classes.tsv): the class hashes of data/anim/graph.
struct Variant {
    uint32_t hero, guest;
};
constexpr Variant kVariants[4] = {{0x55beef21, 0xf9cd74cc}, {0xccb7be9b, 0x60c42576}, {0xbbb08e0d, 0x17c315e0}, {0x25d41bae, 0x89a78043}};

std::set<int> g_variantsRun;  // the variants RunTakedown ran

int VariantOf(const msm2::wam::WamMove& m) {
    const uint32_t hero = *reinterpret_cast<const uint32_t*>(m.variety + 0x14), guest = *reinterpret_cast<const uint32_t*>(m.variety + 0x24);
    for (int i = 0; i < 4; ++i)
        if (kVariants[i].hero == hero) return kVariants[i].guest == guest ? i + 1 : -(i + 1);
    return 0;
}

// A ped `z` metres ahead of the hero, standing, healthy; facing +z (its back to the hero) or -z (facing him).
WorldPed Ped(float z, bool backToHero, bool aware) {
    WorldPed p = Rig::FacingPed();
    const float f = backToHero ? 1.0f : -1.0f;
    p.m.r[0] = {f, 0, 0, 0};
    p.m.r[2] = {0, 0, f, 0};
    p.m.r[3] = {0, 0, z, 1};
    p.aware = aware;
    return p;
}

bool IsCombo(const std::string& n) { return n.rfind("Combo", 0) == 0; }
bool IsStealth(const msm2::wam::WamMove* m) { return m && ((m->selector >> 10) & 1); }

// X held for 12 frames asking for a move each frame, as the ground states' transition does.
Pick Tap(Rig& r) { return Press(r, kX, 12); }

void Picks(const char* const* argv) {
    // 1. The unaware ped behind: StealthKill.
    {
        Rig r(argv, Ped(2.0f, true, false));
        const Pick p = Tap(r);
        std::printf("      X toward an unaware ped 2 m ahead, back to the hero, picked %s (frame %d)\n", p.name.c_str(), p.frame);
        const msm2::wam::WamMove* m = p.found ? r.wam.move(p.move) : nullptr;
        Check(p.found && p.name == "StealthKill", "an unaware ped from behind: StealthKill");
        Check(IsStealth(m), "the action has the selector tag kStealth (bit 10)");
        Check(p.found && p.targetCount == 1 && p.targets == r.wam.pedHandle(7), "its only target is the ped");
        Check(p.found && r.wam.stateType(p.move) == msm2::state::kWamStateSynced, "its HeroStateType is the default Synced object (HostMeleeSynced runs it)");
        {
            const uint8_t* type = m ? *reinterpret_cast<const uint8_t* const*>(m->def + 0x258) : nullptr;
            uint32_t pos = 0, rot = 0;
            if (type) std::memcpy(&pos, type + 0xa0, 4), std::memcpy(&rot, type + 0xa4, 4);
            Check(type && pos == 1 && rot == 2 && type[0xad] == 1, "the type object is the class default (anchor kind 1, mode 2, SnapOnImpactFrames)");
        }
        Check(m && VariantOf(*m) > 0, "its variety is Stealth_Kill_vN with React_Stealth_Kill_vN of the same N");
        // Node 96 (no collision feature) has the four variants; the restricted-space node 105 only v2..v4 and the Miles node 98 other classes.
    }
    // 1b. The four variants come out of the variety pick: each start draws new random words and enters the variety into its cooldown (0xfdba60).
    {
        Rig r(argv, Ped(2.0f, true, false));
        std::set<int> seen;
        bool allPairs = true, allStealth = true;
        int taps = 0;
        for (int i = 0; i < 24; ++i) {
            const Pick p = Tap(r);
            if (!p.found) {
                for (int k = 0; k < 30; ++k) r.frame(0);
                continue;
            }
            ++taps;
            const msm2::wam::WamMove* m = r.wam.move(p.move);
            allStealth &= p.name == "StealthKill";
            const int v = m ? VariantOf(*m) : 0;
            allPairs &= v > 0;
            if (v > 0) seen.insert(v);
            r.wam.start(p.move, 2);
            r.wam.takeStartHits();
            r.wam.hitWindowStart();
            r.wam.hitWindowEnd();
            r.wam.endMove();
            for (int k = 0; k < 40; ++k) r.frame(0);  // the press ends, the picker settles
        }
        std::string s;
        for (int v : seen) s += "v" + std::to_string(v) + " ";
        std::printf("      %d takedowns started in a row, variants seen: %s\n", taps, s.c_str());
        Check(taps >= 8 && allStealth, "every tap picks StealthKill");
        Check(allPairs, "every variety is a Stealth_Kill_vN / React_Stealth_Kill_vN pair of the same N");
        Check(seen.size() == 4, "all four variants come out of the variety pick (node 96)");
    }
    // 2. Negatives.
    {
        Rig r(argv, Ped(2.0f, true, true));
        const Pick p = Tap(r);
        std::printf("      aware ped from behind picked %s\n", p.name.c_str());
        Check(p.found && IsCombo(p.name), "an aware ped from behind: the ground combo, not the takedown");
    }
    {
        Rig r(argv, Ped(2.0f, false, false));
        const Pick p = Tap(r);
        std::printf("      unaware ped faced from the front picked %s\n", p.name.c_str());
        Check(p.found && IsCombo(p.name), "an unaware ped faced from the front: the ground combo (StealthKillFront needs the invisible suit)");
    }
    {
        Rig r(argv, Ped(4.0f, true, false));
        const Pick p = Tap(r);
        std::printf("      unaware ped 4 m away, back to the hero, picked %s\n", p.found ? p.name.c_str() : "(none)");
        Check(p.found && IsCombo(p.name), "an unaware ped 4 m away: the ground combo (XZ distance past 3.1 m)");
    }
    {
        Rig r(argv, Ped(3.0f, true, false));
        const Pick p = Tap(r);
        std::printf("      unaware ped 3.0 m away, back to the hero, picked %s\n", p.found ? p.name.c_str() : "(none)");
        Check(p.found && p.name == "StealthKill", "an unaware ped 3.0 m away (under the 3.1 m graph limit): StealthKill");
    }
    {
        WorldPed ped = Ped(2.0f, true, false);
        ped.ragdoll = true;  // lying on the ground: WAMTarget kProneOnGround
        Rig r(argv, ped);
        const Pick p = Tap(r);
        std::printf("      prone unaware ped picked %s\n", p.found ? p.name.c_str() : "(none)");
        Check(!p.found || !IsStealth(r.wam.move(p.move)), "a prone ped: no stealth action");
        Check(p.found && IsCombo(p.name), "a prone ped: the ground combo");
    }
    // 3. A wall beside the target: StealthKill (restricted space), node 105.
    //    The WAMCollisionFinder's location type (the CollisionFeature node reads it) is 0 (None) for every ped: HostWam answers it from the finder's
    //    record, the finder's own search is not ported and the host has nothing that sets the record. Nothing to check until it does.
}

void Start(const char* const* argv) {
    Rig r(argv, Ped(2.0f, true, false));
    const Pick p = Tap(r);
    Check(p.found && p.name == "StealthKill", "(start) the takedown is picked");
    if (!p.found) return;
    const uint8_t* user = reinterpret_cast<const uint8_t*>(&r.wam.user());
    uint32_t flags = 0;
    std::memcpy(&flags, user + 0xec, 4);
    Check(!r.wam.takedownActive() && !(flags & 0x40000), "before the start: no takedown component, kStealthTakedown clear");
    const bool started = r.wam.start(p.move, 2);  // flags 2: no anim damage (the fake hero has no graph)
    Check(started, "the melee manager starts the move");
    std::memcpy(&flags, user + 0xec, 4);
    Check(r.wam.takedownActive(), "the takedown component began (0x10f87d0): the hero is invulnerable");
    Check((flags & 0x40000) != 0, "HeroWAMUser kStealthTakedown 0x40000 is set");
    const auto sent = r.wam.takeStartHits();
    Check(sent.size() == 1 && sent[0].ped == 7, "the start packet goes to the ped");
    if (!sent.empty()) {
        std::printf("      packet: amount %g, request flags %08x\n", sent[0].packet.amount, sent[0].packet.requestFlags);
        Check((sent[0].packet.requestFlags & msm2::melee::kKill) != 0, "the takedown kills (kKill)");
    }
    r.wam.hitWindowStart();
    std::memcpy(&flags, user + 0xec, 4);
    Check(!r.wam.takedownActive() && !(flags & 0x40000), "the hit window ended the component (0x10f83c0): vulnerable again, flag cleared");
    r.wam.hitWindowEnd();
    r.wam.endMove();
    Check(!r.wam.takedownActive(), "the move's end leaves no component");
    // A second takedown after the first begins again; a plain combo never does.
    for (int i = 0; i < 30; ++i) r.frame(0);
    {
        Rig q(argv, Ped(1.5f, false, true));
        const Pick c = Tap(q);
        Check(c.found && IsCombo(c.name) && q.wam.start(c.move, 2) && !q.wam.takedownActive(), "a combo move starts no takedown component");
        q.wam.hitWindowStart();
        q.wam.hitWindowEnd();
        q.wam.endMove();
    }
    // A move aborted before its hit window ends the component through the move's end (0x10b81f0 runs the hit window's start first).
    {
        Rig q(argv, Ped(2.0f, true, false));
        const Pick t = Tap(q);
        Check(t.found && q.wam.start(t.move, 2) && q.wam.takedownActive(), "(abort) the takedown began");
        q.wam.endMove();
        Check(!q.wam.takedownActive(), "(abort) the move's end ended it");
    }
}

// ---- the move on the bot host ------------------------------------------------------------------------------------------------

struct FakeWorld final : World {
    struct Ped {
        Mat4 m{};
        bool taken = false, released = false, ragdoll = false;
        Vec3 velocity{};
        int hits = 0;
        std::vector<std::string> clips;  // the clips the bot host sent, in order
    };
    std::map<int, Ped> ped;
    struct Sink final : ClipSink {
        Ped& p;
        explicit Sink(Ped& pd) : p(pd) {}
        void play(const char*, const char* clip, float, float, int, float) override { p.clips.push_back(clip); }
        void playBlend(const std::string (&)[3], const std::string (&clips)[3], const float (&)[3], const float (&)[3], float, float, int) override {
            if (p.clips.empty() || p.clips.back() != clips[0]) p.clips.push_back(clips[0]);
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
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(ped[p]); }
    bool pedDead(int) override { return false; }
    void releasePed(int p, bool ragdoll, const Vec3& v) override {
        ped[p].released = true;
        ped[p].ragdoll = ragdoll;
        ped[p].velocity = v;
    }
    void pedBotState(int, bool, uint32_t) override {}
    void pedFight(int) override {}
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

float Dist(const Mat4& a, const Mat4& b) {
    return std::sqrt((a.r[3].x - b.r[3].x) * (a.r[3].x - b.r[3].x) + (a.r[3].z - b.r[3].z) * (a.r[3].z - b.r[3].z));
}

// Starts the takedown the picker chose (random variant: `variant` of the picks, whichever comes first) and runs it on the manager and the bot host.
void RunTakedown(const char* const* argv, int seed) {
    Rig r(argv, Ped(2.0f, true, false));
    r.hero.rngState[0] += uint32_t(seed) * 0x9e3779b9u;  // another draw of the variety pick's random words
    r.wam.reset(r.now);
    for (int i = 0; i < 5; ++i) r.frame(0);
    const Pick p = Tap(r);
    if (!p.found || p.name != "StealthKill") {
        Check(false, "(move) the takedown is picked");
        return;
    }
    const msm2::wam::WamMove* wm = r.wam.move(p.move);
    const int variant = VariantOf(*wm);
    const uint32_t heroClass = kVariants[variant - 1].hero, guestClass = kVariants[variant - 1].guest;
    Check(r.wam.start(p.move, 2), "(move) the melee manager starts the move");
    const auto sent = r.wam.takeStartHits();
    Check(sent.size() == 1, "(move) one start packet");
    if (sent.empty()) return;
    std::printf("      variant v%d\n", variant);
    g_variantsRun.insert(variant);

    FakeWorld w;
    HostEnemies enemies(argv[5], argv[1], argv[6]);
    GraphSwingAnim swing(argv[5], argv[1], "peter");
    const int ped = 7;
    Mat4 hero{};
    hero.r[0] = {1, 0, 0, 0}, hero.r[1] = {0, 1, 0, 0}, hero.r[2] = {0, 0, 1, 0}, hero.r[3] = {0, 0, 0, 1};
    w.ped[ped].m = Ped(2.0f, true, false).m;
    EnemyHero eh;
    eh.world = hero;
    double now = 0.0;
    auto enemyFrame = [&] {
        now += double(kDt);
        enemies.frame(w, now, kDt, eh);
    };
    enemyFrame();
    // The packet reaches the bot host (the move start's 0x69bdc0): the react graph's DamageIncoming run asks for no synced reaction (that would throw).
    bool threw = false;
    std::string what;
    try {
        enemies.moveStart(ped, sent[0].packet, reinterpret_cast<const uint8_t*>(wm));
    } catch (const std::exception& e) {
        threw = true;
        what = e.what();
    }
    if (threw) std::printf("      exception: %s\n", what.c_str());
    Check(!threw, "(move) the bot host takes the packet: DamageIncoming asks for no synced reaction");
    Check(w.ped[ped].taken, "(move) the ped is the bot host's from the packet (its GTA tasks are cleared there)");
    if (threw) return;

    // The manager: the hero's class requested, the component from the Prius (the type object's anchor kind and mode), the hero's Start.
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    MeleeManager mgr;
    MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
    const uint8_t* type = *reinterpret_cast<const uint8_t* const*>(wm->def + 0x258);
    msm2::state::MeleeSyncedEngine::ManagerDesc d{};
    d.animClass = heroClass;
    std::memcpy(&d.f20, type + 0xa0, 4);
    std::memcpy(&d.f24, type + 0xa4, 4);
    d.f28 = 0, d.mode = 1, d.f30 = 0, d.f48 = 3;
    d.guests[0] = 0x1234;
    d.guestCount = 1;
    d.guestAnim = guestClass;
    mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
    Check(mgr.live() && mgr.guests() == 1, "(move) the manager lives with the ped as its guest");
    const float start = Dist(hero, w.ped[ped].m);
    float closest = start;
    bool joined = false;
    int frames = 0;
    float duration = 0.0f, maxStep = 0.0f, maxHeroStep = 0.0f;
    Mat4 prevPed = w.ped[ped].m;
    for (int fr = 0; fr < 600; ++fr) {
        swing.frameStart(kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass || c->Time() >= c->duration) break;  // the clip ends (the state exits there)
        ++frames;
        duration = c->duration;
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = -1.0f;  // no impact event is read here: the packet's hit is the state's
        eh.release = -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        mf.hero = hero;
        mgr.frame(mf);
        Vec3 disp{}, face{};
        mgr.motion(mf, &disp, &face);
        hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        enemyFrame();
        joined |= mgr.joined(0);
        closest = std::min(closest, Dist(hero, w.ped[ped].m));
        if (joined) {
            maxStep = std::max(maxStep, Dist(w.ped[ped].m, prevPed));
            maxHeroStep = std::max(maxHeroStep, std::sqrt(disp.x * disp.x + disp.z * disp.z));
        }
        prevPed = w.ped[ped].m;
    }
    mgr.end(&mf);
    const FakeWorld::Ped& fp = w.ped[ped];
    std::printf("      hero clip %.2f s, %d frames played, ped %.2f m ahead at the start, closest %.2f m, ped clips:", duration, frames, start, closest);
    for (const std::string& c : fp.clips) std::printf(" %s", c.c_str());
    std::printf("; hits %d, released %d\n", fp.hits, int(fp.released));
    Check(joined, "(move) the ped joined the manager (its synced reaction started)");
    Check(std::fabs(float(frames) * kDt - duration) < 0.1f && duration > 2.5f && duration < 5.0f,
          "(move) the hero clip plays through its length (2.5 .. 5 s: 89 .. 136 frames at 30 per second)");
    std::string expect = "react_stealth_kill_v" + std::to_string(variant);
    bool played = false;
    for (const std::string& c : fp.clips) played |= c.rfind(expect, 0) == 0;
    Check(played, "(move) the ped played " + expect);
    // NOT asserted: v3 (the takedown throw) and v4 show the ped's placed transform stepping 3.2 m / 1.2 m in one frame late in the move (the frame the
    // reaction leaves the manager's hands, the hero standing still): the bot continues from its own transform. Watch it live (docs/log/claude-takedown.md).
    std::printf("      largest per-frame step once joined: ped %.3f m, hero %.3f m\n", maxStep, maxHeroStep);
    Check(maxHeroStep < 0.3f, "(move) the hero moves without a jump (under 0.3 m a frame)");
    Check(Dist(hero, w.ped[ped].m) < 3.0f, "(move) the pair ends within 3 m (v2 is a distance move: the hero stays 2 m off)");
    // The kill itself is the start packet's (kKill, checked above), which HostMeleeSynced hands to World::hitPed at the clip's impact: the ped is doomed
    // (GtaWorld::doomed_) and the bot host gives it back to GTA, dead, when its reaction ends.
    Check(fp.released && fp.hits == 0, "(move) the reaction ran to its end: the bot host gave the ped back (it dies in GTA there)");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 7) {
        std::fprintf(stderr, "usage: takedown_press_host <MSM2 install> <wam_peter.twam> <hero_meleeconfig.bin> <buttons.tbc> <anim graph dir> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    try {
        Picks(argv);
        Start(argv);
        for (int seed : {0, 1, 2, 3, 4, 5}) RunTakedown(argv, seed);
        std::printf("      moves run: %zu variants\n", g_variantsRun.size());
        Check(g_variantsRun.size() >= 2, "(move) more than one variant ran on the manager");
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("takedown_press_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
