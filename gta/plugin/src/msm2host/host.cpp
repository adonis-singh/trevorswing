#include "host.h"

#include <cstring>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <windows.h>

#include "coords.h"
#include "gta_camera.h"
#include "input.h"
#include "msm2/assets.h"
#include "mxcsr.h"
#include "natives.h"
#include "padscript.h"
#include "webropes.h"
#include "webshooter.h"

namespace msm2host {

namespace {

GVec g(const Vector3& v) { return {v.x, v.y, v.z}; }

Ped player() { return PLAYER::PLAYER_PED_ID(); }

void setRagdoll(Ped p, bool on) {
    PED::SET_PED_CAN_RAGDOLL(p, on);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, on);
    PED::SET_PED_RAGDOLL_ON_COLLISION(p, false);
}

// GTA's leg IK moves the drawn hips and legs after the host has posed him: on stairs it lifts or drops the whole body by
// a step in one frame (session ikab-20261022-154925: 3 and 21 pops of 40 .. 67 px in a jog up and a walk down with it,
// none with it off; SET_PED_CAN_LEG_IK alone changes nothing, ikcan-20261022-155138). While the host has him MSM2's
// pose is drawn as it is; 2 (LEG_IK_FULL) is given back with him.
void setGtaLegIk(Ped p, bool on) { PED::SET_PED_LEG_IK_MODE(p, on ? 2 : 0); }

// The rendered camera (GTA's, or the hand-back's ease out of the traversal camera) as an MSM2-space transform: rows
// X, Y (up), Z (forward), translation.
Mat4 renderedCamera() {
    return cameraFromGta(g(CAMERA::GET_FINAL_RENDERED_CAM_COORD()),
                         g(CAMERA::GET_FINAL_RENDERED_CAM_ROT(2)));
}

constexpr int kMelee[] = {140, 141, 142, 143, 257, 263, 264};

// GTA dresses the parachute pack as this component (Trevor: drawable 0 on foot, 3 while the parachute state is not
// -1) and REMOVE_WEAPON_FROM_PED does not take GADGET_PARACHUTE away; the host restores the on-foot variation
// (para5-20261001-181754: GTA does not set the pack again during that skydive).
constexpr int kPackComponent = 8;

// Traversal-only mode: height above the ground at which GTA ragdolls a long fall before impact (8 native falls of
// 20-400 m, sessions voice1/voice2: 6.4-8.4 m at 18-34 m/s, least-squares fit, residuals within 0.6 m).
float gtaImpactHeight(float fallSpeed) { return 4.86f + 0.093f * fallSpeed; }

// Traversal-only mode, GTA mode: while GTA's ped falls higher above the ground than GTA's own pre-impact ragdoll
// height its ragdoll is held off, so a trigger press always finds an animated fall pose to blend the swing from. This
// removes only GTA's early ragdoll of some 8-15 m drops (its fall task still screams); GTA's impact ragdoll and landing
// are untouched. The hold ends kHoldLead seconds of fall before that height: GTA decides once, and a hold released on
// the trigger frame itself cost the impact ragdoll (voice3 gta_drop_45m).
constexpr float kHoldLead = 0.1f;

// MSM2 mode's player (AGENTS.md "Phase 1"): Trevor's model player_two and the fists, WEAPON_UNARMED.
constexpr Hash kTrevor = 0x9B810FA2, kUnarmed = 0xA2719263;
// HUD_WEAPON_WHEEL (IS_HUD_COMPONENT_ACTIVE).
constexpr int kHudWeaponWheel = 19;
// INPUT_WEAPON_WHEEL_UD, _LR, _NEXT, _PREV (its stick and in-slot steps) and INPUT_SELECT_WEAPON 37 (LB, holds it open).
constexpr int kWheelInputs[] = {12, 13, 14, 15, 37};
constexpr Hash kScriptTaskAny = 0x55966344;  // joaat("SCRIPT_TASK_ANY")
// GTA's controls the pad intents hand to GTA: INPUT_PHONE 27 and INPUT_CELLPHONE_UP 172 (D-pad up), INPUT_ENTER 23 (Y),
// pressed on the player and frontend controls after the hand-back: released for its first frame (the pad's own press
// began while GTA's control was off, so GTA saw no press start: the button was already down when control came back,
// claude-ground modes3), then held for the rest of kReplayFrames.
constexpr int kInputPhone = 27, kInputCellphoneUp = 172, kInputEnter = 23;
constexpr int kReplayFrames = 6;
// Seconds after a hand-back for a pad intent in which MSM2 mode is not entered again: GTA's phone and enter-vehicle
// tasks start from the press the host passes on; when they do not, MSM2 mode comes back after it.
constexpr float kIntentHold = 0.5f;
// Seconds after a teleport before MSM2 mode is entered (Host::teleport).
constexpr float kTeleportSettle = 0.5f;
// Y is GTA's enter-vehicle within this distance (m) of a vehicle's model box (GET_MODEL_DIMENSIONS).
constexpr float kEnterReach = 3.0f;
// MSM2 mode starts from GTA's rendered camera (Seed::camera): only once it is this close (m) to the ped. After a
// teleport GTA's camera stays at the old place for a few seconds, and a traversal camera seeded there stayed 1 km
// away from Trevor (claude-ground boot, 287,117 for the ped at 195,-933).
constexpr float kCameraReach = 15.0f;

// Ticks the hand-back's held clip may take to start playing before that is an error.
constexpr int kHeldStartFrames = 5;

// RENDER_SCRIPT_CAMS ease from the traversal camera to GTA's at the hand-back.
constexpr int kHandBackEaseMs = 1000;
// Trevor's on-foot speeds (m/s) at move blend ratio 1 / 2 / 3 (docs/log/gta-re.md) and GTA's motion states
// MotionState_Walk / _Run / _Sprint.
constexpr float kGtaWalk = 1.85f, kGtaRun = 4.65f, kGtaSprint = 6.39f;
constexpr Hash kMotionWalk = 0xD827C3DB, kMotionRun = 0xFFF7E7A4, kMotionSprint = 0xBD8817DB;

// MSM2's web locators webStart, gunAttach, webAttach (data/msm2/skeleton/peter_spiderman.json, LF_ / RT_ on the
// wrist and the forearm's bind_5) at rest, in SKEL_L_Hand / SKEL_R_Hand's frame through anim/retarget.py's rest
// alignment of the wrist, times its leg scale 0.9507.
constexpr float kLocators[2][3][3] = {
    {{kShooterInHand[0][0], kShooterInHand[0][1], kShooterInHand[0][2]}, {0.1028f, 0.0f, 0.0271f}, {-0.0089f, 0.0071f, 0.0300f}},
    {{kShooterInHand[1][0], kShooterInHand[1][1], kShooterInHand[1][2]}, {0.1457f, -0.0024f, -0.0274f}, {-0.0089f, 0.0071f, -0.0300f}},
};

// webEnd: MSM2's igLoc_LF_webEnd / igLoc_RT_webEnd on the hero graph's pose times the hero's MSM2 actor matrix (the
// slot refresh 0xaab480's locator x actor), not on Trevor's bones: it is a point the clip places away from the body.
WebRopes::Hand handLocators(Ped p, int i, const GraphSwingAnim& anim, const Mat4& actor) {
    const int bone = i ? 57005 : 18905;  // SKEL_R_Hand, SKEL_L_Hand
    auto at = [&](const float* l) { return toMsm2(g(PED::GET_PED_BONE_COORDS(p, bone, l[0], l[1], l[2]))); };
    const msm2::pose::Pose* pose = anim.nativePose();
    if (!pose) throw std::runtime_error("web hands: the hero graph has no pose for igLoc_*_webEnd");
    const uint32_t webEnd = msm2::assets::NameHash(i ? "igLoc_RT_webEnd" : "igLoc_LF_webEnd");
    const Mat4 m = msm2::Mul(pose->Locator(anim.nativeRig(), webEnd), actor);
    const Mat4 ps = msm2::Mul(pose->Locator(anim.nativeRig(), msm2::assets::NameHash(i ? "igLoc_RT_webStart" : "igLoc_LF_webStart")), actor);
    const Mat4 pp = msm2::Mul(pose->Joint(msm2::assets::NameHash("pelvis")), actor);
    return {at(kLocators[i][0]), at(kLocators[i][1]), at(kLocators[i][2]), {m.r[3].x, m.r[3].y, m.r[3].z}, {}, {pp.r[3].x, pp.r[3].y, pp.r[3].z}, {ps.r[3].x, ps.r[3].y, ps.r[3].z}};
}

}  // namespace

