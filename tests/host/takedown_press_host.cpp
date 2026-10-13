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

#include "actor_events.h"
#include "audio_trace.h"
#include "enemy.h"
#include "melee_manager.h"
#include "swing_anim_graph.h"
#include "syncanim_host.h"
#include "fake_ped_world.h"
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
    takeEnemyActorEvents();  // the earlier picks' and moves'
    const bool started = r.wam.start(p.move, 2);  // flags 2: no anim damage (the fake hero has no graph)
    Check(started, "the melee manager starts the move");
    std::memcpy(&flags, user + 0xec, 4);
    Check(r.wam.takedownActive(), "the takedown component began (0x10f87d0): the hero is invulnerable");
    Check((flags & 0x40000) != 0, "HeroWAMUser kStealthTakedown 0x40000 is set");
    {  // The victim-side event of the start (0x10f87d0 -> StealthTakedownStartedVictimSideEvent 0x4d3b426b): the ped's Conduits answer CHR_ENM_StealthTakedownTarget_On
       // (dev/hitfx-6 3456: on the victim's object on the frame the move's state is entered).
        const auto events = takeEnemyActorEvents();
        Check(events.size() == 1 && events[0].ped == 7 && events[0].hash == 0x4d3b426b, "the start sends the ped StealthTakedownStartedVictimSideEvent (" + std::to_string(events.size()) + " event(s))");
    }
    const auto sent = r.wam.takeStartHits();
    Check(sent.size() == 1 && sent[0].ped == 7, "the start packet goes to the ped");
    if (!sent.empty()) {
        std::printf("      packet: amount %g, request flags %08x\n", sent[0].packet.amount, sent[0].packet.requestFlags);
        Check((sent[0].packet.requestFlags & msm2::melee::kKill) != 0, "the takedown kills (kKill)");
    }
    r.wam.hitWindowStart();
    std::memcpy(&flags, user + 0xec, 4);
    Check(!r.wam.takedownActive() && !(flags & 0x40000), "the hit window ended the component (0x10f83c0): vulnerable again, flag cleared");
    {  // 0x10f83c0's victim-side event: StealthTakedownFinishedVictimSideEvent 0xd4a37b61 (CHR_ENM_IsStealthTakedownTarget_Off).
        const auto events = takeEnemyActorEvents();
        Check(events.size() == 1 && events[0].ped == 7 && events[0].hash == 0xd4a37b61, "the hit window sends the ped StealthTakedownFinishedVictimSideEvent (" + std::to_string(events.size()) + " event(s))");
    }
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

struct PairResult {
    bool threw = false, joined = false;
    int frames = 0;
    float duration = 0, start = 0, closest = 0, maxStep = 0, maxHeroStep = 0, endDistance = 0, maxStepTime = 0, releaseTime = 0;
    bool taken = false, released = false;
    int hits = 0;
    std::vector<std::string> clips;
    std::string what;
};

