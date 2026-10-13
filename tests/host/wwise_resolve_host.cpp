// Every Wwise event the web moves, the takedown, the spider sense and the dodge post resolves to media the engine can play (wwise_resolve.h):
//   wwise_resolve_host <MSM2 install>
// docs/log/claude-audio-combat.md round nine: the RB shot's shoot and impact were posted and not heard. Each event has the class it is expected to be in; the run
// fails when one is not (an event that stops resolving, or a new one that does not).
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>

#include "wwise_resolve.h"

using namespace msm2host;

namespace {
enum class Want {
    Plays,     // sounds with media in the bank or the install, at a gain above -60 dB
    NoPlay,    // only stop / state / switch actions: nothing to hear (the loop's stop, the takedown's flag)
    Haptic,    // its sounds are a source plugin (the controller's haptics): no speaker media
    Silent,    // sounds with media whose whole chain is below -60 dB at the host's values (and, "never", at every curve and state value: bestDb)
};
struct Case {
    const char* name;
    Want want;
    std::vector<std::pair<uint32_t, uint32_t>> switches;
    bool never = false;  // Silent only: also at the most favourable curve and state values (the authored level, no parameter can raise it)
};
}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) return std::fprintf(stderr, "usage: wwise_resolve_host <MSM2 install>\n"), 2;
    EventResolver r(argv[1]);
    const std::vector<Case> cases = {
        // round nine: the RB shot (the host sets the Material on a hit; the hand's pan switch is on the hero)
        {"WPN_gdgt_webShooter_bullet_shoot", Want::Plays, {}},
        {"WPN_gdgt_webShooter_bullet_impact", Want::Plays, {{0xe6640542u, WwiseId("kNone")}}},
        {"HAP_Hero_WPN_Web_Shoot_Switch", Want::Haptic, {{0xa305879du, WwiseId("HAPTICSWEBSHOTHANDPAN_RIGHT")}}},
        {"Wpn_Gdgt_Web_Shooter_Splash", Want::Plays, {}},
        {"Wpn_Gdgt_Web_Shooter_Burst", Want::Plays, {}},
        {"WPN_Web_FullyWebbed", Want::Plays, {}},
        {"Stop_OBJ_Yanked_Flewby", Want::NoPlay, {}},
        {"Play_WPN_Web_FullWrap", Want::Plays, {}},
        {"Play_FOL_Enemy_Impact_Sweet", Want::Plays, {}},
        // round eight: the web line, the yank and throw, the takedown, the sense, the dodge
        {"WPN_gdgt_webShooter_traversal_shoot", Want::Plays, {}},
        {"HAP_Hero_Web_Swing_Traversal_Shoot", Want::Haptic, {}},
        {"WPN_gdgt_webShooter_traversal_impact", Want::Plays, {}},
        {"HAP_Hero_Weapon_yank_gen_wDLY", Want::Plays, {}},
        {"HAP_CHR_Playable_Throwable_Whoosh_LP_gen", Want::Haptic, {}},
        {"Play_OBJ_Yanked_FlewbyMedium", Want::Plays, {}},
        {"CHR_ENM_StealthTakedownTarget_On", Want::NoPlay, {}},
        {"CHR_ENM_IsStealthTakedownTarget_Off", Want::NoPlay, {}},
        {"chr_playable_spidey_sense_activate", Want::Silent, {}, true},
        {"chr_playable_spidey_sense_red", Want::Silent, {}, true},
        {"chr_playable_spidey_sense_red_ranged", Want::Silent, {}, true},
        {"Play_FOL_Hero_Dodge_TimeScale_Return", Want::NoPlay, {}},
        {"chr_playable_spidey_sense_lp_STOP", Want::NoPlay, {}},
        {"Play_FOL_Hero_Dodge_Perfect", Want::Plays, {}},
        {"Play_FOL_Hero_Dodge", Want::Plays, {}},
        {"Play_FOL_Player_Swoosh_Dodge", Want::Plays, {}},
    };
    int bad = 0;
    std::vector<std::pair<std::string, std::vector<std::string>>> depends;
    for (const Case& c : cases) {
        const EventResolver::Result x = r.resolve(WwiseId(c.name), c.switches);
        // A Play action that reaches no sound, or sounds none of which has its media, is a failure whatever the expectation; the rest are classed.
        const bool haptic = x.sounds && !x.withMedia && !x.synth, silent = (x.withMedia || x.synth) && !x.audible();
        const Want got = x.ok() ? Want::Plays : x.noPlay ? Want::NoPlay : haptic ? Want::Haptic : silent ? Want::Silent : Want::Plays;
        const bool fine = got == c.want && (x.ok() || x.noPlay || haptic || silent) && (!c.never || x.bestDb < -60.0f) && (c.want != Want::Plays || x.audible());
        std::printf("%-4s %-44s sounds %2d media %2d synth %d audible %-3s (bank %d, streamed %d, prefetched %d) gain %6.1f best %6.1f dB %s\n", fine ? "ok" : "FAIL", c.name, x.sounds, x.withMedia, x.synth,
                    x.audible() ? "yes" : "no", x.inBank, x.streamed, x.prefetched, x.gainDb, x.bestDb, x.why.c_str());
        if (!x.unset.empty()) depends.push_back({c.name, x.unset});
        // round ten item 2: Play_FOL_Player_Swoosh_Dodge has one codec sound with media and two SoundSeed Woosh sounds that are synthesized (no media exists for them).
        const bool swoosh = std::string(c.name) == "Play_FOL_Player_Swoosh_Dodge" && !(x.sounds == 3 && x.withMedia == 1 && x.synth == 2);
        if (swoosh) std::printf("FAIL %s: expected 3 sounds, 1 with media, 2 synthesized\n", c.name);
        bad += !fine + swoosh;
    }
    // What the host never sets and the loudest sound's chain depends on: the items most events share (the mix buses) once, then each event's own.
    std::map<std::string, int> shared;
    for (const auto& [name, list] : depends)
        for (const std::string& d : list) ++shared[d];
    std::printf("\nThe loudest sound's gain depends on what the host never sets (an RTPC left at its default, a state group left at None, a switch container's default). A default of -48 or -64\n"
                "is a bus meter's parameter (the engine feeds it); the others are game parameters or states MSM2 sets (the take dev/rbaudio-1 sets none of the listed RTPCs but 37893e49, 8d793cd4).\n");
    std::printf("  in at least 8 of the %zu events (the shared mix buses):\n", depends.size());
    for (const auto& [d, n] : shared)
        if (n >= 8) std::printf("      %s\n", d.c_str());
    for (const auto& [name, list] : depends) {
        std::printf("  %s\n", name.c_str());
        for (const std::string& d : list)
            if (shared[d] < 8) std::printf("      %s\n", d.c_str());
    }
    std::printf(bad ? "%d FAILED\n" : "all ok\n", bad);
    return bad != 0;
}
