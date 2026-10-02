// WallHunter (hero component at [cache+0x288], 0x2550 bytes, class info 0xb1f4cd0): the wall run entry test
// ImmediateWallRunAttachTest 0xf60490 and the per-frame tests it scores. docs/re/wall-probe.md.
// One frame: batch A (collect_frame) then batch B (issue_frame); the tests issued in B are collected in the next A.
#pragma once
#include "msm2/wallprobe.h"

namespace msm2::wallprobe {

#pragma pack(push, 1)
struct WallHunter {
  uint8_t _component[0x48];  // +0x00 component header (+0x10 actor)
  uint64_t cache;            // +0x48 HeroPointerCache
  // +0x50 issued by 0xf61e90 from the position along forward, right, -right, forward + right, forward - right,
  // `wanted` and `velDir` (fan 6 is the travel reference of the attach test). Crawl mode issues fan 0 only.
  Fan fan[7];
  uint8_t fansPending;       // +0x195c
  uint8_t _195d[3];
  Fan fan7;                  // +0x1960
  uint8_t fan7Pending;       // +0x1cf4
  uint8_t fan7Done;          // +0x1cf5
  uint8_t _1cf6[2];
  // Side test: a ray, then four rays on either side of it (0xf64790 picks the side of the tested point).
  FanRay side;               // +0x1cf8
  FanRay sideA[4];           // +0x1d4c point on the positive side
  FanRay sideB[4];           // +0x1e9c
  uint8_t sidePending;       // +0x1fec
  uint8_t sideDone;          // +0x1fed
  uint8_t _1fee[2];
  // Shape test (issue 0xf61460, collect 0xf63450): per cast k, rays 2k and 2k+1 and a shape cast to castPoint[k].
  FanRay shapeRay[10];       // +0x1ff0
  uint32_t shapeCast[5];     // +0x2338 0x2c00760
  Vec3 castPoint[5];         // +0x234c
  Vec3 shapeHit[5];          // +0x2388 castPoint of each clear cast with a wall pair, in cast order
  uint8_t shapeHits;         // +0x23c4 entries of shapeHit
  uint8_t shapeIssued;       // +0x23c5 set by 0xf61460 (its tests run only with shapeOn)
  uint8_t _23c6[2];
  uint32_t clearHandle[2];   // +0x23c8 two sweeps issued by the crawl fan issue 0xf61a20
  uint8_t clearPending;      // +0x23d0
  uint8_t clear;             // +0x23d1 no hit on the last clear test (always set while crawl is 0)
  uint8_t _23d2[2];
  uint32_t platform;         // +0x23d4 actor handle (mover +0x75c): 0x3525f20 maps the fan origin through it
  uint32_t exclude;          // +0x23d8 actor handle left out of the tests
  uint32_t shape;            // +0x23dc clearance shape of the shape test (World::createShape)
  float shapeRadius;         // +0x23e0 HunterInput::shapeConfig when the shape was created
  uint32_t nearCylinder;     // +0x23e4 nearest LedgePathCylinderCrawl actor's key (nearest_crawl_cylinder)
  uint32_t crawlEntity;      // +0x23e8 crawl_surface_test entity
  // +0x23ec actor transform (rows right, up, forward, position), or `frameOverride` when useOverride.
  Mat4 frame;
  Mat4 anim;                 // +0x242c [cache+0x108] vf 0x80 transform; `frame` without that component
  Vec3 wanted;               // +0x246c stick direction (forward without stick), `wantedOverride`, or `dirOverride`
  Vec3 vel;                  // +0x2478 MoverStandard vf 0x80(0)
  Vec3 vel1;                 // +0x2484 MoverStandard vf 0x80(1)
  Vec3 velDir;               // +0x2490 vel1 flattened and normalized; `wanted` under 1 mm/s
  Vec3 tracker104;           // +0x249c [cache+0x250] +0x104: the wall run fall react fan goes along its negative
  Vec3 tracker110;           // +0x24a8 [cache+0x250] +0x110
  // crawl_surface_test from update_inputs: point, normal, entity and result.
  Vec3 crawlPoint;           // +0x24b4
  Vec3 crawlNormal;          // +0x24c0 the shape collect keeps pairs whose flat normals are within ~37 degrees
  uint8_t shapeOn;           // +0x24cc
  uint8_t on;                // +0x24cd 0xf61050, always 1
  uint8_t fan7On;            // +0x24ce
  uint8_t sideOn;            // +0x24cf [cache+0x250] +0x76f bit 5
  uint8_t x24d0;             // +0x24d0 0x1098170([cache+0x2c8])
  uint8_t x24d1;             // +0x24d1 0x10981e0([cache+0x2c8])
  uint8_t _24d2[2];
  Vec3 wantedOverride;       // +0x24d4 used for `wanted` when nonzero
  Mat4 frameOverride;        // +0x24e0 (position +0x2510)
  uint8_t useOverride;       // +0x2520
  uint8_t _2521[3];
  float dir2Angle;           // +0x2524 degrees about +y from the actor forward
  float dir2Scale;           // +0x2528
  float dirAngle;            // +0x252c degrees about +y from the actor forward
  Vec3 dirOverride;          // +0x2530 written while useDir
  Vec3 dir2;                 // +0x253c written while useDir
  uint8_t useDir;            // +0x2548 `wanted` = dirOverride
  uint8_t crawl;             // +0x2549 wall crawl: the fans come from 0xf61a20, the clear test gates the attach test
  uint8_t state10000;        // +0x254a macro state 0x10000 (crawl fan from the forward row instead of up)
  uint8_t state4;            // +0x254b macro state 4
  uint8_t fallReact;         // +0x254c state4 with HeroStateWallRunFallReact: the normal fans again
  uint8_t state40000;        // +0x254d macro state 0x40000
  uint8_t fan7Standing;      // +0x254e fan 7 also while standing (moveMode 0), then 15 m long
  uint8_t _254f;
};
#pragma pack(pop)
static_assert(offsetof(WallHunter, fansPending) == 0x195c && offsetof(WallHunter, fan7) == 0x1960);
static_assert(offsetof(WallHunter, side) == 0x1cf8 && offsetof(WallHunter, sidePending) == 0x1fec);
static_assert(offsetof(WallHunter, shapeRay) == 0x1ff0 && offsetof(WallHunter, shapeCast) == 0x2338);
static_assert(offsetof(WallHunter, shapeHit) == 0x2388 && offsetof(WallHunter, shapeHits) == 0x23c4);
static_assert(offsetof(WallHunter, clearHandle) == 0x23c8 && offsetof(WallHunter, exclude) == 0x23d8);
static_assert(offsetof(WallHunter, frame) == 0x23ec && offsetof(WallHunter, wanted) == 0x246c);
static_assert(offsetof(WallHunter, shapeOn) == 0x24cc && offsetof(WallHunter, wantedOverride) == 0x24d4);
static_assert(offsetof(WallHunter, useOverride) == 0x2520 && offsetof(WallHunter, dirOverride) == 0x2530);
static_assert(offsetof(WallHunter, crawl) == 0x2549 && sizeof(WallHunter) == 0x2550);

// What the per-frame update reads from the hero; the host supplies it.
struct HunterInput {
  Mat4 actor;               // [[actor+0x10]] transform
  bool hasAnim;             // [cache+0x108] present
  Mat4 anim;                // its vf 0x80 transform
  // StickWorldDirection 0x144e060(args realign 1, window 0.02, deadzone 0, up (0, 1, 0), kMoveX, kMoveY, 0, snap 1,
  // 0) and its magnitude; read only without useDir and with a zero wantedOverride.
  Vec3 stick;
  float stickMag;
  Vec3 vel, vel1;           // MoverStandard vf 0x80(out, 0) / (out, 1)
  uint32_t platform;        // mover +0x75c
  uint8_t moveMode;         // mover +0x716 (0 standing, 1 unstandable contact, 2 airborne)
  uint8_t groundValid;      // mover +0x461
  float groundHeight;       // mover +0x448
  uint32_t groundFlags;     // mover +0x2a0
  Vec3 tracker104, tracker110;
  uint8_t tracker76f;
  bool x24d0, x24d1;
  // 0xf61050: HeroMacroState vf 0x60 bits and the hero's state components.
  bool state4000, state10000, state4, state40000;
  bool fallReact, ventTransitionWall, zipToVent, wallCrawlEnter;
  // Read only while the shape does not exist: [cache+0x80] and its hero config record 0x107c610(_, 6) present,
  // and the record's +8 (the shape radius).
  bool hasShapeConfig;
  float shapeConfig;
};

// What the issue reads besides the component.
struct HunterPose {
  bool narrow;    // anim graph [cache+0x50] variable 0x6341694 == 0x248b72be (0x28cc260): the 7 fans are single tests
  bool hasCrawl;  // HeroStateWallCrawlEnter present
  Mat4 crawl;     // its 0x13e21d0 (+0x1fc times +0x17c): the crawl fan goes from row 3 + row 1 along -row 1
};

// Constructor 0xf5d640 past the component base: every request handle (fans, fan 7, side, shape rays and casts,
// clear test) kNoProbe with its entity 0; platform, exclude, shape, nearCylinder 0.
void init_hunter(WallHunter& h);
// vf0 0xf5d140 past the cache link (+0x48 = [cache], [cache+0x288] = h): clears the requests, flags and overrides;
// dirOverride and dir2 become (0, 0, 1). The exclude handle comes from vf7 0xf5d2c0 (actor of component 0xbe27550).
void activate_hunter(WallHunter& h);

// 0xf5d900: platform, frame, anim, wanted, velocities, tracker vectors, mode flags (0xf61050), fan 7 range and
// switch, sideOn, then shapeOn = crawl_surface_test(crawlPoint, crawlNormal, crawlEntity, actor row 1, 0, 2).
void update_inputs(WallHunter& h, World& w, const HunterInput& in);
// Batch A body 0xf64410: while the shape does not exist and the config is present, creates it (radius
// r = shapeConfig, scale (0.75, 0.8 - r, 0.75)); collects fans, clear test, fan 7, side rays, shape test, rotates
// the actor forward into dirOverride / dir2 while useDir, then update_inputs and nearest_crawl_cylinder.
void collect_frame(WallHunter& h, World& w, const HunterInput& in);
// 0xf5e050: nearCylinder = key of the World::crawlCylinders entry nearest to p = frame row 3 (+2 y with
// state40000) that passes: d = p - closest, D = dir in world space (rows), q = d - (D.d) D, up = frame row 1
// ((-0, -1, -0) with state40000), u = d normalized; with flags bit 6: radius > |q| and (bit 1 ? -1 : 1) up.u > 0.5,
// without: |q - (up.q) up| and |(up.q) up| not >= radius / 0.3; and |(D.d) D| not >= 0.2. 0 when none passes.
void nearest_crawl_cylinder(WallHunter& h, World& w);
// Fan issue 0xf61e90 (crawl: 0xf61a20, which also issues the clear test).
void issue_fans(WallHunter& h, World& w, const HunterPose& pose);
// 0xf625f0: with sideOn and a horizontal speed (vel) of at least 2, a ray 8 m along the flat velocity from 1.25 m
// above the position, and rays 8 m to either side from 2, 4, 6 and 8 m along it.
void issue_side(WallHunter& h, World& w);
// WallHunter::IssueCrawlCollisionClearanceTest 0xf61460: sets shapeIssued; with shapeOn, the shape existing and
// crawlNormal n off vertical (0x144eba0: |n.y| under 0.75, 0.85 when n.y < 0), five shape casts placed by
// BasisFromDirY(n, perpendicular of n) at s + k 0.375 u, s = crawlPoint + r n - 0.75 u, u the unit (-n.z, 0, n.x),
// r = shapeRadius; per cast, rays 2k and 2k+1 0.5 m along -n from cast - r n -+ 0.73 u + 0.25 n.
void issue_shape(WallHunter& h, World& w);
// Batch B body 0xf5d3c0: fans, side rays, the shape test (outside crawl), fan 7 up along frame row 1.
void issue_frame(WallHunter& h, World& w, const HunterPose& pose);

void collect_fans(WallHunter& h, World& w);   // 0xf63a60
void collect_clear(WallHunter& h, World& w);  // 0xf639a0
void collect_side(WallHunter& h, World& w);   // 0xf63da0
// 0xf63450, only after an issue (shapeIssued): collects the 10 shape rays; a pair faces the wall when both rays hit
// with flag bit 9 and their flat normals dot crawlNormal above 0.8. Every live cast without a hit and with its pair
// facing adds its castPoint to shapeHit. The casts become kNoProbe.
void collect_shape(WallHunter& h, World& w);
// 0xf64790: false when the side rays show a wall corner or an obstacle between the side ray and `q`.
bool side_ok(const WallHunter& h, const Vec3& q);

struct AttachHit {
  Vec3 point;       // hit of the final sweep; (0, 0, 0) without a hit
  Vec3 normal;      // the chosen fan's mean horizontal normal
  uint32_t entity;  // CollResult_HitEntityId of the sweep hit; 0 without a hit
};
// WallHunter::ImmediateWallRunAttachTest 0xf60490(h, &point, &normal, &entity, dir, vel, range, force): runs the
// three collects, scores the wall-runnable fans within `range` (2 when negative) by angle to the velocity and to
// `dir`, and sweeps 0.25 m along the best one. `out` is written only once a fan is chosen (point/entity even when
// the sweep misses, normal only on a hit).
bool attach_test(WallHunter& h, World& w, AttachHit& out, const Vec3& dir, const Vec3& vel, float range, bool force);

// 0xf5f140 / 0xf5f170 (TransitionWallRun reads them before the attach test): with useDir, `out` = dirOverride /
// dir2 and true; otherwise false and `out` untouched.
bool hunter_dir(const WallHunter& h, Vec3& out);
bool hunter_dir2(const WallHunter& h, Vec3& out);

// 0xf5f1a0 (TransitionJumpDownFromLedge's clearance): minDist of the fan k < 7 whose dir has the largest dot with
// `dir` (strictly above -1e30, first on ties); 1e30 when none.
float hunter_clearance(const WallHunter& h, const Vec3& dir);

// WallHunter::ImmediateWallCrawlAttachTest 0xf60c40(h, &point, &entity, &origin, &dir, range): one 0.25 m sweep
// (preset 3 | 0x200) from origin - 0.2 dir to origin + range dir. True when its first hit has flag 0x200; only
// then are `point` (the hit) and `entity` (World::entityKey) written.
bool crawl_attach_test(const WallHunter& h, World& w, Vec3& point, uint32_t& entity, const Vec3& origin,
                       const Vec3& dir, float range);
// 0xf5ddb0(h, &point, &normal, &entity, range): with fan 7 collected this frame (fan7Done), standing allowed
// (fan7Standing or moveMode, mover +0x716, nonzero), fan 7 okB and its dist under `range`: crawl_attach_test
// from the position (frameOverride row 3 with useOverride) raised 1 m along fan 7's dir, max(range + 0.25, 5)
// long; on success normal = fan 7 normal2. `out` as crawl_attach_test leaves it.
bool fan7_crawl_test(const WallHunter& h, World& w, AttachHit& out, float range, uint8_t moveMode);
// Per-frame wall crawl surface test 0xf5fd80(h, &point, &normal, &entity, needShape, range): runs the five collects
// (fan 7 only if pending, else fan7Done = 0); with needShape false without shapeHits. Candidates are fan points
// within `range` of the axis through c = position + up along up (up = actorUp, the row 1 of [[h+0x10]], or
// frameOverride rows 1 / 3 with useOverride): fan 5 (`wanted`), then if its crawl_attach_test from c (5 m) fails
// fan7_crawl_test(2); then fans 0..6 but 5 whose dir dots fan 5's at least 0.1; then fan7_crawl_test(2). A crawl
// attach hit counts when it is also within `range` of the axis (normal = the fan's normal2). True when the final
// point is within `range`. point/entity are written by every crawl_attach_test hit, normal only on success.
bool crawl_surface_test(WallHunter& h, World& w, AttachHit& out, const Vec3& actorUp, uint8_t moveMode,
                        bool needShape, float range);
// WallHunter::ValidatePointForWallCrawl 0xf64b70(h, &pos, &off): three 0.2 m sweeps (preset 1) from b = pos + off
// and b +- 0.47 up, each to its start - 2 off, in that order; true when every first hit has flag 0x200 (stops at
// the first that does not).
bool validate_crawl_point(const WallHunter& h, World& w, const Vec3& pos, const Vec3& off);

}  // namespace msm2::wallprobe
