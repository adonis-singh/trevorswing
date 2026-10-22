// The web throw's input paths through the whole traversal (msm2host::makePorted, as the plugin runs it) without a game: the hero standing on a flat floor facing +z,
// an unarmed ped or a vehicle 5 .. 8 m ahead (a fake World), the real HostEnemies as the guests, the hero's real graph and the install. The pad is held as
// gta/harness/combat_check.py --whip-rb and spin_check.py do live.
//   webthrow_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
// Checked (docs/log/claude-yankport.md "Round twelve"; the request's rules are Ported's yank hook and ground hook, ours):
//  - Y held with RB down from 0.15 s in, an unarmed ped: idle -> web_line_fire -> web_whip (HeroStateWebYankAndThrow on the ped, HostWebWhip::requestObject), not the
//    kick throw; the ped is the bot host's, on the web, and is thrown once: one hit, released to the ragdoll. The state's web: the line fire's two lines stay on the
//    ped (its manager is kept for a yank base state) from the state's first frame to the release, and none is held once the ped is thrown.
//  - Y held alone at the same ped: web_line_fire -> synced_throw (the kick throw), no web_whip; the throw lasts the takes' 120 frames (the KickThrow class's clip of
//    kDirection North) and its own two web lines are held from its first frame to the clip's stop events. An armed ped: the whip, whose yank phase runs (the line
//    fire's ended clip is not the state's: HostWebWhip's graph record).
//  - Y held, a vehicle in the camera's view and no ped: idle -> web_whip; the vehicle is taken once and thrown once; the clips' own web lines (left and right hand) are
//    held on it and none after the throw.
//  - Y tapped at the vehicle: the state starts and ends itself inside the hold; nothing is taken or thrown.
//  - Y held with neither, and a vehicle in view with no button: nothing starts (the ground states ask the hook every frame; the press is what starts it).
//  - X tapped at an unarmed ped 1.5 m ahead (round thirteen): the punch that kills sends the ped to the ragdoll at its impact, pushed at 3 .. 6 m/s, no stagger; with
//    the one-hit rule off the synced reaction plays to its end.
// When claude-rangedtarget's tests/host/webstrike_host.cpp is on main its rig (the same floor and peds) can take these scenarios; the line fire's length is not checked here.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

#include "actor_events.h"
#include "audio_trace.h"
#include "enemy.h"
#include "msm2/assets.h"
#include "msm2/web_look.h"
#include "msm2/webline.h"
#include "mxcsr.h"
#include "ported.h"
#include "swing_anim_graph.h"
#include "throwaim.h"
#include "traversal.h"
#include "webropes.h"
#include "webwhip.h"
#include "whipcarry.h"
#include "wwise_engine.h"

using namespace msm2host;

namespace {

int g_fails = 0;
bool Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    g_fails += !ok;
    return ok;
}

constexpr float kDt = 1.0f / 60.0f;
const Mat4 kCamera = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 1.7f, -4, 1}}};
constexpr int kPed = 7, kVehicle = 9;

// The floor y = 0 with one ped and one vehicle on it.
struct FloorWorld final : World {
    bool hasPed = false, hasVehicle = false;
    Mat4 pedM{{{-1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, -1, 0}, {0, 0, 5, 1}}};  // facing the hero at the origin
    bool taken = false, released = false, ragdoll = false, dead = false;
    bool oneHit = true, doomed = false;  // the plugin's one-hit rule (GtaWorld::hitPed): a hit takes a driven ped's health
    int lives = 1;                       // with the rule: the hit that takes it (a ped that survives lives - 1 hits)
    int hits = 0, frame = 0, releasedFrame = -1, thrownFrame = -1;
    std::vector<std::string> clips;
    std::vector<int> clipFrames;  // the frame each of them first played in
    std::vector<std::pair<int, float>> clipPhases;  // the frame and the phase of every pose the bot host sent
    Carryable vehicle{Carryable::Kind::Vehicle, 2.3f, 0.7f, {0.0f, 0.7f, 8.0f}};
    int carryTakes = 0, carryThrows = 0, carryDrops = 0, carryMoves = 0;
    Vec3 thrown{};
    bool vehicleFlying = false;  // the vehicle was thrown: it flies on with `thrown` (GTA's physics, as far as the lines need it)
    int goneAfter = -1;          // frames after the ped's release from which GTA no longer lists it (HostWam loses the actor) though its ragdoll still lies in the world
    uint32_t weapon = 0;  // the ped's weapon (the whip takes it)
    int weaponTakes = 0;

    struct Sink final : ClipSink {
        FloorWorld* w;
        explicit Sink(FloorWorld* world) : w(world) {}
        void play(const char*, const char* clip, float, float, int, float) override {
            if (w) w->clips.push_back(clip);
        }
        void playBlend(const std::string (&)[3], const std::string (&c)[3], const float (&)[3], const float (&ph)[3], float, float, int) override {
            if (w && (w->clips.empty() || w->clips.back() != c[0])) w->clips.push_back(c[0]), w->clipFrames.push_back(w->frame);
            if (w) w->clipPhases.emplace_back(w->frame, ph[0]);
        }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&ph)[3]) override {
            if (w) w->clipPhases.emplace_back(w->frame, ph[0]);
        }
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };
    void peds(Vec3, float, std::vector<WorldPed>& out) override {
        out.clear();
        out.insert(out.end(), extraPeds.begin(), extraPeds.end());
        if (!hasPed) return;
        if (goneAfter >= 0 && released && frame - releasedFrame > goneAfter) return;
        // A released ped stays in the world as GtaWorld::peds lists it: GTA's ragdoll, dead when the hero's hit had taken its health.
        WorldPed w;
        w.entity = kPed;
        w.m = pedM;
        w.visible = true;
        w.groundTime = 2.0f;
        w.dead = dead || (released && doomed);
        w.ragdoll = dead || (released && ragdoll);
        w.health = w.dead ? 0.0f : 150.0f;
        out.push_back(w);
    }
    void enemies(Vec3, float, std::vector<WorldEnemy>& out) override {
        out.clear();
        if (hasPed && !dead && !released) out.push_back({kPed, {pedM.r[3].x, pedM.r[3].y, pedM.r[3].z}, false, false});
    }
    std::vector<int> hitFrames;  // the frame of each hit
    void hitPed(const PedHit&) override { ++hits, doomed = oneHit && hits >= lives, hitFrames.push_back(frame); }
    bool pedDoomed(int) override { return doomed; }
    void webImpact(int, const Vec3&) override {}
    void webbed(int, const Vec3&, float) override {}
    void takePed(int) override { taken = true; }
    Mat4 pedMatrix(int) override { return pedM; }
    bool entityMatrix(int e, Mat4* m) override {
        if (e == kPed && hasPed) *m = pedM;
        else if (e == kVehicle && hasVehicle) *m = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {vehicle.pos.x, vehicle.pos.y, vehicle.pos.z, 1}}};
        else return false;
        return true;
    }
    bool pedBone(int, uint32_t, Vec3* pos) override {  // every locator: the neck's height
        *pos = {pedM.r[3].x, pedM.r[3].y + 1.5f, pedM.r[3].z};
        return true;
    }
    void placePed(int, const Mat4& m) override { pedM = m; }
    std::unique_ptr<ClipSink> pedClips(int p) override { return std::make_unique<Sink>(p ? this : nullptr); }
    bool pedDead(int) override { return dead; }
    Vec3 releaseVelocity{}, releasedAt{};
    // GTA's ragdoll of a released ped, as far as the lines need it: it flies on with its release velocity.
    void tick(float dt) {
        if (vehicleFlying) vehicle.pos = {vehicle.pos.x + thrown.x * dt, vehicle.pos.y + thrown.y * dt, vehicle.pos.z + thrown.z * dt};
        if (!released || !ragdoll) return;
        pedM.r[3].x += releaseVelocity.x * dt, pedM.r[3].y = std::fmax(pedM.r[3].y + releaseVelocity.y * dt, 0.0f), pedM.r[3].z += releaseVelocity.z * dt;
    }
    void releasePed(int, bool rag, const Vec3& v) override {
        released = true, ragdoll = rag, releaseVelocity = v, releasedAt = {pedM.r[3].x, pedM.r[3].y, pedM.r[3].z}, releasedFrame = frame;
    }
    std::vector<std::pair<int, uint32_t>> botFlags;  // the frame and the WAMTarget state bits the bot host gave for the ped
    void pedBotState(int, bool, uint32_t flags) override { botFlags.emplace_back(frame, flags); }
    void pedFight(int) override {}
    uint32_t pedWeapon(int) override { return hasPed ? weapon : 0; }
    WeaponTaken takeWeapon(int) override {
        if (!weapon) return {};
        ++weaponTakes;
        weapon = 0;
        WeaponTaken t;
        t.taken = true, t.handle = 77, t.hand = {pedM.r[3].x + 0.3f, 1.0f, pedM.r[3].z};
        return t;
    }
    int aimedVehicle(const Mat4&, bool) override { return hasVehicle ? kVehicle : 0; }
    Carryable carryable(int e) override {
        if (e == kVehicle && hasVehicle) return vehicle;
        if (e == kPed && hasPed && !dead && !weapon) return {Carryable::Kind::Ped, 0.4f, 0.9f, {pedM.r[3].x, pedM.r[3].y, pedM.r[3].z}};
        return {};
    }
    void carryTake(int) override { ++carryTakes; }
    // The thing's reaction (whipcarry.h react / strain): per frame the lean rate and the turn carryMove was given, and the lean's direction.
    struct Reaction {
        int frame;
        float lean, turn;
        Vec3 toward;
    };
    std::vector<Reaction> reactions;
    float lastTurn = 0.0f;
    void carryMove(int, const Vec3& to, float, float turn) override { ++carryMoves, vehicle.pos = to, lastTurn = turn; }
    void carryLean(int, const Vec3& toward, float rate) override { reactions.push_back({frame, rate, lastTurn, toward}); }
    void carryThrow(int, const Vec3& v) override { ++carryThrows, thrown = v, vehicleFlying = true, thrownFrame = frame; }
    void carryDrop(int) override { ++carryDrops; }
    // Other peds and vehicles of the scene (the aim's pick, throwaim.h): standing ones the test places; the vehicles' boxes are volumes with an entity.
    std::vector<WorldPed> extraPeds;
    struct ExtraVehicle {
        int entity;
        tsvol::Record rec;
        Vec3 velocity;
    };
    std::vector<ExtraVehicle> extraVehicles;
    void addVehicle(int entity, Vec3 at, Vec3 velocity = {}) {
        ExtraVehicle v{entity, {}, velocity};
        v.rec.center[0] = at.x, v.rec.center[1] = at.y, v.rec.center[2] = at.z;
        v.rec.half_extents[0] = 0.9f, v.rec.half_extents[1] = 0.7f, v.rec.half_extents[2] = 2.3f;
        v.rec.radius = 2.55f;
        extraVehicles.push_back(v);
    }
    void addPed(int entity, Vec3 feet, Vec3 velocity = {}, bool dead = false) {
        WorldPed p;
        p.entity = entity;
        p.m = pedM;
        p.m.r[3] = {feet.x, feet.y, feet.z, 1.0f};
        p.velocity = velocity, p.visible = true, p.dead = dead, p.health = dead ? 0.0f : 150.0f;
        extraPeds.push_back(p);
    }
    void gather(Vec3, float, std::vector<Volume>& out) override {
        out.clear();
        for (const ExtraVehicle& v : extraVehicles) out.push_back({&v.rec, v.entity});
    }
    Vec3 entityVelocity(int e) override {
        for (const ExtraVehicle& v : extraVehicles)
            if (v.entity == e) return v.velocity;
        return {};
    }
    float wallZ = 0.0f;  // a wall across the floor at this z (0: none): a ray that crosses it hits it
    float ledgeZ = 0.0f, ledgeY = 0.0f;  // beyond this z (0: nowhere) the floor a ray or a sweep finds is at ledgeY
    bool solidVehicle = false;  // the vehicle has a body a ray hits (GTA's does: a web line's end ray meets it and reports the entity)
    bool ray(Vec3 a, Vec3 b, RayHit& hit) override {
        if (solidVehicle && hasVehicle) {  // a box about its origin, 1.8 x 1.4 x 4.6 m
            const float o[3] = {a.x, a.y, a.z}, d[3] = {b.x - a.x, b.y - a.y, b.z - a.z}, c[3] = {vehicle.pos.x, vehicle.pos.y, vehicle.pos.z}, h[3] = {0.9f, 0.7f, 2.3f};
            float t0 = 0.0f, t1 = 1.0f;
            bool miss = false;
            for (int i = 0; i < 3 && !miss; ++i) {
                if (std::fabs(d[i]) < 1e-9f) {
                    miss = std::fabs(o[i] - c[i]) > h[i];
                    continue;
                }
                float ta = (c[i] - h[i] - o[i]) / d[i], tb = (c[i] + h[i] - o[i]) / d[i];
                if (ta > tb) std::swap(ta, tb);
                t0 = std::max(t0, ta), t1 = std::min(t1, tb);
                miss = t0 > t1;
            }
            if (!miss) {
                hit = {};
                hit.pos = {a.x + d[0] * t0, a.y + d[1] * t0, a.z + d[2] * t0};
                hit.normal = {0, 0, -1};
                hit.dist = t0 * std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                hit.entity = kVehicle, hit.vehicle = true;
                return true;
            }
        }
        if (wallZ != 0.0f && (a.z < wallZ) != (b.z < wallZ)) {
            const float t = (wallZ - a.z) / (b.z - a.z);
            hit = {};
            hit.pos = {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, wallZ};
            hit.normal = {0, 0, a.z < wallZ ? -1.0f : 1.0f};
            hit.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
            return true;
        }
        return sweep(a, b, 0.0f, hit);
    }
    bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
        const float floor = ledgeZ != 0.0f && b.z > ledgeZ ? ledgeY : 0.0f;
        const float da = a.y - floor - r, db = b.y - floor - r;
        if (!(da >= 0.0f) || !(db <= 0.0f) || da == db) return false;
        const float t = da / (da - db);
        hit = {};
        hit.pos = {a.x + (b.x - a.x) * t, floor, a.z + (b.z - a.z) * t};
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

struct Script {
    int yFrames = 0;   // Y down for yFrames frames from frame 60
    int rbAfter = -1;  // RB down with it from this many frames after Y (-1: never)
    int frames = 600;
    float dt = kDt;    // the frame time
    int xFrames = 0;   // X down for xFrames frames from frame 60
    int xTaps = 1;     // that often,
    int xEvery = 24;   // one press every xEvery frames
    // A ground move's hit given to the bot host directly on this frame (-1: none): no input makes the hero land one on a lifted ped (he starts air moves
    // at it), so the move's start and its impact come from the rig: a move whose damage application is a synced one without IsAirTargeter.
    int groundHitAt = -1;
    uint32_t reactSeed = 0;  // the bot host's generator starts from this seed (0: its own): a take's draw
    float lookRx = 0.0f;     // the right stick (the camera turns) from lookFrom to lookTo frames after the press (frame 60)
    int lookFrom = 0, lookTo = 0;
    float heroYaw = 0.0f;    // the hero's facing at the start (radians about up, from +z towards +x)
    float startHeight = 0.0f;  // the hero starts this far above the floor, falling (0: standing)
    float camYaw = 0.0f;     // the gameplay camera's heading at the start (radians about up, from +z towards +x): where the player looks
    AudioTrace* audio = nullptr;  // the sounds the host would post, per frame (audio_trace.h)
};

// [ours] Is Trevor and the thing on the web in the picture? Per frame from the web throw's entry (`whip`, the frame index in Result) to the release (the first frame after the thing was
// nearest to him that it is 15 % farther than that), the shown camera projected: his pelvis or head, and the thing's centre, inside the picture with a 4 % margin.
struct CameraSeen {
    int release = 0, longestMiss = 0, missAfterBlend = 0;  // missAfterBlend: frames without the thing from frame 45 on (the blend in is 42 frames)
    float minHeroSize = 1e9f;  // the least his height is of the picture's height, from frame 45 on
    float atRelease = 0, after21 = 0, after60 = 0, after150 = 0;  // the camera's distance from him at the release and 21, 60 and 150 frames later
    float backStep = 0, backTurn = 0, backEnd = 0;  // from the release on to 3 s after it: the largest step (m) and turn (deg) of a frame, and the camera's distance from him at the end
    float both = 0, hero = 0, thing = 0, nearest = 1e9f, farthest = 0, maxStep = 0, maxTurn = 0, minFov = 1e9f, maxFov = 0;
};
struct Result {
    bool threw = false;
    std::vector<std::pair<std::string, int>> states;  // each state and the frames spent in it, in order
    int whipFrames = 0;       // frames in web_whip
    int ropeFrames = 0;       // of them with a held rope
    int firstRope = -1;       // the first web_whip frame with a held rope
    int maxRopes = 0;         // held at once in web_whip
    float worstFar = 0.0f;    // the largest distance of a held rope's far end from the target in web_whip: a vehicle's origin; a ped's body (beside its root's
                              // vertical from 0.55 m under it to the neck 1.5 m over it: the lines end at its bounds centre and its neck)
    int heldAfter = 0;        // held ropes in the last frame
    int throwRopeFrames = 0, throwMaxRopes = 0, throwFirstRope = -1, throwLastRope = -1;  // the same for synced_throw (the kick throw's own web line manager)
    Vec3 lastPos{};
    std::vector<Vec3> heroPath, pedPath, thingPath;  // the hero's and the ped's place after each frame
    std::vector<int> heldFrames;  // the frames of melee_synced on which the hero's position did not change
    std::vector<std::pair<int, uint32_t>> pedSounds;  // the bot host's clip SoundEvents: the frame and the Wwise event
    std::string status;  // the bot host's status after the last frame
    std::vector<int> impactFrames;  // the frames in which the impact manager's fire reached a ped
    float fireTime = -1.0f, fireImpact = -1.0f;  // the hero clip's time after the first of those frames, and the clip's impact time
    std::vector<std::pair<int, float>> heroClip;  // the hero's attack clip time after each frame of a move
    std::vector<uint32_t> whipClasses;           // the hero's layer-0 classes in order through web_whip (the newest instance's class, each once in a row)
    std::vector<int> voiceFrames;                // the frames whose advance crossed a SoundEvent of the hero's clip while a synced move ran
    // The web throw's lines through the throw and after it, every live rope held or released (the user's notes on clips 05 and 06): the most at once and the most on one
    // hand, the farthest any of them ended from its target (a ped's body span, a vehicle's origin) from the first web_whip frame on, and the frames they were out.
    int ropesAtOnce = 0, ropesOnHand = 0, ropeFramesAll = 0;
    float ropeWorst = 0.0f;
    int ropeLast = -1;                 // the last frame with a rope after the first web_whip frame
    std::vector<Vec3> heroFwd, camFwd, camPos;  // the hero's facing and the camera's forward after each frame (Output::forward, Output::camera)
    std::vector<Mat4> camMat;                   // the shown camera after each frame (rows left, up, forward, position)
    std::vector<float> camFov;                  // and its vertical lens (degrees)
    // The hero's right arm through web_whip (the user, 2026-10-14: "his hands sometimes move weird"): per frame the hero's place and facing, the pose's right upper arm, hand and web end
    // in the world, and the carried thing's place.
    struct Arm {
        int frame = 0;
        Vec3 hero{}, fwd{}, shoulder{}, hand{}, webEnd{}, thing{}, elbow{}, wrist{};
        float clipYaw = 0.0f;  // the clip's root rotation this frame about up (degrees)
    };
    std::vector<Arm> arm;
    int looseOnPed = 99;  // the fewest released ropes whose far end is on the thrown ped, over frames 2 .. 40 after its release in synced_throw
    // The camera (Output::camera) against the hero through web_line_fire and synced_throw: the nearest and farthest it is, its largest step in a frame.
    float camNear = 1e9f, camFar = 0.0f, camStep = 0.0f;
    std::string sequence() const {
        std::string s;
        for (const auto& [n, f] : states) s += (s.empty() ? "" : ", ") + n + " " + std::to_string(f);
        return s;
    }
    bool after(const std::string& a, const std::string& b) const {
        for (size_t i = 0; i + 1 < states.size(); ++i)
            if (states[i].first == a && states[i + 1].first == b) return true;
        return false;
    }
    int frames(const std::string& state) const {
        int n = 0;
        for (const auto& [s, f] : states) n += s == state ? f : 0;
        return n;
    }
};

