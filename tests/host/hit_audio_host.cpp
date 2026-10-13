// The sounds of a melee hit on the host without a game, per frame from the impact, against MSM2's takes (docs/log/claude-audio-combat.md "Knock-out sound and
// rumble, round one"; the reference is gta/harness/hit_audio_ref.py over dev/hitfx-1 .. 7, dev/camera-4 and dev/camera-6). A synced move runs as
// melee_manager_host runs it: Peter's real hero graph (GraphSwingAnim), the real manager (MeleeManager) and a GTA ped as the guest on the bot host
// (HostEnemies over a fake world). Three sources, each the one MSM2 posts from:
//   hero    the hero clip's SoundEvents (the graph's frame events, what HeroAudio::clipEvent posts on the hero's sound source)
//   impact  the victim's Conduits' answer to the event ApplySounds 0xaf6ac0 sends at the clip's SyncedAnimImpactEvent, with that event's own payload
//           (ImpactConduitEvent, and DeathConduitEvent first at a kill), what HeroAudio::impactSound posts on the ped's object; the controller's rumble is
//           the HAP_ events among them (Wwise Motion, docs/re/rumble.md)
//   victim  the SoundEvents of the reaction clip the ped's bot graph plays (HostEnemies::frame -> sendEnemyClipSound), what HeroAudio::enemyClipSound posts on
//           the ped's object: the struck enemy's pain voice
// A check fails when an event of a case is missing, on the wrong object, or more than kSlack frames off the take's offset. The rig has no hit pause: the take's
// offsets after the impact are later by the pause's frames (0.068 s: 4 frames at 60 Hz), which the comparison adds. kSlack is wide because the takes' numbers
// are medians over a class's clip variants (the take does not name the variant) and the rig draws its own.
//   hit_audio_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "actor_events.h"
#include "conduit.h"
#include "enemy.h"
#include "melee_manager.h"
#include "msm2/anim_impact.h"
#include "msm2/sound_event.h"
#include "mxcsr.h"
#include "swing_anim_graph.h"
#include "wwise_engine.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

constexpr uint32_t kSoundEvent = 0x3609711f;
constexpr float kDt = 1.0f / 60.0f;
constexpr int kSlack = 4;
constexpr int kPauseFrames = 4;  // the hit pause of an ordinary hit, 0.068 s (docs/re/hit-pause.md): the clips stand still for it in the takes

