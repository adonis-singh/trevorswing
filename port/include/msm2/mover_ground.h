// MSM2 MoveProcessorGroundStandard (0x150 bytes, ClassInfo 0xc22c670, vtable 0x534b310): the hero mover's ground
// probe. Every frame vf10 0x3529830 issues a sphere sweep along the mover's -up, a ray on the same segment and
// eight side rays; vf11 0x352a330 reads last frame's results into the mover's ground record. RE notes:
// docs/re/mover.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::mover {

// MoveProcessorGroundStandard. The request at +0x128 is engine data, only touched through GroundWorld.
struct GroundProc {
  uint8_t pad0[0x50];
  Vec3 base;           // +0x50 probe base (the mover position)
  Vec3 start;          // +0x5c last probe start
  uint8_t pad68[4];
  float hitOffset;     // +0x6c ground point = hit + up * this
  uint32_t sweep[2];   // +0x70 issued sweep handles, by slot set
  uint32_t ray[2];     // +0x78 issued down ray handles
  uint32_t side[2][8]; // +0x80 issued side ray handles
  uint64_t result[10]; // +0xc0 results of the frame: sweep, ray, 8 side rays
  Vec3 altBase;        // +0x110 base used when +0x124
  uint8_t pad11c[4];
  uint8_t f120;        // +0x120
  uint8_t f121;        // +0x121 0x35357e0(actor) != 0 at the issue
  uint8_t f122;        // +0x122 slot set toggle of 0x352b550
  uint8_t f123;        // +0x123 run 0x352b550 after the async issue
  uint8_t useAlt;      // +0x124 base = altBase, no lift to the actor
  uint8_t pad125[3];
  uint8_t req[0x20];   // +0x128 collision request; +0x13c bit 0 cleared at the issue
  uint8_t pad148[8];
};
static_assert(sizeof(GroundProc) == 0x150);

// The MoverStandard fields the issue reads (0x3522da0(proc)).
struct GroundMover {
  Vec3 offset;      // +0x8c probe offset, actor space unless worldOffset
  Vec3 actorOffset; // +0x98 second offset, actor space, when actorOffsetOn
  float radius;     // +0xa4 sweep radius
  float upOffset;   // +0xa8 second offset along up otherwise
  float length;     // +0xac probe length
  uint32_t filter;  // +0xb0 request filter (0x2bce260)
  uint32_t filter2; // +0xb4 request filter (0x2bce040)
  bool worldOffset; // +0xb8
  bool actorOffsetOn; // +0xb9
  Vec3 up;          // +0x104
  uint32_t flags;   // +0x154: 0x8000 no ray, 0x10000 long probe, 0x20000 side rays
  Vec3 boxMin;      // +0x190
  Vec3 boxMax;      // +0x19c
};

struct GroundWorld {
  virtual Mat4 ActorXform() = 0;                       // 0x3967b0(proc +0x10)
  virtual bool Mover(GroundMover* m) = 0;              // 0x3522da0(proc); false without a mover
  virtual bool ActorFlag() = 0;                        // 0x35357e0(actor) != 0
  // 0x2bce260(req, filter, 1), 0x2bd72c0(req), 0x2bd6cd0(req, 0x3522d10(proc)), 0x2bd6bc0(req, actor).
  virtual void RequestSetup(uint8_t* req, uint32_t filter) = 0;
  // 0x2bce040(req, filter2, 1), proc vf14 (+0x70)(req).
  virtual void RequestFinish(uint8_t* req, uint32_t filter2) = 0;
  virtual bool Paused() = 0;  // .data 0xc10e6f0
  // Immediate queries 0x2c00950 (sphere sweep) / 0x2c00720 (ray) on [0x9f57530].
  virtual uint64_t Sweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint64_t Ray(const Vec3& from, const Vec3& to) = 0;
  virtual void Filter(uint64_t result) = 0;  // proc vf12 (+0x60)
  // Coll_IssueSweep 0x2c00900 / Coll_IssueRay 0x2c006d0: handles of results read next frame.
  virtual uint32_t IssueSweep(const Vec3& from, const Vec3& to, float radius) = 0;
  virtual uint32_t IssueRay(const Vec3& from, const Vec3& to) = 0;
  // 0x352b550(proc, req, &start, &end, &side, &mover +0x4c, set): the other slot set's probes.
  virtual void IssueSet(const Vec3& start, const Vec3& end, const Vec3& side, bool set) = 0;
};

// vf10 0x3529830(proc, async).
void GroundIssue(GroundProc& p, bool async, GroundWorld& w);

}  // namespace msm2::mover
