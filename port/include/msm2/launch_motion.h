// Point launch driver UpdateMotion 0x13ab400, whole: UpdateExitDir (msm2/launch.h), the exit probe, the
// processor flag +0x509, the flight camera shake and fade, the slow time and the TM writes, the sounds.
// docs/re/pointlaunch.md section 2.
#pragma once
#include <cstdint>

#include "msm2/launch.h"
#include "msm2/launch_driver.h"

namespace msm2::launch {

struct MotionWorld : ProbeQueries, DriverFx {
  // HeroCameraManager ([cache+0x108]) vf+0xc0(&id, SharedHeroConfig 0x107df40 +0x107c, 0, 1, "Point Launch
  // Flight"): the shake id.
  virtual uint32_t FlightShake() = 0;
  virtual void ReleaseShake(uint32_t id) = 0;  // 0x1062330(cm, id, 0.25)
  virtual Vec3 MoverVelocity() = 0;            // [[driver+0x128]+0xf8] vf16 (excludePlatform 1)
  virtual float TimeInState() = 0;             // 0x3673d70(driver)
};

// HeroTransitionManager writes: +0xa56 (0x113a4c0) and +0x9c (0x113a470).
struct MotionTm {
  uint8_t A56;  // jump not pressed, !(+0x3a5 & 0x20) and the processor outside the intro group
  float F9c;    // max(0.2, min(TimeInState, 0.4))
};

MotionTm UpdateMotion(ZipToPointLaunchLocal& d, ZipToPointLaunch& p, const MotionInputs& in, MotionWorld& w);

}  // namespace msm2::launch
