#include "host.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <windows.h>

#include "bonehook.h"
#include "bones.h"
#include "coords.h"
#include "gta_camera.h"
#include "input.h"
#include "mxcsr.h"
#include "natives.h"
#include "padscript.h"
#include "shv.h"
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

WebRopes::Hand handLocators(Ped p, int i) {
    const int bone = i ? 57005 : 18905;  // SKEL_R_Hand, SKEL_L_Hand
    auto at = [&](const float* l) { return toMsm2(g(PED::GET_PED_BONE_COORDS(p, bone, l[0], l[1], l[2]))); };
    return {at(kLocators[i][0]), at(kLocators[i][1]), at(kLocators[i][2])};
}

// The crawl's IK of this frame as Trevor's bone targets (bones.h), in the ped's frame as this frame sets it (origin
// o.pos; axes right = front x up, front, up: entityQuaternion's).
BoneTargets boneTargets(const Output& o) {
    BoneTargets t;
    t.mask = o.limbMask;
    if (!t.mask) return t;
    const GVec u = toGta(o.up), f = toGta(o.front), at = toGta(o.pos);
    const GVec r = {f.y * u.z - f.z * u.y, f.z * u.x - f.x * u.z, f.x * u.y - f.y * u.x};
    auto local = [&](GVec v) {
        return Vec3{v.x * r.x + v.y * r.y + v.z * r.z, v.x * f.x + v.y * f.y + v.z * f.z, v.x * u.x + v.y * u.y + v.z * u.z};
    };
    auto dir = [&](Vec3 d) { return local(toGta(d)); };
    auto point = [&](Vec3 p) {
        const GVec q = toGta(p);
        return local({q.x - at.x, q.y - at.y, q.z - at.z});
    };
    auto rows = [&](const Mat4& m) { return Mat3{{dir(row(m, 0)), dir(row(m, 1)), dir(row(m, 2))}}; };
    for (int c = 0; c < 4; ++c) {
        if (!(t.mask >> c & 1)) continue;
        const LimbIk& l = o.limbs[c];
        LimbTarget& lt = t.limb[c];
        // The solve's turn of the end joint in the ped's frame: solved rows = rows * turn.
        const Mat3 e = msm2::Inverse(rows(l.end)), s = rows(l.endSolved);
        for (int i = 0; i < 3; ++i)
            lt.turn.r[i] = {e.r[i].x * s.r[0].x + e.r[i].y * s.r[1].x + e.r[i].z * s.r[2].x,
                            e.r[i].x * s.r[0].y + e.r[i].y * s.r[1].y + e.r[i].z * s.r[2].y,
                            e.r[i].x * s.r[0].z + e.r[i].y * s.r[1].z + e.r[i].z * s.r[2].z};
        lt.shift = dir(row(l.endSolved, 3) - row(l.end, 3));
        lt.weight = l.weight;
        lt.flags = l.flags;
        lt.contact = l.contact && std::isfinite(l.fingerHeight);
        if (lt.contact) {
            lt.planePoint = point(l.contactPos);
            lt.planeNormal = dir(l.contactNormal);
            lt.fingerHeight = l.fingerHeight * kRetargetScale;
        }
    }
    return t;
}

}  // namespace

void Host::init(const std::string& volumesPath, const std::string& tuningPath, const std::string& animGraphDir,
                const std::string& engineCacheDir, const std::string& iplActive, const std::string& msm2Dir) {
    g_hostMxcsr = simd::getcsr();
    world_.load(volumesPath);
    world_.loadCollision(engineCacheDir, iplActive);
    tuningPath_ = tuningPath;
    swingAnim_ = std::make_unique<GraphSwingAnim>(animGraphDir, msm2Dir, "peter");
    web_ = std::make_unique<WebDrawer>(msm2Dir);
    trav_ = makePorted(tuningPath, *swingAnim_);
    trav_->webs().assets(web_->look(), world_);
    anim_.load(*swingAnim_);
    // Trevor's IK rig: anim/ik_rig.py's data/anim/ik/trevor.tsik, beside the graph directory.
    bonehook::install(animGraphDir + "\\..\\ik\\trevor.tsik");
}

