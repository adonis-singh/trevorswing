// MSM2 HeroStateWallGrasp: the grab of a wall the hero flies into. The air states' step 22 (HeroStateJumpLocal vf33
// 0x12ea880) calls HTM vf205 TransitionWallGrasp 0x112c300 on the hero mover's body contact; the state (shared
// HeroStateWallGrasp 0x133fb70.., driver HeroStateWallGraspLocal 0x1340f70..) moves the hero 0.4 m off the contact,
// turns it to the wall, plays its clips while three contact tests find the wall at the hands, and leaves into
// WallCrawlEnter (HTM vf161 0x1122a00), a ledge grab, a wall run, the attacks, the wall jumps or a fall. RE notes:
// docs/re/abilities/wall-crawl.md "Wall grasp".
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_fall_enter.h"

namespace msm2::wallcrawl {

// HeroTraversalConfig.WallGraspConfig (0x107e070([cache+0x80]) +0x80).
struct GraspConfig {
  float fallDelay;           // +0x80 FallDelay
  float jumpDelay;           // +0x84 JumpDelay
  float meleeDelay;          // +0x88 MeleeDelay
  float fromDodgeFallDelay;  // +0x8c FromDodgeFallDelay
};

// HeroStateWallGrasp request (ClassInfo 0xb24be40, 0x4c bytes; constructor 0x13401c0, fill 0x1340860).
struct GraspRequest {
  uint32_t entity;  // +0x24 the wall's entity handle
  Vec3 point;       // +0x2c in entity space (0x35361d0)
  Vec3 normal;      // +0x38 in entity space (0x3535ac0)
  uint8_t b44;      // +0x44 the transition's last argument
  uint8_t b45;      // +0x45 constructor 0 (the driver's +0x1a4)
  uint8_t b46;      // +0x46 constructor 1, 0 when [cache+0x1c0] is set (the driver's +0x1a5)
  uint32_t flags;   // +0x48 the contact's flags (the driver's +0x1a0)
};

// The hero MoverStandard's ([cache+0xf8]) body contact of this frame and its last move.
struct GraspContact {
  bool touched;     // +0x1a8
  uint32_t entity;  // +0x15c
  Vec3 point;       // +0x160
  Vec3 normal;      // +0x16c
  uint32_t flags;   // +0x184: bit 7 graspable, else a fall first and bit 0 still graspable
  Vec3 move;        // +0x2bc
  float moveTime;   // +0x450
};

// What TransitionWallGrasp reads besides the contact (HeroTransitionManager fields).
struct GraspInput {
  uint32_t f7c0;    // +0x7c0, bit 27 blocks the grasp
  float f7d4;       // +0x7d4: above 0.05 no grasp of a wall whose horizontal normal points along +0x760
  Vec3 f760;        // +0x760
  uint8_t f802;     // +0x802, bit 7: TransitionWallRun toward the wall first
  float heroY;      // +0x714, the request point's height
  bool cache1c0;    // [cache+0x1c0] != null
  GraspContact contact;
};

struct GraspTransitionCalls {
  virtual void TrackerArm() = 0;                                // 0xf31110([cache+0x250], 1)
  virtual bool WallRun(const Vec3& dir) = 0;                    // HTM vf+0x5c8 TransitionWallRun(0x101, &dir, 0, 0.0)
  virtual bool LedgeGrab() = 0;                                 // HTM vf+0x2b0 TransitionLedgeGrab(6, 0)
  virtual bool Fall() = 0;                                      // HTM vf+0xb0 TransitionFall(&(0, 0, 0), 0, null)
  // 0x28a8970(&entity): the actor's ModifyWallStick component (0xae918a0) refuses (0xb0e430).
  virtual bool NoWallStick(uint32_t entity) = 0;
  virtual Vec3 EntityPoint(uint32_t entity, const Vec3& p) = 0;  // 0x35361d0(&out, &p, 0x28a8970(&entity))
  virtual Vec3 EntityDir(uint32_t entity, const Vec3& d) = 0;    // 0x3535ac0(&out, &d, 0x28a8970(&entity))
  virtual bool Request(const GraspRequest& q) = 0;               // [tm+0x50] vf+0x50(0xb24be40, &q)
};

// 0x112c300(tm, a, p3, p4, p5): a < 0 asks for 10 m/s horizontal and at most 12 m/s vertical, else
// max(a, 0.03) capped at 1 scales them (10 a and 20 - 8 a); p4 is the most the move may point along the wall's
// horizontal normal.
bool TransitionWallGrasp(const GraspInput& in, float a, bool p3, float p4, uint8_t p5, GraspTransitionCalls& c);

// HTM vf206 0x112c7e0(tm, &vel, hit) from the swing's exit check (msm2::state SwingExit step 4, on the swing collider's
// wall hit 0x1466b70, hit +0..+0xb its normal): the swing's wall grasp. Needs the contact as 0x112c300 does, a wall
// within 0.3 of vertical, vel at most 20 degrees down and into the wall (horizontal directions' dot at most -0.96);
// then TransitionWallRun toward the wall, a fall unless contact bit 9 (bit 0 still graspable), and HeroStateWallGrasp
// with the hit's normal, +0x44 the constructor's 1. Calls: WallRun, Fall, EntityPoint, EntityDir, Request.
bool TransitionSwingWallGrasp(const GraspInput& in, const Vec3& vel, const Vec3& normal, GraspTransitionCalls& c);

// HTM vf207 0x112cac0(tm), the dodges' wall grasp (HeroStateAirDodgeLocal vf33 0x12bfa10, HeroStateJumpDodgeLocal
// vf33 0x12e3650): the mover's contact as 0x112c300 reads it, a wall within 0.3 of vertical and the horizontal move
// into the wall within maxAngle (HeroDodgeConfig +0x64 DodgeIntoWallGraspMaxAngle, radians; 0x1086c10's config):
// with +0x802 bit 7 TransitionWallRun toward the wall first (0xf31110 armed); then, with contact bit 0, HeroStateWallGrasp
// with the contact's point at the hero's height and its normal, +0x44 and +0x45 1. Calls: TrackerArm, WallRun,
// EntityPoint, EntityDir, Request.
bool TransitionDodgeWallGrasp(const GraspInput& in, float maxAngle, GraspTransitionCalls& c);

// HeroStateJumpLocal vf33 0x12ea880 (driver +0x354 type, +0x36a): false without calling HTM vf+0x668 for types up
// to 2, 0x33 and +0x36a; else *a for TransitionWallGrasp(a, 0, -0.9, 0): -1, for types 0x12 and 0x3b LinearStep(time
// in state, 0.1, 0.35).
bool JumpGraspArg(uint32_t type, bool f36a, float timeInState, float* a);

struct GraspHunterCalls {
  // 0xf5fd80(hunter, &point, &normal, &entity, 1, 2.0): the crawl surface the hunter's shape test found.
  virtual bool HunterSurface(Vec3* point, Vec3* normal, uint32_t* entity) = 0;
  // HTM vf+0x500 TransitionWallCrawlEnter(&point, &normal, entity, &up, u5c, f58, 0, 0).
  virtual bool Enter(const Vec3& point, const Vec3& normal, uint32_t entity, const Vec3& up, uint32_t u5c,
                     float f58) = 0;
};

// HTM vf161 0x1122a00(tm, u5c, f58): the hunter's crawl surface, entered with up (0, 0, 0).
bool HunterCrawlEnter(uint32_t u5c, float f58, GraspHunterCalls& c);

// Entity transform rows as 0x13402c0 / 0x13418b0 build them: rows 0..2 divided by the actor's scales (+0x70..+0x78,
// 0 where a scale is not positive), row 3 the translation; the identity at 0xa019980 without an actor.
struct EntityRows {
  Vec4 r[4];
};

// HeroStateWallGrasp fields the batch reads and writes.
struct GraspShared {
  EntityRows entity;    // +0x110 (0x13402c0 from the entity +0x10c)
  Vec3 point;           // +0x190 world (0x1340660)
  Vec3 localPoint;      // +0x19c request +0x2c
  Vec3 normal;          // +0x1a8 world
  Vec3 localNormal;     // +0x1b4 request +0x38
  Vec3 fwd;             // +0x1c0 world
  Vec3 localFwd;        // +0x1cc
  float speed;          // +0x1d8 the approach speed: max(horizontal mover speed at OnEnter, 8)
  uint8_t clip;         // +0x1dc 0, 1 after clip 0xc98bffd8, 2 after 0x2773babe
  uint8_t hands;        // +0x1dd the three contact tests of the last batch all hit
  uint8_t useNormal;    // +0x1de request +0x44: the tests reach along -normal, not the hero's forward
  uint8_t keepClip;     // +0x1df request +0x45: chain clip 0xc98bffd8 without the hands
  uint32_t test[3];     // +0x100 contact test handles
};

// 0x133fb70's +0x1d8 from the mover velocity (vf+0x80(m, &v, 0)).
float GraspSpeed(const Vec3& vel);

struct GraspBatchCalls {
  // Coll_GetResult(&handle) != null: the sphere test found something.
  virtual bool TestHit(uint32_t handle) = 0;
  // 0x2c00680(world, &handle, request type 3 without the hero, &at, 0.4, 2, "UpdateContactTest").
  virtual uint32_t IssueTest(const Vec3& at) = 0;
  virtual void GraphRequest(uint32_t id) = 0;                     // AnimGraph_Request(graph, id, 0, -1.0, 0)
  virtual bool ClipNearEnd() = 0;                                 // 0x28cb900(graph, 0.05, 0)
  virtual void Move(const Vec3& disp, const Vec3& facing, float dt) = 0;  // HeroState_Move 0x119e880(s, &d, &f, 0, dt)
  virtual float FeetReach() = 0;                                  // HeroMoverManager [cache+0xf0] +0xd98
  // HeroMoverManager_LiftFeet 0x350d190, 0x350d2f0 and 0x350d030 (mgr, &v, 1, 0, 1).
  virtual void Feet(const Vec3& v) = 0;
  virtual void Push(const Vec3& v) = 0;                           // 0xf2b370([cache+0x140], &v)
};

// Batch 0x1340c30(s, dt) (from 0x13400d0, dt scaled by the processor's +0x18): 0x1340660, the contact tests
// 0x1340900, the clip chain, the move toward point + 0.4 normal at `speed`, the feet. hero is the actor's world matrix.
void GraspBatch(GraspShared& s, const Mat4& hero, float dt, GraspBatchCalls& c);

// HeroStateWallGraspLocal fields CheckTransitions reads.
struct GraspLocal {
  Vec3 normal;      // +0x194 request +0x38
  uint32_t flags;   // +0x1a0 request +0x48
  uint8_t f1a4;     // request +0x45
  uint8_t f1a5;     // request +0x46
};

struct GraspCheckCalls {
  virtual const GraspConfig& Config() = 0;
  virtual EntityRows Entity() = 0;                       // 0x13418b0 from the driver's entity +0x144
  virtual float TimeInState() = 0;
  virtual bool Hands() = 0;                              // the shared state's +0x1dd (0x3674340([+0x48]))
  virtual float Stick(Vec3* dir) = 0;                    // 0x1136cb0(tm), 0x1136c70(tm, dir)
  virtual bool LedgeGrab() = 0;                          // HTM vf+0x2b0(0, 0)
  virtual bool WallRun() = 0;                            // HTM vf+0x5c8(0x80, 0, 0, 0.0)
  virtual bool Tm1c0() = 0;
  virtual bool Tm1f8() = 0;
  virtual bool Tm170(float a) = 0;
  virtual bool Tm260() = 0;                              // (0, 1)
  virtual bool CrawlEnter() = 0;                         // HTM vf+0x508 0x1122a00(0xad8ebbfe, 0.24)
  virtual bool Tm2c8(const Vec3& normal) = 0;            // HTM vf+0x2c8 0x1111fe0(&normal)
  virtual bool Tm158(const Vec3& normal, float t) = 0;   // HTM vf+0x158 0x1108580(&normal, 0x23, t, 0)
  virtual bool HasButtons() = 0;                         // [cache+0x68] != null
  virtual bool Pressed(uint32_t hash) = 0;               // 0x1056720(buttons, hash, 0.2, 0, 0)
  virtual void Consume(uint32_t hash) = 0;               // 0x1056b90(buttons, hash, 0.0, 0, 0)
  virtual bool Fall(const Vec3& vel, const state::FallRequest& r) = 0;  // HTM vf+0xb0 TransitionFall(&vel, 1, &r)
};

// HeroStateWallGraspLocal CheckTransitions 0x13411d0.
bool GraspCheckTransitions(const GraspLocal& d, GraspCheckCalls& c);

}  // namespace msm2::wallcrawl
