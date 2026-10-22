// The CameraWorld of the GTA host: HostCamera's engine reads answered from the hero values the host's ported states
// hold (CameraHero, each frame), a snapshot of MSM2's camera data (CameraTuning, written by tests/camhost
// camera_tuning from recordings) and the host's sphere sweeps and rays. Only the traversal the host runs is answered:
// aiming and camera volumes have no answers and throw where the port would read them.
// tests/camhost camera_host checks every answer against the recorded game.
#pragma once
#include <cstdint>
#include <stdexcept>
#include <string>

#include "coll_answer.h"
#include "camera.h"
#include "msm2/mover.h"
#include "msm2/swing_layout.h"
#include "traversal.h"

namespace msm2host {

// What the camera reads of the hero each frame, as MSM2 holds it (MSM2 space).
struct CameraHero {
    double time = 0;     // game time 0x14c10e6e0
    double dt = 0;       // frame time 0x14c10e6e8
    float stateDt = 0;   // State_Dt 0x29ba820 of the camera actor (CameraTargetBlender update)
    uint32_t frame = 0;     // frame counter 0x14c10e6f4
    uint32_t frameGap = 0;  // 0x14c10e708 - 0x14c10e6f4: 0 in the host (87 in testset/swing_jump_chain from frame 7473)
    float timeScale = 1;  // img+0x9f97430: MSM2's slow motion (ability starts); the GTA host runs at 1
    // The hero camera's CameraCollisionBase +0x74 (setter 0x105f890): HeroStateSprintMount clears it in vf11
    // 0x1318650 and sets it in vf13 0x1319690. Off, the line query makes no sweeps.
    bool collision = true;
    msm2::Mat4 actor{};  // hero actor transform after the hero update (SwingCam actor_mat, [[cm+0x10]])
    const msm2::mover::MoverStandard* mover = nullptr;  // the hero's mover [[cm+0x78]+0xf8]
    float lift = 0;  // [ours] stairs.h: the hero's height above the mover's, added to its smoothed target (mode 0 of the target source)
    // The hero rides a moving surface (0x35357e0 resolves its rider's surface): the camera's collision query then
    // also sweeps the surface alone (CameraCollision_Query, from the pivot: the hero's CameraTarget vf 0x98 offset
    // is zero). The host does not set it yet (no World filter).
    bool platform = false;
    msm2::Vec3 vel{};    // hero velocity: velocity object vf 0x80, camera object vf 0x68, CameraTarget vf 0x68
    uint32_t macro = 0;  // HeroMacroState +0x4c
    const uint8_t* tracker = nullptr;  // HeroTraversalTracker image (+0x104 / +0x110 / +0x11c, +0x3ec, +0x3f0, +0x770)
    bool landing = false;  // HeroStateBase procFlags bit 3 (0x119e2a0(.., 8)): the fall processor's +0xf8
    bool swingState = false;  // current state (0x36742d0) is HeroStateSwingLocal
    // 0x14b223c48 is a HeroStateSwing: the current state's class, copied once per frame by HeroTransitionManager vf12
    // 0x1102720 before the camera update. A camera enter run by a state change before that copy sees the state
    // the hero left. Read by the settings choice.
    bool settingsSwing = false;
    // Hero flags the camera's config choices read: [[cm+0x78]+0x120]+0x68 nonzero (settings choice: the comp asset);
    // [[cm+0x78]+0x128]+0x68 nonzero and the hero actor's component 0xae8e5a0 with +0x48 set (stick choice: the f128
    // configs). Set in testset/point_launch frame 5225.
    bool settingsComp = false, stickF128 = false, stickComp = false;
    bool jumpState = false;   // state 0x3674340 derives from HeroStateJump (jump, fall, swing jump, zip jump)
    bool fallDive = false;    // current state is HeroStateFallLocal with +0x3a8 set
    const msm2::SwingDriver* swing = nullptr;  // the HeroStateSwingLocal component while the hero has it
    bool glideState = false;  // current state is HeroStateWingsuitGlideLocal
    // The HeroStateWingsuitGlideLocal component (0xb2600d0, 0x838 bytes) while the hero has it: SwingCam reads +0x530
    // velocity, +0x560 turn, +0x770 state, +0x774 and, in the glide state, +0x5e8 and the updraft 0x1442db0.
    const uint8_t* glide = nullptr;
    // State 0x3674340 is HeroStateWallRunIdle / a corner state (WallRunCornerHook or ClassInfo 0xb24c040).
    bool wallRunIdle = false, corner = false;
    // The hero's WallContourProbe (ClassInfo 0xb1f48c0, SwingCam's m.h_aim) as SwingCam's wall-run aim 0xf77ad0 reads
    // it: present, its +0x88, and msm2::wallprobe::wall_top 0xf50bd0 (hero config WallProbeWorld::heroConfig).
    bool probe = false;
    bool probe88 = false;
    float wallTop = 0;
    // Norm(movement component +0x60c), the mover's reference up that pivot mode 0 turns toward: world up in the
    // upright states (the wall run included), the surface's up in the wall crawl.
    msm2::Vec3 pivotUp{0, 1, 0};
    // MoveProcessorGroundWallCrawl +0x600, the crawl surface normal (camera mode 2's B); it keeps the last crawl's
    // value after the crawl ends, as the camera can stay in mode 2 for a few frames.
    msm2::Vec3 crawlNormal{0, 1, 0};
    // Hero movement component (type 0xc22b320) +0x2d4 (frame displacement), +0x3c4, +0x304: read by the pivot blend
    // (pivot mode 1 following the hero).
    msm2::Vec3 move[3]{};
    float stickX = 0, stickY = 0;              // camera stick: CameraStickInput act_x / act_y
    // The perch state as camera modes 6 / 7 read it (Mode6Hero): a HeroStateBeamBase processor (PerchEnter, BeamIdle,
    // BeamIdleChargeJump, BeamMove), whether it IsA HeroStateBeamIdle with +0x1a8 bit 3, HeroStateBeamMoveLocal and
    // its +0x2ad bit 0x20. LS LedgePaths have no BendableLine; HeroStateBeamEnter is not hosted.
    bool beam = false, beamIdle = false, beamCharge = false, beamMove = false, beamMoveAlong = false;
    // Camera mode 0xb's target (the web strike, FollowController module +0xbf8 +0x30): it resolves, its position.
    bool strikeTarget = false;
    msm2::Vec3 strikeTargetPos{};
};

// MSM2 camera data the host camera starts from and reads (tests/camhost/camera_tuning.cpp). Game addresses are the
// recorded ones: configs live at the same addresses in every session; default_cfg is image-relative (rva).
struct CameraTuning {
    static constexpr uint32_t kMagic = 0x35544354;  // "TCT5"
    static constexpr int kAssets = 8, kSticks = 7, kConfigs = 8, kBlends = 32, kCurves = 16, kCurvePoints = 16;
    static constexpr uint64_t kDefaultConfig = 1;  // config_addr of the static default config (image + default_rva)
    uint32_t magic;
    uint32_t pad0;
    // Starting state: the first recorded pre-states.
    cam::FollowController ctrl;
    cam::FollowCameraMover mv;
    msm2::Mat4 matrix;
    float lens;
    uint32_t pad1;
    cam::CameraCollision coll;
    cam::CameraTargetBlender blender;
    // Camera settings assets by CameraSettingsSet role (ground, ground_alt, ground_flag, swing, airborne, wingsuit,
    // mode2, comp); address 0 = none, asset_has 0 = no recorded image. asset_start: the role of the asset in force at
    // the start (cm+0x398).
    uint64_t asset_addr[kAssets];
    cam::FollowCameraUserConfig assets[kAssets];
    uint8_t asset_has[kAssets];
    uint8_t stick_has[kSticks];
    uint8_t pad6;
    int32_t asset_start;
    // Stick configs by MoverConfigSet role (base, f1303, f128, f128_comp, f128_flag, swing, alt); stick_start: the
    // mover's +0x50 at the start.
    int32_t stick_start;
    uint64_t stick_addr[kSticks];
    cam::CameraStickConfig sticks[kSticks];
    uint64_t curve_str[3];  // curve ref string storage after a stick config refresh (engine allocations)
    // CameraCurve assets by id (asset ref +0xc).
    uint32_t n_curves;
    uint32_t pad2;
    uint64_t curve_id[kCurves];
    uint32_t curve_n[kCurves];
    cam::CameraCurvePoint curve_pts[kCurves][kCurvePoints];
    cam::HeroSwingCameraConfig swing_cfg;
    // Mode selection: [HeroConfigManager+0x48] qwords from +0xb00, the static default config, the blend table.
    uint64_t holder[0x60];
    uint64_t default_rva;
    float blend_gain, blend_damp, blend_speed;
    uint32_t n_blends;
    cam::ModeBlend blends[kBlends];
    // Mode configs by address (the fields CamBlock_Copy reads; kDefaultConfig for the static default config).
    uint32_t n_configs;
    uint32_t pad3;
    uint64_t config_addr[kConfigs];
    cam::CamBlockConfig configs[kConfigs];
    // Mode 1 module: its config (holder +0xb20, outdoor) and component handle.
    cam::CamBlockConfig m1_cfg;
    // Mode 2 module: its configs 0x107d1f0 / 0x107d1e0 of the wall crawl component (module +0x14).
    cam::CamBlockConfig m2_cfg[2];
    // Mode 7's block config 0x107daa0(comp)+0x4a8 ([HeroConfigManager+0x48]+0x900, outside the holder); mode 6's
    // (0x107d0c0) is the holder's +0xc80 config.
    cam::CamBlockConfig m7_cfg;
    // The slingshot's aim-context camera asset (HeroSlingshotConfig +0x1d4, camera_slingshotplant_aimcontext) as
    // its block read 0xf7dd50 finds it.
    cam::CamBlockConfig sling_cfg;
    uint32_t m1_h;
    uint32_t anim;  // 0x28cc260 of the h_db8[0] component (not 0x248b72be: no mode 0x11 / 0x12)
    msm2::Vec3 air_cfg[3];  // SwingCam air camera config vectors (0x107d200 of m.h_cfg +0x40 / +0x70 / +0xa0)
    // SwingCam StateValue clocks: game clock 0x14c10e6f8 - 0x14c10e6e0, and the actor clock fields of a bound value.
    double clock_6f8;
    cam::ActorClock actor;
    // Stick snap global img+0xbb50cf9.
    uint8_t stick_snap;
    uint8_t pad4[7];
    // The Follower component a settings apply creates (0x9884b0), as its first update finds it.
    cam::FollowModFollower follower;
    // Collision line query fields and the camera object pointer the modifier context copies.
    cam::CollisionLineCfg line;
    uint32_t pad5;
    uint64_t camobj;
    // The camera actor's effect components as their first recorded apply finds them.
    cam::CameraRollEffect roll_fx;
    cam::CameraPitchEffect pitch_fx;
    // The camera target: cm+0x80, cm+0x2f0 and the target component's matrix cm+0x1c0.
    cam::HeroCameraTarget target;
    cam::HeroCameraTargetYaw target_yaw;
    msm2::Mat4 target_mat;
};

// The camera's queries of the world: the collision line's sphere sweeps and the rays of camera mode 2's up-check
// (Hero::AimContextWallCrawl::IssueUpCheck 0xf7a420), the nearest hit's position.
class CameraQueries : public cam::CollisionSweeps {
public:
    virtual bool ray(const msm2::Vec3& from, const msm2::Vec3& to, msm2::Vec3& hit) = 0;
};

// The camera's queries over the host world, as solid geometry (the host's shape tests report no soft geometry). A
// sweep's hits are the sphere's first contact with the map (0x2c00950 reports points on the obstacles, up to the
// radius off the line) and World::sweep's hit (its map part is a ray; it has the vehicles).
// [ours] The camera's queries meet the stair slopes as the mover's do (StairsScope): MSM2's maps have a ramp where GTA has
// treads, and against the treads the collision shortened the boom by a step's edge at a time going down (a jump of 0.33 m
// in one frame, 14 to 22 per run: st17 / st18 of docs/log/claude-stairs.md, docs/log/claude-phase1.md (50)).
class WorldSweeps final : public CameraQueries {
public:
    World* world = nullptr;
    bool sweep(const msm2::Vec3& from, const msm2::Vec3& to, float radius, cam::SweepSet set,
               std::vector<cam::CollisionHit>& hits) override {
        if (set != cam::SweepSet::All) throw std::runtime_error("camera sweeps: the host World has no platform filter");
        const StairsScope onSlope(*world);
        hits.clear();
        coll::Hit h;
        if (coll::sweep(*world, from, to, radius, coll::presetMask(11), h)) hits.push_back({h.pos, h.flags});
        return !hits.empty();
    }
    bool ray(const msm2::Vec3& from, const msm2::Vec3& to, msm2::Vec3& hit) override {
        const StairsScope onSlope(*world);
        coll::Hit h;
        if (!coll::ray(*world, from, to, coll::presetMask(3), h)) return false;
        hit = h.pos;
        return true;
    }
};

CameraTuning loadCameraTuning(const std::string& path);
void saveCameraTuning(const CameraTuning& t, const std::string& path);

// The HeroCameraManager calls of HeroStateWebZipLocal (vf19 entry effects 0x1394c10, vf21 exit 0x1395370) on the
// host camera. 0x105f970 (+0x304), the zip camera mode 0x1061090, the entity TargetFacing 0x1060330 (+0x309) and
// the exit's camera-system shake (cm vf 0xc0) are not part of the host camera.
class ZipCamera {
public:
    ZipCamera(HostCamera& cam, const CameraTuning& t) : cam_(cam), t_(t) {}
    // vf19 first call: 0xf7df50(FollowController, cm+0x788 mode, 1).
    void entry() { cam_.forceMode(cam_.controller().mode, 1); }
    struct Reaim {
        bool f310;        // driver +0x310
        bool called;      // 0x105fce0 was called: +0x28c = handle
        uint32_t handle;  // override slot 0's handle of the TargetSettle, 0 when the gate refused
    };
    // vf19 after its +0x309, 0x105e270 (true: the host camera is the active one) and +0x30d gates: the re-aim
    // (WebZip_CameraReaim; the ground asset's DefaultPitch, the camera matrix as vf16 reads it, SwingCam) into slot 0
    // (0x105fce0), then, when the slot took it, SwingCam 0xf745e0 and 0x105f7f0 at `time`. Throws for +0x2fc / +0x2fd
    // (the direction to the entity target).
    Reaim reaim(const msm2::Vec3& dir, bool toEntity, bool f305, double time);
    // vf21 0x1395370: target mode 1 (release 2), 0xf7bfc0(FollowController, 1); with tweak (vf21's actor / driver / mode 8 test), SwingCam 0xf745f0
    // {1.6, 1.33, -1, -20, 1.5, -8, -25, 8}.
    void exit(bool tweak);

private:
    HostCamera& cam_;
    const CameraTuning& t_;
};

class GtaCameraWorld final : public CameraWorld, private cam::CameraConfigs {
public:
    // image: the game image base default_cfg is relative to (the recording's in tests; any fixed value on the host).
    GtaCameraWorld(const CameraTuning& t, uint64_t image, CameraQueries& world,
                   WorldCollisionQuery::Observer observer = nullptr);
    const cam::CamBlockConfig& config(uint64_t addr) const override;

