// The hosted melee move's manager (gta/plugin/src/msm2host/melee_manager.cpp, the glue HostMeleeSynced's AddManager / ManagerMotion / ... call) over
// the bot host without a game: the real SyncedAnimManagerGame (HostSyncedAnim) with Peter's hero graph and a GTA ped as the guest (HostEnemies over
// a fake world). Starts a synced move on a ped the way vf25 does (the hero's class requested, the component from the Prius, the hero's Start), then
// runs frames in the host's order (the manager's tick before the bot's frame) and checks against the manager's own image:
//   create   the participants (hero, the ped), their clip classes, the anchor settings the Prius gave (kind 1, mode 2, as the recorded move's), the
//            ped's preview actor (the guest class requested on a private graph: the ped itself untouched)
//   motion   the hero's motion MeleeManager::motion returns is the manager's record (+0x318) every frame, and the facing its output
//   join     the ped joins when its synced reaction starts (the bot's phase), and from then on the ped the world holds is the manager's placed
//            transform (the guest record's xformCopy +0x1e8) bit for bit, every frame until the reaction ends
//   stand-in the old guest-anchored alignment is gone: MeleeGuests has no anchor() (this file does not compile against one)
//   modifier SAAMFixedDistance (CarryUp's anchor modifier) added through the factory's Prius: the component list, handles, per-frame update, init and the solve's last step
//            end to end on the same move (the anchor is the guest locator's plus the scaled root travel; enabled while the hero's flags bit 3 was set)
//   finisher the finishers Kill_v23 and Kill_v13 from the start poses of MSM2's take (dev/finisher-feel-3: frames 9410 and 7718) with the manager as the
//            finisher builds it (the HeroStateType's default image: anchor kind 1, mode 2), the hero moved through the real mover (HostMover, hero_mover.tmv, a flat
//            floor) with the state's gravity events (mover flags, GuestFlags, Detach), against the take's hero and target positions frame by frame
//   events   the SetAnchorType events of the hero clip reach the manager's handler (0x36a0cf0); their enum fields are the enumerators' values
//   melee_manager_host <anim graph dir> <MSM2 install> <react_hunter.twam> <hero_mover.tmv> [-v]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "enemy.h"
#include "msm2/hit_pause.h"
#include "msm2/wam_graph.h"
#include "melee_manager.h"
#include "mover.h"
#include "mxcsr.h"
#include "surface.h"
#include "swing_anim_graph.h"
#include "syncanim_host.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

struct FakeWorld final : World {
    struct Ped {
        Mat4 m{};
        bool taken = false, released = false, ragdoll = false;
        Vec3 velocity{};
        int hits = 0;
    };
    std::map<int, Ped> ped;
    // The phases the bot host sends the ped's clip, in order (a new play, then one per frame).
    std::vector<float> phases;
    struct Sink final : ClipSink {
        std::vector<float>& out;
        explicit Sink(std::vector<float>& o) : out(o) {}
        void play(const char*, const char*, float, float, int, float) override {}
        void playBlend(const std::string (&)[3], const std::string (&)[3], const float (&)[3], const float (&ph)[3], float, float, int) override {
            out.push_back(ph[0]);
        }
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&ph)[3]) override { out.push_back(ph[0]); }
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };
    void hitPed(const PedHit& h) override { ++ped[h.entity].hits; }
    void takePed(int p) override { ped[p].taken = true; }
    Mat4 pedMatrix(int p) override { return ped[p].m; }
    void placePed(int p, const Mat4& m) override { ped[p].m = m; }
    std::unique_ptr<ClipSink> pedClips(int) override { return std::make_unique<Sink>(phases); }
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
    // floor: run_host's half space y < 0 for the real mover (melee_land_host's Floor), the ground the finishers' mover probes find.
    bool floor = false;
    bool sweep(Vec3 a, Vec3 b, float r, RayHit& hit) override {
        if (!floor) return ray(a, b, hit);
        if (!(a.y >= r) || !(b.y <= r) || a.y == b.y) return false;
        const float t = (a.y - r) / (a.y - b.y);
        hit = {};
        hit.pos = {a.x + t * (b.x - a.x), 0.0f, a.z + t * (b.z - a.z)};
        hit.normal = {0.0f, 1.0f, 0.0f};
        hit.dist = t * std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y) + (b.z - a.z) * (b.z - a.z));
        return true;
    }
    bool capsuleCast(Vec3 a, Vec3 b, float r, Vec3 move, RayHit& hit) override {
        if (!floor) return false;
        const Vec3 low = a.y < b.y ? a : b;
        const float gap = low.y - r;
        if (gap < -1e-5f || (gap > 0.0f ? !(move.y < -gap) : !(move.y < 0.0f))) return false;
        const float s = gap > 0.0f ? gap / -move.y : 0.0f;
        hit = {};
        hit.pos = {low.x + s * move.x, 0.0f, low.z + s * move.z};
        hit.normal = {0.0f, 1.0f, 0.0f};
        hit.dist = s * std::sqrt(move.x * move.x + move.y * move.y + move.z * move.z);
        return true;
    }
    void overlap(Vec3 c, float r, std::vector<RayHit>& out) override {
        out.clear();
        if (!floor || !(c.y < r)) return;
        RayHit h{};
        h.pos = {c.x, 0.0f, c.z};
        h.normal = {0.0f, 1.0f, 0.0f};
        h.dist = std::fmax(c.y, 0.0f);
        out.push_back(h);
    }
    Mat4 entityTransform(int) override { return Mat4{}; }
    void spheres(Vec3, float, std::vector<const tsvol::Record*>& out) override { out.clear(); }
};

Mat4 At(float x, float z, float yaw = 0.0f) {
    const float c = std::cos(yaw), s = std::sin(yaw);
    Mat4 m{};
    m.r[0] = {c, 0, -s, 0};
    m.r[1] = {0, 1, 0, 0};
    m.r[2] = {s, 0, c, 0};
    m.r[3] = {x, 0, z, 1};
    return m;
}

// The recorded move of dev/syncanim-host-2 frame 4706 (a HeroStateMeleeSynced attack with one guest): the hero's class, the guest's, the Prius'
// kind / mode / project / damage mode / +0x48 (re/specs/enemyreact: sam_add and syn_vf25 of that take).
constexpr uint32_t kHeroClass = 0x017bc414, kGuestClass = 0xce19693f;
constexpr float kDt = 1.0f / 60.0f;

bool SameBits(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }


// The guest over a whole move: the hero class and the guest class run through the manager and the bot host as the first test does, returning per frame the
// hero's and the ped's world transforms and the guest clip's time next to the hero's.
struct MoveFrame {
    float heroTime, guestTime, sent;  // sent: the phase the bot host sent the ped's clip this frame
    Mat4 hero, ped;
    bool joined;
    int kind, mode, project;
    uint8_t heroFlags, guestFlags;
    Vec3 posC, posePos, xformPos, locator2Pos;
};
// slowFrom .. slowTo: the frames the world runs at a fifth of the hero's frame time (a knock-out's slow motion; the hero and his guest keep real time).
std::vector<MoveFrame> RunMove(FakeWorld& w, HostEnemies& enemies, GraphSwingAnim& swing, int ped, uint32_t heroClass, uint32_t guestClass, float impact,
                               int slowFrom = -1, int slowTo = -1) {
    MeleeManager mgr;
    Mat4 hero = At(0.0f, -0.65f);
    w.ped[ped].m = At(0.0f, 0.0f, 3.14159265f);
    EnemyHero eh;
    eh.world = hero;
    double now = 0.0;
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
    msm2::state::MeleeSyncedEngine::ManagerDesc d{};
    d.animClass = heroClass;
    d.f20 = 1, d.f24 = 2, d.f28 = 0, d.mode = 1, d.f30 = 0, d.f48 = 3;
    d.guests[0] = 0x1234;
    d.guestCount = 1;
    d.guestAnim = guestClass;
    mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    enemies.moveStart(ped, packet, move);
    std::vector<MoveFrame> out;
    for (int fr = 0; fr < 260; ++fr) {
        swing.frameStart(kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass) break;
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = impact;
        eh.release = -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        mf.hero = hero;
        mgr.frame(mf);
        Vec3 disp{}, face{};
        mgr.motion(mf, &disp, &face);
        hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        const float worldDt = fr >= slowFrom && fr < slowTo ? kDt * 0.2f : kDt;
        now += double(worldDt);
        eh.dt = kDt;
        enemies.frame(w, now, worldDt, eh);
        const msm2::syncanim::SyncedAnimManager& sm = mgr.sync().manager();
        out.push_back({c->Time(), sm.part[1].clipTime, w.phases.empty() ? -1.0f : w.phases.back(), hero, w.ped[ped].m, mgr.joined(0), sm.kind, sm.mode, sm.project, sm.part[0].flags, sm.part[1].flags, sm.part[1].posC, sm.part[1].posePos, {sm.part[1].xform.r[3].x, sm.part[1].xform.r[3].y, sm.part[1].xform.r[3].z}, {sm.part[1].locator2.r[3].x, sm.part[1].locator2.r[3].y, sm.part[1].locator2.r[3].z}});
    }
    mgr.end(&mf);
    return out;
}

