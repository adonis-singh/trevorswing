// MSM2 web-zip (Hero::HeroStateWebZip / HeroStateWebZipLocal). RE notes: docs/re/webzip.md.
// Structs mirror the game's memory layout (offsets static_asserted) so recorded dumps load directly.
// Pointers inside mirrored structs are game addresses and are never dereferenced by the port.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"

namespace msm2::mover {
struct MoverStandard;
}

namespace msm2::animgraph {
class Graph;
}

namespace msm2::zip {

// ---- config (reflection layouts; offsets from the struct start, 0x20-byte reflected header) ----------

struct HeroSlingFallData {  // 0x30
  uint8_t hdr[0x20];
  float InSpeedMin, InSpeedMax, MaxFallDeltaMin, MaxFallDeltaMax;
};
static_assert(sizeof(HeroSlingFallData) == 0x30);

struct HeroSlingData {  // 0x78
  uint8_t hdr[0x20];
  float CarryRiseMax;                 // +0x20
  uint32_t u24;
  HeroSlingFallData FallDataBase;     // +0x28
  const HeroSlingFallData* FallDataReZip;  // +0x58 (game: array pointer; port: element array)
  uint32_t FallDataReZipCount;        // +0x60
  uint32_t u64;
  float Duration;                     // +0x68
  uint8_t ScaleAnim;                  // +0x6c
  uint8_t pad6d[0x78 - 0x6d];
};
static_assert(offsetof(HeroSlingData, FallDataBase) == 0x28 && offsetof(HeroSlingData, FallDataReZip) == 0x58 &&
              offsetof(HeroSlingData, FallDataReZipCount) == 0x60 && offsetof(HeroSlingData, Duration) == 0x68 &&
              sizeof(HeroSlingData) == 0x78);

struct WebZipReZipData {  // 0x28
  uint8_t hdr[8];
  float ZipLockoutTime;   // +0x08
  float BoostScale;       // +0x0c
  float BoostCap;         // +0x10 (not read by the exit velocity)
  float OutSpeedFloor;    // +0x14
  float PeakScale;        // +0x18
  float FallGravity;      // +0x1c
  float DropSpeedKept;    // +0x20
  uint32_t u24;
};
static_assert(sizeof(WebZipReZipData) == 0x28);

struct WebZipSetupConfig {  // 0xf0
  uint8_t hdr[0x30];
  float SpeedBoostForwardMin, SpeedBoostForwardMax, SpeedBoostLeft;  // +0x30
  float SpeedInMin, SpeedInMax;                                      // +0x3c
  float BoostSpeedCap, OutSpeedFloor, OutSpeed180Max;                // +0x44
  float OutHeightMin, OutHeightMax;                                  // +0x50
  float TimeToPeakMin, TimeToPeakMax;                                // +0x58
  float TTPOutSpeedMin, TTPOutSpeedMax;                              // +0x60
  float GravityFall;                                                 // +0x68
  float ReZipTime;                                                   // +0x6c
  WebZipReZipData ReZip[3];                                          // +0x70 Bonus, +0x98 Two, +0xc0 Three
  float SpeedScaleRange, SpeedScaleLimit;                            // +0xe8
};
static_assert(offsetof(WebZipSetupConfig, SpeedBoostForwardMin) == 0x30 &&
              offsetof(WebZipSetupConfig, GravityFall) == 0x68 && offsetof(WebZipSetupConfig, ReZip) == 0x70 &&
              offsetof(WebZipSetupConfig, SpeedScaleRange) == 0xe8 && sizeof(WebZipSetupConfig) == 0xf0);

// ---- processor state (HeroStateWebZip, 0x1c0) ---------------------------------------------------------

struct WebZipProc {
  uint8_t state_base[0x100];   // engine State/HeroStateBase: +0x10 actor, +0xe0 enter time (f64), +0xf0 cache
  uint64_t rope_ref;           // +0x100 the StartWebLineEvent's RopeConfig (an asset ref when +0x104 < 0)
  uint32_t u108;               // +0x108
  uint32_t target_entity;      // +0x10c td +0x23's entity (0x34d2e50)
  uint32_t right_entity;       // +0x110 td +0x47's, the right line's attach entity
  uint32_t left_entity;        // +0x114 td +0x33's, the left line's
  uint32_t td_2b;              // +0x118 the target joint
  uint32_t td_8b;              // +0x11c
  uint32_t td_8f;              // +0x120
  uint32_t macro_id;           // +0x124
  uint32_t lines[2];           // +0x128 left, +0x12c right: the web line handles ([cache+0x2e8])
  uint32_t rezip_count;        // +0x130 (td+0x9b)
  uint32_t sling_kind;         // +0x134 (td+0x97): 0 air, 1 ground, 2 fast, 3 from perch
  Vec3 up0;                    // +0x138 mover up at entry
  Vec3 target;                 // +0x144
  Vec3 dir;                    // +0x150 normalized XZ direction to the target
  Vec3 vin;                    // +0x15c entry velocity
  Vec3 p168, p174;             // +0x168, +0x174 attach points (td)
  float anim_time;             // +0x180
  uint32_t line_hands;         // +0x184 the StartWebLineEvent's HandType: 1 right line only, 2 left only, 3 both
  Vec3 vel;                    // +0x188
  float g;                     // +0x194 vertical acceleration
  float a;                     // +0x198 horizontal acceleration
  float floor;                 // +0x19c horizontal speed floor
  float T;                     // +0x1a0 duration
  float max_drop;              // +0x1a4 (negative)
  float max_rise;              // +0x1a8
  float rise;                  // +0x1ac total vertical displacement since entry
  uint8_t b1b0, b1b1, b1b2, b1b3, b1b4, b1b5, b1b6, b1b7, has168, has174, b1ba, b1bb;
  uint8_t anim_align;          // +0x1bc
  uint8_t root_motion;         // +0x1bd
  uint8_t b1be, b1bf;
};
static_assert(offsetof(WebZipProc, rope_ref) == 0x100 && offsetof(WebZipProc, target_entity) == 0x10c &&
              offsetof(WebZipProc, lines) == 0x128 && offsetof(WebZipProc, line_hands) == 0x184 &&
              offsetof(WebZipProc, rezip_count) == 0x130 && offsetof(WebZipProc, up0) == 0x138 &&
              offsetof(WebZipProc, target) == 0x144 && offsetof(WebZipProc, vin) == 0x15c &&
              offsetof(WebZipProc, anim_time) == 0x180 && offsetof(WebZipProc, vel) == 0x188 &&
              offsetof(WebZipProc, rise) == 0x1ac && offsetof(WebZipProc, b1b0) == 0x1b0 &&
              offsetof(WebZipProc, anim_align) == 0x1bc && sizeof(WebZipProc) == 0x1c0);

// Processor vf10 (state creation), after the base init: HeroStateWebZip 0x13904e0 clears +0x1b6, +0x1b7, +0x1be
// and +0x184; HeroStateAutoLaunchSling 0x137fee0 then sets +0x1b6. OnEnter leaves these bytes alone.
inline void ProcInit(WebZipProc& p, bool auto_launch_sling) {
  p.b1b6 = auto_launch_sling;
  p.b1b7 = 0;
  p.b1be = 0;
  p.line_hands = 0;
}
// Processor OnEnter 0x1390520, the part that feeds the motion: flags and fields from the transition data
// (0x100 bytes as passed), the XZ direction to the target, attach points (0x13928e0), the mover up vector
// (MoverStandard +0x600) and the entry velocity (MoverStandard vf16 with platform excluded). anim_time and the
// input lock are not ported; RequestAnim, SetDuration, SetupMotion and AnimRate follow.
void ProcEnter(WebZipProc& p, const uint8_t* td, const Mat4& hero, const Vec3& mover_up, const Vec3& mover_vel);
// OnEnter 0x1390520's mover part, unless td +0x83 bit 3 (+0x1b1): MoverStandard +0x77c |= 0xa0 (the mover's own
// fall vf22 off), +0x154 |= 0x10. The rider attach to the mover's platform (0x35135e0, 0x3534390) is not ported.
void ProcEnterMover(const WebZipProc& p, mover::MoverStandard& m);
// OnExit 0x1391040's mover part: clears them and sets the up to (0, 1, 0) (0x3509be0). The rider drop (0x3533ce0)
// is not ported.
void ProcExitMover(mover::MoverStandard& m);
// vf20 0x13913b0, which OnEnter calls after the attach points: the class it requests on the hero graph's layer 0.
// The td's anim id +0x87, else by the td flags +0x83 (bits 7, 4, 3) and, for the other zips, the kind +0x93 and
// the attach sides (+0x1b8 left, +0x1b9 right).
uint32_t AnimClass(const WebZipProc& p, const uint8_t* td);
// vf20's hero-graph calls: layer 0 restarted (0x28cb150), tag 0x3b8958d4 = the td's +0x9f when set (0xfbb0a0),
// then unless +0x1b5 the AnimClass request at the graph's default blend (0x28c7080, blend -1). anim_align (+0x1bc,
// set when the requested instance's transform 0x28ccad0 is not identity) is not ported: no recorded enter sets it.
void RequestAnim(const WebZipProc& p, const uint8_t* td, animgraph::Graph& g);
// OnEnter after vf23 (0x1390daf): with the sling data's ScaleAnim, layer 0 plays at max(min(its duration, 0.35)
// / T, 1) (0x28ce590); tag 0xb7f0930d = 0x5d36fbe1 with td+0x83 bit 11, else 0xfac72791. Returns min(duration,
// 0.35), OnEnter's argument to vf21.
float AnimRate(const WebZipProc& p, const uint8_t* td, const HeroSlingData& s, animgraph::Graph& g);
// vf21 0x1391600(p, x), OnEnter's last call: the hero mover's facing spring (MoverStandard +0x5c8, 0x3514e50) =
// (-2 x / T, -30, 4 pi x / T).
Vec3 FacingRates(const WebZipProc& p, float x);

// Ground clamp inputs of the per-frame motion: MoverStandard +0x460 (flag) and +0x398 (height), hero
// position y. Absent when the hero has no MoverStandard.
struct GroundClamp {
  bool active;      // MoverStandard +0x460
  float height;     // MoverStandard +0x398
  float hero_y;     // hero world position y
};
// .data 0x99e7a98: minimum depth below `height` at which the motion stops falling.
constexpr float kGroundClampDepth = 1.4f;

// vf22 0x1391640: duration from the sling data (capped at 0.1 s when +0x1b5).
void SetDuration(WebZipProc& p, const HeroSlingData& s);
// HeroStateAutoLaunchSling (subclass, vtable 0x5461e70) vf22 0x137ff10: T = 0.2.
inline void SetDurationAutoLaunchSling(WebZipProc& p) { p.T = 0.2f; }
constexpr uint32_t kVtWebZip = 0x5461d88, kVtAutoLaunchSling = 0x5461e70;
// vf23 0x1391670: motion setup. hero_pos is only read when +0x1b6.
void SetupMotion(WebZipProc& p, const HeroSlingData& s, const Vec3& hero_pos);
// vf25 0x1391b30: per-frame motion, returns the world displacement. root_motion (the animation's
// root displacement, local space) and hero_xform (rows 0..2 used) are only read when +0x1bd.
Vec3 Motion(WebZipProc& p, float dt, const GroundClamp* ground, const Vec3& root_motion, const Mat4& hero_xform);
// Batch A 0x1392450's mover up before the move (0x3509be0): SlerpDir 0x3129880 from the entry up +0x138 to (0, 1, 0)
// by clamp(TimeInState * 4, 0, 1).
Vec3 BatchUp(const WebZipProc& p, float time_in_state);

// The web line calls of vf27 (HeroRopeManager [cache+0x2e8], msm2/webline.h) and the engine lookups it makes.
struct ZipLineCalls {
  virtual float TimeInPhase() = 0;                    // State_TimeInPhase 0x3673d20(p, 0)
  virtual bool Entity(uint32_t handle) = 0;           // 0x28a8970(&handle) != 0
  // 0x3093c20(0x9f0c528, ref): the loaded asset's entry; its +0x30 when the entry is of kind 4 and +0x30 is a
  // HeroRopeConfig (its vf+8 type id is [0x9c3fef8]'s +8, else its vf+0x40), else 0.
  virtual uint64_t RopeAsset(uint64_t ref) = 0;
  virtual bool Acquire(uint32_t* handle, int32_t kind, int32_t slot, uint64_t cfg, uint32_t user,
                       uint32_t f984) = 0;                                             // 0xaac7a0
  virtual void FarJoint(uint32_t handle, uint32_t entity, uint32_t joint) = 0;       // 0xab5230
  virtual void FarEntity(uint32_t handle, uint32_t entity, const Vec3& p, bool local) = 0;  // 0xab5290
  virtual void FarPoint(uint32_t handle, const Vec3& p) = 0;                         // 0xab51d0
};
// vf27 0x1392010, batch A's last call: while +0x1bb (lines on) and once the clip passes the StartWebLineEvent
// (+0x180), the zip shoots its lines once (+0x1ba): a kind-3 line per attach side (left +0x1b8, slot 0, handle
// +0x128, point +0x168, entity +0x114; right +0x1b9, slot 1, +0x12c, +0x174, +0x110), the side the HandType
// (+0x184) asks for taking the other side's point when only that one is set. The far end is the target entity's
// joint (+0x118) or its point when the target entity (+0x10c) resolves, else the attach entity's local point or the
// world point; the config is the event's RopeConfig asset when +0x100 is an asset ref.
void ZipLines(WebZipProc& p, ZipLineCalls& c);
// The web line events of the clip RequestAnim put on layer 0 (0x28d2480, 0x28b6720): its first StartWebLineEvent
// 0xc2b52c3b (0x3256dd0) and whether it has a StopWebLineEvent 0x430d2232.
struct ZipLineEvent {
  bool start;
  float time;      // event +8
  uint64_t rope;   // event +0x164, the RopeConfig asset ref
  uint32_t hands;  // event +0x138, HandType
  bool stop;
};
// OnEnter 0x1390c2a..0x1390d75, after RequestAnim: the StartWebLineEvent sets +0x180 (its time), +0x184 and, unless
// +0x100 already holds an asset ref (the zip target's component 0xb261850 +0x48, read with td +0x83 bit 2), +0x100;
// without one a StopWebLineEvent turns the lines off (+0x1bb = 0). +0x180 is then at least 0 (-1 without either).
void LineEvent(WebZipProc& p, const ZipLineEvent& e);
// The line releases of OnExit 0x1391040 ([cache+0x2e8]).
struct ZipExitCalls {
  virtual void Release(uint32_t* handle) = 0;                       // 0xab25e0(m, &handle, 0, 0)
  virtual void DropTogether(uint32_t h0, uint32_t h1, float t) = 0;  // Hero 0x10ebbc0
};
// OnExit's web part: both lines are released, unless the next state's clip (HeroStateJump 0xb245e90 td +0x2c,
// ScaledAnimToLedge 0xb238de0 td +0x54, probed with 0x28ce180) has a StopWebLineEvent after 0 (0x3257000): then
// both drop together 0.25 s later.
void ExitLines(WebZipProc& p, bool stopLater, ZipExitCalls& c);

// The mover's platform (0x35139d0(mover)) in the per-frame batch callbacks.
struct ZipPlatform {
  virtual Quat PlatformYaw() = 0;                 // 0x3534300
  virtual Vec3 PlatformPoint(const Vec3& p) = 0;  // 0x3533c10 Platform_TransformPoint
};
// HeroStateWebZip_BatchB 0x1392610, per processor with +0x25 bit 0 set and bit 1 clear (every frame of the
// zip, before CheckTransitions): the target moves with the platform, dir, vin and vel turn with its yaw.
void ProcPlatformMoved(WebZipProc& p, ZipPlatform& w);

// MoverStandard vf16 0x350f0e0 GetVelocity: (pos - prev [- platform]) * (dt > 0 ? 1/dt : 0).
struct MoverKinematics {
  Vec3 pos;       // +0x2d4
  Vec3 platform;  // +0x304
  Vec3 prev;      // +0x3c4
  float dt;       // +0x44c
};
Vec3 MoverVelocity(const MoverKinematics& m, bool exclude_platform);

// ---- exit velocity (WebZipExitVelocity 0x1395cd0) ----------------------------------------------------

struct ExitParams {           // built by CheckTransitions 0x1394750 (0x34 bytes)
  Vec3 target;                // +0x00 driver +0x2a4
  uint32_t u0c;
  const Vec3* dir;            // +0x10 driver +0x2bc or null (game pointer; port: any non-null)
  Vec3 vin;                   // +0x18 driver +0x2d4
  float wall_dist;            // +0x24 driver +0x16c (high probe)
  float ceiling;              // +0x28 driver +0x174 (1e30 = none)
  uint32_t rezip_count;       // +0x2c driver +0x2e4
  uint8_t aimed;              // +0x30 driver +0x2ff
  uint8_t b31;                // +0x31 driver +0x301
  uint8_t ground_cfg;         // +0x32 driver +0x30f
  uint8_t pad33;
};
static_assert(offsetof(ExitParams, dir) == 0x10 && offsetof(ExitParams, vin) == 0x18 &&
              offsetof(ExitParams, rezip_count) == 0x2c && offsetof(ExitParams, aimed) == 0x30 &&
              sizeof(ExitParams) == 0x38);

struct ExitResult {
  Vec3 vel;
  float rise_gravity, fall_gravity, lockout, ttp;
  bool lockout_set;  // false when rezip_count is not 0..3 (the original leaves *outLockout/*outFallG alone)
};
// hero_pos: hero world position; hvel: mover velocity without platform motion, y replaced by y - y.
// dir: *p.dir when p.dir is non-null (the original reads through the pointer).
ExitResult ExitVelocity(const WebZipSetupConfig& c, const ExitParams& p, const Vec3& dir, const Vec3& hero_pos,
                        const Vec3& hvel);

// HeroSlingshotData (reflection, 0x28): the launch parameters at one charge level.
struct SlingshotData {
  uint8_t hdr[8];
  float jump_height;           // +0x08
  float ttp_level, ttp_up, ttp_down;        // +0x0c
  float speed_level, speed_up, speed_down;  // +0x18
  uint8_t pad24[4];
};
static_assert(offsetof(SlingshotData, jump_height) == 8 && offsetof(SlingshotData, speed_down) == 0x20 &&
              sizeof(SlingshotData) == 0x28);
// 0x1396590, the launch solver shared with the slingshot (used by CheckTransitions when +0x30d): blends
// `zero` towards `full` by w (HeroSlingshotConfig +0x40 / +0x68, or +0x90 with TraversalChargeBoostPerk; the
// super setup +0x108.. when `super`), flattens dir when it points 0..10 deg down, then time to peak and speed
// from level towards up/down by sinf(|pitch|). The time-to-peak-up blend target is full.ttp_level, as in the
// original. fall gravity 22, lockout 1.
ExitResult LaunchVelocity(const SlingshotData& zero, const SlingshotData& full, float w, const Vec3& dir);

// ---- driver state (HeroStateWebZipLocal, 0x318) --------------------------------------------------------

struct WebZipDrv {
  uint8_t base[0x140];         // +0x10 actor, +0x128 cache
  uint32_t h140, h144;         // +0x140, +0x144 forward probe handles (0xffff)
  uint32_t vert_h[8];          // +0x148 upward probe handles
  float probe_low;             // +0x168
  float wall_dist;             // +0x16c
  float probe_170;             // +0x170
  float ceiling;               // +0x174
  uint32_t fan_h[17];          // +0x178 fan probe handles, zeroed on entry
  Vec3 fan_dir[17];            // +0x1bc fan probe directions
  uint8_t fan_checked;         // +0x288 the camera test below ran (once per zip)
  uint8_t fan_on;              // +0x289 camera forward within 60 deg of the zip direction: use the fan
  uint16_t u28a;
  uint32_t u28c;               // +0x28c
  uint64_t td_hdl;             // +0x290 td+0x23
  uint32_t td_2b;              // +0x298 td+0x2b
  uint32_t td_2f;              // +0x29c td+0x2f
  float td_7f;                 // +0x2a0 td+0x7f
  Vec3 target;                 // +0x2a4 td+0x5b
  Vec3 td_67;                  // +0x2b0 td+0x67
  Vec3 dir;                    // +0x2bc Norm(target - hero pos), y = 0 unless full_dir
  Vec3 dir0;                   // +0x2c8 dir at entry
  Vec3 vin;                    // +0x2d4 mover velocity at entry
  float u2e0;                  // +0x2e0 (-1e30)
  uint32_t rezip_count;        // +0x2e4 td+0x9b
  uint32_t td_8b, td_8f, td_93;  // +0x2e8, +0x2ec, +0x2f0
  float ratio;                 // +0x2f4 (1 on entry)
  uint32_t td_a3;              // +0x2f8
  uint8_t f2fc, f2fd, f2fe, aimed, f300, f301, f302, f303, f304, f305, f306, f307, f308, f309, f30a, f30b;
  uint8_t f30c, full_dir, exited, ground_cfg;  // +0x30c..+0x30f
  uint8_t f310, f311, f312, f313;  // +0x310 (one dword store 0x10000 on entry)
  uint8_t f314, f315, f316, f317;
};
static_assert(offsetof(WebZipDrv, probe_low) == 0x168 && offsetof(WebZipDrv, fan_checked) == 0x288 &&
              offsetof(WebZipDrv, vert_h) == 0x148 && offsetof(WebZipDrv, fan_dir) == 0x1bc &&
              offsetof(WebZipDrv, target) == 0x2a4 && offsetof(WebZipDrv, dir) == 0x2bc &&
              offsetof(WebZipDrv, vin) == 0x2d4 && offsetof(WebZipDrv, rezip_count) == 0x2e4 &&
              offsetof(WebZipDrv, f2fc) == 0x2fc && offsetof(WebZipDrv, full_dir) == 0x30d &&
              offsetof(WebZipDrv, f310) == 0x310 && sizeof(WebZipDrv) == 0x318);

// HeroStateWebZipLocal constructor 0x13805e0, the zip fields. The state object is constructed in place on every
// entry and destroyed on exit (vf5 0x13800d0), so outstanding probe handles are dropped and the fields neither
// the constructor nor OnEnter write (fan_dir, u28a) hold whatever the memory held before.
void DriverConstruct(WebZipDrv& d);

// Driver OnEnter 0x1394260, the part that depends only on the transition data (0x100 bytes as passed),
// hero position, the mover velocity (MoverStandard vf16 with platform excluded) and MoverStandard +0x744.
// Leaves base, vert_h, fan_dir and the fields written by the driver vf +0x98 untouched.
void DriverEnter(WebZipDrv& d, const uint8_t* td, const Vec3& hero_pos, const Vec3& mover_vel, uint8_t mover_744);

// HeroStateWebZipLocal_BatchB 0x1395ad0 after its base-state calls 0x29ba030 / 0x119fae0 (same as 0x13973d0 and
// 0x13977e0): the target moves with the platform, td_67, dir, dir0 and vin turn with its yaw.
void DriverPlatformMoved(WebZipDrv& d, ZipPlatform& w);

// Driver vf19 0x1394c10 (entry effects on HeroCameraManager), the driver state it writes.
struct EffectsWorld {
  virtual void CameraForcedMode() = 0;   // 0xf7df50(cm+0x3a8, cm+0x788, 1): forced-mode slot 1 = the current mode
  virtual void CameraHold() = 0;         // with +0x304: 0x105f970(cm, 0, 1, 0)
  virtual uint32_t CameraModeD4() = 0;   // HeroCameraManager +0xd4 (read before the call below)
  virtual uint32_t CameraMode() = 0;     // 0x105cfe0(cam, 0)
  virtual void CameraZipMode() = 0;      // cam +0x80 = 3, +0x84 = 2, 0x1061090(cam, 0, hero pos, 0)
  // With +0x309: the entity modifier 0x1060330, its handle.
  virtual uint32_t EntityModifier(const WebZipDrv& d) = 0;
  virtual bool CameraActive() = 0;       // 0x105e270(cam, 0)
  // Without +0x309, when CameraActive and !+0x30d: the re-aim (camera::WebZip_CameraReaim from the zip
  // direction and the camera matrix vf16, then 0x105fce0 into override slot 0 when it adds one).
  struct Reaim {
    bool f310;        // yaw difference > 135 deg
    bool called;      // 0x105fce0 was called
    uint32_t handle;  // its handle
  };
  virtual Reaim CameraReaim(const WebZipDrv& d) = 0;
};
// +0x313 once per zip (+0x314 when the camera mode is 3); +0x2e0 = 0.15 with +0x305 while still -1e30 (no
// modifier then), else -1; +0x310 from the re-aim; +0x28c the modifier handle.
void EntryEffects(WebZipDrv& d, EffectsWorld& w);

// Driver OnExit vf13 0x1394af0(driver, next, data). The two cache components are the ones OnEnter turned on
// (0x34717c0(c, 1, 0) with td +0xa8 bit 0 sets +0x311; 0xf2a600 with bit 1 sets +0x30c).
// vf21 0x1395370(driver, next, full): the zip camera's exit on the HeroCameraManager cm = [cache+0x108].
struct CameraExitWorld {
  virtual bool CameraPresent() = 0;      // cm != null
  virtual void ClearForcedMode() = 0;    // cm +0x80 = 1, +0x84 = 2, 0xf7bfc0(cm+0x3a8, 1)
  virtual void ReleaseTarget() = 0;      // 0x105c380(cm, 0, 0)
  virtual bool CameraActive() = 0;       // 0x105e270(cm, 0)
  virtual bool HtmF7ffBit2() = 0;        // 0x11389b0([driver+0x110]): HTM +0x7ff bit 2
  virtual uint32_t FollowMode() = 0;     // cm +0x788
  virtual void SwingCamZOverride() = 0;  // 0xf745f0(cm+0xc98, {1.6, 1.33, -1, -20, 1.5, -8, -25, 8})
  virtual void ExitShake() = 0;          // [cache+0x80]: cm vf 0xc0("Web Zip Exit", 0x107dad0(c) +0x26c, 0, 1)
};
// The Z override and shake run with `full`, or after a zip without +0x2fc/+0x2fd/+0x301/+0x309/+0x30a that left
// +0x312 set while the follow camera is in mode 8.
void ZipCameraExit(const WebZipDrv& d, bool full, CameraExitWorld& w);

struct ExitWorld : CameraExitWorld {
  virtual void BaseExit() = 0;            // HeroStateBaseLocal_OnExit 0x119f330(driver, next)
  virtual bool Component88Off() = 0;      // [cache+0x88]: 0x34717c0(c, 0, 0); false without the component
  virtual bool Component1b0Off() = 0;     // [cache+0x1b0]: 0xf2a4f0(c); false without the component
  virtual void ExitEvent() = 0;           // 0x2a3eea0(0xbb51c20, 0x568f249b, *0x29ba730(driver), 0, ...)
  virtual void StickClamp(const Vec3& dir) = 0;  // 0x145f1f0(actor, &dir, 1.0, 0): the stick override component
  virtual void SwingCamExit() = 0;        // AutoLaunchSling only: [cache+0x108]: 0xf73920(cam + 0xc98)
};
// +0x311 / +0x30c cleared when their component is turned off; after the exit jump (+0x30e) the exit event and,
// with +0x310 (zip started > 135 deg from the camera), the stick clamp toward the zip direction +0x2bc.
void DriverExit(WebZipDrv& d, ExitWorld& w);
// HeroStateAutoLaunchSlingLocal OnExit vf13 0x1380400: DriverExit, then SwingCamExit.
void SlingExit(WebZipDrv& d, ExitWorld& w);

// CheckTransitions 0x1394750: the zip can end (vf+0xb0/+0xb8 or the exit jump) only once the time in state
// reaches the processor duration T (+0x1a0); jb, so unordered keeps the zip going.
inline bool ExitGate(float time_in_state, float T) { return time_in_state >= T; }
// Exit jump air time stored at driver +0x2f4: x = vy/rise; (rise/fall)*x + x.
float ExitAirTime(float vy, float rise_gravity, float fall_gravity);

// WebZipExitVelocity's config choice (getter RVA): 0x107d340 when the TargetData component counts targets
// (+0x150) and HeroConfigManager +0x58 is clear, else 0x107d3e0 when 0x14543b0(actor), else 0x107d390 with
// Params +0x32 (ground), else 0x107d430. Recorded: 0x107d430 for air zips, 0x107d390 for zips just after a
// jump from the street (port-zip-8); 0x107d340 and 0x107d3e0 never (no targets, 0x14543b0 false in free roam).
uint32_t SetupConfigGetter(uint32_t targets, bool holder_58, bool actor_14543b0, bool ground_cfg);

// Swing-jump anim id 0x1392d20(zip type +0x2f0, HeroTraversalTracker 0xf2fcd0, +0x315, +0x315 && +0x316).
uint32_t JumpAnimId(uint32_t zip_type, uint32_t tracker_state, bool b315, bool both);

// vf+0xb8's transition data (0x33 bytes, 0x13bfdc0 + 0x13bfe50): 0x3674cd0 base, +0 type id, +4 0x33, +0x23 the
// zip target (+0x2a4), +0x2f 0. Bytes +0x1d..+0x20 are not written (as in the web-zip td) and are 0 here.
void ForceReturnTD(const WebZipDrv& d, uint32_t type_id, uint8_t (&td)[0x33]);

struct CheckWorld {
  virtual bool TransitionSwim() = 0;                  // [+0x110] vf+0x700 0x112ede0 (0x7855324c)
  virtual bool EntityExit() = 0;                      // vf+0xb0 0x13954d0 (+0x2fc: vehicle / synced anim target)
  // vf+0xb8 0x1395940 (+0x2fd): HeroState_RequestTransition(this, ClassInfo 0xb257420 HeroStateForceReturnWebDodge,
  // td), td from ForceReturnTD with the type id at .data 0xb25749c.
  virtual uint32_t ForceReturnTypeId() = 0;
  virtual bool RequestForceReturn(const uint8_t (&td)[0x33]) = 0;
  virtual ExitResult ExitVelocity(const ExitParams& p) = 0;    // 0x1395cd0
  virtual ExitResult LaunchVelocity(const ExitParams& p) = 0;  // 0x1396590 (w 1, standard setup), +0x30d
  virtual uint32_t TrackerJumpState() = 0;            // HeroTraversalTracker 0xf2fcd0
  virtual void TrackerF329f0() = 0;                   // 0xf329f0(tracker, 0, 0, 0), unless +0x2f0 == 4
  virtual void MomentumReward(const Vec3& vin, Vec3& vel) = 0;  // 0xf37ca0(tracker, &+0x2d4, &vel)
  virtual void SetZipLockout(float lockout) = 0;      // 0x1162150(cache+0x260, lockout, 1)
  virtual void ZipLockoutF1162120() = 0;              // 0x1162120(cache+0x260), when +0x2f0 == 4
  // HTM +0x3c0 0x111a4b0 (vel, td, 0x12, flags); from vf+0xc0 0x1395990 for the web zip.
  virtual bool SwingJump(const Vec3& vel, const state::SwingJumpData& td, uint32_t flags) = 0;
  virtual void ReleaseBlend(float a, float b) = 0;    // HTT_SetReleaseBlend 0xf33110(tracker, a, b)
};
// CheckTransitions 0x1394750. T: processor duration +0x1a0. The swing-jump data (0xf3b840 defaults) gets
// anim id, gravity = rise, jumpGravity = fall and, with +0x30d, +0x20 ttp and +0x30
// LinearStep(NegElev(+0x2bc), -pi/2, pi/2).
bool CheckTransitions(WebZipDrv& d, float time_in_state, float T, CheckWorld& w);

// ---- HeroStateAutoLaunchSlingLocal (driver subclass, 0x320) -------------------------------------------
struct AutoLaunchSlingDrv {
  WebZipDrv z;
  float f318;                  // +0x318 td+0xac
  uint8_t ledge_crest;         // +0x31c td+0xb0 != 0
  uint8_t pad31d[3];
};
static_assert(offsetof(AutoLaunchSlingDrv, ledge_crest) == 0x31c && sizeof(AutoLaunchSlingDrv) == 0x320);
// OnEnter 0x1380140, then DriverEnter.
inline void AutoLaunchSlingEnter(AutoLaunchSlingDrv& d, const uint8_t* td) {
  d.ledge_crest = td[0xb0] != 0;
  __builtin_memcpy(&d.f318, td + 0xac, 4);
}
// Exit velocity 0x1380750: ballistic to the target (+0x2a4) with horizontal speed from the entry velocity along
// +0x2bc (at least 14), apex 5 m above the target, time to peak <= 0.75; fall gravity 24.
ExitResult SlingExitVelocity(const WebZipDrv& d, const Vec3& hero_pos);
// HeroStateLedgeCrest transition data (0x54 bytes, 0x12168c0 on the 0x3674cd0 base): +0 type id .data 0xb23845c
// (kTdTypeLedgeCrest, zip_crest.h), +4 0x54, +0x24
// the zip target entity's handle, +0x2c +0x2a0, +0x30 +0x30b, +0x34 anim 0xbbf6fd08, +0x38 +0x2bc, +0x44 4,
// +0x48 0.45, +0x4c +0x318, +0x50 1.5. Bytes +0x1d..+0x20, +0x23 and +0x31..+0x33 are not written and are 0 here.
void LedgeCrestTD(const AutoLaunchSlingDrv& d, uint64_t handle, uint8_t (&td)[0x54]);
struct SlingCheckWorld : CheckWorld {
  // The entity of the handle at +0x290 (0x34d2d20) and that entity's handle (0x34d2ea0, 0 without one).
  virtual uint64_t TargetEntityHandle(uint64_t h) = 0;
  // HeroState_RequestTransition 0x119fac0(this, ClassInfo 0xb2383e0 HeroStateLedgeCrest, td).
  virtual bool RequestLedgeCrest(const uint8_t (&td)[0x54]) = 0;
};
// CheckTransitions 0x1380170: the time gate, then LedgeCrest with +0x31c, else the exit jump (anim id
// 0xc3e028a unless +0x315 && +0x316, flags 0, blend +0x24 = ttp, no zip lockout, one tracker air time).
bool SlingCheckTransitions(AutoLaunchSlingDrv& d, float time_in_state, float T, const Vec3& hero_pos,
                           SlingCheckWorld& w);

}  // namespace msm2::zip