Result Run(const char* const* argv, FloorWorld& world, const Script& sc) {
    Result r;
    GraphSwingAnim anim(argv[2], argv[3], "peter");
    HostEnemies enemies(argv[2], argv[3], argv[4]);
    auto traversal = makePorted(argv[1], anim);
    // The web drawer's assets (Host::init): the knot list and end cone, and the World the ropes' rays hit. Without them a rope casts no end ray
    // and a line can never meet a body, as it does in GTA.
    static const msm2::WebLook look = msm2::LoadWebLook(msm2::assets::Archives(argv[3]));
    traversal->webs().assets(look, world);
    traversal->setGuests(&enemies);
    if (sc.reactSeed) enemies.reseed(sc.reactSeed);
    Mat4 camera = kCamera;
    camera.r[0] = {std::cos(sc.camYaw), 0, -std::sin(sc.camYaw), 0}, camera.r[2] = {std::sin(sc.camYaw), 0, std::cos(sc.camYaw), 0};
    Seed seed{{0, kPedOrigin + sc.startHeight, 0}, {}, {std::sin(sc.heroYaw), 0, std::cos(sc.heroYaw)}, camera, 0.0f, 0.0f};
    seed.ground = sc.startHeight <= 0.0f;
    traversal->enter(seed, world);
    takeEnemyClipSounds();
    if (sc.audio) takeActorEvents(), takeImpactSounds(), takeEnemyActorEvents();  // the earlier runs' leftovers
    Observed observed{seed.pos, seed.vel};
    std::string last;
    Vec3 lastCam{};
    for (int f = 0; f < sc.frames; ++f) {
        Pad pad;
        if (f >= 60 && f < 60 + sc.yFrames) {
            pad.buttons = Pad::Y;
            if (sc.rbAfter >= 0 && f >= 60 + sc.rbAfter) pad.buttons |= Pad::RB;
        }
        if (f >= 60 + sc.lookFrom && f < 60 + sc.lookTo) pad.rx = sc.lookRx;
        for (int t = 0; t < sc.xTaps; ++t)
            if (f >= 60 + t * sc.xEvery && f < 60 + t * sc.xEvery + sc.xFrames) pad.buttons |= Pad::X;
        world.frame = f;
        world.tick(sc.dt);
        std::deque<EnemyClipSound> pedClipSounds;
        Output out{};
        try {
            out = traversal->step(sc.dt, sc.dt, pad, observed, world);
            if (f == sc.groundHitAt) {
                // The injected move (Script::groundHitAt): its def's WAMDamageProperties (+0x268) hold the application (+0x28); IsAirTargeter (def +0x2c8) is 0.
                struct Objects final : WamObjects {
                    const void* synced = nullptr;
                    bool isA(const void* object, uint32_t type) const override { return object == synced && type == 0x65f62a4b; }
                };
                static Objects objects;
                alignas(16) static uint8_t app[0x40], def[0x400], move[0x200];
                std::memset(app, 0, sizeof app), std::memset(def, 0, sizeof def), std::memset(move, 0, sizeof move);
                const uint8_t *d = def, *a = app;
                std::memcpy(move + 0x90, &d, 8), std::memcpy(def + 0x268 + 0x28, &a, 8);
                objects.synced = app;
                msm2::melee::DamagePacket packet;
                packet.damager = 1;
                packet.knockback = 3;
                enemies.moveStart(kPed, packet, move);
                EnemyHero hit = out.enemy;  // the hero as he is, with a move at its impact on the ped
                hit.attack = true;
                hit.impact = 0.3f, hit.time = 0.3f, hit.release = -1.0f;
                hit.guestClass = 0xce19693f;  // React_Combo_Ground_1
                hit.guests = {kPed};
                hit.objects = &objects;
                enemies.frame(world, 0.0, sc.dt, hit);
            } else {
                enemies.frame(world, 0.0, sc.dt, out.enemy);
            }
            // The plugin's per-frame log line and its status reply (Host::enemyRow, Host::status): a throw in them is a fatal there, so it is one here.
            (void)enemies.row(), (void)enemies.status();
            pedClipSounds = takeEnemyClipSounds();
            for (const EnemyClipSound& s : pedClipSounds) r.pedSounds.emplace_back(f, s.id);
            r.status = enemies.status();
        } catch (const std::exception& e) {
            r.threw = true;
            std::printf("      frame %d (state %s) threw: %s\n", f, last.c_str(), e.what());
            break;
        }
        // The impact manager's fire reached a ped this frame (its sounds, HostWam::impactSound).
        if (!g_impactSounds.empty()) {
            if (r.impactFrames.empty()) r.fireTime = out.enemy.time, r.fireImpact = out.enemy.impact;
            r.impactFrames.push_back(f);
        }
        if (out.enemy.attack) r.heroClip.emplace_back(f, out.enemy.time);
        if (out.enemy.attack)
            for (const auto& e : anim.events())
                if (e.ev->type == 0x3609711f && e.ev->authored && (r.voiceFrames.empty() || r.voiceFrames.back() != f)) r.voiceFrames.push_back(f);  // SoundEvent
        if (sc.audio) {  // the sounds the host would post this frame (audio_trace.h): the queues this loop read stay in them
            for (const EnemyClipSound& c : pedClipSounds) sendEnemyClipSound(c);
            sc.audio->frame(f, &anim.events());
        }
        g_impactSounds.clear();
        observed = {out.pos, out.vel};
        // The hero's hit pause (docs/re/hit-pause.md): frames of melee_synced on which he does not move at all.
        if (last == "melee_synced" && out.pos.x == r.lastPos.x && out.pos.y == r.lastPos.y && out.pos.z == r.lastPos.z) r.heldFrames.push_back(f);
        r.lastPos = out.pos;
        r.heroFwd.push_back(out.forward);
        r.camFwd.push_back({out.camera.r[2].x, out.camera.r[2].y, out.camera.r[2].z});
        r.camPos.push_back({out.camera.r[3].x, out.camera.r[3].y, out.camera.r[3].z});
        r.camMat.push_back(out.camera), r.camFov.push_back(out.cameraFov);
        r.heroPath.push_back(out.pos), r.pedPath.push_back({world.pedM.r[3].x, world.pedM.r[3].y, world.pedM.r[3].z});
        r.thingPath.push_back(world.hasVehicle ? world.vehicle.pos : r.pedPath.back());
        {
            const Vec3 c{out.camera.r[3].x, out.camera.r[3].y, out.camera.r[3].z};
            if (std::strcmp(out.state, "web_line_fire") == 0 || std::strcmp(out.state, "synced_throw") == 0) {
                const float d = std::sqrt((c.x - out.pos.x) * (c.x - out.pos.x) + (c.y - out.pos.y) * (c.y - out.pos.y) + (c.z - out.pos.z) * (c.z - out.pos.z));
                r.camNear = std::min(r.camNear, d), r.camFar = std::max(r.camFar, d);
                r.camStep = std::max(r.camStep, std::sqrt((c.x - lastCam.x) * (c.x - lastCam.x) + (c.y - lastCam.y) * (c.y - lastCam.y) + (c.z - lastCam.z) * (c.z - lastCam.z)));
            }
            lastCam = c;
        }
        if (last != out.state) {
            last = out.state;
            r.states.emplace_back(last, 0);
        }
        ++r.states.back().second;
        if (last == "web_whip")
            if (const msm2::animgraph::Instance* top = anim.hero().Current(0))
                if (r.whipClasses.empty() || r.whipClasses.back() != top->cls->hash()) r.whipClasses.push_back(top->cls->hash());
        if (last == "web_whip") {
            Mat4 hm{};
            hm.r[0] = {out.forward.z, 0.0f, -out.forward.x, 0.0f}, hm.r[1] = {0.0f, 1.0f, 0.0f, 0.0f}, hm.r[2] = {out.forward.x, 0.0f, out.forward.z, 0.0f};
            hm.r[3] = {out.pos.x, out.pos.y - kPedOrigin, out.pos.z, 1.0f};  // MSM2's hero origin is at the feet; the output position is the ped origin
            const auto at = [&](const char* name) {
                const auto m = anim.posedLocator(msm2::assets::NameHash(name));
                if (!m) return Vec3{};
                const Mat4 w = msm2::Mul(*m, hm);
                return Vec3{w.r[3].x, w.r[3].y, w.r[3].z};
            };
            Result::Arm a;
            a.frame = f, a.hero = {out.pos.x, out.pos.y - kPedOrigin, out.pos.z}, a.fwd = out.forward;
            a.shoulder = at("igLoc_RT_uparm"), a.hand = at("igLoc_RT_Hand_Center"), a.webEnd = at("igLoc_RT_webEnd");
            const auto joint = [&](const char* name) {  // the pose's joint (MSM2's skeleton), in the world
                const auto m = anim.posedJoint(msm2::assets::NameHash(name));
                if (!m) return Vec3{};
                const Mat4 w = msm2::Mul(*m, hm);
                return Vec3{w.r[3].x, w.r[3].y, w.r[3].z};
            };
            a.elbow = joint("RT_loarm"), a.wrist = joint("RT_wrist");
            a.thing = world.hasVehicle ? world.vehicle.pos : Vec3{world.pedM.r[3].x, world.pedM.r[3].y + 0.95f, world.pedM.r[3].z};  // a ped: its pelvis (kPedHold over its origin), where the web holds it
            if (const msm2::animgraph::Instance* c = anim.heroGraph().Current(0)) {
                const auto fr = anim.frameRoot(*c);
                a.clipYaw = 2.0f * std::atan2(fr.q.y, fr.q.w) * 57.29578f;
            }
            r.arm.push_back(a);
        }
        if (!out.webs) continue;
        // The host's rope update (Host::webFrame): the hands a little ahead of the hero's chest.
        WebRopes::Hand hands[2];
        for (int i = 0; i < 2; ++i) {
            const Vec3 h{out.pos.x + (i ? 0.3f : -0.3f), out.pos.y + 0.4f, out.pos.z + 0.3f};
            hands[i] = {h, h, h, h};
        }
        out.webs->update(hands, sc.dt);
        int held = 0, loose = 0;
        const bool whip = last == "web_whip";
        int total = 0, onHand[11]{};
        out.webs->forEachLive([&](const msm2::webline::Rope& rope) {
            if (r.whipFrames > 0 || last == "web_whip") {
                ++total, ++onHand[std::min(std::max(rope.slot, 0), 10)];
                const bool zero = rope.far_world.x == 0.0f && rope.far_world.y == 0.0f && rope.far_world.z == 0.0f;  // a rope made this frame, not yet updated
                if (!zero) {
                    const Vec3 t = world.hasVehicle ? world.vehicle.pos : Vec3{world.pedM.r[3].x, world.pedM.r[3].y, world.pedM.r[3].z};
                    const float dy = world.hasVehicle ? rope.far_world.y - t.y : std::fmax(std::fmax(rope.far_world.y - t.y - 1.55f, t.y - 0.55f - rope.far_world.y), 0.0f);
                    r.ropeWorst = std::max(r.ropeWorst, std::sqrt((rope.far_world.x - t.x) * (rope.far_world.x - t.x) + dy * dy + (rope.far_world.z - t.z) * (rope.far_world.z - t.z)));
                }
            }
            if ((rope.flags & 2) && world.released) {
                const Vec3 t{world.pedM.r[3].x, world.pedM.r[3].y + 0.88f, world.pedM.r[3].z};  // the thrown ped's bounds centre
                loose += std::sqrt((rope.far_world.x - t.x) * (rope.far_world.x - t.x) + (rope.far_world.y - t.y) * (rope.far_world.y - t.y) +
                                   (rope.far_world.z - t.z) * (rope.far_world.z - t.z)) < 0.5f;
            }
            if (rope.flags & 2) return;
            ++held;
            if (!whip) return;
            const Vec3 t = world.hasVehicle ? world.vehicle.pos : Vec3{world.pedM.r[3].x, world.pedM.r[3].y, world.pedM.r[3].z};
            const float dy = world.hasVehicle ? rope.far_world.y - t.y : std::fmax(std::fmax(rope.far_world.y - t.y - 1.55f, t.y - 0.55f - rope.far_world.y), 0.0f);
            r.worstFar = std::max(r.worstFar, std::sqrt((rope.far_world.x - t.x) * (rope.far_world.x - t.x) + dy * dy + (rope.far_world.z - t.z) * (rope.far_world.z - t.z)));
        });
        if (total) {
            r.ropesAtOnce = std::max(r.ropesAtOnce, total);
            r.ropesOnHand = std::max(r.ropesOnHand, *std::max_element(onHand, onHand + 11));
            ++r.ropeFramesAll;
            r.ropeLast = f;
        }
        if (whip) {
            if (held && r.firstRope < 0) r.firstRope = r.whipFrames;
            r.ropeFrames += held > 0;
            r.maxRopes = std::max(r.maxRopes, held);
            ++r.whipFrames;
        }
        if (last == "synced_throw") {
            const int k = r.states.back().second - 1;
            if (held && r.throwFirstRope < 0) r.throwFirstRope = k;
            if (held) r.throwLastRope = k;
            r.throwRopeFrames += held > 0;
            r.throwMaxRopes = std::max(r.throwMaxRopes, held);
            const int since = world.released ? f - world.releasedFrame : 0;
            if (since >= 2 && since <= 40) r.looseOnPed = std::min(r.looseOnPed, loose);
        }
        r.heldAfter = held;
    }
    return r;
}

}  // namespace