// MSM2's take of the finishers (dev/finisher-feel-3, hooks nav_hero's xf for the hero and wt_upd's xf for the target), in the hero's frame at the state's enter
// (x right, y up, z forward; the hero at the origin facing +z): frame since the enter (60 Hz), hero x y z, target x y z. The target is the enemy the move
// carried: nearest at the enter and followed frame to frame (Kill_v13: the third enemy of the list, 1.4 m away on the hero's left).
struct TakeRow {
    int frame;
    float hx, hy, hz, px, py, pz;
};
// Kill_v23 (record frame 9410, hero class 0xbecabcde, guest React_Kill_v23): the target starts 0.43 right and 0.61 ahead, facing back at him.
const TakeRow kTakeV23[] = {
    {0, 0.00f, 0.00f, 0.00f, 0.43f, 0.00f, 0.61f},
    {6, 0.00f, 0.00f, 0.00f, 0.18f, 0.00f, 0.61f},
    {12, -0.15f, 0.00f, -0.07f, 0.20f, 0.00f, 0.67f},
    {18, -0.65f, 0.00f, -0.30f, 0.22f, 0.00f, 0.71f},
    {24, -0.86f, 0.00f, -0.34f, 0.19f, 0.00f, 0.79f},
    {30, -0.50f, 0.00f, 0.00f, 0.19f, 0.00f, 0.79f},
    {36, -0.24f, 0.00f, 0.28f, 0.19f, 0.00f, 0.79f},
    {42, -0.27f, 0.02f, 0.24f, 0.21f, 0.00f, 0.83f},
    {45, -0.32f, 0.10f, 0.17f, 0.27f, 0.00f, 0.90f},
    {48, -0.40f, 0.10f, 0.04f, 0.33f, 0.00f, 0.99f},
    {51, -0.51f, 0.96f, -0.13f, 0.40f, 0.00f, 1.10f},
    {54, -0.69f, 1.12f, -0.31f, 0.45f, 0.00f, 1.27f},
    {57, -0.92f, 1.27f, -0.42f, 0.50f, 0.00f, 1.60f},
    {60, -1.14f, 1.42f, -0.52f, 0.57f, 0.00f, 1.93f},
    {63, -1.35f, 1.60f, -0.61f, 0.59f, 0.00f, 2.20f},
    {66, -1.56f, 1.74f, -0.71f, 0.48f, 0.00f, 2.28f},
    {69, -1.77f, 1.79f, -0.80f, 0.19f, 0.00f, 2.06f},
    {72, -1.95f, 1.73f, -0.89f, -0.13f, 0.03f, 1.78f},
    {75, -2.12f, 1.52f, -0.95f, -0.49f, 0.15f, 1.41f},
    {78, -2.11f, 1.40f, -0.96f, -0.73f, 0.40f, 1.07f},
    {81, -2.11f, 1.40f, -0.96f, -0.99f, 0.59f, 0.70f},
    {84, -2.11f, 1.42f, -0.96f, -1.25f, 0.77f, 0.36f},
    {87, -2.11f, 1.42f, -0.96f, -1.45f, 0.98f, 0.12f},
    {90, -2.12f, 1.40f, -0.95f, -1.57f, 1.24f, 0.00f},
    {93, -2.11f, 1.39f, -0.96f, -1.63f, 1.41f, -0.08f},
    {96, -2.11f, 1.42f, -0.96f, -1.72f, 1.43f, -0.17f},
    {99, -2.11f, 1.37f, -0.96f, -1.78f, 1.35f, -0.24f},
    {102, -2.11f, 1.31f, -0.93f, -1.82f, 1.27f, -0.30f},
    {105, -2.09f, 1.23f, -0.84f, -1.84f, 1.20f, -0.32f},
    {108, -2.06f, 1.12f, -0.75f, -1.85f, 1.07f, -0.35f},
    {111, -2.00f, 0.93f, -0.61f, -1.87f, 0.85f, -0.37f},
    {114, -1.90f, 0.66f, -0.42f, -1.88f, 0.55f, -0.39f},
    {117, -1.82f, 0.00f, -0.25f, -1.88f, 0.19f, -0.40f},
    {120, -1.81f, -0.13f, -0.17f, -1.87f, -0.11f, -0.41f},
};
// Kill_v13 (record frame 7718, hero class 0x95e7ef1d, guest React_Kill_v13): the target starts 1.0 left and 1.02 ahead.
const TakeRow kTakeV13[] = {
    {0, 0.00f, 0.00f, 0.00f, -1.00f, 0.00f, 1.02f},
    {6, 0.00f, 0.00f, 0.00f, -1.01f, 0.00f, 1.02f},
    {12, -0.01f, 0.00f, 0.01f, -1.01f, 0.00f, 1.02f},
    {18, -0.46f, 0.00f, 0.55f, -0.98f, 0.00f, 0.97f},
    {24, -0.93f, 0.00f, 0.97f, -1.18f, 0.00f, 1.05f},
    {30, -0.95f, 0.00f, 0.98f, -1.39f, 0.00f, 1.16f},
    {36, -0.95f, 0.00f, 1.01f, -1.55f, 0.00f, 1.22f},
    {42, -1.04f, 0.00f, 1.11f, -1.55f, 0.00f, 1.22f},
    {48, -1.16f, 0.00f, 1.25f, -1.41f, 0.00f, 1.17f},
    {54, -1.30f, 0.00f, 1.39f, -1.20f, 0.00f, 1.08f},
    {60, -1.53f, 0.00f, 1.53f, -0.99f, 0.00f, 0.98f},
    {66, -1.84f, 0.00f, 1.69f, -0.80f, 0.00f, 0.87f},
    {72, -1.96f, 0.00f, 1.76f, -0.65f, 0.00f, 0.79f},
    {78, -1.92f, 0.00f, 1.73f, -0.52f, 0.00f, 0.71f},
    {84, -1.66f, 0.00f, 1.56f, -0.41f, 0.00f, 0.64f},
    {90, -1.31f, 0.00f, 1.33f, -0.33f, 0.00f, 0.59f},
    {96, -0.93f, 0.00f, 1.08f, -0.25f, 0.00f, 0.54f},
    {102, -0.58f, 0.00f, 0.84f, -0.18f, 0.00f, 0.50f},
    {108, -0.31f, 0.00f, 0.66f, -0.13f, 0.00f, 0.47f},
    {114, -0.16f, 0.00f, 0.55f, -0.13f, 0.00f, 0.50f},
    {120, -0.13f, 0.00f, 0.52f, -0.04f, 0.00f, 0.47f},
    {126, -0.18f, 0.00f, 0.54f, 0.61f, 0.00f, 0.01f},
    {132, -0.21f, 0.00f, 0.70f, 1.72f, 0.00f, -0.48f},
};

struct FinisherFrame {
    int frame;
    float hx, hy, hz, px, py, pz;
    bool joined;
};

