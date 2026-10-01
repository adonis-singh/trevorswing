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
  uint8_t pad1d8[0x10];
  int32_t speedMode;    // +0x1e8: 0x17 slow, 0x18 fast, 0x19 boost
  int32_t prevMode;     // +0x1ec: speedMode after the last frame
  float modeTime;       // +0x1f0: time a lower requested mode has waited
  uint8_t slowOnly;     // +0x1f4
  uint8_t boostOk;      // +0x1f5
  uint8_t pad1f6[2];
  uint32_t clipHash;    // +0x1f8: anim hash sent with the frame (0 = none)
  uint32_t f1fc;        // +0x1fc
  float clipPhase;      // +0x200: 1e30 = none
  Vec3 disp;            // +0x204: displacement of this frame (world)
  Vec3 dir;             // +0x210: facing sent with the frame (world)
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
  float endPhase;       // +0x28c: clip time the forced facing aims at
  uint8_t pad290[4];
  float altTime;        // +0x294: time left to prefer the previous steer angle
  float altAngle;       // +0x298
  uint32_t f29c;        // +0x29c
  uint8_t resteer;      // +0x2a0
  uint8_t keepDir;      // +0x2a1
  uint8_t forceFace;    // +0x2a2
  uint8_t animForce;    // +0x2a3
  uint8_t objFlip;      // +0x2a4
  uint8_t reversed;     // +0x2a5
  uint8_t pad2a6[2];
};
static_assert(offsetof(MoveLocal, wall) == 0x144 && offsetof(MoveLocal, base) == 0x184 &&
              offsetof(MoveLocal, stickMag) == 0x1d0 && offsetof(MoveLocal, speedMode) == 0x1e8 &&
              offsetof(MoveLocal, clipHash) == 0x1f8 && offsetof(MoveLocal, disp) == 0x204 &&
              offsetof(MoveLocal, frame) == 0x21c && offsetof(MoveLocal, endPhase) == 0x28c &&
              offsetof(MoveLocal, f29c) == 0x29c &&
              offsetof(MoveLocal, moveDir) == 0x240 && offsetof(MoveLocal, forcedDir2) == 0x264 &&
              offsetof(MoveLocal, animLimit) == 0x288 && offsetof(MoveLocal, altTime) == 0x294 &&
              offsetof(MoveLocal, resteer) == 0x2a0 && sizeof(MoveLocal) == 0x2a8);

// Crawl speeds: hero config block of type 7 (driver vf30 0x13ed0b0, through cache+0x80), from +0x20.
struct SpeedConfig {
  float slowMag;     // +0x20: stick magnitude where the fast mode starts
  float slowMin;     // +0x24
  float slowMax;     // +0x28
  float fastMin;     // +0x2c
  float f30;
  float maxSpeed;    // +0x34: fast mode top speed and the clamp of the measured speed
  float boostMin;    // +0x38
  float f3c, f40;
  float boostMax;    // +0x44
};

// Memory the motion reads outside the driver.
struct MoveEnv {
  Vec3 moverUp;      // [[cache+0xf8]] mover +0x60c
  Vec3 mover2f8;     // mover +0x2f8
  Vec3 moverRates;   // mover +0x5c8, +0x5cc, +0x5d0: RotateToward c1, c2, max rate
  Vec3 moverPos;     // mover +0x2d4
  Vec3 moverNormal;  // mover +0x2e0: the measured velocity is projected off it
  Vec3 moverStep;    // mover +0x304: subtracted with +0x3c4 from the position for the velocity
  Vec3 moverPrev;    // mover +0x3c4
  float moverDt;     // mover +0x44c
  SpeedConfig cfg;
  uint32_t tm7c0;    // [driver+0x110] +0x7c0 (bit 21 blocks the boost)
  bool altClip;      // .data byte 0x99e8375: crawl clip hash 0xd767df82 instead of 0x428afc8e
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

  // Batch 0x13ee5e0 after the motion.
  virtual bool AnimLayer(uint32_t hash) = 0;              // 0x28cc1a0([driver+0x120], hash) != 0
  // First entity of layers 0 and 0x17 of the actor's component 0xba9e3a0 (0x28d2480 + 0x28b6720): its hash
  // and +0x3d0, +0x3d4, +0x3d8. False when neither layer has one.
  virtual bool PhaseClip(uint32_t* hash, Vec3* f3d0) = 0;
  virtual void ClipParam(uint32_t hash, float* v) = 0;    // 0x28d8c00(entity, v, hash): v unchanged if absent
  // Layer 0 entity of [driver+0x120]+0x70: +0x3f4 phase, +0x400 length. False when there is none.
  virtual bool Layer0(float* phase, float* len) = 0;
  // 0x28cbdd0([driver+0x120], layer 0 entity, out, t0, t1): rotation (out +4) and translation (out +0x14).
  virtual void Root(float t0, float t1, Quat* q, Vec3* t) = 0;
  virtual Vec3 ObjPos() = 0;                              // [driver+0x118] vf+0x120(out, 0) row 3
  virtual void ObjMode(uint32_t m) = 0;                   // [driver+0x118] +0x84 = 2, +0x80 = m
  virtual void ObjTarget(const Vec3& p) = 0;              // 0x1061090([driver+0x118], 0, &p, 0)
  virtual uint32_t FaceMode() = 0;                        // 0x10bac40([cache+0xf0])
  virtual bool TmBit802_6() = 0;                          // 0x1138aa0([driver+0x110])
  virtual Vec3 RootMotion() = 0;                          // 0x425ee0([driver+0x120], buf): buf+0x14
  virtual Vec3 ActorPosition() = 0;                       // 0x29ba760(driver)
  // 0xf31e30(actor, disp, dir, 0, target, offset, 1, 0.3, &v2f8): dir in/out, target and offset out.
  virtual bool TrackerQuery(Vec3* disp, Vec3* dir, Vec3* target, Vec3* offset, const Vec3& v2f8) = 0;
  virtual void MessageField(uint32_t hash, const void* v, uint32_t size) = 0;  // 0x3093b20 + 0x3505730
  virtual void SendMessage() = 0;                         // StateDriver_SendMessageA 0x3678bf0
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

// Move batch 0x13ee5e0: Move (vf19), Clip (vf28), Displace (vf29), then the frame message (disp, dir, clipHash,
// clipPhase, speedMode, f29c, f1fc) to the state and prevMode = speedMode.
void Frame(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// vf28 0x13ec700: picks the crawl clip phase (0x13e7c20) when the stick is idle and ends the forced facing
// (0x13ee820 aims object +0x118 at the clip's end).
void Clip(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// vf29 0x13ec820: speed from Speed and the mover's measured speed, displacement and facing (root motion when
// forced, else the tracker's target).
void Displace(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x13ed940: speed mode with a 0.1 s delay to drop to a lower mode; speed for the stick magnitude.
float Speed(MoveLocal& d, float dt, const MoveEnv& e, MoveWorld& w);
// 0x3113e30: moves cur toward tgt at acc (away from 0) or dec (toward 0) per second.
float Approach(float cur, float tgt, float acc, float dec, float dt);

}  // namespace msm2::wallcrawl
