// A move run on the real melee manager and the bot host over a fake world of GTA peds (takedown_press_host, synced_guest_host): the move's packet reaches the
// bot, the hero's class and the guest's run together, and the result says what the ped did (the clips the bot host sent it, whether it joined the manager).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "audio_trace.h"
#include "enemy.h"
#include "fake_ped_world.h"
#include "melee_manager.h"
#include "swing_anim_graph.h"
#include "wam_press_rig.h"

namespace msm2host::rig {

// A ped `z` metres ahead of the hero, standing, healthy; facing +z (its back to the hero) or -z (facing him).
inline WorldPed Ped(float z, bool backToHero, bool aware) {
    WorldPed p = Rig::FacingPed();
    const float f = backToHero ? 1.0f : -1.0f;
    p.m.r[0] = {f, 0, 0, 0};
    p.m.r[2] = {0, 0, f, 0};
    p.m.r[3] = {0, 0, z, 1};
    p.aware = aware;
    return p;
}

struct PairResult {
    bool threw = false, joined = false;
    int frames = 0;
    float duration = 0, start = 0, closest = 0, maxStep = 0, maxHeroStep = 0, endDistance = 0, maxStepTime = 0, releaseTime = 0;
    bool taken = false, released = false;
    int hits = 0;
    std::vector<std::string> clips;
    std::vector<float> phases;  // what the bot host sent the ped's clip, per frame
    float maxHeight = 0.0f;     // the highest the ped was placed above its start
    int plays = 0;              // the times a clip was started on the ped
    std::string what;
};

// A hosted move on the real melee manager and the bot host: the move's packet reaches the bot (DamageIncoming: a synced reaction asked for there would
// throw), the hero's class and the guest's run together from a hero at the origin and a ped 2 m ahead, until the hero's clip ends. kind / mode: the type
// object's AnchorPosType / AnchorRotType.
// range: the hero graph's kRange tag (0x7e41973b) as HeroWAMUser's attack tags set it before the move (0xfbb590, port/wamuser/attack.cpp); 0 leaves it unset.
inline PairResult RunPair(const char* const* argv, uint32_t heroClass, uint32_t guestClass, const msm2::melee::DamagePacket& packet, const uint8_t* move,
                   int32_t kind, int32_t mode, uint32_t range = 0, uint32_t hitDirection = 0, AudioTrace* audio = nullptr, float impact = -1.0f, int dropAfter = -1, bool dropRepeats = false) {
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
    w.ped[ped].dropAfter = dropAfter;
    w.ped[ped].dropRepeats = dropRepeats;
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
        eh.impact = impact;  // -1: no impact event is read, the packet's hit is the state's (the ped joins at once)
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
    r.taken = fp.taken, r.released = fp.released, r.hits = fp.hits, r.clips = fp.clips, r.phases = fp.phases, r.maxHeight = fp.maxHeight, r.plays = fp.plays;
    return r;
}

inline void Print(const PairResult& r) {
    std::printf("      hero clip %.2f s, %d frames played, ped %.2f m ahead at the start, closest %.2f m, ends %.2f m apart, ped clips:", r.duration, r.frames,
                r.start, r.closest, r.endDistance);
    for (const std::string& c : r.clips) std::printf(" %s", c.c_str());
    std::printf("; hits %d, released %d\n", r.hits, int(r.released));
}

inline bool Played(const PairResult& r, const std::string& prefix) {
    for (const std::string& c : r.clips)
        if (c.rfind(prefix, 0) == 0) return true;
    return false;
}

}  // namespace msm2host::rig