namespace {
// GTA's own sounds of the player ped that MSM2's replace while MSM2 has him (its footsteps, clothing and pain:
// screams, grunts), and any line he is saying.
void gtaPlayerAudio(Ped p, bool on) {
    if (!on) AUDIO::STOP_CURRENT_PLAYING_SPEECH(p);
    AUDIO::SET_PED_FOOTSTEPS_EVENTS_ENABLED(p, on);
    AUDIO::SET_PED_CLOTH_EVENTS_ENABLED(p, on);
    AUDIO::DISABLE_PED_PAIN_AUDIO(p, !on);
}

// GTA's pad (docs/re/rumble.md "GTA's pad shake"). SET_CONTROL_SHAKE starts the player control's one rumble effect
// (0x4e9370: CControl .data 0x3d7ec30 +0x28398, duration +0x283a0) with GTA's own motor pair for its one frequency
// (0x1ed1c60: heavy +0x283a8, light +0x283ac); the effect's apply 0x1ed1c00 gives the pad device actuator 0 the light
// value and actuator 1 the heavy one each frame. The host starts it and then writes MSM2's motor values over GTA's
// pair (from claude-polish's rumble work).
constexpr uintptr_t kPlayerControl = 0x3d7ec30, kShakeHeavy = 0x283a8, kShakeLight = 0x283ac;
constexpr int kShakeMs = 100;  // longer than a frame: restarted every hosted frame
constexpr float kStrikeShake = 0.35f;  // the camera shake's amplitude when the hero's strike hits a vehicle (ours)

void padMotors(float left, float right) {
    if (left <= 0 && right <= 0) {
        PAD::STOP_CONTROL_SHAKE(0);
        return;
    }
    PAD::SET_CONTROL_SHAKE(0, kShakeMs, 128);
    const uintptr_t control = reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr)) + kPlayerControl;
    std::memcpy(reinterpret_cast<void*>(control + kShakeHeavy), &left, 4);
    std::memcpy(reinterpret_cast<void*>(control + kShakeLight), &right, 4);
}
}  // namespace

void Host::init(const std::string& volumesPath, const std::string& ledgePathsPath, const std::string& tuningPath,
                const std::string& animGraphDir, const std::string& engineCacheDir,
                const std::string& msm2Dir, const std::string& exeTlsDll, const std::string& audioLog) {
    g_hostMxcsr = simd::getcsr();
    audio_ = std::make_unique<HeroAudio>(msm2Dir, exeTlsDll, audioLog);
    world_.load(volumesPath);
    world_.setCross(&cross_);
    engineCacheDir_ = engineCacheDir;
    tuningPath_ = tuningPath;
    ledgePathsPath_ = ledgePathsPath;
    swingAnim_ = std::make_unique<GraphSwingAnim>(animGraphDir, msm2Dir, "peter");
    swingAnim_->checkBaked();
    web_ = std::make_unique<WebDrawer>(msm2Dir);
    shotFx_ = std::make_unique<WebShotFx>(msm2::assets::Archives(msm2Dir));
    trav_ = makePorted(tuningPath, ledgePathsPath, *swingAnim_);
    trav_->webs().assets(web_->look(), world_);
    anim_.load(*swingAnim_);
    enemies_ = std::make_unique<HostEnemies>(animGraphDir, msm2Dir,
                                             tuningPath.substr(0, tuningPath.find_last_of("/\\") + 1) + "react_hunter.twam");
    trav_->setGuests(enemies_.get());
    trav_->setCollisionFinder(true);  // HeroStateMeleeIntoCollision is hosted (HostMeleeSynced)
}

void Host::restart() {
    if (active_) exit("restart", false);
    trav_ = makePorted(tuningPath_, ledgePathsPath_, *swingAnim_);
    trav_->webs().assets(web_->look(), world_);
    trav_->setGuests(enemies_.get());
    trav_->setCollisionFinder(true);  // HeroStateMeleeIntoCollision is hosted (HostMeleeSynced)
    swingAnim_->reset();
    shotFx_->reset();
    endEase();
    cross_.reset();
    anim_.stop();
    handBackRelease_ = false;  // a hand-back's held clip is not waited for after a rebuild (a wait that threw would throw again on every frame)
    handBackWait_ = 0;
    cmdPrev_ = {};
    state_ = {};
    airTime_ = 0;
    cameraIdle_ = 0;
    airPrev_ = false;
    rtPrev_ = 1;
    fallHold_ = false;
    groundPrev_ = false;
    intent_ = Intent::None;
    intentPrev_ = 0;
    gtaHold_ = 0;
    last_ = {};
}

namespace {
// SET_PLAYER_CONTROL flags (eSetPlayerControlFlag): SPC_LEAVE_CAMERA_CONTROL_ON, SPC_ALLOW_PLAYER_DAMAGE,
// SPC_DONT_STOP_OTHER_CARS_AROUND_PLAYER, SPC_PREVENT_EVERYBODY_BACKOFF, SPC_ALLOW_PAD_SHAKE.
constexpr int kHostedControlFlags = 1 << 8 | 1 << 9 | 1 << 10 | 1 << 11 | 1 << 12;
// He is Spider-Man (user, AGENTS.md "Phase 1 finishing scope": "way more than normal health"): GTA's health with four
// times a ped's pool (a ped has 100 above the 100 it dies at). Damage stays GTA's. It was ten times until gunmen fired
// on MSM2's timing, one warned shot at a time (user, 2026-10-13: "don't make it too easy. since we have msm shooting
// AI, maybe make health lower?"); four is the lead's pick: about 44 undodged pistol hits, 13 from a rifle.
constexpr int kPedMaxHealth = 200, kHeroMaxHealth = 100 + 4 * 100;
}  // namespace