// A finisher on the real manager and the real mover. The order is the state's (Ported::syncedFrame): the previous advance's events are delivered first (the
// gravity events: the mover's flags 0x200a0 / back, the manager's GuestFlags / Detach when the move's project bit is clear; the anchor events), then the graph
// advances, the manager ticks, the hero takes its Motion (through the floor clamp 0x145a970 while gravity is off), the mover places him. STAND-IN: the hero
// faces the Motion's facing at once (the state turns him through the mover at a rate), the floor is flat and has no ceiling or wall (the take's scene has).
std::vector<FinisherFrame> RunFinisher(FakeWorld& w, HostEnemies& enemies, GraphSwingAnim& swing, const char* moverFile, int ped, uint32_t heroClass,
                                       uint32_t guestClass, float pedX, float pedZ, float pedYawDeg, int kind, int mode, int frames) {
    msm2::mover::MoverStandard state;
    loadHeroMover(moverFile, state);
    HostSurfaces surfaces;
    HostMover mover;
    mover.world = &w;
    mover.mover = &state;
    mover.surfaces = &surfaces;
    Mat4 hero = At(0.0f, 0.0f);
    mover.actor = hero;
    mover.place({0.0f, 0.0f, 0.0f});
    state.flags2 = 0x80000;  // HeroStateMeleeBase vf22 with gravity on: SetMoverFlags(0x80000)
    w.ped[ped].m = At(pedX, pedZ, pedYawDeg * 3.14159265f / 180.0f);
    EnemyHero eh;
    eh.world = hero;
    double now = 0.0;
    enemies.frame(w, now += double(kDt), kDt, eh);
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    MeleeManager mgr;
    MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
    msm2::state::MeleeSyncedEngine::ManagerDesc d{};
    d.animClass = heroClass;
    d.f20 = uint32_t(kind), d.f24 = uint32_t(mode), d.f28 = 0, d.mode = 1, d.f30 = 1, d.f48 = 1;  // a finisher's: project 0 on the ground, damage mode 1, flags bit 0, +0x48 1
    d.guests[0] = 0x1234;
    d.guestCount = 1;
    d.guestAnim = guestClass;
    mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    enemies.moveStart(ped, packet, move);
    std::vector<FinisherFrame> out;
    std::vector<msm2::animgraph::Graph::Event> pending;
    bool gravityOff = false;
    for (int fr = 0; fr < frames; ++fr) {
        for (const auto& e : pending) {
            if (e.ev->type == 0x022988d2) {  // HeroDisableGravityEvent (MeleeSyncedGravityOff)
                state.flags2 |= 0x200a0;
                gravityOff = true;
                mgr.guestFlags(true, false, false);
            } else if (e.ev->type == 0x8795799c) {  // HeroEnableGravityEvent (MeleeSyncedGravityOn)
                state.flags2 &= 0xfff5ff5fu;
                gravityOff = false;
                mgr.detach();
            } else if (e.ev->type == 0xc5c71e93) {
                mgr.anchorEvent(*e.ev);
            }
        }
        swing.frameStart(kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass) break;
        pending = swing.heroGraph().Events();
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = 0.25f;
        eh.release = -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        mf.hero = hero;
        mgr.frame(mf);
        Vec3 disp{}, face{};
        mgr.motion(mf, &disp, &face);
        if (gravityOff) disp = msm2::mover::FloorClamp(state, hero.r[3].y, disp, true, 1.0f);
        hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        const float l = std::sqrt(face.x * face.x + face.z * face.z);
        if (l > 1e-3f) hero.r[2] = {face.x / l, 0, face.z / l, 0}, hero.r[0] = {face.z / l, 0, -face.x / l, 0};
        surfaces.frame(w, state.position, kDt);
        mover.actor = hero;
        mover.frameDt(kDt);
        mover.step(kDt);
        const Vec3 at = mover.ActorPosition();
        hero.r[3] = {at.x, at.y, at.z, 1.0f};
        now += double(kDt);
        enemies.frame(w, now, kDt, eh);
        const Mat4& pm = w.ped[ped].m;
        out.push_back({fr, hero.r[3].x, hero.r[3].y, hero.r[3].z, pm.r[3].x, pm.r[3].y, pm.r[3].z, mgr.joined(0)});
    }
    mgr.end(&mf);
    return out;
}

// The hit pause (docs/re/hit-pause.md) on the real manager and the bot host, in the order of HostWam::update / Ported / HostEnemies::frame: the pause system's staged apply and
// tick, the hero's graph advanced with the frame's step (0 while his pause runs), the impact's confirmation after the solve (a synced guest's: staged to the next frame), the
// manager, the bot host with the hero's paused flag and the share interface. heroPauseDur > 0: the hero's clip reaching `impact` fires the pause (ImpactPause); pedOnly > 0: the
// ped alone gets this pause at frame pedFrame. tickDts: the real frame times of the ticks that follow, in order (the take's).
struct PausedFrame {
    float heroT, guestT;  // the manager's participants' clip times (+0x330)
    bool held, joined;
    Mat4 ped;
};
struct PauseTestEnv final : msm2::hitpause::Env {
    bool Disabled() override { return false; }
    bool ApplyNow() override { return true; }
    void ActorActivate() override {}
    void ActorDeactivate() override {}
    bool ActorActive() override { return true; }
    void FlagAnimController() override {}
    bool Shake(const float[3]) override { return false; }
    void ResetShake() override {}
    void Destroy() override {}
    void PostUpdate() override {}
};
std::vector<PausedFrame> RunPaused(FakeWorld& w, HostEnemies& enemies, GraphSwingAnim& swing, int ped, uint32_t heroClass, uint32_t guestClass, float impact, float heroPauseDur,
                                   float pedOnly, int pedFrame, const std::vector<float>& tickDts, int* firedFrame) {
    namespace hp = msm2::hitpause;
    struct Share final : HitPauseShare {
        hp::Component &hero, &staged;
        hp::Pending& pending;
        uint32_t handle;
        Share(hp::Component& h, hp::Component& s, hp::Pending& p, uint32_t hd) : hero(h), staged(s), pending(p), handle(hd) {}
        float take(int) override {
            float remaining = hero.alive ? hero.remaining : 0.0f;
            if (staged.alive && staged.remaining > remaining) remaining = staged.remaining;
            hp::Component t;
            PauseTestEnv env;
            return hp::TargetShare(pending, handle, remaining, nullptr, &t, env) ? t.remaining : 0.0f;
        }
    };
    hp::Component heroPause, staged;
    hp::Pending pending;
    Share share(heroPause, staged, pending, 0x77);
    PauseTestEnv penv;
    MeleeManager mgr;
    Mat4 hero = At(0.0f, -0.65f);
    w.ped[ped].m = At(0.0f, 0.0f, 3.14159265f);
    EnemyHero eh;
    eh.world = hero;
    double now = 0.0;
    enemies.frame(w, now += double(kDt), kDt, eh);  // the bot host's first frame
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
    msm2::state::MeleeSyncedEngine::ManagerDesc d{};
    d.animClass = heroClass;
    d.f20 = 1, d.f24 = 2, d.f28 = 0, d.mode = 1, d.f30 = 0, d.f48 = 3;
    d.guests[0] = 0x1234;
    d.guestCount = 1;
    d.guestAnim = guestClass;
    mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
    msm2::melee::DamagePacket packet;
    packet.damager = 1;
    packet.knockback = 1;
    alignas(16) static uint8_t def[0x400] = {};
    alignas(16) static uint8_t move[0x200] = {};
    const uint8_t* defp = def;
    std::memcpy(move + 0x90, &defp, 8);
    enemies.moveStart(ped, packet, move);
    std::vector<PausedFrame> out;
    bool fired = false;
    int sinceFired = 0;
    *firedFrame = -1;
    for (int fr = 0; fr < 200; ++fr) {
        float dtReal = kDt;
        if (fired) {  // the ticks of the frames after the impact's
            if (size_t(sinceFired) < tickDts.size()) dtReal = tickDts[size_t(sinceFired)];
            ++sinceFired;
        } else if (pedOnly > 0.0f && fr >= pedFrame && size_t(fr - pedFrame) < tickDts.size()) {
            dtReal = tickDts[size_t(fr - pedFrame)];  // the ped's own pause counts one frame ahead of the manager's view (HostEnemies::frame)
        }
        if (staged.alive) {
            const float z[3] = {0, 0, 0};
            hp::Apply(heroPause, staged.remaining, z, false, penv);
            staged = hp::Component{};
        }
        if (heroPause.alive) hp::Tick(heroPause, dtReal, penv);
        const bool held = hp::IsPaused(heroPause);
        swing.frameStart(held ? 0.0f : kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass) break;
        if (!fired && heroPauseDur > 0.0f && c->Time() >= impact) {  // the confirmation, after this frame's solve: a synced guest's pause is staged
            fired = true;
            *firedFrame = fr;
            hp::ImpactInput in;
            in.payload = &heroPauseDur;
            in.hasTarget = true;
            in.targetIsBot = true;
            in.targetHandle = 0x77;
            hp::ImpactPause(in, pending, staged, penv);
        }
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = impact;
        eh.release = -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        eh.dt = kDt;
        eh.realDt = dtReal;
        eh.share = &share;
        mf.hero = hero;
        mgr.frame(mf);
        Vec3 disp{}, face{};
        mgr.motion(mf, &disp, &face);
        hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        now += double(kDt);
        if (pedOnly > 0.0f && fr == pedFrame) {
            enemies.pause(ped, pedOnly);
            *firedFrame = fr;
        }
        enemies.frame(w, now, kDt, eh);
        const msm2::syncanim::SyncedAnimManager& sm = mgr.sync().manager();
        out.push_back({sm.part[0].clipTime, sm.part[1].clipTime, held, mgr.joined(0), w.ped[ped].m});
    }
    mgr.end(&mf);
    return out;
}

