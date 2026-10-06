// MSM2 web zip on the host, all port code (port/zip): the targeting that runs every frame (HeroTraversalTargeting:
// fallback 0x114e8b0, context 0x11414b0 with the aim 0x1148b20, perch candidates 0x1142750 / 0x1149db0 / 0x1148210,
// fan 0x114c900), the re-zip manager
// (HeroWebZipManager 0x1161e50 / 0x1162000 / 0x1162150), the start from the air driver's vf36 0x12eab40 through
// TM_TransitionWebZip 0x111b670 (td build, driver OnEnter 0x1394260, entry effects 0x1394c10, processor OnEnter
// 0x1390520, vf22/vf23), and the zip frame (CheckTransitions 0x1394750 with the exit velocity, probes 0x1396a30,
// motion vf25 0x1391b30), and HTM vf129 0x111d9d0 (ledge crest, point launch or the AutoLaunchSling zip from a
// perch record, through CrestHost; the sling runs on the same driver and processor). Measured frame order (testset/zip_wall, dev/port-zip-11):
//   air frame:  air CheckTransitions -> vf36 -> start() -> motion() ... -> target()
//   zip frame:  check() (true: left through ZipHost::SwingJump) or motion() ... -> target()
// Collision queries resolve at issue time over World::ray / World::sweep (MSM2 reads them a frame later).
// Configs and the first-entry images come from a snapshot of MSM2 recordings (tools/zip_tuning.py).
//
// HostLedgeCrest runs HeroStateLedgeCrest (port/zip/ledge_crest.cpp), the vault a granted CrestHost::LedgeCrest
// starts, until it hands over to HeroStateJump.
// Paths the host cannot take throw: the force-return dodge (+0x2fd), the camera hold 0x105f970, entities (attach,
// exit +0x2fc, camera modifier +0x309, components +0x30c / +0x311), zip points and the zip-point list, swimming.
// MSM2 space; call inside GameMxcsr. No GTA natives: the standalone engine links this file too.
#pragma once
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "msm2/abilities_slingshot.h"
#include "msm2/dodge_to_wall.h"
#include "msm2/state.h"
#include "msm2/tracker.h"
#include "msm2/zip.h"
#include "msm2/zip_manager.h"
#include "msm2/zip_ledge_crest.h"
#include "msm2/zip_near_ledge.h"
#include "msm2/zip_perch.h"
#include "msm2/zip_stick_lock.h"
#include "msm2/zip_target.h"
#include "msm2/zip_td.h"
#include "traversal.h"

namespace tslp {
class LedgeWorld;
}

namespace msm2::animgraph {
class Graph;
struct Instance;
}

