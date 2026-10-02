// HeroStateBeamMove (processor 0xb237d90, 0x1b8 bytes; Local 0xb237e90, 0x2b0 bytes): the walk along a perch
// beam that BeamIdle's 0x1204860 requests. docs/re/abilities/perch.md "BeamMove".
#pragma once

#include <cstddef>
#include <cstdint>

#include "msm2/ledge.h"
#include "msm2/math.h"
#include "msm2/state_beam.h"

namespace msm2::state {

// StateValue (0x3676910 sets it, 0x3676890 reads the seconds since): the walk phase.
struct BeamMovePhase {
  int8_t value;   // +0x1c8 1 start, 3 stop (the clip's phase from the graph)
  int8_t prev;
  uint8_t flags;
  uint8_t pad;
  float since;    // +0x1cc
  uint32_t clock;  // +0x1d0 entity clock handle
};

struct BeamMoveLocal {
  BeamBaseLocal b;
  BeamMovePhase phase;   // +0x1c8
  int32_t clip;          // +0x1d4 graph 0xfaf1bd0
  uint32_t anim;         // +0x1d8 the request's clip hash
  int32_t f1dc;          // +0x1dc graph 0xbcb74ebf
  int32_t f1e0;          // +0x1e0 graph 0x419f8944
  uint8_t f1e4;          // +0x1e4 graph 0x860eb7a1
  uint8_t pad1e5[3];
  float stopTime;        // +0x1e8 the clip's 0x3bff28c9 event range (stop phase), -1 until read (0x120f500)
  float event1ec;        // +0x1ec clip events 0x3889fb34, 0x54638a5f, 0x372bbe14, 0xdaec0b0d (0x120f500)
  float event1f0;
  float startTime;       // +0x1f4 0x372bbe14 (start phase)
  float event1f8;
  uint8_t f1fc[0x1c];    // +0x1fc (0x120dd90)
  ledge::Entry next;     // +0x218 the ref the walk blends onto (0xf93d70 / NextBeam 0x1203f70)
  float nextBlend;       // +0x25c 0..1 toward next
  Vec3 offset;           // +0x260 hero position minus the ref point
  float offsetVy;        // +0x26c vertical speed of the offset, at most -4 at OnEnter
  uint8_t f270[8];
  float f278;            // +0x278 graph 0x8011f4c8
  int32_t moverMode;     // +0x27c 0x10bac40([cache+0xf0])
  float speed;           // +0x280 graph 0x16753237
  float accel;           // +0x284
  Vec3 lastDir;          // +0x288 stick direction used when the stick is released
  float f294;            // +0x294
  float idleTime;        // +0x298 seconds without stick along the beam
  float turnTime;        // +0x29c seconds of stick against the walk direction
  float lowTime;         // +0x2a0 seconds with the stick below 0.7
  float walkoffTime;     // +0x2a4 seconds of side input (BeamWalkConfig +0x164)
  float cameraTurn;      // +0x2a8 hold after the camera yaw jumped more than 45 degrees
  // +0x2ac bit 1 request +0x40 clear, bit 3 reset the clip events, bit 4 blending onto next, bit 5 the stick
  // turned toward a nearby path point, bit 6 the finder's 0xf93c60
  uint8_t f2ac;
  // +0x2ad bit 3 stick along +tangent, bit 4 along -tangent, bit 5 walking along +tangent, bit 6 turning
  uint8_t f2ad;
  // +0x2ae bit 1 sprint in mover mode 1, bit 2 sprint held, bit 4 stop, bit 5 request +0x42, bit 7 request +0x43
  uint8_t f2ae;
  uint8_t f2af;
};
static_assert(offsetof(BeamMoveLocal, clip) == 0x1d4 && offsetof(BeamMoveLocal, stopTime) == 0x1e8 &&
              offsetof(BeamMoveLocal, next) == 0x218 && offsetof(BeamMoveLocal, offset) == 0x260 &&
              offsetof(BeamMoveLocal, speed) == 0x280 && offsetof(BeamMoveLocal, lastDir) == 0x288 &&
              offsetof(BeamMoveLocal, cameraTurn) == 0x2a8 && sizeof(BeamMoveLocal) == 0x2b0);

// ---- inputs 0x1210620 ----------------------------------------------------------------------------------------------

// The engine calls of 0x1210620, in the order it makes them.
struct BeamMoveInputEnv {
  // vf+0xb0 0x120db50: StickWorldDirection 0x144e060(actor, 0, 0, 1, deadZone, .data 0x99c1824, 0, kMoveX, kMoveY,
  // 0, 1, 0).
  virtual Vec3 Stick(float deadZone) = 0;
  virtual float StickMagnitude() = 0;  // InputQueryByHash 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0xcf8dea56)
  virtual void ActorBlock(uint8_t out[0x40]) = 0;  // the 0x40 bytes at the actor's [+0] (0xa019980 when null)
  virtual int32_t MoverMode() = 0;     // 0x10bac40([cache+0xf0])
  // [cache+0x130]+0x50 input, its 0x29e1050 binding of kSprint 0x83646ce7 and Input_AnalogAbove 0x29df9b0; false
  // without either.
  virtual bool Sprint() = 0;
  virtual bool SameEntity(uint64_t a, uint64_t b) = 0;  // 0x34d2b70(&a, &b)
  // 0xf93d70(finder 0x29bd7b0(+0x148), 3, 1): the path entry 3 m ahead, or null.
  virtual const ledge::Entry* FinderAhead() = 0;
  virtual bool FinderEnd() = 0;        // 0xf93c60(finder, &0xfa5480 entry, 2)
  virtual float CameraYawDelta() = 0;  // [cache+0x108] vf+0x90
  virtual float TimeInPhase() = 0;     // State_TimeInPhase 0x3673d20(this, 0)
  virtual bool EnvironmentAllows() = 0;  // 0x144ec00(actor, &tm +0x760), as BeamMoveEnv
  virtual float PhaseTime() = 0;       // 0x3676890(+0x1c8)
};

// The stick (dead zone 0.14; the raw one when that is zero, then lastDir), its magnitude, the actor block, the walk
// direction bits (+0x2ad) from the stick within inputMotionAngle + 5 of the tangent, the next ref while blending, or a
// path point up to 3 m ahead the stick turns toward, and the timers and stop bit (+0x2ae bit 4). tmStickMag is
// TM +0x7d4 (the gate 0x1138380 in the stop phase).
void BeamMoveInputs(BeamMoveLocal& L, float dt, float inputMotionAngle, float tmStickMag, BeamMoveInputEnv& env);

}  // namespace msm2::state
