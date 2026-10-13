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
        if (dodgeAt >= 0) {
            Check(audio.count("Play_FOL_Hero_Dodge") >= 1, name + ": the dodge sounds (HeroPerfectDodgeEvent: Play_FOL_Hero_Dodge)");
            Check(audio.count("Play_FOL_Hero_Dodge_Perfect") >= 1, name + ": the perfect dodge sounds (Play_FOL_Hero_Dodge_Perfect)");
        }
    }
    std::printf(g_fails ? "%d FAILED\n" : "all ok\n", g_fails);
    return g_fails != 0;
}
