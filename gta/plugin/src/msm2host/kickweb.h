// The swing kick's web line on the host: the hero components MeleeSwingPointHunter (msm2/melee_swing_hunter.h:
// the 24 rays around the aim point that find the line's far end) and WebLineEventManager with its WebShooterLine
// entities (msm2/web_line_events.h: the kick clip's StartWebLineEvent / StopWebLineEvent, a kind-2 rope on the
// host's WebRopes whose far end follows the manager's point each frame), as MSM2 runs them (docs/log/claude-swingkick.md,
// dev/swingkick-web). HostSwingKick's TweakSync aims the hunter (vf27 0xf3d860), reads its result and sets the
// manager's point (0x125af80) and resets the manager at its exit (HeroStateMeleeBase vf13 -> WebLineEventManager vf3
// 0x1031fd0). The drawer draws the rope like every other (webdraw, its triangle budget).
// Frame order (dev/swingkick-web): the last advance's clip events (start / stop), the WAM aim, the state machine, then
// the hero update: batchA, the kick's step and web point, batchB, lineBatch; the rope manager update after.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <vector>

#include "msm2/animgraph.h"
#include "msm2/melee_swing_hunter.h"
#include "msm2/web_line_events.h"
#include "swingkick.h"
#include "traversal.h"

namespace msm2host {

// What the hunter and the lines ask outside the hero's components: the hunter's rays (Coll_IssueRay 0x2c006d0, preset 10
// the targeting mask 0x10, answered at issue and read the next frame) and the hero's rope manager (msm2/webline.h).
// Ported answers them with the host World and WebRopes.
struct KickWebWorld {
    virtual bool Ray(const Vec3& from, const Vec3& to, Vec3* hit) = 0;
    virtual bool Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user, uint32_t f984) = 0;
    virtual msm2::webline::Rope* Lookup(uint32_t handle) = 0;                                    // 0xab2790
    virtual void FarPoint(uint32_t handle, const Vec3& p) = 0;                                   // 0xab51d0
    virtual void FarEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local) = 0;     // 0xab5290
    virtual void FarJoint(uint32_t handle, uint32_t entity, uint32_t joint) = 0;                 // 0xab5230
    virtual void Release(uint32_t* handle, bool now, bool keep) = 0;                             // 0xab25e0
    virtual void TakeDelayed(uint32_t* h0, uint32_t* h1) = 0;                                    // Hero 0x10ebfb0
    // 0x28a8970(&handle) and the object's +0x30 (the hunter's AimTarget): false when the handle has no actor.
    virtual bool EntityPos(uint32_t handle, Vec3* pos) = 0;
};

class HostKickWeb final : public KickWebCalls {
public:
    explicit HostKickWeb(KickWebWorld& world);
    ~HostKickWeb();
    // A new traversal: the hunter and manager as the hero's components start (dev/swingkick-web's first images);
    // lines of the last traversal are stopped (the manager's reset) and die 2 s after their stop.
    void reset();
    // The frame's hero (actor matrix, MSM2 world) and the frame number (the u32 frame clock 0xc10e6f4 the manager
    // stores at its first spawn).
    void frame(const Mat4& hero, uint32_t clock);

    // The TweakSync's calls (KickWebCalls).
    void AimPoint(const Vec3& p, float cone, float time) override;
    void AimTarget(uint32_t handle, float cone, float time) override;
    void HuntReset() override;
    bool HuntResult(Vec3* p) override;
    void SetPoint(const Vec3& p, int32_t slot) override;
    void MeleeEnter() override;
    void MeleeExit() override;
    // A StartWebLineEvent / StopWebLineEvent of the kick clip.
    void clipEvent(const msm2::animgraph::ClipEvent& ev);

    // The hero update's batches.
    void batchA(float dt);   // hunter 0xf3d350
    void batchB();           // hunter 0xf3d2d0
    void lineBatch(float dt);  // WebShooterLine 0x1033490
    bool dying() const;        // a stopped line (state 2) waits for its Die

    const msm2::hunter::Hunter& hunter() const;
    // The hunter and its engine for the WAM picker's aim (0xfcb280: AimPoint at the hero while melee is held).
    msm2::hunter::Hunter& hunterRef();
    msm2::hunter::HunterEngine& hunterEngine();
    const msm2::webline::WebLineEventManager& manager() const;
    std::vector<const msm2::webline::WebShooterLine*> lineList() const;  // the live lines

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
