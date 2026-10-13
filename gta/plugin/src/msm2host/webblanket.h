// MSM2's web blanket on a downed enemy (docs/re/melee-weblines.md "The web blanket"): the net that webs the victim of a ground stealth takedown to the
// floor. In MSM2 the guest's react clip carries a WebBlanketActivateEvent (0xa1b36bc4; Stealth_Kill_v1 .. v4: 2.068, 2.733, 2.514, 2.849 s); the bot's
// BotStateRagdollGame reads it at its start (0x868d50) and delivers it when its own time reaches the event (0x868ef0 -> 0x3ee560), which spawns
// `enm_webblanket_attachedtowall_rigged.actor` (0x16cd0a0 / 0x16cd110, by the event's Coverage) at a point 1 m from the bot towards the attacker. The
// actor's WebBlanket component (ClassInfo 0xb87ada0, 0x3108 bytes) then lays the model's 6 x 6 grid of joints over the victim and the collision round him
// (0x16cdc90, 0x16cbd70, 0x16cb860, 0x16ce770, 0x16ced50: a sphere's sweep per joint, joints without a hit tucked in by a second and a third ray and
// taken along by their neighbours). The model is a 1 m sheet, its joints 0.2 m apart, spread to the Prius' IdealLength; its material draws the net from
// a shape texture.
//
// The same component is BotStateWallStuck's webbing (vf12 0x897d60 -> 0x16cd010 -> 0x16cd110 with the bot's bounds centre, the state's direction and the wall's
// entity as the surface): the web-to-wall.
//
// Hosted: the event and its time from the install's guest clip (the guest class of the running synced move in the enemy's animsets), the actor's model,
// Prius values and shape texture from the install; the component itself as ported (msm2/web_blanket.h): the setup 0x16cdc90, the sweeps' issue 0x16cb860
// the collection 0x16ce770 with the centre's sweep, the frame's following of the victim and of the surface entity with the hints' assignment 0x16cbd70,
// and the update 0x16ced50 with its pose write (each against the exe, 1,000,000 cases, 0 mismatches). The spawn point and the direction are 0x3ee560's:
// one metre from the victim towards the attacker, the victim's forward (a wall's blanket: the wall's normal). The Prius' eight JointHints act: each
// goes to the grid joint nearest to it while the frame follows the victim (0.25 s), that joint's ideal place is the hint's, its first ray starts
// half as far before it.
// OURS, each named with what would settle it:
//  - WHAT A SWEEP MEETS. The world answers a ray (World::ray) where the original sweeps a sphere of CollisionRadius; the victim's body is spheres along
//    GTA's bones (MSM2: the bot's collision), each a joint of his with a place and no rotation; no ped but the victim is met. The victim's centre is the
//    Prius' centre joint on GTA's bones.
//  - THE SURFACE ENTITY. MSM2 sets it at the spawn: the victim's moving surface (0x35357e0: his MovingSurfaceRider's surface, else the MovingSurface
//    on him or a parent), or the wall's entity BotStateWallStuck gives 0x16cd010; the frame is then kept in that entity's space and goes with it, and a
//    joint whose sweep met an entity lies in that entity's space. OURS: which entity (the vehicle a ray from the victim's centre meets within 1.5 m,
//    against the wall's normal or down), and that a hint's place is GTA's bone of its name. The centre's sweep is answered (what it met, where), but
//    its one reader, the effect 0x16d1380 sends once to the place 0x16cd7b0 makes of it (message 0x6b24f1f6), is not hosted.
//  - WHEN. The event fires when the move's clock (the hero clip's, which the guest shares) passes it; MSM2 counts it on the bot's ragdoll state. The wall's
//    blanket comes when the host pins the ped (MSM2: BotStateWallStuck's first update 0x897d60, unless its enter data's value at +0x1d0 is negative, when it
//    waits for the state's byte +0xf4; who sets that is not read).
//  - HOW LONG. As MSM2: no timer. A blanket ends (a) with its victim (0x16ca970); (b) dissolving over DissolveTime when, with every sweep answered,
//    none of its joints lies on him (0x16ced50); (c) by the blankets' own limit (0x16cc990, ported: two within 0.5 m become one, the first with two more
//    within 1.5 m or four more within 2.5 m goes), which sets the request +0x1a0 that the late update 0x16d1380 applies. NOT hosted: (d) a
//    WebBlanketDeactivateEvent (0x72636819: KillDecal, UnstickBot) on the victim, a clip event of the bot's own animations (handler 0x16cdc70); (e) the
//    bot's side (0x7805f0, 0x7817e0, 0xae2800, not traced); the freeing of the bots a blanket holds when it is asked to unstick. (A DestroyedStateEvent
//    or TransformationCompleteEvent of an entity a joint lies on is no end: that joint's sweep is asked again 0.25 s later, handler 0x16ce6b0; the host's
//    vehicles send neither.) OURS: the bounds' centre the limit measures by (the middle of the pose joints' box).
//  - A LIFT of 0.02 m of each joint along its own up, against GTA's depth fighting.
//  - THE DRAWING (webmesh.h): the skinned sheet cut into small triangles, each drawn by the shape texture's cover of it, unlit white. MSM2's material adds
//    noise, normals and the hero's web colour; the muzzle flashes at the hero's hands (the hero clip's webBlanket_MuzzleFlash_L / R) are not drawn.
//  - THE WEB SHELL on a ped a web shot hit: shell(), and how it builds up over his hits (kGrow* in webblanket.cpp).
//  - A PED WEBBED DOWN IN THE OPEN gets the blanket when he lies, thrown from above (floor()).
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
    // The world's collision (not the peds). *entity: 0 for the map, else the scene's handle of the moving thing met (a vehicle).
    virtual bool ray(const Vec3& from, const Vec3& to, Vec3* hit, Vec3* normal, int* entity) = 0;
    virtual bool entity(int /*id*/, Mat4* /*m*/) { return false; }          // such a thing's matrix; false when it is gone
    // The web shell's test (StatusEffectTrackerWebbed 0x16e7c60): false when the ped's web status runs with no build-up left and no effect applied.
    virtual bool webbed(int /*ped*/) { return true; }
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
    int cut = 0;            // the pieces along a triangle's side; 0: webmesh.h's kBlanketCut
    float grow = 1.0f;      // how far a web shell has built up, 0 .. 1 (HostWebBlankets::shell)
    // A shell that is building up draws only the pieces within `radius` of `centre` (MSM2 world; the first hit's point, going with the ped), their edge ragged by a hash of
    // the piece's number; radius <= 0: every piece.
    Vec3 centre{};
    float radius = 0.0f;
    bool textured = false;  // a web shell: its triangles drawn whole with MSM2's shape texture and lit (webmesh.h kShellCover), not cut into pieces by the mask
};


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
    // A ped webbed without a wall (the web status's start in the open, webshooter.h): the blanket that webs him to the ground once he lies. In MSM2 the
    // react graph's WebBlanket node (0x4bb140) plays the bot's webbed-down clip, whose WebBlanketActivateEvent the ragdoll state delivers to the same
    // 0x3ee560 as a takedown's. OURS: the moment (his chest within kProneHeight of the ground under it, or kProneWait after the call) and the direction
    // (up: the clip's event and its SpawnOrientationType are not read).
    void floor(int ped);
    // A web shot hit the ped: the web shell on his body. MSM2's StatusEffectTrackerWebbed applies it at the first add of a build-up (0x16e5d60 ->
    // 0x16e7120 "_webImpact_initial"): a look variant of the bot's own model by that name, else the config's InitialShell, else (without
    // OnlyUseFullShellForFullStatus) its FullShell; at the full status "_webImpact_full" / FullShell. The Kraven hunter's config has only FullShell
    // (enm_male_webwrap_anim.model, 107 joints, the web blanket's material), so that is the shell from the first hit. It is matched joint by joint to the
    // bot (0x16e8160) and removed by 0x16e79e0: (a) by the tracker's own update 0x16e7c60 when the build-up is 0 and the StatusEffectWebbed no longer
    // applied (hosted: WebBlanketWorld::webbed, counted once the status has taken the hit; a dead ped's tracker is dropped by the host, so his shell stays with the body); (b) at an
    // ActiveFinisherStartedVictimSideEvent when the config has DestroyWebShellOnFinisher (handler 0x16e7660); (c) at a
    // StatusEffectTrackerWebbedBlockWebShellEvent, a clip event that blocks the shell for its Duration (0x16e7740); with DissolveWebShellOnDeath the
    // update ends the effect of a bot that is no longer alive. (b), (c) and the config's three flags are not hosted.
    // OURS: the pose (GTA gives bone places: the torso's joints go rigidly with the torso frame of the chest, spine_B and the upper arms, at the ped's
    // shoulder width and kShellLoose wider; an upper arm, forearm, thigh and shin are turned to point along GTA's bones; no twist, no hands), the half
    // second it takes to go, kMostShells at most, and its build-up: MSM2's webbed enemy shows a thin web at the hit that spreads over his torso and arms
    // within about half a second, denser at the second hit (dev/webwall-1, frames 57 .. 90); the host draws the pieces within a radius of the first hit's point,
    // the radius from `grow`, which goes from kGrowFirst at the first hit towards a ceiling by his hit count (kGrowCeiling) with a time constant of kGrowTau. A
    // repeated call for a ped who wears one is his next hit (its point is not used). Not hosted: the model's look variants, the front / back material mappings (the hunter's
    // config has none), the web colour (0x16e8010).
    void shell(int ped, const Vec3& at);
    // The frame: the move's clock while its clip plays (a clock that went back rearms the events), and every blanket's age. hero: the attacker's
    // position (the shot comes from his side).
    void frame(bool playing, float clipTime, float dt, const Vec3& hero, WebBlanketWorld& world);
    const std::vector<WebBlanketSheet>& sheets() const;
    uint32_t skipped() const;
    // The grid joints that have one of the Prius' hints, over the blankets that lie.
    size_t hinted() const;

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

}  // namespace msm2host
