#include "host.h"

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

namespace msm2host {

namespace {

GVec g(const Vector3& v) { return {v.x, v.y, v.z}; }

Ped player() { return PLAYER::PLAYER_PED_ID(); }

void setRagdoll(Ped p, bool on) {
    PED::SET_PED_CAN_RAGDOLL(p, on);
    PED::SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT(p, on);
    PED::SET_PED_RAGDOLL_ON_COLLISION(p, false);
}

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

// Height above the ground at which GTA ragdolls a long fall before impact (8 native falls of 20-400 m, sessions
// voice1/voice2: 6.4-8.4 m at 18-34 m/s, least-squares fit, residuals within 0.6 m).
float gtaImpactHeight(float fallSpeed) { return 4.86f + 0.093f * fallSpeed; }

// GTA mode, mod enabled: while GTA's ped falls higher above the ground than GTA's own pre-impact ragdoll height its
// ragdoll is held off, so a trigger press always finds an animated fall pose to blend the swing from. This removes
// only GTA's early ragdoll of some 8-15 m drops (its fall task still screams); GTA's impact ragdoll and landing are
// untouched. The hold ends kHoldLead seconds of fall before that height: GTA decides once, and a hold released on
// the trigger frame itself cost the impact ragdoll (voice3 gta_drop_45m).
constexpr float kHoldLead = 0.1f;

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
    {{-0.0089f, 0.0073f, 0.0299f}, {0.1028f, 0.0f, 0.0271f}, {-0.0089f, 0.0071f, 0.0300f}},
    {{-0.0089f, 0.0073f, -0.0299f}, {0.1457f, -0.0024f, -0.0274f}, {-0.0089f, 0.0071f, -0.0300f}},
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
    return {at(kLocators[i][0]), at(kLocators[i][1]), at(kLocators[i][2]), {m.r[3].x, m.r[3].y, m.r[3].z}};
}

}  // namespace

void Host::init(const std::string& volumesPath, const std::string& ledgePathsPath, const std::string& tuningPath,
                const std::string& animGraphDir, const std::string& engineCacheDir, const std::string& iplActive,
                const std::string& msm2Dir) {
    g_hostMxcsr = simd::getcsr();
    world_.load(volumesPath);
    world_.loadCollision(engineCacheDir, iplActive);
    tuningPath_ = tuningPath;
    ledgePathsPath_ = ledgePathsPath;
    swingAnim_ = std::make_unique<GraphSwingAnim>(animGraphDir, msm2Dir, "peter");
    swingAnim_->checkBaked();
    web_ = std::make_unique<WebDrawer>(msm2Dir);
    wings_ = std::make_unique<WingsDrawer>(tuningPath.substr(0, tuningPath.find_last_of("/\\") + 1) + "webwings.tww");
    trav_ = makePorted(tuningPath, ledgePathsPath, *swingAnim_);
    trav_->webs().assets(web_->look(), world_);
    anim_.load(*swingAnim_);
}

void Host::restart() {
    if (active_) throw std::runtime_error("restart while traversal is active");
    trav_ = makePorted(tuningPath_, ledgePathsPath_, *swingAnim_);
    trav_->webs().assets(web_->look(), world_);
    swingAnim_->reset();
    endEase();
    cross_.reset();
    anim_.stop();
    cmdPrev_ = {};
    state_ = {};
    rtPrev_ = 1;
    airTime_ = 0;
    cameraIdle_ = 0;
    fallHold_ = false;
    airPrev_ = false;
    groundPrev_ = false;
    last_ = {};
}

namespace {
// Seconds the host's own entries stay off after Host::recover().
constexpr float kFatalPause = 3.0f;
// SET_PLAYER_CONTROL flags (eSetPlayerControlFlag): SPC_LEAVE_CAMERA_CONTROL_ON, SPC_ALLOW_PLAYER_DAMAGE,
// SPC_DONT_STOP_OTHER_CARS_AROUND_PLAYER, SPC_PREVENT_EVERYBODY_BACKOFF, SPC_ALLOW_PAD_SHAKE.
constexpr int kHostedControlFlags = 1 << 8 | 1 << 9 | 1 << 10 | 1 << 11 | 1 << 12;
}  // namespace

