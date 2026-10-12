// The Y web strike through the whole traversal (msm2host::makePorted, as the plugin runs it) without a game: the hero standing on a flat floor facing +z, peds on
// the floor (a fake World: its peds, their neck bone, a weapon), the real HostEnemies as the guests, the hero's real graph and the install. Y is tapped or held as
// gta/harness/combat_check.py does live; the ranged pick is MSM2's pipeline (HostRangedTarget), the line fire HostWebStrike.
//   webstrike_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
// What MSM2 does (the takes dev/whip-1 .. whip-5 and dev/yank-1 .. yank-3, held Y on an enemy on the ground at 0.1 .. 6 m): the line fire's Local has flags0 0x10 and
// flags1 0x46 at its entry (hook ww_kind 0x128cde0, +0x1e4 / +0x1e5): the target is the web strike pick's (type 1), not the traversal strike's (type 2: an aware
// enemy has none, 0x10dce10). Its mode goes 1 once Y is held 0.26667 s, the processor then plays WebYank_Intro_2H (0x47a89bf8), whose StartWebLineEvent is the
// second line: kLeftHand, OverrideLocation WebLineLocationLocator igLoc_neck (ParticipantType's default kGuest1 = the manager's entity, the target), and the yank
// (TM +0x268) is taken when that clip ends: 50 frames of line fire in the takes.
// Checked here:
//  - Y held at an unarmed ped 5 m ahead: idle -> web_line_fire -> synced_throw (the kick throw), no exception; the line fire's frames (printed with the takes'); two
//    lines exist before the yank, the first from the right hand to the ped (its bounds centre), the second from the left hand to the ped's neck bone.
//  - the same at an armed ped: web_line_fire -> web_whip.
//  - Y tapped at the ped: web_line_fire and back to a ground state, the ped hit once by the line, no exception.
//  - no target (the ped behind the hero, and no ped at all), Y tapped and held: TM +0x260 is called with flags 1 (0x110c8a0 returns before a request when the pick
//    has no target and flags bit 0 is set), so no line fire starts and nothing is drawn.
//  - the target gone during the line fire (the ped leaves the world's list while Y is held): the line fire ends through its window, no exception.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "enemy.h"
#include "msm2/assets.h"
#include "msm2/webline.h"
#include "mxcsr.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "traversal.h"
#include "webropes.h"

using namespace msm2host;

namespace {

int g_fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fails += !ok;
}

constexpr float kDt = 1.0f / 60.0f;
const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 1.7f, -4, 1}}};
constexpr float kNeckHeight = 1.5f;

