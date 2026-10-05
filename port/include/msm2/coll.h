// MSM2's collision query service (Insomniac's layer over hknp, docs/re/world-queries.md): the records the hero,
// traversal, camera and IK code exchange with it. Everything the translated program reads from a query result is
// one of these layouts, so the standalone's GTA answers (engine/src/msm2/world_queries.cpp) are written in them.
// Offsets from the exe's accessors and the recorded results of wallcorner.spec (wcn_take / wcn_peek).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::coll {

#pragma pack(push, 1)
// A query request (0x20 bytes, built on the caller's stack): preset 0x2bcdee0(req, preset), layers 0x2bce000,
// hit limit 0x2bce250, exclusions 0x2bd6cd0 / 0x2bd6bc0 (ids in the exclusion table 0xbec6fd8), release 0x2bd6b90.
struct Request {
  int32_t exclusion;  // +0x00 exclusion set id in 0xbec6fd8, -1 none
  uint16_t maxHits;   // +0x04 hits kept, 1..0x40 (0x2bce250 clamps to 0x40; 0x2bcdee0 sets 1)
  uint16_t mask;      // +0x06 triangle flags met (any common bit in & 0x7ff, 0 meets all: 0x2bd83c0); callers OR in
                      // 0x200 (crawlable) and read 0xffff as 0
  uint8_t _8;         // +0x08 query layer (& 0xf: the body layers met, .rdata 0x5d4e358); presets get 1 (0x35a6a80),
                      // 0x2bcdf60 leaves 0
  uint8_t _9[3];
  uint32_t layers;    // +0x0c entity layers of the exclusion set (0x2bce000 with include)
  uint32_t ignore;    // +0x10 entity layers ignored (0x2bce000 without include)
  uint8_t flags;      // +0x14 bit 0: the exclusion set is an include set (filter bit 0x10000), cleared by every hero
                      // request; bits 1, 2 the collector's; bit 3 batch ids
  uint8_t _15[3];
  uint64_t context;   // +0x18 a query context the sync queries enter (0x2bd84a0) and leave (0x2bd8540)
};
static_assert(sizeof(Request) == 0x20);

// One hit (0x40 bytes). Sync results convert hknp's hits in their bodies (0x2befb30 ...), async ones in
// 0x2bf4110 at completion.
struct Hit {
  float fraction;    // +0x00 along the query (0x2bf1a80); 0x2bf1b90 moves the smallest to slot 0
  uint32_t flags;    // +0x04 surface flags of the hit material (0x2bf1880): 0x80 wall-runnable, 0x200 crawlable,
                     //       0x100 water
  uint32_t body;     // +0x08 collidable: low 24 bits index into the body table 0xc0bdbc8, byte 3 its generation,
                     //       0 none (0x2bf1a00; 0x2bf1720 / 0x2bf17e0 resolve it through 0x2cf5d60)
  Vec3 normal;       // +0x0c (0x2bf1960)
  Vec3 pos;          // +0x18 (0x2bf1a40); the sync ray's is from + (to - from) * fraction
  Vec3 local;        // +0x24 position in the hit part's frame, 0 when part is -1
  uint64_t key;      // +0x30 material key (0x2bf1900)
  int16_t part;      // +0x38 shape part, -1 none (0x2bf18c0)
  int16_t material;  // +0x3a material index (0x2bf1920)
  uint16_t material2;  // +0x3c hknp's second material word (hit +0x98); equals +0x3a on all but 549 of 165,519
                       //       recorded hits (tests/coll/coll_rec)
  uint16_t _3e;
};
static_assert(sizeof(Hit) == 0x40 && offsetof(Hit, body) == 8 && offsetof(Hit, pos) == 0x18 &&
              offsetof(Hit, local) == 0x24 && offsetof(Hit, key) == 0x30 && offsetof(Hit, part) == 0x38 &&
              offsetof(Hit, material) == 0x3a);

// A result: hits, their storage count (0x2bf1b10) and the hit count (0x2bf18b0). Sync queries return one
// (0x2bf2570 allocates it, the service frees it at its next frame 0x2bf4010); an async query's lives at +0x30
// of its command (Coll_GetResult 0x2beea10 returns it when count != 0).
struct HitList {
  Hit* hits;        // +0x00
  uint16_t stored;  // +0x08
  uint16_t count;   // +0x0a
  uint32_t _c;
};
static_assert(sizeof(HitList) == 0x10);

// A handle slot of the service (0x10 bytes at service +8 + slot * 0x10). Handles are generation << 16 | slot,
// slot < 0x1000; 0xffff is none.
struct Slot {
  uint16_t generation;  // +0x00 (frame 0xc10e6f4) + frame / 0xffff + 1 when allocated (0x2bf2700)
  uint8_t state;        // +0x02 0 free, 1 issued, 2 submitted (0x2bf38b0), 3 complete (0x2bf4820), 4 taken
  uint8_t _3[5];
  uint64_t command;     // +0x08 the async command, its result at +0x30
};
static_assert(sizeof(Slot) == 0x10);

// A slot list of one lifetime kind (service +0x12020 for kind 1, +0x18050 otherwise; 0x6030 bytes): issued slots
// (0x2bf2700 pushes), submitted ones (0x2bf38b0 moves them) and completed ones (0x2bf4820 moves them; the frame
// recycle 0x2bf2400 / 0x2bf3830 frees the taken and the stale).
struct SlotList {
  uint16_t issued[0x1000];      // +0x0000
  int32_t issuedCount;          // +0x2000
  uint8_t _2004[0xc];
  uint16_t submitted[0x1000];   // +0x2010
  int32_t submittedCount;       // +0x4010
  uint8_t _4014[0xc];
  uint16_t completed[0x1000];   // +0x4020
  int32_t completedCount;       // +0x6020
  uint8_t _6024[0xc];
};
static_assert(sizeof(SlotList) == 0x6030 && offsetof(SlotList, submittedCount) == 0x4010 &&
              offsetof(SlotList, completedCount) == 0x6020);
#pragma pack(pop)

// The async command fields the translated program reads (GetResult 0x2beea10, Peek 0x2beea90): the result.
constexpr uint32_t kCommandResult = 0x30;

// The collision world object (pointer in .data 0x9f57530) and its query service at +0x90.
constexpr uint32_t kWorldPtr = 0x9f57530;
constexpr uint32_t kService = 0xbea84d0;       // world 0xbea8440 + 0x90
constexpr uint32_t kSlots = 8;                 // service +8: Slot[0x1000]
constexpr uint32_t kFreeSlots = 0x10010;       // u16[0x1000], count +0x12010
constexpr uint32_t kListKind1 = 0x12020;       // SlotList of lifetime kind 1
constexpr uint32_t kListOther = 0x18050;       // SlotList of every other kind
constexpr uint32_t kSyncResults = 0x1e080;     // HitList*[0x100], count +0x1e880 (0x2bf2570)
constexpr uint32_t kLock = 0x1e888;            // SRW lock
constexpr uint32_t kDebugFlags = 0xbe27aa4;    // debug draw flags; completion draws commands when nonzero

}  // namespace msm2::coll
