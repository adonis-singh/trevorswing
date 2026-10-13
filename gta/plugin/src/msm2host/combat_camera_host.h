// MSM2's combat camera in the host (docs/re/combat-camera.md section 7): what the selection needs of the install, and HostCombatCamera, the camera
// manager's side of the combat camera: the enemies weighed (0x105ba80), the selection (0x1065590), the request's blend through the camera system's node
// blend, the mover built by its constructor, init and enter (msm2/combat_enter.h) and stepped by its ported frame (msm2/combat_camera.h) with the
// context blender (msm2/combat_context_blender.h) and the install's configs, and the two requests that switch between the cameras (msm2/combat_request.h:
// 0x105eb60 / 0x105f0e0), which give the blend's time, type and flags. Behind a switch that is off (msm2host::g_combatCamera).
#pragma once
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

#include "combat_camera.h"
#include "msm2/assets.h"
#include "msm2/camera.h"
#include "msm2/camera_blend.h"
#include "msm2/combat_camera.h"
#include "msm2/combat_context_blender.h"
#include "msm2/combat_enter.h"
#include "msm2/combat_request.h"
#include "msm2/combat_selection.h"
#include "traversal.h"

namespace msm2host {
namespace cc = msm2::combatcam;

// CombatCameraConfig.Activation from the install; a field the asset leaves out keeps the class default (msm2::combatcam::Activation's initializers).
inline msm2::combatcam::Activation LoadCombatCameraActivation(const msm2::assets::Archives& archives, const char* path = "configs/camera/camera_standard_combat.config") {
    using msm2::assets::ConfigNode;
    const auto config = msm2::assets::LoadConfig(archives, path);
    const auto number = [](const ConfigNode* n, const char* name, float* out) {
        if (const ConfigNode* f = n ? n->find(name) : nullptr) *out = f->f32();
    };
    msm2::combatcam::Activation a;
    if (const ConfigNode* n = config.content.find("Activation")) {
        number(n->find("CombatCameraOff"), "PerEnemyMinDist", &a.off.perEnemyMin), number(n->find("CombatCameraOff"), "PerEnemyMaxDist", &a.off.perEnemyMax);
        number(n->find("CombatCameraAlreadyOn"), "PerEnemyMinDist", &a.alreadyOn.perEnemyMin);
        number(n->find("CombatCameraAlreadyOn"), "PerEnemyMaxDist", &a.alreadyOn.perEnemyMax);
        number(n, "ActivationThreshold", &a.threshold), number(n, "DeactivationDelaySecs", &a.deactivationDelay);
    }
    return a;
}

// ---- the hosted combat camera -------------------------------------------------------------------------------------------------------------------------
// What the hosted mover reads of the fight that is not a port yet, and the fight's own answers. Each STAND-IN is for the function named with it, behind
// this one interface so that a port replaces it without the host changing (docs/log/claude-camhost.md, round two, has the list).
struct CombatMoverInputs {
    virtual ~CombatMoverInputs() = default;
    struct Source {
        int entity = 0;          // the host's ped
        msm2::Vec3 position{};   // its feet
        bool rider = false;      // in or on a vehicle (MSM2's RidableRider: counted, not listed)
        bool seen = false;       // [ours] the hero has a clear line to it (MSM2: the hero's ranged target collider's slot for it)
    };
    // [ours] The actors the source list's filler is handed (MSM2: a deferred actor query's result, 0x36ac620): the camera manager's enemy list, nearest
    // first.
    virtual void Sources(std::vector<Source>& out) = 0;
    // STAND-IN for the three components 0x9975b0 asks for a main target (the lock +0x1010, the framer +0xff8, the attack component +0x1000): the ped
    // the hero's last started melee move aims at, 0 for none.
    virtual int MainTarget() = 0;
    // STAND-IN for the main target's place 0x9952d0 (a source's own place is 0x378800: the ped's feet, the same answer here).
    virtual msm2::Vec3 Place(int entity) = 0;
    // STAND-IN for FollowCameraMover's 0x9999c0 / 0x999a50 on the combat mover's image (the stick's turn with the combat camera's own CameraStickConfig,
    // and the camera actor's auto-rotation component 0xae76690, which is not read): the change of yaw and pitch (rad) this frame.
    virtual void Turn(float dt, float* yaw, float* pitch) = 0;
    // STAND-IN for the camera collision 0x334ae60 (CameraCollision_Update on the combat camera actor's component 0xc200a60): how much of the boom from
    // `from` along `offset` is free, 0 .. 1.
    virtual float Free(const msm2::Vec3& from, const msm2::Vec3& offset) = 0;
};

// One frame's inputs of the host object: what the selection, the weigh and the mover read of the hosted hero. [ours] marks an answer that is the host's.
struct CombatCameraIn {
    float dt = 0;
    double now = 0;                 // the game clock 0xc10e6e0 (never within a second of 0: a built mover's and blender's clocks are 0, "long ago")
    uint32_t frame = 0;             // the frame number 0xc10e6f4
    msm2::Mat4 hero{};              // the hero's matrix: rows right, up, forward, position (the feet)
    msm2::Vec3 heroVelocity{};      // m/s
    // The hero's WAMUserStateFlags (HeroWAMUser +0xec, [cache+0x1f0]) the blender's base context goes by (0x9d1e80: 0xfb94e0 with 2, 8, 0x400, 0x200)
    // and the y of his mover's velocity ([cache+0xf8] vf16). Without kOnGround the blender never puts Ground on and the mover reads an empty context.
    bool onGround = false, nearGround = false, perch = false, beam = false;
    float moverVelocityY = 0;
    bool groundFound = false;       // [ours] the hero's ground probe 0xc22b320: a floor under the hero (the host World's ray straight down)
    float groundY = 0;
    uint32_t macro = 0;             // the hero's macro flags
    uint32_t stateClasses = 0;      // msm2::combatcam::kState* of the hosted move [ours: the mapping, in ported.cpp]
    float timeInState = 0;
    float stickIdle = 0;            // seconds since the player turned the camera (the hero's component 0xb1eff90 +0x128)
    const std::vector<WorldEnemy>* enemies = nullptr;  // [ours] the manager's enemy list (+0x1320): the peds in the fight with the hero (ported.cpp)
    msm2::camera::CameraNode follow{};  // the follow camera's node this frame: its matrix and lens
    msm2::Vec3 pivotBase{};         // [ours] the camera actor's component 0xc1fe940 (+0x48): the follow camera's own target blender's place, for both cameras
};
struct CombatCameraOut {
    bool shown = false;             // the combat camera (or the blend into it) is the view
    msm2::Mat4 view{};
    float fov = 0;                  // the lens, radians, as HostCamera::viewFov
    bool toFollow = false;          // HostCombatCamera::request: the follow camera was asked for this frame: HostCamera::activateFrom(last, 0, blendTime), before its frame
    msm2::camera::CameraNode last{};
    // The request 0x105f0e0 built (msm2/combat_request.h): the blend's time (s; already 0.75 for the selection's -1, already 0 for a cut), type and flags.
    // NOT YET USED by the follow camera's blend: HostCamera::push (camera.cpp) builds it with type 0 and the flags from the time, for the hand-back from
    // an external camera; MSM2's blend back from the combat camera is type 1 (docs/log/claude-camhost.md round six).
    float blendTime = 0;
    uint32_t blendType = 0, blendFlags = 0;
};

// [ours, for tests] What the host did, for tests/host/combat_camera_host.cpp, which reaches the host object only through the traversal: `pastLimit` sets the
// combat mover's past-limit byte (+0x1079, msm2::combatcam::kPastLimit) when the follow camera is asked for (MSM2's is the collision scale above its limit,
// which the host never has: Solve is given a limit of 1e9); with `record` on, each blend the host starts is appended to `switches`.
struct CombatCameraTestSeam {
    struct Switch {
        uint32_t camera;  // the handle asked for (HostCombatCamera::kFollow / kCombat)
        float time;       // the blend the host started: seconds, type and flags
        uint32_t type, flags;
    };
    bool pastLimit = false, record = false;
    std::vector<Switch> switches;
    std::vector<Switch> followBlends;  // what the follow camera's own blend node got at each hand-back (ported.cpp, after its system update)
};
inline CombatCameraTestSeam g_combatCameraTest;

class HostCombatCamera {
public:
    static constexpr uint32_t kFollow = 1, kCombat = 2;  // the two cameras' handles (the manager's +0x1a8 / +0x1ac)