struct FakeWorld final : World {
    std::map<int, Mat4> ped;
    struct Sink final : ClipSink {
        void play(const char*, const char*, float, float, int, float) override {}
        void playBlend(const std::string (&)[3], const std::string (&)[3], const float (&)[3], const float (&)[3], float, float, int) override {}
        void setWeights(const float (&)[3]) override {}
        void setTimes(const float (&)[3]) override {}
        void setRate(float) override {}
        void stop(float) override {}
        bool load(const char*) override { return true; }
    };
    void hitPed(const PedHit&) override {}
    void takePed(int) override {}
    Mat4 pedMatrix(int p) override { return ped[p]; }
    void placePed(int p, const Mat4& m) override { ped[p] = m; }
    std::unique_ptr<ClipSink> pedClips(int) override { return std::make_unique<Sink>(); }
    bool pedDead(int) override { return false; }
    void releasePed(int, bool, const Vec3&) override {}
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

struct Post {
    int frame;  // since the move's start
    uint32_t id;
};
struct Run {
    int impact = -1;  // the frame the hero's clip crossed its first SyncedAnimImpactEvent
    std::vector<std::pair<uint32_t, uint32_t>> payload;
    std::vector<float> dropVelocity;  // the RagdollBodyDropEvents' Velocity
    std::vector<Post> hero, victim, events;  // events: the actor events sent to the ped (hash)
    int frames = 0;
};

// One synced move of heroClass with the ped as its guest in guestClass (melee_manager_host's RunMove, with the sounds read).
// lead: the hero clip's time ahead of the 60 Hz grid (its first step is longer by it), so the clip is that far past its impact on the impact's frame.
// dropManager: the frame the move's manager is removed before the guest's start (-1: it stays).
Run RunMove(HostEnemies& enemies, const char* graphDir, const char* install, int ped, uint32_t heroClass, uint32_t guestClass, float lead = 0.0f, int dropManager = -1) {
    FakeWorld w;
    GraphSwingAnim swing(graphDir, install, "peter");
    MeleeManager mgr;
    Mat4 hero = At(0.0f, -0.65f);
    w.ped[ped] = At(0.0f, 0.0f, 3.14159265f);
    EnemyHero eh;
    eh.world = hero;
    double now = 0.0;
    enemies.frame(w, now += double(kDt), kDt, eh);
    takeEnemyClipSounds();
    swing.heroGraph().Request(heroClass, -1.0f);
    swing.frameStart(0.0f);
    const msm2::animgraph::Instance* clip = swing.heroGraph().Current(0);
    if (!clip || clip->cls->hash() != heroClass) throw std::runtime_error("the hero's class does not play");
    const auto impacts = swing.heroGraph().EventsOf(*clip, msm2::animimpact::kImpactEvent);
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
    Run r;
    for (int fr = 0; fr < 150; ++fr) {
        swing.frameStart(fr == 0 ? kDt + lead : kDt);
        const msm2::animgraph::Instance* c = swing.heroGraph().Current(0);
        if (c == nullptr || c->cls->hash() != heroClass) break;
        for (const auto& e : swing.heroGraph().Events()) {
            if (e.ev->type != kSoundEvent || !e.ev->authored) continue;
            const auto s = msm2::audio::BindAuthoredSoundEvent(*e.ev->authored);
            if (s && s->id) r.hero.push_back({fr, s->id});
        }
        // The impact as HostWam takes it: the frame the clip's time reaches its first SyncedAnimImpactEvent (Combo_Ground_2's is not among the graph's
        // frame events in this rig).
        if (r.impact < 0 && !impacts.empty() && c->Time() >= impacts.front().time) r.impact = fr, r.payload = impacts.front().ev->fields;
        eh.attack = true;
        eh.time = c->Time();
        eh.impact = impacts.empty() ? -1.0f : impacts.front().time;
        eh.release = -1.0f;
        eh.guestClass = guestClass;
        eh.guests = {ped};
        eh.world = hero;
        eh.dt = kDt;
        mf.hero = hero;
        if (fr == dropManager) mgr.end(&mf);
        if (mgr.live()) {
            mgr.frame(mf);
            Vec3 disp{}, face{};
            mgr.motion(mf, &disp, &face);
            hero.r[3].x += disp.x, hero.r[3].y += disp.y, hero.r[3].z += disp.z;
        }
        enemies.frame(w, now += double(kDt), kDt, eh);
        for (const EnemyClipSound& s : takeEnemyClipSounds())
            if (s.ped == ped) r.victim.push_back({fr, s.id});
        for (const EnemyActorEvent& a : takeEnemyActorEvents())
            if (a.ped == ped) {
                r.events.push_back({fr, a.hash});
                float v = 0;
                std::memcpy(&v, a.payload.data() + 0x13c, 4);
                if (a.hash == 0xcbb1ebd7) r.dropVelocity.push_back(v);
            }
        r.frames = fr + 1;
    }
    mgr.end(&mf);
    // The bot's reaction runs on after the hero's clip.
    eh.attack = false;
    eh.guests.clear();
    for (int fr = r.frames; fr < r.frames + 90; ++fr) {
        enemies.frame(w, now += double(kDt), kDt, eh);
        for (const EnemyClipSound& s : takeEnemyClipSounds())
            if (s.ped == ped) r.victim.push_back({fr, s.id});
        for (const EnemyActorEvent& a : takeEnemyActorEvents())
            if (a.ped == ped) {
                r.events.push_back({fr, a.hash});
                float v = 0;
                std::memcpy(&v, a.payload.data() + 0x13c, 4);
                if (a.hash == 0xcbb1ebd7) r.dropVelocity.push_back(v);
            }
    }
    return r;
}

std::map<uint32_t, std::string> g_names;
uint32_t Id(const char* name) {
    const uint32_t id = WwiseId(name);
    g_names[id] = name;
    return id;
}
std::string NameOf(uint32_t id) {
    const auto it = g_names.find(id);
    char hex[16];
    std::snprintf(hex, sizeof hex, "%08x", id);
    return it == g_names.end() ? hex : it->second;
}

struct Answer {
    std::vector<uint32_t> sounds;  // in the order posted
    std::set<std::pair<uint32_t, uint32_t>> switches;
};
// HeroAudio::impactSound's posts for the payload: the kStandard DeathEvent first at a kill outside a finisher, then the impact event.
Answer Impact(Conduits& c, const std::vector<std::pair<uint32_t, uint32_t>>& payload, bool dead, bool finisher, double now) {
    Answer a;
    std::vector<ConduitResponse> rs;
    if (dead && !finisher) c.respond(DeathConduitEvent(), now, rs);
    ConduitEvent e;
    const char* level = nullptr;
    if (ImpactConduitEvent(payload, dead, &e, &level)) c.respond(e, now, rs);
    for (const ConduitResponse& r : rs) {
        if (r.type == ConduitResponse::Type::Sound && r.id) a.sounds.push_back(r.id);
        if (r.type == ConduitResponse::Type::Switch) a.switches.insert({r.group, r.id});
    }
    return a;
}
bool Has(const Answer& a, const char* name) { return std::find(a.sounds.begin(), a.sounds.end(), Id(name)) != a.sounds.end(); }

// An event of MSM2's take: who posts it, the frames from the impact (60 Hz; the median over the take's impacts), and whether the clips' hit pause lies between.
struct Want {
    const char* who;  // "hero" / "victim"
    const char* name;
    int offset;
};
struct Case {
    const char* name;
    uint32_t heroClass, guestClass;
    const char* take;  // where the reference comes from
    std::vector<Want> wants;
    std::vector<const char*> hit, kill;  // the impact's Conduit sounds of a hit that does not kill / that kills, on the victim
};

void RunCase(HostEnemies& enemies, Conduits& conduits, const char* const* argv, const Case& k, double& now, bool verbose) {
    const Run r = RunMove(enemies, argv[1], argv[2], 7, k.heroClass, k.guestClass);
    std::printf("\n%s (%s): %d frames, impact on frame %d\n", k.name, k.take, r.frames, r.impact);
    Check(r.impact >= 0, std::string(k.name) + ": the hero's clip crosses its SyncedAnimImpactEvent");
    if (r.impact < 0) return;
    for (const Post& p : r.hero) std::printf("   hero   %+4d  %s\n", p.frame - r.impact, NameOf(p.id).c_str());
    const Answer hit = Impact(conduits, r.payload, false, false, now += 1.0), kill = Impact(conduits, r.payload, true, false, now += 1.0);
    for (uint32_t id : hit.sounds) std::printf("   impact   +0  %s\n", NameOf(id).c_str());
    for (const auto& [g, v] : hit.switches) std::printf("   impact   +0  switch %s = %s\n", NameOf(g).c_str(), NameOf(v).c_str());
    for (uint32_t id : kill.sounds) std::printf("   kill     +0  %s\n", NameOf(id).c_str());
    for (const Post& p : r.victim) std::printf("   victim %+4d  %s\n", p.frame - r.impact, NameOf(p.id).c_str());
    for (const Want& w : k.wants) {
        const std::vector<Post>& posts = std::strcmp(w.who, "hero") == 0 ? r.hero : r.victim;
        const uint32_t id = Id(w.name);
        int best = 1 << 20;
        for (const Post& p : posts) {
            if (p.id != id) continue;
            // The take's frame of an event after the impact is the rig's plus the hit pause.
            // An event of the impact's own frame comes before or after the pause by the frame's phase: the nearer one counts.
            for (const int host : {p.frame - r.impact + (p.frame > r.impact ? kPauseFrames : 0), p.frame - r.impact + (p.frame >= r.impact ? kPauseFrames : 0)})
                if (std::abs(host - w.offset) < std::abs(best - w.offset)) best = host;
        }
        char line[256];
        std::snprintf(line, sizeof line, "%s: %s on the %s's object %+d frames from the impact (MSM2 %+d)", k.name, w.name, w.who, best == 1 << 20 ? 0 : best, w.offset);
        Check(best != 1 << 20 && std::abs(best - w.offset) <= kSlack, best == 1 << 20 ? std::string(k.name) + ": " + w.name + " is not posted on the " + w.who + "'s object" : line);
        // The wrong object: the same event on the other side.
        const std::vector<Post>& other = std::strcmp(w.who, "hero") == 0 ? r.victim : r.hero;
        bool wrong = false;
        for (const Post& p : other) wrong |= p.id == id;
        if (wrong) Check(false, std::string(k.name) + ": " + w.name + " is also posted on the other object");
    }
    bool hitOk = hit.sounds.size() == k.hit.size(), killOk = kill.sounds.size() == k.kill.size();
    for (const char* n : k.hit) hitOk &= Has(hit, n);
    for (const char* n : k.kill) killOk &= Has(kill, n);
    Check(hitOk, std::string(k.name) + ": the victim's Conduits answer a hit that does not kill with MSM2's sounds and no other");
    Check(killOk, std::string(k.name) + ": and a killing hit with the death voice first, the killing haptic and the death foley");
    if (!kill.sounds.empty()) Check(kill.sounds.front() == Id("ENM_NV_DEATH_MASTER"), std::string(k.name) + ": ENM_NV_DEATH_MASTER is the first post of the kill's frame");
    (void)verbose;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: hit_audio_host <anim graph dir> <MSM2 install> <react_hunter.twam> [-v]\n");
        return 2;
    }
    const bool verbose = argc > 4 && std::strcmp(argv[4], "-v") == 0;
    GameMxcsr game;
    try {
        for (const char* n : {"Play_Hero_Melee_Whoosh_Kick_Heavy", "Play_Hero_Melee_Whoosh_Kick_Light", "Play_Hero_Melee_Whoosh_Punch_Light", "Play_Hero_Melee_Whoosh_Punch_Heavy",
                              "Play_Hero_Foley_Swoosh_Light", "Play_Hero_Foley_Swoosh_Medium", "HERO_NV_ATTACK_MASTER", "HERO_NV_ATTACK_LARGE_MASTER", "ENM_NV_PAIN_MEDIUM_MASTER",
                              "ENM_NV_PAIN_SMALL_MASTER", "ENM_NV_PAIN_LAUNCH_MASTER", "ENM_NV_DEATH_MASTER", "CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_punch",
                              "HAP_Hero_melee_impact_kick", "CHR_HERO_melee_impact_punch", "CHR_HERO_melee_impact_kick", "HAP_Hero_melee_impact_punch_killing_impact",
                              "HAP_Hero_melee_impact_kick_killing_impact", "Play_FOL_Enemy_Impact_Death", "CHR_SPIH_Melee_Impact_Punch_Launcher", "HAPTICFISTPUNCHPAN",
                              "HAPTICFISTPUNCHPAN_LEFT", "HAPTICFISTPUNCHPAN_RIGHT", "HAPTICFOOTKICKPAN", "HAPTICFOOTKICKPAN_LEFT", "HAPTICFOOTKICKPAN_RIGHT"})
            Id(n);
        const msm2::assets::Archives archives(argv[2]);
        // The host's enemy Conduit list and globals (hero_audio.cpp kEnemyConduits).
        Conduits conduits(archives,
                          {"conduit/characters/enemy/enm_aud_vanity_hunter_default/enm_aud_vanity_hunter_default.conduit",
                           "conduit/characters/enemy/enm_aud_thug_melee/enm_aud_shared.conduit", "conduit/characters/enemy/enm_I20_Thug_Combat/enm_I20_Thug_Combat.conduit"},
                          [](const std::string&, const std::string& name) {
                              if (name == "kAssetName") return ConduitValue::Str("characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor");
                              if (name == "kHeroCharacterName") return ConduitValue::Str("Spider-Man");
                              return ConduitValue::Num(0);
                          });
        HostEnemies enemies(argv[1], argv[2], argv[3]);
        double now = 10.0;
        const std::vector<const char*> kickHit = {"CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_kick", "CHR_HERO_melee_impact_kick"},
                                       kickKill = {"ENM_NV_DEATH_MASTER", "CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_kick_killing_impact", "Play_FOL_Enemy_Impact_Death"},
                                       punchKill = {"ENM_NV_DEATH_MASTER", "CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_punch_killing_impact", "Play_FOL_Enemy_Impact_Death"};
        // The takes' medians (hit_audio_ref.py): Combo_Ground_1 65 hits and 2 kills, Combo_Ground_3 20 and 3, Combo_Ender_Ground_v1 4.
        const std::vector<Case> cases = {
            {"Combo_Ground_1", 0x017bc414, 0xce19693f, "65 hits of dev/hitfx-1 .. 7, camera-4, camera-6",
             {{"hero", "Play_Hero_Melee_Whoosh_Kick_Heavy", -11}, {"hero", "HERO_NV_ATTACK_MASTER", +4}, {"victim", "ENM_NV_PAIN_MEDIUM_MASTER", +5}}, kickHit, kickKill},
            // Combo_Ground_2 (0x987295ae; MSM2, 51 hits: HERO_NV_ATTACK_LARGE_MASTER -9, Play_Hero_Melee_Whoosh_Punch_Light -6, the victim's pain +6) is not
            // run: its class picks its clip by graph tags this rig does not set and plays a clip without events. The host's game sessions have it.
            {"Combo_Ground_3", 0xef75a538, 0x20170813, "20 hits, 3 kills",
             {{"hero", "Play_Hero_Foley_Swoosh_Light", -13}, {"hero", "Play_Hero_Melee_Whoosh_Kick_Light", -2}, {"hero", "HERO_NV_ATTACK_LARGE_MASTER", 0},
              {"victim", "ENM_NV_PAIN_MEDIUM_MASTER", +9}},
             kickHit, kickKill},
            {"Combo_Ender_Ground_v1", 0x5fbfa82e, 0xfa5b1d05, "4 hits",
             {{"hero", "Play_Hero_Melee_Whoosh_Kick_Heavy", -8}, {"hero", "Play_Hero_Foley_Swoosh_Light", -6}, {"hero", "HERO_NV_ATTACK_LARGE_MASTER", -2}}, kickHit, kickKill},
            // The launcher: 8 impacts with its own impact sound in dev/hitaudio-1 .. 3 (3 lift the enemy, 4 are tanked, kTanked). The lifted enemy's
            // ENM_NV_PAIN_LAUNCH_MASTER comes +6, +6 and +3 frames after the impact (hitaudio-1 5340, hitaudio-2 7096 and 8343): the SoundEvent of its
            // reaction clip 0.011 s after the clip's impact time, where the manager's Start puts the clip (0.6667 s at the hero's 0.2000 / 0.4000 s).
            {"KnockUp_Attack", 0xbe4293d7, 0x71203efc, "8 hits of dev/hitaudio-1 .. 3",
             {{"hero", "Play_Hero_Melee_Whoosh_Punch_Heavy", -7}, {"hero", "HERO_NV_ATTACK_LARGE_MASTER", -6}, {"victim", "ENM_NV_PAIN_LAUNCH_MASTER", +5}},
             {"CHR_ENM_Hunter_Dmg_Med", "CHR_SPIH_Melee_Impact_Punch_Launcher", "HAP_Hero_melee_impact_punch"}, punchKill},
        };
        for (const Case& k : cases) RunCase(enemies, conduits, argv, k, now, verbose);
        // ---- the lifted enemy's voice where the guest's start is not on the grid of the plain case
        {
            const uint32_t voice = Id("ENM_NV_PAIN_LAUNCH_MASTER");
            const auto voices = [&](const Run& r, int* at) {
                int n = 0;
                for (const Post& p : r.victim)
                    if (p.id == voice) *at = n++ ? *at : p.frame - r.impact;
                return n;
            };
            // The host's hero clip may be up to a frame past its impact at the guest's start (MSM2's stands on it): 0.0125 s past, the guest's clip starts at
            // 0.6792 s, after the voice's 0.6784 s. It is posted with the guest's first step all the same.
            int at = 99;
            const Run late = RunMove(enemies, argv[1], argv[2], 7, 0xbe4293d7, 0x71203efc, 0.0125f);
            const int n = voices(late, &at);
            std::printf("\nKnockUp_Attack, the hero's clip 0.0125 s past its impact at the guest's start: ENM_NV_PAIN_LAUNCH_MASTER %d time(s), %+d frames from the impact\n", n, at);
            Check(late.impact >= 0 && n == 1 && at == 0, "a guest that starts past its clip's voice still posts it, once, with its first step");
            const auto ids = [](const Run& r) {
                std::vector<uint32_t> v;
                for (const Post& p : r.victim) v.push_back(p.id);
                return v;
            };
            const Run plain = RunMove(enemies, argv[1], argv[2], 7, 0xbe4293d7, 0x71203efc);
            Check(!plain.victim.empty() && ids(late) == ids(plain), "and its posts are the plain start's, in order (" + std::to_string(late.victim.size()) + " of " + std::to_string(plain.victim.size()) + ")");
            // The move's manager removed before the impact: the guest starts by itself, at the same clip time.
            at = 99;
            const Run alone = RunMove(enemies, argv[1], argv[2], 7, 0xbe4293d7, 0x71203efc, 0.0f, 10);
            const int m = voices(alone, &at);
            std::printf("KnockUp_Attack, the manager removed 10 frames in: ENM_NV_PAIN_LAUNCH_MASTER %d time(s), %+d frames from the impact\n", m, at);
            Check(alone.impact >= 0 && m == 1 && at == 0, "a guest whose move lost its manager starts its clip at the same time: the voice once, with its first step");
        }
        // ---- the hit pause's frames: a step of 0 selects the last step's clip events again, which is what the game posted on every paused frame when the
        // impact fell on the frame of the hero's effort voice (sessions aud-kill-20261013-055020, aud-kill2: 6b07027c;8f91b385 four times). A held frame
        // (frameHeld, what Ported::animAdvance runs in the pause) delivers none, and the step after it does not bring them back.
        {
            GraphSwingAnim swing(argv[1], argv[2], "peter");
            const auto sounds = [&] {
                std::vector<uint32_t> ids;
                for (const auto& e : swing.heroGraph().Events()) {
                    if (e.ev->type != kSoundEvent || !e.ev->authored) continue;
                    const auto b = msm2::audio::BindAuthoredSoundEvent(*e.ev->authored);
                    if (b && b->id) ids.push_back(b->id);
                }
                return ids;
            };
            swing.heroGraph().Request(0x017bc414, -1.0f);  // Combo_Ground_1
            swing.frameStart(0.0f);
            const uint32_t voice = Id("HERO_NV_ATTACK_MASTER");
            int at = -1;
            for (int fr = 0; fr < 60 && at < 0; ++fr) {
                swing.frameStart(kDt);
                for (uint32_t id : sounds()) at = id == voice ? fr : at;
            }
            Check(at >= 0, "Combo_Ground_1's HERO_NV_ATTACK_MASTER comes on a frame of its clip");
            const std::vector<uint32_t> first = sounds();
            int held = 0;
            for (int i = 0; i < 4; ++i) {  // the pause: 0.068 s
                swing.frameHeld();
                held += int(sounds().size());
            }
            Check(held == 0, "the four held frames of the hit pause deliver no clip SoundEvent (" + std::to_string(held) + " delivered)");
            swing.frameStart(kDt);
            bool again = false;
            for (uint32_t id : sounds()) again |= id == voice;
            Check(!again, "and the first step after the pause does not deliver the voice again");
            // The cause, shown: the same clip one step further with a plain step of 0.
            GraphSwingAnim plain(argv[1], argv[2], "peter");
            plain.heroGraph().Request(0x017bc414, -1.0f);
            plain.frameStart(0.0f);
            for (int fr = 0; fr <= at; ++fr) plain.frameStart(kDt);
            plain.frameStart(0.0f);
            size_t repeated = 0;
            for (const auto& e : plain.heroGraph().Events()) repeated += e.ev->type == kSoundEvent;
            std::printf("   a step of 0 on that frame delivers %zu SoundEvent(s) again (the last step's: %zu)\n", repeated, first.size());
            Check(repeated == first.size() && repeated > 0, "a plain step of 0 repeats the last step's SoundEvents (why the pause needs its own frame)");
        }
        // The air combo: no take has one (dev/hitaudio-1 .. 3: the hero never follows a lifted enemy up), so the host's posts are printed for a take to come.
        const std::vector<Case> open = {
            {"Combo_Air_1", 0xa8703c07, 0x84346e2f, "no take", {}, {}, {}},
            {"Combo_Air_2", 0x31796dbd, 0x1d3d3f95, "no take", {}, {}, {}},
            {"Combo_Air_3", 0x467e5d2b, 0x6a3a0f03, "no take", {}, {}, {}},
        };
        for (const Case& k : open) {
            const Run r = RunMove(enemies, argv[1], argv[2], 7, k.heroClass, k.guestClass);
            std::printf("\n%s (%s): %d frames, impact on frame %d\n", k.name, k.take, r.frames, r.impact);
            for (const Post& p : r.hero) std::printf("   hero   %+4d  %s\n", p.frame - r.impact, NameOf(p.id).c_str());
            if (r.impact >= 0) {
                const Answer hit = Impact(conduits, r.payload, false, false, now += 1.0), kill = Impact(conduits, r.payload, true, false, now += 1.0);
                for (uint32_t id : hit.sounds) std::printf("   impact   +0  %s\n", NameOf(id).c_str());
                for (const auto& [g, v] : hit.switches) std::printf("   impact   +0  switch %s = %s\n", NameOf(g).c_str(), NameOf(v).c_str());
                for (uint32_t id : kill.sounds) std::printf("   kill     +0  %s\n", NameOf(id).c_str());
                if (!k.hit.empty()) {
                    bool ok = hit.sounds.size() == k.hit.size();
                    for (const char* n : k.hit) ok &= Has(hit, n);
                    Check(ok, std::string(k.name) + ": the install's Conduits answer its impact payload with the launcher's own impact sound and the punch haptic");
                }
            }
            for (const Post& p : r.victim) std::printf("   victim %+4d  %s\n", p.frame - r.impact, NameOf(p.id).c_str());
            Check(r.impact >= 0, std::string(k.name) + ": the hero's clip crosses its SyncedAnimImpactEvent");
        }
        // ---- the finisher's landing (docs/log/claude-finsound.md): the synced reaction's AnimRagdollEvent sends the ped RagdollBodyDropEvent and DeathFinishedEvent
        // (the take's CHR_gbl_BodyImpact_ObjectMaterial_Soft and Stop_OBJ_Yanked_Flewby), once each, together, at the clip's event time (React_Kill_v13: 2.217 s).
        {
            const Run r = RunMove(enemies, argv[1], argv[2], 7, 0x95e7ef1d, 0x4004028f);
            int drops = 0, finished = 0, dropAt = -1, finishedAt = -1;
            for (const Post& p : r.events) {
                if (p.id == 0xcbb1ebd7) ++drops, dropAt = p.frame;
                if (p.id == 0x33b7c4b7) ++finished, finishedAt = p.frame;
            }
            std::printf("\nKill_v13: RagdollBodyDropEvent %d time(s) at frame %d, DeathFinishedEvent %d at %d\n", drops, dropAt, finished, finishedAt);
            Check(drops == 1 && finished == 1 && dropAt == finishedAt, "Kill_v13: the landing's two events once, on one frame");
            Check(std::abs(float(dropAt) * kDt - 2.217f) < 0.1f, "at the reaction clip's AnimRagdollEvent time (2.217 s)");
            Check(r.dropVelocity.size() == 1 && r.dropVelocity[0] > 0 && r.dropVelocity[0] <= 3.0f, "with a Velocity of 3 m/s or less: the soft body impact");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("\nhit_audio_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
