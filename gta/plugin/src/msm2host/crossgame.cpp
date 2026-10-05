#include "crossgame.h"

#include <algorithm>

#include "natives.h"

namespace msm2host {

namespace {
constexpr int kApplyTypeImpulse = 1;  // APPLY_FORCE_TYPE: FORCE 0, IMPULSE 1, EXTERNAL_FORCE 2, EXTERNAL_IMPULSE 3
constexpr float kMinDv = 1.0f;         // m/s into the vehicle before a push counts as an impact
constexpr int kEpisodeGap = 10;        // frames without a push that end a contact episode
// GTA applies about a third of APPLY_FORCE_TO_ENTITY impulses at exactly half (free-fall Mule: 7/20 with time-warp
// scaling, 8/20 without, session halve1; gta/NOTES.md). A whole impulse on the Mule gave 0.32-0.50 or 0.82-1.22
// m/s for the same J and point (cal6-cal9). Split over the impact frame and the next, a halved frame costs a
// quarter of the jolt instead of half.
constexpr int kImpulseFrames = 2;
}  // namespace

// The impact is the first push of a vehicle with the hero going kMinDv or more into it. J is his momentum along the
// contact normal before the step: the mover's slide takes that component away, as GTA's collision took the velocity
// the calibration measured (the loss on the first frame of GTA's stop, sessions cal5-cal11).
void CrossGame::tick(GVec cmdPrev, GVec pos, const std::vector<GtaWorld::Push>& pushes) {
    touching_.clear();
    for (const GtaWorld::Push& p : pushes)
        if (std::find(touching_.begin(), touching_.end(), p.vehicle) == touching_.end()) touching_.push_back(p.vehicle);
    if (episode_) {
        if (std::find(touching_.begin(), touching_.end(), episode_) != touching_.end())
            episodeGap_ = 0;
        else if (++episodeGap_ > kEpisodeGap)
            episode_ = 0;
    }
    for (const GtaWorld::Push& p : pushes) {
        if (p.vehicle == episode_) continue;  // one impulse per impact: resting or sliding against it adds none
        const GVec n{-p.normal.x, -p.normal.y, -p.normal.z};
        const float approach = cmdPrev.x * n.x + cmdPrev.y * n.y + cmdPrev.z * n.z;
        if (approach < kMinDv) continue;
        const int v = p.vehicle;
        GVec j{n.x * approach * kHeroMass, n.y * approach * kHeroMass, n.z * approach * kHeroMass};
        Vector3 off = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, pos.x, pos.y, pos.z);
        lastOffset = {off.x, off.y, off.z};
        GVec part{j.x * gain / kImpulseFrames, j.y * gain / kImpulseFrames, j.z * gain / kImpulseFrames};
        GVec at{off.x * lever, off.y * lever, off.z * lever};
        apply({v, part, at, 0});
        for (int k = 1; k < kImpulseFrames; ++k) kicks_.push_back({v, part, at, k - 1});
        if (back > 0) kicks_.push_back({v, {-j.x * gain * back, -j.y * gain * back, -j.z * gain * back}, at, delay - 1});
        ++impulses;
        episode_ = v;
        episodeGap_ = 0;
        lastVehicle = v;
        lastImpulse = j;
        return;
    }
}

void CrossGame::apply(const Kick& k) {
    // component 0, world-space impulse, entity-local offset, not scaled by mass, no audio, time-warp scaled
    ENTITY::APPLY_FORCE_TO_ENTITY(k.vehicle, kApplyTypeImpulse, k.impulse.x, k.impulse.y, k.impulse.z, k.offset.x,
                                  k.offset.y, k.offset.z, 0, false, true, false, false, true);
}

void CrossGame::frame() {
    for (Kick& k : kicks_)
        if (k.in-- <= 0) apply(k);
    kicks_.erase(std::remove_if(kicks_.begin(), kicks_.end(), [](const Kick& k) { return k.in < 0; }), kicks_.end());
}

}  // namespace msm2host
