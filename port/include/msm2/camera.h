// MSM2 traversal camera port (docs/re/swing-camera.md). Functions keep the original's names and argument
// order; results of engine queries the originals make (component lookups, hero state, clocks) come in
// through SwingCamWorld, filled by the host (the GTA plugin, or a test from a recording).
#pragma once
#include <vector>

#include "msm2/camera_config.h"
#include "msm2/camera_layout.h"
#include "msm2/math.h"

namespace msm2::camera {

// Actor local clock fields (actor +0x90): 0x28a5340 gives (clock - start) * (double)rate + base.
struct ActorClock {  // 0x18
  float rate;
  uint32_t pad;
  double start, base;
};
static_assert(sizeof(ActorClock) == 0x18);
double ActorTime(const ActorClock& a, double clock);

struct CameraSettleDesc;

// The HeroCameraManager (cm = [m+0x10]) and aim context calls of SwingCam::Update whose results the rest of the
// update reads, made at the point the original makes them.
struct SwingCamCalls {
  // 0xf77ad0: handle h (m.h_120) resolves to the aim context class 0xae74760.
  virtual bool aimLive(uint32_t h) = 0;
  // 0xf77ad0 on the live aim context h: 0x9ad7c0(ctx, dir), then ctx vf 0x80(a, b, c).
  virtual void aimUpdate(uint32_t h, const Vec3& dir, float a, float b, float c) = 0;
  // 0xf77ad0: 0x105fce0(cm, &handle, 0, d); the handle, 0 when refused.
  virtual uint32_t aimCreate(const CameraSettleDesc& d) = 0;
  // 0xf73890 for a nonzero m.h_120 = h: when h resolves, 0x105c380(cm, 0, 0) if cm+0x220 == h, else 0x29ba570.
  virtual void aimRelease(uint32_t h) = 0;
  // BaseOffset: 0x105f7f0(cm), the Follower's input time set to now.
  virtual void inputNow() = 0;
  // 0x105e120 as SwingCam_Pitch reads it (active only): the follow camera is the active camera, no override slot
  // is live and the Follower is idle.
  virtual bool followActive() = 0;
  // 0x29bd7b0(&m.h_120) after BaseOffset: the handle resolves.
  virtual bool resolves(uint32_t h) = 0;
  virtual ~SwingCamCalls() = default;
};

// Engine query results read by the SwingCam module during one update.
struct SwingCamWorld {
  SwingCamCalls* calls = nullptr;  // SwingCam_Update, SwingCam_BaseOffset and SwingCam_WallRunAim
  // HeroStateSwingLocal component of the hero, when it exists (looked up by 0xf76160 / 0xf75c60).
  bool has_swing = false;
  float swing_turn_rate = 0;  // HeroStateSwingLocal +0x634, deg/s, signed
  // Wingsuit glide component of the hero (0xb2600d0), read by the X offset 0xf76160 while gliding.
  bool has_glide = false;
  Vec3 glide_vel;          // +0x530 (x, z used: 0x143cac0)
  float glide_turn = 0;    // +0x560 (0x143cd00)
  float glide_774 = 0;     // +0x774 (0x143ccf0)
  uint8_t glide_state = 0; // +0x770 (0x143cbc0)
  // 0x105e120 as SwingCam_Pitch reads it (SwingCam_Update takes it from calls->followActive()).
  bool follow_active = true;
  // Pitch clamp 0xf739a0 against camera pitch-limit volumes, replayed: null when no volume applies.
  struct PitchClamp {
    float out, w, pitch;  // result pitch, m+0x2e4, m+0x2e8
  };
  const PitchClamp* pclamp = nullptr;
  // 0xf73510: the slipstream target context (asset cfg+0x384, lookup 0x3093c20) exists and is current.
  bool slipstream_active = false;
  // Clocks of the StateValue m+0x20 (0x3676890 / 0x3676910 / 0x3676990): game clocks (f64 at img+0xc10e6e0,
  // img+0xc10e6f8), and for a value bound to an actor (flag 8) the actor's clock fields when its handle
  // resolves (actor_live; else the game clock).
  double clock = 0, clock_6f8 = 0;
  ActorClock actor{};
  bool actor_live = false;

