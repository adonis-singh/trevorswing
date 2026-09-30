// Point launch driver entry: HeroStateZipToPointLaunchLocal::OnEnter 0x13a5300 and vf28 0x13a8aa0.
// docs/re/pointlaunch.md section 4.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/launch_tm.h"

namespace msm2::launch {

// CustomPointLaunch entity component (ClassInfo 0xb1f88f0), first 0xa8 bytes.
struct CustomPointLaunchComponent {
  uint8_t pad00[0x1c];
  uint32_t Actor;  // +0x1c -> driver +0x1b8
  uint8_t pad20[0x74];
  float MaxExitAngle;  // +0x94 (0xf98180), used when >= 0
  uint8_t pad98[8];
  uint32_t Mode;  // +0xa0 (0xf98520): 1 sets driver +0x372
  uint8_t padA4[4];
};
static_assert(sizeof(CustomPointLaunchComponent) == 0xa8 && offsetof(CustomPointLaunchComponent, Actor) == 0x1c &&
              offsetof(CustomPointLaunchComponent, MaxExitAngle) == 0x94 &&
              offsetof(CustomPointLaunchComponent, Mode) == 0xa0);

// World queries and side effects of OnEnter, in call order. Entities are opaque nonzero tokens.
struct EnterQueries {
  virtual void BaseEnter(ZipToPointLaunchLocal& d) = 0;  // StateDriverBase::vf11 0x3678b70
  virtual uint32_t HandleId(const EntHandle& h) = 0;     // 0x34d2e50
  virtual bool EntityWorld(uint32_t id, Mat4* m) = 0;    // 0x28a8970 + 0x3967b0; false: no entity
  virtual uint64_t Entity(uint32_t id) = 0;              // 0x28a8970, 0 = none
  virtual uint64_t Root(uint64_t entity) = 0;            // 0x35357e0
  virtual const LedgePathComponent* Ledge(uint64_t entity) = 0;                // ClassInfo 0xb1f8b70
  virtual Vec3 HeroPos() = 0;                                                  // 0x29ba760
  virtual const HeroPointLaunchConfig& Config() = 0;                           // 0x107dec0
  virtual const CustomPointLaunchComponent* CustomLaunch(uint64_t entity) = 0;  // ClassInfo 0xb1f88f0
  virtual bool CustomLaunchSet(const CustomPointLaunchComponent& c) = 0;        // 0xf98190 != 0
  virtual void TrackerHint() = 0;              // 0xf32fd0(tracker, 1), tracker +0x76e |= 0x10
  virtual void Sound(uint32_t hash) = 0;       // 0x2a3eea0
  virtual void HeroSignal() = 0;               // [hero+0x60] vf+0x50(0x26, 2, 0)
  virtual bool MoverSample(float* v) = 0;      // HeroMoverManager vf26 0x350bac0(0.2, 1, 0); false: no mover
  virtual void Hint(ZipToPointLaunchLocal& d) = 0;  // 0x144c390(owner)
};

// 0x13abe50: entity matrices +0x1dc/+0x21c (TargetId) and +0x260/+0x2a0 (Id25c).
void UpdateEntityMatrices(ZipToPointLaunchLocal& d, EnterQueries& q);

// 0x13a8aa0 (driver vf28).
bool EnterFlag(const ZipToPointLaunchLocal& d, const PointLaunchTD& td);

void OnEnter(ZipToPointLaunchLocal& d, const PointLaunchTD& td, const TmFields& tm, EnterQueries& q);

}  // namespace msm2::launch