bool Host::covered(int p) const {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, true);
    return world_.covers(at.x, at.y);
}

void Host::streamMap(int p) {
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(p, true);
    world_.stream(at.x, at.y);
}

void Host::recover() {
    Ped p = player();
    if (active_) {
        last_.out.vel = state_.vel;
        exit("fatal");
    } else {
        // enter() freezes him, takes player control and turns ragdoll off before the traversal's enter
        ENTITY::FREEZE_ENTITY_POSITION(p, false);
        PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, kHostedControlFlags);
        setRagdoll(p, true);
    }
    restart();
    fatalPause_ = kFatalPause;
}

void Host::waterEntry(const char* state) {
    if (active_) {
        last_.out.vel = state_.vel;
        exit(state);
    }
    restart();
    water_ = true;
}

void Host::forceEnter(const float* velGta, const JumpSeed* jump, const float* perch, const SwingSeed* swing,
                      const WallRunSeed* wallRun) {
    if (active_) throw std::runtime_error("traversal already active");
    const Vector3 at = ENTITY::GET_ENTITY_COORDS(player(), true);
    world_.streamNow(at.x, at.y);
    if (!covered(player())) throw std::runtime_error("the ped is outside the map collision the host has (GtaWorld::covers)");
    enter(velGta, jump, perch, swing, wallRun);
}

GVec Host::perchPoint() const {
    return toGta(trav_->perchPoint(toMsm2(g(ENTITY::GET_ENTITY_COORDS(player(), true)))));
}

