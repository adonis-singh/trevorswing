#include "camera_world.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <stdexcept>

#include "swing/arc.h"
#include "swing/common.h"

namespace msm2host {

namespace {

msm2::Vec3 row3(const msm2::Mat4& m, int i) { return {m.r[i].x, m.r[i].y, m.r[i].z}; }
float dot(const msm2::Vec3& a, const msm2::Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

template <class T>
T at(const uint8_t* p, size_t off) {
    T v;
    std::memcpy(&v, p + off, sizeof v);
    return v;
}

[[noreturn]] void unhosted(const char* what) {
    throw std::runtime_error(std::string("GtaCameraWorld: ") + what + " is not hosted");
}

}  // namespace

CameraTuning loadCameraTuning(const std::string& path) {
    CameraTuning t;
    std::ifstream f(path, std::ios::binary);
    if (!f.read(reinterpret_cast<char*>(&t), sizeof t) || t.magic != CameraTuning::kMagic)
        throw std::runtime_error("camera tuning " + path + ": missing or not a tuning file of this build");
    return t;
}

void saveCameraTuning(const CameraTuning& t, const std::string& path) {
    std::ofstream f(path, std::ios::binary);
    if (!f.write(reinterpret_cast<const char*>(&t), sizeof t)) throw std::runtime_error("cannot write " + path);
}

GtaCameraWorld::GtaCameraWorld(const CameraTuning& t, uint64_t image, CameraQueries& world,
                               WorldCollisionQuery::Observer observer)
    : t_(t), defaultCfg_(image + t.default_rva), query_(t.line, world, observer) {
    m6Cfg_ = &config(t.holder[(0xc80 - 0xb00) / 8]);
    upChecks_.world = &world;
    upChecks_.hero = &h_;
    blend_.gain = t.blend_gain;
    blend_.damp = t.blend_damp;
    blend_.speed = t.blend_speed;
    blend_.e.assign(t.blends, t.blends + t.n_blends);
    for (uint32_t i = 0; i < t.n_curves; i++) curves_[i] = {t.curve_pts[i], t.curve_n[i]};
    for (int role : {0, 3, 4, 5, 6})
        if (!t.asset_has[role])
            throw std::runtime_error("camera tuning: no image of the ground / swing / airborne / wingsuit / wall crawl settings");
    for (int role : {0, 5})
        if (!t.stick_has[role]) throw std::runtime_error("camera tuning: no image of the base / swing stick config");
}

HostCamera GtaCameraWorld::start(const CameraTuning& t) {
    const cam::FollowCameraUserConfig& s = t.assets[t.asset_start];
    HostCamera c(t.ctrl, t.mv, t.matrix, t.lens, t.coll, &s, t.blender, &t.sticks[t.stick_start], t.roll_fx, t.pitch_fx,
                 t.target, t.target_yaw, t.target_mat);
    if (s.VelocityFollowData.Enabled) {
        c.setFollower(constructedFollower(t));
        cam::FollowModifierFollower_ApplySettings(c.follower()->m, s.VelocityFollowData);
    }
    return c;
}

HostCamera GtaCameraWorld::atHero(const CameraTuning& t, const msm2::Mat4& actor, float input_time) {
    HostCamera c = start(t);
    if (HostFollower* f = c.follower()) f->m.input_time = f->m.block_until = input_time;
    const msm2::Vec3 p = row3(actor, 3);
    cam::CameraTargetBlender& b = c.blender();
    b.pos = p;
    b.delta = b.to_target = msm2::Vec3{};
    b.up_vel = b.left_vel = b.fwd_vel = 0.0f;
    cam::HeroCameraTarget& tg = c.targetState();
    tg.src.out = tg.src.a = tg.src.b = tg.from = p;
    tg.prev = tg.src;
    c.target().mat = actor;
    c.targetEnd();
    return c;
}

HostCamera GtaCameraWorld::place(const CameraTuning& t, const msm2::Mat4& gta, const msm2::Mat4& actor, float input_time) {
    HostCamera c = atHero(t, actor, input_time);
    const msm2::Vec3 f = row3(gta, 2), p = row3(actor, 3);
    cam::FollowCameraMover& mv = c.mover();
    mv.yaw = std::atan2(f.x, f.z);
    mv.pitch = -std::atan2(f.y, std::sqrt(f.x * f.x + f.z * f.z));
    mv.turn_vx = mv.turn_vy = 0.0f;

    cam::FollowController& k = c.controller();
    cam::CamBlock blk = k.out;
    blk.v[0] = t.m1_cfg.fov;
    k.out = blk;
    mv.pivot_off = cam::FollowController_Pivot(k, actor);
    mv.pivot = cam::FollowCameraMover_Pivot(mv, p, actor);
    const msm2::Vec3 d{gta.r[3].x - mv.pivot.x, gta.r[3].y - mv.pivot.y, gta.r[3].z - mv.pivot.z};
    const msm2::Vec3 l{dot(d, row3(gta, 0)), dot(d, row3(gta, 1)), dot(d, row3(gta, 2))};
    for (int i = 4; i < 13; i += 3) {
        blk.v[i] = l.x / k.off_scale.x;
        blk.v[i + 1] = l.y / k.off_scale.y;
        blk.v[i + 2] = l.z / k.off_scale.z;
    }
    k.from = k.blend_raw = blk;
    for (int i = 4; i < 13; i += 3) {
        blk.v[i] = l.x;
        blk.v[i + 1] = l.y;
        blk.v[i + 2] = l.z;
    }
    k.blend = k.out = k.out_from = k.out_to = blk;
    k.blend_w = k.out_w = 1.0f;
    k.blend_vel = k.out_vel = 0.0f;
    k.mode = 0;
    k.inited = 1;
    mv.off_level = mv.off_neg = mv.off_pos = mv.off_local = l;
    mv.off_world = mv.offset = d;
    mv.coll_scale = 1.0f;
    float lens = c.lensFov();
    cam::Camera_SetFov(lens, blk.v[0] * std::bit_cast<float>(0x3c8efa35u));  // as Output 0xf7be60
    c.placeView(gta, lens);
    return c;
}

const cam::CamBlockConfig& GtaCameraWorld::config(uint64_t addr) const {
    for (uint32_t i = 0; i < t_.n_configs; i++)
        if ((t_.config_addr[i] == CameraTuning::kDefaultConfig ? defaultCfg_ : t_.config_addr[i]) == addr) return t_.configs[i];
    char msg[96];
    std::snprintf(msg, sizeof msg, "GtaCameraWorld: camera config %llx is not in the tuning", (unsigned long long)addr);
    throw std::runtime_error(msg);
}

const cam::CameraCurve* GtaCameraWorld::curve(const uint8_t* ref) const {
    const uint64_t id = at<uint64_t>(ref, 0xc);
    for (uint32_t i = 0; i < t_.n_curves; i++)
        if (t_.curve_id[i] == id) return &curves_[i];
    return nullptr;
}

void GtaCameraWorld::controller(const cam::FollowController& c, bool, cam::FollowControllerGame& g) {
    const CameraHero& h = h_;
    g.clock_dt = h.dt;
    g.time_scale = h.timeScale;
    g.pos = row3(cam_->target().mat, 3);
    cam::ModeSelectGame& s = g.sel;
    s.macro = h.macro;
    s.trk_3ec = 1e-4f < at<float>(h.tracker, 0x3ec);
    s.trk_3f0 = 1e-4f < at<float>(h.tracker, 0x3f0);
    s.trk_770 = h.tracker[0x770];
    s.state_8 = h.landing;
    s.weapon = true;
    s.anim = t_.anim;
    s.holder = t_.holder;
    s.default_cfg = defaultCfg_;
    s.blend = &blend_;
    g.configs = this;
    g.dc8_live = true;
    g.swing_cfg = &t_.swing_cfg;

    cam::SwingCamUpdateGame& w = g.swing;
    w.swing = h.swingState;
    w.jump = h.jumpState;
    w.fall_dive = h.fallDive;
    // HeroCharacter +0x7d0 carries the macro bits (one frame late at a swing entry, where the bits read agree).
    w.hero_flags = h.macro;
    w.vel = h.vel;
    w.actor_mat = h.actor;
    w.cam_mat = cam_->matrix();
    cam::SwingCamWorld& x = g.swing_world;
    if (const msm2::SwingDriver* d = h.swing) {
        w.swing_vel = d->vel;
        w.swing_dir = d->tan_dir;
        w.mode1 = d->mode == 1;
        w.mode3 = d->mode == 3;
        w.mode2 = d->mode == 2;
        const msm2::SwingArc arc = msm2::Swing_ArcAngles(msm2::Swing_WorldAttachB(*d), row3(d->actor_xf, 3), d->tan_dir, true);
        w.swing_e0 = arc.tilt;
        w.swing_angle_raw = arc.arc;
        x.has_swing = true;
        x.swing_turn_rate = d->facing_in;
    }
    w.wsglide = h.glideState;
    if (const uint8_t* gl = h.glide) {
        x.has_glide = true;
        x.glide_vel = at<msm2::Vec3>(gl, 0x530);
        x.glide_turn = at<float>(gl, 0x560);
        x.glide_state = gl[0x770];
        x.glide_774 = at<float>(gl, 0x774);
        // 0x1442db0 needs the updraft handle +0x5d0 to resolve; the GTA world has no updrafts, so ws_flag is false.
        if (h.glideState) w.ws_29c = at<float>(gl, 0x5e8);
    }
    x.clock = h.time;
    x.clock_6f8 = h.time + t_.clock_6f8;
    x.actor = t_.actor;
    x.actor_live = true;
    x.calls = &cam_->swingCalls();
    w.wallrun_idle = h.wallRunIdle;
    w.corner = h.corner;
    x.air_104 = at<msm2::Vec3>(h.tracker, 0x104);
    x.air_110 = at<msm2::Vec3>(h.tracker, 0x110);
    x.air_11c = at<msm2::Vec3>(h.tracker, 0x11c);
    // 0x9bf480 finds the level's volume entities of ClassInfo 0xae76490 (list 0xc0bd340) around the actor: the GTA
    // world has none. 0x35137d0 is identity unless the velocity object's platform handle (+0x740) resolves: the host
    // has no MSM2 platforms.
    x.air_q = {0, 0, 0, 1};
    for (int i = 0; i < 3; i++) x.air_cfg[i] = t_.air_cfg[i];
    if (h.probe) {
        x.aim_h = 1;
        x.aim_88 = h.probe88;
        x.aim_f50 = h.wallTop;
    }
    g.pivot.q = {0, 0, 0, 1};
    g.pivot.target = h.pivotUp;
    g.pivot.cam = cam_->target().mat;
    g.pivot.comp_pos = h.move[0];
    g.pivot.comp_a = h.move[1];
    g.pivot.comp_b = h.move[2];
    // Platform_TransformPoint 0x3533c10 without a platform: the point itself.
    g.pivot.e18_xf = c.pivot_e18;
    g.pivot.out_cam = cam_->target().mat;
    g.query_blend = g.query_out = true;
    g.m1_h = t_.m1_h;
    // The mode 1 component is the HeroTraversalTracker: charge jump charge +0x2fc while +0x76e bit 0 (0xf34cb0).
    g.m1_target = (h.tracker[0x76e] & 1) ? at<float>(h.tracker, 0x2fc) : 0.0f;
    g.m1_cfg = &t_.m1_cfg;
    // Mode 2: the camera matrix (HeroCameraManager vf 0x78 0x1058fd0, the rotation of vf16 0x1059030). Without
    // platforms the local A / B transforms are the identity; GTA has no camera volumes (0xf7cac0 leaves 0).
    cam::Mode2Game& m2 = g.m2;
    m2.a_actor = row3(h.actor, 3);
    m2.a_xf = c.m2_a_local;
    m2.b_comp = h.crawlNormal;
    m2.b_xf = c.m2_b_local;
    m2.calls = &upChecks_;
    const msm2::Mat4& m = cam_->matrix();
    for (int i = 0; i < 3; i++) {
        const msm2::Vec3 r = row3(m, i);
        m2.m1[3 * i] = m2.m2[3 * i] = r.x;
        m2.m1[3 * i + 1] = m2.m2[3 * i + 1] = r.y;
        m2.m1[3 * i + 2] = m2.m2[3 * i + 2] = r.z;
    }
    m2.cfg_a = &t_.m2_cfg[0];
    m2.cfg_b = &t_.m2_cfg[1];
    cam::Mode6Hero m6;
    m6.actor = &h.actor;
    m6.tracker = h.tracker;
    m6.beamMove = h.beamMove;
    m6.beamMoveAlong = h.beamMoveAlong;
    m6.base = h.beam;
    m6.baseIdle = m6.idle = h.beamIdle;
    m6.baseCharge = m6.idleCharge = h.beamCharge;
    m6.camera = cam_->matrix();
    g.m6 = cam::Mode6_Queries(c, m6);
    g.m6.cfg[0] = m6Cfg_;
    g.m6.cfg[1] = &t_.m7_cfg;
    // Mode 0xb (the web strike): the hero's actor stands for the camera manager's and the module's entity, the
    // camera object's matrix is the camera's (no platform), the config is the holder's +0xd40 (camera.tct5).
    if (c.mode == 0xb) {
        g.mb.target = h.strikeTarget;
        g.mb.target_pos = h.strikeTargetPos;
        g.mb.hero_pos = g.mb.entity_pos = row3(h.actor, 3);
        g.mb.cam = cam_->matrix();
        g.mb.cfg = &config(t_.holder[(0xd40 - 0xb00) / 8]);
        g.mb.calls = &cam_->swingCalls();
    }
}

bool GtaCameraWorld::UpChecks::upHit(uint32_t probe, const msm2::Vec3& a, const msm2::Vec3& b, msm2::Vec3& hit) {
    msm2::Vec3 from, to;
    if (pending && probe == handle && hero->frame == issueFrame + 1) {
        pending = false;
        cam::Mode2_UpCheckSegment(this->a, this->b, from, to);
    } else {
        cam::Mode2_UpCheckSegment(a, b, from, to);
    }
    return world->ray(from, to, hit);
}

uint32_t GtaCameraWorld::UpChecks::upIssue(const msm2::Vec3& a, const msm2::Vec3& b) {
    this->a = a;
    this->b = b;
    issueFrame = hero->frame;
    pending = true;
    return ++handle;
}

void GtaCameraWorld::position(cam::MoverPosGame& g, bool collide) {
    g.hero = &cam_->controller();
    g.late.view = cam_->matrix();
    g.late.out_cam = cam_->target().mat;
    g.late.query_blend = g.late.query_out = true;
    if (!collide) return;
    g.coll = &cam_->collision();
    query_.enable(h_.collision);
    query_.game({h_.platform, {}});
    g.cg.query = &query_;
    g.cg.speed = 1.0f;
    g.cg.gdt = h_.dt;
}

void GtaCameraWorld::frameA(const cam::FollowCameraMover&, cam::MoverFrameAGame& g) {
    g.clk = h_.frame;
    g.clkb = h_.frame + h_.frameGap;
    g.cam_q = cam_->target().turn;
    g.input.act_x = h_.stickX;
    g.input.act_y = h_.stickY;
    g.input.snap = t_.stick_snap != 0;
    position(g.pos, false);
}

void GtaCameraWorld::frameB(const cam::FollowCameraMover& mv, cam::MoverFrameBGame& g) {
    cam::MoverStepGame& s = g.step;
    std::memcpy(s.curve_str, t_.curve_str, sizeof s.curve_str);
    s.curves = {curve(mv.stick_cfg.HorizontalSpeedCurve), curve(mv.stick_cfg.VerticalSpeedCurve),
                curve(mv.stick_cfg.DiagonalSpeedCurve)};
    s.mods.camobj = t_.camobj;
    s.mods.pivot = cam::FollowCameraMover_Pivot(mv, cam_->blender().pos, cam_->target().mat);
    s.mods.frame = h_.frame + h_.frameGap;
    s.mods.basis_q = cam_->target().turn;
    cam::TargetFacingGame tg{};
    tg.time = h_.time;
    tg.frame = h_.frame;
    tg.cam_q = {0, 0, 0, 1};
    tg.gdt = h_.dt;
    int n = 0;
    if (HostFollower* f = cam_->follower()) {
        const msm2::Mat4& m = cam_->matrix();
        f->g = {};
        f->g.cmp_on = true;
        f->g.time = h_.time;
        f->g.vel = h_.vel;
        f->g.up = cam_->target().up;
        f->g.cam = cam_->target().mat;
        f->g.tgt[0] = {m.r[2].x, m.r[2].y, m.r[2].z, 0};
        f->g.tgt[1] = {m.r[3].x, m.r[3].y, m.r[3].z, 1};
        f->tg = tg;
        mods_[n++] = f;
    }
    HostSettle* ovr[HostCamera::kOverrideSlots];
    int k = 0;
    for (int i = 0; i < HostCamera::kOverrideSlots; i++)
        if (HostSettle* o = cam_->overrideSlot(i)) {
            o->g = {h_.time, h_.vel, tg};
            ovr[k++] = o;
        }
    std::stable_sort(ovr, ovr + k, [](const HostSettle* a, const HostSettle* b) { return a->m.tf.priority < b->m.tf.priority; });
    for (int i = 0; i < k; i++) mods_[n++] = ovr[i];
    s.mod_list = mods_;
    s.n_mods = n;
    position(g.pos, true);
}

void GtaCameraWorld::settings(cam::CameraSettingsSet& set, cam::CameraSettingsState& st) {
    const cam::FollowCameraUserConfig* a[CameraTuning::kAssets];
    for (int i = 0; i < CameraTuning::kAssets; i++) a[i] = t_.asset_addr[i] ? &t_.assets[i] : nullptr;
    set = {a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]};
    st.comp = h_.settingsComp;
    st.wingsuit = (h_.macro >> 28) & 1;
    st.swing_state = h_.settingsSwing;
}

void GtaCameraWorld::moverConfig(cam::MoverConfigSet& set, cam::MoverConfigState& st) {
    const cam::CameraStickConfig* s[CameraTuning::kSticks];
    for (int i = 0; i < CameraTuning::kSticks; i++) s[i] = t_.stick_addr[i] ? &t_.sticks[i] : nullptr;
    set = {s[0], s[1], s[2], s[3], s[4], s[5], s[6]};
    st.flag = (h_.macro & 0x10000) != 0;
    st.f128 = h_.stickF128;
    st.comp = h_.stickComp;
}

ZipCamera::Reaim ZipCamera::reaim(const msm2::Vec3& dir, bool toEntity, bool f305, double time) {
    if (toEntity) unhosted("web-zip camera re-aim toward an entity target (+0x2fc / +0x2fd)");
    const cam::SwingCam& s = cam_.controller().swingcam;
    cam::WebZipReaimIn in{};
    in.dir = dir;
    in.f305 = f305;
    in.camera = cam_.matrix();
    in.default_pitch = t_.assets[0].VelocityFollowData.DefaultPitch;
    in.swing_flag = s.was_active;
    in.sc_w = s.pclamp_w;
    in.sc_pitch = s.pclamp_pitch;
    const cam::WebZipReaimOut o = cam::WebZip_CameraReaim(in);
    Reaim r{o.f310, o.add, 0};
    if (!o.add) return r;
    r.handle = cam_.settleSlot(0, o.desc, time);
    if (!r.handle) return r;
    cam_.swingPitchToTarget();
    cam_.followerInputNow(time);
    return r;
}

void ZipCamera::exit(bool tweak) {
    cam_.targetMode(1, 2);
    cam_.clearMode(1);
    if (tweak) cam_.swingZOverride({std::bit_cast<float>(0x3fcccccdu), std::bit_cast<float>(0x3faa3d71u), -1.0f, -20.0f,
                                    1.5f, -8.0f, -25.0f, 8.0f});
}

void GtaCameraWorld::targetInputs(cam::CameraTargetInputs& in) {
    const cam::CameraTargetSource& s = cam_->targetState().src;
    if (s.mode == 2 || s.mode_b == 2) unhosted("camera target mode 2 (animation value cm+0x384)");
    const msm2::mover::MoverStandard& m = *h_.mover;
    in.actor = h_.actor;
    in.smooth_target = m.smoothTarget;
    in.smooth_target.y += h_.lift;  // [ours] stairs.h
    in.height_ground = m.heightGround;
    in.height_c = m.heightC;
    in.valid_b = m.pubValidB != 0;
    in.point_b_y = m.pubPointB.y;
    in.contact_time = m.contactTime;
    in.contact = m.f1a8 != 0;
    in.contact16c = m.contact16c;
    // No MSM2 platforms: the surface turn (mover +0x72c) and rotation are identity, its velocity and id 0.
    in.surface_turn = in.surface_rot = {0, 0, 0, 1};
    in.lift = (h_.macro & 0x800) == 0;
}

}  // namespace msm2host
