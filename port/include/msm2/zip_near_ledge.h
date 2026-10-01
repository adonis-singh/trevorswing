// HeroTraversalTargeting near-ledge gather 0x11429c0 with its three builders: type-3 perches (0x1150860, read by
// HTM vf217/218 through 0x11486e0), the type-0xc crawl perch (0x11504f0, HTM vf216) and the two ledge slots
// (0x114ff00, HTM vf213-215); the type-3 sweeps of the issue 0x11512e0 and the selection 0x11486e0.
// docs/re/webzip.md section 3.4.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/zip_perch.h"

namespace msm2::zip {

// Targeting +0x13390 .. +0x133c4.
struct NearLedges {
  launch::PerchRecord* perch[4];  // +0x13390 type 3 (0x1150860), best score first
  uint32_t nPerch;                // +0x133b0
  uint8_t pad133b4[4];
  launch::PerchRecord* crawl[1];  // +0x133b8 type 0xc (0x11504f0), the best one
  uint32_t nCrawl;                // +0x133c0
};
static_assert(offsetof(NearLedges, nPerch) == 0x133b0 - 0x13390 && offsetof(NearLedges, crawl) == 0x133b8 - 0x13390 &&
              offsetof(NearLedges, nCrawl) == 0x133c0 - 0x13390);

// Targeting +0x14570 and +0x147d0: a ledge slot (0x114ff00) and the record its selection 0x114d7a0 copies.
struct LedgeSlot {
  launch::PerchRecord rec;   // +0x00 Selected (+0x123): a ledge is in the slot
  launch::PerchRecord pick;  // +0x130
};
static_assert(sizeof(LedgeSlot) == 0x147d0 - 0x14570);

struct NearLedgeWorld : PerchWorld {
  virtual uint64_t Handle(const PerchEntity& e) = 0;  // 0x34d2b10: the LedgeRef handle of the entity
};

// 0x1150860: type-3 record at the point of the path closest to the hero (kind 4: the middle), kept within a
// horizontal reach that grows with the drop and shrinks with the speed, 5 m below to 0.5 m above; into
// NearLedges::perch (4).
bool BuildPerch(const PerchCtx& c, NearLedges& near, launch::PerchRecord& rec, const launch::LedgePathComponent& comp,
                const PerchEntity& ent, NearLedgeWorld& w);
// 0x11504f0: type-0xc record at the point closest to P (the hero, raised 0.5 m along a tilted up), at P's
// height within 0.25 m and 2 m to the side in the hero frame; the best score goes to NearLedges::crawl.
bool BuildCrawlPerch(const PerchCtx& c, NearLedges& near, launch::PerchRecord& rec, const PerchEntity& ent,
                     NearLedgeWorld& w);
// 0x114ff00: entry e (refreshed at the point closest to P) into slot when within 0.35 m in height, ahead along
// the hero facing +0x19c, inside the side and along / across limits (wide: slot 1); keeps the horizontally
// closest.
bool FillSlot(const PerchCtx& c, launch::PerchRecord& slot, const ledge::Entry& e, const PerchEntity& ent, bool wide);

// 0x11429c0: the builders over LedgePathHunter list 5 (n entries), after clearing both slots' Selected.
void GatherNearLedges(const PerchCtx& c, PerchPool& pool, NearLedges& near, LedgeSlot (&slots)[2],
                      const ledge::Entry* list, uint32_t n, NearLedgeWorld& w);

// 0x11512e0's type-3 part: pick.count = 0; per record IssueOverTest(1 m) and IssueSandTest on the target.
void IssueNearPerchSweeps(NearLedges& near, PerchPick& pick, const Vec3& o, launch::IssueQueries& q);
// 0x11486e0: the best type-3 record whose sweeps came back clear (CollectSwept, at most one), or null.
const launch::PerchRecord* SelectNearPerch(NearLedges& near, PerchPick& pick, launch::SweepQueries& q);

}  // namespace msm2::zip
