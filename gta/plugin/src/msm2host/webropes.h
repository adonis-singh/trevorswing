// The hero's web lines: MSM2's Hero::HeroRopeManager ([cache+0x2e8], port/webline, msm2/webline.h) with its 16
// ropes and hero records, on the host. The traversal states make MSM2's calls on it (acquire, far end, slot,
// release); once per frame the host gives it the hands' locator points and runs the manager update, then draws each
// live rope's polyline. The rope configs are HeroSwingConfig's (the .tst), the three StartWebLineEvent RopeConfig
// assets and the three HeroRopeAttachEvent HeroRopeConfig assets; the assets and every config's sway come from data/gta/tuning/webline.tswl2
// (gta/plugin/tools/webline_tuning.py). Up is MSM2's fixed (0, 1, 0) (dev/webline-3:
// 469 frames), no suit flag and no forced strands (no strands in any recorded rope). With assets() (the host's
// drawer loads them from the MSM2 install) the manager has its knot list and end cone model as MSM2's does: a rope
// whose config has splat_on gets a cone instance and runs the splat state machine 0xab39a0 (msm2/webline_cone.h),
// which sweeps for the impact, freezes the far end on the cone and lays the cone's four legs with rays; the sweep and
// rays are the host World's (map collision and vehicle boxes; a hit is not followed on a moving vehicle), the spread
// draw steps the traversal's global generator. Not hosted: the impact effect 0xae47a594, sounds, the tube and strand
// instances (the drawer builds the tube from the points).
#pragma once
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "msm2/webline.h"
#include "traversal.h"

namespace msm2 {
struct WebLook;
}
namespace msm2::ledge {
struct RefLookup;
}

namespace msm2host {

class WebRopes {
public:
    // swingConfig: HeroSwingConfig, 0x10a0 bytes, outliving this. ledges: the far ends' entities (LedgePath
    // handles), outliving this. rng: the game's global Xorshift128 state (0xc149df8, 0x307ec20), outliving this.
    WebRopes(const uint8_t* swingConfig, const std::string& tuningPath, msm2::ledge::RefLookup& ledges,
             uint32_t (&rng)[4]);
    ~WebRopes();
    // The manager's loaded render assets (init 0xaaa5a0 from RopeManagerData): the knot list (a rope's knot count
    // +0x8a0 is the render block's +0xa0, the list's model count) and WebConeEndModel; world answers the cones'
    // sweeps and rays. Both outlive this; ropes created afterwards get them.
    void assets(const msm2::WebLook& look, World& world);
    // The GTA vehicle the web throw holds (0 none): the one vehicle a rope with a far entity (f984 1: the lines of a grab or a melee move) may end on. Such a rope's end
    // queries are MSM2's entity-only ones; the World has no geometry of a ped, so they answer nothing for a ped and this vehicle's boxes for the throw's lines.
    void grabbedVehicle(std::function<int()> vehicle);
    // A rope's end cone instance (rope +0x8dc), null without one: the model's world frame and its joints' model-space
    // matrices in the cone model's joint order.
    struct Cone {
        Mat4 frame;
        std::vector<Mat4> joints;
    };
    const Cone* cone(uint32_t splat) const;

