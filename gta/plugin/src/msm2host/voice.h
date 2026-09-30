// Trevor's voice while the traversal drives him (GOAL.md "Trevor's voice and the fall handover"): GTA's own
// speech, triggered under the conditions of GTA's fall task and interrupted the way GTA interrupts it.
//
// - Fall scream: off the line, falling for kScreamAirTime with a drop of kScreamDrop from the last support
//   (line or apex), PLAY_PAIN with the falling reason; the super-high-fall reason when the drop plus the height
//   still below reaches kSuperDrop. GTA may already be screaming when the mode switch happens (its fall task
//   runs until then); that scream is adopted.
// - Interruption: web attach or landing stops it (STOP_CURRENT_PLAYING_SPEECH).
// - Landing grunt: landing after a drop of kGruntDrop.
// - Near miss: a vehicle passes within kNearMissGap of Trevor's position at kNearMissSpeed relative speed
//   without touching him: Trevor's NEAR_MISS_VEHICLE.
// The constants are in voice.cpp with their sources (gta/NOTES.md "Trevor's voice").
#pragma once
#include <map>
#include <string>
#include <vector>

#include "traversal.h"

namespace msm2host {

class Voice {
public:
    void enter(int ped, Vec3 pos);
    // One traversal frame; `pos` MSM2 space after GTA's collision, `vehicles` GTA handles near Trevor.
    void frame(int ped, const Output& o, Vec3 pos, float dt, const std::vector<int>& vehicles);
    // Hand back to GTA: a scream still playing (cancel in mid-air) is GTA's again.
    void exit();
    std::string status() const;
    const std::string& last() const { return last_; }

    int screams = 0, stops = 0, grunts = 0, nearMisses = 0;

private:
    void stop(int ped);
    void nearMiss(int ped, Vec3 pos, Vec3 vel, float dt, const std::vector<int>& vehicles);

    bool screaming_ = false;
    float topY_ = 0, fallTime_ = 0, sinceNearMiss_ = 1e9f;
    struct Pass {
        float minGap = 1e9f, relSpeed = 0;
        bool touched = false;
    };
    std::map<int, Pass> passes_;  // vehicles within range this frame
    std::string last_ = "none";
};

}  // namespace msm2host