  // Airborne sub-state (0xf78a50, 0xf785d0, 0xf77ad0).
  Vec3 air_104, air_110, air_11c;  // vectors of the m.h_air component
  bool air_hit = false;            // query 0x9bf480 at the actor position
  float air_dist = 0;              // its output (m.air_dist) when it hits
  Quat air_q;                      // 0x35137d0 of the m.h_vel component
  Vec3 air_cfg[3];                 // air camera config (0x107d200 of m.h_cfg) vectors +0x40, +0x70, +0xa0
  uint32_t aim_h = 0;              // m.h_aim after its lookup (by type 0xb1f48c0 when stale)
  bool aim_88 = false;             // that component's +0x88
  float aim_f50 = 0;               // 0xf50bd0 of it, read when !aim_88, sub-state 1 and elapsed > 1.1*dt
};

// 0xf75120: FOV channel (m.fov, m.fov_vel).
// The module's init vf0 0xf74020 (FollowController init 0xf7c4f0 at a camera's construction) over the state of a level
// start: its fields set to their initial values and the sub-state StateValue (+0x20) to 0xff, changed at `now` (the
// actor clock). The handles (+0xc..+0x1c, +0x28, +0x10c..+0x118, by the base init 0xf7bd10 and the component lookups)
// and the block pointer +0x30 (0xf74570) are the camera's and stay.
void SwingCam_Init(SwingCam& m, float now);
void SwingCam_Fov(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf76160: X offset (m.x). Wingsuit branch not ported (aborts).
void SwingCam_XOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w);
// 0xf76630: Y offset (m.y_raw, m.y) and dive Y blend (m.dive_y).
void SwingCam_YOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf76cf0: Z offset (m.z), Z bump (m.bump) and swing tweak (m.tweak*).
void SwingCam_ZOffset(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg);
// 0xf75470: pitch (m.pitch, degrees) toward m.pitch_target.
void SwingCam_Pitch(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, bool snap,
                    const SwingCamWorld& w);
// 0xf75c60: roll target (m.roll, degrees) and its spring triple (m.roll_gain/damp/speed). Wingsuit
// glide branch not ported (aborts).
void SwingCam_Roll(SwingCam& m, float dt, bool active, const HeroSwingCameraConfig& cfg, const SwingCamWorld& w);
// 0xf77810: base offset (m.base toward m.base_to, sub-state StateValue m.sub), the airborne sub-state
// (0xf78a50 directions, 0xf785d0 target, 0xf77ad0 wall-run aim context) and the Z override timer.
void SwingCam_BaseOffset(SwingCam& m, const HeroSwingCameraConfig& cfg, float dt, const SwingCamWorld& w);
// 0xf78a50 (m, changed, dt): airborne directions (m.air_*), no-op unless m.air.
void SwingCam_AirDirs(SwingCam& m, bool changed, float dt, const SwingCamWorld& w);
// 0xf785d0 (m, cam, changed, dt): airborne base_to.
void SwingCam_AirTarget(SwingCam& m, const Mat4& cam, bool changed, float dt, const SwingCamWorld& w);
// 0xf77ad0 (m, changed, cam, dt): wall-run aim context while airborne.
void SwingCam_WallRunAim(SwingCam& m, bool changed, const Mat4& cam, float dt, const SwingCamWorld& w);
// 0xf73510: blend of the result block toward the slipstream camera context (m.slip_w). No-op unless the
// context is active; the active body is not ported (aborts).
void SwingCam_Blend(SwingCam& m, CamBlock& blk, const HeroSwingCameraConfig& cfg, float dt, const SwingCamWorld& w);

// Engine query results read by SwingCam::Update 0xf74650 itself.
struct SwingCamUpdateGame {
  // Hero state classes: current state (0x36742d0) is HeroStateSwingLocal / WingsuitGlideLocal / FallLocal
  // with +0x3a8 set; state 0x3674340 derives from HeroStateJump / is WallRunIdle / is a corner state
  // (WallRunCornerHook or 0xb24c040).
  bool swing = false, wsglide = false, fall_dive = false, jump = false, wallrun_idle = false, corner = false;
  uint32_t hero_flags = 0;  // HeroCharacter +0x7d0: bit 2 air, bit 28 wingsuit
  Vec3 vel;                 // velocity object vf 0x80
  // HeroStateSwingLocal values, read while m.swinging: +0x598, +0x5bc, mode tests 0x13396f0 / 0x1339710 /
  // 0x1339700, and the two outputs of 0x1339460.
  Vec3 swing_vel, swing_dir;
  bool mode1 = false, mode3 = false, mode2 = false;
  float swing_e0 = 0, swing_angle_raw = 0;
  bool ws_flag = false;  // 0x1442db0(wingsuit glide state)
  float ws_29c = 0;      // wingsuit glide state +0x5e8
  Mat4 actor_mat, cam_mat;  // h_actor transform (identity without it), HeroCameraManager vf 0x80
  // HeroCameraManager 0x105d280 (FollowModifierFollower_SinceInput); cam_q_dive: the same after the dive-start
  // reset 0x1061950 (input_time 0), read instead when the dive starts this frame.
  float cam_q = 0, cam_q_dive = 0;
};

// HeroCameraManager calls made by SwingCam::Update, for the host to apply.
struct SwingCamUpdateOut {
  bool dive_start = false;   // 0x1061950 (active, dive began this frame)
  bool pitch_set = false;    // active: 0x10611f0(pitch) and 0x1061260(m.resp0, m.resp1, m.resp2)
  float pitch = 0;
  bool deactivate = false;   // 0x105c440, 0x105f7f0 and the h_120 release in 0xf73890
  bool roll_set = false;     // 0x9be2c0 on the camera +0x1a8 object (past the !was_active && !active return)
  float roll[4] = {};        // its m.roll, m.roll_gain/damp/speed
};

// 0xf74650 SwingCam::Update(m, dt, active, snap): hero state flags and timers, the sub-updates above, the
// result block (written to `blk`, the game's *(m+0x30)) and the pitch / roll hand-off to the camera.
void SwingCam_Update(SwingCam& m, float dt, bool active, bool snap, const HeroSwingCameraConfig& cfg, CamBlock& blk,
                     const SwingCamUpdateGame& g, const SwingCamWorld& w, SwingCamUpdateOut& out);

// Inputs read by the camera stick update 0x3345800.
struct CameraStickInput {
  bool device = true;    // the mover's player has an input device (else stick x, y = 0 and nothing else)
  bool gate = true;      // 0x33612d0: camera input allowed
  float act_x = 0;       // input action 0x5404c1eb value (right stick X, 0x29de7d0)
  float act_y = 0;       // input action 0x2303f17d value (right stick Y)
  bool invert_x = false, invert_y = false;  // settings *(img+0xc241380) vf 0x68 / vf 0x58
  bool unclamped = false;  // global img+0xbb50cf8
  bool snap = false;       // global img+0xbb50cf9: snap the stick angle to 4 sectors (0x3489b70)
};

// 0x3345800 FollowCameraMover input: stick x/y, polar form and ring buffers. Aborts on the
// img+0xbb50cf8 invert path (0x3489aa0) and on the vf 0x88 call (mv.f399 with magnitude < 0.07).
void FollowCameraMover_Input(FollowCameraMover& mv, const CameraStickInput& in);

// 0x3361540: CameraCurve value at x (linear between the points around x; (0,0) and (1,1) outside).
float CameraCurve_Eval(float x, const CameraCurve& c);
// 0x3361230 (with 0x33616c0): camera turn speed (deg/s) for stick (x, y) held for `hold` seconds, from the
// mover's stick config copy (mover+0x70) and its three curves.
void CameraStick_Speed(const CameraStickConfig& cfg, const CameraStickCurves& cv, float hold, float x, float y,
                       float* out_x, float* out_y);
// 0x33611f0: scales the turn speed by fov * 57.29578 / max(BaseFOV, 3) when RelativeToFOV is set (cfg is the
// mover's source config at mover+0x50, may be null).
void CameraStick_FovScale(const CameraStickConfig* cfg, float fov, float* x, float* y);

// vf 0xa0 0x3343200: refreshes the stick config copy mv.stick_cfg from cfg (mover vf 0x58 config or mv+0x50):
// speeds scaled by speed_scale and h_scale, turn accelerations by max(speed_scale, 0.1). A curve ref whose asset
// id differs is set by asset path (0x390b7e0 / 0x390bb10 / 0x390b6a0): length and id from cfg, the string
// storage pointer from curve_str (engine allocation, horizontal / vertical / diagonal).
void FollowCameraMover_RefreshStickConfig(FollowCameraMover& mv, const CameraStickConfig& cfg,
                                          const uint64_t curve_str[3]);
// vf 0x98 0x3342c50: moves the turn speed (mv.turn_vx/vy, rad/s) toward the target (tx, ty) with TurnAccel
// (accelerating, mv.turn_acc ramps by TurnAccelAccel) or the rate from 0x33462d0 (slowing down).
void FollowCameraMover_TurnVel(FollowCameraMover& mv, float tx, float ty, float dt);
// 0x33462d0: deceleration rate (deg/s^2), TurnDecel unless a look-at point is set (that branch aborts).
float FollowCameraMover_TurnDecel(const FollowCameraMover& mv, float decel, const Vec3& vel, const Vec3& target);

// 0x3345fc0 with 0x3346710: integrates the turn speed (blended toward mod_vx/vy by mod_w) into yaw/pitch,
// wraps to [-pi, pi) and clamps to the yaw/pitch limits. Assumes the camera has no
// CameraRotationLimiterBase component. gyro_setting = game setting 0x26 or global 0x14c200750.
void FollowCameraMover_Integrate(FollowCameraMover& mv, float dt, bool gyro_setting);
// vf 0xb0 0x33433e0: basis * R(pitch about basis row 0) * R(yaw about basis row 1); the result is written
// to the camera transform (0x2cf64f0).
Mat3 FollowCameraMover_Rotation(const FollowCameraMover& mv);

// 0x8a2460: row-vector product a*b, out[i][j] = (a[i].x*b[0][j] + a[i].y*b[1][j]) + a[i].z*b[2][j], with the
// original's operand orders (row 1 adds its first two terms the other way round; NaN payloads follow them).
Mat3 MulMat3(const Mat3& a, const Mat3& b);

// A FollowModifier component of the camera object (Camera2::FollowModifier*), run by 0x999ae0 in ascending
// priority (+0x48) order. All ported modifiers keep the default vf 0x58 (returns false).
class FollowModifier {
 public:
  virtual ~FollowModifier() = default;
  // vf 0x50: reads ctx.out (the Follower first copies ctx.in over it), writes the target yaw/pitch and the
  // time to reach them into ctx.out; true when it drives the camera.
  virtual bool Update(FollowModCtx& ctx, bool last) = 0;
  // vf 0x60: fade-out time (+0x168).
  virtual float FadeTime() const = 0;
};

// Game values read by 0x999ae0.
struct FollowModsGame {
  uint64_t camobj;  // camera object pointer, copied into the context
  Vec3 pivot;       // mover vf 0xd8 (0x3343c00)
  uint32_t frame;   // frame counter 0x14c10e708
  Quat basis_q;     // camera object vf 0xa0, applied by 0x3347190 once per frame
};

// 0x3347190: once per frame (mv.basis_frame != frame) basis = MulMat3(basis, QuatToMat(q)).
void FollowCameraMover_UpdateBasis(FollowCameraMover& mv, uint32_t frame, const Quat& q);
// The context view 0x999ae0 builds from the mover (flags 0).
FollowModView FollowCameraMover_ModView(const FollowCameraMover& mv, const Vec3& pivot, float tx, float ty, float dt);
// vf 0xe8 0x999ae0: runs the modifiers (mods[0..n), sorted) on a context built from the mover; when one is
// active, mod_vx/mod_vy = wrapped (target - current) / time and mod_w = 1, else mod_w fades as
// powf(MoveTowards(mod_fade, 0, 1/mod_time, dt), 1.25) while the stick is held, 0 otherwise.
void FollowCameraMover_Modifiers(FollowCameraMover& mv, float tx, float ty, float dt, const FollowModsGame& g,
                                 FollowModifier* const* mods, int n);

// Game queries made by FollowModifierFollower vf 0x50 (0x9aa660).
struct FollowerGame {
  uint8_t state;  // 0x3603d40 (2 disables the modifier)
  bool cmp_on;    // component vf 0x60 in 0x9abdf0, only queried while roll_src != 0
  double time;    // game time 0x14c10e6e0
  Vec3 vel;       // camera object vf 0x68 (target velocity)
  Vec3 up;        // row 1 of camera object vf 0x58, read when !use_ctx_up
  Mat4 cam;       // camera object vf 0x58, read on the look-ahead path
  Vec4 tgt[2];    // target object +0x20 (facing) and +0x30 (position), look-ahead path only
};

enum class FollowerStep { Inactive, TargetFacing };

// 0x9aa660 up to the FollowModifierTargetFacing call: returns TargetFacing when the original goes on to call
// 0x9ad3c0 on the same context (and returns true), Inactive when it returns false.
FollowerStep FollowModifierFollower_Prepare(FollowModFollower& m, FollowModCtx& ctx, bool last,
                                            const FollowerGame& g);

// 0x3112b60: ProfileStep on the wrapped difference: Wrap(ProfileStep(0, Wrap(x1 - x0), ...) + x0).
float AngleProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                       float* outT);
// 0x3113380: SpringStep on the wrapped difference: Wrap(SpringStep(0, Wrap(x1 - x0), ...) + x0).
float AngleSpringStep(float x0, float x1, float* vel, float c1, float c2, float maxRate, float dt);