bool Host::covered(int p) const {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, true);
    return world_.covers(at.x, at.y);
}

void Host::streamMap(int p) {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, true);
    world_.stream(at.x, at.y);
}

void Host::recover(float pauseSeconds) {
    Ped p = player();
    if (active_) {
        last_.out.vel = state_.vel;
        exit("fatal", false);
    } else {
        // enter() freezes him, takes player control and turns ragdoll off before the traversal's enter
        ENTITY::FREEZE_ENTITY_POSITION(p, false);
        PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, kHostedControlFlags);
        setRagdoll(p, true);
        setGtaLegIk(p, true);
    }
    // Whatever the failed frame left in GTA: the gunmen's guns and the time scale (also when no traversal was active: the peds' reactions run on after a hand-back), the peds MSM2
    // drove and the rumble (the camera is exit()'s, and restart() ends an ease).
    threats_.end(p);
    world_.releaseAll();
    enemies_->forget();
    PAD::STOP_CONTROL_SHAKE(0);
    restart();
    fatalPause_ = pauseSeconds;
}

void Host::waterEntry(const char* state) {
    if (active_) {
        last_.out.vel = state_.vel;
        exit(state, false);
    }
    restart();
    water_ = true;
}

void Host::belowAll() {
    last_.out.vel = state_.vel;
    exit("below_all", false);
    restart();
    belowAll_ = true;
}

void Host::teleport(bool begin) {
    if (begin && active_) exit("teleport", false);
    teleporting_ = begin;
    groundPrev_ = false;
    // GTA's physics puts the thawed ped on its floor over the next frames; entered at once, MSM2's mover kept him where
    // the teleport left him, 0.68 m into the Galileo Observatory's floor (claude-ground probe -425,1110).
    if (!begin) gtaHold_ = kTeleportSettle;
}

void Host::setControl(ControlMode mode) {
    if (mode == control_) return;
    if (active_) exit("settings", false);
    restart();
    control_ = mode;
}

void Host::holdOff() {
    ownEntry = false;
    if (active_) exit("scripted", false);
}

void Host::forceEnter(const float* velGta, const JumpSeed* jump, const float* perch, const SwingSeed* swing,
                      const WallRunSeed* wallRun, bool ground) {
    if (active_) exit("scripted", false);
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(player(), true);
    world_.streamNow(at.x, at.y);
    if (!covered(player())) throw std::runtime_error("the ped is outside the map collision the host has (GtaWorld::covers)");
    enter(velGta, jump, perch, swing, wallRun, ground);
}
GVec Host::perchPoint() const {
    return toGta(trav_->perchPoint(toMsm2(g(ENTITY::GET_ENTITY_COORDS(player(), true)))));
}

void Host::forceExit() {
    if (!active_) throw std::runtime_error("traversal not active");
    exit("command", false);
}

Seed Host::seed(const float* velGta) const {
    Ped p = player();
    Seed s;
    s.pos = toMsm2(g(ENTITY::GET_ENTITY_COORDS(p, true)));
    s.vel = velGta ? toMsm2({velGta[0], velGta[1], velGta[2]}) : toMsm2(g(ENTITY::GET_ENTITY_VELOCITY(p)));
    s.forward = toMsm2(forwardOfHeading(ENTITY::GET_ENTITY_HEADING(p)));
    s.camera = renderedCamera();
    s.airTime = airTime_;
    s.cameraIdle = cameraIdle_;
    s.externalFov = CAMERA::GET_FINAL_RENDERED_CAM_FOV();
    return s;
}

void Host::enter(const float* velGta, const JumpSeed* jump, const float* perch, const SwingSeed* swing,
                 const WallRunSeed* wallRun, bool ground) {
    Ped p = player();
    Seed s = seed(velGta);
    s.ground = ground;
    s.handBack = control_ == ControlMode::Traversal;
    s.graph = seedGraph ? &*seedGraph : nullptr;
    s.swingTracker = seedSwingTracker ? &*seedSwingTracker : nullptr;
    if (jump) s.jump = jump->req, s.forward = jump->forward;
    s.perch = perch != nullptr;
    if (perch) s.perchCameraIdle = *perch;
    if (swing || wallRun) {
        s.swing = swing ? swing->data : nullptr;
        s.wallRun = wallRun ? &wallRun->entry : nullptr;
        const Vec3 pos = swing ? swing->pos : wallRun->pos;
        s.pos = {pos.x, pos.y + kPedOrigin, pos.z};
        s.vel = swing ? swing->vel : wallRun->vel;
        s.forward = swing ? swing->forward : wallRun->forward;
        s.camera = swing ? swing->camera : wallRun->camera;
        s.externalFov = 0;
        const GVec at = toGta(s.pos), v = toGta(s.vel);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, at.x, at.y, at.z, false, false, false);
        ENTITY::SET_ENTITY_VELOCITY(p, v.x, v.y, v.z);
    }
    handBackRelease_ = false;  // the traversal's clips replace a held one still waiting to play
    setRagdoll(p, false);
    setGtaLegIk(p, false);
    // The hosted ped is frozen (kinematic, collision kept): GTA's physics neither pushes him off the commanded position
    // (collision on and dynamic: 0.5-1.3 m on 342 of 606 hosted rows of corners_turns_perch, hp-20261006-032647) nor
    // starts its fall task under the hosted air states, whose landing and stumble then ran on after the hand-back
    // (task 422/423 from the first hosted jump; GTA fell 59 rows after corners_turns' second hand-back). exit() thaws him.
    ENTITY::FREEZE_ENTITY_POSITION(p, true);
    heroHits_.reset(p);
    threats_.begin(p);
    // Frozen, GTA sees the hosted ped standing still on foot, and its story scripts task him like an idle player: the
    // drunk script of a drunk switch scene plays MOVE_M@DRUNK@TRANSITIONS VERY_TO_MODERATE (TASK_PLAY_ANIM flags 0x30,
    // upper body + secondary), which replaces the host's secondary clip task; the clip blends out and Trevor stands
    // in mid-air until the graph requests a new clip (hb2b-20261006-050013 air_tricks fall rows 1310-1383,
    // wings2-before-20261006-114322 swing 858-896; hook trace hb3pa-20261006-120724). With player control off the
    // scripts leave him alone (hb3e1-20261006-121252: same scene, no transition). The flags keep everything else
    // GTA does around a player in control: camera, damage, traffic, pedestrians, pad shake.
    PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), false, kHostedControlFlags);
    // GTA's tasks keep driving the ped and override SET_ENTITY_VELOCITY: the skydive task, the fall task once it
    // has taken the high-fall branch (drops of 8-15 m, 0.2 s in; voice3 legion_short), and on the ground the on-foot
    // task's horizontal velocity (demo13 street: the jump rose, x/y stayed). The clips blend over the pose.
    TASK::CLEAR_PED_TASKS(p);
    // MSM2 hosts him with fists. GTA's holster after a pick of fists is one of the tasks just cleared: the weapon object
    // stayed in his hand while hosted (swap-20261007 p2_sniper: selected and current weapon unarmed, the sniper rifle's
    // object attached for all 240 hosted rows). GTA's instant switch removes it now.
    WEAPON::SET_CURRENT_PED_WEAPON(p, kUnarmed, true);
    voice_.entered(p);
    gtaPlayerAudio(p, false);
    world_.beginFrame(s.pos, 150.0f, p);
    swingAnim_->reset();
    {
        GameMxcsr game;
        trav_->enter(s, world_);
    }
    seedGraph.reset();
    seedSwingTracker.reset();
    endEase();
    GVec cp = toGta(row(s.camera, 3));
    GVec cr = g(CAMERA::GET_FINAL_RENDERED_CAM_ROT(2));
    cam_ = CAMERA::CREATE_CAM_WITH_PARAMS("DEFAULT_SCRIPTED_CAMERA", cp.x, cp.y, cp.z, cr.x, cr.y, cr.z,
                                          CAMERA::GET_FINAL_RENDERED_CAM_FOV(),
                                          true, 2);
    CAMERA::RENDER_SCRIPT_CAMS(true, false, 0, true, false, 0);
    cmdPrev_ = toGta(s.vel);
    state_ = {s.pos, s.vel};
    active_ = true;
    ++enters_;
}


