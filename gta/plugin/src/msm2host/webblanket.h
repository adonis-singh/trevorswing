// MSM2's web blanket on a downed enemy (docs/re/melee-weblines.md "The web blanket"): the net that webs the victim of a ground stealth takedown to the
// floor. In MSM2 the guest's react clip carries a WebBlanketActivateEvent (0xa1b36bc4; Stealth_Kill_v1 .. v4: 2.068, 2.733, 2.514, 2.849 s); the bot's
// BotStateRagdollGame reads it at its start (0x868d50) and delivers it when its own time reaches the event (0x868ef0 -> 0x3ee560), which spawns
// `enm_webblanket_attachedtowall_rigged.actor` (0x16cd0a0 / 0x16cd110, by the event's Coverage) at a point 1 m from the bot towards the attacker. The
// actor's WebBlanket component (ClassInfo 0xb87ada0, 0x3108 bytes) then lays the model's 6 x 6 grid of joints over the victim and the collision round him
// (0x16cdc90, 0x16ce770, 0x16ced50: about 2,700 lines of Hex-Rays, sphere and line queries per joint, neighbours taken along from joint to joint). The
// model is a 1 m sheet scaled to the Prius' IdealLength whose material draws the net from a shape texture.
//
// The same component is BotStateWallStuck's webbing (vf12 0x897d60 -> 0x16cd010 -> 0x16cd110 with the bot's bounds centre, the state's direction and the wall's
// entity as the surface): the web-to-wall.
//
// Hosted: the event and its time from the install's guest clip (the guest class of the running synced move in the enemy's animsets), the actor's model,
// Prius values and shape texture from the install; the sheet's layout by the port of the component's setup (msm2::blanket::Setup, 0x16cdc90, exe oracle:
// the frame from the centre, the direction and the shot, the skewed grid, each joint's ray from the eye ten metres up the direction, its nudge and limit).
// OURS, each named with what would settle it:
//  - WHAT THE RAYS HIT. The component's collision queries and joint states (0x16cbd70, 0x16cb860, 0x16ce770, 0x16ced50: neighbours taken along, joints tied
//    to the body's joints, stretch limits, the smoothing) are not ported: each joint takes the first hit of its ray on the world (World::ray; the component
//    sweeps a sphere of CollisionRadius) or of that sphere on the victim's body, which is spheres along GTA's bones, and keeps its ideal place when it hits
//    nothing within MaxDistFromIdealInitial. Porting those four functions with an exe oracle replaces it.
//  - THE DIRECTION of a downed victim's blanket: MSM2 takes the ragdolled bot's forward (0x3ee560); the host takes the body's facing from GTA's bones, and up
//    when that does not point upwards. On a wall it is the wall's normal.
//  - WHEN. The event fires when the move's clock (the hero clip's, which the guest shares) passes it; MSM2 counts it on the bot's ragdoll state. The wall's
//    blanket comes when the host pins the ped (MSM2: BotStateWallStuck's own delay, +0x1d0, not read).
//  - HOW LONG. MSM2's blanket has no timer: it goes with its victim (0x16ca970) or dissolves (0x16cd5d0, over the Prius' DissolveTime) on a request
//    (+0x1a0, applied by the component's batch 0x16d1380; set by event handlers) or a direct call from the bot's side (0x7805f0, 0x7817e0, 0xae2800); what
//    sends those is not traced. The host's lies while the ped exists, kBlanketSeconds at most and two at a time (GTA's triangle budget), then dissolves over
//    DissolveTime; it follows the body for kSettleSeconds, then stays.
//  - THE DRAWING (webmesh.h): the skinned sheet cut into small triangles, each drawn by the shape texture's cover of it, unlit white. MSM2's material adds
//    noise, normals and the hero's web colour; the muzzle flashes at the hero's hands (the hero clip's webBlanket_MuzzleFlash_L / R) are not drawn.
//  - Coverage 0 (the full blanket) only; an event with a SpawnJoint, a CenteredJoint or another Coverage is skipped and counted.
// MSM2 space; call inside GameMxcsr.
#pragma once
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include "msm2/assets.h"
#include "msm2/math.h"

namespace msm2host {

using msm2::Mat4;
using msm2::Vec3;

// A WebBlanketActivateEvent of a guest clip.
struct WebBlanketEvent {
    float time = 0.0f;   // seconds on the clip's clock
    bool hosted = true;  // false: a payload the host does not run (header)
};
std::vector<WebBlanketEvent> WebBlanketEventsOf(std::span<const uint8_t> clipAsset);

// What a blanket asks of the scene (MSM2 world).
struct WebBlanketWorld {
    virtual ~WebBlanketWorld() = default;
    virtual bool actor(int ped, Mat4* m) = 0;                               // the victim's actor matrix (m may be null); false when the ped is gone
    virtual bool bone(int ped, uint32_t locator, Vec3* pos) = 0;            // a joint of his by MSM2's locator name hash
    virtual bool ray(const Vec3& from, const Vec3& to, Vec3* hit, Vec3* normal) = 0;  // the world's collision (not the peds)
};

// The shape texture's net (its green channel), size x size, row 0 at v = 0.
struct WebBlanketMask {
    uint32_t size = 0;
    std::vector<uint8_t> cover;
    // The mean cover (0 .. 1) of the texels within `reach` (in uv) of a point.
    float at(float u, float v, float reach) const;
};

// A blanket as it is drawn: the model skinned on its joints' matrices (world space, the frame is the identity).
struct WebBlanketSheet {
    const msm2::assets::Model* model = nullptr;
    const WebBlanketMask* mask = nullptr;
    std::vector<Mat4> joints;
    float dissolve = 0.0f;  // 0 .. 1
    int ped = 0;
};

constexpr float kBlanketSeconds = 60.0f, kSettleSeconds = 1.0f;

class HostWebBlankets {
public:
    explicit HostWebBlankets(const msm2::assets::Archives& archives);
    ~HostWebBlankets();
    // A new traversal, or a hand-back: no blanket.
    void reset();
    // The guest of the running synced move: its class (React_...) and ped; 0, 0 when the move has none. The class's clip gives the events.
    void setGuest(uint32_t guestClass, int ped);
    // The web-to-wall's blanket on a ped the host has pinned to a wall (BotStateWallStuck): its direction the wall's normal.
    void wall(int ped, const Vec3& normal, const Vec3& hero, WebBlanketWorld& world);
    // The frame: the move's clock while its clip plays (a clock that went back rearms the events), and every blanket's age. hero: the attacker's
    // position (the shot comes from his side).
    void frame(bool playing, float clipTime, float dt, const Vec3& hero, WebBlanketWorld& world);
    const std::vector<WebBlanketSheet>& sheets() const;
    uint32_t skipped() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
