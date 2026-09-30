// Swing corner (corner tether): HeroStateSwingCornerLocal, the driver of HeroStateSwingCorner.
// OnEnter 0x1384bb0, per-frame update 0x1385fa0 (speed 0x1385d50, target speed 0x1385530, motion 0x1386420),
// CheckTransitions 0x1384e80. docs/re/abilities/swing-corner.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::abilities {

// Entity transform object ([actor] / handle table entry +0): rows as stored, scale at +0x70.
struct EntityTransform {
  Mat4 m;         // +0x00 rows scaled, translation +0x30
  uint8_t pad40[0x30];
  Vec3 scale;     // +0x70
};
static_assert(offsetof(EntityTransform, scale) == 0x70);

// 0x3967b0: world matrix, basis rows divided by the scale (0 when the scale is not positive).
Mat4 WorldMatrix(const EntityTransform& t);

// 0x12ded50 JumpData_SetDirection: dir projected off up, normalised when any |component| > 0.01.
Vec3 JumpDataDirection(const Vec3& dir, const Vec3& up);

// HeroSwingCornerConfig (reflection, 0xd0): [[[cache+0x80]+0x48]+0x1218] (getter 0x107dd20).
struct SwingCornerConfig {
  uint8_t hdr[0x38];
  // SpeedBoostData +0x30
  float AccelDelayTime;        // +0x38
  float DecelDelayTime;        // +0x3c
  float BoostMaxShortLine;     // +0x40
  float BoostMaxLongLine;      // +0x44
  float BoostLineLengthShort;  // +0x48
  float BoostLineLengthLong;   // +0x4c
  float BoostAccel;            // +0x50
  float DecelFloor;            // +0x54
  float DecelSpeed;            // +0x58
  uint8_t pad5c[0x0c];
  // MomentumData +0x60
  float BuildTimeMin, BuildTimeMax;      // +0x68
  float DecayDelayMin, DecayDelayMax;    // +0x70
  float MomentumBuildSpeed;              // +0x78
  float MomentumCapMin, MomentumCapMax;  // +0x7c
  float AeroBuildSpeed, AeroBuildCap;    // +0x84
  uint8_t pad8c[0x0c];
  // ExitData +0x90
  float ExitSpeedMin, ExitSpeedMax;          // +0x98
  float TimeToPeakMin, TimeToPeakMax;        // +0xa0
  float HeightMin, HeightMax;                // +0xa8
  float ExitSpeedFloor;                      // +0xb0
  float ExitBoostMin, ExitBoostMax;          // +0xb4
  float ExitBoostCapMin, ExitBoostCapMax;    // +0xbc
  float ExitBoostTimeMin, ExitBoostTimeMax;  // +0xc4
  uint8_t padcc[4];
};
static_assert(sizeof(SwingCornerConfig) == 0xd0 && offsetof(SwingCornerConfig, AccelDelayTime) == 0x38 &&
              offsetof(SwingCornerConfig, DecelSpeed) == 0x58 && offsetof(SwingCornerConfig, BuildTimeMin) == 0x68 &&
              offsetof(SwingCornerConfig, AeroBuildCap) == 0x88 && offsetof(SwingCornerConfig, ExitSpeedMin) == 0x98 &&
              offsetof(SwingCornerConfig, ExitBoostTimeMax) == 0xc8);