    // The hero values of this frame and the camera they drive; before the frame's first camera call.
    void frame(const CameraHero& h, HostCamera& cam) {
        h_ = h;
        cam_ = &cam;
    }
    // The hero values a camera target call reads during the hero update.
    void heroNow(HostCamera& cam, const msm2::Mat4& actor, const msm2::mover::MoverStandard* mover, uint32_t macro) {
        cam_ = &cam;
        h_.actor = actor;
        h_.mover = mover;
        h_.macro = macro;
    }
    // The tuning's starting state as a host camera, with the Follower the start asset's apply created.
    static HostCamera start(const CameraTuning& t);
    // The settings apply 0x9884b0 creates it with the constructor 0x9aa400, which zeroes the input time +0x4f8 and
    // block time +0x4fc; the tuning's copy holds the recording's mover reset 0x999f60 time there.
    static cam::FollowModFollower constructedFollower(const CameraTuning& t) {
        cam::FollowModFollower f = t.follower;
        f.input_time = f.block_until = 0.0f;
        return f;
    }
    // The hand-over from GTA's camera `gta` at a ground-to-air entry (GOAL "Mode switch"): start() with the mover
    // turned to `gta`, the target points and blender at rest on the hero `actor`, and the controller's blend on a
    // block that puts the camera at `gta` (its offset from the pivot in `gta`'s frame as all three offsets). Mode 0,
    // so the first update's mode selection runs the mode change 0xf7da10 and MSM2's blend carries the camera from
    // GTA's pose to the mode's block; no snap. The lens is MSM2's, never GTA's FOV (user decision 2026-10-05): the
    // block FOV of FollowController mode 1 (config HeroConfigManager holder +0xb20, m1_cfg; 65 deg), MSM2's camera
    // for a hero on foot or falling, set on the camera by Output 0xf7be60's Camera_SetFov.
    // The Follower's last input (+0x4f8, and its block time +0x4fc) is `input_time`.
    static HostCamera place(const CameraTuning& t, const msm2::Mat4& gta, const msm2::Mat4& actor, float input_time);
    // start() with the target points and blender at rest on the hero `actor` and the Follower's last input (+0x4f8,
    // and its block time +0x4fc) at `input_time`: the camera before its first controller update and activation.
    static HostCamera atHero(const CameraTuning& t, const msm2::Mat4& actor, float input_time);

