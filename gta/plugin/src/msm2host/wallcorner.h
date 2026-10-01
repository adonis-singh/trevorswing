// WallCornerHunter (port/wallcorner) on the GTA host: msm2::wallcorner::World over WallProbeWorld's requests and the
// crawl processor's surface samples. docs/re/abilities/wall-corner.md.
// MSM2 runs phase 0 every frame; phases 1 to 3 only in frames that start with the hunter on (the engine schedules
// them from the frame after phase 0 turned it on, and the frame that turns it off still runs them; dev/wallcorner-1).
// Within a crawl frame (dev/wallcorner-1): the crawl's CheckTransitions and shared batch A, phases 0 and 1, the mover's
// surface collect (reads the max angle), phase 2, the ray batches with their callbacks, driver and shared batch B,
// phase 3. Each batch runs on one worker thread in ray order, a callback returning false ends it; the three poses of
// a record run in parallel there, here one after the other.
// Not MSM2 here: the batch handles (kNoProbe; only phase 3 releases them), no HeroSetupVolumes (0x14541f0 false)
// and no no-crawl volumes (0x146ad80 false) in LS. MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>

#include "msm2/wallcorner.h"
#include "msm2/wallcrawl_surface.h"
#include "wallprobe.h"

namespace msm2host {

struct WallCornerFrame {
    bool crawling;     // HeroMacroState bit 0x4000
    uint32_t frame;    // frame id (bank flip once per value)
    Mat4 actor;        // hero world matrix
    float radius;      // MoverStandard +0x70
    float height;      // MoverStandard +0x74
    const msm2::wallcrawl::SurfaceProc* surface;  // MoveProcessorGroundWallCrawl, null without it
};

class HostWallCorner {
public:
    HostWallCorner();
    // Constructor 0xf58880 (records) with the max angle the hunter starts with.
    void reset();
    // Phases 0 and 1.
    void begin(const WallCornerFrame& f, WallProbeWorld& w);
    // Phase 2 and the ray batches it issued, with their callbacks.
    void issue(WallProbeWorld& w);
    // Phase 3.
    void end(WallProbeWorld& w);
    // The whole frame, for frames without the crawl states.
    void frame(const WallCornerFrame& f, WallProbeWorld& w) { begin(f, w), issue(w), end(w); }
    // 0xf58b20: flip for this frame, then read-bank record i.
    const msm2::wallcorner::Record& record(int i, uint32_t frame) { return msm2::wallcorner::record(*h_, i, frame); }
    // 0xf58ba0.
    float maxAngleDeg() const { return h_->maxAngleDeg; }
    const msm2::wallcorner::Hunter& state() const { return *h_; }
    msm2::wallcorner::Hunter& hunter() { return *h_; }

private:
    std::unique_ptr<msm2::wallcorner::Hunter> h_;
    WallCornerFrame f_{};
    bool scheduled_ = false;
};

}  // namespace msm2host