// A hosted move on the real melee manager and the bot host: the move's packet reaches the bot (DamageIncoming: a synced reaction asked for there would
// throw), the hero's class and the guest's run together from a hero at the origin and a ped 2 m ahead, until the hero's clip ends. kind / mode: the type
// object's AnchorPosType / AnchorRotType.
// range: the hero graph's kRange tag (0x7e41973b) as HeroWAMUser's attack tags set it before the move (0xfbb590, port/wamuser/attack.cpp); 0 leaves it unset.
PairResult RunPair(const char* const* argv, uint32_t heroClass, uint32_t guestClass, const msm2::melee::DamagePacket& packet, const uint8_t* move,
                   int32_t kind, int32_t mode, uint32_t range = 0, uint32_t hitDirection = 0, AudioTrace* audio = nullptr) {
    PairResult r;
    FakeWorld w;
    HostEnemies enemies(argv[5], argv[1], argv[6]);
    GraphSwingAnim swing(argv[5], argv[1], "peter");
    if (range != 0) swing.heroGraph().SetTag(0x7e41973b, range);
    if (hitDirection != 0) swing.heroGraph().SetTag(0xd2af81f0, hitDirection);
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
    try {
        enemies.moveStart(ped, packet, move);
    } catch (const std::exception& e) {
        r.threw = true;
        r.what = e.what();
        return r;
    }
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    MeleeManager mgr;
    MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
    msm2::state::MeleeSyncedEngine::ManagerDesc d{};
    d.animClass = heroClass;
    d.f20 = kind, d.f24 = mode, d.f28 = 0, d.mode = 1, d.f30 = 0, d.f48 = 3;
    d.guests[0] = 0x1234;
    d.guestCount = 1;
    d.guestAnim = guestClass;
    mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
    r.start = r.closest = Dist(hero, w.ped[ped].m);
    Mat4 prevPed = w.ped[ped].m;
    for (int fr = 0; fr < 600; ++fr) {
        swing.frameStart(kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass || c->Time() >= c->duration) break;  // the clip ends (the state exits there)
        ++r.frames;
        r.duration = c->duration;
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = -1.0f;  // no impact event is read here: the packet's hit is the state's
        const auto rel = swing.heroGraph().FirstEvent(*c, 0xf31c709e);  // SyncedAnimReleaseEvent, as HostMeleeSynced gives it
        eh.release = rel ? rel->time : -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        mf.hero = hero;
        mgr.frame(mf);
        Vec3 disp{}, face{};
        mgr.motion(mf, &disp, &face);
        hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        enemyFrame();
        if (audio) audio->frame(fr, &swing.events());
        r.joined |= mgr.joined(0);
        r.closest = std::min(r.closest, Dist(hero, w.ped[ped].m));
        if (r.joined) {
            if (Dist(w.ped[ped].m, prevPed) > r.maxStep) r.maxStepTime = c->Time(), r.releaseTime = eh.release;
            r.maxStep = std::max(r.maxStep, Dist(w.ped[ped].m, prevPed));
            r.maxHeroStep = std::max(r.maxHeroStep, std::sqrt(disp.x * disp.x + disp.z * disp.z));
        }
        prevPed = w.ped[ped].m;
    }
    mgr.end(&mf);
    const FakeWorld::Ped& fp = w.ped[ped];
    r.endDistance = Dist(hero, fp.m);
    r.taken = fp.taken, r.released = fp.released, r.hits = fp.hits, r.clips = fp.clips;
    return r;
}

void Print(const PairResult& r) {
    std::printf("      hero clip %.2f s, %d frames played, ped %.2f m ahead at the start, closest %.2f m, ends %.2f m apart, ped clips:", r.duration, r.frames,
                r.start, r.closest, r.endDistance);
    for (const std::string& c : r.clips) std::printf(" %s", c.c_str());
    std::printf("; hits %d, released %d\n", r.hits, int(r.released));
}

bool Played(const PairResult& r, const std::string& prefix) {
    for (const std::string& c : r.clips)
        if (c.rfind(prefix, 0) == 0) return true;
    return false;
}