    double time() override { return h_.time; }
    void controller(const cam::FollowController& c, bool snap, cam::FollowControllerGame& g) override;
    msm2::Mat4 pivotCamera() override { return cam_->target().mat; }
    void frameA(const cam::FollowCameraMover& mv, cam::MoverFrameAGame& g) override;
    void frameB(const cam::FollowCameraMover& mv, cam::MoverFrameBGame& g) override;
    void settings(cam::CameraSettingsSet& set, cam::CameraSettingsState& st) override;
    void moverConfig(cam::MoverConfigSet& set, cam::MoverConfigState& st) override;
    const cam::CameraStickConfig* stickOverride() override { return nullptr; }
    cam::FollowModFollower newFollower() override { return constructedFollower(t_); }
    void target(cam::CameraTargetGame& g) override { g.dt = h_.stateDt; }
    void targetInputs(cam::CameraTargetInputs& in) override;
    // The host has no MSM2 platforms: 0x3533c10 without one is the point itself.
    msm2::Vec3 riderPoint(const msm2::Vec3& p) override { return p; }
    msm2::Vec3 cameraSurfacePoint(const msm2::Vec3& p) override { return p; }
    void activation(const cam::FollowCameraMover&, cam::MoverPosGame& g) override { position(g, true); }

private:
    // Mode 2's up-check queries on the world's rays. A query is live and done in the frame after its issue.
    // STAND-IN for the collision pool's slot lifetime (0x2beead0 compares the handle's issue frame with its slot):
    // the test set reads a query 1 frame after its issue from the query (150 reads) and 633 frames after from a
    // new ray (swing_kick 6062); no read falls in between.
    struct UpChecks final : cam::Mode2Calls {
        CameraQueries* world;
        const CameraHero* hero;
        uint32_t handle = 0;
        uint32_t issueFrame = 0;
        bool pending = false;
        msm2::Vec3 a{}, b{};
        bool upHit(uint32_t probe, const msm2::Vec3& a, const msm2::Vec3& b, msm2::Vec3& hit) override;
        uint32_t upIssue(const msm2::Vec3& a, const msm2::Vec3& b) override;
    };

    void position(cam::MoverPosGame& g, bool collide);
    const cam::CameraCurve* curve(const uint8_t* ref) const;

    const CameraTuning& t_;
    UpChecks upChecks_;
    cam::ModeBlendTable blend_;
    const cam::CamBlockConfig* m6Cfg_;  // mode 6's block config: the holder's +0xc80 config
    cam::CameraCurve curves_[CameraTuning::kCurves];
    uint64_t defaultCfg_;
    WorldCollisionQuery query_;
    CameraHero h_{};
    HostCamera* cam_ = nullptr;
    cam::FollowModifier* mods_[1 + HostCamera::kOverrideSlots] = {};
};

}  // namespace msm2host
