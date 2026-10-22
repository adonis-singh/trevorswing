// Interface between the GTA host adapter (host.cpp) and the traversal that drives the ped while MSM2 mode is active
// (Trevor on foot with fists, AGENTS.md "Phase 1: MSM2 always on"). Everything here is in MSM2 space (Y up, metres, seconds); host.cpp converts.
//
// The ported MSM2 hero states (port/state, port/swing, port/attach, port/zip, port/launch, port/camera) are
// wrapped behind Traversal (ported.h: swing; air.h: Jump, Fall, SwingJump; wings.h: glide).
#pragma once
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "msm2/math.h"
#include "msm2/melee_manager.h"
#include "msm2/wallrun_entry.h"
#include "bodyclear.h"
#include "tsvol.h"

namespace msm2host {

using msm2::Mat4;
using msm2::Vec3;

// Recorded graph immediately before a scripted entry: native class/time and typed variable bits/tag values.
struct GraphVar {
    uint32_t hash = 0, type = 0, bits = 0;  // AnimGraph variable type: 0 integer, 1 float
};
struct GraphStart {
    uint32_t anim = 0;
    float time = 0;
    std::vector<GraphVar> vars;
    std::vector<std::pair<uint32_t, uint32_t>> tags;
};

// Swing entry's prior-frame tracker image (trk_update post): only the documented pointer-free numeric
// momentum/setup/exertion/flag ranges are restored. Native pointers, targets, clocks and other state stay owned by host.
struct SwingTrackerStart {
    std::array<uint8_t, 0x780> bytes{};
};

// SwingCam image at the first pre-update of a recorded Swing entry. Only local offsets, spring history,
// durations and override flags are restored; host pointers, world vectors and absolute clocks are retained.
struct SwingCameraStart {
    std::array<uint8_t, 0x308> bytes{};
    // FollowModifierFollower 0x9aa660 pre: tf +0x11c/+0x120, radians/s about camera yaw/pitch axes.
    struct Turn { float yawSpeed, pitchSpeed; };
    std::optional<Turn> followerTurn;
};

// Scripted wall entry: TransitionWallRun's recorded inputs and its world-space hunter hit, moved to the LS wall.
// The hit replaces only ImmediateWallRunAttachTest; the transition builds the request and the host runs OnEnter.
struct WallRunStart {
    msm2::wallrun::WallRunEntryInput input{};
    uint32_t flags = 0, anim = 0;
    float minSpeed = 0;
    bool hasDir = false;
    Vec3 dir{}, point{}, normal{};
};

constexpr float kPedOrigin = 1.0f;  // GTA ped origin above the feet; MSM2's hero origin is at the feet

// MSM2 pad, as the hook's pad injection names it (harness/msm2.py BUTTONS). Sticks in [-1, 1], +y = up/forward,
// +x = right; triggers in [0, 1]. MSM2's swing trigger is RT (analog; pressed > 0.12, released < 0.09).
struct Pad {
    enum : uint32_t {
        Up = 0x0001, Down = 0x0002, Left = 0x0004, Right = 0x0008, Start = 0x0010, Back = 0x0020,
        LS = 0x0040, RS = 0x0080, LB = 0x0100, RB = 0x0200, A = 0x1000, B = 0x2000, X = 0x4000, Y = 0x8000,
    };
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
    uint32_t buttons = 0;
};

// Seed::cameraIdle after a frame of `dt` with `p`: the Follower 0x9aa660 counts a camera input when either
// right-stick axis is above 1e-4.
inline float cameraIdleAfter(float idle, const Pad& p, float dt) {
    return std::fmax(std::fabs(p.rx), std::fabs(p.ry)) > 1e-4f ? 0.0f : idle + dt;
}

// Hero state handed over at mode entry. `forward` is the ped's facing (unit, horizontal).
struct Seed {
    Vec3 pos, vel, forward;
    Mat4 camera;  // current gameplay camera: rows X, Y (up), Z (forward), translation
    float airTime;  // seconds GTA's ped has been falling before the mode switch (0 when it was on the ground)
    float cameraIdle;  // seconds since the player last turned the camera (MSM2's camera Follower waits 4 s after it)
    const uint8_t* jump = nullptr;  // a HeroStateJump request (FallData, 0xb0 bytes, MSM2 space) to start, or none
    bool perch = false;  // start in HeroStateBeamIdle on the LS point perch closest to pos (the perched openings)
    // Perched start: seconds from MSM2's follow camera Follower input time (FollowModifierFollower +0x4f8, its
    // activation's block time +0x4fc when no camera input followed) to the start of row 0. The openings' camera was
    // activated at the level load, 21-31 s before the script; the Follower waits 4 s after it (0x9aa660).
    float perchCameraIdle;
    // A HeroStateSwing transition data (SwingEnterData, 0x84 bytes, MSM2 space, world attach) to start in, or none.
    const uint8_t* swing = nullptr;
    const WallRunStart* wallRun = nullptr;  // scripted TransitionWallRun start on a world wall
    const GraphStart* graph = nullptr;  // recorded predecessor, evaluated before the scripted state's OnEnter
    const SwingTrackerStart* swingTracker = nullptr;  // prior-frame numeric context, scripted Swing only
    const SwingCameraStart* swingCamera = nullptr;  // recorded pre-entry local camera history, scripted Swing only
    bool ground = false;  // entry on the ground: TransitionIdle, then MSM2's Idle/Run states
    // Traversal-only mode (the settings' control mode): GTA keeps the ground; the traversal hands the hero back once a
    // ground state settles (Output::grounded) and Back cancels it (Output::cancelled).
    bool handBack = false;
    // A fresh natural GTA hand-over: GTA's rendered FOV (vertical, degrees) with `camera` is the previous camera node
    // MSM2's activation blend 0x2987f60 eases from to the Follow camera's own lens. 0: none (recorded camera
    // histories stay internal).
    float externalFov = 0;
};

// Per-frame observation of the ped after GTA's own collision resolved last frame's motion.
struct Observed {
    Vec3 pos, vel;
    // The host's own ground below the feet (m): GTA's GET_ENTITY_HEIGHT_ABOVE_GROUND less kPedOrigin (traversal-only
    // mode's hand-back reads it). 0 where the traversal's world is the only ground (tse_game, the host tests).
    float hostGround = 0;
};

// Traversal state as the animation driver needs it (docs/anim.md section 5).
enum class Move {
    Jump,          // HeroStateJump from the ground
    Fall,          // HeroStateFall
    Swing,         // HeroStateSwing
    SwingRelease,  // airborne after letting go of the line
    SwingJump,     // airborne after a jump off the line
    Zip,           // web zip pull
    LaunchPull,    // point launch: pull to the point
    LaunchAir,     // point launch: airborne after the launch
    Glide,         // web wings glide
    LedgeCrest,    // HeroStateLedgeCrest: the vault over a roof edge (then HeroStateJump type 0x2c)
    WallRun,       // HeroStateWallRunMove and its jump up the wall HeroStateWallRunJump
    WallCrawl,     // HeroStateWallCrawlEnter / Idle / Move / ToJump / ToFall
    SwingKick,     // HeroStateMeleeTweakSync: the swing kick
    SprintMount,   // HeroStateSprintMount: the free-run mount onto a roof edge
    PivotDismount,  // HeroStateParkourPivotToDismountJump: the turn on the spot before a ledge drop
    Perch,         // HeroStatePerchEnter / HeroStateBeamIdle
    ScaledLedge,   // HeroStateScaledAnimToLedge: the ledge grab's clip onto the ledge
    LedgeVault,    // HeroStateLedgeVault: the vault up from a ledge grab onto a low ledge
    Slingshot,     // HeroStateSlingshotPlant: the ground slingshot's charge (then HeroStateSwingJump type 0x12)
    VaultDismount,  // HeroStateVaultDismount: the drop down the far side of a wall after SprintMountToVault
    DodgeToWall,   // HeroStateDodgeToWall: the dodge onto a wall the swing kick meets, the hold there
    MeleeSynced,   // HeroStateMeleeSynced: the ground combo and the other Synced WAM moves
    Ground,        // HeroStateIdle / HeroStateRun, with their own mover motion
    WallFlop,      // HeroStateWallFlop: the air hit reaction's impact on a wall, then its fall
    WebStrike,     // HeroStateWebLineFire / HeroStateTraversalStrikeFlight: the air web strike (HostWebStrike)
    WebFire,       // HeroStateStationaryFire: the RB web shooter on the ground (HostWebShooter)
    SyncedThrow,   // HeroStateSyncedThrow: the web yank's kick throw of a ped (HostSyncedThrow)
    JumpToAirTarget,  // HeroStateJumpToAirTarget: the jump up to a launched ped (HostJumpToAirTarget)
    WebWhip,       // HeroStateWebYankAndThrow: the web whip on an armed ped (kind 0x13), the web throw of an unarmed ped or a vehicle (HostWebWhip)
};

struct AnimState {
    Move move;
    float swingTime;   // Swing_Time = sat(arc angle / 180), monotonic within one swing
    bool rightHand;    // web line in the right hand
    bool kick;         // swing kick started this frame
};

class WebRopes;
struct ThreatInput;
struct ThreatOutput;

// The hero's synced attack the GTA peds' MSM2 reactions follow (enemy.h): HostMeleeSynced's attack instance on the
// hero graph at instance time `time`, its SyncedAnimImpactEvent / SyncedAnimReleaseEvent times (-1 without one), the
// guest class (the move anim's +0x24) and the guest peds; attack false while none runs.
// A hit ped's reaction asks the hero's HitPause for its share when it starts (0xaf6010, docs/re/hit-pause.md): the hero's remaining pause (a staged one counts as
// applied), once, for a ped his hit listed; 0 for none.
struct HitPauseShare {
    virtual ~HitPauseShare() = default;
    virtual float take(int ped) = 0;
};

// The objects of the hero's WAM graph defs by type (HostWam): MSM2's IsA (vf+0x40) of one, for what a guest reads of the hero's move (its damage application).
struct WamObjects {
    virtual ~WamObjects() = default;
    virtual bool isA(const void* object, uint32_t typeHash) const = 0;
};

struct EnemyHero {
    Mat4 world{};  // the hero's matrix (feet, scale 1)
    bool attack = false;
    float time = 0.0f, impact = -1.0f, release = -1.0f;
    float lead = 0.0f;  // the impact manager's fire lead this frame (wam.h ImpactFireLead): the guests join once impact <= time + lead, the fire's own test
    uint32_t guestClass = 0;
    std::vector<int> guests;
    uint32_t wamFlags = 0;  // the hero's HeroWAMUser +0xec WAMUserStateFlags (the react context's damager state)
    float dt = 0.0f;        // the hero's own frame time, the clock of his synced guests too (0: the world's; they differ in a knock-out's slow motion)
    // The hero's HitPause (HostWam): realDt the unscaled frame time the peds' own HitPause components count down on (a ped's hold is its own component's: its synced
    // reaction asks the hero's pause for its share through `share`; said as a pause, not as dt 0, which the guest clock reads as "the world's").
    float realDt = 0.0f;
    HitPauseShare* share = nullptr;
    const WamObjects* objects = nullptr;  // null: the guests take every synced reaction (no move's damage application can be read)
};

// The guests' side of the hero's synced attacks (HostEnemies, enemy.h).
struct SyncedActor;  // syncanim_host.h
class AirCombatHost;  // air_combat_host.h

struct MeleeGuests {
    virtual ~MeleeGuests() = default;
    // The hero's move started with this target ped and its packet (0x10b87a0's 0x69bdc0); move: the packet's move
    // (its kCdMove handle's 0xfbe2c0 image, the react graph's selectors read it).
    virtual void moveStart(int ped, const msm2::melee::DamagePacket& packet, const uint8_t* move) = 0;
    // The ped can play the react class of a hero move (the bot host has the class and its clips baked). The WAM does not pick a move whose class a ped cannot play.
    virtual bool canPlay(uint32_t /*guestClass*/) const { return true; }
    // A webbed ped is stuck to the wall behind it: BotStateWallStuck's request as BehaviorBotReactGraph 0x4bd5f0 builds it (0x7c bytes, msm2/wall_hit.h), MSM2 space.
    virtual void webWall(int ped, const uint8_t* request) = 0;
    // The peds whose wall state created its web patch since the last call (BotStateWallStuck's late update, 0x16cd010): the blanket's start.
    virtual std::vector<int> takeWebPatches() { return {}; }
    // A ped is webbed (the tracker's effect starts) with no wall behind it: the bot's reaction to the StatusWebbedImpact event. False: the react graph has none and the
    // ped stays the World's.
    virtual bool webImpact(int ped, const Vec3& dir) {
        (void)ped, (void)dir;
        return false;
    }
    // A web shot hit a ped that has not noticed the hero (WorldPed::aware false): MSM2's bot confirms the hit and plays BotStatePlayAnim StandToTense, the turn to
    // the shooter (docs/re/enemy-react.md "Round thirty-one"). shooter: the hero's position, MSM2 space. False: the ped is not taken (a reaction of the hero's
    // holds it, or no bot host); the shots after the first find the ped aware and do not ask.
    virtual bool webTense(int ped, const Vec3& shooter) {
        (void)ped, (void)shooter;
        return false;
    }
    // A synced move of the hero's SyncedAnimManager takes the ped as its guest: the bot's graph plays guestClass and
    // the bot is the manager's from here; the actor (for HostSyncedAnim) is valid until syncEnd. syncPlace every
    // frame: the manager's placed transform of the guest. syncEnd: the move let it go, the hero's final blow, and GTA's
    // ragdoll takes it; thrown: at the move's release, launched as the react graph's fly back of the throw says.
    // direction: the hero graph's kDirection tag at the move's start (0: unset): the guest's class picks its clip of the
    // pair by the same tag (the kick throw's hero and guest classes key their four clips alike).
    virtual SyncedActor* syncBegin(int ped, uint32_t guestClass, uint32_t direction) = 0;
    virtual void syncPlace(int ped, const Mat4& world) = 0;
    virtual void syncEnd(int ped, bool thrown) = 0;
    // The ped is still the manager's guest (false once it died or left the world: its actor is gone).
    virtual bool syncActive(int ped) const = 0;
    // A melee move's manager (HostMeleeSynced on the real SyncedAnimManager): the hero's Start comes before the guests' reactions, so the ped is a
    // participant first as a preview: a private graph that plays guestClass from time 0 (the engine's guest instance at the hero's Start), the ped itself
    // untouched. syncRefresh (every frame) puts the ped's matrix on the preview. join: the bot's synced reaction calls it from its own start, in the
    // bot's frame, with its own actor (over the graph its reaction plays) and the request of its class: the manager's Join, that request, the manager's
    // Start of the guest, in the order of BotStateSyncedHitReact's OnEnter 0x888980 (0x369d2e0, the class request, 0x369cc80: Join's tags are on the graph
    // when the class picks its clip); false: the manager is gone and the request was not called. From then on the bot is driven: syncPlace(ped, the
    // manager's placed transform) every frame.
    // syncDriven: still the manager's (false once the reaction ended or the ped left). syncPreviewEnd: the move ended, the preview and the drive go.
    using SyncJoin = std::function<bool(SyncedActor*, const std::function<void()>& request)>;
    virtual SyncedActor* syncPreview(int ped, uint32_t guestClass, SyncJoin join) = 0;
    virtual void syncRefresh(int ped) = 0;
    virtual bool syncDriven(int ped) const = 0;
    virtual void syncPreviewEnd(int ped) = 0;
    // [ours] The hero's AirCombatMotion step of this frame (negative: down) reaches the manager's guest before the manager solves: the guest's actor moves with it, so that
    // the anchor of the pair and the hero follow (jump_to_air_host; the takes' guests and the hero sink and lift by the sum of the steps). Only the driven guest of a manager.
    virtual void syncShift(int /*ped*/, float /*dy*/) {}
    // The web whip took the ped's weapon (webwhip.h): MSM2's AI of the ped stops and it stands where it is until weaponStrike or weaponRelease.
    virtual void weaponHold(int /*ped*/) {}
    // The whip's weapon reached the ped, coming along `dir` (horizontal, unit): the move's final blow (one hit per enemy), the ped flung along dir and dead; `kinetic` scales the
    // fly back's speed (the FlybackReactionMod's KineticMultiplier from the hero config's per-spin data, 1 without one).
    virtual void weaponStrike(int /*ped*/, const Vec3& /*dir*/, float /*kinetic*/) {}
    // The whip ended without its strike (a hand-back, a cancelled throw): GTA takes the ped back.
    virtual void weaponRelease(int /*ped*/) {}
    // The web throw of an unarmed ped (webwhip.h, kind 0x1d): the ped is the thing on the hero's web. carryBegin: the state's hit test reached it (MSM2: the reaction of
    // kind 0x1d, the react graph's BotReactAttachedToWebNodeDef, and a BotWebAttachedMarker with the hero's clip class): it is the host's from here and plays `cls`, the
    // hero's clip class, on its own graph (the node's MatchSourceAnim); carryClass: the hero's clip class changed; carryPlace every frame: `hold`, where the web holds
    // it (the position its pelvis is put at, as the clip pair has it; the forward toward the hero), and the hero's clip phase (0 .. 1), which its class of the same
    // clip follows. carryThrow:
    // the throw's release, the node's OnThrowAway: flung along `dir` (horizontal, unit) as the react graph's fly back of that plug says, the move's final blow. OURS: with
    // aimDist > 0 the launch is pitched (the speed kept) to reach the point aimDist metres away horizontally and aimRise metres higher (throwaim.h); returns the launch velocity.
    // carryAbort: the state ended without its throw (the node's OnAbort): GTA takes the ped back.
    virtual void carryBegin(int /*ped*/, uint32_t /*cls*/) {}
    virtual void carryClass(int /*ped*/, uint32_t /*cls*/) {}
    virtual void carryPlace(int /*ped*/, const Mat4& /*hold*/, float /*phase*/) {}
    // OURS (bodyclear.h): the hero's body this frame (world) for a carried person to be kept clear of (the air throw); sent before carryPlace. A person never sent one is held where
    // the web puts him (the ground throw). carriedBody: the person's body as it is shown (world, with the push), false without a carried person.
    virtual void carryBody(int /*ped*/, const Body& /*hero*/) {}
    virtual bool carriedBody(int /*ped*/, Body* /*out*/) const { return false; }
    virtual Vec3 carryThrow(int /*ped*/, const Vec3& /*dir*/, float /*aimDist*/, float /*aimRise*/) { return {}; }
    virtual void carryAbort(int /*ped*/) {}
    // The BotStateKnockUpCommunicator of the ped's bot (msm2/bot_knockup_comm.h), the hero's side: knockUpHero is one of its three setters (Arrival:
    // 0x848f50 with the time the hero still needs, HeroStateJumpToAirTarget's message; Reached: 0x848f20, HeroStateMeleeAir's processor OnEnter; both
    // add the component when the bot has none; Release: 0x848ef0, those states' exits, only on a bot that has one). knockUpPoint: the component's
    // +0x5c and +0x6c (where BotStateKnockUp will be at the top of its rise), as HeroStateJumpToAirTarget's 0x1242c70 reads them; false: no component.
    enum class KnockUpCall { Arrival, Reached, Release };
    virtual void knockUpHero(int /*ped*/, KnockUpCall, float /*time*/) {}
    virtual bool knockUpPoint(int /*ped*/, uint8_t* /*active*/, Vec3* /*point*/) const { return false; }
    // The hero's air combat helper and its AirCombatMotion components (air_combat_host.h): a bot in an air combo takes its copy's height step
    // (BotStateKnockUp, 0xfaa950) and updates it in its own frame. Set by the traversal that owns them (Traversal::setGuests).
    virtual void setAirCombat(AirCombatHost* /*air*/) {}
};

struct Output {
    Vec3 pos, vel;   // pos: the mover's placement after the state's move, as the ped's origin (kPedOrigin along up
                     // from the feet; the host sets the ped there); vel: the state's move plus the ridden surface's
                     // carry per second (GTA gets it at the hand-back)
    Vec3 forward;    // facing, unit, horizontal: the ped's heading in tse_game's ped
    Vec3 up, front;  // the drawn body's up axis and facing, orthonormal: the hero matrix's in the states that pose it
                     // (crawl, perch, launch pull: the crawl clips lie along front), else world up and forward; the
                     // GTA ped's rotation
    Mat4 camera;     // rows X, Y (up), Z (forward), translation
    Mat4 cameraFollow;  // the follow camera after FollowCameraMover frame B, before the roll / pitch effects and the
                        // shakes: what MSM2 recordings give as its camera (mover_frame_b post 'cam')
    float cameraFov;    // the MSM2 camera system's FOV as GTA's vertical FOV in degrees (SET_CAM_FOV)
    int combatCamera;   // MSM2's combat camera (g_combatCamera): 0 the follow camera is the hero's, 1 the blend into the combat camera, 2 the combat camera
    // The hero is in HeroStateIdle or HeroStateRun on the ground and the hero graph's layer 0 holds that class alone
    // (MSM2's crossfade out of a landing or roll is over): a hand-back to GTA locomotion now carries the pose over
    // without a snap (docs/log/claude-freeplay.md "kinematic hosted ped").
    bool settled;
    bool grounded;   // traversal-only mode: settled with the host's ground under the feet: hand back to GTA
    bool cancelled;  // traversal-only mode: Back / View pressed: hand back to GTA (falls under GTA's own control)
    bool line;       // the hero hangs on a web line (swing, launch pull); lineAnchor is its world end
    Vec3 lineAnchor;
    WebRopes* webs;    // the hero's web lines (the traversal's): the host runs their update and draws them
    // A hosted melee move has lines whose two ends the clip authors (WebLineLocationWebEndJoints): their near end is MSM2's pose web start (igLoc_*_webStart, which the clip moves away from the
    // hand at times: Kill_v13's goes to the floor at 1.4 m to each side), not GTA's hand (HostMeleeWebLines::onHeroJoints).
    bool webNearOnPose = false;
    const std::vector<struct WebShot>* shots = nullptr;  // the web shots in flight (webshooter.h)
    const std::vector<struct CineWebStrand>* cineWebs = nullptr;  // a finisher's cine web strands (cineweb.h): the host draws them
    const std::vector<struct WebBlanketSheet>* blankets = nullptr;  // the web blankets on downed enemies (webblanket.h): the host draws them
    const char* state;  // name of the active traversal state (logging)
    bool freeFall;      // a jump/fall-family state, held by no line, wall or wings: GTA's fall task for the voice
    bool wings;         // the web wings mesh is shown (HeroTraversalTracker +0x76e bit 2, 0xf33370)
    AnimState anim;
    Mat4 actor, previousActor;  // actual current/prior hero placement, MSM2 axes, feet origin, row vectors
    float moverContactTime;    // native MoverStandard +0x6dc, positive on ground, negative in air
    uint8_t transitionFlags801;  // actual HeroTransitionManager+801;cloth gravity reads bit1 via11387c0
    uint8_t transitionFlags802;  // HeroTransitionManager +0x802 (bit 3 X is trick mode, bit 4 an enemy in range)
    int8_t combatState;          // CombatTracker +0x48
    uint32_t meleeMove;          // TM +0x168's last WAM move handle (0 none)
    EnemyHero enemy;             // the hero's synced attack for the peds' reactions
    bool strike;                 // the hero's melee clip reached its impact this frame: the host's own physics on the
                                 // vehicles and objects in front of him (not MSM2's: it has no such targets)
    int32_t meleeTargets;        // its target count (-1: the handle is stale)
    uint32_t meleeState;         // its HeroStateType hash
    bool heroInvulnerable = false;  // a stealth takedown runs (MSM2's takedown component sets the hero invulnerable, 0x10f87d0): GTA's damage to
                                    // the hero is refunded (host.cpp), no MSM2 hit reaction
    uint32_t pickCalls, pickHalo, pickHandle;  // HostWam::PickLog
    int32_t pickType, pickKind;
    uint32_t wamPeds;            // the peds HostWam got this frame
    const ThreatOutput* threats;  // MSM2's attack warnings this frame (threat_host.h): the halo, the ranged warnings,
                                  // the dodged attacks, the damage filter, the time scale
};

// An attachable volume in MSM2 space: a baked SwingVolumes record (static, from the .tsvol) or one built each
// frame from a GTA vehicle's model bounding box (dummy traffic has no collision, so volumes and analytic ray
// tests are the only way to find it).
struct Volume {
    const tsvol::Record* rec;
    int entity;  // 0 for static volumes, else the GTA vehicle handle
};

struct RayHit {
    Vec3 pos, normal;
    float dist;
    int entity;  // 0 = map geometry
    bool vehicle;  // the hit entity is a vehicle
    // MSM2's surface (engine_world.h Msm2Surface): triangle flags, PhysicsAVMaterials index, material key. The test
    // worlds' boxes leave the map's flags.
    uint16_t flags = 0x6bf;
    int16_t material = 0;
    uint64_t key = 0;
};

// TASK_PLAY_ANIM flag bits.
constexpr int kAnimLoop = 1, kAnimHoldLast = 2, kAnimSecondary = 32;

struct ClipSink {
    virtual ~ClipSink() = default;
    // Starts dict/clip at phase (0..1), replacing the playing one. Blend times in seconds, 0 = cut. flags: kAnim* bits.
    virtual void play(const char* dict, const char* clip, float blendIn, float blendOut, int flags, float phase) = 0;
    // Starts a blend of three clips (clips[i] in dicts[i]; weights sum to 1) at their phases (0..1), replacing the
    // playing clip or blend.
    virtual void playBlend(const std::string (&dicts)[3], const std::string (&clips)[3], const float (&weights)[3],
                           const float (&phases)[3], float blendIn, float blendOut, int flags) = 0;
    // The bone filters (GTA's BONEMASK_* hashes, 0 = the whole body) of the next playBlend()'s three priorities, which it uses
    // and forgets: a priority with a filter lays its clip over the ones below on those bones only.
    virtual void setFilters(const uint32_t (&)[3]) {}
    virtual void setWeights(const float (&weights)[3]) = 0;  // the playing blend's weights
    // The playing blend's weights as the priorities have them, each laid over the ones below by its own weight (the first is 1): a priority
    // with a bone filter is a clip over the arm, not a grid clip of a barycentric mix.
    virtual void setLayers(const float (&)[3]) {}
    virtual void setTimes(const float (&phases)[3]) = 0;     // the playing blend's phases, 0..1
    virtual void setRate(float rate) = 0;
    virtual void stop(float blendOut) = 0;
    // Requests the dictionary; true once it is resident.
    virtual bool load(const char* dict) = 0;
    // The playing time (phase 0..1) of the clip play() / playBlend() started as the engine reports it, -1 when none is playing or the sink cannot ask (the
    // plugin's log puts it next to the phase the host sent, to tell a clip GTA does not play from one the host does not advance).
    virtual float playTime() const { return -1.0f; }
    // True when play() / playBlend() started a clip and the engine says it is no longer playing (another task replaced it); false when it plays or the sink cannot ask.
    virtual bool lost() const { return false; }
};

// A ped near the hero (MSM2 space) as the WAM target pick reads it (wam.h); GtaWorld fills it from GTA.
struct WorldPed {
    int entity = 0;
    Mat4 m{};                // its world matrix: rows right, up, forward, position (the feet)
    Vec3 velocity{};         // m/s
    bool dead = false;       // dead or dying
    bool inAir = false;      // not on the ground
    bool ragdoll = false;    // in a ragdoll
    bool visible = false;    // a clear line from the hero's chest to its chest
    float heightAbove = 0;   // its feet above the ground below them (0 standing)
    float groundTime = 0;    // seconds on the ground (> 0), or minus the seconds in the air
    float health = 0;        // GTA's health (a ped is dead at kPedDeadHealth and below)
    uint32_t botFlags = 0;   // WAMTarget state bits of an MSM2-driven ped's reaction (World::pedBotState)
    // Has noticed the hero: WAMTarget's kAwareOfHero 0x200000 (WAMIsTargetStealthableNode 0xfd8450 needs it clear). OURS: GTA peds have
    // no MSM2 awareness, GtaWorld::pedAwareOfHero decides; true is the answer of a World that does not (the tests' default).
    bool aware = true;
};
// GTA's ped health at which a ped is dead (peds run 100..200).
constexpr float kPedDeadHealth = 100.0f;
// GTA damage no ped survives (health 100..200 plus armour): the hero's hits are final blows.
constexpr int kLethalDamage = 10000;
// The one-hit rule; the ctl command `one_hit 0` turns it off for comparisons with MSM2 references, whose enemies
// survive a hit (then a hit does the packet's damage and the kill check asks GTA's health).
inline bool g_oneHit = true;
// A held web strike button swings an unarmed ped round on the web and throws him (ours; the user, 2026-10-13: "theres no swing at all"). Off: MSM2's own yank of
// an unarmed enemy, the kick throw (HeroStateSyncedThrow), which the tests against MSM2's takes run (webthrow_host).
inline bool g_holdSwingsPeople = true;
// A held web strike button at an ARMED ped: MSM2's Web Whip (his weapon pulled from his hand, spun, thrown back at him) when on; off, he is swung round like an
// unarmed one. Off in the plugin: the user, 2026-10-14, "screw weapon grab, just person grab imo". The tests against MSM2's whip takes turn it on.
inline bool g_weaponWhip = false;
// The hero's focus bars kept full (user, 2026-10-12: "always full"); the ctl command `focus_full 0` turns it off for
// comparisons with MSM2 references (the bars then stay as the save leaves them, without a source of focus).
inline bool g_focusFull = true;
// HARNESS ONLY (gta/harness/finisher_bar.py): the WAM picker's forced variety (MSM2's debug variable .data 0xba9ba1c, WamPickerEngine::forcedVariety):
// the hero class id (variety +0x14) every ground variety pick takes when the action has it; 0 = off. The ctl command `force_variety <hex>` sets it.
inline uint32_t g_forcedVariety = 0;
// HARNESS ONLY (gta/harness/finisher_bar.py): the finisher's camera clip. MSM2 picks one of the move's camera clips by the best facing against the follow camera (HostAnimCamera::pick),
// so two runs of one move differ in camera when the follow camera stands differently; a non-empty value is a substring of the clip's file name (e.g. "launch_slam_cam03") that the
// pick must take when one of the move's clips has it. The ctl command `force_camera_clip <name|->` sets it. Empty = MSM2's own pick.
inline std::string g_forcedCameraClip;
// MSM2's combat camera hosted in fights (combat_camera_host.h): off until its stand-ins are ports and a live look accepts it; the ctl command
// `combat_camera 1` turns it on.
inline bool g_combatCamera = false;

// A ped near the hero (MSM2 space) as MSM2's avoid list [cache+0x2c0] reads it (fn_1095540): Run steers around and
// slows for the ones within 2 m ahead (RunAvoid).
struct CrowdPed {
    int entity = 0;
    Vec3 pos{};       // the feet
    Vec3 velocity{};  // m/s
};

// An MSM2 enemy: every living human ped but the player's (the user's decision: all GTA peds are enemies and stay
// attackable; animals are not). fighting: the ped is in the fight with the hero, MSM2's TargetData set (the actors
// targeting the hero, HTM vf12's combat words and CombatTracker's attackers) as GTA's attitude gives it (GtaWorld::
// enemies): GTA's combat AI on the player, a ped the hero hit that has not fled, or a police ped while wanted. The
// user's rule (AGENTS.md "Combat state"): MSM2's combat state only once a fight begins.
struct WorldEnemy {
    int entity = 0;
    Vec3 pos{};             // the feet (MSM2 space)
    bool rider = false;     // in or on a vehicle (MSM2's RidableRider)
    bool fighting = false;  // in the fight (MSM2's TargetData set)
};

// A hit the hero's melee sent a ped (msm2::melee::DamagePacket's values): GTA's damage (the World); the reaction
// is MSM2's (enemy.h).
struct PedHit {
    int entity = 0;
    float amount = 0;        // DamageAmount
    int32_t knockback = 0;   // KnockbackLevel (0 none, 1 twitch, 2 stagger, 3 knockback, 4 heavy, 5 knockdown, 6 fly
                             // back, 7 heavy knockdown, 8 airborne, 9 pop up, 10 super fly back)
    float knockbackAmount = 0;
};

// A hit GTA dealt the hosted ped this frame, as the fields of MSM2's DamagePacket (msm2/state_hit_react.h kPkt*) the
// host's mapping (herohit.h) fills: the hero's HeroHealth records it and TransitionHitReact picks the reaction.
struct HeroHit {
    int32_t type = 0;            // Type (kMelee 1, kBullet 2, kFire 3, kExplosion 4, kScript 6, kKinetic 7)
    int32_t category = 0;        // Category (the same enum; 1, 2, 7 and 36 take the direction from the attacker)
    float amount = 0;            // GTA's health and armour lost
    int32_t knockback = 0;       // KnockbackLevel (PedHit's)
    float knockbackAmount = 0;   // what HeroHealth's stagger meter adds
    bool attacker = false;       // attackerPos holds the attacking entity's position
    Vec3 attackerPos{};          // MSM2 space
    Vec3 hitDirection{};         // HitDirection, MSM2 space (0: none)
};

class World {
public:
    virtual ~World() = default;
    // [ours] The map queries also meet the stair slopes (GTA's collision proxy over a staircase's treads, which its peds walk up; the
    // shape tests do not see them). Set (StairsScope) while the hero's mover and the stairs smoothing query.
    bool stairs = false;
    // The peds within radius of center (MSM2 space), nearest first. A world without peds has none.
    virtual void peds(Vec3, float, std::vector<WorldPed>& out) { out.clear(); }
    // The peds on foot within radius of center (MSM2 space), no line of sight test. A world without peds has none.
    virtual void crowd(Vec3, float, std::vector<CrowdPed>& out) { out.clear(); }
    // The enemies within radius of center, nearest first. A world without peds has none.
    virtual void enemies(Vec3, float, std::vector<WorldEnemy>& out) { out.clear(); }
    // GTA's reaction to a melee hit on a ped (GtaWorld). Worlds without peds get no hits.
    virtual void hitPed(const PedHit&) { throw std::logic_error("this World has no peds"); }
    // A web shot hit a ped (dir: the shot's direction), and a ped's web status reached its limit: it is webbed for
    // `seconds` from now (again with a new time when the effect is refreshed).
    virtual void webImpact(int, const Vec3&) { throw std::logic_error("this World has no peds"); }
    virtual void webbed(int, const Vec3&, float) { throw std::logic_error("this World has no peds"); }
    // MSM2 drives the ped (enemy.h): GTA's AI, tasks, physics and collision stop until releasePed. A world without peds
    // has none to drive.
    virtual void takePed(int) { throw std::logic_error("this World has no peds"); }
    // The driven ped's matrix (MSM2 space, the feet, scale 1).
    virtual Mat4 pedMatrix(int) { throw std::logic_error("this World has no peds"); }
    // A ped's joint by MSM2 locator name hash (msm2::assets::NameHash of e.g. igLoc_head) in world space (MSM2): GTA's bone for it; false when the world has
    // no such bone (the melee web lines then end at the ped's bounds centre).
    virtual bool pedBone(int, uint32_t, Vec3*) { return false; }
    // A moving entity's (a vehicle's) matrix in MSM2's axes, rows right, up, back, position; false when it is gone (webblanket.h: the surface entity).
    virtual bool entityMatrix(int /*entity*/, Mat4* /*m*/) { return false; }
    // How far the entity moves between entityMatrix's answer and the frame's picture (GTA: its velocity times the frame; a world that moves
    // entities at once: nothing).
    virtual Vec3 entityLead(int /*entity*/) { return {}; }
    virtual void placePed(int, const Mat4&) { throw std::logic_error("this World has no peds"); }
    // The clips the driven ped plays (its baked MSM2 clips).
    virtual std::unique_ptr<ClipSink> pedClips(int) { throw std::logic_error("this World has no peds"); }
    // GTA's health of the ped is gone (dead or dying).
    virtual bool pedDead(int) { throw std::logic_error("this World has no peds"); }
    // The hero's hit took a driven ped's health (hitPed under the one-hit rule): it is dead to MSM2 and dies in GTA at its hand-back (releasePed).
    virtual bool pedDoomed(int) { return false; }
    // GTA takes the ped back: its AI (ragdoll false) or GTA's ragdoll (a dead ped: GTA's death).
    // GTA takes the ped back: its AI (standing), or its ragdoll (the end of a combat exchange: a knockdown, a final
    // blow, death) launched at velocity (MSM2 space, m/s).
    virtual void releasePed(int, bool, const Vec3&) { throw std::logic_error("this World has no peds"); }
    // A taken ped's MSM2 state for peds() (GTA's in-air and ragdoll tests see a frozen ped standing): airborne (in the
    // air), its reaction's WAMTarget state bits (WorldPed::botFlags). Cleared by releasePed.
    virtual void pedBotState(int, bool, uint32_t) { throw std::logic_error("this World has no peds"); }
    // A released ped's AI fights the player (an MSM2 attack response).
    virtual void pedFight(int) { throw std::logic_error("this World has no peds"); }
    // The weapon in the ped's hand (GTA's weapon hash), 0 when it is unarmed or this World has no peds (webwhip.h: the web whip takes it).
    virtual uint32_t pedWeapon(int) { return 0; }
    // The web whip's weapon (webwhip.h, whipweapon.h): taken from the ped's hand it is a prop the host places every frame (collision off) until dropWeapon. `taken` is false
    // when the ped holds none; `handle` 0 when the weapon's model is not in memory (the weapon is gone from the hand and nothing is shown); `hand` the weapon's position
    // (MSM2 space).
    struct WeaponTaken {
        bool taken = false;
        uint32_t handle = 0;
        Vec3 hand{};
    };
    virtual WeaponTaken takeWeapon(int) { return {}; }
    virtual void placeWeapon(uint32_t /*handle*/, const Mat4&) {}
    // The prop leaves the host's hands: it falls from where it is with `velocity` (m/s, MSM2 space) under GTA's physics.
    virtual void dropWeapon(uint32_t /*handle*/, const Vec3& /*velocity*/) {}
    // The web whip's carried entity (webwhip.h: the same hero state on a vehicle or an unarmed ped; the target's side is ours for a vehicle). aimedVehicle: the vehicle
    // the camera (rows X, Y, Z, translation) looks at, 0 without one. carryable: what the entity is to the whip now (None: nothing, or gone), its size (a vehicle's
    // model box: half its longer horizontal side and half its height; a ped: its body) and its origin. carryTake: the web has the entity (a parked vehicle gets its physics); carryMove every frame: it follows
    // `to` (its origin's place) by velocity, so what it meets on the way is hit by the world's physics, turning at `turn` rad/s about up; carryThrow: let go with
    // `velocity` (m/s), a vehicle wrecked as it leaves; carryDrop: the state ended without the throw, the entity falls where it is.
    struct Carryable {
        enum class Kind { None, Ped, Vehicle } kind = Kind::None;
        float half = 0.0f, halfHeight = 0.0f;
        Vec3 pos{};
        bool aircraft = false;  // a helicopter or plane
    };
    virtual int aimedVehicle(const Mat4& /*camera*/, bool /*airborne*/) { return 0; }
    virtual Carryable carryable(int /*entity*/) { return {}; }
    virtual void carryTake(int /*entity*/) {}
    virtual void carryMove(int /*entity*/, const Vec3& /*to*/, float /*dt*/, float /*turn*/) {}
    virtual void carryThrow(int /*entity*/, const Vec3& /*velocity*/) {}
    // [ours] The thing on the line reacts (whipcarry.h react / strain): its top tips toward `toward` (horizontal unit, from it to the hero) at `rate` rad/s (negative: away), on
    // top of what carryMove gave it; called after carryMove.
    virtual void carryLean(int /*entity*/, const Vec3& /*toward*/, float /*rate*/) {}
    virtual void carryDrop(int /*entity*/) {}
    // Volumes whose XZ disc intersects the disc (center, radius): static records plus vehicle boxes.
    virtual void gather(Vec3 center, float radius, std::vector<Volume>& out) = 0;
    // Nearest hit of the segment a->b against map collision (GTA shape test, ped ignored) and vehicle boxes.
    virtual bool ray(Vec3 a, Vec3 b, RayHit& hit) = 0;
    // Nearest hit of a sphere of `radius` swept from a to b (map collision, ped ignored, and vehicle boxes).
    virtual bool sweep(Vec3 a, Vec3 b, float radius, RayHit& hit) = 0;
    // First contact of the capsule (axis a-b, radius) moved along `move` (map collision and objects, ped ignored):
    // dist the distance moved to it, pos the obstacle's point, normal from it toward the capsule. A capsule touching
    // at the start and moving away does not hit, nor one that starts overlapping the obstacle.
    virtual bool capsuleCast(Vec3 a, Vec3 b, float radius, Vec3 move, RayHit& hit) = 0;
    // The `maxHits` nearest hits of ray(), sweep() and capsuleCast() among the surfaces whose flags meet `mask` (a
    // request's +6: any common bit in 0x7ff; none there meets every surface, as 0x2bd83c0 skips the test), as the engine collision keeps them (CollisionWorld::segment / capsule with a hit
    // limit and a surface filter: one per primitive, the first found, then each nearer one in the place of the
    // farthest); maxHits 1 is the single query. A world without them answers its single hit when the mask meets its
    // surface (exact for the test worlds, whose surfaces are all the map's).
    virtual void rays(Vec3 a, Vec3 b, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) {
        single(maxHits, out);
        RayHit h{};
        if (ray(a, b, h) && meets(h, mask)) out.push_back(h);
    }
    virtual void sweeps(Vec3 a, Vec3 b, float radius, uint16_t maxHits, uint16_t mask, std::vector<RayHit>& out) {
        single(maxHits, out);
        RayHit h{};
        if (sweep(a, b, radius, h) && meets(h, mask)) out.push_back(h);
    }
    virtual void capsuleCasts(Vec3 a, Vec3 b, float radius, Vec3 move, uint16_t maxHits, uint16_t mask,
                              std::vector<RayHit>& out) {
        single(maxHits, out);
        RayHit h{};
        if (capsuleCast(a, b, radius, move, h) && meets(h, mask)) out.push_back(h);
    }
    // The `maxHits` first contacts of the convex hull of `pts` grown by `radius` moved along `move` (hknp's convex
    // cast shapes, e.g. the crawl body's cylinder, msm2/cylinder.h), as capsuleCasts keeps them.
    virtual void convexCasts(const std::vector<Vec3>&, float, Vec3, uint16_t, uint16_t, std::vector<RayHit>&) {
        throw std::logic_error("this World has no convex casts");
    }
    static bool meets(const RayHit& h, uint16_t mask) { return !(mask & 0x7ff) || (h.flags & mask); }
    // Every obstacle closer than radius to c: dist the distance to its surface, pos its closest point, normal from
    // it toward c.
    virtual void overlap(Vec3 c, float radius, std::vector<RayHit>& out) = 0;
    // World transform of a vehicle volume's entity this frame (static volumes do not move).
    virtual Mat4 entityTransform(int entity) = 0;
    // Velocity (m/s) of a vehicle volume's entity this frame; worlds without vehicles have no entities to ask about.
    virtual Vec3 entityVelocity(int) { throw std::logic_error("no entities"); }
    // The mover's body pushes the entity it hit (0x3523060 -> 0x2a0aad0): `entity` the hit's entity id (0x2bf17e0),
    // `pos` the contact, `normal` from the entity toward the hero.
    virtual void pushEntity(uint32_t, Vec3, Vec3) { throw std::logic_error("no entities"); }
    // Volumes whose bounding sphere (center, radius) touches the sphere (c, r), static ones in file order, then
    // vehicle boxes (the query port/attach's VolumeDatabase makes).
    virtual void spheres(Vec3 c, float r, std::vector<const tsvol::Record*>& out) = 0;

private:
    static void single(uint16_t maxHits, std::vector<RayHit>& out) {
        if (maxHits > 1) throw std::logic_error("this World answers the nearest hit only");
        out.clear();
    }
};

// World::stairs on for a scope, unless the harness has switched the stair slopes off (ctl stairs_slope 0: a before / after in one boot).
extern bool g_stairsSlope;
extern float g_stairsRaise;  // [ours] stairs.h: metres per unit of grade the drawn body is raised while climbing (harness: ctl stairs_raise)
extern bool g_stairsPhase;  // [ours] stairs.h kStairSlope: the run graph's slope variable is held on stairs (harness A/B: ctl stairs_phase 0)
struct StairsScope {
    explicit StairsScope(World& w) : w_(w), was_(w.stairs) { w.stairs = g_stairsSlope; }
    ~StairsScope() { w_.stairs = was_; }
    StairsScope(const StairsScope&) = delete;
    StairsScope& operator=(const StairsScope&) = delete;

private:
    World& w_;
    bool was_;
};

// Perch targeting's lock for the log (PerchTargeting +0xf9c Lock, +0xf9d LockReady, +0xfb9 Found, +0xdc8 Count).
struct PerchLock {
    bool lock, lockReady, found;
    uint32_t count;
};

// The hero entered a water state the host does not run (HeroStateSwim, HeroStateWaterSkidLocal): TransitionSwim's
// request throws it (Ported::swim); the host hands the ped to GTA, whose swimming takes over, and starts a fresh
// traversal (the state machine stopped inside the requesting state's checks).
struct WaterEntry {
    const char* state;  // "swim", "water_skid"
};

// A hosted fall with nothing under the ped's origin down to the map's floor (the hero mover's capsule swept straight
// down, Ported::belowAllCheck): no surface of the host's collision will catch him. GTA's own collision agrees there
// (live probes at the Pillbox Hill metro shaft 335.4,-592.9, Paleto -152.6,6402.1 and West Vinewood -455.4,287.6:
// nothing under any of them in either world); the host hands the falling ped to GTA, whose ped lands where GTA's
// physics puts it (at the metro shaft on the floor edge 0.95 m away) or falls through the world as GTA's ped does
// there, and starts a fresh traversal.
struct BelowAll {
    const char* state;  // the hosted state that fell
    Vec3 pos;           // the ped origin (MSM2 space)
};

class Traversal {
public:
    virtual ~Traversal() = default;
    virtual const char* name() const = 0;
    // Traversal-only mode: one frame of GTA's ped on the ground (`first`: the last frame was not one): MSM2's ground
    // states' jump check. True when it requested a state; enter() then starts it.
    virtual bool ground(bool first, float dt, double inputDt, const Pad& pad, const Seed& seed, World& world) = 0;
    // A state ground() requested, else the seed's entry: on the ground (Seed::ground), a jump request, a perch, a
    // swing or wall run, else a fall.
    virtual void enter(const Seed& seed, World& world) = 0;
    // dt: MSM2's game dt f64 0xc10e6e8; inputDt: its raw frame time f64 0xc10e700, the step of its input clock
    // 0xc10e6f8 and the input histories' and hold timers' dt.
    virtual Output step(float dt, double inputDt, const Pad& pad, const Observed& obs, World& world) = 0;
    // A hit GTA dealt the ped since the last step; the next step records it before the hero state runs.
    virtual void hit(const HeroHit& h) = 0;
    // TransitionHitReact's inputs and answer on the last step that recorded hits (HTM +0x7d0, the air test's mover
    // values, the re-react cooldown, taken or not), then cleared.
    virtual std::string hitNote() = 0;
    // combat.csv's fin_cam column: the finisher's anim camera clip as "name/clip time/lens deg/pick", "-" without one (the pick: "own" MSM2's best facing, "forced" g_forcedCameraClip); the grab's own camera (grabcam.h) as "grabcam/back/lens/weight/half/circle/orbit".
    virtual std::string finisherCameraRow() const { return "-"; }
    // The stairs smoothing's last frame (stairs.h), for main.cpp's stairs_trace: "lift/mover y/mean/under/up/down/blend/weight/move".
    virtual std::string stairsRow() const { return "-"; }
    // GTA's attacks on the ped since the last step (threat_host.h): posted to the hero's HeroDodgeManager queue at the
    // next step's component batches.
    virtual void threat(const ThreatInput& in) = 0;
    virtual PerchLock perchLock() = 0;
    // Where Seed::perch puts the ped standing at `pos` (MSM2 space, the ped origin kPedOrigin above the feet): on the
    // LS point perch nearest his feet.
    virtual Vec3 perchPoint(Vec3 pos) const = 0;
    // The hero's web lines (the rope manager the states call).
    virtual WebRopes& webs() = 0;
    // A frame after the hand-back (GTA's ped: `pos` its origin, `move` its displacement this frame, MSM2 space). MSM2's
    // hero update runs the web line components every frame, so the lines and ropes the traversal left dying keep
    // going until they are gone: a stopped WebShooterLine's 2 s to its Die 0x1033870 (the line batch 0x1033490) and
    // the ropes released or with a release pending (the rope manager update's dissolve). Returns the rope manager while
    // any of them is left (the host then runs its update and draws it, as after step()), else null.
    virtual WebRopes* handedBack(float dt, const Vec3& pos, const Vec3& move) = 0;
    // The GTA peds' reactions the hero's synced attacks drive (the host's HostEnemies).
    virtual void setGuests(MeleeGuests* guests) = 0;
    // The WAMCollisionFinder (what stands behind a melee target: HostWam::setFinderWorld) on or off. Off until
    // HeroStateMeleeIntoCollision, which its records make the picker ask for, is hosted (PENDING row 18).
    virtual void setCollisionFinder(bool) {}
    // The hero's air combat helper and its AirCombatMotion components (air_combat_host.h); null for a traversal without them (a test reads them).
    virtual AirCombatHost* airCombat() { return nullptr; }
};

}  // namespace msm2host
