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
    struct Sink final : ClipSink {
        void play(const char*, const char*, float, float, int, float) override {}
        void playBlend(const std::string (&)[3], const std::string (&)[3], const float (&)[3], const float (&)[3], float, float, int) override {}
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
    std::unique_ptr<ClipSink> pedClips(int) override { return std::make_unique<Sink>(); }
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
        mgr.end(&mf);
        Check(!mgr.live(), "the manager ends with the move");
    } catch (const std::exception& e) {
        std::printf("FAIL  %s\n", e.what());
        return 1;
    }
    std::printf("melee_manager_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