// The floor y = 0 with peds standing on it.
struct PedWorld final : World {
    struct Ped {
        Mat4 m{};
        bool listed = true;  // in peds() / enemies()
        bool taken = false, released = false;
        bool dead = false;
        bool aware = true;  // WorldPed::aware (the traversal strike's pick, type 2, takes only an unaware ped: 0x10dce10)
        uint32_t weapon = 0;
        int hits = 0, weaponTakes = 0;
        std::vector<std::string> clips;
    };
    std::map<int, Ped> ped;
    bool oneHit = false;  // a hit kills (the plugin's one-hit rule, GtaWorld::hitPed)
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
    void peds(Vec3, float, std::vector<WorldPed>& out) override {
        out.clear();
        for (const auto& [id, p] : ped) {
            if (!p.listed) continue;
            WorldPed w;
            w.entity = id;
            w.m = p.m;
            w.visible = true;
            w.groundTime = 2.0f;
            w.dead = w.ragdoll = p.dead;  // GTA's dead ped lies in its ragdoll
            w.aware = p.aware;
            w.health = p.dead ? 0.0f : 150.0f;
            out.push_back(w);
        }
    }
    void enemies(Vec3, float, std::vector<WorldEnemy>& out) override {
        out.clear();
        for (const auto& [id, p] : ped)
            if (p.listed && !p.dead) out.push_back({id, {p.m.r[3].x, p.m.r[3].y, p.m.r[3].z}, false, false});
    }
    void hitPed(const PedHit& h) override {
        Ped& p = ped.at(h.entity);
        ++p.hits;
        if (oneHit) p.dead = true;
    }
    void webImpact(int, const Vec3&) override {}
    void webbed(int, const Vec3&, float) override {}
    void takePed(int p) override { ped.at(p).taken = true; }
    Mat4 pedMatrix(int p) override { return ped.at(p).m; }
    bool pedBone(int p, uint32_t locator, Vec3* pos) override {
        if (locator != msm2::assets::NameHash("igLoc_neck")) return false;
        const Mat4& m = ped.at(p).m;
        *pos = {m.r[3].x, m.r[3].y + kNeckHeight, m.r[3].z};
        return true;
    }
    void placePed(int p, const Mat4& m) override { ped.at(p).m = m; }
    Ped loader;  // HostEnemies loads its clips through ped 0's sink
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(p ? ped.at(p) : loader); }
    bool pedDead(int p) override { return ped.at(p).dead; }
    void releasePed(int p, bool, const Vec3&) override { ped.at(p).released = true; }
    void pedBotState(int, bool, uint32_t) override {}
    void pedFight(int) override {}
    uint32_t pedWeapon(int p) override {
        const auto it = ped.find(p);
        return it == ped.end() ? 0 : it->second.weapon;
    }
    WeaponTaken takeWeapon(int p) override {
        Ped& d = ped.at(p);
        if (!d.weapon) return {};
        ++d.weaponTakes;
        d.weapon = 0;
        WeaponTaken w;
        w.taken = true, w.handle = 77, w.hand = {d.m.r[3].x + 0.3f, 1.0f, d.m.r[3].z};
        return w;
    }
    void gather(Vec3, float, std::vector<Volume>& out) override { out.clear(); }
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override { return sweep(a, b, 0.0f, hit); }
    bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
        const float da = a.y - r, db = b.y - r;
        if (!(da >= 0.0f) || !(db <= 0.0f) || da == db) return false;
        const float t = da / (da - db);
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * t, 0.0f, a.z + (b.z - a.z) * t};
        hit.normal = {0, 1, 0};
        hit.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        return true;
    }
    bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
        const Vec3 low = a.y < b.y ? a : b;
        const float gap = low.y - r;
        if (gap < -1e-5f || (gap > 0.0f ? !(move.y < -gap) : !(move.y < 0.0f))) return false;
        const float s = gap > 0.0f ? gap / -move.y : 0.0f;
        hit = {};
        hit.pos = {low.x + move.x * s, 0.0f, low.z + move.z * s};
        hit.normal = {0, 1, 0};
        hit.dist = s * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
        return true;
    }
    void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
        out.clear();
        if (!(c.y < r)) return;
        RayHit h{};
        h.pos = {c.x, 0.0f, c.z};
        h.normal = {0, 1, 0};
        h.dist = std::fmax(c.y, 0.0f);
        out.push_back(h);
    }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
};

