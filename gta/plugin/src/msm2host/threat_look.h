// How GTA draws MSM2's spider sense (threats.cpp): the sizes, colours' stages and timing, measured in MSM2's own footage
// (dev/spidersense-1, 60 Hz; docs/log/claude-spidersense.md "The look as MSM2's"). The textures are gta/plugin/tools/
// spidersense_fx.py's (its constants repeat the radii here; tests/host/threat_look_host.cpp and tests/host/spidersense_fx_check.py
// check both against the measured numbers).
#pragma once
#include <algorithm>

namespace msm2host::look {

constexpr float kFrame = 1.0f / 60.0f;
// The halo (hero_danger_rings_marvel around the head): the outer ring's radius against Peter's 1.78 m (0.79 m wide in
// dev/spidersense-1 n=1085), the textures' half sizes in ring radii, the ring's centre against the head bone (OURS: fitted by eye).
constexpr float kHaloRadius = 0.40f;
constexpr float kHaloEdge = 1.12f, kGlowEdge = 2.2f;
constexpr float kHaloLift = 0.10f, kHaloBack = 0.12f;
// Round 1 of the take (registration at game frame 6247): the ring first shows at 6250, 3 frames on, as a small ring that is full
// size at 6258. The event (halo_start) is the frame after the registration, so the ring shows 2 frames after it.
constexpr float kHaloDelay = 2 * kFrame, kHaloIn = 3 * kFrame, kHaloGrow = 8 * kFrame, kHaloFrom = 0.38f;
// The red glow of the imminent danger fades in over 0.05 s (the sense manager's own constant) and the ring's fade out is 0.1 s (the host's).
constexpr float kRedFade = 0.05f, kHaloFadeOut = 0.1f;
// The ranged warning's chain: rim diameter and rim to rim of one drop (the 0.15 m beam of the footage, 2.2 diameters per
// drop), first visible 9 frames after the registration (8 after the event) and full in 3.
constexpr float kBeadWidth = 0.15f, kBeadPitch = 0.33f;
constexpr float kBeamDelay = 8 * kFrame, kBeamIn = 3 * kFrame;
// OURS: the drops drift toward the shooter at this speed (read off 8 frames of the footage; the direction is uncertain).
constexpr float kBeadDrift = 0.7f;

inline float ramp(float t) { return std::clamp(t, 0.0f, 1.0f); }
// The halo's opacity and size factor after it has been on for `age` seconds.
inline float haloShown(float age) { return ramp((age - kHaloDelay) / kHaloIn); }
inline float haloScale(float age) {
    const float g = ramp((age - kHaloDelay) / kHaloGrow);
    return kHaloFrom + (1 - kHaloFrom) * (1 - (1 - g) * (1 - g));
}
inline float beamShown(float age) { return ramp((age - kBeamDelay) / kBeamIn); }

}  // namespace msm2host::look