// Which vf 0x98 (reset) the TargetFacing code dispatches to.
enum class FollowModKind { TargetFacing, Follower, TargetSettle };
// vf 0x98: TargetFacing 0x9ad6c0 zeroes the speeds and loading and sets the previous yaw / pitch to 1e30; the
// Follower's also sets roll_time 100 and zeroes roll_src and yaw_offset_vel.
void FollowModifier_Reset(FollowModTF& m, FollowModKind kind);

// Game queries made by FollowModifierTargetFacing vf 0x50 (0x9ad3c0).
struct TargetFacingGame {
  bool loading;    // +0x1bf || GameLoadSystem vf17 (0x14cea00)
  double time;     // game time 0x14c10e6e0
  uint32_t frame;  // global 0x14c10e6f4
  Quat cam_q;      // camera object vf 0xa0, read for target type 1 with rotate_dir
  double gdt;      // frame time 0x14c10e6e8, read by the end-speed types (3-5, 8)
  bool t8_ent;     // type 8: target entity resolved and bone >= 0
  Vec3 t8_pos;     // type 8: bone position (0x36b0b70)
  Mat4 t8_obj;     // type 8: matrix of the object [[+0x10]]
};

// 0x9ad3c0: stick breakout / min active time, target step 0x9ae260 (types 0, 1 and 8), move step 0x9af8d0
// writing ctx.out yaw/pitch and their speeds, completion. Returns the target step's result. Aborts on paths
// the recordings never reach (other target types, component weight, 0x9b0010).
bool FollowModifierTargetFacing_Update(FollowModTF& m, FollowModKind kind, FollowModCtx& ctx,
                                       const TargetFacingGame& g);

struct TargetSettleGame {
  double time;  // game time 0x14c10e6e0
  Vec3 vel;     // camera object vf 0x68
  TargetFacingGame tf;
};

// FollowModifierTargetSettle vf 0x50 0x9b0430: restarts the settle delay while the target moves (mode 1),
// also while turning (mode 2), or on stick input; after the delay runs TargetFacing and returns true.
bool FollowModifierTargetSettle_Update(FollowModSettle& m, FollowModCtx& ctx, bool last, const TargetSettleGame& g);

// CameraCollisionLine +0xb8..+0x2c8, written by its world query vf 0x58: distance samples (fractions of the
// offset length) where the line enters (hit 0) or leaves (hit 1) soft geometry, read by vf 0x68 0x334c4c0.
struct CollisionLine {
  struct Sample {
    float v;
    uint8_t hit;
    uint8_t pad[3];
  } e[64];
  uint32_t n;
  float first;  // +0x2bc first entry sample, 1 without one
  float lim;    // +0x2c0 last exit sample, 2 without one
  uint8_t pad2[4];
};
static_assert(sizeof(CollisionLine) == 0x210 && offsetof(CollisionLine, n) == 0x200 &&
              offsetof(CollisionLine, first) == 0x204 && offsetof(CollisionLine, lim) == 0x208);

// CameraCollisionLine fields read by its query: +0x74 enabled, sphere sweep radii +0xb0 (target distance and
// samples) and +0xb4 (limit distance).
struct CollisionLineCfg {
  bool enabled = false;
  float r_target = 0, r_limit = 0;
};
// One hit of a sphere sweep: CollResult_HitPosition 0x2bf1a40, CollResult_HitFlags 0x2bf1880 (bit 6: soft
// geometry the camera may enter).
struct CollisionHit {
  Vec3 pos;
  uint32_t flags;
};
// The objects a sweep of 0x334a440's filters tests: every one, or, while the hero rides a moving surface, all but
// the surface's actor and its attached children (0x334a9f0 collects them), or only those (filter +0x14 bit 0).
enum class SweepSet : uint8_t { All, NotPlatform, Platform };
// Sphere sweeps 0x2c00950 (world 0x9f57530) with the filter 0x334a440 builds: layer 0xb, flags 0x20, the camera
// actor's collision group (+0x78), the hero actor and its rigid body ignored, and the set.
class CollisionSweeps {
public:
  virtual ~CollisionSweeps() = default;
  // Every hit of the sweep in result order; false when the sweep returns no result.
  virtual bool sweep(const Vec3& from, const Vec3& to, float radius, SweepSet set, std::vector<CollisionHit>& hits) = 0;
};
// vf 0x58 0x334bcd0 (GetMaxAvailableDistance)(line, from, dir, margin, &a, &b, filter, min_dist): a = distance
// along dir to the nearest hit of the r_target sweep from near `from` out to from + dir, b = the same for the
// r_limit sweep (only when the first returned a result), both less margin and starting at |dir|; soft geometry
// counts only within 0.35 of the end and otherwise adds entry samples, and a reverse r_target sweep adds its exit
// samples; then 0x334c7d0. Hits nearer than min_dist are ignored. Without cfg.enabled only a, b, n, first and lim
// are reset.
void CameraCollisionLine_Query(CollisionLine& line, const CollisionLineCfg& cfg, const Vec3& from, const Vec3& dir,
                               float margin, float min_dist, SweepSet set, float& a, float& b, CollisionSweeps& w);
// 0x334c7d0: sorts the samples, drops the ones nested inside another entry / exit pair, sets first and lim.
void CollisionLine_Finish(CollisionLine& l);

// 0x334c4c0 (CameraCollisionLine vf 0x68): the non-snap collision scale s adjusted to the samples; tgt is the
// query target scale.
float CollisionLine_Clamp(const CollisionLine& l, float s, float tgt);

// Reads of vf 0x60 0x334a440.
struct CollisionQueryGame {
  bool platform = false;  // 0x35357e0(hero actor) resolves its rider's moving surface
  Vec3 offset{};          // camera target vf 0x98 (CameraTargetManual +0xb8)
};
// vf 0x60 0x334a440: vf 0x58 over every object, or on a platform over all but it, then from `from` - g.offset over
// only it; d_target / d_limit are then the minimum of the two (vminss) and the line is the second query's.
void CameraCollision_Query(CollisionLine& line, const CollisionLineCfg& cfg, const CollisionQueryGame& g,
                           const Vec3& from, const Vec3& dir, float margin, float min_dist, float& d_target,
                           float& d_limit, CollisionSweeps& w);

// World query vf 0x60 0x334a440 of the collision component (CameraCollision_Query): from = mv.pivot, dir =
// mv.off_world, margin = component radius (+0x48), min_dist = mv.coll_f364. Returns the CameraCollisionLine samples
// it leaves.
class CollisionQuery {
public:
  virtual ~CollisionQuery() = default;
  virtual const CollisionLine& query(const Vec3& from, const Vec3& dir, float margin, float min_dist, float& d_target,
                                     float& d_limit) = 0;
};
// Game queries of CameraCollisionBase vf 0x50 (0x3349f90).
struct CollisionGame {
  CollisionQuery* query;  // vf 0x60
  float speed;            // 0x29838f0
  double gdt;             // global 0x14c10e6e8
};

// Engine reads of the mode 3 (WallPerch) late update 0xf7ab40.
struct PerchLateGame {
  Vec3 a, b;           // perch frame of the module +0x20 entity: position 0x3536b80(+0x30), direction 0x3536740(+0x24)
  bool posed = false;  // 0xf7bbf0 finds an actor and it has component 0xba9e3a0
  Vec3 pose[2];        // while posed: the two 0xf7b490 animation offsets (clip by yaw side and pitch range), in call order
  bool stand = false;  // the actor of module +0x18 is live and its +0x68 is 0
};
// Engine reads of the FollowController late update 0xf7f6d0.
struct FollowLateGame {
  Mat4 view;     // HeroCameraManager vf 0x80 matrix (row 2: perch view direction)
  Mat4 out_cam;  // vf 0x120 matrix, read by the Output pivot
  PerchLateGame m3;
  bool query_blend = false, query_out = false;  // FollowController_Blend queries
};