static CameraSeen SeenFrom(const Result& r, size_t whip) {
    CameraSeen c;
    const auto dist = [](const Vec3& a, const Vec3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); };
    size_t end = r.thingPath.size() - 1;
    float least = 1e9f;
    size_t nearestAt = whip;
    for (size_t i = whip; i < r.thingPath.size() && r.states.size(); ++i) {
        const float d = dist(r.thingPath[i], r.heroPath[i]);
        if (d < least) least = d, nearestAt = i;
    }
    for (size_t i = nearestAt; i < r.thingPath.size(); ++i)
        if (dist(r.thingPath[i], r.heroPath[i]) > 1.15f * least) {
            end = i;
            break;
        }
    c.release = int(end - whip);
    int both = 0, hero = 0, thing = 0, miss = 0, n = 0;
    for (size_t i = whip; i <= end && i < r.camMat.size(); ++i, ++n) {
        const Mat4& m = r.camMat[i];
        const Vec3 left{m.r[0].x, m.r[0].y, m.r[0].z}, up{m.r[1].x, m.r[1].y, m.r[1].z}, fwd{m.r[2].x, m.r[2].y, m.r[2].z}, eye{m.r[3].x, m.r[3].y, m.r[3].z};
        const float tv = std::tan(r.camFov[i] * 0.5f * 3.14159265f / 180.0f), th = tv * 16.0f / 9.0f;
        const auto shown = [&](const Vec3& p) {
            const Vec3 d{p.x - eye.x, p.y - eye.y, p.z - eye.z};
            const float z = d.x * fwd.x + d.y * fwd.y + d.z * fwd.z;
            if (z < 0.1f) return false;
            return std::fabs((d.x * left.x + d.y * left.y + d.z * left.z) / z / th) <= 0.96f && std::fabs((d.x * up.x + d.y * up.y + d.z * up.z) / z / tv) <= 0.96f;
        };
        const Vec3 h = r.heroPath[i];
        const bool a = shown({h.x, h.y + 0.9f, h.z}) || shown({h.x, h.y + 1.7f, h.z}), b = shown(r.thingPath[i]);
        hero += a, thing += b, both += a && b;
        if (std::getenv("GRABCAM_TRACE") && (i - whip) % 6 == 0) {
            const Vec3 d{r.thingPath[i].x - eye.x, r.thingPath[i].y - eye.y, r.thingPath[i].z - eye.z};
            const float z = d.x * fwd.x + d.y * fwd.y + d.z * fwd.z;
            std::printf("          +%3d cam %5.1f m from him, lens %4.1f; thing at (%+6.2f %+6.2f) depth %5.1f  hero %d thing %d\n", int(i - whip), dist(eye, r.heroPath[i]), r.camFov[i],
                        z > 0.1f ? (d.x * left.x + d.y * left.y + d.z * left.z) / z / th : 99.0f, z > 0.1f ? (d.x * up.x + d.y * up.y + d.z * up.z) / z / tv : 99.0f, z, int(a), int(b));
        }
        miss = b ? 0 : miss + 1, c.longestMiss = std::max(c.longestMiss, miss);
        if (i - whip >= 45) {
            const auto vy = [&](const Vec3& p) {
                const Vec3 d{p.x - eye.x, p.y - eye.y, p.z - eye.z};
                return (d.x * up.x + d.y * up.y + d.z * up.z) / std::fmax(d.x * fwd.x + d.y * fwd.y + d.z * fwd.z, 0.1f) / tv;
            };
            c.minHeroSize = std::min(c.minHeroSize, std::fabs(vy({h.x, h.y + 1.8f, h.z}) - vy({h.x, h.y - 0.1f, h.z})) * 0.5f);
        }
        if (i - whip >= 45 && !b) ++c.missAfterBlend;
        c.nearest = std::min(c.nearest, dist(eye, h)), c.farthest = std::max(c.farthest, dist(eye, h));
        c.minFov = std::min(c.minFov, r.camFov[i]), c.maxFov = std::max(c.maxFov, r.camFov[i]);
        if (i > whip) {
            c.maxStep = std::max(c.maxStep, dist(eye, r.camPos[i - 1]));
            const Vec3 f0 = r.camFwd[i - 1];
            const float dotv = std::fmin(1.0f, std::fmax(-1.0f, f0.x * fwd.x + f0.y * fwd.y + f0.z * fwd.z));
            c.maxTurn = std::max(c.maxTurn, std::acos(dotv) * 57.29578f);
        }
    }
    if (n > 0) c.both = float(both) / float(n), c.hero = float(hero) / float(n), c.thing = float(thing) / float(n);
    if (end + 150 < r.camPos.size()) c.atRelease = dist(r.camPos[end], r.heroPath[end]), c.after21 = dist(r.camPos[end + 21], r.heroPath[end + 21]), c.after60 = dist(r.camPos[end + 60], r.heroPath[end + 60]), c.after150 = dist(r.camPos[end + 150], r.heroPath[end + 150]);
    for (size_t i = end + 1; i < r.camMat.size() && i <= end + 180; ++i) {
        c.backStep = std::max(c.backStep, dist({r.camMat[i].r[3].x, r.camMat[i].r[3].y, r.camMat[i].r[3].z}, r.camPos[i - 1]));
        const Vec3 f0 = r.camFwd[i - 1], f1 = r.camFwd[i];
        c.backTurn = std::max(c.backTurn, std::acos(std::fmin(1.0f, std::fmax(-1.0f, f0.x * f1.x + f0.y * f1.y + f0.z * f1.z))) * 57.29578f);
        c.backEnd = dist(r.camPos[i], r.heroPath[i]);
    }
    return c;
}

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: webthrow_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    const auto show = [](const char* what, const Result& r, const FloorWorld& w) {
        std::printf("      %s: %s\n        web_whip %d frames, a held rope in %d of them (first in frame %d, most %d at once, far end within %.2f m of the target), held at the end %d; "
                    "ped hits %d, taken %d, released %d (ragdoll %d); vehicle taken %d, moved %d, thrown %d, dropped %d\n",
                    what, r.sequence().c_str(), r.whipFrames, r.ropeFrames, r.firstRope, r.maxRopes, r.worstFar, r.heldAfter, w.hits, int(w.taken), int(w.released), int(w.ragdoll),
                    w.carryTakes, w.carryMoves, w.carryThrows, w.carryDrops);
    };
    {  // 1. Y held, RB down with it from 0.15 s in, an unarmed ped: the web throw.
        FloorWorld w;
        w.hasPed = true;
        Script sc{300, 9, 620};
        AudioTrace audio(argv[3]);
        sc.audio = &audio;
        const Result r = Run(argv, w, sc);
        show("Y held 5 s with RB from 0.15 s, unarmed ped 5 m ahead", r, w);
        audio.print("the web throw of a ped");
        // The sounds (docs/log/claude-audio-combat.md round eight; MSM2's dev/camera-10 9094 .. 9095, a yank into a throw: the take hooks the audio, it has no HeroStateWebYankAndThrow of
        // kind 0x13 but the same events): the state's yank phase posts HeroWebYankEvent to the hero (HAP_Hero_Weapon_yank_gen_wDLY) and WebYankAndThrowVictimYankedEvent to the
        // target, whose Conduits answer HAP_CHR_Playable_Throwable_Whoosh_LP_gen and Play_OBJ_Yanked_FlewbyMedium on the ped's object, all on the state's first frame; the line fire's
        // two lines sound at the shot (HeroRopeFiredEvent: WPN_gdgt_webShooter_traversal_shoot with the haptic, once per line).
        const int whipFrom = r.states.size() > 1 ? r.states[0].second + r.states[1].second : -1;
        Check(audio.count("WPN_gdgt_webShooter_traversal_shoot") >= 2 && audio.count("HAP_Hero_Web_Swing_Traversal_Shoot") == 2, "Y + RB, unarmed: both lines sound at the shot (HeroRopeFiredEvent twice)");
        Check(audio.count("HAP_Hero_Weapon_yank_gen_wDLY") >= 1 && audio.first("HAP_Hero_Weapon_yank_gen_wDLY") == whipFrom, "Y + RB, unarmed: the hero's yank haptic (HeroWebYankEvent) sounds on the web throw's first frame (" +
              std::to_string(audio.first("HAP_Hero_Weapon_yank_gen_wDLY")) + " against " + std::to_string(whipFrom) + ")");
        Check(audio.firstOn("HAP_CHR_Playable_Throwable_Whoosh_LP_gen", "ped") == whipFrom && audio.firstOn("Play_OBJ_Yanked_FlewbyMedium", "ped") == whipFrom,
              "Y + RB, unarmed: the ped's whoosh and fly-by (WebYankAndThrowVictimYankedEvent) sound on the same frame, on the ped's object");
        std::printf("        the ped showed");
        for (const std::string& c : w.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(!r.threw, "Y + RB, unarmed: no exception");
        Check(r.after("idle", "web_line_fire") && r.after("web_line_fire", "web_whip"), "Y + RB, unarmed: the line fire's yank is the web throw (web_whip)");
        Check(r.frames("synced_throw") == 0, "Y + RB, unarmed: not the kick throw");
        Check(w.taken && w.released && w.ragdoll && w.hits == 1, "Y + RB, unarmed: the ped is taken onto the web and thrown once: one hit, the ragdoll");
        // The pose: its own classes of the hero's clips when the bake has them (the yank's first: the state's yank phase runs), else the held pose.
        const bool own = w.clips == std::vector<std::string>{"websling_spin_yank", "websling_spin_spin"};
        Check(own || w.clips == std::vector<std::string>{"react_carry_idle"}, "Y + RB, unarmed: the carried ped shows WebSling_Spin_Yank then WebSling_Spin_Spin, or the held pose without them in the bake");
        // The state's phases as the state's own test has them at 60 Hz (webwhip_host: yank 9, spin 62, throw 142 frames): the line fire's ended clip does not end the yank.
        Check(std::abs(r.whipFrames - 213) <= 2, "Y + RB, unarmed: the state runs its yank, spin and throw: " + std::to_string(r.whipFrames) + " frames (213 in the state's own test)");
        // The web is the line fire's: its manager is kept for the yank base state with its two lines (the right hand's to the bounds centre, the left hand's to the neck).
        Check(r.firstRope == 0 && r.maxRopes == 2, "Y + RB, unarmed: the line fire's two lines stay on the ped from the state's first frame: first " + std::to_string(r.firstRope) + ", " + std::to_string(r.maxRopes) + " at once");
        Check(r.ropeFrames > 80, "Y + RB, unarmed: they are held through the yank and the spin: " + std::to_string(r.ropeFrames) + " frames");
        Check(r.worstFar < 0.3f, "Y + RB, unarmed: they end on the ped");
        Check(r.heldAfter == 0, "Y + RB, unarmed: no web is held once the ped is thrown");
        std::printf("        lines at once (held and released) %d, on one hand %d; farthest a line ended from the ped %.2f m, lines out until frame %d\n", r.ropesAtOnce, r.ropesOnHand, r.ropeWorst, r.ropeLast);
        Check(r.ropesAtOnce <= 2 && r.ropesOnHand <= 1, "Y + RB, unarmed: one line per hand, two in all, held and let go together (" + std::to_string(r.ropesAtOnce) + ", " + std::to_string(r.ropesOnHand) + ")");
        Check(r.ropeWorst < 0.3f, "Y + RB, unarmed: every line, let go ones too, ends on the ped through the throw and after it");
        {  // The swing is a circle round him (the user: "not a clean round motion around him and then throw (theres jitter)", "the ped just moves around in a short area left of
           // the trevor for like 5 seconds"): from the lift to the release the ped's bearing about the hero goes on in one sense by small steps, at a steady distance.
            int first = -1;
            for (size_t f = 0, k = 0; f < r.heroPath.size() && int(f) < w.releasedFrame; ++f) {
                (void)k;
                if (first < 0 && r.pedPath[f].y > 0.3f) first = int(f);
            }
            float rMin = 1e9f, rMax = 0.0f, stepMax = 0.0f, total = 0.0f;
            int back = 0, frames = 0;
            for (int f = first + 20; f > 20 && f < w.releasedFrame; ++f) {
                const Vec3 a = {r.pedPath[size_t(f - 1)].x - r.heroPath[size_t(f - 1)].x, 0.0f, r.pedPath[size_t(f - 1)].z - r.heroPath[size_t(f - 1)].z};
                const Vec3 b = {r.pedPath[size_t(f)].x - r.heroPath[size_t(f)].x, 0.0f, r.pedPath[size_t(f)].z - r.heroPath[size_t(f)].z};
                const float step = std::remainder(std::atan2(b.x, b.z) - std::atan2(a.x, a.z), 6.2831853f) * -1.0f;  // positive: in the circle's sense (WhipCarry::kSense)
                rMin = std::min(rMin, std::sqrt(b.x * b.x + b.z * b.z)), rMax = std::max(rMax, std::sqrt(b.x * b.x + b.z * b.z));
                stepMax = std::max(stepMax, std::fabs(step)), total += step, back += step < -1e-3f, ++frames;
            }
            std::printf("        the swing: lifted in frame %d, released in %d (%d frames); from 20 frames after the lift: %d frames, distance from the hero %.2f .. %.2f m, %d step(s) of the bearing "
                        "against its sense, the largest step %.3f rad, %.2f turns\n", first, w.releasedFrame, w.releasedFrame - first, frames, rMin, rMax, back, stepMax, total / 6.2831853f);
            Check(first > 0 && frames > 60, "Y + RB, unarmed: the ped is lifted and swung for more than a second");
            Check(back == 0, "Y + RB, unarmed: its bearing about the hero never goes back (no jitter)");
            Check(stepMax < 0.45f, "Y + RB, unarmed: its bearing makes no jump (the largest step in a frame)");
            Check(rMax - rMin < 0.35f, "Y + RB, unarmed: it keeps its distance from the hero through the swing (the origin of a ped lying along the web is within a few decimetres of the hold)");
            Check(total > 6.2831853f, "Y + RB, unarmed: it goes round him at least once");
        }

        Check(!r.states.empty() && r.states.back().first == "idle", "Y + RB, unarmed: back in the ground idle");
    }
    {  // 2. Y held alone with the plugin's swing of people off (g_holdSwingsPeople): MSM2's own yank of an unarmed enemy, the kick throw.
        g_holdSwingsPeople = false;
        FloorWorld w;
        w.hasPed = true;
        const Result r = Run(argv, w, {96, -1, 420});
        show("Y held 1.6 s, unarmed ped 5 m ahead", r, w);
        Check(!r.threw, "Y alone, unarmed: no exception");
        Check(r.after("web_line_fire", "synced_throw") && r.whipFrames == 0, "Y alone, unarmed: the kick throw, no web throw");
        // The takes' kick throws (dev/yank-1, dev/whip-3: four uninterrupted) are 119 .. 120 frames = 2.006 .. 2.011 s of game time: the 2.0 s clip of the KickThrow
        // class that kDirection North picks (aggro_dodge_flipover_kickthrow_bk; the throw direction is the hero's forward), not the 1.8 s one of South.
        std::printf("        synced_throw %d frames; its web lines held in frames %d .. %d (%d frames, %d at once); the ped showed", r.frames("synced_throw"), r.throwFirstRope, r.throwLastRope,
                    r.throwRopeFrames, r.throwMaxRopes);
        for (const std::string& c : w.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(r.frames("synced_throw") == 120 || r.frames("synced_throw") == 121, "Y alone, unarmed: the kick throw lasts its 2.0 s clip at 60 Hz: " + std::to_string(r.frames("synced_throw")) + " frames");
        // The guest's clip of the pair: React_KickThrow's group is keyed by kDirection as the hero's (variant c0300503 = react_dodge_flipover_kickthrow_bk_thug).
        Check(w.clips == std::vector<std::string>{"react_kickthrow_vc0300503"}, "Y alone, unarmed: the ped plays React_KickThrow's clip of kDirection North, the hero's pair");
        std::printf("        released at (%.2f %.2f %.2f) with (%.2f %.2f %.2f) m/s\n", w.releasedAt.x, w.releasedAt.y, w.releasedAt.z, w.releaseVelocity.x, w.releaseVelocity.y, w.releaseVelocity.z);
        // The state's own WebLineEventManager: the clip starts both hands' lines at its time 0 and stops them at 0.467 s (28 frames).
        Check(r.throwMaxRopes == 2 && r.throwFirstRope <= 2, "Y alone, unarmed: the kick throw's two web lines are out from its first frames");
        Check(r.throwLastRope >= 26 && r.throwLastRope <= 31, "Y alone, unarmed: they are held to the clip's StopWebLineEvents at 0.467 s: frame " + std::to_string(r.throwLastRope));
        // Let go, the two lines' far ends stay on the ped as it is kicked away (MSM2's released lines trail from the flying enemy: dev/enemyreact-3, video 48.6 ..
        // 49.0 s); they do not stay behind as short pieces where the ped stood (session k13-yhold-20261013-014650).
        std::printf("        the ped is kicked away in frame %d of the throw; released lines that end on it while it flies: %d\n", w.releasedFrame - (63 + r.frames("web_line_fire")), r.looseOnPed);
        Check(r.looseOnPed == 2, "Y alone, unarmed: the throw's two released lines follow the thrown ped");
        // The same at the takes' own frame time (dev/yank-1's throw: 2.0113 s in 120 frames).
        FloorWorld w2;
        w2.hasPed = true;
        Script take{96, -1, 420};
        take.dt = 2.0113f / 120.0f;
        const Result t = Run(argv, w2, take);
        Check(!t.threw && t.frames("synced_throw") == 120, "Y alone, unarmed, the take's frame time: 120 frames, as dev/yank-1 and dev/whip-3: " + std::to_string(t.frames("synced_throw")));
        // The camera through the line fire and the throw, at 5 m and at close range (the feedback's "jumps to a close-up for a moment": the traversal strike's
        // camera module, which a yank's line fire does not start; sessions before 2026-10-13 came in to 2.14 m at the line fire's end): it keeps its follow
        // distance (4.5 m) and only falls behind the hero's flip to the ped. MSM2 (dev/yank-1) holds its camera back through a yank too, wider (its combat framing).
        FloorWorld w3;
        w3.hasPed = true;
        w3.pedM.r[3].z = 1.8f;
        const Result c = Run(argv, w3, {96, -1, 420});
        std::printf("        camera to hero through the line fire and the throw: ped 5 m: %.2f .. %.2f m, largest step %.2f m; ped 1.8 m: %.2f .. %.2f m, largest step %.2f m (%s)\n", r.camNear,
                    r.camFar, r.camStep, c.camNear, c.camFar, c.camStep, c.sequence().c_str());
        Check(!c.threw && c.after("web_line_fire", "synced_throw"), "Y alone, unarmed, 1.8 m: the kick throw");
        Check(r.camNear > 4.3f && c.camNear > 4.3f, "Y alone, unarmed: the camera never comes in closer than its follow distance (no close-up)");
        Check(r.camStep < 0.7f && c.camStep < 0.7f, "Y alone, unarmed: no camera jump (its largest step in a frame is the follow's)");
    }
    g_holdSwingsPeople = true;
    {  // 2c. X tapped at an unarmed ped 1.5 m ahead: the ordinary punch (ComboGround1) that takes the ped's last health (the one-hit rule).
        // MSM2 (docs/re/enemy-react.md "Round eighteen", dev/kill-2 frame 3718): the move's synced damage application has AllowUnsyncedDeathReaction, so the
        // dead bot is kept out of the synced reaction (0x69dae0), the re-pick has no attack reaction, and the death animation 0x4b4fa0 starts
        // BotStateDeathAnimGame with React_Knockdown (a hit by a move raises the knockback level to 5), its Front clips for a hit from the front. The bot
        // holds for the hit pause, is thrown back by the clip's root motion and goes to the ragdoll a frame after the clip's AnimRagdollEvent.
        const auto punch = [&](bool oneHit, FloorWorld& w, int xFrames = 4, float dt = kDt, uint32_t reactSeed = 0) {
            w.hasPed = true;
            w.oneHit = oneHit;
            w.pedM.r[3].z = 1.5f;
            Script sc{0, -1, 420};
            sc.xFrames = xFrames;
            sc.dt = dt;
            sc.reactSeed = reactSeed;
            return Run(argv, w, sc);
        };
        const auto start = [](const Result& r, const char* state) {
            int f = 0;
            for (const auto& [n, k] : r.states) {
                if (n == state) return f;
                f += k;
            }
            return -1;
        };
        FloorWorld w;
        const Result r = punch(true, w);
        show("X tapped, unarmed ped 1.5 m ahead, the one-hit rule", r, w);
        const int began = start(r, "melee_synced");
        const float speed = std::sqrt(w.releaseVelocity.x * w.releaseVelocity.x + w.releaseVelocity.z * w.releaseVelocity.z);
        std::printf("        melee_synced from frame %d; the ped released in frame %d (%d frames into the move) with (%.2f %.2f %.2f) m/s; it showed", began, w.releasedFrame,
                    w.releasedFrame - began, w.releaseVelocity.x, w.releaseVelocity.y, w.releaseVelocity.z);
        for (const std::string& c : w.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(!r.threw && began >= 0 && w.hits == 1 && w.hitFrames.size() == 1, "X, one hit: the punch is the synced melee move, one hit");
        bool knockdown = !w.clips.empty();
        for (const std::string& c : w.clips) knockdown &= c.rfind("react_knockdown", 0) == 0;
        Check(w.released && w.ragdoll && knockdown, "X, one hit: the killed ped plays React_Knockdown (the death animation), not the synced stagger, and goes to the ragdoll");
        if (w.hitFrames.size() == 1 && w.released) {
            // The ped's path from the hit: the frames it holds (the hit pause), then the clip's travel away from the hero to the hand-over.
            const int hit = w.hitFrames[0];
            const Vec3 p0 = r.pedPath[size_t(hit)];
            int hold = 0;
            while (hit + hold + 1 < w.releasedFrame && r.pedPath[size_t(hit + hold + 1)].z == p0.z && r.pedPath[size_t(hit + hold + 1)].x == p0.x) ++hold;
            float top = 0.0f;
            std::printf("        hit in frame %d, held %d frames, the ragdoll in frame %d (%d after the hit); travel per two frames:", hit, hold, w.releasedFrame, w.releasedFrame - hit);
            for (int f = hit + hold; f + 2 < w.releasedFrame; f += 2) {
                const Vec3 a = r.pedPath[size_t(f)], b = r.pedPath[size_t(f + 2)];
                std::printf(" %.3f", std::sqrt((b.x - a.x) * (b.x - a.x) + (b.z - a.z) * (b.z - a.z)));
            }
            for (int f = hit; f < w.releasedFrame; ++f) top = std::fmax(top, std::fabs(r.pedPath[size_t(f)].y - p0.y));
            const Vec3 p1 = r.pedPath[size_t(w.releasedFrame - 1)];
            std::printf("; %.2f m away (z), %.2f m aside (x), %.2f m off the ground\n", p1.z - p0.z, p1.x - p0.x, top);
            // dev/kill-2: the hit in frame 3718, the bot's place unchanged to 3721, BotStateRagdollGame's OnEnter in 3748, 2.9 m from where it stood, 3.9 m/s.
            Check(hold == 3, "X, one hit: the ped holds for the hit pause's three frames, as the hero");
            // The manager's impact rate (0x36a3fd0) lands the step that reaches the impact on it: the fire reads the clip at the impact's time to the bit (dev/kill-2
            // 3718: 0.302078) and the pause holds it there, so the clip's effort voice 1.5 ms after the impact comes with the frame that ends the pause (the take:
            // HERO_NV_ATTACK_MASTER four frames after the impact), not with the impact.
            int voice = -1;
            for (int f : r.voiceFrames)
                if (voice < 0 && f >= hit) voice = f;
            std::printf("        the hero's clip at the fire: %.6f s (the impact %.6f s); its next SoundEvent in frame %d\n", r.fireTime, r.fireImpact, voice);
            Check(r.fireTime == r.fireImpact && voice == hit + 4, "X, one hit: the hero's clip stands at the impact's time through the pause and its effort voice follows the pause");
            // The hero clip's rate through the move: AnimRateWindowController's sections (the WAM's request at the move's start: anticipation to the clip's
            // MeleeAnticipationEndEvent, action to its SyncedAnimImpactEvent, then to the combo window and the recovery, each in the seconds the move's
            // AttackTiming gives). The clip's step a frame over the frame time, from the move's first frame.
            {
                std::printf("        the hero clip's rate a frame, from the move's first (frame %d):", began);
                float prev = 0.0f;
                for (const auto& [f, t] : r.heroClip) {
                    if (f > hit + 12) break;
                    std::printf(" %.3f", (t - prev) / kDt);
                    prev = t;
                }
                std::printf("; the impact %d frames after the move's first\n", hit - began);
                const auto rate = [&](int f) {  // the clip's step over the frame time in frame f
                    float before = 0.0f, at = -1.0f;
                    for (const auto& [frame, t] : r.heroClip) {
                        if (frame == f - 1) before = t;
                        if (frame == f) at = t;
                    }
                    return (at - before) / kDt;
                };
                bool approach = true;
                for (int f = began; f < hit - 1; ++f) approach &= rate(f) > 0.66f && rate(f) < 0.69f;
                // MSM2, Combo_Ground_1's short clip on the unarmed hunter at 60 Hz: the impact 22 frames after the move's first in dev/jumptoair-2 5013 -> 5035,
                // camera-8 5258 -> 5280, hitfx-4 5436 -> 5458 and hitaudio-1 4132 -> 4154; the clip steps 0.0107 .. 0.0121 s a frame through the approach (0.64 ..
                // 0.72 of the frame), 0.039 and 0.026 s into the impact, and 0.0279 s (1.67) from the pause's end (jumptoair-2 5039). At a rate of 1 the impact
                // is 17 frames after the move's first.
                Check(hit - began == 22 && approach && rate(hit - 1) > 1.5f && rate(hit) > 1.5f && std::fabs(rate(hit + 4) - 1.667f) < 0.01f,
                      "X, one hit: the hero clip's rate is the move's timed sections': the approach slowed, the impact 22 frames after the move's first, 1.67 after the pause");
            }
            // The same frames as the hero: MSM2's impact fires in 3718, the hero's clip stands through 3721 and the bot's place with it, both move in 3722.
            Check(r.impactFrames == std::vector<int>{hit} && r.heldFrames.size() >= 4 && r.heldFrames[0] == hit + 1 && r.heldFrames[2] == hit + 3 && r.heldFrames[3] > hit + 4,
                  "X, one hit: the impact fires in the frame of the hit and the hero is held on the ped's three frames: the fire in frame " +
                      std::to_string(r.impactFrames.empty() ? -1 : r.impactFrames[0]) + ", the hero's first held frame " + std::to_string(r.heldFrames.empty() ? -1 : r.heldFrames[0]));
            // BotStateDeathAnimGame's start asks for the bot's share of the hit pause first, and a paused bot requests its class without a blend (0x8238a0):
            // the ped holds in the knockdown's first pose, not in the pose it had.
            Check(!w.clipFrames.empty() && w.clipFrames[0] <= hit + 1,
                  "X, one hit: the paused ped shows the knockdown's first pose through the hold (its class is requested without a blend): from frame " +
                      std::to_string(w.clipFrames.empty() ? -1 : w.clipFrames[0]));
            // BotStateDeathAnimLocal's gate holds the ragdoll until the clip's time has reached its AnimRagdollEvent; the ragdoll's entry is a frame later.
            // On the take's clip (the event at 0.419 s: 26 advances) that is 3 + 26 + 1 = 30 frames after the hit, the take's 3718 -> 3748.
            EnemyAnim ea(argv[2], argv[3]);
            int expect = -1;
            for (int tries = 0; tries < 32 && expect < 0; ++tries) {
                BotGraph g(ea);
                g.graph().SetTag(msm2::bot::kTagHitDirection, msm2::bot::kHitDirectionFront);
                g.request(msm2::bot::kClassReactKnockdown, 0.0f);
                g.advance(0.0f);
                if (w.clips.empty() || g.shown().clips[0] != w.clips[0]) continue;
                const float event = g.eventTime(*g.current(), msm2::wam::Crc32Name("AnimRagdollEvent"));
                int n = 0;
                while (g.current()->Time() < event && n < 600) g.advance(kDt), ++n;
                expect = hold + n + 1;
                std::printf("        the shown clip %s: AnimRagdollEvent at %.3f s (%d advances), SyncedAnimImpactEvent at %.3f s (-1: none; the clip would start there)\n",
                            w.clips[0].c_str(), event, n, g.eventTime(*g.current(), msm2::wam::Crc32Name("SyncedAnimImpactEvent")));
            }
            Check(expect > 0 && w.releasedFrame - hit == expect, "X, one hit: the ragdoll takes it the frame after the clip's time reached its AnimRagdollEvent: " +
                                                                     std::to_string(w.releasedFrame - hit) + " frames after the hit, expected " + std::to_string(expect) +
                                                                     " (the hold, the advances to the event, one; on the take's clip 30, as MSM2)");
            Check(p1.z - p0.z > 1.2f && p1.z - p0.z < 3.2f && top < 0.05f, "X, one hit: the clip throws the ped back along the ground, away from the hero");
            Check(speed >= 2.0f && speed <= 8.0f && w.releaseVelocity.z > 0.0f, "X, one hit: the ragdoll takes the ped with the clip's motion");
        }
        // MSM2's own bot on that clip: dev/kill-2's kill (the hit in frame 3718) played React_Knockdown's first Front clip (the bake's vd596d8bc: the install's
        // 0x36e29b75, AnimRagdollEvent at 0.42 s). The hunter's travel per frame from the take's wt_upd places, frames 3722 .. 3747 (m/s), against the same
        // clip's root motion in the bot's graph here: the same class and tag, requested until the group's draw gives that clip.
        {
            static const float kTake[] = {7.87f, 7.54f, 9.39f, 9.17f, 10.17f, 10.26f, 9.92f, 10.12f, 8.71f, 8.54f, 6.65f, 6.45f, 5.19f,
                                          5.12f, 5.15f, 5.12f, 4.98f,  4.95f,  4.79f, 4.84f,  4.61f, 4.63f, 4.56f, 4.46f, 4.20f, 4.02f};
            EnemyAnim ea(argv[2], argv[3]);
            bool found = false;
            for (int tries = 0; tries < 8 && !found; ++tries) {
                BotGraph g(ea);
                g.graph().SetTag(msm2::bot::kTagHitDirection, msm2::bot::kHitDirectionFront);
                g.request(msm2::bot::kClassReactKnockdown, 0.05f);
                g.advance(1.0f / 60.0f);
                if (g.shown().clips[0] != "react_knockdown_vd596d8bc") continue;
                found = true;
                const float event = g.eventTime(*g.current(), msm2::wam::Crc32Name("AnimRagdollEvent"));
                float worst = 0.0f, total = 0.0f;
                for (size_t f = 0; f < sizeof kTake / sizeof kTake[0]; ++f) {
                    if (f) g.advance(1.0f / 60.0f);
                    const msm2::pose::Root root = g.frameRoot();
                    const float step = std::sqrt(root.t.x * root.t.x + root.t.z * root.t.z);
                    total += step;
                    worst = std::fmax(worst, std::fabs(step * 60.0f - kTake[f]));
                }
                std::printf("        the take's clip (react_knockdown_vd596d8bc): AnimRagdollEvent at %.3f s; %.3f m in its first 26 frames (the take: 2.857 m); the largest difference "
                            "from the take's speed in a frame %.3f m/s\n", event, total, worst);
                int advances = 0;
                {
                    BotGraph h(ea);
                    h.graph().SetTag(msm2::bot::kTagHitDirection, msm2::bot::kHitDirectionFront);
                    for (int t = 0; t < 32; ++t) {
                        h.request(msm2::bot::kClassReactKnockdown, 0.0f);
                        h.advance(0.0f);
                        if (h.shown().clips[0] == "react_knockdown_vd596d8bc") break;
                    }
                    if (h.shown().clips[0] == "react_knockdown_vd596d8bc")
                        while (h.current()->Time() < event && advances < 600) h.advance(1.0f / 60.0f), ++advances;
                }
                Check(std::fabs(event - 0.42f) < 0.005f && advances == 26,
                      "the take's clip: the ragdoll event at 0.42 s, reached by the 26th advance (the take: the bot moves in 3722 .. 3747, BotStateRagdollGame enters in 3748)");
                // The take runs on the game's own frame times (about 1 / 60 s each, not exactly), which moves a frame's share of a 30 fps key by a few millimetres.
                Check(std::fabs(total - 2.857f) < 0.02f && worst < 0.4f, "the take's clip: its root motion is the path MSM2's dying hunter took, frame by frame");
            }
            Check(found, "the take's clip is among React_Knockdown's Front variants");
        }
        // Without the rule the ped lives through the hit: MSM2's synced reaction, as before (the ped stands at its end).
        FloorWorld alive;
        const Result a = punch(false, alive);
        const int abegan = start(a, "melee_synced");
        std::printf("        without the rule: released in frame %d (%d frames into the move), ragdoll %d; the ped showed", alive.releasedFrame, alive.releasedFrame - abegan, int(alive.ragdoll));
        for (const std::string& c : alive.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        bool stagger = !alive.clips.empty();
        for (const std::string& c : alive.clips) stagger &= c.rfind("react_combo_ground_1", 0) == 0;
        Check(!a.threw && alive.released && !alive.ragdoll && stagger && alive.releasedFrame - abegan > 100,
              "X, the ped survives: the synced reaction plays to its end and the ped stands");
        // The guest's clip. BotStateSyncedHitReact's OnEnter 0x888980: the manager's Join (its tags on the guest's graph, the participant's kind 0x93c5124a among
        // them), the class from its start, the manager's Start, whose ClampGuestTime puts the clip at its own SyncedAnimImpactEvent while the hero's stands on
        // his. MSM2 (dev/hitaudio-1 4154): the guest's clip stands at that time from the impact's frame through the pause (4155 .. 4157) and steps in 4158.
        // A class requested before Join's tags is picked again at the next advance with a blend, which a held bot's clock never runs: no pose for the pause.
        {
            EnemyAnim ea(argv[2], argv[3]);
            BotGraph g(ea);
            g.graph().SetTag(0x93c5124a, 0x6988cdeeu);  // a guest of kind 1 (Join 0x369d2e0)
            g.request(0xce19693f, 0.0f);                // React_Combo_Ground_1
            g.advance(0.0f);
            const std::string clip = g.shown().clips[0];
            const float impact = g.eventTime(*g.current(), msm2::wam::Crc32Name("SyncedAnimImpactEvent")), duration = g.graph().LayerDuration(0);
            g.graph().SetLayerTime(0, impact);
            int toEnd = 0;  // advances from the impact's time to the clip's end
            while (g.current()->phase < 1.0f && toEnd < 600) g.advance(kDt), ++toEnd;
            const int hit = alive.hitFrames.empty() ? -1 : alive.hitFrames[0];
            const auto phase = [&](int f) {
                for (const auto& [frame, ph] : alive.clipPhases)
                    if (frame == f) return ph;
                return -1.0f;
            };
            int stepped = hit;  // the first frame on which the clip has moved
            while (stepped < hit + 30 && phase(stepped) == phase(hit)) ++stepped;
            std::printf("        the guest's clip %s (%.3f s, its impact at %.6f s): shown from frame %d (the hit in %d) at %.6f s, first step in frame %d; %d advances from the impact to "
                        "its end; the hero's clip at the fire %.6f s (his impact %.6f s)\n",
                        clip.c_str(), duration, impact, alive.clipFrames.empty() ? -1 : alive.clipFrames[0], hit, phase(hit) * duration, stepped, toEnd, a.fireTime, a.fireImpact);
            // The ped's travel along the hit (z, away from the hero) a frame, from the hit pause's end. MSM2's unarmed hunter, the same clip (its impact at
            // 0.333315 s; dev/camera-8 5284 ..: 2.57, 7.46, 6.09, 6.50, 6.75, 5.48, 5.31, 4.98 cm with the guest's clip stepping 0.0168, 0.0299, 0.0166 s: the
            // hero's rate for two frames, then its own; dev/jumptoair-2 5036 .. 5111, the whole reaction: the pair 0.86 m apart at the join, 1.84 m at the end).
            // Printed, not checked: the host's hero clip runs at 1.0, so the guest's first steps are shorter and the manager's release adds one step of about
            // 5.5 cm (docs/log/claude-audio-combat.md round six). dev/hitaudio-1 4154's guest (0.299986 s) is another enemy type with its own clip.
            std::printf("        the ped's travel a frame from the pause's end (cm):");
            for (int f = hit + 3; f < hit + 13 && size_t(f + 1) < a.pedPath.size(); ++f) std::printf(" %.2f", (a.pedPath[size_t(f + 1)].z - a.pedPath[size_t(f)].z) * 100.0f);
            std::printf("; %.2f m in all, the hero %.2f m behind it at the hit and %.2f m at its end\n", a.pedPath[size_t(alive.releasedFrame - 1)].z - a.pedPath[size_t(hit)].z,
                        a.pedPath[size_t(hit)].z - a.heroPath[size_t(hit)].z, a.pedPath[size_t(alive.releasedFrame - 1)].z - a.heroPath[size_t(alive.releasedFrame - 1)].z);
            Check(!alive.clips.empty() && alive.clips[0] == clip && alive.clipFrames[0] == hit && a.fireTime == a.fireImpact && std::fabs(phase(hit) * duration - impact) < 1e-5f,
                  "X, the ped survives: its reaction's clip shows on the hit's frame, standing at its own impact time");
            // OURS: the host's guest clip steps a frame before the hero's (hit + 3; MSM2's steps with it, hit + 4): the manager reads a guest's clip one advance
            // late, and the guest's place moves with the hero (the lead scene below).
            Check(phase(hit + 1) == phase(hit) && phase(hit + 2) == phase(hit) && (stepped == hit + 3 || stepped == hit + 4), "X, the ped survives: the clip holds there through the hit pause");
            // The reaction plays from there to the clip's end: the hold's frames, the steps at the hero's rate (the manager's CopyRates while his clip is
            // short of the sync window's end, 0.335404 s: MSM2's guest steps 0.0279, 0.0281 s on the two frames after the pause and 0.0168 s from the third,
            // dev/jumptoair-2 5039 .. 5041, BotStateSyncedHitReact vf12 taking the rate back to 1) and the advances at its own rate. OURS: three such steps,
            // the first a frame early (above).
            const float t3 = phase(stepped + 2) * duration;
            g.graph().SetLayerTime(0, t3);
            int toEnd3 = 0;
            while (g.current()->phase < 1.0f && toEnd3 < 600) g.advance(kDt), ++toEnd3;
            const float own = (phase(stepped + 3) - phase(stepped + 2)) * duration, copied = (phase(stepped + 1) - phase(stepped)) * duration;
            std::printf("        the guest's clip steps %.4f s on the frame after its first and %.4f s from the fourth (the frame time %.4f s); %d advances from there to its end\n", copied, own, kDt, toEnd3);
            Check(std::fabs(own - kDt) < 1e-5f && copied > 1.5f * kDt, "X, the ped survives: the guest's clip steps at the hero's rate after the pause and at its own from the fourth step");
            Check(alive.releasedFrame - hit == stepped - hit + 2 + toEnd3, "X, the ped survives: its synced reaction is its clip from the impact's time to the end, after the hold: " +
                                                                               std::to_string(alive.releasedFrame - hit) + " frames after the hit (" + std::to_string(alive.releasedFrame - abegan) + " into the move)");
        }
        // The hero's side of the kill is the same as of a hit the ped survives: his impact's damage request goes out (it is what kills), and the hit pause of the
        // impact's payload (0.06 s: 4 solves, so 3 frames on which his position repeats the frame before) holds him, although his guest never joins.
        const auto held = [](const Result& x, int from) {
            int n = 0;
            for (int f : x.heldFrames) n += f > from && f <= from + 8;
            return n;
        };
        std::printf("        the hero's hit pause after the impact: %d frames with the kill, %d with the ped surviving\n", held(r, began + 17), held(a, abegan + 17));
        Check(held(r, began + 17) == 3 && held(a, abegan + 17) == 3, "X: the hero's hit pause holds him after the impact, kill or not");
        // A frame time at which the manager's impact rate lands the clip one float step short of the impact (0.302078217 s for 0.302078247 s: the rate is a
        // quotient, the step its product): the fire comes by its lead and the pause holds the clip there. The hit and the ped's reaction come with the fire by
        // the same lead (wam.h ImpactFireLead), not when the clip passes the impact after the pause. (Without the rate the 18th step stops at 0.3015 s, inside
        // the lead too: run before the rate was hosted.)
        for (const bool kill : {true, false}) {
            FloorWorld lw;
            const Result lr = punch(kill, lw, 4, 0.01675f);
            const int fire = lr.impactFrames.empty() ? -1 : lr.impactFrames[0], hit = lw.hitFrames.empty() ? -1 : lw.hitFrames[0];
            int still = 0;  // the frames after the fire's on which the ped stays where the fire's frame left it
            while (fire >= 0 && size_t(fire + still + 1) < lr.pedPath.size() && lr.pedPath[size_t(fire + still + 1)].z == lr.pedPath[size_t(fire)].z) ++still;
            std::printf("        frame time 0.01675 s, %s: the fire in frame %d with the clip at %.9g s (the impact %.9g s), the hit in %d, the ped's clip from %d, the ped still for %d frames after, the hero held in",
                        kill ? "kill" : "the ped survives", fire, lr.fireTime, lr.fireImpact, hit, lw.clipFrames.empty() ? -1 : lw.clipFrames[0], still);
            for (int f : lr.heldFrames)
                if (f <= fire + 8) std::printf(" %d", f);
            std::printf("\n");
            const std::string what = kill ? "X, one hit, the fire inside its lead: " : "X, the ped survives, the fire inside its lead: ";
            Check(fire >= 0 && hit == fire && !lw.clipFrames.empty() && lw.clipFrames[0] == fire, what + "the hit and the ped's reaction come in the fire's frame");
            Check(still == 3 && lr.heldFrames.size() >= 4 && lr.heldFrames[0] == fire + 1 && lr.heldFrames[2] == fire + 3 && lr.heldFrames[3] > fire + 4, what + "the ped and the hero hold for the three frames after it");
        }
        // X held (the launcher) kills too, but its synced reaction has a follow-up in the react graph (the knock up): 0x4ba8e0 does not ask 0x69dae0 for such a
        // node, so the dead ped plays the synced reaction and the knock up, as a living one (MSM2's Combo_Wall_1 kill in dev/hitfx-1, frame 11283, does the like).
        FloorWorld up;
        const Result l = punch(true, up, 40);
        const int lbegan = start(l, "melee_synced");
        std::printf("        X held, one hit: released in frame %d (%d frames into the move), ragdoll %d; the ped showed", up.releasedFrame, up.releasedFrame - lbegan, int(up.ragdoll));
        for (const std::string& c : up.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(!l.threw && up.released && up.ragdoll && !up.clips.empty() && up.releasedFrame - lbegan > 60,
              "X held, one hit: a synced reaction with a follow-up (the launcher's) plays on the killed ped");
        // The lifted enemy's voice: the SoundEvent of the launcher's guest clips 0.011 .. 0.042 s after their impact. MSM2 posts ENM_NV_PAIN_LAUNCH_MASTER with
        // the guest's first step after the hit pause (dev/hitaudio-1 frame 5346, 6 frames after the impact of 5340; hitaudio-2: 5 and 3). The guest's clip starts
        // at the hero clip's time through the two clips' impact times (BotStateSyncedHitReact's start: the manager's Start of the guest).
        FloorWorld lifted;
        const Result v = punch(false, lifted, 40);
        const uint32_t voiceId = WwiseId("ENM_NV_PAIN_LAUNCH_MASTER");
        int voice = -1, voices = 0;
        for (const auto& [f, id] : v.pedSounds)
            if (id == voiceId) voice = voices++ ? voice : f;
        const int vhit = lifted.hitFrames.empty() ? -1 : lifted.hitFrames[0];
        const auto heldAfter = [&](int from) {
            int last = from;
            for (int f : v.heldFrames) last = f > from && f <= from + 8 ? std::max(last, f) : last;
            return last;
        };
        std::printf("        X held, the ped survives: hit in frame %d, the hero held to frame %d, ENM_NV_PAIN_LAUNCH_MASTER %d time(s), first in frame %d; the ped showed", vhit,
                    vhit < 0 ? -1 : heldAfter(vhit), voices, voice);
        for (const std::string& c : lifted.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(!v.threw && vhit >= 0 && voices == 1, "X held, the ped survives: the lifted ped's launch voice is posted once (" + std::to_string(voices) + ")");
        Check(voices == 1 && voice - vhit >= 3 && voice - vhit <= 6,
              "X held, the ped survives: the voice comes 3 to 6 frames after the hit, as MSM2's (" + std::to_string(voice - vhit) + ")");
        Check(voices == 1 && voice > heldAfter(vhit) - 2, "X held, the ped survives: and not before the hit pause (the ped's hold ends a frame before the hero's)");
        // ---- the lifted ped's flight is MSM2's BotStateKnockUp (ported; HostEnemies::KnockUpState) against dev/enemyreact-2 3752 .. 3792: the take's launcher
        // (ru_knockup's mover and transform rows: seconds since the state's entry, the bot's height over the ground, its ground travel). The take's
        // knock up: PeakHeight 3.0 m, TimeToPeak 0.6031 s (the node's 0.6 s with its draw; the host's generator from seed 4792 draws the same), entered
        // 0.3703 m up (the synced clip's rise), so the state rises the other 2.63 m in 0.5647 s; DescendHeight 0.4 m in 0.35 s; TravelDistance 1.25 m.
        // The hero's jump to the lifted enemy pushes the take's bot from row 35 on (0.1 m a frame): the travel is compared over the rise.
        {
            static const float kTake[][3] = {
                {0.00000f, 0.3703f, 0.0000f}, {0.01679f, 0.5244f, 0.0231f}, {0.03303f, 0.6690f, 0.0453f}, {0.04948f, 0.8110f, 0.0679f}, {0.06593f, 0.9486f, 0.0904f},
                {0.08279f, 1.0849f, 0.1135f}, {0.09968f, 1.2168f, 0.1366f}, {0.11646f, 1.3432f, 0.1596f}, {0.13337f, 1.4658f, 0.1827f}, {0.15017f, 1.5830f, 0.2057f},
                {0.16717f, 1.6968f, 0.2290f}, {0.18364f, 1.8027f, 0.2516f}, {0.20019f, 1.9044f, 0.2741f}, {0.21695f, 2.0028f, 0.2969f}, {0.23364f, 2.0962f, 0.3197f},
                {0.25035f, 2.1852f, 0.3425f}, {0.26675f, 2.2680f, 0.3648f}, {0.28332f, 2.3471f, 0.3874f}, {0.29984f, 2.4216f, 0.4100f}, {0.31651f, 2.4921f, 0.4328f},
                {0.33333f, 2.5586f, 0.4558f}, {0.34995f, 2.6198f, 0.4786f}, {0.36678f, 2.6770f, 0.5017f}, {0.38344f, 2.7291f, 0.5245f}, {0.40011f, 2.7766f, 0.5473f},
                {0.41685f, 2.8198f, 0.5701f}, {0.43318f, 2.8574f, 0.5924f}, {0.44978f, 2.8911f, 0.6152f}, {0.46643f, 2.9204f, 0.6380f}, {0.48310f, 2.9451f, 0.6608f},
                {0.49981f, 2.9653f, 0.6836f}, {0.51655f, 2.9809f, 0.7064f}, {0.53355f, 2.9920f, 0.7297f}, {0.55037f, 2.9983f, 0.7527f}, {0.56719f, 3.0000f, 0.7758f},
                {0.58386f, 2.9991f, 0.8819f}, {0.60071f, 2.9963f, 0.9892f}, {0.61748f, 2.9917f, 1.0121f}, {0.63472f, 2.9851f, 1.0356f}, {0.65166f, 2.9767f, 1.0587f}};
            constexpr int kRows = int(sizeof kTake / sizeof kTake[0]), kRise = 34;  // the take's rows; the last of the rise
            const auto take = [&](float t, int column) {
                int i = 0;
                while (i + 2 < kRows && kTake[i + 1][0] < t) ++i;
                const float u = (t - kTake[i][0]) / (kTake[i + 1][0] - kTake[i][0]);
                return kTake[i][column] + (kTake[i + 1][column] - kTake[i][column]) * u;
            };
            // The frames the ped's WAMTarget has bit 3 ("knocked up": what the hero's jump to an air target asks), and what it has before them.
            const auto bit3 = [](const FloorWorld& w, int* first, int* last, bool* whole, uint32_t* before) {
                *first = *last = -1, *whole = true, *before = 0;
                for (const auto& [f, flags] : w.botFlags) {
                    if (!(flags & 8)) {
                        *whole &= *first < 0;
                        if (*first < 0) *before |= flags;
                        continue;
                    }
                    *whole &= *first < 0 || f == *last + 1;
                    *first = *first < 0 ? f : *first, *last = f;
                }
            };
            FloorWorld kw;
            const Result k = punch(false, kw, 40, kDt, 4792);
            int first, last;
            bool whole;
            uint32_t before;
            bit3(kw, &first, &last, &whole, &before);
            const bool ran = !k.threw && first > 0 && kw.released && last + 1 < int(k.pedPath.size());
            Check(ran, "X held, the ped survives, the take's draw: the ped is lifted and released");
            if (ran) {
                const Vec3 p0 = k.pedPath[size_t(first)];
                float worstH = 0.0f, worstTravel = 0.0f, top = 0.0f;
                int topFrame = first;
                for (int f = first; f <= last; ++f) {
                    const Vec3 p = k.pedPath[size_t(f)];
                    if (p.y > top) top = p.y, topFrame = f;
                    const float t = float(f - first) * kDt;
                    if (t > kTake[kRows - 1][0]) continue;
                    worstH = std::max(worstH, std::fabs(p.y - take(t, 1)));
                    if (t <= kTake[kRise][0]) worstTravel = std::max(worstTravel, std::fabs(std::sqrt((p.x - p0.x) * (p.x - p0.x) + (p.z - p0.z) * (p.z - p0.z)) - take(t, 2)));
                }
                const Vec3 end = k.pedPath[size_t(last)];
                std::printf("        the knock up: entered in frame %d at %.4f m (the take: 0.3703), the top %.4f m in frame %d (+%d), its last frame %d (+%d) at %.3f m, released in frame %d with (%.2f %.2f %.2f) m/s;\n"
                            "        against the take's rows: the height differs by at most %.4f m, the travel over the rise by %.4f m; bits before it %#x; the ped showed",
                            first, p0.y, top, topFrame, topFrame - first, last, last - first, end.y, kw.releasedFrame, kw.releaseVelocity.x, kw.releaseVelocity.y, kw.releaseVelocity.z, worstH,
                            worstTravel, before);
                for (const std::string& c : kw.clips) std::printf(" %s", c.c_str());
                std::printf("\n        frame: height (the take's)");
                for (int f = first; f <= last; f += 4) std::printf("  %d: %.3f (%.3f)", f - first, k.pedPath[size_t(f)].y, float(f - first) * kDt <= kTake[kRows - 1][0] ? take(float(f - first) * kDt, 1) : 0.0f);
                std::printf("\n");
                Check(std::fabs(p0.y - 0.3703f) < 0.03f, "the knock up starts where the synced clip lifted the ped to, as the take's (0.37 m)");
                Check(worstH < 0.02f, "the lifted ped's height follows the take's, frame by frame through its 40 rows (" + std::to_string(worstH) + " m)");
                Check(worstTravel < 0.01f, "its travel away from the hero follows the take's over the rise (" + std::to_string(worstTravel) + " m)");
                Check(std::fabs(top - 3.0f) < 0.005f, "the top is PeakHeight, 3.0 m, above where the reaction started (" + std::to_string(top) + " m)");
                // The rise the state has left, 0.5647 s, is 34 frames (the last a part of one); the descent's 0.35 s is 21; the state is over in the next.
                Check(topFrame - first == 34 && last - first == 55 && kw.releasedFrame == last + 1,
                      "the rise takes its 34 frames, the descent its 21, and the ragdoll takes the ped the frame the state is over (+" + std::to_string(topFrame - first) + ", +" +
                          std::to_string(last - first) + ")");
                Check(std::fabs(end.y - 2.6f) < 0.06f && kw.releaseVelocity.y < -2.0f && kw.releaseVelocity.y > -2.7f && kw.releaseVelocity.z > 1.2f && kw.releaseVelocity.z < 1.5f,
                      "the descent lowers it DescendHeight, 0.4 m, and the ragdoll takes it with the state's motion (the descent's 2.3 m/s down, the travel's 1.37 m/s)");
                Check(whole && before == 0x40, "the WAMTarget's knocked up bit: on from the state's entry through its last frame, off in the synced reaction before it (0x40 alone)");
                Check(kw.clips == std::vector<std::string>{"react_knockup_attack"}, "the knock up keeps the synced reaction's clip (no second clip, no restart)");
                // The clip's rate (the node's flag: the rate follows the phase): React_KnockUp_Attack's clip (1.6 s) has the event 0x4ca735f3 at 1.2666 s (the
                // take's state has the same time, +0x120); it stands there when the rise ends and at its end when the descent does (at rate 1: 5 frames early).
                const auto phase = [&](int f) {
                    float ph = -1.0f;
                    for (const auto& [frame, p] : kw.clipPhases) ph = frame == f ? p : ph;
                    return ph;
                };
                std::printf("        the clip's phase: %.4f at the top (the peak event: %.4f), %.4f three frames before the state's last, %.4f in it\n", phase(topFrame), 1.2666f / 1.6f, phase(last - 3),
                            phase(last));
                Check(std::fabs(phase(topFrame) - 1.2666f / 1.6f) < 0.01f && phase(last - 3) < 0.99f && phase(last) > 0.999f,
                      "the clip is at its peak event when the rise ends and at its end when the descent ends (the state sets its rate)");
                Check(kw.pedM.r[2].z < -0.99f, "the lifted ped faces against its travel, toward the hero (the take's entries: the facing is minus the direction)");
            }
            // A ledge 2.8 m up under the descent (beyond z = 2.2; the ped passes its edge 2.98 m up): the mover's step ends on it and the state's impact
            // hands the ped to the ragdoll there.
            FloorWorld lw;
            lw.ledgeZ = 2.2f, lw.ledgeY = 2.8f;
            const Result l2 = punch(false, lw, 40, kDt, 4792);
            bit3(lw, &first, &last, &whole, &before);
            const bool landed = !l2.threw && first > 0 && lw.released && lw.ragdoll;
            std::printf("        a ledge 2.8 m up under the descent: the knock up from frame %d to %d, released in frame %d at %.3f m\n", first, last, lw.releasedFrame, lw.releasedAt.y);
            Check(landed && std::fabs(lw.releasedAt.y - 2.8f) < 1e-4f && lw.releasedFrame == last + 1 && last - first < 55 && last - first > 34 && whole &&
                      l2.pedPath[size_t(last)].y > 2.8f,
                  "a ledge under the descent: the ped's step ends on it and the state's impact gives it to the ragdoll in that frame, the bit on to the one before");
        }
        // ---- a ground move's hit on the lifted, living ped (HostEnemies::genericReact; MSM2's 0x69dae0 keeps a bot off the ground out of the synced reaction
        // of a move without IsAirTargeter, and the bot takes the generic react 0x4b7620: the air react above 1 m, the ground react within).
        const auto generic = [](const std::string& status) {
            const size_t at = status.find("enemy_generic=");
            return at == std::string::npos ? std::string("?") : status.substr(at + 14, status.find(' ', at) - at - 14);
        };
        for (const int at : {113, 116, 130}) {
            FloorWorld gw;
            gw.hasPed = true;
            gw.oneHit = false;
            gw.pedM.r[3].z = 1.5f;
            Script sc{0, -1, 420};
            sc.xFrames = 40;
            sc.groundHitAt = at;
            const Result g = Run(argv, gw, sc);
            const Vec3 p0 = g.pedPath[size_t(at - 1)];
            float top = 0.0f, far = 0.0f;
            int end = gw.released ? gw.releasedFrame : int(g.pedPath.size()) - 1;
            for (int f = at; f <= end && f < int(g.pedPath.size()); ++f) top = std::max(top, g.pedPath[size_t(f)].y), far = std::max(far, g.pedPath[size_t(f)].z - p0.z);
            std::printf("        a ground move's hit in frame %d, the ped %.2f m up: enemy_generic=%s; then top %.2f m, %.2f m further from the hero, released in frame %d (ragdoll %d); the ped showed", at,
                        p0.y, generic(g.status).c_str(), top, far, gw.releasedFrame, int(gw.ragdoll));
            for (const std::string& c : gw.clips) std::printf(" %s", c.c_str());
            std::printf("\n");
            const std::string name = "a ground move's hit on the lifted ped in frame " + std::to_string(at) + ": ";
            Check(!g.threw && gw.hits == 1 && !gw.clips.empty(), name + "the run ends without a throw, the ped hit once (the launcher's)");
            if (g.threw || gw.clips.empty()) continue;
            if (p0.y > 1.0f) {
                // Above 1 m the ped's WAMTarget has no ground flag (wam.cpp PedTargetFlags): the air react, BotStateKnockUp's params from 0x4b55e0: the class
                // React_AirDefault, PeakHeight 0.4 m times the draw 0.85 .. 1.15, TravelDistance 0.5 m along the hero's facing.
                Check(generic(g.status) == "0/1", name + "the generic air react starts (enemy_generic=" + generic(g.status) + ")");
                Check(gw.clips.back().rfind("react_airdefault", 0) == 0, name + "the ped shows React_AirDefault (" + gw.clips.back() + ")");
                Check(top - p0.y > 0.30f && top - p0.y < 0.50f, name + "it is popped up 0.34 .. 0.46 m from where it is (" + std::to_string(top - p0.y) + " m)");
                Check(far > 0.45f && far < 0.56f, name + "and travels 0.5 m away from the hero (" + std::to_string(far) + " m)");
                Check(gw.released && gw.ragdoll && gw.releasedFrame > at + 20, name + "then the ragdoll takes it");
            } else {
                // Within 1 m the host's WAMTarget still has its ground flag: 0x69dae0 does not keep the bot out and the move's synced reaction starts.
                Check(generic(g.status) == "0/0" && gw.clips.back().rfind("react_combo_ground_1", 0) == 0, name + "within 1 m of the ground the synced reaction starts, no generic react");
                // The lifted ped's knock up ends at that hit: its bit goes with the state (MSM2: 0x40 alone in the synced reaction of a hit in the air,
                // dev/jumptoair-1 5944).
                bool bit = false;
                uint32_t bits = 0;
                for (const auto& [f, flags] : gw.botFlags)
                    if (f >= at) bit |= (flags & 8) != 0, bits |= flags;
                Check(!bit && bits == 0x40, name + "the knocked up bit is off from the hit on: the synced reaction's 0x40 alone, in the air too");
            }
        }
    }
    {  // 2d. X four times, half a second apart, at a ped the fourth hit kills: the ground combo and its ender. The ender's synced reaction has a follow-up (its
        // OnRelease leads to a fly back), so the start plays it on the killed ped (no generic death), and the fly back takes the ped at the clip's release event.
        FloorWorld w;
        w.hasPed = true;
        w.pedM.r[3].z = 1.5f;
        w.lives = 4;
        Script sc{0, -1, 600};
        sc.xFrames = 4, sc.xTaps = 4, sc.xEvery = 30;
        const Result r = Run(argv, w, sc);
        const float speed = std::sqrt(w.releaseVelocity.x * w.releaseVelocity.x + w.releaseVelocity.y * w.releaseVelocity.y + w.releaseVelocity.z * w.releaseVelocity.z);
        std::printf("      X four times, the fourth kills: %s\n        hits %d, released in frame %d (ragdoll %d) with (%.2f %.2f %.2f) m/s = %.1f m/s; the ped showed", r.sequence().c_str(),
                    w.hits, w.releasedFrame, int(w.ragdoll), w.releaseVelocity.x, w.releaseVelocity.y, w.releaseVelocity.z, speed);
        for (const std::string& c : w.clips) std::printf(" %s", c.c_str());
        std::printf("\n");
        Check(!r.threw && w.hits == 4, "X x4: four hits, the ground combo to its ender");
        {
            // Each move's impact from its first frame (the clip's time starts again). MSM2 at 60 Hz: Combo_Ground_1 22 (short clip), Combo_Ground_2 16
            // (dev/clipclock-1 4477 -> 4493, 4917 -> 4933; hitaudio-1 5140 -> 5156), Combo_Ground_3 15 and 16 (clipclock-1 4510 -> 4525, 4952 -> 4968).
            std::printf("        the impacts from each move's first frame:");
            int first = -1;
            float prev = 1e9f;
            size_t k = 0;
            for (const auto& [f, t] : r.heroClip) {
                if (t < prev) first = f;
                prev = t;
                if (k < r.impactFrames.size() && r.impactFrames[k] == f) std::printf(" %d", f - first), ++k;
            }
            std::printf(" frames\n");
        }
        if (w.hitFrames.size() == 4) {
            // MSM2's ground combo carries the pair forward: each hit moves the enemy away from the hero and he follows (dev/hitaudio-1 frames 5108 .. 5198: the
            // guest 0.91, 1.13, 1.55, 2.53 m ahead of the hero's start along his facing, the hero 0.2, 0.95, 1.62 m). The ped does not move on the frame its
            // reaction starts (the manager places it from the next).
            float pz[4], hz[4];
            for (int i = 0; i < 4; ++i) pz[i] = r.pedPath[size_t(w.hitFrames[size_t(i)])].z, hz[i] = r.heroPath[size_t(w.hitFrames[size_t(i)])].z;
            std::printf("        at the four hits: ped z %.2f %.2f %.2f %.2f, hero z %.2f %.2f %.2f %.2f\n", pz[0], pz[1], pz[2], pz[3], hz[0], hz[1], hz[2], hz[3]);
            Check(pz[1] > pz[0] + 0.3f && pz[2] > pz[1] + 0.3f && pz[3] > pz[2] + 0.3f, "X x4: every hit moves the ped further away from where the hero started");
            Check(hz[1] > hz[0] && hz[2] > hz[1] && hz[3] > hz[2] && hz[3] < pz[3], "X x4: the hero follows it and stays on his side of it");
            Check(std::fabs(pz[0] - 1.5f) < 0.01f, "X x4: the ped stands where it stood on the frame its first reaction starts (" + std::to_string(pz[0]) + ")");
        }
        Check(!w.clips.empty() && w.clips.back().rfind("react_combo_ender_ground", 0) == 0, "X x4: the killed ped plays the ender's synced reaction (it has a follow-up)");
        Check(w.released && w.ragdoll, "X x4: the fly back takes the ped as a ragdoll");
        // The ender's fly back node has no ModifyDirectionData: MSM2's executor (0x4b30c0) gives BotStateFlung no launch velocity and no flight driver, the synced
        // clip plays on and carries the bot. The host: the clip to its end with its root motion, then the ragdoll with the motion the ped has.
        if (w.hitFrames.size() == 4 && w.released) {
            const int hit = w.hitFrames[3];
            const Vec3 h = r.heroPath[size_t(hit)], p0 = r.pedPath[size_t(hit)], p1 = w.releasedAt;
            Vec3 away{p0.x - h.x, 0.0f, p0.z - h.z};
            const float al = std::sqrt(away.x * away.x + away.z * away.z);
            away = {away.x / al, 0.0f, away.z / al};
            const float travel = (p1.x - p0.x) * away.x + (p1.z - p0.z) * away.z, side = std::fabs((p1.x - p0.x) * away.z - (p1.z - p0.z) * away.x);
            float top = 0.0f, nearest = 1e9f;
            for (int f = hit; f <= w.releasedFrame; ++f) {
                const Vec3 q = r.pedPath[size_t(f)], g = r.heroPath[size_t(f)];
                top = std::fmax(top, q.y);
                nearest = std::fmin(nearest, std::sqrt((q.x - g.x) * (q.x - g.x) + (q.z - g.z) * (q.z - g.z)));
            }
            const float out = w.releaseVelocity.x * away.x + w.releaseVelocity.z * away.z;
            std::printf("        the ender: hit in frame %d, the ragdoll in frame %d (%d frames of the clip's own motion): %.2f m away from the hero, %.2f m aside, top %.2f m, never nearer than %.2f m; "
                        "the hand-over at %.2f m/s outward, %.2f m/s up\n",
                        hit, w.releasedFrame, w.releasedFrame - hit, travel, side, top, nearest, out, w.releaseVelocity.y);
            Check(w.releasedFrame - hit > 20, "X x4: the ender's reaction clip plays on after the hero's release (no launch velocity, no flight driver)");
            Check(travel > 1.0f && side < travel, "X x4: the clip carries the ped away from the hero");
            Check(speed < 15.0f && out > -1.0f, "X x4: the ragdoll takes the ped with the clip's motion, not toward the hero");
        }
        // The same with a wall across the ped's flight (OURS: the host's ray along each frame's travel; MSM2 has BotStateFlung's wall flop): the ragdoll takes
        // the ped at the wall, on this side of it, with the motion it has.
        FloorWorld ww;
        ww.hasPed = true;
        ww.pedM.r[3].z = 1.5f;
        ww.lives = 4;
        ww.wallZ = 9.7f;  // the fourth hit finds the ped at z 5.4, the hero behind it at 3.6: the flight goes on toward +z
        const Result rw = Run(argv, ww, sc);
        if (ww.hitFrames.size() == 4 && ww.released) {
            std::printf("        the ender with a wall at z 9.7: hit in frame %d at z %.2f, the ragdoll in frame %d at z %.2f with (%.2f %.2f %.2f) m/s\n", ww.hitFrames[3],
                        rw.pedPath[size_t(ww.hitFrames[3])].z, ww.releasedFrame, ww.releasedAt.z, ww.releaseVelocity.x, ww.releaseVelocity.y, ww.releaseVelocity.z);
            Check(!rw.threw && ww.ragdoll && ww.releasedAt.z < 9.7f && ww.releasedAt.z > 8.7f && ww.releasedFrame < w.releasedFrame,
                  "X x4, a wall in the flight: the ragdoll takes the ped at the wall, before the clip's end");
            Check(ww.releaseVelocity.z > 1.0f, "X x4, a wall in the flight: the ped goes to the ragdoll with the clip's motion toward the wall");
        } else {
            Check(false, "X x4, a wall in the flight: four hits and a release");
        }
    }
    g_weaponWhip = true;  // MSM2's Web Whip of an armed ped's weapon (off in the plugin), against its takes
    {  // 2b. Y held at an armed ped (with or without RB): the whip, with its yank phase.
        FloorWorld w;
        w.hasPed = true;
        w.weapon = 0x1b06d571;  // WEAPON_PISTOL
        const Result r = Run(argv, w, {96, 9, 420});
        show("Y held 1.6 s with RB, armed ped 5 m ahead", r, w);
        Check(!r.threw, "armed: no exception");
        Check(r.after("web_line_fire", "web_whip") && r.frames("synced_throw") == 0 && w.weaponTakes == 1, "armed: the whip, the weapon taken once");
        // The takes' whip at 5 m: 9 frames of yank and the 1.7 s throw clip (dev/whip-4 entry 6345: 1.869 s of game time).
        Check(r.whipFrames >= 109 && r.whipFrames <= 116, "armed: the yank phase runs before the throw clip: " + std::to_string(r.whipFrames) + " frames (112 for the take's 1.869 s)");
        Check(w.carryTakes == 0 && w.taken, "armed: the ped is held for the weapon's strike, nothing is carried");
    }
    g_weaponWhip = false;
    {  // 3. Y held, a vehicle in view, no ped: the web throw of the vehicle.
        FloorWorld w;
        w.hasVehicle = true;
        Script vsc{300, -1, 620};
        AudioTrace vaudio(argv[3]);
        vsc.audio = &vaudio;
        const Result r = Run(argv, w, vsc);
        vaudio.print("the web throw of a vehicle");
        // MSM2 has no vehicle on a web: the hero's side is the state's (the yank haptic on its first frame, the clips' sounds); the vehicle has no Conduits, so nothing sounds on it.
        Check(vaudio.count("HAP_Hero_Weapon_yank_gen_wDLY") >= 1, "a vehicle: the hero's yank haptic sounds (HeroWebYankEvent)");
        bool onPed = false;
        for (const AudioTrace::Post& p : vaudio.posts) onPed |= p.who.rfind("ped", 0) == 0;
        Check(!onPed, "a vehicle: nothing sounds on a ped's object (the vehicle has no sound source of its own: OURS, MSM2 has no vehicle on a web)");
        show("Y held 5 s, a vehicle 8 m ahead", r, w);
        Check(!r.threw, "Y, vehicle: no exception");
        Check(r.after("idle", "web_whip") && r.frames("web_line_fire") == 0, "Y, vehicle: the ground idle takes the web throw (no line fire: the state fires its own line)");
        Check(r.states.size() == 3 && r.states[0].second >= 60, "Y, vehicle: only at the press (60 idle frames before it), once: " + r.sequence());
        Check(r.worstFar < 0.3f, "Y, vehicle: the web ends at the vehicle");
        Check(w.carryTakes == 1 && w.carryThrows == 1 && w.carryDrops == 0, "Y, vehicle: taken once, thrown once");
        Check(w.thrown.z > 30.0f, "Y, vehicle: thrown along the camera's heading: " + std::to_string(w.thrown.z) + " m/s");
        Check(r.maxRopes == 2, "Y, vehicle: the clips' web lines, a left and a right one, are held on it");
        Check(r.ropeFrames > 150, "Y, vehicle: the web is held from the first clip's line to the throw: " + std::to_string(r.ropeFrames) + " frames");
        Check(r.heldAfter == 0, "Y, vehicle: no web is held once it is thrown");
        std::printf("        lines at once (held and released) %d, on one hand %d; farthest a line ended from the vehicle %.2f m, lines out until frame %d; the vehicle flew to z %.1f\n", r.ropesAtOnce,
                    r.ropesOnHand, r.ropeWorst, r.ropeLast, w.vehicle.pos.z);
        Check(r.ropesAtOnce <= 2 && r.ropesOnHand <= 1, "Y, vehicle: one line per hand, two in all, held and let go together (" + std::to_string(r.ropesAtOnce) + ", " + std::to_string(r.ropesOnHand) + ")");
        Check(r.ropeWorst < 0.3f, "Y, vehicle: every line, let go ones too, ends on the vehicle through the throw and after it, however far it flies");
        Check(!r.states.empty() && r.states.back().first == "idle", "Y, vehicle: back in the ground idle");
    }
    {  // 3b. The same with a vehicle that has a body in the World's rays. NOT a test of the pinned line: in GTA a clip event's line that follows the
       // hand's web end (rope flags 0x01) cast its end ray, met the car and was pinned to the world there (live f05-20261013-120601: 10.6 m from the
       // car on the web, 74 m after the throw), which webropes.cpp's entity for a vehicle hit ended (live f05c-20261013-121542). In this rig no
       // line casts that ray (the scene passes with the entity switched off too): it only shows the body in the world changes nothing else.
        FloorWorld w;
        w.hasVehicle = true;
        w.solidVehicle = true;
        const Result r = Run(argv, w, {300, -1, 620});
        std::printf("        a vehicle with a body: farthest a line ended from its origin %.2f m; it flew to z %.1f\n", r.ropeWorst, w.vehicle.pos.z);
        Check(!r.threw, "Y, a vehicle with a body: no exception");
        Check(w.carryTakes == 1 && w.carryThrows == 1 && w.vehicle.pos.z > 100.0f, "Y, a vehicle with a body: taken once, thrown once, far");
        Check(r.ropeWorst < 2.7f, "Y, a vehicle with a body: the lines still end on the vehicle through the swing, the throw and after it");
    }
    {  // 6. The lines when GTA no longer lists the thrown ped (it died; HostWam loses the actor) while its ragdoll flies on: they still end on it, not where it was.
        FloorWorld w;
        w.hasPed = true;
        w.goneAfter = 12;
        const Result r = Run(argv, w, {300, 9, 620});
        std::printf("      ped thrown, GTA stops listing it %d frames after the release: lines until frame %d (the release in %d), farthest a line ended from the ped %.2f m\n", w.goneAfter, r.ropeLast,
                    w.releasedFrame, r.ropeWorst);
        Check(!r.threw && w.released, "ped gone from the list: thrown");
        Check(r.ropeLast > w.releasedFrame + w.goneAfter + 20, "ped gone from the list: the let-go lines are still out after it (until frame " + std::to_string(r.ropeLast) + ")");
        Check(r.ropeWorst < 0.5f, "ped gone from the list: the lines go on ending on it, none stays where it was");
    }
    // The thrown thing's flight from the release place with the launch velocity under gravity and the linear drag of its kind (throwaim.h), in MSM2 space: the nearest it comes to
    // `aim` (3 D) before it is under the floor.
    const auto flightMiss = [](const Vec3& from, const Vec3& v0, float drag, const Vec3& aim) {
        Vec3 p = from, v = v0;
        float best = 1e9f;
        for (int i = 0; i < 4 * 480 && p.y > -0.5f; ++i) {
            const float h = 1.0f / 480.0f;
            v = {v.x - drag * v.x * h, v.y - (drag * v.y + throwaim::kGravity) * h, v.z - drag * v.z * h};
            p = {p.x + v.x * h, p.y + v.y * h, p.z + v.z * h};
            best = std::fmin(best, std::sqrt((p.x - aim.x) * (p.x - aim.x) + (p.y - aim.y) * (p.y - aim.y) + (p.z - aim.z) * (p.z - aim.z)));
        }
        return best;
    };
    const auto hAngle = [](const Vec3& a, const Vec3& b) {
        const float la = std::sqrt(a.x * a.x + a.z * a.z), lb = std::sqrt(b.x * b.x + b.z * b.z);
        return la > 1e-4f && lb > 1e-4f ? std::acos(std::fmin(std::fmax((a.x * b.x + a.z * b.z) / (la * lb), -1.0f), 1.0f)) * 57.29578f : 180.0f;
    };
    // The throw's cases (the user, 2026-10-14: "the target doesn't get thrown where I am looking"; docs/log/claude-webthrow.md round two): the thing arrives at the aim point, the
    // first thing the camera's centre ray hits at least 15 m from the hero, else the point 40 m ahead along the camera's heading at chest height. Round one's rule (parallel to the
    // camera's heading, from the side of the circle) passes the aim point at the circle's radius, 2 .. 5 m.
    struct AimCase { const char* name; int kind; float camYaw, rx; int from, to; float wallZ; bool solid; float pedX; };
    const AimCase aimCases[] = {
        {"ped, camera still, nothing in view", 0, 0.0f, 0, 0, 0, 0.0f, false, 0.0f},
        {"vehicle, camera still, nothing in view", 1, 0.0f, 0, 0, 0, 0.0f, false, 0.0f},
        {"ped, camera at 34 degrees", 0, 0.6f, 0, 0, 0, 0.0f, false, 0.0f},
        {"vehicle, camera at -51 degrees", 1, -0.9f, 0, 0, 0, 0.0f, false, 0.0f},
        {"vehicle, camera at 126 degrees", 1, 2.2f, 0, 0, 0, 0.0f, false, 0.0f},
        {"ped, camera turned right during the spin", 0, 0.0f, 1.0f, 100, 170, 0.0f, false, 0.0f},
        {"ped, camera turned left during the whole hold", 0, 0.0f, -1.0f, 0, 190, 0.0f, false, 0.0f},
        {"vehicle, camera turned right during the spin", 1, 0.0f, 1.0f, 120, 220, 0.0f, false, 0.0f},
        {"vehicle, camera turned left during the whole hold", 1, 0.0f, -1.0f, 0, 280, 0.0f, false, 0.0f},
        {"ped, a wall 30 m ahead", 0, 0.0f, 0, 0, 0, 30.0f, false, 0.0f},
        {"vehicle, a wall 45 m ahead", 1, 0.0f, 0, 0, 0, 45.0f, false, 0.0f},
        {"vehicle with a body in the camera's line, a wall 30 m ahead", 1, 0.0f, 0, 0, 0, 30.0f, true, 0.0f},
        {"ped, a wall 8 m ahead (nearer than the minimum: the default point)", 0, 0.0f, 0, 0, 0, 8.0f, false, 0.0f},
        {"ped standing 3 m to the side, a wall 30 m ahead", 0, 0.0f, 0, 0, 0, 30.0f, false, 3.0f},
        {"ped, camera turned right by 27 degrees during the spin, a wall 22 m ahead", 0, 0.0f, 1.0f, 100, 118, 22.0f, false, 0.0f},
    };
    {  // throwaim::point: the vehicle the hero carries is looked through; another one in the line, and a wall, are the aim point
        FloorWorld w;
        w.hasVehicle = true, w.solidVehicle = true, w.wallZ = 60.0f;
        w.vehicle.pos = {0.0f, 1.2f, 20.0f};
        const Vec3 hero{0.0f, 0.0f, 0.0f};
        const throwaim::Point carried = throwaim::point(w, kCamera, hero, kVehicle), other = throwaim::point(w, kCamera, hero, 0);
        std::printf("      aim point looking through the carried vehicle: (%.1f %.1f %.1f) %d; with it solid: (%.1f %.1f %.1f) %d\n", carried.at.x, carried.at.y, carried.at.z, int(carried.hit), other.at.x, other.at.y, other.at.z,
                    int(other.hit));
        Check(carried.hit && std::fabs(carried.at.z - 60.0f) < 0.1f, "throwaim::point looks through the carried vehicle to the wall at 60 m");
        Check(other.hit && other.at.z > 17.0f && other.at.z < 18.5f, "throwaim::point stops at a vehicle that is not the carried one (its nearest face at 17.7 m)");
        w.vehicle.pos = {0.0f, 1.2f, 9.0f};  // nearer than the minimum distance: not an aim point; the default
        const throwaim::Point near = throwaim::point(w, kCamera, hero, 0);
        Check(!near.hit && std::fabs(near.at.z - throwaim::kDefaultDistance) < 0.1f, "throwaim::point: a vehicle 9 m ahead is nearer than the minimum distance: the default point");
    }
    {  // A person or a vehicle thrown at a person 25 m ahead, 1 m off the screen's centre (the aim's pick, OURS): the flight arrives at his chest.
        for (int kind = 0; kind < 2; ++kind) {
            FloorWorld w;
            (kind ? w.hasVehicle : w.hasPed) = true;
            w.addPed(20, {1.0f, 0.0f, 25.0f});
            Script sc{300, kind ? -1 : 9, 620};
            g_webThrowLog = {};
            const Result r = Run(argv, w, sc);
            const int at = kind ? w.thrownFrame : w.releasedFrame;
            const std::string n = std::string(kind ? "vehicle" : "ped") + " thrown at a person 25 m ahead, 1 m off the centre";
            if (!Check(!r.threw && at > 0, n + ": thrown")) continue;
            const WebThrowLog& log = g_webThrowLog;
            const Vec3 v = kind ? w.thrown : w.releaseVelocity, chest{1.0f, throwaim::kChestHeight, 25.0f};
            const float miss = flightMiss(log.from, v, kind ? throwaim::kVehicleDrag : throwaim::kPersonDrag, chest);
            std::printf("      %s: aim entity %d at (%.2f %.2f %.2f); the flight passes his chest at %.2f m (the plain point would be %.1f m from it)\n", n.c_str(), log.aimEntity, log.aim.x, log.aim.y, log.aim.z, miss,
                        std::hypot(throwaim::kDefaultDistance - 25.0f, 1.0f));
            Check(log.aimEntity == 20, n + ": the aim is the person");
            Check(miss < 1.0f, n + ": the flight passes his chest within 1 m");
        }
    }
    {  // throwaim::point: a person or a vehicle in the middle of the picture is an aim (OURS, throwaim.h; the lead's brief, round three)
        const Vec3 hero{0.0f, 0.0f, 0.0f};
        const auto show = [](const char* n, const throwaim::Point& p) { std::printf("      pick %s: aim (%.2f %.2f %.2f) entity %d ray %d\n", n, p.at.x, p.at.y, p.at.z, p.entity, int(p.hit)); };
        const auto leadAt = [](float speed, float drag, float x0, float z0, float vx) {  // the same lead, written out: two passes of flight time over the distance to the led point
            float x = x0;
            for (int i = 0; i < 2; ++i) {
                const float d = std::hypot(x, z0), t = drag > 0.0f ? -std::log(1.0f - drag * d / speed) / drag : d / speed;
                x = x0 + vx * t;
            }
            return x;
        };
        {
            FloorWorld w;
            w.addPed(20, {0.0f, 0.0f, 25.0f});
            const throwaim::Point p = throwaim::point(w, kCamera, hero, 0);
            show("a person 25 m ahead on the centre", p);
            Check(p.entity == 20 && !p.hit && std::fabs(p.at.x) < 0.01f && std::fabs(p.at.y - throwaim::kChestHeight) < 0.01f && std::fabs(p.at.z - 25.0f) < 0.01f, "pick: a person 25 m ahead on the screen's centre is the aim point, at his chest");
            FloorWorld a;
            a.addPed(20, {1.0f, 0.0f, 25.0f});
            const throwaim::Point pa = throwaim::point(a, kCamera, hero, 0);
            show("a person 25 m ahead, 1 m off the centre", pa);
            Check(pa.entity == 20 && std::fabs(pa.at.x - 1.0f) < 0.01f, "pick: a person 1 m off the centre (2 degrees from the ray) is picked");
            FloorWorld b;
            b.addPed(20, {4.0f, 0.0f, 25.0f});
            const throwaim::Point pb = throwaim::point(b, kCamera, hero, 0);
            show("a person 25 m ahead, 4 m off the centre", pb);
            Check(pb.entity == 0 && !pb.hit && std::fabs(pb.at.z - throwaim::kDefaultDistance) < 0.01f, "pick: a person 4 m off the centre (7.8 degrees) is not picked: the default point");
            FloorWorld c1;
            c1.addPed(20, {0.0f, 0.0f, 25.0f}), c1.wallZ = 40.0f;
            const throwaim::Point pc = throwaim::point(c1, kCamera, hero, 0);
            Check(pc.entity == 20, "pick: a person in the centre at 25 m wins over a wall behind him at 40 m");
            FloorWorld c2;
            c2.addPed(20, {0.0f, 0.0f, 25.0f}), c2.wallZ = 20.0f;
            const throwaim::Point pd = throwaim::point(c2, kCamera, hero, 0);
            show("a person at 25 m behind a wall at 20 m", pd);
            Check(pd.entity == 0 && pd.hit && std::fabs(pd.at.z - 20.0f) < 0.1f, "pick: a wall at 20 m is nearer than the person at 25 m: the ray's hit stays the aim point");
            FloorWorld d;
            d.addPed(20, {0.0f, 0.0f, 25.0f}, {}, true);
            d.addPed(21, {0.0f, 0.0f, 28.0f});
            d.extraPeds[1].ragdoll = true;
            d.addPed(22, {0.0f, 0.0f, 30.0f});
            d.extraPeds[2].visible = false;
            const throwaim::Point pe = throwaim::point(d, kCamera, hero, 0);
            Check(pe.entity == 0, "pick: a dead person, a ragdoll and one without a clear line are not aims");
            FloorWorld v1;
            v1.addPed(20, {0.0f, 0.0f, 25.0f});
            v1.extraPeds[0].visible = false;
            Check(throwaim::point(v1, kCamera, hero, 0).entity == 0 && throwaim::point(v1, kCamera, hero, 0, throwaim::kPersonSpeed, throwaim::kPersonDrag, 20).entity == 20,
                  "pick: a person without a clear line is not picked, but stays picked once he was (GTA's line of sight flickers frame to frame live)");
            FloorWorld v3;
            v3.addPed(20, {3.0f, 0.0f, 25.0f});  // 5.9 degrees off
            FloorWorld v4;
            v4.addPed(20, {5.0f, 0.0f, 25.0f});  // 9.8 degrees off
            Check(throwaim::point(v3, kCamera, hero, 0).entity == 0 && throwaim::point(v3, kCamera, hero, 0, throwaim::kPersonSpeed, throwaim::kPersonDrag, 20).entity == 20 &&
                      throwaim::point(v4, kCamera, hero, 0, throwaim::kPersonSpeed, throwaim::kPersonDrag, 20).entity == 0,
                  "pick: one 5.9 degrees off is picked only when he was the frame before (within twice the angle: the camera follows the hero's turn), 9.8 degrees off not even then");
            FloorWorld v2;
            v2.addVehicle(31, {0.0f, 0.7f, 30.0f}), v2.wallZ = 12.0f;
            Check(throwaim::point(v2, kCamera, hero, 0, throwaim::kVehicleSpeed, throwaim::kVehicleDrag, 31).entity == 31, "pick: the same for a vehicle behind a wall at 12 m");
            FloorWorld e;
            e.addPed(20, {0.0f, 0.0f, 5.0f});
            e.addPed(21, {0.0f, 0.0f, 70.0f});
            Check(throwaim::point(e, kCamera, hero, 0).entity == 0, "pick: 5 m (under the minimum) and 70 m (over the maximum) are not aims");
            FloorWorld f;
            f.addPed(20, {0.0f, 0.0f, 25.0f});
            Check(throwaim::point(f, kCamera, hero, 20).entity == 0, "pick: the person on the web is not an aim");
            FloorWorld g;
            g.addPed(20, {1.2f, 0.0f, 20.0f});  // 2.9 degrees from the ray
            g.addPed(21, {0.4f, 0.0f, 40.0f});  // 0.5 degrees
            const throwaim::Point pg = throwaim::point(g, kCamera, hero, 0);
            Check(pg.entity == 21, "pick: of two the one nearer the ray is picked (0.5 degrees against 2.9)");
            FloorWorld g2;
            g2.addPed(21, {0.4f, 0.0f, 40.0f});
            g2.addPed(20, {1.2f, 0.0f, 20.0f});
            Check(throwaim::point(g2, kCamera, hero, 0).entity == 21, "pick: the same with the nearer one listed first");
            {  // the usual view: the camera looks 13 degrees down, the person at 25 m is 12 degrees above the centre of the picture, still in it; at 35 degrees down he is out of it
                FloorWorld w2;
                w2.addPed(20, {0.5f, 0.0f, 25.0f});
                Mat4 down = kCamera;
                down.r[2] = {0.0f, -std::sin(0.2269f), std::cos(0.2269f), 0.0f};
                const throwaim::Point pdn = throwaim::point(w2, down, hero, 0);
                show("a person 25 m ahead, the camera 13 degrees down", pdn);
                Check(pdn.entity == 20, "pick: with the camera 13 degrees down (the usual view) a person at 25 m in the middle horizontally is picked");
                down.r[2] = {0.0f, -std::sin(0.61f), std::cos(0.61f), 0.0f};
                Check(throwaim::point(w2, down, hero, 0).entity == 0, "pick: with the camera 35 degrees down he is outside the picture (more than 25 degrees off the centre ray): not picked");
            }
            FloorWorld h;
            h.addPed(20, {0.0f, 0.0f, 25.0f}, {3.0f, 0.0f, 0.0f});
            const throwaim::Point ph = throwaim::point(h, kCamera, hero, 0);
            const float want = leadAt(throwaim::kPersonSpeed, throwaim::kPersonDrag, 0.0f, 25.0f, 3.0f);
            show("a person walking right at 3 m/s", ph);
            Check(ph.entity == 20 && std::fabs(ph.at.x - want) < 0.05f && want > 3.0f, "pick: a walking person is led by his velocity times the flight time (" + std::to_string(ph.at.x).substr(0, 4) + " m, expected " + std::to_string(want).substr(0, 4) + ")");
            const float carWant = leadAt(throwaim::kVehicleSpeed, throwaim::kVehicleDrag, 0.0f, 25.0f, 3.0f);
            const throwaim::Point pj = throwaim::point(h, kCamera, hero, 0, throwaim::kVehicleSpeed, throwaim::kVehicleDrag);
            Check(std::fabs(pj.at.x - carWant) < 0.05f && pj.at.x < ph.at.x - 1.0f, "pick: a vehicle's flight is shorter, the lead with it (" + std::to_string(pj.at.x).substr(0, 4) + " m)");
            FloorWorld k;
            k.addVehicle(31, {0.0f, 0.7f, 30.0f});
            const throwaim::Point pk = throwaim::point(k, kCamera, hero, 0);
            show("a vehicle 30 m ahead", pk);
            Check(pk.entity == 31 && std::fabs(pk.at.y - 0.7f) < 0.01f && std::fabs(pk.at.z - 30.0f) < 0.01f, "pick: a vehicle in the centre at 30 m is the aim point, at its box's centre");
            FloorWorld m;
            m.addVehicle(31, {0.0f, 0.7f, 30.0f}), m.wallZ = 12.0f;
            const throwaim::Point pm = throwaim::point(m, kCamera, hero, 0);
            Check(pm.entity == 0 && !pm.hit, "pick: a vehicle behind a wall at 12 m (a hit under the ray's minimum) has no clear line: not an aim, the default point");
            FloorWorld n;
            n.addVehicle(31, {0.0f, 0.7f, 30.0f}, {0.0f, 0.0f, 10.0f});
            const throwaim::Point pn = throwaim::point(n, kCamera, hero, 0, throwaim::kVehicleSpeed, throwaim::kVehicleDrag);
            Check(pn.entity == 31 && pn.at.z > 33.0f && pn.at.z < 34.5f, "pick: a vehicle driving away at 10 m/s is led by 10 m/s times its flight time (" + std::to_string(pn.at.z).substr(0, 5) + " m)");
        }
    }
    {  // WhipCarry::releaseHeading: the heading from the circle's release place to the aim point, where the place is the one whose tangent is that heading (OURS, whipcarry.h)
        const Vec3 o{1.0f, 0.0f, -2.0f};
        const Vec3 points[] = {{1.0f, 1.3f, 38.0f}, {31.0f, 1.3f, 20.0f}, {-40.0f, 1.3f, -30.0f}, {1.0f, 1.3f, -60.0f}, {-9.0f, 1.3f, 5.0f}};
        for (const float radius : {2.1f, 4.8f}) {
            float worst = 0.0f, gap = 0.0f;
            int iterations = 0;
            for (const Vec3& pt : points) {
                float residual = 0.0f;
                const Vec3 h = WhipCarry::releaseHeading(o, radius, pt, &iterations, &residual);
                const float a = WhipCarry::releaseBearing(h);
                const Vec3 place{o.x + radius * std::sin(a), 0.0f, o.z + radius * std::cos(a)};
                const Vec3 toPoint{pt.x - place.x, 0.0f, pt.z - place.z};
                worst = std::fmax(worst, hAngle(h, toPoint));  // 0 when the heading is the one from the place its tangent selects
                gap = std::fmax(gap, hAngle(h, {pt.x - o.x, 0.0f, pt.z - o.z}));
            }
            std::printf("      releaseHeading, radius %.1f: at most %.4f degrees between the heading and the one from its release place (last case %d iterations); %.1f degrees from the hero's own heading\n", radius, worst, iterations, gap);
            Check(worst < 0.05f, "releaseHeading, radius " + std::to_string(radius).substr(0, 3) + ": the heading is the one from the place whose tangent it is (within 0.05 degrees: float acos)");
            Check(gap > 2.0f, "releaseHeading, radius " + std::to_string(radius).substr(0, 3) + ": it differs from the hero's heading to the point (the rig works)");
        }
    }
    {  // WhipCarry's air-throw pull of a person (OURS, whipcarry.h; the user, 2026-10-22, on clip 20 v3: "the guy comes close too uniformly and too fast ... slow it down just a tiny bit"): its
       // duration from the gap (0.60 s at most, it was 0.40 s from any gap), its speed picking up over the first third and gliding in, on the live web end without a step.
        const auto pull = [](float gap, float endMoves, float* seconds, float* peakAt, float* peakRatio, float* lastTenth, float* worstStep) {
            WhipCarry c;
            c.line(true, 0.3f, 0.9f, {0.0f, -gap, 0.0f}, false, 6.2831853f);
            c.followEnd = true;
            c.attach({0.0f, -gap, 0.0f});
            Mat4 end{};
            end.r[0] = {1, 0, 0, 0}, end.r[1] = {0, 1, 0, 0}, end.r[2] = {0, 0, 1, 0};
            WhipCarry::In in;
            in.dt = 1.0f / 120.0f;
            in.hero.r[0] = {1, 0, 0, 0}, in.hero.r[1] = {0, 1, 0, 0}, in.hero.r[2] = {0, 0, 1, 0}, in.hero.r[3] = {0, 0, 0, 1};
            in.phase = 2;
            in.pullTime = 0.45f;
            in.webEnd = &end;
            float prev = gap, peak = 0.0f, t = 0.0f, mean = 0.0f;
            std::vector<float> speed;
            Vec3 prevPos = c.pos;
            *worstStep = 0.0f;
            for (int i = 0; i < 400 && c.stage == WhipCarry::Stage::Pull; ++i) {
                end.r[3] = {0.0f + float(i) * endMoves, 1.5f, 1.0f};  // the clip's web end drifts sideways at endMoves per frame
                c.step(in);
                t += in.dt;
                const float d = std::hypot(std::hypot(c.pos.x - end.r[3].x, c.pos.y - end.r[3].y), c.pos.z - end.r[3].z);
                speed.push_back((prev - d) / in.dt);
                prev = d;
                *worstStep = std::fmax(*worstStep, std::hypot(std::hypot(c.pos.x - prevPos.x, c.pos.y - prevPos.y), c.pos.z - prevPos.z));
                prevPos = c.pos;
                if (c.tPull >= c.pullLength) break;
            }
            *seconds = c.pullLength;
            size_t at = 0;
            for (size_t i = 0; i < speed.size(); ++i)
                if (speed[i] > peak) peak = speed[i], at = i;
            for (float v : speed) mean += v;
            mean /= float(speed.size());
            *peakAt = float(at) / float(speed.size()), *peakRatio = peak / mean;
            float last = 0.0f;
            for (size_t i = speed.size() - speed.size() / 10; i < speed.size(); ++i) last = std::fmax(last, speed[i]);
            *lastTenth = last / peak;
            (void)t;
        };
        for (const float gap : {8.0f, 25.0f, 40.0f, 80.0f}) {
            float seconds, peakAt, ratio, lastTenth, step;
            pull(gap, 0.0f, &seconds, &peakAt, &ratio, &lastTenth, &step);
            std::printf("      air throw pull from %.0f m: %.3f s, the peak %.2f times the mean at %.0f%% of the time, the last tenth of the time at most %.0f%% of the peak, the largest step %.2f m a 120th of a second\n", gap, seconds, ratio, peakAt * 100.0f, lastTenth * 100.0f, step);
            Check(seconds >= 0.35f && seconds <= 0.60f && (gap < 30.0f || seconds >= 0.5f), "air throw pull from " + std::to_string(int(gap)) + " m: " + std::to_string(seconds) + " s (0.35 .. 0.60, 0.5 and over from far)");
            Check(peakAt > 0.2f && peakAt < 0.45f && ratio > 1.6f && ratio < 2.4f, "air throw pull from " + std::to_string(int(gap)) + " m: it picks up (the peak " + std::to_string(ratio) + " times the mean at " + std::to_string(peakAt) + " of the time)");
            Check(lastTenth < 0.1f, "air throw pull from " + std::to_string(int(gap)) + " m: it glides in (the last tenth of the time at " + std::to_string(lastTenth) + " of the peak)");
        }
        float seconds, peakAt, ratio, lastTenth, step;
        pull(25.0f, 0.02f, &seconds, &peakAt, &ratio, &lastTenth, &step);
        const float most = 1.15f * (16.0f / 9.0f * 27.0f / seconds + 0.02f * 120.0f) / 120.0f;  // the ease's peak speed over a 27 m gap, and the web end's own, a 120th of a second
        Check(step < most, "air throw pull from 25 m with the web end moving: the largest step " + std::to_string(step) + " m a 120th of a second (under " + std::to_string(most) + ": the ease's peak and the end's own)");
        Check(WhipCarry::endPullEase(0.0f) == 0.0f && std::fabs(WhipCarry::endPullEase(1.0f) - 1.0f) < 1e-6f, "air throw pull: the ease runs from 0 to 1");
    }
    for (const AimCase& c : aimCases) {
        FloorWorld w;
        (c.kind ? w.hasVehicle : w.hasPed) = true;
        w.wallZ = c.wallZ, w.solidVehicle = c.solid;
        if (c.pedX != 0.0f) w.pedM.r[3].x = c.pedX;
        Script sc{300, c.kind ? -1 : 9, 620};
        sc.camYaw = c.camYaw, sc.lookRx = c.rx, sc.lookFrom = c.from, sc.lookTo = c.to;
        g_webThrowLog = {};
        const Result r = Run(argv, w, sc);
        const int at = c.kind ? w.thrownFrame : w.releasedFrame;
        const std::string n = c.name;
        if (!Check(!r.threw && at > 0 && size_t(at) < r.heroFwd.size(), n + ": thrown")) continue;
        const WebThrowLog& log = g_webThrowLog;
        // The release's step used the camera and the hero as the step before it left them.
        const Vec3 cam = r.camFwd[size_t(at) - 1], v = c.kind ? w.thrown : w.releaseVelocity, hero = r.heroPath[size_t(at) - 1];
        const Vec3 camFlat{cam.x, 0.0f, cam.z};
        const float cl = std::sqrt(camFlat.x * camFlat.x + camFlat.z * camFlat.z);
        // The expected aim point: the wall's hit on the camera's centre ray (the wall is at a z; the rig's camera is level at 1.7 m and 4 m behind the hero), else the default.
        const bool wallAhead = c.wallZ - hero.z >= throwaim::kMinDistance && std::fabs(camFlat.z) > 0.5f * cl && std::fabs(c.camYaw) < 1.0f;
        const float feet = hero.y - kPedOrigin;  // the hero's output position is his ped origin
        Vec3 want{hero.x + camFlat.x / cl * throwaim::kDefaultDistance, feet + throwaim::kChestHeight, hero.z + camFlat.z / cl * throwaim::kDefaultDistance};
        if (wallAhead) {
            const Vec3 camPos = r.camPos[size_t(at) - 1];
            const float t = (c.wallZ - camPos.z) / cam.z;
            want = {camPos.x + cam.x * t, camPos.y + cam.y * t, c.wallZ};
        }
        const float aimOff = std::sqrt((log.aim.x - want.x) * (log.aim.x - want.x) + (log.aim.y - want.y) * (log.aim.y - want.y) + (log.aim.z - want.z) * (log.aim.z - want.z));
        const Vec3 toAim{log.aim.x - log.from.x, 0.0f, log.aim.z - log.from.z};
        const float drag = c.kind ? throwaim::kVehicleDrag : throwaim::kPersonDrag;
        const float miss = flightMiss(log.from, v, drag, log.aim);
        // What round one's rule would have missed by: the release place's distance from the camera's line.
        const float side = std::fabs((log.from.x - hero.x) * camFlat.z / cl - (log.from.z - hero.z) * camFlat.x / cl);
        std::printf("      %s: released in frame %d; aim point (%.1f %.1f %.1f) %s, %.2f m from the expected; left from %.2f m beside the camera's line, %.1f deg off the aim point's heading; "
                    "pitch %.1f deg (reached %d) at %.1f m/s over %.1f m, rise %.1f; the flight passes the aim point at %.2f m; plan %d iterations, %.5f deg left\n",
                    c.name, at, log.aim.x, log.aim.y, log.aim.z, log.aimHit ? "from the ray" : "the default", aimOff, side, hAngle(v, toAim), log.pitchDeg, int(log.reached),
                    std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z), std::sqrt(toAim.x * toAim.x + toAim.z * toAim.z), log.aim.y - log.from.y, miss,
                    log.aimIterations, log.aimResidualDeg);
        Check(aimOff < 0.6f, n + ": the aim point is the camera ray's wall hit or the default point");
        Check(hAngle(v, toAim) < 0.5f, n + ": the launch heads from where it leaves to the aim point (within 0.5 degrees)");
        Check(miss < 1.0f, n + ": the flight passes the aim point within 1 m");
        if (c.camYaw == 0.0f && c.rx == 0.0f && c.pedX == 0.0f && !c.solid && c.wallZ == 0.0f)
            Check(side > 1.5f, n + ": (the rig works: it leaves from the side of the circle, where round one's parallel throw would have missed by that)");
        if (c.rx != 0.0f) Check(hAngle(cam, r.camFwd[60]) > 15.0f, n + ": the camera turned (the rig works)");
    }
    {  // 9. The hands (the user, 2026-10-14: "his hands sometimes move weird depending on where he was looking and where the target was"): in the spin the pose's right web end, the
       //    hand that holds the line, is on the thing's bearing about the hero, whichever way he faced when the move began; his facing never steps more than a turn a loop allows.
        const auto bearing = [](const Vec3& a, const Vec3& b) { return std::atan2(b.x - a.x, b.z - a.z) * 57.29578f; };
        const auto wrap = [](float a) { return std::fabs(a - 360.0f * std::floor((a + 180.0f) / 360.0f)); };
        const float heroYaws[] = {0.0f, 1.57f, 3.14f, -1.57f};
        for (const float hy : heroYaws) {
            for (int kind = 0; kind < 2; ++kind) {
                FloorWorld w;
                (kind ? w.hasVehicle : w.hasPed) = true;
                Script sc{300, kind ? -1 : 9, 620};
                sc.heroYaw = hy;
                const Result r = Run(argv, w, sc);
                const int at = kind ? w.thrownFrame : w.releasedFrame;
                const std::string n = std::string(kind ? "vehicle" : "ped") + ", the hero faces " + std::to_string(int(hy * 57.29578f)) + " degrees off the target at the start";
                if (!Check(!r.threw && at > 0, n + ": thrown")) continue;
                float worst = 0.0f, step = 0.0f;
                int rows = 0;
                for (size_t i = 1; i < r.arm.size(); ++i) {
                    const auto& a = r.arm[i];
                    step = std::fmax(step, wrap(std::atan2(a.fwd.x, a.fwd.z) * 57.29578f - std::atan2(r.arm[i - 1].fwd.x, r.arm[i - 1].fwd.z) * 57.29578f));
                    if (a.frame < at - 95 || a.frame > at - 40) continue;  // the spin: from the pull's end to the throw clip's start
                    ++rows;
                    worst = std::fmax(worst, wrap(bearing(a.hero, a.webEnd) - bearing(a.hero, a.thing)));
                }
                std::printf("      %s: the web end is at most %.1f degrees off the thing's bearing over %d spin frames; the hero's facing steps at most %.1f degrees a frame\n", n.c_str(), worst, rows, step);
                Check(rows > 20 && worst < 30.0f, n + ": the web end is on the thing's bearing through the spin (within 30 degrees)");
                Check(step < 40.0f, n + ": the hero's facing never steps more than 40 degrees in a frame");
            }
        }
    }
    if (std::getenv("WEBTHROW_FOREARM")) {  // the arm against the line it holds, by phase: forearm (shoulder to hand) against hand to thing, and the thing's bearing against the web end's
        for (int kind = 0; kind < 2; ++kind) {
            FloorWorld w;
            (kind ? w.hasVehicle : w.hasPed) = true;
            Script sc{300, kind ? -1 : 9, 620};
            const Result r = Run(argv, w, sc);
            const int at = kind ? w.thrownFrame : w.releasedFrame;
            const auto ang3 = [](const Vec3& a, const Vec3& b) {
                const float la = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z), lb = std::sqrt(b.x * b.x + b.y * b.y + b.z * b.z);
                return la > 1e-5f && lb > 1e-5f ? std::acos(std::fmin(std::fmax((a.x * b.x + a.y * b.y + a.z * b.z) / (la * lb), -1.0f), 1.0f)) * 57.29578f : 180.0f;
            };
            const auto bearing = [](const Vec3& a, const Vec3& b) { return std::atan2(b.x - a.x, b.z - a.z) * 57.29578f; };
            const auto wrap = [](float a) { return std::fabs(a - 360.0f * std::floor((a + 180.0f) / 360.0f)); };
            // The forearm is the pose's elbow -> wrist (MSM2's skeleton); the line is wrist -> thing. `base` is the clip's own: the forearm against wrist -> its web end (where MSM2's weapon sits).
            struct Acc { float sum = 0, worst = 0, bsum = 0, bworst = 0, base = 0, baseWorst = 0; int n = 0; } spin, thr;
            float stepMax = 0, thingStep = 0;
            const bool perFrame = std::getenv("WEBTHROW_FRAMES") != nullptr;
            for (size_t i = 1; i < r.arm.size(); ++i) {
                const auto& a = r.arm[i];
                stepMax = std::fmax(stepMax, wrap(std::atan2(a.fwd.x, a.fwd.z) * 57.29578f - std::atan2(r.arm[i - 1].fwd.x, r.arm[i - 1].fwd.z) * 57.29578f));
                if (a.frame >= at - 95 && a.frame <= at) thingStep = std::fmax(thingStep, wrap(bearing(a.hero, a.thing) - bearing(r.arm[i - 1].hero, r.arm[i - 1].thing)));
                Acc* acc = a.frame >= at - 95 && a.frame < at - 36 ? &spin : a.frame >= at - 36 && a.frame <= at ? &thr : nullptr;
                const Vec3 fore{a.wrist.x - a.elbow.x, a.wrist.y - a.elbow.y, a.wrist.z - a.elbow.z};
                const float f = ang3(fore, {a.thing.x - a.wrist.x, a.thing.y - a.wrist.y, a.thing.z - a.wrist.z});
                const float base = ang3(fore, {a.webEnd.x - a.wrist.x, a.webEnd.y - a.wrist.y, a.webEnd.z - a.wrist.z});
                if (perFrame && kind == 0 && a.frame >= at - 100 && a.frame <= at + 4) {
                    const auto yaw = [](const Vec3& d) { return std::atan2(d.x, d.z) * 57.29578f; };
                    const Vec3 t{a.thing.x - a.hero.x, 0, a.thing.z - a.hero.z}, e{a.webEnd.x - a.hero.x, 0, a.webEnd.z - a.hero.z}, wr{a.wrist.x - a.hero.x, 0, a.wrist.z - a.hero.z};
                    std::printf("    f%+4d hero %7.1f thing %7.1f (%.2f m, y %+.2f) webEnd %7.1f (%.2f m, y %+.2f) wrist %7.1f (%.2f m) forearm-to-thing %6.1f forearm-to-webEnd %6.1f\n", a.frame - at, yaw(a.fwd), yaw(t),
                                std::sqrt(t.x * t.x + t.z * t.z), a.thing.y - a.hero.y, yaw(e), std::sqrt(e.x * e.x + e.z * e.z), a.webEnd.y - a.hero.y, yaw(wr), std::sqrt(wr.x * wr.x + wr.z * wr.z), f, base);
                }
                if (std::getenv("WEBTHROW_LOCAL") && kind == 0 && a.frame >= at - 40 && a.frame <= at + 4) {  // the arm in the hero's frame (x his +x, z his facing)
                    const auto loc = [&](const Vec3& p) {
                        const float dx = p.x - a.hero.x, dz = p.z - a.hero.z;
                        return Vec3{dx * a.fwd.z - dz * a.fwd.x, p.y - a.hero.y, dx * a.fwd.x + dz * a.fwd.z};
                    };
                    const Vec3 e = loc(a.elbow), w = loc(a.wrist), we = loc(a.webEnd), t = loc(a.thing);
                    std::printf("    L%+4d elbow (%+.2f %+.2f %+.2f) wrist (%+.2f %+.2f %+.2f) webEnd (%+.2f %+.2f %+.2f) thing (%+.2f %+.2f %+.2f) fore-thing %.0f\n", a.frame - at, e.x, e.y, e.z, w.x, w.y, w.z, we.x, we.y, we.z, t.x, t.y, t.z, f);
                }
                if (!acc) continue;
                const float b = wrap(bearing(a.hero, a.thing) - bearing(a.hero, a.webEnd));
                ++acc->n, acc->sum += f, acc->worst = std::fmax(acc->worst, f), acc->bsum += b, acc->bworst = std::fmax(acc->bworst, b), acc->base += base, acc->baseWorst = std::fmax(acc->baseWorst, base);
            }
            std::printf("  FOREARM %s%s: spin %d frames forearm-to-line mean %.1f max %.1f (the clip's own, to its web end: mean %.1f max %.1f), thing-to-web-end bearing mean %.1f max %.1f; "
                        "throw %d frames forearm-to-line mean %.1f max %.1f (clip's own %.1f / %.1f), bearing mean %.1f max %.1f; "
                        "the hero's facing steps at most %.1f deg a frame, the thing's bearing %.1f\n", kind ? "vehicle" : "ped", "", spin.n, spin.sum / std::max(spin.n, 1), spin.worst, spin.base / std::max(spin.n, 1), spin.baseWorst,
                        spin.bsum / std::max(spin.n, 1), spin.bworst, thr.n, thr.sum / std::max(thr.n, 1), thr.worst, thr.base / std::max(thr.n, 1), thr.baseWorst, thr.bsum / std::max(thr.n, 1), thr.bworst, stepMax, thingStep);
        }
    }
    if (std::getenv("WEBTHROW_ARM")) {  // the arm against the carried thing, per frame (a measurement)
        for (int kind = 0; kind < 2; ++kind) {
            FloorWorld w;
            (kind ? w.hasVehicle : w.hasPed) = true;
            Script sc{300, kind ? -1 : 9, 620};
            sc.heroYaw = std::getenv("WEBTHROW_HERO") ? float(std::atof(std::getenv("WEBTHROW_HERO"))) : 0.0f;
            sc.camYaw = std::getenv("WEBTHROW_YAW") ? float(std::atof(std::getenv("WEBTHROW_YAW"))) : 0.0f;
            const Result r = Run(argv, w, sc);
            std::printf("  ARM %s (frame, hero yaw, bearing of the thing / the web end / the hand from the hero [deg], distance thing / web end, hand-to-thing minus hand-to-web-end angle)\n", kind ? "vehicle" : "ped");
            const auto yaw = [](const Vec3& d) { return std::atan2(d.x, d.z) * 57.29578f; };
            const auto wrap = [](float a) { return a - 360.0f * std::floor((a + 180.0f) / 360.0f); };
            for (size_t i = 0; i < r.arm.size(); i += 6) {
                const auto& a = r.arm[i];
                const Vec3 t{a.thing.x - a.hero.x, 0, a.thing.z - a.hero.z}, e{a.webEnd.x - a.hero.x, 0, a.webEnd.z - a.hero.z}, h{a.hand.x - a.hero.x, 0, a.hand.z - a.hero.z};
                std::printf("    %4d  hero %7.1f  thing %7.1f  webEnd %7.1f  hand %7.1f  dist %.2f / %.2f  clip root %+.1f deg/frame, hero turned %+.1f\n", a.frame, yaw(a.fwd), yaw(t), yaw(e), yaw(h), std::sqrt(t.x * t.x + t.z * t.z),
                            std::sqrt(e.x * e.x + e.z * e.z), a.clipYaw, i ? wrap(yaw(a.fwd) - yaw(r.arm[i - 1].fwd)) / float(a.frame - r.arm[i - 1].frame) : 0.0f);
            }
        }
    }
    {  // 4. Y tapped at the vehicle: the hold is cut short.
        FloorWorld w;
        w.hasVehicle = true;
        const Result r = Run(argv, w, {6, -1, 300});
        show("Y tapped, a vehicle 8 m ahead", r, w);
        Check(!r.threw, "Y tapped, vehicle: no exception");
        Check(r.whipFrames > 0 && r.whipFrames < 90 && r.states.size() == 3, "Y tapped, vehicle: the state starts once and ends itself inside the hold: " + std::to_string(r.whipFrames) + " frames");
        Check(w.carryTakes == 0 && w.carryThrows == 0 && w.carryMoves == 0, "Y tapped, vehicle: nothing is taken, moved or thrown");
        Check(r.heldAfter == 0, "Y tapped, vehicle: no web is left held");
    }
    {  // 5. Y held with nothing in view; and a vehicle in view with no button at all (the ground states ask the hook every frame).
        FloorWorld w;
        const Result r = Run(argv, w, {120, -1, 300});
        show("Y held, nothing in view", r, w);
        Check(!r.threw && r.whipFrames == 0 && r.frames("web_line_fire") == 0, "nothing in view: no line fire and no web throw");
        FloorWorld v;
        v.hasVehicle = true;
        const Result n = Run(argv, v, {0, -1, 300});
        show("no button, a vehicle 8 m ahead", n, v);
        Check(!n.threw && n.whipFrames == 0 && n.states.size() == 1, "a vehicle in view without a press: nothing starts");
    }
    {  // 6. [ours] Y held on a vehicle from the air (the user, 2026-10-15: "when I do that in the air, lets say I jump off a ledge and then do the swing thing, it should play it mid air,
       //    frozen for a moment"): the air states ask the same hook as the ground ones. Free fall from 30 / 60 m (Y at frame 60: about 25 / 55 m up); the vehicle is on the floor 8 m
       //    ahead. The hero hangs through web_whip (his height does not change), the vehicle is pulled up to him, and he falls on from there: no landing state between.
        for (const float start : {30.0f, 60.0f}) {
            FloorWorld w;
            w.hasVehicle = true;
            Script sc{300, -1, 900};
            sc.startHeight = start;
            const Result r = Run(argv, w, sc);
            const std::string name = "Y held on a vehicle in free fall from " + std::to_string(int(start)) + " m";
            show(name.c_str(), r, w);
            Check(!r.threw && r.after("fall", "web_whip") && r.after("web_whip", "fall"), name + ": the fall, the web throw, then the fall again: " + r.sequence());
            float lo = 1e9f, hi = -1e9f, thingMin = 1e9f;
            size_t frame = 0;
            for (const auto& [n, f] : r.states) {
                if (n == "web_whip")
                    for (size_t i = frame; i < frame + size_t(f); ++i) lo = std::fmin(lo, r.heroPath[i].y), hi = std::fmax(hi, r.heroPath[i].y), thingMin = std::fmin(thingMin, std::fabs(r.thingPath[i].y - r.heroPath[i].y));
                frame += size_t(f);
            }
            Check(hi - lo < 0.02f, name + ": the hero's height holds through the web throw (" + std::to_string(hi - lo) + " m of change)");
            Check(thingMin < 2.0f, name + ": the vehicle is pulled up to his height (" + std::to_string(thingMin) + " m off at the nearest)");
            Check(w.carryTakes == 1 && w.carryThrows == 1, name + ": taken once, thrown once");
            Check(r.frames("jump_land_idle") > 0 && !r.states.empty() && r.states.back().first == "idle", name + ": he lands after the fall and ends in the ground idle");
            // [ours] MSM2's air throw (webwhip.cpp kAir*): the air's line fire, pull and throw classes, none of the ground's; without them in the bake the ground's stay.
            std::ifstream clips(std::string(argv[2]) + "/peter_clips.tsv");
            bool bakedAir = false;
            for (std::string line; std::getline(clips, line);) bakedAir = bakedAir || line.rfind("ee1c4784", 0) == 0;
            const auto played = [&](uint32_t cls) { return std::find(r.whipClasses.begin(), r.whipClasses.end(), cls) != r.whipClasses.end(); };
            if (bakedAir) Check(played(0xf48fd357) && played(0x367f6001) && played(0xee1c4784) && !played(0xc4e9885e) && !played(0x39908058) && !played(0x74e2cb33) && !played(0x5f20b9f2),
                                name + ": the air's line fire, pull and throw, no ground class and no spin");
            else Check(!played(0xee1c4784), name + ": without the air classes in the bake the ground's stay (SKIP: " + std::string(argv[2]) + " has no WebSling_ThrowDown)");
        }
    }
    {  // 7. [ours] The pull of a far vehicle (the user, 2026-10-15: "i cant really do it on helis ... they're so high up"; 2026-10-22: "for heli, it coming closer is way too boring and
       //    same-y. you put a web on it and it just moves in a straight line towards trevor at like 10 meters per second or whaetever, it feels bad"). The hero on the ground, a vehicle `up` m
       //    above the floor and `ahead` m ahead (a helicopter's box: half 9.3 m, 2 m high, the Maverick's as the live game answers; a car's: half 2.3 m, 0.7 m). Whipcarry.h: a jerk (the drop starts at 2.5 mean speeds), a
       //    pendulum fall and a late reel-in, sweeping round him, in under a second from 60 m on; the thing leans toward him and swings back, a helicopter's tail swings, a car tumbles; before the
       //    jerk the line strains. Per frame, with `trace` (argv[5]): the thing's place seen from the hero and its speed.
        struct Case {
            float up, ahead, half, halfHeight;
            bool aircraft;
            const char* what;
        };
        for (const Case c : {Case{10.0f, 20.0f, 9.3f, 2.0f, true, "helicopter"}, Case{30.0f, 30.0f, 9.3f, 2.0f, true, "helicopter"}, Case{60.0f, 60.0f, 9.3f, 2.0f, true, "helicopter"}, Case{60.0f, 80.0f, 9.3f, 2.0f, true, "helicopter"},
                             Case{100.0f, 120.0f, 9.3f, 2.0f, true, "helicopter"}, Case{0.7f, 50.0f, 2.3f, 0.7f, false, "car"}, Case{0.7f, 10.0f, 2.3f, 0.7f, false, "car"}}) {
            FloorWorld w;
            w.hasVehicle = true;
            w.vehicle = {World::Carryable::Kind::Vehicle, c.half, c.halfHeight, {0.0f, c.up, c.ahead}, c.aircraft};
            Script sc{300, -1, 1100};
            const Result r = Run(argv, w, sc);
            const std::string name = std::string("Y held on a ") + c.what + " " + std::to_string(int(c.up)) + " m up, " + std::to_string(int(c.ahead)) + " m ahead";
            show(name.c_str(), r, w);
            size_t first = 0, whip = 0, frame = 0;
            for (const auto& [n, f] : r.states) {
                if (n == "web_whip") whip = frame, first = frame + size_t(f);
                frame += size_t(f);
            }
            const Vec3 start{0.0f, c.up, c.ahead};
            const auto rel = [&](size_t i) { return Vec3{r.thingPath[i].x - r.heroPath[i].x, r.thingPath[i].y - r.heroPath[i].y, r.thingPath[i].z - r.heroPath[i].z}; };
            const auto dist = [](const Vec3& d) { return std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z); };
            int moveFrom = -1, arrive = -1;
            for (size_t i = whip; i < first; ++i) {
                if (moveFrom < 0 && dist(Vec3{r.thingPath[i].x - start.x, r.thingPath[i].y - start.y, r.thingPath[i].z - start.z}) > 0.05f) moveFrom = int(i - whip);
                // The orbit holds its radius and height: the pull is over at the first frame after it started that neither changes by 0.15 m in a frame.
                if (moveFrom >= 0 && arrive < 0 && i > whip + size_t(moveFrom) + 4) {
                    const Vec3 a = rel(i), b = rel(i - 1);
                    if (std::fabs(std::hypot(a.x, a.z) - std::hypot(b.x, b.z)) < 0.15f && std::fabs(a.y - b.y) < 0.15f) arrive = int(i - whip);
                }
            }
            const float seconds = moveFrom >= 0 && arrive >= 0 ? float(arrive - moveFrom) / 60.0f : -1.0f;
            // The path: the speed of every frame of the pull, the largest step, the widest bow off the chord from the start to the arrival, the flattest stretch of the speed
            // (a constant-speed segment), whether the distance to him ever grew.
            float maxSpeed = 0.0f, bow = 0.0f, grew = 0.0f;
            float flattest = 99.0f;
            std::vector<float> speeds;
            if (moveFrom >= 0 && arrive > moveFrom) {
                const Vec3 p0 = r.thingPath[whip + size_t(moveFrom) - 1], p1 = r.thingPath[whip + size_t(arrive)];
                const Vec3 ch{p1.x - p0.x, p1.y - p0.y, p1.z - p0.z};
                const float cl = dist(ch);
                for (int k = moveFrom; k <= arrive; ++k) {
                    const size_t i = whip + size_t(k);
                    const Vec3 st{r.thingPath[i].x - r.thingPath[i - 1].x, r.thingPath[i].y - r.thingPath[i - 1].y, r.thingPath[i].z - r.thingPath[i - 1].z};
                    speeds.push_back(dist(st) * 60.0f);
                    maxSpeed = std::fmax(maxSpeed, speeds.back());
                    const Vec3 q{r.thingPath[i].x - p0.x, r.thingPath[i].y - p0.y, r.thingPath[i].z - p0.z};
                    const Vec3 cr{q.y * ch.z - q.z * ch.y, q.z * ch.x - q.x * ch.z, q.x * ch.y - q.y * ch.x};
                    bow = std::fmax(bow, cl > 1e-3f ? dist(cr) / cl : 0.0f);
                    if (k > moveFrom) grew = std::fmax(grew, dist(rel(i)) - dist(rel(i - 1)));
                }
                // The flattest stretch: of every 15 frames (0.25 s) of the pull, the largest speed over the smallest; a constant speed is a ratio near 1.
                flattest = 1e9f;
                for (size_t k = 0; k + 15 <= speeds.size(); ++k) {
                    const auto [lo, hi] = std::minmax_element(speeds.begin() + long(k), speeds.begin() + long(k) + 15);
                    flattest = std::fmin(flattest, *hi / std::fmax(*lo, 1e-3f));
                }
            }
            std::printf("      pull from frame +%d to +%d of web_whip: %.2f s, fastest %.0f m/s (%.1f m a frame), %.1f m off the chord at the widest, flattest 15 frames: top speed %.2f times the lowest, distance grew by at most %.3f m\n",
                        moveFrom, arrive, seconds, maxSpeed, maxSpeed / 60.0f, bow, flattest, grew);
            if (argc > 5) {
                std::printf("        speed m/s per frame:");
                for (const float v : speeds) std::printf(" %.0f", v);
                std::printf("\n        place seen from him (horizontal distance, height, bearing deg) every 3rd frame:");
                for (int k = moveFrom; k <= arrive + 6; k += 3) {
                    const Vec3 d = rel(whip + size_t(k));
                    std::printf(" (%.1f %.1f %.0f)", std::hypot(d.x, d.z), d.y, std::atan2(d.x, d.z) * 57.29578f);
                }
                std::printf("\n");
            }
            Check(!r.threw && whip > 0, name + ": the web throw starts");
            const float away = std::hypot(c.up, c.ahead);
            const bool far = away > 55.0f;
            Check(far ? seconds >= 0.45f && seconds < (away < 110.0f ? 1.0f : 1.2f) : seconds >= 0.3f && seconds <= 1.1f,
                  name + ": from the jerk to the arrival " + std::to_string(seconds) + " s" + (far ? (away < 110.0f ? " (under a second)" : " (under 1.2 s)") : ""));
            Check(maxSpeed / 60.0f < 6.0f, name + ": at most 6 m a frame (360 m/s): " + std::to_string(maxSpeed / 60.0f));
            if (far) {
                Check(flattest > 1.15f, name + ": no constant-speed segment (in the flattest 0.25 s the top speed is " + std::to_string(flattest) + " times the lowest)");
                Check(bow > 0.05f * std::hypot(c.up, c.ahead), name + ": it comes in along a curve (" + std::to_string(bow) + " m off the chord)");
            }
            Check(grew < 0.05f, name + ": the distance to him only shrinks");
            Check(w.carryTakes == 1 && w.carryThrows == 1, name + ": taken once, thrown once");
            // The reaction: the lean the world was given in each frame. The line's strain before the jerk (a tremor, growing), the jerk's lean toward him and the swing back, the tail
            // swing of an aircraft, the tumble of a car.
            const int jerkFrame = int(whip) + moveFrom;
            float strainEarly = 0.0f, strainLate = 0.0f, leanMax = 0.0f, turnMax = 0.0f, tumble = 0.0f, firstLean = 0.0f, toward = 1.0f;
            for (const FloorWorld::Reaction& re : w.reactions) {
                if (re.frame < jerkFrame - 60 && re.frame >= jerkFrame - 100) strainEarly = std::fmax(strainEarly, std::fabs(re.lean));
                if (re.frame < jerkFrame && re.frame >= jerkFrame - 20) strainLate = std::fmax(strainLate, std::fabs(re.lean));
                if (re.frame >= jerkFrame && re.frame <= jerkFrame + arrive - moveFrom) {
                    leanMax = std::fmax(leanMax, std::fabs(re.lean)), turnMax = std::fmax(turnMax, std::fabs(re.turn));
                    tumble += re.lean / 60.0f;
                    if (firstLean == 0.0f) firstLean = re.lean;
                    if (re.toward.z * (r.heroPath[size_t(re.frame)].z - r.thingPath[size_t(re.frame)].z) + re.toward.x * (r.heroPath[size_t(re.frame)].x - r.thingPath[size_t(re.frame)].x) < 0.0f) toward = -1.0f;
                }
            }
            std::printf("      reaction: strain %.2f -> %.2f rad/s, in the pull the lean at most %.1f rad/s (first %+.1f, over it %.2f rad), tail swing at most %.1f rad/s\n", strainEarly, strainLate, leanMax, firstLean,
                        tumble, turnMax);
            Check(strainLate > 0.2f && strainLate > strainEarly, name + ": the line strains before the jerk, more and more (" + std::to_string(strainEarly) + " -> " + std::to_string(strainLate) + " rad/s)");
            Check(leanMax > 3.0f && firstLean > 0.0f && toward > 0.0f, name + ": the jerk leans it toward him (" + std::to_string(leanMax) + " rad/s)");
            if (c.aircraft) {
                Check(turnMax > 2.0f && std::fabs(tumble) < 0.3f, name + ": its tail swings (" + std::to_string(turnMax) + " rad/s) and it comes back upright (" + std::to_string(tumble) + " rad over the pull)");
            } else {
                Check(tumble > 6.0f && tumble < 10.0f && turnMax == 0.0f, name + ": it tumbles end over end (" + std::to_string(tumble) + " rad over the pull, about 1.25 turns)");
            }
            // [ours] The camera (grabcam.h): from the state's entry to the vehicle's release, Trevor and the vehicle are in the picture, the camera never steps more than the
            // follow camera's own worst (MSM2's yank: 1.32 m a frame), and nothing comes through the lens.
            if (whip > 0) {
                const CameraSeen seen = SeenFrom(r, whip);
                // Who gets the camera (grabcam.h wanted): an aircraft, and a car from 25 m; a nearer car keeps the follow camera, which never leaves 4.6 m from him.
                if (c.aircraft || away >= 25.0f) Check(seen.farthest > 8.0f, name + ": the grab camera is on (" + std::to_string(seen.farthest) + " m from him at most)");
                else Check(seen.farthest < 5.0f && seen.maxStep < 0.1f, name + ": the follow camera stays (" + std::to_string(seen.farthest) + " m from him at most, step " + std::to_string(seen.maxStep) + " m)");
                std::printf("      camera: to the release (frame +%d): both in the picture on %.1f %% of the frames (Trevor %.1f %%, the vehicle %.1f %%), longest stretch without the vehicle %d frames; the camera %.1f .. %.1f m from him, "
                            "largest step %.2f m and %.2f deg a frame, lens %.0f .. %.0f deg, he is at least %.1f %% of the picture's height\n",
                            seen.release, 100.0f * seen.both, 100.0f * seen.hero, 100.0f * seen.thing, seen.longestMiss, seen.nearest, seen.farthest, seen.maxStep, seen.maxTurn, seen.minFov, seen.maxFov, 100.0f * seen.minHeroSize);
                if (far) {
                    // The rig's camera is not aimed at the vehicle at the press (the player's is, by the stick: the blend in starts from it), so the first 0.7 s of the blend are not held to it.
                    Check(seen.both >= 0.85f, name + ": Trevor and the vehicle are both in the picture on " + std::to_string(100.0f * seen.both) + " % of the frames to the release");
                    Check(seen.missAfterBlend == 0, name + ": from the blend in's end to the release the vehicle is never out of the picture (" + std::to_string(seen.missAfterBlend) + " frames)");
                    Check(seen.backStep < 1.3f && seen.backTurn < 3.0f && seen.backEnd < 8.0f, name + ": the camera goes back to the player's smoothly after the throw (at most " + std::to_string(seen.backStep) + " m and " + std::to_string(seen.backTurn) +
                                                                                                    " deg a frame, " + std::to_string(seen.backEnd) + " m from him 3 s after the release)");
                    Check(seen.after21 >= 0.9f * seen.atRelease && seen.after60 <= 0.6f * seen.atRelease && seen.after150 <= 0.5f * seen.atRelease,
                          name + ": the camera holds for the flight's first third of a second (" + std::to_string(seen.after21) + " of " + std::to_string(seen.atRelease) + " m), is on its way back after a second (" +
                              std::to_string(seen.after60) + " m) and has come back by 2.5 s (" + std::to_string(seen.after150) + " m)");
                    Check(seen.minHeroSize >= 0.06f, name + ": Trevor is at least 6 % of the picture's height (" + std::to_string(100.0f * seen.minHeroSize) + " %)");
                    Check(seen.maxStep < 1.3f && seen.maxTurn < 2.5f, name + ": no camera snap (" + std::to_string(seen.maxStep) + " m, " + std::to_string(seen.maxTurn) + " deg a frame)");
                }
            }
        }
    }
    {  // 7c. [ours] The player's right stick turns the grab camera about him (grabcam.h kTurnRate 40 deg/s, at most 25 deg off the helicopter's bearing) and the throw goes where it looks (throwaim.h:
       //     the shown camera): held to the right through the pull and the spin the thrown helicopter leaves 15 .. 35 degrees to the right of where it leaves without the stick.
        const auto thrownHeading = [&](float rx) {
            FloorWorld w;
            w.hasVehicle = true;
            w.vehicle = {World::Carryable::Kind::Vehicle, 9.3f, 2.0f, {0.0f, 60.0f, 80.0f}, true};
            Script sc{300, -1, 1100};
            sc.lookRx = rx, sc.lookFrom = 60, sc.lookTo = 260;
            const Result r = Run(argv, w, sc);
            Check(!r.threw && w.carryThrows == 1, std::string("heli 60 m up, 80 ahead, stick ") + std::to_string(rx) + ": thrown once");
            if (std::getenv("GRABCAM_TRACE")) {
                const size_t at = size_t(w.thrownFrame);
                const Vec3 f = r.camFwd[at - 1];
                std::printf("          stick %.0f: thrown at frame %zu, camera heading %.1f deg, hero heading %.1f, aim %.1f %.1f %.1f\n", rx, at, std::atan2(f.x, f.z) * 57.29578f, std::atan2(r.heroFwd[at - 1].x, r.heroFwd[at - 1].z) * 57.29578f, g_webThrowLog.aim.x, g_webThrowLog.aim.y, g_webThrowLog.aim.z);
            }
            return std::atan2(w.thrown.x, w.thrown.z) * 57.29578f;
        };
        const float straight = thrownHeading(0.0f), right = thrownHeading(1.0f), left = thrownHeading(-1.0f);
        std::printf("      thrown heading (deg from +z, x toward +): stick 0 %.1f, right %.1f, left %.1f\n", straight, right, left);
        // MSM2's yaw atan2(x, z) falls as the camera turns right (the world's +x is to the left of +z here), so a stick to the right throws toward -x.
        Check(straight - right > 12.0f && straight - right < 35.0f && left - straight > 12.0f && left - straight < 35.0f,
              "the right stick turns the throw with the camera: right " + std::to_string(straight - right) + " deg, left " + std::to_string(left - straight) + " deg off the unturned throw");
    }
    std::printf("webthrow_host: %s\n", g_fails ? "FAIL" : "PASS");
    return g_fails ? 1 : 0;
}
