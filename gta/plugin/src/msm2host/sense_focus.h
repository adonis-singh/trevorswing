// The spider sense's audio focus (HeroSpiderSenseManager, docs/log/claude-audio-combat.md round ten). The warning's start sets the flag (SetAudioFocusOn, the byte 0xb223522)
// and its stop clears it; every frame 0x10f5d80 moves two values towards it (1 on, 0 off) and 0x10f4aa0 sets them as game parameters: the first is SpiderSenseGlobalFocus
// (the world's buses duck, other buses rise: the mix of a sensed threat) and also every attacker's SpiderSenseInstigatorFocus (SpiderSenseAudioFocusTracker 0xab7540), the second
// a slower parameter of the same mix. The ramps are measured (dev/rbaudio-1, 60 Hz: the first takes 15 frames up and 15 down, the second 60); the exe reads them from .data
// 0x99e7998 / 0x99e799c, whose image values both say 0.25.
#pragma once
#include <algorithm>

namespace msm2host {

inline bool g_senseFocusOn = false;  // the flag

struct SenseFocus {
    static constexpr float kFastSeconds = 0.25f, kSlowSeconds = 1.0f;
    float fast = 0, slow = 0;
    // One frame of dt seconds towards `on`.
    void step(float dt, bool on) {
        const float target = on ? 1.0f : 0.0f;
        const auto toward = [target](float v, float by) { return v < target ? std::min(v + by, target) : std::max(v - by, target); };
        fast = toward(fast, dt / kFastSeconds);
        slow = toward(slow, dt / kSlowSeconds);
    }
};

}  // namespace msm2host