// Game inputs of the position chain vf 0xb8 (0x3343510).
struct MoverPosGame {
  Vec3 target;           // 0x3333780 (pivot target position)
  Mat4 cam;              // camera object vf 0x58 (pivot frame)
  Mat4 look;             // camera matrix [[mv+0x10]]
  CameraCollision* coll; // collision component of the camera actor, null without one
  CollisionGame cg;
  FollowController* hero = nullptr;  // 0x33435d0: controller (cm+0x3a8) of the hero's HeroCameraManager when it resolves
  FollowLateGame late;               // its late update inputs
};

// vf 0xd8 0x3343c00: target + pivot_off in the camera object frame; the previous pivot if not finite.
Vec3 FollowCameraMover_Pivot(const FollowCameraMover& mv, const Vec3& target, const Mat4& cam);
// vf 0xc0 0x99a0d0 (0x33435d0 + extra distance): off_local blended between off_level and off_neg/off_pos by
// dot(view z, basis y), pivot, off_world = off_local rotated by look; coll_scale kept from growing the length.
void FollowCameraMover_Offset(FollowCameraMover& mv, const Mat4& look, const Vec3& target, const Mat4& cam);
// CameraCollisionBase vf 0x50 0x3349f90: out = woff scaled to the collision-limited length (query from `from`,
// hits nearer than min_dist ignored); scale smoothed with ExpDecay unless snap. lim_a / lim_b: +0x2d4 / +0x2d8 of the
// camera actor's LookCameraMover component 0xc200760, which is the mover (turn_vx / turn_vy).
void CameraCollision_Update(CameraCollision& c, bool snap, const Vec3& from, const Vec3& woff, float min_dist,
                            float lim_a, float lim_b, Vec3& out, float& scale, const CollisionGame& g);
// vf 0xc8 0x3343aa0: without collide, offset rotates with the change of off_world; with it, 0x334ae60.
void FollowCameraMover_Place(FollowCameraMover& mv, const Vec3& prev_world, bool snap, bool collide,
                             CameraCollision* coll, const CollisionGame& g);
// vf 0xb8 0x3343510: vf 0xc0 (first the late update of g.hero with dt, which can set lens_fov), vf 0xc8, then
// vf 0xd0: *pos = pivot + offset when finite (returns false otherwise).
bool FollowCameraMover_Position(FollowCameraMover& mv, float dt, bool snap, bool collide, const MoverPosGame& g,
                                float& lens_fov, Vec3* pos);

// Inputs of the mover step vf 0x78 (0x3345550).
struct MoverStepGame {
  CameraStickConfig cfg;             // mover vf 0x58 config, refreshed into mv.stick_cfg (vf 0xa0)
  uint64_t curve_str[3];             // curve ref string storage after the refresh (engine allocations)
  const CameraStickConfig* src_cfg;  // *(mv+0x50), FOV scaling; may be null
  CameraStickCurves curves;          // curves of mv.stick_cfg
  FollowModsGame mods;
  FollowModifier* const* mod_list;   // FollowModifier components, priority order
  int n_mods;
  bool gyro_setting;                 // game setting 0x26 or global 0x14c200750
};

// 0x3347250: false when mv.recenter is zero or the mover has no source config. Otherwise turns yaw / pitch
// toward the recenter direction (in basis space) with AngleProfileStep at the source config's
// ForceLookSettings rates, clears the request once both arrive, and returns true: Step then does nothing
// else and the camera rotation is FollowCameraMover_Rotation (vf 0xb0).
bool FollowCameraMover_Recenter(FollowCameraMover& mv, float dt, const CameraStickConfig* src_cfg);
// vf 0x78 0x3345550: stick config refresh, stick sign/hold, stick speed (deg/s, FOV scaled) in rad/s,
// FollowModifiers, the axis/mix blend toward mix_x/mix_y, TurnVel, Integrate; returns the rotation of vf 0xb0.
Mat3 FollowCameraMover_Step(FollowCameraMover& mv, float dt, float fov, const MoverStepGame& g);

// Inputs of the concrete mover vf 0x68 (0x9999c0).
struct MoverFrameAGame {
  uint32_t clk, clkb;          // globals 0x14c10e6f4 / 0x14c10e708
  Quat cam_q;                  // camera object vf 0xa0: basis update when mv.basis_frame != clkb
  CameraStickInput input;      // vf 0x80
  bool gyro_setting;           // setting 0x26 or global 0x14c200750: gyro vf 0x90 (not ported)
  MoverPosGame pos;            // position chain (look is taken from the camera matrix)
};
// Inputs of the concrete mover vf 0x70 (0x999a50).
struct MoverFrameBGame {
  MoverStepGame step;
  MoverPosGame pos;
};

// 0x2983b20: lens_fov (camera component +0x74, radians) = max(fov, 0.001) when fov is finite and in (1e-4, pi).
void Camera_SetFov(float& lens_fov, float fov);
// vf 0x68 0x9999c0, first mover pass of a frame: clock copy, basis update, stick input, rotation into cam,
// position chain (dt 0.001) without collision into cam, then lens_fov += mv.fov_add through Camera_SetFov. cam
// is the camera transform [[mv+0x10]]. Aborts on the up change 0x99ab50, gyro input and the FOV component.
void FollowCameraMover_FrameA(FollowCameraMover& mv, Mat4& cam, float& lens_fov, const MoverFrameAGame& g);
// vf 0x70 0x999a50, second pass: FollowCameraMover_Step (stick FOV scaling uses lens_fov) into cam, then the
// position chain with dt and `collide`.
void FollowCameraMover_FrameB(FollowCameraMover& mv, float dt, bool collide, Mat4& cam, float& lens_fov,
                              const MoverFrameBGame& g);
// vf 0xb0 into cam, then vf 0xb8 with dt 0, snap and collision, as the activation 0x3344360 ends.
void FollowCameraMover_Snap(FollowCameraMover& mv, Mat4& cam, float& lens_fov, const MoverPosGame& g);

// The mover's own virtuals the activation calls.
class MoverActivateCalls {
 public:
  virtual ~MoverActivateCalls() = default;
  // vf 0xd8 0x3343c00 with the camera's target object (FollowCameraMover_Pivot).
  virtual Vec3 pivot() = 0;
  // vf 0xf8 0x99a060: the Follower's default_pitch (deg), 0 without a Follower.
  virtual float defaultPitch() = 0;
  // vf 0xf0 0x999f60, the mover reset; own: the previous camera is the mover's own camera component.
  virtual void reset(bool own) = 0;
  // FollowCameraMover_Snap with the camera's target object.
  virtual void snap() = 0;
};

// Inputs of the activation: the camera system's activation desc and the cameras it reads.
struct MoverActivateGame {
  uint32_t flags;    // desc +0x70
  float time;        // desc +0x54 blend time
  Vec3 look;         // desc +0x48 look-at point (zero = none)
  float blend;       // 0x29838f0 of the mover's camera component
  bool prev;         // a previous camera component
  bool prev_own;     // it is the mover's camera component (0x29bd7b0 of mv+0x48)
  Mat4 prev_mat;     // its vf 0x58 matrix
  // The LookCameraMover component of the previous camera's actor (null without one; &mv for the own camera): its
  // turn speed is copied after the mover's own is cleared.
  const FollowCameraMover* prev_mover;
  Mat4 system_mat;   // 0x2985240(camera system, layer 0, 0, 1): the top node's matrix, read with flags bit 0
  bool target;       // 0x2983930 of the mover's camera component is non-null
  Mat4 target_mat;   // its vf 0x58 matrix
  Mat4 actor_mat;    // [[mv+0x10]] (the identity when null), read with flags bit 4
};

// FollowCameraMover vf12 0x999960 -> LookCameraMover vf12 0x3344360, the camera system's activation of the mover's
// camera: the basis (identity, kept with flags 0x2000, the target's with 0x800), a view direction (toward the
// desc look-at point from the pivot, the stored aim_dir, the previous camera's (or with flags bit 0 the camera
// system's) forward with its pitch limited near vertical, else the target's forward pitched by defaultPitch), yaw
// and pitch from it in the basis, turn speed and acceleration cleared (or the previous mover's turn speed), the
// reset, then the snap; up = (0, 1, 0) unless flags 0x2000 or 0x10. With a camera blend in (blend > 0, time > 1e-4,
// flags bits 0 and 4 clear) yaw, pitch and the snap are left out. Throws on the look-at solve (aim_pt set and a
// target).
void FollowCameraMover_Activate(FollowCameraMover& mv, const MoverActivateGame& g, MoverActivateCalls& calls);

