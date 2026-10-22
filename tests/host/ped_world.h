// The rig of the whole-traversal web tests (webstrike_host, webshooter_host): the hero on a flat floor at the origin facing +z (msm2host::makePorted), the real HostEnemies as
// the guests, a fake World of peds (their neck bone, a weapon, walls that block rays and sweeps, the plugin's one-hit handling as GtaWorld does it), a pad script
// and what a run records.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "audio_trace.h"
#include "enemy.h"
#include "webblanket.h"
#include "msm2/assets.h"
#include "msm2/web_look.h"
#include "msm2/webline.h"
#include "mxcsr.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "threat_host.h"
#include "traversal.h"
#include "webropes.h"
#include "webshooter.h"

namespace msm2host::pedrig {

inline int g_fails = 0;
inline void Check(bool ok, const std::string& what) {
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
        bool ragdolled = false;  // the last releasePed handed it to GTA's ragdoll, with releaseVel
        Vec3 releaseVel{};
        std::map<int, Mat4> placedAt;  // every placePed by the run's frame
        bool dead = false;    // GTA's death (pedDead)
        bool doomed = false;  // hit under the one-hit rule while the host drives it: dead to MSM2 (peds()), GTA's death at the hand-back (GtaWorld::hitPed / releasePed)
        int carryTakes = 0, carryThrows = 0;
        int webImpacts = 0, webbedCalls = 0;  // World::webImpact / webbed (the web shooter's stand-ins for a hit and the webbed state)
        int impactsAtHit = -1, webbedAtHit = -1;  // their counts at the first World::hitPed
        int takenAt = -1, hitAt = -1, movedAt = -1;  // the run's frame (PedWorld::now) of the first takePed, the first hitPed and the last placePed that moved it
        float webbedSeconds = 0;              // the last webbed call's time
        uint32_t botFlags = 0;  // World::pedBotState's WAMTarget state bits (WorldPed::botFlags), cleared by releasePed as GtaWorld's
        bool aware = true;  // WorldPed::aware (the traversal strike's pick, type 2, takes only an unaware ped: 0x10dce10)
        bool fighting = false;  // WorldEnemy::fighting: GTA's combat AI has the ped on the hero (a test sets it)
        uint32_t weapon = 0;
        int hits = 0, weaponTakes = 0;
        std::vector<std::string> clips;
        std::vector<std::string> overlays;  // the clips laid over the body's through a bone mask (the webbed ped's arm partial), by start
        uint32_t filters[3] = {};
    };
    std::map<int, Ped> ped;
    int now = 0;  // the run's frame
    struct Box {
        Vec3 lo, hi;
    };
    std::vector<Box> walls;  // block rays and sweeps (a sweep as its centre line)
    bool struckFight = false;  // a ped the hero's hit struck is in the fight while it is listed, as GtaWorld::enemies has it; off: only Ped::fighting
    bool solidFloor = false;  // a sphere sweep that starts into the floor is stopped at once (GtaWorld's sphere cast answers so); off: only a crossing hits
    struct Sink final : ClipSink {
        Ped& p;
        explicit Sink(Ped& pd) : p(pd) {}
        void play(const char*, const char* clip, float, float, int, float) override { p.clips.push_back(clip); }
        void playBlend(const std::string (&)[3], const std::string (&clips)[3], const float (&)[3], const float (&)[3], float, float, int) override {
            if (p.clips.empty() || p.clips.back() != clips[0]) p.clips.push_back(clips[0]);
            if (p.filters[1] || p.filters[2]) p.overlays.push_back(clips[1] + "@" + std::to_string(p.filters[1]) + "/" + std::to_string(p.filters[2]));
            std::fill(std::begin(p.filters), std::end(p.filters), 0u);
        }
        void setFilters(const uint32_t (&f)[3]) override { std::copy(std::begin(f), std::end(f), p.filters); }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&)[3]) override {}
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };
    void peds(Vec3 center, float radius, std::vector<WorldPed>& out) override {
        out.clear();
        for (const auto& [id, p] : ped) {
            if (!p.listed) continue;
            // As GtaWorld::peds: only the peds within `radius` of the hero (the plugin lists kWebPedListRadius, 64 m, for the WAM and the pick).
            const float dx = p.m.r[3].x - center.x, dy = p.m.r[3].y - center.y, dz = p.m.r[3].z - center.z;
            if (std::sqrt(dx * dx + dy * dy + dz * dz) > radius) continue;
            WorldPed w;
            w.entity = id;
            w.m = p.m;
            // As GtaWorld::peds: visible is a clear line from the hero's chest to the ped's (the walls block it); the ranged pick takes the visible peds only.
            RayHit blocked;
            w.visible = !sweep({center.x, center.y + 1.2f, center.z}, {p.m.r[3].x, p.m.r[3].y + 1.2f, p.m.r[3].z}, 0.0f, blocked);
            w.inAir = p.m.r[3].y > 0.3f;  // a ped the test holds above the floor (a launched enemy)
            w.heightAbove = p.m.r[3].y;
            w.botFlags = p.botFlags;
            w.groundTime = w.inAir ? -1.0f : 2.0f;
            w.dead = p.dead || p.doomed;
            w.ragdoll = p.dead;  // GTA's dead ped lies in its ragdoll
            w.aware = p.aware;
            w.health = p.dead ? 0.0f : 150.0f;
            out.push_back(w);
        }
    }
    void enemies(Vec3 center, float radius, std::vector<WorldEnemy>& out) override {
        out.clear();
        for (const auto& [id, p] : ped) {
            // As GtaWorld::enemies: only the peds within `radius` (Ported's kEnemyRadius, 50 m).
            const float dx = p.m.r[3].x - center.x, dy = p.m.r[3].y - center.y, dz = p.m.r[3].z - center.z;
            if (std::sqrt(dx * dx + dy * dy + dz * dz) > radius) continue;
            if (p.listed && !p.dead) out.push_back({id, {p.m.r[3].x, p.m.r[3].y, p.m.r[3].z}, false, p.fighting || (struckFight && p.hits > 0)});
        }
    }
    void hitPed(const PedHit& h) override {
        Ped& p = ped.at(h.entity);
        if (!p.hits) p.impactsAtHit = p.webImpacts, p.webbedAtHit = p.webbedCalls, p.hitAt = now;
        ++p.hits;
        if (!g_oneHit) return;
        (p.taken && !p.released ? p.doomed : p.dead) = true;
    }
    void webImpact(int p, const Vec3&) override { ++ped.at(p).webImpacts, ped.at(p).aware = true; }  // GtaWorld::webImpact: the ped is struck, so aware (pedAwareOfHero)
    void webbed(int p, const Vec3&, float seconds) override { ++ped.at(p).webbedCalls, ped.at(p).webbedSeconds = seconds; }
    void takePed(int p) override {
        if (ped.at(p).takenAt < 0) ped.at(p).takenAt = now;
        ped.at(p).taken = true, ped.at(p).released = false;
    }
    Mat4 pedMatrix(int p) override { return ped.at(p).m; }
    bool pedBone(int p, uint32_t locator, Vec3* pos) override {
        const Mat4& m = ped.at(p).m;
        // The neck, and the torso a web shell goes on (webblanket.h): the chest, the lower spine and the shoulders, upright.
        const struct {
            const char* name;
            float side, up;
        } bones[] = {{"igLoc_neck", 0.0f, kNeckHeight}, {"igLoc_chest", 0.0f, 1.3f}, {"igLoc_spine_B", 0.0f, 1.0f}, {"igLoc_LF_uparm", -0.2f, 1.45f}, {"igLoc_RT_uparm", 0.2f, 1.45f}};
        for (const auto& b : bones) {
            if (locator != msm2::assets::NameHash(b.name)) continue;
            *pos = {m.r[3].x + b.side * m.r[0].x, m.r[3].y + b.up, m.r[3].z + b.side * m.r[0].z};
            return true;
        }
        return false;
    }
    void placePed(int p, const Mat4& m) override {
        const Mat4& was = ped.at(p).m;
        if (std::fabs(was.r[3].x - m.r[3].x) + std::fabs(was.r[3].y - m.r[3].y) + std::fabs(was.r[3].z - m.r[3].z) > 1e-3f) ped.at(p).movedAt = now;
        ped.at(p).m = m;
        ped.at(p).placedAt[now] = m;
    }
    Ped loader;  // HostEnemies loads its clips through ped 0's sink
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(p ? ped.at(p) : loader); }
    bool pedDead(int p) override { return ped.at(p).dead; }
    void releasePed(int p, bool ragdoll, const Vec3& vel) override {
        Ped& d = ped.at(p);
        d.released = true;
        d.botFlags = 0;
        d.ragdolled = ragdoll, d.releaseVel = vel;
        if (d.doomed) d.dead = true;
    }
    // The web throw's carry (HostWebWhip::requestObject): a ped can be carried.
    Carryable carryable(int p) override {
        const auto it = ped.find(p);
        if (it == ped.end()) return {};
        const Mat4& m = it->second.m;
        if (it->second.dead || it->second.doomed) return {};  // GtaWorld::carryable: a dead or dying ped is not carried
        return {Carryable::Kind::Ped, 0.3f, 0.9f, {m.r[3].x, m.r[3].y, m.r[3].z}};
    }
    void carryTake(int p) override { ++ped.at(p).carryTakes; }
    void carryMove(int p, const Vec3& to, float, float) override { ped.at(p).m.r[3] = {to.x, to.y, to.z, 1}; }
    void carryThrow(int p, const Vec3&) override { ++ped.at(p).carryThrows; }
    void pedBotState(int p, bool, uint32_t flags) override { ped.at(p).botFlags = flags; }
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
        float best = 2.0f;
        Vec3 normal{};
        const float da = a.y - r, db = b.y - r;  // the floor
        if (da >= 0.0f && db <= 0.0f && da != db) best = da / (da - db), normal = {0, 1, 0};
        if (solidFloor && r > 0.0f && da < 0.0f) best = 0.0f, normal = {0, 1, 0};
        for (const Box& w : walls) {
            float t0 = 0.0f, t1 = 1.0f;
            Vec3 n{};
            const float o[3] = {a.x, a.y, a.z}, d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, lo[3] = {w.lo.x, w.lo.y, w.lo.z}, hi[3] = {w.hi.x, w.hi.y, w.hi.z};
            bool miss = false;
            for (int i = 0; i < 3 && !miss; ++i) {
                if (std::fabs(d[i]) < 1e-9f) {
                    miss = o[i] < lo[i] || o[i] > hi[i];
                    continue;
                }
                float ta = (lo[i] - o[i]) / d[i], tb = (hi[i] - o[i]) / d[i];
                float sign = -1.0f;
                if (ta > tb) std::swap(ta, tb), sign = 1.0f;
                if (ta > t0) t0 = ta, n = {i == 0 ? sign : 0.0f, i == 1 ? sign : 0.0f, i == 2 ? sign : 0.0f};
                t1 = std::min(t1, tb);
                miss = t0 > t1;
            }
            if (!miss && t0 > 0.0f && t0 < best) best = t0, normal = n;
        }
        if (best > 1.0f) return false;
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * best, a.y + (b.y - a.y) * best, a.z + (b.z - a.z) * best};
        hit.normal = normal;
        hit.dist = best * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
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
inline Mat4 PedAt(float x, float z) {
    Mat4 m{};
    m.r[0] = {-1, 0, 0, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {0, 0, -1, 0}, m.r[3] = {x, 0, z, 1};
    return m;
}

struct Result {
    bool threw = false;
    std::string what;
    std::vector<std::pair<std::string, int>> states;  // each state and the frames spent in it, in order
    std::vector<float> heroHeight;                    // the hero's origin above the floor after each frame (the ped origin less kPedOrigin)
    struct Line {
        int slot;  // the hand: 0 left, 1 right
        uint32_t entity, joint;
        Vec3 far;
    };
    int shellFirst = -1, shellLast = -1;  // the first and the last frame a web shell is drawn whole (webblanket.h: a sheet drawn uncut)
    int maxLines = 0;         // ropes held at once during the line fire
    std::vector<Line> lines;  // the ropes held in the line fire's last frame
    // Script::look: every live rope of every frame (held or let go) and where the first ped and the hero were after it.
    struct RopeFrame {
        std::string state;
        Vec3 hero{}, ped{};
        struct Rope {
            int slot;
            uint32_t entity, joint;
            bool released;
            Vec3 far, captured;
            bool wasCaptured;
        };
        std::vector<Rope> ropes;
    };
    std::vector<RopeFrame> ropeLog;
    int pedHits = 0;
    // The first frame the ped is dead to MSM2 (GTA's death, or doomed by a hit under the one-hit rule): the hero's state then and the frames spent in it; "" alive to the end.
    std::string deathState;
    int deathFrame = -1;
    bool deadAtEnd = false;
    int carryTakes = 0, carryThrows = 0;
    std::vector<float> shellGrow;  // per frame: the share of the web shell's pieces drawn (webblanket.h), 0 without a shell
    std::vector<std::pair<int, WebShot>> shotLog;  // every entry of the flying list, with its frame
    int shots = 0;            // web shots created (the flying list grew)
    std::vector<int> shotFrames;  // the frames they were created on
    bool taken = false;
    int weaponTakes = 0;
    // The hero graph after each frame's step: every instance of the layers 0 .. 7 (class, layer, weight, phase, rate, flags) and the hero pose's hands (igLoc_RT_webEnd,
    // igLoc_LF_webEnd) and chest (igLoc_chest) in the entity's space.
    struct AnimFrame {
        struct Inst {
            uint32_t cls, handle;
            int layer;
            float weight, phase, rate;
            uint32_t flags;
        };
        std::vector<Inst> inst;
        bool pose = false;
        std::string fireStatus;  // fireAnimStatus(): the plugin's fire_anim= field
        Vec3 handR{}, handL{}, chest{};
        Vec3 pelvisW{}, chestW{}, headW{}, webStartR{};  // the pelvis, chest and head joints and igLoc_RT_webStart in the world (pose times the hero's actor matrix): the body the line must clear
        Body heroBody{}, pedBody{};  // bodyclear.h: the hero's capsules from the pose (world), and the carried person's as the host shows him (pedBody.valid: one is carried)
        Vec3 webEndR{};  // igLoc_RT_webEnd in the world (the pose's locator times the hero's actor matrix): where the air throw holds the person
        Vec3 wristR{}, wristL{};  // the hand joints (RT_wrist / LF_wrist) in the chest joint's frame
        Vec3 wristRBody{}, wristLBody{};  // the same joints in model space relative to the pelvis joint (what a viewer sees: the torso's motion included)
        bool has(uint32_t cls, float* weight = nullptr) const {
            for (const Inst& i : inst)
                if (i.cls == cls && !(i.flags & 0x200000u)) return (weight ? *weight = i.weight : 0.0f), true;
            return false;
        }
        bool hasAny(uint32_t cls) const {
            for (const Inst& i : inst)
                if (i.cls == cls) return true;
            return false;
        }
        float weightOf(uint32_t cls) const {
            float w = 0;
            for (const Inst& i : inst)
                if (i.cls == cls) w += i.weight;
            return w;
        }
    };
    std::vector<AnimFrame> animFrames;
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
    bool oneHit = true;           // the plugin's one-hit rule (g_oneHit; the ctl command `one_hit 0` turns it off)
    int rbFrom = -1, rbFrames = 0;  // RB down too
    int killAt = -1;              // the ped dies of something else at this frame (GTA's death)
    std::vector<int> rbTaps;      // frames at which RB goes down for four frames
    int stickFrom = -1;           // the move stick forward from this frame on
    int jumpAt = -1;              // A down for four frames from this frame (the jump)
    float startHeight = 0;        // the hero starts this far above the floor, falling (0: standing)
    float dt = kDt;               // the step
    AudioTrace* audio = nullptr;  // the sounds the host would post, per frame (audio_trace.h)
    // A gunman's ranged attack on the hero as GtaThreats::frame posts it (ped 7 as the attacker, 6 m ahead): registered at threatAt, listed on screen every frame to
    // threatHit, where its shot lands (Hit and End). dodgeAt: B (the dodge) down for four frames from this frame.
    int threatAt = -1, threatHit = -1, dodgeAt = -1;
    // The web drawer's assets (Host::init): the end cone and the World the ropes' end rays hit. Without them a rope casts no end ray and a line can never meet a body or the
    // floor, as it does in GTA; on, Result::ropeLog holds every live rope of every frame.
    const msm2::WebLook* look = nullptr;
};

inline Result Run(const char* const* argv, PedWorld& world, const Script& sc) {
    Result r;
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    if (sc.look) traversal->webs().assets(*sc.look, world);
    traversal->setGuests(&enemies);
    g_oneHit = sc.oneHit;
    Seed seed{{0, kPedOrigin + sc.startHeight, 0}, {}, {0, 0, 1}, kCamera, 0.0f, 0.0f};
    seed.ground = sc.startHeight <= 0.0f;
    traversal->enter(seed, world);
    if (sc.audio) takeActorEvents(), takeImpactSounds(), takeEnemyClipSounds(), takeEnemyActorEvents();  // the earlier runs' leftovers
    Observed observed{seed.pos, seed.vel};
    std::string last;
    int wasFlying = 0;
    for (int f = 0; f < sc.frames; ++f) {
        world.now = f;
        Pad pad;
        if (f >= sc.yFrom && f < sc.yFrom + sc.yFrames) pad.buttons = Pad::Y, pad.lx = sc.lx;
        if (f >= sc.rbFrom && f < sc.rbFrom + sc.rbFrames) pad.buttons |= Pad::RB;
        for (const int at : sc.rbTaps)
            if (f >= at && f < at + 4) pad.buttons |= Pad::RB;
        if (sc.stickFrom >= 0 && f >= sc.stickFrom) pad.ly = 1.0f;
        if (sc.jumpAt >= 0 && f >= sc.jumpAt && f < sc.jumpAt + 4) pad.buttons |= Pad::A;
        if (sc.dodgeAt >= 0 && f >= sc.dodgeAt && f < sc.dodgeAt + 4) pad.buttons |= Pad::B;
        if (sc.threatAt >= 0 && f >= sc.threatAt && f <= sc.threatHit) {
            ThreatInput in;
            if (f == sc.threatAt) in.ops.push_back({ThreatOp::Kind::Register, 7, ThreatClass::Rifle, true, -1.0f});
            in.actors.push_back({7, {0.0f, 1.2f, 6.0f}, true, ThreatClass::Rifle});
            if (f == sc.threatHit) {
                in.ops.push_back({ThreatOp::Kind::Hit, 7, ThreatClass::Rifle, true, -1.0f});
                in.ops.push_back({ThreatOp::Kind::End, 7, ThreatClass::Rifle, true, -1.0f});
            }
            traversal->threat(in);
        }
        if (f == sc.unlistAt)
            for (auto& [id, p] : world.ped) p.listed = false;
        if (f == sc.killAt)
            for (auto& [id, p] : world.ped) p.dead = true;
        Output out{};
        try {
            out = traversal->step(sc.dt, sc.dt, pad, observed, world);
            enemies.frame(world, 0.0, sc.dt, out.enemy);
            if (sc.audio) sc.audio->frame(f, &anim.events());
        } catch (const std::exception& e) {
            r.threw = true;
            r.what = e.what();
            std::printf("      frame %d (state %s) threw: %s\n", f, last.c_str(), e.what());
            break;
        }
        r.shellGrow.push_back(0.0f);
        if (out.blankets)
            for (const WebBlanketSheet& sheet : *out.blankets)
                if (sheet.cut == 1 && sheet.dissolve == 0.0f) r.shellFirst = r.shellFirst < 0 ? f : r.shellFirst, r.shellLast = f, r.shellGrow.back() = sheet.grow;
        observed = {out.pos, out.vel};
        r.heroHeight.push_back(out.pos.y - kPedOrigin);
        {
            Result::AnimFrame af;
            af.fireStatus = fireAnimStatus(anim.hero());
            for (int l = 0; l < 8; ++l)
                for (const msm2::animgraph::Instance* in : anim.hero().Layer(l)) af.inst.push_back({in->cls->hash(), in->handle, l, in->weight, in->phase, in->rate, in->flags});
            if (const msm2::pose::Pose* pose = anim.nativePose()) {
                const auto loc = [&](const char* name) {
                    const Mat4 m = pose->Locator(anim.nativeRig(), msm2::assets::NameHash(name));
                    return Vec3{m.r[3].x, m.r[3].y, m.r[3].z};
                };
                af.pose = true;
                af.handR = loc("igLoc_RT_webEnd"), af.handL = loc("igLoc_LF_webEnd"), af.chest = loc("igLoc_chest");
                {
                    const Mat4 we = msm2::Mul(pose->Locator(anim.nativeRig(), msm2::assets::NameHash("igLoc_RT_webEnd")), out.actor);
                    af.webEndR = {we.r[3].x, we.r[3].y, we.r[3].z};
                    const auto world = [&](const Mat4& m) { const Mat4 w = msm2::Mul(m, out.actor); return Vec3{w.r[3].x, w.r[3].y, w.r[3].z}; };
                    af.pelvisW = world(pose->Joint(msm2::assets::NameHash("pelvis"))), af.chestW = world(pose->Joint(msm2::assets::NameHash("chest"))), af.headW = world(pose->Joint(msm2::assets::NameHash("head")));
                    af.webStartR = world(pose->Locator(anim.nativeRig(), msm2::assets::NameHash("igLoc_RT_webStart")));
                    af.heroBody = bodyclear::make([&](const char* name, Vec3* at) {
                        *at = world(pose->Joint(msm2::assets::NameHash(name)));
                        return true;
                    });
                }
                const Mat4 c = pose->Joint(msm2::assets::NameHash("chest"));
                const auto inChest = [&](const char* name) {
                    const Mat4 m = pose->Joint(msm2::assets::NameHash(name));
                    const Vec3 d{m.r[3].x - c.r[3].x, m.r[3].y - c.r[3].y, m.r[3].z - c.r[3].z};
                    return Vec3{d.x * c.r[0].x + d.y * c.r[0].y + d.z * c.r[0].z, d.x * c.r[1].x + d.y * c.r[1].y + d.z * c.r[1].z,
                                d.x * c.r[2].x + d.y * c.r[2].y + d.z * c.r[2].z};
                };
                af.wristR = inChest("RT_wrist"), af.wristL = inChest("LF_wrist");
                const Mat4 pv = pose->Joint(msm2::assets::NameHash("pelvis"));
                const auto inBody = [&](const char* name) {
                    const Mat4 m = pose->Joint(msm2::assets::NameHash(name));
                    return Vec3{m.r[3].x - pv.r[3].x, m.r[3].y - pv.r[3].y, m.r[3].z - pv.r[3].z};
                };
                af.wristRBody = inBody("RT_wrist"), af.wristLBody = inBody("LF_wrist");
            }
            for (const auto& [id, p] : world.ped)
                if (enemies.carriedBody(id, &af.pedBody)) break;
            r.animFrames.push_back(std::move(af));
        }
        if (last != out.state) {
            last = out.state;
            r.states.emplace_back(last, 0);
        }
        ++r.states.back().second;
        {
            const int flying = out.shots ? int(out.shots->size()) : 0;
            if (out.shots)
                for (const WebShot& w : *out.shots) r.shotLog.emplace_back(f, w);
            if (flying > wasFlying) r.shots += flying - wasFlying, r.shotFrames.push_back(f);
            wasFlying = flying;
        }
        if (r.deathState.empty())
            for (const auto& [id, p] : world.ped)
                if (p.dead || p.doomed) r.deathState = last, r.deathFrame = r.states.back().second;
        if (out.webs) {  // the host's rope update (Host::webFrame): the hands a little ahead of the hero's chest
            WebRopes::Hand hands[2];
            for (int i = 0; i < 2; ++i) {
                const Vec3 h{out.pos.x + (i ? 0.3f : -0.3f), out.pos.y + 0.4f, out.pos.z + 0.3f};
                hands[i] = {h, h, h, h};
            }
            out.webs->update(hands, kDt);
            if (sc.look) {
                Result::RopeFrame rf;
                rf.state = last;
                rf.hero = {out.pos.x, out.pos.y - kPedOrigin, out.pos.z};
                if (!world.ped.empty()) rf.ped = {world.ped.begin()->second.m.r[3].x, world.ped.begin()->second.m.r[3].y, world.ped.begin()->second.m.r[3].z};
                out.webs->forEachLive([&](const msm2::webline::Rope& rope) {
                    rf.ropes.push_back({rope.slot, rope.far_entity, rope.far_joint, (rope.flags & 2) != 0, rope.far_world, rope.cap_world, rope.captured != 0});
                });
                r.ropeLog.push_back(std::move(rf));
            }
            if (last == "web_line_fire") {
                r.lines.clear();
                out.webs->forEachLive([&](const msm2::webline::Rope& rope) {
                    if (!(rope.flags & 2)) r.lines.push_back({rope.slot, rope.far_entity, rope.far_joint, rope.far_world});
                });
                r.maxLines = std::max(r.maxLines, int(r.lines.size()));
            }
        }
    }
    for (const auto& [id, p] : world.ped) {
        r.pedHits += p.hits, r.taken |= p.taken, r.weaponTakes += p.weaponTakes, r.deadAtEnd |= p.dead;
        r.carryTakes += p.carryTakes, r.carryThrows += p.carryThrows;
    }
    return r;
}


}  // namespace msm2host::pedrig
