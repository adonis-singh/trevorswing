// WallContourProbe (hero component at HeroPointerCache +0x290, 0x1ca8 bytes): while a wall state is active
// (HeroMacroState bit 0x4) it casts rows of rays, sweeps and a swept capsule against the wall in front of the
// hero and keeps the wall point and normal, per-height contour records, the clearance in front of the hero and
// the reach up the wall. The wall run (Motion 0x1428000, port/wallrun) reads it. docs/re/wall-probe.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"

namespace msm2::wallprobe {

constexpr uint32_t kNoProbe = 0xffff;

#pragma pack(push, 1)
// Collision hit as the engine stores it (0x40 bytes); results are a HitList over these.
struct Hit {
  float t;          // +0x00 fraction along the test; 0x2bf1b90 moves the smallest to slot 0
  uint32_t flags;   // +0x04 surface flags (0x2bf1880); bit 0x80: wall-runnable
  uint32_t entity;  // +0x08 entity handle (low 24 bits index, byte 3 generation; 0x2bf17e0)
  Vec3 normal;      // +0x0c (0x2bf1960)
  Vec3 pos;         // +0x18 (0x2bf1a40)
  uint8_t _24[0x16];
  int16_t part;     // +0x3a (0x2bf1920)
  uint8_t _3c[4];
};
static_assert(sizeof(Hit) == 0x40 && offsetof(Hit, pos) == 0x18 && offsetof(Hit, part) == 0x3a);

// Result of one finished test (Coll_GetResult 0x2beea10 returns it only with at least one hit).
struct HitList {
  Hit* hits;
  uint16_t _8;
  uint16_t count;   // +0x0a (0x2bf18b0)
};

// One ray of a tap column: issued by the probe, collected into a TapHit.
struct TapRay {
  uint32_t handle;  // +0x00
  Vec3 start;       // +0x04
  Vec3 dir;         // +0x10 -wallNormal
  uint8_t pending;  // +0x1c
  uint8_t _1d[3];
};
static_assert(sizeof(TapRay) == 0x20);

struct TapHit {
  Vec3 start;       // +0x00 issued start
  Vec3 pos;         // +0x0c hit position
  Vec3 normal;      // +0x18
  int32_t part;     // +0x24
  uint32_t flags;   // +0x28 (column 0: | 0x80 when a further hit within 0.5 m has it)
  float up;         // +0x2c (pos - hero) . up
  float dist;       // +0x30 (hero - pos) . ray dir (column 1: the x term is subtracted)
  uint8_t hit;      // +0x34
  uint8_t _35[3];
};
static_assert(sizeof(TapHit) == 0x38);

// One test of a Fan (0x54 bytes): issued by IssueSingleTest 0xf62af0, collected by 0xf63af0.
struct FanRay {
  uint32_t handle;  // +0x00
  Vec3 start;       // +0x04
  Vec3 end;         // +0x10
  uint32_t entity;  // +0x1c
  Vec3 pos;         // +0x20
  Vec3 flat;        // +0x2c horizontal hit normal (the normal when that is shorter than sqrt(0.001))
  Vec3 normal;      // +0x38
  int32_t part;     // +0x44
  float along;      // +0x48 WallHunter side rays: distance along the side test (0xf625f0)
  float dist;       // +0x4c (pos - start) . unit ray; 100 without a hit
  uint8_t solid;    // +0x50 hit flags & 3
  uint8_t wall;     // +0x51 hit flags bit 7
  uint8_t flag9;    // +0x52 hit flags bit 9
  uint8_t hit;      // +0x53
};
static_assert(sizeof(FanRay) == 0x54);

// WallHunterTestData (0x394 bytes): a body-high sweep pair (rays 0, 1) and eight rays 0.1 m and 0.35 m to either
// side at both heights, all along `dir`. The collect 0xf5e8c0 averages the side normals into `normal`/`normal2`
// and sets okA (wall-runnable, bit 7) or okB (bit 9) when they agree.
struct Fan {
  FanRay ray[10];    // +0x000 0, 1 sweeps low/high; 2/5 low +-0.35; 3/4 low +-0.1; 6/9 high +-0.35; 7/8 high +-0.1
  uint32_t entity;   // +0x348
  int32_t part;      // +0x34c
  Vec3 dir;          // +0x350
  Vec3 point;        // +0x35c ray 0 start + dist * dir
  Vec3 normal;       // +0x368 mean horizontal normal
  Vec3 normal2;      // +0x374 mean normal
  float minDist;     // +0x380 1e30 when neither sweep hit
  float dist;        // +0x384
  uint32_t x388;     // +0x388
  float range;       // +0x38c test length (6.5 when <= 1e-4)
  uint8_t okA;       // +0x390
  uint8_t okB;       // +0x391
  uint8_t sweepsOnly;  // +0x392 with minDist still 1e30 (or NaN), IssueSingleTest issues the sweeps only
  uint8_t _393;
};
static_assert(sizeof(Fan) == 0x394);

// IssueJumpHuntTest 0xf51da0 / its collect 0xf547e0 (0xa4 bytes at +0x1974): how far the wall goes up (`range`,
// read by the wall run) and, while the wall above is clear, a ladder of rays and sweeps into the wall above it.
struct JumpHunt {
  uint32_t handle[3];     // +0x00 rays along up from the clearance point, the reach point, and that raised
  Vec3 start;             // +0x0c
  Vec3 dir;               // +0x18 up
  uint8_t pending;        // +0x24
  uint8_t _25;
  uint32_t ladder[8];     // +0x26 (ray, sweep) pairs into the wall at 0, 0.5, 1, 1.5 m above the range point
  uint8_t ladderPending;  // +0x46
  uint8_t _47;
  Vec3 point;             // +0x48 ray 0 hit
  float range;            // +0x54 ray 0 hit along up; 1e30 without one
  float minDist;          // +0x58 min of rays 1, 2 along up (never reset by the collect)
  uint8_t clear;          // +0x5c rays 1, 2 hit more than 8 m beyond the range (or not at all)
  uint8_t miss;           // +0x5d ray 0 has no finite hit
  uint8_t _5e[2];
  uint32_t entity;        // +0x60
  Vec3 point2;            // +0x64 ledge point
  Vec3 normal2;           // +0x70
  uint32_t lastEntity;    // +0x7c last ladder ray hit
  Vec3 lastPoint;         // +0x80
  Vec3 lastNormal;        // +0x8c
  float maxDist;          // +0x98 ladder ray hits along the wall normal (+ heightBase)
  float minDist2;         // +0x9c
  uint8_t ok;             // +0xa0
  uint8_t _a1[3];
};
static_assert(sizeof(JumpHunt) == 0xa4);

// Contour search record (0x94 bytes, issued by 0xf50320 / 0xf52650) and its result (0x34 bytes, 0xf55640).
struct ContourResult {
  uint32_t id;      // +0x00 search +0x00
  uint32_t x4;      // +0x04 search +0x08
  uint8_t x8;       // +0x08 search +0x0c
  uint8_t _9[3];
  Vec3 pos;         // +0x0c search +0x10
  Vec3 dir;         // +0x18 search +0x1c
  float height;     // +0x24
  float d28;        // +0x28
  float d2c;        // +0x2c
  uint8_t ok;       // +0x30
  uint8_t ok2;      // +0x31
  uint8_t _32[2];
};
static_assert(sizeof(ContourResult) == 0x34);
// Request handles in `req` (4 bytes each, 2-byte aligned, so kept as bytes): +0x36..+0x3e three blockers,
// +0x42 / +0x46 sides A / B, +0x4a..+0x52 three ok2 rays, +0x56 the height ray, +0x5a..+0x76 eight ladder rays.
struct ContourSearch {
  uint32_t id;         // +0x00
  uint32_t platform;   // +0x04 handle resolved by 0x29bd7b0
  uint32_t x8;         // +0x08
  uint8_t xc;          // +0x0c
  uint8_t _d[3];
  Vec3 pos;            // +0x10
  Vec3 dir;            // +0x1c
  uint8_t _28[0xc];
  uint8_t pending;     // +0x34
  uint8_t _35;
  uint8_t req[0x44];   // +0x36
  uint8_t _7a[0xe];
  float maxDist;       // +0x88 (<= 0: hero config +0xc8)
  uint8_t _8c[2];
  uint8_t noPlatform;  // +0x8e
  uint8_t needGap;     // +0x8f
  uint8_t x90;         // +0x90
  uint8_t _91[3];
};
static_assert(sizeof(ContourSearch) == 0x94 && offsetof(ContourSearch, maxDist) == 0x88);
struct Contour {
  ContourSearch search;
  ContourResult result;
};
static_assert(sizeof(Contour) == 0xc8);

struct WallContourProbe {
  uint8_t _component[0x48];  // +0x00 component header (+0x10 actor, +0x18 time scale, +0x25 flags)
  uint64_t cache;            // +0x48 HeroPointerCache
  Vec3 up;                   // +0x50 wall up
  Vec3 rawNormal;            // +0x5c wall normal as the wall state gives it
  Vec3 normal;               // +0x68 flat wall normal (out of the wall)
  Vec3 offset;               // +0x74 subtracted from the actor position
  float laneAngle;           // +0x80 stick angle for the lane direction (0x1423c00)
  uint32_t x84;              // +0x84
  uint8_t x88;               // +0x88
  uint8_t active;            // +0x89 a wall state is active this frame
  uint8_t _8a[2];
  TapRay tap[24];            // +0x8c column along up, 0.33 m spacing
  TapHit tapHit[24];         // +0x38c
  Vec3 tapBase;              // +0x8cc
  TapRay tap2[24];           // +0x8d8 column straight up, 1.25 m spacing
  TapHit tap2Hit[24];        // +0xbd8
  Vec3 tap2Base;             // +0x1118
  uint32_t capHandle;        // +0x1124 swept capsule up the wall
  Vec3 capStart;             // +0x1128
  Vec3 capDir;               // +0x1134
  uint8_t capPending;        // +0x1140
  uint8_t _1141[3];
  Vec3 capPoint;             // +0x1144 hit projected onto the sweep line
  Vec3 capNormal;            // +0x1150
  int32_t capPart;           // +0x115c
  float capDist;             // +0x1160
  uint8_t capHit;            // +0x1164
  uint8_t capFlag7;          // +0x1165 hit flags bit 7
  uint8_t capFlag9;          // +0x1166 hit flags bit 9
  uint8_t _1167;
  uint32_t wallHandle[10];   // +0x1168 sweeps 0-2, rays 3-9
  Vec3 wallStart;            // +0x1190
  Vec3 wallDir;              // +0x119c -normal
  uint8_t wallPending;       // +0x11a8
  uint8_t _11a9[3];
  uint32_t wallEntity;       // +0x11ac
  Vec3 point;                // +0x11b0 wall point
  Vec3 point2;               // +0x11bc
  Vec3 sidePoint[2];         // +0x11c8
  Vec3 wallNormal;           // +0x11e0
  int32_t wallPart;          // +0x11ec
  uint32_t wallFlags[3];     // +0x11f0
  uint8_t valid;             // +0x11fc
  uint8_t valid1;            // +0x11fd
  uint8_t valid2;            // +0x11fe
  uint8_t _11ff;
  uint32_t upHandle;         // +0x1200 sweep up from the clearance point
  Vec3 upStart;              // +0x1204
  Vec3 upDir;                // +0x1210
  uint8_t upPending;         // +0x121c
  uint8_t _121d[3];
  Vec3 upPoint;              // +0x1220
  Vec3 upNormal;             // +0x122c
  int32_t upPart;            // +0x1238
  float upDist;              // +0x123c
  uint8_t upHit;             // +0x1240
  uint8_t _1241[3];
  Fan fanA;                  // +0x1244 20 m above the hero along -normal
  uint8_t fanAPending;       // +0x15d8
  uint8_t _15d9[3];
  Fan fanB;                  // +0x15dc along the lane direction
  uint8_t fanBPending;       // +0x1970
  uint8_t _1971[3];
  JumpHunt hunt;             // +0x1974
  Contour contour[3];        // +0x1a18
  uint32_t clearHandle[5];   // +0x1c70
  float clearance;           // +0x1c84
  float clearTarget;         // +0x1c88
  float clearRaw;            // +0x1c8c
  float height;              // +0x1c90 hero config +0xb4
  float heightBase;          // +0x1c94 hero config +0xb0
  float radius;              // +0x1c98 MoverStandard +0x78
  float clearTimer;          // +0x1c9c
  float wallTime;            // +0x1ca0
  uint8_t wallTimeOn;        // +0x1ca4
  uint8_t clearPending;      // +0x1ca5
  uint8_t clearFirst;        // +0x1ca6
  uint8_t _1ca7;
};
#pragma pack(pop)
static_assert(offsetof(WallContourProbe, tapHit) == 0x38c && offsetof(WallContourProbe, tap2) == 0x8d8);
static_assert(offsetof(WallContourProbe, capHandle) == 0x1124 && offsetof(WallContourProbe, wallHandle) == 0x1168);
static_assert(offsetof(WallContourProbe, point) == 0x11b0 && offsetof(WallContourProbe, valid) == 0x11fc);
static_assert(offsetof(WallContourProbe, fanA) == 0x1244 && offsetof(WallContourProbe, fanB) == 0x15dc);
static_assert(offsetof(WallContourProbe, hunt) == 0x1974 && offsetof(WallContourProbe, contour) == 0x1a18);
static_assert(offsetof(WallContourProbe, hunt) + offsetof(JumpHunt, range) == 0x19c8);
static_assert(offsetof(WallContourProbe, clearance) == 0x1c84 && sizeof(WallContourProbe) == 0x1ca8);

// Collision filter of a request. MSM2 builds it with 0x2bcdee0(params, preset), ORs a nonzero `addMask` into the
// preset's mask (+6; 0xffff counts as 0), sets the hit limit with 0x2bce250 (+4, default 1) and always excludes
// the hero.
struct Filter {
  uint8_t preset;
  uint16_t addMask;
  uint16_t maxHits;
  uint32_t exclude = 0;  // actor handle also left out (0x29bd7b0 -> 0x2bd6cd0); 0: none
};

// A LedgePathCylinderCrawl actor for the WallHunter's nearest crawl cylinder search 0xf5e050.
struct CrawlCylinder {
  uint32_t key;   // the actor's entity record packed as World::entityKey packs it
  float radius;   // crawl cylinder component (class 0xb1f8d50) +0xa0
  uint8_t flags;  // its +0xb0: bit 6 selects the facing test (bit 1 reverses it), see nearest_crawl_cylinder
  Mat3 rows;      // path object [actor] rows at +0, +0x10, +0x20
  Vec3 closest;   // 0x29e7250(path, &closest, &pos, &t, 0, 8)
  Vec3 dir;       // 0x310f410(path + 0x80, &dir, t), in path space
};

struct World {
  virtual Vec3 actorPosition() = 0;                 // Driver_ActorPosition 0x29ba760
  // Hero config [[[cache+0x80]+0x48]+0x6c0]: +0xb0 heightBase, +0xb4 height, +0xb8/+0xbc reach (+0xbc when sin(+0xc0 degrees) > up.y).
  virtual const uint8_t* heroConfig() = 0;
  virtual uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f, uint8_t arg) = 0;    // 0x2c006d0
  virtual uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const Filter& f) = 0;  // 0x2c00900
  // 0x2c007d0: capsule with axis a..b swept by `move`.
  virtual uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move, const Filter& f) = 0;
  // Coll_GetResult 0x2beea10: sets h to kNoProbe; the hits, or null when the test is unfinished or hit nothing.
  virtual HitList* result(uint32_t& h) = 0;
  // CollResult_HitEntityId 0x2bf17e0 for a handle with a nonzero generation byte: the entity's +0x68, or 0 when
  // the entity is gone or has flag 0x1000 at +0x5c.
  virtual uint32_t entity(uint32_t handle) = 0;
  // 0x1423c00(out, actor, &normal, angle, 0, 0): the wall run lane direction (msm2::wallrun::Lane).
  virtual Vec3 lane(const Vec3& normal, float angle) = 0;
  // 0x2beead0: the request behind h exists (index not 0xffff, generation nonzero, found), finished or not.
  virtual bool live(uint32_t h) = 0;
  // 0x2c00950: sweep answered in the same call; the hits or null.
  virtual HitList* sweepNow(const Vec3& from, const Vec3& to, float radius, const Filter& f) = 0;
  virtual float moverRadius() = 0;  // MoverStandard [cache+0xf8] +0x78
  // WallHunter platform: 0x29bd7b0 resolves the actor handle, 0x3525f20 maps `p` through it; `p` when it does not
  // resolve.
  virtual Vec3 platformPoint(uint32_t platform, const Vec3& p) = 0;
  // 0x2bf1720 for a hit's entity handle, packed as the wall crawl attach test stores it: the record r (handle with
  // a generation byte, 0x2cf5d60 entity without flag 0x1000 at +0x5c, its +0x68 found by 0x28a8970) gives
  // (u16 r+8 & 0x7ff) << 20 | (u32 r+0xc & 0xfffff); 0 without a record.
  virtual uint32_t entityKey(uint32_t handle) = 0;
  // 0x29bd7b0(&handle) in the contour collect 0xf55640: the handle resolves and bit 19 of the object's +0x78 is set.
  virtual bool contourPlatform(uint32_t handle) = 0;
  // WallHunter crawl clearance shape: 0x2ce6290 instance of the collision model
  // \objects\test\jnb\ross_cylinder.model (a cylinder about its y axis) scaled by diag(scale), registered with the
  // collision world (0x2cf61a0 / 0x2cf47d0, 0x2c0c780 group 9); its handle.
  virtual uint32_t createShape(const Vec3& scale) = 0;
  // 0x2cf5d60(&shape, shape & 0xffffff) for a handle with a generation byte: the shape still exists.
  virtual bool shapeLive(uint32_t shape) = 0;
  // 0x2c00760 from xf to xf row 3: an overlap test of the shape placed by xf (rows 0..2 its axes, row 3 the
  // position); a request handle as for ray.
  virtual uint32_t shapeCast(uint32_t shape, const Mat4& xf, const Filter& f) = 0;
  // The hero's ledge path list ([cache+0x270] 0xfa1840(_, 5)) in order, without the actors that do not resolve
  // (0x34d2d20), have no path object ([actor] null or its +0x5f != 4) or no crawl cylinder component
  // (0x29becd0(actor + 0x58, 0xb1f8d50)); closest point and direction for `pos`.
  virtual void crawlCylinders(const Vec3& pos, std::vector<CrawlCylinder>& out) = 0;
  virtual ~World() = default;
};