// MSM2's audio for this hosted frame (hero_audio.h), and its rumble on the pad.
void Host::heroAudio(const Output& prev, const Output& o, float dt) {
    audio_->frame({dt, o, prev, swingAnim_->events(), swingAnim_->nativePose(), swingAnim_->nativeRig(),
                   [this](Vec3 a, Vec3 b, RayHit& h) { return world_.ray(a, b, h); },
                   [](Vec3 p, float& height) {
                       const GVec g = toGta(p);
                       return WATER::GET_WATER_HEIGHT(g.x, g.y, g.z, &height) != 0;  // GTA's z is MSM2's y
                   }});
    last_.audioPosts = audio_->takePosts();
    float left, right;
    if (audio_->rumble(left, right)) last_.rumbleLeft = left, last_.rumbleRight = right;
    if (rumble) padMotors(last_.rumbleLeft, last_.rumbleRight);
    else PAD::STOP_CONTROL_SHAKE(0);
}

void Host::exit(const char* why, bool holdPose) {
    Ped p = player();
    wings_.frame(p, false);
    threats_.end(p);
    ENTITY::FREEZE_ENTITY_POSITION(p, false);
    PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, kHostedControlFlags);
    setRagdoll(p, true);
    setGtaLegIk(p, true);
    voice_.exited(p);
    gtaPlayerAudio(p, true);
    audio_->handBack();
    PAD::STOP_CONTROL_SHAKE(0);
    GVec v = toGta(last_.out.vel);
    ENTITY::SET_ENTITY_VELOCITY(p, v.x, v.y, v.z);
    // GTA's camera starts at the traversal camera's last pose and eases to its own (MSM2 has no hand-back), aimed
    // where the traversal camera looked.
    GVec camF = toGta(row(last_.out.camera, 2));
    CAMERA::SET_GAMEPLAY_CAM_RELATIVE_HEADING(headingOf(camF) - ENTITY::GET_ENTITY_HEADING(p));
    // The setter takes input relative to GTA's current native bias, rather than an absolute view pitch.
    // Other camera classes keep their own pitch until their corresponding bias query is hosted.
    if (const auto bias = gameplayPitchBias(reinterpret_cast<uintptr_t>(GetModuleHandleA(nullptr))))
        CAMERA::SET_GAMEPLAY_CAM_RELATIVE_PITCH((std::atan2(camF.z, std::hypot(camF.x, camF.y)) - *bias) * 57.2957795f, 1);
    CAMERA::RENDER_SCRIPT_CAMS(false, true, kHandBackEaseMs, true, false, 0);
    easeCam_ = cam_;
    easeLeft_ = kHandBackEaseMs * 0.001f;
    cam_ = 0;
    cross_.reset();
    clips_.ped = p;
    if (holdPose) {
        // MSM2's ground state becomes GTA's walk, run or sprint at the carried velocity: GTA's motion state nearest the
        // hero's horizontal speed (Trevor: walk 1.85, run 4.65, sprint 6.39 m/s, docs/log/gta-re.md), with the graph's
        // last pose held over it and blended out from the next frame.
        const float speed = std::hypot(v.x, v.y);
        if (speed >= 0.5f * kGtaWalk)
            PED::FORCE_PED_MOTION_STATE(p, speed >= 0.5f * (kGtaRun + kGtaSprint)   ? kMotionSprint
                                           : speed >= 0.5f * (kGtaWalk + kGtaRun) ? kMotionRun
                                                                                  : kMotionWalk,
                                        false, 0, false);
        anim_.handBack(*swingAnim_);
        handBackRelease_ = true;
        handBackWait_ = 0;
    } else {
        anim_.stop();
    }
    active_ = false;
    ++exits_;
    lastExit_ = why;
}

void Host::webFrame(int p, WebRopes& webs, const std::vector<CineWebStrand>* cineWebs, const std::vector<WebBlanketSheet>* blankets, const Mat4& camera, float fov,
                    float dt, bool nearOnPose) {
    WebRopes::Hand hands[2];
    for (int i = 0; i < 2; ++i) {
        hands[i] = handLocators(p, i, *swingAnim_, last_.out.actor);
        hands[i].gtaStart = hands[i].webStart;
        if (nearOnPose) hands[i].webStart = hands[i].poseStart;  // MSM2's slot refresh: the locator of the pose, wherever the clip puts it
    }
    GameMxcsr game;
    webs.update(hands, dt);
    const WebView view = MakeWebView(camera, fov, GRAPHICS::GET_ASPECT_RATIO(false));
    websDrawn_ = true;
    // The RB shots' balls, trails and bursts (webshot.h): the shooter's flying list of this frame, polygons coloured and alpha-blended.
    static const std::vector<WebShot> none;
    // from the web shooters' places on the ped as GTA draws him (webshot.h: kShooterInHand).
    std::array<Vec3, 2> shooters;
    for (int i = 0; i < 2; ++i) {
        const float* o = kShooterInHand[i];
        shooters[i] = toMsm2(g(PED::GET_PED_BONE_COORDS(p, kHandBones[i], o[0], o[1], o[2])));
    }
    shotFx_->frame(last_.out.shots ? *last_.out.shots : none, dt, row(camera, 3), &shooters);
    // One DRAW_POLY budget for the frame (webmesh.h kWebTriBudget): the shots first, at most kShotTriMax, the webs share the rest.
    const size_t shotTris = std::min<size_t>(shotFx_->tris().size(), kShotTriMax);
    web_->draw(webs, view, cineWebs, blankets, kWebTriBudget - uint32_t(shotTris));
    for (size_t i = 0; i < shotTris; ++i) {
        const FxTri& t = shotFx_->tris()[i];
        GRAPHICS::DRAW_POLY(t.a.x, t.a.y, t.a.z, t.b.x, t.b.y, t.b.z, t.c.x, t.c.y, t.c.z, t.r, t.g, t.bl, t.alpha);
    }
}