// FollowController blocks. query_* are the HeroCameraManager camera queries of each blend
// (0x105e270 || 0x105e100); both blends snap their weight to 1 when the query is false or snap is set.
// 0xf7e8c0: blend = from -> mode block (by mode) at blend_w, offsets scaled; then the output blend.
void FollowController_Blend(FollowController& c, float dt, bool snap, bool query_blend, bool query_out);
// 0xf7fe80 (without override): out = out_from -> blend at out_w, offsets scaled.
void FollowController_OutBlend(FollowController& c, float dt, bool snap, bool query);
// Game inputs of 0xf7f790.
struct PivotGame {
  Quat q;       // component 0x35137d0 quaternion
  Vec3 target;  // Norm(component +0x60c)
  Mat4 cam;     // pivot modes 1 / 2 before the blend is done: HeroCameraManager vf 0x120 matrix
  Vec3 comp_pos, comp_a, comp_b;  // pivot mode 1 with pivot_from_follow: component +0x2d4, +0x3c4, +0x304
  bool xform_live = false;        // pivot mode 1: 0x3533c10 of pivot_from finds its transform object;
  Vec3 xform;                     // then pivot_from = its vf 0x50 result (replayed)
  Vec3 e18_xf;                    // pivot mode 5: 0x3533c10(0x35139d0(component), pivot_e18)
  Mat4 out_cam;                   // pivot mode 5: vf 0x120 matrix read by 0xf7c1c0
};
// 0xf7f790. Mode 0: pivot_vec = RotateToward(Norm(Rotate(pivot_vec, q)), target), or target when snap /
// pivot_reset. Modes 1 / 2: pivot_w springs to 1 and blends pivot_vec from pivot_from to a target pivot
// (camera-relative); done (or snap): pivot mode 0 (0xf7e4b0) with pivot_vec = target. Mode 3: pivot_vec
// rotated by q (identity when snap). Mode 5 aborts; other modes leave pivot_vec.
void FollowController_PivotVec(FollowController& c, float dt, bool snap, const PivotGame& g);
// 0xf7c1c0: mover pivot offset from pivot_vec by pivot_mode; cam = camera object vf 0x120 matrix.
Vec3 FollowController_Pivot(const FollowController& c, const Mat4& cam);
// The hero states' pivot requests; cam is the vf 0x120 matrix as for FollowController_Pivot.
// 0xf7de20(c, &up, b): pivot mode 3 + b along Norm(up).
void FollowController_PivotUp(FollowController& c, const Vec3& up, bool b);
// 0xf7e5f0(c, &p): pivot mode 5 at the world point p.
void FollowController_PivotPoint(FollowController& c, const Vec3& p, const Mat4& cam);
// 0xf7dfa0(c, gain, damp, rate); 0xf7e040(c) with -1.4, -30, 3: pivot mode 2, blending from the current pivot.
void FollowController_PivotRelease(FollowController& c, const Mat4& cam, float gain, float damp, float rate);
void FollowController_PivotRelease(FollowController& c, const Mat4& cam);
// 0xf7e220(c, follow): pivot mode 1, blending from the current pivot as a world point; world is vf 0x120 with
// flag 1 (the matrix with the camera actor's CameraTargetBlender position as translation).
void FollowController_PivotFromWorld(FollowController& c, const Mat4& cam, const Mat4& world, bool follow);
// 0xf7be60: lens FOV = out FOV in radians (Camera_SetFov), mover off_level / off_neg / off_pos and pivot_off;
// returns out.v[3], stored at camera object component +0x4c by 0x9bd8a0 (with -1 at +0x54/+0x58/+0x5c).
float FollowController_Output(const FollowController& c, const Mat4& cam, float& lens_fov, FollowCameraMover& mv);

// Camera effects (port/camera/effects.cpp) on the camera actor's transform m (rows X, Y, Z, translation). Apply
// steps the springs with dt * time_scale, stores the rotation in e.q and returns m * QuatToMat4(e.q) with m's
// translation (w = 1); Remove returns m times the inverse of e.q. active: 0x2983a60(component 0xbae3190 of the
// camera actor, 1) when the actor has that component, else true; false snaps the springs to their targets.
// 0x9be210: SpringStep(value, target, &vel, gain, damp, speed, dt).
void CameraEffectSpring_Step(EffectSpring& s, bool active, float dt);
// 0x9be2c0 / 0x9be3a0 / 0x9bd8a0: target, gain, damp, speed = v[0..3].
void CameraEffect_Set(EffectSpring& s, const float v[4]);
// 0x9bdfb0: rotation (roll + roll2) degrees about m's forward row.
Mat4 CameraRollEffect_Apply(CameraRollEffect& e, const Mat4& m, float dt, bool active);
// 0x9bdd90.
Mat4 CameraRollEffect_Remove(const CameraRollEffect& e, const Mat4& m);
// 0x9bd580: snaps when speed < 0 (Output sends -1); rotation pitch * (1 - min(|forward.y|, 1)) degrees about m's
// right row.
Mat4 CameraPitchEffect_Apply(CameraPitchEffect& e, const Mat4& m, float dt, bool active);
// 0x9bd370.
Mat4 CameraPitchEffect_Remove(const CameraPitchEffect& e, const Mat4& m);
// 0xf7ab40 (mode 3 module vf 0x10): view direction in the perch frame as yaw / pitch (deg); m3_side flips with
// hysteresis; while posed the pose direction is Slerp(pose[0], pose[1], pitch fraction), else (0, 0, 1);
// m3_dir follows it at weight m3_w (spring to 1, reset on the first update); m3_54 springs to 1.7 standing,
// else 1; mode_blocks[0] offsets (v[4..12]) = (m3_54 x, y, m3_54 z) of the direction.
void Mode3_LateUpdate(FollowController& c, float dt, const Mat4& view, const PerchLateGame& g);
// 0xf7f6d0 (HeroCameraManager vf31 0x1059b20): in mode 3 Mode3_LateUpdate, Blend(0, no snap) and Output;
// other modes nothing. Mode 5 (module +0xd00) aborts.
void FollowController_LateUpdate(FollowController& c, float dt, const FollowLateGame& g, float& lens_fov,
                                 FollowCameraMover& mv);

