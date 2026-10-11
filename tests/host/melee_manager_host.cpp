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
//   melee_manager_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "enemy.h"
#include "msm2/wam_graph.h"
#include "melee_manager.h"
#include "mxcsr.h"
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
    bool sweep(Vec3 a, Vec3 b, float, RayHit& hit) override { return ray(a, b, hit); }
    bool capsuleCast(Vec3, Vec3, float, Vec3, RayHit&) override { return false; }
    void overlap(Vec3, float, std::vector<RayHit>& out) override { out.clear(); }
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

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: melee_manager_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    const bool verbose = argc > 4 && std::strcmp(argv[4], "-v") == 0;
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
        for (int fr = 0; fr < 150; ++fr) {
            swing.frameStart(kDt);
            const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
            if (c == nullptr) break;
            eh.attack = true;
            eh.time = c->Time();
            eh.impact = 0.25f;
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
            enemyFrame();  // the bot host's frame: places the ped it drives
            if (joinFrame < 0 && mgr.joined(0)) joinFrame = fr;
            if (mgr.joined(0)) {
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
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("melee_manager_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