void Host::handedBackWebs(int p, float dt) {
    const GVec at = g(ENTITY::GET_ENTITY_COORDS(p, true)), v = g(ENTITY::GET_ENTITY_VELOCITY(p));
    WebRopes* webs;
    {
        GameMxcsr game;
        webs = trav_->handedBack(dt, toMsm2(at), toMsm2({v.x * dt, v.y * dt, v.z * dt}));
    }
    if (webs) webFrame(p, *webs, nullptr, nullptr, renderedCamera(), CAMERA::GET_FINAL_RENDERED_CAM_FOV(), dt, false);
}

Host::GtaPlayer Host::gtaPlayer(int p) const {
    GtaPlayer r;
    const Player id = PLAYER::PLAYER_ID();
    r.trevor = ENTITY::GET_ENTITY_MODEL(p) == kTrevor;
    r.dead = PED::IS_PED_DEAD_OR_DYING(p, true);
    r.arrested = PLAYER::IS_PLAYER_BEING_ARRESTED(id, true);
    r.freefall = PED::IS_PED_IN_PARACHUTE_FREE_FALL(p);
    r.onFoot = PED::IS_PED_ON_FOOT(p) || r.freefall;
    r.vehicle = PED::IS_PED_IN_ANY_VEHICLE(p, true) || PED::IS_PED_GETTING_INTO_A_VEHICLE(p);
    r.armed = WEAPON::GET_SELECTED_PED_WEAPON(p) != kUnarmed;
    r.phone = PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(p);
    r.wheel = HUD::IS_HUD_COMPONENT_ACTIVE(kHudWeaponWheel);
    r.switching = STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
    r.dead = r.dead || (!PLAYER::IS_PLAYER_PLAYING(id) && !r.arrested);  // GTA's player is not playing once dead
    r.cutscene = CUTSCENE::IS_CUTSCENE_ACTIVE();
    r.control = PLAYER::IS_PLAYER_CONTROL_ON(id);
    // GET_SCRIPT_TASK_STATUS: 0 waiting to start, 1 performing; 3 / 7 none (the host's own clip tasks read 3).
    const int task = TASK::GET_SCRIPT_TASK_STATUS(p, kScriptTaskAny);
    r.scripted = task == 0 || task == 1;
    r.ragdoll = PED::IS_PED_RAGDOLL(p) || TASK::IS_PED_GETTING_UP(p);
    r.water = ENTITY::IS_ENTITY_IN_WATER(p);
    r.swimming = PED::IS_PED_SWIMMING(p);
    const GVec cam = g(CAMERA::GET_FINAL_RENDERED_CAM_COORD()), at = g(ENTITY::GET_ENTITY_COORDS(p, true));
    r.cameraNear = std::hypot(cam.x - at.x, cam.y - at.y, cam.z - at.z) < kCameraReach;
    return r;
}

// Y near a vehicle: the ped within kEnterReach of a nearby vehicle's model box, in the vehicle's frame.
bool Host::vehicleNear(int p) const {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, true);
    for (int v : world_.vehicles()) {
        Vector3 lo, hi;
        MISC::GET_MODEL_DIMENSIONS(ENTITY::GET_ENTITY_MODEL(v), &lo, &hi);
        const Vector3 l = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(v, at.x, at.y, at.z);
        const float dx = std::fmax(0.0f, std::fmax(lo.x - l.x, l.x - hi.x));
        const float dy = std::fmax(0.0f, std::fmax(lo.y - l.y, l.y - hi.y));
        const float dz = std::fmax(0.0f, std::fmax(lo.z - l.z, l.z - hi.z));
        if (dx * dx + dy * dy + dz * dz <= kEnterReach * kEnterReach) return true;
    }
    return false;
}

// GTA needs the ped now, whatever MSM2's state: death (GTA's ragdoll, Wasted, respawn), arrest, a vehicle, a switch
// or cutscene, another character, the mod switched off, or the map collision the host has left behind.
const char* Host::immediateTakeBack(const GtaPlayer& gta, bool inside) const {
    if (!enabled || control_ == ControlMode::Off) return "disabled";
    if (gta.dead) return "dead";
    if (gta.arrested) return "arrested";
    if (gta.vehicle || !gta.onFoot) return "vehicle";
    if (gta.switching) return "switch";
    if (gta.cutscene) return "cutscene";
    if (!gta.trevor) return "character";
    if (!inside) return "uncovered";
    return nullptr;
}

// GTA wants the ped for something it takes on MSM2's ground: a weapon in hand (a script gave one), the phone (a call),
// or a pad intent the host took with GTA's control off: the weapon wheel (LB held), the character
// wheel (D-pad down held), the phone (D-pad up), entering a vehicle (Y near one).
const char* Host::groundTakeBack(const GtaPlayer& gta) const {
    if (gta.armed) return "weapon";
    if (gta.phone) return "phone";
    switch (intent_) {
        case Intent::CharacterWheel: return "character_wheel";
        case Intent::Phone: return "phone";
        case Intent::Enter: return "enter_vehicle";
        case Intent::None: break;
    }
    return nullptr;
}