// Starts the takedown the picker chose (the random words of the variety pick differ with `seed`) and runs it.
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
    Check(r.wam.start(p.move, 2), "(move) the melee manager starts the move");
    const auto sent = r.wam.takeStartHits();
    Check(sent.size() == 1, "(move) one start packet");
    if (sent.empty()) return;
    g_variantsRun.insert(variant);
    const uint8_t* type = *reinterpret_cast<const uint8_t* const*>(wm->def + 0x258);
    int32_t kind, mode;
    std::memcpy(&kind, type + 0xa0, 4);
    std::memcpy(&mode, type + 0xa4, 4);
    AudioTrace audio(argv[1]);
    takeEnemyActorEvents();
    const PairResult m = RunPair(argv, kVariants[variant - 1].hero, kVariants[variant - 1].guest, sent[0].packet, reinterpret_cast<const uint8_t*>(wm), kind, mode, 0, 0, &audio);
    std::printf("      variant v%d\n", variant);
    audio.print(("the sounds of Stealth_Kill_v" + std::to_string(variant)).c_str());
    // MSM2's takes (dev/hitfx-2 .. 7, hit_audio_ref.py --clip Stealth): the hero's clip SoundEvents and the victim's reaction clip's, by variant. v2: Play_Hero_Web_YankAir,
    // HERO_NV_ATTACK_SMALL_FINISHER_MASTER and HAP_Melee_Takedown_Web_Yank on the hero, ENM_NV_DEATH_TAKEDOWN_MASTER on the victim. v3: HAP_Melee_Takedown_Throw_LegSqueeze_Throw,
    // HERO_NV_ATTACK_SMALL_FINISHER_MASTER, Play_WPN_Web_Impact_Fire and Play_WPN_Web_FullWrap on the hero, HAP_Melee_Takedown_Enemy_Slam_Ground and ENM_NV_DEATH_TAKEDOWN_MASTER on
    // the victim. v4: HERO_NV_ATTACK_FINISHER_MASTER, HAP_Melee_Takedown_SpinKick_Pre_Kick, Play_Hero_Foley_Swoosh_Medium on the hero. The victim-side events of the move's
    // start (CHR_ENM_StealthTakedownTarget_On) come with HostWam::start, checked in Start().
    {
        struct Want {
            int variant;
            const char* who;
            const char* name;
        };
        static const Want wants[] = {{2, "hero", "Play_Hero_Web_YankAir"}, {2, "hero", "HERO_NV_ATTACK_SMALL_FINISHER_MASTER"}, {2, "ped", "ENM_NV_DEATH_TAKEDOWN_MASTER"},
                                     {3, "hero", "HAP_Melee_Takedown_Throw_LegSqueeze_Throw"}, {3, "hero", "HERO_NV_ATTACK_SMALL_FINISHER_MASTER"},
                                     {3, "hero", "Play_WPN_Web_Impact_Fire"}, {3, "hero", "Play_WPN_Web_FullWrap"}, {3, "ped", "ENM_NV_DEATH_TAKEDOWN_MASTER"},
                                     {4, "hero", "HERO_NV_ATTACK_FINISHER_MASTER"}, {4, "hero", "HAP_Melee_Takedown_SpinKick_Pre_Kick"}};
        for (const Want& w : wants)
            if (w.variant == variant)
                Check(std::strcmp(w.who, "hero") == 0 ? audio.first(w.name) >= 0 : audio.firstOn(w.name, "ped") >= 0,
                      std::string("(move) Stealth_Kill_v") + std::to_string(variant) + ": " + w.name + " is posted on the " + w.who + "'s object (the takes have it)");
    }
    if (m.threw) std::printf("      exception: %s\n", m.what.c_str());
    Check(!m.threw, "(move) the bot host takes the packet: DamageIncoming asks for no synced reaction");
    if (m.threw) return;
    Print(m);
    Check(m.taken, "(move) the ped is the bot host's from the packet (its GTA tasks are cleared there)");
    Check(m.joined, "(move) the ped joined the manager (its synced reaction started)");
    Check(std::fabs(float(m.frames) * kDt - m.duration) < 0.1f && m.duration > 2.5f && m.duration < 5.0f,
          "(move) the hero clip plays through its length (2.5 .. 5 s: 89 .. 136 frames at 30 per second)");
    Check(Played(m, "react_stealth_kill_v" + std::to_string(variant)), "(move) the ped played React_Stealth_Kill_v" + std::to_string(variant));
    std::printf("      largest per-frame step once joined: ped %.3f m at %.3f s of the hero's clip (its release event: %.3f s), hero %.3f m\n", m.maxStep, m.maxStepTime,
                m.releaseTime, m.maxHeroStep);
    Check(m.maxHeroStep < 0.3f, "(move) the hero moves without a jump (under 0.3 m a frame)");
    // The user, 2026-10-13: "the ped just teleports once the takedown is done". At the hero clip's SyncedAnimReleaseEvent the manager lets the guest go; its
    // guest locator jumps there (3.2 m in v3, 1.2 m in v4) and the released guest must not follow it.
    Check(m.maxStep < 0.3f, "(move) the ped moves without a jump, through the release too (under 0.3 m a frame)");
    Check(m.endDistance < 3.0f, "(move) the pair ends within 3 m (v2 is a distance move: the hero stays 2 m off)");
    // The kill itself is the start packet's (kKill, checked above), which HostMeleeSynced hands to World::hitPed at the clip's impact: the ped is doomed
    // (GtaWorld::doomed_) and the bot host gives it back to GTA, dead, when its reaction ends.
    Check(m.released && m.hits == 0, "(move) the reaction ran to its end: the bot host gave the ped back (it dies in GTA there)");
}