    explicit HostCombatCamera(const msm2::assets::Archives& archives)
        : activation_(LoadCombatCameraActivation(archives)), config_(LoadCombatCameraConfig(archives)), fit_(LoadCombatCameraFitEntries(archives)),
          blenderConfig_(LoadCombatCameraContextBlenderConfig(archives)), blender_(cc::kBlenderSize, 0), noBlender_(cc::kBlenderSize, 0) {
        wr<uint32_t>(owner_, cc::kOwnerSlot, kSystemSlot);
        const auto config = msm2::assets::LoadConfig(archives, "configs/camera/camera_standard_combat.config");
        const auto number = [&](const char* group, const char* name, float* out) {
            const msm2::assets::ConfigNode* n = group ? config.content.find(group) : &config.content;
            if (const msm2::assets::ConfigNode* f = n ? n->find(name) : nullptr) *out = f->f32();
        };
        number(nullptr, "ManualPitchMin", &pitchMin_), number(nullptr, "ManualPitchMax", &pitchMax_);
        number("PostStickInput", "NoTurnUnlessHighPriorityResponse", &noTurnTime_);
        reset();
    }

    // The traversal starts (or the switch goes off): the follow camera is the hero's, nothing blends, the mover is built again at the next enter.
    void reset() {
        cm_ = cc::SelectState{};
        cm_.follow = kFollow, cm_.combat = kCombat, cm_.chosen = kFollow;
        active_ = kFollow;
        built_ = blending_ = false;
        combatRequested_ = false;
        leftAt_ = -1e9;
        targets_.clear();
    }
    bool active() const { return active_ == kCombat; }
    const cc::SelectState& manager() const { return cm_; }
    const uint8_t* mover() const { return mover_; }
    float blendDuration() const { return blending_ ? blend_.duration : 0.0f; }

