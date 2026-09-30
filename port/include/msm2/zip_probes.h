// Web-zip driver collision probes (HeroStateWebZipLocal::UpdateCollProbes 0x1396a30 with UpdateVertProbes
// 0x1397510 and UpdateFanProbes 0x1396d00). RE notes: docs/re/webzip.md section 2.3.
#pragma once
#include "msm2/zip.h"
#include "msm2/zip_coll.h"

namespace msm2::zip {

// World queries made by the probes.
struct ProbeWorld {
  // 0x2beea10: result of the query at *handle, nullptr when it has no hit. Consumes the handle.
  virtual const HitRecord* Result(uint32_t& handle) = 0;
  // 0x2c00900 -> handle.
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  // HeroCameraManager vf16 0x1059030 (read once per zip, before the fan decision).
  virtual Mat4 CameraMatrix() = 0;
  // 0x1007ee0(pos) volume, then 0x1007ff0(volume) height limit; false when there is no volume.
  virtual bool VolumeHeight(const Vec3& pos, float& height) = 0;
};

struct ProbeInputs {
  Mat4 hero;             // hero world matrix ([[actor]]; identity when null)
  float time_in_state;   // State::TimeInState(driver)
  uint8_t mover_2a8;     // MoverStandard +0x2a8: +0x288 is a height limit
  float mover_288;       // MoverStandard +0x288
};

// 0x1396a30: reads last frame's probe results into +0x168/+0x16c/+0x170/+0x174, steers +0x2bc with the fan
// probes, and issues the next frame's probes. Nothing when +0x2fc or +0x2fd.
void UpdateProbes(WebZipDrv& d, const ProbeInputs& in, ProbeWorld& w);

}  // namespace msm2::zip