// The other actions that author no HeroStateType and the graph can reach (docs/re/takedown.md section 8): their baked hero / guest class pairs run on the
// manager the same way. The move is a bare one (no selector tags, as melee_manager_host's); the real packet needs the tags that reach the node (a target
// tagged AllowBackAttack by DodgeUnder, a parry, a web yank), which this test does not play.
// BackAttack's hero class is one clip node on a clip group keyed by kRange with the entries kRangeLong and kRangeShort and no default entry (the install's
// spiderman_combat animset): without the tag the node resolves no clip and lasts 1/30 s (0x28dc900), in MSM2 as here. MSM2 always has it: the attack tags
// 0xfbb590 set kRange from the target's distance against the action's AnimFilterShortRangeMax / AnimFilterLongRangeMin (both 2.5 m for BackAttack, so never
// kRangeMedium); the host's melee state calls them through HostWam::userAttack. The pair therefore runs with the tag of each range.
// React_Knockback and React_HeavyKnockback are keyed the same way by the hit direction 0xd2af81f0, which the same attack tags set on the hero's graph and the
// manager links onto the guest's with its Join, before the guest's class is requested (BotStateSyncedHitReact's OnEnter 0x888980: Join, the request, Start): under
// Join's participant tag and without a direction the class resolves no clip. Those two pairs run with the tag of a hit from the front.
void OtherActions(const char* const* argv) {
    constexpr uint32_t kRangeShort = 0xbe49abbe, kRangeLong = 0x3b482ae0, kHitFront = 0x85e3862c;
    struct Pair {
        const char* action;
        uint32_t hero, guest;
        const char* guestPrefix;
        uint32_t range;   // the hero graph's kRange tag, 0 unset
        float seconds;    // the hero clip's length in the install, 0 not checked
        uint32_t hitDirection = 0;  // the hero graph's hit direction tag, 0 unset
    };
    const Pair pairs[] = {{"BackAttack (kRangeShort)", 0x80cd410c, 0x1d01e2b2, "react_backattack", kRangeShort, 62.0f / 30.0f},
                          {"BackAttack (kRangeLong)", 0x80cd410c, 0x1d01e2b2, "react_backattack", kRangeLong, 65.0f / 30.0f},
                          {"ParryAttack (Venom)", 0xb8e1b2d4, 0x30812e58, "react_knockback", 0, 0.0f, kHitFront},
                          {"BlockBreaker", 0xde051e4d, 0x87b5fd43, "react_heavyknockback", 0, 0.0f, kHitFront},
                          {"WebYankAttack (Combo_Ground_1)", 0x017bc414, 0xce19693f, "react_combo_ground_1", 0, 0.0f}};
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    for (const Pair& pr : pairs) {
        const PairResult m = RunPair(argv, pr.hero, pr.guest, packet, move, 1, 2, pr.range, pr.hitDirection);
        std::printf("      %s:", pr.action);
        if (m.threw) {
            std::printf(" exception: %s\n", m.what.c_str());
        } else {
            std::printf("\n");
            Print(m);
        }
        Check(!m.threw && m.joined && m.frames > 30 && Played(m, pr.guestPrefix),
              std::string(pr.action) + ": the hero's clip and the guest's run on the manager and the bot host");
        if (pr.seconds != 0.0f)
            Check(std::fabs(m.duration - pr.seconds) < 1e-3f && std::fabs(float(m.frames) * kDt - m.duration) < 0.1f,
                  std::string(pr.action) + ": the hero clip is the range's (63 frames short, 66 long) and plays through");
    }
    const PairResult bare = RunPair(argv, 0x80cd410c, 0x1d01e2b2, packet, move, 1, 2);
    Check(!bare.threw && bare.duration < 0.1f, "BackAttack without kRange: no group entry, no clip, 1/30 s (the tag is the WAM user's to set)");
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
        OtherActions(argv);
        std::printf("      moves run: %zu variants\n", g_variantsRun.size());
        Check(g_variantsRun.size() >= 2, "(move) more than one variant ran on the manager");
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("takedown_press_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