// Mode change blend table: HeroConfigManager [+0x48]+0xb00, defaults at +0x38, entries (0x1dc7930) at the
// relative array +0x48 (count +0x50).
struct ModeBlend {
  uint8_t pad[8];
  int32_t from, to;  // modes, 0 = any
  uint8_t pad2[8];
  float gain, damp, speed;
  uint8_t pad3[4];
};
static_assert(sizeof(ModeBlend) == 0x28);
struct ModeBlendTable {
  float gain, damp, speed;
  std::vector<ModeBlend> e;
};
// Engine reads of the mode selection 0xf7cd10 (components of the hero, FollowController handles h_db8).
struct ModeSelectGame {
  uint32_t macro = 0;         // HeroMacroState (h_db8[1]) +0x4c: vf 0x60 tests bits & mask
  bool indoor = false;        // 0x14543b0(actor)
  bool trk_3ec = false;       // HeroTraversalTracker 0xf30ee0: 1e-4 < +0x3ec
  bool trk_3f0 = false;       // HeroTraversalTracker 0xf31060: 1e-4 < +0x3f0
  uint8_t trk_770 = 0;        // HeroTraversalTracker +0x770
  bool state_8 = false;       // 0x119e2a0(HeroStateBase component, 8); false without the component
  uint8_t drag = 0;           // HeroStateGroundDragLocal 0x11bd190: 1 when it returns 0, 2 when 1, else 0
  bool aim = false;           // HeroAimManagerLocal +0x68
  bool transition = false;    // HeroTransitionManager (h_db8[2]) 0x1138750
  bool weapon_a = false;      // HeroWeaponManager (h_db8[3]) 0x115c6e0
  bool weapon_b = false;      // HeroWeaponManager 0x115b560
  bool cfg_554 = false;       // 0x107e0a0(HeroConfigManager (h_db8[5])) +0x554
  bool weapon = false;        // HeroWeaponManager 0x115c120(0) returns a weapon
  bool weapon_aim = false;    // its vf 0x428(aim): weapon camera mode 0x14 (not ported)
  uint32_t anim = 0;          // 0x28cc260(h_db8[0] component, 0x6341694), 0 without it
  bool volume = false;        // camera volume 0x9bcef0 with a config (vf 0x50): mode 9 (not ported)
  const uint64_t* holder = nullptr;  // [HeroConfigManager+0x48] qwords from +0xb00: mode configs, 0 = none
  uint64_t default_cfg = 0;          // address of the static camera config 0x14b1f6c40
  const ModeBlendTable* blend = nullptr;  // holder +0xb00; null: gain -3, damp -90, speed 3
};
// 0xf7cd10(c, dt, hold): picks the camera mode and config from the hero's macro bits (4 / 0x1000 swing and wall
// run: 8; 0x4000: 2; 0x10000: 3; 0x80000 / 0x100000: 6 / 7; airborne latch eb9 after mode 1: 8), forced_mode,
// pos_on and the script configs; when the mode, the config, z_scale_req or height_req changed (or ebd), and not
// hold, runs the mode change 0xf7da10 (blend gain / damp / speed from the blend table) and sets mode and cfg.
// Returns whether it did. Weapon (0x14) and camera volume (9) modes abort.
bool FollowController_ModeSelect(FollowController& c, float dt, bool hold, const ModeSelectGame& g);
// Result of the override camera selection 0xf7d710 (not ported: component queries): return value and the
// fields it writes when it returns true.
struct FollowOverrideSelect {
  bool changed = false;
  uint8_t out_hold = 0, override_ = 0;
  uint32_t h_override = 0;
};
// Up-check queries of the mode 2 module 0xf7a640 (Hero::AimContextWallCrawl), called where the original makes them.
struct Mode2Calls {
  // While B.y < 0.75: the query `probe` (module +0x2c) when it is live and done (0x2beead0, 0x2beeac0, Coll_GetResult
  // 0x2beea10), else IssueUpCheck 0xf7a420(A, B, 1) now; true with CollResult_HitPosition 0x2bf1a40 when it hit.
  virtual bool upHit(uint32_t probe, const Vec3& a, const Vec3& b, Vec3& hit) = 0;
  // IssueUpCheck 0xf7a420(A, B, 0) at the end of the update (Coll_IssueRay): the handle of the next query.
  virtual uint32_t upIssue(const Vec3& a, const Vec3& b) = 0;
  virtual ~Mode2Calls() = default;
};
// The segment IssueUpCheck 0xf7a420 casts from hero position A for surface normal B: 2 m up from A.y, 0.5 m out
// along B's horizontal direction when |B.y| < 0.75, else at A starting 0.5 m above (below when B.y < 0) A.
void Mode2_UpCheckSegment(const Vec3& a, const Vec3& b, Vec3& from, Vec3& to);
// Engine reads of the mode 2 (wall crawl) module 0xf7a640 while active. A is the hero position (the actor matrix
// translation, or the transform 0x3533c10 of module m2_a_local when that is nonzero), B the crawl surface normal
// (module +0x28 component +0x600, MoveProcessorGroundWallCrawl's, or the transform 0x3533ae0 of m2_b_local).
struct Mode2Game {
  Vec3 a_actor, a_xf, b_comp, b_xf;
  Mode2Calls* calls = nullptr;
  float m1[9], m2[9];                        // HeroCameraManager vf 0x78 3x3 matrix, read twice
  uint8_t cm_307 = 0;                        // HeroCameraManager +0x307: forces both weights to 0
  const CamBlockConfig *cfg_a = nullptr, *cfg_b = nullptr;  // 0x107d1f0 / 0x107d1e0 of the module +0x14 component
  uint32_t h_dd8 = 0;                        // ctrl+0xdd8 / +0xddc after the up volume request 0xf7cac0 at B
  uint8_t dd8_keep = 0;
};
// Engine reads of the mode 3 (WallPerch) module 0xf7b800 while active.
struct Mode3Game {
  bool perch_ok = false;   // on activation: the module +0x18 component resolves and its +0x68 is 0
  Vec3 volume_pos;         // 0x35365e0(module +0x24, +0x20), passed to the up volume request 0xf7cac0
  uint32_t h_dd8 = 0;      // ctrl+0xdd8 / +0xddc after 0xf7cac0
  uint8_t dd8_keep = 0;
};
// Engine reads of the mode 6 / 7 module 0xf71640 (active in those modes even when idle).
struct Mode6Game {
  Vec3 v68, v74, target;               // module +0x68 / +0x74 / +0x8c after the queries of 0xf71740 (actor
                                       // matrix, components 0xb1f3990 / 0xae9d900 / 0xb237e90, overrides +0xe6 / +0xe7)
  Mat4 mat;                            // vf 0x80 of the module +0x10 component
  uint8_t e8 = 0;                      // module +0xe8 after the component checks of 0xf71740
  const CamBlockConfig* cfg[2] = {};   // mode 6: 0x107d0c0(comp), mode 7: 0x107daa0(comp)+0x4a8
};
// What the queries of 0xf71740 read of the hero (module +0xc actor) and the world.
struct Mode6Hero {
  const Mat4* actor = nullptr;     // the actor's matrix ([slot]; identity 0xa019980 without one)
  const uint8_t* tracker = nullptr;  // its HeroTraversalTracker 0xb1f3990 image: standing ledge +0x54 (side +0x64,
                                     // tangent +0x70, entity handle +0x88)
  bool line = false;               // the ledge entity (0x34d2d20) has a BendableLine 0xae9d900: its ends
  Vec3 lineA, lineB;               // +0xf8 / +0x138 (0xba4a60)
  bool beamMove = false;           // the actor has HeroStateBeamMoveLocal 0xb237e90
  bool beamMoveAlong = false;      // its +0x2ad bit 0x20
  // +0xe8: the actor's HeroStateBeamBase 0xb237140 component, whether it IsA HeroStateBeamIdle 0xb237840 and its
  // +0x1a8 bit 3; its HeroStateBeamIdle component and that one's +0x1a8 bit 3; its HeroStateBeamEnter 0xb237440.
  bool base = false, baseIdle = false, baseCharge = false, idle = false, idleCharge = false, enter = false;
  Mat4 camera;                     // vf 0x80 of the module +0x10 component (the camera matrix)
};
// 0xf71740's queries: v68, v74, target, mat and e8 (cfg is the caller's), from the actor's matrix, the standing
// ledge (its BendableLine direction when it has one), the module's set directions (+0xe6 / +0xe7) and BeamMove.
Mode6Game Mode6_Queries(const FollowController& c, const Mode6Hero& h);
// Mode 0xf AimMode module 0xf71040: the config block chosen by the hero state flags (component 0xb1f1e20 vf 0x60
// tests 0x80002 / 0x3000 / 0x40000 / 0x4000, then component 0xc22b320 +0x6e0 and 0xb21f680 +0x68). The 0x100000
// path (0xf70d40) is not ported.
struct ModeFGame {
  const CamBlockConfig* cfg = nullptr;  // chosen block config
  uint64_t cfg_addr = 0;                // its game address (the module restarts the blend when it changes)
  bool heavy = false;                   // config +0x2f8 (0xb21f680 +0x68 == 2): spring gain -1, rate 1
};

// Camera configs (CamBlockConfig) by game address: the HeroConfigManager mode configs (ModeSelectGame::holder) and
// the static default config.
class CameraConfigs {
public:
  virtual ~CameraConfigs() = default;
  virtual const CamBlockConfig& config(uint64_t addr) const = 0;
};

