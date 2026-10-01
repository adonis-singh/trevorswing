// MSM2 wall crawl (Hero::HeroStateWallCrawl*). RE notes: docs/re/abilities/wall-crawl.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/stick.h"
#include "msm2/wallrun.h"

namespace msm2::wallcrawl {

// HeroStateWallCrawlMoveLocal (0x2a8 bytes), the fields the motion reads and writes.
struct MoveLocal {
  uint8_t pad0[0x18];
  float timeScale;      // +0x18
  uint8_t pad1c[0x144 - 0x1c];
  Vec4 wall[3];         // +0x144: wall frame rows (local to world), w unused
  uint8_t pad174[0x10];
  Vec4 base[3];         // +0x184: rows the frame is built on
  uint8_t pad1b4[0x1c];
  float stickMag;       // +0x1d0
  float stickAng;       // +0x1d4
  uint8_t pad1d8[0x44];
  Mat3 frame;           // +0x21c: BasisFromDirY(mover up, side) * base
  Vec3 moveDir;         // +0x240: move direction in wall-frame coordinates
  Vec3 faceDir;         // +0x24c: facing in wall-frame coordinates
  Vec3 forcedDir;       // +0x258: forced move direction in frame coordinates (0 = none yet)
  Vec3 forcedDir2;      // +0x264
  float heldAng;        // +0x270: stick angle kept while the stick is released
  float heldMag;        // +0x274
  float releaseTime;    // +0x278: time the stick has been below 0.02
  float angle;          // +0x27c: stick angle of the current steer (1e30 = none)
  float mag;            // +0x280
  float angVel;         // +0x284: RotateToward angular velocity
  float animLimit;      // +0x288
  uint8_t pad28c[8];
  float altTime;        // +0x294: time left to prefer the previous steer angle
  float altAngle;       // +0x298
  uint8_t pad29c[4];
  uint8_t resteer;      // +0x2a0
  uint8_t keepDir;      // +0x2a1
  uint8_t forceFace;    // +0x2a2
  uint8_t animForce;    // +0x2a3
  uint8_t objFlip;      // +0x2a4
  uint8_t reversed;     // +0x2a5
  uint8_t pad2a6[2];
};
static_assert(offsetof(MoveLocal, wall) == 0x144 && offsetof(MoveLocal, base) == 0x184 &&
              offsetof(MoveLocal, stickMag) == 0x1d0 && offsetof(MoveLocal, frame) == 0x21c &&
              offsetof(MoveLocal, moveDir) == 0x240 && offsetof(MoveLocal, forcedDir2) == 0x264 &&
              offsetof(MoveLocal, animLimit) == 0x288 && offsetof(MoveLocal, altTime) == 0x294 &&
              offsetof(MoveLocal, resteer) == 0x2a0 && sizeof(MoveLocal) == 0x2a8);

// Memory the motion reads outside the driver.
struct MoveEnv {
  Vec3 moverUp;      // [[cache+0xf8]] mover +0x60c
  Vec3 mover2f8;     // mover +0x2f8
  Vec3 moverRates;   // mover +0x5c8, +0x5cc, +0x5d0: RotateToward c1, c2, max rate
  Mat4 xform;        // [actor]: the actor transform, identity (0xa019980) when it has none
  double clockDt;    // .data 0xc10e6a0
  int32_t mode;      // .data 0xb25ad30: camera steer mode (0 blend, 1 pick, 2 stick only)
  bool hasObj;       // driver +0x118 non-null
  bool hasTracker;   // [cache+0x250] non-null
  bool animA0;       // [driver+0x120]+0xa0 bit 0
  bool animA8;       // [driver+0x120]+0xa8 bit 0
  float tracker50;   // WallCrawlTracker (component 0xb1f4bb0) +0x50
};

// Calls the motion makes, in the order the original makes them.
class MoveWorld {
 public:
  virtual ~MoveWorld() = default;
  virtual Vec3 PlatformUp() = 0;                                        // 0x13dc6a0(actor)
  virtual Vec3 Stick(const stick::Args& a, float* mag, float* ang) = 0;  // 0x144e060(actor, mag, ang, ...)
  virtual Vec3 StickAt(float ang, const Vec3& up) = 0;                   // 0x144e4f0(actor, 1, ang, 1, &up, 1)
  virtual float ObjHold() = 0;                                          // [driver+0x118] vf+0xb0(0)
  virtual Mat4 ObjXform() = 0;                                          // [driver+0x118] vf+0x80
  virtual float AnimTime() = 0;                                         // 0x28cc750([driver+0x120], 0)
  virtual void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30
  virtual bool TrackerReady() = 0;                                      // 0xf310a0([cache+0x250])
  // 0xf31670(actor, dir, mag, 0, k, &v2f8, &ang): dir and mag in/out.
  virtual void TrackerSteer(Vec3* dir, float* mag, float k, const Vec3& v2f8, float ang) = 0;
  virtual Mat4 CameraXform() = 0;                                       // HeroCameraManager vf+0x80
  virtual uint32_t Random() = 0;                                        // 0x307ec20
  virtual void SetFacing(const Vec3& v) = 0;                            // 0x10bb390([cache+0xf0], v, 0)
};

// HeroStateWallCrawlMoveLocal vf19 0x13eb1f0: rebuilds the frame, steers the move direction from the stick or
// the camera, turns the facing toward it and writes moveDir/faceDir.
void Move(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x13eec30: stick steer. Sets moveDir from the stick relative to the frame up; returns it in world space.
Vec3 SteerStick(MoveLocal& d, MoveWorld& w);
// 0x13ef150: camera-relative steer through CameraSteer; returns moveDir in world space.
Vec3 SteerCamera(MoveLocal& d, const MoveEnv& e, MoveWorld& w);
// 0x13edb70(actor, frame, ang): steer direction for stick angle ang (radians) relative to the camera, on the
// frame L = frame * wall.
Vec3 CameraSteer(const Mat4& cam, const Mat3& L, float ang, int32_t mode);

// Argument of 0x13ed250.
struct BlendArgs {
  float angle;   // degrees
  Vec3 a, b;
  float t0, t1, t2;
};
// 0x13ed250: a for |angle| < t0, +-b within t1 of 90 degrees, cosine-eased slerps in between (toward -a past 90).
Vec3 Blend(const BlendArgs& s);

}  // namespace msm2::wallcrawl
