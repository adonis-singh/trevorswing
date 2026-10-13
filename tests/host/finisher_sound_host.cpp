// The sounds of a finisher's messages on the host without a game (docs/log/claude-finsound.md): the events MSM2 posts around an active finisher, answered by the
// install's Conduits the way HeroAudio does -- the hero's (HeroConduits) and the target's (EnemyConduits):
//   HeroActiveFinisherStartedEvent / CompleteEvent  Finisher_Start + state FINISHER_STATE FINISHER_ON / Finisher_Stop + state RETURN  (hero_aud_shared, sender the local hero)
//   HeroActiveFinisherPossibleEvent                 HAP_UI_FinisherAvailibility
//   HeroTimeScaleDecreasing / IncreasingStartEvent  Play_FOL_Hero_Combat_TimeScale_Takedown / Stop_FOL_... on the channel kHeroMeleeKill only
//   ActiveFinisherStarted / FinishedVictimSideEvent  CHR_ENM_IsFinisherTarget_On / _Off (enm_aud_shared)
//   finisher_sound_host <MSM2 install>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "actor_events.h"
#include "conduit.h"
#include "wwise_engine.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

struct Answer {
    std::vector<uint32_t> sounds;
    std::set<std::pair<uint32_t, uint32_t>> states;
};
// The event as a ported state or the watcher sends it (actor_events.h): the payload's +0x138 word, decoded by the class's reflected layout.
Answer Send(Conduits& c, uint32_t hash, uint32_t word, double now) {
    ActorEvent a{hash, {}};
    std::memcpy(a.payload.data() + 0x138, &word, 4);
    std::vector<ConduitResponse> rs;
    c.respond(DecodeActorEvent(a.hash, a.payload.data()), now, rs);
    Answer r;
    for (const ConduitResponse& x : rs) {
        if (std::getenv("DBG")) std::printf("      response type %d id %08x group %08x\n", int(x.type), x.id, x.group);
        if (x.type == ConduitResponse::Type::Sound && x.id) r.sounds.push_back(x.id);
        if (x.type == ConduitResponse::Type::State) r.states.insert({x.group, x.id});
    }
    return r;
}
bool Only(const Answer& a, const char* sound) { return a.sounds.size() == 1 && a.sounds[0] == WwiseId(sound); }

constexpr uint32_t kHeroMeleeKill = 21, kHeroTimeScale = 20;  // the TimeScale channel enum (data/re/enums.tsv d4d128f9)

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: finisher_sound_host <MSM2 install>\n");
        return 2;
    }
    try {
        const msm2::assets::Archives archives(argv[1]);
        auto hero = HeroConduits(archives, [] { return std::string("Concrete"); });
        auto enemy = EnemyConduits(archives);
        double now = 10.0;
        const auto next = [&] { return now += 1.0; };  // past every filter's cooldown
        {
            const Answer a = Send(*hero, 0x259ccc86, 1, next());
            Check(Only(a, "Finisher_Start") && a.states.count({WwiseId("FINISHER_STATE"), WwiseId("FINISHER_ON")}) == 1,
                  "HeroActiveFinisherStartedEvent: Finisher_Start and the state FINISHER_STATE = FINISHER_ON");
        }
        {
            const Answer a = Send(*hero, 0xfbcbf4a2, 1, next());
            std::printf("      sounds %zu states:", a.sounds.size());
            for (const auto& [g, v] : a.states) std::printf(" %08x=%08x", g, v);
            std::printf(" (want %08x=%08x)\n", WwiseId("FINISHER_STATE"), WwiseId("RETURN"));
            Check(Only(a, "Finisher_Stop") && a.states.count({WwiseId("FINISHER_STATE"), WwiseId("RETURN")}) == 1,
                  "HeroActiveFinisherCompleteEvent: Finisher_Stop and the state FINISHER_STATE = RETURN");
        }
        Check(Only(Send(*hero, 0xf1d2f487, 0, next()), "HAP_UI_FinisherAvailibility"), "HeroActiveFinisherPossibleEvent (the lock-on): HAP_UI_FinisherAvailibility");
        Check(Only(Send(*hero, 0x9526af7e, kHeroMeleeKill, next()), "Play_FOL_Hero_Combat_TimeScale_Takedown"),
              "HeroTimeScaleDecreasingStartEvent on kHeroMeleeKill: Play_FOL_Hero_Combat_TimeScale_Takedown");
        Check(Only(Send(*hero, 0x898032ff, kHeroMeleeKill, next()), "Stop_FOL_Hero_Combat_TimeScale_Takedown"),
              "HeroTimeScaleIncreasingStartEvent on kHeroMeleeKill: Stop_FOL_Hero_Combat_TimeScale_Takedown");
        Check(Send(*hero, 0x9526af7e, kHeroTimeScale, next()).sounds.empty(), "a fall on another channel (kHeroTimeScale): no takedown sound");
        Check(Send(*hero, 0x898032ff, kHeroTimeScale, next()).sounds.empty(), "a rise on another channel: no takedown sound");
        Check(Only(Send(*enemy, 0xa8b23d43, 1, next()), "CHR_ENM_IsFinisherTarget_On"), "ActiveFinisherStartedVictimSideEvent: CHR_ENM_IsFinisherTarget_On");
        Check(Only(Send(*enemy, 0xe1f35ae4, 0, next()), "CHR_ENM_IsFinisherTarget_Off"), "ActiveFinisherFinishedVictimSideEvent: CHR_ENM_IsFinisherTarget_Off");
        {  // The landing the bot host sends at the reaction clip's AnimRagdollEvent (enemy.cpp): the body drop at a velocity of 1 and the death's end.
            ActorEvent a{0xcbb1ebd7, {}};
            const float velocity = 1.0f;
            std::memcpy(a.payload.data() + 0x13c, &velocity, 4);
            std::vector<ConduitResponse> rs;
            enemy->respond(DecodeActorEvent(a.hash, a.payload.data()), next(), rs);
            const auto has = [&](const char* n) {
                for (const ConduitResponse& r : rs)
                    if (r.type == ConduitResponse::Type::Sound && r.id == WwiseId(n)) return true;
                return false;
            };
            Check(has("CHR_gbl_BodyImpact_ObjectMaterial_Soft") && has("CHR_ENM_Hunter_cloth_moveMedNorm") && !has("CHR_gbl_bodyimpact_objectmaterial"),
                  "RagdollBodyDropEvent at 1 m/s: CHR_gbl_BodyImpact_ObjectMaterial_Soft and the Hunter's cloth (the take's landing)");
            a.payload.fill(0);
            const float fast = 5.0f;
            std::memcpy(a.payload.data() + 0x13c, &fast, 4);
            rs.clear();
            enemy->respond(DecodeActorEvent(a.hash, a.payload.data()), next(), rs);
            Check(has("CHR_gbl_bodyimpact_objectmaterial") && !has("CHR_gbl_BodyImpact_ObjectMaterial_Soft"), "and at 5 m/s: the harder CHR_gbl_bodyimpact_objectmaterial");
        }
        {
            const Answer a = Send(*enemy, 0x33b7c4b7, 0, next());
            Check(Only(a, "Stop_OBJ_Yanked_Flewby"), "DeathFinishedEvent: Stop_OBJ_Yanked_Flewby");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("finisher_sound_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
