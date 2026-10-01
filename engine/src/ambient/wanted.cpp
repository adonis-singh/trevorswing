// CWanted (docs/re-gta/wanted.md). Float operation order follows the disassembly.
#include "tse/wanted.h"

#include <cmath>

namespace tse::ambient {

namespace {

int crtRand(uint32_t& s) {
    s = s * 214013u + 2531011u;
    return static_cast<int>((s >> 16) & 0x7fff);
}

}  // namespace

float wantedDifficulty(const WantedDifficultyIn& in, const WantedTuning& t, uint32_t& crtSeed) {
    if (!in.hasPed || static_cast<uint32_t>(in.level) > 5) return 0.0f;
    const WantedDifficulty& d = t.difficulty[in.level];
    float radiusTerm = 0.5f;
    if (in.useRadius) {
        float dy = in.pedY - in.centreY, dx = in.pedX - in.centreX;
        float dist = std::sqrt(dx * dx + dy * dy);
        float radius = (in.network ? t.mpRadius : t.spRadius)[in.level];
        if (in.inHeli) radius = radius * t.heliRadiusScale;
        if (radius > 0.0f) radiusTerm = 1.0f - dist / radius;
    }
    float random = static_cast<float>(crtRand(crtSeed)) / 32767.0f + 0.0f;
    float v = random * d.randomWeight + (radiusTerm * d.radiusWeight + (d.base * d.baseWeight + 0.0f));
    if (!d.decayGated || in.decayGate) {
        float m = d.decayMaxSec, s = in.decaySec;
        float capped = s < 0.0f ? 0.0f : (m < s ? m : s);
        v = v * (1.0f - (capped / m * d.decayWeight + 0.0f));
    }
    float clamped = 1.0f < v ? 1.0f : v;
    return v < 0.0f ? 0.0f : clamped;
}

}  // namespace tse::ambient
