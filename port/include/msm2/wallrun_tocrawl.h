// MSM2 HeroStateWallRunMoveLocal::TryWallCrawlTransition 0x1427930: the wall probe's ledge point, three sphere
// casts (radius 0.32) from the wall point to the ledge point, then the transition manager's wall crawl
// transition (slot +0x520, 0x1123280). RE notes: docs/re/wallrun.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

struct WallRunToCrawlCalls {
  virtual bool LedgePoint(Vec3* p) = 0;  // 0xf509c0(W = [cache+0x290], p)
  virtual Vec3 ActorPosition() = 0;      // 0x29ba760(driver)
  // Collision filter on the stack: 0x2bcdee0(&q, 3), 0x2bd6cd0(&q, 0x2be4170(actor)), 0x2bd6bc0(&q, actor),
  // q+0x14 &= ~1. QueryEnd is its destructor 0x2bd6b90.
  virtual void QueryBegin() = 0;
  virtual void QueryEnd() = 0;
  // 0x2c00950([0x9f57530], &q, &from, &to, 0.32, "...TryWallCrawlTransition(void)") != null
  virtual bool SphereHit(const Vec3& from, const Vec3& to, float radius) = 0;
  // [tm] vf+0x520 0x1123280(tm, &point, &normal, handle, &vel_dir)
  virtual bool TransitionWallCrawl(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel_dir) = 0;
};

bool TryWallCrawlTransition(const WallRunMove& d, WallRunToCrawlCalls& c);

}  // namespace msm2::wallrun