void Host::tick() {
    // The map collision takes the IPL groups GTA has active, which the save's load and GTA's scripts set: mapped on
    // the first tick with the world up (the loading screen gone, faded in, the player playing).
    if (!world_.collisionLoaded()) {
        if (DLC::GET_IS_LOADING_SCREEN_ACTIVE() || !CAMERA::IS_SCREEN_FADED_IN() ||
            STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || !PLAYER::IS_PLAYER_PLAYING(PLAYER::PLAYER_ID()))
            return;
        world_.loadCollision(engineCacheDir_);
    }
    // GTA's pause menu (Start / Options, the map) stops the game and reads the pad itself: the host stands still with it and leaves GTA's controls alone
    // (the user, 2026-10-14: "I am pressing circle and it is not exiting and instead in the background I see trevor dodging", and the sticks and keys the same).
    // After it closes the pad stays released for the host until every button of the closing press is up, as after the plugin's own menu.
    // (A harness pad goes on reaching GTA under the menu, as a real one does: its injection comes first.)
    applyInjection();
    if (HUD::IS_PAUSE_MENU_ACTIVE()) {
        pauseSettle_ = true;
        return;
    }
    if (pauseSettle_ && readPad().buttons == 0) pauseSettle_ = false;
    if (!active_) audio_->idle(), last_.audioPosts.clear();
    last_.cameraWritten = false;
    websDrawn_ = false;
    cross_.frame();
    Ped p = player();
    // GTA resets the pool at a respawn and a character switch: set again, full, while the mod has Trevor.
    if (!ENTITY::IS_ENTITY_DEAD(p, false)) {
        const bool hero = enabled && control_ != ControlMode::Off &&
                          uint32_t(ENTITY::GET_ENTITY_MODEL(p)) == uint32_t(MISC::GET_HASH_KEY("player_two"));
        const int max = PED::GET_PED_MAX_HEALTH(p);
        if (hero && max != kHeroMaxHealth) {
            PED::SET_PED_MAX_HEALTH(p, kHeroMaxHealth);
            ENTITY::SET_ENTITY_HEALTH(p, kHeroMaxHealth, 0, 0);
        } else if (!hero && max == kHeroMaxHealth) {
            PED::SET_PED_MAX_HEALTH(p, kPedMaxHealth);
            ENTITY::SET_ENTITY_HEALTH(p, kPedMaxHealth, 0, 0);
        }
    }
    const float frameTime = MISC::GET_FRAME_TIME();
    const int frameCount = MISC::GET_FRAME_COUNT();
    // GET_FRAME_TIME carries the scale the last tick set (the dodge's or a knock-out's slow motion). MSM2's frame clock averages real intervals and the
    // scale applies to its result: averaged scaled intervals took six frames to follow a slow motion, and the hero's real-time clock (Ported::step)
    // ran up to five times fast meanwhile (session fin-ok-20261011-172703: 0.15 s gained at the ramp in).
    const float worldScale = std::max(threats_.timeScale(), 0.05f);
    const float dt = padScriptDt(frameCount, clock_.step(frameTime / worldScale) * worldScale);
    const double inputDt = padScriptInputDt(frameCount, frameTime);
    if (easeCam_ && (easeLeft_ -= frameTime) <= 0) endEase();
    if (!active_) wings_.frame(p, false);
    if (PED::GET_PED_PARACHUTE_STATE(p) == -1) {
        pack_[0] = PED::GET_PED_DRAWABLE_VARIATION(p, kPackComponent);
        pack_[1] = PED::GET_PED_TEXTURE_VARIATION(p, kPackComponent);
        pack_[2] = PED::GET_PED_PALETTE_VARIATION(p, kPackComponent);
    } else if (enabled && PED::GET_PED_DRAWABLE_VARIATION(p, kPackComponent) != pack_[0]) {
        PED::SET_PED_COMPONENT_VARIATION(p, kPackComponent, pack_[0], pack_[1], pack_[2]);
    }
    GtaPlayer gta = gtaPlayer(p);
    if (water_ && !gta.water) water_ = false;
    if (fatalPause_ > 0) fatalPause_ -= frameTime;
    if (gtaHold_ > 0) gtaHold_ -= frameTime;
    // Outside the map collision the host has (GtaWorld::covers) the traversal has no world: there the ped is GTA's.
    streamMap(p);
    const bool inside = covered(p);
    // The settings menu has the pad while it is open (main.cpp): MSM2 sees a released pad.
    Pad pad = menuOpen || pauseSettle_ ? Pad{} : readPad();
    const uint32_t pressed = pad.buttons & ~intentPrev_, released = intentPrev_ & ~pad.buttons;
    intentPrev_ = pad.buttons;
    // GTA's weapon wheel over MSM2 mode, the same on the ground and in the air (claude-swap): while LB holds it open GTA
    // has player control (its wheel does not open without it, forced or not: HUD_FORCE_WEAPON_WHEEL shows it but the
    // stick does not move it) and the wheel's controls, and the right stick is the wheel's, not MSM2's camera. GTA
    // applies the pick 3 frames after the release: fists keep MSM2 mode, a weapon is GTA's (groundTakeBack: at once on
    // the ground, on landing in the air).
    if (control_ != ControlMode::Traversal && active_ && (pad.buttons & Pad::LB)) {
        if (!wheelOpen_) PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, kHostedControlFlags);
        wheelOpen_ = true;
        pad.rx = pad.ry = 0;
    } else if (wheelOpen_) {
        if (active_) PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), false, kHostedControlFlags);
        wheelOpen_ = false;
    }
    // GTA's pause menu (Options/Start): MSM2 mode keeps player control off, and GTA does not open its pause menu
    // without it, so the host opens it on the press.
    cameraIdle_ = cameraIdleAfter(cameraIdle_, pad, frameTime);
    last_.pad = pad;
    last_.dt = dt;

    // The held clip blends out once GTA plays it: TASK_PLAY_ANIM had not started on the hand-back row, so the
    // next tick's stop had nothing to blend from (airmelee4-20261005-193513 slingshot 730 -> 731: the pelvis moved
    // 0.28 m and turned 44 deg in a frame).
    if (handBackRelease_ && clips_.playing()) {
        anim_.release();
        handBackRelease_ = false;
    } else if (handBackRelease_ && ++handBackWait_ > kHeldStartFrames) {
        // GTA did not play the held clip (a phone task, a scripted anim of its own took the ped): nothing to blend out. This was a throw that, with the flag left set through
        // recover(), threw on every frame for as long as the game ran (soak seed 16000, 1,420 hand-backs in a row, docs/log/claude-robust.md).
        anim_.stop();
        handBackRelease_ = false;
    }
    if (active_) {
        if (const char* why = immediateTakeBack(gta, inside)) {
            last_.out.vel = state_.vel;
            exit(why, false);
            intent_ = Intent::None;
            if (!inside) notice = "Left the map collision the mod has streamed: GTA has control until it catches up.";
        }
    }
    if (!active_ && replayFrames_ > 0) {
        const float v = replayFrames_-- == kReplayFrames ? 0.0f : 1.0f;
        for (int control : {0, 2}) {
            if (replay_ == Intent::Phone) {
                PAD::SET_CONTROL_VALUE_NEXT_FRAME(control, kInputPhone, v);
                PAD::SET_CONTROL_VALUE_NEXT_FRAME(control, kInputCellphoneUp, v);
            } else {
                PAD::SET_CONTROL_VALUE_NEXT_FRAME(control, kInputEnter, v);
            }
        }
    }
    if (!active_) {
        const bool airborne = PED::IS_PED_FALLING(p) || ENTITY::IS_ENTITY_IN_AIR(p) || gta.freefall;
        airTime_ = airborne ? airTime_ + frameTime : 0;
        if (belowAll_ && !airborne) belowAll_ = false;
        if (enabled) {
            const GVec pos = g(ENTITY::GET_ENTITY_COORDS(p, true)), vel = g(ENTITY::GET_ENTITY_VELOCITY(p));
            voice_.frame(p, {pos.z, vel.z, ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p), airborne, false,
                             airPrev_ && !airborne, false, gta.freefall});
        } else {
            voice_.idle(p);
        }
        airPrev_ = airborne;
        if (control_ == ControlMode::Traversal) {
            gtaFrameTraversal(p, gta, inside, airborne, pad, dt, inputDt);
        } else {
            // MSM2 mode (AGENTS.md "Phase 1"): Trevor on foot with fists, GTA giving the player control and no GTA script task on him (the respawn walk-out), nothing GTA
            // is in the middle of (ragdoll or get-up, a wheel held open, the phone, a pad intent's hold), its rendered
            // camera at the ped (kCameraReach), inside the map collision the host has and not swimming (the host does
            // not run HeroStateSwim; shallow water such as Legion Square's fountain is MSM2's). On the ground he
            // enters MSM2's Idle, in the air its Fall.
            // The weapon wheel's pick of fists counts on LB's release: GTA applies a pick 3 frames later, once the
            // wheel has closed, and then holsters (swap-20261007 p2_sniper: released 6739, selected 6742); enter's
            // instant switch makes it now.
            const bool fistsPick = (released & Pad::LB) && gta.wheel &&
                                   HUD::HUD_GET_WEAPON_WHEEL_CURRENTLY_HIGHLIGHTED() == kUnarmed;
            // GTA's skydive has no weapon in hand and its wheel does not move (the mod off, HUD_FORCE_WEAPON_WHEEL
            // too): LB there enters MSM2's Fall, where the wheel opens over MSM2 mode (a weapon picked is GTA's again
            // on landing).
            const bool skydiveWheel = gta.freefall && (pressed & Pad::LB);
            const bool ready = ownEntry && !teleporting_ && !immediateTakeBack(gta, inside) &&
                               (fistsPick || skydiveWheel || (!gta.armed && !gta.wheel)) && !gta.phone &&
                               gta.control && !gta.scripted && !gta.ragdoll && !gta.swimming && !water_ &&
                               !belowAll_ && fatalPause_ <= 0 && gtaHold_ <= 0 && gta.cameraNear &&
                               (skydiveWheel || !(pad.buttons & (Pad::LB | Pad::Down)));
            if (ready) {
                enter(nullptr, nullptr, nullptr, nullptr, nullptr, !airborne);
                gta.armed = false;  // enter switched him to fists
            }
        }
        if (!active_) {
            handedBackWebs(p, dt);
            // The peds' reactions run on after the hand-back (a launched ped lands): the hero runs no synced attack.
            EnemyHero hero;
            Vec3 at = toMsm2(g(ENTITY::GET_ENTITY_COORDS(p, true)));
            at.y -= kPedOrigin;
            hero.world.r[3] = {at.x, at.y, at.z, 1.0f};
            GameMxcsr game;
            enemies_->frame(world_, 0.0, dt, hero);
            return;
        }
    }
    // The pad intents GTA's control would have acted on (MSM2 mode keeps GTA's player control off): the character
    // wheel's button while it is held, a press until MSM2 is on the ground; a press made off the ground is dropped when
    // MSM2 leaves its ground states. Traversal-only mode has none: its traversal ends on the ground by itself.
    if (control_ == ControlMode::Traversal) intent_ = Intent::None;
    else if (pad.buttons & Pad::Down) intent_ = Intent::CharacterWheel;
    else if (intent_ == Intent::CharacterWheel) intent_ = Intent::None;
    if (pressed & Pad::Up) intent_ = Intent::Phone;
    // Y with B held is MSM2's finisher chord (kActiveFinisher 0x80012eae), not GTA's enter-vehicle; a chord that presses Y a frame
    // before B still enters (the press is taken at once, as the phone's).
    if ((pressed & Pad::Y) && !(pad.buttons & Pad::B) && vehicleNear(p)) intent_ = Intent::Enter;
    if ((intent_ == Intent::Phone || intent_ == Intent::Enter) && last_.out.anim.move != Move::Ground) intent_ = Intent::None;

    PAD::DISABLE_ALL_CONTROL_ACTIONS(0);
    // GTA's pause (Options / Start, Esc / P) stays GTA's: it opens and closes its menu itself. The host opened the menu on the Start press instead, and with
    // the menu up GTA saw the same press still held and closed it again the next frame (the user, 2026-10-14: "the moment I press the option button it goes
    // to menu for ONE frame and immideately goes back to the game"). INPUT_FRONTEND_PAUSE 199, INPUT_FRONTEND_PAUSE_ALTERNATE 200.
    PAD::ENABLE_CONTROL_ACTION(0, 199, true);
    PAD::ENABLE_CONTROL_ACTION(0, 200, true);
    // GTA's weapon wheel's controls while LB holds it open (above).
    if (wheelOpen_)
        for (int a : kWheelInputs) PAD::ENABLE_CONTROL_ACTION(0, a, true);
    Observed obs = state_;
    obs.hostGround = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p) - kPedOrigin;
    {
        GVec now = g(ENTITY::GET_ENTITY_COORDS(p, true)), want = toGta(obs.pos);
        last_.drift = {now.x - want.x, now.y - want.y, now.z - want.z};
    }
    world_.beginFrame(obs.pos, 150.0f, p);
    // GTA's damage to the ped since the last frame (a lethal one handed him to GTA above) as MSM2's hit packet.
    if (const std::optional<GtaHit> hit = heroHits_.frame(p, world_, cross_.carried())) {
        if (last_.out.heroInvulnerable) {
            // A stealth takedown makes the hero invulnerable (HostWam::takedownActive, MSM2's takedown component): the damage GTA dealt is given
            // back as the damage filter's is (GtaThreats::filtered); armour loss stays.
            ENTITY::SET_ENTITY_HEALTH(p, ENTITY::GET_ENTITY_HEALTH(p) + hit->amount, 0, 0);
        } else if (!last_.out.threats || !threats_.filtered(p, *hit, *last_.out.threats)) {
            // (An attacker in MSM2's damage filter, a dodged attack's immunity, is ignored by the hero's Health: filtered.)
            const HeroHit h = heroHit(*hit, g(ENTITY::GET_ENTITY_COORDS(p, true)));
            trav_->hit(h);
            heroHitLog_.push_back({*hit, h, last_.out.state ? last_.out.state : "?"});
        }
    }
    // (the hosted dodges by their state names: the ground dodge is HostGround's "roll", the others "..._dodge...")
    const bool dodging = last_.out.state && (std::strstr(last_.out.state, "dodge") || !std::strcmp(last_.out.state, "roll"));
    trav_->threat(threats_.frame(p, dt, last_.out.camera, dodging, world_));
    Output o;
    try {
        GameMxcsr game;
        o = trav_->step(dt, inputDt, pad, obs, world_);
        enemies_->frame(world_, 0.0, dt, o.enemy);
        // The first hosted frame has no evaluated pose yet (frameStart moves the next pose in): evaluate the class at
        // its clock, as tse_game does, for the web hands' igLoc_*_webEnd.
        if (!swingAnim_->initializePose()) throw std::runtime_error("hosted frame without a layer-0 pose source");
    } catch (const WaterEntry& w) {
        waterEntry(w.state);
        return;
    } catch (const BelowAll&) {
        belowAll();
        return;
    }
    const Output prev = last_.out;
    last_.out = o;
    heroAudio(prev, o, dt);
    cross_.tick(cmdPrev_, toGta(o.pos), world_.pushes());
    // A struck vehicle shakes the camera (ours, as the strike is).
    if (o.strike && cross_.strike(p, toGta(o.pos), toGta(o.forward)) > 0 && cam_)
        CAMERA::SHAKE_CAM(cam_, "SMALL_EXPLOSION_SHAKE", kStrikeShake);
    clips_.ped = p;
    if (anim_.load(*swingAnim_)) anim_.update(o.anim, *swingAnim_, frameTime);

    // GTA draws the ped where this set puts it; its physics step moves it by v times the next frame's GET_FRAME_TIME
    // only after the frame is drawn (renderprobe-20261002-035023: held at P with v = ±30 m/s, drawn at P).
    GVec at = toGta(o.pos), v = toGta(o.vel);
    // keepTasks, keepIK: 0 makes the ped setter 0x1b742a0 flush the tasks (the clip's TASK_PLAY_ANIM) and reset IK.
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, at.x, at.y, at.z, true, true, false);
    ENTITY::SET_ENTITY_VELOCITY(p, v.x, v.y, v.z);
    state_ = {o.pos, o.vel};
    cmdPrev_ = v;
    const GQuat q = entityQuaternion(toGta(o.front), toGta(o.up));
    ENTITY::SET_ENTITY_QUATERNION(p, q.x, q.y, q.z, q.w);

    const GtaCamera shown = gtaCamera(o.camera, o.cameraFov);
    CAMERA::SET_CAM_COORD(cam_, shown.position.x, shown.position.y, shown.position.z);
    CAMERA::SET_CAM_ROT(cam_, shown.rotation.x, shown.rotation.y, shown.rotation.z, 2);
    CAMERA::SET_CAM_FOV(cam_, shown.fov);
    last_.cameraWritten = true;

    wings_.frame(p, o.wings && wingsMesh);
    webFrame(p, *o.webs, o.cineWebs, o.blankets, o.camera, o.cameraFov, dt, o.webNearOnPose);
    threats_.apply(p, *o.threats, o.camera, dt);
    airPrev_ = o.anim.move != Move::Ground;
    if (control_ == ControlMode::Traversal) {
        if (o.grounded) exit("grounded", true);
        else if (o.cancelled) exit("cancelled", false);
        return;
    }
    // GTA's own wants (a weapon, the phone, a car, the wheels) take the ped at once on MSM2's ground (instant swap,
    // user 2026-10-06): GTA continues the pose (exit's held clip blended out over GTA's locomotion), and the press the
    // host took goes on to GTA. In the air they wait for the landing.
    if (const char* why = groundTakeBack(gta); why && o.anim.move == Move::Ground) {
        exit(why, true);
        if (intent_ == Intent::Phone || intent_ == Intent::Enter) {
            replay_ = intent_;
            replayFrames_ = kReplayFrames;
            gtaHold_ = kIntentHold;
        }
        intent_ = Intent::None;
    }
}