namespace msm2host {

struct ZipTuning;
class SwingAnim;

// What the zip reads from the hero, the camera and the HeroTransitionManager this frame.
struct ZipFrame {
    double now;
    float dt;
    Mat4 hero;                        // hero world matrix (feet origin)
    Vec3 moverVel;                    // MoverStandard velocity without platform motion (HTM +0x7b4 too)
    Vec3 moverUp;                     // MoverStandard +0x600, the zip's entry up (processor +0x138)
    Mat4 camera;                      // gameplay camera (HeroCameraManager vf16)
    Mat4 cameraFinal;                 // HeroCameraManager vf17 0x1059220 (flag 1): the camera system's final camera
                                      // (list +0x78 of .data 0x9efee10: with shake and roll), else as 'camera'
    float fovRad;                     // 0x29851a0: camera FOV in radians, at most 2.44346
    msm2::zip::StickQuery stick;      // StickWorldDirection 0x144e060 with the aim query's arguments
    msm2::zip::StickQuery stickCtx;   // the same with the context's (third argument 0 instead of 0.16); ang unused
    Vec3 moverVelPlatform;            // MoverStandard vf+0x80 with platform motion (r8 0), the context's +0x148
    bool rtDown, ltDown;              // 0x1056910: swing trigger 0xcd07a28, aim 0x514d1888
    uint32_t tm7c0;                   // HTM +0x7c0 flag bits
    uint32_t tm7d0;                   // HTM +0x7d0 flag bits
    uint8_t tm801;                    // HTM +0x801
    uint32_t tmA7c;                   // HTM +0xa7c zip kind
    float tmA8c;                      // HTM +0xa8c seconds since the last ground jump
    // HTM queries of the context: 0x11387d0 (+0x801 bit 6), 0x11389b0 (+0x7ff bit 2), 0x1138620 (air trick input:
    // hold time +0xaf8 above 0.0001 or +0xb00).
    bool htm387d0, htm389b0, htm38620;
    Vec3 cacheD24;                    // [[HTM+0x658]+0xf0]+0xd24 (read with HTM +0x7d0 bit 2)
    uint8_t tracker76f;               // HeroTraversalTracker +0x76f
    uint8_t trackerWall[0x18];        // HeroTraversalTracker +0x104..+0x11b, the wall plane (read with macro 0x4)
    Vec3 moverPlane;                  // MoverStandard vf+0x88, the crawled surface normal (read with macro 0x4000)
    bool aimAssist;                   // 0xf310d0(tracker, 0): tracker +0x770 & 0x18 or +0x314 above 1e-4
    bool slingshotAim;                // [cache+0x128] +0x68 != 0 (also gates TransitionSwing): set in the 24 frames
                                      // of each ground slingshot aim in the recordings
    // HeroMacroState +0x4c, set by the hero state (port-zip-13): air states 0x20, Swing 0x1000, WebZip 0x2000,
    // SwingJump after a zip 0x2020, Idle/Run 0, JumpLandIdle 0x40, wall run 0x4. The context reads 0x4, 0x100,
    // 0x4000 (with the mover plane, not hosted), 0x10000, 0x40000, 0x80000, 0x100000, 0x10000000.
    uint32_t macro;
    uint8_t moverMode;                // MoverStandard +0x716 (vf18 0x350ec00): 0 standing, 1 touching ground that is not
                                      // standable (slope, surface flags), 2 airborne (the air states and the zip)
    bool swingState;                  // the hero has a HeroStateSwingLocal driver (targeting +0x23e)
    bool jumpState;                   // the hero has a HeroStateJumpLocal driver (targeting +0x23f)
    bool airTrickState;               // the hero has a HeroStateAirTrick2Local driver (targeting +0x241)
    // With swingState, the SwingDriver's Swing_WorldAttachA 0x1339490, floor height +0x580 and arc tangent +0x5bc.
    Vec3 swingAttach;
    float swingFloor;
    Vec3 swingTan;
    float jumpGravity, jumpGravityTarget;  // with jumpState: the jump driver's +0x24c and +0x250
    bool groundActive;                // MoverStandard +0x460: ground under the hero (zip ground clamp)
    float groundHeight;               // MoverStandard +0x398
    bool contactSet;                  // MoverStandard +0x2a8: a wall contact (normal at +0x290) is set
    float contactHeight;              // MoverStandard +0x288: its height, a cap on the zip ceiling probe
    // Read by the entry effects. HeroCameraManager +0xd4: the mode 0x1061090 last applied (3 at every recorded
    // web-zip entry, 1 at 4 of 5 AutoLaunchSling entries after a swing); 0x105cfe0(cam, 0).
    uint32_t camD4, camMode;
    // Block +0x14b60's arming (DodgeWallButtonArm): the dodge button pressed this frame (0x1056720(0x5f911068, 1.0,
    // 0, 1) or 0x11382a0), HeroDodgeManager's hint 0x1087220 and HeroDodgeConfig DodgeToWallData MaxRange.
    bool dodgePressed;
    Vec3 dodgeHint;
    float dodgeWallRange;
};

// Hero states as the re-zip manager sees them (HTM 0x11396f0 -> 0x1162000 on every state change).
enum class ZipState {
    Jump, Fall, SwingJump, Swing, WebZip, Sling, Ground, Glide, AirDive, PointLaunch, LedgeCrest, WallRun, WallRunJump,
    WallCrawlEnter, WallCrawlIdle, WallCrawlMove, WallCrawlToJump, WallCrawlToFall, WallCrawlToStand, WallCrawlToWallRun,
    WallRunToWallCrawl, WallCrawlCorner, JumpOverLedge, TopCrest, SprintMount, PerchEnter, BeamIdle, BeamIdleChargeJump,
    BeamMove, ScaledLedge, ScaledLedgeJump, LedgeVault, Slingshot, VaultDismount,
    SprintMountToVault, WallGrasp, Idle, Run, JumpLandIdle, IdleChargeJump, RollLand, TraversalDodge, WallCrawlPerch,
    AimModeIdle, MeleeLand, MeleeLandIdle, DodgeToWall, AirDodge, JumpDodge, JumpDodgeLand, Roll, HitReact, ReactRecover,
    AirHitReact, WallFlop
};

// HTM vf129 0x111d9d0's HTM fields (the rest come from ZipFrame).
struct CrestFrame {
    bool arg;          // skips the ledge crest (swing CheckTransitions order 3: early release)
    uint8_t tm7ff;     // HTM +0x7ff
    uint32_t tm7c4;    // HTM +0x7c4
    double tmA90;      // HTM +0xa90: swing exit time + 0.25
    double gameTime;   // .data 0xc10e6e0
    float velX, velZ;  // HTM +0x7a8 / +0x7b0 hero velocity
};

// The host side of vf129 and of the AutoLaunchSling CheckTransitions 0x1380170.
class CrestHost {
public:
    virtual ~CrestHost() = default;
    // 0x1056430(input, kSwing 0xcd07a28, 0.2, -1.0, 0, 0).
    virtual bool SwingHeld() = 0;
    // 0x1148210: the perch record the targeting holds (0x130 bytes, msm2/launch_tm.h PerchRecord), or null. The GTA
    // host returns HostZip::perchTarget(); the replay test the recorded record.
    virtual const uint8_t* PerchTarget() = 0;
    // 0x1393920 on the record's handle: when it resolves to a zip point object (type +0x5f == 4), its matrix and
    // the local point 0x310f440(obj+0x80, t); false otherwise.
    virtual bool PerchZipPoint(const uint32_t handle[2], float t, Mat4& m, Vec3& local) = 0;
    // HeroStateLedgeCrest request (vf129, or the sling's CheckTransitions after the zip).
    virtual bool LedgeCrest(const uint8_t (&td)[0x54]) = 0;
    // HTM +0x400 TransitionPointLaunch(0x601, 0).
    virtual bool PointLaunch() = 0;
    // 0x34d2d20 + 0x34d2ea0: the handle of the entity behind a perch record handle (sling ledge crest td +0x24).
    virtual uint64_t EntityHandle(uint64_t h) = 0;
};

// The hero's HeroInputWorldLockToAngle (msm2/zip_stick_lock.h), one for all states (HostZip::stickLock): set by the
// zip's exit and renewed by the swing's input, read through 0x145e9d0 by the swing, the air motion and the attach
// input. Frame order (dev/zip_back): the hero state (its reads and sets), update(), the attach input's read.
class HostStickLock {
public:
    // 0x145f1f0; mag / angle: StickWorldDirection with msm2::zip::kStickLockArgs. remove (the swing's renewal)
    // schedules the removal 0x29ba570 through 0x29b9ef0: it runs at the first state change after this frame's
    // update (dev/zip_back2: the swing's exit to SwingJump; the swing's renewal in its own OnEnter survives).
    void set(const Vec3& dir, float weight, float mag, float angle, bool remove);
    // 0x145e9d0.
    bool read(Vec3& dir) const { return lock_ && msm2::zip::StickLockRead(*lock_, dir); }
    // Batch update 0x145c210 with the frame dt; mag / angle: 0x348a6b0 on kMoveX / kMoveY.
    void update(float dt, float mag, float angle);
    // Every hero state change (HostZip::stateChanged).
    void stateChanged();
    const msm2::zip::StickLock* lock() const { return lock_ ? &*lock_ : nullptr; }

private:
    enum class Removal { None, Scheduled, Due };
    std::optional<msm2::zip::StickLock> lock_;
    Removal removal_ = Removal::None;
};

// The host side the zip calls back into: the hero's input (HeroButtonCache queries) and the exit jump.
class ZipHost : public msm2::zip::ZipInput {
public:
    virtual ~ZipHost() = default;
    // HTM vf224 0x112ede0 TransitionSwim(arg, forced, data) (msm2/state_swim.h): its requests (HeroStateSwim,
    // HeroStateWaterSkidLocal) hand the ped to GTA (WaterEntry).
    virtual bool swim(uint32_t arg, bool forced, const uint8_t* data) = 0;
    // 0x1056b90(input, action): TM_TransitionWebZip consumes the jump press (0xd69724b0) when the zip starts.
    virtual void Consume(uint32_t action) = 0;
    // The zip's exit jump: HTM +0x3c0 TransitionSwingJump(vel, td, 0x12, flags); true when the jump state starts.
    virtual bool SwingJump(const Vec3& vel, const msm2::state::SwingJumpData& td, uint32_t flags) = 0;
    // StickWorldDirection 0x144e060 with msm2::zip::kStickLockArgs: the stick lock's magnitude and angle for the
    // exit after a re-aim of more than 135 degrees (+0x310, 0x145f1f0(actor, &dir, 1.0, 0)).
    virtual void StickLockPolar(float* mag, float* angle) = 0;
};

// The zip's HeroCameraManager calls (vf19 entry effects, vf21 exit) on the host camera: camera_world.h ZipCamera.
class ZipCameraHost {
public:
    virtual ~ZipCameraHost() = default;
    virtual void entry() = 0;   // vf19 0xf7df50: ZipCamera::entry
    virtual bool active() = 0;  // 0x105e270(cm, 0)
    virtual void zipMode() = 0;  // cm+0x80 = 3, +0x84 = 2, 0x1061090(cm, 0, actor position, 0)
    virtual void stateChange() = 0;  // HeroCameraManager vf34 before the zip OnEnter (HostCamera::targetStateChange)
    // vf19's re-aim: ZipCamera::reaim (toEntity: +0x2fc / +0x2fd).
    virtual msm2::zip::EffectsWorld::Reaim reaim(const Vec3& dir, bool toEntity, bool f305) = 0;
    virtual uint32_t followMode() = 0;  // cm +0x788
    virtual void exit(bool tweak) = 0;  // vf21: ZipCamera::exit
    // vf21's cm vf+0xc0 0x1059ff0(&local, asset, "Web Zip Exit", stopPrev 0, flag 1): HostShakes::spawn.
    virtual void shake(uint64_t asset) = 0;
};

// MSM2's registered zip points: 0x146c570 returns the closest point of the list at .data 0xb262fa0 within `deg`
// of `dir` and `len` of `origin`; the fan then sweeps 0.5 m towards it. The GTA world has none until a
// generator places them.
class ZipPoints {
public:
    virtual ~ZipPoints() = default;
    virtual bool cone(const Vec3& origin, const Vec3& dir, float len, float deg, Vec3& out) = 0;
};

// The perch candidates' world over the LS LedgePaths (entity handle = path index + 1) and their LedgePath
// components (by handle - 1, HostPerch's). Entities carry index 0 and serial = handle, so a record's Id
// (0x114f6c0: index << 20 | serial) is the path handle. The hero never stands on a LedgePath.
class ZipLedgeWorld final : public msm2::zip::NearLedgeWorld {
public:
    ZipLedgeWorld(tslp::LedgeWorld& paths, const msm2::launch::LedgePathComponent* comps);
    const msm2::zip::PerchEntity* Standing() override;
    const msm2::zip::PerchEntity* Entity(uint64_t h, const msm2::launch::LedgePathComponent** comp) override;
    const msm2::ledge::CurveXform* resolve(uint64_t h, Vec3* joint) override;
    uint64_t PathHandle(const msm2::ledge::CurveXform& x) override;
    const msm2::ledge::CurveXform* Path(uint64_t h, const msm2::launch::LedgePathComponent** comp) override;
    uint64_t Handle(const msm2::zip::PerchEntity& e) override;

private:
    tslp::LedgeWorld& paths_;
    const msm2::launch::LedgePathComponent* comps_;
    std::vector<msm2::zip::PerchEntity> ents_;
};

// What the perch gather 0x1142750 reads: LedgePathHunter list 2 (0xfa1840([cache+0x270], 2)) after this frame's
// hunter update and the entities behind its handles. MSM2 updates the hunter before the targeting (hunter
// 0xfa24f0, context 0x11414b0, issue 0x11512e0 on all 3,528 frames of testset/high_swings).
struct ZipLedges {
    const msm2::ledge::Entry* list;
    uint32_t count;
    msm2::zip::NearLedgeWorld* world;
    const msm2::ledge::Entry* nearList;  // list 5, the near-ledge gather 0x11429c0
    uint32_t nearCount;
};

// Air driver vf36 0x12eab40's TM_TransitionWebZip flags.
inline uint32_t AirZipFlags(uint32_t jumpType, bool tmAe0) {
    return (jumpType == 0x11 ? 0x10u : 0u) | (tmAe0 ? 0x8000u : 0u);
}

class HostZip {
public:
    // rng: the engine RNG state (.data 0xc149df8, xorshift128 0x307ec20) the zip draws from; MSM2 shares it with
    // every system that draws a random number, so the host passes the state its other ports draw from.
    // trk: the hero's HeroTraversalTracker ([cache+0x250]), shared with the host's other states; momentum:
    // HeroSwingConfig +0xc00..+0xcc3. anim: the processor OnEnter requests its class on SwingAnim::heroGraph().
    HostZip(const std::string& tuningPath, uint32_t (&rng)[4], msm2::tracker::Tracker& trk,
            msm2::tracker::TrackerHost& trackerHost, const msm2::tracker::MomentumConfig& momentum,
            ZipCameraHost& camera, SwingAnim& anim);
    ~HostZip();
    // Mode entry: fresh targeting and re-zip manager (ctor 0x1161d80). The driver and processor start from the
    // snapshot images; MSM2 constructs both on every zip entry, so only the fields neither the constructors nor
    // OnEnter write keep image values (old memory in MSM2, never read).
    void reset();
    // Start of every frame: HeroWebZipManager update 0x1161e50 (time scale 1).
    void frameStart(float dt);
    // The dodge-to-wall probes of targeting block +0x14d10 (msm2/dodge_to_wall.h), run by target(): armed while
    // +0x1503e is set (dodgeWallArm: the swing kick's vf21 0x12565b0 with its config; its OnExit 0x1256430 clears it).
    void dodgeWallArm(const msm2::state::DodgeWallConfig& c);
    void dodgeWallClear();
    // 0x1148660: this frame's best passed candidate, null without one.
    const msm2::state::DodgeWallBlock* dodgeWallTarget(World& w);
    // 0x1148620: the same for block +0x14b60, the dodge button's (TM +0xd8 0x1105280).
    const msm2::state::DodgeWallBlock* dodgeButtonTarget(World& w);
    // Every hero state change the host makes (also the stick lock's).
    void stateChanged(ZipState s);
    // The last stateChanged state IsA HeroStateJump 0xb245e90.
    bool stateIsJump() const;
    uint32_t stateClass() const;  // the ClassInfo of the hero state stateChanged last named
    // 0x1162150 from outside the zip (slingshot launch 0x1311f20: lockout(1, false)).
    void lockout(float t, bool inc);
    // The hero's stick lock: the host's swing and air states read it, the swing renews it, the host updates it after
    // the hero state every frame. Fresh at reset().
    HostStickLock& stickLock();
    // End of every frame: targeting update (fallback, context, candidate clear 0x114d500) and issue 0x11512e0 (perch
    // gather 0x1142750 over ledges, their sweeps 0x1149db0, the fan).
    void target(const ZipFrame& f, World& w, ZipPoints& points, const ZipLedges& ledges);
    // 0x1148210: the type-2 perch record whose sweeps from the last target() came back clear, or null. Collects the
    // sweeps once per issue (the next call returns the same record); the GTA host's CrestHost::PerchTarget.
    const msm2::launch::PerchRecord* perchTarget();
    // 0x11486e0: the type-3 near-ledge record whose sweeps from the last target() came back clear, or null; HTM
    // vf218 TransitionPerch's target.
    const msm2::launch::PerchRecord* nearPerchTarget();
    // 0x114f520: the perch gather skips entity id for `time` seconds (0x1204a40, leaving a beam: the perched
    // entity, 1.25).
    void skipTarget(uint32_t id, float time);
    // TM_TransitionWebZip 0x111b670 (HTM vf +0x3e0, flags edx, type r8d). true: HeroStateWebZip was requested;
    // run the old state's OnExit, then enterRequested(), stateChanged(WebZip) and motion(). The caller runs the
    // transitions 0x111b670 tries before the zip (HTM vf +0x450, +0x458, +0x3d8, +0x430, +0x440, +0x3f8,
    // +0x400, +0x418, +0x428, +0x410, +0x3e8) and calls request() when they decline.
    // Past the input and re-zip gates the call runs the fallback target (RNG), so a host state makes
    // the call wherever its MSM2 state does (flags, type):
    //   air driver vf36 0x12eab40: AirZipFlags(jump type JumpLocal +0x354, HTM +0xae0 != 0), the jump type
    //   HeroStateSwingLocal CheckTransitions 0x1330070: (0, 0) while time in state < 0.15, after HTM +0x448
    //     and +0x3d8 decline
    //   ground states (Idle 0x1363bf0: (2, 0); Run 0x1304320, Strafe 0x1320370, JumpLand 0x12e61d0, ...)
    bool request(uint32_t flags, uint32_t type, const ZipFrame& f, ZipHost& host, World& w);
    // Driver/processor OnEnter for the granted web zip or crest sling, after the old state has left.
    void enterRequested(const ZipFrame& f);
    bool requested() const;
    bool requestedSling() const;
    uint32_t requestedKind() const;  // the requested td's zip kind +0x93 (4: TransitionWebZip flags bit 15)
    // 0x111b670's ZipTarget (0x111b85e) for the transitions it tries before the web zip, and the world they read
    // through it (target entry 0x1148ac0 with the fallback target, zip points, attach handles): TransitionSlingshot
    // +0x3e8.
    void zipTarget(uint32_t flags, const ZipFrame& f, uint8_t (&zt)[0x64]) const;
    msm2::zip::ZipTDWorld& tdWorld(const ZipFrame& f, World& w);
    // HeroSlingshotConfig 0x107dc30 of the tuning snapshot.
    const msm2::abilities::SlingshotConfig& slingshotConfig() const;
    // HTM vf129 0x111d9d0 (HTM +0x408): ledge crest or point launch through `ch`, or the AutoLaunchSling zip
    // (enterRequested after the old OnExit; then stateChanged(Sling) and motion()). Called by the swing CheckTransitions 0x1330070 (order
    // 3 with arg = early release, 19a with arg 0). Without a perch record: None.
    enum class Crest { None, LedgeCrest, PointLaunch, Sling };
    Crest crest(const CrestFrame& c, const ZipFrame& f, CrestHost& ch, World& w);
    // AutoLaunchSling entry for a granted request (td 0xb4, zip_crest.h): driver OnEnter 0x1380140 + 0x1394260,
    // effects, processor OnEnter, vf22 0x137ff10 (T 0.2), vf23.
    void enterSling(const uint8_t (&td)[0xb4], const ZipFrame& f, CrestHost& ch);
    // Zip frame, before check: the batch callbacks 0x1395ad0 (driver) and 0x1392610 (processor) move the zip
    // with the mover's platform.
    void platformMoved(msm2::zip::ZipPlatform& w);
    // Zip frame: CheckTransitions 0x1394750 (AutoLaunchSling: 0x1380170). true: the zip ended (through
    // host.SwingJump, or the sling's ledge crest through CrestHost::LedgeCrest).
    bool check(const ZipFrame& f, ZipHost& host);
    // TransitionHitReact (HTM vf263, before CheckTransitions) took a hit reaction: the state's OnExits.
    void leave(const ZipFrame& f, ZipHost& host);
    // Zip frame (also the entry frame): probes 0x1396a30, then the motion vf25: the hero's world displacement.
    Vec3 motion(const ZipFrame& f, World& w);
    // Batch A's mover up this frame (BatchUp), set before the move.
    Vec3 moverUp(const ZipFrame& f) const;
    // 0x139259f / 0x1393fb5: after mover facing, before its queued translation and lines vf27.
    void updateAim(float dt, const Mat4& actor);
    const msm2::webline::AimState& aimState() const;
    // Zip frame, after the move: batch A's last call vf27 0x1392010, the web lines (ZipLines) at game time now.
    void lines(double now, msm2::webline::StateLineCalls& c);
    // OnExit 0x1391040's web part, after check() ended the zip: nextAnim is the next state's clip (the jump's
    // SwingJumpRequest anim), 0 for a state without one of the two clip types (the ledge crest).
    void exitLines(uint32_t nextAnim, msm2::webline::StateLineCalls& c);

