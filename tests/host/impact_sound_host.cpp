// The victim's sounds of a melee impact without a game (docs/re/hit-effects.md sections 3 and 7): the event ApplySounds 0xaf6ac0 sends the victim
// (ImpactConduitEvent, gta/plugin/src/msm2host/conduit.cpp) answered by the install's enemy Conduits (the host's list: hero_audio.cpp kEnemyConduits), for the
// payloads of Peter's clips: a plain punch, a named AudioAttackType (UppercutLauncher, SwingKick: the special impact sounds), a killing hit.
//   impact_sound_host <MSM2 install>
#include <algorithm>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "conduit.h"
#include "wwise_engine.h"

using namespace msm2host;

namespace {

int fails = 0;
void Check(bool ok, const std::string& what) {
    std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what.c_str());
    fails += !ok;
}

using Payload = std::vector<std::pair<uint32_t, uint32_t>>;
uint32_t H(const char* name) { return msm2::assets::NameHash(name); }
// A SyncedAnimImpactDataHero payload as the baked clip events hold it: enums and the nested AudioAttackType's EnumValue by the crc32 of the name.
Payload Impact(const char* tool, const char* joint, const char* level, const char* attack) {
    Payload p = {{H("ImpactJoint"), H(joint)}, {H("ImpactLevel"), H(level)}, {H("ImpactLocation"), H("kImpact_Head")}, {H("ImpactTool"), H(tool)}};
    if (attack) p.insert(p.begin(), {{H("EnumAsset"), H("enums/hero_audio_melee_attack_type.dynamicenum")}, {H("EnumValue"), H(attack)}});
    return p;
}

struct Answer {
    std::set<uint32_t> sounds;
    std::set<std::pair<uint32_t, uint32_t>> switches;
};
Answer Respond(Conduits& c, const Payload& p, bool dead, double now) {
    ConduitEvent e;
    const char* level = nullptr;
    if (!ImpactConduitEvent(p, dead, &e, &level)) throw std::runtime_error("no impact event");
    std::vector<ConduitResponse> rs;
    c.respond(e, now, rs);
    Answer a;
    for (const ConduitResponse& r : rs) {
        if (r.type == ConduitResponse::Type::Sound && r.id) a.sounds.insert(r.id);
        if (r.type == ConduitResponse::Type::Switch) a.switches.insert({r.group, r.id});
    }
    return a;
}
bool Same(const Answer& a, std::initializer_list<const char*> names) {
    std::set<uint32_t> want;
    for (const char* n : names) want.insert(WwiseId(n));
    return a.sounds == want;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: impact_sound_host <MSM2 install>\n");
        return 2;
    }
    try {
        const msm2::assets::Archives archives(argv[1]);
        const std::vector<std::string> conduits = {"conduit/characters/enemy/enm_aud_vanity_hunter_default/enm_aud_vanity_hunter_default.conduit",
                                                   "conduit/characters/enemy/enm_aud_thug_melee/enm_aud_shared.conduit",
                                                   "conduit/characters/enemy/enm_I20_Thug_Combat/enm_I20_Thug_Combat.conduit"};
        Conduits c(archives, conduits, [](const std::string&, const std::string& name) {
            if (name == "kAssetName") return ConduitValue::Str("characters/enemy/enm_kraven_unarmed/actors/enm_kraven_melee.actor");
            if (name == "kHeroCharacterName") return ConduitValue::Str("Spider-Man");
            return ConduitValue::Num(0);
        });
        double now = 10.0;
        const auto next = [&] { return now += 1.0; };  // past every filter's cooldown
        {
            const Answer a = Respond(c, Impact("kPunch", "igLoc_handCenter_L", "kImpact_Light", nullptr), false, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_punch", "CHR_HERO_melee_impact_punch"}),
                  "a plain left punch: the hunter's damage foley, the punch haptic and the hero's punch impact (MSM2's take dev/claude_audio_combat frame 3423)");
            Check(a.switches.count({WwiseId("HAPTICFISTPUNCHPAN"), WwiseId("HAPTICFISTPUNCHPAN_LEFT")}) == 1, "with the haptic's pan switch to the left");
        }
        {
            const Answer a = Respond(c, Impact("kPunch", "igLoc_handCenter_L", "kImpact_Heavy", "UppercutLauncher"), false, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "CHR_SPIH_Melee_Impact_Punch_Launcher", "HAP_Hero_melee_impact_punch"}),
                  "the uppercut launcher (AudioAttackType UppercutLauncher): its own impact sound and the haptic, not the plain punch's impact");
            Check(a.switches.empty(), "and no pan switch (the HAP Left / Right filters need attack type 0)");
        }
        {
            const Answer a = Respond(c, Impact("kKick", "igLoc_toe_r", "kImpact_Heavy", "SwingKick"), false, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "CHR_SPIH_Melee_Impact_Kick_SwingKick", "HAP_Hero_melee_impact_kick"}), "the swing kick (AudioAttackType SwingKick): its own impact sound and the kick haptic");
        }
        {
            const Answer a = Respond(c, Impact("kPunch", "igLoc_handCenter_R", "kImpact_Heavy", "DiveCrash"), false, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "CHR_SPIH_Melee_Impact_Punch_DiveCrash", "HAP_Hero_melee_impact_punch"}), "the dive crash (AudioAttackType DiveCrash): its own impact sound");
        }
        {
            const Answer a = Respond(c, Impact("kKick", "igLoc_toe_l", "kImpact_Heavy", "FastKick"), false, next());
            Check(a.sounds.count(WwiseId("CHR_SPIH_Melee_Impact_Kick_FastKick")) == 1 && a.sounds.count(WwiseId("CHR_HERO_melee_impact_kick")) == 0,
                  "the fast kick (AudioAttackType FastKick): its own impact sound, not the plain kick's");
        }
        {
            // dev/hitfx-1 frame 11283 (Combo_Wall_1's punch kills): ENM_NV_DEATH_MASTER, then the impact's Dmg_Med, killing haptic and death foley.
            std::vector<ConduitResponse> rs;
            c.respond(DeathConduitEvent(), next(), rs);
            std::set<uint32_t> sounds;
            for (const ConduitResponse& r : rs)
                if (r.type == ConduitResponse::Type::Sound && r.id) sounds.insert(r.id);
            Check(sounds == std::set<uint32_t>{WwiseId("ENM_NV_DEATH_MASTER")}, "the victim's kStandard DeathEvent: the enemy's death voice and nothing else");
        }
        {
            const Answer a = Respond(c, Impact("kPunch", "igLoc_handCenter_L", "kImpact_Heavy", "UppercutLauncher"), true, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_punch_killing_impact", "Play_FOL_Enemy_Impact_Death"}),
                  "a killing uppercut: the killing impact's haptic and the death foley (the special filter needs IsDead 0)");
        }
        {
            const Answer a = Respond(c, Impact("kKick", "igLoc_toe_r", "kImpact_Medium", nullptr), false, next());
            Check(Same(a, {"CHR_ENM_Hunter_Dmg_Med", "HAP_Hero_melee_impact_kick", "CHR_HERO_melee_impact_kick"}) &&
                      a.switches.count({WwiseId("HAPTICFOOTKICKPAN"), WwiseId("HAPTICFOOTKICKPAN_RIGHT")}) == 1,
                  "a plain right kick: the kick haptic panned right and the hero's kick impact");
        }
    } catch (const std::exception& e) {
        std::printf("FAIL  exception: %s\n", e.what());
        return 1;
    }
    std::printf("impact_sound_host: %s\n", fails ? "FAIL" : "PASS");
    return fails ? 1 : 0;
}