// Traversal-only mode, GTA mode (the accepted Phase 1 behaviour before 2026-10-06): GTA owns the ground; MSM2's ground
// states' jump check runs on GTA's ped (Traversal::ground) and its jump enters the traversal, in the air an RT press
// does (MSM2's swing trigger: pressed > 0.12, released < 0.09). With fists only (a weapon is GTA's aim and fire).
void Host::gtaFrameTraversal(int p, const GtaPlayer& gta, bool inside, bool airborne, const Pad& pad, float dt,
                             double inputDt) {
    const bool usable = !teleporting_ && !immediateTakeBack(gta, inside) && !gta.armed && !gta.phone && !gta.wheel &&
                        gta.control && !gta.scripted && !gta.ragdoll && !gta.swimming && !water_ && !belowAll_ &&
                        fatalPause_ <= 0 && gta.cameraNear;
    if (usable) {
        // LT is MSM2's aim (zip, point launch chord with RT), not GTA's free aim
        PAD::DISABLE_CONTROL_ACTION(0, kInputAim, true);
        PAD::DISABLE_CONTROL_ACTION(0, kInputAttack, true);
        PAD::DISABLE_CONTROL_ACTION(0, kInputJump, true);
        for (int a : kMelee) PAD::DISABLE_CONTROL_ACTION(0, a, true);
    }
    const float height = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p);
    const float fallSpeed = std::fmax(0.0f, -ENTITY::GET_ENTITY_VELOCITY(p).z);
    const bool hold = usable && airborne && height > gtaImpactHeight(fallSpeed) + fallSpeed * kHoldLead;
    if (hold != fallHold_) PED::SET_PED_CAN_RAGDOLL(p, !hold);
    fallHold_ = hold;
    const bool press = pad.rt > 0.12f && rtPrev_ <= 0.12f;
    rtPrev_ = pad.rt;
    // On the ground MSM2's ground states decide (A jumps; RT alone stays GTA's); in the air an RT press enters.
    const bool ground = usable && !airborne && ownEntry;
    if (ground) {
        Seed s = seed(nullptr);
        s.handBack = true;
        world_.beginFrame(s.pos, 150.0f, p);
        bool jump = false;
        try {
            GameMxcsr game;
            jump = trav_->ground(!groundPrev_, dt, inputDt, pad, s, world_);
        } catch (const WaterEntry& w) {
            waterEntry(w.state);
        }
        if (jump) enter(nullptr);
    } else if (usable && press && ownEntry) {
        enter(nullptr);
    }
    groundPrev_ = ground && !active_;
}

