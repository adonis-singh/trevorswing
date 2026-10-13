// What one frame may submit to GTA's script drawing (crash safety, docs/log/claude-robust.md). GTA crashed when a frame
// submitted more than ~800 DRAW_TEXTURED_POLY triangles (docs/log/claude-weblines.md round thirteen: 789 .. 1514 in a frame,
// twice; 500 or fewer survived), and drops DRAW_POLY triangles beyond ~120k over its frames in flight (webmesh.h
// kWebTriBudget). Every drawing path takes its triangles from a FrameBudget, keyed by GTA's frame counter, so that the sum of
// all paths stays within the cap whatever is on screen.
#pragma once
#include <algorithm>
#include <cstdint>

namespace msm2host {

class FrameBudget {
public:
    explicit constexpr FrameBudget(uint32_t cap) : cap_(cap) {}
    // The room left in `frame`.
    uint32_t left(int frame) const { return frame == frame_ ? cap_ - used_ : cap_; }
    // Takes up to `want` triangles in `frame` and returns how many were granted.
    uint32_t take(int frame, uint32_t want) {
        if (frame != frame_) frame_ = frame, used_ = 0;
        const uint32_t got = std::min(want, cap_ - used_);
        used_ += got;
        return got;
    }
    uint32_t used(int frame) const { return frame == frame_ ? used_ : 0; }
    uint32_t cap() const { return cap_; }

private:
    uint32_t cap_;
    int frame_ = -1;
    uint32_t used_ = 0;
};

// DRAW_TEXTURED_POLY triangles of all paths (the web shells, the spider sense's halo and drops) in one frame.
constexpr uint32_t kTexturedFrameCap = 500;
inline FrameBudget& texturedBudget() {
    static FrameBudget b(kTexturedFrameCap);
    return b;
}

// Every n-th item keeps `want` items within `room`: the smallest n >= 1 with ceil(want / n) <= room (room 0: 0 = none).
inline uint32_t ThinEvery(uint32_t want, uint32_t room) { return room == 0 ? 0 : std::max<uint32_t>(1, (want + room - 1) / room); }

}  // namespace msm2host
