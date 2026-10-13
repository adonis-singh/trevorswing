// The sounds of the spider sense warning and the bullet dodge on the host without a game (docs/log/claude-audio-combat.md "Round eight"): a gunman's ranged attack
// (GtaThreats' Register / Hit / End posts) through the whole traversal on the rig of webshooter_host (ped_world.h), the hero's Conduits' answers to the events the
// ported managers send (audio_trace.h), against what MSM2's take dev/camera-10 and the install's Conduits give:
//   SpiderSenseWarningStartEvent  chr_playable_spidey_sense_activate      (camera-10 6570, 9036 : the white warning)
//   HeroPerfectDodgeWindowOpen    chr_playable_spidey_sense_red           (camera-10 9054 : the red stage)
//   SpiderSenseWarningStopEvent   chr_playable_spidey_sense_lp_STOP       (camera-10 6584, 9076 .. 9077)
//   HeroPerfectDodgeEvent         Play_FOL_Hero_Dodge_Perfect and Play_FOL_Hero_Dodge (hero_aud_shared_spiderhero)
//   threat_audio_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>
#include "ped_world.h"

using namespace msm2host;
using namespace msm2host::pedrig;

int main(int argc, char** argv) {
    if (argc < 5) {
        std::fprintf(stderr, "usage: threat_audio_host <high_swings.tst> <anim graph dir> <MSM2 install> <react_hunter.twam>\n");
        return 2;
    }
    GameMxcsr game;
    for (const int dodgeAt : {-1, 118}) {  // 1. the gunman's shot lands unanswered / the hero dodges 0.1 s before it
        PedWorld w;
        w.ped[7].m = PedAt(0, 6);
        Script sc;
        sc.frames = 300;
        sc.threatAt = 60;
        sc.threatHit = 130;
        sc.dodgeAt = dodgeAt;
        AudioTrace audio(argv[3]);
        sc.audio = &audio;
        const Result r = Run(argv, w, sc);
        const std::string name = dodgeAt < 0 ? "a ranged attack, no dodge" : "a ranged attack, dodged";
        audio.print(name.c_str());
        Check(!r.threw, name + ": no exception");
        Check(audio.count("chr_playable_spidey_sense_activate") == 1, name + ": the warning's start sounds once (SpiderSenseWarningStartEvent)");
        Check(audio.count("chr_playable_spidey_sense_lp_STOP") >= 1, name + ": the warning's stop sounds (SpiderSenseWarningStopEvent)");
        Check(audio.first("chr_playable_spidey_sense_activate") >= 60 && audio.first("chr_playable_spidey_sense_activate") < audio.first("chr_playable_spidey_sense_lp_STOP"),
              name + ": the start comes with the warning and before its stop");
        Check(audio.count("chr_playable_spidey_sense_red") + audio.count("chr_playable_spidey_sense_red_ranged") >= 1, name + ": the red stage sounds (the perfect window opens)");
        // The audio focus (sense_focus.h; dev/rbaudio-1: the activate at 3280, the first ramp value at 3281, 15 frames to 1, the stop at 3297, the first fall at 3298, 0 at 3313).
        const int on = audio.first("chr_playable_spidey_sense_activate"), off = audio.first("chr_playable_spidey_sense_lp_STOP");
        const std::vector<float>& fast = audio.focusFast;
        Check(on >= 0 && off > on && size_t(off + 30) < fast.size(), name + ": the focus has frames to run");
        if (on >= 0 && off > on && size_t(off + 30) < fast.size()) {
            Check(fast[on] == 0 && fast[on + 1] > 0.06f && fast[on + 1] < 0.07f, name + ": the focus starts the frame after the warning's start (" + std::to_string(fast[on + 1]) + ")");
            const bool up = fast[std::min(on + 15, off)] >= 1.0f || off - on < 15;
            Check(up, name + ": the focus reaches 1 in 15 frames");
            Check(fast[off + 1] < fast[off] || fast[off] == 0, name + ": the focus falls from the frame after the stop");
            Check(fast[off + 20] == 0, name + ": the focus is back to 0 within 20 frames of the stop");
            Check(audio.focusSlow[on + 1] > 0.015f && audio.focusSlow[on + 1] < 0.018f, name + ": the slow parameter rises at a quarter of the speed");
        }
        if (dodgeAt >= 0) {
            Check(audio.count("Play_FOL_Hero_Dodge") >= 1, name + ": the dodge sounds (HeroPerfectDodgeEvent: Play_FOL_Hero_Dodge)");
            Check(audio.count("Play_FOL_Hero_Dodge_Perfect") >= 1, name + ": the perfect dodge sounds (Play_FOL_Hero_Dodge_Perfect)");
        }
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}