void Host::forceExit() {
    if (!active_) throw std::runtime_error("traversal not active");
    exit("command");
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
                 const WallRunSeed* wallRun) {
    Ped p = player();
    Seed s = seed(velGta);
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
    fallHold_ = false;
    handBackRelease_ = false;  // the traversal's clips replace a held one still waiting to play
    setRagdoll(p, false);
    // The hosted ped is frozen (kinematic, collision kept): GTA's physics neither pushes him off the commanded position
    // (collision on and dynamic: 0.5-1.3 m on 342 of 606 hosted rows of corners_turns_perch, hp-20261006-032647) nor
    // starts its fall task under the hosted air states, whose landing and stumble then ran on after the hand-back
    // (task 422/423 from the first hosted jump; GTA fell 59 rows after corners_turns' second hand-back). exit() thaws him.
    ENTITY::FREEZE_ENTITY_POSITION(p, true);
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
    voice_.entered(p);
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

void Host::exit(const char* why) {
    Ped p = player();
    ENTITY::FREEZE_ENTITY_POSITION(p, false);
    PLAYER::SET_PLAYER_CONTROL(PLAYER::PLAYER_ID(), true, kHostedControlFlags);
    setRagdoll(p, true);
    voice_.exited(p);
    const bool grounded = std::string(why) == "grounded";
    // GTA's fall task runs through the hosted air time (IS_PED_FALLING at the hand-back) and plays its high-fall
    // landing, lying down and getting up, once the land clip ends (demo30 4130-4250); the IMMEDIATELY variant ends
    // it (land2-20261002-135753, upright 2.5 s). After a hosted landing GTA is not falling, and clearing would drop
    // the held landing clip the same frame (airmelee1-20261005-183548 corners_turns 4929: not playing, Trevor upright).
    if (grounded && PED::IS_PED_FALLING(p)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(p);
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
    if (grounded && last_.out.anim.move != Move::Ground) {
        anim_.land();
    } else if (grounded) {
        // A landing becomes GTA's walk, run or sprint at the carried velocity (GOAL "Mode switch"): GTA's motion state
        // nearest the hero's horizontal speed (Trevor: walk 1.85, run 4.65, sprint 6.39 m/s, docs/log/gta-re.md), with
        // the graph's last pose held over it and blended out from the next frame.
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
    // Charged Idle borrowed the ground input stream. Keep its held-button history on hand-back to GTA.
    groundPrev_ = last_.out.anim.move == Move::Ground && (grounded || std::string(why) == "cancelled");
    active_ = false;
    rtPrev_ = 1;
    ++exits_;
    lastExit_ = why;
}

void Host::webFrame(int p, WebRopes& webs, const Mat4& camera, float fov, float dt, bool wings) {
    WebRopes::Hand hands[2];
    for (int i = 0; i < 2; ++i) hands[i] = handLocators(p, i, *swingAnim_, last_.out.actor);
    GameMxcsr game;
    webs.update(hands, dt);
    const WebView view = MakeWebView(camera, fov, GRAPHICS::GET_ASPECT_RATIO(false));
    // The wings' pieces come out of the same per-frame DRAW_POLY budget as the web lines (webmesh.h kWebTriBudget).
    const uint32_t wingTris = wings ? wings_->draw(p, toGta(view.eye)) : 0;
    last_.wingsTris = wingTris;
    last_.wingsCentre = wings ? wings_->centre() : GVec{};
    web_->draw(webs, view, kWebTriBudget - wingTris);
    websDrawn_ = true;
}

void Host::handedBackWebs(int p, float dt) {
    const GVec at = g(ENTITY::GET_ENTITY_COORDS(p, true)), v = g(ENTITY::GET_ENTITY_VELOCITY(p));
    WebRopes* webs;
    {
        GameMxcsr game;
        webs = trav_->handedBack(dt, toMsm2(at), toMsm2({v.x * dt, v.y * dt, v.z * dt}));
    }
    if (webs) webFrame(p, *webs, renderedCamera(), CAMERA::GET_FINAL_RENDERED_CAM_FOV(), dt, false);
}

void Host::tick() {
    last_.cameraWritten = false;
    websDrawn_ = false;
    applyInjection();
    cross_.frame();
    Ped p = player();
    const float frameTime = MISC::GET_FRAME_TIME();
    const int frameCount = MISC::GET_FRAME_COUNT();
    const float dt = padScriptDt(frameCount, clock_.step(frameTime));
    const double inputDt = padScriptInputDt(frameCount, frameTime);
    if (easeCam_ && (easeLeft_ -= frameTime) <= 0) endEase();
    bool dead = ENTITY::IS_ENTITY_DEAD(p, false);
    if (PED::GET_PED_PARACHUTE_STATE(p) == -1) {
        pack_[0] = PED::GET_PED_DRAWABLE_VARIATION(p, kPackComponent);
        pack_[1] = PED::GET_PED_TEXTURE_VARIATION(p, kPackComponent);
        pack_[2] = PED::GET_PED_PALETTE_VARIATION(p, kPackComponent);
    } else if (enabled && PED::GET_PED_DRAWABLE_VARIATION(p, kPackComponent) != pack_[0]) {
        PED::SET_PED_COMPONENT_VARIATION(p, kPackComponent, pack_[0], pack_[1], pack_[2]);
    }
    bool freefall = PED::IS_PED_IN_PARACHUTE_FREE_FALL(p);
    bool onFoot = (PED::IS_PED_ON_FOOT(p) || freefall) && !dead;
    if (water_ && !ENTITY::IS_ENTITY_IN_WATER(p)) water_ = false;
    // Outside the map collision the host has (GtaWorld::covers) the traversal has no world: there the ped and
    // all his buttons are GTA's.
    streamMap(p);
    const bool inside = covered(p);
    if (enabled && onFoot && inside) {
        // LT is MSM2's aim (zip, point launch chord with RT), not GTA's free aim
        PAD::DISABLE_CONTROL_ACTION(0, kInputAim, true);
        PAD::DISABLE_CONTROL_ACTION(0, kInputAttack, true);
        PAD::DISABLE_CONTROL_ACTION(0, kInputJump, true);
        for (int a : kMelee) PAD::DISABLE_CONTROL_ACTION(0, a, true);
    }
    Pad pad = readPad();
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
        throw std::runtime_error("the hand-back's held clip did not start playing");
    }
    if (!active_) {
        bool airborne = PED::IS_PED_FALLING(p) || ENTITY::IS_ENTITY_IN_AIR(p) || freefall;
        airTime_ = airborne ? airTime_ + frameTime : 0;
        float height = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p);
        GVec vel = g(ENTITY::GET_ENTITY_VELOCITY(p));
        float fallSpeed = std::fmax(0.0f, -vel.z);
        bool hold = enabled && inside && airborne && height > gtaImpactHeight(fallSpeed) + fallSpeed * kHoldLead;
        if (hold != fallHold_) PED::SET_PED_CAN_RAGDOLL(p, !hold);
        fallHold_ = hold;
        if (enabled) {
            GVec pos = g(ENTITY::GET_ENTITY_COORDS(p, true));
            voice_.frame(p, {pos.z, vel.z, height, airborne, false, airPrev_ && !airborne, false, freefall});
        } else {
            voice_.idle(p);
        }
        airPrev_ = airborne;
        // A character switch is GTA's: it places and moves the peds (sbslaunch5: fall momentum at its cap after the
        // boot's switch), and the first ground frame after it starts over.
        if (fatalPause_ > 0) fatalPause_ -= frameTime;
        // In water GTA swims: MSM2's hero would be in HeroStateSwim, which the host does not run.
        bool ready = enabled && onFoot && !PED::IS_PED_RAGDOLL(p) && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() &&
                     fatalPause_ <= 0 && inside && !water_ && !PED::IS_PED_SWIMMING(p);
        bool press = pad.rt > 0.12f && rtPrev_ <= 0.12f;
        rtPrev_ = pad.rt;
        // On the ground MSM2's ground states decide (A jumps; RT alone stays GTA's); in the air an RT press enters.
        bool ground = ready && !airborne && ownEntry;
        if (ground) {
            Seed s = seed(nullptr);
            world_.beginFrame(s.pos, 150.0f, p);
            bool jump = false;
            try {
                GameMxcsr game;
                jump = trav_->ground(!groundPrev_, dt, inputDt, pad, s, world_);
            } catch (const WaterEntry& w) {
                waterEntry(w.state);
            }
            if (jump) enter(nullptr);
        } else if (ready && press && ownEntry) {
            enter(nullptr);
        }
        groundPrev_ = ground && !active_;
        if (!active_) {
            handedBackWebs(p, dt);
            return;
        }
    }
    if (dead || PED::IS_PED_IN_ANY_VEHICLE(p, true)) {
        exit("not_on_foot");
        handedBackWebs(p, dt);
        return;
    }
    // The traversal carried him to the edge of the covered area: GTA takes the ped where he is, with his velocity
    // (on the ground its on-foot task, in the air its fall).
    if (!inside) {
        exit("uncovered");
        notice = "Left the swing area (downtown Los Santos): GTA has control until you are back inside.";
        handedBackWebs(p, dt);
        return;
    }

    PAD::DISABLE_ALL_CONTROL_ACTIONS(0);
    // GTA keeps shaking the pad for its own idea of the ped (falls, landings, impacts) while MSM2 moves him; MSM2's
    // rumble is not ported (STAND-IN), so the pad stays still during traversal.
    PAD::STOP_CONTROL_SHAKE(0);
    Observed obs = state_;
    obs.hostGround = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p) - kPedOrigin;
    {
        GVec now = g(ENTITY::GET_ENTITY_COORDS(p, true)), want = toGta(obs.pos);
        last_.drift = {now.x - want.x, now.y - want.y, now.z - want.z};
    }
    world_.beginFrame(obs.pos, 150.0f, p);
    Output o;
    try {
        GameMxcsr game;
        o = trav_->step(dt, inputDt, pad, obs, world_);
        // The first hosted frame has no evaluated pose yet (frameStart moves the next pose in): evaluate the class at
        // its clock, as tse_game does, for the web hands' igLoc_*_webEnd.
        if (!swingAnim_->initializePose()) throw std::runtime_error("hosted frame without a layer-0 pose source");
    } catch (const WaterEntry& w) {
        waterEntry(w.state);
        return;
    }
    last_.out = o;
    cross_.tick(cmdPrev_, toGta(o.pos), world_.pushes());
    clips_.ped = p;
    if (anim_.load(*swingAnim_)) anim_.update(o.anim, *swingAnim_);
    {
        GVec pos = toGta(obs.pos), vel = toGta(o.vel);
        float height = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p);
        // The fall ends on the ground at the hand-back or in a hosted ground (landing) state.
        const bool landed = o.grounded || o.anim.move == Move::Ground;
        voice_.frame(p, {pos.z, vel.z, height, o.freeFall && !o.grounded, o.line, landed, true, false});
        voice_.nearMiss(p, &pos.x, &vel.x, world_.vehicles(), cross_.touching());
    }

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

    GVec cp = toGta(row(o.camera, 3));
    GVec cr = camRotation(toGta(row(o.camera, 2)), toGta(row(o.camera, 1)));
    CAMERA::SET_CAM_COORD(cam_, cp.x, cp.y, cp.z);
    CAMERA::SET_CAM_ROT(cam_, cr.x, cr.y, cr.z, 2);
    CAMERA::SET_CAM_FOV(cam_, o.cameraFov);
    last_.cameraWritten = true;

    webFrame(p, *o.webs, o.camera, o.cameraFov, dt, o.wings);
    airPrev_ = !o.grounded;
    if (o.grounded) exit("grounded");
    else if (o.cancelled) exit("cancelled");
}

