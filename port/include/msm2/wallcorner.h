// WallCornerHunter (hero component at HeroPointerCache +0x298, ClassInfo 0xb1f49c0, 0x2358 bytes): while the
// hero is on a wall (HeroMacroState bit 0x4000) it probes, in 8 directions around the hero in the plane of the
// surface, for the edge where the surface meets the next one (the top of a wall, an outside corner), keeps the
// edge point and the next surface's normal per direction, and checks whether there is room to stand there.
// The wall crawl's ToStand and edge checks and the wall run read its records. docs/re/abilities/wall-corner.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallprobe.h"

namespace msm2::wallcorner {

using wallprobe::Filter;
using wallprobe::Hit;
using wallprobe::HitList;
constexpr uint32_t kNoProbe = 0xffff;

#pragma pack(push, 1)
// One direction (0x228 bytes, ctor 0xf57d80). Handles are 0xffff when free.
struct Record {
  uint32_t first[3];       // +0x000 rays along dir: from the hero raised by radius*up, 0.05 below, radius below
  uint32_t follow1[8];     // +0x00c rays back down onto the surface from the hits of first[1]
  uint32_t follow2[8];     // +0x02c the same from the hits of first[2]
  uint32_t batch[3][16];   // +0x04c clearance ray batches, one per pose k
  uint32_t clear[2];       // +0x10c clearance sweeps / capsules (pose 0)
  uint32_t stand;          // +0x114 sweep up from the edge (pose 0, same side)
  uint32_t entity;         // +0x118 entity of the edge hit
  Vec3 dir;                // +0x11c probe direction in the surface plane
  Vec3 up;                 // +0x128 surface normal at the hero
  Vec3 point;              // +0x134 edge point
  Vec3 ahead;              // +0x140 point + 0.75 * fwd
  Vec3 fwd;                // +0x14c dir rotated onto the next surface
  Vec3 normal;             // +0x158 next surface normal
  Vec3 normal2;            // +0x164
  Vec3 fwd2;               // +0x170
  Vec3 walkNormal;         // +0x17c last clearance ground normal within reach (pose 0)
  Vec3 walkPoint;          // +0x188
  Vec3 hit0;               // +0x194 first hit of first[0]
  Vec3 last[3];            // +0x1a0 last clearance ground point per pose
  Vec3 refNormal[3];       // +0x1c4 ground normal the next clearance hit is compared with
  Vec3 refPoint[3];        // +0x1e8
  float dist;              // +0x20c edge distance from the hero in the surface plane
  float angle;             // +0x210 angle between the surfaces (radians)
  float clearance[3];      // +0x214 clear walkable length per pose
  uint32_t flags;          // +0x220 edge hit surface flags
  uint8_t roomToStand;     // +0x224
  uint8_t sameSide;        // +0x225 the edge hit came from first[0] (the up side of the hero)
  uint8_t firstHit;        // +0x226 first[0] hit
  uint8_t valid;           // +0x227
};
static_assert(sizeof(Record) == 0x228 && offsetof(Record, entity) == 0x118 && offsetof(Record, hit0) == 0x194 &&
              offsetof(Record, refPoint) == 0x1e8 && offsetof(Record, dist) == 0x20c &&
              offsetof(Record, valid) == 0x227);

struct Hunter {
  uint8_t component[0x48];  // +0x00 component header (+0x10 actor, +0x18 time scale, +0x1c id, +0x25 flags)
  uint64_t cache;           // +0x48 HeroPointerCache
  Record rec[2][8];         // +0x50 two banks: phases write bank +0x2334, readers use +0x2335
  Mat4 actor;               // +0x22d0 actor matrix (rows side, up, forward, position)
  Vec3 pos;                 // +0x2310
  Vec3 up;                  // +0x231c
  float radius;             // +0x2328 MoverStandard +0x70
  float height;             // +0x232c MoverStandard +0x74
  uint32_t frame;           // +0x2330 frame of the last bank flip
  uint8_t writeBank;        // +0x2334
  uint8_t readBank;         // +0x2335
  uint8_t actorQuery;       // +0x2336 0x14541f0(actor)
  uint8_t on;               // +0x2337
  Vec3 prevPos;             // +0x2338 pos at the last flip
  Vec3 prevUp;              // +0x2344
  float maxAngleDeg;        // +0x2350 0xf59700: 90 in the spline crawl states, 40 after them
  uint8_t _2354[4];
};
static_assert(offsetof(Hunter, rec) == 0x50 && offsetof(Hunter, actor) == 0x22d0 && offsetof(Hunter, radius) == 0x2328 &&
              offsetof(Hunter, writeBank) == 0x2334 && offsetof(Hunter, prevUp) == 0x2344 &&
              offsetof(Hunter, maxAngleDeg) == 0x2350 && sizeof(Hunter) == 0x2358);

// First hit as the ray batch callback receives it.
struct BatchHit {
  Vec4 pos;     // +0x00 (0x2bf95a0)
  Vec4 normal;  // +0x10 (0x2bf9530)
};
#pragma pack(pop)

// The pending rays of a batch: 0x2bf3400 reads ray j back (from, and from + (to - from) as stored),
// 0x2bf3e90 replaces it.
struct RayGroup {
  virtual void get(int j, Vec3* from, Vec3* to) = 0;
  virtual void set(int j, const Vec3& from, const Vec3& to) = 0;
  virtual ~RayGroup() = default;
};

struct World {
  virtual bool macroOn() = 0;              // [cache+0xa8] vf+0x60(0x4000)
  virtual void schedule(bool on) = 0;      // phases 1..3: 0x29ba9f0(this, 2/4/8) on, 0x29ba130 off
  virtual uint32_t frame() = 0;            // [0xc10e6f4]
  virtual Mat4 actorMatrix() = 0;          // [actor+0], 0xa019980 without
  virtual float moverRadius() = 0;         // [cache+0xf8] +0x70
  virtual float moverHeight() = 0;         // [cache+0xf8] +0x74
  virtual bool actorQuery() = 0;           // 0x14541f0(actor)
  virtual bool hasMover() = 0;             // FindComponent(actor, 0xb6a8850)
  // 0x152db40(mover, &out, row, col): the mover's surface sample, out+0x0c normal, valid when out+0x24 is set.
  virtual bool moverSurface(int row, int col, Vec3* normal) = 0;
  // Requests use preset 3 with mask 0x200 added, the hero and its collision handle (0x2be4170) excluded.
  virtual uint32_t ray(const Vec3& from, const Vec3& to, const Filter& f) = 0;               // 0x2c006d0 (0, 1)
  virtual uint32_t sweep(const Vec3& from, const Vec3& to, float radius, const Filter& f) = 0;  // 0x2c00900 (1)
  // 0x2c007d0: capsule with axis a..b swept by `move` (1).
  virtual uint32_t capsule(const Vec3& a, const Vec3& b, float radius, const Vec3& move, const Filter& f) = 0;
  // 0x2c00740: 16 rays from[j]..to[j] in one group with callback 0xf57fe0 (batch_callback) and `user`;
  // handles to out.
  virtual void rayBatch(const Vec3* from, const Vec3* to, uint64_t user, uint32_t* out, const Filter& f) = 0;
  virtual HitList* take(uint32_t& h) = 0;          // Coll_GetResult 0x2beea10 (h -> 0xffff)
  virtual HitList* peek(uint32_t h) = 0;           // 0x2beea90
  virtual void release(uint32_t& h) = 0;           // 0x2bff6f0 (h -> 0xffff)
  virtual uint32_t entity(HitList* r, int i) = 0;  // CollResult_HitEntityId 0x2bf17e0
  // 0x146ad80: a no-crawl volume (0.4 m sphere query of set 0x99e9ee0) whose row 2 is within 30 degrees of n.
  virtual bool noCrawl(const Vec3& p, const Vec3& n) = 0;
  virtual ~World() = default;
};

void construct(Hunter& h);                    // 0xf58880 (records only)
void flip(Hunter& h, uint32_t frame);         // 0xf59760
const Record& record(Hunter& h, int i, uint32_t frame);  // 0xf58b20: flip, then read-bank record i
void update0(Hunter& h, World& w, float dt);  // 0xf597c0 (phase 0)
void update1(Hunter& h, World& w);            // 0xf59fe0
void update2(Hunter& h, World& w);            // 0xf5a340
void update3(Hunter& h, World& w);            // 0xf57b40 body: 0xf5ab70 per valid record
// 0xf57fe0 for batch ray j of `user` (hunter id << 32 | pose << 16 | record): false stops the batch.
bool batch_callback(Hunter& h, uint64_t user, int j, const BatchHit* hits, int count, RayGroup& g);

// Pieces, exposed for the oracle.
void probe_first(Hunter& h, Record& r, World& w, Filter& f);                // 0xf5a550
void probe_first_results(Record& r, World& w, const Filter& f, Hunter& h);  // 0xf5a7f0
void probe_second(Hunter& h, Record& r, World& w, const Filter& f, bool clear);  // 0xf5af70
void issue_clearance(Hunter& h, Record& r, int k, const Mat3& b, World& w, const Filter& f);  // 0xf58bf0
void clearance_results(Hunter& h, Record& r, World& w, bool release);       // 0xf5ab70
void clearance_pose(const Hunter& h, Vec3* pos, Vec3* dir, float* len, const Record& r, int k, const Mat3& b);  // 0xf588f0

}  // namespace msm2::wallcorner