void Host::restart() {
    if (active_) throw std::runtime_error("restart while traversal is active");
    trav_ = makePorted(tuningPath_, *swingAnim_);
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

void Host::forceEnter(const float* velGta, const JumpSeed* jump, const float* perch, const SwingSeed* swing,
                      const WallRunSeed* wallRun) {
    if (active_) throw std::runtime_error("traversal already active");
    enter(velGta, jump, perch, swing, wallRun);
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
    setRagdoll(p, false);
    // GTA's tasks keep driving the ped and override SET_ENTITY_VELOCITY: the skydive task, the fall task once it
    // has taken the high-fall branch (drops of 8-15 m, 0.2 s in; voice3 legion_short), and on the ground the on-foot
    // task's horizontal velocity (demo13 street: the jump rose, x/y stayed). The clips blend over the pose.
    TASK::CLEAR_PED_TASKS(p);
    // The first step's vehicle contact compares the ped's velocity with cmdPrev_.
    if (velGta) ENTITY::SET_ENTITY_VELOCITY(p, velGta[0], velGta[1], velGta[2]);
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
    setRagdoll(p, true);
    voice_.exited(p);
    const bool grounded = std::string(why) == "grounded";
    // GTA's fall task runs through the hosted air time (IS_PED_FALLING at the hand-back) and plays its high-fall
    // landing, lying down and getting up, once the land clip ends (demo30 4130-4250); the IMMEDIATELY variant ends
    // it (land2-20261002-135753, upright 2.5 s).
    if (grounded) TASK::CLEAR_PED_TASKS_IMMEDIATELY(p);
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

void Host::tick() {
    last_.cameraWritten = false;
    applyInjection();
    cross_.frame();
    Ped p = player();
    // The ped's bone targets for GTA's next composes: the crawl's IK while hosted, none otherwise.
    struct Bones {
        Ped ped;
        BoneTargets t;
        ~Bones() { bonehook::publish(shv::getScriptHandleBaseAddress(ped), t); }
    } bones{p, {}};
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
    if (enabled && onFoot) {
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

    if (handBackRelease_) {
        anim_.release();
        handBackRelease_ = false;
    }
    if (!active_) {
        bool airborne = PED::IS_PED_FALLING(p) || ENTITY::IS_ENTITY_IN_AIR(p) || freefall;
        airTime_ = airborne ? airTime_ + frameTime : 0;
        float height = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p);
        GVec vel = g(ENTITY::GET_ENTITY_VELOCITY(p));
        float fallSpeed = std::fmax(0.0f, -vel.z);
        bool hold = enabled && airborne && height > gtaImpactHeight(fallSpeed) + fallSpeed * kHoldLead;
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
        bool ready = enabled && onFoot && !PED::IS_PED_RAGDOLL(p) && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
        bool press = pad.rt > 0.12f && rtPrev_ <= 0.12f;
        rtPrev_ = pad.rt;
        // On the ground MSM2's ground states decide (A jumps; RT alone stays GTA's); in the air an RT press enters.
        bool ground = ready && !airborne && ownEntry;
        if (ground) {
            Seed s = seed(nullptr);
            world_.beginFrame(s.pos, 150.0f, p);
            bool jump;
            {
                GameMxcsr game;
                jump = trav_->ground(!groundPrev_, dt, inputDt, pad, s, world_);
            }
            if (jump) enter(nullptr);
        } else if (ready && press && ownEntry) {
            enter(nullptr);
        }
        groundPrev_ = ground && !active_;
        if (!active_) return;
    }
    if (dead || PED::IS_PED_IN_ANY_VEHICLE(p, true)) {
        exit("not_on_foot");
        return;
    }

    PAD::DISABLE_ALL_CONTROL_ACTIONS(0);
    const Observed obs = state_;
    {
        GVec now = g(ENTITY::GET_ENTITY_COORDS(p, true)), want = toGta(obs.pos);
        last_.drift = {now.x - want.x, now.y - want.y, now.z - want.z};
    }
    world_.beginFrame(obs.pos, 150.0f, p);
    cross_.tick(p, cmdPrev_, g(ENTITY::GET_ENTITY_VELOCITY(p)), world_.vehicles());
    Output o;
    {
        GameMxcsr game;
        o = trav_->step(dt, inputDt, pad, obs, world_);
    }
    last_.out = o;
    clips_.ped = p;
    if (anim_.load(*swingAnim_)) anim_.update(o.anim, *swingAnim_);
    {
        GVec pos = toGta(obs.pos), vel = toGta(o.vel);
        float height = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p);
        // The fall ends on the ground at the hand-back or in a hosted ground (landing) state.
        const bool landed = o.grounded || o.anim.move == Move::Ground;
        voice_.frame(p, {pos.z, vel.z, height, o.freeFall && !o.grounded, o.line, landed, true, false});
        voice_.nearMiss(p, &pos.x, &vel.x, world_.vehicles());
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
    bones.t = boneTargets(o);
    if (bones.t.mask) {
        // The finger bones of the ped the host drives (Trevor; looked up again after a model change).
        const Hash model = ENTITY::GET_ENTITY_MODEL(p);
        if (model != fingerModel_) {
            for (int h = 0; h < 2; ++h)
                for (int k = 0; k < 15; ++k)
                    if ((fingers_[h][k] = PED::GET_PED_BONE_INDEX(p, kFingerJoints[h][k].tag)) < 0)
                        throw std::runtime_error("the ped has no bone " + std::to_string(kFingerJoints[h][k].tag));
            fingerModel_ = model;
        }
        std::memcpy(bones.t.fingers, fingers_, sizeof fingers_);
    }

    GVec cp = toGta(row(o.camera, 3));
    GVec cr = camRotation(toGta(row(o.camera, 2)), toGta(row(o.camera, 1)));
    CAMERA::SET_CAM_COORD(cam_, cp.x, cp.y, cp.z);
    CAMERA::SET_CAM_ROT(cam_, cr.x, cr.y, cr.z, 2);
    CAMERA::SET_CAM_FOV(cam_, o.cameraFov);
    last_.cameraWritten = true;

    WebRopes::Hand hands[2];
    for (int i = 0; i < 2; ++i) hands[i] = handLocators(p, i);
    {
        GameMxcsr game;
        o.webs->update(hands, dt);
        web_->draw(*o.webs, MakeWebView(o.camera, o.cameraFov, GRAPHICS::GET_ASPECT_RATIO(false)));
    }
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
    bonehook::uninstall();
}

std::string Host::status() const {
    char buf[1400];
    const Output& o = last_.out;
    GVec a = toGta(o.lineAnchor);
    const PerchLock pl = perchLock();
    snprintf(buf, sizeof buf,
             "enabled=%d active=%d traversal=%s state=%s enters=%d exits=%d last_exit=%s line=%d anchor=%.3f,%.3f,%.3f "
             "rt=%.3f lt=%.3f lx=%.3f ly=%.3f buttons=0x%04X perch_lock=%d perch_lock_ready=%d perch_found=%d perch_count=%u volumes=%zu vehicles=%zu impulses=%d impulse_vehicle=%d "
             "impulse=%.1f,%.1f,%.1f impulse_at=%.2f,%.2f,%.2f %s %s %s",
             enabled, active_, trav_->name(), active_ ? o.state : "gta", enters_, exits_, lastExit_.c_str(), o.line,
             a.x, a.y, a.z, last_.pad.rt, last_.pad.lt, last_.pad.lx, last_.pad.ly, last_.pad.buttons, pl.lock,
             pl.lockReady, pl.found, pl.count, world_.staticCount(),
             world_.vehicleCount(), cross_.impulses, cross_.lastVehicle, cross_.lastImpulse.x, cross_.lastImpulse.y,
             cross_.lastImpulse.z, cross_.lastOffset.x, cross_.lastOffset.y, cross_.lastOffset.z,
             anim_.status().c_str(), clips_.status().c_str(), voice_.status().c_str());
    return buf;
}

}  // namespace msm2host