void Host::endEase() {
    if (!easeCam_) return;
    CAMERA::DESTROY_CAM(easeCam_, false);
    easeCam_ = 0;
}

void Host::shutdown() {
    if (active_) exit("shutdown");
    endEase();
}

std::string Host::status() const {
    char buf[1400];
    const Output& o = last_.out;
    GVec a = toGta(o.lineAnchor);
    const PerchLock pl = perchLock();
    snprintf(buf, sizeof buf,
             "enabled=%d active=%d cover=%.0f,%.0f,%.0f,%.0f traversal=%s state=%s enters=%d exits=%d last_exit=%s line=%d anchor=%.3f,%.3f,%.3f "
             "rt=%.3f lt=%.3f lx=%.3f ly=%.3f buttons=0x%04X perch_lock=%d perch_lock_ready=%d perch_found=%d perch_count=%u volumes=%zu vehicles=%zu impulses=%d impulse_vehicle=%d "
             "impulse=%.1f,%.1f,%.1f impulse_at=%.2f,%.2f,%.2f %s %s %s",
             enabled, active_, world_.cover()[0], world_.cover()[1], world_.cover()[2], world_.cover()[3], trav_->name(), active_ ? o.state : "gta", enters_, exits_, lastExit_.c_str(), o.line,
             a.x, a.y, a.z, last_.pad.rt, last_.pad.lt, last_.pad.lx, last_.pad.ly, last_.pad.buttons, pl.lock,
             pl.lockReady, pl.found, pl.count, world_.staticCount(),
             world_.vehicleCount(), cross_.impulses, cross_.lastVehicle, cross_.lastImpulse.x, cross_.lastImpulse.y,
             cross_.lastImpulse.z, cross_.lastOffset.x, cross_.lastOffset.y, cross_.lastOffset.z,
             anim_.status().c_str(), clips_.status().c_str(), voice_.status().c_str());
    return buf;
}

}  // namespace msm2host
