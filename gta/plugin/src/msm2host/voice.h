// Trevor's voice during falls the host owns (GOAL.md "Trevor's voice and the fall handover"): GTA's own lines,
// triggered under the conditions GTA triggers them and cut the way GTA cuts them. The rules are GTA's code paths
// (docs/re-gta/speech.md, gta-re):
// - scream: GTA's fall task requests pain type 1 kScreamFrames frames after vz passes -1 m/s while the root is more
//   than kScreamHeight above the ground; the pain code says HIGH_FALL (drop 3-15 m) or SUPER_HIGH_FALL (15 m or
//   more) in Trevor's pain voice; one scream per fall;
// - landing from kGruntDrop or more: pain type 31 (MELEE_SMALL_GRUNT) 2-9 frames after touchdown, with an interrupt
//   flag that ends the scream (PLAY_PAIN leaves it at 0, so the host stops the scream first);
// - web attach: GTA has no such event; the host stops the scream as the landing interrupt does;
// - near miss: GTA has no on-foot rule for the player; its driving rule (NEAR_MISS_VEHICLE, 20 m/s, p = 0.15)
//   applies to vehicles passing within kNearMissGap of the traversal.
// One fall tracker spans GTA's fall, the mode switch and the traversal's fall. In GTA mode GTA speaks itself (the
// ragdoll hold does not touch the fall task) and the tracker only follows, so a traversal entered mid-fall does not
// scream twice. GTA's skydive (drops from rest of about 18 m and more) has no scream.
// GTA's pain audio is off from traversal entry (or the end of a GTA scream playing then) to exit: GTA's fall task
// keeps requesting its own scream during traversal (voice4 legion_short replayed it after the attach cut), and
// once a scream started its impact watcher says DEATH_HIGH_SHORT about 1 s after Trevor stops falling without a
// landing.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace msm2host {

struct VoiceFrame {
    float z, vz;          // GTA space, metres and m/s
    float heightAbove;    // root above the ground (GET_ENTITY_HEIGHT_ABOVE_GROUND)
    bool falling;         // GTA mode: in the air; traversal: Output::freeFall until it lands
    bool line;            // on a web line
    bool landed;          // this frame ends the fall on the ground
    bool traversal;       // the traversal drives Trevor
    bool skydive;         // GTA's parachute free fall (GTA mode)
};

// A pain sound (scream, grunt) plays on the ped's speech entity: [ped+0x10e0]+{0x240,0x248,0x250,0x258,0x270}.
// IS_ANY_SPEECH_PLAYING reads the speech slots, which stay empty during screams.
bool painPlaying(int ped);

class Voice {
public:
    // Each frame while the mod can drive Trevor (GTA mode or traversal).
    void frame(int ped, const VoiceFrame& f);
    // Each frame otherwise: a pending landing grunt only.
    void idle(int ped);
    void entered(int ped);
    void exited(int ped);
    void nearMiss(int ped, const float* posGta, const float* velGta, const std::vector<int>& vehicles,
                  const std::vector<int>& touching);
    std::string status() const;
    const std::string& last() const { return last_; }

    int screams = 0, stops = 0, grunts = 0, nearMisses = 0;

private:
    void blockPain(int ped, bool block);

    int fallFrames_ = -1, gruntIn_ = -1;
    bool fired_ = false, onLine_ = false, painBlocked_ = false;
    float startZ_ = 0;
    struct Pass {
        float minGap = 1e9f, relSpeed = 0;
        bool touched = false;
    };
    std::map<int, Pass> passes_;
    std::string last_ = "none";
};

}  // namespace msm2host
