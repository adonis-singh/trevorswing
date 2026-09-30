// Trevor's voice during falls the host owns (GOAL.md "Trevor's voice and the fall handover"): GTA's own lines,
// triggered under the conditions GTA triggers them and cut the way GTA cuts them.
//
// GTA plays its fall line on the frame after its high-fall ragdoll starts (speech_probe, gta/NOTES.md "Trevor's
// voice"). The host holds that ragdoll off while the mod is enabled (host.cpp kFallHoldFloor) and the traversal
// never ragdolls, so the same conditions are evaluated here on one fall tracker that spans GTA's fall, the mode
// switch and the traversal's fall:
// - short drop (total drop from the fall start to the ground within [kShortMin, kShortMax]): kShortDelay into
//   the fall, kShortLine;
// - long drop (more than kShortMax): when the ground is kImpactLead ahead at the fall speed, kLongLine;
// - web attach stops the line at once; landing stops it kLandCut later;
// - a landing from [kGruntMin, kShortMin) (GTA lands those without ragdoll): kGruntLine;
// - near miss: a vehicle passes within kNearMissGap of Trevor at kNearMissSpeed relative speed without
//   touching him: Trevor's NEAR_MISS_VEHICLE.
#pragma once
#include <map>
#include <string>
#include <vector>

namespace msm2host {

struct VoiceFrame {
    float z, vz;          // GTA space, metres and m/s
    float heightAbove;    // above the ground (GET_ENTITY_HEIGHT_ABOVE_GROUND)
    bool airborne;
    bool line;            // on a web line
    bool landed;          // this frame ends the fall on the ground
    bool hostLanding;     // the traversal lands (GTA plays its own lines for its landings)
};

class Voice {
public:
    // One frame of a fall the host owns (traversal active, or GTA's fall under the ragdoll hold).
    void frame(int ped, const VoiceFrame& f, float dt);
    // GTA mode without a hold: pending landing cut and pain-audio block only.
    void idle(int ped, float dt);
    // GTA's ragdoll hold ends near the ground: GTA's own impact ragdoll will speak unless a line already did.
    void holdReleased(int ped);
    void nearMiss(int ped, const float* posGta, const float* velGta, float dt, const std::vector<int>& vehicles);
    std::string status() const;
    const std::string& last() const { return last_; }

    int lines = 0, stops = 0, grunts = 0, nearMisses = 0;

private:
    void say(int ped, const char* context, const char* why);
    void stop(int ped, const char* why);

    bool falling_ = false, fired_ = false, speaking_ = false, painBlocked_ = false;
    float startZ_ = 0, fallTime_ = 0, cutIn_ = -1, unblockIn_ = -1, sinceNearMiss_ = 1e9f;
    struct Pass {
        float minGap = 1e9f, relSpeed = 0;
        bool touched = false;
    };
    std::map<int, Pass> passes_;
    std::string last_ = "none";
};

}  // namespace msm2host