void Host::endEase() {
    if (!easeCam_) return;
    CAMERA::DESTROY_CAM(easeCam_, false);
    easeCam_ = 0;
}

void Host::shutdown() {
    if (active_) exit("shutdown", false);
    endEase();
}

std::string Host::enemyRow() const { return enemies_->row(); }
std::string Host::enemyYawRow() const { return enemies_->yawRow(); }

std::string Host::status() const {
    char buf[2300];
    const Output& o = last_.out;
    GVec a = toGta(o.lineAnchor);
    const PerchLock pl = perchLock();
    snprintf(buf, sizeof buf,
             "enabled=%d active=%d cover=%.0f,%.0f,%.0f,%.0f traversal=%s state=%s enters=%d exits=%d last_exit=%s line=%d anchor=%.3f,%.3f,%.3f "
             "rt=%.3f lt=%.3f lx=%.3f ly=%.3f buttons=0x%04X perch_lock=%d perch_lock_ready=%d perch_found=%d perch_count=%u volumes=%zu vehicles=%zu impulses=%d impulse_vehicle=%d "
             "impulse=%.1f,%.1f,%.1f impulse_at=%.2f,%.2f,%.2f hero_hit=\"%s\" threats=\"%s\" fire_anim=%s taken=%zu %s %s %s %s",
             enabled, active_, world_.cover()[0], world_.cover()[1], world_.cover()[2], world_.cover()[3], trav_->name(), active_ ? o.state : "gta", enters_, exits_, lastExit_.c_str(), o.line,
             a.x, a.y, a.z, last_.pad.rt, last_.pad.lt, last_.pad.lx, last_.pad.ly, last_.pad.buttons, pl.lock,
             pl.lockReady, pl.found, pl.count, world_.staticCount(),
             world_.vehicleCount(), cross_.impulses, cross_.lastVehicle, cross_.lastImpulse.x, cross_.lastImpulse.y,
             cross_.lastImpulse.z, cross_.lastOffset.x, cross_.lastOffset.y, cross_.lastOffset.z,
             heroHits_.last.c_str(), threats_.status().c_str(), fireAnimStatus(heroGraph()).c_str(), world_.takenCount(), anim_.status().c_str(), clips_.status().c_str(), voice_.status().c_str(), enemies_->status().c_str());
    return buf;
}

}  // namespace msm2host