// A ped at (x, 0, z) facing the hero at the origin.
Mat4 PedAt(float x, float z) {
    Mat4 m{};
    m.r[0] = {-1, 0, 0, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {0, 0, -1, 0}, m.r[3] = {x, 0, z, 1};
    return m;
}

struct Result {
    bool threw = false;
    std::string what;
    std::vector<std::pair<std::string, int>> states;  // each state and the frames spent in it, in order
    struct Line {
        int slot;  // the hand: 0 left, 1 right
        uint32_t entity, joint;
        Vec3 far;
    };
    int maxLines = 0;         // ropes held at once during the line fire
    std::vector<Line> lines;  // the ropes held in the line fire's last frame
    int pedHits = 0;
    bool taken = false;
    int weaponTakes = 0;
    std::string sequence() const {
        std::string s;
        for (const auto& [n, f] : states) s += (s.empty() ? "" : ", ") + n + " " + std::to_string(f);
        return s;
    }
    int frames(const std::string& state) const {
        for (const auto& [n, f] : states)
            if (n == state) return f;
        return 0;
    }
    bool after(const std::string& a, const std::string& b) const {  // b is entered right after a
        for (size_t i = 0; i + 1 < states.size(); ++i)
            if (states[i].first == a && states[i + 1].first == b) return true;
        return false;
    }
};

struct Script {
    int yFrom = 60, yFrames = 0;  // Y down for yFrames frames from frame yFrom
    int frames = 360;
    int unlistAt = -1;            // the ped leaves the world's list at this frame
    float lx = 0;                 // the move stick while Y is down
};

Result Run(const char* const* argv, PedWorld& world, const Script& sc) {
    Result r;
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    traversal->setGuests(&enemies);
    Seed seed{{0, kPedOrigin, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
    seed.ground = true;
    traversal->enter(seed, world);
    Observed observed{seed.pos, seed.vel};
    std::string last;
    for (int f = 0; f < sc.frames; ++f) {
        Pad pad;
        if (f >= sc.yFrom && f < sc.yFrom + sc.yFrames) pad.buttons = Pad::Y, pad.lx = sc.lx;
        if (f == sc.unlistAt)
            for (auto& [id, p] : world.ped) p.listed = false;
        Output out{};
        try {
            out = traversal->step(kDt, kDt, pad, observed, world);
            enemies.frame(world, 0.0, kDt, out.enemy);
        } catch (const std::exception& e) {
            r.threw = true;
            r.what = e.what();
            std::printf("      frame %d (state %s) threw: %s\n", f, last.c_str(), e.what());
            break;
        }
        observed = {out.pos, out.vel};
        if (last != out.state) {
            last = out.state;
            r.states.emplace_back(last, 0);
        }
        ++r.states.back().second;
        if (out.webs) {  // the host's rope update (Host::webFrame): the hands a little ahead of the hero's chest
            WebRopes::Hand hands[2];
            for (int i = 0; i < 2; ++i) {
                const Vec3 h{out.pos.x + (i ? 0.3f : -0.3f), out.pos.y + 0.4f, out.pos.z + 0.3f};
                hands[i] = {h, h, h, h};
            }
            out.webs->update(hands, kDt);
            if (last == "web_line_fire") {
                r.lines.clear();
                out.webs->forEachLive([&](const msm2::webline::Rope& rope) {
                    if (!(rope.flags & 2)) r.lines.push_back({rope.slot, rope.far_entity, rope.far_joint, rope.far_world});
                });
                r.maxLines = std::max(r.maxLines, int(r.lines.size()));
            }
        }
    }
    for (const auto& [id, p] : world.ped) r.pedHits += p.hits, r.taken |= p.taken, r.weaponTakes += p.weaponTakes;
    return r;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webstrike_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    const auto show = [](const char* what, const Result& r) {
        std::printf("      %s: %s; lines at the line fire's end %zu (most %d), ped hits %d\n", what, r.sequence().c_str(), r.lines.size(), r.maxLines, r.pedHits);
        for (const Result::Line& l : r.lines) std::printf("        hand slot %d entity %x joint %08x far end %.2f %.2f %.2f\n", l.slot, l.entity, l.joint, l.far.x, l.far.y, l.far.z);
    };
    const uint32_t neck = msm2::assets::NameHash("igLoc_neck");
    const auto near = [](const Vec3& a, float x, float y, float z) { return std::fabs(a.x - x) < 0.05f && std::fabs(a.y - y) < 0.05f && std::fabs(a.z - z) < 0.05f; };
    const Script held{60, 96, 420}, tap{60, 6, 300};
    {  // 1. Y held 1.6 s at an unarmed ped 5 m ahead: the yank's kick throw.
        PedWorld w;
        w.ped[7].m = PedAt(0, 5);
        const Result r = Run(argv, w, held);
        show("Y held 1.6 s, unarmed ped 5 m ahead", r);
        Check(!r.threw, "held, unarmed: no exception");
        Check(r.after("idle", "web_line_fire"), "held, unarmed: the ground idle takes the line fire");
        Check(r.after("web_line_fire", "synced_throw"), "held, unarmed: the line fire's yank reaches the kick throw (HeroStateSyncedThrow)");
        Check(std::abs(r.frames("web_line_fire") - 50) <= 1, "held, unarmed: the line fire lasts the takes' 50 frames (+- 1): " + std::to_string(r.frames("web_line_fire")));
        Check(r.lines.size() == 2 && r.maxLines == 2, "held, unarmed: two lines are out when the yank is taken (0x12887c0)");
        const Result::Line* right = nullptr;
        const Result::Line* left = nullptr;
        for (const Result::Line& l : r.lines) (l.slot == 1 ? right : left) = &l;
        Check(right && right->joint == 0 && near(right->far, 0, 0.88f, 5), "held, unarmed: the fire clip's line, right hand, ends at the ped's bounds centre");
        Check(left && left->slot == 0 && left->joint == neck && near(left->far, 0, kNeckHeight, 5),
              "held, unarmed: WebYank_Intro_2H's line, left hand, ends at the ped's neck (WebLineLocationLocator igLoc_neck of kGuest1)");
        Check(right && left && right->entity == left->entity && right->entity != 0, "held, unarmed: both lines are on the target (the manager's entity, 0x1032f00)");
        Check(r.taken, "held, unarmed: the throw takes the ped (the bot host's synced guest)");
    }
    {  // 2. The same at an armed ped: the web whip.
        PedWorld w;
        w.ped[7].m = PedAt(0, 5);
        w.ped[7].weapon = 0x1b06d571;  // WEAPON_PISTOL
        const Result r = Run(argv, w, held);
        show("Y held 1.6 s, armed ped 5 m ahead", r);
        Check(!r.threw, "held, armed: no exception");
        Check(r.after("web_line_fire", "web_whip"), "held, armed: the line fire's yank reaches the web whip (HeroStateWebYankAndThrow)");
        Check(std::abs(r.frames("web_line_fire") - 50) <= 1, "held, armed: the line fire lasts the takes' 50 frames (+- 1): " + std::to_string(r.frames("web_line_fire")));
        Check(r.lines.size() == 2, "held, armed: two lines are out when the yank is taken");
        Check(r.weaponTakes == 1, "held, armed: the weapon leaves the ped's hand once");
    }
    {  // 3. Y tapped at the ped: the web strike pick's ground strike (TM +0x4e8: HeroStateWebRushToMelee, then its follow move).
        PedWorld w;
        w.ped[7].m = PedAt(0, 5);
        const Result r = Run(argv, w, tap);
        show("Y tapped, unarmed ped 5 m ahead", r);
        Check(!r.threw, "tapped: no exception");
        Check(r.after("idle", "web_line_fire"), "tapped: the ground idle takes the line fire");
        Check(r.frames("synced_throw") == 0 && r.frames("web_whip") == 0, "tapped: no yank");
        Check(r.maxLines == 1, "tapped: one line (the fire clip's)");
        Check(r.after("web_line_fire", "web_rush_to_melee") && r.after("web_rush_to_melee", "melee_synced"), "tapped: the line fire, the rush, the melee move");
        Check(!r.states.empty() && r.states.back().first == "idle", "tapped: back in the ground idle");
        Check(r.pedHits >= 1, "tapped: the ped is hit");
    }
    {  // 3b. The same with the plugin's one-hit rule: the line's packet kills the ped where it stands (Ported's hit hook sends it while Y is up).
        PedWorld w;
        w.oneHit = true;
        w.ped[7].m = PedAt(0, 5);
        const Result r = Run(argv, w, tap);
        show("Y tapped, the line's hit kills the ped", r);
        Check(!r.threw, "tapped, one hit: no exception");
        Check(r.frames("web_line_fire") > 0 && r.frames("web_line_fire") < 60, "tapped, one hit: the line fire ends");
        Check(!r.states.empty() && r.states.back().first == "idle", "tapped, one hit: back in the ground idle");
        Check(r.frames("web_rush_to_melee") == 0 && r.pedHits == 1, "tapped, one hit: no strike at the dead ped, it is hit once");
    }
    for (const bool oneHit : {false, true}) {  // 3c. An unaware ped: the traversal strike's pick (type 2) has it, the line fire takes TM +0x4f0.
        PedWorld w;
        w.oneHit = oneHit;
        w.ped[7].m = PedAt(0, 5);
        w.ped[7].aware = false;
        const Result r = Run(argv, w, tap);
        show(oneHit ? "Y tapped, an unaware ped, the line's hit kills it" : "Y tapped, an unaware ped", r);
        Check(!r.threw, std::string("tapped, unaware") + (oneHit ? ", one hit" : "") + ": no exception");
        Check(!r.states.empty() && r.states.back().first == "idle", std::string("tapped, unaware") + (oneHit ? ", one hit" : "") + ": back in the ground idle");
        if (oneHit) Check(r.frames("traversal_strike_flight") == 0 && r.pedHits == 1, "tapped, unaware, one hit: no strike at the dead ped");
        else Check(r.after("web_line_fire", "traversal_strike_flight") && r.after("traversal_strike_flight", "melee_synced"), "tapped, unaware: the line fire, the flight, the melee move");
    }
    // 4. No target: TM +0x260 is called with flags 1 and 0x110c8a0 returns false before a request when the pick has no target and flags bit 0 is set.
    for (const bool hold : {false, true}) {
        const std::string how = hold ? "held" : "tapped";
        {
            PedWorld w;
            w.ped[7].m = PedAt(0, -5);
            const Result r = Run(argv, w, hold ? held : tap);
            show(("Y " + how + ", the ped 5 m behind the hero").c_str(), r);
            Check(!r.threw && r.frames("web_line_fire") == 0 && r.maxLines == 0 && r.pedHits == 0, how + ", the ped behind: no line fire, no line, no exception");
        }
        {
            PedWorld w;
            const Result r = Run(argv, w, hold ? held : tap);
            show(("Y " + how + ", no ped").c_str(), r);
            Check(!r.threw && r.frames("web_line_fire") == 0 && r.maxLines == 0, how + ", no ped: no line fire, no line, no exception");
        }
    }
    {  // 5. The target leaves the world's list 20 frames into the line fire, Y held.
        PedWorld w;
        w.ped[7].m = PedAt(0, 5);
        Script sc = held;
        sc.unlistAt = 83;
        const Result r = Run(argv, w, sc);
        show("Y held, the ped gone 20 frames into the line fire", r);
        Check(!r.threw, "the target gone: no exception");
        Check(r.frames("web_line_fire") > 0 && r.frames("synced_throw") == 0, "the target gone: the line fire ends without a yank");
        Check(!r.states.empty() && r.states.back().first == "idle", "the target gone: back in the ground idle");
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}