float Dist2(float ax, float az, float bx, float bz) { return std::hypot(ax - bx, az - bz); }

}  // namespace

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: melee_manager_host <anim graph dir> <MSM2 install> <react_hunter.twam> <hero_mover.tmv> [-v]\n");
        return 2;
    }
    const bool verbose = argc > 5 && std::strcmp(argv[5], "-v") == 0;
    GameMxcsr game;
    try {
        FakeWorld w;
        HostEnemies enemies(argv[1], argv[2], argv[3]);
        GraphSwingAnim swing(argv[1], argv[2], "peter");
        MeleeManager mgr;
        const int ped = 7;
        Mat4 hero = At(0.0f, -1.2f);
        w.ped[ped].m = At(0.0f, 0.0f, 3.14159265f);  // facing the hero
        double now = 0.0;
        EnemyHero eh;
        eh.world = hero;
        auto enemyFrame = [&] {
            now += double(kDt);
            enemies.frame(w, now, kDt, eh);
        };
        enemyFrame();  // the bot host's first frame (a bot's matrix before it)

        // ---- vf25: the hero's class requested, the component, the hero's Start
        swing.heroGraph().Request(kHeroClass, -1.0f);
        swing.frameStart(0.0f);
        const msm2::animgraph::Instance* clip = swing.heroGraph().Current(0);
        Check(clip != nullptr && clip->cls->hash() == kHeroClass, "the hero's attack class plays on layer 0");
        MeleeManager::Frame mf{hero, kDt, &swing, &enemies};
        msm2::state::MeleeSyncedEngine::ManagerDesc d{};
        d.animClass = kHeroClass;
        d.f20 = 1, d.f24 = 2, d.f28 = 0, d.mode = 1, d.f30 = 0, d.f48 = 3;
        d.guests[0] = 0x1234;  // the WAM handle of the target
        d.guestCount = 1;
        d.guestAnim = kGuestClass;
        mgr.create(mf, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped) : 0u; }, 0);
        Check(mgr.live() && mgr.guests() == 1, "the manager lives with one guest");
        const msm2::syncanim::SyncedAnimManager& m = mgr.sync().manager();
        Check(m.count == 2 && m.part[0].id == MeleeManager::kHeroId && m.part[1].id == uint32_t(ped), "participants: the hero, then the ped");
        Check(m.part[0].layer == kHeroClass && m.part[1].layer == kGuestClass && m.part[1].kind == 1, "their clip classes, the ped a guest (kind 1)");
        Check(m.reqKind == 1 && m.reqMode == 2, "the Prius' anchor kind and mode");
        Check((m.part[0].flags & 2) != 0 && (m.part[1].flags & 2) == 0, "the hero started, the guest not yet");
        Check(m.hostIndex == 1 && m.c4c == 1 && m.kindOverride == -1 && m.cacheIndex >= -1, "the creation's host index 1 (the guest) and no override");
        Check(m.tagCount == 8 && m.tags[0].hash == 0x4548da6 && m.tags[7].hash == 0xb10c9f04, "the weapon user's eight tags are on the manager (0xfb9900)");
        Check(w.ped[ped].m.r[3].z == 0.0f && !w.ped[ped].taken, "the ped itself is untouched by the preview");

        // ---- the join: the ped's synced reaction starts at the hero clip's impact
        msm2::melee::DamagePacket packet;
        packet.damager = 1;
        packet.knockback = 1;
        // The packet's move: the react graph's selectors read its def (+0x90: the character at +0x34) and selector tag mask (+0xd0). A move of no
        // tags and no character: the graph's default reaction.
        alignas(16) static uint8_t def[0x400] = {};
        alignas(16) static uint8_t move[0x200] = {};
        const uint8_t* defp = def;
        std::memcpy(move + 0x90, &defp, 8);
        enemies.moveStart(ped, packet, move);

        int motionChecks = 0, motionBad = 0, placed = 0, placedBad = 0, jumps = 0;
        Mat4 syncFirst{};
        float syncDrift = 0.0f, syncFromSolved = 0.0f, syncStart = 99.0f;
        float maxStep = 0.0f;
        int joinFrame = -1, goneFrame = -1;
        float joinStep = -1.0f;  // how far the ped moved on the frame its reaction started
        int impactFrame = -1;    // the first frame the hero's clip is at or past the impact time
        for (int fr = 0; fr < 150; ++fr) {
            swing.frameStart(kDt);
            const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
            if (c == nullptr) break;
            eh.attack = true;
            eh.time = c->Time();
            eh.impact = 0.25f;
            if (impactFrame < 0 && eh.time >= eh.impact) impactFrame = fr;
            eh.release = -1.0f;
            eh.guestClass = kGuestClass;
            eh.guests = {ped};
            eh.world = hero;
            mf.hero = hero;
            mgr.frame(mf);  // the manager's tick, before the state's batches
            Vec3 disp{}, face{};
            mgr.motion(mf, &disp, &face);
            ++motionChecks;
            const msm2::syncanim::Participant& p0 = m.part[0];
            if (!SameBits(&p0.motion, &disp, 12)) ++motionBad;
            const float step = std::sqrt(disp.x * disp.x + disp.y * disp.y + disp.z * disp.z);
            maxStep = std::max(maxStep, step);
            if (step > 0.5f) ++jumps;
            // the state moves the hero by the manager's motion
            hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
            {  // the finisher camera's anchor (0x36a0340) with the hero where the state just moved him
                const Mat4 sa = mgr.syncAnchor(hero);
                if (fr == 0) syncFirst = sa, syncStart = std::sqrt(std::pow(sa.r[3].x - hero.r[3].x, 2.0f) + std::pow(sa.r[3].z - hero.r[3].z, 2.0f));
                syncDrift = std::max(syncDrift, std::sqrt(std::pow(sa.r[3].x - syncFirst.r[3].x, 2.0f) + std::pow(sa.r[3].z - syncFirst.r[3].z, 2.0f)));
                syncFromSolved = std::max(syncFromSolved, std::sqrt(std::pow(sa.r[3].x - m.anchor.r[3].x, 2.0f) + std::pow(sa.r[3].z - m.anchor.r[3].z, 2.0f)));
            }
            const Mat4 pedBefore = w.ped[ped].m;
            enemyFrame();  // the bot host's frame: places the ped it drives
            if (joinFrame < 0 && mgr.joined(0)) {
                // The guest starts in the bot host's frame (BotStateSyncedHitReact's OnEnter: Join, the class, Start); the manager places it from its next tick.
                joinFrame = fr;
                joinStep = std::sqrt(std::pow(w.ped[ped].m.r[3].x - pedBefore.r[3].x, 2.0f) + std::pow(w.ped[ped].m.r[3].z - pedBefore.r[3].z, 2.0f));
            } else if (mgr.joined(0)) {
                if (enemies.syncDriven(ped)) {
                    ++placed;
                    if (!SameBits(&w.ped[ped].m, &m.part[1].xformCopy, 64)) ++placedBad;
                } else if (goneFrame < 0) {
                    goneFrame = fr;
                }
            }
            if (verbose) std::printf("  %3d t %.3f hero (%.3f %.3f) ped (%.3f %.3f) joined %d\n", fr, c->Time(), hero.r[3].x, hero.r[3].z,
                                     w.ped[ped].m.r[3].x, w.ped[ped].m.r[3].z, int(mgr.joined(0)));
        }
        Check(motionChecks > 60 && motionBad == 0, "the hero's motion is the manager's record (+0x318), " + std::to_string(motionChecks) + " frames");
        Check(jumps == 0, "the hero never jumps: the largest step of one frame is " + std::to_string(maxStep) + " m");
        Check(std::fabs(hero.r[3].z - w.ped[ped].m.r[3].z) < 2.0f && hero.r[3].z != -1.2f, "the hero ends the move within 2 m of the ped, moved by the manager");
        Check(joinFrame >= 0, "the ped joined the manager when its synced reaction started (frame " + std::to_string(joinFrame) + ")");
        Check(joinFrame == impactFrame, "and that is the first frame the hero's clip is at the impact time of 0.25 s (frame " + std::to_string(impactFrame) +
                                            "): the join is in the bot's own frame, not at the manager's next tick");
        Check(joinStep >= 0.0f && joinStep < 0.001f, "the ped does not move on the frame its reaction starts (" + std::to_string(joinStep) + " m)");
        Check((m.part[1].flags & 2) != 0 && (m.part[1].flags & 0x20) == 0, "the guest started at its join (Join + Start: flags bit 1, no pending join)");
        Check(placed > 20 && placedBad == 0, "the ped the world holds is the manager's placed transform (xformCopy), " + std::to_string(placed) + " frames");
        std::printf("sync anchor: drift from its first value %.4f m over the move, farthest from the solved anchor %.3f m\n", syncDrift, syncFromSolved);
        Check(syncStart < 0.1f, "the sync anchor (0x36a0340) at the move's first frame is the hero's own position (the clip has not moved him: " + std::to_string(syncStart) + " m)");
        Check(syncFromSolved > 0.5f, "and it is not the solved anchor +0xc08 (the guest's): the camera must be given this one, " + std::to_string(syncFromSolved) + " m apart at most");
        mgr.end(&mf);
        Check(!mgr.live(), "the manager ends with the move");
        // The ped's clip must run: the phases the bot host sent it while the manager drove the bot.
        {
            const std::vector<float>& ph = w.phases;
            size_t moved = 0;
            for (size_t i = 1; i < ph.size(); ++i) moved += ph[i] > ph[i - 1] + 1e-5f;
            std::printf("ped clip phases: %zu sent, %zu steps forward, first %.4f last %.4f\n", ph.size(), moved, ph.empty() ? -1.0f : ph.front(),
                        ph.empty() ? -1.0f : ph.back());
            Check(ph.size() > 100 && moved > ph.size() * 8 / 10, "the guest's reaction clip advances on the ped while the manager drives it");
        }


        // ---- Kill_v23 (the finisher the user's side by side showed: the finished ped "just still"): the hero's class and the guest React_Kill_v23 on the
        // hunter over a whole move. MSM2's take (dev/finisher-feel-3, the move at frame 9410: wt_upd's enemy actor against nav_hero) lifts the enemy 1.43 m with
        // the hero (who rises 1.79 m), carries it 2.5 m and ends it lying within 0.3 m of the hero; before the guest's anim component kept its root blocks and the
        // guest asked for its Motion (flags bit 7), the guest stayed on the spot at ground level for the whole move.
        {
            constexpr uint32_t kKillHero = 0xbecabcde, kKillGuest = 0x6b29514c;
            const std::vector<MoveFrame> mv = RunMove(w, enemies, swing, 21, kKillHero, kKillGuest, 0.25f);
            float heroUp = 0.0f, pedUp = 0.0f, pedTravel = 0.0f, worstTime = 0.0f, lowestUpY = 1.0f;
            int firstJoined = -1, timed = 0, bit7 = 0;
            const Mat4 start = mv.front().ped;
            for (size_t i = 0; i < mv.size(); ++i) {
                const MoveFrame& f = mv[i];
                if (f.joined && firstJoined < 0) firstJoined = int(i);
                heroUp = std::max(heroUp, f.hero.r[3].y);
                pedUp = std::max(pedUp, f.ped.r[3].y);
                pedTravel = std::max(pedTravel, std::hypot(f.ped.r[3].x - start.r[3].x, f.ped.r[3].z - start.r[3].z));
                lowestUpY = std::min(lowestUpY, f.ped.r[1].y);
                if (f.joined && f.guestTime > 0.0f && f.heroTime < 3.3f) worstTime = std::max(worstTime, std::fabs(f.guestTime - f.heroTime)), ++timed;
                bit7 += f.joined && (f.guestFlags & 0x80) != 0;
                if (verbose && i % 6 == 0)
                    std::printf("  kill %3zu hero t %.2f (%.2f %.2f %.2f) ped t %.2f (%.2f %.2f %.2f) up.y %.2f kind %d mode %d flags %02x/%02x\n", i, f.heroTime, f.hero.r[3].x, f.hero.r[3].y,
                                f.hero.r[3].z, f.guestTime, f.ped.r[3].x, f.ped.r[3].y, f.ped.r[3].z, f.ped.r[1].y, f.kind, f.mode, f.heroFlags, f.guestFlags);
            }
            const MoveFrame& last = mv.back();
            const float apart = std::hypot(last.ped.r[3].x - last.hero.r[3].x, last.ped.r[3].z - last.hero.r[3].z);
            std::printf("kill_v23: hero up %.2f m, ped up %.2f m, ped travel %.2f m, ped ends %.2f m from the hero, lowest body up.y %.2f, guest clip time vs hero's %.5f s over %d frames\n", heroUp, pedUp,
                        pedTravel, apart, lowestUpY, worstTime, timed);
            // The clip itself (candidate "the baked clip is an upright stand-in"): the install's React_Kill_v23 on the hunter, the pelvis and head joints in the
            // actor's frame (the heights above the actor's ground). The bake's retargeted clip holds the same heights (anim/retarget.py: SKEL_ROOT's translation is the
            // scaled a_body offset; the baked react_kill_v23 reads pelvis 0.84 m standing and 0.15 .. 0.30 m lying, head 0.14 m).
            {
                EnemyAnim ea(argv[1], argv[2]);
                BotGraph bg(ea);
                bg.request(kKillGuest, 0.0f);
                bg.advance(0.0f);
                const msm2::animgraph::Instance* in = bg.current();
                float pelvisFirst = 0.0f, pelvisLow = 9.0f, headLow = 9.0f;
                const uint32_t pelvis = msm2::wam::Crc32Name("pelvis"), head = msm2::wam::Crc32Name("head");
                for (float t = 0.0f; in != nullptr && t < in->duration; t += 1.0f / 30.0f) {
                    const msm2::pose::Pose pose = bg.graph().InstancePose(*in, t, ea.clips, ea.rig, nullptr);
                    const float py = pose.Joint(pelvis).r[3].y, hy = pose.Joint(head).r[3].y;
                    if (t == 0.0f) pelvisFirst = py;
                    pelvisLow = std::min(pelvisLow, py), headLow = std::min(headLow, hy);
                }
                std::printf("React_Kill_v23 on the hunter: pelvis %.2f m at the start, lowest %.2f m, lowest head %.2f m\n", pelvisFirst, pelvisLow, headLow);
                Check(pelvisFirst > 0.7f && pelvisLow < 0.35f && headLow < 0.3f, "the guest's own clip stands, then takes the body to the ground (pelvis below 0.35 m, head below 0.3 m)");
            }
            {  // the same move with the world slowed over the take-down: the ped's clip must not fall behind the hero's
                const std::vector<MoveFrame> slow = RunMove(w, enemies, swing, 22, kKillHero, kKillGuest, 0.25f, 88, 114);
                float worst = 0.0f;
                for (size_t i = 0; i < std::min(mv.size(), slow.size()); ++i)
                    if (mv[i].joined) worst = std::max(worst, std::fabs(slow[i].sent - mv[i].sent));
                std::printf("kill_v23 with the world at 0.2 on frames 88 .. 113: the ped's sent phase differs from the plain run's by at most %.5f\n", worst);
                Check(slow.size() == mv.size() && worst < 1e-5f, "a knock-out's slow motion leaves the guest's clip on the hero's clock");
            }
            Check(firstJoined >= 12 && firstJoined <= 24, "the guest joins at the hero clip's 0.25 s (frame " + std::to_string(firstJoined) + ")");
            Check(timed > 150 && worstTime < 1e-4f, "the guest's clip time is the hero's on all " + std::to_string(timed) + " joined frames (the manager runs both from the join)");
            Check(bit7 > 150, "the guest asks the manager for its Motion every frame (participant flags bit 7, as every guest of finisher-feel-4)");
            Check(heroUp > 1.6f && heroUp < 2.0f, "the hero rises 1.6 .. 2 m (the take's 1.79)");
            Check(pedUp > 1.0f, "the ped is lifted over a metre (the take's enemy: 1.43 m)");
            Check(pedTravel > 2.5f, "the ped is carried 2.5 m or more (the take's 2.5 m)");
            Check(apart < 1.0f, "the ped ends within a metre of the hero (the take's 0.2 m)");
        }

        // ---- the finishers against MSM2's take, with the manager as the finisher builds it: the HeroStateType stand-in carries the class's default image, anchor
        // kind 1 and mode 2 (tests/host/finisher_press_host checks the object; dev/finisher-feel-4's two finishers build their managers from these). Kill_v23 from
        // the take's start poses (hero and target at the state's enter, frame 9410), the hero moved through the real mover on a flat floor with the move's gravity
        // events. Before the gravity-off event (clip 0.80 s, frame 48) the mover's ease holds him near the ground (MSM2's hero: 0.02 .. 0.10 m at frames 42 .. 48
        // while the clip lifts 0.14 .. 0.69), then the manager's height blend (vf10, which needs a kind, GuestFlags and a project bit of 0) brings him to the clip's
        // height in a few frames (MSM2: 1.01 m at frame 52). The scene of the take caps the airborne part (the hero stays at 1.40 m for frames 78 .. 97 and the
        // target peaks at 1.43 m where the clip rises to 1.80 and 1.75: something above them, not in the open floor of this test), so the heights after frame 70 and
        // the pair's path in the world (it slid along a wall: 1.9 m, the open floor carries it 3 m) are reported, not checked.
        {
            constexpr uint32_t kHero23 = 0xbecabcde, kGuest23 = 0x6b29514c;
            w.floor = true;
            const std::vector<FinisherFrame> run = RunFinisher(w, enemies, swing, argv[4], 31, kHero23, kGuest23, 0.428f, 0.615f, 177.8f, 1, 2, 125);
            float worstRise = 0.0f, worstHold = 0.0f, worstDist = 0.0f, worstLate = 0.0f;
            int rise = 0, hold = 0, dist = 0;
            for (const TakeRow& t : kTakeV23) {
                if (t.frame >= int(run.size())) continue;
                const FinisherFrame& m = run[size_t(t.frame)];
                if (t.frame >= 45 && t.frame <= 48) worstHold = std::max(worstHold, m.hy), ++hold;
                if (t.frame >= 51 && t.frame <= 69) worstRise = std::max(worstRise, std::fabs(m.hy - t.hy)), ++rise;
                if (t.frame >= 12) worstDist = std::max(worstDist, std::fabs(Dist2(m.hx, m.hz, m.px, m.pz) - Dist2(t.hx, t.hz, t.px, t.pz))), ++dist;
                if (t.frame >= 72) worstLate = std::max(worstLate, std::fabs(m.hy - t.hy));
                if (verbose && t.frame % 3 == 0)
                    std::printf("  v23 %3d take hero y %.2f ped y %.2f dist %.2f | host hero y %.2f ped y %.2f dist %.2f joined %d\n", t.frame, t.hy, t.py, Dist2(t.hx, t.hz, t.px, t.pz), m.hy,
                                m.py, Dist2(m.hx, m.hz, m.px, m.pz), int(m.joined));
            }
            std::printf("kill_v23 on the mover: hero y within %.3f m of the take over frames 51 .. 69 (%d rows), highest at frames 45 .. 48 %.3f m (take 0.10), pair distance within %.3f m "
                        "over %d rows; after frame 70 the hero's height differs from the take's by up to %.2f m (the take's scene caps it)\n",
                        worstRise, rise, worstHold, worstDist, dist, worstLate);
            Check(rise > 5 && worstRise < 0.04f, "Kill_v23: the hero reaches the clip's height as MSM2's does, within 4 cm of the take's at every row of frames 51 .. 69 (" + std::to_string(worstRise) + " m)");
            {  // the kick's landing frames the user compared: MSM2's hero 1.12 / 1.42 / 1.74 m above the ground at frames 54 / 60 / 66 (the live host before the fix: 0.47 / 0.78 / 1.10)
                const float want[3] = {1.12f, 1.42f, 1.74f};
                const int at[3] = {54, 60, 66};
                float worst = 0.0f;
                for (int i = 0; i < 3; ++i) worst = std::max(worst, std::fabs(run[size_t(at[i])].hy - want[i]));
                Check(run.size() > 66 && worst < 0.07f, "Kill_v23: the hero is 1.12 / 1.42 / 1.74 m up at frames 54 / 60 / 66 (within 7 cm: " + std::to_string(run[54].hy) + " / " + std::to_string(run[60].hy) + " / " + std::to_string(run[66].hy) + ")");
            }
            Check(hold >= 2 && worstHold < 0.15f, "Kill_v23: before the gravity-off event the mover holds him near the ground, as MSM2's (take: 0.10 m at frames 45 .. 48; here " + std::to_string(worstHold) + " m)");
            // The worst row is frame 18, three frames after the guest's start: the host's pair is 0.22 m wider than the take's from frame 12 on (before the start),
            // and the target no longer jumps 0.12 m toward the hero on the frame its reaction starts (that jump hid 0.03 m of it; the take's target has none).
            Check(dist > 25 && worstDist < 0.26f, "Kill_v23: the horizontal distance between hero and target follows the take's within 26 cm at every row from frame 12 (" + std::to_string(worstDist) + " m)");
            // the old stand-in (kind 0, mode 0): the anchor follows the hero and the target is carried ahead of him
            const std::vector<FinisherFrame> zero = RunFinisher(w, enemies, swing, argv[4], 32, kHero23, kGuest23, 0.428f, 0.615f, 177.8f, 0, 0, 125);
            const TakeRow* at24 = nullptr;
            for (const TakeRow& t : kTakeV23)
                if (t.frame == 24) at24 = &t;
            const float zeroAhead = at24 && zero.size() > 24 ? Dist2(zero[24].px, zero[24].pz, at24->px, at24->pz) : 0.0f;
            const float oneAhead = at24 ? Dist2(run[24].px, run[24].pz, at24->px, at24->pz) : 9.0f;
            std::printf("kill_v23 target at frame 24: %.2f m from the take's with kind 1 / mode 2, %.2f m with the old zeroed kind 0 / mode 0\n", oneAhead, zeroAhead);
            Check(oneAhead < 0.5f && zeroAhead > 1.2f, "Kill_v23: kind 1 / mode 2 puts the target where MSM2's is (within 0.5 m at frame 24); kind 0 / mode 0 carries it more than 1.2 m away");
            w.floor = false;
        }
        {
            constexpr uint32_t kHero13 = 0x95e7ef1d, kGuest13 = 0x4004028f;
            w.floor = true;
            const std::vector<FinisherFrame> run = RunFinisher(w, enemies, swing, argv[4], 33, kHero13, kGuest13, -1.0f, 1.02f, 138.6f, 1, 2, 135);
            const std::vector<FinisherFrame> zero = RunFinisher(w, enemies, swing, argv[4], 34, kHero13, kGuest13, -1.0f, 1.02f, 138.6f, 0, 0, 135);
            float worstHero = 0.0f, worstPed = 0.0f, worstDist = 0.0f, worstZero = 0.0f, minDist = 9.0f, minTake = 9.0f;
            int rows = 0;
            for (const TakeRow& t : kTakeV13) {
                if (t.frame < 18 || t.frame > 120 || t.frame >= int(run.size())) continue;
                const FinisherFrame& m = run[size_t(t.frame)];
                worstHero = std::max(worstHero, Dist2(m.hx, m.hz, t.hx, t.hz));
                worstPed = std::max(worstPed, Dist2(m.px, m.pz, t.px, t.pz));
                worstDist = std::max(worstDist, std::fabs(Dist2(m.hx, m.hz, m.px, m.pz) - Dist2(t.hx, t.hz, t.px, t.pz)));
                if (t.frame < int(zero.size())) worstZero = std::max(worstZero, Dist2(zero[size_t(t.frame)].px, zero[size_t(t.frame)].pz, t.px, t.pz));
                if (t.frame <= 120) minDist = std::min(minDist, Dist2(m.hx, m.hz, m.px, m.pz)), minTake = std::min(minTake, Dist2(t.hx, t.hz, t.px, t.pz));
                ++rows;
                if (verbose) std::printf("  v13 %3d take hero (%.2f %.2f) ped (%.2f %.2f) | host hero (%.2f %.2f) ped (%.2f %.2f)\n", t.frame, t.hx, t.hz, t.px, t.pz, m.hx, m.hz, m.px, m.pz);
            }
            std::printf("kill_v13: hero within %.2f m, target within %.2f m of the take over %d rows (frames 18 .. 120), pair distance within %.2f m; closest approach %.2f m (take %.2f); "
                        "the old kind 0 / mode 0: target up to %.2f m away\n",
                        worstHero, worstPed, rows, worstDist, minDist, minTake, worstZero);
            Check(rows > 15 && worstHero < 0.3f && worstPed < 0.3f, "Kill_v13: hero and target follow the take's world positions within 30 cm from the join to the move's end (frames 18 .. 120)");
            Check(worstDist < 0.25f, "Kill_v13: and the distance between them within 25 cm");
            // MSM2's own hero passes within 0.06 m of this target at frame 114 (the take, the third enemy of the list: the move ends with them together): the lead's
            // reading of a 0.84 m minimum was the nearest enemy of the first frame, a bystander. 'Never closer than 0.6 m' is not MSM2's behaviour.
            Check(minTake < 0.1f && minDist < 0.15f, "Kill_v13: MSM2's pair comes together at the end of the move (take " + std::to_string(minTake) + " m) and so does the host's (" + std::to_string(minDist) + " m)");
            Check(worstZero > 1.0f, "Kill_v13: with the old kind 0 / mode 0 the target is up to " + std::to_string(worstZero) + " m from where MSM2's is");
            w.floor = false;
        }

        // ---- the SetAnchorType event: the hero clip's event reaches the manager's handler (0x36a0cf0) during play and the next update applies it. Seven of the
        // install's 184 kill, multi-kill and finisher hero classes carry one (the two-target multi-kills, the Beast stealth kills, Phin's); the enum fields of the
        // payload are crcs of the enumerators' names.
        {
            // MultiKill_2RL_v1: the event at 0.00 s (AnchorPosType kHost, AnchorRotType kGuestToGuest2D): the Start queues it and applies it at once; the payload's
            // words are the crcs of the enumerators' names, the manager gets 0 and 7.
            MeleeManager me;
            const int pedE = 36;
            Mat4 heroE = At(0.0f, -1.2f);
            w.ped[pedE].m = At(0.0f, 0.0f, 3.14159265f);
            enemyFrame();  // the bot host's first frame sees the ped
            swing.heroGraph().Request(0x6410c0a7, -1.0f);
            swing.frameStart(0.0f);
            MeleeManager::Frame mfE{heroE, kDt, &swing, &enemies};
            msm2::state::MeleeSyncedEngine::ManagerDesc de = d;
            de.animClass = 0x6410c0a7;
            me.create(mfE, de, [&](uint32_t h) { return h == 0x1234 ? uint32_t(pedE) : 0u; }, 0);
            const msm2::syncanim::SyncedAnimManager& sm = me.sync().manager();
            Check(sm.reqKind == 0 && sm.reqMode == 7, "MultiKill_2RL_v1's event at 0.00 s: the Start applies kHost / kGuestToGuest2D as 0 and 7 (" + std::to_string(sm.reqKind) + ", " + std::to_string(sm.reqMode) + ")");
            me.end(&mfE);
        }
        {
            constexpr uint32_t kHero = 0xfd19911d;  // MultiKill_2RL_v2: one event at 0.51 s, AnchorRotType kGuestToGuest2D (7)
            MeleeManager me;
            const int pedE = 35;
            Mat4 heroE = At(0.0f, -1.2f);
            w.ped[pedE].m = At(0.0f, 0.0f, 3.14159265f);
            enemyFrame();
            swing.heroGraph().Request(kHero, -1.0f);
            swing.frameStart(0.0f);
            MeleeManager::Frame mfE{heroE, kDt, &swing, &enemies};
            msm2::state::MeleeSyncedEngine::ManagerDesc de = d;
            de.animClass = kHero;
            me.create(mfE, de, [&](uint32_t h) { return h == 0x1234 ? uint32_t(pedE) : 0u; }, 0);
            const msm2::syncanim::SyncedAnimManager& sm = me.sync().manager();
            Check(sm.reqKind == 1 && sm.reqMode == 2, "MultiKill_2RL_v2 starts with the Prius' anchor settings (1, 2): its event is at 0.51 s");
            int delivered = -1;
            bool queued = false, applied = false;
            for (int fr = 0; fr < 80 && delivered < 0; ++fr) {
                swing.frameStart(kDt);
                for (const auto& e : swing.heroGraph().Events()) {
                    if (e.ev->type != 0xc5c71e93) continue;
                    me.anchorEvent(*e.ev);
                    delivered = fr;
                    queued = sm.pending == 1 && sm.pendingMode == 7;
                }
                mfE.hero = heroE;
                if (delivered < 0) me.frame(mfE);
            }
            if (delivered >= 0) {
                me.frame(mfE);  // the next update applies the queued change
                applied = sm.pending == 0 && sm.reqMode == 7;
            }
            Check(delivered >= 0 && queued, "the event's change is queued when the handler gets it (pending, mode 7 = kGuestToGuest2D, not the payload's crc)");
            Check(applied, "and the next update applies it: the manager's requested mode is 7");
            me.end(&mfE);
        }

        // ---- the anchor modifier: SAAMFixedDistance (CarryUp's component) on the same move. The engine's factory makes it with the Prius {window start, window end,
        // horizontal, vertical distance}; each frame the component's update enables it inside its window while the hero participant's flags bit 3 (of the frame
        // before) is set, the first solve initialises it (the distances become factors over the clip's root travel from then to the window's end: an axis with
        // less than 1 cm of travel is dropped) and the solve ends by replacing the anchor's translation with the guest locator's plus the hero's accumulated
        // root travel scaled by those factors and turned by the hero's frame. This move is a ground attack: the test gives it a horizontal distance of 2 m and
        // CarryUp's vertical 4 m (which the init drops: the move has no vertical travel). What is checked is the wiring (component list, handles, update, init,
        // solve) against the manager's own fields; the functions are the oracle's.
        {
            MeleeManager mgr2;
            const int ped2 = 8;
            Mat4 hero2 = At(0.0f, -1.2f);
            w.ped[ped2].m = At(0.0f, 0.0f, 3.14159265f);
            swing.heroGraph().Request(kHeroClass, -1.0f);
            swing.frameStart(0.0f);
            MeleeManager::Frame mf2{hero2, kDt, &swing, &enemies};
            mgr2.create(mf2, d, [&](uint32_t h) { return h == 0x1234 ? uint32_t(ped2) : 0u; }, 0);
            const msm2::syncanim::SyncedAnimManager& m2 = mgr2.sync().manager();
            // the test move's own window is one frame wide (0.302 .. 0.335 s): the component gets a window to 1.5 s so the formula runs for many frames
            constexpr float kWindowEnd = 1.5f, kHorizontal = 2.0f;
            const float prius[4] = {m2.part[0].times[1], kWindowEnd, kHorizontal, 4.0f};
            mgr2.sync().addFixedDistance(prius);
            Check(mgr2.sync().modifierCount() == 1, "the factory made one anchor modifier on the owner");
            auto field = [&](const char* what, size_t off) {
                float v = 0;
                const uint8_t* md = mgr2.sync().modifierImage(0);
                if (md != nullptr) std::memcpy(&v, md + off, 4);
                (void)what;
                return v;
            };
            Check(field("h", msm2::syncanim::kFixedDistanceHorizontal) == kHorizontal && field("v", msm2::syncanim::kFixedDistanceVertical) == 4.0f &&
                      !(mgr2.sync().modifierImage(0)[msm2::syncanim::kModifierFlags] & 3),
                  "its distances come from the Prius (2 and 4 m), not yet enabled or initialised");
            enemies.moveStart(ped2, packet, move);
            int enabled = 0, initialised = 0, anchorChecked = 0, lagBad = 0, factorBad = 0, destroyedAt = -1;
            float worstOffset = 0.0f, worstRot = 0.0f, farthest = 0.0f, tInit = -1.0f;
            bool prevBit3 = false;
            for (int fr = 0; fr < 150; ++fr) {
                swing.frameStart(kDt);
                const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
                if (c == nullptr) break;
                eh.attack = true;
                eh.time = c->Time();
                eh.impact = 0.25f;
                eh.release = -1.0f;
                eh.guestClass = kGuestClass;
                eh.guests = {ped2};
                eh.world = hero2;
                mf2.hero = hero2;
                mgr2.frame(mf2);
                Vec3 disp{}, face{};
                mgr2.motion(mf2, &disp, &face);
                hero2.r[3].x += disp.x, hero2.r[3].y += disp.y, hero2.r[3].z += disp.z;
                enemyFrame();
                const uint8_t* md = mgr2.sync().modifierImage(0);
                if (md == nullptr) {
                    destroyedAt = fr;
                    break;
                }
                const bool on = (md[msm2::syncanim::kModifierFlags] & 2) != 0;
                const bool inWindow = c->Time() >= prius[0];
                // the component's update ran before this frame's manager update: it saw the participant's flags of the frame before
                if (on != (inWindow && prevBit3)) ++lagBad;
                prevBit3 = (m2.part[0].flags & 8) != 0;
                enabled += on;
                if (!on) continue;
                initialised += (md[msm2::syncanim::kModifierFlags] & 1) != 0;
                if (tInit < 0.0f) {
                    tInit = c->Time();
                    // Init: the factor is the distance over the length of the clip's root travel from the init's clip time to the window's end (0x28cbd60)
                    const msm2::animgraph::Graph::RootPose r = swing.rootMotion(*c, tInit, kWindowEnd);
                    const float travel = std::sqrt(r.t.x * r.t.x + r.t.z * r.t.z);
                    if (std::fabs(field("hs", msm2::syncanim::kFixedDistanceHorizontalScale) * travel - kHorizontal) > 1e-3f) ++factorBad;
                    if (field("v", msm2::syncanim::kFixedDistanceVertical) != -1.0f) ++factorBad;  // the ground move has no vertical travel: dropped
                }
                // the anchor: the guest locator's translation plus the hero's root travel (the frame root) scaled, turned about y: its horizontal offset has the
                // scaled travel's length, and nothing lifts it (the vertical axis was dropped)
                ++anchorChecked;
                const msm2::animgraph::Graph::RootPose fr0 = swing.frameRoot(*c);
                const float scale = field("hs", msm2::syncanim::kFixedDistanceHorizontalScale);
                const float ox = m2.anchor.r[3].x - m2.part[0].locator2.r[3].x, oz = m2.anchor.r[3].z - m2.part[0].locator2.r[3].z;
                const float want = std::sqrt(fr0.t.x * fr0.t.x + fr0.t.z * fr0.t.z) * scale;
                worstOffset = std::max(worstOffset, std::fabs(std::sqrt(ox * ox + oz * oz) - want));
                farthest = std::max(farthest, std::sqrt(ox * ox + oz * oz));
                worstRot = std::max(worstRot, std::fabs(m2.anchor.r[3].y - m2.part[0].locator2.r[3].y - fr0.t.y * 0.0f));
                if (verbose) std::printf("  mod %3d t %.3f anchor (%.3f %.3f %.3f) locator2 (%.3f %.3f %.3f) offset %.3f want %.3f\n", fr, c->Time(), m2.anchor.r[3].x, m2.anchor.r[3].y, m2.anchor.r[3].z,
                                         m2.part[0].locator2.r[3].x, m2.part[0].locator2.r[3].y, m2.part[0].locator2.r[3].z, std::sqrt(ox * ox + oz * oz), want);
            }
            std::printf("modifier: enabled %d frames, destroyed at frame %d, horizontal offset error %.2e, anchor y above the locator %.2e, farthest %.3f m\n", enabled, destroyedAt, worstOffset, worstRot, farthest);
            Check(enabled > 20 && initialised == enabled, "the modifier was enabled for " + std::to_string(enabled) + " frames, initialised before its first solve");
            Check(lagBad == 0, "it is enabled exactly inside its window while the hero participant's flags bit 3 was set the frame before");
            Check(factorBad == 0, "its horizontal factor is 2 m over the clip's root travel to the window's end, its vertical axis dropped (no vertical travel)");
            Check(anchorChecked == enabled && worstOffset < 1e-4f, "the anchor's horizontal offset from the guest locator is the hero's root travel times the factor, in all " + std::to_string(anchorChecked) + " frames");
            Check(worstRot == 0.0f, "and its height is the guest locator's (the dropped vertical axis)");
            Check(farthest > 0.01f, "the modifier moves the anchor away from the guest locator");
            Check(destroyedAt >= 0, "the component is destroyed once its window has passed (initialised, clip time at the end)");
            mgr2.end(&mf2);
        }

        // ---- the hit pause (docs/re/hit-pause.md) against MSM2's take dev/hitpause-1 (tests/melee/hit_pause_replay reads the same rule off the recording): the combo hit at
        // frame 3979 (hero clip class 0x477872ae, guest 0x72e19e06, impact 0.3 s, pause 0.068 s). The manager's clip times of both participants per frame:
        //   frame        3976   3977   3978   3979   3980  3981  3982  3983  3984   3985   3986
        //   hero         .2194  .2313  .2765  .3000  .3000 .3000 .3000 .3000 .3228  .3460  .3693
        //   guest         -      -      -      -     .3000 .3000 .3000 .3000 .3228  .3460   -
        // The clip stands still on the 4 frames after the impact's (the 4 ticks that leave time on the pause) and steps again on the 5th. The ped's own pause alone (3995, 0.0334 s,
        // a bot state's Apply) holds the ped one frame (3996) while the hero's clip goes on stepping.
        {
            constexpr uint32_t kComboHero = 0x477872ae, kComboGuest = 0x72e19e06;
            const float takeHero[] = {0.2194f, 0.2313f, 0.2765f, 0.3000f, 0.3000f, 0.3000f, 0.3000f, 0.3000f, 0.3228f, 0.3460f, 0.3693f};  // frames 3976 .. 3986
            int takeImpact = -1, takeFrozen = 0;
            for (int i = 1; i < 11; ++i) {
                if (takeHero[i] == 0.3f && takeImpact < 0) takeImpact = i;
                else if (takeHero[i] == takeHero[i - 1]) ++takeFrozen;
            }
            FakeWorld w2;
            HostEnemies enemies2(argv[1], argv[2], argv[3]);
            GraphSwingAnim swing2(argv[1], argv[2], "peter");
            // the ticks of 3980 .. 3984: dt 0.0168 0.0166 0.0172 0.0165 0.0164 (hp_tick xmm1)
            int fired = -1;
            const std::vector<PausedFrame> run = RunPaused(w2, enemies2, swing2, 41, kComboHero, kComboGuest, 0.3f, 0.068f, 0.0f, 0, {0.0168f, 0.0166f, 0.0172f, 0.0165f, 0.0164f}, &fired);
            Check(fired > 10 && size_t(fired + 6) < run.size(), "the combo hit's impact fires (frame " + std::to_string(fired) + ") and the move runs on");
            if (verbose)
                for (int i = std::max(0, fired - 2); i < fired + 9 && size_t(i) < run.size(); ++i)
                    std::printf("  pause %3d hero %.4f guest %.4f held %d joined %d\n", i, run[size_t(i)].heroT, run[size_t(i)].guestT, int(run[size_t(i)].held), int(run[size_t(i)].joined));
            if (fired > 10 && size_t(fired + 6) < run.size()) {
                int heldFrames = 0, firstHeld = -1;
                for (size_t i = 0; i < run.size(); ++i)
                    if (run[i].held) ++heldFrames, firstHeld = firstHeld < 0 ? int(i) : firstHeld;
                Check(heldFrames == takeFrozen && firstHeld == fired + (takeImpact + 1 - takeImpact), "the hero holds " + std::to_string(heldFrames) + " frames, the first the one after the impact's (the take: " + std::to_string(takeFrozen) + ", the next frame)");
                bool still = true, guestStill = true, pedStill = true;
                for (int k = 1; k <= takeFrozen; ++k) {
                    still &= SameBits(&run[size_t(fired + k)].heroT, &run[size_t(fired)].heroT, 4);
                    guestStill &= run[size_t(fired + k)].guestT == run[size_t(fired + 1)].guestT;
                    pedStill &= SameBits(&run[size_t(fired + k)].ped, &run[size_t(fired + 1)].ped, sizeof(Mat4));
                }
                Check(still, "the hero's clip time stands still on exactly those frames (step 0)");
                Check(guestStill && run[size_t(fired + 1)].guestT >= 0.0f, "so does the guest's, which the hero's pause holds as one clock");
                Check(pedStill, "and the ped the manager places");
                const PausedFrame &thaw = run[size_t(fired + takeFrozen + 1)], &last = run[size_t(fired + takeFrozen)];
                Check(thaw.heroT > last.heroT && !thaw.held && thaw.guestT > last.guestT, "on the next frame both clocks step again");
                const float before = run[size_t(fired)].heroT - run[size_t(fired - 1)].heroT, after = thaw.heroT - last.heroT;
                std::printf("hit pause: host hero clip %.4f at the impact, step before %.4f, step after the pause %.4f; the take: 0.3000, 0.0235 and 0.0228\n", run[size_t(fired)].heroT, before, after);
                Check(std::fabs(before - after) < 1e-5f, "the pause leaves the clip's rate alone: the step after it is the step before it");
            }
            // the ped's own pause alone: the take's 0.0334 s with its ticks 0.0169 and 0.0179 holds one frame (3996; 2 frames at a steady 60 Hz)
            FakeWorld w4;
            HostEnemies enemies4(argv[1], argv[2], argv[3]);
            GraphSwingAnim swing4(argv[1], argv[2], "peter");
            int at4 = -1;
            const std::vector<PausedFrame> one = RunPaused(w4, enemies4, swing4, 43, kComboHero, kComboGuest, 0.3f, 0.0f, 0.0334f, 30, {0.0169f, 0.0179f}, &at4);
            int stillFrames = 0;
            bool heroSteps = true;
            for (size_t i = 28; i + 1 < one.size() && i < 40; ++i) {
                heroSteps &= one[i + 1].heroT > one[i].heroT;
                stillFrames += one[i + 1].guestT == one[i].guestT && one[i].guestT >= 0.0f;
            }
            if (verbose)
                for (size_t i = 28; i < 38 && i < one.size(); ++i) std::printf("  alone %3zu hero %.4f guest %.4f joined %d\n", i, one[i].heroT, one[i].guestT, int(one[i].joined));
            Check(at4 == 30 && heroSteps, "the hero's clip steps on every frame around the ped's own pause");
            Check(stillFrames == 1, "the ped's clip stands still for exactly one frame for 0.0334 s with the take's ticks 0.0169 and 0.0179 (counted: " + std::to_string(stillFrames) + ")");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("melee_manager_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
