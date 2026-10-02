// HeroTraversalTracker frame update 0xf2f120(trk, dt), run once per frame after the mover: momentum and its
// decay 0xf359b0, the swing setup blended by momentum into the tracker 0xf37100, the fall speed 0xf34660
// (tracker_fall.h), the wingsuit updraft zone 0xf35640 and the tracker timers. The tracker is the 0x780-byte
// image of HeroTraversalTracker; the swing code reads its +0x370..+0x740 block (swing_layout.h).
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/tracker.h"
#include "msm2/tracker_fall.h"

namespace msm2::tracker {

constexpr uint32_t kTrackerSize = 0x780;

// SwingSetupConfig asset (0x370 bytes): SearchParams +0x30, MotionParams +0x90, DragParams +0x190,
// ReleaseParams +0x1e0, AnimParams +0x360; drag holds DragParams.DragMomentum (SwingDragItem, 0x30 each,
// count at +0x1d0).
struct SwingSetup {
  const uint8_t* bytes;
  const uint8_t* drag;
};

// HeroSwingConfig (0x10a0 bytes) and the arrays of its MomentumConfig (+0xbf8).
struct MomentumData {
  const uint8_t* config;
  // DecayDataAir +0xc18, DecayDataGround +0xc28, DecayDataSprint +0xc38, DecayDataStop +0xc48
  // (HeroMomentumDecayData, 0x18 each).
  const uint8_t* decay[4];
  const uint8_t* stages;  // MomentumStages +0xc58 (HeroMomentumStage, 0x28 each)
};

struct UpdateIn {
  float dt;
  MomentumData momentum;
  FallSpeedConfig fall;  // HeroTraversalConfig +0x68
  // Traversal data setups 0x107d280 (momentum 0), 0x107d300 (momentum 1) and 0x107d2c0; each is the data
  // +0xf48 override (or +0xf28 with .data 0xb220202) when that is set.
  SwingSetup low, high, fixed;
  bool dataOverride;         // 0x10801f0: data +0xf48 != 0
  SwingSetup trackerSetup;   // [trk+0x190]; bytes null when unset
  // MoverStandard [cache+0xf8].
  Vec3 moverVel;             // vf16 GetVelocity(excludePlatform = 0)
  Vec3 moverVelNoPlatform;   // GetVelocity(1)
  uint8_t mover716;          // 0: the speed momentum +0x738 is reset
  float moverHeight;         // +0x448 height above the ground
  // HTM [cache+0xb8].
  bool tmFixedSetup;         // +0x7ff bit 2 (0x11389b0)
  bool tmNoSpeedMomentum;    // +0x7d0 bit 12
  Vec3 tm7a8;                // 0x1136cd0; y is the vertical speed for the fall momentum
  float tm7d4;               // 0x1136cb0
  Vec3 tm760, tm740;         // 0x1136c70, 0x1136c40
  bool tm802b5;              // 0x1138d20
  bool tmAe0;                // +0xae0 != 0
};

class UpdateHost {
 public:
  virtual ~UpdateHost() = default;
  // Sum of the float at +off (8 or 0xc) over the hero's components of class .data 0xb6b7910.
  virtual float BonusSum(uint32_t off) = 0;
  virtual bool Feature5a() = 0;  // 0x11392d0: 0x3603cd0(.data 0xb6c9270, 0x5a) == 1
  // 0x1024da0(actor position, 0.5): a WingsuitUpdraftVolume there; its id (0x29ba730) goes to *id.
  virtual bool UpdraftVolume(uint32_t* id) = 0;
  // 0x2a3eea0(.data 0xbb51c20, hash, tracker id, ...) with payload +0x138 = trk +0x768.
  virtual void Event(uint32_t hash) = 0;
};

// 0xf2f120(trk, dt).
void Update(uint8_t* trk, UpdateHost& h, const UpdateIn& in);
// 0xf359b0(trk, in.dt), Update's momentum step; 0xf2ed10 also runs it with dt 0.
void MomentumUpdate(uint8_t* trk, UpdateHost& h, const UpdateIn& in);

// SetMomentum 0xf33650(trk, a, b, c, d), the release momentum of the swing's OnExit: FallMomentum(a, b, c) and
// +0x348 = d when +0x348 < 1e-4 or a < 0.
void SetMomentum(Tracker& t, TrackerHost& h, const MomentumConfig& c, float a, float b, float cc, float d);

}  // namespace msm2::tracker