// HeroStateSwingCornerLocal (0x1a8). Horizontal motion is the (x, z) part of vel; vel.y is the vertical speed.
struct SwingCornerLocal {
  uint8_t pad0[0xe0];
  double enterTime;  // +0xe0 actor time at state entry (State::TimeInState)
  uint8_t padE8[0x58];
  uint32_t corner;       // +0x140 corner entity handle, 0 unless the target has SwingCornerMarkup
  Vec3 pivot;            // +0x144
  Vec3 vel;              // +0x150
  uint8_t pivotRight;    // +0x15c pivot on the hero's right side at entry
  uint8_t pad15d[3];
  float targetSpeed;     // +0x160
  float accel;           // +0x164
  float floorY;          // +0x168 lowest height the motion descends to
  float vyDecel;         // +0x16c
  float vyAccel;         // +0x170
  float radius;          // +0x174
  uint32_t collision;    // +0x178 SwingCornerCollision component handle
  uint8_t phase;         // +0x17c 0 start path collision, 1 read it, 2 arc collision every frame
  uint8_t pad17d[3];
  float arcDist;         // +0x180 free arc distance (1e30 until the first arc result)
  uint32_t effect;       // +0x184 written by 0x1385b10
  Vec3 facing;           // +0x188 horizontal unit facing given to the mover
  float soundDelay;      // +0x194
  uint32_t sound;        // +0x198 written by the audio start 0xaac7a0
  uint32_t td38;         // +0x19c transition data +0x38
  uint32_t anim;         // +0x1a0 written by 0x1385730
  uint8_t swingAllowed;  // +0x1a4 set once HTM +0x802 bit 5 is clear (or immediately)
  uint8_t boost;         // +0x1a5 SwingCornerMarkup AllowBoostCornering (1 without markup)
  uint8_t slowTime;      // +0x1a6 written by 0x1386ce0
  uint8_t pad1a7;
};
static_assert(sizeof(SwingCornerLocal) == 0x1a8 && offsetof(SwingCornerLocal, enterTime) == 0xe0 &&
              offsetof(SwingCornerLocal, corner) == 0x140 && offsetof(SwingCornerLocal, pivotRight) == 0x15c &&
              offsetof(SwingCornerLocal, targetSpeed) == 0x160 && offsetof(SwingCornerLocal, collision) == 0x178 &&
              offsetof(SwingCornerLocal, arcDist) == 0x180 && offsetof(SwingCornerLocal, facing) == 0x188 &&
              offsetof(SwingCornerLocal, td38) == 0x19c && offsetof(SwingCornerLocal, swingAllowed) == 0x1a4);

// World state read during one call. t: State::TimeInState(driver) (constant within a frame).
struct SwingCornerFrame {
  float t;
  Vec3 heroPos;       // actor transform translation (0x3967b0 / 0x29ba760)
  uint8_t moverGrounded;  // mover +0x24c
  float moverGroundY;     // mover +0x1b8
  uint8_t tm802;          // HTM +0x802
};

// Calls into other systems made by the update.
struct SwingCornerEnv {
  // SwingCornerCollision (ClassInfo 0xb21b5e0) on the hero, handle = component +0x1c (0x28a42c0).
  virtual uint32_t CollisionHandle() = 0;
  virtual void PathStart(const Vec3& pivot, const Vec3& vel, float len) = 0;  // 0x10062e0
  virtual void PathResults() = 0;                                             // 0x10060f0
  virtual float PathRadius(float slack) = 0;                                  // 0x10057f0
  virtual void ArcPoll() = 0;                                                 // 0x1005fc0
  virtual float ArcDistance() = 0;                                            // 0x10057e0: component +0x68
  virtual void ArcIssue(const Vec3& pivot, const Vec3& vel) = 0;              // 0x10058e0
  // 0x28a8970(&handle) entity whose transform byte +0x5f == 2: transform y - transform +0x54.
  virtual bool CornerFloor(uint32_t handle, float* y) = 0;
  // HeroTraversalTracker momentum (tracker = cache+0x250).
  virtual void AeroMomentum(float rate, float cap, float decayDelay) = 0;       // 0xf2d830
  virtual void Momentum(float rate, float cap, float decayDelay) = 0;           // 0xf2d8d0
  virtual void MoverSet(const Vec3& pos, const Vec3& facing) = 0;               // 0x3514920(mover, pos, facing, 1)
  virtual void Effect(float dt) = 0;       // 0x1385b10
  virtual void Anim(float dt) = 0;         // 0x1385730
  virtual void StartSound() = 0;           // 0xaac7a0 + 0xab51d0 (HeroSwingConfig +0x7d8)
  virtual void SlowTimescale(float dt) = 0;  // 0x1386ce0
};