    // The manager's update, first half: the batch update's wanted byte, the selection and the request it makes (the camera system's apply of a request for the
    // follow camera, 0x35df670 -> 0x2986790, is a push that runs right here: the traversal's HostCamera::activateFrom, on `toFollow`, BEFORE the follow camera's
    // frame, as MSM2's cm_select comes before the follow mover's vf14 on the same frame). The request for the combat camera is kept for frame(): its enter reads
    // the follow camera's node of this frame.
    CombatCameraOut request(const CombatCameraIn& in) {
        CombatCameraOut out;
        const msm2::Vec3 heroPos = xyz(in.hero.r[3]);
        // 0x105ba80, the manager's batch update: the wanted byte from the enemies near the hero.
        std::vector<cc::ActivationEnemy> list;
        for (const WorldEnemy& e : *in.enemies) {
            if (list.size() == 64) break;
            cc::ActivationEnemy a;
            a.present = a.placed = true, a.rider = e.rider, a.position = e.pos;
            a.slot = uint16_t(e.entity >> 20), a.serial = uint32_t(e.entity);
            list.push_back(a);
        }
        cc::ActivationIn weigh;
        weigh.combatActive = active_ == kCombat;
        const msm2::Vec3 flat{in.heroVelocity.x, 0.0f, in.heroVelocity.z};
        weigh.speed = std::sqrt(flat.x * flat.x + flat.z * flat.z);  // [ours] vf27 of [cache+0xf0] is not identified: the hero's flat speed and its direction
        weigh.direction = weigh.speed > 0.0f ? msm2::Vec3{flat.x / weigh.speed, 0.0f, flat.z / weigh.speed} : msm2::Vec3{};
        weigh.hero = heroPos, weigh.enemies = list.data(), weigh.count = int(list.size());
        cm_.wanted = cc::ActivationWeigh(activation_, weigh).wanted;

        // 0x1065590, the selection. [ours] no camera volume, no pre-rotate, no script's camera, no far component, the hero's byte +0x76f clear, the
        // CombatCameraManager's mode 0 (no pivot blend), the debug words as the image has them.
        cc::SelectIn s;
        s.dt = in.dt, s.clock = in.now;
        s.current = s.owned = active_;
        s.macro = in.macro;
        s.hasState = true, s.stateClasses = in.stateClasses, s.timeInState = in.timeInState;
        s.blenderHolds = built_ && cc::BlenderHoldsCamera(blender_.data());
        s.blenderLayer4 = built_ && cc::BlenderLayerOn(blender_.data(), 4);
        s.debugMode = 1;
        s.deactivationDelay = activation_.deactivationDelay;
        const cc::SelectOut asked = cc::Select(cm_, s);
        Requests env(this);
        combatAsked_ = -1.0f;
        if (asked.request == cc::SelectOut::kCombat) {
            // 0x105eb60 runs in frame() (its enter needs the follow camera's node of this frame).
            combatAsked_ = asked.blendTime;
            combatRequested_ = true;
        } else if (asked.request == cc::SelectOut::kFollow) {
            // 0x105f0e0 in mode 0 (the selection's). The camera system's apply of a request for the follow camera is the traversal's HostCamera::activateFrom
            // (ported.cpp), so ApplyCamera only keeps the request for `out`: 0.75 s for -1, type 1 and a cut when the combat mover is past its limit.
            followRequest_ = {};
            if (g_combatCameraTest.pastLimit) mover_[cc::kPastLimit] = 1;
            cc::RequestFollow(manager(), asked.blendTime, 0, env);
            if (followRequest_.made) {
                out.toFollow = true;
                out.last = blending_ ? blend_ : node_;
                out.blendTime = followRequest_.time, out.blendType = followRequest_.type, out.blendFlags = followRequest_.flags;
                active_ = kFollow, blending_ = false;
                leftAt_ = in.now, leftFor_ = out.blendTime;
                if (g_combatCameraTest.record) g_combatCameraTest.switches.push_back({kFollow, out.blendTime, out.blendType, out.blendFlags});
            }
        }
        return out;
    }