    // A RopeConfig inside HeroSwingConfig, for acquire's config (e.g. +0x7d8 WallRunCornerRopeConfig).
    uint64_t config(uint32_t offset) const;
    // 0x3093c20's HeroRopeConfig of a RopeConfig asset (WebLineRopeOf), for acquire's config.
    uint64_t asset(uint64_t id) const;
    // 0x28a8970(&handle) != 0: the handle is one of the far ends' entities.
    bool entity(uint32_t handle) const;
    // MSM2's calls (msm2/webline.h). config 0: the kind's (Hero vf+0x80 0x10e99f0).
    bool acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t config, uint32_t user, uint32_t f984);
    void farEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local);
    void farPoint(uint32_t handle, const Vec3& p);
    void farJoint(uint32_t handle, uint32_t entity, uint32_t joint);
    void slot(uint32_t handle, int32_t slot);
    void release(uint32_t* handle, bool now, bool keep);
    msm2::webline::Rope* lookup(uint32_t handle);                     // 0xab2790, null for a stale handle
    void releaseAfter(const uint32_t* handle, float t);               // 0xab2710
    void singleHand(uint32_t handle);                                 // Hero 0x10ebd00
    void twoHands(uint32_t handle);                                   // Hero 0x10ebae0
    void grabTime(uint32_t handle, float t);                          // Hero 0x10ebb40
    void delayRelease(uint32_t h0, uint32_t h1, float t);             // Hero 0x10ebbc0
    void releaseDelayed();                                            // Hero 0x10ebec0
    void takeDelayed(uint32_t* h0, uint32_t* h1);                     // Hero 0x10ebfb0

    // The hero this frame (MSM2 world): the actor position, the frame's displacement (the sway's vel_source,
    // 0x3534250: the component's +0x48 + +0x64) and the HeroMacroState flags (Hero vf+0x80 picks the rope config of
    // kinds other than 2..6 by flags 0x200 / 0x400).
    void hero(const Vec3& actor, const Vec3& move, uint32_t macro);
    // The hand slots' locators (MSM2 world), [0] left, [1] right: webStart (the near end), gunAttach (the aim and
    // the hand curve's end), webAttach (the hand curve's start), webEnd (igLoc_*_webEnd on MSM2's pose: a kind-7
    // rope's aim, manager +0x414).
    struct Hand {
        Vec3 webStart, gunAttach, webAttach, webEnd;
        Vec3 gtaStart{};    // diagnostic only (combat_webs.csv hand_*): GTA's hand locator, which webStart was before a move put the pose's in its place
        Vec3 posePelvis{};  // diagnostic only (combat_webs.csv pp_*): the pose's pelvis joint times the actor
        Vec3 poseStart{};  // igLoc_*_webStart on MSM2's pose times the actor, where MSM2's own near end is; webStart is GTA's hand unless a move puts this in its place (traversal.h Output::webNearOnPose); logged as combat_webs.csv ps_*
    };
    const Hand& lastHand(int i) const;
    // The hero's clip events the manager's init 0xaaa5a0 subscribes to: HeroRopeAttachEvent 0xaae010 (hand 0 left,
    // 1 right; autoRelease -1 none; config: the event's HeroRopeConfig asset (asset(id)), 0 the kind's) and
    // HeroRopeReleaseEvent 0xaae380.
    void ropeAttach(int32_t hand, float autoRelease, uint64_t config);
    void ropeRelease(int32_t hand);
    // Hero vf10 0x10e9550: the manager update, after the frame's calls.
    void update(const Hand (&hands)[2], float dt);
    // A live rope released (flags bit 1, dissolving until its config's release_time) or a release pending (the
    // manager's ReleaseAfter handle 0xab2710, the delayed pair's timer 0x10ebbc0): updates that end on their own.
    bool releasing() const;
    // f(rope) for each live rope.
    template <class F>
    void forEachLive(F&& f) const {
        for (const msm2::webline::Rope& r : ropes())
            if ((r.flags & 1) && r.kind != 0) f(r);
    }
    // f(points, count) for each live rope's polyline (MSM2 world).
    template <class F>
    void forEach(F&& f) const {
        forEachLive([&](const msm2::webline::Rope& r) {
            if (r.count >= 2) f(r.pts, uint32_t(r.count));
        });
    }

private:
    struct Impl;
    struct Span {
        const msm2::webline::Rope* b;
        const msm2::webline::Rope* e;
        const msm2::webline::Rope* begin() const { return b; }
        const msm2::webline::Rope* end() const { return e; }
    };
    Span ropes() const;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