void activate(WallContourProbe& p);           // vtable slot 0 0xf4f3f0 (after the cache link)
void reset(WallContourProbe& p);              // 0xf535b0
// 0xf53560 from HeroMacroState vf10 0xf1b350 when the hero macro state gains bit 2: active, and the next
// clearance update sweeps at once when the probe was inactive (the batch enables 0x29ba9f0 1, 8, 0x20 are the
// component's).
void macro_enter(WallContourProbe& p);
void issue_taps(WallContourProbe& p, World& w);    // 0xf53160 IssueProbeTapTest
void collect_taps(WallContourProbe& p, World& w);  // 0xf55ae0
void issue_ground(WallContourProbe& p, World& w);  // 0xf51430 IssueGroundTest
void collect_ground(WallContourProbe& p, World& w);  // 0xf53b60
void issue_body(WallContourProbe& p, World& w);  // 0xf50f40 IssueBodyTest
// 0xf62af0 WallHunter::IssueSingleTest(f, filter, origin, dir, raised, single): ray 0 sweep from origin + r + 0.25
// (raised: -0.5), ray 1 sweep from origin + 1.8 - r (raised: +0.5); r = single ? 0.35 : 0.4. Single issues ray 0
// only.
void issue_fan(Fan& f, World& w, const Vec3& dir, const Vec3& origin, const Filter& flt, bool raised, bool single);
void collect_fan_ray(FanRay& r, World& w);         // 0xf63af0
void collect_fan(Fan& f, World& w, float limit);   // 0xf5e8c0
void issue_lane_fan(WallContourProbe& p, World& w);  // 0xf51b20
// 0xf56700 UpdatePillSpaceTest: clearance in front of the hero (+0x1c84..+0x1c9c), five sweeps at +0x1c70.
void update_clearance(WallContourProbe& p, World& w, float dt);
void issue_jump_hunt(WallContourProbe& p, World& w);    // 0xf51da0 IssueJumpHuntTest
void collect_jump_hunt(WallContourProbe& p, World& w);  // 0xf547e0
// 0xf56370 after its wall state update 0xf56fe0: inactive resets the probe; active issues ground, body, the
// ceiling sweep (+0x1200), taps, fan A, the lane fan and the jump hunt.
void issue_frame(WallContourProbe& p, World& w);
// 0xf55640(p, &search, &result, 0) for contour i: copies the search into the result (height 10, ok and ok2 set,
// d28/d2c = 1e30 or the side A/B hit distances), then clears ok on a blocker hit, a side B hit unless
// contourPlatform, a side A hit with noPlatform, and when the ladder holds (every ray hits within maxDist or misses
// above 6.25 m) and the ledge test passes; clears ok2 on a missing ok2 ray; height = pos.y - the height ray's hit.
void collect_contour(WallContourProbe& p, World& w, int i);
// 0xf4fd90: collects ground, capsule, ceiling, taps, fans, the three contour searches, then the jump hunt. The
// contour issue 0xf55ff0 (phase 5) is issue_contours (msm2/wallprobe_contour.h).
void collect_all(WallContourProbe& p, World& w);