    // The manager's update, second half, after the follow camera's frame: the request for the combat camera that request() kept (the mover built and entered, the
    // blend in), then the combat camera's own frame while it is the hero's.
    CombatCameraOut frame(const CombatCameraIn& in, CombatMoverInputs& inputs) {
        CombatCameraOut out;
        in_ = &in, inputs_ = &inputs;
        if (combatRequested_) {
            combatRequested_ = false;
            Requests env(this);
            // 0x105eb60: the time (the selection's -1 becomes 2.0 s, 0.5 s with a full timed entry in the blender), type and flags are the request's; its
            // ApplyCamera runs enter().
            cc::RequestCombat(manager(), combatAsked_, env);
        }
        if (active_ != kCombat) return out;

        step(in.dt);
        node_.m = actor_, node_.fov = lens_;
        if (blending_) {
            blend_.from = &blendFrom_, blend_.to = &node_, blend_.dt = in.dt;
            if (msm2::camera::CameraBlend_Update(blend_)) blending_ = false;
        }
        out.shown = true;
        out.view = blending_ ? blend_.m : node_.m;
        out.fov = blending_ ? blend_.fov : node_.fov;
        return out;
    }

private:
    template <class T> static T rd(const uint8_t* p, size_t off) {
        T v;
        std::memcpy(&v, p + off, sizeof v);
        return v;
    }
    template <class T> static void wr(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
    static msm2::Vec3 xyz(const msm2::Vec4& v) { return {v.x, v.y, v.z}; }
    static constexpr float kAspect = 16.0f / 9.0f;  // the viewport's +0x41c
    msm2::camera::FollowCameraMover& head() { return *reinterpret_cast<msm2::camera::FollowCameraMover*>(mover_); }

    // The blender's world. The install's strings are a length and a hash without a text, so there is none to copy; [ours] the hero's joint heights
    // are not asked of the animation (CollisionSource keeps its plain height) and BoomMod's dynamic framing has no scene.
    struct Blender final : cc::BlenderWorld {
        HostCombatCamera* o;
        explicit Blender(HostCombatCamera* c) : o(c) {}
        void JointName(uint8_t*, const uint8_t*) override {}
        bool JointHeight(uint32_t, float*) override { return false; }
        cc::FramingScene Framing() override { return {}; }
        void PitchFraming(bool) override {}
        void CopyName(uint8_t*, const uint8_t*) override {}
        const uint8_t* NamedContext(uint32_t name) override { return o->blenderConfig_.Named(name); }
    };
    void blenderUpdate(float dt) {
        cc::UpdateInput u;
        u.active = true, u.dt = dt, u.timeScale = 1.0, u.frameTime = dt, u.clock = in_->now, u.frame = in_->frame;
        u.mover = mover_, u.requestor = kCombat, u.hero = kFollow;
        u.stateY = in_->moverVelocityY, u.flag2 = in_->onGround, u.flag8 = in_->nearGround, u.flag400 = in_->perch, u.flag200 = in_->beam;
        Blender world(this);
        cc::BlenderUpdate(blender_.data(), blenderConfig_.image.data(), u, world);
    }
    const uint8_t* blended() const { return blender_.data() + 0x98; }  // the blended CombatCameraContext
    cc::DistanceIn distanceIn() const {
        cc::DistanceIn d;
        d.speed = speed_ ? speed_ : zoom_ >= 0 ? &config_.zoom[size_t(zoom_)].defaultSpeed : nullptr;
        const uint8_t* b = blender_.data();
        d.boomModified = b[0x4e8 + 0x48] != 0;
        d.setDistanceModified = b[0x590 + 0x2c] != 0, d.setDistance = rd<float>(b, 0x590 + 0x28);
        d.distanceModified = b[0x270 + 0x2c] != 0, d.distance = rd<float>(b, 0x270 + 0x28);
        d.now = in_->now;
        return d;
    }
    void pickZoom() {
        const uint8_t* c = blended();
        zoom_ = cc::PickZoomEntry(mover_, c[0x2b8] != 0, rd<uint32_t>(c, 0x2f4), config_);
        wr<uint64_t>(mover_, cc::kZoomEntry, zoom_ >= 0 ? uint64_t(zoom_) + 1 : 0);  // the entry's index for its address
    }
    cc::SourceIn sourceIn() const {
        cc::SourceIn s;
        s.hero = in_->hero;
        s.height = rd<float>(blender_.data(), 0x160 + 0x28), s.heightOfJoint = rd<float>(blender_.data(), 0x160 + 0x48);
        s.actorPosition = xyz(in_->hero.r[3]);
        s.floor = in_->groundFound, s.floorY = in_->groundY;  // [ours] no ceiling is looked for
        s.groundLimit = config_.groundLimit, s.ceilingLimit = config_.ceilingLimit;
        return s;
    }
    void pivot(float dt, bool snap) {
        cc::PivotIn p;
        p.hero = in_->hero, p.base = in_->pivotBase;
        p.pivotOffset = rd<msm2::Vec3>(blender_.data(), 0x110 + 0x20);
        p.ground = true, p.groundFound = in_->groundFound, p.groundY = in_->groundY;
        p.snap = snap, p.lens = lens_, p.viewport41c = kAspect;
        p.groundInfluence = rd<float>(blender_.data(), 0xe8 + 0x58);
        p.offsetComponent = true, p.offsetY = in_->pivotBase.y;
        cc::PivotTrack(mover_, dt, p, sourceIn());
    }
    void framePoints() {
        cc::PointsIn p;
        p.actor = p.stateComponent = true;
        p.position = xyz(in_->hero.r[3]);
        cc::FramePoints(mover_, p);
    }
    struct Collision final : cc::SolveWorld {
        HostCombatCamera* o;
        explicit Collision(HostCombatCamera* c) : o(c) {}
        void Collide(const msm2::Vec3& from, const msm2::Vec3& offset, float dt, msm2::Vec3& out, float& scale) override {
            // [ours] the free share at once when the boom is blocked, back out at 2 a second.
            const float free = o->inputs_->Free(from, offset), eased = scale + 2.0f * dt;
            scale = free < eased ? free : eased;
            if (scale > 1.0f) scale = 1.0f;
            out = {offset.x * scale, offset.y * scale, offset.z * scale};
        }
    };
    void solve(float dt, bool snap) {
        static const uint8_t noHitEffects[0x200] = {};  // the camera actor's CombatCameraHitEffects is the plugin's own (ported.cpp's hitFx_ turns the view after)
        cc::SolveIn s;
        s.target = s.targetActor = s.node = s.offsetComponent = s.actorNode = true;
        s.snap = snap, s.collide = true;
        s.fovDegrees = rd<float>(blender_.data(), 0x228 + 0x28);
        s.hitEffects = noHitEffects, s.cameraLens = &lens_, s.viewport41c = kAspect, s.frustumMult = config_.frustum;
        s.distance = distanceIn();
        s.actorPosition = xyz(actor_.r[3]);
        s.offset = in_->pivotBase;
        s.scaleLimit = 1.0e9f;  // [ours] +0x2bc of the camera actor's component 0xc200c50 is not read: the scale is never past its limit
        Collision world(this);
        const cc::SolveOut got = cc::Solve(mover_, dt, s, world);
        if (got.positionSet) actor_.r[3] = {got.position.x, got.position.y, got.position.z, 1.0f};
    }
    // vf22 0x991060: the rotation of the angles into the camera actor (LookCameraMover's 0x33433e0), the frame matrix.
    void rotate() {
        const msm2::Mat3 r = msm2::camera::FollowCameraMover_Rotation(head());
        std::memcpy(&actor_.r[0], &r.r[0], 12), std::memcpy(&actor_.r[1], &r.r[1], 12), std::memcpy(&actor_.r[2], &r.r[2], 12);
        actor_.r[0].w = actor_.r[1].w = actor_.r[2].w = 0.0f;
        std::memcpy(mover_ + cc::kFrameMatrix, &actor_, sizeof actor_);
    }

    // The camera system's apply (0x35ddd00) of the request for the combat camera: the mover built and entered, the blend to its node from the request's
    // time, type and flags.
    void enter(float time, uint32_t type, uint32_t flags) {
        const CombatCameraIn& in = *in_;
        if (!built_) {
            // The mover from nothing: the constructor and the init. [ours] FollowCameraMover's own init 0x9998f0 is not a port: its words are zero but the
            // manual pitch limits (CombatCameraConfig.ManualPitchMin / Max, degrees) and the basis, which the activation sets.
            std::memset(mover_, 0, sizeof mover_);
            std::fill(blender_.begin(), blender_.end(), uint8_t(0));
            // [ours] The blender's constructor 0x9c4d20 writes none of +0x70 .. +0x90 and its init is not read: a zeroed image, but with Ground named as
            // the base context and the byte that puts the base context on again set, so that the first update puts Ground on whatever the hero's
            // flags say. MSM2's first enter on the ground does the same by 0x9d1e80 (None -> Ground); entered off the ground without a main target
            // MSM2's would keep None, an empty context (no pivot offset, no source height, no lens): the frames after a hand-over are such here.
            wr<uint32_t>(blender_.data(), cc::kBlenderBase, cc::kBaseGround);
            blender_[cc::kBlenderBaseAgain] = 1;
            cc::Construct(mover_);
            cc::InitIn init;
            init.config = reinterpret_cast<uint64_t>(&config_);  // the mover's functions only test it; the config's numbers come in their structs
            init.actorMatrix = in.follow.m, init.actorPosition = xyz(in.follow.m.r[3]);
            init.blender = 0x10, init.autoRotate = 0x11, init.preRotate = 0x12, init.pivotBlend = 0x13, init.offsetComponent = 0x14, init.framer = 0x15, init.hitEffects = 0x16;
            cc::Init(mover_, init);
            head().pitch_min = pitchMin_ * 0.0174532925f, head().pitch_max = pitchMax_ * 0.0174532925f;
            actor_ = in.follow.m, lens_ = in.follow.fov;
            zoom_ = -1, speed_ = nullptr;
            built_ = true;
        }
        struct World final : cc::EnterWorld {
            HostCombatCamera* o;
            explicit World(HostCombatCamera* c) : o(c) {}
            void BlenderEnter(bool blending) override {
                cc::BlenderEnter(o->blender_.data(), blending, [this] { o->blenderUpdate(0.0f); });
            }
            void Distance(uint8_t* m) override { cc::DistanceStep(m, 0.0f, o->distanceIn()); }
            void PickZoom(uint8_t*) override { o->pickZoom(); }
            void ComponentsEnter(bool) override {}  // the camera actor's auto-rotate, framer and pre-rotate components are not hosted
            void CollisionSource(uint8_t* m) override { cc::CollisionSourceStep(m, o->sourceIn()); }
            void Pivot(uint8_t*) override { o->pivot(0.0f, true); }
            msm2::Mat4 ViewMatrix(View which) override { return which == kFrom ? o->in_->follow.m : which == kNode ? o->in_->hero : o->actor_; }
            void PitchLimits(float& lo, float& hi) override { lo = rd<float>(o->blender_.data(), 0x2b8 + 0x2c), hi = rd<float>(o->blender_.data(), 0x2b8 + 0x34); }
            void SetActor(const msm2::Mat4& m) override { o->actor_ = m; }
            void HitEffectsReset() override {}
            msm2::Mat4 ActorMatrix() override { return o->actor_; }
            void FramePoints(uint8_t*) override { o->framePoints(); }
        } world(this);
        cc::EnterIn e;
        // The camera still has a weight while the blend back to the follow camera from it runs.
        e.blending = in.now - leftAt_ < double(leftFor_);
        e.node = e.hero = e.from = e.request = e.stick = e.actorNode = true;
        e.heroHandles[0] = 0x20, e.heroHandles[1] = 0x21, e.heroHandles[2] = 0x22, e.heroHandles[3] = 0x23, e.heroHandles[4] = 0x24;
        e.flags = flags, e.stickIdle = in.stickIdle, e.noTurnTime = noTurnTime_;
        speed_ = nullptr;  // the enter clears +0x548
        cc::Enter(mover_, e, world);
        // The jump into FollowCameraMover's vf12 0x999960: the activation with the mover's own virtuals.
        struct Calls final : msm2::camera::MoverActivateCalls {
            HostCombatCamera* o;
            explicit Calls(HostCombatCamera* c) : o(c) {}
            msm2::Vec3 pivot() override { return rd<msm2::Vec3>(o->mover_, cc::kCollisionSource); }  // vf27 0x991130
            float defaultPitch() override { return 0.0f; }  // vf31 0x99a060: the Follower's, and this mover has none
            void reset(bool) override { o->head().mod_w = 0.0f; }  // vf30 0x990ef0: FollowCameraMover's 0x999f60 (0x9a7c60 on the component +0xff0 is not read)
            void snap() override {
                o->rotate();
                o->solve(0.0f, true);
            }
        } calls(this);
        msm2::camera::MoverActivateGame g{};
        g.flags = e.flags, g.time = time, g.blend = e.blending ? 1.0f : 0.0f;
        g.prev = true, g.prev_mat = in.follow.m, g.system_mat = in.follow.m;
        g.target = true, g.target_mat = in.hero, g.actor_mat = actor_;
        msm2::camera::FollowCameraMover_Activate(head(), g, calls);

        // The camera system's blend to the combat camera's node (0x2986790, as HostCamera::push builds it): the request's type and flags.
        node_ = in.follow;
        node_.m = node_.pose = actor_, node_.fov = lens_;
        blendFrom_ = in.follow;
        blendFrom_.pose = in.follow.m;
        blendFrom_.local = msm2::Mul(blendFrom_.pose, msm2::Inverse(actor_));
        blend_ = msm2::camera::CameraNode{};
        blend_.m = blend_.pose = in.follow.m;
        blend_.nearZ = in.follow.nearZ, blend_.farZ = in.follow.farZ, blend_.fov = in.follow.fov;
        blend_.duration = time, blend_.type = type, blend_.flags = flags;
        blend_.easeIn = blend_.easeOut = 5.0f * 0.2f;
        blending_ = time > 0.0f;
        active_ = kCombat;
        entered_ = true;
        if (g_combatCameraTest.record) g_combatCameraTest.switches.push_back({kCombat, blend_.duration, uint32_t(blend_.type), uint32_t(blend_.flags)});  // what the blend node has
    }

    // The hero camera manager the two request functions work on (msm2/combat_request.h): its image, as the mover is. The selection keeps its own words in
    // cm_ (SelectState, oracle-checked and replayed against the exe), so before each request the words the requests read are written from the host's state
    // (mirrored, not moved: the selection and the requests then share nothing but these words) and nothing is read back.
    uint8_t* manager() {
        wr<uint8_t*>(manager_, cc::kCmOwner, owner_);
        wr<uint32_t>(manager_, cc::kCmFollow, cm_.follow), wr<uint32_t>(manager_, cc::kCmCombat, cm_.combat);
        wr<uint32_t>(manager_, cc::kCmOverride, 0);        // [ours] no override camera (a script's camera is not hosted)
        manager_[cc::kCmCut] = 0;                          // [ours] +0x1270: nothing sets it here
        manager_[cc::kCmHold] = cm_.byte12de;              // +0x12de: the selection's own byte
        wr<uint32_t>(owner_, cc::kOwnerCamera, active_);   // [[cm+0x48]+0x20]: the camera the manager last asked for
        owner_[cc::kOwnerPlayer] = 0;
        return manager_;
    }
    // Everything the two requests ask of the world, one method per exe function (msm2/combat_request.h), in its order.
    struct Requests final : cc::RequestEnv {
        HostCombatCamera* o;
        explicit Requests(HostCombatCamera* c) : o(c) {}
        // 0x28a8970: the actor of a handle. STAND-IN: MSM2 has the camera actors (components and all); the host has two opaque non-null tokens, which
        // FindComponent below tells apart, and null for any other handle (0: the override camera that is not hosted).
        void* ResolveActor(uint32_t handle) override { return handle == kFollow ? &o->actorToken_[0] : handle == kCombat ? &o->actorToken_[1] : nullptr; }
        // 0x2985910: the camera system's camera for the player. Real: the camera the host shows (active_), whatever the player.
        uint32_t CurrentCamera(int32_t) override { return o->active_; }
        // 0x2985540: the camera it blends to. STAND-IN: none pending (MSM2's system keeps the old camera shown until its apply; the host switches active_ at
        // once and blends visually in blend_).
        uint32_t PendingCamera(int32_t) override { return 0; }
        // 0x29bd860 / 0x29bea20: the component of a class on an actor. Real: the combat mover (mover_) and the context blender (blender_ while a mover is
        // built, else a zeroed image: the host's blender keeps stale words until the next enter clears them). STAND-IN: the pre-rotate component (a zeroed image:
        // no mode, the host has no pre-rotate), the pivot component of both actors (a zeroed image each: the host has one shared pivotBase, see
        // CopyPivotComponent), the follow camera's camera component (a zeroed image), the follow camera's mover (null: the follow camera is the traversal's
        // HostCamera and its own pipeline runs there, so the request's tail is not hosted).
        uint8_t* FindComponent(void* actor, cc::Component cls) override {
            if (actor == nullptr) return nullptr;
            const size_t which = actor == &o->actorToken_[0] ? 0 : 1;
            switch (cls) {
            case cc::Component::kPreRotate: return o->preRotate_;
            case cc::Component::kBlender: return o->built_ ? o->blender_.data() : o->noBlender_.data();
            case cc::Component::kPivot: return o->pivot_[which];
            case cc::Component::kCameraComponent: return o->cameraComponent_;
            case cc::Component::kCombatMover: return o->mover_;
            case cc::Component::kFollowMover: return nullptr;
            }
            return nullptr;
        }
        // 0x29838f0: the follow camera's weight in the camera system. STAND-IN: 0 (MSM2's is what is left of it while it blends out; ported.cpp hands
        // activateFrom the same 0 as its componentBlend).
        float CameraWeight(uint8_t*) override { return 0.0f; }
        // 0x33336f0(to, from): the camera actor's target blender's words. STAND-IN: nothing to copy, the host has one such place for both cameras (pivotBase).
        void CopyPivotComponent(uint8_t*, uint8_t*) override {}
        // The camera system's word +0x2b4. STAND-IN: the owner's first word, so that the system applies a request at once (as it does for the hero's player).
        uint32_t SystemSlot() override { return kSystemSlot; }
        // 0x35ddd00: the camera system applies the owner's layers. The call without a request only posts the layer (the host has one). With one, for the combat
        // camera it is the mover's enter and the blend (enter()); for the follow camera MSM2's is a blend to the follow camera's actor, here HostCamera's
        // activateFrom (ported.cpp), so the request is kept for frame().
        void ApplyCamera(uint8_t*, const uint8_t* request, uint32_t handle) override {
            if (request == nullptr) return;
            const float time = rd<float>(request, cc::kReqTime);
            const uint32_t type = rd<uint32_t>(request, cc::kReqType), flags = rd<uint32_t>(request, cc::kReqFlags);
            if (handle == kCombat) o->enter(time, type, flags);
            else if (handle == kFollow) o->followRequest_ = {true, time, type, flags};
        }
        // The follow request only. STAND-INs, all of the follow camera's own pipeline, which the traversal's HostCamera runs (ported.cpp: activateFrom runs the
        // FollowController update and the reset 0x105f0e0's tail does); the tail itself is not reached (FindComponent answers no follow mover).
        void FollowControllerUpdate(uint8_t*, float, bool, bool) override {}  // 0xf7ee30
        void ConfigConstruct(uint8_t*) override {}                            // 0x1dc61a0
        void ConfigDefaults(uint8_t*) override {}                             // 0x1dc7f30
        const uint8_t* UserConfig(uint8_t) override { return o->cameraComponent_; }  // 0x107d9e0
        void ConfigCopy(uint8_t*, const uint8_t*) override {}                 // 0x1dc73f0
        void AimFollowCamera(uint8_t*, uint64_t) override {}                  // 0x105def0
        void FollowMoverArm(uint8_t*, bool) override {}                       // 0x99a5c0
        void SelectFollowRig(uint8_t*) override {}                            // 0x1062c30
        void ConfigDestroy(uint8_t*) override {}                              // 0x1dc6310
    };

    // The mover's frame while the combat camera is the hero's: the frame start vf10, the blender's update, the zoom rules' batch, vf13's steps, the
    // frame points' batch, the solve. On the enter's frame the snapped solve has run and only the sources are filled (the enter set +0x1080).
    void step(float dt) {
        const CombatCameraIn& in = *in_;
        sources();
        if (entered_) {
            entered_ = false;
            return;
        }
        struct Frame final : cc::FrameStartWorld {
            void Base(float) override {}  // LookCameraMover's vf10 0x3344100 is not on this image [ours]
            void Framer(float) override {}
            void Offset() override {}
            void AutoRotate(float) override {}
        } frameWorld;
        cc::FrameStartIn fs;
        fs.active = true, fs.node = false, fs.blender = blender_.data(), fs.dt = dt;
        cc::FrameStart(mover_, fs, frameWorld);
        blenderUpdate(dt);

        // 0x9912d0: the zoom-to-fit rules.
        if (zoom_ >= 0) {
            const cc::FitEntry& entry = fit_[size_t(zoom_)];
            // The rules' facts: the shape test and the CloseMode condition by the port; [ours] a GTA ped is none of MSM2's enemy classes: no framing
            // target component's bot type, shooter bit or distance type, no ranged bias, symbiote shade or aerial move, no rage mode, never grabbed.
            struct Facts final : cc::ShapeFacts {
                HostCombatCamera* o;
                bool Stamp(uint32_t target, double& stamp) override {
                    const auto t = o->targets_.find(int(rd<uint32_t>(o->mover_, cc::kTargets + size_t(target) * 0x24 + 8)));
                    if (t == o->targets_.end()) return false;
                    stamp = t->second.stamp;
                    return true;
                }
                bool Component(uint32_t, uint8_t&, bool&, uint32_t&) override { return false; }
                bool RangedBias(uint32_t, uint32_t) override { return false; }
                bool SymbioteShade(uint32_t) override { return false; }
                bool AerialMove(uint32_t) override { return false; }
                bool RageMode() override { return false; }
                bool Grabbed() override { return false; }
                uint32_t BaseContext() override { return rd<uint32_t>(o->blender_.data(), 0x70); }
            } facts;
            facts.o = this, facts.mover = mover_, facts.place = xyz(in.hero.r[3]), facts.now = in.now;
            cc::RuleWorld rules(mover_, entry, facts);
            cc::FitIn f;
            f.entry = &entry, f.now = in.now, f.frustum = cc::FramingFrustum(lens_, kAspect, config_.frustum);
            const cc::FitOut fit = cc::ZoomFit(mover_, f, rules);
            speed_ = nullptr;
            if (fit.speedList >= 0) {  // the rule's own ZoomSpeed: the n-th of the entry's rules with OverrideSpeed
                size_t n = 0;
                for (int l = 0; l < 3; l++)
                    for (size_t i = 0; i < entry.rules[l].size(); i++) {
                        if (l == fit.speedList && int(i) == fit.speedIndex && n < config_.zoom[size_t(zoom_)].ruleSpeeds.size()) speed_ = &config_.zoom[size_t(zoom_)].ruleSpeeds[n];
                        n += entry.rules[l][i].overrideSpeed;
                    }
            }
            wr<uint64_t>(mover_, cc::kZoomSpeed, speed_ ? 1 : 0);
        }
        // vf13 0x9907f0: the turn (STAND-IN), the rotation, the zoom entry, the framing targets, the pivot, the collision source.
        float yaw = 0, pitch = 0;
        inputs_->Turn(dt, &yaw, &pitch);
        head().yaw += yaw;
        const float turned = head().pitch + pitch;
        head().pitch = turned < head().pitch_min ? head().pitch_min : turned > head().pitch_max ? head().pitch_max : turned;
        rotate();
        pickZoom();
        track();
        pivot(dt, false);
        cc::CollisionSourceStep(mover_, sourceIn());
        framePoints();  // 0x991370
        solve(dt, false);
    }

    // 0x9972e0, the source list's filler (Camera2::CombatCamera's update calls it): one SourceActor a ped. [ours] on screen: its chest inside the combat
    // camera's frustum (MSM2: its BotOnScreenTracker); no ped is in the air, a giant or carries a ranged bias component; no pre-rotate lock's target.
    void sources() {
        list_.clear();
        inputs_->Sources(list_);
        std::vector<cc::SourceActor> actors;
        const float tv = std::tan(lens_ * 0.5f / kAspect), th = std::tan(lens_ * 0.5f);
        for (const CombatMoverInputs::Source& s : list_) {
            cc::SourceActor a;
            a.actor = a.framing = uint32_t(s.entity);
            a.valid = true, a.excluded = s.rider, a.seen = s.seen;
            const msm2::Vec3 d{s.position.x - actor_.r[3].x, s.position.y + 1.0f - actor_.r[3].y, s.position.z - actor_.r[3].z};
            const auto along = [&](int row) { return d.x * actor_.r[row].x + d.y * actor_.r[row].y + d.z * actor_.r[row].z; };
            a.onScreen = along(2) > 0.0f && std::fabs(along(0)) <= along(2) * th && std::fabs(along(1)) <= along(2) * tv;
            actors.push_back(a);
        }
        cc::FillIn fill;
        fill.frame = in_->frame, fill.list = actors;
        cc::FillSources(mover_, fill);
    }
    void track() {
        struct World final : cc::TrackWorld {
            HostCombatCamera* o;
            explicit World(HostCombatCamera* c) : o(c) {}
            int ped(uint32_t source) const { return int(rd<uint32_t>(o->mover_, cc::kSources + size_t(source) * 0x14 + 8)); }  // the source's actor handle
            msm2::Vec3 Position(uint8_t*, uint32_t source, bool, const msm2::Vec3&) override { return o->inputs_->Place(ped(source)); }
            cc::FramingTarget& Target(uint32_t source) override { return o->targets_[ped(source)]; }
            uint32_t ActorId(uint32_t source) override { return uint32_t(ped(source)); }
        } world(this);
        cc::TrackIn t;
        const int target = inputs_->MainTarget();
        t.attack = target != 0, t.attackTime = in_->now, t.attackTarget = uint32_t(target);
        t.hero = xyz(in_->hero.r[3]), t.now = in_->now, t.frameTime = in_->dt, t.frame = in_->frame;
        t.maxDistance = config_.targetMaxDistance;
        if (zoom_ >= 0) t.entryMaxDistance = config_.zoom[size_t(zoom_)].maxDistance, t.entryMaxVertical = config_.zoom[size_t(zoom_)].maxVertical;
        cc::TrackTargets(mover_, t, world);
    }

    cc::Activation activation_;
    cc::Config config_;
    std::vector<cc::FitEntry> fit_;
    CombatCameraContextBlenderConfig blenderConfig_;
    float pitchMin_ = -80.0f, pitchMax_ = 80.0f;  // [ours] until the install's numbers are read: CombatCameraConfig's own defaults are not read
    float noTurnTime_ = 0.0f;                     // PostStickInput.NoTurnUnlessHighPriorityResponse (the class default is not read)
    cc::SelectState cm_;
    uint32_t active_ = kFollow;  // the camera the camera system shows or blends to
    alignas(16) uint8_t mover_[cc::kMoverSize] = {};
    std::vector<uint8_t> blender_, noBlender_;  // the context blender; a zeroed one that stands for it while no mover is built
    static constexpr uint32_t kSystemSlot = 1;  // the camera system's word +0x2b4 and the owner's first word (equal: see Requests::SystemSlot)
    alignas(16) uint8_t manager_[0x1440] = {};  // the hero camera manager's image (msm2/combat_request.h)
    alignas(16) uint8_t owner_[0x40] = {};      // its camera owner object
    uint8_t actorToken_[2] = {};                // the follow and combat camera actors, as opaque non-null addresses
    alignas(16) uint8_t preRotate_[0x70] = {}, pivot_[2][0x100] = {}, cameraComponent_[0x100] = {};  // zeroed components (Requests::FindComponent)
    struct FollowRequest {
        bool made = false;
        float time = 0;
        uint32_t type = 0, flags = 0;
    } followRequest_;  // the request for the follow camera RequestFollow handed to the camera system this frame
    bool built_ = false, entered_ = false, blending_ = false;
    int zoom_ = -1;
    const cc::ZoomSpeed* speed_ = nullptr;  // the mover's +0x548
    msm2::Mat4 actor_{};  // the combat camera actor's matrix
    float lens_ = 0;      // its camera component's +0x74
    msm2::camera::CameraNode node_{}, blend_{}, blendFrom_{};
    double leftAt_ = -1e9;
    float leftFor_ = 0;
    bool combatRequested_ = false;  // request() kept the selection's request for the combat camera for frame()
    float combatAsked_ = -1.0f;
    std::vector<CombatMoverInputs::Source> list_;
    std::map<int, cc::FramingTarget> targets_;
    const CombatCameraIn* in_ = nullptr;
    CombatMoverInputs* inputs_ = nullptr;
};

}  // namespace msm2host