// Engine reads of FollowController::Update 0xf7ee30.
// Mode 0xb module 0xf798d0 (ctrl +0xbf8, the web strike camera; the hero's web strike states set its target 0xf79810
// and timer 0xf797b0 and release it 0xf79850), read while it is active.
struct ModeBGame {
  bool target = false;      // 0x28a8970(&module+0x30) resolves
  Vec3 target_pos;          // 0x378800(target)
  Vec3 hero_pos;            // Driver_ActorPosition(0x29bd7b0(&module+0x10)): the camera manager's actor
  Vec3 entity_pos;          // 0x378800(0x28a8970(&module+0xc))
  Mat4 cam;                 // module+0x28's camera object vf 0x80 matrix, its platform (+0x100, 0x3533b60) applied
  const CamBlockConfig* cfg = nullptr;  // 0x107d1d0(0x29bd7b0(&module+0x14)): HeroConfigManager holder +0xd40
  SwingCamCalls* calls = nullptr;       // the aim context calls (0x29bd7b0 / IsA TargetFacing, 0x9ad7c0 + vf 0x80,
                                        // 0x105fce0(cm, &h, 0, desc), the release of 0xf79850)
};
// 0xf798d0(module, dt, active): FollowController::Update runs it every update (active in mode 0xb).
void ModeB_Update(FollowController& c, float dt, bool active, const ModeBGame& g);
// 0xf79810: target, time 0, sign 1, the timer off, fresh = the target resolves.
void ModeB_SetTarget(FollowController& c, uint32_t target, bool resolves);
// 0xf797b0: the timer on for `duration` from 0.
void ModeB_SetTimer(FollowController& c, float duration);
// 0xf79850: the aim context released (when it resolves), aim and target handles 0.
void ModeB_Release(FollowController& c, SwingCamCalls& calls);

struct FollowControllerGame {
  double clock_dt = 0;     // img+0xc10e6e8
  double clock_ui = 0;     // img+0xc10e700: dt of the pivot, blend and output in mode 0xf
  float time_scale = 0;    // img+0x9f97430
  bool loading = false;  // GameLoadSystem vf17, read when snap is false
  Vec3 pos;              // 0x29ba760 position, read while pos_on
  bool hold = false;     // r9b: HeroCameraManager::Update passes cm+0x1270 > 0, the other callers 0
  ModeSelectGame sel;
  const CameraConfigs* configs = nullptr;  // mode change: block 0x170 copied from the chosen config (CamBlock_Copy)
  bool dc8_live = false; // mode change: h_db8[4] resolves
  FollowOverrideSelect ovr;
  bool q1ac = false;     // HeroCameraManager 0x105e100(cm, 0): all modules inactive
  const HeroSwingCameraConfig* swing_cfg = nullptr;
  SwingCamUpdateGame swing;
  SwingCamWorld swing_world;
  PivotGame pivot;       // FollowController_PivotVec inputs
  bool query_blend = false, query_out = false;  // FollowController_Blend queries
  // Mode 1 module 0xf72ea0, read while it is active:
  uint32_t m1_h = 0;                        // module +0x28 after the component handle refresh
  float m1_target = 0;                      // component +0x2fc when it resolves and +0x76e bit 0 is set, else 0
  const CamBlockConfig* m1_cfg = nullptr;   // component->[0x48]->[0xb40] or [0xb20], chosen by 0x14543b0
  Mode2Game m2;                             // mode 2 module 0xf7a640, read while it is active
  Mode3Game m3;                             // mode 3 module 0xf7b800, read while it is active
  Mode6Game m6;                             // mode 6 / 7 module 0xf71640, read in modes 6 and 7
  ModeFGame mf;                             // mode 0xf module 0xf71040, read while it is active
  ModeBGame mb;                             // mode 0xb module 0xf798d0, read while it is active
};
struct FollowControllerOut {
  SwingCamUpdateOut swing;
  bool m3_volume = false;    // mode 3: up volume request 0xf7cac0 at g.m3.volume_pos
  bool release_dd8 = false;  // 0xf80600: 0x105c380(cm, 0, 0) when cm+0x220 == h_dd8, else 0x29bd730
};
// 0xf7ee30 FollowController::Update(c, snap, hold) up to the output: timers, mode selection 0xf7cd10 and mode
// change (block 0x170, blend restart), override change, the camera modules, PivotVec and Blend, then the tail 0xf80600. The host calls
// FollowController_Output after it (the game calls 0xf7be60 between Blend and the tail, which does not read
// what the tail writes). dt = clock_dt / time_scale, 0 unless time_scale > 0. Modules: SwingCam (mode 8),
// modes 1 (0xf72ea0), 2 (0xf7a640), 3 (0xf7b800) and 6 / 7 (0xf71640) are ported, every other module only on its
// inactive path; a mode whose module is another one aborts, as do mode 0xf (clock dt), need_handles and an
// inactive mode 0x19 module with m19_on.
void FollowController_Update(FollowController& c, bool snap, const FollowControllerGame& g, FollowControllerOut& out);

// FollowModifierFollower methods behind the HeroCameraManager wrappers. owner: SwingCam passes the id at
// 0x14b1f6c24 (0x67f193d0 in the recordings).
// 0x9abda0 (0x10611f0): pitch_override = pitch, override_owner = owner.
void FollowModifierFollower_SetPitch(FollowModFollower& f, float pitch, uint32_t owner);
// 0x9abdb0 (0x1061260): speed / accel / decel overrides, when owner is 0 or override_owner.
void FollowModifierFollower_SetResponse(FollowModFollower& f, float speed, float accel, float decel, uint32_t owner);
// 0x9abac0 (0x105c440): the four overrides = 1e30 and override_owner = 0, when owner is 0 or override_owner.
void FollowModifierFollower_ClearOverride(FollowModFollower& f, uint32_t owner);
// 0x9abc80 (0x105f7f0): input_time = game time 0x14c10e6e0 (as float).
void FollowModifierFollower_SetInputTime(FollowModFollower& f, double time);
// 0x9abde0 (0x1061950): input_time = 0.
void FollowModifierFollower_ClearInputTime(FollowModFollower& f);
// 0x9abca0 (0x1060cd0): roll_src, roll_gain.
void FollowModifierFollower_SetRoll(FollowModFollower& f, float src, float gain);
// 0x9abcc0 (0x1060870(cm, on, reset, kind) on both cameras): reset zeroes tf yaw_acc / pitch_acc and sets
// input_time; then disable reason `kind` (0-3) is cleared (on, while disabled) or set (off, while enabled), and
// enabled = no reason left.
void FollowModifierFollower_Enable(FollowModFollower& f, uint32_t kind, bool on, bool reset, double time);
// 0x9abb60 (0x105d280): max(max(time - input_time, 0) - post_input_delay, 0). 0x9abb90 is the same compared
// below 1e-4.
float FollowModifierFollower_SinceInput(const FollowModFollower& f, double time);
// !0x9abb90: SinceInput >= 1e-4. 0x105e120 (SwingCamWorld::follow_active) is this, or true without a Follower,
// when cm+0x1a8 is the active camera and no override camera is live.
bool FollowModifierFollower_Idle(const FollowModFollower& f, double time);
// 0x9ab960: the Follower part of a camera settings asset (0x105def0) into the Follower.
void FollowModifierFollower_ApplySettings(FollowModFollower& f, const VelocityFollowerData& s);

// HeroCameraManager camera settings choice 0x1062ef0, run by HeroCameraManager::Update before
// FollowController::Update and by CameraEnter 0x105ea30 after it. The assets are the references of
// [[cm+0x78]+0x80]+0x48 its getters read (any may be null).
struct CameraSettingsSet {
  const FollowCameraUserConfig* ground = nullptr;       // +0x140 (0x107d9e0)
  const FollowCameraUserConfig* ground_alt = nullptr;   // +0x160, with cm+0x3a0
  const FollowCameraUserConfig* ground_flag = nullptr;  // +0x260, with query 0x3603cd0(0xb6c9270, 0x6c)
  const FollowCameraUserConfig* swing = nullptr;        // +0x1c0 (0x107e050)
  const FollowCameraUserConfig* airborne = nullptr;     // +0x200 (0x107e060)
  const FollowCameraUserConfig* wingsuit = nullptr;     // +0x1e0 (0x107e250)
  const FollowCameraUserConfig* mode2 = nullptr;        // +0x220 (0x107e1d0)
  const FollowCameraUserConfig* comp = nullptr;         // +0x240 (0x107d230)
};
struct CameraSettingsState {
  bool comp = false;         // [[cm+0x78]+0x120]+0x68 != 0
  bool wingsuit = false;     // [[cm+0x78]+0xb8]+0x7d0 bit 28
  bool swing_state = false;  // the object at 0x14b223c48 is a HeroStateSwing
  int32_t mode = 0;          // FollowController mode (cm+0x788)
  bool ground_alt = false;   // cm+0x3a0
  bool ground_flag = false;  // 0x3603cd0(0xb6c9270, 0x6c)
};
// comp, then wingsuit, then mode 8 (swing / airborne by swing_state), mode 2, else the ground asset
// (ground_flag, ground_alt when set and non-null).
const FollowCameraUserConfig* CameraSettings_Select(const CameraSettingsSet& s, const CameraSettingsState& st);