// What 0xf56fe0 takes from the hero's wall state each frame. MSM2 reads it from whichever wall state component
// is present (wall run 0xb25eed0: up +0x24c, normal +0x35c, offset +0x468; others similar); the host supplies it.
struct WallBasis {
  bool active;      // HeroMacroState vf 0x60(4)
  Vec3 up;          // (0, 1, 0) unless the state gives one
  Vec3 rawNormal;
  Vec3 offset;      // (0, 0, 0) unless the state gives one
  float laneAngle;  // 0x144db50 graph variable read into +0x80
  uint32_t x84;
  bool timed;       // state 0xb25cda0 present: wallTime runs
};
// 0xf56fe0: `normal` is rawNormal flattened (x, 0, z) and normalized.
void set_wall(WallContourProbe& p, const WallBasis& b, float dt);
// 0xf56fe0's up for WallRunSyncRelativeAnim 0xb25f3c0 and WallRunAnimEntry 0xb25d0a0 (rawNormal their +0x230 /
// +0x1bc after vf20, no offset): the actor's forward (matrix row 2, [actor] +0x20) minus its part along the flat
// normal, normalized (scaled by its largest |component| first, left as is when that is 0); (0, 1, 0) when it is
// more than 0.8 along the normal.
Vec3 state_up(const Vec3& actorForward, const Vec3& rawNormal);
// One MSM2 frame of the component: phase 0 (0xf4f570: clearance + collect_all while active), then phase 3
// (0xf4f620: set_wall + issue_frame). Phase 5 (0xf4f4f0) is issue_contours (msm2/wallprobe_contour.h).
void frame(WallContourProbe& p, World& w, const WallBasis& b, float dt);
// 0xf55f30(p, unused, &normal, &offset, timed), the wall run OnEnter's probe set-up: rawNormal, its flat unit
// `normal`, the offset; wallTimeOn = timed, wallTime 0.
void set_wall_normal(WallContourProbe& p, const Vec3& normal, const Vec3& offset, bool timed);
// 0xf509c0(p, &out), TryWallCrawlTransition's ledge point: collect_all, then `out` = the wall point, moved up the
// tap column (tapHit[i].pos, i <= 3) while each tap hit has flag 0x200, its `dist` is within 1.5 m and within
// 0.35 m of the tap below, and its `up` is under the capsule reach (capDist with capHit, else 1e30) - 0.4; the
// walk stops above reach - 0.01. True when the wall point has flag 0x200 or a tap was taken; false when a tap
// below the stop fails the checks.
bool ledge_point(WallContourProbe& p, World& w, Vec3& out);
// 0xf50c70, the wall run Leap's target: collect_all, then fan A's point, normal and entity when okA and the
// capsule reach is not under 30 m (capHit with 30 > capDist; a NaN capDist passes).
bool leap_target(WallContourProbe& p, World& w, Vec3& point, Vec3& normal, uint32_t& entity);
// 0xf50bd0, read by SwingCam's wall-run aim 0xf77ad0: the start height (start.y) of the first column 2 tap that
// missed or whose dist fell below the previous tap's by more than hero config +0xb0 + +0xc8 (the first tap compares
// with 0); 1e30 when all 24 pass. hc: World::heroConfig.
float wall_top(const WallContourProbe& p, const uint8_t* hc);
void sort_hits(HitList& r);                   // 0x2bf1b90
uint32_t hit_entity(World& w, const Hit& h);  // CollResult_HitEntityId 0x2bf17e0: 0 for a handle without generation

}  // namespace msm2::wallprobe