    const msm2::zip::TargetingCtx& targeting() const;
    const msm2::zip::TargetingFlags& targetingFlags() const;  // targeting +0x15020
    const msm2::zip::WebZipDrv& driver() const;
    const msm2::zip::WebZipProc& processor() const;
    // The hero mover's facing spring (MoverStandard +0x5c8) the running zip's OnEnter set (vf21 FacingRates).
    Vec3 facingRates() const;
    // The current target entry (targeting +0x14a30) when valid, else null.
    const msm2::zip::ZipEntry* entry() const;
    // 0x1161fd0: the re-zip count (manager +0x50 + +0x4c + +0x48), read by the air states' motion.
    uint32_t speedStacks() const;
    // The same live manager consumed by native traversal-DodgeOnEnter's 0x11620e0 boundary.
    msm2::zip::WebZipManager& manager();
    // SwingAnim::heroGraph() of the constructor's anim.
    msm2::animgraph::Graph& heroGraph();

private:
    struct Impl;
    std::unique_ptr<Impl> m_;
};

// The host side of HeroStateLedgeCrest: Ledge() resolves the perch record handle the td names (td +0x24, t +0x2c,
// flag +0x30) to the ledge point and direction 0xfa5300 returns; the clip calls go to the hero graph; RequestJump()
// starts the air states' HeroStateJump (type 0x2c).
class LedgeCrestHost : public msm2::zip::LedgeCrestWorld, public msm2::zip::LedgeCrestCheckWorld {};

// The CrestHost and LedgeCrestHost answers that come from the targeting and the LS LedgePaths; the host's state
// machine adds the hero side (SwingHeld, LedgeCrest, PointLaunch, RequestJump). An LS path handle is its own
// entity handle. The clip calls run on HostZip::heroGraph().
class ZipCrestLedges : public CrestHost, public LedgeCrestHost {
public:
    ZipCrestLedges(HostZip& zip, ZipLedgeWorld& ledges);
    const uint8_t* PerchTarget() override;
    // 0x1393920: the path transform (type 4) and its curve point 0x310f440 at t.
    bool PerchZipPoint(const uint32_t handle[2], float t, Mat4& m, Vec3& local) override;
    uint64_t EntityHandle(uint64_t h) override;
    // LedgeRef_Build 0xfa5300(&out, handle, t, flag, 0): point +0x04 and side +0x10.
    msm2::zip::LedgeRef Ledge(const uint32_t handle[2], float t, bool flag) override;
    // 0x28ce180 + 0x28b6720: a fresh instance of the class (Graph::Probe, which lives until the next Advance).
    bool Clip(uint32_t anim) override;
    // 0x3257000 = 0x28d7820 over the probe: the first event of the payload type, its time; -1 without one.
    float ClipRange(uint32_t hash) override;
    float ClipDuration() override;
    void Request(uint32_t anim) override;
    void ClipRate(float rate) override;

private:
    HostZip& zip_;
    ZipLedgeWorld& ledges_;
    const msm2::animgraph::Instance* probe_ = nullptr;  // the last Clip()
};

// HeroStateLedgeCrest. Frame order (state machine, then batch): check(), and motion() while it returns false.
class HostLedgeCrest {
public:
    // Processor OnEnter 0x12161a0 and driver OnEnter 0x1217830 for the td CrestHost::LedgeCrest granted.
    void enter(const uint8_t (&td)[0x54], const Mat4& hero, LedgeCrestHost& h);
    // CheckTransitions 0x12178f0: true when the Jump started (then exit()).
    bool check(const Vec3& heroPos, LedgeCrestHost& h);
    // Batch motion 0x12171e0: the hero's displacement for MoverStandard_Move, with facing().
    // mover74: MoverStandard +0x74; radius: +0x78 (0.4 standing).
    Vec3 motion(float dt, const Mat4& hero, float mover74, float radius, LedgeCrestHost& h);
    // The batch's web line part after the motion (0x1216670) and the clip event callback 0x1216fc0.
    void lines(LedgeCrestHost& h, msm2::webline::StateLineCalls& c);
    void lineEvent(uint32_t type, uint8_t hands);
    const Vec3& facing() const { return p_.dir; }
    // Processor OnExit 0x1216580's lines (toJump: the next state is a HeroStateJump) and driver OnExit 0x1217a50:
    // HTT_SetReleaseBlend(0.7 * blend, blend).
    void exit(bool toJump, msm2::tracker::Tracker& trk, msm2::tracker::TrackerHost& th,
              msm2::webline::StateLineCalls& c);
    const msm2::zip::LedgeCrestProc& processor() const { return p_; }
    const msm2::zip::LedgeCrestDrv& driver() const { return d_; }

private:
    msm2::zip::LedgeCrestProc p_{};
    msm2::zip::LedgeCrestDrv d_{};
};

}  // namespace msm2host