// 0x1385530: target speed, acceleration and floor after the path collision set the radius.
void SwingCornerTargetSpeed(SwingCornerLocal& d, const SwingCornerFrame& f, SwingCornerEnv& env);
// 0x1385d50: speed boost and momentum.
void SwingCornerSpeed(SwingCornerLocal& d, const SwingCornerConfig& cfg, const SwingCornerFrame& f, float dt,
                      SwingCornerEnv& env);
// 0x1386420: pivot motion and the mover update.
void SwingCornerMotion(SwingCornerLocal& d, const SwingCornerFrame& f, float dt, SwingCornerEnv& env);
// 0x1385fa0: per-frame update.
void SwingCornerUpdate(SwingCornerLocal& d, const SwingCornerConfig& cfg, const SwingCornerFrame& f, float dt,
                       SwingCornerEnv& env);

// Transition data of the HeroStateSwingCorner request (fields OnEnter reads).
struct SwingCornerTD {
  uint8_t pad0[0x24];
  uint32_t target[2];  // +0x24 target entity handle (0x34d2d20)
  Vec3 pivot;          // +0x2c
  uint32_t f38;        // +0x38
};
static_assert(offsetof(SwingCornerTD, pivot) == 0x2c && offsetof(SwingCornerTD, f38) == 0x38);

struct SwingCornerEnterEnv {
  virtual void BaseEnter() = 0;  // 0x3678b70 StateDriverBase OnEnter (sets enterTime)
  // 0x34d2d20 target entity, SwingCornerMarkup component 0xb21b6d0 and its data 0x10072c0. False when any is
  // missing; otherwise the marked-up entity handle and AllowBoostCornering.
  virtual bool Markup(const uint32_t target[2], uint32_t* handle, uint8_t* allowBoost) = 0;
  virtual Vec3 MoverVelocity() = 0;  // mover vf+0x80(excludePlatform = 1)
  virtual void TrackerFlag() = 0;    // tracker +0x76e |= 0x10
  virtual void Register() = 0;       // 0x29b9ef0 callback registration
};

// 0x1384bb0. heroM: actor world matrix (0x3967b0).
void SwingCornerEnter(SwingCornerLocal& d, const SwingCornerTD& td, const Mat4& heroM, const SwingCornerFrame& f,
                      SwingCornerEnterEnv& enter, SwingCornerEnv& env);

// HeroStateJump request data built by the exit (0x12dec80 base, anim +0x2c, speeds +0x58..+0x64, +0x74).
struct SwingCornerExit {
  Vec3 dir;          // JumpData_SetDirection(dir, up (0, 1, 0))
  float vy;          // +0x58
  float hspeed;      // +0x5c
  float gravity;     // +0x60
  float jumpGravity; // +0x64 0xf2fcf0
};

struct SwingCornerCheckEnv {
  virtual bool WallRun() = 0;         // HTM vf+0x5c8 (0, 0, 0, 0.0f)
  virtual bool Swing() = 0;           // HTM vf+0x3b8 (0)
  virtual bool Jump() = 0;            // HTM vf+0xe0 (0.2f, 0, 0, 0, 0, 0, -1.0f, -1)
  virtual bool RollHeld() = 0;        // 0x1138c50(HTM)
  virtual float HeroGravity() = 0;    // 0xf2fcf0(actor)
  virtual bool RequestJump(const SwingCornerExit& e) = 0;  // 0x119fac0(driver, HeroStateJump 0xb245e90, data)
};

// 0x1384e80. Returns true when a transition was taken.
bool SwingCornerCheckTransitions(const SwingCornerLocal& d, const SwingCornerConfig& cfg, float t,
                                 SwingCornerCheckEnv& env);

// ---- entry: HTM slot 121 TransitionSwingCorner 0x111a870 ---------------------------------------------

constexpr uint32_t kActionRoll = 0x5f911068;
constexpr uint32_t kClassHeroStateSwingCorner = 0xb253fa0;  // image offset of the ClassInfo

