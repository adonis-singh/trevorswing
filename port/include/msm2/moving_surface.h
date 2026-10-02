// MovingSurfaceRider (the "platform" of the state ports, 0x35139d0(mover)) and the MovingSurface it rides
// (docs/re/moving-surface.md).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::surface {

// MovingSurface (ClassInfo 0xc22cbe0), the fields its transforms and the rider read.
struct MovingSurface {
  const void* vtable;      // +0x00 0x83cc780
  uint8_t pad08[0x14];
  uint32_t handle;         // +0x1c the rider's +0x8c
  uint8_t pad20[0xf4];
  Quat prevOrient;         // +0x114 orient before the last Move
  Quat prevOrientInv;      // +0x124
  Vec3 prevCentre;         // +0x134 centre before the last Move
  Quat orient;             // +0x140
  Quat orientInv;          // +0x150
  Vec3 centre;             // +0x160
  Quat localTurn;          // +0x16c turn and move applied since the last Move (identity / zero on traffic)
  Vec3 localMove;          // +0x17c
  Quat lastLocalTurn;      // +0x188 localTurn / localMove at the last Move
  Vec3 lastLocalMove;      // +0x198
  Quat turn;               // +0x1a4 the last Move's world rotation beyond lastLocalTurn
  Vec3 move;               // +0x1b4 the last Move's centre motion, in prevOrient's frame
  float dt;                // +0x1c0 the last Move's dt (batch 0x352eb00: frame dt * +0x18)
  uint32_t riders[8];      // +0x1c4 owner ids registered by 0x352eee0
  uint32_t nRiders;        // +0x1e4
  uint8_t pad1e8[0x2c];
  uint32_t time;           // +0x214 frame counter (.data 0xc10e6f4) at the last Move
  uint8_t flags;           // +0x218 bit 0 moved this frame, 1 attached only, 2 if over, 3 in jumps, 4 momentum,
                           // 5 follow mode
  uint8_t pad219[2];
  uint8_t updateRiderGravity;  // +0x21b MovingSurfacePrius UpdateRiderGravity (+0x28, set in 0x352e24c)
  uint8_t pad21c[4];
};
static_assert(offsetof(MovingSurface, handle) == 0x1c && offsetof(MovingSurface, prevOrient) == 0x114 &&
              offsetof(MovingSurface, prevCentre) == 0x134 && offsetof(MovingSurface, orient) == 0x140 &&
              offsetof(MovingSurface, centre) == 0x160 && offsetof(MovingSurface, localTurn) == 0x16c &&
              offsetof(MovingSurface, lastLocalTurn) == 0x188 && offsetof(MovingSurface, turn) == 0x1a4 &&
              offsetof(MovingSurface, move) == 0x1b4 && offsetof(MovingSurface, dt) == 0x1c0 &&
              offsetof(MovingSurface, riders) == 0x1c4 && offsetof(MovingSurface, nRiders) == 0x1e4 &&
              offsetof(MovingSurface, time) == 0x214 && offsetof(MovingSurface, flags) == 0x218);

// 0xf4c690: the quaternion product the surface code uses (a then b).
Quat QuatMul(const Quat& a, const Quat& b);
// The transform fields vf0 0x352df80 sets: at (pos, rot) with no motion; dt = 1 / the rate 0x2c82a80.
void Place(MovingSurface& s, const Vec3& pos, const Quat& rot, float dt);
// 0x352f7a0: moves the surface to (pos, rot) at frame `time`. Not its owner call 0x326cdc0 (argument 4) or the
// attached body pose (+0x1f1 with +0x1ec < 0; traffic vehicles have +0x1ec = 0).
void Move(MovingSurface& s, const Vec3& pos, const Quat& rot, uint32_t time);
// 0x352f6f0: the centre's velocity over the last Move.
Vec3 Velocity(const MovingSurface& s);
// 0x352f760: the centre's motion over the last Move, in world space.
Vec3 CentreDisplacement(const MovingSurface& s);
// vf12 0x352e610: where p is now, minus p.
Vec3 Displacement(const MovingSurface& s, const Vec3& p);
// vf10 0x352e790: p carried to this frame.
Vec3 CarryPoint(const MovingSurface& s, const Vec3& p);
// vf14 0x352e760: rotation over the frame.
Quat RotationDelta(const MovingSurface& s);
// vf11 0x352e7f0: d rotated by the frame's rotation.
Vec3 CarryDir(const MovingSurface& s, const Vec3& d);
// 0x352f2c0 / 0x352f3e0: the follow-mode part of p's displacement and the rest (they add up to Displacement).
Vec3 FollowDisplacement(const MovingSurface& s, const Vec3& p);
Vec3 RestDisplacement(const MovingSurface& s, const Vec3& p);
// 0x352f560 / 0x352f5b0.
Quat FollowRotation(const MovingSurface& s);
Quat Orientation(const MovingSurface& s);

