// HeroTransitionManager vf129 0x111d9d0 (HTM +0x408): from the perch target the targeting holds (0x1148210),
// a ledge crest (HeroStateLedgeCrest), a point launch (HTM +0x400) or an AutoLaunchSling zip (HeroStateWebZip
// subclass, ClassInfo 0xb2539a0). Callers: the swing CheckTransitions (order 3 with arg = early release, 19a with
// 0; docs/re/swing-state-machine.md) and other air states. RE notes: docs/re/webzip.md section 1.2.
#pragma once
#include <cstdint>

#include "msm2/zip_td.h"

namespace msm2::zip {

struct CrestInputs {
  bool arg;                 // dl: skips the ledge crest
  uint8_t tm_7ff;           // HTM +0x7ff
  uint32_t tm_7c0, tm_7c4, tm_7d0;  // HTM flag words
  double tm_a90;            // HTM +0xa90: swing exit time + 0.25 (swing OnExit)
  double now;               // game time .data 0xc10e6e0
  Vec3 hero_pos;            // HTM +0x710
  float vel_x, vel_z;       // HTM +0x7a8 / +0x7b0 hero velocity
  uint32_t tm_a7c;          // HTM +0xa7c zip kind
};

constexpr uint32_t kCiHeroStateAutoLaunchSling = 0xb2539a0, kCiHeroStateLedgeCrest = 0xb2383e0;
// Transition data type ids, set at class registration from the CRC-32 of the class name: .data 0xb253a1c
// (HeroStateAutoLaunchSling), .data 0xb23845c (HeroStateLedgeCrest).
constexpr uint32_t kTdTypeAutoLaunchSling = 0x07cc7d15, kTdTypeLedgeCrest = 0x813f2053;

// AutoLaunchSling transition data (0xb4): the web-zip td (zip_td.h), +0xac float (driver +0x318), +0xb0 ledge
// crest after the zip (driver +0x31c). 0x1380040 init on 0x1392790: type id, size 0xb4, +0xac 20.0, +0xb0 0.
// Not written: +0x1d..+0x20, the left attach point td+0x3b..+0x46, +0xb1..+0xb3 (0 here).

struct CrestWorld {
  // 0x1056430([HTM+0x60], kSwing 0xcd07a28, 0.2, -1.0, 0, 0): the swing button held for 0.2 s.
  virtual bool SwingHeld() = 0;
  // 0x1148210([[HTM+0x658]+0x258]): the perch record (0x130 bytes, launch_tm.h PerchRecord) or null. Read:
  // +0x5c point, +0x8c handle, +0x94 zip point parameter, +0x98, +0xc4 target.
  virtual const uint8_t* PerchTarget() = 0;
  // [HTM+0x50] vf10 RequestState(ClassInfo 0xb2383e0 HeroStateLedgeCrest, td).
  virtual bool RequestLedgeCrest(const uint8_t (&td)[0x54]) = 0;
  // HTM +0x400 TransitionPointLaunch(0x601, 0).
  virtual bool PointLaunch() = 0;
  // [HTM+0x50] vf10 RequestState(ClassInfo 0xb2539a0 HeroStateAutoLaunchSling, td).
  virtual bool RequestSling(const uint8_t (&td)[0xb4]) = 0;
};

// Gates (false): HTM +0x7ff bit 2, +0x7c0 bit 28, +0x7c4 bits 2/3, +0x7d0 bit 8, swing not held and now past
// +0xa90, no perch record. d = target +0xc4 - hero, dxz = LenXZ_MaxZX, speed = LenXZ_MaxXZ(vel). With +0x7d0 bit
// 12 and !arg: ledge crest when d.y > 2. Else the sling when dxz >= 6 or d.y >= 1.5 (td: zip point of the record,
// right attach point +0x5c, +0x93 zip kind, +0x97 4, +0xac Ramp(speed, 14, 26) * 10 + 12, +0xb0 d.y >
// Ramp(dxz, 1, 10) * 3 + 2). Otherwise the point launch when dxz < 4.
bool CrestTransition(const CrestInputs& in, CrestWorld& w, ZipTDWorld& zw);

}  // namespace msm2::zip