// HeroTransitionManager fields read by the entry (TM +0x700 .. +0xb20).
struct SwingCornerTmView {
  uint8_t pad700[0x710 - 0x700];
  Vec3 pos;         // +0x710 hero position
  uint8_t pad71c[0x740 - 0x71c];
  float camX;       // +0x740 horizontal reference direction (x, z)
  float pad744;
  float camZ;       // +0x748
  uint8_t pad74c[0x76c - 0x74c];
  Vec3 stick;       // +0x76c stick direction in world space
  uint8_t pad778[0x7a8 - 0x778];
  Vec3 vel;         // +0x7a8 hero velocity
  uint8_t pad7b4[0x7d0 - 0x7b4];
  uint32_t f7d0;    // +0x7d0 bit 8: no entry; bit 12: vertical speed limit 25 instead of 15
  float f7d4;       // +0x7d4 >= 0.5 required
  uint8_t pad7d8[0x7ff - 0x7d8];
  uint8_t f7ff;     // +0x7ff bit 2: no entry
  uint8_t pad800[2];
  uint8_t f802;     // +0x802 bit 3 required; bit 5 required unless global 0x99e7a04
  uint8_t pad803[0xb1c - 0x803];
  uint8_t fb1c;     // +0xb1c nonzero: no entry
  uint8_t padb1d[0xb20 - 0xb1d];
};
static_assert(sizeof(SwingCornerTmView) == 0x420 && offsetof(SwingCornerTmView, pos) == 0x10 &&
              offsetof(SwingCornerTmView, camX) == 0x40 && offsetof(SwingCornerTmView, camZ) == 0x48 &&
              offsetof(SwingCornerTmView, stick) == 0x6c && offsetof(SwingCornerTmView, vel) == 0xa8 &&
              offsetof(SwingCornerTmView, f7d0) == 0xd0 && offsetof(SwingCornerTmView, f7ff) == 0xff &&
              offsetof(SwingCornerTmView, f802) == 0x102 && offsetof(SwingCornerTmView, fb1c) == 0x41c);

struct SwingCornerEntryEnv {
  virtual bool Perk() = 0;                   // CornerTetherPerk component 0xb6b0be0 on the actor, or byte 0xb223c44
  virtual bool RollPressed() = 0;            // 0x1056910([TM+0x60], kActionRoll, 1)
  virtual bool RollHeld(float minHold) = 0;  // 0x1056430([TM+0x60], kActionRoll, minHold, -1.0f, 0, 0)
  // HeroSwingCornerTargeting component 0xb223940: false without one; enabled = its +0x68.
  virtual bool Targeting(bool* enabled) = 0;
  // 0x10ff020(component): false when it has no target; else the target position (+4) and entity (0x28a8970).
  virtual bool TargetingTarget(Vec3* pos, uint64_t* entity) = 0;
  virtual void BeginCasts() = 0;  // query 0x2bcdee0(q, 1), 0x2be4170 / 0x2bd6cd0 / 0x2bd6bc0 (ignore the hero)
  // 0x2c00950(world 0x9f57530, q, from, to, 0.5f): the hit position (0x2bf1a40(hit, 0)), false without a hit.
  virtual bool Cast(const Vec3& from, const Vec3& to, Vec3* hit) = 0;
  virtual void EndCasts() = 0;    // 0x2bd6b90
  // [TM+0x50] vf +0x50 (HeroStateSwingCorner, data): data from 0x1384af0, +0x24 = 0x34d2ea0(entity),
  // +0x2c = pivot, +0x38 = arg.
  virtual bool Request(const Vec3& pivot, uint64_t entity, uint32_t arg) = 0;
};

// 0x111a870(tm, flags, arg). flags bit 1: Roll held 0.2 s, bit 0: held 0.05 s, neither: Roll pressed.
// assist = global byte 0x99e7a04.
bool TransitionSwingCorner(const SwingCornerTmView& tm, uint32_t flags, uint32_t arg, bool assist,
                           SwingCornerEntryEnv& env);

}  // namespace msm2::abilities
