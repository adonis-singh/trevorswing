// The hero's hit-reaction configs and HeroHealth's starting fields as MSM2 runs them, for TransitionHitReact and
// HeroStateHitReact on the host (ported.cpp). gta/plugin/tools/hitreact_tuning.py writes the file from a recording of
// data/scratch/claude-hitreact/hrcfg.spec's dumps at TransitionHitReact 0x1115bc0 (dev/hitref-cfg, peter_motorpool):
// SharedHeroConfig +0x9c8 React (0x107df20), +0x880 Health (0x107df60), UniqueHeroConfig +0x38 UniqueHealth
// (0x107e0c0) and HeroHealth [cache+0x90]. MSM2 space.
#pragma once
#include <cstdint>
#include <cstring>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

#include <utility>
#include <vector>

#include "msm2/mover_lift.h"
#include "msm2/state_hit_react.h"

namespace msm2host {

struct HitReactTuning {
    msm2::state::HeroReactConfig react;  // SharedHeroConfig +0x9c8 up to SuperFlybackData's end (0x230 bytes)
    // HeroHealth vf12 0xee5460's window: UniqueHealth +0x74 when its UseUniqueConsecutiveHitTime (+0x70) is set, else
    // Health.ConsecutiveHitTime (+0x48).
    float consecutiveHitTime;
    float staggerThreshold;  // HeroHealth +0x1fc
    double appliedTime;      // HeroHealth +0x80 before any hit
    double reactedTime;      // HeroHealth +0x1f0 before any reaction
};

// File (little endian): "TSHR0001", React (0x230 bytes, its type headers zeroed), ConsecutiveHitTime (f32), the
// stagger threshold (f32), HeroHealth +0x80 and +0x1f0 (f64 each).
inline std::unique_ptr<HitReactTuning> loadHitReactTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("loadHitReactTuning: cannot open " + path);
    char magic[8];
    auto t = std::make_unique<HitReactTuning>();
    static_assert(sizeof(msm2::state::HeroReactConfig) == 0x230);
    in.read(magic, 8);
    if (!in || std::memcmp(magic, "TSHR0001", 8)) throw std::runtime_error("loadHitReactTuning: not TSHR0001: " + path);
    in.read(reinterpret_cast<char*>(&t->react), 0x230);
    in.read(reinterpret_cast<char*>(&t->consecutiveHitTime), 4);
    in.read(reinterpret_cast<char*>(&t->staggerThreshold), 4);
    in.read(reinterpret_cast<char*>(&t->appliedTime), 8);
    in.read(reinterpret_cast<char*>(&t->reactedTime), 8);
    if (!in || in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("loadHitReactTuning: bad size " + path);
    return t;
}

// The hero's body sizes as 0x107c610(cfg, mode) finds them: HeroMoverConfig (SharedHeroConfig's
// configs/HeroMoverConfig_firstHero) BodySizeList (Type = the mode: kAirHitReact 7, ...) and DefaultBodySize, and the
// scale 0x107e0a0 the per-frame selection vf15 0x10b9ff0 passes to vf16. gta/plugin/tools/herobody_tuning.py writes
// the file from a recording's dumps at 0x107c610 (data/scratch/claude-hitreact/explore.spec, dev/hitref-body).
struct HeroBodyTuning {
    float scale;
    msm2::mover::BodySize defaultSize;
    std::vector<std::pair<uint32_t, msm2::mover::BodySize>> sizes;
    // 0x107c610: the list's entry of the mode, else the default.
    const msm2::mover::BodySize& size(uint32_t mode) const {
        for (const auto& [m, s] : sizes)
            if (m == mode) return s;
        return defaultSize;
    }
};

// File (little endian): "TSHB0001", scale (f32), DefaultBodySize (MoverBodySize, 0x20 bytes, its header zeroed),
// u32 count, then count x (u32 mode, MoverBodySize).
inline std::unique_ptr<HeroBodyTuning> loadHeroBodyTuning(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("loadHeroBodyTuning: cannot open " + path);
    char magic[8];
    in.read(magic, 8);
    if (!in || std::memcmp(magic, "TSHB0001", 8)) throw std::runtime_error("loadHeroBodyTuning: not TSHB0001: " + path);
    auto t = std::make_unique<HeroBodyTuning>();
    static_assert(sizeof(msm2::mover::BodySize) == 0x20);
    uint32_t n = 0;
    in.read(reinterpret_cast<char*>(&t->scale), 4);
    in.read(reinterpret_cast<char*>(&t->defaultSize), 0x20);
    in.read(reinterpret_cast<char*>(&n), 4);
    t->sizes.resize(n);
    for (auto& [m, s] : t->sizes) {
        in.read(reinterpret_cast<char*>(&m), 4);
        in.read(reinterpret_cast<char*>(&s), 0x20);
    }
    if (!in || in.peek() != std::char_traits<char>::eof()) throw std::runtime_error("loadHeroBodyTuning: bad size " + path);
    return t;
}

}  // namespace msm2host