// HeroCameraManager mover stick config choice 0x1062c30 (main camera cm+0x1a8 current), run by
// HeroCameraManager::Update before the settings choice and by the camera reset 0x105f0e0. The configs are the
// stick config references of [[cm+0x78]+0x80]+0x48 its getters read; the choice goes to the mover's +0x50
// (0x3346f60 when it differs).
struct MoverConfigSet {
  const CameraStickConfig* base = nullptr;         // +0x280 (0x107dfe0)
  const CameraStickConfig* f1303 = nullptr;        // +0x2a0 (0x107e000), with cm+0x1303
  const CameraStickConfig* f128 = nullptr;         // +0x2e0 (0x107dfa0), with f128
  const CameraStickConfig* f128_comp = nullptr;    // +0x320 (0x107dfc0), with f128 and comp
  const CameraStickConfig* f128_flag = nullptr;    // +0x340 (0x107e020), with f128 and flag
  const CameraStickConfig* swing = nullptr;        // +0x360 (0x107e010), mode 8
  const CameraStickConfig* alt = nullptr;          // +0x380 (0x107dff0), with cm+0x3a0
};
struct MoverConfigState {
  bool flag = false;     // [[cm+0x78]+0xa8] vf 0x60(0x10000)
  bool f128 = false;     // [[cm+0x78]+0x128]+0x68 != 0
  bool comp = false;     // component 0xae8e5a0 of the hero actor (cm+0x10) with +0x48 set
  int32_t mode = 0;      // FollowController mode (cm+0x788)
  bool f1303 = false;    // cm+0x1303
  bool alt = false;      // cm+0x3a0
};
// f128 (flag, comp, else the f128 config), then mode 8, cm+0x1303, cm+0x3a0, else base.
const CameraStickConfig* MoverConfig_Select(const MoverConfigSet& s, const MoverConfigState& st);

// The block of a config as FollowController::Update copies it to +0x170 on a mode change (+0x30, +0x34, +0x38,
// +0xd0, then the Vec3s through 0x2ffe460).
CamBlock CamBlock_Copy(const CamBlockConfig& s);
// 0xf7b8b0: camera block from config a toward config b (b = a when null) by clamp(t, 0, 1), per float
// (b - a) * t + a, except the down offsets (block 7-9), which take b's level offsets as b (the original's).
CamBlock CamBlock_FromConfig(const CamBlockConfig& a, const CamBlockConfig* b, float t);

// HeroCameraManager vf20 0x10595b0 (+0xa0), read by Swing_Steering 0x1331c40: stick X of the mover of
// the active follow camera (cm+0x1a8, cm+0x1ac or cm+0x200). Full right stick right gives -1.
inline float HeroCameraManager_vf20(const FollowCameraMover& active) { return active.stick_x; }

// FollowController forced mode: 0xf7df50 sets request slot `slot` (+0x3e4 + 4 * slot) to `mode`, 0xf7bfc0 clears
// it to -1; both then set forced_mode (+0x3f0) to the first slot that is not -1, else -1.
void FollowController_ForceMode(FollowController& c, int32_t mode, int slot);
void FollowController_ClearMode(FollowController& c, int slot);

// FollowController block override (mode 0x1c, the aim-context camera of HeroStateSlingshotPlant 0x1311d50):
// 0xf7def0 sets the blend spring e40 = {gain, damp, speed} and e50; 0xf7ddf0 sets mode_blocks[9] (+0x344) and e68.
void FollowController_BlendSpring(FollowController& c, float gain, float damp, float speed);
void FollowController_PushBlock(FollowController& c, const CamBlock& b);
// 0xf7bf50: with the override on, after `delay` seconds (FollowController_Update's e58 timer) the spring becomes
// {gain, damp, speed} and the override ends; delay <= 0 does it now.
void FollowController_PopBlock(FollowController& c, float gain, float damp, float speed, float delay);

// SwingCam 0xf745f0: Z override (ovr_flags |= 0x13) with the 8 floats p at +0x230..+0x24f; z_ovr = p[0], gain /
// damp / speed = p[5..7], zo_state = 0, zo_timer = 0.
void SwingCam_SetZOverride(SwingCam& m, const float (&p)[8]);
// SwingCam 0xf745e0: pitch = pitch_target.
inline void SwingCam_PitchToTarget(SwingCam& m) { m.pitch = m.pitch_target; }

// The camera-target description HeroCameraManager 0x105fce0 passes to 0x105fa00 (r9), which builds the
// FollowModifierTargetSettle of an override camera slot from it.
struct CameraSettleDesc {
  Vec3 dir;           // +0x0 target direction (Prius +0x30)
  float acc, dec;     // +0xc, +0x10 deg/s^2 (Prius +0x64, +0x68: yaw and pitch alike)
  float vmax;         // +0x14 deg/s (+0x6c)
  float tolerance;    // +0x18 deg (+0x54)
  float yaw_off_max;  // +0x1c deg (+0x58)
  float pitch_off_max;  // +0x20 deg (+0x5c)
  float off_rate;     // +0x24 deg/s (+0x60)
  float min_active;   // +0x28 (+0x70; the settle init sets 0)
  float delay;        // +0x2c settle delay (+0xa8)
  float timer;        // +0x30 > 1e-4: f1ba = 1, timer = this (0x9ae0d0, 0x9ae160)
  uint32_t flags;     // +0x34 bit 0 type 2 (else 1); bits 3, 2: Prius +0x84, +0x85 (destroy_on_input); bit 1
                      // clear: +0x86 (destroy_on_complete); bit 5 clear: +0x87 (f1ba); bit 6: rotate_dir (0x9ae0c0)
  uint64_t name;      // +0x38 debug name
  int32_t mode;       // +0x40 settle mode (+0xac)
  uint32_t pad44;
};
static_assert(sizeof(CameraSettleDesc) == 0x48 && offsetof(CameraSettleDesc, tolerance) == 0x18 &&
              offsetof(CameraSettleDesc, flags) == 0x34 && offsetof(CameraSettleDesc, mode) == 0x40);

// 0x105fa00 for override slot `slot`: the FollowModifierTargetSettlePrius (defaults 0x1a69f60 / 0x1a6a100, priority
// 5 for slots 0 and 2.., 6 for 2, 7 for 3, 8 for 1 and 4, 9 for 5) from d, the component init 0x9b03d0
// (FollowModifierTargetFacing init 0x9ad000 with start_time = (float)time, then mode, delay, min_active = 0,
// moving_time = 2) and the desc setters. Fields the init does not write stay zero; the debug name is not kept.
FollowModSettle FollowModifierTargetSettle_Create(const CameraSettleDesc& d, int slot, double time);
// FollowModifierTargetFacing 0x9ad7c0 (vel_dir = dir), then vf 0x80 0x9ad610: vf 0x88 0x9ad680 (yaw acc, dec, vmax)
// and vf 0x90 0x9ad6a0 (pitch acc, dec, vmax) = a, b, c.
void FollowModifierTargetFacing_Retarget(FollowModTF& m, const Vec3& dir, float a, float b, float c);

// HeroStateWebZipLocal vf19 0x1394c10, the camera re-aim it asks of HeroCameraManager 0x105fce0 (slot 0) when
// 0x105e270 is true and the driver has no +0x30d.
struct WebZipReaimIn {
  Vec3 dir;           // driver +0x2bc zip direction
  bool to_entity;     // driver +0x2fc || +0x2fd: the direction is Norm(+0x2a4 - actor position) instead
  Vec3 target;        // driver +0x2a4
  Vec3 actor_pos;     // 0x29ba760
  bool f305;          // driver +0x305 (slower rates)
  Mat4 camera;        // HeroCameraManager vf16 (vtable +0x80) matrix; row 2 is read
  float default_pitch;  // deg: the ground camera asset (0x107d9e0) VelocityFollowData.DefaultPitch (+0x84)
  bool swing_flag;    // cm+0xf98: SwingCam was_active
  float sc_w;         // SwingCam pclamp_w, read through 0xf73970 when swing_flag
  float sc_pitch;     // SwingCam pclamp_pitch
};
struct WebZipReaimOut {
  bool f310;          // driver +0x310 = yaw difference > 135 deg (written whenever the re-aim is evaluated)
  bool add;           // the yaw or pitch difference is large enough: 0x105fce0 is called with desc
  CameraSettleDesc desc;
};
WebZipReaimOut WebZip_CameraReaim(const WebZipReaimIn& in);

}  // namespace msm2::camera