// MovingSurfaceRider (ClassInfo 0xc22cdf0), the first 0xa0 bytes.
struct Rider {
  const void* vtable;      // +0x00 0x83cc9c8
  uint8_t pad08[8];
  const void* owner;       // +0x10 owner actor
  uint8_t pad18[0x30];
  Vec3 disp;               // +0x48 FollowDisplacement of the contact point
  Quat rotDelta;           // +0x54 FollowRotation
  Vec3 rest;               // +0x64 RestDisplacement of the contact point
  Quat orient;             // +0x70 Orientation
  float dt;                // +0x80
  float timer;             // +0x84 timed update 0x3534670, -1 off
  uint32_t link;           // +0x88 the surface's entity link
  uint32_t surface;        // +0x8c MovingSurface::handle
  uint32_t attach;         // +0x90 entity handle from Attach
  uint32_t surfaceId;      // +0x94 entity id of the surface
  uint8_t flags;           // +0x98 1 off, 2 timed, 4 / 0x20 Attach arguments, 8 no owner link, 0x10, 0x40,
                           //       0x80 release requested
  uint8_t surfaceFlags;    // +0x99 MovingSurface::flags at the last update
  uint8_t pad9a[6];
};
static_assert(offsetof(Rider, owner) == 0x10 && offsetof(Rider, disp) == 0x48 && offsetof(Rider, rotDelta) == 0x54 &&
              offsetof(Rider, rest) == 0x64 && offsetof(Rider, orient) == 0x70 && offsetof(Rider, dt) == 0x80 &&
              offsetof(Rider, link) == 0x88 && offsetof(Rider, attach) == 0x90 && offsetof(Rider, flags) == 0x98 &&
              sizeof(Rider) == 0xa0);

// The rider's contact this frame (0x20 bytes on the stack of its callers).
struct Contact {
  Vec3 point;              // +0x00
  uint8_t pad0c[4];
  const void* entity;      // +0x10 entity below, or null
  uint8_t grounded;        // +0x18
  uint8_t near;            // +0x19
  uint8_t pad1a[2];
  uint32_t part;           // +0x1c
};
static_assert(sizeof(Contact) == 0x20 && offsetof(Contact, entity) == 0x10 && offsetof(Contact, part) == 0x1c);

struct RiderWorld {
  virtual const void* Entity(uint32_t handle) = 0;                // 0x28a8970
  virtual MovingSurface* Surface(const void* entity) = 0;         // 0x3535590: the entity's or a parent's (8 up)
  virtual bool Active(const MovingSurface& s) = 0;                // 0x29ba0c0(s, 0x3f)
  virtual uint32_t Id(const void* entity) = 0;                    // (index & 0x7ff) << 20 | serial & 0xfffff
  virtual Vec3 Up(const void* entity) = 0;  // transform row 1 / its +0x74, or the entity's MoverStandard +0x2f8
  virtual float Dt(const Rider& r) = 0;                           // State_Dt 0x29ba820
  virtual uint32_t LinkHandle(const MovingSurface& s) = 0;        // *0x29ba730(s)
  virtual void Link(const void* owner, uint32_t link) = 0;        // 0x28a6300
  virtual void Unlink(const void* owner) = 0;                     // 0x28a4a50
  virtual const MovingSurface* Resolve(uint32_t handle) = 0;      // 0x29bd7b0
};

// vf0 0x35339c0.
void Reset(Rider& r, RiderWorld& w);
// 0x3534390.
void Attach(Rider& r, uint32_t handle, bool a, bool b);
// 0x3533ce0.
void Release(Rider& r, bool keep, RiderWorld& w);
// 0x3533c80 then 0x3533cd0 (surfaceId = 0).
void Drop(Rider& r, RiderWorld& w);
// 0x3534930: true while the rider is on a surface.
bool Update(Rider& r, const Contact& c, RiderWorld& w);
// 0x3533c10 / 0x3533ae0: carried by the surface the rider is on, unchanged without one.
Vec3 RiderPoint(const Rider& r, const Vec3& p, RiderWorld& w);
Vec3 RiderDir(const Rider& r, const Vec3& d, RiderWorld& w);
// 0x3534300: the yaw part of Orientation * FollowRotation.
Quat RiderYaw(const Rider& r);
// 0x3534250 / 0x3534280.
Vec3 RiderDisplacement(const Rider& r);
Vec3 RiderVelocity(const Rider& r);

}  // namespace msm2::surface
